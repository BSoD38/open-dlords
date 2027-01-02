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
| [Pack, worn gear and character](pages.md) | What the pages of both versions share, with a link to each |
| [Lock and trap screen](lock-screen.md) | Picking a lock and disarming a trap |
| [Moon Bridge](moon-bridge.md) | Choosing three runes to travel from one bridge to another |
| [Message box](message-box.md) | Questions and errors, and what stands still while one is open |
| [Menus and saved games](menus.md) | The menu in play, saving and loading |
| [Quest log and letters](quests.md) | The quest log and the text of an item |
| [Conversation](conversation.md) | Talking to an NPC, and what an NPC says in passing |
| [Loot window and spellbook](loot-and-spells.md) | Two windows that only Steam has |
| [Main menu](main-menu.md) | The films at the start, the main menu, and when the game comes back to it |
| [Options, keys and help](options.md) | Every option, the page of the keys, the page of the mouse and the help |
| [New character and heraldries](new-character.md) | Making a hero, and the choice of a heraldry |

## What the two versions have

| | Collector's Edition | Steam version |
|---|---|---|
| Art | `interface/`, `mainmenu/`, `savegfx/`, `compass/`, `multigfx/`: 1,753 bitmaps, all but one of 24 bits, most of them one widget each | The same five folders, and `interface_DL2012/` with 134 bitmaps: 84 backdrops of the scenes, of 24 bits, and 50 others, 38 of them of 32 bits, most with several widgets each |
| Largest | `CharpageBG.bmp`, 800×600, the screen size that the game starts with | Whole screens of 1280×1024, and backdrops of 1920×1080 beside those of 1280×1024 (`_ws` and `_ns`) |
| Text | The [bitmap fonts](../../formats/fonts.md#bitmap-fonts) | The [atlas fonts](../../formats/fonts.md#atlas-fonts) of `Fonts/`, and the bitmap fonts in 17 places |
| Where the position of a widget is set | In the code | In tables of the executable and in the code |

- **A Steam install has the art of both versions.** Of the 1,753 bitmaps of the Collector's Edition, 1,751 are in the
  Steam install under the same name with the same bytes. The other two differ:
  - Steam has `inventorypage2J.bmp` in place of `interface/inventorypage2H.bmp`.
  - Steam's `mainmenu/DL_MAIN.bmp` is a different file.

  An install of the Collector's Edition has nothing of `interface_DL2012/` and no atlas font.
- **Neither version has a file that says where a widget goes.** The Collector's Edition loads each bitmap by its name,
  and it loads the pages at startup (1.5C `00446630`). It draws each bitmap at a position that is written in the code.
  The Steam executable does not name the pages of the Collector's Edition any more: `INVENTORYPAGE2H`, `TALKPAGE_V3`,
  `STATPAGE_05` and `MAGICHOTMENU06` are not in it.
- **Steam has a table of textures** (steam `007881e8`, `004f72b0`). It has 40 records of 12 bytes, each with:
  - the name of a bitmap of `interface_DL2012/`,
  - a kind from 0 to 2,
  - a group from 0 to 2.

  In a group other than 0, only one texture is loaded at a time: loading another one releases it.
- **The records of Steam's pieces come after that table** (steam `007883c8`). A piece is a rectangle of a texture with a
  place in the layout. Each record has six numbers:
  - where the top left corner of the piece goes in the layout, across and down;
  - the rectangle of the texture that the piece is: its left, its top, its width and its height.

  A record does not say which texture it belongs to. The routine that draws a record is given the texture, and how far
  to move the piece from its place (steam `004f7e00`). Another routine is given the six numbers separately, and this is
  how a bar is cut short (steam `004f7a40`). Both routines take the place to be that of the top left corner.

## What this engine does

The UI is made of **parts**. A part shows one **role** in one **skin**. The role is what the part is for, and the skin
is whose look it has.

| Role | In `settings.json` | What it is for |
|---|---|---|
| `Vitals` | `vitals` | The name, the hit points, the mana and the death of the player |
| `Notices` | `notices` | What the player has just received, lost, learned or cannot do |
| `OverheadTexts` | `overhead_texts` | What a character says in passing. The plain part shows it over the character's head, and the games show it in [a box](conversation.md#the-box-of-a-remark) |
| `Conversation` | `conversation` | A talk with a character |
| `Loot` | `loot` | What is on a body that the player searches |
| `MainMenu` | `main_menu` | [The menu](main-menu.md#what-this-engine-does) that the program opens with and comes back to |
| `NewCharacter` | `new_character` | The making of a new character |
| `SavedGames` | `saved_games` | The menu in play, which saves the game and ends it, and the list of saved games |
| `Quests` | `quests` | The quests |
| `Inventory` | `inventory` | What the player carries and wears |
| `Spells` | `spells` | What the player can cast, mix and learn |
| `Character` | `character` | The attributes and the skills, and raising them |
| `Breath` | `breath` | How much breath the player has left under water |
| `Lock` | `lock` | The lock or the trap that the player is at |
| `MoonBridge` | `moon_bridge` | [The Moon Bridge](../moon-bridge.md) that the player is at |
| `Compass` | `compass` | Where the player faces |
| `MessageBox` | `message_box` | A question, or an error that the player is told of |
| `Options` | `options` | [The settings and the keys](options.md#what-this-engine-does), from the main menu |

The skins are `plain`, `collectors`, `steam` and `custom`:

- A plain part is a window of Dear ImGui, in English, that takes nothing from the game: [the
  windows](../../playing.md#the-windows).
- A custom part has a look of this engine's own, which neither game has. It is made of the art of the install.

`ui_parts` in `game/ui_parts.h` lists the parts that are built:

- a plain part for every role but the compass;
- [the status bar](player-frame.md#the-status-bar) of the Collector's Edition for the vitals, in a game of
  either version;
- [the player frame](player-frame.md#the-player-frame) of Steam for the vitals, in a game of either version;
- the part of the Collector's Edition for the breath, which shows nothing, like that game. It is used in a game of the
  Collector's Edition alone;
- the breath meter of Steam, in a game of either version, and only on the player frame;
- [the compass](hud.md#the-compass-here) of the Collector's Edition, in a game of either version;
- the part of Steam for the compass, which shows nothing, like that game. It is used in a game of Steam alone;
- [the lock screen](lock-screen.md#the-lock-screen) of the Collector's Edition for a lock or a trap, in a
  game of either version;
- [the lock screen of Steam](lock-screen.md#the-lock-screen-of-steam), in a game of either version;
- [the page of the Moon Bridge](moon-bridge.md#what-this-engine-does) of the Collector's Edition and that of Steam,
  each in a game of either version;
- [the character page](pages-collectors.md#what-this-engine-does) of the Collector's Edition, in a game
  of the Collector's Edition alone;
- [the pack](pages-collectors.md#what-this-engine-does) of the Collector's Edition, in a game of the
  Collector's Edition alone;
- [the bags of Steam](pages-steam.md#what-this-engine-does) for the pack, in a game of Steam;
- the two windows of Steam for the character, in a game of Steam: [the equipment, and the classes and
  the skills](pages-steam.md#what-this-engine-does);
- [the message bar](notices.md#the-message-bar) of the Collector's Edition for the notices, in a game of either version;
- [the notices of Steam](notices.md#the-notices-of-steam-here) with [the combat
  text](notices.md#the-combat-text-of-steam-here), in a game of either version;
- [the box of a remark](conversation.md#the-box-of-a-remark) of the Collector's Edition and that of Steam, each in a
  game of either version;
- [the page of the Collector's Edition](conversation.md#the-window-of-the-collectors-edition) and [the window of
  Steam](conversation.md#the-window-of-steam) for a conversation, with what was said, each in a game of either version;
- [the window of Steam](loot-and-spells.md#the-loot-window-here) for what is on a body, in a game of Steam;
- [the spellbook of Steam](loot-and-spells.md#the-spells-here), in a game of Steam;
- [the page of the Collector's Edition](quests.md#what-this-engine-does) for the quests and the text of an item, in a game
  of either version;
- [the quest log and the panel of Steam](quests.md#what-this-engine-does), in a game of either version;
- [the menu in play](menus.md#the-menu-in-play-here) of the Collector's Edition for the saved games, in a game of the
  Collector's Edition alone;
- [the load screen](menus.md#the-load-screen-here) of the Collector's Edition, in a game of either version;
- [the menu in play](menus.md#the-menu-in-play-here) of Steam and its screen that loads a game, in a game of Steam;
- [the main menu](main-menu.md#what-this-engine-does) of the Collector's Edition and that of Steam, each in a game of
  either version;
- [the screen of a new character](new-character.md#what-this-engine-does) of each version, in a game of that version;
- [the pages of the settings and of the keys](options.md#what-this-engine-does) of each version, in a game of that
  version;
- [the message box](message-box.md#the-box-of-the-collectors-edition-here) of the Collector's Edition, in a game of either version;
- [the message box of Steam](message-box.md#the-box-of-steam-here), in a game of either version. It shows the
  questions. A message has the box of the Collector's Edition there too, as in the game;
- [the custom breath meter](player-frame.md#the-custom-breath-meter), in a game of either version.

A game of the Collector's Edition shows the parts of Steam only when the program has [the folders of both
versions](../rulesets.md#giving-the-game-both-folders). The art, the fonts, the words and the names of the quests in
these parts come from the folder of Steam, because the Collector's Edition has none of them.

Six parts are built that have no role, because nothing else can take their place: [the action
bar](quick-slots.md#the-action-bar-of-steam-here), [the cast bar](quick-slots.md#the-cast-bar-of-steam-here) and [the
target frame](hud.md#the-target-frame-here) in a game of Steam, and [the panel of the quick
keys](quick-slots.md#the-quick-keys-of-the-collectors-edition-here), [the page of the mouse and the
help](options.md#what-this-engine-does) in a game of the Collector's Edition.

### How a part is chosen

`ui_skin_of` goes through these skins in order. It takes the first one that has a part for the role which can show the
game in play:

1. the skin that the player asks for that role (`ui.parts` of
   [`settings.json`](../../formats/configuration.md#what-this-engine-does));
2. the skin that the player asks for all roles (`ui.skin`);
3. the skin of the version in play;
4. the skin of the other version;
5. the plain window.

A part can show the game in play when one of these holds:

- it has the skin of the version in play;
- it is marked as showing the rules of either version (`UiPart::either_rules`). If its skin is Steam's, the program
  must also have the folders of both versions, because the Steam skin is drawn with art that only a Steam install has.

A custom part is shown only when the player asks for it, by 1 or 2, because the custom skin belongs to no version.

Some parts are drawn on another part (`UiPart::on`). Such a part is shown only when the part under it is shown. The
breath meter of Steam is on the player frame, so a game of Steam that has another part for the vitals shows the breath
as the plain line.

A role that no part can show is not shown. A test keeps every role shown in both versions.

`Ui` in `game/ui.cpp` asks for the skin of each role and shows the plain window where that is the skin. Some windows
open one at a time: the main menu, a new character, the options, the saved games, the quests, what is carried, the
spells and the character. The code keeps them by their role, whatever skin shows them. `OpenWindows`
(`game/ui_windows.h`) records which one is open: [what the pages are built on](pages.md#what-this-engine-does). It also
has [the message box](message-box.md#what-this-engine-does-with-a-box), which opens over them.

### Which parts can be exchanged

The two versions do not play by the same rules, so a part of one version cannot always show a game of the other. Each
part says itself whether it can (`UiPart::either_rules`). This is settled when the part is built, by reading what the
part shows in the game. The code here already differs between the versions for these roles:

| Role | What differs by the rules |
|---|---|
| `Character` | The Collector's Edition has one kind of points and shows the price of each raise. Steam has points for attributes apart from those for skills: [character growth](../character-growth.md) |
| `Spells` | Steam has mana. The Collector's Edition mixes potions from reagents: [spells](../spells.md#what-a-cast-takes) |
| `Inventory` | Steam learns a spell from a page that is carried |
| `Quests` | Only Steam's texts have the task of a quest |
| `Lock` | Under Steam's rules each press of BASH adds to the Bash, and the screen of the Collector's Edition has no bar for it: [what an attempt is](../scene-logic.md#the-screen-of-a-lock-or-a-trap) |

## Not as in the game

- The custom breath meter is in neither game.
- This engine draws the breath meter of Steam over the portrait on a screen of any size. The game has it there only on a
  screen of 1,280 × 1,024, and [out of place](player-frame.md#the-breath-meter-of-steam) on any other.
- In a game of the Collector's Edition neither the breath nor the death of the player
  shows, as in the game.
- The portrait shows the player standing at ease and upright, whatever the player is doing. The game takes the pose of
  the moment.
- The head fills the same share of the ring for every body type and on a screen of any size, because the distance of the
  camera grows with the size of the head. The game has [one distance for
  all](player-frame.md#the-portrait-on-the-player-frame). That cuts off the edges of the larger heads, and the wider the
  screen is, the less of any head it shows. In this engine only the perspective still depends on the screen.
- The portrait is taken again when what the player wears changes in a window. This happens in the frame after the
  change, once the scene has dressed the player. The game takes it two frames after. The portrait is also taken again
  when the size of the screen changes; it was not read whether the game does that. A player whose model changes with the
  same gear on keeps the old portrait.
- A player without a class has no class icon on the player frame. The game draws the part of the texture that is beside
  the sheet of icons.
- In a game of Steam, only the empty bar of the hit points says that the player is dead.
- A name can hold any character, while the game takes a name in its own character codes. A name with a letter that the
  font of the game lacks is drawn in [the fallback font](drawing.md#the-fallback-font). The game shows a gap for that
  letter, or ß for ÿ.
- The bars of the status bar move on to their next bitmaps every 76 ms by the clock, whatever the frame rate is.
- The brightness setting does not brighten the art of the Collector's Edition.
- A text in a bitmap font is cut at the edge of the screen, even in the middle of a glyph. The game stops before the
  first glyph that would pass the right edge.
- Some atlas fonts are not filtered by Steam. This engine samples a text in such a font at the nearest texel at any
  scale that is a whole number. The game does that only at a scale of 1 on a screen of 1,024 rows.
- Only a sprite that asks for mip levels is drawn from those of its texture. So Steam's art is coarse on a screen less
  than half as high as the 1024 that it is drawn for.

## Design decisions

- **The custom parts are kept apart from the parts of the two games.** All the code of a custom part is in
  `engine/ui/custom`, in the namespace `odl::ui::custom`, with tests named `ui_custom_*`. The game program only has the
  lines that load a custom part, move it on and draw it.
- **The engine draws the UI with a kit of its own**, in `engine/ui`: a renderer of sprites,
  text in both kinds of font, and a few widgets. Dear ImGui stays for the tools of
  developers and for the plain parts.
- **The position of each widget is written here**, in the code of each part, from what the game shows. It is not
  imported from an executable. This is what lets a Steam install show the pages of the Collector's Edition, which the
  Steam executable no longer has.
- **The art is always read from the install.** None of it is in the repository.
- **Each part is drawn in the coordinates of its own version**, fixed to a corner, an edge or the middle of the screen.
  This is what lets parts of both versions share a screen of any shape.
  - A part of Steam is scaled as in the game: down by the height of the screen over 1024, and across by the width of the
    4:3 area over 1280. This makes it a fifteenth wider than its bitmaps on a screen of 4:3 or wider.
  - A part of the Collector's Edition is scaled by the height of the screen over 600, the screen height that the game
    starts with. It is filtered when that number is not whole. The game itself never enlarges these parts, which leaves
    them too small to use on a large screen.
- **The fallback font is Alegreya**, with Alegreya SC where the font of the game has small capitals. Both are under the
  SIL Open Font License and have Latin for all of Europe, Vietnamese, Greek and Cyrillic. Chinese, Japanese and Korean
  are left for later. The glyphs of the fallback font are a texture made at the size of the font of the game, and they
  are scaled as that font is. Drawing them from their outlines, sharp at any size, is a later improvement.
- **A whole text is in the fallback font, or none of it is.** A single glyph of the fallback font is never mixed in
  among the glyphs of the game.
- **Either [screen of a lock or a trap](lock-screen.md) works under the rules of either version.** Its button BASH does
  what the rules of the game say. Under the rules of the Collector's Edition the player tries without further presses.
  Under Steam's rules each press adds to the Bash. The bar of Steam's screen stays empty under the rules of the
  Collector's Edition.

## Not there yet

- The widgets, and every part that is not in [the list of those that are built](#what-this-engine-does).
- The rest of the player frame of Steam: the entries of the other players.
- Custom parts as mods of their own, written against an API for scripts, in Lua or the like. Until the engine has such
  an API, a custom part is code of the engine.
- Settings for how the UI is scaled, for example whether it is stretched across as in Steam's game.
- Of [the fallback font](drawing.md#the-fallback-font): Chinese, Japanese and Korean, which Alegreya
  does not have, and glyphs drawn from their outlines, sharp at any size. It has one weight
  for each of its two styles, whatever the weight of the font of the game.
- The plain windows are drawn by Dear ImGui in a font of its own, without the fallback font. So the box where a name is
  typed does not show the letters that this font lacks. The name itself keeps them.
- Roles that are still to come: the minimap, the map, the shop.
- `Inventory` is one role for what is carried and what is worn, and `Character` one role for
  the attributes and the skills. Both versions have a page for each.

## Open points

- Which key colour the Collector's Edition's loader is given in the three places where the colour is not written beside
  the call.
- Where each piece of the Collector's Edition goes. It is read when the part that shows the piece is built.
- Whether Steam's program still draws the status bar of the Collector's Edition.
