#pragma once

#include <QObject>

class QAbstractNativeEventFilter;

// Watches for the WM_SETTINGCHANGE broadcast Windows sends when the Internet
// Settings change, so a system proxy turned off outside the app is noticed
// promptly instead of only at the next coincidental status sync.
//
// Windows-only: the other platforms have no such broadcast, and the app keeps
// its current event-driven sync there. Mirrors WindowsThemePreferenceService,
// which watches the same broadcast for a different lParam value.
class WindowsSystemProxyChangeWatcher : public QObject {
    Q_OBJECT

public:
    explicit WindowsSystemProxyChangeWatcher(QObject* parent = nullptr);
    ~WindowsSystemProxyChangeWatcher() override;

    // Installs the native event filter. Returns false when it could not be
    // installed; safe to call more than once.
    bool startWatching();

signals:
    // Emitted on the GUI thread after the Internet Settings changed. The
    // receiver re-reads the live proxy state; nothing is re-applied here, so a
    // deliberate manual change is never fought.
    void systemProxyChanged();

private:
    class NativeFilter;
    NativeFilter* nativeFilter_ = nullptr;
};
