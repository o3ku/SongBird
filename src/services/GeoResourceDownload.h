#pragma once

#include <QByteArray>
#include <QString>
#include <QUrl>

#include "common/OperationResult.h"
#include "services/GeoResourceUpdateService.h"

namespace GeoResourceDownload {

// Downloads `url` origin-first: GitHub is tried first and the mirrors only as a fallback,
// for release metadata and geo data alike, because neither has an anchor a mirror copy
// could be trusted against when the origin can answer (see ReleaseChecksum.h) -- a mirror
// that answered first could hand us a digest it chose itself. Reports which URL actually
// answered in `downloadedFrom` when given. `officialFirst` marks the release-metadata
// fetch: it is capped as metadata and exempt from the geo content floors, which a small
// JSON document would fail; it does not change the candidate order.
OperationResult downloadBytes(
    const QUrl& url,
    const QString& fileName,
    QByteArray* content,
    const GeoResourceUpdateService::DownloadHandler& downloadHandler,
    const GeoResourceUpdateService::ProgressHandler& progressHandler,
    bool officialFirst = false,
    QUrl* downloadedFrom = nullptr);

} // namespace GeoResourceDownload
