#pragma once

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QList>
#include <QString>
#include <QStringList>

#include <algorithm>

#include "runtime/core/CoreDescriptor.h"
#include "runtime/core/CoreDescriptorRegistry.h"

inline QList<CoreDescriptor> coreDescriptors()
{
    QList<CoreDescriptor> descriptors = registeredCoreDescriptors();
    std::sort(
        descriptors.begin(),
        descriptors.end(),
        [](const CoreDescriptor& left, const CoreDescriptor& right) {
            return static_cast<int>(left.type) < static_cast<int>(right.type);
        });
    return descriptors;
}

inline const CoreDescriptor* coreDescriptor(CoreType coreType)
{
    const CoreType runtimeCoreType = resolveRuntimeCoreType(coreType);
    static const QList<CoreDescriptor> descriptors = coreDescriptors();
    for (const CoreDescriptor& descriptor : descriptors) {
        if (descriptor.type == runtimeCoreType) {
            return &descriptor;
        }
    }
    return nullptr;
}

inline QList<CoreType> catalogCoreTypes()
{
    const QList<CoreDescriptor> descriptors = coreDescriptors();
    QList<CoreType> coreTypes;
    coreTypes.reserve(descriptors.size());
    for (const CoreDescriptor& descriptor : descriptors) {
        coreTypes.append(descriptor.type);
    }
    return coreTypes;
}

inline QStringList catalogCoreExecutableNames(CoreType coreType)
{
    const CoreDescriptor* descriptor = coreDescriptor(coreType);
    return descriptor != nullptr ? descriptor->executableNames : QStringList{};
}

inline QString catalogCoreDisplayName(CoreType coreType)
{
    const CoreDescriptor* descriptor = coreDescriptor(coreType);
    return descriptor != nullptr ? descriptor->displayName : QStringLiteral("Unknown");
}

inline QList<CoreType> sortedCatalogCoreTypes()
{
    QList<CoreDescriptor> descriptors = coreDescriptors();
    std::sort(
        descriptors.begin(),
        descriptors.end(),
        [](const CoreDescriptor& left, const CoreDescriptor& right) {
            return left.protocolPriority < right.protocolPriority;
        });

    QList<CoreType> coreTypes;
    coreTypes.reserve(descriptors.size());
    for (const CoreDescriptor& descriptor : descriptors) {
        coreTypes.append(descriptor.type);
    }
    return coreTypes;
}

inline CoreType catalogCoreTypeForExecutableName(const QString& fileName)
{
    const QString normalizedFileName = QFileInfo(fileName).fileName().toLower();
    for (const CoreDescriptor& descriptor : coreDescriptors()) {
        for (const QString& executableName : descriptor.executableNames) {
            const QString normalizedExecutableName = QFileInfo(executableName).fileName().toLower();
            if (normalizedFileName == normalizedExecutableName
                || normalizedFileName.contains(normalizedExecutableName.section(QChar('.'), 0, 0))) {
                return descriptor.type;
            }
        }
    }
    return CoreType::Unknown;
}

inline QList<CoreType> catalogAuxiliaryTunCoreTypes(CoreType coreType)
{
    const CoreDescriptor* descriptor = coreDescriptor(coreType);
    return descriptor != nullptr ? descriptor->auxiliaryTunCoreTypes : QList<CoreType>{};
}

inline QList<CoreGeoFileRequirement> catalogCoreGeoFileRequirements(CoreType coreType)
{
    const CoreDescriptor* descriptor = coreDescriptor(coreType);
    return descriptor != nullptr ? descriptor->geoFileRequirements : QList<CoreGeoFileRequirement>{};
}

inline bool catalogCoreNeedsGeoFiles(CoreType coreType)
{
    return !catalogCoreGeoFileRequirements(coreType).isEmpty();
}

inline QString catalogCoreDataDirectoryName(CoreType coreType)
{
    const CoreDescriptor* descriptor = coreDescriptor(coreType);
    return descriptor != nullptr ? descriptor->dataDirectoryName : QString();
}

// Absolute path of the core's own data directory, or empty when it declares none -- in which case
// the core reads its data from the directory it runs in. The application directory is a parameter
// rather than read from QCoreApplication so the resolution stays testable against a temp dir.
inline QString catalogCoreDataDirectory(CoreType coreType, const QString& applicationDirectory)
{
    const QString dataDirectoryName = catalogCoreDataDirectoryName(coreType).trimmed();
    return dataDirectoryName.isEmpty()
        ? QString()
        : QDir(applicationDirectory).filePath(dataDirectoryName);
}

// The same directory, per instance. A core home (mihomo's `-d`) holds more
// than the geodata seeded into it: the core's own cache and log live there
// too, so two --config instances sharing <exe>/mihomo overwrote each
// other's cache and interleaved one log. The default instance keeps
// <exe>/<name> byte for byte; a non-default instance gets
// <runtimeDirectory>/<name> inside its own runtime subdirectory. Empty
// when the core declares no data directory, and -- for a non-default
// instance -- when no runtime directory could be named, so callers fail
// closed instead of silently sharing the default instance's home. Every
// place that has to agree on the path (the backend's `-d`, the geo
// validator/seeder) resolves through here, with the directories as
// parameters so the resolution stays testable against temp dirs.
inline QString catalogCoreDataDirectoryForInstance(
    CoreType coreType,
    const QString& applicationDirectory,
    const QString& runtimeDirectory,
    const QString& instanceKey)
{
    const QString dataDirectoryName = catalogCoreDataDirectoryName(coreType).trimmed();
    if (dataDirectoryName.isEmpty()) {
        return {};
    }
    if (instanceKey.trimmed().isEmpty()) {
        return QDir(applicationDirectory).filePath(dataDirectoryName);
    }
    if (runtimeDirectory.trimmed().isEmpty()) {
        return {};
    }
    return QDir(runtimeDirectory).filePath(dataDirectoryName);
}

// catalogCoreDataDirectoryForInstance(), plus the preparation a
// non-default instance's home needs before the core (or its preflight, or
// the geo validator) looks inside: the directory is created and the geo
// databases the descriptor requires are copied in from the default
// instance's home beside the executable, where they were seeded or
// downloaded. Only a missing, empty or older copy is replaced, so a
// database this instance downloaded for itself is not clobbered by a stale
// seed, and a refreshed seed still propagates. Nothing else is copied --
// the cache and log in the seed home are the default instance's runtime
// state, which is the sharing this isolation ends. A failed copy is not
// fatal: the validator then reports the file missing and the existing
// download path fetches it into this directory, exactly as a first launch
// with no seed would. The default instance is returned untouched: its
// home, its seeding and its download flow are what they have always been.
inline QString ensureCatalogCoreDataDirectoryForInstance(
    CoreType coreType,
    const QString& applicationDirectory,
    const QString& runtimeDirectory,
    const QString& instanceKey)
{
    const QString dataDirectory = catalogCoreDataDirectoryForInstance(
        coreType, applicationDirectory, runtimeDirectory, instanceKey);
    if (dataDirectory.trimmed().isEmpty() || instanceKey.trimmed().isEmpty()) {
        return dataDirectory;
    }
    if (!QDir().mkpath(dataDirectory)) {
        return dataDirectory;
    }

    const QString seedDirectory =
        catalogCoreDataDirectory(coreType, applicationDirectory);
    if (seedDirectory.trimmed().isEmpty()
        || QDir::cleanPath(seedDirectory).compare(
               QDir::cleanPath(dataDirectory), Qt::CaseInsensitive)
            == 0) {
        return dataDirectory;
    }
    for (const CoreGeoFileRequirement& requirement :
         catalogCoreGeoFileRequirements(coreType)) {
        const QString fileName = requirement.fileName.trimmed();
        if (fileName.isEmpty() || fileName.contains(QChar('/'))
            || fileName.contains(QChar('\\'))) {
            continue;
        }
        const QFileInfo seedInfo(QDir(seedDirectory).filePath(fileName));
        if (!seedInfo.exists() || !seedInfo.isFile() || seedInfo.size() <= 0) {
            continue;
        }
        const QString targetPath = QDir(dataDirectory).filePath(fileName);
        const QFileInfo targetInfo(targetPath);
        if (targetInfo.exists() && targetInfo.isFile() && targetInfo.size() > 0
            && targetInfo.lastModified() >= seedInfo.lastModified()) {
            continue;
        }
        // Copy beside the target and rename over it, so a core starting
        // concurrently never reads a half-copied database. Best effort
        // throughout: any failure leaves the download path to fill the gap.
        const QString stagingPath = QStringLiteral("%1.copy-%2")
                                        .arg(targetPath)
                                        .arg(QCoreApplication::applicationPid());
        QFile::remove(stagingPath);
        if (!QFile::copy(seedInfo.absoluteFilePath(), stagingPath)) {
            QFile::remove(stagingPath);
            continue;
        }
        QFile::remove(targetPath);
        if (!QFile::rename(stagingPath, targetPath)) {
            QFile::remove(stagingPath);
        }
    }
    return dataDirectory;
}
