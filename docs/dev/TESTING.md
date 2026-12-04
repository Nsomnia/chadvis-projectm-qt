# Testing ChadVis

CTest registers **33** entries: one aggregate `unit_tests` binary (53 sources —
`test_main.cpp` plus 52 suites), **30** standalone unit executables, and two
entries over a *single* `integration_tests` binary — an offscreen QML startup
check and a native-OpenGL framebuffer suite that selects only the GL functions.
A green run is 33 tests. Interactive GUI checks live in [manual-qa.md](manual-qa.md) (MT-001).

## Commands

```bash
./build.sh
ctest --test-dir build/tests --output-on-failure
```

`build.sh` builds incrementally and preserves the existing CMake configuration.
`--rebuild`/`--clean` for a clean tree, `-d`/`--debug` and `-r`/`--release` to pick
a configuration. It takes no `run` argument. Dependency suppliers:
[DEPENDENCIES.md](DEPENDENCIES.md).

### Gotcha: a build directory remembers its Qt

`CMAKE_PREFIX_PATH` is cached, so `--qt` / `CHADVIS_QT_PATH` against an existing
directory used to be ignored and the error named files from the *old* Qt.

- A cached prefix whose `lib/cmake/Qt6/Qt6Config.cmake` is gone is **reconfigured
  in place**; every object stays valid.
- A different Qt *installation* is not a moved prefix (brew Qt and a qt.io SDK of
  the same version ship different feature sets), so `build.sh` reconfigures in
  place too and offers `--rebuild` for a clean tree.
- **Build directories are never parked:** `--rebuild` deletes the old one. Copy out
  any binary you want to keep first.

Qt now comes from **qt.io 6.12.0 under `$HOME/Qt/<version>/macos`** (aqt), with
`~/.zshrc` exporting `CMAKE_PREFIX_PATH`. The Homebrew umbrella, and the reason
`scripts/qt-stitch.sh` existed (T0196), are gone. `build.sh` probes `.qt-stitch`
**last** (a leftover must never shadow a real install) and resolves in order:
env `CMAKE_PREFIX_PATH`, newest `$HOME/Qt/*/macos`, MacPorts, Homebrew, distro prefix.

### Gotcha: `--test-dir build` is a false green

`ctest --test-dir build` discovers zero tests and exits 0, because the generated
`CTestTestfile.cmake` lands in `build/tests/` (configured by `tests/CMakeLists.txt`).

```bash
ls build/tests/CTestTestfile.cmake   # exists
ls build/CTestTestfile.cmake         # does not exist
```

A correct run prints 33 tests and ends `100% tests passed, 0 tests failed out of 33`.
Read the count, never just the exit code.

## The aggregate `unit_tests`

`tests/unit/CMakeLists.txt` builds one binary from 53 sources; `test_main.cpp` declares
and calls all 52 suites. Every aggregate source must be added **twice** — the
`add_executable` list *and* a `runTest*` declaration plus `status |=` call in
[test_main.cpp](../../tests/unit/test_main.cpp) — or it compiles, links and asserts
nothing.

Coverage below is limited to suites whose behaviour is not obvious from the name; the
authoritative list is `test_main.cpp`.

| Source | What it pins |
| --- | --- |
| `core/test_Logger.cpp` | Logger lifecycle. |
| `core/test_ConfigParsers.cpp` | TOML parse and serialize. |
| `core/test_ConfigLoader.cpp` | Every serialized field survives a round trip; `[recording.video]`/`[recording.audio]` stay sub-tables; **no credential in the document or the saved file across three saves**, legacy values still readable; `overlay.enabled` both states; unknown keys dropped; corrupt/malformed/missing input diagnosed, not thrown; `config/default.toml` declares every key the serializer emits. |
| `core/test_FileUtils.cpp` | Filename sanitization. |
| `core/test_Signal.cpp` | Cost model: rvalue emit moves (never copies), lvalue emit copies once per subscriber, `const&` payload not copied. Emit-chain guards: disconnect inside a slot takes effect on the *next* emit; a nested emit does not take the outer chain cleanup; a throwing subscriber does not strand the chain. |
| `core/test_Version.cpp` | `--version` banner pinned to `version.txt`: injected `CHADVIS_VERSION`, exact banner text, no stale `1.0.0`, real binary output. |
| `core/test_Diagnostics.cpp` | `--diagnostics` allowlist exact (7 keys, ordered, no duplicates); no secret/URL/home/config path or env canary in any value; deterministic render; written file matches the report and omits its own path; bad destinations fail with a message. |
| `recorder/test_RecordingPipeline.cpp` | Frame submissions reach the encoder; recorder audio queue drained before and after worker start; sanitized container path from config. |
| `recorder/test_AudioFileDecoder.cpp` | Exact-value PCM from synthesis through `avcodec`/`swresample`; mono source arrives stereo at unity, not `swr`'s −3 dB default; the drained-resample frame count that makes the final flush load-bearing; truncated WAV indistinguishable from short; bounded-queue drop accounting with a worker draining every chunk; real AAC-in-MP4 decoded to completion; soxr only when the library accepted it, with a stated reason otherwise. |
| `recorder/test_RenderQueue.cpp` | Job model and scheduler with no worker, GL, FFmpeg or I/O — which is what lets the concurrency ceiling be *proved*: failure classification (full disk permanent, errno overriding a worker's guess); every state/slug round trip; validation names the rejected field; versioned render receipt (exact round trip, corrupt receipts refused distinctly, **no certifying a short render or non-terminal outcome**); frame-weighted batch progress; FIFO hand-out with retry jumping the queue; premature completion settling as partial. |
| `audio/test_Playlist.cpp` | Selection notification, snapshot lifetime, re-entrant reads, thread contract, shuffle/repeat traversal, skip-while-paused, end-of-track advance, destruction flushing the session playlist. |
| `audio/test_PcmFormat.cpp` | Bit-exact `float` copy including NaN; `int16` scaling exact for *every* input; interleaved stereo order; every rejection named (unsupported format, sample ceiling boundary, destination too small, oversized by one, truncated source). |
| `audio/test_LoudnessAnalysis.cpp` | K-weighted loudness against exact references (full-scale 1 kHz is not zero, −20 dB sine measures −20 LUFS); digital silence gated out, not averaged in; gain exact, 0 dB touches nothing. |
| `visualizer/test_PresetScanner.cpp` | Preset scanning, hoisted author regex across filename shapes and repeated scans, async rescan (pinned generations stay valid, missing publish context falls back to sync, failed scan keeps the published generation). |
| `suno/test_AuthModule.cpp` | JWT, auth headers, file-backed credential store. |
| `suno/test_StoredCredentialClassification.cpp` | Credential-shape classification; diagnostics leak no credential material. |
| `suno/test_CredentialRestoreWorker.cpp` | Restore never blocks on the backend from its constructor thread; concurrent restores coalesce; empty restore reopens the gate; a discarded restore still notifies every waiter. |
| `suno/test_SunoLibraryManager.cpp` | Library refresh waits for an in-flight credential restore instead of reading it as signed out. |
| `suno/test_AuthCoordinator.cpp` | Insecure backend refuses from signed out; secure backend without capture backing refuses; one validated callback then local sign-out; distinguishable keychain read-status mapping. |
| `suno/test_LoopbackListener.cpp` | Ephemeral port binding, valid callback accepted with a fixed page, malformed requests rejected silently, pipelined extra request ignored. |
| `suno/test_OAuthLoginService.cpp` | Transaction entropy/uniqueness, known S256 challenge vector, state-string QML contract, empty launch stays capture-gated without opening a browser, single-flight `begin`, mismatched state rejected, deadline expiry. |
| `suno/test_ClipParser.cpp` | Captured clip and `feed/v3` envelope parsing. |
| `suno/test_DownloadQueue.cpp` | Failure classification, backoff, resume, FIFO concurrency, cancellation, atomic file replacement on injected fake replies. |
| `suno/test_CredentialStorePolicy.cpp` | Platform-free half of `CredentialStore`: each platform selects its backend **only when compiled**; no backend compiled fails closed instead of writing plaintext; `CHADVIS_NO_KEYCHAIN` outranks a working backend (Windows too); every Secret Service failure maps to its own reason in check order; a locked collection beats an absent one; no refusal message claims success or names a file. Plus UTF-8 secret encoding (lone/mismatched surrogates refused, valid pair accepted, secret never echoed) and byte ceilings. |
| `suno/test_SunoDownloader.cpp` | Save/play seam: save-only never touches the playlist; save-and-play selects the download; an existing file is reused without playing; **same-title clips get distinct files**; a live request is escalated, not discarded; a failed download saves nothing and leaves playback alone; both refusals (no captured `mp3`, WAV) happen before anything resolves and say why. |
| `suno/test_SunoEndpoints.cpp` | Endpoint-map invariants, single-`/api` composition rule, allowed URL shapes. |
| `suno/test_BoundedBody.cpp` | The bounded reader is the *mandatory* accessor for a pumped reply: `readAll()` reads empty; the accessor returns every byte, not a prefix; a body exactly at the cap passes while the overflowing byte is detected and never stored; a hostile origin is cut off one byte past the cap mid-stream; each migrated call site names the limit instead of reporting invalid JSON. One reader per live reply, none after sign-out, and a repo check that no call site reads a pumped body directly. |
| `lyrics/test_LyricsPipeline.cpp` | Captured aligned fields and metadata lyrics, invalid payload rejected, sync line selection and clamped progress, empty load terminal, downloader signal after an existing-file jump, search and SRT/LRC export, lazy bridge updates. |
| `lyrics/test_LyricsExport.cpp` | ASS header and lyric golden output incl. `\kf` word timing; non-zero centiseconds survive; braces escaped and newlines neutralised so **a lyric or title cannot forge a header key**; degenerate remote payload still valid; SRT/LRC golden bytes survive non-finite times. |
| `lyrics/test_LyricTiming.cpp` | Reflow exact on a worked example; undo restores a bitwise-identical document after a multi-step drag; plausibility refuses the named violations and accepts a good document; exact serialization round trip. |
| `util/test_PathSafety.cpp` | `sanitizeFilename` as one component, traversal-proof: byte budget never splits UTF-8; composed and decomposed spellings produce one name; titles differing by a combining mark do not collide; Win32 reserved names refused in every spelling **and truncation cannot manufacture one**; traversal yields a bare filename; embedded NUL cannot truncate silently. Plus `parseHexColor` verdicts, a remote `.m3u` line never becoming a track, and `saveM3U` round-tripping titles and durations. |
| `qml_bridge/test_SunoBridge.cpp` | Playlist mutation refusals (T0010); unrecognised `updateType` refused, not guessed into an add; recognised types reach the service unrefused. |
| `core/test_CliArgs.cpp` | Every CLI flag parsing alone; `--headless --record` refused in both orders and via `-r`. |
| `suno/test_SunoAuthFailure.cpp` | Auth-failure classification on the status axis only. |
| `suno/test_SunoDatabase.cpp` | Registration lifecycle, pragmas observed through a second connection, clip round trips. |
| `suno/test_LyricsFetchQueue.cpp` | Deduplication, FIFO fairness when over cap, "still processing" re-entry. |
| `suno/test_DownloadEntitlement.cpp` | The download-product lock is reported, never enforced: a locked clip still transfers, the notice claims no quota, and the format/status/on-disk branches are unchanged. |
| `suno/test_SunoWorkspace.cpp` | Workspace refusal kinds and the honest-state suite. |
| `visualizer/test_PresetBridge.cpp` | A filtered row selects and favourites *itself*, never slot 0 (the `T0002`/`T0003` regression guard). |

Set difference, verified: the 53 aggregate sources plus the 30 standalone sources are
exactly the 83 `.cpp` files under `tests/unit/`. No compiled-but-unrun TU, no
static-initialization hooks. That exactness is new: `visualizer/test_PresetManager.cpp`
was declared nowhere and never built until T0306 wired it, together with the visualizer
audio tap suite added for T0322. Two shapes were removed and must not return: a suite in
`CMakeLists.txt` with no `runTest*` entry (`test_PresetScanner` — assertions never
executed), and a suite that ran from a static initializer and `std::abort()`ed
(`test_SunoEndpoints` — the fail-closed host guard had never run, and the abort masked
it as a process kill). Both are declared and called from `main()` now.

## Standalone executables

30 targets with their own `main()` register individually. Anything needing a QPA
platform plugin runs under `QT_QPA_PLATFORM=offscreen`: `test_ThemeQml`,
`test_RenderExecutor`, `test_SunoNotificationService`, and the eight Suno service
tests (`test_SunoPlaylistService`, `test_SunoGenerationService`,
`test_SunoClipDetailService`, `test_SunoPersonaService`, `test_SunoModelCatalog`,
`test_SunoLibrarySectionService`, `test_SunoCoverArtService`,
`test_SunoMcpClient`) — `QTEST_MAIN`'s `QGuiApplication` aborts headless without it.
`test_RenderExecutor` and `test_OffscreenRenderSpike` carry a 180 s timeout;
`test_OffscreenRenderSpike` needs a real GL drawable. `test_HttpPolicy` and
`test_RenderExecutor` also carry the `TSAN_OPTIONS` block
(`abort_on_error=0:halt_on_error=0:exitcode=66:suppressions=cmake/tsan.supp`).

## `integration_tests` and `integration_gl_tests`

Both entries run the same binary (`tests/integration/CMakeLists.txt`, sources
`test_main.cpp` + `test_ProjectMFramebuffer.cpp`), differing only in environment and
selected functions. Named functions run **only** the GL suite (`test_main.cpp`'s
argument dispatch); replaying them against the QML class fails with "Function not
found".

**`--tests` never rebuilds this binary** — `build.sh` excludes it from the `--tests`
list, so after any edit under `tests/integration/` a green run proves nothing.

```bash
./build.sh --target integration_tests          # rebuild this target only
./scripts/check-integration-fresh.py           # exits 1 naming the stale source
```

`check-integration-fresh.py` compares every profile's binary against
`tests/integration/` sources; `guards.yml` runs it. A full `./build.sh` also rebuilds
it, at a price the everyday loop should not pay.

### `integration_tests` — offscreen QML startup and render

Registered with `QT_QPA_PLATFORM=offscreen` (`tests/integration/CMakeLists.txt`), no
display needed. `mainQmlLoadsAndRenders()` (`tests/integration/test_main.cpp`) is a real
test:

1. Loads the shell through `loadShell()`: a real `vc::AudioEngine`, the real bridges in a
   fresh `QQmlApplicationEngine`, and `qrc:/qt/qml/ChadVis/src/qml/main.qml`.
2. Requires a `QQuickWindow` root that is `isVisible()` and `isExposed()` within a
   3-second retry window.
3. Grabs the window and requires a non-null frame with non-zero width and height.

The entry also runs the GL functions, and on macOS offscreen **all of them skip with a
stated reason**: the `offscreen` plugin cannot create an OpenGL context
(`This plugin does not support createPlatformOpenGLContext!`, detected by the GL
fixture). A green run therefore proves
the QML module loads, instantiates and produces a frame — **not** the visualizer's GL
context and not the recorder.

### `integration_gl_tests` — native-OpenGL framebuffer suite

Same binary under the platform's **native** plugin (`cocoa` on macOS), no
`QT_QPA_PLATFORM`, 120 s timeout, selecting exactly these 10 functions:

| Test | What it pins |
| --- | --- |
| `engineDrawsIntoDefaultFramebuffer` | After 30 rendered frames the default framebuffer holds a picture — a non-black byte count, not a `!frame.isNull()` check that solid black would pass. |
| `engineIgnoresAnFboBoundAsDrawTarget` | With an FBO bound as draw target, the FBO reads back **0** non-zero bytes and the default framebuffer reads back a picture. |
| `rendererRecordingPathDeliversPixels` | The renderer's own capture path emits a full-size frame with non-zero bytes, not the FBO's own clear colour. |
| `renderingRestoresTheCallersGlState` | `renderFrame()` returns the caller's viewport, scissor, colour mask, blend factors/equations, depth func/mask, cull and framebuffer bindings (the `GlStateGuard` contract). |
| `capturedFramesAreFlippedIntoTopDownRows` | Capture row 0 is the raw `glReadPixels` bottom row — the frame is top-down. |
| `firstRenderEmitsAFrame` | The first `render()` after `startRecording()` emits exactly one frame. |
| `stopRecordingDrainsTheLastFrame` | `stopRecording()` after 3 renders still delivers the last frame. |
| `encodedFileContainsTheVisualizerPicture` | 45 frames through the real recorder produce an H.264 MP4 decoding to a 256x256 stream whose brightest frame has lit pixels — the one test that would catch an encoder fed an empty buffer. |
| `recordingAtADifferentResolutionIsScaled` | A recording resolution differing from the window's is scaled on readback, so the encoder is never fed a wrongly sized buffer. |
| `liveWindowCapturesFrames` | The real `VisualizerWindow` (own context, expose event, render timer, buffer swap) captures a full-size non-black frame. |

**A skip is not a pass.** These are the only automated proof of the recorder's
framebuffer path; when you touch the recorder, the visualizer renderer or projectM:

```bash
ctest --test-dir build/tests -R integration_gl_tests --output-on-failure
```

Read any skip reason. "QOpenGLContext failed to create; this QPA plugin cannot provide
a GL 3.3 core context" means a headless session with no usable plugin; the tests need a
real drawable because `QOffscreenSurface` is unusable here — macOS gives it a 1x1
drawable, so any larger readback is out of bounds and returns zeros
(`tests/integration/test_ProjectMFramebuffer.cpp:68`). Video-page behaviour, window
embedding and persistence still need the real GUI session
([manual-qa.md](manual-qa.md)).

## Outside ctest: two checks run by hand

| Check | Command | Why not a CTest entry |
| --- | --- | --- |
| QML lint | `./scripts/lint-qml.sh` | Runs the build's own `project_lib_qmllint` target, so it needs a configured build; direct `qmllint` cannot resolve the tree's relative imports. |
| Theme contrast | `python3 scripts/check-theme-contrast.py` | Needs neither Qt nor a build: re-implements `Theme.qml`'s ramp and WCAG luminance in Python over `src/qml/styles/ThemeDefinitions.qml`. Non-zero exit on a gated pair failure; `--suggest` prints measured replacements. Answers "is this legible", not "does this look right" (that is MT-001-G). |

## Running one suite

```bash
./build.sh
ctest --test-dir build/tests -R unit_tests --output-on-failure
./build/tests/unit/unit_tests                                   # all 52 suites
./build/tests/unit/test_HttpPolicy                              # one standalone target
QT_QPA_PLATFORM=offscreen ./build/tests/unit/test_RenderExecutor
QT_QPA_PLATFORM=offscreen ./build/tests/integration/integration_tests
ctest --test-dir build/tests -R integration_gl_tests --output-on-failure
```

## Sanitizer lanes

```bash
./build.sh --tsan --tests  && ./build.sh --tsan --safe   # data races
./build.sh --asan --tests                                # --safe misses the GL surfaces
./build.sh --ubsan --tests
```

Each profile has its own build directory, so `--fast` and `--asan` coexist.

- **`detect_leaks` is not supported on macOS.** `ASAN_OPTIONS=detect_leaks=1` aborts
  ASan at initialization with one line and kills every test, which reads as N failures
  and is one. Omit it here; LeakSanitizer runs on Linux and `.github/workflows/asan.yml`
  keeps that coverage.
- **`--safe` does not reach what matters for ASan.** `SAFE_TESTS` in `build.sh` lists
  the 12 headless-safe entries in `scripts/safe-tests.txt`; `integration_tests` and
  `integration_gl_tests` are deliberately excluded. The ASan lane needs them:
  `ctest --test-dir build-asan/tests --output-on-failure -j2` runs all 33.
- Three outcomes: `exit 0` clean; `exit 66` (TSan) or `exit 67` (ASan) findings worth
  reading; **anything else means the lane itself broke** (sanitizer init failure,
  SIGABRT) and is never "clean". The workflows print which happened.

## Scope notes

- No Qt Widgets menu bar and no separate full-window projectM stage: the projectM
  surface is the native window embedded in the Video page. See
  [ARCHITECTURE.md](ARCHITECTURE.md) and [../integration/PROJECTM.md](../integration/PROJECTM.md).
- **Create has no `B-Side Chat` tab.** `src/qml/views/CreateView.qml` declares no tab
  strip; its Modal/Orpheus routes stay `[LEAD]`, matching
  [../user/USAGE.md](../user/USAGE.md). Do not reintroduce the claim or ship the tab
  until a direct capture promotes those routes.
- Generation is intentionally disabled in the Create UI until a supported CAPTCHA token
  flow exists, so no automated test may assert a successful generation round trip.
- A new test needs an `add_test()` call in `tests/unit/CMakeLists.txt`; a source file
  alone produces a binary CTest never runs — the same false green as the wrong
  `--test-dir`, and the aggregate target has its sharper version above.
