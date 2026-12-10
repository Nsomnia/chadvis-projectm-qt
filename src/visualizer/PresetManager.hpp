/**
 * @file PresetManager.hpp
 * @brief Preset browsing, searching and selection. Scanning is delegated to
 * PresetScanner, persistence to PresetPersistence.
 *
 * @section Threading
 * A real preset library is thousands of stat()s plus a parse each — far too slow
 * for the GUI thread. Two entry points for two kinds of caller: `scan()` /
 * `rescan()` stay synchronous for callers that need the result immediately
 * (pm::Bridge fills a native playlist right after scanning); `scanAsync()` /
 * `rescanAsync()` hand the walk to a worker and publish on the thread that called
 * `setPublishContext()`.
 *
 * Worker: a `vc::JThread` parked on a condition variable (the
 * `VideoRecorderThread` shape), not a QThread + moved QObject, because
 * PresetManager is a plain value member of `pm::Bridge` and a single blocking walk
 * needs no event loop. The hand-off is
 * `QMetaObject::invokeMethod(context, lambda, Qt::QueuedConnection)`.
 *
 * @section Invalidation strategy — shared generations
 * Never clear or refill a published vector: QML may hold `const PresetInfo*` into
 * it. Every scan builds a new vector and swaps it in, and setFavorite /
 * setBlacklisted copy-on-write through the same swap, so a `Snapshot` (shared
 * ownership of one generation) or `PresetView` (pinned query result) always reads
 * valid storage and needs no lock to iterate.
 *
 * Thread-affinity contract:
 * - Only the publishing thread mutates the list, selection/history or the
 *   favourite/blacklist name sets; `scanAsync()` snapshots those on the calling
 *   thread, so the worker reads its own copies.
 * - The worker never touches published state; it fills a private vector.
 * - `mutex_` guards the generation hand-off (a reader must never see a half-swapped
 *   vector) and the worker handshake. Never held while scanning or emitting.
 * - `current()` and `presetChanged` hand out *borrowed* pointers, valid until the
 *   next publish; hold a Snapshot (`allPresets()` and friends) to survive a rescan.
 */

#pragma once
#include <condition_variable>
#include <memory>
#include <mutex>
#include <random>
#include <set>
#include <string>
#include <vector>
#include "PresetData.hpp"
#include "util/JThread.hpp"
#include "util/Result.hpp"
#include "util/Signal.hpp"

class QObject;

namespace vc {

class PresetManager {
public:
    using PresetList = std::vector<PresetInfo>;

    /// Shared ownership of one published generation.
    /// Pinned storage is never moved, resized or freed while a Snapshot lives, so
    /// its `const PresetInfo*` stay valid across rescans, and flags are immutable
    /// (setFavorite/setBlacklisted copy-on-write). The only in-place write is the
    /// play count, read through fresh queries rather than a kept Snapshot.
    using Snapshot = std::shared_ptr<const PresetList>;

    /// One filtered, ordered result plus the generation it borrows; dropping the
    /// view releases the generation, which is what makes `items` safe to hold.
    struct PresetView {
        Snapshot generation;
        std::vector<const PresetInfo*> items;

        [[nodiscard]] usize size() const { return items.size(); }
        [[nodiscard]] bool empty() const { return items.empty(); }
    };

    PresetManager();
    ~PresetManager();
    PresetManager(const PresetManager&) = delete;
    PresetManager& operator=(const PresetManager&) = delete;

    // Scanning — synchronous, for callers that need the result immediately. A
    // failed scan keeps the published generation: a vanished directory must not
    // silently empty a working library.
    Result<void> scan(const fs::path& directory, bool recursive = true);
    void rescan();
    void clear();

    // Scanning — off-thread, for GUI callers
    /// Thread that receives scan results via a queued invocation; must outlive
    /// this manager (or be cleared first). With no context, scanAsync() falls back
    /// to the synchronous scan() so a headless caller still gets a filled manager.
    void setPublishContext(QObject* context);

    /// Queues a scan and returns immediately.
    /// @return false when coalesced into an in-flight scan (at most one follow-up
    ///         pending, so a rescan button cannot pile up work) or rejected during
    ///         shutdown.
    bool scanAsync(const fs::path& directory, bool recursive = true);

    /// scanAsync() for the last directory handed to scan()/scanAsync().
    /// @return false when no directory is known yet.
    bool rescanAsync();

    /// True while a scan is queued or executing on the worker. The result may
    /// not be published yet.
    [[nodiscard]] bool scanInFlight() const;

    /// Blocks until the worker finishes every scan it was given. The hand-off is a
    /// queued event, so the result may still be invisible. Shutdown and tests only;
    /// never from the worker.
    void waitForScan();

    // Access
    [[nodiscard]] usize count() const;
    [[nodiscard]] usize activeCount() const;
    [[nodiscard]] bool empty() const;

    [[nodiscard]] Snapshot allPresets() const;
    [[nodiscard]] PresetView activePresets() const;
    [[nodiscard]] PresetView favoritePresets() const;
    [[nodiscard]] PresetView blacklistedPresets() const;
    [[nodiscard]] std::vector<std::string> categories() const;

    // Selection
    /// Borrowed pointer into the published generation, valid until the next
    /// publish, null when nothing is selected. allPresets() survives a rescan.
    const PresetInfo* current() const;
    usize currentIndex() const { return currentIndex_; }

    bool selectByIndex(usize index);
    bool selectByName(const std::string& name);
    bool selectByPath(const fs::path& path);
    bool selectRandom();
    bool selectNext();
    bool selectPrevious();

    // Pending preset
    void setPendingPreset(const std::string& name) { pendingPresetName_ = name; }
    const std::string& pendingPreset() const { return pendingPresetName_; }
    void clearPendingPreset() { pendingPresetName_.clear(); }

    // Favorites & Blacklist
    void setFavorite(usize index, bool favorite);
    void setBlacklisted(usize index, bool blacklisted);
    void toggleFavorite(usize index);
    void toggleBlacklisted(usize index);

    // Search
    [[nodiscard]] PresetView search(const std::string& query) const;
    [[nodiscard]] PresetView byCategory(const std::string& category) const;

    // Persistence
    Result<void> loadState(const fs::path& path);
    Result<void> saveState(const fs::path& path) const;

    // Signals
    Signal<const PresetInfo*> presetChanged;
    Signal<> listChanged;
    /// An async scan failed. Published on the publishing thread; the previous list
    /// is untouched.
    Signal<std::string> scanFailed;

private:
    struct ScanRequest {
        fs::path directory;
        bool recursive{true};
        std::set<std::string> favoriteNames;
        std::set<std::string> blacklistedNames;
    };

    struct ScanOutcome {
        PresetList presets;
        std::string error; ///< Empty on success.
    };

    void scanWorkerMain(StopToken stopToken);
    void deliverScanResult(ScanOutcome&& outcome);
    void applyScanOutcome(ScanOutcome&& outcome);
    void finishPostedScan(bool publishing);
    void publishGeneration(PresetList&& scanned);
    void applyPendingSelection();
    void stopScanWorker();

    [[nodiscard]] Snapshot currentGeneration() const;
    [[nodiscard]] bool hasPublishContext() const;
    /// The published generation, for the publishing thread's own mutations.
    PresetList& liveList() { return *presets_; }

    // Published state — only the publishing thread mutates it. `presets_` is
    // replaced wholesale, never resized in place.
    std::shared_ptr<PresetList> presets_;
    usize currentIndex_{0};
    fs::path scanDirectory_;

    std::vector<usize> history_;
    usize historyPosition_{0};

    std::set<std::string> favoriteNames_;
    std::set<std::string> blacklistedNames_;
    std::string pendingPresetName_;

    std::mt19937 rng_{std::random_device{}()};

    // Worker handshake. `presets_` is read under this mutex only for the
    // hand-off; the worker never dereferences it.
    mutable std::mutex mutex_;
    std::condition_variable scanSignal_;
    JThread scanWorker_;
    QObject* publishContext_{nullptr};
    bool stopping_{false};
    bool scanRequested_{false};
    bool scanRunning_{false};
    // True between the worker posting its result and the publishing thread applying
    // it. Without this third state, a rescan in that window would start a second
    // concurrent walk and break the "one walk plus one follow-up" guarantee.
    // Cleared by applyScanOutcome. Deliberately does NOT gate waitForScan(), which
    // returns once the walk is done and posted; gating it would deadlock a caller
    // that blocks then spins an event loop.
    bool scanPublishing_{false};
    ScanRequest pendingScan_;
};

} // namespace vc
