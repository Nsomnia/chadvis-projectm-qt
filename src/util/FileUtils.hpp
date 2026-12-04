#pragma once
// FileUtils.hpp - filesystem and formatting helpers (paths, sizes, durations).
// Not config parsing/serialization, audio, or UI.

#include "Types.hpp"
#include "Result.hpp"
#include <QString>
#include <cstddef>
#include <vector>
#include <set>

namespace vc::file {

// Get standard paths
fs::path configDir();          // ~/.config/chadvis-projectm-qt
fs::path dataDir();            // ~/.local/share/chadvis-projectm-qt
fs::path cacheDir();           // ~/.cache/chadvis-projectm-qt
fs::path presetsDir();         // /usr/share/projectM/presets or similar

// Ensure directory exists
[[nodiscard]] Result<void> ensureDir(const fs::path& path);

// Read entire file to string
[[nodiscard]] Result<std::string> readText(const fs::path& path);

// Write string to file (atomic)
[[nodiscard]] Result<void> writeText(const fs::path& path, std::string_view content);

// Read binary file
[[nodiscard]] Result<std::vector<u8>> readBinary(const fs::path& path);

// List files with an extension filter.
// Walks are bounded (T0034): `maxDepth` counts levels below `dir`, `maxEntries`
// caps entries VISITED (the cost is traversal). Hitting either stops the walk and
// logs which bound; a truncated scan is reported, never silent.
std::vector<fs::path> listFiles(const fs::path& dir,
                                 const std::set<std::string>& extensions = {},
                                 bool recursive = false,
                                 int maxDepth = 16,
                                 std::size_t maxEntries = 200000);

// Supported audio extensions
inline const std::set<std::string> audioExtensions = {
    ".mp3", ".flac", ".ogg", ".opus", ".wav", ".m4a", ".aac", ".wma"
};

// Supported video extensions (for output)
inline const std::set<std::string> videoExtensions = {
    ".mp4", ".mkv", ".webm", ".avi", ".mov"
};

// Preset extensions
inline const std::set<std::string> presetExtensions = {
    ".milk", ".prjm", ".milk7", ".milkdrop"
};

// Generate unique filename (avoids overwriting)
fs::path uniquePath(const fs::path& desired);

/// Hard ceiling on a sanitizeFilename() result in bytes, extension included.
/// 255 bytes is NAME_MAX on ext4/APFS and 255 UTF-16 units on Win32; UTF-8 is
/// never shorter than UTF-16, so one byte budget bounds all three. Public because
/// the boundary is contract, not implementation detail.
inline constexpr std::size_t maxFilenameBytes = 255;

/// Reduce arbitrary text to ONE path component, deterministically. The result is
/// always non-empty and safe to append to a directory (`dir / x` cannot escape).
///
/// Policy, in order (rationale per step in the implementation):
///   1. UTF-8 decode + NFC, so composed and decomposed spellings of a title give
///      byte-identical names (APFS/NTFS compare normalized and would otherwise
///      treat them as one file).
///   2. Replace '/', '\\', C0 controls (incl. NUL), DEL and "*?"><|: with '_', and a
///      standalone dot component ("..") with as many '_' as it had dots.
///   3. Trim trailing spaces/dots from the whole name and from the stem
///      separately: Win32 strips them before matching the reserved list, so
///      "CON .mp3" arrives as "CON".
///   4. Truncate to maxFilenameBytes on a UTF-8 boundary, never mid-sequence.
///   5. Prefix '_' if the final stem is a Win32 reserved device name (checked
///      after truncation, since "COM11" -> "COM1" creates one).
///
/// It sanitizes ONE component only: a name assembled from several remote pieces
/// must have every piece sanitized, or the assembled name passed through here last
/// (SunoDownloader.cpp interpolates a raw `clip.id` after sanitizing the title).
std::string sanitizeFilename(const std::string& name);

// Human-readable file size
std::string humanSize(std::uintmax_t bytes);

// Human-readable file size (QString overload for QML bridges)
QString humanSizeQString(vc::u64 bytes);

// Format duration as HH:MM:SS (zero-padded hours) or MM:SS
std::string formatDuration(Duration dur);

// Format duration as H:MM:SS (non-zero-padded hours) or M:SS (QString for QML bridges)
QString formatDurationQString(vc::i64 ms);

// Format milliseconds as SRT subtitle timecode: HH:MM:SS,mmm (negative clamps to 00:00:00,000)
QString srtTimecode(qint64 milliseconds);

// Parse duration from string
std::optional<Duration> parseDuration(std::string_view str);

} // namespace vc::file