// Theme selector and colour picker — the whole Appearance panel.
//
// Two halves with different commit rules:
//   1. THEME: selecting previews live, Apply commits. They are separate because
//      a theme repaints every token, and a user who picks the wrong one should
//      be able to back out without saving it.
//   2. COLOUR: commits immediately, because the picker already has Cancel — the
//      edit is undone by closing the popup, so a committed edit is a finished
//      one. Using a colour makes the active theme `custom` and inherits the
//      theme it came from, so editing gruvbox's accent leaves gruvbox's text
//      ramp in place instead of snapping to a bare derivation.
//
// The panel once held two AppTextFields whose text was bound to Theme.accent: a
// color in a string field, which qmllint calls incompatible-type and which
// yields a coerced string, not hex. The hex fields below are string to string
// (Theme.toRgbaHex in, never Theme.accent into text) and are tracked with a
// Connections handler rather than a binding, because a bound TextField loses
// its binding the first time the user types and QML cannot put it back.

import QtQuick
import QtQuick.Layouts
import ChadVis
import "../../components"

ColumnLayout {
    id: root
    Layout.fillWidth: true
    spacing: Theme.spacingMedium

    SectionHeader { text: "Appearance" }

    // ── Theme ──

    GridLayout {
        Layout.fillWidth: true
        columns: 2
        columnSpacing: Theme.spacingMedium
        rowSpacing: Theme.spacingSmall

        Text {
            text: "Theme"
            color: Theme.textSecondary
            font: Theme.fontCaption
        }

        AppComboBox {
            id: themeCombo
            Layout.fillWidth: true
            Accessible.name: "Theme"
            // The model is display names; currentIndex tracks the applied theme,
            // not the last click, so a cancelled preview snaps back. -1 is real
            // here: an unknown --theme value resolves to none of these before
            // the fallback chain runs.
            model: Theme.availableThemeIds().map(function (id) {
                return Theme.themeDisplayName(id)
            })

            onActivated: (index) => {
                // Preview only. Apply() is what commits.
                Theme.applyThemeById(Theme.availableThemeIds()[index])
                pendingThemeId = Theme.currentThemeId
            }
        }
    }

    Text {
        Layout.fillWidth: true
        text: Theme.themeDescription(Theme.currentThemeId)
        color: Theme.textDisabled
        font: Theme.fontCaption
        wrapMode: Text.WordWrap
        visible: text.length > 0
    }

    // ── Colour ──

    GridLayout {
        Layout.fillWidth: true
        columns: 2
        columnSpacing: Theme.spacingMedium
        rowSpacing: Theme.spacingSmall

        Text {
            text: "Accent"
            color: Theme.textSecondary
            font: Theme.fontCaption
        }

        RowLayout {
            spacing: Theme.spacingSmall

            AppColorPicker {
                id: accentPicker
                Layout.preferredWidth: Theme.inputHeight
                accessibleName: "Accent colour"
                value: Theme.accent
                onPicked: (c) => Theme.applyAccent(c)
            }

            AppTextField {
                id: accentHex
                Layout.fillWidth: true
                Accessible.name: "Accent colour hex value"
                text: Theme.toRgbaHex(Theme.accent)
                onEditingFinished: {
                    const wanted = text.trim().toUpperCase()
                    if (wanted !== Theme.toRgbaHex(Theme.accent))
                        Theme.applyAccent(wanted)
                    else
                        text = Theme.toRgbaHex(Theme.accent)
                }
            }
        }

        Text {
            text: "Background"
            color: Theme.textSecondary
            font: Theme.fontCaption
        }

        RowLayout {
            spacing: Theme.spacingSmall

            AppColorPicker {
                id: backgroundPicker
                Layout.preferredWidth: Theme.inputHeight
                accessibleName: "Background colour"
                value: Theme.background
                onPicked: (c) => Theme.applyBackground(c)
            }

            AppTextField {
                id: backgroundHex
                Layout.fillWidth: true
                Accessible.name: "Background colour hex value"
                text: Theme.toRgbaHex(Theme.background)
                onEditingFinished: {
                    const wanted = text.trim().toUpperCase()
                    if (wanted !== Theme.toRgbaHex(Theme.background))
                        Theme.applyBackground(wanted)
                    else
                        text = Theme.toRgbaHex(Theme.background)
                }
            }
        }
    }

    // ── Contrast readout ──
    //
    // The picker will happily accept 1.4:1 grey text and then say nothing, and
    // why-is-everything-grey is a bad afternoon. Both numbers are bindings, so
    // they cannot drift. surfaceRaised is the surface labels actually sit on;
    // measuring against background would flatter every number by a full step.

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.spacingMedium

        Text {
            text: "Body text"
            color: Theme.textSecondary
            font: Theme.fontCaption
        }

        Text {
            text: Theme.formatContrast(Theme.textPrimary, Theme.surfaceRaised)
            color: Theme.contrastRatio(Theme.textPrimary, Theme.surfaceRaised) >= 4.5
                   ? Theme.success : Theme.warning
            font: Theme.fontCaption
        }

        Text {
            text: "Secondary"
            color: Theme.textSecondary
            font: Theme.fontCaption
        }

        Text {
            text: Theme.formatContrast(Theme.textSecondary, Theme.surfaceRaised)
            color: Theme.contrastRatio(Theme.textSecondary, Theme.surfaceRaised) >= 4.5
                   ? Theme.success : Theme.warning
            font: Theme.fontCaption
        }

        Text {
            text: "Accent as focus ring"
            color: Theme.textSecondary
            font: Theme.fontCaption
        }

        Text {
            text: Theme.formatContrast(Theme.accent, Theme.surfaceRaised)
            // 3:1, not 4.5: the accent is a component outline (WCAG 1.4.11),
            // not body text.
            color: Theme.contrastRatio(Theme.accent, Theme.surfaceRaised) >= 3.0
                   ? Theme.success : Theme.warning
            font: Theme.fontCaption
        }

        Item { Layout.fillWidth: true }
    }

    Text {
        Layout.fillWidth: true
        text: "Contrast is measured as you change colours. Body text needs 4.5:1; "
              + "the accent, as a focus ring, needs 3:1."
        color: Theme.textDisabled
        font: Theme.fontCaption
        wrapMode: Text.WordWrap
    }

    // ── Buttons ──

    RowLayout {
        spacing: Theme.spacingSmall

        AppButton {
            text: "Reset to Default"
            onClicked: {
                Theme.applyThemeById(ThemeDefinitions.defaultId)
                pendingThemeId = Theme.currentThemeId
            }
        }

        Item { Layout.fillWidth: true }

        AppButton {
            text: "Apply"
            highlighted: true
            onClicked: root.apply()
        }
    }

    Text {
        Layout.fillWidth: true
        text: SettingsBridge.sessionTheme.length > 0
              ? "--theme " + SettingsBridge.sessionTheme + " is active for this session. Saving here "
                + "stores a theme that will apply on the next launch."
              : "Changes are saved when you apply them."
        color: Theme.textDisabled
        font: Theme.fontCaption
        wrapMode: Text.WordWrap
    }

    /// The id to commit. Empty means whatever is applied now, so an untouched
    /// panel does not rewrite the stored value on Apply.
    property string pendingThemeId: ""

    /// Writes the theme id only; the colours are already persisted by
    /// Theme.commit(), which every apply path goes through.
    function apply() {
        SettingsBridge.themeName = pendingThemeId.length > 0
                                   ? pendingThemeId
                                   : Theme.currentThemeId
    }

    // currentIndex is set imperatively from the id rather than bound, because
    // the model holds display names and Theme reports ids: a binding between the
    // two needs a lookup that silently does nothing for an id not in the list.
    Component.onCompleted: {
        pendingThemeId = Theme.currentThemeId
        syncThemeCombo()
    }

    function syncThemeCombo() {
        const ids = Theme.availableThemeIds()
        const index = ids.indexOf(Theme.currentThemeId)
        if (index >= 0)
            themeCombo.currentIndex = index
    }

    Connections {
        target: Theme
        function onThemeChanged() {
            accentHex.text = Theme.toRgbaHex(Theme.accent)
            backgroundHex.text = Theme.toRgbaHex(Theme.background)
            accentPicker.value = Theme.accent
            backgroundPicker.value = Theme.background
        }
        function onCurrentThemeIdChanged() {
            root.syncThemeCombo()
        }
    }
}
