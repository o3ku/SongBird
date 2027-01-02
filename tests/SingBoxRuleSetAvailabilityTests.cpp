#include <QtTest>

#include "backends/singbox/SingBoxRuleSetAvailability.h"
#include "common/GitHubUrls.h"
#include "common/SingBoxPaths.h"

class SingBoxRuleSetAvailabilityTests : public QObject {
    Q_OBJECT

private slots:
    void acceptsTheCategoriesUpstreamPublishes();
    void rejectsTheCategoriesUpstreamDoesNotPublish();
    void ruleSetTagValidationAcceptsPublishedCategoryShapes();
    void ruleSetTagValidationRejectsTraversalAndJunk();
    void ruleSetDownloadUrlRefusesInvalidTags();
};

void SingBoxRuleSetAvailabilityTests::acceptsTheCategoriesUpstreamPublishes()
{
    // Every one of these is a real file on the vendor's rule-set branch. A name
    // missing from the positive cases below the line is how `geoip-private`
    // slipped through: the default Rule profile named it for months while
    // sing-geoip published no such file, so the rule could never match.
    const QStringList published = {
        QStringLiteral("geosite-category-ads-all"),
        QStringLiteral("geosite-cn"),
        QStringLiteral("geosite-greatfire"),
        QStringLiteral("geosite-tld-!cn"),
        QStringLiteral("geoip-cn"),
    };

    for (const QString& tag : published) {
        QVERIFY2(isSingBoxRuleSetPublishedUpstream(tag),
                 qPrintable(QStringLiteral("%1 must be treated as published").arg(tag)));
    }
}

void SingBoxRuleSetAvailabilityTests::rejectsTheCategoriesUpstreamDoesNotPublish()
{
    const QStringList unpublished = {
        QStringLiteral("geosite-gfw"),
        QStringLiteral("geoip-telegram"),
        QStringLiteral("geoip-private"),
    };

    for (const QString& tag : unpublished) {
        QVERIFY2(!isSingBoxRuleSetPublishedUpstream(tag),
                 qPrintable(QStringLiteral("%1 has no file upstream and must be dropped").arg(tag)));
    }
}


void SingBoxRuleSetAvailabilityTests::ruleSetTagValidationAcceptsPublishedCategoryShapes()
{
    // The shapes upstream actually publishes, including the `!` categories
    // a naive alphanumeric allow-list would kill, plus the `+`, `.` and `_`
    // the allow-list deliberately keeps.
    const QStringList valid = {
        QStringLiteral("geosite-cn"),
        QStringLiteral("geosite-category-ads-all"),
        QStringLiteral("geosite-category-ai-!cn"),
        QStringLiteral("geosite-geolocation-!cn"),
        QStringLiteral("geosite-tld-!cn"),
        QStringLiteral("geoip-cn"),
        QStringLiteral("geosite-example+plus"),
        QStringLiteral("geosite-example.com"),
        QStringLiteral("geosite-example_name"),
    };
    for (const QString& tag : valid) {
        QVERIFY2(SingBoxPaths::isValidRuleSetTag(tag), qPrintable(tag));
    }
}

void SingBoxRuleSetAvailabilityTests::ruleSetTagValidationRejectsTraversalAndJunk()
{
    // The tag becomes a file name under rule-set/ and a URL path segment,
    // so anything that can walk out of either is refused, in both
    // separator spellings and encoded.
    const QStringList invalid = {
        QString(),
        QStringLiteral("cn"),
        QStringLiteral("geosite-"),
        QStringLiteral("geoip-"),
        QStringLiteral("geosite-../../x"),
        QStringLiteral("geosite-..\\..\\x"),
        QStringLiteral("geoip-../x"),
        QStringLiteral("geosite-cn/x"),
        QStringLiteral("geosite-cn\\x"),
        QStringLiteral("geosite-cn%2f..%2fx"),
        QStringLiteral("geosite-.."),
        QStringLiteral("geosite-a..b"),
        QStringLiteral("geosite-.hidden"),
        QStringLiteral("geosite- cn"),
        QStringLiteral("geosite-cn "),
        QStringLiteral("geosite-cn:ads"),
    };
    for (const QString& tag : invalid) {
        QVERIFY2(!SingBoxPaths::isValidRuleSetTag(tag), qPrintable(tag));
    }
}

void SingBoxRuleSetAvailabilityTests::ruleSetDownloadUrlRefusesInvalidTags()
{
    QVERIFY(!singRuleSetDownloadUrl(
                 singGeositeRepositoryPath(), QStringLiteral("geosite-../../x"))
                 .isValid());
    const QUrl url = singRuleSetDownloadUrl(
        singGeositeRepositoryPath(), QStringLiteral("geosite-category-ai-!cn"));
    QVERIFY(url.isValid());
    QVERIFY(url.toString().endsWith(
        QStringLiteral("rule-set/geosite-category-ai-!cn.srs")));
}

QTEST_MAIN(SingBoxRuleSetAvailabilityTests)
#include "SingBoxRuleSetAvailabilityTests.moc"
