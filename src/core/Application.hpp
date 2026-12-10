/**
 * @file Application.hpp
 * @brief Application controller: owns the QML window, audio engine, visualizer and
 * recorder, and parses the command line.
 */

#pragma once
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <memory>
#include <vector>
#include "util/Result.hpp"
#include "util/Types.hpp"

namespace vc {

class AudioEngine;
class VideoRecorder;
class PresetManager;
class LyricsSync;
class VisualizerWindow;

namespace suno {
class SunoController;
}

struct AppOptions {
    // General
    bool debug{false};
    bool headless{false};
    // T0208: action flag (print effective config and exit), not an override.
    bool dumpConfig{false};
    // T0130: action flag + destination. The report is an allowlist of build facts;
    // no config, credential, account, URL or user path is read, nothing uploaded.
    std::optional<fs::path> diagnosticsPath;
    std::optional<fs::path> configFile;
    std::vector<fs::path> inputFiles;

    // Visualizer
    std::optional<std::string> presetName;
    std::optional<bool> useDefaultPreset;
    std::optional<int> visualizerFps;
    std::optional<int> visualizerWidth;
    std::optional<int> visualizerHeight;
    std::optional<bool> visualizerShuffle;

    // Recording
    bool startRecording{false};
    std::optional<fs::path> outputFile;
    std::optional<std::string> recordingCodec;
    std::optional<int> recordingCrf;
    std::optional<std::string> recordingPreset;

    // Audio
    std::optional<std::string> audioDevice;
    std::optional<int> audioBufferSize;
    std::optional<int> audioSampleRate;

    // Suno
    std::optional<std::string> sunoId;
    std::optional<fs::path> sunoDownloadPath;
    std::optional<bool> sunoAutoDownload;

    // Karaoke/Lyrics
    std::optional<fs::path> testLyricsFile;
    std::optional<bool> karaokeEnabled;
    std::optional<std::string> karaokeFont;
    std::optional<int> karaokeFontSize;
    std::optional<float> karaokeYPosition;

    // UI
    std::optional<std::string> theme;
};

class Application : public QObject {
    Q_OBJECT

public:
    explicit Application(int& argc, char** argv);
    ~Application();

    // Parse command line arguments
    Result<AppOptions> parseArgs();
    /// Pure parsing seam: parseArgs()'s grammar, driven by explicit argv so tests
    /// need no Application (whose destructor tears down the global logger).
    static Result<AppOptions> parseArgsFrom(int argc, const char* const argv[]);

    /// Drain seam (T0451): the bounded GUI-thread drain aboutToQuit() runs before
    /// member teardown, static so tests can drive it against a test engine. A null
    /// engine or nothing incubating is a no-op; on the cap it logs and returns so a
    /// pathological queue cannot hang exit.
    static void drainQmlIncubation(QQmlApplicationEngine* engine);

    // Initialize and run
    Result<void> init(const AppOptions& opts);
    int exec();

    // Component access
    AudioEngine* audioEngine() const { return audioEngine_.get(); }
    VideoRecorder* videoRecorder() const { return videoRecorder_.get(); }
    PresetManager* presetManager() const { return presetManager_.get(); }
    LyricsSync* lyricsSync() const { return lyricsSync_.get(); }
    suno::SunoController* sunoController() const { return sunoController_.get(); }
    VisualizerWindow* visualizerWindow() const { return visualizerWindow_.get(); }

    // Global instance
    static Application* instance() { return instance_; }

public slots:
    /// The one shutdown path, wired to aboutToQuit so it runs for a window close and
    /// Qt.quit() as well as quit()'s signal handlers (T0206: persistence lived in
    /// quit(), which only those handlers called).
    void aboutToQuit();
    void quit();

private:
    static void printVersion();
    static void printHelp();

    /// Generate list of all flag names from CliArgs.inc table (for findClosestMatch)
    static std::vector<std::string_view> allFlagNames();

    static Application* instance_;

    std::unique_ptr<QGuiApplication> qapp_;
    std::unique_ptr<QQmlApplicationEngine> qmlEngine_;
    // Components - Declaration order matters for destruction (reverse order)
    // We want engines to stay alive until the UI is gone
    std::unique_ptr<AudioEngine> audioEngine_;
    std::unique_ptr<VideoRecorder> videoRecorder_;

    // QML-specific managers
    std::unique_ptr<PresetManager> presetManager_;
    std::unique_ptr<LyricsSync> lyricsSync_;
    std::unique_ptr<suno::SunoController> sunoController_;
    std::unique_ptr<VisualizerWindow> visualizerWindow_;

    int argc_;
    char** argv_;
};

// Global shortcut
#define APP vc::Application::instance()

} // namespace vc
