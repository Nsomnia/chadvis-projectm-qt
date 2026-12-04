#pragma once
// CredentialStore.hpp - secret storage in the OS secret store, fail closed.
//
// Backend selection is a pure function of platform, compiled support and runtime
// availability (decideBackend()): macOS Security.framework generic-password
// items, Win32 Credential Manager, or freedesktop Secret Service over D-Bus
// ("plain" session, no interactive unlock). Anything else — or any runtime
// unavailability — stores nothing and returns a named Unavailable error.
//
// The plaintext 0600-file backend is NOT a fallback: only CredentialStore::File
// reaches it (tests, CHADVIS_NO_KEYCHAIN builds), because a silent downgrade is
// the defect these backends exist to remove — the protected value is a Clerk
// cookie holding a refresh token with Max-Age=31536000.
//
// Secrets are never logged; use redact() when a value must appear in a log.

#include <QByteArray>
#include <QString>
#include <expected>
#include <limits>
#include <memory>
#include "util/Result.hpp"

namespace vc::suno::auth {

// ── Pure backend-selection policy ──
// Nothing below includes a platform header, so the decision is testable on any
// host, including one with neither keychain nor Secret Service.

/// Which OS we are on, as a value rather than a preprocessor branch.
enum class SecretStorePlatform {
    Apple,
    Windows,
    Linux,
    Unknown,
};

/// The backend a set of conditions selects.
enum class BackendChoice {
    AppleKeychain,
    WindowsCredentialManager,
    LinuxSecretService,
    /// Never selected by decideBackend(); only by the explicit opt-in ctor arg.
    PlaintextFile,
    /// Fail closed. The caller gets a named error and no secret is written.
    Unavailable,
};

/// Every value names a distinct user-actionable condition: an unnamed
/// "unavailable" is indistinguishable from a bug in a report.
enum class UnavailableReason {
    None,
    /// Not one of the three supported desktops.
    PlatformUnsupported,
    /// This platform has a backend but the build did not compile it in.
    BackendNotCompiled,
    /// CHADVIS_NO_KEYCHAIN: the user asked for no OS secret store.
    DisabledByBuild,
    /// Linux: no D-Bus session bus (headless box, container, no desktop).
    NoSessionBus,
    /// Linux: a bus exists but nobody owns org.freedesktop.secrets.
    ServiceNotRunning,
    /// Linux: the service is up but publishes no "default" collection alias.
    NoDefaultCollection,
    /// Linux: the collection is locked. Unlock() is never called — it may raise a
    /// GUI prompt and every caller is on a worker thread.
    CollectionLocked,
    /// macOS: the keychain refused a non-interactive read.
    KeychainAccessDenied,
};

/// Verdict of the pure, no-I/O half of the Linux check; the caller fills it in
/// from D-Bus calls it actually made.
struct SecretServiceProbe {
    bool sessionBusConnected{false};
    bool serviceRegistered{false};
    bool defaultCollectionPresent{false};
    bool collectionLocked{false};
};

/// Defaults describe "no backend compiled", which resolves to
/// Unavailable/BackendNotCompiled rather than to a file.
struct SecretStoreInputs {
    SecretStorePlatform platform{SecretStorePlatform::Unknown};
    bool compiledAppleKeychain{false};
    bool compiledWindowsCredentialManager{false};
    bool compiledSecretService{false};
    /// CHADVIS_NO_KEYCHAIN: disables every OS backend and is the only route to
    /// PlaintextFile.
    bool keychainDisabledByBuild{false};
    /// Live Secret Service verdict from classifySecretService(). Ignored off Linux.
    SecretServiceProbe secretService{};
};

enum class SecretServiceVerdict {
    Usable,
    NoSessionBus,
    ServiceNotRunning,
    NoDefaultCollection,
    CollectionLocked,
};

/// The Linux availability rule, as a pure function of observed facts.
[[nodiscard]] SecretServiceVerdict classifySecretService(const SecretServiceProbe& probe) noexcept;

/// Maps UnavailableReason onto the verdict that produced it, so dispatch and
/// message cannot drift apart.
[[nodiscard]] UnavailableReason reasonForVerdict(SecretServiceVerdict verdict) noexcept;

/// The backend decision. `isSecure()` is false only for PlaintextFile and
/// Unavailable, which is what CredentialStore::isSecureBackend() reports.
struct BackendDecision {
    BackendChoice choice{BackendChoice::Unavailable};
    UnavailableReason reason{UnavailableReason::BackendNotCompiled};

    [[nodiscard]] bool isSecure() const noexcept {
        return choice == BackendChoice::AppleKeychain ||
               choice == BackendChoice::WindowsCredentialManager ||
               choice == BackendChoice::LinuxSecretService;
    }
    [[nodiscard]] bool isAvailable() const noexcept { return choice != BackendChoice::Unavailable; }
};

/// THE policy function. Pure, no platform headers, no I/O.
[[nodiscard]] BackendDecision decideBackend(const SecretStoreInputs& inputs) noexcept;

/// Human-readable, actionable text for a refusal. Contains no secret.
[[nodiscard]] QString describeUnavailable(UnavailableReason reason);

// ── Credential-encode policy ──
// A one-year refresh credential is stored byte-exact or not at all, so the encode
// happens once here, where a corrupt string is refused rather than transformed.

/// Why a secret was refused before it reached a platform API.
enum class SecretEncodeDefect {
    None,
    /// QString holds an unpaired UTF-16 surrogate and has no UTF-8 encoding.
    /// Measured on Qt 6.11.1: toUtf8() drops the lone surrogate
    /// (QString(QChar(0xD800)) + "abc" -> 3 bytes "abc", no U+FFFD), so
    /// encoding would store a DIFFERENT credential
    /// and read() would return something nobody stored.
    UnpairedSurrogate,
    /// Exceeds the largest blob any supported OS secret store accepts. See
    /// kMaxSecretBlobBytes for the measured per-platform numbers.
    TooLarge,
};

/// CRED_MAX_CREDENTIAL_BLOB_SIZE (<wincred.h>): a 2560-char ASCII secret encodes
/// to exactly 2560 bytes. CredentialStoreWin32.cpp static_asserts it against the SDK.
inline constexpr int kMaxSecretBlobBytes = 2560;

/// Text for an encode refusal. Takes the secret only for its length; never its
/// contents, because this is logged verbatim.
[[nodiscard]] QString describeEncodeDefect(SecretEncodeDefect defect, const QString& secret);

/// UTF-8 encodes `secret` for storage, or explains why it will not. The result is
/// NOT NUL-terminated: every backend writes its size, not a terminator.
[[nodiscard]] std::expected<QByteArray, SecretEncodeDefect> encodeSecret(const QString& secret);

/// The macOS keychain account / Windows TargetName / Secret Service label for a
/// namespaced key. One function so the three platforms cannot drift.
[[nodiscard]] QString namespacedKeyFor(const QString& key);

/// Everything the Win32 credential manager needs, decided without a syscall.
struct WindowsCredentialPlan {
    /// CREDENTIALW::TargetName. Stable across machines and releases, so a
    /// future rename cannot orphan a stored credential.
    QString targetName;
    /// CREDENTIALW::UserName. Presentational only; Credential Manager lists it.
    QString userName;
    /// CREDENTIALW::CredentialBlob. Not NUL-terminated.
    QByteArray blob;
    /// Always blob.size(), never +1: a trailing NUL would become part of the
    /// stored secret and differ from the caller's string on read-back.
    int blobSize{0};
};

/// Plans one Win32 generic credential. Pure; refuses before any API call.
[[nodiscard]] std::expected<WindowsCredentialPlan, SecretEncodeDefect>
planWindowsCredential(const QString& key, const QString& secret);

/// Platform-neutral classification of a Win32 GetLastError() from CredReadW.
enum class CredReadStatus {
    Success,
    /// ERROR_NOT_FOUND: genuinely absent. Every other failure must surface as an
    /// error, not "no credential" — conflating them turns a locked or corrupt
    /// store into a silently signed-out user.
    NotFound,
    /// ERROR_ACCESS_DENIED / ERROR_NO_LOGON_SESSION.
    AccessDenied,
    Failed,
};

/// Spelled out rather than taken from <winerror.h> so this classifier compiles —
/// and is testable — on a host with no Windows SDK.
inline constexpr unsigned long kWinErrorSuccess = 0;
/// ERROR_NOT_FOUND as returned by CredReadW/CredDeleteW.
inline constexpr unsigned long kWinErrorNotFound = 1168;
inline constexpr unsigned long kWinErrorAccessDenied = 5;
inline constexpr unsigned long kWinErrorNoLogonSession = 1312;

/// Unit-testable mapping; load() also preserves the raw Win32 code in
/// vc::Error::code.
[[nodiscard]] CredReadStatus classifyCredReadStatus(unsigned long lastError) noexcept;

/// The platform's blob ceiling where known smaller than ours. Windows binds
/// today; asserted rather than assumed so a tighter backend cannot pass silently.
[[nodiscard]] constexpr int secretBlobCeilingFor(SecretStorePlatform platform) noexcept {
    return platform == SecretStorePlatform::Windows ? kMaxSecretBlobBytes
                                                    : std::numeric_limits<int>::max();
}

class CredentialStore {
public:
    /// Which storage backend to use.
    enum class Backend {
        Default,  ///< decideBackend(): the OS secret store, or fail closed.
        Keychain, ///< The OS secret store for this platform; fail closed if none.
        File,     ///< Explicitly opt in to the plaintext 0600-file backend.
    };

    /// Platform-neutral classification of a macOS Security.framework status.
    enum class KeychainReadStatus {
        Success,
        NotFound,
        AccessDenied,
        Failed,
    };

    /// Unit-testable mapping; `load()` also preserves the raw OSStatus in
    /// vc::Error::code for keychain reads.
    [[nodiscard]] static KeychainReadStatus classifyKeychainReadStatus(int osStatus);

    /// @param backend   storage backend selection.
    /// @param fileRoot  file-backend root; empty uses AppDataLocation/"secrets".
    ///                  Unit tests pass one to stay hermetic.
    explicit CredentialStore(Backend backend = Backend::Default, QString fileRoot = {});
    ~CredentialStore();
    CredentialStore(const CredentialStore&) = delete;
    CredentialStore& operator=(const CredentialStore&) = delete;

    /// Persist `secret` under `key` (upsert). Keys look like "suno/default";
    /// the "chadvis" namespace is applied internally.
    [[nodiscard]] Result<void> store(const QString& key, const QString& secret);

    /// Load the secret previously stored under `key`; error when absent.
    [[nodiscard]] Result<QString> load(const QString& key);

    /// Delete the secret under `key`. Removing an absent key is not an error.
    [[nodiscard]] Result<void> remove(const QString& key);

    /// True only when this instance is backed by the OS keychain, not the
    /// plaintext 0600-file fallback.
    [[nodiscard]] bool isSecureBackend() const;

    /// Log-safe representation of any secret: "****(len N)".
    [[nodiscard]] static QString redact(const QString& secret);

    /// Internal storage interface. Public only so the backends (defined in
    /// their own translation units) can implement it; not part of the API.
    struct ISecretBackend {
        virtual ~ISecretBackend() = default;
        virtual Result<void> store(const QString& nsKey, const QString& secret) = 0;
        virtual Result<QString> load(const QString& nsKey) = 0;
        virtual Result<void> remove(const QString& nsKey) = 0;
        /// True only for real OS secret stores: each implementation returns a
        /// literal, because answering true otherwise is a security bug.
        [[nodiscard]] virtual bool isSecure() const noexcept = 0;
    };

private:
    static std::unique_ptr<ISecretBackend> makeBackend(Backend backend, const QString& fileRoot);

    std::unique_ptr<ISecretBackend> backend_;
};

namespace detail {

/// Live Secret Service availability from real D-Bus calls. All-false when
/// CHADVIS_HAS_SECRET_SERVICE is not compiled, so the caller has one code path.
[[nodiscard]] SecretServiceProbe probeSecretService();

/// Platform backend constructors, defined in their own translation units
/// (CredentialStoreWin32.cpp, CredentialStoreSecretService.cpp) and returning
/// nullptr when not compiled in — which is how the dispatcher stays free of
/// platform headers. Declared and defined unconditionally, so the dispatch never
/// needs an #ifdef for the other platform's build.
[[nodiscard]] std::unique_ptr<CredentialStore::ISecretBackend> makeWindowsCredentialBackend();

/// Linux Secret Service backend. Performs its own availability probe on
/// construction and returns nullptr when no usable unlocked collection exists.
[[nodiscard]] std::unique_ptr<CredentialStore::ISecretBackend> makeSecretServiceBackend();

/// The D-Bus half of the Linux check (CredentialStoreSecretService.cpp) —
/// all-false when not compiled, so the caller needs no second branch.
[[nodiscard]] SecretServiceProbe probeSecretServiceOverDBus();

} // namespace detail
} // namespace vc::suno::auth
