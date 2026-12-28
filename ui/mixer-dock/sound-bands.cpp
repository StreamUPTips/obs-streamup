#include "sound-bands.hpp"

#include "../ui-helpers.hpp"

#include <streamup/ui/gallery-style.hpp>
#include <streamup/ui/kit.hpp>
#include <streamup/ui/labels.hpp>
#include <streamup/ui/mac-inputs.hpp>
#include <streamup/ui/pill-button.hpp>
#include <streamup/ui/window-chrome.hpp>

#include <obs-module.h>
#include <util/platform.h>

#include <QLabel>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <vector>

namespace su = StreamUP::UIStyles;
namespace kit = StreamUP::Kit;

namespace StreamUP {
namespace Mixer {

namespace {

constexpr const char *kKeyOn = "streamup_sound_band";
constexpr const char *kKeyLow = "streamup_sound_band_low";
constexpr const char *kKeyHigh = "streamup_sound_band_high";

constexpr float kSilence = -55.0f;
constexpr float kNothing = -std::numeric_limits<float>::infinity();
constexpr int kEnoughSlots = 5; // half a second of sound
constexpr float kStickiness = 0.5f;

QString T(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

SoundBand cleaned(SoundBand band)
{
	band.low = std::clamp(band.low, kBandFloor, -kBandMinWidth);
	band.high = std::clamp(band.high, band.low + kBandMinWidth, 0);
	return band;
}

} // namespace

SoundBand readSoundBand(obs_source_t *source)
{
	SoundBand band;
	obs_data_t *priv = obs_source_get_private_settings(source);
	if (obs_data_get_bool(priv, kKeyOn)) {
		band.on = true;
		band.low = int(obs_data_get_int(priv, kKeyLow));
		band.high = int(obs_data_get_int(priv, kKeyHigh));
		band = cleaned(band);
	}
	obs_data_release(priv);
	return band;
}

void writeSoundBand(obs_source_t *source, const SoundBand &band)
{
	obs_data_t *priv = obs_source_get_private_settings(source);
	if (band.on) {
		const SoundBand b = cleaned(band);
		obs_data_set_bool(priv, kKeyOn, true);
		obs_data_set_int(priv, kKeyLow, b.low);
		obs_data_set_int(priv, kKeyHigh, b.high);
	} else {
		obs_data_erase(priv, kKeyOn);
		obs_data_erase(priv, kKeyLow);
		obs_data_erase(priv, kKeyHigh);
	}
	obs_data_release(priv);
}

SoundBand soundBandAround(float level)
{
	const int middle = int(std::lround(level));
	return cleaned({true, middle - 5, middle + 5});
}

void LevelTracker::advance(uint64_t ts)
{
	const uint64_t slot = ts / kSlotNs;
	if (slot <= m_slot)
		return;
	if (m_slot == 0 || slot - m_slot >= kSlots) {
		m_slots.fill(kNothing);
	} else {
		for (uint64_t s = m_slot + 1; s <= slot; s++)
			m_slots[s % kSlots] = kNothing;
	}
	m_slot = slot;
}

void LevelTracker::add(float peakDb, uint64_t ts)
{
	std::lock_guard<std::mutex> lock(m_mutex);
	advance(ts);
	float &slot = m_slots[m_slot % kSlots];
	if (peakDb > slot) // also false for NaN
		slot = std::min(peakDb, 0.0f);
}

std::optional<float> LevelTracker::level(uint64_t ts)
{
	std::array<float, kSlots> heard;
	int count = 0;
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		if (m_slot == 0)
			return std::nullopt;
		advance(ts);
		for (float v : m_slots) {
			if (v > kSilence)
				heard[count++] = v;
		}
	}
	if (count < kEnoughSlots)
		return std::nullopt;
	const int at = (count - 1) * 4 / 5;
	std::nth_element(heard.begin(), heard.begin() + at, heard.begin() + count);
	return heard[at];
}

BandVerdict judgeBand(const SoundBand &band, float level, BandVerdict previous)
{
	const float high = float(band.high) + (previous == BandVerdict::Loud ? -kStickiness : kStickiness);
	const float low = float(band.low) + (previous == BandVerdict::Quiet ? kStickiness : -kStickiness);
	if (level > high)
		return BandVerdict::Loud;
	if (level < low)
		return BandVerdict::Quiet;
	return BandVerdict::Good;
}

namespace {

// One source in the window. It holds no source reference: the source can be
// deleted, or the collection unloaded, while the window is open. The volume
// meter lets go of its source by itself.
struct BandRow {
	QString uuid;
	obs_volmeter_t *volmeter = nullptr;
	LevelTracker tracker;

	QLabel *level = nullptr;
	su::MacComboBox *preset = nullptr;
	su::MacSpinBox *low = nullptr;
	su::MacSpinBox *high = nullptr;
	su::PillButton *fromNow = nullptr;

	explicit BandRow(obs_source_t *source) : uuid(QString::fromUtf8(obs_source_get_uuid(source)))
	{
		volmeter = obs_volmeter_create(OBS_FADER_LOG);
		obs_volmeter_add_callback(volmeter, &BandRow::onLevels, this);
		obs_volmeter_attach_source(volmeter, source);
	}
	~BandRow()
	{
		obs_volmeter_remove_callback(volmeter, &BandRow::onLevels, this);
		obs_volmeter_destroy(volmeter);
	}
	BandRow(const BandRow &) = delete;
	BandRow &operator=(const BandRow &) = delete;

	static void onLevels(void *data, const float[MAX_AUDIO_CHANNELS], const float peak[MAX_AUDIO_CHANNELS],
			     const float[MAX_AUDIO_CHANNELS])
	{
		static_cast<BandRow *>(data)->tracker.add(*std::max_element(peak, peak + MAX_AUDIO_CHANNELS),
							  os_gettime_ns());
	}

	// 0 = off, 1.. = the presets, last = the person's own numbers.
	static int presetIndex(const SoundBand &band)
	{
		if (!band.on)
			return 0;
		for (size_t i = 0; i < kSoundBandPresets.size(); i++) {
			if (band.low == kSoundBandPresets[i].low && band.high == kSoundBandPresets[i].high)
				return int(i) + 1;
		}
		return int(kSoundBandPresets.size()) + 1;
	}

	void show(const SoundBand &band)
	{
		const QSignalBlocker a(preset), b(low), c(high);
		preset->setCurrentIndex(presetIndex(band));
		low->setValue(band.low);
		high->setValue(band.high);
		low->setVisible(band.on);
		high->setVisible(band.on);
	}
};

using Rows = std::vector<std::unique_ptr<BandRow>>;

} // namespace

QWidget *openSoundBandsWindow(QWidget *parent, std::function<void(const QString &)> changed)
{
	auto shell = su::makeWindow(T("Mixer.Bands.Title"), QString(), parent, /*brandFooter=*/false);
	QVBoxLayout *body = kit::ScrollingBody(shell.content);

	auto *intro = su::makeLabel(T("Mixer.Bands.Intro"), su::Sizes::FONT_SIZE_NORMAL, su::Sizes::FONT_WEIGHT_NORMAL,
				    su::Colors::TEXT_SECONDARY);
	intro->setWordWrap(true);
	body->addWidget(intro);

	// Owned by the window, so the meters stop before its widgets go.
	auto rows = std::make_shared<Rows>();
	struct Found {
		QString name;
		obs_source_t *source;
	};
	std::vector<Found> found;
	obs_enum_sources(
		[](void *data, obs_source_t *source) {
			if (!obs_source_removed(source) && (obs_source_get_output_flags(source) & OBS_SOURCE_AUDIO)) {
				if (obs_source_t *ref = obs_source_get_ref(source))
					static_cast<std::vector<Found> *>(data)->push_back(
						{QString::fromUtf8(obs_source_get_name(ref)), ref});
			}
			return true;
		},
		&found);
	std::sort(found.begin(), found.end(),
		  [](const Found &a, const Found &b) { return a.name.localeAwareCompare(b.name) < 0; });

	auto *list = new kit::RowList();
	for (const Found &f : found) {
		auto owned = std::make_unique<BandRow>(f.source);
		BandRow *row = owned.get();
		const SoundBand band = readSoundBand(f.source);
		obs_source_release(f.source);

		row->level = su::makeLabel(QString(), su::Sizes::FONT_SIZE_SMALL, su::Sizes::FONT_WEIGHT_NORMAL,
					   su::Colors::TEXT_MUTED);
		row->level->setFixedWidth(su::S(56));
		row->level->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
		row->level->setToolTip(T("Mixer.Bands.LevelTip"));

		row->preset = new su::MacComboBox();
		row->preset->setOnCard(true);
		row->preset->setFixedWidth(su::S(110));
		row->preset->addItem(T("Mixer.Bands.Off"));
		for (const SoundBandPreset &p : kSoundBandPresets)
			row->preset->addItem(T(p.textKey));
		row->preset->addItem(T("Mixer.Bands.Custom"));
		row->preset->setAccessibleName(T("Mixer.Bands.PresetFor").arg(f.name));
		su::makeComboAnimated(row->preset);

		auto spin = [&f](const char *nameKey) {
			auto *s = new su::MacSpinBox();
			s->setOnCard(true);
			s->setRange(kBandFloor, 0);
			s->setSuffix(QStringLiteral(" dB"));
			s->setFixedWidth(su::S(104));
			s->setKeyboardTracking(false);
			// Hidden while the band is off; the columns stay put.
			QSizePolicy keep = s->sizePolicy();
			keep.setRetainSizeWhenHidden(true);
			s->setSizePolicy(keep);
			s->setAccessibleName(T(nameKey).arg(f.name));
			s->setToolTip(T(nameKey).arg(f.name));
			return s;
		};
		row->low = spin("Mixer.Bands.LowFor");
		row->high = spin("Mixer.Bands.HighFor");
		row->fromNow = new su::PillButton(T("Mixer.Bands.FromNow"), "outline");
		row->fromNow->setToolTip(T("Mixer.Bands.FromNowTip"));
		row->fromNow->setAutoDefault(false);
		row->fromNow->setEnabled(false);
		row->show(band);

		auto save = [row, changed](const SoundBand &wanted) {
			obs_source_t *source = obs_get_source_by_uuid(row->uuid.toUtf8().constData());
			if (!source)
				return;
			writeSoundBand(source, wanted);
			obs_source_release(source);
			row->show(wanted);
			if (changed)
				changed(row->uuid);
		};
		QObject::connect(row->preset, QOverload<int>::of(&QComboBox::currentIndexChanged), shell.dialog,
				 [row, save](int index) {
					 SoundBand b{index > 0, row->low->value(), row->high->value()};
					 if (index > 0 && index <= int(kSoundBandPresets.size())) {
						 b.low = kSoundBandPresets[index - 1].low;
						 b.high = kSoundBandPresets[index - 1].high;
					 }
					 save(b);
					 // Own numbers that still equal a preset: keep saying Custom.
					 const QSignalBlocker block(row->preset);
					 row->preset->setCurrentIndex(index);
				 });
		// The end being edited wins; the other one makes room.
		QObject::connect(row->low, QOverload<int>::of(&QSpinBox::valueChanged), shell.dialog,
				 [row, save](int value) {
					 const int low = std::min(value, -kBandMinWidth);
					 save({true, low, std::max(row->high->value(), low + kBandMinWidth)});
				 });
		QObject::connect(row->high, QOverload<int>::of(&QSpinBox::valueChanged), shell.dialog,
				 [row, save](int value) {
					 const int high = std::max(value, kBandFloor + kBandMinWidth);
					 save({true, std::min(row->low->value(), high - kBandMinWidth), high});
				 });
		QObject::connect(row->fromNow, &QPushButton::clicked, shell.dialog, [row, save]() {
			if (const auto level = row->tracker.level(os_gettime_ns()))
				save(soundBandAround(*level));
		});

		const QString shown = f.name.size() > 28 ? f.name.left(27) + QChar(0x2026) : f.name;
		QWidget *line = list->addRow(shown, QString(),
					     {row->level, row->preset, row->low, row->high, row->fromNow});
		if (shown != f.name)
			line->setToolTip(f.name);
		rows->push_back(std::move(owned));
	}

	if (rows->empty()) {
		delete list;
		body->addWidget(su::makeLabel(T("Mixer.Bands.Empty"), su::Sizes::FONT_SIZE_NORMAL,
					      su::Sizes::FONT_WEIGHT_NORMAL, su::Colors::TEXT_MUTED));
	} else {
		body->addWidget(list);
	}
	body->addStretch(1);

	auto *timer = new QTimer(shell.dialog);
	QObject::connect(timer, &QTimer::timeout, shell.dialog, [rows]() {
		const uint64_t now = os_gettime_ns();
		for (const auto &row : *rows) {
			const auto level = row->tracker.level(now);
			row->level->setText(level ? QStringLiteral("%1 dB").arg(std::lround(*level)) : QString());
			row->fromNow->setEnabled(level.has_value());
		}
	});
	timer->start(250);

	auto *done = new su::PillButton(T("UI.Button.Done"), "primary");
	shell.footerButtons->addWidget(done);
	QObject::connect(done, &QPushButton::clicked, shell.dialog, &QDialog::close);

	kit::FitToContent(shell.dialog, 860);
	shell.dialog->show();
	return shell.dialog;
}

} // namespace Mixer
} // namespace StreamUP
