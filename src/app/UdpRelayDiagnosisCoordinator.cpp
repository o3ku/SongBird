#include "app/UdpRelayDiagnosisCoordinator.h"

#include <utility>

#include <QCoreApplication>

UdpRelayDiagnosisCoordinator::UdpRelayDiagnosisCoordinator(Dependencies deps, QObject* parent)
    : QObject(parent)
    , deps_(std::move(deps))
{
}

void UdpRelayDiagnosisCoordinator::setProbeEndpoints(QList<UdpRelayProbe::Endpoint> endpoints)
{
    // Only meaningful before the probe exists: a running probe owns its endpoint walk, and
    // swapping the list underneath it would make the verdict depend on timing.
    if (probe_ != nullptr) {
        return;
    }
    endpoints_ = std::move(endpoints);
}

void UdpRelayDiagnosisCoordinator::setProbeTimeoutMs(int ms)
{
    if (probe_ != nullptr) {
        return;
    }
    probeTimeoutMs_ = ms;
}

void UdpRelayDiagnosisCoordinator::noteSessionActivated()
{
    if (probedThisSession_) {
        return;
    }

    // One question, asked once, only where the config promises something. TUN off means no
    // promise; a policy other than "rule" means the user did not ask for UDP to follow the rules,
    // and a "your node cannot relay UDP" message would be noise about a decision they made.
    const UdpRelayDiagnosisLogic::Inputs inputs{
        deps_.tunEnabled != nullptr && deps_.tunEnabled(),
        deps_.udpRouting != nullptr ? deps_.udpRouting() : QString(),
        false};
    if (UdpRelayDiagnosisLogic::evaluate(inputs) != UdpRelayDiagnosisLogic::Status::Unconfirmed) {
        return;
    }

    probedThisSession_ = true;
    runProbe();
}

void UdpRelayDiagnosisCoordinator::noteSessionStopped()
{
    probedThisSession_ = false;
    notifiedThisSession_ = false;
    if (probe_ != nullptr) {
        probe_->abort();
    }
}

void UdpRelayDiagnosisCoordinator::runProbe()
{
    if (probe_ == nullptr) {
        probe_ = new UdpRelayProbe(endpoints_, this);
        probe_->setEndpointTimeoutMs(probeTimeoutMs_);
        connect(probe_, &UdpRelayProbe::finished, this, [this](const UdpRelayProbe::Result& result) {
            reportResult(result);
        });
    }
    probe_->start();
}

void UdpRelayDiagnosisCoordinator::reportResult(const UdpRelayProbe::Result& result)
{
    const UdpRelayDiagnosisLogic::Inputs inputs{
        deps_.tunEnabled != nullptr && deps_.tunEnabled(),
        deps_.udpRouting != nullptr ? deps_.udpRouting() : QString(),
        result.answered};
    const UdpRelayDiagnosisLogic::Status status = UdpRelayDiagnosisLogic::evaluate(inputs);
    // Read at check time like the policy: a notice the user has already seen must stay spent even
    // if the node was renamed, switched, or the profile restarted while the probe was in flight.
    const bool noticeAlreadyGiven = deps_.noticeAlreadyGiven != nullptr && deps_.noticeAlreadyGiven();

    if (status == UdpRelayDiagnosisLogic::Status::Relayed) {
        // A success still belongs in the log: "UDP works" is the fact that makes a later failure
        // legible, and it is the one line that tells an operator the node was relayed at all.
        if (deps_.log) {
            deps_.log(
                QCoreApplication::translate(
                    "UdpRelayDiagnosisCoordinator",
                    "UDP relay check passed: %1 answered in %2 ms.")
                    .arg(result.endpoint)
                    .arg(result.latencyMs),
                false);
        }
        return;
    }
    if (status == UdpRelayDiagnosisLogic::Status::NotChecked) {
        // The user changed the policy (or turned TUN off) while the probe was in flight. Nothing
        // was promised any more, so nothing is owed either way.
        return;
    }

    if (deps_.log) {
        deps_.log(
            QCoreApplication::translate(
                "UdpRelayDiagnosisCoordinator",
                "UDP relay check failed after %1 ms (%2): %3")
                .arg(result.latencyMs)
                .arg(result.endpoint, result.error),
            true);
    }

    if (deps_.notify == nullptr || notifiedThisSession_) {
        return;
    }
    // The log line above records this session either way; the notice is the one-shot the user
    // asked not to see again. A host that cannot persist the flag still gets the in-session guard
    // below, which is why notifiedThisSession_ is kept.
    if (noticeAlreadyGiven) {
        return;
    }
    notifiedThisSession_ = true;
    if (deps_.markNoticeGiven) {
        // Recorded before the notice is raised, so a host that loses the process right after
        // showing it does not owe the user the same message again next launch.
        deps_.markNoticeGiven();
    }
    deps_.notify(
        QCoreApplication::translate("UdpRelayDiagnosisCoordinator", "UDP relay check"),
        QCoreApplication::translate(
            "UdpRelayDiagnosisCoordinator",
            "UDP Routing is set to \"rule\", but this node did not relay a UDP probe. Voice and video "
            "calls to servers outside China, games and QUIC will likely fail; domestic meetings "
            "(Tencent Meeting, DingTalk) and other China-hosted UDP keep going direct. Switch to a "
            "node that supports UDP, or set UDP Routing back to \"direct\" -- that makes your real "
            "public address readable by WebRTC and QUIC again."));
}
