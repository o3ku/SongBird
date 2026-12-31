#pragma once

#include <initializer_list>

#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <QStringList>

namespace SubscriptionJsonSupport {

QString scalarText(const QJsonValue& value);
QString firstNonEmpty(const QJsonObject& object, std::initializer_list<const char*> keys);
// Credential fields (passwords, UUIDs, keys) are read verbatim: scalarText
// trims, and its numeric form goes through toInt(), which drops leading
// zeros and truncates past 32 bits -- either silently changes the secret
// and the node then fails its handshake with no visible cause.
QString firstCredential(const QJsonObject& object, std::initializer_list<const char*> keys);
QStringList stringListValue(const QJsonValue& value);
QString joinStringList(const QStringList& values);
QString compactJson(const QJsonValue& value);
bool parsePortValue(const QJsonValue& value, int* port);
QJsonObject objectField(const QJsonObject& object, std::initializer_list<const char*> keys);

} // namespace SubscriptionJsonSupport
