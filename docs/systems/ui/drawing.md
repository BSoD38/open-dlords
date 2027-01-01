# Drawing the UI

How the art, the text and the fonts of the interface get on the screen, in the games and in this engine.

Part of [the UI](README.md), which lists the other pages on the subject.

## Which pixels show nothing

Both versions have the same three ways, and the same key:

| Way | Collector's Edition | Steam version |
|---|---|---|
| Nothing is transparent | Bitmaps loaded by `004024e0`, at 53 places | Kind 0, read by `004045f0` |
| The pixels of pure green are: red 0, green 255, blue 0 | Bitmaps loaded by `004027e0`, at 85 places, 82 of which name the green | Kind 1, read by `00404760` |
| Each pixel by its fourth byte | | Kind 2, read by `00404940`, of bitmaps of 32 bits |

The Collector's Edition keeps a bitmap in the 16 bits of its screen, where 0 is a pixel that
shows nothing: a pixel that is not of the key and would be 0 becomes 1. Both of its loaders
brighten the colours by the brightness setting, as [the palettes of the
fonts](../../formats/fonts.md#palettes) are. Steam's three loaders leave the colours as they are.

## How large it is on the screen

- **The Collector's Edition draws a texel for a pixel**, whatever the size of the screen
  (1.5C `0048bca0`, which copies every pixel that is not 0). Its interface is smaller on a
  larger screen. A piece is placed from an edge of the screen: the page of a conversation
  has its right and lower edges 8 pixels inside those of the screen (1.5C `0043de40`), and
  the status bar of a player starts at the left edge (1.5C `00438ba0`).
- **Steam's interface grows with the screen.** It is laid out on a screen of 1,280 × 1,024,
  which covers an area of the real screen that is as high as the screen and never wider
  than 4:3: its width is the smaller of the screen's width and four thirds of its height.
  The routine that draws a rectangle of a texture (steam `00477930`) is given the middle of
  the rectangle. It multiplies the height and the vertical position by the height of the
  screen over 1024, the width and the horizontal position by the width of the area over
  1280 (steam `00461030`, `00460ef0`), and rounds each to the nearest pixel. One global
  (steam `007ec410`) places the area at the left of a wider screen, −1, in its middle, 0, or
  at its right, 1. The text is [placed the same
  way](../../formats/fonts.md#how-the-game-loads-and-draws-them).
- **So Steam's art is its own shape only on a screen of 5:4.** On a screen of 4:3 or wider,
  everything is a fifteenth wider than its bitmap: at 1,920 × 1,080 a texel is 1.125 pixels
  wide and 1.055 high.

## How Steam blends and filters

A rectangle of a texture (steam `00414a40`, with the states of `00413fc0` and `00411250`)
and the glyphs of a text (steam `004156f0`) are drawn alike:

- the alpha of the texture blends it over what is drawn: the source times its alpha, the
  target times one minus that alpha. Pixels of an alpha of 0 are not drawn at all;
- the colour of the texture is multiplied by the colour of the vertices, which is white for
  a rectangle and the colour of the text for a glyph;
- a rectangle is filtered linearly. A text is, unless [its font is not filtered and it is
  drawn at its own size](../../formats/fonts.md#how-the-game-loads-and-draws-them);
- the depth is neither tested nor written.

## Drawing in this engine

`odl::ui` has what needs no graphics device, and `odl::render::SpriteRenderer` draws it.

- `ui::read_art` reads a bitmap of the interface in one of the three ways above, as
  `ui::Transparency` names them. It gives a texture whose colours are multiplied by their
  alpha, so that a pixel that shows nothing is black and leaves no green at a filtered edge.
  `ui::premultiply_to_add` makes a texture that adds its light to what is under it.
- `ui::Sprite` is a rectangle of a texture, in texels, over a rectangle of the screen, in
  pixels from its top left corner, sampled at the nearest texel or filtered. Its colour
  multiplies each texel, and the alpha of that colour lets what is under it through.
- `SpriteRenderer::draw` draws a list of sprites in its order, after the scene and whatever
  its depth, each blended over what is there. A sprite never takes in the texels beside its
  rectangle, even filtered, since Steam's textures hold several widgets side by side.
- Every texture has its mip levels, and a sprite of `Filter::Trilinear` blends them. That
  is for a sprite that is drawn smaller than its texture, which would flicker as it moves
  otherwise. Such a sprite does take in the texels beside its rectangle, so it is to be a
  whole texture.
- `SpriteRenderer::set_texture` with the number of a texture that is there puts the new
  image in its place, between two frames.
- `ui::pack` (`engine/ui/atlas.h`) puts images side by side in one, each in a cell of a
  grid, and says where each is. A `ui::Region` is such a rectangle of a texture. `Ui` keeps
  the icons of the items so: one texture for all of them, and a region for each icon
  number.

## Text

A line of text is one sprite for each glyph, all of the texture of its font
(`engine/ui/text.h`):

- `ui::font_of` makes a `ui::Font` of either [kind of font](../../formats/fonts.md). For a
  bitmap font the texture is `BitmapFont::sheet` without the outline, which the game leaves
  out of nearly all its text. The sheet is in the colours of the drawn row of a palette;
  `FontPalette::replace_drawn` puts there the colours that the import has for a font. For an atlas font it is the atlas, its colours multiplied by
  their alpha with `ui::premultiply`. The spacing, the width of a space and the filtering of
  an atlas font are given by the caller: they are in Steam's program and not in the file,
  and the import has them in [`fonts.odl`](../../formats/fonts.md#what-the-programs-give-the-fonts),
  with the slot and the palette of each bitmap font, and the colours that the program
  gives one of them.
- `ui::add_text` adds the sprites of a line, from where the pen starts. The pen is at the
  top of the glyphs of a bitmap font, and each glyph of an atlas font is as far above it as
  its ascent. The pen moves as in the game, and so does `ui::width_of`, which measures a
  line. `ui::count_fitting` tells how many bytes of a text hold the characters that fit in
  a width.
- A scale multiplies the glyphs and the moves of the pen, by one number across and another
  down. The glyphs are filtered when either is not a whole number, or when the font is one
  that Steam filters.
- The sprites have the colour of the text. It shows in a bitmap font of the mask kind and
  in an atlas font; the glyphs of an indexed font have the colours of their palette, so
  their text is white.
- A text is UTF-8, as the texts of a player are. A character up to U+00FF has the glyph of
  that character code of the game: the game's texts are in Windows-1252, and [no font has
  a glyph](../../formats/fonts.md#bitmap-fonts) where that differs from Unicode. A text with
  a character that the font has no glyph for is drawn in [the fallback
  font](#the-fallback-font), all of it. In a font without one, a character past U+00FF has
  the glyph of `?`, and so has a byte that starts no character.

## The fallback font

A font of the game has no glyph for a character past U+00FF, nor for
[many of those up to it](../../formats/fonts.md#bitmap-fonts). `ui::add_fallback`
(`engine/ui/fallback_font.h`) gives a `ui::Font` the glyphs of Alegreya for every character
that Alegreya has, 1,250 of them: Latin for all of Europe, Vietnamese, Greek and Cyrillic.

- **A text is in one font.** `ui::add_text` draws a text in the font of the game when that
  font has a glyph for each of its characters, and all of it in the fallback font when not:
  a name is never half in one and half in the other. `Font::lacking` has the character
  codes up to U+00FF that the font of the game shows nothing for and Alegreya has, and ÿ
  with them, in whose place the fonts of the game have a second ß. A character that
  neither font has, such as a Chinese one, is the `?` of the fallback font.
  `ui::count_fitting` measures the characters that fit a width in the font that draws them.
- **The glyphs are made to the measure of the font of the game**, which is taken from its
  glyphs: how tall its H is and which row it stands on, how far right of the pen its H
  starts, how far apart its letters are over the whole alphabet, how far the pen moves for
  a space, and the colour of its letters. They are the glyphs of Alegreya SC when the h of
  the font is no taller than its x, as in a font of small capitals, and of Alegreya Bold
  when it is. A font without H, h and x gets no fallback.
- **They look as the glyphs of the font do.** In a bitmap font a pixel shows in full or not
  at all, and so it does in the fallback glyphs of one. Where the letters of the font have
  an edge of dark pixels, as those of the status bar have, the fallback glyphs have one of
  the same colour. Those of an atlas font have soft edges, and colours multiplied by their
  alpha as the atlas has.
- **They are a texture, made once.** The glyphs are drawn at the size of the font into a
  texture 512 wide when the font is loaded, at the start of the game program, and are
  scaled with their part as the glyphs of the game are. For the font of the status bar it
  is 362 rows high, and for that of the player frame 592.
- The two font files are built into the program. They are not in the repository: CMake
  fetches them, and with them stb_truetype, which makes pixels of their outlines
  ([notices](../../../THIRD_PARTY_NOTICES.md#alegreya)).

The game program gives a fallback to the font of the name on the status bar and to the font
of the name on the player frame. The font of the level draws digits and has none.
