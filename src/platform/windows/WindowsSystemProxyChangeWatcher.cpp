#include "platform/windows/WindowsSystemProxyChangeWatcher.h"

#include <QAbstractNativeEventFilter>
#include <QApplication>
#include <QString>

#include <windows.h>

// Watches the WM_SETTINGCHANGE broadcast. Windows sends it with lParam pointing
// at the string "Internet_Settings" when the Internet Options change -- that is
// what InternetSetOption's INTERNET_OPTION_SETTINGS_CHANGED + REFRESH pair and
// the inetcpl/Settings UI emit after writing ProxyEnable. Filtering on that
// string keeps the status sync from firing for every unrelated setting change.
// A broadcast with a null lParam names no area, so it is ignored rather than
// treated as a proxy change.
class WindowsSystemProxyChangeWatcher::NativeFilter final : public QAbstractNativeEventFilter {
public:
    explicit NativeFilter(WindowsSystemProxyChangeWatcher* owner)
        : owner_(owner)
    {
    }

    bool nativeEventFilter(const QByteArray& eventType, void* message, long* result) override
    {
        Q_UNUSED(eventType)
        Q_UNUSED(result)

        auto* msg = static_cast<MSG*>(message);
        if (msg == nullptr || msg->message != WM_SETTINGCHANGE || msg->lParam == 0) {
            return false;
        }

        const QString changedArea = QString::fromWCharArray(reinterpret_cast<const wchar_t*>(msg->lParam));
        if (changedArea.compare(QStringLiteral("Internet_Settings"), Qt::CaseInsensitive) != 0) {
            return false;
        }

        if (owner_ != nullptr) {
            emit owner_->systemProxyChanged();
        }

        return false;
    }

private:
    WindowsSystemProxyChangeWatcher* owner_ = nullptr;
};

WindowsSystemProxyChangeWatcher::WindowsSystemProxyChangeWatcher(QObject* parent)
    : QObject(parent)
{
}

WindowsSystemProxyChangeWatcher::~WindowsSystemProxyChangeWatcher()
{
    if (nativeFilter_ != nullptr && qApp != nullptr) {
        qApp->removeNativeEventFilter(nativeFilter_);
    }
    delete nativeFilter_;
}

bool WindowsSystemProxyChangeWatcher::startWatching()
{
    if (nativeFilter_ != nullptr || qApp == nullptr) {
        return nativeFilter_ != nullptr;
    }

    nativeFilter_ = new NativeFilter(this);
    qApp->installNativeEventFilter(nativeFilter_);
    return true;
}
