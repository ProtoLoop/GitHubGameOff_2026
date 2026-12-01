# Architecture Decisions

This document records important architectural choices when the reasons behind
them will be useful later.

Add a decision when it affects several parts of the system, limits future
choices, or is likely to be questioned again after the original context has
been forgotten. Routine implementation choices belong in the code or in a
pattern.

Each decision should include:

- a title, date, and status.
- the situation that required a choice.
- what we decided.
- the alternatives we considered.
- the good and bad consequences.
- links to related principles, patterns, and older decisions.

An accepted decision is part of the project's history. If the decision changes,
add a new entry and mark the old one as superseded instead of rewriting it.

## Bootstrap platform and build foundation

Date: 2026-11-02. Status: Accepted.

The game is primarily browser-based C++, with native development on macOS and
future Windows/Linux support. It needs a small build that produces consistent
SDL behavior across toolchains without bringing in an engine framework.

We use CMake with Ninja Multi-Config and separate platform build trees. Debug
and Release share a platform tree. Commands are documented explicitly rather
than stored in presets, matching the project's existing workflow. Separate
configuration trees were considered, but would duplicate platform setup.

SDL supplies platform services and the initial 2D renderer. It is built statically
from the official Git submodule, pinned to release 3.4.18. This makes dependency
selection explicit and avoids requiring a matching system SDL installation or
shipping a separate SDL dynamic library. It adds submodule initialization and
dependency compilation to the development workflow. Dependency updates require
an intentional Git pointer change and a notice review.

The application uses SDL callbacks instead of a blocking main loop. SDL schedules
the same lifecycle on native and browser targets, satisfying the browser's need
to regain control between frames. A platform-specific Emscripten loop was an
alternative, but would duplicate lifecycle wiring in the bootstrap. Browser
threading is deferred until there is a concrete need.

These choices follow [thin abstractions and clear ownership](principles.md).
The current structure and limitations are described in [development guide](../development.md#build-structure).

## Project-local web toolchain

Date: 2026-11-02. Status: Superseded by [Installed Emscripten toolchain](#installed-emscripten-toolchain).

Web builds need a consistent compiler without requiring each developer to
install and activate Emscripten or supply machine-specific SDK paths. Package
manager layouts differ, and the Emscripten source repository alone does not
include the LLVM, Binaryen, and Node executables needed to build.

The root `Emscripten.cmake` provisions pinned official Emscripten and Node archives
on the first web configure. Versions, host mappings, and hashes are checked in.
Downloaded tools are cached outside version control. Offline machines can use
archives supplied ahead of time, with downloads explicitly disabled.

We considered relying on system/Nix Emscripten, adding the emsdk manager as a
submodule, and vendoring Emscripten source. Automatic archive provisioning meets
the desired configure-and-build workflow without a separate SDK-manager step.
It adds download/extraction logic to maintain and requires substantial local
storage. Python, CMake, Ninja, and clang-tidy remain host prerequisites.

This extends the [bootstrap foundation](#bootstrap-platform-and-build-foundation)
with an explicit toolchain owner, following [clear responsibility](principles.md).
Current toolchain setup is described in the [development guide](../development.md#web-toolchain).

## Mosaic project folders and HTTP persistence

Date: 2026-11-06. Status: Accepted. The single-level-file restriction is superseded
by [Mosaic multiple level files](#mosaic-multiple-level-files). Project discovery
and routing are superseded by [Mosaic single project](#mosaic-single-project).

Mosaic projects are user-owned folders containing `level.json`, `assets/tiles/`,
and `assets/masks/`. The browser discovers projects and images by reading links
from ordinary HTTP directory listings. Images are loaded at runtime, so changing
assets requires reloading the project without rebuilding the app. Filenames
supply accessible labels. Level JSON references project-relative image paths.
Stable layer IDs, stored tile indices, and saved mask order preserve rendering.
Newly discovered masks append to that order. Missing referenced images fail the
load rather than silently changing materials.

A small Python static-file server maps `/projects/` to a configured directory
and adds PUT for project `level.json` resources. It writes through a temporary
file and replaces the target after receiving the complete body. It has no
application-specific listing endpoints, database, or map-format knowledge.
Directory listing support and writable level resources are server requirements.
Concurrent editors use last-write-wins behavior.

The document owns map state and shares immutable decoded images with bounded
undo snapshots. A complete stroke is one undo action. Selection and view settings
are saved but excluded from undo history. Opening or reloading clears history.
The session serializes HTTP saves and marks a revision saved only after a
successful response. Completed edits autosave after a brief pause. Switching or
reloading first flushes pending saves, and failure preserves the current project.
The candidate document is validated before installation. Images remain alive
while referenced by the current catalog, document, or history.

The server stays independent of editor semantics. JSON parsing and validation,
asset discovery, history, and save scheduling remain in the browser. This follows
[clear ownership](principles.md#make-it-clear-who-is-responsible). See the
[file formats](../../Mosaic/docs/FILE_FORMATS.md) and
[user guide](../../Mosaic/README.md).


## Mosaic resolved runtime data and editor state

Date: 2026-11-06. Status: Superseded by [shared sparse placements](#mosaic-shared-sparse-placements).

The game needs to render Mosaic levels without reproducing the editor's tile
selection, mask placement, or orientation algorithms. Occupancy alone is not
sufficient because junction masks also cover portions of empty cells.

Version 2 of `level.json` separates `runtime` data from `editor` state. Every
runtime cell stores its resolved material index. Overlay cells also
store four resolved junction mask descriptors. Stable IDs, occupancy, selection,
and view settings belong to the editor section. Both Mosaic previews consume the
runtime representation after placement has been resolved. Saving uses the same
placement code on the committed document snapshot.

We considered continuing to derive placement in every consumer. Persisting the
results gives runtime consumers an explicit rendering contract and keeps editor
algorithms out of the game. It increases file size and requires consistency
validation between the two sections when Mosaic opens a file. Version 1 is
replaced without a compatibility loader. This extends the
[project persistence decision](#mosaic-project-folders-and-http-persistence).

The boundary follows [clear responsibility](principles.md#make-it-clear-who-is-responsible).
The two formats and sampling conventions are specified in
[File formats](../../Mosaic/docs/FILE_FORMATS.md).


## Mosaic shared sparse placements

Date: 2026-11-06. Status: Superseded by [Mosaic painted occupancy and procedural rendering](#mosaic-painted-occupancy-and-procedural-rendering).

The version 2 format duplicated layer structure between runtime and editor
sections and stored a resolved terrain tile for every cell. That obscured the
intended cell model: a terrain cell contains a placed tile or is empty. Numeric
transform codes and repeated per-cell junction descriptors also made the file
hard to read.

Version 3 uses one shared layer list. Each layer has sparse terrain placements
on the 64×64 cell grid and sparse mask placements on the 65×65 junction grid.
Top-level `tileSheets` and `maskSheets` catalogs supply stable sheet indices.
Tile and mask properties have names. Mask flips are booleans and clockwise rotations
are the strings `"0"`, `"90"`, `"180"`, and `"270"`, applied after source-axis
flips. Only view, selection, and placement settings remain under `editor`.

The document owns these placements, and loading, saving, rendering, and history
preserve them. Placement algorithms run when editing requires new choices.
Empty terrain cells contribute no material, even under a neighboring mask.
Missing junctions supply zero coverage. The base remains fully occupied and
unmasked. Both previews follow the same rules as runtime consumers.

We considered retaining parallel editor occupancy or reconstructing saved
orientations on load. Shared authoritative placements avoid both duplication
and dependence on placement algorithms during loading. Sparse lists avoid empty
records and repeated junction data. Named fields and indented JSON cost more
bytes than packed numeric records. Internally, dense lookup arrays support cell
access and undo snapshots without changing the sparse file contract.

Version 3 replaces version 2 without a compatibility loader. The sample is
converted. This supersedes the
[version 2 representation](#mosaic-resolved-runtime-data-and-editor-state), while
preserving the [project persistence lifecycle](#mosaic-project-folders-and-http-persistence).
It follows [clear responsibility](principles.md#make-it-clear-who-is-responsible).
See [File formats](../../Mosaic/docs/FILE_FORMATS.md).


## Mosaic painted occupancy and procedural rendering

Date: 2026-11-06. Status: Accepted for version 4. Layer identity and versioning are amended by
[Mosaic layer order as rendering identity](#mosaic-layer-order-as-rendering-identity).

Version 3 treated unpainted cells as absent material. Junction masks extend into
those cells, so skipping their material clipped soft coverage at cell boundaries.
Diagonally touching painted cells exposed this as hard straight edges.

Version 4 restores continuous material under mask-controlled visibility. Terrain
textures remain on the cell grid and masks remain offset by half a cell. Layers
save sparse painted-cell records rather than resolved terrain or mask placements.
The first layer is implicitly full and unmasked. Its serialized cell list is empty.
Both editor and runtime deterministically select terrain tiles, junction
mask patterns, mask sheets, and orientations from occupancy, coordinates, stable
layer IDs, and rendering settings. Mask selection is top-level runtime data.
No separate editor occupancy or runtime placement lists are needed.

The document owns painted flags. Rendering derives placements without mutating
that state. History and saves preserve occupancy and settings. Texture or tile-size
changes do not remove painted cells. Runtime consumers now implement the exact
selection algorithm, which is part of the versioned format contract. Changing
that algorithm requires a format-version change. Adding sheets to the mask catalog
changes random mask selection, while fixed sheet selection remains stable.

We considered saving resolved material in every cell revealed by a mask and
retaining masks as the authoritative data. Painted occupancy is simpler and keeps
the file sparse, at the cost of requiring shared selection rules in consumers.
We also considered moving masks onto cells. That requires different neighborhood
semantics and artwork, so the existing 16-pattern junction atlas is retained.

Version 4 replaces version 3 without a compatibility loader. The current sample
is converted using its painted terrain cells. This supersedes
[Mosaic shared sparse placements](#mosaic-shared-sparse-placements).
See [File formats](../../Mosaic/docs/FILE_FORMATS.md) and
[Coverage masks](../COVERAGE_MASKS.md).


## Mosaic layer order as rendering identity

Date: 2026-11-06. Status: Accepted for version 4.

Layer objects serialize only their material-sheet index and numeric painted-cell
array. Persistent layer IDs are unnecessary when layer order already identifies
each layer. The editor saves selection as `editor.activeLayer`, a zero-based
array index, and omits `nextLayerId`. Internal IDs remain session-only so existing
selection and history behavior can retain identity during edits.

Terrain and mask selection use the layer's array index instead of its internal
ID. Loading reconstructs internal IDs in array order, but rendering does not
depend on their values. Saving and reloading therefore preserve rendering even
after layers have been reordered or deleted. Reordering changes procedural
choices for affected layer indices, which is the accepted tradeoff for removing
persistent identity. Occupancy and mask-grid geometry are unchanged.

This amends the identity and versioning portions of
[Mosaic painted occupancy and procedural rendering](#mosaic-painted-occupancy-and-procedural-rendering).
At the user's explicit direction, these layout and interpretation changes revise
version 4 in place. The current sample is converted. Earlier version-4 layouts
are not supported. See [File formats](../../Mosaic/docs/FILE_FORMATS.md).


## Mosaic terrain tiles and cell coverage

Date: 2026-11-11. Status: Superseded by
[Mosaic whole-texture terrain repetition](#mosaic-whole-texture-terrain-repetition).

Terrain material detail and terrain boundaries need independent spatial scales.
A level uses 64×64-pixel cells for occupancy and 64×64-pixel junction masks for
coverage. Terrain tiles cover one or more cells along each axis, at one source
pixel per world pixel. The terrain grid starts at the map origin.

Every terrain atlas in a level has the same square pixel dimensions. One
level-wide terrain tile size divides those dimensions into an N×N atlas grid,
including 1×1. The tile size is a multiple of 64 pixels. A 4096-pixel terrain tile
covers 64×64 cells. Layer-specific sizes and scaling each texture into one cell
are outside this model. The global dimensions give every layer the same terrain
grid and make atlas compatibility explicit.

Terrain tile selection uses the world terrain tile's row-major index and the
shader's `lowbias32` hash with unsigned 32-bit arithmetic. The hash selects
the atlas tile by remainder. Terrain selection is independent of occupancy and layer identity.
The layer selects its material sheet. Mask selection uses junction occupancy,
coordinates, layer order, and mask settings.

Material exists beneath masks in every cell, including unpainted cells. This
allows soft coverage across cell boundaries. Large terrain tiles preserve
continuous material detail within their footprint. Adjacent terrain tiles
require compatible artwork at their edges.

Version 6 specifies the selection and sampling algorithms as part of the format
contract. Mosaic and the game must agree on unsigned hash arithmetic, map-width
indexing and source coordinates. The document stores occupancy and
level-wide rendering settings, while rendering derives placements without
mutating the document. This follows
[clear responsibility](principles.md#make-it-clear-who-is-responsible).

The authoritative algorithms and reference values are in
[Rendering](../../Mosaic/docs/RENDERING.md#terrain-dimensions-and-selection).
See [Coverage masks](../COVERAGE_MASKS.md) for the relationship between the grids.

## Game entities and level-owned node storage

Date: 2026-11-15. Status: Superseded by
[RAII node handles and stable level ownership](#raii-node-handles-and-stable-level-ownership).

Entities need to create and release nodes, while the level keeps node storage
and shared resources together for animation and rendering. `Level` should not
depend on game-specific entity types. Entities also should not retain a
`Level*` that could become invalid when the level moves.

`Game` owns the level, renderer, and gameplay entities. Entities hold owned
handles for nodes they must release. Other components use borrowed handles
when they need access without responsibility for release. `Level` manages
storage and performs node creation and destruction. It does not own the
gameplay entities.

Release is explicit through `Level`. `Game` supplies its level when releasing
entities' nodes and destroys its entities before destroying the level. Owned
handles transfer release responsibility when moved and diagnose missing
release when destroyed. Their destructors do not release nodes automatically.

We considered storing a level reference in each entity for automatic cleanup,
but that would require a stable level address. Making the level own gameplay
entities would instead require it to support game-specific types through an
interface or type-erased storage. Keeping that ownership in `Game` avoids both
requirements, at the cost of explicit cleanup and a required destruction order.

This follows [clear responsibility](principles.md#make-it-clear-who-is-responsible)
and the former owned and borrowed handles pattern.
See [Game](../../src/Game.h), [Level](../../src/Level.h), and the
[runtime boundary](../development.md#runtime-boundary).

## RAII node handles and stable level ownership

Date: 2026-11-16. Status: Superseded by
[Entity-owned state and sprite submission](#entity-owned-state-and-sprite-submission).

Explicit node release required coordination across entity destruction,
replacement, and partial construction failure. Owned handles tracked release
responsibility but could only diagnose missing cleanup. Automatic release needs
the node owner to remain at a stable address.

`Game` now owns `Level` through `std::unique_ptr`. `Level` cannot be copied or
moved, so transferring the pointer preserves its address. Owned node handles
retain an owner pointer and release their nodes through that owner on
destruction. Moving a handle transfers ownership and leaves the source empty.
Move assignment first releases the destination's node, except for
self-assignment. Explicit early release clears the handle.

Gameplay entities remain owned by `Game`, and `Level` remains independent of
game-specific entity types. `Game` destroys its entities before the level.
Entity members release dependent nodes before the nodes they borrow. Borrowed
handles provide access without extending node or owner lifetimes.

We considered retaining explicit cleanup and extracting a separately allocated
node-storage owner. Retaining explicit cleanup would preserve movable levels
but keep the manual release obligations. Separate storage would provide a stable
address but split responsibilities already held by `Level`. Keeping `Level`
itself stable enables RAII without introducing another storage owner.

Automatic cleanup covers scope exit, replacement, and partial construction
failure. It adds an owner pointer to each owned handle and requires the owner
to outlive every active handle. Dependency order still matters, and moving a
level's ownership now requires moving its pointer rather than the level itself.

This supersedes
[Game entities and level-owned node storage](#game-entities-and-level-owned-node-storage).
It follows [clear responsibility](principles.md#make-it-clear-who-is-responsible)
and the former owned and borrowed handles pattern.
The node implementation described here was later removed. See
[Entity-owned state and sprite submission](#entity-owned-state-and-sprite-submission)
for its replacement.

## Entity-owned state and sprite submission

Date: 2026-11-17. Status: Accepted.

The scene graph required node storage, handles, borrow tracking, and ordered
cleanup for state that entities can own directly.

Entities now own transforms and animation playback state. `Level` keeps shared
resources. Entities queue sprites, and `Renderer` sorts and draws them.

Keeping the scene graph would preserve automatic parent transforms, but retain
its lifetime machinery. Direct ownership is simpler. Attached parts must compose
their transforms explicitly, and sprites must be submitted for each render
attempt.

This supersedes
[RAII node handles and stable level ownership](#raii-node-handles-and-stable-level-ownership).
It follows [clear responsibility](principles.md#make-it-clear-who-is-responsible).
See [Entity state and rendering](patterns.md#entity-state-and-rendering).


## Mosaic whole-texture terrain repetition

Date: 2026-11-18. Status: Accepted.

Terrain artwork now supplies one seamless tile per image. Version 7 removes the
level-wide terrain tile-size setting and procedural atlas selection. Each layer
repeats its entire texture from the map origin at one source pixel per world
pixel. Source coordinates are world coordinates modulo the texture dimension.
Occupancy, junction masks, mask orientations, and compositing remain unchanged.

All terrain textures in a project catalog have identical square dimensions,
from 64 through 4096 pixels per side in multiples of 64. Equal dimensions match
the game's texture-array constraint. Multiples of 64 align texture repeats with
occupancy cells and allow contiguous source rows within each cell. Dimensions
come from the images and are not serialized.

We considered independently sized layer textures and arbitrary image dimensions.
Shared dimensions preserve texture-array compatibility. Restricting dimensions
to multiples of 64 keeps cell sampling simple. This gives up independent material
scales and requires matching, seamless artwork. Whole-texture repetition removes
atlas variation and its selection algorithm.

Mosaic reads and writes version 7 only, without a compatibility loader. The
Mosaic sample adopts the new format. The existing game atlas shader remains
separate runtime work and does not yet implement this contract.

This supersedes [Mosaic terrain tiles and cell coverage](#mosaic-terrain-tiles-and-cell-coverage).
See [Rendering](../../Mosaic/docs/RENDERING.md#terrain-dimensions-and-selection)
and [Coverage masks](../COVERAGE_MASKS.md).


## Mosaic decorative prop placement

Date: 2026-11-18. Status: Accepted. Asset discovery and version support are amended by
[Mosaic nested tile and prop assets](#mosaic-nested-tile-and-prop-assets).

Mosaic needs decorative image placement independently of painted terrain. Props
must remain intact when terrain is repainted and participate in the existing
history, asset lifetime, and autosave lifecycle.

Version 8 adds an optional `assets/props/` discovery directory, an ordered prop
image catalog, and an ordered instance list. Instances store an image reference,
a center position in map pixels, and clockwise rotation in degrees. Images keep
their native dimensions and alpha. Props draw above terrain in placement order.
A separate transparent canvas lets dragging redraw props without recomputing
terrain. The document owns placements and snapshots share immutable decoded
images, following the existing [project persistence lifecycle](#mosaic-project-folders-and-http-persistence).

We considered tying props to terrain layers or cells. Independent placements
allow free movement and keep terrain operations from changing decoration. Center
pivots and array draw order avoid asset metadata and ordering controls for this
initial version. They give up custom ground anchors and depth sorting. Picking
uses rotated image rectangles, including transparent pixels.

Mosaic reads and writes version 8 only, with no migration loader. Earlier project
files are rejected and remain untouched. This supersedes version 7 support in
[whole-texture terrain repetition](#mosaic-whole-texture-terrain-repetition), while
preserving its terrain sampling contract. The game does not yet load these props.
Game resource identities and Y-up transforms require a separate integration design.

This follows [clear responsibility](principles.md#make-it-clear-who-is-responsible).
See [File formats](../../Mosaic/docs/FILE_FORMATS.md#sequences) and the
[user guide](../../Mosaic/README.md).


## Mosaic nested tile and prop assets

Date: 2026-11-18. Status: Accepted. Version support is superseded by
[Mosaic prop JSON field names](#mosaic-prop-json-field-names).

Asset collections need subfolders to keep terrain and decorative images organized
without flattening filenames. Version 9 allows nested paths under `assets/tiles/`
and `assets/props/`. Mask discovery remains flat.

The browser walks ordinary HTTP directory listings and sorts discovered image
URLs before loading them. Each listing supplies immediate child links, and each
path component is decoded once for the asset's project-relative identity. Labels
retain subfolder names. Existing saved catalog order is preserved, with new assets
appended in discovery order. The server remains independent of editor semantics.
Only a missing top-level props folder is optional. Failures reading discovered
subfolders fail the candidate load and preserve the current document.

We considered requiring users to flatten their folders or using a separate asset
manifest. Recursive discovery keeps folders as the source of truth and avoids a
second catalog to maintain, at the cost of one HTTP listing request per folder.
Terrain dimension constraints and rendering rules remain unchanged.

Mosaic reads and writes version 9 only, without migration support. This amends
asset discovery in [project folders and HTTP persistence](#mosaic-project-folders-and-http-persistence)
and supersedes version 8 support in [decorative prop placement](#mosaic-decorative-prop-placement).
Existing project files are not rewritten as part of this change.

This follows [clear responsibility](principles.md#make-it-clear-who-is-responsible).
See [File formats](../../Mosaic/docs/FILE_FORMATS.md#assets-and-limits).


## Mosaic prop JSON field names

Date: 2026-11-18. Status: Accepted. Version support is superseded by
[Mosaic configurable square map size](#mosaic-configurable-square-map-size).

Version 10 names each serialized prop's catalog reference `index` and its
clockwise angle in degrees `rot`, replacing `asset` and `rotation`. Coordinates,
catalog ordering, and rendering semantics remain unchanged. The in-memory
document continues to use `asset` for the decoded image reference and `rotation`
for the angle.

Renaming required fields changes the serialized contract, so the format version
advances rather than changing the meaning of version 9. Mosaic reads and writes
version 10 only, without migration support or aliases for the previous names.
Existing project files are not rewritten as part of this change.

This supersedes version 9 support in
[nested tile and prop assets](#mosaic-nested-tile-and-prop-assets).
See [File formats](../../Mosaic/docs/FILE_FORMATS.md#sequences).


## Mosaic configurable square map size

Date: 2026-11-19. Status: Accepted. Version support and prop coordinate units are
superseded by [Mosaic prop cell coordinates](#mosaic-prop-cell-coordinates).

Map size belongs to the project document rather than global editor constants.
Version 11 permits an integer `gridSize` from 1 to 512, with 64 as the default.
Cells remain 64×64 world pixels. Cell indices use the document's row width,
junction grids have one extra row and column, and prop bounds follow map pixels.

The user-selected maximum is 512 cells per side. The renderer still allocates
full-map canvases, so this bound does not guarantee that a browser can render
the largest maps. At 512 cells, one 32768×32768 RGBA buffer requires 4 GiB.
Separate width and height are not part of this change.
The allocation approach is superseded by
[Mosaic viewport rendering](#mosaic-viewport-rendering).

Resizing is a controller edit using the existing snapshot history and save queue.
It anchors the top-left corner, remaps retained occupancy by coordinates, and
fills new space with base terrain. Shrinking crops occupancy and removes props
whose centers lie beyond the new bottom or right boundary. Clamping those props
would instead relocate and potentially stack decoration, so they are removed.
A confirmation dialog reports both dimensions and the number of props removed.
The entire resize can be undone while its snapshot remains in session history.

Mosaic reads and writes version 11 only, without migration support. This
supersedes version 10 support in [prop JSON field names](#mosaic-prop-json-field-names).
The project2 file receives a version-only update, keeping its 64×64 dimensions
and contents. Runtime consumers must use `gridSize` for bounds and row strides.

See [File formats](../../Mosaic/docs/FILE_FORMATS.md) and the
[user guide](../../Mosaic/README.md).


## Mosaic viewport rendering

Date: 2026-11-19. Status: Accepted.

The map surface provides the scrollable extent without allocating map-sized
pixels. Terrain and prop canvases cover the visible viewport at display-pixel
resolution. Their shared view describes the world origin, display dimensions,
and zoom. Input coordinates continue to use the full map surface, so scrolling
and zooming do not change placement, selection, or painting coordinates.
The SVG grid uses the same visible world rectangle.

Terrain samples display-pixel centers directly from source materials and masks.
Zooming out does not create a larger intermediate image. Dirty cell bounds,
including affected junction neighbors, intersect the visible viewport. Scrolling,
zooming, and viewport layout changes redraw visible terrain, coalesced to an
animation frame. Prop edits retain the existing separation from terrain redraws.
Rotated prop bounds determine visibility, preserving sprites whose centers are
offscreen but whose artwork overlaps the viewport.

The coverage panel retains its whole-map overview, sampled directly at panel
resolution. Scrolling the map does not redraw that overview. Neither view keeps
terrain chunks or rendered map pixels outside its canvas. This trades repeated
sampling during scrolling for bounded canvas memory and straightforward
invalidation. Document and history storage still scale with map content.

This supersedes the full-map canvas allocation described in
[configurable square map size](#mosaic-configurable-square-map-size).
Serialization, cell dimensions, mask rules, and the version 11 format are
unchanged. There are no new dependencies or build requirements.


## Mosaic prop cell coordinates

Date: 2026-11-19. Status: Superseded by
[Mosaic centered coordinates and resizing](#mosaic-centered-coordinates-and-resizing).

Version 12 stores prop image centers in fractional cell coordinates. The origin
remains at the top-left, X increases rightward, and Y increases downward.
Valid coordinates lie between zero and `gridSize`, inclusive. Placement and
movement round to 0.001 cells during editing. Loading and saving use the same
rounding, with validation before rounding so out-of-bounds input is rejected.

The document, prop gestures, box selection, and resize bounds all use cells.
Rendering multiplies coordinates by the 64-pixel cell size. Picking converts
cell offsets to pixels before testing the rotated native image rectangle.
Image dimensions and terrain rendering remain in pixels, and `rot` remains
clockwise degrees. This changes the meaning of serialized coordinates, so
Mosaic reads and writes version 12 only and rejects older versions without
migration support.

The existing project2 file is updated once by dividing its prop coordinates by
64, rounding to three decimal places, and setting version 12. Other content is
preserved. Game-side resources are outside this editor change.

This supersedes the version support and pixel-valued prop coordinates in
[configurable square map size](#mosaic-configurable-square-map-size).
See [File formats](../../Mosaic/docs/FILE_FORMATS.md#sequences).


## Mosaic centered coordinates and resizing

Date: 2026-11-19. Status: Accepted. Version support and prop anchoring are superseded by
[Mosaic prop asset pivots and scale](#mosaic-prop-asset-pivots-and-scale).

Version 13 uses fractional cell coordinates centered on the map, with positive X
rightward and positive Y upward, matching the game's map coordinate convention.
Allowed map sizes are powers of two from 2 through 512. Size 1 is excluded so
centered resizing always moves terrain storage by whole cells. The origin is a
corner shared by the four central cells, whose centers are at plus or minus 0.5.
Prop centers lie within plus or minus half the map size on each axis and retain
three-decimal rounding. Rotation remains clockwise in image space. Scale and
pivot changes are deferred.

Resizing copies the centered terrain overlap, adding or cropping equally on all
four sides. Retained props keep their coordinates. Shrinking removes props beyond
the centered bounds, while keeping centers exactly on the boundary. The existing
confirmation dialog reports these consequences, and snapshots retain the full
prior document for Undo.

Terrain occupancy, procedural mask hashing, and texture repeat sampling retain
their top-left row/column conventions. Resizing remaps occupancy and may change
texture phase or mask variations, which the dialog explains. Rendering converts
centered prop coordinates to top-left map pixels at its boundary. Picking reverses
the Y direction before testing the native image rectangle. No full-map canvas
allocation or terrain caching is introduced.

Mosaic reads and writes version 13 only, without migration support. Project2 is
updated once using `x = oldX - gridSize / 2` and `y = gridSize / 2 - oldY`, keeping
all other content intact. This supersedes the origin in
[prop cell coordinates](#mosaic-prop-cell-coordinates) and the resize anchoring
and size constraints in [configurable square map size](#mosaic-configurable-square-map-size).
See [File formats](../../Mosaic/docs/FILE_FORMATS.md#sequences).


## Mosaic prop asset pivots and scale

Date: 2026-11-19. Status: Accepted. Version support and serialized asset paths are
superseded by [Mosaic project-root asset paths](#mosaic-project-root-asset-paths).

Version 14 changes `propAssets` from image paths to objects containing `texPath`,
`pivotX`, `pivotY`, and `scale`. Each omitted pivot component defaults to 0.5 and
omitted scale defaults to 1. Pivot components are finite normalized coordinates
in [0, 1], measured from the image's upper-left to lower-right corner. Scale must
be finite and positive. Saves write all four fields explicitly.

Each instance's centered, Y-up cell coordinates now locate its asset pivot.
Scaling and clockwise rotation both operate about that fixed point. Drawing,
placement previews, selection outlines, picking, and viewport culling use the
same scaled image bounds relative to the pivot. Box selection and map bounds
use pivots, keeping group movement and resizing anchored consistently.

These settings belong to the asset because all instances of that image share
its anchor and size. Loaded catalog entries retain immutable settings and share
decoded image resources with their source assets. History snapshots continue to
share those entries. Discovery appends new images with default metadata without
changing saved catalog order or settings. Metadata can be edited in JSON and
reloaded. This change adds no editing controls.

Mosaic reads and writes version 14 only, without migration support. Project2 is
converted once with explicit center pivots and scale 1, preserving its existing
placements. This supersedes the version support and center-only anchoring in
[centered coordinates and resizing](#mosaic-centered-coordinates-and-resizing).
Map coordinates, terrain rendering, and instance rotation fields remain unchanged.
The C++ loader is outside this change and still expects the previous string catalog.

See [File formats](../../Mosaic/docs/FILE_FORMATS.md#sequences).


## Mosaic project-root asset paths

Date: 2026-11-19. Status: Accepted. Version support is superseded by
[Mosaic prop collision bounds](#mosaic-prop-collision-bounds).

The game's root is the project directory, while Mosaic serves projects beneath
`/projects/<name>/`. Version 15 requires a leading slash in `tileSheets`,
`maskSheets`, and `propAssets[].texPath`, such as `/assets/props/tree.png`, so the
saved paths are directly rooted at the game's project directory.

Mosaic removes that slash when matching paths to discovered assets. Its in-memory
IDs remain project-relative, and its HTTP requests still resolve within the
opened project. The path above therefore loads through
`/projects/project2/assets/props/tree.png` when project2 is open. Existing filename
validation and the 1024-character limit on the relative portion remain unchanged.

Mosaic reads and writes version 15 only, without migration support. Project2's
asset paths and version are converted once, preserving all other data. This
supersedes version support and serialized path syntax in
[prop asset pivots and scale](#mosaic-prop-asset-pivots-and-scale). Prop metadata,
terrain rules, and catalog ordering are unchanged. No C++ changes are included.

See [File formats](../../Mosaic/docs/FILE_FORMATS.md#assets-and-limits).


## Level-owned decorative props

Date: 2026-11-19. Status: Superseded by
[Game-owned props and initial population](#game-owned-props-and-initial-population).

`Level` owns decorative props because their placement and lifetime belong to the
loaded level. `Game` retains gameplay entities and coordinates sprite submission
for both. This extends the
[entity-owned state and sprite submission decision](#entity-owned-state-and-sprite-submission).


## Mosaic prop collision bounds

Date: 2026-11-19. Status: Accepted. Version support is superseded by
[Mosaic prop position objects](#mosaic-prop-position-objects). The field name is
superseded by [Mosaic prop collider naming](#mosaic-prop-collider-naming).

Version 16 groups serialized prop pivots into `pivot: { x, y }` and adds optional
asset-owned `bounds` arrays of rectangles with `x`, `y`, `w`, and `h`.
Bounds use normalized sprite coordinates from the upper-left corner. This keeps
bounds stable when artwork resolution changes and matches normalized pivots.
Pixel coordinates were considered but would couple bounds to image resolution.
Positive dimensions are required. Overlap and coordinates outside the image are
allowed. Missing bounds mean no collision. Bounds follow the sprite transform.

Metadata remains immutable and shared by history snapshots. Bounds are authored
in JSON and displayed through a session-only overlay toggle. Picking continues
to use image rectangles. Game collision behavior is separate work. Game loader compatibility with nested pivots is handled separately.

Mosaic reads and writes version 16 only, without migration support or legacy
pivot aliases. Project2 is converted while preserving pivots and placements and
adding empty bounds. This supersedes version support in
[project-root asset paths](#mosaic-project-root-asset-paths) and the serialized
pivot structure in [prop asset pivots and scale](#mosaic-prop-asset-pivots-and-scale).
See [File formats](../../Mosaic/docs/FILE_FORMATS.md#sequences).


## Mosaic prop position objects

Date: 2026-11-19. Status: Accepted. Version support is superseded by
[Mosaic prop source rectangles](#mosaic-prop-source-rectangles).

Version 17 groups each serialized prop's position into required `pos: { x, y }`,
replacing the flat `x` and `y` fields. This makes position an explicit value,
consistent with the asset's nested pivot. Keeping flat fields was an alternative,
but would retain different JSON shapes for these coordinate pairs.

Centered Y-up cell coordinates, bounds validation, three-decimal rounding, and
instance rotation are unchanged. The editor retains its existing in-memory
coordinates. Mosaic reads and writes version 17 only, with no migration loader
or flat-position aliases. Project2 is converted without changing position values
or unrelated data. Game loader compatibility is separate work.

This supersedes version support in
[prop collision bounds](#mosaic-prop-collision-bounds).
See [File formats](../../Mosaic/docs/FILE_FORMATS.md#sequences).


## Mosaic prop source rectangles

Date: 2026-11-20. Status: Accepted. Version support and full-texture serialization
are superseded by [Mosaic full-texture source rectangle shorthand](#mosaic-full-texture-source-rectangle-shorthand).
Catalog identity and frame geometry are superseded by
[Mosaic named sprite sequences](#mosaic-named-sprite-sequences).

Version 18 adds asset-owned `srcRect: { x, y, w, h }` in source texture pixels.
Omission selects the full decoded texture, and saves write the resolved rectangle
explicitly. Components are integers, coordinates nonnegative, and dimensions
positive. The rectangle must fit within the texture. Pixel coordinates match the
game renderer's source rectangles and make exact artwork selection straightforward.
Normalized texture coordinates were considered, but would make pixel boundaries
less direct to author.

Pivots and collision bounds remain normalized, now relative to the cropped sprite.
Scale applies to the crop's dimensions. Drawing, palette and placement previews,
picking, selection outlines, viewport culling, and collision overlays use that
same sprite geometry. Source offsets select texture pixels without moving the
world pivot. Decoded textures stay shared, while immutable asset metadata remains
owned by catalog entries and shared by history snapshots. Metadata is edited in
JSON and reloaded. The existing unique-texture-path catalog rule is unchanged.

Mosaic reads and writes version 18 only, without a migration loader. Project2
receives only a version update, preserving its full-texture appearance through
the default. This supersedes version support in
[prop position objects](#mosaic-prop-position-objects) and extends the whole-image
geometry in [prop asset pivots and scale](#mosaic-prop-asset-pivots-and-scale) and
[prop collision bounds](#mosaic-prop-collision-bounds). C++ loader integration is
separate work. There are no dependency or build requirement changes.

See [File formats](../../Mosaic/docs/FILE_FORMATS.md#sequences).


## Mosaic full-texture source rectangle shorthand

Date: 2026-11-20. Status: Accepted. Version support is superseded by
[Mosaic prop collider naming](#mosaic-prop-collider-naming). Full-texture serialization
is superseded by [Mosaic object-only source rectangles](#mosaic-object-only-source-rectangles).

Version 19 uses `srcRect: []` for the entire texture. Omission also selects the
full texture, and explicit rectangle objects remain valid. Saves normalize any
rectangle that covers the entire texture to `[]`, while cropped sprites retain
`{ x, y, w, h }`. Nonempty arrays and `null` are rejected.

The shorthand keeps full-texture entries compact and lets them follow changes to
the source image dimensions. Always storing explicit dimensions was an
alternative, but would keep those entries tied to the previous image size.
The document still resolves a concrete pixel rectangle on load, so rendering,
picking, pivots, collision bounds, and history retain their existing behavior.

Mosaic reads and writes version 19 only, without migration support. Version 18
rejects empty arrays, so the format version advances with this change. Project2
receives only a version update and continues to use the full-texture default.
This supersedes version support and full-texture serialization in
[prop source rectangles](#mosaic-prop-source-rectangles). C++ integration remains
separate work. No dependencies or build requirements change.

See [File formats](../../Mosaic/docs/FILE_FORMATS.md#sequences).


## Mosaic prop collider naming

Date: 2026-11-21. Status: Superseded by
[Mosaic collision rectangle naming](#mosaic-collision-rectangle-naming).

Version 20 renames the prop asset field `bounds` to `collider`. The name identifies
collision geometry separately from image, selection, and map bounds. Keeping
`bounds` was an alternative, but would retain that ambiguity.

The collider remains an array of normalized sprite-local rectangles with `x`,
`y`, `w`, and `h`. Omission defaults to `[]`, meaning no collision. Validation,
pivot and scale transforms, and overlay rendering are unchanged. The editor's
toggle is now Show collider. Picking continues to use the sprite rectangle.

Mosaic reads and writes version 20 only, without migration support or a legacy
field alias. Project2's asset keys and version are updated while preserving all
values. This supersedes version support in
[full-texture source rectangle shorthand](#mosaic-full-texture-source-rectangle-shorthand)
and the field name in [prop collision bounds](#mosaic-prop-collision-bounds).
C++ loader integration remains separate work. No dependencies or build
requirements change.

See [File formats](../../Mosaic/docs/FILE_FORMATS.md#sequences).


## Mosaic collision rectangle naming

Date: 2026-11-21. Status: Accepted. Version support is superseded by
[Mosaic object-only source rectangles](#mosaic-object-only-source-rectangles).

Version 21 renames `collider` to `collisionRects`. The name identifies both the
collision purpose and the array of rectangles. `collider` suggests a broader
collision object, while `cbounds` is less explicit and does not communicate the
array contents. The UI toggle is Show collision rectangles.

Each rectangle retains finite `x`, `y`, `w`, and `h`, with positive dimensions.
Coordinates are normalized relative to the cropped sprite before scale and
rotation: `(0, 0)` is upper-left and `(1, 1)` is lower-right. Rectangles may overlap
or extend outside that range. Omission or `[]` means no collision. Validation,
rendering, picking, and history behavior are unchanged.

Mosaic reads and writes version 21 only, without migration support or legacy
field aliases. Project2's keys and version are updated while preserving values.
This supersedes [prop collider naming](#mosaic-prop-collider-naming). C++ loader
integration remains separate work. No dependencies or build requirements change.

See [File formats](../../Mosaic/docs/FILE_FORMATS.md#sequences).


## Mosaic opaque project extensions

Date: 2026-11-21. Status: Accepted.

The optional top-level `extensions` field carries application-owned JSON that
Mosaic preserves without interpreting or editing. The document owns the loaded
value. History and save snapshots share it as recursively readonly data, following
the existing immutable asset ownership pattern without copying it for each edit.
Omission stays omitted, and explicit `null` stays present.

Preservation covers parsed JSON values, with JavaScript numeric precision, rather
than source formatting. Other unknown fields remain outside this contract.
Version 21 is retained because this optional field does not alter existing fields'
layout or meaning. Older Mosaic builds can open these files but discard extensions
when saving. No server, runtime loader, dependency, or build changes are required.

See [File formats](../../Mosaic/docs/FILE_FORMATS.md#level-json).


## Mosaic object-only source rectangles

Date: 2026-11-22. Status: Accepted. Version support is superseded by
[Mosaic named sprite sequences](#mosaic-named-sprite-sequences).

Version 22 uses `srcRect: {}` for the entire texture, keeping source rectangles
consistently encoded as objects. Omission also selects the full texture. Nonempty
objects require integer `x`, `y`, `w`, and `h` components describing a valid
rectangle within the texture. Arrays, including the former `[]` shorthand, and
explicit `null` are rejected. Saves normalize full-texture rectangles to `{}`.

The document still resolves concrete pixel rectangles on load. Rendering, picking,
pivots, collision rectangles, and history retain their existing behavior. Opaque
project extensions continue to be preserved.

Mosaic reads and writes version 22 only, without migration support. Project2's
version and full-texture shorthand are updated while preserving other data. This
supersedes the shorthand in [full-texture source rectangle shorthand](#mosaic-full-texture-source-rectangle-shorthand)
and version support in [collision rectangle naming](#mosaic-collision-rectangle-naming).
The C++ loader is unchanged and currently rejects empty source-rectangle objects.
Game-loader integration remains separate work. No dependencies or build requirements change.

See [File formats](../../Mosaic/docs/FILE_FORMATS.md#sequences).


## Mosaic named sprite sequences

Date: 2026-11-22. Status: Accepted. Version support and frame-dimension naming
are superseded by [Mosaic sprite sequence size](#mosaic-sprite-sequence-size).

Version 23 retains the `propAssets` key but makes its entries named sprite
sequences. A sequence's name identifies it independently of its texture path.
Multiple entries can share one decoded texture, with distinct source rectangles,
frame dimensions, pivots, scales, tints, and collision rectangles. Names are unique
and fit the game's 63-byte resource-name capacity. Omitted names use filename
stems and become explicit on save. Collisions fail instead of silently renaming.

`srcRect` selects a sequence region. Optional `dim: { w, h }` describes one frame.
Omission means one frame covering the resolved source rectangle. This preserves
cropped static props. Frames advance across rows and then down, ignoring incomplete
edge rows or columns, matching the sequence traversal in C++. Mosaic displays
frame zero only and uses its geometry for picking, previews, selection, and
collision overlays. `tint: { r, g, b, a }` multiplies color and alpha, defaulting
to white. Source textures remain shared and immutable, with tinted preview images
cached per entry. History retains entry metadata and shared image lifetimes.

The catalog keeps saved order so existing numeric prop references remain stable.
Automatic discovery stays under `assets/props/`. Explicit sequence references may
point anywhere under the project's `assets/`, and the loader fetches each distinct
sequence texture once. Missing images still fail loading. There is no fallback
to assets outside the project or automatic copying of textures.

Project2 retains its 24 static entries and appends 80 sequences from the seven
`SpriteFrameSequenceDef` arrays in `AnimResources.cpp`. Names and source metadata
are preserved, including hover tint. Its 52 actor textures have not been copied
into the project, so opening it currently fails for missing images. Animation
grouping remains separate work and no `extensions` data is added or changed.

Mosaic reads and writes version 23 only. This supersedes version 22 support and
the unique-texture-path and single-crop geometry rules. C++ files are unchanged:
the game still derives names from filenames, defaults omitted `dim` to texture
size, and does not load this tint field. Game integration remains separate work.
No third-party dependencies or build requirements change.

See [File formats](../../Mosaic/docs/FILE_FORMATS.md#sequences).


## Mosaic sprite sequence size

Date: 2026-11-22. Status: Accepted. Version support is superseded by
[Mosaic sprites and facing sequences](#mosaic-sprites-and-facing-sequences).

Version 24 renames the optional sequence field `dim` to `size`. The serialized
shape remains `{ w, h }`, with positive integer frame dimensions that fit within
the resolved source rectangle. Omission still means one frame covering that
rectangle. Frame order, tint, pivots, collision geometry, and frame-zero previews
retain their existing behavior.

Mosaic reads and writes version 24 only, without migration support or a `dim`
compatibility alias. Project2's 80 explicit dimension fields and format version
are updated while preserving values, catalog order, and placement indices.
This supersedes version support and frame-dimension naming in
[named sprite sequences](#mosaic-named-sprite-sequences).

C++ files are unchanged. The game's `Dim` member and JSON `dim` field remain
separate integration work. No dependencies, licenses, or build requirements change.

See [File formats](../../Mosaic/docs/FILE_FORMATS.md#sequences).


## Mosaic sprites and facing sequences

Date: 2026-11-23. Status: Accepted. Version support, palette membership, and prop
placement references are superseded by [Mosaic explicit prop and actor catalogs](#mosaic-explicit-prop-and-actor-catalogs).

Version 25 renames `propAssets` to `sequences` and adds `sprites`. Each sprite
has a unique name and a nonempty ordered list of sequence names, one per facing
direction. Props reference sprite names through `sprite`, replacing numeric
`index` references. Name references let catalogs be reordered without changing
placements or sprite membership. Sequence and sprite names occupy separate
namespaces, and sequences may be shared by sprites.

The palette offers sprites. Drawing, previews, picking, selection outlines, and
collision overlays use frame zero of the first sequence. Existing prop rotation
still transforms that frame, without choosing another direction. This follows
the game's concept of grouping facing sequences while deferring direction
selection and playback in Mosaic. Size, pivot, scale, tint, and collision
rectangles remain sequence-owned. Sprite defaults and inheritance are future work.

Documents and history snapshots share immutable sprite and sequence definitions
and decoded textures. Loading resolves names to those definitions and rejects
missing references, duplicate names, and empty sprite groups before installation.
Newly discovered images create one sequence and one same-named sprite, preserving
the add-image-and-reload workflow. Name conflicts fail instead of merging groups
or silently renaming definitions.

Project2 keeps its 104 sequence definitions and groups them into 24 static
sprites and seven directional actor sprites. The existing direction order is
preserved, including Caretaker Idle starting with `CT_Idle_337`. The four placed
static props retain their transforms and appearance. Referenced actor textures
are now present, resolving the missing-texture limitation recorded in the
[named sequence decision](#mosaic-named-sprite-sequences).

Mosaic reads and writes version 25 only, without migration support or legacy
field aliases. This supersedes version support in
[sprite sequence size](#mosaic-sprite-sequence-size) and the direct sequence
references in [named sprite sequences](#mosaic-named-sprite-sequences).
The C++ loader and runtime are unchanged. No dependencies, licenses, or build
requirements change.

See [File formats](../../Mosaic/docs/FILE_FORMATS.md#sequences).


## Level-owned audio resources and game-owned playback

Date: 2026-11-25. Status: Accepted.

Gameplay needs audio playback on native and browser targets, with shared clips
whose lifetime follows the loaded level. Playback state has a different lifetime:
a track can finish and be reused while its source clip remains available.

SDL_mixer provides the common playback backend. `Level` owns audio clips, and
`Game` owns an `AudioPlayer` that manages the mixer and reusable playback tracks.
The loading state creates the player before loading clips and transfers it to
`Game` when loading completes. Gameplay requests playback through the player,
and `Game` advances its bookkeeping each frame to reclaim finished tracks.

Entity-owned playback would distribute mixer and track management across actors.
A global audio service would make access independent of `Game`, but would place
its lifetime outside the existing application states. Keeping playback with
`Game` gives those states responsibility for creation, advancement, and teardown,
while keeping shared clip resources with the level.

This separation lets multiple playback requests share a clip and keeps track
reuse in one place. It also requires coordinated lifetimes: actors borrow
level-owned clips, and tracks must be released before their mixer is destroyed.
The player balances mixer initialization after releasing its tracks and mixer.

This extends [entity-owned state and sprite submission](#entity-owned-state-and-sprite-submission)
with audio resource and playback ownership. It follows
[clear responsibility](principles.md#make-it-clear-who-is-responsible) and
[thin abstractions and strong boundaries](principles.md#keep-abstractions-thin-and-boundaries-strong).
See the [runtime boundary](../development.md#runtime-boundary),
[AudioPlayer](../../src/AudioPlayer.h), and [Level](../../src/Level.h).


## Game-owned props and initial population

Date: 2026-11-25. Status: Accepted. Initial-population timing and definition-lifetime
details are superseded by [Title stage and deferred initial population](#title-stage-and-deferred-initial-population).

Props are moving beyond decoration toward gameplay behavior and independent
spawn/despawn lifetimes. Headstones, for example, will spawn lost souls and react
to their collection, while trees need no brain. Keeping live props in `Level`
would split management of gameplay objects across two owners.

`Game` owns live props and actors and interprets initial placement data. `Level`
owns the cell map and shared sprite and audio resources, remaining independent
of game-specific object types. Actors and props borrow those resources and are
destroyed before the level.

`LevelParser` returns a `ParsedLevel` that owns the definitions exposed through
its borrowed `LevelDef` view. Startup retains that data while `LevelLoader`
builds the level resources, then passes it to `Game::Create` to spawn initial
props through the same operation available for later spawning. The definitions
are released when the loading state is replaced by the created game.

We considered keeping props in `Level` and having `Game` request their creation.
That would preserve level-scoped storage, but leave prop and actor management
split as their gameplay responsibilities converge. Game ownership keeps those
responsibilities together, at the cost of retaining and handing off placement
definitions through startup.

Shared ownership rules do not require shared containers or a common base class.
Props and actors currently retain separate storage and implementations. Prop
despawning and brains remain future work.

This supersedes [Level-owned decorative props](#level-owned-decorative-props)
and follows [clear responsibility](principles.md#make-it-clear-who-is-responsible)
and [sharing concepts without requiring shared code](principles.md#share-the-concept-not-necessarily-the-code).
See the [runtime boundary](../development.md#runtime-boundary),
[Game](../../src/Game.h), and [Level](../../src/Level.h).


## Mosaic explicit prop and actor catalogs

Date: 2026-11-26. Status: Accepted. Version support and reference field names are
superseded by [Mosaic placement types and actor classes](#mosaic-placement-types-and-actor-classes).

Sprites are shared visual resources. Listing every sprite in the prop palette
also exposes actor artwork and supporting animations as decoration. Version 26
introduces explicit `propTypes` and `actorTypes` catalogs. Both define a unique
name and a sprite reference. Actor definitions also specify a runtime behavior
`type`. The editor does not interpret that behavior, infer spawn policies, or
classify sprites by filename or sequence count.

The prop palette lists only prop definitions and the actor palette lists only
actor definitions. Each placement references its definition by name and stores
position and rotation. Definitions remain immutable within an editing session,
shared by history snapshots alongside sprite resources. They are authored in JSON
and reloaded. Discovery adds sprite resources without adding palette entries.

The document stores both kinds of placement together so selection, movement,
cancellation, deletion, resize, history, and autosave share the same rules. Props
precede actors in this list. Serialization splits it into `props` and `actors`,
each retaining its own order. The editor draws actor previews above props and
marks actor pivots with green squares. This is an editing convention, not a
runtime rendering requirement. Saved placements contain no runtime entity IDs.

We considered hiding sprites used by actors from an otherwise automatic prop
palette. Explicit catalogs also exclude unused supporting animations and allow
placeable definitions to remain stable when their artwork changes. They require
an explicit JSON definition before a newly discovered image can be placed.

Both checked-in levels are populated once with eight Tombstone actor definitions
and sixteen prop definitions. Existing tombstone placements become actors while
retaining their transforms. Multi-sequence animation sprites remain resources.
The prototype actor catalog is removed from project1's extensions, while its audio
extension is preserved. Other extensions remain opaque.

Mosaic reads and writes version 26 only, without migration support. This
supersedes version 25 support, automatic sprite palette membership, and direct
sprite references on props in [sprites and facing sequences](#mosaic-sprites-and-facing-sequences).
C++ files are unchanged. The current runtime loader expects the old prop layout
and does not consume actor placements, so runtime integration remains necessary.
No dependencies, licenses, toolchains, or build requirements change.

See [File formats](../../Mosaic/docs/FILE_FORMATS.md#placements)
and the [Mosaic guide](../../Mosaic/README.md).


## Mosaic placement types and actor classes

Date: 2026-11-26. Status: Accepted. Version support is superseded by
[Mosaic non-negative tint multipliers](#mosaic-non-negative-tint-multipliers).

Version 27 names both prop and actor placement references `type`. Each resolves
within its corresponding `propTypes` or `actorTypes` catalog. Actor definitions
name their runtime implementation `class`, replacing the previous `type` field.
This separates the configured placeable type from the runtime class shared by
several definitions. Names, sprites, transforms, ordering, and behavior are unchanged.

Mosaic reads and writes version 27 only, with no version 26 migration loader or
legacy field aliases. Both checked-in levels adopt the new field names while
preserving their other data. This supersedes version support and field names in
[explicit prop and actor catalogs](#mosaic-explicit-prop-and-actor-catalogs).
C++ integration remains separate. No dependencies or build requirements change.

See [File formats](../../Mosaic/docs/FILE_FORMATS.md#placements).


## Mosaic non-negative tint multipliers

Date: 2026-11-26. Status: Accepted. Version support is superseded by
[Mosaic instance scale overrides](#mosaic-instance-scale-overrides).

Version 28 accepts finite, non-negative values for every sequence tint component
(`r`, `g`, `b`, and `a`), with no upper limit. Values above 1 amplify channels,
allowing preview pixels to saturate. Keeping the upper limit of 1 would prevent
level authors from expressing these effects through shared sequence metadata.

Loading, document validation, and saving preserve these multipliers. The existing
preview renderer multiplies channels into clamped 8-bit pixel storage, so pixels
saturate at 255 without clamping the stored tint. Omission still means white,
and explicit tint objects still require all four components. Negative and
nonfinite values remain invalid.

Mosaic reads and writes version 28 only, without migration support. Version 27
rejects values above 1, so the accepted format range requires a version bump.
Project1 advances its version while retaining its tint values. This supersedes
version support in [placement types and actor classes](#mosaic-placement-types-and-actor-classes)
and the upper tint bound introduced with [named sprite sequences](#mosaic-named-sprite-sequences).
C++ files, dependencies, and build requirements are unchanged.

See [File formats](../../Mosaic/docs/FILE_FORMATS.md#sequences).


## Mosaic instance scale overrides

Date: 2026-11-26. Status: Accepted. Version support and default scale ownership
are superseded by [Mosaic type-owned scales](#mosaic-type-owned-scales).

Version 29 adds optional absolute `scale` values to prop and actor placements.
Absent values inherit the sprite sequence scale. Explicit values replace it,
including when equal to the current default. Values must be finite and positive.
Preserving absence through snapshots and serialization lets unmodified instances
continue to follow sequence changes. Shared sequence resources remain immutable.

Mosaic uses the effective scale consistently for artwork, picking, culling,
selection bounds, and collision overlays. A single selected prop or actor exposes
corner handles for uniform scaling about its fixed pivot. Multiple selections
cannot scale. Handle size and hit tolerance stay constant in screen pixels.
Each drag is one history transaction, cancellation restores value or absence, and
Reset scale removes the override. Dragging clamps at 0.001 to prevent inversion.

We considered edge dragging, but corner handles communicate proportional scaling
more clearly and separate it from body dragging. Multiplicative instance scale
was rejected in favor of an absolute override with explicit inheritance.

Mosaic reads and writes version 29 only, without migration support. Both checked-in
levels advance their format version while preserving their contents. This supersedes
version support in [non-negative tint multipliers](#mosaic-non-negative-tint-multipliers)
and extends the placement contract in [placement types and actor classes](#mosaic-placement-types-and-actor-classes).
C++ integration remains separate and instance scale overrides are not consumed by
the runtime. Dependencies, licenses, and build requirements do not change.

See [File formats](../../Mosaic/docs/FILE_FORMATS.md#placements)
and the [Mosaic guide](../../Mosaic/README.md).


## Mosaic type-owned scales

Date: 2026-11-26. Status: Accepted.

Version 30 moves default scale from sprite sequences to `propTypes` and
`actorTypes`. Every definition requires a finite positive numeric `scale`.
Sequences remain shared visual resources, allowing several types to use the same
sprite at different sizes. Keeping scale on sequences would couple those types'
world sizes to their shared artwork.

An absent instance override inherits its type's scale. Explicit overrides remain
absolute values, and reset removes the override. Placement previews, drawing,
picking, culling, selection, and collision overlays use the same effective scale.
Type definitions remain immutable and shared by document snapshots.

Mosaic reads and writes version 30 only, without migration support. Both sample
levels advance their version and remove sequence scales. Project1 preserves its
authored type scales, while project2 transfers its previous displayed defaults
to the type definitions. This supersedes the version support and sequence-owned
default in [instance scale overrides](#mosaic-instance-scale-overrides).
The C++ runtime already uses type defaults and absolute instance overrides, and
requires no changes for this Mosaic update. Dependencies and build requirements
are unchanged.

See [File formats](../../Mosaic/docs/FILE_FORMATS.md#placements).

## Deferred entity changes and borrowed registries

Date: 2026-11-27. Status: Accepted. Initial-population timing is superseded by
[Title stage and deferred initial population](#title-stage-and-deferred-initial-population).
Storage and relocation details are superseded by [Stable entity pools](#stable-entity-pools).

Entities can request spawns while `Game` is advancing other entities. Applying
those changes immediately would couple iteration to changes in live storage.
Separate loops for every entity type also repeat ticking and rendering dispatch.

`Game` retains ownership in separate typed containers and queues constructed
entities until the start of the next `Game::Tick`. It commits spawns, then
despawns, before running any fixed simulation steps. Initial props and actors
are queued during `Game::Create`, and the caretaker is queued during `Begin`.
A successful spawn request returns an ID for a queued entity, before it is live.

Borrowed, type-erased render and tick registries provide uniform iteration over
the live entities. The typed containers must preserve registered addresses.
Despawn removes the entity's registry entries before destruction. When removal
moves the last entity into the vacated slot, its registry entries must be rebound
to its new address before the old slot is destroyed.

Keeping per-type loops would avoid borrowed registries but repeat dispatch as
entity types grow. A shared entity base class would provide uniform dispatch
through inheritance. Borrowed wrappers preserve the separate concrete types and
their ownership, at the cost of explicit registration and relocation bookkeeping.
Deferred changes keep iteration stable, but requests made during simulation wait
until the next frame, even when the current frame runs several simulation steps.

This extends [Game-owned props and initial population](#game-owned-props-and-initial-population)
with deferred activation and follows [clear responsibility](principles.md#make-it-clear-who-is-responsible).
See the [runtime boundary](../development.md#runtime-boundary) and
[Game](../../src/Game.h).

## GitHub Pages deployment and sibling worktrees

Date: 2026-11-28. Status: Accepted. Release-only staging superseded by
[Debug and Release staging](#debug-and-release-staging).

Source lives on `main`. GitHub Pages publishes Release files from `gh-pages`.
Sibling worktrees keep both branches available without mixing generated files
into source history. Relative worktree links support different host and
container paths.

`stage-pages` prepares the deployment files. Committing and pushing remain
separate steps so changes can be reviewed before publication.

See [worktree setup](../development.md#source-and-deployment-worktrees) and
[staging and publication](../development.md#stage-a-github-pages-deployment).

## Browser cache invalidation

Date: 2026-11-28. Status: Accepted.

Each web build and deployment generates `version.txt`. The HTML checks it
before startup and adds the version to page and resource URLs, preventing
reuse of files from an earlier build.

Development and deployment use the same process. JavaScript handles
versioning so C++ paths remain unchanged.

See [browser cache behavior](../development.md#browser-cache-behavior).

## Installed Emscripten toolchain

Date: 2026-11-28. Status: Accepted.

Web builds use the development environment's installed Emscripten and its supplied
CMake toolchain file. This removes project-maintained SDK downloads and tool
configuration. The development environment owns the compiler version and its
dependencies.

See [web toolchain setup](../development.md#web-toolchain).

## Debug and Release staging

Date: 2026-11-29. Status: Accepted.

`stage-pages` supports both Debug and Release so either configuration can be
tested on GitHub Pages using the same deployment process.

See [staging and publication](../development.md#stage-a-github-pages-deployment).

## Level-owned fonts and renderer text generation

Date: 2026-11-29. Status: Accepted.

`Level` owns font resources loaded from application-owned level extensions.
`Font` manages the loaded font and its backing storage. `Renderer` converts
text into GPU textures using SDL_ttf, keeping GPU resource creation with the
rendering system.

Generated text uses single-image sprites so it can share sprite submission
and rendering. The caller owns these sprites and controls their lifetime
independently of the font resource.

See [fonts and text](../development.md#fonts-and-text),
[Font](../../src/Font.h), [Renderer](../../src/Renderer.h), and
[Sprite](../../src/Sprite.h).

## Title stage and deferred initial population

Date: 2026-11-30. Status: Accepted. Definition ownership is superseded by
[Parsed level ownership through initial population](#parsed-level-ownership-through-initial-population).

`Game` retains copies of type and placement definitions so initial population can
wait until the player dismisses the title screen. Entering gameplay queues the
caretaker, props, and actors. The next running tick commits them before simulation
advances.

This supersedes the initial-population timing and definition-lifetime details in
[Game-owned props and initial population](#game-owned-props-and-initial-population)
and [Deferred entity changes and borrowed registries](#deferred-entity-changes-and-borrowed-registries).
Entity ownership and borrowed-registry rules remain unchanged.

## Stable entity pools

Date: 2026-11-30. Status: Accepted.

`Game` owns entities in fixed-capacity typed pools. Spawn requests construct
entities in pool storage and queue pointers for registration at the next running
tick. Pending entities count toward pool capacity.

Entity addresses remain stable until destruction, so removing another entity
requires no relocation or registry rebinding. This supersedes the storage and
relocation portions of
[Deferred entity changes and borrowed registries](#deferred-entity-changes-and-borrowed-registries),
while preserving deferred activation and game ownership.


## Mosaic multiple level files

Date: 2026-11-30. Status: Accepted.

Projects share an asset directory across complete, independent level documents
named `level.json` or `level` followed by digits and `.json`. The chooser requires
an explicit level selection when several exist. The active filename determines
loading, reloading, and saving. Switching flushes pending saves and validates the
candidate before replacing the document and clearing history, preserving the
current level on save or load failure. Existing directory listings supply the
choices without a project manifest or a new JSON format version.

This supersedes the single-file restriction in
[Mosaic project folders and HTTP persistence](#mosaic-project-folders-and-http-persistence).
See [level file selection](../../Mosaic/docs/PROJECT_IO.md#level-file-selection).


## Mosaic single project

Date: 2026-11-30. Status: Accepted.

Mosaic serves one project directory selected at server startup through
`--project-root`, defaulting to `projects/GraveyardShift`, at `/project/`.
The editor offers Open Level and Reload Level, with no project listing or
switching. This keeps the interface focused on editing multiple levels that
share one asset root. It supersedes the multi-project discovery and routing in
[project folders and HTTP persistence](#mosaic-project-folders-and-http-persistence).
The level format and save lifecycle are unchanged.

See the [Mosaic guide](../../Mosaic/README.md) and
[HTTP contract](../../Mosaic/docs/PROJECT_IO.md#http-contract).

## Parsed level ownership through initial population

Date: 2026-11-30. Status: Accepted.

`Game` owns `ParsedLevel` through the title screen and releases it after successful
initial population. This keeps the borrowed `LevelDef` views valid until spawning
finishes.

See the [runtime boundary](../development.md#runtime-boundary).

## Game-owned level loading

Date: 2026-12-01. Status: Superseded by
[Game-owned level fetching, parsing, and loading](#game-owned-level-fetching-parsing-and-loading).

`App` handles platform setup and fetching and parsing the level definition.
`Game` owns resource loading and the transition into the title screen. Keeping
loading progression and gameplay stages under one owner makes `Game` responsible
for deciding when its resources are ready for use.

This follows [clear responsibility](principles.md#make-it-clear-who-is-responsible)
and the [cooperative task pattern](patterns.md#cooperative-tasks). See the
[runtime boundary](../development.md#runtime-boundary).

## Game-owned level fetching, parsing, and loading

Date: 2026-12-01. Status: Accepted.

`Game` owns level fetching, parsing, resource loading, and the transition into
the title screen. `App` owns platform setup and advances the game. Keeping the
complete level preparation sequence in `Game` gives one owner responsibility
for progression, failures, and readiness.

This supersedes [Game-owned level loading](#game-owned-level-loading) and follows
the [cooperative task pattern](patterns.md#cooperative-tasks). See the
[runtime boundary](../development.md#runtime-boundary).


## Explicit sprite catalogs for existing Mosaic levels

Date: 2026-12-01. Status: Accepted.

Existing levels load only textures referenced by their saved sequences and preserve
saved sequence and sprite catalogs without appending unreferenced images. This
supersedes automatic sprite discovery on existing-level loads so unused assets
cannot cause name conflicts, exceed catalog limits, or enter later saves. Each
unique referenced texture is fetched and decoded once. Missing referenced assets
and invalid catalogs still fail loading. New levels without JSON retain recursive
prop discovery, and terrain and mask discovery remains unchanged.

This changes the editor's asset discovery policy, not the serialized layout or
interpretation of saved entries. The format remains version 30. See
[Project I/O](../../Mosaic/docs/PROJECT_IO.md#asset-discovery) for loading behavior
and [File formats](../../Mosaic/docs/FILE_FORMATS.md#sequences) for sequence fields.


## Mosaic pivots outside sprite frames

Date: 2026-12-01. Status: Accepted.

Version 31 accepts any finite sequence pivot component, including negative values
and values above 1. Coordinates remain relative to one frame, with `(0, 0)` at
the upper-left and `(1, 1)` at the lower-right. This lets artwork use anchors
outside its frame without changing rendering or placement transforms.

Mosaic reads and writes version 31 only, without migration support. This
supersedes version 30 support in [Mosaic type-owned scales](#mosaic-type-owned-scales)
and the previous 0–1 pivot restriction. See
[sequence fields](../../Mosaic/docs/FILE_FORMATS.md#sequences).
