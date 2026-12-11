# Managed and Portable Workspaces

SlopStudio provides two complementary workspace models:

1. **Managed Workspaces** (primary workflow): isolated, auto-saved working areas
   stored in user data that keep all maps, mods, assets, workspace settings,
   open tabs, Git-like save points, third-party credits/licences, and release
   packages neatly together.
2. **Portable `.slopworkspace` Files**: lightweight JSON session snapshots that
   point to an external project folder, open map, package, and tabs for sharing
   or moving alongside an existing folder tree.

---

## Managed Workspaces

A managed workspace gives a creator one self-contained home for a map, episode,
or mod without having to wire up loose folders by hand.

### Storage layout

By default, managed workspaces live in `<user-app-data>/workspaces/<id>/` (or
beside an overridden settings file, or in `SLOPSTUDIO_WORKSPACES_DIR` when set):

```text
<workspaces>/<id>/
  workspace.json      metadata, linked installation, game/mod packs, standalone
                      flag, workspace studio settings, and resumable tabs
  content/            game-layout files (maps/, textures/, sound/, models/,
                      scripts/, prefabs/, ...) + synced .slopstudio/project.json
  attributions.json   per-file licensing & credits review ledger
  CREDITS.txt         maintained human-readable third-party credits & licences
  .snapshots/         content-addressed SHA-256 object store & save-point log
  releases/           packaged releases (kept cleanly outside content/)
```

### Installation binding, automatic game packs, source ports, and selectable mods

- Game installations live cleanly in **Settings → Game Installations** and stay
  **read-only** — SlopStudio never places game pack definitions, workspace
  folders, or authored files inside your game installation directory.
- Every game installation automatically receives its matching built-in **Game
  Pack** inside SlopStudio (for example Quake, Quake II, Quake III Arena, Doom,
  or Doom 3), along with per-installation settings for your **Source Port** of
  choice, launch profile, extra launch arguments, compiler profile, palette, and
  optional default mod.
- SlopStudio non-destructively discovers all mods installed inside each game
  installation (sibling mod folders such as `xatrix`, `hipnotic`, `ad`,
  `missionpack`, `fms/*`, or Doom PWADs/PK3s) and presents them as **selectable
  mods** when creating or editing a workspace. Selected mod packages mount
  cleanly read-only alongside base game content.
- **Standalone mode** marks the workspace as self-contained: retail and mod game
  content is hidden from the Level Editor's asset browsers and release planning
  keeps every workspace file rather than omitting stock-matching paths.

### Automatic saving and resuming

Changes to open maps, Code tabs (including split-pane tabs), Model/Texture/Audio
sources, selected assets, active work surface, and workspace studio settings
(editor profile, palette, compiler profile, Level grid size/snap, texture locks,
Level asset scope, and AI-free mode) are automatically saved into
`workspace.json` and restored cleanly the next time you open that workspace.

### Incorporating content, credits, and licences

Use **Incorporate…** (**Incorporate Files…** or **Incorporate Folder…**) on the
Workspace **Content** tab, drag and drop external files or folders directly onto
the **Content** list, use **Incorporate into `<Workspace>`** from the context
menu in **Packages**, **Textures**, **Models**, or **Audio** when browsing an
external archive, or click the inline **Incorporate** triggers in the Level
Editor's Textures, Models, Sounds, and Prefabs sidebars (or run
`slopstudio --cli workspace incorporate`):

- External files are copied into `content/` and routed automatically by asset
  category (`textures/`, `sound/`, `models/`, `maps/`, `scripts/`, `prefabs/`),
  optionally under a subfolder you choose.
- Adjacent `LICENSE*`, `COPYING*`, `CREDITS*`, or `README*` files next to the
  source are scanned for licence hints (such as CC-BY-4.0, CC0, MIT, GPL).
- Incorporated assets are recorded in `attributions.json` with a default status
  of **Needs Review** and an automatic note reminding you to verify credits and
  licence terms before packaging.
- Review and update entries in the Workspace **Credits** tab (marking items as
  **Verified**, **Original**, or **Needs Review** with author, licence, source
  URL, and notes). SlopStudio maintains `CREDITS.txt` automatically (redacting
  local machine directory paths).
- During release planning (`core/release_plan`), pending **Needs Review** files
  surface as non-blocking `attribution-review` advisories, while **Verified**
  third-party entries flow directly into generated Markdown release notes and
  plain-text `README.txt` credit sections.

### Git-like save points

Every managed workspace includes local, content-addressed versioning under
`.snapshots/` (zlib-compressed blobs keyed by SHA-256):

- **Save Point…** captures all files in `content/`, `attributions.json`, and
  the current session state with a message and optional tag (such as `v0.1`).
- **Working Diff** compares live `content/` files against the active head save
  point, reporting added, modified, and removed paths.
- **Restore** always creates an automatic safety save point of the current
  working state first (unless disabled in CLI with `--no-safety`), verifies blob
  SHA-256 digests, and restores both `content/` and `attributions.json`.
- **Delete** removes a save point and garbage-collects unreferenced object blobs.

### Seamless Level Editor filtering

When working in **Levels**, the Textures, Models, and Sounds browsers share a
compact **Asset Source** filter persisted per workspace:

- **In This Map** (Textures tab): shows textures already referenced by the map.
- **Workspace Only**: shows only assets inside the active workspace's `content/`.
- **Workspace + Game**: merges workspace assets with retail game packages from
  the linked installation (and mod directory/packs), tagging each asset's origin
  and highlighting unverified third-party textures.
- **Game Content Only**: lists retail game packages only (hidden when
  **Standalone** is enabled).
- **Release & cross-surface sync**: saving maps (`content/maps/`) or scripts
  inside a workspace automatically refreshes the Workspace **Content** composition
  chart, **Save Points** working-change indicator, and status bar. Creating a
  new map (**File → New Map…**) pre-selects the workspace's game and mod packs,
  opening a workspace selects its target game's compiler profile on **Build**,
  and clicking an `attribution-review` advisory inside **Package and Release**
  jumps directly to Workspace **Credits** for that asset.
- **Global status-bar quick switcher & closing workspaces**: clicking the
  workspace chip in the bottom status bar (or the workspace pill in the
  Workspace header) opens a non-blocking popover showing file counts,
  working-change count, pending credits, **Save Point**, **Incorporate…**,
  **Review Credits**, **Close Workspace**, and one-click switching between
  managed workspaces. Closing a workspace auto-saves its state and returns to
  the simplified empty Workspace chooser.

### Managed workspace CLI

```sh
slopstudio --cli workspace list --json
slopstudio --cli workspace new "Iron Foundry" --install q2-steam --mod-dir foundry --json
slopstudio --cli workspace info <id> --json
slopstudio --cli workspace incorporate <id> ./brick.png --subfolder foundry --json
slopstudio --cli workspace remove-file <id> textures/foundry/brick.png --json
slopstudio --cli workspace credits <id> --write-credits --json
slopstudio --cli workspace save-point <id> --message "Starter blockout" --tag v0.1 --json
slopstudio --cli workspace save-point <id> --list --json
slopstudio --cli workspace save-point <id> --status --json
slopstudio --cli workspace save-point <id> --restore <snapshot-id> --json
slopstudio --cli workspace delete <id> --yes --json
```

`managed-workspace-smoke` covers creation, installation/game-pack inheritance,
session/settings persistence, external file incorporation with adjacent licence
detection, credits/release integration, Git-like save points/restore/GC, and CLI
subcommands. `managed-workspace-ui-smoke` verifies the reworked Workspace page,
Level Editor asset scope filtering across retail PAK and workspace content,
save-point restoration, and session resumption offscreen.

---

## Portable Workspaces (`.slopworkspace`)

**File → Save Workspace** saves back to the active `.slopworkspace` file (or
prompts for a destination when none is active), and **File → Save Workspace
As…** writes a new `.slopworkspace` file. **File → Open Workspace…**,
**File → Open Recent** (under **Workspaces**), Go to File (`Ctrl+P`), drag and
drop, and a command-line file argument restore it. All workspace actions are
available through the command palette. The file joins the current project,
package or package draft, map (including its WAD map name), saved code tabs
(including split-pane code tabs), selected texture/model/audio entries, and
active studio module.

Switching to another project or choosing **File → Close Project** clears the
active workspace path and revision so a later **Save Workspace** does not
accidentally overwrite an unrelated project's workspace file. The Workspace
page header, **Workspace Details**, **Graph** tab and status-bar project chip
show the active workspace file when one is loaded.

This is a versioned UTF-8 JSON format owned by SlopStudio. It references saved
work; it does not contain asset payloads or replace editor saves. Save a texture
as `.vtexture`, audio as `.vsaudio`, meshes as `.mesh.json`, assemblies as
`.assembly.json`, and package drafts as `.sloppackage`. Each keeps its existing
validation, undo and recovery rules. The project's `.slopstudio/project.json`
continues to own build folders, compiler and installation choices; a workspace
selects that project instead of copying those settings.

## Restoring work

The project is restored first, then the package, map and code tabs, followed by
asset selections and the active module. Existing dirty package/map guards still
apply. Already-open code tabs keep their unsaved edits. Opening adds saved tabs
to the current session; it does not close unrelated tabs or authoring dialogs.
Missing references are reported, and available references can still open.
An asset selection is restored only when its package entry is unambiguous.
Saved package drafts resume through the ordinary package document service.

Workspace creation never starts a compiler, launches a game, installs anything,
or runs a command from the file. It stores no AI credentials or machine settings.
Unsaved buffers, temporary package-entry copies, preview worker state, undo
history, camera poses, and open asset-authoring dialogs are not captured in v1.
Saved level views and each editor's recovery remain separate. Save authoring
documents before closing them; reopen those sources through their editor.

## Format contract

```json
{
  "format": "slopstudio-workspace",
  "version": 1,
  "project": "game",
  "package": "game/assets",
  "map": "game/maps/arena.map",
  "mapName": "",
  "codeFiles": ["game/scripts/arena.shader"],
  "currentCodeFile": "game/scripts/arena.shader",
  "activeModule": "textures",
  "assetSelections": {"textures": "textures/arena/wall.dds"},
  "extensions": {}
}
```

`format` and integer `version` are required. Other fields are optional; paths
and lists default empty, and `activeModule` defaults to `workspace`. Paths are
relative to the workspace file, not the process working directory. Writers use
relative paths where possible, including `../` references to nearby projects.
Moving a directory tree containing both the workspace and its referenced files
preserves those links. External absolute references remain machine-specific;
moving only the workspace requires relocating its references. URI, device and
drive-relative paths are rejected. Reference inspection does not read asset
payloads or modify the referenced files.

Module IDs are `workspace`, `levels`, `models`, `textures`, `audio`, `packages`,
`code`, `shaders`, `build` and `settings`. Asset selections accept only
`textures`, `models` and `audio`, require a package reference, and use safe
package virtual paths. `currentCodeFile` must appear in `codeFiles`.

The reader admits at most 1 MiB, 128 code files, 4096 characters per path and
64 characters in `mapName`. It validates types and rejects unsupported versions
and unknown top-level fields. Custom metadata belongs in `extensions`, whose
JSON object is retained through load/save and Save As. No extension is executed.
When the Code editor has a split pane open, saved split-pane tabs, active
split-pane file and active group (`1` or `2`) are stored under
`extensions["slopstudio.codeSplit"]` using workspace-relative paths so v1
readers stay backwards-compatible; missing split-pane files are included in
`missingReferences`. The same size bound includes extension data. Failed
parsing leaves the caller's previous document untouched.

Saves take a destination lock and check the previously reviewed SHA-256
revision. New files publish without replacing an existing destination;
replacement uses an atomic save with no direct-write fallback. The destination
folder must exist and a symbolic-link destination is refused. Existing files
must be compatible workspaces. An external edit invalidates the shell's saved
revision; reopen and review it or save elsewhere. A noncooperating writer can
still race the final check on an existing file, as with the other document
writers; the lock coordinates SlopStudio writers.

## CLI

```sh
slopstudio --cli workspace create ./work.slopworkspace \
  --project ./game --package ./game/assets --map ./game/maps/arena.map \
  --code ./game/scripts/arena.shader --active-module textures --json
slopstudio --cli workspace inspect ./work.slopworkspace --json
slopstudio --cli workspace create ./session.slopworkspace --from-session --dry-run
```

Repeat `--code` to include more tabs; `--current-code` selects one, and
`--map-name` identifies a map inside a WAD. `--from-session` reads the last
persisted session and current project from settings, then applies explicit
options. It cannot capture unsaved content from a running GUI. `--overwrite`
permits replacement of a reviewed compatible workspace and retains its
extensions. `--dry-run` validates and reports without creating a file or lock.

Inspection returns relative references, a revision and `missingReferences`.
Missing referenced assets are diagnostics, not a schema failure. Missing input
workspace files return exit 3; malformed/unsupported files return exit 4;
invalid CLI options return exit 2. The shell and CLI share
`core/workspace_document`; there is no second workspace serializer.

`workspace-smoke` covers relocation, bounds, extensions, stale saves, invalid
inputs, and CLI behavior. `workspace-ui-smoke` exercises shell restoration and
capture using a high-contrast theme, 150% text and expanded translations, with
no keyboard/mouse injection or operating-system capture.
