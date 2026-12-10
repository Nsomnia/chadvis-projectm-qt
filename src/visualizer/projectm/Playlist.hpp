#pragma once
/**
 * @file Playlist.hpp
 * @brief native projectM v4 playlist wrapper.
 */

#include "projectM-4/playlist.h"
#include <filesystem>
#include <string>
#include <vector>
#include "util/Signal.hpp"
#include "util/Types.hpp"

namespace fs = std::filesystem;

namespace vc::pm {

/// Wraps the projectm_playlist_handle.
class Playlist {
public:
    Playlist();
    ~Playlist();

    // Non-copyable
    Playlist(const Playlist&) = delete;
    Playlist& operator=(const Playlist&) = delete;

    /// Initialize the playlist for a given engine handle.
    bool init(projectm_handle engine);

    /// Clean up the playlist.
    void shutdown();

    /**
     * @brief Drop the handle without destroying it (T0026).
     *
     * Teardown with no usable GL context: the native destroy path may reach
     * core state whose GL objects are deliberately leaked. The handle leaks.
     */
    void abandon();

    /// Clear all items from the playlist.
    void clear();

    /// Add a path (file or directory) to the playlist.
    u32 addPath(const std::string& path, bool recursive = true);

    /// Sort the playlist.
    void sort();

    /// Set whether to shuffle.
    void setShuffle(bool enabled);

    /// Play the next preset.
    void next(bool immediate = false);

    /// Play the previous preset.
    void previous(bool immediate = false);

    /// Set the current position in the playlist.
    void setPosition(u32 index, bool immediate = false);

    /// Get the number of items in the playlist.
    u32 size() const;

    /// Get the item path at a given index.
    std::string itemAt(u32 index) const;

    /// Get the underlying handle.
    projectm_playlist_handle handle() {
        return handle_;
    }

    /**
     * @brief Signal emitted when the preset is switched by the native playlist.
     * Params: (is_hard_cut, index)
     */
    Signal<bool, u32> switched;

private:
    static void onSwitched(bool is_hard_cut,
                           unsigned int index,
                           void* user_data);

    projectm_playlist_handle handle_{nullptr};
};

} // namespace vc::pm
