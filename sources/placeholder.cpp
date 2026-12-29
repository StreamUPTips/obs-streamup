#include "placeholder.hpp"
#include "source-icon.hpp"
#include "version.h"
#include "../ui/source-picker.hpp"
#include <streamup/monitoring-compat.hpp>

#include <obs.h>
#include <obs.hpp>
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/platform.h>
#include <graphics/vec4.h>

#include <QApplication>
#include <QDialog>
#include <QPointer>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <iterator>
#include <map>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

// How it works
//
// The holder keeps its own settings under "ph_" names. Everything else at the
// top level of its settings belongs to whatever it is showing, so that source's
// normal settings can sit in the same properties window. "ph_loaded" says which
// type those settings belong to; when "ph_show" changes, they are put away in
// "ph_kept" and the new type's are brought back, so swapping back loses nothing.
//
// OBS gives no way to lock a source's settings, and obs-websocket writes to them
// from its own threads. So the holder works from its own copy (the model), and
// only writes back when OBS saves or the properties window opens. Sync() keeps
// the model and what is on show up to date, on the UI thread.

#define SOURCE_ID "streamup_placeholder"
#define TAP_ID "streamup_placeholder_sound"

namespace StreamUP {
namespace Placeholder {

static constexpr const char *S_SHOW = "ph_show";
static constexpr const char *S_LOADED = "ph_loaded";
static constexpr const char *S_KEPT = "ph_kept";
static constexpr const char *S_EXISTING = "ph_existing";
static constexpr const char *S_WIDTH = "ph_width";
static constexpr const char *S_HEIGHT = "ph_height";
static constexpr const char *S_FIT = "ph_fit";
static constexpr const char *S_SOUND = "ph_sound";
static constexpr const char *S_LABEL = "ph_label";

static constexpr const char *SHOW_EXISTING = "existing";

static constexpr uint64_t POLL_NS = 250000000ULL;    // slow checks: 4 a second
static constexpr uint64_t QUIET_NS = 30000000ULL;    // let a burst of requests finish
static constexpr uint64_t LATE_NS = 2000000000ULL;    // past this OBS times sound by the picture (MAX_TS_VAR)
static constexpr uint64_t LATE_OVER_NS = 1500000000ULL;
static constexpr uint64_t QUIET_MAX_NS = 200000000ULL;
static constexpr uint64_t SETTLE_NS = 700000000ULL;  // wait for typing to stop

enum class Fit { Auto, Inside, Fill, Stretch };

// What is being shown. A new source belongs to the holder and is kept alive by
// it. One that is already in OBS is only watched: holding on to it would keep
// it alive through a scene collection change.
struct Child {
	OBSSource own;
	OBSWeakSource existing;
	OBSSource tap; // sits in front of a scene or video, to pick up its mixed sound
	bool audio = false;
	bool mixes = false; // a scene: no sound of its own, only a mix
	bool text = false;

	OBSSource get() const
	{
		OBSSource s;
		if (own) {
			s = own;
		} else if (existing) {
			OBSSourceAutoRelease strong = obs_weak_source_get_source(existing);
			if (strong && !obs_source_removed(strong))
				s = strong.Get();
		}
		return s;
	}
	bool any() const { return own || existing; }
};

struct Holder {
	obs_source_t *source = nullptr;
	OBSWeakSourceAutoRelease weak;

	std::mutex mutex; // guards child and label
	Child child;
	OBSSource label;

	std::atomic<uint32_t> width{1920};
	std::atomic<uint32_t> height{1080};
	std::atomic<Fit> fit{Fit::Auto};
	std::atomic<bool> sound{true};
	std::atomic<bool> playedElsewhere{false}; // so it stays silent here
	std::atomic<bool> hideLabel{false};
	std::atomic<bool> seen{false}; // the child has had a picture at least once
	std::atomic<bool> syncQueued{false};
	std::atomic<bool> waiting{false}; // an existing source we cannot find yet
	std::atomic<bool> settle{false};
	std::atomic<uint64_t> applyAt{0};
	std::atomic<bool> applyNow{false};
	std::atomic<uint64_t> changedAt{0};
	std::atomic<uint64_t> changedFirst{0};

	std::recursive_mutex modelMutex; // guards everything down to problem
	OBSDataAutoRelease model;
	std::string live;       // the real settings when last read or written
	std::string untidy;     // the real settings before they were last tidied...
	std::string untidyIs;   // ...and the model they stood for, for Cancel
	std::string defaultsOf; // whose defaults are in the real settings
	std::string key;
	std::string applied; // what the shown source was last given
	std::map<std::string, std::string> childSeen; // its own settings when last looked at
	std::string labelText;
	std::string problem; // why nothing is showing, if something should be

	// graphics thread only
	uint64_t nextPoll = 0;
	bool audioActive = true;
	gs_texrender_t *render = nullptr;

	std::atomic<bool> canTap{false};
	std::atomic<bool> late{false}; // the sound comes from the tap for now

	std::mutex soundMutex; // sound can come from the shown source or from the tap
	std::vector<float> scaled[MAX_AV_PLANES];
};

struct Tap {
	obs_source_t *source = nullptr;
	OBSWeakSourceAutoRelease scene;
	Holder *holder = nullptr;
	bool mixes = false;
	bool own = false;
};

static const char *T(const char *key)
{
	return obs_module_text(key);
}

static std::string Fill(std::string text, const std::string &value)
{
	const size_t at = text.find("%1");
	if (at != std::string::npos)
		text.replace(at, 2, value);
	return text;
}

static bool Mine(const char *name)
{
	return strncmp(name, "ph_", 3) == 0;
}

static bool HasPrefix(const char *text, const char *prefix)
{
	return text && strncmp(text, prefix, strlen(prefix)) == 0;
}

// ---- Settings ----

static std::vector<std::string> ChildKeys(obs_data_t *settings)
{
	std::vector<std::string> keys;
	for (obs_data_item_t *item = obs_data_first(settings); item; obs_data_item_next(&item)) {
		const char *name = obs_data_item_get_name(item);
		if (!Mine(name))
			keys.emplace_back(name);
	}
	return keys;
}

// The shown source's settings on their own, without the holder's.
static OBSDataAutoRelease ChildSettings(obs_data_t *settings)
{
	OBSDataAutoRelease out = obs_data_create();
	obs_data_apply(out, settings);
	std::vector<std::string> mine;
	for (obs_data_item_t *item = obs_data_first(out); item; obs_data_item_next(&item)) {
		const char *name = obs_data_item_get_name(item);
		if (Mine(name))
			mine.emplace_back(name);
	}
	for (const std::string &name : mine)
		obs_data_erase(out, name.c_str());
	return out;
}

static std::string Json(obs_data_t *data)
{
	const char *json = obs_data_get_json(data);
	return json ? json : "";
}

static void SetItem(obs_data_t *to, obs_data_item_t *item, bool asDefault)
{
	const char *name = obs_data_item_get_name(item);
	switch (obs_data_item_gettype(item)) {
	case OBS_DATA_STRING:
		(asDefault ? obs_data_set_default_string : obs_data_set_string)(to, name,
										obs_data_item_get_string(item));
		break;
	case OBS_DATA_NUMBER:
		if (obs_data_item_numtype(item) == OBS_DATA_NUM_INT)
			(asDefault ? obs_data_set_default_int : obs_data_set_int)(to, name, obs_data_item_get_int(item));
		else
			(asDefault ? obs_data_set_default_double : obs_data_set_double)(to, name,
											obs_data_item_get_double(item));
		break;
	case OBS_DATA_BOOLEAN:
		(asDefault ? obs_data_set_default_bool : obs_data_set_bool)(to, name, obs_data_item_get_bool(item));
		break;
	case OBS_DATA_OBJECT: {
		OBSDataAutoRelease obj = obs_data_item_get_obj(item);
		(asDefault ? obs_data_set_default_obj : obs_data_set_obj)(to, name, obj);
		break;
	}
	case OBS_DATA_ARRAY: {
		OBSDataArrayAutoRelease array = obs_data_item_get_array(item);
		(asDefault ? obs_data_set_default_array : obs_data_set_array)(to, name, array);
		break;
	}
	default:
		break;
	}
}

// The properties window reads defaults from the holder's settings, so the
// shown type's defaults have to be there too.
static void AddDefaults(obs_data_t *settings, const char *id)
{
	OBSDataAutoRelease raw = obs_get_source_defaults(id);
	if (!raw)
		return;
	OBSDataAutoRelease defs = obs_data_get_defaults(raw);
	for (obs_data_item_t *item = obs_data_first(defs); item; obs_data_item_next(&item)) {
		if (!Mine(obs_data_item_get_name(item)))
			SetItem(settings, item, true);
	}
}

// Every value on its own, to see which ones changed.
static std::map<std::string, std::string> Values(obs_data_t *data)
{
	std::map<std::string, std::string> values;
	for (obs_data_item_t *item = obs_data_first(data); item; obs_data_item_next(&item)) {
		OBSDataAutoRelease one = obs_data_create();
		SetItem(one, item, false);
		values[obs_data_item_get_name(item)] = Json(one);
	}
	return values;
}

static bool IsNewType(const std::string &show)
{
	return !show.empty() && show != SHOW_EXISTING;
}

static void SwapSettings(obs_data_t *model)
{
	const std::string from = obs_data_get_string(model, S_LOADED);
	const std::string to = obs_data_get_string(model, S_SHOW);
	OBSDataAutoRelease kept = obs_data_get_obj(model, S_KEPT);
	if (!kept)
		kept = obs_data_create();

	// With nothing in there before, settings that are already here came
	// with the request to show something, so they win.
	OBSDataAutoRelease current = ChildSettings(model);
	if (IsNewType(from))
		obs_data_set_obj(kept, from.c_str(), current);
	for (const std::string &name : ChildKeys(model))
		obs_data_erase(model, name.c_str());
	if (IsNewType(to)) {
		OBSDataAutoRelease back = obs_data_get_obj(kept, to.c_str());
		if (back)
			obs_data_apply(model, back);
		if (!IsNewType(from))
			obs_data_apply(model, current);
		obs_data_erase(kept, to.c_str());
	}
	obs_data_set_obj(model, S_KEPT, kept);
	obs_data_set_string(model, S_LOADED, to.c_str());
}

static void GetDefaults(obs_data_t *settings)
{
	obs_data_set_default_string(settings, S_SHOW, "");
	obs_data_set_default_int(settings, S_WIDTH, 1920);
	obs_data_set_default_int(settings, S_HEIGHT, 1080);
	obs_data_set_default_string(settings, S_FIT, "auto");
	obs_data_set_default_bool(settings, S_SOUND, true);
	obs_data_set_default_string(settings, S_LABEL, T("Placeholder.Label.Default"));
}

static OBSDataAutoRelease Copy(obs_data_t *settings)
{
	OBSDataAutoRelease copy = obs_data_create();
	obs_data_apply(copy, settings);
	obs_data_erase(copy, "undo_uuid"); // OBS's own marker
	return copy;
}

// Brings changes to the real settings into the model.
static void ReadLive(Holder *h, obs_data_t *settings)
{
	OBSDataAutoRelease now = Copy(settings);
	const std::string json = Json(now);
	if (h->model && json == h->live)
		return;

	std::map<std::string, std::string> values = Values(now), before;
	bool whole = !h->model;
	if (!whole) {
		OBSDataAutoRelease last = obs_data_create_from_json(h->live.c_str());
		before = Values(last);
		whole = values[S_LOADED] != before[S_LOADED] || values[S_KEPT] != before[S_KEPT];
		for (const auto &value : before)
			whole = whole || !values.count(value.first);
	}
	if (whole) {
		// New, or put back by Undo, Cancel or Defaults.
		if (json == h->untidy)
			now = obs_data_create_from_json(h->untidyIs.c_str());
		h->model = std::move(now);
		GetDefaults(h->model);
	} else {
		// One request can say what to show and give its settings too
		// ("show a video, this one"), so swap first, then add them.
		OBSDataAutoRelease theirs = obs_data_create();
		for (obs_data_item_t *item = obs_data_first(now); item; obs_data_item_next(&item)) {
			const char *name = obs_data_item_get_name(item);
			const auto old = before.find(name);
			if (old == before.end() || old->second != values[name])
				SetItem(Mine(name) ? h->model.Get() : theirs.Get(), item, false);
		}
		if (strcmp(obs_data_get_string(h->model, S_SHOW), obs_data_get_string(h->model, S_LOADED)) != 0)
			SwapSettings(h->model);
		obs_data_apply(h->model, theirs);
	}
	if (strcmp(obs_data_get_string(h->model, S_SHOW), obs_data_get_string(h->model, S_LOADED)) != 0)
		SwapSettings(h->model);
	h->live = json;
}

static std::map<std::string, std::string> UserValues(const std::string &json)
{
	OBSDataAutoRelease data = obs_data_create_from_json(json.c_str());
	return Values(data);
}

// A shown source can change its own settings: ProText and StreamUP Chat have
// their own editor windows, and a camera remembers its last device. Brings
// those changes into the model, so the next change from here keeps them. Run it
// before ReadLive(), so a newer change to the same setting wins. Returns what
// changed, or nothing.
static OBSDataAutoRelease TakeBack(Holder *h)
{
	OBSSource child;
	{
		std::lock_guard<std::mutex> lock(h->mutex);
		child = h->child.own;
	}
	if (!child || !h->model)
		return nullptr;
	OBSDataAutoRelease theirs = obs_source_get_settings(child);
	OBSDataAutoRelease now = obs_data_create_from_json(Json(theirs).c_str());
	std::map<std::string, std::string> values = Values(now);
	if (values == h->childSeen)
		return nullptr;

	OBSDataAutoRelease changes = obs_data_create();
	for (obs_data_item_t *item = obs_data_first(now); item; obs_data_item_next(&item)) {
		const char *name = obs_data_item_get_name(item);
		const auto seen = h->childSeen.find(name);
		if (!Mine(name) && (seen == h->childSeen.end() || seen->second != values[name]))
			SetItem(changes, item, false);
	}
	h->childSeen = std::move(values);

	// h->key is what the shown source is. A swap may already be on its way.
	if (h->key != obs_data_get_string(h->model, S_LOADED)) {
		OBSDataAutoRelease kept = obs_data_get_obj(h->model, S_KEPT);
		OBSDataAutoRelease away = kept ? obs_data_get_obj(kept, h->key.c_str()) : nullptr;
		if (away)
			obs_data_apply(away, changes);
		return nullptr;
	}
	OBSDataAutoRelease before = ChildSettings(h->model);
	const bool upToDate = Json(before) == h->applied;
	obs_data_apply(h->model, changes);
	if (upToDate) {
		OBSDataAutoRelease after = ChildSettings(h->model);
		h->applied = Json(after);
	}
	return changes;
}

// Puts the model into the real settings, touching them only if they differ.
static void WriteLive(Holder *h, obs_data_t *settings)
{
	ReadLive(h, settings);
	const std::string type = obs_data_get_string(h->model, S_LOADED);
	const std::string model = Json(h->model);
	const bool differs = model != h->live;
	if (!differs && type == h->defaultsOf)
		return;
	if (differs) {
		h->untidy = h->live;
		h->untidyIs = model;
	}
	for (const std::string &name : ChildKeys(settings))
		obs_data_erase(settings, name.c_str());
	obs_data_erase(settings, S_KEPT);
	obs_data_apply(settings, h->model);
	if (IsNewType(type))
		AddDefaults(settings, type.c_str());
	h->defaultsOf = type;
	OBSDataAutoRelease now = Copy(settings);
	h->live = Json(now);
}

// ---- Sound ----

static void SendSound(Holder *h, const uint8_t *const *planes, uint32_t frames, uint64_t timestamp, float volume)
{
	audio_t *audio = obs_get_audio();
	const audio_output_info *info = audio ? audio_output_get_info(audio) : nullptr;
	if (!info || !frames || !timestamp)
		return;

	std::lock_guard<std::mutex> lock(h->soundMutex);
	obs_source_audio out = {};
	const size_t channels = std::min<size_t>(audio_output_get_channels(audio), MAX_AV_PLANES);
	for (size_t ch = 0; ch < channels; ch++) {
		if (!planes[ch])
			continue;
		if (volume == 1.0f) {
			out.data[ch] = planes[ch];
			continue;
		}
		std::vector<float> &buffer = h->scaled[ch];
		buffer.resize(frames);
		const float *in = reinterpret_cast<const float *>(planes[ch]);
		for (uint32_t i = 0; i < frames; i++)
			buffer[i] = in[i] * volume;
		out.data[ch] = reinterpret_cast<const uint8_t *>(buffer.data());
	}
	out.frames = frames;
	out.speakers = info->speakers;
	out.format = AUDIO_FORMAT_FLOAT_PLANAR;
	out.samples_per_sec = info->samples_per_sec;
	out.timestamp = timestamp;
	obs_source_output_audio(h->source, &out);
}

// Everything that makes its own sound (video, camera, browser...).
static void ChildSound(void *data, obs_source_t *child, const audio_data *audio, bool muted)
{
	auto *h = static_cast<Holder *>(data);
	if (!h->sound)
		return;

	// After a freeze, or with a camera that has its own clock, OBS lines a
	// source's sound up with its picture. These times do not have that in
	// them, so take the sound from the tap until they are right again.
	const uint64_t now = os_gettime_ns();
	const uint64_t off = now > audio->timestamp ? now - audio->timestamp : audio->timestamp - now;
	const bool late = off >= (h->late ? LATE_OVER_NS : LATE_NS) && h->canTap &&
			  obs_source_get_audio_mixers(child) != 0 &&
			  StreamUP::MonitoringCompat::get_type(child) != OBS_MONITORING_TYPE_MONITOR_ONLY;
	h->late = late;
	if (late)
		return;

	const bool quiet = muted || h->playedElsewhere;
	SendSound(h, audio->data, audio->frames, audio->timestamp, quiet ? 0.0f : obs_source_get_volume(child));
}

// Scenes have no sound of their own, only a mix that OBS makes as it goes. The
// tap sits between the holder and the scene so OBS calls it straight after that
// mix is ready and before the holder is asked for its sound. Videos and cameras
// have one too, for when their own times cannot be used (see ChildSound).
static const char *TapName(void *)
{
	return "StreamUP Placeholder Sound";
}

static void *TapCreate(obs_data_t *, obs_source_t *source)
{
	auto *tap = new Tap();
	tap->source = source;
	return tap;
}

static void TapDestroy(void *data)
{
	delete static_cast<Tap *>(data);
}

static bool TapAudio(void *data, uint64_t *, obs_source_audio_mix *, uint32_t mixers, size_t, size_t)
{
	auto *tap = static_cast<Tap *>(data);
	OBSSourceAutoRelease scene = obs_weak_source_get_source(tap->scene);
	if (!scene || !tap->holder || obs_source_audio_pending(scene))
		return false;
	const uint64_t timestamp = obs_source_get_audio_timestamp(scene);
	if (!tap->mixes)
		mixers &= obs_source_get_audio_mixers(scene);
	if (!timestamp || !mixers)
		return false;

	// The first track in use. The holder's own track ticks decide where the
	// sound goes from here.
	size_t mix = 0;
	while (!(mixers & (1u << mix)))
		mix++;
	obs_source_audio_mix sound = {};
	obs_source_get_audio_mix(scene, &sound);
	const uint8_t *planes[MAX_AV_PLANES] = {};
	for (size_t ch = 0; ch < MAX_AUDIO_CHANNELS && ch < MAX_AV_PLANES; ch++)
		planes[ch] = reinterpret_cast<const uint8_t *>(sound.output[mix].data[ch]);
	if (tap->holder->sound && (tap->mixes || tap->holder->late))
		SendSound(tap->holder, planes, AUDIO_OUTPUT_FRAMES, timestamp,
			  tap->holder->playedElsewhere ? 0.0f : 1.0f);
	if (tap->own) {
		// Its sound goes out through the holder, so it must never be
		// heard a second time when the holder is on screen twice.
		const size_t channels = audio_output_get_channels(obs_get_audio());
		for (auto &track : sound.output) {
			for (size_t ch = 0; ch < channels; ch++) {
				if (track.data[ch])
					memset(track.data[ch], 0, AUDIO_OUTPUT_FRAMES * sizeof(float));
			}
		}
	}
	return false; // the sound has gone to the holder, the tap has none itself
}

static void TapEnum(void *data, obs_source_enum_proc_t callback, void *param)
{
	auto *tap = static_cast<Tap *>(data);
	OBSSourceAutoRelease scene = obs_weak_source_get_source(tap->scene);
	if (scene)
		callback(tap->source, scene, param);
}

// OBS 32 and later play a source by itself when it is on screen more than once,
// so a copy from here as well would double it. Count how often it is on screen,
// the same way OBS does. Before 32 only a scene showing it directly plays it.
// When several holders show the same thing, the first one that can be heard
// plays it for all of them.
struct Count {
	obs_source_t *target;
	bool direct; // only count places that are not a Placeholder
	int found;
	Holder *first;
};

static Holder *HolderOf(obs_source_t *source)
{
	const char *id = obs_source_get_id(source);
	void *data = obs_obj_get_data(source);
	if (!id || !data)
		return nullptr;
	if (strcmp(id, SOURCE_ID) == 0)
		return static_cast<Holder *>(data);
	return strcmp(id, TAP_ID) == 0 ? static_cast<Tap *>(data)->holder : nullptr;
}

static bool PlayedElsewhere(Holder *h, obs_source_t *child, bool mixes)
{
	const bool old = obs_get_version() < MAKE_SEMANTIC_VERSION(32, 0, 0);
	Count count = {child, old, 0, nullptr};
	obs_enum_canvases(
		[](void *param, obs_canvas_t *canvas) {
			for (uint32_t channel = 0; channel < MAX_CHANNELS; channel++) {
				OBSSourceAutoRelease top = obs_canvas_get_channel(canvas, channel);
				if (!top || !obs_source_active(top))
					continue;
				auto *c = static_cast<Count *>(param);
				if (top == c->target)
					c->found++;
				obs_source_enum_active_tree(
					top,
					[](obs_source_t *parent, obs_source_t *source, void *p) {
						auto *cc = static_cast<Count *>(p);
						if (source != cc->target)
							return;
						Holder *by = HolderOf(parent);
						if (!by || !cc->direct)
							cc->found++;
						if (by && !cc->first && by->sound && !obs_source_muted(by->source))
							cc->first = by;
					},
					c);
			}
			return true;
		},
		&count);
	// From 32, a scene's mix leaves out what OBS plays by itself, so there is
	// nothing in it to double.
	if (count.found > (old ? 0 : 1) && (old || !mixes))
		return true;
	return (old || mixes) && count.first && count.first != h;
}

// ---- What is being shown ----

static void QueueSync(Holder *h);

static void OnChildRename(void *data, calldata_t *cd)
{
	auto *h = static_cast<Holder *>(data);
	const char *name = calldata_string(cd, "new_name");
	if (!name || !*name)
		return;
	std::lock_guard<std::recursive_mutex> lock(h->modelMutex);
	obs_data_set_string(h->model, S_EXISTING, name);
	QueueSync(h);
}

static void OnMediaStarted(void *data, calldata_t *)
{
	obs_source_media_started(static_cast<Holder *>(data)->source);
}

static void OnMediaEnded(void *data, calldata_t *)
{
	obs_source_media_ended(static_cast<Holder *>(data)->source);
}

static void Touch(Holder *h)
{
	const uint64_t now = os_gettime_ns();
	uint64_t none = 0;
	h->changedFirst.compare_exchange_strong(none, now);
	h->changedAt = now;
}

static void OnChildUpdate(void *data, calldata_t *)
{
	Touch(static_cast<Holder *>(data));
}

static void Connect(Holder *h, const Child &child, obs_source_t *source, bool on)
{
	signal_handler_t *handler = obs_source_get_signal_handler(source);
	auto wire = on ? signal_handler_connect : signal_handler_disconnect;
	if (child.existing)
		wire(handler, "rename", OnChildRename, h);
	else
		wire(handler, "update", OnChildUpdate, h);
	wire(handler, "media_started", OnMediaStarted, h);
	wire(handler, "media_ended", OnMediaEnded, h);
	if (child.audio && !child.mixes) {
		if (on)
			obs_source_add_audio_capture_callback(source, ChildSound, h);
		else
			obs_source_remove_audio_capture_callback(source, ChildSound, h);
	}
}

static void SetChild(Holder *h, Child next)
{
	Child old;
	{
		std::lock_guard<std::mutex> lock(h->mutex);
		old = std::move(h->child);
		h->child = next;
	}
	h->seen = false;
	h->playedElsewhere = false;
	h->late = false;
	h->canTap = next.tap && !next.mixes;

	// An existing source may be on its way out, but still needs unhooking.
	OBSSourceAutoRelease gone = old.existing ? obs_weak_source_get_source(old.existing) : nullptr;
	obs_source_t *source = old.own ? old.own.Get() : gone.Get();
	if (source)
		Connect(h, old, source, false);
	obs_source_t *node = old.tap ? old.tap.Get() : source;
	if (node)
		obs_source_remove_active_child(h->source, node);

	OBSSource now = next.get();
	if (now)
		Connect(h, next, now, true);
}

static bool IsText(const char *id)
{
	return HasPrefix(id, "text_") || HasPrefix(id, "streamup_protext") || HasPrefix(id, "streamup_bbcode");
}

static void AddTap(Holder *h, Child &child, obs_source_t *source)
{
	OBSSourceAutoRelease tap = obs_source_create_private(TAP_ID, "StreamUP Placeholder Sound", nullptr);
	auto *t = static_cast<Tap *>(obs_obj_get_data(tap));
	if (!t)
		return;
	t->scene = obs_source_get_weak_source(source);
	t->mixes = child.mixes;
	t->own = child.own != nullptr;
	t->holder = h;
	child.tap = tap.Get();
}

static bool HasTimedSound(uint32_t flags)
{
	return (flags & OBS_SOURCE_AUDIO) && (flags & OBS_SOURCE_ASYNC);
}

// Returns an empty string, or why it cannot be shown.
static std::string ShowNew(Holder *h, const std::string &id, obs_data_t *settings)
{
	if (!obs_source_get_display_name(id.c_str())) {
		SetChild(h, {});
		return Fill(T("Placeholder.Problem.NoPlugin"), id);
	}
	std::string name = obs_source_get_name(h->source) ? obs_source_get_name(h->source) : "Placeholder";
	OBSSourceAutoRelease made =
		obs_source_create_private(id.c_str(), (name + " (Placeholder)").c_str(), settings);
	if (!made) {
		SetChild(h, {});
		return Fill(T("Placeholder.Problem.NoPlugin"), id);
	}
	Child next;
	next.own = made.Get();
	const uint32_t flags = obs_source_get_output_flags(made);
	next.audio = (flags & OBS_SOURCE_AUDIO) != 0;
	next.text = IsText(id.c_str());
	if (HasTimedSound(flags))
		AddTap(h, next, made);
	// Its sound goes out through the holder. On no tracks itself, it can
	// never be heard a second time. The tap needs tracks to listen to, and
	// empties them again.
	obs_source_set_audio_mixers(made, next.tap ? (1u << MAX_AUDIO_MIXES) - 1 : 0);
	obs_source_add_active_child(h->source, next.tap ? next.tap.Get() : made.Get());
	SetChild(h, next);
	return {};
}

static std::string ShowExisting(Holder *h, const std::string &name, bool &missing)
{
	missing = false;
	OBSSourceAutoRelease source = name.empty() ? nullptr : obs_get_source_by_name(name.c_str());
	if (!source || obs_source_removed(source)) {
		SetChild(h, {});
		missing = !name.empty();
		return name.empty() ? "" : Fill(T("Placeholder.Problem.Missing"), name);
	}

	Child next;
	OBSWeakSourceAutoRelease weak = obs_source_get_weak_source(source);
	next.existing = weak.Get();
	const uint32_t flags = obs_source_get_output_flags(source);
	next.mixes = (flags & OBS_SOURCE_COMPOSITE) != 0;
	next.audio = next.mixes || (flags & OBS_SOURCE_AUDIO) != 0;
	next.text = IsText(obs_source_get_unversioned_id(source));
	if ((next.mixes || HasTimedSound(flags)) && source != h->source)
		AddTap(h, next, source);
	obs_source_t *node = next.tap ? next.tap.Get() : source.Get();
	if (node == h->source || !obs_source_add_active_child(h->source, node)) {
		SetChild(h, {});
		return Fill(T("Placeholder.Problem.Loop"), name);
	}
	SetChild(h, next);
	return {};
}

static void SetLabel(Holder *h, const std::string &text)
{
	if (h->labelText == text && h->label)
		return;
	h->labelText = text;

	OBSDataAutoRelease settings = obs_data_create();
	obs_data_set_string(settings, "text", text.c_str());
	OBSDataAutoRelease font = obs_data_create();
#ifdef _WIN32
	obs_data_set_string(font, "face", "Segoe UI Semibold");
	obs_data_set_string(settings, "align", "center");
	const char *id = obs_get_latest_input_type_id("text_gdiplus");
#else
	obs_data_set_string(font, "face", "Helvetica");
	const char *id = obs_get_latest_input_type_id("text_ft2_source");
#endif
	obs_data_set_string(font, "style", "Regular");
	obs_data_set_int(font, "size", 96);
	obs_data_set_int(font, "flags", 0);
	obs_data_set_obj(settings, "font", font);

	if (h->label) {
		obs_source_update(h->label, settings);
		return;
	}
	OBSSourceAutoRelease made = id ? obs_source_create_private(id, "Placeholder Label", settings) : nullptr;
	std::lock_guard<std::mutex> lock(h->mutex);
	h->label = made.Get();
}

static void ReadSimple(Holder *h, obs_data_t *settings)
{
	h->width = (uint32_t)std::clamp<long long>(obs_data_get_int(settings, S_WIDTH), 1, 16384);
	h->height = (uint32_t)std::clamp<long long>(obs_data_get_int(settings, S_HEIGHT), 1, 16384);
	h->sound = obs_data_get_bool(settings, S_SOUND);
	const std::string fit = obs_data_get_string(settings, S_FIT);
	h->fit = fit == "inside"    ? Fit::Inside
		 : fit == "fill"    ? Fit::Fill
		 : fit == "stretch" ? Fit::Stretch
				    : Fit::Auto;
}

static void Sync(Holder *h, obs_data_t *live)
{
	std::lock_guard<std::recursive_mutex> modelLock(h->modelMutex);
	OBSDataAutoRelease own = TakeBack(h);
	ReadLive(h, live);
	if (own && !ChildKeys(own).empty()) {
		// Others read the real settings, and only see a change there if
		// the value differs, so keep them right too.
		OBSDataAutoRelease fresh = obs_data_create();
		for (const std::string &name : ChildKeys(own)) {
			obs_data_item_t *item = obs_data_item_byname(h->model, name.c_str());
			if (item)
				SetItem(fresh, item, false);
			obs_data_item_release(&item);
		}
		obs_source_update(h->source, fresh);
		ReadLive(h, live);
	}
	obs_data_t *settings = h->model;
	ReadSimple(h, settings);

	const std::string show = obs_data_get_string(settings, S_SHOW);

	std::string name;
	std::string key = show;
	if (show == SHOW_EXISTING) {
		name = obs_data_get_string(settings, S_EXISTING);
		key += ":" + name;
	}

	bool alive;
	{
		std::lock_guard<std::mutex> lock(h->mutex);
		alive = h->child.get() != nullptr;
	}

	const bool changed = key != h->key;
	std::string problem;
	if (IsNewType(show)) {
		OBSDataAutoRelease wanted = ChildSettings(settings);
		const std::string json = Json(wanted);
		if (changed || !alive) {
			problem = ShowNew(h, show, wanted);
			h->applied = json;
			h->childSeen = UserValues(json);
			h->applyAt = 0;
		} else if (json != h->applied) {
			// Some sources reload on every change (a browser on
			// every letter of its address), so let typing finish.
			if (h->settle && !h->applyNow.exchange(false)) {
				h->applyAt = os_gettime_ns() + SETTLE_NS;
			} else {
				OBSSource child;
				{
					std::lock_guard<std::mutex> lock(h->mutex);
					child = h->child.get();
				}
				// Reset rather than update, so a setting that
				// was cleared goes back to its default.
				if (child)
					obs_source_reset_settings(child, wanted);
				h->applied = json;
				h->childSeen = UserValues(json);
				h->applyAt = 0;
			}
		}
		h->waiting = false;
	} else if (show == SHOW_EXISTING) {
		if (changed || !alive) {
			bool missing = false;
			problem = ShowExisting(h, name, missing);
			h->waiting = missing;
		}
	} else if (changed) {
		SetChild(h, {});
		h->waiting = false;
	}

	std::string label = obs_data_get_string(settings, S_LABEL);
	if (!problem.empty())
		label = problem;
	const bool news = problem != h->problem;
	h->problem = problem;
	SetLabel(h, label + "\n" + std::to_string(h->width) + " \xC3\x97 " + std::to_string(h->height));

	h->key = key;
	if (changed)
		h->settle = false;
	if (changed || news) {
		// The open properties window has to show the new settings.
		obs_source_update_properties(h->source);
	}
}

static void QueueSync(Holder *h)
{
	if (h->syncQueued.exchange(true))
		return;
	obs_weak_source_t *weak = h->weak;
	obs_weak_source_addref(weak);
	obs_queue_task(
		OBS_TASK_UI,
		[](void *param) {
			OBSWeakSourceAutoRelease held = static_cast<obs_weak_source_t *>(param);
			OBSSourceAutoRelease source = obs_weak_source_get_source(held);
			auto *holder = source ? static_cast<Holder *>(obs_obj_get_data(source)) : nullptr;
			if (!holder)
				return;
			holder->syncQueued = false;
			if (obs_source_removed(source))
				return;
			OBSDataAutoRelease settings = obs_source_get_settings(source);
			Sync(holder, settings);
		},
		weak, false);
}

// ---- Drawing ----

struct Place {
	float x, y, sx, sy;
	bool crops;
};

static Place Lay(const Holder *h, bool text, uint32_t cx, uint32_t cy)
{
	const float w = (float)h->width, height = (float)h->height;
	const float sx = w / (float)cx, sy = height / (float)cy;
	Fit fit = h->fit;
	if (fit == Fit::Auto)
		fit = text ? Fit::Inside : Fit::Fill;
	if (fit == Fit::Stretch)
		return {0.0f, 0.0f, sx, sy, false};
	const float s = fit == Fit::Fill ? std::max(sx, sy) : std::min(sx, sy);
	return {(w - (float)cx * s) / 2.0f, (height - (float)cy * s) / 2.0f, s, s,
		fit == Fit::Fill && sx != sy};
}

static void DrawAt(obs_source_t *source, const Place &p)
{
	gs_matrix_push();
	gs_matrix_translate3f(p.x, p.y, 0.0f);
	gs_matrix_scale3f(p.sx, p.sy, 1.0f);
	obs_source_video_render(source);
	gs_matrix_pop();
}

static void DrawBox(float x, float y, float w, float height, uint32_t abgr)
{
	const bool linear = gs_get_linear_srgb();
	const bool previous = gs_framebuffer_srgb_enabled();
	gs_enable_framebuffer_srgb(linear);

	gs_effect_t *solid = obs_get_base_effect(OBS_EFFECT_SOLID);
	vec4 colour;
	if (linear)
		vec4_from_rgba_srgb(&colour, abgr);
	else
		vec4_from_rgba(&colour, abgr);
	gs_effect_set_vec4(gs_effect_get_param_by_name(solid, "color"), &colour);

	gs_matrix_push();
	gs_matrix_translate3f(x, y, 0.0f);
	while (gs_effect_loop(solid, "Solid"))
		gs_draw_sprite(nullptr, 0, (uint32_t)w, (uint32_t)height);
	gs_matrix_pop();

	gs_enable_framebuffer_srgb(previous);
}

static void DrawLabel(const Holder *h, obs_source_t *label)
{
	const float w = (float)h->width, height = (float)h->height;
	// Several layers, so blend them as a scene does whatever is asked of us.
	gs_blend_state_push();
	gs_reset_blend_state();
	const float edge = std::max(2.0f, std::round(std::min(w, height) / 180.0f));
	DrawBox(0, 0, w, height, 0xFF6E6A73);
	DrawBox(edge, edge, w - edge * 2, height - edge * 2, 0xFF191415);

	const uint32_t cx = label ? obs_source_get_width(label) : 0;
	const uint32_t cy = label ? obs_source_get_height(label) : 0;
	if (cx && cy) {
		const float s = std::min(w * 0.8f / (float)cx, height * 0.34f / (float)cy);
		DrawAt(label, {(w - (float)cx * s) / 2.0f, (height - (float)cy * s) / 2.0f, s, s, false});
	}
	gs_blend_state_pop();
}

static void DrawCropped(Holder *h, obs_source_t *child, const Place &place)
{
	const uint32_t w = h->width, height = h->height;
	const gs_color_space space = gs_get_color_space();
	const gs_color_format format = gs_get_format_from_space(space);
	if (h->render && gs_texrender_get_format(h->render) != format) {
		gs_texrender_destroy(h->render);
		h->render = nullptr;
	}
	if (!h->render)
		h->render = gs_texrender_create(format, GS_ZS_NONE);
	gs_texrender_reset(h->render);
	if (!gs_texrender_begin_with_color_space(h->render, w, height, space))
		return;
	vec4 clear;
	vec4_zero(&clear);
	gs_clear(GS_CLEAR_COLOR, &clear, 0.0f, 0);
	gs_ortho(0.0f, (float)w, 0.0f, (float)height, -100.0f, 100.0f);
	DrawAt(child, place);
	gs_texrender_end(h->render);

	gs_texture_t *texture = gs_texrender_get_texture(h->render);
	if (!texture)
		return;
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	gs_effect_t *effect = obs_get_base_effect(OBS_EFFECT_DEFAULT);
	while (gs_effect_loop(effect, "Draw"))
		obs_source_draw(texture, 0, 0, 0, 0, false);
	gs_blend_state_pop();
}

static void VideoRender(void *data, gs_effect_t *)
{
	auto *h = static_cast<Holder *>(data);
	OBSSource child, label;
	bool text;
	{
		std::lock_guard<std::mutex> lock(h->mutex);
		child = h->child.get();
		text = h->child.text;
		label = h->label;
	}
	const uint32_t cx = child ? obs_source_get_width(child) : 0;
	const uint32_t cy = child ? obs_source_get_height(child) : 0;
	if (!cx || !cy) {
		// A picture with no file chosen yet still says what goes here,
		// but a video that has finished does not.
		if (!h->hideLabel && !h->seen)
			DrawLabel(h, label);
		return;
	}
	h->seen = true;
	const Place place = Lay(h, text, cx, cy);
	if (place.crops)
		DrawCropped(h, child, place);
	else
		DrawAt(child, place);
}

static void VideoTick(void *data, float)
{
	auto *h = static_cast<Holder *>(data);
	const uint64_t now = os_gettime_ns();
	const uint64_t changedAt = h->changedAt;
	if (changedAt && (now >= changedAt + QUIET_NS || now >= h->changedFirst + QUIET_MAX_NS)) {
		h->changedAt = 0;
		h->changedFirst = 0;
		QueueSync(h);
	}
	const uint64_t applyAt = h->applyAt;
	if (applyAt && now >= applyAt) {
		h->applyAt = 0;
		h->applyNow = true;
		QueueSync(h);
	}
	if (now < h->nextPoll)
		return;
	h->nextPoll = now + POLL_NS;

	bool any, audio, own, mixes;
	OBSSource child;
	{
		std::lock_guard<std::mutex> lock(h->mutex);
		any = h->child.any();
		audio = h->child.audio;
		own = h->child.own != nullptr;
		mixes = h->child.mixes;
		child = h->child.get();
	}

	// The existing source was deleted, or was not there yet at load.
	if ((any && !child) || (h->waiting && !child))
		QueueSync(h);

	h->hideLabel = obs_source_active(h->source) &&
		       (obs_frontend_streaming_active() || obs_frontend_recording_active() ||
			obs_frontend_replay_buffer_active() || obs_frontend_virtualcam_active());

	if (child && audio && !own)
		h->playedElsewhere = PlayedElsewhere(h, child, mixes);

	// Only in the mixer while there is something to hear.
	const bool active = child && audio && h->sound && (mixes || obs_source_audio_active(child));
	if (active != h->audioActive) {
		h->audioActive = active;
		obs_source_set_audio_active(h->source, active);
	}
}

static gs_color_space ColorSpace(void *data, size_t count, const gs_color_space *preferred)
{
	auto *h = static_cast<Holder *>(data);
	OBSSource child;
	{
		std::lock_guard<std::mutex> lock(h->mutex);
		child = h->child.get();
	}
	return child ? obs_source_get_color_space(child, count, preferred) : GS_CS_SRGB;
}

// ---- Settings window ----

static bool OnChildButton(obs_properties_t *, obs_property_t *button, void *data)
{
	// The button was written for the shown source, so press it there.
	auto *h = static_cast<Holder *>(data);
	OBSSource child;
	{
		std::lock_guard<std::mutex> lock(h->mutex);
		child = h->child.get();
	}
	if (!child)
		return false;
	obs_properties_t *props = obs_source_properties(child);
	const bool refresh = obs_property_button_clicked(
		obs_properties_get(props, obs_property_name(button)), child.Get());
	obs_properties_destroy(props);
	if (refresh)
		obs_source_update_properties(h->source);
	return false;
}

struct Button {
	std::string name, text, tip, url;
	bool visible, enabled;
	obs_button_type type;
	bool leads; // comes before every other setting
};

// OBS can only add a button at the end, so one that leads ("Open Chat Designer")
// goes above the shown source's settings instead of below them all.
static void TakeOverButtons(obs_properties_t *props, Holder *h, obs_properties_t *above = nullptr)
{
	bool leads = above != nullptr;
	std::vector<Button> buttons;
	for (obs_property_t *p = obs_properties_first(props); p;) {
		if (obs_property_get_type(p) != OBS_PROPERTY_BUTTON)
			leads = false;
		if (obs_property_get_type(p) == OBS_PROPERTY_GROUP) {
			TakeOverButtons(obs_property_group_content(p), h);
		} else if (obs_property_get_type(p) == OBS_PROPERTY_BUTTON) {
			auto str = [](const char *s) { return std::string(s ? s : ""); };
			buttons.push_back({str(obs_property_name(p)), str(obs_property_description(p)),
					   str(obs_property_long_description(p)), str(obs_property_button_url(p)),
					   obs_property_visible(p), obs_property_enabled(p),
					   obs_property_button_type(p), leads});
		}
		if (!obs_property_next(&p))
			break;
	}
	for (const Button &b : buttons) {
		obs_properties_remove_by_name(props, b.name.c_str());
		obs_property_t *p = obs_properties_add_button2(b.leads && !leads ? above : props, b.name.c_str(),
							       b.text.c_str(), OnChildButton, h);
		if (!p)
			continue;
		if (!b.tip.empty())
			obs_property_set_long_description(p, b.tip.c_str());
		obs_property_button_set_type(p, b.type);
		if (!b.url.empty())
			obs_property_button_set_url(p, const_cast<char *>(b.url.c_str()));
		obs_property_set_visible(p, b.visible);
		obs_property_set_enabled(p, b.enabled);
	}
}

static bool OnUseOwnSize(obs_properties_t *, obs_property_t *, void *data)
{
	auto *h = static_cast<Holder *>(data);
	OBSSource child;
	{
		std::lock_guard<std::mutex> lock(h->mutex);
		child = h->child.get();
	}
	const uint32_t cx = child ? obs_source_get_width(child) : 0;
	const uint32_t cy = child ? obs_source_get_height(child) : 0;
	if (!cx || !cy)
		return false;
	OBSDataAutoRelease change = obs_data_create();
	obs_data_set_int(change, S_WIDTH, cx);
	obs_data_set_int(change, S_HEIGHT, cy);
	obs_source_update(h->source, change);
	return true;
}

// An Adjustment Layer works on its own scene, so it does nothing in here, and a
// holder in a holder helps nobody.
static bool Suits(const char *id)
{
	return (obs_get_source_output_flags(id) & OBS_SOURCE_VIDEO) && !HasPrefix(id, SOURCE_ID) &&
	       strcmp(id, "streamup_adjustment_layer") != 0;
}

static void AddTypes(obs_property_t *list)
{
	static const char *common[] = {"image_source",   "ffmpeg_source", "dshow_input",    "macos-avcapture",
				       "v4l2_input",     "browser_source", "text_gdiplus", "text_ft2_source",
				       "color_source",   "slideshow"};
	struct Type {
		std::string id, name;
		size_t rank;
	};
	std::vector<Type> types;
	const char *id, *unversioned;
	for (size_t i = 0; obs_enum_input_types2(i, &id, &unversioned); i++) {
		const uint32_t flags = obs_get_source_output_flags(id);
		if (!Suits(id) || (flags & (OBS_SOURCE_CAP_DISABLED | OBS_SOURCE_DEPRECATED)))
			continue;
		size_t rank = 0;
		while (rank < std::size(common) && strcmp(common[rank], unversioned) != 0)
			rank++;
		const char *name = obs_source_get_display_name(id);
		types.push_back({id, name ? name : id, rank});
	}
	std::sort(types.begin(), types.end(), [](const Type &a, const Type &b) {
		return a.rank != b.rank ? a.rank < b.rank : a.name < b.name;
	});
	for (const Type &t : types)
		obs_property_list_add_string(list, t.name.c_str(), t.id.c_str());
}

static bool Contains(obs_source_t *source, obs_source_t *target)
{
	struct Search {
		obs_source_t *target;
		bool found;
	} search = {target, source == target};
	obs_source_enum_full_tree(
		source,
		[](obs_source_t *, obs_source_t *child, void *param) {
			auto *s = static_cast<Search *>(param);
			s->found = s->found || child == s->target;
		},
		&search);
	return search.found;
}

struct Existing {
	std::string name, id;
	bool scene, group;
	bool loops; // it has this Placeholder inside it
};

// Everything already in OBS with a picture: scenes first, each by name.
static std::vector<Existing> FindExisting(obs_source_t *self)
{
	// Looking inside a scene takes its lock, so not while OBS holds the one
	// on its list of sources.
	std::vector<OBSSource> found;
	auto add = [](void *param, obs_source_t *source) {
		if ((obs_source_get_output_flags(source) & OBS_SOURCE_VIDEO) && obs_source_get_name(source))
			static_cast<std::vector<OBSSource> *>(param)->emplace_back(source);
		return true;
	};
	obs_enum_scenes(add, &found);
	obs_enum_sources(add, &found);

	std::vector<Existing> list;
	for (const OBSSource &source : found) {
		if (source == self)
			continue;
		list.push_back({obs_source_get_name(source), obs_source_get_id(source), obs_source_is_scene(source),
				obs_source_is_group(source), self && Contains(source, self)});
	}
	std::sort(list.begin(), list.end(), [](const Existing &a, const Existing &b) {
		return a.scene != b.scene ? a.scene : a.name < b.name;
	});
	return list;
}

static void AddExisting(obs_property_t *list, Holder *h, const std::string &current)
{
	obs_property_list_add_string(list, T("Placeholder.Existing.Choose"), "");
	bool listed = current.empty();
	for (const Existing &e : FindExisting(h ? h->source : nullptr)) {
		std::string text = Fill(T(e.scene ? "Placeholder.Existing.Scene" : "Placeholder.Existing.Source"), e.name);
		if (e.loops)
			text += std::string(" (") + T("Placeholder.Existing.Loop") + ")";
		const size_t at = obs_property_list_add_string(list, text.c_str(), e.name.c_str());
		obs_property_list_item_disable(list, at, e.loops);
		listed = listed || e.name == current;
	}
	// OBS forgets a choice that isn't in the list, and it may come back.
	if (!listed)
		obs_property_list_add_string(list, Fill(T("Placeholder.Existing.Missing"), current).c_str(),
					     current.c_str());
}

// The same list in a window you can search. UI thread.
static void OpenPicker(obs_source_t *source)
{
	static QPointer<QDialog> open;
	if (open)
		open->close();

	SourcePicker::Options options;
	options.title = QString::fromUtf8(T("Placeholder.Picker.Title"));
	{
		OBSDataAutoRelease settings = obs_source_get_settings(source);
		options.current = QString::fromUtf8(obs_data_get_string(settings, S_EXISTING));
	}
	std::map<std::string, std::pair<QString, QIcon>> kinds;
	for (const Existing &e : FindExisting(source)) {
		auto &kind = kinds[e.scene ? "scene" : e.group ? "group" : e.id];
		if (kind.second.isNull()) {
			const char *type = obs_source_get_display_name(e.id.c_str());
			kind = {e.scene || !type ? QString() : QString::fromUtf8(type),
				SourcePicker::IconFor(e.id.c_str(), e.scene, e.group)};
		}
		SourcePicker::Item item;
		item.name = QString::fromUtf8(e.name.c_str());
		item.type = kind.first;
		item.icon = kind.second;
		item.scene = e.scene;
		if (e.loops)
			item.blocked = QString::fromUtf8(T("Placeholder.Existing.Loop"));
		options.items.push_back(item);
	}

	QWidget *parent = QApplication::activeWindow();
	if (!parent)
		parent = static_cast<QWidget *>(obs_frontend_get_main_window());
	OBSWeakSourceAutoRelease weak = obs_source_get_weak_source(source);
	open = SourcePicker::Open(parent, options, [weak = OBSWeakSource(weak)](const QString &name) {
		OBSSourceAutoRelease holder = obs_weak_source_get_source(weak);
		if (!holder)
			return;
		OBSDataAutoRelease change = obs_data_create();
		obs_data_set_string(change, S_SHOW, SHOW_EXISTING);
		obs_data_set_string(change, S_EXISTING, name.toUtf8().constData());
		obs_source_update(holder, change);
	});
}

static bool OnPick(obs_properties_t *, obs_property_t *, void *data)
{
	// obs-websocket can press this from a thread of its own.
	OBSWeakSource weak = static_cast<Holder *>(data)->weak.Get();
	QMetaObject::invokeMethod(
		qApp,
		[weak]() {
			OBSSourceAutoRelease source = obs_weak_source_get_source(weak);
			if (source)
				OpenPicker(source);
		},
		Qt::QueuedConnection);
	return false;
}

static obs_properties_t *GetProperties(void *data)
{
	auto *h = static_cast<Holder *>(data);
	obs_properties_t *props = obs_properties_create();

	std::string show, name, problem;
	if (h) {
		std::lock_guard<std::recursive_mutex> lock(h->modelMutex);
		// The window shows and changes the real settings.
		if (obs_in_task_thread(OBS_TASK_UI)) {
			OBSDataAutoRelease settings = obs_source_get_settings(h->source);
			TakeBack(h);
			WriteLive(h, settings);
		}
		show = obs_data_get_string(h->model, S_LOADED);
		name = obs_data_get_string(h->model, S_EXISTING);
		problem = h->problem;
	}

	obs_properties_add_text(props, "ph_header", T("Placeholder.Info.Header"), OBS_TEXT_INFO);

	obs_property_t *list = obs_properties_add_list(props, S_SHOW, T("Placeholder.Show"), OBS_COMBO_TYPE_LIST,
						       OBS_COMBO_FORMAT_STRING);
	obs_property_set_long_description(list, T("Placeholder.Show.Tip"));
	obs_property_list_add_string(list, T("Placeholder.Show.Nothing"), "");
	obs_property_list_add_string(list, T("Placeholder.Show.Existing"), SHOW_EXISTING);
	AddTypes(list);
	if (IsNewType(show) && !obs_source_get_display_name(show.c_str()))
		obs_property_list_add_string(list, Fill(T("Placeholder.Show.NotInstalled"), show).c_str(),
					     show.c_str());

	OBSSource child;
	bool audio = false;
	if (h) {
		std::lock_guard<std::mutex> lock(h->mutex);
		child = h->child.get();
		audio = h->child.audio;
	}

	if (show == SHOW_EXISTING) {
		obs_property_t *existing = obs_properties_add_list(props, S_EXISTING, T("Placeholder.Existing"),
								   OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
		obs_property_set_long_description(existing, T("Placeholder.Existing.Tip"));
		AddExisting(existing, h, name);
		obs_property_t *pick =
			obs_properties_add_button2(props, "ph_pick", T("Placeholder.Existing.Search"), OnPick, h);
		obs_property_set_long_description(pick, T("Placeholder.Existing.Search.Tip"));
	} else if (IsNewType(show) && child) {
		obs_properties_t *inner = obs_source_properties(child);
		if (inner) {
			h->settle = (obs_properties_get_flags(inner) & OBS_PROPERTIES_DEFER_UPDATE) != 0;
			TakeOverButtons(inner, h, props);
			// Its own callbacks look for their data on the topmost
			// set of properties, which is now this one. The inner
			// set still owns it.
			obs_properties_set_param(props, obs_properties_get_param(inner), nullptr);
			if (!obs_properties_first(inner) ||
			    !obs_properties_add_group(props, "ph_child", obs_source_get_display_name(show.c_str()),
						      OBS_GROUP_NORMAL, inner)) {
				obs_properties_set_param(props, nullptr, nullptr);
				obs_properties_destroy(inner);
			}
		}
	}

	if (!problem.empty()) {
		obs_property_t *why = obs_properties_add_text(props, "ph_problem", problem.c_str(), OBS_TEXT_INFO);
		obs_property_text_set_info_type(why, OBS_TEXT_INFO_WARNING);
	}

	obs_property_t *p = obs_properties_add_int(props, S_WIDTH, T("Placeholder.Width"), 1, 16384, 1);
	obs_property_int_set_suffix(p, " px");
	obs_property_set_long_description(p, T("Placeholder.Size.Tip"));
	p = obs_properties_add_int(props, S_HEIGHT, T("Placeholder.Height"), 1, 16384, 1);
	obs_property_int_set_suffix(p, " px");
	obs_property_set_long_description(p, T("Placeholder.Size.Tip"));
	if (child) {
		p = obs_properties_add_button2(props, "ph_own_size", T("Placeholder.OwnSize"), OnUseOwnSize, h);
		obs_property_set_long_description(p, T("Placeholder.OwnSize.Tip"));
	}
	list = obs_properties_add_list(props, S_FIT, T("Placeholder.Fit"), OBS_COMBO_TYPE_LIST,
				       OBS_COMBO_FORMAT_STRING);
	obs_property_set_long_description(list, T("Placeholder.Fit.Tip"));
	obs_property_list_add_string(list, T("Placeholder.Fit.Auto"), "auto");
	obs_property_list_add_string(list, T("Placeholder.Fit.Fill"), "fill");
	obs_property_list_add_string(list, T("Placeholder.Fit.Inside"), "inside");
	obs_property_list_add_string(list, T("Placeholder.Fit.Stretch"), "stretch");
	if (audio) {
		p = obs_properties_add_bool(props, S_SOUND, T("Placeholder.Sound"));
		obs_property_set_long_description(p, T("Placeholder.Sound.Tip"));
	}
	p = obs_properties_add_text(props, S_LABEL, T("Placeholder.Label"), OBS_TEXT_DEFAULT);
	obs_property_set_long_description(p, T("Placeholder.Label.Tip"));

	const std::string footer = std::string("<br><b>Placeholder</b> &middot; "
					       "<a href='https://streamup.tips'>StreamUP</a> v") +
				   PROJECT_VERSION +
				   "<br><br><a href='https://streamup.tips/premium'>StreamUP Premium</a>";
	obs_properties_add_text(props, "ph_footer", footer.c_str(), OBS_TEXT_INFO);
	return props;
}

// ---- Life ----

static const char *GetName(void *)
{
	return T("Placeholder.Name");
}

static void *Create(obs_data_t *settings, obs_source_t *source)
{
	auto *h = new Holder();
	h->source = source;
	h->weak = obs_source_get_weak_source(source);
	Sync(h, settings);
	return h;
}

static void Destroy(void *data)
{
	auto *h = static_cast<Holder *>(data);
	SetChild(h, {});
	if (h->render) {
		obs_enter_graphics();
		gs_texrender_destroy(h->render);
		obs_leave_graphics();
	}
	delete h;
}

static void Update(void *data, obs_data_t *)
{
	Touch(static_cast<Holder *>(data));
}

static void Load(void *data, obs_data_t *settings)
{
	// Everything in the collection exists by now.
	Sync(static_cast<Holder *>(data), settings);
}

static void Save(void *data, obs_data_t *settings)
{
	auto *h = static_cast<Holder *>(data);
	std::lock_guard<std::recursive_mutex> modelLock(h->modelMutex);
	OBSSource child;
	{
		std::lock_guard<std::mutex> lock(h->mutex);
		child = h->child.own;
	}
	if (child)
		obs_source_save(child);
	TakeBack(h);
	WriteLive(h, settings);
}

static uint32_t GetWidth(void *data)
{
	return static_cast<Holder *>(data)->width;
}

static uint32_t GetHeight(void *data)
{
	return static_cast<Holder *>(data)->height;
}

static void EnumSources(void *data, obs_source_enum_proc_t callback, void *param)
{
	auto *h = static_cast<Holder *>(data);
	OBSSource node;
	{
		std::lock_guard<std::mutex> lock(h->mutex);
		node = h->child.get();
		if (node && h->child.tap)
			node = h->child.tap;
	}
	if (node)
		callback(h->source, node, param);
}

// ---- Clicks, keys and media controls go to what is being shown ----

static OBSSource Shown(void *data, bool *text = nullptr)
{
	auto *h = static_cast<Holder *>(data);
	std::lock_guard<std::mutex> lock(h->mutex);
	if (text)
		*text = h->child.text;
	return h->child.get();
}

static bool MapMouse(void *data, const obs_mouse_event *event, OBSSource &child, obs_mouse_event &out)
{
	bool text = false;
	child = Shown(data, &text);
	const uint32_t cx = child ? obs_source_get_width(child) : 0;
	const uint32_t cy = child ? obs_source_get_height(child) : 0;
	if (!cx || !cy)
		return false;
	const Place p = Lay(static_cast<Holder *>(data), text, cx, cy);
	out = *event;
	out.x = (int32_t)(((float)event->x - p.x) / p.sx);
	out.y = (int32_t)(((float)event->y - p.y) / p.sy);
	return true;
}

static void MouseClick(void *data, const obs_mouse_event *event, int32_t type, bool up, uint32_t count)
{
	OBSSource child;
	obs_mouse_event mapped;
	if (MapMouse(data, event, child, mapped))
		obs_source_send_mouse_click(child, &mapped, type, up, count);
}

static void MouseMove(void *data, const obs_mouse_event *event, bool leave)
{
	OBSSource child;
	obs_mouse_event mapped;
	if (MapMouse(data, event, child, mapped))
		obs_source_send_mouse_move(child, &mapped, leave);
}

static void MouseWheel(void *data, const obs_mouse_event *event, int x, int y)
{
	OBSSource child;
	obs_mouse_event mapped;
	if (MapMouse(data, event, child, mapped))
		obs_source_send_mouse_wheel(child, &mapped, x, y);
}

static void Focus(void *data, bool focus)
{
	if (OBSSource child = Shown(data))
		obs_source_send_focus(child, focus);
}

static void KeyClick(void *data, const obs_key_event *event, bool up)
{
	if (OBSSource child = Shown(data))
		obs_source_send_key_click(child, event, up);
}

static void MediaPlayPause(void *data, bool pause)
{
	if (OBSSource child = Shown(data))
		obs_source_media_play_pause(child, pause);
}

static void MediaRestart(void *data)
{
	if (OBSSource child = Shown(data))
		obs_source_media_restart(child);
}

static void MediaStop(void *data)
{
	if (OBSSource child = Shown(data))
		obs_source_media_stop(child);
}

static void MediaNext(void *data)
{
	if (OBSSource child = Shown(data))
		obs_source_media_next(child);
}

static void MediaPrevious(void *data)
{
	if (OBSSource child = Shown(data))
		obs_source_media_previous(child);
}

static int64_t MediaDuration(void *data)
{
	OBSSource child = Shown(data);
	return child ? obs_source_media_get_duration(child) : 0;
}

static int64_t MediaTime(void *data)
{
	OBSSource child = Shown(data);
	return child ? obs_source_media_get_time(child) : 0;
}

static void MediaSetTime(void *data, int64_t ms)
{
	if (OBSSource child = Shown(data))
		obs_source_media_set_time(child, ms);
}

static obs_media_state MediaState(void *data)
{
	OBSSource child = Shown(data);
	return child ? obs_source_media_get_state(child) : OBS_MEDIA_STATE_NONE;
}

// ---- WebSocket requests ----

static void Fail(obs_data_t *response, const std::string &why)
{
	obs_data_set_bool(response, "success", false);
	obs_data_set_string(response, "error", why.c_str());
}

static Holder *FindHolder(obs_data_t *request, obs_data_t *response, OBSSourceAutoRelease &source)
{
	const std::string name = obs_data_get_string(request, "sourceName");
	if (name.empty()) {
		Fail(response, "'sourceName' is required.");
		return nullptr;
	}
	source = obs_get_source_by_name(name.c_str());
	if (!source) {
		Fail(response, "There is no source called \"" + name + "\".");
		return nullptr;
	}
	const char *id = obs_source_get_id(source);
	auto *h = id && strcmp(id, SOURCE_ID) == 0 ? static_cast<Holder *>(obs_obj_get_data(source)) : nullptr;
	if (!h)
		Fail(response, "\"" + name + "\" is not a Placeholder.");
	return h;
}

// Plain words work on every system. The names OBS uses for a type work too,
// with or without its version ("text_gdiplus" or "text_gdiplus_v3").
static std::string TypeFrom(std::string show)
{
	static const std::map<std::string, const char *> words = {
		{"image", "image_source"},
		{"video", "ffmpeg_source"},
		{"browser", "browser_source"},
		{"color", "color_source"},
		{"colour", "color_source"},
#if defined(_WIN32)
		{"camera", "dshow_input"},
		{"text", "text_gdiplus"},
#elif defined(__APPLE__)
		{"camera", "macos-avcapture"},
		{"text", "text_ft2_source"},
#else
		{"camera", "v4l2_input"},
		{"text", "text_ft2_source"},
#endif
	};
	const auto word = words.find(show);
	if (word != words.end())
		show = word->second;
	const char *latest = obs_get_latest_input_type_id(show.c_str());
	return latest ? latest : show;
}

// Everything is checked before anything is changed, so a request that fails
// leaves the Placeholder as it was.
void SetRequest(obs_data_t *request, obs_data_t *response, void *)
{
	OBSSourceAutoRelease source;
	Holder *h = FindHolder(request, response, source);
	if (!h)
		return;

	OBSDataAutoRelease mine = obs_data_create();
	const bool hasShow = obs_data_has_user_value(request, "show");
	std::string show = obs_data_get_string(request, "show");
	const std::string existing = obs_data_get_string(request, "existing");
	if (!existing.empty()) {
		if (hasShow && show != SHOW_EXISTING)
			return Fail(response, "Use 'show' for something new or 'existing' for a source you have, not both.");
		OBSSourceAutoRelease found = obs_get_source_by_name(existing.c_str());
		if (!found)
			return Fail(response, "There is no source called \"" + existing + "\".");
		if (!(obs_source_get_output_flags(found) & OBS_SOURCE_VIDEO))
			return Fail(response, "\"" + existing + "\" has no picture to show.");
		if (found == source)
			return Fail(response, "A Placeholder can't show itself.");
		if (Contains(found, source))
			return Fail(response, "\"" + existing + "\" has this Placeholder inside it.");
		obs_data_set_string(mine, S_SHOW, SHOW_EXISTING);
		obs_data_set_string(mine, S_EXISTING, existing.c_str());
	} else if (hasShow) {
		if (show == SHOW_EXISTING)
			return Fail(response, "'existing' has to say which source to show.");
		if (!show.empty()) {
			show = TypeFrom(show);
			if (!obs_source_get_display_name(show.c_str()))
				return Fail(response, "OBS has no source type called \"" + show + "\".");
			if (!Suits(show.c_str()))
				return Fail(response, "A Placeholder can't show \"" + show + "\".");
		}
		obs_data_set_string(mine, S_SHOW, show.c_str());
	}

	for (const auto &size : {std::make_pair("width", S_WIDTH), std::make_pair("height", S_HEIGHT)}) {
		if (!obs_data_has_user_value(request, size.first))
			continue;
		const long long value = obs_data_get_int(request, size.first);
		if (value < 1 || value > 16384)
			return Fail(response, std::string("'") + size.first + "' has to be from 1 to 16384.");
		obs_data_set_int(mine, size.second, value);
	}
	if (obs_data_has_user_value(request, "fit")) {
		const std::string fit = obs_data_get_string(request, "fit");
		if (fit != "auto" && fit != "fill" && fit != "inside" && fit != "stretch")
			return Fail(response, "'fit' has to be auto, fill, inside or stretch.");
		obs_data_set_string(mine, S_FIT, fit.c_str());
	}
	if (obs_data_has_user_value(request, "sound"))
		obs_data_set_bool(mine, S_SOUND, obs_data_get_bool(request, "sound"));
	if (obs_data_has_user_value(request, "label"))
		obs_data_set_string(mine, S_LABEL, obs_data_get_string(request, "label"));

	OBSDataAutoRelease given = obs_data_get_obj(request, "settings");
	OBSDataAutoRelease theirs = given ? ChildSettings(given) : OBSDataAutoRelease(obs_data_create());

	{
		std::lock_guard<std::recursive_mutex> lock(h->modelMutex);
		OBSDataAutoRelease live = obs_source_get_settings(source);
		TakeBack(h);
		ReadLive(h, live);
		const bool hasSettings = !ChildKeys(theirs).empty();
		const char *next = obs_data_has_user_value(mine, S_SHOW) ? obs_data_get_string(mine, S_SHOW)
									 : obs_data_get_string(h->model, S_SHOW);
		if (hasSettings && !IsNewType(next))
			return Fail(response, "'settings' are for something new. Say what with 'show'.");

		obs_data_apply(h->model, mine);
		if (strcmp(obs_data_get_string(h->model, S_SHOW), obs_data_get_string(h->model, S_LOADED)) != 0)
			SwapSettings(h->model);
		obs_data_apply(h->model, theirs);

		// The same values in the real settings, written the way OBS's
		// own request does, so the two can be mixed freely.
		obs_data_apply(mine, theirs);
		obs_source_update(source, mine);
		ReadLive(h, live);
		if (h->settle)
			h->applyNow = true;
	}
	QueueSync(h);
	obs_data_set_bool(response, "success", true);
}

void GetRequest(obs_data_t *request, obs_data_t *response, void *)
{
	OBSSourceAutoRelease source;
	Holder *h = FindHolder(request, response, source);
	if (!h)
		return;
	std::lock_guard<std::recursive_mutex> lock(h->modelMutex);
	OBSDataAutoRelease live = obs_source_get_settings(source);
	TakeBack(h);
	ReadLive(h, live);
	const char *show = obs_data_get_string(h->model, S_SHOW);
	obs_data_set_string(response, "show", show);
	if (strcmp(show, SHOW_EXISTING) == 0)
		obs_data_set_string(response, "existing", obs_data_get_string(h->model, S_EXISTING));
	OBSDataAutoRelease settings = ChildSettings(h->model);
	obs_data_set_obj(response, "settings", settings);
	obs_data_set_int(response, "width", obs_data_get_int(h->model, S_WIDTH));
	obs_data_set_int(response, "height", obs_data_get_int(h->model, S_HEIGHT));
	obs_data_set_string(response, "fit", obs_data_get_string(h->model, S_FIT));
	obs_data_set_bool(response, "sound", obs_data_get_bool(h->model, S_SOUND));
	obs_data_set_string(response, "label", obs_data_get_string(h->model, S_LABEL));
	if (!h->problem.empty())
		obs_data_set_string(response, "problem", h->problem.c_str());
	obs_data_set_bool(response, "success", true);
}

static const char *GetDarkIcon(void *)
{
	return obs_module_file("icons/placeholder-dark.svg");
}
static const char *GetLightIcon(void *)
{
	return obs_module_file("icons/placeholder-light.svg");
}

void Register()
{
	obs_source_info tap = {};
	tap.id = TAP_ID;
	tap.type = OBS_SOURCE_TYPE_INPUT;
	tap.output_flags = OBS_SOURCE_COMPOSITE | OBS_SOURCE_CAP_DISABLED;
	tap.get_name = TapName;
	tap.create = TapCreate;
	tap.destroy = TapDestroy;
	tap.audio_render = TapAudio;
	tap.enum_active_sources = TapEnum;
	tap.enum_all_sources = TapEnum;
	obs_register_source(&tap);

	SourceIcon::Info info = {};
	info.id = SOURCE_ID;
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_AUDIO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_SRGB |
			    OBS_SOURCE_INTERACTION | OBS_SOURCE_CONTROLLABLE_MEDIA;
	info.get_name = GetName;
	info.create = Create;
	info.destroy = Destroy;
	info.update = Update;
	info.load = Load;
	info.save = Save;
	info.get_defaults = GetDefaults;
	info.get_properties = GetProperties;
	info.get_width = GetWidth;
	info.get_height = GetHeight;
	info.video_tick = VideoTick;
	info.video_render = VideoRender;
	info.video_get_color_space = ColorSpace;
	info.enum_active_sources = EnumSources;
	info.enum_all_sources = EnumSources;
	info.mouse_click = MouseClick;
	info.mouse_move = MouseMove;
	info.mouse_wheel = MouseWheel;
	info.focus = Focus;
	info.key_click = KeyClick;
	info.media_play_pause = MediaPlayPause;
	info.media_restart = MediaRestart;
	info.media_stop = MediaStop;
	info.media_next = MediaNext;
	info.media_previous = MediaPrevious;
	info.media_get_duration = MediaDuration;
	info.media_get_time = MediaTime;
	info.media_set_time = MediaSetTime;
	info.media_get_state = MediaState;
	SourceIcon::Register(info, GetDarkIcon, GetLightIcon, OBS_ICON_TYPE_IMAGE);

	blog(LOG_INFO, "[StreamUP] Placeholder source registered");
}

} // namespace Placeholder
} // namespace StreamUP
