#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QSet>
#include <QString>
#include <QStringList>

// Three-way merge for JSON documents edited concurrently from two snapshots
// of the same file: `base` is what both sides started from, `ours` is the
// document being saved, `theirs` is what is on disk now.
//
// This exists because the config file has two writers with independent
// in-memory snapshots: the UI thread (settings, server edits, speed-test
// writeback, exit state) and background subscription workers that load a
// snapshot, download for up to minutes, then save the whole document back.
// Whole-document last-writer-wins meant whichever side saved second silently
// reverted the other side's changes made in between. Merging against the
// common base keeps both sides' changes whenever they touched different
// parts of the document.
//
// Rules:
// - A side that did not change a value loses to the side that did.
// - Objects merge per key. A key deleted by one side and modified by the
//   other keeps the modification (deleting data someone just edited is the
//   worse surprise); deleted by one and untouched by the other is deleted.
// - Arrays whose elements are all objects carrying a unique string identity
//   ("indexId", else "id") merge per element with the same rules, except
//   that deletion wins over modification: a subscription refresh removing a
//   node is authoritative over a concurrent edit to that node. Element
//   order follows `ours`, with elements only `theirs` added appended in
//   their order.
// - Anything else both sides changed differently (scalars, unidentified
//   arrays) resolves to `ours`: the saver is the one acting now, and this
//   keeps the previous last-writer-wins behaviour for true conflicts.
namespace JsonThreeWayMerge {

inline QString elementIdentity(const QJsonValue& value)
{
    if (!value.isObject()) {
        return {};
    }
    const QJsonObject object = value.toObject();
    for (const QString& key : {QStringLiteral("indexId"), QStringLiteral("id")}) {
        const QString identity = object.value(key).toString().trimmed();
        if (!identity.isEmpty()) {
            return key + QLatin1Char(':') + identity;
        }
    }
    return {};
}

inline bool indexIdentifiedArray(
    const QJsonArray& array,
    QHash<QString, QJsonValue>* byIdentity,
    QStringList* order)
{
    for (const QJsonValue& value : array) {
        const QString identity = elementIdentity(value);
        if (identity.isEmpty() || byIdentity->contains(identity)) {
            return false;
        }
        byIdentity->insert(identity, value);
        order->append(identity);
    }
    return true;
}

inline QJsonValue mergeValue(const QJsonValue& base, const QJsonValue& ours, const QJsonValue& theirs);

inline QJsonObject mergeObject(const QJsonObject& base, const QJsonObject& ours, const QJsonObject& theirs)
{
    QJsonObject result;
    QSet<QString> keys;
    for (auto it = base.begin(); it != base.end(); ++it) keys.insert(it.key());
    for (auto it = ours.begin(); it != ours.end(); ++it) keys.insert(it.key());
    for (auto it = theirs.begin(); it != theirs.end(); ++it) keys.insert(it.key());

    for (const QString& key : keys) {
        const bool inBase = base.contains(key);
        const bool inOurs = ours.contains(key);
        const bool inTheirs = theirs.contains(key);

        if (inOurs && inTheirs) {
            result.insert(key, mergeValue(
                inBase ? base.value(key) : QJsonValue(QJsonValue::Undefined),
                ours.value(key),
                theirs.value(key)));
        } else if (inOurs) {
            // Theirs deleted it (or never had it). Keep ours when we added or
            // changed it; accept the deletion when we left it untouched.
            if (!inBase || ours.value(key) != base.value(key)) {
                result.insert(key, ours.value(key));
            }
        } else if (inTheirs) {
            if (!inBase || theirs.value(key) != base.value(key)) {
                result.insert(key, theirs.value(key));
            }
        }
    }
    return result;
}

inline QJsonArray mergeIdentifiedArray(
    const QJsonArray& base,
    const QJsonArray& ours,
    const QJsonArray& theirs,
    bool* ok)
{
    QHash<QString, QJsonValue> baseById;
    QHash<QString, QJsonValue> oursById;
    QHash<QString, QJsonValue> theirsById;
    QStringList baseOrder;
    QStringList oursOrder;
    QStringList theirsOrder;
    *ok = indexIdentifiedArray(base, &baseById, &baseOrder)
        && indexIdentifiedArray(ours, &oursById, &oursOrder)
        && indexIdentifiedArray(theirs, &theirsById, &theirsOrder);
    if (!*ok) {
        return {};
    }

    QJsonArray result;
    QSet<QString> emitted;
    const auto emitElement = [&result, &emitted](const QString& identity, const QJsonValue& value) {
        if (!emitted.contains(identity)) {
            emitted.insert(identity);
            result.append(value);
        }
    };

    for (const QString& identity : oursOrder) {
        if (theirsById.contains(identity)) {
            emitElement(identity, mergeValue(
                baseById.value(identity, QJsonValue(QJsonValue::Undefined)),
                oursById.value(identity),
                theirsById.value(identity)));
        } else if (!baseById.contains(identity)) {
            emitElement(identity, oursById.value(identity));
        }
        // In base and ours but not theirs: theirs deleted it, deletion wins.
    }
    for (const QString& identity : theirsOrder) {
        if (!oursById.contains(identity) && !baseById.contains(identity)) {
            emitElement(identity, theirsById.value(identity));
        }
        // In base and theirs but not ours: we deleted it, deletion wins.
    }
    return result;
}

inline QJsonValue mergeValue(const QJsonValue& base, const QJsonValue& ours, const QJsonValue& theirs)
{
    if (ours == theirs) {
        return ours;
    }
    if (ours == base) {
        return theirs;
    }
    if (theirs == base) {
        return ours;
    }
    if (ours.isObject() && theirs.isObject()) {
        return mergeObject(
            base.isObject() ? base.toObject() : QJsonObject(),
            ours.toObject(),
            theirs.toObject());
    }
    if (ours.isArray() && theirs.isArray()) {
        bool ok = false;
        const QJsonArray merged = mergeIdentifiedArray(
            base.isArray() ? base.toArray() : QJsonArray(),
            ours.toArray(),
            theirs.toArray(),
            &ok);
        if (ok) {
            return merged;
        }
    }
    return ours;
}

inline QJsonObject mergeDocument(const QJsonObject& base, const QJsonObject& ours, const QJsonObject& theirs)
{
    return mergeObject(base, ours, theirs);
}

} // namespace JsonThreeWayMerge
