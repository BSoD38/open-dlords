# Options, keys and help

This page is about the screens where the player sets the options and the keys, in both versions. It also covers the two
small pages that only the Collector's Edition opens in play: the settings of the mouse, and the help. What each option
does in the game, and the files that keep them, are in [configuration](../../formats/configuration.md). How a part of
the interface is built is in [the UI](README.md).

**Source:** the code of both versions and the bitmaps; not compared with the running games.

| | Collector's Edition | Steam version |
|---|---|---|
| Opens from | The main menu alone | The main menu alone |
| Pages | Settings, and keys | The same |
| Options | 20: 9 choices and 11 sliders | 22: 11 choices and 11 sliders |
| Keys | 30 commands, each with two keys | 30 commands with two keys, but [7 of them cannot be reached](#the-keys-in-steam) |
| A change | Applies at once and is written to the files at once | The same |
| Undo | None. DEFAULTS sets everything back to what the game ships with | The same |
| The mouse in play | [A small page](#the-page-of-the-mouse) with its own key | None |
| Help in play | [Ten pages of text](#the-help-page) | The pages are in the program, but nothing opens them |

Positions of the Collector's Edition are in pixels of a screen of 800 × 600, and a text is placed by its upper edge.
Positions of Steam are in [the layout of 1,280 × 1,024](drawing.md#size-on-the-screen), and a text stands on the line
that is given. Numbers in the columns "Text" are those of `D6STRING.DAT`.

## How the options work

- **A choice** has an arrow at either side. In the Collector's Edition it stops at its first and its last value. In
  Steam it goes round, except for the resolution, which stops.
- **A slider** goes from 0 to 100. The player drags the thumb. The bitmaps show an arrow at either end, but a click
  there, or on the rail, does nothing in either version.
- **Everything applies at once.** In the Collector's Edition also while the thumb moves. In Steam a slider applies when
  the thumb is let go, and the volumes and the gamma also while it moves.
- **Every change writes both files**, the options and the keys (`gameopt.dat` or `config.dat`, and `default.kbd`).
- **The resolution waits.** The main menu and the options of the Collector's Edition are always 800 × 600, and the new
  size comes with the next game. Steam wants a restart, and says so in a tooltip (5289) while the pointer is on one of
  its arrows.
- **A volume is heard.** When its thumb is let go, the game plays a sound of that kind: 431 for the master volume and
  the effects, 698 for the speech and 503 for the ambient sounds. The music is heard anyway. The Collector's Edition
  plays nothing if the value did not change while the thumb was held.
- **DEFAULTS** sets every option of the page back, the resolution too: 800 × 600, and in Steam 1,280 × 1,024.
- The Collector's Edition does not apply the difficulty and the encounters for a player who has joined a network game.
- In Steam the keys of JUMP close the screen. Escape does so only when no command has it: SAVEGAME & QUIT MENU has it
  from the start, and takes the press first (read in the code, not tried). In the Collector's Edition no key does
  anything, except while a key is being set.

The game remembers which of the two pages was open last, until the program ends.

## Every option

The effects are short here: [the tables of the files](../../formats/configuration.md#options) have them in full.

| Option | Text | Values | Default 1.5C | Default Steam | What it does |
|---|---|---|---|---|---|
| MONSTER DIFFICULTY | 4018 | Easy, normal, hard. Steam: novice, normal, advanced, elite | Normal | Normal | [How strong monsters are](../statuses.md#difficulty-and-monster-strength) |
| RANDOM ENCOUNTERS | 4019 | Less, normal, more | Normal | Normal | How often monsters appear around the player |
| TARGET CONE | 4062 | On, off | Off | On | Shows a cone over the head of whoever is ahead of the player |
| COMPASS | 4063 | On, off | On | – | Shows [the compass](hud.md) |
| SCREEN RESOLUTION | 4025 | 1.5C: 800 × 600, 1024 × 768, 1280 × 1024, 1600 × 1200, 2048 × 1536. Steam: every mode of the display from 800 × 600 up, with its refresh rate | 800 × 600 | 1,280 × 1,024, 60 Hz | The display mode |
| GAMMA COLOR & BRIGHTNESS | 4026 | 0 to 100 | 25 | 25 | The gamma of the whole screen, 0.5 to 4. 25 is 1 |
| SHADOWS | 4027 | On, off | On | On | The shadows of creatures and objects: *inferred from the name* |
| VIEW DISTANCE | 4028 | 0 to 100 | 50 | 50 | [Nothing](../../formats/configuration.md#gameoptdat-collectors-edition), in either version |
| TREE & GRASS DETAIL | 4040 | 0 to 100 | 100 | 100 | Nothing, in either version |
| TOON SHADER | 4024 | On, off | – | Off | Draws the models like a cartoon: *inferred from the name* |
| MOUSE X SENSITIVITY | 4020 | 0 to 100 | 50 | 50 | [How far the mouse turns the player](../../formats/configuration.md#the-mouse) |
| MOUSE Y SENSITIVITY | 4021 | 0 to 100 | 25 | 50 | The same, up and down |
| MOUSE X INVERT, MOUSE Y INVERT | 4022, 4023 | On, off | Off | Off | Turns the direction round |
| MOUSE Y AXIS LOCK | 4024 | On, off | Off | – | The mouse does not look up and down, except while it swings the camera |
| CAMERA SMOOTHING | 4064 | 0 to 100 | 50 | 50 | [How fast the camera follows](../camera.md#following-the-player). [Nothing](../camera.md#the-two-versions) in Steam |
| POINT&CLICK MODE | 4063 | On, off | – | Off | The pointer is free while the player plays |
| SHIELD BLOCK MODE | 4065 | On, off | – | On | In point-and-click mode, whether the right button raises the shield: *inferred* |
| AUTO-SWAP MELEE/RANGE WEAPON | 4069 | On, off | – | Off | An attack picks the melee or the ranged weapon by itself |
| MASTER SOUND VOLUME | 4029 | 0 to 100 | 100 | 100 | |
| SOUND EFFECTS, MUSIC, SPEECH, AMBIENT | 4030 to 4033 | 0 to 100 | 100, 75, 100, 100 | 100, 50, 100, 100 | |

Texts 4024 and 4063 are used for different options in the two versions.

Steam has these words for the values, in the order of their numbers in the options file, from 0 on:

| Option | Words |
|---|---|
| Monster difficulty | NOVICE 4002, NORMAL 4003, ADVANCED 4004, ELITE 4068 |
| Random encounters | LESS 4005, NORMAL 4006, MORE 4007 |
| Every option that is on or off | OFF 4008, ON 4009 |
| Screen resolution | None: the program writes `1280x1024 60Hz` |

## The keys

Each command has two keys. The player clicks on one of its two fields, a box asks for a key, and the next key that is
pressed is taken.

- **Backspace aborts**, and the command keeps its key. It is the only way out of the box, and the mouse does nothing
  meanwhile.
- **A key that another command has is taken from it, without a question.** The other command may have no key then.
- **No field can be emptied** in any other way.
- **Only these keys are taken:**

| | Collector's Edition | Steam version |
|---|---|---|
| Letters, Tab, Space, Return, Escape, Shift, Control, Alt, the arrows, the six keys above them, the number pad | Yes | Yes |
| / \ ~ , . [ ] ; ' | Yes | Yes |
| F1 to F12, and - and = | Yes | No: [the quick slots](quick-slots.md) have them |
| 9 and 0 | Yes | No, the same |
| 1 to 8 | No: the quick keys have them | No |
| Caps Lock | No | Yes |
| Backspace and the buttons of the mouse | No | No |

- **When a key is bound.** The Collector's Edition binds the keys when the player goes back to the settings or leaves.
  It clears every key first, so a key that the file gave to a command which is not on the page is lost. Steam binds and
  writes each key at once. DEFAULTS gives all commands the keys that the game ships with, in both versions.

[The commands with their labels and their keys](../../formats/configuration.md#commands) are listed on the page about
the configuration. The page shows them in this order:

| | Commands, by the number of their text |
|---|---|
| Collector's Edition, left | 4200 to 4215, from FORWARD to QUICK WEAPON |
| Collector's Edition, right | 4216 to 4229, from FAST MAGIC MENU to VIEW DISTANCE OUT |
| Steam | 4200 to 4203, 4206 to 4208, 4216, 4209 to 4213, 4215, 4217, 4214, 4218, 4219, 4223, 4220, 4221, 4226, 4222 |
| Steam, out of reach | 4232, 4224, 4225, 4227 to 4230 |

### The keys in Steam

The page has room for 23 commands, and the table of the program has 30. The bitmap of the page shows a scroll bar, but
the page always starts at the first command and nothing moves it. So CENTER VIEW, both MAP ZOOM, both ZOOM and both VIEW
DISTANCE keep their keys, unless the player edits `default.kbd`.

The program has what a working scroll bar needs: two arrows that are lit (records 191 and 192) and a thumb (record 193).
It uses none of them.

While the box asks for a key, the keys still run their commands. So a key of JUMP closes the screen instead of being
taken (read in the code, not tried).

## The screen of the Collector's Edition

The backdrop is `savegfx/dl_blank.bmp`, the castle gate of [the main menu](main-menu.md) without its moving parts. The
other bitmaps are in `savegfx/` too. In the boxes and the buttons, pure green is transparent. Every arrow, button and
field makes [sound](../audio.md#interface) 23, an arrow also when its choice is already at the end. A thumb is silent.

**The buttons** are 93 × 23 at 357, with the word in the font of slot 5.

| y | On the settings | On the keys |
|---|---|---|
| 302 | KEYBOARD (4044, `conf_keybd.bmp`) | SETTINGS (4045, `conf_settings.bmp`) |
| 332 | DEFAULTS (4043, `conf_defaults.bmp`) | The same |
| 362 | EXIT (4052, `sr_exit.bmp`) to the main menu | The same |

Three lines are centred on 405 below them: the title at 531 in the font of slot 7 (4034 or 4037), and two hints at 557
and 569 in the font of slot 6 (4035 and 4036, or 4038 and 4039).

### The choices

The label is in the font of slot 6, and the value in the font of slot 1, 6 below y. Both are centred on the column
"Centre". The box is `conf_opboxL.bmp` (145 × 21) or `conf_opboxS.bmp` (101 × 21), at 2 left of the left arrow and 1
above y. It has the arrows in it, and it is drawn over the label. An arrow can be clicked on 20 × 20 pixels.

The words of the values are texts too. The left arrow goes towards the first:

| Option | Texts of its values |
|---|---|
| Monster difficulty | 4002 to 4004: EASY, NORMAL, HARD |
| Random encounters | 4005 to 4007: LESS, NORMAL, MORE |
| Screen resolution | 4010 to 4014 |
| All the others | 4008 and 4009: OFF, ON |

| Option | Left arrow | Right arrow | y | Centre | Label at | Box |
|---|---|---|---|---|---|---|
| Monster difficulty | 81 | 203 | 151 | 150 | 136 | L |
| Random encounters | 81 | 203 | 196 | 150 | 182 | L |
| Target cone | 46 | 124 | 243 | 94 | 228 | S |
| Compass | 160 | 238 | 243 | 208 | 228 | S |
| Mouse X invert | 46 | 124 | 383 | 94 | 368 | S |
| Mouse Y invert | 160 | 238 | 383 | 208 | 368 | S |
| Mouse Y axis lock | 81 | 203 | 429 | 150 | 414 | L |
| Screen resolution | 577 | 699 | 151 | 647 | 136 | L |
| Shadows | 542 | 622 | 243 | 590 | 228 | S |

### The sliders

The rail is `conf_sliderL.bmp` (214 × 22) or `conf_sliderS.bmp` (122 × 22). The thumb is a skull,
`HSLIDERSKULL` (10 wide). Its left edge is at the start of its way, plus the value times the width of the way over 100,
rounded. While it is dragged, it keeps its distance to the pointer.

The number lies over the thumb, in the font of slot 1. It is 1 below the y of the thumb, and centred on the middle of
the way plus 5, half of the thumb. The gamma shows its factor there, with two decimals.

| Option | Centre of the label, y | Rail | Way of the thumb: from, width, y |
|---|---|---|---|
| Mouse X sensitivity | 150, 274 | L at 44, 288 | 59, 174, 294 |
| Mouse Y sensitivity | 150, 321 | L at 44, 335 | 59, 174, 341 |
| Camera smoothing | 150, 460 | L at 44, 475 | 59, 174, 481 |
| Gamma | 652, 182 | L at 540, 197 | 555, 174, 203 |
| View distance | 652, 274 | L at 540, 288 | 555, 174, 294 |
| Tree & grass detail | 652, 321 | L at 540, 335 | 555, 174, 341 |
| Master volume | 652, 368 | L at 540, 383 | 555, 174, 389 |
| Sound effects | 582, 414 | S at 522, 429 | 537, 82, 435 |
| Music | 714, 414 | S at 654, 429 | 669, 82, 435 |
| Speech | 582, 460 | S at 522, 475 | 537, 82, 481 |
| Ambient | 714, 460 | S at 654, 475 | 669, 82, 481 |

### The page of the keys

Two columns have 16 rows each, 22 pixels apart. The last two rows on the right are empty.

| What | Left column | Right column | First row at |
|---|---|---|---|
| The label, in the font of slot 6, ends at | 145 | 644 | 165 |
| The box `conf_keybox.bmp`, 137 × 21 | 148 | 646 | 160 |
| The first key and the second key, in the font of slot 1 | 173, 221 | 672, 720 | 167 |
| Where a click sets the first key, and the second, 20 × 20 | 150, 264 | 649, 763 | 161 |

The box that asks for a key is `keydlg.bmp`, 196 × 128 at 299, 284. Four lines are centred on 403: the command at 305 in
the font of slot 11, then texts 4015, 4016 and 4017 at 344, 358 and 372 in the font of slot 13. No button and no field
answers while it is open.

## The screen of Steam

The backdrop is that of [the main menu](main-menu.md#the-main-menu-of-steam). All texts have the colours of their font,
which is gold for 31 and 33 and white for the others.

| What | Settings | Keys |
|---|---|---|
| Panel | Texture 30, `DL2012_Config_1280x1024_RM_V03.bmp`, record 184: 1258 × 482 at 0, 108 | Texture 31, `DL2012_Keyboard_1280x1024_RM_V02.bmp`, record 190: 617 × 754 at 340, 108 |
| Title, font 41 | OPTIONS (4045) centred on 635, line 78 | KEYBOARD (4044) |
| Headings, font 38 | GRAPHICS (4010) centred on 155, line 162. GAME (4011) on 640, line 127. SOUND (4012) on 1125, line 162 | Action (4066) begins at 400 and Key (4067) at 686, line 140 |
| Tops of the three buttons | 598, 648, 698 | 870, 920, 970 |
| Words of the buttons | KEYBOARD (4044), DEFAULTS (4043), MAIN MENU (4054) | OPTIONS (4045), DEFAULTS, MAIN MENU |

- **The buttons** are the first three [of the main menu](main-menu.md#what-is-drawn-in-steam), drawn at 556. The word is
  centred on 640, 24 below the top, in font 31, and in font 32 under the pointer.
- **Labels** are in font 33, and values, numbers and keys in font 34.
- **Capitals.** The title, the words of the buttons, the resolution and the names of the keys are as the program has
  them. In all other texts only the first letter of a word is a capital.
- **Arrows** are in the bitmap of the panel. Under the pointer record 187 (left) or 188 (right) lies over one, 26 × 19.
  The same rectangle takes the click.
- **The tooltip** of the resolution has its middle at about 640 and its lower edge at 829.
- The arrows and the fields of the keys make [sound](../audio.md#interface) 23. The buttons are silent.

### The choices of Steam

The label stands 12 above y and the value 12 below it. Both are centred, the value 2 further left.

| Option | Left arrow | Right arrow | y | Centre |
|---|---|---|---|---|
| Monster difficulty | 417 | 557 | 164 | 500 |
| Random encounters | 697 | 837 | 164 | 780 |
| Point&click mode | 447 | 527 | 234 | 500 |
| Shield block mode | 587 | 667 | 234 | 640 |
| Target cone | 727 | 807 | 234 | 780 |
| Auto-swap | 587 | 667 | 289 | 640 |
| Mouse X invert | 517 | 597 | 474 | 570 |
| Mouse Y invert | 657 | 737 | 474 | 710 |
| Screen resolution | 74 | 214 | 234 | 157 |
| Shadows | 34 | 114 | 514 | 87 |
| Toon shader | 174 | 254 | 514 | 227 |

### The sliders of Steam

The way of the thumb is 163 wide. The thumb is record 189, 31 × 28, and lies 4 below y. The player takes it on a
rectangle of the same size that begins at y. The label stands 5 above y. The number stands 21 below y and moves with the
thumb, centred on 13 right of its left edge. The gamma shows its factor there, with two decimals.

| Options | Start of the way | y | Centre of the label |
|---|---|---|---|
| Mouse X sensitivity, mouse Y sensitivity, camera smoothing | 544 | 356, 411, 521 | 640 |
| Gamma, view distance, tree & grass detail | 61 | 296, 366, 436 | 157 |
| Master volume, sound effects, music, speech, ambient | 1028 | 226, 296, 366, 436, 506 | 1124 |

### The keys of Steam, as drawn

Row n stands on line 169 + 30 × n. The label begins at 400, and the keys are centred on 703 and 799. A click sets a key
on 94 × 26 pixels at 657 or 753, from 152 + 30 × n.

The box that asks for a key is record 62 of texture 13, 572 × 242 at 365, 391. Its four lines are centred on 640: the
command in font 34 on line 445, and texts 4015, 4016 and 4017 in font 33 on lines 491, 511 and 531. The three buttons of
the page are gone while the box is open.

## The page of the mouse

Only the Collector's Edition has it. It opens in play with the command MOUSE MENU (V). The same key closes it, and so do
Escape, the keys of JUMP and the button at its corner. Like any page it holds [the
creatures](message-box.md#what-pauses-while-a-box-or-page-is-open). What it sets applies and is written when it closes.

The page is `interface/MOUSEPAGE_V2.BMP`, 350 × 221, in the middle of the screen. Positions are from its corner. Behind
it is a black rectangle of 308 × 146 at 24, 65, half transparent (alpha 128 of 255).

| What | Text | At |
|---|---|---|
| The title, in capitals | 5059 | Centred, 36 |
| MOUSE X SENSITIVITY with its number | 5060 | 56, 74 |
| Its slider: left arrow, thumb, right arrow | | 41, 87; from 56 over 233 pixels, 93; 301, 87 |
| MOUSE Y SENSITIVITY with its number | 5061 | 56, 117 |
| Its slider | | The same places, at 130 and 136 |
| MOUSE Y LOCK: ON or OFF | 5062, 5064, 5065 | 42, 165 |
| MOUSE INVERSE Y-AXIS: ON or OFF | 5063 | 42, 182 |
| The button that closes the page, 26 × 22 | | 314, 20 |
| `REDXGLOW`, 20 × 20, while the pointer is on that button | | 316, 21 |

- **The sliders.** An arrow changes its slider by 1, and is lit for 200 ms after the click. The thumb follows the
  pointer as long as the button is held.
- **The last two lines.** A click turns the line on or off. It answers over the width of its text, 12 pixels high.
- **The font** of all texts is that of slot 13. A line has the font of slot 11 while the pointer is on it. The line over
  a slider has it while the pointer is on the thumb or on an arrow, and while the thumb is dragged.
- **The page is silent**, and it puts the pointer [at a place of its own](hud.md#where-the-pointer-appears).

These are four of the options of the main screen. X invert and the camera smoothing are not on this page.

The command Y-AXIS LOCK (Z) turns the lock on and off without the page, and [the message
bar](notices.md#the-message-bar) shows "CAMERA Y LOCK ON" or "CAMERA Y LOCK OFF" (3021 with 3022 or 3023). The command
does not write the options file, and does not change the stored option either. So the lock is back at its old value when
the page of the mouse opens next, and when the game starts again. While the page is open, Z changes its line.

## The help page

The command HELP DISPLAY (?) opens it. **It also opens by itself when a new game begins.** It has ten pages of text:

| What | Does |
|---|---|
| A left click, the keys of FORWARD and of LOOK LEFT | Goes back a page, and stops at the first |
| A right click, the keys of BACKSTEP and of LOOK RIGHT | Goes on a page, and stops at the last |
| ? again, Escape, the keys of JUMP | Closes the help |

The pointer is hidden while the help is open. The text says PageUp and PageDown, but the keys of LOOK UP and LOOK DOWN
do nothing here.

The help has [the frame of a description](item-description.md#the-frame-in-the-collectors-edition) without its title,
black behind the text. The frame is 600 × 290 and begins 316 left of the middle of the screen, at 64. The text is in the
font of slot 13, 300 left of the middle, from 80 down, 15 pixels to a line. Each page begins with text 6000, which says
how to turn the pages, and an empty line.

| Page | Texts | About |
|---|---|---|
| 1 | 6002 to 6013 | Looking around and moving |
| 2 | 6015 to 6025 | Special keys, jumping and climbing, items and switches |
| 3 | 6026 to 6035 | The page of the character, experience |
| 4 | 6036 to 6048 | Armour and weapons, the quick weapon |
| 5 | 6049 to 6059 | Using items, making a spell ready, the quick keys |
| 6 | 6060 to 6071 | Attacking, blocking, casting |
| 7 | 6072 to 6081 | The combos |
| 8 | 6082 to 6087 | Talking |
| 9 | 6088 to 6099 | Saving and quitting, the camera |
| 10 | 6100 to 6108 | Being revived |

The texts name the keys that the game ships with. They stay the same when the player changes a key.

If the first help page of a game opens in segment 35, another text comes first: the story of a Druid Castle and its
staff, written in the program. A new game starts on the overworld, which is segment 0, and the help opens at once there.
So nobody sees this text. It may be left from a demo: *a guess*.

## Using one version's pages in the other

| Part | In a game of the other version |
|---|---|
| The settings of the Collector's Edition | No place for the elite difficulty, point-and-click, shield block, auto-swap and the toon shader. A Steam install has the art |
| The settings of Steam | No place for the compass and the Y axis lock. Its art is not in an install of the Collector's Edition |
| The keys of either version | The rows are only a list of texts and commands, so either page can list the commands of the other. The labels are those of the install |
| The page of the mouse | Fits both, with Steam's own default of 50 for Y |
| The help | Only for the Collector's Edition: a Steam install has the texts too, but they name keys that Steam does not have |

## What this engine does

Options in the main menu opens the page of the settings or the page of the keys, in the look of the version in play. A
game of the Collector's Edition also has the page of the mouse and the help, with their three keys. The key Pause opens
[a plain window](../../playing.md#settings) at any time. What changes on any of them is written to
[`settings.json`](../../formats/configuration.md#what-this-engine-does).

**The page of the settings and the page of the keys** are the role `options` of [the UI](README.md), with a part for
each version. Each part shows only a game of its own version. The plain part is the window that Pause opens, which does
not have the keys. KEYBOARD leads from the settings to the keys, and SETTINGS or OPTIONS leads back. Options in the main
menu opens the page that was open last, as in the game. EXIT, MAIN MENU and Escape lead from both pages to the main
menu.

On the page of the settings:

- **A change applies at once**, also while a thumb moves. The file is written when the thumb is let go.
- **A volume is heard**, as in the game: its sound plays when the thumb is let go at another value, in both versions.
- **What does nothing here is grey** and does not answer: the gamma, the shadows, the toon shader, the view distance,
  the tree & grass detail, point-and-click, the shield block and the auto-swap, and in Steam also the camera smoothing.
- **The difficulty and the encounters** hold from the next game that is begun or loaded.
- **The resolution** is the size of the window, or the display mode with `fullscreen`, and it changes at once. The page
  offers the sizes that the display has, from 800 × 600 up, and the present size. It shows no refresh rate.
- **DEFAULTS** sets every option of the page to what the version ships with, the grey ones too, and the size of the
  screen to this engine's own default of 1,280 × 720. An option that is not on the page stays.
- **MORE is not in the game.** It opens the plain window over the page, for [the settings that have no
  place](#settings-without-a-place) on it.

On the page of the keys:

- **A click on a field opens the box** that asks for a key. The next key that goes down is the new key, and it does
  nothing else, whatever it is the key of.
- **Backspace and Pause close the box** without a change. Escape can be given to a command. A key that no command can
  have leaves the box open.
- **Another command that had the key loses it.** The page then names that command and the key, until the next click: in
  Steam below the title, and in the Collector's Edition in place of the last line below the buttons. It names only a
  command that has a row. The original says nothing.
- **A change applies at once** and is written to the file.
- **DEFAULTS** sets the keys that the version ships with, also for the actions without a row. The options stay.
- **Escape leads back** when no box is open, also when it is the key of a command.
- **The command of the menu keeps its last key**, which the original lets go. Nothing else opens the menu in play. So
  when another command is to take that key, the box closes without a change, and the page says that the menu needs the
  key. Once the menu has a second key, it can lose the first.

`game/ui_options.cpp` opens both pages, keeps their values the same as `Ui::options_` and `Ui::keys_`, and takes their
changes. They go the same way as those of the page of the mouse, below. `Ui::holds_a_slider` holds the file back, and
`Ui::take_volume_sound` is what the game program plays on the bus of that volume. `Ui::take_the_key_to_bind` gets each
event before the rest of the program does.

**The page of the mouse** is `ui::MousePage` (`engine/ui/mouse_page.h`): what it looks like, what the pointer is on, and
the values until it closes. **The help** is `ui::HelpPage` (`engine/ui/help_page.h`), with the table of its pages.
`game/ui_mouse_help.cpp` opens and closes both. They have no [role](README.md): the art is in every install of the
Collector's Edition, so they look the same with every skin.

- **The keys.** `Controls::action_of` says which action the key of an event has, and `Ui::press_page_key` does what the
  two pages do with it. V and ? open nothing while another window is open, while in the game ? opens the help once that
  window has closed. In a game of Steam the three keys do nothing of this.
- **A change of the page** goes the same way as one of the plain window. `Ui` has the options as the settings have them
  (`Ui::set_options`). Once the page has closed, `Ui::show_settings` returns the settings with its values, and the game
  program applies and writes them.
- **Z writes the lock to the file**, unlike the game, so the lock stays as the player left it.
- **The help of a new game** opens as the game begins (`Ui::begin_the_game`), whatever screen the character was made on.

**The screen of the options of the Collector's Edition** is three parts. `ui::OptionsPage` (`engine/ui/options_page.h`)
is the settings, `ui::KeysPage` (`engine/ui/keys_page.h`) the keys, and `ui::OptionsScreen`
(`engine/ui/options_screen.h`) what both have: the backdrop, the buttons and the lines below. MORE is below EXIT, at
392. On a wide screen the layout of 800 × 600 is in the middle, with black beside it.

- **The parts only draw and say what a click does.** `OptionsPage::State` tells which option has changed and which thumb
  was let go, and the caller applies, writes and plays it. `KeysPage::State` tells which field waits for a key, and the
  caller takes the key. Its `note` takes the place of the last line below the buttons.
- **An option can be unavailable.** It stays on the page, grey, and answers nothing. The original has no such state.

**The two pages of Steam** are `ui::SteamOptionsPage` and `ui::SteamKeysPage` (`engine/ui/steam_options_page.h`,
`engine/ui/steam_keys_page.h`). They share the backdrop, the title, the fonts and the buttons of
`ui::SteamOptionsFrame`. MORE is below MAIN MENU, at 748.

- **The settings.** The state of the page says which option has just changed and whose thumb was let go. Applying and
  writing that is up to the caller. An option that is not available is grey and answers nothing.
- **The keys.** The page gets its rows and says which key waits. Which key is taken, and who loses it, is up to the
  caller. A line under the title can say who has lost a key. The original has no such line.
- **The list of the keys scrolls**, unlike in the original, with the wheel and with the scroll bar that is painted
  there. The bar has a thumb then, which the page of the original lacks.
- **The tooltip** of the resolution is left out, because a new size needs no restart here.

**What the pages of the keys list** is in `game/key_rows.h`, for both versions. `key_commands` has the 30 commands in
the order of the page, each with the number of its label and the
[action](../../formats/configuration.md#what-this-engine-does) of this engine.

- **A command without an action here** keeps its row, grey, and answers nothing. These are REVIVE, CHAT, the automap
  with its zoom, CENTER VIEW and VIEW DISTANCE, and in Steam also POINT&CLICK MODE, SHIELD BLOCK MODE and RUNLOCK.
- **Actions that the original has no command for** come after them, with labels of this engine. The page of the
  Collector's Edition has two rows left: CAST AGAIN and QUICK SAVE. That of Steam scrolls, so it has all of them: also
  QUICK LOAD, turning, blocking, the camera and the 24 quick slots.
- **The names of the keys** are those of the game, such as LSHIFT and PAD_4, because they fit the fields. A key that the
  game has no name for has that of SDL.
- **More keys can be taken** than in the original: 1 to 0, - and =, and F1 to F12 in both versions, because the quick
  slots can have other keys here. Caps Lock, Backspace and the buttons of the mouse are as in the original.
- **DEFAULTS** is `default_keys`: the keys that the version ships with.

| Option of the original | In this engine |
|---|---|
| The five volumes, the compass and the target cone | Work, and are in the window |
| Mouse sensitivity, both inverts | Work as in the version that is played, and are in the window. All but the X invert are on the page of the mouse too |
| Y axis lock, camera smoothing | Work in a game of the Collector's Edition, and are in the window there. The lock is on the page of the mouse too. In a game of Steam they do nothing, as in the original |
| Monster difficulty, random encounters | Work, from the next game on. They are not in the window |
| Screen resolution | Changes `display`, which has the size of the window, or the display mode with `fullscreen`. The size under `options` is not used |
| View distance, tree & grass detail | Do nothing, as in the original |
| Gamma, shadows, toon shader | Are kept in the file and do nothing |
| Point-and-click mode, shield block mode, auto-swap | Are kept in the file and do nothing |

### Settings without a place

These settings of this engine are not on the pages of either version. All but the keys are in the plain window, and the
keys can be changed only in the file:

| Setting | What it is |
|---|---|
| `games` | The folders and the main game. A button opens [the start screen](../../playing.md#the-start-screen) to change them, from the main menu only |
| `display.fullscreen` | A window or the full screen |
| `fixes` | Six [faults of the original](../../original-faults.md#fixed-with-a-setting) that can be fixed |
| `rules` | Whose [rules](../rulesets.md) each of six groups follows |
| `ui` | The skin of all parts, and of each role |
| The keys of `quick_load`, `spellbook` and the quick slots, in the Collector's Edition | Its page has no room for them |

## Open points

- What SHIELD BLOCK MODE does besides the right button was not read, and neither was when AUTO-SWAP takes the ranged
  weapon.

## Addresses

| | 1.5C | Steam |
|---|---|---|
| The screen of the options, with both pages | `00436460` | `005078a0` |
| Draws it | – | `005073c0` |
| Lays out the settings: labels, values, places of clicks | `00435840`, `00435cb0`, `00435520` | `00440ed0`, `00440690`, `004414f0`, `004419a0`, `00441c90` |
| Something drawn for each object that has a light, and only with SHADOWS on | `0046a490` | |
| Drags a thumb | `00433b40` | `00441e80`, `00441f20` |
| Draws the number of a slider | `00433960` | |
| Steps a choice | `00433930` | `00441da0`, `00441de0` for the resolution |
| A slider is let go: the sounds | `00434c80` | `00440440` |
| Applies all options | `00434dd0` | `00441260` |
| The defaults; sets them | `00601e30`, `00434ef0` | `00752848`, `004413c0` |
| Writes the options, and the keys | `004333a0`, `00437c00` | `00440010`, `004443d0` |
| Draws the page of the keys; the places of clicks | `00435e10`, `00435630` | `004424f0`, `004427a0` |
| The commands of the page | `00602558` | `00752e50` |
| The keys that can be taken | `00601e88`, 87 keys | `007528b0`, 72 keys |
| Takes a key from the other commands | `00435ff0` | `00440660` |
| Binds the keys; sets the default keys | `00435280`, `00435330` | `00442180`, `00442250` |
| The page that was open last | `006a3340` | `008bf1bc` |
| The cone over whoever is ahead | `00442700`, `005253d0` | |
| Auto-swap | | `004389d0`, `0041f410` |
| The page of the mouse; draws it; reads and applies its values | `004e9d70`, `004e9860`, `00434a50`, `00434a90` | – |
| The keys as a page reads them: 1 and 11 back, 2 and 12 on, 15 and 16 the buttons of the mouse, 5 Escape, 7 JUMP | `0043dc20` | `004480a0` |
| The command Y-AXIS LOCK | `00415910` | – |
| The help; draws it; the first text and the number of texts of each page | `004e8750`, `004e85a0`, `00658f10`, `00658f38` | `0050a6c0`, `004fd180`, `00789918`, `00789940` |
| Opens the help at a new game | `00444a8c` | – |
| The text for segment 35 | `004e86c0`, `00658f60` | `0050a630` |
| Opens a page in play by its number: 4 the mouse, 5 the help | `004ecf40` | `0050cf00`, where nothing asks for 5 |
