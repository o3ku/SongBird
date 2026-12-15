#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include <functional>

#include "common/OperationResult.h"
#include "domain/models/Config.h"
#include "persistence/IConfigRepository.h"
#include "services/SubscriptionService.h"

class QNetworkAccessManager;

class SubscriptionUpdateService {
public:
    // Why an in-flight update was interrupted. The worker thread only knows
    // that interruption was requested; the coordinator that requested it owns
    // the reason, and the result text must not guess "shutdown" for a user
    // pressing Cancel or for proxy startup taking the task slot back.
    enum class CancellationReason {
        None,
        User,
        Startup,
        Shutdown
    };

    using CancellationReasonProvider = std::function<CancellationReason()>;

    SubscriptionUpdateService(
        IConfigRepository& repository,
        SubscriptionService& subscriptionService,
        QNetworkAccessManager& networkAccessManager);

    using ProgressCallback = std::function<void(int current, int total, const QString& message)>;

    OperationResult updateAll(Config& config, bool useProxy = false);
    OperationResult updateByIds(Config& config, const QStringList& subscriptionIds, bool useProxy = false);
    OperationResult updateAllWithProgress(Config& config, bool useProxy, const ProgressCallback& progressCallback);
    OperationResult importFromText(Config& config, const QString& text);


    // When set to a non-empty directory, every successfully downloaded subscription
    // payload is archived there verbatim (latest copy per subscription, overwritten
    // in place) before parsing. The parsed server list in the config is a lossy
    // projection; this keeps the original bytes recoverable. Empty (the default)
    // disables archiving.
    void setRawBackupDirectory(const QString& directoryPath);
    void setCancellationReasonProvider(CancellationReasonProvider provider);
private:
    CancellationReason cancellationReason() const;
    // True once cancellation was requested through the coordinator (reason set)
    // or directly on the worker thread (shutdown backstop). Import paths check
    // this before their save/commit point: parsing is discardable, a saved
    // import the user already cancelled is not.
    bool cancellationRequested() const;
    OperationResult cancelledResult(const QString& displayName) const;
    OperationResult downloadCancelledResult() const;
    OperationResult importCancelledResult() const;
    QString batchCancelledLine() const;
    OperationResult updateInternal(Config& config, const QList<SubItem>& items, bool useProxy, const ProgressCallback& progressCallback = {});
    OperationResult updateSingle(Config& config, const SubItem& item, int* importedCount, bool useProxy);
    OperationResult downloadText(
        const QString& url,
        const QString& userAgent,
        int proxyPort,
        const QString& ifNoneMatch,
        const QString& ifModifiedSince,
        QString* content,
        QString* outEtag,
        QString* outLastModified,
        bool* outNotModified);

    IConfigRepository& repository_;
    SubscriptionService& subscriptionService_;
    QNetworkAccessManager& networkAccessManager_;
    QString rawBackupDirectory_;
    CancellationReasonProvider cancellationReasonProvider_;
};
