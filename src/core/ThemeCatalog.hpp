#pragma once
/**
 * @file ThemeCatalog.hpp
 * @brief Discovers, validates and exposes user theme files.
 *
 * A theme is the named token set in THEME-ENGINE-PLAN §4.2 and
 * src/qml/styles/ThemeDefinitions.qml. Theme.qml stays the sole QML token owner;
 * QML cannot read directories, so discovery and validation live here and
 * Theme.qml never parses files (T0190).
 * Source: <configDir>/themes/*.json (vc::file::configDir()). File names are
 * arbitrary; the id inside is the identity. One rejected file never aborts
 * discovery.
 */

#include "util/FileUtils.hpp"

#include <QMap>
#include <QList>
#include <QString>
#include <QStringList>

#include <expected>
#include <optional>

namespace vc {

/// One validated user theme, mirroring the QML builtin shape:
/// {displayName, description, isDark, author, colors} plus the id a JSON file
/// carries inside the object. Colours are #RRGGBBAA strings, never QColor, so every
/// value goes through Theme.qml's parseRgbaHex() (§3.3 byte-order rule, T0047).
struct ThemeDefinition {
    QString id;
    QString displayName;
    QString description;
    bool isDark{true};
    QString author;
    /// Normalized uppercase "#RRGGBBAA" tokens. Always holds accent and
    /// background; Theme.qml derives the optional rest (ramp()/darker()).
    QMap<QString, QString> colors;
};

/// Discovery + validation for <configDir>/themes/*.json.
/// A missing directory yields an empty catalog and no errors; files validate
/// independently, and a failure appends "<filename>: <reason>" to errors()
/// without dropping the valid themes.
class ThemeCatalog {
public:
    /// File-size ceiling: a theme is a palette, not a document (§11).
    static constexpr std::size_t kMaxFileBytes = 64 * 1024;
    /// WCAG AA minimum for text on its background (§11, check-theme-contrast.py).
    static constexpr double kMinContrastRatio = 4.5;

    /// @param themesDir Directory to scan; empty means <configDir>/themes. The
    /// catalog scans immediately; call reload() to rescan.
    explicit ThemeCatalog(const fs::path& themesDir = {});

    /// Strict id pattern `^[a-z0-9][a-z0-9-]*$` plus the reserved id
    /// "custom" (§6.1, §7.3): custom is synthetic, never a file.
    [[nodiscard]] static bool isValidId(const QString& id);

    /// Validate one file without adding it to the catalog. Shared by
    /// reload() so a single-file check and discovery cannot drift.
    [[nodiscard]] static std::expected<ThemeDefinition, QString>
    parseFile(const fs::path& path);

    [[nodiscard]] QList<ThemeDefinition> themes() const { return themes_; }
    [[nodiscard]] QStringList errors() const { return errors_; }
    [[nodiscard]] std::optional<ThemeDefinition> find(const QString& id) const;
    [[nodiscard]] fs::path dir() const { return dir_; }

    /// Rescan dir_ from disk, replacing themes_ and errors_.
    void reload();

private:
    fs::path dir_;
    QList<ThemeDefinition> themes_;
    QStringList errors_;
};

} // namespace vc
