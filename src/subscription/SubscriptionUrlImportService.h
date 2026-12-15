#pragma once

#include <functional>

#include <QList>
#include <QString>
#include <QStringList>

#include "common/OperationResult.h"
#include "domain/models/Config.h"
#include "domain/models/SubItem.h"
#include "persistence/IConfigRepository.h"
#include "services/SubscriptionService.h"

class SubscriptionUrlImportService {
public:
    using UpdateByIdsCallback = std::function<OperationResult(Config&, const QStringList&)>;

    // Why an in-flight import was interrupted, mirroring
    // SubscriptionUpdateService::CancellationReason without including it:
    // subscription/ sits below services/, so the coordinator maps its reason
    // state onto this enum instead.
    enum class CancellationReason {
        None,
        User,
        Startup,
        Shutdown
    };

    using CancellationReasonProvider = std::function<CancellationReason()>;

    struct ImportPlan {
        QList<SubItem> subscriptions;
        QStringList subscriptionIds;
        QString lastSubscriptionId;
    };

    SubscriptionUrlImportService(
        IConfigRepository& repository,
        SubscriptionService& subscriptionService,
        UpdateByIdsCallback updateByIds);

    void setCancellationReasonProvider(CancellationReasonProvider provider);

    ImportPlan prepareImport(const Config& config, const QString& text) const;
    OperationResult importAndUpdate(Config& config, const QString& text, ImportPlan* appliedPlan = nullptr);

private:
    CancellationReason cancellationReason() const;
    bool cancellationRequested() const;
    OperationResult importCancelledResult() const;

    IConfigRepository& repository_;
    SubscriptionService& subscriptionService_;
    UpdateByIdsCallback updateByIds_;
    CancellationReasonProvider cancellationReasonProvider_;
};
