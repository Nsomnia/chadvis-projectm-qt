pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ChadVis
import "../components"

// The browse surfaces that had a bridge but no screen: Albums, Hooks, Personas,
// search, Listen-for-Credits and cover art. One view, one section per surface,
// each loaded on first open and reloadable from its own header. Rows are the
// server's own objects, so each row reads only the keys it needs and falls back
// to a plain label when a key is absent.
Item {
    id: root

    function ensureLoaded() {
        if (!visible || !SunoBridge.isAuthenticated)
            return
        if (SunoBridge.albums.length === 0 && !SunoBridge.albumsLoading)
            SunoBridge.refreshAlbums()
    }

    onVisibleChanged: ensureLoaded()
    Component.onCompleted: ensureLoaded()

    component BrowseSectionHeader: RowLayout {
        property string title: ""
        property string subtitle: ""
        property bool busy: false
        property string actionText: "Refresh"
        signal action()
        Layout.fillWidth: true
        spacing: Theme.spacingMedium

        ColumnLayout {
            spacing: 2
            Layout.fillWidth: true
            Text {
                text: parent.parent.title
                color: Theme.textPrimary
                font: Theme.fontTitle
            }
            Text {
                visible: parent.parent.subtitle.length > 0
                text: parent.parent.subtitle
                color: Theme.textSecondary
                font: Theme.fontCaption
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
        }

        AppButton {
            text: parent.actionText
            enabled: !parent.busy && SunoBridge.isAuthenticated
            onClicked: parent.action()
            Accessible.name: parent.title + " " + parent.actionText
        }
    }

    component Notice: Text {
        property bool isError: false
        Layout.fillWidth: true
        color: isError ? Theme.error : Theme.textSecondary
        font: Theme.fontCaption
        wrapMode: Text.WordWrap
    }

    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth
        clip: true

        ColumnLayout {
            width: parent.width
            spacing: Theme.spacingLarge

            Item { Layout.preferredHeight: Theme.spacingLarge }

            Text {
                Layout.leftMargin: Theme.spacingLarge
                Layout.fillWidth: true
                text: "Browse"
                color: Theme.textPrimary
                font: Theme.fontDisplay
            }

            Notice {
                Layout.leftMargin: Theme.spacingLarge
                Layout.rightMargin: Theme.spacingLarge
                visible: !SunoBridge.isAuthenticated
                text: "Sign in to Suno to browse your albums, hooks, personas and search."
            }

            // ── Albums ─────────────────────────────────────────────────────
            ColumnLayout {
                Layout.leftMargin: Theme.spacingLarge
                Layout.rightMargin: Theme.spacingLarge
                Layout.fillWidth: true
                spacing: Theme.spacingSmall

                BrowseSectionHeader {
                    title: "Albums"
                    subtitle: SunoBridge.albums.length + " in your library"
                    busy: SunoBridge.albumsLoading
                    onAction: SunoBridge.refreshAlbums()
                }

                Notice {
                    visible: SunoBridge.albumsError.length > 0
                    isError: true
                    text: SunoBridge.albumsError
                }

                Repeater {
                    model: SunoBridge.albums
                    delegate: ItemDelegate {
                        required property var modelData
                        Layout.fillWidth: true
                        text: (modelData.content_item && modelData.content_item.title)
                              || modelData.title || "Untitled album"
                        font: Theme.fontBody
                        Accessible.name: "Album " + text
                    }
                }
            }

            // ── Hooks ──────────────────────────────────────────────────────
            ColumnLayout {
                Layout.leftMargin: Theme.spacingLarge
                Layout.rightMargin: Theme.spacingLarge
                Layout.fillWidth: true
                spacing: Theme.spacingSmall

                BrowseSectionHeader {
                    title: "Hooks"
                    subtitle: SunoBridge.userHooks.length + " yours · "
                              + SunoBridge.likedHooks.length + " liked · "
                              + SunoBridge.suggestedHooks.length + " suggested"
                    busy: SunoBridge.hooksLoading
                    onAction: SunoBridge.refreshHooks()
                }

                Notice {
                    visible: SunoBridge.hooksError.length > 0
                    isError: true
                    text: SunoBridge.hooksError
                }

                Repeater {
                    model: SunoBridge.suggestedHooks
                    delegate: ItemDelegate {
                        required property var modelData
                        Layout.fillWidth: true
                        text: modelData.title || modelData.hook_text || modelData.id || "Suggested hook"
                        font: Theme.fontBody
                        Accessible.name: "Suggested hook " + text
                    }
                }
            }

            // ── Personas ───────────────────────────────────────────────────
            ColumnLayout {
                Layout.leftMargin: Theme.spacingLarge
                Layout.rightMargin: Theme.spacingLarge
                Layout.fillWidth: true
                spacing: Theme.spacingSmall

                BrowseSectionHeader {
                    title: "Personas"
                    subtitle: SunoBridge.personas.length + " saved"
                    busy: SunoBridge.personasLoading
                    onAction: SunoBridge.refreshPersonas()
                }

                Notice {
                    visible: SunoBridge.personasError.length > 0
                    isError: true
                    text: SunoBridge.personasError
                }

                Repeater {
                    model: SunoBridge.personas
                    delegate: ItemDelegate {
                        required property var modelData
                        Layout.fillWidth: true
                        text: modelData.name || "Untitled persona"
                        font: Theme.fontBody
                        Accessible.name: "Persona " + text
                    }
                }
            }

            // ── Search ─────────────────────────────────────────────────────
            ColumnLayout {
                Layout.leftMargin: Theme.spacingLarge
                Layout.rightMargin: Theme.spacingLarge
                Layout.fillWidth: true
                spacing: Theme.spacingSmall

                BrowseSectionHeader {
                    title: "Search"
                    subtitle: SunoBridge.searchFeedTitle.length > 0
                              ? SunoBridge.searchFeedTitle
                              : "Search across Suno"
                    busy: SunoBridge.searchLoading
                    actionText: "Search"
                    onAction: SunoBridge.omniSearch(searchField.text.trim(), "enter")
                }

                AppTextField {
                    id: searchField
                    Layout.fillWidth: true
                    placeholderText: "Search songs, artists, playlists…"
                    Accessible.name: "Search Suno"
                    onTextChanged: {
                        if (text.trim().length > 1)
                            SunoBridge.suggestSearch(text.trim())
                    }
                    onAccepted: SunoBridge.omniSearch(text.trim(), "enter")
                }

                Notice {
                    visible: SunoBridge.searchError.length > 0
                    isError: true
                    text: SunoBridge.searchError
                }

                Repeater {
                    model: SunoBridge.searchResults
                    delegate: ItemDelegate {
                        required property var modelData
                        Layout.fillWidth: true
                        text: modelData.title || modelData.name || modelData.value || "Result"
                        font: Theme.fontBody
                        Accessible.name: "Search result " + text
                    }
                }
            }

            // ── Listen for credits ─────────────────────────────────────────
            ColumnLayout {
                Layout.leftMargin: Theme.spacingLarge
                Layout.rightMargin: Theme.spacingLarge
                Layout.fillWidth: true
                spacing: Theme.spacingSmall

                BrowseSectionHeader {
                    title: "Listen for credits"
                    subtitle: "Read-only: submitting listens is captcha-gated and not offered here."
                    busy: SunoBridge.listenLoading
                    onAction: SunoBridge.refreshListenCredits()
                }

                Notice {
                    visible: SunoBridge.listenError.length > 0
                    isError: true
                    text: SunoBridge.listenError
                }

                Notice {
                    visible: Object.keys(SunoBridge.listenSummary).length > 0
                    text: JSON.stringify(SunoBridge.listenSummary)
                }

                Notice {
                    visible: Object.keys(SunoBridge.challengeProgress).length > 0
                    text: "Challenge: " + JSON.stringify(SunoBridge.challengeProgress)
                }
            }

            // ── Cover art ──────────────────────────────────────────────────
            ColumnLayout {
                Layout.leftMargin: Theme.spacingLarge
                Layout.rightMargin: Theme.spacingLarge
                Layout.fillWidth: true
                spacing: Theme.spacingSmall

                BrowseSectionHeader {
                    title: "Cover art"
                    subtitle: "Generate a playlist cover from a prompt."
                    busy: SunoBridge.coverArtBusy
                    actionText: "Suggestions"
                    onAction: SunoBridge.refreshCoverArtSuggestions()
                }

                RowLayout {
                    Layout.fillWidth: true
                    AppTextField {
                        id: coverPrompt
                        Layout.fillWidth: true
                        placeholderText: "Describe the cover…"
                        Accessible.name: "Cover art prompt"
                    }
                    AppButton {
                        text: "Generate"
                        enabled: !SunoBridge.coverArtBusy && coverPrompt.text.trim().length > 0
                                 && SunoBridge.isAuthenticated
                        onClicked: SunoBridge.generateCoverArt(coverPrompt.text.trim())
                    }
                }

                Notice {
                    visible: SunoBridge.coverArtError.length > 0
                    isError: true
                    text: SunoBridge.coverArtError
                }

                Repeater {
                    model: SunoBridge.coverArtSuggestions
                    delegate: ItemDelegate {
                        required property var modelData
                        Layout.fillWidth: true
                        text: modelData.slug || "Suggestion"
                        font: Theme.fontBody
                        onClicked: coverPrompt.text = text
                        Accessible.name: "Cover suggestion " + text
                    }
                }
            }

            Item { Layout.preferredHeight: Theme.spacingLarge }
        }
    }
}
