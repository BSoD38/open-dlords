# The UI: its parts and their skins

The two versions of the game have different interfaces. The Collector's Edition has pages
and bars of the size of their bitmaps. The Steam version has an action bar, windows over the
running game, a minimap and a quest log. The engine shows either, and lets the player take
one part from one version and another part from the other.

Only what the player sees has to match the game: which art, where, at what size, and what a
click does. How the two executables draw it is not followed.

## What the two versions have

| | Collector's Edition | Steam version |
|---|---|---|
| Art | `interface/`, `mainmenu/`, `savegfx/`, `compass/`, `multigfx/`: 1,753 bitmaps, all but one of 24 bits, most of them one widget each | The same five folders, and `interface_DL2012/` with 134 bitmaps: 84 backdrops of the scenes, of 24 bits, and 50 others, 38 of them of 32 bits, most with several widgets each |
| Largest | `CharpageBG.bmp`, 800×600, the size of screen that the game starts with | Whole screens of 1280×1024, and backdrops of 1920×1080 beside those of 1280×1024 (`_ws` and `_ns`) |
| Text | The [bitmap fonts](../formats/fonts.md#bitmap-fonts) | The [atlas fonts](../formats/fonts.md#atlas-fonts) of `Fonts/`, and the bitmap fonts in 17 places |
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
  a bitmap of `interface_DL2012/`, a kind from 0 to 2, and a group from 0 to 2. The kind
  picks one of three routines that load the bitmap (steam `004f72b0`); what each does was
  not read. Of a group other than 0 only one texture is loaded at a time: loading another
  one releases it. After the table come records of six numbers (steam `007883d0`), of which
  the first four are passed on as a rectangle of a texture.
- **Steam's interface grows with the screen.** The routine that draws such a rectangle
  (steam `00477930`) multiplies its size by a size of the screen over 1024 and rounds to the
  nearest pixel. Whether that is the width or the height was not read. How the Collector's
  Edition sizes its interface on a larger screen was not read.

## What the code here does

The UI is made of **parts**. A part shows one **role**, which is what it is for, in one
**skin**, which is whose look it has.

| Role | In `settings.json` | What it is for |
|---|---|---|
| `Vitals` | `vitals` | The hit points and the breath of the member |
| `Notices` | `notices` | What the member has just received |
| `Asides` | `asides` | The text over the head of a character |
| `Conversation` | `conversation` | A talk with a character |
| `Loot` | `loot` | What is on a body that the member searches |
| `NewMember` | `new_member` | The making of a new member |
| `SavedGames` | `saved_games` | The list of saved games |
| `Quests` | `quests` | The quests |
| `Inventory` | `inventory` | What the member carries and wears |
| `Spells` | `spells` | What the member can cast, mix and learn |
| `Character` | `character` | The attributes and the skills, and raising them |

The skins are `plain`, `collectors` and `steam`. A plain part is a window of Dear ImGui, in
English, that takes nothing from the game: [the windows](party-movement.md#the-windows).

**Every part that is built is a plain one.** `ui_parts` in `game/ui_parts.h` lists the parts
that are built.

### Which part shows a role

`ui_skin_of` takes the first of these skins that has a part for the role which can show the
game in play:

1. the skin that the player asks for that role (`ui.parts` of
   [`settings.json`](../formats/configuration.md#what-the-code-here-does));
2. the skin that the player asks for all roles (`ui.skin`);
3. the skin of the version in play;
4. the skin of the other version;
5. the plain window.

A part can show the game in play when one of these holds:

- it has the skin of the version in play;
- it is marked as showing the rules of either version (`UiPart::either_rules`), and its skin
  is not Steam's. The Steam skin is drawn with art that only a Steam install has.

A role that no part can show is not shown. A test keeps every role shown in both versions.

`Ui` in `game/ui.cpp` asks for each role and shows its plain window. The windows that open
one at a time (a new member, the saved games, the quests, what is carried, the spells, the
character) are kept by their role, whatever skin shows them.

### Which parts can be exchanged

The two versions do not play by the same rules, so a part of one version cannot always show
a game of the other. Each part says so itself, with `UiPart::either_rules`, and that is
settled when the part is built, by reading what it shows in the game. What the code here
has of each role already differs between the versions in these:

| Role | What differs by the rules |
|---|---|
| `Character` | The Collector's Edition has one kind of points and shows the price of each raise. Steam has points for attributes apart from those for skills: [character growth](character-growth.md) |
| `Spells` | Steam has mana. The Collector's Edition mixes potions from reagents: [spells](spells.md#what-a-cast-takes) |
| `Inventory` | Steam learns a spell from a page that is carried |
| `Quests` | Only Steam's texts have the task of a quest |

## Decided

- **The engine draws the UI with a kit of its own**, in `engine/ui`: a renderer of sprites,
  text in both kinds of font, and a few widgets. Dear ImGui stays for the tools of
  developers and for the plain parts.
- **Where a widget goes is written here**, in the code of each part, from what the game
  shows. It is not imported from an executable. This is what lets a Steam install show the
  pages of the Collector's Edition, which its executable no longer has.
- **The art is always read from the install.** None of it is in the repository.
- **Each part is drawn in the coordinates of its own version**, fixed to a corner, an edge or
  the middle of the screen, and scaled to the screen. This is what lets parts of both
  versions share a screen of any shape.

## Not there yet

- `engine/ui`, and every part that is not a plain one.
- Roles that have no plain part: the quick actions (the hot menu, the action bar), the
  compass and the minimap, the map, the shop, the
  [screen of a lock or a trap](scene-logic.md#the-screen-of-a-lock-or-a-trap), the message
  box, the text of an item, the main menu, the options and the keys.
- `Inventory` is one role for what is carried and what is worn, and `Character` one role for
  the attributes and the skills. Both versions have a page for each.
- The art of the Steam skin for a game of the Collector's Edition, from a second install.

## Open points

- What each kind of Steam's table of textures does to a bitmap, and what the last two
  numbers of a record of `007883d0` are.
- Whether Steam's factor is the width or the height of the screen over 1024.
- How the Collector's Edition sizes and places its interface on each size of screen.
