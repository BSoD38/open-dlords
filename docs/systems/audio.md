# Audio

How the two versions play sounds, speech and music, and how this engine is to do it. The
first part was read from the code of both executables, their `mss32.dll` and their files;
nothing was compared by ear with the running games. The second part is the design of this
engine's audio, most of whose [steps](#the-steps) are built.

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

### Loops

- A **prop** of a kind with a [range of sound](../formats/data-tables.md#d6propdat) plays its
  sound again and again while the player is nearer to it than that range (`00454300`). The
  sound comes from above the prop, by the height in its record, or by 512 units for a kind
  that does not give its size. A prop that is hidden or switched off sounds too, and one that
  an event moves takes its sound along. The files place 29 such kinds: fires, water wheels,
  water spouts and the blades of traps.
- The **emitter on a hand** keeps cue 18 at the position of the creature, but for that on the
  second hand of a cast (`00529520`). An enchanted weapon does the same for as long as the
  enchantment lasts (`00529a40`). Cue 17 plays once when an emitter of either sort is made.
- The **effects** of kinds 32 and 42 keep cue 31 where they are (`0051deb0`).
- The **time spell** keeps cue 15 (`00441550`).

Each frame `loops_around_the_player` lists those of the first three, and
`Mixer::set_loops` starts, moves and fades what differs. Of a cue that more than eight ask
for, the eight loudest are heard, and a loop that found no voice gets one as soon as there is
room. In the game the first eight have it, and a prop that found no voice is silent until the
player has gone out of its range and come back.

The engine has no time spell, so its loop and the slower rate under it are left out. It does
not make the [emitter along a weapon with a strike
effect](carried-emitters.md#an-attack) either, and cue 17 waits for the sounds of
casts.

### The player

One loop goes on while the player is in a liquid, or up to 1,512 units over the surface of
one: 685 in lava, 684 with its head under water, and otherwise 683 on the overworld and 49 in
a level (`00490760`). No level has lava.

Cue 662, or 665 for a woman, plays when the head comes up from under water. Cue 50 plays when
a fall ends in water or lava, if the player came down from 512 units over it or more; one
that levitates does not fall.

In the game a player who runs out of the water keeps the loop until it slows down. It looks
like a mistake, and the engine ends the loop at the shore (`LiquidSounds`).

### Interface

These are the sounds of category 0, which `00401b90` plays (Steam `00402720`). 22 is an error and
25 a bell, and where the table has both, 25 is for an action that worked. A dash is for a version
that plays nothing there.

| Action | Cue | 1.5C | Steam |
|---|---|---|---|
| Drop an item | 25, 22 | `004dd140` | `004f9db0` |
| Right press on an item that cannot be dropped, or is worn | 22 | `004dd550`, `004e3480` | – |
| Identify an item | 25, 22 | `004dd300` | – |
| Mend an item by the skill | 25, 22 | `004dd460` | – |
| Mend an item with the kit: the kit is left, it is used up, nothing is mended | 431, 421, 22 | – | `00509890`, `00453d80` |
| Put on an item of the junk | 22 | `004df810` | – |
| Take an item out of the junk | 25, 22 | `004dd550` | – |
| Give an item to a quick key | 25, 22 | `004dd550` | – |
| Move an item to a slot where it cannot go | 22 | – | `0044c1a0` |
| Put on a weapon or a shield that the hand cannot take, or without a slot for what comes off | 22 | – | `00509800` |
| Learn a spell that the player already has, or lacks the skill, the level or a slot for | 22 | – | `00453d80`, `0052cb50` |
| Press on the action bar while the pointer mends or identifies | 22 | – | `00453d80` |
| Mix reagents | 53 | `004dc8d0` | – |
| Use an item that lacks a charge or cools down | 22 | `004ad8c0` | `004c7760` |
| Cast a spell that lacks something, see below | 22 | `004adb30` | `004c7ad0` |
| Raise an attribute or a skill; open the character page after the level has risen | 27 | `004ec760` | – |
| Change one of the six choices for a new character | 27 | `004da510` | – |
| Press BASH at a lock or a trap | one of 419–422 and one of 460, 485–487, at once | – | `004530d0`, table `007556f8` |
| Get off a mount without room | 22 | `0042b390` | `004371c0` |
| A message box opens; its button | 25; 24 | `0049eed0` | `004b76e0` |
| A question box: YES, NO | 24 | `0049f2d0` | `004b7200` |
| The box for a name | 24 | `0049e8d0` | – |
| A button of the options and of the keys | 23 | `004361c0` | `005078a0`, `00441e40` |
| A slot or a button of the page with the saved games | 26 | `0052c820` | – |
| A savegame name with a character that it cannot have | 22 | – | `0050b8a0` |
| In a shop: sell, buy, repair or identify; refused | 529; 22 | – | `00453d80` |
| The screen that sets up the party again | 23 | `004d7960` | `004f3710` |

- 400, 401, 413 and 414 are the doors of the main menu.
- What is put on or taken off otherwise is silent, and so are conversations, the quest log and the
  notices of quests, experience and loot.
- A cast is heard to fail without a charge, a scroll, a potion, a reagent or mana, without a weapon
  to work on or a target in reach, with a ring that is not worn, and before the spell is ready
  again. One of a player who is dead, held, busy, ill or silenced is silent, and in Steam so is
  sneaking in a fight (1.5C `00422e30`, Steam `00433a50`).

`UiSounds` (`game/ui_sounds.h`) has the cues of what the engine does so far. The interface tells it
what the rules made of an action, and the main loop gives the cues to `GameAudio::play_sound`. The
plain windows have them too, but offer little that can fail. Not heard yet, because the engine does
not have them: the boxes, the options, the quick keys, the shops and the mounts.

### Ambience

There are three slots, each with a timer that starts at 0. When it runs out it is set to 3 to
6 seconds, and the slot plays a cue of its list, unless its last sound still plays: then it
tries again when the timer runs out next. Under water, and on the rest screen, the timers
stand still.

A sound comes from between 4,608 and 11,520 units from the view on each axis, always towards
the high end of the axis (`00441470`), so from the same side and from above, wherever the
player looks. It goes along with the view.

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

The levels of the other segments have none.

In the overworld it goes by the hour, but for the region of the red sky, which has K or D at
even odds and I.

| Hours | Slot 0 | Slot 1 |
|---|---|---|
| 6–9, 18–20 | 505 | 503 or 506 |
| 9–18 | 500–502 | 504 or 506 |
| Night | 507 | L |

All of this is the same in Steam, in the segments and in the overworld. The engine follows it
(`Ambience`), but has no rest screen yet.

## Speech

A line is `speech/NNN-1622wav/<language><type><line, 4 digits><part, 2 digits>_NNN.wav`, such
as `003-1622wav/EC004500_003.wav`:

- `NNN` is the number of the NPC, which is that of its [script](npc-scripts.md).
- The line is the number of the message in the script, the operand of `msg`, `blurbmsg` or the
  question of `qa` and `priorityqa`. What `outmsg` puts together and the replies of the player have
  no recording (`004c75b0`).
- About 1180 of the 3000 lines have a recording: all of 54 NPCs, some of 55 others, none of 27.
- The parts go from 0 up for as long as there is such a file. Every file on disk is part 0.
- The type is `C` for an NPC. `N`, a narrator, has no files, and nothing asks for `K` and `P`.
- The files have the languages `E` and `F`. The Collector's Edition looked at always takes `F`
  (`00606a84`), Steam the letter of its [`language.txt`](../formats/configuration.md#languagetxt),
  or else `E`. Neither looks for a line in another language.

The recordings wait in a queue of 32, and more are dropped (1.5C `0051d520`, `0051d600`; Steam
`005413d0`, `005414a0`). A speaker's next one starts when its last has ended; two speakers can be
heard at once, except that NPC 55 waits for 54 and 59 for 58 (`0051d580`). Nothing cuts a line off
but leaving the game or starting another: no click, no new line, no end of the conversation.

What the NPCs have to say waits in one queue for all of them (1.5C `0044d5c0`, Steam `00460a00`):

- A message is over as soon as its recording has started, so its script goes on at once, and a
  conversation does not wait for the voice. A question waits for its reply.
- [A remark](ui-conversation.md#the-box-of-a-remark), which is a `blurbmsg`, holds up the queue and its
  script until its recording has ended. Without one it takes 50 ms for each letter and 41 more
  (`004c6a50`). Its box stays for 2 seconds longer, or until the next text.
- While a conversation is open the lines over heads are not shown and hold up nothing, but are
  heard (`0044ceb0`).

`odl::simulation::SpokenLines` says which recording starts when and which line is shown, by the
lengths of the files that `odl::assets::SpeechFiles` finds, and `GameAudio` plays them. Not as in
the game:

- The language is always `E`, that of the texts.
- Only the lines over heads take turns, and messages and questions wait for none of them.
- The queues are not in the saved games: a script goes on from a line that was being said.
- The NPC does not move as it speaks.

## Music

The Collector's Edition has the theme and no other music. It starts after the first films and at
each return to the main menu (`0050b430`), begins again as soon as it ends (`0050b5f0`), and
plays on while the player creates a character and the level loads. When play begins it fades out
(`0050b450`).

The Steam release has a list of 14 tracks (`00789a9c`): 0 and 5 the menu theme, 1 `openmix`,
2 `Outro`, 3 `Dephts`, 4 `Tension`, 6 `Credits`, 7 `Fight`, 8 `Soulscreamer`, 9 `Warrior`, 10
`Dangercombat`, 11 `Enigma_flute`, 12 `Death_DL`, 13 `Dungeonlordscredits`. The main menu has
track 0. In play the segment and the last track of this table decide (`0052e0b0`). A new segment
or another game does not reset the last track:

| Segments | Tracks |
|---|---|
| 0, the overworld | 2 after 1, 0 after 2, else 1 |
| 4–8, 10 | 13 |
| 11, 12 | 3 |
| 14, 37, 42 | 6 |
| 36, 40, 41 | 5, and after it 0 or 6 at even odds |
| The others | 4 after 3, else 3 |

- **Pause.** The next track, and the theme again, comes 2 seconds after the end of the last
  (`0052e400`). It comes at once in a new segment, after the theme has faded out, and when the
  combat timer has run out.
- **Combat.** When a creature is free to act and has the player as a target in sight, and no
  combat timer runs, 4 times in 10 a track begins: 9, 8, 7 or 10, each as often (`00435ac0`).
  With or without one the timer is then 60 seconds. It is cut to 3 while no creature that the
  player can fight is within 32,768 units in a clear line, whatever way the player looks
  (`0044b450`), and when any creature dies (`00427eb0`). A fight track plays again and again until
  the timer runs out (`0044ab40`).
- **Victory.** After a kill during a fight track, 11 follows when the timer runs out, unless a
  creature acts against the player before that. With the timer out already, 11 begins at once.
- **Death.** 12 begins when the player dies (`00428668`). A dead player has no foe in sight, so a
  running timer cuts it after 3 seconds.
- **The way back** (`0052e270`). A second stream lets these tracks interrupt the track of the
  segment, which goes on from there after the fight, 11 or 12.
- **Fades** (`004b6af0`) go by 64 of 127 steps a second, from or to the volume that is set: 2
  seconds at the full volume, and as much less at a lower one. There are two, the theme when play
  begins and a track that goes on. All else starts and stops at once.
- **A new segment** (`00452730`) stops the music, and its track begins when it has loaded. The
  combat timer runs on.

`rules::Music` makes these choices, from what `GameAudio` tells it each frame of the game
(`Simulation::fighting`, `Play::loads`) and of the mixer. Not as in the game:

- The window for a new character stands in for the main menu, so the theme begins with it. There
  are no films yet to stop the music.
- A game loaded during play stops the music and starts a track of its segment. The original can
  only load from the main menu, with the theme in between.
- A track that a fight interrupts fades out over 10 milliseconds, against clicks.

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
- **The simulation** never calls the audio. It leaves *sound requests*
  (`Simulation::SoundStart`: a cue, where it comes from and how far it is heard, and the
  creature that it stays with or the door that makes it), which `Play` collects and `GameAudio`
  plays each frame.
- **Loops are not started and stopped but stated**: each frame the game lists the loops that
  should sound, each with a key, and the mixer starts and fades what differs. A saved game
  needs nothing about sound that way.
- **What differs between the versions** is the music and some sounds of the interface. All else
  is shared.

### Not as in the game

- Every cue is in memory, so an event that is silent there for want of its sound is heard
  here. That is a limit of the original's memory.
- There are 128 voices, and the quietest gives way to a new one. The 8 of one cue stay, as
  they change how a crowd sounds.
- Speech is streamed, and a sound that is stopped, or whose level changes, fades over 10
  milliseconds, against clicks.

### The steps

Steps 1 to 3 and 6 to 8 are done. The window that Pause opens has the five volumes, and a button
that plays a cue by its number.

| Step | What | After |
|---|---|---|
| 1 | Library, `MONSOUND.DAT`, sound library, mixer, the five volumes and their sliders under Pause | |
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
