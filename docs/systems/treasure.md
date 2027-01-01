# Treasure and shops

This page explains how the game decides what chests, broken props, dead creatures and shops hold. The tables behind
these decisions are in [the data tables](../formats/tables/data-tables.md).

**Source:** the code of the Collector's Edition. The rolling of a record, and what containers, broken props and the dead
drop, were compared with Steam. The page points out the differences.

| Routine | 1.5C | Steam |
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

A treasure record has 10 entries, and the game takes them in order. It skips an empty entry. For any other entry it
draws a number below 100. The entry gives something only if that number is below the entry's chance.

- **Kinds 1 and 2** give the item whose number is the entry's roll.
- **Kind 3** gives an item from a list, as described below.
- **Kind 4** gives no item. The roll is an amount of experience that every active player character receives.

A result of item 0 means nothing.

### Choosing the list

An entry of kind 3 names up to three lists and two weights. The game draws a number below 100:

- Below the first weight, it picks the first list.
- Else, below the sum of both weights, it picks the second list.
- Otherwise it picks the third list.

If the second list is missing, the first list stands in for it. If the third list is missing, the second stands in for
it. So an entry with one list always uses that list, whatever its weights are.

### Choosing from the list

The game reads the list as 10 pairs of slots. It leaves out the pairs whose first slot is 0, and picks one of the other
pairs at random. If the second slot of the pair is larger than the first, the result is a random item number from the
first to the second, both included. Otherwise the result is the first slot.

### The Fool of Fortune's second roll

For containers and props, the game first asks whether the player character involved has the heraldry [The Fool of
Fortune](character-growth.md#the-heraldries) (`1.5C` `004eb3e0`). If so, each item entry has one chance in three of
being rolled a second time. The game keeps the more valuable of the two items.

## Where treasure is used

- **Props that break.** [Breaking one](prop-animation.md#a-prop-that-breaks) rolls a treasure record and places the
  items beside the prop. The prop is marked, so that it gives items only once. The record does not come from the prop.
  The game draws a number below 100, and adds 5 for prop 33, the larger crate. The result gives record 282 below 60,
  record 283 below 90 and record 284 from there. In segments 45 to 48 and 50, the game takes the next record two times
  in three.
- **Props in a scene trap table.** A second routine throws the items out in front of the prop, the way the prop faces,
  to five spots side by side that are used in turn. It takes the treasure number from the prop's record in
  `D6TRAPnn.DAT` and runs when that prop is opened, see [scene-logic.md](scene-logic.md#traps).
- **Creatures.** When a creature spawns, the game rolls the two treasure records of its monster record into the
  creature's inventory. The inventory holds 10 items, including what the creature wears. Items from the second record
  are flagged `0x40` in the inventory. Nobody ever gets those items: the creature does not drop them. A creature without
  a first record whose body type is 87 to 90 gets a random record instead: 168 to 175 for body types 87 to 89, and 202
  to 210 for body type 90.
- **One routine** picks a single entry of a creature's first treasure record. It considers entries of kinds 1 and 3, and
  of kind 2 only when the chance is below 100. It accepts the item only if bit 0 of the item's flags is clear and the
  item's category is one of 1, 4, 5, 7, 8, 9, 11, 14, 17, 20, 21 and 22. What triggers this routine is not read yet.

## What the dead leave

**In the Collector's Edition** nobody searches a body. When a creature dies, what it had attached to a bone falls beside
it, except what is bound to its owner. What its first treasure gave falls in the same way. Quest items that the creature
wore and that did not fall then lie there once the body is gone.

**In Steam** the body keeps up to 10 items: first the creature's quest items, then what it had attached to a bone, then
its treasure. Of the attached items, these are lost:

- items that are bound to their owner,
- ammunition,
- thrown weapons,
- items that cannot be picked up,
- two times in three, items that the shops never run out of.

These items fall beside the body:

- an item with a text or a [trigger](../formats/tables/item-table.md) of its own for when it is picked up,
- whatever there is no more room for,
- everything that body types 53, 56, 85, 156 and 157 have. These bodies are gone 0.1 seconds after they have fallen, in
  both versions.

**In both** versions, what a creature carried without wearing it falls in the same way as its treasure. This is the gold
of [its thefts](creature-behaviour.md#stealing). The treasure only had the room that this gold left of the ten slots.
The Collector's Edition lets every item in the ten slots fall, except an item in a slot that has one of two flags, 0x01
and 0x40 (`0053dd80`).

Two seconds after a creature dies, the player can search the body: using the body opens a window with what it holds. The
use key [finds the body](scene-logic.md#using-a-prop) within 4,096 and in a clear line, as it finds an NPC (`0041d900`).
Blue stars rise over the body, and the body stays for as long as it holds anything.

A body lies there for 5 seconds in the Collector's Edition (`0041ba50`). In Steam it lies there for 15 seconds, which
begin once the body holds nothing (`00427eb0`).

## How long an item lies there

Items that a prop dropped stay. Items that a creature left or that a player [dropped](inventory.md#dropping-an-item)
stay if they are quest items. Otherwise they disappear after this time (1.5C `0053cc90`, Steam `00570060`):

| Item | Seconds |
|---|---|
| Ammunition | 0 |
| A thrown weapon | 5 |
| An item with an effect when it is used | 120 |
| Any other item | 60 |

An item does not disappear while a player is within 2,048 units of it, unless it cannot be picked up or was [shot or
thrown](combat/missiles.md#how-a-missile-flies). It disappears at once when all players are farther than 18,432 from it.

## Quality and bonuses of found items

In the Collector's Edition every item is exactly as its record says, and undamaged. In Steam, the weapons, the armour,
the shields and the jewellery have [quality 6 in the item table](../formats/tables/item-table.md). Quality 6 means that
the game rolls the item. The roll depends on a level:

| Found | Level |
|---|---|
| In a prop with a [lock or a trap](scene-logic.md#traps) | The level of the prop's record |
| On a dead creature, or beside it | The creature's level / 5 + random below 3 − 1, 1 at the least. An item on the body is rolled when the player takes it |
| In a prop that breaks, placed in a level, or given by a script | None: the item is not rolled, and stays at quality 6 |

Let g be the level, from 1 to 10. The game rolls the quality and the grade like this:

1. **Below 3**: the quality is 2 with a chance of 5 × g percent, else 1. At g = 2, one in ten of the items that are
   better than 1 has quality 3.
2. **From 3 on**, the game draws a number r below 100. If r is below 90, g falls by 1 + random below 3, to 2 at the
   least. If r is then below 95 − 2 × g, the quality is 2 one time in ten and else 1. Otherwise the quality is 3, but it
   can be 4 instead. The chance of 4 is 5 % plus 3 % × the [factor of the
   difficulty](../formats/configuration.md#configdat-steam) without its fraction: 6, 8, 11 or 14 % in all. If g
   is above 5, an item of quality 4 becomes quality 5 with the same chance.
3. **Quality 1** becomes the lowest quality of the item's record, when that is above 0. An item of quality 1 has no
   grade and no bonus.
4. **The grade** of any other item is g. [Combat](combat/steam.md#the-damage-of-an-attack) calls the grade the quality
   of a weapon or a piece of armour, and counts an item without a grade as 1.

An item of quality 2 or better has bonuses. Their size depends on a factor t, which is 2 for quality 4, 3 for quality 5,
and 1 otherwise.

- A weapon does (g + 1) × t percent more damage. Anything else adds armour: 3 × g for quality 2, else 5 × g × t. An item
  of quality 2 has no other bonus.
- An item of quality 3 or better also gets one of four mixes. Each part of a mix has the size g × t:
  1. an attribute,
  2. an attribute and a bonus of the gear,
  3. a bonus of the gear and two different attributes,
  4. two different attributes and a resistance.
- The value of g decides the mix. Below 4 it is the first mix, and at 4 the second. At 5 a weapon has the third mix, and
  anything else the third or the fourth. Above 5 any of the mixes comes up, but a weapon never has the fourth.
- The attributes are any except Honor. A bonus of the gear is the parry, the strike, critical hits, the attack delay,
  the influence or the power. The [numbers of the bonuses](../formats/tables/item-table.md#item-instances) are with the
  item's record.

**The kit of a new character** is not rolled: an item of quality 6 gets its lowest quality, and grade 1, or grade 2 when
that quality is above 2 (`0052cf40`).

## Picking an item up

- **Gold** (category gold) gives `value` plus a random number below `quantity - value`, with up to a quarter more for
  The Fool of Fortune. It is 1 at least.
- **An item that stacks** comes as many times as its `quantity` says. The exceptions are a crystal and a stone: their
  `quantity` is [what one of them holds](spells.md#what-a-cast-takes).
- **A reagent**: in the Collector's Edition, a player with [Alchemy](spells.md) gets more of it. Steam does not check
  the skill here.
- **An item that blows up** is lost, see [launching effects](effects/launching.md).
- **A trigger** sets a state flag. Trigger 4 sets flag 65 of segment 49, 6 sets flag 23 of segment 48, 7 sets flag 37 of
  segment 0, 8 sets flag 136 of segment 45 and 9 sets flag 23 of segment 9. Trigger 3 sets flag 130 of segment 45, for
  one item that is placed there. Trigger 2 switches [random encounters](../formats/tables/segment-table.md) on.

## Shop stock

An NPC whose record has a stock capacity above 0 gets a stock of that many slots. The stock is filled from the NPC's two
stock treasure records when its `D6NPC.DAT` record is loaded. The game ignores entries of kind 1, so shops never stock
gold. It skips items that do not exist.

For the first record, each entry that passes its chance adds:

- **Kind 2 with no count or sides:** the item itself.
- **Kind 2 with a count and sides:** a run of the items that follow the base number. The length of the run is 1 plus a
  random number below `count × sides`, and each item of the run has to pass the entry's chance again.
- **Kind 3:** every item of the first list, read as up to 20 item numbers that stop at the first 0. The other two lists
  and the weights are not used.

Filling from the first record stops 2 slots short of the capacity. Even then, a single item that has bit 0 of its flags
set is still accepted, and goes into the last slot.

The game reads the second record in the same way, with three differences:

- An entry that fails its chance still passes half of the time.
- The items are flagged `0x40` in the stock.
- Filling continues up to the capacity, or 1 slot short of it for list items.

## What this engine does

- `odl::rules::rolled_treasure` rolls a record. `roll_loot` and `loot_left_on_corpse` say what a creature leaves, on its
  body and beside it.
- `odl::rules::rolled_make` makes a find, and `make_in_a_kit` makes what a new character is given. An
  `odl::data::ItemMake` stays with the item from where it lies to whoever carries it.
- `odl::simulation::GroundItems` has the items that lie in a level or on the overworld: the items that are placed there
  and the items that something has dropped.
- `odl::simulation::Simulation` drops items, lets the player pick one up (`pick_up`), and lets the player take one from
  a body (`take_from`) or [drop one that the player carries](inventory.md#what-this-engine-does) (`drop_carried`). [A
  saved game](../formats/engine-saves.md#what-became-of-a-segment) holds what has become of the items.
- The player searches a body in [a window](ui/loot-and-spells.md#the-loot-window-here). An item that is taken leaves its
  place empty, and the others stay in theirs. The search goes on at any distance from the body, until the player closes
  the window or dies, or the body holds nothing any more.

Differences from the game:

- An item is at once where it lands: it does not fly there.
- The text of an item is not shown.
- The bonuses to the critical hits, the power and the influence do not yet add anything to the player who wears the
  item.
- In the Collector's Edition, items that are made alike are counted together, where the game has a place for each.
- The bodies that the game removes after 0.1 seconds lie there as long as any other body.
- A creature rolls its treasure when it dies, not when it spawns. So nobody can steal any of it.
- Nothing checks whether a wall is between the player and the item.

## Open points

- What the `0x40` flag on stocked items does.
- The condition for the second roll.
- Whether the Steam routines for shops differ from the routines of the Collector's Edition. Their record sizes differ: a
  stock entry is 20 bytes in 1.5C and 48 on Steam.
