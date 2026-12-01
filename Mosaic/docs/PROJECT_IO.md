# Mosaic project I/O

| Reference | Covers |
| --- | --- |
| [File formats](FILE_FORMATS.md) | Saved JSON and validation |
| [Rendering](RENDERING.md) | Versioned sampling, masks, and transforms |
| [Editor behavior](EDITOR_BEHAVIOR.md) | Tools, selection, resizing, and history |
| [Project I/O](PROJECT_IO.md) | Discovery, level selection, HTTP, and saves |

## Project root

The server serves one directory selected by `--project-root` (default
`projects/GraveyardShift`), exposed to the editor at `/project/`:

```text
project-name/
  level.json
  assets/tiles/**/*.png
  assets/masks/*.png
  assets/props/**/*.png  # optional
```

PNG, JPEG, and WebP images are discovered recursively under `assets/tiles/`.
New levels without a JSON file also discover images recursively under
`assets/props/`, including files directly in that root. Existing levels load only
the sprite textures referenced by their saved sequences. Masks are discovered
only directly inside `assets/masks/`. The tile tree and mask folder must each
contain at least one usable image.
Without any level files, Mosaic opens an empty `level.json` level with an unmasked base and one
overlay. Save creates the JSON file. Images are never written by the editor.

## Asset discovery

Existing levels preserve their saved sequence and sprite catalogs without appending
unreferenced images. Only textures referenced by `sequences[].texPath` are fetched
and decoded. Saved sequence names, source rectangles, optional dimensions, tints,
pivots, collision rectangles, sprite groups, and type scales are preserved.
Add sequence, sprite, and type definitions in JSON and reload to use another image.
Unused images cannot introduce name conflicts or exceed these catalogs' limits.
Missing referenced images, duplicate names, invalid references, and invalid settings
still fail loading before replacing the current document.

For a new level without a JSON file, prop images are discovered in sorted encoded
resource URL order. Each image gets one sequence and one same-named sprite, using
the filename stem, full texture, omitted `size`, white tint, pivot `(0.5, 0.5)`,
and no collision rectangles. Name conflicts and catalog limits still apply to
this initial discovery. Discovery does not add prop or actor type definitions.

Terrain and mask discovery applies to both existing and new levels. Compatible
sheets append in sorted encoded resource URL order without changing existing
indices or occupancy. Newly discovered terrain textures must match the shared
dimensions. Adding mask sheets changes random selection because the sheet count
participates in the algorithm. Fixed mask selection is unaffected.

## Level file selection

A project may contain `level.json` and numbered files matching `level[0-9]+.json`
at its root. All levels resolve asset paths against the same project directory.
Each file remains a complete version-30 document with its own catalogs and editor
state. The format and version do not change.

The Open Level chooser lists available level files in numeric filename order. A
single file is selected automatically. Multiple files require explicit selection,
with no priority for `level.json`. If no level files exist, the chooser offers a
new `level.json`. The editor has no project discovery or switching interface.

## HTTP contract

The app reads ordinary HTML directory listings with GET `/project/` for level
files and `/project/assets/tiles/`, `/project/assets/masks/`, and
`/project/assets/props/` for images when creating a new level. Existing levels
use the tile and mask listings but do not request prop directory listings. Directory URLs return listings even when an
`index.html` exists. Explicit file URLs still serve those files.
A 404 for the optional props directory means an empty discovered prop catalog.
Other errors fail loading. Discovered subfolders must be readable, including
under the optional props root. A saved prop catalog still requires its referenced
images. Each listing accepts only immediate child links on the same origin.
The browser walks child directories for tiles and, for new levels, props, fetching each listing
once, and keeps mask discovery flat. It GETs images and the selected level file through their
resource URLs, encoding each path segment separately. A 404 permits a new document only when opening the new `level.json` offered for
a project with no level files. Missing selected files and reloads fail.
Other failures are reported. Reload bypasses cached listings and images.
After reading the selected level file, the client fetches only explicitly referenced
sequence textures anywhere under that project's `assets/` directory. Paths retain
literal filename characters and are encoded by segment for HTTP requests.
Traversal and paths outside `assets/` are rejected. Each distinct sequence texture
is decoded once per project load, including when multiple entries reference it.
Missing referenced textures fail loading before installation. Project2 includes
its referenced actor textures. No repository-level fallback or placeholder images
are used.

Save sends the complete JSON body with PUT `/project/<selected-level-filename>` and
`Content-Type: application/json`. A successful HTTP response marks that revision
saved. The supplied server requires a nonnegative Content-Length without a size cap, restricts writes
to `level.json` or numbered level files directly within the configured project directory,
rejects symlink write targets, and replaces the file after receiving
the complete body. It does not interpret level JSON.

The client serializes writes, snapshots committed edits, and follows edits made
during an active save with another write. Autosave waits 600 ms after a change.
Switching levels or reloading first flushes pending saves.
The selected filename supplies both the load URL and the save target. A candidate
load is validated before replacing the active document and clearing undo history. Failed writes leave the current
level dirty and available for retry. Concurrent editors use last-write-wins.

## Server limits

| Item | Limit |
| --- | --- |
| Level files per project | No explicit count cap |
| Encoded image and level JSON file size | No explicit byte-size cap |
| Concurrent saves | One request at a time, with subsequent edits saved afterward |
| Served projects | One configured project directory per server instance |

Discovery and HTTP restrictions: [project-http.ts](../src/project-http.ts)
and [server.py](../server.py). Saved asset paths follow the
[file format rules](FILE_FORMATS.md#assets-and-limits).
