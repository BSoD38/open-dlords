# Configuration

The game keeps the player's choices in files in its own folder:

- the **options**, an array of numbers: `gameopt.dat` in the Collector's Edition (1.5C), `config.dat` in Steam;
- the **keys**, `default.kbd`, a script for the game's console;
- `SSPATH.DAT` and, in Steam, `language.txt`.

The engine reads none of these files while it runs. The importer turns them into
[the engine's own settings](#what-this-engine-does) once.

## Options

Both files are an array of u32 values and nothing else. `gameopt.dat` has 21 values, 84 bytes. `config.dat` has 25
values, 100 bytes.

The game reads the file when it starts (1.5C `004333e0`, Steam `00442a00`). If there is no file, it takes a table of
defaults (1.5C `00601e30`, Steam `00752848`). At every change on [the screen of the
options](../systems/ui/options.md), the game writes the whole array back, and writes `default.kbd` too (1.5C `004333a0`,
Steam `00440010`).

A slider goes from 0 to 100. In the tables, "In the settings" is the name of the option in the engine's
[`settings.json`](#what-this-engine-does).

### `gameopt.dat`, Collector's Edition

| Index | On the screen | In the settings | Default | What the game does with it |
|---|---|---|---|---|
| 0 | MONSTER DIFFICULTY: 0 easy, 1 normal, 2 hard | `monster_difficulty` | 1 | Sets a factor to 0.65, 1 or 1.75 (`00434970`, kept at `00603be8`). The game applies the factor when a monster is spawned (`00492b60`, by way of `00603be4`). See [what the factor does](../systems/statuses.md#difficulty-and-monster-strength) |
| 1 | RANDOM ENCOUNTERS: 0 less, 1 normal, 2 more | `random_encounters` | 1 | Sets four numbers (`006a3384` to `006a3390`, `004349c0`): 5120, 120000, 5000 and 120000 for less, 0 for normal, −3072, −60000, −2000 and −60000 for more. The game adds each to one of the four numbers of [a segment's random encounters](tables/segment-table.md#the-random-encounters) |
| 2 | TARGET CONE | `target_cone` | 0 | Read through `00434a40` |
| 3 | COMPASS | `compass` | 1 | Kept at `00601ddc` |
| 4 | MOUSE X SENSITIVITY | `mouse_x_sensitivity` | 50 | Multiplied by 0.030003 and kept between 0.1 and 3 (`00434ad0`). The result sets how far the [mouse](#the-mouse) turns the player |
| 5 | MOUSE Y SENSITIVITY | `mouse_y_sensitivity` | 25 | The same for the player's pitch |
| 6 | MOUSE X INVERT | `mouse_x_inverted` | 0 | The mouse turns the player the opposite way |
| 7 | MOUSE Y INVERT | `mouse_y_inverted` | 0 | The same for the player's pitch |
| 8 | MOUSE Y AXIS LOCK | `mouse_y_locked` | 0 | The mouse does not change the pitch, unless the key of the camera is held |
| 9 | CAMERA SMOOTHING | `camera_smoothing` | 50 | How fast the [follow camera](../systems/camera.md#following-the-player) closes in |
| 10 | The size of the screen | `width`, `height` | 2 | 1 to 7: 640×480, 800×600, 1024×768, 1280×960, 1280×1024, 1600×1200, 2048×1536. The screen offers 2, 3, 5, 6 and 7 |
| 11 | GAMMA | `gamma` | 25 | The game passes on v × 0.015 + v² × 0.0002 + 0.5, which is 1 for a value of 25 (`00434ce0`, to `00413190`) |
| 12 | SHADOWS | `shadows` | 1 | Kept at `006166b4` |
| 13 | | | 0 | Nothing reads it |
| 14 | VIEW DISTANCE | `view_distance` | 50 | See below |
| 15 | TREE & GRASS DETAIL | `tree_and_grass_detail` | 100 | See below |
| 16 | MASTER VOLUME | `master_volume` | 100 | The volume is a hundredth of the value (`00434bb0`) |
| 17 | MUSIC VOLUME | `music_volume` | 75 | |
| 18 | SPEECH VOLUME | `speech_volume` | 100 | |
| 19 | SOUND EFFECTS VOLUME | `sound_volume` | 100 | |
| 20 | AMBIENT VOLUME | `ambient_volume` | 100 | A value below 1 turns the ambient sound off |

The view distance and the tree and grass detail change nothing, in either version. The options screen stores the two
sliders in the array (`00434dd0`) and puts the two numbers back on the sliders when it opens (`004347b0`). The array is
saved and read whole. Nothing else uses the two numbers:

- Each of their addresses (`006a3290`, `006a3294`) is in the executable only twice, for the two instructions above.
- No instruction indexes the array by a register.
- The address of the array is passed only to the file routines.
- The screen keeps a second copy of the array (`006a32b0`), and of that copy only the gamma is read.
- The routine of the sliders acts only for the five volumes and the gamma (`00433960`).

Steam is the same, with the two numbers at `007daa68` and `007daa6c` (`00441260`, `004410c0`). How far the game draws
is set by the view distance of the [segment](tables/segment-table.md#the-settings-in-each-version).

### `config.dat`, Steam

| Index | On the screen | In the settings | Default | What the game does with it |
|---|---|---|---|---|
| 0 | Difficulty: 0 novice, 1 normal, 2 advanced, 3 elite | `monster_difficulty` | 1 | Sets a [factor](../systems/statuses.md#difficulty-and-monster-strength) of 0.65, 1, 2 or 3 (`00440170`) |
| 1 | Random encounters: 0 less, 1 normal, 2 more | `random_encounters` | 1 | The same four numbers as in 1.5C (`004401f0`) |
| 2 | Target cone | `target_cone` | 1 | |
| 3 | TOON SHADER | `toon_shader` | 0 | Kept at `007cf154` |
| 4, 5 | Mouse X and Y sensitivity | `mouse_x_sensitivity`, `mouse_y_sensitivity` | 50, 50 | A fiftieth of the value, kept between 0.1 and 2 (`004402c0`) |
| 6, 7 | Mouse X and Y invert | `mouse_x_inverted`, `mouse_y_inverted` | 0 | |
| 8 | | `mouse_y_locked` | 0 | Not on the options screen. Kept at `007d18e4`, which nothing reads |
| 9 | Camera smoothing | `camera_smoothing` | 50 | Kept at `0078cf64`. The camera works out a speed from it that [nothing uses](../systems/camera.md#the-two-versions) (`00540370`) |
| 10, 11, 12 | The size of the screen and its refresh rate | `width`, `height`, `refresh_rate` | 1280, 1024, 60 | If there is no `config.dat`, the game takes the size of the desktop |
| 13 | POINT&CLICK MODE | `point_and_click` | 0 | Kept at `007dab10` |
| 14 | SHIELD BLOCK MODE | `shield_block` | 1 | Kept at `00752490` |
| 15 | Gamma | `gamma` | 25 | |
| 16 | Shadows | `shadows` | 1 | |
| 17 | Auto-swap melee and range weapon | `auto_swap_weapon` | 0 | Kept at `007d1924` |
| 18, 19 | View distance, tree and grass detail | `view_distance`, `tree_and_grass_detail` | 50, 100 | Read by nothing but the options screen, as in 1.5C |
| 20 to 24 | Master, music, speech, sound effects and ambient volume | as in 1.5C | 100, 50, 100, 100, 100 | Each volume is a hundredth of its value (`00440380`) |

### The mouse

The mouse turns the player smoothly: each movement is spread over several frames.

In the Collector's Edition one routine takes the mouse's counts (`0049d6a0`). It first handles a count to the side:
it reverses the direction if the invert option is on, and multiplies the count by the sensitivity. For each axis the
routine keeps seven numbers. Each frame it:

1. halves all seven numbers (`0049d630`);
2. puts the new number in the next place;
3. returns a seventh of the sum of the seven, times 0.8 (`0049d660`).

So one count turns the player for seven frames, by half as much in each frame as in the frame before. In total the
player turns by 0.8 × (2 − 1/64) ÷ 7 = 0.227 of the count. That is 0.34 units at a sensitivity of 50, and for the pitch
0.17 units at a sensitivity of 25. A count up or down is handled the same way, unless the Y axis lock drops it. The lock
does not work while the key of the camera is held. The result for the frame is added to the turn that the keys give the
player in that frame (`00404830`).

The Steam routine (`004b5b00`) keeps three numbers for each axis. It halves them the same way and returns a third of
their sum, times 1. In total the player turns by 0.58 of a count, which is 0.58 units on either axis at the Steam
sensitivity of 50. Steam has no lock of the Y axis. Once the left button has been held for 150 ms, a count to the side
swings the camera round the player instead of turning the player (`004af370`).

In point-and-click mode the counts move a pointer and do not turn the player, unless one of these is true:

- the right button is held with the pointer off the regions of the screen (`004b5aa0`);
- the left button has been held for 150 ms while two numbers are −1 (`00754930`, `00754934`). What these two numbers
  are is not known.

In both versions the mouse does not turn a player who has bit 2 of the flag byte set.

## The console

Both versions of the game have a console, and `default.kbd` is a script for it. A line of a script is a command and its
arguments (1.5C `004366b0`):

- Spaces, tabs and double quotes separate words, so a quoted word cannot contain a space.
- A line has 15 arguments at most. A word of more than 48 characters is dropped.
- Names are case-sensitive: `Bind` is not `bind`.
- A line that names no command is skipped.

In a file a line has 255 characters at most, and the text after a `#` is a comment.

Four commands belong to the console itself. All others are [the game's commands](#commands).

| Command | Does |
|---|---|
| `bind <key> <command>` | Makes the key run the command (1.5C `004150b0`). Words after the command are joined to the command with spaces. A key has one command, and binding the key again replaces it. A command can have any number of keys. There can be up to 128 bindings in all. A command whose name begins with `+` also runs when the key is released, by its second routine |
| `unbind <key>` | Removes the command from the key |
| `unbindall` | Removes the commands from all keys |
| `exec <file>` | Runs the lines of a file. The file with the extension `.kbd` is read, whatever extension is given |

### Key names

Both versions hold a table of key names (1.5C `00603c60`, Steam `00753fb8`). It has 140 names of 16 characters at most,
each with the DirectInput code of its key.

| Names | Keys |
|---|---|
| `a` to `z`, `A` to `Z` | The letters. Either case names the same key |
| `1` to `0`, and `!` `@` `#` `$` `%` `^` `&` `*` `(` `)` | The digits of the top row |
| `-` `_`, `=` `+` | The two keys after them |
| `K_F1` to `K_F12` | |
| `K_ESCAPE`, `K_TILDE`, `K_TAB`, `K_CAPSLOCK`, `K_BACKSPACE`, `K_RETURN`, `K_SPACE` | `K_TILDE` is the key left of 1 |
| `K_LSHIFT`, `K_RSHIFT`, `K_LCONTROL`, `K_RCONTROL`, `K_LALT`, `K_RALT` | |
| `K_LBRACKET`, `K_RBRACKET`, `K_SEMICOLON`, `K_APOSTROPHE`, `K_BACKSLASH`, `K_COMMA`, `K_PERIOD` | |
| `?`, `K_QUESTION`, `K_SLASH` | One key, the slash |
| `K_INS`, `K_DEL`, `K_HOME`, `K_END`, `K_PGUP`, `K_PGDN` | |
| `K_UP`, `K_DOWN`, `K_LEFT`, `K_RIGHT` | |
| `K_NUMPAD0` to `K_NUMPAD9`, `K_ADD`, `K_SUBTRACT`, `K_MULTIPLY`, `K_DIVIDE`, `K_DECIMAL`, `K_ENTER` | The numeric keypad. `K_ENTER` is its Enter |
| `MOUSE1`, `MOUSE2`, `MOUSE3` | The buttons of the mouse, with codes `0xf0` to `0xf2` |

A name stands for a position on the keyboard: `a` is the key where a QWERTY keyboard has A.

### `default.kbd`

When the game starts, it clears all key bindings and runs `exec default.kbd` (1.5C `00551210`). It runs nothing else,
so nothing else binds a key at that point.

The game writes the file itself, together with the options (1.5C `00437c00`, Steam `004443d0`). The file has a header
of comments, then a `bind` line for each key that has a command. Some keys are left out:

- in both versions, the keys of `fly`, `debug`, `genenc` and `mon_freeze`;
- in 1.5C also the keys of `remote_off`, `remote_cyc`, `mon_passive`, `weather` and `+d_modelmip`.

The Collector's Edition adds two lines, `mouse_X_axis "LOOK"` and `mouse_Y_axis "LOOK"`, for two commands that do
nothing.

[The keyboard screen](../systems/ui/options.md#the-keys) takes 30 commands from a table (1.5C `00602558`, Steam
`00752e50`). That of Steam shows only the first 23. A record of the table is 72 bytes:

| Offset | Type | Meaning |
|---|---|---|
| 0 | u32 | Number of the record |
| 4 | u32 | Label: string 4200 + this of [`D6STRING.DAT`](text-and-scripts.md#string-table) |
| 8 | char[32] | The command, in double quotes |
| 40 | char[16] × 2 | The names of two keys, the second often empty |

The two keys in a record are the keys the game ships with. When the player asks for it, the screen binds them again
(1.5C `00435330`). In the Collector's Edition, leaving the screen clears every key and binds what it shows
(`00435280`). So if a line was added to the file that binds a key to any other command, that binding is lost then.

### The other scripts

Both installs have two more scripts: `autoexec.kbd`, which runs `cheats.kbd`, and `CHEATS.KBD`, which binds four keys
to `debug`, `genenc`, `mon_freeze` and `fly`. Neither executable contains the name `autoexec`, and each runs only
`default.kbd`. So nothing reads these two files, and the four commands [do nothing](#commands) anyway.

### Commands

A command is a name of 31 characters at most and two routines: one for when the key goes down and one for when it goes
up (1.5C `00602ff8`, 65 commands; Steam `007537e0`, 46). In the tables below, the label is the one on the keyboard
screen, and the keys are those in that screen's table.

The Collector's Edition kept old command names and made the commands do other things. For example, `run_toggle` uses
the object ahead of the player, and `+cam_swingleft` brings the camera nearer.

**Collector's Edition**

| Command | Label | Keys | Does |
|---|---|---|---|
| `+forward` | FORWARD | W, Up | Goes forward, and [runs](../systems/player-movement.md#the-commands) (`004152f0`) |
| `+back` | BACKSTEP | S, Down | Goes back |
| `+moveleft`, `+moveright` | STRAFE LEFT, RIGHT | A, Left; D, Right | Goes sideways |
| `+lookleft`, `+lookright` | LOOK LEFT, RIGHT | Numpad 4; Numpad 6 | Turns the player |
| `+lookup`, `+lookdown` | LOOK UP, DOWN | Page Up; Page Down | Changes the player's pitch |
| `jump` | JUMP | Space, Numpad 0 | |
| `+actionbutton` | ACTION BUTTON | Numpad 1 | [Swings at whatever is ahead](../systems/combat/swings.md#from-the-swing-to-the-hit) (`00443af0`). The left button of the mouse does the same |
| `+blockbutton` | BLOCK BUTTON | Numpad 3 | The right button of the mouse does the same |
| `run_toggle` | GET-ACTIVATE-TALK | Left and right Shift | Uses whatever is ahead (`00415810`, answered by `00443640`) |
| `realtime_turnbase` | EQUIP & INVENTORY | E | |
| `group_party` | CHARACTER STATS | C | |
| `cam_swinglock` | QUEST LOG | L | |
| `attack_mode` | QUICK WEAPON | Q | Changes between the [melee and the ranged weapon](../systems/inventory.md#the-melee-and-the-ranged-weapon), or puts [a spell that is ready](../systems/ui/quick-slots.md#a-spell-that-is-ready) away (`00415850`, `00419060`) |
| `split_party` | FAST MAGIC MENU | F | Opens no menu: makes [a spell ready](../systems/ui/quick-slots.md#a-spell-that-is-ready), or puts it away (`00415830`, `00443e00`) |
| `pc_kill` | REVIVE | R | |
| `hotkey_talk` | CHAT (MULTIPLAYER) | Return | |
| `quit_game` | OPTIONS MENU | Escape | |
| `devstats` | HELP DISPLAY | ? | Opens [the help page](../systems/ui/options.md#the-help-page) |
| `mouse_menu` | AUTOMAP TOGGLE | M | |
| `cam_toggle` | MOUSE MENU | V | Opens [the page of the mouse](../systems/ui/options.md#the-page-of-the-mouse) |
| `+safemode_override` | CAMERA CONTROL | Left and right Control | While the key is held, the mouse [swings the camera](../systems/camera.md#following-the-player) |
| `+cam_swingleft`, `+cam_swingright` | ZOOM IN, OUT | Delete; End | Moves the camera nearer or farther |
| `centerview` | CENTER VIEW | The key left of 1 | |
| `cam_move` | Y-AXIS LOCK | Z | Turns the Y axis lock (option 8) on or off, and shows a message that says so (`00415910`) |
| `+viewdistin`, `+viewdistout` | VIEW DISTANCE IN, OUT | Numpad −; Numpad + | Doubles or halves the scale of the automap, between 0.5 and 4 (`0049ca10`) |
| `+cam_zoomin`, `+cam_zoomout` | | | Lowers or raises a height of the follow camera by 128, between 0 and 16,384 (`00661078`) |
| `movearrows_on`, `pc_aimode`, `option_menu`, `save_menu` | | | What these commands do is not known |
| `mouse_X_axis`, `mouse_Y_axis`, `pause`, `viewres`, `fly`, `remote_cyc`, `remote_off`, `mon_passive`, `weather`, `debug`, `genenc`, `mon_freeze`, `+X_axis_toggle`, `+Y_axis_toggle`, `wizardeye`, `hotkey_fight`, `hotkey_spell`, `hotkey_use`, `hotkey_give`, `hotkey_drag`, `hotkey_thief`, `hotkey_sneak`, `+d_modelmip`, `+run`, `cam_style` | | | Nothing: all of these have the same empty routine (`004ad530`) |

**Steam**

| Command | Label | Keys | Does |
|---|---|---|---|
| `+forward` | FORWARD | W, Up | |
| `+back` | BACKSTEP | S, Down | |
| `+moveleft`, `+moveright` | MOVE/TURN LEFT, RIGHT | A, Left; D, Right | Goes sideways, or turns the player in point-and-click mode |
| `+lookleft`, `+lookright` | | | Turns the player |
| `+lookup`, `+lookdown` | LOOK UP, DOWN | Page Up; Page Down | |
| `jump` | JUMP | Space, Numpad 0 | |
| `combat_mode` | POINT&CLICK MODE TOGGLE | Left and right Control | |
| `+actionbutton` | ATTACK/ACTION BUTTON | Numpad 1 | |
| `+blockbutton` | SHIELD BLOCK MODE | Left and right Shift | In point-and-click mode, turns the shield block mode on or off (`0041af70`) |
| `run_lock` | RUNLOCK TOGGLE | Caps Lock | Keeps the player moving forward (`0041b060`) |
| `object_action` | GET-ACTIVATE-TALK | E | Uses whatever is ahead |
| `target_cycle` | TARGET ENEMY CYCLE | Tab | Makes the next enemy [the target](../systems/ui/hud.md#who-is-the-target) (`0044b340`) |
| `pc_revive` | REVIVE | R | |
| `equip_page` | CHARACTER STATS & EQUIPMENT | C | |
| `magic_display` | SPELLBOOK | B | |
| `pcstat_page` | CHARACTER CLASS & SKILLS | V | |
| `quest_log` | QUEST LOG | L | |
| `automap_display` | AUTOMAP ON/OFF | M | |
| `game_menu` | SAVEGAME & QUIT MENU | Escape | |
| `mouse_menu` | INVENTORY TOGGLE | I | |
| `chat_mode` | CHAT (MULTIPLAYER) | Return | |
| `swap_weapon` | SWAP MELEE/RANGE WEAPON | Q | Changes between the melee and the ranged weapon (`00453d80`) |
| `centerview` | CENTER VIEW | The key left of 1, Numpad 5 | |
| `+map_zoomin`, `+map_zoomout` | MAP ZOOM IN, OUT | Numpad −; Numpad + | |
| `+cam_zoomin`, `+cam_zoomout` | ZOOM IN, OUT | Delete; End | Ask the follow camera to move nearer or farther (`004b4960`) |
| `+cam_viewdistin`, `+cam_viewdistout` | VIEW DISTANCE IN, OUT | Numpad /; Numpad * | Each press takes 8 tiles off [the view distance](#the-view-distance-in-steam), or adds 8 tiles (`004b4aa0`) |
| `+vanity_camera`, `camera_lock`, `help_page`, `fly`, `debug`, `genenc`, `mon_freeze`, `+run`, `sneak_mode`, `pause_game` | | | Nothing: all of these have the same empty routine (`004abee0`) |

### The view distance in Steam

In Steam the player can change the view distance with two keys. The Collector's Edition has no such keys.

Steam counts the view distance in tiles of 1,024 units (`00756660`). The loader sets the number with every segment: 104
on the terrain, 64 for most segments, and also 48 and 52. Each press of `+cam_viewdistin` or `+cam_viewdistout` changes
it by 8, between 48 and 104. A number above 104 becomes 104 at a press of "out" (`004b4aa0`).

The frame routine (`00453d80`) compares the number with the number it saw last. On a change it sets the far plane to the
new distance and [sets the fog again](tables/segment-table.md#open-points). The number is not saved and has nothing to
do with option 18.

The routine of the two keys also has modes that use these keys to tune the fog, the brightness, the sky and the field of
view. The mode (`00786478`) is 3 in the executable and nothing writes it, so none of these modes runs.

## `SSPATH.DAT`

Each line of the file is a name and a folder. The names are `CD-ROM`, `NARRATOR`, `SPEECH`, `MUSIC` and `MOVIE`. The
game writes the file each time it starts, from values that are in its code (1.5C `004463b0`, Steam `00458a30`), and
never reads it. The game's table of names has five more names, for which it writes no line: `INSTALL`, `MODEL-MONSTER`,
`MODEL-PROP`, `MODEL-ITEM` and `MODEL-REFPAL`.

## `language.txt`

Only Steam has this file. The first letter of the file sets the language (`00584d20`): E, F, G, I, R or S. The language
decides which letter the names of the [data files](README.md) begin with.

## What this engine does

`odl::formats::GameOptions` reads either options file and tells the two apart by their size.
`odl::formats::KeyScript` reads a console script: the keys that the script leaves bound, the files it runs, and its
other lines. `odl::formats::key_code` gives the code for a key's name.

```sh
dltool config gameopt.dat
dltool config default.kbd
```

The first command prints the options as JSON. The second prints a line for each key with its command.

The engine keeps its own settings in one file, `settings.json`, in the per-user data folder that
SDL gives for `open-dlords` (`~/.local/share/open-dlords` on Linux), beside the folders `imported`
and `saves`. `odl::data::Settings` reads and writes it:

```json
{
  "games": {
    "main": "collectors",
    "collectors": "/path/to/Dungeon Lords",
    "steam": ""
  },
  "options": {
    "monster_difficulty": 1,
    "mouse_x_sensitivity": 50,
    "width": 800,
    "height": 600
  },
  "display": {
    "fullscreen": false,
    "width": 1280,
    "height": 720
  },
  "fixes": {
    "run_diagonally": false,
    "tilt_under_water": false,
    "orbit_camera": false,
    "stiff_camera": false,
    "damage_stops_healing": false,
    "goblin_mage_footsteps": false,
    "attacks_break_props": false
  },
  "rules": {
    "movement": "steam"
  },
  "ui": {
    "skin": "steam",
    "parts": {
      "vitals": "collectors"
    }
  },
  "keys": {
    "forward": ["W", "Up"],
    "use": ["Left Shift", "Right Shift"]
  }
}
```

- `games` has the folders that the player chose on [the start screen](../playing.md#the-start-screen). `main` is the
  version that is played, `collectors` or `steam`. The folder of a version that the player does not have is empty. Folders
  on the command line are used instead of these.
- `options` has the options of both tables above, under the names given there. The size of the screen is always a width
  and a height. The engine does not use this size: it is the resolution that the original was played at.
  [The page of the settings](../systems/ui/options.md#what-this-engine-does) changes all the others that the version in
  play has. When a setting changes in the game, all of `options` is written. So a change that you make to it in the file
  while the program runs is lost.
- `display` says how the game is shown: the size of its window, or with `fullscreen` the display mode. The engine takes
  the closest display mode that the display has. A size of 0, or one that is too large to draw, is an error. SCREEN
  RESOLUTION on the page of the settings changes this size.
- `fixes` lists the things of the original that the player has fixed. Each fix is separate and stays off until it is set
  to `true`. A file that was written before a fix existed has no line for the fix until the window of the settings
  writes one.
  - `run_diagonally`: forward and a sideways key together run at 45 degrees, with the body turned that way, [as Steam
    does](../systems/player-movement.md#what-this-engine-does). Stepping aside and going back stay as the Collector's
    Edition has them.
  - `tilt_under_water`: the body also leans towards where the player looks while it hovers and fights under water. Both
    versions of the game do this only while the player swims forward.
  - `orbit_camera` and `stiff_camera` change [how the camera is handled](../systems/camera.md#the-two-settings). With
    the first, the mouse turns the camera round a player who stands still. With the second, the camera follows without
    easing.
  - `damage_stops_healing`: drowning, burning, bleeding and any other damage except poison stop [the natural healing of
    Steam](../systems/statuses.md#healing-by-itself) for 5 seconds, as an attack does.
  - `goblin_mage_footsteps`: the goblin mage, [body type 155](tables/animation-sounds.md#what-is-in-it), makes footsteps.
  - `attacks_break_props`: every melee hit of the player that meets no creature breaks the crate or barrel in front, [if
    the weapon reaches it](../systems/prop-animation.md#with-the-fix).
- `rules` says whose rules the player wants, `collectors` or `steam`, for each of the groups `movement`, `survival`,
  `healing`, `encounters`, `locks`, `loot`, `conversation` and `music`. See [the rules of either
  version](../systems/rulesets.md). A group that is left out follows the version in play. A group or a version that the
  engine does not have is an error.
- `ui` says which skins the player wants for the [parts of the UI](../systems/ui/README.md): `skin` for all of them,
  and under `parts` a skin for a single role.
  - A skin is `plain`, `collectors`, `steam` or `custom`. `custom` is for a part of this engine's own.
  - The roles are `vitals`, `notices`, `overhead_texts`, `conversation`, `loot`, `main_menu`, `new_character`,
    `saved_games`, `quests`, `inventory`, `spells`, `character`, `breath`, `lock`, `moon_bridge`, `compass`,
    `message_box` and `options`.
  - Without `skin`, the parts have the skin of the version in play.
  - A skin can have no part for a role, or none that can show the game in play. Then [the next
    skin](../systems/ui/README.md#how-a-part-is-chosen) is used instead.
  - A skin or a role that the engine does not have is an error.
- `keys` lists the keys of each action. A key is named as SDL names its position on the keyboard: `W`, `Left Shift`,
  `Keypad 4`, `PageUp`.
- Anything that the file leaves out keeps the value that the Collector's Edition ships with. An action that the engine
  does not have is an error, and so is a key that SDL has no name for.

The actions are `forward`, `back`, `left`, `right`, `turn_left`, `turn_right`, `look_up`, `look_down`, `jump`,
`attack`, `block`, `use`, `camera`, `camera_nearer`, `camera_farther`, `quest_log`, `inventory`, `spellbook`,
`character`, `classes_and_skills`, `mouse_page`, `help`, `mouse_y_lock`, `menu`, `swap_weapon`, `ready_spell`,
`cycle_target`, `cast`, `quick_save`, `quick_load`, and `quick_slot_1` to `quick_slot_24`. `attack` is the action button
and `block` the block button.

Five actions open and close a window:

| Action | Key if the file has none | Command in the Collector's Edition | Command in Steam |
|---|---|---|---|
| `quest_log` | L | `cam_swinglock` | `quest_log` |
| `inventory` | I | `realtime_turnbase`, which is E | `mouse_menu` |
| `spellbook` | B | – | `magic_display` |
| `character` | C | `group_party` | `equip_page` |
| `classes_and_skills` | V | – | `pcstat_page` |

Some actions have no command in the original game:

- `cast`, `quick_save` and `quick_load` are R, Insert and Home unless the file says otherwise.
- The [quick slots](../systems/ui/quick-slots.md) have keys that are fixed in both versions: 1 to 9, 0, - and =, then
  F1 to F12. The Collector's Edition has the first 8 slots.
- The Collector's Edition has no command for `cycle_target`, which is Tab and does nothing in its games.
- Steam has no command for `ready_spell`, which is F and does nothing in its games. The command of the Collector's
  Edition is `split_party`.
- Steam has none for `mouse_page`, `help` and `mouse_y_lock` either. They are V, / and Z, and do nothing in its games.
  The commands of the Collector's Edition are `cam_toggle`, `devstats` and `cam_move`.

If the file gives a key to two actions, the key does only one of them:

- **An action of the list above** loses the key to any other action.
- **A window** wins the key from any action but a quick slot and, in a game of the Collector's Edition, `mouse_page`,
  `help` and `mouse_y_lock`.
- **V** is in the file twice, because the file is the same for both versions. It is `mouse_page` in a game of the
  Collector's Edition and `classes_and_skills` in one of Steam. The window of `classes_and_skills` is a part of Steam's
  interface. To open it in a game of the Collector's Edition that has this part, give the action a key of its own.

A file that names no quick slot was written before quick slots existed, when F5 and F9 were the keys of `quick_save`
and `quick_load`. If the file still has exactly these two keys, the engine treats them as left out, so Insert and Home
take their place. Any other keys stay as they are written.

If there is no file, the game program writes one (`odl::importer::settings_in`). It takes the options from
`gameopt.dat` or `config.dat`, and for each action the keys that `default.kbd` binds to the command of that version.
Without an options file each option has its default, and `target_cone`, `mouse_y_sensitivity` and `music_volume` have
those of the version that is played. After that the file is the player's, and it is the same file for both versions.
These are not taken over from `default.kbd`:

- an action that `default.kbd` gives no key keeps the engine's key;
- Steam has no command for `camera`, which keeps Control, and no command that holds the block up, so `block` keeps
  Numpad 3;
- the buttons of the mouse.

In the game, Pause opens a plain [window of the settings](../playing.md#settings). It changes `display`, `fixes`,
`rules`, `ui` and, among the `options`, `compass`, `target_cone`, the five volumes, the four of the mouse, and in a game
of the Collector's Edition `mouse_y_locked` and `camera_smoothing`. The changes apply at once and are written to the
file. The rest of what the engine reads from the file is kept as it is there. In the same way [the page of the
mouse](../systems/ui/options.md#what-this-engine-does) of the Collector's Edition changes both sensitivities,
`mouse_y_inverted` and `mouse_y_locked` when it closes, and the key of `mouse_y_lock` changes `mouse_y_locked`.

In the main menu, [the page of the settings](../systems/ui/options.md#what-this-engine-does) changes `display` and
`options`, and the page of the keys changes `keys`. Both write at once. The keys of all actions are written then, so a
change that was made to `keys` in the file while the program runs is lost. Until the player changes a key in the game,
such a change stays in the file, and it holds from the next start.

If there is a `settings.json` in the folder `imported` and none in its proper place yet, the file is moved there.
`--import-dir` does not change where the file is.

`odl::data::Settings::bind` gives an action a new key, as the pages of the keys do: it replaces the first or the second
key of the action, takes the new key from every other action, and says which ones have lost it. A third key stays as it
is. An action that loses its first key has its second one as the first. `Controls::set_keys` then has the game take the
new keys.

The [game program](../playing.md) takes its keys, fixes, rules, display and skins from the file. Of the options it takes
those that the window changes, and `random_encounters` and `monster_difficulty` as a game begins or is loaded. It does
nothing with the other options yet.

`mouse_x_sensitivity`, `mouse_y_sensitivity`, `mouse_x_inverted` and `mouse_y_inverted` work by [the
numbers](#the-mouse) of the version that is played, whatever the `rules` of the movement say. So the same value turns
the player farther in a game of Steam. A count turns the player at once by its total, and is not spread over several
frames. `mouse_y_locked` and `camera_smoothing` do nothing in a game of Steam, as in the original.

## Open points

- What the routines behind the commands that open a screen do, and those behind `+map_zoomin` and `+map_zoomout` in
  Steam (`00477870`, `004778d0`).
- What three flags of the Steam mouse routine are for: a left press released within 150 ms (`007dac50`), a second press
  within 200 ms (`008b8604`), and a flag that a count up or down clears (`007dab24`).
- The engine does nothing with some of the options.
