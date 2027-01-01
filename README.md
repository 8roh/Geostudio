<img src="logo.png" width="110" align="left">

# Geostudio

The Geometry Dash editor with a drawing studio in it. Built on [BetterEdit](https://github.com/HJfod/BetterEdit) by HJfod and [Tinker](https://github.com/Alphalaneous/Tinker) by Alphalaneous, for **GD 2.2091** on Windows.

<br clear="left">

![The Studio](docs/studio.png)

## The Studio

Press **Ctrl+Shift+P** in the editor, or the pink button in its upper left corner. Draw something, press *Place in level*, and it is made of objects.

- **Pictures**: PNG, JPG, WebP, GIF, BMP or JPEG XL from a file, or Ctrl+V from the clipboard
- **Vectors**: SVG files, rectangles, ellipses, stars, polygons, lines, a pen with curves, and text in every font of your computer. They stay sharp at any size and can be changed later
- **Painting**: brush and eraser with size, hardness, opacity and mirror, bucket, gradients, magic eraser for backgrounds, eyedropper
- **Layers** of pixels or shapes with opacity, glow, lock and merging. Drag them to change their order, double click to rename
- **Snapping** to the edges and the middle of the canvas, with guides and the size next to the mouse
- **Adjusting**: brightness, contrast, saturation, hue, blur, posterize, invert, black and white
- **Turn into shapes**: traces a picture into smooth shapes with sharp edges at any size (pixels usually need fewer objects)
- **Placing**: the number of objects is always in view while you draw, in one color channel per opacity instead of hundreds, in a new group, all undone with one Ctrl+Z
- The level stays visible behind the canvas, and the drawing is at exactly the place where its objects go
- Undo for 60 steps, drawings can be saved as `.geostudio` files, and the last one is always kept

| Key | |
| --- | --- |
| V B E G D W I U O S L P T H | Move, brush, eraser, bucket, gradient, magic eraser, eyedropper, rectangle, ellipse, star, line, pen, text, hand |
| Wheel, Space or middle mouse button | Zoom, look around |
| Right click | Take the color below the mouse |
| [ and ] | Smaller and bigger brush |
| X | Swap the two colors |
| Ctrl+Z, Ctrl+Y | Undo, redo |
| Ctrl+S, Ctrl+O, Ctrl+V | Save, open, paste a picture |
| Ctrl+J, Delete, arrows | Duplicate, delete, move by a pixel (Shift: 10) |
| Ctrl+0 | Show all of the canvas |
| Ctrl+Enter | Place in level |
| Ctrl while moving | Do not snap |
| F1 | All keys |

## The clean editor

![The clean editor](docs/editor.png)

The buttons of the editor are in groups, with names, clear icons and the colors of your theme. They stay where you know them from. Turn off *Clean editor* in the settings to get the look of the game back, without a restart.

- **Settings** (Ctrl+,): everything in one place, with a search. Six themes (Plum, Midnight, Forest, Graphite, Black and Light) with any color you like
- **Search** (Ctrl+K): type what you want to do. Finds buttons, tools, settings and your structures

## Structures

- **Ctrl+C, Ctrl+V**: copies, and pastes at the mouse. **Ctrl+X** cuts
- **Stamp** (Ctrl+B): what you copied follows the mouse, and every click places it. Q and E turn it, F and G flip it, Shift places it between the blocks
- **Structures** (Ctrl+Shift+V): save parts of your level with a picture of them, and use them in all of your levels. They are text files in the save folder of the mod, so they can be given to others
- **Repeat**: many copies at once, each one further, turned or bigger. Good for stairs, circles and spirals

All keys can be changed in the settings.

## Also in it

- **Gap Tools** from 8ro's Editor Utils: measures the gap between objects, says from which TPS on it is possible, and builds the tightest one
- **From BetterEdit**: View tab, color selection, group summary, trigger indicators, mixed values, auto save, quick save, backups, over 40 keybinds and more
- **From Tinker**: over 60 modules, such as smooth scrolling and zooming to the cursor, canvas rotation, live colors, gizmos, reference images, grid controls, the redesigned edit tab, and many fixes of the editor

Every part can be turned off in the settings. Where both mods did the same thing, only the better one is in here.

## Installing

Take `8ro.geostudio.geode` from the [releases](https://github.com/8roh/geostudio/releases) and install it with [Geode](https://geode-sdk.org) 6.2.1 or newer. It needs these mods, Geode can install all of them: Node IDs, Good Grid, Alpha's Geode Utils, Alpha's UI Pack, Editor Tab API, Level Storage API, Editor Touch API, Image Plus and Level ID API.

It replaces BetterEdit, Tinker and 8ro's Editor Utils, so turn those off.

## Building

With the Geode SDK 6.2.1, Ninja and clang-cl:

```
geode build --ninja
```

The parts that don't need the game have their own tests:

```
clang++ -std=c++23 -O2 tests/core.cpp -o core && ./core
clang++ -std=c++23 -O2 tests/gaps.cpp -o gaps && ./gaps
clang++ -std=c++23 -O2 tests/structures.cpp -o structures && ./structures
```

`-DGEOSTUDIO_SELFTEST=ON` builds a version that tests itself in the game (`--geode:8ro.geostudio.test=studio`).

## License

[GPL-3.0](LICENSE), like Tinker. The parts from BetterEdit are under the [LGPL-3.0](licenses/BetterEdit-LGPL-3.0.txt), and the font is drawn from [Inter](https://github.com/rsms/inter), under the [OFL](licenses/Inter-OFL-1.1.txt). Thank you to HJfod, Alphalaneous and everyone who worked on the two. They did most of what is in here, but have nothing to do with this version: please report its bugs [here](https://github.com/8roh/geostudio/issues).
