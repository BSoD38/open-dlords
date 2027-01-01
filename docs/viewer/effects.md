# Effects in the viewer

In a level and over the overworld the viewer launches the game's effects from its camera:
five by a key or a name, and any of [the 120 kinds that the game
has](../systems/effects/README.md#every-kind-of-effect) by its number, as
`--launch 98`. It draws their models, their sprites, their glows, their trails, their rings,
their beams, their lightning, their streams and the particles of their emitters
([effects](../systems/effects/README.md)), and the light that they give the walls, the ground and the models around them
([lights of effects](../systems/effects/lights.md)).

| Key | `--launch` | Launches |
|---|---|---|
| 1 | `fire` | A fire missile with a trail of smoke, of a warm light, which ends in a burst |
| 2 | `bolt` | A bolt, of a warm light, which ends in a flare |
| 3 | `shadow` | A shadow missile of a violet light, which leaves no trail and ends in a shadow flare |
| 4 | `orb` | An orb between two jets of sparks that turn about it, which flies slowly for five seconds at most and ends in a flare |
| 5 | `swirl` | A swirl, a column of large particles which stays for three seconds and leaves a flare above itself |

The viewer also makes the emitter that a prop carries, the flame of a torch or a fire or a
column of shadow, for the props of a level and for those of the overworld's loaded blocks
([formats/prop-lights.md](../formats/tables/prop-lights.md#the-emitter-of-a-kind)). A level's emitters
are run for 3 seconds before its first frame, and those of a block of the overworld as it is
loaded, as the game runs each when it makes its prop. A prop that starts switched off shows
its emitter without its model, and one that its level's record hides has its emitter stopped
until an event starts it. An item that lies in a level or on the overworld has the emitter
that the game gives it, stars or smoke
([carried emitters](../systems/effects/carried-emitters.md#an-item-that-lies-in-the-world)).
The emitters stay when the props are hidden with their key; `--no-props` leaves them out
with the props.

`--emit` with the number of a kind of the [effect table](../formats/tables/effect-table.md), 0 to 89,
makes an emitter of that kind 2,048 world units ahead of the camera, or where something
stops the way there, with the textures of its kind. It emits for as long as its kind says,
and the key 6 makes it again where the camera then looks. It is there to look at the kinds
that little or nothing in the viewer makes yet: those whose particles circle their emitter,
the one drawn as rings, which sends its rings to the right of the camera, and those that are
lit. A lit particle takes the lights of the level around its emitter, the player's among
them, and over the overworld the light of the hour.

The textures, the kinds of particle emitter and the models are those of the imported
[table](../formats/tables/effect-table.md); a texture or a model is read from the install when an
effect first shows it. One that the install lacks or that cannot be read is reported once,
and what it would show is left out.

What flies goes the way the camera looks, until a solid of the level stops it, its doors
where they stand, or the ground of the overworld. A kind that stays, as the swirl does, is
put 2,048 world units ahead of the camera, or where something stops the way there. The rings
of kinds 27 to 29 lie around what launched them, which is the camera. A beam, or a bolt of
lightning, starts 256 units under the camera, which would see nothing of one that it looked
straight along, and is aimed at the point 16,384 units ahead. The beam of kind 104 has no
end of its own and stays for as long as the level or the overworld is shown. A [stream or a
cloud](../systems/effects/beams.md#streams-and-clouds) starts under the camera as a beam does
and is aimed at the point 4,096 units ahead. Kind 135 sends its sprites straight up from
there, which a camera that looks level does not see. Any number can be alight at once: the
title counts them, and the particles. The flicker of a light is drawn anew 60 times a second
and the particles take 60 steps a second, both from the same sequence of random numbers in
every run, so `--shot` with `--launch` and `--seconds` gives the same image each time. The
particles that bounce or end on a hit are stopped by what stops the effects.

A kind that is on a creature or goes for one is launched on the creature that the camera
looks at, or on the nearest one when it looks at none: `--launch 50` puts the rings of a
status on it, `--launch 30` the vines about its feet, and `--launch 32` sends a swarm at it
from the camera. The effect is at the socket where the game puts the effect of a status:
over the head, on the right hand, at the shield or on the chest
([launching effects](../systems/effects/launching.md#statuses-and-conditions)). It
goes with the creature, and one that the game holds for as long as a status lasts stays
until the creature dies. Where there is no creature these kinds stand where a kind that
stays is put. [The bubbles](../systems/effects/kinds.md#bubbles) of kind 43 show only under
water, around a creature that is in it or around that place.

A level's walls take a moving light only where it is brighter than their lightmap, so an
effect shows little in a room that is lit and much in a dark one. On the overworld it shows
by night, `--hour 0`. Both show it best with the player's light off.

What is not there yet:

- The emitters of creatures, and the other changes that an event makes to a prop.
- Props and creatures stopping what flies, which goes through them: only the creature that
  an effect goes for stops it.
