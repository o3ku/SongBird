#include "services/SubscriptionUpdateService.h"

#include <utility>

#include <QCoreApplication>
#include <QDebug>
#include <QDateTime>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSet>
#include <QSaveFile>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <QUuid>

#include "common/LocalInboundPorts.h"
#include "common/UserAgent.h"
#include "services/ServiceTimeouts.h"
#include "services/SubscriptionService.h"
#include "services/SubscriptionUpdateFailureSummary.h"
#include "services/SubscriptionUpdateOrder.h"
#include "subscription/ShareUrlParser.h"
#include "subscription/SubscriptionContentParser.h"
#include "subscription/SubscriptionImportTextParser.h"

namespace {
constexpr int kSubscriptionDownloadTimeoutMs = ServiceTimeouts::kDefaultNetworkTimeoutMs;
constexpr int kCancellationPollIntervalMs = ServiceTimeouts::kCancellationPollIntervalMs;
// A subscription document is a list of node links; 10 MiB is orders of magnitude above any
// legitimate one, and a server that streams past it is either broken or hostile. The reply
// is aborted at this size, never buffered whole.
constexpr qint64 kMaxSubscriptionBodyBytes = 10 * 1024 * 1024;
const QString kLoopbackAddress = QStringLiteral("127.0.0.1");


// Deletes a finished (or abandoned) reply on the calling thread.
//
// download() runs on a fresh worker thread per subscription update. A
// deleteLater() posted there is dropped when the thread exits without spinning
// its event loop again, and the reply -- header buffer, connection-cache entry
// and body -- is retained. The guarded-delete shape the outbound probe services
// already use.
void disposeReply(QNetworkReply* reply)
{
    if (reply == nullptr) {
        return;
    }
    QObject::disconnect(reply, nullptr, nullptr, nullptr);
    if (!reply->isFinished()) {
        reply->abort();
    }
    delete reply;
}
// Filename-safe form of the subscription identity for the raw backup: Windows-invalid
// characters collapse to '_', the id suffix keeps two subscriptions whose remarks
// collide from overwriting each other's archive.
QString buildRawBackupFileName(const SubItem& item)
{
    static const QString kInvalidChars = QStringLiteral("<>:\"/\\|?*");
    QString cleaned;
    for (const QChar ch : item.remarks) {
        if (kInvalidChars.contains(ch) || ch.unicode() < 0x20) {
            cleaned += QLatin1Char('_');
        } else {
            cleaned += ch;
        }
    }
    cleaned = cleaned.left(64).trimmed();
    while (cleaned.endsWith(QLatin1Char('.'))) {
        cleaned.chop(1);
    }
    if (cleaned.isEmpty()) {
        cleaned = item.id;
    }
    return QStringLiteral("%1_%2.raw").arg(cleaned, item.id.left(8));
}

// Best-effort archive of the payload exactly as received. A write failure is logged
// and swallowed: archiving must never fail an update that otherwise succeeded, which
// is also why this runs after the download loop but before parsing -- an unparseable
// payload is the one a user is most likely to want the original bytes of.
//
// The same pass retires orphaned archives. A raw file is named from the subscription's remarks
// and id, so renaming or deleting a subscription leaves its old file behind forever; keeping
// only the names the current config can still produce bounds the directory to the live
// subscription set. liveNames is computed once per update from the config the caller holds.
void writeRawSubscriptionBackup(
    const QString& directoryPath,
    const SubItem& item,
    const QString& content,
    const QSet<QString>& liveNames)
{
    QDir directory(directoryPath);
    if (!directory.exists() && !QDir().mkpath(directoryPath)) {
        qWarning() << "SubscriptionUpdateService: cannot create raw backup directory" << directoryPath;
        return;
    }

    const QString fileName = buildRawBackupFileName(item);
    QSaveFile file(directory.filePath(fileName));
    if (!file.open(QIODevice::WriteOnly)) {
        qWarning() << "SubscriptionUpdateService: cannot open raw backup file" << file.fileName();
        return;
    }
    file.write(content.toUtf8());
    if (!file.commit()) {
        qWarning() << "SubscriptionUpdateService: failed to commit raw backup file" << file.fileName();
        return;
    }

    const QFileInfoList archives = directory.entryInfoList(
        QStringList{QStringLiteral("*.raw")}, QDir::Files | QDir::NoDotAndDotDot);
    for (const QFileInfo& archive : archives) {
        if (!liveNames.contains(archive.fileName())) {
            QFile::remove(archive.absoluteFilePath());
        }
    }
}

// Every raw archive the current config would produce. A disabled or url-less subscription
// keeps its archive: it may be re-enabled with the same identity, and the bytes are still
// the last thing that URL answered.
QSet<QString> rawBackupLiveNames(const Config& config)
{
    QSet<QString> names;
    for (const SubItem& item : config.collection().subscriptions) {
        names.insert(buildRawBackupFileName(item));
    }
    return names;
}

bool currentThreadInterruptionRequested()
{
    QThread* const currentThread = QThread::currentThread();
    return currentThread != nullptr && currentThread->isInterruptionRequested();
}

// Surfaces nodes the parser had to drop, so a shrinking server count is
// traceable instead of silent.
QString appendSkippedSummary(const QString& message, const SubscriptionParseReport& report)
{
    return report.hasSkippedNodes()
        ? QStringLiteral("%1 (%2)").arg(message, report.skippedSummary())
        : message;
}

// Providers sometimes repeat the same node many times, and a hostile or
// broken payload can carry a hundred thousand entries into the UI, the
// config file and every speed test. Dedupe on the key the refresh path
// uses to re-attach indexIds (serverReuseKey) plus the remarks, keeping
// the first occurrence, so a deduped list still reuses the same ids it
// would have without dedupe. The remarks belong in the dedupe key but
// not in serverReuseKey itself: providers publish label nodes --
// remaining traffic, expiry date -- that share one endpoint and
// credentials and differ only in remarks, and collapsing those deletes
// the labels the user reads (issue #29), while a label that changes on
// every refresh must not change the node's identity. The cap truncates
// after dedupe.
constexpr int kMaxSubscriptionServers = 10000;

struct DedupeOutcome {
    int duplicatesRemoved = 0;
    int truncated = 0;
};

DedupeOutcome dedupeAndCapServers(QList<VmessItem>& servers)
{
    DedupeOutcome outcome;
    QSet<QString> seenKeys;
    seenKeys.reserve(servers.size());
    QList<VmessItem> unique;
    unique.reserve(qMin(servers.size(), kMaxSubscriptionServers));
    for (VmessItem& server : servers) {
        if (unique.size() >= kMaxSubscriptionServers) {
            ++outcome.truncated;
            continue;
        }
        const QString key = SubscriptionService::serverReuseKey(server)
            + QLatin1Char('|') + server.remarks.trimmed();
        if (seenKeys.contains(key)) {
            ++outcome.duplicatesRemoved;
            continue;
        }
        seenKeys.insert(key);
        unique.append(std::move(server));
    }
    servers = std::move(unique);
    if (outcome.duplicatesRemoved > 0 || outcome.truncated > 0) {
        qWarning() << "SubscriptionUpdateService: removed" << outcome.duplicatesRemoved
                   << "duplicate server(s), truncated" << outcome.truncated
                   << "over the" << kMaxSubscriptionServers << "server cap";
    }
    return outcome;
}

QString appendDedupeNote(const QString& message, const DedupeOutcome& outcome)
{
    QStringList notes;
    if (outcome.duplicatesRemoved > 0) {
        notes.append(QCoreApplication::translate(
            "SubscriptionUpdateService", "%1 duplicate(s) removed")
            .arg(outcome.duplicatesRemoved));
    }
    if (outcome.truncated > 0) {
        notes.append(QCoreApplication::translate(
            "SubscriptionUpdateService", "%1 over the %2-server limit dropped")
            .arg(outcome.truncated)
            .arg(kMaxSubscriptionServers));
    }
    return notes.isEmpty()
        ? message
        : QStringLiteral("%1 (%2)").arg(message, notes.join(QStringLiteral(", ")));
}

// When nothing could be parsed at all, the skipped summary and the per-pass notes
// are the only clue as to why, so attach them to the failure instead of discarding
// them. The summary leads, because it is the answer to the question the user actually
// asks ("the airport is broken" and "these protocols are unsupported" need different
// next steps); the notes are the trail behind it.
//
// The trail goes on its own line, and the skip list stays in front of it. Two
// callers put the summary on the reason line themselves -- appendSkippedSummary()
// on success, and this function on failure -- so the split is what keeps the
// server panel, which shows only the first line, reading the reason and the
// protocols rather than a paragraph of `pass N clash count=0`.
QString appendParseNotes(const QString& message, const SubscriptionParseReport& report)
{
    QString detail = message;
    // A document the reader recognised but could not read names its own reason, and
    // it belongs on the first line with the failure: it is the answer, not a detail
    // for the trail behind it.
    if (!report.parseError.isEmpty()) {
        detail = QStringLiteral("%1 %2").arg(detail, report.parseError);
    }
    if (report.hasSkippedNodes()) {
        detail = QStringLiteral("%1 %2").arg(detail, report.skippedSummary());
    }
    return report.notes.isEmpty()
        ? detail
        : QStringLiteral("%1\n%2").arg(detail, report.notes.join(QStringLiteral(" | ")));
}

// The fail-streak answers one question: has this URL been unreachable? Only a
// transport failure is evidence for it. A subscription that downloads fine and then
// fails to parse is reachable and permanently unparseable -- retrying returns the
// same bytes -- so counting it would mark a working subscription unstable.
void recordDownloadFailure(Config& config, const SubItem& item)
{
    for (SubItem& sub : config.collection().subscriptions) {
        if (sub.id == item.id) {
            sub.failStreak = item.failStreak + 1;
            break;
        }
    }
}

void clearFailureStreak(Config& config, const SubItem& item)
{
    if (item.failStreak == 0) {
        return;
    }
    for (SubItem& sub : config.collection().subscriptions) {
        if (sub.id == item.id) {
            sub.failStreak = 0;
            break;
        }
    }
}

// Back-off intervals between retry attempts (index 0 = after first failure).
// Each value is in milliseconds. The final attempt has no trailing wait.
constexpr int kRetryIntervalMs[] = {300, 800};
constexpr int kMaxDownloadAttempts = 3;

// Blocks the calling thread for the given number of milliseconds while remaining
// responsive to shutdown interruption. Returns false if interrupted.
bool interruptibleSleep(int ms)
{
    constexpr int kSliceMs = 50;
    int remaining = ms;
    while (remaining > 0) {
        if (currentThreadInterruptionRequested()) {
            return false;
        }
        QThread::msleep(static_cast<unsigned long>(qMin(remaining, kSliceMs)));
        remaining -= kSliceMs;
    }
    return !currentThreadInterruptionRequested();
}

} // namespace

SubscriptionUpdateService::SubscriptionUpdateService(
    IConfigRepository& repository,
    SubscriptionService& subscriptionService,
    QNetworkAccessManager& networkAccessManager)
    : repository_(repository)
    , subscriptionService_(subscriptionService)
    , networkAccessManager_(networkAccessManager)
{
}


void SubscriptionUpdateService::setRawBackupDirectory(const QString& directoryPath)
{
    rawBackupDirectory_ = directoryPath;
}

void SubscriptionUpdateService::setCancellationReasonProvider(CancellationReasonProvider provider)
{
    cancellationReasonProvider_ = std::move(provider);
}

SubscriptionUpdateService::CancellationReason SubscriptionUpdateService::cancellationReason() const
{
    return cancellationReasonProvider_ ? cancellationReasonProvider_() : CancellationReason::None;
}

bool SubscriptionUpdateService::cancellationRequested() const
{
    return cancellationReason() != CancellationReason::None
        || QThread::currentThread()->isInterruptionRequested();
}

OperationResult SubscriptionUpdateService::importCancelledResult() const
{
    switch (cancellationReason()) {
    case CancellationReason::User:
        return OperationResult::cancel(QCoreApplication::translate(
            "SubscriptionUpdateService", "Subscription import cancelled by user."));
    case CancellationReason::Startup:
        return OperationResult::cancel(QCoreApplication::translate(
            "SubscriptionUpdateService", "Subscription import cancelled to start the proxy."));
    case CancellationReason::Shutdown:
        return OperationResult::cancel(QCoreApplication::translate(
            "SubscriptionUpdateService", "Subscription import cancelled by shutdown."));
    case CancellationReason::None:
    default:
        return OperationResult::cancel(QCoreApplication::translate(
            "SubscriptionUpdateService", "Subscription import cancelled."));
    }
}

OperationResult SubscriptionUpdateService::cancelledResult(const QString& displayName) const
{
    switch (cancellationReason()) {
    case CancellationReason::User:
        return OperationResult::cancel(QCoreApplication::translate(
            "SubscriptionUpdateService", "%1 update cancelled by user.").arg(displayName));
    case CancellationReason::Startup:
        return OperationResult::cancel(QCoreApplication::translate(
            "SubscriptionUpdateService", "%1 update cancelled to start the proxy.").arg(displayName));
    case CancellationReason::Shutdown:
        return OperationResult::cancel(QCoreApplication::translate(
            "SubscriptionUpdateService", "%1 update cancelled by shutdown.").arg(displayName));
    case CancellationReason::None:
    default:
        return OperationResult::cancel(QCoreApplication::translate(
            "SubscriptionUpdateService", "%1 update cancelled.").arg(displayName));
    }
}

OperationResult SubscriptionUpdateService::downloadCancelledResult() const
{
    switch (cancellationReason()) {
    case CancellationReason::User:
        return OperationResult::cancel(QCoreApplication::translate(
            "SubscriptionUpdateService", "Subscription download cancelled by user."));
    case CancellationReason::Startup:
        return OperationResult::cancel(QCoreApplication::translate(
            "SubscriptionUpdateService", "Subscription download cancelled to start the proxy."));
    case CancellationReason::Shutdown:
        return OperationResult::cancel(QCoreApplication::translate(
            "SubscriptionUpdateService", "Subscription download cancelled by shutdown."));
    case CancellationReason::None:
    default:
        return OperationResult::cancel(QCoreApplication::translate(
            "SubscriptionUpdateService", "Subscription download cancelled."));
    }
}

QString SubscriptionUpdateService::batchCancelledLine() const
{
    switch (cancellationReason()) {
    case CancellationReason::User:
        return QCoreApplication::translate(
            "SubscriptionUpdateService", "Subscription update cancelled by user.");
    case CancellationReason::Startup:
        return QCoreApplication::translate(
            "SubscriptionUpdateService", "Subscription update cancelled to start the proxy.");
    case CancellationReason::Shutdown:
        return QCoreApplication::translate(
            "SubscriptionUpdateService", "Subscription update cancelled by shutdown.");
    case CancellationReason::None:
    default:
        return QCoreApplication::translate(
            "SubscriptionUpdateService", "Subscription update cancelled.");
    }
}

OperationResult SubscriptionUpdateService::updateAll(Config& config, bool useProxy)
{
    QList<SubItem> items;
    for (const SubItem& item : config.collection().subscriptions) {
        if (!item.enabled || item.url.trimmed().isEmpty()) {
            continue;
        }
        items.append(item);
    }

    if (items.isEmpty()) {
        return OperationResult::ok(QCoreApplication::translate("SubscriptionUpdateService", "No enabled subscriptions needed updating."));
    }

    return updateInternal(config, items, useProxy);
}

OperationResult SubscriptionUpdateService::updateByIds(Config& config, const QStringList& subscriptionIds, bool useProxy)
{
    QStringList normalizedIds;
    for (const QString& id : subscriptionIds) {
        const QString trimmed = id.trimmed();
        if (!trimmed.isEmpty() && !normalizedIds.contains(trimmed)) {
            normalizedIds.append(trimmed);
        }
    }

    if (normalizedIds.isEmpty()) {
        return OperationResult::fail(QCoreApplication::translate("SubscriptionUpdateService", "No subscriptions were selected for updating."));
    }

    QList<SubItem> items;
    for (const SubItem& item : config.collection().subscriptions) {
        if (normalizedIds.contains(item.id)) {
            items.append(item);
        }
    }

    if (items.isEmpty()) {
        return OperationResult::fail(QCoreApplication::translate("SubscriptionUpdateService", "The selected subscriptions could not be found."));
    }

    return updateInternal(config, items, useProxy);
}

OperationResult SubscriptionUpdateService::updateAllWithProgress(
    Config& config,
    bool useProxy,
    const ProgressCallback& progressCallback)
{
    QList<SubItem> items;
    for (const SubItem& item : config.collection().subscriptions) {
        if (!item.enabled || item.url.trimmed().isEmpty()) {
            continue;
        }
        items.append(item);
    }

    if (items.isEmpty()) {
        return OperationResult::ok(QCoreApplication::translate("SubscriptionUpdateService", "No enabled subscriptions needed updating."));
    }

    return updateInternal(config, items, useProxy, progressCallback);
}

OperationResult SubscriptionUpdateService::importFromText(Config& config, const QString& text)
{
    if (cancellationRequested()) {
        return importCancelledResult();
    }

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(text);
    QList<VmessItem> servers = report.items;
    if (servers.isEmpty()) {
        servers = ShareUrlParser::parseMany(text);
    }

    if (servers.isEmpty()) {
        // The skipped types are why, when every node was a protocol this build does
        // not support; appendParseNotes() leads with them, on the line above the trail.
        return OperationResult::fail(appendParseNotes(
            QCoreApplication::translate("SubscriptionUpdateService", "No supported share URL or subscription payload was detected."),
            report));
    }

    // The commit point: cancelling during the parse above must not import
    // anyway and report success. Nothing has touched the config yet.
    if (cancellationRequested()) {
        return importCancelledResult();
    }

    const DedupeOutcome dedupeOutcome = dedupeAndCapServers(servers);
    for (VmessItem& item : servers) {
        item.indexId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        config.collection().servers.append(item);
    }

    if (config.currentIndexId.isEmpty() && !config.collection().servers.isEmpty()) {
        config.currentIndexId = config.collection().servers.constFirst().indexId;
    }

    if (!repository_.save(config)) {
        return repository_.saveFailureResult(QCoreApplication::translate("SubscriptionUpdateService", "Failed to save imported servers."));
    }

    return OperationResult::ok(appendDedupeNote(
        appendSkippedSummary(QCoreApplication::translate("SubscriptionUpdateService", "Imported %1 server(s) from text input.").arg(servers.size()), report),
        dedupeOutcome));
}

OperationResult SubscriptionUpdateService::updateInternal(
    Config& config,
    const QList<SubItem>& items,
    bool useProxy,
    const ProgressCallback& progressCallback)
{
    int updatedCount = 0;
    int importedCount = 0;
    QStringList successLines;
    QStringList failureLines;
    // Which subscription each failure line belongs to. The line itself is prose for the log
    // panel -- it leads with the display name, which two subscriptions can share -- so the UI
    // that needs "why did *this* one fail" is handed the id instead of parsing it back out.
    QList<OperationResult::SubjectFailure> subjectFailures;
    int completedCount = 0;
    bool cancelled = false;

    // Walk the batch in an order that spreads subscriptions sharing a host apart and defers the ones
    // that keep failing. The loop itself stays serial -- config is shared mutable state and
    // parallelising it would be a much larger change -- but the order still decides how the servers
    // see the traffic, which is what the grouping is for.
    const QList<SubItem> orderedItems = SubscriptionUpdateOrder::orderForUpdate(items);

    for (const SubItem& item : orderedItems) {
        // Honor cooperative cancellation (user, proxy startup, or shutdown)
        // between subscriptions. Per-request polling bounds the in-flight
        // call below; this stops scheduling new ones. Subscriptions already
        // updated in this batch were saved one at a time by
        // replaceSubscriptionServers(), so stopping here keeps those partial
        // results without leaving a half-replaced subscription behind.
        if (currentThreadInterruptionRequested()) {
            cancelled = true;
            failureLines.append(batchCancelledLine());
            break;
        }

        int currentImportedCount = 0;
        const OperationResult result = updateSingle(config, item, &currentImportedCount, useProxy);
        completedCount++;
        if (result.success) {
            updatedCount++;
            importedCount += currentImportedCount;
            successLines.append(result.message);
            if (progressCallback) {
                progressCallback(completedCount, items.size(), result.message);
            }
            continue;
        }

        failureLines.append(result.message);
        if (result.cancelled) {
            cancelled = true;
        } else {
            subjectFailures.append({item.id, result.message});
        }
        if (progressCallback) {
            progressCallback(completedCount, items.size(), result.message);
        }
        if (cancelled) {
            break;
        }
    }

    const QString totalsLine = QStringLiteral("Updated %1 of %2 subscription(s), imported %3 server(s).")
                                   .arg(updatedCount)
                                   .arg(items.size())
                                   .arg(importedCount);
    // One subscription, nothing imported: the totals say nothing the reason does not,
    // and the empty server panel shows the first line of this message only. With the
    // totals in front, that panel read "Updated 0 of 1 subscription(s), imported 0
    // server(s)." -- a restatement of "there are no servers" -- while the protocols it
    // could not read sat on the line behind it. So the reason takes the front line and
    // the totals move behind it. A batch keeps the totals in front: there the counts
    // are how the user finds which subscription failed, and there is more than one
    // line to read anyway.
    const bool leadWithReason = items.size() == 1 && failureLines.size() == 1;

    QStringList lines;
    if (!leadWithReason) {
        lines.append(totalsLine);
    }
    for (const QString& line : successLines) {
        lines.append(QStringLiteral("[OK] %1").arg(line));
    }
    for (const QString& line : failureLines) {
        lines.append(QStringLiteral("[FAIL] %1").arg(line));
    }
    if (leadWithReason) {
        lines.append(totalsLine);
    }

    if (failureLines.isEmpty()) {
        return OperationResult::ok(lines.join(QStringLiteral("\n")));
    }

    OperationResult result = cancelled
        ? OperationResult::cancel(lines.join(QStringLiteral("\n")))
        : OperationResult::fail(lines.join(QStringLiteral("\n")));
    result.subjectFailures = subjectFailures;
    return result;
}

OperationResult SubscriptionUpdateService::updateSingle(Config& config, const SubItem& item, int* importedCount, bool useProxy)
{
    if (importedCount != nullptr) {
        *importedCount = 0;
    }

    const QString displayName = SubscriptionUpdateFailureSummary::displayName(item);
    if (!item.enabled) {
        return OperationResult::fail(QCoreApplication::translate("SubscriptionUpdateService", "%1 is disabled.").arg(displayName));
    }

    if (item.url.trimmed().isEmpty()) {
        return OperationResult::fail(QCoreApplication::translate("SubscriptionUpdateService", "%1 has an empty URL.").arg(displayName));
    }
    if (currentThreadInterruptionRequested()) {
        return cancelledResult(displayName);
    }

    // Plain http sends the subscription token (usually in the URL) and the
    // whole node list unencrypted. Warn in the update result, never block:
    // some providers only offer http, and refusing would strand the user.
    const bool plainHttp = QUrl::fromUserInput(item.url.trimmed()).scheme()
        .compare(QStringLiteral("http"), Qt::CaseInsensitive) == 0;
    const QString httpWarning = plainHttp
        ? QCoreApplication::translate("SubscriptionUpdateService",
              "Warning: %1 uses plain http; the subscription token and node "
              "list are sent unencrypted. Prefer the provider's https URL.")
              .arg(displayName) + QChar('\n')
        : QString();

    const int proxyPort = useProxy ? LocalInboundPorts::httpPort(config) : 0;

    // Retry loop: up to kMaxDownloadAttempts attempts with back-off between failures.
    // A 304 Not Modified response short-circuits the loop immediately.
    QString content;
    QString newEtag;
    QString newLastModified;
    OperationResult downloadResult = OperationResult::fail(QString());
    for (int attempt = 0; attempt < kMaxDownloadAttempts; ++attempt) {
        if (currentThreadInterruptionRequested()) {
            return cancelledResult(displayName);
        }

        bool notModified = false;
        downloadResult = downloadText(
            item.url, item.userAgent, proxyPort,
            item.etag, item.lastModified,
            &content, &newEtag, &newLastModified, &notModified);

        if (notModified) {
            // The server confirmed the cached copy is still current. Update the
            // fail-streak to 0 and persist the (possibly refreshed) headers, but
            // do not replace the server list: nothing changed.
            const qint64 confirmedAtMs = QDateTime::currentMSecsSinceEpoch();
            for (SubItem& sub : config.collection().subscriptions) {
                if (sub.id == item.id) {
                    sub.etag = newEtag.isEmpty() ? item.etag : newEtag;
                    sub.lastModified = newLastModified.isEmpty() ? item.lastModified : newLastModified;
                    sub.failStreak = 0;
                    // A 304 is a successful check, and the timestamp answers "how stale is what
                    // I am showing". Leaving it alone would make an hourly-refreshed
                    // subscription look untouched since the last time the document actually
                    // changed, which is precisely the question this field exists for.
                    sub.lastUpdatedAtMs = confirmedAtMs;
                    break;
                }
            }
            if (!repository_.save(config)) {
                // Non-fatal: the in-memory state is already correct.
            }
            return OperationResult::ok(QCoreApplication::translate("SubscriptionUpdateService", "%1 is up to date (not modified).").arg(displayName));
        }

        if (downloadResult.success) {
            break;
        }
        // A cancelled download is not a failed attempt. On the first two tries the back-off
        // sleep below notices the interruption and returns here without touching the streak;
        // on the last try there is no sleep, and the last-attempt bookkeeping used to record
        // the cancellation as the third failure. Checked here so every attempt agrees.
        if (downloadResult.cancelled) {
            return cancelledResult(displayName);
        }

        // Transient failure: update fail-streak now so it persists even if we
        // eventually give up. Persist after last attempt to avoid redundant saves.
        const bool lastAttempt = (attempt + 1 >= kMaxDownloadAttempts);
        if (lastAttempt) {
            recordDownloadFailure(config, item);
            repository_.save(config);
            break;
        }

        // Back-off before the next attempt.
        if (!interruptibleSleep(kRetryIntervalMs[attempt])) {
            return cancelledResult(displayName);
        }
    }

    if (!downloadResult.success) {
        if (downloadResult.cancelled) {
            return cancelledResult(displayName);
        }
        return OperationResult::fail(httpWarning + QCoreApplication::translate("SubscriptionUpdateService", "%1 download failed: %2").arg(displayName, downloadResult.message));
    }
    if (currentThreadInterruptionRequested()) {
        return cancelledResult(displayName);
    }
    if (!rawBackupDirectory_.trimmed().isEmpty() && !content.trimmed().isEmpty()) {
        writeRawSubscriptionBackup(
            rawBackupDirectory_.trimmed(), item, content, rawBackupLiveNames(config));
    }

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(content);

    QList<VmessItem> servers = report.items;
    const DedupeOutcome dedupeOutcome = dedupeAndCapServers(servers);
    if (servers.isEmpty()) {
        // The content arrived whole  and was not a document this build can read, so the
        // failure is permanent: retrying the same URL returns the same bytes, and
        // counting it as a download failure marked a perfectly reachable subscription
        // unstable after three updates. The streak measures the transport, not the
        // parse, so it is reset -- this subscription answered.
        clearFailureStreak(config, item);
        if (item.failStreak != 0) {
            // The reset is the only state this path changes, so it has to reach
            // disk here: nothing after this return saves the config, and an
            // unsaved reset left the subscription looking unstable on restart.
            repository_.save(config);
        }

        // Same reason as the text-import path: a document full of unsupported
        // protocols fails here, and "returned no supported servers" without naming
        // the protocols it did contain is a message the user cannot act on.
        return OperationResult::fail(appendParseNotes(
            QCoreApplication::translate("SubscriptionUpdateService", "%1 returned no supported servers.").arg(displayName),
            report));
    }
    if (currentThreadInterruptionRequested()) {
        return cancelledResult(displayName);
    }

    // A provider whose subscription expired, or a truncated document,
    // often parses successfully into one or two placeholder nodes.
    // Replacing a healthy list with that destroys every real node with no
    // way back, so a collapse to under a fifth of the previous count
    // (from a list large enough for the ratio to mean anything) is
    // treated as a failed update and the old nodes are kept. The caching
    // headers are not persisted either, so the next update re-downloads
    // instead of trusting a 304 against the placeholder document.
    int previousCount = 0;
    for (const VmessItem& server : config.collection().servers) {
        if (server.subId == item.id) {
            ++previousCount;
        }
    }
    if (previousCount >= 10 && servers.size() * 5 < previousCount) {
        return OperationResult::fail(QCoreApplication::translate(
            "SubscriptionUpdateService",
            "%1 returned only %2 server(s), down from %3; keeping the previous servers. The subscription may have expired or the response was truncated.")
            .arg(displayName)
            .arg(servers.size())
            .arg(previousCount));
    }

    // Record the new caching headers, the refresh time and the reset
    // fail-streak before replacing the servers: replaceSubscriptionServers()
    // is the save that persists this update, so mutating the subscription
    // after it left the headers in memory only. On the next start the stale
    // etag went out again (or none did), the fail-streak came back, and the
    // refresh time still showed the previous download.
    const qint64 downloadedAtMs = QDateTime::currentMSecsSinceEpoch();
    for (SubItem& sub : config.collection().subscriptions) {
        if (sub.id == item.id) {
            sub.etag = newEtag;
            sub.lastModified = newLastModified;
            sub.failStreak = 0;
            sub.lastUpdatedAtMs = downloadedAtMs;
            break;
        }
    }

    const OperationResult replaceResult = subscriptionService_.replaceSubscriptionServers(config, item.id, servers);
    if (!replaceResult.success) {
        return OperationResult::fail(QCoreApplication::translate("SubscriptionUpdateService", "%1 save failed: %2").arg(displayName, replaceResult.message));
    }

    if (importedCount != nullptr) {
        *importedCount = 0;
        for (const VmessItem& server : config.collection().servers) {
            if (server.subId == item.id) {
                (*importedCount)++;
            }
        }
    }

    const int finalImportedCount = importedCount == nullptr ? servers.size() : *importedCount;
    return OperationResult::ok(httpWarning + appendDedupeNote(appendSkippedSummary(
        QCoreApplication::translate("SubscriptionUpdateService", "%1 imported %2 server(s).").arg(displayName).arg(finalImportedCount), report),
        dedupeOutcome));
}

OperationResult SubscriptionUpdateService::downloadText(
    const QString& url,
    const QString& userAgent,
    int proxyPort,
    const QString& ifNoneMatch,
    const QString& ifModifiedSince,
    QString* content,
    QString* outEtag,
    QString* outLastModified,
    bool* outNotModified)
{
    if (content == nullptr) {
        return OperationResult::fail(QCoreApplication::translate("SubscriptionUpdateService", "Download target buffer is null."));
    }
    if (currentThreadInterruptionRequested()) {
        return downloadCancelledResult();
    }

    const QUrl parsedUrl = QUrl::fromUserInput(url.trimmed());
    if (!parsedUrl.isValid() || parsedUrl.scheme().trimmed().isEmpty()) {
        return OperationResult::fail(QCoreApplication::translate("SubscriptionUpdateService", "Subscription URL is invalid."));
    }

    // Plain http sends the subscription content -- node credentials included -- in clear
    // text, so it is only allowed to a loopback host (a local test server or a LAN tool
    // on this machine). Anything else must be https. This is checked here, before any
    // network I/O, and again on the final URL after redirects below.
    if (!SubscriptionImportTextParser::isAllowedSubscriptionUrl(parsedUrl)) {
        return OperationResult::fail(QCoreApplication::translate("SubscriptionUpdateService", "Subscription URL is not allowed: use https, or http only for a loopback host (127.0.0.1, localhost, ::1)."));
    }

    QNetworkRequest request{parsedUrl};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    const QString resolvedUA = resolveSubscriptionUserAgent(userAgent);
    request.setRawHeader("User-Agent", resolvedUA.toUtf8());
    if (!ifNoneMatch.trimmed().isEmpty()) {
        request.setRawHeader("If-None-Match", ifNoneMatch.trimmed().toUtf8());
    }
    if (!ifModifiedSince.trimmed().isEmpty()) {
        request.setRawHeader("If-Modified-Since", ifModifiedSince.trimmed().toUtf8());
    }

    const QNetworkProxy previousProxy = networkAccessManager_.proxy();
    if (proxyPort > 0) {
        networkAccessManager_.setProxy(QNetworkProxy(QNetworkProxy::HttpProxy, kLoopbackAddress, proxyPort));
    }

    QEventLoop loop;
    QTimer timeoutTimer;
    QTimer cancellationTimer;
    timeoutTimer.setSingleShot(true);
    cancellationTimer.setInterval(kCancellationPollIntervalMs);
    bool timedOut = false;
    bool cancelled = false;
    bool bodyTooLarge = false;
    QNetworkReply* reply = networkAccessManager_.get(request);
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(reply, &QNetworkReply::downloadProgress, &loop, [&](qint64 bytesReceived, qint64) {
        if (bytesReceived <= kMaxSubscriptionBodyBytes) {
            return;
        }
        bodyTooLarge = true;
        reply->abort();
        loop.quit();
    });
    QObject::connect(&timeoutTimer, &QTimer::timeout, &loop, [&]() {
        timedOut = true;
        reply->abort();
        loop.quit();
    });
    QObject::connect(&cancellationTimer, &QTimer::timeout, &loop, [&]() {
        if (!currentThreadInterruptionRequested()) {
            return;
        }
        cancelled = true;
        reply->abort();
        loop.quit();
    });
    timeoutTimer.start(kSubscriptionDownloadTimeoutMs);
    cancellationTimer.start();
    loop.exec();
    timeoutTimer.stop();
    cancellationTimer.stop();

    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (cancelled) {
        networkAccessManager_.setProxy(previousProxy);
        disposeReply(reply);
        return downloadCancelledResult();
    }

    if (timedOut) {
        networkAccessManager_.setProxy(previousProxy);
        disposeReply(reply);
        return OperationResult::fail(QCoreApplication::translate("SubscriptionUpdateService", "Subscription download timed out."));
    }

    // The abort() above sets a generic cancellation error on the reply, so the size
    // refusal is checked first: the user needs to hear "too large", not "cancelled".
    if (bodyTooLarge) {
        networkAccessManager_.setProxy(previousProxy);
        disposeReply(reply);
        return OperationResult::fail(QCoreApplication::translate("SubscriptionUpdateService", "Subscription response exceeds the 10 MiB limit."));
    }

    if (reply->error() != QNetworkReply::NoError) {
        const QString error = reply->errorString();
        networkAccessManager_.setProxy(previousProxy);
        disposeReply(reply);
        return statusCode > 0
            ? OperationResult::fail(QCoreApplication::translate("SubscriptionUpdateService", "HTTP %1: %2").arg(statusCode).arg(error))
            : OperationResult::fail(error);
    }

    // NoLessSafeRedirectPolicy stops https -> http downgrades, but a loopback http URL
    // may still redirect to a plain-http host on the network, so the final URL gets
    // the same policy check as the requested one before the body is trusted.
    if (!SubscriptionImportTextParser::isAllowedSubscriptionUrl(reply->url())) {
        networkAccessManager_.setProxy(previousProxy);
        disposeReply(reply);
        return OperationResult::fail(QCoreApplication::translate("SubscriptionUpdateService", "Subscription URL is not allowed: use https, or http only for a loopback host (127.0.0.1, localhost, ::1)."));
    }

    // Capture caching headers before reading the body so callers can persist
    // them even when notModified == true (body is empty on 304).
    const QString etag = QString::fromUtf8(reply->rawHeader("ETag")).trimmed();
    const QString lastModified = QString::fromUtf8(reply->rawHeader("Last-Modified")).trimmed();
    if (outEtag != nullptr) {
        *outEtag = etag;
    }
    if (outLastModified != nullptr) {
        *outLastModified = lastModified;
    }

    // 304 Not Modified: body is intentionally empty; this is a success path.
    if (statusCode == 304) {
        networkAccessManager_.setProxy(previousProxy);
        disposeReply(reply);
        if (outNotModified != nullptr) {
            *outNotModified = true;
        }
        return OperationResult::ok(QCoreApplication::translate("SubscriptionUpdateService", "Subscription not modified."));
    }
    if (outNotModified != nullptr) {
        *outNotModified = false;
    }

    // Bounded read: the downloadProgress handler aborts past the limit, but the reply
    // may already hold more than the limit when the loop exits, so never readAll().
    const QByteArray rawBody = reply->read(kMaxSubscriptionBodyBytes + 1);
    if (rawBody.size() > kMaxSubscriptionBodyBytes) {
        networkAccessManager_.setProxy(previousProxy);
        disposeReply(reply);
        return OperationResult::fail(QCoreApplication::translate("SubscriptionUpdateService", "Subscription response exceeds the 10 MiB limit."));
    }
    *content = QString::fromUtf8(rawBody).trimmed();
    networkAccessManager_.setProxy(previousProxy);
    disposeReply(reply);

    if (statusCode >= 400) {
        return OperationResult::fail(QCoreApplication::translate("SubscriptionUpdateService", "HTTP %1").arg(statusCode));
    }

    if (content->isEmpty()) {
        return OperationResult::fail(QCoreApplication::translate("SubscriptionUpdateService", "Subscription response is empty."));
    }

    return OperationResult::ok(QCoreApplication::translate("SubscriptionUpdateService", "Subscription downloaded."));
}
