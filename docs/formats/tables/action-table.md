# The action table

The game makes a creature act by the number of an **action**: walk, strike, be hit, die. For each action, code in two
routines of the executables says three things:

- which animation the creature plays;
- how it plays the animation;
- over how many seconds the animation eases in.

[creature-animation.md](../../systems/creature-animation.md) describes how the game uses the actions.

| | 1.5C | Steam |
|---|---|---|
| Has a creature do a single action | `00449550` | `0045c460` |
| Puts a creature in a state | `00449fb0` | `0045bb60` |
| Picks the animation that a creature stands in | `00449330` | `0045b8e0` |

The first two routines take the creature and the action's number. Each action belongs to one of the two, and the other
routine does nothing for that number.

| | 1.5C | Steam |
|---|---|---|
| Numbers in use, highest number | 152, 166 | 154, 168 |
| The whole body, looping | 36 | 38 |
| The whole body, once, and then another looping | 74 | 74 |
| Over the body, once | 39 | 39 |
| Over the body, held | 3 | 3 |

- Eight actions have a left and a right form: steps to the side, sidesteps in a fight, dodges and rolls, two of each. A
  mirrored creature plays the animation of the other side.
- Dying, action 12, has two ways, and the game picks one at random.
- For 19 actions some body types differ from the others. For one of these actions, three body types go back to standing
  over 0.75 seconds instead of 0.3. The other 18 actions are attacks. Most body types play them over what they are
  already doing, while the body types of a few lists play them with the whole body.
- 14 of the animation numbers have no file for any body type. The game asks for these animations and gets nothing.

Steam differs in two points, and the rest is the same in both versions:

- It has two more actions, which lay a creature down dead at once, in either of the two ways.
- It eases blocking in over 0.2 seconds, where the Collector's Edition takes 0.225 and 0.15.

## Getting the table

The running engine never opens the executable. The import step that writes the
[item table](item-table.md#getting-the-table) also writes the actions, to `actions.odl`.

```sh
dltool import <game-dir> <out-dir>        # writes <out-dir>/actions.odl among others
dltool actions <out-dir>/actions.odl      # a line for each action, and one for each group of body types that differ
```

The importer (`extract_actions`) uses no fixed addresses:

1. It finds the routines that play an animation by the messages they log when they fail, which name them. There is one
   routine for the whole body, one for the animation that follows it, and two for an animation over the body.
2. The routine for single actions calls the routines that play over the body. It also calls a second routine that does
   so, which has the creature's gear play along. The routine for states is one that the routine for single actions
   calls. It plays with the whole body and queues animations.
3. The importer runs both action routines in its emulator, for each number from 0 to 255. It does not run anything that
   they call. Instead it notes each call for an animation, with the animation's number, loop count and ease.
   - The first thing a routine loads shows where the creature's record is.
   - The last thing a routine loads from the record before its first call is the creature's body type.
   - That first call asks for the animation the creature stands in. The importer answers with a number that no animation
     has.
4. Each routine is run again for a mirrored creature, and for every body type of the [body table](body-table.md). Where
   the routine stores a number in the game's memory, the importer runs it again with other numbers there. This finds
   what the routine picks at random.

The import stops in any of these cases:

- a combination of calls is none of the four playback modes;
- an animation number is past 255;
- an action belongs to both routines.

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
| u8 | Number of plays, 0 for a number that is not an action |
| plays | That many plays |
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
