
#include "Application.hpp"
#include "BuildConfig.hpp"
#include "CliArg.hpp"
#include "CliUtils.hpp"
#include "Config.hpp"
#include "ConfigParsers.hpp"
#include "Diagnostics.hpp"
#include "Logger.hpp"
#include "audio/AudioEngine.hpp"
#include "lyrics/LyricsSync.hpp"
#include "qml_bridge/BridgeRegistration.hpp"
#include "qml_bridge/RecordingBridge.hpp"
#include "qml_bridge/SettingsBridge.hpp"
#include "recorder/VideoRecorderCore.hpp"
#include "suno/SunoModels.hpp"
#include "ui/controllers/SunoController.hpp"
#include "util/FileUtils.hpp"
#include "visualizer/PresetManager.hpp"
#include "visualizer/RatingManager.hpp"
#include "visualizer/VisualizerWindow.hpp"

#include <QCoreApplication>
#include <QDateTime>
#include <QEventLoop>
#include <QQmlEngine>
#include <QQmlIncubationController>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QSurfaceFormat>
#include <QThread>
#include <QtQuickControls2/QQuickStyle>
#include <cerrno>
#include <charconv>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <utility>

#ifndef CHADVIS_VERSION
#define CHADVIS_VERSION "unknown"
#endif

namespace vc {

Application* Application::instance_ = nullptr;

Application::Application(int& argc, char** argv) : argc_(argc), argv_(argv) {
    instance_ = this;

    std::signal(SIGINT, [](int) {
        if (instance_) {
            QMetaObject::invokeMethod(instance_, "quit", Qt::QueuedConnection);
        } else {
            std::exit(0);
        }
    });
    std::signal(SIGTERM, [](int) {
        if (instance_) {
            QMetaObject::invokeMethod(instance_, "quit", Qt::QueuedConnection);
        } else {
            std::exit(0);
        }
    });
}

Application::~Application() {
    // Cleanup order: QML engine first, then visualizer, then Qt app
    qmlEngine_.reset();
    qml_bridge::RecordingBridge::setVisualizer(nullptr);
    visualizerWindow_.reset();

    videoRecorder_.reset();
    sunoController_.reset();
    lyricsSync_.reset();
    presetManager_.reset();
    audioEngine_.reset();
    qapp_.reset();

    Logger::shutdown();
    instance_ = nullptr;
}

// ─── Table-driven flag name list for findClosestMatch ──────────────────────
std::vector<std::string_view> Application::allFlagNames() {
    // Built from Cli::cliArgTable() so suggestions cannot go stale, plus the
    // short names and meta flags that live outside the table (T0207, T0211).
    std::vector<std::string_view> names;
    for (const auto& arg : Cli::cliArgTable()) {
        names.push_back(arg.longName);
        if (!arg.shortName.empty()) {
            names.push_back(arg.shortName);
        }
        if (!arg.negationName.empty()) {
            names.push_back(arg.negationName);
        }
    }
    names.insert(names.end(),
                 {"-h", "--help", "-v", "--version", "--help-topics",
                  "--generate-completion"});
    return names;
}

Result<AppOptions> Application::parseArgs() { return parseArgsFrom(argc_, argv_); }

// Pure parsing seam: same grammar as parseArgs(), but driven by explicit argv so
// tests need no Application (whose destructor tears down the global logger).
// The member-style parameter names are deliberate: the body reads argc_/argv_.
namespace {
// Strict number parsing (T0211): std::stoi/stof accept prefixes ("12x" -> 12) and
// throw; from_chars + full consumption rejects both. Floats avoid from_chars
// (spotty libstdc++) via a strict validator + strtof on the validated token.
bool parseStrictInt(std::string_view s, int& out) {
    if (s.empty()) return false;
    const char* first = s.data();
    const char* last = first + s.size();
    const auto [ptr, ec] = std::from_chars(first, last, out);
    return ec == std::errc() && ptr == last;
}

bool parseStrictFloat(std::string_view s, float& out) {
    if (s.empty()) return false;
    size_t i = 0;
    if (s[i] == '+' || s[i] == '-') ++i;
    bool digits = false;
    while (i < s.size() && s[i] >= '0' && s[i] <= '9') { ++i; digits = true; }
    if (i < s.size() && s[i] == '.') {
        ++i;
        while (i < s.size() && s[i] >= '0' && s[i] <= '9') { ++i; digits = true; }
    }
    if (!digits) return false;
    if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
        ++i;
        if (i < s.size() && (s[i] == '+' || s[i] == '-')) ++i;
        bool expDigits = false;
        while (i < s.size() && s[i] >= '0' && s[i] <= '9') { ++i; expDigits = true; }
        if (!expDigits) return false;
    }
    if (i != s.size()) return false;
    // Well-formed decimal: strtof cannot fail; overflow -> HUGE_VAL, caught by
    // the errno check.
    const std::string tmp(s);
    errno = 0;
    out = std::strtof(tmp.c_str(), nullptr);
    return errno == 0;
}
} // namespace

Result<AppOptions> Application::parseArgsFrom(int argc_, const char* const argv_[]) {
    AppOptions opts;

    for (int i = 1; i < argc_; ++i) {
        std::string_view arg(argv_[i]);

        // ─── Special cases (manual) ────────────────────────
        if (arg == "-h" || arg == "--help") {
            if (i + 1 < argc_) {
                // T0211: nextArg[0] on an empty view is UB (e.g. `--help ""`).
                std::string_view nextArg(argv_[i + 1]);
                if (!nextArg.empty() && nextArg[0] != '-') {
                    auto topic = HelpSystem::parseTopic(std::string(nextArg));
                    if (topic) {
                        HelpSystem::printHelp(*topic);
                        std::exit(0);
                    }
                    // T0211: unknown topic is a usage error, not success.
                    Cli::printError("Unknown help topic: " + std::string(nextArg) +
                                    " (try --help-topics)");
                    std::exit(1);
                }
            }
            printHelp();
            std::exit(0);
        }
        if (arg == "-v" || arg == "--version") {
            printVersion();
            std::exit(0);
        }
        if (arg == "--help-topics") {
            HelpSystem::listTopics();
            std::exit(0);
        }
        if (arg == "--generate-completion") {
            if (i + 1 >= argc_) {
                Cli::printError("--generate-completion requires a shell argument (bash/zsh/fish)");
                std::exit(1);
            }
            // Unknown shell is a usage error (T0211): generateCompletionScript
            // reports it, we set the exit code.
            const std::string_view shell(argv_[++i]);
            Cli::generateCompletionScript(shell);
            std::exit(shell == "bash" || shell == "zsh" || shell == "fish" ? 0 : 1);
        }

        // ─── Table-driven flag parsing ──
        // Each CLI_* macro expands to a self-contained if-block for its type;
        // only the matching one is instantiated per entry.

        bool argHandled = false;

#define CLI_SECTION(name)
#define CLI_BOOL(longName, shortName, helpText, helpDefault, negationName, optsField,              \
                 configAccessor)                                                                   \
    if (!argHandled &&                                                                             \
        (arg == longName || (!std::string_view(shortName).empty() && arg == shortName))) {         \
        argHandled = true;                                                                         \
        opts.optsField = true;                                                                     \
    }                                                                                              \
    if (!argHandled && !std::string_view(negationName).empty() && arg == negationName) {           \
        argHandled = true;                                                                         \
        opts.optsField = false;                                                                    \
    }

#define CLI_INT(longName, shortName, helpText, helpDefault, negationName, optsField,               \
                configAccessor)                                                                    \
    if (!argHandled &&                                                                             \
        (arg == longName || (!std::string_view(shortName).empty() && arg == shortName))) {         \
        argHandled = true;                                                                         \
        if (i + 1 >= argc_) {                                                                      \
            Cli::printError(std::string(longName) + " requires an argument");                      \
            return Result<AppOptions>::err("Missing argument");                                    \
        }                                                                                          \
        {                                                                                              \
            int parsed = 0;                                                                        \
            /* T0211: strict whole-token parse; negatives rejected -- every     */                 \
            /* CLI_INT flag feeds an unsigned config field, so -1 must not wrap */                 \
            /* to 4294967295 before the clamp sees it.                      */                     \
            if (!parseStrictInt(argv_[++i], parsed) || parsed < 0) {                                \
                Cli::printError("Invalid integer for " + std::string(longName) +                    \
                                " (expected a non-negative whole number)");                         \
                return Result<AppOptions>::err("Invalid value");                                   \
            }                                                                                      \
            opts.optsField = parsed;                                                               \
        }                                                                                          \
    }

#define CLI_FLOAT(longName, shortName, helpText, helpDefault, negationName, optsField,             \
                  configAccessor)                                                                  \
    if (!argHandled &&                                                                             \
        (arg == longName || (!std::string_view(shortName).empty() && arg == shortName))) {         \
        argHandled = true;                                                                         \
        if (i + 1 >= argc_) {                                                                      \
            Cli::printError(std::string(longName) + " requires an argument");                      \
            return Result<AppOptions>::err("Missing argument");                                    \
        }                                                                                          \
        {                                                                                              \
            float parsed = 0.0f;                                                                    \
            /* T0211: strict whole-token parse ("12x" no longer parses as 12). */                   \
            if (!parseStrictFloat(argv_[++i], parsed)) {                                            \
                Cli::printError("Invalid float for " + std::string(longName));                       \
                return Result<AppOptions>::err("Invalid value");                                   \
            }                                                                                      \
            opts.optsField = parsed;                                                               \
        }                                                                                          \
    }

#define CLI_STRING(longName, shortName, helpText, helpDefault, negationName, optsField,            \
                   configAccessor)                                                                 \
    if (!argHandled &&                                                                             \
        (arg == longName || (!std::string_view(shortName).empty() && arg == shortName))) {         \
        argHandled = true;                                                                         \
        if (i + 1 >= argc_) {                                                                      \
            Cli::printError(std::string(longName) + " requires an argument");                      \
            return Result<AppOptions>::err("Missing argument");                                    \
        }                                                                                          \
        opts.optsField = argv_[++i];                                                               \
    }

#define CLI_PATH(longName, shortName, helpText, helpDefault, negationName, optsField,              \
                 configAccessor)                                                                   \
    if (!argHandled &&                                                                             \
        (arg == longName || (!std::string_view(shortName).empty() && arg == shortName))) {         \
        argHandled = true;                                                                         \
        if (i + 1 >= argc_) {                                                                      \
            Cli::printError(std::string(longName) + " requires an argument");                      \
            return Result<AppOptions>::err("Missing argument");                                    \
        }                                                                                          \
        opts.optsField = fs::path(argv_[++i]);                                                     \
    }

#include "CliArgs.inc"
#undef CLI_SECTION
#undef CLI_BOOL
#undef CLI_INT
#undef CLI_FLOAT
#undef CLI_STRING
#undef CLI_PATH

        if (argHandled) continue;

        // ─── Positional input file ──
        // arg[0] on an empty view is UB (e.g. `chadvis ""`, T0211).
        if (!arg.empty() && arg[0] != '-') {
            opts.inputFiles.push_back(fs::path(arg));
            continue;
        }

        // ─── Unknown option with suggestions ───────────────
        auto flagNames = allFlagNames();
        auto suggestion = Cli::findClosestMatch(arg, {flagNames.data(), flagNames.size()});
        if (suggestion) {
            Cli::printUnknownFlagError(arg, {suggestion.value()});
        } else {
            Cli::printError(std::string("Unknown option: ") + std::string(arg));
        }
        return Result<AppOptions>::err(std::string("Unknown option: ") + std::string(arg));
    }

    // ─── Post-parse validation ──
    // Recording hangs off the visualizer window's GL context, so --headless +
    // --record cannot produce a file. Refuse it here rather than launch a batch
    // session that silently never records.
    if (opts.headless && opts.startRecording) {
        Cli::printError("--headless and --record are mutually exclusive: recording "
                        "needs the visualizer window for its frames");
        return Result<AppOptions>::err("Incompatible flags");
    }

    return Result<AppOptions>::ok(std::move(opts));
}

// ─── CLI override helpers ──────────────────────────────────────────────────
namespace {

/// Apply an optional CLI override to a config field, with logging. Separate
/// template params for optional and field type (int->u32, float->f32).
template <typename OptT, typename CfgT>
void applyOverride(const std::optional<OptT>& optVal, CfgT& configField, std::string_view name) {
    if (optVal) {
        configField = static_cast<CfgT>(*optVal);
        LOG_INFO("CLI override: {} = {}", name, *optVal);
    }
}

/// Overload for fs::path (needs .string() for fmt)
void applyOverride(const std::optional<fs::path>& optVal, fs::path& configField,
                   std::string_view name) {
    if (optVal) {
        configField = *optVal;
        LOG_INFO("CLI override: {} = {}", name, optVal->string());
    }
}

/// Overload for std::string (avoid char* decay ambiguity)
void applyOverride(const std::optional<std::string>& optVal, std::string& configField,
                   std::string_view name) {
    if (optVal) {
        configField = *optVal;
        LOG_INFO("CLI override: {} = {}", name, *optVal);
    }
}

/// Overload for bool (no static_cast needed, and fmt formats bool as 0/1 without it)
void applyOverride(const std::optional<bool>& optVal, bool& configField, std::string_view name) {
    if (optVal) {
        configField = *optVal;
        LOG_INFO("CLI override: {} = {}", name, *optVal);
    }
}

/// Warn when a CLI override was out of range and the clamp helpers below pulled
/// it back; otherwise a silently clamped flag is just a quieter bug.
void warnIfClamped(const std::optional<int>& optVal, u32 effective, std::string_view name) {
    if (optVal && *optVal != static_cast<int>(effective)) {
        LOG_WARN("CLI override {} = {} is out of range, clamped to {} "
                 "(the same bounds the config file enforces)",
                 name, *optVal, effective);
    }
}

// T0209: float overload for karaoke.y_position.
void warnIfClamped(const std::optional<float>& optVal, float effective, std::string_view name) {
    if (optVal && *optVal != effective) {
        LOG_WARN("CLI override {} = {} is out of range, clamped to {} "
                 "(the same bounds the config file enforces)",
                 name, *optVal, effective);
    }
}

} // anonymous namespace

Result<void> Application::init(const AppOptions& opts) {
    // T0130: --diagnostics runs FIRST, before config, GUI, audio, network or
    // credential store exist. Diagnostics.cpp builds an explicit allowlist of
    // build facts, so no account, token, clip id, URL or user path can reach it
    // and no socket opens. It writes only to the path given on the command line.
    if (opts.diagnosticsPath) {
        // Logger::init() has not run yet, and main.cpp prints init() errors, so
        // return the Result instead of logging. Success exits: the flag means
        // "write the report and exit", not "also launch the GUI".
        if (auto written = writeDiagnosticsReport(*opts.diagnosticsPath,
                                                  collectDiagnosticsReport());
            !written) {
            return written;
        }
        std::exit(0);
    }

    // Initialize logging with final debug state
    bool debug = opts.debug || CONFIG.debug();
    Logger::init("chadvis-projectm-qt", debug);
    LOG_INFO("chadvis-projectm-qt starting up. I use Arch btw.");

    // Load configuration
    if (opts.configFile) {
        if (auto result = CONFIG.load(*opts.configFile); !result) {
            LOG_ERROR("Failed to load config: {}", result.error().message);
            return result;
        }
    } else {
        if (auto result = CONFIG.loadDefault(); !result) {
            LOG_WARN("Failed to load default config: {}", result.error().message);
            // Continue with defaults
        }
    }

    // Ensure logger respects final debug state if it changed after loading config
    if (!opts.debug && CONFIG.debug()) {
        Logger::init("chadvis-projectm-qt", true);
    }

    // Optional like every override below: a plain bool cannot tell "flag absent"
    // from "flag false", and forcing `false` erased a config that said `true`
    // (T0205).
    applyOverride(opts.useDefaultPreset, CONFIG.visualizerMut().useDefaultPreset,
                  "visualizer.useDefaultPreset");

    // Set debug lyrics from command line
    if (opts.testLyricsFile) {
        CONFIG.sunoMut().debugLyrics = true;
        CONFIG.sunoMut().debugLyricsFile = *opts.testLyricsFile;
        LOG_INFO("Debug lyrics enabled: {}", opts.testLyricsFile->string());
    }

    // ─── Apply CLI overrides to config ──
    // Audio overrides; re-run the parser's clamp so a flag meets the same bounds
    // as the file (T0209).
    applyOverride(opts.audioDevice, CONFIG.audioMut().device, "audio.device");
    applyOverride(opts.audioBufferSize, CONFIG.audioMut().bufferSize, "audio.bufferSize");
    applyOverride(opts.audioSampleRate, CONFIG.audioMut().sampleRate, "audio.sampleRate");
    ConfigParsers::clampAudio(CONFIG.audioMut());
    warnIfClamped(opts.audioBufferSize, CONFIG.audio().bufferSize, "audio.bufferSize");
    warnIfClamped(opts.audioSampleRate, CONFIG.audio().sampleRate, "audio.sampleRate");

    // Visualizer overrides
    applyOverride(opts.visualizerFps, CONFIG.visualizerMut().fps, "visualizer.fps");
    applyOverride(opts.visualizerWidth, CONFIG.visualizerMut().width, "visualizer.width");
    applyOverride(opts.visualizerHeight, CONFIG.visualizerMut().height, "visualizer.height");
    applyOverride(opts.visualizerShuffle, CONFIG.visualizerMut().shufflePresets,
                  "visualizer.shufflePresets");
    // --preset feeds visualizer.forcePreset, honored by pm::Bridge at init via
    // selectByName (useDefaultPreset still wins there).
    applyOverride(opts.presetName, CONFIG.visualizerMut().forcePreset,
                  "visualizer.forcePreset");
    // Overrides write raw values after ConfigParsers clamped the file, so an
    // out-of-range flag would sail past every bound: --visualizer-fps 0 skipped
    // the `fps > 0` guard and silently kept 60. Re-run the same clamps.
    ConfigParsers::clampVisualizer(CONFIG.visualizerMut());
    warnIfClamped(opts.visualizerFps, CONFIG.visualizer().fps, "visualizer.fps");
    warnIfClamped(opts.visualizerWidth, CONFIG.visualizer().width, "visualizer.width");
    warnIfClamped(opts.visualizerHeight, CONFIG.visualizer().height, "visualizer.height");

    // Recording overrides: same clamp rationale (--recording-crf would write past
    // parseRecording's clamp(crf, 0, 51)).
    applyOverride(opts.recordingCodec, CONFIG.recordingMut().video.codec, "recording.video.codec");
    applyOverride(opts.recordingCrf, CONFIG.recordingMut().video.crf, "recording.video.crf");
    applyOverride(opts.recordingPreset, CONFIG.recordingMut().video.preset, "recording.video.preset");
    ConfigParsers::clampVideoEncoder(CONFIG.recordingMut().video);
    warnIfClamped(opts.recordingCrf, CONFIG.recording().video.crf, "recording.video.crf");
    // A --recording-codec/--recording-preset typo would otherwise skip
    // parseRecording's validation; warn here too (T0209).
    ConfigParsers::validateRecording(CONFIG.recordingMut());

    // Suno overrides
    applyOverride(opts.sunoDownloadPath, CONFIG.sunoMut().downloadPath, "suno.downloadPath");
    applyOverride(opts.sunoAutoDownload, CONFIG.sunoMut().autoDownload, "suno.autoDownload");

    // Karaoke overrides; same clamp rationale (T0209).
    applyOverride(opts.karaokeEnabled, CONFIG.karaokeMut().enabled, "karaoke.enabled");
    applyOverride(opts.karaokeFont, CONFIG.karaokeMut().fontFamily, "karaoke.fontFamily");
    applyOverride(opts.karaokeFontSize, CONFIG.karaokeMut().fontSize, "karaoke.fontSize");
    applyOverride(opts.karaokeYPosition, CONFIG.karaokeMut().yPosition, "karaoke.yPosition");
    ConfigParsers::clampKaraoke(CONFIG.karaokeMut());
    warnIfClamped(opts.karaokeFontSize, CONFIG.karaoke().fontSize, "karaoke.fontSize");
    warnIfClamped(opts.karaokeYPosition, CONFIG.karaoke().yPosition, "karaoke.yPosition");

    // UI overrides
    //
    // --theme goes to the session-only static, never into CONFIG: a live write is
    // persisted by the next save and would overwrite the user's saved choice on
    // every launch (T0192). Empty means no flag, which is what lets the saved
    // theme through; CLI_STRING gives std::optional<std::string> for that.
    qml_bridge::SettingsBridge::setSessionTheme(
        opts.theme ? QString::fromStdString(*opts.theme) : QString());

    // Print the effective config and exit (T0208). After every override, before
    // any GUI, audio or network object exists.
    if (opts.dumpConfig) {
        try {
            const toml::table tbl = ConfigParsers::serialize(
                CONFIG.audio(), CONFIG.visualizer(), CONFIG.recording(),
                CONFIG.ui(), CONFIG.keyboard(), CONFIG.suno(),
                CONFIG.karaoke(), CONFIG.overlay(), CONFIG.debug());
            std::cout << tbl;
        } catch (const std::exception& e) {
            LOG_ERROR("Failed to serialize config for --dump-config: {}", e.what());
            std::exit(1);
        }
        std::exit(0);
    }

    QSurfaceFormat format;
    format.setVersion(3, 3);
    format.setProfile(QSurfaceFormat::CoreProfile);
    format.setSwapBehavior(QSurfaceFormat::DoubleBuffer);
    format.setSwapInterval(1);
    format.setDepthBufferSize(24);
    format.setSamples(0);
    QSurfaceFormat::setDefaultFormat(format);

    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);

    // Create Qt application
    qapp_ = std::make_unique<QGuiApplication>(argc_, argv_);
    qapp_->setApplicationName("ChadVis");
    qapp_->setApplicationVersion(QStringLiteral(CHADVIS_VERSION));
    qapp_->setOrganizationName("ChadVis");
    qapp_->setOrganizationDomain("github.com/chadvis-projectm-qt");

    // Initialize components
    LOG_DEBUG("Initializing audio engine...");
    audioEngine_ = std::make_unique<AudioEngine>();
    // Explicit rather than letting init() reach for the Config singleton: this is
    // where the --audio-* overrides were folded into CONFIG.
    if (auto result = audioEngine_->init(CONFIG.audio()); !result) {
        LOG_ERROR("Audio engine init failed: {}", result.error().message);
        return result;
    }

    // Positional inputs load into the playlist at startup (T0203); they used to
    // be parsed and dropped.
    if (!opts.inputFiles.empty()) {
        audioEngine_->playlist().addFiles(opts.inputFiles);
        LOG_INFO("Added {} input file(s) to the playlist", opts.inputFiles.size());
    }


    LOG_DEBUG("Initializing video recorder...");
    videoRecorder_ = std::make_unique<VideoRecorder>();
    // Without this the recording queue pointer stays null and video is mute.
    videoRecorder_->setAudioQueue(&audioEngine_->audioQueue());

    LOG_DEBUG("Initializing rating manager...");
    if (auto result = RatingManager::instance().load(); !result) {
        LOG_WARN("Failed to load preset ratings: {}", result.error().message);
    }

    // Create QML window (unless headless)
    if (!opts.headless) {
        LOG_DEBUG("Creating QML window...");

        // Create QML-specific managers
        LOG_DEBUG("Initializing preset manager for QML...");
        presetManager_ = std::make_unique<PresetManager>();
        // Load favourites/blacklist BEFORE the async scan: the worker snapshots
        // the name sets at request time, so a scan started without them publishes
        // a generation that clobbers every favourite.
        if (auto result = presetManager_->loadState(file::configDir() / "preset_state.txt");
            !result) {
            LOG_WARN("Failed to load preset state: {}", result.error().message);
        }
        if (auto presetDir = CONFIG.visualizer().presetPath; !presetDir.empty()) {
            // A real preset library is thousands of stat()s plus a parse each, far
            // too slow before the window exists. scanAsync() walks it on the scan
            // worker and publishes the list on a GUI thread.
            // qapp_ is the publish context: it lives in the main thread and
            // outlives presetManager_, so the queued hand-off cannot target a dead
            // receiver. Nothing publishes until exec() starts spinning.
            presetManager_->setPublishContext(qapp_.get());
            presetManager_->scanFailed.connect([](const std::string& message) {
                LOG_WARN("Failed to scan presets: {}", message);
            });
            presetManager_->scanAsync(presetDir, true);
        }

        LOG_DEBUG("Creating VisualizerWindow for QML embedding...");
        visualizerWindow_ = std::make_unique<VisualizerWindow>(*presetManager_);
        visualizerWindow_->setMinimumSize(QSize(640, 480));
        // Renderer owns the visualizer PCM consumer; wire it to the engine queue.
        visualizerWindow_->renderer().setAudioQueue(&audioEngine_->audioQueue());

        // The single frame hand-off into recording. The lambda only moves the
        // frame into VideoRecorder's bounded queue; encoding stays on the recorder
        // worker, so the render thread never does codec work or waits.
        QObject::connect(visualizerWindow_.get(), &VisualizerWindow::frameCaptured,
                         [recorder = videoRecorder_.get()](std::vector<u8> data, u32 width,
                                                           u32 height, i64 timestamp) {
                             recorder->submitVideoFrame(std::move(data), width, height, timestamp);
                         });

        // Same native window registered with QML; the bridge needs it to
        // coordinate capture with the encoder.
        qml_bridge::RecordingBridge::setVisualizer(visualizerWindow_.get());

        LOG_DEBUG("Initializing lyrics sync for QML...");
        lyricsSync_ = std::make_unique<LyricsSync>(audioEngine_.get());

        LOG_DEBUG("Initializing Suno controller for QML...");
        sunoController_ = std::make_unique<suno::SunoController>(audioEngine_.get(),
                                                                 lyricsSync_.get(), nullptr);

        // --suno-id resolves against the library/database, so an unknown id warns
        // instead of doing nothing (sync the library first, T0203).
        if (opts.sunoId) {
            if (sunoController_->playClipById(*opts.sunoId)) {
                LOG_INFO("--suno-id: playing clip '{}'", *opts.sunoId);
            } else {
                LOG_WARN("--suno-id: clip '{}' not found in library; sync the library first",
                         *opts.sunoId);
            }
        }

        // Pin a non-native Quick Controls style BEFORE the engine exists: the
        // macOS native style discards custom `background`/`contentItem` on every
        // control, so the themed panels would not render as designed.
        QQuickStyle::setStyle("Fusion");

        qmlEngine_ = std::make_unique<QQmlApplicationEngine>();

        // Singletons must be registered BEFORE main.qml loads, or QML sees no
        // AudioBridge/SettingsBridge/etc.
        qml_bridge::registerBridges(qmlEngine_.get(), audioEngine_.get(), visualizerWindow_.get(),
                                    videoRecorder_.get(), presetManager_.get(), lyricsSync_.get(),
                                    sunoController_.get());

        // Connect to QML warnings for debugging
        QObject::connect(qmlEngine_.get(), &QQmlEngine::warnings,
                         [](const QList<QQmlError>& warnings) {
                             for (const auto& warning : warnings) {
                                 LOG_ERROR("QML Warning: {} (line {})",
                                           warning.description().toStdString(), warning.line());
                             }
                         });

        // Load main QML file from Qt resource system
        const QUrl url(QStringLiteral("qrc:/qt/qml/ChadVis/src/qml/main.qml"));

        QObject::connect(qmlEngine_.get(), &QQmlApplicationEngine::objectCreated, this,
                         [url](QObject* obj, const QUrl& objUrl) {
                             if (!obj && objUrl == url) {
                                 LOG_ERROR("Failed to create QML window");
                             } else if (obj) {
                                 LOG_INFO("QML window created successfully");
                             }
                         });

        // objectCreated fires on failure too (null obj), so without this a load
        // error surfaced as one generic line. objectCreationFailed names the URL;
        // detail is on QQmlEngine::warnings. A null root returns an error below.
        QObject::connect(qmlEngine_.get(), &QQmlApplicationEngine::objectCreationFailed, this,
                         [](const QUrl& failedUrl) {
                             LOG_ERROR("QML load failed: {}", failedUrl.path().toStdString());
                         });

        qmlEngine_->load(url);
        const QList<QObject*> roots = qmlEngine_->rootObjects();
        if (roots.isEmpty()) {
            LOG_ERROR("QML root load returned no objects");
            return Result<void>::err("QML root load returned no objects");
        }
        auto* window = qobject_cast<QQuickWindow*>(roots.first());
        if (!window) {
            LOG_ERROR("QML root is not a QQuickWindow");
            return Result<void>::err("QML root is not a QQuickWindow");
        }
        if (!window->isVisible()) {
            window->show();
        }

        // --record starts recording in GUI mode (headless is rejected at parse
        // time). The RecordingBridge singleton exists by now — main.qml references
        // it — and setVisualizer wired the frame source. An empty outputPath keeps
        // the bridge's default naming (T0203).
        if (opts.startRecording) {
            const QString outputPath = opts.outputFile
                ? QString::fromStdString(opts.outputFile->string())
                : QString();
            if (auto* bridge = qml_bridge::RecordingBridge::instance()) {
                bridge->startRecording(outputPath);
                LOG_INFO("--record: recording started");
            } else {
                LOG_WARN("--record: RecordingBridge unavailable; recording not started");
            }
        } else if (opts.outputFile) {
            LOG_WARN("--output has no effect without --record");
        }
    }

    // Connect quit signal
    connect(qapp_.get(), &QGuiApplication::aboutToQuit, this, &Application::aboutToQuit);
    // Ratings are in-memory from load() until here. aboutToQuit is the one
    // UNIVERSAL exit hook: a window close and Qt.quit() never call
    // Application::quit() (that runs from the signal handlers only), so
    // persisting there would lose ratings on the most common exit path.
    connect(qapp_.get(), &QGuiApplication::aboutToQuit, this, []() {
        if (auto result = RatingManager::instance().save(); !result) {
            LOG_WARN("Failed to save preset ratings: {}", result.error().message);
        } else {
            LOG_DEBUG("Saved preset ratings");
        }
    });

    LOG_INFO("Initialization complete. Let's get this bread.");

    return Result<void>::ok();
}

int Application::exec() {
    if (!qapp_) {
        LOG_ERROR("Application not initialized");
        return 1;
    }
    return qapp_->exec();
}

void Application::drainQmlIncubation(QQmlApplicationEngine* engine) {
    if (!engine) {
        return;
    }
    QQmlIncubationController* ctrl = engine->incubationController();
    if (!ctrl) {
        return;
    }
    if (ctrl->incubatingObjectCount() == 0) {
        return;
    }
    const int initial = ctrl->incubatingObjectCount();
    LOG_INFO("Draining {} pending QML incubating objects before shutdown", initial);
    // T0451: quitting during the first event-loop turns destroys the engine with
    // objects still incubating (delegates, StackLayout children, Popups), which
    // warns and aborted under ASan. Readiness is incubatingObjectCount() == 0
    // (no isReady() in Qt 6.12); pump the loop in 50ms chunks with a 5s defensive
    // cap — T0180 drained ~77 objects well under a second. On the cap, log and
    // continue destroying.
    const qint64 deadline = QDateTime::currentMSecsSinceEpoch() + 5000;
    while (ctrl->incubatingObjectCount() > 0) {
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (now >= deadline) {
            LOG_WARN("QML incubation drain hit its 5s cap with {} objects still "
                     "pending; destroying the engine anyway",
                     ctrl->incubatingObjectCount());
            break;
        }
        QCoreApplication::processEvents(
            QEventLoop::ExcludeUserInputEvents,
            static_cast<int>(qMin<qint64>(50, deadline - now)));
        // Pacing only: processEvents() returns at once with nothing pending, so
        // without this the loop spins at full CPU. The count check exits.
        if (ctrl->incubatingObjectCount() > 0) {
            QThread::msleep(1);
        }
    }
    if (ctrl->incubatingObjectCount() == 0) {
        LOG_DEBUG("QML incubation drained");
    }
}

void Application::aboutToQuit() {
    LOG_INFO("Shutting down...");

    // Drain first, while the engine is alive: aboutToQuit runs before
    // ~Application() resets qmlEngine_ (which precedes audioEngine_ in member
    // order, see Application.hpp). Headless has no engine; the drain is a no-op.
    drainQmlIncubation(qmlEngine_.get());

    // Stop both recording halves before finalizing the encoder.
    if (visualizerWindow_) {
        visualizerWindow_->stopRecording();
    }
    if (videoRecorder_ && videoRecorder_->isRecording()) {
        (void)videoRecorder_->stop();
    }

    // Stop audio
    if (audioEngine_) {
        // Save last session playlist
        auto lastSession = file::configDir() / "last_session.m3u";
        if (auto result = audioEngine_->playlist().saveM3U(lastSession); !result) {
            LOG_WARN("Failed to save session playlist to {}: {}", lastSession.string(),
                     result.error().message);
        } else {
            LOG_DEBUG("Saved session playlist to {}", lastSession.string());
        }

        audioEngine_->stop();
    }

    // Save config if dirty
    if (CONFIG.isDirty()) {
        (void)CONFIG.save(CONFIG.configPath());
    }
}

void Application::quit() {
    // Teardown lives in aboutToQuit, which fires on every loop exit. Calling it
    // here too would double-run it on the signal path (T0206).
    if (qapp_) {
        qapp_->quit();
    }
}

void Application::printVersion() { std::cout << Cli::versionBanner(); }

void Application::printHelp() {
    using namespace CliColor;

    std::cout << "\n"
              << brightCyan() << bold()
              << "╔════════════════════════════════════════════════════════════╗\n"
              << "║ ChadVis - Chad-tier Audio Visualizer ║\n"
              << "╚════════════════════════════════════════════════════════════╝" << reset()
              << "\n\n";

    Cli::printSection("Usage");
    std::cout << " chadvis-projectm-qt [options] [files...]\n"
              << " " << dim() << "chadvis-projectm-qt --help <topic> # Detailed topic help"
              << reset() << "\n"
              << " " << dim() << "chadvis-projectm-qt --help-topics # List help topics" << reset()
              << "\n\n";

    // Generated from CliArgs.inc via Cli::cliArgTable(); adding a flag there is
    // sufficient. Meta flags handled as special cases in parseArgsFrom are listed
    // explicitly (T0207).
    Cli::printOption("-h, --help [topic]", "Show this help or detailed topic help");
    Cli::printOption("--help-topics", "List available help topics");
    Cli::printOption("-v, --version", "Show version information");
    Cli::printOption("--generate-completion <shell>", "Generate shell completion script");
    {
        std::string_view lastSection;
        for (const auto& arg : Cli::cliArgTable()) {
            if (arg.section != lastSection) {
                Cli::printSection(arg.section);
                lastSection = arg.section;
            }
            Cli::printCliArg(arg);
        }
    }

    Cli::printSection("Examples");
    std::cout << " " << brightCyan() << "chadvis-projectm-qt ~/Music/*.flac" << reset() << "\n"
              << " " << dim() << "# Play all FLAC files" << reset() << "\n\n"
              << " " << brightCyan() << "chadvis-projectm-qt -r -o video.mp4 song.mp3" << reset()
              << "\n"
              << " " << dim() << "# Record to video.mp4" << reset() << "\n\n"
              << " " << brightCyan() << "chadvis-projectm-qt --recording-codec h264_nvenc -r"
              << reset() << "\n"
              << " " << dim() << "# Use NVIDIA hardware encoding" << reset() << "\n\n"
              << " " << brightCyan() << "chadvis-projectm-qt --help recording" << reset() << "\n"
              << " " << dim() << "# Detailed recording help" << reset() << "\n\n";

    Cli::printSection("Keyboard Shortcuts");
    std::cout << " " << brightYellow() << "Space" << reset() << " Play/Pause "
              << " " << brightYellow() << "R" << reset() << " Toggle recording\n"
              << " " << brightYellow() << "N/P" << reset() << " Next/Prev "
              << " " << brightYellow() << "F" << reset() << " Fullscreen\n"
              << " " << brightYellow() << "← →" << reset() << " Prev/Next preset\n\n";

    std::cout << "Config: " << brightYellow() << "~/.config/chadvis-projectm-qt/config.toml"
              << reset() << "\n"
              << "Logs: " << brightYellow() << "~/.cache/chadvis-projectm-qt/logs/" << reset()
              << "\n\n"
              << "Docs: " << brightBlue() << "https://github.com/Nsomnia/chadvis-projectm-qt"
              << reset() << "\n"
              << dim() << "Or don't. We're not your mom." << reset() << "\n\n";
}

} // namespace vc
