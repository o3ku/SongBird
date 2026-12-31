#include "ui/dialogs/CustomServerDialog.h"

#include "common/DialogUtils.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QScreen>
#include <QShowEvent>
#include <QSpinBox>
#include <QVBoxLayout>

#include "runtime/ProtocolCoreCompat.h"
#include "ui/theme/AppTheme.h"

CustomServerDialog::CustomServerDialog(QWidget* parent)
    : QDialog(parent)
{
    setupUi();
}

void CustomServerDialog::showEvent(QShowEvent* event)
{
    QDialog::showEvent(event);
    clampToAvailableGeometry();
}

void CustomServerDialog::clampToAvailableGeometry()
{
    QScreen* screen = QGuiApplication::screenAt(frameGeometry().center());
    if (screen == nullptr) {
        screen = QGuiApplication::primaryScreen();
    }
    if (screen == nullptr) {
        return;
    }
    const QRect available = screen->availableGeometry();
    const QSize frameExtra = frameGeometry().size() - size();
    const int targetWidth = qMin(width(),
        qMax(available.width() - frameExtra.width(), minimumWidth()));
    const int targetHeight = qMin(height(),
        qMax(available.height() - frameExtra.height(), minimumHeight()));
    if (targetWidth != this->width() || targetHeight != this->height()) {
        resize(targetWidth, targetHeight);
    }
    QRect frame = frameGeometry();
    frame.moveLeft(qBound(available.left(), frame.left(),
        qMax(available.left(), available.right() - frame.width() + 1)));
    frame.moveTop(qBound(available.top(), frame.top(),
        qMax(available.top(), available.bottom() - frame.height() + 1)));
    move(frame.topLeft());
}

void CustomServerDialog::setServer(const VmessItem& server, const QString& resolvedPath)
{
    remarksEdit_->setText(server.remarks);
    filePathEdit_->setText(resolvedPath.trimmed().isEmpty() ? server.address : resolvedPath);
    setCoreType(server.coreType);
    preSocksPortSpin_->setValue(server.preSocksPort);
}

VmessItem CustomServerDialog::server() const
{
    VmessItem item;
    item.configType = ConfigType::Custom;
    item.coreType = static_cast<CoreType>(coreCombo_->currentData().toInt());
    item.remarks = remarksEdit_->text().trimmed();
    item.address = filePathEdit_->text().trimmed();
    item.preSocksPort = preSocksPortSpin_->value();
    return item;
}

void CustomServerDialog::setCoreType(CoreType type)
{
    const int index = coreCombo_->findData(static_cast<int>(type));
    coreCombo_->setCurrentIndex(index >= 0 ? index : 0);
}

void CustomServerDialog::setupUi()
{
    setWindowTitle(tr("Custom Server"));
    resize(560, 220);
    setMinimumWidth(340);

    remarksEdit_ = new QLineEdit(this);

    filePathEdit_ = new QLineEdit(this);
    filePathEdit_->setPlaceholderText(tr("Select a custom config file"));
    browseButton_ = new QPushButton(tr("Browse"), this);

    auto* fileRowWidget = new QWidget(this);
    auto* fileRowLayout = new QHBoxLayout(fileRowWidget);
    fileRowLayout->setContentsMargins(0, 0, 0, 0);
    fileRowLayout->addWidget(filePathEdit_, 1);
    fileRowLayout->addWidget(browseButton_);

    coreCombo_ = new QComboBox(this);
    QList<CoreType> cores = prioritizedCoreTypesForProtocol(ConfigType::Custom);
    if (cores.isEmpty()) {
        cores = orderedCoreTypes();
    }
    for (const CoreType core : cores) {
        coreCombo_->addItem(coreTypeDisplayName(core), static_cast<int>(core));
    }

    preSocksPortSpin_ = new QSpinBox(this);
    preSocksPortSpin_->setRange(0, 65535);
    preSocksPortSpin_->setSpecialValueText(tr("Disabled"));
    AppTheme::capComboBoxWidth(coreCombo_);
    AppTheme::capSpinBoxWidth(preSocksPortSpin_);

    buttonBox_ = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    DialogUtils::localizeStandardDialogButtonBox(buttonBox_);

    auto* formLayout = new QFormLayout();
    formLayout->setRowWrapPolicy(QFormLayout::WrapLongRows);
    formLayout->addRow(tr("Remarks"), remarksEdit_);
    formLayout->addRow(tr("Config File"), fileRowWidget);
    formLayout->addRow(tr("Core"), coreCombo_);
    formLayout->addRow(tr("Pre-Socks Port"), preSocksPortSpin_);

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->addLayout(formLayout);
    rootLayout->addWidget(buttonBox_);

    connect(browseButton_, &QPushButton::clicked, this, [this]() {
        const QString filePath = DialogUtils::getOpenFileName(
            this,
            tr("Select Custom Config"),
            filePathEdit_->text().trimmed(),
            QStringLiteral("Config Files (*.json *.yaml *.yml);;All Files (*.*)"));
        if (!filePath.trimmed().isEmpty()) {
            filePathEdit_->setText(filePath);
        }
    });
    connect(buttonBox_, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttonBox_, &QDialogButtonBox::rejected, this, &QDialog::reject);
}
