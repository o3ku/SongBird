#pragma once

#include <QList>
#include <QMap>
#include <QPoint>
#include <QSize>
#include <QStringList>

class QHeaderView;
class QSplitter;

namespace WindowLayoutStateSupport {

constexpr int DefaultServerLogSplitPercent = 60;
constexpr int DefaultServerQrSplitPercent = 78;
constexpr int DefaultMainWindowWidth = 1000;
constexpr int DefaultMainWindowHeight = 640;
constexpr int ServerAliasColumn = 2;
constexpr int ServerResultColumn = 4;

QList<int> defaultServerColumnWidths();
QStringList serverColumnKeys();
QString manualServerColumnWidthsKey();
bool hasLegacyServerColumnWidths(const QMap<QString, int>& widths);
bool hasManualServerColumnWidths(const QMap<QString, int>& widths);
void restoreServerColumnWidths(QHeaderView* header, const QMap<QString, int>& widths);
QMap<QString, int> captureServerColumnWidths(const QHeaderView* header);
// Same capture from preferred (pre-fit) widths, so a responsive clamp for a
// narrow viewport is not persisted over the widths the user chose.
QMap<QString, int> captureServerColumnWidths(const QList<int>& preferredWidths);
int clampSplitPercent(int value, int fallback);
int captureSplitPercent(QSplitter* splitter, int fallback);
void applySplitPercent(QSplitter* splitter, int percent, int fallback);
QPoint clampWindowPosition(const QPoint& topLeft, const QSize& size);
// Size clamped to the available area of the screen the saved position
// belongs to (primary screen when it belongs to none), so a window sized
// on a large display does not restore mostly off a smaller one.
QSize clampWindowSize(const QPoint& topLeft, const QSize& size);

} // namespace WindowLayoutStateSupport
