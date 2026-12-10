# Reactive GUI plan for ChadVis — buttons that move, sliders that glow, a UI that answers back

> **Status:** implementation-ready design. Not code. Live work plan since 2026-11-01
> (owner authorised implementation; `TODO.md` T0358–T0361 tracks it).
> **Baseline:** `origin/main` at `9831417` (2026-10-31), Qt **6.8 floor**
> (`cmake/Dependencies.cmake` rejects 6.7), C++23, `version.txt` `1.2.0`. Every path,
> property, endpoint and hash in §1–§2 was read from that tree; anything else is
> `[UNVERIFIED]` or `[LEAD]` and is not a contract.
> **Audience:** an LLM agent or human with no ChadVis context. Read §0 first, never skip
> §10.
> **How to use it:** work in phase order (§7). Each phase ends with acceptance criteria
> and a verification command. No Phase 3 before Phase 0–1 land, and no Suno route wired
> to QML unless §1 marks it `[T1]`-captured *and* wired in C++ — or the phase says to add
> the one missing service method.
> **Not in scope:** the Suno API posture, the theme engine's two-base-colour model, and
> projectM itself. The visualizer stays in projectM; this plan makes the *chrome around
> it* react to the user, to playback and to Suno state.

## 0. Agent rules for this repo (read before touching code)

Repo-specific; violating one is how past work here broke (examples inline).

1. **Register every new QML file.** QML lives in `cmake/Sources.cmake` (`QML_SOURCES`,
   ~222–269) and is compiled by `qt_add_qml_module(project_lib URI ChadVis …)` in
   `cmake/TargetSetup.cmake`. An unregistered file fails at window load with
   "`X is not a type`" — what `50ee0c6` fixed for `PlaylistStrip.qml`. Grep
   `Sources.cmake` after adding any file.
2. **Imports are unversioned.** Always `import QtQuick`, never `import QtQuick 6.x`.
   That is why 6.8+ types (`QtQuick.Effects.MultiEffect`, `SpringAnimation`,
   `SmoothedAnimation`) need no import change — and why **no 6.9/6.10/6.11/6.12-only API
   may be used** (§9.3).
3. **`Theme` is a singleton with exactly two mutable bases.** `styles/Theme.qml`
   (`pragma Singleton`) derives everything from `accent` + `background` via `themed()` /
   `ramp()` / `lighten()` / `darken()` / `withAlpha()`. `overrides` is replaced wholesale,
   never mutated. One entry point, `applyThemeById()`; the picker uses `applyAccent()` /
   `applyBackground()`. Never add a second apply path, never hardcode the shipped cyan
   `#00bcd4` (T0185). `ThemeDefinitions.qml` carries colours only, no motion tokens.
4. **Seeding order matters.** `Theme` is lazily instantiated; startup seeding happens in
   `main.qml`'s `Component.onCompleted`, not the singleton's own completion (T0047 comment
   in `Theme.qml`). Any new motion preference is seeded the same way, from `main.qml`,
   after `SettingsBridge` is constructed.
5. **Suno evidence grades are law.** `docs/suno_api/ENDPOINT-INVENTORY.md` grades every
   route `[T1]` (captured) or `[LEAD]` (bundle string, web page, replay click — never
   evidence). Before wiring a route read `.opencode/skills/suno-capture-client/SKILL.md`
   and inventory §1.3: *wired* ≠ *reachable* ≠ *captured*. The 11 mutations in §1.3 are
   the exception: wired *and* captured, zero QML callers.
6. **Verify before claiming done.** `.opencode/skills/chadvis-verify/` is the gate:
   `./build.sh --fast --tests`, `./scripts/lint-qml.sh` (wraps the build's
   `project_lib_qmllint`; never call `qmllint` by hand — it cannot resolve this tree's
   mixed imports), plus Qt Quick Tests for touched components. Read a file back after
   writing it: the GitHub write path here has hung client-side after the commit landed.
7. **No GitHub write without fresh approval.** Writing this file locally is the
   deliverable; pushing, opening a PR or touching `.github/workflows/*` needs explicit
   approval at the time, and the GitHub App some agents use cannot touch workflows (403)
   or push tags.
8. **Accessibility is not optional.** Every animated control keeps its `Accessible.role`
   / `Accessible.name`, keyboard path (Return/Space), focus ring, and a non-motion state
   signal (colour + icon + text, never motion alone). §8.

### 0.1 Verification commands (repo root)

```bash
./build.sh --fast --tests          # configure + build + unit tests
./scripts/lint-qml.sh              # filtered qmllint via the build target
./scripts/lint-qml.sh --strict     # everything, as a gate
./scripts/lint-qml.sh --list       # raw counts only
# QML Profiler (§9.1) on every animated screen before claiming a phase complete;
# a dropped-frame animation is a defect.
```

### 0.2 Vocabulary

- **Micro-motion:** 50–300 ms feedback on one control (press, hover, toggle).
- **Wiggle / shake / jiggle:** short decaying oscillation on `rotation`/`x`, *only* for
  refusal, error or "look here". Qt Quick has no `Wiggle` type; it is always composed
  (§4.3).
- **Glow:** a soft halo — today a bordered ring or a `MultiEffect` shadow/blur, never the
  Qt 5 Graphical Effects `Glow` (§9.2).
- **Reactive:** a property that changes because a bridge signal changed, not because the
  user clicked. Audio-reactive is a subset (§5).
- **MUST / SHOULD / MUST NOT:** RFC-style. A MUST NOT in §10 blocks a phase.

## 1. What changed: the Suno endpoint expansion (2026-10-26 → 2026-10-31)

All commits are ancestors of `9831417`. Studio base URL is `https://suno.com/a/api`
(`src/suno/SunoEndpoints.hpp:48`, moved by `661d19a`).

### 1.1 Commit map — what landed, what it touches in QML, what is still headless

| Commit | Change | QML consumer today | Still missing in QML |
|---|---|---|---|
| `7483bd0` (2026-10-26) | Docs: the 11 mutation routes were already sent by `SunoLibraryMutations.cpp` but mislabelled "not-in-code". Adds the third axis: *wired but unreachable until a UI path invokes them*. | None (docs) | The UI path |
| `dc8acc6` (2026-10-26) | `SunoBridge` split into `SunoMutationsSection` (11 verbs + clip/playlist routing) and `SunoDownloadSection`; 15 zero-reader QML items deleted. 1645 → 1328 lines. Singleton names/args unchanged. | None new | — (refactor) |
| `661d19a` (2026-10-27) | Notifications list to `GET /notification/v3?include_hooks=true` (caption = concatenated `text[].text`, v2 fallback). Badge count and read/clear stay v2 — no v3 badge route. | `views/NotificationsView.qml` (pre-existing) | Per-notification mark-read; notification → clip navigation (no bridge method) |
| `bef6305` (2026-10-27) | New `SunoPlaylistService`: `GET /playlist/me`, `GET /playlist/{id}/?page=N` (1-based; end = empty page or `clips.size() >= num_total_results`; body = playlist object + `playlist_clips[] = {clip, relative_index, created_at}`). Bridge: `playlists`, `playlistClips`, `openPlaylistId/Name`, `playlistHasMore`, `refreshPlaylists()` / `openPlaylist()` / `requestNextPlaylistPage()` / `closePlaylist()`. Pages upsert into the DB. | `components/PlaylistStrip.qml` (new chip row) + `LibraryView.qml` (grid model swaps to the open playlist — "a playlist is a lens, not a second page") | Playlist create / trash / recover / delete (§1.4) |
| `50ee0c6` (2026-10-30) | Register `PlaylistStrip` in `cmake/Sources.cmake` (window failed to load); `LibraryView` fill/paging returns early while a playlist is the grid model; gate regrouping (visibility + two remix toggles are `Library`, not `Sharing`). | `PlaylistStrip` / `LibraryView` (fix) | — |
| `a5d2ae8` (2026-10-30) | T0352: gate loop calls `attemptEnable()` on `gatesChanged` and at service (re)creation — fixes cold-start `LocallyDisabled` and post-sign-out re-creation. | None directly; enables the mutation surface | The mutation QML |
| `96fdaab` (2026-10-30) | **Enables the library mutation surface** at the single construction site (T0011 held it at `enabled_{false}`; §5.13 captured 7 responses 2026-10-26, owner live-work grant 2026-10-30). Gate refusal logs its reason; `mutationsAvailable` answers from the real predicate. Commit message: *"Still a UI gap, not a gate: no QML connects the four result signals yet."* | **None** | **All 11 invokables + result signals (§1.3)** |
| `4203403` (2026-10-30) | New `SunoGenerationService` replacing the refusal in `SunoWorkspace::startGeneration` / `SunoBridge::generate()`. Measured 2026-10-30: `POST /c/check {"ctype":"generation"}` → 200 `{required:true, captcha_version:2}`; submit body is FLAT (`{params:{...}}` = 422 trap); `task` is a closed enum, ordinary generation = `"generate"`; without a token submit = 422 `token_validation_failed` (refused, no retry, no credit). Flow: preflight → `POST /generate/v2-web/` → bounded poll 4 s × 90 on `GET /clips/get_songs_by_ids?ids=…`; token attached only when a challenge was solved. | `views/CreateView.qml` (form restored; captcha notice says the token must come from a generation started at suno.com/create) | **In-app Turnstile token input does not exist and must not be faked.** Token acquisition is browser-only. |
| `c4257e4` (2026-10-30) | New `SunoClipDetailService`: 4 GETs settling independently; a failed section renders nothing. Bridge: `clipDetail` + `loadClipDetail(clipId)`; `load("")` on close drops detail so a late reply cannot attach the previous clip's ancestry. Attribution labels pass through unmapped (`COV` → "Cover of", `EX` → "Extended from"). Parser keys are catalogue-grade, not captured: a renamed key renders nothing instead of guessing. | `components/ClipDetailSheet.qml` (~299–378): "Based on" ancestry, remix-count line (only if > 0), comments, similar | Remix *list* and parent chain (constants exist, service does not call them, §1.4); similar-item click navigation unverified |
| `1c1ecf8` (2026-10-30) | New `SunoOAuthLoopback` (T0356a): dynamic client registration, `127.0.0.1` redirect, PKCE S256, system browser, one-shot listener, token exchange. Token set stored under `'suno/mcp'`, deliberately not `'suno/default'`, because the MCP bearer session is still T0356(b). | `settings/AccountPage.qml` + `AccountSessionCard.qml`: third sign-in path "Sign in with Suno (official OAuth)" via `beginSunoMcpSignIn()` (historical name; it is the loopback, not MCP chat) | MCP bearer session (T0356b, §9.4) |
| `fc4d2f4` (2026-10-30) | Docs only: `docs/suno_api/MCP.md` (Suno MCP Beta). | None | Whole MCP client (T0357, §9.4) |
| `f99710f` (2026-10-30) | Docs only: `OBSERVED-LEADS.md` §Web route manifest (~155 page routes from a `_sentryRouteManifest` paste; 4 `/oauth-redirect*` landings + `/sso-callback`; stem-separation / remix / hooks / spark / credits / collab / labs as capture leads; ~90 `/b-side/*` staff paths excluded, T0146). **Page routes — zero request data.** | None | Everything listed |
| `0871981` (2026-10-30, upd. 2026-10-31) | Docs only: `docs/suno_api/UI-SURFACE-INVENTORY.md` (87 lines) from a 732-step Puppeteer replay (2026-10-30). Grade: **UI evidence only — [LEAD]; `api/` appears 0 times.** New host lead `platform.suno.com` (separate platform account — do NOT wire, not a `CapturedHosts` entry). | None | All surfaces in §1.5 |

Two adjacent non-Suno commits matter:

- `fe46e75` (2026-10-26) "real animations, and no more `@undefined`" —
  `KaraokeMaster.qml`, `VisualizerOverlay.qml`, `NotificationsView.qml`. It proved the
  current animation patterns work; §2 inventories what it left behind.
- `607781f` (2026-10-26) "lift ChadVis Dark off pure black and widen its surface ramp" —
  `ThemeDefinitions.qml`. New glow/shadow tokens must derive from the ramp (§3), or they
  reintroduce the pure-black / hardcoded-cyan failure on light or custom backgrounds.

### 1.2 Bridge API the GUI already has (reuse, do not reinvent)

Full reference: Appendix A. What drives reactive UI today:

- **SunoBridge:** `loading`, `clips`, `hasMorePages`, `currentPage`, `filterText` (RW),
  `isAuthenticated`, `models`, `credits`, `planName`, `userName`, `generationAvailable`,
  `clipDetail`, `generationState`, `generationError`, `generationCaptchaRequired`,
  `generationUnavailableReason`, `gateStatuses`, `generationStatus`, `audioUpload*`,
  `statusMessage`, `errorMessage`, `downloadStatus`, `discover*`, `notifications`,
  `unreadCount`, `notificationsLoading`, `notificationsError`, `playlists`,
  `playlistsLoading`, `playlistsError`, `playlistClips`, `openPlaylistId`,
  `openPlaylistName`, `playlistHasMore`, `mutationsAvailable`,
  `mutationsUnavailableReason`, `mutationsBusy`. Invokables: `submitGeneration`,
  `refreshPlaylists`, `openPlaylist`, `closePlaylist`, `loadClipDetail`,
  `markAllNotificationsRead`, `playClip`, `downloadClip`, plus the 11 in §1.3. Signals:
  `clipSaved`, `clipSaveRefused`, `clipDownloadSettled`, `clipMutationSettled`,
  `playlistMutationSettled`.
- **AudioBridge:** `position` (ms), `duration`, `volume` (RW), `isPlaying`,
  `currentTrack` (`title`/`artist`). Invokables `play`, `pause`, `stop`,
  `togglePlayPause`, `seek`, `next`, `previous`, `setVolume`, `loadFile`. *Today they
  drive only a static seek slider and time labels.*
- **LyricsBridge:** `lineProgress` (0–1), `wordProgress`, `currentLineIndex`,
  `currentWordIndex`, `lines`. *The only per-position QML signals in the app.*
- **VisualizerBridge:** `visualizerWindow` (QWindow*, embedded via `WindowContainer` in
  `VideoView.qml`), `active`, `currentPreset` (note: `PresetBridge.currentPreset` is a
  different, QVariantMap property). Invokables `nextPreset`, `previousPreset`. **No beat,
  level or energy property** — nothing in QML can react to the music except `isPlaying`.
  §5 closes that in C++.
- **RecordingBridge:** `isRecording`, `recordingTime`, `framesWritten`, `fileSize`,
  `encodeFps`, `bufferHealth`, `videoCodec` (RW), burn-in state.
- **PresetBridge / PlaylistBridge / OverlayBridge / SettingsBridge:** Appendix A. **No
  motion preference exists** in `SettingsBridge`; Phase 0 adds one (§3.3).

### 1.3 The ready-made opportunity: 11 mutations with zero QML callers

Grep over `src/qml/` for every invokable, `clipMutationSettled`,
`playlistMutationSettled`, `mutationsAvailable`, `mutationsBusy`: **zero hits**. Backend,
gates, busy state and per-verb settled signals all exist; only buttons, menus and toasts
are missing. Phase 2, **zero new C++** (except the one-method additions in §1.4).

Service `src/suno/SunoLibraryMutations.cpp` (`SunoLibraryMutations.hpp` enum); bridge
`src/qml_bridge/SunoMutationsSection.{cpp,hpp}` + `SunoBridge.hpp` invokables (~259–287),
result signals (~372–393), status properties (~133–138). Paths relative to
`https://suno.com/a/api`. Bodies quoted from `ENDPOINT-INVENTORY.md` §5.9; §5.13
(2026-10-26) pins several success shapes — elsewhere a 2xx means "accepted, shape
unverified".

| # | Verb | Invokable (unused today) | Endpoint | Body / success notes |
|---|---|---|---|---|
| 1 | SetVisibility | `setClipVisibility(clipId, isPublic)` | `/gen/{}/set_visibility/` | `{is_public: bool}`. Server rule: "Cannot make trashed clips public." Success returns the whole updated clip incl. new key `pending_publish`. |
| 2 | ToggleRemixPermission | `setClipRemixPermission(clipId, canRemix)` | `/clips/{}/toggle_remixes/` | `{can_remix: bool}`; success `{clip_id, can_remix}` (71 bytes). |
| 3 | ToggleShowRemixes | `setClipShowRemixes(clipId, showRemix)` | `/clips/{}/toggle_show_remixes` (no trailing slash — reproduced exactly; a trailing slash is a different path) | `{show_remix: bool}`; success `{clip_id, show_remix}`. |
| 4 | UpdateFeedbackState | `setClipFeedback(clipId, reason)` | `/gen/{}/update_feedback_state/` | `{feedback_reason: string}`. |
| 5 | ShareLink | `shareClip(clipId, contentType)` | `/share/link` | `{content_id: string, content_type: string}`. |
| 6 | PlaylistSetMetadata | `setPlaylistMetadata(playlistId, name, …)` | `/playlist/set_metadata` | `{name, description, playlist_id}`; success = the playlist object again (456 bytes, without `image_url`/user fields). |
| 7 | PlaylistUpdateClips | `updatePlaylistClips(playlistId, updateType, …)` | `/playlist/update_clips/` | `{playlist_id, metadata, update_type: ENUM add, remove, remove_by_id, reorder}` — an unrecognised string is refused locally before sending. |
| 8 | PlaylistTracksAdd | `addClipsToPlaylist(playlistId, clipIds)` | `/playlist/v2/{}/tracks/add` | `{clip_ids: array}` — **1–100 items**; success `{successes, failures}` per clip. A 200 with every id in `failures` is a failure. |
| 9 | PlaylistTracksRemove | `removeClipsFromPlaylist(playlistId, clipIds)` | `/playlist/v2/{}/tracks/remove` | `{clip_ids: array}` — 1–100 items; `{successes, failures}`. |
| 10 | PlaylistTracksReorder | `reorderPlaylistTracks(playlistId, …)` | `/playlist/v2/{}/tracks/reorder-by-index` | `{positions: [{clip_id, index}]}`; success `{success, updated_fields, errors}`. |
| 11 | PlaylistCoverImage | `setPlaylistCoverImage(playlistId, imageId)` | `/playlist/v2/{}/cover-image` | `{id, type: ENUM generated}` per §5.9; §5.13 adds `type ∈ {"generated","visual"}` with `cover_source:{id, type}` and warns: **a cover image is an image id, not a clip id** (clip id → 404 `cover_source_not_found`, `retryable:false`). |

Result channel built but unconsumed: `clipMutationSettled(clipId, verb, outcome, …)`,
`playlistMutationSettled(playlistId, verb, …)`, `mutationsAvailable` /
`mutationsUnavailableReason`, `mutationsBusy`. Phase 2 rules (§6.2): disable controls
while `mutationsBusy`, show `mutationsUnavailableReason` verbatim (never invent one), toast
on settled, **wiggle the invoking control on failure** (§4.3) — never a silent no-op,
never a success toast on a partial split (report "3 added, 1 failed").

### 1.4 One-method-away surfaces (captured, no service/QML yet)

Next slice after §1.3: each is one service method + one invokable + one button, each with
a stale-doc trap to fix in the same change (T0348 owns the inventory corrections).

1. **Like / Unlike — CAPTURED, no constant, no service, no QML.**
   `POST /gen/{id}/update_reaction_type/` with
   `{"reaction":"LIKE","recommendation_metadata":{}}`; unlike = `{"reaction":null,…}`
   (inventory §4.5, 2026-10-26 signed-in capture, 200). Response (159 bytes):
   `{play_count, skip_count, flagged, reaction_type:"L", clip:<id string>, updated_at}`;
   the unlike response **omits** `reaction_type` (never `""`) and `clip` is an id string,
   so a parser requiring either breaks. **Trap:** `SunoEndpoints.hpp` still says this
   route was "never probed" and its "deliberately ABSENT" block is stale. §5.13's table
   lists Dislike → `"D"`, but §4.5 says Dislike is **not captured** ("presumably
   `"DISLIKE"`… a guess"): ship Like/Unlike only, gate Dislike behind a capture.
2. **Playlist create — response CAPTURED, no constant/service/QML.**
   `POST /playlist/create/` `{name, description}` → full 25-key playlist object (§5.13).
   Rename/description/cover already have wired verbs (#6, #11), so a "New playlist"
   button completes playlist CRUD except trash/recover. `SunoEndpoints.hpp` still calls it
   bundle-only `[LEAD]` — stale per §5.13.
3. **Playlist trash — CAPTURED, no constant/service/QML.** `POST /playlist/trash/` flat
   `{"playlist_id":"<id>"}` → **204 No Content, empty body** (§5.13). The nested
   `{"spec":{"playlist_id":…}}` shape 422s with a misleading `loc` path; success parses no
   body. Web UI also shows **Recover playlist / Delete playlist** — `[LEAD]` only.

### 1.5 Capture-gated surfaces (design may start; wiring MUST NOT)

Proven to exist on suno.com by the UI inventory, with **zero request data**. Designing
QML (layout, motion, empty states) is fine; guessing a path, verb or body is forbidden —
exactly how the stale "deliberately ABSENT" block and the like/unlike confusion happened.
Each needs one HAR export (DevTools → Network → Export HAR with content) repeating the
surface, filed under `docs/suno_api/` and promoted to `[T1]` first.

- Clip trash / restore / permanent delete (`POST /gen/trash` never captured;
  `POST /clips/delete/` answered 404; no DELETE verb probed). Web UI: Trash with
  Restore-to-Library + Delete-Permanently (T0267).
- Comment writes (reads are wired via `GEN_COMMENTS` into `ClipDetailSheet`; writes are
  leads: block/unblock, reaction, replies, report — `OBSERVED-LEADS.md` §4.8).
- Remix lists beyond the count (`CLIP_REMIXES` `/clips/remixes` and `CLIP_PARENT`
  `/clips/parent` exist as constants, never called; leads include
  `displayable_remixes`, `displayable_remixes_by_user`, `set_remix_type`).
- Queue management (web playbar has Queue, Add-to-Queue, Like/Dislike, Copy Link; no
  ChadVis counterpart — T0321's open half).
- Library filters/sort/views (Liked, Disliked, Public, Private, Uploads, Full song, Cover,
  Voices-only, downloaded-only, Hide Disliked/Stems; Oldest/Newest/Most/Least liked;
  grid/list; sidebar Albums, Workspaces, Studio Projects, Cover Art, Hooks, Liked Hooks,
  History, Trash, Playlists).
- Playlist "More options" (Reuse Prompt, Mashup, remove-clip, Cover, trim handles),
  Explore multi-modal picker (Speech script+tone, Sounds description+BPM/key/mode, Record
  → "Name this Voice", cover-art prompt), and the web-route-manifest leads
  (stem-separation, remaster, hooks, spark, collab, `/labs/*`: canvas / turntable /
  verse / vocal-isolator / pedalboard / drum-like).
- **Deliberately excluded, do not surface:** billing mutations / checkout / portal /
  payment methods (inventory §5.10); B-Side/Orpheus (`/v1/orchestrator/chat`,
  `/v1/orchestrator/history` — `[LEAD]` constants only); WAV conversion
  (`/gen/{}/convert_wav/`, `/gen/{}/wav_file/` — `[LEAD]` only); ~90 `/b-side/*` staff
  paths (T0146); `platform.suno.com` (no account for this user; not a host row).

**Stale-doc warnings:** `ENDPOINT-INVENTORY.md` §1.4 "generation submission remains
intentionally disabled" is stale after `4203403`; §1.3's "12 referenced constants" audit
(2026-09-26) is stale after playlists/generation/clip-detail/notifications were wired; the
like/unlike ABSENT block is stale per §1.4. Correct the inventory in the commit that wires
the route — never leave a second stale claim.

## 2. GUI baseline — what is reactive, what is not

Counts on baseline: **55 app QML files** under `src/qml/` (vendor QML under
`.opencode/skills/` excluded), **10,953 lines**. Registration:
`qt_add_qml_module(project_lib URI ChadVis … NO_PLUGIN)` in `cmake/TargetSetup.cmake`,
`Theme.qml` + `ThemeDefinitions.qml` marked `QT_QML_SINGLETON_TYPE TRUE`; bridges also
registered in `src/qml_bridge/BridgeRegistration.cpp`
(`qmlRegisterSingletonType<…>("ChadVis", 1, 0, …)`) with `QML_ELEMENT` + `QML_SINGLETON`
in each header. `Application.cpp` loads `qrc:/qt/qml/ChadVis/src/qml/main.qml`. No
`src/*.qrc` for QML.

Imports (unversioned everywhere): `QtQuick` 55, `ChadVis` 54, `QtQuick.Layouts` 46,
`QtQuick.Controls` 38, `QtQuick.Dialogs` 5, `QtQuick.Window` 2, `Qt.labs.platform` 1.
`QtQuick.Effects` in **6 files**: `AppButton`, `NavRail`, `VisualizerOverlay`,
`KaraokeMaster`, `PresetsPanel`, `PlaylistPanel`.

### 2.1 Theme tokens today (`src/qml/styles/Theme.qml`, 641 lines)

- Durations: `durationInstant` 50, `durationFast` 150, `durationNormal` 250,
  `durationSlow` 400, `durationVerySlow` 600. **Only Instant/Fast/Normal are used; Slow
  and VerySlow are defined and unused** — Phase 0 gives them jobs (sheet/panel motion)
  instead of inventing numbers.
- Radii 4/8/12/16/999; glass `glassBackground` (surface @ 0.85), `glassBorder` (accent @
  0.30), `glassHighlight` (accent @ 0.10).
- Shadow dicts `shadowSmall/Medium/Large` and `glowAccent` (accent @ 0.5, radius 12) are
  plain `var` objects with **zero consumers in `src/qml/`** (grep-verified). Real shadows
  come from inline `MultiEffect` blocks; Phase 1 wires the tokens instead of adding a
  second shadow system.
- Fonts: `fontFamily "Helvetica Neue"` + fallbacks; sizes 10–32. No animation code in
  `Theme.qml`; it only supplies durations.
- `ThemeDefinitions.qml` (176 lines): `defaultId "material"`, `fallbackId
  "chadvis-dark"`, 4 builtins (`material` purple `#BB86FCFF`, `chadvis-dark` green
  `#00FF88FF`, `gruvbox`, `nord`), each `#RRGGBBAA` parsed through `Theme.parseRgbaHex`
  (Qt reads 8-digit hex as `#AARRGGBB` — never bypass the parser). Colours only, no motion
  tokens. A move to JSON in `resources/themes/` via a not-yet-existing C++ `ThemeCatalog`
  is noted in a comment — do not build motion tokens on that; put them in `Theme.qml`
  (§3).

### 2.2 Per-component motion inventory (verified)

| Component | Motion today | Gap this plan fills |
|---|---|---|
| `components/AppButton.qml` (167) — richest primitive; props `text`, `icon`, `highlighted`, `flat`, `buttonRadius`; signals `clicked`, `pressAndHold`, `released`; Return/Space; `Accessible.Button`. | Hover 1.02 / press 0.96 (`Behavior`, `durationFast`, `InCubic` press / `OutCubic` release). Looping highlight ring (opacity 0.3↔0.6, 1500 ms `InOutSine`, only when `highlighted && !flat`). Static focus border. Icon tint + glass layer via `MultiEffect`. | No spring, ripple, wiggle or loading state; glow is a ring, not a halo; focus ring static. §4.1 extends it — **public API unchanged** (`text`/`icon`/`highlighted`/`flat`/`clicked`). |
| `components/AppSlider.qml` (152) — custom, not stock (`from`/`to`/`value`/`stepSize`, `moved(real)`, hand-rolled drag with step rounding). | Handle 1.05 hover / 1.1 press at `durationInstant` (50 ms, fastest in the app); "glow" is a static bordered rect; handle border 1→2 instant. | No track glow, release spring, value bubble or tick feedback; filled-track width jumps. §4.2. |
| `components/AppSwitch.qml` (31) — stock `Switch`, custom indicator. | Thumb slide only (`Behavior on x`, `durationFast`); track colour instant. | No hover/press handling (`hoverEnabled` count 0), scale or glow. §4.6. |
| `components/AppComboBox.qml` (39) / `AppTextField.qml` (24) — stock, chrome only. | **Zero animation**; popup uses stock animation; focus border is an instant binding. | §4.6 focus/hover parity with `AppButton`, no popup restyle. |
| `components/AppColorPicker.qml` (392) — HSV + alpha modal on `Overlay.overlay`; continuous `picked(color)`. | Swatch fade + hover ring (`durationFast`); popup opacity transitions; SV/hue/alpha gradients over a `Repeater` checkerboard (no `Canvas`, by design). | No scale/spring entrance, no tick on drag. Phase 4, low priority. |
| `components/ClipCard.qml` (385) — library tile (`clipData`, `saveState`, `selectionMode`, `isReady`/`canPlay`/`canSave`). | Hover lift 1.02 (`OutCubic`) + border-width `Behavior`; cover fade; play overlay opacity + scale 0.7→1.0 `OutBack` (**only overshoot easing**); scrim gradient. Decision (~line 357): the save button avoids `highlighted` because a batch save could light a dozen cards — **preserve it**, use a one-shot pulse (§6.1). | No playing-state glow, save shimmer, selection wiggle or drag-reorder motion (§6.2). |
| `components/ClipDetailSheet.qml` (510) — modal `Popup`, state only via `loadClipDetail(id)` / `loadClipDetail("")` on close. | **Zero own animation** — stock `Popup`, plus child `AppButton` glow on refusal. | Sheet entrance/exit, section stagger, mutation controls (§6.2), similar-item navigation. |
| `components/PlaylistStrip.qml` (145) — chip row over `SunoBridge.playlists`. | Refresh spinner only (`rotation: playlistsLoading ? 360 : 0`, 900 ms `InOutCubic`) — **copy-pasted in 4 places**; chip hover instant. | One `RefreshSpinner` (§4.7); chip press scale, lens transition, drag affordance (§6.2). |
| `components/TransportBar.qml` (275) — floating glass transport (T0321): prev/play/stop/next, seek + volume `AppSlider`s, record, `FileDialog`. | **Zero own animation**; seek/volume move only because bindings change; bar border switches instantly to `Theme.recording`. | Beat/level glow (§5), a real recording pulse, seek-thumb glow while dragging, play/pause icon morph. |
| `components/NavRail.qml` (271) — collapsible rail, 7 entries. | Rail width (224 ↔ 64, `InOutCubic`), label fades, entry `ColorAnimation`, active-bar height (`OutCubic`), icon tint, chevron 180°. | No entry press scale, unread-badge pulse (§6.4) or hover glow. |
| `components/PulseIndicator.qml` (44) — status dot (`active`, `baseColor`, `size` 8, `dimOpacity` 0.3, `periodMs` 500). | Only `SequentialAnimation on opacity` (infinite). **No scale, no halo.** Used by the header, `VideoView` REC badge, `RecordingPanel`. | Optional scale + halo variant for hero states (§4.4); default dot unchanged. |
| `components/VisualizerOverlay.qml` (120) — densest in scope; `Repeater` over `OverlayBridge.overlays` with `undefined` guards (`x ?? 0.5`, `glow === true`, `animation ?? 0`). | Glow backdrop (opacity 0.15) breathing scale 1.0↔1.05, 500 ms `InOutSine`, infinite, **gated on `isPlaying`** — clock-driven, not beat-driven. Text shadow `MultiEffect` + `Text.Outline`. Indices: 0 static, 1 fade pulse (1000 ms `InOutQuad`), 2/3 scroll (5000 ms), 4 bounce (y ±5%, 500 ms). | Beat-aware breathing (§5); new variants as new indices (never renumber 0–4). |
| `components/SectionHeader.qml` (19) / `AccountChip.qml` (103). | SectionHeader: nothing. AccountChip: press-only 0.97 (`durationInstant`), no hover scale, 400 ms `ToolTip`; name, plan badge, `credits + " cr"`, else "Suno · sign in via Settings". | AccountChip hover parity (§4.6); SectionHeader stays static by design. |
| `views/LibraryView.qml` (644) — main grid (`columns = max(2, floor(width/cardTileMinimum))`, static `Translate` centring). | Refresh spinner; grid `add:` transition (opacity 0→1 + scale 0.92→1.0, `OutCubic`) — **the only `add` transition**; `BusyIndicator`; search clear instant; selection bar `visible ? 44 : 0`. | `remove`/`move`/`displaced`, staggered entry, selection-bar slide, lens transition (§6.1). |
| `views/CreateView.qml` (230) — generation + upload; model default `"chirp-v3-5"`; `FileDialog` M4A-only; instant upload bar; embeds `SunoPanel`. | **Zero own animation**. | Generation state visuals (§6.3) — the highest-value reactive surface after mutations. |
| `views/DiscoverView.qml` (307) / `NotificationsView.qml` (249). | Refresh spinner; `BusyIndicator`; Discover uses bespoke `Rectangle` tiles, so it lacks even the card hover lift. | List transitions, tile hover parity (reuse or extract `ClipCard`'s hover), unread pulse (§6.4). |
| `views/ListenView.qml` (145) — Now Playing + Queue + Lyrics, `compact: width < 760`. | **Zero animation of any kind**; only its `PulseIndicator` moves. | Most static view; natural home for audio-reactive chrome (§5, §6.5). |
| `views/VideoView.qml` (222) — projectM surface + dock (`WindowContainer`, `VisualizerOverlay`, `KaraokeMaster`, REC badge). | Drawer handle opacity + rotation; dock slide on `x` (`durationNormal`). | Preset-change flash/crossfade (§6.5); dock parity. |
| `main.qml` (695) — shell 1400×900 (min 800×600), 6 views, `SettingsWindow`, global `TransportBar`, shortcuts. | **One pattern: view cross-fades** (`opacity: visible ? 1 : 0` + `Behavior`, `OutCubic`). Chrome, rail, transport animate nothing. | Slide + fade transitions (§4.5); keep `VideoView` persistent (never unload — it owns the native projectM `QWindow`). |
| `panels/SunoPanel.qml` (205) — legacy "Create Magic" + library list, also embedded in `CreateView`. | **Zero own motion**; child buttons + stock `BusyIndicator`; paging on `onAtYEndChanged`. | Deprecate *or* share the state visuals (§6.3). Two divergent generation UIs are forbidden — record the decision in `TODO.md` in the same commit. |
| `panels/PresetsPanel.qml` (116) / `LyricsPanel.qml` (215) / `RecordingPanel.qml` (373). | Presets: `highlightMoveDuration: 150`, icon/star tint, row hover instant. Lyrics: `highlightMoveDuration: 200`, `highlightResizeDuration: 0`, `positionViewAtIndex(…, Center)`, karaoke fill `width: lineProgress * parent.width` (instant — the current line jumps). Recording: inherited motion; stats bound to `RecordingBridge`. | Lyrics: spring the highlight, ease the fill (§6.5); Presets: press scale + star pop; Recording: buffer-health pulse only when unhealthy. |

### 2.3 Global absences (grep over all of `src/qml/`)

- **No `SpringAnimation`, `ParticleSystem`/`Particle`, `ShaderEffect`, `DropShadow`, no
  Qt5Compat `Glow`.** The only "glows" are a bordered ring (`AppButton`), a static bordered
  rect (`AppSlider`), an opacity-0.15 backdrop (`VisualizerOverlay`) and `MultiEffect`
  shadow/colorization blocks.
- **No `State`/`states`/`Transition` machines and no `Timer`-driven UI animation** in the
  requested files (only `AppColorPicker` popup enter/exit, `LibraryView` grid `add`, and
  list `highlight` moves).
- **No rotation/scale wiggle on any control** except `ClipCard` play-button `OutBack`
  (hover), `VisualizerOverlay` index-4 bounce (text overlays) and the 900 ms spinners.
- **Narrow easing set:** `OutCubic` (cards, rail bar, view fades), `InOutCubic` (rail
  width, dock, chevrons, spinners), `InCubic`/`OutCubic` asymmetric press, `InOutSine`
  (button glow, overlay pulse), `InOutQuad`/`OutQuad`/`InQuad` (overlay), `OutBack` (card
  play button). **No `OutElastic`, `OutBounce`, `InOutBack`, no spring physics.**
- **Motion is concentrated in 5 files:** `AppButton`, `ClipCard`, `NavRail`,
  `PulseIndicator`, `VisualizerOverlay` (+ `VideoView` dock, `main.qml` fades,
  `AppSlider`/`AppSwitch` micro-interactions). Everything else inherits.
- **Proven pattern for real glow:** `components/KaraokeMaster.qml` (~117–125, 139–142) is
  the only place `MultiEffect` does glow/blur/brightness/masking (`shadowBlur 0.8`,
  driven by `LyricsBridge.lineProgress`); §5 generalises it.
  `panels/PlaylistPanel.qml` (~251–255) uses a `MultiEffect` accent shadow.
  `src/qml/shaders/shadow.frag` exists with **no QML reference** — wire it in Phase 1
  with a measured reason, or delete it; do not leave a third orphaned glow path.
- **No audio-energy signal, no motion preference, no per-theme motion.** Phase 0 (§3) and
  Phase 3 (§5).

## 3. Phase 0 — Motion system: one set of tokens, one kill-switch, no new singleton

**Goal:** every later phase reads durations, easings and the motion preference from one
place, so "make it snappier" is a one-line change and "turn motion off" turns *all* motion
off.

### 3.1 Motion tokens in `Theme.qml` (do NOT create a new singleton)

A `Motion.qml` singleton would need a `QT_QML_SINGLETON_TYPE` registration in
`cmake/TargetSetup.cmake` and a seeding-order analysis (§0 rule 4) for no Phase 0 benefit:
`Theme` is already imported everywhere. Add next to the existing durations:

```qml
// Motion — the whole app reads these; never hardcode a duration/easing
// in a component when a token exists. durationSlow/VerySlow were
// previously defined-but-unused; they now own sheet/panel motion.
readonly property int durationMicro: 80     // NEW: icon snaps, ticks
readonly property int durationPop: 200      // NEW: spring-backed pops (OutBack, §4)
readonly property real motionScale: reducedMotion ? 0 : 1
// Easings are documented per motion class below and used verbatim.
// Do NOT invent a per-component easing without adding it here first.
```

Canonical mapping (MUST — a reviewer can grep a deviation and ask why):

| Motion class | Duration | Easing / animation | Used for |
|---|---|---|---|
| Hover / focus fade | `durationFast` (150) | `NumberAnimation`, `OutCubic` | Button hover scale, card lift, rail label fade, chip hover |
| Press / release | `durationFast` (150) | Asymmetric: `InCubic` press, `OutCubic` release (existing `AppButton` pattern — keep) | All pressable controls |
| Pop / appear | `durationPop` (200) | `OutBack` (existing `ClipCard` play-button pattern) or spring (§3.2) | Favourite star, play overlay, toast entry, grid add |
| View / panel transition | `durationNormal` (250) | `OutCubic` (existing `main.qml` pattern) + slide (§4.5) | View cross-fade+slide, dock, rail |
| Sheet / modal | `durationSlow` (400) | `OutCubic` enter, `InCubic` exit + scale 0.96→1.0 | `ClipDetailSheet`, colour picker popup (upgrade from opacity-only) |
| Ambient / breathing | 1000–1500 | `InOutSine` / `InOutQuad` | Highlight glow ring, overlay breathing, recording pulse |
| Loading spin | 900 | `InOutCubic`, rotation 0→360 (existing pattern — consolidate, §4.7) | Refresh spinners |
| Spring settle | — (physics) | `SpringAnimation { spring: 3; damping: 0.35; mass: 1; epsilon: 0.005 }` for scale; `spring: 2; damping: 0.5` for position | Release overshoot, sheet settle, card return (§3.2) |

**Rules:**

- Animate `transform` (`scale`, `rotation`, `x`, `y`) and `opacity` only. Animating
  `width`/`height`/anchors forces layout and jank. The existing `NavRail` width and
  `VideoView` dock `x` `Behavior`s are grandfathered (chrome, not list content) — no new
  width/height animations inside delegates or lists.
- Micro-interactions 100–300 ms. Anything longer is a panel/view transition or an ambient
  loop, and ambient loops are limited to a few hero elements (§8 budgets).
- Never animate a property also bound to a fast-changing bridge value without an
  interruptible `Behavior`: springs and `SmoothedAnimation` retarget mid-flight, a
  restarted fixed-duration `NumberAnimation` does not (§5.2).

### 3.2 Springs: the one new primitive, fixed tunings

Qt Quick has no `Wiggle` type but has `SpringAnimation` (`spring` 0–5, `damping` 0–1,
`mass`, `epsilon` — `0.005` for scale, `0.25` for pixels). Use exactly these:

```qml
// Canonical springs (durations do not apply — physics decides when they settle).
//   Gentle (cards, chips, sheet settle):  spring 2.0, damping 0.55, mass 1.0
//   Playful (pops, favourite star):      spring 3.0, damping 0.35, mass 1.0
//   Tight (handle return, toggle):       spring 3.0, damping 0.65, mass 1.0
//   NEVER damping 0 (oscillates forever) and never damping < 0.2 on a
//   repeatedly-triggerable control — a bouncy spring there reads as broken.
Behavior on scale {
    SpringAnimation { spring: 3.0; damping: 0.35; mass: 1.0; epsilon: 0.005 }
}
```

`SmoothedAnimation` is the companion for *tracking* targets (slider handle following a
drag, progress bar following `audioUploadProgress`, lyrics highlight following
`currentLineIndex`): it splices cleanly when the target moves mid-flight. Use
`SmoothedAnimation` to track, `SpringAnimation` to settle/overshoot, `NumberAnimation`
otherwise — never all three on one property.

### 3.3 Reduced motion + intensity (the kill-switch)

Qt 6.8 has **no equivalent of CSS `prefers-reduced-motion`** (Qt 6.12 adds
`QAccessibilityHints.motionPreference`, unusable on this 6.8 floor — §9.3). Therefore:

1. **C++ (one property, Phase 0):** `SettingsBridge.reduceMotion` (`bool`, persisted like
   `accentColor`, default `false`) following the `SettingsBridgeSettings.inc` macro pattern
   (read that file first — signatures are macro-generated and moc has edge cases). Add a
   toggle in `SettingsWindow` → Appearance, next to the theme selector, seeded from
   `main.qml`'s `Component.onCompleted` (§0 rule 4).
2. **QML:** `Theme.motionScale` is `0` when `reduceMotion`, else `1`. Every `Behavior`,
   spring, particle burst and ambient loop in §4–§6 MUST consult it. Reduced motion means an
   **instant transition to the final state, not a slower animation**: scale and opacity
   jump, glow appears at full strength or not at all, particles do not emit, wiggle does not
   run (the error still shows — colour + icon + text, §8).
3. **Pattern** (use verbatim):

```qml
// Reduced-motion gate: when Theme.motionScale is 0, Behaviors must
// be disabled, not slowed.
Behavior on scale {
    enabled: Theme.motionScale > 0
    NumberAnimation { duration: Theme.durationFast; easing.type: Easing.OutCubic }
}
scale: Theme.motionScale > 0 ? (pressed ? 0.96 : hovered ? 1.02 : 1.0)
       : 1.0   // reduced motion: no scale change at all
```

A component that animates without consulting `motionScale` fails review. Test by toggling
reduced motion, then exercising every screen in §7: nothing moves, and view cross-fades
collapse to instant.

### 3.4 Phase 0 acceptance criteria

- [ ] `Theme.qml` gains `durationMicro`, `durationPop`, `motionScale` and the
  canonical-mapping comment; no component hardcodes a duration a token covers (grep
  `duration: 1[0-9][0-9]` outside `Theme.qml` returns only justified, commented exceptions).
- [ ] `SettingsBridge.reduceMotion` persists across restart and immediately gates all
  existing animations (`AppButton` scale/glow, card lift, rail, spinners) — verified by
  running the app, not by reading code.
- [ ] `./scripts/lint-qml.sh` clean; `./build.sh --fast --tests` green; no new QML file
  unregistered in `cmake/Sources.cmake`.
- [ ] `durationSlow`/`durationVerySlow` are used (sheet/panel motion, §4.5) or documented
  as reserved — no longer defined-but-unused.

## 4. Phase 1 — Primitives: juicy buttons, glowing sliders, wiggle, glow, transforms

**Rule for the phase: extend, do not replace.** `AppButton`, `AppSlider`, `AppSwitch`,
`AppComboBox`, `AppTextField` are imported by every view; their public API (property names,
signal names, argument types) MUST stay backward-compatible. New behaviour is opt-in via
new properties with safe defaults.

### 4.1 JuicyButton — extend `AppButton.qml`

Keep: root `Rectangle`, `text`/`icon`/`highlighted`/`flat`/`buttonRadius`,
`pressed`/`hovered` aliases, `clicked`/`pressAndHold`/`released`, keyboard,
`Accessible.Button`, glass layer, focus ring.

| New property | Type / default | Behaviour |
|---|---|---|
| `springRelease` | `bool`, `true` | Release uses the playful spring (§3.2) instead of `OutCubic`. Press stays `InCubic`: a decision feels instant, a release may overshoot. |
| `ripple` | `bool`, `false` | Press halo expanding from the press point, fading over `durationNormal`. Opt-in — a ripple on every transport button is noise; hero buttons (Generate, Record, Save) first. A `Rectangle` with `radius: width/2`, scale 0.2→1.4, opacity 1→0, clipped by `clip: true` on root. Root does not clip today, and clipping changes glow-ring overflow — test the ring after enabling. |
| `loading` | `bool`, `false` | Replaces content with a spinner (reuse `RefreshSpinner`, §4.7) and disables clicks. MUST be driven by a bridge busy flag (`SunoBridge` loading/`mutationsBusy`, `RecordingBridge` burn-in), never a local timer. On clear, the button pops (pop rule above). |
| `successFlash` / `errorFlash` | `bool`, write-once triggers (set true; component resets to false) | Success = accent glow pulse + scale pop 1.0→1.06→1.0 (spring). Error = shake (§4.3) + error-colour ring for 600 ms. *Triggers*, not states: a caller sets them from a settled signal (§6.2). |
| `glowStrength` | `real`, `1.0` (0 = no glow) | Scales the highlight ring opacity and, when `glowBlur` is true, a `MultiEffect` halo (§4.4). Lets `ClipCard` keep its "no looping glow on batch saves" decision (§2.2) while allowing a one-shot pulse. |

**Press/hover/focus contract (assertable in a test):**

```
enabled=false  → scale 1.0, cursor Forbidden, no hover/press reaction.
                 Root.enabled gating MUST be preserved — the MouseArea stays
                 enabled so its cursor can still say "not now"; gate both
                 pressed and containsMouse on root.enabled.
hovered        → scale 1.02, border → Theme.accent, glow ring opacity 0.3
pressed        → scale 0.96 (InCubic, durationFast)
released       → spring to 1.0 (playful) or 1.02 if still hovered
highlighted    → looping glow ring 0.3↔0.6, 1500 ms, InOutSine (existing)
focus          → focus ring visible; Return/Space gets the same press scale
                 + spring release as a mouse click (keyboard has no press
                 visual today — fix it)
reduced motion → all scales 1.0, ring static at hover opacity, ripple off,
                 success = colour only, error = colour + text only (no shake)
```

**Do NOT:** add a second `MouseArea` (one exists; stacking breaks `pressAndHold`); change
`implicitWidth`/`implicitHeight` maths (rows depend on it); restyle `flat` buttons as
raised (`flat` is icon-only toolbar — scale only, no ring, as today).

**Qt Quick Tests** (`qt-qml-test` skill): hover scale 1.02; press 0.96; disabled never
scales; `loading=true` suppresses `clicked`; `errorFlash` fires exactly one shake and
resets; reduced motion produces no scale change.

### 4.2 ReactiveSlider — extend `AppSlider.qml`

Keep: `from`/`to`/`value`/`stepSize`, `pressed`/`hovered`, `moved(real)`, hand-rolled drag
with step rounding, `normalizedValue`, `handleWidth` 16, `trackHeight` 6.

1. **Animated fill + handle glow.** The filled track gets a real glow: a `MultiEffect`
   shadow/blur halo in `Theme.accent`, opacity following `hovered || pressed` (0 → 0.6,
   `durationFast`), pulsing subtly with the handle while dragging. The handle gets an accent
   shadow on hover/press only — a permanent halo on every Settings slider is noise. Replace
   the static bordered "glow" rect with this and delete the old rect in the same commit (one
   glow system per component).
2. **Spring release.** Handle scale: pressed 1.15 (up from 1.1 — barely visible at 16 px),
   hover 1.08, rest 1.0. Press uses `durationFast`, release the tight spring (§3.2). The
   50 ms `durationInstant` snap stays for the press direction only: at 50 ms a grow reads as
   flicker on release.
3. **Value bubble (opt-in, `showValueBubble: false`).** While dragging only, a pill above the
   handle shows the formatted value, scaling in with `OutBack` and fading on release.
   Formatting is a caller property: `valueText: function(v) { return v }`;
   `TransportBar` passes `Theme.formatTime`, volume passes `v + "%"`. Never show it on a
   slider nobody is touching.
4. **Tick feedback (opt-in, `ticks: []`).** Non-empty `ticks` draws marks and snaps the
   handle with a small scale pop when crossing one. Use for volume detents and recorder CRF
   steps; never invent ticks for continuous sliders (seek, karaoke position).
5. **Tracking animation.** When `value` changes from a bridge (seek position, upload
   progress), the handle and fill track smoothly: `Behavior on value { enabled: !pressed;
   SmoothedAnimation { … } }` (or `SmoothedAnimation` on handle `x`). A `Behavior` fighting
   the user's drag is the classic slider bug; the drag path writes `value` directly and is
   never smoothed.
6. **Keyboard parity.** The slider is mouse-only today (no Keys handler). Add Left/Right
   (Shift for ×10) stepping by `stepSize` with the drag-tick pop. The `TransportBar` seek
   slider benefits first; test it keyboard-only.

**Callers to update in the same phase (not later):** `TransportBar` seek + volume (glow and
bubble with `formatTime` / `%`), `RecordingPanel`, and every `AppSlider` user in
`VisualizerSettings` / `AudioSettings` (grep for `AppSlider` — do not assume the list).
Rarely-dragged Settings sliders (mesh resolution) keep `showValueBubble: false`.

### 4.3 Wiggle / shake / jiggle — one component, strict usage rules

**New file** `src/qml/components/Wiggle.qml` (register it — §0 rule 1). It is not a visual
item but an animation controller on a target, built from `SequentialAnimation` on
`rotation` and `x`; the Qt "Wiggly Text" example is the reference for the spring variant.

```qml
// Wiggle.qml — attach to any Item; call shake() / nudge().
// Rotation wiggle (error/refusal): 0 → -3° → 3° → -2° → 0, 350 ms total.
//   Each step: NumberAnimation { duration: 70; easing.type: Easing.InOutQuad }
//   (5 × 70 ms; the decaying amplitude is what reads as a shake, not a vibration.)
// Nudge (attention, "look here"): x 0 → 4 → 0, once, 180 ms, OutCubic —
//   "new notification" / "generation finished, come look".
// Jiggle (playful, opt-in only): continuous ±1.5° rotation, 1200 ms loop,
//   InOutSine — ONLY for hero/celebratory moments, and it stops on hover/press
//   (a moving target is hostile UX).
// Reduced motion: shake()/nudge() do nothing visible (caller still shows
//   colour + text, §8); jiggle never runs.
// Guard: a running shake swallows a second trigger — error spam coalesces into
//   one shake + one message, never a queue of shakes.
pragma ComponentBehavior: Bound
import QtQuick
import ChadVis
QtObject {
    id: root
    required property Item target
    property bool enabled: Theme.motionScale > 0
    function shake() { /* rotation SequentialAnimation on target */ }
    function nudge() { /* x SequentialAnimation on target */ }
    function jiggleStart() { /* looping rotation animation */ }
    function jiggleStop() { /* stop + reset rotation to 0 */ }
}
```

**When to wiggle (exhaustive — nothing else wiggles):**

| Trigger | Animation | Example |
|---|---|---|
| Mutation / save / generation refused or failed | Shake + error ring 600 ms | `ClipDetailSheet` save refused; `CreateView` submit 422; playlist add with all ids in `failures` |
| Invalid input submitted | Shake on the offending field/button | Empty create prompt; "New playlist" with an empty name |
| New item needs attention (not an error) | Nudge once | Notification badge when `unreadCount` rises; "generation finished" toast |
| Celebratory milestone | Jiggle once, then stop | Hero Generate button after the first `generationClipsReady` — once per session |
| Anything else | **Nothing.** No wiggle on hover, on every click or on load — a UI that wiggles constantly teaches the user to ignore it, and then the error wiggle is invisible. | |

**Transform note:** wiggle animates `rotation` (and `x` for nudge) on the target.
`transformOrigin` MUST stay `Item.Center` unless the design wants a hinge (a bell swinging
from its top: `transformOrigin: Item.Top`, documented). Never wiggle `scale` and `rotation`
together — the combination reads as a glitch.

### 4.4 Glow system — bordered rings to real halos, with a budget

Today's glow is three hacks (bordered ring, static bordered rect, opacity-0.15 backdrop).
Phase 1 unifies them into two primitives on `QtQuick.Effects.MultiEffect` (Qt 6.5+, one
pass for blur + shadow + colorize; do not introduce `Qt5Compat.GraphicalEffects`):

1. **`GlowFrame` (new, `src/qml/components/GlowFrame.qml`).** A `Rectangle` wrapper
   applying a `MultiEffect` halo in `Theme.accent` (or a caller colour) with `glowColor`
   (default `Theme.accent`), `glowRadius` (default `Theme.glowAccent.radius` = 12 — finally
   consuming that token), `glowOpacity` (0–1, animated) and `glowEnabled` (the layer is
   *transient*). Wrap a button/card/handle that needs a halo; never every delegate.
2. **Activate the dormant tokens.** `Theme.glowAccent` and `shadowSmall/Medium/Large`
   become the defaults for `GlowFrame` and card shadows; hardcoding a shadow colour or
   radius fails review — except `Theme.recording` for REC states, which is semantic.

**Glow budget (MUST — profiled, not guessed):**

- At most **one live-blur halo per screen at rest** (playing card, recording button *or*
  generating button — never all three on one screen).
- **Transient layers:** `layer.enabled` renders to an offscreen texture; enable just before
  a glow/transform animation and disable when it ends; set `layer.samples` (4/8) +
  `smooth: true` if layered scale looks jagged; a zero-size item with a layer renders
  nothing (debug that first when a glow disappears).
- **Never** a live blur/shader on every delegate. Pre-render static glows or use a cheap
  bordered ring for delegates and reserve `MultiEffect` for the selected/playing/hero item.
- Cap blur radius (≤ 16 for chrome; KaraokeMaster's `shadowBlur 0.8` uses a different unit —
  read that file before copying numbers), cap particle counts (§4.8), and keep infinite glow
  loops to hero elements.
- **Static alternative:** prefer a bordered ring + `border.color: Theme.accent` on
  hover/playing for grid cards and reserve the blur halo for the *one* playing card, so
  "this is playing" is legible without the whole grid glowing.

**`KaraokeMaster` is the reference** for glow driven by a bridge value (`lineProgress` →
shadow opacity/blur/brightness). Read it before writing `GlowFrame`'s animated properties;
`GlowFrame` generalises it to any 0–1 value.

### 4.5 Transforms & transitions — views, lists, sheets

**View transitions (`main.qml`).** Today: opacity-only cross-fade (`durationNormal`,
`OutCubic`). Add one slide beside the existing opacity `Behavior`, without fighting the
`VideoView` persistence rule:

```
Outgoing view: opacity 1→0, x 0→-24 (OutCubic, durationNormal)
Incoming view: opacity 0→1, x 24→0 (OutCubic, durationNormal)
Direction: forward navigation (rail top→bottom order) slides left, backward
  slides right. The rail order is the source of truth — never derive direction
  from view names ad hoc.
VideoView: opacity only, NO slide (its WindowContainer owns a native QWindow;
  sliding it is pointless and risky). Comment this exception in main.qml.
Reduced motion: opacity jumps instantly, x stays 0.
```

Do NOT unload views to animate them: all 6 are persistent on purpose (`VideoView` must
never be unloaded; the others keep bridge state). A `StackView` rewrite is out of scope for
Phase 1; fade+slide on the existing persistent views is the deliverable.

**List transitions.** Add, in priority order:

1. `LibraryView` grid: the missing `remove`, `move` and `displaced` transitions to match
   the existing `add` (opacity + scale 0.92→1.0). `displaced` MUST be
   `NumberAnimation { properties: "x,y"; duration: durationNormal }` — without it items
   teleport when the grid reflows. Test by deleting a clip and by switching the playlist lens
   (§6.1).
2. `PlaylistStrip` chips: `add`/`remove` scale+fade (same tokens).
3. `NotificationsView` / `DiscoverView`: `add` fade+slide from below (y +12→0) for newly
   arrived items only — a full-list stagger on every refresh is nausea, not polish.
4. `LyricsPanel` / `PresetsPanel` highlight moves already exist (150/200 ms); spring the
   lyrics highlight (§6.5) instead of rewriting the mechanism.

**Stagger rule:** staggered grid entry (`index * 15 ms`, capped at 150 ms) is allowed **only
on first load of a view**, never on refresh, filter or pagination. A refresh that
re-staggers 100 cards is the most common "juicy UI" mistake ahead of this codebase — forbid
it in review.

**Sheet / popup transitions.** `ClipDetailSheet`: enter = opacity 0→1 + scale 0.96→1.0
(`durationSlow`, `OutCubic`); exit = opacity 1→0 + scale 1.0→0.98 (`durationFast`,
`InCubic`). Same for the colour-picker popup (upgrade from opacity-only): `AppColorPicker`
already defines enter/exit `Transition`s — extend them, do not add a second mechanism.

**Transforms catalogue:**

| Transform | When | How |
|---|---|---|
| `scale` | Hover 1.02, press 0.96, pop 1.06 spring, card lift | `Behavior` / spring, `transformOrigin: Center` |
| `rotation` | Spinners 0→360, chevrons 0/180, wiggle ±3°, bell swing (hinge) | `Behavior` / `SequentialAnimation`, explicit `transformOrigin` |
| `x` / `y` (Translate, or direct on chrome) | Dock slide, view slide, nudge, lyrics scroll | `Behavior`; transient motion via `transform`, never inside a delegate's layout or anchors |
| `transform: [Rotation, Scale, Translate]` | Combined tilt on hero cards (optional, Phase 4) | Explicit list, documented `transformOrigin`; test on HiDPI (layered textures blur if sizes are not DPR-aware) |

**Never animate:** `width`/`height` inside delegates, `anchors`, `Layout` preferred sizes, or
`font.pixelSize` (text reflow during animation is jank plus an accessibility break).

### 4.6 Parity pass — Switch, ComboBox, TextField, AccountChip

- **AppSwitch:** hover scale on the thumb (1.1) + track `ColorAnimation` (`durationFast`)
  instead of an instant switch; keep the thumb `x` `Behavior`. No glow — a glowing switch in
  every Settings row is noise.
- **AppComboBox:** focus/hover border `ColorAnimation` (`durationFast`, `Theme.accent` on
  focus) matching `AppTextField`, plus chevron rotation 0→180 on popup open. Do NOT
  custom-animate the popup in Phase 1 — stock animation is correct; custom popup motion is a
  Phase 4 nicety.
- **AppTextField:** `Behavior on border.color` so focus does not snap, plus error shake via
  `Wiggle` when a caller sets a new `error` property (default `""`; non-empty = error ring +
  one shake on change, not per keystroke).
- **AccountChip:** hover scale 1.02 to match `AppButton` (today press-only 0.97). Keep the
  400 ms `ToolTip` and the `credits + " cr"` / plan badge content.

### 4.7 Loading states — one spinner, one progress rule

**New file** `src/qml/components/RefreshSpinner.qml`: the 900 ms rotation spinner currently
copy-pasted at `PlaylistStrip.qml:77`, `LibraryView.qml:234`, `DiscoverView.qml:58`,
`NotificationsView.qml:64`. Replace all four call sites in the same commit (a fifth copy is
a review failure). Props: `running`, `size` (40, matching the current icon-button size),
`icon` (the existing expand.svg — do not change the icon in the consolidation commit).

**Progress rule:** any bar driven by a bridge progress value (`audioUploadProgress`,
generation poll, download) MUST ease via `SmoothedAnimation` (§3.2) or a `Behavior` on the
normalised value — never a raw binding that jumps. `CreateView`'s upload bar is the first
fix (§6.3); audit every `width: … * progress / 100` binding in the same phase.

### 4.8 Particles & celebration (small, bounded, opt-in)

Qt Quick Particles (`ParticleSystem`, `Emitter`, `ImageParticle`, `Wander`, `Turbulence`,
`Gravity`) exist on the 6.8 floor and belong to *one-shot* celebration only — a burst on a
track change is wrong, but a small burst on "first generation complete" or "playlist created"
is memorable. Rules:

- **One `ParticleSystem` per screen, max**, bounded (`maxAmount`, capped `emitRate`, burst
  not continuous).
- **Never in a delegate.** Particles live on the view, triggered by a bridge signal
  (`generationClipsReady`, playlist-created settled).
- **Reduced motion: no emission at all** (toast + colour carry the message).
- **Phase 4 only.** They are the easiest motion to overdo and the hardest to profile; when
  Phase 4 arrives, profile with `qmlprofiler` (qt-qml-profiler skill) and delete the system
  if it drops frames on the target hardware.

### 4.9 Phase 1 acceptance criteria

- [ ] `AppButton` / `AppSlider` extended without breaking callers (all views load,
  `lint-qml.sh` clean, no public property/signal renamed or removed).
- [ ] `Wiggle.qml`, `GlowFrame.qml`, `RefreshSpinner.qml` exist, are registered in
  `cmake/Sources.cmake`, and each has at least one real caller (not a demo page).
- [ ] All four spinner copies replaced by `RefreshSpinner`.
- [ ] `Theme.glowAccent` / shadow tokens each have at least one real consumer.
- [ ] Qt Quick Tests for button scale/loading/error, slider spring/bubble/tracking, wiggle
  coalescing, reduced-motion gating.
- [ ] QML Profiler trace on Library + Transport shows no new dropped frames vs baseline
  (record the trace; never assert it from memory).

## 5. Phase 3 (read before Phase 2's UI, build after Phase 1) — Audio-reactive UI

> Ordering: §5 precedes §6 because §6's view designs assume §5's signals. Build order stays
> §7: Phase 0 → 1 → 2 → 3 → 4. Do not build §5's C++ before Phase 1's primitives exist.

### 5.1 What exists today, and why it is not enough

- `AudioBridge.isPlaying` — binary; drives the play-pause icon, the overlay breathing gate
  and `PulseIndicator`.
- `AudioBridge.position` / `duration` (ms) — continuous at seek granularity, not audio-energy
  granularity.
- `LyricsBridge.lineProgress` / `wordProgress` — per-position but lyrics-gated (instrumental
  tracks have no words).
- `VisualizerOverlay` breathing — clock-driven (500 ms `InOutSine`, gated on `isPlaying`).
  It *looks* audio-reactive and is not: a quiet intro pulses as hard as a drop.
- **Missing:** smoothed level, beat pulse, band energies. projectM has this data internally
  (it renders from PCM) but no bridge exposes it. That is a C++ gap — QML cannot invent audio
  data from `isPlaying`.

### 5.2 The C++ addition (one bridge extension, throttled, smoothed)

Add to `AudioBridge` (or a separate `AudioEnergyBridge` if review prefers — but never two
sources of truth for "is playing"):

| New property | Type | Contract |
|---|---|---|
| `audioLevel` | `qreal` 0–1 | Smoothed RMS/peak, fast attack / slow release (~50 ms / ~300 ms — tune by ear). Smoothing in C++, not QML. |
| `beatPulse` | `qreal` 0–1, decays to 0 | 1.0 on a detected beat, exponential decay. QML reads a *value*, not an event: a `beat` bool signal QML must catch is racy; a decaying value is always readable. Reuse the visualizer's existing `SettingsBridge.visualizerBeatSensitivity` — do not invent a second detector with different tuning. |
| `bandLow` / `bandMid` / `bandHigh` | `qreal` 0–1 each | Smoothed band energies, same attack/release. Only if the pipeline already computes bands; otherwise ship `audioLevel` + `beatPulse` first and add bands later — do not block Phase 3 on an FFT pipeline that does not exist. |
| `energyActive` | `bool` | False when nothing plays *or* the audio device is unavailable. QML must check it — a glow driven by stale energy after stop is a bug. |

**Throttling (MUST):**

- Emit to QML at **~30 Hz maximum** (~every 33 ms). Raw per-frame FFT bindings thrash QML
  bindings and are the #1 cause of "reactive UI drops frames" in audio apps; the QML spring
  (§3.2) smooths between samples.
- Never emit on the realtime audio callback thread — marshal to the GUI thread with a queued
  signal (the 2026-10-23 commit "keep the realtime callback off the GUI thread" exists for
  this; do not regress it).
- With `energyActive` false, decay `audioLevel`/`beatPulse`/bands to 0 in C++ — never leave a
  frozen 0.8 glowing after stop.
- Headless/CI: safe defaults (0 / false) and no audio device required to construct the
  bridge. A green CI run is not evidence for audio (AGENTS.md) — verify on a real run with
  real audio and record the observation.

**QML consumption pattern (canonical — copy this):**

```qml
// Beat-reactive glow on the transport play button (same pattern for the
// playing ClipCard border and the ListenView hero). audioLevel is 0–1,
// smoothed in C++, throttled to ~30 Hz. The spring smooths between
// samples; QML must NOT add a Timer-based smoothing layer on top.
GlowFrame {
    glowOpacity: AudioBridge.energyActive && AudioBridge.isPlaying
                 ? 0.25 + AudioBridge.audioLevel * 0.55 + AudioBridge.beatPulse * 0.2
                 : 0
    // glowOpacity is 0–1; if the sum can exceed 1, Math.min(1, …) it explicitly.
    Behavior on glowOpacity {
        enabled: Theme.motionScale > 0
        SpringAnimation { spring: 2.0; damping: 0.55; mass: 1.0 }
    }
}
```

**What audio-reactive must never do:**

- Never drive `width`/`height`/layout from energy (§3.1).
- Never drive a *list* from energy: only the playing card, the transport and the hero surface
  pulse.
- Never use raw energy as opacity (flicker): always through a spring or `SmoothedAnimation`,
  with a floor (e.g. 0.25) so quiet passages do not make the UI vanish.
- Never full-amplitude pulse on every beat for a whole song: `beatPulse` is a short kick on
  top of a level glow — the level carries the song, the beat accents it.

### 5.3 Audio-reactive mapping (view by view)

| Surface | Driven by | Effect (gated on `motionScale` + `energyActive`) |
|---|---|---|
| Transport play-pause | `audioLevel` + `beatPulse` | Glow halo strength (§5.2); icon scale 1.0 + `beatPulse * 0.04` — subtle, the button stays clickable and legible |
| Playing `ClipCard` (only the `currentTrack` clip) | `audioLevel` | Accent border + ring glow opacity follows level; other cards static (§4.4 budget) |
| `ListenView` Now Playing hero | `audioLevel` + bands (if shipped) | Gradient intensity + title glow; bands drive three small low/mid/high bars — a level meter, not a 64-bin spectrum analyser |
| `VisualizerOverlay` breathing | `beatPulse` + existing clock loop | scale = 1.0 + `beatPulse * 0.03` + clock breathing 0.01. Still breathes on a quiet intro, never freezes when energy stops (decays to clock baseline). Indices 0–4 unchanged — beat-awareness is additional modulation, not renumbering |
| `KaraokeMaster` glow | `lineProgress` (existing) + `audioLevel` | Keep the existing mapping; add `audioLevel` as a secondary multiplier (a quiet line glows less). Do not replace the lyrics mapping — it is the proven pattern |
| Lyrics fill bar | `lineProgress` / `wordProgress` | Ease with `SmoothedAnimation` instead of the instant width binding; no jump per position update |
| NavRail / Library grid / Settings | — | Deliberately static. Audio-reactive chrome belongs on playback surfaces |

### 5.4 Phase 3 acceptance criteria

- [ ] `audioLevel` / `beatPulse` (+ bands if the pipeline allows) exist, throttle to ~30 Hz,
  smooth in C++, decay to 0 on stop, and are safe headless.
- [ ] Transport glow, playing-card glow and overlay beat modulation work on a real run with
  real audio (record the observation — CI green is not evidence here).
- [ ] Profiler trace: no new dropped frames on Listen + Transport vs the Phase 1 baseline.
- [ ] Reduced motion and `energyActive=false` both collapse the effects to their static
  baselines.

## 6. Phase 2 & 4 — Suno surfaces, made reactive

Phase 2 is *only* §6.2 (mutations) + §6.1 (library) + §6.3 (generation state) + §6.4
(notifications) in minimal reactive form. Phase 4 polishes the rest (§6.5, particles, hero
tilts, Figma tokens). The designs are written once so Phase 2 does not paint itself into a
corner Phase 4 must repaint.

### 6.1 LibraryView + ClipCard + PlaylistStrip

**Library grid:**

- **Playing state (Phase 2):** the card whose clip is playing gets `Theme.accent` border and
  a bordered-ring glow (cheap, §4.4), plus — after Phase 3 — a level-following halo. No other
  card glows. Match `clipData.id` against `AudioBridge.currentTrack`; today `currentTrack`
  exposes `title`/`artist`, so add the id in the Phase 2 C++ change rather than matching on
  title, which collides.
- **Save states (Phase 2):** `saveState` already exists (idle/saving/saved/refused) but the
  transitions are silent apart from a tooltip. Add: saving = save button `loading` (§4.1) +
  cover opacity shimmer (*not* a looping glow — batch-save comment, §2.2); saved = one-shot
  pop + check icon; refused = shake + the existing `saveErrorText` shown, not just tooltipped.
  Batch: one pop at a time (stagger by 60 ms; a dozen simultaneous pops is noise).
- **Selection (Phase 2):** selection bar slides in (`durationNormal`) instead of `visible ?
  44 : 0`; selected cards get an accent border + check badge pop (`OutBack`); exiting slides
  out and fades badges.
- **Playlist lens (Phase 2):** opening a playlist cross-fades the grid (`durationNormal`) and
  slides the active chip into place; closing reverses. The grid must not re-stagger on lens
  change (§4.5).
- **Grid transitions (Phase 2):** add `remove`/`move`/`displaced` (§4.5). Test: delete a clip,
  switch lens, filter — items glide, not teleport.
- **Discover tiles (Phase 4):** the bespoke `Rectangle` tiles gain `ClipCard`'s hover lift by
  reusing `ClipCard` or extracting its hover behaviour. Do not write a third hover.

**PlaylistStrip:**

- Chips: press scale (§4.1); active chip = accent background + `ColorAnimation` (hover colour
  is instant today). Refresh: `RefreshSpinner` (§4.7).
- **Reorder (Phase 4, after §6.2):** drag a chip/card → `reorderPlaylistTracks` (§1.3 #10)
  with a displaced transition + optimistic UI (move locally, revert with shake + toast if the
  settled signal fails — never leave the UI in a state the server rejected).
- **New playlist (Phase 2 if §1.4 is prioritised, else Phase 4):** button → inline name field
  (shake on empty) → `POST /playlist/create/` (§1.4 #2, one new service method) → pop, toast,
  open the new empty lens. Rename/description/cover already have wired verbs (§1.3 #6, #11):
  expose them in a playlist "…" menu (Phase 2) — rename as inline title edit (web pattern,
  §1.5), description as a small editor, cover as an image-id picker with the §1.3 #11 warning
  surfaced (show `cover_source_not_found` verbatim).

### 6.2 ClipDetailSheet — the mutation menu (Phase 2's centrepiece)

**The highest-value slice in the plan: 11 wired, captured, gated verbs with zero QML
callers.** The sheet already renders ancestry, remix count, comments and similar from
`clipDetail`. Phase 2 adds a mutation section to the sheet plus a `ClipCard` context menu that
opens the same controls — one menu component, two entry points.

**Layout (extend, do not redesign):**

```
[Banner + title + Play / Save / Show file (existing)]
[Based on … ancestry list (existing)]
[Remix count line, only if > 0 (existing)]
[NEW: Actions — an icon row + a "…" overflow menu]
  Row (visible, disabled while !mutationsAvailable):
    [Public/Private toggle] [Remix: allow] [Show remixes] [Share]
    [Like] — ONLY if §1.4 like/unlike ships in the same phase; otherwise
             omit it: a disabled Like that can never work is worse than
             no Like.
  Overflow (…):
    Feedback (reason picker → setClipFeedback)
    Add to playlist… (picker → addClipsToPlaylist)
  [NEW, playlist context only — sheet opened from a playlist lens:]
    Remove from this playlist → removeClipsFromPlaylist
    (pass openPlaylistId through; never guess the context from the grid)
[Comments list (existing, read-only — writes are capture-gated, §1.5)]
[Similar list (existing; click navigation is Phase 4 — keep items
  non-navigable and document that rather than inventing an action)]
```

**Control behaviour (MUST):**

- Every control is disabled while `mutationsBusy`, and while `!mutationsAvailable` — in which
  case the section shows `mutationsUnavailableReason` **verbatim** as its subtitle (never
  "Something went wrong", never an invented reason).
- On invoke, the button shows `loading` until its settled signal arrives. The sheet does not
  close on invoke — the user must see the result.
- On `clipMutationSettled(clipId, verb, outcome, reason)`:
  - Success → success flash + toast + refresh the affected field from the settled payload
    (visibility reflects the new `is_public`; toggles reflect returned `can_remix` /
    `show_remix` — never assume a flip because the call returned).
  - Failure → shake + error ring 600 ms + toast with `reason` verbatim.
  - Partial (playlist add/remove `successes`/`failures`) → toast "3 added, 1 failed" with
    exact counts; shake only if *all* failed.
- **Optimistic UI is forbidden for mutations** except playlist reorder (§6.1, where the revert
  path is specified). A visibility toggle that flips before the answer and stays flipped on
  failure is a data-integrity bug wearing a UI costume.
- **Toast component (new, `src/qml/components/Toast.qml`, Phase 2):** bottom-centre above the
  transport, slide + fade in (`durationNormal`, `OutCubic`), auto-dismiss 4 s (success) / 6 s
  (error, with Dismiss), queue max 3 visible (older fade out; never stack 11 toasts from a
  batch). Plain words ("Made public", "Remix allowed", "Added to playlist X"), never the verb
  enum (`SetVisibility`) or a raw path. Reduced motion: fade only.

**Playlist mutations (same toast/loading/shake rules):**

- Playlist "…" menu: Rename, Edit description, Set cover (image-id picker, §6.1 warning), Add
  clips (multi-select → `addClipsToPlaylist`, **1–100 ids per call** — chunk larger selections
  or refuse clearly; never send 101 ids and let the server fail), Remove clips, Reorder (§6.1),
  Trash playlist (only if §1.4 #3 ships; 204 = success, no body parse; confirm first — trash
  is destructive and Recover/Delete are *not* wired, so there is no undo to offer).
- `playlistMutationSettled` drives the same toasts. A successful metadata change updates
  `PlaylistStrip` and the library header from the settled playlist object, without a full
  refresh.

### 6.3 CreateView — generation as a visible state machine (Phase 2)

Today `CreateView` is a form + a captcha notice + a jumping upload bar. The bridge already
exposes the state machine; the UI just does not show it. Wire every state to a distinct
visual:

| `generationState` / flag | Visual |
|---|---|
| Idle / ready | Generate enabled (auth + non-empty prompt + `generationAvailable`), hero ripple (§4.1) |
| `preflight` | Generate `loading`; status line from `generationStatus` verbatim if non-empty, else "Checking…" — never a more specific invented claim |
| `submitting` | Generate `loading`; indeterminate shimmer, not a fake percentage (the submit has no progress value) |
| `rendering` (poll 4 s × 90) | Generate `loading`; honest progress = poll count / 90 as a `SmoothedAnimation` bar (§4.7), labelled "Rendering… (poll N/90)". On exhaustion → error state, never a silent return to idle |
| Success (`generationClipsReady`) | Flash + pop + toast "Song ready — open in Library" with a navigation action + optional one-shot burst (Phase 4, §4.8) + one nudge on the Library nav entry (§4.3, not a loop). New clips enter the grid with the `add` transition (§4.5) |
| `generationCaptchaRequired` | **Captcha card, not a generic error**: the token must come from a generation started at suno.com/create (keep the existing notice's wording), action "Open suno.com/create" (system browser, like the OAuth loopback). "I have a token" is **absent** — there is no in-app token input (§1.1) and Phase 2 must not add a fake one. Generate shakes once if submitted while captcha-required |
| `generationError` / `generationUnavailableReason` | Error card + error flash + shake + the reason verbatim. Never swallow it into "Failed". If `generationAvailable` is false, Generate is disabled with the reason as tooltip |
| Upload (`audioUploadBusy` / `Progress` / `Status` / `Error`) | Upload button `loading` while busy; bar eased with `SmoothedAnimation` (fixes the instant jump in the same commit); error = shake + verbatim; success = flash + toast. `FileDialog` stays M4A-only (no format widening without a service change) |

**SunoPanel decision (Phase 2, one paragraph in `TODO.md`):** `SunoPanel` embeds a second
generation form inside `CreateView`.

Either (a) delete `SunoPanel`'s generation form, keeping it a library list, or (b) give it
the *same* state visuals through a shared `GenerationStatus` component. Forbidden is (c) two
generation forms with divergent visuals. Extract the status card into
`src/qml/components/GenerationStatus.qml` and use it in both places if (b) is chosen — that
extraction is the Phase 2 deliverable either way, so Phase 4 does not duplicate it.

### 6.4 NotificationsView — unread as a living badge

- **NavRail badge (Phase 2):** the notifications entry gets a badge with `unreadCount`
  (accent pill + count). When `unreadCount` increases, the badge pops (`OutBack`) and nudges
  once (§4.3); at 0 (mark-all-read settled) it fades out, never snaps. The rail has no badge
  at all today — the count lives only inside the view.
- **List (Phase 2):** unread items keep their accent left-bar + bolder title; items arriving
  while the view is open enter with fade+slide (§4.5) rather than rebuilding the list.
  "Mark all read" shows `loading` while the v2 call is in flight, then a success flash; on
  failure shake + verbatim error (today failures are silent apart from `notificationsError`
  — surface it through the toast system, §6.2).
- **Per-notification actions (capture-gated, Phase 4+):** mark-one-read and notification →
  clip navigation have **no bridge method** (§1.1). Do not fake them with mark-all + filter;
  they need a capture (§1.5), then a bridge method, then UI.
- **Refresh:** `RefreshSpinner` (§4.7). Badge count stays on v2 — there is no v3 badge route;
  do not "fix" it.

### 6.5 Phase 4 polish — Listen, Video, Lyrics, Presets, Settings, hero moments

- **ListenView (the static view):** the Now Playing hero gains §5.3's gradient + level bars;
  the queue (`PlaylistPanel`) gains `moveDisplaced` on `x,y` + scale (it already has a 200 ms
  `y` `moveDisplaced`); a track change cross-fades the hero and pops the play button, never
  snaps. Queue drag-reorder (if shipped) uses `PlaylistBridge.moveItem` with §6.1's
  optimistic-revert rule.
- **VideoView / Karaoke:** a preset change (`nextPreset`/`previousPreset`) flashes the preset
  name (fade + scale pop, 600 ms) over the visualizer; `KaraokeMaster` keeps its
  `lineProgress` glow mapping and gains §5.3's level multiplier. REC badge uses the new
  `PulseIndicator` scale+halo variant (§2.2) while recording, plain dot otherwise.
- **LyricsPanel:** the highlight springs (§3.2 gentle) instead of the current ~200 ms move;
  the karaoke fill eases with `SmoothedAnimation`; the current line scales 1.0→1.04 (subtle —
  lyrics stay readable) with an accent bar glow. Word-level underline sweep via
  `wordProgress` only if profiling shows it is free; otherwise line-level only (a per-word
  animation that drops frames is worse than none).
- **PresetsPanel:** favourite star pops (`OutBack`); blacklist shakes the row once (a
  destructive-ish action that should be noticed); the random-preset button pops when
  `selectRandom` settles.
- **Settings / Account:** OAuth states (`googleLoginState`, `sunoMcpSignInState`,
  `authFailureKind`) get §6.3's loading/success/error treatment. Keep the existing honesty —
  outcomes surface from bridge state, never spoofed feedback; just make the state visible
  (spinner, flash, shake + verbatim `authFailureKind`). Theme change cross-fades the window's
  accent (250 ms on the root background) so it does not flash; do not animate every token.
- **Hero moments (Phase 4, sparingly):** first generation, first playlist, first successful
  mutation — one jiggle + one toast + (Phase 4 only) one particle burst, then never again
  that session. Keep the "celebrated" flags in memory, not config: a fresh install may
  celebrate once, a relaunch may not.
- **Figma tokens (Phase 4, optional):** only if a Figma file is supplied — use
  `qt-figma-token-extraction` to emit `design-tokens.json` + QML singletons and
  `qt-figma-component-generation` for controls, then *reconcile* with `Theme.qml` (two token
  systems is a bug, §0 rule 3). No file means no Figma work; never invent a design system
  from screenshots.

## 7. Implementation plan — phases, files, acceptance, rollback

**Sizing:** slices, not hours. Each phase is independently shippable and revertible. Never
batch phases into one commit — repo practice is decisive commits with real messages, docs
updated in the same commit, and one fact owning one document (if this plan and
`ENDPOINT-INVENTORY.md` disagree on a route, the inventory + `src/` win).

### Phase 0 — Motion system (foundation)

- **Files:** `src/qml/styles/Theme.qml` (§3.1 tokens), `src/qml_bridge/SettingsBridge*` +
  `SettingsBridgeSettings.inc` (`reduceMotion` — read the macro pattern first),
  `src/qml/SettingsWindow.qml` + `settings/AppearancePage.qml` (toggle), `main.qml` (seeding).
- **Also:** gate the *existing* animations on `motionScale` (`AppButton`, `ClipCard`,
  `NavRail`, spinners, view fades). Phase 0 is incomplete if reduced motion gates only new
  motion.
- **Acceptance:** §3.4. Manual run: toggle reduced motion, exercise Library / Create /
  Transport / Settings — nothing moves except instant state changes.
- **Rollback:** revert the token additions + `reduceMotion`; components fall back to their
  current durations (keep those as the token *values*, so rollback is deletion, not redesign).

### Phase 1 — Primitives (the reusable kit)

- **Files:** `components/AppButton.qml`, `AppSlider.qml`, `AppSwitch.qml`, `AppComboBox.qml`,
  `AppTextField.qml`, `AccountChip.qml` (§4.1/4.2/4.6); **new** `Wiggle.qml`, `GlowFrame.qml`,
  `RefreshSpinner.qml` (`Toast.qml` is Phase 2; pulling it forward is allowed — record it).
  Register every new file in `cmake/Sources.cmake` in the same commit.
- **Also:** replace all four spinner copies; activate `glowAccent`/shadow tokens; fix the
  `CreateView` upload-bar easing (§4.7) as the first tracking-animation proof.
- **Acceptance:** §4.9. Qt Quick Tests per primitive. Record the profiler baseline in the
  commit message or a `STATUS/` log — this document must not become a run log.

### Phase 2 — Suno mutations + generation + notifications (the payoff)

- **Files:** `components/ClipDetailSheet.qml`, `ClipCard.qml` (context-menu entry point),
  `PlaylistStrip.qml`, `views/LibraryView.qml`, `CreateView.qml`, `NotificationsView.qml`,
  `components/NavRail.qml` (badge), **new** `Toast.qml`, `GenerationStatus.qml`.
- **C++ only if §1.4 is prioritised in this phase:** one service method each for like/unlike,
  playlist create, playlist trash, plus bridge invokables and the T0348 inventory corrections.
  If §1.4 is deferred, Phase 2 ships *without* Like / New-playlist / Trash buttons — absent,
  not disabled (§6.2).
- **Acceptance:** every §1.3 verb reachable with loading + settled toast + failure shake; the
  §6.3 state table covered end to end (including captcha-required and poll exhaustion);
  notification badge + mark-all-read feedback; no new endpoint guessed (grep the phase's diff
  for any path absent from `SunoEndpoints.hpp` and the inventory — a hit blocks the phase).
- **Rollback:** the mutation menu, toast and badge hide behind `mutationsAvailable` (already a
  bridge property); the menu owns no state, only invokables.

### Phase 3 — Audio-reactive (C++ energy + QML consumption)

- **Files:** `src/qml_bridge/AudioBridge.*` (or a new energy bridge, §5.2),
  `components/TransportBar.qml`, `ClipCard.qml` (playing glow), `views/ListenView.qml`,
  `components/VisualizerOverlay.qml`, `components/KaraokeMaster.qml`, `panels/LyricsPanel.qml`.
- **Acceptance:** §5.4. Record a real-audio observation — CI green is explicitly *not*
  evidence for audio (headless runs skip GL/burn-in/audio and ctest counts a skip as
  success; always name the profile build directory and read the test count, never the exit
  code alone).
- **Rollback:** `energyActive=false` collapses everything to the Phase 1 baselines — the
  rollback *is* the fallback, so it must be tested, not just designed.

### Phase 4 — Polish (views, particles, hero moments, Figma if supplied)

- **Files:** `ListenView`, `VideoView`, `LyricsPanel`, `PresetsPanel`, Settings theme fade,
  Discover tile parity, **new** bounded particle burst (§4.8), optional hero tilt.
- **Acceptance:** profiler traces on all six views; `docs/dev/manual-qa.md` (MT-001) updated
  for the new motion; reduced-motion pass over every new animation.
- **Rollback:** per surface — particles and hero tilts are additive layers and delete cleanly.

### Phase 5 — MCP chat surface + capture-gated surfaces (separate track)

- **Do not start until Phases 0–2 are green.** It depends on §9.4's authenticated MCP tool
  enumeration (T0356b/T0357) and on HAR captures for §1.5 surfaces. Its GUI (T0357) reuses
  `Toast`, `GenerationStatus` and the motion system — no second design language.
- **Acceptance:** live `tools/list` enumeration recorded; the chat surface sends no Suno
  request absent from the inventory; every capture-gated surface promoted to `[T1]` *before*
  its UI is wired.

### 7.1 File-by-file change checklist (the implementer's tick list)

```
Phase 0:
[ ] Theme.qml — durationMicro, durationPop, motionScale, canonical comment
[ ] SettingsBridge — reduceMotion (macro pattern, persisted, seeded in main.qml)
[ ] AppearancePage — reduceMotion toggle
[ ] AppButton / ClipCard / NavRail / spinners / view fades — motionScale gate

Phase 1:
[ ] AppButton — springRelease, ripple (opt-in), loading, success/error flash, glowStrength
[ ] AppSlider — MultiEffect glow, spring release, value bubble (opt-in), ticks (opt-in),
    SmoothedAnimation tracking (disabled while pressed), keyboard stepping
[ ] AppSwitch / AppComboBox / AppTextField / AccountChip — §4.6 parity
[ ] NEW Wiggle.qml, GlowFrame.qml, RefreshSpinner.qml (+ registration in Sources.cmake)
[ ] Replace 4 spinner copies; activate glowAccent + shadow tokens; ease upload bar
[ ] Qt Quick Tests: button, slider, wiggle, reduced motion

Phase 2:
[ ] ClipDetailSheet — mutation section + overflow menu (11 verbs, §6.2)
[ ] ClipCard — context menu entry point to the same mutation menu
[ ] PlaylistStrip + LibraryView — playlist menu (rename/description/cover/add/remove/reorder)
[ ] NEW Toast.qml, GenerationStatus.qml
[ ] CreateView — generation state visuals (§6.3 table, every row)
[ ] NotificationsView + NavRail — badge, mark-all-read feedback, RefreshSpinner
[ ] (Optional, if prioritised) §1.4: like/unlike, playlist create, trash + T0348 doc fixes

Phase 3:
[ ] AudioBridge — audioLevel, beatPulse, bands (if pipeline allows), energyActive (~30 Hz)
[ ] TransportBar / playing ClipCard / ListenView hero / VisualizerOverlay / KaraokeMaster /
    LyricsPanel
[ ] Real-audio observation recorded; profiler traces; reduced-motion + energyActive=false

Phase 4:
[ ] Listen / Video / Lyrics / Presets polish; Discover tile parity; theme-change fade
[ ] Particles (bounded, one system per screen) + hero moments (once per session)
[ ] Manual QA (MT-001) updated; full reduced-motion pass

Phase 5 (separate track):
[ ] Authenticated MCP tools/list enumeration (T0356b) → chat surface (T0357)
[ ] HAR captures → [T1] promotion → UI for one §1.5 surface at a time
```

### 7.2 Decisions the owner must make (defaults if unanswered)

| Decision | Default this plan assumes (change in one place: §3 tokens / §6) | Why it matters |
|---|---|---|
| Motion intensity (subtle vs playful) | Subtle: hover 1.02, press 0.96, pops via `OutBack`/gentle spring; playful spring only on pops and hero moments | A music tool runs for hours; playful-everywhere fatigues. Playful is opt-in per control, not global. |
| Reduced motion default | Off (motion on), toggle in Appearance, persisted | Matches today's app; users who need it find it next to themes. |
| Like button in Phase 2? | Only if §1.4 like/unlike ships in the same phase; otherwise absent | A disabled Like that can never work is worse than no Like (§6.2). |
| Playlist create / trash in Phase 2? | Create yes if the one-method work is approved; trash only with a confirm dialog | Create completes CRUD; trash has no undo (Recover/Delete unwired). |
| Beat-reactive scope | Transport + playing card + Listen hero + overlay only (never nav/grid/settings) | §5.3 — audio-reactive everywhere is unreadable. |
| QML Live Preview investment | Defer until a Qt 6.12 build exists (§9.3); use the `qmlpreview` CLI + profiler on 6.8 | Live Preview MCP is 6.12-only; building the workflow on it today blocks the work. |
| Figma? | Only if a file is supplied | No file = no Figma work (§6.5). Never invent a design system from screenshots. |

## 8. Performance, accessibility, testing guardrails (non-negotiable)

### 8.1 Performance budgets

- **Animate transform + opacity only** (GPU-composited). Animating `width`/`height`/anchors
  forces layout. Grandfathered: `NavRail` width, `VideoView` dock `x` — no new ones inside
  delegates.
- **`layer.enabled` transiently only** (§4.4): offscreen textures cost memory and hurt
  scrolling. Enable before a glow/transform animation, disable after; `layer.samples` 4/8 +
  `smooth: true` if layered rotation/scale looks jagged.
- **One effect, one pass:** one `MultiEffect` (or one Effect Maker shader) per glowing item,
  never chained Glow → Blur → DropShadow. Cap blur radius (≤ 16 for chrome), particle counts
  and glow area; pre-render static glows; never a live blur on every delegate.
- **Micro-interactions 100–300 ms;** `OutCubic`/`OutBack` for press/release; springs only
  where overshoot is wanted; infinite animations limited to a few hero elements.
- **Throttle audio-driven properties to ~30 Hz** (§5.2); springs do the rest.
- **Verify with the profiler, not by eye:** `qmlprofiler` (qt-qml-profiler skill) on every
  animated screen. A dropped-frame animation is a defect, not a style choice. Record traces.
- **HiDPI:** vector `Shape`/SVG icons; layered textures and `Canvas` need DPR-aware sizing or
  they blur at 125%/200%. Test glow/shadow padding at both.

### 8.2 Accessibility

- **Reduced motion (§3.3) is the headline rule, not the whole rule:**
  - Motion is never the *sole* state indicator: pair every animation with colour + icon +
    text (playing = accent border + glow + "Playing"; error = shake + ring + text).
  - Hover must never be the only affordance — touch has no hover. Pressed states, focus rings
    and `Accessible` names must work with keyboard and touch.
    (`QT_QUICK_CONTROLS_HOVER_ENABLED` can globally disable hover effects — document it if the
    toggle is ever exposed; never set it silently.)
  - Focus rings animate in (`durationFast`) but never disappear because of an animation: a
    focused control with no visible ring after a transition is an accessibility failure.
  - Toasts must reach assistive tech: use `Accessible` announcements where the platform
    supports them, and keep the same text in a persistent status surface
    (`SunoBridge.statusMessage` or the view's status line) so a missed 4 s toast is still
    readable.
  - Contrast: every new glow/shadow colour passes the existing WCAG checks
    (`Theme.contrastRatio`/`formatContrast`; the T0119-measured 6.53–9.26:1 range for primary
    text is the bar — a glow that washes out its label fails).
  - No vestibular hazards by default: no full-screen motion, no rapid flashing (ambient loops
    ≥ 500 ms, no strobe), no parallax on the visualizer chrome.

### 8.3 Testing (what "done" means per phase)

- **Qt Quick Tests** (`qt-qml-test` + `qt-qml-test-run`): `TestCase` + `SignalSpy` +
  `tryCompare` for button hover/press/disabled/loading/error; slider spring/bubble/tracking/
  keyboard; wiggle coalescing (a second trigger is ignored while running); reduced-motion
  gating; toast queue (max 3); generation transitions (mock the bridge properties — never call
  the real Suno API from a unit test); mutation settled → toast/shake mapping (mock the
  payloads, including the partial `successes`/`failures` split).
- **qmllint:** `./scripts/lint-qml.sh` clean each phase, `--strict` before merge. Never invoke
  `qmllint` by hand (§0).
- **QML Profiler:** traces for Library, Create, Listen, Video and Transport per phase (§8.1).
- **Manual QA:** extend `docs/dev/manual-qa.md` (MT-001) with the new motion checklist in
  Phase 4, keeping its real-GUI vs offscreen distinction.
- **C++ tests:** every new bridge property/invokable gets a unit test in
  `tests/unit/qml_bridge/` (follow `test_SunoBridge.cpp`,
  `test_SunoMutationsSection.cpp`); every new service method a service test (follow
  `test_SunoPlaylistService.cpp`). Sanitizers (`--tsan`/`--asan`) before merging
  recorder/session/audio-path C++ — the audio-energy work qualifies.
- **Regression guard:** `test_ThemeQml.cpp` (`replacingOverridesInvalidatesTheTokens`) must
  keep passing; Phase 0 touches `Theme.qml` and must not break token invalidation.

## 9. External resources — repos, MCP servers, agent skills

> **Verification status, read first.** Qt's documentation and MCP endpoints below were
> verified by search in this pass (URLs in §9.1–§9.2). Third-party library homepages are named
> so an implementer can open them and verify branch + license before depending on them —
> **open each once and confirm its default branch is Qt 6 before citing it in a commit
> message.** No maintained "juicy UI / game-feel QML" library was found in this pass: juicy
> QML motion in 2026 is composed from Qt primitives (spring + easing + MultiEffect +
> particles), not bought. Do not invent one in a commit message.

### 9.1 Use Qt's own stack first (priority order)

1. **`QtQuick.Effects.MultiEffect`** (Qt 6.5+): one pass for blur, shadow/glow, brightness,
   saturation, colorize; `autoPaddingEnabled`/`paddingRect` control clipping while animating
   blur. **The default for all glow in this plan.** Docs:
   `https://doc.qt.io/qt-6/qtquick-effects-qmlmodule.html` (confirm the page via the Qt Docs
   MCP — module pages move between versions).
2. **`SpringAnimation`** — `spring`/`damping`/`mass`/`epsilon` (§3.2). Docs (verified):
   `https://doc.qt.io/qt-6/qml-qtquick-springanimation.html`
3. **`SmoothedAnimation`** — velocity/duration tracking that splices mid-flight (§4.2, §5.2).
   Docs: Qt 6.8 `qml-qtquick-smoothedanimation` via the Qt Docs MCP.
4. **Animation & Transitions** (`Behavior`, `Transition`, `State`) — states/transitions for
   control states and panel open/close; `Behavior` for continuous values.
5. **Transforms** (`scale`, `rotation`, `transformOrigin`, `transform: [Rotation, Scale,
   Translate]`) — default origin is `Item.Center`; explicit items give arbitrary origins and
   3D axes. Animate these, never layout geometry.
6. **Qt Quick Particles** (2D: `ParticleSystem`, `Emitter`, `ImageParticle`, `Wander`,
   `Turbulence`, `Gravity`) — bounded burst/beat pulse (§4.8). `Particles3D` exists since 6.2
   and is overkill for button/slider feedback.
7. **Canvas / Context2D** — good for waveform/level-meter/slider-track painting, bad for
   per-frame full repaints of large areas (prefer `Shape` or shaders on hot paths). The
   vendored `qt-canvas2d` skill documents Qt 6.12+ APIs — on the 6.8 floor verify each against
   the Qt Docs MCP.
8. **Qt Quick Effect Maker** — node-based, Shadertoy-compatible shader builder with a
   "Wiggly" example; the practical route to a custom wiggle/glow/bloom without hand-writing
   `.qsb` pipelines (Qt 6 `ShaderEffect` needs compiled `.qsb`, built offline: SPIR-V →
   HLSL/MSL/GLSL). Docs: `https://doc.qt.io/qt-6/qtquickeffectmaker-index.html`
9. **Qt Quick Timeline** — keyframes for choreographed intro/transition sequences, not
   per-interaction micro-motion.
10. **Qt Lottie Animation** (`Qt.labs.lottieqt`, 6.8+) — one-shot celebration/loading from
    After Effects/Bodymovin. Limits: `labs` (no stability promise), shape layers only,
    integer frame mode, no expressions, only `Slide` and `Layer Fill`. One use here: a Phase 4
    celebration.
11. **Qt Quick Controls styling** — styles: Basic (fastest), Fusion, Material, Universal,
    macOS/iOS/Windows (platform-gated), FluentWinUI3. Start from Basic or Material and
    customise `background`/`contentItem`/`handle`; do not swap the style per control. For
    sliders, `visualPosition` is the correct (RTL-aware) handle/track anchor.

### 9.2 Open-source QML libraries — steal patterns, do not vendor blindly

**Rule:** pattern-mine, never adopt wholesale. Every library brings a dependency chain, a
theming system and a motion language that fights `Theme.qml`'s two-base model. Copy the
*pattern* (how a ripple is clipped, how a chip animates its checked state) using ChadVis
tokens.

| Library / demo | What to steal | Verdict / caution |
|---|---|---|
| Qt's own `qtquickcontrols2` + animation examples (Basic-style overrides, "Wiggly Text" springs: per-letter bindings + `Behavior { SpringAnimation { spring: 3; damping: 0.3 } }`) | The safest pattern source in existence for this plan | Maintained (Qt). Start here. |
| Awesome Qt/QML curated index | Discovery only | Verify each entry's freshness before adopting anything. |
| FluentUI for QML (zhuzichu520) — 50+ Fluent controls | `FluButton` hover/press motion + theming structure | **Caution:** its README now says "PLEASE USE THE BRAND NEW FluentUI Pro INSTEAD!" — check whether the free repo is still maintained. Windows-centric (frameless window is Windows-only). MIT per its README — verify in-repo. |
| KDE Kirigami — convergent QQC2 framework | Navigation/page structure, convergent behaviour | Maintained (KF6). Structure, not button physics. License unverified in this pass — check the repo. |
| MauiKit (Maui Project) | Chip/badge/list-item motion patterns | Maintained, Qt 6 (v4.x). Heavy KDE dependency chain — pattern-mine only. LGPL-3.0 per a secondary snippet — verify. |
| Lirios Fluid — Material controls for Qt 6.8+/C++23 (v2.0) | Material ripple/elevation patterns | **Mixed signal:** modern Qt 6.8+ code, MPL-2.0, but an index mirror records its last commit "over 1 year ago". Successor to qml-material. |
| Papyros qml-material | Historical reference only | **Stale — last commit "over 8 years ago". Do NOT vendor.** LGPL-2.1 per its README; Fluid is the successor. |
| projectM — the visualizer ChadVis embeds | The pattern that matters for §5: driving QML properties from audio features (beat, band energy, smoothed level) via C++. The visualizer stays in projectM; the chrome pulses from the same values, throttled (§5.2) | Maintained (updated Oct 2026; `frontend-qt`). **License version conflict across mirrors** (LGPL-2.1 vs LGPLv3) — read the repo LICENSE; never cite a version from memory. |
| Game-feel references (conceptual) | Squash-and-stretch on press (scale 0.94 + spring back), overshoot on appear, anticipation before a panel opens, beat-synced glow | Adapt the *concept* with §3.2 springs. No verified QML game-feel library exists. |

**Do NOT introduce:** `Qt5Compat.GraphicalEffects` (`DropShadow`, `Glow`,
`GaussianBlur` as chained items) for new code — compatibility only, slower than one
`MultiEffect` pass, and not installed everywhere. **Do NOT build on Qt Labs StyleKit**
(`Qt.labs` = no stability promise; dev docs only) — watch it, copy its *pattern* by hand via
§3 tokens.

### 9.3 MCP servers & agent skills — what exists, what is Qt-version-blocked

**Registered in this repo (verified — full file read):** `.opencode/opencode.jsonc` has
**exactly one** MCP server, `qt-documentation` (`type: remote`,
`url: https://qt-docs-mcp.qt.io/mcp`, `oauth: false`). **Not registered:** no QML Live
Preview MCP, no Suno MCP. QML Live Preview exists only as a skill reference doc
(`.opencode/skills/qt-qml/references/qmlpreview.md`) for the `qmlpreview` tool.

**Qt official (highest priority):**

- **Qt Agentic Tools hub** (verified): `https://doc.qt.io/agentictools/` — skills are
  BSD-3-Clause; work in Claude Code / Codex / Gemini CLI / GitHub Copilot; docs MCP serves Qt
  6.8.4 (LTS) + 6.11.0.
- **Qt Documentation MCP** (verified): endpoint `https://qt-docs-mcp.qt.io/mcp`; tools
  `qt_documentation_search` (version/module/intent/type filters) +
  `qt_documentation_read`. No local binary; hosted by The Qt Company. Blog:
  `https://www.qt.io/blog/introducing-the-mcp-tool-for-qt-documentation` ("latest release and
  the latest LTS… currently Qt 6.12 LTS, Qt 6.8 LTS, and Qt 5.15 LTS"). **Use it for every Qt
  API question in §4–§5** — MultiEffect property names, `SpringAnimation` ranges,
  `SmoothedAnimation` velocity semantics, and whether an API exists on the 6.8 floor.
- **Qt agent skills repo** (verified): `https://github.com/TheQtCompanyRnD/agent-skills` (also
  via the `qt-development` marketplace plugin). Families: QML Coding, QML Code Review
  (deterministic linter + parallel analysis, read-only, can invoke `qmllint`), QML Profiler
  (2D Qt Quick only; needs `qmlprofiler` from a Qt 6 install), Qt GUI Design / `qt-ui-design`
  (already encodes transform/opacity-only + reduced-motion rules — read before Phase 0), C++
  Code Review + Documentation, Qt Quick Test, Figma Token Extraction + Component Generation.
  Exact directory names are confirmed by this repo's vendored copy (below), which is
  authoritative for this project.
- **QML Live Preview MCP — the biggest accelerator, blocked on Qt version** (verified): blog
  `https://www.qt.io/blog/introducing-the-qml-live-preview-mcp-tool-for-agentic-development-of-embedded-devices`
  — runs the app and hot-reloads changed QML with no rebuild; one tool, `run_qmlPreview`
  (app executable path); installed via Qt Installer → "Agentic Development Tools" →
  "QmlPreview MCP Server", landing in the Qt 6.12 `bin/`. **Limits: Qt 6.12+ only, QML only**
  (C++/qmldir/CMake/new-resource changes need a rebuild), single `QQmlEngine`, QML must come
  from `qt_add_qml_module()`. **ChadVis is on 6.8**, so the workflow today is `qmlpreview` CLI
  (needs `QT_QML_DEBUG`) + rebuild for C++ + `qmlprofiler`. If the tree moves to 6.12, Live
  Preview becomes the Phase 1–4 workflow — record that in `TODO.md`; do not block Phase 0–2 on
  it.
- **Figma to Qt (plugin, not MCP):** runs inside Figma, previews real QML, exports a
  `.qmlproject` ZIP mapping components to Qt Quick Controls. For designer handoff; the Figma
  *skills* are for agent-side extraction. Needs a file + API access.
- **Qt Design Studio / Qt Creator QML Profiler** — non-MCP companions to the profiler skill.

**Third-party / generic (fallback only — Qt's MCP wins for Qt APIs):**

- **Context7 MCP (Upstash)** — version-pinned docs for any library
  (`resolve-library-id` + `query-docs`); useful for non-Qt deps, inferior for QML. Verify the
  current install command from its docs; never copy one from memory.
- **Community offline Qt docs MCP** (`qt4-doc-mcp-server`, despite the name serves Qt 4.8/5/6
  local HTML via FTS5; `https://pypi.org/project/qt4-doc-mcp-server/`) — only when offline
  docs are required.
- **Figma MCP (official)** — needs a personal access token with read access to the target
  file; configure via the Figma-skills instructions, not from memory.

**Vendored here (`.opencode/skills/`, 34 directories — load before writing code per
AGENTS.md: prefer the Qt skill when both apply, refresh vendored Qt skills from upstream
rather than hand-editing):**

| Skill | Role in this plan |
|---|---|
| `qt-qml` | Core QML practices; references `qmlpreview.md`, `qmllint`, `qmlls`, `qmlprofiler`, `qmltc`. Load first, every phase. |
| `qt-qml-review` | Deterministic lint (47+ rules) + six parallel analyses (bindings, layout, loaders, delegates, states). Run before merging each phase. |
| `qt-qml-profiler` | Profile lag, stutter, dropped frames, binding/signal hotspots. Required evidence per §8.1. |
| `qt-qml-test` / `qt-qml-test-run` | Write Qt Quick Tests / run `qmltestrunner` via CTest. Required for §8.3. |
| `qt-qml-docs` | Markdown reference docs for new components (`Wiggle`, `GlowFrame`, `Toast`, `GenerationStatus`, `RefreshSpinner`). |
| `qt-ui-design` | Design/audit UI; already encodes transform/opacity-only + reduced-motion rules — read before Phase 0. |
| `qt-canvas2d` | Canvas2D painter APIs for custom slider tracks / level meters (§4.2, §5.3). Verify each API on 6.8 via the Qt Docs MCP. |
| `qt-figma-component-generation` / `qt-figma-token-extraction` | Figma → QML controls / tokens (§6.5). Only with a file + API access. |
| `qt-cpp-review` / `qt-cpp-docs` | Review/document bridge + service C++ (§5.2, §1.4). |
| `qt-cmake-project` | Add QML sources/resources/targets — the exact failure `50ee0c6` fixed. Load before adding any file. |
| `suno-capture-client` | **Mandatory before any Suno wiring** — endpoints, auth, capture-derived routes, host allowlists. If it disagrees with this plan, the skill + inventory + `src/` win. |
| `chadvis-verify` | **Mandatory gate** — build/test/verify the way this tree works (profile-per-directory) before claiming a phase complete. |
| `projectm-gl-render` | projectM + OpenGL, only if reactive GUI touches the visualizer layer (it should not, beyond §5.3's overlay modulation). |
| `chadvis-audio-recorder` | FFmpeg/PCM recording — adjacent only (transport bar, recording UI). |
| `brainstorming` / `planning-and-task-breakdown` / `incremental-implementation` / `verification-before-completion` / `systematic-debugging` / `code-review-and-quality` / `documentation-and-adrs` / `git-workflow-and-versioning` / `ci-cd-and-automation` / `test-engineer` / `cpp-coding-standards` / `cpp-pro` / `modern-cpp` / `c-cpp-profi` | Workflow skills — plan before non-trivial work, thin verifiable slices, evidence before completion claims, root-cause-first debugging. `c-cpp-profi` is unlicensed upstream content — do not redistribute beyond this repo. |

### 9.4 Suno MCP Beta — what it is, what it is not (Phase 5)

Server `https://api.suno.com/mcp`, beta, early access by typeform (24–48 h); works on all
plans including Free; songs save to the caller's library and spend its credits. Connects to
ChatGPT, Claude, Claude Code, Cursor, Gemini or any custom MCP client by URL + one-time
sign-in (no API key). Full record: `docs/suno_api/MCP.md` (updated 2026-10-31).

**Auth chain verified live 2026-10-31 (unauthenticated probes only):** `GET api.suno.com/mcp`
→ 401 `{"error":"sign in to Suno to use this server"}`; RFC 9728 pointer →
`/.well-known/oauth-protected-resource/mcp` (200) naming the authorization server
`https://studio-api-prod.suno.com/api/v2/external/oauth`; RFC 8414 metadata complete
(authorize/token/revoke_token/register/jwks, PKCE S256,
`client_id_metadata_document_supported: true`). Resource scopes (8): `api:v0`,
`credits:spend`, `download`, `library:read`, `library:search`, `library:write`,
`offline_access`, `profile:read`. Authorization-server scopes (21): adds `read_profile`,
`generate_music`, `read_music`, `profile:write`, `create:read`, `create:search`,
`create:generate`, `create:upload`, `create:playback`, `catalog:read`, `catalog:sync`,
`catalog:link`, `studio:write`, `telemetry:write`. **This closes the mapping side of
T0356(b)** — the loopback-registered client's token (stored under `'suno/mcp'`, §1.1) is a
bearer for this resource — but the authorized exchange (mint a token for a registered
`127.0.0.1` client and answer MCP `initialize` with it) is **still untested** and is
T0356(b)'s work.

**Tool inventory NOT FOUND:** `MCP.md` lists **no MCP tool names**. Its "announced
capabilities" are marketing prose at `[LEAD]`: create conversationally, upload own audio
(voice memos → full songs), remix anything (covers, mashups, extend over library songs), use
your voice (saved voices sing new creations). Example prompts are "for prompt-engineering
later, not commitments."

**Consequence:** any MCP-chat design (T0357, open in `TODO.md`) MUST first enumerate the live
tool list with an authenticated `initialize` / `tools/list` call. Do not assume tool names
from the announcement, do not design a chat UI around tools that may not exist, and do not
register Suno MCP in `opencode.jsonc` until that enumeration exists — Suno MCP is an external
server spoken as a client (T0357), not a development helper like Qt Docs MCP. Also
`api.suno.com` is NOT a `CapturedHosts` entry (unauthenticated probes do not count as
capture): Phase 5 follows the host-allowlist rule (new hosts need a capture; a lead is never
evidence) and the secret-handling rules (never commit or log a bearer, cookie,
`Authorization` header or a URL with a query string — log `url.path()`, not
`url.toString()`).

## 10. Do NOT do this (blocking list — reject on sight)

1. **Do NOT wire a `[LEAD]` route.** No guessed paths, verbs or bodies. Capture → `[T1]` →
   service → bridge → QML, in that order (§1.5). That includes trash/restore, comment writes,
   remix lists beyond the count, queue management, hooks/voices/stem/remaster/spark/collab/
   labs, and anything from the web route manifest.
2. **Do NOT wire `platform.suno.com`, `/b-side/*` staff paths, or billing
   mutations/checkout.** Excluded by §1.5 and the inventory (§5.10, T0146). No exceptions
   without a fresh capture *and* explicit owner approval.
3. **Do NOT invent a Turnstile token input, a like/dislike parser requiring `reaction_type` on
   unlike, a playlist-create body other than `{name, description}`, or a playlist-trash body
   other than flat `{"playlist_id":…}`.** The traps are in §1.1/§1.4; hitting one means the
   implementer did not read them.
4. **Do NOT use Qt 6.12-only APIs on the 6.8 floor** — no Live Preview MCP workflow, no
   `QAccessibilityHints.motionPreference`, no Qt Labs StyleKit, no 6.12+ `qt-canvas2d` API.
   Verify every API against the 6.8 docs.
5. **Do NOT introduce `Qt5Compat.GraphicalEffects`, a second shadow/glow system, a second
   theme-apply path, a second token system (Figma tokens unreconciled with `Theme.qml`), or a
   second generation form with divergent visuals.** One system each (§0, §4.4, §6.3).
6. **Do NOT animate `width`/`height`/anchors/`font.pixelSize` inside delegates or lists; do
   NOT put a live blur on every delegate; do NOT wiggle on hover, load or every click; do NOT
   stagger a grid on refresh/filter/pagination; do NOT emit particles from a delegate; do NOT
   beat-pulse navigation or settings.** Each has been tried somewhere and regretted (§3,
   §4.3–§4.5, §5.3, §8).
7. **Do NOT break public QML API.** No renamed or removed property/signal on `AppButton`,
   `AppSlider`, `AppSwitch`, `AppComboBox`, `AppTextField`, `ClipCard` or any bridge. New
   behaviour is opt-in with safe defaults (§4).
8. **Do NOT leave a new QML file unregistered in `cmake/Sources.cmake`; do NOT invoke
   `qmllint` by hand; do NOT claim a phase complete without `./build.sh --fast --tests` +
   `./scripts/lint-qml.sh` + profiler traces + the relevant C++ unit tests** (§0, §7, §8.3).
9. **Do NOT commit credentials, captures, cookies, tokens, account or clip identifiers, pasted
   private text, or complete media URLs.** Secrets go through `CredentialStore`; logs carry
   `url.path()`, never a bearer or full query string.
10. **Do NOT push, open a PR, or touch `.github/workflows/*` on the authority of this
    document.** It is a local design artifact; pushing needs fresh explicit approval (§0 rule
    7).
11. **Do NOT present a `[LEAD]` capability, an unverified library, or a stale inventory claim
    as fact** in a commit message or a reply. `src/` beats the inventory; the inventory beats
    this plan and the plan gets corrected in the same commit.
12. **Do NOT use `src/qml/shaders/shadow.frag` without wiring it deliberately (measured
    reason) or deleting it** — an orphaned third glow path costs the next implementer a day
    (§2.3).

## Appendix A — Bridge API reference (relevant subset, baseline 9831417)

Read the headers before coding: this is a map, not a substitute for signatures (argument types
and `NOTIFY` signals live in the headers).

**SunoBridge** (`src/qml_bridge/SunoBridge.hpp`): properties ~40–138, invokables ~203–287,
signals ~289+. Key invokables: `generate`, `uploadAudio`, `refreshLibrary`,
`requestNextLibraryPage`, `searchLibrary`, `playClip`, `downloadClip`, `downloadClips`,
`sendChatMessage`, `fetchChatHistory`, `beginGoogleSignIn`, `importSessionFromBrowser`,
`beginSunoMcpSignIn`, `cancelGoogleSignIn`, `signOutSuno`, `refreshAccount`,
`refreshDiscover`, `loadMoreDiscover`, `refreshNotifications`, `submitGeneration`,
`refreshPlaylists`, `openPlaylist`, `requestNextPlaylistPage`, `closePlaylist`,
`loadClipDetail`, `markAllNotificationsRead`, plus §1.3's 11. Key signals:
`generationClipsReady`, `clipSaved(clipId, savedPath)`, `clipSaveRefused(clipId, reason)`,
`clipDownloadSettled(clipId, state, reason)`,
`clipMutationSettled(clipId, verb, outcome, reason)`,
`playlistMutationSettled(playlistId, verb, outcome, reason)`, `libraryRefreshRecommended`,
`authenticationFailed(reason)`.

**AudioBridge:** `position`, `duration`, `volume` (RW), `isPlaying`, `currentTrack`;
`play`, `pause`, `stop`, `togglePlayPause`, `seek(positionMs)`, `next`, `previous`,
`setVolume`, `loadFile`.

**LyricsBridge:** `hasLyrics`, `lines`, `currentLineIndex`, `currentWordIndex`,
`lineProgress`, `wordProgress`, `isInstrumental`, `title`, `artist`, `searchQuery` (RW),
`searchResults`; `seekToLine`, `exportToSrt/Lrc/Ass`, `assDocument`, `getLine`,
`getUpcomingLines`, `getContextLines`.

**VisualizerBridge:** `visualizerWindow` (QWindow*), `active`, `currentPreset` (QString);
`nextPreset`, `previousPreset`.

**RecordingBridge:** `isRecording`, `recordingTime`, `framesWritten`, `fileSize`,
`encodeFps`, `bufferHealth`, `videoCodec` (RW), burn-in state (`burnInRunning`,
`burnInInputFile`, `burnInSubtitleFile`, `burnInOutputFile`, `burnInBlockedReason`);
`startRecording`, `stopRecording`, `refreshBurnInState`, `burnInSubtitles`; signals include
`recordingError(message)`, `burnInFinished(outputPath)`.

**PresetBridge:** `presets`, `categories`, `currentPreset` (QVariantMap), `currentIndex`,
`presetCount`, `searchQuery` (RW), `selectedCategory` (RW), `folder` (RW);
`selectByIndex`, `selectRandom`, `toggleFavorite`, `toggleBlacklist`, `setRating`,
`filteredPresets()`, `rescan`.

**PlaylistBridge:** `currentIndex`, `count`, `shuffle` (RW), `repeatMode`; `addFiles`,
`removeAt`, `clear`, `playAt`, `toggleShuffle`, `setShuffle`, `cycleRepeatMode`, `moveItem`,
`getItemPath`.

**OverlayBridge:** `overlays` (QVariantList, RW; `text`, `x`, `y`, `opacity`, `color`,
`fontSize`, `bold`, `glow`, `animation`); `addOverlay`, `removeOverlay`, `updateOverlay`.

**SettingsBridge:** `version` (CONSTANT); audio (`audioBufferSize`, `audioSampleRate`,
`audioDevice`, `audioDevices`, `audioDevicesAvailable`, `audioDeviceNotice`, `audioError`,
`audioOutputStatus`); visualizer (`visualizerFps`, `visualizerMeshX/Y`,
`visualizerBeatSensitivity`, `visualizerPresetDuration`, `visualizerSmoothPresetDuration`,
`visualizerShufflePresets`, `visualizerAspectCorrection`); recorder (`recorderCrf`,
`recorderPreset`, `recorderWidth/Height/Fps`, `recorderAudioCodec/Bitrate`); shortcuts;
karaoke (`karaokeFont`, `karaokeYPosition`, `karaokeEnabled`); Suno (`sunoToken`,
`sunoDownloadPath`); theme (`accentColor`, `backgroundColor`, `themeName`, `sessionTheme`
CONSTANT); shell (`expandedPanel`, `sidebarWidth`, `drawerOpen`). **New in Phase 0:**
`reduceMotion` (bool, persisted).

## Appendix B — Endpoint quick reference (summaries — the inventory is master)

Base `https://suno.com/a/api`. Contracts, bodies and grades:
`docs/suno_api/ENDPOINT-INVENTORY.md`; constants `src/suno/SunoEndpoints.hpp`. If this table
and either disagree, those win.

- Feed/library: `POST /feed/v3`; Explore `POST /unified/explore`; following feed (constant,
  usage unverified) `/social/following-feed`.
- Playlists: `GET /playlist/me`; `GET /playlist/{id}/?page=N`; mutations §1.3 #6–#11;
  create/trash §1.4 (one method away).
- Generation: `POST /c/check {"ctype":"generation"}`; `POST /generate/v2-web/` (flat body,
  `task: "generate"`); poll `GET /clips/get_songs_by_ids?ids=…` (4 s × 90).
- Clip detail: `GET /clips/{}/attribution`; `GET /gen/{}/comments`;
  `GET /clips/remixes/count`; `GET /clips/get_similar/?id=`; constants only
  `GET /clips/parent`, `GET /clips/remixes`.
- Notifications: `GET /notification/v3?include_hooks=true`; badge
  `GET /notification/v2/badge-count`; mark-read `POST /notification/v2/read`.
- Mutations: §1.3 table (11 verbs, paths, bodies).
- Like/unlike (captured, no constant): `POST /gen/{id}/update_reaction_type/` (§1.4 #1).
- MCP: `https://api.suno.com/mcp` (Phase 5, §9.4 — `tools/list` enumeration first).

## Appendix C — Verification commands (repo-correct)

```bash
./build.sh --fast --tests          # build + unit tests (fast profile, build-fast/)
./build.sh --fast --tests --safe   # + headless-safe entries
./build.sh --budget                # what this box can afford; builds nothing
# Sanitizers before merging recorder/session/audio-path C++:
./build.sh --tsan --tests && ./build.sh --tsan --safe
./build.sh --asan --tests && ./build.sh --asan --safe
./scripts/lint-qml.sh              # filtered qmllint via the build target
./scripts/lint-qml.sh --strict     # gate version
# ctest: ALWAYS name the profile directory and read the test count —
#   ctest --test-dir build-fast   (bare `ctest --test-dir build` finds zero
#   tests and still exits 0)
# A green run is NOT evidence for GL, burn-in or audio — those skip headless
# and ctest counts a skip as success. Only a real runtime observation counts.
```

## Appendix D — Sources & provenance

- Baseline tree: `/tmp/chadvis-main` worktree of `origin/main` @ `9831417` (2026-10-31). The
  local checkout `~/workspace/chadvis-repo` was on `cmake/auto-install-deps` @ `a8359af` and
  was **not** switched (its unpushed commit is preserved); this document was written into its
  `docs/dev/` so it survives and was merged onto `main` separately.
- Commits §1.1: `git log --all` + `git show --stat` on `7483bd0`, `dc8acc6`, `661d19a`,
  `bef6305`, `50ee0c6`, `a5d2ae8`, `96fdaab`, `4203403`, `c4257e4`, `1c1ecf8`, `fc4d2f4`,
  `f99710f`, `0871981`, plus `fe46e75`, `607781f`.
- QML inventory §2: direct reads of `src/qml/` (55 files) + greps for
  `Animation|Behavior|Transition|Spring|Easing|scale|rotation|opacity|layer|MultiEffect|ShaderEffect|DropShadow|Glow|Particle|Canvas|gradient`
  plus bridge headers.
- Suno mapping §1.3–§1.5: `src/suno/SunoEndpoints.hpp`, `ENDPOINT-INVENTORY.md`,
  `UI-SURFACE-INVENTORY.md`, `MCP.md`, `OBSERVED-LEADS.md`, bridge headers.
- External §9: Qt Docs MCP hub + Qt blogs (verified by search in this pass); third-party
  libraries named for verification, not cited as verified.
- House rules: `AGENTS.md` (build profiles, ctest-count rule, secret/host-allowlist rules,
  skill preference, "src wins") and `docs/README.md` (one-fact-one-document).
- **What was NOT done:** no code changed, no file registered in `cmake/Sources.cmake`, no test
  run (no Qt build for this tree in the authoring VM), no push, no HAR capture, no
  authenticated Suno or MCP call, no Figma access. Every "verified" above means "read in the
  baseline tree or in a session search result", not "run".

---

*End of plan. Next step: pick Phase 0 + Phase 1 as the first slice, or reprioritise §1.4
(like / playlist create / trash) into Phase 2. Either way the implementer starts at §0, then
§7's Phase 0 checklist — not in the middle of §6.*
