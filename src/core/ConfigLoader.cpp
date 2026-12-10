#include "ConfigLoader.hpp"
#include <fstream>
#include <system_error>
// Q_OS_WIN must be known before the platform block below, so include it
// explicitly rather than relying on another Qt header.
#include <QtGlobal>
#include "Config.hpp"
#include "ConfigParsers.hpp"
#include "Logger.hpp"
#include "util/FileUtils.hpp"

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace vc {

namespace {

/// Flush to stable storage so a crash just after the rename cannot leave a
/// half-written config. std::ofstream exposes no fsync or handle, so reopen the
/// path: both primitives need write access, and neither flag truncates or writes
/// (the bytes are already in the page cache).
void flushToDisk(const fs::path& path) {
#ifdef Q_OS_WIN
    // FlushFileBuffers fails with ERROR_ACCESS_DENIED on a read-only handle.
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        LOG_WARN("Config save: could not reopen {} to flush it: error {}",
                 path.string(), static_cast<int>(::GetLastError()));
        return;
    }
    const BOOL flushed = ::FlushFileBuffers(h);
    // Captured before CloseHandle, which may itself clobber the last error.
    const DWORD flushError = ::GetLastError();
    ::CloseHandle(h);
    if (!flushed)
        LOG_WARN("Config save: could not flush {}: error {}", path.string(),
                 static_cast<int>(flushError));
#else
    // fsync(2) fails EBADF on a non-write descriptor, so O_WRONLY is required — and
    // O_TRUNC must not be, since it would empty the file we are about to rename.
    const int fd = ::open(path.c_str(), O_WRONLY);
    if (fd < 0) {
        LOG_WARN("Config save: could not reopen {} to flush it: errno {}",
                 path.string(), errno);
        return;
    }
    const int rc = ::fsync(fd);
    const int syncErrno = errno;
    ::close(fd);
    if (rc != 0)
        LOG_WARN("Config save: could not flush {}: errno {}", path.string(),
                 syncErrno);
#endif
}

/// Rename `temp` over `dest`, replacing where the platform must be told:
/// std::filesystem::rename is atomic on POSIX but fails on Windows when the
/// destination exists, which broke every settings save after the first.
bool replaceFile(const fs::path& temp, const fs::path& dest,
                 std::error_code& ec) {
#ifdef Q_OS_WIN
    if (::MoveFileExW(temp.c_str(), dest.c_str(),
                      MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        ec.clear();
        return true;
    }
    ec = std::error_code(static_cast<int>(::GetLastError()),
                         std::system_category());
    return false;
#else
    // The error_code overload returns void; the success signal is a cleared
    // ec, not a bool.
    fs::rename(temp, dest, ec);
    return !ec;
#endif
}

/// Drop a temp file, reporting rather than hiding a failed cleanup.
void discardTemp(const fs::path& temp) {
    std::error_code ec;
    fs::remove(temp, ec);
    if (ec)
        LOG_WARN("Config save: could not remove stale temp file {}: {}",
                 temp.string(), ec.message());
}

/// The runtime paths only the first-run branch of loadDefault resolves. An
/// unparseable config leaves them empty, which is unusable, so both funnel here.
void resolveFirstRunPaths(Config& config) {
    const auto dataDir = file::dataDir();
    config.visualizerMut().presetPath = file::presetsDir();
    config.recordingMut().outputDirectory = dataDir / "recordings";
    (void)file::ensureDir(config.recording().outputDirectory);
}

} // namespace

Result<void> ConfigLoader::load(Config& config, const fs::path& path) {
    try {
        auto tbl = toml::parse_file(path.string());

        if (auto gen = tbl["general"].as_table()) {
            // toml::get() returns nullptr for a missing key, so
            // `get("debug")->value_or(false)` null-dereferenced on any [general]
            // table without `debug`. contains()/operator[] is the null-safe form.
            bool debug = false;
            if (auto* flag = (*gen)["debug"].as_boolean())
                debug = flag->get();
            config.setDebug(debug);
        }

        ConfigParsers::parseAudio(tbl, config.audioMut());
        ConfigParsers::parseVisualizer(tbl, config.visualizerMut());
        ConfigParsers::parseRecording(tbl, config.recordingMut());
        ConfigParsers::parseOverlay(tbl, config.overlayMut());
        ConfigParsers::parseUI(tbl, config.uiMut());
        ConfigParsers::parseKeyboard(tbl, config.keyboardMut());
        ConfigParsers::parseSuno(tbl, config.sunoMut());
        ConfigParsers::parseKaraoke(tbl, config.karaokeMut());

        config.markClean();
        LOG_INFO("Config loaded from: {}", path.string());
        return Result<void>::ok();
    } catch (const toml::parse_error& err) {
        LOG_ERROR("Config parse error in {}: {}", path.string(), err.what());
        return Result<void>::err(std::string("Config parse error: ") +
                                 err.what());
    } catch (const std::exception& err) {
        // Backstop, not a second parser path: a hand-edited value used to throw from
        // a conversion (Color::fromHex's std::stoi on `accent_color = 'zzzzzz'`),
        // escaping catch(toml::parse_error) and killing the process. parseHexColor is
        // now allocation-free and returns a Result, but a future conversion can
        // still throw, and a diagnostic beats a dead process. load() is not
        // transactional: sections parsed before the throw are already applied.
        LOG_ERROR("Failed to read config {}: {}", path.string(), err.what());
        return Result<void>::err(std::string("Failed to read config: ") +
                                 err.what());
    }
}

Result<void> ConfigLoader::loadDefault(Config& config) {
    auto configDir = file::configDir();
    auto defaultPath = configDir / "config.toml";

    // Always ensure config directory exists first
    if (auto result = file::ensureDir(configDir); !result) {
        LOG_ERROR("Failed to create config directory: {}", result.error().message);
        // Continue anyway - we'll use in-memory defaults
    }

    // Ensure subdirectories exist
    auto dataDir = file::dataDir();
    auto cacheDir = file::cacheDir();
    // Best-effort directory creation; failures are non-fatal on load.
    (void)file::ensureDir(dataDir);
    (void)file::ensureDir(cacheDir);
    (void)file::ensureDir(dataDir / "presets");
    (void)file::ensureDir(cacheDir / "logs");

    if (fs::exists(defaultPath)) {
        config.configPath_ = defaultPath;
        if (auto loaded = load(config, defaultPath))
            return loaded;

        // An unparseable config must not leave empty runtime paths: the caller
        // continues on in-memory defaults, and an empty preset path or recording
        // directory is not usable. The bad file is deliberately NOT overwritten — it
        // may be hand-recoverable, and the autosave replaces it on the next change.
        LOG_ERROR("Config at {} is unreadable - continuing with defaults; it will be rewritten on the next settings save",
                  defaultPath.string());
        resolveFirstRunPaths(config);
        config.markDirty();
        return Result<void>::ok();
    }

    // Probe for an installed template first: only Linux distro packaging ships one
    // at a fixed FHS path, so elsewhere go straight to the generated default.
#ifdef __linux__
    // Note: fs::path is not a literal type, so this cannot be constexpr.
    const fs::path systemDefault =
            "/usr/share/chadvis-projectm-qt/config/default.toml";
    if (fs::exists(systemDefault)) {
        std::error_code ec;
        fs::copy_file(systemDefault, defaultPath, ec);
        if (!ec) {
            LOG_INFO("Created default config from system template");
            config.configPath_ = defaultPath;
            return load(config, defaultPath);
        }
    }
#endif

    // Generate default config with 1337 comments
    LOG_INFO("No config found - generating fresh default config with Arch-tier quality");
    resolveFirstRunPaths(config);
    config.configPath_ = defaultPath;

    if (auto result = save(config, defaultPath); !result) {
        LOG_WARN("Failed to save default config: {} - using in-memory defaults", 
                 result.error().message);
    } else {
        LOG_INFO("Fresh config generated at: {}", defaultPath.string());
    }
    
    return Result<void>::ok();
}

Result<void> ConfigLoader::save(const Config& config, const fs::path& path) {
    toml::table tbl;
    try {
        tbl = ConfigParsers::serialize(config.audio(),
                                       config.visualizer(),
                                       config.recording(),
                                       config.ui(),
                                       config.keyboard(),
                                       config.suno(),
                                       config.karaoke(),
                                       config.overlay(),
                                       config.debug());
    } catch (const std::exception& e) {
        LOG_ERROR("Failed to serialize config: {}", e.what());
        return Result<void>::err(std::string("Failed to serialize config: ") +
                                 e.what());
    }

    fs::path tempPath = path;
    tempPath += ".tmp";
    {
        std::ofstream file(tempPath, std::ios::binary | std::ios::trunc);
        if (!file) {
            // A .tmp left by an earlier crash would sit here forever otherwise.
            discardTemp(tempPath);
            LOG_ERROR("Failed to open temp config file for writing: {}",
                      tempPath.string());
            return Result<void>::err("Failed to open temp config file for writing: " +
                                     tempPath.string());
        }
        file << tbl;
        file.flush();
        // Close before replacing: a partially flushed stream renamed over the real
        // config is exactly the corruption this prevents.
        const bool complete = static_cast<bool>(file);
        file.close();
        if (!complete) {
            discardTemp(tempPath);
            LOG_ERROR("Failed while writing config to {}", tempPath.string());
            return Result<void>::err("Failed while writing config to " +
                                     tempPath.string());
        }
    }

    // Owner-only, not the 0644 a default umask gives: no credential any more, but a
    // stable install identifier, which has no business being world-readable.
    std::error_code permEc;
    fs::permissions(tempPath,
                    fs::perms::owner_read | fs::perms::owner_write, permEc);
    if (permEc)
        LOG_WARN("Config save: could not restrict permissions on {}: {}",
                 tempPath.string(), permEc.message());

    flushToDisk(tempPath);

    std::error_code ec;
    if (!replaceFile(tempPath, path, ec)) {
        discardTemp(tempPath);
        LOG_ERROR("Failed to replace {} with {}: {}", path.string(),
                  tempPath.string(), ec.message());
        return Result<void>::err("Failed to replace " + path.string() + ": " +
                                 ec.message());
    }

    LOG_DEBUG("Config saved to: {}", path.string());
    return Result<void>::ok();
}

} // namespace vc
