# How the game's camera sees

Read in the executable of the Collector's Edition (1.5C); addresses are its own. The Steam
release does the same with another number: [the two releases](#the-two-releases).

`odl::camera` follows this page; [the viewer](../viewer.md#the-camera) looks through it.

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
them take a tenth off the zoom, no lower than a tenth, or add one. What sets the flag has
not been read.

| Aspect ratio | Horizontal field of view | Vertical field of view |
|---|---|---|
| 4 to 3 | 77.3° | 61.9° |
| 5 to 4 | 77.3° | 65.2° |
| 16 to 10 | 77.3° | 53.1° |
| 16 to 9 | 77.3° | 48.5° |

## The two releases

The Steam release has the same arithmetic (`00476e40`) and a zoom of 1.3. Its loader
passes the kept copy (`00786474`), not a number of its own, so a zoom changed by the keys
(`004b4aa0`) stays over a load.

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
[later](../roadmap.md#phase-4-beyond-parity).

## Open points

- Where the camera is and where it looks while the party walks: how far behind and above, how
  it rotates, and what it does at a wall.
- What sets the flag for the keys that change the zoom.
