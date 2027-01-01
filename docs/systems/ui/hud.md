# The target, the compass and the mouse pointer

What the screen says about the creature or thing the player is dealing with, the compass of the Collector's Edition, and the
mouse pointer. How a part of the interface is built is in [the UI](README.md).

**Source:** the code and the art of both versions; not compared with the running games.

| | Collector's Edition | Steam version |
|---|---|---|
| What the use key would take | [Its name](#the-name-of-what-is-ahead), at the bottom of the screen | Nothing |
| The foe that the player fights | [Its name and health](#the-health-of-whom-the-player-hits) for one second after each hit | [A frame](#the-target-frame-of-steam) with portrait, name, level, health and mana, as long as it is the target |
| Over the head of the foe | A cone, by an option that is off | [A cone and its name](#the-marks-over-the-target), by the same option, which is on |
| What the pointer is over | Nothing | [A tooltip](#the-tooltip-under-the-pointer), while the pointer is free |
| Compass | [A dial](#the-compass) at the top right, by an option | None. The minimap takes its place |
| Pointer | [Two animated images](#the-mouse-pointer) | The same two, and [what it holds](#what-the-pointer-holds) |

Positions of the Collector's Edition are in pixels from the top left corner of a screen that
is W wide and H high, and it draws a texel for a pixel. Those of Steam are in [the
layout](drawing.md#how-large-it-is-on-the-screen) of 1,280 × 1,024, where a text stands on the line
that is given. Numbers in brackets after a text are those of `D6STRING.DAT`. Angles are in
units of 1,024 to the full turn, lengths in world units.

## The name of what is ahead

The Collector's Edition shows the name of the thing that the use key would take now
(`00439b60`), and nothing while there is none. The thing is worked out anew in every frame
(`00494bf0`, from `00442700`, kept at `006a3578`): [using a prop](../scene-logic.md#using-a-prop)
has the rules. The reach is 2,048, and 4,096 for a creature. The name goes at once when the
thing is removed (`004964b0`, `0053d6c0`).

It is on [the bar of the notices](notices.md#the-bar-of-the-collectors-edition), which shows
one thing at a time: a notice or the damage hides it (`0077b4b8`). It has no time of its own,
no click and no key, and nothing of it is saved.

| What is ahead | Text | Bar |
|---|---|---|
| A creature that has an NPC record, is not provoked (byte 0x179 of the record is −1) and has no creature for its target | The name of its kind (`0041cd20`), "It" (3000) without one | [As a notice](notices.md#a-notice) (`004e6aa0`), 140 wide at least |
| NPC 139 | The name of prop 32, a treasure chest | The same |
| An item on the ground | Its name, or `? KIND ?` while it is unidentified (`004e07b0`): [the name](item-description.md#the-name) | The same |
| A passage: a prop with the flag `0x04` that is in [the table](#the-passages) | Its string | The same look from another routine (`004e6900`): 220 wide, and more only for a text wider than 188, in the white font of slot 11 |
| Any other prop whose [record](../../formats/tables/data-tables.md#d6propdat) has the flag `0x04` | The name of its kind | As a notice |

- **A hostile creature gets no name here**, so the name never has a colour for a relation or a
  level: it is the one colour of the font of slot 13.
- **NPC 88 has a name only once flag 6 of segment 0 is set** (`030bfde6`).
- **Hidden props need the skill Scout.** Props 302, 149, 292 and 418, loose books and bricks,
  are named within (4,096 × Scout + 4,096) / 6, half of that outside segment 0, 1,024 at the
  most, and never without the skill.

### The passages

A table of 96 rows gives a door, a gate or a stair the text of where it leads, strings 3500 to
3595 (1.5C `006052c8`, steam `00755210`; read by `00439980` and `00439950`, steam `00446350` and
`00446310`). The rows are the same in both versions.

| Field | Meaning |
|---|---|
| i32 | The segment. 99 for a row that is an alternative text. −1 ends the table |
| i32 | The number of the placed prop: its group × 100,000 + its index in the group (`0050ddf0`). For an alternative its number, 1 to 6 |
| i32 | The string, from 3500 |

The state of the world changes some of them. A flag is one of the segment itself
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

## The health of whom the player hits

The Collector's Edition shows the health of a creature only as the answer to a hit: the bar
with the name, what is left of the hit points as a coloured bar, and the damage in numbers, for
1,000 ms ([damage](notices.md#damage); `004ac0c0`, `00538160`, `00538290`, `004e6c40`). A
hit on another creature takes its place at once. So this version has no target that lasts: a
melee attack takes whom it meets, and a missile the foe ahead at that moment (`00494910`).

## The target frame of Steam

A second frame beside [the player frame](player-frame.md#the-player-frame-of-steam), by the same routine
(`00503a90`).

| Drawn from | Whose frame |
|---|---|
| The screen in play (`00453d80`, at `00453f52`) | The target of the player, while it has one |
| A conversation (`0044ca60`, at `0044cb04`) | The character that the player speaks to |
| A shop (`0050ab80`, at `0050ac18`) | The shopkeeper |

In drawing order, with everything from `interface_DL2012/CharMap_DL2012_GUI_V07_RM.bmp` (alpha,
linear filter, texture 14), and the layout kept at the left edge of the screen:

| Piece | Record | Source | Place |
|---|---|---|---|
| Portrait, 67 × 67 from 31, 36 of its image of 128 × 128, through the round mask | 78, the mask | 330, 75 | 500, 46 |
| [The breath](player-frame.md#the-breath-meter-of-steam), with an inset of 6 (`00503890`) | | | Over the portrait |
| Frame of a creature with an NPC record, with a crest | 75 | 9, 275, 275 × 120 | 303, 16 |
| Frame of any other creature | 74 | 22, 156, 262 × 102 | 315, 34 |
| Hit points | 76 | 328, 41, 152 × 10 | 325, 70 |
| Mana | 77 | 328, 55, 152 × 10 | 325, 84 |
| Skull, while it is afraid | 214 | 410, 160, 17 × 17 | Down to the left of the drop: right edge 3 before it, top at 73 |
| Drop, while it is poisoned | 215 | 455, 160, 13 × 18 | Right edge at 471, top at 73 |
| Name, a capital at the start of each word | | Font 31, white | Centred on 398, line 61 |
| Level | | By the table below | Centred on 532 with an NPC record, else on 531, line 125 |

- **Bars**: the left part of the source, width × value / maximum rounded down. Nothing is drawn
  below one pixel.
- **No numbers of the hit points or the mana**, no bar of experience and no icon of a class.
- **The portrait** is taken when the target, or the shape of its body, is another than the last
  (`0044b950`), [as that of the player](player-frame.md#the-portrait-on-the-player-frame).
- **It takes no click.**

The level tells how the creature compares. The name has the same colour for all.

| Creature | Font of the level | Colour of its glyphs |
|---|---|---|
| Has an NPC record and is not provoked | 20 | White |
| Level below that of the player − 1 | 25 | Green |
| From the level of the player − 1 to that + 2 | 50 | Yellow |
| Above the level of the player + 2 | 43 | Red |

### Who is the target

The target (`03412cbc`) is a creature by its number, −1 for none.

| | How | Where |
|---|---|---|
| Set | An attack in melee reaches a creature, before the roll of the hit | `0042b0d0` |
| | A shot or a throw starts with a foe ahead in the range of the weapon | `004383c0` at `004384fb`, bow at `00438066` |
| | The player casts from the bar with a foe ahead and no target | `00453d80` at `00455fe3`, `004b3ab0` |
| | A click on a creature while the pointer is free | `00453d80` |
| | The key [`target_cycle`](../../formats/configuration.md): the next foe of a list | `0044b340`, list by `004aa280` |
| Kept | In every frame while it is alive, not hidden, hostile, within 32,768 and in sight. Its angle does not matter, and an ally of the player stays one | `0044b450`, `004a9e60`, `004a9480` |
| Cleared | It is no foe any more. The foe ahead does not take its place | `0044b450` |
| | The player is dead, held, of stone or charmed | `004a9e60` |
| | The player kills a creature, whichever it is | `00427eb0` |
| | Escape, which then opens no menu | `00453d80`, by `007d1904` |
| | A click on the frame of the player | `00453d80` |
| | The creature is gone, or the player changes segment | `0044b950`, `00452730` |

- **Hostile** is a creature that has no NPC record, or one that is provoked.
- **The foe ahead**, when there is no target, is the one with the smallest sum of distance and
  angle, no more than 192 to either side of where the player looks.
- **What goes at the target**:
  - an attack in melee, if the target is in reach of the weapon and ahead, else at whom it meets
    (`0041dc40`);
  - a shot and a throw, however far away it is when the missile leaves (`0045d0a0`), or without a
    target where the player looks;
  - a weapon that shoots magic, which without a target shoots where the player looks even with a
    foe ahead (`00437a40`);
  - a spell, or without a target at the foe ahead.
- **A breakable prop** is struck at while there is no target, even with a foe ahead (`0044bf70`).
- **The list of the key** has the 12 nearest foes, by the distance alone, of those within 192 to
  either side, 32,768 away and in sight. The key goes from the target to the next, from the last
  to the first, and without a target in the list to the first. With an empty list nothing changes.
- **The use key** on a living creature sets it too (`00453920`), but an NPC that is not provoked is
  let go of in the same frame, before anything is drawn. Its frame in a conversation or a shop is
  drawn by those screens, and it is not the target.
- **Escape** closes a searched corpse, a shop, a conversation and a window first, each with a press
  of its own. Then it clears the target, and only then it opens the menu.
- **Saved games**: nothing was seen that saves it, and it would be checked anew in the first
  frame.

### The marks over the target

Both only with the option [target cone](../../formats/configuration.md#configdat-steam-release)
on, and for the creature of the frame alone. The name is drawn on the screen after the scene, so
a wall does not hide it. There is none in a frame in which its anchor is off the screen.

| | |
|---|---|
| Name (`0056a880`) | Font 41. Red 255, 64, 64 for a foe, green 64, 255, 64 for a player or an NPC that is not provoked |
| Its anchor | The feet + the height of the body + 256, centred, raised by 20 × the scale |
| Its scale | 3,584 / (0.75 × distance from the camera), 8 at the most. Nothing is drawn below 0.05, or nearer than 256 |
| Cone (`00547b10`) | A model that is part of the scene. It bobs by 0 to 256 at 512 a second |

The Collector's Edition has the cone alone, off unless the player turns it on (`00434a40`,
`005253d0`). It is over the foe ahead, within 24,576, or 16,384 with a bow or a weapon to throw
(`00494910`, `00417e90`); without a foe, over the NPC that the use key would speak to.

### The tooltip under the pointer

(`00446520`.) Only while the pointer is free: with the option point-and-click on, which is off
as delivered, or while a window, a conversation, a shop or a body to loot is open. **In play
with the mouse turning the view, Steam names nothing that is ahead.**

What is under the pointer (`007dadf4`) is worked out in each frame by `005306e0`, for props and
items within 2,048 of the player.

| Under the pointer | Text |
|---|---|
| A creature (`004f8bf0`) | Its name; then `Level` (5207) with the number and its kind (1600 + kind) |
| An item | [Its description](item-description.md), with its price in a shop (5048) |
| A prop (`004f8cc0`) | The name of its kind. Loose ones by Scout: 1,152 + 128 × Scout away, 1,024 to 2,560 |
| A passage | Its string, without a frame: font 35, white, centred on 640, line 20 |

All but the last are in [the frame of an item](item-description.md)
(`004f8970`) with its right edge at 1,260 and its lower edge at 899.

A pointer over the frame of the player shows a tooltip of the player as well (`00508d80`): name,
level, race and class, hit points, mana, armour, experience and resistances.

## The compass

Only the Collector's Edition draws one (`004332e0`, loaded by `00433250`). A Steam install has
the files, and its program has no option for a compass and does not name them.

| Piece | Source | Place |
|---|---|---|
| Dial | `compass/DLCompassDial_mask.bmp`, 64 × 64, pure green shows nothing | W − 65, 1 |
| Needle, over the dial | One of `compass/DLCompass0000.bmp` to `DLCompass0031.bmp`, 32 × 32, every pixel | W − 49, 17 |

- **The image** is number floor(((heading + 16) mod 1,024) / 32), by the heading of the player
  and not that of the camera. Image 0 points up, to the N of the dial, and each next one 11.25°
  further clockwise, so image 8 points to the E. Heading 0 is along +Z, so that is north, and
  east is +X.
- **Nothing turns, blends or eases.** The images have the middle of the dial behind the needle.
- **It is there** in play and behind every page (`00443e00`, `004dbb40`), after the status bar
  and before the pages, while the option
  [`compass`](../../formats/configuration.md#gameoptdat-collectors-edition) is on (`00601ddc`).
  Nothing else hides it, and it takes no click.
- **State**: the heading. A saved game keeps nothing for it.
- `DLCompassDial.bmp`, whose corners are black, and `DLCompassDial_bw.bmp` are never loaded.

The part needs no rule of its version, so it can show a game of either one, and the art is in
both installs.

## The mouse pointer

Both versions have the same two pointers in `interface/MPointers/`, in the same files byte for
byte. **There is no image for an attack, a talk, a door or an item to
pick up.**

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

- **At rest** the first 30 images loop, in which the jewel glows: 3 seconds. With 0 on line 7
  all images loop.
- **A press of the left button** has a blue gleam play once, images 31 to 39, from the next
  change of the image on. Then the loop starts anew (1.5C `0049df70`, `0049df90`; steam
  `004b6530`, `004b6550`). Image 30 never shows: the press sets it, and the next change steps
  past it.
- **Its size** is 32 × 32 pixels of the screen, however large the screen is: both programs give
  the images to Direct3D as the pointer of the hardware (1.5C `0049def0`, steam `004b64a0`).
  In Steam it is the one thing of the interface that does not grow.
- **Its place** is held inside the screen (1.5C `0049e0f0`, steam `004b66c0`).

### When it is shown

| | Collector's Edition (`0049d6a0`, `0049e180`) | Steam version (`004b5b00`, `004b6910`) |
|---|---|---|
| In play | Hidden. The mouse turns the player | The same |
| In a menu, on a page, in a conversation | Shown | Shown |
| In play with point-and-click on | No such option | Shown |
| The view is turned while the pointer is free | | Hidden: the right button held off the interface, or the left one from its press on. The left one turns the view after 150 ms. The pointer comes back where it was |
| It holds something | | Hidden, with [what it holds](#what-the-pointer-holds) in its place |
| The help page | Hidden (`004e8750`, by `00777eac`) | |

`00453d80` counts these as reasons for a free pointer in play: a window, a shop, a body to loot,
a conversation. When the last one closes the mouse turns the player again.

### Where it starts

A page puts the pointer near what is likely to be pressed. Going from one page to another leaves
it where it is (1.5C `006a3628`).

| Collector's Edition | Place |
|---|---|
| Conversation (`0043e300`) | 48 inside the right edge of the page, 72 below its top |
| Lock (`0043f9c0`) | W / 2, H − 128 |
| Pack (`004dd550`) | W − 48, H / 2 |
| Letter (`004e7750`) | W / 2 + 184, 64 below the text |
| Quest log (`004e8100`) | W / 2 + 232, 64 below its height |
| Heraldry (`004e8380`) | 140 from the left edge of the page, 55 below its top |
| Moon bridge (`004ea740`) | 3 × W / 4 − 100, H / 2 |
| Menu in play (`004e9590`) | W / 2 + 64, H / 2 |
| New character, camp (`004da510`, `004e8bd0`) | The middle of the screen |

| Steam version | Place |
|---|---|
| Any window in play that frees it, and the moon bridge (`00453d80` at `00455f78`, `0050c740`) | 150 pixels of the layout to the right of the middle |
| New character, and after loading (`004f6620`, `004563f0`) | The middle of the screen |
| Main menu (`0045a210`) | 200 pixels of the layout below the middle |

### What the pointer holds

Steam only. The last thing of the interface in play (`00453d80`, from `00454370` on), with its
**top left corner** at the pointer and at the size of the layout:

| Held | Piece | Source |
|---|---|---|
| An item of the bags (`0075492c`), or one that the player took off the action bar (`00754934`) | Its icon (`004fe300`) | 52 × 52 in `interface_DL2012/ICONS_DL2012_MASTER_V0_Page_1.bmp` to `_3` |
| To mend, with a kit or in a shop (`00754924` is 1) | Record 162 | 124, 707, 44 × 41 in `interface_DL2012/ShopPage_DL2012_GUI_V03_RM.bmp` |
| To identify in a shop (`00754924` is 3) | Record 163 | 124, 652, 42 × 40 in the same file |

A right press lets go of it: [what the pointer does](pages-steam.md#what-the-pointer-does). It is
not drawn while the left button turns the view. The Collector's Edition holds nothing on the
pointer.

**`interface_DL2012/DL2012_PCPointer_GUI_V0.bmp` is not the pointer of the mouse.** It has the
arrow of the player and the dots of the others on the minimap (steam `00477930`, from
`00477e00`).

## Where the versions differ

| Part | Can it show a game of the other version? |
|---|---|
| The name of what is ahead | Yes: names, strings 3500 to 3595 and the passages are in both |
| The bar with the health | Yes: [the notices](notices.md#where-the-versions-differ) |
| The target frame | Not in a game of the Collector's Edition: it needs Steam's art, mana, and a target that lasts |
| The compass | Yes |
| The pointer | Yes, it is the same |

## What the code here does

[The compass](#the-compass-here) shows in a game of the Collector's Edition, and in one of Steam for
who asks. The names of the passages are
[imported](../../formats/tables/scene-tables.md#the-names-of-passages). Of the rest of this page only [the
pointer](#the-pointer-here) and the rules of [the target](#the-target-here) are built.

`Play::what_is_ahead` says what the use key takes now, for the heading that the use gives the
player. `Simulation::what_is_ahead` chooses it by [the rules of the
game](../scene-logic.md#using-a-prop). Three things are not as there:

- Of two things with the same sum, and of several items at the feet, the order here decides:
  items, props, creatures, and of several items at the feet the one with the smallest sum.
- The line to an item with an emitter goes to its usual height, not by its bounding sphere.
- Whether a corpse is there to search goes by the [rules of the loot](../treasure.md), which a
  player can choose apart from the version.

### The target here

`Simulation::target` is the creature that the player has as its target, or null. Its `life` says
whether it is an ally, and its state has its hit points. In a game of the Collector's Edition it is
the foe ahead. Nothing draws it yet, and no click sets or clears it.

Escape leaves the game when there is no target to clear, as there is no menu yet.

Not as in the game: it picks whom a swing may meet as the swing starts, and prefers that one as the
attack lands (`004389d0`, `0042b0d0`). Here only the target is preferred.

### The compass here

`ui::Compass` (`engine/ui/compass.h`) draws the compass of the Collector's Edition (1.5C
`004332e0`) as two sprites, scaled by the height of the screen over 600: a dial at the top
right corner, and over its middle one of 32 needles, the one nearest to the heading of the
player. Needle 0 points to the N of the dial, for the heading 0 along +Z, and needle 8 to
the E, along +X. The dial does not turn. It is `DLCompassDial_mask.bmp`, whose corners are
pure green: `DLCompassDial.bmp` has them black, and the game does not load it. Both installs
have the art.

It is there in a game of the Collector's Edition while the option
[`compass`](../../formats/configuration.md#gameoptdat-collectors-edition) is on, as in the game. A
game of Steam shows nothing unless the settings ask for the skin `collectors`, for the role
`compass` or for all roles, and then goes by the option too. The role has no plain part, so who
asks for that one has the compass of the version in play.

### The pointer here

The game program reads both pointers from the install at its start (`ui::PointerFile`) and gives
their images to the window system as cursors (`platform::Cursor`), so the pointer keeps up with
the mouse whatever the frame rate is. Without the files, or with files that make no sense, the
pointer of the system stays.

- **The arrowhead** shows while a window has the mouse, over the plain windows too, with the
  loop and the gleam of the game.
- **The hourglass** shows while the program starts and while a saved game from the list loads.
  It stands still, as nothing is drawn meanwhile.
- **Its size** is 32 × 32 times the height of the screen over 600, rounded down and at least 1,
  each texel a square of pixels. In the game it does not grow.

Not as in the game: no page gives the pointer a place, it can leave the window, and it shows over
the icon of an item that it holds.

## Open points

- Steam: two more routines give the pointer a place, `004530d0` and `0050b8a0`, and were not
  read whole. That of the message box (`005078a0`) goes with its page.
- Whether a saved game of either version keeps the target. Nothing was seen that does.
- Neither game was watched: the gleam at a press and the size on a large screen are from the
  code and the files.
