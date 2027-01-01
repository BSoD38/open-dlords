# The camera

How the camera of the game sees the world, and how it follows the player. `odl::camera` implements this page, for
[the viewer](../viewer/README.md#the-camera) and [the game](../playing.md).

**Source:** the code of the Collector's Edition (1.5C), which the addresses belong to. Steam works the same way with [one
number changed](#the-two-releases).

`odl::camera` follows this page; [the viewer](../viewer/README.md#the-camera) and
[the game](../playing.md) look through it.

## The perspective

The game projects a point by its own arithmetic (`0040cb70`). A point that is `x` to the
right of the camera, `y` above it and `z` in front of it is projected to the screen at

```
centre x + x / z × s        centre y − y / z × s        s = max(width, height) / zoom
```

with the width and the height of the view in pixels. `s` is the focal length in pixels, the
distance of the screen from the camera. `00460ab0` computes it whenever the zoom is set: it
divides both dimensions by the zoom and keeps the larger.

So the horizontal field of view, the width of the view, is fixed by the zoom, whatever the
aspect ratio of the screen:

```
width of the view  = 2 × atan(zoom / 2)
height of the view = 2 × atan(zoom / 2 × height / width)
```

on a screen that is wider than high. On one that is higher than wide the two are swapped.

## The zoom

The zoom is 1.6. The loader sets it with every segment it loads (`0043a630`, by way of
`0040cbf0`), and so do the routines that set a camera of their own up, such as the one of
[the sky](sky-drawing.md#the-frame) (`0051b5c0`).

A copy of it is kept at `00604a58`. One routine alone writes there (`0049ca10`): it answers
keys that change settings of the view by steps, and while a flag is set (`006a3470`) two of
them take a tenth off the zoom, no lower than a tenth, or add one. No routine was found that
sets the flag, and the two keys' [commands](../formats/configuration.md#commands),
`+cam_zoomin` and `+cam_zoomout`, have no key unless the player binds one by hand. So the
zoom does not change in play.

| Aspect ratio | Horizontal field of view | Vertical field of view |
|---|---|---|
| 4 to 3 | 77.3° | 61.9° |
| 5 to 4 | 77.3° | 65.2° |
| 16 to 10 | 77.3° | 53.1° |
| 16 to 9 | 77.3° | 48.5° |

## Following the player

While the player walks the camera stays behind the player and over them (`0051c1c0`).
Lengths are in world units and angles in units of 1024 to the full turn. The Steam
release's was not compared.

It goes round a **focus**, 1580 over the player's feet, at the distance the player has set:
2432 at first, and from 1024 to 8192, by 256 for a press of Delete or End or a notch of the
wheel (`0049c910`). It is behind the player by the player's heading and over the focus by
its pitch. When the player looks up, the camera goes down by half of that angle only, so
that it does not end in the ground. It looks at the player, at 0.825 of its height.

Nothing of that happens at once. Each part closes in on where it is to be, and the difference
shrinks by a factor of e in this many seconds:

| Part | Seconds |
|---|---|
| The direction it stands in | 0.125 |
| How high it stands | 0.083 |
| The distance the player sets | 0.13 |
| The distance it has | 0.25; 0.07 on a lift |
| Its place | 0.07; 0.036 on a lift |
| How far up or down it looks | 0.04; 0.25 on the overworld's ground |

On its first frame, and when the player is more than 16,384 from where it was, it is where it
is to be at once.

The times are those of the option [camera smoothing](../formats/configuration.md#options) at
50, which the game ships with. With `s` = (100 − smoothing) / 50, the first two rows are
divided by (1 + `s`) / 2 from 50 up, and by `s`⁵ below 50: twice as long at 100, and next to
nothing at 0. Below 50 the last row is divided by 1 + 4 × (50 − smoothing) / 50 as well.

- **Something in the way.** The game goes along five lines from the focus to the camera's place,
  one to the middle and one to each corner of what it sees, 200 off. The lines go 200 past that
  place (`0050c4d0`). Walls, doors and props stop them, and the camera stays 200 in front of the
  nearest hit. The nearer it is than it is to be, the higher it and its focus go, by 768 at most,
  so that it looks over the player's shoulder and not into its back.
- **A ceiling** over the player lowers the focus: the way up to it is looked at from 512 over
  the feet.
- **The ground** of the overworld keeps it 256 above.
- **Water.** It and its focus stay 200 from the surface: under it once the whole player is, and
  over it until then.
- **Swinging.** The mouse with Control held turns it round the player. Once Control is let
  go it swings back, by a tenth a frame. While it swings it is farther away, by 1024 at
  most.

## The two releases

The Steam release has the same arithmetic (`00476e40`) and a zoom of 1.3. Its loader
passes the kept copy (`00786474`), not a number of its own. The routine of the view keys
(`004b4aa0`) changes that copy only in a mode that is never set, so the zoom stays 1.3.

| Aspect ratio | Horizontal field of view | Vertical field of view |
|---|---|---|
| 4 to 3 | 66.0° | 52.0° |
| 5 to 4 | 66.0° | 54.9° |
| 16 to 10 | 66.0° | 44.2° |
| 16 to 9 | 66.0° | 40.2° |

The Steam release takes the size of the desktop for its screen when it finds no
`config.dat`, as a line of its log says. On a wide screen it therefore shows less of the
world from top to bottom than on one of 4 to 3, and no more from side to side.

## What the code here does

`odl::camera::vertical_field_of_view` gives the vertical field of view for a zoom and the
aspect ratio of a frame, and `collectors_zoom` and `steam_zoom` are the two numbers.

Nothing here widens the field of view on a wide screen. A setting that keeps the vertical
field of view of a 4 to 3 screen and shows more at the sides is for
[later](../roadmap.md#phase-4-beyond-the-original).

`odl::camera::FollowCamera` follows a player character. What it does goes by the time, where
some of the game's goes by the frame, so it moves alike at any frame rate. It does not yet
know that a player is on a lift.

How far it is raised goes by the room that it would have without being raised, where the game goes
by the distance that it has. By that distance the camera jumps to and fro at a wall that it sees
over only once it is raised: it goes back over the wall, comes down as it does, and is cut off again.

### The two settings

Two of the fixes in [`settings.json`](../formats/configuration.md#what-the-code-here-does) make the
camera that of a present-day game. Each is off unless the player turns it on, goes for either
release, and works without the other.

- **`orbit_camera`.** The mouse turns the camera round a player who stands still, and the player
  keeps its heading. The camera stays where it was turned to, at the same distance. Once the
  player moves or jumps, it faces away from the camera at once, and from then on the mouse turns
  both. The keys to the side and back do what they always do from that heading. An attack, a
  raised guard, a cast and the key that uses things turn the player the same way, as each of
  them goes by its heading. One that cannot turn, as in a jump or while it staggers, turns when
  it can. With Control held the camera goes round a player who moves without turning it.
- **`stiff_camera`.** The direction the camera stands in, how high it stands, its place and how far
  up or down it looks are where they are to be at once. The distance that the player sets, the way
  back from an obstacle and the raise over it are eased as before. The game's own option of the
  smoothing does not go that far: at 0 the place is still eased.

## Open points

- The follow camera here has the times of a smoothing of 50, whatever the settings say.
