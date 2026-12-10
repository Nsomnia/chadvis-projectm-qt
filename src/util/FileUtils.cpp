#include "FileUtils.hpp"
#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdlib>
#include <format>
#include <fstream>
#include <limits>
#include <regex>
#include <sstream>
#include <QByteArray>
#include <QCoreApplication>
#include <QStandardPaths>
#include <QString>
#include "core/Logger.hpp"

namespace vc::file {

namespace {

// Resolve a generic per-user base directory via QStandardPaths, then append the
// app directory ourselves. The Generic* locations are deliberate: they derive
// from the environment only (XDG_*, %APPDATA%) and never from the application
// name, so they are safe before QCoreApplication exists or is named.
fs::path genericBaseDir(QStandardPaths::StandardLocation location,
                        const fs::path& lastResort) {
    const QString base = QStandardPaths::writableLocation(location);
    if (base.isEmpty())
        return lastResort;
    return fs::path(base.toStdString()) / "chadvis-projectm-qt";
}

// Presets arrive with mixed-case extensions (.MILK, .Milk, .milk7), so fold the
// extension before lookup. Shared by directoryHoldsPresets() and listFiles() so
// the two probes cannot drift on case handling.
bool hasExtension(const fs::path& path,
                  const std::set<std::string>& extensions) {
    std::string ext = path.extension().string();
    if (ext.empty())
        return false;
    for (auto& c : ext)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return extensions.contains(ext);
}

// ── Preset directory probe ──
// True when `dir` holds a preset at its top level or exactly one level down: what
// a real pack looks like, and cheap enough to run on every start (the scan owns
// the full walk).
bool directoryHoldsPresets(const fs::path& dir) {
    std::error_code ec;
    if (!fs::is_directory(dir, ec))
        return false;

    const auto hasPreset = [](const fs::path& entry) {
        return hasExtension(entry, presetExtensions);
    };

    for (fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
         !ec && it != end; it.increment(ec)) {
        std::error_code entryEc;
        if (it->is_regular_file(entryEc) && hasPreset(it->path()))
            return true;
        if (it->is_directory(entryEc)) {
            for (fs::directory_iterator sub(it->path(),
                                           fs::directory_options::skip_permission_denied,
                                           ec),
                 subEnd;
                 !ec && sub != subEnd; sub.increment(ec)) {
                std::error_code subEc;
                if (sub->is_regular_file(subEc) && hasPreset(sub->path()))
                    return true;
            }
            if (ec)
                return false;
        }
    }
    return false;
}

// ── ByteSizeFormatter ──
// One 1024-ladder shared by humanSize()/humanSizeQString(); the wrappers own only
// output formatting.
struct ByteSizeComponent {
    double value;
    int unitIndex; // 0=B .. 4=TB
};

constexpr std::array<const char*, 5> kByteUnits = {"B", "KB", "MB", "GB", "TB"};

ByteSizeComponent byteSizeComponents(std::uintmax_t bytes) {
    int unit = 0;
    double size = static_cast<double>(bytes);
    while (size >= 1024.0 && unit < 4) {
        size /= 1024.0;
        ++unit;
    }
    return {size, unit};
}

// ── TimecodeFormatter ──
// One h/m/s decomposition shared by formatDuration()/formatDurationQString().
struct TimecodeComponents {
    long long hours;
    long long minutes;
    long long seconds;
};

TimecodeComponents timecodeComponents(long long totalMs) {
    const long long t = totalMs > 0 ? totalMs : 0;
    return {t / 3600000, (t % 3600000) / 60000, (t % 60000) / 1000};
}

// ── Filename safety ──
// Helpers for sanitizeFilename(); see that function for the policy.

/// Length in bytes of the UTF-8 sequence led by `lead`.
/// Returns 1 for ASCII, for a continuation byte (10xxxxxx) and for an invalid
/// lead byte, so a caller stepping one sequence at a time always progresses.
constexpr std::size_t utf8SequenceLength(unsigned char lead) noexcept {
    if (lead < 0x80) return 1;
    if ((lead & 0xE0) == 0xC0) return 2;
    if ((lead & 0xF0) == 0xE0) return 3;
    if ((lead & 0xF8) == 0xF0) return 4;
    return 1;
}

/// True when `stem` is a Win32 reserved device name, case-insensitively.
/// Matched on the stem, because that is how Win32 matches ("con.mp3" is a
/// device). ASCII-only lowercasing on purpose: tolower() is locale-dependent and
/// no non-ASCII byte can equal one of these names.
bool isReservedDeviceStem(const std::string& stem) {
    static const std::set<std::string> reservedDeviceNames = {
            "con",  "prn",  "aux",  "nul",  "com1", "com2", "com3", "com4", "com5", "com6", "com7",
            "com8", "com9", "lpt1", "lpt2", "lpt3", "lpt4", "lpt5", "lpt6", "lpt7", "lpt8", "lpt9"};
    std::string lowerStem;
    lowerStem.reserve(stem.size());
    for (const unsigned char c : stem) {
        lowerStem.push_back(static_cast<char>(std::tolower(c)));
    }
    return reservedDeviceNames.contains(lowerStem);
}

} // namespace

fs::path configDir() {
    return genericBaseDir(QStandardPaths::GenericConfigLocation,
                          fs::current_path() / ".chadvis-projectm-qt");
}

fs::path dataDir() {
    return genericBaseDir(QStandardPaths::GenericDataLocation,
                          fs::current_path() / ".chadvis-projectm-qt-data");
}

fs::path cacheDir() {
    return genericBaseDir(QStandardPaths::GenericCacheLocation,
                          fs::temp_directory_path() / "chadvis-projectm-qt");
}

fs::path presetsDir() {
    // The user's drop folder is checked for *content*: dataDir()/presets is also
    // the create-for-later fallback, so an empty one must not shadow the pack.
    const fs::path userDir = dataDir() / "presets";

    std::vector<fs::path> candidates = {"/usr/share/projectM/presets",
                                        "/usr/local/share/projectM/presets",
                                        "/opt/homebrew/share/projectM/presets",
#ifdef _WIN32
                                        fs::path(qEnvironmentVariable("LOCALAPPDATA").toStdString()) /
                                                "projectM" / "presets",
#endif
                                        "/usr/share/projectm-presets"};

    // The pack this build installed. A dev binary reads it from the build tree via
    // the definition; an installed one carries it in the .app (macOS) or share/,
    // so both spellings are probed. The app-relative half needs a live application
    // object and is skipped when presetsDir() runs before one exists.
#ifdef CHADVIS_BUNDLED_PRESET_DIR
    candidates.emplace_back(CHADVIS_BUNDLED_PRESET_DIR);
#endif
    if (QCoreApplication::instance() != nullptr) {
        const fs::path appDir = QCoreApplication::applicationDirPath().toStdString();
        candidates.push_back(appDir / "share" / "chadvis-projectm-qt" / "presets");
        candidates.push_back(appDir / ".." / "Resources" / "presets");
        candidates.push_back(appDir / "presets");
    }

    // Explicit override beats every default, including the bundled pack.
    if (const char* envDir = std::getenv("CHADVIS_PRESET_DIR");
        envDir != nullptr && *envDir != '\0' && fs::is_directory(envDir)) {
        return envDir;
    }

    if (directoryHoldsPresets(userDir))
        return userDir;

    for (const auto& p : candidates) {
        if (fs::exists(p) && fs::is_directory(p))
            return p;
    }

    return userDir;
}

Result<void> ensureDir(const fs::path& path) {
    std::error_code ec;
    if (fs::exists(path)) {
        if (!fs::is_directory(path)) {
            return Result<void>::err("Path exists but is not a directory: " +
                                     path.string());
        }
        return Result<void>::ok();
    }

    if (!fs::create_directories(path, ec)) {
        return Result<void>::err("Failed to create directory: " +
                                 path.string() + " - " + ec.message());
    }
    return Result<void>::ok();
}

Result<std::string> readText(const fs::path& path) {
    std::ifstream file(path);
    if (!file) {
        return Result<std::string>::err("Failed to open file: " +
                                        path.string());
    }

    std::ostringstream ss;
    ss << file.rdbuf();
    return Result<std::string>::ok(ss.str());
}

Result<void> writeText(const fs::path& path, std::string_view content) {
    auto tempPath = path;
    tempPath += ".tmp";

    {
        std::ofstream file(tempPath);
        if (!file) {
            return Result<void>::err("Failed to open file for writing: " +
                                     tempPath.string());
        }
        file << content;
        if (!file) {
            return Result<void>::err("Failed to write to file: " +
                                     tempPath.string());
        }
    }

    std::error_code ec;
    fs::rename(tempPath, path, ec);
    if (ec) {
        fs::remove(tempPath);
        return Result<void>::err("Failed to rename temp file: " + ec.message());
    }

    return Result<void>::ok();
}

Result<std::vector<u8>> readBinary(const fs::path& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        return Result<std::vector<u8>>::err("Failed to open file: " +
                                            path.string());
    }

    auto size = file.tellg();
    file.seekg(0);

    std::vector<u8> data(size);
    file.read(reinterpret_cast<char*>(data.data()), size);

    return Result<std::vector<u8>>::ok(std::move(data));
}

std::vector<fs::path> listFiles(const fs::path& dir,
                                const std::set<std::string>& extensions,
                                bool recursive,
                                int maxDepth,
                                std::size_t maxEntries) {
    std::vector<fs::path> result;

    std::error_code ec;
    if (!fs::exists(dir, ec)) {
        LOG_WARN("listFiles: directory does not exist: {}", dir.string());
        return result;
    }

    auto matches = [&extensions](const fs::path& p) {
        if (extensions.empty())
            return true;
        std::error_code ignore;
        if (!fs::is_regular_file(p, ignore))
            return false;
        return hasExtension(p, extensions);
    };

    try {
        if (recursive) {
            // T0034: the walk is bounded in depth and breadth, or a symlink loop
            // spins until the process is killed with the UI frozen. Both bounds
            // report themselves: a truncated scan that looks complete is worse
            // than a loud failure.
            std::size_t visited = 0;
            bool depthCapped = false;
            bool breadthCapped = false;

            for (auto it = fs::recursive_directory_iterator(
                         dir,
                         fs::directory_options::skip_permission_denied,
                         ec);
                 it != fs::recursive_directory_iterator();
                 it.increment(ec)) {
                if (ec) {
                    LOG_DEBUG("listFiles: error during iteration at {}: {}",
                              it->path().string(),
                              ec.message());
                    ec.clear();
                    continue;
                }

                // relative() can fail on an odd entry; treat it as depth 0 rather
                // than abandoning the scan.
                std::error_code relEc;
                const fs::path rel = fs::relative(it->path(), dir, relEc);
                // Directory levels below `dir`. Not counting the entry's own name
                // is what makes maxDepth=0 mean "no subdirectories at all"
                // instead of "top level only".
                int depth = 0;
                if (!relEc) {
                    for (const auto& part : rel) {
                        if (part != "." && part != "..") {
                            ++depth;
                        }
                    }
                    if (depth > 0) {
                        --depth;
                    }
                }

                if (depth > maxDepth) {
                    depthCapped = true;
                    // Descend no further, but keep this level's siblings.
                    it.disable_recursion_pending();
                    continue;
                }

                if (visited >= maxEntries) {
                    breadthCapped = true;
                    break;
                }
                ++visited;

                std::error_code ignore;
                if (fs::is_regular_file(it->path(), ignore) &&
                    matches(it->path())) {
                    result.push_back(it->path());
                }
            }

            if (depthCapped) {
                LOG_WARN("listFiles: recursion depth cap {} reached under {}; "
                         "preset scan truncated",
                         maxDepth, dir.string());
            }
            if (breadthCapped) {
                LOG_WARN("listFiles: entry cap {} reached under {}; "
                         "preset scan truncated ({} files matched)",
                         maxEntries, dir.string(), result.size());
            }
        } else {
            for (auto it = fs::directory_iterator(dir, ec);
                 it != fs::directory_iterator();
                 it.increment(ec)) {
                if (ec) {
                    LOG_DEBUG("listFiles: error during iteration at {}: {}",
                              it->path().string(),
                              ec.message());
                    ec.clear();
                    continue;
                }

                std::error_code ignore;
                if (fs::is_regular_file(it->path(), ignore) &&
                    matches(it->path())) {
                    result.push_back(it->path());
                }
            }
        }
    } catch (const std::exception& e) {
        LOG_ERROR("listFiles: Exception during iteration in {}: {}",
                  dir.string(),
                  e.what());
    }

    std::sort(result.begin(), result.end());
    return result;
}

fs::path uniquePath(const fs::path& desired) {
    if (!fs::exists(desired)) {
        return desired;
    }

    auto stem = desired.stem().string();
    auto ext = desired.extension().string();
    auto parent = desired.parent_path();

    for (int i = 1; i < 10000; ++i) {
        auto candidate = parent / (stem + "_" + std::to_string(i) + ext);
        if (!fs::exists(candidate)) {
            return candidate;
        }
    }

    return desired;
}

std::string sanitizeFilename(const std::string& name) {
    if (name.empty()) return "_";

    // ── Step 1: decode as UTF-8 and normalize to NFC ──
    // APFS and NTFS store filenames normalized and compare them
    // case-insensitively, so composed "café" (U+00E9) and decomposed
    // U+0065 U+0301 are different bytes but the same file: emitting NFC makes
    // them byte-identical before either reaches the filesystem.
    // Invalid UTF-8 becomes U+FFFD here (two raw bad bytes -> six bytes), so a
    // mangled name is repaired rather than propagated.
    // The explicit length keeps an embedded NUL as data; QString(const char*)
    // would stop at it. Qt's own normalization needs no new dependency (ICU where
    // present, built-in tables elsewhere).
    const QString decoded = QString::fromUtf8(name.data(), static_cast<qsizetype>(name.size()))
                                    .normalized(QString::NormalizationForm_C);
    const QByteArray normalized = decoded.toUtf8();
    const std::string src(normalized.constData(), static_cast<std::size_t>(normalized.size()));

    // ── Step 2: character-level replacement, byte-for-byte 1:1 ──────────────
    std::string safe;
    safe.reserve(src.size());

    // Replace path separators, shell-forbidden characters, C0/DEL controls and a
    // standalone dot component with one underscore. Dots inside names and a final
    // extension survive; neutralizing the bare dot kills ".." traversal.
    for (std::size_t i = 0; i < src.size();) {
        const unsigned char c = static_cast<unsigned char>(src[i]);

        if (c == '/' || c == '\\') {
            safe.push_back('_');
            ++i;
            continue;
        }

        if (c == '.') {
            std::size_t end = i + 1;
            while (end < src.size() && src[end] == '.') {
                ++end;
            }
            const bool componentStart = i == 0 || src[i - 1] == '/' || src[i - 1] == '\\';
            const bool componentEnd = end == src.size() || src[end] == '/' || src[end] == '\\';
            if (end - i >= 2 && componentStart && componentEnd) {
                safe.append(end - i, '_');
            } else {
                safe.append(src, i, end - i);
            }
            i = end;
            continue;
        }

        // NUL included: every POSIX open() stops at the first NUL, so a name
        // containing one is a lie. Mapping to '_' keeps the visible length and
        // cannot be silently truncated into a collision.
        if (c <= 0x1F || c == 0x7F || c == '*' || c == '?' || c == '"' ||
            c == '<' || c == '>' || c == '|' || c == ':') {
            safe.push_back('_');
        } else {
            safe.push_back(static_cast<char>(c));
        }
        ++i;
    }

    // Windows rejects trailing spaces and dots.
    while (!safe.empty() && (safe.back() == ' ' || safe.back() == '.')) {
        safe.pop_back();
    }
    if (safe.empty()) {
        return "_";
    }

    // Extract stem (part before the last dot, or whole name if no dot)
    size_t dotPos = safe.find_last_of('.');
    std::string stem = (dotPos != std::string::npos) ? safe.substr(0, dotPos) : safe;
    std::string extension = (dotPos != std::string::npos) ? safe.substr(dotPos) : "";

    // ── Step 3: strip trailing spaces/dots from the STEM ──
    // Win32 strips them from every component before matching, so the stem "CON "
    // reaches the filesystem as "CON" — a reserved name whatever the extension.
    // Trimming only the end of the whole string cannot see that ("CON .mp3").
    // Never trim to empty: "..test.." has stem ".", which would become ".test".
    {
        std::size_t end = stem.size();
        while (end > 1 && (stem[end - 1] == ' ' || stem[end - 1] == '.')) {
            --end;
        }
        stem.resize(end);
    }

    // ── Step 4: byte budget ──
    // NAME_MAX is 255 bytes on ext4/APFS and 255 UTF-16 units on Win32; a UTF-8
    // byte count is never below the UTF-16 length, so one byte budget bounds all
    // three. A 300-byte title used to fail open() with ENAMETOOLONG.
    // An "extension" that long is a name containing dots: fold it into the stem.
    if (extension.size() >= maxFilenameBytes) {
        stem += extension;
        extension.clear();
    }
    const std::size_t stemBudget = maxFilenameBytes - extension.size();

    // Truncate on the byte string, never mid-sequence: a partial UTF-8 sequence is
    // invalid, not shorter, and the next decode turns it into U+FFFD. `e` only
    // advances by whole sequences inside the budget.
    if (stem.size() > stemBudget) {
        std::size_t e = 0;
        while (e < stemBudget) {
            const std::size_t seq = utf8SequenceLength(static_cast<unsigned char>(stem[e]));
            if (e + seq > stemBudget) break;
            e += seq;
        }
        stem.resize(e);
        // The cut can expose a trailing space or dot; re-apply the trim.
        while (!stem.empty() && (stem.back() == ' ' || stem.back() == '.')) {
            stem.pop_back();
        }
    }

    // ── Step 5: Windows reserved device names, checked LAST ──
    // Both earlier steps can create one: truncating "COM11" to three characters
    // yields the reserved "COM1".
    if (isReservedDeviceStem(stem)) {
        stem.insert(0, "_");
        // The guard byte is the only way past the budget; pay for it here.
        if (stem.size() + extension.size() > maxFilenameBytes) {
            stem.erase(stem.size() - 1);
            while (!stem.empty() && (stem.back() == ' ' || stem.back() == '.')) {
                stem.pop_back();
            }
        }
    }

    if (stem.empty()) {
        // An extension alone (".mp3") is valid everywhere; empty is not, and the
        // caller concatenates this onto a directory.
        return extension.empty() ? "_" : extension;
    }

    return stem + extension;
}

std::string humanSize(std::uintmax_t bytes) {
    const auto comp = byteSizeComponents(bytes);
    if (comp.unitIndex == 0) {
        return std::format("{} {}", bytes, kByteUnits[comp.unitIndex]);
    }
    return std::format("{:.1f} {}", comp.value, kByteUnits[comp.unitIndex]);
}

std::string formatDuration(Duration dur) {
    const auto t = timecodeComponents(dur.count());
    if (t.hours > 0) {
        return std::format("{:02}:{:02}:{:02}", t.hours, t.minutes, t.seconds);
    }
    return std::format("{:02}:{:02}", t.minutes, t.seconds);
}

QString humanSizeQString(vc::u64 bytes) {
  const auto comp = byteSizeComponents(bytes);
  // QML-facing variant historically capped at GB; keep that ceiling.
  const auto unit = std::min(comp.unitIndex, 3);
  if (unit == 0) {
    return QStringLiteral("%1 B").arg(bytes);
  }
  return QStringLiteral("%1 %2")
      .arg(comp.value, 0, 'f', 1)
      .arg(QLatin1String(kByteUnits[unit]));
}

QString formatDurationQString(vc::i64 ms) {
  if (ms <= 0) {
    return QStringLiteral("0:00");
  }

  const auto t = timecodeComponents(ms);
  if (t.hours > 0) {
    return QStringLiteral("%1:%2:%3")
      .arg(static_cast<qlonglong>(t.hours))
      .arg(static_cast<int>(t.minutes), 2, 10, QLatin1Char('0'))
      .arg(static_cast<int>(t.seconds), 2, 10, QLatin1Char('0'));
  }

  return QStringLiteral("%1:%2")
    .arg(static_cast<int>(t.minutes))
    .arg(static_cast<int>(t.seconds), 2, 10, QLatin1Char('0'));
}

QString srtTimecode(qint64 milliseconds) {
  if (milliseconds < 0) {
    milliseconds = 0;
  }
  const auto hours = milliseconds / 3600000;
  const auto minutes = (milliseconds % 3600000) / 60000;
  const auto seconds = (milliseconds % 60000) / 1000;
  const auto millis = milliseconds % 1000;
  return QStringLiteral("%1:%2:%3,%4")
      .arg(static_cast<int>(hours), 2, 10, QLatin1Char('0'))
      .arg(static_cast<int>(minutes), 2, 10, QLatin1Char('0'))
      .arg(static_cast<int>(seconds), 2, 10, QLatin1Char('0'))
      .arg(static_cast<int>(millis), 3, 10, QLatin1Char('0'));
}

std::optional<Duration> parseDuration(std::string_view str) {
    static const std::regex pattern(R"((?:(\d+):)?(\d+):(\d+))");
    std::cmatch match;
    if (!std::regex_match(str.data(), str.data() + str.size(), match, pattern)) {
        return std::nullopt;
    }

    // std::stoll throws on a >19-digit component that the \d+ regex still
    // accepts. from_chars is non-throwing and rejects the same out-of-range
    // value as nullopt -- the policy Color.hpp established for Color::fromHex.
    const auto component = [](const std::csub_match& m) -> std::optional<i64> {
        if (!m.matched) {
            return i64{0};
        }
        const std::string text = m.str();
        i64 value = 0;
        const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
        if (ec != std::errc{} || end != text.data() + text.size()) {
            return std::nullopt;
        }
        return value;
    };
    const auto hours = component(match[1]);
    const auto minutes = component(match[2]);
    const auto seconds = component(match[3]);
    if (!hours || !minutes || !seconds) {
        return std::nullopt;
    }

    // Each component fits in i64, but h*3600 and the *1000 millisecond scale
    // can still overflow; reject rather than wrapping into a negative Duration.
    constexpr i64 kMax = std::numeric_limits<i64>::max();
    const auto checkedMul = [](i64 a, i64 b) -> std::optional<i64> {
        if (a != 0 && b > kMax / a) {
            return std::nullopt;
        }
        return a * b;
    };
    const auto checkedAdd = [](i64 a, i64 b) -> std::optional<i64> {
        if (b > kMax - a) {
            return std::nullopt;
        }
        return a + b;
    };

    const auto h = checkedMul(*hours, 3600);
    const auto m = checkedMul(*minutes, 60);
    if (!h || !m) {
        return std::nullopt;
    }
    auto total = checkedAdd(*h, *m);
    if (!total) {
        return std::nullopt;
    }
    total = checkedAdd(*total, *seconds);
    if (!total) {
        return std::nullopt;
    }
    const auto ms = checkedMul(*total, 1000);
    if (!ms) {
        return std::nullopt;
    }
    return Duration(*ms);
}

} // namespace vc::file

// Color's hex codec lives in src/util/Color.{hpp,cpp}: that header carries the
// contract and the call sites still on the legacy Color::fromHex shim.
