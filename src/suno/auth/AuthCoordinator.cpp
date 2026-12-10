#include "AuthCoordinator.hpp"

#include "BrowserCookieImport.hpp"
#include "CredentialStore.hpp"
#include "suno/SunoClient.hpp"

#include <QDesktopServices>
#include <QUrl>

#include <exception>
#include <utility>

namespace vc::suno::auth {
namespace {
/// The URL the system browser is opened on (T0181), derived from the captured
/// flow: `LOGIN-CAPTURE-FINALIZATION.md` records `POST /v1/client/sign_ins` with
/// `redirect_url=https://suno.com/sso-callback?...` and the chain landing on
/// `suno.com/create`, so `/create` with `redirected_from=signin` is where a
/// returning user finds the Google button. https only; a fragment is rejected
/// because it never reaches the server.
QUrl signInPageUrl() {
    return QUrl(QStringLiteral("https://suno.com/create?redirected_from=signin"));
}

/// Validate a URL before handing it to the user's browser: https, a host, no
/// fragment. The userinfo check matters most — `user@` is a phishing shape, and
/// this opens in the user's real browser on their real session.
bool isSafeBrowserTarget(const QUrl& url) {
    return url.isValid() && !url.host().isEmpty() &&
           url.scheme().compare(QLatin1String("https"), Qt::CaseInsensitive) == 0 &&
           url.userInfo().isEmpty() && !url.hasFragment();
}

AuthCoordinator::Dependencies defaultDependencies(vc::suno::SunoClient* client) {
    AuthCoordinator::Dependencies dependencies;
    dependencies.clearLocalCredentials = [client] {
        if (client) client->clearLocalCredentials();
    };
    dependencies.secureBackendAvailable = [] {
        const CredentialStore store;
        return store.isSecureBackend();
    };
    return dependencies;
}

} // namespace

AuthCoordinator::AuthCoordinator(vc::suno::SunoClient* client, QObject* parent)
    : AuthCoordinator(client, defaultDependencies(client), parent) {}

AuthCoordinator::AuthCoordinator(vc::suno::SunoClient* client, Dependencies dependencies,
                                 QObject* parent)
    : QObject(parent),
      client_(client),
      installCredentials_(std::move(dependencies.installCredentials)),
      clearLocalCredentials_(std::move(dependencies.clearLocalCredentials)),
      secureBackendAvailable_(std::move(dependencies.secureBackendAvailable)),
      launchBrowser_(std::move(dependencies.launchBrowser)) {
    if (!clearLocalCredentials_) {
        clearLocalCredentials_ = [client] {
            if (client) client->clearLocalCredentials();
        };
    }
    if (!secureBackendAvailable_) {
        secureBackendAvailable_ = [] {
            const CredentialStore store;
            return store.isSecureBackend();
        };
    }
    if (!launchBrowser_) {
        launchBrowser_ = [](const QUrl& url) { return QDesktopServices::openUrl(url); };
    }
}

bool AuthCoordinator::isSecureBackendAvailable() const {
    return secureBackendAvailable_ && secureBackendAvailable_();
}

bool AuthCoordinator::beginGoogleSignIn(QString* safeError) {
    error_.clear();
    if (!isSecureBackendAvailable()) {
        setPolicyError(
            QStringLiteral("Secure credential storage is required before desktop sign-in can start"));
        if (safeError) *safeError = error_;
        return false;
    }

    // T0181: opening the browser IS the client-side half of Google sign-in, and
    // deliberately the last thing here — the credential cannot be obtained here.
    // The old gate required a `loopbackPath` that could never be populated, since
    // Clerk sends the code to `auth.suno.com/social/complete/` and never to
    // 127.0.0.1 (no such address in the 1379-entry HAR), so it failed 100% of the
    // time with no diagnostic. The session arrives through installCredentials_
    // (the paste path), which is inherent to a server-side-callback flow.
    const QUrl target = signInPageUrl();
    if (!isSafeBrowserTarget(target)) {
        // Unreachable for a compile-time constant, and kept because the
        // constant is not the only thing that can reach this function.
        setPolicyError(QStringLiteral("The sign-in page address was refused"));
        if (safeError) *safeError = error_;
        return false;
    }
    if (!launchBrowser_(target)) {
        setPolicyError(QStringLiteral("Could not open your web browser"));
        if (safeError) *safeError = error_;
        return false;
    }

    state_ = QStringLiteral("browserOpen");
    emit stateChanged(state_);
    return true;
}

void AuthCoordinator::cancelGoogleSignIn() {
    // Nothing is owned by this process — the browser is the user's. Cancel is a
    // state reset, valid from any state (browserOpen, error, even success).
    // Clearing error_ lets the same card be reused without yesterday's verdict.
    state_ = QStringLiteral("signedOut");
    error_.clear();
    emit stateChanged(state_);
    emit errorChanged(error_);
}

void AuthCoordinator::signOutSuno() {
    // State first: if clearing the credential trips a NeedsReauth/Disconnect
    // transition that the controller feeds back into this coordinator, the
    // reset below must already have happened, not be overwritten by it.
    state_ = QStringLiteral("signedOut");
    error_.clear();
    emit stateChanged(state_);
    emit errorChanged(error_);
    if (clearLocalCredentials_) clearLocalCredentials_();
}

void AuthCoordinator::noteVerificationFailed() {
    if (state_ != QStringLiteral("browserImported")) {
        return;
    }
    setPolicyError(QStringLiteral(
        "The imported session was not accepted by Suno. Sign in in your browser, then press Import again."));
}

bool AuthCoordinator::googleLoginAvailable() const {
    // No longer gated on a capture-approved launch: there is nothing to
    // capture. A secure backend to store the credential is the whole
    // precondition, and it is the one that actually protects the user's
    // session credential.
    return isSecureBackendAvailable();
}

bool AuthCoordinator::importSessionFromBrowser(QString* safeError) {
    error_.clear();

    // T0199. The paste path's own precondition applies here unchanged: a
    // harvested cookie is the same secret a pasted one is, and storing it in
    // the plaintext fallback would defeat the reason CredentialStore exists.
    if (!isSecureBackendAvailable()) {
        setPolicyError(
            QStringLiteral("Secure credential storage is required before a browser session can be imported"));
        if (safeError) *safeError = error_;
        return false;
    }

    const auto harvest = BrowserCookieImport::harvest();
    if (harvest.cookieHeader.isEmpty()) {
        setPolicyError(harvest.reason.isEmpty()
                           ? QStringLiteral("No Suno session was found in any installed browser")
                           : harvest.reason);
        if (safeError) *safeError = error_;
        return false;
    }

    // The durability bar, restated at the handover: harvest() gatekeeps it, but
    // the header crosses a module boundary and the first shipped build let a
    // credential-less header through. Names only — the header is never logged.
    if (!BrowserCookieImport::headerCarriesUsableCredential(harvest.cookieHeader)) {
        setPolicyError(QStringLiteral(
            "The session that was read carried no usable Suno credential"));
        if (safeError) *safeError = error_;
        return false;
    }

    if (!client_) {
        setPolicyError(QStringLiteral("The Suno client is not available to receive the imported session"));
        if (safeError) *safeError = error_;
        return false;
    }

    // The same terminal call commitSunoCredential() makes for a paste. It
    // classifies the header (the Clerk cookie families are accepted by name
    // prefix), persists through CredentialStore, and kicks the bearer fetch
    // that turns `__client` into a live `__session` JWT.
    client_->setCookie(harvest.cookieHeader.toStdString());
    // And a forced re-verification: setCookie() no-ops on an identical header, so
    // a re-import after a failed verification would kick no exchange and strand
    // the card on "Imported. Verifying". reverify no-ops when one is in flight.
    client_->reverifyStoredCredential();

    // The browser name is the one fact worth surfacing: it tells the user
    // which of their browsers just surrendered the session, which is the
    // consent question they would otherwise have to guess at.
    state_ = QStringLiteral("browserImported");
    error_.clear();
    emit stateChanged(state_);
    return true;
}

void AuthCoordinator::setPolicyError(const QString& safeMessage) {
    error_ = safeMessage;
    state_ = QStringLiteral("error");
    emit stateChanged(state_);
    emit errorChanged(error_);
}

} // namespace vc::suno::auth
