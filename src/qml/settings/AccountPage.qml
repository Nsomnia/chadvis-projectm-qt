import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import ChadVis
import "../components"
import "../panels/settings"

Flickable {
    id: root

    property bool signingOut: false
    property bool manualExpanded: false
    property bool showGateNotes: false
    property string feedbackMessage: ""
    property bool feedbackIsError: false

    readonly property var bridgeApi: SunoBridge
    readonly property string googleLoginState: {
        const state = bridgeApi["googleLoginState"]
        return typeof state === "string" ? state : "signedOut"
    }
    readonly property string googleLoginError: {
        const error = bridgeApi["googleLoginError"]
        return typeof error === "string" ? error : ""
    }
    readonly property bool googleLoginAvailable:
        typeof bridgeApi["googleLoginAvailable"] === "boolean"
        && bridgeApi["googleLoginAvailable"] === true
    readonly property string visibleFeedback: {
        if (googleLoginState === "cancelled")
            return ""
        if (googleLoginState === "error") {
            return googleLoginError.length > 0
                    ? googleLoginError
                    : "Suno sign-in could not be completed."
        }
        return feedbackMessage
    }
    readonly property bool visibleFeedbackIsError:
        googleLoginState === "error" || feedbackIsError

    // Resolved once so the button, the caption and the dialog cannot disagree.
    readonly property string downloadFolder: String(SettingsBridge.sunoDownloadPath)

    // ── Capability diagnostics ──
    //
    // Re-runs only on gateStatusesChanged, so the ~27-row table is walked once
    // per change, never per frame. showGateNotes is a build parameter rather
    // than something the delegate reaches back for: passing the flag keeps the
    // delegate free of a reference to this object, and rebuilding 27 small
    // objects on a button press is not worth optimising.
    readonly property var gateModel: root.buildGateModel(SunoBridge.gateStatuses,
                                                         root.showGateNotes)

    // Reader order: the library and generation surfaces this client is built
    // around first, labs last because a lab is not product. An unknown area
    // still appears — see buildGateModel.
    readonly property var gateAreaOrder: ["library", "generation", "account", "media",
                                          "discover", "community", "projects", "player",
                                          "app", "labs"]
    readonly property var gateAreaLabels: {
        "library": "Library",
        "generation": "Generation",
        "account": "Account",
        "media": "Playback and downloads",
        "discover": "Discover",
        "community": "Community",
        "projects": "Projects",
        "player": "Player",
        "app": "Server-driven interface",
        "labs": "Experiments"
    }

    contentHeight: pageLayout.implicitHeight + Theme.spacingXL * 2
    clip: true

    function bridgeSupports(method) {
        return typeof bridgeApi[method] === "function"
    }

    function showFeedback(message, isError) {
        feedbackMessage = message
        feedbackIsError = isError
    }

    function cancelGoogleSignIn() {
        // Clear stale feedback first so the card returns to page 0 clean.
        feedbackMessage = ""
        feedbackIsError = false
        if (bridgeSupports("cancelGoogleSignIn"))
            bridgeApi["cancelGoogleSignIn"]()
    }

    function beginGoogleSignIn() {
        // T0181: this only opens the browser on Suno's sign-in page, because
        // Clerk owns the redirect_uri and no code ever reaches this program. The
        // credential is pasted back into the session-cookie field.
        feedbackMessage = ""
        feedbackIsError = false
        if (googleLoginAvailable && bridgeSupports("beginGoogleSignIn"))
            bridgeApi["beginGoogleSignIn"]()
    }

    function beginSunoMcpSignIn() {
        // T0356(a): the official loopback OAuth sign-in. Unlike the Google path
        // it returns a token on its own, so nothing is pasted afterwards.
        feedbackMessage = ""
        feedbackIsError = false
        if (!bridgeSupports("beginSunoMcpSignIn")) {
            showFeedback("The Suno OAuth sign-in is unavailable in this build.", true)
            return
        }
        bridgeApi["beginSunoMcpSignIn"]()
    }

    function importSessionFromBrowser() {
        // T0199: the browser half ends with the user signed in at suno.com and
        // no channel back, so this reads the session out of the browser's cookie
        // store. The keychain prompt happens inside the call, which is why it is
        // a button and never automatic.
        feedbackMessage = ""
        feedbackIsError = false
        if (!bridgeSupports("importSessionFromBrowser")) {
            showFeedback("Importing a browser session is unavailable in this build.", true)
            return
        }
        bridgeApi["importSessionFromBrowser"]()
    }

    function signOutSuno() {
        feedbackMessage = ""
        feedbackIsError = false
        if (!bridgeSupports("signOutSuno")) {
            showFeedback("Sign out is unavailable in this build.", true)
            return
        }

        signingOut = true
        bridgeApi["signOutSuno"]()
    }

    // QML's url type has no toLocalFile(), so the reverse is built by hand:
    // normalize separators, then percent-encode. Naive file:// + path corrupts
    // spaces and #/?, and a Windows drive path needs the extra slash. Same shape
    // as PlaylistPanel's localFileUrl().
    function localFileUrl(path) {
        const p = String(path).replace(/\\/g, "/")
        return p.startsWith("/") ? "file://" + encodeURI(p)
                                 : "file:///" + encodeURI(p)
    }

    // FolderDialog hands back a url: strip the scheme, percent-decode, and drop
    // the extra slash before a Windows drive letter. Mirrors RecordingPanel's
    // toLocalFilePath().
    function toLocalPath(url) {
        const s = url.toString()
        if (!s.startsWith("file://"))
            return ""
        let path = decodeURIComponent(s.slice("file://".length))
        if (/^\/[A-Za-z]:\//.test(path))
            path = path.slice(1)
        return path
    }

    // ── Capability diagnostics: data shaping ──
    //
    // One pass produces the counts, the ordered areas and the flat list the
    // Repeater consumes. The output is deliberately FLAT — headers and rows
    // interleaved — because a nested delegate would have to reach back out for
    // the row count and the notes flag, which breaks once someone adds pragma
    // ComponentBehavior: Bound, and one delegate keeps the row a component
    // instead of a 200-line inline block.
    function buildGateModel(rows, notesVisible) {
        const counts = {
            total: rows.length,
            available: 0,
            "server-gated": 0,
            "locally-disabled": 0,
            "evidence-blocked": 0,
            excluded: 0
        }
        const buckets = {}
        for (let i = 0; i < rows.length; ++i) {
            const status = String(rows[i].status)
            if (counts[status] !== undefined)
                counts[status] += 1
            const rawArea = rows[i].area
            const area = rawArea !== undefined && String(rawArea).length > 0
                         ? String(rawArea) : "other"
            if (buckets[area] === undefined)
                buckets[area] = []
            buckets[area].push(rows[i])
        }

        const ordered = []
        for (let i = 0; i < root.gateAreaOrder.length; ++i) {
            const area = root.gateAreaOrder[i]
            if (buckets[area] !== undefined) {
                ordered.push({ label: root.gateAreaLabels[area], rows: buckets[area] })
                delete buckets[area]
            }
        }
        // An unknown area is appended, not dropped: this panel exists to explain
        // an absence, so it must never create one.
        const unknown = Object.keys(buckets).sort()
        for (let i = 0; i < unknown.length; ++i) {
            ordered.push({ label: root.humanAreaName(unknown[i]), rows: buckets[unknown[i]] })
        }

        const flat = []
        for (let g = 0; g < ordered.length; ++g) {
            const group = ordered[g]
            flat.push({ kind: "header", label: group.label, count: group.rows.length })
            for (let r = 0; r < group.rows.length; ++r) {
                flat.push({ kind: "row", data: group.rows[r],
                            statusText: root.gateStatusLabel(group.rows[r].status),
                            notes: notesVisible,
                            divider: r < group.rows.length - 1 })
            }
        }

        // The counts lead, in order of what a reader can act on: usable now,
        // then the server's switch, then this build's, then the two states
        // nobody can change.
        const parts = []
        if (counts.available > 0)
            parts.push(counts.available + " available now")
        if (counts["server-gated"] > 0)
            parts.push(counts["server-gated"] + " not enabled for this account")
        if (counts["locally-disabled"] > 0)
            parts.push(counts["locally-disabled"] + " off in this build")
        if (counts["evidence-blocked"] > 0)
            parts.push(counts["evidence-blocked"] + " blocked on evidence")
        if (counts.excluded > 0)
            parts.push(counts.excluded + " excluded by policy")

        return { flat: flat, counts: counts, summary: parts.join("  ·  ") }
    }

    // A status as a reader would say it. The label is the accessible half of the
    // non-colour channel; the marker shape is the other, and either alone
    // distinguishes the states.
    //
    // Resolved here rather than inside GateStatusRow: an inline component has no
    // business reaching back out, and once per model build beats once per row.
    function gateStatusLabel(status) {
        switch (String(status)) {
        case "available":
            return "Available"
        case "server-gated":
            return "Not enabled for this account"
        case "locally-disabled":
            return "Off in this build"
        case "evidence-blocked":
            return "Blocked on evidence"
        case "excluded":
            return "Excluded by policy"
        }
        return "Status unknown"
    }

    function humanAreaName(area) {
        const spaced = String(area).replace(/-/g, " ")
        return spaced.charAt(0).toUpperCase() + spaced.slice(1)
    }

    // ── Capability diagnostics: components ──
    //
    // A row's status is carried three ways, never by hue alone: silhouette,
    // word, colour as reinforcement. The five shapes stay separable at 12 px in
    // greyscale — filled dot, ring, square, diamond, bar. The grouping matters
    // too: excluded and evidence-blocked are drawn apart from server-gated and
    // locally-disabled because those two are somebody else's switch while these
    // two are this project's decision.
    component GateStatusMarker: Item {
        id: marker

        property string status: ""

        implicitWidth: Theme.iconSmall
        implicitHeight: Theme.iconSmall

        // available: a filled dot. Quiet on purpose — the resting state, not an
        // achievement.
        Rectangle {
            anchors.centerIn: parent
            width: Theme.spacingSmall + Theme.spacingTiny
            height: width
            radius: width / 2
            color: Theme.successDim
            visible: marker.status === "available"
        }

        // server-gated: a ring — something is there, simply not filled in.
        Rectangle {
            anchors.centerIn: parent
            width: Theme.spacingSmall + Theme.spacingTiny
            height: width
            radius: width / 2
            color: "transparent"
            border.width: 2
            border.color: Theme.textSecondary
            visible: marker.status === "server-gated"
        }

        // locally-disabled: a square — ours, and off.
        Rectangle {
            anchors.centerIn: parent
            width: Theme.spacingSmall + Theme.spacingTiny
            height: width
            radius: Theme.radiusSmall
            color: "transparent"
            border.width: 2
            border.color: Theme.textSecondary
            visible: marker.status === "locally-disabled"
        }

        // evidence-blocked: a diamond — a policy hold, the one state here worth
        // pulling the eye to.
        Rectangle {
            anchors.centerIn: parent
            width: Theme.spacingSmall + Theme.spacingTiny
            height: width
            radius: Theme.radiusSmall
            rotation: 45
            color: "transparent"
            border.width: 2
            border.color: Theme.warningDim
            visible: marker.status === "evidence-blocked"
        }

        // excluded: a bar — struck out and greyed because it is settled. A
        // capture landing tomorrow does not reopen it, so it must not look
        // pending.
        Rectangle {
            anchors.centerIn: parent
            width: Theme.spacingSmall + Theme.spacingTiny
            height: Theme.spacingTiny
            radius: height / 2
            color: Theme.textDisabled
            visible: marker.status === "excluded"
        }
    }

    // One surface, one verdict, one reason in full. The reason is never elided:
    // it names the actual cause, and truncation would throw that away.
    component GateStatusRow: Item {
        id: entry

        // `entryData`, not `modelData`: this is a plain child of the delegate,
        // and naming it modelData would shadow the Repeater role in the caller's
        // scope.
        //
        // NOT required, and that is a shipped bug: the flat list holds headers
        // and rows, so a header supplies undefined here, and QML evaluates
        // bindings regardless of visible — every header threw a TypeError plus
        // three assignment warnings on startup.
        property var entryData: ({})

        /// The single normalising point: every derived property reads `row`, so
        /// a missing or non-object entryData degrades instead of throwing.
        readonly property var row: entryData || ({})
        // Precomputed by buildGateModel — see gateStatusLabel.
        property string statusText: ""
        property bool notesVisible: false
        property bool showDivider: false

        readonly property string surfaceTitle: {
            const title = row.title
            return title !== undefined && String(title).length > 0
                   ? String(title) : String(row.gate)
        }
        readonly property string reasonText: {
            const reason = row.reason
            // Empty is not expected — the resolver writes a sentence for all six
            // verdicts — but a bare Disabled would be worse than admitting
            // nothing was reported.
            return reason !== undefined && String(reason).length > 0
                   ? String(reason)
                   : "No reason was reported for this surface."
        }
readonly property string metaText: {
            const evidence = row.evidence
            let meta = "Evidence: "
                   + (evidence !== undefined && String(evidence).length > 0
                      ? String(evidence) : "unknown")
            const flags = row.serverFlags
            if (flags !== undefined && String(flags).length > 0)
                meta += "  ·  Flags: " + String(flags)
            return meta
        }
readonly property string noteText: row.note !== undefined
                                   ? String(row.note) : ""
        readonly property color statusColor: {
            switch (String(row.status)) {
            case "available":
                return Theme.successDim
            case "evidence-blocked":
                return Theme.warningDim
            case "excluded":
                return Theme.textDisabled
            }
            return Theme.textSecondary
        }

        // No accessible role on the container on purpose: a composed
        // title/verdict/reason string would double-announce against the child
        // Texts, or fall silent if a reader drops children of a labelled
        // container. Left alone they read in order.
        implicitHeight: body.implicitHeight
                         + (showDivider ? Theme.spacingSmall : 0)

        ColumnLayout {
            id: body
            width: parent.width
            spacing: Theme.spacingTiny

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingSmall

                GateStatusMarker {
                    // Through `row`, not `entry.entryData`: a header supplies
                    // undefined, and `status` is a typed string.
                    status: entry.row.status !== undefined
                            ? String(entry.row.status) : ""
                }

                Text {
                    Layout.fillWidth: true
                    // fontBody, not fontBodyStrong: every row is a normal state,
                    // so no title is promoted above another.
                    text: entry.surfaceTitle
                    color: Theme.textPrimary
                    font: Theme.fontBody
                    elide: Text.ElideRight
                }

                Text {
                    text: entry.statusText
                    color: entry.statusColor
                    font: Theme.fontCaptionStrong
                }
            }

            // Indented to the title, not the marker, so the sentence belongs to
            // the surface above it.
            Text {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.iconSmall + Theme.spacingSmall
                text: entry.reasonText
                color: Theme.textPrimaryVariant
                font: Theme.fontCaption
                wrapMode: Text.WordWrap
            }

            Text {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.iconSmall + Theme.spacingSmall
                text: entry.metaText
                color: Theme.textDisabled
                font: Theme.fontTiny
                wrapMode: Text.WordWrap
            }

            Text {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.iconSmall + Theme.spacingSmall
                Layout.topMargin: Theme.spacingTiny
                visible: entry.notesVisible && entry.noteText.length > 0
                text: entry.noteText
                color: Theme.textDisabled
                font: Theme.fontTiny
                wrapMode: Text.WordWrap
            }
        }

        // Bottom-anchored, which implicitHeight pads by spacingSmall, so the rule
        // sits in the gap between rows rather than on the last line of text.
        Rectangle {
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            height: 1
            color: Theme.border
            visible: entry.showDivider
        }
    }

    ScrollBar.vertical: ScrollBar {
        policy: ScrollBar.AsNeeded
    }

    ColumnLayout {
        id: pageLayout
        x: Theme.spacingLarge
        y: Theme.spacingLarge
        width: root.width - Theme.spacingLarge * 2
        spacing: Theme.spacingMedium

        Text {
            text: "Account"
            color: Theme.textPrimary
            font: Theme.fontHeading
        }

        Text {
            Layout.fillWidth: true
            text: "Connect Suno for your library, generation history, downloads and credit balance."
            color: Theme.textSecondary
            font: Theme.fontBody
            wrapMode: Text.WordWrap
        }

        AccountSessionCard {
            loginState: root.googleLoginState
            googleLoginAvailable: root.googleLoginAvailable
            signingOut: root.signingOut
            onSignInRequested: root.beginGoogleSignIn()
            onImportRequested: root.importSessionFromBrowser()
            onMcpSignInRequested: root.beginSunoMcpSignIn()
            onCancelRequested: root.cancelGoogleSignIn()
            onSignOutRequested: root.signOutSuno()
        }

        Text {
            Layout.fillWidth: true
            visible: root.visibleFeedback.length > 0
            text: root.visibleFeedback
            color: root.visibleFeedbackIsError ? Theme.error : Theme.success
            font: Theme.fontCaption
            wrapMode: Text.WordWrap
        }

        // ── Download destination ──
        // sunoDownloadPath is persisted to [suno] download_path but had no QML
        // reference, so nothing could show or change where a save lands.
        // SunoDownloader::getDownloadDir reads it per resolve, so a change applies
        // to the next save without a restart.
        SectionHeader {
            text: "Downloads"
        }

        Text {
            Layout.fillWidth: true
            text: "Where saved clips are written. Leave empty to use your system's music folder."
            color: Theme.textSecondary
            font: Theme.fontCaption
            wrapMode: Text.WordWrap
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSmall

            AppTextField {
                id: downloadPathField
                Layout.fillWidth: true
                // Empty means the system music folder, not an unset field, so
                // the placeholder states it.
                placeholderText: "System music folder"
                color: Theme.textPrimary
                font: Theme.fontCaption
                text: SettingsBridge.sunoDownloadPath
                selectByMouse: true
                padding: Theme.spacingSmall
                // onTextEdited, not onTextChanged: the binding above writes
                // `text` too, and echoing that back would debounce an autosave on
                // every write.
                onTextEdited: SettingsBridge.sunoDownloadPath = text
                Accessible.name: "Suno download folder"
                ToolTip.visible: hovered
                ToolTip.text: text.length > 0 ? text : "System music folder"
                ToolTip.delay: 400
            }

            AppButton {
                text: "Browse…"
                onClicked: {
                    if (root.downloadFolder.length > 0)
                        folderDialog.currentFolder =
                                "file://" + encodeURI(root.downloadFolder)
                    folderDialog.open()
                }
                Accessible.name: "Choose a download folder"
            }

            AppButton {
                // Honesty gate: with no path there is no directory this app knows
                // about, so the button is absent rather than guessing one.
                visible: root.downloadFolder.length > 0
                text: "Show folder"
                flat: true
                onClicked: Qt.openUrlExternally(root.localFileUrl(root.downloadFolder))
                ToolTip.visible: hovered
                ToolTip.text: root.downloadFolder
                ToolTip.delay: 300
                Accessible.name: "Show " + root.downloadFolder + " in the file manager"
            }
        }

        // The credential paste sits below the destination: the destination is a
        // normal setting you may want without opening the disclosure at all.
        AppButton {
            Layout.fillWidth: true
            Layout.topMargin: root.visibleFeedback.length > 0 ? Theme.spacingSmall : 0
            text: root.manualExpanded
                  ? "▾ Paste session cookie header instead"
                  : "▸ Paste session cookie header instead"
            flat: true
            implicitHeight: Theme.buttonHeightLarge
            buttonRadius: Theme.radiusMedium
            onClicked: root.manualExpanded = !root.manualExpanded
            Accessible.name: "Paste session cookie header instead"
        }

        Rectangle {
            Layout.fillWidth: true
            visible: root.manualExpanded
            Layout.preferredHeight: manualLayout.implicitHeight + Theme.spacingMedium * 2
            color: Theme.backgroundAlt
            radius: Theme.radiusLarge
            border.width: 1
            border.color: Theme.border

            ColumnLayout {
                id: manualLayout
                anchors.fill: parent
                anchors.margins: Theme.spacingMedium
                spacing: Theme.spacingSmall

                SunoSettings {
                    Layout.fillWidth: true
                }
            }
        }

        // ── Capabilities ──
        // Here rather than in its own rail entry because it reads the same
        // session data this page shows, is read-only, and exists to answer why
        // something is missing for the signed-in account. Below the credential
        // disclosure so sign-in stays above the fold: nothing in the table is
        // needed to connect, and the table is the tall one.
        //
        // The framing is load-bearing: most of these surfaces are off by design,
        // since this client refuses to build on an uncaptured route and refuses
        // money-moving and consent-writing routes. A wall of warnings would read
        // as broken software, so the counts lead, the verdict word carries the
        // state, the reason carries the cause.
        SectionHeader {
            text: "Capabilities"
        }

        Text {
            Layout.fillWidth: true
            text: "Every Suno surface this client knows about, and the reason it is or is not available to this account. Most of these are closed on purpose."
            color: Theme.textSecondary
            font: Theme.fontCaption
            wrapMode: Text.WordWrap
        }

        Text {
            Layout.fillWidth: true
            visible: root.gateModel.counts.total > 0
            // Separator is conditional, not assumed: an unknown status counts
            // toward total but none of the five buckets, and a dangling middot
            // makes a reader distrust the rest of the line.
            text: root.gateModel.counts.total + " surfaces"
                  + (root.gateModel.summary.length > 0
                     ? "  ·  " + root.gateModel.summary : "")
            color: Theme.textPrimaryVariant
            font: Theme.fontCaptionStrong
            wrapMode: Text.WordWrap
        }

        // Signed out is not the empty state: the table is full and answering
        // without a session flag map. Saying so stops a signed-out reader
        // concluding their account is missing everything.
        Text {
            Layout.fillWidth: true
            visible: root.gateModel.counts.total > 0 && !SunoBridge.isAuthenticated
            text: "Suno is not signed in, so there is no session flag map to read. Surfaces that need a server flag report as not enabled until an account is connected."
            color: Theme.textPrimaryVariant
            font: Theme.fontCaption
            wrapMode: Text.WordWrap
        }

        // Empty means there is nothing to report, not that everything is
        // unavailable — the bridge returns no rows when no controller is
        // attached. The distinction is stated rather than implied.
        Rectangle {
            Layout.fillWidth: true
            visible: root.gateModel.counts.total === 0
            Layout.preferredHeight: emptyLayout.implicitHeight + Theme.spacingMedium * 2
            color: Theme.backgroundAlt
            radius: Theme.radiusLarge
            border.width: 1
            border.color: Theme.border

            ColumnLayout {
                id: emptyLayout
                anchors.fill: parent
                anchors.margins: Theme.spacingMedium
                spacing: Theme.spacingSmall

                Text {
                    Layout.fillWidth: true
                    text: "No capability data"
                    color: Theme.textPrimary
                    font: Theme.fontSubtitle
                }

                Text {
                    Layout.fillWidth: true
                    text: "This table is read from the Suno gate resolver, and there is no Suno controller attached to this build. It does not mean the surfaces are unavailable."
                    color: Theme.textSecondary
                    font: Theme.fontCaption
                    wrapMode: Text.WordWrap
                }
            }
        }

        AppButton {
            Layout.topMargin: Theme.spacingSmall
            visible: root.gateModel.counts.total > 0
            text: root.showGateNotes
                  ? "▾ Hide the evidence behind each verdict"
                  : "▸ Show the evidence behind each verdict"
            flat: true
            onClicked: root.showGateNotes = !root.showGateNotes
            Accessible.name: root.showGateNotes
                           ? "Hide the evidence behind each verdict"
                           : "Show the evidence behind each verdict"
            ToolTip.visible: hovered
            ToolTip.text: "Why each surface carries the evidence grade it does, and what a capture would have to add."
            ToolTip.delay: 400
        }

        Repeater {
            model: root.gateModel.flat

            delegate: Item {
                id: sectionItem

                required property var modelData

                // A header starts a group, so it gets extra air above it rather
                // than the uniform 16 px.
                Layout.fillWidth: true
                Layout.topMargin: modelData.kind === "header" ? Theme.spacingSmall : 0
                implicitHeight: modelData.kind === "header"
                                 ? headerLayout.implicitHeight
                                 : surfaceRow.implicitHeight

                ColumnLayout {
                    id: headerLayout

                    width: parent.width
                    spacing: Theme.spacingTiny
                    visible: sectionItem.modelData.kind === "header"

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spacingSmall

                        Text {
                            Layout.fillWidth: true
                            // Coalesced for the same reason as the row bindings:
                            // label exists only on a header, and `text` is typed.
                            text: sectionItem.modelData.label !== undefined
                                  ? String(sectionItem.modelData.label) : ""
                            color: Theme.textPrimary
                            font: Theme.fontSubtitle
                            elide: Text.ElideRight
                        }

                        Text {
                            text: sectionItem.modelData.count === 1
                                  ? "1 surface" : sectionItem.modelData.count + " surfaces"
                            color: Theme.textDisabled
                            font: Theme.fontTiny
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        color: Theme.border
                    }
                }

                GateStatusRow {
                    id: surfaceRow

                    width: parent.width
                    visible: sectionItem.modelData.kind === "row"
                    // Every field is coalesced: `flat` holds headers and rows in
                    // one list and every entry instantiates both halves, so on a
                    // header these are all undefined. QML evaluates bindings
                    // regardless of visible: false, so the guard belongs in the
                    // assignment (undefined into a typed string/bool was 115
                    // startup warnings).
                    entryData: sectionItem.modelData.data || ({})
                    statusText: sectionItem.modelData.statusText || ""
                    notesVisible: sectionItem.modelData.notes || false
                    showDivider: sectionItem.modelData.divider || false
                }
            }
        }
    }

    FolderDialog {
        id: folderDialog
        title: "Choose where saved clips are written"

        // currentFolder is set imperatively on open rather than bound: with no
        // sunoDownloadPath there is no folder to start from, and a bound empty
        // string is an invalid URL the dialog would reject on every open.
        onAccepted: {
            const path = root.toLocalPath(selectedFolder)
            if (path.length > 0)
                SettingsBridge.sunoDownloadPath = path
        }
    }

    Connections {
        target: SunoBridge
        ignoreUnknownSignals: true

        function onAuthenticationChanged() {
            if (SunoBridge.isAuthenticated) {
                root.signingOut = false
            } else if (root.signingOut) {
                root.signingOut = false
                root.showFeedback("Suno session signed out.", false)
            }
        }

        function onAuthenticationFailed() {
            root.signingOut = false
        }
    }
}
