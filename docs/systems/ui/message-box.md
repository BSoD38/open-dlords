# The message box

This page is about how each version asks the player a question or reports an error. The main menu and the menu in play
are on [a page of their own](menus.md), which also explains the coordinates used here.

Part of [the UI](README.md), which lists the other pages on the subject.

## The boxes of the Collector's Edition

| Routine | What it is | Buttons | Answers to |
|---|---|---|---|
| `0049eed0` | A message, of three lines at most | OK, twice | A left click on either |
| `0049f2d0` | A question, of two lines at most | YES at the left, NO at the right | A left click |
| `004db680` | [The naming box](menus.md#the-naming-box) of the menu in play | None | Enter, Escape, typing |
| `0049e8d0` | A box to type in, with OK and NO | | Never opened: its one caller, `0052ba90`, runs only in the mode of `0052ccc0`, and nothing asks for that mode |
| `0049f5c0`, `0049f780` | A strip across the top, 28 high, for errors of the program | None | Enter. The strip is not meant for the player |

### Layout of the boxes

The box is at X = W/2 − 166 (234), Y = H − 205 (395). A `~` in the text starts a new line. Each word gets a capital,
except a word after two characters that are not letters, such as a colon and a space (`0048a690`).

| What | Art or font | Where, from X, Y |
|---|---|---|
| The box | `interface/msgreq00.bmp`, 320 × 155, green shows nothing | 0, 0 |
| YES, or OK | `interface/msgbuttyes.bmp`, `msgbuttok.bmp`, 35 × 35, green shows nothing | 37, 56 |
| NO, or OK again | `interface/msgbuttno.bmp`, `msgbuttok.bmp`, 35 × 35 | 262, 56 |
| A message of one or two lines | Font slot 13 | Centred on 166, at 22 and 32 |
| A message of three lines | The same | Centred on 166, at 14, 24 and 44 |
| A question | Font slot 13 | Centred on 166, at 18 and 37 |

- The words on the buttons are part of the bitmaps, so strings 5142 to 5144 are not used.
- The table of the buttons at `0311d780` has a second bitmap of each button for when it is down, and it is the same
  bitmap. So a button does not change when it is pressed.
- A message plays sound 25 as it opens, and a question opens silently. A press on a button plays sound 24, and the box
  closes 500 ms later. More presses do nothing meanwhile.
- No key answers the box, neither Enter nor Escape, and a press beside the buttons does nothing. The loop of the box
  takes only the mouse (1.5C `0049d6a0`, steam `004b5b00`, `004b5fb0`).
- The pointer is the arrow (1.5C `0049def0`, steam `004b64a0`). The box does not move the pointer.
- Steam has the same box with the same art, and opens it for its errors (steam `004b76e0`, `004b7200`).

### All messages and questions

| Text | String | Buttons | When, 1.5C | When, Steam | After the answer |
|---|---|---|---|---|---|
| Device error of the sound | 3011 | OK | `0044722d` | `004593d2` | The program ends |
| Insert the CD | 3024 | YES, NO | `00447293` | `00459423` | YES looks for the CD again, NO ends the program |
| The file cannot be written | 3003 | OK | `005164b0`, `00516e39`, `005181a7` | `0053a4f2`, `0053c035`, `0053c5cd` | Goes on without having saved |
| The file cannot be opened | 3001 | OK | `005169dc`, `00517862` | `00539fb5`, `0053cf3a` | Goes on without having loaded |
| The version of the saved game is another | 3002 | OK | `00516a1b`, `005178a2` | `0053a3c7`, `0053d947` | The same |
| Overwrite the game? | 3008 | YES, NO | `0052c665`, in code that nothing reaches | Never | |

These texts are in the file, but neither version uses them: 3010 and 3018, which ask before deleting, 3017, which asks
before leaving without saving, and 3020, which says that the game is paused.

## The question box of Steam

The question box is drawn by `00507c70`, whose one caller is the menu (`0050bb2b`). The texture is
`interface_DL2012/PopUp_DL2012_GUI_V01_RM.bmp`, 768 × 512 with an alpha channel (texture 13).

| What | Record or font | In the texture | Where |
|---|---|---|---|
| The box | 62 | 572 × 242 at 0, 0 | 354, 651 |
| The question | Font 33, white | | Centred on 640, line 726 |
| YES (5144) | 64 | 144 × 52 at 17, 259 | 419, 787 |
| NO (5142) | 63 | 144 × 52 at 17, 259 | 717, 787 |
| The button under the pointer | 65 | 144 × 52 at 17, 324 | In place of its own |
| The word of a button | Font 31, and 32 while the pointer is over it, white | | Centred on the button, line 811 |

- The position of the box comes from `00507f50`, which puts it in the middle, and the menu moves it down by 260.
- The box can have only an OK button (5143), at the place of NO. Nothing asks for that.
- **Answers:** a left click on a button, and the command `game_menu` (Escape), which is NO. No other key does anything:
  not Enter, Space, Y or N. The box closes at once.
- Nothing of the menu under the box reacts while the box is open.

### Every use of it

| Text | String | Asked by | YES |
|---|---|---|---|
| Delete this game? | 5279 | A right click on a saved game | Deletes the file and reads the list again. The menu stays |
| Overwrite this game? | 5280 | Save Game while a row is chosen | Deletes that file, writes a new one under a new number, gives [the notice](menus.md#notices-of-saving), and closes the menu |
| Quit this game? | 5281 | Load Game in play | Leaves the game that is played, without saving it, for the load screen |
| Quit the game? | 5282 | Quit Game | Closes the menu, [saves by itself](menus.md#when-steam-saves-by-itself), and goes to the main menu |

NO closes the box, and the menu stays.

**The old file is deleted before the new one is written**, so if the game cannot be written, the saved game is lost
(`0050b8a0`).

Strings 5284 and 5285, about giving up a quest, and 5287, about dropping an item, are not used. No instruction of the
program names them. Four places read strings of this kind by a number that is worked out (`0042d7eb`, `0042ed91`,
`0044d7a8`, `00507ea1`), but they read other strings.

### Other boxes with the same piece

These boxes are not part of this page: the key that is being set (`004424f0`), the progress of loading (`004f4540`), the
network game (`004ca3e0`, `004da0f0`), and the name of a hero (`004f62f0`). The [naming of a saved
game](menus.md#naming-a-saved-game-in-steam-the-tag) is described elsewhere.

## What pauses while a box or page is open

This applies to a game for one player. In a network game everything goes on.

| Open | Collector's Edition | Steam version |
|---|---|---|
| Any page, the menu, the naming box | The creatures and the random encounters | The same, where Steam has a page: the menu, the moon bridge, the naming box |
| The lock screen | The creatures | The creatures |
| A conversation, or a message of an NPC outside of one | The creatures. [Their time](../random-encounters.md#what-this-engine-does) holds the encounters back | A conversation is no page here: [the creatures stand](../creature-behaviour.md#which-creatures-are-active) only because of the talk |
| The windows and the bags of Steam, a body that is searched | | Nothing |
| A box with YES, NO or OK of the Collector's Edition | Everything: the box has a loop of its own | The same box, with the same effect |
| The question box of Steam | | The same as for the menu that the box lies over |

- **The creatures.** Each frame of a page sets a number to 2 (1.5C `004dbb40`, steam `005092a0`; the number is at
  `00777e50`, `008b8540`). While it is set, the routine of a creature returns half way (1.5C `00497f80` at `00498852`;
  steam `004b1470` at `004b1ef3`).
- **The random encounters.** The routines that open a page set another number (1.5C `004ecf40` and, for the camp,
  `004e8bd0`; steam `0050cf00`; the number is at `006b0184`, `007f0ecc`). While it is set, the encounter routine does
  nothing and counts none of its times (`004653f0`, `0047b810`). The lock screen (1.5C `0043f9c0`, steam `004530d0`) and
  the conversation of the Collector's Edition (`0043e300`) have the frames of a page, but these routines do not open
  them. So encounters start behind a lock screen, unless the pack is open over it.
- **Everything else goes on**, because a page runs the same frame as play (1.5C `00442a80`, steam `0044b830`): the
  player with its statuses, its poison and its healing, missiles, spells, streams, scripts of NPCs, areas, events,
  spawners, doors, effects, things on the ground and the hour. Behind a page of the Collector's Edition the player
  stands still, because the keys that walk work the page (`0041531d`). The frame of a page of Steam reads these keys as
  play does (`0044ab40`), so the player can walk there: *inferred from the code*.

### What creatures still do while paused

| Goes on | Stands still |
|---|---|
| A hit that is under way lands. A missile, a spell or a hand that steals does what it was about to do: these are [delayed actions](../effects/launching.md#delayed-actions) (1.5C `0044ae80`, steam `0045d0a0`) | Noticing anybody, and beginning an attack, a shot or a cast |
| Its animation. So a creature that was walking should walk on the spot: *inferred* | Walking, turning, leaping, falling, being thrown back |
| The time in which its combo can go on, the time until its next step aside, and its raised guard, which comes down (1.5C `00424c50`) | The wait after an attack, and a stagger (1.5C `0319fddc`, `0319fde0`) |
| Its statuses (1.5C `00452210`, steam `00466e10`), and its fire or wound with the damage (`0041a810`, `004299b0`) | Holds and conditions (1.5C `00496db0`, steam `004ac850`), and poison (`00497090`, `004acb80`) |
| A creature under the ground wakes when the player comes near (`0048ee50`), has the player as its target and rises | The second that it then waits |
| Its magic comes back. It runs off or flees for no longer than it would, and a creature that runs off vanishes once it is far | |
| A summoned creature leaves when its time is over. A creature that has died disappears | |

In a conversation of the Collector's Edition, the NPC that speaks gets past that return of the creature routine, and so
does any NPC whose script has [`bflag`](../npc-scripts.md) 1 set. Only the NPCs with `bflag` 1 then go about
(`00497230`).

### Pausing in this engine

Behind a page the whole world stops, unlike in the game, where a creature that was running runs on the spot.

- While `Play::set_behind_page` says so, no time passes in the world: creatures, their animations, missiles, spells,
  statuses, scripts, events, effects and the sky all stand still. What the player does on the page still counts: gear
  changes at once, and a potion heals at once. What takes time starts once the page has closed, such as a cast, or the
  wait before the next potion.
- At a lock and in a conversation of the Collector's Edition time passes, because the player works at the prop and the
  scripts run. There `Simulation::hold_creatures` holds the creatures as above, except that one that was walking or
  running stands. So do the creatures that wait for a conversation of Steam to end.
- At [a Moon Bridge](../moon-bridge.md#what-this-engine-does) time passes too, as behind the page of the game. The
  creatures are held and the random encounters are paused.
- The game program tells `Play` this by `OpenWindows::has_page`. In a game of the Collector's Edition each of these
  windows counts, whatever its skin: the quests, the pack, the spells, the character. Steam's panel for a new quest and
  the text of an item does not count, because the player walks on behind it. In a game of Steam none of these does. In
  both versions the menus, the list of saved games and the new character count, and so does a message box.
- While `Ui::is_play_stopped` says so, the game program does not move the play on at all, nor its clock. That is the case at
  any message box except a question of Steam, in [the main menu](main-menu.md#what-this-engine-does) and the screens
  that lead back to it, and on [the screen of Steam that loads a game](menus.md#the-menu-in-play-here).
- The settings window that Pause opens stops nothing, as the keys stay with the player.

## What this engine does with a box

`Ui::ask` opens the box of the version with a text, and with YES and NO or with OK alone. The caller can give a function
that gets the answer once the box has closed. `OpenWindows` keeps the box, and a second box waits until the first has
closed.

| | A message, and a question of the Collector's Edition | A question of Steam |
|---|---|---|
| Play | [Stops](#pausing-in-this-engine) | [Stops, as behind a page](#pausing-in-this-engine) |
| Answers | A left press on a button | The same, and Escape for NO |
| Closes | 0.5 seconds after the press | At once |
| Sounds | 25 as a message opens, 24 at the press | None |

- While a box is open it has the mouse and the keys. The plain windows are hidden until it closes, as they would be
  drawn over the box, and Pause still opens the settings.
- The plain part is a window in the middle of the screen with the same buttons, and closes at once.

The game program reports these failures in a box, and goes on as it was:

| What failed | Text |
|---|---|
| A saved game is of another version of the engine, or of the other version of the game | String 3002 |
| A saved game cannot be read, is damaged, or its level cannot be loaded | String 3001, with the name of the file |
| A saved game cannot be written | String 3003, with the name of the file |
| The player is dead | "A dead player cannot save the game", in English: the game has no text for it |
| The level belongs to no segment, as a level that `--level` names may | "The game cannot be saved in this level", in English for the same reason |

The details of what went wrong are printed to the terminal, and so is everything that fails before the window is open.
When a saved game cannot be loaded, the window in which the player chose it stays open.

### The box of the Collector's Edition here

`ui::MessageBox` (`engine/ui/message_box.h`) draws the box of the Collector's Edition, either one that says something,
with OK (1.5C `0049eed0`), or one that asks something, with YES and NO (1.5C `0049f2d0`). See [who opens the box, and
what closes it](#what-this-engine-does-with-a-box). The layout is 600 high. The left edge of the box is 166 left of
the middle of the screen, and its top is at 395. The 320 × 155 of the box and the 35 × 35 of each button are
`interface/msgreq00.bmp`, `msgbuttyes.bmp`, `msgbuttno.bmp` and `msgbuttok.bmp`, where pure green shows nothing.

| What | From the top left corner of the box |
|---|---|
| YES, or OK | 37, 56 |
| NO, or OK a second time | 262, 56 |
| The lines of a question, two at most | 18 and 37 down, in the middle of the screen |
| One or two lines of any other message | 22 and 32 down, in the middle |
| Three lines of it | 14, 24 and 44 down, in the middle |

The text is in the bitmap font of slot 13. A `~` in it starts a new line, and the last line keeps any `~` that is left
over. Each word gets a capital, except a word after two characters that are not letters, such as a colon and a space
(1.5C `0048a690`). The other letters of the word keep their case. The game takes a letter with an accent for the end of
a word, which gives a capital to the letter after it. In this engine such a letter is part of the word.

`MessageBox::pressed` says what a press at a point of the screen answers: YES and both OK buttons answer `Yes`, NO
answers `No`, and any other point answers nothing. A button looks the same while it is pressed, as in the game.

### The box of Steam here

`ui::SteamMessageBox` (`engine/ui/steam_message_box.h`) draws [the question box of Steam](#the-question-box-of-steam)
(steam `00507c70`) from the same `Message` as `ui::MessageBox`, and gives the same `Answer`. [The
menu](menus.md#the-menu-in-play-here) asks its questions with it. The pieces of the box are in
`interface_DL2012/PopUp_DL2012_GUI_V01_RM.bmp`, and their positions are in [the
layout](drawing.md#size-on-the-screen), in the middle area of a wide screen.

| What | Atlas font | Where |
|---|---|---|
| The box, 572 × 242 | | 354, 651 |
| The text | 33 | Centred on 640, on the line at 726 |
| YES, 144 × 52, with its word | 31 | 419, 787, the word on the line at 811 |
| NO, or OK alone, with its word | 31 | 717, 787, the same |

The button under the pointer has another piece, and its word is in atlas font 32. `SteamMessageBox::pressed` says which
button that is, and what a press answers: OK answers `Yes`. The text keeps its case and has one line. The errors of
Steam have two lines, so they are shown in [the box of the Collector's
Edition](#the-box-of-the-collectors-edition-here).
