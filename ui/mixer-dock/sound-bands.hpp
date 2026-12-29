#pragma once

// Sound bands: the range you want a source's sound to sit in. The StreamUP
// Mixer marks it on the meter and says when the source is too loud or too
// quiet. Kept in the source's private settings, next to OBS's own mixer flags,
// so it follows the source through tabs and is saved with the scene collection.

#include <obs.h>

#include <QString>
#include <QStringList>
#include <QWidget>

#include <array>
#include <functional>
#include <mutex>
#include <optional>

namespace StreamUP {
namespace Mixer {

struct SoundBand {
	bool on = false;
	int low = -20;  // dB
	int high = -9; // dB

	bool operator==(const SoundBand &o) const { return on == o.on && (!on || (low == o.low && high == o.high)); }
	bool operator!=(const SoundBand &o) const { return !(*this == o); }
};

struct SoundBandPreset {
	const char *textKey;
	int low;
	int high;
};

constexpr int kBandFloor = -60;
constexpr int kBandMinWidth = 3;

// Starting points. Voice is the yellow part of OBS's own meter, which is where
// OBS says speech should peak; the rest sit under it.
constexpr std::array<SoundBandPreset, 4> kSoundBandPresets = {{{"Mixer.Bands.Voice", -20, -9},
							       {"Mixer.Bands.Alerts", -26, -15},
							       {"Mixer.Bands.Game", -32, -20},
							       {"Mixer.Bands.Music", -40, -28}}};

SoundBand readSoundBand(obs_source_t *source);
void writeSoundBand(obs_source_t *source, const SoundBand &band);
// A band centred on how loud the source is now.
SoundBand soundBandAround(float level);

enum class BandVerdict { None, Quiet, Good, Loud };

// How loud a source has been over the last few seconds: its louder moments,
// so one bang does not count as too loud and a breath does not count as too
// quiet. Silence is ignored, and all silence gives no answer.
class LevelTracker {
public:
	void add(float peakDb, uint64_t ts); // any thread
	std::optional<float> level(uint64_t ts);

private:
	static constexpr int kSlots = 30;
	static constexpr uint64_t kSlotNs = 100000000ULL;
	void advance(uint64_t ts);

	std::mutex m_mutex;
	std::array<float, kSlots> m_slots{};
	uint64_t m_slot = 0; // number of the newest slot, 0 = nothing yet
};

// The previous verdict makes the edges a little sticky, so a source sitting on
// one does not flicker.
BandVerdict judgeBand(const SoundBand &band, float level, BandVerdict previous);

// The window that lists these audio sources with their bands. changed(uuid)
// runs after each edit; edits apply straight away.
QWidget *openSoundBandsWindow(QWidget *parent, const QStringList &uuids,
			      std::function<void(const QString &uuid)> changed);

} // namespace Mixer
} // namespace StreamUP
