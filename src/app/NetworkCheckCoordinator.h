#pragma once

#include <functional>

#include <QObject>
#include <QString>

#include "common/NetworkCheckReport.h"
#include "domain/models/Config.h"

class QDnsLookup;
class QNetworkAccessManager;
class QNetworkReply;
class UdpRelayProbe;

// Runs the leak check the Help menu offers: measure the proxy exit, measure the direct baseline,
// ask STUN which address this machine's UDP leaves as, and ask an authority what subnet the
// resolver advertises; then let NetworkCheckPolicy turn the four into findings.
//
// Everything here is asynchronous on purpose. The alternative (the blocking location probe on the
// GUI thread) would freeze the window for up to eight seconds with nothing on screen, and the one
// thing this check must not do is look broken while it works.
//
// The coordinator never changes a setting. It reports, the user decides -- a check that fixes
// things on its own is indistinguishable from one that guesses.
class NetworkCheckCoordinator final : public QObject
{
    Q_OBJECT

public:
    struct Dependencies {
        // The config as it is right now, not as it was at startup: the check judges what the user
        // is actually running.
        std::function<Config()> config;
        // Whether an applied system proxy exists. Not derivable from the config -- the snapshot
        // lives in the state file -- and it is half of "is anything captured at all".
        std::function<bool()> systemProxyConfigured;
    };

    // One request's budget. The trace endpoint answers in tens of milliseconds; six seconds is
    // the "this path is dead" threshold, not a speed target.
    static constexpr int kRequestTimeoutMs = 6000;

    explicit NetworkCheckCoordinator(Dependencies deps, QObject* parent = nullptr);

    void start();
    void cancel();
    bool isRunning() const { return running_; }

signals:
    // Localized, shown while the check runs ("measuring the proxy exit").
    void progress(const QString& step);
    void finished(NetworkCheckReport report);

private:
    void measureDirect();
    void measureProxyExit(const QString& directError);
    void measureUdp();
    // Only when the STUN answer is an address that is neither of the two known ones: whose
    // address it is decides whether the finding is a leak or a node quirk.
    void measureUdpGeo();
    bool udpGeoLookupWanted() const;
    void measureDns();
    void fetchTrace(bool throughProxy, const std::function<void(const NetworkCheckReport&)>& done);
    void finish();

    Dependencies deps_;
    NetworkCheckReport report_;
    QNetworkAccessManager* network_ = nullptr;
    UdpRelayProbe* udpProbe_ = nullptr;
    QDnsLookup* dnsLookup_ = nullptr;
    QNetworkReply* pendingReply_ = nullptr;
    bool running_ = false;
    bool cancelled_ = false;
};
