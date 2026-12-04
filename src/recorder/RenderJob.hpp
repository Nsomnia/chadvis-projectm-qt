#pragma once
/**
 * @file RenderJob.hpp
 * The durable, versioned record of one render.
 *
 * Nothing else in the tree records that an output was 1800 frames at 60 fps from
 * *these* presets, so "redo it at 4K" means three real minutes. A receipt only
 * helps if it holds every input that determines the output, which a dump of
 * `EncoderSettings` would stop doing the moment that struct is reordered or gains
 * a knob. So this is a schema: closed slug vocabularies, explicit required fields,
 * and a version byte in a binary header. Two rules keep a first schema alive:
 *
 *  1. The vocabulary is frozen at v1 (`kVocabularies` is the complete legal set).
 *     An unknown token fails `validate()` at enqueue, not at frame 10800. The
 *     duplication with `EncoderSettings` is deliberate: the enum may move, the
 *     schema may not, and slug -> enum is the worker's adapter job.
 *  2. Minor bumps are additive only — never remove, rename, or change meaning.
 *     That is what lets a reader ignore a newer minor.
 *
 * Version rule (header byte 1 is the major): a reader refuses any major it does
 * not implement. A newer major with v1 defaults would silently fabricate a render
 * — a v2 field meaning "burn in subtitles" would be dropped and the receipt would
 * certify an output nobody asked for. An older major is refused too: v1 is the
 * first version, so there is nothing to migrate. A newer minor is accepted and
 * reported in `ReceiptDecode::minor`.
 *
 * The 8-byte header exists because pure TOML cannot version itself: `toml::table`
 * is a sorted map, so no key reliably lands first, and a body whose version key
 * was lost parses as a valid v1 job with every field defaulted. A TOML file also
 * starts with `[` or whitespace, so it can never pass as a header — a stripped or
 * TOML-only file fails as `BadMagic` instead of being half-believed.
 *
 * The body stays TOML: small, human-read when a render looks wrong, and no second
 * parser needed — `writeReceipt` mirrors ConfigLoader's temp/flush/fsync/replace.
 *
 * Header, little-endian, exactly `kReceiptHeaderBytes`:
 *
 *   off 0 : u8  format tag        (kFormatTag)  -- framing, not schema
 *   off 1 : u8  schema major      (kSchemaMajor)
 *   off 2 : u8  schema minor      (kSchemaMinor)
 *   off 3 : u8  reserved, must be 0
 *   off 4 : u16 header bytes      (kReceiptHeaderBytes) -- growth seam
 *   off 6 : u16 reserved, must be 0
 *   off 8 : TOML body, UTF-8
 *
 * `audioSha256` makes a receipt falsifiable (no hash means it could describe a
 * render of a different file), but hashing is O(file bytes) — a ten-job batch over
 * ten 100 MB FLACs is a gigabyte of reads before frame 0 — so the queue never
 * hashes. Empty means "not hashed", an honest absence; `sha256Hex()` is there for
 * a caller that wants the guarantee.
 *
 * `CompletedPartial` is its own state because an early stop still leaves a
 * playable file that must never read as success: a 40-second output from a
 * 3-minute job is the "plausible-looking short file" failure this repo has been
 * bitten by. Keeping both `framesExpected` and `framesWritten` makes the verdict
 * auditable after the fact.
 */

#include "util/Types.hpp"

#include <array>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace vc {

// ── Schema identity ──

/// Bumped only for a framing change to the header itself.
inline constexpr u8 kFormatTag = 0x01;
/// Bumped for a breaking change to the field set or its meaning.
inline constexpr u32 kSchemaMajor = 1;
/// Bumped for an additive change only. See rule 2 in the file header.
inline constexpr u32 kSchemaMinor = 0;
/// Fixed by `kFormatTag`; the `header bytes` field lets a future framing extend
/// the header and stay self-describing.
inline constexpr usize kReceiptHeaderBytes = 8;
/// Sidecar extension. Not DownloadQueue's `.part`: that is being written now,
/// `.chadrjob` is what is left behind afterwards.
inline constexpr const char* kReceiptSuffix = ".chadrjob";

// ── State machine ──

/// Lifecycle of one render job. Carried through signals as a plain `int`, as
/// `DownloadState` is, so QML needs no metatype registration.
enum class RenderState : u8 {
    /// Accepted, waiting for a slot.
    Queued = 0,
    /// Handed to a runner and not yet reported terminal.
    Rendering = 1,
    /// Every expected frame reached the file.
    Completed = 2,
    /// A real, playable file with fewer frames than asked for; see the file
    /// header.
    CompletedPartial = 3,
    /// Transient failure with attempts left. The only retryable state.
    FailedRetryable = 4,
    /// Retrying cannot help: bad settings, a full disk, a refused path.
    FailedPermanent = 5,
    /// Stopped at the user's request. Not retryable — see `isRetryable`.
    Cancelled = 6,
};

[[nodiscard]] std::string_view renderStateName(RenderState state) noexcept;

/// No worker is running on this job: the slot is free and the state cannot change
/// on its own again.
[[nodiscard]] bool isTerminal(RenderState state) noexcept;

/// Whether re-attempting the same job could plausibly succeed.
///
/// `Cancelled` is excluded — cancelling is a decision, and resuming means a fresh
/// enqueue carrying the unchanged intent. `FailedPermanent` is excluded because
/// "the disk is full" does not undo itself.
[[nodiscard]] bool isRetryable(RenderState state) noexcept;

/// Whether this state can leave bytes a user could mistake for the whole render:
/// true for every terminal state except `Completed`, `Cancelled` included, since a
/// cancelled render was already muxing frames.
[[nodiscard]] bool leavesPartialOutput(RenderState state) noexcept;

// ── Closed vocabularies ──

/// Which frozen token list a slug belongs to, so `validate()` can name the field
/// and `isKnownToken` stays one lookup over one table.
enum class Vocabulary : u8 {
    VideoCodec = 0,
    PixelFormat = 1,
    Container = 2,
    EncoderPreset = 3,
    AudioCodec = 4,
    KaraokeMode = 5,
    HardwareAccel = 6,
};

/// The complete legal token set, frozen at v1. Inner arrays pad to `kVocabWidth`
/// with `""`, which `isKnownToken` never accepts, so padding cannot become legal.
inline constexpr usize kVocabWidth = 10;
inline constexpr std::size_t kVocabularyCount = 7;
inline constexpr std::array<std::array<std::string_view, kVocabWidth>,
                            kVocabularyCount>
    kVocabularies{{
        {"h264", "h265", "vp9", "av1", "prores", "ffv1", "h264_nvenc",
         "h265_nvenc", "h264_vaapi", "h265_vaapi"},
        {"yuv420p", "yuv422p", "yuv444p", "rgb24", "nv12", "p010le", "", "", "", ""},
        {"mp4", "mkv", "webm", "mov", "avi", "", "", "", "", ""},
        {"ultrafast", "superfast", "veryfast", "faster", "fast", "medium", "slow",
         "slower", "veryslow", "placebo"},
        {"aac", "opus", "flac", "mp3", "pcm", "", "", "", "", ""},
        {"none", "muxed", "burned-in", "", "", "", "", "", "", ""},
        {"none", "nvenc", "vaapi", "amf", "quicksync", "", "", "", "", ""},
    }};

/// Exact, case-sensitive membership: a slug is a wire value, and `H264` vs `h264`
/// is the ambiguity a frozen vocabulary exists to remove.
[[nodiscard]] bool isKnownToken(Vocabulary vocab, std::string_view token) noexcept;

/// Schema slug for a state. Receipts store the name, never an ordinal: an enum
/// ordinal is not a wire value.
[[nodiscard]] std::string_view renderStateSlug(RenderState state) noexcept;

/// Inverse of `renderStateSlug`; nullopt for an unknown slug, because a receipt
/// whose outcome cannot be read may not be reinterpreted.
[[nodiscard]] std::optional<RenderState> renderStateFromSlug(std::string_view slug) noexcept;

// ── Job fields ──

/// One segment of the scene list: a preset, how long it holds, how long it
/// crossfades into the next.
///
/// "Presets as scenes, shipped before real keyframes" is the plan, and this is its
/// shape. `crossfadeSeconds` rides on the outgoing segment; a projectM soft-cut is
/// already a working crossfade, so the field records intent.
struct RenderScene {
    std::string presetName;
    f64 durationSeconds{0.0};
    f64 crossfadeSeconds{0.0};
};

/// What a finished job produced. Written only for a terminal job, so `outcome`
/// has one meaning and nothing to keep in step with `RenderState`.
struct RenderReceipt {
    RenderState outcome{RenderState::Completed};
    /// The job's `expectedFrames`, repeated because the receipt is read without
    /// the job: "wrote 400 frames" needs its denominator.
    u64 framesExpected{0};
    u64 framesWritten{0};
    u64 bytesWritten{0};
    u64 elapsedMs{0};
    /// ISO-8601 UTC, second precision, empty when unknown.
    std::string startedUtc;
    std::string finishedUtc;
    /// Free text, never parsed, never interpreted. A diagnosis a human can read.
    std::string note;
};

/// Which check rejected a job. Named so callers and tests can branch on it.
enum class JobErrorKind : u8 {
    EmptyId,
    /// Already present in this batch, live or settled. Its own kind because
    /// reporting `EmptyId` would contradict the field the caller just filled in.
    DuplicateId,
    EmptyAudioPath,
    EmptyOutputPath,
    EmptyProjectMVersion,
    EmptyLabel,
    BadContentHash,
    BadDimension,
    BadFps,
    BadDuration,
    BadCrf,
    NoScenes,
    BadScene,
    UnknownToken,
    MissingKaraokeSource,
    BadAudioSpec,
};

[[nodiscard]] std::string_view jobErrorKindName(JobErrorKind kind) noexcept;

struct JobError {
    JobErrorKind kind{JobErrorKind::EmptyId};
    /// The offending field, as the schema spells it, so the message can name it.
    std::string field;
    /// Never empty.
    std::string message;

    [[nodiscard]] std::string describe() const;
};

/// Everything needed to re-render this job differently, plus what it produced.
struct RenderJob {
    // ── identity ──
    std::string id;
    /// Display only, never a filename: `sanitizeFilename()` has measured gaps (no
    /// length cap, no Unicode normalisation), so a label must not reach a path.
    std::string label;
    std::string createdUtc;

    // ── input ──
    fs::path audioPath;
    /// 64 lowercase hex characters, or empty for "not hashed". See the file header.
    std::string audioSha256;
    f64 durationSeconds{0.0};
    /// The progress denominator: `round(durationSeconds * fps)`. Zero is legal and
    /// means unknown, reported as -1 percent rather than a fabricated 0.
    u64 expectedFrames{0};

    // ── output geometry and encoding ──
    fs::path outputPath;
    u32 width{1920};
    u32 height{1080};
    u32 fps{60};
    std::string videoCodec{"h264"};
    std::string pixelFormat{"yuv420p"};
    std::string container{"mp4"};
    u32 crf{18};
    std::string encoderPreset{"medium"};
    bool twoPass{false};
    std::string hardwareAccel{"none"};
    u32 gopSize{0};

    std::string audioCodec{"aac"};
    u32 audioSampleRate{48000};
    u32 audioChannels{2};
    u32 audioBitrateKbps{320};

    // ── creative inputs ──
    std::vector<RenderScene> scenes;
    /// One of `Vocabulary::KaraokeMode`, recorded rather than inferred: `burned-in`
    /// needs the optional `libavfilter`, so the schema can refuse a receipt that
    /// claims a burn-in the build could not perform.
    std::string karaokeMode{"none"};
    fs::path karaokeAssPath;

    /// The projectM version that produced this output. Required, not optional: it
    /// is the answer to "why does this look different", the only question a
    /// re-render is ever asked.
    std::string projectmVersion;

    RenderReceipt receipt;

    /// Sidecar path for this job: `outputPath` with `kReceiptSuffix` appended.
    [[nodiscard]] fs::path receiptPath() const;

    /// Whether bytes reached the file without the whole render landing.
    [[nodiscard]] bool receiptCarriesPartialOutput() const noexcept;

    [[nodiscard]] std::expected<void, JobError> validate() const;
};

// ── Encoding ──

/// Why a receipt could not be read or written. Every variant is a refusal.
enum class ReceiptStatus : u8 {
    Ok = 0,
    /// File absent. Distinct from `BadMagic`: absent is not corrupt.
    Missing = 1,
    /// Byte 0 is not `kFormatTag`, so this is not a render receipt at all.
    BadMagic = 2,
    /// Fewer than `kReceiptHeaderBytes` bytes.
    TruncatedHeader = 3,
    /// A reserved header byte was non-zero.
    BadHeader = 4,
    /// Major is not `kSchemaMajor`; see the version rule in the file header.
    UnsupportedVersion = 5,
    /// The TOML body did not parse, or a required section was absent.
    BadBody = 6,
    /// The bytes could not be written, flushed, or atomically replaced.
    WriteFailed = 7,
};

[[nodiscard]] std::string_view receiptStatusName(ReceiptStatus status) noexcept;

struct ReceiptError {
    ReceiptStatus status{ReceiptStatus::BadBody};
    /// Never empty.
    std::string detail;

    [[nodiscard]] std::string describe() const;
};

/// Result of decoding bytes. A struct, not `std::expected`, so the header major is
/// readable even on the refusal paths.
struct ReceiptDecode {
    ReceiptStatus status{ReceiptStatus::BadBody};
    /// Always populated from the header, even when `status != Ok`.
    u32 major{0};
    u32 minor{0};
    RenderJob job;
    std::string detail;

    [[nodiscard]] bool ok() const noexcept { return status == ReceiptStatus::Ok; }
};

/// Pure: header + TOML body. No filesystem, no logging, no clock.
[[nodiscard]] std::string encodeReceipt(const RenderJob& job);

/// Pure inverse, every refusal included. Takes bytes rather than a path, so the
/// corruption tests drive it directly.
[[nodiscard]] ReceiptDecode decodeReceipt(std::string_view bytes);

/// Atomic write: temp file, flush, close, fsync, replace — ConfigLoader::save's
/// sequence, because a half-written receipt still *looks* like data. Windows uses
/// `MoveFileExW` with `MOVEFILE_REPLACE_EXISTING`: `std::filesystem::rename`
/// refuses to overwrite there.
///
/// Refuses before touching the filesystem when `validate()` rejects the job, when
/// the outcome is not terminal, or when it is `Completed` with fewer frames
/// written than expected.
[[nodiscard]] std::expected<void, ReceiptError> writeReceipt(const RenderJob& job,
                                                            const fs::path& dest);

[[nodiscard]] std::expected<RenderJob, ReceiptError> readReceipt(const fs::path& src);

/// Lowercase hex SHA-256, streamed so a 100 MB FLAC need not be resident. Never
/// called by the queue; empty for an unreadable or absent file, the same "not
/// hashed" meaning an empty `audioSha256` carries.
[[nodiscard]] std::string sha256Hex(const fs::path& file);

} // namespace vc
