# Qt 6 GUI. Dual-pane Commander; local panel backed by the ported engine via enginebridge.

find_package(Qt6 COMPONENTS Widgets Network Xml QUIET)

if(NOT Qt6_FOUND)
  message(WARNING "Qt6 not found; skipping ui-qt target. brew install qt, then re-run cmake "
                  "with -DCMAKE_PREFIX_PATH=$(brew --prefix qt).")
  return()
endif()

set(CMAKE_AUTOMOC ON)

# enginebridge: the ONLY UI code compiled with engine flags (-fshort-wchar -fms-extensions via
# winscpcore_flags). Exposes a clean std-only header to the Qt code. It now pulls the SSH-side
# engine headers (Terminal/SecureShell -> PuTTY), so it needs the putty include set + WINSCP
# define and the genprops shadow headers (like the winscpcore_ssh group).
add_library(enginebridge STATIC enginebridge.cpp rclonefs.cpp ../rclone/rclonedaemon.cpp)
add_dependencies(enginebridge winscpcore_genheaders)
target_link_libraries(enginebridge PRIVATE winscpcore_flags)
target_compile_definitions(enginebridge PRIVATE WINSCP)
target_include_directories(enginebridge PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(enginebridge PRIVATE
  ${CMAKE_SOURCE_DIR}/putty/include ${CMAKE_SOURCE_DIR}/../source/putty)

find_package(OpenSSL REQUIRED)

# The Qt app — normal flags (QString/4-byte wchar_t); never sees engine/rtlcompat headers. It
# whole-archive links the engine (global ctors + cross-refs), the headless Interface stubs, and
# the PuTTY libs — same set as the winscp-harness.
set(WINSCP_ICNS ${CMAKE_CURRENT_SOURCE_DIR}/winscp.icns)
set(CMAKE_AUTORCC ON)
# Single source of truth for the app version (shown in About + baked into the bundle).
set(FREESCP_VERSION "1.0.0")
set(FREESCP_BASE_VERSION "0.7.0")
set(FREESCP_BUILD "" CACHE STRING "Numeric package build ID (default: configure time UTC)")
if(FREESCP_BUILD STREQUAL "")
  string(TIMESTAMP FREESCP_BUILD "%s" UTC)
endif()
if(NOT FREESCP_BUILD MATCHES "^[1-9][0-9]*$")
  message(FATAL_ERROR "Expected a positive numeric FreeSCP build ID")
endif()
# The isolated packaging VM gets git archive, without the checkout metadata.
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/revision.txt" FREESCP_REVISION LIMIT_COUNT 1)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../../.git")
  execute_process(COMMAND git rev-parse HEAD WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    OUTPUT_VARIABLE FREESCP_REVISION OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
endif()
string(LENGTH "${FREESCP_REVISION}" rev_length)
if(rev_length EQUAL 40 AND FREESCP_REVISION MATCHES "^[a-f0-9]+$")
  string(SUBSTRING "${FREESCP_REVISION}" 0 12 FREESCP_REVISION)
else()
  set(FREESCP_REVISION "")
endif()
set(FREESCP_BUILD_CHANNEL "Stable" CACHE STRING "Installed package channel")
if(NOT FREESCP_BUILD_CHANNEL MATCHES "^(Stable|Beta|Dev)$")
  message(FATAL_ERROR "Unsupported FreeSCP build channel")
endif()
set(FREESCP_UPDATE_KEY "" CACHE STRING "Fork Ed25519 public key as 64 hexadecimal digits")
string(LENGTH "${FREESCP_UPDATE_KEY}" pinLength)
if(NOT FREESCP_UPDATE_KEY STREQUAL "" AND (NOT pinLength EQUAL 64 OR NOT FREESCP_UPDATE_KEY MATCHES "^[0-9a-fA-F]+$"))
  message(FATAL_ERROR "Invalid update verification key")
endif()
string(TIMESTAMP FREESCP_DATE "%Y-%m-%d" UTC)
configure_file(buildinfo.h.in buildinfo.h @ONLY)
include_directories("${CMAKE_CURRENT_BINARY_DIR}")
add_executable(winscp-qt MACOSX_BUNDLE main.cpp updatecheck.cpp cloudstorage.cpp logindialog.cpp transferdialog.cpp finddialog.cpp diffview.cpp
  syncdialog.cpp syncadapters.cpp
  webhooks.cpp clisync.cpp clitransfer.cpp icons.cpp propsdialog.cpp keepuptodate.cpp editor.cpp secrets.cpp keychain.cpp resources.qrc ${WINSCP_ICNS})
target_compile_definitions(winscp-qt PRIVATE FREESCP_VERSION="${FREESCP_VERSION}")
if(APPLE)
  set_source_files_properties(${WINSCP_ICNS} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  set_target_properties(winscp-qt PROPERTIES
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/FreeSCP.plist.in"
    MACOSX_BUNDLE_ICON_FILE winscp.icns
    MACOSX_BUNDLE_BUNDLE_NAME "FreeSCP"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.freescp.app"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${FREESCP_VERSION}"
    MACOSX_BUNDLE_BUNDLE_VERSION "${FREESCP_BUILD}")
endif()
# Whole-archive the engine archives (macOS -force_load / GNU-lld --whole-archive). macOS unchanged.
foreach(lib winscpcore winscp_harness puttycore puttyplatform)
  if(APPLE)
    target_link_options(winscp-qt PRIVATE -Wl,-force_load,$<TARGET_FILE:${lib}>)
  else()
    target_link_options(winscp-qt PRIVATE "SHELL:-Wl,--whole-archive $<TARGET_FILE:${lib}> -Wl,--no-whole-archive")
  endif()
endforeach()
add_library(terminalpty STATIC terminalpty.cpp)
target_link_libraries(winscp-qt PRIVATE terminalpty)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  target_link_libraries(terminalpty PUBLIC util)
endif()
target_link_libraries(winscp-qt PRIVATE
  Qt6::Widgets Qt6::Network Qt6::Xml enginebridge
  winscpcore winscp_harness puttycore puttyplatform rtlcompat
  neon expat libs3                        # Phase 4: WebDAV + S3 deps, on-demand
  winscpfilezilla                         # Phase 8: FTP backend
  OpenSSL::SSL OpenSSL::Crypto)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  find_package(Qt6 REQUIRED COMPONENTS DBus)
  target_sources(winscp-qt PRIVATE screenlock.h syncalerts.h linuxdesktop.h)
  include(GNUInstallDirs)
  install(TARGETS winscp-qt RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  install(FILES FreeSCP.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
  install(FILES ../../icon.png DESTINATION ${CMAKE_INSTALL_DATADIR}/pixmaps RENAME freescp.png)
  target_link_libraries(winscp-qt PRIVATE Qt6::DBus)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(LIBSECRET REQUIRED IMPORTED_TARGET libsecret-1)
  target_link_libraries(winscp-qt PRIVATE PkgConfig::LIBSECRET)
endif()
if(APPLE)
  enable_language(OBJCXX)
  set(intent_archs ${CMAKE_OSX_ARCHITECTURES})
  if(NOT intent_archs)
    set(intent_archs ${CMAKE_SYSTEM_PROCESSOR})
  endif()
  set(intent_object "${CMAKE_CURRENT_BINARY_DIR}/Actions.o")
  add_custom_command(OUTPUT "${intent_object}"
    COMMAND /bin/bash "${CMAKE_CURRENT_SOURCE_DIR}/shortcuts/compile.sh"
      "${CMAKE_CURRENT_SOURCE_DIR}/shortcuts/Actions.swift" "${intent_object}" ${intent_archs}
    DEPENDS shortcuts/Actions.swift shortcuts/compile.sh VERBATIM)
  # One producer even when parallel Make builds the app and UI tests together.
  add_custom_target(FreeSCPIntents DEPENDS "${intent_object}")
  add_dependencies(winscp-qt FreeSCPIntents)
  target_sources(winscp-qt PRIVATE "${intent_object}")
  execute_process(COMMAND xcrun --find swiftc OUTPUT_VARIABLE swiftc OUTPUT_STRIP_TRAILING_WHITESPACE)
  get_filename_component(swift_bin "${swiftc}" DIRECTORY)
  target_link_options(winscp-qt PRIVATE "-L${swift_bin}/../lib/swift/macosx"
    "-L${CMAKE_OSX_SYSROOT}/usr/lib/swift" "-Wl,-rpath,/usr/lib/swift")
  set(metadata "${CMAKE_CURRENT_SOURCE_DIR}/shortcuts/Metadata.appintents")
  set_property(TARGET winscp-qt APPEND PROPERTY LINK_DEPENDS
    "${metadata}/version.json" "${metadata}/extract.actionsdata")
  add_custom_command(TARGET winscp-qt POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${metadata}"
      "$<TARGET_BUNDLE_DIR:winscp-qt>/Contents/Resources/Metadata.appintents" VERBATIM)
  add_subdirectory(share)
  add_dependencies(winscp-qt FreeSCPShare)
  set_property(TARGET winscp-qt APPEND PROPERTY LINK_DEPENDS "$<TARGET_FILE:FreeSCPShare>")
  add_custom_command(TARGET winscp-qt POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "$<TARGET_BUNDLE_DIR:FreeSCPShare>"
      "$<TARGET_BUNDLE_DIR:winscp-qt>/Contents/PlugIns/FreeSCPShare.appex" VERBATIM)
  target_sources(winscp-qt PRIVATE macservices.mm)
  set_source_files_properties(macservices.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
  target_sources(winscp-qt PRIVATE dockprogress.mm)
  set_source_files_properties(dockprogress.mm tests/dockcapture.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
  target_sources(winscp-qt PRIVATE lanaccess.mm sessionauth.mm finderdrag.mm quicklook.mm systemtype.mm localtrash.mm)
  set_source_files_properties(lanaccess.mm sessionauth.mm finderdrag.mm quicklook.mm systemtype.mm localtrash.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
  set_target_properties(winscp-qt PROPERTIES OBJCXX_STANDARD 17)
  target_link_libraries(winscp-qt PRIVATE "-framework Network" "-framework UniformTypeIdentifiers" "-framework Quartz" "-framework AppKit" "-framework Security" "-framework CoreFoundation" "-framework LocalAuthentication" "-framework ServiceManagement")
  target_sources(winscp-qt PRIVATE transfernotifications.mm)
  set_source_files_properties(transfernotifications.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
  target_link_libraries(winscp-qt PRIVATE "-framework UserNotifications")
  set(FREESCP_SIGN_IDENTITY "" CACHE STRING "Optional local macOS code signing identity")
  if(FREESCP_SIGN_IDENTITY)
    # Keep the designated application identity stable for the macOS Keychain even for local
    # development builds. Without this, CMake's linker-generated ad-hoc signature identifies the
    # executable as `winscp-qt` and macOS asks for the login-keychain password again after rebuilds.
    add_custom_command(TARGET winscp-qt POST_BUILD
      COMMAND /usr/bin/codesign --force --sign "${FREESCP_SIGN_IDENTITY}"
              --entitlements "${CMAKE_CURRENT_SOURCE_DIR}/share/share.entitlements"
              "$<TARGET_BUNDLE_DIR:winscp-qt>/Contents/PlugIns/FreeSCPShare.appex"
      COMMAND /usr/bin/codesign --force
              --sign "${FREESCP_SIGN_IDENTITY}"
              --identifier org.freescp.app
              --entitlements "${CMAKE_CURRENT_SOURCE_DIR}/freescp.entitlements"
              "${CMAKE_CURRENT_BINARY_DIR}/winscp-qt.app"
      VERBATIM)
  endif()
endif()

# Command-line driver for the engine bridge (no Qt): the end-to-end feature tests
# (native/scripts/e2e-features.sh) use it to exercise connection options, authentication prompts,
# transfer settings, find and size calculation through the same API the GUI calls.
add_executable(freescp-bridge-cli tests/bridgecli.cpp tests/keyppk.c)
# keyppk.c is PuTTY C code: build it the way puttycore builds its own files.
set_source_files_properties(tests/keyppk.c PROPERTIES
  COMPILE_DEFINITIONS "WINSCP;MPEXT;NDEBUG"
  COMPILE_OPTIONS "-include;platform.h;-std=gnu11;-w")
foreach(lib winscpcore winscp_harness puttycore puttyplatform)
  if(APPLE)
    target_link_options(freescp-bridge-cli PRIVATE -Wl,-force_load,$<TARGET_FILE:${lib}>)
  else()
    target_link_options(freescp-bridge-cli PRIVATE "SHELL:-Wl,--whole-archive $<TARGET_FILE:${lib}> -Wl,--no-whole-archive")
  endif()
endforeach()
target_link_libraries(freescp-bridge-cli PRIVATE
  enginebridge
  winscpcore winscp_harness puttycore puttyplatform rtlcompat
  neon expat libs3 winscpfilezilla
  OpenSSL::SSL OpenSSL::Crypto)

# Pure UI logic (no Qt, no engine): text comparison and Compare Directories, with unit tests.
add_library(uilogic STATIC textdiff.cpp)
target_include_directories(uilogic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(uilogic PROPERTIES AUTOMOC OFF)
add_executable(test_uilogic tests/logic_test.cpp)
target_link_libraries(test_uilogic PRIVATE uilogic)
set_target_properties(test_uilogic PROPERTIES AUTOMOC OFF)
add_test(NAME uilogic COMMAND test_uilogic)
add_library(syncplanner STATIC syncplanner.cpp localplanner.cpp)
add_executable(test_syncplanner tests/syncplanner_test.cpp)
add_executable(test_localplanner tests/localplanner_test.cpp)
set_target_properties(syncplanner test_syncplanner test_localplanner PROPERTIES AUTOMOC OFF)
target_link_libraries(test_localplanner PRIVATE syncplanner)
add_test(NAME localplanner COMMAND test_localplanner)
target_link_libraries(test_syncplanner PRIVATE syncplanner)
add_test(NAME syncplanner COMMAND test_syncplanner)
add_library(synchistory STATIC synchistory.cpp)
target_link_libraries(synchistory PUBLIC Qt6::Core)
add_executable(test_synchistory tests/synchistory_test.cpp)
target_link_libraries(test_synchistory PRIVATE synchistory)
add_test(NAME synchistory COMMAND test_synchistory)
add_library(preview STATIC preview.cpp)
target_link_libraries(preview PUBLIC Qt6::Widgets)
if(APPLE)
  target_link_libraries(preview PRIVATE "-framework CoreGraphics" "-framework CoreFoundation")
else()
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(POPPLER REQUIRED IMPORTED_TARGET poppler-cpp)
  target_link_libraries(preview PRIVATE PkgConfig::POPPLER)
endif()
target_link_libraries(winscp-qt PRIVATE preview)
add_executable(test_preview tests/preview_test.cpp)
target_link_libraries(test_preview PRIVATE preview)
add_test(NAME preview COMMAND test_preview)
set_tests_properties(preview PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_library(synccore STATIC syncsession.cpp syncoptions.cpp localsync.cpp historyadapters.cpp)
target_link_libraries(synccore PUBLIC Qt6::Core syncplanner synchistory)
find_package(Threads REQUIRED)
add_executable(test_rclone ../rclone/tests/rclone_test.cpp ../rclone/rclonedaemon.cpp)
target_link_libraries(test_rclone PRIVATE Threads::Threads)
add_test(NAME rclone COMMAND test_rclone)
add_executable(test_localsync tests/localsync_test.cpp)
target_link_libraries(test_localsync PRIVATE synccore)
add_test(NAME localsync COMMAND test_localsync)
add_library(prefixcomparison STATIC prefixcomparison.cpp)
add_executable(test_prefixcomparison tests/prefixcomparison_test.cpp)
set_target_properties(prefixcomparison test_prefixcomparison PROPERTIES AUTOMOC OFF)
target_link_libraries(test_prefixcomparison PRIVATE prefixcomparison)
add_test(NAME prefixcomparison COMMAND test_prefixcomparison)
set_tests_properties(prefixcomparison PROPERTIES LABELS "sync;unit")
add_library(syncsettings STATIC syncsettings.cpp scpretry.cpp)
target_link_libraries(syncsettings PUBLIC synccore prefixcomparison)
add_executable(test_verificationstream tests/verificationstream_test.cpp)
set_target_properties(test_verificationstream PROPERTIES AUTOMOC OFF)
add_test(NAME verificationstream COMMAND test_verificationstream)
set_tests_properties(verificationstream PROPERTIES LABELS "sync;unit")
add_executable(test_scpretry tests/scpretry_test.cpp)
target_link_libraries(test_scpretry PRIVATE syncsettings)
add_test(NAME scpretry COMMAND test_scpretry)
set_tests_properties(scpretry PROPERTIES LABELS "sync;unit")
add_executable(test_syncbaseline tests/syncbaseline_test.cpp)
target_link_libraries(test_syncbaseline PRIVATE syncsettings)
add_test(NAME syncbaseline COMMAND test_syncbaseline)
add_executable(test_syncrecovery tests/syncrecovery_test.cpp)
target_link_libraries(test_syncrecovery PRIVATE syncsettings)
add_test(NAME syncrecovery COMMAND test_syncrecovery)
add_library(syncdialogmodel STATIC syncdialogmodel.cpp syncpreviewmodel.cpp)
target_link_libraries(syncdialogmodel PUBLIC synccore)
target_link_libraries(winscp-qt PRIVATE syncsettings syncdialogmodel)
add_executable(test_syncdialogmodel tests/syncdialogmodel_test.cpp)
target_link_libraries(test_syncdialogmodel PRIVATE syncdialogmodel)
add_test(NAME syncdialogmodel COMMAND test_syncdialogmodel)
add_executable(test_syncpreviewmodel tests/syncpreviewmodel_test.cpp)
target_link_libraries(test_syncpreviewmodel PRIVATE syncdialogmodel)
add_test(NAME syncpreviewmodel COMMAND test_syncpreviewmodel)
add_executable(test_syncoptions tests/syncoptions_test.cpp)
target_link_libraries(test_syncoptions PRIVATE syncsettings)
add_test(NAME syncoptions COMMAND test_syncoptions)
add_executable(test_syncsession tests/syncsession_test.cpp)
target_link_libraries(test_syncsession PRIVATE synccore)
add_test(NAME syncsession COMMAND test_syncsession)
set_tests_properties(localsync syncoptions syncsession syncplanner localplanner synchistory syncdialogmodel syncpreviewmodel syncbaseline syncrecovery
  PROPERTIES LABELS "sync;unit")
add_library(editor_yaml STATIC vendor/libyaml/api.c vendor/libyaml/reader.c
  vendor/libyaml/scanner.c vendor/libyaml/parser.c)
set_target_properties(editor_yaml PROPERTIES AUTOMOC OFF)
target_include_directories(editor_yaml PRIVATE vendor/libyaml)
target_compile_definitions(editor_yaml PRIVATE YAML_VERSION_MAJOR=0 YAML_VERSION_MINOR=2
  YAML_VERSION_PATCH=7 YAML_VERSION_STRING="0.2.7")
target_link_libraries(winscp-qt PRIVATE uilogic editor_yaml)

# Compile the same UI with a test-only driver. The installed application never
# contains the code that confirms deletions in the disposable test directories.
option(FREESCP_SYNC_TESTS "Build offscreen synchronization integration tests" ON)
if(FREESCP_SYNC_TESTS)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  get_target_property(sync_sources winscp-qt SOURCES)
  list(REMOVE_ITEM sync_sources "${WINSCP_ICNS}")
  add_executable(test_sync_ui ${sync_sources})
  if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64;x86_64")
    add_test(NAME rclone_bundle COMMAND ${CMAKE_COMMAND} -E env
      "RCLONE=${CMAKE_BINARY_DIR}/dist/FreeSCP.app/Contents/MacOS/rclone"
      "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../scripts/e2e-rclone.py" "${CMAKE_BINARY_DIR}")
  endif()
  target_compile_definitions(test_sync_ui PRIVATE FREESCP_VERSION="${FREESCP_VERSION}" FREESCP_SYNC_TEST)
  target_link_libraries(test_sync_ui PRIVATE $<TARGET_PROPERTY:winscp-qt,LINK_LIBRARIES>)
  target_link_options(test_sync_ui PRIVATE $<TARGET_PROPERTY:winscp-qt,LINK_OPTIONS>)
  if(APPLE)
    add_dependencies(test_sync_ui FreeSCPIntents)
    target_link_libraries(test_sync_ui PRIVATE "-framework ScreenCaptureKit" "-framework Carbon")
    target_sources(test_sync_ui PRIVATE tests/historyevents.mm tests/quicklookcapture.mm tests/dockcapture.mm)
    set_source_files_properties(tests/historyevents.mm tests/quicklookcapture.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    set_target_properties(test_sync_ui PROPERTIES OBJCXX_STANDARD 17)
  endif()
  set(FREESCP_SYNC_PYTHON "${Python3_EXECUTABLE}" CACHE FILEPATH "Python interpreter for sync tests")
  add_test(NAME crashreports COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/crashreports.py" "$<TARGET_FILE:test_sync_ui>" --offline)
  add_test(NAME accessibility COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/accessibility.py" "$<TARGET_FILE:test_sync_ui>")
  add_test(NAME handbook COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/handbook.py" "$<TARGET_FILE:winscp-qt>")
  add_test(NAME quicksearch COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/quicksearch.py" "$<TARGET_FILE:test_sync_ui>")
  add_test(NAME diagnostic COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/diagnostic.py" "$<TARGET_FILE:test_sync_ui>")
  add_test(NAME operationhistory COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/history.py" "$<TARGET_FILE:test_sync_ui>")
  add_test(NAME versionhistory COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/versionhistory.py" "$<TARGET_FILE:test_sync_ui>")
  add_test(NAME portable COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/portable.py" "$<TARGET_FILE:test_sync_ui>")
  add_test(NAME notificationrules COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/notificationrules.py" "$<TARGET_FILE:test_sync_ui>")
  add_test(NAME automation COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/automation.py" "$<TARGET_FILE:test_sync_ui>")
  add_test(NAME schedule_agent COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/scheduleagent.py" "$<TARGET_FILE:test_sync_ui>")
  add_test(NAME cli_sync COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/clisync.py" "$<TARGET_FILE:test_sync_ui>")
  add_test(NAME command_line COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli.py" "$<TARGET_FILE:winscp-qt>" "$<TARGET_FILE:test_sync_ui>")
  add_test(NAME credential_lock COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/credentiallock.py" $<TARGET_FILE:test_sync_ui>)
  add_test(NAME system_file_types COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/systemtypes.py" $<TARGET_FILE:test_sync_ui>)
  add_test(NAME display_settings COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/display.py" $<TARGET_FILE:test_sync_ui>)
  add_test(NAME shortcuts COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/keys.py" $<TARGET_FILE:test_sync_ui>)
  add_test(NAME preferences COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/preferences.py" $<TARGET_FILE:test_sync_ui>)
  add_test(NAME language COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/language.py" $<TARGET_FILE:test_sync_ui>)
  add_test(NAME german COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/german.py" $<TARGET_FILE:test_sync_ui>)
  add_test(NAME appearance COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/appearance.py" $<TARGET_FILE:test_sync_ui>)
  add_test(NAME sync_cli_transfer COMMAND "${FREESCP_SYNC_PYTHON}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/clitransfer.py" $<TARGET_FILE:test_sync_ui>)
  set_tests_properties(sync_cli_transfer PROPERTIES LABELS "sync;integration" TIMEOUT 150 SKIP_RETURN_CODE 77)
  foreach(protocol local scp sftp)
    add_test(NAME sync_${protocol} COMMAND "${FREESCP_SYNC_PYTHON}" -B
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/sync_e2e.py" $<TARGET_FILE:test_sync_ui> ${protocol})
    set_tests_properties(sync_${protocol} PROPERTIES LABELS "sync;integration"
      TIMEOUT 300 SKIP_RETURN_CODE 77)
  endforeach()
endif()

# Exercise the real Manage menu against a temporary settings profile.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  add_executable(test_linuxsecret tests/linuxsecret.cpp cloudstorage.cpp logindialog.cpp transferdialog.cpp syncdialog.cpp
    syncadapters.cpp icons.cpp secrets.cpp keychain.cpp)
  target_compile_definitions(test_linuxsecret PRIVATE FREESCP_SECRET_SITE_TEST)
  target_link_libraries(test_linuxsecret PRIVATE $<TARGET_PROPERTY:winscp-qt,LINK_LIBRARIES>)
  target_link_options(test_linuxsecret PRIVATE $<TARGET_PROPERTY:winscp-qt,LINK_OPTIONS>)
endif()

add_executable(test_site_rename EXCLUDE_FROM_ALL tests/site_rename.cpp cloudstorage.cpp logindialog.cpp transferdialog.cpp syncdialog.cpp syncadapters.cpp
  icons.cpp secrets.cpp keychain.cpp)
target_link_libraries(test_site_rename PRIVATE $<TARGET_PROPERTY:winscp-qt,LINK_LIBRARIES>)
target_link_options(test_site_rename PRIVATE $<TARGET_PROPERTY:winscp-qt,LINK_OPTIONS>)
if(APPLE)
  target_sources(test_site_rename PRIVATE sessionauth.mm)
  set_target_properties(test_site_rename PROPERTIES OBJCXX_STANDARD 17)
endif()

# Optional widget integration tests use an isolated profile and a loopback FTP fixture.
option(FREESCP_PANEL_TESTS "Build the Qt path navigation test" OFF)
if(FREESCP_PANEL_TESTS)
  find_package(Qt6 REQUIRED COMPONENTS Test)
  add_executable(test_paths tests/path_test.cpp icons.cpp)
  if(APPLE)
    target_sources(test_paths PRIVATE systemtype.mm)
    set_target_properties(test_paths PROPERTIES OBJCXX_STANDARD 17)
  endif()
  target_link_options(test_paths PRIVATE $<TARGET_PROPERTY:winscp-qt,LINK_OPTIONS>)
  target_link_libraries(test_paths PRIVATE Qt6::Test $<TARGET_PROPERTY:winscp-qt,LINK_LIBRARIES>)
endif()

option(FREESCP_DELETE_TESTS "Build the isolated Qt site deletion test" OFF)
if(FREESCP_DELETE_TESTS)
  find_package(Qt6 REQUIRED COMPONENTS Test)
  add_executable(test_site_delete tests/site_delete.cpp cloudstorage.cpp logindialog.cpp transferdialog.cpp syncdialog.cpp syncadapters.cpp
    icons.cpp secrets.cpp)
  target_compile_definitions(test_site_delete PRIVATE FREESCP_SITE_TEST)
  target_sources(test_site_delete PRIVATE resources.qrc)
  target_link_options(test_site_delete PRIVATE $<TARGET_PROPERTY:winscp-qt,LINK_OPTIONS>)
  target_link_libraries(test_site_delete PRIVATE Qt6::Test $<TARGET_PROPERTY:winscp-qt,LINK_LIBRARIES>)
endif()

add_executable(test_notifications tests/notifications.cpp)
target_include_directories(test_notifications PRIVATE .)
target_link_libraries(test_notifications PRIVATE Qt6::Core)
add_test(NAME notifications COMMAND test_notifications)

add_executable(test_updatepackage tests/updatepackage.cpp)
target_include_directories(test_updatepackage PRIVATE .)
target_compile_definitions(test_updatepackage PRIVATE FREESCP_VERSION="${FREESCP_VERSION}")
target_link_libraries(test_updatepackage PRIVATE Qt6::Core OpenSSL::Crypto)
add_test(NAME updatepackage COMMAND test_updatepackage)

add_executable(test_lanaccess tests/lanaccess.cpp)
target_include_directories(test_lanaccess PRIVATE .)
target_link_libraries(test_lanaccess PRIVATE Qt6::Core)
add_test(NAME lanaccess COMMAND test_lanaccess)
