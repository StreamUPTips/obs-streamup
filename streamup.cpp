// Core plugin headers
#include "obs-websocket-api.h"
#include "streamup.hpp"
#include "version.h"

// Core functionality modules
#include "core/streamup-common.hpp"
#include "core/plugin-state.hpp"
#include "core/plugin-manager.hpp"
#include "core/videos.hpp"
#include "core/features.hpp"
#include "ui/features-page.hpp"
#include "ui/streamup-kit.hpp"
#include "core/source-manager.hpp"
#include "core/backup-manager.hpp"
#include "core/restore-manager.hpp"
#include "core/overlay-controls.hpp"
#include "core/google-fonts.hpp"
#include "ui/restore-dialog.hpp"
#include "integrations/websocket-api.hpp"
#include "utilities/path-utils.hpp"
#include "utilities/http-client.hpp"
#include <streamup/debug-logger.hpp>

// UI modules
#include "ui/dock/streamup-dock.hpp"
#include "ui/scene-organiser/scene-organiser-dock.hpp"
#include "ui/mixer-dock/mixer-dock.hpp"
#include "ui/source-menu-scene-switch.hpp"
#include "ui/scene-organiser/scene-canvas.hpp"
#include "ui/scene-organiser/scene-organiser-collection-data.hpp"
#include "ui/streamup-toolbar.hpp"
#include "ui/settings-manager.hpp"
#include "ui/ui-helpers.hpp"
#include <streamup/ui/window-chrome.hpp>
#include <streamup/ui/pill-button.hpp>
#include <streamup/ui/labels.hpp>
#include "ui/menu-manager.hpp"
#include "ui/notification-manager.hpp"
#include "ui/hotkey-manager.hpp"
#include "ui/splash-screen.hpp"
#include "ui/patch-notes-window.hpp"
#include "ui/studio-mode-enhancements.hpp"
#include "ui/mixer-enhancements.hpp"
#include "ui/vertical-canvas-enhancements.hpp"
#include "ui/multistream-enhancements.hpp"
#include "ui/source-tree-enhancements.hpp"
#include "ui/theme-enhancements.hpp"
#include "multidock/multidock_manager.hpp"
#include "multidock/multidock_utils.hpp"
#include "sources/adjustment-layer.hpp"
#include "sources/placeholder.hpp"

// Standard library
#include <chrono>
#include <filesystem>
#include <future>
#include <string>
#include <regex>
#include <thread>

// OBS headers
#include <obs.h>
#include <obs-data.h>
#include <obs-frontend-api.h>
#include <obs-module.h>
#include <util/platform.h>

// Qt headers - only what's needed for this file
#include <QDockWidget>
#include <QMainWindow>
#include <QTimer>
#include <atomic>
#include <QVBoxLayout>
#include <QLabel>
#include <QGroupBox>
#include <QPushButton>
#include <QStyle>
#include <QObject>
#include <QApplication>
#include <QThread>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>


using namespace StreamUP::UIStyles;
namespace su = StreamUP::UIStyles;

OBS_DECLARE_MODULE()
OBS_MODULE_AUTHOR("Andilippi");
OBS_MODULE_USE_DEFAULT_LOCALE("streamup", "en-US")

void CreateToolDialog(const char *infoText1, const char *infoText2, const char *infoText3, const QString &titleText,
		      const std::function<void()> &buttonCallback, const QString &jsonString, const char *how1, const char *how2,
		      const char *how3, const char *how4, const char *notificationMessage)
{
	StreamUP::UIHelpers::ShowDialogOnUIThread([infoText1, infoText2, infoText3, titleText, buttonCallback, jsonString, how1, how2, how3, how4,
			      notificationMessage]() {
		QByteArray titleUtf8 = titleText.toUtf8();
		const char *titleTextChar = titleUtf8.constData();
		QString titleStr = obs_module_text(titleTextChar);
		QString infoText1Str = obs_module_text(infoText1);
		QString infoText2Str = obs_module_text(infoText2);
		QString infoText3Str = obs_module_text(infoText3);
		QString howTo1Str = obs_module_text(how1);
		QString howTo2Str = obs_module_text(how2);
		QString howTo3Str = obs_module_text(how3);
		QString howTo4Str = obs_module_text(how4);

		// Branded custom window (primary StreamUP surface → brandFooter=true).
		// applyChrome's content area has zero padding, so set our own margins.
		QWidget *parentWidget = static_cast<QWidget *>(obs_frontend_get_main_window());
		su::WindowShell shell = su::makeWindow(titleStr, "v" PROJECT_VERSION, parentWidget,
						       /*brandFooter=*/true, "StreamUP");
		QDialog *dialog = shell.dialog;
		QVBoxLayout *dialogLayout = shell.content;
		dialogLayout->setContentsMargins(S(20), S(16), S(20), S(16));
		dialogLayout->setSpacing(S(8));

		dialogLayout->addLayout(StreamUP::UIHelpers::AddIconAndText(QStyle::SP_MessageBoxInformation, infoText1));
		dialogLayout->addSpacing(S(8));

		QLabel *info2 = StreamUP::UIHelpers::CreateRichTextLabel(infoText2Str, false, true, Qt::AlignTop);
		dialogLayout->addWidget(info2, 0, Qt::AlignTop);
		dialogLayout->addSpacing(S(8));

		// "How to use" section: accent sectionHeader + plain widget holding the
		// rows (replaces the legacy CreateStyledGroupBox frame).
		QWidget *info3Box = new QWidget();
		info3Box->setMinimumWidth(S(350)); // Keep specific width requirement for this dialog
		QVBoxLayout *info3BoxLayout = new QVBoxLayout(info3Box);
		info3BoxLayout->setContentsMargins(0, 0, 0, 0);
		info3BoxLayout->setSpacing(S(4));
		info3BoxLayout->addWidget(su::sectionHeader(obs_module_text("UI.Message.HowToUse")));
		QLabel *info3 = StreamUP::UIHelpers::CreateRichTextLabel(infoText3Str, false, true);
		QLabel *howTo1 = StreamUP::UIHelpers::CreateRichTextLabel(howTo1Str, false, true);
		QLabel *howTo2 = StreamUP::UIHelpers::CreateRichTextLabel(howTo2Str, false, true);
		QLabel *howTo3 = StreamUP::UIHelpers::CreateRichTextLabel(howTo3Str, false, true);
		QLabel *howTo4 = StreamUP::UIHelpers::CreateRichTextLabel(howTo4Str, false, true);
		info3BoxLayout->addWidget(info3);
		info3BoxLayout->addSpacing(S(5));
		info3BoxLayout->addWidget(howTo1);
		info3BoxLayout->addWidget(howTo2);
		info3BoxLayout->addWidget(howTo3);
		info3BoxLayout->addWidget(howTo4);

		auto *copyJsonButton = new su::PillButton(obs_module_text("WebSocket.Button.Copy"), "neutral");
		copyJsonButton->setToolTip(obs_module_text("WebSocket.Button.CopyTooltip"));
		QObject::connect(copyJsonButton, &QPushButton::clicked, [=]() { StreamUP::UIHelpers::CopyToClipboard(jsonString); });
		info3BoxLayout->addSpacing(S(8));
		info3BoxLayout->addWidget(copyJsonButton, 0, Qt::AlignLeft);
		dialogLayout->addWidget(info3Box);

		// Action buttons → footer's right-anchored slot. Cancel (outline) on the
		// left, the confirm action (primary, labelled with the dialog title) right.
		auto *cancelButton = new su::PillButton(obs_module_text("UI.Button.Cancel"), "outline");
		QObject::connect(cancelButton, &QPushButton::clicked, [dialog]() { dialog->close(); });
		shell.footerButtons->addWidget(cancelButton);

		auto *confirmButton = new su::PillButton(titleStr, "primary");
		QObject::connect(confirmButton, &QPushButton::clicked, [=]() {
			buttonCallback();
			if (notificationMessage) {
				StreamUP::NotificationManager::SendInfoNotification(titleStr, obs_module_text(notificationMessage));
			}
			dialog->close();
		});
		shell.footerButtons->addWidget(confirmButton);

		dialog->show();
	});
}

//-------------------PLUGIN MANAGEMENT AND SETTINGS-------------------

std::string SearchStringInFile(const char *path, const char *search)
{
	std::string filepath = StreamUP::PathUtils::GetMostRecentTxtFile(path);
	FILE *file = fopen(filepath.c_str(), "r");
	constexpr size_t LINE_BUFFER_SIZE = 256;
	char line[LINE_BUFFER_SIZE];
	std::regex version_regex_triple("[0-9]+\\.[0-9]+\\.[0-9]+");
	std::regex version_regex_double("[0-9]+\\.[0-9]+");
	std::regex version_regex_single("[0-9]+");

	if (file) {
		while (fgets(line, LINE_BUFFER_SIZE, file)) {
			char *found_ptr = strstr(line, search);
			if (found_ptr) {
				std::string remaining_line = std::string(found_ptr + strlen(search));
				std::smatch match;

				if (std::regex_search(remaining_line, match, version_regex_triple) && match.size() > 0) {
					fclose(file);
					return match.str(0);
				}

				if (std::regex_search(remaining_line, match, version_regex_double) && match.size() > 0) {
					fclose(file);
					return match.str(0);
				}

				if (std::regex_search(remaining_line, match, version_regex_single) && match.size() > 0) {
					fclose(file);
					return match.str(0);
				}
			}
		}
		fclose(file);
	} else {
		StreamUP::DebugLogger::LogErrorFormat("FileAccess", "Failed to open file: %s", filepath.c_str());
	}

	return "";
}


//-------------------- HELPER FUNCTIONS--------------------

void GetShowHideTransition(obs_data_t *request_data, obs_data_t *response_data, void *private_data, bool transition_type)
{
	UNUSED_PARAMETER(private_data);

	const char *scene_name = obs_data_get_string(request_data, "sceneName");
	const char *source_name = obs_data_get_string(request_data, "sourceName");

	obs_source_t *scene_source = obs_get_source_by_name(scene_name);
	if (!scene_source) {
		obs_data_set_string(response_data, "error", "Scene not found.");
		obs_data_set_bool(response_data, "success", false);
		return;
	}

	obs_scene_t *scene = obs_scene_from_source(scene_source);
	// Use recursive lookup so sources nested inside groups are found (OBS treats groups as sub-scenes)
	obs_sceneitem_t *scene_item = obs_scene_find_source_recursive(scene, source_name);
	if (!scene_item) {
		obs_data_set_string(response_data, "error", "Source not found in scene.");
		obs_data_set_bool(response_data, "success", false);
		obs_source_release(scene_source);
		return;
	}

	// Get the transition for the scene item (borrowed reference, do not release)
	obs_source_t *transition = obs_sceneitem_get_transition(scene_item, transition_type);
	if (!transition) {
		obs_data_set_string(response_data, "error", "No transition set for this item.");
		obs_data_set_bool(response_data, "success", false);
		obs_source_release(scene_source);
		return;
	}

	// Fetch transition settings
	obs_data_t *settings = obs_source_get_settings(transition);
	if (!settings) {
		StreamUP::DebugLogger::LogWarningFormat("Transitions", "Failed to get settings for transition: %s", obs_source_get_name(transition));
		obs_data_set_string(response_data, "error", "Failed to get transition settings.");
		obs_data_set_bool(response_data, "success", false);
		obs_source_release(scene_source);
		return;
	}

	// Fetch the transition duration
	uint32_t transition_duration = obs_sceneitem_get_transition_duration(scene_item, transition_type);

	// Get the transition's display name using obs_source_get_display_name, which provides the user-friendly name
	const char *transition_display_name = obs_source_get_display_name(obs_source_get_id(transition));

	// Return the display name in "transitionType" (this replaces the internal ID)
	obs_data_set_string(response_data, "transitionType", transition_display_name);

	// Add transition settings and duration to the response
	obs_data_set_obj(response_data, "transitionSettings", settings);
	obs_data_set_int(response_data, "transitionDuration", transition_duration);

	obs_data_set_bool(response_data, "success", true);

	obs_source_release(scene_source);
	obs_data_release(settings);
}

const char *GetTransitionIDFromDisplayName(const char *display_name)
{
	const char *possible_transitions[] = {"cut_transition",   "fade_transition",        "swipe_transition",
					      "slide_transition", "obs_stinger_transition", "fade_to_color_transition",
					      "wipe_transition",  "scene_as_transition",    "move_transition",
					      "shader_transition"};

	// Iterate through all known transition types
	for (size_t i = 0; i < sizeof(possible_transitions) / sizeof(possible_transitions[0]); ++i) {
		const char *transition_id = possible_transitions[i];

		// Fetch the display name for this transition type
		const char *transition_display_name = obs_source_get_display_name(transition_id);

		// Check if the display name is valid before calling strcmp
		if (transition_display_name == NULL) {
			StreamUP::DebugLogger::LogWarningFormat("Transitions", "Failed to get display name for transition ID: %s", transition_id);
			continue; // Skip to the next transition type
		}

		// Compare the provided display name with the translated display name
		if (strcmp(display_name, transition_display_name) == 0) {
			return transition_id; // Return the corresponding internal ID
		}
	}

	return NULL; // If no matching transition type is found
}

void SetShowHideTransition(obs_data_t *request_data, obs_data_t *response_data, void *private_data, bool show_transition)
{
	UNUSED_PARAMETER(private_data);

	const char *scene_name = obs_data_get_string(request_data, "sceneName");
	const char *source_name = obs_data_get_string(request_data, "sourceName");
	const char *transition_display_name = obs_data_get_string(request_data, "transitionType"); // Expecting display name
	obs_data_t *transition_settings = obs_data_get_obj(request_data, "transitionSettings");
	uint32_t transition_duration = obs_data_get_int(request_data, "transitionDuration");

	// Find the internal transition ID from the display name
	const char *transition_type = GetTransitionIDFromDisplayName(transition_display_name);
	if (!transition_type) {
		obs_data_set_string(response_data, "error", "Invalid transition display name.");
		obs_data_set_bool(response_data, "success", false);
		obs_data_release(transition_settings);
		return;
	}

	obs_source_t *scene_source = obs_get_source_by_name(scene_name);
	if (!scene_source) {
		obs_data_set_string(response_data, "error", "Scene not found.");
		obs_data_set_bool(response_data, "success", false);
		obs_data_release(transition_settings);
		return;
	}

	obs_scene_t *scene = obs_scene_from_source(scene_source);
	// Use recursive lookup so sources nested inside groups are found (OBS treats groups as sub-scenes)
	obs_sceneitem_t *scene_item = obs_scene_find_source_recursive(scene, source_name);
	if (!scene_item) {
		obs_data_set_string(response_data, "error", "Source not found in scene.");
		obs_data_set_bool(response_data, "success", false);
		obs_source_release(scene_source);
		obs_data_release(transition_settings);
		return;
	}

	// Create the transition using the internal transition ID (from the display name)
	obs_source_t *transition = obs_source_create_private(transition_type, "Scene Transition", NULL);
	if (!transition) {
		obs_data_set_string(response_data, "error", "Unable to create transition of specified type.");
		obs_data_set_bool(response_data, "success", false);
		obs_source_release(scene_source);
		obs_data_release(transition_settings);
		return;
	}

	if (transition_settings) {
		obs_source_update(transition, transition_settings);
	}

	// Set the transition and its duration
	obs_sceneitem_set_transition(scene_item, show_transition, transition);
	obs_sceneitem_set_transition_duration(scene_item, show_transition, transition_duration);

	obs_data_set_bool(response_data, "success", true);

	obs_source_release(transition);
	obs_source_release(scene_source);
	obs_data_release(transition_settings);
}

//--------------------WEBSOCKET VENDOR REQUESTS--------------------
obs_websocket_vendor vendor = nullptr;

//--------------------SELECTION CHANGED EVENT--------------------
// Emits vendor event "SelectionChanged" { "selectedSource": "<name>" | "None" }
// whenever the selected source in the current scene changes, so external tools
// (Streamer.bot / Stream Deck) can react instantly with no polling. Selection is
// the only source state with no built-in OBS event (lock/visibility already have
// SceneItemLockStateChanged / SceneItemEnableStateChanged).
static obs_source_t *g_streamup_sel_scene = nullptr; // hooked scene (owns a +1 ref)
static obs_source_t *g_streamup_program_scene = nullptr; // Program, when it is another scene (owns a +1 ref)
// True between SCENE_COLLECTION_CHANGING and SCENE_COLLECTION_CHANGED. The hook
// owns a real reference to the live scene, so it has to let go before OBS clears
// the collection, or OBS finds the scene still referenced, logs "Not all sources
// were cleared when clearing scene data" and can take the whole app down with it.
static bool g_streamup_sel_collection_changing = false;

// With the WebSocket API switched off there is nobody to tell, so neither
// event does its scene walk.
static bool StreamUpEventsWanted()
{
	return vendor && StreamUP::Features::IsOn("websocket");
}

static void StreamUpEmitSelectionChanged()
{
	if (!StreamUpEventsWanted())
		return;
	int count = StreamUP::SourceManager::GetSelectedSourceCount();
	const char *sel = StreamUP::SourceManager::GetSelectedSourceFromCurrentScene();
	obs_data_t *d = obs_data_create();
	obs_data_set_int(d, "count", count);
	if (count == 1 && sel && *sel)
		obs_data_set_string(d, "selectedSource", sel);
	else if (count > 1)
		obs_data_set_string(d, "selectedSource", "Multiple");
	else
		obs_data_set_string(d, "selectedSource", "None");
	obs_websocket_vendor_emit_event(vendor, "SelectionChanged", d);
	obs_data_release(d);
}

// Both of the emitters below walk scenes, and both are called from an OBS item
// signal. That is a deadlock waiting to happen: obs_sceneitem_set_locked (and
// friends) hold the scene's own mutex while they signal, so answering the
// signal by enumerating that scene takes the same non-recursive lock a second
// time on the same thread. Lock All Sources walks every scene locking items,
// each successful change fires item_locked, and the handler tried to re-scan
// every scene from inside the walk. OBS sat there waiting on itself.
//
// So the work is posted to the Qt event loop, where no OBS lock is held, and
// coalesced: locking 200 items in one press queues one scan, not 200.
static std::atomic<bool> g_streamup_selection_pending{false};
static std::atomic<bool> g_streamup_source_state_pending{false};

static void StreamUpQueueEmit(std::atomic<bool> &pending, void (*emitFn)())
{
	if (!vendor)
		return;

	bool expected = false;
	if (!pending.compare_exchange_strong(expected, true))
		return; // one is already queued and will see this change too

	QApplication *app = qobject_cast<QApplication *>(QApplication::instance());
	if (!app) {
		pending = false;
		return;
	}

	QMetaObject::invokeMethod(
		app,
		[&pending, emitFn]() {
			pending = false;
			emitFn();
		},
		Qt::QueuedConnection);
}

static void StreamUpOnItemSelect(void *, calldata_t *)
{
	StreamUpQueueEmit(g_streamup_selection_pending, StreamUpEmitSelectionChanged);
}

// Emits vendor event "SourceStateChanged" carrying the aggregate lock state
// (current scene + all scenes) and the selected source's visibility, so a
// Stream Deck key can stay in sync when a source is (un)locked or shown/hidden
// directly in OBS. Fires on the current scene's item_locked / item_visible.
static void StreamUpEmitSourceStateChanged()
{
	if (!StreamUpEventsWanted())
		return;
	obs_data_t *d = obs_data_create();
	obs_data_set_bool(d, "allLocked", StreamUP::SourceManager::AreAllSourcesLockedInAllScenes());
	obs_data_set_bool(d, "currentSceneLocked", StreamUP::SourceManager::AreAllSourcesLockedInCurrentScene());
	obs_data_set_bool(d, "selectedVisible", StreamUP::SourceManager::CheckIfAnySelectedVisible());
	obs_data_set_int(d, "selectionCount", StreamUP::SourceManager::GetSelectedSourceCount());
	obs_websocket_vendor_emit_event(vendor, "SourceStateChanged", d);
	obs_data_release(d);
}

static void StreamUpOnItemState(void *, calldata_t *)
{
	StreamUpQueueEmit(g_streamup_source_state_pending, StreamUpEmitSourceStateChanged);
}

static void StreamUpUnhookSelectionScene()
{
	if (g_streamup_program_scene) {
		signal_handler_t *psh = obs_source_get_signal_handler(g_streamup_program_scene);
		signal_handler_disconnect(psh, "item_locked", StreamUpOnItemState, nullptr);
		signal_handler_disconnect(psh, "item_visible", StreamUpOnItemState, nullptr);
		obs_source_release(g_streamup_program_scene);
		g_streamup_program_scene = nullptr;
	}

	if (!g_streamup_sel_scene)
		return;

	signal_handler_t *osh = obs_source_get_signal_handler(g_streamup_sel_scene);
	signal_handler_disconnect(osh, "item_select", StreamUpOnItemSelect, nullptr);
	signal_handler_disconnect(osh, "item_deselect", StreamUpOnItemSelect, nullptr);
	signal_handler_disconnect(osh, "item_locked", StreamUpOnItemState, nullptr);
	signal_handler_disconnect(osh, "item_visible", StreamUpOnItemState, nullptr);
	obs_source_release(g_streamup_sel_scene);
	g_streamup_sel_scene = nullptr;
}

static void StreamUpHookSelectionScene()
{
	// Unhook the previously-hooked scene, if any.
	StreamUpUnhookSelectionScene();

	// Never hook while the collection is being torn down or swapped in: the
	// "current scene" at that point belongs to a collection on its way out.
	if (g_streamup_sel_collection_changing)
		return;

	// Hook the scene the Sources list shows: the preview in Studio Mode, else
	// the current scene (GetSelectionScene returns a new ref we keep).
	obs_source_t *scene = StreamUP::SourceManager::GetSelectionScene();

	// In Studio Mode the Program scene is a second one. "currentSceneLocked"
	// is about that one, so its item changes are still watched.
	obs_source_t *program = obs_frontend_get_current_scene();
	if (program && program != scene) {
		signal_handler_t *psh = obs_source_get_signal_handler(program);
		signal_handler_connect(psh, "item_locked", StreamUpOnItemState, nullptr);
		signal_handler_connect(psh, "item_visible", StreamUpOnItemState, nullptr);
		g_streamup_program_scene = program;
	} else {
		obs_source_release(program);
	}

	if (scene) {
		signal_handler_t *sh = obs_source_get_signal_handler(scene);
		signal_handler_connect(sh, "item_select", StreamUpOnItemSelect, nullptr);
		signal_handler_connect(sh, "item_deselect", StreamUpOnItemSelect, nullptr);
		signal_handler_connect(sh, "item_locked", StreamUpOnItemState, nullptr);
		signal_handler_connect(sh, "item_visible", StreamUpOnItemState, nullptr);
		g_streamup_sel_scene = scene;
	}
}

static void StreamUpSelectionFrontendEvent(enum obs_frontend_event event, void *)
{
	switch (event) {
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGING:
		// Drop the reference before OBS clears the old collection's scenes.
		g_streamup_sel_collection_changing = true;
		StreamUpUnhookSelectionScene();
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
		g_streamup_sel_collection_changing = false;
		StreamUpHookSelectionScene();
		StreamUpEmitSelectionChanged();
		StreamUpEmitSourceStateChanged();
		break;
	case OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN:
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP:
	case OBS_FRONTEND_EVENT_EXIT:
		// Same again for shutdown: OBS clears scene data on the way out.
		//
		// SCRIPTING_SHUTDOWN is the one that matters: OBSBasic raises it on the
		// line directly above its ClearSceneData() call, which is the last
		// moment a reference can be handed back. The other two are too late -
		// EXIT lands after the clear (measured at 8ms after, every time), and
		// CLEANUP is raised by ClearSceneData itself only once it has already
		// removed every source. They stay listed as a backstop for teardown
		// orders that skip the scripting event. The scene stayed alive
		// through the clear, taking its whole item tree with it ("Not all
		// sources were cleared when clearing scene data"), and the release that
		// finally came landed on sources OBS had already force-destroyed:
		// "Double destroy just occurred", then a crash in scene_destroy walking
		// a freed sceneitem. CLEANUP fires before the clear, which is where a
		// reference to the current scene has to be given back.
		g_streamup_sel_collection_changing = true;
		StreamUpUnhookSelectionScene();
		break;
	case OBS_FRONTEND_EVENT_FINISHED_LOADING: // initial hook once OBS is up
	case OBS_FRONTEND_EVENT_SCENE_CHANGED:     // re-hook + report on scene switch
	case OBS_FRONTEND_EVENT_PREVIEW_SCENE_CHANGED: // the selection follows the preview
	case OBS_FRONTEND_EVENT_STUDIO_MODE_ENABLED:
	case OBS_FRONTEND_EVENT_STUDIO_MODE_DISABLED:
		// SCENE_CHANGED fires while a collection is loading, pointing at scenes
		// that are still being built. Ignore those; CHANGED does the re-hook.
		if (g_streamup_sel_collection_changing)
			break;
		StreamUpHookSelectionScene();
		StreamUpEmitSelectionChanged();
		StreamUpEmitSourceStateChanged();
		break;
	default:
		break;
	}
}

static void StreamUpSelectionCleanup()
{
	obs_frontend_remove_event_callback(StreamUpSelectionFrontendEvent, nullptr);
	StreamUpUnhookSelectionScene();
}

void SettingsDialog()
{
	// Settings dialog functionality moved to StreamUP::SettingsManager module
	StreamUP::SettingsManager::ShowSettingsDialog();
}

//--------------------WEBSOCKET REGISTRATION--------------------
// Every request goes through this. A request whose part of StreamUP is
// switched off (or with the WebSocket API itself off) answers with a readable
// error instead of vanishing, so a Streamer.bot action says why it failed.
struct GatedRequest {
	obs_websocket_request_callback_function fn;
	const char *feature; // nullptr: belongs to the WebSocket API only
};

static void GatedTrampoline(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	auto *g = static_cast<GatedRequest *>(private_data);
	const char *off = nullptr;
	if (!StreamUP::Features::IsOn("websocket"))
		off = "websocket";
	else if (g->feature && !StreamUP::Features::IsOn(g->feature))
		off = g->feature;
	if (off) {
		obs_data_set_bool(response_data, "success", false);
		obs_data_set_string(response_data, "error",
				    StreamUP::Features::SwitchedOffMessage(QString::fromUtf8(off)).toUtf8().constData());
		obs_data_set_string(response_data, "feature", off);
		return;
	}
	g->fn(request_data, response_data, nullptr);
}

static void RegisterGated(const char *name, obs_websocket_request_callback_function fn, const char *feature)
{
	// Lives for the session, like the vendor itself.
	auto *g = new GatedRequest{fn, feature};
	obs_websocket_vendor_register_request(vendor, name, GatedTrampoline, g);
}

static void RegisterWebsocketRequests()
{
	blog(LOG_INFO, "[StreamUP] RegisterWebsocketRequests: Starting WebSocket vendor registration");
	vendor = obs_websocket_register_vendor("streamup");
	if (!vendor) {
		blog(LOG_WARNING, "[StreamUP] RegisterWebsocketRequests: Failed to register WebSocket vendor - obs-websocket may not be available");
		return;
	}
	blog(LOG_INFO, "[StreamUP] RegisterWebsocketRequests: WebSocket vendor registered successfully");

	// Register new properly named commands (PascalCase following OBS WebSocket conventions)
	// Utility commands
	RegisterGated("GetStreamBitrate", StreamUP::WebSocketAPI::WebsocketRequestBitrate, nullptr);
	RegisterGated("GetPluginVersion", StreamUP::WebSocketAPI::WebsocketRequestVersion, nullptr);
	
	// Plugin management
	RegisterGated("CheckRequiredPlugins", StreamUP::WebSocketAPI::WebsocketRequestCheckPlugins, nullptr);
	
	// Source management
	RegisterGated("ToggleLockAllSources", StreamUP::WebSocketAPI::WebsocketRequestLockAllSources, nullptr);
	RegisterGated("ToggleLockCurrentSceneSources", StreamUP::WebSocketAPI::WebsocketRequestLockCurrentSources, nullptr);
	RegisterGated("GetAllSourcesLocked", StreamUP::WebSocketAPI::WebsocketRequestGetAllSourcesLocked, nullptr);
	RegisterGated("GetCurrentSceneSourcesLocked", StreamUP::WebSocketAPI::WebsocketRequestGetCurrentSceneSourcesLocked, nullptr);
	RegisterGated("GetSelectedVisibility", StreamUP::WebSocketAPI::WebsocketRequestGetSelectedVisibility, nullptr);
	RegisterGated("RefreshAudioMonitoring", StreamUP::WebSocketAPI::WebsocketRequestRefreshAudioMonitoring, nullptr);
	RegisterGated("RefreshBrowserSources", StreamUP::WebSocketAPI::WebsocketRequestRefreshBrowserSources, nullptr);
	RegisterGated("GetSelectedSource", StreamUP::WebSocketAPI::WebsocketRequestGetCurrentSelectedSource, nullptr);
	
	// Transition management
	RegisterGated("GetShowTransition", StreamUP::WebSocketAPI::WebsocketRequestGetShowTransition, nullptr);
	RegisterGated("GetHideTransition", StreamUP::WebSocketAPI::WebsocketRequestGetHideTransition, nullptr);
	RegisterGated("SetShowTransition", StreamUP::WebSocketAPI::WebsocketRequestSetShowTransition, nullptr);
	RegisterGated("SetHideTransition", StreamUP::WebSocketAPI::WebsocketRequestSetHideTransition, nullptr);
	
	// File and output management
	RegisterGated("GetRecordingOutputPath", StreamUP::WebSocketAPI::WebsocketRequestGetOutputFilePath, nullptr);
	RegisterGated("GetVLCCurrentFile", StreamUP::WebSocketAPI::WebsocketRequestVLCGetCurrentFile, nullptr);
	RegisterGated("LoadStreamUpFile", StreamUP::WebSocketAPI::WebsocketLoadStreamupFile, nullptr);
	
	// Backup
	RegisterGated("CreateBackup", StreamUP::WebSocketAPI::WebsocketRequestCreateBackup, "backup");
	RegisterGated("GetBackupInfo", StreamUP::WebSocketAPI::WebsocketRequestGetBackupInfo, "backup");

	// Overlay controls
	RegisterGated("GetOverlays", StreamUP::WebSocketAPI::WebsocketGetOverlays, nullptr);
	RegisterGated("RegisterOverlay", StreamUP::WebSocketAPI::WebsocketRegisterOverlay, nullptr);
	RegisterGated("GroupSceneItems", StreamUP::WebSocketAPI::WebsocketGroupSceneItems, nullptr);
	RegisterGated("GetOverlayControls", StreamUP::WebSocketAPI::WebsocketGetOverlayControls, nullptr);
	RegisterGated("SetOverlayControl", StreamUP::WebSocketAPI::WebsocketSetOverlayControl, nullptr);
	RegisterGated("ResetOverlayControls", StreamUP::WebSocketAPI::WebsocketResetOverlayControls, nullptr);
	RegisterGated("ApplyOverlayPreset", StreamUP::WebSocketAPI::WebsocketApplyOverlayPreset, nullptr);
	RegisterGated("OpenOverlayControls", StreamUP::WebSocketAPI::WebsocketOpenOverlayControls, nullptr);
	RegisterGated("RunOverlayAction", StreamUP::WebSocketAPI::WebsocketRunOverlayAction, nullptr);
	RegisterGated("GetMyProducts", StreamUP::WebSocketAPI::WebsocketGetMyProducts, nullptr);
	RegisterGated("OpenMyProducts", StreamUP::WebSocketAPI::WebsocketOpenMyProducts, nullptr);

	// Vendor events so a Stream Deck key or Streamer.bot action showing an
	// overlay control stays in step with the panel.
	if (StreamUP::OverlayControls::Notifier *notifier = StreamUP::OverlayControls::GetNotifier()) {
		QObject::connect(notifier, &StreamUP::OverlayControls::Notifier::controlChanged,
				 [](const QString &overlayId, const QString &controlId) {
					 QJsonValue value;
					 if (!vendor || !StreamUP::OverlayControls::GetControlValue(overlayId, controlId, value))
						 return;
					 obs_data_t *d = obs_data_create();
					 obs_data_set_string(d, "overlay", overlayId.toUtf8().constData());
					 obs_data_set_string(d, "control", controlId.toUtf8().constData());
					 if (value.isBool()) {
						 obs_data_set_bool(d, "value", value.toBool());
					 } else if (value.isDouble()) {
						 obs_data_set_double(d, "value", value.toDouble());
					 } else if (value.isArray() || value.isObject()) {
						 // Lists and objects travel as JSON text in the event.
						 const QByteArray json = value.isArray()
							 ? QJsonDocument(value.toArray()).toJson(QJsonDocument::Compact)
							 : QJsonDocument(value.toObject()).toJson(QJsonDocument::Compact);
						 obs_data_set_string(d, "value", json.constData());
					 } else {
						 obs_data_set_string(d, "value", value.toString().toUtf8().constData());
					 }
					 obs_websocket_vendor_emit_event(vendor, "OverlayControlChanged", d);
					 obs_data_release(d);
				 });
		QObject::connect(notifier, &StreamUP::OverlayControls::Notifier::overlayReset, [](const QString &overlayId) {
			if (!vendor)
				return;
			obs_data_t *d = obs_data_create();
			obs_data_set_string(d, "overlay", overlayId.toUtf8().constData());
			obs_websocket_vendor_emit_event(vendor, "OverlayReset", d);
			obs_data_release(d);
		});
	}

	// Source properties
	RegisterGated("GetBlendingMethod", StreamUP::WebSocketAPI::WebsocketRequestGetBlendingMethod, nullptr);
	RegisterGated("SetBlendingMethod", StreamUP::WebSocketAPI::WebsocketRequestSetBlendingMethod, nullptr);
	RegisterGated("GetDeinterlacing", StreamUP::WebSocketAPI::WebsocketRequestGetDeinterlacing, nullptr);
	RegisterGated("SetDeinterlacing", StreamUP::WebSocketAPI::WebsocketRequestSetDeinterlacing, nullptr);
	RegisterGated("GetScaleFiltering", StreamUP::WebSocketAPI::WebsocketRequestGetScaleFiltering, nullptr);
	RegisterGated("SetScaleFiltering", StreamUP::WebSocketAPI::WebsocketRequestSetScaleFiltering, nullptr);
	RegisterGated("GetDownmixMono", StreamUP::WebSocketAPI::WebsocketRequestGetDownmixMono, nullptr);
	RegisterGated("SetDownmixMono", StreamUP::WebSocketAPI::WebsocketRequestSetDownmixMono, nullptr);

	// Placeholder source
	RegisterGated("SetPlaceholder", StreamUP::Placeholder::SetRequest, "placeholder");
	RegisterGated("GetPlaceholder", StreamUP::Placeholder::GetRequest, "placeholder");
	
	// UI interaction
	RegisterGated("OpenSourceProperties", StreamUP::WebSocketAPI::WebsocketOpenSourceProperties, nullptr);
	RegisterGated("OpenSourceFilters", StreamUP::WebSocketAPI::WebsocketOpenSourceFilters, nullptr);
	RegisterGated("OpenSourceInteraction", StreamUP::WebSocketAPI::WebsocketOpenSourceInteract, nullptr);
	RegisterGated("OpenSceneFilters", StreamUP::WebSocketAPI::WebsocketOpenSceneFilters, nullptr);
	
	// Video capture device management
	RegisterGated("ActivateAllVideoCaptureDevices", StreamUP::WebSocketAPI::WebsocketActivateAllVideoCaptureDevices, nullptr);
	RegisterGated("DeactivateAllVideoCaptureDevices", StreamUP::WebSocketAPI::WebsocketDeactivateAllVideoCaptureDevices, nullptr);
	RegisterGated("RefreshAllVideoCaptureDevices", StreamUP::WebSocketAPI::WebsocketRefreshAllVideoCaptureDevices, nullptr);

	// Transition copy/paste
	RegisterGated("CopyShowTransition", StreamUP::WebSocketAPI::WebsocketCopyShowTransition, nullptr);
	RegisterGated("CopyHideTransition", StreamUP::WebSocketAPI::WebsocketCopyHideTransition, nullptr);
	RegisterGated("PasteShowTransition", StreamUP::WebSocketAPI::WebsocketPasteShowTransition, nullptr);
	RegisterGated("PasteHideTransition", StreamUP::WebSocketAPI::WebsocketPasteHideTransition, nullptr);

	// Group and visibility management
	RegisterGated("GroupSelectedSources", StreamUP::WebSocketAPI::WebsocketGroupSelectedSources, nullptr);
	RegisterGated("ToggleVisibilitySelectedSources", StreamUP::WebSocketAPI::WebsocketToggleVisibilitySelectedSources, nullptr);

	// Backward compatibility - register old command names (deprecated)
	RegisterGated("getOutputFilePath", StreamUP::WebSocketAPI::WebsocketRequestGetOutputFilePath, nullptr);
	RegisterGated("getCurrentSource", StreamUP::WebSocketAPI::WebsocketRequestGetCurrentSelectedSource, nullptr);
	RegisterGated("getShowTransition", StreamUP::WebSocketAPI::WebsocketRequestGetShowTransition, nullptr);
	RegisterGated("getHideTransition", StreamUP::WebSocketAPI::WebsocketRequestGetHideTransition, nullptr);
	RegisterGated("setShowTransition", StreamUP::WebSocketAPI::WebsocketRequestSetShowTransition, nullptr);
	RegisterGated("setHideTransition", StreamUP::WebSocketAPI::WebsocketRequestSetHideTransition, nullptr);
	RegisterGated("toggleLockCurrentSources", StreamUP::WebSocketAPI::WebsocketRequestLockCurrentSources, nullptr);
	RegisterGated("toggleLockAllSources", StreamUP::WebSocketAPI::WebsocketRequestLockAllSources, nullptr);
	RegisterGated("getBitrate", StreamUP::WebSocketAPI::WebsocketRequestBitrate, nullptr);
	RegisterGated("version", StreamUP::WebSocketAPI::WebsocketRequestVersion, nullptr);
	RegisterGated("check_plugins", StreamUP::WebSocketAPI::WebsocketRequestCheckPluginsForProduct, nullptr);
	RegisterGated("refresh_audio_monitoring", StreamUP::WebSocketAPI::WebsocketRequestRefreshAudioMonitoring, nullptr);
	RegisterGated("refresh_browser_sources", StreamUP::WebSocketAPI::WebsocketRequestRefreshBrowserSources, nullptr);
	RegisterGated("vlcGetCurrentFile", StreamUP::WebSocketAPI::WebsocketRequestVLCGetCurrentFile, nullptr);
	RegisterGated("openSourceProperties", StreamUP::WebSocketAPI::WebsocketOpenSourceProperties, nullptr);
	RegisterGated("openSourceFilters", StreamUP::WebSocketAPI::WebsocketOpenSourceFilters, nullptr);
	RegisterGated("openSourceInteract", StreamUP::WebSocketAPI::WebsocketOpenSourceInteract, nullptr);
	RegisterGated("openSceneFilters", StreamUP::WebSocketAPI::WebsocketOpenSceneFilters, nullptr);
	RegisterGated("loadStreamupFile", StreamUP::WebSocketAPI::WebsocketLoadStreamupFile, nullptr);

	blog(LOG_INFO, "[StreamUP] RegisterWebsocketRequests: All WebSocket requests registered successfully");
}


static void LoadStreamUPDock()
{
	blog(LOG_INFO, "[StreamUP] LoadStreamUPDock: Starting StreamUP dock creation");

	const auto main_window = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	if (!main_window) {
		blog(LOG_ERROR, "[StreamUP] LoadStreamUPDock: Failed to get main window");
		return;
	}
	blog(LOG_INFO, "[StreamUP] LoadStreamUPDock: Got main window");

	blog(LOG_INFO, "[StreamUP] LoadStreamUPDock: Pushing UI translation");
	obs_frontend_push_ui_translation(obs_module_get_string);

	blog(LOG_INFO, "[StreamUP] LoadStreamUPDock: Creating StreamUPDock widget");

#ifdef __APPLE__
	blog(LOG_INFO, "[StreamUP] Mac: About to create StreamUPDock widget");
#endif

	StreamUPDock *dock_widget = nullptr;
	try {
		dock_widget = new StreamUPDock(main_window);
	} catch (const std::exception& e) {
		blog(LOG_ERROR, "[StreamUP] LoadStreamUPDock: Exception creating StreamUPDock: %s", e.what());
		obs_frontend_pop_ui_translation();
		return;
	} catch (...) {
		blog(LOG_ERROR, "[StreamUP] LoadStreamUPDock: Unknown exception creating StreamUPDock");
		obs_frontend_pop_ui_translation();
		return;
	}

	if (!dock_widget) {
		blog(LOG_ERROR, "[StreamUP] LoadStreamUPDock: Failed to create StreamUPDock widget");
		obs_frontend_pop_ui_translation();
		return;
	}
	blog(LOG_INFO, "[StreamUP] LoadStreamUPDock: StreamUPDock widget created successfully");

	const QString title = QString::fromUtf8(obs_module_text("Dock.Title"));
	const auto name = "StreamUPDock";
	blog(LOG_INFO, "[StreamUP] LoadStreamUPDock: Dock title: %s", title.toUtf8().constData());

	blog(LOG_INFO, "[StreamUP] LoadStreamUPDock: Using new API - adding dock by ID");
	obs_frontend_add_dock_by_id(name, title.toUtf8().constData(), dock_widget);
	blog(LOG_INFO, "[StreamUP] LoadStreamUPDock: Dock added to frontend");

	obs_frontend_pop_ui_translation();
	blog(LOG_INFO, "[StreamUP] LoadStreamUPDock: StreamUP dock creation completed");
}

// Global Scene Organiser dock instance
static StreamUP::SceneOrganiser::SceneOrganiserDock* globalSceneOrganiserNormal = nullptr;
// The Vertical dock only exists while Aitum's vertical canvas does. It is
// created when the canvas turns up (at load, or later via CANVAS_ADDED) and
// torn down when the canvas goes away, so people who do not run the Vertical
// Canvas plugin never see an empty dock.
static StreamUP::SceneOrganiser::SceneOrganiserDock* globalSceneOrganiserVertical = nullptr;
static const char *const kVerticalDockId = "StreamUPSceneOrganiserVertical";
// Set once OBS has finished loading. A dock created after that point never
// receives FINISHED_LOADING itself, so it has to be told to run its initial load.
static bool s_obsFinishedLoading = false;

namespace StreamUP {
bool ObsFinishedLoading()
{
	return s_obsFinishedLoading;
}
} // namespace StreamUP

static void LoadSceneOrganiserDocks()
{
	blog(LOG_INFO, "[StreamUP] LoadSceneOrganiserDocks: Starting Scene Organiser dock creation");

	const auto main_window = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	if (!main_window) {
		blog(LOG_ERROR, "[StreamUP] LoadSceneOrganiserDocks: Failed to get main window");
		return;
	}
	blog(LOG_INFO, "[StreamUP] LoadSceneOrganiserDocks: Got main window");

	obs_frontend_push_ui_translation(obs_module_get_string);

	// Always create Normal Canvas Scene Organiser
	blog(LOG_INFO, "[StreamUP] LoadSceneOrganiserDocks: Creating Normal Canvas Scene Organiser");

#ifdef __APPLE__
	blog(LOG_INFO, "[StreamUP] Mac: About to create Normal Canvas Scene Organiser");
#endif

	try {
		globalSceneOrganiserNormal = new StreamUP::SceneOrganiser::SceneOrganiserDock(
			StreamUP::SceneOrganiser::CanvasType::Normal, main_window);
	} catch (const std::exception& e) {
		blog(LOG_ERROR, "[StreamUP] LoadSceneOrganiserDocks: Exception creating Normal Scene Organiser: %s", e.what());
		obs_frontend_pop_ui_translation();
		return;
	} catch (...) {
		blog(LOG_ERROR, "[StreamUP] LoadSceneOrganiserDocks: Unknown exception creating Normal Scene Organiser");
		obs_frontend_pop_ui_translation();
		return;
	}

	if (!globalSceneOrganiserNormal) {
		blog(LOG_ERROR, "[StreamUP] LoadSceneOrganiserDocks: Failed to create Normal Scene Organiser");
		obs_frontend_pop_ui_translation();
		return;
	}
	blog(LOG_INFO, "[StreamUP] LoadSceneOrganiserDocks: Normal Canvas Scene Organiser created successfully");

	const QString normalTitle = QString::fromUtf8(obs_module_text("SceneOrganiser.Label.NormalCanvas"));
	const auto normalName = "StreamUPSceneOrganiserNormal";

	blog(LOG_INFO, "[StreamUP] LoadSceneOrganiserDocks: Adding Normal dock with new API");
	obs_frontend_add_dock_by_id(normalName, normalTitle.toUtf8().constData(), globalSceneOrganiserNormal);
	blog(LOG_INFO, "[StreamUP] LoadSceneOrganiserDocks: Normal Canvas dock added");


	obs_frontend_pop_ui_translation();
	blog(LOG_INFO, "[StreamUP] LoadSceneOrganiserDocks: Scene Organiser dock creation completed");
}

// Create the Vertical Scene Organiser dock, if Aitum's vertical canvas is
// present and we have not already made one. Safe to call repeatedly.
static void CreateVerticalSceneOrganiserDock()
{
	if (globalSceneOrganiserVertical)
		return;
	if (!StreamUP::SceneOrganiser::Canvas::VerticalAvailable())
		return;

	// The Scenes dock gates on this at load; the Vertical one is built from
	// canvas events instead and used to skip the check entirely, so turning the
	// Scene Organiser module off still left a vertical dock running.
	// What this session started with, so a runtime flip cannot give a
	// Vertical dock with no Normal dock and no collection data behind it.
	if (!StreamUP::Features::IsActive("scene-organiser"))
		return;

	const auto main_window = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	if (!main_window)
		return;

	obs_frontend_push_ui_translation(obs_module_get_string);

	try {
		globalSceneOrganiserVertical = new StreamUP::SceneOrganiser::SceneOrganiserDock(
			StreamUP::SceneOrganiser::CanvasType::Vertical, main_window);
	} catch (const std::exception &e) {
		blog(LOG_ERROR, "[StreamUP] Failed to create Vertical Scene Organiser: %s", e.what());
		obs_frontend_pop_ui_translation();
		return;
	} catch (...) {
		blog(LOG_ERROR, "[StreamUP] Failed to create Vertical Scene Organiser");
		obs_frontend_pop_ui_translation();
		return;
	}

	const QString verticalTitle = QString::fromUtf8(obs_module_text("SceneOrganiser.Label.VerticalCanvas"));
	obs_frontend_add_dock_by_id(kVerticalDockId, verticalTitle.toUtf8().constData(), globalSceneOrganiserVertical);

	obs_frontend_pop_ui_translation();

	// A scene collection restores its canvases without raising CANVAS_ADDED
	// (only runtime creation does), so this dock is usually built from the
	// FINISHED_LOADING handler below - i.e. while that event is being
	// dispatched, which its own callback registered too late to receive. Same
	// for a canvas created mid-session. Without this kick the dock never loads
	// its config or scenes and stays permanently empty, and because the canvas
	// signal handlers gate on m_initialLoadComplete, new vertical scenes never
	// appear either.
	if (s_obsFinishedLoading)
		globalSceneOrganiserVertical->performInitialLoad();

	blog(LOG_INFO, "[StreamUP] Vertical Scene Organiser dock added");
}

// Remove the Vertical dock when its canvas disappears. obs_frontend_remove_dock
// deletes the widget, so just drop our pointer afterwards.
static void DestroyVerticalSceneOrganiserDock()
{
	if (!globalSceneOrganiserVertical)
		return;

	obs_frontend_remove_dock(kVerticalDockId);
	globalSceneOrganiserVertical = nullptr;
	blog(LOG_INFO, "[StreamUP] Vertical Scene Organiser dock removed");
}

// Canvas come-and-go. Aitum registers its canvas during its own load, which can
// land either side of ours, so we check on CANVAS_ADDED and again once OBS has
// finished loading.
static void OnCanvasChanged(enum obs_frontend_event event, void *private_data)
{
	UNUSED_PARAMETER(private_data);

	switch (event) {
	case OBS_FRONTEND_EVENT_CANVAS_ADDED:
		CreateVerticalSceneOrganiserDock();
		break;
	case OBS_FRONTEND_EVENT_EXIT:
		// Drop the dock while the canvas is still alive and OBS is still on the
		// UI thread. Waiting for the widget's destructor means racing canvas
		// teardown to disconnect our signal handlers.
		DestroyVerticalSceneOrganiserDock();
		break;
	case OBS_FRONTEND_EVENT_CANVAS_REMOVED:
		// The removed canvas is not named in the event, so just re-check
		// whether ours is still there.
		if (!StreamUP::SceneOrganiser::Canvas::VerticalAvailable())
			DestroyVerticalSceneOrganiserDock();
		break;
	default:
		break;
	}
}

// Function to apply scene organiser visibility changes
void ApplySceneOrganiserVisibility()
{
	// This function is maintained for compatibility but no longer needed
	// since Scene Organisers are now always enabled
	StreamUP::DebugLogger::LogDebug("SceneOrganiser", "Visibility", "ApplySceneOrganiserVisibility called - Scene Organisers are now always enabled");
}

static StreamUPToolbar* globalToolbar = nullptr;

// Forward declarations
void ApplyToolbarVisibility();
void ApplyToolbarPosition();
void ApplyToolbarSize();
void ApplyToolbarAlignment();

static void LoadStreamUPToolbar()
{
	blog(LOG_INFO, "[StreamUP] LoadStreamUPToolbar: Starting toolbar creation");

	const auto main_window = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	if (!main_window) {
		blog(LOG_ERROR, "[StreamUP] LoadStreamUPToolbar: Failed to get main window");
		return;
	}
	blog(LOG_INFO, "[StreamUP] LoadStreamUPToolbar: Got main window");

	obs_frontend_push_ui_translation(obs_module_get_string);

	blog(LOG_INFO, "[StreamUP] LoadStreamUPToolbar: Creating StreamUPToolbar");

#ifdef __APPLE__
	blog(LOG_INFO, "[StreamUP] Mac: About to create StreamUPToolbar");
#endif

	try {
		globalToolbar = new StreamUPToolbar(main_window);
	} catch (const std::exception& e) {
		blog(LOG_ERROR, "[StreamUP] LoadStreamUPToolbar: Exception creating StreamUPToolbar: %s", e.what());
		obs_frontend_pop_ui_translation();
		return;
	} catch (...) {
		blog(LOG_ERROR, "[StreamUP] LoadStreamUPToolbar: Unknown exception creating StreamUPToolbar");
		obs_frontend_pop_ui_translation();
		return;
	}

	if (!globalToolbar) {
		blog(LOG_ERROR, "[StreamUP] LoadStreamUPToolbar: Failed to create StreamUPToolbar");
		obs_frontend_pop_ui_translation();
		return;
	}
	blog(LOG_INFO, "[StreamUP] LoadStreamUPToolbar: StreamUPToolbar created successfully");

	// Get toolbar position from settings and add to appropriate area
	blog(LOG_INFO, "[StreamUP] LoadStreamUPToolbar: Getting toolbar position from settings");
	StreamUP::SettingsManager::PluginSettings settings = StreamUP::SettingsManager::GetCurrentSettings();
	Qt::ToolBarArea area;
	switch (settings.toolbarPosition) {
		case StreamUP::SettingsManager::ToolbarPosition::Bottom:
			area = Qt::BottomToolBarArea;
			blog(LOG_INFO, "[StreamUP] LoadStreamUPToolbar: Toolbar position set to Bottom");
			break;
		case StreamUP::SettingsManager::ToolbarPosition::Left:
			area = Qt::LeftToolBarArea;
			blog(LOG_INFO, "[StreamUP] LoadStreamUPToolbar: Toolbar position set to Left");
			break;
		case StreamUP::SettingsManager::ToolbarPosition::Right:
			area = Qt::RightToolBarArea;
			blog(LOG_INFO, "[StreamUP] LoadStreamUPToolbar: Toolbar position set to Right");
			break;
		default:
		case StreamUP::SettingsManager::ToolbarPosition::Top:
			area = Qt::TopToolBarArea;
			blog(LOG_INFO, "[StreamUP] LoadStreamUPToolbar: Toolbar position set to Top (default)");
			break;
	}

	blog(LOG_INFO, "[StreamUP] LoadStreamUPToolbar: Adding toolbar to main window");
	main_window->addToolBar(area, globalToolbar);

	// Update position-aware theming after initial positioning
	blog(LOG_INFO, "[StreamUP] LoadStreamUPToolbar: Updating position-aware theme");
	globalToolbar->updatePositionAwareTheme();

	// Apply initial visibility setting
	blog(LOG_INFO, "[StreamUP] LoadStreamUPToolbar: Applying toolbar visibility");
	ApplyToolbarVisibility();

	obs_frontend_pop_ui_translation();
	blog(LOG_INFO, "[StreamUP] LoadStreamUPToolbar: Toolbar creation completed");
}

// Toolbar on and off while OBS runs. Off takes it out of the main window and
// deletes it, so its event callback and status timer go with it.
void SetToolbarEnabled(bool enabled)
{
	if (enabled) {
		if (!globalToolbar)
			LoadStreamUPToolbar();
		ApplyToolbarVisibility();
		return;
	}
	if (globalToolbar) {
		// Keeps the changes of an edit that is still open.
		globalToolbar->setEditMode(false);
		if (auto *main_window = static_cast<QMainWindow *>(obs_frontend_get_main_window()))
			main_window->removeToolBar(globalToolbar);
		globalToolbar->deleteLater();
		globalToolbar = nullptr;
	}
}

void ApplyToolbarVisibility()
{
	if (globalToolbar) {
		StreamUP::SettingsManager::PluginSettings settings = StreamUP::SettingsManager::GetCurrentSettings();
		// Both the legacy "Show StreamUP Toolbar" preference and the new
		// Modules > Toolbar master toggle must be true for the toolbar to be
		// visible. The Modules toggle wins when off.
		globalToolbar->setVisible(settings.showToolbar && settings.modules.toolbar);
	}
}

void ApplyToolbarSize()
{
	if (globalToolbar) {
		globalToolbar->refreshSizeClass();
	}
}

void ApplyToolbarAlignment()
{
	if (globalToolbar) {
		globalToolbar->refreshAlignment();
	}
}

void ApplyToolbarPosition()
{
	if (globalToolbar) {
		const auto main_window = static_cast<QMainWindow *>(obs_frontend_get_main_window());
		if (main_window) {
			// Get current position setting
			StreamUP::SettingsManager::PluginSettings settings = StreamUP::SettingsManager::GetCurrentSettings();
			Qt::ToolBarArea newArea;
			switch (settings.toolbarPosition) {
				case StreamUP::SettingsManager::ToolbarPosition::Bottom:
					newArea = Qt::BottomToolBarArea;
					break;
				case StreamUP::SettingsManager::ToolbarPosition::Left:
					newArea = Qt::LeftToolBarArea;
					break;
				case StreamUP::SettingsManager::ToolbarPosition::Right:
					newArea = Qt::RightToolBarArea;
					break;
				default:
				case StreamUP::SettingsManager::ToolbarPosition::Top:
					newArea = Qt::TopToolBarArea;
					break;
			}
			
			// Remove from current area and add to new area
			main_window->removeToolBar(globalToolbar);
			main_window->addToolBar(newArea, globalToolbar);
			
			// Update position-aware theming after repositioning
			globalToolbar->updatePositionAwareTheme();
			
			// Force a comprehensive style refresh to ensure position-aware styles are applied immediately
			StreamUP::DebugLogger::LogDebug("Toolbar", "Position Change", "Forcing style refresh after toolbar position change");
			
			// Refresh the main window and all its children to pick up the new position-aware styling
			main_window->style()->unpolish(main_window);
			main_window->style()->polish(main_window);
			
			// Force refresh of all child widgets (including toolbars)
			QList<QWidget*> allChildWidgets = main_window->findChildren<QWidget*>();
			for (QWidget* child : allChildWidgets) {
				if (child) {
					child->style()->unpolish(child);
					child->style()->polish(child);
				}
			}
			
			// Update and repaint the main window
			main_window->update();
			main_window->repaint();
			
			// Ensure toolbar visibility is maintained after repositioning
			ApplyToolbarVisibility();
		}
	}
}

bool obs_module_load()
{
	blog(LOG_INFO, "[StreamUP] loaded version %s", PROJECT_VERSION);

	// The logger is shared across the StreamUP plugins and defaults to its own
	// built-in debug flag. This plugin owns the user-facing toggle, so point the
	// gate at SettingsManager instead. The prefix already defaults to
	// "[StreamUP]", which is what we want here.
	StreamUP::DebugLogger::SetDebugLoggingPredicate(
		[]() { return StreamUP::SettingsManager::IsDebugLoggingEnabled(); });

	// Before anything else: finish or confirm a restore staged in a previous
	// session. Module load happens before OBS reads scene collections
	// (OBSBasic::OBSInit loads modules at line ~1056, scene collections at
	// ~1120), so this is the last safe moment to put files right.
	StreamUP::Restore::VerifyPending();

	// Every StreamUP window takes its colours from the active StreamUP theme
	// variant (or The Andi's gold when another theme is on).
	StreamUP::Kit::Theme::LoadTokens();
#ifdef _WIN32
	blog(LOG_INFO, "[StreamUP] Platform: Windows");
#elif defined(__APPLE__)
	blog(LOG_INFO, "[StreamUP] Platform: macOS");
#elif defined(__linux__)
	blog(LOG_INFO, "[StreamUP] Platform: Linux");
#else
	blog(LOG_INFO, "[StreamUP] Platform: Unknown");
#endif

#ifdef __APPLE__
	blog(LOG_INFO, "[StreamUP] Mac platform detected - enabling Mac-specific diagnostics");
	blog(LOG_INFO, "[StreamUP] Mac: Checking Qt version and capabilities");
	blog(LOG_INFO, "[StreamUP] Mac: QT_VERSION_STR = %s", QT_VERSION_STR);
	blog(LOG_INFO, "[StreamUP] Mac: OBS API version = %d", LIBOBS_API_VER);

	// Check if main window is available (critical for dock creation on Mac)
	auto *test_main_window = obs_frontend_get_main_window();
	if (test_main_window) {
		blog(LOG_INFO, "[StreamUP] Mac: Main window is available at startup");
	} else {
		blog(LOG_WARNING, "[StreamUP] Mac: Main window is NOT available at startup - this may cause issues");
	}

	// Check if obs-websocket is available (common issue on Mac)
	blog(LOG_INFO, "[StreamUP] Mac: Checking obs-websocket availability");
	obs_websocket_vendor test_vendor = obs_websocket_register_vendor("streamup_test");
	if (test_vendor) {
		blog(LOG_INFO, "[StreamUP] Mac: obs-websocket is available");
		// Clean up test vendor immediately
		// Note: There's no official unregister function, but this test confirms availability
	} else {
		blog(LOG_WARNING, "[StreamUP] Mac: obs-websocket is NOT available - WebSocket features will be disabled");
	}

	// Check Qt event loop and threading
	blog(LOG_INFO, "[StreamUP] Mac: Checking Qt threading model");
	if (QApplication::instance()) {
		blog(LOG_INFO, "[StreamUP] Mac: Qt Application instance is available");
		if (QThread::currentThread() == QApplication::instance()->thread()) {
			blog(LOG_INFO, "[StreamUP] Mac: Running on main Qt thread - good");
		} else {
			blog(LOG_WARNING, "[StreamUP] Mac: NOT running on main Qt thread - potential threading issues");
		}
	} else {
		blog(LOG_ERROR, "[StreamUP] Mac: Qt Application instance is NOT available - this is bad");
	}
#endif

	// Load module enable/disable settings up-front so each init block can be
	// gated. Defaults (all-on) are produced if the config file doesn't exist
	// or doesn't yet contain the modules object.
	StreamUP::SettingsManager::PluginSettings moduleSettings = StreamUP::SettingsManager::GetCurrentSettings();
	const StreamUP::SettingsManager::ModuleSettings &mod = moduleSettings.modules;
	StreamUP::Features::MarkStartupState();
	StreamUP::Kit::SetOpenFeaturesHook([]() { StreamUP::FeaturesPage::Show(); });

	// Register source types (before frontend initialization)
	if (mod.adjustmentLayerSource) {
		StreamUP::AdjustmentLayer::Register();
		blog(LOG_INFO, "[StreamUP] Registered Adjustment Layer source");
	} else {
		blog(LOG_INFO, "[StreamUP] Module 'adjustment_layer_source' disabled — skipping registration");
	}
	if (mod.placeholderSource)
		StreamUP::Placeholder::Register();
	else
		blog(LOG_INFO, "[StreamUP] Module 'placeholder_source' disabled — skipping registration");

	try {

		// Overlay controls ride along with every collection (save callback)
		// and back the Overlays menu and WebSocket requests set up below.
		StreamUP::OverlayControls::Initialise();

		blog(LOG_INFO, "[StreamUP] Step 1/8: Starting menu initialization");
		StreamUP::DebugLogger::LogDebug("Plugin", "Initialize", "Starting menu initialization");
		// MenuManager is always initialised — the Tools > StreamUP menu hosts
		// the Settings dialog the user needs to re-enable disabled modules.
		StreamUP::MenuManager::InitializeMenu();
		blog(LOG_INFO, "[StreamUP] Step 1/8: Menu initialization completed");

		// WebSocket vendor is always registered. It powers many integrations
		// (Streamer.Bot, custom scripts, OBS Raw clients), is invisible to
		// users who don't use it, and stays idle until something connects.
		blog(LOG_INFO, "[StreamUP] Step 2/8: Registering WebSocket requests");
		StreamUP::DebugLogger::LogDebug("Plugin", "Initialize", "Registering WebSocket requests");
		RegisterWebsocketRequests();
		blog(LOG_INFO, "[StreamUP] Step 2/8: WebSocket requests registered");

		// The save callback is added either way: it only runs when OBS saves
		// or loads a collection, and while the hotkeys are off it keeps their
		// bindings so switching them back on gives them back.
		blog(LOG_INFO, "[StreamUP] Step 3-4/8: Hotkeys %s", mod.hotkeys ? "on" : "off");
		StreamUP::HotkeyManager::Initialise(mod.hotkeys);

		if (mod.streamupDock) {
			blog(LOG_INFO, "[StreamUP] Step 5/8: Loading StreamUP dock");
			StreamUP::DebugLogger::LogDebug("Plugin", "Initialize", "Loading StreamUP dock");
			LoadStreamUPDock();
			blog(LOG_INFO, "[StreamUP] Step 5/8: StreamUP dock loaded");
		} else {
			blog(LOG_INFO, "[StreamUP] Step 5/8: Module 'streamup_dock' disabled — skipping");
		}

		if (mod.sceneOrganiser) {
			blog(LOG_INFO, "[StreamUP] Step 6/8: Loading Scene Organiser docks");
			StreamUP::DebugLogger::LogDebug("Plugin", "Initialize", "Loading Scene Organiser docks");
			LoadSceneOrganiserDocks();
			// Keeps a copy of each collection's layout inside the collection
			// file, so duplicates, renames and imports keep their folders.
			StreamUP::SceneOrganiser::CollectionData::Register();
			blog(LOG_INFO, "[StreamUP] Step 6/8: Scene Organiser docks loaded");
		} else {
			blog(LOG_INFO, "[StreamUP] Step 6/8: Module 'scene_organiser' disabled — skipping");
		}

		if (mod.mixerDock) {
			// Tabbed mixer. Its layout rides in each scene collection via
			// its own save callback, registered alongside the dock.
			StreamUP::Mixer::RegisterMixerDock();
		} else {
			blog(LOG_INFO, "[StreamUP] Module 'mixer_dock' disabled, skipping");
		}

		if (mod.toolbar) {
			blog(LOG_INFO, "[StreamUP] Step 7/8: Loading StreamUP toolbar");
			StreamUP::DebugLogger::LogDebug("Plugin", "Initialize", "Loading StreamUP toolbar");
			LoadStreamUPToolbar();
			blog(LOG_INFO, "[StreamUP] Step 7/8: StreamUP toolbar loaded");
		} else {
			blog(LOG_INFO, "[StreamUP] Step 7/8: Module 'toolbar' disabled — skipping");
		}

		if (mod.multiDock) {
			blog(LOG_INFO, "[StreamUP] Step 8/8: Initializing MultiDock system");
			StreamUP::DebugLogger::LogDebug("Plugin", "Initialize", "Initializing MultiDock system");
			StreamUP::MultiDock::MultiDockManager::Initialize();
			blog(LOG_INFO, "[StreamUP] Step 8/8: MultiDock system initialized");
		} else {
			blog(LOG_INFO, "[StreamUP] Step 8/8: Module 'multi_dock' disabled — skipping");
		}

		// Persist the snapshot of which hard-toggle modules were actually
		// applied this run. The Modules settings tab compares this against
		// the live module settings to drive the "Restart required" badge.
		// We commit only the hard-toggle state — soft toggles take effect
		// at runtime so they have no "applied vs. desired" drift.
		{
			StreamUP::SettingsManager::AppliedModuleSnapshot snap;
			snap.sceneOrganiser = mod.sceneOrganiser;
			snap.streamupDock = mod.streamupDock;
			snap.mixerDock = mod.mixerDock;
			snap.websocketApi = true; // Always registered — see Step 2/8 above.
			snap.adjustmentLayerSource = mod.adjustmentLayerSource;
			snap.placeholderSource = mod.placeholderSource;
			// Enhancement values are committed in OnOBSFinishedLoading where
			// they are actually applied; carry forward the previous snapshot
			// values here so we don't briefly clear them.
			StreamUP::SettingsManager::AppliedModuleSnapshot prev = StreamUP::SettingsManager::GetAppliedModuleSnapshot();
			snap.mixerEnhancements = prev.mixerEnhancements;
			snap.studioModeEnhancements = prev.studioModeEnhancements;
			snap.themeEnhancements = prev.themeEnhancements;
			StreamUP::SettingsManager::CommitAppliedModuleSnapshot(snap);
		}

		blog(LOG_INFO, "[StreamUP] Plugin initialization completed successfully");
		StreamUP::DebugLogger::LogInfo("Plugin", "Plugin initialization completed successfully");

		// Mark initialization as complete - debug logging will now respect user settings
		StreamUP::DebugLogger::SetInitializationComplete(true);

		return true;
	} catch (const std::exception& e) {
		blog(LOG_ERROR, "[StreamUP] Exception during module load: %s", e.what());
		// Reset initialization status on error
		StreamUP::DebugLogger::SetInitializationComplete(false);
		return false;
	} catch (...) {
		blog(LOG_ERROR, "[StreamUP] Unknown exception during module load");
		// Reset initialization status on error
		StreamUP::DebugLogger::SetInitializationComplete(false);
		return false;
	}
}

static void OnOBSShutdown(enum obs_frontend_event event, void *private_data)
{
	UNUSED_PARAMETER(private_data);

	if (event == OBS_FRONTEND_EVENT_THEME_CHANGED) {
		// Bring every StreamUP theme tweak in line with the new theme. Each
		// one self-gates, so switching to the theme styles OBS straight away
		// and switching away puts back what can be put back live.
		StreamUP::ThemeEnhancements::ReapplyThemeTweaks();
		StreamUP::Kit::Theme::LoadTokens();
		return;
	}

	if (event == OBS_FRONTEND_EVENT_EXIT) {
		StreamUP::DebugLogger::LogInfo("Plugin", "OBS shutting down, saving settings...");

		// Save all current settings before OBS closes
		StreamUP::SettingsManager::PluginSettings currentSettings = StreamUP::SettingsManager::GetCurrentSettings();
		StreamUP::SettingsManager::UpdateSettings(currentSettings);

		StreamUP::DebugLogger::LogInfo("Plugin", "Settings saved successfully on shutdown");

		// Release the hooked selection scene NOW, while OBS core still owns the
		// scene and its signal handlers are valid. Doing this in
		// obs_module_unload (which also calls StreamUpSelectionCleanup) is too
		// late: by then OBS has freed its scenes, so releasing our leftover ref
		// destroys a half-freed source and fires signals into freed handlers —
		// an access violation on shutdown. Cleanup is idempotent (it nulls the
		// pointer), so the unload-time call becomes a safe no-op.
		StreamUpSelectionCleanup();

		StreamUP::SourceMenuSceneSwitch::Uninstall();
	}
}

// The start-up worker: plugin list, plugin check and the daily backup. It uses
// OBS throughout, so it has to be finished before OBS takes itself apart.
static std::thread s_initThread;
static std::future<void> s_initDone;

static void StopInitThread()
{
	StreamUP::HttpClient::CancelAll();
	if (!s_initThread.joinable())
		return;
	// A cancelled request or backup ends within about a second. Something
	// stuck on a dead network drive must not keep OBS open, so let go of it.
	if (s_initDone.wait_for(std::chrono::seconds(4)) == std::future_status::ready) {
		s_initThread.join();
	} else {
		blog(LOG_WARNING, "[StreamUP] The start-up worker did not stop in time, leaving it");
		s_initThread.detach();
	}
}

static void OnInitThreadExit(enum obs_frontend_event event, void *private_data)
{
	UNUSED_PARAMETER(private_data);
	if (event == OBS_FRONTEND_EVENT_EXIT)
		StopInitThread();
}

static void OnOBSFinishedLoading(enum obs_frontend_event event, void *private_data)
{
	UNUSED_PARAMETER(private_data);

	if (event == OBS_FRONTEND_EVENT_FINISHED_LOADING) {
		StreamUP::DebugLogger::LogInfo("Plugin", "OBS finished loading, initializing plugin data...");

		// Docks created from here on have missed this event and must be kicked.
		s_obsFinishedLoading = true;

		// If a restore was applied during the last shutdown, say so now that
		// there is a window to say it in. Shows once, then marks itself seen.
		StreamUP::Restore::ShowAppliedReportIfAny();

		// Resolve and cache where OBS keeps its config while the frontend API
		// is still up. The automatic backup runs inside obs_shutdown, by which
		// point that API is gone and nothing can be resolved from scratch.
		// Only needed by Backup (and a restore queued for this shutdown);
		// switching Backup on later resolves them then.
		if (StreamUP::Features::IsOn("backup") || StreamUP::Restore::HasPending())
			StreamUP::Backup::ResolveLocations();

		// Apply style overrides to OBS native docks
		StreamUP::ThemeEnhancements::ApplyDockSpacing();

		// Aitum's vertical canvas may already exist by now (its plugin can
		// load before ours), in which case no CANVAS_ADDED ever reaches us.
		CreateVerticalSceneOrganiserDock();

		// Mixer, studio mode, and theme polish always run. Each Apply*
		// function self-gates on whether a StreamUP OBS theme is currently
		// active, so on any other theme these are silent no-ops. When the
		// StreamUP theme is set, this is what makes it look right.
		StreamUP::StudioModeEnhancements::ApplyStudioModeEnhancements();
		StreamUP::MixerEnhancements::ApplyMixerEnhancements();
		StreamUP::VerticalCanvasEnhancements::ApplyVerticalCanvasEnhancements();
		StreamUP::MultistreamEnhancements::ApplyMultistreamEnhancements();
		StreamUP::SourceTreeEnhancements::ApplySourceTreeEnhancements();
		StreamUP::ThemeEnhancements::ApplyThemeEnhancements();

		// "Switch to Scene" in the Sources docks' right-click menus. Its
		// app-wide filter only goes on while the feature is on.
		if (StreamUP::Features::IsOn("scene-switch"))
			StreamUP::SourceMenuSceneSwitch::Install();

		// Snapshot fields for the three enhancements always read true now —
		// there is no user-facing toggle for them, so the "Restart required"
		// badge in the Plugins tab can never fire on these.
		{
			StreamUP::SettingsManager::AppliedModuleSnapshot snap = StreamUP::SettingsManager::GetAppliedModuleSnapshot();
			snap.studioModeEnhancements = true;
			snap.mixerEnhancements = true;
			snap.themeEnhancements = true;
			StreamUP::SettingsManager::CommitAppliedModuleSnapshot(snap);
		}

		// Remove the event callback since we only need this to run once
		StreamUP::DebugLogger::LogDebug("Plugin", "OBS Finished Loading", "Removing event callback");
		obs_frontend_remove_event_callback(OnOBSFinishedLoading, nullptr);

		// Run initialization asynchronously to avoid any potential blocking
		StreamUP::DebugLogger::LogDebug("Plugin", "OBS Finished Loading", "Starting async initialization thread");
		std::packaged_task<void()> init([]() {
			try {
				// Initialize plugin data from API
				StreamUP::DebugLogger::LogDebug("Plugin", "Async Init", "Initializing required modules");
				StreamUP::PluginManager::InitialiseRequiredModules();

				if (StreamUP::HttpClient::IsCancelled())
					return;
				// The tutorial video links, for Show me and What's new.
				StreamUP::Videos::Refresh();

				if (StreamUP::HttpClient::IsCancelled())
					return;
				// Always perform initial plugin check and cache results for efficiency
				// This ensures cached data is available even if startup check is disabled
				StreamUP::DebugLogger::LogDebug("Plugin", "Async Init", "Performing plugin check and cache");
				StreamUP::PluginManager::PerformPluginCheckAndCache();

				// Daily config backup, off the shutdown path (see obs_module_unload).
				// The config on disk is the previous session as OBS last wrote it,
				// which is exactly what a restore wants.
				StreamUP::DebugLogger::LogDebug("Plugin", "Async Init", "Running automatic backup if due");
				StreamUP::Backup::RunAutomaticBackupIfDue([]() { return StreamUP::HttpClient::IsCancelled(); });
			
				if (StreamUP::HttpClient::IsCancelled())
					return;
				// Schedule startup UI to show on UI thread with delay
				StreamUP::UIHelpers::ShowDialogOnUIThread([]() {
					constexpr int STARTUP_DELAY_MS = 2000;
					QTimer::singleShot(STARTUP_DELAY_MS, []() {
						// One window at start-up: Welcome, What's new or
						// Features, changing page in place.
						StreamUP::FeaturesPage::ShowAtStartup();
					});
				});
			
				// Schedule plugin update check with delay to allow welcome/patch notes windows to be shown first
				StreamUP::UIHelpers::ShowDialogOnUIThread([]() {
					constexpr int PLUGIN_CHECK_DELAY_MS = 5000;
					QTimer::singleShot(PLUGIN_CHECK_DELAY_MS, []() {
						// Check for plugin updates on startup if enabled, but stay silent if up to date
						// Only show if no splash screen or patch notes window is open
						// Never on top of the start-up window: wait for it to close.
						StreamUP::FeaturesPage::WhenClosed([]() {
							StreamUP::SettingsManager::PluginSettings settings = StreamUP::SettingsManager::GetCurrentSettings();
							if (settings.runAtStartup) {
								// Use the silent version that only shows dialogs if there are actual updates
								StreamUP::PluginManager::ShowCachedPluginUpdatesDialogSilent();
							}
						});
					});
				});
			} catch (const std::exception &e) {
				blog(LOG_ERROR, "[StreamUP] Exception in the start-up worker: %s", e.what());
			} catch (...) {
				blog(LOG_ERROR, "[StreamUP] Unknown exception in the start-up worker");
			}
		});
		s_initDone = init.get_future();
		s_initThread = std::thread(std::move(init));
		obs_frontend_add_event_callback(OnInitThreadExit, nullptr);
	}
}

void obs_module_post_load(void)
{
	blog(LOG_INFO, "[StreamUP] Starting post-load initialization");
	StreamUP::DebugLogger::LogDebug("Plugin", "Post Load", "Starting post-load initialization");

	try {
		// Initialize settings system immediately (this is lightweight)
		blog(LOG_INFO, "[StreamUP] Post-load step 1/3: Initializing settings system");
		StreamUP::DebugLogger::LogDebug("Plugin", "Post Load", "Initializing settings system");
		StreamUP::SettingsManager::InitializeSettingsSystem();
		blog(LOG_INFO, "[StreamUP] Post-load step 1/3: Settings system initialized");

		// Register callback to defer heavy initialization until OBS has finished loading
		blog(LOG_INFO, "[StreamUP] Post-load step 2/3: Registering OBS finished loading callback");
		StreamUP::DebugLogger::LogDebug("Plugin", "Post Load", "Registering OBS finished loading callback");
		obs_frontend_add_event_callback(OnOBSFinishedLoading, nullptr);
		obs_frontend_add_event_callback(OnCanvasChanged, nullptr);
		blog(LOG_INFO, "[StreamUP] Post-load step 2/3: OBS finished loading callback registered");

		// Register callback for OBS shutdown to save settings
		blog(LOG_INFO, "[StreamUP] Post-load step 3/3: Registering OBS shutdown callback");
		StreamUP::DebugLogger::LogDebug("Plugin", "Post Load", "Registering OBS shutdown callback");
		obs_frontend_add_event_callback(OnOBSShutdown, nullptr);
		blog(LOG_INFO, "[StreamUP] Post-load step 3/3: OBS shutdown callback registered");

		// Register selection-changed watcher (emits the "SelectionChanged" vendor event)
		obs_frontend_add_event_callback(StreamUpSelectionFrontendEvent, nullptr);
		blog(LOG_INFO, "[StreamUP] Post-load: SelectionChanged watcher registered");

		blog(LOG_INFO, "[StreamUP] Post-load initialization completed successfully");
		StreamUP::DebugLogger::LogDebug("Plugin", "Post Load", "Post-load initialization completed");
	} catch (const std::exception& e) {
		blog(LOG_ERROR, "[StreamUP] Exception during post-load: %s", e.what());
	} catch (...) {
		blog(LOG_ERROR, "[StreamUP] Unknown exception during post-load");
	}
}

//--------------------EXIT COMMANDS--------------------
void obs_module_unload()
{
	blog(LOG_INFO, "[StreamUP] Starting plugin unload process");
	StreamUP::DebugLogger::LogDebug("Plugin", "Unload", "Starting plugin unload process");

	// Reset initialization status during unload
	StreamUP::DebugLogger::SetInitializationComplete(false);

	try {
		blog(LOG_INFO, "[StreamUP] Unload step 1/8: Removing shutdown event callback");
		StreamUP::DebugLogger::LogDebug("Plugin", "Unload", "Removing shutdown event callback");
		obs_frontend_remove_event_callback(OnOBSShutdown, nullptr);
		obs_frontend_remove_event_callback(OnInitThreadExit, nullptr);

		// Already stopped on OBS' exit event; this covers an unload without one.
		StopInitThread();

		// Remove the selection-changed watcher and release its hooked scene
		StreamUpSelectionCleanup();

		blog(LOG_INFO, "[StreamUP] Unload step 2/8: Removing save callback for hotkeys");
		StreamUP::DebugLogger::LogDebug("Plugin", "Unload", "Removing save callback for hotkeys");
		// (Hotkeys' save callback is removed in Shutdown below.)
		StreamUP::SceneOrganiser::CollectionData::Unregister();
		StreamUP::OverlayControls::Shutdown();
		// Font downloads still running are given a moment, then let go.
		StreamUP::GoogleFonts::Shutdown();

		blog(LOG_INFO, "[StreamUP] Unload step 3/8: Unregistering hotkeys");
		StreamUP::DebugLogger::LogDebug("Plugin", "Unload", "Unregistering hotkeys");
		StreamUP::HotkeyManager::Shutdown();

		// Clean up toolbar - just nullify the pointer, let Qt/OBS handle destruction
		blog(LOG_INFO, "[StreamUP] Unload step 4/8: Cleaning up toolbar reference");
		StreamUP::DebugLogger::LogDebug("Plugin", "Unload", "Cleaning up toolbar reference");
		globalToolbar = nullptr;

		// Shutdown MultiDock system
		blog(LOG_INFO, "[StreamUP] Unload step 5/8: Shutting down MultiDock system");
		StreamUP::DebugLogger::LogDebug("Plugin", "Unload", "Shutting down MultiDock system");
		StreamUP::MultiDock::MultiDockManager::Shutdown();

		// Clean up studio mode, mixer, and theme enhancements
		blog(LOG_INFO, "[StreamUP] Unload step 6/8: Cleaning up UI enhancements");
		StreamUP::DebugLogger::LogDebug("Plugin", "Unload", "Cleaning up UI enhancements");
		StreamUP::StudioModeEnhancements::CleanupStudioModeEnhancements();
		StreamUP::MixerEnhancements::CleanupMixerEnhancements();
		StreamUP::SourceTreeEnhancements::CleanupSourceTreeEnhancements();
		StreamUP::VerticalCanvasEnhancements::CleanupVerticalCanvasEnhancements();
		StreamUP::MultistreamEnhancements::CleanupMultistreamEnhancements();
		StreamUP::ThemeEnhancements::CleanupThemeEnhancements();

		// Save all current settings before cleanup
		blog(LOG_INFO, "[StreamUP] Unload step 7/8: Saving current settings");
		StreamUP::DebugLogger::LogDebug("Plugin", "Unload", "Saving current settings");
		StreamUP::SettingsManager::PluginSettings currentSettings = StreamUP::SettingsManager::GetCurrentSettings();
		StreamUP::SettingsManager::UpdateSettings(currentSettings);

		// Clean up settings cache
		blog(LOG_INFO, "[StreamUP] Unload step 8/8: Cleaning up settings cache");
		StreamUP::DebugLogger::LogDebug("Plugin", "Unload", "Cleaning up settings cache");
		StreamUP::SettingsManager::CleanupSettingsCache();

		// A staged restore is applied HERE, last thing, and deliberately so.
		// obs_module_unload runs inside obs_shutdown(), which is after OBS has
		// written its scene collection and configs from memory. Applying any
		// earlier means OBS overwrites the restored files on the way out. See
		// backup-design.md, "How restore works".
		if (StreamUP::Restore::HasPending()) {
			blog(LOG_INFO, "[StreamUP] Applying staged restore during shutdown");
			StreamUP::Restore::ApplyPending();
		}

		// The automatic backup used to run here too, and that was the wrong
		// place for it: zipping every profile, scene collection and plugin
		// config directory is minutes of solid disk and CPU work, and doing it
		// inside obs_shutdown() means OBS' window is gone while the machine is
		// still pinned - reported as OBS "hanging" on close, stuttering audio,
		// and on at least one Linux desktop a full freeze seconds after quit.
		// It now runs on the worker thread just after OBS finishes loading,
		// where it is still a once-a-day snapshot of the config on disk but
		// nothing is waiting on it. See OnOBSFinishedLoading.

		blog(LOG_INFO, "[StreamUP] Plugin unload completed successfully");
		StreamUP::DebugLogger::LogInfo("Plugin", "Plugin unload completed successfully");
	} catch (const std::exception& e) {
		blog(LOG_ERROR, "[StreamUP] Exception during unload: %s", e.what());
	} catch (...) {
		blog(LOG_ERROR, "[StreamUP] Unknown exception during unload");
	}
}

MODULE_EXPORT const char *obs_module_description(void)
{
	return obs_module_text("App.Description");
}

MODULE_EXPORT const char *obs_module_name(void)
{
	return obs_module_text("App.Name");
}
