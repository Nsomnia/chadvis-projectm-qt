/**
 * @file Config.hpp
 * @brief Configuration singleton. Parsing is delegated to ConfigParsers, file I/O
 * to ConfigLoader.
 *
 * @section Thread safety (T0022)
 * All access is main-thread affine: the thread that first calls instance() owns the
 * object, and every mutating path asserts that affinity in debug builds
 * (assertAffinity()). Workers copy what they need on the main thread; nothing in
 * the tree reads or writes a section from another thread.
 * - Reads use the const accessors (audio(), ui(), ...) and never mark dirty.
 * - Writes use the *Mut() accessors, which mark dirty and assert affinity. The
 *   distinct names are why a plain read cannot silently select a mutable overload
 *   (before T0022 every read did, so isDirty() was always true at quit).
 * - `mutex_` still serializes the file-backed paths as defence in depth; the dirty
 *   flag is atomic because quit-time save() reads it while QML getters read.
 */

#pragma once
#include <atomic>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>
#include "ConfigData.hpp"
#include "util/Result.hpp"

namespace vc {

class Config {
public:
    static Config& instance();

    [[nodiscard]] Result<void> load(const fs::path& path);
    [[nodiscard]] Result<void> save(const fs::path& path) const;
    [[nodiscard]] Result<void> loadDefault();

    fs::path configPath() const { return configPath_; }
    bool debug() const { return debug_; }
    void setDebug(bool v) {
        assertAffinity();
        debug_ = v;
        markDirty();
    }

    // True when the caller's thread owns the config (the first instance() caller).
    // Exposed so tests can pin the affinity contract without tripping the assert.
    [[nodiscard]] bool onConfigThread() const {
        return std::this_thread::get_id() == owner_;
    }

    // Section accessors (const) -- the read path. Never marks dirty.
    const AudioConfig& audio() const { return audio_; }
    const VisualizerConfig& visualizer() const { return visualizer_; }
    const RecordingConfig& recording() const { return recording_; }
    const UIConfig& ui() const { return ui_; }
    const KeyboardConfig& keyboard() const { return keyboard_; }
    const SunoConfig& suno() const { return suno_; }
    const KaraokeConfig& karaoke() const { return karaoke_; }
    const OverlayConfig& overlay() const { return overlay_; }

    // Section write accessors (T0022), deliberately not overloads of the const
    // names: an overload pair made every plain read bind to the mutable one and mark
    // the config dirty (isDirty() was almost always true at quit). Distinct names
    // keep reads const and make every write visible to grep and review.
    AudioConfig& audioMut() {
        assertAffinity();
        markDirty();
        return audio_;
    }
    VisualizerConfig& visualizerMut() {
        assertAffinity();
        markDirty();
        return visualizer_;
    }
    RecordingConfig& recordingMut() {
        assertAffinity();
        markDirty();
        return recording_;
    }
    UIConfig& uiMut() {
        assertAffinity();
        markDirty();
        return ui_;
    }
    KeyboardConfig& keyboardMut() {
        assertAffinity();
        markDirty();
        return keyboard_;
    }
    SunoConfig& sunoMut() {
        assertAffinity();
        markDirty();
        return suno_;
    }
    KaraokeConfig& karaokeMut() {
        assertAffinity();
        markDirty();
        return karaoke_;
    }
    OverlayConfig& overlayMut() {
        assertAffinity();
        markDirty();
        return overlay_;
    }

    bool isDirty() const { return dirty_.load(std::memory_order_relaxed); }
    // const so save() (a const member, called on the singleton) can clear the
    // flag on a successful write; the flag is `mutable` for the same reason.
    void markClean() const { dirty_.store(false, std::memory_order_relaxed); }

private:
    // Owned by the thread that first calls instance(). Magic-static init publishes
    // `owner_` with a happens-before edge, so reading it there is race-free.
    Config() : owner_(std::this_thread::get_id()) {}

    // Debug-only enforcement of the affinity contract, called by every mutating
    // path. A violation is UB (std::string tears), not a benign stale read, so fail
    // loudly in debug/sanitizer builds.
    void assertAffinity() const;

    void markDirty() { dirty_.store(true, std::memory_order_relaxed); }

    friend class ConfigLoader;

    fs::path configPath_;
    bool debug_{false};

    AudioConfig audio_;
    VisualizerConfig visualizer_;
    RecordingConfig recording_;
    UIConfig ui_;
    KeyboardConfig keyboard_;
    SunoConfig suno_;
    KaraokeConfig karaoke_;
    OverlayConfig overlay_;

    std::thread::id owner_;

    // `mutable` so const save() can clear it (T0023: it never did, so the file was
    // rewritten on every quit).
    mutable std::atomic<bool> dirty_{false};

    mutable std::mutex mutex_;
};

#define CONFIG vc::Config::instance()

} // namespace vc
