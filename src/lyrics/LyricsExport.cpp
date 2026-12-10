// LyricsExport.cpp - LyricsData serialisation: database JSON and Advanced SubStation.
// A leaf: reads LyricsData, writes bytes, calls nothing of its own kind. Two consumers,
// neither of them QML -- LyricsBridge for the saved sidecar and VideoRecorderFFmpeg for
// the muxed subtitle stream -- which is why the writer sits in src/lyrics/.

#include "LyricsData.hpp"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string_view>

namespace vc {

namespace LyricsExport {

std::string toJson(const LyricsData& lyrics) {
    QJsonArray array;

    for (const auto& line : lyrics.lines) {
        for (const auto& word : line.words) {
            QJsonObject obj;
            obj["word"] = QString::fromStdString(word.text);
            obj["start"] = word.startTime;
            obj["end"] = word.endTime;
            obj["score"] = word.confidence;
            array.append(obj);
        }
    }

    QJsonDocument doc(array);
    return doc.toJson(QJsonDocument::Compact).toStdString();
}

// ── ASS ──
//
// Everything below works on UTF-8 *bytes*, not code points, which is what makes this
// layer Qt-free and is equivalent to the QChar version it replaced: the characters the
// escaper cares about (\\, {, }, \n) and the LRC pair (\n, \r) are all below 0x80, and a
// UTF-8 continuation byte is >= 0x80, so a byte pass can never split one or match inside
// one. The one difference: a non-UTF-8 std::string is passed through rather than repaired
// to U+FFFD -- for ASS that is the better answer, since the format is defined as UTF-8.

namespace {

/// LRC and ASS both count in centiseconds; SRT counts in milliseconds.
constexpr f32 kCentisecondsPerSecond = 100.0f;

/// The prefix that marks a line as a cue rather than as script.
constexpr std::string_view kAssDialoguePrefix = "Dialogue: ";

std::int64_t toAssCentiseconds(const f32 seconds) {
    return LyricsExport::toTimeUnits(seconds, kCentisecondsPerSecond);
}

/// A zero-padded decimal field, minimum width two -- what QString::arg(v, 2, 10, '0')
/// did, minimum included: 100 prints as 100 rather than being truncated.
std::string assField(const std::int64_t value) {
    return std::string(value < 10 ? "0" : "") + std::to_string(value);
}

/// `H:MM:SS.cc`, ASS centiseconds with an hours field -- the reason this cannot share
/// LRC's formatter. Four placeholders, not three: Qt substitutes the first three, warns
/// "Argument missing" and returns the string unchanged, collapsing every event to 00:00.00.
std::string formatAssTime(const std::int64_t centiseconds) {
    return assField(centiseconds / 360000) + ":" + assField((centiseconds / 6000) % 60) + ":" +
           assField((centiseconds / 100) % 60) + "." + assField(centiseconds % 100);
}

/// A `[Script Info]` value. Only the attacker-influenced one: a newline in a remote title
/// or artist would forge a second header key and break the section for every reader.
std::string assHeaderValue(const std::string_view value) {
    std::string cleaned(value);
    for (char& ch : cleaned) {
        if (ch == '\n' || ch == '\r') {
            ch = ' ';
        }
    }
    return cleaned;
}

/// Neutralise the characters that would break the tag stream. `{` and `}` open and close
/// an override block and a raw newline ends the Dialogue event, so an unescaped brace
/// does not look wrong, it eats the brace and everything after it (verified: libass
/// 0.17.5 renders `X{Y` as `XY`). A backslash is a deliberate pass-through -- libass
/// renders `\\` as two glyphs, so doubling is measurably lossy, and a lone one is literal
/// unless it forms \N, \n or \h.
std::string escapeAssText(const std::string_view text) {
    std::string escaped;
    escaped.reserve(text.size() + 8);
    for (const char ch : text) {
        switch (ch) {
            case '\\':
                escaped += ch;
                break;
            case '{':
            case '}':
                escaped += '\\';
                escaped += ch;
                break;
            case '\n':
            case '\r':
                escaped += ' ';
                break;
            default:
                escaped += ch;
                break;
        }
    }
    return escaped;
}

/// One event's text: the line's words, each behind its own karaoke tag.
///
/// `\kf` rather than `\k`: word timings carry only boundaries, but a renderer still has
/// to fill *across* the word, and `\kf` interpolates that fill where `\k` jumps per word.
/// It also matches what KaraokeMaster.qml draws, so sidecar, muxed track and live view agree.
std::string assEventText(const LyricsLine& line) {
    if (line.words.empty()) {
        // Nothing to sweep, but the words must still reach the player: a line timed
        // without a word list is an untagged caption, not a line to drop.
        return escapeAssText(line.text);
    }

    std::string text;
    for (std::size_t i = 0; i < line.words.size(); ++i) {
        const auto& word = line.words[i];

        // Minimum one centisecond: `\kf0` is degenerate and makes renderers flash the
        // syllable, and an end before the start yields a negative span. The line's End
        // field comes from the line's span, so widening here cannot overrun the event.
        const std::int64_t duration = std::max<std::int64_t>(
                1, toAssCentiseconds(word.endTime) - toAssCentiseconds(word.startTime));
        text += "{\\kf";
        text += std::to_string(duration);
        text += "}";

        // Word timings carry bare tokens, so the separator is the writer's job; trimming
        // a token's tail stops a pre-spaced payload rendering a double space. The rebuilt
        // sentence is byte-identical to line.text for any well-formed alignment.
        std::string_view token = word.text;
        while (!token.empty() && (token.back() == ' ' || token.back() == '\t')) {
            token.remove_suffix(1);
        }
        text += escapeAssText(token);
        if (i + 1 < line.words.size()) {
            text += ' ';
        }
    }
    return text;
}

/// A run of decimal digits. Six is a sanity cap, not a format rule: six digits of hours
/// is 694 days, so no real timestamp is rejected while a lyric word cannot read as hours.
std::optional<std::int64_t> parseAssDigits(const std::string_view digits) {
    if (digits.empty() || digits.size() > 6) {
        return std::nullopt;
    }
    std::int64_t value = 0;
    for (const char ch : digits) {
        if (ch < '0' || ch > '9') {
            return std::nullopt;
        }
        value = value * 10 + (ch - '0');
    }
    return value;
}

/// `H:MM:SS.cc` to centiseconds, or nullopt if the field is not that shape. Stricter than
/// FFmpeg's demuxer, which accepts `0:00:00,00` too: rejecting the comma form sends the
/// line to the header where renderers ignore it, rather than inventing a cue from a field
/// this writer would never produce.
std::optional<std::int64_t> parseAssTimestamp(const std::string_view field) {
    const auto hourSep = field.find(':');
    if (hourSep == std::string_view::npos) {
        return std::nullopt;
    }
    const auto minuteSep = field.find(':', hourSep + 1);
    if (minuteSep == std::string_view::npos) {
        return std::nullopt;
    }
    const auto fractionSep = field.find('.', minuteSep + 1);
    if (fractionSep == std::string_view::npos) {
        return std::nullopt;
    }
    // One decimal point, and nothing after it but digits.
    if (field.find('.', fractionSep + 1) != std::string_view::npos) {
        return std::nullopt;
    }

    const auto hours = parseAssDigits(field.substr(0, hourSep));
    const auto minutes = parseAssDigits(field.substr(hourSep + 1, minuteSep - hourSep - 1));
    const auto seconds = parseAssDigits(field.substr(minuteSep + 1, fractionSep - minuteSep - 1));
    const auto centis = parseAssDigits(field.substr(fractionSep + 1));
    if (!hours || !minutes || !seconds || !centis) {
        return std::nullopt;
    }
    return ((*hours * 60 + *minutes) * 60 + *seconds) * 100 + *centis;
}

/// One line as a cue, or nullopt to keep it in the header -- the same cases assdec.c's
/// read_dialogue declines: not a Dialogue, unparseable field count or timestamps, or a
/// non-positive duration. FFmpeg keeps the last deliberately, because a zero-duration
/// packet forces later processing to guess; a skipped line is better.
std::optional<LyricsExport::AssEvent> parseAssEventLine(const std::string_view line,
                                                        std::uint32_t& readOrder) {
    if (!line.starts_with(kAssDialoguePrefix)) {
        return std::nullopt;
    }

    // Fields after the prefix: layer, start, end, then text-and-effects.
    const std::string_view fields = line.substr(kAssDialoguePrefix.size());
    const auto afterLayer = fields.find(',');
    if (afterLayer == std::string_view::npos) {
        return std::nullopt;
    }
    const auto afterStart = fields.find(',', afterLayer + 1);
    if (afterStart == std::string_view::npos) {
        return std::nullopt;
    }
    const auto afterEnd = fields.find(',', afterStart + 1);
    if (afterEnd == std::string_view::npos) {
        return std::nullopt;
    }

    const auto start =
            parseAssTimestamp(fields.substr(afterLayer + 1, afterStart - afterLayer - 1));
    const auto end = parseAssTimestamp(fields.substr(afterStart + 1, afterEnd - afterStart - 1));
    if (!start || !end || *end <= *start) {
        return std::nullopt;
    }

    LyricsExport::AssEvent event;
    event.startCentiseconds = *start;
    event.endCentiseconds = *end;
    event.body.reserve(fields.size() + 16);
    event.body = std::to_string(readOrder);
    event.body += ',';
    // The layer is echoed verbatim rather than re-rendered from a parsed integer: assdec.c
    // reads it with atoi, so `0` and `00` name the same event and copying keeps the trip exact.
    event.body += fields.substr(0, afterLayer);
    event.body += ',';
    event.body += fields.substr(afterEnd + 1);
    ++readOrder;
    return event;
}

} // namespace

std::int64_t toTimeUnits(const f32 seconds, const f32 unitsPerSecond) {
    if (!std::isfinite(seconds)) {
        return 0;
    }
    return std::max<std::int64_t>(0, std::llround(seconds * unitsPerSecond));
}

std::string toAssDocument(const LyricsData& lyrics) {
    std::string output = "[Script Info]\n";
    if (!lyrics.title.empty()) {
        output += "Title: ";
        output += assHeaderValue(lyrics.title);
        output += '\n';
    }

    // PlayResX/Y are the recorder's default 1920x1080, so a caption needs no rescale:
    // Alignment 2 and MarginV mean the same here as on the finished frame. Any other
    // choice is a guess a player silently corrects by scaling, which is how a bottom-centre
    // caption ends up somewhere else entirely.
    //
    // WrapStyle 0 degrades safely: a lyric line longer than the script width is expected,
    // and style 0 folds it back onto the frame, whereas 1 and 2 run off the edge unreadable
    // (verified: libass 0.17.5 at PlayResX 640 reflowed style 0 onto five lines and clipped
    // style 2 at both ends).
    //
    // The Format lines are field lists in the order the spec fixes: a renderer reads them
    // positionally, so a transposed field plays with garbage geometry instead of erroring.
    output += "ScriptType: v4.00+\n"
              "WrapStyle: 0\n"
              "PlayResX: 1920\n"
              "PlayResY: 1080\n"
              "ScaledBorderAndShadow: yes\n"
              "\n"
              "[V4+ Styles]\n"
              "Format: Name, Fontname, Fontsize, PrimaryColour, SecondaryColour, "
              "OutlineColour, BackColour, Bold, Italic, Underline, StrikeOut, ScaleX, "
              "ScaleY, Spacing, Angle, BorderStyle, Outline, Shadow, Alignment, "
              "MarginL, MarginR, MarginV, Encoding\n"
              "Style: Default,Arial,60,&H00FFFFFF,&H00808080,&H00000000,&H00000000,"
              "0,0,0,0,100,100,0,0,1,2,2,2,10,10,10,1\n"
              "\n"
              "[Events]\n"
              "Format: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text\n";

    for (const auto& line : lyrics.lines) {
        if (line.text.empty()) {
            continue;
        }

        // The same widening the SRT writer applies, but stricter: a Dialogue whose End <=
        // Start is discarded by most players -- and routed to the header by splitAssStream --
        // so without the floor a sub-centisecond line would vanish rather than look wrong.
        const std::int64_t startCs = toAssCentiseconds(line.startTime);
        const std::int64_t endCs =
                line.endTime > line.startTime ? toAssCentiseconds(line.endTime) : startCs + 100;
        output += "Dialogue: 0,";
        output += formatAssTime(startCs);
        output += ',';
        output += formatAssTime(std::max(startCs + 1, endCs));
        output += ",Default,,0,0,0,,";
        output += assEventText(line);
        output += '\n';
    }

    return output;
}

AssStream splitAssStream(const std::string& document) {
    AssStream stream;
    // uint32_t matches FFmpeg's own counter (assdec.c's `unsigned readorder`); the two
    // have to agree for a cue payload to survive a mux/demux round trip.
    std::uint32_t readOrder = 0;

    std::string_view rest(document);
    while (!rest.empty()) {
        const auto newline = rest.find('\n');
        // A document that does not end in a newline still contributes its last
        // line; consuming the empty remainder is what stops this looping forever.
        std::string_view line = rest.substr(0, newline);
        rest = newline == std::string_view::npos ? std::string_view{} : rest.substr(newline + 1);
        if (!line.empty() && line.back() == '\r') {
            line.remove_suffix(1);
        }

        if (auto event = parseAssEventLine(line, readOrder)) {
            stream.events.push_back(std::move(*event));
            continue;
        }
        stream.header += line;
        stream.header += '\n';
    }

    return stream;
}

} // namespace LyricsExport

} // namespace vc
