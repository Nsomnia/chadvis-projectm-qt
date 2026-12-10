# 🎨 projectM v4: The Visualization Engine

projectM is the visualizer; `vc::pm::Bridge` is its nervous system. The project is C++23 — any C++20 reference in older docs is stale.

---

## 🏗️ The Bridge (`vc::pm::Bridge`)

One RAII C++23 wrapper over the projectM v4 C API, declared in `src/visualizer/projectm/Bridge.hpp:15-17`. There is no `vc::ProjectMBridge`; that name is stale wherever it appears. It is non-copyable and holds the engine, the preset playlist and a `PresetManager`.

- **Initialization**: `Bridge::init(const ProjectMConfig&)` brings up the projectM handle, loads shaders and textures, and populates the preset library. Failure is a `Result<void>`, not an exception or a silent no-op.
- **Rendering**: driven per-frame by the renderer, not the bridge. `VisualizerRenderer` pops interleaved float PCM from the visualizer side of `AudioQueue` and pushes it through `Engine::addPCMDataInterleaved()` into `projectm_pcm_add_float`.
- **Spectrum analysis**: projectM receives raw float PCM and runs its own analysis, so there is **no client-side bin or level pipeline anywhere in the tree** — not hidden, not disabled. `src/audio/AudioAnalyzer.{hpp,cpp}`, which once produced an FFT bin array and per-channel levels for QML, had no production caller and was deleted on 2026-10-04 (`e058eab`); its only consumer had been `tests/unit/audio/test_AudioAnalyzer.cpp`. Its FFT dependency went with it: `cmake/Dependencies.cmake` no longer fetches pffft, `cmake/TargetSetup.cmake` no longer links `PFFFT::PFFFT`, and `-DPFFFT_STATIC_DEFINE` plus the pffft include directory appear on no compile line. `src/audio/LoudnessAnalysis.{hpp,cpp}` (`vc::loudness`, ITU-R BS.1770 LUFS) is measured against exact references and is **also** callerless: it is a loudness measurement, not an FFT, and feeds nothing yet. A document claiming PFFFT bins drive the visualizer, or that a client-side spectrum feeds a UI meter, describes a pipeline that never existed or a class that was removed.

---

## 📺 OpenGL Integration

- **FBO management**: the off-screen render target is `GL_RGBA8` — 8-bit unnormalized, `GL_UNSIGNED_BYTE` storage (`src/visualizer/RenderTarget.cpp:64-72`), with `GL_LINEAR` min/mag filtering and `GL_CLAMP_TO_EDGE` wrapping (`:74-76`). It is **not** a 32-bit float framebuffer and nothing in the capture path is HDR.
- **Texture blitting**: `VisualizerRenderer` binds the render target, calls `projectM_.engine().renderToTarget(renderTarget_)`, and captures from the resulting texture through its two-PBO path. That FBO path is a recording frame-capture mechanism, not how the visualizer is embedded in QML — see [../dev/ARCHITECTURE.md](../dev/ARCHITECTURE.md) for window and GL-context ownership, which is the load-bearing part.
- **Preset management**: `PresetManager::scan()` delegates to `PresetScanner::scan()`, which walks the directory recursively, parses each preset's author, and sorts by name.

### ⚠️ Open issue: one synchronous preset scan survives, and it is not the one earlier revisions named

Corrected against source on 2026-10-05:

- **`Application::init()` is async**: it calls `presetManager_->scanAsync(presetDir, true)` (`src/core/Application.cpp:406`) after `setPublishContext(qapp_.get())` (`:402`), so the startup walk runs on the manager's worker and publishes back through a queued connection.
- **`PresetBridge::rescan()` is async**: it calls `s_manager->rescanAsync()` (`src/qml_bridge/PresetBridge.cpp:254`), which coalesces an in-flight request into one follow-up walk and publishes a single `listChanged`.
- **`PresetManager` holds a `vc::JThread`** scan worker parked on a condition variable, publishes on the thread given to `setPublishContext()`, and never lets the worker touch published state (`src/visualizer/PresetManager.hpp:22-29,254`). `PresetScanner` remains synchronous by design — a pure walk-and-parse, which is what makes it testable — and is called from that worker.

What remains synchronous is `pm::Bridge`: `Bridge::init()` calls `scanPresets(config.presetPath)` (`src/visualizer/projectm/Bridge.cpp:60`), which runs a plain `presetManager_.scan(path)` (`:98`) to populate the native playlist, and `VisualizerRenderer::initialize()` calls `projectM_.init(pmConfig)` (`src/visualizer/VisualizerRenderer.cpp:35`) — so this one *is* on the GUI thread. It cannot simply be made async: `init()` reads `presetManager_.empty()` (`:69`) and selects by name or index (`:71`, `:75`) before returning, and `scanPresets` re-reads the same emptiness to decide whether to walk at all (`:88`). Deferring first-preset selection to the publish callback is the fix — a behaviour change, tracked as an open item in [`TODO.md`](../../TODO.md) rather than documented as done.
