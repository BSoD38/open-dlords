# Beams, lightning, streams and clouds

These are effects that reach from one place to another, or send out a row of sprites.

Part of [effects](README.md), which lists the other pages on the subject.

## Beams

**Kinds 88, 89 and 105** are a beam from the caster to its target, for 2,400 ms. Every frame the game [takes both ends
anew](#where-beams-and-streams-start-and-end). It then cuts the beam where the world stops it, or at a creature within 128 units
of the beam, which the beam hits.

The beam is drawn in [quads](README.md#billboards) with texture 101, added to what is behind them at an opacity of 145
of 255. All quads of a beam have the same length. There is one quad for each 128 half widths of the beam's length,
rounded down, and one at the least.

| Kind | Half width | Colour | Emitters where it ends |
|---|---|---|---|
| 88 | 64 | 0, 255, 0 | 80 with 116, 116, 132, at 0.5; 81 with 116, at 1.25 |
| 89 | 64 | 128, 0, 255 | 80 with 92, 92, 131, at 0.5; 81 with 92, at 1.25 |
| 105 | 52 | 255, 224, 0 | 80 with 115, 115, 108, at 0.5; 81 with 115, at 1.25 |

The two emitters are moved to the end of the beam every frame and aimed back at its start. When the beam is over they
emit no more.

**Kind 104** is a beam with a half width of 16, drawn without a texture in one colour, 255, 64, 0. It is one quad, drawn
over what is behind it at an opacity of 145 of 255. Every frame it reaches 49,152 units in the direction it was aimed,
or to where the world stops it, or 512 units past where a creature is within 128 units of it. It has no emitters and no
end of its own, and [nothing in the game launches it](launching.md#the-kinds-that-nothing-launches).

## Lightning

**Kinds 92, 93 and 137** are a bolt to the caster's target, for 2,400 ms. The bolt starts 32 units above where a beam
would start. Every frame it is cut as a beam is, by the world and by a creature within 128 units, which it hits from 350
ms on. Where it meets no creature it hits its target all the same, even a target behind a wall.

| Kind | Colour of the core, and of the glow at the start | Of the glow at the end | Textures of the emitters |
|---|---|---|---|
| 92 | 32, 0, 160 | 16, 0, 96 | 126 |
| 93 | 160, 120, 0 | 96, 80, 0 | 115 |
| 137 | 0, 24, 160 | 0, 24, 96 | 95 |

**Its shape** is a cubic Hermite curve from the start to the target, cut into 23 equal steps of its parameter. The bolt
is a strip along those 24 points. Each point is widened to both sides along the cross product of the direction from the
point before and the line from the camera, with the top of the texture above a bolt that runs to the right. The half
width goes in straight lines through the values below, and at both ends a transparent tip reaches 0.25% of the bolt's
length farther:

| Share of the points | 0 | 0.2 | 0.5 | 0.8 | 1 |
|---|---|---|---|---|---|
| Half width | 61.44 | 307.2 | 204.8 | 614.4 | 122.88 |

**It bends** by its two tangents. They are zero when the bolt is made, are picked anew within the first 190 ms, and then
again every 190 ms. The new tangent at the start is the offset from the start to the end, and the tangent at the end is
0.9 of that offset. Each has up to a fifth of the offset's length added or taken off on every axis at random. The start
turns from its last tangent to the new one over the 190 ms, and the end jumps to its new one.

**It grows** over its first 300 ms: it reaches a fifth of the way at once and the rest by the square of the share of
that time. Until the bolt has grown, its start keeps its last tangent. Over its last 100 ms it fades out.

**It is drawn** with texture 12, twice over the same strip. Both times it is added to what is
behind it, multiplied by its alpha, and only where that alpha is 25 of 255 or more:

- **The core** is the upper half of the texture. Where the texture is transparent it has the kind's colour, and towards
  where the texture is opaque it goes to the texture's own colour, which is white.
- **The glow** is the lower half. It is multiplied by a colour that goes from the colour at the start to the colour at
  the end, while its opacity goes from 255 to 128 of 255.

The texture repeats along the bolt, once every 0.43953 × length + 1.61217 units, and runs towards the end of the bolt by
49.2921 × length^0.5169 units a second. The length is the straight distance as far as the bolt has grown.

After 350 ms the bolt gets two emitters, of kinds 80 and 81 at 2 and 3 times their size. They are moved, aimed and
stopped as the emitters of a beam are.

## Streams and clouds

**Sixteen kinds** are not effects as the others are. The game keeps them as up to 32 records of their own, each with up
to 128 sprites. It draws them after the other effects and before the particles of the emitters. A record holds the place
it was launched from and its target, and the game [takes both anew every frame](#where-beams-and-streams-start-and-end).

A **stream** sends a sprite at regular intervals for a set time, from where it was launched towards its target:

- **Its aim sways.** The point that the stream is aimed at goes from side to side of the target, level and square to the
  line to it, up to 512 units either way. The point moves 1,024 units a second, but only in a frame that sends a sprite.
- **A sprite starts** where the stream does, up to 64 units off on every axis, on a frame of its texture picked at
  random, and flies straight at the stream's speed. Sprites sent in one frame start as far apart as they would have
  flown.
- **It grows** from its first half size to its last over three quarters of the way to the point it was aimed at.
- **It sinks** by the lift of its kind, in units a second, once it has flown three quarters of its reach. Most kinds
  have none.
- **It lands** where the world stops it or at the end of its reach. It then drifts 1,024 units a second in a new
  direction: its own direction turned back, with up to 512 units added on either level axis and up to 512 upwards. It
  fades out evenly and shrinks to half its last size over the fading time of its kind, and is gone.
- **A creature in its way is hit.** The sprite lands there and the creature takes the stream's spell (`00527190`). So a
  sprite touches one creature, once. The creature counts as a cylinder about its body, three quarters as wide as its
  radius, and the kind of the stream says how much farther out it is touched. A sprite passes the dead and the one who
  sent it. Only creatures within 8,191 units of the stream are looked at, or as far off as its target is if that is
  farther.
- **A creature that [guards](kinds.md#guarding-against-missiles-and-streams)** against the stream is not hurt. The sprite lands, or flies back.
- **The frames** of its texture go by 18 a second.

The stream is over when its time is up and the last of its sprites is gone.

| Kind | Textures | Blend | A sprite every | Half size | Speed | Opacity | For | Lift | Reach | Fades over | Touches farther by |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 24 | 124 | Alpha | 50 ms | 96 to 1,024 | 2,048 | 128 | 2.1 s | -128 | 4,096 | 1.5 s | 1,024 |
| 25 | 110 | Added | 25 ms | 128 to 640 | 4,096 | 255 | 3 s | | 3,072 | 0.5 s | 512 |
| 31 | 11, 8, 10 | Alpha | 25 ms | 128 to 640 | 8,192 | 255 | 2.5 s | | 8,192 | 0.5 s | 512 |
| 35 | 128 | Alpha | 25 ms | 128 to 640 | 4,096 | 255 | 3 s | | 3,072 | 0.5 s | 1,024 |
| 41 | 31, 31, 31 | Alpha | 15 ms | 128 to 640 | 6,048 | 255 | 2.5 s | | 6,144 | 0.5 s | 768 |
| 67 | 127 | Alpha | 50 ms | 96 to 1,024 | 2,048 | 128 | 1.2 s | -128 | 2,048 | 1.5 s | 1,024 |
| 69 | 110 | Added | 25 ms | 128 to 640 | 4,096 | 255 | 2.5 s | | 8,192 | 0.5 s | 1,024 |
| 90 | 109 | Alpha | 25 ms | 128 to 640 | 12,840 | 255 | 2.5 s | | 12,288 | 0.5 s | 768 |
| 91 | 24, 23, 124 | Alpha | 25 ms | 128 to 640 | 8,192 | 255 | 2.5 s | | 6,144 | 0.5 s | 512 |
| 94 | 128 | Alpha | 25 ms | 128 to 640 | 4,096 | 255 | 3 s | | 7,168 | 0.5 s | 1,536 |
| 124 | 110 | Added | 25 ms | 128 to 640 | 4,096 | 255 | 2 s | | 5,120 | 0.5 s | 512 |
| 134 | 127 | Alpha | 50 ms | 96 to 1,280 | 2,560 | 128 | 1.75 s | -128 | 5,120 | 1.25 s | 1,536 |
| 135 | 110 | Added | 50 ms | 128 to 1,024 | 3,072 | 255 | 1 s | -1,024 | 3,072 | 0.35 s | 1,024 |
| 136 | 110 | Added | 25 ms | 128 to 640 | 4,096 | 255 | 3 s | | 8,192 | 0.5 s | 1,024 |

- **Kinds 134 and 135** slow down: a sprite loses a quarter of its speed every second, while the way it has flown is
  counted at the full speed. Kind 135 sends its sprites straight up, and they drift 3,072 units a second once they have
  landed. Its sprites also touch a creature that they start inside of.
- **Kinds 31, 41 and 91** have three textures. A sprite is one of four, picked at random: the first texture, the first
  texture with its frames run backwards, the second, or the third. It starts up to 160 units off. Its size is multiplied
  by 0.2, 0.35 or 1 according to its texture, in kind 41 by 0.6, 0.5 or 0.4. A sprite of the second texture of kinds 31
  and 91 keeps one frame, which the game takes from the sprite's place in the record.
- **The kinds drawn by their alpha** draw their sprites from the farthest from the camera to the nearest. The other
  kinds draw them in the order of their record.

A **cloud**, kinds 22 and 33 with textures 128 and 127, is made where it was launched and goes to its target. It moves
2,048 units a second, in a frame that sends a sprite, until it is within 1,024 units, and is then put there.

For 20 seconds the cloud sends a sprite every 35 ms, to a place picked at random within 3,072 units around it and up to
200 above it. The sprite appears over 1.5 seconds: its half size grows from 96 to 1,024 and its opacity to 80 of 255.
Over the next 1.5 seconds it rises 1,024 units a second, shrinks back and fades out. It keeps its frame, and the sprites
are drawn by their alpha, the farthest first.

Every frame, for as long as a sprite of the cloud is left, the cloud gives its spell to the creatures within 2,457.6
units of where it then is.

[Nothing in the game launches](launching.md#the-kinds-that-nothing-launches) kinds
22 and 135.

## Where beams and streams start and end

Every frame, before a beam (`0051e480`), a stream or a cloud (`0051e740`) runs, the game sets its two ends:

- **Its start** is the socket on the caster's hand that it was launched with. Without a socket it is three quarters up
  the caster's body and 128 units in front of it. A cloud keeps the place where it was made.
- **Its end** is halfway up the creature that the caster fights at that moment. Only if the caster fights no creature,
  it is halfway up the creature that the spell was cast at. So a stream is not held on one target: it swings to the next
  as soon as the caster turns to that one. Without either creature the end is in the direction that the caster faces,
  from halfway up its body: 4,096 units away for a beam, 12,384 for a stream and 16,384 for a cloud.
