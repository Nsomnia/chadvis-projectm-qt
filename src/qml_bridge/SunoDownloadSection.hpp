#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>

namespace vc {
namespace suno {
class SunoController;
class SunoDownloader;
} // namespace suno
} // namespace vc

namespace qml_bridge {

/// The download-and-play surface: the downloader borrow, per-clip status, the
/// save-vs-play latch and batch refusal accounting. `SunoDownloader` still owns
/// every request and byte, so the transfer keeps exactly one owner.
/// This layer adds only: the borrow (re-resolved when the controller changes), the
/// latch that keeps a save-only batch out of playback reporting, and the sentences
/// the user reads. Clip titles come through a provider callback — the library cache
/// belongs to the bridge, and this class must not keep a second copy.
class SunoDownloadSection : public QObject {
    Q_OBJECT

public:
    explicit SunoDownloadSection(QObject* parent = nullptr);
    ~SunoDownloadSection() override;

    /// Point at a controller and re-resolve the downloader. Leave the old one
    /// first, so no borrow points at a destroyed controller.
    void attach(vc::suno::SunoController* controller);

    /// Drop the borrow and latches: nothing may outlive the source controller.
    void detach();

    /// The bridge answers with the clip's title. Without it the status
    /// sentences would say "clip", which is true and useless.
    void setTitleProvider(std::function<QString(const QString&)> provider);

    QString status() const;
    QString activeClipId() const;

    /// Request playback. The controller owns the transport; this owns the
    /// bookkeeping of play vs save.
    void playClip(const QString& clipId);

    /// Save-only by construction: nothing in this path can enqueue, jump, or
    /// otherwise touch the transport, so a batch cannot hijack playback.
    void downloadClip(const QString& clipId);
    void downloadClips(const QStringList& clipIds);

signals:
    void statusChanged();
    /// The bridge owns the two message channels, so the section asks for a
    /// message instead of writing into another object's state.
    void statusMessageRequested(const QString& message);
    void errorMessageRequested(const QString& message);
    void clipSaved(const QString& clipId, const QString& savedPath);
    void clipSaveRefused(const QString& clipId, const QString& reason);
    void clipDownloadSettled(const QString& clipId, int state, const QString& reason);

private:
    vc::suno::SunoDownloader* ensureDownloader();
    void setStatusForClip(const QString& clipId, const QString& message);
    void onDownloadStateChanged(const QString& clipId, int state, int percent);
    void downloadInto(const QStringList& clipIds);
    [[nodiscard]] QString titleFor(const QString& clipId) const;

    vc::suno::SunoController* controller_{nullptr};
    vc::suno::SunoDownloader* downloader_{nullptr};
    std::function<QString(const QString&)> titleProvider_;
    QString status_;
    QString activeClipId_;
    /// The clip requested as "save and play", kept apart from `activeClipId_`
    /// (the single status slot, latched by any download event): only an explicit
    /// play request may suppress other events or report "now playing".
    QString playRequestClipId_;
};

} // namespace qml_bridge
