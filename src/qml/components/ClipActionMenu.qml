import QtQuick
import QtQuick.Controls
import ChadVis

// ClipCard's overflow menu: one menu component, two entry points, so clip verbs
// are never duplicated (REACTIVE-GUI-PLAN §6.2).
//
// Details & actions opens the ClipDetailSheet, whose ClipMutationsSection holds
// the full stateful verbs. The single-shot verbs here (visibility, share, trash)
// call the same bridge invokables and report on the card's own note line,
// filtered by clip id, so a card only narrates its own clip; anything needing a
// field, picker or state readout goes to the sheet.
//
// Gate honesty matches the sheet: an entry is ABSENT when its gate denies, and
// disabled while mutationsBusy.
Menu {
    id: root

    property var clipData: null
    property string clipTitle: clipData ? (clipData.title || "Untitled") : "clip"
    property bool libraryAvailable: root.gateAvailable("library")
    property bool sharingAvailable: root.gateAvailable("sharing")

    signal openSheet(var clip)

    function gateAvailable(gateName) {
        const rows = SunoBridge.gateStatuses
        for (let i = 0; i < rows.length; ++i) {
            if (rows[i].gate === gateName)
                return rows[i].available === true
        }
        return false
    }

    MenuItem {
        text: "Details & actions…"
        enabled: !!root.clipData
        onTriggered: root.openSheet(root.clipData)
    }

    MenuSeparator {
        visible: root.libraryAvailable || root.sharingAvailable
    }

    MenuItem {
        visible: root.libraryAvailable
        text: root.clipData && root.clipData.is_public === true ? "Make private" : "Make public"
        enabled: root.libraryAvailable && !!root.clipData && !SunoBridge.mutationsBusy
        onTriggered: {
            const target = !(root.clipData.is_public === true)
            SunoBridge.setClipVisibility(root.clipData.id, target)
        }
    }

    MenuItem {
        visible: root.sharingAvailable
        text: "Get share link"
        enabled: root.sharingAvailable && !!root.clipData && !SunoBridge.mutationsBusy
        onTriggered: SunoBridge.shareClip(root.clipData.id, "clip")
    }

    MenuSeparator {
        visible: root.libraryAvailable
    }

    MenuItem {
        visible: root.libraryAvailable
        text: "Move to trash"
        enabled: root.libraryAvailable && !!root.clipData && !SunoBridge.mutationsBusy
        onTriggered: SunoBridge.setClipTrashed([root.clipData.id], true)
    }
}
