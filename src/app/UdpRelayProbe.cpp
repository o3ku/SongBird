#include "app/UdpRelayProbe.h"

#include <QHostInfo>
#include <QRandomGenerator>
#include <QTimer>
#include <QUdpSocket>

namespace {

constexpr quint16 kStunBindingRequest = 0x0001;
constexpr quint16 kStunBindingSuccess = 0x0101;
constexpr quint32 kStunMagicCookie = 0x2112A442;
constexpr int kTransactionIdBytes = 12;
constexpr int kStunHeaderBytes = 20;

void appendBigEndian16(QByteArray& out, quint16 value)
{
    out.append(static_cast<char>((value >> 8) & 0xFF));
    out.append(static_cast<char>(value & 0xFF));
}

void appendBigEndian32(QByteArray& out, quint32 value)
{
    out.append(static_cast<char>((value >> 24) & 0xFF));
    out.append(static_cast<char>((value >> 16) & 0xFF));
    out.append(static_cast<char>((value >> 8) & 0xFF));
    out.append(static_cast<char>(value & 0xFF));
}

quint32 readBigEndian32(const QByteArray& in, int offset)
{
    return (static_cast<quint32>(static_cast<quint8>(in.at(offset))) << 24)
        | (static_cast<quint32>(static_cast<quint8>(in.at(offset + 1))) << 16)
        | (static_cast<quint32>(static_cast<quint8>(in.at(offset + 2))) << 8)
        | static_cast<quint32>(static_cast<quint8>(in.at(offset + 3)));
}

QString endpointLabel(const UdpRelayProbe::Endpoint& endpoint)
{
    return QStringLiteral("%1:%2").arg(endpoint.host).arg(endpoint.port);
}

} // namespace

QList<UdpRelayProbe::Endpoint> UdpRelayProbe::defaultEndpoints()
{
    // Two operators, and the cloudflare one comes first: a single blocked STUN server must not be
    // able to carry a verdict about the user's own node, and a probe that fails for the wrong
    // reason is worse than no probe at all.
    return {
        Endpoint{QStringLiteral("stun.cloudflare.com"), 3478},
        Endpoint{QStringLiteral("stun.l.google.com"), 19302},
    };
}

QByteArray UdpRelayProbe::buildBindingRequest(const QByteArray& transactionId)
{
    QByteArray request;
    request.reserve(kStunHeaderBytes);
    appendBigEndian16(request, kStunBindingRequest);
    appendBigEndian16(request, 0); // no attributes
    appendBigEndian32(request, kStunMagicCookie);
    request.append(transactionId.left(kTransactionIdBytes).leftJustified(kTransactionIdBytes, '\0', true));
    return request;
}

bool UdpRelayProbe::isBindingSuccess(const QByteArray& datagram, const QByteArray& transactionId)
{
    if (datagram.size() < kStunHeaderBytes || transactionId.size() < kTransactionIdBytes) {
        return false;
    }
    const quint16 messageType =
        (static_cast<quint16>(static_cast<quint8>(datagram.at(0))) << 8)
        | static_cast<quint8>(datagram.at(1));
    if (messageType != kStunBindingSuccess) {
        return false;
    }
    if (readBigEndian32(datagram, 4) != kStunMagicCookie) {
        return false;
    }
    // The transaction id is the whole anti-spoofing story: an answer that does not echo ours came
    // from somewhere else on the path and proves nothing about our own node.
    return datagram.mid(8, kTransactionIdBytes) == transactionId.left(kTransactionIdBytes);
}

QString UdpRelayProbe::mappedIpv4(const QByteArray& datagram)
{
    if (datagram.size() < kStunHeaderBytes) {
        return {};
    }
    int offset = kStunHeaderBytes;
    while (offset + 4 <= datagram.size()) {
        const quint16 attributeType =
            (static_cast<quint16>(static_cast<quint8>(datagram.at(offset))) << 8)
            | static_cast<quint8>(datagram.at(offset + 1));
        const int attributeLength =
            (static_cast<int>(static_cast<quint8>(datagram.at(offset + 2))) << 8)
            | static_cast<int>(static_cast<quint8>(datagram.at(offset + 3)));
        const int valueOffset = offset + 4;
        if (attributeLength < 0 || valueOffset + attributeLength > datagram.size()) {
            return {};
        }

        // XOR-MAPPED-ADDRESS: 0 reserved, 1 family, 2 XOR'd port, then the XOR'd address. The XOR
        // key is the magic cookie, which is what keeps a middlebox from rewriting the answer.
        constexpr quint16 kXorMappedAddress = 0x0020;
        if (attributeType == kXorMappedAddress && attributeLength >= 8) {
            const quint8 family = static_cast<quint8>(datagram.at(valueOffset + 1));
            if (family != 0x01) {
                return {};
            }
            static const quint8 cookie[4] = {0x21, 0x12, 0xA4, 0x42};
            QStringList parts;
            for (int index = 0; index < 4; ++index) {
                parts.append(QString::number(static_cast<quint8>(datagram.at(valueOffset + 4 + index)) ^ cookie[index]));
            }
            return parts.join(QLatin1Char('.'));
        }

        // Attributes are padded to a four-byte boundary.
        offset = valueOffset + attributeLength + ((4 - (attributeLength % 4)) % 4);
    }
    return {};
}

UdpRelayProbe::UdpRelayProbe(QObject* parent)
    : UdpRelayProbe(defaultEndpoints(), parent)
{
}

UdpRelayProbe::UdpRelayProbe(QList<Endpoint> endpoints, QObject* parent)
    : QObject(parent)
    , endpoints_(std::move(endpoints))
{
    socket_ = new QUdpSocket(this);
    timeout_ = new QTimer(this);
    timeout_->setSingleShot(true);
    // The deadline is reported as a measurement ("failed after N ms"), and the test reads it back
    // against the budget. Qt's default coarse timer may fire up to 5% early, which on a 3 s budget
    // is 150 ms the user is told the probe waited when it did not.
    timeout_->setTimerType(Qt::PreciseTimer);
    connect(timeout_, &QTimer::timeout, this, [this]() {
        // One endpoint did not answer. Walk the list rather than declaring the node broken: the
        // next server might be the one on a network the previous one is blocked from.
        tryEndpoint(endpointIndex_ + 1);
    });
    connect(socket_, &QUdpSocket::readyRead, this, [this]() {
        while (socket_->hasPendingDatagrams()) {
            QByteArray datagram;
            datagram.resize(static_cast<int>(socket_->pendingDatagramSize()));
            const qint64 received = socket_->readDatagram(datagram.data(), datagram.size());
            if (received < 0) {
                break;
            }
            datagram.truncate(static_cast<int>(received));
            if (isBindingSuccess(datagram, transactionId_)) {
                answeredMappedIp_ = mappedIpv4(datagram);
                finish(true, QString());
                return;
            }
        }
    });
}

void UdpRelayProbe::start()
{
    if (running_) {
        abort();
    }

    transactionId_.clear();
    transactionId_.reserve(kTransactionIdBytes);
    for (int i = 0; i < kTransactionIdBytes / 4; ++i) {
        appendBigEndian32(transactionId_, QRandomGenerator::system()->generate());
    }

    running_ = true;
    elapsed_.start();
    if (socket_->state() != QAbstractSocket::BoundState) {
        // Any interface: the datagram has to leave the way the user's own traffic leaves, which is
        // the TUN adapter, not a loopback bind.
        socket_->bind(QHostAddress(QHostAddress::AnyIPv4), 0);
    }
    tryEndpoint(0);
}

void UdpRelayProbe::abort()
{
    if (!running_) {
        return;
    }
    running_ = false;
    timeout_->stop();
}

void UdpRelayProbe::tryEndpoint(int index)
{
    if (!running_) {
        return;
    }
    if (index >= endpoints_.size()) {
        finish(false, QStringLiteral("no STUN binding response from %1 server(s)").arg(endpoints_.size()));
        return;
    }

    endpointIndex_ = index;
    const Endpoint endpoint = endpoints_.at(index);
    pendingLabel_ = endpointLabel(endpoint);

    QHostAddress literal;
    if (literal.setAddress(endpoint.host)) {
        sendTo(literal);
        return;
    }

    // Resolved asynchronously: on this machine name resolution itself runs through the core, so a
    // blocking lookup would stall the window during the one diagnostic that must never do that.
    QHostInfo::lookupHost(endpoint.host, this, [this, index](const QHostInfo& info) {
        if (!running_ || index != endpointIndex_) {
            return;
        }
        if (info.addresses().isEmpty()) {
            tryEndpoint(index + 1);
            return;
        }
        sendTo(info.addresses().first());
    });
}

void UdpRelayProbe::sendTo(const QHostAddress& address)
{
    timeout_->start(endpointTimeoutMs_);
    socket_->writeDatagram(buildBindingRequest(transactionId_), address, endpoints_.at(endpointIndex_).port);
}

void UdpRelayProbe::finish(bool answered, const QString& error)
{
    running_ = false;
    timeout_->stop();

    Result result;
    result.answered = answered;
    result.mappedIp = answered ? answeredMappedIp_ : QString();
    result.latencyMs = static_cast<int>(elapsed_.elapsed());
    result.endpoint = pendingLabel_;
    result.error = answered ? QString() : error;
    emit finished(result);
}
