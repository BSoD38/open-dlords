# Inventory: wearing, holding and using items

This page explains how a player puts items on and takes them off, changes weapons and drinks potions. What worn items do
in a fight is described in [combat](combat/README.md), and how they look on the player in [monsters and
items](monsters-and-items.md#what-a-player-wears-and-holds).

**Source:** the code of both versions.

| Routine | 1.5C | Steam |
|---|---|---|
| Puts an item on, or takes it off | `004df810` | `00509800` |
| The same for a weapon | `004df580` | `00509580` |
| Takes the item off a place | `004df510` | |
| Puts the hands in order | `004df250`, `004df1f0` | |
| Whether a player may put an item on | | `004f9a00`, `004f99c0` |
| The places an item can go to | | `004f9ba0` |
| Changes between the melee and the ranged weapon | `00419060` | in `00453d80` |
| Whether a player is free to act | `0048ed70` | |
| Uses an item | `00424070` | `00435460` |
| Launches the effect of the horn at a creature, and ahead of its user | `0041b540`, `0041b650` | `004278f0`, `004279f0` |
| Takes what is used off the stack | `00422c30` | `00424840` |
| The bonuses of what is worn | `004defe0` | `004fae80` |
| Drops an item | `004dd140` | `004f9db0` |
| Where a dropped item lands | `0053d540` | `005709b0` |
| Mends an item | `004dd460` | `00509890` |
| Identifies an item | `004dd300` | |
| Whether a new item is identified | `0044c320` | `0045e900`, `0045eb50` |
| Marks a duplicate item, and throws the cheapest duplicate away | `0044bdb0`, `0044c3c0` | |
| The slot that a new item gets | | `0052cb50`, `0045ed20`, `0045f010` |
| Moves an item to another slot | | `0044c1a0` |

## Equipment slots

An item goes to the place on the body for its category and kind. The item that is already there comes off.

| Item | Collector's Edition | Steam |
|---|---|---|
| Armour | One of each kind | The same, but robes (kind 2) and a torso (kind 0) share a place, and so do a pair of shoulder pieces and single ones (kinds 7 to 9) |
| Shield | One | One. It does not go with a second weapon or with a weapon for two hands, which come off |
| Any other jewellery: a belt, and in Steam a charm or necklace and bracers | One of each kind | The same |
| Rings | Four. The fifth takes the place of the last | Two. The third takes the place of the last |
| Trinkets (jewellery of kind 0) | Two | Cannot be worn |
| Weapons | A main hand, a second hand and a ranged weapon | The same |

The Collector's Edition lets anybody put on any item. A player can wear an item that asks for more strength or skill
than the player has, but the item then [takes something off the player's strike and
parry](character-growth.md#what-the-attributes-give) (`004def50`).

Steam refuses an item when the player

- is a man and the item has the flag `0x2000000`,
- has no level in the skill that a piece of armour, a melee weapon, a belt or bracers name,
- has no Shield (16) for a shield, no Throw Weapon (9) for a thrown weapon, or no Bow (10) for any other ranged weapon,
- has no Two-Hand Weapon (7) for a weapon for two hands. The player needs this skill as well as the skill of the weapon.

A magic weapon that can be used for attacks requires none of these.

In the Collector's Edition, the player puts on one item of a stack, and the rest stays in the pack. In Steam, the whole
stack goes on; only five helmets there stack at all. A weapon to throw is not a stack: its record is not stackable, so
it is one item, whatever its count says.

Ammunition cannot be put on in Steam either. Steam has a slot for ammunition (134), but the routine that says what can
be worn knows only weapons, armour, shields and jewellery (`004f99c0`).

## The hands

**Collector's Edition.** The game picks the hand itself:

- A weapon for two hands replaces the main weapon and the second weapon. The shield stays.
- With a level in Light Dual Weapons (7), a light weapon (skill 2) goes to the second hand when the main hand already
  has a weapon. With Medium Dual Weapons (8) as well, a medium weapon (skill 3) goes there too. Without Medium Dual
  Weapons, a medium weapon that is put on beside a light one takes the main hand, and the light weapon moves to the
  second hand.
- Any other melee weapon replaces the main weapon.
- A second weapon and a ranged weapon are not worn together: putting one on takes the other off.
- If the main hand is empty, the second weapon moves into it, or else the ranged weapon.

**Steam.** The player picks the hand:

- With Dual Weapon (8), the second hand takes a weapon of kind 0 that has the flag for the second hand (`0x20`) and is
  not for two hands. With Dual Two-Hand Weapon (49), it takes any weapon of kind 0. The player does not need the skill
  of the weapon itself, or a weapon in the main hand. Putting a weapon in the second hand takes off a shield. It also
  takes off a main weapon for two hands, unless the second weapon is for two hands as well.
- A weapon for two hands in the main hand takes off the second weapon and the shield. A shield also takes off a weapon
  for two hands.
- A ranged weapon has a place of its own, and putting it on takes nothing off.
- The main hand can be empty while the second hand holds a weapon. The first hit of a swing is then a hit of the bare
  hand, in the weapon stance of the second weapon (`004f9830`, `00498fb0`).
- The item that a new item replaces goes to the slot that the new item comes from. Any other item that comes off, from
  the other hand, goes [where a new item goes](#steams-inventory-slots). When there is no slot for it, nothing
  changes, and a sound says so.

### The melee and the ranged weapon

One key changes between the two weapons (Q, [`attack_mode` and `swap_weapon`](../formats/configuration.md#commands)).
The change happens once the player has finished the present action. The Collector's Edition also changes from a ranged
weapon to bare hands. Steam changes only to a weapon that is there.

In the Collector's Edition, a weapon that the player puts on is in the hand at once. The exception is a ranged weapon
that is put on beside a melee weapon. In Steam, putting a weapon on does not change whether the ranged weapon is in the
hand. That changes only when the player presses the key or the ranged weapon comes off.

The weapon stance picks the [combo](combat/swings.md#the-combos-of-a-player) and the animations. It is the stance of the
melee weapon that is worn, whichever weapon is in the hand (`004825a0`, Steam `00498fb0`). Facing a foe, a player with a
bow in the hand stands in animation 62, and any other player in animation 9.

## Using an item

A player can use an item when the player is on their feet, has the guard down and has finished the previous attack or
drink. The animation is action 52, and the player is busy for 1.8 seconds. With a crystal, the time is 1.5 seconds in
Steam and 2.75 seconds in the Collector's Edition.

| Effect | Collector's Edition | Steam |
|---|---|---|
| 1, health | The points that the item names | The same, but at least 15 % of the most hit points for one of up to 50 points, 35 % for up to 250, and 50 % above that |
| 10, mana | | The points that the item names, but at least 35 % of the most mana |
| 9, magic | Charges the other crystals | All the mana |

- An item that names no points gives all points.
- A player with the heraldry of the alchemist (10) gets a tenth more, and half the time one point on top.
- The use takes one item off the stack. A crystal is not used up, and neither is a spell, a rune or an ability of a
  class. [What a spell takes](spells.md#what-a-cast-takes) is another matter.
- In Steam, the item has a cooldown before it can be used again: 15 seconds for healing, 30 for mana and 600 for the
  crystal. The cooldown belongs to that place in the pack. The Collector's Edition has no cooldown.
- In Steam, a player who uses any item stops sneaking and is seen again: the use ends [statuses 2 and
  18](statuses.md#the-statuses) (`00435460`). The game ends them before it looks at the cooldown and the charges of the
  item. The Collector's Edition ends no status.

### Galdryn's Horn

One item has 1 for its [`invoke`](../formats/tables/item-table.md): Galdryn's Horn, item 115. It casts no spell, and
the code of the game says what it does. Both versions have the same rule.

A player can blow the horn whenever the player can use an item. The horn needs no charge, has no cooldown and is not
used up. Every time, cue 9 sounds, and [effect 128](effects/kinds.md#missiles) flies off. Both start at ¾ of the
player's height.

In two segments the horn calls a creature, one time:

| Segment | The horn calls when | Then it sets | The creature that it calls |
|---|---|---|---|
| 6 | flag 11 of the segment is 1, and flag 13 is 0 | flag 13 to 1 | The first one with NPC script 52, Volgar |
| 0, the overworld | flag 33 is 1, and flag 32 is 0 | flag 32 to 1 | The first one with NPC script 104, Galdryn |

- **When it calls**, the effect flies at the creature, to ¾ of its height. The player plays no animation and can act at
  once. If the creature is not there, the flag is set all the same, and the effect flies ahead.
- **In any other case** the player plays action 52 and is busy for 1.8 seconds, as with a potion, and the effect flies
  ahead.
- **Ahead** is the place 8,192 units in front of the player, or where the world stops that line. The game sets this
  place on the ground and raises it by ¾ of the player's height.

The effect carries no spell and hurts nobody. What counts is the flag, which the [scripts](npc-scripts.md) of the two
NPCs read:

- **Segment 6.** Script 52 goes for monster 487 while flag 11 is set. Once flag 13 is set, it clears flag 11, sets
  flag 12 and vanishes.
- **Segment 0.** Flag 33 belongs to [area](scene-logic.md#areas) 32, a square of 6,144 units with Galdryn in its
  middle. So it is 1 while a player character stands there. Script 104 only waits until flag 32 is set. Then Galdryn
  gets up, sides with the player and goes for monster 611, and triggers 98 to 100 break prop 421, which stands where he
  does. Once that monster is dead, his last conversation sets flag 34, which [ends the
  story](event-instructions.md#showing-a-text-and-ending-the-game).

## Duplicate items

In the Collector's Edition, every item that does not stack has its own place in the pack. When the player receives a
weapon, a piece of armour, a shield, a piece of jewellery or a key, and already has one of the same item, the new one is
marked as a duplicate (`0044be20`, `0044bdb0`). An item whose record has the flag 0x200000 is not marked. The duplicates
are [the junk](ui/pages-collectors.md#the-pack): the only tab that lists them is ALL, and they cannot be put on
(`004df810`). A click on a duplicate in that tab removes the mark if no other copy of the item is without a mark.

A player keeps at most 18 duplicates. A further duplicate replaces the one with the lowest `value`. If the `value` of
the new duplicate is lower still, the new one is lost instead (`0044c3c0`). Only in this second case does the game say
"%s DISCARDED" (5006, `004a9140`): it does not name an item that lost its place.

## Dropping an item

An item with one of the flags of 0x40001 cannot be dropped, and a worn item has to be taken off first. In both cases the
game only plays a sound. A dropped item falls 256 to 512 units from the player in any direction, as an item that a
creature leaves does. It disappears [after the same time](treasure.md#how-long-an-item-lies-there). The item keeps its
record, except for the marks for "worn" and "duplicate", so it is the same item when somebody picks it up.

- **In the Collector's Edition** the player can drop a part of a stack: [the quantity
  box](ui/pages-collectors.md#the-quantity-box) asks how many. Crystals, runes, rune spells and items that are not a
  stack are dropped whole. Of spellbooks, the player can only drop as many as have their charge, and the charges go with
  them.
- **In Steam** the whole stack is dropped.

## Mending

| | Collector's Edition | Steam |
|---|---|---|
| Needs | The skill Repair | A repair kit, an item of category 20 and kind 1 |
| Mends | 10 × Repair, less what was mended lately | 5 × (Repair + 5 × the `level` of the kit) |
| What | Anything with a `durability`, which none of the Collector's Edition's weapons has | Weapons, armour and shields that are worn off |
| Costs | The mended points count as tiredness, which goes away [as the skill says](character-growth.md#the-skills) | The kit, when a random number below the amount that it can mend is less than the amount that it did mend |

Neither version mends more than the wear of the item, which is `durability` less what the item has left. In the
Collector's Edition nothing happens while the player has no points left. In Steam, every repair that mends something
gives [skill experience](character-growth.md#attributes-and-skills) in Repair: 5 and a random number below 5 × the
`level` of the kit. A kit also works for a character without the skill.

## Identifying

An item with an `identify_level` above 0 has to be identified before the player sees [what it
does](ui/item-description.md). The item works the same before that.

**In the Collector's Edition** the character tries to identify an item with the skill Identify. The chance depends on d,
which is the skill, less the `identify_level`, less how tired the character is:

| d | Chance |
|---|---|
| 0 or more | Certain |
| −1, rested | 50 % |
| −2, rested | 25 % |
| Less, or tired | None |

A try that had a chance but fails makes the character as tired as the `identify_level`, and [the time that takes the
tiredness off](character-growth.md#the-skills) starts again. A try without a chance costs nothing, and neither does a
try that works. A try that works identifies every item of the same number in the pack (`0044c380`).

**In Steam** no class has the skill, and only a shop identifies. Items of `quality` 6 also have to be identified there,
each one by itself.

**A new item** is already identified in most cases:

| | Collector's Edition | Steam |
|---|---|---|
| Not identified | An item that the player picks up from the ground | An item that falls beside a dead creature out of [its treasure](treasure.md#what-the-dead-leave) |
| Except | An item like one that the player carries and that is identified | The same, unless the item is of quality 6 |
| Identified | An item from a script, an event, a shop, a theft or the kit of a new character | Any other item, such as one that lies on a body or in a chest |

## Steam's inventory slots

The pack of the Collector's Edition is a list of 256 places with no visible order. In Steam, the player sees the slots,
so an item stays where the player puts it. The 405 records of [the sheet](../formats/saved-games.md#the-character-sheet) are
divided like this:

| Slots | For |
|---|---|
| 0 to 119 | The six bags, 20 each |
| 120 to 139 | [What is worn](ui/pages-steam.md#the-equipment-window): helmet, necklace, shoulders, torso, belt, trousers, boots, gloves, bracers, two rings, main weapon, shield or second weapon, ranged weapon, ammunition |
| 140 to 299 | The spells that the character has learned, 40 slots each: arcane, crystals, nether, runes |
| 300 to 339 | The abilities of its classes |
| 340 to 389 | Reagents |
| 390 to 404 | Runes |

**A new item** goes to the first empty slot of its bag:

| Bag | Slots | Items |
|---|---|---|
| Weapons | 0 to 19 | Categories 1 to 3 |
| Armor | 20 to 39 | Armour, shields, belts |
| Jewelry | 40 to 59 | Other jewellery |
| Potions & Scrolls | 60 to 79 | Potions, scrolls, food, lights, lockpicks and kits, and a spell that the character cannot learn |
| Keys & Quest | 80 to 99 | Categories 0, 6 and 15 |
| Junk Bag | 100 to 119 | Any other |

- When its bag is full, the item goes to the first empty slot of the junk bag, and after that to the first empty slot of
  all six bags.
- **When all 120 slots are full, the item falls on the ground** where the player stands, as an item that a creature
  drops does, and the game shows INVENTORY FULL (5009).
- A spell that the character [can learn](spells.md#learning-mana-and-cooldowns), and does not know yet, goes straight to
  the slots of the spells, not to a bag.
- An item that stacks is added to the stack that the player already has, wherever that stack is, except among the spells
  and the abilities. This also works when the pack is full. Every other item takes a slot of its own.

**Moving an item to another slot** exchanges the contents of the two slots, whatever is in them. Stacks are not joined.
Items can be moved only from and to the slots of the bags and the slots for worn items.

An item that the player moves to a worn slot goes to its own place, whichever worn slot the player aimed at. The
exceptions are the two rings and the hand of a weapon:

- A weapon that cannot be in the second hand goes to the main hand.
- A weapon that the player cannot wear stays where it is, and a sound plays.
- Two weapons that would change hands both stay, unless each of them can be in the second hand.

An item that is moved from a worn slot to a bag changes places with the item in the bag slot only if that item goes to
the same place on the body. For this test, a ring goes to the first of the two ring places and a weapon to the main
hand. So the second ring and the second weapon never change places with anything.

## What this engine does

`odl::rules::Inventory` (`engine/rules/inventory.h`) has the rules of both versions:

- `can_put_on`, `put_on`, `take_off`, `swap_weapons`, `can_use` and `use`,
- `max_drop` and `drop`,
- `identify_chance` and `identify`,
- `worn_off`, `mendable`, `percent_once_mended`, `mend` and `mend_with_kit`.

`Character::ranged_in_hand` says whether the player holds the ranged weapon instead of the melee weapon. `CombatRules`
counts [what the worn items add](combat/engine.md), including the bonuses of a find.

`Simulation::drop_carried` drops an item. The item on the ground keeps the whole `Carried` for whoever picks it up.
`Carried::identified` is false only for a find that has to be identified. `Character::identify_fatigue` and
`repair_fatigue` say how tired the player is, and `recover_from_fatigue` takes the tiredness off as time passes in the
simulation. `Play` has `drop`, `mend_with_kit`, `identify` and `mend`, which [the
pages](ui/pages.md#what-this-engine-does) call.

`Carried::duplicate` marks the duplicates of a player of the Collector's Edition. `Simulation` has
`Inventory::set_duplicates_aside` mark them at the end of every update and when the player picks something up.
`discard_duplicate` throws an item away only when the player picks something up, so an older saved game loses nothing.
`keep_duplicate` takes the mark off.

`listed_in` (`engine/rules/pack_list.h`) gives what [a tab of the pack](ui/pages-collectors.md#the-pack) of the
Collector's Edition lists, in the order of the tab. `lockpicks_of` gives what the pack shows when it is open for a lock.

In Steam, every item has its slot in `Carried::slot`, including worn and learned items. `Character::place_in` finds the
item in a slot, and `odl::data::PackSlot` names the slots. In the Collector's Edition no item has a slot. The first
melee weapon among the items that a player carries is in the main hand, and the next one is in the second hand.

Every source of items adds an item without a slot (`Character::give`). `Simulation` then puts the item into the book or
into its slot with `Inventory::put_in_slots`, at the end of every update and when the player picks something up. An item
that does not fit goes on the ground beside the player. The kit of a new character and an older saved game get their
slots in the same way. `Inventory::move` moves an item from slot to slot, and `Play::move_item` lets the player do that,
for the bags and the equipment window.

`Simulation::take_notices` has the messages for the player, each an `odl::simulation::Notice`:

- an item that the player received,
- INVENTORY FULL for an item that fell beside the player,
- a duplicate that was thrown away,
- the notices that [switches](scene-logic.md#what-this-engine-does), [thieves](creature-behaviour.md#stealing) and
  [experience](character-growth.md#what-this-engine-does) add.

`Play::take_notices` adds new levels and spells. `text_of` in `game/ui.cpp` gives the line for each notice from the
texts of the game, and [the part for the notices](ui/notices.md#what-this-engine-does) shows it.

`Simulation::use_item` makes the player use an item. In a game of Steam it first ends statuses 2 and 18
(`Simulation::stop_hiding`). For the horn it calls `Simulation::blow_horn`
(`engine/simulation/horn.cpp`), which has the two places of the rule. `LevelScene::dress_player` and `OverworldScene::dress_player` show
what the player now wears and holds, and make the player [stand anew](creature-animation.md#when-a-players-equipment-changes).
They keep the models that they have loaded. The game program asks for this every frame, so that a piece of gear that
breaks also disappears from the body. The plain list of what the character carries ([the
windows](../playing.md#the-windows)) has the buttons.

Differences from the game:

- The pack of the Collector's Edition is never full here. In the game it has 256 places, and an item that does not fit
  lies beside the player (`0044be20`).
- The duplicate mark goes on an item from any source. It also goes on the second of two equal rings that a player in an
  older saved game wears, once one of the rings comes off.
- No shop identifies or mends anything. So in Steam an unidentified item stays unidentified.
- An item without a model for the ground cannot be dropped.
- `Inventory` handles the items that restore health, mana and the crystals, and the items that cure.
  [`SpellBook`](spells.md#what-this-engine-does) handles the items that cast a spell. Nothing brings the dead back.
- The horn looks for its creature among those of the level that the player is in, and passes over one that is gone.
  The game takes the first creature of the segment that has the script, and asks only that its slot is in use.
- In Steam, a use that the game refuses for the cooldown or for a missing charge ends statuses 2 and 18 too. Here only a
  use that takes place ends them. Whether the UI of the game asks for a use that is to be refused was not read.
- When a player comes from a saved game of the original, the ranged weapon is not in the hand until the key is pressed.

## Oddities of the original

- Collector's Edition: [Alchemy](treasure.md#picking-an-item-up) adds to reagents every time that they are picked up,
  including reagents that the player has dropped. The code here does the same.
- Steam: the bonus to the attack delay that a find rolls makes the delay longer, so the item slows down the player who
  uses it.
- Steam: a weapon for two hands that is moved from the second hand to an empty main hand ends up in a bag (`00509580`).
  Here it goes to the main hand.
- Steam: moving a weapon from the second hand to the main hand sends the main weapon to the second hand, even when that
  weapon cannot be there. The weapon is then in the slot without being worn (`00509480`). Here both weapons stay.

## Open points

- Nothing here was compared with the running game.
- Whether the routine that takes a weapon in hand (`004df580`, Steam `00509580`) breaks off the player's swing. The
  routine that it calls to dress the player [does not](creature-animation.md#when-a-players-equipment-changes). The code here
  drops the attack that is under way and starts the combo again when the weapon stance changes.
