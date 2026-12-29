# Treasure and shop stock

How the records of `D6TREAS.DAT` and `D6TRLIST.DAT` become items. The file layouts are in
[../formats/data-tables.md](../formats/data-tables.md). Everything here was read from the
Collector's Edition executable; the list pick and the routine of what breaks were compared with
the Steam executable and behave the same there.

| Routine | 1.5C | steam |
|---|---|---|
| Roll `base + count × (1..sides)` | `004462f0` | `004588e0` |
| Pick an item from the lists of one entry | `0053ca80` | `0056fca0` |
| Read slot `n` of a list, for shop stock | `0053cc30` | `0056fef0` |
| Treasure of a prop that breaks | `0042a6f0`, `0053b420` | `00436490`, `0056e610` |
| Treasure dropped beside a prop | `0053b860` | `0056eaa0` |
| Items a creature carries | `00492930`, `00492810` | |
| Pick one entry of a creature's first treasure | `0053e270` | |
| Stock of a shop | `004cfbc0` | |

"Random below `n`" means an integer from 0 to `n − 1`, each equally likely.

## Rolling a treasure record

The 10 entries are taken in order. An empty entry is skipped. For any other entry a number
below 100 is drawn, and the entry yields something only if that number is below its chance.

- **Kinds 1 and 2** yield the item whose number is the entry's roll.
- **Kind 3** yields an item from a list, as described below.
- **Kind 4** yields no item. The roll is an amount of experience that every active party
  member receives.

A result of item 0 means nothing.

### Choosing the list

An entry of kind 3 names up to three lists and two weights. A number below 100 is drawn:
below the first weight it selects the first list, below the sum of both weights the second,
otherwise the third. A missing second list stands for the first and a missing third for the
second, so an entry with one list and any weights always uses that list.

### Choosing from the list

The list is read as 10 pairs of slots. Pairs whose first slot is 0 are left out, and one of
the others is chosen at random. If the second slot of the pair is larger than
the first, the result is a random item number from the first to the second, both included.
Otherwise it is the first.

### The better of two

For containers and props, the game first asks whether the party member involved has the
heraldry [The Fool of Fortune](character-growth.md#the-heraldries) (`1.5C` `004eb3e0`). If so,
each item entry has one chance in three of being rolled a second time, and the more valuable
of the two items is kept.

## Where treasure is used

- **Props that break.** [Breaking one](prop-animation.md#a-prop-that-breaks) rolls a treasure
  record and places the items beside it, and the prop is marked so that it yields only once.
  The record does not come from the prop: a number below 100 is drawn, with 5 added for prop 33,
  the larger crate, and gives record 282 below 60, 283 below 90 and 284 from there. In segments
  45 to 48 and 50 it is the next record two times in three.
- **Props in a scene trap table.** A second routine does the same and spreads the items
  over five spots around the prop. It takes the treasure number from the prop's record in
  `D6TRAPnn.DAT` and runs when that prop is opened, see
  [scene-logic.md](scene-logic.md#traps).
- **Creatures.** At spawn the two treasure records of the monster record are rolled into the
  creature's inventory, which holds 10 items. Items from the second record are flagged
  `0x40` in the inventory. A creature without a first record whose value at creature offset
  0x0E is 87 to 90 gets a random record instead: 168 to 175 for 87 to 89, 202 to 210 for 90.
  That value is set at spawn and not traced yet.
- **One routine** picks a single entry of a creature's first treasure record. It considers
  kinds 1 and 3, and kind 2 only when its chance is below 100, and it accepts the item only
  if bit 0 of the item's flags is clear and its category is one of 1, 4, 5, 7, 8, 9, 11, 14,
  17, 20, 21 and 22. What triggers it is not read yet.

## Shop stock

An NPC whose record has a stock capacity above 0 gets a stock of that many slots, filled
from its two stock treasure records when its `D6NPC.DAT` record is loaded. Kind 1 entries are ignored, so
shops never stock gold. Items that do not exist are skipped.

For the first record, each entry that passes its chance adds:

- **Kind 2 with no count or sides:** the item itself.
- **Kind 2 with a count and sides:** a run of the items that follow the base number. The
  length of the run is 1 plus a random number below `count × sides`, and each item of the
  run has to pass the entry's chance again.
- **Kind 3:** every item of the first list, read as up to 20 item numbers that stop at the
  first 0. The other two lists and the weights are not used.

Filling from the first record stops 2 slots short of the capacity. A single item that has
bit 0 of its flags set is still accepted then, and goes into the last slot.

The second record is read the same way with three differences: an entry that fails its
chance still passes half of the time, the items are flagged `0x40` in the stock, and filling
continues up to the capacity, or 1 slot short of it for list items.

## Not yet known

- What the `0x40` flag on carried and stocked items does.
- The condition for the second roll.
- Whether the Steam routines for creatures and shops differ from the Collector's Edition ones. Their record
  sizes do: a stock entry is 20 bytes in 1.5C and 48 on Steam.
- What the Steam routine that drops treasure beside a prop does with the level of the prop's
  [lock or trap](scene-logic.md#traps), which it is given and the Collector's Edition's is not.
