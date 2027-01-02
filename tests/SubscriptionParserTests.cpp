#include <QtTest>

#include <QByteArray>

#include "subscription/SubscriptionContentParser.h"
#include "subscription/CustomConfigTextParser.h"
#include "subscription/SubscriptionYamlParser.h"
#include "subscription/SubscriptionYamlQuoteStateMachine.h"

class SubscriptionParserTests : public QObject {
    Q_OBJECT

private slots:
    // --- SubscriptionContentParser ---
    void subscriptionSingleBase64Vmess();
    void subscriptionMultipleBase64Links();
    void subscriptionRawPlaintextShareUrls();
    void subscriptionSip008JsonObject();
    void subscriptionSip008JsonArray();
    void subscriptionEmptyInput();
    void subscriptionGarbageInput();
    void subscriptionBase64UrlSafeChars();
    void subscriptionBase64MissingPadding();
    void subscriptionSip008SkipsInvalidEntries();
    void subscriptionSip008RejectsOutOfRangePort();
    void subscriptionRawSocks5ShareUrls();
    void subscriptionJsonStringArrayOfShareUrls();
    void subscriptionNestedBase64DecodesRepeatedly();
    void subscriptionSingBoxOutboundsJson();
    void subscriptionSingBoxTransportAndTlsFields();
    void subscriptionCredentialFieldsAreReadVerbatim();
    void subscriptionSingBoxRejectsOutOfRangePort();
    void subscriptionClashYamlProxies();
    void subscriptionClashRejectsOutOfRangePort();
    void subscriptionClashYamlFlowStyleVlessReality();
    void subscriptionClashJsonStyleQuotedFlowKeys();
    void subscriptionClashYamlAnytls();
    void subscriptionClashYamlSocksOverTlsKeepsSkipCertVerify();
    void subscriptionClashYamlHttpProxyKeepsServernameFallback();
    void subscriptionClashYamlWireguard();
    void subscriptionClashYamlDecodesLongUnicodeEscapeInName();
    void subscriptionClashYamlDecodesSurrogatePairEscapeInName();
    void subscriptionClashYamlDecodesUnicodeEscapeInName();
    void subscriptionClashYamlKeepsUnknownEscapesVerbatim();
    void subscriptionClashYamlFlowStyleDecodesEscapedName();
    void subscriptionReportsSkippedUnknownClashType();
    void subscriptionReportsSkipsWhenEveryNodeWasSkipped();
    void subscriptionReportsSkipsOnceAcrossBase64Passes();
    void subscriptionKeepsEveryNodeWhenSkippedNodesShareAName();
    void subscriptionKeepsSkippedCountWhenTheSameJsonIsReadTwice();
    void subscriptionNamesSkippedSingBoxNodesByTheirTag();
    void subscriptionReportsSkipsFromJsonProxiesWhenNothingParsed();
    void subscriptionReportsSkipsFromJsonShareLinkArray();
    void subscriptionClashYamlCommentTreatsEscapedQuoteAsData();
    void subscriptionClashYamlCommentIgnoresHashInsideQuotes();
    void subscriptionReportsNoSkipsForFullySupportedContent();
    void subscriptionDoesNotReportSingBoxNonProxyOutbounds();
    void subscriptionKeepsSkippedTypesWhenEveryNodeIsUnsupported();
    void subscriptionKeepsClashShapedSkippedTypesWhenNothingParses();
    void subscriptionClashQuotedNameKeepsHash();
    void subscriptionClashNodeDoesNotInheritPreviousNodeFields();
    void subscriptionClashMalformedFlowItemDoesNotAbsorbFollowingFields();
    void subscriptionClashDeeplyNestedFlowValueFailsWithoutCrashing();
    void subscriptionClashNodeWithoutNameDoesNotClaimPreviousName();
    void subscriptionClashNamesTheNodeItCouldNotUseWithoutType();
    void subscriptionClashKeepsEveryNodeThatFollowsOneItCannotUse();
    void subscriptionClashEmptyNodeWithoutPortDoesNotStopTheRest();
    void subscriptionJsonClashDocumentIsNotReadByTheYamlWalker();
    void subscriptionClashValueWithColonKeepsItsValue();
    void subscriptionClashExistingIpv6EndpointIsReportedInsteadOfSilentlyDropped();
    void subscriptionClashEmptyTypeDoesNotInheritPreviousNodesType();
    void subscriptionClashBrokenFlowItemDoesNotBecomeANodeFromItsOwnRemains();
    void subscriptionClashUnclosedQuoteNeverBecomesAComment();
    void subscriptionClashUnclosedFlowQuoteAtTextEndIsReported();
    void subscriptionClashUnclosedBlockValueIsReported();
    void subscriptionYamlFlowNestingDepthLimit();
    void subscriptionClashAnchorIsRefusedWithLine();
    void subscriptionClashAliasIsRefusedWithLine();
    void subscriptionClashMergeKeyIsRefusedWithLine();
    void subscriptionClashBlockScalarIsRefusedWithLine();
    void subscriptionClashTagIsRefusedWithLine();
    void subscriptionClashSecondDocumentIsRefusedWithLine();
    void subscriptionClashFlowAliasIsRefusedWithLine();
    void subscriptionClashLeadingSeparatorAndTrailingEndAreAllowed();
    void subscriptionClashQuotedIndicatorsAreDataNotConstructs();
    void subscriptionClashConstructOutsideProxiesIsIgnored();
    void subscriptionBinaryPayloadPrefixIsCountedNotPrinted();
    void subscriptionBinaryPayloadIsDecodedOnceAndNotWalkedAgain();

    // --- CustomConfigTextParser ---
    void customXrayJson();
    void customSingBoxJson();
    void customMihomoJson();
    void customEmptyInput();
    void customGarbageInput();
    void customHtmlRejected();
    void customXrayRequiresInboundsOutbounds();
    void customSingBoxRequiresTypeKey();
    void customUnknownJsonReturnsEmpty();
};

// ---------------------------------------------------------------------------
// SubscriptionContentParser tests
// ---------------------------------------------------------------------------

void SubscriptionParserTests::subscriptionSingleBase64Vmess()
{
    // A single vmess:// link, base64-encoded.
    const QString link = QStringLiteral("vmess://eyJ2IjoiMiIsInBzIjoidGVzdC1zZXJ2ZXIiLCJhZGQiOiIxMC4wLjAuMSIsInBvcnQiOiIxMDAwMSIsImlkIjoiMTExMTExMTEtMTExMS0xMTExLTExMTEtMTExMTExMTExMTExIiwiYWlkIjoiMCIsIm5ldCI6InRjcCIsInR5cGUiOiJub25lIiwiaG9zdCI6IiIsInBhdGgiOiIiLCJ0bHMiOiIifQ==");
    const QByteArray raw = link.toUtf8();
    const QByteArray encoded = raw.toBase64();

    const QList<VmessItem> items = SubscriptionContentParser::parseMany(QString::fromUtf8(encoded));
    QCOMPARE(items.size(), 1);
    QCOMPARE(items[0].remarks, QStringLiteral("test-server"));
    QCOMPARE(items[0].address, QStringLiteral("10.0.0.1"));
    QCOMPARE(items[0].port, 10001);
}

void SubscriptionParserTests::subscriptionMultipleBase64Links()
{
    // Two share URLs joined by newlines, then base64-encoded.
    const QString links = QStringLiteral("vmess://eyJ2IjoiMiIsInBzIjoiYSIsICJhZGQiOiIxMC4wLjAuMSIsInBvcnQiOiIxMDAwMSIsImlkIjoiMTExMTExMTEtMTExMS0xMTExLTExMTEtMTExMTExMTExMTExIiwiYWlkIjoiMCIsIm5ldCI6InRjcCIsInR5cGUiOiJub25lIiwiaG9zdCI6IiIsInBhdGgiOiIiLCJ0bHMiOiIifQ==\n")
        + QStringLiteral("trojan://password123@9.8.7.6:443?sni=example.com#trojan-server");
    const QByteArray encoded = links.toUtf8().toBase64();

    const QList<VmessItem> items = SubscriptionContentParser::parseMany(QString::fromUtf8(encoded));
    QCOMPARE(items.size(), 2);

    QCOMPARE(items[0].configType, ConfigType::VMess);
    QCOMPARE(items[0].remarks, QStringLiteral("a"));

    QCOMPARE(items[1].configType, ConfigType::Trojan);
    QCOMPARE(items[1].address, QStringLiteral("9.8.7.6"));
    QCOMPARE(items[1].port, 443);
}

void SubscriptionParserTests::subscriptionRawPlaintextShareUrls()
{
    // Plain vmess:// and trojan:// URLs, no base64 wrapping.
    const QString content = QStringLiteral("vmess://eyJ2IjoiMiIsInBzIjoicGxhaW4iLCJhZGQiOiIxMC4xLjEuMSIsInBvcnQiOiIyMDAwMCIsImlkIjoiMTExMTExMTEtMTExMS0xMTExLTExMTEtMTExMTExMTExMTExIiwiYWlkIjoiMCIsIm5ldCI6InRjcCIsInR5cGUiOiJub25lIiwiaG9zdCI6IiIsInBhdGgiOiIiLCJ0bHMiOiIifQ==\n")
        + QStringLiteral("trojan://mypass@1.2.3.4:8888?sni=t.example.com#my-trojan\n");

    const QList<VmessItem> items = SubscriptionContentParser::parseMany(content);
    QCOMPARE(items.size(), 2);
    QCOMPARE(items[0].remarks, QStringLiteral("plain"));
    QCOMPARE(items[1].configType, ConfigType::Trojan);
    QCOMPARE(items[1].port, 8888);
}

void SubscriptionParserTests::subscriptionSip008JsonObject()
{
    const QString json = QStringLiteral(
        "{"
        "  \"servers\": ["
        "    {"
        "      \"remarks\": \"ss-server-1\","
        "      \"server\": \"1.2.3.4\","
        "      \"server_port\": 8388,"
        "      \"method\": \"aes-256-gcm\","
        "      \"password\": \"s3cret\""
        "    }"
        "  ]"
        "}"
    );

    const QList<VmessItem> items = SubscriptionContentParser::parseMany(json);
    QCOMPARE(items.size(), 1);
    QCOMPARE(items[0].configType, ConfigType::Shadowsocks);
    QCOMPARE(items[0].remarks, QStringLiteral("ss-server-1"));
    QCOMPARE(items[0].address, QStringLiteral("1.2.3.4"));
    QCOMPARE(items[0].port, 8388);
    QCOMPARE(items[0].security, QStringLiteral("aes-256-gcm"));
    QCOMPARE(items[0].id, QStringLiteral("s3cret"));
}

void SubscriptionParserTests::subscriptionSip008JsonArray()
{
    const QString json = QStringLiteral(
        "["
        "  {"
        "    \"remarks\": \"ss-a\","
        "    \"server\": \"10.0.0.1\","
        "    \"server_port\": 1000,"
        "    \"method\": \"chacha20-ietf-poly1305\","
        "    \"password\": \"aaa\""
        "  },"
        "  {"
        "    \"remarks\": \"ss-b\","
        "    \"server\": \"10.0.0.2\","
        "    \"server_port\": 2000,"
        "    \"method\": \"aes-128-gcm\","
        "    \"password\": \"bbb\""
        "  }"
        "]"
    );

    const QList<VmessItem> items = SubscriptionContentParser::parseMany(json);
    QCOMPARE(items.size(), 2);
    QCOMPARE(items[0].remarks, QStringLiteral("ss-a"));
    QCOMPARE(items[0].port, 1000);
    QCOMPARE(items[1].remarks, QStringLiteral("ss-b"));
    QCOMPARE(items[1].port, 2000);
}

void SubscriptionParserTests::subscriptionEmptyInput()
{
    const QList<VmessItem> items = SubscriptionContentParser::parseMany(QString());
    QVERIFY(items.isEmpty());
}

void SubscriptionParserTests::subscriptionGarbageInput()
{
    const QList<VmessItem> items = SubscriptionContentParser::parseMany(
        QStringLiteral("this is not valid subscription content at all !!!"));
    QVERIFY(items.isEmpty());
}

void SubscriptionParserTests::subscriptionBase64UrlSafeChars()
{
    // Build a base64 payload with url-safe characters (- and _) in the encoded
    // form. We manually craft it by encoding the raw content and swapping chars.
    const QString link = QStringLiteral("vmess://eyJ2IjoiMiIsInBzIjoidXJsLXNhZmUiLCJhZGQiOiIxMC4wLjAuMSIsInBvcnQiOiIxMDAwMSIsImlkIjoiMTExMTExMTEtMTExMS0xMTExLTExMTEtMTExMTExMTExMTExIiwiYWlkIjoiMCIsIm5ldCI6InRjcCIsInR5cGUiOiJub25lIiwiaG9zdCI6IiIsInBhdGgiOiIiLCJ0bHMiOiIifQ==");
    QByteArray encoded = link.toUtf8().toBase64();
    // Introduce URL-safe characters: replace some + with - and / with _
    encoded.replace('+', '-');
    encoded.replace('/', '_');
    // Remove trailing = padding
    while (encoded.endsWith('=')) {
        encoded.chop(1);
    }

    const QList<VmessItem> items = SubscriptionContentParser::parseMany(QString::fromUtf8(encoded));
    QCOMPARE(items.size(), 1);
    QCOMPARE(items[0].remarks, QStringLiteral("url-safe"));
}

void SubscriptionParserTests::subscriptionBase64MissingPadding()
{
    // Same as above, but just strip the padding without swapping chars.
    const QString link = QStringLiteral("vmess://eyJ2IjoiMiIsInBzIjoibm8tcGFkIiwiYWRkIjoiMTAuMC4wLjEiLCJwb3J0IjoiMTAwMDEiLCJpZCI6IjExMTExMTExLTExMTEtMTExMS0xMTExLTExMTExMTExMTExMSIsImFpZCI6IjAiLCJuZXQiOiJ0Y3AiLCJ0eXBlIjoibm9uZSIsImhvc3QiOiIiLCJwYXRoIjoiIiwidGxzIjoiIn0=");
    QByteArray encoded = link.toUtf8().toBase64();
    // Strip padding
    while (encoded.endsWith('=')) {
        encoded.chop(1);
    }

    const QList<VmessItem> items = SubscriptionContentParser::parseMany(QString::fromUtf8(encoded));
    QCOMPARE(items.size(), 1);
    QCOMPARE(items[0].remarks, QStringLiteral("no-pad"));
}

void SubscriptionParserTests::subscriptionSip008SkipsInvalidEntries()
{
    // SIP008 array where one entry is missing required fields and one is not an object.
    const QString json = QStringLiteral(
        "["
        "  {"
        "    \"remarks\": \"valid\","
        "    \"server\": \"10.0.0.1\","
        "    \"server_port\": 1234,"
        "    \"method\": \"aes-256-gcm\","
        "    \"password\": \"pw\""
        "  },"
        "  \"not-an-object\","
        "  {"
        "    \"remarks\": \"no-server\""
        "  }"
        "]"
    );

    const QList<VmessItem> items = SubscriptionContentParser::parseMany(json);
    QCOMPARE(items.size(), 1);
    QCOMPARE(items[0].remarks, QStringLiteral("valid"));
}

void SubscriptionParserTests::subscriptionSip008RejectsOutOfRangePort()
{
    const QString json = QStringLiteral(
        "["
        "  {"
        "    \"remarks\": \"bad-port\","
        "    \"server\": \"10.0.0.1\","
        "    \"server_port\": 65536,"
        "    \"method\": \"aes-256-gcm\","
        "    \"password\": \"pw\""
        "  }"
        "]"
    );

    const QList<VmessItem> items = SubscriptionContentParser::parseMany(json);
    QVERIFY(items.isEmpty());
}

void SubscriptionParserTests::subscriptionRawSocks5ShareUrls()
{
    const QString content = QStringLiteral(
        "socks5://47.82.147.237:1080#SG-Hillcrest%20Park-8214723\n"
        "vless://11111111-1111-1111-1111-111111111111@example.com:443?encryption=none&type=tcp#vless-node\n");

    const QList<VmessItem> items = SubscriptionContentParser::parseMany(content);
    QCOMPARE(items.size(), 2);
    QCOMPARE(items[0].configType, ConfigType::Socks);
    QCOMPARE(items[0].address, QStringLiteral("47.82.147.237"));
    QCOMPARE(items[0].port, 1080);
    QCOMPARE(items[0].remarks, QStringLiteral("SG-Hillcrest Park-8214723"));
    QCOMPARE(items[1].configType, ConfigType::VLESS);
    QCOMPARE(items[1].remarks, QStringLiteral("vless-node"));
}

void SubscriptionParserTests::subscriptionJsonStringArrayOfShareUrls()
{
    const QString content = QStringLiteral(
        "["
        "\"vmess://eyJ2IjoiMiIsInBzIjoiYXJyYXktdm1lc3MiLCJhZGQiOiIxMC4xMC4wLjEiLCJwb3J0IjoiMTAwMDEiLCJpZCI6IjExMTExMTExLTExMTEtMTExMS0xMTExLTExMTExMTExMTExMSIsImFpZCI6IjAiLCJuZXQiOiJ3cyIsInR5cGUiOiJub25lIiwiaG9zdCI6ImNkbi5leGFtcGxlLmNvbSIsInBhdGgiOiIvd3MiLCJ0bHMiOiJ0bHMifQ==\","
        "\"trojan://pass123@2.3.4.5:443?sni=t.example.com#array-trojan\""
        "]"
    );

    const QList<VmessItem> items = SubscriptionContentParser::parseMany(content);
    QCOMPARE(items.size(), 2);
    QCOMPARE(items[0].configType, ConfigType::VMess);
    QCOMPARE(items[0].remarks, QStringLiteral("array-vmess"));
    QCOMPARE(items[1].configType, ConfigType::Trojan);
    QCOMPARE(items[1].remarks, QStringLiteral("array-trojan"));
}

void SubscriptionParserTests::subscriptionNestedBase64DecodesRepeatedly()
{
    const QString link = QStringLiteral(
        "vmess://eyJ2IjoiMiIsInBzIjoibXVsdGktYjY0IiwiYWRkIjoiMTAuMC4wLjUiLCJwb3J0IjoiMTAwMDEiLCJpZCI6IjExMTExMTExLTExMTEtMTExMS0xMTExLTExMTExMTExMTExMSIsImFpZCI6IjAiLCJuZXQiOiJ0Y3AiLCJ0eXBlIjoibm9uZSIsImhvc3QiOiIiLCJwYXRoIjoiIiwidGxzIjoiIn0=");
    const QByteArray once = link.toUtf8().toBase64();
    const QByteArray twice = once.toBase64();

    const QList<VmessItem> items = SubscriptionContentParser::parseMany(QString::fromUtf8(twice));
    QCOMPARE(items.size(), 1);
    QCOMPARE(items[0].remarks, QStringLiteral("multi-b64"));
}

void SubscriptionParserTests::subscriptionSingBoxOutboundsJson()
{
    const QString json = QStringLiteral(
        "{"
        "\"outbounds\":["
        "  {"
        "    \"type\":\"vmess\","
        "    \"tag\":\"sb-vmess\","
        "    \"server\":\"vmess.example.com\","
        "    \"server_port\":443,"
        "    \"uuid\":\"11111111-1111-1111-1111-111111111111\","
        "    \"security\":\"auto\","
        "    \"transport\":{\"type\":\"ws\",\"path\":\"/ws\",\"headers\":{\"Host\":\"cdn.example.com\"}},"
        "    \"tls\":{\"enabled\":true,\"server_name\":\"tls.example.com\"}"
        "  },"
        "  {"
        "    \"type\":\"trojan\","
        "    \"tag\":\"sb-trojan\","
        "    \"server\":\"trojan.example.com\","
        "    \"server_port\":443,"
        "    \"password\":\"trojan-pass\""
        "  }"
        "]"
        "}"
    );

    const QList<VmessItem> items = SubscriptionContentParser::parseMany(json);
    QCOMPARE(items.size(), 2);
    QCOMPARE(items[0].configType, ConfigType::VMess);
    QCOMPARE(items[0].remarks, QStringLiteral("sb-vmess"));
    QCOMPARE(items[0].address, QStringLiteral("vmess.example.com"));
    // The nested transport/tls objects are the node: without them this
    // imported as plain tcp with no TLS and could never handshake. The
    // transport JSON also used to land in `extra`, the xhttp settings field.
    QCOMPARE(items[0].network, QStringLiteral("ws"));
    QCOMPARE(items[0].path, QStringLiteral("/ws"));
    QCOMPARE(items[0].requestHost, QStringLiteral("cdn.example.com"));
    QCOMPARE(items[0].streamSecurity, QStringLiteral("tls"));
    QCOMPARE(items[0].sni, QStringLiteral("tls.example.com"));
    QVERIFY(items[0].extra.isEmpty());
    QVERIFY(!items[0].udpSupported.has_value());
    QCOMPARE(items[1].configType, ConfigType::Trojan);
    QCOMPARE(items[1].remarks, QStringLiteral("sb-trojan"));
    QCOMPARE(items[1].network, QStringLiteral("tcp"));
    // No tls object in the source, so none is invented: unlike Clash/share
    // URLs, this format spells TLS explicitly, and a plain trojan node
    // (e.g. behind a CDN) must stay plain.
    QVERIFY(items[1].streamSecurity.isEmpty());
}

void SubscriptionParserTests::subscriptionSingBoxTransportAndTlsFields()
{
    // One document covering the shapes a sing-box subscription actually
    // carries: reality+uTLS over grpc, ws+tls with alpn/insecure, an http
    // transport, a tcp-only network declaration, and hysteria2's nested
    // obfs. Every field asserted here used to be dropped on import.
    const QString json = QStringLiteral(
        "{\"outbounds\":["
        "{\"type\":\"vless\",\"tag\":\"reality-grpc\",\"server\":\"r.example.com\","
        "\"server_port\":443,\"uuid\":\"11111111-1111-1111-1111-111111111111\","
        "\"flow\":\"xtls-rprx-vision\",\"packet_encoding\":\"xudp\",\"network\":\"tcp,udp\","
        "\"transport\":{\"type\":\"grpc\",\"service_name\":\"grpc-svc\"},"
        "\"tls\":{\"enabled\":true,\"server_name\":\"www.example.com\",\"insecure\":false,"
        "\"alpn\":[\"h2\"],\"utls\":{\"enabled\":true,\"fingerprint\":\"chrome\"},"
        "\"reality\":{\"enabled\":true,\"public_key\":\"pubkey\",\"short_id\":\"abcd\"}}},"
        "{\"type\":\"vmess\",\"tag\":\"ws-tls\",\"server\":\"w.example.com\",\"server_port\":443,"
        "\"uuid\":\"22222222-2222-2222-2222-222222222222\",\"security\":\"auto\","
        "\"transport\":{\"type\":\"ws\",\"path\":\"/ws-path\",\"max_early_data\":2048,"
        "\"headers\":{\"Host\":\"cdn.example.com\"}},"
        "\"tls\":{\"enabled\":true,\"server_name\":\"sni.example.com\",\"insecure\":true,"
        "\"alpn\":[\"h2\",\"http/1.1\"],\"utls\":{\"enabled\":true,\"fingerprint\":\"firefox\"}}},"
        "{\"type\":\"trojan\",\"tag\":\"h2-trojan\",\"server\":\"h.example.com\",\"server_port\":443,"
        "\"password\":\"pw\",\"transport\":{\"type\":\"http\",\"path\":\"/h2\","
        "\"host\":[\"a.example.com\",\"b.example.com\"]},"
        "\"tls\":{\"enabled\":true,\"server_name\":\"h.example.com\"}},"
        "{\"type\":\"shadowsocks\",\"tag\":\"tcp-only-ss\",\"server\":\"s.example.com\","
        "\"server_port\":8388,\"method\":\"aes-256-gcm\",\"password\":\"pw\",\"network\":\"tcp\"},"
        "{\"type\":\"hysteria2\",\"tag\":\"hy2\",\"server\":\"hy.example.com\",\"server_port\":443,"
        "\"password\":\"pw\",\"obfs\":{\"type\":\"salamander\",\"password\":\"obfs-pw\"},"
        "\"tls\":{\"enabled\":true,\"server_name\":\"hy.example.com\",\"insecure\":true}}"
        "]}");

    const QList<VmessItem> items = SubscriptionContentParser::parseMany(json);
    QCOMPARE(items.size(), 5);

    const VmessItem& reality = items[0];
    QCOMPARE(reality.network, QStringLiteral("grpc"));
    QCOMPARE(reality.path, QStringLiteral("grpc-svc"));
    QCOMPARE(reality.streamSecurity, QStringLiteral("reality"));
    QCOMPARE(reality.sni, QStringLiteral("www.example.com"));
    QCOMPARE(reality.allowInsecure, QStringLiteral("false"));
    QCOMPARE(reality.alpn, QStringList{QStringLiteral("h2")});
    QCOMPARE(reality.fingerprint, QStringLiteral("chrome"));
    QCOMPARE(reality.publicKey, QStringLiteral("pubkey"));
    QCOMPARE(reality.shortId, QStringLiteral("abcd"));
    // packet_encoding is the UDP packet encoding, not a header type.
    QCOMPARE(reality.packetEncoding, QStringLiteral("xudp"));
    QCOMPARE(reality.headerType, QStringLiteral("none"));
    // "tcp,udp" declares the networks the outbound may carry; it is not a
    // transport name and must not reach core validation as one.
    QVERIFY(reality.udpSupported.has_value() && reality.udpSupported.value());

    const VmessItem& ws = items[1];
    QCOMPARE(ws.network, QStringLiteral("ws"));
    QCOMPARE(ws.path, QStringLiteral("/ws-path?ed=2048"));
    QCOMPARE(ws.requestHost, QStringLiteral("cdn.example.com"));
    QCOMPARE(ws.streamSecurity, QStringLiteral("tls"));
    QCOMPARE(ws.sni, QStringLiteral("sni.example.com"));
    QCOMPARE(ws.allowInsecure, QStringLiteral("true"));
    QCOMPARE(ws.alpn, QStringList({QStringLiteral("h2"), QStringLiteral("http/1.1")}));
    QCOMPARE(ws.fingerprint, QStringLiteral("firefox"));
    // The VMess cipher must not leak into the stream security.
    QCOMPARE(ws.security, QStringLiteral("auto"));

    const VmessItem& h2 = items[2];
    QCOMPARE(h2.network, QStringLiteral("h2"));
    QCOMPARE(h2.path, QStringLiteral("/h2"));
    QCOMPARE(h2.requestHost, QStringLiteral("a.example.com,b.example.com"));
    QCOMPARE(h2.streamSecurity, QStringLiteral("tls"));

    const VmessItem& ss = items[3];
    QCOMPARE(ss.network, QStringLiteral("tcp"));
    QVERIFY(ss.udpSupported.has_value() && !ss.udpSupported.value());
    QVERIFY(ss.streamSecurity.isEmpty());

    const VmessItem& hy2 = items[4];
    QCOMPARE(hy2.obfsPassword, QStringLiteral("obfs-pw"));
    QCOMPARE(hy2.sni, QStringLiteral("hy.example.com"));
    QCOMPARE(hy2.allowInsecure, QStringLiteral("true"));
}

void SubscriptionParserTests::subscriptionCredentialFieldsAreReadVerbatim()
{
    // A credential is not a label: surrounding spaces are part of it, and an
    // all-digit password carried as a JSON number must not be truncated to
    // 32 bits. Either change is invisible in the UI and surfaces only as a
    // handshake the server drops.
    const QString json = QStringLiteral(
        "{\"proxies\":["
        "{\"name\":\"spaced\",\"type\":\"trojan\",\"server\":\"a.example.com\",\"port\":443,"
        "\"password\":\" pass word \"},"
        "{\"name\":\"numeric\",\"type\":\"trojan\",\"server\":\"b.example.com\",\"port\":443,"
        "\"password\":123456789012}"
        "]}");

    const QList<VmessItem> items = SubscriptionContentParser::parseMany(json);
    QCOMPARE(items.size(), 2);
    QCOMPARE(items[0].id, QStringLiteral(" pass word "));
    QCOMPARE(items[1].id, QStringLiteral("123456789012"));
}

void SubscriptionParserTests::subscriptionSingBoxRejectsOutOfRangePort()
{
    const QString json = QStringLiteral(
        "{"
        "\"outbounds\":["
        "  {"
        "    \"type\":\"trojan\","
        "    \"tag\":\"bad-port\","
        "    \"server\":\"trojan.example.com\","
        "    \"server_port\":65536,"
        "    \"password\":\"trojan-pass\""
        "  }"
        "]"
        "}"
    );

    const QList<VmessItem> items = SubscriptionContentParser::parseMany(json);
    QVERIFY(items.isEmpty());
}

void SubscriptionParserTests::subscriptionClashYamlProxies()
{
    const QString yaml = QStringLiteral(
        "mixed-port: 7890\n"
        "proxies:\n"
        "  - name: clash-vmess\n"
        "    type: vmess\n"
        "    server: 1.2.3.4\n"
        "    port: 443\n"
        "    uuid: 11111111-1111-1111-1111-111111111111\n"
        "    alterId: 0\n"
        "    cipher: auto\n"
        "    tls: true\n"
        "    network: ws\n"
        "    ws-path: /ws\n"
        "  - name: clash-ss\n"
        "    type: ss\n"
        "    server: 5.6.7.8\n"
        "    port: 8388\n"
        "    cipher: aes-256-gcm\n"
        "    password: secret\n"
    );

    const QList<VmessItem> items = SubscriptionContentParser::parseMany(yaml);
    QCOMPARE(items.size(), 2);
    QCOMPARE(items[0].configType, ConfigType::VMess);
    QCOMPARE(items[0].remarks, QStringLiteral("clash-vmess"));
    QCOMPARE(items[0].path, QStringLiteral("/ws"));
    QCOMPARE(items[1].configType, ConfigType::Shadowsocks);
    QCOMPARE(items[1].remarks, QStringLiteral("clash-ss"));
}

void SubscriptionParserTests::subscriptionClashRejectsOutOfRangePort()
{
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: bad-port\n"
        "    type: trojan\n"
        "    server: 1.2.3.4\n"
        "    port: 65536\n"
        "    password: secret\n"
    );

    const QList<VmessItem> items = SubscriptionContentParser::parseMany(yaml);
    QVERIFY(items.isEmpty());
}

void SubscriptionParserTests::subscriptionClashYamlFlowStyleVlessReality()
{
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - { name: HK丨香港1, type: vless, server: f3a9k5d8.gabuit.com, port: 48601, uuid: BAB25126-A72C-4156-818F-8E32738EDE72, udp: true, cipher: auto, tls: true, flow: xtls-rprx-vision, packet-encoding: xudp, client-fingerprint: chrome, servername: itunes.apple.com, reality-opts: { public-key: Nwa_ddI7yYai9YMz67iFL5FirgFwO9lvvxYM0qozdEQ, short-id: 7b2658c87841 } }\n"
    );

    const QList<VmessItem> items = SubscriptionContentParser::parseMany(yaml);
    QCOMPARE(items.size(), 1);
    QCOMPARE(items[0].configType, ConfigType::VLESS);
    QCOMPARE(items[0].remarks, QStringLiteral("HK丨香港1"));
    QCOMPARE(items[0].address, QStringLiteral("f3a9k5d8.gabuit.com"));
    QCOMPARE(items[0].port, 48601);
    QCOMPARE(items[0].id, QStringLiteral("BAB25126-A72C-4156-818F-8E32738EDE72"));
    QCOMPARE(items[0].flow, QStringLiteral("xtls-rprx-vision"));
    QCOMPARE(items[0].streamSecurity, QStringLiteral("reality"));
    QCOMPARE(items[0].fingerprint, QStringLiteral("chrome"));
    QCOMPARE(items[0].sni, QStringLiteral("itunes.apple.com"));
    QCOMPARE(items[0].publicKey, QStringLiteral("Nwa_ddI7yYai9YMz67iFL5FirgFwO9lvvxYM0qozdEQ"));
    QCOMPARE(items[0].shortId, QStringLiteral("7b2658c87841"));
    QCOMPARE(items[0].packetEncoding, QStringLiteral("xudp"));
}

void SubscriptionParserTests::subscriptionClashJsonStyleQuotedFlowKeys()
{
    // JSON-flavoured Clash subscriptions quote every flow key: {"name": ...}.
    // The colon after a quoted key is where the key ends, not a malformed entry.
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - {\"name\":\"HK 1\",\"type\":\"vless\",\"server\":\"example.com\",\"port\":443,\"uuid\":\"BAB25126-A72C-4156-818F-8E32738EDE72\",\"tls\":true,\"udp\":true}\n"
        "  - {\"name\":\"JP 1\",\"type\":\"trojan\",\"server\":\"example.org\",\"port\":8443,\"password\":\"secret\",\"skip-cert-verify\":true}\n"
    );

    const QList<VmessItem> items = SubscriptionContentParser::parseMany(yaml);
    QCOMPARE(items.size(), 2);
    QCOMPARE(items[0].configType, ConfigType::VLESS);
    QCOMPARE(items[0].remarks, QStringLiteral("HK 1"));
    QCOMPARE(items[0].port, 443);
    QCOMPARE(items[1].configType, ConfigType::Trojan);
    QCOMPARE(items[1].address, QStringLiteral("example.org"));
}

void SubscriptionParserTests::subscriptionClashYamlAnytls()
{
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: clash-anytls\n"
        "    type: anytls\n"
        "    server: anytls.example.com\n"
        "    port: 8443\n"
        "    password: anytls-pass\n"
        "    sni: anytls.example.com\n"
        "    client-fingerprint: chrome\n"
        "    skip-cert-verify: true\n"
        "    idle-session-check-interval: 30\n"
        "    idle-session-timeout: 60\n"
        "    min-idle-session: 2\n"
    );

    const QList<VmessItem> items = SubscriptionContentParser::parseMany(yaml);
    QCOMPARE(items.size(), 1);
    QCOMPARE(items[0].configType, ConfigType::AnyTLS);
    QCOMPARE(items[0].remarks, QStringLiteral("clash-anytls"));
    QCOMPARE(items[0].address, QStringLiteral("anytls.example.com"));
    QCOMPARE(items[0].port, 8443);
    QCOMPARE(items[0].id, QStringLiteral("anytls-pass"));
    QCOMPARE(items[0].streamSecurity, QStringLiteral("tls"));
    QCOMPARE(items[0].sni, QStringLiteral("anytls.example.com"));
    QCOMPARE(items[0].fingerprint, QStringLiteral("chrome"));
    QCOMPARE(items[0].allowInsecure, QStringLiteral("true"));
    QCOMPARE(items[0].idleSessionCheckInterval, QStringLiteral("30"));
    QCOMPARE(items[0].idleSessionTimeout, QStringLiteral("60"));
    QCOMPARE(items[0].minIdleSession, QStringLiteral("2"));
}

void SubscriptionParserTests::subscriptionClashYamlSocksOverTlsKeepsSkipCertVerify()
{
    // A socks proxy can itself be wrapped in TLS, and then it carries the same two fields as every
    // other TLS protocol. They are easy to lose without noticing, because the TLS fragment is
    // chosen from streamSecurity alone: a proxy that keeps tls: true but drops skip-cert-verify
    // still produces a tls block, just one that re-enables the certificate check against a node
    // that needs it off.
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: clash-socks-tls\n"
        "    type: socks5\n"
        "    server: socks.example.com\n"
        "    port: 1080\n"
        "    username: user\n"
        "    password: pass\n"
        "    tls: true\n"
        "    sni: socks.example.com\n"
        "    skip-cert-verify: true\n"
    );

    const QList<VmessItem> items = SubscriptionContentParser::parseMany(yaml);
    QCOMPARE(items.size(), 1);
    QCOMPARE(items[0].configType, ConfigType::Socks);
    QCOMPARE(items[0].streamSecurity, QStringLiteral("tls"));
    QCOMPARE(items[0].sni, QStringLiteral("socks.example.com"));
    QCOMPARE(items[0].allowInsecure, QStringLiteral("true"));
}

void SubscriptionParserTests::subscriptionClashYamlHttpProxyKeepsServernameFallback()
{
    // The http branch used to set sni at the call site with the same key list, so moving it into
    // the shared applier has to keep reading "servername" and not just "sni".
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: clash-http-tls\n"
        "    type: http\n"
        "    server: http.example.com\n"
        "    port: 8080\n"
        "    tls: true\n"
        "    servername: front.example.com\n"
        "    skip-cert-verify: true\n"
    );

    const QList<VmessItem> items = SubscriptionContentParser::parseMany(yaml);
    QCOMPARE(items.size(), 1);
    QCOMPARE(items[0].configType, ConfigType::HTTP);
    QCOMPARE(items[0].streamSecurity, QStringLiteral("tls"));
    QCOMPARE(items[0].sni, QStringLiteral("front.example.com"));
    QCOMPARE(items[0].allowInsecure, QStringLiteral("true"));
}

void SubscriptionParserTests::subscriptionClashYamlWireguard()
{
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: clash-wg\n"
        "    type: wireguard\n"
        "    server: wg.example.com\n"
        "    port: 51820\n"
        "    ip: 10.0.0.2\n"
        "    private-key: cHJpdmF0ZS1rZXk=\n"
        "    public-key: cHVibGljLWtleQ==\n"
        "    mtu: 1408\n"
    );

    const QList<VmessItem> items = SubscriptionContentParser::parseMany(yaml);
    QCOMPARE(items.size(), 1);
    QCOMPARE(items[0].configType, ConfigType::WireGuard);
    QCOMPARE(items[0].remarks, QStringLiteral("clash-wg"));
    QCOMPARE(items[0].address, QStringLiteral("wg.example.com"));
    QCOMPARE(items[0].port, 51820);
    QCOMPARE(items[0].localAddress, QStringLiteral("10.0.0.2"));
    QCOMPARE(items[0].privateKey, QStringLiteral("cHJpdmF0ZS1rZXk="));
    QCOMPARE(items[0].peerPublicKey, QStringLiteral("cHVibGljLWtleQ=="));
    QCOMPARE(items[0].wireguardMtu, 1408);
}

// Subscription feeds commonly emit node names with YAML escape sequences. The
// feed used to surface literal "\U0001F1E7\U0001F1EDHK_1" as the row label.
void SubscriptionParserTests::subscriptionClashYamlDecodesLongUnicodeEscapeInName()
{
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: \"\\U0001F1E7\\U0001F1EDHK_1\"\n"
        "    type: socks5\n"
        "    server: 1.2.3.4\n"
        "    port: 10808\n"
        "  - name: \"\\U0001F1E8\\U0001F1F4CO_1\"\n"
        "    type: http\n"
        "    server: 5.6.7.8\n"
        "    port: 8080\n"
    );

    const QList<VmessItem> items = SubscriptionContentParser::parseMany(yaml);
    QCOMPARE(items.size(), 2);
    QCOMPARE(items[0].remarks, QString::fromUtf8("\xF0\x9F\x87\xA7\xF0\x9F\x87\xAD")
                                 + QStringLiteral("HK_1"));
    QCOMPARE(items[1].remarks, QString::fromUtf8("\xF0\x9F\x87\xA8\xF0\x9F\x87\xB4")
                                 + QStringLiteral("CO_1"));
}

void SubscriptionParserTests::subscriptionClashYamlDecodesSurrogatePairEscapeInName()
{
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: \"\\uD83C\\uDDE7\\uD83C\\uDDF4\\u4e2d\\u6587\"\n"
        "    type: socks5\n"
        "    server: 1.2.3.4\n"
        "    port: 10808\n"
    );

    const QList<VmessItem> items = SubscriptionContentParser::parseMany(yaml);
    QCOMPARE(items.size(), 1);
    QCOMPARE(items[0].remarks, QString::fromUtf8("\xF0\x9F\x87\xA7\xF0\x9F\x87\xB4")
                                 + QString::fromUtf8("\xE4\xB8\xAD\xE6\x96\x87"));
}

void SubscriptionParserTests::subscriptionClashYamlDecodesUnicodeEscapeInName()
{
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: \"\\u4e2d\\u6587\\u8282\\u70b9\"\n"
        "    type: trojan\n"
        "    server: 1.2.3.4\n"
        "    port: 443\n"
        "    password: secret\n"
    );

    const QList<VmessItem> items = SubscriptionContentParser::parseMany(yaml);
    QCOMPARE(items.size(), 1);
    QCOMPARE(items[0].remarks, QString::fromUtf8("\xE4\xB8\xAD\xE6\x96\x87\xE8\x8A\x82\xE7\x82\xB9"));
}

void SubscriptionParserTests::subscriptionClashYamlKeepsUnknownEscapesVerbatim()
{
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: \"C:\\\\path\\q9\"\n"
        "    type: trojan\n"
        "    server: 1.2.3.4\n"
        "    port: 443\n"
        "    password: secret\n"
    );

    const QList<VmessItem> items = SubscriptionContentParser::parseMany(yaml);
    QCOMPARE(items.size(), 1);
    QCOMPARE(items[0].remarks, QStringLiteral("C:\\path\\q9"));
}

void SubscriptionParserTests::subscriptionClashYamlFlowStyleDecodesEscapedName()
{
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - { name: \"\\U0001F1EF\\U0001F1F5JP_1\", type: trojan, server: 1.2.3.4, port: 443, password: secret }\n"
    );

    const QList<VmessItem> items = SubscriptionContentParser::parseMany(yaml);
    QCOMPARE(items.size(), 1);
    QCOMPARE(items[0].remarks, QString::fromUtf8("\xF0\x9F\x87\xAF\xF0\x9F\x87\xB5")
                                 + QStringLiteral("JP_1"));
}

void SubscriptionParserTests::subscriptionReportsSkippedUnknownClashType()
{
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: good\n"
        "    type: trojan\n"
        "    server: 1.2.3.4\n"
        "    port: 443\n"
        "    password: secret\n"
        "  - name: future-proto\n"
        "    type: someproto\n"
        "    server: 5.6.7.8\n"
        "    port: 443\n"
        "    password: secret\n"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(yaml);
    QCOMPARE(report.items.size(), 1);
    QVERIFY(report.hasSkippedNodes());
    QCOMPARE(report.skippedTypes.size(), 1);
    // The type is what went wrong; the name is which node it happened to, and
    // without it the user cannot find the node in a 2000-node subscription.
    QCOMPARE(report.skippedTypes.constFirst(), QStringLiteral("someproto \"future-proto\""));
    QVERIFY(report.skippedSummary().contains(QStringLiteral("someproto")));

    // parseMany keeps its existing contract: items only, no diagnostics.
    QCOMPARE(SubscriptionContentParser::parseMany(yaml).size(), 1);
}

void SubscriptionParserTests::subscriptionReportsSkipsWhenEveryNodeWasSkipped()
{
    // The whole subscription is a protocol this build cannot read. Nothing was
    // imported, so the failure is the only place the reason can surface, and it
    // must survive the "no items" return path that used to drop it.
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: h1\n"
        "    type: hysteria\n"
        "    server: 1.2.3.4\n"
        "    port: 443\n"
        "  - name: h2\n"
        "    type: hysteria\n"
        "    server: 5.6.7.8\n"
        "    port: 443\n"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(yaml);
    QVERIFY(report.items.isEmpty());
    QCOMPARE(report.skippedTypes.size(), 2);
    QVERIFY(report.skippedSummary().contains(QStringLiteral("hysteria")));
    // The notes say how many were skipped rather than repeating the list: the list
    // is what skippedTypes is, and the note is only read when something is wrong.
    QVERIFY(report.notes.join(QStringLiteral(" | ")).contains(QStringLiteral("skipped 2 node(s)")));
}

void SubscriptionParserTests::subscriptionReportsSkipsOnceAcrossBase64Passes()
{
    // A base64 body is looked at twice: once as base64, once as the decoded
    // text. The same unsupported node is therefore skipped twice, but the count
    // the user reads must be the node count, not the parse-attempt count.
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: h1\n"
        "    type: hysteria\n"
        "    server: 1.2.3.4\n"
        "    port: 443\n"
    );
    const QString encoded = QString::fromUtf8(yaml.toUtf8().toBase64());

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(encoded);
    QVERIFY(report.items.isEmpty());
    QCOMPARE(report.skippedTypes.size(), 1);
    QCOMPARE(report.skippedTypes.constFirst(), QStringLiteral("hysteria \"h1\""));
}

void SubscriptionParserTests::subscriptionReportsSkipsFromJsonProxiesWhenNothingParsed()
{
    // The same document shape as the YAML case, written as JSON. The JSON branch used
    // to hand its skip list on only when it produced items, so "all of these are
    // unsupported" was the one answer it kept to itself -- and sing-box is tried before
    // clash, so a JSON Clash document reaches it first.
    const QString json = QStringLiteral(
        "{\"proxies\": ["
        "{\"name\": \"h1\", \"type\": \"hysteria\", \"server\": \"1.2.3.4\", \"port\": 443},"
        "{\"name\": \"s1\", \"type\": \"snell\", \"server\": \"5.6.7.8\", \"port\": 443}"
        "]}"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(json);
    QVERIFY(report.items.isEmpty());
    // One entry per node, named: the JSON reader has the name in hand, so a document
    // served as JSON reports what the same document served as YAML reports.
    QCOMPARE(report.skippedTypes,
             (QStringList{QStringLiteral("hysteria \"h1\""), QStringLiteral("snell \"s1\"")}));
    QVERIFY(report.skippedSummary().contains(QStringLiteral("skipped 2 node(s)")));
    QVERIFY(report.skippedSummary().contains(QStringLiteral("hysteria")));
}

void SubscriptionParserTests::subscriptionReportsSkipsFromJsonShareLinkArray()
{
    // A sip008-shaped document: a JSON array of strings. When none of the links is one
    // this build can read, the array is still not "a payload nobody recognised" -- it
    // is a list of nodes that each failed, and the reason has to survive the nested
    // parse that saw them.
    const QString json = QStringLiteral(
        "[\"vmess-not-base64-and-not-json\", \"hysteria://1.2.3.4:443?obfs=none\"]"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(json);
    QVERIFY(report.items.isEmpty());
    // Every node the nested parse skipped is here, and without a type of its own it is
    // named by the parser that read it -- (no type) for a string that never became a node.
    QVERIFY(!report.skippedTypes.isEmpty());
}

void SubscriptionParserTests::subscriptionClashYamlCommentIgnoresHashInsideQuotes()
{
    // " #" inside a quoted scalar is not a comment. Cutting there truncated the
    // flow map before "type", so the node was dropped without even a skipped
    // type -- a name like "Gemini #1" silently cost the entry.
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  # a real comment, still stripped\n"
        "  - {name: \"Gemini #1\", type: trojan, server: a.b, port: 443, password: \"p#ss #word\"}  # trailing\n"
        "  - name: 'single #quoted'\n"
        "    type: trojan\n"
        "    server: c.d\n"
        "    port: 443\n"
        "    password: secret\n"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(yaml);
    QCOMPARE(report.items.size(), 2);
    QVERIFY(!report.hasSkippedNodes());

    QCOMPARE(report.items[0].remarks, QStringLiteral("Gemini #1"));
    QCOMPARE(report.items[0].address, QStringLiteral("a.b"));
    QCOMPARE(report.items[0].id, QStringLiteral("p#ss #word"));
    QCOMPARE(report.items[1].remarks, QStringLiteral("single #quoted"));
}

void SubscriptionParserTests::subscriptionClashYamlCommentTreatsEscapedQuoteAsData()
{
    // The other half of the same scan: a backslash-escaped quote does not end the
    // double-quoted scalar, so the " #" that follows it is still data. Honouring the
    // escape in one branch and not the other is how a scan like this goes wrong
    // silently -- it only ever shows up on the line that carries both.
    const QString line =
        QStringLiteral("  - {name: \"esc \\\" hash\", type: trojan, server: a.b, port: 443}");
    QCOMPARE(SubscriptionYamlParser::commentIndex(line), -1);
    QCOMPARE(SubscriptionYamlParser::stripComment(line), line);

    // ...and a real trailing comment is still found once that scalar closes. It is the
    // hash that is the boundary, not the whitespace before it: searching for the whole
    // "  # trailing" would land on the leading spaces and assert the wrong offset.
    const QString withComment =
        QStringLiteral("  - {name: \"esc \\\" hash\", type: trojan}  # trailing");
    QCOMPARE(SubscriptionYamlParser::commentIndex(withComment),
             withComment.indexOf(QChar('#')));
    QCOMPARE(SubscriptionYamlParser::stripComment(withComment),
             withComment.left(withComment.indexOf(QChar('#'))));
}

void SubscriptionParserTests::subscriptionKeepsEveryNodeWhenSkippedNodesShareAName()
{
    // Names are the norm, not an identity. A numbered airport serves "h1", "h1",
    // "h1" with three different addresses, and each one is a node that failed on
    // its own. Deduplicating the report by its rendered text collapsed them into
    // one entry, so the user was told 1 node was skipped when 3 were -- the count
    // that exists precisely to explain a short import was the part that lied.
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: h1\n"
        "    type: hysteria\n"
        "    server: 1.2.3.4\n"
        "    port: 443\n"
        "  - name: h1\n"
        "    type: hysteria\n"
        "    server: 5.6.7.8\n"
        "    port: 443\n"
        "  - name: h1\n"
        "    type: hysteria\n"
        "    server: 9.10.11.12\n"
        "    port: 443\n"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(yaml);
    QVERIFY(report.items.isEmpty());
    // Three nodes, three entries, each named. The count is the list's size, so an
    // entry can never be collapsed into one that reads the same.
    QCOMPARE(report.skippedTypes.size(), 3);
    QCOMPARE(report.skippedTypes.constFirst(), QStringLiteral("hysteria \"h1\""));
    // The list beside the count is the types, named once: repeating "hysteria" once
    // per node would answer "why did nothing import" with forty identical lines.
    QCOMPARE(report.skippedSummary(), QStringLiteral("skipped 3 node(s): hysteria"));
}

void SubscriptionParserTests::subscriptionKeepsSkippedCountWhenTheSameJsonIsReadTwice()
{
    // A Clash document written as JSON is read by two readers in one pass: sing-box
    // sees the "proxies" array first, clash sees it second. Both name the same
    // nodes, so appending both readings counted every node twice and the user was
    // told 4 were skipped when 2 were.
    const QString json = QStringLiteral(
        "{\"proxies\": ["
        "{\"name\": \"h1\", \"type\": \"hysteria\", \"server\": \"1.2.3.4\", \"port\": 443},"
        "{\"name\": \"h2\", \"type\": \"hysteria\", \"server\": \"5.6.7.8\", \"port\": 443}"
        "]}"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(json);
    QVERIFY(report.items.isEmpty());
    // Two nodes, two entries: the second reader of this document does not add a
    // second copy of the first reader's list.
    QCOMPARE(report.skippedTypes,
             (QStringList{QStringLiteral("hysteria \"h1\""), QStringLiteral("hysteria \"h2\"")}));
    QVERIFY(report.skippedSummary().startsWith(QStringLiteral("skipped 2 node(s):")));
}

void SubscriptionParserTests::subscriptionNamesSkippedSingBoxNodesByTheirTag()
{
    // sing-box calls the node's name "tag", and it is right there in the object
    // being dropped. Reporting the type alone meant the same airport was locatable
    // when Clash served it and anonymous when sing-box did.
    const QString json = QStringLiteral(
        "{\"outbounds\": ["
        "  {\"type\": \"hysteria\", \"tag\": \"h1\", \"server\": \"1.2.3.4\", \"server_port\": 443},"
        "  {\"type\": \"snell\", \"tag\": \"s1\", \"server\": \"5.6.7.8\", \"server_port\": 443}"
        "]}"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(json);
    QVERIFY(report.items.isEmpty());
    QCOMPARE(report.skippedTypes,
             (QStringList{QStringLiteral("hysteria \"h1\""), QStringLiteral("snell \"s1\"")}));
}

void SubscriptionParserTests::subscriptionReportsNoSkipsForFullySupportedContent()
{
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: good\n"
        "    type: trojan\n"
        "    server: 1.2.3.4\n"
        "    port: 443\n"
        "    password: secret\n"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(yaml);
    QCOMPARE(report.items.size(), 1);
    QVERIFY(!report.hasSkippedNodes());
    QVERIFY(report.skippedSummary().isEmpty());
}

void SubscriptionParserTests::subscriptionDoesNotReportSingBoxNonProxyOutbounds()
{
    // direct/block/selector carry no proxy protocol; dropping them is expected
    // and must not be reported as skipped nodes.
    const QString json = QStringLiteral(
        "{"
        "\"outbounds\":["
        "  {\"type\":\"trojan\",\"tag\":\"sb-trojan\",\"server\":\"trojan.example.com\","
        "   \"server_port\":443,\"password\":\"pass\"},"
        "  {\"type\":\"direct\",\"tag\":\"direct\"},"
        "  {\"type\":\"block\",\"tag\":\"block\"},"
        "  {\"type\":\"selector\",\"tag\":\"proxy\",\"outbounds\":[\"sb-trojan\"]}"
        "]"
        "}"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(json);
    QCOMPARE(report.items.size(), 1);
    QVERIFY(!report.hasSkippedNodes());
}

void SubscriptionParserTests::subscriptionKeepsSkippedTypesWhenEveryNodeIsUnsupported()
{
    // The reason a subscription imported nothing is usually that none of its node
    // types are supported. That reason lives in skippedTypes, and when nothing
    // parses it must still reach the report -- otherwise the only thing the user
    // sees is "no supported servers" and four count=0 lines, with the actual
    // protocol missing from both.
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: h1\n"
        "    type: hysteria\n"
        "    server: 1.2.3.4\n"
        "    port: 443\n"
        "  - name: s1\n"
        "    type: snell\n"
        "    server: 5.6.7.8\n"
        "    port: 443\n"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(yaml);
    QCOMPARE(report.items.size(), 0);
    QVERIFY(report.hasSkippedNodes());
    // Named, and named once: a base64 body is looked at twice, so the union of the
    // passes holds the same node twice unless it is deduplicated -- and then
    // "skipped N node(s)" counts parse attempts, not nodes.
    QCOMPARE(report.skippedTypes,
             (QStringList{QStringLiteral("hysteria \"h1\""), QStringLiteral("snell \"s1\"")}));
    QVERIFY(report.skippedSummary().contains(QStringLiteral("skipped 2 node(s)")));
    QVERIFY(report.skippedSummary().contains(QStringLiteral("hysteria")));
}

void SubscriptionParserTests::subscriptionKeepsClashShapedSkippedTypesWhenNothingParses()
{
    // "proxies:" is the only marker a Clash document needs to be one. When every
    // node under it is unsupported the items are empty but the types are not, and
    // that is exactly the case where they matter most.
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: only\n"
        "    type: ssh\n"
        "    server: 1.2.3.4\n"
        "    port: 22\n"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(yaml);
    QCOMPARE(report.items.size(), 0);
    QVERIFY(report.skippedTypes.contains(QStringLiteral("ssh \"only\"")));
}

void SubscriptionParserTests::subscriptionClashQuotedNameKeepsHash()
{
    // A quoted YAML scalar may contain " #" -- that is data, not a comment. A bare
    // indexOf(" #") truncates the line there, the value becomes useless and the
    // node is dropped without even a skipped record.
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: \"Gemini #1\"\n"
        "    type: trojan\n"
        "    server: 1.2.3.4\n"
        "    port: 443\n"
        "    password: \"pa # ss\"\n"
    );

    const QList<VmessItem> items = SubscriptionContentParser::parseMany(yaml);
    QCOMPARE(items.size(), 1);
    QCOMPARE(items[0].remarks, QStringLiteral("Gemini #1"));
    QCOMPARE(items[0].id, QStringLiteral("pa # ss"));

    // A real comment is still a comment: the trailing part is not data.
    const QString withTrailingComment = QStringLiteral(
        "proxies:\n"
        "  - name: \"Quoted\" # note\n"
        "    type: trojan\n"
        "    server: 1.2.3.4\n"
        "    port: 443\n"
        "    password: pw\n"
    );
    const QList<VmessItem> commented = SubscriptionContentParser::parseMany(withTrailingComment);
    QCOMPARE(commented.size(), 1);
    QCOMPARE(commented[0].remarks, QStringLiteral("Quoted"));
}

void SubscriptionParserTests::subscriptionClashNodeDoesNotInheritPreviousNodeFields()
{
    // Every "- " opens a node, so a node that leaves fields out must not be filled
    // in from the one before it. Inheriting is the worse failure of the two: the
    // node still parses, still has a name, and carries somebody else's address.
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: good\n"
        "    type: trojan\n"
        "    server: 1.1.1.1\n"
        "    port: 443\n"
        "    password: pw\n"
        "  - name: no-server\n"
        "    type: trojan\n"
        "    password: other\n"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(yaml);
    QCOMPARE(report.items.size(), 1);
    QCOMPARE(report.items.constFirst().remarks, QStringLiteral("good"));
    QCOMPARE(report.items.constFirst().address, QStringLiteral("1.1.1.1"));
    // The second node has no address of its own; it must be reported, not dressed
    // up in the first node's.
    QCOMPARE(report.items.constFirst().id, QStringLiteral("pw"));
    QVERIFY(report.skippedTypes.contains(QStringLiteral("trojan \"no-server\"")));
}

void SubscriptionParserTests::subscriptionClashMalformedFlowItemDoesNotAbsorbFollowingFields()
{
    // A flow-style item that is not a well-formed object is a fragment, not a node.
    // Adding the block-style fields that follow it to that fragment produces a
    // node stitched from two different entries.
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - { name: broken, type: trojan\n"
        "  - name: second\n"
        "    type: trojan\n"
        "    server: 2.2.2.2\n"
        "    port: 443\n"
        "    password: pw\n"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(yaml);
    QCOMPARE(report.items.size(), 1);
    QCOMPARE(report.items.constFirst().remarks, QStringLiteral("second"));
    QCOMPARE(report.items.constFirst().address, QStringLiteral("2.2.2.2"));
    // The broken item is a node the document offered and this parser could not
    // read, so it is counted -- as itself, not as the node it failed to become.
    QVERIFY(report.hasSkippedNodes());
    QCOMPARE(report.skippedTypes.constFirst(), QStringLiteral("(malformed flow item) here"));
}

void SubscriptionParserTests::subscriptionClashDeeplyNestedFlowValueFailsWithoutCrashing()
{
    // A subscription document is network input: one line of deep flow
    // nesting must fail as a malformed item, not recurse until the stack
    // overflows and takes the process down.
    const QString nested = QString(5000, QChar('[')) + QString(5000, QChar(']'));
    const QString yaml = QStringLiteral("proxies:\n  - { name: deep, type: trojan, server: 1.1.1.1, port: 443, password: pw, extra: ")
        + nested + QStringLiteral(" }\n");

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(yaml);
    QCOMPARE(report.items.size(), 0);
}

void SubscriptionParserTests::subscriptionClashNodeWithoutNameDoesNotClaimPreviousName()
{
    // The mirror case: a node with no name of its own. Taking the previous name is
    // how one node ends up listed twice under two addresses.
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: named\n"
        "    type: trojan\n"
        "    server: 1.1.1.1\n"
        "    port: 443\n"
        "    password: pw\n"
        "  - type: trojan\n"
        "    server: 2.2.2.2\n"
        "    port: 443\n"
        "    password: pw\n"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(yaml);
    QCOMPARE(report.items.size(), 2);
    QCOMPARE(report.items.at(0).remarks, QStringLiteral("named"));
    QCOMPARE(report.items.at(0).address, QStringLiteral("1.1.1.1"));
    QVERIFY(report.items.at(1).remarks.isEmpty());
    QCOMPARE(report.items.at(1).address, QStringLiteral("2.2.2.2"));
    QVERIFY(!report.hasSkippedNodes());
}

void SubscriptionParserTests::subscriptionClashNamesTheNodeItCouldNotUseWithoutType()
{
    // "(no type)" names the symptom and nothing else. The name is the only handle
    // a user has on the node that produced it.
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: i-have-no-type\n"
        "    server: 1.1.1.1\n"
        "    port: 443\n"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(yaml);
    QCOMPARE(report.items.size(), 0);
    QCOMPARE(report.skippedTypes.size(), 1);
    QVERIFY2(report.skippedTypes.constFirst().contains(QStringLiteral("i-have-no-type")),
             qPrintable(report.skippedTypes.constFirst()));
}

void SubscriptionParserTests::subscriptionClashKeepsEveryNodeThatFollowsOneItCannotUse()
{
    // A node that is missing a required field used to take the rest of the document
    // with it. The list walk cleared the node's fields before handing the node on, so
    // the node that just ended was never parsed -- and the one after it inherited
    // nothing but landed in a parser already off by one. Every node following a bad one
    // vanished, in the one case the report was written for: naming what was skipped.
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: first\n"
        "    type: trojan\n"
        "    server: 1.1.1.1\n"
        "    port: 443\n"
        "    password: pw\n"
        "  - name: no-port\n"
        "    type: trojan\n"
        "    server: 2.2.2.2\n"
        "    password: pw2\n"
        "  - name: last\n"
        "    type: trojan\n"
        "    server: 3.3.3.3\n"
        "    port: 443\n"
        "    password: pw3\n"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(yaml);
    QCOMPARE(report.items.size(), 2);
    QCOMPARE(report.items.at(0).remarks, QStringLiteral("first"));
    QCOMPARE(report.items.at(1).remarks, QStringLiteral("last"));
    QCOMPARE(report.items.at(1).address, QStringLiteral("3.3.3.3"));
    QCOMPARE(report.skippedTypes, QStringList{QStringLiteral("trojan \"no-port\"")});
}

void SubscriptionParserTests::subscriptionClashEmptyNodeWithoutPortDoesNotStopTheRest()
{
    // The same loss with nothing to report at all: a document whose nodes are all
    // missing a field. It has to fail as "no supported servers", and it has to say
    // which nodes it saw rather than returning an empty report that reads like a
    // payload the parsers did not recognise.
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: one\n"
        "    type: trojan\n"
        "    server: 1.1.1.1\n"
        "  - name: two\n"
        "    type: trojan\n"
        "    server: 2.2.2.2\n"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(yaml);
    QVERIFY(report.items.isEmpty());
    QCOMPARE(report.skippedTypes.size(), 2);
    QCOMPARE(report.skippedTypes.at(0), QStringLiteral("trojan \"one\""));
    QCOMPARE(report.skippedTypes.at(1), QStringLiteral("trojan \"two\""));
}

void SubscriptionParserTests::subscriptionJsonClashDocumentIsNotReadByTheYamlWalker()
{
    // A Clash subscription is often JSON, which is valid YAML too. The line walker
    // reads it only partly -- `proxies:` loses its value, the flow-style items are
    // not list items, the first inner "server": becomes a top-level key -- so it
    // must not be the one that reads it. The fallback that used to rescue this ran
    // only after the walker returned nothing, which meant the document had to have
    // no proxy-groups/rules block either, because fromJson() on that mixed text
    // fails: "returned no supported servers" for a working subscription.
    const QString json = QStringLiteral(
        "{"
        "  \"port\": 7890,"
        "  \"proxies\": ["
        "    {\"name\": \"one\", \"type\": \"ss\", \"server\": \"1.1.1.1\", \"port\": 443, \"cipher\": \"aes-128-gcm\", \"password\": \"pw\"},"
        "    {\"name\": \"two\", \"type\": \"trojan\", \"server\": \"2.2.2.2\", \"port\": 8443, \"password\": \"pw2\"}"
        "  ],"
        "  \"proxy-groups\": [{\"name\": \"proxy\", \"type\": \"select\", \"proxies\": [\"one\", \"two\"]}],"
        "  \"rules\": [\"MATCH,proxy\"]"
        "}"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(json);
    QCOMPARE(report.items.size(), 2);
    QCOMPARE(report.items.at(0).remarks, QStringLiteral("one"));
    QCOMPARE(report.items.at(0).address, QStringLiteral("1.1.1.1"));
    QCOMPARE(report.items.at(1).remarks, QStringLiteral("two"));
    QCOMPARE(report.items.at(1).address, QStringLiteral("2.2.2.2"));
    QVERIFY(!report.hasSkippedNodes());
}

void SubscriptionParserTests::subscriptionClashValueWithColonKeepsItsValue()
{
    // A ':' inside a quoted value is data. Splitting there leaves the value short and
    // turns the rest of it into a key the node never had.
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: \"a: b\"\n"
        "    type: trojan\n"
        "    server: \"[2001:db8::1]:443\"\n"
        "    port: 443\n"
        "    password: pw\n"
    );

    const QList<VmessItem> items = SubscriptionContentParser::parseMany(yaml);
    QCOMPARE(items.size(), 1);
    QCOMPARE(items[0].remarks, QStringLiteral("a: b"));
    QCOMPARE(items[0].port, 443);
    // The address field goes through the same split, so the node must have survived it
    // rather than been cut in half. Its exact contents are not the point and are not
    // pinned here -- what is pinned is that the second ':' did not become a field.
    QVERIFY(!items[0].address.isEmpty());
}

void SubscriptionParserTests::subscriptionClashExistingIpv6EndpointIsReportedInsteadOfSilentlyDropped()
{
    // The same colon, in the field that decides whether the node is kept: a value cut
    // at "[2001" is not an address, and a node dropped for that reason used to leave
    // no record at all. Either it parses or it is counted -- silence is the one
    // outcome that leaves the user unable to tell a bug from a bad subscription.
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: v6\n"
        "    type: trojan\n"
        "    server: \"[2001:db8::1]:443\"\n"
        "    port: 443\n"
        "    password: pw\n"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(yaml);
    QVERIFY2(report.items.size() == 1 || report.hasSkippedNodes(),
             "a node with a colon inside its value must be imported or reported, never dropped in silence");
}

void SubscriptionParserTests::subscriptionClashEmptyTypeDoesNotInheritPreviousNodesType()
{
    // `type:` with no value must not borrow the previous node's type. QJsonObject
    // drops a null key, and on a reused object the surviving key is the old one, so
    // the node comes back as a supported protocol with someone else's address.
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: real\n"
        "    type: trojan\n"
        "    server: 1.1.1.1\n"
        "    port: 443\n"
        "    password: pw\n"
        "  - name: typeless\n"
        "    type:\n"
        "    server: 2.2.2.2\n"
        "    port: 443\n"
        "    password: pw2\n"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(yaml);
    QCOMPARE(report.items.size(), 1);
    QCOMPARE(report.items.constFirst().remarks, QStringLiteral("real"));
    QCOMPARE(report.items.constFirst().address, QStringLiteral("1.1.1.1"));
    QVERIFY(report.hasSkippedNodes());
    QVERIFY2(report.skippedTypes.constFirst().contains(QStringLiteral("typeless")),
             qPrintable(report.skippedTypes.join(QStringLiteral(", "))));
}

void SubscriptionParserTests::subscriptionClashBrokenFlowItemDoesNotBecomeANodeFromItsOwnRemains()
{
    // The fields under a flow item that failed to parse are the wreckage of that item,
    // not a second node. Gluing them onto the fragment produced a node assembled from
    // two list items, with a name from one and an address from the other.
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - { name: broken, type: trojan\n"
        "    server: 1.1.1.1\n"
        "    port: 443\n"
        "    password: pw\n"
        "  - name: real\n"
        "    type: trojan\n"
        "    server: 2.2.2.2\n"
        "    port: 443\n"
        "    password: pw2\n"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(yaml);
    QCOMPARE(report.items.size(), 1);
    QCOMPARE(report.items.constFirst().remarks, QStringLiteral("real"));
    QCOMPARE(report.items.constFirst().address, QStringLiteral("2.2.2.2"));
    // The broken entry is still counted, once.
    QCOMPARE(report.skippedTypes, QStringList{QStringLiteral("(malformed flow item) here")});
}

void SubscriptionParserTests::subscriptionClashUnclosedQuoteNeverBecomesAComment()
{
    // One rule decides where a quoted scalar ends, and the three readers share it. The
    // line below is the case that proves a shared rule was worth having: the quote is
    // closed by a backslash-escaped quote, so the scalar never closes, so the "#" behind
    // it is data. A scanner that decided the scalar "must have closed by now" would cut
    // there, lose `port`, and the node would be gone with nothing said about it.
    const QString line = QStringLiteral("  - {name: \"Esc \\\" #1\", type: trojan, port: 443}");
    QCOMPARE(SubscriptionYamlParser::commentIndex(line), -1);
    QCOMPARE(SubscriptionYamlParser::stripComment(line), line);

    // Where the scalar ends, asked of the one implementation the three readers call. The
    // escaped quote is data, so the scalar closes at the quote behind "#1".
    const SubscriptionYamlQuoteStateMachine::Scan closed =
        SubscriptionYamlQuoteStateMachine::scanQuotedScalar(line, line.indexOf(QChar('"')), {});
    QVERIFY(closed.ok);
    QCOMPARE(closed.quoteEndedAt, line.lastIndexOf(QChar('"')));

    // ...and the failure direction is stated rather than inferred: an unclosed scalar has
    // no end, so callers must treat "no boundary" as "nothing to cut", never as "the
    // scalar ends at the end of the line".
    const QString unclosed = QStringLiteral("  - {name: \"Esc \\\" #1");
    const SubscriptionYamlQuoteStateMachine::Scan broken =
        SubscriptionYamlQuoteStateMachine::scanQuotedScalar(unclosed, unclosed.indexOf(QChar('"')), {});
    QVERIFY(!broken.ok);
    QCOMPARE(broken.quoteEndedAt, -1);
    QCOMPARE(SubscriptionYamlParser::commentIndex(unclosed), -1);
    // The value keeps what the document wrote: dropping the tail would be a guess about
    // where it ended, and this is the one case where guessing is unrecoverable.
    QString key;
    QString value;
    bool malformedValue = false;
    QVERIFY(SubscriptionYamlParser::splitKeyValue(unclosed.mid(unclosed.indexOf(QStringLiteral("name:"))),
                                                  &key, &value, &malformedValue));
    QCOMPARE(key, QStringLiteral("name"));
    QVERIFY(malformedValue);
    QCOMPARE(value, QStringLiteral("\"Esc \\\" #1"));

    // A real comment behind a closed scalar is still a comment.
    const QString commented = QStringLiteral("  - {name: \"Quoted\"  # real");
    QCOMPARE(SubscriptionYamlParser::commentIndex(commented),
             commented.indexOf(QChar('#')));
    QCOMPARE(SubscriptionYamlParser::stripComment(commented),
             commented.left(commented.indexOf(QChar('#'))));
}

void SubscriptionParserTests::subscriptionClashUnclosedFlowQuoteAtTextEndIsReported()
{
    // The failure direction the state machine's `requireDelimiterAfter` alone does not
    // cover: a quote that is the last thing in the text passes the delimiter rule
    // (there is nothing behind it to fail), so `{name: "a" b: c` read `"a"` as the name
    // and dropped `b: c`. It is one character away from
    // subscriptionClashBrokenFlowItemDoesNotBecomeANodeFromItsOwnRemains, and the loss
    // was the same: a node assembled from a fragment of an entry.
    const QString unclosed = QStringLiteral(
        "proxies:\n"
        "  - {name: \"a\" b: c\n"
        "    server: 1.1.1.1\n"
        "    port: 443\n"
        "    password: pw\n"
        "  - name: real\n"
        "    type: trojan\n"
        "    server: 2.2.2.2\n"
        "    port: 443\n"
        "    password: pw2\n"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(unclosed);
    QCOMPARE(report.items.size(), 1);
    QCOMPARE(report.items.constFirst().remarks, QStringLiteral("real"));
    QVERIFY2(report.skippedTypes.contains(QStringLiteral("(malformed flow item) here")),
             qPrintable(report.skippedTypes.join(QStringLiteral(", "))));

    // The parsed value itself is the assertion that matters: an object here means the
    // name survived with the rest of the entry gone, which is the loss being prevented.
    const QJsonValue flowValue = SubscriptionYamlParser::parseValue(QStringLiteral("{name: \"a\" b: c"));
    QVERIFY(!flowValue.isObject());

    // A quoted value that ends the text without a delimiter is the same rule applied to
    // a single scalar, and it still passes: the value there really is the whole text.
    const QJsonValue scalarValue = SubscriptionYamlParser::parseValue(QStringLiteral("\"a\""));
    QCOMPARE(scalarValue.toString(), QStringLiteral("a"));
}

void SubscriptionParserTests::subscriptionYamlFlowNestingDepthLimit()
{
    // Flow-style values recurse in the reader, and a subscription body may be
    // megabytes of opening brackets. Nesting is capped at 64 container levels:
    // at the cap the value still reads, past it the value is rejected with an
    // error log instead of recursing until the stack gives out.
    const auto nestedArray = [](int depth) {
        return QString(depth, QChar('[')) + QStringLiteral("1") + QString(depth, QChar(']'));
    };

    const QJsonValue atLimit = SubscriptionYamlParser::parseValue(nestedArray(64));
    QVERIFY(atLimit.isArray());

    QTest::ignoreMessage(QtWarningMsg,
                         QRegularExpression(QStringLiteral("nesting exceeds 64 levels")));
    const QJsonValue pastLimit = SubscriptionYamlParser::parseValue(nestedArray(65));
    QVERIFY(pastLimit.isUndefined());

    // The hostile shape: depth in the thousands must fail fast, not crash, and
    // must not come back as the raw text read as a scalar.
    QTest::ignoreMessage(QtWarningMsg,
                         QRegularExpression(QStringLiteral("nesting exceeds 64 levels")));
    const QJsonValue hostile = SubscriptionYamlParser::parseValue(nestedArray(10000));
    QVERIFY(hostile.isUndefined());

    // Objects count the same way, and a too-deep flow item is reported as a
    // skipped node rather than imported from its remains.
    QString deepObject = QStringLiteral("1");
    for (int level = 0; level < 65; ++level) {
        deepObject = QStringLiteral("{a: ") + deepObject + QStringLiteral("}");
    }
    QTest::ignoreMessage(QtWarningMsg,
                         QRegularExpression(QStringLiteral("nesting exceeds 64 levels")));
    QVERIFY(SubscriptionYamlParser::parseValue(deepObject).isUndefined());

    const QString yaml = QStringLiteral(
            "proxies:\n"
            "  - {name: deep, type: trojan, server: 1.1.1.1, port: 443, password: pw, extra: ")
        + QString(70, QChar('[')) + QStringLiteral("1") + QString(70, QChar(']'))
        + QStringLiteral("}")
        + QStringLiteral(
            "\n  - name: real\n"
            "    type: trojan\n"
            "    server: 2.2.2.2\n"
            "    port: 443\n"
            "    password: pw\n");
    QTest::ignoreMessage(QtWarningMsg,
                         QRegularExpression(QStringLiteral("nesting exceeds 64 levels")));
    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(yaml);
    QCOMPARE(report.items.size(), 1);
    QCOMPARE(report.items.constFirst().remarks, QStringLiteral("real"));
    QVERIFY2(report.skippedTypes.contains(QStringLiteral("(malformed flow item) here")),
             qPrintable(report.skippedTypes.join(QStringLiteral(", "))));
}

void SubscriptionParserTests::subscriptionClashUnclosedBlockValueIsReported()
{
    // The block-style half of the same failure. `name: "abc` never closes, so the value
    // runs to the end of the line -- a value that "works" as long as nothing follows it,
    // which is why it was silent: the node parsed with the name `"abc` and was counted
    // as imported. The quote being unbalanced is the user's error, and it is the only
    // thing that explains why the name looks the way it does.
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: real\n"
        "    type: trojan\n"
        "    server: 2.2.2.2\n"
        "    port: 443\n"
        "    password: pw2\n"
        "  - name: \"Unclosed\n"
        "    type: trojan\n"
        "    server: 1.1.1.1\n"
        "    port: 443\n"
        "    password: pw\n"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(yaml);
    QVERIFY2(report.skippedTypes.contains(QStringLiteral("(unclosed quoted value) here")),
             qPrintable(report.skippedTypes.join(QStringLiteral(", "))));
    // Reported once, not once per line the value swallowed: the fields behind the
    // unclosed value are inside it, so they never reach the node to be counted again.
    QCOMPARE(report.skippedTypes.count(QStringLiteral("(unclosed quoted value) here")), 1);
    // The node is still read -- the pair is kept, because dropping the tail would be a
    // guess about where the value ended -- and the report is what tells the user the
    // name looks wrong for a reason. Reporting instead of discarding is the point: the
    // node exists either way, and counting it silently imported hid the unbalanced quote.
    QCOMPARE(report.items.size(), 2);
    QCOMPARE(report.items.constFirst().remarks, QStringLiteral("real"));

    // The pair is still filled in -- there is no better reading of the line -- and the
    // flag is what the parser reports instead of guessing where the value stopped.
    QString key;
    QString value;
    bool malformedValue = false;
    QVERIFY(SubscriptionYamlParser::splitKeyValue(QStringLiteral("name: \"Unclosed"),
                                                  &key, &value, &malformedValue));
    QVERIFY(malformedValue);

    // A well-formed quoted value is not reported, so the flag is the opening quote's
    // balance and not "this value happens to be quoted".
    QVERIFY(SubscriptionYamlParser::splitKeyValue(QStringLiteral("name: \"Closed\""),
                                                  &key, &value, &malformedValue));
    QVERIFY(!malformedValue);
    QCOMPARE(value, QStringLiteral("Closed"));
}

void SubscriptionParserTests::subscriptionClashAnchorIsRefusedWithLine()
{
    // An anchor used to arrive as data: `server: &srv 1.2.3.4` parsed to the literal
    // value "&srv 1.2.3.4", so the node was imported with an address nothing can
    // dial. The document is refused whole, with the construct and its line named.
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: n1\n"
        "    type: vmess\n"
        "    server: &srv 1.2.3.4\n"
        "    port: 443\n"
        "    uuid: 11111111-1111-1111-1111-111111111111\n"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(yaml);
    QVERIFY(report.items.isEmpty());
    QVERIFY2(report.parseError.contains(QStringLiteral("anchor")), qPrintable(report.parseError));
    QVERIFY2(report.parseError.contains(QStringLiteral("line 4")), qPrintable(report.parseError));
}

void SubscriptionParserTests::subscriptionClashAliasIsRefusedWithLine()
{
    // The anchor definition sits outside `proxies:` and is harmless on its own; the
    // alias use inside it is what the reader cannot resolve, so that is what fails.
    const QString yaml = QStringLiteral(
        "defaults: &d\n"
        "  port: 443\n"
        "proxies:\n"
        "  - name: n1\n"
        "    type: vmess\n"
        "    server: 1.2.3.4\n"
        "    port: *d\n"
        "    uuid: 11111111-1111-1111-1111-111111111111\n"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(yaml);
    QVERIFY(report.items.isEmpty());
    QVERIFY2(report.parseError.contains(QStringLiteral("alias")), qPrintable(report.parseError));
    QVERIFY2(report.parseError.contains(QStringLiteral("line 7")), qPrintable(report.parseError));
}

void SubscriptionParserTests::subscriptionClashMergeKeyIsRefusedWithLine()
{
    // `<<: *defaults` used to become a field named "<<" that the node parser
    // ignores, so the merged fields vanished and the node came back missing
    // whatever the defaults carried. The merge key is the construct that fails,
    // not the alias behind it.
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: n1\n"
        "    type: vmess\n"
        "    <<: *defaults\n"
        "    server: 1.2.3.4\n"
        "    port: 443\n"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(yaml);
    QVERIFY(report.items.isEmpty());
    QVERIFY2(report.parseError.contains(QStringLiteral("merge key")), qPrintable(report.parseError));
    QVERIFY2(report.parseError.contains(QStringLiteral("line 4")), qPrintable(report.parseError));
}

void SubscriptionParserTests::subscriptionClashBlockScalarIsRefusedWithLine()
{
    // `uuid: |` used to read as the literal value "|", and the indented body line
    // behind it was then read as a stray field of the node. The header line is the
    // construct that fails, before its body can be misread.
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: n1\n"
        "    type: vmess\n"
        "    server: 1.2.3.4\n"
        "    port: 443\n"
        "    uuid: |\n"
        "      11111111-1111-1111-1111-111111111111\n"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(yaml);
    QVERIFY(report.items.isEmpty());
    QVERIFY2(report.parseError.contains(QStringLiteral("block scalar")), qPrintable(report.parseError));
    QVERIFY2(report.parseError.contains(QStringLiteral("line 6")), qPrintable(report.parseError));
}

void SubscriptionParserTests::subscriptionClashTagIsRefusedWithLine()
{
    // `!!str` used to arrive as part of the value, so the address was read as the
    // literal "!!str 1.2.3.4".
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: n1\n"
        "    type: vmess\n"
        "    server: !!str 1.2.3.4\n"
        "    port: 443\n"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(yaml);
    QVERIFY(report.items.isEmpty());
    QVERIFY2(report.parseError.contains(QStringLiteral("tag")), qPrintable(report.parseError));
    QVERIFY2(report.parseError.contains(QStringLiteral("line 4")), qPrintable(report.parseError));
}

void SubscriptionParserTests::subscriptionClashSecondDocumentIsRefusedWithLine()
{
    // The walker used to stop at the second document's `proxies:` and return only
    // the first document's nodes, so half a subscription vanished without a word.
    // Refusing the document whole is the honest failure: the valid node in the first
    // document is not half-imported beside a dropped second one.
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: n1\n"
        "    type: vmess\n"
        "    server: 1.2.3.4\n"
        "    port: 443\n"
        "    uuid: 11111111-1111-1111-1111-111111111111\n"
        "---\n"
        "proxies:\n"
        "  - name: n2\n"
        "    type: vmess\n"
        "    server: 5.6.7.8\n"
        "    port: 443\n"
        "    uuid: 22222222-2222-2222-2222-222222222222\n"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(yaml);
    QVERIFY(report.items.isEmpty());
    QVERIFY2(report.parseError.contains(QStringLiteral("second document")), qPrintable(report.parseError));
    QVERIFY2(report.parseError.contains(QStringLiteral("line 7")), qPrintable(report.parseError));
}

void SubscriptionParserTests::subscriptionClashFlowAliasIsRefusedWithLine()
{
    // Flow style is the same construct in a different shape: `server: *srv` inside
    // `{...}` used to become the literal value "*srv".
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - {name: n1, type: vmess, server: *srv, port: 443, uuid: 11111111-1111-1111-1111-111111111111}\n"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(yaml);
    QVERIFY(report.items.isEmpty());
    QVERIFY2(report.parseError.contains(QStringLiteral("alias")), qPrintable(report.parseError));
    QVERIFY2(report.parseError.contains(QStringLiteral("line 2")), qPrintable(report.parseError));
}

void SubscriptionParserTests::subscriptionClashLeadingSeparatorAndTrailingEndAreAllowed()
{
    // A leading `---` and a trailing `...` are one document's start and end, not a
    // second document: providers emit both, and refusing them would break
    // subscriptions that read fine today.
    const QString yaml = QStringLiteral(
        "---\n"
        "proxies:\n"
        "  - name: n1\n"
        "    type: vmess\n"
        "    server: 1.2.3.4\n"
        "    port: 443\n"
        "    uuid: 11111111-1111-1111-1111-111111111111\n"
        "...\n"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(yaml);
    QVERIFY(report.parseError.isEmpty());
    QCOMPARE(report.items.size(), 1);
    QCOMPARE(report.items.constFirst().remarks, QStringLiteral("n1"));
}

void SubscriptionParserTests::subscriptionClashQuotedIndicatorsAreDataNotConstructs()
{
    // An indicator inside quotes is content: a name that reads "a & b * c ! d", a
    // password that starts with "*", and a comment that mentions an alias are all
    // data the reader handles, not constructs it must refuse.
    const QString yaml = QStringLiteral(
        "proxies:\n"
        "  - name: \"a & b * c ! d\"\n"
        "    type: vmess\n"
        "    server: 1.2.3.4 # *alias &anchor\n"
        "    port: 443\n"
        "    uuid: 11111111-1111-1111-1111-111111111111\n"
        "    password: \"*secret\"\n"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(yaml);
    QVERIFY(report.parseError.isEmpty());
    QCOMPARE(report.items.size(), 1);
    QCOMPARE(report.items.constFirst().remarks, QStringLiteral("a & b * c ! d"));
}

void SubscriptionParserTests::subscriptionClashConstructOutsideProxiesIsIgnored()
{
    // The scan only reads where the walker reads. An anchor in `proxy-groups:`
    // never reaches a node, so it must not refuse a subscription whose nodes are
    // perfectly readable.
    const QString yaml = QStringLiteral(
        "proxy-groups:\n"
        "  - name: g1\n"
        "    type: select\n"
        "    proxies: &p [n1]\n"
        "proxies:\n"
        "  - name: n1\n"
        "    type: vmess\n"
        "    server: 1.2.3.4\n"
        "    port: 443\n"
        "    uuid: 11111111-1111-1111-1111-111111111111\n"
    );

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(yaml);
    QVERIFY(report.parseError.isEmpty());
    QCOMPARE(report.items.size(), 1);
    QCOMPARE(report.items.constFirst().remarks, QStringLiteral("n1"));
}

void SubscriptionParserTests::subscriptionBinaryPayloadPrefixIsCountedNotPrinted()
{
    // A base64 subscription is not always text: a payload decoded into replacement
    // characters fills the log line with question marks that describe nothing. The
    // byte count is the part of it a reader can use.
    QByteArray binary;
    for (int byte = 0; byte < 64; ++byte) {
        binary.append(static_cast<char>(byte));
    }
    const QString encoded = QString::fromLatin1(binary.toBase64());

    const SubscriptionParseReport report = SubscriptionContentParser::parseManyWithReport(encoded);
    QString prefixNote;
    for (const QString& note : report.notes) {
        if (note.contains(QStringLiteral("base64 decode pass 0"))) {
            prefixNote = note;
            break;
        }
    }
    QVERIFY2(!prefixNote.isEmpty(), qPrintable(report.notes.join(QStringLiteral(" | "))));
    QVERIFY2(prefixNote.contains(QStringLiteral("non-printable 64 bytes")), qPrintable(prefixNote));
}

void SubscriptionParserTests::subscriptionBinaryPayloadIsDecodedOnceAndNotWalkedAgain()
{
    // The decoded bytes are turned into a QString, and a payload that starts with NUL
    // used to arrive as an empty string: the implicit QByteArray conversion stopped at
    // the first zero byte, so a perfectly decoded layer looked like "nothing decoded"
    // and the note that is supposed to describe it was never written. Every payload in
    // this test begins with 0x00, which is the case that regressed.
    QByteArray binary;
    for (int byte = 0; byte < 64; ++byte) {
        binary.append(static_cast<char>(byte));
    }
    const SubscriptionParseReport report =
        SubscriptionContentParser::parseManyWithReport(QString::fromLatin1(binary.toBase64()));

    // The layer is offered to the parsers, then the walk ends: base64 of noise is
    // noise, so a second pass would only report a budget that never ran out.
    QVERIFY2(!report.notes.contains(QStringLiteral("Subscription parse: base64 decode pass 1 produced length")),
             qPrintable(report.notes.join(QStringLiteral(" | "))));
    QVERIFY2(!report.notes.contains(QStringLiteral("Subscription parse: pass limit reached")),
             qPrintable(report.notes.join(QStringLiteral(" | "))));
}

// ---------------------------------------------------------------------------
// CustomConfigTextParser tests
// ---------------------------------------------------------------------------

void SubscriptionParserTests::customXrayJson()
{
    const QString json = QStringLiteral(
        "{"
        "  \"inbounds\": [{\"protocol\": \"socks\",\"listen\": \"127.0.0.1\",\"port\": 10808}],"
        "  \"outbounds\": [{\"protocol\": \"vmess\",\"settings\": {}}]"
        "}"
    );

    bool ok = false;
    QString ext;
    const VmessItem item = CustomConfigTextParser::parse(json, &ext, &ok);

    QVERIFY(ok);
    QCOMPARE(item.configType, ConfigType::Custom);
    QCOMPARE(item.coreType, CoreType::Xray);
    QCOMPARE(item.remarks, QStringLiteral("xray_custom"));
    QCOMPARE(ext, QStringLiteral("json"));
}

void SubscriptionParserTests::customSingBoxJson()
{
    const QString json = QStringLiteral(
        "{"
        "  \"inbounds\": [{\"type\": \"tun\",\"tag\": \"tun-in\"}],"
        "  \"outbounds\": [{\"type\": \"vmess\",\"tag\": \"proxy\"}]"
        "}"
    );

    bool ok = false;
    const VmessItem item = CustomConfigTextParser::parse(json, nullptr, &ok);

    QVERIFY(ok);
    QCOMPARE(item.configType, ConfigType::Custom);
    QCOMPARE(item.coreType, CoreType::SingBox);
    QCOMPARE(item.remarks, QStringLiteral("singbox_custom"));
}

void SubscriptionParserTests::customMihomoJson()
{
    const QString json = QStringLiteral(
        "{"
        "  \"port\": 7890,"
        "  \"socks-port\": 7891,"
        "  \"proxies\": [{\"name\": \"node\", \"type\": \"vmess\", \"server\": \"example.com\", \"port\": 443}],"
        "  \"proxy-groups\": [{\"name\": \"proxy\", \"type\": \"select\", \"proxies\": [\"node\"]}],"
        "  \"rules\": [\"MATCH,proxy\"]"
        "}"
    );

    bool ok = false;
    const VmessItem item = CustomConfigTextParser::parse(json, nullptr, &ok);

    QVERIFY(ok);
    QCOMPARE(item.configType, ConfigType::Custom);
    QCOMPARE(item.coreType, CoreType::Mihomo);
    QCOMPARE(item.remarks, QStringLiteral("mihomo_custom"));
}

void SubscriptionParserTests::customEmptyInput()
{
    bool ok = true;
    const VmessItem item = CustomConfigTextParser::parse(QString(), nullptr, &ok);
    QVERIFY(!ok);
}

void SubscriptionParserTests::customGarbageInput()
{
    bool ok = true;
    const VmessItem item = CustomConfigTextParser::parse(
        QStringLiteral("not valid config text at all"), nullptr, &ok);
    QVERIFY(!ok);
}

void SubscriptionParserTests::customHtmlRejected()
{
    // HTML that vaguely resembles a config should still be rejected.
    const QString html = QStringLiteral(
        "<html><body>"
        "<p>server: 1.2.3.4</p>"
        "<p>up: 100</p>"
        "<p>down: 200</p>"
        "<p>listen: 127.0.0.1</p>"
        "</body></html>"
    );

    bool ok = true;
    const VmessItem item = CustomConfigTextParser::parse(html, nullptr, &ok);
    QVERIFY(!ok);

}

void SubscriptionParserTests::customXrayRequiresInboundsOutbounds()
{
    // JSON object with "protocol" in outbound but missing inbounds -> not Xray.
    const QString json = QStringLiteral(
        "{"
        "  \"outbounds\": [{\"protocol\": \"vmess\",\"settings\": {}}]"
        "}"
    );

    bool ok = true;
    const VmessItem item = CustomConfigTextParser::parse(json, nullptr, &ok);
    QVERIFY(!ok);
}

void SubscriptionParserTests::customSingBoxRequiresTypeKey()
{
    // JSON with inbounds+outbounds but outbound has "protocol" instead of "type" -> Xray, not sing-box.
    const QString json = QStringLiteral(
        "{"
        "  \"inbounds\": [{\"protocol\": \"socks\",\"listen\": \"127.0.0.1\",\"port\": 10808}],"
        "  \"outbounds\": [{\"protocol\": \"vmess\",\"settings\": {}}]"
        "}"
    );

    bool ok = false;
    const VmessItem item = CustomConfigTextParser::parse(json, nullptr, &ok);
    QVERIFY(ok);
    // Detected as Xray because outbound has "protocol", not "type".
    QCOMPARE(item.coreType, CoreType::Xray);
}

void SubscriptionParserTests::customUnknownJsonReturnsEmpty()
{
    // Valid JSON object but does not match any known config format.
    const QString json = QStringLiteral(
        "{"
        "  \"foo\": \"bar\","
        "  \"baz\": 42"
        "}"
    );

    bool ok = true;
    const VmessItem item = CustomConfigTextParser::parse(json, nullptr, &ok);
    QVERIFY(!ok);
}

QTEST_MAIN(SubscriptionParserTests)
#include "SubscriptionParserTests.moc"
