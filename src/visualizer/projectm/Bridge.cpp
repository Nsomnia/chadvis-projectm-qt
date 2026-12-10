#include "Bridge.hpp"
#include "core/Config.hpp"
#include "core/Logger.hpp"
#include "util/FileUtils.hpp"

namespace vc::pm {

static void presetSwitchRequested(bool is_hard_cut, void* user_data) {
    auto* bridge = static_cast<Bridge*>(user_data);
    if (bridge) {
        LOG_DEBUG("Bridge: presetSwitchRequested (hard_cut={})", is_hard_cut);
        bridge->nextPreset(true);
    }
}

Bridge::Bridge(PresetManager& presetManager) : presetManager_(presetManager) {
    playlist_.switched.connect([this](bool hard, u32 index) { onPlaylistSwitched(hard, index); });
}

Bridge::~Bridge() { shutdown(); }

Result<void> Bridge::init(const ProjectMConfig& config) {
    LOG_INFO("Bridge: Initializing projectM components");

    if (isInitialized()) shutdown();

    EngineConfig eCfg;
    eCfg.width = config.width;
    eCfg.height = config.height;
    eCfg.fps = config.fps;
    eCfg.beatSensitivity = config.beatSensitivity;
    eCfg.meshX = config.meshX;
    eCfg.meshY = config.meshY;
    eCfg.presetDuration = config.presetDuration;
    eCfg.transitionDuration = config.transitionDuration;
    eCfg.hardCutSensitivity = config.hardCutSensitivity;
    eCfg.aspectCorrection = config.aspectCorrection;
    eCfg.texturePaths = config.texturePaths;

    auto res = engine_.init(eCfg);
    if (!res) return res;

    if (!playlist_.init(engine_.handle())) {
        return Result<void>::err("Failed to initialize native playlist");
    }
    playlist_.setShuffle(config.shufflePresets);

    projectm_set_preset_switch_requested_event_callback(engine_.handle(), &presetSwitchRequested,
                                                        this);

    presetManager_.presetChanged.connect(
            [this](const PresetInfo* p) { onPresetManagerChanged(p); });

    if (auto result = scanPresets(config.presetPath); !result) {
        return result;
    }
    // Application loads favourites/blacklist BEFORE the async scan: the worker
    // snapshots the name sets at request time, so a scan without them publishes a
    // generation that clobbers every favourite.

    if (config.useDefaultPreset) {
        engine_.setPresetDuration(0);
    } else if (!config.forcePreset.empty()) {
        // The shared manager's scan may still be in flight; selectByName stores a
        // pending name the worker applies at publish. Initial playback order needs
        // no manager call: the engine playlist starts at position 0 and
        // onPlaylistSwitched back-fills the selection.
        presetManager_.selectByName(config.forcePreset);
    }

    return Result<void>::ok();
}

void Bridge::shutdown() {
    playlist_.shutdown();
    engine_.shutdown();
}

void Bridge::abandon() {
    // T0026: no usable GL context, so leak both handles rather than run their
    // destroy paths (Engine::abandon(), Playlist::abandon()). Issues no calls.
    playlist_.abandon();
    engine_.abandon();
}

Result<void> Bridge::scanPresets(const fs::path& path) {
    bool playlistEmpty = !playlist_.handle() || playlist_.size() == 0;

    if (path == lastPresetPath_ && !playlistEmpty) {
        return Result<void>::ok();
    }

    // The manager is shared with QML and its scan belongs to its worker: never walk
    // synchronously here. scanAsync coalesces with an in-flight walk and falls back
    // to synchronous only with no publish context (the standalone/test shape).
    if (presetManager_.empty() && !presetManager_.scanInFlight()) {
        presetManager_.scanAsync(path, true);
    }

    LOG_INFO("Bridge: Scanning presets in '{}'", path.string());

    if (playlist_.handle() && (playlistEmpty || path != lastPresetPath_)) {
        playlist_.clear();
        u32 added = playlist_.addPath(path.string(), true);
        if (added > 0) {
            playlist_.sort();
        }
        LOG_INFO("Bridge: Native playlist populated with {} items", added);
    }

    lastPresetPath_ = path;
    return Result<void>::ok();
}

void Bridge::syncState() {
    if (!isInitialized()) return;

    {
        std::lock_guard<std::mutex> lock(loadMutex_);
        if (!pendingLoadPath_.empty()) {
            // Raise only on the false edge. The flag spans frame boundaries, so
            // true:success:true over two back-to-back loads would be a lie. The
            // renderer reads presetLoading_ at the TOP of a frame, so the raise must
            // precede the load, and the lowered edge lands on the next frame.
            if (!presetLoadingPending_) {
                presetLoadingPending_ = true;
                presetLoading.emitSignal(true);
            }
            engine_.loadPreset(pendingLoadPath_, !pendingSmooth_);
            // The flag stays raised through the remainder of this frame; the
            // clear arrives when the next frame's syncState runs with no new load
            // pending. That is the precise shape the "clear to black while
            // loading" branch needs: the current frame reads true, the next
            // reads false.
            pendingLoadPath_.clear();
        } else if (presetLoadingPending_) {
            presetLoadingPending_ = false;
            presetLoading.emitSignal(false);
        }
    }

    int pos = pendingPosition_.exchange(-1);
    if (pos != -1) {
        playlist_.setPosition(static_cast<u32>(pos), !pendingSmooth_);
    }

    if (pendingNext_.exchange(false)) {
        playlist_.next(!pendingSmooth_);
    }
    if (pendingPrev_.exchange(false)) {
        playlist_.previous(!pendingSmooth_);
    }
    if (pendingRandom_.exchange(false)) {
        if (playlist_.size() > 0) {
            std::uniform_int_distribution<u32> dist(0, playlist_.size() - 1);
            playlist_.setPosition(dist(rng_), !pendingSmooth_);
        }
    }

    if (pendingLockChange_.exchange(false)) {
        engine_.setPresetLocked(pendingLock_);
    }
}

void Bridge::nextPreset(bool smooth) {
    pendingSmooth_ = smooth;
    pendingNext_ = true;
}

void Bridge::previousPreset(bool smooth) {
    pendingSmooth_ = smooth;
    pendingPrev_ = true;
}

void Bridge::randomPreset(bool smooth) {
    pendingSmooth_ = smooth;
    pendingRandom_ = true;
}

void Bridge::lockPreset(bool locked) {
    presetLocked_ = locked;
    pendingLock_ = locked;
    pendingLockChange_ = true;
}

std::string Bridge::currentPresetName() const {
    const auto* p = presetManager_.current();
    return p ? p->name : "None";
}

void Bridge::onPresetManagerChanged(const PresetInfo* preset) {
    if (!preset || syncingFromNative_) return;

    if (playlist_.handle() && playlist_.size() > 0) {
        for (u32 i = 0; i < playlist_.size(); ++i) {
            if (fs::path(playlist_.itemAt(i)) == preset->path) {
                pendingPosition_ = static_cast<int>(i);
                pendingSmooth_ = false;
                return;
            }
        }
    }

    std::lock_guard<std::mutex> lock(loadMutex_);
    pendingLoadPath_ = preset->path.string();
    pendingSmooth_ = false;
}

void Bridge::onPlaylistSwitched(bool is_hard_cut, u32 index) {
    std::string path = playlist_.itemAt(index);
    if (path.empty()) return;

    fs::path p(path);
    std::string name = p.stem().string();

    syncingFromNative_ = true;
    presetManager_.selectByName(name);
    syncingFromNative_ = false;

    presetChanged.emitSignal(name);
}

} // namespace vc::pm
