#pragma once
// Color.hpp - the hex codec for vc::Color.
//
// from_chars, not stoi: stoi allocates per channel and throws on a non-hex digit,
// and ConfigLoader::load only catches toml::parse_error — so `accent_color =
// "blue"` in a hand-edited config escaped as an exception and killed the process.
//
// Failure is a value, not a colour: the old code returned whatever Color's default
// members were ({255,255,255,255}, opaque white) with no way to tell it apart from
// a colour the user typed.
//
// struct Color stays in Types.hpp — it is embedded by value in ConfigData's
// UIConfig/KaraokeConfig/OverlayElement and consumed by ConfigParsers,
// ThemeBridge and three test suites, so moving it would mean a circular include
// or editing every includer for no behavioural gain.
//
// Color::fromHex is the legacy entry point, kept so existing call sites compile. It
// is a lossy shim over parseHexColor(); new code should call the latter.
// Call sites: ConfigData.hpp (a constant), ConfigParsers.cpp (VC_PARSE_COLOR and
// overlay colours), ThemeBridge.cpp (setAccent/setBackground, always QColor::name()).

#include "Types.hpp"
#include <cstddef>
#include <expected>
#include <string>
#include <string_view>

namespace vc {

/// Why a hex string was refused, distinct per defect: `MissingHash` deserves its
/// own message because it is far likelier than `BadLength`.
enum class ColorParseError : u8 {
    Empty,       ///< "" or "#" — nothing to parse
    MissingHash, ///< digits are present but the leading '#' is not
    BadLength,   ///< not exactly 6 or 8 digits after the '#'
    NotHex,      ///< a character outside [0-9A-Fa-f]
};

/// Failure payload: two machine-readable fields, no std::string — a diagnostic that
/// allocates is one that can throw.
struct ColorParseFailure {
    ColorParseError code{ColorParseError::Empty};

    /// Byte offset into the ORIGINAL string_view. 0 for Empty/MissingHash/
    /// BadLength, which are whole-string verdicts; for NotHex it is the offset
    /// of the first offending digit, counting the leading '#' as offset 0 —
    /// i.e. the index you would hand to std::string_view::substr to show the
    /// user where the parse stopped.
    std::size_t offset{0};

    [[nodiscard]] constexpr const char* message() const noexcept {
        switch (code) {
        case ColorParseError::Empty:       return "colour string is empty";
        case ColorParseError::MissingHash: return "colour string has no leading '#'";
        case ColorParseError::BadLength:   return "colour needs exactly 6 or 8 hex digits after '#'";
        case ColorParseError::NotHex:      return "colour contains a non-hex digit";
        }
        return "colour could not be parsed";
    }
};

/// Parse "#RRGGBB" (alpha forced to 255) or "#RRGGBBAA".
///
/// Accepts exactly those two shapes. A 3-digit form is refused rather than
/// expanded: "#f0a" and "#00ff00" are both "a colour", and silently accepting
/// one shape while refusing the other is how a config ends up with a colour
/// nobody chose. The leading '#' is required — every producer in this tree
/// emits one (QColor::name(), Color::toHex(), config/default.toml), so
/// tolerance for its absence would only mask a typo.
///
/// No allocation, no throw, no partial result: either a Color or a reason.
[[nodiscard]] std::expected<Color, ColorParseFailure> parseHexColor(std::string_view hex) noexcept;

/// Uppercase "#RRGGBBAA", always 8 digits — the exact inverse of the 8-digit
/// accept case, so parseHexColor(toHexString(c)) == c round-trips.
[[nodiscard]] std::string toHexString(const Color& color);

} // namespace vc
