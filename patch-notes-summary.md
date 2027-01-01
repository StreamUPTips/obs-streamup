# StreamUP v3.1.0

## New Features
- **Placeholder** A new source you can turn into a picture, a video, a camera, a web page, or something already in OBS. Swap what's in it whenever you like and it keeps its name, size, position and filters. Streamer.bot can swap it for you too, with `SetPlaceholder`.
- **Sound Bands In The StreamUP Mixer** Set how loud each source should be. The mixer marks that range on the meter, and an arrow shows when a source is too loud or too quiet. Right-click a source in the mixer to set it.
- **Drag Docks In And Out Of A MultiDock** Drag a dock over a MultiDock and pick a box: put it inside, or make it a tab next to it. To take one out, drag it by its title.
- **Toolbar Buttons For 3 StreamUP Plugins** If you use our Hotkey Display, Chapter Marker Manager or Source Explorer plugins, you can add a button for each one to the StreamUP Toolbar. It doesn't work with other OBS plugins.
- **Install Products On Mac And Linux** Install a Product is in the StreamUP menu there now. Some products need Streamer.bot, which is made for Windows, and StreamUP tells you before it installs one.

## Improvements
- **A Tidier StreamUP Mixer** Horizontal channels are slimmer, the tabs line up with your channels, and you can make the dock less than half as wide as before.
- **Size, Bold And Italic** When you adjust a product's font, its size, bold and italic are in the font picker too.
- **Switching Presets** Picking a product's preset no longer leaves colours behind from the last one. Your own logo, text and font stay as they are.
- **Less Waiting** Changing scenes, locking all your sources and installing products with lots of scenes put less strain on OBS. Checking for plugin updates takes about half the time.
- **Enter In The Scene Organiser** There's a new setting to stop the Enter key sending the selected scene live.
- **Missing Plugins** When a plugin is missing or out of date, a button opens the folder it goes in. Out of date ones have a Show file button too, so you can find the copy OBS is using.
- **WebSocket Buttons On The Toolbar** When you make a button that runs a StreamUP request, the list tells you what each request does.

## Bug Fixes
- **Deleting A Scene** It could crash OBS a moment later if another plugin was still using that scene.
- **Deleting A Folder** Deleting a Scene Organiser folder could freeze or crash OBS. The scenes inside are always kept.
- **Renaming A Scene** In Studio Mode, pressing Enter to finish renaming a scene could send it live.
- **Clicking A Scene** In Studio Mode, clicking a scene in Favourites, Recent or your own tabs sent it live. It previews it now, and a double-click sends it live.
- **Duplicating A Scene** In Studio Mode, duplicating a scene put the copy live.
- **Source Tools** In Studio Mode, the tools and hotkeys for selected sources now work on the scene you're previewing.
- **Hidden Scenes** Scenes you'd hidden in one scene collection could be hidden in another one too.
- **Folders In Your Own Tabs** Scene Organiser folders lost their colour and icon in tabs you'd made.
- **Scene Collection Names** A scene collection with `?`, `:` or `/` in its name lost its folders and tabs.
- **Folder Names** Naming a folder with only spaces could crash OBS.
- **Locking The Scene Organiser** You could still rename and delete with the keyboard while it was locked.
- **Replay Buffer And Pause Buttons** They could go missing from the StreamUP Toolbar if you use Advanced output mode.
- **Toolbar Changes** They were lost if OBS closed before you pressed Done.
- **Picking An Icon** The tabs overlapped, and some icons showed as blanks.
- **StreamUP Hotkeys** F13 to F24, the number pad, punctuation, and Shift with a number didn't work, and could wipe the hotkey you had.
- **Refreshing Cameras From Streamer.bot** The `RefreshAllVideoCaptureDevices` request turned your cameras off and never turned them back on.
- **WebSocket Commands** Some StreamUP requests were missing from the list.
- **Restoring A Backup** If one file couldn't be put back, StreamUP could write the old backup over your newer scenes each time OBS closed.
- **Restoring An Old Safety Backup** Picking your oldest one could delete it before it was restored.
- **Restore And Close OBS** The button didn't close OBS.
- **Your Themes** Restoring on a new computer brings your OBS themes with it.
- **What Gets Saved** Backups now include masks, LUTs, image slideshows and VLC playlists. Your WebSocket password is left out unless you choose to include logins.
- **The Media Tab** It said there was nothing there. It lists the files in your backup now.
- **Losing Your Settings** If OBS closed part way through a save, StreamUP could start again with no settings. It goes back to your last good ones now.
- **The Mixer On OBS 31** Some buttons were blank and others showed code instead of their names.
- **Advanced Audio Button** It could turn black when you resized the StreamUP Mixer, so you couldn't see it.
- **Horizontal Mixers** The Mixer Layout tweak changed them when it shouldn't.
- **MultiDock Sizes** The docks inside a MultiDock went back to their old sizes each time OBS started.
- **Opening A Dock** If a dock was inside a closed MultiDock, OBS said it was open but you couldn't see it. The MultiDock opens too now.
- **Turning MultiDock Off** The docks inside disappeared. They go back to OBS now.
- **Aitum Docks** Switching away from the StreamUP theme could remove their buttons.
- **Hide Originals** It could show sources you'd hidden yourself.
- **Its Icon** It had the wrong icon on OBS 32.2 and newer.
- **The Welcome Window** It could open every time you started OBS.
- **Products And Old Plugins** Some StreamUP products wouldn't run if any plugin on our list was out of date, even one they don't use. They tell you about it and carry on now.
- **Damaged Product Files** StreamUP said the product was installed when it wasn't.
- **Checking Plugins Again** It opened a second window.
- **Help Buttons** They open docs.streamup.tips now.
- **Cut Off Messages On A Mac** StreamUP's messages only showed their first line.
- **Closing OBS On A Mac** OBS could get stuck closing if lots of StreamUP messages had popped up while the screen was locked.
- **Theme Colours** The first time you opened OBS, StreamUP's windows had the wrong colours.

---

# StreamUP v3.0.0 - Major Update

## Headlines
- **The StreamUP Mixer** An audio mixer dock with tabs, so your mic, alerts and music each get their own page.
- **Adjust Your Products In OBS** Newer StreamUP products can be customised right inside OBS, no Streamer.bot needed. Colours, fonts, logos and timings, all in one window.
- **My Products** Every StreamUP product you've installed in one list, with Adjust or Go to scene on each one.
- **Tools And Tweaks** Every part of StreamUP on one page in Settings. Switch something off and it stops running completely, so it costs OBS nothing.
- **Smarter Installs** Installing a product only checks the plugins it actually uses, then shows you the next step.
- **A Calmer StreamUP** Every window redone. Less text, one line per setting, and small notes inside OBS instead of Windows pop-ups.

## New Features
- **The StreamUP Mixer** Make your own tabs and put sources on them in your own order. New sources land in Unassigned, and holding Ctrl as you drop shows a source on two tabs. It does everything the OBS mixer does too: hide, pin, lock, rename, filters, properties and Advanced Audio Properties.
- **Adjust Your Products In OBS** Pick from every installed font or the whole Google Fonts library, and StreamUP installs the Google ones for you. Choose your own logo and see it straight away. Type exact numbers into any slider. Transition products set themselves up as your transition in one click. And it all opens about five times faster than before.
- **My Products** Your products grouped by category, with a sidebar and search. Adjust opens a product's controls, Go to scene takes you straight to it. It replaces the old Overlays menu.
- **Tools And Tweaks** Each part of StreamUP is a card with a preview and a switch. Show me plays its clip big and points at where it lives in OBS. If a change needs a restart, StreamUP offers to restart OBS for you. New installs start on a Welcome page, and updates open on What's new.
- **Videos For Every Part** What's new and Show me link to a short video for each part on YouTube, plus one video covering all of 3.0.
- **Smarter Installs** Pick the product file first, then StreamUP checks only the plugins and fonts that product needs, with a Get button for anything missing. Every install ends on a card with the product's picture and what to do next. Products can now install scenes onto your Aitum Vertical canvas too.
- **WebSocket** Five new requests: GroupSceneItems, RegisterOverlay, RunOverlayAction, GetMyProducts and OpenMyProducts. The WebSocket Commands window has search and copies a command in one click, as OBS Raw or Streamer.bot code.
- **Jump To A Nested Scene** Right-click a nested scene in the Sources dock and pick Go to this scene.
- **Pick Your Dock Buttons** Right-click the StreamUP Dock to choose which buttons it shows.
- **One Windows Download** A single download covers every OBS version.

## Improvements
- **A Calmer StreamUP** Settings has fewer tabs, one line per setting and the rare options folded away. The hotkeys you've set come first, Backup tells you when your last backup was, and plugin problems show as coloured pills. Messages appear as a small note in the corner of OBS.
- **Feels Like StreamUP** Every window takes its colours from the StreamUP theme you have on, or The Andi's gold and charcoal under any other theme. Rounded drop-downs, clearer toolbar icons, and a roomier Edit toolbar window.
- **Windows Open Where OBS Is** StreamUP windows and the floating mixer open on the screen OBS is on.
- **Hotkey And WebSocket Buttons** A live preview of the button as you set it up, with its icon, caption and tooltip.
- **No Surprises With The Adjustment Layer** Switching it off tells you how many scenes use it first.

## Bug Fixes
- **Lost Hotkeys** Switching StreamUP Hotkeys off could wipe their key bindings. They're kept now.
- **A Raw Menu Label** The Scene Organiser right-click menu showed a text key instead of Adjust.
- **Cut Off Slider Values** Value boxes cut off longer values like 2800 ms and 2.00×.
- **Studio Mode Marker** The halfway mark on the transition slider was added again every time Studio Mode was turned on.
- **Layout Page Lag** Moving parts on the Layout page made OBS stutter.
- **Brighter Dots On Folder Lines** Guide lines were painted twice where they met.
- **Buttons Off A Small Screen** On a 1080p screen at 125%, the window listing the plugins a product needs ran off the bottom. It fits your screen now and the list scrolls.
- **Restore Tabs Running Together** With media in a backup, the tabs in the Restore window ran into each other. They fit now.

---

# StreamUP v2.4.2 - Patch Update

## Improvements
- **The MultiDock Toolbar Follows OBS** Turn off View > Dock Toolbars (Show Toolbars on older OBS) and the bar with the + and lock buttons goes too, so a MultiDock takes up less room. Thanks for the suggestion.
- **Right Click A MultiDock** Right click a MultiDock's title bar, or any empty space inside it, for Add Dock and Lock Docks. Both are still there with the toolbar hidden.

## Bug Fixes
- **Restore Button Off The Bottom Of The Screen** Restoring a backup with media made the window taller than a 1080p screen, so you could not reach the Restore button, not even with Tab. The window fits your screen now and the middle scrolls, so the buttons always stay in view. The Backup window does the same. Thanks for the report.
- **Older OBS Gets The Right Plugin Download** On OBS 30 to 32, the plugin check now tells you to skip Download and use the Website Link, because some plugins' Download links are OBS 33 builds that won't load on your version. That was why some plugins kept asking to be updated after you updated them.

---

# StreamUP v2.4.1 - Patch Update

## Improvements
- **Add Your Whole Selection To A Tab** Add to Tab works on everything you have selected, not just one scene at a time.
- **Folders Go Into Tabs** Add a folder to a tab and everything inside it comes too. New Tab on a folder makes a tab from it, named after the folder.
- **Multi Select On Tabs** Ctrl click and shift click on a custom tab, then drag the lot into a folder or remove it in one go.
- **Move To Tab** Sends your selection to another tab and takes it out of this one.

## Bug Fixes
- **Mute And Monitoring On OBS 33** Refresh Audio Monitoring works on OBS 33 without filling the OBS log with warnings, and undo keeps Monitor Only as monitoring on with the source muted, since OBS 33 has no Monitor Only mode of its own.
- **Theme Icons In The Icon Picker** The icon picker finds OBS's own theme icons again when StreamUP is installed in the new OBS 33 plugin folder.
- **Ready For OBS 33 And 34** The installer puts StreamUP where OBS 33 looks for plugins now: C:\ProgramData\obs-studio\plugins for a normal OBS install, or inside the OBS folder for a portable one. It still works on OBS 31 and 32, and keeps working when OBS 34 stops loading plugins from the old folders.
- **Scene Organiser Folders Follow Your Collections** Duplicate, rename or import a scene collection and the Scene Organiser used to start empty. Your folders, tabs, icons and hidden scenes are saved inside the scene collection now, so they go wherever it goes. Thanks to CanadianIceTech for the report.
- **A Hotkey Could Fire On Every Key** Set a hotkey to a key StreamUP could not read and it went off on every key you pressed. Keys it cannot read are left unbound now.
- **Icons Were White On Light Themes** The icons in the WebSocket and hotkey button windows are dark on light themes now, so you can see them.
- **Lock Sources Works On The Vertical Canvas** Lock All covers every canvas now, and Lock Current does the live main and vertical scenes together.
- **Vertical Folders Emptied On Restart** Scenes in the Vertical Scene Organiser fell out of their folders every time OBS closed, and lost their icons and colours with them. They stay where you put them now.
- **Duplicating A Vertical Scene** A copy could empty a group it shared with other vertical scenes, and would not link to a main scene. Both are fixed.
- **The Rename Box Was Squashed** On some themes the name shrank to a sliver while you renamed a scene. The box fits the row now.
- **Hidden Scenes Fell Out Of Tabs** Rearranging a tab quietly dropped any hidden scenes from it. They stay in the tab now.
- **Remove Did Nothing On A Tab** The remove button follows what you have selected on the tab now.
- **Linux Builds With Qt 6.10** Building from source on Qt 6.10 failed. Thanks to phedders for the report and the fix.

---

# StreamUP v2.4.0 - Feature Update

## New Features
- **Tabs In The Scene Organiser** Favourites, Recent, and as many of your own as you like.
- **Undo And Redo** Ctrl+Z covers moves, folders, renames and colours.
- **Multi Select** Ctrl click and shift click to drag a run of scenes at once.
- **Custom Icons** Any of the 16 icons from your OBS theme, or an image off your drive.
- **Emoji And Symbol Icons** Search the built in set, or paste in any emoji or symbol.
- **Icon Colours** Tint whichever icon is in use, including the default one.
- **Folders Open And Close** A folder shows an open or a closed icon.
- **Folder Guide Lines** Lines down the tree so you can see what sits in what.
- **Search On Every Tab** Enter sends the top scene straight to program.
- **Linked Scenes** In the Vertical Scene Organiser, shared with Aitum's own list.
- **A Real Toolbar For The Vertical Canvas** Background and dividers on the StreamUP theme.
- **Virtual Camera Button** Goes green while the camera is running.

## Improvements
- **The Daily Backup Runs At Startup** Instead of on close, so OBS closes clean.
- **Folder Layouts Are Backed Up** The Scene Organiser keeps a copy every time it saves.
- **MultiDocks Drag Narrower** A wide dock inside no longer sets the floor for the whole thing.
- **Rounded MultiDock Corners** On the StreamUP theme.

## Bug Fixes
- **Closing OBS Could Take It Down** A dock captured in a MultiDock was deleted twice on the way out.
- **Scene Organiser Folders Could Be Lost** Switching scene collections could wipe a collection's folders.
- **The Live Scene And Hover Follow Your Theme** Thanks to Mapsking for the report.
- **A Move Could Leave A Copy Of A Scene Behind** The tree checks itself after every change now.
- **Moving A Folder Left An Empty Copy** Drag a folder into another folder and an empty "(1)" copy stayed behind. Folders move for real now.
- **Two Rows Looked Selected** Select a folder and the live scene looked selected as well. The live scene keeps just its outline now.
- **Renaming A Scene Emptied Your Lists** Favourites, tabs and hidden scenes follow renames now.
- **Dragging While Searching Dropped Scenes In The Wrong Place** Dragging is off while a search is active.
- **Stream And Record Timers Were Cut Off** In the Vertical Canvas dock.
- **The MultiDock Toolbar Was Too Tall** It matches OBS' own toolbars now.
- **The Toolbar Edit Panel Opened Off Screen** It opens beside the bar now.
- **Plugins You Switched Off No Longer Nag You** The startup check can be told to leave them alone.
- **Ghost Docks In Saved Layouts** Old entries left behind in a saved layout are cleared out.
- **Garbled Window Titles On Linux** The bullet between StreamUP and the window name shows properly now.
- **Backups Could Eat All Your Memory** A linked folder could send the backup round in circles. Linked folders are skipped now.
- **No Icon Was Cut Off** The WebSocket and hotkey button windows showed "lo ico". The preview box fits the text now.
- **Backup Settings Said The Wrong Time** They said backups run as OBS closes. They run when OBS starts, and the text says so now.

---

# StreamUP v2.3.2 - Patch Update

## Bug Fixes
- **Switching Scene Collections Could Take OBS Down** Change to another scene collection and OBS would complain that not all sources could be cleared, then hang or close on you. StreamUP watches the scene you are working in so it can tell Streamer.bot and your Stream Deck what you have selected, and it was still holding on to that scene while OBS was trying to pack the old collection away. It lets go before the switch starts now, and picks the new scene up once the new collection has loaded. Same on the way out, so closing OBS is clean too.

---

# StreamUP v2.3.1 - Patch Update

## Bug Fixes
- **A New Vertical Scene Would Not Switch** Make a scene in the Vertical Scene Organiser, click it, and nothing happened. We were asking Aitum to do the switch and taking its reply as a job done, but that reply only says the request arrived. Aitum checks the name against a list it builds from its own add button, so a scene added any other way is a stranger to it and the switch quietly goes nowhere. We check whether the scene actually changed now, and do it ourselves when it has not. The scene was being created properly all along, and still shows up in Aitum's own dock after a restart.
- **The Green Live Marker Did Not Follow The Vertical Canvas** Switch scenes on the vertical canvas and the Scene Organiser kept the on air marker on whatever was live when it loaded. Aitum runs its switching through its own transition, which sits on the canvas and never moves, so nothing is ever raised to say the live scene changed. The dock now checks for itself once a second, and only redraws when the answer is different.

---

# StreamUP v2.3.0 - Feature Update

## New Features
- **Spacers That Fill What Is Left** Tick Fill available space on a spacer and it stops being a set width and starts taking whatever the bar has spare. That is how you get your buttons on the left and your stats hard against the right, and drop in a second one and you have a group in the middle as well. The toolbar alignment setting shifts the whole bar in one go and was never able to say that, so a flexible spacer quietly takes over from it wherever you use one. It is also the first thing to hand room back when the bar gets tight, so every spacer you sized by hand keeps the size you gave it.
- **Reset A Stat From The Bar** Right click a readout and you can send it back to zero. Missed frames counts up the whole time OBS is open, so a rough morning followed you into the evening's stream and there was nothing you could do about it. Resetting does not touch OBS's own counter, it just starts counting from the moment you asked, so the number means "since I last looked". The status message can be cleared the same way instead of waiting for it to fade. The clocks and the live readings deliberately do not offer it, because a recording time you can zero is a recording time that lies to you.
- **The Status Bar, On Your Toolbar** Everything the OBS status bar shows is now something you can put on the StreamUP toolbar: CPU, frame rate, missed frames, recording time, stream time, stream and recording bitrate, and a status message. Drag them on and order them how you like. Each one is an icon and a value, the way the status bar itself reads, with the full name on hover, and you can drop the icon if you would rather have just the number. The two clocks can show hours from the start if you would rather they did not change shape when you pass an hour. They read out, they do not click, and the whole set runs off one timer at the same 1Hz OBS uses. Each value holds the width of the widest reading it could ever show, so the bar does not shuffle along every second while you are live. Dock the toolbar down the side and every item stacks, icon above value, in a shorter form, so a side bar stays exactly as narrow as it was before you added them. The message item takes up no room at all until it has something to tell you. The messages are worked out from OBS's own events rather than read off its status bar, which is private and would break the day OBS moved it, so the wording is ours rather than a copy. None of this touches your OBS status bar. It just puts the same numbers where you actually look.
- **Toolbar Buttons That Fire WebSocket Requests** A new button type that runs an obs-websocket request when you press it. Pick from the standard obs-websocket requests, from StreamUP's own, or name another plugin's vendor and request yourself. The common ones give you proper fields to fill in rather than making you write JSON, with your scenes, sources and transitions offered as dropdowns, and there is a raw JSON box for anything else. Anything obs-websocket can do from a Stream Deck, your toolbar can now do with one button.
- **Transition Override In The Scene Organiser** Right click a scene and set its transition and duration, the same as you can in the OBS scene list. None clears it. It writes to the same place OBS does, so an override set in the Scene Organiser shows up ticked in the OBS scene list, and one set there shows up here. Main canvas only, because the vertical canvas runs its switches through Aitum's own transition and would ignore it.
- **See What A Request Sends Back** Requests that return something, like GetStats or GetRecordStatus, show it in a small readout next to the button you pressed, and put the full result on your clipboard at the same time so you can paste it wherever you need it. Failures tell you why rather than disappearing into the log. Requests that just do a thing and return nothing stay out of your way.
- **Edit Your Toolbar On Your Toolbar** The toolbar editor has been rebuilt from the ground up. Right click the toolbar and pick Edit Toolbar, and the bar itself becomes the thing you edit. Drag items straight onto it from the panel that opens alongside, drag them along the bar to reorder, and drag them off to remove. Click anything on the bar to change its settings, so a spacer is resized by dragging its edge or by typing a number, whichever you prefer. There is no separate configuration window guessing at what the result will look like, because you are working on the real toolbar the whole time. Your existing layout is carried across and you get a note the first time explaining what has changed.
- **Open Folder On Failed Plugins** When a plugin fails to load, the check dialog gets an Open Folder button that opens the folder with the module file highlighted, so you can remove or replace it. Hover the plugin's status to see why it wouldn't load, pulled from your OBS log.
- **Custom Source Icon For Adjustment Layer** On OBS 32.2 and newer, the Adjustment Layer shows its own icon in the Add Source list and the audio mixer instead of the generic colour icon. Older OBS versions keep the default icon.
- **Spot Switched-Off Plugins** The plugin check now notices when a plugin is installed but switched off, either turned off in OBS's own Plugin Manager or blocked because OBS is in Safe Mode. They used to show up as missing, sending you off to download something you already had. They now get their own section telling you where to switch them back on. A required plugin being off always shows, even if you have skipped other reminders.
- **Scene Organiser For Your Vertical Canvas** If you run Aitum's Vertical Canvas plugin, you get a second Scene Organiser for it. Same folders, colours, search and drag and drop as the main one, just pointed at your vertical scenes. The dock turns up on its own once the vertical canvas is running, and it keeps its own folder layout, so your vertical scenes are not mixed in with your main ones. Clicking a scene switches it through Aitum's own transition, the same as clicking it in their dock.
- **Back Up And Restore Your Whole OBS** New Backup menu, and a Backup tab in StreamUP Settings. One file holds your scene collections, profiles, plugin settings, themes and OBS settings. Browser caches and logs are skipped, so a setup that fills 563MB on disk backs up to about 500KB. Backups happen on their own as OBS closes, once a day, keeping the last 10, so there is always a recent one without you remembering. Restoring shows you what is in the file first, warns about any plugins you no longer have, saves a safety copy of your current setup, then puts everything back as OBS shuts down and tells you how it went when you reopen. Your stream key is left out of manual backups by default so they are safe to share, and kept in the automatic ones since those stay on your machine. Works the same on a normal install or a portable one, and you can switch the whole thing off in Settings > Plugins if you would rather handle backups yourself.
- **Restore Just The Bit You Lost** Restoring does not have to be all or nothing. Pick which parts come back, scene collections, profiles, plugin settings, themes or OBS settings, and within scene collections pick exactly which ones, with Select all and Select none for when there are a lot. Anything you leave unticked is never even unpacked, so it cannot be touched. Files that already match are left alone, so restoring one lost collection out of thirty writes one file.
- **Trigger A Backup From Streamer.Bot Or A Stream Deck** Two new WebSocket requests. CreateBackup takes a backup with no setup needed, and reports how many files went in, whether the stream key was included and how many files your scenes are missing. GetBackupInfo reports your backup settings and lists the backups you already have. There is no restore request on purpose, since restoring replaces your setup and deserves a look at what is in the file first.
- **Find The Files Your Scenes Have Lost** Backing up checks every file your scenes point at and tells you which ones are no longer on disk. Those sources are already broken in OBS, nothing has ever told you which. The list shows the path and the scene collection that wants it, you can right-click any row to copy the name or path, and you can export the lot to a text file or spreadsheet to work through later.
- **Toolbar Alignment** New Start / Centre / End dropdown in StreamUP Settings, Toolbar tab. Centre your buttons instead of leaving them stuck to one edge. Works the same way when the toolbar is docked left or right, so Start becomes top and End becomes bottom. The StreamUP settings button stays pinned at the far end either way.
- **Read Source State Over WebSocket** New WebSocket requests to read back whether sources are locked, either every source or just the current scene, and whether the selected source is visible. Handy for Stream Deck and Streamer.bot setups so a button can stay in sync with what is actually happening in OBS.

## Improvements
- **Resize Spacers While You Edit Them** Toolbar spacers used to be set once on creation. If you wanted a different size you had to delete it and add a new one. Now you select a spacer and set its size, or just grab its edge on the toolbar and drag. It is drawn at its real size the whole time and the toolbar updates live, so you can dial in the gap without guessing. Cancel puts everything back.
- **Narrower MultiDocks** The MultiDock refused to be dragged below 400px wide, which at 125% display scaling was really 500px, far too wide for a sidebar. The floor is down to 120px, and docks living inside a MultiDock no longer force their own width onto it, so a single wide dock like Twitch chat cannot hold the whole thing open. Docks pulled back out keep their original sizing.
- **Windows That Fit Their Contents** Small StreamUP windows were being inflated to a fixed 420x360 and then spreading their contents down the middle to fill the space. That size is now what a window opens at only when it has no size of its own, and the minimum is just a collapse guard, so a dialog with one field opens as a dialog with one field. The Plugin Updates window also sizes to its list now instead of always opening 620px tall with one plugin in it.
- **Mixer Mute Button** The mute button now shows a muted speaker glyph when a source is muted, so you can tell muted from live at a glance.
- **Resizable Windows** StreamUP windows now resize. Grab any edge or corner and drag. The smaller windows also open a bit taller by default, so there is less squinting to read through them.
- **Group A Single Source** Grouping used to need at least two sources selected. OBS is happy to group just one, so now StreamUP is too.

## Bug Fixes
- **Toolbar Sits Where You Put It** The toolbar floated 9px off the edge of the window it was docked to, so it never quite looked docked. That gap came from the padding StreamUP puts around the main window to keep your docks off the corners. It is now dropped on whichever edge the toolbar is on, and comes back when you move it somewhere else.
- **Toolbar Size Actually Changes Size** Small, Medium and Large barely looked different, because 16px of chrome sat around the buttons no matter which you picked, and the whole range only moved the bar from 35px to 45px. That chrome is down to 6px, so the bar hugs the buttons and the three sizes look like three sizes. The bar is also the same thickness wherever you dock it now.
- **Toolbar Background Matches OBS** The bar was a lighter panel colour sat on top of the window. It now uses the same colour as the OBS window behind it.
- **Coloured Scenes Painted Once** Give a scene a colour and it came out with a dark band round the outside and a brighter middle, like it had been printed twice. It had. The colour was being drawn up to 3 times over: the row background, the theme's selection highlight, and StreamUP's own rounded fill. The preset colours are partly see through, so every extra layer stacked up. It is drawn once now, and selecting a coloured scene keeps that scene's colour instead of blending it with the theme's blue.
- **Crash Adding A Scene-Based WebSocket Button** Picking a request that takes a scene name, such as GetSceneItemList, could take OBS down with it. Building the scene dropdown freed the list OBS handed back the wrong way, damaging memory, so OBS either went straight down or fell over a minute later doing something unrelated with no crash report to show for it.
- **WebSocket Buttons Vanishing** A WebSocket button disappeared the moment you pressed Done. It was being saved correctly, then thrown away by a stale check the next time the toolbar loaded its configuration.
- **Scene Hotkeys All Looked The Same** The hotkey picker listed every scene as "Switch to scene" with nothing to tell them apart, and every source's Mute stacked up under one source. OBS registers those hotkeys on the scene or source itself, and StreamUP was going by the hotkey's name, which they all share. It now asks which scene or source a hotkey belongs to. The same fault meant a mute button could fire at the wrong source, so if you made one before this update it is worth adding again.
- **Hotkey Keys Column** The picker said "Not bound" against every hotkey whether it was bound or not. It now shows the keys you have actually assigned.
- **Buttons With No Icon** A toolbar button without an icon was an invisible square, which made it near impossible to find or drag while editing. It now shows its name instead.
- **Spacers On A Side Toolbar** If you dock the toolbar to the left or right, your spacers came back collapsed to nothing every time OBS started, and the only way to get them back was to open the toolbar settings and press Save. The toolbar was building its spacers before OBS had told it which edge it was going to sit on, so they were sized for a left to right run, then rebuilt from whatever they happened to measure on screen, which was nothing at all. It now knows where it is headed before it builds, and it remembers the size you set rather than measuring it back off the screen.
- **Windows Going Blank Between Monitors** Dragging a StreamUP window from one screen to another could leave it blank until you let go of the mouse. It now repaints as it crosses, so it stays visible the whole way.
- **Enter In Pop-Ups** Pressing Enter in a StreamUP confirmation box used to trigger Cancel, because that is where the keyboard focus landed. Enter now does the thing you actually asked for.
- **Mixer Strip Names** Fixed strips relabelling to the wrong source name when two sources shared the same prefix. Full names now only apply on a unique match, otherwise OBS keeps its usual shortened name.
- **Mixer Button Icons On OBS 32.2** OBS 32.2 was flashing raw black icons on the mixer buttons. They now re-tint to the theme colour whenever the icon changes.
- **Audio Monitoring Header** The Audio Monitoring header was clipping its text. It now holds open to fit the full label.
- **Twitch Dock Leaving The MultiDock** If a docked panel loaded late, like the Twitch info dock, StreamUP could drop it from your MultiDock on the next restart. It now holds onto docks it has not seen yet and keeps trying to restore them, so they stop disappearing.
- **Crash When Closing OBS** Fixed a crash that could happen as OBS shut down, caused by StreamUP letting go of a scene it was watching a little too late in the process.
- **Wizard Save & Continue Button** The Save & Continue button was showing a double ampersand, "Save && Continue". Sorted properly this time. The button paints its own text, so it never needed the ampersand doubling from before.
- **Scene Organiser Rename On Click** In double-click switch mode a click could accidentally start renaming a scene. Renaming is now F2 or right-click, Rename. Never a click.
- **Plugins That Never Report A Version** Some plugins never print their version to the OBS log, so there is nothing for us to compare against. They used to just vanish from the Installed Plugins list, which made it look like you had not installed them. They now show as "Not checked", with a hover telling you why and pointing you at the plugin's own page. The download link still works, you just will not get an update prompt for those ones.

---

# StreamUP v2.2.4 - Patch Update

## Improvements
- **Fresh Look Across The Whole Plugin** Every StreamUP window and dialog now shares one look. Rounded cards, soft shadows, matching pill buttons and dividers, consistent wherever you are in StreamUP.
- **Windows Scale With Your Text Size** Turn up the Windows "Make text bigger" or display scaling setting and StreamUP windows now grow to match instead of staying tiny. Much easier to read on high-DPI displays. No change at 100%.
- **In-App Pop-Ups** Confirmations, rename boxes and the colour picker are now styled in StreamUP instead of the plain OS dialogs, so they fit the rest of the UI.
- **Built-In Colour Picker** Picking a folder or scene colour in the Scene Organiser now uses a proper StreamUP picker with a colour square, hue strip, hex field and saved swatches.
- **Clearer Buttons** Buttons line up Cancel on the left, confirm on the right. Anything destructive, like removing a scene or resetting the toolbar, gets a red button so there are no surprises.
- **Theme Preview Carousel** Theme preview images now slide between shots instead of snapping, with rounded corners, arrows inside the image and dot markers along the bottom.
- **Live Scene Highlight In The Scene Organiser** The Scene Organiser now always highlights whatever scene is live on stream, so you can tell at a glance what is actually going out. In Studio Mode your selected preview scene shows in a different colour, and you can move up and down with the arrow keys then press Enter to cut to it.
- **Smaller Scene Organiser Icons** The scene and source icons in the Scene Organiser were bigger than the ones in the normal OBS list. They match now, so the panel sits alongside OBS a bit more naturally.

## Bug Fixes
- **Patch Notes Window** The patch notes window stopped opening after the UI rework. Fixed, it shows and jumps to the front again.
- **Transitions Find Sources Inside Groups** The show and hide transition tools, and a few source settings, could not find a source if it lived inside a group. They look inside groups properly now.

---

# StreamUP v2.2.3 - Patch Update

## New Features
- **Toolbar Size** New Small / Medium / Large dropdown in StreamUP Settings, Toolbar tab. Scales icon size and button padding together so buttons stay balanced at every tier.
- **Plugins Picker** One place to turn each piece of StreamUP on or off, new tab in Settings. Soft toggles flip instantly, the rest show a "Restart required" badge. First-launch wizard runs on fresh installs and after version bumps.
- **Adjustment Layer Auto-Position** New property, on by default. The AL slots itself just above the lowest included source so the composite paints in the right z-band, leaving un-included sources untouched.
- **Switch to New Scene on Create** New Scene Organiser setting, off by default. Switch it on and creating a scene auto-switches OBS to it. In Studio Mode it only sets the preview, never goes to program.

## Bug Fixes
- **Adjustment Layer Hide Originals on Startup** Originals stayed invisible after restarting OBS because the saved scene state remembered the hidden flag but our runtime tracker did not. The AL now adopts already-hidden included items on first tick.
- **Scene Organiser Item Height** Fresh installs defaulted to 100% even though the in-code defaults and upgrader path used 50%. Lined them all up on 50%.
- **Installer App ID** Windows installer was shipping with a blank AppId. Fixed by reading UUID_APP from the buildspec.
- **Plugin Updates Dialog** Rows in the plugin updates table were getting clipped flat on high-DPI displays. Fixed.
- **Wizard Save & Continue Button** Qt was eating the ampersand as a mnemonic prefix so it rendered "Save  continue". Doubled the & for a literal ampersand.

---

# StreamUP v2.2.2 - Patch Update

## Improvements
- **Toolbar Theming** Stripped custom sizing so the toolbar now follows OBS theme standards for a more consistent look
- **Theme Switching** Table row heights and theme styling now re-apply correctly when switching between themes without needing to restart

## Bug Fixes
- **Scene Organiser Memory Leak** Fixed leaked source references when duplicating scenes from the Scene Organiser

---

# StreamUP v2.2.1 - Patch Update

## Bug Fixes
- **Adjustment Layer Freeze** Fixed sources flickering on and off during scene transitions when using the Adjustment Layer with "Hide Originals" enabled. Visibility mutations are now deferred until the transition completes

---

# StreamUP v2.2.0 - Feature Update

## New Features
- **Adjustment Layer Source** A brand new source type that lets you apply filters to everything beneath it in your scene, without having to duplicate filters across multiple sources
- **Dock Visibility Button** The visibility button in the StreamUP dock now reflects the actual state of your selected sources, so you can see at a glance what's visible and what's not

## Improvements
- **UI Refresh** The entire plugin has been given a fresh coat of paint to match the OBS theme palette properly. Dialogs, buttons, dropdowns, and input fields all look cleaner and feel more at home inside OBS
- **Redesigned About Window** Condensed layout with a cleaner header so it takes up less space and is easier to read
- **Redesigned Patch Notes** Each version now lives in its own collapsible card so you can quickly find the release you're looking for
- **Dock Config Dialog** Reworked to use a cleaner section and card layout, making it much easier to navigate
- **Hotkey Recording** Only one hotkey can be recorded at a time now, so you won't accidentally capture input into multiple slots
- **Multi-Dock & Hotkeys Polish** Better buttons in the Multi-Dock interface and cleaner section dividers in the Hotkeys menu

## Bug Fixes
- **Toolbar Configurator Crash** Fixed a crash that could happen when opening the Toolbar Configurator
- **Dialog Crashes** Fixed several crashes caused by frameless dialogs being closed in the wrong order
- **Thread Safety & Null Checks** Added extra safety checks across the plugin to prevent rare crashes
- **Locale Fixes** Filled in missing translations and fixed a bullet point encoding issue in certain languages

---

# StreamUP v2.1.8 - Patch Update

## Bug Fixes
- **Scene Collection Crash Fix** Fixed a crash that occurred when changing scene collections

---

# StreamUP v2.1.7 - Patch Update

## Improvements & Bug Fixes
- **Memory & Stability Fixes** Fixed several memory leaks throughout the plugin, including when loading StreamUP products and using WebSocket bitrate requests. This should noticeably reduce memory usage over long sessions
- **Multi-Dock Improvements** Improved dock restoration reliability and fixed issues where docks could lose their layout after restarting OBS
- **Show/Hide Transitions** Fixed an issue where setting show/hide transitions via WebSocket could fail on certain error paths
- **Theme Enhancements** Theme changes are now detected automatically without needing to restart OBS
- **Thread Safety** Improved plugin state handling to prevent potential issues when multiple parts of the plugin access shared data at the same time
- **General Cleanup** Removed unused code, consolidated duplicate styling, and improved the shutdown sequence to properly clean up all UI enhancements

---

# StreamUP v2.1.6 - Patch Update

## New Features
- **OBS 32.1 Support** Full compatibility with OBS Studio 32.1
- **Font Checker** StreamUP now checks for missing fonts when installing products and shows a warning dialog with download links if any fonts are not installed on your system
- **Dynamic Audio Monitoring Icons** Advanced Audio Properties now displays dynamic icons showing the current monitoring state for each source
- **Mixer Enhancements** Added rounded hover styling for source name labels in the audio mixer when using StreamUP themes
- **Color Preview Pills** New color preview pill styling for StreamUP themes

## Improvements & Bug Fixes
- **Scene Organiser Item Height Range** Expanded height adjustment range from 50-200% to 10-200% with a new default of 50%, allowing for more compact scene lists
- **Mixer Enhancements Compatibility** Mixer styling enhancements now only apply on OBS 32.1+ to prevent issues on older versions
- **Multi-Dock Lock Persistence** Fixed issue where the Multi-Dock lock state would reset to unlocked after restarting OBS
- **Scene Organiser Studio Mode Controls** Split "Disable Scene Switching in Studio Mode" into two separate settings: one for preview switching (single-click) and one for transitions (double-click), allowing users to disable accidental transitions while keeping preview selection functional
- **Scene Organiser Persistence** Fixed issue where Scene Organiser folders and order would be lost on OBS restart, particularly affecting scene collections with special characters
- **Studio Mode Program Display** Fixed rounded corners on the program display in Studio Mode to match the preview display styling
- **Theme Enhancements** Improved preview and context bar layout with better main window padding and spacing
- **Advanced Audio Properties** Fixed centering of status dots in the grid layout
- **Theme Detection** Added proper StreamUP theme checks to all UI enhancement functions to prevent styling issues with other themes

---

# StreamUP v2.1.5 - Patch Update

## Improvements & Bug Fixes
- **Scene Organiser** Fixed saving and colour issues in Scene Organiser
- **Toolbar** Removed temporary Group Toolbar functionality
- **UI** Fixed separator bug

---

# StreamUP v2.1.4 - Patch Update

## New Features
- **Scene Organiser Item Height Adjustment** Control the size of scene items in Scene Organiser with a slider (50-200%). Both icons and text scale automatically
- **Toolbar Icon Size Control** Adjust toolbar icon size between 10-24px to fit your workspace
- **Disable Scene Switching in Studio Mode** Optional setting to prevent accidental scene changes when clicking in Scene Organiser during Studio Mode
- **Add Sources to Group Shortcuts** New hotkey and WebSocket commands to quickly add selected sources to groups, streamlining your workflow
- **Studio Mode Mid-Point Transition UI** Enhanced studio mode interface for better transition control

## Improvements & Bug Fixes
- **Settings Persistence** Fixed critical issue where settings (especially toolbar configuration) weren't saving properly on OBS close
- **Scene Organiser Height Slider** Slider now properly right-aligned in settings
- **MultiDock Theming** Improved theme consistency across docks
- **Toolbar Active States** Added active backgrounds to toolbar buttons for better visual feedback
- **UI Polish** Various interface improvements and cleanup, including removed borders from native OBS docks for a cleaner look
- **Dock Loading** Fixed glitches that could occur when loading docks
- **Image and Group Sources** Fixed issues with image and group source handling
- **Plugin Manager Updates** Improved plugin manager functionality
- **Dock Host Improvements** Enhanced inner dock host stability

---

# StreamUP v2.1.3 - Patch Update

## New Features
- **Adjustable Scene Organiser Height** Customise the height of your Scene Organiser dock to fit your workspace
- **Transition Copy/Paste** Copy and paste show/hide transitions between sources to speed up your scene setup. This can be set as a HotKey or WebSocket command
- **"Don't Remind" Option** Added checkbox to stop plugin update notifications if you prefer not to be reminded
- **Early Access Showcase** Add a banner to show the new features in Early Access and all the perks for supporters
- **Scene Organiser Expand/Collapse Button** Added dynamic expand/collapse all button that updates based on folder states

## Improvements & Bug Fixes
- **Memory Leak Fixes** Resolved memory leaks
- **Video Capture Controls** Fixed issues with video capture device control buttons not working properly in multi-device setups
- **Hotkeys & WebSocket** Various improvements and additions to the hotkey and WebSocket systems
- **Supporter Names** Fixed display of supporter names in the credits
- **Scene Organiser Search** Fixed issue where clearing the search bar would collapse all folders instead of remembering their previous state

---

# StreamUP v2.1.2 - Patch Update

## New Features
- **Scene Organiser Sorting** Automatically sort your scenes and folders alphabetically (A-Z or Z-A), by newest first, or oldest first
- **Right-Click Scene Sorting** Right-click in Scene Organiser to quickly sort your scenes without going into settings
- **Remember Folder State** Scene Organiser now remembers which folders were expanded when you restart OBS

## Improvements & Bug Fixes
- **Plugin Version Checker** Fixed issues with the plugin update checker not working correctly
- **Scene Organiser** Various improvements to stability and performance
- **WebSocket Commands Window** Fixed missing command descriptions that weren't displaying properly

---

# StreamUP v2.1.1 - Patch Update

## New Features
- **Scene Tree Importer** Import your existing SceneTree plugin configuration into Scene Organiser
- **Hide Scenes in Scene Organiser** Keep your workspace tidy by hiding scenes you don't need to see
- **Chinese Localisation** Added zh-CN translation support (thanks to ZRdRy)

## Improvements & Bug Fixes
- Fixed scene collection save issues
- Fixed plugin not loaded check
- Fixed product installation process
- Added libsimde-dev dependency for Ubuntu builds
- Scene Organiser reset functionality improvements

---

# StreamUP v2.1.0 - Major Update

We've listened to your feedback and completely rebuilt the StreamUP OBS plugin from scratch. This has been an enormous project that's taken months of work. The plugin remains completely free - if you find it useful, please share it with friends and consider supporting us!

# New Features & What They Do

## Complete Interface Redesign
Fresh, modern UI that makes all our features easily accessible. We've also created a matching StreamUP OBS theme available to monthly supporters.

## New Welcome Screen
Shows what's new, how to support the project, showcases our supporters, and provides all the important links you need.

## StreamUP Toolbar
The OBS Controls dock is bulky and wastes space. Our sleek toolbar gives you access to a lot of controls and hotkeys plus StreamUP settings. Position it at the top, left, right, or bottom of OBS. Enable it in StreamUP > Settings.

## Multi-Dock System  
Combine multiple functions into single, organised docks. Create themed setups like a 'Vertical Canvas' dock with everything for vertical streaming in one place. Perfect for keeping your workspace tidy and efficient.

## Scene Organiser
Organise your scenes into folders and even colour code them. This is based on the SceneTree plugin by DigitOtter with some extra StreamUP spice added such as a search function for your scenes!

## Enhanced WebSocket Commands
Previously available but poorly documented commands now have a proper interface at StreamUP > WebSocket Commands. Copy OBSRaw websocket requests directly for your workflow. Streamer.Bot users can copy CPH (custom C#) code when enabled in settings.

## Dedicated Hotkeys Menu
As StreamUP becomes more feature-rich, we've added our own hotkeys menu that integrates with OBS. Makes it easier to identify which hotkeys belong to StreamUP (though they still appear in the main OBS hotkeys menu).

## Input Capture Device Management
Tired of cameras not activating when OBS starts, or capture cards crashing? This tool lets you enable all devices, disable all devices, or refresh them (turn off and back on). Access via StreamUP > Tools menu, WebSocket, hotkey, or the StreamUP dock.

# Improvements & Bug Fixes

## Better Performance
Enhanced existing features like the OBS plugin update checker. OBS now starts faster because we check for updates after startup instead of during.

## Streamlined Tools Menu
Options in StreamUP > Tools now trigger their function directly instead of opening separate windows. For hotkey or WebSocket access, use the new WebSocket Commands menu and Settings.

---

# Support StreamUP

StreamUP is built in the open, on stream, most weeks of the year. If you want to back it:

- **[Memberships](https://andi.lol/membership)** From £8.50 a month. Covers the products, the stream and the StreamUP side.
- **[StreamUP Premium](https://StreamUP.tips)** Early access to StreamUP releases.

## Follow The Development
- **[Andi's streams](https://twitch.tv/andilippi)** Most of this gets built live.
- **[Andi's socials](https://doras.to/andi)** Andi posts whatever he is working on.
- **[Discord](https://discord.com/invite/RnDKRaVCEu)** Support, and chat with other users.
- **[StreamUP on X](https://twitter.com/StreamUPTips)** News and announcements.

---

*StreamUP v2.4.0 is the biggest Scene Organiser update yet. Thanks for using it.*
