#include "subscription/SubscriptionUrlImportService.h"

#include <utility>

#include <QCoreApplication>
#include <QThread>
#include <QUuid>

#include "subscription/SubscriptionImportTextParser.h"

SubscriptionUrlImportService::SubscriptionUrlImportService(
    IConfigRepository& repository,
    SubscriptionService& subscriptionService,
    UpdateByIdsCallback updateByIds)
    : repository_(repository)
    , subscriptionService_(subscriptionService)
    , updateByIds_(std::move(updateByIds))
{
}

void SubscriptionUrlImportService::setCancellationReasonProvider(CancellationReasonProvider provider)
{
    cancellationReasonProvider_ = std::move(provider);
}

SubscriptionUrlImportService::CancellationReason
SubscriptionUrlImportService::cancellationReason() const
{
    return cancellationReasonProvider_ ? cancellationReasonProvider_() : CancellationReason::None;
}

bool SubscriptionUrlImportService::cancellationRequested() const
{
    return cancellationReason() != CancellationReason::None
        || QThread::currentThread()->isInterruptionRequested();
}

OperationResult SubscriptionUrlImportService::importCancelledResult() const
{
    switch (cancellationReason()) {
    case CancellationReason::User:
        return OperationResult::cancel(QCoreApplication::translate(
            "SubscriptionUrlImportService", "Subscription import cancelled by user."));
    case CancellationReason::Startup:
        return OperationResult::cancel(QCoreApplication::translate(
            "SubscriptionUrlImportService", "Subscription import cancelled to start the proxy."));
    case CancellationReason::Shutdown:
        return OperationResult::cancel(QCoreApplication::translate(
            "SubscriptionUrlImportService", "Subscription import cancelled by shutdown."));
    case CancellationReason::None:
    default:
        return OperationResult::cancel(QCoreApplication::translate(
            "SubscriptionUrlImportService", "Subscription import cancelled."));
    }
}

SubscriptionUrlImportService::ImportPlan SubscriptionUrlImportService::prepareImport(
    const Config& config,
    const QString& text) const
{
    ImportPlan plan;
    plan.subscriptions = subscriptionService_.list(config);

    QStringList visitedUrls;
    for (const QString& line : SubscriptionImportTextParser::nonEmptyLines(text)) {
        if (!SubscriptionImportTextParser::isSubscriptionUrl(line)) {
            continue;
        }

        const QString normalizedUrl = line.trimmed();
        if (normalizedUrl.isEmpty()) {
            continue;
        }

        bool alreadyVisited = false;
        for (const QString& visitedUrl : visitedUrls) {
            if (visitedUrl.compare(normalizedUrl, Qt::CaseInsensitive) == 0) {
                alreadyVisited = true;
                break;
            }
        }
        if (alreadyVisited) {
            continue;
        }
        visitedUrls.append(normalizedUrl);

        QString subscriptionId;
        for (SubItem& item : plan.subscriptions) {
            if (item.url.trimmed().compare(normalizedUrl, Qt::CaseInsensitive) != 0) {
                continue;
            }

            if (item.id.trimmed().isEmpty()) {
                item.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
            }
            if (item.remarks.trimmed().isEmpty()) {
                item.remarks = SubscriptionImportTextParser::extractHostOrIpFromUrl(normalizedUrl);
            }
            item.enabled = true;
            subscriptionId = item.id.trimmed();
            break;
        }

        if (subscriptionId.isEmpty()) {
            SubItem item;
            item.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
            item.remarks = SubscriptionImportTextParser::extractHostOrIpFromUrl(normalizedUrl);
            if (item.remarks.trimmed().isEmpty()) {
                item.remarks = QStringLiteral("import sub");
            }
            item.url = normalizedUrl;
            item.enabled = true;
            plan.subscriptions.append(item);
            subscriptionId = item.id;
        }

        if (!subscriptionId.isEmpty() && !plan.subscriptionIds.contains(subscriptionId)) {
            plan.subscriptionIds.append(subscriptionId);
            plan.lastSubscriptionId = subscriptionId;
        }
    }

    return plan;
}

OperationResult SubscriptionUrlImportService::importAndUpdate(
    Config& config,
    const QString& text,
    ImportPlan* appliedPlan)
{
    const ImportPlan plan = prepareImport(config, text);
    if (appliedPlan != nullptr) {
        *appliedPlan = plan;
    }

    if (plan.subscriptionIds.isEmpty()) {
        return OperationResult::fail(QCoreApplication::translate("SubscriptionUrlImportService", "No supported share URL or subscription payload was detected."));
    }

    // The commit point: cancelling while the plan was being prepared must not
    // save the subscriptions anyway and then report them imported. Nothing has
    // touched the config yet; the plan handed back through appliedPlan is
    // descriptive only until saveSubscriptions runs.
    if (cancellationRequested()) {
        return importCancelledResult();
    }

    const OperationResult saveResult = subscriptionService_.saveSubscriptions(config, plan.subscriptions);
    if (!saveResult.success) {
        return saveResult;
    }

    config.ui().mainSelectedSubId = plan.lastSubscriptionId;
    if (!repository_.save(config)) {
        return repository_.saveFailureResult(
            QCoreApplication::translate("SubscriptionUrlImportService", "Subscriptions were imported but saving the configuration failed."));
    }
    const OperationResult updateResult = updateByIds_
        ? updateByIds_(config, plan.subscriptionIds)
        : OperationResult::fail(QCoreApplication::translate("SubscriptionUrlImportService", "Subscription update service is unavailable."));

    QStringList lines;
    lines.append(QCoreApplication::translate(
                     "SubscriptionUrlImportService", "Imported %1 subscription URL(s).")
                     .arg(plan.subscriptionIds.size()));
    if (!updateResult.message.trimmed().isEmpty()) {
        lines.append(updateResult.message);
    }

    if (updateResult.success) {
        return OperationResult::ok(lines.join(QStringLiteral("\n")));
    }
    return updateResult.cancelled
        ? OperationResult::cancel(lines.join(QStringLiteral("\n")))
        : OperationResult::fail(lines.join(QStringLiteral("\n")));
}
