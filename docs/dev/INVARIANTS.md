# Engineering Invariants

Hard-won constraints that must not be violated: things measured, fixed once, and broken
again by an agent who has not read this file. Each rule exists because the alternative
shipped a bug, a hang, an upside-down video, or a test that never ran. Operating rules:
[`AGENTS.md`](../../AGENTS.md). Remaining work: [`TODO.md`](../../TODO.md).

## Threads and ownership

- **`Playlist` is not a `QObject` and must not become one.** That is why `vc::Signal`
  exists. If a second thread must touch the playlist, marshal to the owner thread with
  `QMetaObject::invokeMethod(..., Qt::QueuedConnection)` *from the caller's side* (the
  house idiom), or add exactly one coarse mutex — and then **every emit moves outside
  it**. That is forced: `currentChanged`'s live subscribers re-enter the playlist
  (`AudioEngine::onPlaylistCurrentChanged` → `loadCurrentTrack` → `prepareNextTrack` →
  `itemAt`/`currentIndex`), so a lock held across that emit self-deadlocks on the first
  track change. Same doctrine at `PresetManager.hpp:56-57`.
- **Do not add a mutex to `Playlist`.** Today's decision; the procedure above is for the
  day a second thread appears. `Playlist` carries `const std::thread::id ownerThread_`
  with `assertOwnerThread()` on every public method. A lock would *mask* an off-thread
  writer while `PlaylistBridge`'s row bookkeeping silently rotted; the assert turns a
  heisenbug into a log line plus an abort.
- **`assertOwnerThread` proves affinity, not re-entrancy safety.** A slot re-entering
  the playlist from an emit is same-thread and passes — the design working. The `assert`
  compiles out under `NDEBUG` and the distributable build is Release, so a Release
  binary logs the violation and walks into the race. Accepted fail-loud choice; a hard
  Release fail needs `std::terminate()`, not `assert`. Do not remove the log line.
- **`DownloadQueue` has no threads at all.** A plain `QObject`; `setMaxConcurrent(3)`
  bounds in-flight HTTP replies multiplexed on one event loop. Its header does not say
  so and `SunoDownloader::addAndPlay` looks dangerous until you check. Do not add
  locking because `maxConcurrent` suggests workers.
- **`QMediaPlayer` is GUI-thread-driven.** Created in `init()`; the backend decodes on
  its own threads and delivers every signal to the object's thread. Do not treat its
  internal threading as licence to touch `AudioEngine` state from elsewhere.
- **`AudioQueue` has exactly one producer, the engine's thread.** `pushAll` is SPSC
  (`ReaderWriterQueue`), not MPMC. Both producers — the `QAudioBufferOutput` slot and
  `VisualizerAudioTap::pump` — run on the GUI thread, and the engine never runs the tap
  while the buffer output delivers: the first delivered buffer clears the tap's source
  for the session. Do not start the tap alongside a working buffer output, and do not
  push from a worker.
- **A cross-thread notification carries no payload.** Every byte crossing a thread
  boundary moves through a lock or atomic the *project* owns; the queued call is
  parameterless (`QMetaObject::invokeMethod(receiver, &Type::onReady,
  Qt::QueuedConnection)`) and the receiver takes the payload under its own mutex before
  touching UI. Reason: `invokeMethod` with a lambda makes Qt copy the functor on the
  posting thread and read it on the receiving thread, and that copy is instrumented code
  in our TU while the happens-before edge lives in libQt6Core's event queue, which is
  not built with TSan. The result is a report at `qobjectdefs_impl.h:548`
  indistinguishable from a real race ("as if synchronized via sleep"). A parameterless
  call leaves nothing to report, so the lane stays meaningful and `cmake/tsan.supp` stays
  empty, as [AGENTS.md](../../AGENTS.md) requires. Same-thread `Qt::DirectConnection`
  calls are unaffected. Evidence: [TESTING.md](TESTING.md#sanitizer-lanes); work:
  [`TODO.md`](../../TODO.md) T0327–T0331.
- **A cross-thread `QMetaObject::invokeMethod` handoff carries no reference or pointer
  to a caller-owned object.** It captures every value it needs (copy or move), or the
  receiver owns what it touches. A reference capture (`[&...]`) in a queued or
  default-connection call is forbidden: the lambda can run after the caller's frame and
  locals are gone. Same-thread `DirectConnection` needs no comment. Gate:
  `scripts/check-thread-handoffs.py` (T0329). At the time the rule was written: 16 sites
  in `src/`, all `Qt::QueuedConnection`, none capturing by reference; three capture
  `this` by value where the receiver is a different object, and the `SunoClient` pair is
  guarded by the shared `shuttingDown_` flag (`SunoClient.hpp:150-156`). Re-audit with
  the script, not this list.
- **`LyricsSync` is single-writer by design: `QTimer` owns the position.** A seed must
  *snap* (drain pre-sets `smoothedTime_` so the lerp degenerates) or `seek` stops being
  exact and a mid-playback `loadLyrics` ramps from 0. `syncNow()` is public (not a test
  backdoor) because `seek` with a null `AudioEngine` never drains. Do not add a second
  trigger — `AudioEngine::positionChanged` is deliberately unconsumed — and a mutex is
  worse than the hazard (two writers plus an unguarded `lyrics_.vector`).
- **`Config` is main-thread-affine: reads are const, writes go through `*Mut()`
  (T0022).** `Config::instance()` hands out a non-const reference, so before T0022 every
  plain read — `CONFIG.visualizer().fps`, `const auto& v = CONFIG.visualizer()`, every
  QML property getter — silently selected the mutable overload and marked the config
  dirty, making quit-time `isDirty()` almost always true and defeating T0023. Writes now
  carry the `Mut` suffix and the old spelling is a compile error. Mutating paths assert
  affinity in debug (`Config::assertAffinity()`); a worker copies config data on the main
  thread. Owner: the `Config.hpp` header comment. `test_Config.cpp` pins it.

## Buffers and lifetime

- **Recorder hardware state belongs to the recording, not the reusable encoder
  (T0102).** `cleanup()` must release `hwFrame_`, `hwFramesCtx_`, `hwDeviceCtx_` in
  dependency order. A software take after a HW take skips
  `initHWDevice()`/`initHWFrames()`, so a surviving `hwFramesCtx_` makes
  `initVideoStream()`/`encodeVideo()` take the HW transfer path with the old recording's
  device and dimensions. `hardwareStateIsNotStickyAcrossRecordings` pins it through the
  real `cleanup()` with device-independent stand-ins.
- **GL objects are deleted only under their creating context — otherwise leaked on
  purpose (T0026).** GL names live in the creating context's share group; deleting with
  no context current is undefined behaviour, and deleting under a *different* context can
  remove unrelated names (on macOS a current Qt Quick context can make the
  wrong-namespace delete succeed silently). projectM's own destroy path is the worst
  offender: upstream `~ProjectM` clears no state and `~Texture` calls `glDeleteTextures`
  unconditionally. `VisualizerWindow`'s destructor asserts `makeCurrent` succeeded; if
  not, `abandonGlObjects()` drops every handle (projectM, playlist, PBOs, capture target)
  without issuing a single GL call. A leak beats a wrong-namespace delete.
  `RenderTarget::destroy()` enforces the same rule per object via `createdWith_`.
- **GL state belongs to the caller, not the renderer.** `renderFrame()` wraps every
  projectM call in `GlStateGuard`, snapshotting and restoring viewport, scissor, colour
  mask, blend (enable, factors, equations), depth (enable, func, write mask), cull and
  the read/draw framebuffer bindings. Upstream will not do it — projectM PR #981 was
  closed unmerged — and its GLES note says per-FBO draw-buffer state can "leak into FBO 0
  on some drivers". The snapshot is taken at entry, so a caller that binds or enables
  state before `render()` gets exactly that back. `renderingRestoresTheCallersGlState`
  guards it against a real GL 3.3 core context (skipped with a reason where none exists).
- **`Signal::emitSignal` perfect forwarding only pays off at N == 1.** `frameCaptured`
  has one production subscriber, so the hot path steals the 6 MB buffer with zero copies.
  `Slot` is deliberately left alone: `std::function`'s by-value `operator()` is a real
  copy boundary, and removing it buys one 24-byte move while adding a dangling-reference
  hazard across ~30 `connect` sites and breaking reference payload types
  (`Signal<const std::vector<SunoClip>&`). Measure payload defects in **bytes**, never
  construction counts — a test once asserted counts and made a 24-byte move look
  equivalent to an 8 MB copy.
- **`is_convertible_v` in the `emitSignal` `static_assert` is load-bearing.**
  `is_same_v` would break 5 live sites, because `VideoRecorderCore::state_` is a
  `std::atomic<RecordingState>` emitted directly and only satisfies the check through
  its implicit `operator T()`.
- **The `AVFormatContextPtr` alias is deliberately gone,** split into
  `AVFormatContextInPtr` and `AVFormatContextOutPtr` so a stale reference is a compile
  error, not a silent write-side read. **Never close `pb` before freeing the context**:
  `avformat_close_input` frees the context and *then* closes `pb` from a snapshot, so a
  deleter closing `pb` first double-closes on every read. The guard is
  `AVFMT_FLAG_CUSTOM_IO` on `c->flags`, not `oformat->flags` — the latter is null for a
  demuxer, the class of bug that used to segfault a read.
- **A test-side copy of a shared rule is how two copies drift.** When a rule changes,
  grep the tests for the rule, not just the symbol.
- **`AudioEngine::scratchBuffer_` is allocated once at the maximum conversion window and
  never resized (T0326).** The sink's callback runs on its own thread and takes a
  `std::span` into it; `applyAudioConfig()` used to `resize()` it from the GUI thread,
  reallocating *under* that span — a use-after-free. It is sized to
  `pcm::kMaxInterleavedSamples` (16384 f32, 64 KiB) for the engine's life; only an atomic
  `scratchWindow_` changes with the config, and `conversionWindow()` clamps it into that
  capacity. Guards: `windowTracksConfigWithoutWideningTheConversionBuffer`,
  `reconfigureDuringCallbacksDoesNotCorruptTheConversionBuffer`.

## Preset scanning

- **`PresetManager` generations are shared, never mutated in place.** Every scan builds a
  fresh vector and swaps it in, so a published generation is never cleared/resized/
  refilled and a `const PresetInfo*` taken before a rescan stays valid. A failed scan
  retains the previous generation rather than emptying a working library.
- **The synchronous `scan()` is intentional.** `pm::Bridge` reads `empty()`/
  `selectByIndex(0)` immediately after calling it and never sets a publish context, so it
  never starts a worker. `Application.cpp` uses `scanAsync` plus a publish context.
  Converting `pm::Bridge` to async is a behaviour change needing deferred first-preset
  selection, not a mechanical swap.
- **`PresetBridge` wiring is idempotent and lives in `attachManager()`.** It is called
  from the constructor and must not move behind an explicit call: `qmlEngine_->load()`
  runs *inside* `init()`, so QML's one-time `model:` binding evaluates before an async
  scan publishes, and a deferred connect leaves the startup list permanently empty —
  the "declaration that reads as a working feature and is not" failure class.
- **The preset worker is a parked `vc::JThread`, not a moved `QThread`.** The `QObject`
  move is unavailable: `PresetManager` is a *value member* of `pm::Bridge` and cannot
  move to another thread's event loop.

## Recording and timestamps

- **PTS derives from the frame's own capture time, never from a counter.** Three
  load-bearing decisions: `av_rescale_q` rather than hand-rolled division, because
  truncation biases every frame one tick early *and* accumulates while nearest-integer is
  bound by half a tick with no drift; the origin is normalised to PTS 0, because a
  `steady_clock` reading is microseconds since boot and muxing it inflates the reported
  duration through the MP4 edit list; monotonicity is guaranteed twice, by a
  `lastVideoPts_ + 1` floor plus a no-timestamp path that extrapolates from the last
  observed capture interval and re-anchors absolutely against `videoOriginUs_`, so
  extrapolation error cannot accumulate. With no interval observed it collapses to one
  tick and warns once. Do not reintroduce a frame counter as "a sanity check": it becomes
  a second source of truth for the timeline.
- **Do not revive a parallel frame counter.** `GrabbedFrame::frameNumber` has no
  producer: `FrameGrabber::frameNumber_` is only reset, never incremented, and
  `submitVideoFrame` never sets it, so it is always 0.
- **Stated limitation: duration tracks frame count, not wall time.** When the renderer
  outruns the nominal fps, consecutive frames collapse to one tick — the mismatch
  `VisualizerRenderer::startRecording` warns about. Fixing it is frame-rate conversion, a
  different feature. Do not report it as a regression.
- **projectM v4 has exactly one render destination: framebuffer 0.** It binds
  `GL_DRAW_FRAMEBUFFER` to 0 for its closing texture copy, next to the upstream note
  "ToDo: Allow external apps to provide a custom target framebuffer". **GL compositing of
  Qt Quick overlays is therefore impossible** — both projectM and Quick would draw into
  the same framebuffer every frame. Overlay and karaoke burn-in is an FFmpeg
  post-process, not a compositing problem. A recording resolution differing from the
  window's is a *readback scale* (`RenderTarget::blitFromDefault`), the one remaining FBO
  use and a copy target by construction. Do not add an FBO as a projectM render target.
- **`FrameGrabber::flipImage` is load-bearing.** `glReadPixels` returns rows bottom-up and
  the encoder uploads them as they arrive. The correct CPU implementation sat dead behind
  an unreachable `useGPUFlip_` branch. Deleting the single call fails the integration test
  with "captured rows are the raw bottom-up readback, i.e. upside down" while the
  non-emptiness test still passes — a mutation check worth preserving, so do not weaken
  that assertion.

## Lyrics serialization and queries

- **Exactly one owner per lyrics format.** `LyricsBridge` owns SRT, LRC and ASS. Two
  formatters drift; a test pins the live bridge's exact output bytes so a second one
  fails. Do not re-add a formatter to `LyricsData` or a free function.
- **The time unit is a parameter, and that is load-bearing.** SRT is milliseconds; LRC
  and ASS are centiseconds. Routing SRT through a centisecond helper quantises twice —
  `1.4567s` is `1457ms` directly but `1460ms` via `146cs` — silently changing shipped
  bytes. Durations are differences of two *absolute* centisecond stamps, not
  independently rounded spans, because per-word rounding compounds (200 words of 0.333 s
  sum to 6660cs where the naive form gives 6600cs).
- **Prove equivalence by differential test in C++, never by a reimplementation.** A
  Python reimplementation of both sides of the old/new expression let one bug through
  precisely because the wrong format string was transcribed into both sides.
- **LRC has no escape syntax, so brackets are substituted, not escaped:** `[`→U+FF3B,
  `]`→U+FF3D, CR/LF→space. Substituting only `[` leaves the file unbalanced, with a
  surviving `]` a tag reader could still truncate at; substituting both makes "every
  remaining ASCII bracket is a real tag delimiter" checkable. SRT is untouched — no
  header, no tag grammar to forge. Do not add a backslash escape to LRC.
- **The context-line implementations diverge in OPPOSITE directions.** `LyricsBridge`
  clamps index −1 to 0 and always shows line 0, while `LyricsSync` returns empty; for
  `getUpcomingLines` it reverses: `LyricsSync` reads −1 as "line 0 is current" and starts
  after it, the bridge reads it as "the whole song is still to come" and includes line 0.
  **Delegating `getUpcomingLines` to `LyricsSync` would drop line 0** from the pre-render
  buffer. Signatures differ too (`int` vs `size_t`), pinned by two `static_assert`s: the
  `size_t` form makes the negative case unrepresentable rather than clamped, which is why
  the pair is not interchangeable. Unifying them needs a per-function product decision
  and a new `LyricsSync` overload, not a refactor.
- **`checkedIndex` is the single bounds gate** across the lyrics query path. Every
  subscript routes through it; do not reintroduce `int`/`size_t` mixing at the QML
  bridge boundary, and do not wrap an index and then defend against the wrap — saturate
  against the real bounds.

## Testing and the build

- **A suite in the CMake source list is not evidence it runs.** This has bitten twice:
  `test_PresetScanner` was compiled into `unit_tests` with no runner, and
  `test_SunoEndpoints` defined `runTestSunoEndpoints` that `test_main.cpp` never declared
  or called — the fail-closed host-allowlist guard had never run, masked by a static
  initializer calling `std::abort()`. Both are declared *and* called from `main()` now. A
  static initializer that aborts to make a suite noticeable is a trap, not a safety net.
- **ctest must be pointed at `build/tests`.** `--test-dir build` discovers zero tests and
  still exits 0. Read the discovered count, not the exit code. Inventory and per-command
  detail: [TESTING.md](TESTING.md).
- **`QOffscreenSurface` is unusable above 1x1 on macOS** — Qt gives it a 1x1 drawable, so
  a larger `glReadPixels` is out of bounds and returns zeros with
  `GL_INVALID_FRAMEBUFFER_OPERATION` (0x506). The GL fixture is a real `QWindow` with
  `setSurfaceType(QWindow::OpenGLSurface)` and an event-loop spin until `isExposed()`. The
  macOS `offscreen` QPA plugin **cannot create an OpenGL context at all**, so the
  headless/GL split is real and must not be collapsed. **A skip is not a pass.**
- **A test-function argument list is replayed against every suite in the binary.**
  `test_main.cpp` therefore runs the GL suite alone when arguments are present; every
  other class would fail with "Function not found". Do not "simplify" that dispatch.
- **Only these 7 `cmake/` modules are in active use and must not be deleted:**
  `CPM.cmake`, `Compiler.cmake`, `Dependencies.cmake`, `FindProjectM4.cmake`,
  `Install.cmake`, `Sources.cmake`, `TargetSetup.cmake` — all included by the top-level
  `CMakeLists.txt`.
- **The `clang-format` gate is diff-scoped, not whole-repo.** Use `git clang-format`. 19
  files indent with tabs, 5 use 2 spaces, 1 uses Allman (`SunoExploreService.cpp`), 83
  carry trailing whitespace on blank lines (clang-format always strips it), and ~1456
  continuation lines wrap well before column 100; a one-time `src/` normalization is the
  prerequisite for a whole-repo gate. Do not restore `ColumnLimit: 0` — only ~184 of
  ~26 000 `src/` lines exceed 100 chars, so the findings are real over-wrapping, and a
  `ColumnLimit: 0` formatter can never enforce width.
- **`CMAKE_OSX_SYSROOT` is not the fix for `clang-tidy`, and is actively unsafe.**
  Measured: adding the SDK the compiler already reports *drops* `/usr/local/include` from
  `/usr/bin/c++`'s search list (6 entries become 5), stripping the project's only route to
  fmt, spdlog, toml++, glm and taglib. The real cause is that `build/compile_commands.json`
  records the *driver* command line, which does not contain what the driver injects — the
  SDK, libc++ and `/usr/local/include` appear only in the `cc1` line. Use the working
  invocation documented in the `.clang-tidy` header.
- **An anchor is only trustworthy if your slugger matches the real one.** Two
  link-checker reports disagreed in opposite directions (one collapsed whitespace, the
  other assumed em-dash stripping left a single hyphen). The long-standing
  `#appendix-a--explicit-conflict-register` anchor is correct — do not "fix" it.
- **Dependabot covers `github-actions` only, and the file says so.** It cannot see the 6
  CPM pins or the 9 `find_package` lookups. Do not add a fabricated ecosystem section to
  imply coverage it does not have.

## Theme tokens

Reasoning per rule: [`THEME-ENGINE-PLAN.md`](THEME-ENGINE-PLAN.md) §3. This is the list of
things that break silently.

- **Seed the theme from `main.qml`'s `Component.onCompleted`, never `Theme.qml`'s own.**
  A singleton in a `qt_add_qml_module` is instantiated lazily and not ordered after
  `SettingsBridge`'s construction, so seeding there produced a stale blue accent that
  looked like the theme refusing to save (T0047). The comment above `applyTheme()` in
  `main.qml` is load-bearing.
- **Every hex crossing the bridge is `#RRGGBBAA` and never passes through Qt's parser or
  `toString()`.** Qt reads 8-digit hex as `#AARRGGBB` and emits it the same way, so
  `#000000FF` — opaque black — becomes fully transparent and the window shows whatever is
  behind it. `Theme.parseRgbaHex()` and `Theme.toRgbaHex()` are a matched pair. A
  colour-only assertion will not catch it: `#000000FF` and `#00000000` have identical RGB.
  `src/util/Color.hpp` is correct; Qt disagrees.
- **Assign `Theme.overrides` wholesale.** Never mutate a member: QML does not reliably
  re-evaluate a binding that reads a member of a `var` object changed underneath it, so
  tokens silently keep the old colours.
- **One apply path: `Theme.applyThemeById()`.** Startup, the Settings selector, the
  picker and reset all go through it. A second one is how the window and `config.toml`
  disagree.
- **No C++ type may be registered under the name `Theme`.** The QML singleton owns it.
  `ThemeBridge` was compiled, linked and unreachable for exactly this reason and was
  deleted (T0055); the catalog is `ThemeCatalog`.
- **A key `ConfigParsers` writes must be in a `CHADVIS_*_FIELDS` table.** `serialize()`
  rebuilds the whole file, so a field missing from the table is dropped on the next save —
  which reads as "the setting reverted".
- **A hex field bound to `text` loses its binding the first time the user types,** and QML
  cannot restore it imperatively; track it with a `Connections` handler on
  `Theme.themeChanged()`. Binding `Theme.accent` (a `color`) into `text` (a `string`) is
  also `incompatible-type` to qmllint — the reason T0047's fix deleted the colour editor.
- **An unknown theme id must not be rewritten into the config.** Resolve it for the run
  and leave the file alone, or a theme that failed to load once (a temporarily unreadable
  file) is erased permanently.

## Suno evidence

These are evidence-discipline rules, not code. The Suno surfaces are capture-derived and
unofficial; [`suno_api/README.md`](../suno_api/README.md) owns which file owns which fact.

- **Naming a captcha provider adds no captcha host to any allowlist.** Clerk auth is
  Cloudflare Turnstile; the suno.com web sign-in UI is hCaptcha; the generation captcha is
  Turnstile v2 with `FORCE_ENABLE_CAPTCHA = false`. Confusing them is how a host enters an
  allowlist that should not carry it.
- **`/v1/verify` is not `/v1/client/verify`, and is still unobserved.** Kept separate in
  four places. Do not merge them, and do not treat one capture of the Clerk heartbeat as
  evidence about the other.
- **`classifyStoredCredential` classifies shape, not sufficiency.** It prefix-matches
  `__client_uat` / `__client` / `__session` against a longest-first table; the ordering is
  for unambiguous *reporting* only (`__client` prefixes `__client_uat`). Whether a jar
  carrying **only** `__client_uat` should be sufficient is open: the master documents that
  cookie as non-secret session-presence metadata, "not a credential". **Do not resolve it
  without a capture.** Cookie names arrive from a user paste and are untrusted: names are
  quoted, values never, and a name failing the charset check or over 64 chars is counted,
  not reproduced.
- **A media form is used when this client can NAME it and DECRYPT it — the
  `content_type == "mp3"` filter is retired, not widened.** The captured
  `m4a-opus`/`progressive` body is ciphertext, so accepting it without decryption would
  write 3.9 MB of noise under an `.mp3` name. The condition is the decryptor:
  `POST /api/mango/rights`, unwrap under `SHA-256` of the request's own token,
  AES-128-CTR over the body, and a container-magic check before the file is put in place
  (`MangoLicense.hpp`, `MangoCrypto.hpp`). A form this client cannot name is refused with
  a reason. Do not add a media form without both halves.
- **`is_download_unlocked` gilds Suno's DOWNLOAD PRODUCT; it is not a veto on the
  stream.** It refused 36 of 40 captured clips and made every play button dead. The meter
  belongs to `GET /api/download/clip/{id}`, which this client never calls; the asset it
  fetches is the progressive stream the account already plays, unsigned, from the captured
  CloudFront host. The flag is read and logged
  (`SunoDownloader::downloadProductLock`), never enforced, and the server refuses for
  itself with 403/401. Pinned from both directions by `test_DownloadEntitlement.cpp`,
  because the "safe-looking" change is putting the veto back.
- **The rights route is the PLAYBACK licence, cached for an hour.** The site calls it when
  a clip starts, behind a 1-request-per-second limiter, caching per clip for
  `CONTENT_KEY_CACHE_TIME = 3600000`; it answers a fully anonymous request, so it cannot
  be spending account credits. `/_sw-mango/passthrough` and `/_sw-mango/manifest.m3u8` are
  not a cheaper route: they are service-worker routes performing this same call, reachable
  only from pages the worker controls. A native client implements the two steps and caches
  the key, or re-asks the licence server once per play.
- **Keep "do not assume array position" for the session selector.** The `sid`-claim
  re-derivation is corroborated by one capture with a single session
  (`last_active_session_id` == `sessions[0].id` == the JWT `sid` claim == the `{sid}` path
  segment). Corroboration of the substitution, not proof for multi-session accounts.
- **A 401 proves route existence and nothing else** — no request, no response body.
  `x-matched-path` plus probe verdicts reach the `[LEAD]` definition by a better oracle,
  but must not be promoted to `[T1]`, and nothing may be wired on them alone. Existence,
  contract and entitlement are three axes.
- **The `Implemented` column is a useful periodic re-audit.** Only a small fraction of the
  route constants in `SunoEndpoints.hpp` are referenced; re-measure rather than trusting
  any count written here, and treat the dead remainder as the real measure of unwired
  captured surface.
- **Recording a secret-shaped string in prose is not a substitute for a commit.** Names
  and values from a user paste are untrusted; see the classifier rule. Treat a prose note
  about a real account, clip or URL as a leak the same way you would the literal.
