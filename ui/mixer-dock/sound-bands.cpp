#include "sound-bands.hpp"

#include "../ui-helpers.hpp"

#include <streamup/ui/gallery-style.hpp>
#include <streamup/ui/kit.hpp>
#include <streamup/ui/labels.hpp>
#include <streamup/ui/mac-inputs.hpp>
#include <streamup/ui/pill-button.hpp>
#include <streamup/ui/search-field.hpp>
#include <streamup/ui/svg-icon.hpp>
#include <streamup/ui/window-chrome.hpp>

#include <obs-module.h>
#include <util/platform.h>

#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QList>
#include <QPainter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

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

// Name that gives way to the controls beside it instead of pushing them out.
class ElidedName : public QLabel {
public:
	explicit ElidedName(const QString &text) : QLabel(text)
	{
		setStyleSheet(su::scale_qss(QString("QLabel{color:%1;font-size:%2px;font-weight:600;background:transparent;}")
						    .arg(su::Colors::TEXT_PRIMARY)
						    .arg(su::Sizes::FONT_SIZE_NORMAL)));
		setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	}
	QSize minimumSizeHint() const override { return {su::S(80), QLabel::minimumSizeHint().height()}; }

protected:
	void paintEvent(QPaintEvent *) override
	{
		const QString shown = fontMetrics().elidedText(text(), Qt::ElideRight, width());
		if (shown != text() && toolTip().isEmpty())
			setToolTip(text());
		QPainter p(this);
		p.setPen(QColor(su::Colors::TEXT_PRIMARY));
		p.drawText(rect(), Qt::AlignLeft | Qt::AlignVCenter, shown);
	}
};

// The band on a -60 to 0 dB line, with a dot for how loud the source is now.
class BandBar : public QWidget {
public:
	BandBar()
	{
		setFixedSize(su::S(190), su::S(20));
		setToolTip(T("Mixer.Bands.LevelTip"));
	}
	void setBand(const SoundBand &band)
	{
		m_band = band;
		m_verdict = BandVerdict::None;
		update();
	}
	void setLevel(std::optional<float> level)
	{
		if (level && m_band.on)
			m_verdict = judgeBand(m_band, *level, m_verdict);
		else
			m_verdict = BandVerdict::None;
		if (level != m_level) {
			m_level = level;
			update();
		}
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing, true);
		p.setPen(Qt::NoPen);
		const qreal dot = su::Sf(10), left = dot / 2, span = width() - dot, mid = height() / 2.0;
		auto x = [&](float db) {
			return left + span * (std::clamp(db, float(kBandFloor), 0.0f) - kBandFloor) / -kBandFloor;
		};
		auto line = [&](qreal from, qreal to, qreal thick, const QColor &colour) {
			p.setBrush(colour);
			p.drawRoundedRect(QRectF(from, mid - thick / 2, to - from, thick), thick / 2, thick / 2);
		};
		line(left, left + span, su::Sf(4), QColor(su::Colors::BG_TERTIARY));
		if (m_band.on)
			line(x(float(m_band.low)), x(float(m_band.high)), su::Sf(8), QColor(su::Colors::PRIMARY_COLOR));
		if (!m_level)
			return;
		const char *colour = m_verdict == BandVerdict::Good   ? su::Colors::COLOR_SUCCESS
				     : m_verdict == BandVerdict::None ? su::Colors::TEXT_SECONDARY
								      : su::Colors::COLOR_DANGER;
		p.setPen(QPen(QColor(su::Colors::BG_PRIMARY), su::Sf(2)));
		p.setBrush(QColor(colour));
		p.drawEllipse(QPointF(x(*m_level), mid), dot / 2, dot / 2);
	}

private:
	SoundBand m_band;
	std::optional<float> m_level;
	BandVerdict m_verdict = BandVerdict::None;
};

// One source in the window. It holds no source reference: the source can be
// deleted, or the collection unloaded, while the window is open. The volume
// meter lets go of its source by itself.
class BandRow : public QWidget {
public:
	const QString uuid;
	const QString name;
	const int order;
	std::function<void(const QString &)> changed;
	std::function<void(BandRow *)> editToggled;

	BandRow(obs_source_t *source, int order_)
		: uuid(QString::fromUtf8(obs_source_get_uuid(source))),
		  name(QString::fromUtf8(obs_source_get_name(source))),
		  order(order_)
	{
		build();
		show(readSoundBand(source));
		m_volmeter = obs_volmeter_create(OBS_FADER_LOG);
		obs_volmeter_add_callback(m_volmeter, &BandRow::onLevels, this);
		obs_volmeter_attach_source(m_volmeter, source);
	}
	~BandRow() override
	{
		obs_volmeter_remove_callback(m_volmeter, &BandRow::onLevels, this);
		obs_volmeter_destroy(m_volmeter);
	}

	void refreshLevel(uint64_t now)
	{
		const auto level = m_tracker.level(now);
		m_level->setText(level ? QStringLiteral("%1 dB").arg(std::lround(*level)) : QString());
		m_bar->setLevel(level);
		if (m_fromNow)
			m_fromNow->setEnabled(level.has_value());
	}
	bool editing() const { return m_details && !m_details->isHidden(); }
	void setEditing(bool on)
	{
		if (on && !m_details)
			buildDetails();
		if (m_details)
			m_details->setVisible(on);
		m_edit->setChecked(on);
	}
	void setLineAbove(bool on)
	{
		m_lineAbove = on;
		update();
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		if (m_lineAbove)
			QPainter(this).fillRect(0, 0, width(), 1, QColor(su::Colors::SEPARATOR));
	}

private:
	static void onLevels(void *data, const float[MAX_AUDIO_CHANNELS], const float peak[MAX_AUDIO_CHANNELS],
			     const float[MAX_AUDIO_CHANNELS])
	{
		static_cast<BandRow *>(data)->m_tracker.add(*std::max_element(peak, peak + MAX_AUDIO_CHANNELS),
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
		return kCustom;
	}

	void show(const SoundBand &band)
	{
		m_band = band;
		{
			const QSignalBlocker block(m_preset);
			m_preset->setCurrentIndex(presetIndex(band));
		}
		showNumbers();
		m_bar->setBand(band);
		m_edit->setVisible(band.on);
	}

	void showNumbers()
	{
		if (!m_details)
			return;
		const QSignalBlocker a(m_low), b(m_high);
		m_low->setValue(m_band.low);
		m_high->setValue(m_band.high);
	}

	void save(const SoundBand &wanted)
	{
		obs_source_t *source = obs_get_source_by_uuid(uuid.toUtf8().constData());
		if (!source)
			return;
		writeSoundBand(source, wanted);
		obs_source_release(source);
		show(wanted);
		if (changed)
			changed(uuid);
	}

	void pickPreset(int index)
	{
		SoundBand band{index > 0, m_band.low, m_band.high};
		if (index > 0 && index < kCustom) {
			band.low = kSoundBandPresets[index - 1].low;
			band.high = kSoundBandPresets[index - 1].high;
		}
		save(band);
		// Own numbers that still equal a preset: keep saying Custom.
		{
			const QSignalBlocker block(m_preset);
			m_preset->setCurrentIndex(index);
		}
		// Custom is asking for the numbers; Off has none.
		if (editToggled && ((index == kCustom && !editing()) || (index == 0 && editing())))
			editToggled(this);
	}

	su::MacSpinBox *makeSpin(const char *nameKey)
	{
		auto *s = new su::MacSpinBox();
		s->setOnCard(true);
		s->setRange(kBandFloor, 0);
		s->setSuffix(QStringLiteral(" dB"));
		s->setFixedWidth(su::S(104));
		s->setKeyboardTracking(false);
		s->setAccessibleName(T(nameKey).arg(name));
		return s;
	}

	void build()
	{
		auto *all = new QVBoxLayout(this);
		all->setContentsMargins(0, su::S(6), 0, su::S(6));
		all->setSpacing(su::S(8));

		auto *top = new QHBoxLayout();
		top->setSpacing(su::S(12));
		m_bar = new BandBar();
		m_level = su::makeLabel(QString(), su::Sizes::FONT_SIZE_SMALL, su::Sizes::FONT_WEIGHT_NORMAL,
					su::Colors::TEXT_MUTED);
		m_level->setFixedWidth(su::S(48));
		m_level->setWordWrap(false);
		m_level->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
		m_level->setToolTip(T("Mixer.Bands.LevelTip"));

		m_preset = new su::MacComboBox();
		m_preset->setOnCard(true);
		m_preset->setFixedWidth(su::S(110));
		m_preset->addItem(T("Mixer.Bands.Off"));
		for (const SoundBandPreset &p : kSoundBandPresets)
			m_preset->addItem(T(p.textKey));
		m_preset->addItem(T("Mixer.Bands.Custom"));
		m_preset->setAccessibleName(T("Mixer.Bands.PresetFor").arg(name));
		// The wheel scrolls the list, it must not change a band on the way past.
		m_preset->setFocusPolicy(Qt::StrongFocus);
		m_preset->installEventFilter(this);

		m_edit = new QPushButton();
		m_edit->setCheckable(true);
		m_edit->setAutoDefault(false);
		m_edit->setCursor(Qt::PointingHandCursor);
		m_edit->setFixedSize(su::S(28), su::S(28));
		m_edit->setIcon(su::svgIcon(QStringLiteral("pencil"), QColor(su::Colors::TEXT_SECONDARY), 16,
					    devicePixelRatioF()));
		m_edit->setIconSize(QSize(su::S(16), su::S(16)));
		m_edit->setStyleSheet(su::scale_qss(
			QString("QPushButton{background:transparent;border:none;border-radius:8px;padding:0px;"
				"min-width:0px;min-height:0px;}"
				"QPushButton:hover,QPushButton:checked,QPushButton:focus{background:%1;}")
				.arg(su::Colors::BG_TERTIARY)));
		m_edit->setToolTip(T("Mixer.Bands.Edit"));
		m_edit->setAccessibleName(T("Mixer.Bands.EditFor").arg(name));
		QSizePolicy keep = m_edit->sizePolicy();
		keep.setRetainSizeWhenHidden(true); // the columns stay put
		m_edit->setSizePolicy(keep);

		top->addWidget(new ElidedName(name), 1);
		top->addWidget(m_bar);
		top->addWidget(m_level);
		top->addWidget(m_preset);
		top->addWidget(m_edit);
		all->addLayout(top);

		QObject::connect(m_preset, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
				 [this](int index) { pickPreset(index); });
		QObject::connect(m_edit, &QPushButton::clicked, this, [this]() {
			if (editToggled)
				editToggled(this);
		});
	}

	// The line with the numbers, made the first time it is wanted: most rows
	// never need it, and there can be a hundred rows.
	void buildDetails()
	{
		m_details = new QWidget();
		auto *line = new QHBoxLayout(m_details);
		line->setContentsMargins(0, 0, 0, su::S(4));
		line->setSpacing(su::S(8));
		m_low = makeSpin("Mixer.Bands.LowFor");
		m_high = makeSpin("Mixer.Bands.HighFor");
		m_fromNow = new su::PillButton(T("Mixer.Bands.FromNow"), "outline");
		m_fromNow->setToolTip(T("Mixer.Bands.FromNowTip"));
		m_fromNow->setAutoDefault(false);
		m_fromNow->setEnabled(false);
		auto caption = [](const char *key) {
			QLabel *l = su::makeLabel(T(key), su::Sizes::FONT_SIZE_SMALL, su::Sizes::FONT_WEIGHT_NORMAL,
						  su::Colors::TEXT_SECONDARY);
			l->setWordWrap(false);
			return l;
		};
		line->addWidget(caption("Mixer.Bands.Low"));
		line->addWidget(m_low);
		line->addSpacing(su::S(8));
		line->addWidget(caption("Mixer.Bands.High"));
		line->addWidget(m_high);
		line->addStretch(1);
		line->addWidget(m_fromNow);
		layout()->addWidget(m_details);
		showNumbers();

		// The end being edited wins; the other one makes room.
		QObject::connect(m_low, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int value) {
			const int low = std::min(value, -kBandMinWidth);
			save({true, low, std::max(m_band.high, low + kBandMinWidth)});
		});
		QObject::connect(m_high, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int value) {
			const int high = std::max(value, kBandFloor + kBandMinWidth);
			save({true, std::min(m_band.low, high - kBandMinWidth), high});
		});
		QObject::connect(m_fromNow, &QPushButton::clicked, this, [this]() {
			if (const auto level = m_tracker.level(os_gettime_ns()))
				save(soundBandAround(*level));
		});
	}

	bool eventFilter(QObject *watched, QEvent *event) override
	{
		if (watched == m_preset && event->type() == QEvent::Wheel) {
			event->ignore();
			return true;
		}
		return QWidget::eventFilter(watched, event);
	}

	static constexpr int kCustom = int(kSoundBandPresets.size()) + 1;

	obs_volmeter_t *m_volmeter = nullptr;
	LevelTracker m_tracker;
	SoundBand m_band;
	BandBar *m_bar = nullptr;
	QLabel *m_level = nullptr;
	su::MacComboBox *m_preset = nullptr;
	QPushButton *m_edit = nullptr;
	QWidget *m_details = nullptr;
	su::MacSpinBox *m_low = nullptr;
	su::MacSpinBox *m_high = nullptr;
	su::PillButton *m_fromNow = nullptr;
	bool m_lineAbove = false;
};

// The search box and the groups of rows. Sources with a band come first, then
// the ones on now. The rest are folded away, and only get rows and meters once
// they are asked for: a big collection has a hundred of them.
class BandList : public QWidget {
public:
	BandList(const QStringList &uuids, std::function<void(const QString &)> changed) : m_changed(std::move(changed))
	{
		auto *v = new QVBoxLayout(this);
		v->setContentsMargins(0, 0, 0, 0);
		v->setSpacing(su::S(8));

		auto *search = new su::SearchField();
		search->setPlaceholderText(T("Mixer.Bands.Search"));
		search->setAccessibleName(T("Mixer.Bands.Search"));
		search->setVisible(uuids.size() > 8);
		v->addWidget(search);

		const char *titles[kGroups] = {"Mixer.Bands.GroupSet", "Mixer.Bands.GroupNow", "Mixer.Bands.GroupRest"};
		for (int i = 0; i < kGroups; i++) {
			Group &g = m_groups[i];
			g.title = T(titles[i]);
			g.header = new QPushButton();
			g.header->setFlat(true);
			g.header->setAutoDefault(false);
			g.header->setStyleSheet(su::scale_qss(
				QString("QPushButton{color:%1;background:transparent;border:none;text-align:left;"
					"font-size:13px;font-weight:600;padding:6px 2px 2px 2px;}")
					.arg(su::Colors::TEXT_SECONDARY)));
			g.card = new QFrame();
			g.card->setObjectName(QStringLiteral("card"));
			g.card->setStyleSheet(su::cardStyle());
			g.card->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
			g.rows = new QVBoxLayout(g.card);
			g.rows->setContentsMargins(su::S(16), su::S(4), su::S(10), su::S(4));
			g.rows->setSpacing(0);
			v->addWidget(g.header);
			v->addWidget(g.card);
		}
		m_none = su::makeLabel(T("Mixer.Bands.NoMatch"), su::Sizes::FONT_SIZE_NORMAL,
				       su::Sizes::FONT_WEIGHT_NORMAL, su::Colors::TEXT_MUTED);
		v->addWidget(m_none);

		for (const QString &uuid : uuids) {
			obs_source_t *source = obs_get_source_by_uuid(uuid.toUtf8().constData());
			if (!source)
				continue;
			const int group = readSoundBand(source).on ? 0 : obs_source_active(source) && obs_source_audio_active(source) ? 1
											 : kRest;
			m_groups[group].waiting << Waiting{uuid, QString::fromUtf8(obs_source_get_name(source)),
							    int(m_groups[group].waiting.size())};
			obs_source_release(source);
		}
		const bool above = !m_groups[0].waiting.isEmpty() || !m_groups[1].waiting.isEmpty();
		// Nothing above it, or only a handful: no point folding.
		m_restOpen = !above || m_groups[kRest].waiting.size() <= 5;
		Group &rest = m_groups[kRest];
		rest.header->setCursor(Qt::PointingHandCursor);
		QObject::connect(rest.header, &QPushButton::clicked, this, [this]() {
			m_restOpen = !m_restOpen;
			apply();
			refit();
		});
		QObject::connect(search, &QLineEdit::textChanged, this, [this](const QString &text) {
			m_filter = text.trimmed();
			apply();
		});
		m_more = new QTimer(this);
		m_more->setSingleShot(true);
		QObject::connect(m_more, &QTimer::timeout, this, [this]() { apply(); });
		apply();

		auto *timer = new QTimer(this);
		QObject::connect(timer, &QTimer::timeout, this, [this]() {
			const uint64_t now = os_gettime_ns();
			for (BandRow *row : std::as_const(m_rows)) {
				if (row->isVisible())
					row->refreshLevel(now);
			}
		});
		timer->start(250);
	}

private:
	static constexpr int kGroups = 3;
	static constexpr int kRest = 2;
	static constexpr int kAtOnce = 8;
	struct Waiting {
		QString uuid;
		QString name;
		int order;
	};
	struct Group {
		QString title;
		QPushButton *header = nullptr;
		QFrame *card = nullptr;
		QVBoxLayout *rows = nullptr;
		QList<Waiting> waiting; // still without a row
		QList<BandRow *> made;  // in order
	};

	bool matches(const QString &name) const
	{
		return m_filter.isEmpty() || name.contains(m_filter, Qt::CaseInsensitive);
	}

	// Gives a few of the waiting sources that match their rows. A row costs
	// enough that a hundred in one go would freeze OBS. Returns how many
	// matching ones are still waiting.
	int makeRows(Group &g, int &budget)
	{
		int left = 0;
		for (int i = 0; i < g.waiting.size();) {
			if (!matches(g.waiting[i].name)) {
				i++;
				continue;
			}
			if (budget <= 0) {
				left++;
				i++;
				continue;
			}
			const Waiting w = g.waiting.takeAt(i);
			obs_source_t *source = obs_get_source_by_uuid(w.uuid.toUtf8().constData());
			if (!source)
				continue;
			budget--;
			addRow(g, new BandRow(source, w.order));
			obs_source_release(source);
		}
		return left;
	}

	void addRow(Group &g, BandRow *row)
	{
		row->changed = m_changed;
		row->editToggled = [this](BandRow *which) {
			const bool open = !which->editing();
			for (BandRow *other : std::as_const(m_rows))
				if (other->editing())
					other->setEditing(false);
			which->setEditing(open);
			refit();
		};
		const auto at = std::find_if(g.made.cbegin(), g.made.cend(),
					     [row](const BandRow *other) { return other->order > row->order; });
		const int index = int(at - g.made.cbegin());
		g.rows->insertWidget(index, row);
		g.made.insert(index, row);
		m_rows << row;
	}

	void apply()
	{
		const bool searching = !m_filter.isEmpty();
		const bool restShown = searching || m_restOpen;
		int budget = kAtOnce, found = 0;
		bool more = false;
		for (int i = 0; i < kGroups; i++) {
			Group &g = m_groups[i];
			const bool open = i != kRest || restShown;
			int left = int(g.waiting.size());
			if (open) {
				left = makeRows(g, budget);
				more = more || left > 0;
			}
			int shown = 0;
			for (BandRow *row : std::as_const(g.made)) {
				const bool match = matches(row->name);
				row->setVisible(match);
				if (match)
					row->setLineAbove(shown++ > 0);
			}
			const int count = shown + left;
			found += count;
			g.header->setVisible(count > 0);
			g.card->setVisible(shown > 0 && open);
			QString text = QStringLiteral("%1 (%2)").arg(g.title).arg(count);
			if (i == kRest && !searching)
				text.prepend(m_restOpen ? QStringLiteral("\u25BE  ") : QStringLiteral("\u25B8  "));
			g.header->setText(text);
			g.header->setEnabled(i == kRest && !searching);
		}
		m_none->setVisible(found == 0);
		if (more)
			m_more->start(0);
		else
			m_more->stop();
	}

	void refit() { kit::FitToContent(window(), kWindowWidth); }

public:
	static constexpr int kWindowWidth = 760;

private:
	std::function<void(const QString &)> m_changed;
	Group m_groups[kGroups];
	QList<BandRow *> m_rows;
	QLabel *m_none = nullptr;
	QTimer *m_more = nullptr;
	QString m_filter;
	bool m_restOpen = false;
};

} // namespace

QWidget *openSoundBandsWindow(QWidget *parent, const QStringList &uuids, std::function<void(const QString &)> changed)
{
	auto shell = su::makeWindow(T("Mixer.Bands.Title"), QString(), parent, /*brandFooter=*/false);
	QVBoxLayout *body = kit::ScrollingBody(shell.content);

	auto *intro = su::makeLabel(T(uuids.isEmpty() ? "Mixer.Bands.Empty" : "Mixer.Bands.Intro"),
				    su::Sizes::FONT_SIZE_NORMAL, su::Sizes::FONT_WEIGHT_NORMAL,
				    su::Colors::TEXT_SECONDARY);
	body->addWidget(intro);
	if (!uuids.isEmpty())
		body->addWidget(new BandList(uuids, std::move(changed)));
	body->addStretch(1);

	auto *done = new su::PillButton(T("UI.Button.Done"), "primary");
	shell.footerButtons->addWidget(done);
	QObject::connect(done, &QPushButton::clicked, shell.dialog, &QDialog::close);

	kit::FitToContent(shell.dialog, BandList::kWindowWidth);
	shell.dialog->show();
	return shell.dialog;
}

} // namespace Mixer
} // namespace StreamUP
