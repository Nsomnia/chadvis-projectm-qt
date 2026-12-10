// Suno-first desktop shell with a persistent projectM Video surface.
//
// Navigation: Library → Explore → Create → Listen → Video → Settings. Settings
// is a second ApplicationWindow owned here. The Video view stays instantiated
// for the whole process so its native projectM QWindow and GL context are never
// recreated while switching pages.
//
// Navigation state persists through the SettingsBridge UI keys: expandedPanel
// (active view) and sidebarWidth (rail expanded or collapsed).

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Window
import ChadVis
import "components"
import "views"

ApplicationWindow {
    id: mainWindow

    visible: true
    width: 1400
    height: 900
    minimumWidth: 800
    minimumHeight: 600

    readonly property var viewMeta: {
        "library":  { label: "Library" },
        "lineage":  { label: "Lineage" },
        "notifications": { label: "Notifications" },
        "discover": { label: "Explore" },
        "browse":   { label: "Browse" },
        "create":   { label: "Create" },
        "listen":   { label: "Listen" },
        "video":    { label: "Video" },
        "settings": { label: "Settings" }
    }

    property string activeView: "library"
    property string returnView: "library"

    onActiveViewChanged: {
        if (activeView !== "settings")
            SettingsBridge.expandedPanel = activeView
    }

    function navigate(viewId) {
        if (!viewMeta.hasOwnProperty(viewId))
            return

        if (viewId === "settings") {
            if (activeView !== "settings")
                returnView = activeView
            activeView = "settings"
            // A window is shown with show(); QWindow has no open(). This window
            // is Qt.ApplicationModal, so show() may run a nested event loop and
            // return only when it closes, making a later raise() a no-op on a
            // hidden window. Branching on visibility is correct either way.
            if (settingsWindow.visible) {
                settingsWindow.raise()
                settingsWindow.requestActivate()
            } else {
                settingsWindow.show()
            }
            return
        }

        activeView = viewId
        if (settingsWindow.visible)
            settingsWindow.close()
    }

    property bool railUserExpanded: true
    readonly property bool railEffectiveExpanded:
        railUserExpanded && width >= Theme.navRailAutoCollapseBelow

    function setRailExpanded(expanded) {
        railUserExpanded = expanded
        SettingsBridge.sidebarWidth = expanded ? Theme.navRailWidthExpanded
                                               : Theme.navRailWidthCollapsed
    }

    // ── Fullscreen ──
    //
    // Fullscreen is a property of THIS QQuickWindow, not of the native projectM
    // QWindow: VisualizerWindow is never shown top-level (no C++ calls show() on
    // it; it exists only as a QQuickWindowContainer child), so showFullScreen()
    // on it is inert — and the nav rail, header, footer, overlay and karaoke
    // layers are QML siblings in this scene and would stay on screen anyway.
    // The old native F-toggle and left-double-click path was deleted as dead:
    // it latched its own fullscreen flag while the chrome stayed visible.
    //
    // Derived from `visibility` rather than stored in a flag, so a
    // window-manager exit (macOS Escape, the green button) cannot leave the
    // shell believing it is still fullscreen and unable to re-enter.
    readonly property bool fullscreenActive: visibility === Window.FullScreen

    readonly property var contentViews: ["library", "lineage", "notifications", "discover",
                                        "browse", "create", "listen", "video"]

    // Geometry is captured on the way in and re-applied on the way out: Qt does
    // not guarantee that leaving fullscreen restores the previous size, and a
    // lost size would be a permanently squashed window.
    property string viewBeforeFullscreen: ""
    property real restoreX: 0
    property real restoreY: 0
    property real restoreWidth: 0
    property real restoreHeight: 0

    // The ordered place persisted colours are restored from. It lives on the
    // shell, not in Theme.qml, because a singleton's own onCompleted is not
    // ordered after SettingsBridge's construction and seeded a stale accent.
    //
    // One call now that a theme is a definition: applyThemeById() resolves the
    // stored id through the fallback chain (unknown -> default, legacy dark ->
    // chadvis-dark, custom -> the user's own accent/background) and repaints
    // every token.
    function applyTheme() {
        // A --theme override wins for this session only: the value is a
        // CONSTANT property that never reaches Config, so the saved theme is
        // still what the next launch starts from. The Settings selector shows
        // the override as active, so the UI never lies about the palette.
        const session = SettingsBridge.sessionTheme
        Theme.applyThemeById(session && session.length > 0 ? session : SettingsBridge.themeName)
    }

    function setFullscreen(on) {
        if (on === fullscreenActive)
            return

        if (on) {
            viewBeforeFullscreen = activeView
            restoreX = x
            restoreY = y
            restoreWidth = width
            restoreHeight = height
            // Fullscreen means the visualizer, full bleed, so reveal its page.
            navigate("video")
            visibility = Window.FullScreen
        } else {
            visibility = Window.Windowed
            x = restoreX
            y = restoreY
            width = restoreWidth
            height = restoreHeight
            // Round-trip back to where the user was, mirroring returnView.
            // Guarded on contentViews so a stale settings can never re-open a
            // window.
            if (contentViews.indexOf(viewBeforeFullscreen) >= 0
                    && activeView === "video")
                navigate(viewBeforeFullscreen)
            viewBeforeFullscreen = ""
        }
    }

    // A bare-letter shortcut must not fire while typing, or every f typed into
    // a search box would fullscreen the app. The short ancestor walk covers
    // both a focused TextField and a focused TextInput/TextEdit inside its
    // contentItem.
    readonly property bool textEntryFocused: {
        var item = activeFocusItem
        for (var depth = 0; item && depth < 4; ++depth) {
            if (item instanceof TextInput || item instanceof TextEdit
                    || item instanceof TextField || item instanceof TextArea)
                return true
            item = item.parent
        }
        return false
    }

    // Only a single unmodified character can be typed by accident. A
    // modifier-bound or function key is never swallowed by a text field.
    readonly property bool fullscreenKeyConflictsWithTyping:
        /^[A-Za-z0-9]$/.test(String(SettingsBridge.keyboardToggleFullscreen).trim())

    Component.onCompleted: {
        // Theme seeding happens here, not in Theme.qml's own onCompleted: a
        // QtObject singleton is instantiated lazily, unordered against
        // SettingsBridge's construction, which seeded the accent from the
        // config default only sometimes. This component already reads
        // SettingsBridge at completion, so it is ordered by construction.
        applyTheme()
        const savedView = String(SettingsBridge.expandedPanel)
        activeView = contentViews.indexOf(savedView) >= 0 ? savedView : "library"
        returnView = activeView
        railUserExpanded = SettingsBridge.sidebarWidth > 100
    }

    onClosing: SettingsBridge.save()

    title: {
        var result = "ChadVis"
        if (AudioBridge.currentTrack.title)
            result = AudioBridge.currentTrack.artist + " — " + AudioBridge.currentTrack.title + " | " + result
        if (RecordingBridge.isRecording)
            result = "REC — " + result
        return result
    }

    background: Rectangle {
        color: Theme.background
    }

    palette.window: Theme.background
    palette.windowText: Theme.textPrimary
    palette.base: Theme.surfaceRaised
    palette.alternateBase: Theme.backgroundAlt
    palette.text: Theme.textPrimary
    palette.button: Theme.surfaceRaised
    palette.buttonText: Theme.textPrimary
    palette.brightText: Theme.textPrimary
    palette.light: Theme.surfaceOverlay
    palette.midlight: Theme.borderLight
    palette.mid: Theme.border
    palette.dark: Theme.backgroundAlt
    palette.shadow: Theme.withAlpha(Theme.background, 0.65)
    palette.highlight: Theme.accent
    palette.highlightedText: Theme.textOnAccent
    palette.link: Theme.textLink
    palette.linkVisited: Theme.accentLight
    palette.toolTipBase: Theme.surfaceOverlay
    palette.toolTipText: Theme.textPrimary

    header: ToolBar {
        // Fullscreen drops the chrome; the explicit height collapse also frees
        // the space on platforms that reserve an invisible bar.
        visible: !mainWindow.fullscreenActive
        implicitHeight: mainWindow.fullscreenActive ? 0 : Theme.topBarHeight

        background: Rectangle {
            color: Theme.surface

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: Theme.border
            }
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: Theme.spacingMedium
            anchors.rightMargin: Theme.spacingSmall
            spacing: Theme.spacingMedium

            Text {
                text: mainWindow.viewMeta[mainWindow.activeView].label
                color: Theme.accent
                font: Theme.fontSubtitle
            }

            Rectangle {
                Layout.preferredWidth: 1
                Layout.preferredHeight: Theme.topBarHeight - 16
                color: Theme.border
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingSmall

                PulseIndicator {
                    Layout.preferredWidth: Theme.iconSmall
                    Layout.preferredHeight: Theme.iconSmall
                    active: AudioBridge.isPlaying
                    baseColor: Theme.success
                    size: Theme.iconSmall
                    dimOpacity: 0.5
                    periodMs: 800
                }

                Text {
                    Layout.fillWidth: true
                    text: AudioBridge.currentTrack.title || "No Track Selected"
                    color: Theme.textPrimary
                    font: Theme.fontBody
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }

                Text {
                    visible: AudioBridge.currentTrack.artist !== ""
                    text: AudioBridge.currentTrack.artist
                        ? "— " + AudioBridge.currentTrack.artist
                        : ""
                    color: Theme.textSecondary
                    font: Theme.fontBody
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }
            }

            Rectangle {
                visible: RecordingBridge.isRecording
                implicitWidth: recRow.implicitWidth + Theme.spacingMedium
                implicitHeight: 24
                radius: Theme.radiusSmall
                color: Theme.recording

                RowLayout {
                    id: recRow
                    anchors.centerIn: parent
                    spacing: Theme.spacingSmall

                    PulseIndicator {
                        Layout.preferredWidth: 7
                        Layout.preferredHeight: 7
                        active: true
                        baseColor: Theme.textPrimary
                    }

                    Text {
                        text: "REC"
                        color: Theme.textPrimary
                        font: Theme.fontCaptionStrong
                    }
                }
            }

            AccountChip {
                onNavigateRequested: mainWindow.navigate("settings")
            }
        }
    }

    footer: ToolBar {
        visible: !mainWindow.fullscreenActive
        implicitHeight: mainWindow.fullscreenActive ? 0 : Theme.statusBarHeight

        background: Rectangle {
            color: Theme.surface

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                height: 1
                color: Theme.border
            }
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: Theme.spacingSmall
            anchors.rightMargin: Theme.spacingSmall

            Text {
                text: AudioBridge.isPlaying ? "Playing" : "Stopped"
                color: Theme.textSecondary
                font: Theme.fontCaption
            }

            Item { Layout.fillWidth: true }

            Text {
                text: PresetBridge.currentPreset && PresetBridge.currentPreset.name
                      ? PresetBridge.currentPreset.name
                      : "No Preset"
                color: Theme.textSecondary
                font: Theme.fontCaption
                elide: Text.ElideRight
                Layout.maximumWidth: 200
            }

            Rectangle {
                Layout.preferredWidth: 1
                Layout.preferredHeight: Theme.statusBarHeight - 8
                color: Theme.border
            }

            Text {
                text: "v" + SettingsBridge.version + " · Suno Desktop"
                color: Theme.textSecondary
                font: Theme.fontCaption
            }
        }
    }

    Item {
        anchors.fill: parent

        NavRail {
            id: navRail
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            z: 10

            visible: !mainWindow.fullscreenActive

            activeView: mainWindow.activeView
            expanded: mainWindow.railEffectiveExpanded

            onNavigate: function(viewId) {
                mainWindow.navigate(viewId)
            }
            onExpandToggled: mainWindow.setRailExpanded(!mainWindow.railUserExpanded)
        }

        Item {
            id: viewHost
            anchors.top: parent.top
            // The transport is shell chrome, not a Listen-view detail: from any
            // view the user must be able to pause what they started. Reserving
            // its strip here keeps it off the bottom row of every view.
            anchors.bottom: globalTransport.visible ? globalTransport.top : parent.bottom
            anchors.right: parent.right
            // The rail width is reserved only while it is on screen; fullscreen
            // reclaims the strip for the visualizer.
            anchors.left: mainWindow.fullscreenActive ? parent.left : navRail.right
            clip: true

            LibraryView {
                anchors.fill: parent
                visible: mainWindow.activeView === "library"
                opacity: visible ? 1 : 0
                Behavior on opacity {
                    NumberAnimation {
                        duration: Theme.durationNormal
                        easing.type: Easing.OutCubic
                    }
                }
            }

            LineageView {
                anchors.fill: parent
                visible: mainWindow.activeView === "lineage"
                opacity: visible ? 1 : 0
                Behavior on opacity {
                    NumberAnimation {
                        duration: Theme.durationNormal
                        easing.type: Easing.OutCubic
                    }
                }
            }

            NotificationsView {
                anchors.fill: parent
                visible: mainWindow.activeView === "notifications"
                opacity: visible ? 1 : 0
                onNavigateRequested: function(viewId) {
                    mainWindow.navigate(viewId)
                }
                Behavior on opacity {
                    NumberAnimation {
                        duration: Theme.durationNormal
                        easing.type: Easing.OutCubic
                    }
                }
            }

            DiscoverView {
                anchors.fill: parent
                visible: mainWindow.activeView === "discover"
                opacity: visible ? 1 : 0
                onNavigateRequested: function(viewId) {
                    mainWindow.navigate(viewId)
                }
                Behavior on opacity {
                    NumberAnimation {
                        duration: Theme.durationNormal
                        easing.type: Easing.OutCubic
                    }
                }
            }

            BrowseView {
                anchors.fill: parent
                visible: mainWindow.activeView === "browse"
                opacity: visible ? 1 : 0
                Behavior on opacity {
                    NumberAnimation {
                        duration: Theme.durationNormal
                        easing.type: Easing.OutCubic
                    }
                }
            }

            CreateView {
                anchors.fill: parent
                visible: mainWindow.activeView === "create"
                opacity: visible ? 1 : 0
                Behavior on opacity {
                    NumberAnimation {
                        duration: Theme.durationNormal
                        easing.type: Easing.OutCubic
                    }
                }
            }

            ListenView {
                anchors.fill: parent
                visible: mainWindow.activeView === "listen"
                opacity: visible ? 1 : 0
                Behavior on opacity {
                    NumberAnimation {
                        duration: Theme.durationNormal
                        easing.type: Easing.OutCubic
                    }
                }
            }

            // Persistent for the process lifetime: WindowContainer owns the
            // native projectM QWindow, so this view must never be unloaded.
            VideoView {
                anchors.fill: parent
                visible: mainWindow.activeView === "video"
                opacity: visible ? 1 : 0
                Behavior on opacity {
                    NumberAnimation {
                        duration: Theme.durationNormal
                        easing.type: Easing.OutCubic
                    }
                }
            }
        }

        // One transport for the whole shell: every view can start a track, and
        // a bar that lived only inside Listen disappeared as soon as the user
        // navigated away from it. It reads the playlist's current item through
        // AudioBridge, so a local file and a downloaded clip are the same queue
        // entry here.
        TransportBar {
            id: globalTransport
            anchors.left: mainWindow.fullscreenActive ? parent.left : navRail.right
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.leftMargin: Theme.spacingMedium
            anchors.rightMargin: Theme.spacingMedium
            anchors.bottomMargin: Theme.spacingSmall
            visible: !mainWindow.fullscreenActive
            compact: mainWindow.width < 1000
            z: 15
        }
    }

    SettingsWindow {
        id: settingsWindow
        // Named so C++ can address this window by identity rather than by
        // position: VideoView's native container is a QQuickWindow too.
        objectName: "settingsWindow"
        transientParent: mainWindow
        modality: Qt.ApplicationModal
    }

    // T0046: this was an onClosing handler on the SettingsWindow instance
    // above. A handler declared on an instance REPLACES the component's own
    // handler instead of adding to it, so SettingsWindow.qml's onClosing —
    // which applies the appearance page and saves — never ran and every accent
    // edit was silently discarded on close.
    //
    // Connections is additive, which is the only reason both handlers survive.
    // The same trap applies to every signal the component handles itself: do
    // not move one of these back onto the instance.
    Connections {
        target: settingsWindow

        function onClosing() {
            if (mainWindow.activeView === "settings") {
                Qt.callLater(function() {
                    mainWindow.activeView = mainWindow.returnView
                })
            }
        }
    }

    // T0197: applyTheme() ran once at completion, so a theme written by any
    // path other than the Appearance panel (config reload, this window's save,
    // a future import) left the shell on the old palette until the next launch.
    // Re-running it on the notify signal is the whole fix: it is idempotent and
    // cheap, and a session override still wins because it reads sessionTheme
    // first.
    Connections {
        target: SettingsBridge

        function onThemeNameChanged() {
            mainWindow.applyTheme()
        }
    }

    Shortcut {
        sequence: SettingsBridge.keyboardPlayPause
        enabled: !settingsWindow.visible
        onActivated: AudioBridge.togglePlayPause()
    }

    Shortcut {
        sequence: SettingsBridge.keyboardNextTrack
        enabled: !settingsWindow.visible
        onActivated: AudioBridge.next()
    }

    Shortcut {
        sequence: SettingsBridge.keyboardPrevTrack
        enabled: !settingsWindow.visible
        onActivated: AudioBridge.previous()
    }

    // F and F11 are two bindings for the SAME action, not a primary and a
    // fallback. F is user-configurable (default F) and suppressed during text
    // entry because a bare letter is typeable; F11 is unconditional because a
    // text field can never consume a function key. They cannot double-fire:
    // distinct key events, and no native branch survives to collide with.
    //
    // Revealing the Video page is a precondition of the action, not a leftover:
    // fullscreen is defined as the visualizer, full bleed, and setFullscreen()
    // returns to the previous view on the way out.
    Shortcut {
        sequence: SettingsBridge.keyboardToggleFullscreen
        enabled: !settingsWindow.visible
                 && (!mainWindow.fullscreenKeyConflictsWithTyping
                     || !mainWindow.textEntryFocused)
        onActivated: mainWindow.setFullscreen(!mainWindow.fullscreenActive)
    }

    Shortcut {
        sequence: "F11"
        enabled: !settingsWindow.visible
        onActivated: mainWindow.setFullscreen(!mainWindow.fullscreenActive)
    }

    // Escape is bound only while fullscreen, so it cannot shadow the Escape
    // handling of a dialog, sheet or menu outside fullscreen.
    Shortcut {
        sequence: "Escape"
        enabled: !settingsWindow.visible && mainWindow.fullscreenActive
        onActivated: mainWindow.setFullscreen(false)
    }

    Shortcut {
        sequence: SettingsBridge.keyboardToggleRecord
        enabled: !settingsWindow.visible
        onActivated: {
            mainWindow.navigate("video")
            if (RecordingBridge.isRecording)
                RecordingBridge.stopRecording()
            else
                RecordingBridge.startRecording()
        }
    }

    Shortcut {
        sequence: SettingsBridge.keyboardNextPreset
        enabled: !settingsWindow.visible
        onActivated: {
            mainWindow.navigate("video")
            VisualizerBridge.nextPreset()
        }
    }

    Shortcut {
        sequence: SettingsBridge.keyboardPrevPreset
        enabled: !settingsWindow.visible
        onActivated: {
            mainWindow.navigate("video")
            VisualizerBridge.previousPreset()
        }
    }

    Shortcut {
        sequence: "M"
        // A bare letter, so it is only safe when no text control has focus —
        // the same guard F uses.
        enabled: !settingsWindow.visible && !mainWindow.textEntryFocused
        onActivated: mainWindow.setRailExpanded(!mainWindow.railUserExpanded)
    }
}
