# Mosaic editor behavior

Saved fields are defined in [File formats](FILE_FORMATS.md). This reference covers
editing and session behavior.

| Reference | Covers |
| --- | --- |
| [File formats](FILE_FORMATS.md) | Saved JSON and validation |
| [Rendering](RENDERING.md) | Versioned sampling, masks, and transforms |
| [Editor behavior](EDITOR_BEHAVIOR.md) | Tools, selection, resizing, and history |
| [Project I/O](PROJECT_IO.md) | Discovery, level selection, HTTP, and saves |

## Placement editing

The document owns prop and actor placements in one list, props followed by actors. Snapshots copy their transforms and share
immutable prop and actor definitions, sprite definitions, sequence definitions, and decoded images. Placement, movement, scaling, scale reset, and deletion are undoable,
with a complete drag forming one action. Escape or pointer cancellation rolls back
a drag. Terrain strokes also roll back on Escape, pointer cancellation, or lost
pointer capture. Losing window focus cancels an active edit. Panning stops and
retains the current view. Saved rotation, sequence source rectangles and pivots, and type scales remain JSON-authored.

### Scaling

When exactly one prop or actor is selected, corner handles start uniform scaling
about its fixed pivot. A corner coinciding with the pivot has no handle. Handles
are ten screen pixels wide with fourteen-pixel hit targets, independent of zoom.
Handle picking precedes body picking, while Shift-click retains selection toggling.
Dragging projects pointer displacement along the original pivot-to-handle vector
and retains the initial grab offset. The drag minimum is 0.001, without flipping.
A click below the three-screen-pixel drag threshold creates no override or undo entry.

### Numeric scale entry

A compact floating row appears on handle press, follows the pointer within the map
viewport, and displays absolute scale and percentage in two fields continuously
during a drag without stealing pointer capture or keyboard focus. Only the live
readouts are rounded to four significant digits. On release both fields use full
numeric precision. The percentage baseline is the effective scale at handle press.
A handle click focuses the absolute field for numeric entry and starts at 100%.
Editing either field updates the other. Absolute entry sets the override directly.
Percentage entry computes `baselineScale * (percentage / 100)` once when applied
and stores the result as an absolute override. The baseline stays fixed while the
control is open, including after a drag, to avoid applying that drag twice. Input and result must be finite and positive.
Enter in either field applies that field as one undoable edit and closes the control.
The row contains only the Abs and % fields and a reset arrow. Reset scale lives here rather than in
the sidebar. Escape cancels an active drag or dismisses unapplied numeric input.
Outside clicks, selection changes, map scrolling, and viewport resizing dismiss
unapplied input.
Multi-selection never permits scaling. Reset scale deletes the override as one
undoable action. Cancellation restores the prior value or absence.

### Selection and picking

Object selection, tool mode, and palette selection are transient editor state
and are not saved or undoable. Instance IDs and the next-ID counter are session-only.
The loader reconstructs IDs in prop array order followed by actor array order. Picking checks scaled, rotated image rectangles
from front to back, including transparent pixels.

Actors have a 16-pixel green square marker with a dark border at their pivot, independent of
zoom and rotation. The marker also appears in the placement preview.

Sprite previews cache tinted frame-zero images per immutable catalog entry while
sharing the decoded source texture. The Show collision rectangles toggle is session-only.

## Terrain editing

Painting sets a cell's occupancy. Erasing clears it. Painting a lower layer
also clears that cell in higher layers. This changes four adjoining junction
patterns, so both previews redraw a 3×3 neighborhood. Changing mask selection
redraws coverage with the new setting. Material changes preserve painted cells.
Undo and redo restore occupancy
and settings, reproducing the corresponding rendering choices.

## Map resizing

Map size is document state. New projects default to 64×64 cells, and the Map
settings control accepts powers of two from 2–512 cells per side. Apply opens a warning dialog with
old and new dimensions, crop/growth behavior, and the numbers of props and actors removed.
Cancel is initially focused. Only confirmation performs the resize.

Resizing keeps the map center fixed. Occupancy stays in top-left row-major
storage. Copy the centered overlap using source offset `(oldSize - overlap) / 2`
and destination offset `(newSize - overlap) / 2` on both axes. Allowed sizes are
all even, so these offsets are whole cells. Growing adds base terrain and empty
overlays equally on all four sides. Shrinking crops equally on all four sides
and removes prop and actor placements whose absolute X or Y exceeds `newSize / 2`. Pivots exactly
on the boundary remain. Retained placement coordinates do not change.

Texture repeats and procedural mask choices still use top-left row/column
indices. Resizing can change their appearance even where occupancy is retained,
and the confirmation dialog explains this. Terrain scale, mask size, and retained
layer IDs stay unchanged. A resize is one autosaved history action. Undo restores
size, occupancy, and removed props and actors from the prior snapshot.

## State and history

There is no editor layer list or separate runtime placement list. The document
owns occupancy. Loading and saving preserve occupancy, catalog order, layer order,
and settings. Layer IDs and the next-ID counter are session-only editor state.
On load, the editor assigns internal IDs in array order and restores selection
from `activeLayer`. They do not participate in rendering. The renderer derives choices without mutating the document. Runtime
consumers can ignore `editor` but must implement the [rendering rules](RENDERING.md).

Undo history is session-only, bounded to 100 actions and an estimated 64 MiB
of map snapshots. Each snapshot owns its occupancy arrays and shares immutable
images. Saves serialize committed occupancy, prop and actor definitions and placements, and rendering settings.

## Session limits

| Item | Limit |
| --- | --- |
| Undo and redo history | 100 retained actions combined and an estimated 64 MiB of snapshots. Old entries are trimmed to meet both budgets |
| Interactive scale drag | Minimum scale 0.001. Scaling requires exactly one selected placement |
| Numeric scale entry | Input and resulting scale must be finite and strictly positive. The drag minimum does not apply |
| Scale drag threshold | Three screen pixels before a drag changes scale |
| Internal layer and placement IDs | Unique, nonnegative JavaScript safe integers, at most `2^53 - 1`. Each next-ID counter must be a safe integer greater than all current IDs |

Implementation: [editor.ts](../src/editor.ts), [main.ts](../src/main.ts),
[history.ts](../src/history.ts), and [project-session.ts](../src/project-session.ts).
