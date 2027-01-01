# The menu in play, and saving and loading

This page is about the menu that opens during play, and about saving and loading, in both versions: where everything
goes on the screen, and what a click or a key does. Questions and errors are on the page about
[the message box](message-box.md). How a part of the interface is built is in [the UI](README.md), and what the files
hold is in [saved games](../../formats/saved-games.md).

**Source:** the code of both versions; not compared with the running games.

| | Collector's Edition | Steam version |
|---|---|---|
| A question | [A box at the bottom](message-box.md#the-boxes-of-the-collectors-edition) with YES and NO. Asked once: for the CD | [A box in the lower half](message-box.md#the-question-box-of-steam) with YES and NO. Asked four times, all in the menu |
| A message | The same box with OK, for errors alone | The box of the Collector's Edition, for errors alone |
| The menu in play | [Over the game](#the-menu-in-play-of-the-collectors-edition): save, resume, quit, and the ten slots | [Over the game](#the-menu-and-the-saved-games-of-steam): save, load, resume, quit, and the list of saved games |
| Loading | [A screen of its own](#the-load-screen-of-the-collectors-edition), from the main menu only | The same screen, from the main menu and from the menu in play |
| Saved games | 10 slots, `save/game00.sav` to `game09.sav` | As many files in `Save/` as the player makes |
| Name of a saved game | Typed by the player | Number, a tag that the player may type, day and hour, hero and level |
| A row shows | A picture, the name, the date | Name, day and hour, hero and level. The picture, the place and the party of one saved game are above the list |
| Overwriting | At once | After a question |
| Deleting | Not possible | With a right click, after a question |
| Leaving for the main menu | At once, and nothing is saved | After a question, and with an [autosave](#when-steam-saves-by-itself) |

How to read the positions and texts on this page:

- Positions of the Collector's Edition are in pixels of the screen. W and H are the width and height of the screen, and
  a number in brackets is the place at 800 × 600.
- Positions of Steam are in [the layout of 1,280 × 1,024](drawing.md#size-on-the-screen).
- A text of the Collector's Edition is placed by its top left corner, and a text of Steam stands on the line that is
  given. "Centred on 615" gives the middle of the text's width.
- A record is a record of the table at `007883c8`.
- Numbers of texts are those of `D6STRING.DAT`.
- The Collector's Edition asks for a colour with each text, which changes nothing:
  [the fonts](../../formats/fonts.md#the-colours-of-text) of all these slots have colours of their own.

## The menu in play of the Collector's Edition

The menu lies over the running game and has no backdrop (`004e9590`, page 19 of `004ecf40`).

### Opening and closing it

| | |
|---|---|
| Opens | The command `quit_game`, Escape unless the player has set another key (`00415860`, read in `00443e00` at `00444281`). It has no condition of its own |
| Closes | Escape, the same command, RESUME PLAY, SAVE GAME once it has saved or was given up, QUIT PLAYING |
| Blocked meanwhile | All other pages and commands, because the menu runs in a loop of its own. The keys that walk are blocked too, as behind [any page](message-box.md#what-pauses-while-a-box-or-page-is-open) |
| A conversation, the lock screen, another page | The menu cannot open. Each of these empties the commands when it opens and when it closes (`004dbaa0`, `00415060`), so the Escape that closes one of them does not open the menu |

When the menu opens, and before it draws anything of its own, it makes the picture for a new saved game: 64 × 64 pixels
of the screen, picked without smoothing (`0052cb10`).

### Where everything goes

| What | Art or font | Where |
|---|---|---|
| SAVE GAME (4057) | `savegfx/sr_save.bmp`, 93 × 23, green shows nothing | W/2 − 43, H/2 + 2 (357, 302) |
| RESUME PLAY (4056) | `savegfx/sr_resume.bmp`, 93 × 23 | (357, 332) |
| QUIT PLAYING (4055) | `savegfx/sr_quit.bmp`, 93 × 23 | (357, 362) |
| The word of a button | Font slot 5 | In the middle of the button, 1 lower |
| Slots 0 to 4 | See below | (19, 140), and each next one 77 lower: 217, 294, 371, 448 |
| Slots 5 to 9 | | (517, 140), and the same |

The slots move with the middle of the screen: W/2 − 400 and H/2 − 300 are added to their positions. The table of the
slot positions is at `006642e8`, and the table of their texts at `00664298`.

| Of a slot | Where, from its corner |
|---|---|
| A black rectangle at half strength (alpha 128), 189 × 66 | 77, 0 |
| The picture, 64 × 64 | 1, 1 |
| The name, font slot 1 | 83, 8 |
| The date, font slot 1 | 83, 24 |
| An outline of 1 pixel in colour 15 of the palette around the chosen slot, 266 × 66 | 0, 0 |

- An empty slot has the black rectangle and, where its picture would be, an opaque black square of 64 × 64, because its
  picture is all 0 (`0052c1b0`).
- The date is `month day, year  hour:minute AM` in the 12 hours of the clock (`0052bf80`, 3004 to
  3007).
- A slot does not show the place, the level or the party. The file holds them, and the program reads them.
- A player who has joined a network game has no SAVE GAME button, and the other two buttons stay where they are.

### What a click does

| Click | Does |
|---|---|
| A slot | Chooses the slot. The game keeps the choice until the program ends (`0077c55c`) |
| SAVE GAME | Opens [the naming box](#the-naming-box) for the chosen slot. Enter in that box writes the file, over an existing one **without a question** (`004e92c0`). The menu closes after the box, also when nothing was saved |
| RESUME PLAY | Closes the menu |
| QUIT PLAYING | Ends the game and goes to the main menu at once. **It neither asks nor saves** |

Before it writes the file, the game also puts the hero in `ROSTER.DAT` (`004d7740`).

### The naming box

The game goes on behind the box, [except for the creatures](message-box.md#what-pauses-while-a-box-or-page-is-open) (`004db680`,
called by `004e8fb0`).

| What | Art or font | Where, at 800 × 600 |
|---|---|---|
| The box, in the middle of the screen: W/2 − 166, H/2 − 77 | `interface/msgreq00.bmp` | 234, 223 |
| The title, 3009 | Font slot 13 | Centred on 400, at 242 |
| What is typed, and a cursor that comes and goes every 200 ms | Font slot 13 | Centred on 400, at 324 |

- The name has at most 28 characters, and is at most 140 pixels wide in font slot 13.
- Backspace takes the last character away, and Clear, which is 5 on the number pad without Num Lock, takes all of them
  away. Enter ends the box with the text, and Escape ends it without.
- The box begins with the name that the slot has. Enter with nothing typed keeps that name.

## The load screen of the Collector's Edition

The load screen is opened from the main menu (state 9 of `00448c40`, at `00448e99`) and by the host of a network game
(`0049fa60`). It cannot be reached from a game that is being played (`0052ccc0`).

| What | Art or font | Where, at 800 × 600 |
|---|---|---|
| The backdrop, which has the frames of the slots | `savegfx/dl_load.bmp`, 800 × 600, every pixel | 0, 0 |
| LOAD GAME (4053) | `savegfx/sr_load.bmp`, 93 × 23, green shows nothing | 357, 302 |
| MAIN MENU (4054) | `savegfx/sr_quit.bmp`, 93 × 23 | 357, 332 |
| 4046 "LOAD GAME" | Font slot 7 | Centred on 405, at 531 |
| 4047, to choose a slot | Font slot 6 | Centred on 405, at 557 |
| 4048, to click the button | Font slot 6 | Centred on 405, at 569 |
| The slots | As in the menu, without the black behind the texts | The same places |

- A click on a slot chooses it. LOAD GAME loads the chosen slot, and does nothing for an empty slot. MAIN MENU goes
  back. Every slot and button makes sound 26 (`0052c820`).
- **No key does anything**, not even Escape: the routine that would report a key, `0043a020`, always gives 0.
- The routine of the screen has a second mode, for saving, with the texts 4049 to 4051 and the question 3008. Both of
  its callers ask for loading.

## The menu and the saved games of Steam

Steam uses one screen as the menu in play, for saving and for loading (`0050b8a0`, drawn by `00505f30`).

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

The command `game_menu` (`0041b0d0`) is on Escape unless the player has set another key. It does only the first of these
that applies (`00456226`):

1. closes the window of loot;
2. ends a trade or a conversation;
3. closes all windows and bags;
4. drops the chosen target;
5. opens the menu.

The menu button of the action bar also opens the menu (`00455096`), and closes all windows first. The command
`game_menu` closes the menu, and so does Resume.

### The panel of Steam's menu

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
| The upper arrow, while the pointer is over it or over the space between it and the thumb | 28, 173 | 20 × 30 at 629, 26 | 909, 131 |
| The lower arrow, in the same way for the space below the thumb | 28, 174 | 20 × 30 at 629, 517 | 909, 622 |
| The buttons | 26, from 146 | 169 × 52 at 256, 43, and each next one lower: 100, 156, 212 | 531, 695, and each next one 50 lower |
| The button under the pointer | 26, from 152 | The same at 436 across | In its place |
| The word of a button | Font 31, and 32 while the pointer is over it | | Centred on 615, 24 below the top |

| Button | String | Who has it |
|---|---|---|
| Save Game, Load Game | 3030, 3031 | A game alone, and the host |
| Resume, Quit Game | 3032, 3034 | Everyone in play |
| Setup | 3033 | Never drawn |
| Main Menu | 3037 | The screen from the main menu, which has no other button |

Buttons that are left out leave no gap.

The thumb travels 439, in as many equal steps as there are saved games beyond five. The area that takes a click is as
large as the piece of art, with these exceptions:

- a row has an area of 435 × 56 from 398, and a row without a saved game has none;
- the area of the upper arrow goes from its top to 2 above the thumb, and the area of the lower arrow from 20 below the
  top of the thumb to the lower edge of that arrow.

### The texts of a row and of the preview

| Line | Of a row, at 414 across | Of the preview, at 621 across |
|---|---|---|
| Name | Font 33, 14 below the top of the row | Font 33, line 161 |
| Day and hour | Font 34, 32 below | Font 34, line 179 |
| Hero and level | Font 34, 48 below | |
| Place | | Font 34, line 197 |
| Each of the party, `name - Llevel` (3046) | | Font 36, from line 222, each next one 15 lower, or 18 in the preview of a new game |

- **The preview shows** the row under the pointer. Without one, it shows the chosen row. Without either, in play, it
  shows the game that would be saved: a picture made when the menu opened, its name (3047, or 3048 with a tag), the day
  and the hour, the place and the party.
- The day and the hour are those of the game and not those of the calendar, written as `Day n - h:mm am` (3044, 3040,
  3041, `00505350`).
- The place is the string with the number 1700 plus the number of the segment, with a capital at the start of each word.
- **The three texts of a row come from the name of the file** (`00505850`). The name is made of string 3045, or of
  string 3049 with a tag: `Save n tag - Day d - h.mm am - Hero - Lvl l.svg`. The `:` of the hour is a `.` there. The
  place, the party and the picture are read from the file that the preview shows.
- **The list** has every file of `Save/` that begins with the first word of string 3045, the highest number first. A new
  saved game gets the highest number plus one, so a number is not used again while a higher one is there.

### What a click and a key do

| | In play | From the main menu |
|---|---|---|
| Left click on a row | Chooses it to be overwritten. On the chosen row: no row is chosen any more | Chooses it. On the chosen row: **loads it** |
| Right click on a row | Chooses it, and asks whether to delete it | The same |
| Save Game | With no row chosen, writes a new saved game at once and closes. With a chosen row, asks whether to overwrite | |
| Load Game | Asks (5281), then goes to the screen from the main menu | |
| Quit Game | Asks (5282), then autosaves and goes to the main menu | |
| Resume, Main Menu | Closes | Goes back |
| The wheel, the arrows and the space beside them, the keys up and down | Move the list by one row | The same |
| The thumb | While the left button is down, the top of the thumb follows the pointer, and the list moves with it. When the button is let go, the thumb goes to the place of the first row that shows | The same |
| Escape | Closes | Goes back |

### Naming a saved game in Steam (the tag)

The box for the tag is opened by the button at the right of the preview, in play only (`004f4700`).

| What | Record or font | Where |
|---|---|---|
| The box | Texture 13, record 62, 572 × 242 | 365, 390 |
| The title, which is in the program and not in `D6STRING.DAT` | Font 33, white | Centred on 640, line 460 |
| The field: [the frame of Steam's descriptions](item-description.md#the-frame-in-steam) without lines (`004f83e0`), with black at an alpha of 204 | Texture 11 | 507, 488, 266 × 40 |
| What is typed | Font 35, white | Centred on 640, line 509 |
| The cursor, a `<` that comes and goes every 200 ms | Font 35, white | 1 to the right of what is typed |

- The box is 11 to the right of where the box of a question is. Its art has more room at the right than at the left, and
  the text of both boxes is at 640.
- Typing works as in [the naming box of the Collector's Edition](#the-naming-box), with the same keys, but the box takes
  at most 18 characters and a width of 240. It begins with the existing tag.
- Enter and Escape both keep what was typed, because the menu does not look at how the box was closed (`0050c54d`). With
  nothing typed there is no tag.
- A tag may only have the letters a to z, digits and spaces. This is checked after the box has closed. With any other
  character a sound is played, and the tag stays as it was.
- The tag is for the next saved game of this visit to the menu. It is empty each time the menu opens.

### When Steam saves by itself

Steam writes a new saved game by itself, with the tag of string 3050 (`0050b690`). It does so when the player quits to
the main menu (`0050c6bf`) and at **every change of the segment** (`00456c8c`), in a game alone and for the host.
Nothing deletes the older autosaves.

### Notices of saving

The game shows text 3042 when it was saved, and text 3043 when it was not, for 2 seconds, among
[the notices](notices.md) (`0056a750`, `0056aaf0`). The Collector's Edition says nothing when it has saved.

## When saving is refused

| | Collector's Edition | Steam version |
|---|---|---|
| A player who has joined a network game | No button | No button |
| A dead player | Not refused: nothing on the way to writing the file checks for it | The same |
| In a conversation, at a lock, on another page | The menu cannot open | Escape ends or closes that first |
| Near enemies, in the middle of a fight | Not refused | Not refused |

## Loading from the main menu

The load entry of [the main menu](main-menu.md) sets state 9 of the program, which opens the load screen (1.5C
`00448645`, steam `0045a37b`). When the load screen closes without a choice, the main menu is there again. After a game
has ended, state 0 is the main menu. In Steam, Load Game in play sets state 10, which is the load screen (`0045abb0`).

## Using one version's menus in the other

| Part | In a game of the other version |
|---|---|
| The boxes of the Collector's Edition | Any text of up to three lines. Steam has the art and uses the box itself |
| The question box of Steam | Not in a game of the Collector's Edition: the art is not there |
| The menu and the load screen of the Collector's Edition | They have room for ten saved games, and no way to delete one. A Steam install has the art |
| The screen of Steam | Not in a game of the Collector's Edition: the art is not there |

## What a saved game must keep

| For | Needed | In [a file of this engine](../../formats/engine-saves.md) |
|---|---|---|
| The name | The text that the player typed, or the number and the tag | `name`, and the number is the name of the file |
| The date of the Collector's Edition | When it was saved | `saved_at` |
| The day and the hour of Steam | The hour, and the day since the start | `day`, `hour` |
| The place | The segment | `segment` |
| The hero, the level, the party | The players | `players` |
| The picture | 64 × 64, or 256 × 256 | 400 × 320, [beside the file](../../formats/engine-saves.md#the-files-of-the-saved-games) |

## What this engine does

### The menu in play here

Escape opens the menu when there is nothing else for it to close: no window, no conversation, no lock, no body that is
searched, and in Steam no target. `Ui::open_menu` (`game/ui_menu.cpp`) is what opens it, also for the menu button of
[Steam's action bar](quick-slots.md#the-action-bar-of-steam-here). It closes every window and ends a conversation first.

| In the Collector's Edition | Does |
|---|---|
| A press on a slot | Chooses it. The choice stays until the program ends, or until the player changes the skins |
| SAVE GAME | Opens the naming box. If the slot has a file, string 3008 asks first, and NO leads back to the menu |
| Enter in the naming box | Writes the file and closes the menu. An empty name keeps the name that the slot has |
| Escape in the naming box | Closes the box and the menu, and nothing is saved |
| RESUME PLAY, Escape | Closes the menu |
| QUIT PLAYING | Asks with string 3017, then goes to the main menu without saving |

- **Each character has ten slots of its own.** The game has ten for all characters. The slots are the files `0.json` to
  `9.json` of [the folder of the character](../../formats/engine-saves.md#the-files-of-the-saved-games).
- **A file that cannot be read looks like an empty slot**, and the reason is printed to the terminal. SAVE GAME asks for
  such a slot too, so nothing is written over the file without a question.
- When the file cannot be written, the old one stays, and [the message
  box](message-box.md#what-this-engine-does-with-a-box) says so.
- The picture of the new saved game is taken when the menu opens, from the scene without the interface.
- A dead player can open the menu. Saving is then refused, with a message. In the game it is not refused.
- The menu and the naming box are silent, as in the game (`004e9590`).
- The menu cannot load a game, as in the game itself. The player loads one from [the main
  menu](main-menu.md#what-this-engine-does), which opens [the load screen](#the-load-screen-here), or the quick save
  with Home.

| In Steam | Does |
|---|---|
| The pointer over a row | Shows the preview of that game. Otherwise the preview is of the chosen row, or without one of the game that would be saved |
| A left press on a row | Chooses it, and on the chosen row no row is chosen any more |
| A right press on a row | Chooses it and asks with string 5279, then deletes that saved game |
| SAVE GAME | Writes a new saved game and closes. With a chosen row, string 5280 asks first, and the new game takes the place of the old one |
| LOAD GAME | Asks with string 5281, then ends the game and opens the screen that loads |
| RESUME, Escape | Closes the menu |
| QUIT GAME | Asks with string 5282, then writes [the autosave](#the-autosave-here) and goes to the main menu |
| The button at the right of the preview | Opens the box for the tag, which shows in place of the menu until Enter or Escape |
| The wheel, the arrows, the keys up and down, the thumb | Move the list |

- **Overwriting writes the new file first**, and removes the old one only when that has worked. The game does it the
  other way round. The new saved game has a new number, as in the game.
- **A new number** is above that of every file of every character (`data::next_slot`), also of a file that cannot be
  read. So nothing is ever written over a file here.
- **The list** has the saved games of all characters, the newest first, as in the plain window. The quick saves are
  among them, with the name of string 4059 (QUICK SAVE) in place of a number, and the autosaves, with that of string
  3050. In the game the highest number comes first, and there is no quick save.
- The texts come from [what the files hold](../../formats/engine-saves.md#the-files-of-the-saved-games), put into the
  strings of [the texts of a row and of the preview](#the-texts-of-a-row-and-of-the-preview). So the hour has its `:` in
  the rows too.
- **The screen that loads** begins with the first row chosen. A press on the chosen row loads that game, and a right
  press asks whether to delete it. MAIN MENU and Escape lead to [the main menu](main-menu.md#what-this-engine-does).
- Home opens this screen too, when the character has no quick save. Then the game has not ended: it stands still, and
  MAIN MENU and Escape lead back to it.
- After saving, also with Insert, text 3042 or 3043 shows among [the notices](notices.md#the-notices-of-steam-here).
  When the saving has failed, the message box says so as well.
- The title of the box for the tag is string 3009 of the install, as in the Collector's Edition. In the game it is in
  the program.
- Sound 22 plays when the tag is refused, and the tag stays as it was.

Each version has its own menu in play alone. The ten slots of the Collector's Edition have no room for the numbers of
Steam, and the art of Steam is only in a Steam install. The plain window has three buttons, to go on, to save the quick
save and to go to the main menu, and the list of all saved games, where a click loads one.

### The load screen here

LOAD GAME of the main menu opens [the load screen of the Collector's
Edition](#the-load-screen-of-the-collectors-edition). The game has ten saved games in all. Here each character has its
own, so the screen lists those of all characters, the newest first, ten to a page.

| What the player does | What happens |
|---|---|
| Turns the mouse wheel | Goes to the next or the previous page and chooses its first slot |
| Presses a slot | Chooses it |
| Presses the chosen slot, or LOAD GAME | Loads that saved game. An empty slot does nothing |
| Presses MAIN MENU or Escape | Goes back to the main menu |

- A slot says the name of the saved game, when it was saved, and as a third line the character with its level, by string
  5094. A quick save has the name of string 4059. In a game of Steam the name is that of [the rows of its
  list](#the-texts-of-a-row-and-of-the-preview), so an autosave has one too.
- With more than one page, a fourth line at the foot says which one is open, as in "2 / 3". It is at 581, in the font of
  the two lines above it.
- The screen opens with the first page and its first slot chosen. In the game the choice stays until the program ends.
- A saved game cannot be deleted here, as in the game.
- Home opens the screen too when the character has no quick save. Then the game stands still, and MAIN MENU and Escape
  lead back to it.
- A game of Steam has this screen in place of its own when the player asks for the skin of the Collector's Edition. Its
  menu in play stays that of Steam.

`ui::LoadScreen` (`engine/ui/load_screen.h`) draws the screen and says what a press is on. `ui::SaveSlots`
(`engine/ui/save_slots.h`) is the ten slots, which the menu in play has too. `game/ui_menu.cpp` fills the page and loads
the game. `load_screen_parts` in `game/ui_parts.h` says which version can have which screen.

### The autosave here

In a game of Steam, `Ui::autosave` saves the game when the player goes to another segment, and after YES to the
question of QUIT GAME. The game does so [at the same moments](#when-steam-saves-by-itself), but writes a new file each
time. Here each character has **one autosave**, which the next one replaces.

- **On the way to another segment** the game is saved before the player leaves, as in the game (`00456c8c`, before
  `00452730`). So the player is still at the door in the saved game, and its picture shows the place that the player
  leaves. `Play::set_on_leaving_a_segment` is the call for it.
- The old autosave stays until the new one is complete.
- The menu lists the autosave, loads it, deletes it and writes over it like any other saved game. Home does not load it.
- Text 3042 or 3043 shows among [the notices](notices.md#the-notices-of-steam-here), as in the game. When the file
  cannot be created, the game shows the message box too (`0053c540`). Here the box shows only over the main menu, after
  the player has quit, so that nothing holds the play up on the way to another segment.
- A dead player gets no autosave. In the game it does.
- LOAD GAME writes no autosave, as in the game (`0050b8a0`). Closing the window of the program writes none either.

### The menu of the Collector's Edition

`ui::GameMenu` (`engine/ui/game_menu.h`) draws
[the menu that lies over the game](#the-menu-in-play-of-the-collectors-edition) (1.5C `004e9390`, `0052c0e0`,
`0052c1b0`, `00540a60`). It is given ten slots, each either empty or with a name, a date and a picture, and the number
of the chosen slot. The layout is 600 high, and the horizontal positions are measured from its left edge where it is 800
wide. On a wider screen they keep their distance from the middle.

| What | Where |
|---|---|
| SAVE GAME, RESUME PLAY, QUIT PLAYING: `savegfx/sr_save.bmp`, `sr_resume.bmp`, `sr_quit.bmp`, 93 × 23 | 357, at 302, 332 and 362 |
| The word of a button, in the bitmap font of slot 5 | In its middle, 5 below its top |
| The slots, 266 × 66 | Five at 19 and five at 517, the first at 140 and each next one 77 lower |
| In a slot, black at half strength, 189 × 66 | 77, 0 |
| The picture, over 64 × 64 whatever its size | 1, 1 |
| The name and the date, in the bitmap font of slot 1 | 83, at 8 and 24 |
| A white outline of 1 pixel around the chosen slot | 0, 0 |

An empty slot is black where the picture would be: the game copies the picture of a slot without asking whether the slot
has one, and the picture of an empty slot is all 0. A saved game without a picture is black there too. There are no more
than ten slots, and nothing scrolls.

`GameMenu::pressed` says which button or slot a press is on. It does not choose the slot: that is the job of whoever
holds the state.

### The naming box of the Collector's Edition

`ui::NameBox` (`engine/ui/name_box.h`) is [the box where the player types the name of a saved
game](#the-naming-box) (1.5C `004db680`, with the limits that `004e8fb0` gives
it). It shows in place of the menu, as in the game.

| What | Where, in a layout of 800 × 600 |
|---|---|
| The box, the bitmap of [the message box](message-box.md#the-box-of-the-collectors-edition-here) | 234, 223 |
| The title, in the bitmap font of slot 13 | Centred on 400, at 242 |
| The name, in the same font | Centred on 400, at 324 |
| The cursor, the glyph of that font for the character code 3 | 1 to the right of the name |

- The cursor comes and goes every 200 ms, and does not show for the first 200.
- `NameBox::type` adds the characters of a text one by one. It leaves out a character that has no glyph, neither in the
  font nor in [the fallback font](drawing.md#the-fallback-font). It also leaves out a character that would make the name
  longer than 28 characters or wider than 140 pixels of the layout. The game takes only the characters of an American
  keyboard.
- `NameBox::State::press` takes the four other keys that the box answers to. Backspace takes the last character away,
  and Clear, which is 5 on the number pad without Num Lock, takes all of them away. Enter ends with the name and Escape
  without.
- The state is a `ui::TypedName` (`engine/ui/typed_name.h`), which [the box of
  Steam](#the-naming-box-of-steam) has too.

### The menu of Steam

`ui::SteamGameMenu` (`engine/ui/steam_game_menu.h`) draws
[the menu with the saved games](#the-menu-and-the-saved-games-of-steam) (steam `00505f30`, `00505e00`). With
`State::in_play` false it draws the screen that loads a game. It has the pieces, the fonts and the places of [the
panel](#the-panel-of-steams-menu) and of [its texts](#the-texts-of-a-row-and-of-the-preview), in the middle area of a
wide screen. The game program makes the rest of a wide screen black behind the screen that loads. The part is given
finished texts: the rows, and the preview of one game.

- `SteamGameMenu::previewed` says which row the preview has to show: the row under the pointer, or else the chosen row.
  Without either, the preview is of the game that would be saved.
- `SteamGameMenu::pressed` says what a press is on, and what the pointer is over. It changes nothing: choosing a row is
  the job of whoever holds the state.
- `State::scroll` moves the list, for the wheel, the arrows and the keys, and no further than its ends.
  `State::hold_thumb` puts the top of the thumb at the pointer. The list goes to the row of that place, and nothing else
  counts as under the pointer until `held_thumb` is empty again.
- A player who joined a network game would have neither Save Game nor Load Game. This is not built.

### The naming box of Steam

`ui::SteamNameBox` (`engine/ui/steam_name_box.h`) is [the box for the tag of a saved
game](#naming-a-saved-game-in-steam-the-tag) (steam `004f4700`). The field around the name is drawn by
`ui::add_steam_frame` (`engine/ui/item_frame.h`), as is the frame of a description.

- Typing works as in [the naming box of the Collector's Edition](#the-naming-box-of-the-collectors-edition), with room
  for 18 characters and 240 pixels of the layout.
- `SteamNameBox::takes` says whether a name can be a tag: only the letters a to z, digits and spaces. The box lets the
  player type other characters too, and the game refuses them when the box has closed.

## Open points

- What the picture of a saved game shows of the interface. It is a copy of the screen, taken before the menu is drawn,
  so the bars should be on it. *Inferred.*
