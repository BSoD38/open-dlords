# The sounds of animations

The footsteps of creatures and players, with the frames of the animations they belong to, and the
puffs of dust that come with them. [The audio](../../systems/audio.md#animations) has when they play
and which action plays which track.

**Source:** the code of both versions, which fills the table in; not compared with the running games.

## What is in it

Each body type has 12 **tracks**, and a track has up to 8 **cues**. A cue is a sound, the frame of the
animation at which it plays, at 30 frames to the second, and whether it raises dust: not at all (0), a
puff (1) or a large one (2). The sound is a number in [`MONSOUND.DAT`](data-tables.md#sound-list-monsounddat).

The two versions have the same table. 46 body types have sounds, and the others are silent.

| Body types | Sounds | |
|---|---|---|
| 30, 32, 33, 49, 64, 65, 66, 75, 76, the characters | 608, 609, 612, 613 without terrain, 370, 371, 374, 375 on terrain | All with dust 1 |
| The same, track 11, which is wading | 394, 395 | |
| 14, 15, 17, 23, 24, 27, 28, 47, 53–56, 77 | 92, 93 | |
| 16, 34, 36, 44, 48, 73, 146, 151 | 101–104 | |
| 10, 12, 13, 19, 20, 21, 26, 31 | 84, 85 | |
| 7 | 151, 152 | |
| 11 | 47, 48 | |
| 18 | 88, 89 | |
| 8, 35, 72 | 182, 183 | 35 and 72 with dust 2 in tracks 0 and 7 |
| 25 and 152, the ogres | 182, 183 | |
| The ogres, tracks 6, 8, 9 and 10 | the roars 116, 117 and 118 | |
| The ogres, track 10 | 419 and 420 as well, for the chains that they break | |
| 72, track 10 | the roar 116 | |

- Only the characters sound different on terrain. What counts is whether the segment has terrain, and
  not what the character stands on.
- No sound is the swing of a weapon.
- Body type 155 is silent by mistake. The code has the sounds of body types 20 and 31 for it, but there
  is room for 172 models, the first 17 places are not for creatures, and so the last body type
  with a place is 154. The fix `goblin_mage_footsteps` of
  [`settings.json`](../configuration.md#what-this-engine-does) gives it the sounds of body type 20.

## Getting the table

The running engine never opens the executable. The import step writes this table with the others, to
`animation_sounds.odl`.

```sh
dltool import <game-dir> <out-dir>                       # writes <out-dir>/animation_sounds.odl among others
dltool animationsounds <out-dir>/animation_sounds.odl    # a line for each track, and one more if it differs on terrain
```

The importer (`extract_animation_sounds`) uses no fixed addresses:

1. The routine that adds one more cue to a track names itself in the message that it has for too many
   of them. The routine that calls it from the most places is the one that fills the table in.
2. That routine looks at one global number, which says whether the segment has terrain.
3. It is run in the importer's emulator for every body type of the body table, once without terrain
   and once on it. The calls for a cue are noted and not run.
4. A cue without a sound is left out. The game has one, at a frame that its animation does not reach.

The import stops when a cue comes out of order, when its dust is none of the three, and when the
routine looks at more than the one number.

`odl::data::AnimationSoundTable` reads the imported file; `track` gives the cues of a track of a body type.

### The imported file

`animation_sounds.odl` is little-endian: a 26-byte header, then the body types by number.

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | char[4] | `ODLJ` |
| 0x04 | u32 | Format version, 1. A file of another version is imported again |
| 0x08 | u64 | Size of the executable the table came from |
| 0x10 | u64 | 64-bit FNV-1a hash of that executable |
| 0x18 | u16 | Number of body types |

A body type is 24 tracks: the 12 without terrain, then the 12 on terrain. A track:

| Type | Meaning |
|---|---|
| u8 | Number of cues, 8 at the most |
| cues | For each: a u16 with the sound, a u16 with the frame and a u8 with the dust |

Imported files are original data and stay out of the repository.

## The code

| Routine | 1.5C | Steam |
|---|---|---|
| Fills in the cues of a model, by its place and its body type | `00474410` | `0048b3f0` |
| Clears the cues of a model | `004742c0` | `0048b290` |
| Sets the length of a track and its first cue | `00474300` | `0048b2e0` |
| Adds one more cue to a track | `00474360` | `0048b340` |
| Sets two cues at once | `004743d0` | `0048b3b0` |
| Whether the segment has terrain | `006a3508` | `007dac80` |
