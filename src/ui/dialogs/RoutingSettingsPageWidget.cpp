#include "ui/dialogs/RoutingSettingsPageWidget.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPalette>
#include <QPlainTextEdit>
#include <QVBoxLayout>

#include "ui/theme/AppTheme.h"

RoutingSettingsPageWidget::RoutingSettingsPageWidget(QWidget* parent)
    : QWidget(parent)
{
    setupUi();
}

void RoutingSettingsPageWidget::setupUi()
{
    auto* layout = new QVBoxLayout(this);

    auto* note = new QLabel(
        tr("Custom rules apply before the routing mode. One per line: domain, "
           "IP/CIDR, or a geosite:/geoip:/process: prefix."),
        this);
    note->setObjectName(QStringLiteral("routingCustomRulesNote"));
    note->setWordWrap(true);
    AppTheme::applyCompactFont(note);
    {
        QPalette notePalette = note->palette();
        notePalette.setColor(QPalette::WindowText, QColor(AppTheme::mutedTextColor()));
        note->setPalette(notePalette);
    }
    layout->addWidget(note);

    auto* columns = new QHBoxLayout();
    columns->setSpacing(12);

    struct Column {
        QString action;
        QString title;
        QString placeholder;
    };
    const QList<Column> columnDefs = {
        {QStringLiteral("proxy"), tr("Always Proxy"),
            QStringLiteral("example.com\ngeosite:openai\nprocess:Telegram.exe")},
        {QStringLiteral("direct"), tr("Always Direct"),
            QStringLiteral("intranet.local\n10.0.0.0/8\ngeoip:cn")},
        {QStringLiteral("block"), tr("Always Block"),
            QStringLiteral("ads.example.com\ngeosite:category-ads-all")},
    };
    for (const Column& column : columnDefs) {
        auto* columnWidget = new QWidget(this);
        auto* columnLayout = new QVBoxLayout(columnWidget);
        columnLayout->setContentsMargins(0, 0, 0, 0);
        columnLayout->setSpacing(4);

        auto* title = new QLabel(column.title, columnWidget);
        title->setObjectName(QStringLiteral("routingCustom%1Title").arg(column.action));
        AppTheme::applyCompactFont(title);
        QFont titleFont = title->font();
        titleFont.setBold(true);
        title->setFont(titleFont);
        columnLayout->addWidget(title);

        auto* editor = new QPlainTextEdit(columnWidget);
        editor->setObjectName(QStringLiteral("routingCustom%1Edit").arg(column.action));
        editor->setPlaceholderText(column.placeholder);
        editor->setTabChangesFocus(true);
        AppTheme::applyCompactFont(editor);
        columnLayout->addWidget(editor, 1);

        editorsByAction_.insert(column.action, editor);
        columns->addWidget(columnWidget, 1);
    }
    layout->addLayout(columns, 1);
}

void RoutingSettingsPageWidget::setConfig(const Config& config)
{
    const RoutingCustomRuleSupport::PartitionedRules partitioned =
        RoutingCustomRuleSupport::partitionEditableRules(config.collection().routingCustomRules);
    preservedCustomRules_ = partitioned.preservedRules;

    for (auto it = editorsByAction_.begin(); it != editorsByAction_.end(); ++it) {
        it.value()->setPlainText(
            partitioned.linesByAction.value(it.key()).join(QChar('\n')));
    }
}

QList<RoutingRule> RoutingSettingsPageWidget::routingCustomRules() const
{
    QMap<QString, QStringList> linesByAction;
    for (auto it = editorsByAction_.cbegin(); it != editorsByAction_.cend(); ++it) {
        linesByAction.insert(it.key(), it.value()->toPlainText().split(QChar('\n')));
    }
    return RoutingCustomRuleSupport::collectRules(preservedCustomRules_, linesByAction);
}

bool RoutingSettingsPageWidget::validate(QString* errorMessage)
{
    // Every line is accepted as written: an unrecognized entry is treated
    // as a domain, and the cores report a bad rule at apply time with the
    // rule named. Blocking the whole dialog over a typo here helped less
    // than it cost.
    Q_UNUSED(errorMessage);
    return true;
}
