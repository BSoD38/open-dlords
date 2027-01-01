# Audio

This page explains how the two versions play sounds, speech and music, and how this engine does it. Most
[steps](#what-is-done-and-what-is-not) of the engine's audio are built.

Both versions use the same library, the Miles Sound System 6.6.

**Source:** the code of both versions, their `mss32.dll` and their files. Nothing was compared with the running games. A
single address means that the routine was only looked up in the Collector's Edition (1.5C).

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
| Queues and plays the sounds of an animation | `0046fd40`, `0046fdd0` | `00485570`, `00485830` |
| Queues a line of speech, and plays the queue | `0051d520`, `0051d600` | `005413d0`, `005414a0` |
| Chooses the music of a segment | | `0052e0b0` |

## The files

| | Collector's Edition | Steam |
|---|---|---|
| `sounds/` | 661 WAV, 56 MB | 662 WAV |
| `speech/` | 2,394 WAV, 4.7 hours | 2,390 WAV |
| Music | `DL_Theme.mp3` | 15 MP3, 8 to 215 seconds |

The WAV files are mono 16-bit PCM at 11,025 or 22,050 Hz, except one file at 44,100 Hz and three in IMA ADPCM.
`DL_Theme.mp3` is an MP3 stream in a RIFF container. The films are Bink and are not covered by this page.

A sound is named by its **cue**, which is its number in [`MONSOUND.DAT`](../formats/tables/data-tables.md#sound-list-monsounddat).
The two versions have the same 742 cues. The one difference is that cue 529 is resident in Steam.

## Categories

Every sound is played under a category. The category sets how far the sound is heard, what it follows and which volume
applies. Distances are in units of the world.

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

- Category 7 sets distances only if it is given a range, and its only caller gives 0.
- A door makes no sound if the followed creature is more than 24,576 units from it.
- Only four things loop: a prop, a carried emitter, the player in a liquid, and the time spell. The sound of a moving
  door plays once.

## Volume, direction and rate

- The volume is `master × bus`, both from 0 to 1. For every sound, the 3D provider turns the volume into a gain of
  `volume^(5/3)`. Music is not played through the provider, and its volume is its gain.
- Beyond the minimum distance, the gain falls off as `min / distance`. Beyond the maximum distance there is silence. A
  sound behind the listener has 0.75 of its gain.
- The two channels depend on `p`, the angle between the direction of the sound and the right of the listener, from 0 to
  1 for a half turn. The left channel gets `gain × p` and the right channel `gain × (1 − p)`. A sound straight ahead, at
  the listener or without a place has half its gain on each side. Music has all of its gain on each side (`22401060` in
  `msssoft.m3d`, `2112aac0` in `mss32.dll`).
- The listener is the view (`0311d360`): its position and the direction it looks in.
- The playback rate is the rate in the table, times the scale of time. The scale of time goes down to 0.35 under the
  time spell. Category 6 keeps its rate.
- Neither version has reverb, echo or a filter. The game opens the device with the EAX provider if there is one, but no
  routine sets a room. The switch for the level of the effects is 0 and is never written (`006979b4`, Steam `007cf114`).
  What that provider does by itself on a sound card with EAX was not read.
- There are 60 voices, and at most 8 for one cue. A sound that finds no free voice is dropped.

A resident sound, marked `R` in `MONSOUND.DAT`, is always in memory. Any other sound is in memory only after something
that names the sound has been made. An event that plays such a sound before that is silent.

## What makes a sound

### Events

The numbers in brackets count triggers. They are the same in both versions.

| Opcode | Operand with the cue | Cues |
|---|---|---|
| 68, no place | 0 | 520 (2) |
| 113, at the prop of operand 1 | 0 | 402 (27), 9, 53, 602 |
| 38, effect | 1 | 63 (3), 585 (2) |
| 78, effect | 1 | 54 (18), 36, 62 |
| 97, effect | 1 | 62 (42), 19 (32) |
| 94, spawner | 9; 11 for its effect | 60 (13); 54 (46), 63 (13) |
| 76, spawn | 8 | none set |
| 5, 6, 35, 36, 47, 105, doors | 3; 4 for 35, 36, 105; 6 for 47 | a row of [the sounds of doors](../formats/tables/scene-tables.md#the-sounds-of-doors) |

Opcode 64 plays the sound of the prop itself. The scripts of the NPCs have `playsfx` and
`playefx`.

### Creatures

A creature calls out when it walks or fights, when it is hurt and when it dies. Its sounds are in
sixteen groups of [`D6MONSND.DAT`](../formats/tables/data-tables.md#creature-sounds-d6monsnddat), and the game plays one
sound of a group at random. The sound follows the creature.

| Group | When | Keeps to the cooldown |
|---|---|---|
| 0 | It walks, with a target nearer than 16,000 units. Monster 744, which never walks, calls while it stands | Yes |
| 1 | It has a target nearer than 16,000 units: 1 time in 5, whatever it is doing | Yes |
| 2 | It is hurt and lives | Yes |
| 3 | It dies | No |
| 4 | It starts a melee attack: 1 time in 2, and always for some body types | No |
| 5 | It uses an item, in the Collector's Edition alone | No |
| Others | It casts a spell, for some body types (`00423d9f`, Steam `004350d4`) | No |

The exact rules:

- The cooldown of a group is the number of seconds in the table, plus a random part of up to the
  same length (`00497ef0`).
- All creatures of one monster kind share the cooldown, because the game loads the sounds once for
  each kind (`0049b9b0`). Each of them counts it down in its own update (`00497eb0`), so ten goblins
  wait a tenth of the time of one.
- The cooldown of groups 0 and 1 starts as soon as the last one is over, whether the creature was
  heard or not.
- Group 1 is silent while an NPC speaks a line, and both 0 and 1 are silent while the creatures are
  held, as behind a page of the game.
- Group 2 also plays when an attack does no damage but staggers the creature. Damage by poison is
  silent until it kills.
- The body types that shout with every attack are the ones that
  [fight like a player](combat/moves.md), and 16, 34, 36, 44, 51, 59, 60, 63, 69, 72, 73, 74, 79, 83,
  85, 146, 149, 150, 151, 156 and 157. Types 79 and 83 shout every second time with style 15.
  Shooting and throwing are silent.
- A terrain monster with the flag 0x08 would call without a target
  ([terrain](../formats/terrain.md)), but the files set it on none.

In this engine `CreatureVoices` keeps the cooldowns, and `Simulation::play_voice` plays any group of a
creature at once.

| Group | 1.5C | Steam |
|---|---|---|
| 0 | `004998ea`, `0049911d` | `004b27f1`, `004b2fe4` |
| 1 | `00498e0c` | `004b24b7` |
| 2 | `0041c553` | `00428b22` |
| 3 | `0041c089` | `00428674` |
| 4 | `00432b36` | `0043f740` |
| 5 | `0042479d` | |

Group 8 is set in 17 of the 120 records. What plays it, and the groups from 9 up, was not found.

### Animations

Footsteps are heard when a foot touches the ground, and so are landings, steps through water and the
roars of ogres. A [table](../formats/tables/animation-sounds.md) in the executables has them, with
the frames they belong to. Some of them also raise a puff of dust at the feet.

- A sound plays once its frame is reached, and in a looping animation on every turn. It follows the
  playback speed, and the creature that makes it (category 1).
- A creature leaves out a cue that it played in the last 0.2 seconds, and the dust that comes with it.
- The steps of the characters, cues 370 to 391 and 608 to 613, have two takes: at even odds the cue
  2 higher plays instead.
- All that the creature plays at the time is heard, also an animation that is being eased out. What
  ends before its frame stays silent.
- The dust is particle emitter 65 with texture 129, or for large feet with texture 109 at twice the
  size (`00527fc0`). The [emitters](effects/particles.md) page has how it is drawn.

The action decides which of the 12 tracks of its body type a creature plays (`00449fb0`, `00449550`,
Steam `0045bb60`, `0045c460`). It is the same in both versions, and every other action is silent. So is
what follows an action by itself, until the creature is told to do something again.

| Track | Action |
|---|---|
| 0 | 1, walk |
| 1 | 2, run |
| 2 | 5, step back |
| 3, 4 | 3 and 4, step left and right |
| 5 | 8, 153 and 154, land |
| 6 | 0 and 9, stand: body types 25 and 152, the ogres, only |
| 7 | 62 and 63, walk in a fight or behind the guard |
| 8, 9, 10 | 42, 43 and 44, step left, right and back behind the guard: a player only |
| 8 | 41, one of their attacks: the ogres only |
| 9 | 77, stand in chains: the ogres only |
| 10 | 78, get up: the ogres and body type 72 only |
| 11 | 100, wade: a player only |

- The swings of weapons are not in the table.
- A prop has no such sounds. The routine that plays them has a way for props, but nothing queues any
  for one.

`odl::simulation::AnimationSounds` picks what is due. The simulation starts the sounds and keeps the
dust of the last update, which `scene::launch_effects` hands to the emitters.

### Loops

- A **prop** of a kind with a [range of sound](../formats/tables/data-tables.md#props-d6propdat) plays its sound again and
  again while the player is nearer to the prop than that range (`00454300`). The sound comes from above the prop, by the
  height in the prop's record, or by 512 units for a kind that does not give its size. A hidden or switched-off prop
  makes the sound too, and a prop that an event moves takes its sound along. The files place 29 such kinds: fires, water
  wheels, water spouts and the blades of traps.
- The **emitter on a hand** keeps cue 18 at the position of the creature, except the emitter on the second hand of a
  cast (`00529520`). An enchanted weapon does the same for as long as the enchantment lasts (`00529a40`). Cue 17 plays
  once when an emitter of either sort is made.
- The **effects** of kinds 32 and 42 keep cue 31 where they are (`0051deb0`).
- The **time spell** keeps cue 15 (`00441550`).

Each frame, `loops_around_the_player` lists the loops of the first three kinds above, and `Mixer::set_loops` starts,
moves and fades what has changed. When more than eight loops ask for the same cue, the eight loudest are heard. A loop
that found no voice gets one as soon as there is room. In the game the first eight get the voices, and a prop that found
no voice is silent until the player has gone out of its range and come back.

The engine has no time spell, so it leaves out the loop of the time spell and the slower rate under it. It also does not
make the [emitter along a weapon with a strike effect](effects/carried-emitters.md#an-attack), and cue 17 waits for the
sounds of casts.

### The player's voice

The player cries out when it is hurt and when it dies. The cues depend on its sex and race (`004176c0`,
Steam `0041d440`). Below, `s` is 0 for a man and 1 for a woman, and `r` is the number of the race from 0.

| When | Cue |
|---|---|
| Hurt, 2 times in 3 | 700 + 3 × (`s` + 2`r`), plus 0 to 2 at random |
| Hurt, 1 time in 3 | 660 + 3`s`, plus 0 to 2 at random: a gasp, the same for all races |
| Dies | 630 + 2`s` + 4`r` |
| Hurt because its breath has run out | 681, or 679 for a woman, beside the cry (`00496ac0`, Steam `004ac530`) |
| Ill | A cough at once, then every 1 to 3 seconds: 667, or 668 for a woman. 1 time in 4 it is a heavy breath, 662 or 665 (`00496db0`) |

- There is no cooldown: every time that the player is hurt is heard. As for a creature, that includes an
  attack that only staggers, and leaves out the damage of poison.
- The eighth race, Grendol, is hurt without a cry of its own, because its cues would be 742 to 747 and the
  list ends at 741. It dies with cues that belong to another race and to the gasps
  ([faults](../original-faults.md#wrong-in-both)). No one can choose this race.
- The cues 680 and 682, for a death in lava, are used nowhere.

### The player in a liquid

A loop plays while the player is in a liquid, or up to 1,512 units over the surface of one. The cue is:

- 685 in lava,
- 684 with the head under water,
- otherwise 683 on the overworld and 49 in a level (`00490760`).

No level has lava.

Cue 662, or 665 for a woman, plays when the player's head comes up from under water. Cue 50 plays when a fall ends in
water or lava, if the player came down from 512 units or more over it. A player who levitates does not fall.

In the game, a player who runs out of the water keeps the loop until the player slows down. This looks like a mistake,
and the engine ends the loop at the shore (`LiquidSounds`).

### Interface

These are the sounds of category 0 (`00401b90`, Steam `00402720`). Cue 22 is an error sound and cue 25 a bell. Where a
row of the table has both, 25 is for an action that worked. A dash means that this version plays nothing there.

| Action | Cue | 1.5C | Steam |
|---|---|---|---|
| Drop an item | 25, 22 | `004dd140` | `004f9db0` |
| Right click on an item that cannot be dropped, or is worn | 22 | `004dd550`, `004e3480` | – |
| Identify an item | 25, 22 | `004dd300` | – |
| Mend an item by the skill | 25, 22 | `004dd460` | – |
| Mend an item with the kit: the kit remains, the kit is used up, or nothing is mended | 431, 421, 22 | – | `00509890`, `00453d80` |
| Put on an item from the junk | 22 | `004df810` | – |
| Take an item out of the junk | 25, 22 | `004dd550` | – |
| Give an item to a quick key | 25, 22 | `004dd550` | – |
| Move an item to a slot where it cannot go | 22 | – | `0044c1a0` |
| Put on a weapon or a shield that the hand cannot take, or when there is no slot for what comes off | 22 | – | `00509800` |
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
| A character that is not allowed in the name of a saved game | 22 | – | `0050b8a0` |
| In a shop: sell, buy, repair or identify; refused | 529; 22 | – | `00453d80` |
| The screen that sets up the party again | 23 | `004d7960` | `004f3710` |

- 400, 401, 413 and 414 are the doors of the main menu.
- Putting on and taking off is silent in all other cases. So are conversations, the quest log and the notices of quests,
  experience and loot.
- A failed cast makes a sound when:
  - a charge, a scroll, a potion, a reagent or mana is missing,
  - there is no weapon to work on or no target in reach,
  - the ring is not worn,
  - the spell is not ready again yet.

  A cast by a player who is dead, held, busy, ill or silenced is silent. In Steam, sneaking in a fight is silent too
(1.5C `00422e30`, Steam `00433a50`).

`UiSounds` (`game/ui_sounds.h`) has the cues of what the engine does so far. The interface tells it what the rules made
of an action, and the main loop passes the cues to `GameAudio::play_sound`. The plain windows have these sounds too, but
offer little that can fail. The options, the quick keys, the shops and the mounts are not heard yet, because the engine
does not have them.

### Ambience

Ambience has three slots, each with a timer that starts at 0. When a timer runs out, it is set to 3 to 6 seconds, and
the slot plays a cue of its list. If the slot's last sound is still playing, the slot tries again when the timer runs
out the next time. Under water and on the rest screen, the timers stand still.

A sound comes from a point between 4,608 and 11,520 units from the view on each axis, always towards the high end of the
axis (`00441470`). So the sound always comes from the same side and from above, wherever the player looks. It moves
along with the view.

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

In the overworld the lists depend on the hour. The exception is the region of the red sky, which has K or D at even
odds, and I.

| Hours | Slot 0 | Slot 1 |
|---|---|---|
| 6–9, 18–20 | 505 | 503 or 506 |
| 9–18 | 500–502 | 504 or 506 |
| Night | 507 | L |

All of this is the same in Steam, in the segments and on the overworld. The engine follows it (`Ambience`), but has no
rest screen yet.

## Speech

A line is `speech/NNN-1622wav/<language><type><line, 4 digits><part, 2 digits>_NNN.wav`, such
as `003-1622wav/EC004500_003.wav`:

- `NNN` is the number of the NPC, which is also the number of the NPC's [script](npc-scripts.md).
- The line is the number of the message in the script: the operand of `msg`, of `blurbmsg`, or of the question of `qa`
  and `priorityqa`. Texts that `outmsg` puts together and the replies of the player have no recording (`004c75b0`).
- About 1180 of the 3000 lines have a recording: all lines of 54 NPCs, some lines of 55 others and none of 27.
- The parts are numbered from 0 up, for as long as there is such a file. Every file on disk is part 0.
- The type is `C` for an NPC. The type `N`, a narrator, has no files, and nothing asks for the types `K` and `P`.
- The files have the languages `E` and `F`. The copy of the Collector's Edition that was looked at always takes `F`
  (`00606a84`). Steam takes the letter of its [`language.txt`](../formats/configuration.md#languagetxt), or else `E`.
  Neither looks for a line in another language.

The recordings wait in a queue of 32, and any more are dropped (1.5C `0051d520`, `0051d600`; Steam `005413d0`,
`005414a0`). The next recording of a speaker starts when that speaker's last one has ended. Two speakers can be heard at
once, except that NPC 55 waits for NPC 54, and NPC 59 for NPC 58 (`0051d580`). A line is cut off only by leaving the
game or starting another game. A click, a new line or the end of the conversation does not cut it off.

The texts that the NPCs say wait in one queue for all NPCs (1.5C `0044d5c0`, Steam `00460a00`):

- A message is over as soon as its recording has started. So its script goes on at once, and a conversation does not
  wait for the voice. A question waits for its reply.
- [A remark](ui/conversation.md#the-box-of-a-remark), which is a `blurbmsg`, holds up the queue and its script until its
  recording has ended. A remark without a recording takes 50 ms for each letter, and for 41 letters more (`004c6a50`).
  The box of the remark stays for 2 seconds longer, or until the next text.
- While a conversation is open, the lines over heads are not shown and hold up nothing, but they are heard (`0044ceb0`).

`odl::simulation::SpokenLines` says which recording starts when and which line is shown. It goes by the lengths of the
files that `odl::assets::SpeechFiles` finds, and `GameAudio` plays the recordings. Differences from the game:

- The language is always `E`, the language of the texts.
- Only the lines over heads take turns. Messages and questions wait for none of them.
- The queues are not stored in the saved games: a script goes on from a line that was being said.
- The NPC does not move as it speaks.

## Music

The Collector's Edition has no music other than the theme. The theme starts after the first films and at each return to
the main menu (`0050b430`), and begins again as soon as it ends (`0050b5f0`). It plays on while the player creates a
character and the level loads. It fades out when play begins (`0050b450`).

Steam has a list of 14 tracks (`00789a9c`): 0 and 5 the menu theme, 1 `openmix`, 2 `Outro`, 3 `Dephts`, 4 `Tension`, 6
`Credits`, 7 `Fight`, 8 `Soulscreamer`, 9 `Warrior`, 10 `Dangercombat`, 11 `Enigma_flute`, 12 `Death_DL`, 13
`Dungeonlordscredits`. The main menu has track 0. In play, the segment and the last track decide the next track, as in
this table (`0052e0b0`). A new segment or another game does not reset the last track:

| Segments | Tracks |
|---|---|
| 0, the overworld | 2 after 1, 0 after 2, else 1 |
| 4–8, 10 | 13 |
| 11, 12 | 3 |
| 14, 37, 42 | 6 |
| 36, 40, 41 | 5, and after it 0 or 6 at even odds |
| The others | 4 after 3, else 3 |

- **Pause.** The next track, or the theme again, comes 2 seconds after the end of the last one (`0052e400`). It comes at
  once in a new segment, after the theme has faded out, and when the combat timer has run out.
- **Combat.** A fight track may begin when a creature is free to act and has the player as a target in sight, and no
  combat timer runs. Then, 4 times in 10, track 9, 8, 7 or 10 begins, each as often (`00435ac0`). With or without a new
  track, the timer is then 60 seconds. It is cut to 3 seconds while no creature that the player can fight is within
  32,768 units in a clear line, whatever way the player looks (`0044b450`), and when any creature dies (`00427eb0`). A
  fight track plays again and again until the timer runs out (`0044ab40`).
- **Victory.** After a kill during a fight track, track 11 follows when the timer runs out, unless a creature acts
  against the player before that. If the timer has already run out, track 11 begins at once.
- **Death.** Track 12 begins when the player dies (`00428668`). A dead player has no foe in sight, so a running timer
  cuts this track after 3 seconds.
- **The way back** (`0052e270`). A second stream lets the fight tracks and tracks 11 and 12 interrupt the track of the
  segment. The segment track goes on from where it was after them.
- **Fades** go by 64 of 127 steps a second, from or to the volume that is set: 2 seconds at the full volume, and as much
  less at a lower volume (`004b6af0`). There are two fades: of the theme when play begins, and of a segment track that
  goes on. All other tracks start and stop at once.
- **A new segment** stops the music, and the track of the segment begins when the segment has loaded (`00452730`). The
  combat timer runs on.

`rules::Music` makes these choices. Each frame, `GameAudio` tells it about the game (`Simulation::fighting`,
`Play::loads`) and about the mixer. Differences from the game:

- The window for a new character stands in for the main menu, so the theme begins with that window. There are no films
  yet to stop the music.
- A game loaded during play stops the music and starts a track of its segment. The original can
  only load from the main menu, with the theme in between.
- A track that a fight interrupts fades out over 10 milliseconds, against clicks.
- The player can choose [the music of the other version](rulesets.md). A change stops the music, and the other version's
  starts as it does in a new segment. Only the folder of Steam has its tracks.

## The plan

### The library

[miniaudio](https://miniaud.io) 0.11.26 is one header, public domain or MIT-0. It opens the device on every platform,
mixes, resamples, places sounds around a listener, streams, fades, and decodes WAV and MP3. A trial decoded every WAV
and MP3 file of both versions without an error. Decoding the whole of `sounds/` takes some 0.02 seconds on 8 threads
once the files are cached. OpenAL Soft has better 3D sound for headphones, but it has no decoder, no streaming and no
buses, and its licence is the LGPL.

### The parts

- **`odl::formats`**: a reader for `MONSOUND.DAT` (`SoundTable`).
- **`odl::assets`**: the *sound library* (`SoundLibrary`) decodes every cue at start, on worker
  threads, and keeps it until the program ends.
- **`odl::audio`**, a module that knows nothing of the rules of the game:
  - the *mixer* (`Mixer`) has the buses music, speech, effects, ambient and interface;
    a voice is a handle with a generation, so a handle of a sound that has ended is harmless;
  - the engine itself works out the levels of the two channels, by the rules above, as a plain
    function that a test can call (`levels_at`);
  - without a sound device, or in a test, the mixer uses no device and mixes when asked to.
- **The simulation** never calls the audio. It leaves *sound requests* (`Simulation::SoundStart`: a cue, where the sound
  comes from and how far it is heard, and the creature that it stays with or the door that makes it). `Play` collects
  them, and `GameAudio` plays them each frame.
- **Loops are not started and stopped but stated**: each frame the game lists the loops that should sound, each with a
  key, and the mixer starts and fades what has changed. So a saved game needs nothing about sound.
- **What differs between the versions** is the music and some sounds of the interface. Everything else is shared.

### Not as in the game

- Every cue is in memory. So an event that is silent in the game because its sound is not loaded is heard here. That
  silence comes from a memory limit of the original.
- There are 128 voices, and the quietest voice gives way to a new one. The limit of 8 voices for one cue stays, because
  it changes how a crowd sounds.
- Speech is streamed, and a sound that is stopped, or whose level changes, fades over 10
  milliseconds, against clicks.

### What is done and what is not

Steps 1 to 3 and 6 to 8 are done. The window that Pause opens has the five volumes, and a button that plays a cue by its
number.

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
- The cues of attacks and of the code of effects are not all listed.
