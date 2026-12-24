#pragma once

#include <optional>

#include <QString>

// The four terminal-proxy environment variables this app manages, with
// `std::optional` so "the variable was absent" is distinguishable from
// "the variable was present and empty" -- the same three-state contract as
// SystemProxySnapshot, for the same reason: restoring must put back what
// was there, not delete it.
struct TerminalProxySnapshot {
    std::optional<QString> httpProxy;
    std::optional<QString> httpsProxy;
    std::optional<QString> allProxy;
    std::optional<QString> noProxy;

    bool valid = false;
};
