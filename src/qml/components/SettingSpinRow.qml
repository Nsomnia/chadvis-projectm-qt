// Label + themed SpinBox row for settings panels.
//
//   SettingSpinRow {
//       label: "Audio Buffer"
//       from: 10; to: 1000; stepSize: 10
//       value: SettingsBridge.audioBufferSize
//       onValueMoved: (val) => SettingsBridge.audioBufferSize = val
//   }

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import ChadVis

RowLayout {
    id: root

    /// Left-side setting label; also the SpinBox's screen-reader name
    property string label: ""
    property int from: 0
    property int to: 99
    property int stepSize: 1
    /// Currently displayed value (bind to the backing setting)
    property int value: 0

    /// Emitted on user change, not on programmatic rebinding
    signal valueMoved(int val)

    Layout.fillWidth: true

    Text {
        text: root.label
        color: Theme.textSecondary
        font: Theme.fontCaption
        Layout.fillWidth: true
    }

    SpinBox {
        from: root.from
        to: root.to
        stepSize: root.stepSize
        value: root.value
        onValueModified: root.valueMoved(value)
        // The label is a sibling Text, so without this a reader announced a
        // bare number with no idea what it adjusted.
        Accessible.name: root.label
        background: Rectangle {
            color: Theme.surfaceRaised
            radius: Theme.radiusSmall
            border.color: Theme.border
        }
    }
}
