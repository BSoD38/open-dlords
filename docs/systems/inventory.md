# Inventory: wearing, holding and using items

How a player puts items on and takes them off, changes weapons and drinks potions. What worn items do in a fight is in
[combat](combat/README.md), and how they look on the player in [monsters and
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
| Takes what is used off the stack | `00422c30` | `00424840` |
| The bonuses of what is worn | `004defe0` | `004fae80` |
| Drops an item | `004dd140` | `004f9db0` |
| Where a dropped item lands | `0053d540` | `005709b0` |
| Mends an item | `004dd460` | `00509890` |
| Identifies an item | `004dd300` | |
| Whether a new item is identified | `0044c320` | `0045e900`, `0045eb50` |
| Marks a second one of an item, and throws the cheapest away | `0044bdb0`, `0044c3c0` | |
| The slot that a new item gets | | `0052cb50`, `0045ed20`, `0045f010` |
| Moves an item to another slot | | `0044c1a0` |

## The places on the body

An item goes to the place of its category and kind, and what is there already comes off.

| Item | Collector's Edition | Steam release |
|---|---|---|
| Armour | One of each kind | The same, but robes (kind 2) and a torso (kind 0) share a place, and so do a pair of shoulder pieces and single ones (kinds 7 to 9) |
| Shield | One | One. It does not go with a second weapon or with a weapon for two hands, which come off |
| Any other jewellery: a belt, and in the Steam release a charm or necklace and bracers | One of each kind | The same |
| Rings | Four. The fifth takes the place of the last | Two. The third takes the place of the last |
| Trinkets (jewellery of kind 0) | Two | Cannot be worn |
| Weapons | A main hand, a second hand and a ranged weapon | The same |

The Collector's Edition asks nothing of who puts an item on. One that asks for more strength or
skill than its wearer has is worn all the same, and [takes something off its
strike and its parry](character-growth.md#what-the-attributes-give) (`004def50`).

The Steam release refuses an item when the player

- is a man and the item has the flag `0x2000000`;
- has no level in the skill that armour, a melee weapon, a belt or bracers name;
- has no Shield (16) for a shield, no Throw Weapon (9) for a thrown weapon, or no Bow (10) for any
  other ranged one;
- has no Two-Hand Weapon (7) for a weapon for two hands, besides the skill of the weapon.

A magic weapon that can be used for attacks asks for none of these.

In the Collector's Edition one item of a stack is put on, and the rest stays in the pack. In the
Steam release the whole stack goes on; only five helmets there stack at all. A weapon to throw is no
stack: its record is not stackable, so it is one item whatever its count says.

Ammunition cannot be put on in the Steam release either: it has a slot for it (134), but the routine
that says what can be worn (`004f99c0`) knows weapons, armour, shields and jewellery alone.

## The hands

**Collector's Edition.** The routine picks the hand itself:

- A weapon for two hands takes the place of the main and the second weapon. The shield stays.
- With a level in Light Dual Weapons (7), a light weapon (skill 2) goes to the second hand when the main
  hand has one already. With Medium Dual Weapons (8) as well, a medium one (skill 3) does too. Without
  that, a medium weapon put on beside a light one takes the main hand, and the light one moves to
  the second.
- Any other melee weapon takes the place of the main one.
- A second weapon and a ranged one are not worn together: either takes the other off.
- A main hand that is empty takes the second weapon, or else the ranged one.

**Steam release.** The player picks the hand:

- The second hand takes a weapon of kind 0 that has the flag for it (`0x20`) and is not for two
  hands, from a player with Dual Weapon (8), or any of kind 0 from one with Dual Two-Hand Weapon
  (49). The skill of the weapon itself is not asked for, and neither is a weapon in the main hand.
  A shield comes off, and so does a main weapon for two hands, unless the second is for two hands
  as well.
- A weapon for two hands in the main hand takes the second weapon and the shield off, and a shield
  takes such a weapon off.
- A ranged weapon has a place of its own, and takes nothing off.
- The main hand can be empty while the second holds a weapon. The first hit of a swing is then one
  of the bare hand, in the weapon stance of the second weapon (`004f9830`, `00498fb0`).
- What a new item replaces goes to the slot that the item comes from. What comes off besides, from
  the other hand, goes [where a new item goes](#the-slots-of-steams-pack). When there is no slot for
  it, nothing changes, and a sound says so.

### The melee and the ranged weapon

One key changes between the two (Q, [`attack_mode` and
`swap_weapon`](../formats/configuration.md#commands)), once the player is done with what it does.
The Collector's Edition changes from a ranged weapon to bare hands as well. The Steam release
changes only to a weapon that is there.

In the Collector's Edition a weapon that is put on is in the hand at once, but for a ranged one beside a
melee weapon. In the Steam release the ranged weapon is in the hand, or is not, until the key is
pressed or it comes off.

The weapon stance, which picks the [combo](combat/swings.md#the-combos-of-a-player) and the animations, is that of the
melee weapon that is worn, whichever is in the hand (`004825a0`, Steam `00498fb0`). Before a foe, a
player with a bow in its hand stands in animation 62 and any other in 9.

## Using an item

A player uses an item once it is on its feet, its guard is down and it is done with the attack or
the drink before. Action 52 shows it, and it is busy for 1.8 seconds. With a crystal it is 1.5 in
the Steam release and 2.75 in the Collector's Edition.

| Effect | Collector's Edition | Steam release |
|---|---|---|
| 1, health | The points that the item names | The same, but at least 15 % of the most hit points for one of up to 50 points, 35 % for up to 250, and 50 % above that |
| 10, mana | | The points that the item names, 35 % of the most mana at the least |
| 9, magic | Charges the other crystals | All the mana |

- An item that names no points gives all.
- A player with the heraldry of the alchemist (10) gets a tenth more, and one point besides half the
  time.
- One of the stack is gone then. A crystal is not used up, and neither is a spell, a rune or an ability
  of a class. [What a spell takes](spells.md#what-a-cast-takes) is another matter.
- In the Steam release the item has a cooldown before it can be used again: 15 seconds for healing, 30
  for mana and 600 for the crystal. It counts for that place in the pack. The Collector's Edition has
  none.

## A second one of an item

In the Collector's Edition every item that does not stack has a place of its own in the pack. A
weapon, a piece of armour, a shield, a piece of jewellery or a key that the player already has one of
is marked as a duplicate as it is received (`0044be20`, `0044bdb0`), unless its record has the flag
0x200000. Those are [the junk](ui/pages-collectors.md#the-pack): no other tab but ALL lists them, and they cannot be
put on (`004df810`). A click there takes the mark off when no other one of the item is without it.

A player keeps 18 of them. One more takes the place of the one with the lowest `value`, or is lost
itself when its own is lower still (`0044c3c0`). Only then does the game say "%s DISCARDED" (5006,
`004a9140`): it does not name one that lost its place.

## Dropping an item

An item with one of the flags of 0x40001 cannot be dropped, and a worn one has to come off
first. Both give a sound and no more. What is dropped falls 256 to 512 units from the player in
any direction, as what a creature leaves does, and is gone
[after the same time](treasure.md#how-long-an-item-lies-there). It keeps its record, but for the
marks of being worn and of being a duplicate, so it is the same item when somebody picks it up.

- **In the Collector's Edition** a part of a stack can be dropped: [the quantity
  box](ui/pages-collectors.md#the-quantity-box) asks how many. Crystals, runes, rune spells and what is no
  stack go as a whole. Of spellbooks only as many can go as have their charge, and those go
  with it.
- **In the Steam release** the whole stack is dropped.

## Mending

| | Collector's Edition | Steam release |
|---|---|---|
| Needs | The skill Repair | A repair kit, an item of category 20 and kind 1 |
| Mends | 10 × Repair, less what was mended lately | 5 × (Repair + 5 × the `level` of the kit) |
| What | Anything with a `durability`, which none of its weapons has | Weapons, armour and shields that are worn off |
| Costs | What was mended counts as tired, and goes off [as the skill says](character-growth.md#the-skills) | The kit, when a random number below what it can mend is less than what it did mend |

Neither mends more than what is worn off, which is `durability` less what the item has left. In
the Collector's Edition nothing happens while no points are left. In the Steam release every repair that mends something gives [skill
experience](character-growth.md#attributes-and-skills) in Repair: 5 and a random number below
5 × the `level` of the kit. A kit also works for a character without the skill.

## Identifying

Items with an `identify_level` above 0 have to be identified before the player sees [what they
do](ui/item-description.md). They work the same before that.

**In the Collector's Edition** the character tries it with the skill Identify. With d for the
skill less the `identify_level` and less how tired the character is:

| d | Chance |
|---|---|
| 0 or more | Certain |
| −1, rested | 50 % |
| −2, rested | 25 % |
| Less, or tired | None |

A try with a chance that fails makes the character as tired as the `identify_level`, and [the
time that takes that off](character-growth.md#the-skills) starts again. A try without a chance
costs nothing, and neither does one that works. That one identifies every item of the same
number in the pack (`0044c380`).

**In the Steam release** no class has the skill, and only a shop identifies. Items of `quality`
6 have to be identified there as well, each by itself.

**A new item** is identified already in most cases:

| | Collector's Edition | Steam release |
|---|---|---|
| Not identified | What the player picks up from the ground | What falls beside a dead creature out of [its treasure](treasure.md#what-the-dead-leave) |
| But for | An item like one that the player carries and that is identified | The same, unless it is of quality 6 |
| Identified | What a script, an event, a shop, a theft or the kit of a new character gives | Any other, such as what lies on a body or in a chest |

## The slots of Steam's pack

The pack of the Collector's Edition is a list of 256 places in no order that shows. In the Steam
release the player sees the slots, so an item stays where it is put. Of the 405 records of
[the sheet](../formats/saved-games.md#the-sheet):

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

- When its bag is full it goes to the first empty slot of the junk bag, and then to the first
  of all six.
- **When all 120 are full it falls on the ground** where the player stands, as what a creature drops
  does, and INVENTORY FULL (5009) is shown.
- A spell that the character [can learn](spells.md#learning-mana-and-cooldowns), and does not
  know yet, goes to the slots of the spells at once and not to a bag.
- An item that stacks adds to the stack that is there, wherever that is but among the spells
  and the abilities, also when the pack is full. Every other item takes a slot of its own.

**Moving an item to another slot** exchanges the two, whatever is in them; stacks are not
joined. Only the slots of the bags and those of what is worn can be moved from and to. On a worn
slot the item goes to the place that is its own, whichever of them was meant, but for the two rings
and the hand of a weapon. A weapon that cannot be in the second hand goes to the main one. One that
the player cannot wear gives a sound and stays, and two weapons that would change hands both stay
unless each can be in the second. An item that is moved from a worn slot to a bag exchanges with
what is there only when that goes to the same place. For this rings go to the first of their two and
weapons to the main hand, so that the second ring and the second weapon exchange with nothing.

## What the code here does

`odl::rules::Inventory` (`engine/rules/inventory.h`) has the rules of either release: `can_put_on`,
`put_on`, `take_off`, `swap_weapons`, `can_use` and `use`; `max_drop` and `drop`; `identify_chance`
and `identify`; and `worn_off`, `mendable`, `percent_once_mended`, `mend` and `mend_with_kit`.
`Character::ranged_in_hand` says whether the player holds the ranged weapon instead of the melee
one. `CombatRules` counts [what the worn items add](combat/engine.md), the bonuses
of a find among them.

`Simulation::drop_carried` drops an item, and what lies there keeps the whole `Carried` for who picks
it up. `Carried::identified` is false only for a find that has to be identified.
`Character::identify_fatigue` and `repair_fatigue` say how tired the player is, and
`recover_from_fatigue` takes that off as the simulation passes time. `Play` has `drop`,
`mend_with_kit`, `identify` and `mend`, which [the pages](ui/pages.md#what-the-code-here-does) call.

`Carried::duplicate` marks what a player of the Collector's Edition has already. `Simulation` has
`Inventory::set_duplicates_aside` do that at the end of every update and as the player picks something
up, and only then `discard_a_duplicate` throws one away: an older saved game loses nothing.
`keep_duplicate` takes the mark off.

`listed_in` (`engine/rules/pack_list.h`) gives what [a tab of the pack](ui/pages-collectors.md#the-pack) of the
Collector's Edition lists, in its order, and `lockpicks_of` what the pack has when it is open for a
lock.

In the Steam release every item has its slot in `Carried::slot`, what is worn and what is learned as
well, and `Character::place_in` finds what is in one; `odl::data::PackSlot` names them. In the
Collector's Edition no item has one, and the melee weapon that comes first in what a player carries
is in the main hand, the next one in the second.

Whatever gives an item adds it without a slot (`Character::give`). `Simulation` then puts it into the
book or into its slot, with `Inventory::put_in_slots`, at the end of every update and as the
player picks something up, and lays what does not fit on the ground beside the player. The kit of a new
character and an older saved game get their slots in the same way. `Inventory::move` moves an item
from slot to slot, and `Play::move_item` has the player do it, for the bags and the equipment
window.

`Simulation::take_notices` has what the player is to be told of, each an `odl::simulation::Notice`:
what it received, INVENTORY FULL for what fell beside it, a duplicate that was thrown away, and what
[switches](scene-logic.md#what-the-code-here-does), [thieves](creature-behaviour.md#stealing) and
[experience](character-growth.md#what-the-code-here-does) add. `Play::take_notices` adds new levels
and spells. `text_of` in `game/ui.cpp` gives the line of each from the texts of the game, and [the
part for the notices](ui/notices.md#what-the-code-here-does) shows it.

`Simulation::use_item` has the player use an item, and `LevelScene::dress_player` and
`OverworldScene::dress_player` show what it wears and holds now, and have the player [stand
anew](creature-animation.md#a-player-that-is-dressed). They keep the models they have loaded. The
game program asks for that every frame, so that a piece that breaks goes off the body too. The plain
list of what the character carries ([the windows](../playing.md#the-windows)) has the buttons.

Not as in the game:

- The pack of the Collector's Edition is never full. In the game it has 256 places, and what comes
  then lies beside the player (`0044be20`).
- The mark goes on whatever gives the item, also on the second of two equal rings that an older saved
  game has on the player, once one of them comes off.
- No shop identifies or mends anything. So in the Steam release an unidentified item stays so.
- An item without a model for the ground cannot be dropped.
- `Inventory` has what restores health, mana and the crystals and what cures, and
  [`SpellBook`](spells.md#what-the-code-here-does) what casts a spell. Nothing brings the dead back.
- The ranged weapon of a player whom an original saved game brings is not in the hand until the key
  is pressed.

## Oddities of the original

- Collector's Edition: [Alchemy](treasure.md#picking-an-item-up) adds to reagents each time that they
  are picked up, also to those that the player has dropped itself. The code here does the same.
- Steam: the bonus to the attack delay that a find rolls lengthens that delay, so it slows its
  wielder down.
- Steam: a weapon for two hands that is moved from the second hand to an empty main one lands in a
  bag (`00509580`). Here it goes to the main hand.
- Steam: a weapon that is moved from the second hand to the main one sends the main weapon to the second
  hand even when that cannot be there, and it is then in the slot without being worn (`00509480`).
  Here both stay.

## Open points

- Nothing here was compared with the running game.
- Whether the routine that takes a weapon in hand (`004df580`, Steam `00509580`) breaks off the
  swing of the player. The dresser that it calls [does
  not](creature-animation.md#a-player-that-is-dressed). The code here drops the attack that is on
  its way and starts the combo again when the weapon stance changes.
