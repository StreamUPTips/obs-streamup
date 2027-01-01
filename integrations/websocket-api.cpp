#include "websocket-api.hpp"
#include <streamup/debug-logger.hpp>
#include "streamup-common.hpp"
#include "../version.h"
#include "plugin-manager.hpp"
#include "source-manager.hpp"
#include "file-manager.hpp"
#include "../ui/hotkey-manager.hpp"
#include "../ui/settings-manager.hpp"
#include "backup-manager.hpp"
#include "overlay-controls.hpp"
#include "../core/canvas-lookup.hpp"
#include "../ui/overlay-controls-window.hpp"
#include "../ui/my-products-window.hpp"
#include "../core/product-registry.hpp"
#include <obs-frontend-api.h>
#include <obs-module.h>
#include <util/platform.h>
#include <QDir>
#include <QFileInfo>
#include <QString>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <algorithm>
#include <vector>

// Forward declarations for functions from main streamup.cpp
extern void GetShowHideTransition(obs_data_t *request_data, obs_data_t *response_data, void *private_data, bool transition_type);
extern void SetShowHideTransition(obs_data_t *request_data, obs_data_t *response_data, void *private_data, bool show_transition);

namespace StreamUP {
namespace WebSocketAPI {

//-------------------INTERNAL HELPERS-------------------
struct SceneItemLookup {
	obs_source_t *scene_source = nullptr;
	obs_sceneitem_t *sceneitem = nullptr;
};

// Looks up a scene item by sourceName and optional sceneName from request data.
// On success, caller MUST call obs_source_release(result.scene_source) when done.
// On failure, sets error on response_data and returns empty result.
static SceneItemLookup FindSceneItemFromRequest(obs_data_t *request_data,
						obs_data_t *response_data)
{
	SceneItemLookup result;

	const char *source_name = obs_data_get_string(request_data, "sourceName");
	const char *scene_name = obs_data_get_string(request_data, "sceneName");

	if (!source_name || !strlen(source_name)) {
		obs_data_set_string(response_data, "error", "sourceName parameter is required");
		return result;
	}

	if (scene_name && strlen(scene_name)) {
		result.scene_source = obs_get_source_by_name(scene_name);
	} else {
		result.scene_source = obs_frontend_get_current_scene();
	}

	if (!result.scene_source) {
		obs_data_set_string(response_data, "error", "Scene not found");
		return result;
	}

	obs_scene_t *scene = obs_scene_from_source(result.scene_source);
	if (!scene) {
		obs_source_release(result.scene_source);
		result.scene_source = nullptr;
		obs_data_set_string(response_data, "error", "Invalid scene");
		return result;
	}

	// Use recursive lookup so sources nested inside groups are found (OBS treats groups as sub-scenes)
	result.sceneitem = obs_scene_find_source_recursive(scene, source_name);
	if (!result.sceneitem) {
		obs_source_release(result.scene_source);
		result.scene_source = nullptr;
		obs_data_set_string(response_data, "error", "Source not found in scene");
		return result;
	}

	return result;
}

//-------------------UTILITY FUNCTIONS-------------------
void WebsocketRequestBitrate(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(request_data);
	UNUSED_PARAMETER(private_data);

	StreamUP::DebugLogger::LogDebug("WebSocket", "GetBitrate", "WebSocket request received for stream bitrate");

	obs_output_t *streamOutput = obs_frontend_get_streaming_output();
	if (!streamOutput || !obs_frontend_streaming_active()) {
		StreamUP::DebugLogger::LogDebug("WebSocket", "GetBitrate", "Streaming is not active, returning error");
		obs_data_set_string(response_data, "error", "Streaming is not active.");
		if (streamOutput)
			obs_output_release(streamOutput);
		return;
	}

	uint64_t bytesSent = obs_output_get_total_bytes(streamOutput);
	uint64_t currentTime = os_gettime_ns();
	static uint64_t lastBytesSent = 0;
	static uint64_t lastTime = 0;
	static bool initialized = false;

	if (!initialized) {
		lastBytesSent = bytesSent;
		lastTime = currentTime;
		initialized = true;
		obs_data_set_int(response_data, "kbits-per-sec", 0);
		obs_output_release(streamOutput);
		return;
	}

	// A new stream counts from zero again.
	if (bytesSent < lastBytesSent) {
		lastBytesSent = 0;
	}

	uint64_t bytesBetween = bytesSent - lastBytesSent;
	double timePassed = (currentTime - lastTime) / 1000000000.0;

	// Ensure timePassed is greater than zero to avoid division by zero
	uint64_t bytesPerSec = 0;
	if (timePassed > 0)
		bytesPerSec = bytesBetween / timePassed;

	uint64_t kbitsPerSec = (bytesPerSec * 8) / 1024;

	lastBytesSent = bytesSent;
	lastTime = currentTime;

	obs_data_set_int(response_data, "kbits-per-sec", kbitsPerSec);
	obs_output_release(streamOutput);
}

void WebsocketRequestVersion(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(request_data);
	UNUSED_PARAMETER(private_data);
	obs_data_set_string(response_data, "version", PROJECT_VERSION);
	obs_data_set_bool(response_data, "success", true);
}

//-------------------PLUGIN MANAGEMENT-------------------
static bool CheckPluginsForRequest(bool *onlyOutdated)
{
	bool pluginsUpToDate;
	
	// Check if OBS is currently recording or streaming
	bool isRecording = obs_frontend_recording_active();
	bool isStreaming = obs_frontend_streaming_active();
	
	if (isRecording || isStreaming) {
		// Don't show UI when recording/streaming, just check silently
		pluginsUpToDate = StreamUP::PluginManager::CheckrequiredOBSPluginsWithoutUI(true, onlyOutdated);
		StreamUP::DebugLogger::LogDebugFormat("WebSocket", "Plugin Check", "Plugin check via WebSocket completed without UI (recording: %s, streaming: %s)", 
			isRecording ? "active" : "inactive", isStreaming ? "active" : "inactive");
	} else {
		// Show UI normally when not recording/streaming
		pluginsUpToDate = StreamUP::PluginManager::CheckrequiredOBSPlugins(true, onlyOutdated);
	}
	
	return pluginsUpToDate;
}

void WebsocketRequestCheckPlugins(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(request_data);
	UNUSED_PARAMETER(private_data);
	obs_data_set_bool(response_data, "success", CheckPluginsForRequest(nullptr));
}

// check_plugins: what older StreamUP products ask before they will run. They stop
// when "success" is false, and the list covers every plugin any product uses, so
// one old plugin stopped products that never touch it. Out of date plugins still
// get the window, and only missing or switched off ones stop a product.
void WebsocketRequestCheckPluginsForProduct(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(request_data);
	UNUSED_PARAMETER(private_data);
	bool onlyOutdated = false;
	const bool upToDate = CheckPluginsForRequest(&onlyOutdated);
	obs_data_set_bool(response_data, "success", upToDate || onlyOutdated);
	obs_data_set_bool(response_data, "upToDate", upToDate);
}

//-------------------SOURCE MANAGEMENT-------------------
void WebsocketRequestLockAllSources(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(request_data);
	UNUSED_PARAMETER(private_data);
	bool lockState = StreamUP::SourceManager::ToggleLockAllSources();
	obs_data_set_bool(response_data, "lockState", lockState);
}

void WebsocketRequestLockCurrentSources(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(request_data);
	UNUSED_PARAMETER(private_data);
	bool lockState = StreamUP::SourceManager::ToggleLockSourcesInCurrentScene();
	obs_data_set_bool(response_data, "lockState", lockState);
}

// Read-only lock-state getters so a Stream Deck key can stay in sync after a
// source is (un)locked in OBS directly, without toggling anything.
void WebsocketRequestGetAllSourcesLocked(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(request_data);
	UNUSED_PARAMETER(private_data);
	obs_data_set_bool(response_data, "lockState", StreamUP::SourceManager::AreAllSourcesLockedInAllScenes());
}

void WebsocketRequestGetCurrentSceneSourcesLocked(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(request_data);
	UNUSED_PARAMETER(private_data);
	obs_data_set_bool(response_data, "lockState", StreamUP::SourceManager::AreAllSourcesLockedInCurrentScene());
}

// Read-only visibility of the current selection, so a Stream Deck key can show an
// eye / eye-off state that stays in sync when visibility changes in OBS directly.
void WebsocketRequestGetSelectedVisibility(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(request_data);
	UNUSED_PARAMETER(private_data);
	obs_data_set_int(response_data, "count", StreamUP::SourceManager::GetSelectedSourceCount());
	obs_data_set_bool(response_data, "visible", StreamUP::SourceManager::CheckIfAnySelectedVisible());
}

void WebsocketRequestRefreshAudioMonitoring(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(request_data);
	UNUSED_PARAMETER(private_data);
	
	// Queue source enumeration on graphics thread for thread safety
	obs_queue_task(OBS_TASK_GRAPHICS, [](void *param) {
		UNUSED_PARAMETER(param);
		obs_enum_sources(StreamUP::SourceManager::RefreshAudioMonitoring, nullptr);
	}, nullptr, false);
	
	obs_data_set_bool(response_data, "success", true);
}

void WebsocketRequestRefreshBrowserSources(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(request_data);
	UNUSED_PARAMETER(private_data);
	
	// Queue source enumeration on graphics thread for thread safety
	obs_queue_task(OBS_TASK_GRAPHICS, [](void *param) {
		UNUSED_PARAMETER(param);
		obs_enum_sources(StreamUP::SourceManager::RefreshBrowserSources, nullptr);
	}, nullptr, false);
	
	obs_data_set_bool(response_data, "success", true);
}

void WebsocketRequestGetCurrentSelectedSource(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(request_data);
	UNUSED_PARAMETER(private_data);

	int count = StreamUP::SourceManager::GetSelectedSourceCount();
	const char *selected_source_name = StreamUP::SourceManager::GetSelectedSourceFromCurrentScene();
	obs_data_set_int(response_data, "count", count);
	if (count == 1 && selected_source_name) {
		obs_data_set_string(response_data, "selectedSource", selected_source_name);
	} else if (count > 1) {
		obs_data_set_string(response_data, "selectedSource", "Multiple");
	} else {
		StreamUP::DebugLogger::LogDebug("WebSocket", "Source Selection", "No selected source");
		obs_data_set_string(response_data, "selectedSource", "None");
	}
}

//-------------------TRANSITION MANAGEMENT-------------------
void WebsocketRequestGetShowTransition(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	GetShowHideTransition(request_data, response_data, private_data, true);
}

void WebsocketRequestGetHideTransition(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	GetShowHideTransition(request_data, response_data, private_data, false);
}

void WebsocketRequestSetShowTransition(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	SetShowHideTransition(request_data, response_data, private_data, true);
}

void WebsocketRequestSetHideTransition(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	SetShowHideTransition(request_data, response_data, private_data, false);
}

//-------------------OUTPUT AND FILE MANAGEMENT-------------------
void WebsocketRequestGetOutputFilePath(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(request_data);
	UNUSED_PARAMETER(private_data);

	// NOTE: This custom command is DEPRECATED as of OBS WebSocket 5.0+
	// The official OBS WebSocket API now provides "GetRecordDirectory" which serves the same purpose.
	// This command is maintained for backward compatibility only.
	// New implementations should use the official "GetRecordDirectory" command instead.
	//
	// Differences:
	// - Our custom command: Returns "outputFilePath" field
	// - Official command: Returns recording directory path
	// - Functionality: Both retrieve the current recording output directory

	char *path = obs_frontend_get_current_record_output_path();
	obs_data_set_string(response_data, "outputFilePath", path);
	bfree(path);
}

void WebsocketRequestVLCGetCurrentFile(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(private_data);

	const char *source_name = obs_data_get_string(request_data, "sourceName");
	if (!source_name) {
		obs_data_set_string(response_data, "error", "No source name provided");
		return;
	}

	obs_source_t *source = obs_get_source_by_name(source_name);
	if (!source) {
		obs_data_set_string(response_data, "error", "Source not found");
		return;
	}

	if (strcmp(obs_source_get_unversioned_id(source), "vlc_source") == 0) {
		proc_handler_t *ph = obs_source_get_proc_handler(source);
		if (ph) {
			calldata_t cd;
			calldata_init(&cd);
			calldata_set_string(&cd, "tag_id", "title");
			if (proc_handler_call(ph, "get_metadata", &cd)) {
				const char *title = calldata_string(&cd, "tag_data");
				if (title) {
					obs_data_set_string(response_data, "title", title);
				} else {
					obs_data_set_string(response_data, "error", "No title metadata found");
				}
			} else {
				obs_data_set_string(response_data, "error", "Failed to call proc handler");
			}
			calldata_free(&cd);
		} else {
			obs_data_set_string(response_data, "error", "No proc handler available");
		}
	} else {
		obs_data_set_string(response_data, "error", "Source is not a VLC source");
	}

	obs_source_release(source);
}

void WebsocketLoadStreamupFile(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(private_data);

	// Log the entire request for debugging
	const char *request_data_json = obs_data_get_json(request_data);
	StreamUP::DebugLogger::LogDebugFormat("WebSocket", "Request Data", "Websocket request data: %s", request_data_json);

	// Extract the "file" parameter as a string (file path)
	const char *file_path = obs_data_get_string(request_data, "file");
	bool force_load = obs_data_get_bool(request_data, "force_load");

	if (!file_path || !strlen(file_path)) {
		// If the "file" path is missing, return an error response and log it
		StreamUP::DebugLogger::LogError("WebSocket", "WebsocketLoadStreamupFile: 'file' parameter is missing or invalid");
		obs_data_set_string(response_data, "error", "'file' path is missing or invalid");
		return;
	}

	// Log the extracted file path for debugging
	StreamUP::DebugLogger::LogDebugFormat("WebSocket", "File Path", "Extracted 'file' path: %s", file_path);

	// Load on the UI thread and wait for it. Requests arrive on the
	// obs-websocket thread, and every scene the file adds makes the frontend
	// queue a project save on the UI thread. Running alongside, that save
	// could snapshot a new scene before its items were loaded and write the
	// empty list back over them, so the scene arrived with nothing in it.
	// On the UI thread the save waits its turn, as it does for the menu.
	// The plugin-requirements dialog is a widget and needs that thread too.
	struct LoadTask {
		QString path;
		bool force;
		bool ok = false;
	} task{QString::fromUtf8(file_path), force_load};
	obs_queue_task(
		OBS_TASK_UI,
		[](void *param) {
			auto *t = static_cast<LoadTask *>(param);
			t->ok = StreamUP::FileManager::LoadStreamupFileFromPath(t->path, t->force);
		},
		&task, true);

	if (!task.ok) {
		obs_data_set_string(response_data, "error", "Failed to load streamup file");
		return;
	}

	// Return success response
	obs_data_set_string(response_data, "status", "success");
}

//-------------------SOURCE PROPERTIES-------------------
void WebsocketRequestGetBlendingMethod(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(private_data);

	auto lookup = FindSceneItemFromRequest(request_data, response_data);
	if (!lookup.sceneitem)
		return;

	enum obs_blending_method method = obs_sceneitem_get_blending_method(lookup.sceneitem);
	const char *method_name = (method == OBS_BLEND_METHOD_SRGB_OFF) ? "srgb_off" : "default";

	obs_data_set_string(response_data, "blendingMethod", method_name);
	obs_data_set_bool(response_data, "success", true);

	obs_source_release(lookup.scene_source);
}

void WebsocketRequestSetBlendingMethod(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(private_data);

	const char *method_str = obs_data_get_string(request_data, "method");
	if (!method_str || !strlen(method_str)) {
		obs_data_set_string(response_data, "error", "method parameter is required");
		return;
	}

	enum obs_blending_method method;
	if (strcmp(method_str, "srgb_off") == 0) {
		method = OBS_BLEND_METHOD_SRGB_OFF;
	} else if (strcmp(method_str, "default") == 0) {
		method = OBS_BLEND_METHOD_DEFAULT;
	} else {
		obs_data_set_string(response_data, "error", "Invalid method. Valid values: 'default', 'srgb_off'");
		return;
	}

	auto lookup = FindSceneItemFromRequest(request_data, response_data);
	if (!lookup.sceneitem)
		return;

	obs_sceneitem_set_blending_method(lookup.sceneitem, method);
	obs_data_set_string(response_data, "status", "success");

	obs_source_release(lookup.scene_source);
}

void WebsocketRequestGetDeinterlacing(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(private_data);

	const char *source_name = obs_data_get_string(request_data, "sourceName");

	if (!source_name || !strlen(source_name)) {
		obs_data_set_string(response_data, "error", "sourceName parameter is required");
		return;
	}

	obs_source_t *source = obs_get_source_by_name(source_name);
	if (!source) {
		obs_data_set_string(response_data, "error", "Source not found");
		return;
	}

	enum obs_deinterlace_mode mode = obs_source_get_deinterlace_mode(source);
	enum obs_deinterlace_field_order field_order = obs_source_get_deinterlace_field_order(source);

	const char *mode_name;
	switch (mode) {
		case OBS_DEINTERLACE_MODE_DISABLE: mode_name = "disable"; break;
		case OBS_DEINTERLACE_MODE_DISCARD: mode_name = "discard"; break;
		case OBS_DEINTERLACE_MODE_RETRO: mode_name = "retro"; break;
		case OBS_DEINTERLACE_MODE_BLEND: mode_name = "blend"; break;
		case OBS_DEINTERLACE_MODE_BLEND_2X: mode_name = "blend_2x"; break;
		case OBS_DEINTERLACE_MODE_LINEAR: mode_name = "linear"; break;
		case OBS_DEINTERLACE_MODE_LINEAR_2X: mode_name = "linear_2x"; break;
		case OBS_DEINTERLACE_MODE_YADIF: mode_name = "yadif"; break;
		case OBS_DEINTERLACE_MODE_YADIF_2X: mode_name = "yadif_2x"; break;
		default: mode_name = "unknown"; break;
	}

	const char *field_order_name = (field_order == OBS_DEINTERLACE_FIELD_ORDER_TOP) ? "top" : "bottom";

	obs_data_set_string(response_data, "mode", mode_name);
	obs_data_set_string(response_data, "fieldOrder", field_order_name);
	obs_data_set_bool(response_data, "success", true);
	
	obs_source_release(source);
}

void WebsocketRequestSetDeinterlacing(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(private_data);

	const char *source_name = obs_data_get_string(request_data, "sourceName");
	const char *mode_str = obs_data_get_string(request_data, "mode");
	const char *field_order_str = obs_data_get_string(request_data, "fieldOrder");

	if (!source_name || !strlen(source_name)) {
		obs_data_set_string(response_data, "error", "sourceName parameter is required");
		return;
	}

	if (!mode_str || !strlen(mode_str)) {
		obs_data_set_string(response_data, "error", "mode parameter is required");
		return;
	}

	enum obs_deinterlace_mode mode;
	if (strcmp(mode_str, "disable") == 0) {
		mode = OBS_DEINTERLACE_MODE_DISABLE;
	} else if (strcmp(mode_str, "discard") == 0) {
		mode = OBS_DEINTERLACE_MODE_DISCARD;
	} else if (strcmp(mode_str, "retro") == 0) {
		mode = OBS_DEINTERLACE_MODE_RETRO;
	} else if (strcmp(mode_str, "blend") == 0) {
		mode = OBS_DEINTERLACE_MODE_BLEND;
	} else if (strcmp(mode_str, "blend_2x") == 0) {
		mode = OBS_DEINTERLACE_MODE_BLEND_2X;
	} else if (strcmp(mode_str, "linear") == 0) {
		mode = OBS_DEINTERLACE_MODE_LINEAR;
	} else if (strcmp(mode_str, "linear_2x") == 0) {
		mode = OBS_DEINTERLACE_MODE_LINEAR_2X;
	} else if (strcmp(mode_str, "yadif") == 0) {
		mode = OBS_DEINTERLACE_MODE_YADIF;
	} else if (strcmp(mode_str, "yadif_2x") == 0) {
		mode = OBS_DEINTERLACE_MODE_YADIF_2X;
	} else {
		obs_data_set_string(response_data, "error", "Invalid mode. Valid values: disable, discard, retro, blend, blend_2x, linear, linear_2x, yadif, yadif_2x");
		return;
	}

	enum obs_deinterlace_field_order field_order = OBS_DEINTERLACE_FIELD_ORDER_TOP;
	if (field_order_str && strlen(field_order_str)) {
		if (strcmp(field_order_str, "bottom") == 0) {
			field_order = OBS_DEINTERLACE_FIELD_ORDER_BOTTOM;
		} else if (strcmp(field_order_str, "top") != 0) {
			obs_data_set_string(response_data, "error", "Invalid fieldOrder. Valid values: 'top', 'bottom'");
			return;
		}
	}

	obs_source_t *source = obs_get_source_by_name(source_name);
	if (!source) {
		obs_data_set_string(response_data, "error", "Source not found");
		return;
	}

	obs_source_set_deinterlace_mode(source, mode);
	obs_source_set_deinterlace_field_order(source, field_order);
	obs_data_set_string(response_data, "status", "success");
	
	obs_source_release(source);
}

void WebsocketRequestGetScaleFiltering(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(private_data);

	auto lookup = FindSceneItemFromRequest(request_data, response_data);
	if (!lookup.sceneitem)
		return;

	enum obs_scale_type filter = obs_sceneitem_get_scale_filter(lookup.sceneitem);

	const char *filter_name;
	switch (filter) {
		case OBS_SCALE_DISABLE: filter_name = "disable"; break;
		case OBS_SCALE_POINT: filter_name = "point"; break;
		case OBS_SCALE_BICUBIC: filter_name = "bicubic"; break;
		case OBS_SCALE_BILINEAR: filter_name = "bilinear"; break;
		case OBS_SCALE_LANCZOS: filter_name = "lanczos"; break;
		case OBS_SCALE_AREA: filter_name = "area"; break;
		default: filter_name = "unknown"; break;
	}

	obs_data_set_string(response_data, "scaleFilter", filter_name);
	obs_data_set_bool(response_data, "success", true);

	obs_source_release(lookup.scene_source);
}

void WebsocketRequestSetScaleFiltering(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(private_data);

	const char *filter_str = obs_data_get_string(request_data, "filter");
	if (!filter_str || !strlen(filter_str)) {
		obs_data_set_string(response_data, "error", "filter parameter is required");
		return;
	}

	enum obs_scale_type filter;
	if (strcmp(filter_str, "disable") == 0) {
		filter = OBS_SCALE_DISABLE;
	} else if (strcmp(filter_str, "point") == 0) {
		filter = OBS_SCALE_POINT;
	} else if (strcmp(filter_str, "bicubic") == 0) {
		filter = OBS_SCALE_BICUBIC;
	} else if (strcmp(filter_str, "bilinear") == 0) {
		filter = OBS_SCALE_BILINEAR;
	} else if (strcmp(filter_str, "lanczos") == 0) {
		filter = OBS_SCALE_LANCZOS;
	} else if (strcmp(filter_str, "area") == 0) {
		filter = OBS_SCALE_AREA;
	} else {
		obs_data_set_string(response_data, "error", "Invalid filter. Valid values: disable, point, bicubic, bilinear, lanczos, area");
		return;
	}

	auto lookup = FindSceneItemFromRequest(request_data, response_data);
	if (!lookup.sceneitem)
		return;

	obs_sceneitem_set_scale_filter(lookup.sceneitem, filter);
	obs_data_set_string(response_data, "status", "success");

	obs_source_release(lookup.scene_source);
}

void WebsocketRequestGetDownmixMono(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(private_data);

	const char *source_name = obs_data_get_string(request_data, "sourceName");

	if (!source_name || !strlen(source_name)) {
		obs_data_set_string(response_data, "error", "sourceName parameter is required");
		return;
	}

	obs_source_t *source = obs_get_source_by_name(source_name);
	if (!source) {
		obs_data_set_string(response_data, "error", "Source not found");
		return;
	}

	uint32_t flags = obs_source_get_flags(source);
	bool is_mono = (flags & OBS_SOURCE_FLAG_FORCE_MONO) != 0;
	
	obs_data_set_bool(response_data, "downmixMono", is_mono);
	obs_data_set_bool(response_data, "success", true);
	
	obs_source_release(source);
}

void WebsocketRequestSetDownmixMono(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(private_data);

	const char *source_name = obs_data_get_string(request_data, "sourceName");
	bool enabled = obs_data_get_bool(request_data, "enabled");

	if (!source_name || !strlen(source_name)) {
		obs_data_set_string(response_data, "error", "sourceName parameter is required");
		return;
	}

	obs_source_t *source = obs_get_source_by_name(source_name);
	if (!source) {
		obs_data_set_string(response_data, "error", "Source not found");
		return;
	}

	uint32_t flags = obs_source_get_flags(source);
	
	if (enabled) {
		flags |= OBS_SOURCE_FLAG_FORCE_MONO;
	} else {
		flags &= ~OBS_SOURCE_FLAG_FORCE_MONO;
	}
	
	obs_source_set_flags(source, flags);
	obs_data_set_string(response_data, "status", "success");
	
	obs_source_release(source);
}

//-------------------UI INTERACTION-------------------
void WebsocketOpenSourceProperties(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(request_data);
	UNUSED_PARAMETER(private_data);

	const char *selected_source_name = StreamUP::SourceManager::GetSelectedSourceFromCurrentScene();
	if (!selected_source_name) {
		obs_data_set_string(response_data, "error", "No source selected.");
		StreamUP::DebugLogger::LogDebug("WebSocket", "Source Properties", "No source selected for properties");
		return;
	}

	obs_source_t *selected_source = obs_get_source_by_name(selected_source_name);
	if (selected_source) {
		obs_frontend_open_source_properties(selected_source);
		obs_source_release(selected_source);
		obs_data_set_string(response_data, "status", "Properties opened.");
	} else {
		obs_data_set_string(response_data, "error", "Failed to find source.");
	}
}

void WebsocketOpenSourceFilters(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(request_data);
	UNUSED_PARAMETER(private_data);

	const char *selected_source_name = StreamUP::SourceManager::GetSelectedSourceFromCurrentScene();
	if (!selected_source_name) {
		obs_data_set_string(response_data, "error", "No source selected.");
		StreamUP::DebugLogger::LogDebug("WebSocket", "Source Filters", "No source selected for filters");
		return;
	}

	obs_source_t *selected_source = obs_get_source_by_name(selected_source_name);
	if (selected_source) {
		obs_frontend_open_source_filters(selected_source);
		obs_source_release(selected_source);
		obs_data_set_string(response_data, "status", "Filters opened.");
	} else {
		obs_data_set_string(response_data, "error", "Failed to find source.");
	}
}

void WebsocketOpenSourceInteract(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(request_data);
	UNUSED_PARAMETER(private_data);

	const char *selected_source_name = StreamUP::SourceManager::GetSelectedSourceFromCurrentScene();
	if (!selected_source_name) {
		obs_data_set_string(response_data, "error", "No source selected.");
		StreamUP::DebugLogger::LogDebug("WebSocket", "Source Interaction", "No source selected for interaction");
		return;
	}

	obs_source_t *selected_source = obs_get_source_by_name(selected_source_name);
	if (selected_source) {
		obs_frontend_open_source_interaction(selected_source);
		obs_source_release(selected_source);
		obs_data_set_string(response_data, "status", "Interact window opened.");
	} else {
		obs_data_set_string(response_data, "error", "Failed to find source.");
	}
}

void WebsocketOpenSceneFilters(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(request_data);
	UNUSED_PARAMETER(private_data);

	obs_source_t *current_scene = obs_frontend_get_current_scene();
	if (!current_scene) {
		obs_data_set_string(response_data, "error", "No current scene.");
		StreamUP::DebugLogger::LogDebug("WebSocket", "Scene Filters", "No current scene for filters");
		return;
	}

	obs_frontend_open_source_filters(current_scene);
	obs_source_release(current_scene);
	obs_data_set_string(response_data, "status", "Scene filters opened.");
}

//-------------------VIDEO CAPTURE DEVICE MANAGEMENT-------------------
static const char *const VIDEO_CAPTURE_UNSUPPORTED =
	"Video capture devices can only be turned on and off in OBS on Windows";

void WebsocketActivateAllVideoCaptureDevices(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(request_data);
	UNUSED_PARAMETER(private_data);

	if (!StreamUP::SourceManager::VideoCaptureControlSupported()) {
		obs_data_set_string(response_data, "error", VIDEO_CAPTURE_UNSUPPORTED);
		obs_data_set_bool(response_data, "success", false);
		return;
	}

	bool success = StreamUP::SourceManager::ActivateAllVideoCaptureDevices(false);
	if (success) {
		obs_data_set_string(response_data, "status", "All video capture devices activated successfully");
		obs_data_set_bool(response_data, "success", true);
	} else {
		obs_data_set_string(response_data, "error", "Failed to activate video capture devices");
		obs_data_set_bool(response_data, "success", false);
	}
}

void WebsocketDeactivateAllVideoCaptureDevices(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(request_data);
	UNUSED_PARAMETER(private_data);

	if (!StreamUP::SourceManager::VideoCaptureControlSupported()) {
		obs_data_set_string(response_data, "error", VIDEO_CAPTURE_UNSUPPORTED);
		obs_data_set_bool(response_data, "success", false);
		return;
	}

	bool success = StreamUP::SourceManager::DeactivateAllVideoCaptureDevices(false);
	if (success) {
		obs_data_set_string(response_data, "status", "All video capture devices deactivated successfully");
		obs_data_set_bool(response_data, "success", true);
	} else {
		obs_data_set_string(response_data, "error", "Failed to deactivate video capture devices");
		obs_data_set_bool(response_data, "success", false);
	}
}

void WebsocketRefreshAllVideoCaptureDevices(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(request_data);
	UNUSED_PARAMETER(private_data);

	if (!StreamUP::SourceManager::VideoCaptureControlSupported()) {
		obs_data_set_string(response_data, "error", VIDEO_CAPTURE_UNSUPPORTED);
		obs_data_set_bool(response_data, "success", false);
		return;
	}

	bool success = StreamUP::SourceManager::RefreshAllVideoCaptureDevices(false);
	if (success) {
		obs_data_set_string(response_data, "status", "All video capture devices refresh initiated successfully");
		obs_data_set_bool(response_data, "success", true);
	} else {
		obs_data_set_string(response_data, "error", "Failed to refresh video capture devices");
		obs_data_set_bool(response_data, "success", false);
	}
}

//-------------------TRANSITION COPY/PASTE-------------------
void WebsocketCopyShowTransition(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(request_data);
	UNUSED_PARAMETER(private_data);

	// Trigger the hotkey handler to copy the show transition
	StreamUP::HotkeyManager::HotkeyCopyShowTransition(nullptr, OBS_INVALID_HOTKEY_ID, nullptr, true);
	obs_data_set_bool(response_data, "success", true);
}

void WebsocketCopyHideTransition(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(request_data);
	UNUSED_PARAMETER(private_data);

	// Trigger the hotkey handler to copy the hide transition
	StreamUP::HotkeyManager::HotkeyCopyHideTransition(nullptr, OBS_INVALID_HOTKEY_ID, nullptr, true);
	obs_data_set_bool(response_data, "success", true);
}

void WebsocketPasteShowTransition(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(request_data);
	UNUSED_PARAMETER(private_data);

	// Trigger the hotkey handler to paste the show transition
	StreamUP::HotkeyManager::HotkeyPasteShowTransition(nullptr, OBS_INVALID_HOTKEY_ID, nullptr, true);
	obs_data_set_bool(response_data, "success", true);
}

void WebsocketPasteHideTransition(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(request_data);
	UNUSED_PARAMETER(private_data);

	// Trigger the hotkey handler to paste the hide transition
	StreamUP::HotkeyManager::HotkeyPasteHideTransition(nullptr, OBS_INVALID_HOTKEY_ID, nullptr, true);
	obs_data_set_bool(response_data, "success", true);
}

//-------------------GROUP AND VISIBILITY MANAGEMENT-------------------
void WebsocketGroupSelectedSources(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(request_data);
	UNUSED_PARAMETER(private_data);

	bool success = StreamUP::SourceManager::GroupSelectedSources(false);
	obs_data_set_bool(response_data, "success", success);
	if (!success) {
		obs_data_set_string(response_data, "error", "Failed to group selected sources. Ensure at least one source is selected.");
	}
}

void WebsocketGroupSceneItems(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(private_data);
	auto fail = [&](const char *error) {
		obs_data_set_string(response_data, "error", error);
		obs_data_set_bool(response_data, "success", false);
	};

	const char *groupName = obs_data_get_string(request_data, "groupName");
	if (!groupName || !*groupName)
		return fail("'groupName' is required.");
	// Group names are source names, shared by every canvas.
	if (obs_source_t *taken = StreamUP::CanvasLookup::GetSourceByName(groupName)) {
		obs_source_release(taken);
		return fail("A source with that name already exists.");
	}

	// By UUID, so a scene on the vertical canvas is found too.
	obs_source_t *sceneSource = nullptr;
	const char *sceneUuid = obs_data_get_string(request_data, "sceneUuid");
	if (sceneUuid && *sceneUuid)
		sceneSource = obs_get_source_by_uuid(sceneUuid);
	if (!sceneSource)
		sceneSource = StreamUP::CanvasLookup::GetSourceByName(obs_data_get_string(request_data, "sceneName"));
	obs_scene_t *scene = obs_scene_from_source(sceneSource);
	if (!scene) {
		obs_source_release(sceneSource);
		return fail("Scene not found. Pass 'sceneUuid' or 'sceneName'.");
	}

	std::vector<int64_t> ids;
	obs_data_array_t *idArray = obs_data_get_array(request_data, "sceneItemIds");
	for (size_t i = 0; i < obs_data_array_count(idArray); i++) {
		obs_data_t *entry = obs_data_array_item(idArray, i);
		ids.push_back(obs_data_get_int(entry, "value"));
		obs_data_release(entry);
	}
	obs_data_array_release(idArray);
	if (ids.empty()) {
		obs_source_release(sceneSource);
		return fail("'sceneItemIds' must list at least one item.");
	}

	// OBS wants the items bottom to top, in the order they already stack.
	struct Walk {
		const std::vector<int64_t> *ids;
		std::vector<obs_sceneitem_t *> items;
	} walk{&ids, {}};
	obs_scene_enum_items(
		scene,
		[](obs_scene_t *, obs_sceneitem_t *item, void *param) {
			auto *w = static_cast<Walk *>(param);
			if (std::find(w->ids->begin(), w->ids->end(), obs_sceneitem_get_id(item)) != w->ids->end() &&
			    !obs_sceneitem_is_group(item))
				w->items.push_back(item);
			return true;
		},
		&walk);
	if (walk.items.size() != ids.size()) {
		obs_source_release(sceneSource);
		return fail("Some items were not found at the top level of the scene, or are groups themselves.");
	}

	obs_sceneitem_t *group = obs_scene_insert_group(scene, groupName, walk.items.data(), walk.items.size());
	if (!group) {
		obs_source_release(sceneSource);
		return fail("OBS could not make the group.");
	}
	obs_data_set_int(response_data, "sceneItemId", obs_sceneitem_get_id(group));
	obs_data_set_string(response_data, "groupUuid", obs_source_get_uuid(obs_sceneitem_get_source(group)));
	obs_data_set_bool(response_data, "success", true);
	obs_source_release(sceneSource);
}

void WebsocketToggleVisibilitySelectedSources(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(request_data);
	UNUSED_PARAMETER(private_data);

	bool success = StreamUP::SourceManager::ToggleVisibilitySelectedSources(false);
	obs_data_set_bool(response_data, "success", success);
	if (success) {
		// Report the resulting state so a Stream Deck key can flash Visible / Hidden.
		bool visible = StreamUP::SourceManager::CheckIfAnySelectedVisible();
		obs_data_set_bool(response_data, "visible", visible);
		obs_data_set_int(response_data, "count", StreamUP::SourceManager::GetSelectedSourceCount());
	} else {
		obs_data_set_string(response_data, "error", "Failed to toggle visibility. Ensure sources are selected.");
	}
}


//-------------------BACKUP-------------------
void WebsocketRequestCreateBackup(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(private_data);

	// Optional overrides; every one has a sensible default so a bare request
	// from a Stream Deck button just works.
	StreamUP::Backup::Options options;
	if (obs_data_has_user_value(request_data, "includeCredentials"))
		options.includeCredentials = obs_data_get_bool(request_data, "includeCredentials");
	if (obs_data_has_user_value(request_data, "collectMedia"))
		options.collectMedia = obs_data_get_bool(request_data, "collectMedia");

	// Default to the configured backup folder with a timestamped name, so the
	// caller does not have to know or invent a path.
	QString path = QString::fromUtf8(obs_data_get_string(request_data, "filePath"));
	if (path.isEmpty()) {
		const QString folder = StreamUP::Backup::ResolveBackupFolder();
		if (folder.isEmpty()) {
			obs_data_set_bool(response_data, "success", false);
			obs_data_set_string(response_data, "error", "Could not work out where to save the backup");
			return;
		}
		QDir().mkpath(folder);
		path = QDir(folder).filePath(StreamUP::Backup::SuggestedFileName());
	}

	const StreamUP::Backup::Result result = StreamUP::Backup::CreateBackup(path, options);
	obs_data_set_bool(response_data, "success", result.success);
	if (!result.success) {
		obs_data_set_string(response_data, "error", result.error.toUtf8().constData());
		return;
	}

	obs_data_set_string(response_data, "filePath", result.archivePath.toUtf8().constData());
	obs_data_set_int(response_data, "fileCount", result.fileCount);
	obs_data_set_int(response_data, "sizeBytes", result.archiveBytes);
	obs_data_set_bool(response_data, "credentialsIncluded", result.credentialsIncluded);
	// The audit is the useful part for automation: a scene pointing at a file
	// that no longer exists is a broken source, and this is how a dashboard
	// would notice.
	obs_data_set_int(response_data, "mediaReferenced", result.mediaReferenced);
	obs_data_set_int(response_data, "mediaMissing", result.mediaMissing);
	obs_data_set_int(response_data, "largeFilesSkipped", result.skippedLargeFiles.size());
}

void WebsocketRequestGetBackupInfo(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(request_data);
	UNUSED_PARAMETER(private_data);

	const StreamUP::SettingsManager::PluginSettings settings = StreamUP::SettingsManager::GetCurrentSettings();
	const QString folder = StreamUP::Backup::ResolveBackupFolder();

	obs_data_set_bool(response_data, "automaticEnabled", settings.backupAutomatic);
	obs_data_set_int(response_data, "keepCount", settings.backupKeepCount);
	obs_data_set_string(response_data, "folder", folder.toUtf8().constData());
	obs_data_set_string(response_data, "lastAutomaticDate", settings.backupLastAutoDate.c_str());

	// List what is actually there, newest first, so a caller can show or pick.
	obs_data_array_t *backups = obs_data_array_create();
	const QFileInfoList files =
		QDir(folder).entryInfoList({QStringLiteral("*.zip")}, QDir::Files, QDir::Time);
	for (const QFileInfo &info : files) {
		obs_data_t *entry = obs_data_create();
		obs_data_set_string(entry, "fileName", info.fileName().toUtf8().constData());
		obs_data_set_string(entry, "filePath", info.absoluteFilePath().toUtf8().constData());
		obs_data_set_int(entry, "sizeBytes", info.size());
		obs_data_set_string(entry, "modified",
				    info.lastModified().toString(Qt::ISODate).toUtf8().constData());
		obs_data_array_push_back(backups, entry);
		obs_data_release(entry);
	}
	obs_data_set_array(response_data, "backups", backups);
	obs_data_array_release(backups);

	obs_data_set_bool(response_data, "success", true);
}

//-------------------OVERLAY CONTROLS-------------------
namespace {

namespace oc = StreamUP::OverlayControls;

// Requests may name an overlay by its id ("aura") or its display name ("Aura").
bool FindOverlayFromRequest(obs_data_t *request_data, obs_data_t *response_data, oc::OverlayInfo &out)
{
	const QString wanted = QString::fromUtf8(obs_data_get_string(request_data, "overlay")).trimmed();
	if (wanted.isEmpty()) {
		obs_data_set_bool(response_data, "success", false);
		obs_data_set_string(response_data, "error", "'overlay' is required (an overlay id or name).");
		return false;
	}
	for (const oc::OverlayInfo &o : oc::ListOverlays()) {
		if (o.id.compare(wanted, Qt::CaseInsensitive) == 0 || o.name.compare(wanted, Qt::CaseInsensitive) == 0) {
			out = o;
			return true;
		}
	}
	obs_data_set_bool(response_data, "success", false);
	obs_data_set_string(response_data, "error", QString("No overlay called \"%1\".").arg(wanted).toUtf8().constData());
	return false;
}

void SetJson(obs_data_t *data, const char *key, const QJsonValue &v)
{
	if (v.isBool()) {
		obs_data_set_bool(data, key, v.toBool());
	} else if (v.isDouble()) {
		obs_data_set_double(data, key, v.toDouble());
	} else if (v.isArray() || v.isObject()) {
		// Wrapped so OBS parses it with the right type, then moved across.
		const QByteArray json =
			QJsonDocument(QJsonObject{{"v", v}}).toJson(QJsonDocument::Compact);
		obs_data_t *wrap = obs_data_create_from_json(json.constData());
		obs_data_item_t *item = obs_data_item_byname(wrap, "v");
		if (item && v.isArray()) {
			obs_data_array_t *arr = obs_data_item_get_array(item);
			obs_data_set_array(data, key, arr);
			obs_data_array_release(arr);
		} else if (item) {
			obs_data_t *obj = obs_data_item_get_obj(item);
			obs_data_set_obj(data, key, obj);
			obs_data_release(obj);
		}
		obs_data_item_release(&item);
		obs_data_release(wrap);
	} else {
		obs_data_set_string(data, key, v.toString().toUtf8().constData());
	}
}

QJsonValue GetJson(obs_data_t *data, const char *key)
{
	obs_data_item_t *item = obs_data_item_byname(data, key);
	if (!item)
		return QJsonValue(QJsonValue::Undefined);
	QJsonValue out(QJsonValue::Undefined);
	switch (obs_data_item_gettype(item)) {
	case OBS_DATA_BOOLEAN:
		out = obs_data_item_get_bool(item);
		break;
	case OBS_DATA_NUMBER:
		out = obs_data_item_get_double(item);
		break;
	case OBS_DATA_STRING:
		out = QString::fromUtf8(obs_data_item_get_string(item));
		break;
	case OBS_DATA_OBJECT: {
		obs_data_t *obj = obs_data_item_get_obj(item);
		out = QJsonDocument::fromJson(QByteArray(obj ? obs_data_get_json(obj) : "{}")).object();
		obs_data_release(obj);
		break;
	}
	case OBS_DATA_ARRAY: {
		// Arrays have no JSON of their own; read them through a wrapper.
		obs_data_array_t *arr = obs_data_item_get_array(item);
		obs_data_t *wrap = obs_data_create();
		obs_data_set_array(wrap, "v", arr);
		out = QJsonDocument::fromJson(QByteArray(obs_data_get_json(wrap))).object().value("v");
		obs_data_release(wrap);
		obs_data_array_release(arr);
		break;
	}
	default:
		break;
	}
	obs_data_item_release(&item);
	return out;
}

const char *TypeName(oc::ControlType t)
{
	switch (t) {
	case oc::ControlType::Colour:
		return "colour";
	case oc::ControlType::Slider:
		return "slider";
	case oc::ControlType::Number:
		return "number";
	case oc::ControlType::Toggle:
		return "toggle";
	case oc::ControlType::Text:
		return "text";
	case oc::ControlType::TextArea:
		return "textarea";
	case oc::ControlType::Select:
		return "select";
	case oc::ControlType::Font:
		return "font";
	case oc::ControlType::Platforms:
		return "platforms";
	case oc::ControlType::Layout:
		return "layout";
	case oc::ControlType::Image:
		return "image";
	}
	return "";
}

} // namespace

void WebsocketGetOverlays(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(request_data);
	UNUSED_PARAMETER(private_data);
	obs_data_array_t *list = obs_data_array_create();
	for (const oc::OverlayInfo &o : oc::ListOverlays()) {
		obs_data_t *item = obs_data_create();
		obs_data_set_string(item, "id", o.id.toUtf8().constData());
		obs_data_set_string(item, "name", o.name.toUtf8().constData());
		obs_data_set_string(item, "version", o.version.toUtf8().constData());
		int controls = 0;
		for (const oc::GroupInfo &g : o.groups)
			controls += g.controls.size();
		obs_data_set_int(item, "controls", controls);
		obs_data_set_int(item, "links", o.links);
		obs_data_set_int(item, "missingLinks", o.missing);
		obs_data_array_push_back(list, item);
		obs_data_release(item);
	}
	obs_data_set_array(response_data, "overlays", list);
	obs_data_array_release(list);
	obs_data_set_bool(response_data, "success", true);
}

// Registers (or re-registers) an overlay's controls from a .StreamUP file
// without installing any of its sources. For a creator iterating on a product:
// the scenes already exist, only the control panel needs the new manifest.
void WebsocketRegisterOverlay(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(private_data);
	const QString file = QString::fromUtf8(obs_data_get_string(request_data, "file")).trimmed();
	if (file.isEmpty()) {
		obs_data_set_string(response_data, "error", "'file' is required (the path of a .StreamUP file).");
		obs_data_set_bool(response_data, "success", false);
		return;
	}
	QString overlayId;
	QString error;
	if (!oc::RegisterFromFile(file, &overlayId, &error)) {
		obs_data_set_string(response_data, "error", error.toUtf8().constData());
		obs_data_set_bool(response_data, "success", false);
		return;
	}
	StreamUP::Products::CacheIconFromFile(file);
	oc::OverlayInfo info;
	if (oc::GetOverlay(overlayId, info)) {
		obs_data_set_int(response_data, "links", info.links);
		obs_data_set_int(response_data, "missingLinks", info.missing);
	}
	obs_data_set_string(response_data, "overlay", overlayId.toUtf8().constData());
	obs_data_set_bool(response_data, "success", true);
}

void WebsocketGetOverlayControls(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(private_data);
	oc::OverlayInfo o;
	if (!FindOverlayFromRequest(request_data, response_data, o))
		return;

	obs_data_set_string(response_data, "id", o.id.toUtf8().constData());
	obs_data_set_string(response_data, "name", o.name.toUtf8().constData());
	obs_data_array_t *groups = obs_data_array_create();
	for (const oc::GroupInfo &g : o.groups) {
		obs_data_t *group = obs_data_create();
		obs_data_set_string(group, "label", g.label.toUtf8().constData());
		obs_data_array_t *controls = obs_data_array_create();
		for (const oc::ControlInfo &c : g.controls) {
			obs_data_t *control = obs_data_create();
			obs_data_set_string(control, "id", c.id.toUtf8().constData());
			obs_data_set_string(control, "type", TypeName(c.type));
			obs_data_set_string(control, "label", c.label.toUtf8().constData());
			SetJson(control, "value", c.value);
			SetJson(control, "default", c.defaultValue);
			obs_data_set_bool(control, "changed", c.applied);
			if (!c.tab.isEmpty())
				obs_data_set_string(control, "tab", c.tab.toUtf8().constData());
			if (c.type == oc::ControlType::Slider || c.type == oc::ControlType::Number) {
				obs_data_set_double(control, "min", c.min);
				obs_data_set_double(control, "max", c.max);
				obs_data_set_double(control, "step", c.step);
				obs_data_set_string(control, "unit", c.unit.toUtf8().constData());
			}
			obs_data_array_push_back(controls, control);
			obs_data_release(control);
		}
		obs_data_set_array(group, "controls", controls);
		obs_data_array_release(controls);
		obs_data_array_push_back(groups, group);
		obs_data_release(group);
	}
	obs_data_set_array(response_data, "groups", groups);
	obs_data_array_release(groups);

	obs_data_array_t *presets = obs_data_array_create();
	for (const oc::PresetInfo &p : o.presets) {
		obs_data_t *preset = obs_data_create();
		obs_data_set_string(preset, "name", p.name.toUtf8().constData());
		obs_data_set_bool(preset, "builtIn", p.builtIn);
		obs_data_array_push_back(presets, preset);
		obs_data_release(preset);
	}
	obs_data_set_array(response_data, "presets", presets);
	obs_data_array_release(presets);

	obs_data_array_t *actions = obs_data_array_create();
	for (const oc::ActionInfo &a : o.actions) {
		obs_data_t *action = obs_data_create();
		obs_data_set_string(action, "id", a.id.toUtf8().constData());
		obs_data_set_string(action, "type", "use_as_transition");
		obs_data_set_string(action, "scene", a.scene.toUtf8().constData());
		obs_data_set_string(action, "transition", a.transition.toUtf8().constData());
		obs_data_set_bool(action, "exists", a.exists);
		obs_data_set_bool(action, "current", a.current);
		obs_data_array_push_back(actions, action);
		obs_data_release(action);
	}
	obs_data_set_array(response_data, "actions", actions);
	obs_data_array_release(actions);
	obs_data_set_bool(response_data, "success", true);
}

void WebsocketSetOverlayControl(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(private_data);
	oc::OverlayInfo o;
	if (!FindOverlayFromRequest(request_data, response_data, o))
		return;
	const QString control = QString::fromUtf8(obs_data_get_string(request_data, "control"));
	const QJsonValue value = GetJson(request_data, "value");
	if (control.isEmpty() || value.isUndefined()) {
		obs_data_set_bool(response_data, "success", false);
		obs_data_set_string(response_data, "error", "'control' and 'value' are required.");
		return;
	}
	QString error;
	if (!oc::SetControlValue(o.id, control, value, &error)) {
		obs_data_set_bool(response_data, "success", false);
		obs_data_set_string(response_data, "error", error.toUtf8().constData());
		return;
	}
	obs_data_set_bool(response_data, "success", true);
}

void WebsocketResetOverlayControls(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(private_data);
	oc::OverlayInfo o;
	if (!FindOverlayFromRequest(request_data, response_data, o))
		return;
	const QString control = QString::fromUtf8(obs_data_get_string(request_data, "control"));
	const bool ok = control.isEmpty() ? oc::ResetAll(o.id) : oc::ResetControl(o.id, control);
	obs_data_set_bool(response_data, "success", ok);
	if (!ok)
		obs_data_set_string(response_data, "error",
				    QString("\"%1\" has no control \"%2\".").arg(o.name, control).toUtf8().constData());
}

void WebsocketApplyOverlayPreset(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(private_data);
	oc::OverlayInfo o;
	if (!FindOverlayFromRequest(request_data, response_data, o))
		return;
	QString error;
	const bool ok = oc::ApplyPreset(o.id, QString::fromUtf8(obs_data_get_string(request_data, "preset")), &error);
	obs_data_set_bool(response_data, "success", ok);
	if (!ok)
		obs_data_set_string(response_data, "error", error.toUtf8().constData());
}

void WebsocketOpenOverlayControls(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(private_data);
	oc::OverlayInfo o;
	if (!FindOverlayFromRequest(request_data, response_data, o))
		return;
	StreamUP::OverlayControlsWindow::Show(o.id);
	obs_data_set_bool(response_data, "success", true);
}

void WebsocketRunOverlayAction(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(private_data);
	oc::OverlayInfo o;
	if (!FindOverlayFromRequest(request_data, response_data, o))
		return;
	QString actionId = QString::fromUtf8(obs_data_get_string(request_data, "action"));
	if (actionId.isEmpty() && !o.actions.isEmpty())
		actionId = o.actions.first().id;
	// Adding a transition drives OBS's own windows: UI thread, and wait.
	struct ActionTask {
		QString overlay;
		QString action;
		QString message;
		QString error;
		bool ok = false;
	} task{o.id, actionId, QString(), QString(), false};
	obs_queue_task(
		OBS_TASK_UI,
		[](void *param) {
			auto *t = static_cast<ActionTask *>(param);
			t->ok = oc::RunAction(t->overlay, t->action, &t->message, &t->error);
		},
		&task, true);
	obs_data_set_bool(response_data, "success", task.ok);
	obs_data_set_string(response_data, task.ok ? "message" : "error",
			    (task.ok ? task.message : task.error).toUtf8().constData());
}

void WebsocketGetMyProducts(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(request_data);
	UNUSED_PARAMETER(private_data);
	struct ListTask {
		QList<StreamUP::Products::ProductEntry> products;
	} task;
	obs_queue_task(
		OBS_TASK_UI,
		[](void *param) { static_cast<ListTask *>(param)->products = StreamUP::Products::ListProducts(); }, &task,
		true);
	obs_data_array_t *list = obs_data_array_create();
	for (const StreamUP::Products::ProductEntry &p : task.products) {
		obs_data_t *item = obs_data_create();
		obs_data_set_string(item, "id", p.id.toUtf8().constData());
		obs_data_set_string(item, "name", p.name.toUtf8().constData());
		obs_data_set_string(item, "version", p.version.toUtf8().constData());
		obs_data_set_string(item, "overlay", p.overlayId.toUtf8().constData());
		obs_data_set_bool(item, "stamped", p.stamped);
		obs_data_set_bool(item, "transition", p.isTransition);
		obs_data_array_t *scenes = obs_data_array_create();
		for (const QString &scene : p.scenes) {
			obs_data_t *sd = obs_data_create();
			obs_data_set_string(sd, "name", scene.toUtf8().constData());
			obs_data_array_push_back(scenes, sd);
			obs_data_release(sd);
		}
		obs_data_set_array(item, "scenes", scenes);
		obs_data_array_release(scenes);
		obs_data_array_push_back(list, item);
		obs_data_release(item);
	}
	obs_data_set_array(response_data, "products", list);
	obs_data_array_release(list);
	obs_data_set_bool(response_data, "success", true);
}

void WebsocketOpenMyProducts(obs_data_t *request_data, obs_data_t *response_data, void *private_data)
{
	UNUSED_PARAMETER(request_data);
	UNUSED_PARAMETER(private_data);
	StreamUP::MyProductsWindow::Show();
	obs_data_set_bool(response_data, "success", true);
}


} // namespace WebSocketAPI
} // namespace StreamUP
