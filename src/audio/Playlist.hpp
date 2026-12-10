#pragma once
// Playlist.hpp - track queue management. Because shuffle algorithms are surprisingly
// controversial.
//
// Read API hands out *values* only: scalar queries, one copied PlaylistItem, or an owned
// { items, currentIndex } snapshot. There is deliberately no `const vector<PlaylistItem>&`
// accessor: the one that existed returned a reference into live storage, so any later
// addFile()/removeAt() invalidated it under every caller, and the list model's persistent
// QModelIndex bracket, a re-entrant slot, and a "read two items consistently" query all
// need a stable handle. (PresetManager's Snapshot/PresetView uses the same reasoning.)
// A copied item is cheap -- a few strings and integers -- so itemAt() is O(1) and snapshot()
// is O(n) only where a whole list was asked for; bridges paint per cell via itemAt(), so a
// repaint does not become O(n^2).
//
// Threading: single-threaded by contract, and enforced. A mutex is deliberately absent:
// it would only cover items_ for the microseconds a reader holds it, while what dangles --
// a model's persistent index and its begin/end bracket, a slot reading state mid-emission --
// is unprotectable by any lock in this class, and a lock would replace a loud failure with
// false confidence. So the ctor captures the owning thread and every public method asserts
// it: an off-thread caller gets a log line in release and an abort in debug instead of a
// heisenbug three frames later. onOwnerThread() is public so the contract can be asserted
// without tripping the abort. A second thread would have to genuinely need the playlist for
// a mutex to become right, and nothing does: the audio callback touches only the engine's
// scratch buffer and queue, QMediaPlayer signals arrive on the GUI thread, and src/recorder/
// does not reference Playlist at all.
#include "util/Types.hpp"
#include "util/Signal.hpp"
#include "analysis/MediaMetadata.hpp"
#include <optional>
#include <random>
#include <thread>
#include <vector>

namespace vc {

struct PlaylistItem {
    fs::path path;
    std::string url;
    bool isRemote{false};
    MediaMetadata metadata;
    std::string lyricsPath;  // Path to external .lrc file
    // Helper to get title for fuzzy matching
    std::string title() const { return metadata.title.empty() ? path.stem().string() : metadata.title; }
};

enum class RepeatMode {
    Off,
    One,
    All
};

class Playlist {
public:
    /// Owned, self-consistent view of the whole queue. Remains valid and
    /// readable for as long as the caller holds it, no matter what the live
    /// Playlist does afterwards — that is the point of it.
    struct Snapshot {
        std::vector<PlaylistItem> items;
        std::optional<usize> currentIndex;

        [[nodiscard]] bool empty() const { return items.empty(); }
        [[nodiscard]] usize size() const { return items.size(); }
    };

    Playlist();

    // Modification
    void addFile(const fs::path& path);
    void addUrl(const std::string& url, const std::string& title = "");
    void addFiles(const std::vector<fs::path>& paths);
    void removeAt(usize index);
    void clear();
    void move(usize from, usize to);

    // Navigation
    [[nodiscard]] std::optional<usize> currentIndex() const;
    [[nodiscard]] std::optional<PlaylistItem> currentItem() const;
    [[nodiscard]] std::optional<PlaylistItem> itemAt(usize index) const;
    [[nodiscard]] Snapshot snapshot() const;

    bool next();
    bool previous();
    /**
     * The index next() would select, without selecting it. Mirrors next() branch for branch
     * so a consumer can pre-load exactly the track that will play. The one case it cannot
     * answer is the shuffle wrap under Repeat::All, where next() regenerates the permutation:
     * it returns nullopt rather than guessing, and a caller that pre-loads must treat nullopt
     * as "no pre-load", because a wrong guess plays the wrong track while a missing one only
     * costs a decoder warm-up. Repeat::One re-emits the current index by design, and the peek
     * reports it too -- pre-loading the same track is what a replay wants.
     */
    [[nodiscard]] std::optional<usize> peekNextIndex() const;
    /**
     * Begin playback: select the first track, or the first entry of the shuffled traversal
     * -- pinning the start to index 0 under shuffle would begin mid-permutation and never
     * play the entry before it in that pass. A no-op once something is selected.
     */
    bool startPlayback();

    bool jumpTo(usize index);

    // Playback modes
    [[nodiscard]] bool shuffle() const;
    void setShuffle(bool enabled);

    [[nodiscard]] RepeatMode repeatMode() const;
    void setRepeatMode(RepeatMode mode);
    void cycleRepeatMode();

    // Queries
    [[nodiscard]] usize size() const;
    [[nodiscard]] bool empty() const;

    // Persistence
    [[nodiscard]] Result<void> saveM3U(const fs::path& path) const;
    Result<void> loadM3U(const fs::path& path);

    /// True when the calling thread constructed this Playlist. Public so the contract can be
    /// asserted without tripping the abort in assertOwnerThread().
    [[nodiscard]] bool onOwnerThread() const noexcept;

    // ── Signal contract ──
    // `changed` fires on any structural or mode change: "re-read everything", with no claim
    // about which item is current. `currentChanged` fires exactly when the resolved item
    // changes: next()/previous()/jumpTo() always (subject to Repeat::One below);
    // removeAt() only when the removed item WAS current, because removing below it renumbers
    // the selection while the selected track and its prepared successor are unchanged --
    // consumers driven by the index itself (PlaylistBridge) follow their own model
    // notifications; clear() only when there was a selection; move() never, since it tracks
    // the moved item so the selection is preserved by construction; addFile()/addUrl() never.
    //
    // The payload is std::optional<usize> on purpose: the previous Signal<usize> had no value
    // meaning "no current item", which is why removeAt() and clear() used to drop the
    // notification and the engine kept playing a deleted track.
    //
    // Repeat::One re-emits the same index -- a replay request, not a transition, so it is not
    // a contract violation.
    //
    // Every emit site mutates fully before emitting, so a re-entrant slot reading
    // itemAt()/currentItem()/snapshot() sees the settled state. Pinned by
    // tests/unit/audio/test_Playlist.cpp.
    Signal<> changed;
    Signal<std::optional<usize>> currentChanged;
    Signal<usize> itemAdded;
    Signal<usize> itemRemoved;

private:
    void assertOwnerThread(const char* callSite) const;

    void regenerateShuffleOrder();
    usize shuffleIndexToReal(usize shuffleIdx) const;
    usize realIndexToShuffle(usize realIdx) const;

    std::vector<PlaylistItem> items_;
    std::optional<usize> currentIndex_;

    bool shuffle_{false};
    std::vector<usize> shuffleOrder_;
    usize shufflePosition_{0};

    RepeatMode repeatMode_{RepeatMode::Off};
    std::mt19937 rng_;

    /// The thread that constructed this Playlist; every public method asserts against it.
    /// Const and captured in the ctor, so moving to another thread carries the *original*
    /// owner and trips the assert rather than re-homing silently. Not a constexpr token:
    /// std::thread::id is not a literal type in libc++ or libstdc++, so an "unowned"
    /// identity cannot be written portably. The member has exactly one value for the
    /// object's lifetime -- there is no default or "not yet owned" state.
    const std::thread::id ownerThread_;
};

} // namespace vc
