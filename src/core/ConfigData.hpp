/**
 * @file ConfigData.hpp
 * @brief POD config structs, kept separate from the logic classes so headers stay
 * lean and nothing goes circular.
 */

#pragma once
#include <filesystem>
#include <string>
#include <vector>
#include "util/Types.hpp"

namespace vc {

namespace fs = std::filesystem;

// Karaoke configuration
struct KaraokeConfig {
    bool enabled{true}; // Force enabled default
    std::string fontFamily{"Arial"};
    u32 fontSize{32};
    bool bold{true};
    Color activeColor{Color::yellow()};
    Color inactiveColor{Color::white()};
    Color shadowColor{Color::black()};
    f32 yPosition{0.5f}; // Center it for visibility testing (was 0.85f)
};

// Text overlay element configuration
struct OverlayElementConfig {
    std::string id;
    std::string text;
    Vec2 position{0.5f, 0.5f};
    u32 fontSize{32};
    Color color{Color::white()};
    f32 opacity{1.0f};
    std::string animation{"none"};
    f32 animationSpeed{1.0f};
    std::string anchor{"left"}; // left, center, right
    bool visible{true};
};

// The [overlay] section: master switch plus ordered element list.
// `enabled` is parsed and round-trips, but no consumer reads it yet (OverlayBridge
// keeps its own JSON store), so `false` does not hide anything on screen.
struct OverlayConfig {
    bool enabled{true};
    std::vector<OverlayElementConfig> elements;
};

// Video encoding settings: the OUTPUT file. A recording has no input file, only a
// PCM stream on AudioQueue that the encoder converts into what is written here.
struct VideoEncoderConfig {
    std::string codec{"libx264"};
    u32 crf{18};
    std::string preset{"medium"};
    std::string pixelFormat{"yuv420p"};
    u32 width{1920};
    u32 height{1080};
    u32 fps{60};

    std::string codecName() const {
        return codec;
    }
    std::string presetName() const {
        return preset;
    }
    // Keyframe interval. 0 = let the encoder choose (VideoRecorderFFmpeg.cpp
    // substitutes fps * 2). Written to `[recording.video] gop_size`.
    u32 gopSize{0};
    // 0 disables B-frames, which is what every test fixture sets and what both
    // codecs report (has_b_frames == 0) anyway. `[recording.video] b_frames`.
    u32 bFrames{0};
};

// Audio encoding settings.
// `sampleRate` and `channels` are the ENCODER'S OUTPUT spec, not the source's:
// EncoderSettings::fromConfig copies them, VideoRecorderFFmpeg::initAudioStream
// sets `audioCodecCtx_->sample_rate`, and swr_alloc_set_opts2 takes the same value
// as the resampler OUT rate. 48000 means "write a 48 kHz track", whatever came in.
struct AudioEncoderConfig {
    std::string codec{"aac"};
    u32 bitrate{320};

    std::string codecName() const {
        return codec;
    }
    // Written to `[recording.audio] sample_rate`. Not `[audio] sample_rate`,
    // which is a different table describing the playback device
    // (AudioConfig::sampleRate) -- see parseAudio.
    u32 sampleRate{48000};
    // `[recording.audio] channels`. Capped at 2: AudioFrame is stereo-only, so a
    // wider sink could not reach a consumer intact.
    u32 channels{2};
};

// Recording configuration
struct RecordingConfig {
    bool enabled{true};
    bool autoRecord{false};
    bool recordEntireSong{false};
    bool restartTrackOnRecord{false};
    bool stopAtTrackEnd{false};
    fs::path outputDirectory;
    std::string defaultFilename{"chadvis-projectm-qt_{date}_{time}"};
    std::string container{"mp4"};
    // `[recording] quantum_frames`: frames one render job gets per interleave turn.
    // 8 matches `kDefaultQuantumFrames` (~250 ms at 31.4 ms/frame, which bounds
    // cancel latency); 1 is the live value. Duplicating the literal rather than
    // including the recorder header keeps ConfigData a leaf — `TestConfigLoader`
    // pins the two. Nothing reads it yet; wiring it is T0402(b), blocked on T0397.
    u32 quantumFrames{8};
    VideoEncoderConfig video;
    AudioEncoderConfig audio;
};

// Visualizer configuration
struct VisualizerConfig {
    fs::path presetPath;
    u32 width{1920};
    u32 height{1080};
    u32 fps{60};
    f32 beatSensitivity{1.0f};
    u32 presetDuration{30};
    u32 smoothPresetDuration{5};
    f32 hardCutSensitivity{1.0f}; // Sensitivity for hard cuts
    bool aspectCorrection{true};
    bool shufflePresets{true};
    std::string forcePreset{};
    bool useDefaultPreset{false};
    u32 meshX{32}; // Grid size X
    u32 meshY{24}; // Grid size Y
    std::vector<fs::path> texturePaths;
};

// Audio configuration
struct AudioConfig {
    std::string device{"default"};
    u32 bufferSize{2048};
    u32 sampleRate{44100};
};

// UI configuration
struct UIConfig {
    // "material" for a fresh install (T0190); an existing config still says
    // "dark", which Theme.qml maps to chadvis-dark, so upgrades look unchanged.
    // Changing this default must NOT migrate anyone.
    std::string theme{"material"};
    bool showPlaylist{true};
    bool showPresets{true};
    bool showDebugPanel{false};
    Color backgroundColor{Color::black()};
    Color accentColor{Color::fromHex("#00FF88")};

    // Sidebar & layout persistence
    std::string expandedPanel{"playback"};  // Which accordion panel is expanded
    i32 sidebarWidth{280};                  // Desktop sidebar width in px
    bool drawerOpen{false};                 // Mobile drawer open state
};

// Keyboard shortcuts
struct KeyboardConfig {
    std::string playPause{"Space"};
    std::string nextTrack{"N"};
    std::string prevTrack{"P"};
    std::string toggleRecord{"R"};
    std::string toggleFullscreen{"F"};
    std::string nextPreset{"Right"};
    std::string prevPreset{"Left"};
};

enum class SunoDownloadFormat {
    MP3,
    WAV
};

struct SunoConfig {
    // Non-secret install identity sent as the Device-Id header (plain UUID).
    std::string deviceId;
    // Legacy Clerk credentials, PARSE-ONLY (the serializer never expands their
    // table, so nothing can write them out). SunoClient migrates them into
    // CredentialStore once; the next save drops them, with a warning at parse.
    std::string token;
    std::string cookie;
    fs::path downloadPath;
    bool autoDownload{false};
    bool saveLyrics{true};
    bool embedMetadata{true};
    SunoDownloadFormat downloadFormat{SunoDownloadFormat::MP3};

    // Debugging
    bool debugLyrics{false};
    fs::path debugLyricsFile;
};

} // namespace vc
