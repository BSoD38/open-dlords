# Treasure and shops

How the game decides what chests, broken props, dead creatures and shops hold. The tables behind it are in [the data
tables](../formats/tables/data-tables.md).

**Source:** the code of the Collector's Edition. Rolling a record, and what containers, broken props and the dead drop, were
compared with Steam; the differences are pointed out.

| Routine | 1.5C | steam |
|---|---|---|
| Roll `base + count × (1..sides)` | `004462f0` | `004588e0` |
| Pick an item from the lists of one entry | `0053ca80` | `0056fca0` |
| Read slot `n` of a list, for shop stock | `0053cc30` | `0056fef0` |
| Treasure of a prop that breaks | `0042a6f0`, `0053b420` | `00436490`, `0056e610` |
| Treasure dropped beside a prop | `0053b860` | `0056eaa0` |
| Items a creature carries | `00492930`, `00492810` | |
| What the dead leave, and how it is spread | `0053dd80`, `0053d540` | `00571230`, `005709b0` |
| What a body leaves once it is gone | `0053e050` | |
| How long an item lies there | `0053cc90`, `0053cda0` | `00570060`, `00570170` |
| Picking an item up | `0042a810`, `0044be20` | `004365b0`, `0045ed20` |
| How a find is made | | `0045e020` |
| The window of a body that is searched | | `00453920`, `0044c440`, `004c9550`, `004c9300` |
| Pick one entry of a creature's first treasure | `0053e270` | |
| Stock of a shop | `004cfbc0` | |

"Random below `n`" means an integer from 0 to `n − 1`, each equally likely.

## Rolling a treasure record

The 10 entries are taken in order. An empty entry is skipped. For any other entry a number
below 100 is drawn, and the entry yields something only if that number is below its chance.

- **Kinds 1 and 2** yield the item whose number is the entry's roll.
- **Kind 3** yields an item from a list, as described below.
- **Kind 4** yields no item. The roll is an amount of experience that every active player
  character receives.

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

For containers and props, the game first asks whether the player character involved has the
heraldry [The Fool of Fortune](character-growth.md#the-heraldries) (`1.5C` `004eb3e0`). If so,
each item entry has one chance in three of being rolled a second time, and the more valuable
of the two items is kept.

## Where treasure is used

- **Props that break.** [Breaking one](prop-animation.md#a-prop-that-breaks) rolls a treasure
  record and places the items beside it, and the prop is marked so that it yields only once.
  The record does not come from the prop: a number below 100 is drawn, with 5 added for prop 33,
  the larger crate, and gives record 282 below 60, 283 below 90 and 284 from there. In segments
  45 to 48 and 50 it is the next record two times in three.
- **Props in a scene trap table.** A second routine throws the items out ahead of the prop,
  the way it faces, to five spots side by side that are taken in turn. It takes the treasure
  number from the prop's record in `D6TRAPnn.DAT` and runs when that prop is opened, see
  [scene-logic.md](scene-logic.md#traps).
- **Creatures.** At spawn the two treasure records of the monster record are rolled into the
  creature's inventory, which holds 10 items with what it wears. Items from the second record
  are flagged `0x40` in the inventory, and nobody ever gets those: they are not dropped. A
  creature without a first record whose body type is 87 to 90 gets a random record instead: 168 to
  175 for body types 87 to 89, 202 to 210 for 90.
- **One routine** picks a single entry of a creature's first treasure record. It considers
  kinds 1 and 3, and kind 2 only when its chance is below 100, and it accepts the item only
  if bit 0 of the item's flags is clear and its category is one of 1, 4, 5, 7, 8, 9, 11, 14,
  17, 20, 21 and 22. What triggers it is not read yet.

## What the dead leave

**In the Collector's Edition** nobody searches a body. What it had attached to a bone falls
beside it as it dies, but for what is bound to its owner, and so does what its first treasure
gave. Quest items that it wore and that did not fall then lie there once the body is gone.

**In the Steam release** the body keeps up to 10 items: first its quest items, then what it had
attached to a bone, then its treasure. Of what was attached, these are lost: what is bound to its
owner, ammunition, thrown weapons, what cannot be picked up, and two times in three what the
shops never run out of. Beside the body fall:

- an item with a text or a [trigger](../formats/tables/item-table.md) of its own for when it is
  picked up;
- whatever there is no more room for;
- everything of body types 53, 56, 85, 156 and 157, which are gone 0.1 seconds after they have
  fallen, in both releases.

**In both**, what a creature carried without wearing it falls as its treasure does: the gold
of [its thefts](creature-behaviour.md#stealing). The treasure had only the room that this left
of the ten slots. The Collector's Edition lets every item of the ten slots fall but those
with one of two flags of the slot, 0x01 and 0x40 (`0053dd80`).

Two seconds after its death the body can be searched: using it opens a window with what it
holds. The use key [finds it](scene-logic.md#using-a-prop) within 4,096 and in a clear line, as
it does an NPC (`0041d900`). Blue stars rise over it, and it stays for as long as it holds
anything.

A body lies there for 5 seconds in the Collector's Edition (`0041ba50`). In the Steam release it
does for 15 (`00427eb0`), which begin once it holds nothing.

## How long an item lies there

What a prop dropped stays. What a creature left or a player [dropped](inventory.md#dropping-an-item)
stays when it is a quest item, and is gone otherwise after (1.5C `0053cc90`, Steam `00570060`):

| Item | Seconds |
|---|---|
| Ammunition | 0 |
| A thrown weapon | 5 |
| One with an effect when it is used | 120 |
| Any other | 60 |

It does not go while a player is within 2,048 units of it, unless it cannot be picked up or
was [shot or thrown](combat/missiles.md#how-a-missile-flies). It goes at once when all are farther than
18,432 from it.

## How a find is made

In the Collector's Edition every item is as its record says, and whole. In the Steam release the
weapons, the armour, the shields and the jewellery have [quality 6 in the item
table](../formats/tables/item-table.md), which stands for one that is rolled. The roll goes by a level:

| Found | Level |
|---|---|
| In a prop with a [lock or a trap](scene-logic.md#traps) | That of its record |
| On a dead creature, or beside it | That of the creature / 5 + random below 3 − 1, 1 at the least. What is on the body is rolled when it is taken |
| In a prop that breaks, placed in a level, or given by a script | None: it is not rolled, and stays at quality 6 |

With g the level, from 1 to 10:

1. **Below 3**: quality 2 with 5 × g percent, else 1. At g = 2 one in ten of the better ones is of
   quality 3.
2. **From 3 on** a number r below 100 is drawn. Below 90, g falls by 1 + random below 3, to 2 at the
   least. If r is then below 95 − 2 × g, the quality is 2 one time in ten and else 1. Otherwise
   it is 3; with 5 % and 3 % × the [factor of the difficulty](../formats/configuration.md#configdat-steam-release)
   more, without its fraction, it is 4: 6, 8, 11 or 14 % in all. Of those, with g above 5, by the same
   chance it is 5.
3. **Quality 1** becomes the lowest quality of the record, when that is above 0. It has no grade and
   no bonus.
4. **The grade** of any other is g. It is what [combat](combat/steam.md#the-damage-of-an-attack)
   calls the quality of a weapon or a piece of armour, where one without a grade counts as 1.

One of quality 2 or better has bonuses, with t = 1, or 2 for quality 4 and 3 for quality 5:

- A weapon does (g + 1) × t percent more damage. Anything else adds armour: 3 × g for quality 2,
  else 5 × g × t. Quality 2 has nothing more.
- Then one of four mixes, each part by g × t: an attribute (below 4); an attribute and
  something of the gear (4); something of the gear and two different attributes; or two different
  attributes and a resistance. At 5 a weapon has the third mix, and anything else the third or the
  fourth. Above 5 any of them comes up, but a weapon never has the fourth.
- The attributes are any but Honor. What is of the gear is the parry, the strike, critical
  hits, the attack delay, the influence or the power. The [numbers of the
  bonuses](../formats/tables/item-table.md#item-instances) are with the item's record.

**The kit of a new character** (`0052cf40`) is not rolled: an item of quality 6 gets its lowest
quality, and grade 1, or 2 when that quality is above 2.

## Picking an item up

- **Gold** (category gold) becomes `value` and a random number below `quantity - value`, with up
  to a quarter more for The Fool of Fortune. It is 1 at least.
- **What stacks** comes as many times as its `quantity` says, but for a crystal and a stone: that is
  [what one of them holds](spells.md#what-a-cast-takes).
- **A reagent** in the Collector's Edition comes in greater number to one with
  [Alchemy](spells.md). The Steam release does not ask for the skill here.
- **An item that blows up** is lost, see [launching effects](effects/launching.md).
- **A trigger** sets a state flag: 4 sets flag 65 of segment 49, 6 flag 23 of segment 48, 7 flag 37
  of segment 0, 8 flag 136 of segment 45 and 9 flag 23 of segment 9. Trigger 3 sets flag 130 of
  segment 45, for one item that is placed there. Trigger 2 switches [random
  encounters](../formats/tables/segment-table.md) on.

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

## What the code here does

- `odl::rules::rolled_treasure` rolls a record, and `roll_loot` and `loot_left_on_corpse` say what a
  creature leaves, on its body and beside it.
- `odl::rules::rolled_make` makes a find, and `make_in_a_kit` what a new character is given.
  An `odl::data::ItemMake` goes with the item from where it lies to who carries it.
- `odl::simulation::GroundItems` has the items that lie in a level or on the overworld: those
  that are placed there and those that something has dropped.
- `odl::simulation::Simulation` drops them, has the player pick one up (`pick_up`), and has it
  take one from a body (`take_from`) or [drop one that it
  carries](inventory.md#what-the-code-here-does) (`drop_carried`). What has become of them is in [a saved
  game](../formats/engine-saves.md#what-became-of-a-segment).

Not as in the game:

- An item lies where it lands at once: it does not fly there.
- The text of an item is not shown.
- Of the bonuses of an item, those to the critical hits, the power and the influence add nothing yet
  to who wears it.
- In the Collector's Edition items that are made alike are counted together, where the game has a place
  for each.
- The bodies that are gone after 0.1 seconds lie there as long as any other.
- A creature rolls its treasure as it dies, not as it is spawned. So nobody can steal any of it.
- Nothing asks whether a wall is between the player and the item.

## Not yet known

- What the `0x40` flag on stocked items does.
- The condition for the second roll.
- Whether the Steam routines for shops differ from the Collector's Edition ones. Their record
  sizes do: a stock entry is 20 bytes in 1.5C and 48 on Steam.
