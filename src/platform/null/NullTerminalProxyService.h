#pragma once

#include "platform/ITerminalProxyService.h"

// Stand-in for platforms whose environment SongBird does not write.
// enable() reports failure rather than claiming variables were set;
// capture() is invalid so no caller tries to restore it.
class NullTerminalProxyService : public ITerminalProxyService {
public:
    bool enable(const QString& proxyUrl, const QString& noProxy) const override
    {
        Q_UNUSED(proxyUrl);
        Q_UNUSED(noProxy);
        return false;
    }

    bool disable() const override { return true; }

    bool isEnabledFor(const QString& proxyUrl) const override
    {
        Q_UNUSED(proxyUrl);
        return false;
    }

    TerminalProxySnapshot capture() const override { return TerminalProxySnapshot{}; }

    bool restore(const TerminalProxySnapshot& snapshot) const override
    {
        Q_UNUSED(snapshot);
        return true;
    }
};
