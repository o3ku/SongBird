#include "app/AppUpdateCheckCoordinator.h"

#include <QCoreApplication>
#include <QDir>
#include <QMetaObject>
#include <QThread>
#include <QWidget>

#include <utility>

#include "app/AppUpdateCheckPresentation.h"
#include "common/AppPaths.h"
#include "common/BackgroundThreadLaunch.h"
#include "runtime/core/CoreAssetPlatform.h"
#include "services/CoreUpdateVersion.h"

namespace {

bool isShuttingDown(const AppUpdateCheckCoordinator::Dependencies& deps)
{
    return deps.isShuttingDown && deps.isShuttingDown();
}

} // namespace

AppUpdateCheckCoordinator::AppUpdateCheckCoordinator(Dependencies dependencies, QObject* parent)
    : QObject(parent)
    , deps_(std::move(dependencies))
{
}

bool AppUpdateCheckCoordinator::isCheckRunning() const
{
    return checkRunning_;
}

void AppUpdateCheckCoordinator::checkAppUpdates(bool manual)
{
    if (deps_.feedback == nullptr) {
        return;
    }

    if (checkRunning_) {
        Q_UNUSED(manual);
        return;
    }

    // The check performs network I/O, so it must respect the background task
    // coordinator just like the download phase does: no concurrent update
    // work while proxy activation or another background task is running.
    const BackgroundTaskCoordinator::Token checkToken =
        deps_.backgroundTasks == nullptr
            ? BackgroundTaskCoordinator::Token{}
            : deps_.backgroundTasks->tryBeginUserTask(BackgroundTaskCoordinator::Kind::AppUpdate);
    if (deps_.backgroundTasks != nullptr && !checkToken.isValid()) {
        return;
    }

    checkRunning_ = true;
    const QString title = QCoreApplication::translate("AppBootstrap", "Check for Updates");
    if (manual) {
        const QString message = QCoreApplication::translate("AppBootstrap", "Checking for SongBird updates...");
        deps_.feedback->appendLog(message);
    }

    const QString currentVersion = deps_.currentVersion
        ? deps_.currentVersion()
        : QCoreApplication::applicationVersion();
    // A build that is itself a prerelease has to be able to see prereleases, otherwise
    // 2.5.0-beta1 could never be told about 2.5.0-beta2: the default configuration skips them,
    // and the newest stable release is numerically older than the installed beta.
    const bool allowPrerelease =
        (deps_.allowPrerelease && deps_.allowPrerelease())
        || CoreUpdateVersion::isPrerelease(currentVersion);
    const CoreAssetPlatform platform =
        deps_.assetPlatform ? deps_.assetPlatform() : currentAssetPlatform();
    QPointer<QObject> uiContext(deps_.feedback->uiContext());
    QPointer<QWidget> dialogParent(deps_.feedback->dialogParent());
    QPointer<AppUpdateCheckCoordinator> self(this);

    runInBackground([self, title, currentVersion, allowPrerelease, platform, manual, uiContext, dialogParent, checkToken]() {
        OperationResult result;
        AppUpdateCheckResult updateResult;
        if (self.isNull()) {
            return;
        }

        if (self->deps_.checkForUpdate) {
            result = self->deps_.checkForUpdate(currentVersion, allowPrerelease, platform, &updateResult);
        } else {
            AppUpdateService service;
            result = service.checkForUpdate(currentVersion, allowPrerelease, platform, &updateResult);
        }

        QObject* target = uiContext.isNull()
            ? static_cast<QObject*>(QCoreApplication::instance())
            : uiContext.data();
        self->invokeOnUiThread(target, [self, title, result, updateResult, manual, dialogParent, checkToken]() {
            if (self.isNull()) {
                return;
            }

            self->checkRunning_ = false;
            if (self->deps_.backgroundTasks != nullptr
                && self->deps_.backgroundTasks->isCurrent(checkToken)) {
                self->deps_.backgroundTasks->finish(checkToken);
            }
            if (self->deps_.feedback == nullptr || isShuttingDown(self->deps_)) {
                return;
            }

            QWidget* messageParent = self->resolveMessageParent(dialogParent);
            if (!result.success) {
                if (manual) {
                    self->deps_.feedback->showOperationMessage(title, result, messageParent);
                } else {
                    // No dialog or tray noise for a check nobody asked for -- but not
                    // silence either: the log line is how a user who never sees an
                    // update prompt finds out the checks have been failing.
                    self->deps_.feedback->appendLog(QCoreApplication::translate(
                        "AppBootstrap", "Automatic update check failed: %1").arg(result.message));
                }
                return;
            }

            if (!updateResult.updateAvailable) {
                self->latestAvailableUpdate_ = {};
                emit self->updateUnavailable();
                if (manual) {
                    self->deps_.feedback->showOperationMessage(title, result, messageParent);
                }
                return;
            }

            self->latestAvailableUpdate_ = updateResult;
            emit self->updateAvailable(updateResult, result.message);
            self->deps_.feedback->recordOperationResult(result);
            self->deps_.feedback->showTrayMessage(
                QCoreApplication::translate("AppBootstrap", "Update Available"),
                result.message,
                false,
                8000);

            if (!manual) {
                return;
            }

            QString prompt = AppUpdateCheckPresentation::buildUpdateAvailablePrompt(updateResult, result.message);

            if (!updateResult.assetDownloadUrl.isValid()) {
                prompt = AppUpdateCheckPresentation::appendMissingDownloadPrompt(prompt);
                if (self->deps_.feedback->askYesNo(
                        messageParent,
                        QCoreApplication::translate("AppBootstrap", "Update Available"),
                        prompt,
                        IUserFeedback::YesNoDefault::Yes)) {
                    self->deps_.feedback->openExternalUrl(updateResult.releaseUrl.toString());
                }
                return;
            }

            if (self->deps_.feedback->askYesNo(
                    messageParent,
                    QCoreApplication::translate("AppBootstrap", "Update Available"),
                    prompt,
                    IUserFeedback::YesNoDefault::Yes)) {
                self->downloadAppUpdate(updateResult, dialogParent);
            }
        });
    });
}

void AppUpdateCheckCoordinator::downloadAppUpdate(const AppUpdateCheckResult& updateResult, QPointer<QWidget> dialogParent)
{
    if (deps_.feedback == nullptr || deps_.backgroundTasks == nullptr) {
        return;
    }

    const BackgroundTaskCoordinator::Token token =
        deps_.backgroundTasks->tryBeginUserTask(BackgroundTaskCoordinator::Kind::AppUpdate);
    if (!token.isValid()) {
        return;
    }

    const QString title = QCoreApplication::translate("AppBootstrap", "Download SongBird Update");
    const QString appDir = deps_.applicationDirectory
        ? deps_.applicationDirectory()
        : AppPaths::applicationDirectory();
    const QString updateDirectory = QDir(appDir).filePath(QStringLiteral("updates"));
    // The running executable cannot be overwritten on Windows, so the download lands under a
    // different local name; verification still uses the published asset name.
    AppUpdateCheckResult downloadResult = updateResult;
    downloadResult.downloadFileName =
        AppUpdateCheckPresentation::resolveDownloadAssetName(updateResult.assetName);
    const QString startMessage = QCoreApplication::translate("AppBootstrap", "Downloading SongBird %1...")
                                     .arg(updateResult.latestVersion);
    deps_.feedback->appendLog(startMessage);

    QPointer<QObject> uiContext(deps_.feedback->uiContext());
    QPointer<AppUpdateCheckCoordinator> self(this);
    const QString latestVersion = updateResult.latestVersion;
    runInBackground([self, downloadResult, updateDirectory, title, dialogParent, token, uiContext, latestVersion]() {
        OperationResult result;
        QString savedPath;
        if (self.isNull()) {
            return;
        }

        if (self->deps_.downloadUpdate) {
            // downloadResult is updateResult with the local file name resolved;
            // the published digest+size are passed explicitly as well, so the
            // download is still verified against both.
            result = self->deps_.downloadUpdate(
                downloadResult,
                updateDirectory,
                &savedPath,
                downloadResult.assetSha256Digest,
                downloadResult.assetSizeBytes);
        } else {
            AppUpdateService service;
            result = service.downloadUpdate(
                downloadResult,
                updateDirectory,
                &savedPath,
                downloadResult.assetSha256Digest,
                downloadResult.assetSizeBytes);
        }

        QObject* target = uiContext.isNull()
            ? static_cast<QObject*>(QCoreApplication::instance())
            : uiContext.data();
        self->invokeOnUiThread(target, [self, result, savedPath, title, dialogParent, token, latestVersion]() {
            if (self.isNull() || self->deps_.backgroundTasks == nullptr) {
                return;
            }
            if (!self->deps_.backgroundTasks->isCurrent(token)) {
                return;
            }

            self->deps_.backgroundTasks->finish(token);
            if (self->deps_.feedback == nullptr || isShuttingDown(self->deps_)) {
                return;
            }

            self->deps_.feedback->recordOperationResult(result);
            QWidget* messageParent = self->resolveMessageParent(dialogParent);
            if (!result.success) {
                self->deps_.feedback->showOperationMessage(title, result, messageParent);
                return;
            }

            if (savedPath.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive)) {
                self->deps_.feedback->promptRestartForDownloadedAppUpdate(
                    savedPath, latestVersion, messageParent);
                return;
            }

            if (savedPath.endsWith(QStringLiteral(".dmg"), Qt::CaseInsensitive)) {
                // A disk image is not an executable to swap in, so the restart-and-apply path
                // cannot install it. Offer to open it instead: Finder mounts it and the user
                // drags SongBird to Applications. The generic branch below would only report
                // the download, which is the dead end issue #5 reported.
                self->deps_.feedback->promptOpenDownloadedAppUpdatePackage(savedPath, messageParent);
                return;
            }

            const QString message = AppUpdateCheckPresentation::buildDownloadedPackageMessage(savedPath, result);
            self->deps_.feedback->showInformation(
                messageParent,
                QCoreApplication::translate("AppBootstrap", "Update Downloaded"),
                message);
        });
    });
}

void AppUpdateCheckCoordinator::downloadLatestAvailableUpdate(QPointer<QWidget> dialogParent)
{
    if (!latestAvailableUpdate_.updateAvailable) {
        return;
    }

    if (!latestAvailableUpdate_.assetDownloadUrl.isValid()) {
        if (deps_.feedback != nullptr && latestAvailableUpdate_.releaseUrl.isValid()) {
            deps_.feedback->openExternalUrl(latestAvailableUpdate_.releaseUrl.toString());
        }
        return;
    }

    downloadAppUpdate(latestAvailableUpdate_, dialogParent);
}

void AppUpdateCheckCoordinator::runInBackground(std::function<void()> task)
{
    if (deps_.runInBackground) {
        deps_.runInBackground(std::move(task));
        return;
    }

    QThread* thread = launchBackgroundThread(std::move(task), deps_.trackBackgroundThread);
    thread->start();
}

void AppUpdateCheckCoordinator::invokeOnUiThread(QObject* context, std::function<void()> callback)
{
    if (deps_.invokeOnUiThread) {
        deps_.invokeOnUiThread(context, std::move(callback));
        return;
    }

    QObject* target = context == nullptr
        ? static_cast<QObject*>(QCoreApplication::instance())
        : context;
    if (target == nullptr || target->thread() == QThread::currentThread()) {
        callback();
        return;
    }

    QMetaObject::invokeMethod(target, [callback = std::move(callback)]() mutable {
        callback();
    }, Qt::QueuedConnection);
}

QWidget* AppUpdateCheckCoordinator::resolveMessageParent(const QPointer<QWidget>& dialogParent) const
{
    if (!dialogParent.isNull()) {
        return dialogParent.data();
    }
    if (deps_.feedback == nullptr) {
        return nullptr;
    }
    return deps_.feedback->dialogParent();
}
