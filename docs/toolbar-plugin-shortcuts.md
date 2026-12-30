# Shortcuts to the other StreamUP plugins

The toolbar editor has a **StreamUP plugins** group. It reads one table in
`ui/plugin-shortcuts.cpp`.

| Shortcut | Click | How it is run |
| --- | --- | --- |
| Hotkey Display | On or off, lit while on | The dock's own switch |
| Add Chapter Marker | Adds the next chapter. Greyed out unless recording | The plugin's hotkey |
| Source Explorer | Shows or hides the dock. A dock behind another tab comes forward | The dock |

## Actions

Each plugin also has a few actions. They are in the arrow on its button (and its
right click) and under the plugin in the toolbar editor,
where each one can go on the toolbar as a button of its own.

| Plugin | Actions | How they are run |
| --- | --- | --- |
| Hotkey Display | Settings. Menu only: show its dock | The dock's own actions |
| Chapter markers | Named chapter, each preset chapter, a note, settings. Menu only: show its dock | `setChapterMarker`, `setAnnotation`, the dock's settings button |
| Source Explorer | Pick a source. Menu only: stay on this source | The dock's own buttons |

## Rules

- A shortcut only presses something the plugin already has. No feature is
  copied into this plugin.
- It shows only while that plugin is loaded. A button for a missing plugin is
  hidden but kept in the toolbar, so it comes back when the plugin does.
- On/off state is checked twice a second, only while a shortcut is on the bar,
  so a change made with a hotkey or Stream Deck shows on the button. It stops
  when OBS starts to close.
- An action stores what it is for in the item's `target`. When that chapter
  has gone, the button stays, greyed out, and its
  tooltip says so.
- Never send `setChapterMarker` without a name from here. Released versions of
  the chapter plugin would lock OBS up.

## Adding one

Add a row to `all()`, a name and tip in both English locale files, and a light
and dark icon in `resources.qrc`. The `type` is saved in people's toolbars, so
never rename one.

An action is a row in `kActionKinds` plus its cases in `actions()`, `action()` and
`runAction()`. The same rule about `type` applies.
