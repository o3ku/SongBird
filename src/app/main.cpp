#include <QApplication>
#include <QCommandLineParser>
#include <QtGlobal>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLibraryInfo>
#include <QLocale>
#include <QMessageBox>
#include <QPixmapCache>
#include <QThread>
#include <QTimer>
#include <QTranslator>

#include "app/AppBootstrap.h"
#include "app/ConfigPathResolver.h"
#include "appcore/StartupAdminElevation.h"
#include "app/SingleInstanceBootstrap.h"
#include "common/AppPaths.h"
#include "common/AppPlatform.h"
#include "common/DialogUtils.h"
#include "common/UiLanguage.h"
#include "platform/PlatformServices.h"
#include "ui/theme/AppTheme.h"

#ifndef SONGBIRD_APP_VERSION
// Deliberately not a version number. src/CMakeLists.txt always defines this from
// project(VERSION), so the only way to get here is a build that bypassed CMake -- and a
// plausible-looking fallback would report a version nobody is running. Saying "unknown" makes
// that build fail visibly instead.
#define SONGBIRD_APP_VERSION "unknown"
#endif

namespace {

QString platformPreferredThemeName()
{
    // Resolved directly rather than through the composition root's
    // IThemePreferenceService: this runs before the object graph exists, and the
    // concrete class is cheap (one registry read, no window).
    PlatformThemePreferenceService themePreferenceService;
    return themePreferenceService.preferredThemeName();
}

QString normalizeLanguageCode(QString languageCode)
{
    languageCode = languageCode.trimmed();
    if (languageCode.isEmpty()) {
        return {};
    }

    languageCode.replace(QChar('-'), QChar('_'));
    const QString normalized = languageCode.toLower();
    if (normalized == QStringLiteral("system")
        || normalized == QStringLiteral("default")
        || normalized == QStringLiteral("auto")) {
        return {};
    }

    if (normalized == QStringLiteral("zh")
        || normalized == QStringLiteral("zh_cn")
        || normalized == QStringLiteral("zh_hans")) {
        return QStringLiteral("zh_CN");
    }

    if (normalized.startsWith(QStringLiteral("en"))) {
        return QStringLiteral("en");
    }

    return {};
}

QString loadConfiguredLanguageCode(const QString& configPath)
{
    QFile file(configPath);
    if (!file.exists() || !file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }

    const QByteArray payload = file.readAll();
    file.close();

    const QJsonDocument document = QJsonDocument::fromJson(payload);
    if (!document.isObject()) {
        return {};
    }

    const QJsonObject root = document.object();
    return normalizeLanguageCode(
        root.value(QStringLiteral("ui")).toObject().value(QStringLiteral("languageCode")).toString());
}

QString loadConfiguredThemeName(const QString& configPath)
{
    QFile file(configPath);
    if (!file.exists() || !file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return AppTheme::lightThemeName();
    }

    const QByteArray payload = file.readAll();
    file.close();

    const QJsonDocument document = QJsonDocument::fromJson(payload);
    if (!document.isObject()) {
        return AppTheme::lightThemeName();
    }

    const QJsonObject root = document.object();
    const QString storedTheme =
        root.value(QStringLiteral("ui")).toObject().value(QStringLiteral("themeName")).toString();
    // The stored value may be the "System" preference, which has to be resolved
    // against the OS before a palette name exists. The platform is read here
    // rather than through IThemePreferenceService because this runs before the
    // composition root (and its object graph) exists.
    if (AppTheme::isSystemThemeName(storedTheme)) {
        return AppTheme::resolveThemeName(
            storedTheme,
            platformPreferredThemeName(),
            AppTheme::lightThemeName());
    }

    return AppTheme::normalizeThemeName(storedTheme);
}

bool loadConfiguredTunEnabled(const QString& configPath)
{
    QFile file(configPath);
    if (!file.exists() || !file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return false;
    }

    const QByteArray payload = file.readAll();
    file.close();
    return startupConfigHasTunEnabled(payload);
}

void installConfiguredTranslator(QApplication& app, QTranslator& translator, const QString& languageCode)
{
    if (languageCode == QStringLiteral("en")) {
        return;
    }

    const QLocale locale = languageCode == QStringLiteral("zh_CN")
        ? QLocale(QLocale::Chinese, QLocale::China)
        : QLocale();

    const QString qmPrefix = QStringLiteral("SongBird");
    const QString qmSeparator = QStringLiteral("_");

    // Try embedded resource first, then filesystem
    const QStringList searchDirs = {
        QStringLiteral(":/translations"),
        QDir(AppPaths::applicationDirectory()).filePath(QStringLiteral("translations")),
        AppPaths::applicationDirectory()
    };

    for (const QString& dir : searchDirs) {
        if (translator.load(locale, qmPrefix, qmSeparator, dir)) {
            app.installTranslator(&translator);
            QLocale::setDefault(locale);
            return;
        }
    }
}

bool installQtTranslator(
    QApplication& app,
    QTranslator& translator,
    const QString& languageCode,
    const QString& qmPrefix)
{
    if (languageCode == QStringLiteral("en")) {
        return false;
    }

    const QLocale locale = languageCode == QStringLiteral("zh_CN")
        ? QLocale(QLocale::Chinese, QLocale::China)
        : QLocale();

    QString translationsPath;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    translationsPath = QLibraryInfo::path(QLibraryInfo::TranslationsPath);
#else
    translationsPath = QLibraryInfo::location(QLibraryInfo::TranslationsPath);
#endif

    const QStringList searchDirs = {
        QStringLiteral(":/translations"),
        translationsPath
    };

    for (const QString& dir : searchDirs) {
        if (!dir.isEmpty() && translator.load(locale, qmPrefix, QStringLiteral("_"), dir)) {
            app.installTranslator(&translator);
            return true;
        }
    }

    return false;
}

} // namespace

int main(int argc, char* argv[])
{
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(
        Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
#endif
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
    QCoreApplication::setAttribute(Qt::AA_DisableWindowContextHelpButton);
#endif

    QApplication app(argc, argv);
    // Qt's default pixmap cache is 10 MB, and with AA_UseHighDpiPixmaps every themed icon and
    // style element is cached at device pixels. The window's icon set fits comfortably in
    // 2 MB; past that the cache only holds pixmaps for widgets that are no longer on screen.
    QPixmapCache::setCacheLimit(2048);
    app.setApplicationName(QStringLiteral("SongBird"));
    app.setOrganizationName(QStringLiteral("SongBird"));
    app.setApplicationVersion(QStringLiteral(SONGBIRD_APP_VERSION));
    const QString requestedConfigPath = resolveRequestedConfigPath(QCoreApplication::arguments());
    AppPaths::setResolvedConfigPath(requestedConfigPath);
    // The default instance owns the unscoped runtime directory, core.pid
    // included (and its legacy location); a --config naming another file
    // gets its own runtime subdirectory so the two instances never
    // overwrite or clean up each other's runtime files. An explicit
    // --config naming the default file is still the default, under any
    // spelling of that path (backslashes, relative, Windows casing), and a
    // relaunch that pinned the default configuration says so explicitly --
    // from its new working directory the pinned path alone no longer
    // compares equal to the default resolved here.
    const bool resolvedConfigIsDefault = resolveConfigIsDefault(
        QCoreApplication::arguments(),
        requestedConfigPath,
        resolveDefaultConfigPath(),
        QDir::currentPath(),
        isWindowsPlatform());
    AppPaths::setResolvedConfigIsDefault(resolvedConfigIsDefault);
    AppTheme::applyApplicationTheme(app, loadConfiguredThemeName(requestedConfigPath));
    const QIcon appIcon(QStringLiteral(":/app/logo.ico"));
    if (!appIcon.isNull()) {
        app.setWindowIcon(appIcon);
    }

    QTranslator qtBaseTranslator;
    QTranslator qtTranslator;
    QTranslator translator;
    const QString languageCode = loadConfiguredLanguageCode(requestedConfigPath);
    // Record the resolved UI language before any dialog can be shown. UI helpers read
    // it instead of the system locale, which does not follow the in-app language
    // setting (see UiLanguage::isChinese()).
    UiLanguage::setConfiguredLanguage(languageCode);
    installQtTranslator(app, qtBaseTranslator, languageCode, QStringLiteral("qtbase"));
    installQtTranslator(app, qtTranslator, languageCode, QStringLiteral("qt"));
    installConfiguredTranslator(app, translator, languageCode);

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QCoreApplication::translate("main", "SongBird is a Qt/C++ rewrite and improvement of v2rayN."));
    parser.addHelpOption();
    parser.addVersionOption();

    const QCommandLineOption configOption(
        QStringList{QStringLiteral("config")},
        QCoreApplication::translate("main", "Use a specific songbird.json file."),
        QStringLiteral("path"));
    const QCommandLineOption startHiddenOption(
        QStringList{QStringLiteral("start-hidden")},
        QCoreApplication::translate("main", "Hide to tray or minimize after startup."));
    const QCommandLineOption disableSingleInstanceOption(
        QStringList{QStringLiteral("disable-single-instance")},
        QCoreApplication::translate("main", "Skip the single-instance guard for automation or testing."));
    QCommandLineOption adminRelaunchOption(QStringList{QStringLiteral("admin-relaunch")});
    adminRelaunchOption.setFlags(QCommandLineOption::HiddenFromHelp);
    QCommandLineOption restartWaitPidOption(
        QStringList{QStringLiteral("restart-wait-pid")},
        QString(),
        QStringLiteral("pid"));
    restartWaitPidOption.setFlags(QCommandLineOption::HiddenFromHelp);
    // The relaunch marker ensureConfigArgument() pins alongside --config
    // when the resolved configuration is the default instance. Registered
    // (hidden) so the parser accepts the argument a relaunch passes; the
    // decision itself is read from the raw arguments above, before the
    // parser runs.
    QCommandLineOption configIsDefaultOption(
        QStringList{AppPaths::configIsDefaultArgument().mid(2)});
    configIsDefaultOption.setFlags(QCommandLineOption::HiddenFromHelp);
    const QCommandLineOption skipCoreOption(
        QStringList{QStringLiteral("skip-core")},
        QCoreApplication::translate("main", "Skip startup core detection and auto-start for testing."));
    const QCommandLineOption nonInteractiveOption(
        QStringList{QStringLiteral("non-interactive")},
        QCoreApplication::translate("main", "Disable blocking prompts for automation or testing."));
    const QCommandLineOption quitAfterMsOption(
        QStringList{QStringLiteral("quit-after-ms")},
        QCoreApplication::translate("main", "Quit the application after the specified milliseconds."),
        QStringLiteral("milliseconds"));

    parser.addOption(configOption);
    parser.addOption(startHiddenOption);
    parser.addOption(disableSingleInstanceOption);
    parser.addOption(adminRelaunchOption);
    parser.addOption(restartWaitPidOption);
    parser.addOption(configIsDefaultOption);
    parser.addOption(skipCoreOption);
    parser.addOption(nonInteractiveOption);
    parser.addOption(quitAfterMsOption);
    parser.process(app);

    bool quitAfterMsOk = true;
    const int quitAfterMs = parser.isSet(quitAfterMsOption)
        ? parser.value(quitAfterMsOption).toInt(&quitAfterMsOk)
        : 0;
    if (!quitAfterMsOk || quitAfterMs < 0) {
        return 2;
    }

    if (parser.isSet(nonInteractiveOption)) {
        qputenv("SONGBIRD_NONINTERACTIVE", QByteArrayLiteral("1"));
    }

    const qint64 restartWaitPid = parser.isSet(restartWaitPidOption)
        ? parseRestartWaitPidArgument(parser.value(restartWaitPidOption))
        : 0;
    if (restartWaitPid > 0) {
        waitForProcessExit(restartWaitPid, 10000);
    }

    const bool interactivePromptsEnabled = startupAdminInteractivePromptsEnabled(
        parser.isSet(nonInteractiveOption),
        qEnvironmentVariableIsSet("SONGBIRD_NONINTERACTIVE"));
    const bool configuredTunEnabled = loadConfiguredTunEnabled(requestedConfigPath);
    const StartupAdminElevationDecision startupAdminElevation = evaluateStartupAdminElevation(
        isWindowsPlatform(),
        isProcessElevated(),
        interactivePromptsEnabled,
        configuredTunEnabled,
        QCoreApplication::arguments());
    if (startupAdminElevation.shouldPromptForElevation) {
        if (restartProcessAsAdministrator(
                QCoreApplication::applicationFilePath(),
                ensureConfigArgument(
                    startupAdminElevation.relaunchArguments,
                    requestedConfigPath,
                    resolvedConfigIsDefault))) {
            return 0;
        }
    }

    SingleInstanceBootstrap singleInstanceBootstrap(requestedConfigPath);
    const StartupSingleInstanceAcquireDecision singleInstanceDecision =
        evaluateStartupSingleInstanceAcquireDecision(
            parser.isSet(disableSingleInstanceOption),
            parser.isSet(adminRelaunchOption) || restartWaitPid > 0);
    if (!tryAcquireStartupSingleInstance(
            singleInstanceDecision,
            [&singleInstanceBootstrap]() {
                return singleInstanceBootstrap.tryAcquire();
            },
            [](int intervalMs) {
                // The restart handoff waits up to 100 x 100 ms for the previous instance to
                // release the guard. Without the sleep the retries spin at zero cost to the
                // old process and at full cost to this one, and the decision's retryIntervalMs
                // is quietly ignored -- a parameter nobody honours is worse than none, because
                // it reads as a bounded wait that is actually a busy loop.
                QThread::msleep(intervalMs);
            })) {
        DialogUtils::showInformation(
            nullptr,
            QStringLiteral("SongBird"),
            QCoreApplication::translate("main", "Another SongBird instance is already running."));
        return 0;
    }

    AppBootstrap bootstrap(
        requestedConfigPath,
        parser.isSet(startHiddenOption),
        parser.isSet(skipCoreOption));
    if (!bootstrap.run()) {
        return 1;
    }

    if (quitAfterMs > 0) {
        QTimer::singleShot(quitAfterMs, &app, &QCoreApplication::quit);
    }

    return app.exec();
}


