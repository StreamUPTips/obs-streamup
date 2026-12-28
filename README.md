# StreamUP Plugin for OBS Studio

The toolkit that makes OBS less annoying. Product installation and customisation, plugin update checking, an audio mixer with tabs, scene organisation, custom docks, a toolbar, backup and restore, dedicated hotkeys, a source type, a full WebSocket API, and a pile of quality of life bits. All in one plugin.

Built for [StreamUP](https://streamup.tips) products but genuinely useful even if you've never touched one.

Works on Windows and macOS with OBS 31.1 or newer, and on Linux with OBS 32.2 or newer. Grab it from the [latest release](https://github.com/StreamUPTips/obs-streamup/releases/latest), and see the [install guide](https://docs.streamup.tips/1-Prerequisites/obsPluginInstallation.html) for which file you need. Full docs are at [docs.streamup.tips](https://docs.streamup.tips/obs/streamup_plugin.html).

---

## Table of Contents

1. [The StreamUP Menu](#the-streamup-menu)
2. [StreamUP Settings](#streamup-settings)
3. [My Products](#my-products)
4. [Scene Organiser](#scene-organiser)
5. [StreamUP Mixer](#streamup-mixer)
6. [Multi-Dock System](#multi-dock-system)
7. [StreamUP Toolbar](#streamup-toolbar)
8. [StreamUP Dock](#streamup-dock)
9. [Backup and Restore](#backup-and-restore)
10. [Adjustment Layer Source](#adjustment-layer-source)
11. [Source and Scene Tools](#source-and-scene-tools)
12. [Hotkeys](#hotkeys)
13. [WebSocket API](#websocket-api)
14. [Theme Tweaks and Font Checker](#theme-tweaks-and-font-checker)
15. [Welcome Screen, About, Patch Notes](#welcome-screen-about-patch-notes)
16. [Build](#build)
17. [Support](#support)

---

## The StreamUP Menu

On Windows, StreamUP gets its own menu in the OBS menu bar, next to Help. On macOS and Linux it's under Tools > StreamUP. Everything hangs off it. Parts you switch off in Settings > Tools and tweaks drop out of the menu.

- **My Products…** Every StreamUP product in your scene collection, each with its controls one click away.
- **Install a Product…** (Windows) Pick a `.StreamUP` file and it handles the rest, checking only the plugins that product uses. Hold Shift to skip the checks.
- **Check Product Requirements…** (Windows) Tells you if a StreamUP product needs a plugin you're missing. Hold Shift to refresh the check.
- **Browse Products.** (Windows) Opens the StreamUP store in your browser.
- **Quick Actions submenu:**
  - Lock or Unlock All Sources (everywhere, or just the current scene)
  - Refresh Audio Monitoring for all sources
  - Refresh All Browser Sources
  - Video Capture Devices: Activate All, Deactivate All, or Refresh All
- **Multi-Dock submenu:** New Multi-Dock, Manage Multi-Docks, and a toggle for each Multi-Dock you've created.
- **Backup submenu:** Backup OBS, Restore From Backup, and Backup Settings.
- **Check for Plugin Updates…** Lists every OBS plugin that's missing, out of date, not loading or switched off, with a Get button for the ones you need. Hold Shift to refresh the check. Also runs at launch so you don't get caught out.
- **Settings…** The main settings dialog (see below). It opens on Tools and tweaks: every part of StreamUP as a card with a switch, so you only run what you use.
- **Help submenu:**
  - Patch Notes: What's new in this release, with every older version folded below.
  - WebSocket Commands: the most used StreamUP WebSocket commands. Copy OBS Raw requests straight out of it, or Streamer.bot code if you've got that enabled.
  - StreamUP OBS Theme: the theme window.
  - About: version info, credits and support links.

---

## StreamUP Settings

One dialog, multiple tabs.

### Tools and tweaks
Every part of StreamUP as a card with a preview, one line and a switch. Anything you switch off costs OBS nothing.

- **Products:** Install a Product, My Products, and the Plugin Checker (always on)
- **Docks & Layout:** Scene Organiser, StreamUP Dock, Multi-Dock, StreamUP Toolbar
- **Mixer & Audio:** StreamUP Mixer
- **Sources:** Adjustment Layer, Switch to Nested Scene
- **Hotkeys & Control:** StreamUP Hotkeys, WebSocket API
- **Safety:** Backup
- **StreamUP Theme:** the tweaks that only work on the StreamUP theme

The Scene Organiser, StreamUP Dock, StreamUP Mixer and Adjustment Layer need an OBS restart to switch. The rest change straight away.

### General
- **Check plugins when OBS starts.** Scans for plugin updates when OBS launches.
- **Mute StreamUP messages.** Silences the small messages StreamUP shows inside OBS.
- **Show Streamer.bot code.** Adds Streamer.bot code alongside the OBS Raw code in the WebSocket Commands window.
- **Debug logging.** Extra detail in the OBS log file for troubleshooting.
- **Check now.** Runs the plugin check.

### Backup
When your last backup was made, automatic backups, how many to keep, and where they are saved. There is a Back up now button and a Restore button here too.

### Hotkeys
All StreamUP hotkeys in one place. Bind, rebind, or clear each one. The ones you've set come first and the rest fold away under Not set.

### StreamUP Dock
Pick which tool buttons appear on the StreamUP dock. Toggle any of the 7 individually.

### Toolbar
- **Position.** Top, Bottom, Left, or Right of the OBS window.
- **Size.** Small, Medium or Large.
- **Alignment.** Start, Centre, or End. Docked left or right, Start becomes top and End becomes bottom. The StreamUP settings button stays pinned at the far end either way.
- **Edit.** Drops the toolbar itself into edit mode (see below).

### Scene Organiser
- **Show scene and folder icons.** Toggle icons on or off for a cleaner look.
- **Show Favourites tab.** Adds a Favourites tab to the dock. Right-click a scene to add it.
- **Show Recent tab.** Adds a Recent tab listing the scenes you have been live with most recently.
- **Show folder guide lines.** Vertical lines down the tree so it is clear which folder each scene belongs to.
- **Item height.** 19 to 48 pixels, so your scene list can be as tight or chunky as you want. The default of 24px matches the normal OBS docks.
- **Scene switching mode.** Single click or double click to switch.
- **Automatic sorting.** None, Alphabetical A to Z, Alphabetical Z to A, Newest First, or Oldest First.
- **Keep folders grouped at top.** Folders stay above scenes when sorting.
- **Remember folder expansion state.** Open folders stay open across restarts.
- **Disable preview switching in Studio Mode.** Stops single click from changing the preview scene while you're in Studio Mode.
- **Disable transition in Studio Mode.** Stops double click from firing a transition while you're in Studio Mode.
- **Switch to new scene on create.** Switches OBS to a scene as soon as you make it in the organiser. In Studio Mode it only goes to preview, never straight to program.
- **Import current collection.** Pulls your existing scene list from the old SceneTree plugin straight into the organiser.

---

## My Products

Every StreamUP product in your scene collection in one list, grouped by category, with search. Press **Adjust** to open its controls, or **Go to scene** if it doesn't have any.

Newer products can be customised right inside OBS, no Streamer.bot needed. Depending on the product that's colours, fonts, text, your own logo, sliders and switches, with presets you can save and a reset for everything. The font picker has every font you've got installed plus the Google Fonts catalogue, and it installs a Google font for you when you pick one. Some products also have a Layout page where you drag the parts around.

Transition products get **Use as my transition**, which needs the StreamUP Scene as Transition plugin.

---

## Scene Organiser

A proper replacement for the OBS scene list. Drag and drop scene management with folders, colour coding, icons, tabs, search, sorting, and adjustable item sizing. Remembers your layout between sessions, even with special characters in scene collection names. Open it from the OBS Docks menu.

### Tabs
Favourites, Recent, and as many of your own as you like. Each tab holds its own set of scenes and folders. Right-click a scene, a folder or a whole selection and use Add to Tab. Folders, tabs, icons and hidden scenes are saved inside the scene collection, so they come along when you duplicate, rename or import it. Favourites and Recent can be switched off in Settings if you would rather not have them. Search works on every tab, and Enter sends the top result straight to program.

### Undo and redo
Ctrl+Z and Ctrl+Y cover moves, folders, renames and colours, so a drag that went somewhere odd is one keypress away from being put back.

### Icons
- Custom icons on scenes and folders, taken from your OBS theme or an image off your drive
- Emoji and symbol icons, with a searchable picker, or paste in any character you like
- Icon colours, including on the default icon
- Folders show an open icon or a closed one depending on their state
- Folder guide lines down the tree, with a switch in Settings, Scene Organiser

### Dock toolbar
- Add a folder or a scene
- Remove selected item
- Open Filters for selected scene
- Move Up and Move Down
- Expand All and Collapse All (button updates dynamically based on current state)
- Lock the organiser layout
- Settings
- Search box that filters by scene or folder name without collapsing the tree

### Right-click on a scene
- Adjust, on scenes that belong to a StreamUP product with controls
- Rename (F2) and Duplicate
- Copy Filters and Paste Filters between scenes
- Remove (Del)
- Add to Favourites, or Add to Tab for one of your own tabs
- Hide Scene
- Order: move up, down, to the top or to the bottom
- Open Scene Projector
- Transition Override. Pick a transition and a duration for a scene, or None to clear it. Stored where OBS stores its own, so an override set here turns up in the OBS scene list and the other way round. Main canvas only
- Screenshot (Scene)
- Filters
- Show in Multiview
- Set Color, and Set Icon (an OBS source icon, a custom image, or an emoji or symbol, plus icon colour)
- Toggle Icons
- Lock Scene Organiser
- Sort: A to Z, Z to A, newest first, or oldest first

Renaming is F2 or right-click, Rename. Never a click. Multi select works too, so you can drag a run of scenes at once.

### Right-click on a folder
- Rename Folder (F2) and Delete Folder (Del)
- Add to Tab, including a new tab made from the folder
- Set Color and Set Icon
- Toggle Icons, Lock and Sort

### Live scene and Studio Mode
- Always highlights the live scene so you can see what's on air at a glance.
- In Studio Mode the preview scene shows in a different colour. Move it up and down with the arrow keys and press Enter to cut it to program, so you can drive a show from the keyboard.

### Extras
- Built-in colour picker for both folder and scene colours, so you can pick any shade without leaving OBS.
- Hide scenes you don't need to see to keep your workspace tidy.
- SceneTree importer. If you're coming from the old DigitOtter SceneTree plugin, one click brings your layout over.
- Your folder layout is backed up every time it saves, so a bad scene collection switch cannot take it with it.

### Vertical Canvas Organiser
A second Scene Organiser pointed at Aitum's Vertical Canvas plugin. Same folders, colours, icons, search and drag and drop as the main one, with its own folder layout so your vertical scenes are not mixed in with your main ones. It's in the Docks menu whenever the vertical canvas is running, and clicking a scene switches it through Aitum's own transition. Linked Scenes are shared with Aitum's own list. On the StreamUP theme the Vertical Canvas control row is a proper toolbar, and the virtual camera button lights up while the camera is running.

---

## StreamUP Mixer

An audio mixer dock with tabs, so your mic, alerts and music can each get their own page. Open it from the OBS Docks menu.

- Drag sources into the order you want, or drop one on a tab to move it. Hold Ctrl to show it on both.
- New sources wait in an Unassigned tab until you put them somewhere.
- Each tab can follow the mixer setting for inactive and hidden sources, or always show or always hide them.
- Right-click a source for the same menu as the OBS mixer. The 2 share their settings, so they always agree.
- Tabs are saved with each scene collection.

---

## Multi-Dock System

Combine multiple OBS docks into one container so your layout doesn't look like confetti.

- **New Multi-Dock.** Create a new container and give it a name. It opens floating over OBS, then drag docks in or press + to add them.
- **Manage Multi-Docks.** Edit, rename, delete, or add docks to any of your Multi-Docks from one dialog.
- **Lock.** Lock a Multi-Dock's layout when you're happy so you don't nudge things by accident. The lock state persists across OBS restarts.
- **Visibility toggle.** Each Multi-Dock gets a menu item you can tick on or off.
- **Dock toolbar.** The + and lock buttons follow OBS's View > Dock Toolbars setting. If they're hidden, right-click the title bar for Add Dock and Lock docks.
- **Persistence.** Layout and contents save across sessions.

Build themed setups like a "Vertical Canvas" dock with preview, scene list, and source list all in one place.

---

## StreamUP Toolbar

Slim replacement for the bulky OBS Controls dock. Position it top, bottom, left, or right, align it Start, Centre or End, and pick from 3 sizes. Switch it on or off in Settings > Tools and tweaks.

### Editing it
Right-click the toolbar and pick **Edit Toolbar**. The bar itself is what you edit. Drag items onto it from the panel alongside, drag them along to reorder, drag them off to remove, and click anything to change its settings. There is no separate window guessing at the result, because you are working on the real toolbar throughout.

### What you can put on it
- **OBS buttons.** Stream, Record with pause, Replay Buffer with save, Virtual Camera and its config, Studio Mode, and Settings.
- **StreamUP tools.** A button for every StreamUP tool.
- **Dock buttons.** Show or hide any OBS or StreamUP dock.
- **Hotkey buttons.** Fire any OBS hotkey, with an icon and label you choose.
- **WebSocket buttons.** Fire a standard obs-websocket request, one of StreamUP's own, or another plugin's vendor request named by hand. Common requests give you real fields with your scenes, sources and transitions as dropdowns, and there is a raw JSON box for the rest. Anything that answers back, like GetStats or GetRecordStatus, pops a small readout next to the button and puts the full result on your clipboard.
- **Status readouts.** CPU, frame rate, missed frames, recording time, stream time, stream bitrate, recording bitrate and a status message, the same numbers as the OBS status bar. Each one is an icon and a value, the icon can be turned off, and the two clocks can hold hours from the start so they do not change shape when they pass an hour. Right-click a readout to reset it. Your OBS status bar is untouched.
- **Spacers.** Set a width, or tick Fill available space and it takes whatever the bar has spare, so buttons can sit on the left and stats on the right. Grab a spacer's edge on the toolbar to drag it to size.
- **Separators.**

### StreamUP tool buttons
- Lock or Unlock All Sources
- Lock or Unlock Current Scene Sources
- Refresh Browser Sources
- Refresh Audio Monitoring
- Activate, Deactivate, or Refresh Video Capture Devices
- Group Selected Sources
- Toggle Visibility of Selected Sources

Buttons with no icon show their name instead of an empty square, so you can always find them on the bar.

Docked down the side, every item stacks icon above value and switches to a shorter form, so the bar stays as narrow as it was.

---

## StreamUP Dock

A dedicated dock that puts the most common StreamUP tools one click away. Open it from the OBS Docks menu. Every button is optional. Pick what you want in Settings > StreamUP Dock.

**Available buttons:**
- Lock or Unlock All Sources
- Lock or Unlock Current Scene Sources
- Refresh Browser Sources
- Refresh Audio Monitoring
- Video Capture Devices (activate, deactivate, or refresh)
- Group Selected Sources
- Toggle Visibility of Selected Sources. Reflects the actual visibility state of your selected sources so you can see at a glance what's on and what's off.

Right-click the dock to tick buttons on and off, or to open its settings.

---

## Backup and Restore

One file holds your whole OBS setup. Scene collections, profiles, plugin settings, themes and OBS settings. Browser caches, logs and crash reports are skipped, so a setup that fills 563MB on disk backs up to about 500KB.

- **Automatic.** A backup runs when OBS starts, at most once a day, keeping the last 10. Switch it off in Settings, Backup.
- **Manual.** Back up now from the settings, or StreamUP menu > Backup. Your stream key is left out by default so the file is safe to share, and kept in the automatic ones since those stay on your machine.
- **Take your media with you.** Tick Copy referenced media into the backup, under More options, when you're moving to another machine. The file gets as big as your media.
- **Restore just the bit you lost.** Pick which parts come back, and within scene collections pick exactly which ones. Anything you leave unticked is never unpacked, and files that already match are left alone.
- **Before it restores** it shows you what is in the file, warns about plugins you no longer have, and saves a safety copy of your current setup. Everything goes back as OBS shuts down, and it tells you how it went when you reopen.
- **Missing media check.** Backing up checks every file your scenes point at and lists the ones that are no longer on disk, with the scene collection that wants them. Right-click a row to copy the name or path, or export the lot to a text file or spreadsheet.

Works the same on a normal install or a portable one.

---

## Adjustment Layer Source

A new source type that applies filters to everything beneath it in your scene. No more duplicating the same filter across ten sources. Works a bit like a Photoshop adjustment layer.

**Properties:**
- **Opacity.** Blend the filter effect from 0 to 100%.
- **Group Only.** Affect only sources in the same group, or everything in the scene.
- **Hide Originals.** Hide the unfiltered versions so you only see the filtered output.
- **Filter Mode.** All Sources, Include List Only, or Exclude List.
- **Source Picker.** Add or remove sources from the include or exclude list.
- **Auto-position above included sources.** Keeps the layer above the sources it affects when you're using a list.

---

## Source and Scene Tools

Most of these are on the menu, the dock, the toolbar, a hotkey, and the WebSocket API. Same functions, whichever way you prefer.

- **Lock or Unlock All Sources.** Across every scene, or just the current one.
- **Refresh Audio Monitoring.** Resets monitoring for every source, useful when audio routing gets stuck.
- **Refresh All Browser Sources.** Reloads every browser source in one go.
- **Video Capture Devices.** Activate, deactivate, or refresh all of them. Fixes cameras that didn't wake up when OBS started.
- **Group Selected Sources.** Wraps whatever you've got selected into a new group.
- **Toggle Visibility of Selected Sources.** Flip selected sources on or off together.
- **Copy and Paste Show or Hide Transitions.** Copy a source's show or hide transition, paste it onto another source. Huge time saver for matching effects across a scene. Hotkeys and WebSocket only.
- **Go to this scene.** Right-click a nested scene, or a Source Clone of one, in the Sources dock to jump straight to it. In Studio Mode you pick Preview or Program.

---

## Hotkeys

17 hotkeys. Bind them in OBS Settings > Hotkeys or in StreamUP Settings > Hotkeys.

- Lock or Unlock All Sources
- Lock or Unlock Current Scene Sources
- Refresh Browser Sources
- Refresh Audio Monitoring
- Open Selected Source Properties
- Open Selected Source Filters
- Open Selected Source Interact
- Open Current Scene Filters
- Activate All Video Capture Devices
- Deactivate All Video Capture Devices
- Refresh All Video Capture Devices
- Copy Show Transition
- Copy Hide Transition
- Paste Show Transition
- Paste Hide Transition
- Group Selected Sources
- Toggle Visibility of Selected Sources

---

## WebSocket API

52 vendor commands under the `streamup` namespace. Use them from Streamer.bot, Touch Portal, Stream Deck, or any tool that talks OBS WebSocket. Full protocol docs, with every command's parameters and response fields, plus the events StreamUP sends, at [docs.streamup.tips](https://docs.streamup.tips/obs/streamup_plugin_websocket_api.html).

### Utility
- `GetStreamBitrate`. Current stream bitrate in kbps.
- `GetPluginVersion`. StreamUP version number.
- `CheckRequiredPlugins`. Tells you whether every plugin StreamUP products need is there and up to date. If something's wrong and you're not live or recording, OBS opens a window listing it.
- `GetRecordingOutputPath`. The folder OBS records to.

### Source management
- `ToggleLockAllSources`
- `ToggleLockCurrentSceneSources`
- `RefreshAudioMonitoring`
- `RefreshBrowserSources`
- `GetSelectedSource`
- `GroupSelectedSources`
- `ToggleVisibilitySelectedSources`
- `GroupSceneItems`. Puts named sources in a scene into a group.
- `GetAllSourcesLocked` and `GetCurrentSceneSourcesLocked`. Read back whether sources are locked, so a Stream Deck or Streamer.bot button can stay in sync.
- `GetSelectedVisibility`. Whether any of the selected sources are visible.

### Transitions
- `GetShowTransition` and `SetShowTransition`
- `GetHideTransition` and `SetHideTransition`
- `CopyShowTransition` and `PasteShowTransition`
- `CopyHideTransition` and `PasteHideTransition`

### Source properties
- `GetBlendingMethod` and `SetBlendingMethod`
- `GetDeinterlacing` and `SetDeinterlacing` (disable, discard, retro, blend, blend 2x, linear, linear 2x, yadif, yadif 2x)
- `GetScaleFiltering` and `SetScaleFiltering` (disable, point, bicubic, bilinear, lanczos, area)
- `GetDownmixMono` and `SetDownmixMono`

### UI interaction
- `OpenSourceProperties`
- `OpenSourceFilters`
- `OpenSourceInteraction`
- `OpenSceneFilters`

### File management
- `LoadStreamUpFile`. Load a `.StreamUP` product file by path.
- `GetVLCCurrentFile`. Title of what's playing in a VLC source.

### Products and controls
- `GetMyProducts` and `OpenMyProducts`
- `GetOverlays`. The products that have controls.
- `GetOverlayControls`, `SetOverlayControl` and `ResetOverlayControls`
- `ApplyOverlayPreset`
- `RunOverlayAction`. One of a product's actions, like adding it as a transition.
- `OpenOverlayControls`
- `RegisterOverlay`. Adds a product's controls from its `.StreamUP` file without installing its sources.

### Backup
- `CreateBackup`. Takes a backup with no setup needed and reports how many files went in, whether the stream key was included and how many files your scenes are missing.
- `GetBackupInfo`. Your backup settings and the backups you already have.

There is no restore request on purpose. Restoring replaces your setup and deserves a look at what is in the file first.

### Video capture devices
- `ActivateAllVideoCaptureDevices`
- `DeactivateAllVideoCaptureDevices`
- `RefreshAllVideoCaptureDevices`

---

## Theme Tweaks and Font Checker

### Theme tweaks
These only work while you're using the StreamUP OBS theme, and each has its own switch in Settings > Tools and tweaks: Dock Spacing, Window Polish, Mixer Layout (OBS 32.1+), Source Folders, Source Guide Lines, Studio Mode Polish, Vertical Canvas Styling and Multistream Styling.

The [StreamUP OBS theme](https://streamup.tips/product/streamup-obs-theme) is sold on its own or included with any membership.

### Font Checker
When you install a StreamUP product, the plugin checks whether any text sources reference fonts you don't have installed. If it finds missing ones it shows a dialog with download links so your text doesn't break.

---

## Welcome Screen, About, Patch Notes

- **Welcome Screen.** Shows once on a first install and leads on to Tools and tweaks.
- **Patch Notes.** What's new, with picture cards for this release and every older version folded below. Opens by itself after an update.
- **About.** Version info, credits and support links.
- **Notifications.** Small messages inside OBS for completed actions. Mute them in Settings > General.

---

## Build

Requires OBS Studio 31.1 or newer.

**In-tree build:**
1. Set up OBS Studio: https://obsproject.com/wiki/Install-Instructions
2. Check out this repo to `frontend/plugins/obs-streamup`
3. Add `add_subdirectory(obs-streamup)` to `frontend/plugins/CMakeLists.txt`
4. Rebuild OBS

Either way, get the `shared/obs-streamup-ui` submodule too: `git submodule update --init`. You'll need access to that repo.

**Stand-alone build:** `CMakePresets.json` has presets for Windows, macOS and Linux.
```bash
cmake --preset ubuntu-x86_64
cmake --build --preset ubuntu-x86_64
```

---

## Support

Built and maintained by Andi. It's free and always will be. If it saves you time, consider chucking some support his way. Cheers.

- [**Memberships**](https://StreamUP.tips/premium). Members get every StreamUP plugin and product.
- [**PayPal**](https://www.paypal.me/andilippi). Buy me a beer.
- [**Twitch**](https://www.twitch.tv/andilippi). Come hang out and ask questions.
- [**YouTube**](https://www.youtube.com/andilippi). Tutorials on OBS and streaming.
- [**Discord**](https://discord.com/invite/RnDKRaVCEu). Community support and chat.
