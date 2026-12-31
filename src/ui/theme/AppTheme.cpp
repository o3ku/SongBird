#include "ui/theme/AppTheme.h"

#include <QApplication>
#include <QComboBox>
#include <QFile>
#include <QFont>
#include <QFontMetrics>
#include <QHash>
#include <QIcon>
#include <QIODevice>
#include <QLineEdit>
#include <QMetaObject>
#include <QPainter>
#include <QPixmap>
#include <QRegularExpression>
#include <QSizePolicy>
#include <QSpinBox>
#include <QStringView>
#include <QStyle>
#include <QSvgRenderer>
#include <QWidget>

#include "ui/theme/AppThemePalette.h"
#include "ui/theme/AppThemeStyle.h"
#include "ui/theme/ServerTableTheme.h"

using namespace AppThemeInternal;

namespace {

QHash<QString, QIcon>& themedIconCache()
{
    static QHash<QString, QIcon> cache;
    return cache;
}

// The shared tinted-SVG body behind themedSvgIcon/accentSvgIcon; defined below the wrappers so
// the public API reads first.
QIcon tintedSvgIcon(const QString& resourcePath, const QString& tintColor);

} // namespace

void AppTheme::applyApplicationTheme(QApplication& app)
{
    applyApplicationTheme(app, QString::fromLatin1(kThemeLight));
}

void AppTheme::applyApplicationTheme(QApplication& app, QStringView themeName)
{
    const QString normalizedThemeName = normalizeThemeName(themeName);
    setCurrentThemeName(normalizedThemeName);
    themedIconCache().clear();
    themedIconCache().squeeze();
    applyApplicationPalette(app, currentPalette());
    app.setStyleSheet(loadThemeStyleSheet(normalizedThemeName));
    polishThemedWidgets(app);
}

void AppTheme::polishThemedWidgets(QApplication& app)
{
    const auto tables = app.allWidgets();
    for (QWidget* widget : tables) {
        ServerTableTheme::applyIfStyled(widget);
        // The hook is opt-in: only the widgets that cache themed assets implement it --
        // MainWindow, and the tab button nested inside ServerWorkspaceWidget. The loop has
        // to offer it to every widget because there is no other way to reach an arbitrary
        // descendant, but the call has to be guarded. QMetaObject::invokeMethod resolves the
        // name at run time and prints
        //   QMetaObject::invokeMethod: No such method QScrollBar::refreshThemeAssets()
        // for every object that does not have it, which is over a hundred lines per theme
        // application and buries any real warning in captured output. The lookups are also
        // wasted work. Guarding with indexOfMethod skips the call instead of making it and
        // ignoring the failure, which is what actually silences the warning.
        if (widget->metaObject()->indexOfMethod("refreshThemeAssets()") >= 0) {
            QMetaObject::invokeMethod(widget, "refreshThemeAssets", Qt::DirectConnection);
        }
    }
}

qreal AppTheme::compactFontPointSizeF()
{
    // Read the application (system) font, not the widget's: a widget may
    // already carry the compact size, and re-deriving from it would compound
    // on every re-apply. A pixel-sized or absent system font has no point
    // size to scale from, so the 9pt design anchor stands in for it.
    // The anchor is a floor, not a target: Qt's Windows system font is
    // 8.25pt, and following it down shrank the whole UI below the 9pt the
    // stylesheet was designed (and previously hard-coded) at. A larger
    // system font (macOS, accessibility text sizes) still scales up.
    if (QApplication::instance() != nullptr) {
        const qreal systemPointSize = QApplication::font().pointSizeF();
        if (systemPointSize > 9.0) {
            return systemPointSize;
        }
    }
    return 9.0;
}

void AppTheme::applyCompactFont(QWidget* widget)
{
    if (widget == nullptr) {
        return;
    }

    QFont font = widget->font();
    font.setPointSizeF(compactFontPointSizeF());
    widget->setFont(font);
}

void AppTheme::applyCompactFont(const QList<QWidget*>& widgets)
{
    for (QWidget* widget : widgets) {
        applyCompactFont(widget);
    }
}

void AppTheme::refreshStyle(QWidget* widget)
{
    if (widget == nullptr) {
        return;
    }

    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
    widget->update();
}

void AppTheme::applyServerTableStyle(QTableView* tableView)
{
    ServerTableTheme::apply(tableView);
}

QString AppTheme::normalizeThemeName(QStringView themeName)
{
    const QString trimmed = themeName.toString().trimmed();
    if (trimmed.compare(QString::fromLatin1(kThemeDark), Qt::CaseInsensitive) == 0) {
        return QString::fromLatin1(kThemeDark);
    }
    return QString::fromLatin1(kThemeLight);
}

bool AppTheme::isSystemThemeName(QStringView themeName)
{
    const QString trimmed = themeName.toString().trimmed();
    if (trimmed.isEmpty()) {
        return false;
    }

    return trimmed.compare(QString::fromLatin1(kThemeSystem), Qt::CaseInsensitive) == 0
        || trimmed.compare(QStringLiteral("Follow"), Qt::CaseInsensitive) == 0
        || trimmed.compare(QStringLiteral("Auto"), Qt::CaseInsensitive) == 0;
}

QString AppTheme::resolveThemeName(
    QStringView themeName,
    QStringView systemPreferredThemeName,
    QStringView fallbackThemeName)
{
    if (!isSystemThemeName(themeName)) {
        return normalizeThemeName(themeName);
    }

    // The platform reported a concrete preference: honour it. An empty string
    // means "no preference available", and the fallback keeps the previous
    // default so a System selection on such a platform still starts.
    const QString preferred = systemPreferredThemeName.toString().trimmed();
    if (preferred.isEmpty()) {
        return normalizeThemeName(fallbackThemeName);
    }

    return normalizeThemeName(preferred);
}

QString AppTheme::lightThemeName()
{
    return QString::fromLatin1(kThemeLight);
}

QString AppTheme::darkThemeName()
{
    return QString::fromLatin1(kThemeDark);
}

QString AppTheme::systemThemeName()
{
    return QString::fromLatin1(kThemeSystem);
}

QString AppTheme::hoverBackgroundColor()
{
    return color(currentPalette().hover);
}

QString AppTheme::selectionBackgroundColor()
{
    return color(currentPalette().selection);
}

QString AppTheme::tableAlternateBaseColor()
{
    return color(currentPalette().surfaceSubtle);
}

QString AppTheme::tableAlternateBaseColor(QStringView themeName)
{
    return color(paletteForName(normalizeThemeName(themeName)).surfaceSubtle);
}

QString AppTheme::linkColor()
{
    return color(currentPalette().link);
}

QString AppTheme::mutedTextColor()
{
    return color(currentPalette().textMuted);
}

QString AppTheme::successColor()
{
    return color(currentPalette().success);
}

QString AppTheme::warningColor()
{
    return color(currentPalette().warning);
}

QString AppTheme::errorColor()
{
    return color(currentPalette().error);
}

QString AppTheme::attentionBorderColor()
{
    return color(currentPalette().warning);
}

QString AppTheme::accentSoftColor()
{
    return color(currentPalette().accentSoft);
}

QString AppTheme::navigationSelectedTextColor()
{
    return color(currentPalette().navigationSelectedText);
}

QIcon AppTheme::themedSvgIcon(const QString& resourcePath)
{
    return tintedSvgIcon(resourcePath, color(currentPalette().text));
}

QIcon AppTheme::accentSvgIcon(const QString& resourcePath)
{
    return tintedSvgIcon(resourcePath, color(currentPalette().accent));
}

namespace {

// Shared body of themedSvgIcon/accentSvgIcon: loads the SVG, swaps every currentColor for the
// caller's tint, normalizes the canvas to 24x24, and caches per (tint, path).
QIcon tintedSvgIcon(const QString& resourcePath, const QString& tintColor)
{
    const QString cacheKey = tintColor + QLatin1Char('|') + resourcePath;
    const auto cached = themedIconCache().constFind(cacheKey);
    if (cached != themedIconCache().constEnd()) {
        return cached.value();
    }

    QFile file(resourcePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QIcon(resourcePath);
    }

    QString svg = QString::fromUtf8(file.readAll());
    svg.replace(QStringLiteral("currentColor"), tintColor);
    svg.replace(QRegularExpression(QStringLiteral("\\swidth=\"1em\"")), QStringLiteral(" width=\"24\""));
    svg.replace(QRegularExpression(QStringLiteral("\\sheight=\"1em\"")), QStringLiteral(" height=\"24\""));
    svg.replace(QRegularExpression(QStringLiteral("<svg\\b(?![^>]*\\bwidth=)")),
                QStringLiteral("<svg width=\"24\""));
    svg.replace(QRegularExpression(QStringLiteral("<svg\\b(?![^>]*\\bheight=)")),
                QStringLiteral("<svg height=\"24\""));

    const QByteArray svgData = svg.toUtf8();
    QSvgRenderer renderer(svgData);
    if (!renderer.isValid()) {
        return QIcon(resourcePath);
    }

    QSize iconSize = renderer.defaultSize();
    if (!iconSize.isValid() || iconSize.isEmpty()) {
        iconSize = QSize(24, 24);
    }

    // Render the vector at several physical sizes instead of one 24px bitmap:
    // Qt picks the pixmap matching logical size x devicePixelRatio (16px at
    // 200% needs 32px, 20px at 125% needs 25px, 24px at 200% needs 48px), so
    // a single small pixmap would be upscaled and blurry on high-DPI screens.
    // Each size is rendered from the SVG itself, never bitmap-scaled.
    QIcon icon;
    constexpr int kIconRenderSizes[] = {16, 20, 24, 32, 40, 48, 64, 80, 96};
    for (const int renderSize : kIconRenderSizes) {
        const QSize pixmapSize = iconSize.scaled(renderSize, renderSize, Qt::KeepAspectRatio);
        if (pixmapSize.isEmpty()) {
            continue;
        }
        QPixmap pixmap(pixmapSize);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing, true);
        renderer.render(&painter, QRectF(QPointF(0, 0), QSizeF(pixmapSize)));
        painter.end();
        icon.addPixmap(pixmap);
    }
    if (icon.isNull()) {
        return QIcon(resourcePath);
    }
    themedIconCache().insert(cacheKey, icon);
    return icon;
}

} // namespace

QString AppTheme::iconColor(bool enabled)
{
    const ThemePalette& palette = currentPalette();
    return enabled ? color(palette.text) : color(palette.textSubtle);
}

int AppTheme::textControlMinimumWidth(
    const QWidget* widget,
    const QString& text,
    int minimumCharacters,
    int chromeWidth)
{
    if (widget == nullptr) {
        return 0;
    }

    const QFontMetrics metrics(widget->font());
    const int textWidth = metrics.horizontalAdvance(text);
    const int characterWidth = metrics.horizontalAdvance(QString(minimumCharacters, QLatin1Char('M')));
    return qMax(textWidth, characterWidth) + chromeWidth;
}

void AppTheme::configureContentSizedLineEdit(QLineEdit* edit, int minimumCharacters)
{
    if (edit == nullptr) {
        return;
    }

    edit->setMinimumWidth(textControlMinimumWidth(edit, edit->placeholderText(), minimumCharacters, 40));
    edit->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
}

namespace {

// The compact font the field will actually render in, whether or not
// applyCompactFont has run on it yet.
QFontMetrics compactMetrics(const QWidget* widget)
{
    QFont font = widget->font();
    font.setPointSizeF(AppTheme::compactFontPointSizeF());
    return QFontMetrics(font);
}

} // namespace

void AppTheme::capSpinBoxWidth(QSpinBox* spin)
{
    if (spin == nullptr) {
        return;
    }
    const QFontMetrics metrics = compactMetrics(spin);
    const QString widest = spin->prefix() + QString::number(spin->maximum()) + spin->suffix();
    // The special value text ("Auto (core default)") can be the widest
    // thing the field ever shows, wider than the maximum's digits.
    const int textWidth = qMax(
        metrics.horizontalAdvance(widest),
        metrics.horizontalAdvance(spin->specialValueText()));
    // Chrome: frame, padding and the up/down buttons.
    spin->setMaximumWidth(textWidth + 40);
    spin->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
}

void AppTheme::capComboBoxWidth(QComboBox* combo)
{
    if (combo == nullptr || combo->isEditable()) {
        return;
    }
    const QFontMetrics metrics = compactMetrics(combo);
    int widest = 0;
    for (int index = 0; index < combo->count(); ++index) {
        widest = qMax(widest, metrics.horizontalAdvance(combo->itemText(index)));
    }
    // Chrome: frame, padding and the drop-down arrow.
    combo->setMaximumWidth(widest + 40);
    combo->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
}
