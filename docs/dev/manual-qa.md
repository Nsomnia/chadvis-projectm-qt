# Manual QA — ChadVis Current Shell (MT-001)

**Test ID:** MT-001 · **Category:** GUI · **Cadence:** per release candidate, and after any
change to `src/qml/main.qml`, `src/qml/SettingsWindow.qml`, `src/qml/views/VideoView.qml`,
or the credential surfaces.

Automated coverage: [TESTING.md](TESTING.md). This file is what cannot be automated — the
real GUI session, the embedded native projectM window, and a settings round trip through
an actual window close.

## Needs a real GUI session

| Coverage | Where |
| --- | --- |
| QML module loads, root window instantiates, produces a non-null frame | `integration_tests` (offscreen) |
| Native projectM `WindowContainer` embedding, GL context surviving navigation | **real GUI session only** |
| Separate top-level Settings window, page rail, modal behaviour | **real GUI session only** |
| Keyboard/mouse navigation and focus | **real GUI session only** |
| Credential field labels and masking | **real GUI session only** |
| Config-backed persistence across restart | **real GUI session only** |

The offscreen platform has no presentation path, so a green `integration_tests` says
nothing about the Video page.

## Prerequisites

- `./build.sh`; binary `build/chadvis-projectm-qt.app/Contents/MacOS/chadvis-projectm-qt`
  on macOS, `build/chadvis-projectm-qt` elsewhere.
- A desktop with a working OpenGL implementation.
- A disposable configuration when checking persistence.
- No real Suno credential in screenshots, logs or the report.

## Checklist

Record `PASS` or `FAIL` per item. A `FAIL` needs the observed behaviour, not the intent.

### MT-001-A — Startup and primary shell

| ID | Step | Pass | Fail | Notes |
| --- | --- | --- | --- | --- |
| A1 | Start the binary; the main window opens without a crash or hang. | | | |
| A2 | With default settings, the main window opens with **Library** selected. | | | |
| A3 | The persistent rail shows all **seven** destinations: Library, Notifications, Explore, Create, Listen, Video, Settings. | | | |
| A4 | Library's search field, refresh control, and either the clip grid or the unauthenticated empty state render with no QML error. | | | |

### MT-001-B — Navigation

| ID | Step | Pass | Fail | Notes |
| --- | --- | --- | --- | --- |
| B1 | Notifications opens with the unread badge and list, or a clean unauthenticated state. | | | |
| B2 | Explore opens with feed labels and clip entries. | | | |
| B3 | Create opens the generation form, the runtime model catalog, and the local controls. | | | |
| B4 | Create does **not** show a `B-Side Chat` tab. Its Modal/Orpheus routes are `[LEAD]`, so the tab is intentionally absent; a tab is a defect. | | | |
| B5 | Create does not submit generation; the UI refuses until a supported CAPTCHA token flow exists. | | | |
| B6 | Listen opens the queue, lyrics and transport controls. | | | |
| B7 | Video opens the native projectM canvas and its FX, Presets and Record dock. | | | |
| B8 | Navigate Video → Library → Video; the canvas is still available, not blank or replaced. | | | |
| B9 | Repeat in the order Video → Explore → Create → Listen → Video; the canvas survives. | | | |

B8/B9 are the GL-context lifetime rule: `VideoView` must stay instantiated for the process
lifetime, because `WindowContainer` owns the embedded `QWindow` and its context. The shell
has no `Loader`s precisely so nothing unloads it.

### MT-001-C — Settings window

| ID | Step | Pass | Fail | Notes |
| --- | --- | --- | --- | --- |
| C1 | Selecting Settings opens a separate top-level window titled `ChadVis Settings`, not an in-window page swap. | | | |
| C2 | The window is application-modal with respect to the main window. | | | |
| C3 | The page rail lists exactly nine pages: Account, Audio, Visualizer, Recording, Karaoke, Appearance, Performance, Shortcuts, Profiles. | | | |
| C4 | Every page renders without a crash or QML warning. | | | |
| C5 | Closing Settings returns focus to the previously active content view. | | | |

### MT-001-D — Account page and manual credentials

| ID | Step | Pass | Fail | Notes |
| --- | --- | --- | --- | --- |
| D1 | The page shows `Sign in with Google` and does not launch an unverified browser callback flow. | | | |
| D2 | Collapsed, the disclosure reads `▸ Paste session cookie header instead`; expanded, `▾ Paste session cookie header instead`. | | | |
| D3 | The section is headed `Session Cookie Header` with a field labelled `Complete Cookie request header`, placeholder `Cookie: __client…=…; __client_uat…=…`. | | | |
| D4 | The warning is visible: the `__client…` cookies are what matter, and **a lone session JWT is not enough**. | | | |
| D5 | Pasting a bare JWT with no `=` raises `This field wants a cookie header, not a bare token.` | | | |
| D6 | With text present, the field shows `Hidden credential — paste remains intact` and the value is not readable. | | | |
| D7 | The field takes focus and edits. With no credential configured the rest of the shell stays usable. | | | |
| D8 | The panel states the credential lives in the OS keychain and never in the config file or logs. Confirm no credential material appears in either. | | | |

D4 matters: any note telling a user to paste a bare session token describes a flow the app
cannot use. The panel text is the authority.

### MT-001-D2 — Browser session import (T0189-adjacent, added with T0199)

A **headless run proves nothing here** — the feature is a consent prompt and a read of the
user's own browser.

| ID | Step | Pass | Fail | Notes |
| --- | --- | --- | --- | --- |
| D2.0 | **Fresh build only**: `build-fast/chadvis-projectm-qt.app` (or `./build.sh --fast`). The `~/Documents/chadvis-projectm-qt-*` copies predate the 2026-10-15 decrypt fixes — a report from one describes the bug, not the tree. | | | |
| D2.1 | Signed in at suno.com in the default browser, open `Settings > Account`: **Already signed in? Import the session** shows below the Google button, enabled. | | | |
| D2.2 | Press it; macOS asks for the browser's *Safe Storage* item (e.g. "Brave Safe Storage"). Allow. | | | No prompt plus a successful import means the grant was remembered — note it, do not fail. Read window: 30 s. |
| D2.3 | The page goes signed-in: name, plan, credits, and the main-window account chip. A short **"Imported. Verifying your session"** may appear first. | | | The end-to-end proof: store → decrypt → header → `setCookie` → bearer fetch → account. |
| D2.4 | Quit and relaunch: still signed in. The credential came from the browser's `__client` (≈1 year) and persisted through `CredentialStore`. | | | |
| D2.5 | Read the log: **no cookie value, no bearer, no filesystem path** — the import line names neither browser nor profile. | | | One `session imported from a browser` line with no identifying detail is the intended ceiling. |
| D2.6 | Decline the consent dialog: the page shows the reason ("keychain item not available"), nothing is imported, the app stays usable. | | | |
| D2.7 | With no Suno session in any browser, press Import: the error names the browsers searched and asks the user to sign in once at suno.com. No crash, no unprompted browser. | | | |
| D2.8 | Several browsers installed, one signed in: the import uses that one, reads no other Keychain item, and shows one consent prompt. | | | |
| D2.9 | Signed out at suno.com (`__client_uat = 0`, no `__client`), press Import: the card says **"<Browser> says you are signed out of suno.com. Sign in there first, then press Import once more."** — not "No Suno session was found". | | | d629fbf: a uat-only header is refused by the durability bar before it can be stored as a phantom success. |
| D2.10 | Press **Sign in with Google**, then the card's **Never mind — back to sign-in** (or close the browser). The card returns without restarting, and a fresh click opens the browser again. | | | Second user report of the session; `cancelGoogleSignIn()` is a pure state reset. |
| D2.11 | Press Import while a consent prompt sits unanswered >10 s (let it sit ~20 s, then Allow): the import still succeeds — the wait went from 10 s to 30 s so `security` is not killed mid-prompt. | | | The likeliest cause of the signed-in "button did not work" report. |
| D2.12 | Signed in at suno.com, press Import: sign-in succeeds as D2.3 — the bearer now comes from `POST .../tokens` first, touch is the fallback. | | | On failure, check the log for "falling back to touch": present means tokens failed and touch was tried; absent means tokens succeeded or the credential was rejected. |
| D2.13 | Sign in via suno.ai (it redirects to suno.com), then press Import: the session is found — the harvest reads suno.ai host rows as well as suno.com ones. | | | Clerk cookies live under suno.com; this proves a session is not missed because the browser first landed on the alias domain. |
| D2.14 | Signed in via Import, press Import again: the card re-verifies and stays signed in — no hang, no duplicate sign-in, no standing "Imported. Verifying". | | | Used to no-op on an unchanged header (`setCookie` early return); `reverifyStoredCredential()` forces a fresh exchange, the in-flight guard keeps it to one. |
| D2.15 | From a signed-out store (D2.9), press Import, let it fail, press **Sign in with Google** and cancel, press Import again: each attempt shows the current verdict, no stale "Imported. Verifying" or stale error. | | | Sign-out resets the coordinator state; a failed verification converts the import wait into a named error. |

### MT-001-D3 — Encrypted playback and the local decrypt (T0317)

Each layer under this gesture is verified in code and against the live server, but the
gesture needs a signed-in account and a screen. ctest proves nothing here.

| ID | Step | Pass | Fail | Notes |
| --- | --- | --- | --- | --- |
| D3.1 | Signed in, Play a clip whose media is `m4a-opus`/`progressive` (every synced clip): it downloads, the saved file is `.m4a`, audio starts. | | | The captured form is ciphertext until the content key arrives. |
| D3.2 | Play a clip Suno marks as locked for its download product (most library clips): it still plays, and the log has one `SunoDownloader: clip … is locked in Suno's download product` line while the transfer proceeds. | | | The T0317 regression guard: the lock is reported, never enforced. |
| D3.3 | Open the saved file outside the app (`afplay <file>` / `afinfo <file>`): it plays and reports Opus 48 kHz stereo. | | | macOS AudioToolbox reads Opus-in-MP4; a player that refuses it is a separate, named limitation. |
| D3.4 | Press Play on the same clip again within the hour (file kept or deleted — both valid): no second license request, the log says `reusing the content key`. | | | `CONTENT_KEY_CACHE_TIME` parity with the site: one `/api/mango/rights` call per clip per hour. |
| D3.5 | Read the log: no cookie, no bearer, no complete media URL. | | | Neither downloader nor queue logs a URL, and the rights response is never logged. A host or path here is a new leak. |
| D3.6 | Play a clip whose media this client will not fetch, or let the server refuse one (403/401): Library shows the refusal sentence and the card does not sit on "Saving". | | | Fail-closed paths: `noUsableMediaMessage`, `clipSaveRefused`, `finalizeFailed`. |

### MT-001-D4 — Library playback, global transport, visualizer tap

Added with T0319/T0321/T0322. The PCM path and the play gesture have headless tests, but
"the canvas moves" and "the bar is where I expect it" are screen facts.

| ID | Step | Pass | Fail | Notes |
| --- | --- | --- | --- | --- |
| D4.1 | In Library, press ▶ on a clip already on disk: audio starts. | | | Before the fix the row was selected and loaded but never played: `jumpTo()` selects only. |
| D4.2 | Set `[suno] download_format = "wav"` (Settings → Suno) and press Play: it plays. | | | A WAV preference refuses a *save*, never a play; `downloadAndPlay` used to discard that refusal silently. |
| D4.3 | Start a track from Listen, then navigate Library, Explore, Notifications, Video: the transport bar stays visible and pause/next/prev/seek/volume act on the playing track. | | | The bar is shell chrome now; the Listen copy was removed, not duplicated. |
| D4.4 | With a track playing, open Video: the projectM canvas reacts to the music. The log has `VisualizerAudioTap: the media backend delivers no audio buffers` and `VisualizerRenderer: audio is reaching projectM`, and no `600 frames rendered with no PCM`. | | | `QAudioBufferOutput` is FFmpeg-backend-only; this Qt ships only the darwin plugin. A zero-buffer measurement is on the board (T0322). |
| D4.5 | Add two tracks to the queue, quit, relaunch: the queue is restored and the log has no `Path traversal blocked`. | | | Regression guard for the guard: absolute entries outside the playlist's own directory are legitimate. |
| D4.6 | Start recording while a track plays, stop after a few seconds, play the file: the recorded audio is present and matches what was heard. | | | The tap pushes to both queues, so the recorder does not need the player's buffer output. |

### MT-001-E — Settings persistence

| ID | Step | Pass | Fail | Notes |
| --- | --- | --- | --- | --- |
| E1 | In `Settings > Visualizer`, set `FPS Limit` to a disposable non-default value. | | | |
| E2 | Close Settings, then close the main window. | | | |
| E3 | Relaunch; the FPS value was saved. | | | |
| E4 | Debounce also persists: change the value, wait ~2 s without another change, kill the process from the terminal. The value is already on disk — auto-save is not close-gated. | | | |

### MT-001-G — Themes and colour

**Evidence so far (2026-10-15, not a human pass).** G1–G4 have partial evidence: the binary
ran with `--theme gruvbox` and a screen capture showed gruvbox's warm ground, cream text and
`#83A598` accent across the window, so CLI → session override → engine → pixels works.
`config.toml`'s md5 was unchanged across that launch (the T0192 guarantee), and
`TestQmlStartup::settingsWindowOpensOnNavigate` passes, so the panel, picker and its
`Popup` instantiate. **Everything from G5 down is untested by anyone or anything.** No
screenshot exists of the picker open, the theme selector, or a colour being dragged, and
the four palettes were contrast-*measured*, never seen.

A headless run is not evidence for anything here: `PASS` must come from a person looking at
the window.

| ID | Step | Pass | Fail | Notes |
| --- | --- | --- | --- | --- |
| G1 | `Settings > Appearance` lists four themes in the dropdown. | | | |
| G2 | Select **Gruvbox** without Apply: the **whole window** changes — rail, transport, status bar, buttons, borders, and the focused control's glow. | | | |
| G3 | Select **Nord**, then **ChadVis Dark**, then **Material**: each repaints completely, no token left over (watch borders, hover states, sidebar selected fill). | | | |
| G4 | Same for **Material → Gruvbox**: glass borders and focus glow follow the accent. | | | They used to be hardcoded cyan, which made a colour change look half-applied. |
| G5 | Press **Apply**, close Settings, relaunch: the window opens on the applied theme. | | | |
| G6 | Select Gruvbox, do **not** Apply, select **ChadVis Dark**, then close Settings with the window button: the persisted theme is unchanged — a preview is not a choice. | | | |
| G7 | Click the **Accent** swatch: a picker opens with a saturation/value field, hue strip, and alpha strip over a checkerboard. | | | |
| G8 | Drag in the SV field and hue strip: the window previews live. Drag alpha to about half: the strip shows through the checkerboard and the window becomes translucent. | | | |
| G9 | Press **Cancel**: the colour returns to its pre-drag value. | | | Cancel is why colour edits need no Apply button. |
| G10 | Pick a colour and **Done**: the dropdown reads **Custom**, and the hex field beside the swatch shows the value. | | | |
| G11 | Type `#FFAA00` into the Accent field, Enter: the window updates and the field shows a normalised `#FFAA00FF`. | | | |
| G12 | Type `#12345` (invalid length), Enter: the field snaps back to the previous valid value instead of an undefined colour. | | | |
| G13 | Under **Gruvbox**, pick a new accent: gruvbox's text colours and borders stay, only the accent family changes. | | | |
| G14 | `config.toml`: `theme` is `custom`, and `accent_color` / `visualizer_background` hold the picked values as `#RRGGBBAA`. | | | |
| G15 | Relaunch: the window opens on the custom theme. | | | The exact regression that produced the uniform transparent-blue window on 12 Oct. |
| G16 | `Settings > Appearance > Reset to Default`, **Apply**: the window returns to Material and `config.toml` says `theme = 'material'`. | | | |
| G17 | Launch once with `--theme nord`: the window opens on Nord. Quit and relaunch **without** the flag: the previously saved theme, not Nord. | | | |
| G18 | Set an unknown id by hand (`theme = 'dracula'`), launch: the app starts on a valid theme, logs the fallback, and **leaves `dracula` in the file**. | | | |
| G19 | Read every secondary and disabled label and the status bar against its background: nothing unreadable grey-on-grey. | | | `textDisabled` shipped at 1.95–2.77:1 on the old theme; the four palettes are new guesses — T0191 tracks the measurement. |
| G20 | Resize from ~400 px to full width: the nav rail collapses and expands, and every threshold crossing re-reads the theme instead of reverting to built-in defaults. | | | |

### MT-001-F — Process output

| ID | Step | Pass | Fail | Notes |
| --- | --- | --- | --- | --- |
| F1 | The app exits without a crash or hang. | | | |
| F2 | No QML binding, `WindowContainer`, or OpenGL-context error during navigation. | | | |
| F3 | No QML warning naming a property or theme token that does not exist. | | | |

## macOS credential note

macOS builds use Security.framework when available. `CredentialStore::load()` sets
`kSecUseAuthenticationUIFail`, so an ACL dialog is not part of the intended startup path.
If a smoke run stalls before QML, check that the binary has the current non-interactive
keychain code and whether the login keychain is locked. With no stored credential, startup
continues disconnected.

## Expected results

Library is the default surface with all seven destinations; Settings is a separate paged,
application-modal window; browser sign-in does not bypass the desktop-callback gate; the
credential field is a cookie header, not a bare token; the projectM surface survives
navigation; closing the main window persists config-backed `SettingsBridge` values.

## Report format

```text
MT-001 Result: [PASS/FAIL]
Failing items: [IDs, or none]
Date: [date]
Configuration used: [default/disposable profile]
GPU/driver: [what the OpenGL implementation reported]
Notes: [any observations]
```

Only a `PASS` with an empty failing-item list and a recorded GPU/driver counts. An untested
item is a `FAIL`: an unchecked box is not a green build.
