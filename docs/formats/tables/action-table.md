# The action table

The game has a creature do things by the number of an **action**: walk, strike, be hit, die.
What it plays for each, how, and over how many seconds it eases it in is code in two
routines of the executables. [creature-animation.md](../../systems/creature-animation.md) has
how the game uses them.

| | 1.5C | Steam |
|---|---|---|
| Has a creature do a single action | `00449550` | `0045c460` |
| Puts a creature in a state | `00449fb0` | `0045bb60` |
| Picks the animation that a creature stands in | `00449330` | `0045b8e0` |

Both take the creature and the action's number. An action belongs to one of the two
routines, and the other does nothing for its number.

| | 1.5C | Steam |
|---|---|---|
| Numbers in use, the highest | 152, 166 | 154, 168 |
| The whole body, looping | 36 | 38 |
| The whole body, once, and then another looping | 74 | 74 |
| Over the body, once | 39 | 39 |
| Over the body, held | 3 | 3 |

- Eight actions have a left and a right, and a mirrored creature plays the animation of the
  other side: steps to the side, sidesteps in a fight, dodges and rolls, two of each.
- Dying, action 12, has two ways, of which the game picks one at random.
- For 19 actions some body types differ. Three body types go back to standing over 0.75 seconds
  instead of 0.3. The other 18 actions are attacks that most body types play over what they are
  doing, and that the body types of a few lists play with the whole body.
- 14 of the animations' numbers are those of no body type's file. The game asks for them in vain.

The Steam release has two actions more, which lay a creature down dead at once in either of
the two ways, and eases blocking in over 0.2 seconds where 1.5C takes 0.225 and 0.15. The
rest is the same in both.

## Getting the table

The running engine never opens the executable. The import step that writes the
[item table](item-table.md#getting-the-table) also writes these, to `actions.odl`.

```sh
dltool import <game-dir> <out-dir>        # writes <out-dir>/actions.odl among others
dltool actions <out-dir>/actions.odl      # a line for each action, and one for each group of body types that differ
```

The importer (`extract_actions`) uses no fixed addresses:

1. The routines that play an animation name themselves in the message they log when it
   fails: one for the whole body, one for what follows it, two for what is played over it.
2. The routine for single actions is the one that calls those that play over the body and
   another routine which does so too, the one that has a creature's gear play along. The
   routine for states is one that it calls, which plays with the whole body and queues.
3. Both are run in the importer's emulator for each number from 0 to 255, with none of what
   they call run: each call for an animation is noted with its number, its loop count and
   its ease. The first thing a routine loads tells where the creature's record is, and the
   last thing it loads of it before its first call is the creature's body type. That first call
   asks for the animation the creature stands in, and gets a number that no animation has.
4. Each is run once more for a mirrored creature, and for every body type of the
   [body table](body-table.md). Where the routine stores a number in the game's memory, it
   is run again with other numbers there, which finds what it picks at random.

A combination of calls that is none of the four playback modes, an animation's number past
255 or an action of both routines stops the import.

`odl::data::ActionTable` reads the imported file; `plays` gives what a body type plays for an
action.

### The imported file

`actions.odl` is little-endian: a 28-byte header, then the actions by number.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[4] | `ODLC` |
| 0x04 | u32 | Format version, 1. A file of another version is imported again |
| 0x08 | u64 | Size of the executable the table came from |
| 0x10 | u64 | 64-bit FNV-1a hash of that executable |
| 0x18 | u32 | Number of actions, 256 at the most |

An action:

| Type | Meaning |
|---|---|
| u8 | Number of plays, 0 for a number that is no action |
| plays | That many |
| u8 | Number of groups of body types that differ |
| groups | For each: a u16 with the number of body types, a u16 for each body type, a u8 with the number of plays, and the plays |

A play:

| Type | Meaning |
|---|---|
| u8 | 0 for the whole body looping, 1 for the whole body once, 2 for an overlay once, 3 for a looping overlay |
| u16 | The animation's number, `0xFFFF` for the one the creature stands in |
| u16 | The same for a mirrored creature |
| u16 | The same for what follows, after an animation of the whole body that is played once |
| f32 | Seconds over which the animation is eased in, 60 at the most |
| f32 | The same for what follows |

Imported files are original data and stay out of the repository.
