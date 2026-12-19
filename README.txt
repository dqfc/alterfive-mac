AlterFive GDPS v1.4 - Mac build
===============================
Needs an Intel Mac with macOS 10.8 or later. Apple silicon Macs run it through Rosetta 2 (macOS offers to install it).

First start: drag "AlterFive GDPS" onto Applications and open it there. It is not notarized by Apple, so macOS stops it the first time:
  macOS 15 and later   click Done, then System Settings > Privacy & Security > Open Anyway
  older versions       right-click the app, choose Open, then Open again

Cmd can be used in place of Ctrl everywhere below.

Controls: mouse click / Space / Up / W / ; / 6 / 7 = jump    Esc = back or pause    Ctrl+Cmd+F or Option+Enter = fullscreen
          Each jump key clicks on its own, also while others are held: press two together for a fast double click
          Space also starts the level from its page and replays it from the complete screen
          Space also resumes from the in-level pause menu; leaving a level asks you to confirm (see Confirm Exit)
          R = restart the level    Ctrl+P on the main menu = birds
          Mouse wheel = scroll lists
          Practice mode: Z = place a checkpoint    X = delete the last one
          Practice mode in your own editor levels plays the level's music in sync
Options window (main menu, gear button, Options, or the gear in the pause menu; two pages, Next turns the page):
          Confirm Exit = ask before leaving a level
          Safe Noclip  = you cannot die, but nothing is saved: no progress, stars, achievements, verifying, attempts or jumps
          No Particles = hides the small square particles (trail, landing, explosions, portals, rings)
          The rest (Percentage, Hide Attempts, Show Hitboxes, No Glow and so on) are v1.4's own options.
          The pause menu has Music and SFX volume sliders.
Settings: config.ini in the save folder (window size, fullscreen, fps_limit, vsync, show_fps, render resolution)
          The frame rate is unlimited. For a cooler, quieter Mac set fps_limit=144 or so; if you see tearing set vsync=1
          show_fps=1 shows a frame rate counter in the top left corner
Discord:  your profile shows the level you are playing, its author and the time. Turn it off with enabled=0 under [discord]
          in config.ini. Needs the Discord desktop app.
Saves:    ~/Library/Application Support/AlterFiveGDPS   (log.txt there explains any crash)
          In Finder: Go > Go to Folder, and paste that path

Editor shortcuts
  W A S D             move selection one grid space       Shift + W A S D     small move
  1 / 2 / 3           Build / Edit / Delete tab          Option + D          deselect
  Q / E               rotate left / right                Option + Q / E      flip X / Y
  Backspace, Delete   delete selected                    Ctrl + D            duplicate
  Ctrl + Z            undo                               Ctrl + Shift + Z    redo
  Space               play / stop the song               Esc                 pause menu
  T                   swipe on / off
  Ctrl + mouse wheel  zoom at the cursor (no limits)
  Mouse wheel         move the camera up / down

Editor layers
  The arrows below "Edit Object" go back / forward one layer: ALL, 0, 1, 2, ...
  On a layer, objects from other layers are faded and cannot be selected.
  New and pasted objects go on the current layer. On ALL, new objects go on layer 0
  and pasted ones keep their layer. Layers are saved with the level and change nothing
  when it is played.

Editor: the pause menu
  Checkboxes (left): Preview Mode, Enable Ground, then
    Show Hitboxes: shows what kills you (red), what you stand on (blue) and the rest (green).
    Show Grid: turn the editor grid off or on.
    Preview Animations: spins saws and rotating decorations, as when playing. Saving keeps their rotation.
    These three are remembered after the game is closed.
  Gray buttons (right):
    Select All, Select All Left, Select All Right: selects every object, or those left / right of the
      middle of the screen (only the kinds allowed in the Delete tab, see below).
    Align X, Align Y: spreads the selected objects evenly between the outermost two, across or up.
Editor: Delete tab:
  Delete Selected (the game's own), Delete Start Pos: every Start Pos in the level,
  Delete Same Object: every object with the same ID as the ones selected. All can be undone.
  What can be selected: Any Object, Details Only (decoration), or Selected Object Only
  (only objects with the IDs that were selected when it was ticked).
Editor: Portals: select one ship, UFO, ball or cube portal and tick "Preview" to see the floor and ceiling of
  its part. Saved with the level.
Editor: Start Pos: its popup has a "Disable" checkbox. A disabled Start Pos is skipped when playing.
Editor: the Edit tab's third page has four small arrows that move the selection 1/60 of a block.
Editor: the grid goes six blocks under the ground.

Main menu: the X button in the top left corner closes the game (it asks first).

Level files (.gmd, as used by GDShare)
  Import: the up arrow above NEW in My Levels.
  Export: the arrow under HELP on the page of one of your levels.
  Levels from newer Geometry Dash versions lose what this version does not have: newer objects, scaling, groups,
  most triggers, and custom songs. The game tells you how many objects were left out.

Moving your save to another computer
  Settings > Export data saves it as an .afsave file; Settings > Import loads one (on Mac or Windows)

Importing a save from Android
  1. Export it with the AlterFive Save Exporter app (needs root access: BlueStacks with root turned on, or a rooted phone)
  2. Copy the .afsave file to this Mac
  3. In the game: Settings > Import, choose the file, press OK (the game closes), then start it again
  Importing replaces the current save. The old one is kept in a backup-<date> folder in the save folder above;
  to go back, close the game and copy its files over the ones in the save folder.
  Saves from official Geometry Dash are converted to 1.51: newer icons, colours, levels and objects are left out.
