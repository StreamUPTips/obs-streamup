# --- Detect if the plugin is build out of tree or not ---
if(CMAKE_PROJECT_NAME STREQUAL "obs-studio")
  set(BUILD_OUT_OF_TREE OFF)
else()
  set(BUILD_OUT_OF_TREE ON)
  cmake_minimum_required(VERSION 3.16...3.26)
endif()
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/common/bootstrap.cmake" NO_POLICY_SCOPE)

project(${_name} VERSION ${_version})

include(compilerconfig)
include(defaults)
include(helpers)

add_library(${PROJECT_NAME} MODULE)

target_link_libraries(${PROJECT_NAME} PRIVATE OBS::libobs)

if(BUILD_OUT_OF_TREE)
  find_package(libobs REQUIRED)
  find_package(obs-frontend-api REQUIRED)
  target_link_libraries(${PROJECT_NAME} PRIVATE OBS::obs-frontend-api)
else()
  target_link_libraries(${PROJECT_NAME} PRIVATE OBS::frontend-api)
endif()

find_package(Qt6 COMPONENTS Widgets Core Svg)
if(BUILD_OUT_OF_TREE)
  if(OS_LINUX OR OS_FREEBSD OR OS_OPENBSD)
    find_package(Qt6 REQUIRED Gui)
  endif()
endif()
target_link_libraries(${PROJECT_NAME} PRIVATE Qt::Core Qt::Widgets Qt::Svg)

# Find and link CURL library
find_package(CURL REQUIRED)
target_link_libraries(${PROJECT_NAME} PRIVATE CURL::libcurl)

# ZLIB backs the backup archive writer (libobs already requires it)
find_package(ZLIB REQUIRED)
target_link_libraries(${PROJECT_NAME} PRIVATE ZLIB::ZLIB)

# Set include directories for the plugin
target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/core
    ${CMAKE_CURRENT_SOURCE_DIR}/utilities
    ${CMAKE_CURRENT_SOURCE_DIR}/ui
    ${CMAKE_CURRENT_SOURCE_DIR}/integrations
    ${CMAKE_CURRENT_SOURCE_DIR}/multidock
    ${CMAKE_CURRENT_SOURCE_DIR}/sources)

# Shared StreamUP UI library (shared/obs-streamup-ui): the 3.0 look, theme
# tokens, the kit and the icon set. Compiled straight into the plugin.
include("${CMAKE_CURRENT_SOURCE_DIR}/shared/obs-streamup-ui/cmake/streamup-ui.cmake")
streamup_ui_add(${PROJECT_NAME})

# Shared StreamUP utilities (debug logger + undo/redo helpers), vendored under
# shared/obs-streamup-utils/. Compiled directly into the plugin for the same
# reason as the UI library above: no shared sub-target, no cross-plugin link.
# The logger's prefix and its "is debug logging on" gate are set at module load,
# so each plugin logs under its own name and reads its own toggle.
set(STREAMUP_UTILS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/shared/obs-streamup-utils")
target_include_directories(${PROJECT_NAME} PRIVATE
  "${STREAMUP_UTILS_DIR}/include"
)
target_sources(${PROJECT_NAME} PRIVATE
  "${STREAMUP_UTILS_DIR}/src/debug-logger.cpp"
  "${STREAMUP_UTILS_DIR}/include/streamup/debug-logger.hpp"
  "${STREAMUP_UTILS_DIR}/include/streamup/undo-helpers.hpp"
)

# Linux builds need Qt's GuiPrivate. From Qt 6.10 it has to be asked for by
# name rather than coming along with Gui, so find it here and only link it
# when this Qt actually has it. Windows and macOS never reach this.
if(OS_LINUX OR OS_FREEBSD OR OS_OPENBSD)
	find_package(Qt6 QUIET COMPONENTS GuiPrivate)
	if(TARGET Qt6::GuiPrivate)
		target_link_libraries(${PROJECT_NAME} PRIVATE Qt6::GuiPrivate)
	endif()
endif()

target_compile_options(
${PROJECT_NAME} PRIVATE $<$<C_COMPILER_ID:Clang,AppleClang>:-Wno-quoted-include-in-framework-header
                                -Wno-comma>)
set_target_properties(${PROJECT_NAME} PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set_target_properties(
${PROJECT_NAME}
PROPERTIES AUTOMOC ON
            AUTOUIC ON
            AUTORCC ON)

configure_file(${CMAKE_CURRENT_SOURCE_DIR}/version.h.in ${CMAKE_CURRENT_SOURCE_DIR}/version.h)

if(OS_WINDOWS)
  configure_file(cmake/windows/resources/installer-Windows.iss.in "${CMAKE_CURRENT_BINARY_DIR}/installer-Windows.generated.iss")
endif()

# Root files
target_sources(${PROJECT_NAME} PRIVATE
	streamup.cpp
	streamup.hpp
  video-capture-popup.cpp
  video-capture-popup.hpp
  flow-layout.cpp
  flow-layout.hpp
  StreamUPDock.ui
  obs-websocket-api.h
  resources.qrc
	version.h)

# Core module files
target_sources(${PROJECT_NAME} PRIVATE
  core/streamup-common.hpp
  core/streamup-common.cpp
  core/plugin-state.hpp
  core/plugin-state.cpp
  core/source-manager.hpp
  core/source-manager.cpp
  core/file-manager.hpp
  core/file-manager.cpp
  core/plugin-manager.hpp
  core/plugin-manager.cpp
  core/backup-manager.hpp
  core/backup-manager.cpp
  core/restore-manager.hpp
  core/restore-manager.cpp
  core/overlay-controls.hpp
  core/overlay-controls.cpp
  core/overlay-controls-internal.hpp
  core/overlay-apply.cpp
  core/canvas-lookup.hpp
  core/canvas-lookup.cpp
  core/product-transitions.hpp
  core/product-transitions.cpp
  core/product-registry.hpp
  core/product-registry.cpp
  core/product-requirements.hpp
  core/product-requirements.cpp
  core/google-fonts.hpp
  core/google-fonts.cpp)

# Utilities module files
target_sources(${PROJECT_NAME} PRIVATE
  utilities/path-utils.hpp
  utilities/path-utils.cpp
  utilities/zip-writer.hpp
  utilities/zip-writer.cpp
  utilities/zip-reader.hpp
  utilities/zip-reader.cpp
  utilities/string-utils.hpp
  utilities/string-utils.cpp
  utilities/version-utils.hpp
  utilities/version-utils.cpp
  utilities/http-client.hpp
  utilities/http-client.cpp
  utilities/obs-wrappers.hpp
  utilities/error-handler.hpp
  utilities/error-handler.cpp
  utilities/obs-data-helpers.hpp
  utilities/obs-data-helpers.cpp)

# Sources module files (Adjustment Layer, Placeholder)
target_sources(${PROJECT_NAME} PRIVATE
  sources/adjustment-layer.hpp
  sources/adjustment-layer.cpp
  sources/source-icon.hpp
  sources/placeholder.hpp
  sources/placeholder.cpp)

# UI module files
target_sources(${PROJECT_NAME} PRIVATE
  ui/hotkey-manager.hpp
  ui/hotkey-manager.cpp
  ui/hotkey-widget.hpp
  ui/hotkey-widget.cpp
  ui/ui-helpers.hpp
  ui/ui-helpers.cpp
  ui/menu-manager.hpp
  ui/menu-manager.cpp
  ui/settings-manager.hpp
  ui/settings-manager.cpp
  ui/backup-dialog.hpp
  ui/backup-dialog.cpp
  ui/restore-dialog.hpp
  ui/restore-dialog.cpp
  ui/notification-manager.hpp
  ui/notification-manager.cpp
  ui/splash-screen.hpp
  ui/splash-screen.cpp
  ui/patch-notes-window.hpp
  ui/patch-notes-window.cpp
  ui/streamup-kit.hpp
  ui/streamup-kit.cpp
  ui/features-page.hpp
  ui/features-page.cpp
  core/features.hpp
  core/features.cpp
  core/videos.hpp
  core/videos.cpp
  ui/video-card.hpp
  ui/video-card.cpp
  ui/theme-window.hpp
  ui/theme-window.cpp
  ui/websocket-window.hpp
  ui/websocket-window.cpp
  ui/studio-mode-enhancements.hpp
  ui/studio-mode-enhancements.cpp
  ui/mixer-enhancements.hpp
  ui/mixer-enhancements.cpp
  ui/vertical-canvas-enhancements.hpp
  ui/vertical-canvas-enhancements.cpp
  ui/multistream-enhancements.hpp
  ui/multistream-enhancements.cpp
  ui/source-tree-enhancements.hpp
  ui/source-tree-enhancements.cpp
  ui/source-menu-scene-switch.hpp
  ui/source-menu-scene-switch.cpp
  ui/theme-enhancements.hpp
  ui/theme-enhancements.cpp
  ui/overlay-controls-window.hpp
  ui/overlay-controls-window.cpp
  ui/overlay-ui-common.hpp
  ui/overlay-platforms-editor.hpp
  ui/overlay-platforms-editor.cpp
  ui/overlay-layout-page.hpp
  ui/overlay-layout-page.cpp
  ui/my-products-window.hpp
  ui/my-products-window.cpp
  ui/font-backend.hpp
  ui/font-backend.cpp
  ui/dock/streamup-dock.hpp
  ui/dock/streamup-dock.cpp
  ui/scene-organiser/scene-organiser-dock.hpp
  ui/scene-organiser/scene-organiser-dock.cpp
  ui/scene-organiser/scene-canvas.hpp
  ui/scene-organiser/scene-canvas.cpp
  ui/scene-organiser/scene-organiser-collection-data.hpp
  ui/scene-organiser/scene-organiser-collection-data.cpp
  ui/mixer-dock/mixer-dock.hpp
  ui/mixer-dock/mixer-dock.cpp
  ui/mixer-dock/sound-bands.hpp
  ui/mixer-dock/sound-bands.cpp
  ui/mixer-dock/mixer-strip.hpp
  ui/mixer-dock/mixer-strip.cpp
  ui/mixer-dock/mixer-native-widgets.hpp
  ui/mixer-dock/mixer-native-widgets.cpp
  ui/streamup-toolbar.hpp
  ui/streamup-toolbar.cpp
  ui/streamup-toolbar-config.hpp
  ui/streamup-toolbar-config.cpp
  ui/streamup-toolbar-geometry.hpp
  ui/streamup-toolbar-builder.hpp
  ui/streamup-toolbar-builder.cpp
  ui/plugin-shortcuts.hpp
  ui/plugin-shortcuts.cpp
  ui/toolbar-shortcut-button.hpp
  ui/source-picker.hpp
  ui/source-picker.cpp
  ui/streamup-toolbar-status.hpp
  ui/streamup-toolbar-status.cpp
  ui/streamup-toolbar-editor.hpp
  ui/streamup-toolbar-editor.cpp
  ui/streamup-toolbar-edit-panel.hpp
  ui/streamup-toolbar-edit-panel.cpp
  ui/obs-hotkey-manager.hpp
  ui/obs-hotkey-manager.cpp
  ui/icon-selector-dialog.hpp
  ui/icon-selector-dialog.cpp
  ui/hotkey-selector-dialog.hpp
  ui/hotkey-selector-dialog.cpp
  ui/hotkey-button-config-dialog.hpp
  ui/hotkey-button-config-dialog.cpp
  ui/websocket-button-config-dialog.hpp
  ui/websocket-button-config-dialog.cpp
  ui/streamup-toolbar-response-popover.hpp
  ui/streamup-toolbar-response-popover.cpp)

# Integrations module files
target_sources(${PROJECT_NAME} PRIVATE
  integrations/websocket-api.hpp
  integrations/websocket-api.cpp)

# MultiDock module files
target_sources(${PROJECT_NAME} PRIVATE
  multidock/multidock_utils.hpp
  multidock/multidock_utils.cpp
  multidock/multidock_dialogs.hpp
  multidock/multidock_dialogs.cpp
  multidock/persistence.hpp
  multidock/persistence.cpp
  multidock/inner_dock_host.hpp
  multidock/inner_dock_host.cpp
  multidock/add_dock_dialog.hpp
  multidock/add_dock_dialog.cpp
  multidock/dock_drop_in.hpp
  multidock/dock_drop_in.cpp
  multidock/multidock_dock.hpp
  multidock/multidock_dock.cpp
  multidock/multidock_manager.hpp
  multidock/multidock_manager.cpp)

# Create source groups for Visual Studio folder structure
source_group("Root" FILES
	streamup.cpp
	streamup.hpp
  video-capture-popup.cpp
  video-capture-popup.hpp
  flow-layout.cpp
  flow-layout.hpp
  StreamUPDock.ui
  obs-websocket-api.h
  resources.qrc
	version.h)

source_group("Core" FILES
  core/streamup-common.hpp
  core/streamup-common.cpp
  core/plugin-state.hpp
  core/plugin-state.cpp
  core/source-manager.hpp
  core/source-manager.cpp
  core/file-manager.hpp
  core/file-manager.cpp
  core/plugin-manager.hpp
  core/plugin-manager.cpp
  core/backup-manager.hpp
  core/backup-manager.cpp
  core/restore-manager.hpp
  core/restore-manager.cpp
  core/overlay-controls.hpp
  core/overlay-controls.cpp
  core/overlay-controls-internal.hpp
  core/overlay-apply.cpp
  core/canvas-lookup.hpp
  core/canvas-lookup.cpp
  core/product-transitions.hpp
  core/product-transitions.cpp
  core/product-registry.hpp
  core/product-registry.cpp
  core/product-requirements.hpp
  core/product-requirements.cpp
  core/google-fonts.hpp
  core/google-fonts.cpp)

source_group("Utilities" FILES
  utilities/path-utils.hpp
  utilities/path-utils.cpp
  utilities/zip-writer.hpp
  utilities/zip-writer.cpp
  utilities/zip-reader.hpp
  utilities/zip-reader.cpp
  utilities/string-utils.hpp
  utilities/string-utils.cpp
  utilities/version-utils.hpp
  utilities/version-utils.cpp
  utilities/http-client.hpp
  utilities/http-client.cpp
  utilities/obs-wrappers.hpp
  utilities/error-handler.hpp
  utilities/error-handler.cpp
  utilities/obs-data-helpers.hpp
  utilities/obs-data-helpers.cpp
  "${STREAMUP_UTILS_DIR}/include/streamup/debug-logger.hpp"
  "${STREAMUP_UTILS_DIR}/src/debug-logger.cpp"
  "${STREAMUP_UTILS_DIR}/include/streamup/undo-helpers.hpp")

source_group("Sources" FILES
  sources/adjustment-layer.hpp
  sources/adjustment-layer.cpp
  sources/source-icon.hpp
  sources/placeholder.hpp
  sources/placeholder.cpp)

source_group("UI" FILES
  ui/hotkey-manager.hpp
  ui/hotkey-manager.cpp
  ui/hotkey-widget.hpp
  ui/hotkey-widget.cpp
  ui/ui-helpers.hpp
  ui/ui-helpers.cpp
  ui/menu-manager.hpp
  ui/menu-manager.cpp
  ui/settings-manager.hpp
  ui/settings-manager.cpp
  ui/backup-dialog.hpp
  ui/backup-dialog.cpp
  ui/restore-dialog.hpp
  ui/restore-dialog.cpp
  ui/notification-manager.hpp
  ui/notification-manager.cpp
  ui/splash-screen.hpp
  ui/splash-screen.cpp
  ui/patch-notes-window.hpp
  ui/patch-notes-window.cpp
  ui/streamup-kit.hpp
  ui/streamup-kit.cpp
  ui/features-page.hpp
  ui/features-page.cpp
  core/features.hpp
  core/features.cpp
  core/videos.hpp
  core/videos.cpp
  ui/video-card.hpp
  ui/video-card.cpp
  ui/websocket-window.hpp
  ui/websocket-window.cpp
  ui/studio-mode-enhancements.hpp
  ui/studio-mode-enhancements.cpp
  ui/mixer-enhancements.hpp
  ui/mixer-enhancements.cpp
  ui/vertical-canvas-enhancements.hpp
  ui/vertical-canvas-enhancements.cpp
  ui/multistream-enhancements.hpp
  ui/multistream-enhancements.cpp
  ui/source-tree-enhancements.hpp
  ui/source-tree-enhancements.cpp
  ui/source-menu-scene-switch.hpp
  ui/source-menu-scene-switch.cpp
  ui/theme-enhancements.hpp
  ui/theme-enhancements.cpp
  ui/overlay-controls-window.hpp
  ui/overlay-controls-window.cpp
  ui/overlay-ui-common.hpp
  ui/overlay-platforms-editor.hpp
  ui/overlay-platforms-editor.cpp
  ui/overlay-layout-page.hpp
  ui/overlay-layout-page.cpp
  ui/my-products-window.hpp
  ui/my-products-window.cpp
  ui/font-backend.hpp
  ui/font-backend.cpp)

source_group("UI\\Dock" FILES
  ui/dock/streamup-dock.hpp
  ui/dock/streamup-dock.cpp)

source_group("UI\\Scene Organiser" FILES
  ui/scene-organiser/scene-organiser-dock.hpp
  ui/scene-organiser/scene-organiser-dock.cpp
  ui/scene-organiser/scene-canvas.hpp
  ui/scene-organiser/scene-canvas.cpp
  ui/scene-organiser/scene-organiser-collection-data.hpp
  ui/scene-organiser/scene-organiser-collection-data.cpp)

source_group("UI\\Mixer" FILES
  ui/mixer-dock/mixer-dock.hpp
  ui/mixer-dock/mixer-dock.cpp
  ui/mixer-dock/sound-bands.hpp
  ui/mixer-dock/sound-bands.cpp
  ui/mixer-dock/mixer-strip.hpp
  ui/mixer-dock/mixer-strip.cpp
  ui/mixer-dock/mixer-native-widgets.hpp
  ui/mixer-dock/mixer-native-widgets.cpp)

source_group("UI\\Toolbar" FILES
  ui/streamup-toolbar.hpp
  ui/streamup-toolbar.cpp
  ui/streamup-toolbar-config.hpp
  ui/streamup-toolbar-config.cpp
  ui/streamup-toolbar-geometry.hpp
  ui/streamup-toolbar-builder.hpp
  ui/streamup-toolbar-builder.cpp
  ui/plugin-shortcuts.hpp
  ui/plugin-shortcuts.cpp
  ui/toolbar-shortcut-button.hpp
  ui/source-picker.hpp
  ui/source-picker.cpp
  ui/streamup-toolbar-status.hpp
  ui/streamup-toolbar-status.cpp
  ui/streamup-toolbar-editor.hpp
  ui/streamup-toolbar-editor.cpp
  ui/streamup-toolbar-edit-panel.hpp
  ui/streamup-toolbar-edit-panel.cpp
  ui/obs-hotkey-manager.hpp
  ui/obs-hotkey-manager.cpp
  ui/icon-selector-dialog.hpp
  ui/icon-selector-dialog.cpp
  ui/hotkey-selector-dialog.hpp
  ui/hotkey-selector-dialog.cpp
  ui/hotkey-button-config-dialog.hpp
  ui/hotkey-button-config-dialog.cpp
  ui/websocket-button-config-dialog.hpp
  ui/websocket-button-config-dialog.cpp
  ui/streamup-toolbar-response-popover.hpp
  ui/streamup-toolbar-response-popover.cpp)

source_group("Integrations" FILES
  integrations/websocket-api.hpp
  integrations/websocket-api.cpp)

source_group("MultiDock" FILES
  multidock/multidock_utils.hpp
  multidock/multidock_utils.cpp
  multidock/multidock_dialogs.hpp
  multidock/multidock_dialogs.cpp
  multidock/persistence.hpp
  multidock/persistence.cpp
  multidock/inner_dock_host.hpp
  multidock/inner_dock_host.cpp
  multidock/add_dock_dialog.hpp
  multidock/add_dock_dialog.cpp
  multidock/dock_drop_in.hpp
  multidock/dock_drop_in.cpp
  multidock/multidock_dock.hpp
  multidock/multidock_dock.cpp
  multidock/multidock_manager.hpp
  multidock/multidock_manager.cpp)

if(BUILD_OUT_OF_TREE)
	set_target_properties_plugin(${CMAKE_PROJECT_NAME} PROPERTIES OUTPUT_NAME ${_name})
else()
	set_target_properties_obs(${PROJECT_NAME} PROPERTIES FOLDER "plugins/streamup" PREFIX "")
endif()