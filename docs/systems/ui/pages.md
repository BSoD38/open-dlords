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
| At a time | One page, with the pack beside it | One window and any number of bags |

Behind a page of the Collector's Edition [the creatures and the random encounters stand
still](message-box.md#what-stands-still-meanwhile) in a game alone. Nothing stops behind the windows
and the bags of Steam.

A text of the Collector's Edition is at its top left corner, and "centred on 104" gives the
middle of its width. A text of Steam stands on the line that is given, as in [the lock
screen](lock-screen.md#in-steam). Numbers in brackets after a text are those of
`D6STRING.DAT`. Positions of the Collector's Edition are in pixels of a screen of 800 × 600,
from its top left corner; W is the width of the screen, and what is given from W moves with
the right edge. Those of Steam are in [the layout](drawing.md#how-large-it-is-on-the-screen).

| Page | What it covers |
|---|---|
| [The pages of the Collector's Edition](pages-collectors.md) | The pack, the worn gear, the quantity box, the mixture and the character page |
| [The windows of Steam](pages-steam.md) | The bags, the equipment window, and the class and skill window |
| [The description of an item](item-description.md) | The text that appears for what is under the pointer |

## What the code here does

The pack, the worn gear and the page of the character of the Collector's Edition are drawn, and so are
Steam's bags, its equipment window and its window of the classes and the skills. [Plain
windows](../../playing.md#the-windows) stand in for the others.

The player on the page of the gear, and in the equipment window of Steam, is [an image that is taken
as the portrait is](player-frame.md#the-portrait), in as many pixels as the hole of the page has on the
screen, or as the whole window and the 50 rows below it. `scene::figure_of` has the shot,
`scene::collectors_figure` or `scene::steam_figure`. It is drawn over black and over white, by which
`ui::cut_out` finds what shows beside it.

What the pages are built on is in `game/`:

- **The pointer** is a `Pointer` (`ui_pointer.h`): its place in pixels of the screen, whether the
  left button is held, and the press, the release or the steps of the wheel of one event.
  `Ui::handle` gives it to the page on top with each event of the mouse (`Ui::use_pointer`), so
  that a press and its release within one frame are both seen, each once. Between events
  `Ui::pointer_` has the place, for what is under it. When the window of the program loses the
  focus the left button is held no more, without a release, so a drag ends and moves nothing.
  A press or the wheel over a plain window is for that window alone.
- **What is open** is an `OpenWindows` (`ui_windows.h`): one window by its [role](README.md), with
  its page, the item that the quantity box is open for, and the bags in the order in which
  they were opened. The pages of the pack are the tabs of the Collector's Edition, and those of
  the character are the two windows of Steam. The keys and Esc do what is described above. V and
  the bags are there only while Steam's own part shows the character and the pack.
- **`ui_pages.cpp`** reads the art of the pages, adds their sprites and does what a press asks.
  So far it has the page of the character, the equipment window, the window of the classes, the bags and
  [the two lock screens](lock-screen.md#the-lock-screen), and `ui_pack.cpp` has the pack and the worn gear. The
  button INVENTORY opens the pack on the tab KEYS.
- **The bags** are what a game of Steam has for the role `Inventory`, unless the settings ask for
  the plain window. `ui::SteamBags` (`engine/ui/steam_bag.h`) draws them and says what a press is
  on, and `ui::make_grey` makes the grey icons when the art is read, as those of the classes.
- **What the pointer holds** is a `HeldItem` (`ui_held_item.h`), an item or a kit by its slot. It
  says which move, drop, mending or use an event of the mouse asks for, and `Ui::perform` has the
  player do it. It lets go of an item that is no longer in its slot. `Ui::add_held_item` draws it
  after all pages.
- **What is worn** shows in no bag, but in the equipment window alone. Who asks for the plain window
  of the character needs that of the pack too, to put gear on.

Not as in the game:

- A page takes the wheel, which moves the camera there.
- The plain window of the pack lists every item for a lock and keeps the choice when it closes.
- The bags do not choose a lockpick. So in a game of Steam the button INVENTORY of the plain lock
  screen and of that of the Collector's Edition helps only beside the plain window of the pack.
- The pointer lets go of what it holds when neither a bag nor the equipment window is open and when the
  window of the program loses the focus. The item stays in its slot.
- The text of an item is in a plain window, which closes with the bags. The line of a learned spell
  is among those of what the player picked up.
- A press that the game answers with a sound alone gives none.

## Open points

- Whether a player of Steam can walk while a window is open.
