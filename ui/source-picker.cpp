#include "source-picker.hpp"

#include <streamup/ui/gallery-style.hpp>
#include <streamup/ui/labels.hpp>
#include <streamup/ui/pill-button.hpp>
#include <streamup/ui/search-field.hpp>
#include <streamup/ui/segmented-control.hpp>
#include <streamup/ui/ui-scrollbar.hpp>
#include <streamup/ui/window-chrome.hpp>

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <util/platform.h>

#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QListWidget>
#include <QPainter>
#include <QPointer>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

#ifndef _WIN32
#include <dlfcn.h>
#endif

namespace su = StreamUP::UIStyles;

namespace StreamUP {
namespace SourcePicker {

namespace {

QString Tr(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

enum Role {
	RoleName = Qt::UserRole + 1, // empty on a heading
	RoleDetail,                  // its type, or why it can't be chosen
	RoleScene,
};

// Icon, name, and what it is on the right.
class Row : public QStyledItemDelegate {
public:
	using QStyledItemDelegate::QStyledItemDelegate;

	QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &index) const override
	{
		return QSize(0, su::S(index.data(RoleName).toString().isEmpty() ? 28 : 32));
	}

	void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override
	{
		QStyleOptionViewItem o(option);
		initStyleOption(&o, index);
		p->save();
		p->setRenderHint(QPainter::Antialiasing, true);

		const QRect row = o.rect.adjusted(su::S(4), 0, -su::S(4), 0);
		const QString name = index.data(RoleName).toString();
		const bool heading = name.isEmpty();
		const bool enabled = index.flags().testFlag(Qt::ItemIsEnabled);
		const bool selected = enabled && o.state.testFlag(QStyle::State_Selected);
		if (enabled && (selected || o.state.testFlag(QStyle::State_MouseOver))) {
			p->setPen(Qt::NoPen);
			QColor hover(su::Colors::TEXT_PRIMARY);
			hover.setAlpha(18);
			p->setBrush(selected ? QColor(su::Colors::PRIMARY_COLOR) : hover);
			p->drawRoundedRect(QRectF(row).adjusted(0, 1, 0, -1), su::S(8), su::S(8));
		}

		QFont font = o.font;
		font.setPixelSize(su::S(heading ? 11 : 13));
		font.setWeight(heading ? QFont::DemiBold : QFont::Medium);
		QRect text = row.adjusted(su::S(10), 0, -su::S(10), 0);
		if (heading) {
			p->setFont(font);
			p->setPen(QColor(su::Colors::TEXT_MUTED));
			p->drawText(text, Qt::AlignVCenter | Qt::AlignLeft, index.data(Qt::DisplayRole).toString());
			p->restore();
			return;
		}

		const int side = su::S(16);
		p->setOpacity(enabled ? 1.0 : 0.45);
		index.data(Qt::DecorationRole)
			.value<QIcon>()
			.paint(p, QRect(text.left(), text.center().y() - side / 2 + 1, side, side), Qt::AlignCenter,
			       selected ? QIcon::Selected : QIcon::Normal);
		text.setLeft(text.left() + side + su::S(10));

		// The name gets the room it needs; what it is takes the rest.
		QFont detailFont = font;
		detailFont.setPixelSize(su::S(11));
		const QString detail = index.data(RoleDetail).toString();
		const int gap = su::S(14);
		const int detailWidth = std::min(QFontMetrics(detailFont).horizontalAdvance(detail) + 2, text.width() / 2);
		const int nameWidth = text.width() - (detail.isEmpty() ? 0 : detailWidth + gap);

		p->setFont(font);
		p->setPen(selected ? QColor("#ffffff") : QColor(su::Colors::TEXT_PRIMARY));
		p->drawText(QRect(text.left(), text.top(), nameWidth, text.height()), Qt::AlignVCenter | Qt::AlignLeft,
			    QFontMetrics(font).elidedText(name, Qt::ElideRight, nameWidth));
		p->setOpacity(1.0);
		p->setFont(detailFont);
		p->setPen(selected ? QColor("#ffffff") : QColor(su::Colors::TEXT_MUTED));
		p->drawText(QRect(text.right() - detailWidth, text.top(), detailWidth, text.height()),
			    Qt::AlignVCenter | Qt::AlignRight,
			    QFontMetrics(detailFont).elidedText(detail, Qt::ElideRight, detailWidth));
		p->restore();
	}
};

// Up and Down move through the list while you carry on typing.
class ListKeys : public QObject {
public:
	ListKeys(QObject *parent, QListWidget *list) : QObject(parent), m_list(list) {}

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		if (event->type() == QEvent::KeyPress) {
			const int key = static_cast<QKeyEvent *>(event)->key();
			if (key == Qt::Key_Up || key == Qt::Key_Down || key == Qt::Key_PageUp ||
			    key == Qt::Key_PageDown) {
				QCoreApplication::sendEvent(m_list, event);
				return true;
			}
		}
		return QObject::eventFilter(watched, event);
	}

private:
	QListWidget *m_list;
};

bool CanPick(const QListWidgetItem *item)
{
	return item && !item->isHidden() && item->flags().testFlag(Qt::ItemIsEnabled) &&
	       !item->data(RoleName).toString().isEmpty();
}

// In the window's own text colour, and white on the chosen row.
QIcon Repaint(const QIcon &icon)
{
	QIcon out;
	for (const auto &[mode, colour] : {std::make_pair(QIcon::Normal, QColor(su::Colors::TEXT_PRIMARY)),
					   std::make_pair(QIcon::Selected, QColor(Qt::white))}) {
		for (int size : {16, 24, 32, 48}) {
			QPixmap picture = icon.pixmap(QSize(size, size));
			if (picture.isNull())
				continue;
			QPainter p(&picture);
			p.setCompositionMode(QPainter::CompositionMode_SourceIn);
			p.fillRect(picture.rect(), colour);
			p.end();
			out.addPixmap(picture, mode);
		}
	}
	return out;
}

// A source's own icon came with OBS 32.2, so look it up rather than link it.
QIcon OwnIcon(const char *id)
{
	using DarkIcon = const char *(*)(const char *);
#ifdef _WIN32
	static void *libobs = os_dlopen("obs");
	static const auto find = reinterpret_cast<DarkIcon>(libobs ? os_dlsym(libobs, "obs_source_get_dark_icon")
								   : nullptr);
#else
	static const auto find = reinterpret_cast<DarkIcon>(dlsym(RTLD_DEFAULT, "obs_source_get_dark_icon"));
#endif
	const char *path = find ? find(id) : nullptr;
	const QIcon icon = path ? QIcon(QString::fromUtf8(path)) : QIcon();
	bfree(const_cast<char *>(path));
	return icon;
}

const char *ThemeIcon(obs_icon_type type)
{
	switch (type) {
	case OBS_ICON_TYPE_IMAGE:
		return "imageIcon";
	case OBS_ICON_TYPE_COLOR:
		return "colorIcon";
	case OBS_ICON_TYPE_SLIDESHOW:
		return "slideshowIcon";
	case OBS_ICON_TYPE_AUDIO_INPUT:
		return "audioInputIcon";
	case OBS_ICON_TYPE_AUDIO_OUTPUT:
		return "audioOutputIcon";
	case OBS_ICON_TYPE_DESKTOP_CAPTURE:
		return "desktopCapIcon";
	case OBS_ICON_TYPE_WINDOW_CAPTURE:
		return "windowCapIcon";
	case OBS_ICON_TYPE_GAME_CAPTURE:
		return "gameCapIcon";
	case OBS_ICON_TYPE_CAMERA:
		return "cameraIcon";
	case OBS_ICON_TYPE_TEXT:
		return "textIcon";
	case OBS_ICON_TYPE_MEDIA:
		return "mediaIcon";
	case OBS_ICON_TYPE_BROWSER:
		return "browserIcon";
	case OBS_ICON_TYPE_PROCESS_AUDIO_OUTPUT:
		return "audioProcessOutputIcon";
	default:
		return "defaultIcon";
	}
}

} // namespace

QIcon IconFor(const char *id, bool scene, bool group)
{
	const obs_icon_type type = scene || group ? OBS_ICON_TYPE_UNKNOWN : obs_source_get_icon_type(id);
	if (type == OBS_ICON_TYPE_CUSTOM) {
		const QIcon own = OwnIcon(id);
		if (!own.isNull())
			return Repaint(own);
	}
	auto *window = static_cast<QWidget *>(obs_frontend_get_main_window());
	const char *name = scene ? "sceneIcon" : group ? "groupIcon" : ThemeIcon(type);
	return window ? Repaint(window->property(name).value<QIcon>()) : QIcon();
}

QDialog *Open(QWidget *parent, const Options &options, std::function<void(const QString &)> onPicked)
{
	auto shell = su::makeWindow(options.title, QString(), parent, /*brandFooter=*/false,
				    QStringLiteral("StreamUP"), {}, /*popup=*/true);
	su::ShadowDialog *window = shell.dialog;
	window->setResizable(true);
	// It opens over a properties window, so give it an edge of its own.
	for (QObject *child : window->children())
		if (auto *card = dynamic_cast<su::RoundedContainer *>(child))
			card->setOutline(QColor(255, 255, 255, 40));
	shell.content->setContentsMargins(su::S(16), su::S(14), su::S(16), su::S(8));
	shell.content->setSpacing(su::S(10));

	auto *search = new su::SearchField();
	search->setObjectName(QStringLiteral("sourcePickerSearch"));
	search->setPlaceholderText(Tr("StreamUP.SourcePicker.Search"));
	search->setAccessibleName(Tr("StreamUP.SourcePicker.Search"));
	search->setFixedHeight(su::S(30));
	shell.content->addWidget(search);

	auto *which = new su::SegmentedControl({Tr("StreamUP.SourcePicker.All"), Tr("StreamUP.SourcePicker.Scenes"),
						Tr("StreamUP.SourcePicker.Sources")});
	shell.content->addWidget(which);

	auto *list = new QListWidget();
	list->setObjectName(QStringLiteral("sourcePickerList"));
	list->setItemDelegate(new Row(list));
	list->setMouseTracking(true);
	list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
	list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	list->setStyleSheet(su::scale_qss(
		QString("QListWidget{background:%1;border:1px solid %2;border-radius:12px;outline:none;padding:6px 2px;}")
			.arg(su::Colors::BG_PRIMARY, su::Colors::POPUP_BORDER)));
	su::useScrollBars(list);
	shell.content->addWidget(list, 1);

	QLabel *nothing = su::makeLabel(Tr("StreamUP.SourcePicker.Nothing"), 12, 500, su::Colors::TEXT_MUTED);
	nothing->setAlignment(Qt::AlignCenter);
	nothing->hide();
	shell.content->addWidget(nothing, 1);

	auto *cancel = new su::PillButton(Tr("StreamUP.SourcePicker.Cancel"), "outline");
	auto *use = new su::PillButton(Tr("StreamUP.SourcePicker.Use"), "primary");
	use->setEnabled(false);
	shell.footerButtons->addWidget(cancel);
	shell.footerButtons->addWidget(use);
	QObject::connect(cancel, &QPushButton::clicked, window, &QDialog::close);

	auto addHeading = [list](const char *key) {
		auto *item = new QListWidgetItem(Tr(key), list);
		item->setFlags(Qt::NoItemFlags);
	};
	for (const bool scenes : {true, false}) {
		addHeading(scenes ? "StreamUP.SourcePicker.Scenes" : "StreamUP.SourcePicker.Sources");
		for (const Item &source : options.items) {
			if (source.scene != scenes)
				continue;
			const QString detail = source.blocked.isEmpty() ? source.type : source.blocked;
			auto *item = new QListWidgetItem(source.icon, source.name, list);
			item->setData(RoleName, source.name);
			item->setData(RoleDetail, detail);
			item->setData(RoleScene, source.scene);
			item->setData(Qt::AccessibleTextRole,
				      detail.isEmpty() ? source.name : source.name + QStringLiteral(", ") + detail);
			item->setToolTip(source.name);
			if (!source.blocked.isEmpty())
				item->setFlags(Qt::NoItemFlags);
			if (source.name == options.current && CanPick(item))
				list->setCurrentItem(item);
		}
	}

	// Search looks at the name and the type, so "browser" finds them all.
	auto filter = [list, search, which, nothing]() {
		const QStringList words = search->text().split(QLatin1Char(' '), Qt::SkipEmptyParts);
		const int show = which->currentIndex(); // 0 all, 1 scenes, 2 sources
		QListWidgetItem *heading = nullptr;
		QListWidgetItem *first = nullptr;
		bool any = false;
		for (int i = 0; i < list->count(); i++) {
			QListWidgetItem *item = list->item(i);
			const QString name = item->data(RoleName).toString();
			if (name.isEmpty()) {
				heading = item;
				heading->setHidden(true);
				continue;
			}
			const QString text = name + QLatin1Char(' ') + item->data(RoleDetail).toString();
			const bool match = (show == 0 || (show == 1) == item->data(RoleScene).toBool()) &&
					   std::all_of(words.begin(), words.end(), [&text](const QString &word) {
						   return text.contains(word, Qt::CaseInsensitive);
					   });
			item->setHidden(!match);
			if (!match)
				continue;
			any = true;
			heading->setHidden(false);
			if (!first && CanPick(item))
				first = item;
		}
		list->setVisible(any);
		nothing->setVisible(!any);
		// Enter takes the best match without touching the mouse.
		if (!CanPick(list->currentItem()))
			list->setCurrentItem(words.isEmpty() ? nullptr : first);
		if (list->currentItem())
			list->scrollToItem(list->currentItem());
	};
	QObject::connect(search, &QLineEdit::textChanged, window, filter);
	which->onChanged([filter](int) { filter(); });

	// A double click also counts as opening the row, so only the first one
	// that arrives is used.
	auto choose = [window, list, onPicked]() {
		if (!window->isVisible() || !CanPick(list->currentItem()))
			return;
		const QString name = list->currentItem()->data(RoleName).toString();
		window->close();
		onPicked(name);
	};
	QObject::connect(use, &QPushButton::clicked, window, choose);
	QObject::connect(search, &QLineEdit::returnPressed, window, choose);
	QObject::connect(list, &QListWidget::itemActivated, window, choose);
	QObject::connect(list, &QListWidget::itemDoubleClicked, window, choose);
	QObject::connect(list, &QListWidget::currentItemChanged, window,
			 [use](QListWidgetItem *now, QListWidgetItem *) { use->setEnabled(CanPick(now)); });
	search->installEventFilter(new ListKeys(window, list));
	// Enter is for the list. A dialog would press Cancel with it otherwise.
	for (QPushButton *button : window->findChildren<QPushButton *>()) {
		button->setAutoDefault(false);
		button->setDefault(false);
	}

	filter();
	use->setEnabled(CanPick(list->currentItem()));
	const int margin = 2 * su::S(su::ShadowDialog::kShadowMargin);
	window->resize(su::S(460) + margin, su::S(560) + margin);
	window->setWindowModality(Qt::WindowModal);
	window->show();
	search->setFocus();
	if (list->currentItem())
		list->scrollToItem(list->currentItem(), QAbstractItemView::PositionAtCenter);
	return window;
}

} // namespace SourcePicker
} // namespace StreamUP
