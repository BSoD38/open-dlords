# Levels in the viewer

```sh
dlview "/path/to/Dungeon Lords" --level Inn21
```

`--level` names a level by its `.bsp` file in the install, with or without `.bsp` and
case-insensitively. The viewer shows the walls of the level with their textures and the light
of the level's lightmaps, both mapped as the game maps them
([systems/level-drawing.md](../systems/level-drawing.md)), the props that the level's object
file places in it, each with the transform the game gives it
([systems/model-drawing.md](../systems/model-drawing.md#the-transform-of-a-prop)) and lit by all
the lights of the level that reach it
([systems/model-drawing.md](../systems/model-drawing.md#what-the-code-here-does)), the level's
monsters and items, and a camera that flies through them. The walls have the light that props
such as torches paint on them
([systems/level-drawing.md](../systems/level-drawing.md#the-light-that-props-paint)). The props
need [the import](README.md#the-import); with `--no-props` the viewer needs nothing of it, and shows
the walls as the level's files light them. Of a level that is in several
[segments](../formats/tables/segment-table.md#the-segments) the viewer shows the one with
the object file of the same name, or else the first.

The level's doors are shut, as its files have them, until F opens them: each then slides or
rotates the way the game moves it
([systems/level-drawing.md](../systems/level-drawing.md#doors)), and a prop is lit by a light
that an open door no longer occludes. In the game an event moves a door, each at the speed
its trigger gives it, and the events that the viewer runs do so too, as the camera sets them
off. F moves all those of a level together, at the speed that most of the game's triggers
give, and a door that rotates without end rotates for as long as the doors are open.

A prop is off as the game makes it, a chest shut and a lever up, and loops the animation it
starts in ([systems/prop-animation.md](../systems/prop-animation.md)): the blades of a trap
swing, a water wheel turns. U uses the prop ahead of the camera, which turns it on, and off
again: a chest opens, a lever goes down and comes back up, and a crate or a barrel falls
apart as its second model. It sets off what the game's [scene logic](../systems/scene-logic.md)
makes of it: other levers move with the first, and creatures wake. A switch that has nothing
to show for it, or is not drawn at all, as the lock of a door, works too. No switch needs its
key. A prop that nothing comes of in the game, or that is done with, such as an open chest,
turns on and off all the same. K turns on every prop of the level that can be, and
`--props-on` shows a level with all of them on; both only show the props that way, and
nothing comes of it. The viewer puts a broken crate back whole, which the game never does.

Water and lava are drawn as the game's shaders draw them
([systems/level-drawing.md](../systems/level-drawing.md#water)): a reflection of the environment
map that the level's segment names in the install's `waterart` folder, perturbed by a bump
map of waves that scrolls and rotates, lit by the level's lightmap and alpha-blended over
what is under it. Which segment a level is in comes from [the import](README.md#the-import); with
`--no-props`, which imports nothing, the water reflects the sky image the game starts with.
If an image cannot be read the viewer says so and shows the level without its water.

The camera carries the light that a player character carries
([systems/level-drawing.md](../systems/level-drawing.md#the-light-the-player-carries)), as if it
were the eyes of one who looks where the camera looks: a warm light on the walls and the
water a little ahead, which a wall stops, and one over the head for the props. It flickers
as the game's does, sixty times a second. The level lies in its fog
([systems/level-drawing.md](../systems/level-drawing.md#fog)), black in a closed level and the
colour of the hour in one under the sky, and where nothing is drawn the window has the
colour of the fog. The light's colour and the end of the walls' fog range are those of the
release shown: the Steam release where the install has `DLSteamEdition.exe`, a file the
viewer looks for and does not open. The fog comes from [the import](README.md#the-import): with
`--no-props` there is none.

A level under the sky has [the sky](README.md#the-sky) over it, where its walls leave the view open.
Which levels those are comes from the import too.

The monsters that the level's object file places are where the game puts them
([systems/monsters-and-items.md](../systems/monsters-and-items.md)): each as the body type of its
kind, with the heading it is placed with, and set down on the floor under it unless its record
keeps it where it is. A monster plays the animation that the game starts a creature in, all
those of one body type in the same pose. One that is awake then wanders by the level's
waypoints, or goes where its script sends it, as an innkeeper does behind the counter
([systems/creature-behaviour.md](../systems/creature-behaviour.md)). It goes [around the props
and the others](../systems/creature-behaviour.md#a-way-around) on its way. The light on it
changes smoothly as it goes. What it does is the same each time a level is shown first, and
with a `--shot` after the same `--seconds`. The items lie at their stored positions, each as
the model of its item. Both are lit by the level's lights as a prop without light factors of
its own is. A monster that the game spawns unseen is skipped until it comes out.

The creatures take the camera for a player character who stands under it, with the camera 144
level units over the feet. A monster that [notices](../systems/creature-behaviour.md#noticing)
the camera comes after it, stops where it could strike, and stays with it. It does nothing
else: there is no fighting yet. The camera can fly and go through walls, so a monster may
have no way to it. Dormant ones [wake as in the game](../systems/creature-behaviour.md#waking):
by the events that the camera sets off as it enters an area or uses a prop, out of the ground
as it comes near, or by their scripts. Characters greet it as far as they do without words,
and U speaks to the one ahead, which turns a chest that is a mimic into what it is. 0, or
`--unnoticed`, has all of them go about as if nobody were there.

A monster has what it wears and holds
([systems/monsters-and-items.md](../systems/monsters-and-items.md#what-a-monster-wears-and-holds)):
the pieces that the gear of its record gives it, each at the bone of its body that the game
attaches it to, and a head piece worn in place of hair on the body's own skeleton. A body that
the game dresses as the player has the hair of its body type, and the textures of the armour it
wears in place of its own; an ogre in hair has a head with hair, and a marked man his scar.
Every second monster is drawn mirrored, as the game draws it. The game rolls for each piece of
gear; the viewer's rolls are its own and the same each time, so a monster may wear another of
the items its record allows than it does in a given game.

| Option | Does |
|---|---|
| `--waypoint <number>` | Places the camera at that waypoint of the level, a little above it, looking along its first link. Without it the viewer takes the first waypoint that leads to another; some levels begin with waypoints outside their walls that lead nowhere |
| `--at <x>,<y>,<z>` | Places the camera at that position, in the level's units |
| `--yaw <degrees>`, `--pitch <degrees>` | Looks that way: from the level's Z towards its X, and above the horizon |
| `--fov <degrees>` | The vertical field of view of [the camera](README.md#the-camera), from 1 to 179. Without it, the game's |
| `--unlit` | Shows the walls without their light, and the props in one distant light of the viewer's own |
| `--light-alone` | Shows the light on white walls |
| `--light-where-taken` | Offsets the lightmap by a quarter of a sample, to where the level compiler computed it ([systems/level-drawing.md](../systems/level-drawing.md#coordinates)). The game draws it without that |
| `--no-props` | Shows the walls alone, and imports nothing |
| `--no-monsters`, `--no-items` | Shows every level without its monsters, without its items |
| `--no-gear` | Shows the monsters without what they wear and hold, their bodies as the models have them |
| `--unnoticed` | Has the creatures go about as if nobody were there |
| `--doors <0-1>` | Shows every level with its doors that far open: 0 for shut, 1 for open |
| `--props-on` | Shows every level with the props that can be turned on turned on as it is shown: chests open, levers go down, crates break |
| `--no-water` | Shows every level without its water |
| `--no-player-light` | Shows every level without the light the player carries |
| `--launch <effect>` | Launches an [effect](effects.md) from the camera as the level is shown: `fire`, `bolt`, `shadow`, `orb` or `swirl`, or the game's number of a kind. Not with `--no-props`: an effect needs [the import](README.md#the-import) |
| `--emit <kind>` | Makes a [particle emitter](effects.md) of a kind of the effect table ahead of the camera as the level is shown. Not with `--no-props` |
| `--no-fog` | Shows every level without its fog, on the viewer's own background |
| `--no-sky` | Shows a level under the sky without its sky |
| `--hour <0-24>` | The hour that a level under the sky colours its fog by, and that its sky goes by. Noon without it |
| `--weather <0-3>` | The weather of the Steam release's [sky](README.md#the-sky), from fair to overcast. Fair without it |
| `--seconds <s>` | With `--shot`: how long the level has run, for its water, the animations and the scrolling textures of its props, the clouds over it, an effect of `--launch` and, with `--doors`, a door that rotates without end. 3,600 at most |

`--shot`, `--size`, `--device`, `--devices`, `--validate` and `--frames` work as for a model.

| Input | Does |
|---|---|
| The keys where W, A, S and D are on a QWERTY keyboard | Forwards, left, backwards, right, whatever the keyboard's layout |
| Those of Q and E | Down, up |
| Shift | Four times as fast |
| Wheel | Faster, slower |
| Drag with the left button, the arrows | Looks around |
| N, P | Moves the camera to the next waypoint, the one before |
| Page Up, Page Down | The level before, the level after, past those that cannot be shown |
| R | Back to where the level was entered |
| L | The walls with their light, without it, the light alone. Without it the props are lit by one distant light of the viewer's own |
| M | Offsets the lightmap to where it was computed, and back |
| O | The props, shown and hidden |
| X | The monsters, shown and hidden |
| J | What the monsters wear and hold, with the texture swaps on their bodies, shown and hidden |
| I | The items, shown and hidden |
| F | Opens the level's doors, or shuts them |
| 0 | The creatures no longer notice the camera, and notice it again |
| U, Enter | Uses the nearest prop that the camera looks at from within 640 level units, which turns it on or off, or speaks to an NPC that is nearer |
| K | Turns on every prop that can be, or turns them all off once they are all on |
| H | The water, hidden and shown |
| T | The light the player carries, off and on |
| 1, 2, 3, 4, 5 | Launches an [effect](effects.md) from the camera: a fire missile, a bolt, a shadow missile, an orb, a swirl |
| G | The fog, off and on |
| Y | The sky of a level under it, hidden and shown |
| Home, End | The weather before, the weather after, of the Steam release |
| Escape | Leaves |

The window's title has the level's name, the number of faces drawn, what is shown of the
light when that is not the game's, how many of the props were visible in the last frame, how
many of those that can be are turned on, the number of monsters and of items and whether they
are hidden, how many monsters have noticed the camera or that none does, whether the monsters
are without their gear, the number of doors and whether they are open, whether the level has
water, whether the player's light or the fog is off, how many effects are alight and how many
particles there are, whether the level is under the sky and, with the Steam release, in which
weather, and the camera position, which `--at` takes.

What is not there yet:

- The gamma that the game sets on the display. Away from the player's light a level is as
  dark as its lightmaps make it.
- The lights of the objects that the game's events set circling.
- What is in a door's way: the viewer's doors go through anything.
- What a chest holds, what a trap does, and most of what events do: of the scene logic the
  viewer runs what [wakes creatures and moves switches and
  doors](../systems/scene-logic.md#what-the-code-here-does).
- The sprites that go with a prop. Its flame is drawn, as the [emitter](effects.md) it
  carries, and so are the leaves of a tree in a pot.
- What a monster does once it has reached somebody, what an NPC has to say, and creatures
  that notice each other.

Props the game makes without drawing them, or switched off, are not drawn, but for the
emitter of one that is switched off. An [event](../systems/effects/carried-emitters.md#an-event-changes-a-prop)
shows one of the first sort, and hides it again. A prop whose model the install has no file for is
skipped, and the viewer says how many: the Steam release has such props in its level
`BSP_BLANK`.

The monsters and the items that the viewer cannot make or draw are left out and counted the
same way.
