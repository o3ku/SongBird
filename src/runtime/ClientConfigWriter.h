#pragma once

#include <optional>

#include <QJsonObject>
#include <QString>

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

    GeneratedConfigSet generateClientConfigs(
        const Config& config,
        const VmessItem& server,
        const std::optional<GroupPlan>& groupPlan = std::nullopt,
        const std::optional<LoopbackControlEndpoint::Endpoint>& controlEndpoint = std::nullopt) const;

private:
    OperationResult writeCustomConfig(const VmessItem& server, const QString& filePath) const;
    OperationResult validateServer(const Config& config, const VmessItem& server) const;
    OperationResult writeGeneratedConfig(const GeneratedConfig& generatedConfig, const QString& filePath) const;
    QJsonObject buildRoot(
        const Config& config,
        const VmessItem& server,
        const std::optional<GroupPlan>& groupPlan,
        const std::optional<LoopbackControlEndpoint::Endpoint>& controlEndpoint,
        RenderOutcome* outcome = nullptr) const;

    QString resolveCustomConfigPath(const QString& address) const;
    QList<CoreType> effectiveExistingCoreTypes() const;

    QString customConfigDirectory_;
    QList<CoreType> existingCoreTypes_;
    CoreType runtimeCoreType_ = CoreType::Unknown;
    QString runtimeCoreVersion_;
};
