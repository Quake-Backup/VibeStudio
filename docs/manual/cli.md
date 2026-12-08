# Command line

SlopStudio includes a full command line that runs the same services as the studio. Use it to script
package checks, builds and conversions, to run SlopStudio in CI, or to inspect files without opening
the studio. This page shows how to run it, the options every command shares, and how to use its
output in scripts.

> [!NOTE]
> **Status: Available.** The command line covers every studio area, from projects and packages to
> maps, models, builds and diagnostics, and shares its services and tests with the studio. Like the
> rest of SlopStudio, it has had little real-world use so far.

## Run the command line

The command line is the studio program itself, started with `--cli`:

```text
slopstudio --cli [--json] <family> <command> [arguments]
```

| How you got SlopStudio | Program to run |
| --- | --- |
| Windows installer or portable zip | `slopstudio.exe` in the `bin` folder where you installed or extracted SlopStudio |
| macOS disk image | `/Applications/SlopStudio.app/Contents/MacOS/slopstudio` |
| Linux AppImage | `./SlopStudio-<version>-linux-x86_64.AppImage` |
| Nightly package on macOS or Linux | `bin/slopstudio` in the folder you extracted |
| Built from source | `builddir/src/slopstudio`, or `builddir\src\slopstudio.exe` on Windows; see [Build from source](building-from-source.md) |

The examples in this manual write `slopstudio`. Replace it with the program's path, or add its folder
to your PATH. For example:

```sh
/Applications/SlopStudio.app/Contents/MacOS/slopstudio --cli --version
./SlopStudio-<version>-linux-x86_64.AppImage --cli package info ./id1/pak0.pak
```

`slopstudio --cli` on its own, or with `--help`, prints the full help: the shared options, then every
command with an example. Each command there lists the options it supports in brackets, such as
`[--json --dry-run]`. Quote paths that contain spaces, as in PowerShell:

```powershell
slopstudio --cli package validate "C:\Games\Quake\id1\pak0.pak" --json
```

## Start the studio with files

Without `--cli`, `slopstudio` starts the studio. These options choose what it opens:

| Option | What it does |
| --- | --- |
| `--open <path>` | Opens the file or folder as dropping it on the window does. Repeat it for several. A place as compilers print one, such as `progs/client.qc:120`, `client.qc:120:8` or `client.qc(120,8)`, opens Code at that line and column. When a studio with the same settings is already running, the files open there and the command ends at once. |
| `--new-window` | Starts a separate studio even when one is running, instead of handing `--open` to it. |
| `--settings-file <path>` | Uses this INI file for settings; only a studio with the same file receives forwarded files. |
| `--no-splash` | Leaves out the start-up screen. |

A running studio that does not answer within about three seconds is left alone and a new window opens
the files. See [Open files from other tools](code.md#open-files-from-other-tools).

```powershell
slopstudio --open progs/client.qc:120 --open progs/world.qc
```

## Options every command shares

Options can go anywhere after `--cli`.

| Option | What it does |
| --- | --- |
| `--help` | Prints the full help and exits. |
| `--version` | Prints the version and exits. |
| `--json` | Prints one JSON object instead of text. Every command supports it. |
| `--quiet` | Hides the text output of a successful command. When a command fails, its report and its errors go to standard error. Ignored with `--json`. |
| `--verbose` | Adds timing and extra diagnostics to text output. Ignored with `--json`. |
| `--settings-file <path>` | Reads and writes settings in this INI file instead of your own settings. The path is required. |
| `--dry-run` | Shows what a command that writes files would do, without writing. |
| `--overwrite` | Lets a command replace an existing output file. |
| `--watch` | Streams progress lines from `build run`, `compiler run` and `compiler rerun` in text output. Nothing is streamed with `--json`. |
| `--timeout-ms <n>` | Stops `compiler run`, `compiler rerun`, or each stage of `build run`, after this many milliseconds; `0`, the default, means no limit. A value that is not a whole number is refused. |
| `--task-state` | Adds task-state objects to JSON output where supported. |
| `--exit-codes` | Prints the exit-code table below. |
| `--renderer <automatic\|opengl\|vulkan>` | Chooses the 3D renderer for this run (`material render`, `render backends`, `render test`) without changing the setting. |

The command line uses the same settings as the studio, so commands such as `install add`,
`compiler set-path` or `editor select` change what the studio sees. In scripts and CI, pass
`--settings-file` with a file of your own to keep them apart. `slopstudio --cli --settings-report`
prints where the settings in use are stored. `--settings-file` with no path, an empty path (an
unset shell variable) or another option where the path should be stops the studio and the command
line with exit code 2, so a broken script never reaches your own settings. That message is plain
text on standard error even with `--json`, because it comes before any command starts.

An option takes its value as the next argument or inline: `--output ./out.map` and
`--output=./out.map` mean the same. The next argument is never read as a value when it is itself an
option, so `--output --overwrite` reports a missing output path. For a value that is spelled like an
option, use the inline form, as in `--find=--watch`. Negative numbers such as `--delta -16,0,0` are
values as usual.

A near miss of `--dry-run`, `--overwrite`, `--json`, `--quiet`, `--verbose` or `--settings-file`,
such as `--dryrun` or `--dry_run`, stops any command with exit code 2 before anything runs, and the
message names the spelling that was meant. A near miss of `--settings-file`, such as
`--settings_file`, also stops the studio itself, before any settings are read; like the missing-path
message, it is plain text on standard error. An unknown option in place of a command, and an unknown
command, are named in the error, the latter with the commands of its family. Many commands refuse
other options they do not know as well, but not every command does yet, so check a new script with
`--dry-run` first. A value that is given but cannot be used, such as `--timeout-ms soon` or
`map render --width 0`, is an error that names the accepted range, not a return to the default.

On Windows the command line reads its arguments as Unicode and writes UTF-8, and sets the console's
output code page to UTF-8 while a command runs, so paths and names in any script survive in both
directions. When you redirect output to a file or a pipe, read it as UTF-8.

## Command families

Commands are grouped into families. `slopstudio --cli cli commands` prints the complete, current
list, and `--json` adds whether each command supports `--json`, `--dry-run` and `--watch`.

| Family | Covers |
| --- | --- |
| `cli` | The command list and the exit-code table |
| `ui` | Status chips, default keyboard shortcuts and command palette entries |
| `project` | Project manifests, health checks and file lists |
| `install` | Game installation profiles, Steam and GOG detection, and the index of each game's own assets |
| `workspace` | `.slopworkspace` files |
| `package` | Inspecting, extracting, validating, comparing, staging and saving packages, drafts and recovery |
| `release` | Packaging and releasing a project, map, model or textures: plans, release notes, the changelog, publishing and release history |
| `asset` | Format capabilities, image conversion, audio editing, and project text search and replace |
| `map` | Inspecting, editing, rendering and generating maps, their textures and dependencies |
| `entity` | Entity definition catalogues and map entity validation |
| `editor` | Editor profiles, gestures, keys, view layout and plan panes, saved views and map layers |
| `model` | Inspecting, importing, editing, building and exporting models |
| `texture` | Decoding, creating, editing, exporting, staging and generating textures |
| `shader` | Quake III shader scripts |
| `material` | Textures, shaders and materials of idTech 1 to 4: list, check, render, edit |
| `fx` | Visual effects (Doom 3 FX/PRT, Quake 4 BSE, Raven/CoD EFX, idTech 3 particles): list, inspect, validate, 3D render, node graph edit, convert |
| `render` | The 3D renderers: what each one found, a drawing test, and which one to use |
| `sprite` | Doom and Quake sprite plans |
| `code` | Code file lists, local language servers and format-preserving text saves |
| `compiler` | Compiler discovery, paths, single compiler runs and command manifests |
| `build` | Build pipelines and prepared builds |
| `bsp` | Compiled map inspection |
| `launch` | Game launch plans and launching |
| `localization` | Language targets and translation catalogue status |
| `accessibility` | Accessibility settings, speech voices and a speech test |
| `diagnostics` | Support bundles and crash reports |
| `ai` | Optional AI: status, connectors, connection tests, questions (`ai ask`), pictures (`ai image`) and rule-based proposals |
| `extension` | Extension manifests |
| `about`, `credits` | Version and credits, and credits validation |

## Common recipes

List every command:

```sh
slopstudio --cli cli commands
```

Inspect, filter and validate a package:

```sh
slopstudio --cli package info ./id1/pak0.pak
slopstudio --cli package list ./id1/pak0.pak --where "ext=wav"
slopstudio --cli package validate ./release.pk3 --json
```

Render a map to an SVG picture, optionally with a compiler leak trail. The projection is `top`,
`front` or `side`; without `--output` the SVG goes to standard output. `--width` and `--height` set the
picture size in pixels, each from 64 to 8192. `--grid` sets the grid spacing in map
units, fractions such as `0.5` included; a grid too dense for the picture is left out with a warning.
`--highlight` marks one object, such as `entity:3`. A size outside that range, a grid that is not above 0
and a `--highlight` that names no object of the map are usage errors (exit code 2).
`--block-grid` adds the compiler block grid as dashed lines, from the worldspawn `_blocksize` key (1024 units
when it is missing; 0 leaves an axis unsplit), as the Levels views draw it with **Show Block Grid**; Doom maps have
none and say so in a warning. With `--json` the report's `blockGrid` gives the `size` per axis, the `key` and
`value` it came from, how many numbers the compiler reads from it (`numbersRead`) and the `drawnLines`.

```sh
slopstudio --cli map render ./maps/start.map --output ./start.svg
slopstudio --cli map render ./maps/start.map --projection front --leak ./maps/start.pts --output ./start-leak.svg --overwrite
slopstudio --cli map render ./maps/arena.map --block-grid --projection front --output ./arena-blocks.svg
```

Check a script's encoding, save edited text into it, or copy it as UTF-8. A QuakeC file with gold
text (bytes 0x80-0xFF) is not valid UTF-8 and reads as editable 8-bit text: `code text-info` reports
`"encoding": "ISO-8859-1"`, `encodingSource` and a `highBytes` count. `--encoding latin-1` forces the
8-bit reading for a file whose bytes also happen to be valid UTF-8. `text-save` reads `--input` in the
file's own encoding, and a character the encoding cannot store (such as € in an 8-bit file) stops it
with its line and column (exit code 4). `--output-encoding utf-8` on `text-save-as` and
`text-recover` writes the copy as UTF-8 with the same line endings.

Doom-era DOS text (DEHACKED patches, readmes, configs with box drawing) is code page 437. Every byte
sequence is valid in it, so it is never detected: name it with `--encoding cp437` (reported as
`"encoding": "CP437"`), and `--input-encoding cp437` or `--output-encoding cp437` where you need it.

```sh
slopstudio --cli code text-info ./progs/client.qc --json
slopstudio --cli code text-save ./progs/client.qc --input ./client-edited.qc --expected-sha256 <sha256-from-text-info> --write
slopstudio --cli code text-save-as ./progs/client.qc --encoding latin-1 --output ./client-utf8.qc --output-encoding utf-8 --write
slopstudio --cli code text-save-as ./doom/patch.deh --encoding cp437 --output ./patch-utf8.txt --output-encoding utf-8 --write
```

Run the checks the Code page's **Problems** tab runs, on one file or on every code file under a
folder, for a script or a CI job. `code check` prints each finding as `file:line:column: severity:
message` and exits with code 4 when it finds a problem (0 when there is none). Braces and quotes in
comments and strings do not count, and a folder's plain-text files (`readme.txt`) are left out.
`--max-files` bounds a folder (default 4,000).

```sh
slopstudio --cli code check ./progs
slopstudio --cli code check ./progs/client.qc --json
```

See which `.editorconfig` settings the Code page uses for a file: `code editorconfig` lists each
property in effect with the `.editorconfig` file, line and section that set it, what they mean
together, and the files it read on the way up to the root one. The file need not exist yet, so you
can check a file before you create it.

```sh
slopstudio --cli code editorconfig ./progs/client.qc
slopstudio --cli code editorconfig ./progs/new.qc --json
```

Index a game's own files once, then review and publish a map release with only your own files (or
use `--bump patch|minor|major|prerelease` to pick the next unreleased version automatically), and
inspect Git worktree status and hygiene with `project worktrees`:

```sh
slopstudio --cli project worktrees ./mymod --json
slopstudio --cli install register build quake3-games-quake3
slopstudio --cli release plan ./mymod --map maps/arena1.map
slopstudio --cli release publish ./mymod --map maps/arena1.map --release-version 1.0.0
slopstudio --cli release publish ./mymod --bump prerelease --dry-run
```

Plan a build without running anything, then run it with live progress:

```sh
slopstudio --cli build list
slopstudio --cli build plan quake-full --input ./maps/start.map
slopstudio --cli build run quake-full --input ./maps/start.map --watch
```

`build plan` exits with 0 only for a plan without errors. A missing input map, or a stage whose
arguments cannot be resolved, exits with 3 as `compiler plan` does; the plan is still printed, and
with `--json` it is still in `pipeline` beside `"ok": false`. A compiler that is not installed yet is
a warning, so the plan can be reviewed before the tools are set up. For one run, `build plan` and
`build run` take `--disable-stage ID`, `--stage-args ID=ARGUMENTS` and `--variable NAME=VALUE`, each
repeatable and in either form (`--disable-stage vis` or `--disable-stage=vis`). Stage arguments are
split at spaces, as `--extra-args` is; put double quotes round a part that contains spaces. A value
without `=` is a usage error.

QuakeC game code builds the same way, from its `progs.src`, with an FTEQCC or GMQCC you install. The
compiler runs in the `progs.src`'s folder and writes the progs file the source names on its first
line; `compiler list` shows whether `fteqcc`, `gmqcc` or `frikqcc` is found, and its version probe runs
in a temporary folder, so it never compiles the `progs.src` of the folder you run it from:

```sh
slopstudio --cli compiler set-path fteqcc --executable /opt/fteqcc/fteqcc64
slopstudio --cli build run quakec-progs --input ./src/progs.src --watch
slopstudio --cli compiler run quakec-fteqcc --input ./src/csprogs.src --extra-args -O2
```

Keep pipelines of your own in a project, as **Build Pipelines…** does, and run them:

```sh
slopstudio --cli build pipeline-set fast-light --workspace-root ./mymod --name "Fast light" --from quake-full --disable-stage vis --stage-args 'light=-extra -threads ${CPU_COUNT}'
slopstudio --cli build list --workspace-root ./mymod
slopstudio --cli build run fast-light --workspace-root ./mymod --input ./mymod/maps/start.map --variable MOD=mymod
slopstudio --cli build pipeline-remove fast-light --workspace-root ./mymod --dry-run
```

`build pipeline-set` starts a new pipeline from `--from` (a built-in or project
pipeline) or from ordered `--stage ID=PROFILE` options, then applies
`--stage-args ID=ARGUMENTS`, `--disable-stage ID`, `--enable-stage ID`,
`--map-input ID` and `--variable NAME=VALUE`; problems exit with code 4 and are
listed in JSON `problems`. In a POSIX shell, put `${...}` in single quotes, as
above, so the shell leaves it alone. `build run` stops with code 4 when a stage
would start a program that is not one of your configured compilers, such as one
named by the project's own compiler paths, and shows its command line; add
`--trust-programs` to trust it for that project in your settings. See
[Make the project's own pipelines](build-and-launch.md#make-the-projects-own-pipelines).

Doom 3, Quake 4, Prey and The Dark Mod maps are built by the game's own `dmap`, so the
`idtech4-dmap` pipeline and compiler profile run a game installation: the one `--installation ID`
names, else the open project's (with `compiler plan` and `compiler run`), else the one in use.
`--mod FOLDER` sets the game folder of a mod. The game opens its window while it compiles:

```sh
slopstudio --cli compiler plan idtech4-dmap --input ./maps/test.map --installation doom3-0123456789
slopstudio --cli build run idtech4-dmap --input ./maps/test.map --stage-args dmap=-noAAS --watch
slopstudio --cli launch plan --bsp ./maps/test.proc --deploy
```

The map is staged in `.slopstudio/dmap` beside it and the `.proc`, `.cm` and `.aas` files come back
beside the map; nothing is written into the installation until `launch run --deploy` copies the
map there. `build prepare --target doom3` and `build run-prepared` (with `--installation ID`) make a
prepared Doom 3 build whose `build publish-prepared` output is a `.pk4`. See
[Build a Doom 3, Quake 4, Prey or The Dark Mod map](build-and-launch.md#build-a-doom-3-quake-4-prey-or-the-dark-mod-map).

Ask a model through your Claude Code login, or build a level with Quake-MapGen:

```sh
slopstudio --cli ai test-connection --provider claude-code --json
slopstudio --cli ai ask --provider claude-code --model sonnet --prompt "why does qbsp report a leak?" --context-file build/qbsp.log --yes
slopstudio --cli map generate --generator quake-mapgen --prompt "Quake 2 deathmatch, 8 rooms" --output maps/qmg.map --report maps/qmg.json
```

`--provider` takes a connector ID from the table in [Use a cloud provider](ai.md#use-a-cloud-provider),
such as `openai`, `claude`, `gemini`, `elevenlabs`, `local-offline` or `custom-http`; text commands
also take `claude-code`, `codex`, `custom-command` and `local-gguf`. For `claude-code`, `codex` and
`custom-command`, `--endpoint` is the program or command line; for `local-gguf`, `--model` is the
`.gguf` file. Map generation adds `--generator quake-mapgen` for Quake-MapGen, and `--ranker ggml`
ranks its layouts through ggml in builds made with `-Dggml=enabled`; the default, `scalar`, gives the
same scores. AI is off until you allow it; see [AI assistant](ai.md).

Write a diagnostics bundle to `./diagnostics/slopstudio-diagnostics.json` for a bug report:

```sh
slopstudio --cli diagnostics bundle --output ./diagnostics
```

List the target languages, then report on one of them:

```sh
slopstudio --cli localization targets
slopstudio --cli localization report --locale ar --json
```

Print the status chips with their non-colour signals, the default shortcuts with any conflicts, and
the command palette entries:

```sh
slopstudio --cli ui semantics
```

More examples are on the pages for each area, such as [Packages](packages.md),
[Package and release](releases.md) and [Build and launch](build-and-launch.md).

## Use JSON output in scripts

With `--json`, a command prints one JSON object on standard output, even when it fails, and even when
the failure is an option or a command the command line does not know. Every object
has the same core fields, plus fields of its own:

| Field | Meaning |
| --- | --- |
| `command` | The command that ran, such as `package info`. |
| `ok` | `true` only when the exit code is 0. |
| `status` | `success` or `error`. |
| `exitCode` | The exit code as an object with `code`, `id`, `label` and `description`. |
| `message` | What went wrong, when the command failed. |

For example, a package that does not exist:

```json
{
    "command": "package info",
    "exitCode": {
        "code": 1,
        "description": "The command was understood but the operation failed.",
        "id": "failure",
        "label": "Operation failure"
    },
    "message": "Unable to open package: Package path does not exist.",
    "ok": false,
    "status": "error"
}
```

Without `--json`, results go to standard output and errors to standard error.

## Exit codes

| Code | ID | Meaning |
| --- | --- | --- |
| 0 | `success` | The command completed successfully. |
| 1 | `failure` | The command was understood but the operation failed. |
| 2 | `usage-error` | Arguments were missing, malformed or incompatible. |
| 3 | `not-found` | A requested project, package, entry, installation or tool was not found. |
| 4 | `validation-failed` | Validation completed and found blocking problems. |
| 5 | `unavailable` | The workflow is recognised but no capable implementation or tool is available yet. |

Model commands also stop cleanly when interrupted. <kbd>Ctrl</kbd>+<kbd>C</kbd> or
<kbd>Ctrl</kbd>+<kbd>Break</kbd> (SIGINT or SIGTERM on macOS and Linux) asks a running
`model` command (an import, edit, build, stage, tool, detail-level set, skinning
update, assembly bake and the rest) to stop at its next checkpoint: it publishes nothing, removes its own temporary files and
exits with 130, with `"cancelled": true` in JSON. A second request ends the process at once.
`--progress` prints each phase of a long model command as a JSON line on stderr, such as
`{"progress": {"phase": "serializing", "completed": 1048576, "total": 4194304}}`.

A check that finds a problem exits with 4, not 1, so a script can tell "the check failed" from "the
command failed". For example, `package validate`, `package compare` and `entity validate` exit with 4
when they find problems or differences:

```sh
slopstudio --cli package validate ./release.pk3 --json > validation.json
if [ $? -eq 4 ]; then echo "release.pk3 has problems"; fi
```

```powershell
slopstudio --cli package validate .\release.pk3 --json | Out-File validation.json
if ($LASTEXITCODE -eq 4) { Write-Host "release.pk3 has problems" }
```

`package preview` and `asset inspect` exit with the same code in text and in JSON: 3 when no single
entry answers the path or `--entry-index` (it is missing, or the path occurs more than once), and 1
when the entry is there but its bytes cannot be read. The reason goes to standard error, or into
`message` with `--json`.

<details>
<summary>Single-option reports</summary>

These options print a report and exit:

| Option | Prints |
| --- | --- |
| `--platform-report` | Platform and Qt runtime details |
| `--settings-report` | Where settings are stored, and recent projects |
| `--preferences-report` | Accessibility and language preferences |
| `--setup-report` | First-run setup status |
| `--compiler-registry` | Compiler discovery, the same as `compiler list` |
| `--localization-report` | Localization targets and catalogue status |

</details>

## Model authoring commands

### Dry runs, imports and auditing

Model authoring `--dry-run` performs the shared source-save checks and complete
serialisation without creating output files, directories or save locks. Model
sources, auxiliary files and package/draft inputs are protected through path
aliases, including hard links to files inside source folders. Ordinary in-place `.mesh.json` editing remains supported
by commands that allow it. See [save and review output](models.md#save-and-review-output)
for overwrite rules and the limits of a dry run.

`model import` also reads a model straight out of a package, folder or
portable draft: give the package and the entry (`model import ./id1/pak0.pak
progs/player.mdl`, or `--package` and `--entry`). It reads the companions inside
the package (md5anim, MDX, GLA) and the package's palette, as the Mesh Editor
does, and the source remembers the entry it came from. The output cannot be
written inside that package. `--palette quake|quake2|doom|heretic|hexen|generic`
chooses the palette family for MDL skins when the package has none.

```sh
slopstudio --cli model import ./id1/pak0.pak progs/player.mdl --output ./out/player.mesh.json --dry-run --json
slopstudio --cli model import ./models/monster.md5mesh --clips idle,walk --output ./out/monster.mesh.json --json
slopstudio --cli model pose ./out/monster.mesh.json --operation working-set --clips idle,run --output ./out/run.mesh.json
slopstudio --cli model pose ./out/walk.mesh.json --operation mirror --clip 0 --first 0 --last 11 --output ./out/walk-mirrored.mesh.json
```

`model inspect --json` gives every decode warning a severity in `issues`
(`advisory`, `omission` or `damage`), counts them in `issueCounts`, and sums
them up as `decodeVerdict`: `clean`, `advisories`, `accept-omissions` or
`damaged`. `model import` accepts advisories, refuses omissions with exit 4
until you add `--accept-omissions`, and always refuses damage; its JSON lists
`issues` and, on refusal, `omissionsPending`. The written source records the
advisories and accepted omissions. See
[Decode issues](../MODEL_FORMATS.md#decode-issues).

```sh
slopstudio --cli model inspect ./models/crate.lwo --json
slopstudio --cli model import ./models/crate.lwo --accept-omissions --output ./out/crate.mesh.json --json
```

`model audit PATH` checks every model in a package, a folder or a whole game
installation (its loose files and every package inside it) and never writes to
it. Each entry gets a verdict (`clean`, `advisories`, `accept-omissions`,
`damaged` or `failed`), whether it imports for editing, and with `--round-trip`
whether the model written back in its own format decodes to the same corners
within the format's quantisation; `--targets` says whether each editable model
is ready for every delivery target of its format. A summary per format comes
first. `--formats
mdl,md3` limits the formats, `--report FILE` saves the JSON somewhere outside
the source, and `--strict` exits 4 when anything fails, is damaged or drifts
past its tolerance, so a run can guard against decoder regressions.

```sh
slopstudio --cli model audit ./quake/id1 --formats mdl --round-trip --json
slopstudio --cli model audit ./baseq3/pak0.pk3 --report ./out/pak0-audit.json --strict
```

### Mesh, UV and vertex-frame tools

`model uv-density` inspects existing UV islands using `--texture-size N` or
`WIDTHxHEIGHT` and an optional `--reference-frame`; `--surfaces` with
`--texture-size-for SURFACE=WxH` measures several surfaces and skins together. Add `--target`,
`--mode individual|group` and a separate `.mesh.json` `--output` to match
density. `--faces` expands to complete islands; dry-run and output protection
share the editor's document service. See [texture density](../MODEL_UV_DENSITY.md).

`model frames` lists which clips come back from MDL, MD2 and MD3 frame names.
With `--operation move|duplicate|delete|reverse|ping-pong` and `--first`,
`--last` (and `--to` for a move) it edits a frame range; `name-from-clips`
names frames after their clips; `resample` and `close-loop` (and their
`-skeletal` forms) resample clips and close loops; `follow-tag` fits a tag to
components and `refit-tags` fits anchored tags again; `transform-range`, `blend-pose` and `relative-pose` sculpt over a
range; `import --source ...` adds frames from an OBJ sequence or another model;
`export-obj` writes one OBJ per frame. Edits need a separate `.mesh.json`
`--output`. `model import` takes `--obj-up z|y`, `--obj-scale`,
`--obj-materials` and `--obj-loose` for OBJ files.
See [vertex animation frames](../MODEL_VERTEX_ANIMATION.md#command-line).

`model uv --health` reports stretched, overlapping, flipped, collapsed and
out-of-tile faces, stacked mirror halves, the texel-centre error, native vertex
costs and the MDL flood-fill hazard without writing. `--fail-on` with a quoted
list such as `"overlap,flipped,stretch>2"` exits 4 when any listed problem is
present, for build scripts. See [UV health](../MODEL_MESH.md#uv-health).

`model uv-layout` writes a skin template (PNG, TGA or PCX) to paint over, and
`model skin-transfer` repaints an old skin for new UVs from the sources before
and after a UV or face edit (`--mapping auto|faces|projection`; faces whose
topology changed are found by projection onto the old surface).
`model edit --operation uv-weld`, `uv-stitch`, `uv-align` and
`uv-snap-texels` run the UV operators; `uv-pin` and `uv-unpin` store pins that
`uv-unwrap --uv-method conformal` holds while it flattens seam-bounded islands; `model tool --tool uv-quake-frontback` lays out
a Quake front/back skin; `model mdl --operation export-skin` writes an MDL skin
member with its palette indices. See
[UV operators](../MODEL_MESH.md#uv-operators) and
[UV layouts and skin transfer](../MODEL_MESH.md#uv-layouts-and-skin-transfer).

`model curve-transfer` also requires an output different from its input,
including path aliases, even with `--overwrite` or `--dry-run`.

`model tool --tool knife` cuts paths in a chosen orthographic or perspective
projection. Supply `--path 'u,v;u,v'` or a JSON `--path-file`, optionally with
`--through` and `--faces`. The reference pose determines cuts across all poses;
dry-run, source protection and output validation match the editor. See
[knife options](../MODEL_KNIFE.md#automate-a-knife-cut).

`model tool --tool bevel-edges` creates chamfers or rounded bands from explicit
edges. Use `--width`, `--segments 1..32`, `--roundness 0..1`, `--tile-size` and
`--reference-frame`; topology changes across every pose. See
[edge-bevel options](../MODEL_EDGE_BEVEL.md#automate-an-edge-bevel).

`model tool --tool rip` opens selected vertices or connected edge chains using
`--side-face N` and `--offset x,y,z`. `--opposite` swaps sides and `--fill`
adds gap faces. `--offset 0,0,0` without `--fill` saves a persistent split
without movement. Filled gaps require movement. The authoring source retains
connectivity through subsequent mesh and UV edits. Topology covers every retained pose; see
[rip options and limits](../MODEL_RIP.md#automate-a-rip).

`model tool --tool spin` makes curved face or open-border extrusions, or radial
face copies with `--duplicate`. Set `--centre`, `--axis` or `--axis-vector`,
`--angle`, `--steps`, `--tile-size` and optional `--no-close`. All poses share
the topology; see [spin options](../MODEL_SPIN.md#automate-a-spin).

`model tool --tool edge-slide` moves selected edge chains by a signed rail
fraction (`--slide`) or reference-pose distance (`--distance`). Current/all-frame
scope, validation and guarded output match the Mesh Editor. See
[edge-slide options](../MODEL_EDGE_SLIDE.md#automate-an-edge-slide).

`model tool --tool align` gives the selected vertices one coordinate:
`--axis x` (or several axes, such as `xz`) with `--value N` or
`--to centroid|min|max`; `--to median --value N` instead moves the selection
until its median takes the value. `model tool --tool snap-grid --grid STEP`
rounds them to the grid. Both move seam copies together, take `--frame all|N`
and `--mirror x|y|z` (mirror counterparts follow) and refuse an edit that would
collapse a face. See
[Align vertices](../MODEL_TOOLS.md#align-vertices).

`model tool --tool connect --vertices a,b,c` joins a path of vertices with
straight cuts, and `--tool connect-edges --edges a:b,c:d --cuts N --slide F`
adds edges between selected opposite sides of quads. See
[Connect vertices and edges](../MODEL_TOOLS.md#connect-vertices-and-edges).

`model tool --tool recalculate-outside --faces all` turns each connected piece
to face outward (`--inside` for inward); a one-sided piece, or nothing to
change, exits 4. See [Recalculate outside](../MODEL_TOOLS.md#recalculate-outside).

`model tool --tool merge --merge target --target-vertex N` welds the selection
onto one vertex, `--tool transform ... --auto-merge D` welds what a move brings
together, and `--tool place --vertices a,b --positions x,y,z;x,y,z` sets exact
positions. See [Snapping and welding](../MODEL_TOOLS.md#snapping-and-welding).

`model tool` reports faces a bevel, inset, spin or similar tool made cross as
`introducedIntersections` in JSON (and crossings with other surfaces as
`introducedCrossings`); `--refuse-intersections` refuses such an edit with
exit code 4. See [New intersections](../MODEL_TOOLS.md#new-intersections).

`model tool --tool mark-sharp --edges a:b,c:d` makes edges hard for vertex
normals and `--tool clear-sharp` smooths them. See
[Hard edges](../MODEL_TOOLS.md#hard-edges).

`model tool --tool delete --mode vertices|edges|faces` deletes faces around
the selection, `--tool dissolve-edges --edges a:b` merges the faces across
edges (`--keep-vertices` keeps the chain's vertices), and
`--tool limited-dissolve --angle 5` merges nearly flat faces. A delete that
would empty the surface, or an edge on a seam or border, exits 4. See
[Delete and dissolve](../MODEL_TOOLS.md#delete-and-dissolve).

`model edit --operation transform-model` moves the whole model, with its tags,
collision boxes, skeleton and MDL eye position: `--offset`, `--rotate` and
`--scale` about `--pivot`, or `--origin bounds-centre|bounds-bottom|point`
(`--at x,y,z`). See [Transform Model](../MODEL_MESH.md#transform-model).

`model tool --tool symmetrize` on a skinned surface needs a mirror partner for
each off-centre joint the mirrored half uses: `--joint-map detect` reads them
from left and right joint names, keeping only pairs on opposite sides of the
chosen axis, `--joint-map left=right,...` names them (each pair applies both
ways), and `--keep-joint-names` keeps unmapped joints. Joints on the mirror
plane keep their names. Without a partner, or with a pair on the same side of
the plane, the edit is refused and names the joints. On skeletal models,
`model tool`, `model surfaces` and `model edit` print how each skinned surface's
weights were kept, interpolated, mirrored, rebound, merged or bound, and how
many blended vertices now have more joints than the surface had; `--json` adds
a `skinProvenance` object, and `model surfaces` marks each surface skinned or
not skinned. See
[skin weights through mesh edits](../MODEL_SKIN_PROVENANCE.md#what-the-editor-and-cli-report).

`model tool --tool add` on a skinned surface needs a binding for the new
vertices: `--bind-joint NAME` ties them rigidly to one joint and
`--bind nearest-bones` binds each to its closest bones. `--new-surface NAME`
adds the primitive as its own surface instead, unskinned unless a binding is
also given (the editor's **Add as a new surface**). Without a binding on a skinned surface the edit is refused with
exit code 4. See [binding new geometry](../MODEL_SKIN_PROVENANCE.md#bind-new-geometry).

```sh
slopstudio --cli model tool ./models/player.mesh.json --tool add --primitive cube --at 0,0,64 --size 12,12,12 --bind-joint head --output ./models/helmet.mesh.json
```

On skeletal models with a skinned surface, `model edit --operation
duplicate-frame`, `delete-frame`, `insert-inbetweens` and `copy-frame-pose`
refuse the bind frame and frames baked from a skeletal clip (exit code 4, with
the same message as the editor, naming the `model pose` operation to use);
on independent frames they keep every other frame's clip mapping. After
`model skinning --operation unbind` of every surface they apply to any frame.
See
[frame edits on skeletal models](../MODEL_SKIN_PROVENANCE.md#frame-edits-on-skeletal-models).

`model select --select loop` or `--select ring` with `--edges a:b,c:d` (no
`--edge`) grows every listed edge to its loop or ring and joins the results,
as **Select Edge Loops of Selection** and **Select Edge Rings of Selection**
do in the Mesh Editor; without `--edges`, the edges between two `--vertices`
grow, as in the editor's vertex mode. Add `--extend` to keep the given
selection, as the editor does. JSON adds `seeds` and `refused` (each edge
without a loop or ring, with its `reason`); the command exits 4 when no edge
grows or no seed is given. `--edge a:b` still seeds a single loop. See
[selection operators](../MODEL_TOOLS.md#selection).

### Skeletons, skinning and animation

`model weight-transfer` mirrors or transfers weights between surfaces using
nearest vertices or interpolated triangle samples, exact joint maps, locks and
bounded correspondence. It shares the GUI document service, guarded source
writes and dry-run validation. See [weight transfer](../MODEL_WEIGHT_TRANSFER.md)
for all options and examples.

`model weight-paint` stages replace/add/subtract/smooth vertex weights with
joint locks and normalised remainders. Supply explicit surface, joint and
vertices, or replay a versioned coverage recipe; `--output .mesh.json` is
required. See [weight painting](../MODEL_WEIGHT_PAINT.md) for options, examples
and atomic validation rules.

`model skinning` inspects influences, selects vertices by weight or issue, and
binds, rebinds, reduces or removes skinning. It shares the GUI review service,
guarded source outputs, dry-run and JSON diagnostics. See [skin weights and
binding](../MODEL_SKINNING.md#automate-the-workflow) for options and examples.

`model rig` inspects and authors skeleton joints and selected vertex weights.
It supports `list`, `add`, `rename`, `reparent`, `remove` and `weight`, with
guarded `.mesh.json` outputs, `--dry-run`, `--overwrite` and JSON reports.
See [skeleton authoring](../MODEL_RIG.md#automate-the-workflow) for options and
examples shared with **Edit Skeleton** in the Mesh Editor.

`model pose` manages skeletal clips, transforms bind joints and pose ranges,
copies joint poses and interpolates hierarchical motion. `--operation copy-out`
writes a pose or key copy to a file, `paste --clipboard` applies one (a copy
from another rig needs `--joint-map`), and `mirror` mirrors a range onto the
left/right partner joints, and `import --source FILE` adds a clip from another
file, exactly or with `--retarget`. Both commands share
the modeller's document service, guarded outputs and dry-run validation. See
[skeletal animation authoring](../MODEL_RIG.md#author-skeletal-animation).
`model pose --operation working-set --clips a,b` chooses the clips baked into
editable frames (`-` keeps the bind pose alone; without `--clips` they are fitted
automatically), and its listing reports the working set. `model import` re-bakes
a skeletal model over the editable frame budget, reports `rebaked` and
`workingSet` in JSON, and takes the same `--clips` to choose instead. In both
commands a clip name or index that matches no clip, or names one twice, exits 2;
a choice over the budget exits 4. A model named relative to the working folder
still finds its companion files (md5anim, GLA, `.def`) beside it. See
[the skeletal working set](../MODEL_SKELETAL_WORKING_SET.md#use-the-command-line).

`model curve-transfer` copies or reverses a range between clips of the current
rig. Select joints/channels, destination start and a time scale or rate match;
review the JSON destination changes with `--dry-run` before writing. It shares
the GUI's curve, pose and output protections. See
[range-transfer options](../MODEL_ANIMATION_CURVES.md#automate-range-transfers).

`model curve-keys` selects stored keys across joints/channels and shares batch
retiming, duplication, removal and continuous-error reduction with **Edit
Animation Keys**. Use range or exact-sample selectors, inspect the JSON channel
reports and validate outputs with `--dry-run`. See
[key-group automation](../MODEL_ANIMATION_CURVES.md#automate-key-groups).

`model curves` inspects, captures, edits and bakes persistent skeletal animation
curves, and converts a joint between Euler channels and quaternion rotation
keys (`--operation convert-rotation --to quaternion|euler`,
`set-rotation-key`, `remove-rotation-key`). `model ik --target-keys` and
`--pole-keys` key the IK target and pole at clip samples. Key actions share the GUI's channel, interpolation, tangent and sampled
pose validation, with guarded `.mesh.json` outputs and `--dry-run`. See
[animation curves](../MODEL_ANIMATION_CURVES.md#automate-curve-edits) for options
and examples. Native game exports receive sampled motion.

`model constraints` lists and edits a skeletal clip's persistent constraints
(IK, aim, child of, copy transform, foot lock) and layers, with weight keys
(`--weight-keys "0:0,12:1"`) and joint limits inside IK (`--limits yes`), and
`--operation bake` turns them into plain samples. See
[constraints and layers](../MODEL_ANIMATION_CONSTRAINTS.md).

`model events` lists and edits animation events, the game-side frame commands
on clip frames (`--operation add --clip N --frame N --command "sound_body
snd_footstep"`). `model declarations --target
doom3|quakec|quake2|gzdoom|gzdoom-voxeldef` prints or writes the Doom 3 model
declaration, QuakeC `$frame` macros, Quake II frame header, GZDoom MODELDEF or
GZDoom VOXELDEF generated from a source; `--target doom3 --set
DIR` writes the md5mesh, every clip's md5anim and the `.def`. See
[game declarations](../MODEL_GAME_DECLARATIONS.md).

```sh
slopstudio --cli model declarations ./models/imp.mesh.json --target doom3 --name monster_imp --set ./out/base --json
```

`model ik` solves two-bone inverse kinematics over an inclusive clip sample
range with an explicit end joint, target and pole. `--root-joint` with
`--solver fabrik|ccd` solves a longer chain, `--limits` keeps it within the
joint limits that `model rig --operation limits` sets, and `--target-joint` or
`--targets file.json` replace the fixed target. `--nearest-reachable` clamps
unreachable targets without stretching; JSON reports reach and residual distance
per sample. It shares the GUI pose service, source writer and dry-run validation.
See [inverse kinematics](../MODEL_IK.md) for required options and examples.

```sh
slopstudio --cli model ik ./models/monster.mesh.json --clip 0 --first 0 --last 20 --root-joint tail1 --end-joint tail6 --solver fabrik --target 0,-40,8 --pole 0,-20,30 --output ./out/tail.mesh.json --json
```

### Skins, baking, outputs and recovery

`model game-skin MODEL --output FILE` writes what the engine puts on one
surface, as the Mesh Editor's **Shading > Game** draws it: for Quake MDL skins
the skin group member at `--time`, player colours `--top` and `--bottom`,
`--quake-renderer glquake|modern|software` and GLQuake's flood fill
(`--no-flood-fill` turns it off); for Quake III the surface's shader from
`--package`, composed stage by stage at `--time`. `--glow-output` writes the
unlit layer. See [Game preview](../MODEL_GAME_PREVIEW.md).

`model bake MODEL --type ao|object-normal|normal|lighting --output FILE` bakes a
map into the model's UV layout, optionally from a high-poly `--high` model within
`--cage`; `--dry-run` bakes and reports without writing, and `--model-output
FILE.mesh.json` shades the model's MDL skin with an `ao` or `lighting` map.
`model paint-skin MODEL
--strokes FILE --output FILE` replays 3D paint strokes onto a surface's skin;
`--model-output FILE.mesh.json` also writes the model with the painted MDL
skin.
Both report a SHA-256 of the image in JSON. See [Bake maps](../MODEL_BAKE.md)
and [Paint skins in 3D](../MODEL_SKIN_PAINT.md).

```sh
slopstudio --cli model game-skin ./progs/player.mdl --top 4 --bottom 12 --output ./out/player.png --json
slopstudio --cli model bake ./models/crate.mesh.json --type ao --size 512x512 --output ./out/crate_ao.png --json
slopstudio --cli model paint-skin ./progs/ogre.mdl --strokes ./strokes.json --output ./out/ogre_skin.png --json
```

`model outputs` lists the receipts a project keeps of the game files made from
its model sources (exports, staged models, detail levels), each with whether it
is `current`, `source-changed`, `output-changed`, `missing` or `unknown`, and
exits 4 when any is stale or was changed elsewhere. `--refresh stale` (or an
output path) exports them again with their recorded settings, never over a file
someone else changed; `--dry-run` writes nothing. `--forget OUTPUT` drops a
receipt, and `--receipt PACKAGE` checks a player package's embedded receipt (with
`--assembly` against its parts' sources). See
[Model outputs and receipts](../MODEL_OUTPUTS.md).

```sh
slopstudio --cli model outputs ./models/crate.mesh.json --json
slopstudio --cli model outputs --project ./mymod --refresh stale --dry-run --json
```

`model stage` stages an editable source in a package as the files the game
loads with it (an MD3 with its detail levels, an md5mesh with its clips'
md5anims), reviews the materials it uses against the package, and writes a new
package or draft; `--dry-run` only reports the set. `map place-model` places an
MDL or MD2 in a Quake map and an MD3 or ASE in a Quake III map, with optional
`--angles`, `--modelscale`, `--class` and `--definitions`.

```sh
slopstudio --cli model stage ./models/crate.mesh.json --package ./mymod.pk3 --as models/props/crate.md3 --lod 2 --output ./out/mymod.pk3 --dry-run --json
```

`model stage --skins` stages an MD3's Quake III skins beside it, as
`name_default.skin` and one `name_<variant>.skin` per skin variant.

`model recoveries --json` says for each copy whether its source is `unchanged`,
`changed`, `missing`, `unreadable` or `unsaved` (`sourceState`), and lists the
weight strokes or curves staged but not applied when the studio stopped
(`sessions`). `model recover <copy> --output new.mesh.json --strokes-output
strokes.json` also writes those strokes for `model weight-paint --stroke-file`;
`--curves-output` writes the staged curves for `model curves --operation replace`. `--prune`
removes the oldest copies beyond 32 or 2 GiB, never one a running studio is
writing; with `--dry-run` it only reports them (`pruned`).

`model import` and `model edit` report the source they wrote (or would write
with `--dry-run`) in JSON as `"source": {"bytes", "encoding", "limitBytes"}`.
The encoding is `readable`, or `packed` when the readable source would pass the
64 MiB limit and the bulk arrays were packed (source version 12); text output
then adds a line saying so. The skeletal writers (`model pose`, `model rig`,
`model skinning`, `model ik`, `model curves`, `model curve-keys`,
`model curve-transfer`, `model weight-paint`, `model weight-transfer` and
`model skin`) report the same object as `"outputSource"`, with the same text
line for a packed source. An edit that would take a source over the limit
exits 4 with its size and writes nothing. See
[Editable Meshes](../MODEL_MESH.md#sources-import-and-export).
Joint transforms also accept an exclusive `--matrix` with twelve row-major
3×4 affine values, shared with the viewport handles. See
[viewport posing](../MODEL_RIG.md#pose-joints-in-the-viewport) for its contract.

### Delivery targets, detail levels, assemblies and collision

`model build` first checks the model against a delivery target, the game the
file is for: `--target ID` names one (such as `quakespasm` for MDL, `q2pro` for
MD2, `et` or `ioquake3` for MD3, and `gzdoom` for MD3 and IQM). Without it the
target saved with the project that holds the source (or `--project DIR`) is
used, else the one the game installation suggests (the installation the
project links, else one of its game, else the selected one, as releases choose
it), else the format's original engine; JSON says which in `targetOrigin`. A model over any limit
exits 4 without writing, and JSON lists every blocker in `targetIssues` with
its surface, the faces or vertices concerned, value, maximum and fix.
`model targets` lists the targets with their limits and sources, or, given a
source, checks it against them (`--format` and `--target` narrow the list; with
`--target`, a model that is not ready exits 4). An id that names targets of
several formats, such as `ioquake3` for MD3 and IQM, needs `--format` to check a
model, and exits 2 without it. `model targets --project DIR` shows the target
each format uses in that project; add `--save --format md3 --target et` (and
`--strict` or `--no-strict`) to save a choice, or `--clear` to remove them. A
manifest that exists but cannot be read is never replaced: `--save` and
`--clear` exit 1 and name it.
`model prepare SOURCE --format md3 --output NEW.mesh.json` applies the fixes the
check suggests (split, join, decimate, fit to MD3's range, reduce joint
influences; `--skip` leaves kinds out) and exits 4 when limits remain; use
`--dry-run` to review. See [delivery targets](../MODEL_TARGETS.md).

`model build` reports what each format leaves out or approximates in
`exportNotes`; the data a format cannot hold is also listed in
`exportOmissions`, and `--strict` refuses such an export (exit 4) without
writing, and `--no-strict` overrides a project that saves strict exports. For `.md5anim`, choose the clip with `--clip N|NAME`; `--frame N`
selects the clip that frame belongs to, and a model with several clips and
neither option exits 2. `--all-clips --output-dir DIR` writes one
`<clip>.md5anim` per clip after checking every destination, and
`--md5-frame-rate N` writes a whole frame rate in place of the clip's own, which
a fractional rate needs. With `--strict`, `--all-clips` prepares every clip
before refusing, and JSON lists each clip's `exportOmissions`, every omission
once at the top level and the `sharedNotes` every clip has. MDL, MD2 and MD3
keep clips a game rebuilds from the frame names, so an imported model exports
strictly again; renamed clips, clip rates and a skeleton are omissions. See
[what each export keeps](../MODEL_FORMATS.md#what-each-export-keeps-changes-or-leaves-out).
For an MD3, `model build` also names the detail files beside the output that
the target still loads with the new model (JSON `leftInPlace`, whose
`consistent` is false when the game would read one wrongly), and notes when the
source stores detail levels it does not write.

`model lod` writes Quake III detail levels, `name_1.md3` and `name_2.md3`, beside
the base MD3. `--target` sets the MD3 delivery target and so how many levels the
game loads (the project's saved target when omitted); more levels than it loads
exit 2. `--levels` and `--ratio`, `--target-triangles 900,300`, or
`--level-source 2=PATH` for a hand-made level describe the levels, and a source
that stores its levels builds them when none of these is given;
`--save-recipe` stores the described levels in the source. Every file is
prepared and checked before any is written, including that each level has the
base model's frames and surface names; existing files need `--overwrite`, and
JSON gives each file's `committed` state (`written`, `failed` or `pending`), its
`exportNotes` and `exportOmissions`, the `existing` files, any `findings`, and
in `leftInPlace` the detail files past the set that stay and still load.
`--strict` refuses a set whose files would leave data out (exit 4), writing
nothing. `model lod --inspect BASE.md3` (or `--package P --entry E`) checks an
existing set and exits 4 when the game would read it wrongly; in text mode it
prints the findings before the refusal. See
[detail levels](../MODEL_LOD.md).

`model skin-variants SOURCE.mesh.json` lists the named skin variants a source
owns; `--operation add`, `rename --to NEW`, `remove` and `set` need `--name` and
`--output`, and `--surface-material SURFACE=MATERIAL` (repeatable; empty returns
the surface to its primary material) gives surfaces their variant material.
`model skin-export MODEL --output FILE` writes the Quake III `.skin` of the
primary materials or of `--variant NAME`, from an editable source or any native
model; `--format doom3 --variant NAME` writes a Doom 3 skin declaration, with
`--model-path` and `--decl-name`, and exits 4 for a variant a material-to-material
skin cannot express. See [skin variants](../MODEL_SKIN_VARIANTS.md).

`model assembly --operation player-review` (and `player-export`) publishes more
skins with `--skin-variants a,b`, `--team-variants` (red and blue),
`--variant-skin NAME:ROLE=PATH` and `--variant-icon NAME=PATH`, detail levels with
`--lod-levels 1-2 --lod-ratio R` or `--lod-recipes`, and custom sounds with
repeated `--sound NAME=PATH`. A PATH starting with `package:` names a package
entry. Review refuses an upper part without `tag_weapon`, a team skin identical to
the model's own materials and any skin that misses a surface (exit 4). See
[native player packages](../MODEL_ASSEMBLY.md#native-player-packages).

`model assembly --operation players --package PATH` lists the Quake III players in
a package or folder, with their skins, detail levels, sounds and what stops one
from opening. `model assembly --new --from-player NAME --package PATH --output
FILE.assembly.json` opens one as a new assembly: three package parts on
`tag_torso` and `tag_head`, the `--skin-name` skin (by default `default`) linked
to each part, and native animation from the player's `animation.cfg`. The package
is never written. `--operation doom3-entities --package PATH` lists the Doom 3
entityDefs with a head or attachments, and `--new --from-def NAME --package PATH
--output FILE.assembly.json` opens one with its head and attachments on their
joints (see [opening a Doom 3 entity](../MODEL_ASSEMBLY.md#opening-a-doom-3-entity)).
JSON `player.publication.arguments` holds the `player-review`
options that publish the player again. `animation-set --config-entry PATH` reads
an `animation.cfg` entry from `--package`; add `--config-entry-index N` when the
path is repeated. A missing player, model, `animation.cfg` or complete skin exits
4. See [opening a Quake III player](../MODEL_ASSEMBLY.md#opening-a-quake-iii-player).

`model assembly --tag-interpolation quake3|shortest-arc` (on `add`, `update` or
`animation-set`; `update` needs no `--part` for it) sets how attachment tags blend
between frames in previews and bakes. See
[attachment blend](../MODEL_ASSEMBLY.md#attachment-blend).

`model collision --operation place --instance entity:N` places collision through
a placed model entity's origin, angles and modelscale. Placement records the mesh
source in one `func_group`; `--operation placed --map MAP` lists those records as
`current`, `stale`, `other-source` or `invalid`, and `--operation refresh --map MAP
--output NEW.map` replaces every stale record from this mesh (or `--group entity:N`)
as one undo step each. See
[recorded placement and refresh](../MODEL_COLLISION.md#recorded-placement-and-refresh).

`model collision --operation fit-hull --name N [--profile quake3|doom3-trace]
[--max-faces K]` fits a convex hull within a face budget (`fit-animated-hull`
fits one in every frame); `--operation export-ase
--target doom3` writes an ASE with collision surfaces (`--package PATH` checks the
material's `collision` keyword), `--operation export-clipmodel --target doom3
--box N` a Doom 3 clip model and `--operation export-cm --target doom3
--model-path models/X.ase` a Doom 3 `.cm` collision model file. See
[convex hulls](../MODEL_COLLISION.md#convex-hulls) and
[Doom 3 collision](../MODEL_COLLISION.md#doom-3-collision).

`model assembly --operation weapon-review|weapon-export --weapon-name W
--weapon-part P` publishes a Quake III weapon set, with optional `--lod-levels N`
or `--lod-recipes` and repeatable `--sound NAME=PATH`, and `--operation
q2-player-review|q2-player-export --player-name N --body B --weapon W --q2-skin
NAME=IMAGE` a Quake II player, whose inputs may also be `package:PATH` entries. See [weapon packages](../MODEL_ASSEMBLY.md#weapon-packages)
and [Quake II player packages](../MODEL_ASSEMBLY.md#quake-ii-player-packages).

## Connect map entities

```sh
slopstudio --cli map connect maps/start.map --profile netradiant-custom --object entity:2 --object brush:0 --output maps/linked.map --json
slopstudio --cli map connect maps/start.map --object entity:2 --object entity:7 --kill-target --game quake --output maps/kill-linked.map --dry-run --json
```

`map connect` (alias `map connect-entities`) connects sources to the last selected
entity owner. The default keeps multi-source, destination-first naming. The NRC
profile requires exactly two selected objects and prefers the source's existing
`target` value, then the destination's `targetname`, then a unique classname-based
name. `--kill-target` uses those two-object rules with `killtarget` under every
profile; `--game quake|nexuiz|xonotic` supplies a compatible context. Without
`--game`, built-in map evidence determines the game. Quake II/III and Doom
contexts reject KillConnect. World primitives resolve to worldspawn for NRC
connections. JSON reports `connectionMode`, `profile`, `game`, `property`,
`targetname`, resolved `sourceEntities`, `targetEntity`, and `changedEntities`
(the directly edited entity count, before linked-copy propagation).

Use repeated `--object` selectors, or the existing `--select` spelling, in pick
order; do not mix spellings. `--input` may replace the positional map path.
Unknown options, repeated singleton options, empty values and ambiguous paths
are rejected. `--dry-run` prepares without writing; `--overwrite` authorises an
existing output. Both operations share the GUI's validation, locks and undo
transaction, and preserve the input file.

## Move brushes between map entities

```sh
slopstudio --cli map move-to-entity maps/start.map --object brush:12 --object brush:7 --output maps/moved.map --json
slopstudio --cli map move-to-world maps/start.map --object brush:12 --selected-only --output maps/world.map --json
slopstudio --cli map explode-entity maps/start.map --object entity:4 --rename-targetnames --output maps/pieces.map --json
slopstudio --cli map detail maps/start.map --object brush:12 --structural --policy trenchbroom --output maps/structural.map --json
```

`map move-to-entity` (alias `map move-primitives`) moves the `--object` brushes
and patches, and those of any given brush entity, into an existing entity that
keeps its keys, as **Move Primitives to Entity** does. `--target last` (the
default) and `--target first` choose the entity of the last or first `--object`;
`--target entity:N` names one, worldspawn included. A point entity cannot take
brushes. `map move-to-world --selected-only` moves only the given primitives to
the world, and `map explode-entity` gives every brush and patch of the given
brush entities an entity of its own with identical keys; `--rename-targetnames`
gives each new piece its own `targetname`. `map detail --structural --policy
trenchbroom` also moves the brushes out of brush entities, as TrenchBroom's
**Make Structural** does; `--policy detail` is the default.

Entities left empty go, and primitives keep their ids, groups and visibility.
Locked or linked objects, worldspawn for `explode-entity`, and a move with
nothing to do are refused with exit code 1 and write nothing; a bad `--target`
or `--policy` is a usage error (2). JSON reports `target`, `targetClass`,
`moved`, `movedBrushes`, `movedPatches`, `removedEntities` and `keptHidden`, or
`explodedEntities`, `createdEntities` and `movedPrimitives`, or `policy`,
`movedToWorld` and `flagsCleared`. See
[Edit Quake-family maps](levels.md#edit-quake-family-maps) for the editing workflow.

## Colour map entities

```sh
slopstudio --cli map entity-colour maps/start.map --object entity:3 --object brush:12 --colour "1 0.5 0" --output maps/orange.map --json
slopstudio --cli map entity-colour maps/start.map --object entity:5 --object entity:3 --normalise --output maps/normalised.map --json
slopstudio --cli map entity-colour maps/start.map --where class=light --normalise --each --output maps/lights.map --json
```

`map entity-colour` (alias `map entity-color`) writes the `_color` key of the
`--object` entities and of the entities holding the `--object` brushes and
patches, as **Set Entity Colour** and **Normalise Entity Colour** do. `--colour`
takes three numbers, as 0-1 fractions or 0-255 (spaces or commas), or `#rrggbb`;
a key already written as 0-255 stays 0-255, and a new one is written as
fractions. `--normalise` (or `--normalize`) scales the last object's colour so
its brightest channel is 1, black becoming white, and sets it on every target;
with `--each`, every entity normalises its own colour and ones without a
colour are skipped. `--where` picks the objects by query instead of
`--object`, and `--key` names another colour key, such as `color`.

World brushes add nothing (worldspawn is changed only when named itself), and
hidden entities are left out. A selection with nothing to colour, a last
object without a colour to normalise, and locked content are refused with exit
code 1 and write nothing; giving both or neither of `--colour` and
`--normalise`, or an unreadable colour, is a usage error (2). JSON reports
`mode`, `key`, `value` (what `source`, the target picked last, now holds),
`entities`, `changed`, `skipped`, `worldPrimitives` and `hidden`. An unchanged value
still writes the `--output` copy, with `changed` empty.

## Create map entities by class

```sh
slopstudio --cli map create-entity maps/start.map --class light --origin 64,0,96 --output maps/lit.map --json
slopstudio --cli map create-entity maps/start.map --class info_player_start --definitions defs/game.fgd --ray-origin 32,32,500 --ray-direction 0,0,-1 --view-direction 0,0,-1 --grid 16 --output maps/start-spawn.map --json
slopstudio --cli map create-entity maps/start.map --class func_door --object brush:12 --key speed=100 --output maps/door.map --json
```

`map create-entity` does what a **Create** command on the Levels page does,
such as **Create light**. `--class` must be a point or brush class of the
entity definitions: those of `--definitions` (a file or folder), or else the
built-in classes of the map's game. A point class goes at `--origin x,y,z`
exactly, or is placed against the map as **Paste at Cursor** places objects:
`--camera x,y,z` centres it on a camera, `--plane-point` with `--plane-normal`
and `--ray-direction` stands its definition box on a plane, and `--ray-origin`
with `--ray-direction` and `--view-direction` stands it on the first visible
brush the ray meets (add `--orthographic` for an orthographic view); these
take an optional `--grid`. A brush class makes the `--object` brushes and
patches, with those of given brush entities, into one; an entity left without
brushes goes. Repeat `--key key=value` for more keys, and `--context` names the
layer or group the new entity goes to (`default`, a layer, or a group to open).

The change is one undo step in the editor. A class the definitions lack,
worldspawn, a locked or hidden brush, one outside the open group, or a locked
layer is refused with exit code 4 and writes nothing; options that do not fit
the class, such as `--object` for a point class, are a usage error (2). JSON
reports `className`, `kind`, `entity`, `entityId`, `commandId` (the Levels
command's id), `definitions`, and `origin` and `placement` for a point class
or `brushes` and `patches` for a brush class.

## Expand and move map layers

```sh
slopstudio --cli editor scene select maps/start.map --objects brush:12 --expand-layers --json
slopstudio --cli editor scene move-to-layer maps/start.map --id LAYER-ID --objects brush:12,entity:3 --output maps/layered.map --json
slopstudio --cli editor scene move-to-layer maps/start.map --id default --objects brush:12 --output maps/default.map --dry-run
```

`editor scene select --expand-layers` does what **Expand Selection to Layers**
does on the Levels page: after the `--objects` pick (with `--selection`,
`--mode` and `--context` as usual), it adds every visible, unlocked object in
the layers of the picked objects, nested groups included, and writes nothing.
JSON adds `layers` (layer UUIDs, `default` for the Default layer) and
`skippedGroups`, the closed groups left out because a member is hidden or
locked.

`editor scene move-to-layer` does what **Move to Layer** does: `--id` names a
layer UUID or `default`, and the `--objects` move into it as one undo step. A
member of a closed group moves its whole group, and a brush or patch of a brush
entity moves its entity. It needs `--output`, takes `--dry-run`, and replaces an
existing file only with `--overwrite`. A group's UUID, a locked layer or locked
objects are refused with exit code 4 and write nothing; worldspawn or an unknown
selector is a usage error (2). JSON reports `moved` with `layer`, `objects`,
`released` (brushes that now follow their entity), `groups`, `alreadyThere`,
`worldspawn` and `changed`; objects already in the layer leave the map as it
was. See [Work with layers](levels.md#work-with-layers) for the editing workflow.

## Keep groups for TrenchBroom

```sh
slopstudio --cli editor scene list maps/tb.map --json
slopstudio --cli editor scene save maps/start.map --scene-format trenchbroom --output maps/start-tb.map --json
slopstudio --cli editor scene save maps/start-tb.map --scene-format slopstudio --output maps/start.map --overwrite
```

A map that TrenchBroom saved opens with its layers, groups and linked groups in
the scene, read from its `_tb_` keys, and `editor scene list` reports the scene
with `storage` `trenchbroom`. `editor scene save` writes the map again;
`--scene-format trenchbroom` writes its layers and groups as TrenchBroom's
`func_group` entities too, so TrenchBroom opens it with the same groups and
linked groups, and `--scene-format slopstudio` keeps them in SlopStudio's scene
note alone. Every other writing `editor scene` operation takes the same option;
without it a map keeps the form it opened with. JSON reports the form written as
`sceneStorage`. WADs refuse `trenchbroom` (exit code 2). See
[Share layers and groups with TrenchBroom](levels.md#share-layers-and-groups-with-trenchbroom).

## Import maps and export copies

```sh
slopstudio --cli map import maps/start.map --from maps/room.map --output maps/start-room.map --json
slopstudio --cli map import maps/start.map --from maps/old.bsp --output maps/start-old.map --dry-run --json
slopstudio --cli editor scene omit-from-export maps/start.map --id LAYER-ID --omit true --output maps/start-marked.map
slopstudio --cli map export maps/start-marked.map --output build/start-export.map --json
slopstudio --cli map copy maps/start.map --object brush:12 --object entity:3 --standalone --worldspawn-keys --output maps/piece.map
```

`map import` does what **Import Map…** does: it adds every brush, patch and
entity of `--from` at their own coordinates as one undo step and saves the
result to `--output`. The other map's worldspawn brushes join this map's
worldspawn and its worldspawn keys are left out. Complete groups and linked
groups keep their structure, but layers are not recreated: everything joins the
creation layer, or the group `--context UUID` opens. Names this map already uses
(`targetname`, `target`, `killtarget` and the other target keys) get the next
free number, `door` becoming `door1`; `--keep-target-names` keeps them. A `.bsp`
is converted to a `.map` with the SlopMap3 convert profile first, for the game
its header names; add `--workspace-root` for a project's compiler paths, game
and installation folder, or `--game KEY` (such as `et` or `jk2`) to choose
between games that share a BSP format. JSON reports the `preview` counts and
`renamedTargets`, the `imported` objects and, for a `.bsp`, the `conversion`
command and exit code. Different brush formats, patches in a map that is not
Quake III, Quake and Quake II `.bsp` files, and WADs are refused with exit
code 4.

`map export` writes a copy of the map to `--output` and leaves the source as it
was; the source's own path is refused (exit code 4). Layers marked with
`editor scene omit-from-export --omit true`, or the **Omit from export** box,
are left out with everything in them. Repeat `--omit-layer NAME` to leave out
more layers, or use `--include-omitted` to keep marked ones. JSON reports
`omittedLayers` and `omittedObjects`. Both commands take `--dry-run` and need
`--overwrite` to replace a file. See
[Import and export maps](levels.md#import-and-export-maps).

## Read and set map properties

```sh
slopstudio --cli map inspect maps/start.map --json
slopstudio --cli map properties maps/start.map --game-root C:/Games/Quake --json
slopstudio --cli map properties maps/start.map --soft-bounds "-2048 -2048 -512 2048 2048 1024" --enable-mod hipnotic --output maps/start-props.map
```

`map inspect --json` reports Map Info in `statistics`: `groupEntityCount`,
`inGameEntityCount`, `inGameGroupEntityCount`, `patchCount` and
`entityClasses`, one `{className, count, groupCount, inGameCount}` per class,
sorted by name; the text report lists the classes under **Entity classes**.
Its `mapProperties` object holds what the **Map** tab shows: `softBounds`
(`mode` `game`, `custom` or `none`, the bounds in force, `gameDefault`,
`outsideCount` and up to 256 `outsideObjects`), `mods` and `layers`.
Its `healthReport` object holds the geometric and structural **Health** checks.

`map properties <map>` prints the same soft bounds, mods and layer summary;
`--game-root DIR` adds `availableMods`, the folders of an installation that
are not a game's own (`--game KEY` leaves out only that game's folder). To
change the map, `--soft-bounds game|none|"minX minY minZ maxX maxY maxZ"`
sets TrenchBroom's `_tb_soft_map_bounds` worldspawn key (game takes it away),
and `--mods "a;b"`, `--no-mods`, repeatable `--enable-mod NAME` and
`--disable-mod NAME` set `_tb_mod`. Each change is one undo step, written to
`--output` with `--dry-run` and `--overwrite` as other map commands; JSON
lists the `changed` settings. Doom maps report but refuse changes with exit
code 4, as does disabling a mod that is not enabled; option mistakes exit 2.
See [Check maps and entities](levels.md#check-maps-and-entities).

## List, inspect and export game and mod packs

```sh
slopstudio --cli map packs --json
slopstudio --cli map packs --engine idtech2 --json
slopstudio --cli map pack-inspect quake --mods mod-quake-ad,mod-quake-copper --export-fgd quake_ad.fgd --overwrite
slopstudio --cli map pack-detect maps/start.map --json
slopstudio --cli map new --game quake --mods mod-quake-ad --preset room --output maps/crypt.map --json
slopstudio --cli entity validate maps/crypt.map --pack quake --mods mod-quake-ad --json
```

`map packs` lists all 31 built-in idTech 1–4 game packs and 42 compatible mod
packs, optionally filtered by `--engine idtech1|idtech2|idtech3|idtech4` or
`--game <gamePackId>`, and scans repeatable `--custom-dir` folders for custom
`.sloppack.json` packs and TrenchBroom `GameConfig.cfg` files. `map
pack-inspect <gamePackId>` layers compatible `--mods` (or repeatable `--mod`),
inspects an entity class (`--class NAME`) or DoomEd thing (`--thing NUM`), or
exports the resolved pack via `--export-json`, `--export-fgd` or `--export-def`.
`map pack-detect <map>` detects the best matching game and mod packs from a
map's headers, UDMF namespace, DoomEd things, entity classes and `_tb_mod`
folders. `map new` accepts any built-in game pack ID (including `doom-udmf`)
with optional `--mods`, and `entity validate` accepts `--pack` and `--mods` as
an alternative to `--definitions`. See [Game and mod packs](levels.md#game-and-mod-packs).

## Check and repair map health

```sh
slopstudio --cli map repair maps/start.map --json
slopstudio --cli map repair maps/start.map --kind duplicate-brush --kind off-grid-vertices --output maps/start-clean.map --dry-run
slopstudio --cli map repair maps/start.map --ignore duplicate-brush:brush:4 --output maps/start-ignored.map
```

`map repair <map>` runs the same geometric and structural checks shown on the
Levels **Health** tab: `duplicate-brush`, `micro-brush`, `redundant-planes`,
`off-grid-vertices` (`--grid N`, default `1`, `0` disables),
`broken-texture-axes`, `mixed-contents-brush`, `empty-entity`, `empty-group`,
and `outside-soft-bounds`. Filter by repeatable `--kind KIND` (or comma-separated
kinds) and include per-map ignored entries with `--include-ignored`.

Without `--output`, `map repair` inspects the map without changing it. With
`--output`, it applies automatic fixes for every matching fixable issue in one
undo step (and optionally updates `_slopstudio_ignored_issues` on worldspawn via
repeatable `--ignore ID` and `--unignore ID`), then writes the repaired map.
Supports `--dry-run` and `--overwrite`. See
[Check maps and entities](levels.md#check-maps-and-entities).

## Check idTech4 map scripts

```sh
slopstudio --cli map script base/maps/test/lab.map --script-folder base/script --json
slopstudio --cli map script q4base/maps/game/airdefense1.map --package q4base --json
slopstudio --cli map script-graph q4base/maps/game/airdefense1.map --package q4base --scope start --svg airdefense1-flow.svg --overwrite
slopstudio --cli map script-add-function base/maps/test/lab.map map_lab::open_door --output base/maps/test/lab.script --overwrite --dry-run
slopstudio --cli map script-new base/maps/test/lab.map --output base/maps/test/lab.script
```

`map script <map>` discovers an idTech4 map's script (Doom 3 `maps/x/y.script`,
Quake 4 `scripts/maps/y.script`, worldspawn's `script` key, or `--script FILE`)
from loose files or repeatable `--package <pk4-or-dir>` inputs, together with
`#include` targets, game scripts, and `.def` animation frame hooks. It reports
what the **Levels** page shows: the script's functions (with call/thread edges,
entity references, and triggers), what runs at map start, each entity's
script-call keys (`call`, `call*`, `script_*`, `call_*`, `spawn_script_*`,
`enter_script`, `exit_script`, `gui_parm_script*`) resolved to a function or
reported missing, `.def` animation frame hooks, and every `$name` or
`sys.getEntity` reference (including dynamic prefix matches). `--include-script
FILE` (repeatable) and `--script-folder DIR` add extra scripts; JSON lists
unresolved `#include` paths in `missingIncludes` alongside `functions`,
`calls`, `animHooks`, `entityReferences`, `variables`, `startFunctions` and
`issues`.

`map script-graph <map>` builds the layered execution and entity flow graph
shared with the **Levels** **Map Script** workbench, returning structured JSON
(`nodes`, `edges`, `clusters`, `bounds`) and optionally writing a deterministic
SVG diagram via `--svg FILE` (`--light` switches from the default dark studio
palette; supports `--dry-run` and `--overwrite`). Filter the graph with
`--scope all|start|focus|problems`, `--focus NAME|entity:ID|NODE_ID`,
`--depth 1..12`, `--search TEXT`, `--include-vars`, `--include-utilities`,
`--no-entities`, `--no-group-entities`, `--no-anim-hooks`, `--no-external`, and
`--no-unreferenced`, plus `--package`, `--script`, `--include-script`, and
`--script-folder`.

`map script-add-function <map> <name>` adds an empty function so a call key
resolves, leaving the rest of the script as it was, and writes the result to
`--output`; JSON gives the caret `line` and `column`, `insertedText` and
`createdNamespaces`, or `alreadyDefined` with `definedIn` when the program has
the function. `map script-new <map>` writes a new script and reports the
`worldspawnKey` and `mainFunction` to add to worldspawn. Both take `--dry-run`
and need `--overwrite` to replace a file. Maps that are not idTech4 exit with
code 4; option mistakes exit 2. See
[Map scripts for idTech4](idtech4-scripts.md).

## Export geometry as OBJ

```sh
slopstudio --cli map export-obj maps/start.map --package baseq3 --output build/start.obj --json
slopstudio --cli map export-obj maps/start.map --object brush:12 --group material --output build/piece.obj --dry-run
slopstudio --cli map export-obj maps/start.map --package baseq3 --material-paths export --ignore sky1 --output build/start.obj --overwrite
```

`map export-obj` does what **Export Map as OBJ…** does, or, with repeatable
`--object entity:id|brush:id|patch:id`, **Export Selection as OBJ…**: it writes
the brushes and patches as a Wavefront `.obj`, with a `.mtl` library of the
same name beside it. `--group object|material|single` gathers faces per brush
and patch (the default), per material or into one mesh; `--groups` writes `g`
records instead of `o`; `--no-weld` keeps corners apart; `--triangulate`
writes triangles; `--no-mtl` leaves the library out; `--short-material-names`
keeps the last 20 characters of each name; `--z-up` keeps the map's axes
instead of Y up. Tool materials (caulk, clip, trigger, hint, skip, origin,
nodraw and others) are left out: add more with repeatable `--ignore NAME`, or
keep them with `--no-default-ignores`. `--package` names the package or folder
that holds the images, for texture sizes, colours and `map_Kd` paths;
`--material-paths export` writes those paths relative to the `.obj`, from the
package folder or `--material-root`. Hidden objects and layers marked
**Omit from export** are left out of whole-map exports (`--omit-layer`,
`--include-omitted`); view filters do not apply. Positions are in map units,
one map unit to one OBJ unit. A name with spaces gets a library named with
underscores (`my room.obj` uses `my_room.mtl`). `--engine idTech3` reads a
classic-format Quake III map with no Quake III evidence of its own as Quake
III, so its `textures/` images resolve. JSON reports `brushes`, `patches`, `polygons`,
`triangles`, `vertices`, `materials`, `ignoredFaces`, `omittedLayers`,
`unsizedMaterials` and `unresolvedMaterials`. It takes `--dry-run` and needs
`--overwrite` to replace either file; Doom maps are refused with exit code 4.
See [Export geometry to a modeller](levels.md#export-geometry-to-a-modeller).

## Repeat a compile and set launch arguments

```sh
slopstudio --cli compiler rerun --last maps/start.map --workspace-root . --json
slopstudio --cli launch profiles --json
slopstudio --cli launch profile-set user-dev --name "Developer" --arguments "+set fs_game {mod} +set developer 1 +devmap {map}" --engine idTech3
slopstudio --cli launch extra-args --arguments "+set developer 1"
slopstudio --cli launch plan --map start --launch-profile user-dev --json
```

`compiler rerun --last <map>` replays the map's newest saved compile, as
**Re-run Last Compile** does: it looks in `.slopstudio/compiler-runs` under
`--workspace-root` and the map's folder, and saves the new run beside the one it
repeats (or at `--manifest`). JSON adds `replayedManifestPath`; no saved run of
the map exits with code 3. A saved run can come from someone else, so its
program must be one of your configured compilers for its game (`compiler
set-path`, `--compiler-search-paths`, SlopStudio's compiler folders or PATH) or
trusted before for that project; otherwise the command exits with code 4,
prints the command line and JSON `programTrust`, and `--trust-programs` trusts
it in your settings and replays it. `launch profiles` lists the built-in launch profiles
and your own, with the tokens `{map}`, `{mod}`, `{basedir}`, `{bsp}`, `{iwad}`
and `{warp}`. `launch profile-set <id> --name NAME --arguments "LINE"` adds or
replaces one of your profiles (`--engine idTech1|idTech2|idTech3|idTech4|any`); a
built-in id, a repeated name, an unknown token or an unclosed quote exits with
code 4. `launch profile-remove <id>` removes one. `launch extra-args` shows the
extra arguments of the selected installation (or `--installation ID`), and
`--arguments "ARGS"` or `--clear` sets them, as the Build page's **Extra
arguments** field does. Changes take `--dry-run`. `launch plan` and `launch
run` add the saved extra arguments unless you pass `--extra-args`, which is now
split as a shell would, so quotes keep spaces. See
[Build again](build-and-launch.md#build-again).

## Replay level edits

For a one-off unique copy or array, use the same operation as **Duplicate, Make
Unique** in the editor:

```sh
slopstudio --cli map duplicate maps/start.map --object brush:0 --object entity:2 --make-unique --delta 64,0,0 --copies 3 --output maps/copied.map --json
```

`--make-unique` clones partial brush/patch entity owners and remaps copied names
and target references together, including outgoing references. It accepts
Quake-family text maps. Each array copy gets fresh names. `map clone` is an alias;
JSON reports `cloneMode` as `make-unique` or `ordinary`.
`--dry-run` validates without writing; existing outputs require `--overwrite`.
See [duplication](levels.md#edit-quake-family-maps) for the editing workflow.

**Copy Repeat Recipe** in Levels exports a recorded sequence for automation:

```sh
slopstudio --cli map repeat maps/start.map --recipe repeat.json --object brush:0 --output maps/repeated.map --json
```

The shared core validates the entire sequence before saving. Repeated `--object`
selectors, group `--context`, `--texture-lock on|off`, `--allow-valve220`,
`--dry-run` and `--overwrite` are supported. JSON map results expose
`map.repeatRecipe`; reopened maps have no session recipe. See
[Repeat object commands](../LEVEL_REPEAT.md) for the schema and bounded coverage.

## Copy and cut map geometry

`map copy-surface --format map` exports ordered `.map` face records from repeated
`--target face:brushId:faceNumber` options. `paste-surface --clipboard faces.map`
auto-detects them and defaults to `--mode attributes`: last face supplies values,
target contents remain, and absent source surface flags/value preserve the target.
The default JSON copy and parameter paste remain available. See
[face clipboard examples](../LEVEL_PASTE.md#cli) for output protections and limits.

`map copy <map> --object brush:0 --output fragment.map` exports selected objects
as `.map` text. `map cut <map> --object entity:1 --clipboard fragment.map --output
remaining.map` exports them and saves the remaining map. Repeat `--object` for
brushes, patches or entities. Create output directories first; existing files
require `--overwrite`, including dry runs. Cut JSON reports `clipboardWritten`
and `mapWritten` separately, so a saved fragment is recoverable if the map save
fails. See [object clipboard examples](../LEVEL_PASTE.md#cli). Add `--standalone`
to wrap the copied world brushes in a worldspawn block, as **Export Selection as
Map…** does, and `--worldspawn-keys` to copy the source's worldspawn keys too;
see [Import maps and export copies](#import-maps-and-export-copies).

## Select level objects by hierarchy or source line

`map select-siblings <map> --object brush:12` returns selectable siblings;
`map select-lines <map> --line "42,57"` finds objects in the loaded source text.
Repeat **--object** or **--line** for multiple inputs. Both accept **--context**
for an open group and repeated **--exclude** selectors for external filters.
They are read-only queries: JSON includes `selection`, `sourceSha256`,
`queryOnly: true` and `mapWritten: false`. Pass returned selectors to normal map
authoring commands. See [Select by hierarchy or source line](levels.md#select-by-hierarchy-or-source-line)
for ownership, group, source-snapshot and undo behaviour.

## Query level objects and faces by type

`map select-type <map> --object brush:12` matches every selected owner's exact
class. With no non-world owner, supply **--material** to query matching brushes
and patches. **--mode faces --object entity:2 --material stone** returns matching
faces while retaining object selectors. **vertices** and **edges** modes are
no-ops. Repeated **--exclude** and **--context** supply view/group boundaries.
The read-only JSON response includes `matchedClasses`, `materialFallback`,
`componentSelectionChanged`, component `sets`, reusable face `selectors` and
one-based `surfaceTargets` for **map copy-surface**, **map paste-surface** and
material commands. Pass each surface selector as **--target**; component
selectors remain zero-based and use the component-transform syntax.
See [Select all of a type](levels.md#select-all-of-a-type) for exact matching,
material fallback, ownership, visibility and history rules.

## Query textured level surfaces

`map select-textured <map> --material stone` adds matching brush faces as
independent surface picks and matching patches as whole object picks. Repeated
**--object** and **--face face:brushId:faceNumber** supply existing picks to
preserve; face numbers are one-based. The query does not add parent brushes,
change component handles or replace other picks. Matching ignores case and
preserves whitespace. A no-match result leaves the supplied picks unchanged.

New matches respect hidden objects, locks, repeated **--exclude** filters and
the **--context** open-group boundary. Closed groups must be opened first.
Existing hidden picks remain in the response; check their editability before
using them for authoring. The combined face and matching patch result is limited
to 16,384 targets; overflow or invalid brush geometry fails the complete query.

JSON includes `faces`, `matchedPatches`, `selection`, `originalSelection`,
`addedFaces`, `addedPatches` and `surfaceTargets`. Pass each returned surface
target to **map paint-material --target**, **map copy-surface --target** or a
compatible **map paste-surface --target** workflow. `surfaceTargets` includes
the independent face picks and matching patches, without expanding unrelated
object picks. The response also includes `sourceSha256` and
`brushGeometrySha256`: re-query after source or geometry changes rather than
reusing stale face indices. Queries do not write a map or package draft.

**--within-selection** limits new matches to the **--object** objects (their
brushes and patches, and those of an entity), as the **Find** button of
**Find and Replace Textures…** does for **Selected objects**; JSON then reports
`withinSelection: true`.

**Status: Partial.** The shared query, the CLI and the **Select Textured**
viewport action share one service. See
[Select textured surfaces](levels.md#select-textured-surfaces).

## Find and replace level textures

`map replace-texture <map> --from base/wall --to base/metal --output out.map`
replaces every use of a texture, compared without case, on brush faces,
patches, or Doom wall textures and flats, as one edit. Repeated
**--object kind:id** limits it to those objects; repeated
**--face face:brushId:faceNumber** (one-based, as **map select-textured**
prints it) limits it to those faces instead, with **--context GROUP** to open a
group first. The two cannot be combined.

```sh
slopstudio --cli map select-textured room.map --material base/wall --json
slopstudio --cli map replace-texture room.map --from base/wall --to base/metal --face face:6:5 --face face:9:5 --output room-metal.map
```

Hidden and locked objects, and anything outside **--context**, keep their
textures; they are counted in `skipped` instead of failing the command. JSON
adds `replaced`, `skipped`, `scope` (`map`, `selection` or `picks`) and
`targets`, the surfaces in scope that used the texture. A missing face, a
`--face` that is not a brush face, or nothing in scope using the texture fails
without writing. **Find and Replace Textures…** in Levels uses the same
service; see [Find, replace and reveal textures](levels.md#find-replace-and-reveal-textures).

## Move, rotate and scale textured faces

Pass the `faces` from **map select-textured** to **map transform-components**
with repeated **--face face:brushId:faceNumber** to transform those faces
without selecting their brushes:

```sh
slopstudio --cli map select-textured room.map --material stone --json
slopstudio --cli map transform-components room.map --face face:6:5 --face face:9:5 --operation move --delta 0,0,16 --uv-lock on --output raised.map
```

**--face** can be combined with **--set** in the same edit and accepts the same
`move`, `rotate`, `scale` and `shear` options; `snap` refuses it.
**--context GROUP** opens a group before the picks are checked. A pick on a
hidden, locked or closed-group brush, a missing face, or picks on more than 256
brushes fail with exit code 2 and write nothing. JSON adds `faces` (the picks
after the edit, which may have new face numbers), `brushGeometrySha256`,
`retiredFaces` and `parentBrushesSelected: false`. Pass the new `faces` to the
next command to keep working on the same surfaces. See
[Transform independently picked faces](levels.md#transform-independently-picked-faces).

## Step textures by Radiant increments

`map align-textures` takes NetRadiant Custom's Surface Inspector steps.
**--scale-step U,V** adds each increment to the texture scale of every selected
face, keeping the texture origin in place; a scale that would reach zero flips
its sign instead, and `0` leaves that axis alone. **--degrees N** turns about
each face centre, or about the texture origin with **--anchor origin**:

```sh
slopstudio --cli map align-textures room.map --object brush:12 --scale-step -0.5,0 --output narrower.map --json
slopstudio --cli map align-textures room.map --face 12:3 --degrees -45 --anchor origin --output turned.map
```

Brush-primitive faces need **--package** or **--texture-size** for a scale step,
as patches do for a turn. Patches multiply their coordinates by a positive step
and divide them by a negative one. **--anchor** goes only with **--degrees**.
JSON reports `operation` (`scale-step` or `degrees`) and, for turns, `anchor`
(`centre` or `origin`). `editor controls <profile>` reports the profile's
`surfaceRotationStep` and `surfaceRotationPivot` (`face-centre` or
`texture-origin`). See
[Step textures by Radiant increments](levels.md#step-textures-by-radiant-increments).

## Move and flip textures as a camera sees them

`map align-textures` also takes the Levels camera's texture moves and flips,
for a camera looking along **--camera-yaw** degrees (0 along +X, turning
anticlockwise) and **--camera-pitch** degrees (up positive, -90 to 90), both 0
when left out. **--camera-shift RIGHT,UP** moves each selected face's texture
RIGHT texels across the view and UP texels up it, along whichever of the
face's texture axes runs most nearly that way. **--camera-flip horizontal** or
**vertical** mirrors the axis running across or up the view, about the middle
of each face:

```sh
slopstudio --cli map align-textures room.map --face 12:3 --camera-shift 0,16 --camera-yaw 90 --camera-pitch -20 --output moved.map --json
slopstudio --cli map align-textures room.map --object brush:12 --camera-flip horizontal --camera-yaw 45 --output flipped.map
```

Brush-primitive faces and patches need **--package** or **--texture-size** for
a move; flips need no image. **--camera-yaw** and **--camera-pitch** go only
with these two operations. JSON reports `operation` (`camera-shift` or
`camera-flip`), `cameraYaw` and `cameraPitch`. See
[Move and flip textures from the camera](levels.md#move-and-flip-textures-from-the-camera).

## Turn textures clockwise by fixed steps

`map align-textures --clockwise N` turns each selected face's texture N
degrees clockwise as seen from the face's front, about the texture origin, as
the Levels **Rotate Textures** commands do. A negative N turns
counter-clockwise. The direction holds on classic, Valve 220 and
brush-primitive faces and on patches, whether the texture reads the right way
round or mirrored:

```sh
slopstudio --cli map align-textures room.map --object brush:12 --clockwise 15 --output turned.map --json
slopstudio --cli map align-textures room.map --face 12:3 --clockwise -90 --output turned.map
```

Patches need **--package** or **--texture-size**; faces need no image.
**--anchor** and the camera options do not go with **--clockwise**. JSON
reports `operation` `clockwise`, `anchor` `origin` and `clockwiseDegrees`. See
[Rotate textures by fixed steps](levels.md#rotate-textures-by-fixed-steps).

## Reset textures

`map align-textures` resets every selected face in one pass, whatever its
format, at U,V map units per texel with no shift or rotation.
**--reset-alignment U,V** keeps each face's kind, as the Levels **Reset Texture
Alignment** command does: classic faces natural, Valve 220 and brush-primitive
faces in their own plane, patches their natural spread. **--radiant-reset U,V**
resets as **Radiant Texture Reset** does: Valve 220 and brush-primitive faces
take their plane's own basis and patches are capped:

```sh
slopstudio --cli map align-textures room.map --object brush:12 --reset-alignment 1,1 --output reset.map --json
slopstudio --cli map align-textures room.map --object entity:4 --radiant-reset 0.5,0.5 --package ./assets --output reset.map
```

Instead of an operation, Reset Textures values set absolute numbers, as the
Levels **Reset Textures…** window does: **--set-scale-u N**, **--set-scale-v N**,
**--set-shift-u N**, **--set-shift-v N** and **--set-rotation N** for each value
to set, and **--rename NAME** for a new texture. They act on the **--object**
and **--face** selection, or on the **--whole-map** (its visible, unlocked
surfaces in the open group), and **--only-texture NAME** keeps them to the
surfaces using one texture, ignoring case and a leading `textures/`. Patches
take only the new name:

```sh
slopstudio --cli map align-textures room.map --whole-map --only-texture base_wall/concrete --rename base_wall/metal --set-scale-u 0.5 --set-scale-v 0.5 --output retextured.map --json
```

Brush-primitive faces need **--package** or **--texture-size** for a reset or
for values, as patches do for a reset. A scale of 0, a texture name with spaces
or quotes, and a request that sets nothing are refused. JSON reports
`operation` (`reset-alignment`, `radiant-reset` or `reset-textures`), and for
Reset Textures `scope` (`selection` or `map`), `targetFaces`, `targetPatches`,
`renamed` and the `set` values. See
[Reset textures](levels.md#reset-textures).

## Fit and project textures

**--fit U,V --keep-proportions**, with exactly one of U and V set to 0, fits
the other axis and scales the 0 axis by the same factor, starting it at the
face's edge, so the texture keeps its proportions, as the Levels **Fit Texture
Width** and **Fit Texture Height** commands do. Without
**--keep-proportions** a 0 axis is left as it is.

**--project** lays the default texture flat over each selected face and patch,
with no shift or rotation, at the map's default scale (0.5 for Quake III, 1
otherwise) or **--project-scale U,V** map units per texel. **--project axial**
projects each face along the world axis it looks down most and each patch
along the axis nearest its facing. **--project x**, **y**, **z**, **-x**,
**-y** or **-z** projects along that world axis, pointing out of the faces that
show the texture the right way round, as a 2D view does from its side (Top
`z`, Front `-y`, Side `x`). **--project camera** projects back towards a
camera at **--camera-yaw** and **--camera-pitch**, and
**--project-direction X,Y,Z** along any direction:

```sh
slopstudio --cli map align-textures room.map --face 12:3 --fit 2,0 --keep-proportions --package ./assets --output fitted.map
slopstudio --cli map align-textures room.map --object brush:12 --project z --output projected.map --json
slopstudio --cli map align-textures room.map --object brush:12 --project camera --camera-yaw 45 --camera-pitch -30 --output projected.map
```

Faces the direction runs along, and patches it flattens to a line, keep their
mapping, as do classic faces whose format cannot hold the projection; a
request that would change nothing else is refused. Brush-primitive faces and
patches need **--package** or **--texture-size** for a projection, and every
face but a brush-primitive one needs it for a fit. JSON reports
`keepProportions` for a proportional fit, and for a projection `projection`,
`scale`, the unit `direction`, `skippedEdgeOn` and `skippedClassic`. See
[Fit and project textures](levels.md#fit-and-project-textures).

## Read and set face flags

`map face-flags` reads or changes the content flags, surface flags and value
of Quake II and Quake III brush faces, as the **Flags** section of the Levels
**Surfaces** tab does. Name faces with **--object brush:ID** or **entity:ID**
and **--face brushId:faceNumber** (face numbers start at one); both repeat.

Without a change, it reports each face's flags by name, and with no faces the
names the map's game gives its flags:

```sh
slopstudio --cli map face-flags base.map --face 3:1 --json
slopstudio --cli map face-flags base.map --json
```

To change them, give **--set-content**, **--clear-content**, **--set-surface**
or **--clear-surface** with comma-separated flag names or numbers (decimal or
**0x** hex), **--value N** for the surface value, or **--clear-all** to clear
every flag but detail and set the value to 0, as NetRadiant Custom's **Unset**
does. Bits you do not name stay as they are, so a change works on faces whose
flags differ. A change needs **--output**:

```sh
slopstudio --cli map face-flags base.map --object brush:3 --set-content playerclip --clear-surface light --output base-clip.map
slopstudio --cli map face-flags base.map --face 3:2 --set-surface light --value 300 --output base-light.map --json
```

The detail flag belongs to whole brushes, so use `map detail` for it. Quake
maps, hidden faces, locked layers and faces outside the **--context** group are
refused and nothing is written. A changed flag word is written as a signed
32-bit number, so the top bit (`n64_scroll_flip`, `nodrop`) appears as a
negative number that every compiler reads. The change is one undo step and supports
**--dry-run** and **--overwrite**. JSON reports `game`, `changedFaces`,
`brushes`, the bits set and cleared by name and the `value`. See
[Set face flags](levels.md#set-face-flags).

## Read and set texture values

`map face-attributes` reads or sets the texture offset, scale and rotation of
brush faces, as the **Face** section of the Levels **Surfaces** tab does. Name
faces with **--object brush:ID** or **entity:ID** and
**--face brushId:faceNumber** (face numbers start at one); both repeat.

Without a change, it reports each face's values as its format stores them, and
what the **Face** section shows for them all, with values that differ as
`null`:

```sh
slopstudio --cli map face-attributes base.map --face 3:1 --json
```

To change them, give one or more of **--offset-u**, **--offset-v** (texels),
**--scale-u**, **--scale-v** (map units per texel, never 0) and **--rotation**
(degrees), and **--output**. Every named face takes the values in its own
format and keeps the others:

```sh
slopstudio --cli map face-attributes base.map --object brush:3 --scale-u 0.5 --scale-v 0.5 --output base-fine.map
```

**--pivot X,Y,Z** keeps that map point's place on the texture through a new
scale or rotation, as the section's turn and stretch handles do, and
**--move U,V** then moves the texture by texels:

```sh
slopstudio --cli map face-attributes base.map --face 3:2 --rotation 30 --pivot 0,64,128 --move 8,0 --output base-turned.map --json
```

Brush-primitive faces need their image size: **--package** (with **--palette**
where the game uses one) or **--texture-size W,H**. A zero scale, hidden faces,
locked layers and faces outside the **--context** group are refused and nothing
is written. The change is one undo step and supports **--dry-run** and
**--overwrite**. JSON reports `changedFaces`, `brushes`, the values `set`,
`move`, `pivot` and each face's values after the change. See
[Use the Face inspector](levels.md#use-the-face-inspector).

## List and edit texture coordinates

`map edit-uv` works on one brush face's outline or one patch's control points
in texture space, as the Levels **UV Editor** does. Name the surface with
**--target face:brushId:faceNumber** (face numbers start at one) or
**--target patch:id**. Coordinates are in texels, U to the right and V down
the image.

Without a change, it lists each point's number, world position and texel
coordinates (and repeats, when the image size is known):

```sh
slopstudio --cli map edit-uv base.map --target face:3:1 --json
```

Give one change and **--output**:

- **--move-point N --to U,V** moves a face's whole texture so point N reads
  U,V, or sets patch control point N to U,V.
- **--offset U,V** adds to every coordinate; on a patch, **--points 1,4,7**
  chooses the points.
- **--rotate DEG** turns clockwise as the **UV Editor** draws texture space
  (negative turns anticlockwise), about **--anchor N** or else the centre of
  the points that turn.
- **--stretch U,V** multiplies the texels across the surface along U and V
  (2 halves the texture there), and **--skew-u K** or **--skew-v K** adds K
  texels of U for each texel of V away from the pivot (or of V for each texel
  of U), as the camera's **UV** tool does. Both work about **--pivot U,V**, or
  else the centre of the points that change. A face's stretch sets its scale
  values, so a classic face stays classic; a classic face takes a skew only
  with **--allow-valve220**.

On a patch, **--rows 1,3** and **--columns 2** choose whole rows and columns
of control points, alongside or instead of **--points**, for **--offset**,
**--rotate**, **--stretch** and the skews.

```sh
slopstudio --cli map edit-uv base.map --target face:3:1 --rotate 15 --anchor 1 --output base-turned.map
slopstudio --cli map edit-uv curves.map --target patch:0 --move-point 5 --to 32,16 --texture-size 128,128 --output curves-uv.map --json
slopstudio --cli map edit-uv base.map --target face:3:1 --stretch 2,1 --pivot 0,0 --output base-stretched.map
```

Brush-primitive faces and patches count repeats, so they need **--package**
(with **--palette** where the game uses one) or **--texture-size W,H**. A
classic face that cannot hold a turn exactly (its texture is scaled
differently along U and V) takes the nearest classic mapping, keeping the
anchor, unless **--allow-valve220** converts it to Valve 220. Hidden faces and
patches, locked layers and targets outside the **--context** group are refused
and nothing is written. The change is one undo step and supports **--dry-run**
and **--overwrite**. JSON reports `format`, `material`, `imageSize`, `points`
(after the change), `fit` (`exact`, `converted`, `approximated` or
`unchanged`) and, for a turn, stretch or skew, the `pivot`, with the
`stretch` factors or the `skew`. See
[Edit texture coordinates in the UV Editor](levels.md#edit-texture-coordinates-in-the-uv-editor)
and [Drag textures with the UV tool](levels.md#drag-textures-with-the-uv-tool).

## Round level geometry to the grid

`map round-to-grid` rounds each brush vertex, patch control point and
point-entity origin of the **--object** objects onto **--grid**, as Radiant's
Snap To Grid and the Levels page's **Round Selection to Grid** do. Brush
entities round their brushes and patches and keep their origin key. Repeat
**--set** to round only picked components instead:

```sh
slopstudio --cli map round-to-grid room.map --object brush:12 --object entity:3 --grid 8 --output rounded.map --json
slopstudio --cli map round-to-grid room.map --set brush:12/vertex/0,3 --grid 16 --uv-lock fit --output rounded.map
```

Hidden objects and brushes the grid would collapse are left as they were and
listed under `skipped`; when every object is refused the command fails and
writes nothing. **--set** components are all or nothing, and
**--allow-collapse** lets their corners merge. **--uv-lock off|on|fit**,
**--allow-valve220** and **--context GROUP** behave as they do for
**map transform-components**: `on` keeps every corner's texture coordinates or
refuses, `fit` keeps three corners of a face that cannot hold them all. JSON
reports `brushes`, `patches`, `entities`, `collapsedVertices`, `fittedFaces`,
`skipped` and the save fields.

**Status: Partial.** The shared service, the CLI and the Levels command share
one code path. See [Edit Quake-family maps](levels.md#edit-quake-family-maps).

## Nudge level objects and components

`map nudge` is the command line form of the Levels page's **Nudge** commands. It
moves the **--object** objects, or the repeated **--set** components, by
**--steps** grid steps of **--grid** units (1 and 16 by default) towards
**--direction**: `left`, `right`, `forward`, `back`, `depth-up`, `depth-down`,
`z-up` or `z-down`. The direction resolves as it does in a view: **--view top**,
**front** or **side** names a plan view (top by default), and
**--camera-yaw** with **--camera-pitch** names a camera looking that way in
degrees, yaw 0 along +X and counter-clockwise, pitch up positive:

```sh
slopstudio --cli map nudge room.map --object brush:12 --direction depth-up --view front --grid 8 --output nudged.map --json
slopstudio --cli map nudge room.map --set brush:0/face/2 --direction forward --camera-yaw 60 --uv-lock on --output nudged.map
```

In the front view `depth-up` is towards the viewer, -Y; in the camera it is up
world Z, and `forward` follows the horizontal world axis nearest the view.
Objects take **--texture-lock on|off** (on by default); components take
**--uv-lock off|on|fit** and **--allow-collapse**, as **map transform-components**
does, with **--allow-valve220** and **--context GROUP**. Doom maps nudge along X
and Y only. A locked object or a usage error fails and writes nothing. JSON
reports `direction`, `frame`, `axis`, `delta`, `grid`, `steps`, `mode`, the
counts and the save fields.

**Status: Partial.** The axes, the CLI and the Levels commands share one core
service. See [Nudge the selection](levels.md#nudge-the-selection).

Add **--duplicate** to copy the **--object** selection and move the copies
instead, as the Levels **Duplicate and Move** commands do. JSON adds
`duplicate` and the `copies`:

```sh
slopstudio --cli map nudge room.map --object brush:12 --direction right --duplicate --grid 32 --output copied.map --json
```

See [Copy and move in one step](levels.md#copy-and-move-in-one-step).

## Move level objects to the camera

`map move` with **--camera x,y,z** is the command line form of **Move to
Camera**. It centres the repeated **--object** selection on that point by the
**Paste to Camera** translation, snapped to **--grid** (0, no snapping, by
default), and keeps the objects' identities and place in the file. Point
entities are sized from **--definitions** when you give one, otherwise as a
16-unit marker. **--texture-lock on|off**, **--allow-valve220** and
**--context GROUP** work as for other moves; Quake-family maps only. A selection
already at the camera fails and writes nothing. JSON reports `camera`, `delta`,
`grid` and the save fields:

```sh
slopstudio --cli map move room.map --object brush:3 --object entity:2 --camera 128,0,64 --grid 16 --output at-camera.map --json
```

## Move a selection as the Translate tool does

`map move` with several **--object** values, **--to x,y,z**, **--snap** or
**--context GROUP** moves the whole selection the way the Levels **Translate**
tool does, as one undo step. Give **--delta x,y,z**, or **--to x,y,z** to move
the pivot there: the centre of the selection's box, or **--pivot x,y,z**.
**--snap grid --grid N** rounds the move to the grid; **--snap bounds --grid N**
lands the side of the box nearest a grid line on it, as <kbd>Ctrl</kbd> does in
the tool. **--texture-lock on|off** (on by default) and **--allow-valve220**
work as for other moves. A hidden, locked or out-of-group object in the
selection, or a move that snaps to nothing, fails and writes nothing.
Quake-family maps only. JSON reports `delta`, `pivotBefore`, `pivotAfter`,
`mins`, `maxs`, `objects`, `selection`, `snap`, `grid` and the save fields:

```sh
slopstudio --cli map move room.map --object brush:3 --object brush:4 --delta 5,0,0 --snap bounds --grid 16 --output translated.map --json
slopstudio --cli map move room.map --object brush:3 --to 256,0,64 --pivot 0,0,0 --output at-point.map
```

See [Move the selection with the Translate tool](levels.md#move-the-selection-with-the-translate-tool).

## Turn a selection as the Rotate tool does

`map rotate` with **--around x,y,z**, **--angle-step N** or **--context GROUP** turns
the whole selection the way the Levels **Rotate** tool does, as one undo step.
Give **--degrees N** and the direction to turn about: **--around x,y,z** (any
length), or **--axis x|y|z** (Z by default). The turn is right-handed about that
direction through the centre of the selection's box, or through **--pivot x,y,z**.
**--angle-step N** first rounds the angle to a multiple of N degrees, as the
tool's snapping does. A turn about X, Y or Z is one plain turn; any other
direction becomes the X, then Y, then Z turn that **--euler** applies.
**--texture-lock on|off** (on by default) and **--allow-valve220** work as for
other turns. A hidden, locked or out-of-group object in the selection, a zero
direction or a turn that snaps to nothing fails and writes nothing.
Quake-family maps only. **--turns**, **--euler** and **--pivot-grid** belong to
the plain `map rotate` and cannot be combined with this form. JSON reports
`axis` (normalised), `degrees` (after rounding), `worldAxis` or `eulerXyz`,
`pivot`, `mins`, `maxs`, `objects`, `selection`, `angleStep` and the save fields:

```sh
slopstudio --cli map rotate room.map --object brush:3 --object patch:1 --around 0,0,1 --degrees 100 --angle-step 45 --output turned.map --json
slopstudio --cli map rotate room.map --object brush:3 --around 1,1,0 --degrees 30 --pivot 0,0,0 --allow-valve220 --output tilted.map
```

See [Turn the selection with the Rotate tool](levels.md#turn-the-selection-with-the-rotate-tool).

`map resize` with **--drag N**, **--equal**, **--size-grid N** or **--context
GROUP** scales the whole selection the way the Levels **Scale** tool does, as one
undo step through the same service as **Scale Selection…**. **--drag N** with
**--axis x|y|z** is that axis handle dragged N units outward; with **--view
top|front|side** it is the square dragged N units along both of that view's
axes. The side of the box farther from the pivot follows the drag: the factor
is (e + N) / e, where e is that side's distance from the pivot (the centre of
the box, or **--pivot x,y,z**). **--grid N** first rounds N to the grid,
**--equal** scales the axes equally as <kbd>Shift</kbd> does, and **--size-grid
N** lands each new size on a multiple of N as <kbd>Ctrl</kbd> does. A size never
shrinks below the grid, or 1 unit. **--factors x,y,z** with **--context** gives
the factors directly; **--context** does not take **--size**, **--mins** or
**--maxs**, and says so. **--texture-lock on|off** (off by default, as for `map
resize`) and **--allow-valve220** decide whether textures stretch. A hidden,
locked or out-of-group object, a mirroring factor or a scale that comes to 1
fails and writes nothing. Quake-family maps only. JSON reports `factors`,
`pivot`, `mins`, `maxs`, `objects`, `selection` and, for a drag, `handle`,
`drag`, `equal`, `grid` and `sizeGrid`:

```sh
slopstudio --cli map resize room.map --object brush:3 --object brush:4 --axis x --drag 24 --grid 16 --equal --output bigger.map --json
slopstudio --cli map resize room.map --object brush:3 --view top --drag 10 --size-grid 16 --pivot 0,0,0 --output wider.map
```

To resize a box by its sides, as the tool's box handles do with <kbd>Shift</kbd>
or <kbd>Alt</kbd>, give the resulting box to **--mins** and **--maxs**. See
[Scale the selection with the Scale tool](levels.md#scale-the-selection-with-the-scale-tool).

## Slant a selection as the Shear and Transform tools do

`map shear` slants objects: with **--axis**, **--along** and **--factor** (or
**--angle** degrees), points slide along **--axis** by the factor times their
distance from the selection's centre along **--along**, or from **--about N**,
the coordinate along **--along** that stays put. In `map shear` **--about**
is always this option and needs a finite number, so a missing or bad value is a
usage error; with any other command, **--about** prints the About screen.

With **--side x+|x-|y+|y-|z+|z-** and **--offset dx,dy,dz**, that side of the
whole selection's box slides by the offset while the opposite side stays, as
the **Shear Tool**'s handles in the camera and the **Transform** tool's side
lines do. The part of the offset along the side's own axis is ignored, so
**--side z+ --offset 16,8,0** slides the top 16 along X and 8 along Y.
**--pivot x,y,z** keeps the plane through that point instead of the opposite
side, as a placed pivot does, and **--context GROUP** works in an open group.
**--texture-lock on|off** (on by default) and **--allow-valve220** work as for
other transforms. A hidden, locked or out-of-group object, a side that does
not move, a side on the plane that stays, or a slant of more than 16 units for
each unit across the box fails and writes nothing. Quake-family maps only.
JSON reports `side`, `offset`, `anchor` (the coordinate that stays),
`factors`, `matrix`, `mins`, `maxs`, `objects` and `selection`:

```sh
slopstudio --cli map shear room.map --object brush:3 --axis x --along z --angle 30 --about 0 --output slanted.map
slopstudio --cli map shear room.map --object brush:3 --object brush:4 --side z+ --offset 16,8,0 --output leaning.map --json
```

See [Transform the selection with the Transform tool](levels.md#transform-the-selection-with-the-transform-tool).

## Drag brush planes as the Select and Build tools do

`map drag-planes` makes the drags of NetRadiant Custom's drag tool and the
**Build** tool. **--from x,y,z** is the point you press and **--view
top|front|side** the 2D view's line of sight (top by default); for the
camera give **--direction x,y,z**, the ray through the press point, with
**--camera** and, if it differs, **--forward x,y,z**, the camera's line of
sight. The **--object** brushes, and the brushes of **--object** entities,
are what the drag may move. **--mode** chooses the drag:

- **facing-planes** (the default) moves the planes facing the press point,
  and planes lying against them on the other brushes, by **--delta
  dx,dy,dz**. Each plane moves by the part of the delta along its normal.
- **plane** moves the plane under the press point, or behind the nearest
  edge, with the planes lying on it either way round, by **--delta** or
  **--distance N** along its normal.
- **vertices** moves the vertices within **--tolerance** units (4 by default)
  across the view from the press point, or else the corners of the plane
  under it, by **--delta**.
- **extrude** pulls the faces on the plane under the press point out into
  new brushes, or pushes them in to split a slab off, by **--distance**;
  **--texture-lock on|off** (on by default) decides the moved face's mapping.

A plane drag that would make a face vanish stops at the furthest **--grid**
step that keeps every face (64 steps when **--grid** is 0, the default), and
the report counts the brushes that stopped short. Plane drags leave textures
where they lie in the world. **--context GROUP** works in an open group. A
hidden, locked or out-of-group brush, or a press that picks nothing, fails
with exit code 4 and writes nothing. Quake-family maps only. JSON reports
`mode`, `picked` (the faces or vertices as `brush:ID/face/...`), `planes`,
`brushes`, `movedPlanes`, `vertices`, `clampedBrushes`, `createdBrushes`,
`translation` or `distance` and `normal`, and `selection`:

```sh
slopstudio --cli map drag-planes room.map --object brush:0 --from 200,0,0 --view top --delta 32,0,0 --grid 16 --output wider.map
slopstudio --cli map drag-planes room.map --object brush:0 --mode extrude --from 80,0,200 --direction 0,0,-1 --camera --distance 16 --output raised.map --json
```

The **Build** tool's chain of copies is `map duplicate` with **--delta** set
to one box length and **--copies**. See [Drag brush planes and build from
faces](levels.md#drag-brush-planes-and-build-from-faces).

## Repeat transforms on copies or components

`map repeat-transforms` is the command line form of **Repeat Transforms**. Name
the transforms to repeat: **--scale x,y,z** (a negative factor mirrors),
**--shear AXIS,ALONG,FACTOR**, **--rotate AXIS,DEGREES** and **--translate
x,y,z**; they apply in that order. With **--object**, the selection is copied
where it stands and the copies are scaled, sheared and turned about their
centre, or **--pivot x,y,z**, then moved. With repeated **--set** components
they are transformed in place instead, with **--uv-lock off|on|fit** and
**--allow-collapse**:

```sh
slopstudio --cli map repeat-transforms room.map --object brush:4 --rotate z,15 --translate 64,0,0 --output array.map --json
slopstudio --cli map repeat-transforms room.map --set brush:0/face/2 --translate 0,0,8 --uv-lock on --output raised.map
```

Objects take **--texture-lock on|off** (on by default). Quake-family maps only.
One undo step; a locked object or a usage error fails and writes nothing. JSON
reports `transforms`, `mode`, `pivot`, the `copies` or component counts, and
the save fields.

**Status: Partial.** The CLI and the Levels commands share one core service.
See [Repeat the last transforms](levels.md#repeat-the-last-transforms).

## Turn and flip level objects as a view shows them

`map view-transform` is the command line form of the Levels page's
view-relative commands: **Roll Clockwise** and **Counter-clockwise**, **Rotate
90° Right** and **Left** (yaw), **Pitch Clockwise** and **Counter-clockwise**,
**Flip Horizontal** and **Flip Vertical**. Name one with **--transform**:
`roll-clockwise`, `roll-counterclockwise`, `yaw-clockwise`,
`yaw-counterclockwise`, `pitch-clockwise`, `pitch-counterclockwise`,
`flip-horizontal` or `flip-vertical`. The axis resolves as it does in a view:
**--view top**, **front** or **side** names a plan view (top by default), and
**--camera-yaw** with **--camera-pitch** names a camera, as for `map nudge`:

```sh
slopstudio --cli map view-transform room.map --object brush:12 --transform roll-clockwise --view front --pivot-grid 16 --output rolled.map --json
slopstudio --cli map view-transform room.map --object entity:3 --transform flip-horizontal --camera-yaw 60 --camera-pitch -20 --output flipped.map
```

From the front view, `roll-clockwise` turns +90° about Z; from a camera looking
nearest +Y, `flip-horizontal` mirrors along X. The objects turn or flip about
the exact centre of what moves, about **--pivot x,y,z**, or about that centre
rounded with **--pivot-grid N**: to N for turns and to N/2 for flips, as the
TrenchBroom profile does while **Snap** is on. **--texture-lock on|off** (on by
default), **--allow-valve220** and **--context GROUP** work as for `map rotate`.
Doom maps flip along X or Y and turn about Z only, so roll and pitch fail there.
A locked object or a usage error fails and writes nothing. JSON reports
`transform`, `commandId`, `frame`, `axis`, `degrees`, `mirror`, `pivotPolicy`,
`pivot` and the save fields. To change picked components, use
`map transform-components`.

**Status: Partial.** The axes, the CLI and the Levels commands share one core
service. See [Turn and flip from the view](levels.md#turn-and-flip-from-the-view).

## Flip and turn level objects on world axes

`map flip --axis x|y|z` and `map rotate --axis x|y|z --turns N` are the command
line form of the Levels page's **Flip X/Y/Z** and **Rotate X/Y/Z**. Rotate X and
Rotate Z are `--turns -1`, Rotate Y is `--turns 1`. **--pivot-grid** turns about
the selection's centre rounded to that grid, as quick turns do in the
NetRadiant Custom and TrenchBroom profiles, so a brush whose sides differ by an
odd number of grid steps stays on the grid:

```sh
slopstudio --cli map rotate room.map --object brush:12 --axis x --turns -1 --pivot-grid 16 --output turned.map --json
slopstudio --cli map flip room.map --object brush:12 --axis z --output flipped.map
```

**--pivot-grid** cannot be combined with **--pivot**. JSON adds the resolved
`pivot` and `pivotGrid` to the save fields. `editor controls <profile>` reports
the profile's `quickTurnPivot` (`grid` or `centre`) and `flipPivot` (`half-grid`
or `centre`), and `editor gestures <profile> --set editing.quickTurnSnapsPivot=on`
or `--set editing.flipSnapsPivot=on` changes them.

**Status: Partial.** The CLI and the Levels commands share one rotation and
mirror service. See [Edit Quake-family maps](levels.md#edit-quake-family-maps).

## Rotate and scale level objects by exact values

`map rotate --euler x,y,z` turns the objects about world X, then Y, then Z by
those degrees, as one step: the command line form of **Rotate Selection…** and
NetRadiant Custom's **Arbitrary Rotation**. It replaces **--axis**,
**--degrees** and **--turns**, and takes the same **--pivot**, **--pivot-grid**,
**--texture-lock** and **--allow-valve220**. `map resize --factors x,y,z`
multiplies the objects' size along each axis about their centre, or about
**--pivot x,y,z**, as **Scale Selection…** and **Arbitrary Scale** do. A
negative factor mirrors along its axis, and faces keep facing outward. Two
numbers leave z at 1, which Doom maps need. **--factors** replaces **--size**
and **--mins**/**--maxs**, and **--pivot** goes only with it:

```sh
slopstudio --cli map rotate room.map --object brush:12 --euler 15,0,45 --pivot 0,0,0 --output turned.map --json
slopstudio --cli map resize room.map --object brush:12 --factors -1,2,1 --texture-lock on --output mirrored.map --json
```

JSON adds `eulerXyz` for a rotation and `factors`, `mirrored`, `pivot` (when
given) and the old and new bounds for a scale. A zero factor, a factor beyond
±32768, a Doom Z factor other than 1 or a Doom turn about X or Y fails with
the reason and writes nothing.

**Status: Partial.** The CLI and the Levels windows share the same services.
See [Rotate and scale by exact values](levels.md#rotate-and-scale-by-exact-values).

## Make rooms with caulk and openings

`map hollow --mode room` is **Make Room**: walls `--thickness` units thick
outside each `--object` brush, which is removed so it becomes the room. Two
options match **Make Room Options…**, and also work with `--mode overlap` and
`--mode touch`:

- **--caulk** puts the game's caulk material on every wall face except the one
  facing the room: `common/caulk` in Quake III (`textures/common/caulk` for
  brushDef3 brushes) and `skip` in Quake. Quake II has none, so there
  **--caulk** fails and you name a material with **--caulk-texture NAME**,
  which also works on its own.
- **--open-face face:brushId:faceNumber**, repeatable, leaves that face open,
  with no wall. Faces are numbered from 1, as `map select-textured` prints
  them, and must belong to a brush `--object` selects. The walls beside an
  opening stop flush with it, and the faces lining it keep its material.

```sh
slopstudio --cli map hollow room.map --object brush:12 --mode room --thickness 16 --caulk --open-face face:12:6 --output room-made.map --json
```

JSON adds `caulkTexture`, `caulkedFaces` (wall faces that now carry it),
`wallCount`, `openFaces` (the selectors given) and `openFaceCount` (faces left
open on the hollowed brushes). A bad material name, a face the brush does not
have or a face on another brush is a usage error (exit 2) and writes nothing; a
brush with every face open is left as it was and listed under `skipped`.

`map hollow` takes its options as flags. To see or change the options the
Levels editor's **Make Room** uses, the ones **Make Room Options…** saves, use
`editor make-room`:

```sh
slopstudio --cli editor make-room --json
slopstudio --cli editor make-room --set caulkTexture=common/nodraw --set openPickedFaces=off --dry-run --json
slopstudio --cli editor make-room --reset
```

Repeat `--set` with `caulk=on|off`, `caulkTexture=NAME` (leave the name out,
as in `caulkTexture=`, for the game's own caulk) and `openPickedFaces=on|off`.
`--reset` brings back NetRadiant Custom's behaviour, and `--dry-run` shows the
result without saving. JSON reports `values`, `applied` and `dryRun`. A field,
value or material name the editor would refuse is a usage error (exit 2).

**Status: Partial.** The CLI and the Levels editor share the same service.
See [Make a room with caulk and openings](levels.md#make-a-room-with-caulk-and-openings).

## Read or set the camera's draw distance

The Levels camera's **Far Clip in Camera** and its draw distance are saved
settings, so automation can read or set them with `editor far-clip`:

```sh
slopstudio --cli editor far-clip --json
slopstudio --cli editor far-clip --clip on --distance 2048
slopstudio --cli editor far-clip --shorter --dry-run --json
```

`--clip on|off` turns the clip on or off. Choose the distance with one of
`--step 1-23`, `--distance UNITS` (the nearest of the 23 draw distances, from
16 to 32768 units), `--shorter` or `--longer` (one step, stopping at either
end); the distance is kept while the clip is off. `--dry-run` shows the result
without saving it. JSON reports `farClip` (`enabled`, `step`, `distance`,
`minimumStep`, `maximumStep`, `defaultStep` and the `distances` of every step),
`settingsKey`, `changed`, `applied` and `dryRun`. A bad value, two distance
choices or `--dry-run` with nothing to change is a usage error (exit 2); a
settings file that cannot be written exits 1. The studio reads the saved choice
when it starts.

**Status: Partial.** The CLI and the Levels camera share the same settings
key and step table. See [Look around the map](levels.md#look-around-the-map)
for the camera commands.

## Add patch shapes

`map add-patch` adds a Quake III patch: `--shape plane`, `cylinder`,
`square-cylinder`, `cone` (straight sides), `classic-cone` (Radiant's cone,
full width until its tip), `sphere`, `bevel` or `endcap`, filling
`--size x,y,z` about `--origin x,y,z`, along `--axis x|y|z`. `--segments` and
`--bands` set a round shape's spans, `--columns` and `--rows` a plane's
grid, and `--rows` the control rows along any other shape but a sphere. New
patches are mapped as NetRadiant Custom maps them, **Cap Texture**
on a plane and **Natural** on the rest, by the material's image size
`--texture-size W,H` (64,64 when left out). `--mapping natural`, `cap`,
`stretch` (one repeat over the whole grid) or `radiant` (the default) chooses
the layout. `--ring-start exact` starts a round ring at angle 0, on the
positive side of the first axis across, as NetRadiant Custom's **Exact
Cylinder**, **Cone** and **Sphere** do; `auto`, the default, starts the
9x3 cylinder, the 9x5 sphere and every classic cone half a turn round, as
its fixed prefabs do. `--square` re-disperses every span once the patch is
mapped, as its **Square** box does, so the patch is faceted but keeps its
round texture coordinates. Both apply to the round shapes only: `cylinder`,
`cone`, `classic-cone` and `sphere`; on another shape they are refused with
exit code 2, as `map add-shape` refuses them. JSON reports `patchId`, `selector`, `mapping`, `ringStart`,
`square`, `columns` and `rows`.

`map add-shape` with a `patch-` shape does the same in a box, and with
`--object brush:N` or `--object patch:N` replaces those brushes and patches as
NetRadiant Custom's Patch menu does: the patch fills their bounds and joins the
brush entity of the last one, in one undo step. `patch-cylinder`, `patch-cone`
and `patch-classic-cone` take `--rows`, and they and `patch-sphere` take
`--square` and `--ring-start`. JSON adds `replaced` and `mapping`, and for the
round shapes `ringStart` and `square`.

```sh
slopstudio --cli map add-patch start.map --shape classic-cone --axis z --size 128,128,192 --texture textures/base/metal --texture-size 256,256 --output cone.map --json
slopstudio --cli map add-shape start.map --shape patch-cylinder --sides 4 --object brush:3 --object patch:1 --texture base/pipe --texture-size 128,128 --output pipe.map --json
slopstudio --cli map add-shape start.map --shape patch-plane --columns 5 --rows 7 --mins 0,0,0 --maxs 256,256,64 --texture base/floor --output floor.map
slopstudio --cli map add-patch start.map --shape cylinder --segments 6 --rows 5 --ring-start exact --square --size 128,128,256 --texture textures/base/pipe --output pipe.map --json
```

A bad `--mapping`, `--texture-size` or `--ring-start`, either of the first two
with a brush shape, or `--rows`, `--square` or `--ring-start` with an
`add-shape` shape that does not read it, is a usage error (exit 2); an `--object` that does not exist, or a brush or patch
the map's layers lock, exits 1 and nothing is written. See
[Add Radiant's patch shapes](levels.md#add-radiants-patch-shapes).

**Status: Partial.** The CLI and the Levels editor share the same services.

## Cap, convert and deform patches

`map cap-patch` is **Cap Patch…**. Repeat `--patch ID` to cap several
patches in one edit, as NetRadiant Custom's **Cap Selection** caps every
selected patch. `--style radial` (the default) closes a boundary with a flat
radial cap; `bevel`, `endcap`, `inverted-bevel`, `inverted-endcap` and
`cylinder` build NetRadiant Custom's seams: the bevels need boundaries of 3
or 5 control points, the end caps 5 and `cylinder` 9. The first and last rows are capped unless
repeatable `--boundary first-row|last-row|first-column|last-column` names
others. `--texture`, `--uv planar|boundary`, `--units-per-tile N`, `--invert`
and, for radial caps of one boundary, `--center X,Y,Z` work as the dialog's
controls. A patch the style cannot cap is skipped and listed in the `cap`
report's `skipped`; when none can be capped nothing is written (exit 4).

`map convert-patches` is **Convert Selection to Patches**: every face of
repeatable `--object brush:ID` or `entity:ID` brushes, which are removed
unless `--keep-brushes` is given, and repeatable `--face face:brushId:faceNumber`
faces (one-based), whose brushes stay, become flat patches in their
materials, keeping each face's texture mapping. `--columns` and `--rows` set
each patch's grid, odd numbers from 3 to 31 (3 by 3 by default). Classic and
Valve 220 faces need their image sizes to turn texels into patch repeats:
`--texture-size W,H` gives one for every material, or `--package` reads each
from an archive or folder; otherwise 64 by 64 is used and reported in
`unsizedMaterials`. JSON also reports `patches`, `faces`, `brushesRemoved` and
`skipped`.

`map deform-patch` is **Deform Patch…**: every control point of repeatable
`--patch ID`, or `--object patch:ID` or `entity:ID`, moves along `--axis x`,
`y` or `z` (default `z`) by a random whole number of units from 0 to `--max`
(default 64, from -9999 to 9999). `--seed N` repeats a run exactly; without it
a seed is drawn, and JSON reports it as `seed` with `max`, `axis`, `changed`
and `skipped` (hidden patches).

`map split-patch` splits repeatable `--patch ID` (or `--object patch:ID` /
`entity:ID`) patches along `--axis rows` or `columns` (default `rows`) at an
optional even control `--index N` (default middle even seam) into two exact
quadratic patches sharing the seam. `map merge-patches` merges 2 to 16 adjacent
patches sharing a matching boundary edge within `--tolerance` map units
(default `0.5`), preserving the first patch's facing within Quake III's
31-point limit.

`map bevel` is **Bevel Brush…**: chamfers or rounds edges of Quake-family
brushes named by repeatable `--brush ID` or `--object brush:ID`/`entity:ID` by
`--distance` map units (default `8`) with `--segments 1..6` (default `1`),
optional `--corners` to bevel 3+ edge corner tips, optional repeatable `--edge`
index when targeting one brush, and optional `--material` override.

```sh
slopstudio --cli map cap-patch curves.map --patch 0 --patch 3 --style cylinder --texture base/pipe_cap --output capped.map --json
slopstudio --cli map convert-patches arena.map --object brush:4 --face face:7:2 --columns 5 --rows 5 --package ./baseq3 --output arena-patches.map --json
slopstudio --cli map deform-patch cave.map --patch 2 --max 16 --axis z --seed 7 --output cave-rough.map --json
slopstudio --cli map split-patch curves.map --patch 0 --axis columns --output curves-split.map --json
slopstudio --cli map merge-patches curves-split.map --patch 0,1 --output curves-merged.map --json
slopstudio --cli map bevel start.map --brush 0 --distance 8 --segments 2 --corners --output start-bevel.map --json
```

All six run as one undo step through the Levels editor's services and need
`--output`; `--dry-run` writes nothing and an existing output needs
`--overwrite`. Bad options exit 2, and a brush or patch that does not exist,
or one on a locked layer, exits 4 with nothing written. See
[Cap, convert and deform patches](levels.md#cap-convert-and-deform-patches).

**Status: Partial.** The CLI and the Levels editor share the same services.

## Rebuild brushes as prisms, cones and spheres

`map add-shape --in-place` is **Make Prism…**, **Make Cone…**, **Make
Sphere…** and **Make 3-Sided Prism** to **Make 9-Sided Prism**: each
`--object brush:N` is rebuilt in its own bounds as a `box`, `wedge`,
`cylinder`, `cone` or `sphere`, keeping its number, its brush entity, layer or
group, its place in the file and its face format. `--fit circle` builds the
shape as NetRadiant Custom does, round on the larger extent with a face square
to the first axis; `--fit box` (the default) stretches it to the bounds.
`--axis x|y|z` is the depth axis, as the Top (`z`), Front (`y`) and Side (`x`)
views give it.

```sh
slopstudio --cli map add-shape start.map --shape cylinder --sides 6 --axis z --fit circle --in-place --object brush:4 --object brush:7 --texture base/pillar --output pillars.map --json
slopstudio --cli map add-shape start.map --shape sphere --sides 8 --bands 8 --fit circle --in-place --object brush:9 --texture base/orb --output orb.map --json
```

JSON reports `inPlace`, `fit`, the rebuilt `brushes` and `skipped`, the
reasons any brush was left as it was (hidden, or too small for the sides).
Cylinders take up to 126 sides and cones 127; a sphere's sides times bands is
at most 128. `--in-place` with `--mins`/`--maxs`, or with a shape of several
brushes or a patch, is a usage error (exit 2). `map add-brush` takes
`--fit box|circle` too.

**Status: Partial.** The CLI and the Levels editor share the same service.
See [Rebuild brushes as prisms, cones and spheres](levels.md#rebuild-brushes-as-prisms-cones-and-spheres).

## Create a brush from points and list brush corners

`map add-brush --points` adds the convex brush that encloses four or more
points, as **Create Brush from Points…** and TrenchBroom's Create Brush do. The
points are `x,y,z` groups separated by spaces or semicolons, `x y z` points per
line, or TrenchBroom's `(x y z) (x y z)`; repeated `--points` values are joined,
and text after `//` is ignored, so `map brush-components` output and copied
coordinates can be reused. `--texture` is required and goes on every face; the
brush is added to worldspawn in the map's face format.

`--extrude dx,dy,dz` adds a copy of every point moved by that offset before the
brush is built, so a flat outline becomes a prism, as Shift-drag does in the
**Assemble Brush Tool**.

```sh
slopstudio --cli map add-brush start.map --points "0,0,0 128,0,0 0,128,0 0,0,64" --texture base/metal --output start-wedge.map --json
slopstudio --cli map add-brush start.map --points "(256 0 0) (384 0 0) (256 128 0)" --points "(256 0 64) (384 0 64) (256 128 64)" --texture base/metal --output start-ramp.map
slopstudio --cli map add-brush start.map --points "0,0,0 128,0,0 128,64,0 0,64,0" --extrude 0,0,96 --texture base/metal --output start-block.map
```

JSON reports `shape` as `points` and a `points` object with `brushId`,
`inputPoints`, `corners`, `unusedPoints` (inside the brush or on its faces),
`faces` and `faceDialect`. Fewer than four or more than 4,096 points, points in
one place, on one line or on one plane, a malformed point, or `--points` with
`--shape`, `--axis`, `--sides`, `--bands`, `--fit`, `--mins` or `--maxs` is a
usage error (exit 2), as is `--extrude` without `--points` or without three
numbers. With `--extrude`, `inputPoints` counts the moved copies too. See
[Assemble a brush from clicked points](levels.md#assemble-a-brush-from-clicked-points)
for the tool it scripts.

`map brush-components` lists several brushes when `--brush` is repeated or
given IDs separated by commas, in the order given. Each face lists its corners'
coordinates as well as their vertex IDs. Plain output writes coordinates at
full precision, the shortest decimal that reads back exactly, and starts each
brush with `brush N:` when there is more than one. JSON keeps `brush` for the
first brush and adds `brushes` for all of them, each face with a `positions`
array.

```sh
slopstudio --cli map brush-components start.map --brush 0,3 --brush 7
slopstudio --cli map brush-components start.map --brush 0 --brush 3 --json
```

The editing commands (`map move-components` and the others) still take one
brush.

**Status: Partial.** The CLI and the Levels editor share the same services.
See [Create a brush from typed points](levels.md#create-a-brush-from-typed-points)
and [Copy vertex coordinates](levels.md#copy-vertex-coordinates).

## Hollow, shrink and expand as the CSG Tool does

`map hollow` also builds the walls of the **CSG Tool**'s other hollows.
`--mode diagonal` puts them outside each brush, meeting on mitred joints with
no overlap or gap; `--mode extrude` builds a wall straight out from each face,
its sides square to the face. `--mode wrap` is another name for `touch`, and
`--mode pull` for `room`, as NetRadiant Custom names them.

- **--keep-inner** keeps the brush instead of removing it: as it was for the
  outward modes, or what the walls leave of it for `overlap` and `touch`. With
  **--caulk**, the faces between the walls and the brush take caulk and the
  outside keeps its materials.
- **--exclude-face face:brushId:faceNumber**, repeatable, leaves a face alone,
  as **--open-face** does.
- **--only-face face:brushId:faceNumber**, repeatable, works on the named
  faces only; every other face of the brushes `--object` reaches is left open.
- **--exclude-facing x|y|z** or **dx,dy,dz** leaves alone each brush's faces
  at either end along that direction, as the **Faces** choices for the 2D view
  and the camera do.

`map shrink-brushes` and `map expand-brushes` move every face of the
`--object` brushes `--thickness` units in or out, with the same three face
options. Textures stay where they are in the world. A brush a shrink would
flatten, or rob of a face, is left as it was and listed under `skipped`; when
no brush can change, the command fails (exit 1) and writes nothing. `--context`
opens a group first.

```sh
slopstudio --cli map hollow room.map --object brush:12 --mode diagonal --thickness 16 --exclude-facing z --keep-inner --caulk --output shaft.map --json
slopstudio --cli map shrink-brushes room.map --object brush:12 --thickness 8 --exclude-face face:12:6 --output thinner.map --json
slopstudio --cli map expand-brushes room.map --object entity:3 --thickness 4 --output wider.map --json
```

`map hollow` JSON adds `keepInner` and `innerKept`. The shrink and expand JSON
reports `operation`, `thickness`, `offset` (negative for a shrink), `changed`,
`movedFaces`, `excludedFaces` and `skipped`. An unknown mode, a bad direction
or a face selector that does not fit the selection is a usage error (exit 2).

**Status: Partial.** The CLI and the Levels editor's **CSG Tool** share the
same services. See
[Hollow, shrink and expand with the CSG Tool](levels.md#hollow-shrink-and-expand-with-the-csg-tool).

## Query connected level entities

`map select-connected <map> --object patch:2` adds one hop of incoming and
outgoing `target`/`targetname` connections to the supplied object selectors.
Repeat **--object** for more seeds; **--context** limits results to an open group
and repeated **--exclude** supplies view filters. JSON includes `selection`,
`originalSelection`, `added`, `connectionKeys`, `transitive: false`,
`sourceSha256`, `queryOnly: true` and `mapWritten: false`. No map is written.
See [Select connected entities](levels.md#select-connected-entities) for exact
matching, owner expansion, visibility, group and history behaviour.

## Query temporary level visibility

`map visibility <map> --mode inspect|hide|show-all|isolate` runs the shared session
visibility service without writing a map. Hide and Isolate require repeated
**--object** selectors. Repeated **--hidden** and **--shown** selectors supply
explicit session states; either accepts an object selector or **group:UUID**.
A target cannot be both hidden and shown. **--policy inherited** applies TB-style
container hiding and isolation; **--policy flat** targets existing
objects. **--context GROUP** supplies an open group. Show All accepts no
**--object** and resets both hidden and shown overrides.
Use **--map MAP02** to choose a map in a Doom/Hexen WAD; **--engine** supplies
the same optional engine hint as other map queries.

**--profile ID** selects a registered editor profile, defaulting to
**slopstudio-default**. TB defaults to inherited hiding; NRC and SlopStudio default
to flat hiding. Explicit **--policy** overrides that hiding choice. Insertion
behaviour still follows the profile: NRC copies start with fresh inherited
states, while TB/default copies retain explicit descendants and reveal roots.
JSON also reports `profile` and `insertionVisibility`.

JSON returns `hidden` and `shown` (explicit session selectors), `policy`,
`effectiveHidden` (object selectors including saved scene visibility and dependent
geometry), `selection`, `sourceSha256`, `changed`, `queryOnly: true` and
`mapWritten: false`. Feed `effectiveHidden` selectors to selection queries as
**--exclude**, or pass the remaining selection
to authoring commands. No CLI undo session is persisted. **--output**,
**--overwrite**, **--dry-run**, unknown modes and invalid selectors are rejected.
To inspect authoring effects without writing a map, use **--mode move --node
GROUP --parent NODE**, **--mode assign --object SELECTOR --parent NODE**, or
**--mode duplicate --object SELECTOR --offset x,y,z**. Assign and Duplicate
accept repeated object selectors. Omit **--parent** or use **default** for the
Default layer; Duplicate defaults to a zero offset. The same scene and insertion
services apply layer transitions, copied attributes, new-root visibility and
validation. Results also include the resulting `scene`; the source hash and
`mapWritten: false` still refer to the unchanged source. These modes preview an
operation in memory and do not persist an undo session.

**--class light** (repeat it or use commas) adds an entity class filter, as
**Toggle light Visible** does in the studio, with any mode. `classFilters` lists
each class with its `count`, `objects` and `command`, `classFiltered` the
entities the class filters hide, and `viewHidden` everything the views would
hide: `effectiveHidden` and `classFiltered` together. Class filters leave the
session's hidden and shown states as they are.

```text
slopstudio --cli map visibility start.map --mode inspect --class light --json
```

See [Temporary visibility](levels.md#temporary-visibility) for profile behaviour
and remaining native parity limits.

## Query view filters

`map filters <map>` lists the view filters the map's format offers, as the
**Filters** section of the Levels **View** tab does: each kind's `id`, `title`,
`description`, `count`, whether it is `shown`, and the `command` that toggles it
in the studio (`map.filterWorld`). **World Brushes** counts worldspawn,
func_group and func_detail as the world, as Radiant does. Doom maps list their
thing categories (`things:0` and on, and `things:other`).

**--off world,clip** names the kinds to treat as switched off (repeat it or use
commas); a kind the map does not offer is refused. **--saved** starts from the
list the View tab saved in the settings store (choose another store with
**--settings-file**), leaving out kinds saved for other formats. **--invert**
then applies **Invert Filters**. **--objects** adds each kind's object
selectors. `filteredObjects` and `filteredCount` report what the views would
hide; `off` is the final list. Each kind's `faceCount` counts the faces it hides
one at a time on brushes it does not hide whole: **Caulk**'s caulk faces (and
Quake's skip) on otherwise textured brushes, which the camera leaves out.
`filteredFaces` and `filteredFaceCount` list those faces for the final list as
`face:brushId:faceNumber` selectors, numbered from one as `map select-textured`
prints them, and **--objects** adds each kind's `faces`. Use **--map MAP02** for
a map in a Doom or Hexen WAD and **--engine** for the usual engine hint.

**--package baseq3** reads a Quake III map's shader scripts from a package or
folder, as the View tab reads the open package's: **Translucent**, **Liquids**,
**Sky**, **Clip** with **Player Clip** and **Monster Clip**, **Bot Clip** and
**Nodraw** then go by each face's shader (qer_trans, alphaFunc, fog, surfaceparm
water, playerclip, nodraw and the rest, skyParms), and textures the package does
not hold keep the name rules. `shaders` reports the package, how many `scripts`
and `shaders` were read and any `warnings`, and each kind says whether it
`readsShaders`. Without **--package**, and on Quake and Quake II maps, which
carry their own face flags, the kinds go by flags and texture names. **Fog**
reads the shaders too; **Skip**'s `faceCount` counts skip faces as **Caulk**'s
counts caulk faces.

**--tags tags.json** reads filter tags from a tag file or a TrenchBroom game
configuration (its comments, bare names and trailing commas included, with
`"\**"` keeping its backslash), and **--project mymod** from the project manifest's
`levelFilterTags`, as the View tab does. `tags` lists each tag's `id`
(`tag:water`), `name`, `match`, `patterns` or `flags` (with `flagBits` and any
`unresolvedFlags` the map's game does not name), `source`, `description`,
`count`, `faceCount`, `shown` and `command` (`map.filterTag.water`); with
**--objects** also its `objects` and `faces`. `tagSources` and `tagWarnings` say
where the tags came from and which entries were skipped. **--off** takes tag ids
and **--invert** flips tags with the kinds.

**--class light,info_null** switches off entity class filters (repeat it or use
commas). `classes` lists the switched-off classes, or with **--classes** every
class of the map and of **--definitions file** (else the game's built-in
classes) with its `group`, `kind`, `count`, whether the definitions name it
(`defined`), `shown` and `command` (`map.filterClass.light`); `classCount` counts
them. Class ids (`class:light`) also work in **--off**. `filteredObjects` covers
the kinds, tags and classes together, including a brush whose faces would all go
one by one under several of them (caulk and skip sides, say); its faces then
leave `filteredFaces`. A class whose name holds a comma has no filter.

```text
slopstudio --cli map filters start.map --json
slopstudio --cli map filters start.map --off world --invert --objects
slopstudio --cli map filters q3dm1.map --package baseq3 --off translucent --objects
slopstudio --cli map filters q3dm1.map --tags Quake3.cfg --package baseq3 --off tag:fog --json
slopstudio --cli map filters start.map --class light,info_null --classes
```

The query writes nothing: the map, `mapWritten: false`, and the saved filters
stay as they were. See [Look around the map](levels.md#look-around-the-map) for
what each kind names.

## Query a level camera focus

`map camera-focus <map>` reports where **View** > **Camera** would put the
Levels 3D camera, through the same service. **--object brush:12** (repeat it for
more) names what to focus on, as **Focus Camera on Selection** does: the camera
keeps **--camera-yaw** and **--camera-pitch** (degrees, 0 by default; yaw 0
looks along +X, pitch up is positive) and backs off along its view until the
objects' box fits a **--fov** vertical field of view (90 by default) at
**--aspect** width to height (`4:3` by default; `1.6`, `16:9` and `1920x1080`
also work), never nearer than 64 units to the box's centre. **--offset 8**
applies eight free-focus wheel notches, halving the distance; negative values
move farther. **--level** first levels the camera as **Level Camera** does: no
pitch and the heading rounded to the nearest 22.5 degrees. With **--level** and
no objects, the camera stays at **--camera-position x,y,z** (0,0,0 by default).
**--context** opens a group first; hidden objects are refused. Use **--map
MAP02** for a map in a Doom or Hexen WAD and **--engine** for the usual engine
hint.

**--floor up** or **--floor down** then steps the camera as **Camera Floor Up**
and **Camera Floor Down** do, from where it stands after any levelling or focus:
to the nearest height 32 units above the top of a visible brush, patch or point
entity whose box holds the camera's x and y, or of an object named with
**--object**, which count as selected. **--selected entity:2** (repeat it for
more) also counts an object as selected but leaves the camera where it stands, as
a selection elsewhere in the map does in the Levels views; it works only with
**--floor**, and the `floor` object lists the whole selection as `selection`.
From below them all, up first goes to 16
units under the lowest; down goes there once nothing lower is left. On a Doom
or Hexen map the sectors under the camera, and named ones, offer their floor
plus the 41-unit eye height, at least 4 units under the ceiling. Point entities
take their size from **--definitions file** (a `.def`, `.fgd` or `.ent` file),
else the game's built-in classes, else a 16-unit cube.

```text
slopstudio --cli map camera-focus start.map --object brush:12 --camera-yaw 45 --camera-pitch -30 --fov 100 --aspect 16:9 --json
slopstudio --cli map camera-focus start.map --level --camera-yaw 50 --camera-pitch 20 --camera-position 0,0,64
slopstudio --cli map camera-focus start.map --floor up --camera-position 128,64,72 --json
slopstudio --cli map camera-focus start.map --floor up --camera-position 100,100,448 --selected entity:2 --json
```

JSON reports `camera` (`position`, `yaw`, `pitch`, `fieldOfView`, `aspect`),
`levelled`, and with objects a `focus` object: the `objects`, their box
(`mins`, `maxs`, `centre`), `fitDistance`, `distance` after the offset, `offset`
and `minimumDistance`. With **--floor**, a `floor` object gives the
`direction`, whether the camera `moved`, its new `height`, the `source`
(`standing-height`, `underside`, `sector-eye-height` or `none`), the `object`
that gave it and how many `candidates` were measured. The query writes nothing (`mapWritten: false`). See
[Look around the map](levels.md#look-around-the-map) for the commands in the
studio.

## Select level objects by volume

`map select-region` supports **--policy bounds|trenchbroom|radiant**. Queries are
read-only; **--output** writes the profile's prepared result, including source
volume deletion. **--dry-run** validates that output without writing it.
JSON distinguishes new matches from the resulting selection and reports whether
a map was written. See [Select by brush volume](levels.md#select-by-brush-volume)
for consuming semantics, modes, definitions and examples.

### Apply configured smart tags

**Partial.** `map smart-tag` reads the same tag definitions as the Levels
filters and applies one atomic edit. Give **--tags FILE** or **--project FOLDER**
and **--tag ID** (for example `tag:clip`). **--choices** lists matching material
or brush-class names without changing anything. **--package PATH** supplies
shader definitions for surfaceparm matching; **--definitions FILE** supplies
brush classes.

```sh
slopstudio --cli map smart-tag ./maps/start.map --tags ./tags.json --tag clip --choices --json
slopstudio --cli map smart-tag ./maps/start.map --tags ./tags.json --tag clip --object brush:0 --choice common/clip --output ./maps/clipped.map
slopstudio --cli map smart-tag ./maps/start.map --tags ./tags.json --tag detail --object brush:0 --disable --output ./maps/structural.map
```

Use repeated **--object brush:ID|patch:ID|entity:ID**, or repeated
**--face brushId:faceNumber** (one-based). **--choice NAME** chooses the material
or classname; a single matching name is chosen automatically. **--disable**
clears flag bits or moves matching brush entities to worldspawn. Texture and
surfaceparm tags cannot be disabled. **--context GROUP** opens an editing
context. Every change requires **--output**; **--dry-run** validates without
writing, and **--overwrite** permits the existing safe-save replacement path.

## Learn more

- [CLI strategy](../CLI_STRATEGY.md): the full reference for every family, option and output field.
- [Troubleshooting and FAQ](troubleshooting.md): logs, diagnostics bundles and crash reports.
