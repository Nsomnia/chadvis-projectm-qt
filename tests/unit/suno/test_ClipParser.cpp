#include <QtTest>
#include "suno/ClipParser.hpp"
#include "suno/SunoDownloader.hpp"
#include "suno/SunoJson.hpp"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>

using namespace vc::suno;
using vc::i64;

namespace {

/// Golden clip fixture built from the captured feed/v3 schema (T1, Aug 2026).
const char* kFullClipJson = "{\n    \"status\": \"complete\",\n    \"id\": \"3f2b8a1e-1111-4ccc-9ddd-222233334444\",\n    \"title\": \"Neon Arch\",\n    \"play_count\": 12345,\n    \"upvote_count\": 678,\n    \"allow_comments\": true,\n    \"is_verified\": false,\n    \"entity_type\": \"song_schema\",\n    \"video_url\": \"\",\n    \"audio_url\": \"https://cdn1.suno.ai/3f2b8a1e.mp3\",\n    \"image_url\": \"https://cdn2.suno.ai/image.jpeg\",\n    \"image_large_url\": \"https://cdn2.suno.ai/image_large.jpeg\",\n    \"major_model_version\": \"v4\",\n    \"model_name\": \"chirp-v4\",\n    \"handle\": \"derek\",\n    \"display_name\": \"Derek V\",\n    \"user_id\": \"user-abc\",\n    \"is_public\": true,\n    \"is_trashed\": false,\n    \"is_liked\": true,\n    \"batch_index\": 2,\n    \"created_at\": \"2026-08-20T12:00:00.000Z\",\n    \"has_hook\": true,\n    \"is_persona_root\": false,\n    \"media_urls\": [\n        {\"url\": \"https://cdn1.suno.ai/stream.m4a\", \"content_type\": \"m4a-opus\",\n         \"delivery\": \"progressive\"},\n        {\"url\": \"https://cdn1.suno.ai/stream.mp3\", \"content_type\": \"mp3\",\n         \"delivery\": \"progressive\", \"encoding\": \"utf-8\"}\n    ],\n    \"metadata\": {\n        \"tags\": \"synthwave, arch\",\n        \"prompt\": \"a song about arch linux\",\n        \"duration\": \"3:21\",\n        \"lyrics\": \"[Verse]\\nbtw\"\n    },\n    \"totally_unknown_field\": {\"nested\": [1, 2, 3]}\n}";

QJsonObject objFrom(const char* json) {
    return QJsonDocument::fromJson(QByteArray(json)).object();
}

} // namespace

class TestClipParser : public QObject {
    Q_OBJECT

private slots:
    /// T0063: every service reads through one tolerance contract. The two
    /// spellings below used to disagree, so a captured "True" was true in the
    /// feed path and false in the notification path. The contract is the
    /// strict one: a bool or an exact true/false spelling, never a number.
    void jsonToleranceIsOneContract() {
        QCOMPARE(json::booleanValue(QJsonValue(QStringLiteral("True"))), true);
        QCOMPARE(json::booleanValue(QJsonValue(QStringLiteral("FALSE"))), false);
        QCOMPARE(json::booleanValue(QJsonValue(QStringLiteral("1")), true), true);
        QCOMPARE(json::booleanValue(QJsonValue(QStringLiteral("0")), true), true);
        QCOMPARE(json::booleanValue(QJsonValue(QStringLiteral(" true")), true), true);
        QCOMPARE(json::booleanValue(QJsonValue(1.0), true), true);
        QCOMPARE(json::booleanValue(QJsonValue(), true), true);

        QCOMPARE(json::integerValue(QJsonValue(12.0)).value_or(-1), qint64{12});
        QCOMPARE(json::integerValue(QJsonValue(QStringLiteral("12"))).value_or(-1),
                 qint64{12});
        QVERIFY(!json::integerValue(QJsonValue(QStringLiteral("twelve"))).has_value());

        QCOMPARE(json::doubleValue(QJsonValue(QStringLiteral("1.5")), -1.0), 1.5);
        QCOMPARE(json::doubleValue(QJsonValue(QStringLiteral("nope")), -1.0), -1.0);

        QCOMPARE(json::stringValue(QJsonValue(42.0)), QStringLiteral("42"));
        QCOMPARE(json::stringValue(QJsonValue(1.5)), QStringLiteral("1.5"));
        QCOMPARE(json::stringValue(QJsonValue(true)), QStringLiteral("true"));
        QVERIFY(json::stringValue(QJsonValue(QJsonArray{})).isEmpty());

        const auto strings = json::stringList(QJsonValue(QJsonArray{
                QStringLiteral("a"), 1.0, QStringLiteral("b")}));
        QCOMPARE(strings.size(), std::size_t{2});
        QCOMPARE(QString::fromStdString(strings[0]), QStringLiteral("a"));
        QCOMPARE(QString::fromStdString(strings[1]), QStringLiteral("b"));
    }

    void accessorsUseTheSameContract() {
        const QJsonObject obj{
                {QStringLiteral("flag"), QStringLiteral("True")},
                {QStringLiteral("count"), QStringLiteral("12")},
                {QStringLiteral("ratio"), QStringLiteral("1.5")},
                {QStringLiteral("id"), 7.0},
        };
        QCOMPARE(ClipParser::optBool(obj, QStringLiteral("flag")), true);
        QCOMPARE(ClipParser::optInt(obj, QStringLiteral("count")), qint64{12});
        QCOMPARE(ClipParser::optDouble(obj, QStringLiteral("ratio")), 1.5);
        // A text field read strictly: a number is skipped, as the contract says.
        QVERIFY(ClipParser::optString(obj, QStringLiteral("id")).isEmpty());
        QCOMPARE(json::stringValue(obj.value(QStringLiteral("id"))), QStringLiteral("7"));
    }

    void fullClipRoundtrip() {
        auto parsed = ClipParser::parseClip(objFrom(kFullClipJson));
        QVERIFY(parsed.has_value());

        const SunoClip& clip = *parsed;
        QCOMPARE(QString::fromStdString(clip.id),
                 QStringLiteral("3f2b8a1e-1111-4ccc-9ddd-222233334444"));
        QCOMPARE(QString::fromStdString(clip.title), QStringLiteral("Neon Arch"));
        QCOMPARE(clip.play_count, static_cast<i64>(12345));
        QCOMPARE(clip.upvote_count, static_cast<i64>(678));
        QVERIFY(clip.allow_comments);
        QCOMPARE(QString::fromStdString(clip.entity_type), QStringLiteral("song_schema"));
        // video_url "" until ready; audio_url present when complete.
        QVERIFY(clip.video_url.empty());
        QCOMPARE(QString::fromStdString(clip.audio_url),
                 QStringLiteral("https://cdn1.suno.ai/3f2b8a1e.mp3"));
        QCOMPARE(QString::fromStdString(clip.model_name), QStringLiteral("chirp-v4"));
        QCOMPARE(QString::fromStdString(clip.major_model_version), QStringLiteral("v4"));
        QCOMPARE(clip.batch_index, static_cast<i64>(2));
        QVERIFY(clip.is_liked);
        QVERIFY(!clip.is_trashed);
        QVERIFY(clip.has_hook);
        QVERIFY(!clip.is_persona_root);

        // media_urls superset
        QCOMPARE(static_cast<i64>(clip.media_urls.size()), i64{2});
        QCOMPARE(QString::fromStdString(clip.media_urls[0].content_type),
                 QStringLiteral("m4a-opus"));
        QCOMPARE(QString::fromStdString(clip.media_urls[1].delivery),
                 QStringLiteral("progressive"));
        QCOMPARE(QString::fromStdString(clip.media_urls[1].encoding),
                 QStringLiteral("utf-8"));

        // metadata optionals
        QCOMPARE(QString::fromStdString(clip.metadata.tags),
                 QStringLiteral("synthwave, arch"));
        QCOMPARE(QString::fromStdString(clip.metadata.duration), QStringLiteral("3:21"));
        QCOMPARE(QString::fromStdString(clip.metadata.lyrics), QStringLiteral("[Verse]\nbtw"));
        QVERIFY(clip.metadata.negative_tags.empty());
        QVERIFY(clip.metadata.error_message.empty());

        // Unknown fields ignored liberally - no crash is the contract.
    }

    /// The 2026-11-26 app capture sends `metadata.duration` as a JSON NUMBER
    /// (14.318666666666667) and the style sliders NESTED under
    /// `metadata.control_sliders`. Both used to be lost: duration through the
    /// string-only accessor, the sliders because only the flat spelling was
    /// read. Duration was the loud one -- every real clip rendered "0:00" and
    /// the lineage fingerprint scored every pair at zero seconds.
    void appCaptureMetadataReadsNumbersAndNestedSliders() {
        const QJsonObject obj = objFrom(
                "{\"id\": \"clip-1\", \"status\": \"complete\", \"metadata\": {"
                "\"duration\": 14.318666666666667,"
                "\"control_sliders\": {\"audio_weight\": 0.35, \"style_weight\": 0.49,"
                "\"weirdness_constraint\": 0.17, \"aug_creativity\": 4}}}");
        auto parsed = ClipParser::parseClip(obj);
        QVERIFY(parsed.has_value());
        // Prefix compare, not equality: the exact 15-digit rendering of a double
        // is not what this test is about.
        QVERIFY(parsed->metadata.duration.starts_with("14.318"));
        QCOMPARE(parsed->metadata.style_weight, 0.49);
        QCOMPARE(parsed->metadata.weirdness, 0.17);

        // A whole-number duration must not keep a trailing ".0" in the text.
        auto whole = ClipParser::parseClip(
                objFrom("{\"id\": \"clip-2\", \"metadata\": {\"duration\": 151}}"));
        QVERIFY(whole.has_value());
        QCOMPARE(QString::fromStdString(whole->metadata.duration), QStringLiteral("151"));

        // The flat spelling still wins where the wire has no `control_sliders`.
        auto flat = ClipParser::parseClip(objFrom(
                "{\"id\": \"clip-3\", \"metadata\": {\"style_weight\": 0.25, "
                "\"weirdness\": 0.5}}"));
        QVERIFY(flat.has_value());
        QCOMPARE(flat->metadata.style_weight, 0.25);
        QCOMPARE(flat->metadata.weirdness, 0.5);
    }

    void imageUrlPolicy_data()
    {
        QTest::addColumn<QString>("url");
        QTest::addColumn<bool>("allowed");

        QTest::newRow("cdn1")
                << QStringLiteral("https://cdn1.suno.ai/image.jpeg")
                << true;
        QTest::newRow("cdn2-query")
                << QStringLiteral("https://cdn2.suno.ai/image.jpeg?width=1024")
                << true;
        QTest::newRow("explicit-https-port")
                << QStringLiteral("https://cdn1.suno.ai:443/image.jpeg")
                << true;
        QTest::newRow("cleartext")
                << QStringLiteral("http://cdn1.suno.ai/image.jpeg")
                << false;
        QTest::newRow("alternate-host")
                << QStringLiteral("https://images.example.test/image.jpeg")
                << false;
        QTest::newRow("suffix-confusion")
                << QStringLiteral("https://cdn1.suno.ai.evil.test/image.jpeg")
                << false;
        QTest::newRow("userinfo")
                << QStringLiteral("https://user@cdn1.suno.ai/image.jpeg")
                << false;
        QTest::newRow("nondefault-port")
                << QStringLiteral("https://cdn1.suno.ai:444/image.jpeg")
                << false;
        QTest::newRow("fragment")
                << QStringLiteral("https://cdn1.suno.ai/image.jpeg#fragment")
                << false;
        QTest::newRow("empty-path")
                << QStringLiteral("https://cdn1.suno.ai")
                << false;
        QTest::newRow("relative")
                << QStringLiteral("/image.jpeg")
                << false;
        QTest::newRow("data-scheme")
                << QStringLiteral("data:image/jpeg;base64,AA==")
                << false;
        QTest::newRow("file-scheme")
                << QStringLiteral("file:///tmp/image.jpeg")
                << false;
    }

    void imageUrlPolicy()
    {
        QFETCH(QString, url);
        QFETCH(bool, allowed);
        QCOMPARE(ClipParser::selectImageUrl(url).has_value(), allowed);
    }

    void imageUrlsAreSanitizedAtParseBoundary()
    {
        auto primaryInvalid = ClipParser::parseClip(QJsonObject{
            {"id", "image-1"},
            {"image_large_url", "https://evil.test/image.jpeg"},
            {"image_url", "https://cdn2.suno.ai/image.jpeg"},
        });
        QVERIFY(primaryInvalid.has_value());
        QVERIFY(primaryInvalid->image_large_url.empty());
        QCOMPARE(QString::fromStdString(primaryInvalid->image_url),
                 QStringLiteral("https://cdn2.suno.ai/image.jpeg"));
        QCOMPARE(ClipParser::selectImageUrl(
                         QString::fromStdString(primaryInvalid->image_large_url),
                         QString::fromStdString(primaryInvalid->image_url))
                         .value_or(QString()),
                 QStringLiteral("https://cdn2.suno.ai/image.jpeg"));

        auto bothInvalid = ClipParser::parseClip(QJsonObject{
            {"id", "image-2"},
            {"image_large_url", "file:///tmp/image.jpeg"},
            {"image_url", "http://cdn1.suno.ai/image.jpeg"},
        });
        QVERIFY(bothInvalid.has_value());
        QVERIFY(bothInvalid->image_large_url.empty());
        QVERIFY(bothInvalid->image_url.empty());
    }

    void mediaUrlSelectionPrefersCapturedMp3() {
        SunoClip clip;
        clip.status = "complete";
        clip.audio_url = "https://studio-api.prod.suno.com/api/forbidden";
        clip.media_urls = {
            {"https://audiopipe.suno.ai/stream.m4a", "m4a-opus", "progressive", ""},
            {"https://audiopipe.suno.ai/stream.mp3?token=a%2Fb", "mp3",
             "streaming", ""},
        };

        auto selected = SunoDownloader::selectDownloadUrl(
            clip, vc::SunoDownloadFormat::MP3);
        QVERIFY(selected.has_value());
        QCOMPARE(*selected,
                 std::string("https://audiopipe.suno.ai/stream.mp3?token=a%2Fb"));

        clip.media_urls = {
            {"https://studio-api.prod.suno.com/api/forbidden", "mp3", "progressive", ""},
        };
        clip.audio_url = "https://audiopipe.suno.ai/legacy.mp3?token=legacy";
        selected = SunoDownloader::selectDownloadUrl(
            clip, vc::SunoDownloadFormat::MP3);
        QVERIFY(!selected.has_value());
    }

    void mediaUrlPolicy_data()
    {
        QTest::addColumn<QString>("url");
        QTest::addColumn<bool>("allowed");

        QTest::newRow("captured-host")
                << QStringLiteral("https://audiopipe.suno.ai/stream.mp3?token=a%2Fb")
                << true;
        QTest::newRow("explicit-https-port")
                << QStringLiteral("https://audiopipe.suno.ai:443/stream.mp3")
                << true;
        QTest::newRow("cleartext")
                << QStringLiteral("http://audiopipe.suno.ai/stream.mp3")
                << false;
        QTest::newRow("alternate-host")
                << QStringLiteral("https://cdn1.suno.ai/stream.mp3")
                << false;
        QTest::newRow("suffix-confusion")
                << QStringLiteral("https://audiopipe.suno.ai.evil.test/stream.mp3")
                << false;
        QTest::newRow("userinfo")
                << QStringLiteral("https://user@audiopipe.suno.ai/stream.mp3")
                << false;
        QTest::newRow("nondefault-port")
                << QStringLiteral("https://audiopipe.suno.ai:444/stream.mp3")
                << false;
        QTest::newRow("fragment")
                << QStringLiteral("https://audiopipe.suno.ai/stream.mp3#fragment")
                << false;
        QTest::newRow("relative")
                << QStringLiteral("/stream.mp3")
                << false;
        QTest::newRow("file-scheme")
                << QStringLiteral("file:///tmp/stream.mp3")
                << false;
        QTest::newRow("forbidden-sentinel")
                << QStringLiteral("https://audiopipe.suno.ai/api/forbidden")
                << false;
        // T0033: the host half of this decision is now vc::suno::hosts, not a
        // literal in SunoDownloader. These two rows pin that the registry is
        // consulted and that the endpoint rule still survives on top of it --
        // an uncaptured host is refused because the registry does not know it,
        // and the sentinel is refused even though the host is captured.
        QTest::newRow("registry-refuses-unknown-host")
                << QStringLiteral("https://audiopipe.suno.ai.invalid.test/stream.mp3")
                << false;
        QTest::newRow("registry-refuses-captured-but-wrong-endpoint")
                << QStringLiteral("https://clerk.suno.ai/stream.mp3")
                << false;
    }

    void mediaUrlPolicy()
    {
        QFETCH(QString, url);
        QFETCH(bool, allowed);
        QCOMPARE(SunoDownloader::isSupportedMediaUrl(url), allowed);
    }

    void mediaUrlSelectionFailsClosed() {
        SunoClip clip;
        clip.status = "complete";
        clip.media_urls = {
            {"https://audiopipe.suno.ai/stream.mp3", "mp3", "streaming", ""},
        };

        QVERIFY(!SunoDownloader::selectDownloadUrl(
                     clip, vc::SunoDownloadFormat::WAV)
                     .has_value());

        clip.status = "processing";
        QVERIFY(!SunoDownloader::selectDownloadUrl(
                     clip, vc::SunoDownloadFormat::MP3)
                     .has_value());

        clip.status = "complete";
        clip.media_urls.clear();
        clip.audio_url = "not a URL";
        QVERIFY(!SunoDownloader::selectDownloadUrl(
                     clip, vc::SunoDownloadFormat::MP3)
                     .has_value());

        clip.audio_url = "https://studio-api.prod.suno.com/api/forbidden";
        QVERIFY(!SunoDownloader::selectDownloadUrl(
                     clip, vc::SunoDownloadFormat::MP3)
                     .has_value());
    }

    void minimalClipDefaults() {
        const QJsonObject obj{{"id", "abc-123"}};
        auto parsed = ClipParser::parseClip(obj);
        QVERIFY(parsed.has_value());
        QCOMPARE(QString::fromStdString(parsed->id), QStringLiteral("abc-123"));
        QVERIFY(parsed->title.empty());
        QVERIFY(parsed->audio_url.empty()); // "" until complete
        QCOMPARE(parsed->play_count, i64{0});
        QVERIFY(!parsed->is_verified);
        QVERIFY(parsed->metadata.prompt.empty());
        QVERIFY(parsed->media_urls.empty());
    }

    void missingIdIsError() {
        QVERIFY(!ClipParser::parseClip(QJsonObject{}).has_value());
        QVERIFY(!ClipParser::parseClip(objFrom("{\"title\": \"no id here\"}")).has_value());
    }

    void wrongTypesAreTolerated() {
        // Wrong types on every scalar field must skip the field, not crash.
        const QJsonObject bad{
            {"id", 42},                       // id as number -> falls back to error
            {"title", 123},
            {"play_count", "not-a-number"},
            {"is_liked", "banana"},
            {"media_urls", "not-an-array"},
            {"metadata", "not-an-object"},
        };
        // id of wrong type -> parse error (cannot dedupe downstream).
        auto parsed = ClipParser::parseClip(bad);
        QVERIFY(!parsed.has_value());

        // Same shape but with a valid id: everything else degrades to defaults.
        QJsonObject tolerable = bad;
        tolerable["id"] = "still-fine";
        auto ok = ClipParser::parseClip(tolerable);
        QVERIFY(ok.has_value());
        QVERIFY(ok->title.empty());
        QCOMPARE(ok->play_count, i64{0});
        QVERIFY(!ok->is_liked);
        QVERIFY(ok->media_urls.empty());
        QVERIFY(ok->metadata.prompt.empty());
    }

    void numericStringFieldsAccepted() {
        // Liberal reading: numeric strings and "True"/"False" strings.
        const QJsonObject obj{
            {"id", "x1"},
            {"play_count", "999"},
            {"is_liked", "True"},
            {"is_trashed", "False"},
        };
        auto parsed = ClipParser::parseClip(obj);
        QVERIFY(parsed.has_value());
        QCOMPARE(parsed->play_count, i64{999});
        QVERIFY(parsed->is_liked);
        QVERIFY(!parsed->is_trashed);
    }

    void envelopeWithCursor() {
        QJsonArray clips;
        clips.append(objFrom("{\"id\": \"a\"}"));
        clips.append(objFrom("{\"id\": \"b\"}"));
        QJsonObject envelope{
            {"clips", clips},
            {"next_cursor", "uuid-next-page"},
            {"has_more", true},
        };

        auto page = ClipParser::parseFeedEnvelope(envelope);
        QVERIFY(page.has_value());
        QCOMPARE(page->clips.size(), 2);
        QCOMPARE(page->nextCursor, QStringLiteral("uuid-next-page"));
        QVERIFY(page->hasMore);
    }

    void envelopeExhausted() {
        // next_cursor ABSENT when exhausted; has_more false.
        QJsonArray clips;
        clips.append(objFrom("{\"id\": \"last\"}"));
        QJsonObject envelope{
            {"clips", clips},
            {"has_more", false},
        };

        auto page = ClipParser::parseFeedEnvelope(envelope);
        QVERIFY(page.has_value());
        QCOMPARE(page->clips.size(), 1);
        QVERIFY(page->nextCursor.isEmpty());
        QVERIFY(!page->hasMore);

        // has_more absent entirely: fall back to cursor presence.
        QJsonObject noFlag{{"clips", clips}};
        auto fallback = ClipParser::parseFeedEnvelope(noFlag);
        QVERIFY(fallback.has_value());
        QVERIFY(!fallback->hasMore);
    }

    void malformedEntriesSkippedNotFatal() {
        QJsonArray clips;
        clips.append(objFrom("{\"id\": \"good-one\", \"title\": \"Keep\"}"));
        clips.append(QJsonValue(QStringLiteral("just a string"))); // not an object
        clips.append(objFrom("{\"title\": \"missing id\"}"));        // no id
        clips.append(objFrom("{\"id\": \"good-two\", \"audio_url\": \"\"}"));

        auto parsed = ClipParser::parseClipArray(clips);
        QVERIFY(parsed.has_value());
        QCOMPARE(parsed->size(), 2);
        QCOMPARE(QString::fromStdString((*parsed)[0].id), QStringLiteral("good-one"));
        QCOMPARE(QString::fromStdString((*parsed)[1].id), QStringLiteral("good-two"));
        QVERIFY((*parsed)[1].audio_url.empty()); // empty audio_url handled
    }

    void envelopeWithoutClipsArrayErrors() {
        QVERIFY(!ClipParser::parseFeedEnvelope(QJsonObject{{"foo", 1}}).has_value());
    }

    // T0464: the shared object parser must refuse malformed JSON and every
    // syntactically valid non-object body, which .object() turns into {}.
    void parseJsonObjectAcceptsObject() {
        const auto parsed = parseJsonObject(QByteArray("{\"a\": 1}"),
                                            QStringLiteral("ctx"));
        QVERIFY(parsed.has_value());
        QCOMPARE(parsed->value(QStringLiteral("a")).toInt(), 1);
    }

    void parseJsonObjectRejectsMalformedJson() {
        const auto parsed = parseJsonObject(QByteArray("{\"a\":"),
                                            QStringLiteral("ctx"));
        QVERIFY(!parsed.has_value());
        QVERIFY(parsed.error().contains(QStringLiteral("malformed")));
    }

    void parseJsonObjectRejectsNonObjectBodies() {
        for (const char* body : {"[]", "\"text\"", "42", "true", "null"}) {
            const auto parsed = parseJsonObject(QByteArray(body), QStringLiteral("ctx"));
            QVERIFY2(!parsed.has_value(), body);
        }
        // An array is a valid JSON document on every supported Qt version, so
        // it must reach the explicit isObject() refusal, never a parse error.
        // Top-level scalars are accepted by Qt 6 but rejected by Qt 5; the loop
        // above intentionally pins only the refusal, not which reason produced it.
        const auto array = parseJsonObject(QByteArray("[]"), QStringLiteral("ctx"));
        QVERIFY(!array.has_value());
        QVERIFY(array.error().contains(QStringLiteral("expected a JSON object")));
    }

    void parseJsonObjectErrorNamesItsContext() {
        const auto parsed = parseJsonObject(QByteArray("[]"),
                                            QStringLiteral("billing envelope"));
        QVERIFY(!parsed.has_value());
        QVERIFY(parsed.error().contains(QStringLiteral("billing envelope")));
    }
};

int runTestClipParser(int argc, char** argv) {
    TestClipParser tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "test_ClipParser.moc"
