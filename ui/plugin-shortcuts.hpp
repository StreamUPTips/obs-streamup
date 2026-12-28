#pragma once

#include <QList>
#include <QString>

class QAction;
class QMenu;
class QWidget;

// Shortcuts to the other StreamUP plugins, for the toolbar.
//
// Nothing here repeats what those plugins do. A shortcut presses something the
// plugin already offers (a request, a hotkey or its dock),
// and is only offered while that plugin is loaded. To add one, add a row to the
// table in plugin-shortcuts.cpp and its two strings.
//
// Each plugin also has a few actions: add a named chapter, pick a source. They are the same list everywhere: under the plugin in
// the toolbar editor, in the arrow on its button, and in the StreamUP menu.
namespace StreamUP {
namespace PluginShortcuts {

enum class Kind {
	HotkeyDisplay, // Hotkey Display on and off
	ChapterMarker, // a chapter marker in the recording
	Dock           // shows or hides the plugin's dock
};

struct Shortcut {
	QString type;        // stored in the toolbar, so never rename one
	const char *module;  // the plugin's module name
	Kind kind;
	const char *nameKey; // our text
	const char *tipKey;  // our text
	const char *icon;
	const char *dockId;
};

struct State {
	bool available = false; // the plugin is loaded and has what we need
	bool enabled = true;
	bool checked = false;
	QString tooltip;
};

const QList<Shortcut> &all();
const Shortcut *find(const QString &type);

QString name(const Shortcut &shortcut);
bool available(const Shortcut &shortcut);
bool checkable(const Shortcut &shortcut);
State state(const Shortcut &shortcut);

void run(const Shortcut &shortcut);

// One action, as it is right now.
struct Action {
	QString type;     // stored in the toolbar, so never rename one
	QString target;   // which chapter; stored too
	QString label;    // on the button
	QString menuText; // in menus and the toolbar editor
	QString tooltip;
	QString icon;
	bool available = false; // the plugin is loaded
	bool enabled = true;
	bool checkable = false;
	bool checked = false;
	bool showLabel = false; // the icon alone would not say which one
};

bool isAction(const QString &type);
// Everything this plugin offers now.
QList<Action> actions(const Shortcut &shortcut);
// One of them, for a toolbar button. The saved name is used when the thing it
// was made for has gone.
Action action(const QString &type, const QString &target, const QString &savedName);
// Its line in the toolbar editor, where "type\ntarget" is one string.
QString paletteText(const QString &typeAndTarget);
void runAction(const QString &type, const QString &target);

// The menu behind the arrow on the plugin's button.
void fillQuickMenu(const Shortcut &shortcut, QMenu *menu);
void showQuickMenu(const Shortcut &shortcut, QWidget *anchor);

// The chapter plugin only writes its preset chapters into the scene collection,
// so watch for them there. Call while the plugin loads.
void watchPresetChapters();

} // namespace PluginShortcuts
} // namespace StreamUP
