# The target, the compass and the mouse pointer

This page covers what the screen says about the creature or thing that the player is dealing with, the compass of the
Collector's Edition, and the mouse pointer. How a part of the interface is built is explained in [the UI](README.md).

**Source:** the code and the art of both versions; not compared with the running games.

| | Collector's Edition | Steam version |
|---|---|---|
| What the use key would take | [Its name](#the-name-of-what-is-ahead), at the bottom of the screen | Nothing |
| The foe that the player fights | [Its name and health](#the-health-of-the-creature-that-is-hit) for one second after each hit | [A frame](#the-target-frame-of-steam) with portrait, name, level, health and mana, as long as it is the target |
| Over the head of the foe | A cone, by an option that is off | [A cone and its name](#the-marks-over-the-target), by the same option, which is on |
| What the pointer is over | Nothing | [A tooltip](#the-tooltip-under-the-pointer), while the pointer is free |
| Compass | [A dial](#the-compass) at the top right, by an option | None. The minimap takes its place |
| Pointer | [Two animated images](#the-mouse-pointer) | The same two, and [what it holds](#what-the-pointer-holds) |

Positions of the Collector's Edition are in pixels from the top left corner of a screen that is W wide and H high, and
that edition draws one texel as one pixel. Positions of Steam are in [the
layout](drawing.md#size-on-the-screen) of 1,280 × 1,024, where a text stands on the line that is given.
Numbers in brackets after a text are string numbers of `D6STRING.DAT`. Angles are in units of 1,024 to the full turn,
and lengths are in world units.

## The name of what is ahead

The Collector's Edition shows the name of the thing that the use key would take now, and shows nothing while there is no
such thing (`00439b60`). The game works out the thing anew in every frame (`00494bf0`, from `00442700`, kept at
`006a3578`). [Using a prop](../scene-logic.md#using-a-prop) has the rules. The reach is 2,048, and 4,096 for a creature.
The name goes away at once when the thing is removed (`004964b0`, `0053d6c0`).

The name is shown on [the bar of the notices](notices.md#the-bar-of-the-collectors-edition), which shows one thing at a
time: a notice or the damage hides the name (`0077b4b8`). The name has no time of its own, no click and no key, and
nothing of it is saved.

| What is ahead | Text | Bar |
|---|---|---|
| A creature that has an NPC record, is not provoked (byte 0x179 of the record is −1) and has no creature for its target | The name of its kind (`0041cd20`), or "It" (3000) if the kind has no name | [As a notice](notices.md#a-notice) (`004e6aa0`), at least 140 wide |
| NPC 139 | The name of prop 32, a treasure chest | The same |
| An item on the ground | The name of its kind of item, without the words that [a find of quality](item-description.md#the-name) has in the pack. `? KIND ?` while it is unidentified and has an identify level (`004e07b0`) | The same |
| A passage: a prop with the flag `0x04` that is in [the table](#the-passages) | Its string | Looks the same, but another routine draws it (`004e6900`): 220 wide, and wider only for a text wider than 188, in the white font of slot 11 |
| Any other prop whose [record](../../formats/tables/data-tables.md#props-d6propdat) has the flag `0x04` | The name of its kind | As a notice |

- **A hostile creature gets no name here.** So the name never has a colour for a relation or a level: it always has the
  one colour of the font of slot 13.
- **NPC 88 has a name only once flag 6 of segment 0 is set** (`030bfde6`).
- **Hidden props need the skill Scout.** Props 302, 149, 292 and 418 are loose books and bricks. They are named within a
  distance of (4,096 × Scout + 4,096) / 6, half of that outside segment 0, and 1,024 at the most. Without the skill they
  are never named.

### The passages

A table of 96 rows gives a door, a gate or a stair the text that says where it leads, strings 3500 to 3595 (1.5C
`006052c8`, steam `00755210`; read by `00439980` and `00439950`, steam `00446350` and `00446310`). The rows are the same
in both versions.

| Field | Meaning |
|---|---|
| i32 | The segment. 99 for a row that is an alternative text. −1 ends the table |
| i32 | The number of the placed prop: its group × 100,000 + its index in the group (`0050ddf0`). For an alternative text it is the number of the alternative, 1 to 6 |
| i32 | The string, from 3500 |

The state of the world changes the text of some rows. A flag in this table is a flag of the segment in the same row
(`030bfde0` + segment × 256 + flag):

| Segment | Prop | While | Shown |
|---|---|---|---|
| 0 | 421 | Flag 33 is not set | Nothing |
| 0 | 121 | Flag 1 is not set | The name of its kind |
| 0 | 201, 202, 212 | Flag 2, 3, 5 is not set | Alternative 1, 2, 3 |
| 6 | 100005 to 100010 | Flag 21 is not set | Alternative 6 |
| 16 | 100002 | Flag 37 is not set | Alternative 4 |
| 43 | 100004 | Always | Alternative 5 |
| 49 | 100001 | Flag 67 is set | Alternative 1 |

## The health of the creature that is hit

The Collector's Edition shows the health of a creature only after a hit on it. The bar with the name shows what is left
of the hit points as a coloured bar, and the damage in numbers, for 1,000 ms ([damage](notices.md#damage); `004ac0c0`,
`00538160`, `00538290`, `004e6c40`). A hit on another creature takes its place at once. So this version has no target
that lasts: a melee attack hits whom it meets, and a missile goes at the foe ahead at that moment (`00494910`).

## The target frame of Steam

Steam draws a second frame beside [the player frame](player-frame.md#the-player-frame-of-steam), with the same routine
(`00503a90`).

| Drawn from | Whose frame |
|---|---|
| The screen in play (`00453d80`, at `00453f52`) | The target of the player, while it has one |
| A conversation (`0044ca60`, at `0044cb04`) | The character that the player speaks to |
| A shop (`0050ab80`, at `0050ac18`) | The shopkeeper |

The pieces are listed in the order in which they are drawn. All of them are from
`interface_DL2012/CharMap_DL2012_GUI_V07_RM.bmp` (alpha, linear filter, texture 14), and the layout is kept at the left
edge of the screen:

| Piece | Record | Source | Place |
|---|---|---|---|
| Portrait, 67 × 67 from 31, 36 of its image of 128 × 128, through the round mask | 78, the mask | 330, 75 | 500, 46 |
| [The breath](player-frame.md#the-breath-meter-of-steam), with an inset of 6 (`00503890`) | | | Over the portrait, for another player only |
| Frame of a creature with an NPC record, with a crest | 75 | 9, 275, 275 × 120 | 303, 16 |
| Frame of any other creature | 74 | 22, 156, 262 × 102 | 315, 34 |
| Hit points | 76 | 328, 41, 152 × 10 | 325, 70 |
| Mana | 77 | 328, 55, 152 × 10 | 325, 84 |
| Skull, while it is afraid | 214 | 410, 160, 17 × 17 | To the left of the drop: right edge 3 before it, top at 73 |
| Drop, while it is poisoned | 215 | 455, 160, 13 × 18 | Right edge at 471, top at 73 |
| Name, a capital at the start of each word | | Font 31, white | Centred on 398, line 61 |
| Level | | By the table below | Centred on 532 with an NPC record, else on 531, line 125 |

- **Bars** show the left part of the source, width × value / maximum rounded down. Nothing is drawn below one pixel.
- **The bar of the mana is always full**, except for another player. A monster or an NPC gets 100 mana for each of its
  levels when it is made (`004a8340`), and nothing takes any of it. At level 0 there is no bar.
- **The name** is that of the creature's record, or `It` (3000) for a creature without one (`004213f0`).
- The frame has **no numbers of the hit points or the mana**, no bar of experience and no icon of a class.
- **The portrait** is taken when the target, or the shape of its body, is not the same as the last (`0044b950`). It is
  taken [as that of the player is](player-frame.md#the-portrait-on-the-player-frame).
- **The frame takes no click.**

The level shows how strong the creature is compared with the player. The name has the same colour for all creatures.

| Creature | Font of the level | Colour of its glyphs |
|---|---|---|
| Has an NPC record and is not provoked | 20 | White |
| Level below that of the player − 1 | 25 | Green |
| From the level of the player − 1 to that + 2 | 50 | Yellow |
| Above the level of the player + 2 | 43 | Red |

### Who is the target

The target is a creature, stored as its number, −1 for none (`03412cbc`).

| | How | Where |
|---|---|---|
| Set | An attack in melee reaches a creature, before the roll of the hit | `0042b0d0` |
| | A shot or a throw starts with a foe ahead in the range of the weapon | `004383c0` at `004384fb`, bow at `00438066` |
| | The player casts from the bar with a foe ahead and no target | `00453d80` at `00455fe3`, `004b3ab0` |
| | A click on a creature while the pointer is free | `00453d80` |
| | The key [`target_cycle`](../../formats/configuration.md): the next foe of a list | `0044b340`, list by `004aa280` |
| Kept | Checked in every frame: the creature is alive, not hidden, hostile, within 32,768 and in sight. Its angle does not matter, and an ally of the player stays one | `0044b450`, `004a9e60`, `004a9480` |
| Cleared | The target is no foe any more. The foe ahead does not take its place | `0044b450` |
| | The player is dead, held, of stone or charmed | `004a9e60` |
| | The player kills a creature, whichever it is | `00427eb0` |
| | Escape, which then opens no menu | `00453d80`, by `007d1904` |
| | A click on the frame of the player | `00453d80` |
| | The creature is gone, or the player changes segment | `0044b950`, `00452730` |

- A creature is **hostile** if it has no NPC record, or if it is provoked.
- **The foe ahead** is looked for when there is no target. It is the foe with the smallest sum of distance and angle, no
  more than 192 to either side of where the player looks.
- **What goes at the target:**
  - an attack in melee, if the target is in reach of the weapon and ahead. Otherwise the attack hits whom it meets
    (`0041dc40`);
  - a shot and a throw, however far away the target is when the missile leaves (`0045d0a0`). Without a target the
    missile goes where the player looks;
  - a weapon that shoots magic. Without a target it shoots where the player looks, even with a foe ahead (`00437a40`);
  - a spell. Without a target it goes at the foe ahead.
- **A breakable prop** is struck when there is no target, even with a foe ahead (`0044bf70`).
- **The list of the `target_cycle` key** has the 12 nearest foes, by distance alone, of those that are within 192 to
  either side, within 32,768 and in sight. A press goes from the target to the next foe in the list, and from the last
  to the first. If the target is not in the list, the press takes the first. With an empty list nothing changes.
- **The use key** on a living creature sets the target too (`00453920`). But an NPC that is not provoked is dropped as
  the target in the same frame, before anything is drawn. Its frame in a conversation or a shop is drawn by those
  screens, and it is not the target.
- **Escape** first closes a searched corpse, a shop, a conversation and a window, each with a press of its own. Then a
  press clears the target, and only after that does a press open the menu.
- **Saved games**: nothing was seen that saves the target, and it would be checked anew in the first frame.

### The marks over the target

Both versions can put a cone over the head of the target, and Steam writes the target's name over it. An option turns
the marks on and off: [`target_cone`](../../formats/configuration.md#options). It is on in Steam and off in the
Collector's Edition unless the player changes it (`004402b0`, `00434a40`).

**In Steam** the cone is only over the target. The name is over the creature of the target frame, so it is also over
the character that the player speaks to (`0044cb04`). The name is drawn on the screen after the scene, so a wall does
not hide it. It is not drawn in a frame in which its anchor is off the screen.

| The name (`0056a880`) | |
|---|---|
| Text | The name of the creature, in font 41 |
| Colour | Red 255, 64, 64 for a foe; green 64, 255, 64 for a player or an NPC that is not provoked |
| Anchor | The feet + the height of the body + 384 |
| Place | Its middle is 8 × the scale to the left of the anchor, and its line 20 × the scale above it |
| Scale | 3,584 / (0.75 × the distance from the camera to the anchor), 8 at the most. Nothing is drawn below 0.05, or at a distance of 256 or less |

**In the Collector's Edition** there is only the cone. It is over the first of these that there is (`00442700`):

1. With a melee weapon in the main hand and no spell ready: whom an attack with a reach of 16,384 would meet
   (`00417e90`). An NPC that is not provoked does not count.
2. The foe ahead within 24,576 (`00494910`).
3. The NPC that the use key would speak to (`006a3578`). An NPC with script 88 does not count while flag 6 of segment 0
   is not set.

The height of the body is that of [the collision cylinder](../creature-behaviour.md#collisions), which can be taller
than the model. A wall hides the cone of either version, and no light changes its colour.

| The cone | Collector's Edition (`005253d0`) | Steam (`00547b10`) |
|---|---|---|
| Drawn as | [Effect model](../../formats/tables/effect-table.md) 29, `TargetPointer_V3.GR2`, purple, at 3 times its size: about 68 wide and 90 high | A sprite that faces the camera, 256 × 256, with effect texture 141 |
| Opacity | 191 of 255 | 224 of 255 |
| Place | Its tip is 256 over the top of the body | Its middle is 128 over the top of the body, and 0 to 256 more as it bobs |
| Motion | It turns, by the animation of its model, which lasts 10 seconds | It bobs, by 512 a second |

### The tooltip under the pointer

The tooltip shows only while the pointer is free: with the option point-and-click on, which is off as delivered, or
while a window, a conversation, a shop or a body to loot is open (`00446520`). **In play with the mouse turning the
view, Steam names nothing that is ahead.**

In each frame the game finds what is under the pointer (`0044b450`, from `0044b650` on, kept at `007dadf4`):

- **A line** goes from the camera through the pointer, 65,536 long (`0075665c`), and ends where it first meets a wall of
  the level or the ground (`004e2150`). Nothing else hides anything.
- **A thing is hit** when the line meets a triangle of its model, in the pose that the model has, or passes an edge of a
  triangle closely enough: within 64 for a prop or an item, and within 256 for a creature (`005306e0`).
- **Of several things** that are hit, the game takes the one whose own position is the nearest to the camera, and not
  the one that the line meets first.
- **How far from the player**: props and items count within 2,048, item 212 within 6,144, and creatures at any distance.
- **Left out** are props that cannot be used or are broken, items that cannot be picked up, and the NPC with script 88
  while flag 6 of segment 0 is not set. A creature that is hidden or has faded out is found but not named. Dead
  creatures and enemies are named.

| Under the pointer | Text |
|---|---|
| A creature (`004f8bf0`) | Its name; then `Level` (5207) with the number, at least 1, and its kind (1600 + kind). An NPC with script 139 has the name of prop kind 32 alone (`004f8cc0`) |
| An item | [Its description](item-description.md), with its price in a shop (5048) |
| A prop (`004f8cc0`) | The name of its kind. Loose props are named by Scout: within 1,152 + 128 × Scout along the ground, 1,024 to 2,560, in every segment and without the skill too |
| A passage | Its string, each word with a capital, without a frame: font 35, white, centred on 640, line 20 |

All but the last are shown in [the frame of an item](item-description.md) (`004f8970`), with its right edge at 1,260 and
its lower edge at 899.

At a lock, in the menu and behind a question there is no tooltip of the scene (`00453d80`).

A pointer over the frame of the player, in the 275 × 121 at 12, 16, shows a tooltip about the player in the same frame
and at the same place (`00508d80`):

| Lines | Font |
|---|---|
| The name | 38 |
| `Lvl n - race class` (5194, 1300 + race, 1400 + class) | 33 |
| An empty line, then HEALTH (5127) and Mana (5239) as `now/most`, and ARMOR (5114) | 34 |
| An empty line, then EXP (5107), and NEXT LVL (5109) with all experience that the next level takes | 33 |
| An empty line, then the six resistances as `name: a% (b%)`, a with the gear and b without, each at most 100 (9900 on) | 36 |
| An empty line, then KILLS (5156), DEATHS (5155) and PVP KILLS (5158) | 49 |

## The compass

Only the Collector's Edition draws one (`004332e0`, loaded by `00433250`). A Steam install has
the files, and its program has no option for a compass and does not name them.

| Piece | Source | Place |
|---|---|---|
| Dial | `compass/DLCompassDial_mask.bmp`, 64 × 64, pure green shows nothing | W − 65, 1 |
| Needle, over the dial | One of `compass/DLCompass0000.bmp` to `DLCompass0031.bmp`, 32 × 32, every pixel | W − 49, 17 |

- **The needle image** has the number floor(((heading + 16) mod 1,024) / 32). The heading is that of the player and not
  that of the camera. Image 0 points up, to the N of the dial, and each next image points 11.25° further clockwise, so
  image 8 points to the E. Heading 0 is along +Z, so +Z is north, and east is +X.
- **Nothing turns, blends or eases.** The needle images have the middle of the dial behind the needle.
- **The compass is shown** in play and behind every page (`00443e00`, `004dbb40`), drawn after the status bar and before
  the pages, while the option [`compass`](../../formats/configuration.md#gameoptdat-collectors-edition) is on
  (`00601ddc`). Nothing else hides it, and it takes no click.
- **State**: the compass depends only on the heading. A saved game keeps nothing for it.
- `DLCompassDial.bmp`, whose corners are black, and `DLCompassDial_bw.bmp` are never loaded.

The compass needs no rule of its version, so it can show a game of either one, and the art is in both installs.

## The mouse pointer

Both versions have the same two pointers in `interface/MPointers/`, in files that are the same byte for byte. **There is
no image for an attack, a talk, a door or an item to pick up.**

| | `MP_POINT.PTR` | `MP_WAIT.PTR` |
|---|---|---|
| Looks like | A jewelled arrowhead that points to the upper left | An hourglass |
| Images | `MPOINT00.bmp` to `MPOINT39.bmp` | `MPWAIT00.bmp` to `mpwait19.bmp` |
| Shown | In every menu and page | While the game loads |

A `.PTR` file is a text with one value to a line (1.5C `0049daa0`, steam `004b6050`):

| Line | Value | `MP_POINT` | `MP_WAIT` |
|---|---|---|---|
| 1 | The name that the images start with, two digits follow | `MPOINT` | `MPWAIT` |
| 2, 3 | Hot spot, across and down | 0, 0 | 0, 0 |
| 4 | Number of images, 48 at the most | 40 | 20 |
| 5, 6 | Width and height, 32 at the most | 32, 32 | 32, 32 |
| 7 | Images of the loop at rest | 30 | 0 |
| 8 | Milliseconds of each image | 100 | 100 |

The images are bitmaps of 24 bits, and their pixels of pure green show nothing.

- **At rest** the first 30 images loop, and the jewel glows in them. One loop takes 3 seconds. With 0 on line 7 all
  images loop.
- **A press of the left button** plays a blue gleam once, images 31 to 39, starting at the next change of the image.
  Then the loop starts anew (1.5C `0049df70`, `0049df90`; steam `004b6530`, `004b6550`). Image 30 never shows: the press
  sets it, and the next change steps past it.
- **The size of the pointer** is 32 × 32 pixels of the screen, however large the screen is, because both programs give
  the images to Direct3D as the pointer of the hardware (1.5C `0049def0`, steam `004b64a0`). In Steam the pointer is the
  one thing of the interface that does not grow.
- **The pointer is held** inside the screen (1.5C `0049e0f0`, steam `004b66c0`).

### When it is shown

| | Collector's Edition (`0049d6a0`, `0049e180`) | Steam version (`004b5b00`, `004b6910`) |
|---|---|---|
| In play | Hidden. The mouse turns the player | The same |
| In a menu, on a page, in a conversation | Shown | Shown |
| In play with point-and-click on | No such option | Shown |
| The view is turned while the pointer is free | | Hidden while the right button is held outside the interface, or the left one from the moment it is pressed. The left button turns the view after 150 ms. The pointer comes back where it was |
| It holds something | | Hidden, with [what it holds](#what-the-pointer-holds) in its place |
| The help page | Hidden (`004e8750`, by `00777eac`) | |

In play, the pointer is free while a window, a shop, a body to loot or a conversation is open (`00453d80`). When the
last one closes, the mouse turns the player again.

### Where the pointer appears

A page puts the pointer near what the player is likely to press. Steam leaves the pointer where it is when the player
goes from one page to another (`007dab10`). In the Collector's Edition only the conversation, the pack and the new
character do that (`006a3628`), and the other pages put it in its place each time they open.

| Collector's Edition | Place |
|---|---|
| Conversation (`0043e300`) | 48 inside the right edge of the page, 72 below its top |
| Lock (`0043f9c0`) | W / 2, H − 128 |
| Pack (`004dd550`) | W − 48, H / 2 |
| Pack with the worn gear beside it (`004e3480`) | 3 × W / 4 − 100, H / 2 |
| Character (`004ec760`) | The middle of the screen |
| Letter (`004e7750`) | W / 2 + 184, 64 below the text |
| Quest log (`004e8100`) | W / 2 + 232, 64 below its height |
| Heraldry (`004e8380`) | 140 from the left edge of the page, 55 below its top |
| Moon bridge (`004ea740`) | 3 × W / 4 − 100, H / 2 |
| Page of the mouse (`004e9d70`) | 3 × W / 4 − 100, H / 2 |
| Menu in play (`004e9590`) | W / 2 + 64, H / 2 |
| New character, camp (`004da510`, `004e8bd0`) | The middle of the screen |

| Steam version | Place |
|---|---|
| Any window in play that frees the pointer, and the moon bridge (`00453d80` at `00455f78`, `0050c740`) | 150 pixels of the layout to the right of the middle |
| Lock (`004530d0`) | The same |
| Menu in play, and the screen that loads a game (`0050b8a0`) | 621, 373, in pixels of the screen |
| Options (`005078a0`) | 290, 376, in pixels of the screen, and 340 further to the right on the second page |
| New character, and after loading (`004f6620`, `004563f0`) | The middle of the screen |
| Main menu (`0045a210`) | 200 pixels of the layout below the middle |

### What the pointer holds

Only Steam has this. What the pointer holds is drawn last of the interface in play (`00453d80`, from `00454370` on),
with its **top left corner** at the pointer and at the size of the layout:

| Held | Piece | Source |
|---|---|---|
| An item of the bags (`0075492c`), or one that the player took off the action bar (`00754934`) | Its icon (`004fe300`) | 52 × 52 in `interface_DL2012/ICONS_DL2012_MASTER_V0_Page_1.bmp` to `_3` |
| To mend, with a kit or in a shop (`00754924` is 1) | Record 162 | 124, 707, 44 × 41 in `interface_DL2012/ShopPage_DL2012_GUI_V03_RM.bmp` |
| To identify in a shop (`00754924` is 3) | Record 163 | 124, 652, 42 × 40 in the same file |

A right press lets go of what the pointer holds: [what the pointer does](pages-steam.md#what-the-pointer-does). It is
not drawn while the left button turns the view. In the Collector's Edition the pointer holds nothing.

**`interface_DL2012/DL2012_PCPointer_GUI_V0.bmp` is not the pointer of the mouse.** It has the arrow that marks the
player on the minimap and the dots of the others (steam `00477930`, from `00477e00`).

## Where the versions differ

| Part | Can it show a game of the other version? |
|---|---|
| The name of what is ahead | Yes: names, strings 3500 to 3595 and the passages are in both |
| The bar with the health | Yes: [the notices](notices.md#where-the-versions-differ) |
| The target frame | Not in a game of the Collector's Edition: it needs Steam's art, mana, and a target that lasts |
| The compass | Yes |
| The pointer | Yes, it is the same |

## What this engine does

[The compass](#the-compass-here) shows in a game of the Collector's Edition, and in a game of Steam if the player asks
for it. So does [the name of what is ahead](#the-name-of-what-is-ahead-here). A game of Steam has [the target
frame](#the-target-frame-here). Of the rest of this page, [the pointer](#the-pointer-here) and the rules of [the
target](#the-target-here) are built, and so are [the marks over the target](#the-marks-over-the-target-here). A game of
Steam also has [the tooltip](#the-tooltip-here).

`Play::interaction_target` says what the use key takes now, for the heading that the use gives the player.
`Simulation::interaction_target` chooses it by [the rules of the game](../scene-logic.md#using-a-prop). Three things
differ from the game:

- When two things have the same sum, and when several items are at the feet, the order in this engine decides: items,
  props, creatures. Of several items at the feet, the item with the smallest sum is taken.
- The line of sight to an item with an emitter goes to the item's usual height, not by its bounding sphere.
- Whether a corpse is there to search follows the [rules of the loot](../treasure.md), which a player can choose apart
  from the version.

### The name of what is ahead here

`Ui::name_of_interaction_target` asks `Play::interaction_target` in each frame. [The message
bar](notices.md#the-message-bar) shows the name while it has no notice and no damage to show. The name follows [the
rules above](#the-name-of-what-is-ahead). Two of them are in `engine/rules/prop_names.h`: which string a passage has by
the flags of its segment, and from how far the player makes out a hidden prop.

- A game of Steam shows the name only on that bar, so only when the settings ask for the skin `collectors` for the role
  `notices`.
- No name shows while a window, a conversation, a lock or the message box has the keys, because the use key does nothing
  then. Under the rules of Steam a conversation leaves the player the keys, so the name shows. In the game only the
  screen in play shows the name (`00443e00`).
- A corpse has no name, even where the player can [search it](../treasure.md).

### The target here

`Simulation::target` is the creature that the player has as its target, or null. The creature's `life` says whether it
is an ally, and its state has its hit points. In a game of the Collector's Edition the target is the foe ahead. No
click sets or clears the target yet.

Escape opens [the menu](menus.md#the-menu-in-play-here) when there is no target to clear.

Not as in the game: the game picks whom a swing may meet as the swing starts, and prefers that creature as the attack
lands (`004389d0`, `0042b0d0`). This engine only prefers the target.

### The target frame here

During a conversation the frame shows the character that the player speaks to. Otherwise it shows the target, and
without a target there is no frame. `ui::SteamTargetFrame` (`engine/ui/steam_target_frame.h`) draws it with the pieces,
the places and the rules [above](#the-target-frame-of-steam). What it has in common with [the player
frame](player-frame.md#the-player-frame) is in `engine/ui/steam_frame.h`: how the layout is kept at the left, a bar, and
the two icons. `game/ui_target.cpp` finds the creature and takes its portrait.

- **The portrait** is taken before a frame is drawn, when the creature or its body type is not the same as at the last
  portrait. It is a still: [the shot of the player frame](player-frame.md#the-portrait), for the rows that this frame
  shows. Taking it loads nothing, because the scene already has the models of what it draws.
- **Without a portrait the ring is empty.** That is so for a creature that the scene does not draw yet, as its models
  are still being loaded. The portrait is taken as soon as the scene draws the creature.
- **Every game of Steam has the frame, and it belongs to no role**, like [the cast
  bar](quick-slots.md#the-cast-bar-of-steam-here). Nothing could take its place: the Collector's Edition shows its foe
  only for a second after a hit, and its install does not have the art.
- **A Steam game with the status bar of the Collector's Edition** has both at the top left. On a screen of 1,280 ×
  1,024 the right end of that bar is under the frame of an NPC by 12 pixels. On a screen of 4:3 or wider the two do not
  touch.

Not as in the game:

- The portrait is the same on a screen of any size, and every head fits into it. A body without a head is seen whole,
  where the camera of the game would show a patch of its skin.
- What the creature wears is as it was when the portrait was taken. A change of it does not take the portrait again.
- There is no breath, because there are no other players, and no frame of a shopkeeper, because there is no shop yet.

### The marks over the target here

Both marks follow [the rules above](#the-marks-over-the-target). The option `target_cone` turns them on and off, in the
file or in the window that Pause opens (`Play::show_target_cone`).

- **The cone** is part of the scene. `Play::target_cone_actor` finds the creature for it, and `scene::Effects::point_at`
  puts the sprite or the model over its head, in a level and in the overworld alike. The texture or the model is loaded
  with the scene and stays.
- **The name** is a text of the interface. `Ui::add_target_frame` gives its place on the screen, and
  `ui::SteamTargetName` (`engine/ui/steam_target_frame.h`) draws it.

Each version has its own marks. They belong to no role, so the settings cannot put the marks of one version into a game
of the other.

### The compass here

`ui::Compass` (`engine/ui/compass.h`) draws the compass of the Collector's Edition (1.5C `004332e0`) as two sprites,
scaled by the height of the screen over 600. One sprite is a dial at the top right corner. Over its middle is one of 32
needles, the one nearest to the heading of the player. Needle 0 points to the N of the dial, for the heading 0 along +Z,
and needle 8 to the E, along +X. The dial does not turn. The dial is `DLCompassDial_mask.bmp`, whose corners are pure
green. `DLCompassDial.bmp` has black corners, and the game does not load it. Both installs have the art.

In a game of the Collector's Edition the compass shows while the option
[`compass`](../../formats/configuration.md#gameoptdat-collectors-edition) is on, as in the game. A game of Steam shows
no compass unless the settings ask for the skin `collectors`, either for the role `compass` or for all roles. The option
then applies there too. The role has no plain part, so a player who asks for the plain part gets the compass of the
version in play.

### The tooltip here

`Ui::add_tooltip` shows the tooltip of the scene and that of the player in a game of Steam, while a window, a
conversation or a body to search frees the mouse. `Play::mouse_pick` sends the line through the camera of the picture,
and `Simulation::mouse_pick` chooses by [the rules above](#the-tooltip-under-the-pointer).

- **A prop** is tested with the triangles of its model, in the pose that it has, without the meshes that nothing
  collides with.
- **A creature** is an upright capsule as high as its body and as wide as the radius in its record. A dead one is a disc
  on the ground.
- **An item** is a disc of 256 on the ground with an upright capsule of 128 on it. A long weapon reaches past it, so the
  pointer misses its ends.

Not as in the game:

- No tooltip of the scene shows while the pointer is over a part of the interface. In the game it does.
- The three lines for the kills and the deaths are left out, as this engine counts neither.
- Point-and-click is not there, so without a window the pointer is never free.

### The pointer here

The game program reads both pointers from the install at its start (`ui::PointerFile`) and gives their images to the
window system as cursors (`platform::Cursor`). So the pointer keeps up with the mouse whatever the frame rate is.
Without the files, or with files that make no sense, the pointer of the system stays.

- **The arrowhead** shows while a window has the mouse, also over the plain windows, with the loop and the gleam of the
  game.
- **The hourglass** shows while the program starts, while the game of a new character begins and while a saved game
  loads. It stands still, as nothing is drawn meanwhile.
- **The size of the pointer** is 32 × 32 times the height of the screen over 600, rounded down and at least 1, with each
  texel a square of pixels. In the game the pointer does not grow.

- **The icon of what the pointer holds** is in the place of the pointer, but not over a plain window or the message box.
- **A window that frees the mouse** puts the pointer where the game does (`Ui::cursor_place`, by [the two
  tables](#where-the-pointer-appears)). A plain window of the Collector's Edition leaves it where the window system has
  it. On Wayland a program may not move the pointer everywhere, so nothing depends on its place.

Not as in the game: the pointer can leave the window, going from one page to another never moves it, and the places of
the menu of Steam grow with the screen.

## Open points

- Steam: whose portrait the frame has in a conversation. The frame has the name, the level and the bars of the speaker.
  But the portrait is taken only for the target (`0044b950`), and an NPC that is not provoked is dropped as the target
  before the portrait is taken. No routine was found that takes the portrait of a speaker. This engine shows the
  speaker.
- Whether a saved game of either version keeps the target. Nothing was seen that does.
- Neither game was watched: the gleam at a press and the size on a large screen are from the code and the files.
