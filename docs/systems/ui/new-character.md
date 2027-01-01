# The new character, and the choice of a heraldry

The screen where the player makes a hero before a new game, and the window where a hero in play picks one more heraldry.
How a part of the interface is built is in [the UI](README.md).

**Source:** the code of both versions; not compared with the running games.

| | Collector's Edition | Steam version |
|---|---|---|
| The screen | [Five steps](#the-screen-of-the-collectors-edition), one after the other, with a way back | [One panel](#the-screen-of-steam) with everything on it, then a box for the name |
| Points to spend | 10,000, on attributes and skills | 6 to 18, on attributes alone |
| Taking a point back | Not possible. Going back a step gives all of them back | Possible until DONE |
| The hero stands | Between the two halves of the character page | Right of the panel |
| A heraldry in play | [A small page](#in-the-collectors-edition) over the conversation. A click on one takes it | [A window](#in-steam) with a button DONE |

Places of the Collector's Edition are in pixels of a screen of 800 × 600, and the place of a text is its upper edge. W and H
are the width and the height of the screen. Places of Steam are in
[the layout](drawing.md#size-on-the-screen) of 1,280 × 1,024, and a text stands on the line that is given.
Numbers in brackets after a text are those of `D6STRING.DAT`.

## What can be chosen

The rules are in [Character growth](../character-growth.md#making-a-character): what each race starts with, the prices, and
[the kit](../character-growth.md#the-kit). This is what the screen offers:

| Choice | Offered |
|---|---|
| Race and sex | Nine figures, below. The race Grendol is never offered |
| Class | Fighter, Mage, Adept, Rogue (`00657908`, Steam `00787460`) |
| Hand | Left or right. It mirrors the model in play, but not the hero on this screen. A new hero is left-handed |
| Skin | 3 |
| Hair style | 7 for a man of the humans or the elves, 3 for a woman of them and for a Dwarf, none for the others |
| Hair colour | 4, for a human, an elf or a Dwarf |
| Heraldry | One of the first five |
| Name | Up to 32 characters |

The figures stand in this order (`004da310`, Steam `004f5130`), with [the body type](../monsters-and-items.md#the-looks-of-a-player-character)
of each:

| Collector's Edition | Steam | Body type |
|---|---|---|
| Human man, human woman | Human man, human woman | 30, 32 |
| Urgoth | Elf man, elf woman | 33; 65, 66 |
| Dwarf | Dwarf | 49 |
| Wylvan | Urgoth | 64; 33 |
| Elf man, elf woman | Wylvan | 65, 66; 64 |
| Zaur | Thrall | 76; 75 |
| Thrall | Zaur | 75; 76 |

**Another race makes the hero anew** (`004d7f10`, Steam `004f3db0`). The class stays. Hair style and skin go back to the
first, the hand to the left one, and the hair colour to that of the figure: 1 for a human woman and an elf man, 2 for an
elf woman and a Dwarf, else 0. In the Collector's Edition the points go back to 10,000 and the name stays. In Steam the
name is emptied, while the heraldry and the points that were put in stay.

The arrows keep a count of their own for the hand, which another race does not reset. So after a right-handed hero the
next press on the arrow of the hand can seem to do nothing.

## The screen of the Collector's Edition

(`004da510`, drawn by `004d9070`.) The main menu opens it for a new game. It is a loop of its own over a black
background.

### The steps

| Step | What it is for | Help text | Buttons |
|---|---|---|---|
| 0 | Shows the hero that was made last, or a human man, a Fighter, when there is none | None | PLAY THIS CHARACTER (7003), only when there is one; MAKE NEW CHARACTER (7004); EXIT (7005) |
| 1 | Race, class and looks | 7100 to 7102 | GO BACK (7000), CONTINUE (7001) |
| 2 | Spend points on attributes and skills | 7104 to 7106 | GO BACK, CONTINUE |
| 3 | Pick a heraldry. The click on one also goes on | 7108, 7109 | GO BACK |
| 4 | Type the name | 7111 to 7113 | GO BACK, CONTINUE |
| 5 | Look at the result | 7115, 7116 | GO BACK, PLAY THIS CHARACTER |

**What GO BACK loses:**

| From step | To | Lost |
|---|---|---|
| 1 | 0 | With a hero that was made: all choices, as that hero is shown again. Without one: the looks, the hand and the name. The figure and the class stay, but MAKE NEW CHARACTER starts over with the human man, a Fighter |
| 2, 3 | 1, 2 | What the points were spent on. All 10,000 are there again, and race, class and looks stay |
| 4 | 3 | The heraldry |
| 5 | 4 | Nothing |

The name that was typed stays from step to step. The status bar shows it, and step 4 opens with it.

**What the hero has.** In steps 1 to 5 it has only [the kit](../character-growth.md#the-kit) that everyone gets, and the
numbers on the left count that gear. The heraldry shows from step 4 on. A point of Vitality raises the most hit points
alone (`004eb090`), so a hero with more Vitality starts the game with less than its most, and has to heal.

**Leaving.** EXIT, the cross and Escape lead back to the main menu in every step but 4, where Escape ends the typing.

**Starting the game.** PLAY THIS CHARACTER in step 5 gives the hero the kit of the class and writes it to
[the file of the heroes](#the-file-of-the-heroes). In step 0 it takes the hero that is shown. Then the game plays its film
and loads the first segment (`00448c40`).

### What is drawn

Pure green shows nothing in the art of `interface/`.

| What | Source | Place |
|---|---|---|
| Left half | That of [the character page](pages-collectors.md#the-character-page), with the same texts | 8, 68 |
| Middle, an empty frame | `PCCREATEBOX_03.bmp`, 178 × 486 | 205, 37 |
| The hero | [The model](#the-hero-on-the-screen) | Seen through the middle |
| Right half | That of the character page | W − 407, 8 |
| The status bar at the top | (`00438ba0`) | As in play |
| The edge of the help text | A hollow frame of 365 × 81, 2 thick, in gold: 213, 190, 115 (`0048b700`) | W − 387, H − 102 |
| Its lines | Font slot 13, 12 apart | Centred on W − 205, from H − 86 |
| A button | `CreatePCButton.bmp`, 174 × 23 | 16 + 192 × i, H − 50, i counting the buttons that are shown |
| Its caption | Font slot 5 | Centred on the button, H − 45 |

The `stat_add` and the glow of an attribute, and the glow of a skill, are there in step 2 alone. In the other steps a
skill that the class favours has its golden frame.

The help is not there in step 0, and not while the text of a class or a skill shows, which has the same place
(`004d8790`).

**The labels in the middle**, font slot 5, centred on 294:

| Row | Text | Top | Shown for |
|---|---|---|---|
| 0 | RACE (5121) | 385 | All |
| 1 | CLASS (5122) | 408 | All |
| 2 | LEFT-HANDED, RIGHT-HANDED (5171, 5172) | 431 | All |
| 3 | SKIN COLOR (5124) | 454 | All |
| 4 | HAIR STYLE (5125) | 477 | Humans, elves, Dwarfs |
| 5 | HAIR COLOR (5126) | 500 | Humans, elves, Dwarfs |

**The arrows** are there in step 1: `STAT_LARROW` at 216 and `STAT_RARROW` at 358, both 16 × 15 at 383 + 23 × row. Over
the two of a row lies one glow, at 212, 379 + 23 × row: `intf_efx/prof_efxa%02d`, 8 bitmaps of 66 ms each (`006a4838`).
Each row is three bitmaps ahead of the row above. The arrows of the two rows of hair are also drawn for a race without
hair. They have no glow then, and do nothing.

**The sparks** of an arrow come from all along the row, around 290 and 5 below the top of the arrow, 7 in the first row.

**The heraldries of step 3** lie in the frame of a description, 143 × 118 at 208, 373, over the labels. The icon i is at
224 + 31 × (i mod 5), 388 + 40 × (i / 5).

### What a click does

| On | In step | Does |
|---|---|---|
| A left or a right arrow | 1 | The previous or the next of the row, going round at the ends. Sparks fly from it, with [a sound](../audio.md#interface) |
| An attribute with the glow | 2 | Raises it by 1 for [its price](../character-growth.md#the-price-of-an-attribute) |
| A skill with the glow | 2 | Raises it by 1 for [its price](../character-growth.md#the-price-of-a-skill), less the experience in it |
| A heraldry of the frame | 3 | Takes it and goes to step 4 |
| The cross, 23 × 22 at W − 34, 25 | All but 4 | Back to the main menu |

- An attribute or a skill answers only while the points suffice, and a skill only when the hero may learn it (`004eb830`).
- CONTINUE never refuses. The points that are left stay with the hero.
- Nothing takes a single step back. The code that would sell one has no button.

**The texts under the pointer** are [those of the character page](pages-collectors.md#the-character-page), at the same
places: a class in step 1, also over the arrows of its row; an attribute or a skill in step 2; a heraldry of the frame in
step 3, at 201, 300.

### The name

(`004d8520`.) The name is typed in the status bar: on a black rectangle of 120 × 10 at 54, 6, in font slot 13, centred on 114
with its top at 6. A cursor shows for 200 ms and is gone for 200 ms.

- A name has at most 32 characters and is no wider than 120 pixels.
- Backspace deletes the last character, and the 5 of the number pad without Num Lock deletes all.
- Enter, Escape or a button ends the typing.
- **An empty name is the only thing that the screen refuses.** The step then starts again, also after GO BACK. So a player
  who wants to go back must type something first.

### The file of the heroes

`ROSTER/ROSTER.DAT` has a header of 0x78 bytes and up to three heroes, each of 0x8094 bytes, as
[a saved game](../../formats/saved-games.md#the-character-sheet) has them:

| Place | The hero |
|---|---|
| 0 | Made last on this screen |
| 1 | Saved last in a game alone |
| 2 | Saved last in a network game |

Before a network game the screen lists these three in place of step 0's single hero (`004d83a0`): `rosterbutton.bmp`, 391 × 23
at 400, H − 119 + 23 × i, with the strings 5160 to 5162. For a game alone it shows the hero of place 0 only.

## The screen of Steam

(`004f6620`, drawn by `004f52c0`.) One screen in three states:

| State | Shows | Buttons |
|---|---|---|
| A hero | The hero that was made last, of the classes and the heraldries only its own. Nothing on the panel answers | NEW HERO (5269), EXIT (5271), and PLAY (5272) when there is a hero |
| Making one | The choices | DONE (5270), EXIT |
| The name | The same, with the box of the name over it | EXIT |

- NEW HERO starts with a human man, a Fighter, with the first heraldry, and draws the points.
- DONE opens the box of the name. It never refuses, also with points left.
- After the name the hero is complete, and the first state shows it. **PLAY starts the game**, so a new hero takes two
  clicks: DONE, then PLAY.
- EXIT and Escape lead back to the main menu from every state. Only in the box of the name does Escape do the same as
  Enter: a name that was typed counts, and without a name the box stays (`004f62f0`, `004f6620`).
- **There is no way back from the name to the choices.**

### The panel

The art is `interface_DL2012/CreatePage_DL2012_GUI_V05_RM.bmp`, the texture 12. Behind it the backdrop fills the screen:
the texture 36 (1280 × 1024), or the texture 37 (1920 × 1080) on a wide screen (`004f7990`).

| What | Font or source | Place |
|---|---|---|
| The panel | 455 × 757 from 0, 0 | 15, 15 |
| Create New Hero (5213) | 32 | Centred on 241, line 50 |
| Click DONE When Complete (5214) | 37 | Centred on 241, line 67 |
| With a hero shown: the name | 32 | 122, line 50 |
| With a hero shown: `Lvl n - race class` (5194) | 37 | 122, line 67 |
| The icon of the class c, in place i | 52 × 52 from 612 + 54 × ((c − 1) mod 7), 320 + 54 × ((c − 1) / 7) of the texture 10 | 72 + 96 × i, 113 |
| The frame of the chosen class | 50 × 50 from 142, 63 of the texture 6 | 73 + 96 × i, 114 |
| The name of a class that is not chosen | 47 | Centred on 98 + 96 × i, line 198 |
| The name of the chosen class, and Class (5212) below it | 38 | The same, lines 189 and 207 |
| The attribute i, its name | 33 | 68, line 251 + 18 × i |
| Its value, with the points put in | 34, or 36 while a hero is made and points are in it | Centred on 291, the same line |
| Bonus Points (5211) | 37 | Centred on 386, line 269 |
| The points left | 34 | Centred on 384, line 297 |
| HERALDRY (5011) | 31 | Centred on 94, line 389 |
| The heraldry h, in place i | 35 × 44 from 2 + 36 × (h mod 14), 2 + 46 × (h / 14) of the texture 27. The chosen one from 184 lower | 160 + 34 × (i mod 8), 365 + 43 × (i / 8) |
| The head of the figure k, 0 to 4 | 70 × 77 from 38 + 78 × k, 788 | 52 + 78 × k, 455 |
| The head of the figure k, 5 to 8 | From 76 + 78 × (k − 5), 868 | 90 + 78 × (k − 5), 535 |
| Race and sex of the chosen figure, two lines | 32 | Centred on its head. Lines 432 and 447 over the first row, 624 and 639 under the second |
| Hand, skin, hair style, hair colour, i from 0: the label (5123 to 5126) | 33 | 68, line 677 + 18 × i |
| The value: 5171 or 5172, or `Skin A`, `Hair A`, `Hair Color A` (5208 to 5210) with the letter of the choice | 34 | Centred on 309, the same line |

Every text is capitalised: a capital at the start of each word and small letters after it. 5123 is WEAPON HAND here.
The two rows of hair are there for every race, but their arrows answer only for humans, elves and Dwarfs.

With a finished hero its class is in place 0, without the frame, and so is its heraldry, which is not drawn as the chosen
one.

**The buttons** (`004f7eb0`) are 169 × 52 from 256, 43 of the texture 26, or from 436, 43 under the pointer. The caption is
centred, 26 below the top, in font 47, or 38 under the pointer.

| Button | Place |
|---|---|
| NEW HERO or DONE | 16, 948 |
| PLAY | 910, 948 |
| EXIT | 1095, 948 |

**The arrows are part of the panel.** Under the pointer a lit one is drawn over it, from the texture 12:

| Arrow | Source | Place |
|---|---|---|
| Attribute i down | 30 × 25 from 61, 976 | 245, 236 + 18 × i |
| Attribute i up | 30 × 25 from 125, 976 | 309, 236 + 18 × i |
| Looks i, previous | 24 × 19 from 193, 980 | 193, 664 + 18 × i |
| Looks i, next | 24 × 19 from 253, 980 | 401, 664 + 18 × i |

### What a click does in Steam

A click on a class, a head or a heraldry chooses it. An arrow of the looks goes round at the ends. An arrow up puts a point
in while there is one left, and an arrow down takes back a point that was put in, never one of the race.

**The points** are [6 to 18 by chance](../character-growth.md#making-a-character-in-steam). Only NEW HERO draws them, and no
button draws them again while a hero is made. To get others the player has to finish the hero, press NEW HERO and choose
everything again.

**The texts under the pointer** come while a hero is made, in [the frame of a
description](item-description.md#the-frame-in-steam), with the right edge at 1,260 and the lower one at 924:

| Over | Strings from |
|---|---|
| An arrow of an attribute, while it answers (`004f8f40`) | 8200 + the entry of a table at `00787de8`, up to five |
| A class (`004f90a0`) | 8300 + the entry of a table at `00787e18`, until an empty one |
| A head (`004f9150`) | 7500 + the entry of a table at `00787ee0`, until an empty one |
| A heraldry (`004f8d00`) | [As in its window](pages-steam.md#the-class-and-skill-window) |

### The name in Steam

(`004f62f0`.)

| What | Font or source | Place |
|---|---|---|
| The box | 572 × 242, [that of the questions](message-box.md) | 365, 390 |
| Enter Name For This Hero (5215) | 33 | Centred on 640, line 460 |
| The frame of the name (`004f83e0`) | 266 × 40 | 507, 488 |
| The name and the cursor | 35 | Centred on 640, line 509 |

The keys are [those of the Collector's Edition](#the-name). The name is no wider than 240, and an empty one is asked for again.

**Then the hero is completed**: the points that were put in become part of the attributes, the points left stay with the
hero, the hit points and the mana are worked out, [the skills start at 1](../character-growth.md#making-a-character-in-steam),
the kit is given, and the hero is written to place 0 of `ROSTER.DAT` (0xBABE bytes each).

## The hero on the screen

Both versions draw the model of the hero with [its looks](../monsters-and-items.md#the-looks-of-a-player-character), under a
camera and a light of their own (1.5C `004e2d40` and `004e2890`, Steam `004fcd90` and `004fc8c0`). Every change of the skin
and the hair shows at once, and the player cannot turn the hero.

**The hero stands at ease.** It plays one animation without end, number 0 of its body type (`PCHM_Idle_DEFAULT` for a human
man). The screen loads no other (1.5C `004e2c60`, Steam `004fccb0`).

The hero does not wear the kit. The body has a fixed set of clothes, which are textures (`004e2a00`, Steam `004fca30`): armour
of kind 2 on four of [the five parts](../monsters-and-items.md#the-textures-of-a-player) and of kind 0 on the third. One model is
put on its head, the hair of its looks or what that race has there (`004da3c0`, `004e2b10`). Nothing else is attached.

Lengths are in world units, and angles in 1,024 to the full turn. The camera stands at the origin.

| | Collector's Edition | Steam version |
|---|---|---|
| The camera looks down by | 30 | 13 |
| [The zoom](../camera.md#the-zoom) | 1.6 | 1.3 |
| The feet: ahead | 3,705 | 2,810 on a screen of 5:4, and 648 × (0.8 − H / W) / 0.2 more on another |
| Below | 946 | 1,008 |
| To the side | To the left, by the body type, below | 675 to the right |
| Turned to | 512, towards the camera | 567 |
| The light: place | 1,024 to the left, 1,552 above, 1,440 ahead | The same |
| Its colour and range | 255, 240, 224; 65,536 | The same |
| The feet on the screen | About 303, 333 | About 871, 779 |

| Body type | 30 | 32 | 33, 76 | 49, 66, 75 | 64 | 65 |
|---|---|---|---|---|---|---|
| To the left | 738 | 746 | 727 | 748 | 747 | 739 |

The places on the screen are worked out from the numbers above. The Collector's Edition has other numbers for four larger
screen modes. They keep the hero as large, in pixels, and at the same pixels from the upper left corner.

## The choice of a heraldry in play

The instruction [`heraldry(n)`](../npc-scripts.md) of an NPC's script opens it, with an offer of rank n: 1 or 2. Nothing else does.
It gives one heraldry and costs nothing. The script does not wait for the choice.

**The offer** (`004d8840`, Steam `004f4a10`) is the same in both versions. A heraldry that the player has is left out. When
nothing is left, no window opens and the script goes on.

| When | Offered |
|---|---|
| Always | 11 |
| Quest value 22 is not 0 | 0, 6, 9 |
| Quest value 2 is not 0 | 1, 7, 10 |
| Quest value 9 is not 0 | 2, 7, 8 |
| Quest value 39 is not 0 | 3, 4, 9 |
| Quest value 60 is above 0 | 13 |
| Quest value 57 is above 0, and 46 above 1 | 5 |
| Quest value 57 is above 0, and 18 above 3 | 12 |
| Rank 2, and quest value 23 above 1 | 14 |
| Rank 2, and quest value 28 above 1 | 15 |
| Rank 2, and quest value 33 above 1 | 16 |
| Rank 2, and quest value 40 above 1 | 17 |

Rank 0 is the offer for a new hero: 0 to 4. What each does is in [the heraldries](../character-growth.md#the-heraldries).

### In the Collector's Edition

(`004e8380`.) The conversation opens it as a page over its own, and goes on when it closes. With x = W − 347 and y = H − 240:

| What | Place |
|---|---|
| The frame of a description, 143 × 190 | x, y |
| The icon i | x + 16 + 31 × (i mod 5), y + 15 + 40 × (i / 5) |
| The text of the heraldry under the pointer (`004eb620`) | x − 6, y − 95. The page below is cleared behind it: 355 × 93 at x − 16, y − 105 |

- The pointer starts at x + 140, y + 55.
- **A click on an icon takes the heraldry and closes the page.** There is no question.
- No key closes it, not even Escape. Besides the choice only leaving the play or the segment does. Then nothing is given,
  and only the script can offer it again.

### In Steam

(`00503430`, opened by `004c4bd0`.) It is a window over the running game, drawn by the loop of play (`00453d80`).

| What | Font or source | Place |
|---|---|---|
| The window | 448 × 323 from 0, 0 of the texture 23 | 416, 241 |
| New Heraldry (5258) | 31 | Centred on 568, line 260 |
| Choose New Heraldry (5260) | 33 | Centred on 568, line 301 |
| The icon i | As on [the panel](#the-panel), the chosen one from 184 lower | 474 + 34 × (i mod 6), 335 + 43 × (i / 6) |
| The button Done (5259) | That of the panel | 492, 491 |
| Its caption | 47, or 38 under the pointer | Centred on 575, line 517 |

- The first heraldry of the offer is chosen when it opens. A click on an icon chooses another, and the pointer on one shows
  its text.
- **Done takes the chosen one and closes the window** (`004551c4`). It is the only thing that closes it: the cross in its
  corner is only drawn, and Escape, the end of the conversation and a load leave it open.
- While it is open [the popup of a quest and the text of an item](quests.md) are not drawn, and the heraldries in the
  window of the classes have no text under the pointer.

## Where the versions differ

| Part | In a game of the other version |
|---|---|
| The screen of the Collector's Edition | Not for Steam's rules: it spends thousands of points on skills and attributes alike, and has no place for points that can be taken back |
| The screen of Steam | Not for a game of the Collector's Edition: it cannot spend points on skills, and its art is not there |
| The page of a heraldry | Could show Steam's offer, which is the same |
| The window of a heraldry | The art is not in an install of the Collector's Edition |

## What a saved game must keep

Race, sex, class, hand, skin, hair style, hair colour, name, attributes, skills, the points that are left and the
heraldries. The screen itself keeps nothing else. A window of a heraldry that is open in Steam is not in a saved game.
[The engine saves the offer.](#the-heraldry-in-play)

## What this engine does

**Each version has its own screen**, [that of the Collector's Edition](#the-screen-of-the-collectors-edition) or
[that of Steam](#the-screen-of-steam). `ui::NewCharacterPages` (`engine/ui/new_character_pages.h`) and
`ui::SteamNewCharacter` (`engine/ui/steam_new_character.h`) draw them and say what answers a press. What the player asks
for is done in `game/ui_new_character.cpp`, for both by the same functions where the versions agree. The screens are as in
the games, but for these:

- There is no main menu, no film and no file of heroes yet. So the program opens the screen first of all. In Steam that is
  with a new hero to make and its points drawn. In the Collector's Edition it is step 0, where a hero that was made is
  there until the program ends.
- EXIT, Escape and the cross open the saved games. In Steam that is [the screen that loads
  one](menus.md#the-menu-in-play-here), and MAIN MENU there leads back, with the choices as they were. In the Collector's
  Edition it is a plain list, and Escape leads back to step 0. Without any saved game the screen closes, and the play goes
  on as the human Fighter that it began with.
- The play stands still meanwhile.
- The screen reads its art when it opens, and the models are in memory from the start. Another race is there in the next
  frame: loading it takes 1 to 3 ms.
- Each press on the arrow of the hand gives the other hand, also after another race.

`rules::rolled_attribute_points` draws the points of Steam. What the player chooses and buys is in `rules::Choice`, and
`rules::new_character` makes the hero of it. `rules::unfinished_character` is the same without the kit of the class, for
what the Collector's Edition shows from step 1 on. `rules::Growth` says what a point costs there, as in play.

The Collector's Edition draws its two halves with `ui::CharacterPage` and the bar with `ui::StatusBar`, the same as in
play.

**The skin `plain` has a plain window.** `Ui::show_character_creation` (`game/ui.cpp`) asks for the name, the race, the
sex, the hand, the skin, the hair style, the hair colour, the class and the heraldry. The points are spent in play. The
saved games are listed in the same window.

- `rules::hair_styles_of` gives the number of hair styles of a race and sex, 0 for a race without hair, and
  `rules::first_look` the look that a new hero starts with.
- `scene::HeroFigure` draws [the hero](#the-hero-on-the-screen) for both versions, straight over what the screen shows, and
  `scene::steam_hero` and `scene::collectors_hero` give the camera and the place. The second keeps the hero at its pixels on
  a screen of any size. The plain window does not show the hero.
- `rules::offered_heraldries` gives [the offer](#the-choice-of-a-heraldry-in-play) of a rank. All three show that of
  rank 0.

### The heraldry in play

**What the player sees.** The choice has the skin of the conversation: `ui::HeraldryPage` in place of the conversation,
`ui::SteamHeraldryWindow` over the play, or a plain list. There is no way to decline. `game/ui_heraldry.cpp` loads and
shows all three.

- The page and the plain list have the mouse and all keys. In a game of the Collector's Edition the play stands still
  behind them.
- Steam's window leaves the keys to the play. The pointer is free for as long as the window is open, also after the end
  of the conversation, so that the player can always reach Done.
- When the same script shows a quest, the page of the Collector's Edition for it comes before the choice, and the popup of
  Steam after it. Steam's menu hides the window for as long as it is open.
- Only the program of the Collector's Edition names the icons of its page. A game of Steam without the folder of that
  version shows Steam's window in both skins.

**The offer.** `simulation::NpcScript` writes the rank into `Character::heraldry_offer`, when something is left to offer,
and goes on with the script. `Play::offered_heraldries` lists the offer, and `Play::take_heraldry` adds the heraldry and
ends the offer. An offer that comes before the choice is made replaces the rank.

**A difference from both versions.** The offer is a part of the character, and [a saved game keeps
it](../../formats/engine-saves.md). A change of the segment, a save or a load does not lose it: the choice is open again
after a load when the loaded character has an offer, and closes when it has none.

The pointer does not move to its place on the page.

## Open points

- Whether a player in Steam can always reach the pointer to press Done, once the conversation has ended, was not tried.
- No place or colour was compared with the running games.
