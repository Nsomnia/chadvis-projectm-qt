#pragma once

#include <QObject>
#include <cstddef>
#include <optional>
#include <QtQml/qqml.h>
#include <QVariantList>
#include <QVariantMap>
#include "lyrics/LyricsData.hpp"
#include "lyrics/LyricsSync.hpp"
#include "QmlSingletonBridge.hpp"

namespace vc {
class AudioEngine;
}

namespace vc::lyrics {
class WhisperTranscriber;
}

namespace qml_bridge {

class LyricsBridge : public QObject,
                     public QmlSingletonBridge<LyricsBridge> {

// The CRTP mixin constructs this singleton via its private
// constructor; grant only the exact instantiation access.
friend class QmlSingletonBridge<LyricsBridge>;
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool hasLyrics READ hasLyrics NOTIFY lyricsChanged)
    Q_PROPERTY(QVariantList lines READ lines NOTIFY lyricsChanged)
    Q_PROPERTY(int currentLineIndex READ currentLineIndex NOTIFY positionChanged)
    Q_PROPERTY(int currentWordIndex READ currentWordIndex NOTIFY positionChanged)
    Q_PROPERTY(qreal lineProgress READ lineProgress NOTIFY positionChanged)
    Q_PROPERTY(qreal wordProgress READ wordProgress NOTIFY positionChanged)
    Q_PROPERTY(bool isInstrumental READ isInstrumental NOTIFY positionChanged)
    Q_PROPERTY(QString title READ title NOTIFY lyricsChanged)
    Q_PROPERTY(QString artist READ artist NOTIFY lyricsChanged)
    Q_PROPERTY(QString searchQuery READ searchQuery WRITE setSearchQuery NOTIFY searchQueryChanged)
    Q_PROPERTY(QVariantList searchResults READ searchResults NOTIFY searchResultsChanged)
    // Local transcription (whisper.cpp), optional: `transcriptionAvailable` is the
    // only honest answer to "can this machine do it", so ask it rather than showing
    // a button that fails on click.
    Q_PROPERTY(bool transcriptionAvailable READ transcriptionAvailable NOTIFY
                       transcriptionStateChanged)
    Q_PROPERTY(bool transcribing READ transcribing NOTIFY transcriptionStateChanged)
    Q_PROPERTY(int transcriptionProgress READ transcriptionProgress NOTIFY
                       transcriptionStateChanged)

public:
    explicit LyricsBridge(QObject* parent = nullptr);
    ~LyricsBridge() override;

    static void setLyricsSync(vc::LyricsSync* sync);
    static void setAudioEngine(vc::AudioEngine* engine);
    static void connectSignals();

    bool hasLyrics() const;
    QVariantList lines() const;
    int currentLineIndex() const;
    int currentWordIndex() const;
    qreal lineProgress() const;
    qreal wordProgress() const;
    bool isInstrumental() const;
    QString title() const;
    QString artist() const;
    QString searchQuery() const;
    QVariantList searchResults() const;
    bool transcriptionAvailable() const;
    bool transcribing() const;
    int transcriptionProgress() const;

    /// Also reachable as `LyricsBridge.setSearchQuery(...)`: the Q_PROPERTY WRITE
    /// half allows the assignment form only, and a plain member never enters the
    /// metaobject. LyricsPanel.qml:54 calls the method form, which threw "is not a
    /// function" without this annotation (T0045).
    Q_INVOKABLE void setSearchQuery(const QString& query);

public slots:
    Q_INVOKABLE void seekToLine(int lineIndex);
    Q_INVOKABLE void exportToSrt(const QString& path);
    Q_INVOKABLE void exportToLrc(const QString& path);
    /// Advanced SubStation Alpha, the karaoke subtitle format: one Dialogue event
    /// per LyricsLine, every word tagged `\kf<cs>` so a player sweeps in time.
    /// The document comes from `vc::LyricsExport::toAssDocument` (the recorder muxes
    /// the same bytes); this owns only the file and its outcome.
    Q_INVOKABLE void exportToAss(const QString& path);
    /// The same ASS document exportToAss writes, as a string: the muxer needs the
    /// content, and both entry points call one `vc::LyricsExport::toAssDocument`,
    /// so there is no second assembly path to drift.
    ///
    /// Failure goes to `error`, not exportFailed: that signal means "a file could
    /// not be written" and reaches the QML error surface, which a mux caller has
    /// not hit. A successful document always carries three section headers, so
    /// empty is unambiguous (assDocumentIsNeverEmptyOnSuccess pins it).
    Q_INVOKABLE QString assDocument(QString* error = nullptr) const;
    Q_INVOKABLE QVariantMap getLine(int index) const;
    /// The `count` lines strictly after the cached currentLineIndex_, ascending.
    /// `count` is a signed int from QML: <= 0 yields an empty list, and the window
    /// is a distance to the last line so an oversized count returns the rest of the
    /// song instead of overflowing. No active line starts the window at line 0,
    /// unlike getContextLines (see the .cpp).
    Q_INVOKABLE QVariantList getUpcomingLines(int count) const;
    /// Window of [center-before, center+after] inclusive, ascending. Each side is
    /// clamped to zero; negative on both is refused. Deliberately not a delegate to
    /// LyricsSync::getContextLines: this anchors on the cached currentLineIndex_
    /// and returns line 0 with no active line, where LyricsSync returns nothing.
    Q_INVOKABLE QVariantList getContextLines(int before, int after) const;

    /// Transcribe a local audio file and load the result as the current lyrics.
    /// `modelPath` is a ggml model; empty `language` means auto. Both arrive per
    /// call rather than from config: there is no model picker yet, and a
    /// `[lyrics] whisper_model` key would have nothing on the other end. The CLI is
    /// found on PATH by `WhisperTranscriber::probeExecutable()`.
    /// This REPLACES whatever the sync engine holds, including Suno's timing.
    Q_INVOKABLE void transcribeFile(const QString& audioPath, const QString& modelPath,
                                    const QString& language = {});
    Q_INVOKABLE void cancelTranscription();

signals:
    void lyricsChanged();
    void positionChanged();
    void searchQueryChanged();
    void searchResultsChanged();
    void exportFinished(const QString& path);
    void exportFailed(const QString& message);
    /// Fired for start, progress and finish alike: bind the state properties and
    /// treat this as "re-read them".
    void transcriptionStateChanged();
    /// `lineCount` is 0 when the audio had no words -- silence or an
    /// instrumental, which is an answer, not a failure.
    void transcriptionFinished(int lineCount);
    void transcriptionFailed(const QString& message);

private slots:
    void onPositionChanged(vc::LyricsSyncPosition pos);
    void onLineChanged(int lineIndex);
    void onWordChanged(int lineIndex, int wordIndex);
    void onStateChanged(vc::LyricsSyncState state);

private:
    QVariantMap lineToVariant(const vc::LyricsLine& line, int index) const;
    void updateSearchResults();

    static vc::LyricsSync* s_sync;
    static vc::AudioEngine* s_engine;
    static vc::LyricsSync* s_connectedSync;
    static std::optional<std::size_t> s_positionConnection;
    static std::optional<std::size_t> s_stateConnection;

    int currentLineIndex_{-1};
    int currentWordIndex_{-1};
    qreal lineProgress_{0.0};
    qreal wordProgress_{0.0};
    bool isInstrumental_{false};
    QString searchQuery_;
    QVariantList searchResults_;

    // Created on the first transcribeFile call, parented here. Null is normal on a
    // machine without whisper.cpp, so every use is guarded.
    vc::lyrics::WhisperTranscriber* transcriber_{nullptr};
    bool transcribing_{false};
    int transcriptionProgress_{0};
};

} // namespace qml_bridge
