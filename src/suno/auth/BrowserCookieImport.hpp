/**
 * @file BrowserCookieImport.hpp
 * @brief Read the Clerk session cookies for suno.com / suno.ai out of a local
 *        browser's on-disk cookie store.
 *
 * T0199. Clerk's OAuth delivers the code to `auth.suno.com/social/complete/`,
 * never to a loopback address, so "Sign in with Google" opens the browser and
 * extracts nothing. The credential is already on disk: `POST /v1/client/sign_ins`
 * sets `__client` (refresh JWT, HttpOnly, Max-Age 31536000) and
 * `POST /v1/client/sessions/{sid}/tokens` mints `__session` from it via
 * `ClerkAuthClient::mintBearerViaTokens()`, falling back to `touch()` on a
 * protocol/shape error. HttpOnly defeats `document.cookie` (the T0182 bookmarklet
 * was dropped) but not the SQLite store.
 *
 * Chromium-family stores on macOS are encrypted with a per-browser Keychain
 * secret: PBKDF2-HMAC-SHA1, 1003 iterations, `saltysalt`, 16-byte key; values are
 * `v10` + 16-byte IV + AES-128-CBC ciphertext.
 *
 * Scope rules:
 *
 *   1. **suno.com and suno.ai hosts only** — the SQL restricts on `host_key`.
 *      suno.ai 308-redirects to suno.com (2026-10-17), so its host keys can hold
 *      the Clerk cookies. Exact match plus dot-prefixed subdomain match, never a
 *      bare suffix (which would catch `evilsuno.com`). No jar enumeration.
 *   2. **The Clerk family only**: `__client` (incl. `__client_uat`) and
 *      `__session`. Stripe/analytics/Django cookies on the same rows are ignored.
 *   3. **No value is ever logged**, and no value leaves this module except the
 *      assembled header, which goes to `SunoClient::setCookie()` — the paste
 *      path's own call, persisted through `CredentialStore`.
 *   4. **Explicit user action only.** The first read of a browser's Safe Storage
 *      secret triggers a macOS consent prompt; nothing here runs on startup.
 */

#pragma once

#include <QString>
#include <QStringList>

namespace vc::suno::auth {

/// Harvest diagnostics: no secrets, no paths — only enough for the UI to say
/// what happened.
struct BrowserCookieHarvest {
    /// "name=value; name=value" for the Clerk family, in a fixed order.
    /// Empty when nothing was found; never null.
    QString cookieHeader;
    /// Human-facing browser name ("Brave"), empty on failure.
    QString browserName;
    /// Which installed browsers were tried and had nothing to offer.
    QStringList browsersSearched;
    /// What went wrong, user-facing, no secrets. Empty on success.
    QString reason;
};

/// What one browser's store attempt saw: names and counts only, no values or
/// paths. T0199's first report ("the button did not work", user signed in)
/// collapsed four causes — declined keychain prompt, prompt outliving its wait,
/// a signed-out store (`__client_uat = 0` only) and a real decrypt failure — into
/// one message, and each needs a different thing from the user.
struct StoreObservation {
    bool keyMissing = false;

    /// Clerk-family rows present in the store, by name.
    int clerkRows = 0;

    /// Of those rows, the ones that decrypted to printable text.
    int decrypted = 0;

    /// A `__client` (non-`uat`) or `__session` member was among them. The
    /// durability bar: `__client_uat` alone is neither signed-in proof nor a
    /// credential.
    bool hadCredential = false;

    /// Every decrypted `__client_uat` read as "0" — Clerk's signed-out marker
    /// (observed live). Distinct from no Clerk rows at all, which means the
    /// browser never visited suno.com.
    bool sawSignedOut = false;
};

class BrowserCookieImport {
public:
    /// Browsers this build can read, in preference order: the default browser
    /// first, since that is where the user's sign-in actually landed.
    static QStringList candidateBrowserNames();

    /// Read the suno.com / suno.ai Clerk cookies out of the first candidate that has
    /// them. Never throws; failure is reported through `reason`.
    static BrowserCookieHarvest harvest();

    // ── Test seams ──
    // Decryption and header assembly are pure; the keychain read is
    // environmental and the store query needs a real file. Tests drive the seams,
    // production goes through harvest().

    /// Decrypt one Chromium-family `v10` value: plaintext, or empty when it is
    /// not a v10 blob or does not decrypt to printable text.
    static QByteArray decryptChromiumValue(const QByteArray& encrypted,
                                           const QByteArray& key);

    /// Derive the AES key for a browser's cookie store from its Keychain
    /// secret. Empty on failure.
    static QByteArray deriveChromiumKey(const QByteArray& keychainSecret);

    /// Assemble "name=value; ..." in a fixed order (`__client*` before
    /// `__session*`, unsuffixed before suffixed) so the header is byte-identical
    /// across runs and machines.
    static QString assembleCookieHeader(const QList<QPair<QString, QString>>& pairs);

    /// True when the header carries something a bearer fetch can use: a
    /// `__client` member that is not `__client_uat`, or any `__session` member.
    /// `__client_uat = 0` is a signed-out store, not a session — the first shipped
    /// version accepted it, stored it and reported nothing.
    static bool headerCarriesUsableCredential(const QString& header);

    /// Query a cookie database for the suno.com / suno.ai Clerk family, decrypting
    /// with `key`. The key is a parameter because the Keychain read shells out and
    /// prompts, which interrupts whoever ran the test; production gets it in
    /// harvest().
    static QList<QPair<QString, QString>> readStore(const QString& databasePath,
                                                    const QByteArray& key);

    /// The same read, recording what it saw into `observation` so the failure
    /// message can name the actual cause. `observation` may be null.
    static QList<QPair<QString, QString>> readStore(const QString& databasePath,
                                                    const QByteArray& key,
                                                    StoreObservation* observation);

    /// One browser's observation as a user-facing sentence. Pure and per-cause,
    /// so changing one message cannot bend the others.
    static QString reasonForStore(const StoreObservation& seen,
                                  const QString& browserName);
};

} // namespace vc::suno::auth