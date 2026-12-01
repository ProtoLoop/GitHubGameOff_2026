# Mosaic rendering

These rules are part of the **version-30 file format contract**. Editor and runtime
consumers must use the same terrain selection and sampling rules. Moving this
reference does not change the format or its version.

| Reference | Covers |
| --- | --- |
| [File formats](FILE_FORMATS.md) | Saved JSON and validation |
| [Rendering](RENDERING.md) | Versioned sampling, masks, and transforms |
| [Editor behavior](EDITOR_BEHAVIOR.md) | Tools, selection, resizing, and history |
| [Project I/O](PROJECT_IO.md) | Discovery, level selection, HTTP, and saves |

## Terrain dimensions and selection

Every terrain texture in `tileSheets` must have the same square pixel dimensions,
including textures not currently assigned to a layer. Dimensions must be from
64 through 4096 pixels per side, in multiples of 64. Each entire texture is one
seamless repeating tile. Dimensions are derived from the images, not serialized.
There is no terrain tile-size setting or procedural terrain selection.

A cell covers 64×64 world pixels. One source pixel covers one world pixel,
without rescaling. A 256×256 texture repeats every 4×4 cells. A 1024×1024 texture
repeats every 16×16 cells, covering 16 times the area per repeat.

Every layer repeats its texture from the map origin, including in unpainted
cells. Masks determine overlay visibility. Clip rendering to map bounds.
Opposite texture edges must be seamless. Terrain textures have no flips or rotations.

## Junction mask selection

Masks use a separate hash of coordinates and a seed. Arithmetic is 32-bit, with
an unsigned final result for remainder operations:

```js
function hash(x, y, seed) {
    let value = Math.imul(x ^ seed, 0x45d9f3b);
    value = Math.imul(value ^ y, 0x45d9f3b);
    value ^= value >>> 16;
    return value >>> 0;
}
```

`layerIndex` is the layer's zero-based position in `layers`.

There are `(gridSize + 1) × (gridSize + 1)` junctions. Junction `(jx, jy)` is surrounded by NW, NE, SW,
and SE painted cells, contributing bits 0, 1, 2, and 3 respectively. Cells outside
the map are unpainted. The resulting pattern is the row-major mask tile index.
Pattern 0 supplies zero coverage without sampling an image. Pattern 15 is opaque.

For a nonzero pattern:

```text
sheet = maskMode == "random" ? hash(jx, jy, 1201 + layerIndex) % maskSheets.length : maskMode
orientation = eligible[hash(jx, jy, hash(layerIndex, pattern, 7919)) % eligible.length]
```

Build `eligible` by filtering this ordered list to orientations that preserve
all four pattern bits:

| Clockwise rotation | Horizontal flip | Vertical flip |
| --- | --- | --- |
| 0° | false | false |
| 90° | false | false |
| 180° | false | false |
| 270° | false | false |
| 0° | true | false |
| 0° | false | true |
| 90° | false | true |
| 90° | true | false |

Orientations apply source-axis flips followed by clockwise rotation. To test
pattern preservation, use the inverse sampling transform below with `L = 1`
on each output corner. Its source corner must have the same occupancy bit.
Identity always qualifies. The ordering above is part of the format contract.

## Sampling and compositing

For an integer map pixel `(x, y)` and texture dimension `size`:

```text
sourceX = x % size
sourceY = y % size
```

Read RGB from the layer's texture at `(sourceX, sourceY)`. Source material alpha
is ignored. All layers share the same dimensions and source coordinates.

For rendering with one quad per cell, equivalent normalized coordinates are:

```text
cellsPerTexture = size / 64
cellWithinTexture = (worldCellCol % cellsPerTexture, worldCellRow % cellsPerTexture)
textureUV = (cellWithinTexture + localCellUV) / cellsPerTexture
```

`localCellUV` runs from 0 to 1 across each cell. Nearest sampling at pixel centers
matches the integer lookup. Texture boundaries align with cell boundaries because
dimensions are multiples of 64. A partially visible repeat at the map edge is clipped.

Mask sheets are 4×4 atlases of 64×64 masks. Coverage comes from their red channel,
not PNG alpha. A junction mask is centered at `(jx * 64, jy * 64)` and begins
32 pixels left and above that point. The mask grid is offset by half a cell from the cell grid.

For any map pixel `(x, y)`, including pixels in unpainted cells:

```text
jx = floor((x + 32) / 64)
jy = floor((y + 32) / 64)
u = (x + 32) % 64
v = (y + 32) % 64
```

Resolve the mask at that junction. Reverse its rotation first. For `L = 63`:

| Rotation | Source x before flips | Source y before flips |
| --- | --- | --- |
| 0° | `u` | `v` |
| 90° | `v` | `L - u` |
| 180° | `L - u` | `L - v` |
| 270° | `L - v` | `u` |

Then replace source x with `L - x` for horizontal flip and source y with
`L - y` for vertical flip. Sample coverage from the selected mask tile.

Composite overlays bottom to top over the opaque base. Round each RGB channel
after each layer:
`round((lower * (255 - coverage) + material * coverage) / 255)`.
The coverage preview uses the same masks without checking whether the terrain
cell is painted. Clip only at map bounds, not painted-cell boundaries.

## Placement transforms and drawing

For top-left, Y-down map pixels used by the editor renderer, convert with
`pixelX = (x + gridSize / 2) * 64` and `pixelY = (gridSize / 2 - y) * 64`.
For example, `(1.5, 2.25)` cells puts the pivot at `(2144, 1904)` pixels on a 64-cell map.
Both scaling and clockwise rotation operate about that fixed pivot. For a point `(u, v)` in texture pixels, first subtract `(srcRect.x, srcRect.y)`,
then subtract `(pivot.x * frameWidth, pivot.y * frameHeight)`,
multiply by the effective scale, rotate clockwise in Y-down image space, then add the pivot's
map-pixel position. There is no snapping to whole cells. At scale 1, one source
pixel covers one map pixel. Source alpha is preserved. Render props above terrain and actor previews above props, each in its saved
array order, using ordinary source-over alpha blending and nearest sampling.
This editor ordering does not prescribe runtime actor rendering. Clip artwork at map edges, even when its pivot lies inside the map.

Sprite previews use frame zero of the first sequence. Rotation does not select
a facing direction. Mosaic does not animate sequences. See the
[sequence and sprite fields](FILE_FORMATS.md#sequences) for frame geometry, tint,
pivot, and collision rules.
