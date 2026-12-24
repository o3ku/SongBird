#pragma once

#include <QList>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <optional>

#include "common/LoopbackControlEndpoint.h"
#include "common/OperationResult.h"
#include "domain/models/Config.h"
#include "domain/models/VmessItem.h"
#include "runtime/GroupPlan.h"
#include "runtime/core/CoreAssetPlatform.h"
#include "runtime/core/CoreDescriptor.h"

// What an auxiliary TUN device should do with the traffic it captures.
//
// A TUN device is created by a core process of its own, separate from the proxy session, so the
// front end has to say which of the two states that process is in.
enum class AuxiliaryTunRouting {
    // Relay captured traffic into the local proxy listener. Used while the proxy session runs.
    RelayToLocalProxy,
    // Carry no proxy traffic at all: everything goes direct or is blocked. Used while the proxy
    // session is down so the adapter stays alive instead of being torn down and recreated.
    DirectOnly,
};

struct CoreUpdateAssetPolicy {
    QString builtInFallbackTagName;
    QString builtInFallbackAssetName64;
    QString builtInFallbackAssetName32;
    QString builtInFallbackRepositoryPath;
    QString directLatestAssetName64;
    QString directLatestAssetName32;
    QUrl directLatestDownloadUrl64;
    QUrl directLatestDownloadUrl32;
};

class ICoreBackend {
public:
    virtual ~ICoreBackend() = default;

    virtual CoreDescriptor descriptor() const = 0;
    virtual CoreType type() const = 0;
    virtual QString displayName() const = 0;
    virtual bool supportsConfigType(ConfigType configType) const = 0;
    virtual QStringList executableNames() const = 0;
    virtual QStringList launchArguments(const QString& configPlaceholder) const = 0;
    virtual bool appendConfigArgument() const = 0;
    virtual QStringList configPreflightArguments(const QString& configFilePath) const = 0;
    virtual QStringList versionCommandArguments() const = 0;
    virtual QString extractVersionFromOutput(const QString& output) const = 0;
    virtual OperationResult validateServer(const VmessItem& server) const = 0;
    virtual QJsonObject buildClientRoot(const Config& config, const VmessItem& server) const = 0;
    // Group mode: render every node in the plan and let the core pick between
    // them, instead of pinning `server`. `server` stays the fixed-mode node
    // (and the fallback when the plan is absent, too small, or renders fewer
    // than two usable outbounds for this core). The default keeps the fixed
    // rendering, so a backend without group support degrades instead of
    // failing; the three real backends override it.
    virtual QJsonObject buildClientRoot(
        const Config& config,
        const VmessItem& server,
        const std::optional<GroupPlan>& groupPlan) const
    {
        Q_UNUSED(groupPlan)
        return buildClientRoot(config, server);
    }
    // Control-endpoint mode: the same root as the three-argument form, plus
    // the core's local control API (sing-box clash_api, mihomo
    // external-controller) bound to the loopback endpoint. The default
    // ignores the endpoint and falls back to the three-argument form, so a
    // core without such an API (xray) renders exactly what it rendered
    // without one; sing-box and mihomo override it. An absent or invalid
    // endpoint must also render exactly the three-argument root.
    virtual QJsonObject buildClientRoot(
        const Config& config,
        const VmessItem& server,
        const std::optional<GroupPlan>& groupPlan,
        const std::optional<LoopbackControlEndpoint::Endpoint>& controlEndpoint) const
    {
        Q_UNUSED(controlEndpoint)
        return buildClientRoot(config, server, groupPlan);
    }
    // Root for an auxiliary core process whose only job is to create a TUN device.
    // Returns an empty object when the core cannot back a TUN device.
    virtual QJsonObject buildAuxiliaryTunClientRoot(const Config& config, AuxiliaryTunRouting routing) const
    {
        Q_UNUSED(config)
        Q_UNUSED(routing)
        return {};
    }
    // Root whose primary outbound is the core's native latency-based auto-select group over
    // the ordered members (members.first() is the anchor the session resolved -- it drives
    // nothing here, the group picks the live node). The route keeps pointing at the primary
    // tag; only the primary outbound becomes the group. Returns an empty object when the core
    // has no native auto-select group (Xray), which the writer reports as a failed generation.
    virtual QJsonObject buildClientGroupRoot(const Config& config, const QList<VmessItem>& members) const
    {
        Q_UNUSED(config)
        Q_UNUSED(members)
        return {};
    }
    // Whether buildClientGroupRoot() can produce anything for this core (sing-box urltest,
    // Mihomo url-test: yes; Xray: no). The capability question without the cost of a probe
    // generation -- the writer asks it while picking a group's launch core.
    virtual bool hasNativeAutoSelectGroup() const
    {
        return false;
    }
    virtual QUrl releasesApiUrl() const = 0;
    // Which release asset to fetch, and what to fall back to when GitHub's release lookup is
    // unavailable. Both are functions of the target platform because every vendor names its
    // per-OS, per-architecture downloads differently.
    virtual CoreUpdateAssetPolicy updateAssetPolicy(CoreAssetPlatform platform) const = 0;
    virtual int scoreReleaseAssetName(const QString& assetName, CoreAssetPlatform platform) const = 0;
};
