#pragma once

#include <functional>

#include <QString>

#include "ui/mainwindow/StatusBarSupport.h"

class QEvent;
class QObject;
class QStatusBar;
class QTimer;
class QWidget;

// The status bar is three segments and no more, sized for the window's usual
// ~800px: what is in effect (left, stretching, elided with a full tooltip),
// realtime traffic (only while the caller feeds it: the traffic switch or
// group mode), and an on-demand notice (task / warning / update / transient
// result) that hides when it has nothing to say, with a Cancel button
// attached to it only while a cancellable background task runs. The
// permanent Listening,
// Current and group-node segments are merged into the first one. In
// compact mode (<520px, down to the 360px floor) the traffic segment
// hides entirely, leaving effective state plus the on-demand notice,
// whose width cap tightens so neither segment starves the other.
class StatusBarController final {
public:
    enum class NoticeKind {
        Info,
        Success,
        Warning,
        Error,
    };

    struct Input {
        StatusBarSupport::EffectiveStatusInput effective;
        bool backgroundTaskRunning = false;
        bool backgroundTaskCancellable = false;
        QString backgroundTaskDescription;
        // Persistent warning (system-proxy undo, server warning, proxy
        // error): shown in the notice segment until a snapshot clears it.
        QString warningText;
        QString updateAvailableText;
        bool updateAvailable = false;
    };

    StatusBarController(
        QWidget* owner,
        QStatusBar* statusBar,
        std::function<void()> currentServerRequested,
        std::function<void()> updateDownloadRequested,
        std::function<void()> logRequested,
        std::function<void()> logToggleRequested,
        std::function<void()> backgroundTaskCancelRequested);

    void refresh(const Input& input);

    // Caller-formatted display text only; an empty string hides the segment.
    // Kept apart from refresh() so a status refresh never clears either one.
    // The core's pick is not its own segment any more: it feeds the
    // effective-status sentence.
    void setRealtimeTrafficText(const QString& text);
    void setCoreSelectedNodeText(const QString& text);

    // Short-lived result line ("Exported...", a failure's first line). It
    // outranks the task/update notice for a few seconds, then the segment
    // falls back to whatever persistent notice applies.
    void showTransientMessage(const QString& text, NoticeKind kind);

    // The Information entry at the bar's right end: checked while the log
    // panel shows, and marked while an error landed in the hidden panel.
    void setLogPanelState(bool visible, bool hasUnseenError);

    void refreshLabels(bool ownerVisible);
    void setCompactMode(bool compact);
    bool handleEvent(QObject* watched, QEvent* event);

private:
    void updateLabels();
    QString noticeText() const;
    QString noticeSemanticState() const;
    bool noticeOpensLog() const;

    QWidget* owner_ = nullptr;
    class QLabel* effectiveStatusLabel_ = nullptr;
    class QLabel* realtimeTrafficStatusLabel_ = nullptr;
    class QLabel* noticeStatusLabel_ = nullptr;
    class QToolButton* backgroundTaskCancelButton_ = nullptr;
    class QToolButton* logToggleButton_ = nullptr;
    QTimer* transientTimer_ = nullptr;
    std::function<void()> currentServerRequested_;
    std::function<void()> updateDownloadRequested_;
    std::function<void()> logRequested_;
    std::function<void()> logToggleRequested_;
    std::function<void()> backgroundTaskCancelRequested_;
    Input input_;
    QString realtimeTrafficText_;
    QString transientText_;
    NoticeKind transientKind_ = NoticeKind::Info;
    bool compactMode_ = false;
};
