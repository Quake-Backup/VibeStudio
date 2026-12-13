# Build and launch

The Build page compiles your map with SlopStudio's own SlopMap2 and SlopMap3 compilers or the Doom
node builders, and your QuakeC game code with a QuakeC compiler you install, shows each problem where
it happens, and starts the game with the result. This page covers setting up the compilers, running a
build, fixing problems and leaks, and launching a test.

> [!NOTE]
> **Status: Partial.** Build pipelines for Quake, Quake III and Doom maps run SlopMap2, SlopMap3,
> ZDBSP and ZokumBSP and report problems, leaks and outputs. QuakeC progs build with FTEQCC or GMQCC,
> which you install yourself. On 2026-11-26 the FTEQCC loop was checked by hand against a real FTEQCC
> (a Linux build run through WSL from Windows): its version, the progs file its `progs.src` names, and
> its error and warning lines with file, line and message. A native Windows FTEQCC, GMQCC and FrikQCC
> have only been tried with a stand-in compiler. SlopStudio does not include the
> compiler programs yet, and only a few compiler and game combinations have been tested end to end.
> On 2026-10-08 SlopMap2 and SlopMap3 passed SlopStudio's Quake, Quake II and Quake III prepared-build
> tests on Windows; other platforms, games and the older stock-compiler tests are still to be repeated.
> Doom 3, Quake 4, Prey and The Dark Mod maps build with the game's own dmap; that path has only been
> tested against a stand-in program, never a real game.

## Install the compilers

SlopStudio runs four compilers. SlopMap2 and SlopMap3 are SlopStudio's own, developed as part of the
project: SlopMap2 is derived from ericw-tools and SlopMap3 continues q3map2 from NetRadiant Custom.
ZDBSP and ZokumBSP are external projects. The source code of all four is kept with the SlopStudio
source, but SlopStudio builds do not include the compiler programs yet: build or download the ones
you need from their own projects.

| Compiler | Used for | Programs |
| --- | --- | --- |
| [SlopMap2](https://github.com/themuffinator/VibeyMapTools) | Quake and Quake II maps | `slopmap2-bsp`, `slopmap2-vis`, `slopmap2-light` |
| [SlopMap3](https://github.com/themuffinator/q3mapx) | Quake III-family maps | `slopmap3` |
| [ZDBSP](https://github.com/rheit/zdbsp) | Doom-family nodes | `zdbsp` |
| [ZokumBSP](https://github.com/zokum-no/zokumbsp) | Doom-family nodes, blockmap and reject | `zokumbsp` |
| The game itself | Doom 3, Quake 4, Prey and The Dark Mod maps | the installation's game program, which must include `dmap` |

SlopMap2 releases come as `slopmap2-windows-<version>.zip`, `slopmap2-linux-<version>.tar.gz` and
`slopmap2-macos-<version>.tar.gz`, with every program at the top of the archive. Add the extracted
folder to your PATH or to the project's compiler search paths, and SlopStudio finds the programs.

SlopStudio also finds SlopMap2 and SlopMap3 under their earlier names (`vmt-bsp` and the other
`vmt-` programs, and `q3mapx`), and in their build folders when you build them from the copies in
`external/compilers`. Stock ericw-tools (`qbsp`, `vis`, `light`) and q3map2 are not found
automatically; to use one, choose its program with **Locate…** as described below.

QuakeC game code needs a QuakeC compiler, which SlopStudio neither bundles nor keeps the source of:
install [FTEQCC](https://fteqcc.org) (`fteqcc64` or `fteqcc`) or
[GMQCC](https://github.com/graphitemaster/gmqcc) (`gmqcc`), then put it on your PATH or choose it with
**Locate…**. FrikQCC (`frikqcc`) is listed too; it compiles only a file named `progs.src`, and
SlopStudio never starts it just to read its version.

On Windows a batch file that runs a QuakeC compiler works as the compiler: for example a `fteqcc.cmd`
that runs a Linux FTEQCC through WSL with `wsl.exe /path/to/fteqcc %*`. Choose it with **Locate…**, or
put it on your PATH as `fteqcc.cmd` when there is no `fteqcc.exe`. SlopStudio gives such a script up to
10 seconds to print its version, because WSL can take several seconds to start. WSL runs the compiler in
the same folder, but it does not translate Windows paths in arguments, so let the `progs.src` name the
output rather than giving the pipeline an **Output** path.

## Point SlopStudio at your compilers

Open the Build page (<kbd>Ctrl</kbd>+<kbd>9</kbd>) and choose the **Toolchain** tab. On macOS, press
<kbd>Cmd</kbd> wherever this page says <kbd>Ctrl</kbd>. **Compiler tools** lists every tool with its
**Status** (**Ready** or **Not found**), the **Executable** it runs and where that path comes from in
**Path from**. A tool on your system PATH, or in the project's compiler search paths, is found
automatically. Otherwise:

1. Select the tool.
2. Choose **Locate…** and pick its program.
   **Path from** changes to **Chosen path**, and the path applies to every project.
3. To undo the choice, select the tool and choose **Use Automatic**. After installing a tool, choose
   **Rescan**.

A project manifest can set its own compiler programs and search folders. While that project is open
they win over your choice, and **Path from** shows **Project manifest**; see
[Projects and game installations](projects.md#describe-the-project-with-a-manifest).

**Compiler profiles**, below the tools, lists every single compiler step, such as
**SlopMap2 bsp**, **SlopMap3 light** or **FTEQCC progs**, and whether its tool is ready. **Run Profile**
(<kbd>Ctrl</kbd>+<kbd>R</kbd>) runs the selected step, **Copy CLI**
(<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>C</kbd>) copies a matching `slopstudio --cli compiler run`
command, and **Copy Manifest** copies the step's command manifest. All three use the Build page's
**Input** when the step can take it, else the map open in Levels (for a QuakeC step, the `progs.src`
above the file open in Code), else the first suitable file in the project's source folders, found in the
background without searching version-control, build or `external` folders. A profile's tooltip names the
input it would use, and the Activity task names the one it took. The compiler profile list on the Levels
page's document bar offers only the steps that take the open map, its Doom WAD or its compiled BSP; QuakeC
steps run from this page and from Code.

## Build a map

1. Open the map on the Levels page.
   The **Input** field on the Build page follows the open map. To build another file, type its path
   or choose it with the folder button beside the field. Until a map is chosen, opening a project
   picks a **Pipeline** for the project's game.
2. Choose a **Pipeline**.
3. Choose **Build and Launch** to compile and start the game when the build
   succeeds, or **Run Pipeline** (<kbd>F7</kbd>) to compile only.
   The stages run in order, each feeding the next. **Pipeline Stages** shows
   their progress, the summary card beside the stage list outlines each stage's
   status and output path, and the collapsible **Console & Raw Details** drawer
   below it holds the full command manifest and compiler output (expanded
   automatically on failure). The Activity Center also keeps the newest 20,000
   lines of the log.

If the map has unsaved edits, SlopStudio asks first, because the compilers read the file on disk:
**Save** includes your edits, **Build Saved File** builds what is on disk, and **Cancel** stops.
**Cancel** on the Build header stops a running build after the current stage.

A build started from the window has no time limit: it runs until its tools finish or you cancel it.
If you close SlopStudio while a compile or build is running, it asks first. **Stop and Close** stops
the run and closes the window once it has stopped; **Cancel** leaves both as they are.

| Pipeline | Stages | Input |
| --- | --- | --- |
| **Quake full compile** | QBSP, then VIS and LIGHT (SlopMap2) | `.map` |
| **Quake fast iteration** | QBSP and LIGHT; VIS is skipped | `.map` |
| **Quake BSP only** | QBSP | `.map` |
| **Quake III full compile** | BSP, then VIS and LIGHT (SlopMap3) | `.map` |
| **Quake III BSP only** | BSP | `.map` |
| **External relight (SlopMap2)** | Relight (`-relight`, leaves BSP untouched) | `.bsp` |
| **External relight (SlopMap3)** | Relight (`-relight`, leaves BSP untouched) | `.bsp` |
| **Doom nodes (ZDBSP)** | Nodes | `.wad` |
| **Doom nodes (ZokumBSP)** | Nodes | `.wad` |
| **QuakeC progs (FTEQCC)** | QuakeC | `progs.src` |
| **QuakeC progs (GMQCC)** | QuakeC | `progs.src` |
| **idTech4 dmap** | DMAP, run by the game | `.map` |

While the chosen pipeline compiles maps, **Input** follows the map open in Levels; a QuakeC pipeline
keeps its `progs.src` whatever you open.

### Relight an existing BSP externally

To relight a compiled map without modifying the `.bsp` file (preserving server checksums and demo
compatibility), use the **External relight (SlopMap2)** or **External relight (SlopMap3)** pipeline,
or add `-relight` to **SlopMap2 light** or **SlopMap3 light**.

- **SlopMap2** supports Quake (`bsp29`, `bsp2`, `2psb`), Hexen II (`hexen2`, `bsp2`, `2psb`),
  Half-Life (`hl`), and Quake II (`q2bsp`, `qbism`). Optional switches include `-relight_out <file>`,
  `-entfile <file>` for alternate light, `lightJunior` / `_lightgrid_only`, brush-model (`*1..*N`)
  and custom lightstyle overrides, `-relight_entities` / `-norelight_entities` to include or omit
  runtime entity lighting override lumps, `-onlyents` for an entity-lighting-only override,
  `-bspxhdr` for HDR lightmaps (and HDR lightgrids when `-lightgrid` is enabled), `-bspxlux` for
  deluxemaps, `-world_units_per_luxel <N>` for decoupled lightmaps, `-lightgrid` /
  `-lightgrid_format lightgrids`, and `-relight_allow_new_styles`.
- **SlopMap3** supports every writable profile: Quake III (`IBSP` 46), Return to Castle Wolfenstein
  and Enemy Territory (`IBSP` 47), Quake Live (`IBSP` 47), Jedi Outcast / Jedi Academy / Soldier of
  Fortune II (`RBSP` 1), and Qfusion (`FBSP` 1). Optional switches include `-relightout <file>`,
  `-entfile <file>` (including `lightJunior`, inline brush-model `*1..*N` lighting keys, and
  `_styleNrgbgen` / `_styleNalphagen` waveforms), `-relight_entities`, `-norelight_entities`,
  `-onlyents`, `-lightmapsize <N>`, `-deluxemap`, and `-hdr` (storing both HDR lightmaps and HDR
  lightgrid samples).
- **Optional all-encompassing relight switches (both compilers)**: every extended feature is opt-in
  and omitted unless requested. Use `-relight_compress` for per-lump zlib compression,
  `-relight_indirect` for 1:1 indirect-only (bounce/ambient) lightmaps alongside per-light
  `_relight_bake_mode` (`baked`, `stationary`, `realtime`) and volumetric/cookie hints,
  `-relight_color_pipeline` for colour-space and tone-mapping metadata (`COLOR_PIPELINE`),
  `-relight_atmosphere` for sky, fog and post-processing overrides (`ATMOSPHERE`),
  `-relight_materials` for material emissive/bounce/PBR and mover lightgrid overrides
  (`SURFACE_MATERIALS`, which also adjust emissive and bounce strength during baking),
  `-relight_probes` for compiler-sampled reflection probe irradiance (`REFLECTION_PROBES`),
  `-relight_variant <name>` / `-relight_author <name>` for preset metadata (`METADATA`), or
  `-relight_config <file.json>` to configure any combination in one JSON file.
- Both compilers write a shared, versioned `RLIT` v1.0 `<map>.relight` file (with major/minor and
  minimum-reader version fields, extensible header/directory strides, 64-bit offsets/sizes,
  mandatory vs advisory capability flags, per-lump versioning, and header/payload CRC-32 checks)
  beside the BSP, leave the original `.bsp` untouched, and check the target BSP hash during
  post-run validation. Launch staging and prepared-build packaging copy sibling `.relight` files
  alongside the map, and the Asset Inspector reads `.relight` headers, feature flags,
  compressed/uncompressed lump tables, and JSON override summaries directly.

### Build QuakeC game code

On the Code page, choose **Build** on the toolbar or press <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>B</kbd>
(**Build** > **Build QuakeC Progs**). SlopStudio finds the `progs.src` beside the open file, or in the
nearest folder above it inside the project, and compiles it in the background with the QuakeC pipeline:
the one chosen on the Build page when it takes a `.src` file, else FTEQCC, or GMQCC when only GMQCC is
installed. The Code page stays in front; press <kbd>F4</kbd> to step through the problems, each opened at
its line and column. On the Build page you can also choose the `progs.src` as the **Input** of a QuakeC
pipeline yourself.

The compiler runs in the `progs.src`'s folder, as it expects, and writes the progs file the `progs.src`
names on its first line, such as `../progs.dat`; a newer `progs.src` that starts with a directive names it
with `#output`. FTEQCC also compiles another `.src` file, such as `csprogs.src`, through its `-srcfile`
switch; GMQCC and FrikQCC compile `progs.src` only. **Arguments** of a project pipeline stage take the
compiler's switches, such as `-O2` or `-DDEBUG`.

### Build a Doom 3, Quake 4, Prey or The Dark Mod map

These games have no separate compiler: their own program builds maps with its `dmap` command. The
**idTech4 dmap** pipeline, and **Run Profile** in Levels for an idTech4 map, run the game installation
in use, so choose one on the Workspace page first. Its program must include `dmap`: Doom 3, Quake 4,
Prey, The Dark Mod, dhewm3 and RBDOOM-3-BFG do, but the original Doom 3 BFG Edition program does not.

1. Open the map on the Levels page and choose the **idTech4 dmap** pipeline.
2. Set **Game folder** on **Launch and Test** if the map belongs to a mod; leave it empty for the base game.
3. Choose **Run Pipeline** (<kbd>F7</kbd>).
   The game opens its window, compiles the map and closes again. Leave it to finish, or choose
   **Cancel** on the Build header to stop it.

SlopStudio copies the map, and its `.script` if there is one, into `.slopstudio/dmap` beside the map
and points the game there, so nothing is written into your installation and your own game settings
stay as they are. When the game closes, the `.proc`, `.cm` and `.aas` files it wrote are copied back
beside the map. The game's console log is read into **Problems** and the Activity Center. A map that
leaks writes no `.proc`: the build fails with the leak at the top of **Problems** and its `.lin` leak
line beside the map. Map file names may contain only letters, digits, dots, hyphens and underscores.

### Make the project's own pipelines

With a project open, **Pipelines…** beside the **Pipeline** list, or **Build** > **Build Pipelines…**, keeps
pipelines of your own in the project, as NetRadiant Custom's **Build** > **Customize…** keeps build menu entries.
Choose **Add**: a new pipeline starts with the stages of the pipeline chosen on the Build page. Then:

1. Give it a **Name** (and a **Description** if you like).
2. In **Stages**, clear a stage's check box to turn it off, use **Add Stage**, **Remove Stage**, **Move Up** and
   **Move Down**, and for the selected stage choose its **Compiler**, its **Input** (the map, or the previous
   stage's output) and its **Arguments**, added to the compiler's own. Quotes keep spaces.
3. In **Variables**, add values of your own and use them as `${NAME}` in the arguments.
4. Choose **OK**. The pipelines are saved in the project manifest and appear at the end of **Pipeline**.

Arguments can use these variables, and a switch whose variable is empty is left out with its value:

| Variable | Becomes |
| --- | --- |
| `${MAP}`, `${MAP_DIR}`, `${MAP_NAME}` | The input map, its folder, and its name without the extension |
| `${OUTPUT}` | The file the first stage writes, such as `maps/start.bsp` |
| `${PROJECT_DIR}` | The project folder |
| `${GAME_DIR}`, `${MOD}` | The installation folder, and the **Game folder** on **Launch and Test** |
| `${CPU_COUNT}` | The number of processor threads |

**Preview** shows each stage's command line for the Build page's input, and the stages turned off. An
unknown variable, an unclosed quote, a compiler for another game or a name used twice is named under
the fields and keeps **OK** unavailable. A compiler stage's program comes from the Toolchain settings.

### Run a program of your own in a pipeline

A stage can run a program of your own instead of a compiler: `make` or `cmake --build` for Quake II or
Quake III game code, a game's `game.bat` that runs q3lcc and q3asm, or ZDoom's `acc`. In **Build Pipelines…**,
choose **Custom program (any game)** as the stage's **Compiler**, then fill in:

- **Program**: a path, from the working folder or absolute, or a name found on your PATH, such as `make`.
  **Browse…** picks a file.
- **Working folder**: where it runs, from the project folder or absolute, such as `src`. Leave it empty
  to run in the input's folder, or the project folder when there is no input.
- **Arguments**: its whole command line after the program; nothing is added to it.
- **Files it writes**: one a line, from the working folder. After the run each must exist and not be
  empty; they are registered as build outputs, and the first is what a following stage reads as the
  previous output. Leave it empty when the program writes nothing you want checked.
- **Problem patterns**: optional, one regular expression a line with the named groups `file`, `line`,
  `column`, `level` and `message`, for problem lines the usual gcc, clang and MSVC forms miss, such as
  lcc's `g_cmds.c:88: syntax error; found ...`. A line a pattern matches is an error unless its `level`
  starts with `warn`.

The program, working folder and files take the same `${...}` variables as the arguments, and a
variable that is empty for the run stops it before anything starts. A pipeline whose stages are all
custom programs needs no **Input**. The program runs like a compiler stage: its output streams to the
Activity Center, **Cancel** stops it, its problems go to **Problems** with their files found from its
working folder, and its run is kept as a command manifest. A program that is not one of your configured
compilers asks before its first run, as described below.

### When a build asks before running a program

A project folder, or the saved runs beside a map, can come from someone else, and both can name a
program: a project's own compiler paths, a pipeline's compiler or custom program, or the program a saved
run replays.
SlopStudio starts such a program without asking only when it is one of your configured compilers for
that game: one set on the **Toolchain** tab or with `compiler set-path`, or one found in SlopStudio's
compiler folders or on your PATH. Otherwise **Run Pipeline**, **Run Profile** and
**Re-run Last Compile** first show the program, its full command line and its folder.
**Cancel**, the default, runs nothing. **Trust and Run** runs it and remembers the choice in your own
settings, never in the project, for that project (or the map's folder without one) until the program
file changes.

The **Stages** tab lists each stage's input, output, tool and any reason it was skipped. Press
<kbd>Enter</kbd> on a stage, or double-click it, to see its command, captured output and diagnostics
in **Build Details**. A Quake-family build writes the BSP beside the source map, for example
`maps/start.bsp`, and **Show Output** opens the folder that holds the compiled map. With a project
open, the command manifests go to the project's output folder.

## Fix build problems

After a run, the **Problems** tab lists every warning and error the compilers reported, with its stage,
file and line. Press <kbd>Enter</kbd> on a problem, or double-click it, to go to it:

- A line inside a brush, patch or entity of the open map selects that object on the Levels page.
- A line in another text file, such as a shader script or a QuakeC `.qc` file, opens the file on the
  Code page at that line, and at the column when the compiler gave one.
- Anything else shows the output of the stage that reported it.

A problem lists the compiler's message without the file, line and level it printed first, which the row
already shows; a warning's id, such as FTEQCC's `F307`, follows the message.

Right-click a problem for **Copy Message**, which copies the line exactly as the compiler printed it,
and **Copy All Problems**. Press <kbd>F4</kbd> and <kbd>Shift</kbd>+<kbd>F4</kbd> on any page to step
through the last build's problems. **Explain** on the toolbar opens the Assistant with the problems
ready to ask about; AI stays off unless you turn it on, as described in [AI assistant](ai.md).

Known-issue explanations use the SlopMap2 3.1.0 audit and keep ericw-tools issue
numbers for reference. Reports fixed in that fork no longer add plan or map
preflight warnings. Platform requirements are guidance; retained historical
reports still need case-specific verification. Actual compiler warnings and
errors remain visible. A known issue that matches a warning or error the compiler
printed is added to the run's log as a note; it does not change how the run ended, and
a compile that printed no warnings ends as completed. See the [issue reconciliation](../plans/ericw-tools-remaining-bugs-resolution.md)
for the evidence and remaining limits, including older/custom compiler builds.

SlopMap2's `-embedsettings` option can store effective lighting settings in the
BSP; it is opt-in. Keep SlopStudio's command manifests for the complete build.

### Find a leak

A leaking map, one that is not sealed from the void, puts the leak at the top of **Problems**. With
the map open on the Levels page, activate the leak to draw the compiler's leak trail over the map and
frame it. If the compiler wrote no leak point file, the problem says so. A leak also stops the VIS
stage, because the compiler keeps no portal file to work from.

To draw a trail yourself, choose **Build** > **Load Leak Trail…** and pick a `.pts` or `.lin` file;
**Build** > **Clear Leak Trail** removes it. **Inspect Artifacts** on the Build header reads the
compiled BSP and any leak or portal file beside it.

## Launch the game

Launching needs a game installation profile; add one on the Workspace page first, as described in
[Projects and game installations](projects.md#add-your-game-installations). SlopStudio launches the
installation marked **in use**, or the first one when none is. Then open the **Launch and Test** tab:

1. **Launch profile**: keep **Automatic (matches the installation)**, choose a source port style, or choose one of
   your own launch profiles (see below).
2. **Map**: the map to load. It defaults to the map the build produces.
3. **Game folder**: the folder inside the installation the game loads, such as your mod's folder.
   Leave it empty for the base game. SlopStudio remembers it for each installation.
4. **Extra arguments**: engine arguments added after the profile's, such as `+set developer 1`. Quotes keep spaces,
   as in `+set name "Test Player"`. SlopStudio remembers them for each installation; text with an unclosed quote
   is neither kept nor used until the quote is closed.
5. Keep **Copy build to game** ticked to copy the built map into the game first.
6. Choose **Launch Game** (<kbd>Ctrl</kbd>+<kbd>G</kbd>).
   If a file open on the Code page has unsaved changes, SlopStudio first asks whether to save them, as a
   build does, because the game reads its files from disk. It then shows the exact command line, working
   folder and any file copies, and starts the game only when you choose **Launch**. From the Levels page, **Launch Game** shows this review over the map without
   switching pages.

**Launch plan** shows the program, arguments and working folder, the copy into the game, and anything
that blocks the launch. **Copy Command Line** copies the command for a shell or script.

### Make your own launch profiles

**Launch Profiles…** on the **Launch and Test** tab, or **Build** > **Launch Profiles…**, keeps engine command lines
of your own, as TrenchBroom's game engine profiles do. Choose **Add**: a new profile starts with the installation's
usual arguments. Give it a **Name**, an **Engine** (or **Any game**) and the **Arguments**, using these tokens:

| Token | Becomes |
| --- | --- |
| `{map}` | The **Map** field, or the map the build produces |
| `{mod}` | The **Game folder** |
| `{basedir}` | The installation folder |
| `{bsp}` | The built map file |
| `{iwad}` | A Doom installation's IWAD |
| `{warp}` | A Doom map's `-warp` numbers, such as `2 3` for E2M3 |

**Preview** shows the arguments with the current values. Arguments are grouped from each switch (a word starting with
`-` or `+`) to the next, and a group whose token has no value is left out: with no **Game folder**,
`+set fs_game {mod}` is dropped and the base game loads. A token SlopStudio does not know, or an unclosed quote, is
named under the fields and keeps **OK** unavailable. Your profiles then appear at the end of **Launch profile**:
those made for **Any game**, and those made for the engine of the installation in use.

### Build again

- **Build** > **Run Last Build** runs again the build you ran last for the project, on the open map: the pipeline,
  with its launch when it was **Build and Launch**, or the compiler profile run with **Run Profile** in Levels. In the
  NetRadiant Custom profile it is <kbd>F5</kbd>, as in NetRadiant Custom, and **Build and Launch** has no key there.
- **Build** > **Re-run Last Compile** replays the open map's newest saved compile, the same program, arguments and
  folder, as TrenchBroom's **Re-run Compilation** does. **Run Profile** saves each run under
  `.slopstudio/compiler-runs` in the project, or beside the map with no project open, and the command is available
  once the open map has a saved run there. If saving your edits writes a new file, that file is compiled with the same
  profile instead. A saved run whose program is not one of your configured compilers asks first, as described in
  [When a build asks before running a program](#when-a-build-asks-before-running-a-program).

Both keep you on the page you are on, and so does **Run Profile**; the Activity Center shows their progress. Each
run is then the latest build result, as a pipeline run is: the **Problems** tab lists what the compiler reported,
whichever pipeline the Build page shows, <kbd>F4</kbd> steps through it, and a leak draws its trail over the open map.

<details>
<summary>What each launch profile passes to the game</summary>

| Launch profile | Arguments |
| --- | --- |
| **Quake source port** | `-basedir <installation> -game <game folder> +map <map>` |
| **Quake II source port** | `+set basedir <installation> +set game <game folder> +map <map>` |
| **Quake III source port** | `+set fs_basepath <installation> +set fs_game <game folder> +devmap <map>` |
| **Doom source port** | `-iwad <IWAD> -file <built WAD> -warp <map>`, where `MAP07` becomes `-warp 07` and `E2M3` becomes `-warp 2 3` |
| **Doom 3 engine** | `+set fs_basepath <installation> +set fs_game <game folder> +map <map>`, for Doom 3, Quake 4, Prey, The Dark Mod and Doom 3 source ports |
| **Custom launch** | Only your **Extra arguments** |

</details>

### Allow test maps

Quake-family engines only load maps from a game folder's `maps` folder. With **Copy build to game**
ticked, SlopStudio copies the built BSP, and any `.lit` or `.lux` lighting file beside it, into
`<installation>/<game folder>/maps` before launching, using the base game's folder when
**Game folder** is empty. For Doom 3, Quake 4, Prey and The Dark Mod it copies the `.map` with its
`.script`, `.proc`, `.cm` and `.aas` files, and the map loads by its name without `.map`. Doom source ports read the built WAD where it is, so nothing is copied for
Doom. Compiled QuakeC (`progs.dat`, `qwprogs.dat`, `csprogs.dat`) goes to the game folder itself,
where engines load it, and nothing is copied when the compiler already wrote it there. A launch
profile without `{map}`, such as `-game {mod} +map start`, launches without a built map.

Installation profiles are read-only to start with. The first time a launch needs to copy a map,
SlopStudio asks whether to **Allow Test Maps** for that installation. If you allow it, the profile
keeps the permission and SlopStudio does not ask again. Nothing else in the installation is written.
To take the permission back, clear **Allow test maps** for the installation on the Workspace page.

## Build and launch in one step

**Build and Launch** (<kbd>F5</kbd>, except in the NetRadiant Custom and NetRadiant profiles, where
F5 is **Run Last Build**) on the Build header runs the pipeline and, when it succeeds, launches the
game with the built map, with the same confirmation as **Launch Game**. This is the quickest edit,
build and test loop. The keys on this page are the defaults: an editor profile or your own key
choices can change them, and **Help** > **Keyboard Shortcuts** lists the keys in effect; the
button's tooltip shows its key in the profile you use.

## Share the result

- **Package Map** on the Build header releases the pipeline's map for players: its build, the files
  the engine loads beside it and every custom asset it uses, without the game's own files, with a
  readme and release notes. See [Package and release](releases.md).
- **Add to Package** stages the built map into the open package under `maps/`, or compiled QuakeC at
  the package root, ready for Save As; see [Packages](packages.md#save-a-new-package).
- **Copy Commands** copies every stage's command line, so the same build can run from a shell or CI.

For Quake-family and Doom 3 maps, **Build** > **Prepare Build Workspace…** captures the current map,
including unsaved edits, together with the open package or draft, as verified copies in a new folder.
Choose **Use in Build** to build from that snapshot, so the build uses exactly the assets you staged.
**Build** > **Publish Prepared Build…** then writes a PAK, PK3 or, for Doom 3, a PK4 that holds the
map with its dmap outputs, and **Build** > **Deploy Prepared Build…** reviews and installs that package
into a game folder, optionally launching it. A Doom 3 package is installed as
`zz_slopstudio_<map>.pk4`, so the game reads it before its own packages. Maps that use the game's own
materials may not prepare yet, because their dependency check does not read `.mtr` materials. See [prepared builds](../LEVEL_EDITOR.md#prepared-builds-with-current-assets) for the
details.

## Command-line equivalents

| Task | Command |
| --- | --- |
| List pipelines, the project's own too | `slopstudio --cli build list --workspace-root <project>` |
| Plan a build without running it | `slopstudio --cli build plan <pipeline> --input <map>` |
| Run a build | `slopstudio --cli build run <pipeline> --input <map> --watch` |
| Add, change or remove a project pipeline | `slopstudio --cli build pipeline-set <id> --workspace-root <project> --name <name> --from <pipeline>`, `build pipeline-remove <id> --workspace-root <project>` |
| Add a stage that runs your own program | `slopstudio --cli build pipeline-set <id> --workspace-root <project> --stage make=custom-program --stage-program make=make --stage-dir make=src --stage-output make=<file>` |
| Show compiler discovery | `slopstudio --cli compiler list` |
| Choose or forget a compiler | `slopstudio --cli compiler set-path <tool> --executable <path>`, `compiler clear-path <tool>` |
| Run one compiler step | `slopstudio --cli compiler run <profile> --input <map>` |
| Replay a map's newest saved compile | `slopstudio --cli compiler rerun --last <map> --workspace-root <project>` |
| Inspect a compiled map | `slopstudio --cli bsp inspect <bsp>` |
| Draw a leak trail to a picture | `slopstudio --cli map render <map> --leak <file.pts> --output <file.svg>` |
| Plan or start a launch | `slopstudio --cli launch plan --map <name>`, `launch run --map <name>` |
| List, add or remove launch profiles | `slopstudio --cli launch profiles`, `launch profile-set <id> --name <name> --arguments "<line>"`, `launch profile-remove <id>` |
| Show or set an installation's extra arguments | `slopstudio --cli launch extra-args --arguments "+set developer 1"`, `launch extra-args --clear` |
| Release the built map | `slopstudio --cli release publish <project> --map <map> --release-version <version>` |

For example:

```sh
slopstudio --cli build plan quake-full --input ./maps/start.map
slopstudio --cli build run quake-full --input ./maps/start.map --watch
slopstudio --cli compiler set-path slopmap2-bsp --executable /opt/slopmap2/slopmap2-bsp
slopstudio --cli compiler set-path fteqcc --executable /opt/fteqcc/fteqcc64
slopstudio --cli build run quakec-progs --input ./src/progs.src --watch
slopstudio --cli launch plan --bsp ./maps/start.bsp --deploy
slopstudio --cli launch run --bsp ./maps/start.bsp --deploy --allow-test-maps
```

The pipeline names are `quake-full`, `quake-fast`, `quake-bsp-only`, `quake3-full`,
`quake3-bsp-only`, `doom-zdbsp`, `doom-zokumbsp`, `quakec-progs`, `quakec-gmqcc` and `idtech4-dmap`, and the QuakeC
profiles are `quakec-fteqcc`, `quakec-gmqcc` and `quakec-frikqcc`. `idtech4-dmap`, and
`compiler plan` and `compiler run` with the `idtech4-dmap` profile, run the installation
`--installation <id>` names (else the project's, else the one in use), with `--mod <folder>` as its
game folder; with `--workspace-root`, the project's own
pipelines can be named too, and `--variable NAME=VALUE` sets a variable such as `MOD` for one run.
A custom-program stage takes `--stage-program ID=PROGRAM`, `--stage-dir ID=FOLDER`, and the repeatable
`--stage-output ID=PATH` and `--stage-pattern ID=REGEX`; the first of these two for a stage replaces its
list, and an empty value clears it. `build plan` and `build run` need no `--input` when every stage is a
custom program.
`build plan` and `build run` use your compiler paths, look for compilers on your PATH and in the
folders given with `--compiler-search-paths`, and use the manifest of a project given with
`--workspace-root`. When a run would start a program that needs trusting, `build run` and
`compiler rerun` stop with exit code 4 and show its command line; add `--trust-programs` to trust it
for that project in your settings and run. `launch` uses the installation selected on the Workspace page unless
you pass `--installation <id>`. `launch run --deploy --allow-test-maps` saves the test-map permission
on the profile, as the Build page does. `launch plan` and `launch run` add the installation's saved extra
arguments unless you pass `--extra-args`, and `--launch-profile` takes your own profiles' ids too.

## Learn more

- [Compiler integration](../COMPILER_INTEGRATION.md): profiles, diagnostics, leak detection and the
  licence boundary.
- [Game installations](../GAME_INSTALLATIONS.md): profiles and the read-only rule.
- [CLI strategy](../CLI_STRATEGY.md): every `build`, `compiler` and `launch` option.
