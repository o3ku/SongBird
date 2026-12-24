#include "ui/dialogs/NetworkCheckDialog.h"

#include <QClipboard>
#include <QDialogButtonBox>
#include <QGuiApplication>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QTextBrowser>
#include <QVBoxLayout>

#include "common/NetworkCheckText.h"
#include "ui/theme/AppTheme.h"

namespace {

enum Row {
    ProxyExitRow = 0,
    DirectRow = 1,
    UdpRow = 2,
    DnsRow = 3,
    RowCount = 4
};

QString orDash(const QString& value)
{
    return value.trimmed().isEmpty() ? QStringLiteral("-") : value.trimmed();
}

} // namespace

NetworkCheckDialog::NetworkCheckDialog(QWidget* parent)
    : QDialog(parent)
{
    setupUi();
    setRunning(QString());
}

void NetworkCheckDialog::setupUi()
{
    setObjectName(QStringLiteral("networkCheckDialog"));
    setWindowTitle(tr("Network Check"));
    setModal(false);
    resize(680, 520);

    auto* layout = new QVBoxLayout(this);

    statusLabel_ = new QLabel(this);
    statusLabel_->setObjectName(QStringLiteral("networkCheckStatusLabel"));
    statusLabel_->setWordWrap(true);
    layout->addWidget(statusLabel_);

    table_ = new QTableWidget(RowCount, 3, this);
    table_->setObjectName(QStringLiteral("networkCheckTable"));
    table_->setWordWrap(true);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setSelectionMode(QAbstractItemView::NoSelection);
    table_->verticalHeader()->setVisible(false);
    table_->horizontalHeader()->setStretchLastSection(true);
    table_->setHorizontalHeaderLabels({tr("Channel"), tr("Measured"), tr("Note")});
    table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    for (int row = 0; row < RowCount; ++row) {
        for (int column = 0; column < 3; ++column) {
            table_->setItem(row, column, new QTableWidgetItem(QString()));
        }
    }
    table_->item(ProxyExitRow, 0)->setText(tr("Proxy exit"));
    table_->item(DirectRow, 0)->setText(tr("Direct baseline"));
    table_->item(UdpRow, 0)->setText(tr("UDP exit"));
    table_->item(DnsRow, 0)->setText(tr("DNS declaration"));
    layout->addWidget(table_);

    findingsView_ = new QTextBrowser(this);
    findingsView_->setObjectName(QStringLiteral("networkCheckFindings"));
    findingsView_->setOpenExternalLinks(false);
    layout->addWidget(findingsView_, 1);

    auto* buttons = new QDialogButtonBox(this);
    runAgainButton_ = buttons->addButton(tr("Run again"), QDialogButtonBox::ActionRole);
    runAgainButton_->setObjectName(QStringLiteral("networkCheckRunAgainButton"));
    copyButton_ = buttons->addButton(tr("Copy report"), QDialogButtonBox::ActionRole);
    copyButton_->setObjectName(QStringLiteral("networkCheckCopyButton"));
    closeButton_ = buttons->addButton(tr("Close"), QDialogButtonBox::RejectRole);
    closeButton_->setObjectName(QStringLiteral("networkCheckCloseButton"));
    layout->addWidget(buttons);

    connect(runAgainButton_, &QPushButton::clicked, this, &NetworkCheckDialog::runAgainRequested);
    connect(copyButton_, &QPushButton::clicked, this, [this]() { copyReport(); });
    connect(closeButton_, &QPushButton::clicked, this, &QDialog::close);

    AppTheme::applyCompactFont({statusLabel_, table_, findingsView_, runAgainButton_, copyButton_, closeButton_});
}

void NetworkCheckDialog::setRunning(const QString& step)
{
    applyRunningState(step);
}

void NetworkCheckDialog::applyRunningState(const QString& step)
{
    const bool running = !step.isEmpty();
    runAgainButton_->setEnabled(!running);
    copyButton_->setEnabled(!running && report_.hasAnyAddress());
    if (running) {
        statusLabel_->setText(step);
        findingsView_->setPlainText(QString());
        return;
    }
    statusLabel_->setText(
        report_.hasAnyAddress()
            ? tr("Finished. Compare the three addresses below; findings list what they imply.")
            : tr("Not run yet."));
}

void NetworkCheckDialog::setReport(const NetworkCheckReport& report)
{
    report_ = report;
    applyRunningState(QString());

    table_->item(ProxyExitRow, 1)->setText(orDash(report.proxyExitIp));
    table_->item(ProxyExitRow, 2)->setText(
        report.proxyExitError.isEmpty()
            ? tr("%1 edge").arg(orDash(report.proxyExitColo))
            : report.proxyExitError);

    table_->item(DirectRow, 1)->setText(orDash(report.directIp));
    table_->item(DirectRow, 2)->setText(
        report.directError.isEmpty() ? tr("This machine, no proxy") : report.directError);

    table_->item(UdpRow, 1)->setText(orDash(report.udpMappedIp));
    table_->item(UdpRow, 2)->setText(
        report.udpError.isEmpty()
            ? tr("%1, %2 ms").arg(orDash(report.udpEndpoint)).arg(report.udpLatencyMs)
            : report.udpError);

    table_->item(DnsRow, 1)->setText(orDash(report.dnsEcs));
    table_->item(DnsRow, 2)->setText(
        report.dnsError.isEmpty()
            ? tr("Resolver %1").arg(orDash(report.dnsResolvedIp))
            : report.dnsError);

    QStringList lines;
    for (const NetworkCheckFinding& finding : report.findings) {
        lines.append(QStringLiteral("%1 %2")
                         .arg(NetworkCheckText::severityMarker(finding.severity), finding.title));
        if (!finding.detail.isEmpty()) {
            lines.append(QStringLiteral("    %1").arg(finding.detail));
        }
        lines.append(QString());
    }
    // Plain text, no colours: the markers carry the severity, and every colour literal in this
    // program has to live in AppThemePalette.cpp.
    findingsView_->setPlainText(lines.join(QLatin1Char('\n')));
}

void NetworkCheckDialog::copyReport()
{
    if (QGuiApplication::clipboard() != nullptr) {
        QGuiApplication::clipboard()->setText(NetworkCheckText::buildPlainTextReport(report_));
    }
}
