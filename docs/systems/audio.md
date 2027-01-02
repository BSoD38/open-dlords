# Audio

This page explains how the two versions play sounds, speech and music, and how this engine does it. [What is
left](#what-is-done-and-what-is-not) waits for other systems, or is an idea of our own.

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
| Plays the impacts of a strike and of a missile | `00426d60`, `00428ba0` | `0042b0d0`, `0042d9b0` |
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
`DL_Theme.mp3` is an MP3 stream in a RIFF container. The films are Bink and have [their own
sound](ui/main-menu.md#the-films).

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
| 5 | It casts a spell | No |
| 8, 9 | It breathes: see [the voice of a creature that casts](#casts-and-effects) | No |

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
| 5, 8, 9 | `00423d9f`, `0042479d` | `004350d4` |

What plays the groups from 10 up was not found.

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
  cast (`00529520`). An enchanted weapon does the same for as long as the enchantment lasts (`00529a40`).
  [Cue 17](#casts-and-effects) plays once when an emitter on a hand is made, but not for an enchantment.
- The **effects** of kinds 32 and 42 keep cue 31 where they are (`0051deb0`).
- The **time spell** keeps cue 15 (`00441550`).

Each frame, `nearby_loops` lists the loops of the first three kinds above, and `Mixer::set_loops` starts,
moves and fades what has changed. When more than eight loops ask for the same cue, the eight loudest are heard. A loop
that found no voice gets one as soon as there is room. In the game the first eight get the voices, and a prop that found
no voice is silent until the player has gone out of its range and come back.

The engine has no time spell, so it leaves out the loop of the time spell and the slower rate under it. It also does not
make the [emitter along a weapon with a strike effect](effects/carried-emitters.md#an-attack).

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

### Attacks

An attack is heard three times: the voice of a creature as the attack starts ([group 4](#creatures)), the swing shortly
before each hit, and the impact as the hit lands. The swing follows the attacker and plays whether the attack hits or
not. The impact follows the target. Both versions have the same cues and the same tables.

Two things choose a cue: the class of the weapon, and what the weapon meets. Every item has a
[sound class](../formats/tables/item-table.md), and so has an unarmed hand, which is an item too:

| Class | Of | Swing |
|---|---|---|
| 0 | Large weapons | 466 to 469 |
| 1 | Medium weapons, and a creature without a weapon | 470 to 473 |
| 2 | Small weapons | 474 to 477 |
| 3 | Fists | 474 to 477 |
| 4 | Kicks. No item has it: a kick in a style of Kung Fu turns class 3 into it | 470 to 473 |
| 5 | Arrows | none |
| 6 | Magic | 493, 494 |

The names of the classes follow those of the sound files.

**The swing** (`0042cbb0`, with the table `00601be8`; Steam `004389d0`, `007526b0`):

- It goes by the weapon in the main hand, also for a hit of the second hand. The two swings of one attack never have the
  same cue.
- It comes 0.1 seconds before the hit. A few moves have times of their own, which `rules::Move::swings` holds. In Steam
  the attack speed of a player shortens the time, as it does for the hits.
- Class 6 takes the place of the weapon when the weapon is enchanted, when the claws are lit, and for an attack of
  [style](combat/moves.md) 3. Class 4 takes its place for the kicks of styles 0x30, 0x34 and 0x38, and for every attack
  of body type 77.
- A player that bashes a prop swings after 0.25 seconds. A thief swings 0.1 seconds before its hand gets to the gold.
- Nothing is heard if a stagger, a hold or death ends the attack before.

**The impact** of a strike (`00426d60`, Steam `0042b0d0`) goes by how the attack ends. The next table says what plays;
the pairs of cues are further down.

| The attack | Cue |
|---|---|
| Does damage | By the damage alone, see below |
| Does damage by magic, or to a monster of type 3, 4, 9 or 10 | The impact of the class on that material |
| Is stopped by armour, or the target cannot be hurt | The impact of the class on its material |
| Is stopped by a shield | The guard of the class and the shield. Without a shield in its hand, as for stopped by armour |
| Is stopped in part, in Steam | The cue of the shield, and then the one of the damage |
| Is parried, in Steam | As for stopped by armour |
| Misses; is dodged; is parried, in the Collector's Edition | The miss of the class: always for a player, 1 time in 2 for a creature, and never against a monster of type 3, 4, 9 or 10 |

"By magic" means that the weapon has a strike effect or is enchanted, or that its claws have an element. The cue is then
478 or 479 in every case but the shield.

| Damage | Cue (`00424fd0`, Steam `00425120`) |
|---|---|
| 1 or 2 | 435, 436 |
| 3 to 5 | 435, 436 or 425, 426 |
| 6 to 14 | 425, 426 or 415, 416 |
| 15 and more | 415, 416 |

A fall and a door that crushes somebody use this table too (`0049a994`, `00498b72`; only read in the Collector's
Edition).

**The impact of a missile** (`00428ba0`, Steam `0042d9b0`) is the same with three differences. Damage has the cue of the
class on flesh, whatever the amount. A miss is silent, and so is a missile that flies past or meets a wall. The class is
the one of the missile: 5 for arrows, and 0 for one weapon to throw.

**The materials** (`00601a28`, Steam `007524f0`). Each place has two cues, and one of them plays at random. For armour,
the game picks one of three materials at random, whatever the target wears. The types are the
[types of a creature](../formats/tables/data-tables.md#the-type-of-a-creature).

| Class | Flesh | Armour, one of three | Slimes and plants (types 9 and 10) | Shadows and spirits (types 3 and 4) |
|---|---|---|---|---|
| 0 | 415, 416 | 417, 418; 419, 420; 421, 422 | 423, 424 | 423, 424 |
| 1 | 425, 426 | 427, 428; 429, 430; 431, 432 | 433, 434 | 433, 434 |
| 2 | 435, 436 | 437, 438; 439, 440; 441, 442 | 434, 445 | 434, 445 |
| 3 | 446, 448 | as class 1 | 433, 434 | 433, 434 |
| 4 | 449, 450 | as class 0 | 423, 424 | 423, 424 |
| 5 | 434, 445 | 452, 453; 454, 455; 456, 457 | 434, 445 | 434, 445 |
| 6 | 478, 479 | 478, 479 | 478, 479 | 478, 479 |

**Misses and guards** (`00601bb0` and `00601c58`, Steam `00752678` and `00752720`). The shield has a sound class as well: 0, 1 or 2. A
guard of magic has 478 or 479 whatever the weapon.

| Class | Miss | Shield 0 | Shield 1 | Shield 2 |
|---|---|---|---|---|
| 0, 4 | 460, 461; none for 4 | 485, 486 | 421, 422 | 421, 422 |
| 1, 3 | 462, 463; none for 3 | 487, 488 | 431, 432 | 431, 432 |
| 2 | 464, 465 | 489, 490 | 441, 442 | 443, 444 |
| 5 | 464, 465 | 491, 492 | 456, 457 | 458, 459 |
| 6 | 478, 479 | 478, 479 | 478, 479 | 478, 479 |

**Bows and throws** (`0042c1e0`, `0042c620`, Steam `00437f40`, `004383c0`). Cue 480 plays as the arrow shows, and 481 or
482 as it leaves, at [the times of the shot](combat/missiles.md). A throw has cue 483, before the weapon leaves: 0.06
seconds for body types 61 and 79, 0.05 for the body types that throw after 0.43 seconds and for a player, and 0.1 for the
others. Body type 40 has the swing of class 0 in its place. A player throws with action 56 and cue 484 one time in two;
this engine always plays action 60 and cue 483.

**Giants** hit the ground with cue 411 and a cloud of dust, effect 113. Body types 25 and 152 do so as an attack of style
0xF lands, whether it meets somebody or not. The giants below do so as they fall dead (`0041ba50`, Steam `00427eb0`):

| Body types | Seconds after death |
|---|---|
| 8, 16 | 0.75 |
| 25, 40, 152 | 1.25 |
| 35 | 3.0 and 3.55 |
| 36, 73, 146 | 1.9 |
| 69, 72, 74 | 3.73 and 4.03 |
| 79 | 3.0 |
| 83 | 2.0 and 4.0 |

In this engine `rules/attack_sounds.h` has the tables, `ComingSounds` holds the sounds of an attacker that are still to
come, and `Simulation::play_impact` plays the impacts. Three things differ: the dust of an attack comes with the sound and
not 0.05 seconds later, a target that cannot be hurt always sounds like armour (the Collector's Edition has the cue of
the class on flesh, `00424f80`), and a missile never meets a corpse.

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

### Casts and effects

Casting a spell is heard in up to three places: on the hand as it lights up, at the caster as the missile leaves, and on
whoever the spell damages. The cues are numbers in the code, not in a table of the game. "On" a creature means that the
sound stays with it (category 1). "At" a place means category 4.

| What happens | Cue | Where | 1.5C | Steam |
|---|---|---|---|---|
| An [emitter](effects/carried-emitters.md#asking-for-an-emitter) appears on a hand or along a weapon: a cast, lit claws, a strike effect, or status 21 or 22 | 17 | On the creature | `004213aa`, `004321b5`, `0043237a` | `00424608`, `0043eb6b`, `0043ed4c` |
| The missile of a spell leaves | see below | At ¾ of the caster's height | `00421310` | `00424440` |
| A spell works without a missile | see below | | `00423dff`, `00424a7a` | `00424440` |
| A [magic weapon](effects/launching.md) shoots | see below | At ¾ of the shooter's height | `0042bd10` | `00437a40` |
| A spell damages somebody, or a fire that burns on somebody does | 478 or 479 | On the victim | `0041be30`, `0041c51d`, `0041a810` | `00427eb0`, `004299b0` |
| The resistance of the victim stops all the damage of a spell for one target | 478 or 479 | On the victim | `0041d125` | `0042ee40` |
| The stream of spell 1, 9, 18, 73 or 129 does its damage | 478 or 479, besides the one above | At the victim | `0041cf8f` | `0042ef47` |
| A trap sends its missile | 16 for effects 1, 2, 8, 9, 11 and 13, else 11 | 512 units over the prop | `0053bcf2` | `0056ef2f` |
| Summoned creatures appear | 66, once for all of them | At the first creature | `0053bc47` | `0056ee87` |
| The player uses an item that heals or cures; Steam: that restores mana | 52 | On the player | `004244af` | `0043590c` |
| The player uses an item that refills the crystals; Steam: that restores all mana | 37 | On the player | `004243e8` | `00435a48` |
| The player blows [the horn](inventory.md#galdryns-horn) | 9 | At ¾ of the player's height | `0041b5fe`, `0041b717` | `004279a1`, `00427ac0` |
| A pool or a fire heals the player | 10 | On the player | `00456384`, `00456748` | `0046a9a6`, `0046f1a0` |
| A pool hurts the player, who survives it | 55 | On the player | `00456200` | `0046a830` |
| A fire burns the player | 11 | At the player | `004564c0` | `0046ef20` |
| The player picks up an item that explodes | 14 | At the item | `0042a97c` | `004367a9` |
| A container opens | [its own](../formats/tables/data-tables.md#props-d6propdat), and 64 | At the container | `0053b8cb`, `0053b8d7` | `0056eaa0` |
| A broken prop, a dead creature, its corpse as it goes, or the script of an NPC drops something | 64, once for all items | At the prop or the item | `0053b7da`, `0053e03b`, `0053e15d`, `0053e261` | `0056e2c8` |
| The player reaches a new level | 34 | On the player | – | `0050aaac` |
| The player gets [an award of Talendor](scene-logic.md#the-relics-of-talendor): one of the first four, and any later one | 34, 38 | At the player | `004ecf18`, `004eceda` | `004fe23a`, `004fe205` |

- Damage of the types poison and gas has no sound of its own, and neither has the damage of a wound that bleeds.
- The sounds of a container and of what is dropped have the distances of a prop (category 10): full within 1,024 units
  and silent from 49,152.
- Picking up any other item is silent.
- The new level comes with effect 63, which this engine does not show.

**The sound of a missile.** It starts with the missile, so a caster that loses its spell is silent, and one that Steam
delays is late. The second of two missiles that leave both hands has no sound. A spell with a volley has the first cue
for the breath and the second for each missile after it.

| Cue | Spells |
|---|---|
| 5 | 37 |
| 11 | 3 |
| 13 | 1 |
| 16 | 2, 15, 16, 129 |
| 19 | 9, 18, 73 |
| 19, then 11 | 26 |
| 20 | 33, 35, 119, and 137 four times |
| 21 | 24, 83, 138 |
| 28, 30, 32 | 31, 30, 38 |
| 29 | 32, and 79 five times |
| 40, 46 | 13, 134 |
| 52 | 4, 85, 86, 95, 97 |
| 57, 58 | 72, 19 |
| 60 | 36, 65, 71, 136 |
| 62 | 21 |
| 62, then 46 | 128 |
| 62, then 5 | 135 |
| 67 | 70 |
| 697 | 43 |
| none | 8, 10, 20 |

**Spells without a missile.** In Steam the cue comes as the spell works, which is mostly at the end of the cast. In the
Collector's Edition it comes on the caster as the cast starts, and it goes by how the spell is cast:

- by a creature or from an item for attacks, only spells 11, 12, 34, 44, 49 and 51 have a sound, cue 38, and only if the
  caster is not silenced;
- from any other item, the spell has the cue in the last column. The spells of the table above keep the sound of their
  missile.

| Spells | Steam | 1.5C, from an item |
|---|---|---|
| 5 | 37 | 37 |
| 7, 96, 107 | 61 | – |
| 117, and an item that enchants the held weapon | none | 61 |
| 6, 17, 47, 50, 55, 58, 61, 64, 66, 69, 130–133, 139, 141, which summon | 34, and 33 after 0.1 s | 36 |
| 99, 103, which summon | 34, and 33 after 0.1 s | 34 |
| 102 | 36, and 33 after 0.1 s | 36 |
| 11, 12, 44, 49, 51, 84 | 38 | 38 |
| 34 | 38 | 53 |
| 45 | 38 | – |
| 14, 67 | 33 | 33 |
| 63 | 33 | – |
| 88 | 33 | 33 |
| 140 | none | 33 |
| 27, 105, 106, 116, 118, 120 | 35 | 53 |
| 28, 87, 94, 98, 101 | 35 | 35 |
| 125 | 35 | – |
| 53, 81, 92 | 53 | 53 |
| 46 | 11 | 53 |
| 77 | 696 | 696 |
| 80 | 696, and 53 after 0.1 s | 53 |
| 90 | 52 | 52 |
| 29, 39 | 20 | none |
| 40 | 11 | none |
| 110 | – | 53 |
| 111, 113, 114 | none | 53 |
| 82 | 11 | – |
| 41, 42 | 20 | – |
| 91, 100, 143, 144 | 52 | – |
| 109, 122 | 182 | – |
| 112 | 29 | – |
| 115 | 478 or 479 | – |
| 142, 145 | 66, 54 | – |

**Magic weapons** by their `charge_type`, in both versions: 4: 19; 5: 1; 6 and 12: 60; 7, 10 and 11: 16 for each
missile; 8 and 9: 20.

**The voice of a creature** that casts comes as the cast starts (`00423d9f`, Steam `004350d4`), from a
[group](#creatures) that goes by its action: 8 for the breaths with action 0x44 or 0x5E, 9 for those with 0x7E or 0xA1,
and otherwise 5. A silenced creature speaks only as it breathes. In the Collector's Edition a creature that uses an item
for other spells speaks from group 5 too (`0042479d`).

`rules::Launch` and `rules::Cast` carry the cues of a cast, and the simulation starts them (`Simulation::launch_spell`,
`effect_sounds.cpp`). Not heard yet, as the engine lacks what makes them:

| What is missing | Cue | 1.5C | Steam |
|---|---|---|---|
| Being brought back to life | 34 on the player | `00419c3f` | `004271d4` |
| The Collector's Edition only readies an attack spell, and casts it at the next click | 25 on the player | `00424558` | – |
| Effect 120 over monster 425 as it dies | 61 | `00419764` | |
| Item 215 in the hand of NPC 102, as it launches effect 21 at NPC 103 | 41 after 0.7 s | `0042c121` | `00437a40` |
| A fountain that heals; one that gives immunity to fire | 52; 55, on the player | `00460748`, `00460804` | |
| An area that moves the player | a number in its table | `0045d50c` | |
| A change of segment with a flag of the code set | 61 on the player | `004447e6` | |

A departure from [a Moon Bridge](moon-bridge.md#the-departure) plays cue 63 as its effect is launched, and cue 60 two
seconds later (`004ea922`, Steam `0050c94d`). Both come from the top of the effect. In the game that is too far from
the player to be heard in Fargrove. Here it is [at the bridge](moon-bridge.md#what-this-engine-does).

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
| An arrow of the options or a field of the keys. In the Collector's Edition also a button | 23 | `00436460`, `004361c0` | `005078a0`, `00441e40` |
| A slot or a button of the page with the saved games | 26 | `0052c820` | – |
| A character that is not allowed in the name of a saved game | 22 | – | `0050b8a0` |
| In a shop: sell, buy, repair or identify; refused | 529; 22 | – | `00453d80` |
| The screen that sets up the party again | 23 | `004d7960` | `004f3710` |

- 400, 401, 413 and 414 are the portcullis and the bars of [the main menu of the Collector's
  Edition](ui/main-menu.md#the-portcullis-and-the-bars). The main menu of Steam is silent.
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
offer little that can fail. The options, the shops and the mounts are not heard yet, because the engine does not have
them.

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
- A reply, a topic and the end of a conversation cut off at once what was said in it, and what still waits to be heard.
  Lines that an NPC says without a click of the player in between still follow each other.
- A remark that is shown cuts off whatever its speaker is still saying, so that the voice goes with the text. A message
  cuts off a remark of its speaker. Remarks during a conversation follow each other.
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

- A game loaded during play stops the music and starts a track of its segment. The original can
  only load from the main menu, with the theme in between.
- The combat timer starts anew with each game. In Steam nothing resets it, so the music of a victory can play in the
  game after a fight that the player has quit from.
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

All steps but the last are done. The window that Pause opens has the five volumes, and a button that plays a cue by its
number. What no system of this engine causes yet is silent: see [casts and effects](#casts-and-effects) and [the
interface](#interface).

| Step | What | After |
|---|---|---|
| 1 | Library, `MONSOUND.DAT`, sound library, mixer, the five volumes and their sliders under Pause | |
| 2 | Sound requests; opcodes 68, 113, 38, 78, 97, 94, 76 and 64; doors; `playsfx`, `playefx` | 1 |
| 3 | Loops: props, carried emitters, the player in a liquid, the time spell. Ambience | 1 |
| 4 | Animation sounds: the import of the table, the footsteps, the dust at the feet | 2 |
| 5 | Voices of the creatures and the player; attacks, casts and effects | 2 |
| 6 | Speech, and the pace of a conversation | 1 |
| 7 | Music of both versions | 1 |
| 8 | Sounds of the interface | 1 |
| 9 | A setting of this engine's own, off at first: reverb in the levels, and muffled sound under water | 3 |

## Open points

- Groups 10 and up of `D6MONSND.DAT`.
