// Themed ComboBox chrome: raised surface, small radius, caption display text.
//
// Overrides: contentFont (display text font) and contentLeftPadding (left inset).

import QtQuick
import QtQuick.Controls
import ChadVis

ComboBox {
    id: root

    property font contentFont: Theme.fontCaption
    property int contentLeftPadding: 8

    contentItem: Text {
        text: root.displayText
        color: Theme.textPrimary
        font: root.contentFont
        verticalAlignment: Text.AlignVCenter
        leftPadding: root.contentLeftPadding
    }

    background: Rectangle {
        color: Theme.surfaceRaised
        radius: Theme.radiusSmall
        border.color: Theme.border
    }
}
