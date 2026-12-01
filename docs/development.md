# Development guide

Build and run the game on **macOS** or in the **browser**. Native Windows and
Linux support is planned. Mosaic, the level editor, has a separate build.

Run commands from the source repository root (`main/`).

- [First run](#first-run): prerequisites, game builds, and Mosaic
- [Daily workflow](#daily-workflow): VS Code, debugging, and assets
- [Deploy](#stage-a-github-pages-deployment): stage and publish to GitHub Pages
- [Troubleshooting](#troubleshooting): analysis, toolchains, and browser caching
- [Project reference](#project-reference): build structure and runtime entry points

## First run

### Prerequisites

Install the tools for your target and make them available on `PATH`, including
in VS Code's environment.

| Tool | Needed for |
| --- | --- |
| Git | Checkout and pinned submodules |
| CMake 3.27+ and Ninja | All builds |
| Emscripten | Browser builds, with `EMSDK` set as described under [Web toolchain](#web-toolchain) |
| Python 3 | Web compiler and local game server (3.9+ for Mosaic) |
| clang-tidy | Game builds, enabled by default |
| Xcode Command Line Tools with C++23-capable Apple Clang | Native macOS builds (`xcode-select --install`) |
| Google Chrome | Configured browser debugging |

Initialize the dependencies once after cloning:

```sh
git submodule update --init --recursive
```

The first game configure may download Dawn dependencies. Mosaic provisions Deno.
Allow network access for initial setup. Install Emscripten before configuring a
browser build.

### Browser

```sh
cmake -S . -B build/web -G "Ninja Multi-Config" -DCMAKE_TOOLCHAIN_FILE="$EMSDK/cmake/Modules/Platform/Emscripten.cmake"
cmake --build build/web --config Debug
python3 HttpServer.py
```

Open **http://localhost:8000/**. Leave the server running between builds and
reload the page after rebuilding. Stop it with **Ctrl+C**.

For Release, run `cmake --build build/web --config Release`.
**Debug and Release overwrite the same web output** in
`projects/GraveyardShift`. Build the configuration you want to run, and do not
build both concurrently. Serve the files over HTTP, not by opening `index.html`
directly.

### macOS

```sh
cmake -S . -B build/native/mac -G "Ninja Multi-Config"
cmake --build build/native/mac --config Debug
(cd projects/GraveyardShift && ../../build/native/mac/Debug/gameoff2026)
```

The working directory must be `projects/GraveyardShift` so assets resolve.
The subshell above leaves your terminal at the repository root afterward.
For Release, replace `Debug` in both the build command and executable path.
The output is a host-architecture executable, without app-bundle packaging.

### Mosaic

```sh
cmake -S Mosaic -B Mosaic/build -G Ninja
cmake --build Mosaic/build
python3 Mosaic/server.py --project-root projects/GraveyardShift
```

Build Mosaic before starting the server, which serves the generated files in
`Mosaic/build/dist`. CMake provisions Deno automatically.

Open **http://localhost:8001/**. If port 8001 is already in use, add
`--port 8002` to the Mosaic command and open http://localhost:8002/ instead.

Run the application and HTTP server tests with:

```sh
cmake --build Mosaic/build --target check
```

See the [Mosaic user guide](../Mosaic/README.md) for editing and saving levels.

## Daily workflow

### Configure, build, and debug

Open the source checkout in VS Code. Install the recommended extensions from
[.vscode/extensions.json](../.vscode/extensions.json):

| Extension | Purpose |
| --- | --- |
| CMake Tools (`ms-vscode.cmake-tools`) | Configure and build |
| clangd (`llvm-vs-code-extensions.vscode-clangd`) | C++ completion and diagnostics |
| CodeLLDB (`vadimcn.vscode-lldb`) | macOS debugging |
| WebAssembly DWARF Debugging (`ms-vscode.wasm-dwarf-debugging`) | C++ browser breakpoints |

The C/C++ Extension Pack is optional. The workspace uses clangd for IntelliSense.
Ensure the clangd executable is installed as well as its extension.

Start VS Code from the development environment so CMake Tools and clangd inherit
`EMSDK` and the tools on `PATH`. Opening a terminal inside VS Code does not change
the environment of its already-running extensions.

1. Run **CMake: Select a Kit** and **CMake: Select Variant** using the table below.
2. Run **CMake: Configure**, then **CMake: Build**.
3. For Web, start `python3 HttpServer.py` in a terminal.
4. Select the launch configuration in **Run and Debug**, then press **F5**.

| Target | Kit | Variant | Launch configuration |
| --- | --- | --- | --- |
| macOS | [Unspecified] | macOS Debug or Release | Game (LLDB, macOS) |
| Browser | [Unspecified] | Web Debug or Release | Game (Browser) |

Use **[Unspecified]** for both platforms. Set `CC` and `CXX` in the development
environment to select the native compiler. The Web toolchain selects Emscripten.
Selecting an explicit compiler kit can override the Web compiler during
reconfiguration.

For macOS, select `gameoff2026` as the CMake launch target. The debugger sets
the asset working directory automatically. For browser C++ breakpoints, build
**Web Debug** and restart the debug session after installing the DWARF extension.

**F5 does not build the game or start the server.** After code changes, build
again and restart debugging. After switching platforms, select the matching kit
and variant, then configure again. Debug and Release share each platform's build
directory, so switching configurations needs no clean rebuild.

### Asset locations

The game loads `level1.json` and `level2.json` from `projects/GraveyardShift`,
sharing that project's `assets/` directory.
Native runs resolve paths from their working directory. The game server serves
that project at `/`, independently of the directory from which it was started.

Mosaic serves one configured project under `/project/`. The server defaults to
`projects/GraveyardShift`. Use **Open Level** to select a level file and **Reload Level** to pick
up external level or asset changes. Asset edits need no build. The game build
does not copy assets or embed them in WebAssembly. Keep `level1.json`, `level2.json`, and
`assets/` beside `index.html` when hosting, including in a subdirectory.

Use the [file format reference](../Mosaic/docs/FILE_FORMATS.md) for level JSON,
sprite definitions, and [Project I/O](../Mosaic/docs/PROJECT_IO.md) for HTTP
persistence rules.

## Stage a GitHub Pages deployment

Set up the [deployment worktree](#source-and-deployment-worktrees) once, then
run from the source checkout:

```sh
cmake --build build/web --config Release --target stage-pages
git -C ../gh-pages status
git -C ../gh-pages diff --stat
```

Use `--config Debug` instead to stage a Debug build.

`stage-pages` builds the selected configuration and copies the web output, level, assets,
and license files to `../gh-pages`. It **replaces the deployed `assets/`
directory**, writes `.nojekyll`, and generates a fresh `version.txt`. It preserves
the worktree's `.git` file. Staging does not commit or publish, and can include
uncommitted source and asset changes.

Review all deployment changes before committing, including any that were
already present:

```sh
git -C ../gh-pages add -A
git -C ../gh-pages commit -m "Deploy game"
git -C ../gh-pages push origin gh-pages
```

In GitHub **Settings → Pages**, select **Deploy from a branch**, branch
`gh-pages`, and `/ (root)`. After deployment succeeds, open the published URL.
Check that its `v` parameter matches the staged `version.txt` and that JavaScript,
WebAssembly, and asset requests carry the same value in the Network panel.

To stage from VS Code, select Web Debug or Web Release, configure, set the build target to
`stage-pages`, and build. Switch the target back to `gameoff2026` afterward.
Both configurations stage into the same `gh-pages` directory.

### Source and deployment worktrees

Keep the worktrees beside each other, with separate changes and commits:

```text
project/
  main/       Source and local build outputs
  gh-pages/   Published files
```

Use Git 2.48+ for relative worktree links. From `main/`, create the sibling
worktree if it does not already exist:

```sh
git fetch origin
git worktree add --relative-paths ../gh-pages gh-pages
```

If the branch exists only on the remote, use
`git worktree add --relative-paths --track -b gh-pages ../gh-pages origin/gh-pages`
for the second command. Do not run these commands over an existing directory.
To convert an existing worktree to relative links:

```sh
git worktree repair --relative-paths ../gh-pages
git worktree list
git -C ../gh-pages status
```

You can add `gh-pages/` to the VS Code window with **File → Add Folder to Workspace…**.
See the [deployment decision](architecture/decisions.md#github-pages-deployment-and-sibling-worktrees)
for the rationale.

## Troubleshooting

### Compiler policy and analysis

Game code uses C++23, without compiler extensions, exceptions, or RTTI.
Compiler warnings and clang-tidy diagnostics are treated as errors. Follow the
[coding conventions](architecture/conventions.md). Optional command-line
formatting requires clang-format 21+ and uses the checked-in `.clang-format`.

| Problem | Action |
| --- | --- |
| Configure cannot find clang-tidy | Put a compatible `clang-tidy` executable on `PATH`. The clangd extension does not supply it. |
| Need to disable build-time analysis | Configure with `-DENABLE_CLANG_TIDY=OFF`. VS Code's Web variant explicitly sets it to `ON`, so that workflow also needs its variant setting changed. |
| Old cache has analysis disabled | Configure with `-DENABLE_CLANG_TIDY=ON`. |
| Editor reports wrong platform headers | Configure through CMake Tools to refresh `build/compile_commands.json`, then run **clangd: Restart language server**. Check **Output → clangd** for driver-query failures. |
| Configured only from the command line | Copy the platform's `compile_commands.json` to `build/compile_commands.json` for clangd. CMake Tools normally does this automatically. |
| Changed toolchains or moved the checkout | Use a fresh build directory. Do not share CMake caches between machines or filesystem locations. |

### Web toolchain

Web builds use the installed Emscripten toolchain. Set `EMSDK` to the directory
containing `em++` and `cmake/Modules/Platform/Emscripten.cmake`. For the Nix
`emscripten` package, this is `${pkgs.emscripten}/share/emscripten` in the shell
definition. The development environment determines the compiler version.

CMake uses Emscripten's supplied toolchain file. clang-tidy uses the sysroot
reported by that toolchain, and clangd queries `$EMSDK/em++` for system headers.

After changing Emscripten installations, select the Web variant and run
**CMake: Delete Cache and Reconfigure** in VS Code. Old downloads under
`build/toolchains` are no longer used and can be removed.

### Browser cache behavior

Each game build generates a new `version.txt`, even without relinking. The page
checks it at startup and adds its value as `v` to the page and resource URLs.
Staging generates a separate deployment token, including for asset-only changes.

- **Build failed:** fix it and rebuild before running. The version may have
  changed before the failure.
- **Local assets look stale:** reload the page. `HttpServer.py` requires cache
  revalidation. Other servers need equivalent headers or a rebuild for a new token.
- **Missing `version.txt`:** rebuild locally or stage and publish the complete
  deployment. The page offers to continue without cache versioning on a 404.
  Other fetch failures stop startup with an error.

Updates are checked on page load. Reload an already-running game to pick them
up. See the [cache decision](architecture/decisions.md#browser-cache-invalidation)
and [HTML shell](../web/index.html) for implementation details.

## Project reference

### Build structure

| Target | Build directory | Output |
| --- | --- | --- |
| macOS game | `build/native/mac` | `Debug/gameoff2026` or `Release/gameoff2026` within the build directory |
| Browser game | `build/web` | `projects/GraveyardShift/index.{html,js,wasm}` and `version.txt` |
| Mosaic | `Mosaic/build` | `Mosaic/build/dist` |

Game builds use Ninja Multi-Config with separate native and web caches.
[CMakeLists.txt](../CMakeLists.txt) defines the `gameoff2026` target, compiler
policy, and dependency options. Pinned submodules supply SDL, SDL_mixer, SDL_ttf,
stb, jsmn, Dawn, and GLM. Audio supports WAV, MP3, and Ogg Vorbis through bundled
decoders. SDL_ttf is pinned to 3.2.2 and linked statically with its bundled
FreeType dependency. HarfBuzz shaping, SVG color emoji, samples, and SDL_ttf
installation and packaging are disabled. FreeType's external zlib, bzip2, PNG,
Brotli, and HarfBuzz dependencies are disabled. Initialize nested dependencies
with `git submodule update --init --recursive`.
Include [ThirdPartyLicenses.txt](../ThirdPartyLicenses.txt) in distributions.

### Runtime boundary

SDL handles windows, input, and application callbacks. WebGPU renders, and
SDL_mixer plays audio. [`App`](../src/main.cpp) initializes platform services,
creates the renderer and audio player, and transfers their ownership to
[`Game`](../src/Game.cpp). Game owns level fetching, parsing, resource loading,
entities, and simulation.
The browser is single-threaded.

`Game::Begin` starts fetching the level definition. Subsequent ticks advance
parsing and resource loading. After each level loads, Game creates the input
prompt and queues ambient audio. `App` renders the level only once it is loaded.
A tick failure stops the game and propagates to `App`, which exits.

The title screen appears only for the first loaded level and clears input
accumulated during loading. A key or mouse button press advances to the pre-match
screen. Subsequent levels enter the pre-match screen directly. It displays the
level number for two seconds, fading during the final second, then starts
gameplay. Game retains the parsed level until initial entities are successfully
queued and gameplay labels are created, then releases it. Simulation advances
in fixed 1/60-second steps.

Entering gameplay queues the caretaker and initial level placements. The next
running tick commits those spawns before advancing simulation. Placements select
entries in `propTypes` and `actorTypes`. Actor placements currently support the
`Tombstone` class. Unsupported classes are logged and skipped. Missing definitions
or failures to create supported entities stop the application when gameplay starts.

Gameplay ends when the match timer expires or all souls have been saved. Saving
the final soul freezes the match timer and starts a 1.5-second delay before the
post-match screen appears. When time expires, collection and drop-off stop
immediately. Simulation continues for three seconds so the remaining lost souls
can play their flame animations before the post-match screen appears.

In debug builds, F2 ends gameplay and opens the post-match screen. A key or mouse
button press there loads the next level, wrapping to the first after the last
level. The transition despawns the previous level's entities before releasing
its resources.

For ownership and lifecycle details, see the decisions on
[level loading](architecture/decisions.md#game-owned-level-fetching-parsing-and-loading),
[entity state](architecture/decisions.md#entity-owned-state-and-sprite-submission),
[initial population](architecture/decisions.md#game-owned-props-and-initial-population),
[deferred entity changes](architecture/decisions.md#deferred-entity-changes-and-borrowed-registries),
[title stage](architecture/decisions.md#title-stage-and-deferred-initial-population),
and [audio ownership](architecture/decisions.md#level-owned-audio-resources-and-game-owned-playback).

### Fonts and text

Declare font resources in each level JSON file under `extensions.fonts`:

```json
{
  "extensions": {
    "fonts": [
      {
        "name": "Eater",
        "filePath": "/assets/fonts/Eater/Eater-Regular.ttf"
      },
      {
        "name": "Henny_Penny",
        "filePath": "/assets/fonts/Henny_Penny/HennyPenny-Regular.ttf"
      }
    ]
  }
}
```

Each entry requires a resource name and file path. Paths resolve within the
project, following the same rules as other assets. Mosaic preserves these
definitions as opaque extension data.

The parser allows fonts to be omitted, but the game requires `Eater` for the
title and input prompt on the title screen, and `Henny_Penny` for the score and
score popups when entering gameplay. A missing `Eater` resource prevents entry
to the title screen. A missing `Henny_Penny` resource prevents entry to gameplay.
Failure to load a declared font prevents startup.

`Level` owns loaded fonts. `Renderer::RenderText()` uses SDL_ttf to produce a
texture, which can be used to create a single-image sprite. `Game` owns the
generated title, input prompt, score, and score popup sprites. Score popup
entities own instances that borrow the shared score popup sprite.

See [font ownership and text rendering](architecture/decisions.md#level-owned-fonts-and-renderer-text-generation).

## Maintaining this guide

Keep build, run, debug, and deployment instructions here. Link to source for
implementation details, the [format reference](../Mosaic/docs/FILE_FORMATS.md)
for serialized data, and [architecture](architecture/README.md) for design rules
and decisions. Update commands and constraints when the workflow changes.
