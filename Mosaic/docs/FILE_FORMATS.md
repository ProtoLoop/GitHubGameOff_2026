# Mosaic file formats

| Reference | Covers |
| --- | --- |
| [File formats](FILE_FORMATS.md) | Saved JSON and validation |
| [Rendering](RENDERING.md) | Versioned sampling, masks, and transforms |
| [Editor behavior](EDITOR_BEHAVIOR.md) | Tools, selection, resizing, and history |
| [Project I/O](PROJECT_IO.md) | Discovery, level selection, HTTP, and saves |

## Contents

- [Project layout](#project-layout)
- [Level JSON](#level-json)
- [Painted cells](#painted-cells)
- [Sequences](#sequences)
- [Sprites](#sprites)
- [Prop and actor types](#prop-and-actor-types)
- [Placements](#placements)
- [Editor settings](#editor-settings)
- [Assets and limits](#assets-and-limits)

## Project layout

```text
project-name/
  level.json
  assets/tiles/**/*.png
  assets/masks/*.png
  assets/props/**/*.png  # optional
```

Asset paths are relative to this project root. See [Project I/O](PROJECT_IO.md)
for discovery and level selection. The editor writes level JSON, never images.

## Level JSON

The container has `format: "mosaic"` and `version: 31`. Only version 31 is supported.
Older versions are rejected. There is no migration loader.

Saves use two-space indentation, with small objects containing only scalar values
written on one line using compact JSON when they fit within 120 columns.
Nonempty arrays and larger or nested objects use multiple lines.

The editor and runtime share painted-cell occupancy and deterministic rendering
rules. No terrain or mask placements are serialized. The
[selection and sampling algorithms](RENDERING.md) are part of the versioned
format contract.

| Field | Meaning |
| --- | --- |
| `gridSize` | Power of two from 2 to 512 painted cells along each square map axis |
| `tileSheets` | Ordered project-root terrain-sheet paths starting with `/assets/tiles/` |
| `maskSheets` | Ordered project-root mask-sheet paths starting with `/assets/masks/` |
| `maskMode` | `"random"` or an index into `maskSheets` |
| `layers` | Bottom-to-top objects with `sheet` and `cells` |
| `sequences` | Ordered named sprite sequences with `texPath`, `srcRect`, optional frame `size`, `pivot`, `tint`, and `collisionRects` |
| `sprites` | Named sprites with ordered sequence-name references, one per facing direction |
| `propTypes` | Named prop definitions with a `sprite` name reference and required positive `scale` |
| `actorTypes` | Named actor definitions with a runtime `class`, a `sprite` name reference, and required positive `scale` |
| `props` | Decorative placements referencing prop definitions through `type` |
| `actors` | Actor placements referencing actor definitions through `type` |
| `editor` | Editor settings described below |
| `extensions` | Optional opaque JSON preserved across loads and saves |

Mosaic retains `extensions` without interpreting or editing its contents. Objects,
arrays, strings, numbers, booleans, and explicit `null` are supported. When absent,
the key remains absent on save, including for new projects. History and save
snapshots share this immutable data, so edits, undo, redo, and autosave retain it.
Preservation applies to parsed JSON values, not whitespace or original formatting,
and numbers use JavaScript's numeric precision. Other unknown fields are not preserved.

Layer `sheet` indexes `tileSheets`. Catalog indices are zero-based. The zero-based
layer array index participates in mask selection.
Reordering or removing layers can change mask choices. Terrain sampling depends
only on world pixel coordinates and the texture dimensions.
`maskMode` belongs to runtime data because it determines mask-sheet selection.

### Minimal complete level

The referenced terrain and mask images must exist and meet the limits below.
This example has one base layer and no objects.

```json
{
  "format": "mosaic",
  "version": 31,
  "gridSize": 64,
  "tileSheets": ["/assets/tiles/grass.png"],
  "maskSheets": ["/assets/masks/alpha.png"],
  "maskMode": "random",
  "layers": [{ "sheet": 0, "cells": [] }],
  "sequences": [],
  "sprites": [],
  "propTypes": [],
  "actorTypes": [],
  "props": [],
  "actors": [],
  "editor": {
    "activeLayer": 0,
    "view": { "zoom": 1, "scrollLeft": 0, "scrollTop": 0, "showGrid": true }
  }
}
```

## Painted cells

An overlay layer records only painted cells:

```json
{
  "sheet": 1,
  "cells": [66, 131]
}
```

`cell = y * gridSize + x` identifies a position in the square grid, from 0
through `gridSize * gridSize - 1`. Presence means painted. Omitted cells are unpainted. A cell may appear
only once. Entries must be integer indices. The writer orders them numerically,
but input order is irrelevant.

The first layer is an implicitly full, opaque, unmasked base. Its `cells`
array must be empty. All other layers use their recorded occupancy to select
junction masks. Unpainted cells still supply material wherever a nearby mask
reveals it. Occupancy does not clip rendering at cell boundaries.

## Sequences

`sequences` is a required array and may be empty. Each sequence describes frames
within one texture.

| Field | Required / default | Meaning |
| --- | --- | --- |
| `name` | Generated from filename if omitted | Unique sequence name |
| `texPath` | Required | Project-root image path under `/assets/` |
| `srcRect` | Full texture | Texture region containing frames |
| `size` | One frame covering `srcRect` | Frame width and height in pixels |
| `pivot` | Each omitted component is `0.5` | Pivot in normalized frame coordinates |
| `tint` | White: all components `1` | RGBA multipliers |
| `collisionRects` | `[]` | Rectangles normalized to one frame |

Each sequence entry requires `texPath`, a project-root image path under
`/assets/`. Existing levels load only referenced sequence textures. Automatic discovery
is limited to `/assets/props/` when creating a new level without a JSON file. `pivot.x` and `pivot.y` accept any finite number, including negative values and values above 1,
measured from one frame's upper-left `(0, 0)` to its lower-right `(1, 1)`. Values outside
that range place the pivot outside the frame. Each
omitted pivot component defaults to `0.5`. Explicit `null` values are invalid. Saves
write `name`, `texPath`, `srcRect`, `pivot`, `tint`, and `collisionRects` explicitly. An omitted `pivot`
uses both default components. Newly discovered prop images use the same defaults.

### Source rectangle

`srcRect` is optional. An empty object `{}` selects the full texture. A rectangle
object selects a sprite with required integer `x`, `y`, `w`,
and `h` in texture pixels, measured from the texture's upper-left corner with
X rightward and Y downward. Coordinates must be nonnegative, dimensions positive,
and the rectangle must fit entirely within the decoded texture. For example,
`{"x": 32, "y": 64, "w": 128, "h": 96}` selects a 128×96 sprite.
Omission also selects the full texture. Internally this resolves to
`{ "x": 0, "y": 0, "w": textureWidth, "h": textureHeight }`.
Explicit `null`, all arrays, nonempty objects missing any required rectangle
component, and fractional components are invalid.
Newly discovered assets also use the full texture. Saves write `{}` whenever the
rectangle covers the entire texture, including when loaded from an explicit
full-texture object. Cropped rectangles save as objects. The source rectangle
selects the region containing the sequence's frames. Drawing, palette and placement
previews, picking, selection outlines, and viewport culling all use frame zero
of the sprite's first sequence.
The source offset selects pixels without shifting the sprite's world pivot.

### Names

`name` identifies a sequence independently of its texture. Names are case-sensitive,
unique within the catalog, nonblank, and at most 63 UTF-8 bytes. ASCII control
characters are rejected. An omitted name is generated from the texture filename
without its final extension, then written explicitly on save. Duplicate generated
names or overlong names fail loading and require explicit names in JSON. Saved
names are retained independently of path changes. Multiple named sequences may
share a texture, including identical source rectangles.

### Frame size

`size: { w, h }` optionally gives positive integer frame dimensions, each no larger
than the resolved source rectangle. Omission means one frame covering that entire
rectangle, not the entire texture unless the rectangle selects it. Saves preserve
omission, and preserve explicit dimensions even when they cover the full rectangle.
Empty objects, partial objects, arrays, and explicit `null` are invalid.
Frames advance left to right, then top to bottom. The frame count is
`floor(srcRect.w / size.w) * floor(srcRect.h / size.h)` and incomplete edge rows or
columns are ignored. Frame zero starts at `(srcRect.x, srcRect.y)`.
Mosaic does not animate sequences. Pivots, collision rectangles, scaled bounds,
and picking are relative to one frame. Without `size`, existing static props keep
their source-rectangle geometry.

### Tint

`tint: { r, g, b, a }` multiplies the source RGB and alpha channels in all sprite
previews. Every component must be a finite, non-negative number, with no upper limit.
Values above 1 amplify channels. Preview pixels saturate at 255, while saves
preserve the original tint multipliers. Omission defaults
all four components to 1. Explicit tint objects require all four components.
Arrays, `null`, and incomplete objects are invalid. Saves write tint explicitly.
Selection and collision overlay colors are unaffected.

### Collision rectangles

`collisionRects` is an optional array of collision rectangles. Omission means `[]`, or
no collision. Each rectangle requires finite `x`, `y`, `w`, and `h`, with positive
`w` and `h`. Coordinates are normalized relative to one frame before
scale and rotation: `(0, 0)` is its upper-left corner and `(1, 1)` its lower-right,
with X increasing rightward and Y downward. X and width use the resolved frame width,
Y and height use the resolved frame height. Rectangles may overlap
or extend outside `[0, 1]`. For example, `{"x": 0.35, "y": 0.75, "w": 0.3, "h": 0.2}`.
All instances share their asset's immutable collision rectangles. Convert to frame pixels,
then apply the same pivot, scale, rotation, and position as the image. These are
local rectangles, not world-axis-aligned rectangles. Collision rectangles do not affect picking,
placement limits, or resizing.

## Sprites

`sprites` is a required array and may be empty.

| Field | Required / default | Meaning |
| --- | --- | --- |
| `name` | Required | Unique sprite name |
| `sequences` | Required, nonempty | Sequence names in facing-direction order |

Names follow the sequence-name rules, but sprite names are required and unique
within their own catalog. A sprite may have the same name as a sequence. Each
sequence reference identifies a facing direction, in the saved array order.
Sequences may be shared between sprites. Mosaic displays frame zero of the first
sequence, including its geometry, tint, pivot, and collision rectangles.
Rotation transforms that image and does not select another facing direction.
There is no animation playback or sprite-level metadata inheritance yet.

### Object example

This fragment shows the references from sequences to placements:

```json
{
  "sequences": [
    { "name": "tree", "texPath": "/assets/props/tree.png", "srcRect": {}, "collisionRects": [] },
    { "name": "headstone", "texPath": "/assets/props/headstone.png", "srcRect": {}, "collisionRects": [] }
  ],
  "sprites": [
    { "name": "tree", "sequences": ["tree"] },
    { "name": "headstone", "sequences": ["headstone"] }
  ],
  "propTypes": [{ "name": "tree", "sprite": "tree", "scale": 1 }],
  "actorTypes": [{ "name": "headstone", "class": "Tombstone", "sprite": "headstone", "scale": 0.25 }],
  "props": [{ "type": "tree", "pos": { "x": 1.5, "y": 2.25 }, "rot": 45 }],
  "actors": [{ "type": "headstone", "pos": { "x": -2, "y": 1 }, "rot": 0 }]
}
```

## Prop and actor types

`propTypes` and `actorTypes` are required arrays and may be empty. They determine
the two palettes. Definitions may share a sprite while using different scales.

| Field | Required / default | Meaning |
| --- | --- | --- |
| `name` | Required | Unique name within the type catalog |
| `sprite` | Required | Name in the shared sprite catalog |
| `scale` | Required, no default | Finite number greater than zero |
| `class` | Required for actors | Runtime implementation name |

Mosaic stores actor `class` without interpreting it or checking a built-in list.
Spawning policies, brains, and multi-sprite actor bindings are outside the editor contract.

Definition names are unique within each catalog and follow the sprite-name rules.
Actor `class` follows the same nonblank, 63 UTF-8 byte, no-control-character rules.
Several definitions may use the same runtime class. `sprite` must resolve to the
shared sprite catalog. Names need not match sprite names. Palette thumbnails and
placement previews use frame zero of the referenced sprite's first sequence.
Neither palette lists sprites automatically. New-level discovery adds sequence
and sprite resources only. Existing levels preserve their saved catalogs.
Definitions are maintained in JSON and reloaded.

## Placements

| Field | Required / default | Meaning |
| --- | --- | --- |
| `type` | Required | Name in `propTypes` or `actorTypes` |
| `pos` | Required | Pivot position in centered cell coordinates |
| `rot` | Required | Clockwise degrees, 0 inclusive to 360 exclusive |
| `scale` | Inherits type scale | Positive absolute override, not a multiplier |

Both placement arrays are required, even when empty. Each `props` entry references
a prop definition with `type: "name"`. Each `actors` entry references an actor
definition with `type: "name"`. Both carry `pos` and `rot` as described below, and may carry an optional `scale`.
Missing or malformed references and duplicate definition names fail loading before
installation. A sprite name alone is not a valid placement reference.

Reordering the top-level definition,
sequence or sprite catalog does not change references. Reordering a sprite's
sequence list changes its direction order and which sequence Mosaic displays.

`pos.x` and `pos.y` are required finite fractional
cell coordinates for the image pivot, between `-gridSize / 2` and `+gridSize / 2`
inclusive. The origin is at the map center, with X increasing rightward and Y
increasing upward. `(0, 0)` is the corner shared by the four central cells.
Placement coordinates are rounded to the nearest 0.001 cells during placement,
movement, loading, and saving. Placement coordinates use at most three decimal
places without padded trailing zeros. Scale overrides retain their numeric precision.
Instance `scale`, when present, is a finite number greater than zero. It is an
absolute replacement for the displayed type scale, not a multiplier of it.
Omission inherits the referenced type's scale, matching Mosaic's placement preview. Loading and saving preserve omission, including when an
explicit override equals the type default. Newly placed objects inherit.
Drawing, picking, culling, selection bounds, and collision overlays all use this
same effective scale. Placement previews use type defaults. Palette thumbnails fit the frame to the swatch.

`rot` is a finite clockwise angle in degrees, at least 0 and less than 360.

See [placement transforms and drawing](RENDERING.md#placement-transforms-and-drawing)
for pixel conversion, rotation, compositing, and clipping.

Asset dimensions come from the images. Sequences sharing a texture share its
decoded image and URL. See [limits](#assets-and-limits) for dimensions and counts.
Missing images, incorrect asset kinds, invalid rectangles or transforms, and
invalid catalog references fail loading before installation.

The C++ loader parses `propTypes` and `actorTypes`. Prop placements reference
`propTypes` through their `type` field, and the game resolves these definitions
to create props. The runtime also parses actor placements and instantiates supported
classes. Both use the type scale unless an absolute instance override is present.
The paths are rooted at the project directory, which is the game's root.

## Editor settings

| Field under `editor` | Meaning |
| --- | --- |
| `activeLayer` | Zero-based index of the selected layer |
| `view` | `zoom`, `scrollLeft`, `scrollTop`, `showGrid` |

Runtime consumers can ignore `editor`. Layer IDs are session-only and are not saved.
See [Editor behavior](EDITOR_BEHAVIOR.md) for editing, resizing, and history.

## Assets and limits

Terrain and mask catalog entries, and sequences' `texPath` fields, require one
leading `/`: `/assets/tiles/ground/grass.png`, `/assets/props/graveyard/headstone.png`,
and `/assets/masks/alpha.png`. These paths are rooted at the project directory,
which is the game's root, not at Mosaic's web-server root. For example, Mosaic
loads `/assets/props/tree.png` in project2 through
`/project/assets/props/tree.png`.

Mosaic removes the leading slash when matching serialized paths to loaded
assets. In-memory asset IDs remain project-relative, and HTTP discovery still
runs within the opened project folder. Paths contain actual filenames, not URL
escapes. Every path must start with its asset kind's root. Tile and prop paths may include subfolders, while mask paths must be flat.
After the required leading slash, empty path segments, `.` and `..` segments,
backslashes, and control characters are invalid. Paths are limited to 1024
characters excluding that leading slash. Literal percent signs are
allowed and encoded when requesting URLs. Labels use paths relative to the asset
root, so identical filenames in different subfolders remain distinguishable. Image
bytes remain in separate files. Renaming a referenced image requires updating its
catalog path.

These tables collect Mosaic's saved-document limits. They exclude the C++ game's
capacities. Counts apply per level unless stated otherwise. Ranges include both endpoints unless explicitly
excluded. “No explicit cap” means Mosaic does not impose a separate limit, not
that browser memory, numeric precision, or filesystem constraints are unlimited.

### Map and catalog limits

| Item | Limit |
| --- | --- |
| Supported format | `format: "mosaic"`, version 31 only |
| Map dimensions | Square, 2–512 cells per side, powers of two only |
| Cell dimensions | Fixed at 64×64 world pixels |
| Layers | 1–256, including the base |
| Terrain textures (`tileSheets`) | 1–256 |
| Mask sheets (`maskSheets`) | 1–64 |
| Named sequences | 0–256 |
| Sprites | 0–256 |
| Sequence references per sprite | 1–256 |
| Prop type definitions | 0–256 |
| Actor type definitions | 0–256 |
| Placed props and actors | 0–10,000 combined |
| Painted cells per overlay | 0–`gridSize²`, with no duplicate indices |
| Painted-cell indices | Integers from 0 through `gridSize² - 1` |
| Base layer's serialized cells | Empty array only, representing a fully painted base |
| Layer `sheet`, selected `activeLayer`, and fixed `maskMode` | Integer indices within the corresponding catalog or layer array. `maskMode` also accepts `"random"` |

### Image and sequence limits

| Item | Limit |
| --- | --- |
| Discovered image formats | PNG, JPEG (`.jpg` or `.jpeg`), and WebP, case-insensitive extensions |
| Terrain texture dimensions | Square, 64–4096 pixels per side in multiples of 64. All terrain textures must have the same dimensions |
| Mask sheet dimensions | Exactly 256×256 pixels, a 4×4 atlas of 64×64 masks |
| Sprite texture dimensions | 1–4096 pixels per axis. Rectangular textures are allowed |
| Source rectangle `x`, `y` | Nonnegative integers within the texture |
| Source rectangle `w`, `h` | Positive integers. The complete rectangle must fit inside the texture |
| Frame `size.w`, `size.h` | Positive integers no larger than the corresponding source-rectangle dimension |
| Frames per sequence | Derived as `floor(srcRect.w / size.w) * floor(srcRect.h / size.h)`, with no separate count cap. Incomplete edge frames are ignored |
| Sequence pivot components | Any finite numbers, including values outside 0–1 |
| Tint components `r`, `g`, `b`, `a` | Finite, nonnegative numbers, with no upper cap beyond finiteness |
| Collision rectangles per sequence | No explicit count cap |
| Collision rectangle `x`, `y` | Any finite numbers. Coordinates may extend outside the frame |
| Collision rectangle `w`, `h` | Finite, strictly positive numbers. Dimensions may extend outside the frame |

### Names, paths, and placement limits

| Item | Limit |
| --- | --- |
| Sequence, sprite, prop type, and actor type names | Nonblank, at most 63 UTF-8 bytes, no ASCII control characters. Case-sensitive and unique within each respective catalog |
| Actor `class` | Nonblank, at most 63 UTF-8 bytes, no ASCII control characters. No built-in class allowlist in Mosaic |
| Asset paths | At most 1,024 JavaScript string code units excluding the required leading `/` |
| Asset labels | Nonempty, at most 1,024 JavaScript string code units |
| Asset path components | No empty components, `.` or `..`, backslashes, or ASCII control characters |
| Asset roots and nesting | Terrain under `/assets/tiles/`, masks directly under `/assets/masks/`, sequence textures anywhere under `/assets/`. Automatic sequence discovery is recursive under `/assets/props/` only for new levels without JSON |
| Placement `pos.x`, `pos.y` | Finite cell coordinates from `-gridSize / 2` to `+gridSize / 2`. Only the pivot must lie inside the map |
| Placement coordinate precision | Rounded to 0.001 cells on loading, placement, movement, and saving |
| Placement `rot` | Finite clockwise degrees, 0 inclusive to 360 exclusive |
| Type scale and optional instance scale | Finite and strictly positive, with no upper cap beyond finiteness |
| `extensions` | No separate size or nesting cap. Parsed JSON values use JavaScript numeric precision |

### Saved editor settings

| Item | Limit |
| --- | --- |
| Saved view zoom | `1 / 16`–`4` (6.25%–400%) |
| Saved `scrollLeft`, `scrollTop` | Finite numbers from 0 to 16,384 |
| Saved `showGrid` | Boolean only |

Validation: [document.ts](../src/document.ts), [project-file.ts](../src/project-file.ts),
and [grid.ts](../src/grid.ts). Limits apply to Mosaic, not the C++ game.
