#pragma once

#include "runtime/core/ICoreBackend.h"

class SingBoxCoreBackend final : public ICoreBackend {
public:
    CoreDescriptor descriptor() const override;
    CoreType type() const override;
    QString displayName() const override;
    bool supportsConfigType(ConfigType configType) const override;
    QStringList executableNames() const override;
    QStringList launchArguments(const QString& configPlaceholder) const override;
    bool appendConfigArgument() const override;
    QStringList configPreflightArguments(const QString& configFilePath) const override;
    QStringList versionCommandArguments() const override;
    QString extractVersionFromOutput(const QString& output) const override;
    OperationResult validateServer(const VmessItem& server) const override;
    QJsonObject buildClientRoot(const Config& config, const VmessItem& server) const override;
    QJsonObject buildClientRoot(
        const Config& config,
        const VmessItem& server,
        const std::optional<GroupPlan>& groupPlan) const override;
    QJsonObject buildClientRoot(
        const Config& config,
        const VmessItem& server,
        const std::optional<GroupPlan>& groupPlan,
        const std::optional<LoopbackControlEndpoint::Endpoint>& controlEndpoint) const override;
    QJsonObject buildClientGroupRoot(const Config& config, const QList<VmessItem>& members) const override;
    bool hasNativeAutoSelectGroup() const override { return true; }
    QJsonObject buildAuxiliaryTunClientRoot(const Config& config, AuxiliaryTunRouting routing) const override;
    QUrl releasesApiUrl() const override;
    CoreUpdateAssetPolicy updateAssetPolicy(CoreAssetPlatform platform) const override;
    int scoreReleaseAssetName(const QString& assetName, CoreAssetPlatform platform) const override;

private:
    static QJsonObject buildTunCompatClientRoot(const Config& config, AuxiliaryTunRouting routing);
    static QJsonObject buildLog(const Config& config, bool writeLogFile);
    static QJsonObject buildExperimental(const Config& config);
    static QJsonArray buildInbounds(const Config& config);
    QJsonArray buildOutbounds(
        const Config& config,
        const VmessItem& server,
        const std::optional<GroupPlan>& groupPlan) const;
    static void rewriteProxyReferences(QJsonObject& root, const QString& groupName);
    static QJsonArray buildGroupOutbounds(const Config& config, const QList<VmessItem>& members);
    static QJsonObject assembleClientRoot(const Config& config, const QJsonArray& outbounds);
};
