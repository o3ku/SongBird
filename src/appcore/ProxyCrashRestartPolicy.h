#pragma once

#include <QProcess>
#include <QString>

class ProxyCrashRestartPolicy final
{
public:
    enum class Action {
        ScheduleRestart,
        DisableRestart,
        DisableAfterTunConflict
    };

    struct Decision {
        Action action = Action::ScheduleRestart;
        QString message;
        int delayMs = 0;
        bool auxiliary = false;
    };

    void resetTunConflictRetries();
    // A fresh start (the user's Start, a node switch, a restart after stop) earns the whole
    // budget back for both cores. The crash-restart timer's own continuation must not call
    // this: that loop is what the budget bounds. Until this existed the counts only went back
    // to zero when a run lasted past kStableRunThresholdMs, so a session that had spent its
    // budget and was restarted by hand came back with none, and its next single crash --
    // however early -- was the sixth "consecutive" one.
    void resetCrashRestartBudget();
    // An auxiliary recovery attempt that failed before the core could exit on
    // its own (adapter cleanup failed, the start call itself failed). It draws
    // on the same budget and backoff as an auxiliary crash, so the two failure
    // shapes cannot alternate their way past the limit.
    Decision decideAuxiliaryRecoveryFailure(const QString& reason);
    Decision decide(
        int exitCode,
        QProcess::ExitStatus exitStatus,
        bool auxiliary,
        bool runningOnWindows,
        bool tunEnabledAtCoreExit,
        bool tunAdapterConflictDetected,
        qint64 runDurationMs);

private:
    int crashCount(bool auxiliary) const;
    int& crashCount(bool auxiliary);

    int coreTunAdapterConflictRetryCount_ = 0;
    int coreCrashRestartCount_ = 0;
    int auxiliaryCrashRestartCount_ = 0;
};
