// Theme singleton: colour tokens, metrics and typography for the whole UI.
//
// Two mutable bases (accent, background); every derived colour is a binding on
// them. Metrics, typography and the semantic colours are fixed. There is no
// ThemeManager: runtime switching goes through applyThemeById().

pragma Singleton
import QtQuick
// SettingsBridge lives in this module; a singleton may import its own URI.
import ChadVis

QtObject {
    id: theme

    // Emitted once per applied theme, not once per token.
    signal themeChanged()

    // ── Theme state ──
    //
    // A theme is a definition: a named token set. Named values live in
    // `overrides`; everything unnamed is derived. Two paths write it — a named
    // theme copies its definition's colours, the colour picker adds accent and
    // background and makes the active theme `custom`.
    //
    // `overrides` holds #RRGGBBAA STRINGS, never colours, so every value passes
    // through parseRgbaHex(): Qt reads an 8-digit hex as #AARRGGBB.
    //
    // `overrides` is REPLACED wholesale, never mutated in place. QML does not
    // reliably re-evaluate a binding on a member of a mutated `var` object.

    // The active definition's explicit tokens as #RRGGBBAA; empty derives all.
    property var overrides: ({})

    // The theme actually applied after the fallback chain, not the requested
    // id: on an unknown id the user sees the fallback, so report that.
    property string currentThemeId: ""

    // The `custom` pseudo-theme: the user's accent/background, not a file.
    readonly property string customThemeId: "custom"

    readonly property bool isCustom: currentThemeId === customThemeId

    // The override for `name`, or `derived` when the definition omits it.
    function themed(name, derived) {
        const value = overrides[name]
        return value === undefined ? derived : parseRgbaHex(value)
    }

    // ── Primary palette: accent family ──

    property color accent: themed("accent", "#00bcd4")
    readonly property color accentHover: themed("accentHover", lighten(accent, 0.15))
    readonly property color accentPressed: themed("accentPressed", darken(accent, 0.12))
    readonly property color accentLight: themed("accentLight", lighten(accent, 0.50))
    readonly property color accentDark: themed("accentDark", darken(accent, 0.12))

    // ── Colour derivation ──
    //
    // Every token below is derived from exactly two mutable inputs: `accent`
    // and `background`. Hardcoding either was the old defect: glass, glow and
    // borders stayed cyan, and text stayed readable only on the dark default.
    //
    // The ramp is RELATIVE, not multiplicative: Qt.lighter(black, 2) is still
    // black, so the old Qt.lighter chain collapsed to a flat black UI at the
    // shipped background value. Moving toward the opposite pole by a fraction
    // of the distance remaining ramps usefully from any base, black included.
    //
    // The fractions are the dark defaults expressed that way, fitted against
    // #1a1a1a so the dark theme renders as it did (background #1a1a1a, surface
    // #252525, raised #2d2d2d, overlay #353535, border #3a3a3a, text #e0e0e0).

    // Perceived brightness, 0..1. ITU-R BT.601 luma.
    function luma(c) {
        return 0.299 * c.r + 0.587 * c.g + 0.114 * c.b
    }

    // Move `base` toward the opposite pole by `fraction` of the remaining
    // distance, per channel, so a tinted background ramps along its own hue.
    // Alpha is carried through.
    function ramp(base, fraction) {
        const toward = luma(base) > 0.5 ? 0.0 : 1.0
        const shift = function(c) {
            const moved = c + (toward - c) * fraction
            return Math.max(0, Math.min(1, moved))
        }
        return Qt.rgba(shift(base.r), shift(base.g), shift(base.b), base.a)
    }

    // True when text on this background must be dark.
    readonly property bool backgroundIsLight: luma(background) > 0.5

    // True when text on the accent must be dark. The shipped cyan sits just
    // above the threshold, so the default textOnAccent stays dark as it was.
    readonly property bool accentIsLight: luma(accent) > 0.5

    // ── Background colours ──

    property color background: themed("background", "#1a1a1a")
    readonly property color backgroundAlt: themed("backgroundAlt", ramp(background, 0.02))
    readonly property color surface: themed("surface", ramp(background, 0.05))
    readonly property color surfaceRaised: themed("surfaceRaised", ramp(background, 0.085))
    readonly property color surfaceOverlay: themed("surfaceOverlay", ramp(background, 0.12))

    // Semi-transparent glass, tinted by surface and accent rather than a
    // hardcoded grey and cyan.
    readonly property color glassBackground: Qt.rgba(surface.r, surface.g, surface.b, 0.85)
    readonly property color glassBorder: Qt.rgba(accent.r, accent.g, accent.b, 0.30)
    readonly property color glassHighlight: Qt.rgba(accent.r, accent.g, accent.b, 0.10)

    // ── Text colours ──

    readonly property color textPrimary: themed("textPrimary", ramp(background, 0.864))
    // Softened primary for large quiet surfaces. Measured at 6.53-9.26:1, so
    // leave it alone; the fraction reproduces #bdbdbd at the dark base.
    readonly property color textPrimaryVariant: themed("textPrimaryVariant", ramp(background, 0.712))
    readonly property color textSecondary: themed("textSecondary", ramp(background, 0.480))
    readonly property color textDisabled: themed("textDisabled", ramp(background, 0.305))
    // Follows the ACCENT, not the background: a light accent needs dark text.
    readonly property color textOnAccent: themed("textOnAccent",
                                                accentIsLight ? "#1a1a1a" : ramp(accent, 0.88))
    readonly property color textLink: themed("textLink", accent)

    // ── Semantic colours ──

    readonly property color success: themed("success", "#00ff88")
    readonly property color successDim: themed("successDim", darken(success, 0.20))
    readonly property color warning: themed("warning", "#ffb300")
    readonly property color warningDim: themed("warningDim", darken(warning, 0.20))
    readonly property color error: themed("error", "#ff4444")
    readonly property color errorDim: themed("errorDim", darken(error, 0.20))
    readonly property color info: themed("info", accent)

    // Recording indicator
    readonly property color recording: themed("recording", "#ff0000")
    readonly property color recordingPulse: themed("recordingPulse", "#ff3333")

    // ── Borders ──

    readonly property color border: themed("border", ramp(background, 0.139))
    readonly property color borderLight: themed("borderLight", ramp(background, 0.209))
    readonly property color borderFocus: themed("borderFocus", accent)

    // ── Metrics: spacing ──

    readonly property int spacingTiny: 4
    readonly property int spacingSmall: 8
    readonly property int spacingMedium: 16
    readonly property int spacingLarge: 24
    readonly property int spacingXL: 32

    // ── Metrics: radius ──

    readonly property int radiusSmall: 4
    readonly property int radiusMedium: 8
    readonly property int radiusLarge: 12
    readonly property int radiusXL: 16
    readonly property int radiusRound: 999

    // ── Metrics: sizes ──

    readonly property int iconSmall: 16
    readonly property int iconMedium: 24
    readonly property int iconLarge: 32
    readonly property int iconXL: 48

    readonly property int buttonHeight: 36
    readonly property int buttonHeightLarge: 48
    readonly property int inputHeight: 36

    readonly property int sidebarCollapsedWidth: 60
    readonly property int sidebarExpandedWidth: 280

    // Nav rail: collapsed is icons only, expanded adds labels
    readonly property int navRailWidthCollapsed: 64
    readonly property int navRailWidthExpanded: 224
    // Below this window width the rail force-collapses regardless of preference
    readonly property int navRailAutoCollapseBelow: 1000

    // Library grid: minimum tile width before columns reflow
    readonly property int cardTileMinimum: 220

    readonly property int panelHeaderHeight: 40
    readonly property int transportHeight: 56
    readonly property int topBarHeight: 40
    readonly property int statusBarHeight: 28

    // ── Animation durations ──

    readonly property int durationInstant: 50
    readonly property int durationFast: 150
    readonly property int durationNormal: 250
    readonly property int durationSlow: 400
    readonly property int durationVerySlow: 600

    // ── Typography ──
    //
    // Pass `families` the list: handing font.family a comma-delimited string
    // makes Qt search for that entire (missing) family name.

    readonly property string fontFamily: "Helvetica Neue"
    readonly property var fontFamilies: [
        "Helvetica Neue",
        "Segoe UI",
        "Noto Sans",
        "DejaVu Sans",
        "Arial"
    ]

    readonly property font fontTiny: Qt.font({
        families: fontFamilies,
        pixelSize: 10,
        weight: Font.Normal
    })

    readonly property font fontCaption: Qt.font({
        families: fontFamilies,
        pixelSize: 12,
        weight: Font.Normal
    })

    readonly property font fontCaptionStrong: Qt.font({
        families: fontFamilies,
        pixelSize: 12,
        weight: Font.DemiBold
    })

    readonly property font fontBody: Qt.font({
        families: fontFamilies,
        pixelSize: 14,
        weight: Font.Normal
    })

    readonly property font fontBodyStrong: Qt.font({
        families: fontFamilies,
        pixelSize: 14,
        weight: Font.DemiBold
    })

    readonly property font fontSubtitle: Qt.font({
        families: fontFamilies,
        pixelSize: 16,
        weight: Font.DemiBold
    })

    readonly property font fontTitle: Qt.font({
        families: fontFamilies,
        pixelSize: 18,
        weight: Font.Bold
    })

    readonly property font fontHeading: Qt.font({
        families: fontFamilies,
        pixelSize: 24,
        weight: Font.Bold
    })

    readonly property font fontDisplay: Qt.font({
        families: fontFamilies,
        pixelSize: 32,
        weight: Font.Bold
    })

    // ── Shadows ──

    readonly property var shadowSmall: {
        "color": Qt.rgba(0, 0, 0, 0.2),
        "horizontalOffset": 0,
        "verticalOffset": 2,
        "radius": 4
    }

    readonly property var shadowMedium: {
        "color": Qt.rgba(0, 0, 0, 0.3),
        "horizontalOffset": 0,
        "verticalOffset": 4,
        "radius": 8
    }

    readonly property var shadowLarge: {
        "color": Qt.rgba(0, 0, 0, 0.4),
        "horizontalOffset": 0,
        "verticalOffset": 8,
        "radius": 16
    }

    // Glow for accent elements; follows the accent, never a fixed colour.
    readonly property var glowAccent: {
        "color": Qt.rgba(accent.r, accent.g, accent.b, 0.5),
        "horizontalOffset": 0,
        "verticalOffset": 0,
        "radius": 12
    }

    function formatTime(ms) {
        if (!ms || ms < 0) return "0:00"
        var totalSec = Math.floor(ms / 1000)
        var min = Math.floor(totalSec / 60)
        var sec = totalSec % 60
        return min + ":" + (sec < 10 ? "0" : "") + sec
    }

    function formatTimeDetailed(ms) {
        if (!ms || ms < 0) return "0:00:00"
        var totalSec = Math.floor(ms / 1000)
        var hr = Math.floor(totalSec / 3600)
        var min = Math.floor((totalSec % 3600) / 60)
        var sec = totalSec % 60
        if (hr > 0) {
            return hr + ":" + (min < 10 ? "0" : "") + min + ":" + (sec < 10 ? "0" : "") + sec
        }
        return min + ":" + (sec < 10 ? "0" : "") + sec
    }

    function lighten(color, amount) {
        return Qt.lighter(color, 1 + amount)
    }

    function darken(color, amount) {
        return Qt.darker(color, 1 + amount)
    }

    function withAlpha(color, alpha) {
        return Qt.rgba(color.r, color.g, color.b, alpha)
    }

    // ── Runtime theme mutators ──
    //
    // Seeded from main.qml's Component.onCompleted, NOT from this singleton's:
    // a QtObject singleton in a qt_add_qml_module is instantiated lazily, and
    // its completion is not ordered after SettingsBridge's construction, so the
    // accent sometimes landed on the config default only (visible as a stale
    // accent from an earlier session). main.qml already reads SettingsBridge at
    // completion, so seeding there is ordered by construction.

    // #RRGGBBAA -> a Qt colour, parsed by position.
    //
    // vc::Color writes #RRGGBBAA but Qt parses an 8-digit hex as #AARRGGBB, so
    // Qt.color() reads alpha out of red: the shipped opaque black became a
    // fully transparent window showing the wallpaper. Positional parsing is the
    // only way to be correct for both 6- and 8-digit values.
    function parseRgbaHex(value) {
        const text = String(value).trim()
        if (text.length === 0 || text.charAt(0) !== "#")
            return Qt.rgba(0, 0, 0, 1)
        const digits = text.substring(1)
        if (digits.length < 6)
            return Qt.rgba(0, 0, 0, 1)
        const channel = function(offset) {
            return parseInt(digits.substring(offset, offset + 2), 16) / 255
        }
        const r = channel(0)
        const g = channel(2)
        const b = channel(4)
        // Digits 7-8 are alpha when present; 6 digits means opaque.
        const a = digits.length >= 8 ? channel(6) : 1.0
        return Qt.rgba(r, g, b, a)
    }

    // The inverse of parseRgbaHex: emits #RRGGBBAA, the byte order vc::Color
    // reads and writes. A Qt colour's own toString() emits #AARRGGBB, which
    // would corrupt the alpha into red and survive a save and reload.
    function toRgbaHex(c) {
        const hex2 = function(v) {
            const s = Math.max(0, Math.min(255, Math.round(v * 255))).toString(16)
            return s.length === 1 ? "0" + s : s
        }
        return ("#" + hex2(c.r) + hex2(c.g) + hex2(c.b) + hex2(c.a)).toUpperCase()
    }

    // ── Contrast ──
    //
    // Shown live beside the colour pickers (T0189): a picker that accepts
    // anything and says nothing is how a user gets unreadable text.
    //
    // WCAG defines relative luminance on LINEARISED channels, not on the
    // gamma-encoded BT.601 values luma() uses. Conflating them understates
    // every ratio on a dark background — scripts/check-theme-contrast.py made
    // that mistake first — so the two functions stay distinct.

    // WCAG 2.x relative luminance.
    function relativeLuminance(c) {
        const channel = function (v) {
            return v <= 0.04045 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4)
        }
        return 0.2126 * channel(c.r) + 0.7152 * channel(c.g) + 0.0722 * channel(c.b)
    }

    // WCAG 2.x contrast ratio, 1.0 to 21.0.
    function contrastRatio(fg, bg) {
        const a = relativeLuminance(fg)
        const b = relativeLuminance(bg)
        const hi = a > b ? a : b
        const lo = a > b ? b : a
        return (hi + 0.05) / (lo + 0.05)
    }

    // One decimal plus :1 — readable at a glance; three places is fake
    // precision. Do not write a sample ratio as a quoted literal here: the
    // version-literal guard flags any digit-dot-digit string.
    function formatContrast(fg, bg) {
        return contrastRatio(fg, bg).toFixed(1) + ":1"
    }

    // ── Theme application ──
    //
    // One entry point: applyThemeById(). Startup seeding, the Settings selector,
    // the colour picker and reset all go through it, and it is the only
    // function that assigns `overrides`. A second apply path is a bug: two
    // paths are how the palette drifts out of sync with the persisted config.

    // Resolve a requested id into one that can be applied: an unknown id falls
    // back to the default so the window always has a palette. Deliberately does
    // NOT write the fallback back to config.toml — a theme that failed to load
    // once should load on the next launch, not be silently overwritten.
    function resolveThemeId(requested) {
        const id = String(requested === undefined || requested === null ? "" : requested)
                      .trim().toLowerCase()
        if (id === customThemeId)
            return customThemeId
        if (id.length === 0)
            return ThemeDefinitions.defaultId
        // 'dark' is the pre-engine id that every existing config carries;
        // mapping it to chadvis-dark keeps the look unchanged on upgrade.
        if (id === "dark")
            return ThemeDefinitions.fallbackId
        if (ThemeDefinitions.has(id))
            return id
        return ThemeDefinitions.defaultId
    }

    function availableThemeIds() {
        return ThemeDefinitions.ids()
    }

    function themeDisplayName(id) {
        if (id === customThemeId)
            return "Custom"
        const definition = ThemeDefinitions.definition(id)
        return definition ? definition.displayName : id
    }

    function themeDescription(id) {
        if (id === customThemeId)
            return "Your own accent and background, with the rest derived."
        const definition = ThemeDefinitions.definition(id)
        return definition ? definition.description : ""
    }

    // `custom` is never a file: the persisted accent and background, with all
    // other tokens derived.
    function customOverrides() {
        return {
            accent: toRgbaHex(parseRgbaHex(SettingsBridge.accentColor)),
            background: toRgbaHex(parseRgbaHex(SettingsBridge.backgroundColor))
        }
    }

    // Does NOT write SettingsBridge.themeName — that is the Settings panel's
    // commit, so selecting a theme previews live without persisting. It DOES
    // write the derived accent/background, which stay in config.toml for real
    // builds that read them.
    function applyThemeById(requested) {
        const id = resolveThemeId(requested)
        if (id === customThemeId) {
            theme.overrides = customOverrides()
        } else {
            const definition = ThemeDefinitions.definition(id)
            theme.overrides = definition ? definition.colors : {}
        }
        theme.currentThemeId = id
        commit()
    }

    // Persist the two derived bases, then announce once.
    //
    // `accent` and `background` are bindings on `overrides`, just reassigned;
    // QML re-evaluates a dirty binding when it is read, so these two reads see
    // the new colours. That ordering is why `overrides` is assigned wholesale;
    // test_ThemeQml.cpp pins the invalidation. The persistence side is untested
    // because it would write the real config.toml.
    function commit() {
        SettingsBridge.accentColor = toRgbaHex(accent)
        SettingsBridge.backgroundColor = toRgbaHex(background)
        themeChanged()
    }

    // The colour picker's entry point. Picking a colour means the theme is now
    // the user's own: it becomes `custom` carrying over the previous theme's
    // tokens, so editing e.g. gruvbox's accent keeps gruvbox's text and borders.
    function applyAccent(baseColor) {
        theme.overrides = Object.assign({}, theme.overrides,
                                        { accent: toRgbaHex(parseRgbaHex(baseColor)) })
        theme.currentThemeId = customThemeId
        commit()
    }

    // See applyAccent. Same mechanism, different base.
    function applyBackground(baseColor) {
        theme.overrides = Object.assign({}, theme.overrides,
                                        { background: toRgbaHex(parseRgbaHex(baseColor)) })
        theme.currentThemeId = customThemeId
        commit()
    }
}
