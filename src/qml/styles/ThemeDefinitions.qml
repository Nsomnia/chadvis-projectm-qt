// Built-in theme definitions — data only, no logic.
//
// A theme is a named token set. Adding one must mean adding an entry to
// `builtin` and a line to the Settings combo, with no change to Theme.qml,
// SettingsBridge, ConfigParsers or the Settings window; needing more means the
// engine is unfinished.
//
// Storage: docs/dev/THEME-ENGINE-PLAN.md §8.1 wants JSON under
// resources/themes/ so built-ins and user files share one parser and validator.
// QML cannot enumerate a directory or read a file synchronously, so that needs
// the C++ ThemeCatalog, which does not exist yet. This file is what moves to
// JSON when it lands; nothing else changes.
//
// Every hex value is #RRGGBBAA. Qt parses an 8-digit hex as #AARRGGBB, so a
// definition is never handed to Qt.color(): Theme.qml runs it through
// parseRgbaHex().
//
// Token semantics: supply the base colours and any literal worth pinning;
// omitted tokens are derived by Theme.qml's ramp() rules, so accent +
// background alone yield a complete usable theme.
//
// Palettes are unreviewed against a real window: §16.5 requires a screenshot
// plus contrast numbers before they ship.

pragma Singleton

import QtQuick

QtObject {
    id: definitions

    /// Theme for a fresh install. `dark` is the legacy alias that migrates to
    /// chadvis-dark, so this is not chadvis-dark (§7.2).
    readonly property string defaultId: "material"

    /// Last-resort palette, compiled in so a corrupt resource cannot leave the
    /// window unpainted (§6.3). This is the old chadvis look.
    readonly property string fallbackId: "chadvis-dark"

    /// Ordered: the Settings combo shows this order, so the most likely picks
    /// come first.
    readonly property var builtin: ({
        "material": {
            displayName: "Material",
            description: "Material 3 dark. Purple accent, neutral greys, coloured error.",
            isDark: true,
            author: "ChadVis (built-in)",
            colors: {
                accent:          "#BB86FCFF",
                background:      "#121212FF",
                surface:         "#1E1E1EFF",
                surfaceRaised:   "#2A2A2AFF",
                textPrimary:     "#E1E1E5FF",
                textSecondary:   "#9A9AA0FF",
                textDisabled:    "#7A7A7AFF",
                textOnAccent:    "#1A1A1AFF",
                success:         "#4CAF50FF",
                warning:         "#FFB300FF",
                error:           "#CF6679FF",
                border:          "#3A3A3AFF",
                borderLight:     "#4A4A4AFF"
            }
        },

        "chadvis-dark": {
            displayName: "ChadVis Dark",
            description: "The original ChadVis look. Green accent on near-black.",
            isDark: true,
            author: "ChadVis (built-in)",
            colors: {
                accent:          "#00FF88FF",
                // Near-black, not pure black: on a real display #000 reads as a
                // hole and leaves the three surfaces nearly identical planes.
                background:      "#0A0A0AFF",
                surface:         "#131313FF",
                surfaceRaised:   "#1C1C1CFF",
                textPrimary:     "#E0E0E0FF",
                textSecondary:   "#888888FF",
                textDisabled:    "#6A6A6AFF",
                textOnAccent:    "#1A1A1AFF",
                success:         "#00FF88FF",
                warning:         "#FFB300FF",
                error:           "#FF4444FF",
                border:          "#2A2A2AFF",
                borderLight:     "#404040FF"
            }
        },

        "gruvbox": {
            displayName: "Gruvbox",
            description: "Gruvbox dark. Warm retro palette, muted teal accent.",
            isDark: true,
            author: "ChadVis (built-in)",
            colors: {
                // bg0/bg1/bg2/bg3. surfaceRaised is NOT gruvbox bg2: its fg2
                // measures 3.17:1 there, a third of AA for text-bearing raised
                // controls, so this sits between bg1 and bg2 instead.
                accent:          "#83A598FF",   // gruvbox fg4, not the dark #458588
                background:      "#282828FF",   // bg0
                surface:         "#3C3836FF",   // bg1
                surfaceRaised:   "#454039FF",   // between bg1 and bg2
                textPrimary:     "#EBDBB2FF",   // fg1
                textSecondary:   "#DCB378FF",   // between fg2 and fg1; fg2 fails AA on bg1
                textDisabled:    "#7C6F64FF",   // gray
                textOnAccent:    "#282828FF",   // bg0 on the light fg4
                // Links are TEXT and need 4.5:1; the accent needs only 3:1 as a
                // focus ring. fg4 is 3.81:1 on the raised surface, so the link
                // is a lighter step of the same teal.
                textLink:        "#98B4AAFF",
                success:         "#B8BB26FF",   // green
                warning:         "#FABD2FFF",   // yellow
                error:           "#FB5B48FF",   // red, 10% toward white (2.98:1 unmodified)
                border:          "#504945FF",   // bg2
                borderLight:     "#665C54FF"    // bg3
            }
        },

        "nord": {
            displayName: "Nord",
            description: "Nord. Cool arctic palette, frost blue accent.",
            isDark: true,
            author: "ChadVis (built-in)",
            colors: {
                // nord1 is nord's polar-night highlight where frost2 sits at
                // 4.31:1, just under AA for a link, so the raised step is nord0
                // and nord1 is reserved for the overlay, which carries no body
                // text.
                accent:          "#88C0D0FF",   // frost2
                background:      "#2E3440FF",   // nord0 base
                surface:         "#3B4252FF",   // nord0
                surfaceRaised:   "#3B4252FF",   // nord0
                textPrimary:     "#ECEFF4FF",   // snow storm
                textSecondary:   "#D8DEE9FF",   // snow storm
                textDisabled:    "#7B88A1FF",   // frost3
                textOnAccent:    "#2E3440FF",   // nord0 on frost2
                // Aurora red is 2.46:1 on nord0, under the 3:1 a status colour
                // needs. One step lighter stays unmistakably aurora red.
                error:           "#C97980FF",   // aurora red, 15% toward white
                success:         "#A3BE8CFF",   // aurora green
                warning:         "#EBCB8BFF",   // aurora yellow
                border:          "#4C566AFF",   // nord2
                borderLight:     "#5E6B85FF"    // nord3
            }
        }
    })

    /// Theme ids in display order.
    function ids() {
        return Object.keys(builtin)
    }

    function has(id) {
        return id !== undefined && id !== null && Object.prototype.hasOwnProperty.call(builtin, id)
    }

    function definition(id) {
        return has(id) ? builtin[id] : undefined
    }
}
