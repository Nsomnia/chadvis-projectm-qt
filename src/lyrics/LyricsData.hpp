// LyricsData.hpp - the lyrics structures (word, line, document) shared by the loader,
// sync engine, renderers and exporters. f32 seconds, built for 60 fps karaoke.

#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "util/Types.hpp"

namespace vc {

/// Bounds-checked signed index to subscript. The QML boundary speaks int while the
/// containers index with size_t: a negative int becomes a huge size_t and a size_t near
/// SIZE_MAX wraps to a small int, so every conversion funnels through here. Returns
/// nullopt when negative or past the end.
template <typename Container>
[[nodiscard]] constexpr std::optional<std::size_t> checkedIndex(const Container& container,
                                                                int index) noexcept {
    if (index < 0) {
        return std::nullopt;
    }
    if (static_cast<std::size_t>(index) >= container.size()) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(index);
}

/// One word with timing: the unit of karaoke highlighting.
struct LyricsWord {
  std::string text; ///< The word text
  f32 startTime{0.0f}; ///< Start time in seconds
  f32 endTime{0.0f}; ///< End time in seconds
  f32 confidence{1.0f}; ///< Confidence score (0.0-1.0, for Suno aligned lyrics)
    
    bool containsTime(f32 time) const {
        return time >= startTime && time <= endTime;
    }
    
    f32 getProgress(f32 time) const {
        if (time <= startTime) return 0.0f;
        if (time >= endTime) return 1.0f;
        if (endTime <= startTime) return 0.0f;
        return (time - startTime) / (endTime - startTime);
    }
};

/// One displayed line, with its words for precise highlighting.
struct LyricsLine {
    std::string text;                   ///< Full line text
    f32 startTime{0.0f};                ///< Line start time
    f32 endTime{0.0f};                  ///< Line end time
    std::vector<LyricsWord> words;      ///< Word-level timing (may be empty for unsynced)
    bool isInstrumental{false};         ///< True if this is an instrumental break
    bool isSynced{false};               ///< True if timing data is available
    
    bool containsTime(f32 time) const {
        return time >= startTime && time <= endTime;
    }
    
    int getActiveWordIndex(f32 time) const {
        for (size_t i = 0; i < words.size(); ++i) {
            if (words[i].containsTime(time)) {
                return static_cast<int>(i);
            }
        }
        return -1;
    }
};

/// Complete lyrics for one song: what the loader, sync engine and renderers pass around.
class LyricsData {
public:
    std::vector<LyricsLine> lines;      ///< All lyric lines
    std::string source;                 ///< Source type: "suno", "srt", "lrc", "txt"
    std::string songId;                 ///< Unique song identifier
    std::string title;                  ///< Song title
    std::string artist;                 ///< Artist name
    bool isSynced{false};               ///< True if any timing data exists
    f32 duration{0.0f};                 ///< Total song duration in seconds
    
    bool empty() const {
        return lines.empty();
    }
    
    size_t lineCount() const {
        return lines.size();
    }
    
    int findLineIndex(f32 time) const;
    
    const LyricsLine* getLine(f32 time) const;
    
    const LyricsWord* getWord(size_t lineIndex, f32 time) const;

    /// (start, end) covering `lineIndex` plus `contextLines` neighbours.
    std::pair<f32, f32> getTimeRange(size_t lineIndex, size_t contextLines = 2) const;
};

namespace LyricsFactory {
LyricsData fromSunoJson(const std::string& json, const std::string& prompt = "");

LyricsData fromSrt(const std::string& content);

LyricsData fromLrc(const std::string& content);

LyricsData fromText(const std::string& text);

LyricsData fromDatabase(const std::string& json);

    /// Assign flat timed words to lines by normalising and matching the prompt's tokens;
    /// unmatched words are grouped into estimated-timing lines.
std::vector<LyricsLine> alignWordsToLines(const std::vector<LyricsWord>& words,
                                           const std::string& prompt);
} // namespace LyricsFactory

/**
 * Export. SRT and LRC live *only* in qml_bridge::LyricsBridge::exportToSrt/exportToLrc:
 * one owner, because two time formatters drift and the untested one wins.
 *
 * ASS is the exception and lives here for a dependency reason, not a format one: a
 * subtitle track muxed into a recording (recorder/VideoRecorderFFmpeg) is built by the
 * same code that writes the sidecar, and src/recorder/ must not reach up into
 * src/qml_bridge/. So the writer sits a layer down, over LyricsData, and both callers
 * use it -- the bridge for the file and the QML string, the recorder for the stream.
 * The shared seconds-to-units primitive is toTimeUnits, so it is not triplicated.
 */
namespace LyricsExport {
    std::string toJson(const LyricsData& lyrics);

    /// Seconds to a whole number of `unitsPerSecond`, clamped at zero; non-finite
    /// becomes zero. The one conversion every time formatter uses, with the scale as a
    /// parameter: SRT wants ms, LRC and ASS centiseconds, and routing one through the
    /// other quantises twice (1.4567 s is 1457 ms directly but 1460 ms via 146 cs),
    /// which would change bytes already shipped. f32 so the multiply stays a float one,
    /// bit-identical to what each format wrote before this helper existed.
    ///
    /// The non-finite check is a fixed defect: std::llround on NaN or infinity is UB and
    /// these seconds come from a remote payload, so a hostile time could take an export
    /// down rather than mis-render.
    std::int64_t toTimeUnits(f32 seconds, f32 unitsPerSecond);

    /// The one Advanced SubStation Alpha assembly path. UTF-8, byte for byte what
    /// LyricsBridge::exportToAss writes: section headers, styles, and one Dialogue event
    /// per LyricsLine with every word behind a `\kf<centiseconds>` tag.
    ///
    /// The ASS semantics were settled by rendering probe files through real libass
    /// 0.17.5: the backslash is deliberately not escaped, `\kf` rather than `\k`, and
    /// WrapStyle 0. Do not "correct" any of those without re-rendering.
    ///
    /// Takes LyricsData rather than a sync engine, so it has no opinion about where
    /// lyrics come from. A successful document is never empty: the three section headers
    /// are always present, even when every line was blank.
    std::string toAssDocument(const LyricsData& lyrics);

    /// One cue, in the form an AV_CODEC_ID_ASS stream packet carries.
    struct AssEvent {
        std::int64_t startCentiseconds{0};
        std::int64_t endCentiseconds{0};
        /// Packet payload: `readorder,layer,` followed by the Dialogue line's
        /// text-and-effects fields verbatim. Not a convention we choose: FFmpeg's own ASS
        /// muxer writes exactly this (measured: a one-line .ass muxed to Matroska came
        /// back as the 53 bytes `0,0,K,,0,0,0,,{\kf100}ka...`) and its demuxer
        /// regenerates it from assdec.c. A second `Dialogue: 0,` prefix per cue is not a
        /// script.
        std::string body;
    };

    /// A document split the way a subtitle stream needs it. The `ass` codec is not a
    /// whole-file codec: the script is the stream's extradata (Matroska CodecPrivate) and
    /// each cue is a packet -- ff_ass_encoder copies subtitle_header into extradata and
    /// ass_encode_frame writes only rects[0]->ass, so a whole document muxed at once
    /// would be a script with no cues or cues with no script.
    struct AssStream {
        std::string header;
        std::vector<AssEvent> events;
    };

    /// Split a document into a stream header and its cues: the inverse of FFmpeg's ASS
    /// demuxer, so the two agree line for line. A well-formed `Dialogue:` becomes a cue;
    /// everything else -- headers, Format lines, styles, Comment lines, and Dialogue lines
    /// whose timestamps or field count do not parse -- stays in the header, which is what
    /// assdec.c does and degrades to a line the renderer ignores rather than a cue with a
    /// garbage timestamp. `readorder` is assigned here in document order from zero, to
    /// match the demuxer's packet order.
    AssStream splitAssStream(const std::string& document);
} // namespace LyricsExport

} // namespace vc
