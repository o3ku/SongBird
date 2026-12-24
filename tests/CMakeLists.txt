find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Test Widgets Network Svg)

link_libraries(songbird_core_descriptors)

# Shared production code is compiled once into songbird_shared_objs (defined in
# src/CMakeLists.txt) and linked by every test target below, so the per-test
# source lists only need test-only files and the production files that are not
# shared. RoutingProfiles.cpp used to be added to every target explicitly; it
# belongs to the shared library now.

find_program(SONGBIRD_POWERSHELL_EXECUTABLE NAMES pwsh powershell)
if(SONGBIRD_POWERSHELL_EXECUTABLE)
    add_test(
        NAME backend-boundaries
        COMMAND ${SONGBIRD_POWERSHELL_EXECUTABLE}
            -NoProfile
            -File ${CMAKE_CURRENT_SOURCE_DIR}/../scripts/check-backend-boundaries.ps1
            -SourceRoot ${CMAKE_CURRENT_SOURCE_DIR}/../src
    )
    add_test(
        NAME appbootstrap-member-order
        COMMAND ${SONGBIRD_POWERSHELL_EXECUTABLE}
            -NoProfile
            -File ${CMAKE_CURRENT_SOURCE_DIR}/../scripts/check-appbootstrap-member-order.ps1
            -SourceRoot ${CMAKE_CURRENT_SOURCE_DIR}/../src
    )
    # Q_OS_*/Q_PROCESSOR_* come from Qt's headers, not from the compiler, so a file that tests one
    # without including any Qt header compiles cleanly and takes the #else path in silence. That is
    # how CoreAssetPlatform.cpp reported Os::Other everywhere, which made a macOS build download the
    # Windows core -- Windows was unaffected only because Other falls through to its branch. The
    # behavioural half of this is CoreUpdateServiceTests::currentAssetPlatformMatchesTheBuildHost;
    # this half covers every other file that reaches for the same macros.
    add_test(
        NAME q-os-include-scope
        COMMAND ${SONGBIRD_POWERSHELL_EXECUTABLE}
            -NoProfile
            -File ${CMAKE_CURRENT_SOURCE_DIR}/../scripts/check-q-os-include-scope.ps1
            -SourceRoot ${CMAKE_CURRENT_SOURCE_DIR}/../src
            -TestRoot ${CMAKE_CURRENT_SOURCE_DIR}
    )
    # lupdate's "0 unfinished" is not a coverage metric: strings never wrapped in
    # tr()/translate() never reach the .ts, and strings that are wrapped but not added to
    # the hand-maintained .ts render in English. This check covers both gaps.
    add_test(
        NAME localization-coverage
        COMMAND ${SONGBIRD_POWERSHELL_EXECUTABLE}
            -NoProfile
            -File ${CMAKE_CURRENT_SOURCE_DIR}/../scripts/check-localization-coverage.ps1
            -SourceRoot ${CMAKE_CURRENT_SOURCE_DIR}/../src
            -TranslationFile ${CMAKE_CURRENT_SOURCE_DIR}/../translations/SongBird_zh_CN.ts
    )
    # The .qm files embedded into SongBird.exe come from translations/compiled/, which is committed,
    # because the Qt CI builds against (vcpkg's static qt5-base) has no lrelease. Nothing else in the
    # build notices when that committed copy falls behind the .ts, so check it explicitly.
    add_test(
        NAME translations-fresh
        COMMAND ${SONGBIRD_POWERSHELL_EXECUTABLE}
            -NoProfile
            -File ${CMAKE_CURRENT_SOURCE_DIR}/../scripts/check-translations-fresh.ps1
            -TranslationFile ${CMAKE_CURRENT_SOURCE_DIR}/../translations/SongBird_zh_CN.ts
            -CompiledFile ${CMAKE_CURRENT_SOURCE_DIR}/../translations/compiled/SongBird_zh_CN.qm
    )
    # Up to v2.4.3 the .qm embedding step was skipped without a message whenever lrelease was
    # missing, so every released binary was English-only while the build stayed green. Check the
    # produced artifacts rather than the configuration, so the same regression cannot pass again.
    add_test(
        NAME translations-embedded
        COMMAND ${SONGBIRD_POWERSHELL_EXECUTABLE}
            -NoProfile
            -File ${CMAKE_CURRENT_SOURCE_DIR}/../scripts/check-translations-embedded.ps1
            -BuildDirectory ${CMAKE_BINARY_DIR}/src
            -Executable $<TARGET_FILE:songbird>
    )
    # The version has one declaration (project(VERSION) in CMakeLists.txt) and several consumers    # (the compile definition, the macOS bundle, the release workflow's tag). Nothing compared them,
    # so a hardcoded second literal or a tag that disagrees with the declaration published a binary
    # whose About dialog, update check and release page all claimed different numbers. The release
    # workflow passes -Tag to this same script; here it runs the in-tree half.
    add_test(
        NAME version-consistency
        COMMAND ${SONGBIRD_POWERSHELL_EXECUTABLE}
            -NoProfile
            -File ${CMAKE_CURRENT_SOURCE_DIR}/../scripts/check-version-consistency.ps1
    )
    # The macOS secret store uses CoreFoundation calls, which live in CoreFoundation, not
    # Security. The sources compile with only Security linked, so the missing framework is
    # invisible until the link step -- and the Linux gate never runs the APPLE block at all.
    # PR #6 proved it: the GCM fix compiled, and both macOS architectures then failed at
    # link with undefined symbols (_CFDataCreate, _CFDictionaryCreateMutable).
    add_test(
        NAME macos-frameworks
        COMMAND ${SONGBIRD_POWERSHELL_EXECUTABLE}
            -NoProfile
            -File ${CMAKE_CURRENT_SOURCE_DIR}/../scripts/check-macos-frameworks.ps1
    )
    # The README is the project's front page and nothing compiles it, so a moved or renamed
    # screenshot leaves a broken image icon there with no build failure. This only checks that every
    # referenced path exists and is non-empty; whether an image still shows the current UI needs a
    # human, and that rule is written down in the script rather than pretended to be automated.
    add_test(
        NAME readme-assets
        COMMAND ${SONGBIRD_POWERSHELL_EXECUTABLE}
            -NoProfile
            -File ${CMAKE_CURRENT_SOURCE_DIR}/../scripts/check-readme-assets.ps1
    )
    # A worker thread that keeps a raw pointer to a QObject the GUI thread can destroy is a
    # use-after-free that surfaces later, in unrelated code. This guard was written after six GUI
    # suites went red at once for exactly this. The rule: a continuation that captures `this` must
    # either post to `this` or test a lifetime token.
    add_test(
        NAME async-owners
        COMMAND ${SONGBIRD_POWERSHELL_EXECUTABLE}
            -NoProfile
            -File ${CMAKE_CURRENT_SOURCE_DIR}/../scripts/check-async-owners.ps1
            -SourceRoot ${CMAKE_CURRENT_SOURCE_DIR}/../src
    )

    # A guard that can never fail is worse than no guard: it produces the appearance of coverage.
    # This self-test mutates a temporary copy of the tree once per rule, asserts each guard goes
    # red, and asserts they all go green on an unmodified copy -- so a guard that fails everything
    # unconditionally cannot pass it either.
    add_test(
        NAME guard-selftest
        COMMAND ${SONGBIRD_POWERSHELL_EXECUTABLE}
            -NoProfile
            -File ${CMAKE_CURRENT_SOURCE_DIR}/../scripts/selftest-guards.ps1
            -SourceRoot ${CMAKE_CURRENT_SOURCE_DIR}/../src
    )
    set_tests_properties(guard-selftest PROPERTIES LABELS "guard" TIMEOUT 600)

    # Colours live in a palette file and nowhere else. A hex in a stylesheet branch that a runtime
    # probe never builds is exactly the case no test can observe, so this is the only check that
    # can catch it.
    add_test(
        NAME hardcoded-colors
        COMMAND ${SONGBIRD_POWERSHELL_EXECUTABLE}
            -NoProfile
            -File ${CMAKE_CURRENT_SOURCE_DIR}/../scripts/check-hardcoded-colors.ps1
            -SourceRoot ${CMAKE_CURRENT_SOURCE_DIR}/../src
    )

    # Downloads go through three intentional GitHub mirrors, and the checksum anchor is the
    # official channel instead (see ReleaseChecksum.h). A new mirror host must be a
    # deliberate allowlist decision, not a string literal nobody reads twice.
    add_test(
        NAME mirror-allowlist
        COMMAND ${SONGBIRD_POWERSHELL_EXECUTABLE}
            -NoProfile
            -File ${CMAKE_CURRENT_SOURCE_DIR}/../scripts/check-mirror-allowlist.ps1
            -SourceRoot ${CMAKE_CURRENT_SOURCE_DIR}/../src
    )
endif()

# The same guards as pure-stdlib Python scripts, so a Linux gate can run them. The PowerShell
# copies above stay for the Windows release job and local development; the port exists because
# Debian cannot install PowerShell at all (Microsoft's apt source is signed with the same SHA1
# self-signed key as its own metadata, and sqv rejects that since 2026-02-01), which left the PR
# gate running none of these rules.
#
# Verification scope is honest about what each one can see here:
#   * the language rules (layering, destruction order, async owners, colours, localization,
#     Q_OS_* scope, README assets) read the tree only, so they are the same check either way.
#   * translations-fresh also needs lrelease for its byte-exact half, and skips it loudly when
#     the tool is absent -- the recorded-hash half still runs, which is what catches an edited
#     .ts that was never recompiled.
#   * translations-embedded and test-suites-nonempty inspect a BUILD TREE (.qrc + linked
#     executable, and re-executed test binaries), so they are registered only when one was
#     passed in. A PR gate that builds runs them; a bare configure does not pretend to.
find_package(Python3 QUIET COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    set(SONGBIRD_PYTHON_GUARD_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../scripts/python)
    set(SONGBIRD_PYTHON_SOURCE_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../src)

    # add_python_guard(<test name> <script> <args>...)
    function(songbird_add_python_guard test_name script)
        add_test(
            NAME ${test_name}
            COMMAND ${Python3_EXECUTABLE} ${SONGBIRD_PYTHON_GUARD_DIR}/${script} ${ARGN}
        )
    endfunction()

    songbird_add_python_guard(py-backend-boundaries check_backend_boundaries.py
        ${SONGBIRD_PYTHON_SOURCE_ROOT})
    songbird_add_python_guard(py-appbootstrap-member-order check_appbootstrap_member_order.py
        ${SONGBIRD_PYTHON_SOURCE_ROOT})
    songbird_add_python_guard(py-async-owners check_async_owners.py
        ${SONGBIRD_PYTHON_SOURCE_ROOT})
    songbird_add_python_guard(py-hardcoded-colors check_hardcoded_colors.py
        ${SONGBIRD_PYTHON_SOURCE_ROOT})
    songbird_add_python_guard(py-mirror-allowlist check_mirror_allowlist.py
        ${SONGBIRD_PYTHON_SOURCE_ROOT})
    songbird_add_python_guard(py-q-os-include-scope check_q_os_include_scope.py
        --source-root ${SONGBIRD_PYTHON_SOURCE_ROOT}
        --test-root ${CMAKE_CURRENT_SOURCE_DIR})
    songbird_add_python_guard(py-localization-coverage check_localization_coverage.py
        --source-root ${SONGBIRD_PYTHON_SOURCE_ROOT}
        --translation-file ${CMAKE_CURRENT_SOURCE_DIR}/../translations/SongBird_zh_CN.ts)
    songbird_add_python_guard(py-versions-consistent check_version_consistency.py
        --repo-root ${CMAKE_CURRENT_SOURCE_DIR}/..)
    songbird_add_python_guard(py-macos-frameworks check_macos_frameworks.py
        --repo-root ${CMAKE_CURRENT_SOURCE_DIR}/..)
    songbird_add_python_guard(py-readme-assets check_readme_assets.py
        ${CMAKE_CURRENT_SOURCE_DIR}/..)
    songbird_add_python_guard(py-translations-fresh check_translations_fresh.py
        --translation-file ${CMAKE_CURRENT_SOURCE_DIR}/../translations/SongBird_zh_CN.ts
        --compiled-file ${CMAKE_CURRENT_SOURCE_DIR}/../translations/compiled/SongBird_zh_CN.qm)

    # The self-test is the reason the rest can be trusted: it breaks each rule in a throwaway
    # copy and asserts the guard goes red, then asserts every guard is green on an untouched
    # copy. It re-runs every guard ~30 times, so it is labelled `guard` like its PowerShell twin.
    songbird_add_python_guard(py-guard-selftest selftest_guards.py)
    set_tests_properties(py-guard-selftest PROPERTIES LABELS "guard" TIMEOUT 900)

    # The equivalence harness: the same rules, .ps1 and .py, against the same clean and
    # mutated trees, with the violation lists required to agree. Registered only where pwsh
    # exists, because it runs both halves; on the Linux PR gate that condition is false and
    # the harness would have nothing to compare.
    find_program(SONGBIRD_GUARD_EQUIV_PWSH NAMES pwsh)
    if(SONGBIRD_GUARD_EQUIV_PWSH)
        songbird_add_python_guard(py-guard-equivalence guard_equivalence.py)
        set_tests_properties(py-guard-equivalence PROPERTIES LABELS "guard" TIMEOUT 900)
    endif()

    if(SONGBIRD_PYTHON_GUARD_EMBEDDED_BUILD_DIR)
        songbird_add_python_guard(py-translations-embedded check_translations_embedded.py
            --build-directory ${SONGBIRD_PYTHON_GUARD_EMBEDDED_BUILD_DIR}/src
            --executable $<TARGET_FILE:songbird>)
    endif()
    if(SONGBIRD_PYTHON_GUARD_SUITE_BUILD_DIR)
        songbird_add_python_guard(py-test-suites-nonempty check_test_suites.py
            --build-directory ${SONGBIRD_PYTHON_GUARD_SUITE_BUILD_DIR})
        set_tests_properties(py-test-suites-nonempty PROPERTIES
            LABELS "suite"
            TIMEOUT 900
            ENVIRONMENT "QT_QPA_PLATFORM=${SONGBIRD_TEST_QPA_PLATFORM}"
            ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt${QT_VERSION_MAJOR}::Core>"
        )
    endif()
endif()

# Qt's platform plugin is named per platform, and the tests are told which one to use by name:
# the Windows plugin does not exist on macOS, and a test that cannot create its QApplication
# dies before it runs a single assertion. cocoa rather than offscreen on macOS because those
# runners do have a window server -- .github/workflows/macos-verify.yml starts the real
# application with it -- and offscreen would be an environment nothing else here exercises.
if(WIN32)
    set(SONGBIRD_TEST_QPA_PLATFORM "windows")
elseif(APPLE)
    set(SONGBIRD_TEST_QPA_PLATFORM "cocoa")
else()
    set(SONGBIRD_TEST_QPA_PLATFORM "offscreen")
endif()

# Registered here rather than beside the other PowerShell guards because it needs the platform
# plugin name above. It re-runs every test binary to count their cases, so it carries its own
# label and stays out of the default `ctest` invocation.
if(SONGBIRD_POWERSHELL_EXECUTABLE)
    add_test(
        NAME test-suites-nonempty
        COMMAND ${SONGBIRD_POWERSHELL_EXECUTABLE}
            -NoProfile
            -File ${CMAKE_CURRENT_SOURCE_DIR}/../scripts/check-test-suites.ps1
            -BuildDirectory ${CMAKE_BINARY_DIR}
    )
    # The build directory is passed rather than a hand-built path, so the check follows a
    # reconfigure into a new preset instead of silently scanning a stale tree.
    set_tests_properties(test-suites-nonempty PROPERTIES
        LABELS "suite"
        TIMEOUT 900
        ENVIRONMENT "QT_QPA_PLATFORM=${SONGBIRD_TEST_QPA_PLATFORM}"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt${QT_VERSION_MAJOR}::Core>"
    )
endif()

function(songbird_add_qt_test target_name test_name)
    cmake_parse_arguments(
        SONGBIRD_TEST
        ""
        "TEST_ENVIRONMENT;TEST_LABELS;TEST_TIMEOUT"
        "SOURCES;LIBRARIES"
        ${ARGN}
    )

    if(QT_VERSION_MAJOR GREATER_EQUAL 6)
        qt_add_executable(${target_name}
            MANUAL_FINALIZATION
            ${SONGBIRD_TEST_SOURCES}
        )
    else()
        add_executable(${target_name} ${SONGBIRD_TEST_SOURCES})
    endif()

    target_include_directories(${target_name}
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/../src
    )

    target_link_libraries(${target_name}
        PRIVATE
            songbird_shared_objs
            ${SONGBIRD_TEST_LIBRARIES}
    )
    # Same plugin set as the app (see src/CMakeLists.txt), so a test exercises the
    # QNetworkAccessManager the release build ships.
    songbird_exclude_qt_bearer_plugins(${target_name})

    add_test(NAME ${test_name} COMMAND ${target_name})
    set_tests_properties(${test_name} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=${SONGBIRD_TEST_QPA_PLATFORM}"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt${QT_VERSION_MAJOR}::Core>"
    )
    if(SONGBIRD_TEST_TEST_LABELS)
        set_tests_properties(${test_name} PROPERTIES
            LABELS "${SONGBIRD_TEST_TEST_LABELS}"
        )
    endif()
    if(SONGBIRD_TEST_TEST_TIMEOUT)
        set_tests_properties(${test_name} PROPERTIES
            TIMEOUT "${SONGBIRD_TEST_TEST_TIMEOUT}"
        )
    endif()
    if(SONGBIRD_TEST_TEST_ENVIRONMENT)
        set_tests_properties(${test_name} PROPERTIES
            ENVIRONMENT "${SONGBIRD_TEST_TEST_ENVIRONMENT}"
        )
    endif()

    if(QT_VERSION_MAJOR GREATER_EQUAL 6)
        qt_finalize_executable(${target_name})
    endif()
endfunction()

set(SONGBIRD_SHARE_URL_TEST_SOURCES
    ShareUrlTests.cpp
    ../src/subscription/ShareUrlBuilder.h
    ../src/subscription/ShareUrlBuilder.cpp
    ../src/subscription/ShareUrlProtocolBuilders.h
    ../src/subscription/ShareUrlProtocolBuilders.cpp
    ../src/subscription/ShareUrlBuilderSupport.h
    ../src/subscription/ShareUrlBuilderSupport.cpp
)

songbird_add_qt_test(songbird_share_url_tests share-url-transports
    SOURCES
        ${SONGBIRD_SHARE_URL_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Network
)

set(SONGBIRD_ADD_SERVER_DIALOG_TEST_SOURCES
    AddServerDialogTests.cpp
    ../src/ui/dialogs/AddServerDialog.h
    ../src/ui/dialogs/AddServerDialog.cpp
    ../src/ui/dialogs/AddServerDialogServerMapping.cpp
    ../src/ui/dialogs/AddServerDialogUi.cpp
    ../src/ui/dialogs/AddServerDialogOptions.h
    ../src/ui/dialogs/AddServerDialogOptions.cpp
)

songbird_add_qt_test(songbird_add_server_dialog_tests add-server-dialog-roundtrip
    SOURCES
        ${SONGBIRD_ADD_SERVER_DIALOG_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

# The UWP loopback dialog is the one place in the app that drives CheckNetIsolation.exe, and it
# had no coverage at all until it gained a seam: the dialog constructed the service itself, so a
# test could only ever have run against the machine's real package list. The target drives it
# through a stand-in IUwpLoopbackService, which is the only way to reach its failure branches and
# the only way to assert which of the two apply paths (one elevated batch, or one call per
# package) a given elevation state selects.
set(SONGBIRD_UWP_LOOPBACK_DIALOG_TEST_SOURCES
    UwpLoopbackDialogTests.cpp
    ../src/common/DialogUtils.h
    ../src/common/UiLanguage.h
    ../src/platform/IUwpLoopbackService.h
    ../src/platform/UwpPackageInfo.h
    ../src/ui/dialogs/UwpLoopbackDialog.h
    ../src/ui/dialogs/UwpLoopbackDialog.cpp
    ../src/ui/dialogs/UwpLoopbackDialogSupport.h
    ../src/ui/dialogs/UwpLoopbackDialogSupport.cpp
)

songbird_add_qt_test(songbird_uwp_loopback_dialog_tests uwp-loopback-dialog-apply
    SOURCES
        ${SONGBIRD_UWP_LOOPBACK_DIALOG_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

set(SONGBIRD_SETTINGS_DIALOG_TEST_SOURCES
    SettingsDialogTests.cpp
    ../src/ui/dialogs/CoreSettingsPageWidget.h
    ../src/ui/dialogs/CoreSettingsPageWidget.cpp
    ../src/ui/dialogs/CoreSettingsPageWidgetUi.cpp
    ../src/ui/dialogs/CoreSettingsPageSupport.h
    ../src/ui/dialogs/CoreSettingsPageSupport.cpp
    ../src/ui/dialogs/DnsSettingsPageWidget.h
    ../src/ui/dialogs/DnsSettingsPageWidget.cpp
    ../src/ui/dialogs/GeneralSettingsPageWidget.h
    ../src/ui/dialogs/GeneralSettingsPageWidget.cpp
    ../src/ui/dialogs/SubscriptionSettingsPageWidget.h
    ../src/ui/dialogs/SubscriptionSettingsPageWidget.cpp
    ../src/ui/dialogs/SettingsDialog.h
    ../src/ui/dialogs/SettingsDialog.cpp
    ../src/ui/dialogs/TunSettingsPageWidget.h
    ../src/ui/dialogs/TunSettingsPageWidget.cpp
)

songbird_add_qt_test(songbird_settings_dialog_tests settings-dialog-download
    SOURCES
        ${SONGBIRD_SETTINGS_DIALOG_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Svg
)

set(SONGBIRD_UI_PRESENTATION_LOGIC_TEST_SOURCES
    UiPresentationLogicTests.cpp
    # CoreSettingsPageSupport lives in SONGBIRD_SOURCES, not the shared object
    # library, so the one production file it needs is compiled in here -- the same
    # pattern SettingsDialogTests uses for the rest of the settings pages.
    ../src/ui/dialogs/CoreSettingsPageSupport.h
    ../src/ui/dialogs/CoreSettingsPageSupport.cpp
)

# ServerTableResultStyle.h and AppTheme's theme resolution are pure, I/O-free
# helpers, so they get their own target instead of dragging in a dialog. Those two
# are already in songbird_shared_objs; only the test file and the one
# non-shared production file are listed here.
songbird_add_qt_test(songbird_ui_presentation_logic_tests ui-presentation-logic
    SOURCES
        ${SONGBIRD_UI_PRESENTATION_LOGIC_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

set(SONGBIRD_TUN_SETTINGS_APPLY_DECISION_TEST_SOURCES
    TunSettingsApplyDecisionTests.cpp
)

songbird_add_qt_test(songbird_tun_settings_apply_decision_tests tun-settings-apply-decision
    SOURCES
        ${SONGBIRD_TUN_SETTINGS_APPLY_DECISION_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

# The one rule for "which port would this config actually use". It is a pure header, so this target
# needs nothing but its own file -- and it exists because the fallback used to be re-derived at
# every call site, which is how a port comparison and the spin box ended up disagreeing.
songbird_add_qt_test(songbird_local_port_option_tests local-port-option
    SOURCES
        LocalPortOptionTests.cpp
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
)

# The pre-start conflict check for the three ports the core binds. The helper is a pure
# header plus a loopback bind probe, so this target needs nothing but its own file.
songbird_add_qt_test(songbird_local_port_conflict_check_tests local-port-conflict-check
    SOURCES
        LocalPortConflictCheckTests.cpp
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
)

set(SONGBIRD_SETTINGS_DIALOG_APPLY_PLAN_TEST_SOURCES
    SettingsDialogApplyPlanTests.cpp
)

songbird_add_qt_test(songbird_settings_dialog_apply_plan_tests settings-dialog-apply-plan
    SOURCES
        ${SONGBIRD_SETTINGS_DIALOG_APPLY_PLAN_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

set(SONGBIRD_SETTINGS_APPLY_COORDINATOR_TEST_SOURCES
    SettingsApplyCoordinatorTests.cpp
    ../src/app/SettingsApplyCoordinator.h
    ../src/app/SettingsApplyCoordinator.cpp
    ../src/app/SettingsDialogApplyPlan.h
    ../src/app/TunAdminMessages.h
    ../src/platform/IAutoRunService.h
)

songbird_add_qt_test(songbird_settings_apply_coordinator_tests settings-apply-coordinator
    SOURCES
        ${SONGBIRD_SETTINGS_APPLY_COORDINATOR_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

set(SONGBIRD_SERVER_COLLECTION_COORDINATOR_TEST_SOURCES
    ServerCollectionCoordinatorTests.cpp
    ../src/app/ServerCollectionCoordinator.h
    ../src/app/ServerCollectionCoordinator.cpp
)

# Pins the coordinator's reaction to a removal that was applied but leaked a managed config file:
# ServerService::removeServers() reports that combination as a failure, and gating the core work on
# that failure used to leave the core running a server the user had just deleted.
songbird_add_qt_test(songbird_server_collection_coordinator_tests server-collection-coordinator
    SOURCES
        ${SONGBIRD_SERVER_COLLECTION_COORDINATOR_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

# setDefaultServer() decides "is this a reload?" by comparing node ids, which used to leave the
# group-session escape hatch (Connect as Single Server on the anchor) a silent no-op: leaving a
# group session is an activation change even when the node id stays the anchor. The callbacks
# are the coordinator's whole world, so the harness pins the decision without a window or core.
set(SONGBIRD_DEFAULT_SERVER_SWITCH_COORDINATOR_TEST_SOURCES
    DefaultServerSwitchCoordinatorTests.cpp
    ../src/app/DefaultServerSwitchCoordinator.h
    ../src/app/DefaultServerSwitchCoordinator.cpp
)

songbird_add_qt_test(songbird_default_server_switch_coordinator_tests default-server-switch-coordinator
    SOURCES
        ${SONGBIRD_DEFAULT_SERVER_SWITCH_COORDINATOR_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Core
)

# isSingBoxRuleSetPublishedUpstream() is the list of rule-set categories the vendor does not
# publish, so a rule naming one of them can never match. It is pure data with no I/O, so it gets
# a target of its own rather than dragging in the whole sing-box config chain.
set(SONGBIRD_SINGBOX_RULE_SET_AVAILABILITY_TEST_SOURCES
    SingBoxRuleSetAvailabilityTests.cpp
    ../src/backends/singbox/SingBoxRuleSetAvailability.h
)

songbird_add_qt_test(songbird_singbox_rule_set_availability_tests singbox-rule-set-availability
    SOURCES
        ${SONGBIRD_SINGBOX_RULE_SET_AVAILABILITY_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

set(SONGBIRD_STARTUP_ADMIN_ELEVATION_TEST_SOURCES
    StartupAdminElevationTests.cpp
)

songbird_add_qt_test(songbird_startup_admin_elevation_tests startup-admin-elevation
    SOURCES
        ${SONGBIRD_STARTUP_ADMIN_ELEVATION_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

set(SONGBIRD_APP_BOOTSTRAP_TUN_RUNTIME_TEST_SOURCES
    AppBootstrapTunRuntimeTests.cpp
    TestSupport.h
    ../src/backends/singbox/SingBoxCoreDescriptor.h
    ../src/backends/xray/XrayCoreDescriptor.h
)

songbird_add_qt_test(songbird_app_bootstrap_tun_runtime_tests app-bootstrap-tun-runtime
    SOURCES
        ${SONGBIRD_APP_BOOTSTRAP_TUN_RUNTIME_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

# Any target that compiles ProxySession.cpp needs the runtime/backend chain below. It lives in a
# variable of its own so the system-proxy coordinator tests can reuse it rather than copying ~115
# lines -- a copy would drift the moment either side gains a file.
set(SONGBIRD_PROXY_RUNTIME_TEST_DEPENDENCIES
    ../src/backends/singbox/SingBoxCoreDescriptor.h
    ../src/backends/xray/XrayCoreDescriptor.h
)

# The host-ordering cases drive the real switch coordinator (where a switch asked for during an
# activation is queued and replayed) and the real failure-fallback decision against the real
# session: one failure, one fallback, in every ordering.
set(SONGBIRD_PROXY_SESSION_TEST_SOURCES
    ProxySessionTests.cpp
    ${SONGBIRD_PROXY_RUNTIME_TEST_DEPENDENCIES}
    ../src/app/DefaultServerSwitchCoordinator.h
    ../src/app/DefaultServerSwitchCoordinator.cpp
    ../src/app/SessionFailureFallbackCoordinator.h
    ../src/app/SessionFailureFallbackCoordinator.cpp
)

songbird_add_qt_test(songbird_proxy_session_tests proxy-session-state
    SOURCES
        ${SONGBIRD_PROXY_SESSION_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Network
)

# The only suite that exercises the real QProcess-backed host: the behaviour it covers is how Qt
# drives a child process on Windows, which no stand-in can reproduce.
set(SONGBIRD_CORE_PROCESS_HOST_TEST_SOURCES
    CoreProcessHostTests.cpp
    ../src/common/CorePidFile.h
)

songbird_add_qt_test(songbird_core_process_host_tests core-process-host
    SOURCES
        ${SONGBIRD_CORE_PROCESS_HOST_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
)

# Guards the tab bar's scroll-button arrows. They are the one place in the app where a QToolButton is
# only 16px wide, which is exactly the width at which the unscoped QToolButton padding in
# AppTheme.qss.in wipes out the arrow's contents rect, so the buttons silently degrade to empty boxes.
set(SONGBIRD_TAB_BAR_SCROLL_BUTTON_TEST_SOURCES
    TabBarScrollButtonTests.cpp
)

songbird_add_qt_test(songbird_tab_bar_scroll_button_tests tab-bar-scroll-buttons
    SOURCES
        ${SONGBIRD_TAB_BAR_SCROLL_BUTTON_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Svg
)

# The bypass list written through ISystemProxyService::update(). Shared because the two copies
# drifted apart; this target is what keeps the shared resolver honest on its own, without
# standing up a coordinator or a fake service.
#
# No production sources are listed here. `SystemProxyExceptions::resolve()` does read the routing
# rules -- which is what pulls in RoutingConfigFragments and, through it, the sing-box DNS builders --
# but that whole chain already lives in SONGBIRD_SHARED_SOURCES, and songbird_add_qt_test() links
# songbird_shared_objs. Listing it again compiles a second copy of each symbol into the executable:
# ld reports "multiple definition of RoutingConfigFragments::locationProbeTag()", and MSVC reports
# LNK2005. The dependency is real; the source list is what has to stay empty.
songbird_add_qt_test(songbird_system_proxy_exceptions_tests system-proxy-exceptions
    SOURCES
        SystemProxyExceptionsTests.cpp
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
)

# Drives SystemProxyCoordinator through a stand-in ISystemProxyService, which is the only way to
# reach its failure branch. It needs ProxySession.cpp because the coordinator also calls into the
# session on the exit paths, even though the tests under test here (updateMode) do not.
set(SONGBIRD_SYSTEM_PROXY_COORDINATOR_TEST_SOURCES
    SystemProxyCoordinatorTests.cpp
    ../src/app/SystemProxyCoordinator.h
    ../src/app/SystemProxyCoordinator.cpp
    ${SONGBIRD_PROXY_RUNTIME_TEST_DEPENDENCIES}
)

songbird_add_qt_test(songbird_system_proxy_coordinator_tests system-proxy-coordinator
    SOURCES
        ${SONGBIRD_SYSTEM_PROXY_COORDINATOR_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Network
)

# The concrete WindowsSystemProxyService, driven against a scratch registry key. It needs its own
# target because it cannot share the coordinator's stand-in: the point here is the real registry
# write, including the result it reports when that write fails. The service takes the key as a
# constructor argument for exactly this reason -- the real Internet Settings key may not be
# mutated by a test run, and pointing the service at a non-registry path is the only way to reach
# its failure branch.
set(SONGBIRD_SYSTEM_PROXY_SERVICE_TEST_SOURCES
    SystemProxyServiceTests.cpp
    ../src/platform/windows/WindowsSystemProxyService.h
)

# Windows-only, like the class under test: it drives the real registry write and asserts on
# the value it reports when that write fails. The macOS implementation is covered through
# MacSystemProxyService instead, which is a different target because it has no registry to
# point at a scratch key.
if(WIN32)
    songbird_add_qt_test(songbird_system_proxy_service_tests system-proxy-service
        SOURCES
            ${SONGBIRD_SYSTEM_PROXY_SERVICE_TEST_SOURCES}
        LIBRARIES
            Qt${QT_VERSION_MAJOR}::Test
    )
endif()

# The two macOS platform implementations, compiled and driven on every platform.
#
# They are added to the application build only under APPLE (see src/CMakeLists.txt), and the
# release workflow's macOS job builds with BUILD_TEST=OFF, so this target is what keeps them
# compiling everywhere -- on Windows it is the only thing that compiles them at all. The test
# drives only the free functions they expose -- the services themselves write the real HOME
# directory and shell out to networksetup/osascript/launchctl.
#
# Which file this target owns is the exact complement of where the application build takes it
# from, because on macOS adding it here as well would define its symbols twice:
#   MacSystemProxyService -> songbird_shared_objs (linked by every test target) under APPLE
#   MacAutoRunService     -> the songbird executable's own sources under APPLE
set(SONGBIRD_MACOS_PLATFORM_SERVICES_TEST_SOURCES
    MacOSPlatformServicesTests.cpp
)

if(APPLE)
    list(APPEND SONGBIRD_MACOS_PLATFORM_SERVICES_TEST_SOURCES
        ../src/platform/macos/MacAutoRunService.h
        ../src/platform/macos/MacAutoRunService.cpp
    )
else()
    list(APPEND SONGBIRD_MACOS_PLATFORM_SERVICES_TEST_SOURCES
        ../src/platform/macos/MacSystemProxyService.h
        ../src/platform/macos/MacSystemProxyService.cpp
        ../src/platform/macos/MacAutoRunService.h
        ../src/platform/macos/MacAutoRunService.cpp
    )
endif()

songbird_add_qt_test(songbird_macos_platform_services_tests macos-platform-services
    SOURCES
        ${SONGBIRD_MACOS_PLATFORM_SERVICES_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
)

# The bounded shutdown wait, plus the tracker that uses it. Both live in songbird_shared_objs, so
# this target needs only its own file. The budgets are injected rather than waited out -- the
# production hard cap is 30 s, which no test can afford -- and one case re-runs this executable as
# a subprocess, because the give-up path ends the process and cannot be observed from inside it.
songbird_add_qt_test(songbird_thread_shutdown_tests thread-shutdown
    SOURCES
        ThreadShutdownTests.cpp
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
)

# The single-instance guard the app takes at startup: same key collides, different keys
# coexist, release unblocks the next taker. Pinned independently of the decision helpers in
# StartupAdminElevationTests, which stub the acquire lambda out and cannot reach this object.
songbird_add_qt_test(songbird_single_instance_guard_tests single-instance-guard
    SOURCES
        SingleInstanceGuardTests.cpp
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
)

# The outbound location probe. Its timing constants are injectable for the same reason the
# shutdown budgets are: the production values add up to twelve seconds before the deadline branch
# is reached. The case that matters is the failing one -- a proxy that answers the plain http
# probes with a body the parser rejects while holding the CONNECT tunnels open used to report only
# "timed out", throwing away every reason the hosts had already given.
songbird_add_qt_test(songbird_outbound_location_probe_tests outbound-location-probe
    SOURCES
        OutboundLocationProbeServiceTests.cpp
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Network
)

# The startup gate. The case that matters is the one the old single-probe design got wrong: every
# https host failing must not sink the verdict while a plain http host still answers, because the
# verdict is a status code and never a body.
songbird_add_qt_test(songbird_outbound_liveness_probe_tests outbound-liveness-probe
    SOURCES
        OutboundLivenessProbeServiceTests.cpp
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Network
)

# The shape a failed outbound leaves behind: certificate mismatch, an unreachable node, or a tunnel
# that carried nothing. It is pure text logic over the wording the cores and Qt already print, so it
# gets a target of its own rather than being asserted through a live probe.
songbird_add_qt_test(songbird_outbound_error_classifier_tests outbound-error-classifier
    SOURCES
        OutboundErrorClassifierTests.cpp
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
)

# The Active rule itself. It lives in appcore/ as a free function precisely so it can be tested:
# RuntimeStateSnapshotBuilder is in app/ and only compiled into the app targets, so a rule that
# stayed there would never be reachable from a test.
songbird_add_qt_test(songbird_proxy_ui_state_decision_tests proxy-ui-state-decision
    SOURCES
        ProxyUiStateDecisionTests.cpp
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
)

set(SONGBIRD_CORE_UPDATE_COORDINATOR_TEST_SOURCES
    CoreUpdateCoordinatorTests.cpp
    ../src/app/CoreUpdateCoordinator.h
    ../src/app/CoreUpdateCoordinator.cpp
    ../src/app/CoreUpdatePendingState.h
    ../src/app/CoreUpdatePendingState.cpp
    ../src/backends/singbox/SingBoxCoreDescriptor.h
    ../src/backends/xray/XrayCoreDescriptor.h
)

songbird_add_qt_test(songbird_core_update_coordinator_tests core-update-coordinator
    SOURCES
        ${SONGBIRD_CORE_UPDATE_COORDINATOR_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Network
)

set(SONGBIRD_RUNTIME_STATE_TEST_SOURCES
    RuntimeStateTests.cpp
    ../src/app/RuntimeStateSnapshotBuilder.h
    ../src/app/RuntimeStateSnapshotBuilder.cpp
)

songbird_add_qt_test(songbird_runtime_state_tests runtime-state
    SOURCES
        ${SONGBIRD_RUNTIME_STATE_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
)

# LocationCatalog/CountryNameInference come from songbird_shared_objs; only the new app/
# sources are listed here.
set(SONGBIRD_AUTO_SWITCH_TEST_SOURCES
    AutoSwitchGroupTests.cpp
    ../src/app/AutoSwitchGroupLogic.h
    ../src/app/AutoSwitchCoordinator.h
    ../src/app/AutoSwitchCoordinator.cpp
)

songbird_add_qt_test(songbird_auto_switch_tests auto-switch
    SOURCES
        ${SONGBIRD_AUTO_SWITCH_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
)

# The UDP relay diagnosis: a pure verdict (UdpRelayDiagnosisLogic), a real STUN probe against a
# fake server in this process (UdpRelayProbe), and the once-per-session rule on top
# (UdpRelayDiagnosisCoordinator). The fake server is why this target needs Network.
set(SONGBIRD_UDP_RELAY_DIAGNOSIS_TEST_SOURCES
    UdpRelayDiagnosisTests.cpp
    ../src/app/UdpRelayDiagnosisLogic.h
    ../src/app/UdpRelayProbe.h
    ../src/app/UdpRelayProbe.cpp
    ../src/app/UdpRelayDiagnosisCoordinator.h
    ../src/app/UdpRelayDiagnosisCoordinator.cpp
)

songbird_add_qt_test(songbird_udp_relay_diagnosis_tests udp-relay-diagnosis
    SOURCES
        ${SONGBIRD_UDP_RELAY_DIAGNOSIS_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Network
)

# When the process hands memory back: the debounce on finished background jobs and the single
# working-set trim after the window went to the tray. The platform calls are injected, so the
# timing is tested here and the real Win32 calls only run in the app; the platform source the
# test does link is the no-op stand-in on Linux/macOS and the real one on Windows.
set(SONGBIRD_PROCESS_MEMORY_TRIM_TEST_SOURCES
    ProcessMemoryTrimCoordinatorTests.cpp
    ../src/app/ProcessMemoryTrimCoordinator.h
    ../src/app/ProcessMemoryTrimCoordinator.cpp
    ../src/platform/ProcessMemory.h
)
if(WIN32)
    list(APPEND SONGBIRD_PROCESS_MEMORY_TRIM_TEST_SOURCES ../src/platform/windows/ProcessMemory.cpp)
else()
    list(APPEND SONGBIRD_PROCESS_MEMORY_TRIM_TEST_SOURCES ../src/platform/null/ProcessMemory.cpp)
endif()

songbird_add_qt_test(songbird_process_memory_trim_tests process-memory-trim
    SOURCES
        ${SONGBIRD_PROCESS_MEMORY_TRIM_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
)

# The network check's brain: the two wire parsers and the verdict table. Pure headers, so this
# target needs nothing but Qt Test -- the probes themselves are not unit-testable by design.
set(SONGBIRD_NETWORK_CHECK_TEST_SOURCES
    NetworkCheckTests.cpp
    ../src/common/NetworkCheckParsing.h
    ../src/common/NetworkCheckPolicy.h
    ../src/common/NetworkCheckReport.h
    ../src/common/NetworkCheckText.h
)

songbird_add_qt_test(songbird_network_check_tests network-check
    SOURCES
        ${SONGBIRD_NETWORK_CHECK_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
)

set(SONGBIRD_SUBSCRIPTION_AUTO_UPDATE_TEST_SOURCES
    SubscriptionAutoUpdateLogicTests.cpp
    ../src/app/SubscriptionAutoUpdateLogic.h
)

songbird_add_qt_test(songbird_subscription_auto_update_tests subscription-auto-update
    SOURCES
        ${SONGBIRD_SUBSCRIPTION_AUTO_UPDATE_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
)

set(SONGBIRD_MAIN_WINDOW_TEST_SOURCES
    MainWindowTests.cpp
    TestSupport.h
    ../src/subscription/ShareUrlBuilder.h
    ../src/subscription/ShareUrlBuilder.cpp
    ../src/subscription/ShareUrlProtocolBuilders.h
    ../src/subscription/ShareUrlProtocolBuilders.cpp
    ../src/subscription/ShareUrlBuilderSupport.h
    ../src/subscription/ShareUrlBuilderSupport.cpp
    ../src/third_party/qrcodegen/qrcodegen.hpp
    ../src/third_party/qrcodegen/qrcodegen.cpp
    ../src/ui/mainwindow/MainWindow.h
    ../src/ui/mainwindow/MainWindow.cpp
    ../src/ui/mainwindow/LogPanelWidget.h
    ../src/ui/mainwindow/LogPanelWidget.cpp
    ../src/ui/mainwindow/LogPanelSupport.h
    ../src/ui/mainwindow/LogPanelSupport.cpp
    ../src/ui/mainwindow/BackgroundTaskActionsController.h
    ../src/ui/mainwindow/BackgroundTaskActionsController.cpp
    ../src/ui/mainwindow/RoutingModeController.h
    ../src/ui/mainwindow/RoutingModeController.cpp
    ../src/ui/mainwindow/SubscriptionViewSupport.h
    ../src/ui/mainwindow/SubscriptionViewSupport.cpp
    ../src/ui/mainwindow/SubscriptionViewController.h
    ../src/ui/mainwindow/SubscriptionViewController.cpp
    ../src/ui/mainwindow/LocationTabBar.h
    ../src/ui/mainwindow/LocationTabBar.cpp
    ../src/ui/mainwindow/ServerWorkspaceWidget.h
    ../src/ui/mainwindow/ServerWorkspaceWidget.cpp
    ../src/ui/mainwindow/ServerEmptyStatePolicy.h
    ../src/ui/mainwindow/ServerTableEmptyStateWidget.h
    ../src/ui/mainwindow/ServerTableEmptyStateWidget.cpp
    ../src/ui/mainwindow/MainWindowShortcutController.h
    ../src/ui/mainwindow/MainWindowShortcutController.cpp
    ../src/ui/mainwindow/MainWindowTitleSupport.h
    ../src/ui/mainwindow/MainWindowTitleSupport.cpp
    ../src/ui/mainwindow/MainWindowToolbarActions.h
    ../src/ui/mainwindow/MainWindowToolbarActions.cpp
    ../src/ui/dialogs/ShortcutsCheatSheetDialog.h
    ../src/ui/dialogs/ShortcutsCheatSheetDialog.cpp
    ../src/ui/mainwindow/MainWindowConfigState.h
    ../src/ui/mainwindow/MainWindowConfigState.cpp
    ../src/ui/mainwindow/MainWindowServerSelectionSupport.h
    ../src/ui/mainwindow/MainWindowServerSelectionSupport.cpp
    ../src/ui/mainwindow/WindowLayoutStateSupport.h
    ../src/ui/mainwindow/WindowLayoutStateSupport.cpp
    ../src/ui/mainwindow/WindowLayoutStateController.h
    ../src/ui/mainwindow/WindowLayoutStateController.cpp
    ../src/ui/mainwindow/ServerListController.h
    ../src/ui/mainwindow/ServerListController.cpp
    ../src/ui/mainwindow/SharePanelWidget.h
    ../src/ui/mainwindow/SharePanelWidget.cpp
    ../src/ui/mainwindow/StartupOverlayWidget.h
    ../src/ui/mainwindow/StartupOverlayWidget.cpp
    ../src/ui/mainwindow/ProxyToolbarController.h
    ../src/ui/mainwindow/ProxyToolbarController.cpp
    ../src/ui/mainwindow/ServerSelectionController.h
    ../src/ui/mainwindow/ServerSelectionController.cpp
    ../src/ui/mainwindow/ServerActionsController.h
    ../src/ui/mainwindow/ServerActionsController.cpp
    ../src/ui/mainwindow/StatusBarSupport.h
    ../src/ui/mainwindow/StatusBarSupport.cpp
    ../src/ui/mainwindow/StatusBarController.h
    ../src/ui/mainwindow/StatusBarController.cpp
    ../src/ui/mainwindow/ToolbarWidgets.h
    ../src/ui/mainwindow/ToolbarWidgets.cpp
    ../src/ui/mainwindow/LogItemDelegate.h
    ../src/ui/mainwindow/LogItemDelegate.cpp
    ../src/ui/mainwindow/ServerTableView.h
    ../src/ui/mainwindow/ServerTableView.cpp
    ../src/ui/tray/TrayMenuSupport.h
    ../src/ui/tray/TrayMenuSupport.cpp
    ../src/ui/models/LogFilterProxyModel.h
    ../src/ui/models/LogFilterProxyModel.cpp
    ../src/ui/models/LogListModel.h
    ../src/ui/models/LogListModel.cpp
    ../src/ui/models/ServerFilterProxyModel.h
    ../src/ui/models/ServerFilterProxyModel.cpp
    ../src/ui/models/ServerTableModel.h
    ../src/ui/models/ServerTableModel.cpp
    ../src/ui/models/ServerTableResultStyle.h
    ../src/ui/qr/QrCodeRenderer.h
    ../src/ui/qr/QrCodeRenderer.cpp
    ../src/resources/toolbar_icons.qrc
)

songbird_add_qt_test(songbird_main_window_tests main-window-log-scroll
    SOURCES
        ${SONGBIRD_MAIN_WINDOW_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Network
        Qt${QT_VERSION_MAJOR}::Svg
)

set(SONGBIRD_BACKEND_STACK_SOURCES

)

set(SONGBIRD_CLIENT_CONFIG_WRITER_TEST_SOURCES
    ClientConfigWriterTests.cpp
    ${SONGBIRD_BACKEND_STACK_SOURCES}
)

set(SONGBIRD_PROXY_GROUP_CONFIG_WRITER_TEST_SOURCES
    ProxyGroupConfigWriterTests.cpp
    ${SONGBIRD_BACKEND_STACK_SOURCES}
)

set(SONGBIRD_PROXY_GROUP_STATUS_POLLER_TEST_SOURCES
    ProxyGroupStatusPollerTests.cpp
)

set(SONGBIRD_BACKEND_CONTRACT_TEST_SOURCES
    BackendContractTests.cpp
    ${SONGBIRD_BACKEND_STACK_SOURCES}
)

songbird_add_qt_test(songbird_client_config_writer_tests client-config-writer-tun-compat
    SOURCES
        ${SONGBIRD_CLIENT_CONFIG_WRITER_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

songbird_add_qt_test(songbird_proxy_group_config_writer_tests proxy-group-config-writer
    SOURCES
        ${SONGBIRD_PROXY_GROUP_CONFIG_WRITER_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

songbird_add_qt_test(songbird_proxy_group_status_poller_tests proxy-group-status-poller
    SOURCES
        ${SONGBIRD_PROXY_GROUP_STATUS_POLLER_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Network
)

songbird_add_qt_test(songbird_xray_tls_compatibility_tests xray-tls-compatibility
    SOURCES XrayTlsCompatibilityTests.cpp
    LIBRARIES Qt${QT_VERSION_MAJOR}::Test Qt${QT_VERSION_MAJOR}::Widgets Qt${QT_VERSION_MAJOR}::Network
)

songbird_add_qt_test(songbird_backend_contract_tests backend-contract
    SOURCES
        ${SONGBIRD_BACKEND_CONTRACT_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

songbird_add_qt_test(songbird_group_plan_tests group-plan
    SOURCES GroupPlanTests.cpp
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

set(SONGBIRD_TUN_COMPAT_CORE_REQUIREMENT_TEST_SOURCES
    TunCompatCoreRequirementTests.cpp
)

songbird_add_qt_test(songbird_tun_compat_core_requirement_tests tun-compat-core-requirement
    SOURCES
        ${SONGBIRD_TUN_COMPAT_CORE_REQUIREMENT_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

# The verdict the empty server panel is given: it decides whether a finished
# import/update gets to explain the table it emptied. Pure, and separate from the
# coordinator because the coordinator's other job -- downloading and reparsing --
# is what a test of this rule should not have to set up.
set(SONGBIRD_SUBSCRIPTION_IMPORT_FAILURE_TEST_SOURCES
    SubscriptionImportFailureTests.cpp
    ../src/app/SubscriptionImportFailure.h
    ../src/app/SubscriptionImportFailure.cpp
    ../src/subscription/SubscriptionUrlImportService.cpp
)

songbird_add_qt_test(songbird_subscription_import_failure_tests subscription-import-failure
    SOURCES
        ${SONGBIRD_SUBSCRIPTION_IMPORT_FAILURE_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
)

set(SONGBIRD_JSON_CONFIG_REPOSITORY_TEST_SOURCES
    JsonConfigRepositoryTests.cpp
)

songbird_add_qt_test(songbird_json_config_repository_tests json-config-repository-defaults
    SOURCES
        ${SONGBIRD_JSON_CONFIG_REPOSITORY_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

# The secret store abstraction and the credential migration: the codec and
# the repository paths are exercised with fake stores, because the platform
# stores (DPAPI, Keychain) cannot run on the Linux gate. The platform
# implementations themselves are only compiled on their own OS.
set(SONGBIRD_SECRET_STORE_TEST_SOURCES
    SecretStoreTests.cpp
)

songbird_add_qt_test(songbird_secret_store_tests secret-store
    SOURCES
        ${SONGBIRD_SECRET_STORE_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

# The encrypt-then-MAC layout the macOS store seals with: the format and the
# verify-before-decrypt order are pure functions over injected primitives, so
# they are tested here with fake ones. The CommonCrypto primitives themselves
# only compile on macOS.
set(SONGBIRD_SEALED_VALUE_TEST_SOURCES
    SealedValueTests.cpp
)

songbird_add_qt_test(songbird_sealed_value_tests sealed-value
    SOURCES
        ${SONGBIRD_SEALED_VALUE_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
)

# SHA-256 verification for downloads: the parsing and comparison are pure functions, so
# they are tested directly here. The service-level paths (core, app, geo) are exercised
# through their own tests with fake download handlers.
set(SONGBIRD_RELEASE_CHECKSUM_TEST_SOURCES
    ReleaseChecksumTests.cpp
)

songbird_add_qt_test(songbird_release_checksum_tests release-checksum
    SOURCES
        ${SONGBIRD_RELEASE_CHECKSUM_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

# The mirror candidate builders: the three intentional mirrors, their order, and which
# hosts count as a GitHub origin for the checksum anchor.
set(SONGBIRD_GITHUB_MIRROR_HELPER_TEST_SOURCES
    GitHubMirrorHelperTests.cpp
)

songbird_add_qt_test(songbird_github_mirror_helper_tests github-mirror-helper
    SOURCES
        ${SONGBIRD_GITHUB_MIRROR_HELPER_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

set(SONGBIRD_CONFIG_BACKUP_STATE_DOCUMENT_TEST_SOURCES
    ConfigBackupStateDocumentTests.cpp
)

songbird_add_qt_test(songbird_config_backup_state_document_tests config-backup-state-document
    SOURCES
        ${SONGBIRD_CONFIG_BACKUP_STATE_DOCUMENT_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

# Pins the portable-mode contract: runtime state lives in the machine-local data directory,
# never beside the executable. AppPaths is header-only, so no production sources are listed.
songbird_add_qt_test(songbird_app_paths_tests app-paths
    SOURCES
        AppPathsTests.cpp
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
)

set(SONGBIRD_PROXY_AVAILABILITY_CHECK_TEST_SOURCES
    ProxyAvailabilityCheckServiceTests.cpp
)

songbird_add_qt_test(songbird_proxy_availability_check_tests proxy-availability-check
    SOURCES
        ${SONGBIRD_PROXY_AVAILABILITY_CHECK_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Network
)

# The port policy is a header-only pure function set, so this target needs nothing beyond the
# shared object library every test already links.
songbird_add_qt_test(songbird_local_inbound_ports_tests local-inbound-ports
    SOURCES
        LocalInboundPortsTests.cpp
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
)

set(SONGBIRD_SPEED_TEST_SERVICE_INTERNAL_TEST_SOURCES
    SpeedTestServiceInternalTests.cpp
)

songbird_add_qt_test(songbird_speed_test_service_internal_tests speed-test-service-internal
    SOURCES
        ${SONGBIRD_SPEED_TEST_SERVICE_INTERNAL_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Network
)

set(SONGBIRD_SPEED_TEST_COORDINATOR_LOGIC_TEST_SOURCES
    SpeedTestCoordinatorLogicTests.cpp
    ../src/app/SpeedTestCoordinatorLogic.h
)

songbird_add_qt_test(songbird_speed_test_coordinator_logic_tests speed-test-coordinator-logic
    SOURCES
        ${SONGBIRD_SPEED_TEST_COORDINATOR_LOGIC_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

set(SONGBIRD_SUBSCRIPTION_SERVICE_TEST_SOURCES
    SubscriptionServiceTests.cpp
)

songbird_add_qt_test(songbird_subscription_service_tests subscription-service
    SOURCES
        ${SONGBIRD_SUBSCRIPTION_SERVICE_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

# Subscription order is presentation state that happens to live in the config file, so it is tested
# twice over: the pure move rules (which is where the edge cases are -- a selection already at an
# edge, a scattered selection, every row selected) and the service that persists the result. The
# service half is only reachable here because the repository is an interface.
set(SONGBIRD_SUBSCRIPTION_ORDER_TEST_SOURCES
    SubscriptionOrderTests.cpp
)

songbird_add_qt_test(songbird_subscription_order_tests subscription-order
    SOURCES
        ${SONGBIRD_SUBSCRIPTION_ORDER_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
)

# Tests NodeFingerprint dedup logic, ClashYamlBuilder output, ExportService
# URI/YAML/dedup operations, and round-trips through ClashProxyItemParser.
# ExportService and ShareUrlBuilder* live in SONGBIRD_SOURCES (not shared_objs),
# so list them explicitly here alongside the test file.
set(SONGBIRD_EXPORT_SERVICE_TEST_SOURCES
    ExportServiceTests.cpp
    ../src/services/ExportService.h
    ../src/services/ExportService.cpp
    ../src/subscription/ShareUrlBuilder.h
    ../src/subscription/ShareUrlBuilder.cpp
    ../src/subscription/ShareUrlBuilderSupport.h
    ../src/subscription/ShareUrlBuilderSupport.cpp
    ../src/subscription/ShareUrlProtocolBuilders.h
    ../src/subscription/ShareUrlProtocolBuilders.cpp
)

songbird_add_qt_test(songbird_export_service_tests export-service
    SOURCES
        ${SONGBIRD_EXPORT_SERVICE_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Network
)

# SubscriptionUpdateOrder decides the order the serial update loop walks the batch in: it spreads
# subscriptions sharing a host apart and defers the ones that keep failing. Pure permutation logic,
# so it gets its own small target instead of dragging in the network stack.
set(SONGBIRD_SUBSCRIPTION_UPDATE_ORDER_TEST_SOURCES
    SubscriptionUpdateOrderTests.cpp
)

songbird_add_qt_test(songbird_subscription_update_order_tests subscription-update-order
    SOURCES
        ${SONGBIRD_SUBSCRIPTION_UPDATE_ORDER_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
)

# TerminalProxyPolicy holds the decisions behind the terminal-proxy environment variables: the URL
# written, the default bypass list, and the "is this value ours?" checks. The registry write and the
# window broadcast cannot be unit tested, which is why those decisions live here instead.
set(SONGBIRD_TERMINAL_PROXY_POLICY_TEST_SOURCES
    TerminalProxyPolicyTests.cpp
)

songbird_add_qt_test(songbird_terminal_proxy_policy_tests terminal-proxy-policy
    SOURCES
        ${SONGBIRD_TERMINAL_PROXY_POLICY_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
)

# WindowsTerminalProxyService's registry contract. The key is injectable for the same reason
# WindowsSystemProxyService's is: a ctest run must not leave the developer's own terminal pointed at a
# port that is not listening, and the real key cannot be made to refuse a write. The in-process
# environment mirror and the WM_SETTINGCHANGE broadcast are not testable and are documented as such.
if(WIN32)
    set(SONGBIRD_WINDOWS_TERMINAL_PROXY_SERVICE_TEST_SOURCES
        WindowsTerminalProxyServiceTests.cpp
    )

    songbird_add_qt_test(songbird_windows_terminal_proxy_service_tests windows-terminal-proxy-service
        SOURCES
            ${SONGBIRD_WINDOWS_TERMINAL_PROXY_SERVICE_TEST_SOURCES}
        LIBRARIES
            Qt${QT_VERSION_MAJOR}::Test
    )
endif()

# LocationCatalog is the decision table for the location-grouped server view: which items exist
# and in what order, which countries fold where (HK -> the merged TW item, the rest -> Other),
# and manual override vs name inference. Pure logic, linked from songbird_shared_objs.
set(SONGBIRD_LOCATION_CATALOG_TEST_SOURCES
    LocationCatalogTests.cpp
)

songbird_add_qt_test(songbird_location_catalog_tests location-catalog
    SOURCES
        ${SONGBIRD_LOCATION_CATALOG_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
)

# The location half of the server filter: favorite shows favorited nodes regardless of location,
# location resolves override-before-name, and the modes hand the subscription filter back intact
# when cleared.
set(SONGBIRD_SERVER_FILTER_LOCATION_TEST_SOURCES
    ServerFilterProxyModelLocationTests.cpp
    ../src/ui/models/ServerFilterProxyModel.h
    ../src/ui/models/ServerFilterProxyModel.cpp
    ../src/ui/models/ServerTableModel.h
    ../src/ui/models/ServerTableModel.cpp
)

songbird_add_qt_test(songbird_server_filter_location_tests server-filter-location
    SOURCES
        ${SONGBIRD_SERVER_FILTER_LOCATION_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

# The empty-state decision is pure: it turns "is there a subscription on record" plus the row
# counts into the one state the panel renders. Split out from MainWindowTests because the bug
# it pins (an enabled subscription with no nodes looked like a fresh install) is a decision, not
# a widget, and every branch is cheaper to assert here than through a shown window.
set(SONGBIRD_EMPTY_STATE_POLICY_TEST_SOURCES
    ServerEmptyStatePolicyTests.cpp
)

songbird_add_qt_test(songbird_server_empty_state_policy_tests server-empty-state-policy
    SOURCES
        ${SONGBIRD_EMPTY_STATE_POLICY_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
)

# The refresh time is shown in two places (a tab tooltip and a subscriptions-table column) and is
# derived from two numbers, so both derivations live in one pure unit that can be asserted at the
# boundaries: minutes vs "just now", and a timestamp in the future from a config written by a clock
# that is ahead. The failure attribution is here too, because it is the same question asked of a
# batch message -- which subscription does this line belong to.
set(SONGBIRD_SUBSCRIPTION_UPDATE_TIME_TEST_SOURCES
    SubscriptionUpdateTimeTests.cpp
)

songbird_add_qt_test(songbird_subscription_update_time_tests subscription-update-time
    SOURCES
        ${SONGBIRD_SUBSCRIPTION_UPDATE_TIME_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
)

# Drives SubscriptionUpdateService through a local TCP stub server to cover the
# conditional-GET (ETag/Last-Modified), 304 short-circuit, retry back-off, and
# fail-streak paths without making real network requests.
set(SONGBIRD_SUBSCRIPTION_UPDATE_SERVICE_TEST_SOURCES
    SubscriptionUpdateServiceTests.cpp
)

songbird_add_qt_test(songbird_subscription_update_service_tests subscription-update-service
    SOURCES
        ${SONGBIRD_SUBSCRIPTION_UPDATE_SERVICE_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Network
)

set(SONGBIRD_SUBSCRIPTION_WORKFLOW_COORDINATOR_TEST_SOURCES
    SubscriptionWorkflowCoordinatorTests.cpp
    ../src/app/SubscriptionWorkflowCoordinator.h
    ../src/app/SubscriptionWorkflowCoordinator.cpp
    ../src/app/SubscriptionImportFailure.h
    ../src/app/SubscriptionImportFailure.cpp
    ../src/subscription/SubscriptionUrlImportService.cpp
)

songbird_add_qt_test(songbird_subscription_workflow_coordinator_tests subscription-workflow-coordinator
    SOURCES
        ${SONGBIRD_SUBSCRIPTION_WORKFLOW_COORDINATOR_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Network
)

set(SONGBIRD_SUBSCRIPTION_URL_IMPORT_SERVICE_TEST_SOURCES
    SubscriptionUrlImportServiceTests.cpp
    ../src/subscription/SubscriptionUrlImportService.h
    ../src/subscription/SubscriptionUrlImportService.cpp
)

songbird_add_qt_test(songbird_subscription_url_import_service_tests subscription-url-import-service
    SOURCES
        ${SONGBIRD_SUBSCRIPTION_URL_IMPORT_SERVICE_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
)

set(SONGBIRD_ROUTING_SERVICE_TEST_SOURCES
    RoutingServiceTests.cpp
    ../src/services/RoutingService.h
    ../src/services/RoutingService.cpp
)

songbird_add_qt_test(songbird_routing_service_tests routing-service
    SOURCES
        ${SONGBIRD_ROUTING_SERVICE_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

set(SONGBIRD_SYSTEM_PROXY_MODE_TEST_SOURCES
    SystemProxyModeTests.cpp
)

songbird_add_qt_test(songbird_system_proxy_mode_tests system-proxy-mode
    SOURCES
        ${SONGBIRD_SYSTEM_PROXY_MODE_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

# The ownership rules -- "did *we* change the system proxy?" -- plus the snapshot's three-state
# contract. Both are pure logic, which is the point: the defect they were extracted from was a
# boolean that had the wrong operator, and it was invisible because it sat inside a teardown
# routine that could only be reached by failing a real startup.
set(SONGBIRD_SYSTEM_PROXY_OWNERSHIP_TEST_SOURCES
    SystemProxyOwnershipPolicyTests.cpp
)

songbird_add_qt_test(songbird_system_proxy_ownership_tests system-proxy-ownership
    SOURCES
        ${SONGBIRD_SYSTEM_PROXY_OWNERSHIP_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
)

# LogSeverity decides the marker the information panel prints in front of every
# line, and logSeverityFromCoreOutput reads the level a core already printed in
# its own line. Both are pure string logic over three cores' log formats, so they
# get a target of their own instead of dragging in the panel.
#
# Only the header is listed: LogSeverity.cpp is in SONGBIRD_SHARED_SOURCES, and
# every test target already links songbird_shared_objs, so compiling it here as
# well would define logSeverityMarker twice.
set(SONGBIRD_LOG_SEVERITY_TEST_SOURCES
    LogSeverityTests.cpp
    ../src/common/LogSeverity.h
)

songbird_add_qt_test(songbird_log_severity_tests log-severity
    SOURCES
        ${SONGBIRD_LOG_SEVERITY_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

# The file the panel's lines are also appended to. The two rules that matter --
# rotation within a day, and which files retention is allowed to delete -- are pure
# functions over file names, and the writer takes both its directory and its clock
# as parameters, so every case runs against a temporary directory with a clock the
# test moves by hand rather than against the real application data directory.
#
# Only the header is listed, for the same reason as above: LogFileWriter.cpp is in
# SONGBIRD_SHARED_SOURCES, and every test target already links songbird_shared_objs.
set(SONGBIRD_LOG_FILE_WRITER_TEST_SOURCES
    LogFileWriterTests.cpp
    ../src/common/LogFileWriter.h
)

songbird_add_qt_test(songbird_log_file_writer_tests log-file-writer
    SOURCES
        ${SONGBIRD_LOG_FILE_WRITER_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

# The one-time move out of the doubled legacy data directory
# (SongBird/SongBird). Both directories are parameters, so every case runs
# against temporary directories; the rules under test are never-overwrite,
# unknown files stay, and a second run is a no-op.
songbird_add_qt_test(songbird_app_data_migration_tests app-data-migration
    SOURCES
        AppDataMigrationTests.cpp
        ../src/common/AppDataMigration.h
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
)

# Repeated core log lines collapse by fingerprint before they reach the panel
# and the log file. The clock is injected, so the minute window is moved by
# hand instead of waited out.
songbird_add_qt_test(songbird_core_log_aggregator_tests core-log-aggregator
    SOURCES
        CoreLogAggregatorTests.cpp
        ../src/common/CoreLogAggregator.h
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
)

# Download integrity: GitHub digest parsing, byte verification, and the
# candidate ordering that anchors metadata to the origin while packages stay
# mirror-first.
songbird_add_qt_test(songbird_download_integrity_tests download-integrity
    SOURCES
        DownloadIntegrityTests.cpp
        ../src/common/DownloadIntegrity.h
        ../src/common/GitHubMirrorHelper.h
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
)

# Core control API: the pure Clash-API parsers (selector `now`, /traffic
# rates, /connections totals), the loopback endpoint generator, and the
# showRealtimeTraffic state round-trip.
songbird_add_qt_test(songbird_core_control_api_tests core-control-api
    SOURCES
        CoreControlApiTests.cpp
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Network
)

# Three-way config merge: the UI thread and background subscription workers
# save from independent snapshots, and neither may revert the other's
# changes. Includes the repository-level concurrent-writer scenario and the
# relaunch --config pinning helper.
songbird_add_qt_test(songbird_json_three_way_merge_tests json-three-way-merge
    SOURCES
        JsonThreeWayMergeTests.cpp
        ../src/common/JsonThreeWayMerge.h
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
)

# StartupSequencer is the abort-on-failure primitive AppBootstrap::run() drives its startup
# tail through, and decideStartupWindowAction is the tray-less fallback branch that used to be
# an untested nested if inside run(). Both are pure and dependency-free, so they get a target of
# their own rather than dragging in the whole AppBootstrap link chain.
set(SONGBIRD_STARTUP_SEQUENCER_TEST_SOURCES
    StartupSequencerTests.cpp
    ../src/common/StartupSequencer.h
    ../src/app/StartupBanner.h
    ../src/app/StartupCorePromptPolicy.h
    ../src/app/StartupWindowPolicy.h
)

songbird_add_qt_test(songbird_startup_sequencer_tests startup-sequencer
    SOURCES
        ${SONGBIRD_STARTUP_SEQUENCER_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

# ProxyCrashRestartPolicy.cpp used to be compiled only as a member of
# SONGBIRD_PROXY_RUNTIME_TEST_DEPENDENCIES, where no test case ever referenced it -- so it
# linked into two binaries and asserted nothing. It is pure decision logic with no I/O, so it
# gets a small target of its own rather than dragging in the ProxySession chain.
set(SONGBIRD_PROXY_CRASH_RESTART_POLICY_TEST_SOURCES
    ProxyCrashRestartPolicyTests.cpp
)

songbird_add_qt_test(songbird_proxy_crash_restart_policy_tests proxy-crash-restart-policy
    SOURCES
        ${SONGBIRD_PROXY_CRASH_RESTART_POLICY_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

# ProxyHealthWatchPolicy is the decision table behind the main app's node health watch, the same
# shape as ProxyCrashRestartPolicy above and split out for the same reason: ProxySession owns the
# timer and the probe, the policy owns only the decision. It is pure, so it gets a small target of
# its own rather than dragging in the ProxySession chain.
set(SONGBIRD_PROXY_HEALTH_WATCH_POLICY_TEST_SOURCES
    ProxyHealthWatchPolicyTests.cpp
)

# The health watch's dispatch contract. Its cases pin the pooled-probe-thread
# property that the 24-hour memory investigation made load-bearing: a fresh
# thread per 30 s probe retained memory at up to ~40 MB/hour against a dead
# node on the shipped static-Qt build, so the one-thread-for-the-watch
# shape is now part of the class's contract rather than an implementation
# detail.
set(SONGBIRD_PROXY_HEALTH_WATCHDOG_TEST_SOURCES
    ProxyHealthWatchdogTests.cpp
)

songbird_add_qt_test(songbird_proxy_health_watchdog_tests proxy-health-watchdog
    SOURCES
        ${SONGBIRD_PROXY_HEALTH_WATCHDOG_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Network
)

songbird_add_qt_test(songbird_proxy_health_watch_policy_tests proxy-health-watch-policy
    SOURCES
        ${SONGBIRD_PROXY_HEALTH_WATCH_POLICY_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

set(SONGBIRD_USER_AGENT_TEST_SOURCES
    UserAgentTests.cpp
)

songbird_add_qt_test(songbird_user_agent_tests user-agent
    SOURCES
        ${SONGBIRD_USER_AGENT_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

set(SONGBIRD_UI_LANGUAGE_TEST_SOURCES
    UiLanguageTests.cpp
    ../src/common/UiLanguage.h
    ../src/common/DialogUtils.h
)

songbird_add_qt_test(songbird_ui_language_tests ui-language
    SOURCES
        ${SONGBIRD_UI_LANGUAGE_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)


set(SONGBIRD_APP_UPDATE_SERVICE_TEST_SOURCES
    AppUpdateServiceTests.cpp
    ../src/services/AppUpdateService.h
    ../src/services/AppUpdateService.cpp
    ../src/services/AppUpdateReleaseMetadata.h
    ../src/services/AppUpdateReleaseMetadata.cpp
    ../src/common/GitHubMirrorHelper.h
    ../src/common/GitHubUrls.h
)

songbird_add_qt_test(songbird_app_update_service_tests app-update-service
    SOURCES
        ${SONGBIRD_APP_UPDATE_SERVICE_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Network
)

set(SONGBIRD_APP_UPDATE_CHECK_COORDINATOR_TEST_SOURCES
    AppUpdateCheckCoordinatorTests.cpp
    ../src/app/AppUpdateCheckCoordinator.h
    ../src/app/AppUpdateCheckCoordinator.cpp
    ../src/app/AppUpdateCheckPresentation.h
    ../src/app/AppUpdateCheckPresentation.cpp
    ../src/app/AppUpdateInstallOutcome.h
    ../src/app/AppUpdateInstallOutcome.cpp
    ../src/services/CoreUpdateVersion.h
    ../src/services/AppUpdateService.h
    ../src/services/AppUpdateService.cpp
    ../src/services/AppUpdateReleaseMetadata.h
    ../src/services/AppUpdateReleaseMetadata.cpp
    ../src/common/GitHubMirrorHelper.h
    ../src/common/GitHubUrls.h
)

songbird_add_qt_test(songbird_app_update_check_coordinator_tests app-update-check-coordinator
    SOURCES
        ${SONGBIRD_APP_UPDATE_CHECK_COORDINATOR_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Network
)



set(SONGBIRD_CORE_UPDATE_SERVICE_TEST_SOURCES
    CoreUpdateServiceTests.cpp
)

songbird_add_qt_test(songbird_core_update_service_tests core-update-service
    SOURCES
        ${SONGBIRD_CORE_UPDATE_SERVICE_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Network
)

set(SONGBIRD_GEO_RESOURCE_UPDATE_SERVICE_TEST_SOURCES
    GeoResourceUpdateServiceTests.cpp
)

songbird_add_qt_test(songbird_geo_resource_update_service_tests geo-resource-update-service
    SOURCES
        ${SONGBIRD_GEO_RESOURCE_UPDATE_SERVICE_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Network
)

set(SONGBIRD_SUBSCRIPTION_PARSER_TEST_SOURCES
    SubscriptionParserTests.cpp
)

songbird_add_qt_test(songbird_subscription_parser_tests subscription-parser
    SOURCES
        ${SONGBIRD_SUBSCRIPTION_PARSER_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Network
)

# The subscription URL policy (https always, http loopback-only) is a pure function
# on the import text parser, so it is tested directly here. The service-level
# enforcement in downloadText is covered by subscription-update-service.
set(SONGBIRD_SUBSCRIPTION_IMPORT_TEXT_PARSER_TEST_SOURCES
    SubscriptionImportTextParserTests.cpp
)

songbird_add_qt_test(songbird_subscription_import_text_parser_tests subscription-import-text-parser
    SOURCES
        ${SONGBIRD_SUBSCRIPTION_IMPORT_TEXT_PARSER_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
)

set(SONGBIRD_SERVER_SERVICE_TEST_SOURCES
    ServerServiceTests.cpp
)

songbird_add_qt_test(songbird_server_service_tests server-service
    SOURCES
        ${SONGBIRD_SERVER_SERVICE_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

set(SONGBIRD_PROTOCOL_CORE_COMPAT_TEST_SOURCES
    ProtocolCoreCompatTests.cpp
)

songbird_add_qt_test(songbird_protocol_core_compat_tests protocol-core-compat
    SOURCES
        ${SONGBIRD_PROTOCOL_CORE_COMPAT_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
)

set(SONGBIRD_END_TO_END_SMOKE_TEST_SOURCES
    EndToEndSmokeTests.cpp
    ../src/common/GitHubMirrorHelper.h
    ../src/common/GitHubUrls.h
    ../src/runtime/CoreLifecycleService.h
    ../src/runtime/CoreLifecycleService.cpp
    ../src/runtime/TunCompatCoreRequirement.h
    ../src/services/SpeedTestServiceInternal.h
    ../src/ui/dialogs/SubscriptionSettingsPageWidget.h
    ../src/ui/dialogs/SubscriptionSettingsPageWidget.cpp
)

songbird_add_qt_test(songbird_end_to_end_smoke_tests end-to-end-smoke
    SOURCES
        ${SONGBIRD_END_TO_END_SMOKE_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Network
        Qt${QT_VERSION_MAJOR}::Svg
    TEST_LABELS "smoke"
    TEST_TIMEOUT 7200
    TEST_ENVIRONMENT "QT_QPA_PLATFORM=${SONGBIRD_TEST_QPA_PLATFORM}\;QTEST_FUNCTION_TIMEOUT=7200000"
)


# The long-uptime memory soak: each case drives one of the app's periodic
# workloads (log append, core output, table refresh, runtime-state apply,
# probe-style QNetworkAccessManager churn, config serialization, subscription
# parse, themed icons) in a tight loop and reports committed growth between
# warmup and end, failing only when retention scales with iterations.
#
# Smoke-labelled for the same reason as the end-to-end suite -- the PR gate's
# `ctest -LE smoke` skips it -- but unlike that one it needs no network and no
# cores; run it manually when a 24-hour memory report lands.
set(SONGBIRD_MEMORY_SOAK_TEST_SOURCES
    MemorySoakTests.cpp
    ../src/subscription/ShareUrlBuilder.h
    ../src/subscription/ShareUrlBuilder.cpp
    ../src/subscription/ShareUrlProtocolBuilders.h
    ../src/subscription/ShareUrlProtocolBuilders.cpp
    ../src/subscription/ShareUrlBuilderSupport.h
    ../src/subscription/ShareUrlBuilderSupport.cpp
    ../src/third_party/qrcodegen/qrcodegen.hpp
    ../src/third_party/qrcodegen/qrcodegen.cpp
    ../src/ui/mainwindow/MainWindow.h
    ../src/ui/mainwindow/MainWindow.cpp
    ../src/ui/mainwindow/LogPanelWidget.h
    ../src/ui/mainwindow/LogPanelWidget.cpp
    ../src/ui/mainwindow/LogPanelSupport.h
    ../src/ui/mainwindow/LogPanelSupport.cpp
    ../src/ui/mainwindow/BackgroundTaskActionsController.h
    ../src/ui/mainwindow/BackgroundTaskActionsController.cpp
    ../src/ui/mainwindow/RoutingModeController.h
    ../src/ui/mainwindow/RoutingModeController.cpp
    ../src/ui/mainwindow/SubscriptionViewSupport.h
    ../src/ui/mainwindow/SubscriptionViewSupport.cpp
    ../src/ui/mainwindow/SubscriptionViewController.h
    ../src/ui/mainwindow/SubscriptionViewController.cpp
    ../src/ui/mainwindow/LocationTabBar.h
    ../src/ui/mainwindow/LocationTabBar.cpp
    ../src/ui/mainwindow/ServerWorkspaceWidget.h
    ../src/ui/mainwindow/ServerWorkspaceWidget.cpp
    ../src/ui/mainwindow/ServerEmptyStatePolicy.h
    ../src/ui/mainwindow/ServerTableEmptyStateWidget.h
    ../src/ui/mainwindow/ServerTableEmptyStateWidget.cpp
    ../src/ui/mainwindow/MainWindowShortcutController.h
    ../src/ui/mainwindow/MainWindowShortcutController.cpp
    ../src/ui/mainwindow/MainWindowTitleSupport.h
    ../src/ui/mainwindow/MainWindowTitleSupport.cpp
    ../src/ui/mainwindow/MainWindowToolbarActions.h
    ../src/ui/mainwindow/MainWindowToolbarActions.cpp
    ../src/ui/dialogs/ShortcutsCheatSheetDialog.h
    ../src/ui/dialogs/ShortcutsCheatSheetDialog.cpp
    ../src/ui/mainwindow/MainWindowConfigState.h
    ../src/ui/mainwindow/MainWindowConfigState.cpp
    ../src/ui/mainwindow/MainWindowServerSelectionSupport.h
    ../src/ui/mainwindow/MainWindowServerSelectionSupport.cpp
    ../src/ui/mainwindow/WindowLayoutStateSupport.h
    ../src/ui/mainwindow/WindowLayoutStateSupport.cpp
    ../src/ui/mainwindow/WindowLayoutStateController.h
    ../src/ui/mainwindow/WindowLayoutStateController.cpp
    ../src/ui/mainwindow/ServerListController.h
    ../src/ui/mainwindow/ServerListController.cpp
    ../src/ui/mainwindow/SharePanelWidget.h
    ../src/ui/mainwindow/SharePanelWidget.cpp
    ../src/ui/mainwindow/StartupOverlayWidget.h
    ../src/ui/mainwindow/StartupOverlayWidget.cpp
    ../src/ui/mainwindow/ProxyToolbarController.h
    ../src/ui/mainwindow/ProxyToolbarController.cpp
    ../src/ui/mainwindow/ServerSelectionController.h
    ../src/ui/mainwindow/ServerSelectionController.cpp
    ../src/ui/mainwindow/ServerActionsController.h
    ../src/ui/mainwindow/ServerActionsController.cpp
    ../src/ui/mainwindow/StatusBarSupport.h
    ../src/ui/mainwindow/StatusBarSupport.cpp
    ../src/ui/mainwindow/StatusBarController.h
    ../src/ui/mainwindow/StatusBarController.cpp
    ../src/ui/mainwindow/ToolbarWidgets.h
    ../src/ui/mainwindow/ToolbarWidgets.cpp
    ../src/ui/mainwindow/LogItemDelegate.h
    ../src/ui/mainwindow/LogItemDelegate.cpp
    ../src/ui/mainwindow/ServerTableView.h
    ../src/ui/mainwindow/ServerTableView.cpp
    ../src/ui/tray/TrayMenuSupport.h
    ../src/ui/tray/TrayMenuSupport.cpp
    ../src/ui/models/LogFilterProxyModel.h
    ../src/ui/models/LogFilterProxyModel.cpp
    ../src/ui/models/LogListModel.h
    ../src/ui/models/LogListModel.cpp
    ../src/ui/models/ServerFilterProxyModel.h
    ../src/ui/models/ServerFilterProxyModel.cpp
    ../src/ui/models/ServerTableModel.h
    ../src/ui/models/ServerTableModel.cpp
    ../src/ui/models/ServerTableResultStyle.h
    ../src/ui/qr/QrCodeRenderer.h
    ../src/ui/qr/QrCodeRenderer.cpp
    ../src/resources/toolbar_icons.qrc
)

songbird_add_qt_test(songbird_memory_soak_tests memory-soak
    SOURCES
        ${SONGBIRD_MEMORY_SOAK_TEST_SOURCES}
    LIBRARIES
        Qt${QT_VERSION_MAJOR}::Test
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Network
        Qt${QT_VERSION_MAJOR}::Svg
    TEST_LABELS "smoke"
    TEST_TIMEOUT 3600
    TEST_ENVIRONMENT "QT_QPA_PLATFORM=${SONGBIRD_TEST_QPA_PLATFORM}\;QTEST_FUNCTION_TIMEOUT=3600000"
)

if(WIN32)
    target_link_libraries(songbird_memory_soak_tests
        PRIVATE
            psapi
    )
endif()
if(WIN32)
    target_link_libraries(songbird_end_to_end_smoke_tests
        PRIVATE
            wininet
    )
endif()
