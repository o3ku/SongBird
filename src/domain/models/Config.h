#pragma once

#include <optional>

#include <QList>
#include <QMap>
#include <QString>

#include "common/SystemProxySnapshot.h"
#include "common/TerminalProxySnapshot.h"
#include "domain/models/CoreTypeItem.h"
#include "domain/models/RoutingItem.h"
#include "domain/models/SubItem.h"
#include "domain/models/TunModeItem.h"
#include "domain/models/VmessItem.h"

// Backup rotation bounds, shared by the settings spin box, the state
// reader's clamp and ConfigBackupService's pruning.
inline constexpr int kMinAutoBackupCount = 1;
inline constexpr int kMaxAutoBackupCount = 50;
inline constexpr int kDefaultAutoBackupCount = 10;
inline int clampedAutoBackupCount(int count)
{
    return count < kMinAutoBackupCount ? kMinAutoBackupCount
        : count > kMaxAutoBackupCount ? kMaxAutoBackupCount
                                      : count;
}

struct DefaultsConfigState {
    QString speedPingTestUrl;
    QString defIeProxyExceptions;
};

struct DnsConfigState {
    // Declared on purpose, and not redundant. Without it this type is an aggregate, and MSVC 19.29
    // compiling the Debug test trees (/Od /Ob0 /RTC1) mis-initialises the three resolver defaults
    // when the object is built from an empty brace list: `DnsConfigState{}` reports remoteDns with
    // directDns's value and bootstrapDns with remoteDns's value, while `DnsConfigState()` and a
    // plain declaration are both correct. Declaring the constructor moves the brace spelling off
    // the aggregate-initialisation path, so all three spellings agree.
    // Guarded by loadMissingFileBuildsDefaultSongBirdConfig in tests/JsonConfigRepositoryTests.cpp.
    DnsConfigState() = default;
    bool enableFragment = false;
    bool enableCacheFile4Sbox = true;
    QString defaultFingerprint;
    QString defaultUserAgent;
    // IP form rather than the dns.alidns.com hostname, for the same reason remoteDns uses
    // one: DnsHosts::predefined() holds a hard-coded snapshot of what AliDNS answers with today,
    // and a hostname default would silently depend on that table staying current. AliDNS
    // publishes IP:223.5.5.5 in the certificate SAN, so the encrypted form still validates.
    QString directDns = QStringLiteral("https://223.5.5.5/dns-query");
    // IP form, not the cloudflare-dns.com hostname: a hostname-addressed resolver can only be
    // reached after its own name is resolved, which the generator covers with a hard-coded hosts
    // snapshot (DnsHosts::predefined()). Those snapshot addresses are what Cloudflare happens to
    // answer with today, so a hostname default would silently depend on a stale table -- and it
    // would fail as a DNS timeout, not as an error naming the cause. The certificate carries
    // IP:1.1.1.1 as a SAN, so TLS validation still succeeds.
    QString remoteDns = QStringLiteral("https://1.1.1.1/dns-query");
    // Plain 223.5.5.5 was sent as cleartext UDP 53, which is observable and spoofable on the
    // networks this default is meant for. AliDNS publishes IP:223.5.5.5 in the certificate SAN,
    // so the encrypted form validates against the address itself.
    QString bootstrapDns = QStringLiteral("https://223.5.5.5/dns-query");    // Resolves the proxy node's own hostname, which has to happen before the node can be dialled
    // and therefore can never go through it. Empty keeps the historical behaviour of letting the
    // direct DNS answer that lookup through route.default_domain_resolver.
    QString proxyServerDns;
    bool fakeIp = false;
    // Only read while fakeIp is on (see SingBoxDnsConfigBuilder); defaulting it to true made the
    // stored value disagree with the behaviour, since a default install never enables FakeIP.
    bool globalFakeIp = false;
    bool serveStale = false;
    bool parallelQuery = false;
    QString directExpectedIps;
    bool useSystemHosts = false;
    bool addCommonHosts = true;
    bool blockBindingQuery = true;
    QString domainStrategyForFreedom;
    QString domainStrategyForProxy;
    QString dnsHosts;
    // Off by default for new configurations: skipping certificate verification lets any
    // on-path attacker impersonate the node, and newer Xray rejects allowInsecure outright.
    // An expired or hostname-mismatched certificate is common on the free and self-hosted
    // nodes this app is pointed at, so the setting exists -- but silently accepting any
    // certificate must be a deliberate choice, not the behaviour a fresh install ships
    // with. Configurations written before schema 8 keep the old on-by-default behaviour
    // through the migration in JsonConfigRootSerialization, so existing setups are
    // unaffected; nodes with expired or self-signed certificates can still opt in per
    // node or here.
    bool defaultAllowInsecure = false;
};

struct UiConfigState {
    UiConfigState& ui() { return *this; }
    const UiConfigState& ui() const { return *this; }

    bool showMainOnStartup = true;
    bool autoRunEnabled = false;
    QString languageCode;
    QString themeName = QStringLiteral("Light");
    int mainLocationX = 0;
    int mainLocationY = 0;
    int mainSizeWidth = 0;
    int mainSizeHeight = 0;
    // Maximized at exit, restored maximized at launch; the size/position
    // above keep the normal (unmaximized) bounds so un-maximizing returns
    // to the window the user left, not to a full-screen-sized rectangle.
    bool mainMaximized = false;
    QMap<QString, int> mainColumnWidths;
    int mainServerSortColumn = -1;
    int mainServerSortOrder = 0;
    QString mainSelectedSubId;
    // The location-grouping toggle on the subscription tab bar: when true the tab bar shows
    // location items (Favorite / US / SG / TW(HK+TW) / JP / KR / GB / DE / RU / AU / Other) and the
    // selected item is mainSelectedLocationId. Persisted in the .state.json so the grouping mode
    // survives a restart. Subscription view keeps using mainSelectedSubId; the two selections are
    // independent and only one of them is meaningful at a time.
    bool mainGroupByLocation = false;
    QString mainSelectedLocationId;
    // The checkable "auto switch" action in a location item's context menu: when set and the
    // active node fails for good (the session reports failed, meaning the crash-restart path
    // could not bring it back), the composition root restarts the proxy on the next node in the
    // same location group. Session-wide preference, persisted with the rest of the ui state.
    bool autoSwitchInGroup = false;
    // Group activation target: when non-empty at session start, the primary outbound becomes
    // the core's native latency-based auto-select group over this location group's members
    // (currentIndexId keeps the anchor node for display and single-node fallback). Persisted
    // in the .state.json so a restart restores the group session; cleared whenever the user
    // activates a single node.
    QString activeLocationGroupId;
    QString settingsRoutingRuleTabKey;
    int mainServerLogSplitPercent = 60;
    int mainServerQrSplitPercent = 78;
    bool mainQrPreviewVisible = false;
    // The Information (log) panel starts hidden; the status-bar entry toggles
    // it, and the choice persists so a user who keeps it open keeps it open.
    bool mainLogPanelVisible = false;
    // 0 = Information (log), 1 = Connections.
    int mainDiagnosticsTab = 0;
    bool mainProxyEnabled = false;
    // Write HTTP_PROXY/HTTPS_PROXY/ALL_PROXY for terminal tools while a
    // session is proxying. Off by default: it changes the user's
    // environment, so it is opt-in.
    bool terminalProxyEnabled = false;
    // Show live up/down rates and the connection count in the status bar,
    // read from the core's local control API (sing-box clash_api / mihomo
    // external-controller). Off by default, and the generated core config
    // only gains that API -- a loopback listener with a random secret --
    // while this is on, so opting out leaves no extra port open. Xray has
    // no equivalent API, so the readout simply never appears for it.
    bool showRealtimeTraffic = false;
    // Append the log panel's lines to a rotating file under the local data
    // directory (LogFileWriter: 7 files, 4 MiB each). On by default so a
    // failure report still has the lines after the process exits; turning
    // it off keeps logs in the panel only, nothing retained on disk
    // (issue #27).
    bool logToFileEnabled = true;
    // Back up the configuration at startup (ConfigBackupCoordinator, rotating
    // copies under backups/ beside the config). On by default; turning it off
    // only skips the startup backup -- "Back Up Now" in Settings and the
    // pre-restore backup still run (issue #27).
    bool autoBackupConfig = true;
    // How many rotating backups are kept; older ones are pruned on the next
    // backup after this is lowered. Only editable while autoBackupConfig is
    // on, but manual and pre-restore backups honour it too.
    int autoBackupCount = kDefaultAutoBackupCount;
    QString autoSelectionStrategy = QStringLiteral("lowestLatency");
    // One-shot flag for the startup prompt that offers to download a core when
    // none was found anywhere. Persisted so the offer is spent after the first
    // launch instead of returning on every start.
    bool coreSetupPromptShown = false;
    // One-shot for the failed UDP relay probe's tray notice. The prompt is global: every
    // activation of a node that cannot relay UDP would repeat it, and one explanation is enough.
    // The log line still records each session, and Help -> Network check stays available for a
    // fresh look. State-only: written to the .state.json companion, never to the primary config,
    // so copying a config to another machine starts that machine with the notice unspent.
    bool udpRelayNoticeShown = false;
    // A downloaded app update whose install script has been launched but whose outcome
    // this process has not seen yet: the version being installed and when the script was
    // launched (epoch milliseconds). Written just before quitting for the update and
    // consumed on the next start, which compares the running version and the install
    // log against it so a failed install is reported once instead of vanishing into
    // updates/update-songbird.log. Machine-local like the session keys: it never rides
    // a config backup to another machine.
    QString pendingAppUpdateVersion;
    qint64 pendingAppUpdateStartedAtMs = 0;
};

struct RootConfigState {
    DefaultsConfigState defaultsState;
    DnsConfigState dnsState;

    DefaultsConfigState& defaults() { return defaultsState; }
    const DefaultsConfigState& defaults() const { return defaultsState; }

    DnsConfigState& dns() { return dnsState; }
    const DnsConfigState& dns() const { return dnsState; }

    bool logEnabled = false;
    QString logLevel;
    QString currentIndexId;
    int localPort = 10808;
    int localHttpPort = 0;
    int localLocationProbePort = 0;
    bool udpEnabled = true;
    bool sniffingEnabled = true;
    bool routeOnly = false;
    bool allowLanConnection = false;
    QString inboundUser;
    QString inboundPassword;
    bool muxEnabled = false;
    QString mux4SboxProtocol = QStringLiteral("h2mux");
    int mux4SboxMaxConnections = 8;
    std::optional<bool> mux4SboxPadding;
    int sysProxyType = 0;
    bool ignoreGeoUpdateCore = false;
    // Advanced escape hatch: skip the startup outbound gate entirely and apply the system proxy
    // without probing. Off by default -- the gate is what stops a dead node from being reported as
    // active -- but a user who already knows their node works, or whose network blocks every
    // generate_204 host, needs a way past a false negative.
    bool skipOutboundCheck = false;
    QString systemProxyAdvancedProtocol;
    bool checkPreReleaseUpdate = false;
    // Scheduled subscription refresh (the Subscriptions settings tab's auto-update row): while
    // enabled, a low-frequency timer refreshes every enabled subscription whose last successful
    // update is older than the interval. A subscription never updated yet (lastUpdatedAtMs == 0)
    // counts as due, so enabling the feature baselines every subscription once.
    bool subscriptionAutoUpdateEnabled = false;
    int subscriptionAutoUpdateIntervalHours = 6;
    // Group activation's Clash API endpoint -- transient per-activation state, deliberately
    // never serialized: the session picks a free loopback port and a random secret at each
    // group start so the front end can poll which member the core's auto-select group is on.
    // Port 0 (or an empty secret) means "no endpoint" -- single-node runs stay unwired.
    int clashApiPort = 0;
    QString clashApiSecret;
};

struct CollectionConfigState {
    QList<VmessItem> servers;
    QList<SubItem> subscriptions;
    QString routingModeId = QStringLiteral("builtin:whitelist");
    QList<RoutingItem> customRoutingItems;
    QList<RoutingRule> routingCustomRules;
};

struct TunConfigState {
    TunModeItem tunModeItem;
};

struct PolicyConfigState {
    QList<CoreTypeItem> coreTypeItems;
};

struct Config : RootConfigState {
    UiConfigState uiState;
    CollectionConfigState collectionState;
    TunConfigState tunState;
    PolicyConfigState policyState;
    // What the system proxy looked like before this program first changed it.
    //
    // State-only data, written to the .state.json companion rather than the primary config:
    // it describes this machine's registry at one moment, not the user's preferences, and it
    // must not travel with a config file copied to another machine. Persisting it is what makes
    // a faithful restore possible after the process is killed -- an in-memory-only snapshot can
    // only recognise our own leftovers, never put the user's values back.
    //
    // A default-constructed value has `valid == false`, which means "nothing to restore".
    SystemProxySnapshot systemProxySnapshotState;
    // Same contract for the terminal-proxy environment variables.
    TerminalProxySnapshot terminalProxySnapshotState;

    RootConfigState& root() { return *this; }
    const RootConfigState& root() const { return *this; }

    DefaultsConfigState& defaults() { return root().defaults(); }
    const DefaultsConfigState& defaults() const { return root().defaults(); }

    DnsConfigState& dns() { return root().dns(); }
    const DnsConfigState& dns() const { return root().dns(); }

    UiConfigState& ui() { return uiState; }
    const UiConfigState& ui() const { return uiState; }

    CollectionConfigState& collection() { return collectionState; }
    const CollectionConfigState& collection() const { return collectionState; }

    TunConfigState& tun() { return tunState; }
    const TunConfigState& tun() const { return tunState; }

    PolicyConfigState& policy() { return policyState; }
    const PolicyConfigState& policy() const { return policyState; }

    SystemProxySnapshot& systemProxySnapshot() { return systemProxySnapshotState; }
    const SystemProxySnapshot& systemProxySnapshot() const { return systemProxySnapshotState; }

    TerminalProxySnapshot& terminalProxySnapshot() { return terminalProxySnapshotState; }
    const TerminalProxySnapshot& terminalProxySnapshot() const { return terminalProxySnapshotState; }
};
