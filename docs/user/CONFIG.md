# ⚙️ Pro-Tier Tweakage: Configuration Reference

All settings live in one TOML file, `config.toml`, resolved per platform (see [File Location](#-file-location)).

This page is rebuilt from [`config/default.toml`](../../config/default.toml), [`src/core/ConfigData.hpp`](../../src/core/ConfigData.hpp) and [`src/core/ConfigParsers.cpp`](../../src/core/ConfigParsers.cpp). If they disagree, the source wins and this page is the bug.

---

## 📍 File Location

`QStandardPaths::GenericConfigLocation` plus `chadvis-projectm-qt` (`src/util/FileUtils.cpp:107-110`):

| Platform | Resolved path |
| :--- | :--- |
| Linux | `~/.config/chadvis-projectm-qt/config.toml` (honors `XDG_CONFIG_HOME`) |
| macOS | `~/Library/Preferences/chadvis-projectm-qt/config.toml` |
| Windows | `%APPDATA%\chadvis-projectm-qt\config.toml` |

The `Generic*` variants are used deliberately: they derive from the environment (`$HOME`/`XDG_*`, `%APPDATA%`) without consulting the application name, so they resolve before `QCoreApplication` exists.

**First run** (`ConfigLoader::loadDefault`, `src/core/ConfigLoader.cpp:163-231`): the directory is created, the file is written with live defaults, and two paths are resolved from placeholders:

- `visualizer.preset_path` → first existing system preset directory, else `<dataDir>/presets`
- `recording.output_directory` → `<dataDir>/recordings`

On Linux a packaged install copies `/usr/share/chadvis-projectm-qt/config/default.toml` as the template instead (`cmake/Install.cmake:4`).

---

## 📂 Section Map

Eleven tables ship in `config/default.toml`: `[general]`, `[audio]`, `[keyboard]`, `[ui]`, `[visualizer]`, `[overlay]`, `[recording]` with its two nested encoder tables, `[karaoke]`, `[suno]`. Every one is parsed and serialized.

| Section | Keys | What it drives |
| :--- | :--- | :--- |
| `[general]` | 1 | Logging verbosity |
| `[audio]` | 3 | Output device, buffer size, sample rate |
| `[visualizer]` | 15 | projectM surface, beat reactivity, preset rotation |
| `[recording]` | 8 | Recorder enablement, container, output directory |
| `[recording.video]` | 9 | Video encoder settings (nested) |
| `[recording.audio]` | 4 | Audio encoder settings (nested) |
| `[overlay]` | 2 | Text overlay switch plus the element array |
| `[ui]` | 9 | Theme, panel visibility, sidebar geometry |
| `[keyboard]` | 7 | Global key bindings |
| `[suno]` | 8 written, 10 read | Device identity, download preferences, plus two parse-only legacy secret slots |
| `[karaoke]` | 8 | Lyric overlay typography and colors |

- Keys are strictly **snake_case**. A camelCase key is not an alias: it is silently ignored and you get the default.
- Colors are parsed by `Color::parseHexColor` (`src/util/Color.hpp:99`) as `#RRGGBB` (alpha forced opaque) or `#RRGGBBAA`; `Color::fromHex` is a compatibility shim. The app always writes the 8-digit form.
- Paths starting with `~/` expand against `QDir::homePath()`, so `USERPROFILE` works on Windows (`src/core/ConfigParsers.cpp:66-77`).

---

## 🔧 Per-Key Reference

### `[general]`

| Key | Type | Default | Meaning |
| :--- | :--- | :--- | :--- |
| `debug` | bool | `false` | Verbose logging |

Read by `ConfigLoader::load` (`src/core/ConfigLoader.cpp:115-127`) with a null-safe lookup, so a missing key reads as `false`. The key can be deleted freely.

### `[audio]`

| Key | Type | Default | Meaning |
| :--- | :--- | :--- | :--- |
| `device` | string | `'default'` | Output device identifier passed to the multimedia backend |
| `buffer_size` | integer | `2048` | Conversion window in samples (see note) |
| `sample_rate` | integer | `44100` | Requested output rate in Hz (see note) |

Qt 6 removed `QAudioOutput::setBufferSize`, so `buffer_size` has no device-level home: it sizes the engine's own sample-conversion window, and the engine clamps it to 4096–16384 via `pcm::conversionWindow` (`src/audio/PcmFormat.hpp:43,49`). `sample_rate` is only requested; what the sink delivers is read at runtime and shown in the audio settings page.

### `[keyboard]`

| Key | Type | Default | Meaning |
| :--- | :--- | :--- | :--- |
| `play_pause` | string | `'Space'` | Toggle playback |
| `next_track` | string | `'N'` | Next playlist item |
| `prev_track` | string | `'P'` | Previous playlist item |
| `toggle_record` | string | `'R'` | Start/stop recording |
| `toggle_fullscreen` | string | `'F'` | Toggle fullscreen |
| `next_preset` | string | `'Right'` | Next projectM preset |
| `prev_preset` | string | `'Left'` | Previous projectM preset |

Exposed read-only to the UI (notify signals, no setters in `SettingsBridge`), so these are hand-edited keys.

### `[ui]`

| Key | Type | Default | Meaning |
| :--- | :--- | :--- | :--- |
| `theme` | string | `'material'` | Active theme id: `material`, `chadvis-dark`, `gruvbox`, `nord`, or `custom`. See [Themes](#themes) |
| `show_playlist` | bool | `true` | Playlist panel visible |
| `show_presets` | bool | `true` | Preset panel visible |
| `show_debug_panel` | bool | `false` | Debug panel visible |
| `visualizer_background` | color | `'#000000FF'` | **UI** background colour despite the key name — it maps to `UIConfig::backgroundColor`; the visualizer canvas does not read it |
| `accent_color` | color | `'#00FF88FF'` | Accent colour |
| `expanded_panel` | string | `'playback'` | Which sidebar accordion panel is open |
| `sidebar_width` | integer | `280` | Sidebar width in px, clamped to 200–400 |
| `drawer_open` | bool | `false` | Drawer state for narrow layouts |

#### Themes

`[ui] theme` names a whole colour set, not a single value. Only Settings → Appearance writes it.

| Id | Look |
| :--- | :--- |
| `material` | Material 3 dark — purple accent, neutral greys. **Default for a new install.** |
| `chadvis-dark` | The original ChadVis look — green accent on black. |
| `gruvbox` | Warm retro palette, muted blue accent. |
| `nord` | Cool arctic palette, frost blue accent. |
| `custom` | **Not a file, not directly selectable.** Means the accent and background in `accent_color` / `visualizer_background` are yours and everything else is derived. Picking a colour sets this. |

An unrecognised id does not blank the window and is not rewritten: the app falls back to the default for that run, logs it, and leaves the stored value so the theme loads again next launch. Legacy `dark` maps to `chadvis-dark`.

`--theme <id>` applies a theme for that session only and never writes `[ui] theme`. `accent_color` and `visualizer_background` exist because a `custom` theme needs them; they are kept in sync by the active theme, so hand-editing them while a built-in theme is selected is undone on the next launch.

### `[visualizer]`

| Key | Type | Default | Meaning |
| :--- | :--- | :--- | :--- |
| `width` | integer | `1920` | Render width, clamped 160–7680 |
| `height` | integer | `1080` | Render height, clamped 120–4320 |
| `fps` | integer | `60` | Frame rate cap, clamped 10–240 |
| `beat_sensitivity` | float | `1.0` | Beat reactivity multiplier, clamped 0.1–10.0 |
| `preset_duration` | integer | `30` | Seconds per preset |
| `smooth_preset_duration` | integer | `5` | Blend seconds between presets, clamped 0–30 |
| `hard_cut_sensitivity` | float | `1.0` | Hard-cut detection sensitivity, clamped 0.1–10.0 |
| `aspect_correction` | bool | `true` | Aspect-ratio correction |
| `shuffle_presets` | bool | `true` | Randomize preset order |
| `force_preset` | string | `''` | Pin a specific preset name; empty means no pin |
| `use_default_preset` | bool | `false` | Start from projectM's default preset |
| `mesh_x` | integer | `32` | Mesh grid width, clamped 8–512 |
| `mesh_y` | integer | `24` | Mesh grid height, clamped 8–512 |
| `preset_path` | path | `''` | Preset directory. Empty means auto-detect |
| `texture_paths` | array of strings | `[]` | Extra texture search paths |

`preset_path` ships empty on purpose: an absent key or `''` both mean "auto-detect" through `file::presetsDir()` (`src/util/FileUtils.cpp`, called from `src/core/ConfigParsers.cpp`); only a non-empty path is used literally. Auto-detect probes, in order:

1. `/usr/share/projectM/presets`
2. `/usr/local/share/projectM/presets`
3. `/opt/homebrew/share/projectM/presets`
4. `%LOCALAPPDATA%\projectM\presets` (Windows only)
5. `/usr/share/projectm-presets`
6. **the preset pack this build fetched** — projectM "cream of the crop", ~9,800 `.milk` presets in category folders. A dev build reads `build-*/_deps/presets-cream-of-the-crop-master`; an installed app carries it in the macOS `.app` (`Contents/Resources/presets`) or `share/chadvis-projectm-qt/presets` elsewhere. See [Dependencies](../dev/DEPENDENCIES.md#the-preset-pack).
7. `<dataDir>/presets` — only when it already contains a preset file, so an empty drop folder cannot shadow the bundled pack. Also the final fallback.

`CHADVIS_PRESET_DIR=/path/to/presets` overrides every probe. Settings → Visualizer → **Preset Library** shows the folder in use and offers *Choose…* (saved as `preset_path`) and *Rescan*.

The pack comes from the build, not this repository: a configure with no network leaves it empty, warns, and the visualizer then shows only projectM's idle preset. Disable the fetch with `-DCHADVIS_BUNDLE_PRESETS=OFF`.

A save keeps that emptiness: the serializer compares the live `preset_path` with `file::presetsDir()` and writes `''` when they agree, so a config is not pinned to this machine or home directory. Only a path you chose yourself is written, and it is written portable (`T0070`).

#### Paths are written relative to your home

Every path-typed key — `visualizer.preset_path`, `visualizer.texture_paths`, `recording.output_directory`, `[suno] download_path`, `[suno] debug_lyrics_file` — is stored as `~/...` when under your home directory and absolute otherwise. The parser expands `~` on load (`src/core/ConfigParsers.cpp`, `expandPath` / `portablePath`), so the round trip is lossless and the file survives being copied. A path outside `$HOME` has no portable spelling and stays absolute.

### `[recording]`

| Key | Type | Default | Meaning |
| :--- | :--- | :--- | :--- |
| `enabled` | bool | `true` | Master recorder enable |
| `auto_record` | bool | `false` | Start recording automatically |
| `record_entire_song` | bool | `false` | Keep recording past the track end |
| `restart_track_on_record` | bool | `false` | Restart the track when recording starts |
| `stop_at_track_end` | bool | `false` | Stop exactly at track end |
| `default_filename` | string | `'chadvis-projectm-qt_{date}_{time}'` | Filename template; `{date}` and `{time}` are substituted |
| `container` | string | `'mp4'` | Output container |
| `quantum_frames` | integer | `8` | Frames one render job gets per interleave turn, clamped 1–32 (see note) |
| `output_directory` | path | `'<dataDir>/recordings'` | Single default (T0210): parser fallback and first-run resolution agree; the template declares it empty, which means this default |

`quantum_frames`: `1` is the live-visualizer value and `8` the render default; the upper bound is cancel latency (one second of frames at the measured 31.4 ms/frame). **Parsed and round-tripped but not yet consumed** — `RenderExecutor` takes it only through `setConfig()`, which nothing in production calls; injecting it at construction is T0402(b), blocked on T0397.

### `[recording.video]` (nested)

| Key | Type | Default | Meaning |
| :--- | :--- | :--- | :--- |
| `codec` | string | `'libx264'` | FFmpeg video encoder |
| `crf` | integer | `18` | Constant rate factor, clamped 0–51 |
| `preset` | string | `'medium'` | x264/x265 speed preset |
| `pixel_format` | string | `'yuv420p'` | Pixel format |
| `width` | integer | `1920` | Clamped 160–7680, then rounded up to an even number |
| `height` | integer | `1080` | Clamped 120–4320, then rounded up to an even number |
| `fps` | integer | `60` | Clamped 10–120 |
| `gop_size` | integer | `0` | Keyframe interval. `0` means "let the encoder choose" — the muxer substitutes `fps * 2`. Values above 600 are pulled back to `0`; `0` itself must survive untouched |
| `b_frames` | integer | `0` | B-frames allowed in the output, capped at 16. `0` disables them, which is what both codecs this project uses report regardless |

### `[recording.audio]` (nested)

| Key | Type | Default | Meaning |
| :--- | :--- | :--- | :--- |
| `codec` | string | `'aac'` | FFmpeg audio encoder |
| `bitrate` | integer | `320` | kbit/s, clamped 64–640 |
| `sample_rate` | integer | `48000` | **The encoder's output rate**, clamped 8000–192000. Not the source file's rate and not `[audio] sample_rate` |
| `channels` | integer | `2` | **The encoder's output channel count**, clamped 1–2. Structural, not taste: an `AudioFrame` is stereo-only, so a wider stream could not reach a consumer intact |

Video codec and CRF live inside `[recording.video]`, not at the top of `[recording]`; the parser only looks at `recording.video` / `recording.audio` (`src/core/ConfigParsers.cpp:294-337`). `gop_size`, `b_frames`, `sample_rate` and `channels` are real TOML keys in both the parse and serialize tables and in the shipped template.

Why it matters: `ConfigParsers::serialize` rebuilds the whole root table from the structs, so **anything absent from a field table does not survive a save** — the failure is silent and indistinguishable from a default that round-tripped.

### `[overlay]`

| Key | Type | Default | Meaning |
| :--- | :--- | :--- | :--- |
| `enabled` | bool | `true` | Read on load and round-tripped, but **no consumer reads it** — the visualizer renders overlays from its own sources, so `false` hides nothing |
| `elements` | array of tables | 2 elements in the template | Overlay text elements |

Per-element keys:

| Key | Type | Default | Meaning |
| :--- | :--- | :--- | :--- |
| `id` | string | `'element'` | Element identifier |
| `text` | string | `''` | Display text; supports `{artist}` / `{title}` placeholders |
| `anchor` | string | `'left'` | `left`, `center`, or `right` |
| `font_size` | integer | `32` | Font size |
| `color` | color | `'#FFFFFF'` | Text color |
| `opacity` | float | `1.0` | Opacity 0.0–1.0 |
| `animation` | string | `'none'` | Animation name (see caveat) |
| `animation_speed` | float | `1.0` | Animation rate multiplier |
| `visible` | bool | `true` | Element visibility |
| `position.x` | float | `0.5` | Normalized horizontal position |
| `position.y` | float | `0.5` | Normalized vertical position |

Omitting the whole `[overlay.elements.position]` sub-table leaves the position at `{0.5, 0.5}`. Supplying it but omitting `x` or `y` falls back to `0.0` for the missing component, because `Vec2` defaults to `{0, 0}` (`src/util/Types.hpp:56-63`). That asymmetry is real.

Two caveats:

- `animation` is a string, but the QML overlay renderer selects animations by **numeric index** (`src/qml_bridge/OverlayBridge.cpp:57`, `src/qml/components/VisualizerOverlay.qml:59-88`), so the string does not drive rendering.
- UI overlay edits are **not** saved to `config.toml`: `OverlayBridge` persists to `overlays.json` under `QStandardPaths::AppConfigLocation` (`src/qml_bridge/OverlayBridge.cpp:130-135`). `[overlay.elements]` is the startup seed.

### `[karaoke]`

Parsed, serialized, and shipped in full in `config/default.toml`.

| Key | Type | Default | Meaning |
| :--- | :--- | :--- | :--- |
| `enabled` | bool | `true` | Karaoke lyric overlay enable |
| `font_family` | string | `'Arial'` | Font family |
| `font_size` | integer | `32` | Font size |
| `bold` | bool | `true` | Bold text |
| `y_position` | float | `0.5` | Vertical position, 0.0–1.0 |
| `active_color` | color | `'#FFFF00FF'` | Color of the sung word |
| `inactive_color` | color | `'#FFFFFFFF'` | Color of upcoming words |
| `shadow_color` | color | `'#000000FF'` | Text shadow color |

### `[suno]`

| Key | Type | Default | Meaning |
| :--- | :--- | :--- | :--- |
| `device_id` | string | `''` | Non-secret install identity sent as the `Device-Id` header. A UUID is generated and persisted on first use if empty (`src/ui/controllers/SunoController.cpp:31-41`) |
| `download_path` | path | `''` | Download directory, consumed by `SunoDownloader` |
| `download_format` | string | `'mp3'` | `mp3` or `wav`; anything else falls back to `mp3` |
| `auto_download` | bool | `false` | Download automatically |
| `save_lyrics` | bool | `true` | Write lyrics alongside downloads |
| `embed_metadata` | bool | `true` | Embed tags in downloaded files |
| `debug_lyrics` | bool | `false` | Dump lyrics to `debug_lyrics_file` |
| `debug_lyrics_file` | path | `''` | Target path for the lyrics dump |
| `token` | string | *not written* | **Legacy secret, parse-only** — the serializer cannot emit it |
| `cookie` | string | *not written* | **Legacy secret, parse-only** — the serializer cannot emit it |

The eight normal keys are parsed, serialized, honored, and present in the template. `download_path` is also settable in Settings and from `--suno-download-path`.

---

## 🔐 Legacy and Migration-Only Fields

`token` and `cookie` exist only so a pre-keychain config can be upgraded in place, and they are **read-only by construction**: `ConfigParsers` keeps them in a separate table, `CHADVIS_SUNO_LEGACY_SECRET_FIELDS`, which `parseSuno` expands and `serialize` does not — so `Config::save()` cannot write a raw `__client=…` cookie to disk even if a caller asks it to (`src/core/ConfigParsers.cpp:186-203`, `:532-538`).

On startup `SunoClient` reads a non-empty value from either key — `cookie` wins if both are set (`src/suno/SunoClient.cpp:348-352`) — and migrates it into the OS credential store (`:125-136`). Current credentials live there, not in this file.

Because `serialize()` rebuilds the whole document, the **first settings save after the upgrade deletes both keys** whether or not the migration succeeded; `parseSuno` logs a warning when it finds one, so the removal is never silent (`src/core/ConfigParsers.cpp:414-418`). Two outcomes:

- **Migration succeeded** — the credential is in the store, the keys disappear, nothing else happens.
- **Migration failed** (no keychain backend, i.e. every platform but macOS) — the credential stays in memory for that session only and does not survive a restart, so expect to paste it again after quitting. The app logs this explicitly (`src/suno/SunoClient.cpp:138-154`).

Do not hand-edit these keys expecting them to authenticate anything. The credential is a `token_type: "refresh"` Clerk cookie with `Max-Age=31536000` — a one-year secret — which is why it does not belong in a world-readable file. `download_path` is a normal setting: not migrated, not blanked, not secret.

---

## ✅ Recorder Settings Round-Trip

`[recording.video]` and `[recording.audio]` survive a save/load cycle. The nested form is the only supported and only written form.

The serializer shadows the name `out` per group because the `VC_SER_*` macros expand to `out.insert(...)`; each group fills its own `out`, inserts it as a nested `video` / `audio` table, then the plain `[recording]` fields are flattened into the same parent (`src/core/ConfigParsers.cpp:462-493`):

```toml
[recording]
auto_record = false
container = 'mp4'
default_filename = 'chadvis-projectm-qt_{date}_{time}'
enabled = true
output_directory = '~/Videos/ChadVis'
record_entire_song = false
restart_track_on_record = false
stop_at_track_end = false

    [recording.audio]
    bitrate = 320
    channels = 2
    codec = 'aac'
    sample_rate = 48000

    [recording.video]
    b_frames = 0
    codec = 'libx264'
    crf = 18
    fps = 60
    gop_size = 0
    height = 1080
    pixel_format = 'yuv420p'
    preset = 'medium'
    width = 1920
```

This shape was once a live data-loss bug: sub-tables built in locals named `videoOut`/`audioOut` were emitted empty while encoder keys were flattened into `[recording]`, where `video.codec` and `audio.codec` collided and toml++ kept the first — no encoder setting survived a save. The same class of bug later cost `gop_size`, `b_frames`, `sample_rate` and `channels`. Both are pinned by `TestConfigLoader::roundTripPreservesEveryField`.

---

## ✅ Verify Your Config

The parser falls back to the compiled-in default for any key it cannot read, so a typo silently does nothing. Check your work:

1. **Restart the app.** Config is read once at startup; there is no live reload.
2. **Start from the log.** The loader logs `Config loaded from: <path>` and `Config saved to: <path>`; the second needs `debug = true` in `[general]`.
3. **Diff against the template.** A save rewrites the whole file, sorted, with the app's defaults. Compare with [`config/default.toml`](../../config/default.toml) and ask why an untouched key changed.
4. **Check for flattened recorder keys.** `crf` or `codec` directly under `[recording]` means a build from before the serializer fix, or a hand-edit.
5. **Beware the save on close.** `SettingsBridge.save()` runs on window close (`src/qml/main.qml:174`) and `Application` saves on shutdown (`src/core/Application.cpp:537`), so hand edits survive only if the app could write that form — or if you edit while it is not running.

---

## 🧪 Key Tweaks

- **`audio.buffer_size`** — low (512-1024) is snappy but can crackle; high (4096+) is smooth with slightly delayed beat reactivity. `2048` is the sweet spot.
- **`recording.video.codec`** — `h264_nvenc`/`hevc_nvenc` (NVIDIA), `h264_vaapi` (AMD/Intel), `libx264` (default, CPU). Hardware encoders only exist if your FFmpeg was built with them.
- **`visualizer.beat_sensitivity`** — above `1.0` hits harder and earlier, below it chills out. Clamped to 0.1–10.0, so `100` is a clamp, not a power-up.
- **`suno.download_path`** — honored, also a Settings field and a `--suno-download-path` flag.

---

## 🆘 Recovery

If the config is broken enough that the app won't launch, delete it; ChadVis regenerates a fresh one.

Malformed TOML is handled by load path:

- **Default path** (`loadDefault`): the parse error is returned as a `Result` (`src/core/ConfigLoader.cpp:30-33`); the app logs it and continues on in-memory defaults, so settings quietly reset. Read the log before assuming your tweaks worked.
- **Explicit `--config <file>`**: fatal. `Application::init` logs `Failed to load config` and returns the error (`src/core/Application.cpp:279-283`).
