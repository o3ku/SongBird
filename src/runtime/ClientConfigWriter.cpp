#include "runtime/ClientConfigWriter.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSaveFile>

#include <utility>

#include "common/JsonFile.h"
#include "common/ProcessRunner.h"
#include "runtime/ProtocolConfigMapper.h"
#include "runtime/ProtocolCoreCompat.h"
#include "runtime/TunCompatCoreRequirement.h"
#include "runtime/XrayTlsCompatibility.h"
#include "runtime/core/CoreBackendRegistry.h"
#include "runtime/core/ICoreBackend.h"

namespace {

bool isValidJsonObjectText(const QString& value)
{
    if (value.trimmed().isEmpty()) {
        return true;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(value.toUtf8(), &parseError);
    return parseError.error == QJsonParseError::NoError && document.isObject();
}

// Whether `root` really carries the plan's group, in whichever spelling
// the selected backend uses: a sing-box urltest outbound, a mihomo
// url-test proxy-group, or an xray balancer, each under the plan's group
// name. A fixed-mode root contains none of these under that name (mihomo's
// fixed group is a `select`, sing-box's fixed outbound is the node
// itself), so this reads the rendered truth rather than the request.
bool rootRendersGroup(const QJsonObject& root, const QString& groupName)
{
    for (const QJsonValue& value : root.value(QStringLiteral("outbounds")).toArray()) {
        const QJsonObject outbound = value.toObject();
        if (outbound.value(QStringLiteral("type")).toString() == QStringLiteral("urltest")
            && outbound.value(QStringLiteral("tag")).toString() == groupName) {
            return true;
        }
    }
    for (const QJsonValue& value : root.value(QStringLiteral("proxy-groups")).toArray()) {
        const QJsonObject group = value.toObject();
        if (group.value(QStringLiteral("type")).toString() == QStringLiteral("url-test")
            && group.value(QStringLiteral("name")).toString() == groupName) {
            return true;
        }
    }
    const QJsonArray balancers = root.value(QStringLiteral("routing")).toObject()
                                     .value(QStringLiteral("balancers")).toArray();
    for (const QJsonValue& value : balancers) {
        if (value.toObject().value(QStringLiteral("tag")).toString() == groupName) {
            return true;
        }
    }
    return false;
}

// Whether `root` really embeds `endpoint`, in sing-box's clash_api or
// mihomo's external-controller spelling, secret included. Matching both
// halves keeps a root that merely mentions the port (or a stale secret)
// from reading as a pollable endpoint.
bool rootRendersControlEndpoint(
    const QJsonObject& root,
    const LoopbackControlEndpoint::Endpoint& endpoint)
{
    const QString address = QStringLiteral("127.0.0.1:%1").arg(endpoint.port);
    const QJsonObject clashApi = root.value(QStringLiteral("experimental")).toObject()
                                     .value(QStringLiteral("clash_api")).toObject();
    if (clashApi.value(QStringLiteral("external_controller")).toString() == address
        && clashApi.value(QStringLiteral("secret")).toString() == endpoint.secret) {
        return true;
    }
    return root.value(QStringLiteral("external-controller")).toString() == address
        && root.value(QStringLiteral("secret")).toString() == endpoint.secret;
}

} // namespace

ClientConfigWriter::ClientConfigWriter(QString customConfigDirectory)
    : customConfigDirectory_(std::move(customConfigDirectory))
{
}

void ClientConfigWriter::setExistingCoreTypes(const QList<CoreType>& existingCoreTypes)
{
    existingCoreTypes_ = existingCoreTypes;
}

void ClientConfigWriter::setRuntimeCoreInfo(const CoreInfo& coreInfo, const QString& version)
{
    const ICoreBackend* backend = coreInfo.type == CoreType::Unknown
        ? coreBackendForExecutableName(QFileInfo(coreInfo.program).fileName()) : coreBackend(coreInfo.type);
    runtimeCoreType_ = backend != nullptr ? backend->type() : CoreType::Unknown;
    runtimeCoreVersion_ = version.trimmed();
    if (runtimeCoreType_ != CoreType::Xray || !runtimeCoreVersion_.isEmpty()) {
        return;
    }
    ProcessRunner::Request request;
    request.program = coreInfo.program;
    request.arguments = backend->versionCommandArguments();
    request.workingDirectory = coreInfo.workingDirectory;
    const ProcessRunner::Outcome outcome = ProcessRunner::runToCompletion(request);
    if (outcome.completedNormally()) {
        runtimeCoreVersion_ = backend->extractVersionFromOutput(outcome.output);
    }
}

QList<CoreType> ClientConfigWriter::effectiveExistingCoreTypes() const
{
    // 已解析的启动核心优先作为自动选择结果，测速清空协议策略后也不能换成其他核心。
    if (runtimeCoreType_ != CoreType::Unknown) {
        return {runtimeCoreType_};
    }
    // When AppBootstrap has not pushed the installed-core snapshot yet (or in
    // tests that construct the writer directly), fall back to treating both
    // Xray and SingBox as available so behavior matches the pre-fix default.
    return existingCoreTypes_.isEmpty() ? availableCoreTypes() : existingCoreTypes_;
}

OperationResult ClientConfigWriter::writeClientConfig(
    const Config& config,
    const VmessItem& server,
    const QString& filePath,
    const std::optional<GroupPlan>& groupPlan,
    const std::optional<LoopbackControlEndpoint::Endpoint>& controlEndpoint,
    RenderOutcome* outcome) const
{
    return writeClientConfigs(
        config, server, filePath, nullptr, groupPlan, controlEndpoint, outcome);
}

OperationResult ClientConfigWriter::writeClientConfigs(
    const Config& config,
    const VmessItem& server,
    const QString& filePath,
    QStringList* auxiliaryPaths,
    const std::optional<GroupPlan>& groupPlan,
    const std::optional<LoopbackControlEndpoint::Endpoint>& controlEndpoint,
    RenderOutcome* outcome) const
{
    if (outcome != nullptr) {
        *outcome = {};
    }
    if (server.address.trimmed().isEmpty()) {
        return OperationResult::fail(QCoreApplication::translate("ClientConfigWriter", "Cannot generate config for an empty server address."));
    }

    if (filePath.trimmed().isEmpty()) {
        return OperationResult::fail(QCoreApplication::translate("ClientConfigWriter", "Runtime config path is empty."));
    }

    const OperationResult validationResult = validateServer(config, server);
    if (!validationResult.success) {
        return validationResult;
    }

    if (server.configType == ConfigType::Custom) {
        // Copied verbatim: neither the group plan nor the control
        // endpoint is rendered, whatever the caller asked for. The
        // outcome reset above already says so.
        return writeCustomConfig(server, filePath);
    }

    const QFileInfo fileInfo(filePath);
    if (!fileInfo.dir().exists() && !QDir().mkpath(fileInfo.dir().absolutePath())) {
        return OperationResult::fail(QCoreApplication::translate("ClientConfigWriter", "Failed to create runtime config directory."));
    }

    const GeneratedConfigSet generated = generateClientConfigs(config, server, groupPlan, controlEndpoint);
    if (!generated.result.success) {
        return generated.result;
    }
    if (generated.primary.root.isEmpty()) {
        return OperationResult::fail(
            QCoreApplication::translate("ClientConfigWriter", "%1 cannot generate a runtime config for %2 servers.")
                .arg(coreTypeDisplayName(resolveSelectedCoreType(config, server, effectiveExistingCoreTypes())))
                .arg(configTypeDisplayName(server.configType)));
    }

    const OperationResult primaryWriteResult = writeGeneratedConfig(generated.primary, filePath);
    if (!primaryWriteResult.success) {
        return primaryWriteResult;
    }

    if (auxiliaryPaths != nullptr) {
        auxiliaryPaths->clear();
    }

    const QDir outputDirectory = fileInfo.dir();
    for (const GeneratedConfig& auxiliaryConfig : generated.auxiliary) {
        const QString auxiliaryPath = outputDirectory.filePath(auxiliaryConfig.fileName);
        const OperationResult auxiliaryWriteResult = writeGeneratedConfig(auxiliaryConfig, auxiliaryPath);
        if (!auxiliaryWriteResult.success) {
            return auxiliaryWriteResult;
        }
        if (auxiliaryPaths != nullptr) {
            auxiliaryPaths->append(auxiliaryPath);
        }
    }

    if (outcome != nullptr) {
        *outcome = generated.outcome;
    }
    return primaryWriteResult;
}

OperationResult ClientConfigWriter::writeCustomConfig(const VmessItem& server, const QString& filePath) const
{
    const QString sourcePath = resolveCustomConfigPath(server.address);
    if (sourcePath.trimmed().isEmpty() || !QFileInfo::exists(sourcePath)) {
        return OperationResult::fail(QCoreApplication::translate("ClientConfigWriter", "Custom config file does not exist."));
    }

    const QFileInfo fileInfo(filePath);
    if (!fileInfo.dir().exists() && !QDir().mkpath(fileInfo.dir().absolutePath())) {
        return OperationResult::fail(QCoreApplication::translate("ClientConfigWriter", "Failed to create runtime config directory."));
    }

    if (QFileInfo(sourcePath).absoluteFilePath().compare(fileInfo.absoluteFilePath(), Qt::CaseInsensitive) == 0) {
        return OperationResult::ok(QCoreApplication::translate("ClientConfigWriter", "Runtime config generated: %1").arg(QDir::toNativeSeparators(filePath)));
    }

    if (QFileInfo::exists(filePath) && !QFile::remove(filePath)) {
        return OperationResult::fail(QCoreApplication::translate("ClientConfigWriter", "Failed to replace existing runtime custom config file."));
    }

    if (!QFile::copy(sourcePath, filePath)) {
        return OperationResult::fail(QCoreApplication::translate("ClientConfigWriter", "Failed to copy custom config file to runtime path."));
    }

    return OperationResult::ok(QCoreApplication::translate("ClientConfigWriter", "Runtime config generated: %1").arg(QDir::toNativeSeparators(filePath)));
}

ClientConfigWriter::GeneratedConfigSet ClientConfigWriter::generateClientConfigs(
    const Config& config,
    const VmessItem& server,
    const std::optional<GroupPlan>& groupPlan,
    const std::optional<LoopbackControlEndpoint::Endpoint>& controlEndpoint) const
{
    GeneratedConfigSet generated;
    generated.primary.fileName = QStringLiteral("config.generated.json");
    generated.primary.root = buildRoot(
        config, server, groupPlan, controlEndpoint, &generated.outcome);
    if (server.configType == ConfigType::Custom) {
        // The write path copies the custom file verbatim and never runs
        // this root, so nothing here counts as rendered for a Custom node.
        generated.outcome = {};
    }
    if (!generated.primary.root.isEmpty() && runtimeCoreType_ == CoreType::Xray
        && resolveSelectedCoreType(config, server, effectiveExistingCoreTypes()) == CoreType::Xray) {
        generated.result = XrayTlsCompatibility::adaptConfig(
            generated.primary.root, runtimeCoreVersion_, QDateTime::currentDateTimeUtc());
        if (!generated.result.success) {
            generated.primary.root = {};
            generated.outcome = {};
            return generated;
        }
    }

    const QList<CoreType> auxiliaryCoreTypes =
        resolveAuxiliaryTunCompatCoreTypes(config, server, effectiveExistingCoreTypes());
    for (const CoreType auxiliaryCoreType : auxiliaryCoreTypes) {
        // The local rewrite has not split upstream's non-legacy Xray TUN relay path yet.
        // Keep emitting the sing-box sidecar whenever Xray runs with TUN so the TUN adapter
        // can still be created instead of silently starting Xray alone with no TUN inbound.
        const ICoreBackend* backend = coreBackend(auxiliaryCoreType);
        if (backend == nullptr) {
            continue;
        }
        GeneratedConfig compat;
        compat.fileName = QStringLiteral("tun-singbox-compat.json");
        compat.root = backend->buildAuxiliaryTunClientRoot(config, AuxiliaryTunRouting::RelayToLocalProxy);
        if (compat.root.isEmpty()) {
            continue;
        }
        generated.auxiliary.append(compat);
    }

    return generated;
}

OperationResult ClientConfigWriter::validateServer(const Config& config, const VmessItem& server) const
{
    const CoreType runtimeCore = resolveSelectedCoreType(config, server, effectiveExistingCoreTypes());
    const QString transportSecurity = server.streamSecurity.trimmed();
    const bool realityTransport = ProtocolConfigMapper::isRealityTransport(transportSecurity);

    if (realityTransport) {
        if (server.publicKey.trimmed().isEmpty()) {
            return OperationResult::fail(QCoreApplication::translate("ClientConfigWriter", "Reality transport requires a public key."));
        }

        if (!ProtocolConfigMapper::isValidRealityShortId(server.shortId)) {
            return OperationResult::fail(
                QCoreApplication::translate("ClientConfigWriter", "Reality short ID must be a hexadecimal string with an even length up to 16 characters."));
        }
    }

    if (server.network.compare(QStringLiteral("xhttp"), Qt::CaseInsensitive) == 0
        && !server.extra.trimmed().isEmpty()) {
        if (!isValidJsonObjectText(server.extra)) {
            return OperationResult::fail(QCoreApplication::translate("ClientConfigWriter", "XHTTP extra must be a valid JSON object."));
        }
    }

    if (!isValidJsonObjectText(server.finalmask)) {
        return OperationResult::fail(QCoreApplication::translate("ClientConfigWriter", "Finalmask must be a valid JSON object."));
    }

    if (server.configType == ConfigType::Custom) {
        return OperationResult::ok();
    }

    const ICoreBackend* backend = coreBackend(runtimeCore);
    return backend != nullptr
        ? backend->validateServer(server)
        : OperationResult::fail(QCoreApplication::translate("ClientConfigWriter", "Unsupported core type: %1.").arg(coreTypeDisplayName(runtimeCore)));
}

OperationResult ClientConfigWriter::writeGeneratedConfig(const GeneratedConfig& generatedConfig, const QString& filePath) const
{
    const QJsonDocument document(generatedConfig.root);
    const JsonFile::WriteResult written = JsonFile::writeFileAtomically(
        filePath,
        document.toJson(QJsonDocument::Indented),
        QIODevice::Text);

    if (!written.ok) {
        switch (written.stage) {
        case JsonFile::WriteFailureStage::Open:
            return OperationResult::fail(QCoreApplication::translate("ClientConfigWriter", "Failed to open runtime config file for writing."));
        case JsonFile::WriteFailureStage::Write:
            return OperationResult::fail(QCoreApplication::translate("ClientConfigWriter", "Failed to write runtime config file."));
        case JsonFile::WriteFailureStage::Commit:
            return OperationResult::fail(QCoreApplication::translate("ClientConfigWriter", "Failed to commit runtime config file."));
        case JsonFile::WriteFailureStage::None:
            break;
        }
        return OperationResult::fail(QCoreApplication::translate("ClientConfigWriter", "Failed to write runtime config file."));
    }

    return OperationResult::ok(QCoreApplication::translate("ClientConfigWriter", "Runtime config generated: %1").arg(QDir::toNativeSeparators(filePath)));
}

QJsonObject ClientConfigWriter::buildRoot(
    const Config& config,
    const VmessItem& server,
    const std::optional<GroupPlan>& groupPlan,
    const std::optional<LoopbackControlEndpoint::Endpoint>& controlEndpoint,
    RenderOutcome* outcome) const
{
    if (outcome != nullptr) {
        *outcome = {};
    }
    const CoreType effectiveCore = resolveSelectedCoreType(config, server, effectiveExistingCoreTypes());
    const ICoreBackend* backend = coreBackend(effectiveCore);
    if (backend == nullptr) {
        return {};
    }
    // An invalid plan never reaches a backend: fixed mode is the one place
    // that decides what "no group" renders as. The same holds for an
    // invalid endpoint: it reads as "no control API", so the no-endpoint
    // rendering below stays byte-for-byte what it was.
    const std::optional<GroupPlan> effectiveGroupPlan =
        groupPlan.has_value() && groupPlan->isValid() ? groupPlan : std::nullopt;
    // Render without the endpoint first: whether the group survived the
    // backend's own member filtering is only known from the rendered
    // root, and that answer decides both the reported outcome and
    // whether the endpoint is worth embedding at all.
    QJsonObject root = effectiveGroupPlan.has_value()
        ? backend->buildClientRoot(config, server, effectiveGroupPlan)
        : backend->buildClientRoot(config, server);
    const bool groupRendered = effectiveGroupPlan.has_value() && !root.isEmpty()
        && rootRendersGroup(root, effectiveGroupPlan->resolvedGroupName());
    if (outcome != nullptr) {
        outcome->groupRendered = groupRendered;
    }
    // The endpoint is embedded only when something will poll it -- a
    // rendered group, or realtime traffic in fixed mode. Embedding it
    // otherwise would expose a control API nobody reads and let a lost
    // port race fail a core start for a display feature. Xray has no
    // Clash-compatible API to embed it in, so it never carries one.
    const bool endpointWarranted = controlEndpoint.has_value()
        && controlEndpoint->isValid() && !root.isEmpty()
        && effectiveCore != CoreType::Xray
        && (groupRendered || config.ui().showRealtimeTraffic);
    if (!endpointWarranted) {
        return root;
    }
    root = backend->buildClientRoot(config, server, effectiveGroupPlan, controlEndpoint);
    if (outcome != nullptr) {
        outcome->controlEndpointRendered = !root.isEmpty()
            && rootRendersControlEndpoint(root, *controlEndpoint);
    }
    return root;
}

QString ClientConfigWriter::resolveCustomConfigPath(const QString& address) const
{
    const QString trimmed = address.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }

    if (QFileInfo::exists(trimmed)) {
        return QFileInfo(trimmed).absoluteFilePath();
    }

    if (!customConfigDirectory_.trimmed().isEmpty()) {
        const QString managedPath = QDir(customConfigDirectory_).filePath(trimmed);
        if (QFileInfo::exists(managedPath)) {
            return QFileInfo(managedPath).absoluteFilePath();
        }
    }

    return trimmed;
}

