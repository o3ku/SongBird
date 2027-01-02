#pragma once

// Shared network timeouts for the update/subscription services so polling,
// metadata fetch, and large download budgets stay consistent across services.
namespace ServiceTimeouts {

// Metadata / subscription content fetches: short network round trips.
constexpr int kDefaultNetworkTimeoutMs = 30000;
// Large installer/archive downloads (app update, core update packages).
constexpr int kLargeDownloadTimeoutMs = 180000;
// How long a download may go without its first byte before the source is given up as
// unreachable. Distinct from the large-download budget on purpose: that budget (180 s) is for
// the transfer, and on a network that drops packets to the origin rather than refusing them,
// waiting it out per file meant a first activation spent 18 x 180 s on the official rule-set
// source before the mirrors were tried. Once bytes arrive this timer is cancelled and the
// full budget applies.
constexpr int kGeoFirstByteTimeoutMs = 10000;
// Polling cadence for cancellation checks inside network wait loops.
constexpr int kCancellationPollIntervalMs = 100;

} // namespace ServiceTimeouts
