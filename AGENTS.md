# Repository Guidelines

## Language

Filenames, code, comments, and commit messages are English only.

## Project Structure & Module Organization

`src/`: `app/` SongBird composition root; `appcore/` services shared by the app and the tests; `backends/` per-core config fragments; `common/` helpers; `domain/models/` config data types; `services/` business logic; `runtime/` core process and config writers; `subscription/` parsers; `ui/` dialogs/models/tray/main window; `persistence/` JSON storage; `platform/windows/` Windows integration. `tests/` mirrors these; `build/` is generated — never edit by hand.

- Layering (enforced by `scripts/check-backend-boundaries.ps1`): `common/` includable anywhere; `backends/` must not include `app/ appcore/ ui/ services/ platform/` (may include `runtime/`); `app/ appcore/ ui/ services/ runtime/` must not include `backends/`; a directory with `main.cpp` (`app/`) is a top of the order — nothing below may include it.
- Shared sources register once in `SONGBIRD_SHARED_SOURCES` (`src/CMakeLists.txt`); app-only sources go in `SONGBIRD_SOURCES`.
- Keep pure, I/O-free helpers in their own header so they unit-test without a config file or process.
- `AppBootstrap::run()` stays short: `wire*` phases + named steps on `StartupSequencer`. New startup work = a named method registered as a step; new objects/connects go in the matching `app/AppBootstrap*Wiring.cpp` (`songbird` target only).
- `AppBootstrapObjects.h` member order is load-bearing: borrowed members before borrowers, new members appended at the end (double free otherwise).
- Off-GUI-thread continuations post to `this` or test a lifetime token — never a raw QObject pointer (`scripts/check-async-owners.ps1`).
- Colors only in `src/ui/theme/AppThemePalette.cpp` (`scripts/check-hardcoded-colors.ps1`).
- New guard rules get mutation cases in both `scripts/selftest-guards.ps1` and `scripts/python/selftest_guards.py`.

A shared `appcore/` class must not grow a seam that exists for one host only. The history is ProxySession: a second front end (SongBirdAuto, since removed) once needed `undoManagedSystemProxyAfterAbortedStartup`, `setAvailabilityCheck`'s opt-out, `CoreSwitchConfirmation`'s headless mode and `StartRequest::skipTunCleanup`, each bolted on as a separate method or flag rather than part of a declared boundary; the shared layer quietly grew host-specific surface. The rule going forward: a variation a host needs goes through the declared boundary structure for that class (for the session that is `ProxySession::Dependencies`, the injected callbacks, or `ProxyHealthWatchdog::SessionStrings`), carries a comment naming the host it serves and what the default is, and must not be a bare second overload/flag next to the general one. If the seam cannot be expressed that way, that is the signal the shared class wants a shell above it, not another switch inside it. `appcore/ProxySessionHost.h` records the current boundary inventory.

`src/app/` keeps its decomposition discipline: short `run()`, one `*Wiring.cpp` per phase, small coordinators, `StartupSequencer`. The layering checks stop at "a front end is a top of the dependency order"; they do not prevent the composition root from growing a god class. A class that accumulates more than one responsibility should be split the same way: pure decision logic into its own header (`AutoSwitchGroupLogic.h` is the precedent), state-machine orchestration separate from UI.

## Build, Test, and Development Commands

- `cmake --preset msvc-debug` / `cmake --build --preset msvc-debug --parallel` (same for `msvc-release`).
- Tests: `cmake --preset msvc-debug -DBUILD_TEST=ON`, rebuild, `ctest --test-dir build/msvc-debug --output-on-failure`. Run before submitting unless told otherwise.
- Requirements: CMake 3.24+, Ninja, MSVC C++20, Qt 5, `QT5_PREFIX_PATH`, vcpkg at `D:/vcpkg`.
- Releases are GitHub-Actions-only (`v*` tag → `.github/workflows/release.yml`, publishes `SongBird.exe` only). Guard rules have a PowerShell original (`scripts/check-*.ps1`) and a Python port (`scripts/python/`); both run under ctest — keep both halves in step.
- Linux builds use `platform/null/` stand-ins for auto-run/system-proxy; macOS keeps real ones. A new platform service needs more than a Windows class.

## Coding Style & Naming Conventions

4-space indent, braces on their own line, `constexpr`/`QStringLiteral` where appropriate, include ordering like `src/app/main.cpp`. `PascalCase` classes, `camelCase` functions/locals, tests named `*Tests.cpp`. No repo formatter — match surrounding code.

## Configuration Persistence

`JsonConfigRepository`; primary config at runtime (e.g. `songbird.json`). State is split: user state beside it as `<base>.state.json` (UI state, favorites, location assignments), runtime/session state under `AppData\Local\SongBird\runtime` (`AppPaths::runtimeDirectory()` under `localDataDirectory()`; proxy snapshots, `serverStates[].testResult`, generated configs, core.pid, core cache) — per instance: the default instance owns `runtime\` itself, a non-default `--config` instance works in `runtime\<instance key>\` (logs, shutdown record and the Mihomo home included), and legacy locations are the default instance's alone. Session state never beside the primary, so a synced portable folder does not carry it, and deleting the runtime directory must not affect normal use. Primary data via `JsonConfigSerialization`; state via `JsonConfigStateSerialization` (legacy combined state files are read merged and split on save). Generated configs are deleted on stop and on exit (custom server source files at generated-looking paths are preserved). No legacy names like `guiNConfig.json`.

## Testing Guidelines

Qt Test via CTest; add/update tests in `tests/` for changes in `runtime/`, `services/`, `subscription/`, `persistence/`, or covered UI. Descriptive names (`generateClientConfigsAdds...`). The state file is `<primary base name>.state.json` — never hard-code `SongBird.state.json`. Assert the coordinate a widget was asked for, never where `QMenu` actually opened. README screenshots update in the same commit as layout changes (`--skip-core` demo run, crop log panel/status bar); feature list/download table/protocol matrix changes go into both `README.md` and `README_zh_CN.md`.

## SongBird Runtime Rules

- Proxy activation is the `AppBootstrap::RuntimePhase` state machine (`EnvironmentCleanup → … → ApplySystemProxy → Proxying|Stopped`); keep checklist wording aligned with phases.
- Group auto switch outside core-group mode is the warm-probe latency model (`AutoSwitchCoordinator`, pure decisions in `src/app/AutoSwitchGroupLogic.h`, EWMA-smoothed warm probing) — no breaker, no raw rank comparison, no inline cooldowns. A probe answer that is not a parseable latency is recorded as probed-and-unreachable, never as a measurement (`harvestProbeResult`); an inconclusive probe is never fed back as a node result. Failed health checks are recorded as failures *before* asking whether to move.
- Node selection: fixed-node mode pins one node (the active node is `config.currentIndexId`); the app-level failure path switches to a fresh reachable member when the warm data names one, otherwise probes the group's rankable members once and falls back to the round-robin neighbour, with a per-streak ceiling (`reachedSwitchCeiling`). Location-group mode (location view + auto-switch preference, `config.ui().activeLocationGroupId` set) delegates selection to the core instead: one plan (`appcore/LocationGroupLaunch.h` over `ClientConfigWriter::planGroupLaunch`, `runtime/GroupPlan.h`; top-10 speed-tested subset, UDP-incapable filtered) renders the core's native auto-select group (sing-box `urltest` / mihomo `url-test` / xray balancer+observatory), the app only observes through the loopback control API (random port + secret, never persisted), and app-side warm probing and health warnings are suppressed in group mode. Whole-group failure falls back to the app-level auto-switch path, which also clears the group target. What a user's server click means in which state is pinned in `src/app/ServerActivationGestureLogic.h`. SongBird stays shell/control plane: prefer core features over app-side reimplementation.
- Outbound: `OutboundLivenessProbeService` is the only gate; `OutboundLocationProbeService` is display-only and never feeds `computeProxyUiState()`.
- Runtime UI flows from `RuntimeStateSnapshot`; toolbar state through `ProxyToolbarController` only.
- Background work (subscription updates, speed tests, imports) respects `BackgroundTaskCoordinator` during activation.
- Subscription chain invariants (pinned by tests): parser order (share URLs → sip008 → sing-box → Clash → base64), JSON-parsable Clash documents read as JSON, fresh `QJsonObject` per YAML node, quote-aware `splitKeyValue()`/`stripComment()`, `skippedTypes` union across passes, parse failure ≠ download failure (`failStreak`), conditional requests + ≤3 retries with interruption checks inside the loop, batches ordered not parallel (`SubscriptionUpdateOrder`; `updateInternal()` stays serial).
- `NodeFingerprint::compute()` (coarse, dedup/export) and `SubscriptionService::serverReuseKey()` (fine, test-result carry) are distinct — never merge.
- Export is three layers: stateless `services/ExportService`, `MainWindow` via injected providers (`ui/` never includes `ExportService`), `AppBootstrap` resolving ids. New format = provider + action, never teach the window `VmessItem`.
- Terminal proxy (`ITerminalProxyService`) is opt-in (`ui.terminalProxyEnabled`, General settings): applied on session activation and immediately on toggle, restored on stop/exit (a failed restore keeps the snapshot for retry), snapshot persisted in the state file like the system-proxy snapshot, and a startup leftover check removes values a dead session left behind at any loopback port. Only newly opened terminals see the variables.
- One version declaration: `project(SongBird VERSION x.y.z)`; never hardcode elsewhere (`tests/` exempt).
- Cores run in a Windows Job Object (handle never closed); PID file + `CoreProcessCleanupService` remain fallback.
- Shutdown is bounded (`BackgroundThreadTracker` + `ThreadShutdown.h`); stuck worker → `abandonProcessAfterStuckThread()`, never unwind.

## Settings And Platform Rules

- Settings saves go through `evaluateSettingsDialogApplyPlan()` + `applySettingsDialogResult()` (dirty-plan model; restarts follow the plan, not file comparison).
- System proxy has an ownership model: `SystemProxySnapshot` (three-state `std::optional<QString>`, captured once, persisted to `.state.json`); teardown decisions come from `SystemProxyOwnershipPolicy.h` — ownership, never `config.sysProxyType` or registry state. Prefer `restore(snapshot)`; `ForcedClear` only when no snapshot survived or the user asked for off.
- An exit has exactly one undo — the session's. A fallback is an *else* branch, never a clear after a stop. Pinned by `tests/ProxySessionTests.cpp`.
- macOS reports `capture()` as invalid on purpose — do not synthesize a snapshot.
- TUN enabled ⇒ stale `singbox_tun` adapter removal before launching the managed core.
- UWP loopback uses `CheckNetIsolation.exe`, availability check first, elevated temp script when not admin.

## Commit & Pull Request Guidelines

Concise imperative titles on user-visible behavior or architectural intent. PRs: problem, approach, test coverage, screenshots for UI changes, related issues, config/packaging/platform impact.

## Security & Configuration Tips

Config, state, generated runtime configs and Windows settings are user data: never commit secrets, subscription URLs, test results, UI state, or machine-specific paths.
