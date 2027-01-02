# The main menu

This page is about the main menu of both versions: what the player sees when the program starts, where each button
leads, and when the game comes back to the menu. It also has the films, because the menu starts them. How a part of the
interface is built is in [the UI](README.md).

**Source:** the code of both versions, the bitmaps and the headers of the films; not compared with the running games.

| | Collector's Edition | Steam version |
|---|---|---|
| Behind the menu | A bitmap of a castle gate, with two fires and a portcullis that are animated | A bitmap of a wizard, which stands still |
| Buttons | Four bars that slide out from behind the gate posts | Six buttons on a panel |
| Main list | SINGLEPLAYER, MULTIPLAYER, OPTIONS, EXIT | NEW GAME, LOAD GAME, MULTIPLAYER, OPTIONS, TUTORIAL, EXIT |
| A button under the pointer | Looks the same | Lights up, and its word gets a brighter font |
| Sounds | The portcullis and the bars | None |
| Keys | None | None |
| EXIT | Ends the program after half a second, without a question | Ends the program at once, without a question |
| Left alone | After 52 seconds the films play | After 60 seconds the films play |
| Credits | No button. They are one of the films | The same |

Neither menu is a scene of the game: both are bitmaps.

How to read the positions on this page:

- Positions of the Collector's Edition are in pixels of a screen of 800 × 600. The menu always has this size, whatever
  size the player has chosen for the game.
- Positions of Steam are in [the layout of 1,280 × 1,024](drawing.md#size-on-the-screen), and a text stands on the line
  that is given. A record is a record of the table at `007883c8`.
- Numbers of texts are those of `D6STRING.DAT`.

## From the start of the program to the menu

1. The game loads everything that is always needed, with the pages of its interface. Here it may ask
   for the CD, or end with an error when the sound does not work: [the message
   box](message-box.md#all-messages-and-questions).
2. It plays three films: the logo of the publisher, the logo of the developer and the intro.
3. The main menu opens, with [the theme](../audio.md#music).

### The films

A film plays in the middle of a black screen. The Collector's Edition shows it at its own size. Steam makes a film
smaller when it is larger than the screen, and never makes one larger.

- **Escape ends the film**, and nothing else does. At the start each film needs its own Escape.
- **Space stops the film and lets it go on.**
- A film whose file is missing is left out.
- The music stops before a film, and the theme starts again after it.

| Film | Collector's Edition | Steam version | When it plays |
|---|---|---|---|
| Logo of the publisher | `pub_logo.bik`, 10 s | `pub_logo.bik`, 3 s | At the start, first |
| Logo of the developer | `hp_logo.bik`, 4 s | `hp_logo.bik`, 3 s | At the start, second |
| Intro | `Dlords_into1.bik`, 61 s | `DL_Intro1.bik`, 60 s | At the start, third. In the menu, second |
| The story | `Dlords_narrative1.bik`, 215 s | `EDlords_narrative1.bik`, 215 s | Before each new game for one player, once the hero is made. In the menu, third |
| Credits | `DungeonLordsCredits.bik`, 133 s | The same name and length | In the menu, first. After the end of the game |
| End of the game | `endgame.bik`, 12 s | `Eendgame.bik`, 12 s | At [the end of the game](../event-instructions.md#what-this-engine-does), before the credits |
| Tutorial | – | `EDL2012_tutorial.bik`, 215 s | Steam's button TUTORIAL |

"In the menu" means that the player has left the menu alone. After 52 seconds without a click (Steam: 60) the credits,
the intro and the story play one after the other. Escape in one of them ends the whole series, and the menu is there
again.

The films are Bink videos in the folder `bink_video`. Those of the Collector's Edition are 600 × 450, 640 × 480 or
720 × 540, and those of Steam are all 1,280 × 1,024. Steam ships the story, the end and the tutorial in three languages,
with the letter E, F or G before the name, and always plays E.

**Steam ships no real tutorial.** In each of the three languages the file of the tutorial is a copy of the story, byte for
byte. So TUTORIAL shows the story, in the game and here.

## The main menu of the Collector's Edition

### What is drawn there

Everything comes from `mainmenu/`, and nothing in it is transparent.

| What | Files | Frames | Each frame | At | Size |
|---|---|---|---|---|---|
| The open gate, with the title of the game above it | `DL_MAIN.bmp` | 1 | | 0, 0 | 800 × 600 |
| The portcullis in the gate, from up to down | `GuiGATEAnim0000.bmp` to `0016` | 17 | 62 ms | 300, 190 | 200 × 300 |
| The left fire | `GuiFireAnimA0000.bmp` to `0031` | 32, again and again | 50 ms | 62, 433 | 128 × 128 |
| The right fire | `GuiFireAnimB0000.bmp` to `0031` | 32, again and again | 50 ms | 628, 433 | 128 × 128 |
| Bar 1 | `GuiHBarA0017.bmp` to `0031` | 15 | 41 ms | 300, 247 | 200 × 46 |
| Bar 2 | `GuiHBarB0017.bmp` to `0031` | 15 | 41 ms | 300, 293 | 200 × 46 |
| Bar 3 | `GuiHBarC0017.bmp` to `0031` | 15 | 41 ms | 300, 339 | 200 × 49 |
| Bar 4 | `GuiHBarD0017.bmp` to `0031` | 15 | 41 ms | 300, 388 | 200 × 58 |
| The version, `C1.5` | The font of slot 13 | | | 2, 572 | |

- **Bars 1 and 3 come out from the left**, and bars 2 and 4 from the right.
- **The word of a bar** is in the font of slot 0. It slides along with its bar, and is cut off at the gate post that the
  bar comes from, at 324 or 321 on the left and at 484 or 488 on the right. Once the bar is out, the word is centred on
  401. Its upper edge is at 261, 308, 356 or 406.
- **A bar can be clicked** in an area of 104 × 26 at 351, 254, and at 301, 349 and 399 for the others.

### The portcullis and the bars

| When | What happens | Sounds |
|---|---|---|
| The menu opens | The portcullis falls, which takes a second. Then the bars come out in front of it, which takes 0.6 seconds | 400 with the portcullis, then 401 and 414 with the bars |
| The player goes to another list | The bars go back in, and come out with other words | 413, then 414 |
| The player starts something | The bars go back in and the portcullis rises. Then the next screen opens | 413 with the bars, 400 with the portcullis, then 401 once it is up |
| The player clicks EXIT | The program ends half a second later | 401 |

Clicks count only while the bars are out. The fires burn all the time.

### Where each bar leads

| List | Bar | Text | Leads to |
|---|---|---|---|
| Main | SINGLEPLAYER | 2000 | The list for one player |
| | MULTIPLAYER | 2001 | The list for more players |
| | OPTIONS | 2002 | [The options](options.md) |
| | EXIT | 2003 | The end of the program |
| One player | NEW GAME | 2004 | [A new character](new-character.md), then the film of the story, then the game |
| | LOAD GAME | 2005 | [The load screen](menus.md#the-load-screen-of-the-collectors-edition) |
| | MAIN MENU | 2006 | The main list |
| More players | LAN | 2007 | The screen where a network game is made or joined |
| | INTERNET | 2008 | The list for the internet |
| | MAIN MENU | 2010 | The main list |
| Internet | DIRECT IP | 2011 | The screen for a network game |
| | GAMESPY | 2009 | The screen for a network game |
| | MAIN MENU | 2010 | The main list |

A list of three uses bars 1 to 3.

## The main menu of Steam

### What is drawn in Steam

| What | Texture | Piece | Place |
|---|---|---|---|
| A wizard, the title of the game and the logos of two companies | 25, `DL2015_MainMenu_1280x1024_05.bmp` | Record 144: all of it | 0, 0 |
| The panel | 26, `DL2012_MainMenu_Button_RM_V06.bmp` | Record 145: 230 × 406 at 0, 0 | 526, 286 |
| Button n, from 0 | 26 | Records 146 to 151: 169 × 52 at 256, 44 + 56 × n, and at 256, 43 for the first | 557, 330 + 56 × n |
| The same under the pointer | 26 | Records 152 to 157: the same at 436 | The same |
| The word of button n | | White, in font 47, and in font 38 under the pointer. The first letter of each word is a capital | Centred on 640, line 358 + 56 × n |
| The logos of three libraries: Granny, Bink and Miles | 26 | Record 213: 162 × 41 at 24, 434 | 559, 961 |
| The line with the copyright, which is in the program | | Font 37 | Centred on 640, line 1016 |
| The version, `Dungeon Lords STEAM 1.60M.R5.1` | | Font 37 | Ends at 1264, line 1016 |

On a screen wider than 4:3 the backdrop has black strips at its sides: the routine makes the whole screen black before
it draws the backdrop (steam `00459f40`).

### Where each button leads

| List | Button | Text | Leads to |
|---|---|---|---|
| Main | NEW GAME | 2004 | [A new character](new-character.md#the-screen-of-steam), then the film of the story, then the game |
| | LOAD GAME | 2005 | [The load screen](menus.md#the-menu-and-the-saved-games-of-steam) |
| | MULTIPLAYER | 2001 | The list for more players |
| | OPTIONS | 2002 | [The options](options.md) |
| | TUTORIAL | 2011 | The film of the tutorial |
| | EXIT | 2003 | The end of the program |
| More players | LAN | 2006 | The screen where a network game is made or joined |
| | DIRECT IP | 2007 | The same screen |
| | STEAM LOBBY | 2012 | The same screen |
| | MAIN MENU | 2009 | The main list |

## When the game comes back to the menu

Both versions come back to the menu:

- when the player quits from [the menu in play](menus.md): at once in the Collector's Edition, and after a question and
  an autosave in Steam;
- after the end of the game, once its two films have played;
- when the host ends a network game, or the connection is lost;
- when the player leaves the screen of the new character, the load screen, the options or the screen for a network game
  without starting a game.

**Death does not lead to the menu.** A dead player lies there until [the key
REVIVE](../statuses.md#death-and-coming-back) brings the hero back, or until the player quits by the menu in play. In
both versions quitting leads to the main menu and not out of the program. The menu always opens with its main list.

In Steam the button Load Game of the menu in play ends the game too, but it opens the load screen and not the main menu.

## Using one version's menu in the other

| Part | In a game of the other version |
|---|---|
| The menu of the Collector's Edition | A Steam install has the portcullis, the fires and the bars, and its `DL_MAIN.bmp` differs only in the logos at the foot. The lists lead to the same places. It has no TUTORIAL |
| The menu of Steam | Not in an install of the Collector's Edition alone: the art is not there |

## What this engine does

The program opens with the main menu and comes back to it, so the player can play one game after the other. Each version
has its own menu, and a game of Steam can have that of the Collector's Edition. The other way round it takes [the
folders of both versions](../rulesets.md#giving-the-game-both-folders). The skin `plain` has a plain window with the
four entries that work:

| Entry | Leads to | Function of `Ui` |
|---|---|---|
| New Game | [The screen or the window for a new character](new-character.md#what-this-engine-does) | `create_character` |
| Load Game | [The load screen](menus.md#the-load-screen-here) of the version, with the saved games of all characters | `choose_a_save` with the page `OpenWindows::list_before_a_game` |
| Options | [The page of the settings](options.md#what-this-engine-does), or the plain window that Pause opens too | `open_options` |
| Exit | The end of the program, without a question | `quit` |

The menus look and move as in the games, but for these:

- MULTIPLAYER is grey and answers nothing. So is TUTORIAL in Steam when its film is missing.
- The version is that of this program, as in "open-dlords 0.0.1". In the Collector's Edition it stands a little higher,
  at 2, 548, clear of the logo below it. Steam's line with the copyright and the three logos of libraries are left out.
- The menu of the Collector's Edition keeps its shape on a screen of any size, with black strips beside it or above and
  below it.

`ui::MainMenu` (`engine/ui/main_menu.h`) and `ui::SteamMainMenu` (`engine/ui/steam_main_menu.h`) draw the menus and say
what a click is on. `game/ui_main_menu.cpp` reads their art when the program starts and keeps it, and does what the
player has chosen. The menu of the Collector's Edition tells that only once its portcullis is up, and begins anew each
time the player is back.

**The films** play at all the times [that the table names](#the-films), with the same two keys. These things are not as in
the games:

- A film grows with the screen, in both versions: it is as large as on the menu screens of 800 × 600 and 1,280 × 1,024.
- The main volume of the settings holds for the films too.
- A game of the Collector's Edition with both folders plays the tutorial of Steam, when it has Steam's menu.
- With `--frames` no films play at the start.

A film takes over the program until it ends. `platform::play_film` (`engine/platform/film.h`) shows it and plays its
sound. The picture follows the sound, and when the computer is too slow it leaves out pictures. `platform::FilmFile`
reads the Bink file with [libbink](../../../THIRD_PARTY_NOTICES.md#libbink). `film_files` (`game/films.h`) knows the names
of the films in each version.

With `--load` or `--level` the program goes straight into play, without the films.

**These lead back to the menu:**

- quitting from [the menu in play](menus.md#the-menu-in-play-here);
- [the end of the game](../event-instructions.md#what-this-engine-does);
- EXIT, the cross and Escape of the new character;
- MAIN MENU and Escape in the saved games that the menu has opened.

Load Game of Steam's menu in play ends the game and opens the screen that loads, as in the game. Only Exit and closing
the window of the program end the program.

**The world stays in memory behind the menu.** `Play` is made once, when the program starts. While the menu or a screen
that leads back to it is open, `Ui::in_the_menu` is true. The program then neither moves the play on nor draws it, and
only the theme is heard.

**A new game begins as the first one did.** `Play::begin_a_game` puts the new hero at the place where the game begins,
on day 1, at 12 o'clock or at the hour of `--hour`. It does so by loading a saved game with nothing else in it, and a
loaded game keeps nothing of the one before. Besides the place, the time, the flags and the segments these start anew:

- in `Play`: the notices, the sounds and the hits that were still to be told, the spell that was cast last, the distance
  of the camera, and [the clock of the random encounters](../random-encounters.md#what-this-engine-does);
- in `Ui`, by `forget_the_game`: the open windows and bags, what the pointer holds, the notices on the screen, and the
  pages that the spellbook and the quest log were open on;
- in `GameAudio`: every sound but the music, and the fight that the music of Steam goes by.

The difficulty of the monsters and the option for the random encounters are those of the settings when the game begins
or is loaded.

**Not there yet:** the network game.

## Open points

- The pages of a network game are not described: [multiplayer](../multiplayer.md) is not built here.
- What draws `DL_MAIN.bmp` in Steam was not looked for.

## Addresses

| | 1.5C | Steam |
|---|---|---|
| The states of the program: 0 the menu, 3 a new character, 4 play, 9 loading, 16 the options, 17 the films at the start | `00448c40`, `006b01d8` | `0045a950`, `007f0f20` |
| The main menu | `00448400` | `0045a210` |
| The words of each list | `00448140` | `00459ec0` |
| Draws it | `00447e40` | `00459f40` |
| The portcullis and the bars: loading, their table, the way out | `00447f10`, `00606a90`, `004482f0` | – |
| Where the words of the bars are | `00607d24`, `00607d34`, `00607e28`, `00607e48` | – |
| Plays a film; their names | `00447a50`, `00607d0c` | `00459d40`, `0075577c` |
| The film on the screen, with its two keys | `00447830` | `00459a60` |
| Sets the size of the screen for the menu, and for play | `00411c60`, `00411e10` | – |
| The theme starts, and stops | `0050b430`, `0050b450` | |
| The films at the end of the game | `00444ff9`, `00445008` | `00456d1f`, `00456d2c` |
| The screen for a network game; its kind | `004476a0`, `00606a80` | `00755724` |
