# SPDX-FileCopyrightText: 2026 Lovro Music
# SPDX-License-Identifier: GPL-2.0-or-later

cmake_minimum_required(VERSION 3.20)

project(kwin-effect-adaptivecursor VERSION 0.2.7 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
list(APPEND CMAKE_AUTOMOC_MACRO_NAMES
    KWIN_EFFECT_FACTORY
    KWIN_EFFECT_FACTORY_SUPPORTED
    KWIN_EFFECT_FACTORY_ENABLED
    KWIN_EFFECT_FACTORY_SUPPORTED_ENABLED
)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

set(QT_MIN_VERSION "6.6.0")
set(KF_MIN_VERSION "6.0.0")
set(KDE_COMPILERSETTINGS_LEVEL "6.0")

find_package(ECM 6.0.0 REQUIRED NO_MODULE)
list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})

include(KDEInstallDirs6)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)
include(FeatureSummary)
include(CheckCXXCompilerFlag)
include(CheckLinkerFlag)
include(CheckPIESupported)

option(ADAPTIVECURSOR_ENABLE_HARDENING "Enable compiler and linker binary hardening flags" ON)
if(ADAPTIVECURSOR_ENABLE_HARDENING)
    check_pie_supported(OUTPUT_VARIABLE ADAPTIVECURSOR_PIE_OUTPUT LANGUAGES CXX)
    check_cxx_compiler_flag("-fstack-protector-strong" ADAPTIVECURSOR_HAS_STACK_PROTECTOR)
    check_linker_flag(CXX "LINKER:-z,relro" ADAPTIVECURSOR_HAS_RELRO)
    check_linker_flag(CXX "LINKER:-z,now" ADAPTIVECURSOR_HAS_BIND_NOW)
    check_linker_flag(CXX "LINKER:-z,noexecstack" ADAPTIVECURSOR_HAS_NOEXECSTACK)
endif()

find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Core Gui Widgets DBus)
find_package(KF6 ${KF_MIN_VERSION} REQUIRED COMPONENTS
    Config
    ConfigWidgets
    CoreAddons
    I18n
    KCMUtils
)
# The effect uses KWin's public effect interfaces plus the render-target and
# viewport headers exported by kwin-devel. Release builds stay tied to the
# exact verified API version; CI may enable ADAPTIVECURSOR_ALLOW_UNVERIFIED_KWIN
# to compile-check newer 6.8.x updates without claiming runtime support.
option(ADAPTIVECURSOR_ALLOW_UNVERIFIED_KWIN
    "Allow building against an unverified KWin 6.x ABI for CI and distro packaging" OFF)
if(ADAPTIVECURSOR_ALLOW_UNVERIFIED_KWIN)
    find_package(KWin 6 CONFIG REQUIRED)
    if(NOT KWin_VERSION VERSION_EQUAL "6.8.3")
        message(WARNING "Building against unverified KWin ${KWin_VERSION}; release packaging remains pinned to 6.8.3-2.fc45.")
    endif()
else()
    find_package(KWin 6.8.3 EXACT CONFIG REQUIRED)
endif()
if(NOT TARGET KWin::kwin)
    message(FATAL_ERROR "KWin::kwin was not exported by this kwin-devel package")
endif()

set(ADAPTIVECURSOR_KWIN_6_8 1)
if(DEFINED KWin_VERSION AND KWin_VERSION VERSION_LESS "6.8.0")
    # KWin < 6.8 declared paintScreen() as void and lacked TransferFunction::HLG.
    set(ADAPTIVECURSOR_KWIN_6_8 0)
endif()

# For an isolated build against an extracted kwin-devel RPM, point this cache
# variable at its include directory. A normal system build leaves it empty and
# uses the include directory exported by KWinConfig.cmake.
set(KWIN_DEVEL_INCLUDE_DIR "" CACHE PATH "KWin effect API include directory")
if(KWIN_DEVEL_INCLUDE_DIR)
    set_property(TARGET KWin::kwin PROPERTY INTERFACE_INCLUDE_DIRECTORIES
        "${KWIN_DEVEL_INCLUDE_DIR}")
endif()

# The KWin development package exports the effects API as KWin::kwin.
# KWinDBusInterface is not needed at compile time: the small KCM call uses
# QDBusMessage, avoiding a generated interface dependency.

kconfig_add_kcfg_files(adaptivecursor_config_sources
    src/adaptivecursorconfig.kcfgc
)

kcoreaddons_add_plugin(adaptivecursor
    SOURCES
        src/adaptivecursor.cpp
        src/cursorgeometry.cpp
        src/cursorsourceresolver.cpp
        src/plugin.cpp
        ${adaptivecursor_config_sources}
        src/adaptivecursor.qrc
    INSTALL_NAMESPACE "kwin/effects/plugins"
)
target_compile_definitions(adaptivecursor PRIVATE
    TRANSLATION_DOMAIN="kwin_effect_adaptivecursor"
    ADAPTIVECURSOR_KWIN_6_8=${ADAPTIVECURSOR_KWIN_6_8}
)
target_include_directories(adaptivecursor PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR}
)
target_link_libraries(adaptivecursor PRIVATE
    Qt6::Core
    Qt6::Gui
    KF6::ConfigGui
    KF6::CoreAddons
    KF6::I18n
    KWin::kwin
)

set(adaptivecursor_kcm_sources
    src/kcm/adaptivecursor_config.cpp
    src/kcm/adaptivecursor_config.h
    src/kcm/adaptivecursor_preview.cpp
    src/kcm/adaptivecursor_preview.h
    src/kcm/adaptivecursor_config.ui
    src/kcm/kcm.qrc
    src/kcm/metadata.json
    ${adaptivecursor_config_sources}
)
add_library(kwin_adaptivecursor_config MODULE ${adaptivecursor_kcm_sources})
target_compile_definitions(kwin_adaptivecursor_config PRIVATE
    TRANSLATION_DOMAIN="kwin_effect_adaptivecursor"
)
target_include_directories(kwin_adaptivecursor_config PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/src/kcm
)
target_link_libraries(kwin_adaptivecursor_config PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::DBus
    KF6::ConfigGui
    KF6::ConfigWidgets
    KF6::CoreAddons
    KF6::I18n
    KF6::KCMUtils
)

set(adaptivecursor_app_sources
    src/app/main.cpp
    src/app/cli_controller.cpp
    src/app/cli_controller.h
    src/app/settings_window.cpp
    src/app/settings_window.h
    src/app/profile_card.cpp
    src/app/profile_card.h
    src/app/telemetry_widgets.cpp
    src/app/telemetry_widgets.h
    src/app/user_profiles.cpp
    src/app/user_profiles.h
    src/app/app.qrc
    src/app/cursor_presets.h
    src/kcm/adaptivecursor_preview.cpp
    src/kcm/adaptivecursor_preview.h
    src/kcm/kcm.qrc
    ${adaptivecursor_config_sources}
)
add_executable(adaptivecursor-settings ${adaptivecursor_app_sources})
target_compile_definitions(adaptivecursor-settings PRIVATE
    TRANSLATION_DOMAIN="kwin_effect_adaptivecursor"
    ADAPTIVECURSOR_VERSION="${PROJECT_VERSION}"
)
target_include_directories(adaptivecursor-settings PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/src/app
    ${CMAKE_CURRENT_SOURCE_DIR}/src/kcm
)
target_link_libraries(adaptivecursor-settings PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::DBus
    KF6::ConfigGui
    KF6::CoreAddons
    KF6::I18n
)

if(ADAPTIVECURSOR_ENABLE_HARDENING)
    if(CMAKE_CXX_LINK_PIE_SUPPORTED)
        set_target_properties(adaptivecursor-settings PROPERTIES
            POSITION_INDEPENDENT_CODE TRUE
        )
    endif()
    foreach(hardened_target IN ITEMS adaptivecursor kwin_adaptivecursor_config adaptivecursor-settings)
        if(ADAPTIVECURSOR_HAS_STACK_PROTECTOR
           AND NOT "${CMAKE_CXX_FLAGS}" MATCHES "-fstack-protector")
            target_compile_options(${hardened_target} PRIVATE -fstack-protector-strong)
        endif()
        if(ADAPTIVECURSOR_HAS_RELRO)
            target_link_options(${hardened_target} PRIVATE "LINKER:-z,relro")
        endif()
        if(ADAPTIVECURSOR_HAS_BIND_NOW)
            target_link_options(${hardened_target} PRIVATE "LINKER:-z,now")
        endif()
        if(ADAPTIVECURSOR_HAS_NOEXECSTACK)
            target_link_options(${hardened_target} PRIVATE "LINKER:-z,noexecstack")
        endif()
    endforeach()
endif()

install(TARGETS adaptivecursor
    DESTINATION "${KDE_INSTALL_PLUGINDIR}/kwin/effects/plugins"
)
install(TARGETS kwin_adaptivecursor_config
    DESTINATION "${KDE_INSTALL_PLUGINDIR}/kwin/effects/configs"
)
install(TARGETS adaptivecursor-settings
    DESTINATION "${KDE_INSTALL_BINDIR}"
)
install(FILES src/kcm/org.kde.adaptivecursor.desktop
    DESTINATION "${KDE_INSTALL_APPDIR}"
)
install(FILES src/kcm/org.kde.adaptivecursor.metainfo.xml
    DESTINATION "${KDE_INSTALL_METAINFODIR}"
)
install(FILES assets/adaptive-cursor-logo.svg
    DESTINATION "${KDE_INSTALL_ICONDIR}/hicolor/scalable/apps"
    RENAME "org.kde.adaptivecursor.svg"
)
# Effect and KCM metadata are embedded by their Qt/KPlugin factories; no
# global metadata file is installed, avoiding collisions with other effects.

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/po")
    ki18n_install(po)
endif()

include(CTest)
if(BUILD_TESTING)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Test)

    add_executable(adaptivecursor-cursorgeometry-test
        tests/test_cursorgeometry.cpp
        src/cursorgeometry.cpp
    )
    target_include_directories(adaptivecursor-cursorgeometry-test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
    )
    target_link_libraries(adaptivecursor-cursorgeometry-test PRIVATE
        Qt6::Gui
        Qt6::Test
    )
    add_test(NAME adaptivecursor-cursorgeometry
        COMMAND adaptivecursor-cursorgeometry-test)

    add_executable(adaptivecursor-cursorsourceresolver-test
        tests/test_cursorsourceresolver.cpp
        src/cursorgeometry.cpp
        src/cursorsourceresolver.cpp
    )
    target_include_directories(adaptivecursor-cursorsourceresolver-test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
    )
    target_link_libraries(adaptivecursor-cursorsourceresolver-test PRIVATE
        Qt6::Gui
        Qt6::Test
        KWin::kwin
    )
    add_test(NAME adaptivecursor-cursorsourceresolver
        COMMAND adaptivecursor-cursorsourceresolver-test)

    add_executable(adaptivecursor-preview-test
        tests/test_preview.cpp
        src/kcm/adaptivecursor_preview.cpp
        src/kcm/adaptivecursor_preview.h
    )
    target_include_directories(adaptivecursor-preview-test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/kcm
    )
    target_link_libraries(adaptivecursor-preview-test PRIVATE
        Qt6::Gui
        Qt6::Widgets
        Qt6::Test
    )
    add_test(NAME adaptivecursor-preview
        COMMAND adaptivecursor-preview-test)
    set_tests_properties(adaptivecursor-preview PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(adaptivecursor-kcm-test
        tests/test_kcm.cpp
    )
    add_dependencies(adaptivecursor-kcm-test kwin_adaptivecursor_config)
    target_compile_definitions(adaptivecursor-kcm-test PRIVATE
        ADAPTIVECURSOR_KCM_PLUGIN_PATH="$<TARGET_FILE:kwin_adaptivecursor_config>"
    )
    target_link_libraries(adaptivecursor-kcm-test PRIVATE
        Qt6::Widgets
        Qt6::Test
        KF6::CoreAddons
        KF6::KCMUtils
    )
    add_test(NAME adaptivecursor-kcm
        COMMAND adaptivecursor-kcm-test)
    set_tests_properties(adaptivecursor-kcm PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;DBUS_SESSION_BUS_ADDRESS=disabled:")

    add_executable(adaptivecursor-app-test
        tests/test_app.cpp
        src/app/settings_window.cpp
        src/app/settings_window.h
        src/app/profile_card.cpp
        src/app/profile_card.h
        src/app/telemetry_widgets.cpp
        src/app/telemetry_widgets.h
        src/app/user_profiles.cpp
        src/app/user_profiles.h
        src/app/cursor_presets.h
        src/app/app.qrc
        src/kcm/adaptivecursor_preview.cpp
        src/kcm/adaptivecursor_preview.h
        src/kcm/kcm.qrc
        ${adaptivecursor_config_sources}
    )
    target_compile_definitions(adaptivecursor-app-test PRIVATE
        TRANSLATION_DOMAIN="kwin_effect_adaptivecursor"
        ADAPTIVECURSOR_VERSION="${PROJECT_VERSION}"
    )
    target_include_directories(adaptivecursor-app-test PRIVATE
        ${CMAKE_CURRENT_BINARY_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/src/app
        ${CMAKE_CURRENT_SOURCE_DIR}/src/kcm
    )
    target_link_libraries(adaptivecursor-app-test PRIVATE
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::DBus
        Qt6::Test
        KF6::ConfigGui
        KF6::CoreAddons
        KF6::I18n
    )
    add_test(NAME adaptivecursor-app
        COMMAND adaptivecursor-app-test)
    set_tests_properties(adaptivecursor-app PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;DBUS_SESSION_BUS_ADDRESS=disabled:")

    add_executable(adaptivecursor-cli-profiles-test
        tests/test_cli_profiles.cpp
        src/app/cli_controller.cpp
        src/app/cli_controller.h
        src/app/user_profiles.cpp
        src/app/user_profiles.h
    )
    target_compile_definitions(adaptivecursor-cli-profiles-test PRIVATE
        TRANSLATION_DOMAIN="kwin_effect_adaptivecursor"
    )
    target_include_directories(adaptivecursor-cli-profiles-test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/app
    )
    target_link_libraries(adaptivecursor-cli-profiles-test PRIVATE
        Qt6::Core
        Qt6::DBus
        Qt6::Test
        KF6::ConfigGui
        KF6::CoreAddons
        KF6::I18n
    )
    add_test(NAME adaptivecursor-cli-profiles
        COMMAND adaptivecursor-cli-profiles-test)
    set_tests_properties(adaptivecursor-cli-profiles PROPERTIES
        ENVIRONMENT "DBUS_SESSION_BUS_ADDRESS=disabled:")

    add_test(NAME adaptivecursor-shader-static
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_shader_static.py
                ${CMAKE_CURRENT_SOURCE_DIR}/src/shaders)
    add_test(NAME adaptivecursor-math
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_cursor_math.py)
    add_test(NAME adaptivecursor-coordinate-math
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_coordinate_math.py)
    add_test(NAME adaptivecursor-config-schema
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_config_schema.py
                ${CMAKE_CURRENT_SOURCE_DIR}/src)
    add_test(NAME adaptivecursor-analysis-policy
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_analysis_policy.py)
    add_test(NAME adaptivecursor-repo-hygiene
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_repo_hygiene.py
                ${CMAKE_CURRENT_SOURCE_DIR})

    # The deterministic canvas remains an optional developer/physical-test
    # helper; RPM builds do not gain a PySide6 dependency solely for it.
    execute_process(
        COMMAND ${Python3_EXECUTABLE} -c "import PySide6"
        RESULT_VARIABLE ADAPTIVECURSOR_PYSIDE6_RESULT
        OUTPUT_QUIET ERROR_QUIET)
    if(ADAPTIVECURSOR_PYSIDE6_RESULT EQUAL 0)
        add_test(NAME adaptivecursor-canvas-self-test
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/wayland_test_canvas.py
                    --self-test --page all)
        set_tests_properties(adaptivecursor-canvas-self-test PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()
endif()

feature_summary(WHAT ALL INCLUDE_QUIET_PACKAGES FATAL_ON_MISSING_REQUIRED_PACKAGES)
