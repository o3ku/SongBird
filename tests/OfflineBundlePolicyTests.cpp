#include <QtTest>

#include <QTemporaryDir>
#include <QDir>
#include <QFile>

#include "appcore/OfflineBundlePolicy.h"

// The one fact that tells "fresh plain build, fetch the rule-sets" apart from "the offline bundle
// was unpacked here and is incomplete": the rule-set directory. The plain build does not have one
// until its first download creates it; the bundle unpacks one with every file inside. Getting
// this wrong is what showed a bundle user a 180-second wait per missing file and a "source
// unreachable" that said nothing about the real problem.
class OfflineBundlePolicyTests : public QObject
{
    Q_OBJECT

private slots:
    void aPlainBuildHasNoRuleSetDirectoryAndIsNotAnOfflineInstall();
    void anUnpackedBundleHasTheDirectoryAndIsAnOfflineInstall();
    void anEmptyPathIsNotAnOfflineInstall();
};

void OfflineBundlePolicyTests::aPlainBuildHasNoRuleSetDirectoryAndIsNotAnOfflineInstall()
{
    QTemporaryDir appDir;
    QVERIFY(appDir.isValid());
    const QString ruleSetDirectory = appDir.filePath(QStringLiteral("rule-set"));
    // The directory does not exist yet: nothing has been downloaded, nothing was unpacked.
    QVERIFY(!OfflineBundlePolicy::looksLikeOfflineInstall(ruleSetDirectory));

    // A file where the directory should be is not an unpack either -- the download will fail to
    // write into it, but that is a different (and louder) failure than a missing rule-set.
    QFile notADirectory(ruleSetDirectory);
    QVERIFY(notADirectory.open(QIODevice::WriteOnly));
    notADirectory.write("x");
    notADirectory.close();
    QVERIFY(!OfflineBundlePolicy::looksLikeOfflineInstall(ruleSetDirectory));
}

void OfflineBundlePolicyTests::anUnpackedBundleHasTheDirectoryAndIsAnOfflineInstall()
{
    QTemporaryDir appDir;
    QVERIFY(appDir.isValid());
    const QString ruleSetDirectory = appDir.filePath(QStringLiteral("rule-set"));
    QVERIFY(QDir().mkpath(ruleSetDirectory));
    // An unpacked bundle with a file lost: still an offline install, and that is the case the
    // sentence has to name -- the directory is the mark, not the file count.
    QVERIFY(OfflineBundlePolicy::looksLikeOfflineInstall(ruleSetDirectory));
}

void OfflineBundlePolicyTests::anEmptyPathIsNotAnOfflineInstall()
{
    QVERIFY(!OfflineBundlePolicy::looksLikeOfflineInstall(QString()));
    QVERIFY(!OfflineBundlePolicy::looksLikeOfflineInstall(QStringLiteral("   ")));
}

QTEST_MAIN(OfflineBundlePolicyTests)
#include "OfflineBundlePolicyTests.moc"
