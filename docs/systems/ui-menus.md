# The message box, the menu in play, and saving and loading

What the two versions show when they ask or tell the player something, when the player leaves
the game for a moment, and when a game is saved or loaded: where every piece and text goes, and
what a click or a key does. How a part of the UI is built is in [ui.md](ui.md), and what the
files hold is in [saved-games.md](../formats/saved-games.md). Everything here was read from the
executables, and nothing was compared with the running games.

| | Collector's Edition | Steam version |
|---|---|---|
| A question | [A box at the bottom](#the-boxes-of-the-collectors-edition) with YES and NO. Asked once: for the CD | [A box in the lower half](#the-question-box-of-steam) with YES and NO. Asked four times, all in the menu |
| A message | The same box with OK, for errors alone | The box of the Collector's Edition, for errors alone |
| The menu in play | [Over the game](#the-menu-in-play-of-the-collectors-edition): save, resume, quit, and the ten slots | [Over the game](#the-menu-and-the-saved-games-of-steam): save, load, resume, quit, and the list of saved games |
| Loading | [A screen of its own](#the-load-screen-of-the-collectors-edition), from the main menu only | The same screen, from the main menu and from the menu in play |
| Saved games | 10 slots, `save/game00.sav` to `game09.sav` | As many files in `Save/` as the player makes |
| Name of a saved game | Typed by the player | Number, a tag that the player may type, day and hour, hero and level |
| A row shows | A picture, the name, the date | Name, day and hour, hero and level. The picture, the place and the party of one of them are above the list |
| Overwriting | At once | After a question |
| Deleting | Not possible | With a right click, after a question |
| Leaving for the main menu | At once, and nothing is saved | After a question, and with an [autosave](#when-steam-saves-by-itself) |

Positions of the Collector's Edition are in pixels of the screen: W and H are its width and
height, and a number in brackets is the place at 800 × 600. Those of Steam are in [the layout of
1,280 × 1,024](ui.md#how-large-it-is-on-the-screen). A text of the Collector's Edition is at its
top left corner, and one of Steam stands on the line that is given. "Centred on 615" gives the
middle of its width. A record is one of the table at `007883c8`. Numbers of texts are those of
`D6STRING.DAT`. The Collector's Edition asks for a colour with each text, which changes nothing:
[the fonts](../formats/fonts.md#the-colours-of-text) of all these slots have colours of their own.

## What stands still meanwhile

In a game alone. In a network game everything goes on.

| Open | Collector's Edition | Steam version |
|---|---|---|
| Any page, the menu, the naming box | The creatures and the random encounters | The same, where Steam has a page: the menu, the help, the moon bridge, the naming box |
| The lock screen | The creatures | The creatures |
| A conversation, or a message of an NPC outside of one | The creatures. [Their time](random-encounters.md#what-the-code-here-does) holds the encounters back | It is no page: [the creatures stand](creature-behaviour.md#who-does-anything) for the talk alone |
| The windows and the bags of Steam, a body that is searched | | Nothing |
| A box with YES, NO or OK of the Collector's Edition | Everything: it has a loop of its own | The same box, the same |
| The question box of Steam | | As the menu that it lies over |

- **The creatures.** Each frame of a page (1.5C `004dbb40`, steam `005092a0`) sets a number to 2
  (`00777e50`, `008b8540`), at which the routine of a creature returns half way (1.5C `00497f80` at
  `00498852`; steam `004b1470` at `004b1ef3`).
- **The random encounters.** The routines that open a page (1.5C `004ecf40` and, for the camp,
  `004e8bd0`; steam `0050cf00`) set another number (`006b0184`, `007f0ecc`), at which the encounter
  routine does nothing and counts none of its times (`004653f0`, `0047b810`). The lock screen (1.5C
  `0043f9c0`, steam `004530d0`) and the conversation of the Collector's Edition (`0043e300`) have the
  frames of a page and are not opened by these, so encounters start behind a lock screen, unless the
  pack is open over it.
- **All else goes on**, as a page runs the same frame as play (1.5C `00442a80`, steam `0044b830`): the
  player with its statuses, its poison and its healing, missiles, spells, streams, scripts of NPCs,
  areas, events, spawners, doors, effects, things on the ground and the hour. Behind a page of the
  Collector's Edition the player stands still, as the keys that walk work the page (`0041531d`). The
  frame of a page of Steam reads them as play does (`0044ab40`), so the player can walk there: *inferred
  from the code*.

### What a creature still does

| Goes on | Stands still |
|---|---|
| A hit that is under way lands. A missile, a spell or a hand that steals does what it was about to: they are [delayed actions](effect-launching.md#delayed-actions) (1.5C `0044ae80`, steam `0045d0a0`) | Noticing anybody, and beginning an attack, a shot or a cast |
| Its animation. So one that was walking should walk on the spot: *inferred* | Walking, turning, leaping, falling, being thrown back |
| The time in which its combo can go on, the time until its next step aside, and its raised guard, which comes down (1.5C `00424c50`) | The wait after an attack, and a stagger (1.5C `0319fddc`, `0319fde0`) |
| Its statuses (1.5C `00452210`, steam `00466e10`), and its fire or wound with the damage (`0041a810`, `004299b0`) | Holds and conditions (1.5C `00496db0`, steam `004ac850`), and poison (`00497090`, `004acb80`) |
| One under the ground wakes when the player comes near (`0048ee50`), has the player as its target and rises | The second that it then waits |
| Its magic comes back. It runs off or flees for no longer than it would, and one that runs off vanishes once it is far | |
| One that was summoned leaves when its time is over. One that has died disappears | |

In a conversation of the Collector's Edition the NPC that speaks gets past that return, and so does
any whose script has [`bflag`](npc-scripts.md) 1 set. Only the latter then go about (`00497230`).

### What the code here does

- `Simulation::hold_creatures` holds the creatures as above, and `Simulation::pause_encounters` the
  encounters. `Play` does the first at a lock and in a conversation of the Collector's Edition, and
  both while `Play::set_behind_a_page` says so.
- The game program says so by `OpenWindows::has_a_page`. In a game of the Collector's Edition each
  window counts, whatever its skin: the quests, the pack, the spells, the character. In a game of
  Steam none of these does. In both the saved games and the new character count, as they stand in for
  the menu, and so does a message box.
- While `Ui::stops_play` says so, the game program does not move the play on at all, nor its clock.
  That is at any message box but a question of Steam.
- The window of the settings that Pause opens holds nobody, as the keys stay with the player.

## The boxes of the Collector's Edition

| Routine | What it is | Buttons | Answers to |
|---|---|---|---|
| `0049eed0` | A message, of three lines at most | OK, twice | A left click on either |
| `0049f2d0` | A question, of two lines at most | YES at the left, NO at the right | A left click |
| `004db680` | [The naming box](#the-naming-box) of the menu in play | None | Enter, Escape, typing |
| `0049e8d0` | A box to type in, with OK and NO | | Never opened: its one caller, `0052ba90`, is behind the mode of `0052ccc0` that nothing asks for |
| `0049f5c0`, `0049f780` | A strip across the top, 28 high, for errors of the program | None | Enter. Not for the player |

### Where everything goes

The box is at X = W/2 − 166 (234), Y = H − 205 (395). A `~` in the text starts a new line.
Each word gets a capital (`0048a690`), but for a word after two characters that are no letters,
such as a colon and a space.

| What | Art or font | Where, from X, Y |
|---|---|---|
| The box | `interface/msgreq00.bmp`, 320 × 155, green shows nothing | 0, 0 |
| YES, or OK | `interface/msgbuttyes.bmp`, `msgbuttok.bmp`, 35 × 35, green shows nothing | 37, 56 |
| NO, or OK again | `interface/msgbuttno.bmp`, `msgbuttok.bmp`, 35 × 35 | 262, 56 |
| A message of one or two lines | Font slot 13 | Centred on 166, at 22 and 32 |
| A message of three lines | The same | Centred on 166, at 14, 24 and 44 |
| A question | Font slot 13 | Centred on 166, at 18 and 37 |

- The words are in the bitmaps: strings 5142 to 5144 are not used.
- The table of the buttons at `0311d780` has a second bitmap of each for a button that is down,
  and it is the same bitmap. So a button does not change.
- A message plays sound 25 as it opens, and a question is silent. A press on a button plays sound 24,
  and the box closes 500 ms later. More presses do nothing meanwhile.
- No key answers, neither Enter nor Escape, and a press beside the buttons does nothing. The loop of
  the box takes only the mouse (1.5C `0049d6a0`, steam `004b5b00`, `004b5fb0`).
- The pointer is the arrow (1.5C `0049def0`, steam `004b64a0`). The box does not move it.
- Steam has the same box with the same art (steam `004b76e0`, `004b7200`) and opens it for its
  errors.

### Every use

| Text | String | Buttons | When, 1.5C | When, Steam | After the answer |
|---|---|---|---|---|---|
| Device error of the sound | 3011 | OK | `0044722d` | `004593d2` | The program ends |
| Insert the CD | 3024 | YES, NO | `00447293` | `00459423` | YES looks for the CD again, NO ends the program |
| The file cannot be written | 3003 | OK | `005164b0`, `00516e39`, `005181a7` | `0053a4f2`, `0053c035`, `0053c5cd` | Goes on without having saved |
| The file cannot be opened | 3001 | OK | `005169dc`, `00517862` | `00539fb5`, `0053cf3a` | Goes on without having loaded |
| The version of the saved game is another | 3002 | OK | `00516a1b`, `005178a2` | `0053a3c7`, `0053d947` | The same |
| Overwrite the game? | 3008 | YES, NO | `0052c665`, in code that nothing reaches | Never | |

Texts that are in the file and that neither version uses: 3010 and 3018, which ask before
deleting, 3017, which asks before leaving without saving, and 3020, that the game is paused.

### What the code here does with a box

`Ui::ask` opens the box of the version with a text, and with YES and NO or with OK alone. Who asks
can give a function that gets the answer once the box has closed. `OpenWindows` keeps the box, and a
second one waits until the first has closed.

| | A message, and a question of the Collector's Edition | A question of Steam |
|---|---|---|
| Play | [Stops](#what-stands-still-meanwhile) | Goes on, but for the creatures and the encounters |
| Answers | A left press on a button | The same, and Escape for NO |
| Closes | 0.5 seconds after the press | At once |
| Sounds | 25 as a message opens, 24 at the press | None |

- While a box is open it has the mouse and the keys. The plain windows are hidden until it closes,
  as they would be drawn over it, and Pause still opens the settings.
- The plain part is a window in the middle of the screen with the same buttons, and closes at once.

The game program tells of these, and goes on as it was:

| What failed | Text |
|---|---|
| A saved game is of another version of the engine, or of the other version of the game | String 3002 |
| A saved game cannot be read, is damaged, or its level cannot be loaded | String 3001, with the name of the file |
| A saved game cannot be written | String 3003, with the name of the file |
| The player is dead | "A dead player cannot save the game", in English: the game has no text for it |
| The level belongs to no segment, as one that `--level` names may | "The game cannot be saved in this level", the same |

What exactly was wrong goes to the terminal, and so does all that fails before the window is open.
A saved game that cannot be loaded leaves the window open in which the player chose it.

### The naming box

`004db680`, called by `004e8fb0`. The game goes on behind it, [but for the
creatures](#what-stands-still-meanwhile).

| What | Art or font | Where, at 800 × 600 |
|---|---|---|
| The box, in the middle of the screen: W/2 − 166, H/2 − 77 | `interface/msgreq00.bmp` | 234, 223 |
| The title, 3009 | Font slot 13 | Centred on 400, at 242 |
| What is typed, and a cursor that comes and goes every 200 ms | Font slot 13 | Centred on 400, at 324 |

- At most 28 characters, and 140 pixels wide in font slot 13.
- Backspace takes the last character away, and Clear, which is 5 on the number pad without Num Lock,
  all of them. Enter ends with the text, and Escape without.
- It begins with the name that the slot has. Enter with nothing typed keeps that name.

## The question box of Steam

`00507c70`, whose one caller is the menu (`0050bb2b`). The texture is
`interface_DL2012/PopUp_DL2012_GUI_V01_RM.bmp`, 768 × 512 with an alpha channel (texture 13).

| What | Record or font | In the texture | Where |
|---|---|---|---|
| The box | 62 | 572 × 242 at 0, 0 | 354, 651 |
| The question | Font 33, white | | Centred on 640, line 726 |
| YES (5144) | 64 | 144 × 52 at 17, 259 | 419, 787 |
| NO (5142) | 63 | 144 × 52 at 17, 259 | 717, 787 |
| The button under the pointer | 65 | 144 × 52 at 17, 324 | In place of its own |
| The word of a button | Font 31, and 32 while the pointer is over it, white | | Centred on the button, line 811 |

- The place comes from `00507f50`, which puts it in the middle, and the menu moves it down by 260.
- It can have OK (5143) alone, at the place of NO. Nothing asks for that.
- **Answers:** a left click on a button, and the command `game_menu` (Escape), which is NO. No
  other key does anything: not Enter, Space, Y or N. It closes at once.
- Nothing of the menu under it answers meanwhile.

### Every use of it

| Text | String | Asked by | YES |
|---|---|---|---|
| Delete this game? | 5279 | A right click on a saved game | Deletes the file and reads the list again. The menu stays |
| Overwrite this game? | 5280 | Save Game while a row is chosen | Deletes that file, writes a new one under a new number, gives [the notice](#notices-of-saving), and closes the menu |
| Quit this game? | 5281 | Load Game in play | Leaves the game that is played, without saving it, for the load screen |
| Quit the game? | 5282 | Quit Game | Closes the menu, [saves by itself](#when-steam-saves-by-itself), and goes to the main menu |

NO closes the box, and the menu stays.

**The old file goes before the new one is written**, so a game that cannot be written is lost
(`0050b8a0`).

Strings 5284 and 5285, about giving up a quest, and 5287, about dropping an item, are not
used. No instruction of the program names them, and the four places that read these strings by a
number that is worked out (`0042d7eb`, `0042ed91`, `0044d7a8`, `00507ea1`) are for other ones.

### Other boxes with the same piece

They are not part of this page: the key that is being set (`004424f0`), the progress of loading
(`004f4540`), the network game (`004ca3e0`, `004da0f0`), and the name of a hero (`004f62f0`).
The [naming of a saved game](#the-tag) is.

## The menu in play of the Collector's Edition

`004e9590`, page 19 of `004ecf40`. It lies over the running game and has no backdrop.

### Opening and closing it

| | |
|---|---|
| Opens | The command `quit_game`, Escape unless the player has set another key (`00415860`, read in `00443e00` at `00444281`). It has no condition of its own |
| Closes | Escape, the same command, RESUME PLAY, SAVE GAME once it has saved or was given up, QUIT PLAYING |
| Blocked meanwhile | All other pages and commands: the menu runs in a loop of its own. The keys that walk too, as behind [any page](#what-stands-still-meanwhile) |
| A conversation, the lock screen, another page | The menu cannot open. Each empties the commands when it opens and when it closes (`004dbaa0`, `00415060`), so the Escape that closes one does not open the menu |

On opening, and before it draws anything of its own, it makes the picture for a new saved game: 64 × 64
pixels of the screen, picked without smoothing (`0052cb10`).

### Where everything goes

| What | Art or font | Where |
|---|---|---|
| SAVE GAME (4057) | `savegfx/sr_save.bmp`, 93 × 23, green shows nothing | W/2 − 43, H/2 + 2 (357, 302) |
| RESUME PLAY (4056) | `savegfx/sr_resume.bmp`, 93 × 23 | (357, 332) |
| QUIT PLAYING (4055) | `savegfx/sr_quit.bmp`, 93 × 23 | (357, 362) |
| The word of a button | Font slot 5 | In the middle of the button, 1 lower |
| Slots 0 to 4 | See below | (19, 140), and each next one 77 lower: 217, 294, 371, 448 |
| Slots 5 to 9 | | (517, 140), and the same |

The slots are moved with the middle of the screen: W/2 − 400 and H/2 − 300 are added. The
table is at `006642e8`, and that of their texts at `00664298`.

| Of a slot | Where, from its corner |
|---|---|
| A black rectangle at half strength (alpha 128), 189 × 66 | 77, 0 |
| The picture, 64 × 64 | 1, 1 |
| The name, font slot 1 | 83, 8 |
| The date, font slot 1 | 83, 24 |
| An outline of 1 pixel in colour 15 of the palette around the chosen slot, 266 × 66 | 0, 0 |

- An empty slot has the black rectangle and, where its picture would be, an opaque black square of 64 ×
  64: its picture is all 0 (`0052c1b0`).
- The date is `month day, year  hour:minute AM` in the 12 hours of the clock (`0052bf80`, 3004 to
  3007).
- A slot does not show the place, the level or the party. They are in the file, and the program
  reads them.
- A player who has joined a network game has no SAVE GAME, and the other two buttons stay where
  they are.

### What a click does

| Click | Does |
|---|---|
| A slot | Chooses it. The game keeps the choice until it ends (`0077c55c`) |
| SAVE GAME | Opens [the naming box](#the-naming-box) for the chosen slot. With Enter it writes the file, over the one that is there, **without a question** (`004e92c0`). The menu closes after it, also when nothing was saved |
| RESUME PLAY | Closes the menu |
| QUIT PLAYING | Ends the game and goes to the main menu at once. **It neither asks nor saves** |

Before it writes, the game puts the hero in `ROSTER.DAT` as well (`004d7740`).

## The load screen of the Collector's Edition

`0052ccc0`, opened from the main menu (state 9 of `00448c40`, at `00448e99`) and by the host of a
network game (`0049fa60`). There is no way to it from the game that is played.

| What | Art or font | Where, at 800 × 600 |
|---|---|---|
| The backdrop, which has the frames of the slots | `savegfx/dl_load.bmp`, 800 × 600, every pixel | 0, 0 |
| LOAD GAME (4053) | `savegfx/sr_load.bmp`, 93 × 23, green shows nothing | 357, 302 |
| MAIN MENU (4054) | `savegfx/sr_quit.bmp`, 93 × 23 | 357, 332 |
| 4046 "LOAD GAME" | Font slot 7 | Centred on 405, at 531 |
| 4047, to choose a slot | Font slot 6 | Centred on 405, at 557 |
| 4048, to click the button | Font slot 6 | Centred on 405, at 569 |
| The slots | As in the menu | The same places |

- A click on a slot chooses it. LOAD GAME loads the chosen one, and does nothing for an empty
  slot. MAIN MENU goes back.
- **No key does anything**, Escape neither: the routine that would tell of it, `0043a020`, always
  gives 0.
- The routine has a second mode, for saving, with the texts 4049 to 4051 and the question 3008.
  Both of its callers ask for loading.

## The menu and the saved games of Steam

One screen (`0050b8a0`, drawn by `00505f30`) is the menu in play, the way to save and the way to
load.

| | In play | From the main menu |
|---|---|---|
| Opened by | `0050cfef`, page 19 of `0050cf00` | `0045ab37`, and `004bcc2a` for the host of a network game |
| Backdrop | None: it lies over the running game | Texture 25, `DL2015_MainMenu_1280x1024_05.bmp`, all of it (record 144) |
| Title | 3028, Save Game | 3029, Load Game |
| Line under it | 5267 | 5268 |
| Chosen at first | None | The first row |
| Button for the tag | Yes | No |
| Buttons | Save Game, Load Game, Resume, Quit Game | Main Menu |

### Opening and closing it

The command `game_menu` (`0041b0d0`), Escape unless the player has set another key, does the first
of these that there is something for (`00456226`):

1. closes the window of loot;
2. ends a trade or a conversation;
3. closes all windows and bags;
4. lets go of the chosen target;
5. opens the menu.

The menu button of the action bar opens it as well (`00455096`), and closes all windows first. The
command closes the menu, and so does Resume.

### The panel

Texture 28 is `DL2012_LoadSave_1280x1024_RM_V02.bmp`, 1,280 × 1,024, and texture 26 is
`DL2012_MainMenu_Button_RM_V06.bmp`, 768 × 512. Both have an alpha channel. All texts are white.

| What | Texture, record | In the texture | Where |
|---|---|---|---|
| The panel | 28, 168 | 618 × 574 at 0, 0 | 331, 105 |
| The title | Font 41 | | Centred on 615, line 75 |
| The line under it | Font 34 | | Centred on 615, line 101 |
| The frame of the preview | 28, 169 | 538 × 180 at 16, 672 | 347, 140 |
| The picture | 256 × 256, all of it | | 398, 150, 200 × 160 |
| The button for the tag | 26, 210 | 22 × 21 at 588, 6 | 829, 148 |
| Five rows | 28, 176 | 423 × 56 at 21, 933 | 404, 343, and each next one 60 lower |
| The frame around the chosen row, over its texts | 28, 175 | 538 × 66 at 16, 857 | 347, 5 above the row |
| The thumb of the scroll bar | 28, 172 | 29 × 22 at 623, 132 | 904, 163 to 602 |
| The upper arrow, while the pointer is over it or over the way from it to the thumb | 28, 173 | 20 × 30 at 629, 26 | 909, 131 |
| The lower arrow, the same from below | 28, 174 | 20 × 30 at 629, 517 | 909, 622 |
| The buttons | 26, from 146 | 169 × 52 at 256, 43, and each next one lower: 100, 156, 212 | 531, 695, and each next one 50 lower |
| The button under the pointer | 26, from 152 | The same at 436 across | In its place |
| The word of a button | Font 31, and 32 while the pointer is over it | | Centred on 615, 24 below the top |

| Button | String | Who has it |
|---|---|---|
| Save Game, Load Game | 3030, 3031 | A game alone, and the host |
| Resume, Quit Game | 3032, 3034 | Everyone in play |
| Setup | 3033 | Never drawn |
| Main Menu | 3037 | The screen from the main menu, which has no other |

Buttons that are left out leave no gap.

The thumb has 439 to go, in as many equal steps as there are saved games beyond five. Each place
for a click is as large as its piece, but for these:

- a row has 435 × 56 from 398, and a row without a saved game has none;
- the upper arrow has all from its top to 2 above the thumb, and the lower one all from 20 below
  the top of the thumb to its own lower edge.

### The texts of a row and of the preview

| Line | Of a row, at 414 across | Of the preview, at 621 across |
|---|---|---|
| Name | Font 33, 14 below the top of the row | Font 33, line 161 |
| Day and hour | Font 34, 32 below | Font 34, line 179 |
| Hero and level | Font 34, 48 below | |
| Place | | Font 34, line 197 |
| Each of the party, `name - Llevel` (3046) | | Font 36, from line 222, each next one 15 lower, or 18 in the preview of a new game |

- **The preview shows** the row under the pointer; without one, the chosen row; without one, in
  play, the game that would be saved: a picture made when the menu opened, its name, 3047 or with
  a tag 3048, the day and the hour, the place and the party.
- The day and the hour are those of the game, `Day n - h:mm am` (3044, 3040, 3041, `00505350`), and
  not those of the calendar.
- The place is string 1700 and the number of the segment, with a capital at the start of each word.
- **The three texts of a row come from the name of the file** (`00505850`), which is made of 3045,
  or of 3049 with a tag: `Save n tag - Day d - h.mm am - Hero - Lvl l.svg`. The `:` of the hour is a
  `.` there. The place, the party and the picture are read from the file that the preview shows.
- **The list** has every file of `Save/` that begins with the first word of 3045, the highest number
  first. A new saved game gets the highest number and one more, so a number does not come
  back while a later one is there.

### What a click and a key do

| | In play | From the main menu |
|---|---|---|
| Left click on a row | Chooses it to be overwritten. On the chosen one: chooses none | Chooses it. On the chosen one: **loads it** |
| Right click on a row | Chooses it, and asks whether to delete it | The same |
| Save Game | With no row chosen, writes a new saved game at once and closes. Else asks whether to overwrite | |
| Load Game | Asks (5281), then goes to the screen from the main menu | |
| Quit Game | Asks (5282), then saves by itself and goes to the main menu | |
| Resume, Main Menu | Closes | Goes back |
| The wheel, the arrows and the way beside them, the keys up and down | Move the list by one row | The same |
| The thumb | Its top goes to the pointer and follows it while the left button is down, and the list with it. Let go, it goes to the place of the first row that shows | The same |
| Escape | Closes | Goes back |

### The tag

`004f4700`, opened by the button at the right of the preview, in play only.

| What | Record or font | Where |
|---|---|---|
| The box | Texture 13, record 62, 572 × 242 | 365, 390 |
| The title, which is in the program and not in `D6STRING.DAT` | Font 33, white | Centred on 640, line 460 |
| The field: [the frame of Steam's descriptions](ui-pages.md#the-frame-in-steam) without lines (`004f83e0`), with black at an alpha of 204 | Texture 11 | 507, 488, 266 × 40 |
| What is typed | Font 35, white | Centred on 640, line 509 |
| The cursor, a `<` that comes and goes every 200 ms | Font 35, white | 1 to the right of what is typed |

- The box is 11 right of where the one of a question is. Its art has more room at the right than at
  the left, and its text is at 640 in both.
- It types as [the naming box of the Collector's Edition](#the-naming-box) does, with the same
  keys, but takes at most 18 characters and a width of 240. It begins with the tag that there is.
- Enter and Escape both take over what is typed: the menu does not look at how the box was closed
  (`0050c54d`). With nothing typed there is no tag.
- The letters a to z, digits and spaces only, which is checked when the box has closed. With
  anything else a sound is played, and the tag stays as it was.
- The tag is for the next saved game of this visit to the menu. It is empty each time the menu opens.

### When Steam saves by itself

`0050b690` writes a new saved game with the tag of string 3050. It does so when the player quits
to the main menu (`0050c6bf`) and at **every change of the segment** (`00456c8c`), in a game alone and for
the host. Nothing deletes the older ones.

### Notices of saving

3042 when the game was saved, and 3043 when it was not, for 2 seconds, among [the
notices](ui-notices.md) (`0056a750`, `0056aaf0`). The Collector's Edition says nothing when it has
saved.

## When saving is refused

| | Collector's Edition | Steam version |
|---|---|---|
| A player who has joined a network game | No button | No button |
| A dead player | Not refused: nothing on the way to the file asks | The same |
| In a conversation, at a lock, on another page | The menu cannot open | Escape ends that first |
| Near enemies, in the middle of a fight | Not refused | Not refused |

## The main menu leads here

The entry for loading sets state 9 of the program (1.5C `00448645`, steam `0045a37b`), which opens
the load screen. When it closes without a choice, the main menu is there again. After a
game has ended, state 0 is the main menu, and in Steam state 10, set by Load Game in play, is the load
screen (`0045abb0`).

## What one version's part can show of the other

| Part | In a game of the other version |
|---|---|
| The boxes of the Collector's Edition | Any text of up to three lines. Steam has the art and uses the box itself |
| The question box of Steam | Not in a game of the Collector's Edition: the art is not there |
| The menu and the load screen of the Collector's Edition | They have room for ten saved games, and no way to delete one. A Steam install has the art |
| The screen of Steam | Not in a game of the Collector's Edition: the art is not there |

## What a saved game must keep

| For | Needed | In [a file of this engine](../formats/engine-saves.md) |
|---|---|---|
| The name | The text that the player typed, or the number and the tag | `name`, and the number is the name of the file |
| The date of the Collector's Edition | When it was saved | `saved_at` |
| The day and the hour of Steam | The hour, and the day since the start | `day`, `hour` |
| The place | The segment | `segment` |
| The hero, the level, the party | The players | `players` |
| The picture | 64 × 64, or 256 × 256 | 400 × 320, [beside the file](../formats/engine-saves.md#the-files-of-the-saved-games) |

## Open points

- The page loops of both versions also close at key code 7 of the routine that gives them their
  keys (1.5C `0043dc20`), which seems to be the key that jumps. *Inferred.*
- Which sounds the boxes and the buttons play.
- What the picture of a saved game shows of the interface: it is a copy of the screen, taken before
  the menu is drawn, so the bars should be on it. *Inferred.*
