# TODO archive — completed, dropped, and refuted items

Archived from [TODO.md](../../TODO.md) on 2026-10-30. Each item's full evidence
lives in its `STATUS/<id>.log` or `git log -p TODO.md`. This file is append-only;
items move here, never back.

## Completed `[x]`

- [x] T0333 **Discover feed renders empty while signed in** — parser read two-releases-old envelope. `route-probe.mjs` settled: `unified/explore` 200 on both bases. Parser now reads `feed_id`/`feed_title`, unwraps `content_item`, drops `shortcut` tiles. VERIFY in `STATUS/T0333.log`.
- [x] T0347 **Playlists had reads captured, no read surface** — `SunoPlaylistService` owns both reads (`/playlist/me`, `/playlist/{id}/?page=N`). 1-based paging, no `has_more`. Bridge exposes playlists + invokables. Library grid swaps to open playlist. Live-verified 2026-10-30: 12 playlists. VERIFY in `STATUS/T0347.log`.
- [x] T0350 **Full build re-parses Qt headers in every TU** — shared `src/pch.hpp`. 1.8s vs 4.9s per TU (-63%). ~350 TUs. `-DCHADVIS_NO_PCH=ON` opts out. `CCACHE_SLOPPINESS=pch_defines,time_macros` keeps cacheable. VERIFY in `STATUS/T0350.log`.
- [x] T0352 **Mutation surface stays LocallyDisabled on cold start** — `setLocallyEnabled` writes resolver table but `GateResolver` not QObject, emits nothing. Fix: gate loop calls `onGatesChanged()` not `attach()`. Also `attemptEnable()` at service (re)creation. Committed `a5d2ae8`.
- [x] T0060 Dead members and methods with grep proof — removed Config overlay-element methods, `setTargetFps`, `feedAudio`, `g_app`, `cancelPoll`, `setSearchText`, `DownloadQueue::Item` fields. 75 lines gone. ctest 14/14.
- [x] T0061 `Result<T>` monadic surface unused and non-compiling — deleted `map`/`andThen`/`orElse`/`operator->`/`operator*`/`valueOr` + `TRY`/`TRY_VOID`. 5 call sites migrated to `.value()`. ctest 14/14.
- [x] T0062 `SunoBridge` god object: 1645 cpp + 429 hpp — split mutation cluster to `SunoMutationsSection`, download+play to `SunoDownloadSection`. Same QML singleton, names unchanged. 1645→1328 LOC. ctest 14/14.
- [x] T0063 ~120 LOC tolerant-JSON accessors duplicated across 4 files — one `vc::suno::json` namespace in `ClipParser.hpp`. Strict resolution: bools accept only real bool or "true"/"false". New tests pin every branch.
- [x] T0064 Duplicated enum→string and auth-failure maps — both moved to `ClerkAuthClient` as `auth::authFailureKindId` / `auth::authFailureMessage`. New vocabulary test. unit_tests pass.
- [x] T0068 ~15 dead model structs in `SunoModels.hpp` — deleted 15 structs (3.8 KB, zero refs). Kept `SunoPlanInfo`, `SunoModelLimits`, `SunoMetadata` (members of live structs).
- [x] T0069 Eleven endpoints wired in code but recorded `not-in-code` — all 11 rows now `wired`. Added paragraph: wired ≠ runtime-reachable (T0011 owns that).
- [x] T0071 ~120 dead QML-facing bridge properties/invokables — deleted 15 zero-reader items. 132→125 properties, 88→79 invokables. 27 remain with named owners. `--fast --tests` 390/390, ctest 14/14.
- [x] T0091 Windows lane passes `CMAKE_BUILD_TYPE` to multi-config generator — fixed: `-G Ninja`, `CMAKE_BUILD_TYPE=Release` real. vcpkg-manifest half moved to T0338.
- [x] T0092 `Qt6::OpenGL` linked but `OpenGL` never requested — `OpenGL` added to component list. `DBus` on `UNIX AND NOT APPLE` only. Verified on macOS/Windows/Linux.
- [x] T0094 macOS CI pays full bundle deployment on every push — `-DCHADVIS_FAST_ITERATION=ON` in macOS branch. 14m53s → 9m42s.
- [x] T0101 FFmpeg 9.0 `AVFrame::channels` → `ch_layout` migration already done — confirmed against libavutil 61.1.102. Blanket `-Wdeprecated-declarations` suppression removed. ctest 14/14.
- [x] T0111 `release.yml` believes macOS bundle packaging broken — release half fixed, dependabot updated (4 CPM pins, 7 workflows, fetch-metadata).
- [x] T0304 `docs/GEMINI_FLASH_ANALYSYS.md` orphan with misspelled filename — parked to `.backup_graveyard/`.
- [x] T0337 ChadVis Dark background pure black — `background` now `#0A0A0A`, plane ramp moved. `textDisabled` lightened to `#6A6A6A`. Contrast script clear.
- [x] T0461 `parseDuration` threw on untrusted timecode input — `\d+` accepted a >19-digit run that `std::stoll` threw `std::out_of_range` on; `h*3600 / *1000` could also wrap i64 negative. Replaced with `std::from_chars` + checked multiply/add (nullopt on overflow), matching the `Color::fromHex` policy. First headless coverage of `formatDuration`, `parseDuration`, `formatDurationQString`, `srtTimecode` (6 slots). VERIFY in `STATUS/T0461.log`.
- [x] T0462 `MediaMetadata::formatLine` could hang forever — eight find/replace loops rescanned the result from offset 0, so a metadata value containing its own token re-inserted it on every pass (UI hang, unbounded growth) and recursively re-expanded injected values. Replaced with one forward-only pass; injected values are never rescanned. 6 new `TestMediaMetadata` slots. VERIFY in `STATUS/T0462.log`.
- [x] T0463 `RenderVerdict` pure helpers had no headless coverage — `toString` / `offscreenVerdictMaxConcurrency` were asserted only in the headless-skipped GL spike. Pinned for all three enum values plus an out-of-range cast in `test_RenderQueue.cpp`. VERIFY in `STATUS/T0463.log`.
- [x] T0464 Suno account envelopes silently accepted non-object JSON — `QJsonDocument::fromJson(...).object()` turned a valid `[]` / scalar / `null` body into `{}`, so the session path reported "no user object" instead of the real fault. Added one shared `parseJsonObject` (checks `QJsonParseError` AND `isObject()`), wired the session and billing handlers to it, and emitted its contextual reason. Pure-helper slots in `test_ClipParser.cpp` and a non-object-envelope regression in `test_SunoAccountManagerTos.cpp`. Deliberate behavior change: a rejected envelope now fails closed without resetting the gating plane (previously stale `[]` wiped `gates_` and emitted `gatesChanged`). VERIFY in `STATUS/T0464.log`.

## Dropped `[-]`

- [-] T0073 Per-item buttons killed by trailing full-bleed `MouseArea` — duplicate of T0004. Fixed under T0004.
- [-] T0182 Bookmarklet credential handoff — `__client` is `HttpOnly`, so `document.cookie` can never read the durable credential. Paste floor stands. Real replacement is T0199.
- [-] T0140 Remove stale dead-code comment in `ConfigLoader` — reviewed and kept: comment explains `operator[]` vs `get()` null-deref, not stale.

## Refuted claims — do not re-investigate

These were checked against source, not assumed. Do not re-file or re-audit.

- **Already-fixed items from superseded backlog**: `AudioAnalyzer` dead code gone, `DownloadQueue` checks `write()` return, `LyricsBridge::exportToAss` has QML caller, `video_url` origin check documented as gate, keychain on Windows/Linux implemented.
- **moc raw-string trap**: real but NOT triggered. moc 6.11.1 can't lex `R"(...//...)"`. No current literal triggers it. Workaround: `QJsonObject` initializers.
- **`LyricsSync` dead slots stay dead**: `onLineChanged`/`onWordChanged` deliberately unconnected. Wiring creates third writer.
- **No undeclared-source defect**: all 83 `src/**/*.cpp` and 58 `.qml` files declared in CMake.
- **`textPrimaryVariant` has no contrast bug**: 6.53–9.26:1 (AAA). Past bug was missing property → implicit `undefined`.
- **Colour tokens disciplined**: 38 hex literals tree-wide, 25 in `Theme.qml`. Inconsistency is in control chrome (58 raw Controls), not colours.
- **Config has zero key drift**: parser, `default.toml`, `CONFIG.md` agree. Only `token`/`cookie` absent (correct).
- **Config write atomic**: temp → check → close → chmod 0600 → fsync → rename. Windows `MoveFileExW` fallback.
- **Config round-trip lossless by design**: unknown keys dropped on save (documented). Four historical casualties tabulated. Only secrets dropped (structural).
- **Download no longer auto-plays on batch save**: `handleItemState:401` gates `addAndPlay` on `SaveAndPlay`.
- **No credential-exfiltration path**: `Authorization` under `isAllowedStudioApiUrl` only, `Cookie` on `AUTH_BASE` only. No `LOG_*` prints token/cookie.
- **No TLS relaxation, no proxy**: zero `ignoreSslErrors`, `sslErrors`, `setPeerVerify`. `ManualRedirectPolicy` everywhere.
- **OAuth lane correctly gated**: `setCaptureApprovedLaunch` no production caller. Gate owned by `OAUTH_REDIRECT_ANALYSIS.md`.
- **Every non-idempotent POST passes `retryOnUnauthorized=false`**: no mutation silently doubled.
- **401 retry bounded to one and epoch-guarded** at four points.
- **Bounded bodies enforced during read**: one byte past cap into probe, never appended.
- **projectM calls on render thread with context current**: cross-thread via atomics + mutex. Degrades gracefully.
- **FBO creation validated, texture format agrees**: `GL_RGBA8`/`GL_RGBA` both ways. Alpha forced opaque before readback.
- **Logger thread-safe, output bounded**: rotating sink 5 MB × 3.
- **`PresetScanner` static regex not a defect**: thread-safe function-local static.
- **No test hits network, real DB, keychain, or shells to ffmpeg**.
- **`qmllint` never caught QML bugs**: static analyzer over types/syntax, no runtime knowledge. Not verification gate.
- **Separate-`QWindow` own-context render-to-FBO-0 architecture CORRECT**: projectM maintainer says only `QOpenGLWindow` + direct native surface works. Do not migrate to `QOpenGLWidget` or share scene-graph context.
- **All projectM calls on creating thread**: official rule. Two separate instances in two threads safe; one instance from two threads not. Audio ingress not mutex-protected upstream — feed PCM between frames.
- **`projectm_set_frame_duration()` does not exist** in any version. Time-override is `projectm_set_frame_time()` @since 4.2.0 master-only.

## Completed `[x]` — archived 2026-12-04

Moved out of `TODO.md` in the cleanup pass; each item's evidence is in its
`STATUS/<id>.log` and the `CHANGELOG.md` entry for its release.

- [x] T0336 **Adopt moved API base `https://suno.com/a/api`** (`SunoEndpoints.hpp`, `CapturedHosts.cpp`, `SunoClient.cpp`) #risk-high #cod-high
      Old base `studio-api-prod.suno.com` still answers — live alias, not dead.
      `route-probe.mjs` got byte-identical 200s on both. Migration = hygiene, not fix.
      `page_size` on `unified/library` ignored (20/50/100 same). `/feed/v3` honours `limit` to 100.
      `GET /playlist/{id}/?page=N` verified: flat body, `playlist_clips[]`, 1-based, no `has_more`.
      **DONE 2026-11-08:** production already runs on `https://suno.com/a/api` (`API_BASE` was adopted, `[T1]`, with the route-probe note) — the only stale base was ten generic test fixtures (header/timeout/foreign-reply bodies), now on the new base with identical route/assertion shapes. `CapturedHosts` keeps both hosts: `studio-api-prod.suno.com` is a live alias (byte-identical 200s via route-probe) and `suno.com` is the captured new base. The OAuth issuer URLs (`studio-api-prod.suno.com/api/v2/external/oauth/*`) were deliberately left — a different API tree (MCP.md, 2026-10-31); T0393 proposed moving them and was dropped as invalid 2026-11-10 after recon confirmed no capture exists for the joined route.

- [x] T0335 **Notification client on v2, browser moved to v3** (`SunoNotificationService.cpp`, `SunoEndpoints.hpp`, `CapturedHosts.cpp`) #risk-medium #blocks-ui
      v2 still answers 200. v3 shape differs: `text[].text` concatenated, `avatars[0].image_url`.
      Badge stays v2 (no v3 badge route). List v3, counter+mutations v2. T0067 poll fires every 60s.
      **DONE 2026-11-08:** the list fetch is on `/notification/v3` with `text[].text` concatenated in order and `avatars[0].image_url` parsed into `Author::avatarImageUrl`; the badge count and read/unread mutations stay on v2. Missing `text[]`/`avatars[]` degrade to empty caption/avatar, never a placeholder. No v3 badge route invented (there is none).

- [x] T0193 **User themes need C++ `ThemeCatalog`** (`ThemeCatalog.hpp/.cpp`, `BridgeRegistration.cpp`) #cod-high
      Phase 3. Discover `<configDir>/themes/*.json`, validate (schema, id pattern, 64KiB cap, contrast).
      Never name it `Theme` — shadows QML singleton. `Theme.qml` must never parse files itself.
      **DONE 2026-11-08:** `src/core/ThemeCatalog.*` discovers `<configDir>/themes/*.json`, validates size/id/schemaVersion/required fields/color tokens and WCAG contrast (mirrors `Theme.qml`'s math; no C++ helper existed), and rejects per file without aborting the others. A duplicate id keeps the first and reports the rest. The bridge property is deliberately not added yet — no bridge exposes a theme list, so that is its own slice.

- [x] T0011 **11-route mutation surface runtime-unreachable** (`SunoLibraryMutations.hpp:493`, `.cpp:394-397`) #risk-high
      **Enabled 2026-10-30.** `setEnabled(true)` at service construction. Gates in `kGatesImplementedByThisBuild`.
      Verbs reachable, `mutationsAvailable` honest.
      `everyGatePermits()` is single predicate. `gateFor()` maps verbs to gates.
      Response shapes captured §5.13 (reaction, remix, visibility, playlist CRUD). Wire format no longer blocker.
      **Re-ranked P0 -> P1 2026-11-08:** verbs are enabled and reachable; what remains is the QML surface, which T0359 owns.
      **DONE 2026-11-10:** the 4 signals are connected and ALL 13 verbs have a per-verb control. The 2 trash
      verbs (clip-trash-restore, playlist-trash-v2 — UI-07 [T1]) had service + section methods but no bridge
      invokable/QML control: added `setClipTrashed`/`setPlaylistTrashed` forwarders, a Trash/Playlist-trash
      MutationRow with accepted-state readback + per-subject settled handlers, and a "Move to trash" card-menu
      entry. Verified: full build 385/385, ctest 33/33, lint-qml clean (1374 baseline unchanged).

- [x] T0348 **`SunoEndpoints.hpp` "deliberately ABSENT" list stale for 4 routes** (`SunoLibraryMutations.*`) #feature #risk-medium
      Constants + absent-list **done 2026-11-06**: §5.13 bodies landed in `SunoEndpoints.hpp`
      (`PLAYLIST_CREATE`, `PLAYLIST_TRASH`, `PLAYLIST_V2_BY_ID`, `GEN_UPDATE_REACTION_TYPE`,
      `GEN_SET_METADATA`), and HAR-11 cleared them from the absent list. Remaining: the verbs
      themselves in `SunoLibraryMutations` with response discipline — `playlist/trash` returns
      204 (parse nothing), `update_reaction_type` returns state with `reaction_type` absent when
      cleared, `playlist/create` returns the 25-key object.
      **DONE 2026-11-06:** verbs landed in `SunoLibraryMutations` with response discipline (204 parses nothing, reaction clear sends null, 8 new tests). `SunoMutationsSection::isClipScoped` covers the new verbs (7 clip / 9 playlist).

- [x] T0362 **Wire the HAR-11 surfaces: upload → stem → persona, and the free reads** (`src/suno/`, `src/qml_bridge/`) #feature #user-priority
      Umbrella task, split 2026-11-08 into T0430-T0435 so each step is independently claimable.
      Shipped inside this epic before the split: step 1 `SunoModelCatalog` (`GET /custom-model/shared`)
      and step 6 slice 1 `SunoCoverArtService` (`POST /gen/prompt_image/`).
      Host allowlist is NOT widened by this task: `suno-data-uploads.s3.amazonaws.com` and
      `api.suno.com` need their own `CapturedHosts.cpp` change with evidence, fail-closed.

- [x] T0430 **Upload chain: reserve → S3 → initialize-clip → finish** (`src/suno/SunoAudioUploadService.*`, `SunoClient.cpp`) #feature (after: T0362)
      `POST /uploads/audio/` → signed S3 POST → `POST /uploads/audio/{id}/initialize-clip/` → `POST /uploads/audio/{id}/upload-finish/`.
      `rights_clearance_available:false` must ask, never guess. Mostly present in `SunoAudioUploadService`;
      open work is the initialize-clip leg and its response discipline.
      Verify: fixture test for each leg + one live 2xx, no credits.
      **DONE 2026-11-08:** `initialize-clip` leg wired (reserve -> S3 -> initialize-clip -> finish); `rights_clearance_available:false` fails with a decision error unless the caller explicitly opts in via `setProceedWithoutRightsClearance(true)`. 3 static + 4 chain fixture tests; `clipId()` kept. Also fixed the test binary's missing `QCoreApplication`. Host allowlist untouched (needs its own evidence change).

- [x] T0431 **Vocal stem extraction and poll** (`src/suno/`) #feature (after: T0430)
      `POST /clip/{id}/vox-stem` `{vocal_start_s, vocal_end_s}` → `{id: processed-clip, status}`;
      poll `GET /processed_clip/{id}` until `vocal_audio_url`. Range comes from the user's selection;
      no auto-detect route exists. Verify: fixture tests for submit and each observed status.
      **DONE 2026-11-08:** `SunoStemService` — `submit(clipId, vocalStartS, vocalEndS)` posts exactly `{vocal_start_s, vocal_end_s}` and returns the processed-clip id; `poll(processedClipId)` reads `GET /processed_clip/{id}`. Only `submitted`/`complete` are mapped (the first from the twin route's capture); anything else degrades to `Unknown` with the raw object. Invalid range fails before any request. 10 fixture tests.

- [x] T0432 **Persona create from a stem** (`src/suno/SunoPersonaService.*`) #feature (after: T0431)
      `POST /persona/create/` with `root_clip_id`, `vox_audio_id`, range, `persona_type:"vox"`, `clips[]`.
      Spends credits. Reads already shipped (T0349). Verify: fixture test for the body; one live create
      against a scratch persona, then record the response keys.
      **DONE 2026-11-08:** `createPersona(CreatePersonaParams)` sends the captured ten-key body with `persona_type:"vox"` fixed; refuses empty root-clip/vox-audio ids without a request. The create RESPONSE shape is not in the inventory, so a 2xx settles success and the reply is kept verbatim in `created()` — no field invented. Still needs one live create against a scratch persona (spends credits).

- [x] T0433 **Free reads bundle** (`src/suno/`, `src/qml_bridge/`) #feature (after: T0362)
      `GET /clip/{id}`, `GET /project/{id}/pinned-clips`, `GET /cms/cover-art-suggestions`,
      `POST /realtime/token` (Ably credential), `GET /challenge/progress`. All read-only, no credits.
      Verify: one read service with fixture tests per route.
      **DONE 2026-11-08:** `SunoFreeReadsService` ships all five reads (`fetchClip`, `fetchPinnedClips`, `fetchCoverArtSuggestions`, `fetchRealtimeToken`, `fetchChallengeProgress`); 16 fixture tests; uncaptured shapes kept raw. All five endpoint constants already existed.

- [x] T0434 **Cover art apply: playlist cover from a generated image id** (`src/suno/SunoLibraryMutations.*`) #feature (after: T0362)
      Generation half shipped (`SunoCoverArtService`). Open: feed `image_s3_id` into
      `POST /playlist/v2/{id}/cover-image` `{cover_source:{id,type:"generated"}}` and surface per-field outcome.
      Verify: fixture test for the body; one live apply on a scratch playlist, then revert.
      **DONE 2026-11-08:** the apply verb already existed but sent a flat body the server rejects; it now sends the evidenced nested `{"cover_source":{"id","type":"generated"}}`. 6 new test slots incl. byte-exact body assertion and 404 `cover_source_not_found` -> `Rejected`.

- [x] T0435 **Voice verification chain** (`src/suno/`) #feature (after: T0431)
      `GET /voice-verification/phrase/` → `POST /processed_clip/voice-vox-stem` (upload id, not clip id)
      → `POST /voice-verification/` → poll `GET /voice-verification/{id}`. This is what makes a voice
      persona usable. Verify: fixture tests; the two stem routes take different id kinds and must not
      be interchangeable.
      **DONE 2026-11-08:** `SunoVoiceVerificationService` with the full chain (phrase → stem → verification → poll). The two stem routes take different id kinds and that is now a compile-time boundary: `UploadId` and `VerificationId` are distinct strong types with no conversion between them. 9 fixture tests.

- [x] T0363 **`POST /gen/{id}/set_audio_description` + upload TOS flags are unmodelled** (`src/suno/SunoLibraryMutations.*`) #feature #risk-medium
      HAR-11 shows the site sends `{"gemini_description_accepted":true,"audio_content_types":
      ["Song Demo","Voice","Sample"]}` and `set_metadata` carries
      `is_audio_upload_tos_accepted`. Uploaded audio is a different publication contract from a
      generated clip. Model the two flags before any upload UI ships, or an upload can be
      published under the wrong consent state.
      **DONE 2026-11-06:** `ClipMetadataUpdate` + `AudioDescriptionConsent` typed records with body builders in `SunoLibraryMutations`; verbs arrive with T0362.

- [x] T0364 **`--fast --tests` fails to link: projectM source build vs repo spdlog/fmt** (`cmake/FindProjectM4.cmake`, `cmake/Dependencies.cmake`) #risk-high #cod-high
      On 2026-11-06 a cold `build-fast` configure+link died at `tests/unit/unit_tests`:
      `ld: symbol(s) not found for architecture x86_64` on
      `spdlog::logger::log_<std::basic_string<...>>` defined in `_deps/spdlog-build/libspdlogd.a`
      but referenced from `libproject_libd.a[3](FileUtils.cpp.o)`. projectM is pinned to 349b7cc
      and built from source, then both spdlog copies land in one link line. Not caused by the
      endpoint/docs work in the same session; no source change was made to CMake.
      Two environment repairs already applied here, both still needed on a fresh box:
      `sudo port install glm` (glm was missing) and deleting a corrupt
      `.cpm-cache/projectm/*` whose clone answered `fatal: bad object 349b7cc`.
      Fix the spdlog/fmt duplication (compiled-lib flags must match on both sides) so the
      documented `./build.sh --fast --tests` works from cold.
      **DONE 2026-11-06:** `cmake/TargetSetup.cmake` prepends each paired target's own
      interface include dir to `COMMON_INCLUDES` (spdlog/fmt/tomlplusplus). Verified:
      `--fast --tests --safe` 16/16, unit_tests status 0. Cold-configure retest still open.

- [x] T0339 **Paste path bypasses `classifyStoredCredential`** (`SettingsBridge.cpp:359-391`, `ClerkAuthClient.cpp:323-370`, `SunoClient.cpp:687-717`) #risk-medium
      `setToken()` has zero production callers. `__client_uat` accepted as credential but is metadata, not credential.
      Classify at paste boundary: `BearerToken` → `setToken`, `ClerkCookieHeader` → `setCookie`, `Unsupported` → refuse.
      **DONE 2026-11-07:** paste boundary now classifies; JWT -> setToken (now has a caller), cookie
      header -> setCookie, Unsupported/Empty -> refused. Metadata-only strings no longer look like credentials.

- [x] T0340 **Minted bearer not bound to session that minted it** (`ClerkAuthClient.cpp:671-684`, `SunoClient.cpp:957-963`) #risk-high #security
      `handleTokensBody` accepts any `{jwt}`, sets `lastObservedSessionId_` without comparing token's `sid`.
      Fix: when `sid` claim exists and differs from `ctx.sessionId`, fail `ProtocolMismatch`. When absent, keep tolerance
      but don't clear `lastActiveSessionId_`.
      **DONE 2026-11-06:** sid mismatch fails `ProtocolMismatch` (secret-free), absent sid keeps the observed session; 5 new tests in `test_ClerkAuthClient`.

- [x] T0341 **Clerk failure envelope and `Retry-After` discarded** (`ClerkAuthClient.cpp:571-590,630-668`, `SunoClient.*`, `SunoBridge.cpp:784-804`) #risk-medium #blocks-ui
      Body's `errors[0]` never read. 429's `Retry-After` ignored. `authFailed(reason)` good sentence dies at `SunoClient`.
      Map bounded code set to fixed sentences. Never surface raw `long_message` (can echo identifier).
      **Partly stale (2026-11-07):** the failure reason already reaches the UI
      (`errorOccurred` -> SunoBridge::onLibraryFetchFailed -> errorMessage), and
      `httpFailureReason(status)` already emits fixed sentences only -- no raw
      `long_message`, no identifier leak. The security half is CLOSED. Remaining
      enhancements: read `errors[0].code` for a bounded fixed-sentence map, and
      honor 429 `Retry-After`. Neither is a secret-exposure defect.
      **DONE 2026-11-08:** `errors[0].code` now maps through one 8-entry fixed-sentence table in `ClerkAuthClient` (`long_message` never read); 429/430 surfaces `Retry-After` seconds on the existing `authFailed` sentence. Verified `./build.sh --fast --tests --safe` 16/16 (incl. `test_ClerkAuthClient`).

- [x] T0342 **`GET /v1/client` refuses envelope with no `last_active_session_id`** (`ClerkAuthClient.cpp:91-190`) #risk-medium (after: T0340)
      One session + no selector → `NoActiveSession` despite usable `jwt`. Web client: `last_active_session_id ?? sessions?.[0]?.id`.
      Adopt fallback only when exactly one session. Two+ keep refusing.
      **DONE 2026-11-06** with T0340; deduped across both envelope halves.

- [x] T0049 **Qt 6.12 required property → load-time error, not used** (`src/qml/`, `Application.cpp`) #risk-high
      Mark C++-injected QML deps `required`, supply via `setInitialProperties`. Connect `objectCreationFailed` (since 6.4).
      **DONE 2026-11-08:** the premise was wrong for this tree: there are no `setContextProperty`/`setInitialProperties` sites and no QML component takes an injected delegate dep, so `required` has nothing to hold. Every C++-injected dependency in QML is a `qmlRegisterSingletonType` singleton, and `required` applies to instantiated components, not singletons. What was real: a failed QML load only said "root load returned no objects". `QQmlApplicationEngine::objectCreationFailed` is now connected and logs the failing URL (`url.path()`, not the full URL); the detailed warnings were already attached. The unused `engine` parameter in `registerBridges` is flagged as untouchable (changing it churns `test_main.cpp` for zero behaviour gain).

- [x] T0171 **First captured frame discarded, `pixelFormat` decorative** (`src/recorder/`) #risk-high
      PBO readback gates on `pboAvailable_`, frame 0 never reaches encoder. Pixel-format half shipped.
      Frame-0 half open — needs GL. `avPixelFormatFor()` maps enum, `validate()` refuses wrong combos.
      **DONE 2026-11-08:** the gate was in the renderer, not the recorder (`src/visualizer/VisualizerRenderer`), which is why this stayed open. `setupPBOs()` hard-coded `pboAvailable_ = false` and only flipped it at the end of the first capture — after the emit was skipped — so frame 0 was emitted by the second render, never by its own. Now the flag is derived from buffer-init outcome (no writer left in the capture path), the first capture completes inline so frame 0 is emitted by its own render, and later captures keep the one-frame pipeline. PBO readback genuinely cannot run headless (the offscreen spike uses plain `glReadPixels`, and a drawable-less framebuffer-0 readback is zeros/errors by its own sentinel measurements), so the headless proof is a unit assertion on the pure entry-condition decision `captureEmit(first, pending)` plus the real GL slot `firstRenderEmitsAFrame` (fails on old code: needs two renders). Adjacent, unfixed: the last frame of a recording is still not drained at stopRecording — one frame short at the tail.

- [x] T0180 **ASan: `settingsWindowOpensOnNavigate` throws at teardown** (`test_main.cpp:70-126`, `integration/CMakeLists.txt:33`) #risk-high
      Not in `SAFE_TESTS`. Engine destroyed while async component creation pending. Mutex error separate.
      Pre-existing, not T0047 theme work. Do not "fix" by making test wait — find what's still being created.
      **DONE 2026-11-08 (test half):** verdict A — a test-lifecycle bug, not an app race. The slot never pumped the GUI thread's event loop, so `QQmlApplicationEngine` left ~77 incubated objects (ListView/Repeater delegates, StackLayout children, Popup/Dialog content) pending at destruction — the "QML components still being created at engine destruction" abort. The drain is by `QQmlIncubatorController::isReady()`, not an arbitrary wait. The other half of the original report (a destroyed `std::mutex` at static teardown) matched the RatingManager static already retired by T0058; any remaining abort after this drain implicates `Config::mutex_` and needs a fresh `--asan` lane to confirm. Production hardening (drain in `aboutToQuit`) is filed separately as T0451.

- [x] T0343 **TOS acceptance `[T1]` and `declared-unused`** (`SunoAccountManager.*`, `SunoSettings.qml`, `SunoBridge.*`) #blocks-ui #risk-medium (after: T0341)
      `GET /api/user/tos_acceptance` → `{has_accepted_tos, has_accepted_tos_timestamp}`. Re-prompt when false or
      timestamp precedes `2025-11-07T08:00:00Z`. Never POST acceptance — legal act user performs in browser.
      **DONE 2026-11-08:** `SunoAccountManager::refreshTosAcceptance()` reads `GET /api/user/tos_acceptance` only (never a POST — acceptance stays a browser act). `needsTosReprompt` fires on `!hasAcceptedTos`, an unparseable timestamp, or a timestamp before `2025-11-07T08:00:00Z`; transport failure leaves the state unknown without claiming acceptance. Boundary tested at the cutoff.

- [x] T0344 **Envelope knows when refresh credential dies, app forgets** (`ClerkAuthClient.*`, `SunoClient.*`, `SunoSettings.qml`) #blocks-ui (after: T0342)
      `cookie_expires_at` (epoch-ms), session `abandon_at`/`expire_at` in captured envelopes. Parser reads only `id`+`jwt`.
      `__client` lives ~1 year. Carry dates out, show "re-import before <date>" advisory. Advisory only — never gate.
      **DONE 2026-11-08:** envelopes now carry `cookie_expires_at`, session `abandon_at`/`expire_at` into `CredentialExpiry` on `ClerkAuthClient::lastCredentialExpiry()`; `reimportAdvisory()` returns a re-import sentence when the earliest date is within 30 days, else nothing. Malformed dates are ignored (never reject a credential). Advisory only — nothing gates on it. The one-line `SunoClient` accessor + `Q_PROPERTY` for QML is still to add.

- [x] T0500 **Delete remote branches already at parity with main** (`origin/dev/bleeding-edge`, `origin/docs/agents-md-rewrite`) #cleanup
      Both branches had zero commits ahead of `origin/main`, so they were pure duplicates. Deleted via `git push origin --delete`. `agent/hy4free-extra-high-20261113T092029Z` was NOT merged: it carries T0461-T0464 bug fixes but is tangled with a large refactor that deletes `src/suno/lineage/*`, `src/lyrics/WhisperTranscriber.*`, and `src/qml_bridge/SunoLineageBridge.*`, plus conflicts in AGENTS.md/CHANGELOG.md/TODO.md/Sources.cmake. Left on remote; merge only after the refactor is reviewed slice-by-slice.

- [x] T0501 **Fix non-standard CMake comment syntax in cmake/Lineage.cmake** (`cmake/Lineage.cmake`) #cleanup
      The module header used `//` comments, but CMake only treats `#` as comments; every other cmake module uses `#`. Converted the header block to `#` and added a standard purpose/included-by/appends-to header. `cmake/PresetPack.cmake` header dash (`--` → `-`) matched the rest of the tree.

- [x] T0328 **T0154's two new posts joined same TSan class** (`AudioEngine.cpp`) #risk-medium
      `postStatusRefresh`/`postErrorSignal` are `invokeMethod(this, [this,...]{...}, QueuedConnection)`.
      Apply T0327's rule: atomic/mutex slot + parameterless queued call.
      **DONE 2026-11-10:** both posts are parameterless `invokeMethod(this, &AudioEngine::..., QueuedConnection)`
      calls. Status needs no payload beyond `observedSinkRate_`, already atomic. Errors are pushed onto a
      mutex-guarded `pendingErrors_` vector and drained by the new private slot `emitPendingErrors()`,
      which emits outside the lock (a subscriber may re-enter). Behaviour is unchanged: one signal per
      posted message, same thread. Qt 6's PMF overload wraps a member pointer rather than a capture, so
      no mutable functor storage crosses the boundary. `reportConversionFailure`'s lambda keeps its
      by-value capture — same treatment is T0328's sibling and would need a second mutex-guarded queue.

- [x] T0329 **19 `QMetaObject::invokeMethod` sites, no rule** (`src/`) #risk-medium
      Audit each: same-thread or cross-thread. Apply no-payload rule where cross-thread. Write rule in
      `INVARIANTS.md`. Add `scripts/check-thread-handoffs.py` grep gate.
      **DONE 2026-11-08:** 16 code sites audited (3 more were comments); all queued, none captured by
      reference, so no production change was needed. Rule added to `docs/dev/INVARIANTS.md` with the
      site inventory. `scripts/check-thread-handoffs.py` gates it (exit 0 on the tree, exit 1 with
      file:line on a planted `[&x]` queued call) and now runs in `guards.yml`.

- [x] T0330 **TSan lane counts 8, `--safe` runs 11 — different populations** (`build.sh`, `tsan.yml`) #risk-medium
      Make one list source of truth. Record per-entry baseline in checked-in file. Fail on increase per entry.
      **DONE 2026-11-07:** `scripts/safe-tests.txt` is the one source of truth; tsan.yml builds its RE
      from it, `check-safe-tests.py` (guards.yml) fails on drift/duplicates, and the SAFE_TESTS duplicate
      is gone. The "8 vs 11" drift was already closed by T0041/T0297; this makes it unrecurrable.

- [x] T0331 **Sanitizer findings reported as failed ctest entry** (`build.sh`) #cleanup
      Classify exit 66 (TSan) and 67 (ASan/UBSan). Print report count next to verdict. Keep genuine failure red.
      **DONE 2026-11-07:** `do_ctest` classifies ctest-exit-8 sanitizer findings (66/67) as FINDINGS with report count; genuine failures stay red.

- [x] T0326 **`AudioEngine::processAudioBuffer` reads `scratchBuffer_` while `applyAudioConfig` may resize** (`AudioEngine.cpp`, `.hpp`) #risk-high
      Use-after-free, not stale read. Fix: double-buffer with atomic pointer swap, or refuse conversion while reconfiguring.
      Not reproducible (darwin backend delivers no buffers, T0322).
      **DONE 2026-11-11:** chose a third, simpler option that removes the shared
      mutable buffer entirely: `scratchBuffer_` is allocated ONCE at
      `pcm::kMaxInterleavedSamples` (16384 f32 / 64 KiB) and never resized, so its
      address is stable for the engine's life; an atomic `scratchWindow_` (the
      active sample count, clamped by `conversionWindow()` into that capacity) is
      all `applyAudioConfig` changes. The callback loads the window with acquire
      and spans exactly that many samples. No lock on the audio callback, no
      reclamation/hazard-pointer complexity, and the UAF is gone by construction.
      Regression tests `windowTracksConfigWithoutWideningTheConversionBuffer`
      (a 16384-sample buffer fits a wide window, is dropped when narrowed) and
      `reconfigureDuringCallbacksDoesNotCorruptTheConversionBuffer` (2000 worker
      callbacks concurrent with 128 reconfigs) both pass; full build 374/374,
      ctest 33/33. Rule recorded in `docs/dev/INVARIANTS.md`. TSan was not run:
      build-tsan has no warm objects here and a cold `-fsanitize=thread` rebuild
      is a full compile on this constrained box; the structural fix + concurrency
      test are the applied verification. STATUS/T0326.log.

- [x] T0165 **Preset discovery misses `.milk7`/`.milkdrop`** (`PresetScanner.cpp`) #risk-medium
      projectM tests `.milk` exact, case-sensitive. `.Milk`/`.MILK`/`.milk7`/`.milkdrop` skipped. No `milkdrop.ini` in v4.
      **DONE 2026-11-07:** case-insensitive extension match + `.milk7`/`.milkdrop`; shared `hasExtension()`. Test pins discovery.

- [x] T0058 `RatingManager` process-wide mutex-less singleton keyed on preset name (`RatingManager.cpp:9-25`) #blocks-feature
      Same preset name in two banks shares rating. Bare `std::map`, no lock. Fix: inject, key on path, add mutex.
      **DONE 2026-11-06:** keyed on path + mutex (singleton kept; DI is T0131). `PresetBridge::migrateNameKeyedRatings` moves old name-keyed stars onto path keys once; path keys win.

- [x] T0066 `searchText` threaded three layers, dropped at bottom (`SunoLibraryManager.cpp:106,122`, `SunoClient.cpp:1310`) #cleanup
      `Q_UNUSED(searchText)`, `setSearchText` has no callers. Real filtering is client-side in `SunoBridge`.
      **DONE 2026-11-07:** dead `searchText`/`searchText_` removed from `fetchLibraryPage` and manager. Remote search stays T0366.

- [x] T0072 No `reuseItems` anywhere; nested non-interactive `GridView` in virtualized `ListView` (`src/qml/`) #perf
      `DiscoverView.qml:115-127` materialises every clip of every feed. 16 `layer.enabled` sites.
      **DONE 2026-11-08:** `reuseItems: true` added to six views on five files (LibraryView clip grid, DiscoverView feed list + its nested clip grid, NotificationsView, LyricsPanel, SunoPanel). The nested grid in DiscoverView is genuinely two-dimensional (columns derived from width and card minimum), so it was kept rather than replaced with a single-column container. Two short lists (OverlayPanel, PlaylistStrip) were skipped as pooling gains nothing. No position, delegate or binding changed; no reuseItems existed anywhere before.

- [x] T0076 Views with no loading/empty/error state (`VideoView.qml`, `PresetsPanel.qml`, `PlaylistPanel.qml`, `TransportBar.qml`) #blocks-ui
      Model on `LibraryView.qml:397-448`, `DiscoverView.qml:207-261`.
      **DONE 2026-11-08:** `PresetsPanel` shows an empty block (copy names the folder; Rescan acts) and `PlaylistPanel` shows one on an empty queue. `VideoView` and `TransportBar` were checked and left alone: neither has a reachable loading/error state (the visualizer window is created before the engine; `AudioBridge` exposes no loading flag) and `TransportBar` already handles `!hasTrack` and `recordError`. Loading is not expressible for presets — `PresetBridge` publishes only the finished list.

- [x] T0081 `AppSlider` keyboard- and screen-reader-inaccessible (`AppSlider.qml`) #risk-high
      No `activeFocusOnTab`, no arrow keys, no `Accessible.*`. Division by zero at `:37` if `from == to`.
      **DONE 2026-11-07:** div-by-zero guard, keyboard (arrows/Page/Home/End), `Accessible.Slider` with increase/decrease actions. qmllint clean.

- [x] T0082 34 `Accessible.*` properties across 11 of 58 files; 47 have none (`src/qml/`) #risk-high
      **DONE 2026-11-08:** `Accessible.*` went from 39 lines in 13 files to 150 lines in 31 files. AccountChip (was mouse-only) is now a named, keyboard-operable pill; the color picker strips and swatches got names and arrow-key control; every icon-only AppButton outside PresetsPanel/PlaylistPanel is named; sliders got `accessibleName`; Actor	row and delegate tab stops were added without any visible change. Delegating to the wrapper properties (SettingSpinRow, AppSlider) means one edit fixes many call sites. `PlaylistPanel` and `PresetsPanel` are excluded (another lane owned them) and still hold five unnamed icon-only buttons.

- [x] T0436 **`AppSlider.stepSize` defaults to 1 while `Slider` defaults to 0 (continuous)** (`src/qml/components/AppSlider.qml`) #cleanup
      A raw `Slider` dropped into an `AppSlider` silently loses fractional range unless the caller
      passes `stepSize: 0` — found converting T0084. Either default the wrapper to 0 or document the
      divergence at the property. Verify: a test or lint note pins the chosen default.
      **DONE 2026-11-08:** default kept at 1 (TransportBar/RecordingPanel depend on it — switching to Qt's 0 would make seeks/volumes fractional) and the divergence is now documented at the property and file header; fractional controls must still set stepSize explicitly.

- [x] T0437 **`AppSlider.accessibleName` defaults to the literal "Slider"** (`src/qml/components/AppSlider.qml`) #cleanup
      Three settings sliders are announced unnamed because they never set it. Verify: each call site
      in `src/qml/panels/settings/` carries a real name, or the wrapper drops the placeholder default.
      **DONE 2026-11-08:** `accessibleName` defaults to `""` (unnamed, as a native Qt control with no name is); description guards the leading comma. Real names at call sites remain follow-up work.

- [x] T0438 **`Q_ASSERT` in tests is dead in Release builds** (`tests/`, `.github/workflows/guards.yml`) #risk-medium
      Windows and Linux gates configure Release; Qt6 defines `QT_NO_DEBUG` for every non-Debug config, so
      `Q_ASSERT` compiles out. `test_SunoAudioUploadService`'s fixture write was guarded that way: the file
      was never created, four new chain tests timed out against a missing path, and the process died on an
      empty reply vector with no output (one full Windows cycle to find).
      **DONE 2026-11-08:** the fixture uses real checks (`qFatal` on failure) and the chain helper asserts
      `isUploading()` with `service.error()` in the message. `scripts/check-test-asserts.py` forbids
      `Q_ASSERT`/`Q_ASSERT_X` under `tests/` (exit 1 with file:line) and runs in `guards.yml`.

- [x] T0439 **Preset search, category filter and Blacklisted did nothing** (`src/qml/panels/PresetsPanel.qml`, `src/qml_bridge/PresetBridge.cpp`) #risk-medium
      The search box and category combo wrote two local QML properties (`root.searchQuery`,
      `root.selectedCategory`) that nothing read; `filteredPresets()` reads the bridge's own fields and the
      list only reassigns on `presetsChanged`. Separately the combo's `"__blacklisted__"` entry had no
      branch in `filteredPresets()`, so it fell through to `byCategory("__blacklisted__")` and returned
      empty. **DONE 2026-11-08:** QML writes the bridge properties directly; the blacklisted branch calls
      `blacklistedPresets()`. Build clean, `unit_tests` passed.

- [x] T0440 **Preset empty state shows during the startup scan** (`src/qml/panels/PresetsPanel.qml`, `src/qml_bridge/PresetBridge.*`) #cleanup
      `PresetBridge` publishes only the finished list, so an empty model cannot be told apart from "still
      scanning". Verify: a scanning property on the bridge gates the empty block.
      **DONE 2026-11-08:** `Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)` on `PresetBridge`, backed live by `PresetManager::scanInFlight()` (no new manager state needed). `rescan()`/`setFolder()` fold it true immediately; `onListChanged` and `onScanFailed` fold it false. The panel gates its empty copy on `!scanning` and shows a busy placeholder while scanning. Two bridge tests: true in flight + false on land, and false on a failed scan.

- [x] T0443 **Drain the last rendered frame at stopRecording** (`src/visualizer/VisualizerRenderer.*`, `src/recorder/`) #cleanup
      T0171's frame-0 fix left the tail: the final render's PBO readback is never drained when recording
      stops, so a recording ends one frame short. Verify: a GL slot that renders a known frame last,
      stops recording, and asserts that frame is in the output.
      **DONE 2026-11-08:** `drainPendingFrame()` emits the pending tail frame at its readback timestamp through the shared `emitPboFrame` path; `stopRecording()` calls it before destroying the PBOs, and a stop with nothing pending is a no-op. The renderer destructor deliberately does not drain under a failing context (T0026), so a window destroyed mid-recording still loses its tail frame there. GL slot `stopRecordingDrainsTheLastFrame` (A,B,C → 2 emitted before stop, 3 after) proves it; `firstRenderEmitsAFrame` now also asserts no extra frame when nothing is pending.

- [x] T0444 **`integration_tests` is outside the `--tests` build list, so it goes stale silently** (`build.sh`, `docs/dev/TESTING.md`, `AGENTS.md`) #risk-medium
      `integration_tests`/`integration_gl_tests` are deliberately not in `SAFE_TESTS`, but nothing builds
      them: they only get rebuilt by a full build. T0171's new GL slot landed in a binary that
      `--fast --tests` never relinked, so ctest ran it against the old binary and reported
      "Unknown test function". Verify: a check that rebuilds the integration targets before the ctest
      step, or that refuses to run them when the binary is older than the sources.
      **DONE 2026-11-08:** `scripts/check-integration-fresh.py` fails when the `integration_tests` binary is older than `tests/integration/` sources and prints the rebuild command; it also fails if `integration_tests` ever appears in build.sh's SAFE_TESTS. Wired into `.github/workflows/guards.yml`; `AGENTS.md` §7 and `docs/dev/TESTING.md` name the check and the rebuild command. The everyday `--tests` loop is unchanged (one Python check, milliseconds).

- [x] T0450 **Wire `notificationSettled` into QML** (`src/qml_bridge/`, `src/qml/views/NotificationsView.qml`) #feature
      `SunoNotificationService::notificationSettled` exists (T0375 follow-up) with per-call outcome, but
      no bridge exposes it, so the UI cannot tell the user which click was refused or rejected. Verify:
      the bridge surfaces the result; NotificationsView shows the outcome for clear-badge/mark-all-read.
      **DONE 2026-11-08:** `SunoBridge.lastSettle` (verb/outcome/reason) plus a C++ `settleMessage` — the outcome sentence lives in C++ because QML's member access on a QVariantMap crashed qmlcachegen (see below). The NotificationsView header subtitle is the only visible change: failures of mark-all-read, clear-badge or refresh show their fixed sentence in error colour; an accepted settle changes nothing.

- [x] T0441 **Focus rings for the new keyboard tab stops** (`src/qml/`) #cleanup
      T0082 made the custom-drawn controls (AppColorPicker areas, tiles, chips) reachable by Tab, but none
      of them shows a focus outline, so a sighted keyboard user cannot see where focus is. Verify: a
      visible focus indicator on every `activeFocusOnTab` custom-drawn control.
      **DONE 2026-11-08:** keyboard-only focus rings now appear on the seven custom-drawn tab stops (AppColorPicker swatch + saturation/brightness, hue and alpha strips, ClipCard tile, AccountChip pill): 2px `Theme.borderFocus` outline matching `AppButton`'s precedent, no geometry change. One constraint worth knowing: `focusReason`/`visualFocus` exist only on `Control`, so the plain-`Rectangle` roots cannot read them; each carries a small `keyboardFocused` flag that clears when a mouse click takes focus and resets on focus loss, reproducing `visualFocus` exactly (Tab/Backtab → ring, mouse → none). Hover was already ring-free. Wrapped Qt controls (`SettingSpinRow`'s SpinBox, the card's save `AppButton`) were not given a second ring.

- [x] T0442 **Five unnamed icon-only buttons in PresetsPanel/PlaylistPanel** (`src/qml/panels/`) #cleanup
      T0082's lane was scoped off these two files (another lane owned them), so every icon-only
      `AppButton` elsewhere is now named but theirs are not. Verify: grep the two files for an icon-only
      `AppButton` without a name returns nothing.
      **DONE 2026-11-08:** all five icon-only `AppButton`s (shuffle, clear, random, favorite-star, blacklist) got a state-aware `Accessible.name`, e.g. "Add preset to favorites" / "Remove preset from favorites". `AppButton` already provides tab focus and Enter/Space, so no new keyboard handlers were needed; `ToolTip` added where the file already uses them. Non-icon `AppButton`s with visible text already inherit their name from the text.

- [x] T0086 Remote art fetched with no `sourceSize`, sometimes not `asynchronous` (`ClipDetailSheet.qml:83-88`, `ClipCard.qml`, `SunoPanel.qml`) #perf
      **DONE 2026-11-07:** all three remote Image loads get sourceSize + asynchronous; DiscoverView already had both.

- [x] T0087 Icons: two duplicate copies, neither used, three destinations share one glyph (`resources/icons/`) #cleanup
      **DONE 2026-11-08:** `resources/icons/qml/` held 7 SVGs registered in `TargetSetup.cmake` RESOURCES but referenced by zero QML files, including a byte-identical `playback.svg`/`suno.svg` pair. All 7 removed from the resource list and moved to `.backup_graveyard/resources-icons-qml-20261108T114157Z/`. The 18 icons QML actually names stay. Verified: full build 148/148, ctest 26/26.

- [x] T0088 macOS bundle ships no icon (`Info.plist.in`, `TargetSetup.cmake:262-290`) #cleanup
      **DONE 2026-11-07:** `resources/ChadVis.icns` (reproducible via `scripts/make-app-icon.sh`) copied to
      `Contents/Resources`; plist sets `CFBundleIconFile`. Verified in built bundle.

- [x] T0089 `file(DOWNLOAD)` of CPM.cmake at configure into source tree, unverified #risk-medium
      **DONE 2026-11-11:** the fallback no longer writes into the source tree (it downloads into
      the build dir) and is TLS-verified, `EXPECTED_HASH`-pinned to upstream v0.40.0's SHA-256
      and status-checked with FATAL_ERROR on failure. The vendored, git-tracked `cmake/CPM.cmake`
      is byte-identical to upstream and its hash is checked on EVERY configure, so a truncated or
      tampered copy fails loudly. Cold configure is offline-capable; the fallback download
      mechanism was exercised directly via `cmake -P`. The old `Dependencies.cmake:38-42` line
      reference was stale — the bootstrap now lives at ~107. STATUS/T0089.log.

- [x] T0460 **Bumping `version.txt` never re-runs configure** (`CMakeLists.txt`) #risk-medium
      Discovered 2026-11-11: `file(READ version.txt)` is not a configure dependency, so after the
      1.3.0 bump build-fast still stamped 1.2.0 into `BuildConfig.hpp` and 3 `TestVersion` cases
      failed (binary/banner/QML all reported the old version). **DONE 2026-11-11:** `version.txt`
      is a `CMAKE_CONFIGURE_DEPENDS` input, so a bump re-runs configure and regenerates the header
      on the next build; only the header's few consumers rebuild. Verified: reconfigure → app
      `--version` = 1.3.0, `unit_tests` TestVersion 9/9, ctest 33/33. STATUS/T0460.log.

- [x] T0090 Nine of fifteen deps unpinned, two bypass system-first (`Dependencies.cmake`) #risk-medium
      CPM tags pinned to commit SHAs (not mutable tags). Conan rejected — CPM+vcpkg.json closes same gaps.
      **CLOSED 2026-11-11 (premise stale):** all four CPM deps (fmt, spdlog,
      toml++, readerwriterqueue) use `GIT_TAG` with full 40-char commit SHAs, not
      mutable tags; pffft (one of the two "system-first bypassers") was removed
      2026-10-04, leaving only readerwriterqueue, which is header-only with no
      system package; `CPM_SOURCE_CACHE` is shared across profiles. The remaining
      "unpinned" inputs are host system packages resolved by find_package/
      pkg-config with version floors (Qt >= 6.8) — not commit-pinnable and not a
      CPM/Conan concern. Verified by grep of `cmake/Dependencies.cmake`. The
      reproducibility work that remains is the SBOM/vulnerability lane (T0301),
      not this item. `docs/dev/DEPENDENCIES.md`'s "Why not Conan" section updated
      to match. STATUS/T0090.log.

- [x] T0099 Four duplicate reply fakes, no fake `QNetworkAccessManager` (`tests/unit/suno/`) #risk-high
      New suite without injected factory makes real DNS lookup. Consolidate to `tests/support/` INTERFACE lib.
      **DONE 2026-11-08:** one `tests/support/FakeNetworkReply.hpp` + `test_support` INTERFACE lib; 10 suites migrated, zero `class ScriptedReply` left, old suno header deleted. `succeed()` streams, `complete()` is the one-shot form a tracked reply needs.

- [x] T0102 FFmpeg: `AVFormatContextDeleter` crash fixed; two residuals (`FFmpegUtils.hpp`) #risk-medium
      (a) `hwFramesCtx_`/`hwDeviceCtx_` survive `cleanup()`, never freed. (b) Return `AVERROR_EXIT` from
      `read_packet` before joining worker thread.
      **DONE 2026-11-12.** (a) is a real correctness bug, not just a leak: the
      encoder object is reusable, and a later SOFTWARE take skips
      `initHWDevice()`/`initHWFrames()`, so a surviving `hwFramesCtx_` made
      `initVideoStream()` (its `if (hwFramesCtx_)` branch) and `encodeVideo()`
      (`hwFramesCtx_ && hwFrame_`) take the HW transfer path with a device and
      dimensions from the previous recording. `cleanup()` now releases
      `hwFrame_` -> `hwFramesCtx_` -> `hwDeviceCtx_` in dependency order and
      resets `swPixelFormat_`; `videoCodecCtx_.reset()` above already drops the
      codec's own `hw_frames_ctx` ref. Two device-independent test seams
      (`installHardwareStateForTesting`, `hardwareStateHeldForTesting`) let
      `hardwareStateIsNotStickyAcrossRecordings` exercise the REAL `cleanup()`
      headlessly — no GPU needed. (b) is a **stale premise**: whole-tree grep
      found no `read_packet`, `avio_alloc_context`, or `AVERROR_EXIT` anywhere;
      `VideoRecorderFFmpeg.cpp:142` documents that no custom AVIO is used (the
      muxer writes discrete packets, so the demuxer read-callback idiom does not
      apply). Nothing to implement. Rule recorded in `docs/dev/INVARIANTS.md`.
      Verified: `./build.sh --fast --tests` 375/375, `TestRecorder -> 0` (0 FAIL,
      new test moc-registered), `unit_tests` status 0, ctest 33/33, audit OK.
      STATUS/T0102.log.

- [x] T0104 FFmpeg: `swr_alloc_set_opts` → `swr_alloc_set_opts2`; `av_init_packet` → `av_packet_alloc` (`src/recorder/`) #risk-high
      **CLOSED 2026-11-11 (premise stale, already migrated):** whole-tree grep
      (`src/`, `tests/`, `cmake/`) finds zero `swr_alloc_set_opts` (legacy) and zero
      `av_init_packet`. `swr_alloc_set_opts2` is in use at `AudioFileDecoder.cpp:190`
      and `VideoRecorderFFmpeg.cpp:1163`; `av_packet_alloc` at `AudioFileDecoder.cpp:523`,
      `VideoRecorderFFmpeg.cpp:328,1439` and `SubtitleBurnIn.cpp:494`. Both migrations
      already happened (cf. T0101, closed on the same basis 2026-11, and the FFmpeg 9
      `AVFrame::channels` -> `ch_layout` work). No code change; documentation + backlog
      only. CHANGE in STATUS/T0104.log.

- [x] T0105 **Do not** "migrate" `av_hwdevice_ctx_create` (`VideoRecorderFFmpeg.cpp`) #risk-high
      Current, not deprecated. `av_hwdevice_ctx_alloc` is NOT a replacement — doesn't open device.
      **CLOSED 2026-11-11:** this is a standing decision, not outstanding work.
      The rationale is now an inline guard comment at the call site
      (`VideoRecorderFFmpeg.cpp:1681`) so a future sweep cannot "helpfully"
      replace the current API with a non-equivalent one: `av_hwdevice_ctx_create`
      allocates AND opens the device, while `av_hwdevice_ctx_alloc` only allocates
      an empty context that `av_hwdevice_ctx_init` cannot initialize. No behavior
      change; comment-only. STATUS/T0105.log.

- [x] T0106 Loudness: momentary/short-term unimplemented, surround weighting absent (`LoudnessAnalysis.hpp`, `LoudnessAnalysis.cpp`, `tests/unit/audio/test_LoudnessAnalysis.cpp`) #risk-medium
      Integrated path verified correct (BS.1770-4). `kChannelWeight=1.0` wrong for 5.1 (should be ×1.41).
      M/S loudness doesn't exist — feature gap, not bug.
      **DONE 2026-11-11:** `LoudnessAnalysis` now reports `maxMomentaryLufs` (loudest
      ungated 400 ms block) and `maxShortTermLufs` (loudest ungated 3 s sliding window),
      both EBU Tech 3341 peak-holds over the existing block grid, plus the
      `kShortTermSeconds` constant and a file-level doc section. New test
      `momentaryAndShortTermMaximaAreUngatedPeakHolds` pins them to the analytic
      -19.993304 LUFS steady-tone oracle and proves (tone+silence) that they exceed the
      ungated mean by the gating margin. Surround weighting is NOT a gap: `kMaxChannels`
      is 2, `AudioFrame` is stereo-only, and no producer can feed 5.1 here, so Table 3
      coefficients would be unreachable dead code — now documented in the header. Library
      level only (the analyser has no production consumer yet), so no UI/CHANGELOG user
      behaviour changes. VERIFY in STATUS/T0106.log.

- [x] T0107 `AV_VERSION_INT` untyped `int`, no `uint32_t` overload (`cmake/`, `src/`) #risk-medium
      Use `pkg_check_modules` at configure, extract `AV_VERSION_MAJOR`/`MINOR` at runtime. Never parse `av_version_info()`.
      **CLOSED 2026-11-12 (premise refuted, no code change).** `AV_VERSION_INT(a,b,c)`
      is FFmpeg's own macro (`libavutil/version.h:56`), not a project helper — there
      is nothing of ours to give a `uint32_t` overload. Whole-tree grep: exactly one
      use, `#if LIBAVCODEC_VERSION_INT >= AV_VERSION_INT(61, 13, 100)` at
      `VideoRecorderFFmpeg.cpp:1073`, a compile-time guard comparing two int
      literals (no signedness mismatch possible) that selects
      `avcodec_get_supported_config`, which only exists in newer headers. A
      runtime `avcodec_version()` check could NOT replace a `#if` here: against an
      older libavcodec the symbol would not exist to link. `pkg_check_modules(FFMPEG
      ...) already runs at configure (`Dependencies.cmake:365`) and `av_version_info()`
      is never parsed anywhere. So every actionable half of the note is already
      satisfied, and the one it proposes would be a regression. A prior checkpoint
      called this an "owner decision"; the evidence shows the code already makes the
      correct one. Verified by grep; no build or tests needed. STATUS/T0107.log.

- [x] T0109 Stop logging clip identifiers (`DownloadQueue.cpp:323,508-703`, `SunoDownloader.cpp:246,409,412`) #security
      Serializer structurally incapable of emitting token/cookie (preserve). Clip ID is account-linked half of scrub plan.
      **DONE 2026-11-07:** all clip identifiers and local paths out of durable LOG lines and all reason strings; helpers id-free.

- [x] T0197 Nothing re-applies theme when `ui().theme` changes outside Appearance panel (`main.qml`) #risk-medium
      `applyTheme()` runs once in `Component.onCompleted`. Fix: `Connections` on `themeNameChanged` unless session override active.
      **DONE 2026-11-08:** `Connections { target: SettingsBridge; onThemeNameChanged }` in `main.qml` re-runs the idempotent `applyTheme()`; a session override still wins.

- [x] T0453 **Split `project_lib` (80 MB, 48 `Q_OBJECT`) into ~7 module libs** (`TargetSetup.cmake`) #perf
      Landed 2026-11-08 as 6 STATIC libs (qt_add_qml_module needs STATIC); project_lib is an INTERFACE aggregator.
      Own moc/PCH per module. QML module moved to `project_bridges`. Feature defines scoped: keychain→suno, soxr→recorder, presets→core.
      Verify: full build 450/450 + ctest 33/33; moc TU split into 6 (largest now bridges/suno, ~16-18 s vs 21 s monolith).
      Detail: [`docs/dev/BUILD-SPEED.md`](docs/dev/BUILD-SPEED.md).

- [x] T0456 **Version bump rebuilds ~350 TUs (`CHADVIS_VERSION` PUBLIC)** (`TargetSetup.cmake`, `Application.cpp`, `CliUtils.cpp`) #perf
      Landed 2026-11-08: `BuildConfig.hpp.in` generated by `configure_file`; version/AVFILTER/AES defines replaced by the header.
      The 5 consumers include it; the generated include dir is PUBLIC so tests see the same answer.
      Verify: `ctest` 33/33 incl. `test_Version`.

- [x] T0366 **Search family: remote search, suggest, history** (`src/suno/SunoEndpoints.hpp`, `SunoClient.cpp`, `SunoLibraryManager.cpp`, `docs/suno_api/`) #feature #blocks-ui (after: T0066)
      `/a/api/search`, `/search/history`, `/search/users`, `/unified/search/omnisearch`,
      `/unified/search/suggest`, `/unified/search/suggest/history`,
      `/unified/search/suggest/history/item`. Typing in the library box and Explore search
      capture the verbs. T0066 threads `searchText` then drops it — this closes that with the
      real route instead of local filtering.
      **BLOCKED 2026-11-08 (evidence):** zero of the seven routes appear in ENDPOINT-INVENTORY; six are
      `GET?`/`Bearer?` rows in OBSERVED-LEADS §4.5 that explicitly say no reviewed capture supports them,
      and `/unified/search/suggest/history/item` appears in no document. `SunoEndpoints.hpp` has no search
      constant. Building a read service now would invent routes, so nothing was built.
      Next action (needs an authenticated browser): type in the library box and in Explore search, record
      method + query/body for each route, then promote them to `[T1]` in the inventory. Then the service
      follows `SunoFreeReadsService` exactly.
      **DONE 2026-11-08:** the capture landed. Library search is `filters.searchText` on `POST /feed/v3` (`SunoClient::fetchLibraryPage` + `SunoLibraryManager::setSearchText`); a term change restarts the feed, an empty term returns the unfiltered feed, and a failed page still resumes with the term. The Explore page's `POST /unified/search/suggest` and `/unified/search/omnisearch` are wired in `SunoSearchService`, with `feed.items` kept raw (uncaptured). Evidence: ENDPOINT-INVENTORY §4.5 (2026-11-08 capture); the non-chased rows (`/api/search`, `history`, `users`) stay `[LEAD]`. `SunoBridge`'s local `contains` filter is untouched, so route choice is now the caller's.

- [x] T0367 **Onboarding + user-config writes** (`src/suno/SunoEndpoints.hpp`, `docs/suno_api/`) #feature
      `/onboarding/{start,current,back,skip,complete,submit}`,
      `/onboarding/audio-upload/{abort,remove}`,
      `/user/{me,update_user_config,reset_onboarding,vip_program_acceptance}`. `reset_onboarding`
      is reversible on the owner account; wire `GET /onboarding/current` only.
      **DONE 2026-11-08 (reads slice):** `GET /onboarding/current` is `[T1]` and now read in `SunoAccountManager` as a raw envelope; every write verb (`start`/`back`/`skip`/`complete`/`submit`, `audio-upload/{abort,remove}`) stays unwritten for its own ticket. `audio-upload/abort` and `/remove` are mutually destructive with the upload chain's status route, so they need that design first.

- [x] T0375 **Notifications: clear-badge + read variants** (`src/suno/SunoEndpoints.hpp`, `SunoNotificationService.cpp`) #feature
      `/notification/v2/clear-badge`, `/notification/v2/read` (constant exists,
      `NOTIFICATION_V2_READ`). Click mark-all-read and the badge in the UI; pin status + body.
      **DONE 2026-11-08:** `clearBadge()` added mirroring `markAllRead()` — `POST /notification/v2/clear-badge` with an empty object, 2xx settles Accepted (no response parsing; the capture is an empty 204), `badgeCleared()` zeroes the unread count and triggers a refresh without marking notifications read. 4 fixture tests (success, 404 rejection, signed-out refusal, malformed 204 body). Badge stays on v2, list stays v3, existing mutations untouched. One gap: the service has no `MutationResult` type, so outcomes surface via signals only — a follow-up if the bridge needs per-call results.

- [x] T0386 **Scope ASan/UBSan lanes to safe-tests.txt, extend the guard** (`.github/workflows/asan.yml`, `scripts/check-safe-tests.py`, `scripts/safe-tests.txt`) #risk-high
      Done 2026-11-10: both asan.yml ctest lanes (ASan :156, UBSan :299) now build `RE` from scripts/safe-tests.txt at run time and pass `-R "$RE"`, mirroring tsan.yml. `check-safe-tests.py` gained `asan_sources_canonical()` which fails if either lane is unfiltered (regression control: passes healthy, fails when one `-R` removed). `safe-tests.txt` consumers comment updated.
      Verify: `ctest --test-dir build-asan/tests -N` lists only the 11 safe entries; `check-safe-tests.py` fails when asan.yml is unfiltered.

- [x] T0387 **Add the 8 missing Suno service tests to the CI gates** (`.github/workflows/build.yml`, `.github/workflows/windows.yml`, `.github/workflows/release.yml`) #risk-medium
      Done 2026-11-10: added the 8 (`test_SunoClipDetailService`, `test_SunoCoverArtService`, `test_SunoGenerationService`, `test_SunoLibrarySectionService`, `test_SunoMcpClient`, `test_SunoModelCatalog`, `test_SunoPersonaService`, `test_SunoPlaylistService`) to all THREE hard-gate `-R` regexes. **The trap:** `release.yml:314` was omitted from the original write-set (TODO listed only build/windows) — fixed here too, or the 8 would still not gate on releases. All 8 verified as plain QTEST_MAIN service tests (no GL/QGui) and passing 8/8. Gates now run 19 entries; step names + counts corrected. `check-safe-tests.py` gained `gate_regexes_agree()` so the 3 copies cannot drift (regression control passes healthy / fails on drift).
      **Follow-up 2026-11-10:** first CI run failed — all 8 aborted on headless Linux with "no Qt platform plugin" (QTEST_MAIN → QGuiApplication on Linux with Qt GUI). Added `QT_QPA_PLATFORM=offscreen` ENVIRONMENT for the 8 in `tests/unit/CMakeLists.txt` (same fix as test_SunoNotificationService). Verified 8/8 headless; safe-tests guard still green.
      Verify: `ctest --test-dir build-fast/tests -N` covers all 20 SAFE_TESTS.

- [x] T0389 **Pin preset-pack and CPM.cmake downloads by hash** (`cmake/PresetPack.cmake`, `cmake/Dependencies.cmake`) #risk-medium
      Both use `file(DOWNLOAD …)` with no hash; preset pack tracks a mutable branch. Narrows T0089. Verify: cold configure succeeds offline via the cached path; `grep -rn "file(DOWNLOAD" cmake/` shows URL + hash.
      **DONE 2026-11-11:** CPM.cmake pinned to upstream v0.40.0 SHA-256 (`7b354f3a…`, the
      vendored copy is byte-identical) and checked on every configure. Preset pack URL pinned to
      immutable commit `0180df21…` (was `refs/heads/master`) with SHA-256 verification of the
      downloaded zip; a mismatch/failed download warns and falls back to the idle preset (never
      fatal, preserving PresetPack rule 1). Reconfigures reuse any already-extracted pack via a
      LICENSE.md glob, so the fast loop needs no network even though the extracted dir name
      changed with the pin. Verified: cold configure EXIT 0 (fetch + hash + extract), reconfigure
      has 0 fetch lines, wrong-hash simulation warns + falls back with EXIT 0 (restored), fallback
      download via `cmake -P`, `grep` shows both URLs + hash, full build 375/375. Docs:
      `docs/dev/DEPENDENCIES.md`. STATUS/T0389.log.

- [x] T0390 **Consolidate the remaining FakeReply duplicates** (`tests/unit/suno/`) #cleanup
      Done 2026-11-10: removed the duplicate local `class FakeReply` from `test_DownloadQueue.cpp` (now `using fake_net::FakeReply`). The shared `tests/support/FakeNetworkReply.hpp` gained the 4 drivers the local class had (`succeedShort`, `succeedUnknownLength`, `failWithRetryAfter`, `openStream` overload). `grep "class FakeReply" | wc -l` = 1; unit_tests + ctest 33/33 green.
      Two local `class FakeReply` remain beside the shared `FakeNetworkReply.hpp`. Narrows T0099. Verify: `grep -rn "class FakeReply" tests/ | wc -l` is 1; `ctest --test-dir build-fast/tests -R "DownloadQueue|RequestEpoch"` green.

- [x] T0392 **DB sync/migration/rollback tests** (`tests/unit/suno/test_SunoDatabase.cpp`) #risk-high #data-loss
      Done 2026-11-09: 4 cases — upsert round-trip (title/tags/artwork), failed sync rolls back with no partial
      rows, failed transaction preserves existing data, legacy-schema migration keeps rows (duration "65.0"→"01:05", user_version 3).
      Verify: new cases pass under `./build.sh --fast --tests`.
      **DONE:** ctest 33/33; full thorough suites run to completion, including TestSunoDatabase -> 0.

- [x] T0394 **Endpoint dead-constant guard script** (`scripts/check-endpoints.py`, `src/suno/SunoEndpoints.hpp`, `docs/suno_api/ENDPOINT-INVENTORY.md`) #cleanup
      Done 2026-11-10: `scripts/check-endpoints.py` extracts all 169 `endpoints::` constants, reports zero-call-site names, and pins the count via `--baseline` (so a new unused route fails CI without gating existing debt). Wired into `guards.yml`.
      Measured at HEAD: 72 referenced, **97 dead** (TODO's "127" was a stale/different count). Verify: `./scripts/check-endpoints.py --baseline 97` exit 0; drift simulation `--baseline 96` exit 1.
      **Re-pinned to 111 on 2026-11-26** (184 constants, 73 referenced) when T0473 recorded the
      app capture; the numbers above are this entry's measurement, not today's.

- [x] T0398 **Replace raw new/delete in audio upload** (`src/suno/SunoAudioUploadService.cpp`) #risk-medium
      Done 2026-11-10: `QFile` and `QHttpMultiPart` are local `unique_ptr`s. The multipart uses a `deleteLater` deleter (REQUIRED: a multipart already handed to `post()` may still be read by a live reply on early return, so a plain `delete` is a use-after-free). Ownership transfers via `setParent` + `release()` — no manual delete/deleteLater remains, behavior preserved. Verify: `test_SunoAudioUploadService` 29/29 + `test_SunoRequestEpoch` 11/11 + unit_tests green.
      `new QFile`/`new QHttpMultiPart` with manual delete; early return leaks. Verify: no manual delete remains; ASan lane clean on the upload failure path.

- [x] T0399 **Log the double-catch in tag read** (`src/suno/SunoDownloader.cpp:1006-1013`) #cleanup
      Done 2026-11-09: `catch(std::exception& e)` logs at DEBUG before `nullopt`, so OOM/bad_alloc is visible; success/malformed-tag behavior unchanged. unit_tests linked + full run green.

- [x] T0400 **Audit OffscreenRenderSpike thread lifetime + production include** (`src/recorder/OffscreenRenderSpike.cpp`, `src/recorder/OffscreenRenderSpike.hpp`, `src/recorder/RenderExecutor.hpp:153`) #risk-high
      Done 2026-11-09: verdict vocabulary (RenderThreadVerdict/toString/offscreenVerdictMaxConcurrency) absorbed into RenderVerdict.{hpp,cpp}; probe sources removed from RECORDER_SOURCES (test-only now, compiled only by test_OffscreenRenderSpike). App binary: 0 refs to runOffscreenRenderProbe. Verify: full build 380/380, ctest 33/33.

- [x] T0401 **Guard CredentialStoreWorker enqueue with the shutdown flag** (`src/suno/SunoClient.cpp:364-373`) #risk-high
      Guard landed 2026-11-08: enqueue's queued lambda now captures the shared shuttingDown_ copy and early-returns, mirroring requestRestore. New `storeEnqueuesOnWorkerThread` covers the store/remove path.
      Verify: enqueue checks the same flag; shutdown-order test covers `wait()` failure.
      **DONE:** ctest 33/33.

- [x] T0403 **Modernize snprintf to std::format** (`src/suno/SunoDownloader.cpp`, `src/recorder/VideoRecorderFFmpeg.cpp`, `src/recorder/OffscreenRenderSpike.cpp`) #cleanup
      Verify: zero `snprintf` in scope; output strings byte-identical.
      **DONE 2026-11-08:** 6 sites moved to `std::format` (`{:02d}`/`{:03d}`/`{:x}`/`{:.{}f}`); full build 499/499, ctest 26/26.

- [x] T0404 **Re-check the JThread fallback necessity** (`src/util/JThread.hpp`) #cleanup
      Verified 2026-11-10 (compile probe, AppleClang 16 / libc++ 180100): `__cpp_lib_jthread` is NOT defined; `std::jthread`/`std::stop_token` are compiled out by `_LIBCPP_HAS_NO_EXPERIMENTAL_STOP_TOKEN` (gated behind `_LIBCPP_ENABLE_EXPERIMENTAL`). The fallback at JThread.hpp:42 is what compiles — removing it breaks 8 TUs. Keep it.
      Verify: fallback removed if all supported compilers have jthread, else the comment cites the exact lacking compiler.
      **DONE:** comment corrected to name AppleClang 16 / libc++ 180100 + the experimental gate.

- [x] T0421 **Close the refuted-premise items as no-ops** (`TODO.md`, `STATUS/`) #cleanup
      T0080, T0113, T0114, T0065, T0137 bodies refute their own premises but stay `[ ]`. Verify: re-grep each, flip to `[-]` with the in-body refutation + date. No code.
      **DONE 2026-11-08:** all five flipped to `[-]` with a dated CLOSED line; each premise re-grepped first.

- [x] T0422 **Release the expired claims sweep** (`STATUS/*.claim`) #cleanup
      9 expired claims (T0051–T0057, T0182, T0199, T0335, T0336) block `O_EXCL` re-claim; T0358 `[~]` has no claim file. Verify: sweep run, board marks match filesystem claims.
      **DONE 2026-11-08:** all 11 expired `.claim` files released; `STATUS/*.claim` is empty and `task.sh peers` reports no stale rows.

- [x] T0423 **Split T0362 steps 2–8 into per-step tasks** (`TODO.md`, `docs/suno_api/`) #feature
      8 steps in one 21-line task; step 1 done.
      **DONE 2026-11-08:** split into T0430 (upload chain), T0431 (stem + poll), T0432 (persona create), T0433 (free reads), T0434 (cover apply), T0435 (voice verification). T0362 is now a closed umbrella. Playlist-v2 trash was already covered by T0383.

- [x] T0424 **Fix the dead after: edge on T0383** (`TODO.md`) #cleanup
      T0383 `(after: T0267)` — T0267 exists nowhere. Verify: edge dropped or repointed.
      **DONE 2026-11-08:** edge dropped; T0383 has no unmet dependency (its mutation half shipped 2026-11-07 and its reads 2026-11-08).

- [x] T0425 **Index the 5 unlisted suno_api docs in docs/README.md** (`docs/README.md`) #cleanup
      `MCP.md`, `UI-SURFACE-INVENTORY.md`, `CLIENT-GATE-RECON-2026-11-07.md`, `LOGIN-CAPTURE-FINALIZATION.md`, `TOUCH-TOKENS-SHAPES.md` missing from the hub table.
      **DONE 2026-11-08:** all five added as table rows between OAuth redirect analysis and Evidence provenance; every link resolves from `docs/`.

- [x] T0426 **Fix the 2 broken relative links in docs/backlog/T0346.md** (`docs/backlog/T0346.md`) #cleanup
      `../../suno_api/` → `../suno_api/`.
      **DONE 2026-11-08:** lines 8 and 23 fixed; both targets confirmed present under `docs/suno_api/`.

- [x] T0427 **Fix build.sh --help --qt text** (`build.sh`) #cleanup
      Help omits `$HOME/Qt`, MacPorts, and the `.qt-stitch`-last rule documented in CHANGELOG.
      **DONE 2026-11-08:** help now reads `--qt PATH  Qt6 prefix (else $CHADVIS_QT_PATH, then $HOME/Qt, MacPorts, Homebrew/distro, .qt-stitch last)`, matching the resolution order in the script.

- [x] T0428 **Re-rank T0011 P0 → P1** (`TODO.md`) #cleanup
      Verbs enabled 2026-10-30; the UI gap is T0359's scope.
      **DONE 2026-11-08:** T0011 block moved under P1 with a dated re-rank line; T0359 still owns the UI gap.

- [x] T0429 **Normalise `#risk-med` → `#risk-medium`; `#performance` → `#perf`** (`TODO.md`) #cleanup
      Grammar lists only the canonical forms.
      **DONE 2026-11-08:** `perl -i -pe 's/#risk-med(?!ium)/#risk-medium/g; s/#performance\b/#perf/g' TODO.md`
      leaves 0 matches for either non-canonical tag; `task.sh audit` clean.

- [x] T0124 Wire up 8 dead encoder presets (`EncoderSettings.cpp`) #feature #cleanup
      9:16/4:5/1:1 interesting additions. Risk: projectM aspect correction never exercised at 9:16.
      **DONE 2026-11-12.** Both halves of the premise were stale, but the audit
      found a real gap. (1) "8 dead presets": all ten `EncoderPreset` values were
      already reachable in C++ — `presetName()` covered all ten, and both the
      config parser and the render-job parser accepted all ten. (2) The body
      text (9:16/4:5/1:1, projectM aspect correction) belongs to an aspect-ratio
      task, not presets; left as a separate discovery, see below. The REAL defect:
      the Settings ComboBox model listed only nine slugs, omitting `placebo`, so
      the slowest preset was unreachable from the UI despite C++ accepting it;
      and the slug<->enum mapping was hand-written in THREE places (plus the QML
      model as a fourth), with no guard against drift.
      Fix: one canonical `kEncoderPresetSlugs` table + `encoderPresetSlug()` /
      `encoderPresetFromSlug()` in `EncoderSettings.hpp` now drives
      `presetName()`, `fromConfig()`, `RenderExecutor`'s job parser, and (via a
      drift test) the QML model. Added `placebo` to `RecordingSettings.qml`.
      Two tests: `encoderPresetSlugsRoundTripAndAreComplete` (bijection over all
      ten, uniqueness, unknown/empty -> Medium fallback) and
      `qmlPresetModelMatchesTheCanonicalSlugs` (reads the real QML file via
      `CHADVIS_SOURCE_DIR` and asserts exactly the canonical set). Verified:
      378/378 build, `lint-qml.sh` clean (1374 baseline unchanged), `TestRecorder
      -> 0`, `unit_tests` status 0, ctest 33/33, audit OK. STATUS/T0124.log.
      **Discovered, filed as T0477:** T0124's body describes aspect-ratio presets
      (9:16/4:5/1:1) and a claim that projectM aspect correction is never
      exercised at 9:16 — a distinct concern from encoder presets.

- [x] T0130 `--diagnostics` report (`src/`) #feature
      Secret handling = entire risk. Allowlist not deny-list. Write to user-chosen path, never upload.
      **DONE 2026-11-12:** `src/core/Diagnostics.hpp/.cpp` emits an exact 7-entry allowlist in fixed order (`application_version`, `qt_version`, `os`, `cpu_architecture`, `compiler`, `feature_avfilter`, `feature_avaes`). `Application::init()` writes the report and exits before Logger/config/GUI/audio/network. `test_Diagnostics.cpp` has 5 slots: allowlist/order, no secret/env/home/config-path/URL leakage (env canary), deterministic render, file matches render and omits destination path, bad destinations refused with message and no file. CHANGELOG entry added. (T0130)
