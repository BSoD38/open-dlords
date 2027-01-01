# Configuration

What the game keeps of the player's choices, in its own folder:

- the **options**, an array of numbers: `gameopt.dat` in the Collector's Edition (1.5C),
  `config.dat` in the Steam release;
- the **keys**, `default.kbd`, a script for the game's console;
- `SSPATH.DAT` and, in the Steam release, `language.txt`.

The engine reads none of them while it runs. The importer makes
[its own settings](#what-the-code-here-does) of them once.

## Options

Both files are an array of u32 and nothing else: 21 of them in `gameopt.dat`, 84 bytes, and
25 in `config.dat`, 100 bytes.

The game reads the file when it starts (1.5C `004333e0`, Steam `00442a00`) and takes a table
of defaults when there is none (1.5C `00601e30`, Steam `00752848`). It writes the whole array
back each time the player leaves the options screen, and `default.kbd` with it (1.5C
`004333a0`, Steam `00440010`).

A slider goes from 0 to 100. "In the settings" is the name of the option in the engine's
[`settings.json`](#what-the-code-here-does).

### `gameopt.dat`, Collector's Edition

| Index | On the screen | In the settings | Default | What the game does with it |
|---|---|---|---|---|
| 0 | MONSTER DIFFICULTY: 0 easy, 1 normal, 2 hard | `monster_difficulty` | 1 | Sets a factor to 0.65, 1 or 1.75 (`00434970`, kept at `00603be8`). [What it does](../systems/statuses.md#the-strength-of-a-creature) is done when a monster is spawned (`00492b60`, by way of `00603be4`) |
| 1 | RANDOM ENCOUNTERS: 0 less, 1 normal, 2 more | `random_encounters` | 1 | Sets four numbers (`006a3384` to `006a3390`, `004349c0`): 5120, 120000, 5000 and 120000 for less, 0 for normal, −3072, −60000, −2000 and −60000 for more. The game adds each to one of the four numbers of [a segment's random encounters](tables/segment-table.md#the-random-encounters) |
| 2 | TARGET CONE | `target_cone` | 0 | Asked for by way of `00434a40` |
| 3 | COMPASS | `compass` | 1 | Kept at `00601ddc` |
| 4 | MOUSE X SENSITIVITY | `mouse_x_sensitivity` | 50 | Times 0.030003, kept between 0.1 and 3 (`00434ad0`): how far the [mouse](#the-mouse) turns the player |
| 5 | MOUSE Y SENSITIVITY | `mouse_y_sensitivity` | 25 | The same for its pitch |
| 6 | MOUSE X INVERT | `mouse_x_inverted` | 0 | The mouse turns the player the other way |
| 7 | MOUSE Y INVERT | `mouse_y_inverted` | 0 | The same for its pitch |
| 8 | MOUSE Y AXIS LOCK | `mouse_y_locked` | 0 | The mouse does not change the pitch, unless the key of the camera is held |
| 9 | CAMERA SMOOTHING | `camera_smoothing` | 50 | How fast the [follow camera](../systems/camera.md#following-the-player) closes in |
| 10 | The size of the screen | `width`, `height` | 2 | 1 to 7: 640×480, 800×600, 1024×768, 1280×960, 1280×1024, 1600×1200, 2048×1536. The screen offers 2, 3, 5, 6 and 7 |
| 11 | GAMMA | `gamma` | 25 | Passed on as v × 0.015 + v² × 0.0002 + 0.5, which is 1 for 25 (`00434ce0`, to `00413190`) |
| 12 | SHADOWS | `shadows` | 1 | Kept at `006166b4` |
| 13 | | | 0 | Read by nothing |
| 14 | VIEW DISTANCE | `view_distance` | 50 | See below |
| 15 | TREE & GRASS DETAIL | `tree_and_grass_detail` | 100 | See below |
| 16 | MASTER VOLUME | `master_volume` | 100 | A hundredth of it is the volume (`00434bb0`) |
| 17 | MUSIC VOLUME | `music_volume` | 75 | |
| 18 | SPEECH VOLUME | `speech_volume` | 100 | |
| 19 | SOUND EFFECTS VOLUME | `sound_volume` | 100 | |
| 20 | AMBIENT VOLUME | `ambient_volume` | 100 | Below 1 it turns the ambient sound off |

The view distance and the detail of trees and grass change nothing, in either release. The
options screen stores the two sliders in the array (`00434dd0`) and puts the two numbers
back on the sliders when it opens (`004347b0`), and the array is saved and read whole.
Nothing else has the address of either number (`006a3290`, `006a3294`): each is in the
executable twice, for those two instructions. No instruction indexes the array by a
register, its address is passed to the file routines alone, and of the second copy that the
screen keeps (`006a32b0`) only the gamma is read. The routine of the sliders acts for the
five volumes and the gamma (`00433960`). The Steam release is the same, with the two numbers
at `007daa68` and `007daa6c` (`00441260`, `004410c0`). How far the game draws is the
[segment's](tables/segment-table.md#the-settings-in-each-release) view distance.

### `config.dat`, Steam release

| Index | On the screen | In the settings | Default | What the game does with it |
|---|---|---|---|---|
| 0 | Difficulty: 0 novice, 1 normal, 2 advanced, 3 elite | `monster_difficulty` | 1 | A [factor](../systems/statuses.md#the-strength-of-a-creature) of 0.65, 1, 2 or 3 (`00440170`) |
| 1 | Random encounters: 0 less, 1 normal, 2 more | `random_encounters` | 1 | The same four numbers as in 1.5C (`004401f0`) |
| 2 | Target cone | `target_cone` | 1 | |
| 3 | TOON SHADER | `toon_shader` | 0 | Kept at `007cf154` |
| 4, 5 | Mouse X and Y sensitivity | `mouse_x_sensitivity`, `mouse_y_sensitivity` | 50, 50 | A fiftieth of it, kept between 0.1 and 2 (`004402c0`) |
| 6, 7 | Mouse X and Y invert | `mouse_x_inverted`, `mouse_y_inverted` | 0 | |
| 8 | | `mouse_y_locked` | 0 | Not on the screen. Kept at `007d18e4`, which nothing reads |
| 9 | Camera smoothing | `camera_smoothing` | 50 | |
| 10, 11, 12 | The size of the screen and its refresh rate | `width`, `height`, `refresh_rate` | 1280, 1024, 60 | Without a `config.dat` the game takes the size of the desktop |
| 13 | POINT&CLICK MODE | `point_and_click` | 0 | Kept at `007dab10` |
| 14 | SHIELD BLOCK MODE | `shield_block` | 1 | Kept at `00752490` |
| 15 | Gamma | `gamma` | 25 | |
| 16 | Shadows | `shadows` | 1 | |
| 17 | Auto-swap melee and range weapon | `auto_swap_weapon` | 0 | Kept at `007d1924` |
| 18, 19 | View distance, tree and grass detail | `view_distance`, `tree_and_grass_detail` | 50, 100 | Read by nothing but the options screen, as in 1.5C |
| 20 to 24 | Master, music, speech, sound effects and ambient volume | as in 1.5C | 100, 50, 100, 100, 100 | A hundredth of each (`00440380`) |

### The mouse

The Collector's Edition takes the mouse's counts in one routine (`0049d6a0`). A count to the
side is turned round if the option says so and multiplied by the sensitivity. The routine
keeps seven numbers for each axis: each frame it halves all seven (`0049d630`), puts the new
one in the next place, and gives a seventh of their sum times 0.8 (`0049d660`). A count so
turns the player for seven frames, by half as much in each as in the one before, and in all
by 0.8 × (2 − 1/64) ÷ 7 = 0.227 of itself: 0.34 units at a sensitivity of 50, and the pitch
by 0.17 at one of 25. One up or down goes likewise, unless the lock drops it. The frame's
number is added to what the keys turn the player by in that frame (`00404830`).

The Steam release's routine (`004b5b00`) keeps three numbers for each axis, halves them the
same way and gives a third of their sum, times 1: 0.58 of a count, which is 0.58 units on
either axis at its sensitivity of 50. It has no lock of the Y axis. In point-and-click mode
the counts move a pointer and turn nothing, unless the right button is held with the pointer
off the regions of the screen (`004b5aa0`), or the left button has been held for 150 ms
while two numbers are −1 (`00754930`, `00754934`), which were not read. In both releases a
player with bit 2 of its flag byte set gets no turn.

## The console

`default.kbd` is a script of the game's console, which both releases have. A line is a
command and its arguments (1.5C `004366b0`):

- words are parted by spaces, tabs and double quotes, so a quoted word cannot hold a space;
- there are 15 arguments at most, and a word of more than 48 characters is dropped;
- names are matched as they are written: `Bind` is not `bind`;
- a line that names no command is passed over.

In a file a line has 255 characters at most, and what follows a `#` is a comment.

Four commands are the console's own. All others are [the game's](#commands).

| Command | Does |
|---|---|
| `bind <key> <command>` | Has the key run the command (1.5C `004150b0`). Words after the command are joined to it with spaces. A key has one command, and binding it again replaces that; a command can have any number of keys, up to 128 bindings in all. A command whose name begins with `+` is run again when the key is let go, by its second routine |
| `unbind <key>` | Takes the key's command away |
| `unbindall` | Takes every key's command away |
| `exec <file>` | Runs the lines of a file. Whatever extension is given, `.kbd` is read |

### Key names

A key is named as in a table that both releases hold (1.5C `00603c60`, Steam `00753fb8`): 140
names of 16 characters at most, each with the DirectInput code of its key.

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

The keys are by their place on the keyboard: `a` is the key that a QWERTY keyboard has A on.

### `default.kbd`

When it starts, the game clears its keys and runs `exec default.kbd`, and nothing else
(1.5C `00551210`). Nothing else binds a key then.

The game writes the file itself, with the options (1.5C `00437c00`, Steam `004443d0`): a
header of comments, then a `bind` line for each key that has a command. It leaves out the
keys of `fly`, `debug`, `genenc` and `mon_freeze` in both releases, and those of
`remote_off`, `remote_cyc`, `mon_passive`, `weather` and `+d_modelmip` besides in 1.5C. The
Collector's Edition adds two lines, `mouse_X_axis "LOOK"` and `mouse_Y_axis "LOOK"`, for two
commands that do nothing.

The keyboard screen (1.5C `004361c0`) shows the 30 commands of a table (1.5C `00602558`,
Steam `00752e50`). A record of it is 72 bytes:

| Offset | Type | Meaning |
|---|---|---|
| 0 | u32 | Number of the record |
| 4 | u32 | Label: string 4200 + this of [`D6STRING.DAT`](text-and-scripts.md#string-table) |
| 8 | char[32] | The command, in double quotes |
| 40 | char[16] × 2 | The names of two keys, the second often empty |

The two keys are the ones the game ships with, and the screen binds them anew when asked to
(1.5C `00435330`). When the screen saves, it clears every key and binds what it shows (1.5C
`00435280`). So a key that a line added to the file bound to any other command is lost
then.

### The other scripts

Both installs have an `autoexec.kbd`, which runs `cheats.kbd`, and a `CHEATS.KBD` that binds
four keys to `debug`, `genenc`, `mon_freeze` and `fly`. Neither executable has the name
`autoexec` in it, and each runs `default.kbd` alone. The two files are read by nothing, and
the four commands [do nothing](#commands).

### Commands

A command is a name of 31 characters at most and two routines, one for the key going down
and one for its going up (1.5C `00602ff8`, 65 commands; Steam `007537e0`, 46). The label is
the one on the keyboard screen, and the keys are those of that screen's table.

The Collector's Edition kept the names of commands and gave them other work. `run_toggle`
uses what is ahead, and `+cam_swingleft` brings the camera nearer.

**Collector's Edition**

| Command | Label | Keys | Does |
|---|---|---|---|
| `+forward` | FORWARD | W, Up | Goes forward, and [runs](../systems/player-movement.md#the-commands) (`004152f0`) |
| `+back` | BACKSTEP | S, Down | Goes back |
| `+moveleft`, `+moveright` | STRAFE LEFT, RIGHT | A, Left; D, Right | Goes sideways |
| `+lookleft`, `+lookright` | LOOK LEFT, RIGHT | Numpad 4; Numpad 6 | Turns the player |
| `+lookup`, `+lookdown` | LOOK UP, DOWN | Page Up; Page Down | Changes its pitch |
| `jump` | JUMP | Space, Numpad 0 | |
| `+actionbutton` | ACTION BUTTON | Numpad 1 | [Swings at what is ahead](../systems/combat/swings.md#from-the-swing-to-the-hit) (`00443af0`). The left button of the mouse does the same |
| `+blockbutton` | BLOCK BUTTON | Numpad 3 | The right button of the mouse does the same |
| `run_toggle` | GET-ACTIVATE-TALK | Left and right Shift | Uses what is ahead (`00415810`, answered by `00443640`) |
| `realtime_turnbase` | EQUIP & INVENTORY | E | |
| `group_party` | CHARACTER STATS | C | |
| `cam_swinglock` | QUEST LOG | L | |
| `attack_mode` | QUICK WEAPON | Q | Changes between the [melee and the ranged weapon](../systems/inventory.md#the-melee-and-the-ranged-weapon) (`00415850`, `00419060`) |
| `split_party` | FAST MAGIC MENU | F | |
| `pc_kill` | REVIVE | R | |
| `hotkey_talk` | CHAT (MULTIPLAYER) | Return | |
| `quit_game` | OPTIONS MENU | Escape | |
| `devstats` | HELP DISPLAY | ? | |
| `mouse_menu` | AUTOMAP TOGGLE | M | |
| `cam_toggle` | MOUSE MENU | V | |
| `+safemode_override` | CAMERA CONTROL | Left and right Control | While held, the mouse [swings the camera](../systems/camera.md#following-the-player) |
| `+cam_swingleft`, `+cam_swingright` | ZOOM IN, OUT | Delete; End | Camera nearer, farther |
| `centerview` | CENTER VIEW | The key left of 1 | |
| `cam_move` | Y-AXIS LOCK | Z | Turns the lock of option 8 on or off, and says so (`00415910`) |
| `+viewdistin`, `+viewdistout` | VIEW DISTANCE IN, OUT | Numpad −; Numpad + | Doubles, or halves, the scale of the automap, between 0.5 and 4 (`0049ca10`) |
| `+cam_zoomin`, `+cam_zoomout` | | | Lowers, or raises, a height of the follow camera by 128, between 0 and 16,384 (`00661078`) |
| `movearrows_on`, `pc_aimode`, `option_menu`, `save_menu` | | | Not read |
| `mouse_X_axis`, `mouse_Y_axis`, `pause`, `viewres`, `fly`, `remote_cyc`, `remote_off`, `mon_passive`, `weather`, `debug`, `genenc`, `mon_freeze`, `+X_axis_toggle`, `+Y_axis_toggle`, `wizardeye`, `hotkey_fight`, `hotkey_spell`, `hotkey_use`, `hotkey_give`, `hotkey_drag`, `hotkey_thief`, `hotkey_sneak`, `+d_modelmip`, `+run`, `cam_style` | | | Nothing: all have one empty routine (`004ad530`) |

**Steam release**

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
| `run_lock` | RUNLOCK TOGGLE | Caps Lock | Holds forward for the player (`0041b060`) |
| `object_action` | GET-ACTIVATE-TALK | E | Uses what is ahead |
| `target_cycle` | TARGET ENEMY CYCLE | Tab | Makes the next foe [the target](../systems/ui/hud.md#who-is-the-target) (`0044b340`) |
| `pc_revive` | REVIVE | R | |
| `equip_page` | CHARACTER STATS & EQUIPMENT | C | |
| `magic_display` | SPELLBOOK | B | |
| `pcstat_page` | CHARACTER CLASS & SKILLS | V | |
| `quest_log` | QUEST LOG | L | |
| `automap_display` | AUTOMAP ON/OFF | M | |
| `game_menu` | SAVEGAME & QUIT MENU | Escape | |
| `mouse_menu` | INVENTORY TOGGLE | I | |
| `chat_mode` | CHAT (MULTIPLAYER) | Return | |
| `swap_weapon` | SWAP MELEE/RANGE WEAPON | Q | The same (`00453d80`) |
| `centerview` | CENTER VIEW | The key left of 1, Numpad 5 | |
| `+map_zoomin`, `+map_zoomout` | MAP ZOOM IN, OUT | Numpad −; Numpad + | |
| `+cam_zoomin`, `+cam_zoomout` | ZOOM IN, OUT | Delete; End | Ask for the follow camera nearer or farther (`004b4960`) |
| `+cam_viewdistin`, `+cam_viewdistout` | VIEW DISTANCE IN, OUT | Numpad /; Numpad * | Each press takes 8 tiles off [the view distance](#the-view-distance-of-the-steam-release) or adds 8 (`004b4aa0`) |
| `+vanity_camera`, `camera_lock`, `help_page`, `fly`, `debug`, `genenc`, `mon_freeze`, `+run`, `sneak_mode`, `pause_game` | | | Nothing: all have one empty routine (`004abee0`) |

### The view distance of the Steam release

The Steam release counts its view distance in tiles of 1,024 units (`00756660`). Its loader
sets the number with every segment: 104 on the terrain, 64 for most segments, 48 and 52.
The two keys change it by 8 a press, between 48 and 104, and a number above 104 becomes 104
at a press of "out" (`004b4aa0`). The frame routine (`00453d80`) compares the number with
the one it saw last, and on a change sets the far plane to it and [the fog
again](tables/segment-table.md#open-points). The number is not saved and has nothing to do with
option 18. The Collector's Edition has no such keys.

The same routine has modes that tune the fog, the brightness, the sky and the field of view
with these keys. Its mode (`00786478`) is 3 in the file and nothing writes it, so none of
them runs.

## `SSPATH.DAT`

Lines of a name and a folder: `CD-ROM`, `NARRATOR`, `SPEECH`, `MUSIC` and `MOVIE`. The game
writes the file each time it starts, from values that are in its code (1.5C `004463b0`,
Steam `00458a30`), and never reads it. Its table of names has five more that it writes no
line for: `INSTALL`, `MODEL-MONSTER`, `MODEL-PROP`, `MODEL-ITEM` and `MODEL-REFPAL`.

## `language.txt`

Only the Steam release has it. The first letter of the file sets the language (`00584d20`):
E, F, G, I, R or S. The language decides the letter that the names of its
[data files](README.md) begin with.

## What the code here does

`odl::formats::GameOptions` reads either options file and tells them apart by their size.
`odl::formats::KeyScript` reads a console script: the keys it leaves bound, the files it
runs, and its other lines. `odl::formats::key_code` gives the code of a key's name.

```sh
dltool config gameopt.dat
dltool config default.kbd
```

The first prints the options as JSON, the second a line for each key with its command.

The engine keeps its own settings in one file, `settings.json`, in the per-user data folder that
SDL gives for `open-dlords` (`~/.local/share/open-dlords` on Linux), beside the folders `imported`
and `saves`. `odl::data::Settings` reads and writes it:

```json
{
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
    "damage_stops_healing": false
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

- `options` has the options of both tables above, under the names given there. The size of
  the screen is always a width and a height. The engine does not use that one: it is the
  resolution that the original was played at.
- `display` has how the game is shown: the size of its window, or with `fullscreen` the display
  mode, of which the closest one that the display has is taken. A size of 0 or one that is too
  large to draw is an error.
- `fixes` has what the player has put right of the original, each by itself and each off until it
  is set to `true`. `run_diagonally` has forward and a sideways key together run at 45 degrees
  with the body turned that way, [as the Steam release
  does](../systems/player-movement.md#what-the-code-here-does); stepping aside and going back stay
  as the Collector's Edition has them. `tilt_under_water` has the body lean to where the player
  looks also while it hovers and fights under water, where both releases do so only while it swims
  forward. `orbit_camera` and `stiff_camera` change [how the camera is
  handled](../systems/camera.md#the-two-settings): the first has the mouse turn it round a player
  who stands still, the second has it follow without easing. `damage_stops_healing` has drowning,
  burning, bleeding and any other damage but poison stop [the natural healing of the Steam
  release](../systems/statuses.md#healing-by-itself) for 5 seconds, as an attack does. A file that was written before a fix
  was there has no line for it until the window of the settings writes one.
- `rules` has the version whose rules the player asks for, `collectors` or `steam`, for each of the
  groups `movement`, `encounters`, `locks` and `loot`: [the rules of either
  version](../systems/rulesets.md). A group that is left out goes by the version in play. A group or
  a version that the engine does not have is an error.
- `ui` has the skins that the player asks for the [parts of the UI](../systems/ui/README.md): `skin`
  for all of them, and under `parts` one for a role by itself. A skin is `plain`,
  `collectors`, `steam` or `custom`, the last for a part of this engine's own. The roles are
  `vitals`, `notices`, `overhead_texts`, `conversation`, `loot`, `new_character`, `saved_games`,
  `quests`, `inventory`, `spells`, `character`, `breath`, `lock`, `compass` and `message_box`.
  Without `skin` the parts have the skin of the version in play. A skin that has no part
  for a role, or none that can show the game in play, gives way to
  [the next one](../systems/ui/README.md#which-part-shows-a-role). A skin or a role that the engine
  does not have is an error.
- `keys` lists the keys of each action. A key is named as SDL names its place on the
  keyboard: `W`, `Left Shift`, `Keypad 4`, `PageUp`.
- What the file leaves out keeps the value the Collector's Edition ships with. An action
  that the engine does not have is an error, and so is a key that SDL has no name for.

The actions are `forward`, `back`, `left`, `right`, `turn_left`, `turn_right`, `look_up`,
`look_down`, `jump`, `attack`, `block`, `use`, `camera`, `camera_nearer`, `camera_farther`,
`menu`, `swap_weapon`, `cycle_target`, `cast`, `quick_save`, `quick_load`, and `quick_slot_1` to
`quick_slot_24`. `attack` is the action button and `block` the block button. The game has no command for
`cast`, `quick_save` and `quick_load`, which are R, Insert and Home unless the file says otherwise, nor
for the [quick slots](../systems/ui/quick-slots.md), whose keys are fixed in both versions: 1 to 9, 0, -
and =, then F1 to F12. The Collector's Edition has the first 8 slots, and no command for `cycle_target`,
which is Tab and does nothing in its games. A key of one of these that has another action as well does
that one.

A file that names no quick slot is from before they were there, when F5 and F9 were the keys of
`quick_save` and `quick_load`. Where it still has exactly these two, they count as left out and give way
to Insert and Home. Any other keys stay as they are written.

The game program writes the file when there is none (`odl::importer::settings_in`): the
options of `gameopt.dat` or `config.dat`, and for each action the keys that `default.kbd`
binds to the command of that release. After that the file is the player's. Pause opens a plain
[window of the settings](../playing.md#the-windows) in the game, which changes
`display`, `fixes`, `rules`, `ui` and, among the `options`, `compass` and the five volumes at once, and
writes those to the file. The rest of what the engine reads from the file is kept as it is there.
A `settings.json` in the folder `imported` is moved to its place when there is none there yet.
`--import-dir` does not change where the file is. Not taken over:

- an action that `default.kbd` gives no key keeps the engine's;
- the Steam release has no command for `camera`, which keeps Control, and none that holds
  the guard up, so `block` keeps Numpad 3;
- the buttons of the mouse.

The [game program](../playing.md) takes its keys and its
fixes, its rules, its display and its skins from the file. Of the options it takes `compass`, the five
volumes, and `random_encounters` and `monster_difficulty` when it starts. It does nothing with the others
yet.

## Open points

- The routines behind the commands that open a screen were not read, nor the Steam
  release's `+map_zoomin` and `+map_zoomout` (`00477870`, `004778d0`).
- What three flags of the Steam release's mouse routine are for: a left press let go within
  150 ms (`007dac50`), a second press within 200 ms (`008b8604`), and one that a count up or
  down clears (`007dab24`).
- The engine does nothing with most of the options, and has no screen to change them or the keys.
