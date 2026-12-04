# Using ChadVis

ChadVis is a Suno-first desktop client with a separate projectM video workspace. The main window opens on Library and keeps a navigation rail for Library, Explore, Notifications, Create, Listen, Video, and Settings.

## Main Window

### Library

The default landing surface for the Suno collection:

- A searchable clip grid backed by `SunoBridge`.
- Refresh and cursor-based loading for additional pages.
- Clip details with artwork, model, style, prompt, lyrics, and a media-backed play/download action. Captured playable media is preferred; forbidden sentinels and guessed CDN URLs are never used.

With no Suno session the empty state directs you to Settings; refresh requests the library again once credentials are supplied.

### Explore and Notifications

Explore reads the captured `POST /api/unified/explore` feed and shows its feed labels and clip entries without constructing media URLs. Notifications reads the captured notification envelope, shows the unread badge, and offers the captured mark-all-read operation. Both fail closed without an authenticated session.

### Create

Create holds the runtime model-catalog generation form, the captured `.m4a` upload flow, and the local Create controls. Generation is intentionally disabled until the captured CAPTCHA token request and the durable queued/processing/failed contract are implemented. The former B-Side Chat tab is unavailable because its Modal/Orpheus routes remain `[LEAD]`.

### Listen

Listen is the playback surface: current-track summary, queue, and lyrics panel. **The transport bar is global** — it docks below every view, so a track started from Library, Explore or Notifications can be paused, skipped, seeked, muted or stopped without returning to Listen. It shows title and artist with elapsed and total time, its controls are disabled while the queue is empty, and volume plus **open audio file…** stay available with nothing playing.

The projectM canvas is not part of Listen; it lives in Video.

### Video

Video hosts the native projectM surface. The side dock has three tool tabs:

- **FX**: text overlays managed by `OverlayBridge`.
- **Presets**: projectM preset search, selection, favorites, blacklist, ratings, and random selection through `PresetBridge`.
- **Record**: recording output selection, start/stop, and live recorder statistics through `RecordingBridge`.

Karaoke is composed into this view: when `Settings > Karaoke` enables it, `KaraokeMaster` draws the synchronized metadata and lyrics from `LyricsBridge` over the Video surface.

The Video view stays alive while the main window is open — navigating away only hides it, avoiding teardown and recreation of the native visualizer window and its OpenGL context.

## Settings Window

Settings opens a separate application-modal window. Its page rail contains Account, Audio, Visualizer, Recording, Karaoke, Appearance, Performance, Shortcuts, and Profiles.

### Appearance — themes and colours

The two halves behave differently on purpose.

**Theme** is a whole colour set. Picking Material, ChadVis Dark, Gruvbox or Nord **previews live** across the entire window; nothing is saved until **Apply**, so picking another theme replaces the preview. **Reset to Default** previews the default theme and also waits for Apply.

**Accent** and **Background** are yours. Click a swatch for the picker — a saturation/value field, a hue strip, and an alpha strip over a checkerboard — or type a hex value. Either applies and saves immediately; the picker's own Cancel means a colour change is committed only once you finish dragging.

Using either picker switches the theme to **Custom**: your accent and background, with the rest of the palette derived from them, inherited from the theme you were on (changing the accent under Gruvbox keeps Gruvbox's text colours).

`--theme` on the command line applies a theme for that launch only; it does not change what is saved.

Configuration-backed `SettingsBridge` values save after two seconds of inactivity. The Save action writes immediately, the window's close action saves again, and closing the main window also calls `SettingsBridge.save()`.

## Suno Account and Sign-In

Open `Settings > Account`.

**Already signed in to suno.com in a browser?** Press **Already signed in? Import the session**. ChadVis reads the Suno session cookies out of that browser's own cookie store and installs them — no copy-paste, no developer tools. macOS asks once per browser for permission to read that browser's "Safe Storage" keychain item. Browsers are read in this order: Brave, Chrome, Chromium, Edge, Vivaldi — the first with a Suno session wins.

**Not signed in yet?** Press **Sign in with Google**, complete the sign-in in the browser that opens on Suno's page, come back and press the import button. ChadVis cannot receive the sign-in itself: Suno's OAuth (Clerk) completes on `auth.suno.com` and never sends a code to a local address — a property of the captured flow, not a limitation of this app.

The manual path covers everything else:

1. Expand `▾ Paste session cookie header instead`.
2. Paste the **complete `Cookie:` request header** — copied from a signed-in browser's request to `auth.suno.com/v1/client` — into **Complete Cookie request header**.
3. Return to Library and refresh, or perform another authenticated action, so `SunoClient` reloads the stored credential.

A lone session JWT is **not** enough: the `__client…` cookies are what authenticate the Studio session, and supplying only a bearer/session JWT yields a non-working session (the Account page shows the cookie-header hint when the pasted value contains no `=`). Extra cookies are ignored.

`SettingsBridge` sends the value to `CredentialStore`, which stores it in the OS keychain — never in `config.toml` or logs. The import path stores through the same `CredentialStore` and reads **only** `suno.com` cookies, of those only the Clerk `__client`/`__session` family. When the session becomes valid, the Account page and main-window account chip show the user name, plan, and credit balance from `SunoAccountManager`.

## Command Line

Two flags produce a report and exit without opening the window:

| Flag | What it does |
| :--- | :--- |
| `--dump-config` | Prints the effective configuration (built-in defaults, TOML file, then command-line overrides) to the terminal. |
| `--diagnostics <path>` | Writes a **sanitized diagnostics report** to the path you choose, then exits. Nothing is uploaded. |

The diagnostics report is deliberately small: only an allowlisted set of facts about the build and Qt runtime — application version, Qt version, operating system, CPU architecture, compiler, and whether the optional `libavfilter` and libavutil-AES features were compiled in. It never reads `config.toml`, the credential store, your Suno account, your library, clip ids, media URLs, environment variables, or file paths, so it is safe to attach to a support request. The path is used only as the output destination and does not appear in the report. A missing destination directory is reported as an error rather than created or silently ignored.

Other command-line options (theme, audio device, visualizer size) apply for that launch only; see [CONFIG.md](CONFIG.md).

## Shell Keyboard Controls

Seven bindings come from `config/default.toml` and are read through `SettingsBridge`. Two are hardcoded in QML and not configurable.

| Action | Default key | Source |
| :--- | :--- | :--- |
| Play/pause | `Space` | `keyboard.play_pause` |
| Next track | `N` | `keyboard.next_track` |
| Previous track | `P` | `keyboard.prev_track` |
| Start/stop recording and reveal Video | `R` | `keyboard.toggle_record` |
| Reveal Video — fullscreen action not wired yet | `F` | `keyboard.toggle_fullscreen` |
| Next projectM preset and reveal Video | `Right` | `keyboard.next_preset` |
| Previous projectM preset and reveal Video | `Left` | `keyboard.prev_preset` |
| Expand/collapse the navigation rail | `M` | Hardcoded in `src/qml/main.qml` |
| Close the Settings window | `Esc` | Hardcoded in `src/qml/SettingsWindow.qml` |

Review the configured values in `Settings > Shortcuts`. `F` is bound but still a QML placeholder: it reveals the Video surface and logs a TODO instead of toggling fullscreen, so treat it as reserved. `M` and `Esc` have no `config.toml` key and cannot be remapped there.
