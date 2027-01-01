# The pack, the worn gear and the character pages

The pages and windows that show what the player carries, wears and is, in both versions. The rules behind the clicks are in
[inventory](../inventory.md) and [character growth](../character-growth.md), and how a part of the interface is built is in [the
UI](README.md).

**Source:** the code of both versions; not compared with the running games.

| | Collector's Edition | Steam version |
|---|---|---|
| What is carried | [One page with twelve tabs](pages-collectors.md#the-pack), 15 icons at a time, scrolled | [Six bags](pages-steam.md#the-bags) of 20 slots, each a window of its own |
| What is worn | [A page beside the pack](pages-collectors.md#the-worn-gear), with the player drawn in the middle | [A window](pages-steam.md#the-equipment-window) with 14 slots, the player in the middle and the attributes |
| The character | [One page in two halves](pages-collectors.md#the-character-page): the attributes at the left, classes and skills at the right | Attributes in the equipment window, [classes and skills](pages-steam.md#the-class-and-skill-window) in another |
| Spells | Four tabs of the pack | A window of its own |
| Putting an item on | A click | Dragging it to its slot |
| Raising an attribute | At once, with every click | Taken back with a click until the window closes |
| Dropping an item | [The quantity box](pages-collectors.md#the-quantity-box), which opens on a right click | A right click while the item is held by the pointer |
| At a time | One page at a time, with the pack beside it | One window and any number of bags |

Behind a page of the Collector's Edition [the creatures and the random encounters stand
still](message-box.md#what-pauses-while-a-box-or-page-is-open) in a game alone. Nothing stops behind the windows
and the bags of Steam.

How to read the positions and texts on these pages:

- A text of the Collector's Edition is placed by its top left corner, and "centred on 104" gives the middle of the
  text's width.
- A text of Steam stands on the line that is given, as in [the lock screen](lock-screen.md#in-steam).
- Numbers in brackets after a text are those of `D6STRING.DAT`.
- Positions of the Collector's Edition are in pixels of a screen of 800 × 600, from its top left corner. W is the width
  of the screen, and a position that is given from W moves with the right edge.
- Positions of Steam are in [the layout](drawing.md#size-on-the-screen).

| Page | What it covers |
|---|---|
| [The pages of the Collector's Edition](pages-collectors.md) | The pack, the worn gear, the quantity box, the mixture and the character page |
| [The windows of Steam](pages-steam.md) | The bags, the equipment window, and the class and skill window |
| [The description of an item](item-description.md) | The text that appears for what is under the pointer |

## What this engine does

Several parts are drawn: the pack, the worn gear and the character page of the Collector's Edition, and Steam's bags,
equipment window and class and skill window. [Plain windows](../../playing.md#the-windows) stand in for the others.

The player on the gear page, and in the equipment window of Steam, is
[an image that is taken in the same way as the portrait](player-frame.md#the-portrait). It has as many pixels as the
hole of the page has on the screen, or as the whole window and the 50 rows below it. `scene::figure_of` has the camera
shot, `scene::collectors_figure` or `scene::steam_figure`. The image is drawn over black and over white, and from the
two `ui::cut_out` finds what shows beside the player.

The pages are built on these parts of `game/`:

- **The pointer** is a `Pointer` (`ui_pointer.h`): its place in pixels of the screen, whether the left button is held,
  and the press, the release or the steps of the wheel of one event.
  - `Ui::handle` gives it to the page on top with each event of the mouse (`Ui::use_pointer`), so that a press and its
    release within one frame are both seen, each once.
  - Between events `Ui::pointer_` has the place, for what is under the pointer.
  - When the window of the program loses the focus, the left button no longer counts as held, without a release. So a
    drag ends and moves nothing.
  - A press or the wheel over a plain window is for that window alone.
- **What is open** is an `OpenWindows` (`ui_windows.h`). It holds one window by its [role](README.md), with its page,
  the item that the quantity box is open for, and the bags in the order in which they were opened. The pages of the pack
  are the tabs of the Collector's Edition, and the pages of the character are the two windows of Steam. The keys and Esc
  do what is described above. V and the bags only work while Steam's own part shows the character and the pack.
  [The page of the mouse and the help](options.md#what-this-engine-does) open in place of a window, and no key opens a
  window over them.
- **`ui_pages.cpp`** reads the art of the pages, adds their sprites and does what a press asks. So far it has the
  character page, the equipment window, the window of the classes, the bags and
  [the two lock screens](lock-screen.md#the-lock-screen). `ui_pack.cpp` has the pack and the worn gear. The button
  INVENTORY opens the pack on the tab KEYS.
- **The bags** are what a game of Steam has for the role `Inventory`, unless the settings ask for the plain window.
  `ui::SteamBags` (`engine/ui/steam_bag.h`) draws them and says what a press is on. `ui::make_grey` makes the grey icons
  when the art is read, as it does for the icons of the classes.
- **What the pointer holds** is a `HeldItem` (`ui_held_item.h`). It is an item or a kit, known by its slot, or what came
  off [the action bar](quick-slots.md#the-action-bar-of-steam-here), known by the number of the item. It says which
  move, drop, mending or use an event of the mouse asks for, and `Ui::perform` has the player do it. The pointer lets go
  of an item that is no longer in its slot. `Ui::add_held_item` draws the held item after all pages.
- **What is worn** shows in no bag, only in the equipment window. So somebody who asks for the plain window of the
  character also needs the plain window of the pack, to put gear on.

Not as in the game:

- A page takes the wheel, while in the game the wheel moves the camera there.
- The plain window of the pack lists everything at a lock too, and keeps the chosen lockpick when it closes.
- The bags do not choose a lockpick. So in a game of Steam, the button INVENTORY of both lock screens, Steam's plain one
  and that of the Collector's Edition, only helps together with the plain window of the pack.
- The pointer lets go of what it holds when it is no longer shown and when the window of the program loses the focus.
  The item stays in its slot.
- The line of a learned spell is among those of what the player picked up.
- Of the presses that the game answers with a sound alone, only those with what came off the action bar make one, and
  those on the bar with a kit on the pointer.

## Open points

- Whether a player of Steam can walk while a window is open.
