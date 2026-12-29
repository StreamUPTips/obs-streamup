#pragma once

#include <obs.h>
#include <obs.hpp>
#include <graphics/graphics.h>
#include <util/threading.h>

#include <atomic>
#include <mutex>
#include <string>
#include <vector>

namespace StreamUP {
namespace AdjustmentLayer {

enum FilterMode {
	FILTER_MODE_ALL_BELOW = 0,
	FILTER_MODE_INCLUDE_LIST = 1,
	FILTER_MODE_EXCLUDE_LIST = 2,
};

// A scene this layer is in, and the group in it when it sits inside one.
struct LayerParent {
	OBSSource scene;
	OBSSceneItem group;
};

// An item Hide Originals is looking after.
struct HiddenItem {
	OBSSceneItem item;
	obs_source_t *held = nullptr; // Kept running by the layer (a reference)
	bool ours = true;             // False once the user switched it back on
};

struct AdjustmentLayerData {
	obs_source_t *source;

	gs_texrender_t *composite_render;
	gs_texrender_t *scratch_render;
	gs_effect_t *opacity_effect;

	uint32_t canvas_width;
	uint32_t canvas_height;

	// Mutex protecting filter_sources writes from Update() (UI thread)
	// against reads in VideoTick/VideoRender (render thread)
	pthread_mutex_t settings_mutex;

	// Properties (simple types are safe for unsynchronized cross-thread
	// reads on x86 - worst case is a one-frame stale value)
	int opacity;         // 0-100, default 100
	bool group_only;     // When in a group, only affect group siblings
	bool hide_originals; // Replace originals with filtered output
	int filter_mode;     // FilterMode enum
	bool auto_snap_zorder; // In include/exclude mode, snap our scene-item z-position
	                       // to one slot above the lowest passing item so the
	                       // filtered composite renders at the correct z-order
	                       // and items above stay visible.

	// filter_sources is written by Update() under settings_mutex.
	// render_filter_sources is swapped in VideoTick() and read by render.
	std::vector<std::string> filter_sources;
	std::vector<std::string> render_filter_sources;
	bool settings_dirty;

	// What Hide Originals has hidden. Only touched on the graphics thread
	// (and in Destroy). The held sources are also listed on their own, as
	// OBS asks for them from any thread.
	std::vector<HiddenItem> hidden_items;
	std::mutex held_mutex;
	std::vector<obs_source_t *> held_sources;

	// The id written into item markers, and the one this layer was saved
	// under (they differ when a collection is loaded under new ids).
	std::string marker_layer;
	std::string previous_layer;
	std::atomic<bool> loaded{false};

	// Frames left in which stray markers are looked for
	std::atomic<bool> rescan_requested{false};
	int rescan_ticks = 0;

	// Saved by a version without markers: claim its hidden items once
	std::atomic<bool> adopt_legacy{false};
	float adopt_legacy_wait = 0.0f;

	// What to draw this frame, with a reference on each item
	std::vector<OBSSceneItem> collected_items;
};

void Register();

} // namespace AdjustmentLayer
} // namespace StreamUP
