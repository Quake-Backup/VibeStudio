# Game Installations

SlopStudio builds on PakFu's installation profile concept and expands it into
project-aware game management.

## Current Implementation

- Manual profiles are active in settings, GUI, and CLI.
- Steam and GOG detection are active as read-only candidate scans. Detected
  candidates are shown for confirmation/import in the GUI and through
  `--detect-installations` or `install detect`; candidates are not saved until
  the user confirms them. A candidate's executable is searched for at the
  root and at most two folders below it (shallowest first), so a folder that
  only shares a name hint, such as a large modern install in the same Steam
  library, is never walked file by file. On a machine with DOOM Eternal and
  Quake Champions in its libraries this took the Steam scan from about 3.8 s
  to 0.25 s with the same candidates.
- A folder is matched to a game by its expected base packages and by its
  name. Packages are looked up without regard to case (`Id1/PAK0.PAK` is
  Quake's `id1/pak0.pak` on a case-sensitive filesystem), through the same
  lookup the game asset index uses. A folder name fits a game when it is one
  of the game's name hints or contains one; a hint that merely contains the
  folder name does not count, so a folder called `Quake` is not also offered
  as Quake II and Quake III. Name-only candidates (62%) are dropped when
  another game's packages are in the folder, and among name-only candidates
  only the closest name is kept: an exact hint beats a contained one, and a
  longer contained hint beats a shorter one. Two games whose packages are both
  present are both offered.
- idTech4 games (Doom 3, including the BFG Edition and source ports such as
  dhewm3 and RBDOOM-3-BFG; Quake 4; Prey (2006); The Dark Mod) are offered only
  when their base game folder (`base`, `q4base`, `darkmod`) is in the folder
  and its name, a stock package (`base/pak000.pk4` for Doom 3; the other
  games' package names are not used as evidence) or the game's executable
  also points at it. So a later game named Prey on another engine is not
  offered, and because Doom 3 and Prey share their base folder and package
  name, a folder whose name or executable names one of them is not offered as
  the other. "Quake 4" contains Quake's hint, and its exact hint wins. The Dark
  Mod runs from inside its `darkmod` folder, so its installation root is the
  folder that holds `darkmod`; validation warns when an idTech4 root has no
  base game folder. A Doom 3 BFG Edition candidate warns that its own
  executable has no `dmap` and that its `.resources` archives are not read.
  idTech4 detection has been tested only with synthetic folders.
- Profiles store a stable ID, game key, engine family, display name,
  installation root, optional executable, base/mod package paths, palette
  default, compiler-profile default, read-only state, hidden state, and
  timestamps.
- Known game keys include `custom`, `doom`, `heretic-hexen`, `strife`, `doom64`,
  `quake`, `hexen2`, `halflife`, `quake2`, `heretic2`, `sin`, `kingpin`,
  `daikatana`, `sof`, `quake3`, `rtcw`, `wolfet`, `jk2`, `ja`, `stvef`, `ef2`,
  `sof2`, `mohaa`, `cod1`, `alice`, `fakk2`, `openarena`, `xonotic`,
  `tremulous`, `doom3`, `quake4`, `prey`, `darkmod`, `etqw` and `wolf2009`.
- Validation is read-only: it checks the root path, optional executable, saved
  package paths, expected base package hints, and whether the engine family is
  still generic.
- CLI commands are available through `--installations-report`,
  `--detect-installations`, `--add-installation`, `--select-installation`,
  `--validate-installation`, `--remove-installation`, `install list`, and
  `install detect`.
- The read-only state is enforced for test maps. A Quake-family engine loads a
  map only from a game folder's `maps` directory, so launching a build copies
  it there (`<root>/<game folder>/maps`, plus any `.lit` and `.lux` beside the
  BSP). That copy is refused while the profile is read-only, which it is by
  default; the Build page asks **Allow Test Maps** once and saves the answer on
  the profile, and `launch run --deploy --allow-test-maps` does the same from
  the CLI. The Workspace installation list marks such profiles "test maps
  allowed" and has an **Allow test maps** check box for the selected profile,
  which also takes the permission back. The game folder is a single folder name inside the installation,
  never a path, and nothing else in the installation is written.
- Project manifests can carry project-local overrides for selected install,
  editor profile, palette, compiler profile, compiler executable search
  paths/overrides, registered compiler outputs, and AI-free mode. Since
  manifest schema 2 they also name the project's `game`, which wins over the
  installation's when they differ.
- Each installation can have a game asset index: a read-only scan of its stock
  packages recording every file (path, size, CRC-32), every Quake III shader
  declaration and every Doom-family name. **Index Assets** on the Workspace
  page, **Project** > **Index Game Assets**, and `install register build`
  create it in the background; it is saved beside the settings as
  `asset-registers/<id>.json`, never inside the installation. The Workspace
  row shows "assets indexed", "assets not indexed" or "asset index out of
  date", and **Project Health** offers to index a linked installation that has
  no usable index. Releases use it to leave the game's own files out, and the
  Levels **Dependencies** check uses it to mark references the game provides.
  See [Project releases](PROJECT_RELEASES.md#the-game-asset-index).

## Goals
- Detect installed games without modifying them.
- Let users confirm and edit detected profiles.
- Track base game paths, mod paths, source ports, compilers, palettes, package roots, launch commands, and test-map commands. [test-map copy active: each known game declares its base game folder]
- Support multiple installs of the same game.
- Keep project-local overrides separate from global user profiles.

## Detection Sources
Initial detection should cover:
- Steam libraries. [active]
- GOG installations. [active]
- Epic/EOS installations where relevant.
- Manually selected directories. [active]
- Common source-port and mod-manager layouts.
- Existing PakFu profile data once a migration path exists.

## Profile Data
Each profile should eventually include:
- Stable profile ID. [active]
- Game key and engine family. [active]
- Display name. [active]
- Installation root. [active]
- Base package directories. [active]
- Mod/package directories. [active]
- Executable path and launch arguments. [executable path active; launch
  arguments planned]
- Palette and texture defaults. [palette default active; texture defaults
  planned]
- Compiler profile defaults. [active: `slopmap2` for Quake and Quake II,
  `slopmap3` for Quake III, `idtech4-dmap` for the idTech4 games, whose own
  executable builds their maps; profiles saved with the earlier `ericw-tools`
  and `q3map2` labels migrate automatically]
- Validation rules for required files. [active]
- Project-local selected-install overrides. [active]

## Safety Rules
Prepared Quake-family builds deploy the complete captured assets and runtime
outputs through the ordinary package publisher. Quake/Quake II use reviewed
numbered PAK slots; Quake III uses `slopstudio_<map>.pk3`. A per-slot receipt
remembers each classic map without authorizing replacement of registered base
or mod packages. Read-only permission is granted per operation and never saved
as a profile change. Review details, backup behavior and source-port limitations
are documented in [prepared builds](LEVEL_EDITOR.md#prepared-builds-with-current-assets).

- Detection must be read-only.
- Indexing an installation's assets must be read-only, and the index stays
  outside the installation.
- Profile creation must be user-confirmed.
- Package writes should happen through staged project/package workflows.
- Never assume commercial game data can be redistributed. Releases leave every
  file the game asset index lists out of the package unless the project's copy
  differs, and say when the game's files could not be checked.
