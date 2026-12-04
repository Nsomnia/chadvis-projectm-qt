// Pulsing status dot: play/pause activity and the REC indicator.
//
// Defaults match the recording dots (8 px, recording red, 500 ms);
// play/pause callers override size/dimOpacity/periodMs.

import QtQuick
import ChadVis

Rectangle {
    id: root

    /// True shows the active colour and pulses
    property bool active: false
    /// Colour while active; inactive dims to Theme.textDisabled
    property color baseColor: Theme.recording
    /// Dot diameter
    property int size: 8
    /// Lowest opacity reached by the pulse
    property real dimOpacity: 0.3
    /// Duration of each fade half-cycle in ms
    property int periodMs: 500

    width: root.size
    height: root.size
    radius: width / 2
    color: root.active ? root.baseColor : Theme.textDisabled

    SequentialAnimation on opacity {
        running: root.active
        loops: Animation.Infinite
        NumberAnimation { to: root.dimOpacity; duration: root.periodMs }
        NumberAnimation { to: 1.0; duration: root.periodMs }
    }
}
