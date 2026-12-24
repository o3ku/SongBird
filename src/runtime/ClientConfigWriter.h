#pragma once

#include <optional>

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

#include "common/LoopbackControlEndpoint.h"
#include "common/OperationResult.h"
#include "domain/models/Config.h"
#include "domain/models/VmessItem.h"
#include "runtime/CoreInfo.h"
#include "runtime/GroupPlan.h"

class ClientConfigWriter {
public:
    struct GeneratedConfig {
        QString fileName;
        QJsonObject root;
    };

    // What the backend actually rendered, as opposed to what was asked
    // for. A valid plan can still fall back to the fixed node (fewer than
    // two members usable on the selected core, a Custom config copied
    // verbatim), and a valid endpoint can still be dropped (xray and
    // Custom have nowhere to embed it; a fixed-mode root only carries it
    // when realtime traffic is on). Callers that suppress app-side
    // failover, show group status, or poll the control API must key off
    // this outcome, never off the request they handed in.
    struct RenderOutcome {
        bool groupRendered = false;
        bool controlEndpointRendered = false;
    };

    struct GeneratedConfigSet {
        GeneratedConfig primary;
        QList<GeneratedConfig> auxiliary;
        OperationResult result = OperationResult::ok();
        RenderOutcome outcome;
    };

    // A group activation's generation outcome: the config set plus the members it actually
    // embeds, anchor first (the member tags are "member-1..N" over this order). Members that
    // cannot run on the launch core -- the protocol belongs to another core, or the core's
    // generator rejects the transport -- are dropped rather than failing the whole group, and
    // their display names come back for the log line.
    struct GroupGeneration {
        GeneratedConfigSet generated;
        QList<VmessItem> embeddedMembers;
        QStringList droppedMemberNames;
    };

    // Which members a group activation embeds and which core runs them, decided before any core
    // is resolved or launched. The launch core is the anchor's (first member) when it has a
    // native auto-select group, otherwise the first member's that does; members on any other
    // core are filtered out *before* the cap, so a group whose first entries are foreign still
    // fills the cap with members that can actually run. members comes back anchor first.
    //
    // Static on purpose: it reads only its arguments, never a writer's runtime core (which a
    // previous single-node session leaves behind), so the session's launch decision and a menu's
    // "would this group activate" question get the same answer from the same inputs.
    struct GroupLaunchPlan {
        CoreType launchCore = CoreType::Unknown;
        QList<VmessItem> members;
        // Members compatible with the launch core before the cap was applied.
        int compatibleMemberCount = 0;
        QStringList droppedMemberNames;
        // Set when members is empty: why no member can run as an auto-select group.
        QString failureMessage;
    };

    // maxMembers <= 0 means uncapped. An empty existingCoreTypes means "every catalog core".
    static GroupLaunchPlan planGroupLaunch(
        const Config& config,
        const QList<VmessItem>& members,
        const QList<CoreType>& existingCoreTypes,
        int maxMembers = 0);

    // The log line for members a group activation could not embed.
    static QString droppedMembersMessage(const QStringList& droppedMemberNames);

    explicit ClientConfigWriter(QString customConfigDirectory = {});

    void setExistingCoreTypes(const QList<CoreType>& existingCoreTypes);
    // 已有版本探测结果可直接传入；否则探测此次实际启动的可执行文件。
    void setRuntimeCoreInfo(const CoreInfo& coreInfo, const QString& version = {});

    // `groupPlan` is the optional group-mode plan (see runtime/GroupPlan.h).
    // Absent or invalid means fixed mode: the generated config is exactly
    // what it was before group mode existed. A valid plan is handed to the
    // selected backend, which renders the group and falls back to `server`
    // if fewer than two plan nodes are usable on that core. Custom configs
    // are copied verbatim and ignore the plan.
    // `controlEndpoint` is the optional loopback control API endpoint for
    // this launch (see common/LoopbackControlEndpoint.h). Absent or invalid
    // means no control API: the generated config is exactly what it was
    // before the endpoint existed. A valid endpoint is handed to the
    // selected backend, which embeds it in its own spelling, but only
    // when something will poll it: a rendered group, or realtime traffic
    // in fixed mode. Xray and Custom configs never carry it. The
    // auxiliary TUN config never carries it -- it is a second core
    // process and must not claim the same port. Custom configs ignore it
    // for the same verbatim-copy reason as the plan.
    // `outcome`, when given, is reset on entry and filled with what was
    // actually rendered; it stays all-false when the write fails, because
    // a config that never reached disk renders nothing the core will run.
    OperationResult writeClientConfig(
        const Config& config,
        const VmessItem& server,
        const QString& filePath,
        const std::optional<GroupPlan>& groupPlan = std::nullopt,
        const std::optional<LoopbackControlEndpoint::Endpoint>& controlEndpoint = std::nullopt,
        RenderOutcome* outcome = nullptr) const;
    OperationResult writeClientConfigs(
        const Config& config,
        const VmessItem& server,
        const QString& filePath,
        QStringList* auxiliaryPaths,
        const std::optional<GroupPlan>& groupPlan = std::nullopt,
        const std::optional<LoopbackControlEndpoint::Endpoint>& controlEndpoint = std::nullopt,
        RenderOutcome* outcome = nullptr) const;

    // Group activation: the primary outbound becomes the core's native auto-select group over
    // the members. members must be non-empty and ordered (first = anchor, preferred as the
    // launch core). When the anchor cannot run on a core with a native auto-select group, the
    // first member that can takes over the launch core and the anchor is dropped with the other
    // foreign members. embeddedMembers, when not null, receives the members the written config
    // actually embeds.
    OperationResult writeClientGroupConfigs(
        const Config& config,
        const QList<VmessItem>& members,
        const QString& filePath,
        QStringList* auxiliaryPaths,
        QList<VmessItem>* embeddedMembers = nullptr,
        // Set to true when the failure is the target itself (generation rejected the member
        // set: no member runs on the launch core, or the core has no auto-select group), as
        // opposed to a runtime path or disk failure that would hit a single-node write too.
        bool* targetUnusable = nullptr) const;

    GeneratedConfigSet generateClientConfigs(
        const Config& config,
        const VmessItem& server,
        const std::optional<GroupPlan>& groupPlan = std::nullopt,
        const std::optional<LoopbackControlEndpoint::Endpoint>& controlEndpoint = std::nullopt) const;

    GroupGeneration generateClientGroupConfigs(
        const Config& config,
        const QList<VmessItem>& members) const;

private:
    OperationResult writeCustomConfig(const VmessItem& server, const QString& filePath) const;
    OperationResult validateServer(const Config& config, const VmessItem& server) const;
    static OperationResult validateServerOnCore(const Config& config, const VmessItem& server, CoreType runtimeCore);
    OperationResult writeGeneratedConfig(const GeneratedConfig& generatedConfig, const QString& filePath) const;
    QJsonObject buildRoot(
        const Config& config,
        const VmessItem& server,
        const std::optional<GroupPlan>& groupPlan,
        const std::optional<LoopbackControlEndpoint::Endpoint>& controlEndpoint,
        RenderOutcome* outcome = nullptr) const;

    QString resolveCustomConfigPath(const QString& address) const;
    QList<CoreType> effectiveExistingCoreTypes() const;
    // The installed cores a group generation resolves members against. Unlike
    // effectiveExistingCoreTypes() it ignores the runtime core: the launch core of a group is
    // chosen by planGroupLaunch, and narrowing the list to it would re-resolve unpinned members
    // onto whatever core the previous session happened to run.
    QList<CoreType> groupExistingCoreTypes() const;

    QString customConfigDirectory_;
    QList<CoreType> existingCoreTypes_;
    CoreType runtimeCoreType_ = CoreType::Unknown;
    QString runtimeCoreVersion_;
};
