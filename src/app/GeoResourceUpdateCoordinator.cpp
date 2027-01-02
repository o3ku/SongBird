#include "app/GeoResourceUpdateCoordinator.h"
#include "app/UiThreadInvocation.h"
#include "common/BackgroundThreadLaunch.h"

#include <utility>

#include <QCoreApplication>
#include <QFileInfo>
#include <QMetaObject>
#include <QThread>

#include "services/GeoResourceUpdateService.h"

GeoResourceUpdateCoordinator::GeoResourceUpdateCoordinator(Dependencies dependencies, QObject* parent)
    : QObject(parent)
    , deps_(std::move(dependencies))
{
}

void GeoResourceUpdateCoordinator::updateGeoResources()
{
    if (deps_.backgroundTasks == nullptr || (deps_.isAvailable && !deps_.isAvailable())) {
        return;
    }

    const BackgroundTaskCoordinator::Token token =
        deps_.backgroundTasks->tryBeginUserTask(BackgroundTaskCoordinator::Kind::GeoUpdate);
    if (!token.isValid()) {
        return;
    }

    const QString targetDirectory = deps_.targetDirectory ? deps_.targetDirectory() : QString();
    QObject* uiContext = deps_.uiContext ? deps_.uiContext() : QCoreApplication::instance();
    const QString title = QCoreApplication::translate("AppBootstrap", "Update Geo Files");
    const QString message = QCoreApplication::translate("AppBootstrap", "Updating Geo resources in the background...");
    if (deps_.appendLog) {
        deps_.appendLog(message);
    }

    const std::weak_ptr<char> lifetimeGuard = deps_.lifetimeGuard ? deps_.lifetimeGuard() : std::weak_ptr<char>();
    QThread* thread = launchBackgroundThread([this, targetDirectory, title, uiContext, token, lifetimeGuard]() {
        GeoResourceUpdateService geoResourceUpdateService(targetDirectory);
        // The two geodata databases (Xray/Mihomo) and every sing-box rule-set that is already
        // installed. The rule-sets are what an offline bundle actually carries -- sing-box reads
        // no .dat file -- so without this half the "Update Geo Files" action was a no-op for the
        // one core the bundle ships. What is installed, not what a profile names: a missing
        // rule-set is the startup download's job (OfflineBundlePolicy names that case).
        QList<OperationResult> results{
            geoResourceUpdateService.update(QStringLiteral("geosite")),
            geoResourceUpdateService.update(QStringLiteral("geoip"))};
        for (const QString& tag : GeoResourceUpdateService::installedSingBoxRuleSetTags(targetDirectory)) {
            results.append(geoResourceUpdateService.updateSingBoxRuleSet(tag));
        }

        bool hasSuccess = false;
        QStringList failureLines;
        QStringList successLines;
        for (const OperationResult& result : results) {
            if (result.success) {
                hasSuccess = true;
                if (!result.message.trimmed().isEmpty()) {
                    successLines.append(result.message);
                }
            } else if (!result.message.trimmed().isEmpty()) {
                failureLines.append(result.message);
            }
        }

        invokeOnUiThread(uiContext, [this, title, results, hasSuccess, failureLines, successLines, token, lifetimeGuard]() {
            if (lifetimeGuard.expired()) {
                return;
            }
            if (deps_.backgroundTasks == nullptr || !deps_.backgroundTasks->isCurrent(token)) {
                return;
            }
            deps_.backgroundTasks->finish(token);
            for (const OperationResult& result : results) {
                if (deps_.appendResult) {
                    deps_.appendResult(result);
                }
            }

            QWidget* parent = deps_.dialogParent ? deps_.dialogParent() : nullptr;
            if (!failureLines.isEmpty()) {
                if (deps_.showWarning) {
                    deps_.showWarning(parent, title, failureLines.join(QChar('\n')));
                }
            } else if (!successLines.isEmpty() && deps_.showInformation) {
                deps_.showInformation(parent, title, successLines.join(QChar('\n')));
            }

            if (hasSuccess && deps_.restartCoreIfRunning) {
                deps_.restartCoreIfRunning(QCoreApplication::translate(
                    "AppBootstrap",
                    "Reloading core after updating Geo resources."));
            }
        });
    }, deps_.trackBackgroundThread);

    thread->start();
}
