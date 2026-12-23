AlterFive GDPS v1.4.1 - Mac build
=================================
Needs an Intel Mac with macOS 10.8 or later. Apple silicon Macs run it through Rosetta 2 (macOS offers to install it).

First start: drag "AlterFive GDPS" onto Applications and open it there. It is not notarized by Apple, so macOS stops it the first time:
  macOS 15 and later   click Done, then System Settings > Privacy & Security > Open Anyway
  older versions       right-click the app, choose Open, then Open again

Cmd can be used in place of Ctrl everywhere below.

Controls: mouse click / Space / Up / W / ; / 6 / 7 = jump    Esc = back or pause    Ctrl+Cmd+F or Option+Enter = fullscreen
          Each jump key clicks on its own, also while others are held: press two together for a fast double click
          Space also starts the level from its page and replays it from the complete screen
          Space also resumes from the in-level pause menu; leaving a level asks you to confirm (see Confirm Exit)
          Tab opens the Options window from anywhere (a level is paused first); Tab again closes it
          R = restart the level    Ctrl+P on the main menu = birds
          F12 (Fn+F12 on most Mac keyboards) = save a screenshot in the AlterFive folder in your Pictures folder
          Mouse wheel = scroll lists
          Practice mode: Z = place a checkpoint    X = delete the last one
          Practice mode in your own editor levels plays the level's music in sync
Options window (main menu, gear button, Options, or the gear in the pause menu; two pages, Next turns the page):
          Confirm Exit = ask before leaving a level
          Safe Noclip  = you cannot die, but nothing is saved: no progress, stars, achievements, verifying, attempts or jumps
          No Particles = hides the small square particles (trail, landing, explosions, portals, rings)
          The rest (Percentage, Hide Attempts, Show Hitboxes, No Glow and so on) are v1.4's own options.
          Music and SFX have volume sliders here when it is opened from the main menu; in a level they are in the pause menu.
          The volumes are remembered the next time you play.
Icon kit: tapping the locked "Subscribe to AlterFive GDPS on YouTube" color unlocks it.
Settings: config.ini in the save folder (window size, fullscreen, fps_limit, vsync, show_fps, show_cps, render resolution)
          fps_limit=60 is the default. For a smoother picture set your monitor's rate (144, ...), or 0 for no limit;
          if you see tearing set vsync=1
          show_fps=0 hides the frame rate counter in the top left corner
          show_cps=1 shows a click counter under it in levels: clicks in the last second /
            most in one second / all clicks, counted per attempt, green while held
Discord:  your profile shows the level you are playing, its author and the time. Turn it off with enabled=0 under [discord]
          in config.ini. Needs the Discord desktop app.
Updates:  Settings > How to play shows this build's version. "Check for updates" on that page asks GitHub
          for a newer one; if there is one, the game downloads it, puts the new app in place of this one and
          restarts. If it can't (the app is still in Downloads or on the disk image), your browser downloads
          the new DMG instead.
Saves:    ~/Library/Application Support/AlterFiveGDPS   (after a crash, send crash.txt from there)
          In Finder: Go > Go to Folder, and paste that path

Editor shortcuts
  W A S D             move selection one grid space       Shift + W A S D     small move
  1 / 2 / 3           Build / Edit / Delete tab          Option + D          deselect
  Q / E               rotate left / right                Option + Q / E      flip X / Y
  Backspace, Delete   delete selected                    Ctrl + D            duplicate
  Ctrl + Z            undo                               Ctrl + Shift + Z    redo
  Space               play / stop the song               Esc                 pause menu
  T                   swipe on / off
  F3                  Preview Mode on / off              F5                  hitboxes on / off
                      (F keys: with Fn on most Mac keyboards)
  Ctrl + mouse wheel  zoom at the cursor (no limits)
  Mouse wheel         move the camera up / down

Editor layers
  The arrows below "Edit Object" go back / forward one layer: ALL, 0, 1, 2, ...
  On a layer, objects from other layers are faded and cannot be selected.
  New and pasted objects go on the current layer. On ALL, new objects go on layer 0
  and pasted ones keep their layer. Layers are saved with the level and change nothing
  when it is played.

Editor: the pause menu
  Checkboxes (left):
    Preview Mode: the background, ground and objects in the level's colors instead of gray and
      white, with your player colors, following the color triggers as you scroll.
      While the music plays (Play button), the colors follow the music line instead, fading in over
      each trigger's time as when playing.
    Show Ground: shows the ground under the whole view.
    Show Hitboxes: shows what kills you (red), what you stand on (blue) and the rest (green).
    Show Grid: turn the editor grid off or on. The start line, ground line and music lines stay.
    Preview Animations: spins saws and rotating decorations, as when playing. Saving keeps their rotation.
    Those five are remembered after the game is closed.
    Select Filter: tick it with objects selected, and only objects with the same IDs can be selected
      (by Select All or by tapping) until it is unticked. Ticked with nothing selected, the first objects you
      select set its IDs. Separate from the Delete tab's Selected Object Only.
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
Editor: the Edit tab has three pages. The second ends with four smaller arrows that move the selection 1/60 of a block;
  the third has the flips, the 90 and 45 degree rotations and FREE.
Editor: the grid goes 40 blocks under the ground, and objects can be placed and moved down there and stay where you put them.
New levels are named "Unnamed 0", "Unnamed 1" and so on. A level left without a name gets the next number too.
The game keeps running in the background (another window in front, minimized): music and levels don't pause.
While it is minimized it makes no sound.
v1.4.1's own additions: Map Packs on the Create screen (the packs come from the server), and a slab tab in the
  editor's build menu. Your stars are checked with the server when the game starts, when the Create screen opens and
  after you claim a Map Pack: rerated levels and packs count at their stars now, deleted ones not at all.

Main menu: the X button in the top left corner closes the game (it asks first).
Main menu: the Discord button opens a page in your browser. Log in with Discord there and your game account is linked to it,
  as with Donnie's /link on the AlterFive Discord server.
  Once it is linked, the button shows your profile instead, with an Unlink button.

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

Wave 4 songs (10), songs 58 to 67 in the song lists:
  ANTONYMPH by Vylet Pony            https://www.newgrounds.com/audio/listen/1538347   artist: https://vyletpony.newgrounds.com/
  Massive Discharge by Zodin         https://www.newgrounds.com/audio/listen/565377
  30.000 by ColBreakz                https://www.newgrounds.com/audio/listen/772738    artist: https://colbreakz.newgrounds.com/
  Blaze by cornandbeans              https://www.newgrounds.com/audio/listen/71906
  Summer Breeze by ForeverBound      https://www.newgrounds.com/audio/listen/622111
  Up In My Jam by Kubbi              https://www.newgrounds.com/audio/listen/538102    artist: https://kubbi.newgrounds.com/
  Captain Cool by Bossfight          https://www.newgrounds.com/audio/listen/402814
  Powerful Sample Generator by TOWBEENZ   https://www.youtube.com/watch?v=PK1hErnozbk   artist: https://www.youtube.com/@towbeenz
  Chaoz Airflow by ParagonX9         https://www.newgrounds.com/audio/listen/245921
  Colors by Tobu                     https://www.youtube.com/watch?v=eyLml-zzXzw       artist: https://www.youtube.com/channel/UCAA6pKrh72sARBb7JCfp8AA

Wave 5 songs (10), songs 68 to 77 in the song lists:
  Bouncy BitHouse by OcularNebula    https://www.newgrounds.com/audio/listen/554044
  Citrus by Avixel                   https://www.newgrounds.com/audio/listen/1660304   artist: https://avixel.newgrounds.com/
  Ego Renegade Boy by FLAVOR FOLEY   https://www.youtube.com/watch?v=OSYmTw6_bjc       artist: https://www.youtube.com/@FLAVORFOLEY
  Energy Drink by Virtual Riot       https://www.youtube.com/watch?v=5IOVkstxkdE       artist: https://www.youtube.com/@VirtualRiot
  Eternity by DJVI                   https://www.newgrounds.com/audio/listen/318016
  hellooo wowowow by rkz             https://www.newgrounds.com/audio/listen/1091342   artist: https://rkz-music.newgrounds.com/
  Rebirth Blaster by Plexity         https://www.newgrounds.com/audio/listen/908247    artist: https://plexitymusic.newgrounds.com/
  Sound Blast by DJVI                https://www.newgrounds.com/audio/listen/422675
  Time Lapse by TheFatRat            https://www.youtube.com/watch?v=3fxq7kqyWO8       artist: https://thisisthefatrat.newgrounds.com/
  Visions by Pendulum                https://www.youtube.com/watch?v=uluzEwwYOwg       artist: https://www.youtube.com/@pendulum
  Each song's page in the game links to the song and its artist.
