#include "adjustment-layer.hpp"
#include "source-icon.hpp"
#include "../core/canvas-lookup.hpp"
#include "version.h"

#include <obs.h>
#include <obs-module.h>
#include <util/threading.h>
#include <graphics/vec4.h>
#include <graphics/matrix4.h>
#include <graphics/srgb.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#define SOURCE_ID "streamup_adjustment_layer"

// Compatibility: TransitionIsActive() was added after OBS 31.1.0.
// Approximate it by checking whether the transition time is mid-progress.
static inline bool TransitionIsActive(obs_source_t *transition)
{
	float t = obs_transition_get_time(transition);
	return t > 0.0f && t < 1.0f;
}

// Scene-item visibility mutations (set_visible) are global and fire instantly,
// which causes originals to pop on/off mid-transition. Defer mutations while
// the program transition is animating.
static bool IsProgramTransitionActive()
{
	// What is really on Program, so a scene's own transition counts too. The
	// frontend's answer comes from a Qt combo box, which is not safe to read
	// on the graphics thread.
	obs_source_t *tr = obs_get_output_source(0);
	if (!tr)
		return false;
	bool active = obs_source_get_type(tr) == OBS_SOURCE_TYPE_TRANSITION &&
		      TransitionIsActive(tr);
	obs_source_release(tr);
	return active;
}

// Inline effect shader for opacity - multiplies all 4 channels (premultiplied-safe)
static const char *OPACITY_EFFECT_STR =
	"uniform float4x4 ViewProj;\n"
	"uniform texture2d image;\n"
	"uniform float4 color;\n"
	"sampler_state texSampler {\n"
	"    Filter = Linear;\n"
	"    AddressU = Clamp;\n"
	"    AddressV = Clamp;\n"
	"};\n"
	"struct VertData {\n"
	"    float4 pos : POSITION;\n"
	"    float2 uv : TEXCOORD0;\n"
	"};\n"
	"VertData VS(VertData v) {\n"
	"    VertData o;\n"
	"    o.pos = mul(float4(v.pos.xyz, 1.0), ViewProj);\n"
	"    o.uv = v.uv;\n"
	"    return o;\n"
	"}\n"
	"float4 PS(VertData v) : TARGET {\n"
	"    return image.Sample(texSampler, v.uv) * color;\n"
	"}\n"
	"technique Draw {\n"
	"    pass {\n"
	"        vertex_shader = VS(v);\n"
	"        pixel_shader = PS(v);\n"
	"    }\n"
	"}\n";

// Blend mode parameters - replicated from obs-scene.c
static const struct {
	enum gs_blend_type src_color;
	enum gs_blend_type src_alpha;
	enum gs_blend_type dst_color;
	enum gs_blend_type dst_alpha;
	enum gs_blend_op_type op;
} blend_mode_params[] = {
	// OBS_BLEND_NORMAL
	{GS_BLEND_ONE, GS_BLEND_ONE, GS_BLEND_INVSRCALPHA,
	 GS_BLEND_INVSRCALPHA, GS_BLEND_OP_ADD},
	// OBS_BLEND_ADDITIVE
	{GS_BLEND_ONE, GS_BLEND_ONE, GS_BLEND_ONE, GS_BLEND_ONE,
	 GS_BLEND_OP_ADD},
	// OBS_BLEND_SUBTRACT
	{GS_BLEND_ONE, GS_BLEND_ONE, GS_BLEND_ONE, GS_BLEND_ONE,
	 GS_BLEND_OP_REVERSE_SUBTRACT},
	// OBS_BLEND_SCREEN
	{GS_BLEND_ONE, GS_BLEND_ONE, GS_BLEND_INVSRCCOLOR,
	 GS_BLEND_INVSRCALPHA, GS_BLEND_OP_ADD},
	// OBS_BLEND_MULTIPLY
	{GS_BLEND_DSTCOLOR, GS_BLEND_DSTALPHA, GS_BLEND_INVSRCALPHA,
	 GS_BLEND_INVSRCALPHA, GS_BLEND_OP_ADD},
	// OBS_BLEND_LIGHTEN
	{GS_BLEND_ONE, GS_BLEND_ONE, GS_BLEND_ONE, GS_BLEND_ONE,
	 GS_BLEND_OP_MAX},
	// OBS_BLEND_DARKEN
	{GS_BLEND_ONE, GS_BLEND_ONE, GS_BLEND_ONE, GS_BLEND_ONE,
	 GS_BLEND_OP_MIN},
};

namespace StreamUP {
namespace AdjustmentLayer {

// ---- Forward declarations ----
static const char *GetName(void *type_data);
static void *Create(obs_data_t *settings, obs_source_t *source);
static void Destroy(void *data);
static void Load(void *data, obs_data_t *settings);
static void Save(void *data, obs_data_t *settings);
static void EnumActiveSources(void *data, obs_source_enum_proc_t enum_callback,
			      void *param);
static uint32_t GetWidth(void *data);
static uint32_t GetHeight(void *data);
static void VideoTick(void *data, float seconds);
static void VideoRender(void *data, gs_effect_t *effect);
static obs_properties_t *GetProperties(void *data);
static void GetDefaults(obs_data_t *settings);
static void Update(void *data, obs_data_t *settings);

// ---- Helper: check if crop is non-zero ----
static inline bool HasCrop(const struct obs_sceneitem_crop &crop)
{
	return crop.left > 0 || crop.top > 0 || crop.right > 0 ||
	       crop.bottom > 0;
}

// ---- Helper: compute bounds_crop from public API ----
// Replicates the bounds-crop logic from obs-scene.c calculate_bounds_data().
// The internal item->bounds_crop has no public getter; obs_sceneitem_get_bounds_crop()
// only returns the boolean flag. This helper recomputes the pixel crop values.
static struct obs_sceneitem_crop ComputeBoundsCrop(obs_sceneitem_t *item)
{
	struct obs_sceneitem_crop bc = {};

	struct obs_transform_info info;
	obs_sceneitem_get_info2(item, &info);

	if (!info.crop_to_bounds)
		return bc;
	if (info.bounds_type != OBS_BOUNDS_SCALE_OUTER &&
	    info.bounds_type != OBS_BOUNDS_SCALE_TO_WIDTH &&
	    info.bounds_type != OBS_BOUNDS_SCALE_TO_HEIGHT)
		return bc;

	obs_source_t *source = obs_sceneitem_get_source(item);
	uint32_t width = obs_source_get_width(source);
	uint32_t height = obs_source_get_height(source);
	if (width == 0 || height == 0)
		return bc;

	struct obs_sceneitem_crop crop;
	obs_sceneitem_get_crop(item, &crop);

	uint32_t crop_cx = crop.left + crop.right;
	uint32_t crop_cy = crop.top + crop.bottom;
	uint32_t cx = (crop_cx > width) ? 2 : (width - crop_cx);
	uint32_t cy = (crop_cy > height) ? 2 : (height - crop_cy);

	// info.scale and info.bounds are already in absolute coordinates
	struct vec2 scale = info.scale;
	struct vec2 bounds = info.bounds;

	float fwidth = (float)cx * fabsf(scale.x);
	float fheight = (float)cy * fabsf(scale.y);
	if (fwidth == 0.0f || fheight == 0.0f)
		return bc;
	float item_aspect = fwidth / fheight;
	float bounds_aspect = bounds.x / bounds.y;

	if (info.bounds_type == OBS_BOUNDS_SCALE_OUTER) {
		bool use_width = !(bounds_aspect < item_aspect);
		float mul = use_width ? bounds.x / fwidth
				      : bounds.y / fheight;
		vec2_mulf(&scale, &scale, mul);
	} else if (info.bounds_type == OBS_BOUNDS_SCALE_TO_WIDTH) {
		vec2_mulf(&scale, &scale, bounds.x / fwidth);
	} else if (info.bounds_type == OBS_BOUNDS_SCALE_TO_HEIGHT) {
		vec2_mulf(&scale, &scale, bounds.y / fheight);
	}

	float scaled_w = (float)cx * scale.x;
	float scaled_h = (float)cy * scale.y;

	float width_diff = bounds.x - fabsf(scaled_w);
	float height_diff = bounds.y - fabsf(scaled_h);

	if (width_diff >= -0.1f && height_diff >= -0.1f)
		return bc;

	bool crop_width = width_diff < -0.1f;
	bool crop_flipped = crop_width ? scaled_w < 0.0f : scaled_h < 0.0f;

	float crop_diff = crop_width ? width_diff : height_diff;
	float crop_scale = crop_width ? scale.x : scale.y;

	uint32_t crop_align_mask =
		crop_width ? (OBS_ALIGN_LEFT | OBS_ALIGN_RIGHT)
			   : (OBS_ALIGN_TOP | OBS_ALIGN_BOTTOM);
	uint32_t crop_align = info.bounds_alignment & crop_align_mask;

	float overdraw = fabsf(crop_diff / crop_scale);

	float overdraw_tl;
	if (crop_align & (OBS_ALIGN_TOP | OBS_ALIGN_LEFT))
		overdraw_tl = 0;
	else if (crop_align & (OBS_ALIGN_BOTTOM | OBS_ALIGN_RIGHT))
		overdraw_tl = overdraw;
	else
		overdraw_tl = overdraw / 2;

	float overdraw_br = overdraw - overdraw_tl;

	int crop_br, crop_tl;
	if (crop_flipped) {
		crop_br = (int)roundf(overdraw_tl);
		crop_tl = (int)roundf(overdraw_br);
	} else {
		crop_br = (int)roundf(overdraw_br);
		crop_tl = (int)roundf(overdraw_tl);
	}

	if (crop_width) {
		bc.right = crop_br;
		bc.left = crop_tl;
	} else {
		bc.bottom = crop_br;
		bc.top = crop_tl;
	}

	return bc;
}

// ---- Helper: calculate cropped width ----
static inline uint32_t CalcCroppedWidth(const struct obs_sceneitem_crop &crop,
					const struct obs_sceneitem_crop &bcrop,
					uint32_t width)
{
	uint32_t crop_cx =
		crop.left + crop.right + bcrop.left + bcrop.right;
	return (crop_cx > width) ? 2 : (width - crop_cx);
}

// ---- Helper: calculate cropped height ----
static inline uint32_t
CalcCroppedHeight(const struct obs_sceneitem_crop &crop,
		  const struct obs_sceneitem_crop &bcrop, uint32_t height)
{
	uint32_t crop_cy =
		crop.top + crop.bottom + bcrop.top + bcrop.bottom;
	return (crop_cy > height) ? 2 : (height - crop_cy);
}

// ---- Helper: check if a source name is in the filter list ----
static bool IsSourceInList(const std::vector<std::string> &list,
			   const char *name)
{
	if (!name)
		return false;
	for (const auto &entry : list) {
		if (entry == name)
			return true;
	}
	return false;
}

// ---- Helper: check if item passes the filter mode ----
static bool PassesFilter(AdjustmentLayerData *d, obs_sceneitem_t *item)
{
	if (d->filter_mode == FILTER_MODE_ALL_BELOW)
		return true;

	const char *name =
		obs_source_get_name(obs_sceneitem_get_source(item));
	bool in_list = IsSourceInList(d->render_filter_sources, name);

	if (d->filter_mode == FILTER_MODE_INCLUDE_LIST)
		return in_list;
	else // FILTER_MODE_EXCLUDE_LIST
		return !in_list;
}

// ---- Helper: hide an item without triggering its hide transition ----
// Temporarily removes the hide transition, sets invisible, then restores it.
static void HideItemSilently(obs_sceneitem_t *item)
{
	obs_source_t *tr = obs_sceneitem_get_transition(item, false);
	if (tr)
		tr = obs_source_get_ref(tr);

	obs_sceneitem_set_transition(item, false, nullptr);
	obs_sceneitem_set_visible(item, false);
	obs_sceneitem_set_transition(item, false, tr);

	if (tr)
		obs_source_release(tr);
}

// ---- Helper: show an item without triggering its show transition ----
static void ShowItemSilently(obs_sceneitem_t *item)
{
	obs_source_t *tr = obs_sceneitem_get_transition(item, true);
	if (tr)
		tr = obs_source_get_ref(tr);

	obs_sceneitem_set_transition(item, true, nullptr);
	obs_sceneitem_set_visible(item, true);
	obs_sceneitem_set_transition(item, true, tr);

	if (tr)
		obs_source_release(tr);
}

// ---- Hidden item markers ----
//
// Hide Originals switches scene items off, and that is part of the scene's
// saved state. Each item it hides therefore carries a marker in its private
// settings saying which layer hid it and where, so it can be put back after a
// crash or a save. The marker is only believed for the exact item it was
// written for: OBS copies private settings when a scene is duplicated.
//
// The marker stays on the item once written and only its flag changes, so a
// save on another thread never sees the settings change shape.

static const char *const MARKER_OWNER = "streamup_adjustment_layer_owner";
static const char *const MARKER_HIDDEN = "streamup_adjustment_layer_hid";

// How long after a load, or after a scene is added, copied markers are tidied.
static const int RESCAN_TICKS = 60;

// Where an item is: "/<scene or group>/<item id>"
static std::string MarkerPlace(obs_sceneitem_t *item)
{
	obs_scene_t *scene = obs_sceneitem_get_scene(item);
	const char *uuid =
		scene ? obs_source_get_uuid(obs_scene_get_source(scene))
		      : nullptr;
	return std::string("/") + (uuid ? uuid : "") + "/" +
	       std::to_string(obs_sceneitem_get_id(item));
}

static bool InPrivateScene(obs_sceneitem_t *item)
{
	obs_scene_t *scene = obs_sceneitem_get_scene(item);
	return scene && obs_obj_is_private(obs_scene_get_source(scene));
}

static void WriteMarker(AdjustmentLayerData *d, obs_sceneitem_t *item)
{
	OBSDataAutoRelease priv = obs_sceneitem_get_private_settings(item);
	const std::string owner = d->marker_layer + MarkerPlace(item);
	if (owner != obs_data_get_string(priv, MARKER_OWNER))
		obs_data_set_string(priv, MARKER_OWNER, owner.c_str());
	obs_data_set_bool(priv, MARKER_HIDDEN, true);
}

// True when this layer, or the one it was loaded or copied from, wrote it.
static bool MarkerIsOurs(const AdjustmentLayerData *d, const char *owner)
{
	const std::string text = owner;
	const std::string prefix = text.substr(0, text.find('/'));
	if (prefix.empty())
		return false;
	return prefix == d->marker_layer ||
	       (d->loaded && prefix == d->previous_layer);
}

static void ClearMarker(AdjustmentLayerData *d, obs_sceneitem_t *item)
{
	OBSDataAutoRelease priv = obs_sceneitem_get_private_settings(item);
	if (obs_data_get_bool(priv, MARKER_HIDDEN) &&
	    MarkerIsOurs(d, obs_data_get_string(priv, MARKER_OWNER)))
		obs_data_set_bool(priv, MARKER_HIDDEN, false);
}

// Whether an invisible item was hidden by this layer and not by the user.
static bool TrustsMarker(AdjustmentLayerData *d, obs_sceneitem_t *item)
{
	OBSDataAutoRelease priv = obs_sceneitem_get_private_settings(item);
	if (!obs_data_get_bool(priv, MARKER_HIDDEN))
		return false;

	const char *owner = obs_data_get_string(priv, MARKER_OWNER);
	if (!MarkerIsOurs(d, owner))
		return false;
	if (d->marker_layer + MarkerPlace(item) == owner)
		return true;

	// A copied marker. It is right at the moment of the copy, and stays
	// right in Studio Mode's own copy of the scene, where the user has no
	// way to hide anything. In any other scene the user may have changed
	// the item since, so it counts for nothing.
	return d->rescan_ticks > 0 || InPrivateScene(item);
}

// ---- Parent scene discovery ----
struct ParentSearchData {
	obs_source_t *target_source;
	bool found;
	OBSSceneItem group;
};

static bool FindInGroupCallback(obs_scene_t *scene, obs_sceneitem_t *item,
				void *data)
{
	UNUSED_PARAMETER(scene);
	auto *search = static_cast<ParentSearchData *>(data);
	if (obs_sceneitem_get_source(item) == search->target_source) {
		search->found = true;
		return false;
	}
	return true;
}

static bool FindInSceneCallback(obs_scene_t *scene, obs_sceneitem_t *item,
				void *data)
{
	UNUSED_PARAMETER(scene);
	auto *search = static_cast<ParentSearchData *>(data);

	if (obs_sceneitem_get_source(item) == search->target_source) {
		search->found = true;
		return false;
	}

	if (obs_sceneitem_is_group(item)) {
		obs_sceneitem_group_enum_items(item, FindInGroupCallback,
					       search);
		if (search->found) {
			search->group = item;
			return false;
		}
	}

	return true;
}

// The scenes on Program. In Studio Mode these can be private copies that no
// scene list contains.
static std::vector<OBSSource> GetProgramScenes()
{
	std::vector<OBSSource> scenes;
	OBSSourceAutoRelease output = obs_get_output_source(0);
	if (!output)
		return scenes;

	if (obs_source_get_type(output) == OBS_SOURCE_TYPE_TRANSITION) {
		OBSSourceAutoRelease a = obs_transition_get_source(
			output, OBS_TRANSITION_SOURCE_A);
		OBSSourceAutoRelease b = obs_transition_get_source(
			output, OBS_TRANSITION_SOURCE_B);
		if (b && obs_scene_from_source(b))
			scenes.emplace_back(b.Get());
		if (a && a.Get() != b.Get() && obs_scene_from_source(a))
			scenes.emplace_back(a.Get());
	} else if (obs_scene_from_source(output)) {
		scenes.emplace_back(output.Get());
	}
	return scenes;
}

// Every scene on every canvas, plus the ones on Program. They are only
// gathered here and looked into afterwards, once OBS's own lists are unlocked.
static std::vector<OBSSource> GetAllScenes()
{
	std::vector<OBSCanvas> canvases;
	obs_enum_canvases(
		[](void *param, obs_canvas_t *canvas) {
			static_cast<std::vector<OBSCanvas> *>(param)
				->emplace_back(canvas);
			return true;
		},
		&canvases);

	std::vector<OBSSource> scenes;
	for (const OBSCanvas &canvas : canvases) {
		if (!canvas)
			continue;
		obs_canvas_enum_scenes(
			canvas,
			[](void *param, obs_source_t *source) {
				static_cast<std::vector<OBSSource> *>(param)
					->emplace_back(source);
				return true;
			},
			&scenes);
	}

	for (const OBSSource &program : GetProgramScenes()) {
		bool listed = false;
		for (const OBSSource &scene : scenes) {
			if (scene.Get() == program.Get()) {
				listed = true;
				break;
			}
		}
		if (!listed)
			scenes.push_back(program);
	}
	return scenes;
}

// The scenes a layer sits in, the ones on Program first.
static std::vector<LayerParent> FindParents(obs_source_t *self,
					    bool showing_only)
{
	std::vector<LayerParent> parents;
	for (const OBSSource &source : GetAllScenes()) {
		if (!source || (showing_only && !obs_source_showing(source)))
			continue;
		obs_scene_t *scene = obs_scene_from_source(source);
		if (!scene)
			continue;

		ParentSearchData search = {self, false, OBSSceneItem()};
		obs_scene_enum_items(scene, FindInSceneCallback, &search);
		if (search.found)
			parents.push_back({source, search.group});
	}

	std::stable_partition(parents.begin(), parents.end(),
			      [](const LayerParent &parent) {
				      return obs_source_active(parent.scene);
			      });
	return parents;
}

// ---- Render a single scene item onto the composite texture ----
static void RenderSceneItem(AdjustmentLayerData *data, obs_sceneitem_t *item)
{
	obs_source_t *item_source = obs_sceneitem_get_source(item);
	uint32_t source_width = obs_source_get_width(item_source);
	uint32_t source_height = obs_source_get_height(item_source);

	if (source_width == 0 || source_height == 0)
		return;

	// Determine what to render: show/hide transition or raw source
	obs_source_t *render_source = item_source;
	bool is_visible = obs_sceneitem_visible(item);

	obs_source_t *show_tr = obs_sceneitem_get_transition(item, true);
	obs_source_t *hide_tr = obs_sceneitem_get_transition(item, false);

	if (is_visible && show_tr && TransitionIsActive(show_tr)) {
		obs_transition_set_size(show_tr, source_width, source_height);
		render_source = show_tr;
	} else if (!is_visible && hide_tr &&
		   TransitionIsActive(hide_tr)) {
		obs_transition_set_size(hide_tr, source_width, source_height);
		render_source = hide_tr;
	}

	struct obs_sceneitem_crop crop;
	obs_sceneitem_get_crop(item, &crop);

	struct obs_sceneitem_crop bounds_crop = ComputeBoundsCrop(item);

	enum obs_blending_type blend_type =
		obs_sceneitem_get_blending_mode(item);
	enum obs_blending_method blend_method =
		obs_sceneitem_get_blending_method(item);

	struct matrix4 draw_transform;
	obs_sceneitem_get_draw_transform(item, &draw_transform);

	bool needs_scratch = (blend_type != OBS_BLEND_NORMAL) ||
			     HasCrop(crop) || HasCrop(bounds_crop);

	if (needs_scratch) {
		uint32_t cx =
			CalcCroppedWidth(crop, bounds_crop, source_width);
		uint32_t cy =
			CalcCroppedHeight(crop, bounds_crop, source_height);
		if (cx == 0 || cy == 0)
			return;

		gs_texrender_reset(data->scratch_render);
		if (!gs_texrender_begin(data->scratch_render, cx, cy))
			return;

		struct vec4 clear_color;
		vec4_zero(&clear_color);
		gs_clear(GS_CLEAR_COLOR, &clear_color, 0.0f, 0);
		gs_ortho(0.0f, (float)source_width, 0.0f,
			 (float)source_height, -100.0f, 100.0f);

		float cx_scale = (float)source_width / (float)cx;
		float cy_scale = (float)source_height / (float)cy;
		gs_matrix_scale3f(cx_scale, cy_scale, 1.0f);
		gs_matrix_translate3f(
			-(float)(crop.left + bounds_crop.left),
			-(float)(crop.top + bounds_crop.top), 0.0f);

		const bool prev_srgb_src = gs_set_linear_srgb(true);
		obs_source_video_render(render_source);
		gs_set_linear_srgb(prev_srgb_src);

		gs_texrender_end(data->scratch_render);

		gs_texture_t *scratch_tex =
			gs_texrender_get_texture(data->scratch_render);
		if (!scratch_tex)
			return;

		const bool linear_srgb =
			(blend_method != OBS_BLEND_METHOD_SRGB_OFF);
		const bool prev_srgb = gs_set_linear_srgb(linear_srgb);

		gs_blend_state_push();
		gs_blend_function_separate(
			blend_mode_params[blend_type].src_color,
			blend_mode_params[blend_type].dst_color,
			blend_mode_params[blend_type].src_alpha,
			blend_mode_params[blend_type].dst_alpha);
		gs_blend_op(blend_mode_params[blend_type].op);

		gs_matrix_push();
		gs_matrix_mul(&draw_transform);

		gs_effect_t *effect = obs_get_base_effect(OBS_EFFECT_DEFAULT);
		gs_eparam_t *image =
			gs_effect_get_param_by_name(effect, "image");
		gs_effect_set_texture(image, scratch_tex);

		while (gs_effect_loop(effect, "Draw"))
			gs_draw_sprite(scratch_tex, 0, 0, 0);

		gs_matrix_pop();
		gs_blend_state_pop();
		gs_set_linear_srgb(prev_srgb);
	} else {
		const bool prev_srgb = gs_set_linear_srgb(true);

		gs_matrix_push();
		gs_matrix_mul(&draw_transform);

		obs_source_video_render(render_source);

		gs_matrix_pop();
		gs_set_linear_srgb(prev_srgb);
	}
}

// ---- Collecting the items below the layer ----

struct CollectBelowData {
	obs_source_t *stop_source;
	obs_sceneitem_t *stop_item;
	bool stopped;
	std::vector<OBSSceneItem> items;
};

static bool CollectBelowCallback(obs_scene_t *scene, obs_sceneitem_t *item,
				 void *data)
{
	UNUSED_PARAMETER(scene);
	auto *ctx = static_cast<CollectBelowData *>(data);

	if (item == ctx->stop_item ||
	    (ctx->stop_source &&
	     obs_sceneitem_get_source(item) == ctx->stop_source)) {
		ctx->stopped = true;
		return false;
	}

	ctx->items.emplace_back(item);
	return true;
}

static void CollectBelow(AdjustmentLayerData *d, obs_scene_t *scene,
			 obs_source_t *stop_source, obs_sceneitem_t *stop_item,
			 std::vector<OBSSceneItem> &items)
{
	if (!scene)
		return;

	CollectBelowData ctx = {stop_source, stop_item, false, {}};
	obs_scene_enum_items(scene, CollectBelowCallback, &ctx);
	if (!ctx.stopped)
		return; // Taken out of the scene since it was found.

	for (const OBSSceneItem &item : ctx.items) {
		if (PassesFilter(d, item))
			items.push_back(item);
	}
}

// Everything the layer applies to in one of its scenes, visible or not.
static void CollectTargets(AdjustmentLayerData *d, const LayerParent &parent,
			   std::vector<OBSSceneItem> &items)
{
	obs_scene_t *scene = obs_scene_from_source(parent.scene);
	if (!parent.group) {
		CollectBelow(d, scene, d->source, nullptr, items);
		return;
	}

	CollectBelow(d,
		     obs_group_from_source(
			     obs_sceneitem_get_source(parent.group)),
		     d->source, nullptr, items);
	if (!d->group_only)
		CollectBelow(d, scene, nullptr, parent.group, items);
}

// ---- Hide-originals tracking ----

static HiddenItem *FindHidden(AdjustmentLayerData *d, obs_sceneitem_t *item)
{
	for (HiddenItem &hidden : d->hidden_items) {
		if (hidden.item.Get() == item)
			return &hidden;
	}
	return nullptr;
}

// A hidden item no longer keeps its source running, so the layer does it
// instead. Without this a video stops and a browser or camera can shut down.
static void HoldActive(AdjustmentLayerData *d, HiddenItem &hidden)
{
	obs_source_t *source =
		obs_source_get_ref(obs_sceneitem_get_source(hidden.item));
	if (!source)
		return;
	if (!obs_source_add_active_child(d->source, source)) {
		obs_source_release(source); // It contains this layer.
		return;
	}

	hidden.held = source;
	std::lock_guard<std::mutex> lock(d->held_mutex);
	d->held_sources.push_back(source);
}

static void ReleaseHold(AdjustmentLayerData *d, HiddenItem &hidden)
{
	obs_source_t *source = hidden.held;
	if (!source)
		return;
	hidden.held = nullptr;

	{
		std::lock_guard<std::mutex> lock(d->held_mutex);
		auto it = std::find(d->held_sources.begin(),
				    d->held_sources.end(), source);
		if (it != d->held_sources.end())
			d->held_sources.erase(it);
	}
	obs_source_remove_active_child(d->source, source);
	obs_source_release(source);
}

// Take charge of an item this layer has hidden, or is about to hide.
static void TrackHidden(AdjustmentLayerData *d, obs_sceneitem_t *item)
{
	HiddenItem hidden;
	hidden.item = item;
	HoldActive(d, hidden);
	WriteMarker(d, item);
	d->hidden_items.push_back(std::move(hidden));
}

static void RestoreHidden(AdjustmentLayerData *d, HiddenItem &hidden)
{
	if (hidden.ours) {
		ShowItemSilently(hidden.item);
		ClearMarker(d, hidden.item);
	}
	ReleaseHold(d, hidden);
}

static void RestoreAllHiddenItems(AdjustmentLayerData *d)
{
	for (HiddenItem &hidden : d->hidden_items)
		RestoreHidden(d, hidden);
	d->hidden_items.clear();
}

// Catch up with what happened to the tracked items since the last frame.
static void SyncHiddenItems(AdjustmentLayerData *d)
{
	for (size_t i = 0; i < d->hidden_items.size();) {
		HiddenItem &hidden = d->hidden_items[i];
		bool forget = false;

		if (!obs_sceneitem_get_scene(hidden.item)) {
			// Deleted, or replaced by a copy (undo, ungroup).
			forget = true;
			d->rescan_ticks = RESCAN_TICKS;
		} else if (obs_sceneitem_visible(hidden.item)) {
			// Switched back on by the user: leave it alone.
			if (hidden.ours) {
				hidden.ours = false;
				ClearMarker(d, hidden.item);
				ReleaseHold(d, hidden);
			}
		} else if (!hidden.ours) {
			forget = true; // And now hidden by the user.
		}

		if (forget) {
			ReleaseHold(d, hidden);
			d->hidden_items.erase(d->hidden_items.begin() + i);
		} else {
			++i;
		}
	}
}

static bool HideTransitionActive(obs_sceneitem_t *item)
{
	obs_source_t *hide_tr = obs_sceneitem_get_transition(item, false);
	return hide_tr && TransitionIsActive(hide_tr);
}

// Hide the originals in every scene of this layer that is on screen, and put
// back any that no longer apply. While frozen nothing changes visibility.
static void ManageHiddenItems(AdjustmentLayerData *d,
			      const std::vector<LayerParent> &parents,
			      bool frozen)
{
	std::vector<OBSSceneItem> targets;
	for (const LayerParent &parent : parents)
		CollectTargets(d, parent, targets);

	// Items already hidden by this layer: saved while hidden, or copied
	// into Studio Mode's Program scene. Version 3.0 left no marker, so for
	// a layer it saved, the hidden items below it are taken as its own the
	// first time only.
	const bool legacy = !parents.empty() && d->adopt_legacy.exchange(false);
	for (const OBSSceneItem &item : targets) {
		if (obs_sceneitem_visible(item) || FindHidden(d, item))
			continue;
		if (TrustsMarker(d, item) ||
		    (legacy && !HideTransitionActive(item)))
			TrackHidden(d, item);
	}

	if (frozen)
		return;

	for (size_t i = 0; i < d->hidden_items.size();) {
		HiddenItem &hidden = d->hidden_items[i];
		bool wanted = false;
		for (const OBSSceneItem &item : targets) {
			if (item.Get() == hidden.item.Get()) {
				wanted = true;
				break;
			}
		}
		if (wanted) {
			++i;
			continue;
		}
		RestoreHidden(d, hidden);
		d->hidden_items.erase(d->hidden_items.begin() + i);
	}

	// Hide newly targeted items (silently, without triggering transitions)
	for (const OBSSceneItem &item : targets) {
		if (!obs_sceneitem_visible(item) || FindHidden(d, item))
			continue;
		TrackHidden(d, item);
		HideItemSilently(item);
	}
}

// Put back items that carry this layer's marker but are not being looked after:
// left over from a crash or a save, or just copied along with their scene.
static void RecoverMarkedItems(AdjustmentLayerData *d)
{
	auto gather = [](obs_scene_t *, obs_sceneitem_t *item, void *param) {
		static_cast<std::vector<OBSSceneItem> *>(param)->emplace_back(
			item);
		return true;
	};

	for (const LayerParent &parent : FindParents(d->source, false)) {
		if (obs_obj_is_private(parent.scene))
			continue;

		std::vector<OBSSceneItem> items;
		obs_scene_enum_items(obs_scene_from_source(parent.scene),
				     gather, &items);
		const size_t top_level = items.size();
		for (size_t i = 0; i < top_level; i++) {
			OBSSceneItem item = items[i];
			if (obs_sceneitem_is_group(item))
				obs_sceneitem_group_enum_items(item, gather,
							       &items);
		}

		for (const OBSSceneItem &item : items) {
			if (FindHidden(d, item))
				continue;
			if (!obs_sceneitem_visible(item)) {
				if (!TrustsMarker(d, item))
					continue;
				ShowItemSilently(item);
			}
			ClearMarker(d, item);
		}
	}
}

// Whether an invisible item was hidden by another adjustment layer that sits
// above this one. This layer still has to draw it then, or its own effect would
// be missing. One hidden by a layer further down is drawn by that layer.
static bool HiddenByLayerAbove(obs_sceneitem_t *item,
			       const std::vector<OBSSceneItem> &below)
{
	OBSDataAutoRelease priv = obs_sceneitem_get_private_settings(item);
	if (!obs_data_get_bool(priv, MARKER_HIDDEN))
		return false;

	const std::string owner = obs_data_get_string(priv, MARKER_OWNER);
	const size_t split = owner.find('/');
	if (split == std::string::npos ||
	    (owner.substr(split) != MarkerPlace(item) && !InPrivateScene(item)))
		return false;

	const std::string layer = owner.substr(0, split);
	for (const OBSSceneItem &other : below) {
		const char *uuid =
			obs_source_get_uuid(obs_sceneitem_get_source(other));
		if (uuid && layer == uuid)
			return false;
	}
	return true;
}

// Fill collected_items with what the layer draws this frame.
static void CollectVisibleItems(AdjustmentLayerData *d,
				const LayerParent &parent)
{
	std::vector<OBSSceneItem> targets;
	CollectTargets(d, parent, targets);

	for (const OBSSceneItem &item : targets) {
		// An item fading out on its own hide transition is still drawn,
		// so it does not pop.
		if (obs_sceneitem_visible(item) || HideTransitionActive(item) ||
		    FindHidden(d, item) || HiddenByLayerAbove(item, targets))
			d->collected_items.push_back(item);
	}
}

// ---- Z-order snap (include/exclude modes) ----
//
// In include/exclude mode the user's mental model is "filter only these
// sources at their z-position, leave everything else alone". The AL's natural
// rendering draws its full-canvas composite at the AL's own scene z-order,
// which means a full-canvas included source covers any "not included" source
// that sits above it. The fix is to move the AL itself to one slot above the
// lowest passing item every tick — that way the composite occupies the right
// z-band and items above the AL render on top, undisturbed.
//
// Several layers can share the same lowest item. They stack directly above it
// in whatever order they are in, or they would swap places forever.

struct SnapScanCtx {
	AdjustmentLayerData *d;
	int pos;
	int self_pos;
	int lowest_passing;
	bool gap; // Something other than a layer sits between the two
};

static bool SnapScanCallback(obs_scene_t *scene, obs_sceneitem_t *item,
			     void *param)
{
	UNUSED_PARAMETER(scene);
	auto *c = static_cast<SnapScanCtx *>(param);
	obs_source_t *source = obs_sceneitem_get_source(item);
	const char *id = obs_source_get_id(source);
	const bool is_layer = id && strcmp(id, SOURCE_ID) == 0;

	if (source == c->d->source) {
		c->self_pos = c->pos;
	} else if (c->lowest_passing == -1) {
		// Another layer only counts when the user listed it by name.
		if ((!is_layer ||
		     c->d->filter_mode == FILTER_MODE_INCLUDE_LIST) &&
		    PassesFilter(c->d, item))
			c->lowest_passing = c->pos;
	} else if (c->self_pos == -1 && !is_layer) {
		c->gap = true;
	}
	c->pos++;
	return true;
}

static bool FindSelfCallback(obs_scene_t *, obs_sceneitem_t *item, void *param)
{
	auto *search = static_cast<ParentSearchData *>(param);
	if (obs_sceneitem_get_source(item) != search->target_source)
		return true;
	search->group = item;
	return false;
}

static void MaybeSnapZOrder(AdjustmentLayerData *d, const LayerParent &parent)
{
	if (!d->auto_snap_zorder)
		return;
	if (d->filter_mode == FILTER_MODE_ALL_BELOW)
		return;

	// Decide which scene we're in (group's inner scene if the AL sits in
	// a group, otherwise the parent scene).
	obs_scene_t *scene =
		parent.group ? obs_group_from_source(
				       obs_sceneitem_get_source(parent.group))
			     : obs_scene_from_source(parent.scene);
	if (!scene)
		return;

	SnapScanCtx ctx = {d, 0, -1, -1, false};
	obs_scene_enum_items(scene, SnapScanCallback, &ctx);

	if (ctx.lowest_passing < 0 || ctx.self_pos < 0)
		return; // Nothing to snap to, or the AL is not in this scene.

	if (ctx.self_pos > ctx.lowest_passing && !ctx.gap)
		return; // Already where we want to be.

	// Target: one slot above the lowest passing item. set_order_position
	// removes-and-reinserts, so we account for the AL's own current
	// position when computing the target index.
	int target = ctx.lowest_passing + 1;
	if (ctx.self_pos < ctx.lowest_passing)
		target = ctx.lowest_passing; // AL was below the passing item; account for the shift on removal.

	ParentSearchData self = {d->source, false, OBSSceneItem()};
	obs_scene_enum_items(scene, FindSelfCallback, &self);
	if (self.group)
		obs_sceneitem_set_order_position(self.group, target);
}

// ---- OBS Source Callbacks ----

static const char *GetName(void *type_data)
{
	UNUSED_PARAMETER(type_data);
	return obs_module_text("AdjustmentLayer.Name");
}

// A duplicated scene copies the markers of its hidden items, so new scenes and
// groups are looked over shortly after they appear.
static void SourceCreated(void *data, calldata_t *cd)
{
	auto *source = static_cast<obs_source_t *>(calldata_ptr(cd, "source"));
	if (source && obs_source_get_type(source) == OBS_SOURCE_TYPE_SCENE)
		static_cast<AdjustmentLayerData *>(data)->rescan_requested =
			true;
}

static void *Create(obs_data_t *settings, obs_source_t *source)
{
	auto *data = new AdjustmentLayerData();
	data->source = source;
	data->canvas_width = 0;
	data->canvas_height = 0;
	data->opacity = 100;
	data->group_only = true;
	data->hide_originals = false;
	data->filter_mode = FILTER_MODE_ALL_BELOW;
	data->auto_snap_zorder = true;
	data->settings_dirty = false;
	data->collected_items.reserve(16);

	// Studio Mode can put a private copy of the layer on Program. The copy
	// goes by the original's id, which the copied markers carry.
	const char *uuid = obs_source_get_uuid(source);
	data->previous_layer = obs_data_get_string(settings, "layer_uuid");
	if (obs_obj_is_private(source) && !data->previous_layer.empty())
		data->marker_layer = data->previous_layer;
	else
		data->marker_layer = uuid ? uuid : "";
	obs_data_set_string(settings, "layer_uuid",
			    data->marker_layer.c_str());

	pthread_mutex_init_value(&data->settings_mutex);
	pthread_mutex_init(&data->settings_mutex, NULL);

	obs_enter_graphics();
	data->composite_render = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	data->scratch_render = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	data->opacity_effect = gs_effect_create(OPACITY_EFFECT_STR,
						"adjustment_layer_opacity",
						NULL);
	obs_leave_graphics();

	Update(data, settings);

	signal_handler_t *signals = obs_get_signal_handler();
	signal_handler_connect(signals, "source_create", SourceCreated, data);
	signal_handler_connect(signals, "source_create_canvas", SourceCreated,
			       data);
	return data;
}

static void Destroy(void *data)
{
	auto *d = static_cast<AdjustmentLayerData *>(data);

	signal_handler_t *signals = obs_get_signal_handler();
	signal_handler_disconnect(signals, "source_create", SourceCreated, d);
	signal_handler_disconnect(signals, "source_create_canvas",
				  SourceCreated, d);

	d->collected_items.clear();
	SyncHiddenItems(d);
	RestoreAllHiddenItems(d);

	obs_enter_graphics();
	gs_texrender_destroy(d->composite_render);
	gs_texrender_destroy(d->scratch_render);
	gs_effect_destroy(d->opacity_effect);
	obs_leave_graphics();

	pthread_mutex_destroy(&d->settings_mutex);
	delete d;
}

// Only called for a layer that came from saved data, never for a new one.
static void Load(void *data, obs_data_t *settings)
{
	auto *d = static_cast<AdjustmentLayerData *>(data);
	if (d->hide_originals &&
	    !obs_data_get_bool(settings, "hide_originals_marked"))
		d->adopt_legacy = true;
	d->loaded = true;
	d->rescan_requested = true;
}

static void Save(void *data, obs_data_t *settings)
{
	auto *d = static_cast<AdjustmentLayerData *>(data);
	obs_data_set_string(settings, "layer_uuid", d->marker_layer.c_str());
	// From here on hidden items carry markers. Left unset while the items
	// of an older version still have to be claimed.
	if (!d->adopt_legacy)
		obs_data_set_bool(settings, "hide_originals_marked", true);
}

static void EnumActiveSources(void *data, obs_source_enum_proc_t enum_callback,
			      void *param)
{
	auto *d = static_cast<AdjustmentLayerData *>(data);
	std::vector<OBSSource> held;
	{
		std::lock_guard<std::mutex> lock(d->held_mutex);
		held.assign(d->held_sources.begin(), d->held_sources.end());
	}
	for (const OBSSource &source : held) {
		if (source)
			enum_callback(d->source, source, param);
	}
}

static uint32_t GetWidth(void *data)
{
	auto *d = static_cast<AdjustmentLayerData *>(data);
	return d->canvas_width;
}

static uint32_t GetHeight(void *data)
{
	auto *d = static_cast<AdjustmentLayerData *>(data);
	return d->canvas_height;
}

static void VideoTick(void *data, float seconds)
{
	auto *d = static_cast<AdjustmentLayerData *>(data);

	d->collected_items.clear();
	SyncHiddenItems(d);

	if (d->rescan_requested.exchange(false))
		d->rescan_ticks = RESCAN_TICKS;

	// Visibility mutations are global scene state and will pop
	// mid-transition, so freeze them while the program transition is
	// animating.
	const bool transition_active = IsProgramTransitionActive();

	// Skip all work when the source isn't visible in any output
	if (!obs_source_showing(d->source)) {
		// Version 3.0 only left items hidden in the scene that was on
		// screen when it saved. If this layer's scene is not on screen
		// once OBS has loaded, whatever is hidden there was hidden by
		// the user.
		if (d->adopt_legacy && !GetProgramScenes().empty()) {
			d->adopt_legacy_wait += seconds;
			if (d->adopt_legacy_wait > 5.0f)
				d->adopt_legacy = false;
		}

		// Restore any items we hid before going idle, but not during
		// a program transition - the outgoing scene is still being
		// rendered and mutating visibility would pop originals back on
		// mid-fade.
		if (!transition_active) {
			RestoreAllHiddenItems(d);
			if (d->rescan_ticks > 0) {
				RecoverMarkedItems(d);
				d->rescan_ticks--;
			}
		}
		return;
	}

	// Reset texrenders for this frame
	gs_texrender_reset(d->composite_render);
	gs_texrender_reset(d->scratch_render);

	// Sync filter sources from UI thread (lock-protected swap)
	pthread_mutex_lock(&d->settings_mutex);
	if (d->settings_dirty) {
		std::swap(d->render_filter_sources, d->filter_sources);
		d->settings_dirty = false;
	}
	pthread_mutex_unlock(&d->settings_mutex);

	const std::vector<LayerParent> showing = FindParents(d->source, true);

	if (d->hide_originals)
		ManageHiddenItems(d, showing, transition_active);
	else if (!transition_active)
		RestoreAllHiddenItems(d);

	if (d->rescan_ticks > 0 && !transition_active) {
		RecoverMarkedItems(d);
		d->rescan_ticks--;
	}

	// Snap z-position so include/exclude rendering happens at the
	// correct depth. Skipped during program transitions for the same
	// reason hide-originals is — mutating the source list mid-fade pops
	// items around visually.
	if (!transition_active) {
		for (const LayerParent &parent : showing)
			MaybeSnapZOrder(d, parent);
	}

	// Draw what is below the layer in the scene on Program, else in the
	// one being previewed. On its own (a filter window, a source
	// projector) it shows the first scene that has it.
	if (!showing.empty()) {
		CollectVisibleItems(d, showing.front());
		StreamUP::CanvasLookup::GetCanvasSize(showing.front().scene,
						      d->canvas_width,
						      d->canvas_height);
	} else {
		const std::vector<LayerParent> all =
			FindParents(d->source, false);
		if (!all.empty()) {
			CollectVisibleItems(d, all.front());
			StreamUP::CanvasLookup::GetCanvasSize(
				all.front().scene, d->canvas_width,
				d->canvas_height);
		}
	}
}

static void VideoRender(void *data, gs_effect_t *effect)
{
	UNUSED_PARAMETER(effect);
	auto *d = static_cast<AdjustmentLayerData *>(data);

	if (d->canvas_width == 0 || d->canvas_height == 0)
		return;
	if (d->opacity == 0)
		return;
	// Use canvas dimensions for rendering (even when in a group, filters
	// apply at canvas resolution)
	uint32_t render_width = d->canvas_width;
	uint32_t render_height = d->canvas_height;

	// Collected in VideoTick, which also keeps the items alive until the
	// next one.
	auto &items = d->collected_items;
	if (items.empty())
		return;

	// Begin composite render
	gs_texrender_reset(d->composite_render);
	if (!gs_texrender_begin(d->composite_render, render_width,
				render_height))
		return;

	struct vec4 clear_color;
	vec4_zero(&clear_color);
	gs_clear(GS_CLEAR_COLOR, &clear_color, 0.0f, 0);
	gs_ortho(0.0f, (float)render_width, 0.0f, (float)render_height,
		 -100.0f, 100.0f);

	// Render each collected item
	gs_blend_state_push();
	gs_reset_blend_state();

	for (const OBSSceneItem &render_item : items) {
		RenderSceneItem(d, render_item);
	}

	gs_blend_state_pop();
	gs_texrender_end(d->composite_render);

	// Get the composited texture
	gs_texture_t *tex = gs_texrender_get_texture(d->composite_render);
	if (!tex)
		return;

	// Draw output with opacity using custom effect
	// The composite texture is premultiplied alpha, so we scale ALL 4
	// channels by opacity to maintain correct premultiplied blending.
	gs_effect_t *draw_effect = d->opacity_effect;
	if (!draw_effect)
		draw_effect = obs_get_base_effect(OBS_EFFECT_DEFAULT);

	gs_eparam_t *image_param =
		gs_effect_get_param_by_name(draw_effect, "image");
	gs_effect_set_texture(image_param, tex);

	float alpha = (float)d->opacity / 100.0f;
	gs_eparam_t *color_param =
		gs_effect_get_param_by_name(draw_effect, "color");
	if (color_param) {
		struct vec4 color_val;
		vec4_set(&color_val, alpha, alpha, alpha, alpha);
		gs_effect_set_vec4(color_param, &color_val);
	}

	const bool prev_srgb = gs_set_linear_srgb(true);

	gs_blend_state_push();
	// Premultiplied alpha blend onto scene
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);

	while (gs_effect_loop(draw_effect, "Draw"))
		gs_draw_sprite(tex, 0, render_width, render_height);

	gs_blend_state_pop();
	gs_set_linear_srgb(prev_srgb);
}

// ---- Populate picker with sources from the current scene only ----
struct PickerCallbackData {
	obs_property_t *list;
	obs_source_t *self;
};

static bool AddPickerCallback(obs_scene_t *scene, obs_sceneitem_t *item,
			      void *data)
{
	UNUSED_PARAMETER(scene);
	auto *ctx = static_cast<PickerCallbackData *>(data);

	obs_source_t *source = obs_sceneitem_get_source(item);
	if (source && source != ctx->self) {
		const char *name = obs_source_get_name(source);
		if (name && *name) {
			size_t count =
				obs_property_list_item_count(ctx->list);
			bool exists = false;
			for (size_t i = 0; i < count; i++) {
				const char *val =
					obs_property_list_item_string(ctx->list,
								      i);
				if (val && strcmp(val, name) == 0) {
					exists = true;
					break;
				}
			}
			if (!exists)
				obs_property_list_add_string(ctx->list, name,
							     name);
		}

		if (obs_sceneitem_is_group(item))
			obs_sceneitem_group_enum_items(
				item, AddPickerCallback, data);
	}
	return true;
}

// ---- Source picker modified callback ----
static bool SourcePickerChanged(obs_properties_t *props, obs_property_t *prop,
				obs_data_t *settings)
{
	UNUSED_PARAMETER(props);
	UNUSED_PARAMETER(prop);

	const char *selected =
		obs_data_get_string(settings, "source_picker");
	if (!selected || !*selected)
		return false;

	// Get or create the filter sources array
	obs_data_array_t *array =
		obs_data_get_array(settings, "filter_sources");
	if (!array)
		array = obs_data_array_create();

	// Check for duplicates
	bool exists = false;
	size_t count = obs_data_array_count(array);
	for (size_t i = 0; i < count; i++) {
		obs_data_t *item = obs_data_array_item(array, i);
		const char *val = obs_data_get_string(item, "value");
		if (val && strcmp(val, selected) == 0)
			exists = true;
		obs_data_release(item);
		if (exists)
			break;
	}

	if (!exists) {
		obs_data_t *new_item = obs_data_create();
		obs_data_set_string(new_item, "value", selected);
		obs_data_array_push_back(array, new_item);
		obs_data_release(new_item);
		obs_data_set_array(settings, "filter_sources", array);
	}

	obs_data_array_release(array);

	// Reset picker back to placeholder
	obs_data_set_string(settings, "source_picker", "");
	return true;
}

// ---- Property visibility callbacks ----
static bool FilterModeChanged(obs_properties_t *props, obs_property_t *prop,
			      obs_data_t *settings)
{
	UNUSED_PARAMETER(prop);
	int mode = (int)obs_data_get_int(settings, "filter_mode");
	bool show = (mode != FILTER_MODE_ALL_BELOW);

	obs_property_set_visible(obs_properties_get(props, "source_picker"),
				 show);
	obs_property_set_visible(
		obs_properties_get(props, "filter_sources"), show);
	obs_property_set_visible(
		obs_properties_get(props, "auto_snap_zorder"), show);
	return true;
}

static obs_properties_t *GetProperties(void *data)
{
	auto *d = static_cast<AdjustmentLayerData *>(data);
	obs_properties_t *props = obs_properties_create();

	// ---- Header description ----
	obs_properties_add_text(
		props, "info_header",
		obs_module_text("AdjustmentLayer.Info.Header"),
		OBS_TEXT_INFO);

	// ---- Effect properties ----
	obs_property_t *opacity = obs_properties_add_int_slider(
		props, "opacity",
		obs_module_text("AdjustmentLayer.Property.Opacity"), 0, 100,
		1);
	obs_property_set_long_description(
		opacity, obs_module_text("AdjustmentLayer.Tooltip.Opacity"));

	obs_property_t *grp = obs_properties_add_bool(
		props, "group_only",
		obs_module_text("AdjustmentLayer.Property.GroupOnly"));
	obs_property_set_long_description(
		grp, obs_module_text("AdjustmentLayer.Tooltip.GroupOnly"));

	obs_property_t *hide_orig = obs_properties_add_bool(
		props, "hide_originals",
		obs_module_text("AdjustmentLayer.Property.HideOriginals"));
	obs_property_set_long_description(
		hide_orig,
		obs_module_text("AdjustmentLayer.Tooltip.HideOriginals"));

	// ---- Source filter properties ----
	obs_property_t *mode_prop = obs_properties_add_list(
		props, "filter_mode",
		obs_module_text("AdjustmentLayer.Property.FilterMode"),
		OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_set_long_description(
		mode_prop,
		obs_module_text("AdjustmentLayer.Tooltip.FilterMode"));

	obs_property_list_add_int(
		mode_prop,
		obs_module_text("AdjustmentLayer.Property.FilterMode.AllBelow"),
		FILTER_MODE_ALL_BELOW);
	obs_property_list_add_int(
		mode_prop,
		obs_module_text(
			"AdjustmentLayer.Property.FilterMode.IncludeList"),
		FILTER_MODE_INCLUDE_LIST);
	obs_property_list_add_int(
		mode_prop,
		obs_module_text(
			"AdjustmentLayer.Property.FilterMode.ExcludeList"),
		FILTER_MODE_EXCLUDE_LIST);

	obs_property_set_modified_callback(mode_prop, FilterModeChanged);

	// Source Picker (select to add)
	obs_property_t *picker = obs_properties_add_list(
		props, "source_picker",
		obs_module_text("AdjustmentLayer.Property.SourcePicker"),
		OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	obs_property_set_long_description(
		picker,
		obs_module_text("AdjustmentLayer.Tooltip.SourcePicker"));

	obs_property_list_add_string(
		picker,
		obs_module_text(
			"AdjustmentLayer.Property.SourcePicker.Select"),
		"");

	// Populate dropdown with sources from the current scene only
	if (d) {
		const std::vector<LayerParent> parents =
			FindParents(d->source, false);
		if (!parents.empty()) {
			PickerCallbackData pctx = {picker, d->source};
			obs_scene_enum_items(
				obs_scene_from_source(parents.front().scene),
				AddPickerCallback, &pctx);
		}
	}

	obs_property_set_modified_callback(picker, SourcePickerChanged);

	// Source list (editable list reads directly from settings)
	obs_property_t *filter_list = obs_properties_add_editable_list(
		props, "filter_sources",
		obs_module_text("AdjustmentLayer.Property.FilterSources"),
		OBS_EDITABLE_LIST_TYPE_STRINGS, NULL, NULL);
	obs_property_set_long_description(
		filter_list,
		obs_module_text("AdjustmentLayer.Tooltip.FilterSources"));

	// Auto z-order snap toggle. Only meaningful in include/exclude mode —
	// in "All Sources Below" mode the AL's z-position already matches the
	// user's intent (filter everything below where I am).
	obs_property_t *snap_prop = obs_properties_add_bool(
		props, "auto_snap_zorder",
		obs_module_text("AdjustmentLayer.Property.AutoSnapZ"));
	obs_property_set_long_description(
		snap_prop,
		obs_module_text("AdjustmentLayer.Tooltip.AutoSnapZ"));

	// Set initial visibility (hidden for "All Sources" mode)
	if (d) {
		bool show = (d->filter_mode != FILTER_MODE_ALL_BELOW);
		obs_property_set_visible(picker, show);
		obs_property_set_visible(filter_list, show);
		obs_property_set_visible(snap_prop, show);
	}

	// ---- Footer ----
	std::string footer =
		std::string("<br><b>Adjustment Layer</b>"
			    " &middot; <a href='https://streamup.tips'>StreamUP</a> v") +
		PROJECT_VERSION +
		"<br><br><a href='https://streamup.tips/premium'>"
		"StreamUP Premium</a>";
	obs_properties_add_text(props, "info_footer", footer.c_str(),
				OBS_TEXT_INFO);

	return props;
}

static void GetDefaults(obs_data_t *settings)
{
	obs_data_set_default_int(settings, "opacity", 100);
	obs_data_set_default_bool(settings, "group_only", true);
	obs_data_set_default_bool(settings, "hide_originals", false);
	obs_data_set_default_int(settings, "filter_mode",
				 FILTER_MODE_ALL_BELOW);
	// On by default: in include/exclude mode the user's mental model is
	// "filter these specific sources at their position". Without auto-snap
	// the composite ends up drawn at the AL's own z-position, covering
	// non-included sources above the included ones.
	obs_data_set_default_bool(settings, "auto_snap_zorder", true);
}

static void Update(void *data, obs_data_t *settings)
{
	auto *d = static_cast<AdjustmentLayerData *>(data);
	d->opacity = (int)obs_data_get_int(settings, "opacity");
	d->group_only = obs_data_get_bool(settings, "group_only");
	d->hide_originals = obs_data_get_bool(settings, "hide_originals");
	if (!d->hide_originals)
		d->adopt_legacy = false;
	d->filter_mode = (int)obs_data_get_int(settings, "filter_mode");
	d->auto_snap_zorder = obs_data_get_bool(settings, "auto_snap_zorder");

	// Parse the source list into filter_sources (mutex-protected
	// to prevent data race with render thread reading via swap)
	pthread_mutex_lock(&d->settings_mutex);
	d->filter_sources.clear();
	obs_data_array_t *array =
		obs_data_get_array(settings, "filter_sources");
	if (array) {
		size_t count = obs_data_array_count(array);
		for (size_t i = 0; i < count; i++) {
			obs_data_t *item = obs_data_array_item(array, i);
			const char *val =
				obs_data_get_string(item, "value");
			if (val && *val)
				d->filter_sources.push_back(val);
			obs_data_release(item);
		}
		obs_data_array_release(array);
	}
	d->settings_dirty = true;
	pthread_mutex_unlock(&d->settings_mutex);
}

// ---- Registration ----

static const char *GetDarkIcon(void *)
{
	return obs_module_file("icons/adjustment-dark.svg");
}
static const char *GetLightIcon(void *)
{
	return obs_module_file("icons/adjustment-light.svg");
}

void Register()
{
	SourceIcon::Info info = {};
	info.id = SOURCE_ID;
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW;
	info.get_name = GetName;
	info.create = Create;
	info.destroy = Destroy;
	info.load = Load;
	info.save = Save;
	info.enum_active_sources = EnumActiveSources;
	info.get_width = GetWidth;
	info.get_height = GetHeight;
	info.video_tick = VideoTick;
	info.video_render = VideoRender;
	info.get_properties = GetProperties;
	info.get_defaults = GetDefaults;
	info.update = Update;

	SourceIcon::Register(info, GetDarkIcon, GetLightIcon, OBS_ICON_TYPE_COLOR);

	blog(LOG_INFO, "[StreamUP] Adjustment Layer source registered");
}

} // namespace AdjustmentLayer
} // namespace StreamUP
