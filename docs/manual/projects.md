# Projects and game installations

A project is a folder that holds your mod or map sources. This page shows how to open one, describe it
with a project manifest, tell SlopStudio where your games are installed, search and replace text
across the project, and save your place as a workspace file.

> [!NOTE]
> **Status: Available.** Project folders, manifests, game installation profiles, Steam and GOG
> detection, project search and replace, and workspace files work and have automated tests, but have
> not been proven in real projects. Detection only looks in common Steam and GOG folders, so games
> from other stores need a profile added by hand.

## The Workspace page

The Workspace page is the studio's start page. Choose **Workspace** on the left rail or press
<kbd>Ctrl</kbd>+<kbd>1</kbd>. On macOS, press <kbd>Cmd</kbd> wherever this page says <kbd>Ctrl</kbd>.

- The page header shows the open project and Git branch or linked worktree, with a **Workspace**
  popover (for `.slopworkspace` files, **Initialize Manifest**, **Copy Manifest**, and **Close
  Project**), **Browse Assets** (opens the current project folder on the Packages page), and
  **Open Project**.
- Directly beneath the header sits the project readiness banner. When a project is open it pairs a
  circular readiness ring and status badge with a single quick-fix action (such as **Initialize
  Manifest**, **Detect Installs**, or **Index Assets**); when no project is open it offers
  **Open Workspace…**, **Open Package…**, and **Open Map…**.
- A balanced two-row strip of tiles, from **Levels** to **Build**, says what each work page holds
  now (such as the open map with its entity and brush counts) and highlights surfaces that hold
  active content. Select a tile to go to its page.
- **Project Health** collects the open project's state in four tabs (see the table below), with
  clickable action pills on every row in **Problems**.
- **Recent Activity** sits below **Project Health** and switches between its duration **Chart** and
  event **Log** right in its header, with a shortcut to open the full Activity Center. Selecting a
  task from this session shows its log in the Activity Center; a task from an earlier session keeps
  its result, not its log.
- **Workspace Details** (manifest, active workspace file, Git worktree and health details) and
  **Assistant Proposals** (staged local AI proposals, which auto-expand when a proposal arrives)
  sit in collapsible drawers at the foot of the left column so health and activity stay above the
  fold.
- **Recent Projects**, **Game Installations** (with **Add**, **Detect**, **Use**, **Index Assets**,
  **Remove**, and the **Allow test maps in selected installation** toggle), and **Releases** sit in
  the right column. See [Package and release](releases.md).

| Tab | What it shows |
| --- | --- |
| **Problems** | Health warnings and the next step for each, with an inline action pill. Press <kbd>Enter</kbd> or activate a row to open the file it names, jump to **Build** > **Toolchain**, or run its suggested fix (such as initialising the manifest, detecting installations or indexing game assets). |
| **Search** | Project files and entries of the open package whose path contains what you type, skipping build, temporary, release output and `.slopstudio` folders. **Reveal** opens the containing folder; **Copy Path** copies the project or package path. |
| **Changes** | Branch, linked-worktree status and project-scoped Git changes (staged, modified, untracked, renamed or conflicted), loaded in the background when Git is installed, plus clickable **Switch to worktree** rows for sibling Git worktrees. |
| **Graph** | A list of how the project links to its manifest, active workspace, Git worktree, folders, game installation and compilers. |

## Open a project

1. Choose **Open Project** on the Workspace header, or **File** > **Open Project Folder…**
   (<kbd>Ctrl</kbd>+<kbd>O</kbd>).
2. Choose the folder that holds your sources, such as your mod folder.
   The folder becomes the current project and is added to **Recent Projects**.
3. If **Problems** says the project manifest is missing, create one as described in the next section.

Opening a folder only reads it. To return to a project later, double-click it in **Recent Projects**
or choose it under **File** > **Open Recent**. You can also drop a project folder that already has a
manifest onto the window. **Remove** forgets the selected recent project and **Clear** forgets them
all; neither touches your files. **File** > **Close Project** closes the current project, which stays
in the recent list.

> [!TIP]
> Portable builds of SlopStudio include a `samples` folder with small Doom, Quake and Quake III-family
> projects. They are a safe place to try the studio without risking your own work.

## Describe the project with a manifest

The project manifest is the file `.slopstudio/project.json` inside the project folder. It records the
project's game and folders, its game installation, compiler paths, release settings and per-project
settings. The Workspace, Build and release pages and the command line read it.

To create or refresh it, open the project and choose **Initialize Manifest** from the **Workspace**
popover in the header (or the readiness banner's quick action), or **File** > **Initialize Project
Manifest** (<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>I</kbd>). A new
manifest treats the whole project folder as source, uses `build` as the output folder and keeps
temporary files in `.slopstudio/tmp`. Saving the manifest also writes `.slopstudio/.gitignore` if
none exists yet, so temporary caches, compiler run logs, backups and staged AI copies stay out of
Git while `project.json` and release records remain trackable. Refreshing an existing manifest keeps
its folders and records the game installation and editor profile you are using now, and the game
when the manifest names none.

The manifest is plain JSON that you can edit in any text editor, and the Workspace page refreshes when
it changes on disk. Paths are relative to the project folder. This is the manifest of the Quake sample
project:

```json
{
  "schemaVersion": 1,
  "projectId": "sample-quake-minimal",
  "displayName": "Sample Quake Minimal",
  "sourceFolders": ["maps", "scripts"],
  "packageFolders": ["packages"],
  "outputFolder": "out",
  "tempFolder": ".slopstudio/cache",
  "selectedInstallationId": "",
  "createdUtc": "2026-04-30T00:00:00Z",
  "updatedUtc": "2026-04-30T00:00:00Z"
}
```

<details>
<summary>All manifest fields</summary>

| Field | Meaning |
| --- | --- |
| `schemaVersion` | Manifest format version, currently 2. Version 1 manifests still open, and are saved as version 2. |
| `projectId` | Stable identifier. Made from the folder name when missing. |
| `displayName` | The name the studio shows. |
| `game` | The game the project targets, such as `quake`, `quake2`, `quake3` or `doom`. Empty uses the game of the linked installation. |
| `sourceFolders` | Folders that hold your sources. |
| `packageFolders` | Asset folders. `map textures --project-root` checks a map's textures against them. |
| `outputFolder` | Where the Build page writes its command manifests. |
| `tempFolder` | Folder for temporary files. |
| `selectedInstallationId` | The game installation profile this project uses. |
| `compilerSearchPaths` | Extra folders to search for compiler programs. |
| `compilerToolOverrides` | Exact compiler programs, as a list of `toolId` and `executablePath` pairs. These win over paths chosen on the Build page while the project is open. |
| `registeredOutputPaths` | Compiled outputs recorded for the project. |
| `settingsOverrides` | Per-project choices: `selectedInstallationId`, `editorProfileId`, `paletteId`, `compilerProfileId` and `aiFreeMode`. Setting `aiFreeMode` to `true` keeps AI off while the project is open; `false` cannot turn AI on. |
| `release` | How the project is packaged and described when released; see [Release settings](releases.md#release-settings). |
| `createdUtc`, `updatedUtc` | When the manifest was created and last saved. |

Keys SlopStudio does not know, for example from a newer version, are kept when it saves the manifest.

</details>

**File** > **Copy Project Manifest** (<kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>M</kbd>) copies the resolved
manifest, for example to attach to a bug report.

## Hingeworks map experiment

The source checkout includes `samples/projects/quake2-hingeworks`, an original
Quake II rerelease (Q2RE) deathmatch map project. Open that folder to continue
editing its current **Alpha 5 development build**, `game/baseq2/maps/hingeworks_a5.map`.
Alpha 5 remains unreleased while refinement and review continue. Captures and
validation records identify their exact build; earlier screenshots do not verify
later changes. Release requires the map owner's explicit decision.
Alpha 4 remains the latest approved release.
Link your own rerelease installation for the stock textures, sounds and music;
no game assets ship with the sample. Alpha 4 corrects brush joins and a texture
coordinate precision issue that caused broken baked shadows. It retains the
texture alignment, trim, clipping, restrained Q2RE shadow lights and fog from
Alpha 3. The final build was reviewed in 24 native engine views with four
feature comparisons, and passed 60 rerelease movement checks.
The project's readme records its design, engine captures and verification limits;
human multiplayer balance testing remains outstanding.

Map versions are independent of SlopStudio's application version. The project
uses `0.1.0-alpha.5` in release settings, **Alpha 5** in player-facing text, and
`hingeworks_a5` as its engine map name. Development revisions stay on Alpha 5
until its release is approved; subsequent versions keep earlier released
packages unchanged. See [Package and
release](releases.md) for the release controls.

## Panic Protocol campaign experiment

The source checkout also includes `samples/projects/quake2-panic-protocol`, a
three-level Quake II rerelease campaign, **Alpha 2** (`0.1.0-alpha.2`). Open its
folder as a project and link your own rerelease installation. The maps follow a
mostly linear mission through a Strogg datacenter, with optional objectives,
six secrets and return travel between levels. Co-op spawn banks and shared
objective state support up to eight players.

The project's readme links the 81-page design PDF, editable floor plans,
visual refinement plans, a native before/after gallery, review history,
authoring tools and validation evidence. Alpha 2 refines the architecture,
machinery, materials, lighting and landmarks while preserving the campaign
route, and gives every control and sign solid yellow-on-black lettering. Its
released archive is `releases/panic-protocol-alpha2/`. Its Alpha status includes
known testing limits: automated movement and objective checks
do not establish combat balance, and the available MMREX build rejected local
split-screen clients sharing one Steam identity. Human single-player and
independent multiplayer playtesting remain necessary.

Campaign versions are independent of SlopStudio's version. The project keeps
each released archive and checksum immutable; `next_alpha.py` starts the next
revision and reopens its planning checkpoint. No commercial game assets or
engine binaries are included.

## Check project health

Choose **Project** > **Validate Project** to run the health checks. SlopStudio switches to the
Workspace page and lists anything that needs attention under **Problems**: a missing manifest or
source folder, a newer manifest version, a missing `.slopstudio/.gitignore` in a Git repository, no
linked game installation, or a game whose assets are not indexed or whose index is out of date.
Activate the row to apply its fix, such as initialising the manifest or indexing the game. Output
and temporary folders that do not exist yet are not problems: they are created when first needed.
Warnings alone do not block your work. `slopstudio --cli project validate` exits with code 4 only for blocking problems, and with code 3
when the folder has no manifest yet.

## Add your game installations

A game installation profile tells SlopStudio where a game is installed, which game it is, and which
packages it loads. Profiles tell the Build page which game to launch, and a Doom installation's base
packages give your PWADs their palette. SlopStudio never writes into a game folder without your
permission.

### Detect Steam and GOG games

1. Choose **Detect** in **Game Installations** (or the readiness banner's quick action), or
   **Project** > **Detect Game Installations** (<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>G</kbd>).
   Candidates appear under **Detected candidates** in **Game Installations**, with their store and a
   match percentage.
2. Select a candidate and choose **Import Detected** (shown whenever candidates are ready).
   The candidate is saved as a read-only profile.

The scan runs in the background as a **Detect Game Installations** task in **Activity**, and the
studio stays usable while it reads the library folders. **Detect** is unavailable until the
scan ends. To stop it, select the task and choose **Cancel**, or use **Cancel Running Task**; a
cancelled scan leaves the list of candidates as it was.

Detection looks in common Steam library folders, including extra libraries listed by Steam, and in
common GOG folders. It recognises a game by its folder name, its program and its data files, such as
`id1/pak0.pak` for Quake, whatever the case of their names. Doom 3 (with its BFG Edition, dhewm3
and RBDOOM-3-BFG), Quake 4, Prey (2006) and The Dark Mod are recognised by their base game folder
(`base`, `q4base` or `darkmod`) together with the folder name, Doom 3's `base/pak000.pk4` or the
game's program. The Dark Mod's installation folder is the one that holds its `darkmod` folder. These
games have been tested only with made-up folders, and SlopStudio does not read Doom 3 BFG Edition's
`.resources` files. A folder is offered as one game: the
game whose data files are in it or, when none are found, the game whose name fits the folder best,
at a lower match percentage. It looks for the program in the game folder and up to two folders below
it, such as `bin/x64`; for a program kept deeper, add the installation with
`install add <root> --install-executable <path>`. Detection only reads; nothing is saved until you
import a candidate.

### Add an installation by hand

1. In **Game Installations**, choose **Add**.
2. Choose the game's root folder.
3. Choose the game from the list, for example **Quake [quake]** or **Doom-family [doom]**. Choose
   **Custom / Unknown [custom]** for anything else.
4. Enter a name, or keep the suggested one.
   The profile is saved as read-only.

### Choose the installation to use

Select a profile and choose **Use** to make it the default; its row shows **in use**, and the Build
page launches it. Each row also shows **Ready**, or **Needs Review** when a check fails, such as a
missing root folder. **Remove** deletes the profile only, never game files. A project manifest can
also record an installation for the project, which the project health checks report.

### Index the game's assets

Select a profile and choose **Index Assets**, or **Project** > **Index Game Assets**. SlopStudio reads
the game's own packages once, in the background, and remembers every file they hold, the Quake III
shaders they declare and the Doom-family names they define. Releases use this index to leave the
game's own files out, and the Levels page's **Dependencies** uses it to mark references the game
provides. The index is kept with SlopStudio's own data, never in the game folder.

Each row says **assets indexed**, **assets not indexed** or **asset index out of date**; an index
goes out of date when the game's packages change, for example after a patch. Indexing knows the
standard packages of Quake, Quake II, Quake III Arena, Doom, Heretic and Hexen and their official
expansions, every `.pk4` in the base folder of Doom 3 (and Resurrection of Evil), Quake 4, Prey and
The Dark Mod, whose `.mtr` material names it also remembers, plus any base packages saved in the
profile. See [Package and release](releases.md).

### Allow test maps

Profiles are read-only to start with. Quake-family engines only load maps from a game folder's `maps`
folder, so launching a build from the Build page needs to copy the map there. The first time, the
Build page asks whether to **Allow Test Maps** for that installation; if you allow it, the profile
keeps that permission. The **Allow test maps** check box in **Game Installations** grants or
withdraws the same permission for the selected profile, and rows with permission show
**test maps allowed**. Only the built map and its lighting files are copied, or for Doom 3, Quake 4,
Prey and The Dark Mod the map with its `.script` and the `.proc`, `.cm` and `.aas` files `dmap`
wrote. Building those maps runs the game but writes nothing into its folder. See
[Build and launch](build-and-launch.md).

## Search and replace across the project

Project search looks for text in your project's source files and in the documents open on the Code
page, including unsaved changes.

1. Choose **Edit** > **Find In Project Files…** (<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>F</kbd>), or
   **Find in Project** on the Code page.
   The **Search Results** tab opens on the Code page.
2. Type the text in **Find** and choose **Search**.
   The search runs in the background; **Cancel** stops it.
3. Optionally tick **Match case** or **Whole words**, or open **File filters** and enter **Include**
   and **Exclude** patterns, separated by semicolons. A pattern with a slash, such as `scripts/*.cfg`,
   matches a path in the project; otherwise it matches a file name, such as `*.qc`.
4. Activate a result to open the file at that line.

To replace, tick **Replace with**, type the new text and choose **Search** again to see each change
before and after. An empty replacement deletes the matches. Choose **Apply Preview…** and confirm.
Open documents get the change as an unsaved edit you can undo; files that are not open are saved
straight away, keeping their encoding and line endings. If a file changed since the preview, the whole
batch is refused, and a failure part-way does not undo files already saved: the report lists them.

Search skips untitled documents, package entries, `.sloppackage` drafts, and folders such as
`.git`, `.slopstudio`, `build`, `external`, and the project manifest's configured output, temporary
and release output folders. See [Code and scripts](code.md) for the editor itself.

## Save and restore a workspace

A workspace file remembers what you were working on: the project, the open package or package draft,
the map, the saved Code tabs (including split-pane tabs), the editable model sources open in the
Mesh Editor, **Design Prop** and **Assemble**, the selected texture, model and sound, and the page
you were on.

- Choose **File** > **Save Workspace** to update the active `.slopworkspace` file (or prompt for a
  file name when none is active), or **File** > **Save Workspace As…** to write a new one.
- Choose **File** > **Open Workspace…**, pick a saved workspace from **File** > **Open Recent**
  (under **Workspaces**) or Go to File (<kbd>Ctrl</kbd>+<kbd>P</kbd>), drop the file on the window,
  or start SlopStudio with `--open <file>` to restore it.

A workspace stores references, not contents: save your maps, packages and other documents first.
It does not keep unsaved edits, undo history or camera positions, and opening one never runs a
compiler, launches a game or installs anything. Paths are stored relative to the workspace file, so
you can move a folder that contains both. Opening a different project or choosing **File** > **Close
Project** detaches the active workspace file so you do not overwrite another project's workspace.

## Bring your work over from VibeStudio

SlopStudio was called VibeStudio until 15 November 2026. Everything VibeStudio wrote still opens:

| What VibeStudio wrote | What SlopStudio does with it |
| --- | --- |
| Settings | Copied into SlopStudio's settings the first time it starts with none of its own. The VibeStudio copy is left as it was. |
| Recovery copies, logs and caches in your user folders | The VibeStudio folders are renamed to SlopStudio's the first time it starts, when SlopStudio has none yet. |
| A project's `.vibestudio` folder | Renamed to `.slopstudio` the first time SlopStudio opens the project, with the manifest, builds, compiler runs and backups inside. A manifest that keeps temporary files under `.vibestudio` is read as `.slopstudio`. |
| `.vibepackage` drafts and `.vibeworkspace` files | Open, save and recover as before. New ones are `.sloppackage` and `.slopworkspace`. |
| Models, assemblies, gesture and control profiles, release records and other saved documents | Open as before; they are saved with the new format names. |
| VibeMap2 and VibeMap3 compiler ids, executables and version banners | Recognised as SlopMap2 and SlopMap3. |
| `VIBESTUDIO_*` environment variables | Still read when the matching `SLOPSTUDIO_*` variable is not set. |
| A package's `vibestudio_overrides` material script from **Override in Package** | Kept: later overrides are added to it, so the game still reads every copy in the right order. New packages get a `slopstudio_overrides` script. |
| Recovery copies of models and package copy reviews | Still match the files they were made from. |

Two things are not carried over:

- A `vibestudio_<map>.pk3` that VibeStudio deployed to a Quake III game folder stays there, and the
  game loads it after SlopStudio's `slopstudio_<map>.pk3`. **Deploy** warns about it; remove it to
  play the new build.
- A Quake or Quake II PAK slot that VibeStudio deployed is treated as somebody else's PAK, so
  SlopStudio deploys to the next free slot and leaves it alone.

## Command-line equivalents

| Task | Command |
| --- | --- |
| Create or refresh a manifest | `slopstudio --cli project init <folder>` |
| Show the manifest and health | `slopstudio --cli project info <folder>` |
| Check health | `slopstudio --cli project validate <folder>` |
| Inspect Git worktrees and hygiene | `slopstudio --cli project worktrees <folder>` |
| List project files | `slopstudio --cli project files <folder> --where "kind=image"` |
| List, detect or add installations | `slopstudio --cli install list`, `install detect`, `install add <root>` |
| Use, check or remove a profile | `slopstudio --cli install select <id>`, `install validate <id>`, `install remove <id>` |
| Index a game's assets, or check its index | `slopstudio --cli install register build <id>`, `install register info <id>` |
| Package and release the project | `slopstudio --cli release plan <folder>`, `release publish <folder>` |
| Search project text | `slopstudio --cli asset find <folder> --find <text>` |
| Replace project text | `slopstudio --cli asset replace <folder> --find <old> --replace <new>` |
| Save or check a workspace | `slopstudio --cli workspace create <file>`, `workspace inspect <file>` |

For example:

```sh
slopstudio --cli install detect --root "D:/SteamLibrary"
slopstudio --cli install add "C:/Games/Quake" --install-game quake --install-name "Quake" --dry-run
slopstudio --cli asset find ./mymod --find player --whole-word --include "*.qc;*.qh" --json
slopstudio --cli asset replace ./mymod --find old_shader --replace new_shader --include "scripts/*"
slopstudio --cli workspace create ./work.slopworkspace --project ./mymod --active-module levels
```

`asset replace` only previews unless you add `--write`. `install detect` never saves profiles. See
[Command line](cli.md) for running these commands.

## Learn more

- [Package and release](releases.md): package the project for players.
- [Game installations](../GAME_INSTALLATIONS.md): profile data, detection sources, the asset index and
  safety rules.
- [Project search](../PROJECT_SEARCH.md): matching rules, limits and partial-write reporting.
- [Portable workspaces](../WORKSPACES.md): the `.slopworkspace` format.
- [CLI strategy](../CLI_STRATEGY.md): every `project`, `install` and `workspace` option.
