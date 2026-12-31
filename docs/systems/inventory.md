# What a member wears, holds and uses

How a member of the party puts an item on, takes it off, changes the weapon in its hand and
drinks a potion. Read from the executables of both releases. What the worn items then do is in
[combat.md](combat.md), and how they look on the member in
[monsters-and-items.md](monsters-and-items.md#what-a-member-wears-and-holds).

| Routine | 1.5C | Steam |
|---|---|---|
| Puts an item on, or takes it off | `004df810` | `00509800` |
| The same for a weapon | `004df580` | `00509580` |
| Takes the item off a place | `004df510` | |
| Puts the hands in order | `004df250`, `004df1f0` | |
| Whether a member may put an item on | | `004f9a00`, `004f99c0` |
| The places an item can go to | | `004f9ba0` |
| Changes between the melee and the ranged weapon | `00419060` | in `00453d80` |
| Whether a member is free to act | `0048ed70` | |
| Uses an item | `00424070` | `00435460` |
| Takes what is used off the stack | `00422c30` | `00424840` |
| The bonuses of what is worn | `004defe0` | `004fae80` |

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

The Steam release refuses an item when the member

- is a man and the item has the flag `0x2000000`;
- has no level in the skill that armour, a weapon for blows, a belt or bracers name;
- has no Shield (16) for a shield, no Throw Weapon (9) for a thrown weapon, or no Bow (10) for any
  other ranged one;
- has no Two-Hand Weapon (7) for a weapon for two hands, besides the skill of the weapon.

A magic weapon that can be used for blows asks for none of these.

One item of a stack is put on, and the rest stays in the pack. A weapon to throw is no stack: its
record is not stackable, so it is one item whatever its count says.

## The hands

**Collector's Edition.** The routine picks the hand itself:

- A weapon for two hands takes the place of the main and the second weapon. The shield stays.
- With a level in Light Dual Weapons (7), a light weapon (skill 2) goes to the second hand when the main
  hand has one already. With Medium Dual Weapons (8) as well, a medium one (skill 3) does too. Without
  that, a medium weapon put on beside a light one takes the main hand, and the light one moves to
  the second.
- Any other weapon for blows takes the place of the main one.
- A second weapon and a ranged one are not worn together: either takes the other off.
- A main hand that is empty takes the second weapon, or else the ranged one.

**Steam release.** The player picks the hand:

- The second hand needs a weapon in the main one. It takes a weapon of kind 0 that has the flag for it
  (`0x20`) and is not for two hands, from a member with Dual Weapon (8), or any of kind 0 from one with
  Dual Two-Hand Weapon (49). The skill of the weapon itself is not asked for. The shield comes off.
- A weapon for two hands in the main hand takes the second weapon and the shield off.
- A ranged weapon has a place of its own, and takes nothing off.

### The melee and the ranged weapon

One key changes between the two (Q, [`attack_mode` and
`swap_weapon`](../formats/configuration.md#commands)), once the member is done with what it does. The
Collector's Edition changes from a ranged weapon to bare hands as well. The Steam release changes only
to a weapon that is there.

In the Collector's Edition a weapon that is put on is in the hand at once, but for a ranged one beside a
melee weapon. In the Steam release the ranged weapon is in the hand, or is not, until the key is
pressed or it comes off.

The way of holding, which picks the [row of blows](combat.md#a-blow) and the animations, is that of the
melee weapon that is worn, whichever is in the hand (`004825a0`, Steam `00498fb0`). Before a foe, a member
with a bow in its hand stands in animation 62 and any other in 9.

## Using an item

A member uses an item once it is on its feet, its guard is down and it is done with the blow or the
drink before. Action 52 shows it, and it is busy for 1.8 seconds. With a crystal it is 1.5 in the Steam
release and 2.75 in the Collector's Edition.

| Effect | Collector's Edition | Steam release |
|---|---|---|
| 1, health | The points that the item names | The same, but at least 15 % of the most hit points for one of up to 50 points, 35 % for up to 250, and 50 % above that |
| 10, mana | | The points that the item names, 35 % of the most mana at the least |
| 9, magic | Charges the other crystals | All the mana |

- An item that names no points gives all.
- A member with the heraldry of the alchemist (10) gets a tenth more, and one point besides half the
  time.
- One of the stack is gone then. A crystal is not used up, and neither is a spell, a rune or an ability
  of a class. [What a spell takes](spells.md#what-a-cast-takes) is another matter.
- In the Steam release the item has a cooldown before it can be used again: 15 seconds for healing, 30
  for mana and 600 for the crystal. It counts for that place in the pack. The Collector's Edition has
  none.

## What the code here does

`odl::rules::Inventory` (`engine/rules/inventory.h`) has the rules of either release: `can_put_on`,
`put_on`, `take_off`, `swap_weapons`, `can_use` and `use`. A member has no slots: the melee weapon that comes
first in what it carries is in the main hand, the next one in the second, and
`Character::ranged_in_hand` says whether it holds the ranged one instead. `Fights` counts [what the worn
items add](combat.md#what-the-code-here-does), the bonuses of a find among them.

`Simulation::use_item` has the leader use an item, and `LevelScene::dress_leader` and
`OverworldScene::dress_leader` show what it wears and holds now, and have the member [stand
anew](creature-animation.md#a-member-that-is-dressed). They keep the models they have loaded.
The game program asks for that every frame, so that a piece that breaks goes off the body too. The list
of what the member carries ([the windows](party-movement.md#the-windows)) has the buttons.

Not as in the game:

- Ammunition cannot be put on, which the Steam release has a place for; a bow [shoots the arrow that it
  names](combat.md#how-a-member-shoots-and-throws) in either release.
- `Inventory` has what restores health, mana and the crystals and what cures, and
  [`SpellBook`](spells.md#what-the-code-here-does) what casts a spell. Nothing brings the dead back.
- In the Steam release a second weapon whose main one breaks or comes off counts as the main one.
- The ranged weapon of a member whom an original saved game brings is not in the hand until the key is
  pressed.

## Oddities of the original

- Steam: the attack delay that a find rolls is added to the wait after a blow, so the bonus slows
  its wielder down.

## Open points

- Nothing here was compared with the running game.
- Whether the routine that takes a weapon in hand (`004df580`, Steam `00509580`) breaks off the swing of
  the member. The dresser that it calls [does not](creature-animation.md#a-member-that-is-dressed). The
  code here drops the blow that is on its way and starts the row again when the way of holding changes.
