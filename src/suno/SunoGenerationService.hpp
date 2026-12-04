#pragma once

#include "SunoModels.hpp"

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <expected>

#include <vector>

class QNetworkReply;
class QTimer;

namespace vc::suno {

class SunoClient;

/// One song generation: captcha preflight, submit, completion poll. One class
/// because the submit is meaningless without the preflight and the poll is the only
/// thing that says whether the submit worked.
///
/// Contracts, measured live 2026-10-30 with the account owner's session:
///
///   POST /c/check {"ctype":"generation"} -> 200 {required: bool, captcha_version: int}
///     2 means Cloudflare Turnstile (token_provider 2); anything else means hCaptcha
///     (token_provider 1).
///
///   POST /generate/v2-web/ takes a FLAT body. `{params:{...}}` answers 422 naming
///     `body.params.prompt`, a red herring: the route accepts several schemas and
///     FastAPI reports the last variant's error. `task` is a closed enum whose
///     ordinary value is `generate`.
///
///   No `token` is needed when /c/check says `required: false`. When it says true, a
///     tokenless submit answers 422 `token_validation_failed` - a real refusal, never
///     a silent retry, because quietly spending credits after a failed challenge is
///     the worst outcome here.
///
///   Completion is read with `GET /clips/get_songs_by_ids?ids=...`, the route the
///     site uses for a submitted batch. No capture fixes a poll interval, so this
///     class polls at a bounded fixed rate and stops; a clip that never completes
///     ends as `timeout`, not an infinite spinner.
class SunoGenerationService final : public QObject
{
    Q_OBJECT

public:
    enum class State {
        Idle,
        CheckingCaptcha,
        NeedsCaptcha,
        Submitting,
        Polling,
        Completed,
        Failed,
    };
    Q_ENUM(State)

    struct Preflight {
        bool required{false};
        int captchaVersion{0};
        /// Turnstile (2) -> 2, everything else -> 1. Only meaningful with a token.
        [[nodiscard]] int tokenProvider() const { return captchaVersion == 2 ? 2 : 1; }
    };

    struct Request {
        QString prompt;
        QString tags;
        QString title;
        QString negativeTags;
        QString model;   ///< `mv`, e.g. chirp-v3-5. Empty -> the wire default.
        bool instrumental{false};
        /// Supplied when a challenge was solved; empty is normal and correct when
        /// `required` is false.
        QString captchaToken;
        int captchaVersion{0};
    };

    explicit SunoGenerationService(SunoClient* client, QObject* parent = nullptr);

    /// The captured submit body, static so the exact shape is testable without a
    /// network and no caller can invent its own.
    static QJsonObject buildSubmitBody(const Request& request, const QString& transactionId);

    /// `{required, captcha_version}` from the preflight body. Absent keys mean "not
    /// required" - a 200 with an empty object is the site's own no-challenge case.
    static Preflight parsePreflight(const QJsonObject& root);

    /// The ids of a submit response (`{id, clips:[{id,...}]}`); the batch id counts
    /// as a clip id when `clips` is missing, as the older prose contract did.
    static std::vector<std::string> parseSubmittedClipIds(const QJsonObject& root);

    /// Step 1. Emits `preflightReady` or `failed`.
    void checkCaptcha();

    /// Step 2, only after a preflight: `required` decides whether a token is needed,
    /// so a submit with no preflight is refused rather than guessed.
    void submit(const Request& request);

    // Step 3 is automatic after a successful submit.

    [[nodiscard]] State state() const { return state_; }
    [[nodiscard]] const Preflight& preflight() const { return preflight_; }
    [[nodiscard]] const std::vector<std::string>& submittedClipIds() const { return clipIds_; }
    [[nodiscard]] const QList<SunoClip>& clips() const { return clips_; }
    [[nodiscard]] QString error() const { return error_; }

signals:
    void preflightReady();
    /// The server wants a challenge this build cannot solve: the UI must say so and
    /// offer the browser, never a dead button.
    void captchaRequired(int captchaVersion);
    void clipsSubmitted();
    void clipsUpdated();
    void completed();
    void failed(const QString& message);
    void stateChanged();

private:
    void enqueuePreflight();
    void enqueueSubmit(const Request& request);
    void enqueuePoll();
    void handlePreflightReply(QNetworkReply* reply, quint64 requestId);
    void handleSubmitReply(QNetworkReply* reply, const Request& request, quint64 requestId);
    void handlePollReply(QNetworkReply* reply, quint64 requestId);
    void setState(State state);
    void fail(const QString& message);
    void stopPolling();

    SunoClient* client_;
    State state_{State::Idle};
    Preflight preflight_;
    std::vector<std::string> clipIds_;
    QList<SunoClip> clips_;
    QString error_;
    QTimer* pollTimer_;
    int pollsRemaining_{0};
    quint64 requestId_{0};
    bool preflightDone_{false};
};

} // namespace vc::suno
