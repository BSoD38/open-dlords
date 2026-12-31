# Audio

How the two versions play sounds, speech and music, and how this engine is to do it. The
first part was read from the code of both executables, their `mss32.dll` and their files;
nothing was compared by ear with the running games. The second part is a plan, of which
[step 1](#the-steps) is built.

Both versions work alike, on the Miles Sound System 6.6 with the same `mss32.dll`. Where only
one address is given, the routine was read in 1.5C and not looked up in Steam.

| Routine | 1.5C | Steam |
|---|---|---|
| Opens the sound device and the 3D provider | `004020f0` | `00402180` |
| Reads `MONSOUND.DAT` | `0051d150` | `00540ff0` |
| Plays a sound by its category, owner and offset | `00401be0` | `00402760` |
| Sets the distances of a category and starts the voice | `00401a20` | `004025a0` |
| Places a voice around the listener and sets its volume | `00401850` | `00402400` |
| Plays a sound for every player of the game | `004a6ed0` | `004c0750` |
| Moves the voices with their owners, each frame | `00401e50` | `00402990` |
| Ambience of the overworld | `00441f40` | `0044a620` |
| Ambience of the segments | `00441610` | `00449c60` |
| Loop of a prop | `00454300` | `00468ed0` |
| Plays a voice of a creature | `00417810`, `00417890` | `0041d570`, `0041d5e0` |
| Fills the table of animation sounds | `00474410` | `0048b3f0` |
| Queues and plays the sounds of an animation | `0046fd40`, `0046fdd0` | |
| Queues a line of speech, and plays the queue | `0051d520`, `0051d600` | `005413d0`, `005414a0` |
| Chooses the music of a segment | | `0052e0b0` |

## The files

| | Collector's Edition | Steam |
|---|---|---|
| `sounds/` | 661 WAV, 56 MB | 662 WAV |
| `speech/` | 2,394 WAV, 4.7 hours | 2,390 WAV |
| Music | `DL_Theme.mp3` | 15 MP3, 8 to 215 seconds |

The WAV files are mono 16-bit PCM at 11,025 or 22,050 Hz, but for one at 44,100 Hz and three
in IMA ADPCM. `DL_Theme.mp3` is an MP3 stream in a RIFF container. The films are Bink and are
not part of this page.

A sound is named by its **cue**, its number in
[`MONSOUND.DAT`](../formats/data-tables.md#monsounddat). The two versions have the same 742
cues; the one difference is that cue 529 is resident in Steam.

## Categories

Every sound is played under a category, which sets how far it is heard, what it follows and
which volume applies. Distances are in units of the world.

| Category | Of | Full within | Silent from | Volume |
|---|---|---|---|---|
| 0 | Interface | everywhere | | Master alone |
| 1 | A creature, which it follows | 5,120 | 98,304 | Sound effects |
| 2, 3, 4 | A place, or an object with an offset | 5,120 | 98,304 | Sound effects |
| 5, 6 | No place; 6 is the time spell | everywhere | | Sound effects |
| 7 | Speech of a creature | everywhere, see below | | Speech |
| 8 | Speech of the narrator | everywhere | | Speech |
| 9 | Ambience | 2,048 | 65,536 | Ambient |
| 10 | A prop | 1,024 | twice the range given | Sound effects |
| 11 | A door | 2,048 | 98,304 | Sound effects |

- Category 7 sets distances only if it is given a range, and the one caller gives 0.
- A door is not played at all if the followed creature is over 24,576 units from it.
- Only four things loop: a prop, a carried emitter, the player in a liquid, and the time
  spell. The sound of a moving door plays once.

## Volume, direction and rate

- The volume is `master × bus`, both from 0 to 1. The 3D provider turns it into a gain of
  `volume^(5/3)`, for every sound. Music is not played through the provider, and its volume is
  its gain.
- The gain falls off as `min / distance` past the minimum distance, and there is silence
  beyond the maximum. A sound behind the listener has 0.75 of its gain.
- With `p` the angle between the direction of the sound and the right of the listener, from 0
  to 1 for a half turn, the left channel gets `gain × p` and the right `gain × (1 − p)`. A
  sound straight ahead, at the listener or without a place has half its gain on each side, and
  music all of it (`22401060` in `msssoft.m3d`, `2112aac0` in `mss32.dll`).
- The listener is the view (`0311d360`): its position and the direction it looks in.
- The rate is that of the table, times the scale of time, which is down to 0.35 under the
  time spell. Category 6 keeps its rate.
- There is no reverb, echo or filter in either version. The device is opened with the EAX
  provider if there is one, but no routine sets a room, and the switch for the level of the
  effects (`006979b4`, Steam `007cf114`) is 0 and never written. What that provider does by
  itself on a sound card with EAX was not read.
- There are 60 voices, and 8 of one cue. A sound that finds no free voice is dropped.

A sound without the `R` mark is in memory only once something that names it has been made. An
event that plays another is silent.

## What makes a sound

### Events

The counts are of triggers, the same in both versions.

| Opcode | Operand with the cue | Cues |
|---|---|---|
| 68, no place | 0 | 520 (2) |
| 113, at the prop of operand 1 | 0 | 402 (27), 9, 53, 602 |
| 38, effect | 1 | 63 (3), 585 (2) |
| 78, effect | 1 | 54 (18), 36, 62 |
| 97, effect | 1 | 62 (42), 19 (32) |
| 94, spawner | 9; 11 for its effect | 60 (13); 54 (46), 63 (13) |
| 76, spawn | 8 | none set |
| 5, 6, 35, 36, 47, 105, doors | 3; 4 for 35, 36, 105; 6 for 47 | a row of [the sounds of doors](../formats/scene-tables.md#the-sounds-of-doors) |

Opcode 64 plays the sound of the prop itself. The scripts of the NPCs have `playsfx` and
`playefx`.

### Creatures

The sixteen groups of [`D6MONSND.DAT`](../formats/data-tables.md#d6monsnddat) are the voices
of a creature. One of the cues of a group is picked at random, and the group is then quiet for
its cooldown plus a random part of the same length (`00497ef0`).

| Group | When |
|---|---|
| 0 | Moving, with a target near |
| 1 | Now and then while it stays in one state, 1 time in 5 |
| 2 | Hurt |
| 3 | Dies |
| 4 | Attacks |
| 5 | One place in the code of effects (`00424070`) |

Groups 8 and up were not traced.

### Animations

The footsteps and the swings are in a table that the executable fills in code: 172 body types,
12 animations each, and for each animation its length in frames, a shake of the camera (0 to
2) and up to 8 pairs of a cue and a frame. Cues 370 to 391 and 608 to 613, the footsteps, are
replaced at random by the cue 2 higher. A creature does not play the same cue twice at once.

### The player

Cues 683, 684 and 685 loop while the player swims, is under water, or is in lava. Cue 50 plays
when a fall ends in water, and 662 or 665 when the player comes up for air (`00490760`).

### Interface

22 is an error, 23, 24 and 26 are buttons, 25 a bell, 27 a skill raised, 53 armour; 400, 401,
413 and 414 are the doors of the main menu.

### Ambience

There are three slots. Each waits 3 to 6 seconds, then plays a cue of its list at a random
place around the view, and waits again once that has ended.

| List | Cues |
|---|---|
| A | 530–538 |
| B | 530–532, 536–538 |
| C | B and 550–553 |
| D | 554–558 |
| E | 539, 540, 543–545 |
| F | 541, 542, 546–548 |
| G | 543–549 |
| H | 539–542 |
| I | 538, 542–545, 547, 549 (538 twice) |
| J | 559–561 |
| K | 562–564 |
| L | 508–513 |

| Segments | Slots |
|---|---|
| 9, 11, 36, 37, 40, 41, 42 | B |
| 35 | A |
| 12 | B, F |
| 38, 43, 48 | A, E |
| 46 | B, H |
| 50 | C, F |
| 44 | A, D, J |
| 45 | B, F, J |
| 47 | C, G, J |
| 49 | B, nothing, J |

In the overworld it goes by the hour, but for the region of the red sky, which has K or D at
even odds and I.

| Hours | Slot 0 | Slot 1 |
|---|---|---|
| 6–9, 18–20 | 505 | 503 or 506 |
| 9–18 | 500–502 | 504 or 506 |
| Night | 507 | L |

All of this is the same in Steam, in the segments and in the overworld.

## Speech

A line is `speech/NNN-1622wav/<language><type><line, 4 digits><part, 2 digits>_NNN.wav`, with
`NNN` the number of the NPC, such as `003-1622wav/EC004500_003.wav`. The type is `C` for an
NPC. The languages in the files are `E` and `F`; the executable of 1.5C starts with `F`, that
of Steam with `E`. Up to 32 lines wait in a queue, one at a time for each speaker. A
conversation goes on when the line has ended, or after a time set by the length of the text
if there is no file (`0044d5c0`).

## Music

The Collector's Edition has the theme at the main menu, again and again, and no music in play.

The Steam release has a list of 14 tracks (`00789a9c`): 0 and 5 the menu theme, 1 `openmix`,
2 `Outro`, 3 `Dephts`, 4 `Tension`, 6 `Credits`, 7 `Fight`, 8 `Soulscreamer`, 9 `Warrior`, 10
`Dangercombat`, 11 `Enigma_flute`, 12 `Death_DL`, 13 `Dungeonlordscredits`.

| Segments | Tracks |
|---|---|
| 0, the overworld | 0, 1, 2 in turn |
| 4–8, 10 | 13 |
| 11, 12 | 3 |
| 14, 37, 42 | 6 |
| 36, 40, 41 | 5, or 0 and 6 after it |
| The others | 3 and 4 in turn |

- **Combat.** When a creature attacks the player and no combat timer runs, 4 times in 10 one
  of the tracks 7 to 10 begins. The timer is 60 seconds, and is cut to 3 when the target is
  gone or a monster dies. A kill during such a track leads to track 11.
- **Fades.** A second stream lets the combat music interrupt and the other track resume. A
  fade takes 2 seconds, and so does the pause between two tracks.
- Tracks 11 and 12 go back to the music of the segment. That 12 is for the death of the player
  is taken from its name.

## The plan

### The library

[miniaudio](https://miniaud.io) 0.11.26, one header, public domain or MIT-0. It opens the
device on every platform, mixes, resamples, places sounds around a listener, streams, fades,
and decodes WAV and MP3. A trial decoded every WAV and MP3 file of both versions without an
error: `sounds/` as a whole takes some 0.02 seconds on 8 threads once the files are cached.
OpenAL Soft has better 3D sound for headphones, but no decoder, no streaming and no buses,
and its licence is the LGPL.

### The parts

- **`odl::formats`**: a reader for `MONSOUND.DAT` (`SoundTable`).
- **`odl::assets`**: the *sound library* (`SoundLibrary`) decodes every cue at start, on worker
  threads, and keeps it until the program ends.
- **`odl::audio`**, a module that knows nothing of the game's rules:
  - the *mixer* (`Mixer`) has the buses music, speech, effects, ambient and interface;
    a voice is a handle with a generation, so a handle of a sound that has ended is harmless;
  - the engine itself works out the levels of the two channels, by the rules above, as a plain
    function that a test can call (`levels_at`);
  - without a device, or in a test, it runs with none and mixes when asked to.
- **The simulation** never calls the audio. It leaves *sound requests* (a cue, and what makes
  it: the interface, a place, a creature, a prop or a door), which the game takes each frame as
  it takes the other results of the simulation.
- **Loops are not started and stopped but stated**: each frame the game lists the loops that
  should sound, each with a key, and the mixer starts and fades what differs. A saved game
  needs nothing about sound that way.
- **What differs between the versions** is the music and the letter of the language. All else
  is shared.

### Not as in the game

- Every cue is in memory, so an event that is silent there for want of its sound is heard
  here. That is a limit of the original's memory.
- There are 128 voices, and the quietest gives way to a new one. The 8 of one cue stay, as
  they change how a crowd sounds.
- Speech is streamed, and a sound that is stopped, or whose level changes, fades over 10
  milliseconds, against clicks.

### The steps

Step 1 is done. F1 has the five volumes, and a button that plays a cue by its number.

| Step | What | After |
|---|---|---|
| 1 | Library, `MONSOUND.DAT`, sound library, mixer, the five volumes and their sliders under F1 | |
| 2 | Sound requests; opcodes 68, 113, 38, 78, 97, 94, 76 and 64; doors; `playsfx`, `playefx` | 1 |
| 3 | Loops: props, carried emitters, the player in a liquid, the time spell. Ambience | 1 |
| 4 | Animation sounds: the import of the table, the footsteps, the shake of the camera | 2 |
| 5 | Voices of the creatures and the player; attacks, casts and effects | 2 |
| 6 | Speech, and the pace of a conversation | 1 |
| 7 | Music of both versions | 1 |
| 8 | Sounds of the interface | 1 |
| 9 | A setting of this engine's own, off at first: reverb in the levels, and muffled sound under water | 3 |

## Open points

- Groups 8 and up of `D6MONSND.DAT`.
- The cues of attacks, of the player's voice and of the code of effects are not all listed.
- What plays track 12.
