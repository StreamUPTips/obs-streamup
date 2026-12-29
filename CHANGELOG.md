# StreamUP - Changelog

---

## v3.1.0 (unreleased)
**Patch Focus:** The Placeholder source, your StreamUP plugins on the toolbar, and a proper font picker

### New Features
- **Placeholder.** A source you can turn into any other: a picture, a video, a camera, a web page, or something already in OBS. Its name, size, position and filters stay the same.
- **Swap Placeholders From Streamer.bot.** `SetPlaceholder` changes what one shows, and `GetPlaceholder` tells you what's in it.
- **Sound Bands.** Pick the range each source should sit in. The StreamUP Mixer marks it on the meter and shows an arrow when a source is too loud or too quiet. Right-click a source, or use Sound Bands in Options.
- **Your Plugins On The Toolbar.** Add buttons for Hotkey Display, Chapter Marker Manager and Source Explorer, if you have them. Each one's arrow has its quick actions.
- **A Proper Font Picker.** Adjust now shows every font in its own face, with size, bold and italic in the same window.

### Improvements
- **Presets Keep Your Logo.** A product's own presets change the colours and leave your logo, text and font alone.
- **Slimmer Horizontal Mixer.** Each channel is now two slim lines.
- **Tidier Mixer Tabs.** The mixer's tabs are now rounded and line up with your channels.
- **Clearer WebSocket Buttons.** Each StreamUP request now says what it does when you pick it for a toolbar button.
- **Less Work In The Background.** Changing scenes and locking everything now do much less work.
- **Adding Lots Of Scenes.** Installing something with lots of scenes no longer freezes OBS for as long.
- **Quicker Plugin Checks.** Checking your plugins now takes about half the time.
- **Plugins Folder Button.** When a plugin is missing or out of date, one click opens the folder it goes in.
- **Enter In The Scene Organiser.** You can now stop Enter sending a scene live.
- **Installing Products On Mac And Linux.** Install a Product, Check Product Requirements and Browse Products are in the menu there too. If a product needs Streamer.bot, StreamUP tells you before installing it.
- **Taking A Dock Out Of A MultiDock.** Drag it out by its title, press its pop-out button, right-click it, or use the new minus button and pick it. It floats next to the MultiDock, ready to put where you like.
- **Dragging A Dock Into A MultiDock.** Drag a dock over a MultiDock and two boxes show up. Drop it on one to put it inside, or on the other to make it a tab next to the MultiDock.

### Bug Fixes
- **Deleting A Scene.** It could crash OBS a moment later if another plugin was still using that scene.
- **Windows At Startup.** Welcome could open every time OBS started, until you opened Tools and tweaks.
- **Replay Buffer Button.** In Advanced output mode, the toolbar button went missing each time OBS started (#57).
- **Pause Button.** In Advanced output mode, the toolbar button could go missing while you recorded.
- **Renaming In Studio Mode.** Pressing Enter to finish renaming a scene could send it live.
- **MultiDock Sizes.** Docks inside a MultiDock come back the size you left them.
- **Docks In A Closed MultiDock.** Opening one now opens its MultiDock too. Before, OBS said it was open and nothing showed.
- **Media In Backups.** The Media tab in Restore now lists the files in your backup.
- **Folders In Custom Tabs.** They keep their colour and icon.
- **Adjustment Layer Icon.** It shows its own icon again on OBS 32.2 and newer.
- **Toolbar Icon Picker.** Its tabs no longer overlap.
- **Mixer Layout.** This tweak now leaves horizontal mixers alone.
- **Narrow Mixer.** The StreamUP Mixer can now be made less than half as wide as before.
- **Advanced Audio Button.** The mixer's cog could turn black when you resized the dock, so you couldn't see it on a dark theme.
- **The Mixer On OBS 31.** Buttons and menus showed code names like `Basic.AudioMixer.Options`, and the monitoring and layout buttons were blank. They all show properly now.
- **Refreshing Cameras Over WebSocket.** `RefreshAllVideoCaptureDevices` turned your cameras off and never turned them back on.
- **WebSocket Commands.** The window now lists grouping, showing and hiding the sources you have selected, and checking whether sources are locked.
- **Adjustment Layer.** Hide Originals could show sources you'd hidden yourself. It now only puts back what it hid, and hidden media keeps playing.
- **Studio Mode.** Clicking a scene in Favourites, Recent or your own tabs now only previews it, and double-clicking sends it live, the same as the Scenes tab. Duplicating a scene no longer puts the copy live.
- **Tools In Studio Mode.** The selected source tools and hotkeys now work on the scene you're previewing.
- **Deleting A Folder.** It could freeze or crash OBS. The scenes inside are always kept.
- **Folder Names.** A name made only of spaces could crash OBS.
- **Hidden Scenes.** They no longer carry over into another scene collection.
- **Collection Names.** A collection with `?`, `:` or `/` in its name now keeps its folders and tabs.
- **A Locked Scene Organiser.** The keyboard can't rename or delete while it's locked.
- **Hotkeys.** F13 to F24, the number pad, punctuation and Shift with a number all work. Before, they could wipe the hotkey you had.
- **Restore.** If a file couldn't be put back, every later close of OBS could write the old backup over your newer scenes. It now tries once more, then tells you.
- **Restore And Close OBS.** The button now closes OBS, as it says.
- **Closing OBS On A Mac.** Lots of StreamUP pop-up messages with the screen locked could leave OBS stuck as it closed.
- **First Launch On Mac And Linux.** StreamUP's windows use your theme's colours straight away, not after a restart.
- **Themes In A Restore.** Restoring on a new computer now brings your themes too.
- **What Backups Save.** They now include masks, LUTs, image slideshows and VLC playlists, and leave out your WebSocket password unless you choose to include logins.
- **Settings Kept Safe.** If OBS closes part way through a save, StreamUP goes back to your last good settings instead of starting again.
- **Changing Theme.** Leaving the StreamUP theme could remove the buttons in Aitum's docks.
- **Turning Multi-Dock Off.** Its docks go back to OBS instead of disappearing.
- **Toolbar Edits.** They're saved if OBS closes before you press Done.
- **Installing A Damaged File.** StreamUP now tells you it couldn't install it, instead of saying Installed.
- **Plugins Window.** Checking again no longer opens a second window.
- **Icon Picker.** Icons that didn't exist no longer show as blanks.
- **Help Links.** The Documentation buttons open docs.streamup.tips.

---

## v3.0.0 (28 Nov '26)
**Patch Focus:** StreamUP 3.0, a major update. The StreamUP Mixer, products you can customise right inside OBS, My Products, every part of StreamUP on one Tools and tweaks page, installs that only check the plugins a product needs, and calmer windows throughout

### Headlines
- **The StreamUP Mixer.** An audio mixer dock with tabs, so your mic, alerts and music each get their own page
- **Adjust your products in OBS.** Newer StreamUP products can be customised right inside OBS, no Streamer.bot needed: colours, fonts (Google Fonts included), your own logo and timings, all in one window
- **My Products.** Every StreamUP product in your collection in one list, with its picture and Adjust or Go to scene one click away
- **Tools and tweaks.** The first tab of Settings: every part of StreamUP as a card with a preview, one line and a switch. A part that is off costs OBS nothing
- **Smarter installs.** Installing a product checks just the plugins that product uses, and ends on an Installed card with the next step
- **Calmer windows.** One line per setting with the detail behind a ?, status shown as coloured pills, and small toasts inside OBS instead of tray balloons

### New Features
- Tools and tweaks, the first tab of StreamUP Settings: every part of StreamUP as a card with a preview, one line, a switch and a Show me button. It opens for new users and after an update that adds a part, with the new parts marked New
- Every WebSocket request answers "is switched off" when its part of StreamUP is off
- The StreamUP Mixer: tabs, your own order on each tab, an Unassigned tab for new sources, and Ctrl drop to show a source on two tabs
- The mixer does everything OBS's own mixer does, with the same parts, so every theme styles it like the native mixer
- Each mixer tab can follow the mixer setting for inactive and hidden sources, or always show or always hide them
- My Products: every StreamUP product in your collection, grouped by category, with a sidebar, search, and Adjust or Go to scene on every row. It replaces the Overlays menu
- An Installed card after every install: the product's picture, its name, and Adjust or Go to scene
- Install a Product asks for the file first, then only for the plugins that product uses
- Products can ship a picture and a category in their manifest, embedded in the .StreamUP file itself
- Transition products get a Use as My Transition button, and can offer sliders for their duration and swap point
- A font picker with every installed font and the Google Fonts catalogue, which downloads and installs a Google font for you
- Slider values can be typed into the box beside each slider
- An image control in product controls: pick your own logo, with a preview
- Product authors can mark rare controls `"advanced": true` to fold them under More options
- Right-click a nested scene, or a Source Clone of one, in the Sources docks and pick Go to this scene
- A .StreamUP file can install scenes onto the Aitum Vertical canvas
- Choose the StreamUP Dock's buttons from the dock's own right-click
- What's new opens on picture cards for this release, with every older version folded below
- Video links: What's new and each part's Show me link to its video on YouTube. The links come from api.streamup.tips/videos, so new videos appear without an update
- New WebSocket requests: GroupSceneItems, RegisterOverlay, RunOverlayAction, GetMyProducts and OpenMyProducts
- Aitum Multistream dock styling, and Sources dock groups that look like Scene Organiser folders, on the StreamUP theme
- One Windows download for every OBS version
- One StreamUP window at start-up: a Welcome page on a first install, What's new after an update, either leading on to Tools and tweaks in Settings
- Show me opens the part's clip big, says how to turn it on, and points at it in OBS. A part can link a video
- A StreamUP Theme section in Tools and tweaks holds every theme-only tweak, and says when the theme is not in use
- Closing Settings after a change in Tools and tweaks that needs a restart offers to restart OBS
- Products can list the fonts they need with a link for each, shown as a Get button when one is missing
- Product sliders with no range of their own use the range of the OBS setting they change

### Improvements
- A part that is switched off now costs OBS nothing: no event filters, timers, callbacks or scans left running. Most parts switch straight away; the docks and the Adjustment Layer say when they need a restart
- The StreamUP menu is tidier: products first, then Quick Actions, Multi-Dock, Backup and plugin updates, then Settings, with Help in its own submenu. Parts that are off drop out of it
- Settings has fewer tabs and one line per setting. The theme tweaks live in Tools and tweaks, the plugin check is a button on General, and the rare Scene Organiser settings fold away
- Every StreamUP window follows the active StreamUP theme variant (surfaces, accent, borders, menus), with The Andi's gold and charcoal under any other theme
- Drop-downs open as one rounded panel; toolbar icons sit centred on whole pixels; the Edit toolbar window is roomier with sections, drag grips and a panel for the selected item
- Hotkeys you have set come first; the rest fold under Not set
- Backup settings lead with when your last backup was made
- The plugins window shows a pill per problem and one row per plugin with a Get button, plugins that are not loading or switched off included
- Every Settings tab is in boxed sections, and a tab whose part is switched off says so above its settings
- Tooltips work in every StreamUP window, and the icons come from one icon set
- Toasts are a small rounded pill that fades in
- Multi-Docks open floating over OBS, and come back where they were when Multi-Dock is switched off and on
- Quick Actions and every StreamUP message show a small toast inside OBS
- About is one line, the StreamUP Membership card, and the rest under Learn more
- WebSocket Commands has search and one Copy button, with OBS Raw or Streamer.bot picked at the top
- Product controls put their description behind a ?, and the logo control shows the picture instead of a file path
- Switching off the Adjustment Layer says how many scenes use it first
- The StreamUP Mixer's meters stop redrawing while the mixer is closed or hidden
- Overlay Controls work on vertical scenes and inside groups, and the Layout preview is a live OBS display
- Product controls open about five times faster (Aura: 1.7 s down to 0.3 s)
- StreamUP windows and the floating StreamUP Mixer open over OBS, on the screen OBS is on
- A product made for a newer StreamUP still loads its controls

### Bug Fixes
- Switching StreamUP Hotkeys off could lose their key bindings on the next save
- The Scene Organiser right-click menu showed a raw text key instead of Adjust
- Slider value boxes cut off longer values such as "2800 ms" and "2.00×"
- Studio Mode added another transition slider marker every time it was turned on
- The Vertical Canvas buttons' style grew a little every time the dock refreshed
- Moving parts on the Layout page made OBS stutter
- Folder guide lines were painted twice at every corner, leaving bright dots
- The Multistream settings window had white on white tabs on the StreamUP theme

---

## v2.4.2 (17 Nov '26)
**Patch Focus:** The Restore button stays on screen, and MultiDocks take up less room

### Improvements
- The MultiDock toolbar follows OBS's View > Dock Toolbars (Show Toolbars on older OBS), so turning toolbars off hides the + and lock bar too
- Right click a MultiDock's title bar or any empty space inside it for Add Dock and Lock Docks, so both are still there with the toolbar hidden

### Bug Fixes
- Restoring a backup with media made the window taller than a 1080p screen, so the Restore button was out of reach, even with Tab. The window fits your screen now and the middle scrolls, so the buttons always stay in view. The Backup window does the same
- On OBS 30 to 32 the plugin check says not to press Download (those links can be OBS 33 builds that never load, so the update prompt never cleared) and to use the Website Link instead
- With OBS on a smaller or scaled screen (1080p at 125%), the window listing the plugins a product needs ran off the bottom, so Install anyway and Cancel were out of reach. It fits the screen OBS is on now and the list scrolls. Every StreamUP window that sizes itself to its content does the same
- The Restore window's contents tabs ran into each other once a backup carried media. The tabs use short names now
- The plugin check is ready for plugins with separate OBS 33 and older builds: once the plugin list names the older build, OBS 30 to 32 is checked against it and Get downloads it, and a plugin whose newest build needs OBS 33 is no longer reported out of date there

---

## v2.4.1 (29 Sep '26)
**Patch Focus:** Scene Organiser folders that follow your collections, Aitum Vertical fixes, multi select on tabs, plus hotkey and light theme fixes

### Improvements
- Add to Tab works on everything you have selected, not just one scene at a time
- Folders can be added to a tab too, and bring everything inside them with them
- New Tab on a folder makes a tab from that folder, with its name filled in for you
- Multi select on custom tabs, so you can drag a run of scenes into a folder, or remove them, in one go
- Move to Tab in the tab menu sends your selection to another tab and takes it out of this one

### Bug Fixes
- Refresh Audio Monitoring works on OBS 33. OBS 33 changed how monitoring is stored, and the old way filled the OBS log with warnings every time it ran
- Undo keeps Monitor Only on OBS 33. OBS 33 has no Monitor Only mode of its own, so it comes back as monitoring on with the source muted, which is what it always meant
- The icon picker finds OBS's own theme icons again when StreamUP is installed in the new OBS 33 plugin folder
- Ready for OBS 33 and 34. The installer puts the plugin where OBS 33 looks for it now: C:\ProgramData\obs-studio\plugins for a normal OBS install, or inside the OBS folder for a portable one. It still works on OBS 31 and 32, and it will keep working when OBS 34 stops loading plugins from the old folders.
- Duplicating, renaming or importing a scene collection left the Scene Organiser empty. Your folders, tabs, icons and hidden scenes are saved inside the scene collection now, so they go wherever it goes. Thanks to CanadianIceTech for the report
- A hotkey set to a key StreamUP could not read would fire on every key you pressed. Keys it cannot read are left unbound now
- The icons in the WebSocket and hotkey button windows were white on light themes, so you could barely see them
- Lock All Sources and Lock Current Scene Sources ignored the Aitum Vertical canvas. Lock All covers every canvas now, and Lock Current does the live main and vertical scenes together
- Scenes in the Vertical Scene Organiser fell out of their folders every time OBS closed, and lost their icons and colours with them. They stay where you put them now
- Duplicating a vertical scene could empty a group it shared with other vertical scenes, and the copy would not link to a main scene
- Renaming a scene in the Scene Organiser squashed the name down to a sliver on some themes. The rename box fits the row now
- Rearranging a tab quietly dropped any hidden scenes from it. They stay in the tab now
- The remove button did nothing on a custom tab
- Building on Linux with Qt 6.10 failed. Thanks to phedders for the report and the fix

---

## v2.4.0 (14 Sep '26)
**Patch Focus:** Scene Organiser tabs, undo and custom icons, MultiDock and Vertical Canvas polish

### New Features
- Tabs in the Scene Organiser. Favourites, Recent, and as many of your own as you like, saved per scene collection
- Undo and redo. Ctrl+Z covers moves, folders, renames and colours
- Multi select, so you can drag a run of scenes at once
- Custom icons on scenes and folders, from your OBS theme or an image off your drive
- Emoji and symbol icons, with a searchable picker, or paste in any character you like
- Icon colours, including on the default icon
- Folders show an open or a closed icon
- Folder guide lines down the tree, with a switch in Settings, Scene Organiser
- Search works on every tab, and Enter sends the top scene straight to program
- Linked Scenes in the Vertical Scene Organiser, shared with Aitum's own list
- The Vertical Canvas control row is a proper toolbar on the StreamUP theme
- The virtual camera button goes green while the camera is running

### Improvements
- The daily backup runs at startup instead of on close, so OBS closes clean
- The Scene Organiser keeps a backup of your folder layout every time it saves
- MultiDocks can be dragged narrower, and a wide dock inside no longer sets the floor for the whole thing
- Rounded corners on the MultiDock body on the StreamUP theme

### Bug Fixes
- Closing OBS could take it down when a dock was captured in a MultiDock
- Switching scene collections could wipe a collection's Scene Organiser folders
- The live scene and row hover follow your theme again. Thanks to Mapsking for the report
- Moving a folder could leave a copy of a scene behind
- Dragging a folder into another folder left an empty copy of it behind
- Selecting a folder made the live scene look selected too
- Renaming a scene emptied your favourites, tabs and hidden scenes
- Dragging while searching could drop a scene in the wrong place
- The stream and record timers in the Vertical Canvas dock were cut off
- The MultiDock toolbar was taller than every other one
- The toolbar edit panel opened off screen
- Plugins you switched off no longer nag you at every start
- Old dock entries left behind in a saved layout are cleared out
- The bullet in StreamUP window titles showed as garbled characters on Linux
- A linked folder in your themes or config could send the backup round in circles until it ate all your memory
- "No icon" in the WebSocket and hotkey button windows was cut down to "lo ico". The preview box widens to fit the text now
- The Backup settings still said the daily backup runs as OBS closes. It says when OBS starts now, which is what it does

---

## v2.3.2 (15 Aug '26)
**Patch Focus:** Scene collection crash fix

### Bug Fixes
- Switching to another scene collection could leave OBS saying not all sources were cleared, and then hang or close on you. StreamUP watches the scene you are working in so it can tell Streamer.bot and your Stream Deck what you have selected, and it was still holding that scene while OBS was trying to pack the old collection away. It lets go before the switch starts now, and picks the new scene up once the new collection has loaded. Closing OBS is handled the same way

---

## v2.3.1 (13 Aug '26)
**Patch Focus:** Vertical canvas fixes

### Bug Fixes
- A scene created in the Vertical Scene Organiser could not be switched to by clicking it. We asked Aitum to do the switch and took its answer as done, but the answer only tells you the request arrived, not that anything happened. Aitum matches the name against a list it builds from its own add button, so a scene added any other way is unknown to it and the switch is quietly dropped. We check the result now, and switch the scene ourselves when Aitum has not. The scene was always created properly, and still turns up in Aitum's own dock after a restart
- The green on air marker in the Vertical Scene Organiser stayed on whichever scene was live when the dock loaded. Aitum switches through its own transition, which sits on the canvas and never moves, so nothing was ever raised to say the scene had changed. The vertical dock now checks for itself, once a second, and only redraws when the answer changes

---

## v2.3.0 (13 Aug '26)
**Patch Focus:** Backup and restore, the status bar on your toolbar, vertical canvas Scene Organiser, plugin check improvements

### New Features
- Spacers that fill the space that is left. Tick Fill available space on a spacer and instead of a set width it takes whatever the bar has spare, so your buttons can sit on the left and your stats on the right, and a second one gives you a group in the middle too. The toolbar alignment setting moves the whole bar at once and cannot say that, so a flexible spacer takes over from it wherever you use one. It is also the first thing to give room back when the bar runs short, which means the spacers you sized by hand keep the sizes you gave them
- Right click a status readout to reset it. Missed frames counts up for as long as OBS has been open, so a morning of dropped frames used to follow you into the evening's stream. Resetting leaves OBS's own counter alone and just counts from the moment you asked, and the status message can be dismissed early the same way. The clocks and the live readings do not offer it, since a recording time that can be zeroed is a recording time that lies
- The OBS status bar readouts, on your toolbar. CPU, frame rate, missed frames, recording time, stream time, stream bitrate, recording bitrate and a status message are all items you drag onto the bar and order like anything else. Each one is an icon and a value, the way the status bar reads, with the full name on hover. The icon can be turned off if you would rather have just the number, and the two clocks can hold hours from the start instead of changing shape when they pass an hour. They are read-only, one timer runs the lot at 1Hz, and each value is pinned to the width of the widest reading it can ever show so the bar does not jitter every second while you stream. Dock the toolbar down the side and every item stacks, icon above value, and switches to a shorter form, so the bar stays as narrow as it was. The message item takes no room at all until there is something to say. The messages are derived from OBS's own events rather than read off its status bar widget, which is private and would break without warning, so the wording is ours and will not match OBS word for word. Your OBS status bar is untouched, this puts the same numbers where you want them
- Toolbar buttons that fire an obs-websocket request. Choose from the standard obs-websocket requests, StreamUP's own, or name another plugin's vendor and request by hand. Common requests give you real fields with your scenes, sources and transitions as dropdowns, and there is a raw JSON box for the rest
- Requests that return something show it. Anything that answers back, like GetStats or GetRecordStatus, pops a small readout next to the button, and the full result goes on your clipboard at the same time ready to paste. Failures show why. Requests that just do a thing and return nothing stay silent
- Toolbar buttons with no icon show their name instead of an empty square, so you can always find them on the bar and while editing
- Transition Override in the Scene Organiser right click menu, the same as the OBS scene list. Pick a transition and a duration for a scene, or None to clear it. It is stored where OBS stores its own, so an override set here shows up in the OBS scene list and the other way round. Main canvas only, since the vertical canvas switches scenes through Aitum's own transition and never reads it
- The toolbar editor is rebuilt. Right click the toolbar, pick Edit Toolbar, and the bar itself is what you edit: drag items onto it from the panel alongside, drag them along to reorder, drag them off to remove, and click anything to change its settings. No separate window guessing at the result, because you are working on the real toolbar throughout. Existing layouts are carried across, with a one-time note explaining the change
- Back up and restore your whole OBS setup. One file holds your scene collections, profiles, plugin settings, themes and OBS settings. Browser caches and logs are skipped, so a setup that fills 563MB on disk backs up to about 500KB. Backups happen on their own as OBS closes, once a day, keeping the last 10. Restoring shows you what is in the file first, warns about any plugins you no longer have, saves a safety copy of your current setup, then puts everything back as OBS shuts down and tells you how it went when you reopen. Your stream key is left out of manual backups by default so they are safe to share, and kept in the automatic ones since those stay on your machine. Works the same on a normal install or a portable one, and can be switched off in Settings > Plugins
- Restore just the bit you lost. Pick which parts come back, scene collections, profiles, plugin settings, themes or OBS settings, and within scene collections pick exactly which ones, with Select all and Select none. Anything you leave unticked is never even unpacked. Files that already match are left alone, so restoring one lost collection out of thirty writes one file
- A second Scene Organiser for Aitum's Vertical Canvas plugin. Same folders, colours, search and drag and drop as the main one, just pointed at your vertical scenes. The dock turns up on its own once the vertical canvas is running and keeps its own folder layout, so your vertical scenes are not mixed in with your main ones. Clicking a scene switches it through Aitum's own transition
- Open Folder on failed plugins. When a plugin fails to load, the check dialog gets an Open Folder button that opens the folder with the module file highlighted, so you can remove or replace it. Hover the plugin's status to see why it would not load, pulled from your OBS log
- The plugin check now spots plugins that are installed but switched off, either turned off in OBS's own Plugin Manager or blocked because OBS is in Safe Mode. They used to show up as missing, sending you off to download something you already had. They now get their own section telling you where to switch them back on. A required plugin being off always shows, even if you have skipped other reminders
- Custom source icon for the Adjustment Layer. On OBS 32.2 and newer it shows its own icon in the Add Source list and the audio mixer instead of the generic colour icon. Older OBS versions keep the default icon
- Two new WebSocket requests for backups. CreateBackup takes a backup with no setup needed and reports how many files went in, whether the stream key was included and how many files your scenes are missing. GetBackupInfo reports your backup settings and lists the backups you already have. There is no restore request on purpose, since restoring replaces your setup and deserves a look at what is in the file first
- Backing up checks every file your scenes point at and tells you which ones are no longer on disk. Those sources are already broken in OBS, nothing has ever told you which. The list shows the path and the scene collection that wants it, you can right-click any row to copy the name or path, and you can export the lot to a text file or spreadsheet
- Toolbar alignment. New Start / Centre / End dropdown in Settings, Toolbar tab. Works the same way when the toolbar is docked left or right, so Start becomes top and End becomes bottom. The StreamUP settings button stays pinned at the far end either way
- New WebSocket requests to read back whether sources are locked, either every source or just the current scene, and whether the selected source is visible, so a Stream Deck or Streamer.bot button can stay in sync with what is actually happening in OBS

### Improvements
- Toolbar spacers resize while you edit them. Select one and set its size, or grab its edge on the toolbar and drag. It is drawn at its real size throughout and the toolbar updates live. Cancel puts everything back
- MultiDocks go narrower. The minimum width was 400px, which at 125% display scaling was really 500px. The floor is down to 120px, and docks living inside a MultiDock no longer force their own width onto it, so a single wide dock like Twitch chat cannot hold the whole thing open. Docks pulled back out keep their original sizing
- Windows fit their contents. Small StreamUP windows were being inflated to a fixed 420x360 and then spreading their contents down the middle to fill the space. That size is now only what a window opens at when it has no size of its own. The Plugin Updates window sizes to its list instead of always opening 620px tall with one plugin in it
- The mixer mute button shows a muted speaker glyph when a source is muted, so you can tell muted from live at a glance
- StreamUP windows resize. Grab any edge or corner and drag. The smaller windows also open a bit taller by default
- The toolbar background matches the OBS window behind it instead of sitting on it as a lighter panel
- Grouping works with a single source selected. It used to need at least two, though OBS is happy with one

### Bug Fixes
- Toolbar spacers no longer collapse to nothing when the toolbar is docked left or right. They were built before OBS had told the toolbar where it was going to sit, so they were sized for a horizontal run and then rebuilt from whatever they happened to measure on screen, which was nothing. Opening the toolbar settings and pressing Save is no longer part of starting OBS
- The toolbar sits against the edge of the window it is docked to. It was floating 9px clear of it, which came from the padding StreamUP puts around the main window so your docks are not jammed into the corners. That padding is now dropped on whichever edge the toolbar is on, and put back when you move it
- The toolbar is one thickness wherever you dock it, and it hugs the buttons. There was 16px of chrome around them that never changed, so picking Small, Medium or Large barely moved anything, only 35px to 45px across the whole range. That is down to 6px, so the sizes read as actual sizes now
- Coloured scenes in the Scene Organiser are painted once. The colour was going on up to 3 times over: once as the row background, once as the theme's selection highlight, and once as StreamUP's own rounded fill. The preset colours are partly see through, so every extra layer stacked into a dark band around a brighter middle. Selecting a coloured scene now keeps that scene's colour, just brighter, instead of blending it with the theme's blue
- Fixed a crash when adding a WebSocket button for a request that takes a scene name. Building the scene dropdown freed the list OBS handed back the wrong way and corrupted memory, so OBS would go down there and then or a minute later with no crash report
- WebSocket buttons no longer disappear when you finish editing. They saved correctly, then a stale check threw them away the moment the toolbar reloaded
- The hotkey picker names your scenes. Every scene switch hotkey was called "Switch to scene" with nothing to tell them apart, because OBS registers them on the scene itself and StreamUP was reading the hotkey's name instead of asking which scene it belonged to. The same fault put every source's Mute under one source, and meant a mute button could fire at the wrong source. Hotkey buttons made before this update still work, but any that mute or unmute a specific source are worth adding again
- The hotkey picker shows the keys a hotkey is actually bound to. Every row used to read "Not bound" whether it was or not
- Toolbar separators are visible on a side-docked toolbar. They were given a thickness but nothing across, so they have been rendering as nothing wide for as long as side docking has existed
- Dragging a StreamUP window between monitors could leave it blank until you let go of the mouse. It now repaints as it crosses
- Pressing Enter in a StreamUP confirmation box used to trigger Cancel, because that is where the keyboard focus landed
- Mixer strips relabelled to the wrong source name when two sources shared the same prefix. Full names now only apply on a unique match
- OBS 32.2 was flashing raw black icons on the mixer buttons. They now re-tint to the theme colour whenever the icon changes
- The Audio Monitoring header was clipping its text. It now holds open to fit the full label
- If a docked panel loaded late, like the Twitch info dock, StreamUP could drop it from your MultiDock on the next restart. It now holds onto docks it has not seen yet and keeps trying to restore them
- Fixed a crash on OBS shutdown, caused by StreamUP letting go of a scene it was watching a little too late in the process
- The wizard's Save & Continue button was showing a double ampersand. The button paints its own text, so it never needed the ampersand doubling
- In the Scene Organiser's double-click switch mode, a click could accidentally start renaming a scene. Renaming is now F2 or right-click, Rename. Never a click
- Plugins that never print their version to the OBS log used to vanish from the Installed Plugins list, which made it look like you had not installed them. They now show as "Not checked", with a hover telling you why and pointing you at the plugin's own page

---

## v2.2.4 (6 Jul '26)
**Patch Focus:** Shared StreamUP UI design system

### Improvements
- Every StreamUP window and dialog now shares one look. Rounded cards, soft shadows, matching pill buttons and dividers
- Windows scale with your text size. Turn up the Windows "Make text bigger" or display scaling setting and StreamUP windows grow to match instead of staying tiny. No change at 100%
- Confirmations, rename boxes and the colour picker are styled in StreamUP instead of the plain OS dialogs
- Built-in colour picker. Picking a folder or scene colour in the Scene Organiser uses a proper StreamUP picker with a colour square, hue strip, hex field and saved swatches
- Buttons line up Cancel on the left, confirm on the right. Anything destructive, like removing a scene or resetting the toolbar, gets a red button
- Theme preview images slide between shots instead of snapping, with rounded corners, arrows inside the image and dot markers along the bottom
- The Scene Organiser always highlights whatever scene is live on stream. In Studio Mode your selected preview scene shows in a different colour, and you can move up and down with the arrow keys then press Enter to cut to it
- The scene and source icons in the Scene Organiser now match the ones in the normal OBS list

### Bug Fixes
- The patch notes window stopped opening after the UI rework
- The show and hide transition tools, and a few source settings, could not find a source if it lived inside a group

---

## v2.2.3 (10 May '26)
**Patch Focus:** Toolbar sizing, Plugins picker and setup wizard

### New Features
- Toolbar Size. New Small / Medium / Large dropdown in Settings, Toolbar tab. Scales icon size and button padding together so buttons stay balanced at every tier
- Plugins picker. One place to turn each piece of StreamUP on or off, new tab in Settings. Soft toggles flip instantly, the rest show a "Restart required" badge. The first-launch wizard runs on fresh installs and after version bumps
- Adjustment Layer auto-position, on by default. The layer slots itself just above the lowest included source so the composite paints in the right z-band, leaving un-included sources untouched
- Switch to New Scene on Create, a new Scene Organiser setting, off by default. In Studio Mode it only sets the preview, never goes to program

### Bug Fixes
- Adjustment Layer originals stayed invisible after restarting OBS. The layer now adopts already-hidden included items on first tick
- Scene Organiser item height defaulted to 100% on fresh installs even though the in-code defaults and the upgrader used 50%
- The Windows installer was shipping with a blank AppId
- Rows in the plugin updates table were getting clipped flat on high-DPI displays
- The wizard's Save & Continue button rendered as "Save  continue" because Qt was eating the ampersand as a mnemonic prefix

---

## v2.2.2 (14 Apr '26)
**Patch Focus:** Toolbar theming

### Improvements
- Stripped custom sizing so the toolbar follows OBS theme standards
- Table row heights and theme styling now re-apply correctly when switching themes, without a restart

### Bug Fixes
- Fixed leaked source references when duplicating scenes from the Scene Organiser

---

## v2.2.1 (12 Apr '26)
**Patch Focus:** Adjustment Layer fix

### Bug Fixes
- Fixed sources flickering on and off during scene transitions when using the Adjustment Layer with "Hide Originals" enabled. Visibility changes are now deferred until the transition completes

---

## v2.2.0 (11 Apr '26)
**Patch Focus:** Adjustment Layer source and UI refresh

### New Features
- Adjustment Layer source. A new source type that applies filters to everything beneath it in your scene, without duplicating filters across multiple sources
- The visibility button in the StreamUP dock now reflects the actual state of your selected sources

### Improvements
- UI refresh across the whole plugin to match the OBS theme palette properly. Dialogs, buttons, dropdowns and input fields all sit better inside OBS
- Redesigned About window with a condensed layout and a cleaner header
- Redesigned patch notes. Each version lives in its own collapsible card
- The dock config dialog was reworked into a cleaner section and card layout
- Only one hotkey can be recorded at a time, so you cannot accidentally capture input into multiple slots
- Better buttons in the MultiDock interface and cleaner section dividers in the Hotkeys menu

### Bug Fixes
- Fixed a crash when opening the Toolbar Configurator
- Fixed several crashes caused by frameless dialogs being closed in the wrong order
- Added thread safety and null checks across the plugin to prevent rare crashes
- Filled in missing translations and fixed a bullet point encoding issue in some languages

---

## v2.1.8
**Patch Focus:** Crash fix

### Bug Fixes
- Fixed a crash when changing scene collections

---

## v2.1.7 (20 Mar '26)
**Patch Focus:** Memory and stability

### Improvements & Bug Fixes
- Fixed several memory leaks, including when loading StreamUP products and using WebSocket bitrate requests. This should noticeably reduce memory usage over long sessions
- Improved dock restoration reliability and fixed MultiDocks losing their layout after restarting OBS
- Fixed show/hide transitions failing on certain error paths when set via WebSocket
- Theme changes are now detected automatically without restarting OBS
- Improved plugin state handling to prevent issues when multiple parts of the plugin access shared data at the same time
- Removed unused code, consolidated duplicate styling, and improved the shutdown sequence to clean up all UI enhancements

---

## v2.1.6 (26 Jan '26)
**Patch Focus:** OBS 32.1 support and mixer enhancements

### New Features
- Full compatibility with OBS Studio 32.1
- Font checker. StreamUP checks for missing fonts when installing products and shows a warning dialog with download links if any are not installed
- Advanced Audio Properties shows dynamic icons for each source's current monitoring state
- Rounded hover styling for source name labels in the audio mixer when using StreamUP themes
- Colour preview pill styling for StreamUP themes

### Improvements & Bug Fixes
- Scene Organiser item height range expanded from 50-200% to 10-200%, with a new default of 50%
- Mixer styling enhancements now only apply on OBS 32.1+ to avoid issues on older versions
- Fixed the MultiDock lock state resetting to unlocked after restarting OBS
- Split "Disable Scene Switching in Studio Mode" into two settings, one for preview switching (single-click) and one for transitions (double-click)
- Fixed Scene Organiser folders and order being lost on restart, particularly on scene collections with special characters
- Fixed rounded corners on the Studio Mode program display so it matches the preview
- Improved theme preview and context bar layout, with better main window padding and spacing
- Fixed centring of status dots in the Advanced Audio Properties grid
- Added proper StreamUP theme checks to all UI enhancement functions so they do not interfere with other themes

---

## v2.1.5 (28 Oct '25)
**Patch Focus:** Scene Organiser fixes

### Improvements & Bug Fixes
- Fixed saving and colour issues in the Scene Organiser
- Removed the temporary Group Toolbar functionality
- Fixed a separator bug

---

## v2.1.4 (24 Oct '25)
**Patch Focus:** Sizing controls and settings persistence

### New Features
- Scene Organiser item height slider (50-200%). Both icons and text scale together
- Toolbar icon size control between 10-24px
- Optional setting to prevent accidental scene changes when clicking in the Scene Organiser during Studio Mode
- New hotkey and WebSocket commands to add selected sources to groups
- Studio Mode mid-point transition UI

### Improvements & Bug Fixes
- Fixed settings, especially toolbar configuration, not saving properly when OBS closed
- The Scene Organiser height slider is now right-aligned in settings
- Improved MultiDock theme consistency
- Added active backgrounds to toolbar buttons
- Removed borders from native OBS docks and general interface cleanup
- Fixed glitches when loading docks
- Fixed image and group source handling
- Plugin manager and inner dock host improvements

---

## v2.1.3 (11 Oct '25)
**Patch Focus:** Transitions and Scene Organiser controls

### New Features
- Adjustable Scene Organiser dock height
- Copy and paste show/hide transitions between sources, available as a hotkey or WebSocket command
- "Don't remind" checkbox to stop plugin update notifications
- Early Access banner showing new features and supporter perks
- Scene Organiser expand/collapse all button that updates based on folder states

### Improvements & Bug Fixes
- Resolved memory leaks
- Fixed video capture device control buttons not working properly in multi-device setups
- Various hotkey and WebSocket additions and improvements
- Fixed the display of supporter names in the credits
- Fixed clearing the Scene Organiser search bar collapsing all folders instead of restoring their previous state

---

## v2.1.2 (5 Oct '25)
**Patch Focus:** Scene Organiser sorting

### New Features
- Automatic sorting of scenes and folders, alphabetically (A-Z or Z-A), newest first, or oldest first
- Right-click sorting in the Scene Organiser, without going into settings
- The Scene Organiser remembers which folders were expanded when you restart OBS

### Improvements & Bug Fixes
- Fixed the plugin update checker not working correctly
- Scene Organiser stability and performance improvements
- Fixed missing command descriptions in the WebSocket Commands window

---

## v2.1.1 (1 Oct '25)
**Patch Focus:** SceneTree import and localisation

### New Features
- Scene Tree importer. Import your existing SceneTree plugin configuration into the Scene Organiser
- Hide scenes in the Scene Organiser
- Chinese (zh-CN) localisation, thanks to ZRdRy

### Improvements & Bug Fixes
- Fixed scene collection save issues
- Fixed the plugin-not-loaded check
- Fixed the product installation process
- Added the libsimde-dev dependency for Ubuntu builds
- Scene Organiser reset improvements

---

## v2.1.0 (23 Sep '25)
**Patch Focus:** Complete rebuild

The plugin was rebuilt from scratch after months of work. It remains completely free.

### New Features
- Complete interface redesign, with a matching StreamUP OBS theme available to monthly supporters
- New welcome screen showing what's new, how to support the project, the supporter list and the important links
- StreamUP Toolbar. The OBS Controls dock is bulky and wastes space, so this gives you the controls, hotkeys and StreamUP settings in a slimmer strip. Position it at the top, left, right or bottom of OBS. Enable it in StreamUP > Settings
- MultiDock system. Combine multiple docks into one, so you can build themed setups like a single Vertical Canvas dock holding everything for vertical streaming
- Scene Organiser. Organise scenes into folders and colour code them, based on the SceneTree plugin by DigitOtter, with a scene search added
- WebSocket Commands window at StreamUP > WebSocket Commands. Copy OBSRaw requests directly, or CPH (custom C#) code for Streamer.Bot when enabled in settings
- Dedicated hotkeys menu that integrates with OBS, so it is easier to tell which hotkeys belong to StreamUP. They still appear in the main OBS hotkeys menu
- Input capture device management. Enable all devices, disable all devices, or refresh them. Available from StreamUP > Tools, WebSocket, a hotkey, or the StreamUP dock

### Improvements
- OBS starts faster because the plugin update check now runs after startup instead of during it
- Options in StreamUP > Tools trigger their function directly instead of opening a separate window

---

## v1.7.1 (9 Jun '25)
- Fixed the menu on Mac and Linux

---

## v1.7.0 (29 May '25)
- Added hotkeys and WebSocket shortcuts
- New toolbar menu
- Load a StreamUP file over WebSocket
- Fixed source clone for the previous or current scene, and for groups and scenes
- Fixed moving a source filter when cloning a group or scene
- Improved Resize Advanced Masks
- Get and Set Show/Hide now use the transition display name as the type
- Fixed GetCurrentSelectedSource
- Fixed the build against the latest OBS, and the Mac build

---

## v1.6.0 (20 Jun '24)
- Added the StreamUP dock
- Added Resize Advanced Mask
- Added vlcGetCurrentFile
- Made the installed plugins list scrollable
- Added a tooltip for muting notifications
- Fixed hotkey save and load
- Fixed the Mac and Linux builds

---

## v1.5.0 (7 Jun '24)
- Added the lock sources system, with dialog options
- Added system tray notifications for refreshes
- Added a mute notifications toggle
- Added new vendor requests
- Fixed saving and loading hotkeys
- Major code cleanup, and a Mac build fix

---

## v1.4.0 (7 Jan '24)
- Added support for the StreamUP Pluginstaller
- Changed "Recommended" plugins to "Required"
- Fixed version numbers in x.x format not being processed
- Fixed the Mac and Linux builds

---

## v1.3.2 (23 Oct '23)
- Added links to the installed plugins dialog
- Moved the dialog onto the UI thread

---

## v1.3.0 (9 Oct '23)
- Added Mac and Linux default plugins to the ignore list
- Fixed Linux module extension name removal
- Code cleanup, and a Mac build fix

---

## v1.2.0 (3 Oct '23)
- Added new tools
- Started a general code improvement pass
- Fixed the in-tree build for OBS CMake version 3.0.0, and the Mac build

---

## v1.1.5 (17 Sep '23)
- Fixed the Mac build

---

## v1.1.4 (13 Aug '23)
- Fixed a WebSocket issue

---

## v1.1.3 (12 Aug '23)
- Added WebSocket support
- Added a list of installed plugins
- The version check now tells you when the installed version is higher than the current one
- Fixed settings saving and loading
- Fixed the plugins message popping up incorrectly
- Fixed the WebSocket send when all plugins are correct
- Fixed the Mac and Linux builds

---

## v1.0.0 (4 Jul '23)
**Initial Release**
- Plugin checker for the OBS plugins StreamUP products depend on
- Added error checking
- Fixed a memory leak and thread congestion
- Minor code optimisations

---

## v0.0.8 (13 Mar '23)
- Fixed reference leaks

---

## v0.0.7 (11 Mar '23)
- Merge filters
- Fixed merge scenes

---

## v0.0.6 (27 Aug '22)
- OBS 28 support

---

## v0.0.5 (2 Oct '21)
- Early builds. Converted paths and stopped nested scenes being scaled
