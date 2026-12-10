# ChadVis Architecture

A Suno-first Qt Quick desktop client. Library, creation, playback, account and
settings are primary; projectM is hosted as a native video surface. This
describes the current tree, not the earlier visualizer-first shell.

## Process composition

`vc::Application` is the composition root and lifecycle coordinator, not an
implementation of playback, rendering, networking or QML. `Application::init()`:

1. Loads config, initializes logging.
2. Creates the `QGuiApplication`.
3. Creates and initializes `AudioEngine` and `VideoRecorder`.
4. In GUI mode, creates `PresetManager`, `VisualizerWindow`, `LyricsSync`,
   `SunoController`.
5. Creates one `QQmlApplicationEngine` and registers the C++ bridges.
6. Loads `src/qml/main.qml` from the Qt resource system.

`Application` owns those objects with `std::unique_ptr`. Injected dependencies
(`AudioEngine*`, `SunoClient*`, `AudioQueue*`) are non-owning. The destructor
resets in dependency order (`src/core/Application.cpp:59-70`): QML engine,
`VisualizerWindow`, `VideoRecorder`, `SunoController`, `LyricsSync`,
`PresetManager`, `AudioEngine`, `QGuiApplication`, then `Logger::shutdown()`.
Nothing relies on static destruction order.

The startup singleton is exposed through `vc::Application::instance()` and the
`APP` macro, but subsystem work stays in the audio, visualizer, recorder, lyrics
and Suno classes.

## QML shell

One `QQmlApplicationEngine`. `init()` loads only `src/qml/main.qml`;
`src/qml/SettingsWindow.qml` is declared inside that document and shares the
engine. There is no second C++ engine for Settings.

`main.qml` owns the `ApplicationWindow` and the persistent `NavRail` with seven
destinations (`src/qml/main.qml:33-41`): Library, Notifications, Explore, Create,
Listen, Video, Settings.

A content destination sets `activeView` and the shell shows that view. Settings
opens the application-modal `SettingsWindow`, which has its own page rail:
Account, Audio, Visualizer, Recording, Karaoke, Appearance, Performance,
Shortcuts, Profiles (`src/qml/SettingsWindow.qml:102-110`).

There are no per-view `Loader`s. All six content views — `LibraryView`,
`NotificationsView`, `DiscoverView`, `CreateView`, `ListenView`, `VideoView` —
are declared together under the single view host and switched with `visible`
and opacity (`src/qml/main.qml:304,316,331,346,358,372`). `VideoView`, not
`ListenView`, holds the native visualizer container and stays instantiated for
the process lifetime: unloading it would break the `WindowContainer` binding and
force the embedded `QWindow` and its OpenGL context to be recreated.

Both windows call `SettingsBridge.save()` while closing. Config-backed setters
are also debounced and saved after two seconds without another change.

## Native visualizer embedding

1. `Application` creates a `VisualizerWindow` (`QWindow` subclass).
2. `VisualizerBridge::setVisualizerEngine()` keeps a non-owning pointer to it.
3. `VisualizerBridge::visualizerWindow` exposes it to QML as `QWindow*`.
4. `VideoView` assigns it to a Qt Quick `WindowContainer`.

`VisualizerWindow` owns the `QOpenGLContext` and `VisualizerRenderer`. The
renderer pulls float PCM off the visualizer side of `AudioQueue`, hands it to the
projectM bridge, and projectM renders to the window's default framebuffer.
Engine path, off-screen target and preset discovery:
[../integration/PROJECTM.md](../integration/PROJECTM.md). This section is the
authority for window and GL-context ownership.

There is no `VisualizerItem` or other projectM `QQuickItem` in the tree. Do not
reintroduce that deleted path as a second rendering architecture.

## Audio, recording and network ownership

`AudioEngine` owns playback, the playlist and `AudioQueue`. The primary PCM tap
is `QAudioBufferOutput`; `AudioEngine::processAudioBuffer()` converts its buffers
and pushes them to the visualizer and recorder queues.

**The tap is conditional: `QAudioBufferOutput` is FFmpeg-backend-only.** Measured
here: a 1.2 s tone produced **zero** `audioBufferReceived` emissions with
`Available backends QList("darwin")` and a Qt multimedia build shipping
`libdarwinmediaplugin` and no `libffmpegmediaplugin`. Setting
`QT_MEDIA_BACKEND=ffmpeg` does not help — Qt logs the request and falls back.
`VisualizerAudioTap` is the fallback: with no buffer received, it decodes the
selected **local** file with the repo's FFmpeg decoder and pushes the same PCM
into the same queue. `QMediaPlayer` remains the only audio output and master
clock; the tap is not a second playback path. The first delivered buffer clears
it for the session, so a supporting backend pays nothing — and the queue stays
single-producer (see `INVARIANTS.md`).

`VideoRecorder` owns a `VideoRecorderThread` worker that consumes queued video
frames, drains the recorder audio queue, and encodes with FFmpeg off the
QML/render loop. `VisualizerRenderer` owns the GL-side capture resources; the
recorder owns encoding state and output.

`SunoClient` owns its `QNetworkAccessManager` and authenticated request queue,
dispatching at most one queued request per second. There is no separate Suno
network thread; Qt delivers replies through the event loop. `SunoController`
creates a separate `QNetworkAccessManager` for `SunoDownloader`/download-queue
work.

## Bridge registration and lifetime

`qml_bridge::registerBridges()` registers the singleton factories before
`main.qml` loads, then injects backend pointers. Registration need not construct
a singleton: factories stay lazy until first QML access.

`QmlSingletonBridge` makes ownership explicit:

- `CachedQmlParented` — one instance parented to the `QQmlEngine`
  (`SettingsBridge`, `PresetBridge`).
- `CachedUnparented` — one cached instance with no QObject parent (`SunoBridge`,
  which also holds non-owning backend pointers installed independently of QML
  construction).

**`Theme` is QML-only and stays that way.** `src/qml_bridge/ThemeBridge.{hpp,cpp}`
existed to expose accent/background with a `Config::save()` per write, registered
as `Theme`. It could never be: `styles/Theme.qml` already owns that name and the
full token set, so the C++ bridge would shadow it and leave `fontDisplay`,
`spacingXL`, the shadow scale and the rest undefined at runtime. It was compiled,
linked and unreachable (T0055), and has been **deleted, not repaired**.
`SettingsBridge`'s `accentColor`/`backgroundColor` fill that role; `Theme.applyAccent()`
and `Theme.applyBackground()` write through them and `main.qml`'s
`Component.onCompleted` restores them. Ordering is load-bearing: seeding from
`Theme.qml`'s own `onCompleted` fails, because a `qt_add_qml_module` singleton is
instantiated lazily and not ordered after `SettingsBridge`'s construction (T0047).

There is exactly **one owner of the theme**: `styles/Theme.qml` for tokens,
`SettingsBridge` for persisted values. A **theme is a definition, not a set of
loose colours** ([THEME-ENGINE-PLAN.md](THEME-ENGINE-PLAN.md), T0190).

A definition supplies the tokens it cares about as `#RRGGBBAA` strings in
`styles/ThemeDefinitions.qml`; unsupplied tokens are **derived** from `accent`
and `background` by `Theme.ramp()`, moving each channel a fraction toward the
opposite pole. One mechanism covers a named theme, a theme with three overrides,
and a user's own two colours; a fifth built-in is a data entry, not a code
change. Derivation is relative, not multiplicative, deliberately:
`Qt.lighter(black, 2)` is still black, so the old
`Qt.lighter(resolved, 1.05..1.35)` chain derived black from black five times and
flattened the UI to one shade.

`overrides` is **replaced wholesale, never mutated in place** — QML does not
reliably re-evaluate a binding that reads a member of a mutated `var`. Only
`Theme.applyThemeById()` assigns it; startup, the Settings selector, the colour
picker and reset all go through it. A second apply path is a bug: two paths are
how the palette drifts from the persisted config.

`accent_color` and `visualizer_background` stay in `config.toml` because a
`custom` theme needs them. Every key `ConfigParsers` writes lives in a
`CHADVIS_*_FIELDS` table; `serialize()` rebuilds the whole file, so an absent
field is silently dropped on the next save.

**`--theme` is session-only, structurally** (T0192): a `CONSTANT` QML property
mirroring a static set before the engine loads, absent from `ConfigParsers` and
`SettingsBridgeSettings.inc`. The old code called
`applyOverride(opts.theme, CONFIG.ui().theme, ...)`, which writes the live
`Config` and is persisted by the next save — invisible while the flag did
nothing, but every `--theme nord` launch would now overwrite the saved theme.

`SettingsBridgeSettings.inc` is an X-macro table included twice: once for
getters/setters, once for `resetToDefaults()` emits. A new property needs one
line there **plus three** in `SettingsBridge.hpp` (`Q_PROPERTY`, getter/setter,
signal); forgetting the emit-only redefinition compiles as a function definition
inside a function.

`SunoBridge` has a startup-order invariant. `registerBridges()` calls
`SunoBridge::setSunoController()` before `QQmlApplicationEngine::load()`, so the
static controller pointer is set while the singleton is unconstructed. First QML
access constructs `SunoBridge`, whose constructor wires the installed
controller. If the singleton already exists, `setSunoController()` must wire it.
Wiring therefore exists in both places; removing either leaves library,
authentication, account and error signals undelivered.

## Authentication

Google sign-in is a **system-browser flow, not an OAuth client** (T0181). Clerk
owns the exchange: `redirect_uri` is
`https://auth.suno.com/social/complete/google-oauth2/` and the authorization
`code` never leaves the browser↔Clerk boundary — no `127.0.0.1` address appears
anywhere in a 1379-entry HAR
([suno_api/LOGIN-CAPTURE-FINALIZATION.md](../suno_api/LOGIN-CAPTURE-FINALIZATION.md)).
This program has no client_id, no redirect_uri, no code to exchange.

What exists:

1. `AuthCoordinator::beginGoogleSignIn()` opens the system browser on Suno's
   sign-in page and reports whether the launch succeeded. No timeout, no state
   machine, no cancel — there is nothing to cancel.
2. The user completes Google login in the browser.
3. The credential returns through the **paste field** on Account settings
   ("Paste session cookie header instead") and is stored via `CredentialStore`
   (OS keychain on a secure backend).
4. `ClerkAuthClient::fetchBearer()` does `GET /v1/client` and reads
   `sessions[0].last_active_token.jwt`; `touch()` POSTs
   `/v1/client/sessions/{sid}/tokens` for the same JWT.

The loopback machinery (`LoopbackListener`, `OAuthLoginService`,
`OAuthTransaction`) is deleted — it bound a socket no request could reach and
its capture gate meant it failed 100% of the time. **Do not reintroduce it**
without a capture showing a `127.0.0.1` redirect_uri, which this one rules out.

Open question: automating step 3. A bookmarklet POSTing `document.cookie` to a
local listener would remove the paste, but `document.cookie` cannot read an
`HttpOnly` cookie and Clerk's `Set-Cookie` attributes were stripped from the
HAR. That is T0182, blocked on a capture, not on code.

## Suno request and data flow

`SunoClient` → `SunoLibraryManager` → `SunoController` → `SunoBridge` → QML.
QML calls enter `SunoBridge`, which delegates to `SunoController` and its
managers.

- `SunoClient` is the rate-limited HTTP surface; auth policy and Clerk protocol
  live in `src/suno/auth/` (credential storage, JWT, headers, bearer refresh).
- `SunoLibraryManager` requests `feed/v3` pages, follows the cursor, accumulates
  clips, saves each page to `SunoDatabase` and emits progressive updates.
- `SunoController` is the facade over `SunoClient`, `SunoLibraryManager`,
  `SunoAccountManager`, `SunoDownloader`, `SunoLyricsManager`, `SunoDatabase`
  and `SunoOrchestrator`. On valid authentication it bootstraps the session
  catalog and billing snapshot.
- `SunoBridge` turns clip state into QML properties and forwards generation,
  search, pagination, chat, authentication, account and error events.

All Suno URL constants live in `src/suno/SunoEndpoints.hpp`, marked `[T1]`
(observed in a listed capture) or `[LEAD]` (recon-only or constructed). Preserve
the tiers; never promote a `[LEAD]` without capture evidence.
