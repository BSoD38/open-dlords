# Emitters on items and creatures, and changes to a prop

Torches, fires and other props can carry a particle emitter that lasts as long as the prop
([how](../../formats/tables/prop-lights.md#particle-emitters-of-props)). This page is about the other emitters of that sort:
on items that lie in the world, and on the hands and weapons of creatures. It also covers the message with which an
event changes a prop, which can start and stop the prop's emitter.

**Source:** the code of the Collector's Edition (1.5C). Each section says how far Steam was compared.

| | Collector's Edition (1.5C) | Steam |
|---|---|---|
| Makes a lasting emitter | `0050b6c0` | `0052e7b0` |
| Has an emitter emit or not | `0050bae0` | |
| Gives an object an emitter | `0053b260` | `0056e2e0` |
| Makes an item lie in the world | `0050e1b0` | `00531a40` |
| Loads the objects of a level | `005100c0` | `005352a0` |
| Makes an emitter on a creature | `00529520` | `0054e6a0` |
| Asks for an emitter on a creature | `00421380` | |
| Stops the emitters of a creature | `00529690` | |
| Updates the emitters of creatures | `005296d0` | |
| Draws them | `005297b0` | |
| Changes a prop | `004a7f90` | `004c20d0` |
| Sends that change | `004a8190` | `004c2380` |
| Runs an event | `004575d0` | `0046f3f0` |

## Lasting emitters

The game has room for 256 lasting emitters at a time (`00a004a0`), apart from the 128 emitters [of the
effects](particles.md). The routine that makes one takes:

- the [kind of emitter](../../formats/tables/effect-table.md#the-kinds-of-emitter) in ECX,
- a pointer to the position in EDX,
- on the stack, a pointer to a direction, three effect textures that replace the kind's (each -1 to keep the kind's), a
  scale, and 1 for an emitter that lasts.

The routine gives back the emitter's number. Other routines take that number:

| Routine | What it does |
|---|---|
| `0050bae0` | Has the emitter emit, or not: it sets the time the emitter has left to 1 or 0 |
| `0050bb80` | Stops it for good: it emits nothing more and ends with its last particle |
| `0050bbc0` | Says whether it still has a particle |
| `0050bd50` | Moves it |
| `0050bb60` | Frees it |

## An item that lies in the world

One routine gives an object an emitter (`0053b260`). It takes the slot of the object in ECX, the kind of emitter in EDX,
and on the stack one effect texture and a flag. It does nothing for an object that has an emitter already.

- With the flag 0 it makes the emitter itself, 64 world units over the object's position, pointing up, at scale 1, with
  that texture in place of the kind's first.
- With the flag 1 it sends [change 4](#the-changes-to-a-prop) instead, so that every player's game makes the emitter.

The routine that makes an item lie in the world calls it with the flag 0. The emitter depends on the model that the item
lies as ([item-table.md](../../formats/tables/item-table.md), record offset 0x2C), and for a few items on their number.
The routine takes the first row that fits:

| The item | Kind of emitter | Texture | What is seen |
|---|---|---|---|
| Model 12, 17, 21, 22, 23, 26, 54, 55, 64, 134, 137, 139 or 141, or item 546 or 566; never item 262 | 40 | 107 | Blue stars |
| Model 146 | 67 | 128 | A column of dark smoke |
| Model 348 | 40 | 120 | Red stars |

The models of the first row are two keys, a book, a blue potion, a ring, a bracelet, a candle, a skull, a horn and four
statues of gems. The two items are a bow and a shield of the elven spirits. Item 262 is a key of model 12, and the only
item of those models without the stars. Model 146 is a crystal and model 348 a vial of blood. Steam has the same
numbers.

The loader of a level's object file hands an `I` record to that routine with no
[flags](../monsters-and-items.md#an-item). The loader then looks at bit `0x02` of the record's first option byte itself:
an item with the bit that has no emitter yet gets kind 67 with texture 128, the same column of dark smoke as for model
146. One item of each version has the bit, a crystal of the shadow ruins whose model is not 146.

The levels of the Collector's Edition place 33 items: 14 of them carry blue stars, and that one crystal smokes. Steam's
levels place 40 items, with the same 14 and the one. None of the six items of the overworld carries an emitter.

Two more routines call the emitter routine, with the flag 1: the one that drops the treasure of a container (`0053b420`)
and the one that drops treasure beside a prop (`0053b860`, [treasure.md](../treasure.md#where-treasure-is-used)). Each
item that they drop gets kind 40 with texture 107, whatever its model: what falls out of a chest twinkles blue.

## The emitters of a creature

A creature can carry an emitter at a place of its body: a flame on the hand that casts, or along the blade that strikes.
The game keeps 32 of them (`00967c40`), each a record of 0x2C bytes:

| Offset | Type | Meaning |
|---|---|---|
| 0x00 | i32 | The creature |
| 0x04 | i32 | Kind of emitter |
| 0x08 | i32 | The place: a [socket](../../formats/tables/attachment-table.md#sockets) of the body, or the hand that holds the weapon |
| 0x0C | i32 | The weapon, an item number, or 0 for an emitter at a socket |
| 0x10 | i16 | Number of the emitter |
| 0x12 | u16 | Bit 0: in use. Bit 1: stopped, and waiting for its last particle |
| 0x14 | i32 | A sound that plays with it, or -1 |
| 0x18 | i32 | The handle of that sound while it plays |
| 0x1C | f32 × 3 | Position |
| 0x28 | i32 | Opacity of its glow, 0 to 255 |

**Making one** (`00529520`) takes the creature in ECX, the kind of emitter in EDX, and on the stack the place, three
effect textures, a sound or -1, and the item number of a weapon or 0. An emitter that the creature already has at that
place is freed first. The sound is a number of [`MONSOUND.DAT`](../../formats/tables/data-tables.md#sound-list-monsounddat): the
routine has it loop at the creature (`00401be0`) and keeps its handle. The game's table of the sounds that it has loaded
is at `009c8060`.

**Where it is** (`00529480`): with no weapon, at the socket. With a weapon the emitter is on the blade, in the left hand
for place 1 (`0052dd40`) and else in the right (`0052dc00`). The blade lies on the line through the bones `HandRBase`
and `HandR`, or `HandLBase` and `HandL`. A table (`00664368`) gives where on that line the blade starts and how long it
is, by the item's blade shape ([item-table.md](../../formats/tables/item-table.md), record offset 0xA2). For an item
without one these are 104 and 748 units. The emitter is 128 units short of the tip.

**Each frame** (`005296d0`, `00529780`) every emitter in use moves to where its socket or its blade is now, and a light
at it flickers by its kind of emitter (`005290b0`). An emitter whose creature or whose model is gone is freed. An
emitter that was stopped is freed once it has no particle left.

**Stopping** (`00529690`) takes the creature and a place, or -1 for every place. The emitter is stopped for good and the
record waits for its last particle. A delayed action, message `0xb7` (`004a7450`) and two routines that were not read
(`0049c0e0`, `004964b0`) call this routine.

**Drawing** (`005297b0`) goes through the emitters in use from the farthest to the nearest. For kinds 50, 57, 58, 59 and
85 it first draws a glow at the emitter (`0051f310`), as wide as the opacity × 440 / 255 units, when that is more than
1. Then it draws the emitter.

One routine frees all of them (`005299d0`).

### Asking for an emitter

Whatever wants an emitter on a creature calls one routine (`00421380`). It takes the creature in ECX, the kind of
emitter in EDX, and on the stack the place, three textures, a sound or -1, a second sound or -1 for the emitter to keep,
the item number of a weapon or 0, and a time in seconds. If the creature has no emitter at that place yet:

1. a sound that is not -1 is played at the creature (`004a6ed0`, message `0x4f`);
2. message `0xb6` goes to every player (`004a73d0`), and each game makes the emitter as it
   gets it (`004a7340`);
3. with a time above 0, a [delayed action](launching.md#delayed-actions) of type 43 is
   queued for that time, which stops the emitter at that place.

Every call that was read asks for sound 17 and, to keep, sound 18 on the first hand, and for neither sound on the second
hand.

### A spell that is cast

The routine that casts a spell (`00421550`) asks for emitters on the hands of the caster in the cases below, for the
time of the cast. The hands are sockets 0 and 1, but 21 and 22 for monsters of kind 37, and the other way round for kind
83.

| First number of the spell's record | Kind of emitter | Textures | Hands | Time |
|---|---|---|---|---|
| 1, 16 | 59 | 115, 106 | One for 1, both for 16 | The cast |
| 2 | 60 | 115 | One | The cast |
| 3, 30, 32, 79 | 58 | 110, 106 | Both | The cast |
| 13 | 60 | 30 | One | The cast |
| 15 | 60 | 126 | One | The cast |
| 31, 33 | 74 | 9, 10 | Both | The cast |
| 36 | 79 | 95 | Both | The cast and 2.2 s |
| 65, 136 | 79 | 126 | Both | The cast and 2.2 s |
| 71, 83 | 79 | 115 | Both | The cast and 2.2 s |

Case 83 asks for none when the caster is a monster of kind 63, 149 or 150. No other case asks for an emitter. Kinds 58,
59, 60 and 74 are small flames of 128 particles, and kind 79 is a glow of 50.

### Two statuses

While a creature has status 21 or 22, the game asks each tick for an emitter at socket 0, with no time (`00452210`):
kind 74 with textures 9, 10 and 11 for status 21, kind 58 with textures 110 and 106 for status 22. The routines that end
those statuses stop the emitter (`00451ce0`, `00451d00`).

### An attack

The routine that carries out an attack asks for hand emitters for the [lit claws](../combat/moves.md) of thirteen body
types (`0042cbb0`).

It also asks for an emitter along a weapon that has a [strike effect](../../formats/tables/item-table.md#flags), item
flag `0x10000`:

- the emitter is of the kind that the item's record names as its strike effect (offset 0x5C),
- it gets the weapon's item number, sound 17, and sound 18 to keep,
- it lasts for the time of the attack and a quarter of a second,
- it is asked for on the right hand, place 0, and likewise on the left for a weapon in the other hand.

| Strike effect | Texture |
|---|---|
| 50 | 95 |
| 57 | 116 |
| 58 | 110; 95 for item 192 |
| 74 | 9 and 10 |
| 85 | 126 |

A weapon whose record has a level (offset 0xA4) shows the emitter in the hand of a player
character only when the player's Magic Weaponry skill is above 0 and above that level less
4. A monster's weapon always shows it.

## The changes to a prop

Message `0x66` changes a prop, or another object of the same list, such as an item that lies in the world. The sender
(`004a8190`) takes the object's slot in ECX, the change in EDX, and a value and a second number on the stack. It carries
the change out at once and sends it to the other players.

| Change | What it does |
|---|---|
| 1 | A prop with an emitter: the emitter emits when the value is not 0, and not when it is 0 (`0050bae0`). A prop without one: it is drawn when the value is not 0, and not when it is 0 |
| 2 | Its radius becomes 0: nothing collides with it any more |
| 3 | Sets object flag `0x40000` when the value is not 0, and clears it when it is 0. A prop or an item with the flag cannot be picked as the one to use (`00494bf0`), and an item with it is not on the map (`00461500`) |
| 4 | Gives it an emitter of the kind in the value, with the second number as its texture, 64 units over its position, unless it has one |
| 5 | Sets object flag `0x4000` and swaps in the second model of its kind (`0053b310`), as for a crate that breaks |
| 6 | Lowers the transparency of its model to the value, out of 255: the prop fades in |
| 7 | Raises it to the value: the prop fades out |
| 8 | Clears object flag `0x20` when the value is not 0, and sets it when it is 0. Nothing collides with an object that has the flag |
| 9 | Sets its angle about the up axis to the value plus a thousandth of the second number |

The fades of 6 and 7 are queued (`0045e460`, Steam `0046d6a0`) and run each frame (`0045e500`, Steam `0046d730`), at
64 of the 255 a second. A fade goes one way only: change 6 does nothing to a model that is not above the value, and
change 7 nothing to one that is not below it.

The number that fades is a transparency. A model is made with 0, which is opaque (`0046d100`), and the routine that
draws a prop leaves out a model at 255 (`0048e030`). The routine that makes a prop gives one kind a transparency of 255
from the start (`0050e7e0`, Steam `00533980`): kind 359, the door of the Great Tower, which is there but not seen until
an event fades it in.

Option byte 2 of a [prop in a level's object file](../../formats/level.md#objects-bol) sets the
flag of change 3 from the start.

Steam has these nine changes and two more: 10 gives a creature an emitter, and 11 sets or clears flags `0x40000` and
`0x20` together.

**A prop that is not drawn is in the world like any other.** Whether a prop is shown is one byte of the object. Of the
parts that play the game, only the routine that draws a prop reads that byte (`0048e030`); the saved game, the network
and the unloading of a part of the world copy it.

The routine that makes a prop gives a hidden one its radius and height, its place in the collision grid, its sound and
its path map as it does for any other (`0050e7e0`). It clears the byte for record flag `0x40000` on a kind without an
emitter. The level's loader does the same for option byte 0 (`005100c0`). Change 1 writes the byte, or stops and starts
the emitter, and does nothing else.

So a hidden prop stands in the way by its kind's radius, plays its animations, can be worked and can break, both before
an event shows it and after.

The collision routine (`004d1a50`, Steam `004edc20`) passes over these objects. The mover of objects and creatures
calls that routine (`00542dd0`).

- the mover, and what the mover is tied to,
- an object with a radius under 1,
- an object with object flag `0x20`,
- an object with bit `0x40000000` of its identity,
- an object whose field at `+0xf0` is not 0. Only the constructor was found to write this field.

So two things take a prop out of the way:

- a radius of 0, by record flag `0x80000`, a record without a radius, change 2 or the second model,
- change 8.

Of the 64 props that a level of the Collector's Edition hides from the start, 59 are locks and 4 are doors of one kind,
which have record flag `0x80000` and never collide but can be worked. One is a crate of `dungc193` that stands in the
way and breaks. Of the kinds that start with their emitter stopped only one collides, a cylinder with a radius of 2,048
units in its record, placed once in `DLShadowRuinsB97`.

### What else sends a change

Three routines send change 3, and none of the three sends change 1.

- **[A prop that spins](#a-prop-that-spins)** (`0045f560`), as it opens and as it shuts.
- **A trap that is an ambush** (`0053be80`): where the trap's record names no treasure and the prop has a model, the
  trap sends the value 1 to the prop, plays action 19 and the prop's sound (`0053b210`) and spawns the monster
  (`00465340`).
- **A switch that shows the key it took** (`00454d50`). With switch flag `0x08`, a switch that goes on with a key makes
  that key item at the bone `GemBase` of its prop (`0053d650`) and sends the value 1 for the item, so that nobody picks
  it up. The switch removes the item when it goes off (`004546e0`).

### A prop that spins

Three props of the maze of segment 46 spin, stop and open by turns. The player can use one only while it is open, and
using it with its key stops it for good. Each time one opens, it shoots from three of its heads.

A [table of the executable](../../formats/tables/scene-tables.md#tables-of-the-executable) names the three props with a
state flag each. When the segment is loaded, each prop is made impossible to use (`0045f410`, `0045f490`; Steam
`00474680`, `0046e6b0`). Then, in every frame in which its flag is set (`0045f7d0`, `0045f560`; Steam `0046ea70`,
`0046e790`):

1. It spins. Its speed goes towards 2,048 units of angle a second, by the share of the difference that the frame is of
   a second. This lasts 5 to 10 seconds, and for the first time 0 to 5.
2. It slows down, towards 256 units a second in the same way. Once it is under 1.1 times that, it stops as soon as it
   is within the turn of one frame before a quarter turn. It is not put on the quarter turn.
3. It opens: it plays action 19, change 3 with the value 0 lets it be used, and it launches
   [effect 136](launching.md#props-and-places) with sound 19 and spell 18 from each of its three sockets (`004545a0`).
   The sockets are 7, 8 and 9, the bones `EmitBase`, `NostrilBaseA` and `NostrilBaseB`. Each effect goes 2,048 units
   level from its bone, a quarter turn further round from the heading of the prop for each socket.
4. Three seconds later it shuts: it plays action 21, change 3 with the value 1 makes it impossible to use, and it
   spins again.

A prop whose flag is clear stays as it is, open or shut. In segment 46, the area where the player arrives sets the flags
of two of the props, and a switch on each prop clears its flag when the player uses it with the key.

### An event changes a prop

These [event opcodes](../../formats/tables/scene-tables.md#event-scripts-eventsdcl-and-eventscod) send the change:

| Opcode | Arguments | Change |
|---|---|---|
| 41 | prop, change, value, second number | The change it names |
| 52 | | After it has placed an item: 9 with the item's angle, and 3 with the value 1 when its arguments say that the item cannot be used |
| 72 | | 3 with the value 1, on the same condition |
| 88 | prop, status | 3, with the value 1 for a status of 0 and 0 for any other |
| 110 | slot, status | 3 likewise, on the item of a slot of the items that events place |
| 112 | prop | None: it calls the swap of change 5 itself |

Two events have opcode 41. `@TWIDDLEPROP` hands its four arguments on. `@STATETWIDDLEPROP` takes a prop, a change, a
state flag and two values. It sends the first value while the flag is set and the second while it is not.

In each version, 38 triggers run one of the two events, with the same arguments in both versions:

| Change | Triggers | Where |
|---|---|---|
| 1 | 31 | 19 in segment 45, 10 in segment 47 and 2 on the overworld |
| 2 | 1 | Segment 38 |
| 6 | 1 | The overworld, down to 96: the door of the Great Tower, prop 121, appears when its switch gets its key |
| 7 | 3 | The overworld and segments 46 and 50, each up to 255: the crystal in pieces that held Galdryn, prop 421, and two wards fade away |
| 8 | 2 | Segments 46 and 50, with the value 0, each on the ward that the same segment fades away |

None uses another change. The trigger with change 2 takes the boards of segment 38 out of the way once they have
broken.

Segment 45, the shadow ruins, shows what change 1 is for. Its level has gates of shadow, which are props of a kind that
is an [emitter without a model](../../formats/level.md#props). An area where the player arrives sets state flag 2, and
nine triggers that follow that flag stop the emitters of nine gates, once. Other flags, set as the player gets on, start
the emitters again one by one: the gates are the way the level opens up.

## What this engine does

- `odl::level::ground_item` gives an item the emitter of the table above, and `placed_items` gives it the smoke that its
  record asks for. `level::carried_emitter` says where the emitter is. `odl::terrain::placed_items_of` does the same for
  the items of the overworld. Both scenes make those emitters together with the emitters of props. So they run each for
  three seconds before it is seen, which the game does only for the emitter of a prop.
- `odl::simulation::SceneEvents` runs opcode 41 for changes 1, 2, 6, 7 and 8, the five that a trigger asks for.
  `Simulation::take_shown_props` hands what change 1 says to the scene of the level. `SceneEvents` also does opcode 88,
  and does opcode 112 by turning the prop on, which shows its second model.
- After change 2, or change 8 with the value 0, nothing collides with the prop. Changes 6 and 7 fade it at 64 of 255 a
  second, and a prop of kind 359 starts at 255. `Simulation::take_changed_props` names the props that changed,
  `prop_transparency` and `is_prop_passable` say how they are now, and both scenes leave out a prop at 255. All of it
  is in the saved game, a fade that is under way too.
- `odl::scene::LevelScene` makes every prop of a level, the hidden ones too. For a prop with
  an emitter, change 1 stops and starts the emitter; for any other it shows and hides the
  prop. A prop that its record hides starts with its emitter stopped, and an event can start
  it.
- `odl::simulation::spin` turns [a prop that spins](#a-prop-that-spins) by its row of `data::SceneRules::spinners`,
  and `Simulation::turn_spinners` turns the prop, opens and shuts it and launches its effects. The speeds are the
  game's at any frame rate. Where each prop is in its round is in the saved game.
- An item in a level's object file is placed with no flags. So nothing here calls `level::level_item_position`, the rule
  of the item maker's flags, for a level.

A prop that is not drawn turns, moves and stands in the way as the game's does.

Not as in the game:

- A fade is not seen on a part of a model that does not blend, nor on any prop of the overworld: the prop is drawn as
  it is until it is at 255. So the door of the Great Tower appears at once and stays opaque, where the game leaves it
  at 96 of 255, and the crystal is gone four seconds after it broke.
- Change 8 with a value other than 0 also puts back in the way a prop that change 2 took out of it. No trigger sends
  both to one prop.

Not there:

- Changes 3, 4, 5 and 9 by opcode 41, and Steam's 10 and 11: no trigger of either version asks for one. Opcodes 52, 72,
  88, 110 and 112 are on [event-instructions.md](../event-instructions.md).
- Change 1 on the overworld: two triggers of the overworld ask for it.
- The emitters along a weapon with a strike effect. The emitters of a [spell](../spells.md#what-this-engine-does) that
  is cast, of a [status](../statuses.md#what-this-engine-does) and of [lit claws](../combat/moves.md) are there:
  `odl::scene::EmittersOfCreatures` keeps an emitter on a socket of a creature for as long as it is in the list that
  `odl::simulation::Simulation::hand_emitters` gives.

## Open points

- The Steam counterparts of the trap and of the switch that send change 3.
- What sends Steam's changes 10 and 11, besides the routine that has stars rise over a [body that holds
  something](../treasure.md#what-the-dead-leave) (`0056e3e0`, called from `004ac0a0`), which goes through change 10.
- What object flag `0x4000` does, and what field `+0xf0` of an object is.
- How the light at an emitter on a creature flickers for each kind (`005290b0`).
- The texture of the glow that is drawn with five kinds of emitter on a creature.
- Whether Steam's spells and attacks ask for the same emitters. Its routines for the item, the level's loader and the
  change were compared; the others were only found.
- An item that a creature drops or that a player puts down goes through the same routine as an item of a level, with
  flags that are not known.
