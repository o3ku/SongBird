#include "subscription/SubscriptionYamlFlowValueParser.h"

#include <QDebug>
#include <QJsonArray>
#include <QJsonObject>

#include "subscription/SubscriptionYamlEscape.h"
#include "subscription/SubscriptionYamlQuoteStateMachine.h"
#include "subscription/SubscriptionYamlScalarValueParser.h"

namespace {

// Deepest flow-style nesting the reader accepts. Flow values nest by
// recursion, and the input is a subscription document from the network: one
// line of `[[[[...` would otherwise recurse until the stack overflows and
// takes the process (and, via the job object, the running core) down with
// it. Real Clash subscriptions nest a handful of levels (proxies -> node ->
// ws-opts -> headers); 64 leaves generous headroom while keeping the
// recursive descent -- and the QJsonValue destructor behind it -- far from
// the stack limit. Past this the value is malformed and fails like any
// other unparseable flow value.
constexpr int kMaxFlowNestingDepth = 64;

void skipFlowWhitespace(const QString& text, int* position)
{
    if (position == nullptr) {
        return;
    }
    while (*position < text.size() && text.at(*position).isSpace()) {
        ++(*position);
    }
}

// Where the quoted scalar at `position` ends. The quote rules themselves live in
// SubscriptionYamlQuoteStateMachine, shared with comment splitting and the scalar parser,
// so a node name is read by the same rule that decides where a comment begins.
bool findFlowQuotedScalarEnd(const QString& text, int position, int* quoteEndedAt, bool isKey = false)
{
    SubscriptionYamlQuoteStateMachine::Options options;
    // In flow style a scalar ends where the entry continues -- `,` `}` `]` -- or where
    // the text does. `{name: "a" b: c}` stops at neither, and reading `"a"` as the name
    // anyway is how the `b:` behind it disappeared.
    //
    // `requireDelimiterAfter` decides which quote closes the scalar; it does not object
    // to one that is the last thing in the text. So `{name: "a" b: c` -- the same entry
    // with its closing brace missing -- ends at the text, passes that rule, and hands
    // back the name `"a"` with `b: c` swallowed. The flow read therefore asks for both:
    // the value has to be everything that is left, unless a delimiter ends it.
    options.requireDelimiterAfter = true;
    options.requireEnd = true;
    options.allowColonAfter = isKey;
    const SubscriptionYamlQuoteStateMachine::Scan scan =
        SubscriptionYamlQuoteStateMachine::scanQuotedScalar(text, position, options);
    if (!scan.ok) {
        return false;
    }
    if (quoteEndedAt != nullptr) {
        *quoteEndedAt = scan.quoteEndedAt;
    }
    return true;
}

QString parseFlowQuotedString(const QString& text, int* position, bool* ok, bool isKey = false)
{
    if (ok != nullptr) {
        *ok = false;
    }
    if (position == nullptr) {
        return {};
    }

    int quoteEndedAt = -1;
    if (!findFlowQuotedScalarEnd(text, *position, &quoteEndedAt, isKey)) {
        return {};
    }

    const bool doubleQuoted = text.at(*position) == QChar('"');
    const QString body = text.mid(*position + 1, quoteEndedAt - *position - 1);
    *position = quoteEndedAt + 1;
    if (ok != nullptr) {
        *ok = true;
    }
    // Only double-quoted scalars honor YAML escapes so flow-style entries resolve
    // "\U0001F1EF" and friends the same way block-style ones do; single-quoted text keeps
    // backslashes verbatim. A doubled quote reaches the decoder as two quotes, which is
    // the literal quote it stands for; an escape the decoder does not know is kept as is.
    return doubleQuoted ? SubscriptionYamlEscape::unescape(body) : body;
}

QJsonValue parseFlowValue(const QString& text, int* position, bool* ok, int depth, bool* depthExceeded);

QJsonArray parseFlowArray(const QString& text, int* position, bool* ok, int depth, bool* depthExceeded)
{
    QJsonArray array;
    if (ok != nullptr) {
        *ok = false;
    }
    if (position == nullptr || *position >= text.size() || text.at(*position) != QChar('[')) {
        return array;
    }

    ++(*position);
    while (*position < text.size()) {
        skipFlowWhitespace(text, position);
        if (*position < text.size() && text.at(*position) == QChar(']')) {
            ++(*position);
            if (ok != nullptr) {
                *ok = true;
            }
            return array;
        }

        bool valueOk = false;
        const QJsonValue value = parseFlowValue(text, position, &valueOk, depth + 1, depthExceeded);
        if (!valueOk) {
            return {};
        }
        array.append(value);

        skipFlowWhitespace(text, position);
        if (*position >= text.size()) {
            return {};
        }
        if (text.at(*position) == QChar(',')) {
            ++(*position);
            continue;
        }
        if (text.at(*position) == QChar(']')) {
            ++(*position);
            if (ok != nullptr) {
                *ok = true;
            }
            return array;
        }
        return {};
    }

    return {};
}

QJsonObject parseFlowObject(const QString& text, int* position, bool* ok, int depth, bool* depthExceeded)
{
    QJsonObject object;
    if (ok != nullptr) {
        *ok = false;
    }
    if (position == nullptr || *position >= text.size() || text.at(*position) != QChar('{')) {
        return object;
    }

    ++(*position);
    while (*position < text.size()) {
        skipFlowWhitespace(text, position);
        if (*position < text.size() && text.at(*position) == QChar('}')) {
            ++(*position);
            if (ok != nullptr) {
                *ok = true;
            }
            return object;
        }

        QString key;
        if (*position < text.size() && (text.at(*position) == QChar('"') || text.at(*position) == QChar('\''))) {
            bool keyOk = false;
            key = parseFlowQuotedString(text, position, &keyOk, true);
            if (!keyOk) {
                return {};
            }
        } else {
            const int keyStart = *position;
            while (*position < text.size() && text.at(*position) != QChar(':')) {
                ++(*position);
            }
            if (*position >= text.size()) {
                return {};
            }
            key = text.mid(keyStart, *position - keyStart).trimmed();
        }

        if (key.isEmpty() || *position >= text.size() || text.at(*position) != QChar(':')) {
            return {};
        }

        ++(*position);
        skipFlowWhitespace(text, position);

        bool valueOk = false;
        const QJsonValue value = parseFlowValue(text, position, &valueOk, depth + 1, depthExceeded);
        if (!valueOk) {
            return {};
        }
        object.insert(key, value);

        skipFlowWhitespace(text, position);
        if (*position >= text.size()) {
            return {};
        }
        if (text.at(*position) == QChar(',')) {
            ++(*position);
            continue;
        }
        if (text.at(*position) == QChar('}')) {
            ++(*position);
            if (ok != nullptr) {
                *ok = true;
            }
            return object;
        }
        return {};
    }

    return {};
}

QJsonValue parseFlowValue(const QString& text, int* position, bool* ok, int depth, bool* depthExceeded)
{
    if (ok != nullptr) {
        *ok = false;
    }
    if (position == nullptr) {
        return {};
    }

    skipFlowWhitespace(text, position);
    if (*position >= text.size()) {
        return {};
    }

    const QChar current = text.at(*position);
    if ((current == QChar('{') || current == QChar('[')) && depth > kMaxFlowNestingDepth) {
        if (depthExceeded != nullptr) {
            *depthExceeded = true;
        }
        return {};
    }
    if (current == QChar('{')) {
        bool objectOk = false;
        const QJsonObject object = parseFlowObject(text, position, &objectOk, depth, depthExceeded);
        if (ok != nullptr) {
            *ok = objectOk;
        }
        return object;
    }
    if (current == QChar('[')) {
        bool arrayOk = false;
        const QJsonArray array = parseFlowArray(text, position, &arrayOk, depth, depthExceeded);
        if (ok != nullptr) {
            *ok = arrayOk;
        }
        return array;
    }
    if (current == QChar('"') || current == QChar('\'')) {
        bool stringOk = false;
        const QString value = parseFlowQuotedString(text, position, &stringOk);
        if (ok != nullptr) {
            *ok = stringOk;
        }
        return value;
    }

    const int start = *position;
    while (*position < text.size()) {
        const QChar ch = text.at(*position);
        if (ch == QChar(',') || ch == QChar('}') || ch == QChar(']')) {
            break;
        }
        ++(*position);
    }

    if (ok != nullptr) {
        *ok = true;
    }
    return SubscriptionYamlScalarValueParser::parse(text.mid(start, *position - start));
}

} // namespace

QJsonValue SubscriptionYamlFlowValueParser::parseValue(const QString& text)
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty()) {
        return QString();
    }

    bool depthExceeded = false;
    if (trimmed.startsWith(QChar('{'))) {
        int position = 0;
        bool ok = false;
        const QJsonObject object = parseFlowObject(trimmed, &position, &ok, 1, &depthExceeded);
        skipFlowWhitespace(trimmed, &position);
        if (ok && position == trimmed.size()) {
            return object;
        }
    }

    if (trimmed.startsWith(QChar('['))) {
        int position = 0;
        bool ok = false;
        const QJsonArray array = parseFlowArray(trimmed, &position, &ok, 1, &depthExceeded);
        skipFlowWhitespace(trimmed, &position);
        if (ok && position == trimmed.size()) {
            return array;
        }
    }

    if (depthExceeded) {
        // Not the scalar fallback below: handing back the raw text as a string
        // would silently turn a rejected value into data. Undefined is the
        // caller's signal that this value could not be read; a flow item then
        // lands in the skipped-node report instead of becoming a node.
        qWarning() << "SubscriptionYamlFlowValueParser: flow value nesting exceeds"
                   << kMaxFlowNestingDepth << "levels (value length" << trimmed.size()
                   << "); the value was rejected";
        return QJsonValue(QJsonValue::Undefined);
    }

    return SubscriptionYamlScalarValueParser::parse(trimmed);
}
