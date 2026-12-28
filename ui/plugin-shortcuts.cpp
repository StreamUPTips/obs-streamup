#include "plugin-shortcuts.hpp"
#include "obs-hotkey-manager.hpp"
#include "ui-helpers.hpp"
#include "../multidock/multidock_utils.hpp"
#include "../obs-websocket-api.h"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <streamup/ui/kit.hpp>

#include <streamup/ui/dialogs.hpp>

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMainWindow>
#include <QMenu>
#include <QPointer>
#include <QScreen>
#include <QTimer>

#include <cstring>

namespace StreamUP {
namespace PluginShortcuts {

namespace {

constexpr const char *kChapterVendor = "streamup-chapter-manager";
constexpr const char *kHotkeyDisplayVendor = "streamup-hotkey-display";
constexpr const char *kHotkeyDisplayHotkey = "streamup_hotkey_display_toggle";
constexpr const char *kChapterHotkey = "addDefaultChapterMarker";

QString text(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

QMainWindow *mainWindow()
{
	return static_cast<QMainWindow *>(obs_frontend_get_main_window());
}

QDockWidget *dockWidget(const Shortcut &shortcut)
{
	static QHash<QString, QPointer<QDockWidget>> cache;
	if (QDockWidget *known = cache.value(shortcut.type))
		return known;
	QMainWindow *main = mainWindow();
	auto *dock = main ? main->findChild<QDockWidget *>(QString::fromLatin1(shortcut.dockId)) : nullptr;
	if (dock)
		cache.insert(shortcut.type, dock);
	return dock;
}

// A dock behind another tab still counts as visible to Qt, but nobody can see it.
bool dockShowing(const QDockWidget *dock)
{
	return dock->isVisible() && !dock->visibleRegion().isEmpty();
}

void showDock(QDockWidget *dock)
{
	MultiDock::RevealDock(dock);
}

// Asks another plugin something through obs-websocket, inside OBS. False when
// obs-websocket is missing or that plugin does not know the request.
bool callVendor(const char *vendor, const char *request, QJsonObject &reply, const QJsonObject &values = {})
{
	obs_data_t *data = obs_data_create();
	obs_data_set_string(data, "vendorName", vendor);
	obs_data_set_string(data, "requestType", request);
	if (!values.isEmpty()) {
		obs_data_t *inner =
			obs_data_create_from_json(QJsonDocument(values).toJson(QJsonDocument::Compact).constData());
		obs_data_set_obj(data, "requestData", inner);
		obs_data_release(inner);
	}
	obs_websocket_request_response *response = obs_websocket_call_request("CallVendorRequest", data);
	obs_data_release(data);
	if (!response)
		return false;

	const bool ok = response->status_code == 100;
	if (ok && response->response_data)
		reply = QJsonDocument::fromJson(response->response_data)
				.object()
				.value(QStringLiteral("responseData"))
				.toObject();
	obs_websocket_request_response_free(response);
	return ok;
}

// The same for questions. Several buttons ask the same one on each look, so an
// answer is good for a moment.
struct Answers {
	QHash<QString, QJsonObject> known;
	QElapsedTimer age;
};
Answers &answers()
{
	static Answers a;
	return a;
}

QJsonObject askVendor(const char *vendor, const char *request, const QJsonObject &values = {})
{
	Answers &a = answers();
	if (!a.age.isValid() || a.age.elapsed() > 200) {
		a.known.clear();
		a.age.start();
	}
	const QString key = QString::fromLatin1(vendor) + QLatin1Char('/') + QString::fromLatin1(request) +
			    QString::fromUtf8(QJsonDocument(values).toJson(QJsonDocument::Compact));
	const auto it = a.known.constFind(key);
	if (it != a.known.constEnd())
		return *it;
	QJsonObject reply;
	callVendor(vendor, request, reply, values);
	a.known.insert(key, reply);
	return reply;
}

// Tells another plugin to do something. When it can't, it says why in plain
// words, such as no zoom source in this scene, so show that.
bool tellVendor(const char *vendor, const char *request, const QJsonObject &values = {})
{
	QJsonObject reply;
	const bool known = callVendor(vendor, request, reply, values);
	answers().known.clear();
	const QString why = reply.value(QStringLiteral("message")).toString();
	if (known && !reply.value(QStringLiteral("success")).toBool(true) && !why.isEmpty())
		Kit::Toast(why, Kit::Status::Info);
	return known;
}

// Beside the anchor and never over it: under a top toolbar, above a bottom one,
// and to the side of one down the edge.
void popupBeside(QMenu *menu, QWidget *anchor)
{
	if (!anchor || !anchor->screen()) {
		menu->popup(QCursor::pos());
		return;
	}
	// The menu fills itself as it opens, so ask for that first to get its size.
	emit menu->aboutToShow();
	const QSize size = menu->sizeHint();
	const QRect screen = anchor->screen()->availableGeometry();
	const QRect button(anchor->mapToGlobal(QPoint(0, 0)), anchor->size());

	const auto *bar = anchor->parentWidget();
	const bool vertical = bar && bar->height() > bar->width();
	QPoint pos;
	if (vertical) {
		pos = QPoint(button.right() + 1, button.top());
		if (pos.x() + size.width() > screen.right())
			pos.setX(button.left() - size.width());
	} else {
		pos = QPoint(button.left(), button.bottom() + 1);
		if (pos.y() + size.height() > screen.bottom())
			pos.setY(button.top() - size.height());
	}
	menu->popup(pos);
}

} // namespace

const QList<Shortcut> &all()
{
	static const QList<Shortcut> shortcuts = {
		{QStringLiteral("plugin_hotkey_display"), "streamup-hotkey-display", Kind::HotkeyDisplay,
		 "StreamUP.Plugins.HotkeyDisplay", "StreamUP.Plugins.HotkeyDisplay.Tip", "plugin-hotkey-display",
		 "HotkeyDisplayDock"},
		{QStringLiteral("plugin_chapter_marker"), "streamup-record-chapter-manager", Kind::ChapterMarker,
		 "StreamUP.Plugins.ChapterMarker", "StreamUP.Plugins.ChapterMarker.Tip", "plugin-chapter-marker",
		 "ChapterMarkerDock"},
		{QStringLiteral("plugin_source_explorer"), "streamup-source-explorer", Kind::Dock,
		 "StreamUP.Plugins.SourceExplorer", "StreamUP.Plugins.SourceExplorer.Tip", "plugin-source-explorer",
		 "streamup-source-explorer"},
	};
	return shortcuts;
}

const Shortcut *find(const QString &type)
{
	for (const Shortcut &shortcut : all())
		if (shortcut.type == type)
			return &shortcut;
	return nullptr;
}

QString name(const Shortcut &shortcut)
{
	return text(shortcut.nameKey);
}

bool available(const Shortcut &shortcut)
{
	if (!obs_get_module(shortcut.module))
		return false;
	// A plugin that failed to start can still be listed, so look for the part
	// we use as well.
	return dockWidget(shortcut) != nullptr;
}

bool checkable(const Shortcut &shortcut)
{
	return shortcut.kind == Kind::HotkeyDisplay || shortcut.kind == Kind::Dock;
}

State state(const Shortcut &shortcut)
{
	State out;
	out.tooltip = text(shortcut.tipKey);
	out.available = available(shortcut);
	if (!out.available)
		return out;

	switch (shortcut.kind) {
	case Kind::HotkeyDisplay:
		out.checked = askVendor(kHotkeyDisplayVendor, "get_status").value(QStringLiteral("enabled")).toBool();
		break;
	case Kind::ChapterMarker:
		out.enabled = obs_frontend_recording_active();
		if (!out.enabled)
			out.tooltip = text("StreamUP.Plugins.ChapterMarker.NotRecording");
		break;
	case Kind::Dock:
		out.checked = dockShowing(dockWidget(shortcut));
		break;
	}
	return out;
}

void run(const Shortcut &shortcut)
{
	if (!available(shortcut))
		return;
	answers().known.clear();

	switch (shortcut.kind) {
	case Kind::HotkeyDisplay: {
		// Its hotkey and its enable request read the dock's switch without
		// moving it, so up to 1.2.2 neither does anything. Press the switch.
		auto *toggle = dockWidget(shortcut)->findChild<QAction *>(QStringLiteral("hotkeyDisplayToggleAction"));
		if (toggle)
			toggle->trigger();
		else
			OBSHotkeyManager::triggerHotkey(QString::fromLatin1(kHotkeyDisplayHotkey));
		break;
	}
	case Kind::ChapterMarker:
		OBSHotkeyManager::triggerHotkey(QString::fromLatin1(kChapterHotkey));
		break;
	case Kind::Dock: {
		QDockWidget *dock = dockWidget(shortcut);
		if (dockShowing(dock))
			dock->toggleViewAction()->trigger();
		else
			showDock(dock);
		break;
	}
	}
}

// --- actions ----------------------------------------------------------------

namespace {

enum class Do {
	HotkeySettings,
	ChapterNamed,
	ChapterPreset,
	ChapterNote,
	ChapterSettings,
	ExplorerPick
};

struct ActionKind {
	const char *type; // stored in the toolbar, so never rename one
	const char *owner;
	Do what;
	const char *textKey; // %1 is the target's name
	const char *tipKey;
	const char *icon;
};

const ActionKind kActionKinds[] = {
	{"plugin_hotkey_display_settings", "plugin_hotkey_display", Do::HotkeySettings,
	 "StreamUP.Plugins.HotkeyDisplay.Settings", nullptr, "settings"},
	{"plugin_chapter_named", "plugin_chapter_marker", Do::ChapterNamed, "StreamUP.Plugins.ChapterNamed",
	 "StreamUP.Plugins.ChapterNamed.Tip", "plugin-chapter-marker"},
	{"plugin_chapter_preset", "plugin_chapter_marker", Do::ChapterPreset, "StreamUP.Plugins.ChapterPreset",
	 "StreamUP.Plugins.ChapterPreset.Tip", "plugin-chapter-marker"},
	{"plugin_chapter_note", "plugin_chapter_marker", Do::ChapterNote, "StreamUP.Plugins.ChapterNote",
	 "StreamUP.Plugins.ChapterNote.Tip", "plugin-note"},
	{"plugin_chapter_settings", "plugin_chapter_marker", Do::ChapterSettings, "StreamUP.Plugins.ChapterSettings",
	 nullptr, "settings"},
	{"plugin_explorer_pick", "plugin_source_explorer", Do::ExplorerPick, "StreamUP.Plugins.ExplorerPick",
	 "StreamUP.Plugins.ExplorerPick.Tip", "plugin-pick"},
};

const ActionKind *findKind(const QString &type)
{
	for (const ActionKind &kind : kActionKinds)
		if (type == QLatin1String(kind.type))
			return &kind;
	return nullptr;
}

// "Settings..." opens a window, which a button's own name need not say.
QString withoutDots(QString s)
{
	while (s.endsWith(QLatin1Char('.')) || s.endsWith(QChar(0x2026)))
		s.chop(1);
	return s;
}

QString forMenu(QString s)
{
	if (s.length() > 48)
		s = s.left(47).trimmed() + QChar(0x2026);
	return s.replace(QLatin1Char('&'), QLatin1String("&&"));
}

QStringList s_presetChapters;

// Something the plugin has in its own dock.
template<typename T> T *inDock(const Shortcut &shortcut, const char *objectName)
{
	QDockWidget *dock = dockWidget(shortcut);
	return dock ? dock->findChild<T *>(QString::fromLatin1(objectName)) : nullptr;
}

Action describe(const ActionKind &kind, const QString &target, const QString &name)
{
	Action a;
	a.type = QString::fromLatin1(kind.type);
	a.target = target;
	a.icon = QString::fromLatin1(kind.icon);
	a.menuText = kind.textKey ? text(kind.textKey) : name;
	if (a.menuText.contains(QLatin1String("%1")))
		a.menuText = a.menuText.arg(name);
	a.label = name.isEmpty() ? withoutDots(a.menuText) : name;
	a.showLabel = !target.isEmpty();
	a.tooltip = kind.tipKey ? text(kind.tipKey) : a.label;
	if (a.tooltip.contains(QLatin1String("%1")))
		a.tooltip = a.tooltip.arg(name);
	return a;
}

void needsRecording(Action &a)
{
	a.enabled = a.enabled && obs_frontend_recording_active();
	if (!obs_frontend_recording_active())
		a.tooltip = text("StreamUP.Plugins.ChapterMarker.NotRecording");
}

void gone(Action &a)
{
	a.enabled = false;
	a.tooltip = text("StreamUP.Plugins.Gone").arg(a.label);
}

void askForText(const char *titleKey, const char *labelKey, const char *request, const char *valueKey,
		const char *sourceKey)
{
	const QString value = QString::fromLatin1(valueKey), source = QString::fromLatin1(sourceKey);
	UIStyles::prompt(
		mainWindow(), text(titleKey), text(labelKey), QString(),
		[request, value, source](const QString &typed) {
			// Never without a name: the released plugin would lock OBS up.
			if (!typed.trimmed().isEmpty())
				tellVendor(kChapterVendor, request,
					   {{value, typed.trimmed()},
					    {source, text("StreamUP.Plugins.ChapterSource")}});
		},
		text("StreamUP.Plugins.Add"));
}

void onSaveLoad(obs_data_t *data, bool saving, void *)
{
	// The plugin reads its presets from the first collection of the session and
	// keeps them, so later loads are not what it holds.
	static bool loaded = false;
	if (!saving && loaded)
		return;
	loaded = true;
	obs_data_array_t *list = obs_data_get_array(data, "presetChapters");
	if (!list)
		return;
	QStringList names;
	for (size_t i = 0; i < obs_data_array_count(list); ++i) {
		obs_data_t *item = obs_data_array_item(list, i);
		const QString name = QString::fromUtf8(obs_data_get_string(item, "chapterName"));
		if (!name.isEmpty())
			names.append(name);
		obs_data_release(item);
	}
	obs_data_array_release(list);
	s_presetChapters = names;
}

void addTo(QMenu *menu, const Action &a)
{
	QAction *entry = menu->addAction(forMenu(a.menuText));
	entry->setCheckable(a.checkable);
	entry->setChecked(a.checked);
	entry->setEnabled(a.enabled);
	const QString type = a.type, target = a.target;
	QObject::connect(entry, &QAction::triggered, menu, [type, target]() { runAction(type, target); });
}

void addShowDock(const Shortcut &shortcut, QMenu *menu)
{
	QPointer<QDockWidget> dock = dockWidget(shortcut);
	if (!dock)
		return;
	QObject::connect(menu->addAction(forMenu(text("StreamUP.Plugins.ShowDock").arg(dock->windowTitle()))),
			 &QAction::triggered, menu, [dock]() {
				 if (dock)
					 showDock(dock);
			 });
}

} // namespace

void watchPresetChapters()
{
	// OBS runs these last added first, and this plugin loads before the chapter
	// one, so by our turn a save already holds its presets.
	obs_frontend_add_save_callback(onSaveLoad, nullptr);
	obs_frontend_add_event_callback(
		[](enum obs_frontend_event event, void *) {
			if (event == OBS_FRONTEND_EVENT_EXIT)
				obs_frontend_remove_save_callback(onSaveLoad, nullptr);
		},
		nullptr);
}

bool isAction(const QString &type)
{
	return findKind(type) != nullptr;
}

QList<Action> actions(const Shortcut &shortcut)
{
	QList<Action> out;
	if (!available(shortcut))
		return out;
	for (const ActionKind &kind : kActionKinds) {
		if (shortcut.type != QLatin1String(kind.owner))
			continue;
		const QString type = QString::fromLatin1(kind.type);
		switch (kind.what) {
		case Do::ChapterPreset:
			for (const QString &name : std::as_const(s_presetChapters))
				out.append(action(type, name, name));
			break;
		case Do::HotkeySettings:
			if (inDock<QAction>(shortcut, "hotkeyDisplaySettingsAction"))
				out.append(action(type, QString(), QString()));
			break;
		case Do::ChapterSettings:
			if (inDock<QAbstractButton>(shortcut, "settingsButton"))
				out.append(action(type, QString(), QString()));
			break;
		case Do::ExplorerPick:
			if (inDock<QAbstractButton>(shortcut, "identityPickButton"))
				out.append(action(type, QString(), QString()));
			break;
		case Do::ChapterNamed:
		case Do::ChapterNote:
			out.append(action(type, QString(), QString()));
			break;
		}
	}
	return out;
}

Action action(const QString &type, const QString &target, const QString &savedName)
{
	const ActionKind *kind = findKind(type);
	if (!kind)
		return Action();
	const Shortcut *shortcut = find(QString::fromLatin1(kind->owner));
	// The saved name may be in another language, so only a target needs it.
	Action a = describe(*kind, target,
			    kind->what == Do::ChapterPreset ? target
			    : target.isEmpty()              ? QString()
							    : savedName);
	a.available = shortcut && available(*shortcut);
	if (!a.available)
		return a;

	switch (kind->what) {
	case Do::ChapterPreset:
		if (!s_presetChapters.contains(target))
			gone(a);
		else
			needsRecording(a);
		break;
	case Do::ChapterNamed:
	case Do::ChapterNote:
		needsRecording(a);
		break;
	case Do::HotkeySettings:
	case Do::ChapterSettings:
	case Do::ExplorerPick:
		break;
	}
	return a;
}

QString paletteText(const QString &typeAndTarget)
{
	return withoutDots(action(typeAndTarget.section(QLatin1Char('\n'), 0, 0),
				  typeAndTarget.section(QLatin1Char('\n'), 1), QString())
				   .menuText);
}

void runAction(const QString &type, const QString &target)
{
	const ActionKind *kind = findKind(type);
	const Shortcut *shortcut = kind ? find(QString::fromLatin1(kind->owner)) : nullptr;
	if (!shortcut || !available(*shortcut))
		return;
	answers().known.clear();

	switch (kind->what) {
	case Do::HotkeySettings:
		if (auto *settings = inDock<QAction>(*shortcut, "hotkeyDisplaySettingsAction"))
			settings->trigger();
		break;
	case Do::ChapterNamed:
		askForText("StreamUP.Plugins.ChapterNamed.Title", "StreamUP.Plugins.ChapterNamed.Field",
			   "setChapterMarker", "chapterName", "chapterSource");
		break;
	case Do::ChapterNote:
		askForText("StreamUP.Plugins.ChapterNote.Title", "StreamUP.Plugins.ChapterNote.Field", "setAnnotation",
			   "annotationText", "annotationSource");
		break;
	case Do::ChapterPreset:
		if (!target.isEmpty())
			tellVendor(kChapterVendor, "setChapterMarker",
				   {{QStringLiteral("chapterName"), target},
				    {QStringLiteral("chapterSource"), text("StreamUP.Plugins.ChapterSource")}});
		break;
	case Do::ChapterSettings:
		if (auto *button = inDock<QAbstractButton>(*shortcut, "settingsButton"))
			button->click();
		break;
	case Do::ExplorerPick:
		if (QPointer<QAbstractButton> pick = inDock<QAbstractButton>(*shortcut, "identityPickButton")) {
			showDock(dockWidget(*shortcut));
			QTimer::singleShot(0, pick, [pick]() { pick->click(); });
		}
		break;
	}
}

// --- menus ------------------------------------------------------------------

void fillQuickMenu(const Shortcut &shortcut, QMenu *menu)
{
	if (!available(shortcut))
		return;

	if (shortcut.kind == Kind::ChapterMarker && !obs_frontend_recording_active()) {
		menu->addAction(text("StreamUP.Plugins.ChapterMarker.NotRecording"))->setEnabled(false);
		menu->addSeparator();
	}

	const QList<Action> list = actions(shortcut);
	QList<Action> settings;

	for (const Action &a : list) {
		if (a.icon == QLatin1String("settings"))
			settings.append(a);
		else
			addTo(menu, a);
	}

	if (auto *pin = inDock<QAbstractButton>(shortcut, "quickAccessPinButton")) {
		QAction *stay = menu->addAction(text("StreamUP.Plugins.ExplorerStay"));
		stay->setCheckable(true);
		stay->setChecked(pin->isChecked());
		QObject::connect(stay, &QAction::triggered, pin, [pin]() { pin->click(); });
	}

	menu->addSeparator();
	for (const Action &a : std::as_const(settings))
		addTo(menu, a);
	// A button that is the dock's own switch needs no second one.
	if (shortcut.kind != Kind::Dock)
		addShowDock(shortcut, menu);
}

void showQuickMenu(const Shortcut &shortcut, QWidget *anchor)
{
	auto *menu = new QMenu(mainWindow());
	menu->setAttribute(Qt::WA_DeleteOnClose);
	// A second press on the arrow closes the menu rather than opening it again.
	menu->setAttribute(Qt::WA_NoMouseReplay);
	fillQuickMenu(shortcut, menu);
	popupBeside(menu, anchor);
}

} // namespace PluginShortcuts
} // namespace StreamUP
