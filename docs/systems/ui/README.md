# The UI

The two versions look very different. The Collector's Edition has full pages and bars, always at the size of their bitmaps.
Steam has an action bar, a minimap, and windows over the running game. This engine can show either one, and the player
can mix parts of both.

What the player sees matches the game: the art, its place and size, and what a click does. How the original draws it
does not matter here.

| Page | What it covers |
|---|---|
| [The UI](README.md) | Roles, parts and skins, and what is still missing |
| [Drawing the UI](drawing.md) | Art, scale, text and fonts |
| [Status bar, player frame and breath meter](player-frame.md) | The player's name, hit points, mana, portrait and breath |
| [Target, compass and mouse pointer](hud.md) | What else is on the screen during play |
| [Notices and combat text](notices.md) | What the player is told about items, experience and hits |
| [Quick slots, action bar and cast bar](quick-slots.md) | Items and spells on keys |
| [Pack, worn gear and character](pages.md) | What both versions' pages share, with links to each |
| [Lock and trap screen](lock-screen.md) | Picking a lock and disarming a trap |
| [Message box](message-box.md) | Questions and errors, and what stands still meanwhile |
| [Menus and saved games](menus.md) | The menu in play, saving and loading |
| [Quest log and letters](quests.md) | The quest log and the text of an item |
| [Conversation](conversation.md) | Talking to an NPC, and what one says in passing |

## What the two versions have

| | Collector's Edition | Steam version |
|---|---|---|
| Art | `interface/`, `mainmenu/`, `savegfx/`, `compass/`, `multigfx/`: 1,753 bitmaps, all but one of 24 bits, most of them one widget each | The same five folders, and `interface_DL2012/` with 134 bitmaps: 84 backdrops of the scenes, of 24 bits, and 50 others, 38 of them of 32 bits, most with several widgets each |
| Largest | `CharpageBG.bmp`, 800×600, the size of screen that the game starts with | Whole screens of 1280×1024, and backdrops of 1920×1080 beside those of 1280×1024 (`_ws` and `_ns`) |
| Text | The [bitmap fonts](../../formats/fonts.md#bitmap-fonts) | The [atlas fonts](../../formats/fonts.md#atlas-fonts) of `Fonts/`, and the bitmap fonts in 17 places |
| Where a widget goes | In the code | In tables of the executable and in the code |

- **A Steam install has the art of both.** Of the 1,753 bitmaps of the Collector's Edition,
  1,751 are in the Steam install under the same name with the same bytes. The two others
  are `interface/inventorypage2H.bmp`, in place of which Steam has `inventorypage2J.bmp`, and
  `mainmenu/DL_MAIN.bmp`, which differs. An install of the Collector's Edition has nothing of
  `interface_DL2012/` and no atlas font.
- **Neither version has a file that says where a widget goes.** The Collector's Edition loads
  each bitmap by its name, the pages at startup (1.5C `00446630`), and draws it at numbers
  that are in the code. The Steam executable does not name the pages of the Collector's Edition any
  more: `INVENTORYPAGE2H`, `TALKPAGE_V3`, `STATPAGE_05` and `MAGICHOTMENU06` are not in it.
- **Steam's table of textures** (steam `007881e8`) has 40 records of 12 bytes: the name of
  a bitmap of `interface_DL2012/`, a kind from 0 to 2, and a group from 0 to 2
  (steam `004f72b0`). Of a group other than 0 only one texture is loaded at a time: loading
  another one releases it.
- **After that table come the records of Steam's pieces**, of six numbers each
  (steam `007883c8`): where the top left corner of a piece goes in the layout, across and
  down, and the rectangle of a texture that the piece is, its left, its top, its width and
  its height. A record does not say which texture: the routine that draws a record
  (steam `004f7e00`) is given the texture and how far to move the piece from its place, and
  another one (steam `004f7a40`) is given the six numbers apart, which is how a bar is cut
  short. Both take the place for the top left corner.

## What the code here does

The UI is made of **parts**. A part shows one **role**, which is what it is for, in one
**skin**, which is whose look it has.

| Role | In `settings.json` | What it is for |
|---|---|---|
| `Vitals` | `vitals` | The name, the hit points, the mana and the death of the player |
| `Notices` | `notices` | What the player has just received, lost, learned or cannot do |
| `OverheadTexts` | `overhead_texts` | What a character says in passing. The plain part shows it over its head, and the games in [a box](conversation.md#the-box-of-a-remark) |
| `Conversation` | `conversation` | A talk with a character |
| `Loot` | `loot` | What is on a body that the player searches |
| `NewCharacter` | `new_character` | The making of a new character |
| `SavedGames` | `saved_games` | The list of saved games |
| `Quests` | `quests` | The quests |
| `Inventory` | `inventory` | What the player carries and wears |
| `Spells` | `spells` | What the player can cast, mix and learn |
| `Character` | `character` | The attributes and the skills, and raising them |
| `Breath` | `breath` | How much breath the player has left under water |
| `Lock` | `lock` | The lock or the trap that the player is at |
| `Compass` | `compass` | Where the player faces |
| `MessageBox` | `message_box` | A question, or an error that the player is told of |

The skins are `plain`, `collectors`, `steam` and `custom`. A plain part is a window of Dear
ImGui, in English, that takes nothing from the game:
[the windows](../../playing.md#the-windows). A custom part has a look of this engine's
own, which neither game has, made of the art of the install.

`ui_parts` in `game/ui_parts.h` lists the parts that are built:

- a plain part for every role but the compass;
- [the status bar](player-frame.md#the-status-bar) of the Collector's Edition for the vitals, in a game of
  either version;
- [the player frame](player-frame.md#the-player-frame) of Steam for the vitals, in a game of Steam;
- the part of the Collector's Edition for the breath, which shows nothing, as that game
  does, in a game of the Collector's Edition alone;
- the breath meter of Steam, in a game of Steam and on the player frame alone;
- [the compass](hud.md#the-compass-here) of the Collector's Edition, in a game of either version;
- the part of Steam for the compass, which shows nothing, as that game does, in a game of Steam
  alone;
- [the lock screen](lock-screen.md#the-lock-screen) of the Collector's Edition for a lock or a trap, in a
  game of either version;
- [the lock screen of Steam](lock-screen.md#the-lock-screen-of-steam), in a game of Steam;
- [the character page](pages-collectors.md#what-the-code-here-does) of the Collector's Edition, in a game
  of the Collector's Edition alone;
- [the pack](pages-collectors.md#what-the-code-here-does) of the Collector's Edition, in a game of the
  Collector's Edition alone;
- [the bags of Steam](pages-steam.md#what-the-code-here-does) for the pack, in a game of Steam;
- the two windows of Steam for the character, in a game of Steam: [the equipment, and the classes and
  the skills](pages-steam.md#what-the-code-here-does);
- [the notices of Steam](notices.md#the-notices-of-steam-here), in a game of Steam;
- [the message box](message-box.md#the-box-of-the-collectors-edition-here) of the Collector's Edition, in a game of either version;
- [the message box of Steam](message-box.md#the-box-of-steam-here), in a game of Steam. It shows the questions. A
  message has the box of the Collector's Edition there too, as in the game;
- [the custom breath meter](player-frame.md#the-custom-breath-meter), in a game of either version.

### Which part shows a role

`ui_skin_of` takes the first of these skins that has a part for the role which can show the
game in play:

1. the skin that the player asks for that role (`ui.parts` of
   [`settings.json`](../../formats/configuration.md#what-the-code-here-does));
2. the skin that the player asks for all roles (`ui.skin`);
3. the skin of the version in play;
4. the skin of the other version;
5. the plain window.

A part can show the game in play when one of these holds:

- it has the skin of the version in play;
- it is marked as showing the rules of either version (`UiPart::either_rules`), and its skin
  is not Steam's. The Steam skin is drawn with art that only a Steam install has.

A custom part is shown only to who asks for it, by 1 or 2: it is the skin of no version.

A part that is drawn on another part (`UiPart::on`) is shown only when that one is: the
breath meter of Steam is on the player frame, so a game of Steam that has another part for
the vitals has the plain line for the breath.

A role that no part can show is not shown. A test keeps every role shown in both versions.

`Ui` in `game/ui.cpp` asks for each role and shows its plain window. The windows that open
one at a time (a new character, the saved games, the quests, what is carried, the spells,
the character) are kept by their role, whatever skin shows them. `OpenWindows`
(`game/ui_windows.h`) has which one is open: [what the pages are built
on](pages.md#what-the-code-here-does). It also has [the message
box](message-box.md#what-the-code-here-does-with-a-box), which opens over them.

### Which parts can be exchanged

The two versions do not play by the same rules, so a part of one version cannot always show
a game of the other. Each part says so itself, with `UiPart::either_rules`, and that is
settled when the part is built, by reading what it shows in the game. What the code here
has of each role already differs between the versions in these:

| Role | What differs by the rules |
|---|---|
| `Character` | The Collector's Edition has one kind of points and shows the price of each raise. Steam has points for attributes apart from those for skills: [character growth](../character-growth.md) |
| `Spells` | Steam has mana. The Collector's Edition mixes potions from reagents: [spells](../spells.md#what-a-cast-takes) |
| `Inventory` | Steam learns a spell from a page that is carried |
| `Quests` | Only Steam's texts have the task of a quest |
| `Lock` | Under Steam's rules each press of BASH adds to the Bash, and the screen of the Collector's Edition has no bar for it: [what an attempt is](../scene-logic.md#the-screen-of-a-lock-or-a-trap) |

## Not as in the game

- The custom breath meter is in neither game.
- The breath meter of Steam is over the place of the portrait on a screen of any size.
  The game has it there only on a screen of 1,280 × 1,024, and
  [out of place](player-frame.md#the-breath-meter-of-steam) on any other.
- In a game of the Collector's Edition neither the breath nor the death of the player
  shows, as in the game.
- The portrait is of the player standing at ease and upright, whatever it does. The game
  takes the pose of the moment.
- The head takes as much of the ring for every body type and on a screen of any size,
  because the camera stands as far off as the head is large. The game has
  [one distance for all](player-frame.md#the-portrait-on-the-player-frame), which cuts the larger heads,
  and it shows less of any head the wider the screen is. Only the perspective still goes
  by the screen.
- The portrait is taken in the frame after the one in which a window changes what the
  player wears, once the scene has dressed the player, and the game takes it two frames
  after. It is taken again when the size of the screen changes, which was not read for the
  game. A player whose model changes with the same gear on keeps the portrait that it had.
- A player without a class has no icon of one on the player frame. The game draws what is
  beside the sheet.
- In a game of Steam nothing but the empty bar of the hit points says that the player is
  dead.
- A name can hold any character, and the game takes one in its own character codes. A
  name with a letter that the font of the game lacks is drawn in
  [the fallback font](drawing.md#the-fallback-font), where the game shows a gap for that letter, or ß
  for ÿ.
- The bars of the status bar go on to their next bitmaps every 76 ms by the clock, whatever
  the frames of the screen.
- The brightness setting does not brighten the art of the Collector's Edition.
- A text in a bitmap font is cut at the edge of the screen, in the middle of a glyph. The
  game stops before the first glyph that would pass the right edge.
- A text in an atlas font that Steam does not filter is sampled at the nearest texel at any
  scale that is a whole number. The game does it only at a scale of 1 on a screen of 1,024
  rows.
- Only a sprite that asks for it is drawn from the mip levels of its texture, so Steam's
  art is coarse on a screen less than half as high as the 1024 it is drawn for.

## Decided

- **The custom parts are kept apart from the parts of the two games**: all the code of a
  custom part is in `engine/ui/custom`, in the namespace `odl::ui::custom`, with tests
  named `ui_custom_*`. The game program has no more of it than the lines that load it,
  move it on and draw it.
- **The engine draws the UI with a kit of its own**, in `engine/ui`: a renderer of sprites,
  text in both kinds of font, and a few widgets. Dear ImGui stays for the tools of
  developers and for the plain parts.
- **Where a widget goes is written here**, in the code of each part, from what the game
  shows. It is not imported from an executable. This is what lets a Steam install show the
  pages of the Collector's Edition, which its executable no longer has.
- **The art is always read from the install.** None of it is in the repository.
- **Each part is drawn in the coordinates of its own version**, fixed to a corner, an edge or
  the middle of the screen. This is what lets parts of both versions share a screen of any
  shape. A part of Steam is scaled as in the game: down by the height of the screen over
  1024, and across by the width of the 4:3 area over 1280, which makes it a fifteenth wider
  than its bitmaps on a screen of 4:3 or wider. A part of the Collector's Edition is scaled
  by the height of the screen over 600, the height of the screen that the game starts with,
  and filtered when that is not a whole number. The game itself never enlarges it, which
  leaves it too small to use on a large screen.
- **The fallback font is Alegreya**, with Alegreya SC where the font of the game is one of
  small capitals. Both are under the SIL Open Font License and have Latin for all of Europe,
  Vietnamese, Greek and Cyrillic. Chinese, Japanese and Korean are left for later. Its
  glyphs are a texture at the size of the font of the game, scaled as that font is; drawing
  them from their outlines, sharp at any size, is a later improvement.
- **A text is in the fallback font as a whole or not at all**, and never one glyph of it
  among those of the game.
- **Either [screen of a lock or a trap](lock-screen.md) works under the
  rules of either version.** Its button BASH does what the rules of the game say: the
  player tries by itself under those of the Collector's Edition, and each press adds to the
  Bash under Steam's. The bar of Steam's screen stays empty under the rules of the
  Collector's Edition.

## Not there yet

- The widgets, and every part that is not a plain one, but for the status bar, the player
  frame, the compass, the two lock screens, the two message boxes, the pack and the character page
  of the Collector's Edition, the bags, the two windows of the character, the cast bar and the
  notices of Steam, and the custom breath meter.
- The rest of the player frame of Steam: the frame of another creature and the entries of
  the other players.
- A custom part as a mod by itself, written against an API for scripts, in Lua or the
  like. Until the engine has one, a custom part is code of the engine.
- Settings for how the UI is scaled: stretched across as in Steam's game, or not.
- Of [the fallback font](drawing.md#the-fallback-font): Chinese, Japanese and Korean, which Alegreya
  does not have, and glyphs drawn from their outlines, sharp at any size. It has one weight
  for each of its two styles, whatever the weight of the font of the game.
- The plain windows are drawn by Dear ImGui in a font of its own, without the fallback
  font: the box where a name is typed does not show the letters that this font lacks. The
  name itself keeps them.
- Roles that are still to come: the quick actions (the hot menu, the action bar), the
  minimap, the map, the shop, the text of an item, the main menu, the options and the keys.
- `Inventory` is one role for what is carried and what is worn, and `Character` one role for
  the attributes and the skills. Both versions have a page for each.
- The art of the Steam skin for a game of the Collector's Edition, from a second install.

## Open points

- The colour of the three places where the Collector's Edition's loader is given a key that
  is not written beside the call.
- Where each piece of the Collector's Edition goes. It is read with the part that shows it.
- Whether Steam's program still draws the status bar of the Collector's Edition.
