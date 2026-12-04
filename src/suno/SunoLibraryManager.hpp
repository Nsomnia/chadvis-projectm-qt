/*
 * ChadVis - ProjectM 4.0 Qt Frontend
 * Copyright (c) 2026 Nsomnia
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#pragma once

#include <QObject>
#include <QElapsedTimer>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "suno/SunoClient.hpp"
#include "suno/SunoDatabase.hpp"
#include "util/Result.hpp"

namespace vc::suno {

class SunoLibraryManager : public QObject {
    Q_OBJECT

public:
    explicit SunoLibraryManager(SunoClient* client, SunoDatabase& db, QObject* parent = nullptr);
    ~SunoLibraryManager() override;

    void refreshLibrary(int page = 1);
    /// Fetch the next feed page using the held cursor; no-op when the page reports
    /// exhaustion or a fetch is in flight. After a mid-sync failure this retries the
    /// failed page from the held cursor instead of restarting at page one (T0334).
    void requestNextPage();
    /// Server-side library search (T0366), the one opt-in remote entry point. A
    /// non-empty term rides as `filters.searchText` on every fetch; a term change
    /// discards the accumulation and starts a NEW feed (null cursor) rather than
    /// appending, and an in-flight page issued under the old term is discarded on
    /// arrival. The QML-side filter still applies on top.
    void setSearchText(const QString& searchText);
    const QString& searchText() const { return searchText_; }
    void syncDatabase(bool forceAuth);

    // Accessors
    const std::vector<SunoClip>& accumulatedClips() const { return accumulatedClips_; }
    void clearAccumulatedClips() { accumulatedClips_.clear(); }
    bool hasMorePages() const { return hasMorePages_; }
    int currentPage() const { return pagesLoaded_; }

signals:
    void statusMessage(const std::string& message);
    void libraryUpdated(const std::vector<SunoClip>& clips);
    void clipUpdated(const std::string& clipId);
    void authenticationRequired();
    void hasMorePagesChanged();
    void libraryFetchFailed(const QString& reason);
    /// One sync attempt ended, and whether it ended COMPLETELY (T0167).
    ///
    /// `libraryUpdated` fires per page with the accumulated list, so a sync that
    /// dies mid-way leaves the UI holding a partial library indistinguishable from
    /// a finished one. This fires once per attempt on every exit path: `complete`
    /// only when the feed said the cursor was exhausted, false for a transport
    /// failure or unparseable page, with `reason` naming which.
    ///
    /// No `expectedTotal`: the captured /api/feed/v3 contract has none
    /// (clips, has_more, next_cursor), and an invented total that agrees with a
    /// truncated sync is the lie this signal exists to stop. `elapsedMs` and the
    /// page count are the only honest measurements available.
    void librarySyncSettled(bool complete, int pagesFetched, int clipCount,
                            qint64 elapsedMs, const QString& reason);

private:
    SunoClient* client_;
    SunoDatabase& db_;

    /// Per the vc::Signal contract: signals keep no lifetime link to subscribers, so
    /// these are disconnected in the destructor - otherwise a SunoClient outliving
    /// this manager emits into a freed `this`.
    std::size_t libraryFetchedConnectionId_{0};
    std::size_t errorOccurredConnectionId_{0};

    std::vector<SunoClip> accumulatedClips_;
    bool isSyncing_ = false;
    bool credentialRefreshPending_ = false;
    int pendingPage_ = 1;
    int pagesLoaded_ = 0; ///< Feed pages pulled this sync session
    bool hasMorePages_ = false;
    /// Active server-side search term; empty means the unfiltered feed (T0366).
    QString searchText_;
    /// Bumped on every term change, so a page issued under a previous term is
    /// recognised as stale and discarded (T0366).
    quint64 searchGeneration_ = 0;
    /// Generation of the in-flight page, and whether one is in flight.
    quint64 fetchGeneration_ = 0;
    bool fetchInFlight_ = false;
    /// A term changed mid-sync: start the new feed from page one once the in-flight
    /// page settles. Only set while a sync is live, so the auto-page timer never
    /// pages the old cursor under a new term.
    bool pendingSearchRestart_ = false;
    /// One verdict per refresh attempt (T0167): reset when an attempt starts, set by
    /// settleSync, so a page tripping two failure channels reports once.
    bool syncSettled_ = true;
    /// When the current sync started; invalid means none is or was in flight.
    QElapsedTimer syncClock_;
    /// Disconnected in the destructor like the ids above.
    std::size_t libraryPageFailedConnectionId_{0};

    void onCredentialsRestored();
    void onLibraryFetched(const std::vector<SunoClip>& clips);
    /// Start searchText_'s feed from page one through the credential-gated path;
    /// callers reset the accumulation first.
    void beginFreshSearchFeed();
    /// The single exit from a sync attempt (T0167): exhausted, transport failure,
    /// unparseable page or lost session all land here, so completeness is reported
    /// exactly once. A mid-sync failure does not end the session - pagesLoaded_ and
    /// the held cursor survive and requestNextPage() resumes from the failed page.
    void settleSync(bool complete, const QString& reason);
};

} // namespace vc::suno
