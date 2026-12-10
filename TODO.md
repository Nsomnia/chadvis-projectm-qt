---
schema: 1
updated: 2026-12-04
---

# ChadVis backlog

Active items only. Done, dropped and refuted items live in
[`docs/dev/TODO-archive.md`](docs/dev/TODO-archive.md).
Rules: [`AGENTS.md`](AGENTS.md). Claims: [`scripts/task.sh`](scripts/task.sh).
Suno routes: [`docs/suno_api/ENDPOINT-INVENTORY.md`](docs/suno_api/ENDPOINT-INVENTORY.md).

## Agent loop

```bash
./scripts/task.sh next          # ranked, ready, unclaimed
./scripts/task.sh claim T0477   # atomic; exit 3 = taken, take the next
# work, then: mark here, VERIFY line, release, CHANGELOG if notable, owning doc
./scripts/task.sh release T0477
```

Full closing sequence: `AGENTS.md` "Task loop". Claim before you start; never leave
a claim on disk when you stop.

## Grammar

```
- [<mark>] <ID> <title> (<files>) [P] #tags (after: <IDs>)
```

- `<ID>` — stable, never reused.
- `(<files>)` — write set. Intersecting file lists = conflict.
- `[P]` — parallelizable: disjoint from every live claim's files.
- `#tags` — cost of delay: `#risk-high #cod-high #blocks-ui #security #data-loss #perf #feature`.
- `(after: T####)` — dependency; `task.sh next` honours it.

| Mark | Meaning |
| --- | --- |
| `[ ]` | todo, unclaimed |
| `[~]` | claimed — agent on it |
| `[?]` | written, NOT verified |
| `[x]` | done and verified (only finished state) |
| `[!]` | blocked, reason inline |
| `[-]` | dropped |

`[x]` needs a `VERIFY` or `CHANGE` line in `STATUS/<id>.log`; `task.sh audit` fails
without it. Finished items move here → `CHANGELOG.md` + `docs/dev/TODO-archive.md`.

**Ranking is positional within the tier.** P0–P3. No computed score. Cold start:
T0346 → T0334 → T0391 → T0417/T0463; T0395/T0396 for structure, T0405 behind T0397.
`SunoController` is already a facade — do not split it by size alone.

## P0 — product broken, data corrupted, or secret exposed

- [ ] T0346 **Bring every non-Studio Sun capability into product** (`src/suno/`, `src/qml_bridge/`) #feature #user-priority
      11 families, build/partial/missing per grep. Owner grant (AGENTS.md "Authorized live work")
      replaces capture requirement — agent may call any authenticated route, record at `[T1]`.
      Per-family sub-tasks in [`docs/backlog/T0346.md`](docs/backlog/T0346.md).
      **UI surface evidence (2026-10-31):** a recorded session's surfaces are catalogued in
      [`docs/suno_api/UI-SURFACE-INVENTORY.md`](docs/suno_api/UI-SURFACE-INVENTORY.md) —
      playlists incl. recover/delete, trash restore-vs-permanent, Voices from a recording,
      cover art, Hooks/Albums/Workspaces/History sections, multi-modal v6 create. Surfaces
      only; every route behind them still needs a capture.
      Stale check 2026-11-07: 165 constants, 38 referenced, 127 with zero call sites. Enrichment reads, generation submit+poll, trash restore already landed. Next verifiable chunks are T0383 reads, T0362 step 1, cover art chain.

- [ ] T0334 **First library sync: ~3.4s/page, 6 min spinner for 2k clips** (`SunoLibraryManager.cpp`) #risk-high #perf
      Page size now 100 (was 20). 2147 clips = 22 round trips. (a) shipped. (b) open — resume not restart.
      (c) open — `{complete, pagesFetched, expectedTotal}` unconsumed, no progress number.
      User's extension corroborated: 100/page, 6752-clip library = ~68 round trips.
      **(b)+(c) DONE 2026-11-08:** a mid-sync failure keeps `pagesLoaded_` and holds the cursor, so `requestNextPage()` retries the failed page; `librarySyncSettled` now carries `pagesFetched` and status messages state clips across pages. No `expectedTotal` exists in the feed, so none is invented. Regression test `failedPageIsRetriedNotRestarted`. Remaining: real 2k-clip wall-clock measurement.

---

## P1 — correctness, robustness, debt that will bite

- [?] T0356 **Suno OAuth 2.0 loopback flow — in-app sign-in** (`src/suno/auth/`, `docs/suno_api/`) #feature #blocks-ui
      `POST /api/v2/external/oauth/register/` → 201 with `client_id`. Loopback on arbitrary port accepted.
      (a) sign-in UX viable now: browser → Google/FB → loopback → refresh token. No cookie harvest.
      (b) replacing `__session` unproven: token is MCP-scoped (`resource=https://api.suno.com/mcp`).
      Companion: `biyan113/suno-mcp` oauth.go.
      **MCP launched, auth chain verified 2026-10-31** (unauthenticated `[T1]`, no credentials attached):
      `api.suno.com/mcp` challenges per RFC 9728 → RFC 8414 server metadata at the same
      `external/oauth` family (authorize/token/revoke/register/jwks, PKCE S256, refresh grant).
      The resource exists; the register probe's token has a home. Full chain:
      [`docs/suno_api/MCP.md`](docs/suno_api/MCP.md). What closes (b): one authorized exchange —
      mint a token, answer MCP `initialize` with it, and one studio-api read to see if it speaks both.
      **(a) implemented 2026-10-31 as `SunoOAuthLoopback`** (register → PKCE S256 → system browser →
      127.0.0.1:0 `/callback` → token exchange), wired to Settings → Account ("Sign in with Suno
      (official OAuth)"); token set stored under credential key `suno/mcp`, deliberately NOT
      `suno/default`. 9 unit tests (RFC 7636 vector, authorize-URL parameters, callback parser,
      query decoding, state/emptiness). **Locally verified 2026-11-09** (`test_SunoOAuthLoopback`
      1/1 ctest). **Not verified live**: a browser run and the token exchange
      itself — MT-level.

- [ ] T0357 **Suno MCP Beta: chat surface in ChadVis** (`src/suno/`, `docs/suno_api/MCP.md`) #feature
      Suno launched an official MCP server (`https://api.suno.com/mcp`, beta, early access). No API key —
      OAuth approve once; songs save to library, spend credits, works on Free.
      Capabilities announced: create from chat, upload own audio (voice memo → song), remix
      (covers/mashups/extend), Voices. Board answer to Turnstile may improve again: instead of handing
      the user to suno.com/create, walk the RFC 9728→8414→register/authorize/token chain (T0356's
      client) and speak MCP directly. Early-access gate:
      <https://sunomusic.typeform.com/to/JMPYxZqQ>. Facts + setup + probe evidence in
      [`docs/suno_api/MCP.md`](docs/suno_api/MCP.md).
      **MCP client landed 2026-11-06:** `src/suno/SunoMcpClient.{hpp,cpp}` + `test_SunoMcpClient`
      (7 cases, JSON/SSE framing, fail-closed). Still open: bridge wiring, chat surface,
      live handshake. Bearer from `suno/mcp` (T0356), never `suno/default`.

- [~] T0358 **Reactive GUI Phase 0 + 1: motion tokens, reduced motion, juicy primitives** (`src/qml/styles/Theme.qml`, `src/qml/components/AppButton.qml`, `src/qml/components/AppSlider.qml`, `src/qml/components/AppSwitch.qml`, `src/qml/components/AppComboBox.qml`, `src/qml/components/AppTextField.qml`, `src/qml/components/AccountChip.qml`, `src/qml_bridge/SettingsBridge*`) #feature #blocks-ui
      Plan: [`docs/dev/REACTIVE-GUI-PLAN.md`](docs/dev/REACTIVE-GUI-PLAN.md) §3–§4. Add
      `durationMicro`/`durationPop`/`motionScale` to `Theme.qml` (no new singleton yet),
      persisted `SettingsBridge.reduceMotion` seeded from `main.qml`, gate existing animations on
      `motionScale`, extend `AppButton`/`AppSlider` without breaking public API, add new
      `Wiggle.qml`, `GlowFrame.qml`, `RefreshSpinner.qml` (register every new file in
      `cmake/Sources.cmake`), replace the 4 copy-pasted 900 ms spinners, activate dormant
      `glowAccent`/shadow tokens. No Qt 6.12-only APIs (floor is 6.8). Verify: `lint-qml.sh`,
      `./build.sh --fast --tests`, Qt Quick Tests, QML Profiler traces. Agent on it 2026-11-01
      under Derek's standing authorisation to push to `main` and keep working; no Qt build
      exists in the agent VM, so desktop `./build.sh --fast --tests` + a real run remain the
      verification gate before any Phase 0/1 code is claimed complete.

- [~] T0359 **Reactive GUI Phase 2: GUI for the 11 wired Suno mutations + generation + notifications** (`src/qml/components/ClipDetailSheet.qml`, `src/qml/components/ClipCard.qml`, `src/qml/components/PlaylistStrip.qml`, `src/qml/views/LibraryView.qml`, `src/qml/views/CreateView.qml`, `src/qml/views/NotificationsView.qml`, `src/qml/components/NavRail.qml`) #feature #blocks-ui (after: T0358)
      Plan: [`docs/dev/REACTIVE-GUI-PLAN.md`](docs/dev/REACTIVE-GUI-PLAN.md) §6.1–§6.4. The 11
      verbs in `SunoMutationsSection` have zero QML callers today (T0011's UI gap): add a
      mutation section + overflow menu to `ClipDetailSheet`, a context-menu entry on `ClipCard`,
      playlist rename/description/cover/add/remove/reorder, new `Toast.qml` +
      `GenerationStatus.qml`, generation state visuals for every `generationState` (including
      captcha-required browser handoff — no fake in-app token input), notification badge on the
      rail + mark-all-read feedback. Optimistic UI forbidden for mutations except playlist
      reorder with a specified revert. Optional in this phase, only if prioritised: §1.4
      one-method surfaces (like/unlike, playlist create, playlist trash) + T0348 doc fixes.
      **Part 1 done 2026-11-08:** `ClipMutationsSection.qml` (+ `ClipActionMenu.qml`) in `ClipDetailSheet`, both registered in `Sources.cmake`. Live-verified consumption states the card is recycling-safe (settle note resets on `clipData` change, so a recycled card never carries another clip's note). Gate honesty is per-gate (library/sharing/playlists rows in `SunoBridge.gateStatuses`, absent row = denied → fail-closed), state changes only on `accepted` (no optimistic flips), and the section renders `mutationsUnavailableReason` verbatim when nothing permits. `SunoBridge` now also forwards `is_public` into the clip-variant map (the feed field existed, was dropped before QML). Two defects found at integration time and fixed by the orchestrator: (1) `ClipMutationsSection` without `import QtQuick.Controls` failed to load (`ToolTip.visible` = "Non-existent attached object"), (2) four per-row `shakeAnim` ids collided ("id is not unique") leaving the whole LibraryView chain unavailable. Reorder (`reorderPlaylistTracks`) needs a C++ index follow-up since `playlistClips` carries no relative index. Part 2 (Toast, NavRail, CreateView, LibraryView) remains.

- [ ] T0349 **Persona: reads and create are `[T1]` now, zero code** (`SunoEndpoints.hpp`, `SunoPersonaService.*`, `src/qml/panels/settings/`) #feature
      HAR-11 (2026-11-06) captured all three: `GET /persona/get-personas/`,
      `GET /persona/get-persona/{id}/`, `POST /persona/create/` with its full body
      (ENDPOINT-INVENTORY §4.10, §5.14). Reads are idempotent — wire them first.
      `create/` spends credits and needs `rights_clearance_available` honoured, so it comes after
      the upload chain (T0362). Untested twins stay out: `get-loved-personas/`,
      `get-followed-personas/` are still extension-only `[LEAD]`. UI behind `Personas` gate.
      READS DONE 2026-11-08: `SunoPersonaService` reads `GET /persona/get-personas/` and `GET /persona/get-persona/{id}/`; id/name typed, the rest kept in `raw`. `create/` still open after T0362 upload chain. Live GET 200 still open.

- [ ] T0365 **Listen for Credits: a route family that EARNS credits, zero code** (`src/suno/SunoPreferencesService.*`, `src/qml/panels/settings/`) #feature #user-priority
      Persona HAR 2026-11-06 captured the whole program (ENDPOINT-INVENTORY §5.15): `summary`,
      `tasks`, `submit`, `tasks/release-buffer`, `rewards`, `stats`, `leaderboard`, `profile`,
      plus the `listen_and_rank` survey. Reading a task and playing its clips costs nothing and
      pays credits per accepted rating (`daily_submit_cap: 200`, streak reward at 5 tasks/day).
      **The submit step is captcha-gated**: it answers 403 `verification_required` until the
      owner's browser handoff completes. So build the read side + a queue view, and hand the
      submit to the browser rather than faking it. Always `release-buffer` a claimed task that
      will not be finished — abandoning tasks degrades availability.
      READS DONE 2026-11-08: `SunoPreferencesService` reads `summary`, `tasks`, `rewards`, `stats`, `profile`, `leaderboard` as raw objects. Submit stays browser handoff. Live GET 200 still open.

- [ ] T0170 **Overlays/karaoke cannot appear in recorded video** (`VisualizerWindow.cpp`, `src/recorder/`) #risk-high #blocks-feature
      Recorder captures native GL context; QML scene graph is sibling on top. GL compositing impossible.
      FFmpeg post-pass (T0108/T0114) is mandatory, not optional.

- [ ] T0173 **projectM broken-preset retry: premise needs GL evidence** (`Bridge.cpp:48`) #risk-medium
      Inspection says premise wrong. projectM has two callback slots: `requested` (overwritten) and `failed` (untouched).
      Retry lives in `failed` handler. Do not "fix" on current evidence. Needs real window + corrupt `.milk`.

- [?] T0199 **"Sign in with Google" opens browser, extracts nothing** (`src/suno/auth/`) #blocks-ui #risk-high #cod-high
      Clerk flow delivers code to `auth.suno.com`, never 127.0.0.1. Fix: harvest browser cookie store.
      `HttpOnly` blocks `document.cookie` but not on-disk SQLite. `bin/freshtok.py` already does Brave on macOS.
      Implement in C++: copy DB (WAL-safe), decrypt Chromium cookies, assemble header, hand to `SunoClient::setCookie()`.
      **Code complete, all gates green, one leg unverified**: human pressing the button (MT-001-D2).

---

## P2 — robustness, cleanup, debt

- [?] T0355 **Song-page detail: ancestry, remix count, comments, similar** (`SunoClipDetailService.*`, `SunoBridge.*`, `ClipDetailSheet.qml`) #feature
      4 GETs wired: `/clips/{id}/attribution`, `/gen/{id}/comments`, `/clips/remixes/count?clip_id=`, `/clips/get_similar/?id=`.
      Each section settles independently. Failed read leaves sheet as-is. `load("")` on close drops detail.
      8 test cases pass. **Not verified**: live bodies — parser keys from catalogue, not capture.

- [?] T0351 **Generation submit+poll exist; captcha token missing** (`SunoGenerationService.*`, `SunoBridge.*`, `CreateView.qml`) #feature #blocks-ui
      Wired: `/c/check` preflight → `/generate/v2-web/` flat body → `/clips/get_songs_by_ids` poll (4s, 90 tries).
      9 tests pass. **Blocked**: account preflight answers `captcha_version: 2` (Cloudflare Turnstile).
      Submit without token = 422 `token_validation_failed`. Board answer: never solve Turnstile, hand off to browser.

- [ ] T0353 **App hung after clicking around; no repro** (`src/qml/`) #risk-high
      User report 2026-10-30. Not reproduced under `--debug` headless. Two suspects closed: library paging behind
      playlist view (fixed), `PlaylistStrip.qml` missing from `cmake/Sources.cmake` (fixed). Next: run with
      `QT_LOGGING_RULES="qt.qml.binding.removal.info=true"`.

- [-] T0354 **Link time: `mold` can't help on macOS, `ld64.lld` can** (`build.sh`, `TargetSetup.cmake`) #perf
      `mold` is ELF-only. Old claim "245 s vs 228 s" unreproducible: paired benchmark 2026-11-08 on this box (same link line, 8 reps, `tests/unit/unit_tests`) medians 1.051 s Apple ld vs 1.051 s ld64.lld. Link is not the bottleneck (~1 s/link); the 31 redundant links are (T0453). No linker swap.

- [x] T0502 **C++ comment cleanup to Linux-kernel style** (`src/`) #cleanup
      135 files across `src/` were rewritten to why-not-what `//` comments: 12,000-odd comment lines cut by roughly a third to two thirds per file (e.g. `SunoEndpoints.hpp` 583→432, `LoudnessAnalysis.hpp` 492→205, `VideoRecorderFFmpeg.cpp` 524→359, `Theme.qml` 264→130). Every `[T1]`/`[LEAD]` label, capture date, contract shape, threading invariant, measured number and never/do-not rule survives; dated diaries, commented-out code, banner rules and duplicate rationale are gone. CHANGE: comment-only edits proven per file by a token-stream diff against `HEAD` (code and string literals byte-identical), 135/135 pass; no compiler existed in this environment, so `T0503` still owns the build.

- [ ] T0503 **Verify build on the user's desktop machine** (`build.sh`) #blocker
      The 2026-12-04 cleanup session had no cmake/ninja/Qt6 (g++ only), so every
      comment, doc and cmake edit from it is unbuilt and unlinted. First gate:
      `./build.sh --fast --tests`, then `ctest --test-dir build-fast/tests`, then
      `./scripts/lint-qml.sh`. Record results in `STATUS/T0503.log`.

- [ ] T0504 **Comment density in the still-verbose tail** (`src/suno/`, `src/recorder/`, `src/qml/`) #cleanup
      The 2026-12-04 pass covered the worst 135 files. Remaining targets are files
      between 15% and 30% comment density plus the long file headers kept on purpose
      (`RenderExecutor.hpp` ~60 lines, `SunoEndpoints.hpp` provenance). Apply the
      same policy: why not what, no diary, no loss of contract facts.

- [!] T0327 **Credential-store handoff is captured lambda across threads** (`SunoClient.cpp:267-335`) #risk-high
      TSan sees write+read with no edge 206 times. Handoff correct today but suppression is wrong — real race
      indistinguishable. Fix: parameterless queued call with mutex-guarded slot. Target: zero reports on
      `TestSunoRequestEpoch` and `TestBoundedBody`.
      **ANALYZED 2026-11-08, blocked on reproduction (not on a design choice). Verdict: a benign TSan false positive, not a real race.** The three reports are the closure's own capture storage, not project state: `QCallableObject`'s constructor writes the functor on the posting thread, and `impl()` reads it on the receiving thread (`qobjectdefs_impl.h:548`). The happens-before edge is `QCoreApplication::postEvent`'s event-queue mutex inside libQt6Core, which has zero `__tsan_*` symbols, so TSan cannot see it. `restoreInFlight_`, `restoreDiscarded_`, `restoreGeneration_`, `restoreCompletions_` are not part of the race (same thread by construction, and `kCompletionConnectionType` is pinned queued). `cmake/tsan.supp` is deliberately empty and its own rule forbids an un-reproduced entry, so the drafted `race_top:qobjectdefs_impl.h` entry (fallback `race:QCallableObject`) is not added. Next action: one `--tsan` lane run over `test_SunoRequestEpoch` + `test_BoundedBody`, capture the symbolized report, confirm the substring, then add the entry and amend `INVARIANTS.md:64-81` (which currently requires tsan.supp to stay empty) in the same commit.

- [ ] T0318 **Saved stream carries no lyrics, no user-settable tags** (`SunoDownloader.cpp:832-900,1085`) #feature #risk-medium
      `lyrics` empty for 2147/2147 clips. 775 carry `aligned_lyrics_json`. MP4 branch writes no `©lyr`.
      Fix: write `©lyr` from `clip.metadata.lyrics` or DB aligned-lyrics. Fill sidecar. No tag override exists yet.

- [ ] T0051 `QTP0004` deliberately disabled, 58 QML files away from `qt_add_qml_module` (`TargetSetup.cmake:129-134`) #risk-medium
      Enable and fix relative imports, or flatten QML tree. 6.8 can generate per-directory `qmldir`s.

- [-] T0065 `SunoOrchestrator` permanently-failing stub with unreachable members (`SunoOrchestrator.cpp:14-44`) #cleanup
      Both methods only `emit errorOccurred`. Private handlers never called. `client_` written never read.
      **Not a bug to "fix" (2026-11-07):** the failure is an intentional fail-closed gate —
      B-Side Chat endpoints are uncaptured (AGENTS.md), so the stub must refuse. `onMessageFinished`/
      `onHistoryFinished` are real parsers, not dead code; they fire once a route is wired. Keep until
      a capture exists, then wire. Do not delete the stub to "clean up".
      **CLOSED 2026-11-08:** re-grep confirms both handlers are real parsers and the stub is the intended fail-closed gate; nothing to change until a capture exists.

- [-] T0080 Two writes to bound `value` on `AppSlider` fight each other (`KaraokeSettings.qml:52`, `RecordingPanel.qml:180,264`) #risk-high
      Use `onMoved` not `onValueChanged` per Qt docs.
      **Stale premise (2026-11-07):** both cited call sites already use `onMoved`. Remaining
      `onValueChanged` sites are OverlayPanel.qml / AppColorPicker.qml, which bind a display value,
      not a settings write — no two-way fight. Re-grep before acting; likely closable as no-op.
      **CLOSED 2026-11-08:** `KaraokeSettings.qml` no longer exists; the remaining cited site (`RecordingPanel.qml:180`) uses `onMoved`. No two-way write exists.

- [ ] T0083 Contrast failures real but not where old claim said (`Theme.qml`) #cleanup
      `textDisabled` 1.95–2.77:1, `recording` 3.07:1, `textSecondary` 3.46:1, `error` 3.60:1.
      Real defect: text over projectM canvas (`glassBackground` 85% opaque → ~1.3:1).

- [ ] T0084 ~58 raw unthemed QtQuick.Controls where `App*` wrapper exists (`src/qml/`) #cleanup

- [~] T0451 **Drain QML incubation in `aboutToQuit`** (`src/core/Application.cpp`) #cleanup
      The production counterpart of T0180's test fix: if the app quits during the first event-loop
      turns, the engine can be destroyed with objects still being created. The probe proposed a drain
      in `aboutToQuit` before member teardown (engine before audio, matching `Application.hpp:136-138`).
      **Done 2026-11-09:** `Application::aboutToQuit` drains incubation on the GUI thread first via the static seam `Application::drainQmlIncubation(QQmlApplicationEngine*)`: null-engine no-op, then bounded `processEvents(ExcludeUserInputEvents, 50)` chunks until `incubatingObjectCount() == 0` with a 5s deadline (logs and continues). Engine-before-audio order preserved. Qt 6.12 readiness is `incubatingObjectCount() == 0` (there is no `isReady()`, and the header is `QQmlIncubationController`, i.e. with an "ation"). The integration slot `earlyQuitDrainsIncubationViaProductionHelper` covers the null no-op (always meaningful) but SKIPs with an honest reason on platforms where navigate completes creation synchronously — the >0 precondition cannot be reproduced there, and the drain call itself is the same production path.

- [ ] T0452 **qmlcachegen (Qt 6.12) segfaults on member access on a QVariantMap** (`docs/dev/`, `TODO.md`) #risk-medium
      Reading `.outcome` off a `QVariantMap` returned by a Q_PROPERTY (`SunoBridge.lastSettle || {}`)
      made `qmlcachegen` exit 139 (SIGSEGV) during AOT generation; removing the member access made the
      same file compile. Bisected 2026-11-08: `.outcome` access crashes, `|| {}` alone does not, plain
      expressions and object-literal returns are fine. Workaround in place: the settle sentence is
      computed in C++. Verify: keep any QML free of member access on map-typed properties, or track the
      Qt fix and revert.

- [-] T0085 `TextAccessible` names hardcoded English (`src/qml/`) #cleanup
      **DROPPED 2026-11-12 (phantom symbol; real concern owned by T0117).** No
      `TextAccessible` type exists anywhere: `grep -rn TextAccessible src/` returns
      zero, and the only `git log -S"TextAccessible"` hit is `39e54ba`, the backlog
      commit that introduced the phrase. The underlying concern is real but already
      tracked by **T0117** (Localization: zero `qsTr` across 58 QML files, ~200
      user-visible literals): `grep -rc "Accessible.name" src/qml/` finds 126
      hardcoded English names and `qsTr` appears zero times. Fixing hardcoded
      strings means doing T0117, not inventing a wrapper that does not exist.
      No code change. STATUS/T0085.log.

- [ ] T0461 **Make token-efficiency guidance portable and fail-open** (`docs/dev/SKILLS.md`, `.kilo/rules/rtk-rules.md`, `.opencode/skills/`, `.opencode/opencode.jsonc`) #cleanup
      Audit: RTK guidance exists only for Kilo; OpenCode has no active plugin configured; no `caveman` skill exists in this repository. Add a compact shared skill/rule for targeted reads, batched calls, concise output, and RTK only when available. Treat caveman style as optional for summaries, never code/docs; verify any plugin's source and compatibility before enabling it. No build/runtime dependency and no false claim that a tool is installed.
- [ ] T0462 **Specify safe autonomous task orchestration across harnesses** (`docs/dev/SKILLS.md`, `.opencode/skills/planning-and-task-breakdown/SKILL.md`) #cleanup
      The existing `AGENTS.md` already says to continue without asking for routine work; make the planning skill operational: choose the highest eligible P-tier item, honor dependencies/write-set conflicts/leases, parallelize only disjoint work, and keep integration + verification with the orchestrator. Ask only for owner-only evidence, consent, irreversible actions, or product decisions; record external blockers and continue with the next eligible item. Change `AGENTS.md` only if this audit finds a rule gap.
- [ ] T0463 **Split SunoBridge into domain-specific QML adapters** (`src/qml_bridge/SunoBridge.cpp`, `src/qml_bridge/SunoBridge.hpp`, `src/qml_bridge/`, `tests/unit/qml_bridge/`) #cleanup (after: T0417)
      The 1886-line TU / 539-line header still combine library, account/auth, discovery/notifications, playlists, generation/upload, and clip-detail state and forwarding; mutations and downloads already have section objects. After T0417 maps the public callers, extract cohesive domain adapters while retaining the current singleton/API as a compatibility facade. Preserve signal/property semantics and singleton lifetime; keep the existing QML module target unless build measurements justify a split. Verify bridge tests, QML registration, and the full build.

- [ ] T0093 No warnings-as-errors, clang-format/clang-tidy enforced nowhere (`Compiler.cmake:80-83`, `.github/`) #risk-medium
      Add non-blocking `git clang-format --diff main` report step.

- [ ] T0097 `unit_tests` one binary, one `QCoreApplication`, 31 suites sequential (`test_main.cpp:38,41-72`) #risk-medium
      Crash/hang in suite 30 loses suites 1–29.

- [ ] T0100 `SunoLibraryMutations` 26KB write-path logic, zero tests (`src/suno/`) #risk-high #data-loss
      Also untested: `SunoDatabase`, `SunoBridge`, `SunoController`, `ClipResolver`, `PresetPersistence`,
      `RatingManager`, `CliUtils`, every QML bridge. Entire UI has zero tests.
      **PARTIAL 2026-11-11 (premise partly stale):** `test_SunoLibraryMutations.cpp`
      is now a comprehensive suite (body builders, endpoint templates, verb names,
      outcome classification, gate refusals, and cover-image wire success/404/500),
      added incrementally by T0011/T0348/T0363/T0434 -- so "zero tests" no longer
      holds for the write-path logic, and `SunoDatabase` gained tests via T0392.
      Added here: `clipTrashWireSendsFlatBodyToCollectionRoute`, the first generic
      enabled-mutation wire test (flat `clipTrashBody` really sent, `/gen/trash`
      collection route invents no id, 204 -> Accepted, no parse). VERIFY in
      STATUS/T0100.log. **Still open:** the "every QML bridge / entire UI has zero
      tests" half -- QML has no test harness and needs a real window/designer, so it
      is not automatable headlessly (see P2c session checkpoint).

- [ ] T0156 **Encoder teardown blocks GUI thread** (`VideoRecorderCore.cpp:168`, `RecordingBridge.cpp:323`, `RenderExecutor.cpp:802-807`) #risk-high
      `stop` → `flush()` + `cleanup()` blocks on encoder drain. Fix: finalise on worker, post completion.

- [ ] T0157 **GUI-thread reentrancy: render runner joins own worker mid-pump** (`RenderExecutor.cpp:516-518`) #risk-high
      `enqueue` → `pump()` → `runner_()` runs synchronously on GUI thread. Queue makes no progress while GUI blocked.
      Fix: post runner to thread.

- [ ] T0158 **`RenderQueue::settle` runs receipt write on caller thread** (`RenderQueue.cpp:515` → `RenderJob.cpp:252`) #risk-medium
      Every render completion does 3 blocking syscalls on GUI thread. Fix: queue the receipt write.

- [ ] T0159 **`retireSlot` holds `JobSlot&` across call that re-enters `jobRunner`** (`RenderExecutor.cpp:844-854`) #risk-medium
      `slots_.push_back` may realloc, stale `slot`/`index`. Fix: erase slot before reporting failure.

- [ ] T0108 Muxed subtitle tracks: `libavfilter` + `libass` behind CMake option (`Dependencies.cmake`, `SubtitleBurnIn.cpp`) #feature
      `subtitles=filename=subs.ass:fontsdir=…`. `mov_text` for MP4, `webvtt` for WebM. Local FFmpeg has libass/libfontconfig.

- [-] T0113 `.gitignore` gaps (`build.log` present, `.DS_Store` files in tests/resources/docs) #risk-medium
      **Verified no-op (2026-11-07):** `.DS_Store` (line 145) and `build.log` (line 170) are already
      gitignored; `git check-ignore` confirms every stray file, none are tracked. Nothing leaks into commits.
      **CLOSED 2026-11-08:** `git check-ignore build.log .DS_Store` resolves both; re-verified, still a no-op.

- [-] T0114 Confirm `libavfilter` NOT currently linked (`Dependencies.cmake:142`) #risk-medium
      **Verified no-op (2026-11-07):** libavfilter is an OPTIONAL dep gated by CHADVIS_HAS_AVFILTER;
      the no-libavfilter path degrades to `burnInUnavailable` (no post pass), as designed. Already done.
      Burn-in relies on UI gate. Adding post-pass must degrade to "no post pass" on stripped distro.
      **CLOSED 2026-11-08:** `cmake/Dependencies.cmake` still gates libavfilter behind `CHADVIS_HAS_AVFILTER`; the degradation path is the design.

- [ ] T0115 Song/preset import must work with no Suno account (`docs/PIVOT_PLAN.md`) #feature
      Local-file path = cheapest insurance against upstream disappearing. Prerequisite for batch rendering.

- [ ] T0116 Render-job model and queue exists, no producer (`Bridge.hpp:59-68`, `SunoWorkspace.hpp`) #feature

- [ ] T0338 **Windows vcpkg ports unpinned, CI reproducibility zero** (`windows.yml:130-160`) #risk-medium
      No `vcpkg.json`. Add manifest with `builtin-baseline` commit. Delete explicit list.

- [?] T0454 **PCH defeats ccache (1,603 `could_not_use_precompiled_header`)** (`build.sh`, `src/pch.hpp`) #perf
      Exported in build.sh (unseen-by-default): CCACHE_SLOPPINESS=+include_file_ctime/mtime/modules, NOHASHDIR=1,
      MAXSIZE=20GiB. Verified via `ccache --show-config`.
      **Not verified**: uncacheable < 5% needs a full --tests from cold cache on this box. Current: 18.5% (was 20.4%).

- [ ] T0455 **Top-5 header fan-out (900 TUs)** (`Types.hpp`, `Result.hpp`, `SunoClient.hpp`, `SunoEndpoints.hpp`) #perf
      Split `<filesystem>`/`<span>` out, forward-declare, split endpoints per service. Verify: `ninja -t deps` top header < 100.

- [ ] T0457 **Cache sharing: remote storage, 2013 MBA as cache server only** (`build.sh`, CI) #perf
      ccache `remote-storage` (S3/GCS/Redis) or sccache Redis on 2013 MBA. No `distcc`/`icecc` (toolchain parity).
      Detail: [`docs/dev/BUILD-SPEED.md`](docs/dev/BUILD-SPEED.md).

- [ ] T0458 **QML qmlcache (59 TUs) + unity build in fast loop** (`TargetSetup.cmake`, `CMakeLists.txt`) #perf
      Interpreted QML in `CHADVIS_FAST_ITERATION`; `CMAKE_UNITY_BUILD` batch 8 after T0454. Verify: `--tests` cold wall < 50% baseline.

- [-] T0459 **CI ccache key ignores `src/` (`build.yml:241`)** (`.github/workflows/build.yml`) #perf
      **Dropped 2026-11-08:** deliberately not in the key — ccache keys entries on preprocessed source, so source-only changes are correct misses and restore-keys walk back to the last good entry. Including sources would only fragment the bucket.
---

## P2b — endpoint coverage from urls.txt (1058 unique URLs) + UI-07 follow-ups

Evidence: the owner's URL dump at `~/Documents/suno-recon-cat-stealth-modekl/urls.txt`
(1 058 unique; 4 750 URL lines) and the signed-in DevTools HAR
`~/Downloads/suno.com4.har`. Route *existence* below comes from that dump; verbs and
bodies are unproven until a browser walk or an app-originated call captures them.
Promote to `docs/suno_api/ENDPOINT-INVENTORY.md` with the same `[T1]` discipline.

- [ ] T0368 **Queue: `/queue/inject`, `/queue/start` + queue view** (`src/suno/`, `src/qml/`) #feature (after: T0321)
      Playbar Queue is a first-class site surface with no ChadVis counterpart. Capture both
      bodies from the playbar queue affordance; local queue UI is the second half.
- [ ] T0369 **Visuals product family — status-only, fail closed** (`docs/suno_api/OBSERVED-LEADS.md`) #feature
      `/visual/{models,assets,assets/uploads,characters,compositions,cost,generations,plays,presets,prompts/references,prompts/rewrite,signals,workflows}`.
      All 403 `feature_disabled` for this account (UI-07). Record statuses + gate names; do not
      wire. Revisit after T0370.
- [ ] T0370 **Statsig staff-flag override for capability recon** (`docs/dev/`, `docs/suno_api/`) #feature
      The site ships `suno-staff-statsig-overrides` and `suno-staff-flag-toolbar-config`
      (UI-07 bundle strings). A local override reveals gated surfaces without server changes —
      use it to enumerate `visual/*`, `suno_chat/*`, and the flag names behind 403s. Record
      observations only; no server-side writes.
- [ ] T0371 **Custom-model training family** (`src/suno/SunoEndpoints.hpp`, `docs/suno_api/`) #feature
      `/custom-model/{create,edit,archive,bases,pending}`. Training is likely credit-bearing;
      capture with one scratch model from the studio UI, wire reads only, fail closed on writes.
- [ ] T0372 **Clip edit family** (`src/suno/SunoEndpoints.hpp`, `SunoOrchestrator.*`, `docs/suno_api/`) #feature
      `/clips/{adjust-speed,reverse-clip,aligned_clips}` and
      `/generate/{concat/v2,sum,rhymes,upsample,lyrics-mashup}`. Reachable from Remix/Sample;
      trim has no standalone save (range rides the generate body, UI-07). Promote then wire.
- [ ] T0373 **Listen-for-Credits clip-review sub-family** (`src/suno/SunoEndpoints.hpp`, `docs/suno_api/`) #feature
      `/preferences/clip-review/{pending,opt-out,submit}` — distinct from `/preferences/tasks`.
      Capture `pending`/`opt-out` (reversible); the submit stays captcha-gated and untouched.
- [ ] T0374 **Social actions + share attribution** (`src/suno/SunoEndpoints.hpp`, `docs/suno_api/`) #feature
      `/profiles/{follow,block,mutual-followers}`, `/comment/{block,unblock}-user`,
      `/recommend/hide-creator`, `/share/{event,attribute}`, `/song_copy/send-song`,
      `/report_v2/refund_prompt/clicked`, `/image_insights/analyze`,
      `/instrument/describe-doodle`. Follow/block need a scratch second account; reads only.
- [ ] T0376 **Studio multitrack save/render** (`src/suno/SunoEndpoints.hpp`, `docs/suno_api/`) #feature
      `/studio/save-project`, `/studio/render-state`, `/studio/render-state-multitrack`, plus the
      captured `GET /studio/project/{id}`. Create a scratch project, add one clip, save; capture
      bodies, wire reads first.
- [ ] T0377 **Integrations: musixmatch connector** (`src/suno/SunoEndpoints.hpp`, `docs/suno_api/`) #feature (after: T0356)
      `/v2/integrations/musixmatch`, `/v2/integrations/musixmatch/authorize-url`. Owner action:
      connect a real integration; capture `{connections:[…]}` with one attached.
- [ ] T0378 **`v2/integrations` with a real MCP link** (`docs/suno_api/MCP.md`) #feature (after: T0356, T0377)
      Needs a hosted MCP server plus a Suno-side connect. Captures the connected-object shape
      that UI-07 could not (no Integrations surface, `{connections:[]}`).
- [ ] T0379 **Auth/platform endpoint census** (`docs/suno_api/ENDPOINT-INVENTORY.md`) #cleanup
      `auth.suno.com/v1/client/{verify,sessions/{id}/touch}`, `/social/complete/google-oauth2/`,
      `suno.com/api/{docs,graphql,health,healthz,trpc,v1}`. Status-only; not for wiring.
- [ ] T0380 **Persona visibility write — capture when a track uses the voice** (`docs/suno_api/`, `SunoPersonaService.*`) #feature
      Blocked on data state: the Public switch is server-disabled for an unused voice (UI-07).
      Make one scratch generation with the persona, then toggle Public (reversible). Anchors T0349.
- [ ] T0381 **`project/{id}/clips` `update_type:"remove"`** (`SunoLibraryMutations.*`, `docs/suno_api/`) #feature
      `"add"` is captured (UI-07-adjacent); `"remove"` is not. Remove a clip from a scratch
      workspace via the UI, capture the body, and mirror the add path's 2xx handling.
- [ ] T0382 **Uploads status route + processed_clip vocabulary** (`docs/suno_api/`) #cleanup
      `GET /uploads/audio/{id}/` was never observed; poll a stem across its lifecycle and record
      every `processed_clip.status` value (`complete` now known, UI-07). Update §4.10/§4.12.
- [?] T0383 **Wire gen/trash + UI-07 reads into the client** (`SunoLibraryMutations.*`, `SunoClient.*`, `src/suno/SunoEndpoints.hpp`) #feature #blocks-ui (after: T0267)
      Trash/restore contract is now proven: `POST /gen/trash {trash,clip_ids}` →
      `{ids,is_trashed}`; playlist trash/recover is `{undo:true|false}`. Implement both behind
      the existing mutation discipline (2xx = accepted, shape pinned by a unit test), then wire
      the Hooks/History/Albums reads. Anchors UI-07 §4.12.
      **Mutations done 2026-11-07:** `ClipTrashRestore` (`setClipsTrashed`) and
      `PlaylistTrashV2` (`setPlaylistTrashed`) in `SunoLibraryMutations`, bridge
      wrappers `setClipTrashed`/`setPlaylistTrashed`, `test_SunoLibraryMutations`
      pinned (6 cases). **Reads still open:** Hooks/History/Albums constants exist
      (`VIDEO_HOOKS_*`, `PROFILES_LISTEN_HISTORY`, `UNIFIED_FEED`); shapes for
      history/trashed now in §4.12; no read service exists yet.
      READS DONE 2026-11-08: `SunoLibrarySectionService` reads `GET /clips/trashed_v2` (`{clips:[...]}`) and `GET /profiles/listen-history` (`{history:[{content:...}]}`) as raw objects. Hooks/Albums still open. Live GET 200 still open.
      HOOKS DONE 2026-11-08: `SunoHooksService` reads the three Hooks GETs as raw objects. Albums still open.
      ALBUMS DONE 2026-11-08: `SunoAlbumsService` posts `library_albums` to `POST /unified/feed`. T0383 reads complete; live 200 still open.
- [ ] T0384 **Feature-flags authed shape** (`docs/suno_api/`) #cleanup
      The app never calls `/api/feature-flags`; the browser 401s (Bearer-only). Capture only
      through an app-originated call (bookmarklet/extension holding the app's own header), never
      by pasting a token into a file.

---

## P2c — recon triage 2026-11-08 (read-only pass, writer-ready)

> **Session checkpoint 2026-11-12 (2 verified code commits pushed, `origin/main` = `9296006`; this commit adds backlog hygiene + the checkpoint).** Ran the loop directly in the main session (several delegated workers from prior turns were killed mid-run and left no partial work — confirmed clean tree + no running builds before starting).
> - `bf29e7d` **T0102** — fixed a real correctness bug: `cleanup()` now releases `hwFrame_`/`hwFramesCtx_`/`hwDeviceCtx_` in dependency order, so a software take after a HW take cannot inherit dead HW contexts. Two device-independent test seams + `hardwareStateIsNotStickyAcrossRecordings` exercise the real `cleanup()` headlessly. T0102(b) refuted (no custom AVIO anywhere). CHANGELOG, INVARIANTS, STATUS.
> - `9296006` **T0124** — one canonical `kEncoderPresetSlugs` table in `EncoderSettings.hpp` replaces four hand-written lists; `placebo` added to the Settings combo. Two regression tests: full 10-way round-trip + a drift guard that reads the real QML model. CHANGELOG, STATUS. Discovery noted: T0124's body text (9:16/4:5/1:1, projectM aspect correction) is a separate aspect-ratio concern with no matching TODO item — needs an owner/product decision.
> - Backlog hygiene (this commit): **T0107** `[x]` refuted (`AV_VERSION_INT` is FFmpeg's macro; one correct compile-time `#if`; `pkg_check_modules` already runs; `av_version_info()` never parsed). **T0085** `[-]` dropped (no `TextAccessible` symbol ever existed; real concern owned by T0117 — 126 `Accessible.name`, zero `qsTr`).
> - **Verification on every code slice:** `./build.sh --fast --tests` 378/378 (incremental, ccache warm, no full rebuild), `lint-qml.sh` clean (1374 baseline unchanged), `unit_tests` status 0 / `TestRecorder -> 0`, `ctest --test-dir build-fast/tests -j4` 33/33 (100%), `task.sh audit` OK, all guard scripts green. No PR in play (direct branch push).
> - **For the owner:** (1) Still genuinely blocked here — big P0/P1 Suno features need authenticated captures or GL runtime, QML-heavy refactors need a real window/designer, recorder/HW debt needs a warm sanitizer build + real encode. (2) `scratch/suno.com_create.har` (song-creation capture) was offered as an optional lead for the generation contract (T0346/T0351/T0315); it has NOT been inspected — use only under AGENTS.md §11 sanitization rules, never commit raw HAR content. (3) Release-worthy `[Unreleased]` now has 4 Fixed + 1 Security entry; run `./scripts/release.sh --dry-run` when a release is wanted. (4) Not verified: GL/real-window/audio-device/HW-encode/sanitizers/live recon.

> **Session checkpoint 2026-11-11 (2nd session, post-push; origin/main = 8c92b67; 3 new local commits; fast build 374/374 + ctest 33/33 green on every slice).**
> **Pushed (Task 1):** the 4 inherited commits (`4d3624b`, `f59971c`, `4cb2c02`, `8c92b67`) went to `origin/main`; direct branch push, no PR in play. Confirmed `git status` shows only the unrelated owner `AGENTS.md` edit.
> **Landed, fully verified locally, no live/account/GL evidence needed:**
> - `7b183b9` **T0106 loudness M/S (feature)** — `LoudnessAnalysis` now reports EBU R128 `maxMomentaryLufs` / `maxShortTermLufs` (ungated peak-holds over the existing block grid) + `kShortTermSeconds` + header docs; surround weighting documented as out-of-scope-by-design (`kMaxChannels`=2, no 5.1 producer), not dead code. New test pins them to the -19.993304 LUFS oracle. Library-only (no production consumer yet).
> - `9fc4618` **T0104 closed as stale premise** — whole-tree grep: zero legacy `swr_alloc_set_opts`, zero `av_init_packet`; both APIs are already `swr_alloc_set_opts2` / `av_packet_alloc` (cf. T0101). Docs-only, no source change.
> - `c83b8c7` **T0100 partial (test)** — first generic enabled-mutation wire test (`clipTrashWireSendsFlatBodyToCollectionRoute`): flat body on the wire, `/gen/trash` collection route invents no id, 204 -> Accepted. Also recorded that the item's "zero tests" premise is partly stale (comprehensive suite + SunoDatabase tests already exist); the "entire UI has zero tests" half stays open because QML needs a real window.
> **Verification reality (honest):** each slice ran `./build.sh --fast --tests` (374/374 edges, EXIT 0; only 1–2 TUs recompiled, ccache warm) and `ctest --test-dir build-fast/tests -j4` (33/33, 100%, 0 failed); the two new functions were also run targeted. `integration_tests` was NOT rebuilt (untouched; `check-integration-fresh.py` not needed). **TSan/ASan/UBSan were NOT run** — `build-tsan` has zero cached objects and a cold sanitizer build is a full recompile on this box; none of these slices touch threading, allocation ownership, or memory reuse (pure arithmetic + a test), so a sanitizer adds no evidence here. No GL, real-window, audio-device, or long-duration runtime was exercised. No CHANGELOG entry: library-only / docs-only / test-only work changes no user-visible behaviour (consistent with AGENTS.md §10 and the T0105/T0090 precedent).
> **For the owner — why the loop stopped here (no worthwhile SMALL automatable slice left):** (1) Big P0/P1 features (T0346/T0357/T0170/T0365) need authenticated captures or GL runtime evidence — not automatable. (2) QML refactors (T0406/T0407/T0408/T0412/T0419, T0083/T0085, T0320, T0318) need a real window/designer; `test_ThemeQml` exists but GL/window tests skip headless. (3) Recorder/HW/session debt (T0102 hwFramesCtx_/hwDeviceCtx_, T0156–T0159, T0418) needs a cold sanitizer build + real HW/encode runtime — a full recompile consciously avoided here. (4) Large high-fan-out refactors (T0391 ~83 `fromJson` sites across 10+ `src/suno/*.cpp`, T0395 `VideoRecorderFFmpeg.cpp` 1741 lines, T0396 `SunoClient.cpp` 1683, T0405 `Application.cpp` 917) would trigger wide rebuilds the user explicitly wants to avoid on this 2018 MBA. (5) CI-risky changes (T0093/T0388 warnings-as-errors, T0300 coverage, T0301 static analysis) could break gates and want CI/owner judgment. (6) T0107 is a genuine design decision (compile-time `LIBAVCODEC_VERSION_INT` header guard vs a runtime `avcodec_version()` check; pkg_check_modules already runs at configure, no `av_version_info()` parsing exists) — needs an owner call, not a speculative edit. T0452 still needs the upstream Qt qmlcachegen fix.
> **Concrete next actions:** run `./scripts/release.sh --dry-run` when a release is wanted (the 3 `[Unreleased]` Fixed/Security entries from the prior session are still there); exercise TSan/GL/Windows CI on hosted runners when available; pick the QML lane with a designer; decide T0107. **AGENTS.md was NOT touched, staged, or committed** at any point — its unrelated §18 `workbuddy/hy4free` edit remains uncommitted for you.

> **Session checkpoint 2026-11-11 (four commits: 4d3624b, f59971c, 4cb2c02, + guard; fast build 374/374 + ctest 33/33 green).**
> Landed, fully verified locally, no live/account/GL evidence needed:
> - `4d3624b` **configure-time integrity** — CPM.cmake v0.40.0 vendored + SHA-256-verified every configure; fallback download moved out of the source tree, TLS/hash/status-checked (T0089). Preset pack pinned to immutable commit `0180df21…` with hash-verified archive and a non-fatal idle-preset fallback (T0389). `version.txt` is now a configure dependency, so a release bump can no longer leave the binary/banner/QML reporting the old version — this also fixed 3 pre-existing `TestVersion` failures (T0460, discovered here).
> - `f59971c` **audio UAF fix** — the PCM conversion scratch buffer is allocated once at the max window and never resized; only an atomic window size follows config, so the GUI thread can no longer reallocate it under the sink callback's `std::span` (T0326). Two new regression tests, one a 2000-callback/128-reconfigure concurrency stress.
> - T0090 closed as a stale premise (all CPM deps pinned to SHAs, pffft gone, source cache shared); `docs/dev/DEPENDENCIES.md` "Why not Conan" corrected to match. T0105 closed with an inline "do not migrate" guard comment at `av_hwdevice_ctx_create` (comment-only, single-TU compile verified).
> **For the owner to take stock of:** (1) ThreadSanitizer was NOT run for T0326 — `build-tsan` has no warm objects and a cold `-fsanitize=thread` build is a full recompile on this box; the fix is structural (no shared mutable buffer) plus a concurrency test, but a CI TSan lane would be the belt-and-braces check. (2) Release-worthy `[Unreleased]` now has 3 Fixed/Security entries; run `./scripts/release.sh --dry-run` when a release is wanted. (3) Still not automatable here: the big P0/P1 Suno features (T0346/T0357/T0170/T0365) need authenticated captures or GL runtime evidence, and QML-heavy refactors (T0407/T0408/T0412…) need a real window/designer. (4) Nothing was pushed — `origin/main` is still at `adc5b88`; push when you want these shared. (5) `AGENTS.md` carries an **unrelated uncommitted edit** (§18 subagent model renamed `codebuddy/hy4free` → `workbuddy/hy4free`, timestamped before this session's work) that I did not make and deliberately excluded from all three commits; left for you to commit or revert.

> **Session checkpoint 2026-11-10 (HEAD 50f346d, all 5 CI gates green, clean tree).** Landed this session: build-speed chain (T0453–T0459, module split + BuildConfig + ccache/PCH + budget), T0354 refuted, T0401/T0399/T0400/T0392/T0404/T0393/T0394/T0386/T0387(+offscreen follow-up)/T0391(partial)/T0398/T0390/T0011. Guard fixes: `check-thread-handoffs.py` apostrophe-in-comment bug, `check-endpoints.py` new drift guard, `check-safe-tests.py` extended for ASan scope + gate-regex agreement — all with regression self-tests. Subagent model now `codebuddy/hy4free` (`high`); pass `model:` explicitly on every subagent call (the built-in default still points at the dead `kilo/stealth/crouton-alpha`). Ongoing at compaction: T0328 (AudioEngine handoff refactor) + T0389 (hash-pin feasibility recon) lanes in flight. Next verifiable slices: T0402(a) unblocked ConfigData `quantum_frames` round-trip; T0407 shared StateView (QML, needs a designer); T0391 shared-helper remainder. Big P0/P1 items (T0346/T0357/T0170/T0365) need live captures or GL runtime evidence — not automatable. T0452 needs the upstream Qt qmlcachegen fix (a regex guard would false-positive on `var`-aliased maps); leave as prose.

> **Session checkpoint 2026-11-10 (HEAD ae9b067, release v1.3.0 published with all three platform assets).**
Landed: T0328 (AudioEngine's two cross-thread posts are parameterless queued calls onto private slots;
errors drain from a mutex-guarded queue, emitted outside the lock) and T0402(a) (`[recording] quantum_frames`
is a parsed/serialised/clamped TOML key with a "no consumer yet" disclosure; construction-time injection is (b),
blocked on T0397). Verified locally with unit_tests only (`ctest -R '^unit_tests$'` 1/1 Passed, 140.7 s) plus the
five guard scripts, deliberately avoiding another cold full rebuild on this box. Release v1.3.0 dispatched through
`./scripts/release.sh --tag v1.3.0` after build+windows gates went green at a2adcb4; assets are the Darwin dmg,
Linux tar.gz and Windows zip. Changelog rotated, so `[Unreleased]` is empty and the release gate now refuses an
unwritten release. Next verifiable slices: T0391 shared-helper remainder, T0407 shared StateView, T0417 bridge
Q_INVOKABLE audit, T0406 path-helper dedupe; T0358/T0359 QML lanes still need a real window for motion evidence.

4 parallel read-only lanes (C++ slop, QML/recorder, docs/backlog, tests/build/Suno) on kilo/stealth/crouton-alpha. T0385 was assigned by hand before recon returned; all ids below are fresh T0386+. Overlaps merged (JSON helper, spike audit). Entries already covered by live tasks cross-reference instead of duplicating. Live claims at insert time: T0358 `[~]`, T0362 `[~]` (steps 1 done, cover-art steps open) — write-sets below intersect `src/suno/` and `src/qml/`; do not start touching those trees until claims are released. Ordered P1 first, then P2/P3. Writer lane: pick smallest verifiable slice, run the verification bar below, record VERIFY in STATUS/<id>.log.

- [ ] T0388 **Warnings-as-errors + clang-format/tidy CI step** (`cmake/Compiler.cmake`, `.github/workflows/guards.yml`, `.clang-format`, `.clang-tidy`) #risk-medium
      No `-Werror` and no format/tidy enforcement exists today. Narrows T0093. Verify: `git clang-format --diff main` reported in guards; new warning fails the opt-in job.
- [ ] T0391 **Shared JSON object-parse helper; fix the 3 unchecked sites** (`src/suno/SunoClient.cpp:1490`, `src/suno/SunoAccountManager.cpp:243,297`, `src/suno/`) #risk-medium
      86 `fromJson` sites repeat the parse-error boilerplate; 3 never check. Also merge C++-lane opt* scalar unify (ClipParser vs Mango/ModelCatalog/Clerk). Verify: no unchecked `fromJson` remains; `./build.sh --fast --tests --safe` 16/16.
      **PARTIAL 2026-11-10:** the 3 unchecked sites now check `QJsonParseError` and fail via each file's existing error channel (SunoClient `handleJsonReply`; AccountManager `handleSessionReply`/`handleBillingReply`). unit_tests green, `test_SunoAccountManagerTos`/`Onboarding` green. **Still open:** shared-helper extraction across the remaining ~83 sites + opt* scalar unify.
- [-] T0393 **Unify the API base URL** (`src/suno/auth/SunoOAuthLoopback.hpp`, `src/suno/SunoEndpoints.hpp`, `src/suno/CapturedHosts.cpp`) #risk-medium
      **DROPPED as invalid 2026-11-10** (recon): the 3 "hardcoded occurrences" are the RFC 8414 OAuth issuer of the MCP authorization server (`https://studio-api-prod.suno.com/api/v2/external/oauth/*`), a DIFFERENT API tree from `API_BASE` (`https://suno.com/a/api`). Joining them invents an uncaptured route. T0336 (DONE, TODO.md:62) already recorded this decision deliberately. `CapturedHosts.cpp:68` `kStudioProd` must stay (live alias + allowlist + static asserts). No code change; must not proceed without a fresh capture.
- [ ] T0395 **Split VideoRecorderFFmpeg by ownership boundaries** (`src/recorder/VideoRecorderFFmpeg.cpp`, `src/recorder/VideoRecorderFFmpeg.hpp`) #cleanup
      The 1756-line TU combines output-file reservation/muxing, video and hardware setup, audio resampling/frame assembly, and ASS packet scheduling. Start with low-coupling subtitle and hardware-init seams; keep FFmpeg resource ownership and `cleanup()` order explicit. Verify recorder tests and sanitizers; exercise a real encode for mux/subtitle changes and hardware only where supported. No arbitrary LOC cap.
- [ ] T0396 **Split SunoClient credential worker and network policy seams** (`src/suno/SunoClient.cpp`, `src/suno/SunoClient.hpp`) #cleanup (after: T0401)
      The 1683-line TU combines credential persistence (already a distinct `CredentialStoreWorker` type, but implemented here), auth/session lifecycle, bounded reply-body tracking, serialized retry queue, and endpoint handlers. First move the worker implementation into its own TU without changing its test seam; split further only around proven ownership boundaries. Preserve request-epoch, 401/429 retry, and bounded-body invariants. T0362 is closed, so its old claim restriction no longer applies. Verify `test_CredentialRestoreWorker`, `test_SunoRequestEpoch`, and `test_BoundedBody`.
- [ ] T0397 **De-globalize Config behind an injected interface** (`src/core/Config.hpp`, `src/core/Config.cpp`, `src/core/Application.cpp`, `src/audio/AudioEngine.cpp`) #cleanup
      Two-process-global singletons (`Config`, `Application`) block isolated tests. Verify: tests construct two Configs without global surgery; `CONFIG` macro confined to `main.cpp`.
- [ ] T0402 **Expose audio/render tuning constants as TOML keys** (`src/core/ConfigData.hpp`, `src/core/ConfigParsers.cpp`, `src/audio/AudioQueue.hpp`, `src/audio/VisualizerAudioTap.*`, `src/audio/AudioEngine.*`, `src/recorder/RenderExecutor.*`) #cleanup (after: T0397)
      Verify: each constant has a TOML key + documented default equal to today.
      **Recon 2026-11-10 — premise partly stale.** The constants are NOT unnamed magic numbers: they are already named `inline constexpr` or live in `RenderExecutor::Config` (which `setConfig()` already applies). Real remaining work is (a) TOML/plumbing + (b) construction-time injection. Split:
      - (a) UNBLOCKED, small: add one field to `RecordingConfig` (`ConfigData.hpp:119-130`) + an `X("quantum_frames", quantumFrames, U32)` row in `CHADVIS_RECORDING_FIELDS` (`ConfigParsers.cpp:120-127`) + clamp in `parseRecording`. Pure ConfigData/ConfigParsers, zero T0397 dependency, pinned by the existing `roundTripPreservesEveryField` test. Establishes the pattern for the rest.
      **DONE 2026-11-10 (a):** `RecordingConfig::quantumFrames` (default 8, the executor's `kDefaultQuantumFrames`), a `quantum_frames` row in `CHADVIS_RECORDING_FIELDS`, a 1–32 clamp at the end of the recording-field expansion in `parseRecording`, the key in `config/default.toml`, a row + "not yet consumed" disclosure in `docs/user/CONFIG.md`, and the field in `populate`/`verifyPopulated` so the round-trip test fails if the key is ever dropped. Nothing reads it yet: `RenderExecutor::setConfig()` has no production caller, which is (b).
      - (b) BLOCKED on T0397: `AudioQueue` capacity (:27 36000), `VisualizerAudioTap` rate/chunk/lead/realign (:13,14, hpp:66,69,72), `AudioEngine` debounce (:159 500) — these are needed at construction time and the only route today is the global `Config::instance()`, exactly what T0397 removes. Do NOT touch them before T0397.
      - NOT config (leave): `AUDIO_FRAME_SAMPLES` (:23 8, cache-line geometry), AudioFrame ctor 48000/2 (:36,182 structural), `EncoderSettings.cpp` named preset factories. ConfigData would break layout/tests.
- [ ] T0405 **Decompose Application setup without losing the composition root** (`src/core/Application.cpp`, `src/core/Application.hpp`, `src/core/CliUtils.cpp`) #cleanup (after: T0397)
      The 937-line TU mixes table-driven CLI parsing, process lifecycle/shutdown, config overrides, subsystem construction, and QML setup. `parseArgsFrom()` is already a test seam. Extract parsing and lifecycle/setup phases only where they gain independent tests or ownership; keep `Application` as composition root and preserve destruction order. Verify `--help`/`--dump-config`, startup-failure, and shutdown behavior.
- [ ] T0406 **Deduplicate the file-path helpers into one module** (`src/qml/`) #cleanup
      `fileName`/`localFileUrl`/`toLocalPath`/`toLocalFilePath` copied 12× across 7 files. Verify: single implementation; all 9 call sites delegate; URL unit test covers spaces/`#`/`?`/drive letters.
- [ ] T0407 **Extract a shared StateView (loading/empty/error/retry)** (`src/qml/components/StateView.qml`, `src/qml/views/LibraryView.qml`, `src/qml/views/DiscoverView.qml`, `src/qml/views/NotificationsView.qml`, `src/qml/panels/PresetsPanel.qml`, `src/qml/views/VideoView.qml`, `src/qml/views/CreateView.qml`) #cleanup
      Tri-state copy-pasted 3×; 5 views/panels blank or silent. Narrow of T0076. Verify: one component owns it; PresetsPanel shows empty; VideoView names a null visualizer window; CreateView shows BusyIndicator.
- [ ] T0408 **Extract SettingsPageShell; move AccountPage gate-model logic to C++** (`src/qml/settings/`, `AccountPage.qml`, `SunoBridge`) #cleanup
      7 near-identical Flickable shells; 892-line AccountPage builds 27 gate rows in JS. Verify: one shell used by all `*Page.qml`; gate rows arrive pre-built.
- [ ] T0409 **LyricsPanel: App* wrappers, accessible search, export errors, loading state** (`src/qml/panels/LyricsPanel.qml`, `LyricsBridge`) #cleanup
      Raw Controls, emoji search button with no Accessible.name, silent export failures. Verify: no raw `ToolButton`/`TextField`/`RadioButton`/`Dialog`; export failure shown in-panel.
- [ ] T0410 **Persist the karaoke glow knob and bind VideoView to it** (`KaraokeSettings.qml`, `VideoView.qml`, `SettingsBridge`) #cleanup
      The toggle is local-only; the live view hardcodes `showGlow: true`. Verify: persisted with NOTIFY, survives restart, toggle visibly changes glow on a real window (headless is not proof).
- [ ] T0411 **Shortcuts: ship the editor or stop implying editability** (`ShortcutsSettings.qml`, `SettingsBridge`) #cleanup
      "Coming soon" beside a panel that looks authoritative. Verify: bindings editable and persisted, or the panel is labelled read-only.
- [ ] T0412 **Move color/time math from Theme.qml JS to a C++ singleton** (`Theme.qml`, `AppColorPicker.qml`, new `ColorUtil`) #cleanup
      28 JS functions for color science; `#RRGGBBAA` vs `#AARRGGBB` trap documented because it bit before. Verify: C++ unit tests incl byte-order cases; QML delegates.
- [ ] T0413 **Single save-state model for ClipCard/ClipDetailSheet/LibraryView** (`src/qml/components/`, `LibraryView.qml`) #cleanup
      Same save-state machine 3×; error sentence re-derived per component. Verify: one store owns per-clip state; icon-only AppButtons have explicit accessible names.
- [ ] T0414 **OverlayPanel: themed palette + bounds-checked selection** (`OverlayPanel.qml`, `OverlayBridge`) #cleanup
      Hardcoded 12-color palette; unchecked bridge-array index. Verify: palette from Theme; deleted index degrades safely.
- [ ] T0415 **Replace raw sizes/fonts with Theme tokens** (`src/qml/`) #cleanup (after: T0084)
      Raw `font.pixelSize`, `font.family: "Inter, Roboto, sans-serif"`, `width: 420` etc. Verify: no raw font literals outside Theme; overlay follows `karaokeFont`.
- [ ] T0416 **PresetsPanel: preserve scroll on model change, drop per-star MultiEffect** (`PresetsPanel.qml`, `PresetBridge`) #perf
      Model rebuild loses scroll; ~250 effect layers per 50-row list. Verify: position preserved across `presetsChanged`; no per-item MultiEffect. Needs a real window for jank.
- [ ] T0417 **Audit the bridge surface: consolidate visualizer control, prune dead Q_INVOKABLEs** (`src/qml_bridge/`, qml callers) #cleanup
      Visualizer split across two bridges; SunoBridge has 195 references and apparently uncalled invokables. Verify: every Q_INVOKABLE has a QML or C++ caller or is removed; owning bridge documented.
- [ ] T0418 **Bound recorder finalize with a timeout + QML progress** (`VideoRecorderCore.cpp`, `RenderExecutor`, `RecordingPanel.qml`) #risk-high (after: T0156, T0157)
      `stop()` can block forever on a stuck FFmpeg flush; Finalizing has no progress surface. Verify: stop returns past a documented timeout; panel shows finalizing progress. Real encode + stop required; headless is not proof.
- [ ] T0419 **Audio settings: apply live or mark restart-required in-place** (`AudioSettings.qml`, `SettingsBridge`, `AudioEngine`) #cleanup (after: T0131)
      Device/rate/buffer only apply on restart, disclosed only in a shared notice. Verify: controls reconfigure the engine, or each carries an inline restart badge.
- [ ] T0420 **Move QML data-shaping to C++ bridges** (`AccountPage`, `ClipDetailSheet.qml`, `PresetsPanel.qml`, `RecordingPanel.qml`) #cleanup (after: T0412)
      Gate rows, detail fields, `"__favorites__"` sentinel strings in JS. Verify: typed bridge models; sentinels eliminated; QML presents only.
---

## P3 — polish and speculative

- [ ] T0360 **Reactive GUI Phase 3: audio-reactive chrome** (`src/qml_bridge/AudioBridge.*`, `src/qml/components/TransportBar.qml`, `src/qml/components/ClipCard.qml`, `src/qml/views/ListenView.qml`, `src/qml/components/VisualizerOverlay.qml`, `src/qml/components/KaraokeMaster.qml`, `src/qml/panels/LyricsPanel.qml`) #feature (after: T0359)
      Plan: [`docs/dev/REACTIVE-GUI-PLAN.md`](docs/dev/REACTIVE-GUI-PLAN.md) §5. Add throttled
      (~30 Hz), C++-smoothed `audioLevel`/`beatPulse` (+ bands if the pipeline allows) and
      `energyActive` to the audio bridge — never on the realtime callback thread — then drive
      transport glow, the playing card, the Listen hero, and overlay beat modulation from them
      through springs, never raw per-frame bindings. CI green is NOT evidence for audio: a real
      run with real audio is the verification gate.

- [ ] T0361 **Reactive GUI Phase 4: view polish, particles, hero moments** (`src/qml/views/`, `src/qml/panels/`, `src/qml/settings/`) #feature (after: T0360)
      Plan: [`docs/dev/REACTIVE-GUI-PLAN.md`](docs/dev/REACTIVE-GUI-PLAN.md) §6.5 + §4.8. Listen/
      Video/Lyrics/Presets polish, Discover tile parity with `ClipCard`, theme-change fade,
      bounded one-shot particles (one system per screen, never in a delegate, Phase 4 only),
      once-per-session hero moments. Extend `docs/dev/manual-qa.md` (MT-001) with the new motion
      checklist and run a full reduced-motion pass.

- [ ] T0345 **Record web client's redirect validator** (`OAUTH_REDIRECT_ANALYSIS.md`) [P] #cleanup
      Bundle's `isSafeRedirectUrl` accepts any `https:` URL. Our validator must be stricter — exact host/port/path.

- [ ] T0117 Localization: zero `qsTr` across 58 QML files, ~200 user-visible literals #cod-high #feature
      `qt_add_translations` + `engine.retranslate()`. Plurals: `qsTr(sourceText, disambiguation, n)` with `%n`.
      Add `TranslationFunctionMismatch=error`.

- [ ] T0118 Dark/light theme pair bound to `Application.styleHints.colorScheme` (`Theme.qml`) #feature
      `colorScheme()` on `QStyleHints` since Qt 6.8. `Qt.Unknown` must be handled. Light ramp unproven.

- [ ] T0119 Fix accessible-contrast failures for real (`Theme.qml`) #feature
      Raise `textDisabled`/`recording`/`textSecondary`/`error` to ≥4.5:1. Give text over canvas real scrim.
      Do NOT touch `textPrimaryVariant`.

- [ ] T0120 Waveform lyric-timing correction editor (`src/qml/`) #feature
      `LyricsData::words` carries per-word `startTime`/`endTime`. Write-once from capture, zero editors. Missing half of karaoke.

- [ ] T0121 Karaoke render strategies as swappable producers (`src/qml/`) #feature
      Wipe/bouncing-ball/scroll/dual-line. One function each — serves live overlay + FFmpeg burn-in.

- [ ] T0122 Render receipt shipped with job model (`RenderJob.hpp:129`) #feature
      Versioned sidecar: audio path+hash, scene list, karaoke source, encoder profile. First schema wins forever.

- [ ] T0123 Cheap proof render before committing to encode (`EncoderSettings.cpp`) #feature
      6-second, quarter-res, no-audio proof. Correct answer to "watch the render live".

- [ ] T0477 **Aspect-ratio presets (9:16/4:5/1:1) and projectM aspect correction at tall sizes** (`src/recorder/`, `src/visualizer/`, `src/qml/panels/settings/RecordingSettings.qml`) #feature
      Split out of T0124's body during its 2026-11-12 audit: the 9:16/4:5/1:1
      presets and the claim that projectM aspect correction is never exercised at
      9:16 are a distinct concern from encoder presets. Shipping a non-16:9 video
      needs (a) a product decision on which ratios ship, (b) verified
      letterbox/crop behaviour in the projectM render path at that size, and (c)
      ratio options in RecordingSettings. Needs an owner/product decision before
      any code; no speculative presets.

- [ ] T0125 Poster-frame export (`RenderTarget.cpp`, `FrameGrabber.cpp`) #feature
      `RenderTarget` reads pixels from framebuffer 0. `FrameGrabber::flipImage` is row-flip for `QImage`.

- [ ] T0126 Cut on real downbeats (`SunoEndpoints.hpp:60`) #feature #blocks-capture
      `POST /api/gen/{id}/downbeats_streaming/v2` captured, `declared-unused`. Server-computed beat source.

- [ ] T0127 Cut on real frame pacing from timestamps already in hand (`src/recorder/`) #risk-high

- [ ] T0128 Library sort, filter, multi-select, context menu (`LibraryView.qml`) #feature
      Local text search only. No sort, no multi-select, no bulk action. Remote verbs capture-gated.

- [ ] T0320 **No like/dislike anywhere, Suno surface has no UI entry point** (`LibraryView.qml`, `ListenView.qml`, `SunoLibraryMutations.*`) #feature #blocks-ui
      `is_liked` parsed/persisted/filterable, no affordance to set it. Like/unlike captured 2026-10-26.
      (a) now: thumb control bound to `is_liked`, disabled with reason while verb unavailable.
      (b) one capture: like/unlike, trash/restore, add-to-playlist, follow → flip `setEnabled` + connect signals.

- [?] T0321 **Playback controls only in Listen view — no global transport** (`TransportBar.qml`, `main.qml`, `ListenView.qml`) #feature #blocks-ui
      `TransportBar` in one place only. Written: bar docked in shell, `AudioBridge`-bound, local+remote same.
      Listen copy deleted. Still open: queue affordance, mute-specific control.

- [ ] T0129 ReplayGain presented honestly (`LoudnessAnalysis.cpp`) #feature #retention

- [ ] T0131 DI over singletons; separate audio from UI (`Config.hpp`, `AudioEngine.cpp`) #blocks-feature

- [ ] T0132 Consolidate QML bridge singletons to one namespaced backend (`src/qml_bridge/`) #cleanup

- [ ] T0133 Modernise deployment path (`Install.cmake`, `TargetSetup.cmake`) #cleanup
      `qt_finalize_executable` deprecated — use `qt_finalize_target`. Add `NSDocumentsFolderUsageDescription`.

- [ ] T0134 `macdeployqt` hard requirement of any default macOS configure (`TargetSetup.cmake:397-410`) #risk-medium

- [ ] T0135 `qt_add_qml_module` + QTP0004 + QML test harness (`tests/`) #risk-high
      `qmltestrunner` still right answer. No QML test today. Test binary must link `project_lib` AND `project_libplugin`.

- [ ] T0136 GPU CI lane or honest "no GL coverage" badge (`.github/workflows/`) #risk-high
      `integration_gl_tests`, `test_OffscreenRenderSpike` skip headless. ctest counts skip as success.

- [-] T0137 Preset categories always "Uncategorized" (`PresetScanner.cpp`) #feature
      **Stale (2026-11-07):** PresetScanner derives category from the relative subdirectory
      (`CategoryA` test passes); "Uncategorized" is correct only for presets flat in the scan root.
      **CLOSED 2026-11-08:** `PresetScanner.cpp:33-35` sets the category from the relative subdirectory; the fallback fires only for a flat root.

- [ ] T0138 Standard modern C++ where tree reaches for older idioms (`src/`) #cleanup
      `std::mdspan`, concepts, `std::array` for `CircularBuffer`, `std::variant`, `std::jthread`.

- [ ] T0139 Hook up off-hooks keys (`main.qml`) #feature #risk-high
      `main.qml:511-545` documents bindings, `:598-602` binds shortcuts. Family has no handler. Grep every key in
      `ShortcutsSettings.qml` against `main.qml`, wire or delete.

- [ ] T0188 Interaction language: hover-grow, 44×44 targets, responsive breakpoints (`AppButton.qml`) #feature
      Hover-grow half written. Tap targets 36px, not 44. No hover on AppComboBox/AppTextField/AppSwitch/AppSlider.
      No mobile breakpoint or bottom nav. Redesign, not patch.

- [ ] T0299 **Linux ships only TGZ/ZIP — no .deb/.rpm/AppImage/Flatpak** (`Install.cmake:43`) #feature

- [ ] T0300 **Nothing measures coverage** (`.github/workflows/`, `CMakeLists.txt`) #risk-medium

- [ ] T0301 **No static-analysis, SBOM, or dependency-vulnerability lane** (`.github/workflows/`) #security

- [ ] T0305 **Four overlapping C++ skills, unclear provenance** (`.opencode/skills/`) #cleanup
      `c-cpp-profi`, `modern-cpp`, `cpp-coding-standards`, `cpp-pro` all cover modern C++. Consolidate.

- [ ] T0309 **Browser-cookie import macOS-only in code, platform-blind in UI** (`BrowserCookieImport.cpp:223-260`) #risk-medium
      `deriveChromiumKey`/`decryptChromiumValue` `#ifdef Q_OS_MACOS` only. Implement DPAPI (Windows), libsecret (Linux),
      or gate affordance by platform.

- [?] T0322 **Idle preset renders but doesn't react to music** (`VisualizerRenderer.cpp:88-106`, `AudioQueue.hpp`, `VisualizerAudioTap.cpp`) #blocks-ui #risk-high
      PCM hop under suspicion. `QAudioBufferOutput` only with FFmpeg backend — macOS defaults to darwin.
      `VisualizerAudioTap` fallback: decode local file on 40ms tick, push into same `AudioQueue`. Pinned by tests.
      Still open: GL observation that canvas actually moves (MT-001-D4.4).

- [ ] T0311 **Gate produces no binary, no release — artifact only on v* tag** (`build.yml:42-46`, `release.yml:78-80`) #feature #blocks-release
      Artifact half done: `build.yml` uploads TGZ/ZIP (+`.dmg`) on every push. Publish half not wired (policy call).
      `release.yml` still publishes only on `v*`, Linux+macOS only.

- [ ] T0312 **QML JavaScript as UI logic layer** (`src/qml/js/`, `Theme.qml`, `main.qml`) #feature #cod-high
      54 QML files, zero `.js`. Shared behaviour is per-file copy. `.js` files imported as namespaces, one concern per file.
      No DOM, no `fetch`, no `require`. Network/fs/mutex stays in C++.

- [ ] T0313 **One playlist of Suno clips and local files** (`AudioEngine.cpp`, `Playlist.cpp`, `PlaylistPanel.qml`) #feature
      Entry is `remote clip | local file`. `QMediaPlayer` single playback path for both. Anchors: T0115, T0116, T0264.

- [ ] T0314 **End-user theme creation and sharing** (`AppearanceSettings.qml`, `ThemeDefinitions.qml`, `CONFIG.md`) #feature
      No per-token editor, no light theme, no export/import. File-based sharing: one JSON, no server.
      `check-theme-contrast.py` re-implements WCAG luminance — shared theme failing gated pair = refused. (after: T0193, T0241)

- [ ] T0315 **Mine local recon corpus for generation contract** (`ENDPOINT-INVENTORY.md`, `OBSERVED-LEADS.md`, `SunoEndpoints.hpp`) #feature #blocks-capture
      `POST /api/generate/v2-web/` `[T1]`-captured but `declared-unused`. Answer: which route create page calls today
      (`configs.gen-endpoint` names it — read flag), model-list source, captcha-token mint route, completion channel.
      Recon dirs on this machine. Discipline: bundle string = lead, never evidence.

- [ ] T0316 **Advanced scene designer: scripted music video stagecraft** (`RenderJob.hpp`, `OverlayPanel.qml`, `LyricsExport.cpp`, `SunoDownloader.cpp`) #feature #cod-high
      Scene today: `{presetName, durationSeconds, crossfadeSeconds}`. Extend with typed elements + time script.
      Evaluated by C++ at render time, never QML at draw time. Lyric tag filtering. Anchors: T0242, T0120, T0121, T0108.

- [ ] T0385 **Reorganize `src/` into granular self-explanatory directories** (`src/`) #cleanup
      Current top-level dirs (`core`, `suno`, `recorder`, `qml_bridge`, etc.) hide contents;
      a new reader needs to open the tree to know what lives where. Split/index by
      responsibility (AGENTS.md §4.1) so each directory and file name is self-explanatory
      at top-level recon. Directories are free; agent confusion is not an acceptable cost.
      Acceptance: directory inventory with one-line role per dir, moves preserve build
      (`./build.sh --fast --tests`) and QML/bridge wiring, docs/README index updated.

---

## Capture-gated — ship the gate, not the blocker

Engineering tasks with stated dependency. `[!]` = proceed, leave switch off.

- [ ] T0141 **Clerk route selection: `tokens` vs `touch`** (`ENDPOINT-INVENTORY.md`) #blocks-capture
      Both `[T1]`-observed. Ship `touch`-first with 401-retry fallback. Largest `[T1]`-without-code gap.

- [ ] T0142 **Error and rate-limit envelope handling** (`src/suno/`) #risk-high
      No reviewed request contains rate-limit envelope. One parser + one UI state for every route.

- [ ] T0143 **Library mutation success-response shapes** (`SunoLibraryMutations.cpp`) #blocks-capture #data-loss
      Broadly captured §5.13: reaction, remix toggles, visibility, playlist verbs. Traps: `trash` 422 names
      `spec.playlist_id`, `tracks/add` reports `{successes, failures}` under 200. Still uncaptured: `gen/trash`, image-id space.

- [ ] T0144 **Fresh notification captures** (`SunoNotificationService.cpp`) #blocks-capture

- [ ] T0145 **Loopback acceptance capture** (`OAUTH_REDIRECT_ANALYSIS.md`) #blocks-capture
      Only capture that can unblock P0-class gate. Rejection equally valuable — settles native sign-in permanently.

- [ ] T0146 **New host leads need capture before wiring** (`CapturedHosts.cpp`) #security
      `content.suno.run`, `cdn3.suno.ai`, `suno.sng.link`, CloudFront allowlist, `audiopipe-dev` staging.
      **New 2026-10-31:** `platform.suno.com` — its own auth error page ("No platform account
      found for this email") seen after sign-out. Separate host, separate account concept;
      lead only, not a `CapturedHosts` entry.
      Excluded on purpose: money-moving, consent routes, `/b-side/*` (77 staff routes incl. impersonate), contest downloads, `/labs/*`.

- [ ] T0147 **Keep excluded on purpose** (`src/suno/`) #security
      `ORCHESTRATOR_CHAT`, `ORCHESTRATOR_HISTORY`, `MODAL_BASE` + host refusal. Don't wire, don't delete without decision.

- [ ] T0148 **Capture hygiene before any capture** (`docs/suno_api/raw/README.md`) #security
      Burp/mitmproxy + export HAR. Sanitize at ingest: keep names/paths/headers, strip values/tokens/cookies/ids.

- [ ] T0174 **2026-09-24 capture corpus gone, SHA-256 manifest unverifiable** (`docs/suno_api/raw/`) #risk-high
      Don't demote any `[T1]` — records observation, not what's on disk. Don't delete manifest. Record on-disk state.

- [ ] T0175 **`[REGISTERED]` evidence grade needed, distinct from `[T1]`** (`docs/suno_api/`) #risk-medium
      ~62 endpoints proved to exist by 401, but 401 observes no body. Split existence from contract.

- [ ] T0176 **Credential material outside repo in 3+ places** (`~`) #security
      Active-investigation dir has plaintext JWT + cookies. Read it, cite route names, never copy the file.

- [ ] T0177 **Nine `[T1]` route spellings drifted, should re-probe** (`ENDPOINT-INVENTORY.md`) #risk-medium
      Opposite of T0069. Re-probe before demoting — static negative is weak evidence.

---

## Human decisions — resolved 2026-10-31

Owner answered every fork. Recorded as decisions, not options; a later change is
a new decision, not a re-read of these.

- **Generation / Turnstile → hand off to the browser, import the result.** Never solve
  the challenge in-process. CreateView keeps telling the user to finish at suno.com/create.
- **Third-party posture → unofficial and unaffiliated.** No audio redistribution, no
  money-moving routes, no legal/consent writes. This is the boilerplate the README and
  release notes may state as settled.
- **Auth capture → one scoped HAR session.** Sign out, sign in, then browse with devtools
  recording (see the gitignored route checklist at the repo root). The owner does this;
  the agent sanitises and wires. Manual paste stays as the fallback, not the plan.
- **Scope → Suno client first, renderer second.** projectM music-video work gets spare
  time. The renderer's independence (T0115) stays
  valuable because it is the half that survives upstream.
- **projectM pin → unreleased master.** Pinned to `349b7cc` (4.2.0-dev) 2026-10-31 for
  `projectm_set_frame_time()` (offline render) and current fixes; upgradable only by a
  deliberate re-pin. Owner reports mild lag and suspects hidden rendering — the render
  timer already stops when the window is not exposed, so the remaining lag is per-frame
  cost, not a hidden loop.
- **Burn-in deps → behind a CMake option.** "No post pass" means: without `libavfilter`
  the app still launches and records, and only the burn-in pass is unavailable. That is
  the option chosen; a hard dependency is rejected.
- **Windows in CI** — unchanged policy: `continue-on-error` signal only.

---

## Verification bar

1. `./build.sh --fast --tests` builds test targets. App usually unnecessary.
2. `ctest --test-dir build-fast/tests --output-on-failure -j"$(sysctl -n hw.ncpu)"`.
   NOT `--test-dir build` — no `CTestTestfile.cmake`, zero tests, exits 0.
3. Record proof as `VERIFY` line in `STATUS/<id>.log` (exact command+result), or `CHANGE` line when change is its own proof. Then flip `[?]` → `[x]`. `task.sh audit` fails if `[x]` has neither.
4. Sanitizers before merge for recorder/session work: `./build.sh --tsan --tests && ./build.sh --tsan --safe`, and `--asan` equivalents.
5. **Green run ≠ evidence for GL, burn-in, or audio.** Those skip headless. Needs real runtime observation or human on screen.
6. Record user-visible/behavioural outcomes in [`CHANGELOG.md`](CHANGELOG.md).

---

## Settled facts that shape tasks

Bases: `https://suno.com/a/api` is the browser's current base; the old
`studio-api-prod.suno.com/api` still answers as a live alias. Session: `__session`
expires in ~46 min, `__client` refresh JWT lasts ~1 year; account is `pro` and
generation is Turnstile-gated (`captcha_version: 2`). Generation flags:
`aug_creativity` (0–4, whole), `mumble-mode`, `max-mode`.
Route-by-route truth lives in [`docs/suno_api/ENDPOINT-INVENTORY.md`](docs/suno_api/ENDPOINT-INVENTORY.md)
and [`docs/suno_api/OBSERVED-LEADS.md`](docs/suno_api/OBSERVED-LEADS.md) — this file
does not repeat them.

## Lineage session — 2026-11-24

Shipped this session (see `CHANGELOG.md` `[Unreleased]` and
[`docs/integration/LINEAGE.md`](docs/integration/LINEAGE.md)): the inference engine, the graph,
the edge store, the bridge singleton and the `Lineage` view. **Unverified on desktop**: no
compiler was reachable, so `./build.sh --fast --tests` plus `test_Lineage` are the gate. The
items below are what that first build will make obvious, plus the follow-ups the design deferred.

- [ ] T0466 **Lineage weights belong in `config.toml`, not only in the cache** (`src/core/ConfigData.hpp`, `ConfigParsers.*`, `ConfigLoader`, `src/qml_bridge/SettingsBridge*`, `config/default.toml`, `docs/user/CONFIG.md`) #feature #cod-medium
      Today the six weights, `threshold`, both gates and the graph depths persist in
      `lineage_meta` inside the library cache, which is a cache: deleting it loses the user's
      tuning. Add a `[lineage]` section with snake_case keys, parse through
      `lineage::fromVariantMap` so there is ONE validator, seed the store from config on first
      run, and add a Settings page (the panel in `LineageView` stays as the live dial). Verify:
      `test_ConfigLoader` cases for present/absent/invalid, and a round-trip written by the
      Settings page.

- [ ] T0467 **Rebuild blocks the GUI thread** (`src/qml_bridge/SunoLineageBridge.cpp`, `src/suno/lineage/LineageInference.*`) #perf #risk-medium
      `rebuild()` fingerprints the whole cache and scores up to 250 000 pairs synchronously. It is
      bounded, but a 6752-clip library is the case the ceiling exists for. Move the pass to a
      worker (or chunk it across timer slices with progress), carry `InferenceStats` into the
      progress signal, and keep the store write on the GUI thread after the read completes.
      Verify: wall-clock on a real 2 k and 6 k library, plus a UI-responsiveness check.

- [ ] T0468 **Remote ancestry is per-focus and manual** (`SunoLineageBridge.cpp`, `SunoClipDetailService.*`) #feature
      `fetchRemoteAncestry()` reads one clip on demand. The tree would be truer if every clip
      without a remote edge were read once, slowly, through the existing rate-limited client —
      and if the attribution a `ClipDetailSheet` already fetches were recorded instead of being
      displayed and thrown away. Do the second one first: one shared recorder, no new requests.
      Then a bounded background sweep (respect `Retry-After`, stop on 401) behind the `Lineage`
      gate. Verify: a fixture test that a sheet's attribution produces a stored remote edge.

- [ ] T0469 **`SunoBridge` still owns too much** (`src/qml_bridge/SunoBridge.*`, `src/qml/components/ClipMutationsSection.qml`, `src/qml/views/*`) #cod-high
      ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~ 1886 + 539 lines, and this session added a sibling
      singleton rather than another section into it. Audit real QML callers per property/verb,
      then extract library paging and the detail sheet's view-model the way
      `SunoMutationsSection`/`SunoDownloadSection` were extracted — preserving the QML API in
      every staged step. Supersedes T0391's remaining batches if they conflict.

- [ ] T0470 **Two readers of the same attribution envelope** (`src/suno/SunoClipDetailService.cpp`, `src/qml_bridge/SunoLineageBridge.cpp`) #cod-medium #risk-medium
      `source_clips[]` is parsed twice: `SunoClipDetailService::parseAttribution` (with
      `unwrapClip`'s four envelope shapes) and the lineage bridge's own pass. One owner — a
      `ClipAttributionParser` in `src/suno/` returning `{peerId, relationship, clip}` — and both
      callers use it. Any divergence today silently produces a graph edge the sheet does not show,
      or the reverse.

- [ ] T0471 **`LineageView` has no automated load test** (`tests/unit/qml_bridge/`, `tests/unit/CMakeLists.txt`) #test #blocks-ui
      `Id`s, imports and singleton bindings in a 530-line QML view cannot be caught by clang.
      The LibraryView regression (`ClipMutationsSection` without `QtQuick.Controls` made the whole
      chain unavailable) is the precedent. Add a `QQmlComponent`-loads-successfully case for
      `LineageView.qml` + `LineageNode.qml` under `QT_QPA_PLATFORM=offscreen`, with a stub
      `SunoLineageBridge`, and run it in `unit_tests`.

- [ ] T0472 **Lineage edge timestamps are written but never read** (`src/suno/lineage/SunoLineageStore.*`) #cleanup
      `updated_at` exists so a future "this link changed since you last looked" surface has a
      basis. Either give it a reader (staleness marker in the graph) or drop the column. Leaving a
      write-only field is the shape of debt this board exists to catch.

- [?] T0473 **Record the 2026-11-26 app-shaped capture; wire `clips/clip_roots`** (`src/suno/SunoEndpoints.hpp`, `src/suno/SunoClipDetailService.*`, `src/qml_bridge/SunoBridge.cpp`, `tests/unit/suno/test_SunoClipDetailService.cpp`, `docs/suno_api/ENDPOINT-INVENTORY.md`, `AGENTS.md`, `.github/workflows/guards.yml`) #feature #risk-medium
      The iOS app's signed-in HAR is a **variant** corpus, not a correction: same `/api`
      prefix on the alias, trailing slashes missing, and generation gated on Apple App
      Attest. Recorded in ENDPOINT-INVENTORY §4.13/§5.16 with 15 new constants, and one
      wired: `SunoClipDetailService` now issues a fifth song-page read and keeps
      `clip_attribution_type` "original" + empty `clips[]` distinct from silence.
      `check-endpoints.py` baseline re-pinned **97 → 111** deliberately (184 constants,
      73 referenced, 111 dead) and the reason is in `guards.yml`.
      **Not verified**: no build ran here. First gate: `./build.sh --fast --tests` plus
      `test_SunoClipDetailService` (two new cases), then `./scripts/check-endpoints.py
      --baseline 111`. The App Attest gate is recorded as unpassable and must stay
      unwired — do not add `Suno-AppAttest-*` headers anywhere.

- [ ] T0474 **Four captured app families have a route and no consumer** (`src/suno/`, `src/qml_bridge/`, `src/qml/views/`) #feature
      `queue/start` (autoplay seed: client-minted `queue_id`/`version_id`,
      `context_id:"my_songs"`, `seed_item`; **no captured read** to list what it chose),
      `generate/lyrics` + its poll (terminal status and poll interval **not** captured),
      `playlist/sync/v2` (an opaque per-playlist token whose purpose is **not** captured),
      and the `visual/*` generation family (`visual/models` answered 200 with the matrix;
      one submit = two takes and one reserved credit; **no completed generation** was
      reached, so no image URL, edit, or video body). Each needs one more capture before
      a client, and none may be inferred from the field names. The two trivia reads that
      need nothing (`cms/create/info-chip`, `visual/presets`) are deliberately consumed
      by nothing — `visual/presets` is Suno's own visualizer, not a projectM pack.

- [?] T0475 **App capture, field pass: two silent type mismatches and the download meter** (`src/suno/ClipParser.cpp`, `src/suno/SunoModels.hpp`, `src/suno/SunoAccountManager.cpp`, `src/qml_bridge/SunoBridge.*`, `tests/unit/suno/test_ClipParser.cpp`, `docs/suno_api/APP-HAR-2026-11-26-SCHEMA-DELTAS.md`) #risk-medium #data-loss
      T0473 took the routes; this takes the fields. `metadata.duration` is a JSON NUMBER on
      the wire and was read through the string-only accessor, so it was **"" for every real
      clip** — cards rendered `0:00` and `lineage::parseDurationSeconds` returned 0, which
      made the duration signal in the lineage scorer inert library-wide. Same fix for
      `bpm`/`key`/`model_id`. Sliders are **nested** under `metadata.control_sliders`
      (`weirdness_constraint` spelling); only the flat spelling was read, so a v6 clip
      arrived with `style_weight`/`weirdness` at 0 — nested-first with flat fallback.
      `/billing/info` gained `is_past_due` (exposed as `SunoBridge.billingPastDue`; a
      past-due account still answers `is_active`), `subscription_platform`,
      `subscription_anchor`, and `download_credit_packs` / `visual_credit_packs`.
      **`download_credit_packs` proves the download product is metered** — 1/3/5/10
      downloads at 2.99/8.95/14.95/29.90 USD — so the `[LEAD]` hedge in `SunoBillingInfo`
      is now `[T1]`. Nothing consumes the packs; the streaming path never spends one.
      **Not verified**: no build ran. First gate `./build.sh --fast --tests`, then
      `test_ClipParser::appCaptureMetadataReadsNumbersAndNestedSliders`.

- [?] T0476 **Local transcription: whisper.cpp as a subprocess; the PCH and unity knobs BUILD-SPEED measured** (`src/lyrics/WhisperTranscriber.*`, `cmake/Sources.cmake`, `cmake/Compiler.cmake`, `src/pch.hpp`, `tests/unit/lyrics/test_WhisperTranscriber.cpp`, `tests/unit/{CMakeLists.txt,test_main.cpp}`) #feature #perf
      `LyricTiming.hpp` names the wall: assigning onsets to words needs an acoustic model, and
      refuses to fake it. This is that model, reached as a **child process** (`whisper-cli -oj
      -ml 1`) rather than a linked library — no 1.5 GB model in-tree, no second build system,
      and the feature is absent rather than broken where the binary is missing.
      `parseWhisperJson` / `toLyricsData` are split from the driver because they are the only
      parts with a contract, so the suite needs no binary and no model. Interpolation is
      labelled (`WhisperWord::interpolated`, `confidence 0.5`), never presented as measured
      onset. **Not claimed**: aligning whisper's text to Suno's lyrics is forced alignment.
      Wired to QML rather than left as dead code: `LyricsBridge.transcribeFile(audio, model,
      language)` runs it and hands the result to `LyricsSync::loadLyrics`, with
      `transcriptionAvailable` / `transcribing` / `transcriptionProgress` and a failure signal.
      Required parameters are per-call ON PURPOSE: there is no model picker in the UI, and a
      `[lyrics] whisper_model` config key with nothing on the other end would be the same debt.
      Remaining: a Settings surface to choose the model file, and a per-clip entry point so a
      library row can trigger it instead of a hand-typed path.
      Build side (doc, not measured): `CHADVIS_UNITY_BUILD` opt-in with batch 8, and
      `<variant>`/`<source_location>` added to `src/pch.hpp`.
      **Not verified**: no build ran. Gate: `./build.sh --fast --tests`, then
      `TestWhisperTranscriber`, then `./build.sh --fast -DCHADVIS_UNITY_BUILD=ON` once.

