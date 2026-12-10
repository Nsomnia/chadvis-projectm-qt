#include "SunoBridge.hpp"
#include "SunoDownloadSection.hpp"
#include "SunoMutationsSection.hpp"
#include <QStringList>
#include <QVariantMap>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include "core/Config.hpp"
#include "core/Logger.hpp"
#include "suno/ClipParser.hpp"
#include "suno/ClipResolver.hpp"
#include "suno/DownloadQueue.hpp"
#include "suno/SunoAccountManager.hpp"
#include "suno/SunoAudioUploadService.hpp"
#include "suno/SunoClient.hpp"
#include "suno/SunoDownloader.hpp"
#include "suno/SunoExploreService.hpp"
#include "suno/SunoLibraryManager.hpp"
#include "suno/SunoModels.hpp"
#include "suno/SunoNotificationService.hpp"
#include "suno/SunoClipDetailService.hpp"
#include "suno/SunoGenerationService.hpp"
#include "suno/SunoPlaylistService.hpp"
#include "suno/SunoAlbumsService.hpp"
#include "suno/SunoHooksService.hpp"
#include "suno/SunoPersonaService.hpp"
#include "suno/SunoStemService.hpp"
#include "suno/SunoSearchService.hpp"
#include "suno/SunoPreferencesService.hpp"
#include "suno/SunoFreeReadsService.hpp"
#include "suno/SunoCoverArtService.hpp"
#include "suno/auth/AuthCoordinator.hpp"
#include "suno/auth/CredentialStore.hpp"
#include "suno/auth/SunoOAuthLoopback.hpp"
#include "ui/controllers/SunoController.hpp"

namespace qml_bridge {

vc::suno::SunoController* SunoBridge::s_controller = nullptr;
vc::suno::SunoClient* SunoBridge::s_client = nullptr;

SunoBridge::~SunoBridge() {
    destroyAudioUploadService();
    destroyBrowseServices();
    if (mutations_) {
        mutations_->detach();
    }
    if (downloads_) {
        downloads_->detach();
    }
    delete notificationService_;
    notificationService_ = nullptr;
    delete playlistService_;
    playlistService_ = nullptr;
    delete generationService_;
    generationService_ = nullptr;
    delete clipDetailService_;
    clipDetailService_ = nullptr;
    delete exploreService_;
    exploreService_ = nullptr;
    s_controller = nullptr;
    s_client = nullptr;
}

namespace {

/// The catalogued surfaces THIS BUILD implements — the only place that fact lives.
/// The resolver's switch table starts all-off, so without this every gate answers
/// `LocallyDisabled`, including the Library, which plainly works.
/// Reached, therefore enabled: Library (feed/v3 paging), Explore (unified/explore),
/// Notifications, Upload (3-step), Billing (read-only), AccountProfile (/api/session/),
/// MediaDelivery (SunoDownloader + DownloadQueue), Playlists (reads), Generation
/// (submit + poll) and Sharing (mutation verbs).
/// NOT enabled, because no call site exists: Projects, CustomModels, Contests, Styles,
/// LyricsCowrite, VideoGeneration, Stems, ClipRelations, Rights, AppChrome,
/// MusicPlayer. `[T1]` route constants are not code.
constexpr vc::suno::FeatureGate kGatesImplementedByThisBuild[]{
        vc::suno::FeatureGate::Library,       vc::suno::FeatureGate::Explore,
        vc::suno::FeatureGate::Notifications, vc::suno::FeatureGate::Upload,
        vc::suno::FeatureGate::Billing,       vc::suno::FeatureGate::AccountProfile,
        vc::suno::FeatureGate::MediaDelivery,
        // Read side is a real call site; the write verbs stay refused by
        // SunoLibraryMutations / T0011.
        vc::suno::FeatureGate::Playlists,
        // Submits and polls; the remaining gauntlet is the account's
        // `required: true` captcha preflight, not code.
        vc::suno::FeatureGate::Generation,
        // The mutation verbs are Sharing, plus the Playlists reads above.
        vc::suno::FeatureGate::Sharing};

QString generationUnavailableMessage() {
    return QStringLiteral("Generation is unavailable because the required Suno CAPTCHA token flow "
                          "is not supported. No request was sent.");
}

// Verbatim JSON -> QVariant conversion for the browse services, whose inner
// shapes were not captured key-for-key. Values pass through untouched; QML
// reads the keys it needs and falls back gracefully on the rest.
QVariantMap jsonToVariantMap(const QJsonObject& object) {
    QVariantMap map;
    for (auto it = object.begin(); it != object.end(); ++it) {
        map[it.key()] = it.value().toVariant();
    }
    return map;
}

QVariantList jsonObjectsToVariantList(const QList<QJsonObject>& objects) {
    QVariantList list;
    list.reserve(objects.size());
    for (const QJsonObject& object : objects) {
        list.push_back(jsonToVariantMap(object));
    }
    return list;
}

QVariantList jsonArrayToVariantList(const QJsonArray& array) {
    QVariantList list;
    list.reserve(array.size());
    for (const QJsonValue& value : array) {
        if (value.isObject()) {
            list.push_back(jsonToVariantMap(value.toObject()));
        } else {
            QVariantMap row;
            row[QStringLiteral("value")] = value.toVariant();
            list.push_back(row);
        }
    }
    return list;
}

QVariantMap toDiscoverClip(const vc::suno::SunoClip& clip) {
    QVariantMap result;
    result[QStringLiteral("id")] = QString::fromStdString(clip.id);
    result[QStringLiteral("title")] = QString::fromStdString(clip.title);
    result[QStringLiteral("status")] = QString::fromStdString(clip.status);
    result[QStringLiteral("image_url")] =
            vc::suno::ClipParser::selectImageUrl(QString::fromStdString(clip.image_large_url),
                                                 QString::fromStdString(clip.image_url))
                    .value_or(QString());
    result[QStringLiteral("creator")] =
            QString::fromStdString(clip.display_name.empty() ? clip.handle : clip.display_name);
    result[QStringLiteral("created_at")] = QString::fromStdString(clip.created_at);
    result[QStringLiteral("duration")] = QString::fromStdString(clip.metadata.duration);
    result[QStringLiteral("is_public")] = clip.is_public;
    return result;
}

QVariantMap
toNotificationVariant(const vc::suno::SunoNotificationService::Notification& notification) {
    QVariantMap author;
    author[QStringLiteral("user_id")] = notification.author.userId;
    author[QStringLiteral("display_name")] = notification.author.displayName;
    author[QStringLiteral("handle")] = notification.author.handle;

    QVariantMap content;
    content[QStringLiteral("id")] = notification.contentId;
    content[QStringLiteral("ancillary_id")] = notification.contentAncillaryId;
    content[QStringLiteral("type")] = notification.contentType;
    content[QStringLiteral("title")] = notification.contentTitle;
    content[QStringLiteral("message")] = notification.contentMessage;

    QVariantMap result;
    result[QStringLiteral("id")] = notification.id;
    result[QStringLiteral("type")] = notification.type;
    result[QStringLiteral("caption")] = notification.caption;
    result[QStringLiteral("created_at")] = notification.createdAt;
    result[QStringLiteral("updated_at")] = notification.createdAt;
    result[QStringLiteral("is_read")] = notification.read;
    result[QStringLiteral("read")] = notification.read;
    result[QStringLiteral("author")] = author;
    result[QStringLiteral("author_name")] = notification.author.displayName;
    result[QStringLiteral("author_handle")] = notification.author.handle;
    result[QStringLiteral("user_profiles")] = QVariantList{author};
    result[QStringLiteral("content")] = content;
    result[QStringLiteral("content_id")] = notification.contentId;
    result[QStringLiteral("content_ancillary_id")] = notification.contentAncillaryId;
    result[QStringLiteral("content_type")] = notification.contentType;
    result[QStringLiteral("content_title")] = notification.contentTitle;
    result[QStringLiteral("content_message")] = notification.contentMessage;
    result[QStringLiteral("priority")] = notification.priority;
    result[QStringLiteral("total_users")] = notification.totalUsers;
    return result;
}

QVariantList toQVariantModels(const QList<vc::suno::SunoModelInfo>& models) {
    QVariantList result;
    result.reserve(models.size());
    for (const auto& model : models) {
        QStringList capabilities;
        capabilities.reserve(static_cast<int>(model.capabilities.size()));
        for (const auto& capability : model.capabilities) {
            capabilities.push_back(QString::fromStdString(capability));
        }

        QVariantMap limits;
        limits[QStringLiteral("title")] = static_cast<qlonglong>(model.max_lengths.title);
        limits[QStringLiteral("prompt")] = static_cast<qlonglong>(model.max_lengths.prompt);
        limits[QStringLiteral("tags")] = static_cast<qlonglong>(model.max_lengths.tags);
        limits[QStringLiteral("negative_tags")] =
                static_cast<qlonglong>(model.max_lengths.negative_tags);
        limits[QStringLiteral("gpt_description_prompt")] =
                static_cast<qlonglong>(model.max_lengths.gpt_description_prompt);

        QVariantMap entry;
        entry[QStringLiteral("name")] = QString::fromStdString(model.name);
        entry[QStringLiteral("external_key")] = QString::fromStdString(model.external_key);
        entry[QStringLiteral("description")] = QString::fromStdString(model.description);
        entry[QStringLiteral("capabilities")] = capabilities;
        entry[QStringLiteral("limits")] = limits;
        entry[QStringLiteral("can_use")] = model.can_use;
        entry[QStringLiteral("is_default_model")] = model.is_default_model;
        entry[QStringLiteral("is_default_free_model")] = model.is_default_free_model;
        result.push_back(entry);
    }
    return result;
}

} // namespace

SunoBridge::SunoBridge(QObject* parent) : QObject(parent) {
    setInstance(this);
    generationStatus_ = generationUnavailableMessage();
    mutations_ = new SunoMutationsSection(this);
    connect(mutations_, &SunoMutationsSection::availabilityChanged, this,
            &SunoBridge::mutationsAvailableChanged);
    connect(mutations_, &SunoMutationsSection::busyChanged, this,
            &SunoBridge::mutationsBusyChanged);
    connect(mutations_, &SunoMutationsSection::clipSettled, this, &SunoBridge::clipMutationSettled);
    connect(mutations_, &SunoMutationsSection::playlistSettled, this,
            &SunoBridge::playlistMutationSettled);
    // An accepted create is not in the list yet: re-read it so the new playlist shows.
    connect(mutations_, &SunoMutationsSection::playlistSettled, this,
            [this](const QString&, const QString& verb, const QString& outcome, const QString&) {
                if (verb == QLatin1String("playlist-create")
                    && outcome == QLatin1String("accepted")) {
                    refreshPlaylists();
                }
            });
    connect(mutations_, &SunoMutationsSection::libraryRefreshRecommended, this,
            &SunoBridge::libraryRefreshRecommended);
    // The section reports a refusal or a rejection; the bridge keeps the one
    // error channel it has always had.
    connect(mutations_, &SunoMutationsSection::failure, this,
            [this](const QString& reason) { setErrorMessage(reason); });
    downloads_ = new SunoDownloadSection(this);
    connect(downloads_, &SunoDownloadSection::statusChanged, this,
            &SunoBridge::downloadStatusChanged);
    connect(downloads_, &SunoDownloadSection::statusMessageRequested, this,
            [this](const QString& message) { setStatusMessage(message); });
    connect(downloads_, &SunoDownloadSection::errorMessageRequested, this,
            [this](const QString& message) { setErrorMessage(message); });
    connect(downloads_, &SunoDownloadSection::clipSaved, this, &SunoBridge::clipSaved);
    connect(downloads_, &SunoDownloadSection::clipSaveRefused, this,
            &SunoBridge::clipSaveRefused);
    connect(downloads_, &SunoDownloadSection::clipDownloadSettled, this,
            &SunoBridge::clipDownloadSettled);
    // The library cache is the bridge's, so the section asks for a title
    // instead of keeping a second copy of the list.
    downloads_->setTitleProvider([this](const QString& clipId) { return clipTitle(clipId); });
    if (s_controller) {
        wireControllerSignals();
    }

    searchDebounce_.setSingleShot(true);
    searchDebounce_.setInterval(350);
    connect(&searchDebounce_, &QTimer::timeout, this,
            [this]() { setFilterText(searchDebounceText_); });

    loadingWatchdog_.setSingleShot(true);
    loadingWatchdog_.setInterval(15000);
    connect(&loadingWatchdog_, &QTimer::timeout, this, [this]() {
        if (loading_) {
            clearLoading();
        }
    });
}

void SunoBridge::setSunoController(vc::suno::SunoController* controller) {
    auto* bridgeInstance = instance();
    if (bridgeInstance && bridgeInstance->controllerSignalsWired_) {
        auto* previousController = bridgeInstance->s_controller;
        if (previousController && previousController != controller) {
            bridgeInstance->destroyAudioUploadService();
            bridgeInstance->destroyNotificationService();
            bridgeInstance->destroyExploreService();
            bridgeInstance->destroyPlaylistService();
            bridgeInstance->destroyGenerationService();
            bridgeInstance->destroyClipDetailService();
            bridgeInstance->destroyBrowseServices();
            // The downloader is a child of the outgoing controller and
            // disconnecting it does not reach its children, so drop the borrow;
            // the next attach() resolves the new one.
            if (bridgeInstance->downloads_) {
                bridgeInstance->downloads_->detach();
            }
            QObject::disconnect(previousController, nullptr, bridgeInstance, nullptr);
            if (auto* lm = previousController->libraryManager()) {
                QObject::disconnect(lm, nullptr, bridgeInstance, nullptr);
            }
            if (auto* oldClient = bridgeInstance->s_client) {
                QObject::disconnect(oldClient, nullptr, bridgeInstance, nullptr);
                oldClient->errorOccurred.disconnect(bridgeInstance->clientErrorConnectionId_);
            }
            if (auto* am = previousController->accountManager()) {
                QObject::disconnect(am, nullptr, bridgeInstance, nullptr);
            }
            if (auto* coordinator = previousController->authCoordinator()) {
                QObject::disconnect(coordinator, nullptr, bridgeInstance, nullptr);
            }
            bridgeInstance->controllerSignalsWired_ = false;
        }
    }

    s_controller = controller;
    s_client = s_controller ? s_controller->client() : nullptr;
    if (bridgeInstance) {
        if (s_controller) {
            bridgeInstance->wireControllerSignals();
        } else {
            bridgeInstance->destroyAudioUploadService();
            bridgeInstance->destroyNotificationService();
            bridgeInstance->destroyExploreService();
            bridgeInstance->destroyPlaylistService();
            bridgeInstance->destroyGenerationService();
            bridgeInstance->destroyClipDetailService();
            bridgeInstance->destroyBrowseServices();
            // The mutation service is dropped too: it borrows the resolver out of
            // an account that no longer exists.
            if (bridgeInstance->mutations_) {
                bridgeInstance->mutations_->detach();
            }
            if (bridgeInstance->downloads_) {
                bridgeInstance->downloads_->detach();
            }
            bridgeInstance->updateModelCatalog();
            emit bridgeInstance->authenticationChanged();
            emit bridgeInstance->googleLoginStateChanged();
            emit bridgeInstance->googleLoginErrorChanged();
            emit bridgeInstance->authFailureKindChanged();
            emit bridgeInstance->googleLoginAvailableChanged();
        }
    }
}

void SunoBridge::wireControllerSignals() {
    if (controllerSignalsWired_ || !s_controller) {
        return;
    }

    s_client = s_controller->client();
    ensureNotificationService();
    ensureExploreService();
    ensureAudioUploadService();
    ensureBrowseServices();
    // Attaching re-points the gate resolver instead of building a new service:
    // the resolver lives inside SunoAccountManager, which is replaced on every
    // sign-in, so a pointer captured at construction would dangle.
    if (mutations_) {
        mutations_->attach(s_controller, s_client);
    }
    // The downloader belongs to the controller; this only wires its saved-file
    // signal and fails closed to a null borrow.
    if (downloads_) {
        downloads_->attach(s_controller);
    }
    auto* bridgeInstance = this;

    connect(s_controller, &vc::suno::SunoController::libraryUpdated, bridgeInstance,
            &SunoBridge::onLibraryUpdated);
    connect(s_controller, &vc::suno::SunoController::authenticationRequired, bridgeInstance,
            &SunoBridge::clearLoading);
    connect(s_controller, &vc::suno::SunoController::authenticationFailed, bridgeInstance,
            &SunoBridge::onAuthenticationFailed);
    connect(s_controller, &vc::suno::SunoController::authFailureKindChanged, bridgeInstance,
            [bridgeInstance]() {
                emit bridgeInstance->authFailureKindChanged();
                emit bridgeInstance->googleLoginErrorChanged();
            });
    connect(s_controller, &vc::suno::SunoController::libraryFetchFailed, bridgeInstance,
            &SunoBridge::onLibraryFetchFailed);
    connect(s_controller, &vc::suno::SunoController::sunoError, bridgeInstance,
            &SunoBridge::onLibraryFetchFailed);
    connect(s_controller, &vc::suno::SunoController::statusMessage, bridgeInstance,
            [bridgeInstance](const std::string& message) {
                bridgeInstance->setStatusMessage(QString::fromStdString(message));
            });

    if (auto* lm = s_controller->libraryManager()) {
        connect(lm, &vc::suno::SunoLibraryManager::authenticationRequired, bridgeInstance,
                &SunoBridge::clearLoading);
        connect(lm, &vc::suno::SunoLibraryManager::libraryFetchFailed, bridgeInstance,
                &SunoBridge::onLibraryFetchFailed);
    }

    if (s_client) {
        connect(s_client, &vc::suno::SunoClient::needsReauth, bridgeInstance,
                &SunoBridge::clearLoading);
        connect(s_client, &vc::suno::SunoClient::authStateChanged, bridgeInstance,
                [bridgeInstance]() {
                    if (bridgeInstance->s_client->isAuthenticated()) {
                        bridgeInstance->setErrorMessage({});
                    }
                    emit bridgeInstance->authenticationChanged();
                });
        // Custom Signal<> for generic errors: queued clear so it arrives on the
        // bridge's thread even if emitted off-thread.
        clientErrorConnectionId_ =
                s_client->errorOccurred.connect([bridgeInstance](const std::string& err) {
                    QMetaObject::invokeMethod(
                            bridgeInstance,
                            [bridgeInstance, err]() {
                                bridgeInstance->onLibraryFetchFailed(QString::fromStdString(err));
                            },
                            Qt::QueuedConnection);
                });
    }

    if (auto* coordinator = s_controller->authCoordinator()) {
        // AuthCoordinator owns the canonical state strings; the bridge mirrors
        // them rather than running a second auth state machine.
        connect(coordinator, &vc::suno::auth::AuthCoordinator::stateChanged, bridgeInstance,
                [bridgeInstance](const QString&) {
                    emit bridgeInstance->googleLoginStateChanged();
                });
        connect(coordinator, &vc::suno::auth::AuthCoordinator::errorChanged, bridgeInstance,
                [bridgeInstance](const QString&) {
                    emit bridgeInstance->googleLoginErrorChanged();
                });
    }

    // Account snapshot -> QML properties.
    if (auto* am = s_controller->accountManager()) {
        connect(am, &vc::suno::SunoAccountManager::billingInfoReady, bridgeInstance,
                &SunoBridge::billingInfoChanged);
        connect(am, &vc::suno::SunoAccountManager::accountInfoReady, bridgeInstance,
                [bridgeInstance]() {
                    bridgeInstance->updateModelCatalog();
                    emit bridgeInstance->accountInfoChanged();
                });
        // The catalogue comes from `/api/billing/info/`, so a billing-only refresh
        // changes it too; `accountInfoReady` means the user object.
        connect(am, &vc::suno::SunoAccountManager::billingInfoReady, bridgeInstance,
                [bridgeInstance]() {
                    bridgeInstance->updateModelCatalog();
                    emit bridgeInstance->billingInfoChanged();
                });
        connect(am, &vc::suno::SunoAccountManager::accountError, bridgeInstance,
                [bridgeInstance](const QString& message) {
                    bridgeInstance->setErrorMessage(message);
                });
        // Gate verdict and reason both move with the server flag map, so both
        // properties notify here; without it they are correct but never re-read.
        connect(am, &vc::suno::SunoAccountManager::gatesChanged, bridgeInstance,
                [bridgeInstance]() {
                    emit bridgeInstance->generationAvailableChanged();
                    emit bridgeInstance->gateStatusesChanged();
                    // Same resolver, same signal: the mutation surface follows.
                    if (bridgeInstance->mutations_) {
                        bridgeInstance->mutations_->onGatesChanged();
                    }
                });

        // Declare, once, which catalogued surfaces this build implements
        // (`kGatesImplementedByThisBuild` says why that is load-bearing).
        for (const vc::suno::FeatureGate gate : kGatesImplementedByThisBuild) {
            // A refused enable means the catalog's evidence floor contradicts a
            // real call site, so it must not be silent.
            if (!am->gates().setLocallyEnabled(gate, true)) {
                LOG_WARN("SunoBridge: gate {} is implemented here but the resolver "
                         "refused to enable it; the catalog and the call sites disagree",
                         vc::suno::toString(gate));
            }
        }
        // `setLocallyEnabled` writes the table but emits nothing (GateResolver is
        // not a QObject), so the section must be told here; `attach()` re-points
        // the resolver but does not retry the enable.
        if (bridgeInstance->mutations_) {
            bridgeInstance->mutations_->onGatesChanged();
        }
    }
    connect(s_controller, &vc::suno::SunoController::chatMessageReceived, bridgeInstance,
            [bridge = bridgeInstance](const QString& response, const QString& workspaceId) {
                QVariantMap assistantMsg;
                assistantMsg["role"] = "assistant";
                assistantMsg["content"] = response;
                assistantMsg["workspaceId"] = workspaceId;
                bridge->chatHistory_.append(assistantMsg);
                emit bridge->chatHistoryChanged();
            });

    connect(s_controller, &vc::suno::SunoController::chatHistoryFetched, bridgeInstance,
            [bridge = bridgeInstance](const QVariantList& sessions) {
                bridge->chatHistory_ = sessions;
                emit bridge->chatHistoryChanged();
            });

    controllerSignalsWired_ = true;

    updateModelCatalog();
    emit authenticationChanged();
    emit googleLoginStateChanged();
    emit googleLoginErrorChanged();
    emit authFailureKindChanged();
    emit googleLoginAvailableChanged();
}

bool SunoBridge::loading() const { return loading_; }

QVariantList SunoBridge::clips() const { return clips_; }

bool SunoBridge::hasMorePages() const { return hasMorePages_; }

int SunoBridge::currentPage() const { return currentPage_; }

QVariantList SunoBridge::chatHistory() const { return chatHistory_; }

QVariantList SunoBridge::models() const { return modelCatalog_; }

bool SunoBridge::generationAvailable() const {
    // Default-off pending a human decision on the captcha, but a real verdict: the
    // gate resolver says which of the six steps holds it.
    if (!s_controller) {
        return false;
    }
    const auto* accountManager = s_controller->accountManager();
    if (!accountManager) {
        return false;
    }
    return accountManager->gates().isAvailable(vc::suno::FeatureGate::Generation);
}

QString SunoBridge::generationUnavailableReason() const {
    if (!s_controller) {
        return QStringLiteral("Suno is not connected.");
    }
    const auto* accountManager = s_controller->accountManager();
    if (!accountManager) {
        return QStringLiteral("Suno is not connected.");
    }
    return accountManager->gates().evaluate(vc::suno::FeatureGate::Generation).reason;
}

QVariantList SunoBridge::gateStatuses() const {
    QVariantList rows;
    if (!s_controller) {
        return rows;
    }
    const auto* accountManager = s_controller->accountManager();
    if (!accountManager) {
        return rows;
    }
    const auto& gates = accountManager->gates();

    for (const vc::suno::GateVerdict& verdict : gates.evaluateAll()) {
        QVariantMap row;
        row.insert(QStringLiteral("gate"), QString::fromLatin1(vc::suno::toString(verdict.gate)));
        row.insert(QStringLiteral("status"),
                   QString::fromLatin1(vc::suno::toString(verdict.status)));
        row.insert(QStringLiteral("available"), verdict.status == vc::suno::GateStatus::Available);
        row.insert(QStringLiteral("reason"), verdict.reason);

        // Catalog row supplies the human-facing metadata. A gate with no catalog
        // entry yields no title; the row is still emitted.
        if (const vc::suno::FeatureDefinition* def = vc::suno::findFeature(verdict.gate)) {
            row.insert(QStringLiteral("title"), QString::fromStdString(std::string(def->title)));
            row.insert(QStringLiteral("area"), QString::fromStdString(std::string(def->area)));
            row.insert(QStringLiteral("evidence"),
                       QString::fromLatin1(vc::suno::hosts::toString(def->evidence)));
            row.insert(QStringLiteral("serverFlags"),
                       QString::fromStdString(std::string(def->serverFlags)));
            row.insert(QStringLiteral("note"), QString::fromStdString(std::string(def->note)));
        }
        rows.append(row);
    }
    return rows;
}

QString SunoBridge::generationStatus() const { return generationStatus_; }

bool SunoBridge::audioUploadBusy() const {
    return audioUploadService_ && audioUploadService_->isUploading();
}

int SunoBridge::audioUploadProgress() const {
    return audioUploadService_ ? audioUploadService_->progress() : 0;
}

QString SunoBridge::audioUploadStatus() const {
    return audioUploadService_ ? audioUploadService_->status() : QString();
}

QString SunoBridge::audioUploadError() const {
    return audioUploadService_ ? audioUploadService_->error() : QString();
}

QString SunoBridge::statusMessage() const { return statusMessage_; }

QString SunoBridge::errorMessage() const { return errorMessage_; }

QString SunoBridge::downloadStatus() const {
    return downloads_ ? downloads_->status() : QString();
}

QVariantList SunoBridge::discover() const { return discover_; }

bool SunoBridge::discoverLoading() const { return discoverLoading_; }

bool SunoBridge::discoverHasMore() const { return discoverHasMore_; }

bool SunoBridge::discoverLoaded() const { return discoverLoaded_; }

QString SunoBridge::discoverError() const { return discoverError_; }

QVariantList SunoBridge::notifications() const { return notifications_; }

int SunoBridge::unreadCount() const { return unreadCount_; }

bool SunoBridge::notificationsLoading() const { return notificationsLoading_; }

QString SunoBridge::notificationsError() const { return notificationsError_; }

QVariantList SunoBridge::playlists() const { return playlists_; }

bool SunoBridge::playlistsLoading() const
{
    return playlistService_ && playlistService_->isLoading();
}

QString SunoBridge::playlistsError() const { return playlistsError_; }

QVariantList SunoBridge::playlistClips() const { return playlistClips_; }

QString SunoBridge::openPlaylistId() const { return currentPlaylistId_; }

QString SunoBridge::openPlaylistName() const { return currentPlaylistName_; }

bool SunoBridge::playlistHasMore() const { return playlistHasMore_; }

void SunoBridge::setFilterText(const QString& filter) {
    if (filterText_ == filter) return;
    filterText_ = filter;
    updateFilteredClips();
    emit filterTextChanged();
}

void SunoBridge::generate(const QString& prompt, const QString& tags, bool instrumental,
                          const QString& model) {
    submitGeneration(prompt, tags, {}, instrumental, model, {});
}

void SunoBridge::submitGeneration(const QString& prompt, const QString& tags,
                                  const QString& title, bool instrumental,
                                  const QString& model, const QString& captchaToken) {
    submitGenerationFull(prompt, tags, title, {}, instrumental, model, captchaToken);
}

void SunoBridge::submitGenerationFull(const QString& prompt, const QString& tags,
                                      const QString& title, const QString& negativeTags,
                                      bool instrumental, const QString& model,
                                      const QString& captchaToken) {
    ensureGenerationService();
    if (!generationService_) {
        setErrorMessage(QStringLiteral("Generation is unavailable in this build."));
        return;
    }
    pendingPrompt_ = prompt;
    pendingTags_ = tags;
    pendingTitle_ = title.isEmpty() ? prompt.left(60) : title;
    pendingNegativeTags_ = negativeTags;
    pendingModel_ = model;
    pendingInstrumental_ = instrumental;
    pendingCaptchaToken_ = captchaToken;
    setGenerationError({});
    // Always preflight: `required` decides whether the submit may carry no token
    // and it changes between sessions.
    generationService_->checkCaptcha();
}

void SunoBridge::uploadAudio(const QString& localFilePath) {
    ensureAudioUploadService();
    if (!audioUploadService_) {
        setErrorMessage(QStringLiteral("Audio upload is unavailable."));
        return;
    }
    audioUploadService_->start(localFilePath);
}

void SunoBridge::refreshLibrary(int page) {
    if (s_controller) {
        setErrorMessage({});
        setStatusMessage(QStringLiteral("Refreshing library"));
        loading_ = true;
        emit loadingChanged();
        startLoadingWatchdog();
        s_controller->refreshLibrary(page);
    }
}

void SunoBridge::requestNextLibraryPage() {
    if (!s_controller || loading_) {
        return;
    }
    auto* lm = s_controller->libraryManager();
    if (!lm->hasMorePages()) {
        return;
    }
    setErrorMessage({});
    loading_ = true;
    emit loadingChanged();
    startLoadingWatchdog();
    lm->requestNextPage();
}

void SunoBridge::searchLibrary(const QString& searchText) {
    searchDebounceText_ = searchText;
    searchDebounce_.start();
}

void SunoBridge::playClip(const QString& clipId) {
    if (downloads_) {
        downloads_->playClip(clipId);
    }
}

void SunoBridge::downloadClip(const QString& clipId) {
    if (downloads_) {
        downloads_->downloadClip(clipId);
    }
}

void SunoBridge::downloadClips(const QStringList& clipIds) {
    if (downloads_) {
        downloads_->downloadClips(clipIds);
    }
}

int SunoBridge::credits() const {
    if (!s_controller || !s_controller->accountManager()) return 0;
    const auto& billing = s_controller->accountManager()->billing();
    return billing ? static_cast<int>(billing->credits) : 0;
}

bool SunoBridge::billingPastDue() const {
    if (!s_controller || !s_controller->accountManager()) return false;
    const auto& billing = s_controller->accountManager()->billing();
    return billing ? billing->is_past_due : false;
}

QString SunoBridge::planName() const {
    if (!s_controller || !s_controller->accountManager()) return {};
    const auto& billing = s_controller->accountManager()->billing();
    return billing ? QString::fromStdString(billing->plan.name) : QString();
}

QString SunoBridge::userName() const {
    if (!s_controller || !s_controller->accountManager()) return {};
    const auto& user = s_controller->accountManager()->user();
    if (!user) return {};
    return QString::fromStdString(!user->display_name.empty() ? user->display_name
                                                              : user->username);
}

void SunoBridge::sendChatMessage(const QString& message, const QString& workspaceId) {
    Q_UNUSED(message)
    Q_UNUSED(workspaceId)
    setErrorMessage(QStringLiteral(
            "B-Side Chat is unavailable because its endpoints are not capture-backed."));
}

void SunoBridge::fetchChatHistory() {
    setErrorMessage(QStringLiteral(
            "B-Side Chat is unavailable because its endpoints are not capture-backed."));
}

void SunoBridge::onLibraryUpdated() {
    if (!s_controller) return;

    allClips_.clear();
    const auto& clips = s_controller->clips();
    for (const auto& clip : clips) {
        QVariantMap map;
        map["id"] = QString::fromStdString(clip.id);
        map["title"] = QString::fromStdString(clip.title);
        map["status"] = QString::fromStdString(clip.status);
        map["image_url"] =
                vc::suno::ClipParser::selectImageUrl(QString::fromStdString(clip.image_large_url),
                                                     QString::fromStdString(clip.image_url))
                        .value_or(QString());
        map["model_name"] = QString::fromStdString(clip.model_name);
        map["major_model_version"] = QString::fromStdString(clip.major_model_version);
        // Visibility as the feed reports it, so a toggle seeds from fact.
        map["is_public"] = clip.is_public;
        map["created_at"] = QString::fromStdString(clip.created_at);
        map["play_count"] = static_cast<int>(clip.play_count);
        map["duration"] = QString::fromStdString(clip.metadata.duration);
        map["has_media"] =
                vc::suno::SunoDownloader::selectDownloadUrl(clip, CONFIG.suno().downloadFormat)
                        .has_value();

        QVariantMap meta;
        meta["tags"] = QString::fromStdString(clip.metadata.tags);
        meta["prompt"] = QString::fromStdString(clip.metadata.prompt);
        meta["lyrics"] = QString::fromStdString(clip.metadata.lyrics);
        map["metadata"] = meta;

        allClips_.append(map);
    }

    if (auto* lm = s_controller->libraryManager()) {
        const bool hadMore = hasMorePages_;
        hasMorePages_ = lm->hasMorePages();
        if (hadMore != hasMorePages_) {
            emit hasMorePagesChanged();
        }
        const int prevPage = currentPage_;
        currentPage_ = lm->currentPage();
        if (prevPage != currentPage_) {
            emit currentPageChanged();
        }
    }

    updateFilteredClips();
    // Keep the spinner up while auto-pagination is still fetching; loading clears
    // only when the library manager reports exhaustion.
    if (!hasMorePages_) {
        loading_ = false;
        emit loadingChanged();
        stopLoadingWatchdog();
    } else {
        // More pages: keep loading true and renew the watchdog for the next
        // auto-page (rate-limited ~1 Hz).
        if (!loading_) {
            loading_ = true;
            emit loadingChanged();
        }
        startLoadingWatchdog();
    }
    emit authenticationChanged();
}

bool SunoBridge::isAuthenticated() const {
    return s_controller && s_client &&
           s_client->authState() == vc::suno::auth::AuthState::ActiveValid;
}

QString SunoBridge::googleLoginState() const {
    if (isAuthenticated()) {
        return QStringLiteral("authenticated");
    }
    if (!s_controller || !s_controller->authCoordinator()) {
        return QStringLiteral("signedOut");
    }
    return s_controller->authCoordinator()->googleLoginState();
}

QString SunoBridge::googleLoginError() const {
    if (!s_controller) return {};
    if (auto* coordinator = s_controller->authCoordinator()) {
        const QString coordinatorError = coordinator->googleLoginError();
        if (!coordinatorError.isEmpty()) {
            return coordinatorError;
        }
    }
    return QString::fromLatin1(
            vc::suno::auth::authFailureMessage(s_controller->authFailureKind()));
}

QString SunoBridge::authFailureKind() const {
    if (!s_controller) return QStringLiteral("none");
    return QString::fromLatin1(
            vc::suno::auth::authFailureKindId(s_controller->authFailureKind()));
}

bool SunoBridge::googleLoginAvailable() const {
    return s_controller && s_controller->authCoordinator() &&
           s_controller->authCoordinator()->googleLoginAvailable();
}

void SunoBridge::beginGoogleSignIn() {
    // T0181: opens the system browser (Clerk owns the redirect_uri), so there is
    // nothing to wait for here; the credential returns through the paste field.
    if (!s_controller) return;
    if (auto* coordinator = s_controller->authCoordinator()) {
        QString safeError;
        if (!coordinator->beginGoogleSignIn(&safeError)) {
            emit googleLoginErrorChanged();
        }
    }
}

void SunoBridge::importSessionFromBrowser() {
    // T0199: collects the credential the browser half already holds. QML-invokable
    // because reading browser Safe Storage prompts macOS for consent — that
    // prompt is the feature, not friction to automate away.
    if (!s_controller) return;
    if (auto* coordinator = s_controller->authCoordinator()) {
        QString safeError;
        if (!coordinator->importSessionFromBrowser(&safeError)) {
            emit googleLoginErrorChanged();
        }
    }
}

QString SunoBridge::sunoMcpSignInState() const { return sunoMcpSignInState_; }

QString SunoBridge::sunoMcpSignInError() const { return sunoMcpSignInError_; }

void SunoBridge::beginSunoMcpSignIn()
{
    // T0356(a): Suno's own OAuth 2.0 server, the lane api.suno.com/mcp advertises.
    // Unlike beginGoogleSignIn() above, this registers a loopback client and catches
    // the code itself. The resulting token is for the MCP resource, not the
    // studio-api bearer, so it lives under its own key; whether it can replace
    // `__session` is still T0356(b).
    if (!s_client) {
        return;
    }

    if (!sunoMcpSignIn_) {
        using Loopback = vc::suno::auth::SunoOAuthLoopback;
        sunoMcpSignIn_ = std::make_unique<Loopback>(s_client->networkManager(), this);

        connect(sunoMcpSignIn_.get(), &Loopback::authorizationUrlReady, this,
                [this](const QUrl&) {
                    sunoMcpSignInState_ = QStringLiteral("waiting");
                    sunoMcpSignInError_.clear();
                    emit sunoMcpSignInChanged();
                });
        connect(sunoMcpSignIn_.get(), &Loopback::authorized, this,
                [this](const Loopback::TokenSet& tokens) {
                    // Own key. Log presence and lifetime only, never the token.
                    QJsonObject payload;
                    payload.insert(QStringLiteral("access_token"), tokens.accessToken);
                    payload.insert(QStringLiteral("refresh_token"), tokens.refreshToken);
                    payload.insert(QStringLiteral("token_type"), tokens.tokenType);
                    payload.insert(QStringLiteral("scope"), tokens.scope);
                    payload.insert(QStringLiteral("expires_in"), tokens.expiresInSeconds);
                    payload.insert(QStringLiteral("obtained_at"),
                                   QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
                    vc::suno::auth::CredentialStore store;
                    const auto stored = store.store(
                            QStringLiteral("suno/mcp"),
                            QString::fromUtf8(QJsonDocument(payload).toJson(
                                    QJsonDocument::Compact)));
                    if (!stored.isOk()) {
                        sunoMcpSignInState_ = QStringLiteral("idle");
                        sunoMcpSignInError_ = QStringLiteral(
                                "Signed in, but the token could not be saved to the "
                                "credential store.");
                        LOG_WARN("SunoBridge: MCP token store failed");
                        emit sunoMcpSignInChanged();
                        return;
                    }
                    sunoMcpSignInState_ = QStringLiteral("authorized");
                    sunoMcpSignInError_.clear();
                    LOG_INFO("SunoBridge: Suno MCP sign-in complete (token stored)");
                    emit sunoMcpSignInChanged();
                });
        connect(sunoMcpSignIn_.get(), &Loopback::failed, this,
                [this](const QString& safeError) {
                    sunoMcpSignInState_ = QStringLiteral("idle");
                    sunoMcpSignInError_ = safeError;
                    emit sunoMcpSignInChanged();
                });
    }

    sunoMcpSignInError_.clear();
    QString safeError;
    if (!sunoMcpSignIn_->begin(&safeError)) {
        sunoMcpSignInState_ = QStringLiteral("idle");
        sunoMcpSignInError_ = safeError;
    } else {
        sunoMcpSignInState_ = QStringLiteral("starting");
    }
    emit sunoMcpSignInChanged();
}

void SunoBridge::cancelGoogleSignIn() {
    // Companion to importSessionFromBrowser(): the "Finish in your browser" page
    // stays up until abandoned. Pure state reset — nothing is running.
    if (!s_controller) return;
    if (auto* coordinator = s_controller->authCoordinator()) {
        coordinator->cancelGoogleSignIn();
    }
}

void SunoBridge::signOutSuno() {
    // LOCAL ONLY: no capture-proven remote Suno logout endpoint exists.
    // This clears local credentials and stops local refresh work only.
    if (s_controller) {
        if (auto* coordinator = s_controller->authCoordinator()) {
            coordinator->signOutSuno();
        }
    }
    // Dropped alongside notification state, for the same reason `FeatureFlags`
    // resets its map there: the old service holds a pointer into a
    // SunoAccountManager that is about to be replaced.
    if (mutations_) {
        mutations_->detach();
    }
}

void SunoBridge::refreshAccount() {
    if (s_controller) {
        s_controller->refreshAccount();
    }
}

void SunoBridge::refreshDiscover() {
    ensureExploreService();
    if (exploreService_) {
        exploreService_->refresh();
    }
}

void SunoBridge::loadMoreDiscover() {
    if (exploreService_) {
        setDiscoverError({});
        exploreService_->loadMore();
    }
}

void SunoBridge::refreshNotifications() {
    ensureNotificationService();
    if (notificationService_) {
        notificationService_->refresh();
    }
}

void SunoBridge::markAllNotificationsRead() {
    if (notificationService_) {
        notificationService_->markAllRead();
    }
}

void SunoBridge::onAuthenticationFailed(const QString& reason) {
    setErrorMessage(reason);
    clearLoading();
    emit authenticationFailed(reason);
}

void SunoBridge::clearLoading() {
    if (!loading_) {
        stopLoadingWatchdog();
        return;
    }
    loading_ = false;
    emit loadingChanged();
    stopLoadingWatchdog();
    emit authenticationChanged();
}

void SunoBridge::onLibraryFetchFailed(const QString& reason) {
    if (!reason.isEmpty()) {
        setErrorMessage(reason);
    }
    const bool hadMore = hasMorePages_;
    hasMorePages_ = false;
    if (hadMore) emit hasMorePagesChanged();
    if (loading_) {
        loading_ = false;
        emit loadingChanged();
    }
    stopLoadingWatchdog();
    emit authenticationChanged();
    // Keep clips as-is so empty-state can distinguish auth vs. truly empty.
}

void SunoBridge::onDiscoverReset() {
    discover_.clear();
    emit discoverChanged();
    if (discoverLoaded_) {
        discoverLoaded_ = false;
        emit discoverLoadedChanged();
    }
    setDiscoverError({});
}

void SunoBridge::onDiscoverPageReady() {
    if (!exploreService_) {
        return;
    }
    QVariantList feeds;
    const auto& sourceFeeds = exploreService_->feeds();
    feeds.reserve(sourceFeeds.size());
    for (const auto& feed : sourceFeeds) {
        QVariantList clips;
        clips.reserve(feed.clips.size());
        for (const auto& clip : feed.clips) {
            clips.push_back(toDiscoverClip(clip));
        }
        QVariantMap entry;
        entry[QStringLiteral("id")] = feed.id;
        entry[QStringLiteral("label")] = feed.label;
        entry[QStringLiteral("clips")] = clips;
        feeds.push_back(entry);
    }
    discover_ = feeds;
    emit discoverChanged();
    if (!discoverLoaded_) {
        discoverLoaded_ = true;
        emit discoverLoadedChanged();
    }
    setDiscoverError({});
}

void SunoBridge::onDiscoverLoadingChanged() {
    const bool loading = exploreService_ && exploreService_->isLoading();
    if (discoverLoading_ == loading) {
        return;
    }
    discoverLoading_ = loading;
    emit discoverLoadingChanged();
}

void SunoBridge::onDiscoverHasMoreChanged() {
    const bool hasMore = exploreService_ && exploreService_->hasMore();
    if (discoverHasMore_ == hasMore) {
        return;
    }
    discoverHasMore_ = hasMore;
    emit discoverHasMoreChanged();
}

void SunoBridge::onDiscoverFailed(const QString& reason) { setDiscoverError(reason); }

void SunoBridge::onNotificationsChanged() {
    if (!notificationService_) {
        return;
    }
    QVariantList values;
    values.reserve(notificationService_->notifications().size());
    for (const auto& notification : notificationService_->notifications()) {
        values.push_back(toNotificationVariant(notification));
    }
    notifications_ = values;
    emit notificationsChanged();
}

void SunoBridge::onUnreadCountChanged() {
    const int count = notificationService_ ? notificationService_->unreadCount() : 0;
    if (unreadCount_ == count) {
        return;
    }
    unreadCount_ = count;
    emit unreadCountChanged();
}

void SunoBridge::onNotificationsLoadingChanged() {
    const bool loading = notificationService_ && notificationService_->isLoading();
    if (notificationsLoading_ == loading) {
        return;
    }
    notificationsLoading_ = loading;
    emit notificationsLoadingChanged();
}

void SunoBridge::onNotificationsErrorChanged(const QString& reason) {
    setNotificationsError(reason);
}

void SunoBridge::onNotificationSettled(
        const vc::suno::SunoNotificationService::NotificationResult& result)
{
    // Only the three QML-safe fields cross over: never the HTTP status.
    QVariantMap settle;
    settle[QStringLiteral("verb")] = QString::fromLatin1(vc::suno::toString(result.verb));
    settle[QStringLiteral("outcome")] =
            QString::fromLatin1(vc::suno::toString(result.outcome));
    settle[QStringLiteral("reason")] = result.reason;
    if (lastSettle_ == settle) {
        return;
    }
    lastSettle_ = settle;
    emit lastSettleChanged();
}

QString SunoBridge::settleMessage() const
{
    // Fixed sentences only: the service's reason (a server sentence) and the verb
    // name are never rendered.
    if (lastSettle_.isEmpty()) {
        return {};
    }
    const QString outcome = lastSettle_.value(QStringLiteral("outcome")).toString();
    if (outcome.isEmpty() || outcome == QStringLiteral("accepted")) {
        return {};
    }
    const QString verb = lastSettle_.value(QStringLiteral("verb")).toString();
    if (verb == QStringLiteral("mark-all-read")) {
        return QStringLiteral("Couldn't mark notifications as read. Please try again.");
    }
    if (verb == QStringLiteral("clear-badge")) {
        return QStringLiteral("Couldn't clear the notification badge. Please try again.");
    }
    if (verb == QStringLiteral("refresh")) {
        return QStringLiteral("Couldn't load notifications. Please try again.");
    }
    return QStringLiteral("Notifications couldn't be updated. Please try again.");
}

void SunoBridge::updateModelCatalog() {
    QVariantList catalog;
    if (s_controller && s_controller->accountManager()) {
        // `preferredModels()` reads `/api/billing/info/`, not `/api/session/`:
        // session `models` is an empty array in every capture, while billing carries
        // the real catalogue and the account's own entitlement.
        catalog = toQVariantModels(s_controller->accountManager()->preferredModels());
    }
    if (modelCatalog_ == catalog) {
        return;
    }
    modelCatalog_ = catalog;
    emit modelsChanged();
}

void SunoBridge::setStatusMessage(const QString& message) {
    if (statusMessage_ == message) {
        return;
    }
    statusMessage_ = message;
    emit statusMessageChanged();
}

void SunoBridge::setErrorMessage(const QString& message) {
    if (errorMessage_ == message) {
        return;
    }
    errorMessage_ = message;
    emit errorMessageChanged();
}

void SunoBridge::ensureAudioUploadService() {
    if (audioUploadService_ || !s_client) {
        return;
    }
    audioUploadService_ =
            new vc::suno::SunoAudioUploadService(s_client, s_client->networkManager(), this);
    connect(audioUploadService_, &vc::suno::SunoAudioUploadService::stateChanged, this,
            &SunoBridge::audioUploadChanged);
    connect(audioUploadService_, &vc::suno::SunoAudioUploadService::progressChanged, this,
            &SunoBridge::audioUploadChanged);
    connect(audioUploadService_, &vc::suno::SunoAudioUploadService::statusChanged, this,
            &SunoBridge::audioUploadChanged);
    connect(audioUploadService_, &vc::suno::SunoAudioUploadService::errorChanged, this,
            &SunoBridge::audioUploadChanged);
}

void SunoBridge::destroyAudioUploadService() {
    if (audioUploadService_) {
        disconnect(audioUploadService_, nullptr, this, nullptr);
        delete audioUploadService_;
        audioUploadService_ = nullptr;
        emit audioUploadChanged();
    }
}

void SunoBridge::ensureExploreService() {
    if (exploreService_ || !s_client) {
        return;
    }
    exploreService_ = new vc::suno::SunoExploreService(s_client, this);
    connect(exploreService_, &vc::suno::SunoExploreService::reset, this,
            &SunoBridge::onDiscoverReset);
    connect(exploreService_, &vc::suno::SunoExploreService::pageReady, this,
            &SunoBridge::onDiscoverPageReady);
    connect(exploreService_, &vc::suno::SunoExploreService::loadingChanged, this,
            &SunoBridge::onDiscoverLoadingChanged);
    connect(exploreService_, &vc::suno::SunoExploreService::hasMoreChanged, this,
            &SunoBridge::onDiscoverHasMoreChanged);
    connect(exploreService_, &vc::suno::SunoExploreService::failed, this,
            &SunoBridge::onDiscoverFailed);
}

void SunoBridge::destroyExploreService() {
    if (exploreService_) {
        disconnect(exploreService_, nullptr, this, nullptr);
        delete exploreService_;
        exploreService_ = nullptr;
    }
    if (!discover_.isEmpty()) {
        discover_.clear();
        emit discoverChanged();
    }
    if (discoverLoaded_) {
        discoverLoaded_ = false;
        emit discoverLoadedChanged();
    }
    if (discoverHasMore_) {
        discoverHasMore_ = false;
        emit discoverHasMoreChanged();
    }
    if (discoverLoading_) {
        discoverLoading_ = false;
        emit discoverLoadingChanged();
    }
    setDiscoverError({});
}

void SunoBridge::setDiscoverError(const QString& message) {
    if (discoverError_ == message) {
        return;
    }
    discoverError_ = message;
    emit discoverErrorChanged();
}

void SunoBridge::ensureNotificationService() {
    if (notificationService_ || !s_client) {
        return;
    }
    notificationService_ = new vc::suno::SunoNotificationService(s_client, this);
    connect(notificationService_, &vc::suno::SunoNotificationService::notificationsChanged, this,
            &SunoBridge::onNotificationsChanged);
    connect(notificationService_, &vc::suno::SunoNotificationService::unreadCountChanged, this,
            &SunoBridge::onUnreadCountChanged);
    connect(notificationService_, &vc::suno::SunoNotificationService::loadingChanged, this,
            &SunoBridge::onNotificationsLoadingChanged);
    connect(notificationService_, &vc::suno::SunoNotificationService::errorChanged, this,
            &SunoBridge::onNotificationsErrorChanged);
    connect(notificationService_, &vc::suno::SunoNotificationService::notificationSettled, this,
            &SunoBridge::onNotificationSettled);
}

void SunoBridge::destroyNotificationService() {
    if (notificationService_) {
        disconnect(notificationService_, nullptr, this, nullptr);
        delete notificationService_;
        notificationService_ = nullptr;
    }
    if (!notifications_.isEmpty()) {
        notifications_.clear();
        emit notificationsChanged();
    }
    if (unreadCount_ != 0) {
        unreadCount_ = 0;
        emit unreadCountChanged();
    }
    if (notificationsLoading_) {
        notificationsLoading_ = false;
        emit notificationsLoadingChanged();
    }
    if (!lastSettle_.isEmpty()) {
        lastSettle_.clear();
        emit lastSettleChanged();
    }
    setNotificationsError({});
}

void SunoBridge::setNotificationsError(const QString& message) {
    if (notificationsError_ == message) {
        return;
    }
    notificationsError_ = message;
    emit notificationsErrorChanged();
}

QString SunoBridge::clipTitle(const QString& clipId) const {
    for (const auto& clipValue : allClips_) {
        const auto clip = clipValue.toMap();
        if (clip.value(QStringLiteral("id")).toString() == clipId) {
            const QString title = clip.value(QStringLiteral("title")).toString();
            return title.isEmpty() ? QStringLiteral("clip") : title;
        }
    }
    return QStringLiteral("clip");
}

void SunoBridge::startLoadingWatchdog() {
    if (loadingWatchdog_.isActive()) loadingWatchdog_.stop();
    loadingWatchdog_.start();
}

void SunoBridge::stopLoadingWatchdog() {
    if (loadingWatchdog_.isActive()) loadingWatchdog_.stop();
}

void SunoBridge::updateFilteredClips() {
    if (filterText_.isEmpty()) {
        clips_ = allClips_;
    } else {
        clips_.clear();
        const QString filter = filterText_.toLower();
        for (const auto& clipVar : allClips_) {
            const QVariantMap clip = clipVar.toMap();
            const QVariantMap metadata = clip.value(QStringLiteral("metadata")).toMap();
            const QString title = clip.value(QStringLiteral("title")).toString().toLower();
            const QString tags = metadata.value(QStringLiteral("tags")).toString().toLower();
            const QString prompt = metadata.value(QStringLiteral("prompt")).toString().toLower();

            if (title.contains(filter) || tags.contains(filter) || prompt.contains(filter)) {
                clips_.append(clip);
            }
        }
    }
    emit clipsChanged();
}

// ═══════════════════════════════════════════════════════════════════════════
// Library & playlist mutations
//
// Thin forwarders: `SunoLibraryMutations` builds every body from master §5.9, so
// it is the single owner of the wire format and this file cannot drift from it.
//
// This layer adds only: service lifetime (torn down on sign-out), routing a settled
// result to the clip or playlist signal, and a sentence where nothing is attached.
// It does NOT assemble JSON, validate never-captured enum members, or write the DB.
//
// ── The mutation surface ──
// `SunoMutationsSection` owns the service and the routing; these getters read
// through it so the QML names and meanings are unchanged.

bool SunoBridge::mutationsAvailable() const {
    return mutations_ && mutations_->available();
}

QString SunoBridge::mutationsUnavailableReason() const {
    if (!mutations_) {
        return QStringLiteral("Library changes need a signed-in Suno account.");
    }
    return mutations_->unavailableReason();
}

bool SunoBridge::mutationsBusy() const { return mutations_ && mutations_->busy(); }

// ── The invokables ──
// Plain forwards to the section: names, arguments and QML behaviour unchanged.

void SunoBridge::setClipVisibility(const QString& clipId, const bool isPublic) {
    if (mutations_) {
        mutations_->setClipVisibility(clipId, isPublic);
    }
}

void SunoBridge::setClipRemixPermission(const QString& clipId, const bool canRemix) {
    if (mutations_) {
        mutations_->setClipRemixPermission(clipId, canRemix);
    }
}

void SunoBridge::setClipShowRemixes(const QString& clipId, const bool showRemix) {
    if (mutations_) {
        mutations_->setClipShowRemixes(clipId, showRemix);
    }
}

void SunoBridge::setClipFeedback(const QString& clipId, const QString& reason) {
    if (mutations_) {
        mutations_->setClipFeedback(clipId, reason);
    }
}

void SunoBridge::shareClip(const QString& clipId, const QString& contentType) {
    if (mutations_) {
        mutations_->shareClip(clipId, contentType);
    }
}

void SunoBridge::setPlaylistMetadata(const QString& playlistId, const QString& name,
                                     const QString& description) {
    if (mutations_) {
        mutations_->setPlaylistMetadata(playlistId, name, description);
    }
}

void SunoBridge::updatePlaylistClips(const QString& playlistId, const QString& updateType,
                                     const QVariantMap& metadata) {
    // The member mapping and the refusal for an unmapped string live in the
    // section, beside the service that consumes the enum.
    if (mutations_) {
        mutations_->updatePlaylistClips(playlistId, updateType, metadata);
    }
}

void SunoBridge::addClipsToPlaylist(const QString& playlistId, const QStringList& clipIds) {
    if (mutations_) {
        mutations_->addClipsToPlaylist(playlistId, clipIds);
    }
}

void SunoBridge::removeClipsFromPlaylist(const QString& playlistId, const QStringList& clipIds) {
    if (mutations_) {
        mutations_->removeClipsFromPlaylist(playlistId, clipIds);
    }
}

void SunoBridge::reorderPlaylistTracks(const QString& playlistId, const QVariantList& positions) {
    if (mutations_) {
        mutations_->reorderPlaylistTracks(playlistId, positions);
    }
}

void SunoBridge::setPlaylistCoverImage(const QString& playlistId, const QString& imageId) {
    if (mutations_) {
        mutations_->setPlaylistCoverImage(playlistId, imageId);
    }
}

void SunoBridge::setClipTrashed(const QStringList& clipIds, const bool trashed) {
    if (mutations_) {
        mutations_->setClipTrashed(clipIds, trashed);
    }
}

void SunoBridge::setPlaylistTrashed(const QString& playlistId, const bool trashed) {
    if (mutations_) {
        mutations_->setPlaylistTrashed(playlistId, trashed);
    }
}


// ── Playlists (read side) ─────────────────────────────────────────────────────

namespace {

QVariantMap toPlaylistVariant(const vc::suno::SunoPlaylistService::Summary& playlist) {
    QVariantMap result;
    result[QStringLiteral("id")] = playlist.id;
    result[QStringLiteral("name")] = playlist.name;
    result[QStringLiteral("description")] = playlist.description;
    result[QStringLiteral("image_url")] = playlist.imageUrl;
    result[QStringLiteral("user_display_name")] = playlist.userDisplayName;
    result[QStringLiteral("user_handle")] = playlist.userHandle;
    result[QStringLiteral("num_total_results")] = playlist.numTotalResults;
    result[QStringLiteral("song_count")] = playlist.songCount;
    result[QStringLiteral("total_duration")] = static_cast<qlonglong>(playlist.totalDuration);
    result[QStringLiteral("is_owned")] = playlist.isOwned;
    result[QStringLiteral("is_public")] = playlist.isPublic;
    return result;
}

} // namespace

void SunoBridge::ensurePlaylistService() {
    if (playlistService_ || !s_client) {
        return;
    }
    // Parented to the bridge: one per process, replaced only with the client,
    // whose auth signals it connects to.
    playlistService_ = new vc::suno::SunoPlaylistService(s_client, this);
    connect(playlistService_, &vc::suno::SunoPlaylistService::playlistsReset,
            this, &SunoBridge::onPlaylistsReset);
    connect(playlistService_, &vc::suno::SunoPlaylistService::playlistsReady,
            this, &SunoBridge::onPlaylistsReady);
    connect(playlistService_, &vc::suno::SunoPlaylistService::playlistReset,
            this, &SunoBridge::onPlaylistReset);
    connect(playlistService_, &vc::suno::SunoPlaylistService::playlistPageReady,
            this, &SunoBridge::onPlaylistPageReady);
    connect(playlistService_, &vc::suno::SunoPlaylistService::loadingChanged,
            this, &SunoBridge::onPlaylistLoadingChanged);
    connect(playlistService_, &vc::suno::SunoPlaylistService::failed,
            this, &SunoBridge::onPlaylistFailed);
}

void SunoBridge::destroyPlaylistService() {
    delete playlistService_;
    playlistService_ = nullptr;
    delete generationService_;
    generationService_ = nullptr;
    delete clipDetailService_;
    clipDetailService_ = nullptr;
}

void SunoBridge::ensureClipDetailService() {
    if (clipDetailService_ || !s_client) {
        return;
    }
    clipDetailService_ = new vc::suno::SunoClipDetailService(s_client, this);
    connect(clipDetailService_, &vc::suno::SunoClipDetailService::detailChanged,
            this, &SunoBridge::onClipDetailChanged);
    connect(clipDetailService_, &vc::suno::SunoClipDetailService::failed,
            this, [this](const QString& message) {
                // Silent by design: a failed supplemental read is not an error the
                // user has to read, and the sheet already shows the clip.
                LOG_DEBUG("SunoBridge: clip detail unavailable: {}", message.toStdString());
            });
}

void SunoBridge::destroyClipDetailService() {
    delete clipDetailService_;
    clipDetailService_ = nullptr;
}

QVariantMap SunoBridge::clipDetail() const { return clipDetail_; }

void SunoBridge::loadClipDetail(const QString& clipId) {
    ensureClipDetailService();
    if (!clipDetailService_) {
        return;
    }
    clipDetail_ = QVariantMap{};
    emit clipDetailChanged();
    clipDetailService_->load(clipId);
}

void SunoBridge::onClipDetailChanged() {
    if (!clipDetailService_) {
        return;
    }
    const auto& detail = clipDetailService_->detail();
    QVariantMap map;
    map[QStringLiteral("clip_id")] = detail.clipId;
    map[QStringLiteral("remix_count")] = detail.remixCount;
    map[QStringLiteral("total_comments")] = detail.totalComments;

    QVariantList sources;
    for (const auto& source : detail.sources) {
        QVariantMap row = toDiscoverClip(source.clip);
        row[QStringLiteral("relationship")] = source.relationship;
        sources.push_back(row);
    }
    map[QStringLiteral("sources")] = sources;

    // `roots` asks the same question from the other side: what the clip IS.
    // An empty `attribution_type` is not "original", so do not render one.
    QVariantList roots;
    for (const auto& clip : detail.roots.clips) {
        roots.push_back(toDiscoverClip(clip));
    }
    map[QStringLiteral("roots")] = roots;
    map[QStringLiteral("attribution_type")] = detail.roots.attributionType;

    QVariantList comments;
    const int shown = std::min<int>(static_cast<int>(detail.comments.size()), 5);
    for (int index = 0; index < shown; ++index) {
        const auto& comment = detail.comments.at(index);
        QVariantMap row;
        row[QStringLiteral("author")] = comment.author;
        row[QStringLiteral("text")] = comment.text;
        row[QStringLiteral("likes")] = comment.likeCount;
        comments.push_back(row);
    }
    map[QStringLiteral("comments")] = comments;

    QVariantList similar;
    for (const auto& clip : detail.similar) {
        similar.push_back(toDiscoverClip(clip));
    }
    map[QStringLiteral("similar")] = similar;

    clipDetail_ = std::move(map);
    emit clipDetailChanged();
}

void SunoBridge::ensureGenerationService() {
    if (generationService_ || !s_client) {
        return;
    }
    generationService_ = new vc::suno::SunoGenerationService(s_client, this);
    connect(generationService_, &vc::suno::SunoGenerationService::preflightReady,
            this, [this] {
                if (!generationService_ || generationService_->preflight().required) {
                    return;
                }
                generationService_->submit({pendingPrompt_, pendingTags_, pendingTitle_,
                                            pendingNegativeTags_, pendingModel_,
                                            pendingInstrumental_, pendingCaptchaToken_,
                                            generationService_->preflight().captchaVersion});
            });
    connect(generationService_, &vc::suno::SunoGenerationService::captchaRequired,
            this, [this](int) {
                if (generationCaptchaRequired_) {
                    return;
                }
                generationCaptchaRequired_ = true;
                emit generationCaptchaRequiredChanged();
            });
    connect(generationService_, &vc::suno::SunoGenerationService::stateChanged,
            this, &SunoBridge::generationStateChanged);
    connect(generationService_, &vc::suno::SunoGenerationService::clipsSubmitted,
            this, [this] {
                setStatusMessage(QStringLiteral("Suno accepted the song; rendering."));
            });
    connect(generationService_, &vc::suno::SunoGenerationService::completed,
            this, [this] {
                QVariantList rows;
                for (const auto& clip : generationService_->clips()) {
                    rows.push_back(toDiscoverClip(clip));
                }
                setStatusMessage(QStringLiteral("Song ready."));
                emit generationClipsReady(rows);
            });
    connect(generationService_, &vc::suno::SunoGenerationService::failed,
            this, &SunoBridge::setGenerationError);
}

void SunoBridge::destroyGenerationService() {
    delete generationService_;
    generationService_ = nullptr;
    delete clipDetailService_;
    clipDetailService_ = nullptr;
}

QString SunoBridge::generationState() const {
    if (!generationService_) {
        return QStringLiteral("idle");
    }
    switch (generationService_->state()) {
    case vc::suno::SunoGenerationService::State::Idle:
        return QStringLiteral("idle");
    case vc::suno::SunoGenerationService::State::CheckingCaptcha:
        return QStringLiteral("preflight");
    case vc::suno::SunoGenerationService::State::NeedsCaptcha:
        return QStringLiteral("captcha");
    case vc::suno::SunoGenerationService::State::Submitting:
        return QStringLiteral("submitting");
    case vc::suno::SunoGenerationService::State::Polling:
        return QStringLiteral("rendering");
    case vc::suno::SunoGenerationService::State::Completed:
        return QStringLiteral("ready");
    case vc::suno::SunoGenerationService::State::Failed:
        return QStringLiteral("failed");
    }
    return QStringLiteral("idle");
}

QString SunoBridge::generationError() const { return generationError_; }

bool SunoBridge::generationCaptchaRequired() const { return generationCaptchaRequired_; }

void SunoBridge::setGenerationError(const QString& message) {
    if (generationError_ == message) {
        return;
    }
    generationError_ = message;
    emit generationErrorChanged();
    if (!message.isEmpty()) {
        setErrorMessage(message);
    }
}

void SunoBridge::refreshPlaylists() {
    ensurePlaylistService();
    if (!playlistService_) {
        return;
    }
    setPlaylistsError({});
    playlistService_->refresh();
}

void SunoBridge::openPlaylist(const QString& playlistId) {
    ensurePlaylistService();
    if (!playlistService_ || playlistId.isEmpty()) {
        return;
    }
    setPlaylistsError({});
    playlistService_->openPlaylist(playlistId);
}

void SunoBridge::requestNextPlaylistPage() {
    if (playlistService_) {
        setPlaylistsError({});
        playlistService_->loadMore();
    }
}

void SunoBridge::closePlaylist() {
    const bool hadId = !currentPlaylistId_.isEmpty();
    currentPlaylistId_.clear();
    currentPlaylistName_.clear();
    if (!playlistClips_.isEmpty()) {
        playlistClips_.clear();
        emit playlistClipsChanged();
    }
    if (playlistHasMore_) {
        playlistHasMore_ = false;
        emit playlistHasMoreChanged();
    }
    if (hadId) {
        emit playlistChanged();
    }
}

void SunoBridge::onPlaylistsReset() {
    if (playlists_.isEmpty()) {
        return;
    }
    playlists_.clear();
    emit playlistsChanged();
}

void SunoBridge::onPlaylistsReady() {
    if (!playlistService_) {
        return;
    }
    QVariantList rows;
    const auto& summaries = playlistService_->playlists();
    rows.reserve(summaries.size());
    for (const auto& summary : summaries) {
        rows.push_back(toPlaylistVariant(summary));
    }
    playlists_ = std::move(rows);
    emit playlistsChanged();
}

void SunoBridge::onPlaylistReset() {
    rememberPlaylistClips();
    playlistClips_.clear();
    currentPlaylistId_.clear();
    currentPlaylistName_.clear();
    if (!playlistService_) {
        emit playlistClipsChanged();
        emit playlistChanged();
        return;
    }
    const auto& playlist = playlistService_->currentPlaylist();
    currentPlaylistId_ = playlist.id;
    currentPlaylistName_ = playlist.name;
    for (const auto& clip : playlistService_->clips()) {
        playlistClips_.push_back(toDiscoverClip(clip));
    }
    emit playlistClipsChanged();
    emit playlistChanged();
    onPlaylistPageTail();
}

void SunoBridge::onPlaylistPageReady() {
    if (!playlistService_) {
        return;
    }
    rememberPlaylistClips();
    // Appends only what is new: the service accumulates, so its clip count is the
    // total and the rows already copied are the prefix.
    const auto& all = playlistService_->clips();
    for (qsizetype index = playlistClips_.size(); index < all.size(); ++index) {
        playlistClips_.push_back(toDiscoverClip(all.at(index)));
    }
    emit playlistClipsChanged();
    onPlaylistPageTail();
}

void SunoBridge::rememberPlaylistClips() {
    if (!s_controller || !playlistService_) {
        return;
    }
    // A playlist clip the library never paged in must still resolve for the play
    // gesture, which looks it up by id.
    const auto& clips = playlistService_->clips();
    s_controller->rememberClips(std::vector<vc::suno::SunoClip>(clips.begin(), clips.end()));
}

void SunoBridge::onPlaylistPageTail() {
    const bool hasMore = playlistService_ && playlistService_->hasMore();
    if (hasMore != playlistHasMore_) {
        playlistHasMore_ = hasMore;
        emit playlistHasMoreChanged();
    }
}

void SunoBridge::onPlaylistLoadingChanged() {
    emit playlistsLoadingChanged();
}

void SunoBridge::onPlaylistFailed(const QString& message) {
    setPlaylistsError(message);
    emit playlistsLoadingChanged();
}

void SunoBridge::setPlaylistsError(const QString& message) {
    if (playlistsError_ == message) {
        return;
    }
    playlistsError_ = message;
    emit playlistsErrorChanged();
}

// ── Mutation forwards added with the browse surfaces ─────────────────────────

void SunoBridge::setClipReaction(const QString& clipId, const QString& reaction) {
    if (mutations_) {
        mutations_->setClipReaction(clipId, reaction);
    }
}

void SunoBridge::createPlaylist(const QString& name, const QString& description) {
    if (mutations_) {
        mutations_->createPlaylist(name, description);
    }
}

// ── Browse surfaces ──────────────────────────────────────────────────────────
// Each service is built once per signed-in client and dropped with it. Rows are
// the server's own objects converted verbatim; no field is invented here.

namespace {

QVariantMap toPersonaVariant(const vc::suno::SunoPersonaService::Persona& persona) {
    QVariantMap row = jsonToVariantMap(persona.raw);
    row[QStringLiteral("id")] = persona.id;
    row[QStringLiteral("name")] = persona.name;
    return row;
}

QVariantMap toStemVariant(const vc::suno::SunoStemService& stem) {
    const auto& submit = stem.submitState();
    const auto& poll = stem.pollState();
    QVariantMap row;
    row[QStringLiteral("processed_clip_id")] = submit.processedClipId;
    // The poll answer is the newer state; the submit answer stands until it arrives.
    row[QStringLiteral("status")] =
            poll.statusText.isEmpty() ? submit.statusText : poll.statusText;
    row[QStringLiteral("vocal_audio_url")] = poll.vocalAudioUrl;
    return row;
}

QVariantMap toCoverArtImageVariant(const vc::suno::SunoCoverArtService::Image& image) {
    QVariantMap row;
    if (image.isEmpty()) {
        return row;
    }
    row[QStringLiteral("image_url")] = image.imageUrl;
    row[QStringLiteral("image_s3_id")] = image.imageS3Id;
    row[QStringLiteral("upload_id")] = image.uploadId;
    return row;
}

} // namespace

void SunoBridge::ensureBrowseServices() {
    if (albumsService_ || !s_client) {
        return;
    }
    albumsService_ = new vc::suno::SunoAlbumsService(s_client, this);
    connect(albumsService_, &vc::suno::SunoAlbumsService::sectionChanged, this,
            &SunoBridge::onAlbumsChanged);
    connect(albumsService_, &vc::suno::SunoAlbumsService::failed, this,
            &SunoBridge::onAlbumsChanged);

    hooksService_ = new vc::suno::SunoHooksService(s_client, this);
    connect(hooksService_, &vc::suno::SunoHooksService::sectionChanged, this,
            &SunoBridge::onHooksChanged);
    connect(hooksService_, &vc::suno::SunoHooksService::failed, this,
            &SunoBridge::onHooksChanged);

    personaService_ = new vc::suno::SunoPersonaService(s_client, this);
    connect(personaService_, &vc::suno::SunoPersonaService::changed, this,
            &SunoBridge::onPersonasChanged);
    connect(personaService_, &vc::suno::SunoPersonaService::failed, this,
            &SunoBridge::onPersonasChanged);

    stemService_ = new vc::suno::SunoStemService(s_client, this);
    connect(stemService_, &vc::suno::SunoStemService::changed, this,
            &SunoBridge::onStemChanged);
    connect(stemService_, &vc::suno::SunoStemService::failed, this,
            &SunoBridge::onStemChanged);

    searchService_ = new vc::suno::SunoSearchService(s_client, this);
    connect(searchService_, &vc::suno::SunoSearchService::changed, this,
            &SunoBridge::onSearchChanged);
    connect(searchService_, &vc::suno::SunoSearchService::failed, this,
            &SunoBridge::onSearchChanged);

    preferencesService_ = new vc::suno::SunoPreferencesService(s_client, this);
    connect(preferencesService_, &vc::suno::SunoPreferencesService::sectionChanged, this,
            &SunoBridge::onListenChanged);
    connect(preferencesService_, &vc::suno::SunoPreferencesService::failed, this,
            &SunoBridge::onListenChanged);

    freeReadsService_ = new vc::suno::SunoFreeReadsService(s_client, this);
    connect(freeReadsService_, &vc::suno::SunoFreeReadsService::changed, this,
            &SunoBridge::onFreeReadsChanged);
    connect(freeReadsService_, &vc::suno::SunoFreeReadsService::failed, this,
            &SunoBridge::onFreeReadsChanged);

    coverArtService_ = new vc::suno::SunoCoverArtService(s_client, this);
    connect(coverArtService_, &vc::suno::SunoCoverArtService::imageChanged, this,
            &SunoBridge::onCoverArtChanged);
    connect(coverArtService_, &vc::suno::SunoCoverArtService::failed, this,
            &SunoBridge::onCoverArtChanged);
}

void SunoBridge::destroyBrowseServices() {
    delete albumsService_;
    albumsService_ = nullptr;
    delete hooksService_;
    hooksService_ = nullptr;
    delete personaService_;
    personaService_ = nullptr;
    delete stemService_;
    stemService_ = nullptr;
    delete searchService_;
    searchService_ = nullptr;
    delete preferencesService_;
    preferencesService_ = nullptr;
    delete freeReadsService_;
    freeReadsService_ = nullptr;
    delete coverArtService_;
    coverArtService_ = nullptr;

    albums_.clear();
    albumsError_.clear();
    userHooks_.clear();
    likedHooks_.clear();
    suggestedHooks_.clear();
    hooksError_.clear();
    personas_.clear();
    personasError_.clear();
    stemState_.clear();
    stemError_.clear();
    searchResults_.clear();
    searchSuggestions_.clear();
    searchFeedTitle_.clear();
    searchError_.clear();
    listenSummary_.clear();
    challengeProgress_.clear();
    listenError_.clear();
    coverArtSuggestions_.clear();
    coverArtImage_.clear();
    coverArtError_.clear();
    emit albumsChanged();
    emit hooksChanged();
    emit personasChanged();
    emit stemChanged();
    emit searchChanged();
    emit listenChanged();
    emit coverArtChanged();
}

bool SunoBridge::albumsLoading() const { return albumsService_ && albumsService_->isLoading(); }

bool SunoBridge::hooksLoading() const { return hooksService_ && hooksService_->isLoading(); }

bool SunoBridge::personasLoading() const { return personaService_ && personaService_->isLoading(); }

bool SunoBridge::personaCreating() const { return personaService_ && personaService_->isCreating(); }

bool SunoBridge::stemBusy() const {
    return stemService_ && (stemService_->isSubmitting() || stemService_->isPolling());
}

bool SunoBridge::searchLoading() const { return searchService_ && searchService_->isLoading(); }

bool SunoBridge::listenLoading() const {
    return (preferencesService_ && preferencesService_->isLoading())
            || (freeReadsService_ && freeReadsService_->isLoading());
}

bool SunoBridge::coverArtBusy() const { return coverArtService_ && coverArtService_->isLoading(); }

void SunoBridge::onAlbumsChanged() {
    if (albumsService_) {
        albums_ = jsonObjectsToVariantList(albumsService_->albums());
        albumsError_ = albumsService_->failureReason();
    }
    emit albumsChanged();
}

void SunoBridge::onHooksChanged() {
    if (hooksService_) {
        userHooks_ = jsonObjectsToVariantList(hooksService_->userHooks());
        likedHooks_ = jsonObjectsToVariantList(hooksService_->likedHooks());
        suggestedHooks_ = jsonObjectsToVariantList(hooksService_->suggestedClips());
        hooksError_ = hooksService_->failureReason();
    }
    emit hooksChanged();
}

void SunoBridge::onPersonasChanged() {
    if (personaService_) {
        QVariantList rows;
        rows.reserve(personaService_->records().size());
        for (const auto& persona : personaService_->records()) {
            rows.push_back(toPersonaVariant(persona));
        }
        personas_ = std::move(rows);
        personasError_ = personaService_->failureReason();
    }
    emit personasChanged();
}

void SunoBridge::onStemChanged() {
    if (stemService_) {
        stemState_ = toStemVariant(*stemService_);
        stemError_ = stemService_->failureReason();
    }
    emit stemChanged();
}

void SunoBridge::onSearchChanged() {
    if (searchService_) {
        const auto& state = searchService_->state();
        searchResults_ = jsonArrayToVariantList(state.searchItems);
        // The suggest feed's inner shape was not captured; its `items` array is
        // read when present and nothing is invented when it is not.
        searchSuggestions_ =
                jsonArrayToVariantList(state.suggestionFeed.value(QStringLiteral("items")).toArray());
        searchFeedTitle_ = state.searchFeedTitle;
        searchError_ = state.failureReason;
    }
    emit searchChanged();
}

void SunoBridge::onListenChanged() {
    if (preferencesService_) {
        listenSummary_ = jsonToVariantMap(preferencesService_->summary());
        listenError_ = preferencesService_->failureReason();
    }
    emit listenChanged();
}

void SunoBridge::onFreeReadsChanged() {
    if (freeReadsService_) {
        const auto& state = freeReadsService_->state();
        challengeProgress_ = jsonToVariantMap(state.challengeProgress);
        QVariantList suggestions;
        suggestions.reserve(state.coverArtSuggestions.size());
        for (const auto& suggestion : state.coverArtSuggestions) {
            QVariantMap row;
            row[QStringLiteral("slug")] = suggestion.slug;
            row[QStringLiteral("label")] = jsonToVariantMap(suggestion.label);
            row[QStringLiteral("prompt")] = jsonToVariantMap(suggestion.prompt);
            suggestions.push_back(row);
        }
        coverArtSuggestions_ = std::move(suggestions);
    }
    emit listenChanged();
    emit coverArtChanged();
}

void SunoBridge::onCoverArtChanged() {
    if (coverArtService_) {
        coverArtImage_ = toCoverArtImageVariant(coverArtService_->image());
        coverArtError_ = coverArtService_->failureReason();
    }
    emit coverArtChanged();
}

void SunoBridge::refreshAlbums() {
    ensureBrowseServices();
    if (albumsService_) {
        albumsService_->loadAlbums();
    }
}

void SunoBridge::refreshHooks() {
    ensureBrowseServices();
    if (hooksService_) {
        hooksService_->loadUserHooks();
        hooksService_->loadLiked();
        hooksService_->loadSuggested();
    }
}

void SunoBridge::refreshPersonas() {
    ensureBrowseServices();
    if (personaService_) {
        personaService_->loadList();
    }
}

void SunoBridge::createPersona(const QString& rootClipId, const QString& voxAudioId,
                               const QString& name, const QString& description, const bool isPublic,
                               const double vocalStartS, const double vocalEndS,
                               const QString& styles, const QStringList& clips) {
    ensureBrowseServices();
    if (!personaService_) {
        return;
    }
    vc::suno::SunoPersonaService::CreatePersonaParams params;
    params.rootClipId = rootClipId;
    params.voxAudioId = voxAudioId;
    params.name = name;
    params.description = description;
    params.isPublic = isPublic;
    params.vocalStartS = vocalStartS;
    params.vocalEndS = vocalEndS;
    params.userInputStyles = styles;
    params.clips = clips;
    personaService_->createPersona(params);
}

void SunoBridge::submitStem(const QString& clipId, const double vocalStartS,
                            const double vocalEndS) {
    ensureBrowseServices();
    if (stemService_) {
        stemService_->submit(clipId, vocalStartS, vocalEndS);
    }
}

void SunoBridge::pollStem(const QString& processedClipId) {
    ensureBrowseServices();
    if (stemService_) {
        stemService_->poll(processedClipId);
    }
}

void SunoBridge::omniSearch(const QString& term, const QString& completionMethod) {
    ensureBrowseServices();
    if (searchService_) {
        searchService_->search(term, completionMethod);
    }
}

void SunoBridge::suggestSearch(const QString& term) {
    ensureBrowseServices();
    if (searchService_) {
        // The captured request shape names these sizes; values are the UI's preset.
        searchService_->suggest(term, 5, 10);
    }
}

void SunoBridge::refreshListenCredits() {
    ensureBrowseServices();
    if (preferencesService_) {
        preferencesService_->loadSummary();
        preferencesService_->loadTasks();
        preferencesService_->loadRewards();
        preferencesService_->loadStats();
        preferencesService_->loadProfile();
        preferencesService_->loadLeaderboard();
    }
    if (freeReadsService_) {
        freeReadsService_->fetchChallengeProgress();
    }
}

void SunoBridge::refreshCoverArtSuggestions() {
    ensureBrowseServices();
    if (freeReadsService_) {
        freeReadsService_->fetchCoverArtSuggestions();
    }
}

void SunoBridge::generateCoverArt(const QString& prompt) {
    ensureBrowseServices();
    if (coverArtService_) {
        coverArtService_->generate(prompt);
    }
}

} // namespace qml_bridge
