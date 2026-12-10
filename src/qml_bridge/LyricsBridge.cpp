#include "LyricsBridge.hpp"
#include "audio/AudioEngine.hpp"
#include "core/Logger.hpp"

#include <QSaveFile>

#include <algorithm>
#include "lyrics/LyricsData.hpp"
#include "lyrics/LyricsSync.hpp"
#include "lyrics/WhisperTranscriber.hpp"

namespace qml_bridge {

namespace {

/// SRT writes milliseconds; LRC and ASS both write centiseconds.
constexpr vc::f32 kMillisecondsPerSecond = 1000.0f;
constexpr vc::f32 kCentisecondsPerSecond = 100.0f;

/// One message for every lyrics entry point: a caller must see the same refusal
/// text whichever path it took.
constexpr auto kNoLyricsMessage = "No lyrics are loaded.";

// ── SRT and LRC layout ──
// Single-consumer formats, so they stay here. The seconds-to-whole-units
// conversion they share with the ASS writer lives one layer down as
// `vc::LyricsExport::toTimeUnits`: three copies of a rounding rule are three
// chances to drift.

QString formatSrtMilliseconds(const qint64 totalMs) {
    const qint64 hours = totalMs / 3600000;
    const qint64 minutes = (totalMs / 60000) % 60;
    const qint64 secs = (totalMs / 1000) % 60;
    const qint64 millis = totalMs % 1000;
    return QStringLiteral("%1:%2:%3,%4")
            .arg(hours, 2, 10, QLatin1Char('0'))
            .arg(minutes, 2, 10, QLatin1Char('0'))
            .arg(secs, 2, 10, QLatin1Char('0'))
            .arg(millis, 3, 10, QLatin1Char('0'));
}

QString formatLrcTime(const vc::f32 seconds) {
    const qint64 totalCentiseconds =
            vc::LyricsExport::toTimeUnits(seconds, kCentisecondsPerSecond);
    const qint64 minutes = totalCentiseconds / 6000;
    const qint64 secs = (totalCentiseconds / 100) % 60;
    const qint64 centis = totalCentiseconds % 100;
    return QStringLiteral("[%1:%2.%3]")
            .arg(minutes, 2, 10, QLatin1Char('0'))
            .arg(secs, 2, 10, QLatin1Char('0'))
            .arg(centis, 2, 10, QLatin1Char('0'));
}

bool writeExportFile(const QString& path, const QByteArray& contents, QString& error) {
    if (path.trimmed().isEmpty()) {
        error = QStringLiteral("An export path is required.");
        return false;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        error = file.errorString();
        return false;
    }
    if (file.write(contents) != contents.size() || !file.commit()) {
        error = file.errorString();
        return false;
    }
    return true;
}

/// An LRC metadata value, for [ti:] and [ar:].
/// Newlines would end the tag early (same rule as the ASS header escaper).
/// LRC defines no escape syntax at all, and a literal `[` is re-read as a tag:
/// fromLrc matches timestamps unanchored, so `[ti:Song [00:30] Live]` returns as
/// a phantom lyric at 30 s. Both brackets are therefore substituted with U+FF3B
/// and U+FF3D — still bracket-looking, but matchable by no tag grammar, so the
/// file's remaining ASCII brackets are exactly its real delimiters.
QString lrcHeaderValue(const QString& value) {
    QString cleaned = value;
    cleaned.replace(QLatin1Char('\n'), QLatin1Char(' '));
    cleaned.replace(QLatin1Char('\r'), QLatin1Char(' '));
    cleaned.replace(QLatin1Char('['), QChar(0xFF3B)); // fullwidth [
    cleaned.replace(QLatin1Char(']'), QChar(0xFF3D)); // fullwidth ]
    return cleaned;
}


} // namespace

vc::LyricsSync* LyricsBridge::s_sync = nullptr;
vc::AudioEngine* LyricsBridge::s_engine = nullptr;
vc::LyricsSync* LyricsBridge::s_connectedSync = nullptr;
std::optional<std::size_t> LyricsBridge::s_positionConnection;
std::optional<std::size_t> LyricsBridge::s_stateConnection;

LyricsBridge::LyricsBridge(QObject* parent) : QObject(parent) {
    setInstance(this);
    connectSignals();
}

LyricsBridge::~LyricsBridge() {
    if (instance() != this) {
        return;
    }
    if (s_connectedSync && s_positionConnection) {
        s_connectedSync->positionChanged.disconnect(*s_positionConnection);
    }
    if (s_connectedSync && s_stateConnection) {
        s_connectedSync->stateChanged.disconnect(*s_stateConnection);
    }
    s_connectedSync = nullptr;
    s_positionConnection.reset();
    s_stateConnection.reset();
    s_sync = nullptr;
    s_engine = nullptr;
    setInstance(nullptr);
}

void LyricsBridge::setLyricsSync(vc::LyricsSync* sync) {
    s_sync = sync;
    connectSignals();
}

void LyricsBridge::setAudioEngine(vc::AudioEngine* engine) {
    s_engine = engine;
}

void LyricsBridge::connectSignals() {
    auto* bridge = instance();
    if (!bridge || !s_sync) {
        return;
    }

    if (s_connectedSync == s_sync && s_positionConnection && s_stateConnection) {
        return;
    }

    if (s_connectedSync && s_positionConnection) {
        s_connectedSync->positionChanged.disconnect(*s_positionConnection);
    }
    if (s_connectedSync && s_stateConnection) {
        s_connectedSync->stateChanged.disconnect(*s_stateConnection);
    }

    s_connectedSync = s_sync;
    s_positionConnection = s_sync->positionChanged.connect([](vc::LyricsSyncPosition pos) {
        if (auto* current = instance()) {
            current->onPositionChanged(pos);
        }
    });
    s_stateConnection = s_sync->stateChanged.connect([](vc::LyricsSyncState state) {
        if (auto* current = instance()) {
            current->onStateChanged(state);
        }
    });
}

bool LyricsBridge::hasLyrics() const {
    return s_sync && s_sync->hasLyrics();
}

QVariantList LyricsBridge::lines() const {
    QVariantList result;
    if (!s_sync) return result;
    
    const auto& lyricsLines = s_sync->getLyrics().lines;
    for (int i = 0; i < static_cast<int>(lyricsLines.size()); ++i) {
        result.append(lineToVariant(lyricsLines[i], i));
    }
    return result;
}

int LyricsBridge::currentLineIndex() const { return currentLineIndex_; }
int LyricsBridge::currentWordIndex() const { return currentWordIndex_; }
qreal LyricsBridge::lineProgress() const { return lineProgress_; }
qreal LyricsBridge::wordProgress() const { return wordProgress_; }
bool LyricsBridge::isInstrumental() const { return isInstrumental_; }

bool LyricsBridge::transcriptionAvailable() const {
    if (transcriber_) {
        return transcriber_->isAvailable();
    }
    // Without a model path the only answerable question is "is the CLI
    // installed". A model is supplied per call, so do not cache this as the
    // verdict.
    return !vc::lyrics::WhisperTranscriber::probeExecutable().isEmpty();
}

bool LyricsBridge::transcribing() const { return transcribing_; }

int LyricsBridge::transcriptionProgress() const { return transcriptionProgress_; }

void LyricsBridge::transcribeFile(const QString& audioPath, const QString& modelPath,
                                  const QString& language) {
    if (transcribing_) {
        emit transcriptionFailed(tr("A transcription is already running."));
        return;
    }
    if (audioPath.isEmpty() || modelPath.isEmpty()) {
        emit transcriptionFailed(
                tr("A local audio file and a whisper model path are both required."));
        return;
    }

    if (!transcriber_) {
        transcriber_ = new vc::lyrics::WhisperTranscriber(this);

        connect(transcriber_, &vc::lyrics::WhisperTranscriber::finished, this,
                [this](const vc::lyrics::WhisperTranscript& transcript) {
                    transcribing_ = false;
                    transcriptionProgress_ = 0;
                    const vc::LyricsData lyrics = vc::lyrics::toLyricsData(transcript);
                    const int lineCount = static_cast<int>(lyrics.lines.size());
                    if (lineCount > 0 && s_sync) {
                        s_sync->loadLyrics(lyrics);
                        // The lines came from somewhere else, so every binding on
                        // them has to be told.
                        currentLineIndex_ = -1;
                        currentWordIndex_ = -1;
                        emit lyricsChanged();
                    }
                    emit transcriptionStateChanged();
                    emit transcriptionFinished(lineCount);
                });

        connect(transcriber_, &vc::lyrics::WhisperTranscriber::failed, this,
                [this](const QString& reason) {
                    transcribing_ = false;
                    transcriptionProgress_ = 0;
                    emit transcriptionStateChanged();
                    emit transcriptionFailed(reason);
                });

        connect(transcriber_, &vc::lyrics::WhisperTranscriber::progressChanged, this,
                [this](int percent) {
                    transcriptionProgress_ = percent;
                    emit transcriptionStateChanged();
                });
    }

    vc::lyrics::WhisperOptions options;
    options.modelPath = modelPath;
    options.language = language.isEmpty() ? QStringLiteral("auto") : language;
    transcriber_->setOptions(options);

    const QString executable = transcriber_->findExecutable();
    if (executable.isEmpty() || !transcriber_->isAvailable()) {
        emit transcriptionFailed(
                executable.isEmpty()
                        ? tr("Whisper CLI not found. Install whisper.cpp (whisper-cli on PATH).")
                        : tr("Whisper model is not readable: %1").arg(modelPath));
        return;
    }

    transcribing_ = true;
    transcriptionProgress_ = 0;
    emit transcriptionStateChanged();
    transcriber_->transcribe(audioPath);
}

void LyricsBridge::cancelTranscription() {
    if (transcriber_) {
        transcriber_->cancel();
    }
}

QString LyricsBridge::title() const {
    return s_sync ? QString::fromStdString(s_sync->getLyrics().title) : "";
}

QString LyricsBridge::artist() const {
    return s_sync ? QString::fromStdString(s_sync->getLyrics().artist) : "";
}

QVariantMap LyricsBridge::lineToVariant(const vc::LyricsLine& line, int index) const {
    QVariantMap map;
    map["index"] = index;
    map["text"] = QString::fromStdString(line.text);
    map["startTime"] = static_cast<qint64>(line.startTime * 1000.0f);
    map["isInstrumental"] = line.isInstrumental;
    return map;
}

QVariantMap LyricsBridge::getLine(int index) const {
    if (!s_sync || index < 0) return QVariantMap();
    const auto& lyricsLines = s_sync->getLyrics().lines;
    if (index >= static_cast<int>(lyricsLines.size())) return QVariantMap();
    return lineToVariant(lyricsLines[index], index);
}

void LyricsBridge::onPositionChanged(vc::LyricsSyncPosition pos) {
    currentLineIndex_ = pos.lineIndex;
    currentWordIndex_ = pos.wordIndex;
    lineProgress_ = pos.lineProgress;
    wordProgress_ = pos.wordProgress;
    isInstrumental_ = pos.isInstrumental;
    emit positionChanged();
}

void LyricsBridge::onLineChanged(int lineIndex) {
    currentLineIndex_ = lineIndex;
    emit positionChanged();
}

void LyricsBridge::onWordChanged(int lineIndex, int wordIndex) {
    currentLineIndex_ = lineIndex;
    currentWordIndex_ = wordIndex;
    emit positionChanged();
}

void LyricsBridge::onStateChanged(vc::LyricsSyncState state) {
    if (state == vc::LyricsSyncState::Loading ||
        state == vc::LyricsSyncState::Idle ||
        state == vc::LyricsSyncState::Error) {
        currentLineIndex_ = -1;
        currentWordIndex_ = -1;
        lineProgress_ = 0.0;
        wordProgress_ = 0.0;
        isInstrumental_ = false;
        emit positionChanged();
    }
    emit lyricsChanged();
    updateSearchResults();
}

void LyricsBridge::seekToLine(int lineIndex) {
    if (s_sync) s_sync->jumpToLine(static_cast<size_t>(lineIndex));
}

void LyricsBridge::exportToSrt(const QString& path) {
    if (!s_sync || !s_sync->hasLyrics()) {
        emit exportFailed(QString::fromLatin1(kNoLyricsMessage));
        return;
    }

    QString output;
    int index = 1;
    for (const auto& line : s_sync->getLyrics().lines) {
        if (line.text.empty()) {
            continue;
        }
        // Widen by a second when the end precedes the start, then floor in the
        // OUTPUT unit — two different checks. The float comparison is true for an
        // infinite endTime, which the non-finite guard maps to 0, so widening alone
        // still emits a backwards cue that players discard outright. The floor is
        // inert for well-formed lines. Mirrors exportToAss's std::max(start + 1, end).
        const qint64 startMs =
                vc::LyricsExport::toTimeUnits(line.startTime, kMillisecondsPerSecond);
        qint64 endMs =
                vc::LyricsExport::toTimeUnits(line.endTime, kMillisecondsPerSecond);
        if (line.endTime <= line.startTime) {
            endMs = startMs + 1000;
        }
        endMs = std::max(endMs, startMs + 1);
        output += QStringLiteral("%1\n%2 --> %3\n%4\n\n")
                .arg(index++)
                .arg(formatSrtMilliseconds(startMs), formatSrtMilliseconds(endMs),
                     QString::fromStdString(line.text));
    }

    QString error;
    if (!writeExportFile(path, output.toUtf8(), error)) {
        emit exportFailed(error);
        return;
    }
    emit exportFinished(path);
}

void LyricsBridge::exportToLrc(const QString& path) {
    if (!s_sync || !s_sync->hasLyrics()) {
        emit exportFailed(QString::fromLatin1(kNoLyricsMessage));
        return;
    }

    QString output;
    const auto& lyrics = s_sync->getLyrics();
    // Escaped because these come from a remote payload (see lrcHeaderValue). Only
    // the header has a tag grammar: a lyric line is `[mm:ss.xx]text`.
    if (!lyrics.title.empty()) {
        output += QStringLiteral("[ti:%1]\n")
                          .arg(lrcHeaderValue(QString::fromStdString(lyrics.title)));
    }
    if (!lyrics.artist.empty()) {
        output += QStringLiteral("[ar:%1]\n")
                          .arg(lrcHeaderValue(QString::fromStdString(lyrics.artist)));
    }
    for (const auto& line : lyrics.lines) {
        if (line.text.empty()) {
            continue;
        }
        output += formatLrcTime(line.startTime) +
                  QString::fromStdString(line.text) + QLatin1Char('\n');
    }

    QString error;
    if (!writeExportFile(path, output.toUtf8(), error)) {
        emit exportFailed(error);
        return;
    }
    emit exportFinished(path);
}

void LyricsBridge::exportToAss(const QString& path) {
    if (!s_sync || !s_sync->hasLyrics()) {
        emit exportFailed(QString::fromLatin1(kNoLyricsMessage));
        return;
    }

    // Assembled one layer down in vc::LyricsExport: the recorder muxes the same
    // bytes and must not reach up into a QML bridge. Raw bytes go to the file
    // (UTF-8 by construction) so the muxer gets exactly what the writer wrote.
    const std::string document = vc::LyricsExport::toAssDocument(s_sync->getLyrics());
    QString error;
    if (!writeExportFile(path,
                         QByteArray(document.data(), static_cast<qsizetype>(document.size())),
                         error)) {
        emit exportFailed(error);
        return;
    }
    emit exportFinished(path);
}

QString LyricsBridge::assDocument(QString* error) const {
    if (!s_sync || !s_sync->hasLyrics()) {
        if (error) {
            *error = QString::fromLatin1(kNoLyricsMessage);
        }
        return {};
    }
    const std::string document = vc::LyricsExport::toAssDocument(s_sync->getLyrics());
    return QString::fromUtf8(document.data(), static_cast<qsizetype>(document.size()));
}

void LyricsBridge::setSearchQuery(const QString& query) {
    if (searchQuery_ == query) {
        return;
    }
    searchQuery_ = query;
    emit searchQueryChanged();
    updateSearchResults();
}

QString LyricsBridge::searchQuery() const { return searchQuery_; }
QVariantList LyricsBridge::searchResults() const { return searchResults_; }

void LyricsBridge::updateSearchResults() {
    QVariantList results;
    if (s_sync && !searchQuery_.trimmed().isEmpty()) {
        const auto& lines = s_sync->getLyrics().lines;
        for (int index = 0; index < static_cast<int>(lines.size()); ++index) {
            if (QString::fromStdString(lines[static_cast<std::size_t>(index)].text)
                    .contains(searchQuery_, Qt::CaseInsensitive)) {
                results.append(lineToVariant(lines[static_cast<std::size_t>(index)], index));
            }
        }
    }
    searchResults_ = results;
    emit searchResultsChanged();
}

QVariantList LyricsBridge::getUpcomingLines(int count) const {
    QVariantList result;
    if (!s_sync || count <= 0) {
        return result;
    }
    const auto& lines = s_sync->getLyrics().lines;
    if (lines.empty()) {
        return result;
    }

    // Same overflow as getContextLines: `start + count` wraps negative for a count
    // near INT_MAX, the loop never runs and the caller gets an empty list with no
    // error. Measure the window as a distance to the last line instead, and gate
    // every subscript with vc::checkedIndex (one bounds gate in the whole path).
    // See upcomingLinesStopAtTheSongEndOnAnOversizedCount.
    const int last = static_cast<int>(lines.size()) - 1;

    // Start from the bounds, not `currentLineIndex_ + 1`: that is signed overflow
    // at INT_MAX, a value this surface can be handed. An index at or past the last
    // line has nothing upcoming, so the addition is never reached.
    // The anchor is deliberately not getContextLines': here an unset index means
    // "nothing is playing yet, the whole song is still to come", so -1 starts at
    // line 0 — the pre-render buffer must not lose it.
    const int start = currentLineIndex_ < 0
        ? 0
        : (currentLineIndex_ >= last ? static_cast<int>(lines.size()) : currentLineIndex_ + 1);

    // A distance, never a sum with the caller's count, so it cannot overflow for
    // any count. Both ends are bounded by lines.size(), so the distance is in
    // [0, lines.size()] and `start + window` is at most lines.size() — a real
    // subscript ceiling. A negative count is refused above, which is also what
    // keeps std::clamp's lo <= hi precondition true here.
    const int window = std::clamp(last - start + 1, 0, count);

    for (int index = start; index < start + window; ++index) {
        if (const auto offset = vc::checkedIndex(lines, index)) {
            result.append(lineToVariant(lines[*offset], index));
        }
    }
    return result;
}

QVariantList LyricsBridge::getContextLines(int before, int after) const {
    QVariantList result;
    if (!s_sync || (before < 0 && after < 0)) {
        return result;
    }
    const auto& lines = s_sync->getLyrics().lines;
    if (lines.empty()) {
        return result;
    }

    // The bridge's own copy of the context-window query, deliberately not merged
    // into LyricsSync::getContextLines — the centre rule differs in a user-visible
    // way:
    //   * here the anchor is the cached currentLineIndex_, and "no active line"
    //     means the start of the song, so line 0 is always returned. LyricsSync
    //     anchors on currentPos_.lineIndex and returns nothing when unset. The
    //     bridge is built lazily, so a page opened mid-playback really has -1.
    //   * this takes int (QML can pass a negative window); LyricsSync takes size_t.
    // The arithmetic is shared and every subscript goes through vc::checkedIndex;
    // collapsing the centre rule is a product decision, not a refactor. See
    // bridgeContextLinesMatchLyricsSyncExceptAtTheAnchor.
    const int last = static_cast<int>(lines.size()) - 1;
    const int center = std::clamp(currentLineIndex_, 0, last);

    // before/after arrive as int, so `center + after + 1` wraps `end` negative near
    // INT_MAX and the caller gets an empty list. Clamp each span to the distance
    // available before adding.
    const int start = center - std::min(std::max(0, before), center);
    const int end = center + 1 + std::min(std::max(0, after), last - center);

    for (int index = start; index < end; ++index) {
        if (const auto offset = vc::checkedIndex(lines, index)) {
            result.append(lineToVariant(lines[*offset], index));
        }
    }
    return result;
}

} // namespace qml_bridge
