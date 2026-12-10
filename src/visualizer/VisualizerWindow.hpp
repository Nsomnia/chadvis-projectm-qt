/**
 * @file VisualizerWindow.hpp
 * @brief Qt Window for the visualizer.
 *
 * Manages the Qt window, its OpenGL context, input events and timers; rendering
 * is delegated to VisualizerRenderer.
 *
 * @section Embedding
 * Never a top-level window: `Application` constructs it parentless and hands it to
 * the QML `WindowContainer` in `src/qml/views/VideoView.qml`, which parents it to
 * the QQuickWindow and re-lays it out on every polish. Two consequences have
 * already produced dead code, so read this before adding more:
 * - `showFullScreen()` is inert on a container child, and the nav/header/footer/
 *   overlay/karaoke layers are QML siblings that stay visible regardless.
 *   Fullscreen belongs to the QML `ApplicationWindow` in `src/qml/main.qml`.
 * - A container child is not the activated window, so `keyPressEvent` is not a
 *   dependable input path. Its preset bindings stay only because `R` (random) and
 *   `L` (lock) have no QML equivalent; `main.qml` owns the real `Shortcut`s.
 *
 * @section Patterns
 * - Composition: Owns VisualizerRenderer.
 * - Event Handler: Processes Qt events.
 */

#pragma once
#include <QOpenGLContext>
#include <QTimer>
#include <QWindow>
#include <memory>
#include "VisualizerRenderer.hpp"

namespace vc {

class VisualizerWindow : public QWindow {
    Q_OBJECT

signals:
    void presetNameUpdated(const QString& name);
    void frameReady();
    void frameCaptured(std::vector<u8> data, u32 width, u32 height, i64 timestamp);
    void fpsChanged(f32 actualFps);

public:
    explicit VisualizerWindow(PresetManager& presetManager, QWindow* parent = nullptr);
    ~VisualizerWindow() override;

    VisualizerRenderer& renderer() { return *renderer_; }

    pm::Bridge& projectM() { return renderer_->projectM(); }
    const pm::Bridge& projectM() const { return renderer_->projectM(); }

    void loadPresetFromManager();
    void updateSettings();

    void nextPreset(bool smooth = true);
    void previousPreset(bool smooth = true);
    void randomPreset(bool smooth = true);
    void lockPreset(bool locked);

    void setRecordingSize(u32 width, u32 height);
    void startRecording();
    void stopRecording();
    void setRenderRate(int fps);
    [[nodiscard]] f32 actualFps() const { return actualFps_; }

protected:
    void exposeEvent(QExposeEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private slots:
    void render();
    void updateFPS();

private:
    void initialize();

    /// Actual GL framebuffer size in device pixels (logical size x DPR).
    /// On macOS Retina DPR=2; feeding logical points to glViewport renders
    /// into 1/(DPR^2) of the surface.
    QSize framebufferSize() const {
        const qreal dpr = devicePixelRatio();
        return QSize(qRound(width() * dpr), qRound(height() * dpr));
    }

    std::unique_ptr<QOpenGLContext> context_;
    std::unique_ptr<VisualizerRenderer> renderer_;

    QTimer renderTimer_;
    QTimer fpsTimer_;

    u32 frameCount_{0};
    f32 actualFps_{0.0f};
    bool initialized_{false};
    // A recording request can arrive before the native QWindow has been
    // exposed (for example, the Video shortcut navigates and starts in the
    // same QML turn).  Keep the request until the GL context is initialized.
    bool recordingRequested_{false};
};

} // namespace vc
