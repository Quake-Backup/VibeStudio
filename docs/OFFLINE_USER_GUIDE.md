# SlopStudio Offline User Guide (0.1.0-alpha.1)

The SlopStudio user manual in a single file, for reading offline. It is
generated from the pages in [docs/manual](manual/index.md) by
`scripts/generate_offline_guide.py`; edit those pages, not this file.
Release packages also include the manual as HTML: open
`docs/html/index.html` in a browser.

> [!WARNING]
> SlopStudio is pre-alpha and highly untested. Work on copies of your files
> and keep backups. [Project status](manual/status.md) explains what is and
> is not tested.

## Contents

- **Get started**
  - [Welcome to SlopStudio](#welcome-to-slopstudio)
  - [Project status](#project-status)
  - [Install SlopStudio](#install-slopstudio)
  - [First-run setup](#first-run-setup)
  - [A tour of the studio](#a-tour-of-the-studio)
- **Use the studio**
  - [Workspaces, projects and game installations](#workspaces-projects-and-game-installations)
  - [Level editing](#level-editing)
  - [Map scripts for idTech4](#map-scripts-for-idtech4)
  - [Editor profiles and controls](#editor-profiles-and-controls)
  - [Packages](#packages)
  - [Package and release](#package-and-release)
  - [Textures and sprites](#textures-and-sprites)
  - [Font atlases](#font-atlases)
  - [Materials and shaders](#materials-and-shaders)
  - [Visual effects](#visual-effects)
  - [Models](#models)
  - [Audio](#audio)
  - [Code, scripts and shaders](#code-scripts-and-shaders)
  - [Build and launch](#build-and-launch)
  - [AI assistant (optional)](#ai-assistant-optional)
- **Reference**
  - [Accessibility and languages](#accessibility-and-languages)
  - [Command line](#command-line)
  - [Troubleshooting and FAQ](#troubleshooting-and-faq)
  - [Build from source](#build-from-source)

## Welcome to SlopStudio

SlopStudio is a free, open-source (GPLv3) studio for making content for idTech1
(Doom family), idTech2 (Quake and Quake II), idTech3 (Quake III family) and
idTech4 (Doom 3 family, early support) games. It brings level editing, models, textures, audio, packages, code and
shaders, compiling and game launching together in one window on Windows, macOS
and Linux, with an optional AI assistant and a command line that uses the same
services as the studio.

> [!WARNING]
> **SlopStudio is pre-alpha and highly untested.** It is not ready for
> production work. Most features have automated tests, but very few have been
> used in real projects, no release has been published yet, and many planned
> parts of the studio do not exist yet. Work on copies, and back up your maps,
> packages and projects before you open them in SlopStudio.
> [Project status](manual/status.md) explains what is and is not tested, and what
> alpha will need.

### What you can do today

**Available** means implemented and covered by automated tests, but not yet
proven in real projects. **Partial** means some formats or workflows work; the
linked page lists the gaps. **Planned** means not built yet.

| Area | What works today | Status |
| --- | --- | --- |
| [Workspace and projects](manual/projects.md) | Open a project folder and write its manifest, check project health, find files by name, add or detect game installations, save and reopen workspaces | Available |
| [Level editing: Doom family](manual/levels.md) | Open, edit and save Doom and Hexen maps in WADs, including UDMF; draw and shape sectors; build nodes with ZDBSP or ZokumBSP | Partial |
| [Level editing: Quake family](manual/levels.md) | Edit Quake and Quake II `.map` brushes, entities and texture alignment in a four-view workspace; prefabs; compile with SlopMap2 | Partial |
| [Level editing: Quake III](manual/levels.md) | Brushes, curved patches and shader images in the 3D view; compile with SlopMap3 and package the result as a PK3 | Partial |
| [Familiar editor controls](manual/editor-profiles.md) | 19 editor profiles bring the keys, mouse gestures, camera and layout of editors such as TrenchBroom, NetRadiant Custom, GtkRadiant, Hammer and Ultimate Doom Builder | Partial |
| [Models](manual/models.md) | View and animate MDL, MD2 and MD3 models; edit meshes, including imported OBJ files, and export MDL, MD2 or MD3; design simple props; assemble tagged models; build Quake III player packages | Partial |
| [Textures](manual/textures.md) | Browse images, sprites and palettes; paint in the layered Texture Editor; export PNG, TGA, PCX, Quake WAD2, Quake II WAL and Doom flats and patches | Partial |
| [Audio](manual/audio.md) | Preview sounds in packages; edit WAV, MP3, FLAC, Ogg Vorbis and Doom sounds; multitrack sessions; deliver sounds in each game's format. Linux builds cannot play or record audio yet | Partial |
| [Packages](manual/packages.md) | Browse, extract, validate and compare PAK, WAD, ZIP and PK3 files and plain folders; stage changes with undo; save a new package; drafts and automatic recovery | Available |
| [Package and release](manual/releases.md) | Package a project, map, model or textures with only your own files, leaving out what the game already has; keep a changelog; generate release notes and a readme; publish with a distribution archive and a record of each release | Partial |
| [Code and scripts](manual/code.md) | Edit QuakeC, shader scripts, configs and other text with highlighting, project-wide search and replace, and optional local language servers | Partial |
| [Materials and shaders](manual/materials.md) | Every texture, Quake III shader and Doom 3 material of idTech 1 to 4: a live, animated preview drawn by each engine's rules, editing as text or as nodes, checks the game would make, and saving into the package | Partial |
| [Build and launch](manual/build-and-launch.md) | Run chained compile pipelines with SlopMap2, SlopMap3, ZDBSP or ZokumBSP, jump to problems and leaks, and launch the game with your map. You provide the compiler programs | Partial |
| [AI assistant (optional)](manual/ai.md) | Off by default (AI-free mode). Opt in to ask a model about your map, code or build in the Assistant, and to use AI when generating levels, textures and sounds | Partial |
| [Command line](manual/cli.md) | Scriptable commands for projects, packages, maps, assets, builds and settings, with JSON output and stable exit codes; `cli commands` lists them all | Available |
| [Accessibility and languages](manual/accessibility.md) | High-contrast themes, text up to 200%, colour-vision options, every command reachable from the keyboard, screen reader announcements and spoken status. 47 interface languages are registered, but no translation is finished yet | Partial |

Not built yet: a sprite animation editor, and agentic AI workflows that carry
out multi-step work for you. The
[roadmap](ROADMAP.md) tracks them.

### Start here

1. [Install SlopStudio](manual/install.md): download, check and install a release, or
   run it from a folder.
2. [First-run setup](manual/first-run.md): choose your language, accessibility
   options, editor profile, games and compilers.
3. [A tour of the studio](manual/tour.md): find your way around the window, the pages
   and the panels.
4. [Project status](manual/status.md): what is tested, what is not, and how SlopStudio
   protects your files.

### Get help

- [Troubleshooting](manual/troubleshooting.md) covers common problems and where to
  look when something goes wrong.
- Report bugs and request features on
  [GitHub issues](https://github.com/themuffinator/SlopStudio/issues).
  [Report a problem](manual/status.md#report-a-problem) explains what to include.

## Project status

SlopStudio is pre-alpha. This page explains what that means, what has and has
not been tested, how SlopStudio protects your files, and the known limitations
in each area.

> [!WARNING]
> Do not use SlopStudio for production work yet. Open copies of your projects,
> maps and packages, and keep your own backups.

### What pre-alpha means here

SlopStudio is still being built. New features arrive often, and existing ones
change. Several parts of the planned studio, such as a sprite animation
editor and agentic AI workflows, do not exist yet. The parts that do exist have
automated tests, but almost none of them have been used by real people on real
projects. Expect rough edges, missing pieces and bugs, and please report what
you find.

### Where things stand

The studio covers a lot of ground: hundreds of automated test suites, 273
command-line commands, and editors for levels, models, textures, audio,
materials, packages and code. Breadth is not the same as readiness, though.
As of 16 November 2026:

- **There is no download yet.** No release has been published, and no nightly
  build has completed. The only way to run SlopStudio is to
  [build it from source](manual/building-from-source.md).
- **The automated builds are failing.** No **pr-ci** run on the main branch
  has passed all three platforms. The latest runs stop at compile errors on
  Linux and macOS, and the Windows release build fails too.
- **The first milestone is not finished.** Several of the
  [MVP exit criteria](ROADMAP.md#mvp-definition) are still open: builds from
  CI on all three systems, the full first-run setup, spoken feedback (TTS) and
  the AI documentation.
- **Nobody outside the project has used it.** No bug reports have come from
  outside testers yet.

### What alpha will need

SlopStudio will be called alpha only when all of these are true:

1. **pr-ci** passes on Windows, macOS and Linux on the main branch, with no
   tests switched off to get there.
2. A release built by the release workflow is published, and its installer or
   package has been installed and started on a clean machine for each system.
3. The [MVP exit criteria](ROADMAP.md#mvp-definition) are met.
4. For each game family (Doom, Quake, Quake II and Quake III), one real
   project has been taken by hand through the whole loop: open, edit, compile
   with the studio's own compilers, package, and play the result in the game.
5. People outside the project have tried that loop and reported back.

Until then every page in this manual treats SlopStudio as pre-alpha.

> [!NOTE]
> Version numbers such as `0.1.0-alpha.1` use the Semantic Versioning
> pre-release label. Semantic Versioning has no "pre-alpha" label, so the
> first builds carry `-alpha` while the project's status is still pre-alpha.
> The status on this page is the one that counts.

### What is tested

Every pull request and every change to the main branch is built and tested on
Windows, macOS and Linux by the project's continuous integration (the **pr-ci**
workflow on GitHub Actions). Those runs are failing at the moment (see
[Where things stand](manual/status.md#where-things-stand)). When a run completes, it:

- builds SlopStudio and runs several hundred automated tests: format readers
  and writers, parser fuzzing and deliberately damaged files, saving and
  recovery, command-line commands, theme contrast checks, and GUI tests that
  drive the real studio window with simulated input on an off-screen display;
- checks what the 3D views draw on Windows and Linux, with Mesa's software
  Vulkan driver, since the runners have no graphics card. The macOS runners
  have no graphics driver the tests can use, so those drawing checks are
  skipped there;
- starts the studio in a self-test mode that builds and paints every page;
- checks that the command-line documentation matches the commands the program
  really has;
- validates the sample projects, the documentation links, the credits and
  licence notices, the translation catalogues and the layout of the release
  packages.

### What is not tested yet

- **Real projects at scale.** Large maps, big packages and long editing
  sessions have not been measured.
- **Fresh installs.** The Windows installer and portable zip, the macOS disk
  image and the Linux AppImage have not been tried on clean machines.
- **Hands-on use on macOS and Linux.** Automated tests run there, but the
  builds have not yet been tested by hand.
- **Assistive technology.** Screen reader support has not been checked with
  real screen readers and their users.
- **Translations.** Apart from English, none of the 47 interface languages
  has a finished, reviewed translation.
- **The games themselves.** Tests check the files SlopStudio writes, but few of
  those files have been loaded in every game and source port they target.
- **idTech4 games.** Doom 3, Quake 4, Prey and The Dark Mod support (maps,
  entity definitions, map scripts, materials, builds with `dmap` and launching)
  is tested only with small files the tests write and with stand-in programs.
  No map has been opened from, built by or played in those games yet.
- **Hard failures.** Safe package saving has not been verified after a power
  loss or on network drives.
- **Graphics drivers.** The OpenGL and Vulkan renderers have been tried on a
  few Windows drivers (NVIDIA and Intel) and with Mesa's software Vulkan
  driver in CI; other graphics cards, macOS and Linux desktop drivers have not
  been tried.

### Keep your work safe

SlopStudio is built to avoid destroying your files. These protections help,
but they do not replace your own backups. On macOS, press Cmd where this page
says Ctrl.

- **Maps.** **Save Map** (<kbd>Ctrl</kbd>+<kbd>S</kbd> while Levels has focus)
  writes back to the map's file only after checking that nothing else changed
  it since you opened it, and first copies the previous version into a
  `.slopstudio/map-backups` folder beside the map. If the file changed outside
  SlopStudio, use **Save Map As…** instead. A map opened from inside a package
  always goes through Save As, and the package itself is not changed. While
  you edit, a recovery checkpoint is kept every minute; **File** >
  **Recover Maps…** restores one as unsaved work.
- **Packages.** Adding, replacing, renaming and deleting files only stages
  changes. Nothing is written until you choose **Save Package As…** and a
  destination. Writing over an existing file asks **Replace Existing Package?**
  first; the new archive is written and verified beside it, and the original
  is kept with `.bak` added to its name. Checkpoints are kept every 30 seconds
  by default, and **File** > **Recover Packages…** restores them.
- **Game installations.** Detecting games only reads. Installation profiles
  are read-only by default, and removing a profile never touches game files.
  SlopStudio writes into a game installation only when you allow it: to test a
  build it copies the compiled map into the game's `maps` folder after you
  choose **Allow Test Maps** for that installation (clear **Allow test maps**
  on the Workspace page to take that back), and **Deploy Prepared Build**
  writes a reviewed package into the game folder only after you confirm it,
  keeping a backup of any package it replaces.
- **Releases.** Publishing writes only into the release's output folder and
  the project's changelog and `.slopstudio/releases` record, never into the
  game. Publishing the same version again is refused unless you choose to
  replace it, and replaced files are kept with `.bak` added to their names.
  Indexing a game's assets only reads its packages.
- **Everything else.** Commands that write files report the exact output path
  in the **Activity** panel, and many command-line commands that write files
  offer `--dry-run` to show what would happen first.

> [!TIP]
> Keep your projects under version control, or make a dated copy before you
> try a workflow for the first time.

### Known limitations

These are the gaps you are most likely to meet. The
[support matrix](SUPPORT_MATRIX.md) lists every format and workflow with its
exact limits.

| Area | Main limitations |
| --- | --- |
| Everywhere | 3D views and material previews need OpenGL 3.3 or Vulkan 1.0; without either they stay empty and say why. Performance on large maps and packages has not been measured. |
| Level editing | The 3D view shows textures, but not Quake III shader effects such as blending, animation and deformation, nor Doom sector lighting and skies. Doom maps need an external node builder after geometry edits. idTech4 maps have no Doom 3 lighting mode and no handles for curves or light volumes; TrenchBroom layers are not offered for them. |
| Editor profiles | Profiles reproduce keys, mouse gestures, camera and layout, not every behaviour of the original editors, and they do not add other engines' formats. |
| Models | Formats from Doom source ports to the Doom 3 family are read, but only tested against files the tests build, not real game files. Skeletal models are posed into frames; joints and weights cannot be edited yet. MD5, IQM and ASE exports have not been loaded in the original games. |
| Textures | Sprites, WAD3 textures and wall definitions have not been loaded in the games. A canvas holds at most 4,194,304 pixels (2048 × 2048) and 32 layers or frames. |
| Audio | Linux builds cannot play or record audio. |
| Packages | Renaming or deleting files does not update references to them in scripts, shaders or metadata. |
| Releases | A release finds what maps, models and shader scripts name, and what QuakeC, Quake III menus and configs, and DECORATE, ZScript, SNDINFO and MAPINFO name in full. Files that compiled game code loads, or whose names a script builds while the game runs, must be added with include patterns. Telling the game's files from yours needs the game indexed first. Not yet tried with real game installations. |
| Code | Language-server support is an early client that some servers will not work with. |
| Materials and shaders | The preview is an approximation on a single shape, without map lightmaps or Doom 3 fragment programs beyond the light interaction; videos show a placeholder. Return to Castle Wolfenstein, Enemy Territory and Jedi Knight shader keywords are read with a warning, but only Enemy Territory's implicit images are drawn. Not yet tried on real game packages. |
| Visual effects | Real-time 3D GPU playback, stage timeline, node graph and script editing cover Doom 3 `.fx`/`.prt`, Quake 4 BSE, Raven/CoD `.efx` and idTech 3 `.particle` formats with automated tests on generated fixtures; not yet proven on full retail game packages, and custom engine shader programs or audio audition inside FX playback are approximated. |
| Build and launch | SlopStudio does not include the compiler programs; you point it at your own. Its own SlopMap2 and SlopMap3 compilers have not yet been tested end to end inside SlopStudio. idTech4 maps are built by the game's own `dmap`, which some source ports leave out; the game opens its window while it compiles. Doom 3 BFG Edition's `.resources` files are not read. |
| First-run setup | A checklist that opens the right settings; role presets, guided project creation and a toolchain check are not part of it yet. |
| AI | Agentic workflows are not built. Cloud connectors need your own API keys. |
| Languages and accessibility | No finished translations. Not yet tested with real screen readers. |

<details>
<summary>More limitations by area</summary>

- **Level editing:** prefabs work only within the same Quake-family game and
  map format, and there are no Doom prefabs. Maps are limited to 512 MiB, and
  UDMF map text to 64 MiB. Exporting a Doom map's assets as a subset package is
  disabled.
- **Models:** collision boxes are not stored in the native model formats.
  Quake III player packages support non-team models only, without custom
  sounds or levels of detail.
- **Textures:** sprites are exported with single frames, not frame groups;
  wall definitions hold one patch each. DDS export is uncompressed; DDS cube
  maps, volumes and arrays are not supported.
- **Audio:** session meters do not show live LUFS or true-peak readings. Tempo
  ramps, musical anchoring and automation recording are not built. Recording
  has not been tested across a range of audio hardware.
- **Packages:** opening a package is limited to 250,000 entries.
- **Code:** workspace-wide diagnostics and edits started by a language server
  are not supported.
- **Setup:** the CLI Integration step only describes the command line, and
  there is no guided keyboard-only walkthrough yet.

</details>

### Platform notes

- **Builds are not signed.** Windows SmartScreen may show **Windows protected
  your PC**, and macOS Gatekeeper blocks the first launch.
  [Install SlopStudio](manual/install.md) shows how to open them safely.
- **macOS:** builds run on Macs with Apple silicon and macOS 13 or later. There
  is no Intel build.
- **Linux:** AppImage builds do not include in-studio audio playback or
  recording. They need FUSE 2 and glibc 2.35 or newer.
- **Windows:** builds run on 64-bit Windows 10 and 11.

### Report a problem

1. Check [Troubleshooting](manual/troubleshooting.md) for a known fix.
2. Open a [GitHub issue](https://github.com/themuffinator/SlopStudio/issues)
   with the **Bug report** template. Say what you did, what you expected and
   what happened, and include your SlopStudio version (**Help** >
   **About SlopStudio**) and operating system.
3. Attach diagnostics:
   - In the studio, **Tools** > **Copy Diagnostic Bundle**
     (<kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>D</kbd> on Windows and Linux) copies
     a summary to the clipboard: version, platform, the 3D renderer, the open
     project and package, the compilers found, the number of crash reports, and
     the latest lines of the session log. Paste it into the issue. It contains folder
     paths, so remove any you do not want to share.
   - From the command line, the command below writes
     `slopstudio-diagnostics.json` into the folder you name. It leaves out
     secrets, API keys, environment values, home-folder contents and project
     files.

     ```sh
     slopstudio --cli diagnostics bundle --output ./diagnostics
     ```

   - After a crash, **Help** > **Crash Reports…** shows the reports kept on
     your computer, and **Copy Report** copies one.
     `slopstudio --cli diagnostics crashes` lists them with their paths.

### Learn more

- [Roadmap](ROADMAP.md): milestones and what comes next.
- [Support matrix](SUPPORT_MATRIX.md): every format and workflow, with its
  exact limits.

## Install SlopStudio

SlopStudio runs on Windows, macOS and Linux. This page shows you how to
download a release, check it, install it, run its command line, and remove it
again.

> [!IMPORTANT]
> No release has been published yet, and no nightly build has completed, so
> for now [build SlopStudio from source](manual/building-from-source.md). When builds
> appear, every one will be pre-alpha and unsigned. Download SlopStudio only
> from the project's
> [Releases page](https://github.com/themuffinator/SlopStudio/releases), and
> check each file against `SHA256SUMS.txt` before you run it.

### Download a release

Releases live on the
[SlopStudio Releases page](https://github.com/themuffinator/SlopStudio/releases).
Every release lists its files, a `SHA256SUMS.txt` checksum file and release
notes. Pre-release versions are marked **Pre-release**. In the file names
below, `<version>` is the release's version number.

| System | Download | What it is |
| --- | --- | --- |
| Windows 10 or 11, x64 | `SlopStudio-<version>-windows-x64-setup.exe` | Installer |
| Windows 10 or 11, x64 | `SlopStudio-<version>-windows-x64-portable.zip` | Portable copy that runs from any folder |
| macOS 13 or later, Apple silicon | `SlopStudio-<version>-macos-arm64.dmg` | Disk image |
| Linux x86_64 | `SlopStudio-<version>-linux-x86_64.AppImage` | Single runnable file |
| Any | `SlopStudio-<version>-docs.zip` | Offline HTML documentation; every package also contains it |
| Any | `SlopStudio-<version>-source.tar.gz` | Full source code, including the compiler submodules |

SlopStudio's 3D views (the Levels camera, models, the modeller and material
previews) need a graphics driver with OpenGL 3.3 or Vulkan 1.0, which almost
every computer from the last decade has. Without one, everything else works and
the 3D views say why they are empty; see
[3D views stay empty](manual/troubleshooting.md#3d-views-stay-empty).

### Verify your download

Put `SHA256SUMS.txt` in the same folder as the files you downloaded, open a
terminal in that folder, and run the command for your system. Each file you
downloaded should report `OK`.

On Linux:

```sh
sha256sum -c SHA256SUMS.txt --ignore-missing
```

On macOS:

```sh
shasum -a 256 -c SHA256SUMS.txt --ignore-missing
```

On Windows, in PowerShell, print the file's hash and compare it with that
file's line in `SHA256SUMS.txt`. Letter case does not matter.

```powershell
Get-FileHash .\SlopStudio-<version>-windows-x64-setup.exe -Algorithm SHA256
```

### Install on Windows

#### Use the installer

1. Run `SlopStudio-<version>-windows-x64-setup.exe`.
2. If Windows SmartScreen says **Windows protected your PC**, select
   **More info**, then **Run anyway**. SmartScreen warns because the installer
   is not signed yet.
3. Choose who to install for. By default SlopStudio installs for your account
   only and needs no administrator rights; you can also install it for all
   users.
4. Choose whether to add a desktop shortcut, then finish the installer.
5. Start **SlopStudio** from the Start menu. The Start menu also has
   **SlopStudio Documentation**, which opens this manual offline.

#### Use the portable zip

1. Extract `SlopStudio-<version>-windows-x64-portable.zip` to any folder you
   can write to.
2. Run `bin\slopstudio.exe` inside that folder.
3. If SmartScreen appears, select **More info**, then **Run anyway**.

A portable copy keeps your preferences in the same place as an installed one.
To keep them beside the program instead, see
[Use a settings file of your own](manual/install.md#use-a-settings-file-of-your-own).

### Install on macOS

You need a Mac with Apple silicon and macOS 13 or later.

1. Open `SlopStudio-<version>-macos-arm64.dmg`.
2. Drag **SlopStudio** into **Applications**.
3. Open SlopStudio from **Applications**. Because the app is not signed or
   notarised yet, macOS blocks this first launch.
4. Open **System Settings** > **Privacy & Security**, find the message about
   SlopStudio, and choose **Open Anyway**. Confirm, and enter your password if
   asked. From then on SlopStudio opens normally.

On macOS 13 and 14 you can instead Control-click SlopStudio in
**Applications**, choose **Open**, then confirm with **Open**.

If you prefer the Terminal, remove the quarantine flag instead. Only do this
for a copy you downloaded from the Releases page and verified.

```sh
xattr -dr com.apple.quarantine /Applications/SlopStudio.app
```

### Install on Linux

The AppImage runs on x86_64 Linux with glibc 2.35 or newer, such as Ubuntu
22.04 or later; it is built on Ubuntu 22.04.

1. Make the file executable:

   ```sh
   chmod +x SlopStudio-<version>-linux-x86_64.AppImage
   ```

2. Run it:

   ```sh
   ./SlopStudio-<version>-linux-x86_64.AppImage
   ```

If it stops with a message about FUSE, install FUSE 2: the package is
`libfuse2` on Ubuntu 22.04 and `libfuse2t64` on Ubuntu 24.04 and later. You can
also run the AppImage without FUSE:

```sh
./SlopStudio-<version>-linux-x86_64.AppImage --appimage-extract-and-run
```

> [!NOTE]
> Linux builds do not include in-studio audio playback or recording yet. You
> can still open, edit and export sounds.

### Run the command line

The same program is also the command-line tool: add `--cli` to run a command
instead of opening the window.

| System | Command |
| --- | --- |
| Windows | `slopstudio.exe --cli --help`, run from the `bin` folder where you installed or extracted SlopStudio |
| macOS | `/Applications/SlopStudio.app/Contents/MacOS/slopstudio --cli --help` |
| Linux | `./SlopStudio-<version>-linux-x86_64.AppImage --cli --help` |

In PowerShell, start the command with `.\` when you run it from the `bin`
folder:

```powershell
.\slopstudio.exe --cli --help
```

This manual writes commands as `slopstudio --cli <family> <command>`; replace
`slopstudio` with the command for your system. [Command line](manual/cli.md) explains
the commands, JSON output and exit codes.

### Try a nightly build

Nightly builds come from the **release-nightly** workflow on GitHub Actions.
They have the newest changes and even less testing than releases. No nightly
run has completed yet, so there is nothing to download until one does.

1. Open the
   [release-nightly workflow](https://github.com/themuffinator/SlopStudio/actions/workflows/release-nightly.yml)
   and select a successful run.
2. Download the artifact for your system from the run's **Artifacts** list.
   You need to be signed in to a GitHub account to download artifacts.

To build SlopStudio yourself, see [Building from source](manual/building-from-source.md).

### Where SlopStudio keeps your settings

SlopStudio stores its preferences with Qt's settings system, under the
organisation name `DarkMatterProductions` and the application name
`SlopStudio`. Session logs, crash reports and recovery copies live in your
per-user application data folders.

| What | Windows | macOS | Linux |
| --- | --- | --- | --- |
| Preferences | Registry key `HKEY_CURRENT_USER\Software\DarkMatterProductions\SlopStudio` | A `.plist` file in `~/Library/Preferences` | `~/.config/DarkMatterProductions/SlopStudio.conf` |
| Session logs and crash reports | `%APPDATA%\DarkMatterProductions\SlopStudio\logs` | `~/Library/Application Support/DarkMatterProductions/SlopStudio/logs` | `~/.local/share/DarkMatterProductions/SlopStudio/logs` |
| Recovery copies of unsaved work | `%LOCALAPPDATA%\DarkMatterProductions\SlopStudio` | `~/Library/Application Support/DarkMatterProductions/SlopStudio` | `~/.local/share/DarkMatterProductions/SlopStudio` |

Each day's session log is a separate `slopstudio-<date>.log` file. To print
exactly where your preferences are stored, run:

```sh
slopstudio --cli --settings-report
```

#### Use a settings file of your own

Start SlopStudio with `--settings-file <path>` to keep preferences in an INI
file instead, for example for a portable copy or a separate test profile.
Recovery copies and crash reports then go in the same folder as that file;
session logs still go to the logs folder above. Use a full path, and pass the
same option every time you start SlopStudio.

```powershell
.\bin\slopstudio.exe --settings-file "D:\SlopStudio\settings.ini"
```

The option works for the command line too, so scripts can run without touching
your own preferences.

### Uninstall

- **Windows installer:** open **Settings** > **Apps** > **Installed apps**,
  find **SlopStudio**, and choose **Uninstall**. On Windows 10 the list is
  under **Settings** > **Apps** > **Apps & features**.
- **Windows portable zip:** delete the folder you extracted.
- **macOS:** quit SlopStudio and move it from **Applications** to the Bin.
- **Linux:** delete the AppImage file.

For a clean slate, also delete the preferences, logs and recovery folders
listed in [Where SlopStudio keeps your settings](manual/install.md#where-slopstudio-keeps-your-settings).
Recovery copies can hold unsaved work, so check **File** > **Recover Maps…**
and **File** > **Recover Packages…** first.

## First-run setup

The first-run setup is an eight-step checklist that tailors SlopStudio to you:
language and accessibility, your editor profile, projects, game installations,
compilers, AI and the command line. Every step is optional, and you can change
every choice later.

> [!NOTE]
> **Status: Partial.** The checklist tracks your progress and opens the right
> settings for each step. Some planned parts of the flow are not built yet:
> role presets, guided project creation, a toolchain check inside setup, and
> command-line path setup.

On macOS, press Cmd wherever this page says Ctrl.

### Open the checklist

SlopStudio does not open the setup by itself: it starts on the **Workspace**
page with its defaults. To begin:

1. Open **Settings**: select it at the foot of the left rail, or press
   <kbd>Ctrl</kbd>+<kbd>0</kbd>.
2. Select **Getting Started**, the first category.

The panel shows the setup status (**Not Started**, **In Progress**,
**Skipped For Now** or **Complete**), the current step, a progress bar, and the
eight steps, each marked done, current or pending. Below the steps it lists
reminders such as "No game installation profile has been added yet."

### Work through the steps

1. Select **Start**. The first step, **Welcome and Access**, becomes the current
   step.
2. Select the step's settings button. Its label says where it goes, for
   example **Open Accessibility Settings**.
3. Make your choices. Settings apply immediately and are saved automatically.
4. Go back to **Settings** > **Getting Started** and select **Next**.
5. Repeat for each step. **Next** on the last step marks setup complete, and
   **Finish** does so at any point after you start.

| Step | What you choose | Settings button |
| --- | --- | --- |
| Welcome and Access | Language, region formats, theme, text size, colour vision, focus outline, motion, alerts and speech | **Open Accessibility Settings** |
| Workspace and Editor Profile | The editor profile the Levels page follows, and the 3D renderer | **Choose Editor Profile** |
| Projects and Packages | A project folder and its manifest, or nothing for now | **Open Workspace** |
| Game Installations | Your games, detected from Steam and GOG or added by hand | **Open Workspace** |
| Toolchains | Where your compiler programs are | **Open Build Toolchains** |
| AI and Automation | Whether to stay in AI-free mode | **Open AI Settings** |
| CLI Integration | Nothing to set; the command line is part of the same program | None |
| Review and Finish | Check the reminders, then finish | None |

### Language, appearance and accessibility

Language and appearance are on **Settings** > **Appearance and Language**:

- **Language**: the default, **System language**, follows your operating
  system whenever SlopStudio has that language. Choosing another offers
  **Restart Now**, and the new language appears after the restart. 47 languages
  are listed, but none is fully translated yet, so most of the interface stays
  in English.
- **Region formats**: how numbers, dates and sizes are written, chosen apart
  from the language, with a live sample.
- **Theme**: **System**, **Dark** (the default), **Light**,
  **High Contrast Dark** or **High Contrast Light**.
- **Text scale** from 100% to 200%, **Density**, **Typeface**, and
  **Wider letter and word spacing**.
- **Navigation**: how the left rail uses its width.

**Open Accessibility Settings** opens **Settings** > **Accessibility**:

- **Vision**: **Colour vision** for status colours (standard, red-green safe,
  blue-yellow safe or monochrome), **Reduce colour saturation**,
  **Thick focus outline** and **Thick text cursor**.
- **Motion and Timing**: **Reduce motion**,
  **Stop the text cursor blinking**, and how long status messages stay.
- **Alerts and Screen Readers**: announcements to your screen reader, a
  taskbar flash, and sound cues when long tasks finish.
- **Text to Speech**: **Read status changes aloud** with your computer's own
  voices, chosen events, voice, rate, pitch and volume. **Say Test Phrase**
  checks that it works.

See [Accessibility and languages](manual/accessibility.md) for every option.

### Editor profile

**Choose Editor Profile** opens **Settings** > **Appearance and Language** at
**Editor profile**. Pick the editor whose keys, mouse and camera you already
know: the 24 profiles include TrenchBroom, NetRadiant Custom, GtkRadiant 1.4,
1.5 and 1.6, QeRadiant, Q3Radiant, DoomEdit, BSP, QuArK, Hammer and Ultimate Doom Builder.
The Levels **Controls** menu also offers **Browse Editor Profiles…**, with search
and previews of each profile’s defaults and differences.
**SlopStudio Default** is selected to
start with. **Customize Gestures…** adjusts the chosen profile. See
[Editor profiles](manual/editor-profiles.md) for the supported controls and remaining
differences; choosing a profile does not add its original editor's file formats.

The same page has **3D Rendering**. Its **Renderer** decides what draws the
Levels camera, models, the modeller and material previews:

- **Automatic** (the default) uses Vulkan where it works and OpenGL otherwise.
  On macOS it tries OpenGL first.
- **OpenGL** or **Vulkan** uses only that one.

**Status** shows what each renderer found on your computer and which one is in
use. **Check Renderers** starts both again and draws a test image on each; use
it after updating a graphics driver. See
[3D views stay empty](manual/troubleshooting.md#3d-views-stay-empty) if neither works.

### Projects and game installations

**Open Workspace** opens the **Workspace** page.

- **Open Project** (<kbd>Ctrl</kbd>+<kbd>O</kbd>) chooses a project folder.
  **Initialize Manifest** writes the project's `.slopstudio/project.json`. See
  [Projects and game installations](manual/projects.md).
- **Detect Installs** looks for games in your Steam and GOG libraries. Found
  games appear under **Game Installations**; select one and choose
  **Import Detected** to keep it.
- **Add** creates a profile from a game folder you choose. **Use** makes the
  selected profile the default, and **Remove** forgets a profile without
  touching its files.

Detection only reads, and every new profile is read-only: SlopStudio copies a
test map into a game only after you allow it. See
[Build and launch](manual/build-and-launch.md).

### Compilers

**Open Build Toolchains** opens the **Build** page. Its **Toolchain** tab lists
each compiler tool (SlopMap2 for Quake and Quake II, SlopMap3 for Quake III,
ZDBSP and ZokumBSP for Doom), whether it was found, and where its path comes
from. Doom 3, Quake 4, Prey and The Dark Mod maps are built by the game itself,
so for them the installation you add is the compiler. SlopStudio also looks on your `PATH`. SlopMap2 and SlopMap3 are
SlopStudio's own compilers; stock ericw-tools and q3map2 programs can still be
used, but you choose them with **Locate…**.

1. Select a tool whose status is **Not found**.
2. Choose **Locate…** and pick its program.
3. After you install a tool somewhere else, choose **Rescan**.

The compiler item in the status bar shows how many tools were found and opens
this tab. See [Build and launch](manual/build-and-launch.md).

### AI and automation

**Open AI Settings** opens **Settings** > **AI and Automation**. **AI-free mode**
is on by default: no AI feature runs and nothing is sent anywhere. To use the
Assistant or AI-assisted generation, clear **AI-free mode**, choose a connector
and model under **Text Model**, and select **Allow cloud AI connectors** if the
model is not on your computer or you use Claude Code, Codex or Custom Command.
See [AI assistant](manual/ai.md).

### Command line and finishing

**CLI Integration** has no settings: the command line is the same program with
`--cli` added, as [Run the command line](manual/install.md#run-the-command-line)
shows. **Review and Finish** is the moment to read the reminders under the
steps, then select **Finish**.

### Skip now, finish later

- **Skip** sets setup to **Skipped For Now**. Nothing else changes.
- **Resume** continues from the step you left.
- **Finish** marks setup complete. After that, **Review** reopens the last
  step.
- **Reset** clears setup progress only. Your settings stay as they are.

### Change your choices later

Everything setup touches is an ordinary setting:

- **Settings** (<kbd>Ctrl</kbd>+<kbd>0</kbd>) has **Getting Started**,
  **Appearance and Language**, **Accessibility**, **AI and Automation** and
  **Extensions**. Type in **Search settings** to find a setting, and press
  <kbd>Enter</kbd> to move to the first match.
- **Tools** > **Preferences** (<kbd>Ctrl</kbd>+<kbd>,</kbd>) opens
  **Appearance and Language**, and **Tools** > **Accessibility Settings** opens
  **Accessibility**.
- The Command Palette (<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>P</kbd>) runs
  commands such as **Larger Text**, **Toggle High Contrast** and
  **Detect Game Installations** from any page.

### Set up from the command line

The command line reads and changes the same settings, which helps when you
prepare several computers or a test profile. Setup progress and preferences
use options rather than command families:

```sh
slopstudio --cli --setup-report
slopstudio --cli --setup-step game-installations
slopstudio --cli --set-theme high-contrast-dark
slopstudio --cli --set-text-scale 150
slopstudio --cli editor select trenchbroom
slopstudio --cli render set vulkan
slopstudio --cli install detect --json
slopstudio --cli project init ./mymod
slopstudio --cli compiler set-path slopmap2-bsp --executable /opt/slopmap2/slopmap2-bsp
```

Setup progress also accepts `--setup-start`, `--setup-next`, `--setup-skip`,
`--setup-complete` and `--setup-reset`. The step IDs are `welcome-access`,
`workspace-profile`, `projects-packages`, `game-installations`, `toolchains`,
`ai-automation`, `cli-integration` and `review-finish`. Run
`slopstudio --cli --help` for every `--set-` option, and add
`--settings-file <path>` to change a separate settings file instead of your
own. See [Command line](manual/cli.md).

### Learn more

- [Initial setup flow](INITIAL_SETUP.md): the full design for setup,
  including the parts not built yet.
- [Accessibility and localisation](ACCESSIBILITY_LOCALIZATION.md): the
  accessibility and language design in depth.

## A tour of the studio

This page shows you around the SlopStudio window: the bar along the top, the
pages on the left rail, the side panels, the status bar, and the keys that move
you between them.

On macOS, press Cmd wherever this page says Ctrl, and Option wherever it says
Alt.

> [!TIP]
> If you cannot find something, press <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>P</kbd>
> and type what you want to do. Every command is in that list.

### While the studio starts

A start-up screen appears as soon as SlopStudio is launched, before the window
exists, so you are never left wondering whether it is coming. It shows the
SlopStudio mark, the version and its pre-alpha status, and a line that names
what the studio is doing right now (**Building the Levels page**, **Applying
your preferences**, **Restoring your session**) with a progress track that
fills as the stages go by. It uses your theme, text size and language, keeps
still under **Reduce motion**, and fades away once the window has painted and
your last session is back.

Start SlopStudio with `--no-splash` to skip it, for example from a script.

### The studio bar

One row of controls runs along the top of the window. From left to right:

- The menus: **File**, **Edit**, **View**, **Project**, **Build**, **Tools**
  and **Help**. On macOS they sit in the menu bar at the top of the screen
  instead.
- **Go Back** and **Go Forward**, the arrow buttons: they return you to the
  page and place you were at before, like a web browser. Press
  <kbd>Alt</kbd>+<kbd>Left</kbd> and <kbd>Alt</kbd>+<kbd>Right</kbd>, or use
  the back and forward buttons on your mouse.
- **Open Project Folder…**, **Open Package…** and **Open Map…**, as icon
  buttons. Hold the pointer over any button to see its name and shortcut.
- **Search commands**, in the centre of the window. It opens the Command
  Palette.
- **Run Build Pipeline** (<kbd>F7</kbd>) and **Launch Game**
  (<kbd>Ctrl</kbd>+<kbd>G</kbd>), the two commands that start real work, close
  the row.

The window title names the current page and the open project, so the taskbar
shows where you are.

Choose **Help** > **Documentation** to open the bundled HTML user manual in
your browser. It works offline in release packages. If no bundled manual is
available, as in development builds, the command opens the
[online manual](https://github.com/themuffinator/SlopStudio/blob/main/docs/manual/index.md).
You can also find **Documentation** in the Command Palette.

### Find commands and files

| To | Press | Then |
| --- | --- | --- |
| Run any command | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>P</kbd> or <kbd>Ctrl</kbd>+<kbd>K</kbd> | Type part of its name or category, or words from its description, and press <kbd>Enter</kbd> |
| Open a file | <kbd>Ctrl</kbd>+<kbd>P</kbd> (**File** > **Go to File…**) | Type part of a file or folder name, and press <kbd>Enter</kbd> to open it on the right page |
| Search the current page | <kbd>Ctrl</kbd>+<kbd>F</kbd> (**Edit** > **Find**) | Type in the page's filter or search field; on the **Code** page, the editor's find bar opens |
| Search the whole project | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>F</kbd> (**Edit** > **Find In Project Files…**) | Search, and optionally replace, in every text file of the open project |

The Command Palette and Go to File match loosely, so you can skip letters:
`opk` finds **Open Package**, and `bwall` finds `brick_wall.tga`. A command's
description matches by whole words, such as `texture lock`. A command named
exactly what you type comes first, so `models` opens the **Models** page
before the **Models** filter on **View** > **Filters**. Commands that
cannot run right now stay in the list, dimmed. Go to File lists recent files,
your project's files and the entries of the open package; **File** >
**Open Recent** also lists recent files. In the code editor's find bar,
<kbd>F3</kbd> and <kbd>Shift</kbd>+<kbd>F3</kbd> step through the matches, and
**Edit** > **Replace…** adds a replace row (<kbd>Ctrl</kbd>+<kbd>H</kbd> on
Windows and Linux).

You can also drop a map, package, project folder, shader script or text file
onto the window to open it where it belongs. Editable model sources open in
their editors: a `.mesh.json` in the Mesh Editor, a `.model.json` in
**Design Prop** and an `.assembly.json` in **Assemble**; **Open Recent** lists
them under **Models**.

### The left rail

The rail on the left switches between the studio's ten pages.

- It rests as icons. Its labels open while the pointer rests on it or keyboard
  focus is in it, and fold away when you leave.
- The pin at its foot, **Keep navigation open**, keeps the labels showing. In a
  narrow window a pinned rail still folds, to give the page room.
- The current page's icon takes the accent colour, with a short bar beside it.
- **Settings** sits at the foot of the rail, apart from the work pages.

To change how the rail behaves, open **Settings** > **Appearance and Language**
and choose **Navigation**: **Collapse to icons automatically** (the default),
**Always show labels** or **Icons only**.

### The pages

| Page | What it's for | Learn more |
| --- | --- | --- |
| **Workspace** (<kbd>Ctrl</kbd>+<kbd>1</kbd>) | Project readiness, health problems, search, recent projects, game installations, recent activity and local AI proposals, plus live tiles that say what each work page holds | [Projects](manual/projects.md) |
| **Levels** (<kbd>Ctrl</kbd>+<kbd>2</kbd>) | Open, edit and save Doom and Quake-family maps | [Level editing](manual/levels.md) |
| **Models** (<kbd>Ctrl</kbd>+<kbd>3</kbd>) | MDL, MD2 and MD3 models: previews, mesh editing, props and assemblies | [Models](manual/models.md) |
| **Textures** (<kbd>Ctrl</kbd>+<kbd>4</kbd>) | Textures, sprites and palettes, and the Texture Editor | [Textures](manual/textures.md) |
| **Audio** (<kbd>Ctrl</kbd>+<kbd>5</kbd>) | Sounds with waveform previews, and the Audio Editor | [Audio](manual/audio.md) |
| **Packages** (<kbd>Ctrl</kbd>+<kbd>6</kbd>) | Browse, extract, stage and rebuild PAK, WAD, ZIP and PK3 packages | [Packages](manual/packages.md) |
| **Code** (<kbd>Ctrl</kbd>+<kbd>7</kbd>) | Scripts, configs, shader scripts and QuakeC, with highlighting and project-wide search | [Code and scripts](manual/code.md) |
| **Materials** (<kbd>Ctrl</kbd>+<kbd>8</kbd>) | Textures, Quake III shaders and Doom 3 materials with a live, animated preview, edited as text or as nodes | [Materials and shaders](manual/materials.md) |
| **Effects** (<kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>E</kbd>) | Doom 3 FX/PRT, Quake 4 BSE and idTech 3 EFX visual effects with real-time 3D playback, a stage timeline and a node graph | [Visual effects](manual/effects.md) |
| **Build** (<kbd>Ctrl</kbd>+<kbd>9</kbd>) | Compile pipelines, problems, artifacts, compiler tools and game launching | [Build and launch](manual/build-and-launch.md) |
| **Settings** (<kbd>Ctrl</kbd>+<kbd>0</kbd>) | First-run setup, appearance, language, accessibility, AI and extensions | [First-run setup](manual/first-run.md) |

Each page's header names the page, sums up what it shows (for example the open
map's file name with its entity and brush counts) and holds the page's main
actions. A page with nothing open says what it needs and offers buttons to get
started.

### Keep editors in the studio

**Models**, **Textures** and **Audio** keep their authoring tools in tabs inside
the main window. **Browser** returns to the package's assets. Mesh editing,
prop design, assemblies, texture editing, waveform editing and multitrack
sessions each keep their open document while you switch tabs or use the rail.
Opening the same editor again selects its existing tab.

Close an editor with its tab's close button or <kbd>Ctrl</kbd>+<kbd>W</kbd>
while the editor has focus. Unsaved changes still prompt for a decision, and
cancelling keeps the tab open. Document shortcuts, such as Save and Undo, apply
to the focused editor. The project, package staging, level placement and build
services remain shared across pages. File choosers, confirmations and focused
tool settings still open as dialogs.

### The panels

Three panels open beside the page, on the side across from the rail. They
start closed, so every page gets the full width.

- **Activity** (the Activity Center) lists every task with its progress, log
  and result: opening packages, saves, builds and setup. Select a task to see
  its summary right below the list, and expand **Task Details & Log** for the
  full log, warnings and raw task metadata; the task you select stays selected
  as new tasks are added. A task keeps the newest 20,000 lines of its log and
  says how many earlier lines it let go. **Cancel** stops a task that can be
  stopped (<kbd>Esc</kbd> also works while the panel has focus), and **Clear
  Finished** tidies the list. Open it with the **Activity** button in the status
  bar or **View** > **Activity Panel**.
- **Inspector** shows settings, setup progress and project diagnostics, with
  raw diagnostic sections tucked inside a collapsible **Raw Diagnostics**
  drawer. Open it with the **Inspector** button in the status bar or **View** >
  **Inspector Panel**.
- **Assistant** sends questions about your work to an AI model, with the
  context you choose. Until you opt in to AI, it explains what to turn on. Open
  it with the **Assistant** button in the status bar, **Tools** > **Assistant**,
  **View** > **Assistant Panel**, or the AI item in the status bar. See
  [AI assistant](manual/ai.md).

Drag a panel by its title bar to move it to the other side or the bottom, or
use its buttons to float or close it. Open panels return at their saved width
when space permits; long Activity rows shorten to fit. Choose **View** >
**Focus Workspace** (<kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>Space</kbd>) to fold
open sidebars, hide the active page header, and close open docks so the active
canvas takes the window; press it again to restore them. **View** > **Reset
Layout** restores the default proportions and closes the side panels.

### The status bar

The status bar reports what just happened on its left. On its right:

- The **Activity**, **Inspector** and **Assistant** buttons open and close those
  panels. While anything in the window is busy (a package being scanned, a
  compile, a preview being drawn) a turning ring appears beside the **Activity**
  button, the button's label counts the running tasks, and its tooltip names
  them. The ring fills instead of turning when the work knows how far along it
  is, and stands still under **Reduce motion**.
- Five items name the state of your work in words as well as colour: the
  project (**No project** until you open one), the package (**No package**),
  the game installation (**No game**), the compilers (**No compilers**, or how
  many were found, such as **Compilers 7/9**), and AI (**AI-free** or
  **AI on**).

Hold the pointer over an item for details, or select it to go where you can act
on it: the project and game items open the **Workspace** page, the package item
opens **Packages**, the compilers item opens the **Build** page's
**Toolchain** tab, and the AI item opens the **Assistant**.

### Move around with the keyboard

| Action | Keys |
| --- | --- |
| Command Palette | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>P</kbd> or <kbd>Ctrl</kbd>+<kbd>K</kbd> |
| Go to File | <kbd>Ctrl</kbd>+<kbd>P</kbd> |
| Find on the current page | <kbd>Ctrl</kbd>+<kbd>F</kbd> |
| Switch to a page | <kbd>Ctrl</kbd>+<kbd>1</kbd> to <kbd>Ctrl</kbd>+<kbd>9</kbd>, and <kbd>Ctrl</kbd>+<kbd>0</kbd> for Settings |
| Go back or forward | <kbd>Alt</kbd>+<kbd>Left</kbd>, <kbd>Alt</kbd>+<kbd>Right</kbd> |
| Preferences (**Appearance and Language**) | <kbd>Ctrl</kbd>+<kbd>,</kbd> |
| Focus Workspace (hide or restore sidebars and docks) | <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>Space</kbd> |
| Run Build Pipeline | <kbd>F7</kbd> |
| Build and Launch | <kbd>F5</kbd> (in the NetRadiant Custom and NetRadiant profiles, <kbd>F5</kbd> is Run Last Build) |
| Next or previous build problem | <kbd>F4</kbd>, <kbd>Shift</kbd>+<kbd>F4</kbd> |
| Read aloud, or stop reading | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>U</kbd> |
| About SlopStudio | <kbd>Shift</kbd>+<kbd>F1</kbd> |

Press <kbd>Tab</kbd> and <kbd>Shift</kbd>+<kbd>Tab</kbd> to move between
controls. Two places use Tab themselves. In the code editor Tab indents; on
Windows and Linux, <kbd>Ctrl</kbd>+<kbd>Tab</kbd> leaves the editor. In the
Levels views Tab selects the next object, and <kbd>Esc</kbd> cancels a drag,
then clears the selection, then leaves the view. Switching to another window
in the middle of a drag cancels the drag as well.

**Help** > **Keyboard Shortcuts** lists every command with its keys and the
page they work on. **Change Keys…** gives a command keys of your own, and
**Reset** puts the default back.

### Pick up where you left off

- **Reopen the last session at start** is on by default (**Settings** >
  **Appearance and Language** > **Startup and Recovery**). SlopStudio reopens
  the package, map and code files that were open, on the page you closed it on,
  and the status bar says what it reopened. The start-up screen stays over the
  window, saying **Restoring your session**, until that is done. Opening a file
  from the command line with `--open <path>` skips this.
- If SlopStudio closed unexpectedly, the next start shows
  **The studio closed unexpectedly last time.** in a bar above the page. The
  files that were open are not reopened by themselves, in case one of them
  caused the crash: choose **Reopen Last Session** to open them, or
  **View Report** to read the crash report. Crash reports stay on your computer
  and are listed in **Help** > **Crash Reports…**.
- Unsaved work is checkpointed in the background. **File** >
  **Recover Maps…**, **Recover Packages…**, **Recover Audio…** and
  **Recover Text Documents…** restore it.
- To save your open project, package, map and code tabs to come back to later,
  choose **Save Workspace As…** from the **Workspace** button in the Workspace
  header or **File** > **Save Workspace As…**; **Open Workspace…** restores
  them.

### Learn more

- [Visual showcase](showcase/index.html): twelve development screenshots
  spanning authoring, project tools, builds and accessibility.
- [UX design](UX_DESIGN.md): the principles behind the window's layout.
- [Portable workspaces](WORKSPACES.md): what a `.slopworkspace` file keeps.

## Workspaces, projects and game installations

A managed workspace is an isolated, auto-saved working area stored in user data where you can author
maps, textures, models, sounds, scripts and mods for a chosen game installation, create Git-like save
points, track third-party credits and licences, and package everything when ready to ship. You can
also open loose project folders directly, describe them with a project manifest, tell SlopStudio
where your games are installed, search and replace text across the project, and export portable
`.slopworkspace` files.

> [!NOTE]
> **Status: Available.** Managed workspaces (auto-saved progress, save points, asset incorporation,
> credits and licence tracking, and Level Editor asset filtering), project folders, manifests, game
> installation profiles, Steam and GOG detection, project search and replace, and `.slopworkspace`
> files work and have automated tests, but have not been proven in real projects. Detection only
> looks in common Steam and GOG folders, so games from other stores need a profile added by hand.

### The Workspace page

The Workspace page is the studio's start page. Choose **Workspace** on the left rail or press
<kbd>Ctrl</kbd>+<kbd>1</kbd>. On macOS, press <kbd>Cmd</kbd> wherever this page says <kbd>Ctrl</kbd>.

#### When no workspace is open

When no workspace is active (on first launch or after choosing **Close Workspace**), the Workspace
page shows a clean, simple chooser:

- **New Workspace** creates an isolated, auto-saved workspace in user data.
- **Open…** opens an existing `.slopworkspace` file or loose external project folder.
- **Game Installations** jumps straight to **Settings** > **Game Installations** to add or detect
  games, pick your source port of choice, and inspect discovered mods.
- **Your Workspaces** lists saved workspaces with their target game, source port, selected mods, and
  pending credit count; activate any row to open and resume it immediately.
- **Recent External Folders** stays tucked in a collapsed drawer (hidden when empty).

#### When a workspace is active

- The page header shows the active workspace's target game, source port, selected mods, and
  auto-save status on the left, with four focused controls on the right: a clickable **Workspace**
  switcher pill (1-click switching, **Settings…**, **Incorporate…**, **Game Installations…**, and
  **Close Workspace**), **Save Point** (with live uncommitted count), **Package…**, and **⋯**
  (overflow menu including **New Workspace…**, **Duplicate Workspace…**, **Reveal in File Manager**,
  **Close Workspace**, and portable `.slopworkspace` actions).
- Directly beneath the header sits a slim readiness banner pairing a circular readiness ring and
  status badge with a matching contextual quick action (such as **Review Credits**, **Index Assets**,
  **Create Save Point**, **Initialize Manifest**, or **Detect Installs**).
- One spacious **Workspace Hub** card keeps the landing surface calm with four tabs (see the table
  below): **Content**, **Save Points**, **Credits**, and **More** (progressive disclosure for
  **Overview**, **Problems**, **Search**, **Releases**, and **Links & Git**). Use the left
  navigation rail (<kbd>Ctrl</kbd>+<kbd>2</kbd> through <kbd>Ctrl</kbd>+<kbd>9</kbd>) to jump to
  **Levels**, **Models**, **Textures**, **Audio**, **Packages**, **Code**, **Materials**,
  **Effects**, or **Build**, and the bottom status bar's **Activity** button for task logs.
- From any page in SlopStudio, click the workspace chip in the bottom status bar to open the
  non-blocking **Workspace Quick Switcher** popover for one-click **Save Point**, **Incorporate…**,
  **Review Credits**, **Close Workspace**, and switching between workspaces.

| Tab | What it shows |
| --- | --- |
| **Content** | Clickable composition chart (`Maps`, `Textures`, `Models`, `Sounds`, `Scripts`, `Prefabs`) and filterable file list for the workspace's `content/` folder, supporting drag-and-drop incorporation, **Incorporate…** (files or folder), **Open**, **Review Credit** (for flagged files), and **Remove**. |
| **Save Points** | Git-like local snapshot history for the active workspace, showing a live **Uncommitted working changes** row when modified, inline **Save Point** creation (<kbd>Enter</kbd> to commit), **Inspect Changes**, **Restore…** (with an automatic safety save point first), and **Delete**. |
| **Credits** | Per-file licensing and attribution review ledger for incorporated assets, showing summary counts, **Needs Credits** / **All** / **Verified** / **Original** filters, progressive-disclosure inline attribution editor (appears when rows are selected), and **CREDITS.txt…** preview. |
| **More** | Progressive-disclosure hub switching between **Overview** (linked installation, auto-assigned game pack, source port, active mods, and collapsed **Workspace Details** / **Assistant Proposals** drawers), **Problems** (health checks with inline fixes), **Search** (project and package path search), **Releases** (see [Package and release](manual/releases.md)), and **Links & Git**. |

### Work in an isolated workspace

Managed workspaces store your work in an isolated folder inside SlopStudio's user data directory so
every map, texture, model, sound, shader, script and mod file stays ready for packaging without
cluttering your game installation.

#### Create, switch, close and resume a workspace

1. Choose **New Workspace** on the Workspace page (or **File** > **New Workspace…**).
2. Enter a name and choose a target **Game Installation** (or choose **Manage…** to open
   **Settings** > **Game Installations**). SlopStudio automatically assigns that installation's game
   pack and pulls every mod found inside the installation as a selectable mod.
3. Tick **Standalone workspace** if your project supplies all of its own assets and should not draw
   textures, models or sounds from the retail game installation.
4. Optionally pick an existing folder to import into `content/`, then choose **Create Workspace**.

SlopStudio automatically saves your active map, open Code tabs (including split panes), open
Model/Texture/Audio sources, active page, and workspace studio settings (editor profile, grid size,
texture locks, compiler profile, and Level asset filter). Use the Workspace switcher pill, the
bottom status-bar workspace chip, or **File** > **Close Workspace** to close, open, or switch
between workspaces at any time without losing your place.

#### Incorporate files and track credits and licences

1. On the Workspace page under **Content** (or directly from the **Incorporate** button in the
   Levels sidebar's **Textures**, **Models**, **Sounds** or **Prefabs** panels), choose **Incorporate
   Files…** or **Incorporate Folder…**.
2. Review where each file will be placed under `content/` (for example `textures/`, `sound/` or
   `models/`). SlopStudio scans nearby `LICENSE`, `COPYING`, `CREDITS` and `README` files for
   licence hints.
3. Unless you mark the files as **Original** or **Verified** straight away, incorporated assets are
   flagged **Needs Review** with a note reminding you to verify credits and licence terms before
   packaging.
4. Open the **Credits** tab to fill in **Author**, **Licence**, **Source URL** and **Notes** and
   mark entries **Verified** (or **Original**). SlopStudio keeps `CREDITS.txt` updated automatically.

When you plan or publish a release, any remaining **Needs Review** files are flagged as advisories,
and **Verified** third-party attributions are added to the generated Markdown release notes and
plain-text `README.txt`.

#### Create and restore save points

Every managed workspace includes local Git-like versioning stored under `.snapshots/`:

- Choose **Save Point** in the header (or **Save Points** > **Create Save Point…**) to record the
  current workspace files, attributions and open tabs with a message and optional tag (such as
  `v0.1`).
- Select a save point and choose **Inspect Changes…** to view added, modified and removed files.
- Choose **Restore…** to roll the workspace back to an earlier save point. SlopStudio automatically
  creates a safety save point of your current state first so nothing is lost.

#### Filter workspace and retail assets in Levels

In the **Levels** page, the **Textures**, **Models** and **Sounds** sidebar panels include a compact
**Asset Source** menu saved per workspace:

- **In This Map** (Textures): shows only textures already used in the open map.
- **Workspace Only**: shows only assets inside the active workspace's `content/`.
- **Workspace + Game**: shows both your workspace assets and retail assets from the linked game
  installation and mod packs, labelling each item's origin and noting assets that still need credit
  review.
- **Game Content Only**: lists retail installation assets only (unavailable when **Standalone
  workspace** is ticked).

### Open a project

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

### Describe the project with a manifest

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
| `release` | How the project is packaged and described when released; see [Release settings](manual/releases.md#release-settings). |
| `createdUtc`, `updatedUtc` | When the manifest was created and last saved. |

Keys SlopStudio does not know, for example from a newer version, are kept when it saves the manifest.

</details>

**File** > **Copy Project Manifest** (<kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>M</kbd>) copies the resolved
manifest, for example to attach to a bug report.

### Hingeworks map experiment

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
release](manual/releases.md) for the release controls.

### Panic Protocol campaign experiment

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

### Check project health

Choose **Project** > **Validate Project** to run the health checks. SlopStudio switches to the
Workspace page and lists anything that needs attention under **Problems**: a missing manifest or
source folder, a newer manifest version, a missing `.slopstudio/.gitignore` in a Git repository, no
linked game installation, or a game whose assets are not indexed or whose index is out of date.
Activate the row to apply its fix, such as initialising the manifest or indexing the game. Output
and temporary folders that do not exist yet are not problems: they are created when first needed.
Warnings alone do not block your work. `slopstudio --cli project validate` exits with code 4 only for blocking problems, and with code 3
when the folder has no manifest yet.

### Add your game installations

Game installations are managed cleanly under **Settings** > **Game Installations** (also reachable
via **Game Installations** on the Workspace page, **Manage…** in **New Workspace**, or clicking the
installation chip in the status bar):

- **Read-only by design:** SlopStudio reads base packages and installed mods from your game folder
  without placing game pack files, workspace folders, or authored content inside the installation.
- **Automatic game packs:** Every installation automatically receives its matching built-in game
  pack inside SlopStudio (for example Quake, Quake II, Quake III Arena, Doom, or Doom 3), with an
  optional override for custom installations.
- **Per-installation settings:** Choose each installation's preferred **Source port** executable
  (such as Yamagi Quake II, Ironwail, vkQuake, GZDoom, ioquake3, or dhewm3), launch profile, default
  extra launch arguments, compiler profile, palette, and default mod.
- **Discovered selectable mods:** SlopStudio automatically scans each installation for available
  mods (sibling mod folders such as `xatrix`, `rogue`, `hipnotic`, `missionpack`, `ad`, `fms/*`, or
  Doom PWADs/PK3s) and offers them as selectable mods whenever you create or edit a workspace.

#### Detect Steam and GOG games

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

#### Add an installation by hand

1. In **Game Installations**, choose **Add**.
2. Choose the game's root folder.
3. Choose the game from the list, for example **Quake [quake]** or **Doom-family [doom]**. Choose
   **Custom / Unknown [custom]** for anything else.
4. Enter a name, or keep the suggested one.
   The profile is saved as read-only.

#### Choose the installation to use

Select a profile and choose **Use** to make it the default; its row shows **in use**, and the Build
page launches it. Each row also shows **Ready**, or **Needs Review** when a check fails, such as a
missing root folder. **Remove** deletes the profile only, never game files. A project manifest can
also record an installation for the project, which the project health checks report.

#### Index the game's assets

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
profile. See [Package and release](manual/releases.md).

#### Allow test maps

Profiles are read-only to start with. Quake-family engines only load maps from a game folder's `maps`
folder, so launching a build from the Build page needs to copy the map there. The first time, the
Build page asks whether to **Allow Test Maps** for that installation; if you allow it, the profile
keeps that permission. The **Allow test maps** check box in **Game Installations** grants or
withdraws the same permission for the selected profile, and rows with permission show
**test maps allowed**. Only the built map and its lighting files are copied, or for Doom 3, Quake 4,
Prey and The Dark Mod the map with its `.script` and the `.proc`, `.cm` and `.aas` files `dmap`
wrote. Building those maps runs the game but writes nothing into its folder. See
[Build and launch](manual/build-and-launch.md).

### Search and replace across the project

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
and release output folders. See [Code and scripts](manual/code.md) for the editor itself.

### Save and restore a workspace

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

### Bring your work over from VibeStudio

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

### Command-line equivalents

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
| Create, list or inspect managed workspaces | `slopstudio --cli workspace new <name>`, `workspace list`, `workspace info <id>` |
| Incorporate or remove workspace files | `slopstudio --cli workspace incorporate <id> <paths...>`, `workspace remove-file <id> <paths...>` |
| Inspect or write workspace credits | `slopstudio --cli workspace credits <id> --write-credits` |
| Create, list, check or restore save points | `slopstudio --cli workspace save-point <id> --message <msg>`, `--list`, `--status`, `--restore <snap>` |
| Save or check a portable workspace file | `slopstudio --cli workspace create <file>`, `workspace inspect <file>` |

For example:

```sh
slopstudio --cli install detect --root "D:/SteamLibrary"
slopstudio --cli install add "C:/Games/Quake" --install-game quake --install-name "Quake" --dry-run
slopstudio --cli asset find ./mymod --find player --whole-word --include "*.qc;*.qh" --json
slopstudio --cli asset replace ./mymod --find old_shader --replace new_shader --include "scripts/*"
slopstudio --cli workspace create ./work.slopworkspace --project ./mymod --active-module levels
```

`asset replace` only previews unless you add `--write`. `install detect` never saves profiles. See
[Command line](manual/cli.md) for running these commands.

### Learn more

- [Package and release](manual/releases.md): package the project for players.
- [Game installations](GAME_INSTALLATIONS.md): profile data, detection sources, the asset index and
  safety rules.
- [Project search](PROJECT_SEARCH.md): matching rules, limits and partial-write reporting.
- [Managed and portable workspaces](WORKSPACES.md): managed workspace layout, save points,
  credits/licences, and the portable `.slopworkspace` format.
- [CLI strategy](CLI_STRATEGY.md): every `project`, `install` and `workspace` option.

## Level editing

The **Levels** page opens, edits, checks and saves maps for Doom-family games (Doom and Hexen maps in WADs, including
UDMF), Quake-family games (Quake, Quake II and Quake III `.map` files) and idTech4 games (Doom 3, Quake 4, Prey and
The Dark Mod `.map` files), then hands them to the **Build** page.

> [!NOTE]
> **Status: Partial.** Opening, editing, undo, validation and saving work for every format below and are covered by
> automated tests, but none of it has been proven on real production maps. UDMF maps get property and transform editing
> only, and some tools from established editors are still missing; the
> [coverage list](LEVEL_EDITOR.md#coverage-of-other-editors) says which.

The [TB/NRC command audit](plans/level-editor-commands.md) links discovered
commands to their upstream source and records reviewed equivalents and gaps.
Unreviewed entries have no parity status yet; command counts do not establish
production readiness.

### Open a map

1. Choose **Levels** on the left rail, or press <kbd>Ctrl</kbd>+<kbd>2</kbd>. On macOS, <kbd>Ctrl</kbd> is
   <kbd>Cmd</kbd> throughout this page.
2. Choose **Open Map** in the page header, or **File** > **Open Map…** (<kbd>Ctrl</kbd>+<kbd>M</kbd>).
3. Pick a `.map` or `.wad` file. A progress window shows each loading step; **Cancel** keeps the map you had open.
4. A WAD with several maps opens its first map. To open another, choose it in the map list beside the path on the
   document bar, or type a name such as `MAP07` or `E2M1` there.

SlopStudio works out the game from the file. If it guesses wrong, change the engine list on the document bar from
**Auto** to **idTech1**, **idTech2**, **idTech3** or **idTech4** and choose **Reload**. The empty page lists **Recent maps**, and
**File** > **Go to File…** (<kbd>Ctrl</kbd>+<kbd>P</kbd>) finds a map in your project or the open package. A map opened
from a package is a temporary copy, so its first save asks where to keep it.

To start a new map, choose **New Map** (<kbd>Ctrl</kbd>+<kbd>N</kbd> while the page has focus). Pick any built-in
idTech 1–4 **Game pack** (38 built-in game packs across Doom, Doom II, Heretic, Hexen, Strife, Doom 64, Chex Quest,
Doom UDMF, Quake, Hexen II, Half-Life, Quake II, Heretic II, SiN, Kingpin, Daikatana, Soldier of Fortune, Quake III
Arena, Return to Castle Wolfenstein, Wolfenstein: Enemy Territory, Jedi Outcast, Jedi Academy, Elite Force, Elite Force
II, Soldier of Fortune II, Medal of Honor: Allied Assault, Call of Duty (2003), American McGee's Alice, Heavy Metal:
F.A.K.K. 2, OpenArena, Xonotic, Tremulous / Unvanquished, Doom 3, Quake 4, Prey, The Dark Mod, Enemy Territory: Quake
Wars and Wolfenstein (2009)), tick any compatible **Mod packs**, then pick **Room with player start** or **Empty map**. Texture names refer to
your own assets. A Doom-family room left without names uses the chosen game pack's stock wall and flat names (such as
`STARTAN3`, `FLOOR4_8` and `CEIL3_5` for Doom/Doom II, or `FOREST01`, `F_009` and `F_082` for Hexen). Choosing
**Doom (UDMF)** creates a valid `TEXTMAP` / `ENDMAP` WAD directly.

### Game and mod packs

SlopStudio ships built-in **game packs** and stackable **mod packs** covering 38 major idTech 1–4 games and 60 major
mods and expansions (including Boom / MBF21, ID24 / Legacy of Rust, GZDoom, Deathkings, Final Doom, No Rest for the
Living, Sigil & Sigil II, Doom 64: The Lost Levels, Zandronum CTF, Brutal Doom, OTEX / Eviternity; Scourge of Armagon,
Dissolution of Eternity, Quake (2021) Re-release (KEX), Dimension of the Machine (MG1), Dimension of the Past, Arcane
Dimensions, Copper, Alkaline, Quoth, progs_dump, Threewave CTF, Team Fortress, Portal of Praevus, Counter-Strike 1.6,
Team Fortress Classic, Day of Defeat, Opposing Force, Blue Shift, Deathmatch Classic, Sven Co-op, The Reckoning, Ground
Zero, Quake II CTF, Quake II (2023) Re-release, Call of the Machine (MG2), Quake II 64, Muff Mode (Q2RE), Rocket Arena
2, Action Quake 2, Zaero, Wages of Sin; Team Arena, CPMA, DeFRaG, OSP, Threewave Q3 CTF, Quake Live, Urban Terror,
Rocket Arena 3, ETPro, ET: Legacy, RealRTCW, Movie Battles II; Resurrection of Evil, The Lost Mission, Classic Doom 3,
dhewm3 / RBDOOM-3-BFG Extensions, Quake 4: The Awakening (`q4xbase`) and Q4Max).

- **Automatic detection.** Opening a map inspects its format, header comment, UDMF namespace, DoomEd thing types, linedef
  specials, entity classnames, worldspawn/entity keys, `_tb_mod` folders, and project or game installation settings to
  select the best matching game pack and compatible mod packs.
- **Document bar badge.** The active pack badge beside the engine list on the document bar shows the resolved game and
  stacked mod packs (for example `Quake · AD` or `Quake II · Muff Mode`) and opens the **Game & Mod Packs** browser on
  click.
- **Map sidebar controls.** The **Game & Mod Pack** section at the top of the **Map** tab lets you switch between
  **Auto-detect** and any built-in or custom game pack, toggle compatible mod packs live, import custom packs, and write
  active mod directories to worldspawn's `_tb_mod` key in one undo step (**Sync _tb_mod**).
- **Game & Mod Packs browser.** Choose the pack badge on the document bar, **Browse Packs…** in the **Map** tab, or
  **Game & Mod Packs…** in command search to filter games and mods across generations, stack compatible mod packs, and
  preview the resolved **Overview**, **Entities / Things** (with text and kind/category filtering, sortable columns,
  hollow brush swatches, right-click copy actions, and a theme-styled schema details pane for the selected class or Doom
  thing), **Specials & Flags**, and **Smart Tags** live.
- **Editor & key-inspector integration.** The active resolved pack drives the **Entities** / **Things** palette (grouped
  into categories with colour swatches — solid for point entities and things, hollow for brush entities — live placed-in-map
  count badges, kind filter chips, right-click context actions, **Select in Map**, and a scrollable schema preview card),
  the **Outliner** (with quick kind filter chips, colour swatches, object icons and resolved Doom thing names), the
  **Inspector** (with a summary header card and quick actions for **Class…**, **Select Same**, **Links** and **Colour…**,
  a live property filter, raised section banners, key-kind icons, searchable **Choices** / **Boolean** / **Angle** /
  **Model** / **Sound** editors, an inline quick-add/remove key bar, and a contextual key-help footer with 1-click angle
  compass chips, colour tools, target/caller jumps and default reset while always saving exact raw values), the
  **Worldspawn** editor (with schema choices, colour picker double-click and key removal), the Doom / Heretic / Hexen /
  Strife / Doom 64 / UDMF inspector, built-in entity validation when no external `.def` / `.fgd` / `.ent` overrides are
  loaded, and smart filter tags in **View** > **Filters**.
- **Custom packs and exports.** Choose **Import Pack…** to load a custom `.sloppack.json` game or mod pack or a
  TrenchBroom `GameConfig.cfg` file. Choose **Export…** to save the resolved pack as `.sloppack.json` (lossless round-trip),
  Valve `.fgd`, or `.def` (Radiant `/*QUAKED*/` for idTech 2–3 and native `entityDef` declarations for idTech 4).
- **CLI parity.** Run `slopstudio --cli map packs`, `map pack-inspect`, `map pack-detect`, `map new --game ... --mods ...`,
  and `entity validate --pack ... --mods ...` to script the same workflows.

> [!NOTE]
> Built-in packs contain public engine and game interface facts only (classnames, keys, spawnflags, DoomEd numbers,
> action specials, flag masks and stock folder names) written in original SlopStudio prose. No proprietary assets or
> commercial game data are shipped.

| Format | What you can do |
| --- | --- |
| Doom and Hexen maps in a WAD | Open, edit things and geometry, save |
| UDMF (`TEXTMAP`) maps in a WAD | Open, edit properties, heights, flat alignment and slopes, paint/sample materials, place and duplicate things, move, rotate, mirror, snap, resize, validate/repair health and save |
| Quake and Quake II `.map`, classic or Valve 220 faces | Open, edit, save |
| Quake III `.map` with `brushDef`, `brushDef3`, `patchDef2` or `patchDef3` | Open, edit, save; create and reshape patches |

### Find your way around

| Area | What it holds |
| --- | --- |
| Header | Map context button (click for map path, engine, game packs, compiler profile, **Reload**, **Run Profile**, **Copy CLI**, **Dependencies**, **Package Map**, **New Map**, **Generate** and **Edit with AI**), WAD map list (when a Doom WAD is open), **Save** and **Open Map** |
| Left sidebar | **Outliner**, **Shapes**, **Entities**, **Textures**, **Models**, **Sounds**, **Prefabs** (folds automatically on narrower windows so the viewport keeps the room) |
| Centre | The view toolbar (with the multi-toggle **Show** popover); the tool bar (**Select**, **Translate**, **Rotate**, **Draw Brush**, **Clip**, **Paint**, **Sample**, **UV**, **Draw Sector**) with the grouped authoring menus; the 2D and 3D views (with the contextual material strip overlaying the top only while painting, sampling or drawing brushes, and an interactive **3D Orientation Gizmo** in the 3D corner); and a single footer showing the pointer readout and 3D preview status |
| Right sidebar | **Inspector**, **Tools**, **Surfaces**, **Map**, **View**, **Health**, **History** |

#### Use the sidebars

Each sidebar is a column of tabs beside the views, as in Blender. Choose a tab to show its page, and choose the
current tab again to fold the sidebar down to its tabs and give the views the room. A page is made of sections: choose
a section's heading, or press <kbd>Left</kbd> and <kbd>Right</kbd> on it, to close or open it, and each remembers how
you left it. A page's heading counts what it holds, such as the outliner's objects or the health problems, and so does
its tab's tooltip.

- The **Tools** tab holds every editing command in one place, as Blender's Tool tab does, grouped into **Brush**,
  **Vertices**, **Transform**, **Align**, **Select**, **Navigate**, **Entities**, **Groups**, **Surfaces**,
  **Patches**, **Patch Rows and Columns**, **Sectors and Lines** and **Region and Build**. Each button is the command itself, so it greys out, stays pressed and takes keys just as in the menus; a
  group the map's format cannot use is hidden.
- Right-click a tab to move it to the other sidebar, fold the sidebar, show captions under the tab icons, or
  **Reset Sidebars** to where your editor profile keeps them.
- The **View** menu has **Level Sidebars** commands to show each tab and to fold either sidebar. Like every
  command, they are in command search and can be given keys in **Help** > **Keyboard Shortcuts**.
- **Show Surfaces** also hides the **Surfaces** tab again when it is showing: its sidebar goes back to the tab
  it showed before, or folds if it was folded. The NetRadiant Custom and NetRadiant profiles give it
  <kbd>S</kbd>, as NetRadiant Custom shows and hides its Surface Inspector; in mouse look <kbd>S</kbd>
  still moves the camera.
- **Show Face Inspector** opens the **Surfaces** tab at its **Face** section and never hides it, as
  TrenchBroom's **Switch to Face Inspector** does (see [Use the Face inspector](manual/levels.md#use-the-face-inspector)).
- **Show Map** opens the **Map** tab, TrenchBroom's Map inspector (see [Check maps and entities](manual/levels.md#check-maps-and-entities)).
  The TrenchBroom profile gives it <kbd>Ctrl</kbd>+<kbd>1</kbd> while the keyboard is anywhere in Levels; elsewhere
  <kbd>Ctrl</kbd>+<kbd>1</kbd> still opens **Workspace**.
- Your [editor profile](manual/editor-profiles.md) decides where the tabs start and what they are called. Radiant profiles
  open on the texture browser and call the outliner **Entity List**. TrenchBroom keeps everything in one inspector
  on the right. Hammer-family profiles have **Objects**, **Properties**, **Face Edit** and **Primitives**, and Doom
  Builder profiles **Things**. On a Doom map, **Entities** is called **Things** whatever the profile.
- Each family of profiles remembers its own arrangement, so moving a tab under a Radiant profile leaves the
  TrenchBroom one as it was.

#### Choose a tool

The tool bar above the views says what the mouse does. **Select** picks, moves and resizes objects. **Translate**
moves them with axis arrows about a pivot you can place (see [Move the selection with the Translate tool](manual/levels.md#move-the-selection-with-the-translate-tool)),
**Rotate** turns them with rings about the same pivot (see [Turn the selection with the Rotate tool](manual/levels.md#turn-the-selection-with-the-rotate-tool)),
**Scale** sizes them with axis handles and box handles (see [Scale the selection with the Scale tool](manual/levels.md#scale-the-selection-with-the-scale-tool)),
and **Transform** skews, turns, moves and scales them by their box (see [Transform the selection with the Transform tool](manual/levels.md#transform-the-selection-with-the-transform-tool)).
**Build** extrudes faces and lays chains of copies (see [Drag brush planes and build from faces](manual/levels.md#drag-brush-planes-and-build-from-faces)). **Draw Brush**
draws the shape chosen on the **Shapes** tab in the 3D view; its icon shows which. **Clip** cuts brushes along a line,
**Paint** and **Sample** put on and pick up materials in the 3D view, **UV** drags a face's or patch's texture there (see
[Drag textures with the UV tool](manual/levels.md#drag-textures-with-the-uv-tool)), and **Draw Sector** traces Doom sectors. Only
the tools the open map can use are shown, and the material strip below holds the settings of the camera tools.

### Look around the map

- **2D views.** Choose **Top (X/Y)**, **Front (X/Z)** or **Side (Y/Z)** in the projection list. The wheel zooms;
  how you pan, select and draw depends on your [editor profile](manual/editor-profiles.md). **Zoom to Fit**
  (<kbd>Home</kbd>) frames the whole map and **Zoom to Selection** (<kbd>F</kbd>) frames the selection. **View** >
  **Zoom 100%** shows one screen pixel per map unit in every 2D view, each about its own centre, as NetRadiant
  Custom's **XY 100%** does; it has no key until you give it one, and with **Link Plan Zoom** on the views keep it
  together.
- **Switch the 2D view.** With one 2D view, **Top View**, **Front View**, **Side View**, **Next 2D View**
  (<kbd>Ctrl</kbd>+<kbd>Tab</kbd> in the NetRadiant Custom, NetRadiant and GtkRadiant profiles) and the projection
  list keep the view's zoom and centre the new plane on the selection, or on the camera when nothing is selected, as
  NetRadiant Custom does. Choosing the plane already shown recentres it, and so does the switch to Top that **Draw
  Sector**, **Make Sector Mode** and drawing a sector shape make on a Doom map. With neither a selection nor a camera
  ready, the view frames the whole map as before. In a 2D view, a profile's <kbd>Ctrl</kbd>+<kbd>Tab</kbd> steps the plane;
  where the profile leaves it free, <kbd>Ctrl</kbd>+<kbd>Tab</kbd> adds the next object to the selection. In the
  three-plan layouts these commands move to the matching pane instead.
- **Frame the selection.** **Frame Selection** fits the selection in every 2D view and turns the 3D camera to it. In
  the NetRadiant Custom and NetRadiant profiles it works as Radiant's **Focus on Selected** (<kbd>&#96;</kbd>): only the
  2D views move, the selection fills two-thirds of each, never closer than 384 units across, and with nothing
  selected they frame a 256-unit box round the camera; the status bar says which. In the three-plan layouts, those
  profiles' **Top View**, **Front View**, **Side View** and **Next 2D View** also centre every 2D view on the
  selection or the camera, keeping each view's zoom. Turn this on or off for any profile with **Frame Selection fits
  the 2D views only…** on the **2D Plan** tab of **Customize Gestures…**, or with `slopstudio --cli editor gestures
  <profile> --set plan.radiantFraming=on|off`. **Zoom to Selection** and the map menu's framing item follow the same
  choice.
- **Line the 2D views up once.** **Reset 2D Views** (in the **Layout** menu, the **View** menu and the **Tools** tab's
  **Navigate** group) gives the other 2D views the focused one's zoom and its position on the axes they share, as
  TrenchBroom's **Reset 2D Cameras** does, without turning on **Link Plan Centres** or **Link Plan Zoom**. It works in
  the three-plan layouts with two or more panes showing, and waits while centres and zoom are both linked. It has no
  key in any profile: TrenchBroom's <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>U</kbd> is **Read Aloud** here, and reads
  aloud in every view. To use TrenchBroom's key anyway, give it to **Reset 2D Views** in **Help** > **Keyboard
  Shortcuts**: a 2D view then takes it only while the command can act, and the key still reads aloud everywhere else.
  Switching, framing and resetting the 2D views never change the map or its undo history.
- **Go somewhere.** **Centre Views on Selection** moves every 2D view to the selection without changing its zoom, as
  Radiant's Center does. **Go to Coordinates…** takes the 2D views, and the camera if you tick it, to a point you
  type, as Hammer does. **Find Brush by Number…** selects and frames the object a compiler names, such as
  `Entity 0, Brush 12`: paste the compiler's line and the numbers are read from it. Brushes and patches are counted
  together from 0, in the order the file lists them, as compilers count them. All three are on the **Tools** tab's
  **Navigate** group.
- **Grid.** Choose **Grid 0.125** to **Grid 1024** in the grid list above the views, in the **View** tab's **Grid**
  list or in command search, or press <kbd>[</kbd> and <kbd>]</kbd> to halve or double it. **Smaller Grid** stops at
  0.125 units and **Larger Grid** at 1024. With **Snap** ticked, drags, arrow-key nudges, drawn brushes, clip points
  and camera drags move in whole grid steps, so on **Grid 0.25** they move a quarter of a unit at a time. When you
  zoom out, a fine grid's lines are drawn further apart so they do not fill the view; the view's status lines say how
  far apart they are. Doom and Hexen maps store whole units, so while one is open the grids below 1 unit are greyed
  out, a finer grid changes to **Grid 1** and the status bar says so; UDMF and Quake-family maps keep the fractions.
  In the NetRadiant Custom and
  NetRadiant profiles, choosing or stepping the grid also turns **Snap** on, as those editors do, and the status bar
  says so; turn this off with **Choosing or stepping the grid turns Snap on** on the **Editing** tab of
  **Customize Gestures…**. Your grid size is kept for the next session.
- **3D view.** Choose **3D** to show the camera. The SlopStudio Default profile orbits an orthographic view of the map;
  most other profiles fly a first-person camera. Tick **Textures** above the views to draw package images: open the
  game's package or asset folder on the **Packages** page first. **View** > **3D Wireframe** (<kbd>W</kbd>) shows edges
  only.
- **Choose how the camera draws.** **View** > **Camera Display** and the **View** tab's **Display** section set what the
  camera draws, and your choice is kept for the next session. **Textures in Camera** (the same as the **Textures** box
  above the views) switches the faces between package images and flat-shaded colours. **Edges in Camera** outlines
  every brush face and patch quad, not the triangles they are drawn with. **3D Wireframe** hides the faces and leaves
  the edges; turn it off and the faces come back as they were, textured or flat. The camera keeps these choices when
  it redraws after an edit. **Show Textures in Camera**, **Hide Textures in Camera** and **Hide Faces in Camera** set
  the faces outright, as TrenchBroom's view options do. **Next Camera Mode** and **Previous Camera Mode** step through
  **Wireframe**, **Flat Shaded**, **Textured** and **Textured with Edges**, and the status bar says which one is
  showing (<kbd>Shift</kbd>+<kbd>]</kbd> and <kbd>Shift</kbd>+<kbd>[</kbd> in the NetRadiant Custom profile). These
  commands work while the camera is showing; **Textures in Camera** and **Edges in Camera** can be changed at any time.
  They change only the picture, never the map. Give any of them a key in **Help** > **Keyboard Shortcuts**.
- **Shade, fog and grid the camera's faces.** Three more **Camera Display** choices, also on the **View** tab, are kept
  for the next session and can be changed at any time, as TrenchBroom's view options can. **Shade Faces in Camera** (on
  at first) darkens each face by the way it faces, so neighbouring planes read apart; turn it off to see every texture
  or flat colour at full brightness. **Fog in Camera** fades faces towards the camera's background as they get further
  away, as a depth cue for large maps. While it is on, **Fog start** and **Fog end** on the **View** tab set where the
  fading begins and where it is thickest (512 and 4096 units at first); beyond the end, faces keep a fifth of their
  colour, so distant geometry never disappears. In the orthographic orbit camera of the SlopStudio Default profile, the
  distances count from the front of the map instead of from the camera. **Grid on Camera Faces** draws
  the current grid size on brush faces, lined up with the world axes the face is most nearly square to; lines fade out
  where they would crowd together. Patches and placed models are left plain. **Show Grid** (<kbd>0</kbd> in the
  TrenchBroom profile) now hides the camera's ground grid and face grid as well as the 2D grids, and is ticked in menus
  while the grid shows. None of these change the map.
- **Limit how far the camera draws.** **Far Clip in Camera** (**View** > **Camera Display**, the **View** tab, or
  <kbd>Ctrl</kbd>+<kbd>\\</kbd> in the NetRadiant Custom, NetRadiant, GtkRadiant, Q3Radiant and DoomEdit profiles)
  works like NetRadiant Custom's cubic
  clip: nothing beyond the draw distance is drawn, so dense maps draw faster and the area you are working on stands
  out. It is off at first. **Shorter Draw Distance** and **Longer Draw Distance** (<kbd>Ctrl</kbd>+<kbd>[</kbd> and
  <kbd>Ctrl</kbd>+<kbd>]</kbd> in the NetRadiant Custom, NetRadiant and GtkRadiant profiles; the other way round,
  <kbd>Ctrl</kbd>+<kbd>]</kbd> and <kbd>Ctrl</kbd>+<kbd>[</kbd>, in the Q3Radiant, QeRadiant and DoomEdit profiles, as
  those editors have them) step the distance through 23 values from 16 to 32768 units, each
  about 1.4 times the last, starting at 1448 units; they keep the distance even while the clip is off, for when you
  turn it on. While the clip is on, the **View** tab's **Draw distance** list picks a value directly and the camera's
  corner shows it. Faces beyond the distance cannot be picked either, and placing or pasting at the camera's pointer
  never lands on a brush beyond it. In the orthographic orbit camera, the distance
  counts from the front of the map. With **Fog in Camera** on as well, the fog ends at the draw distance if its own end
  lies further out, so faces fade fully before they are cut off; your fog distances are kept for when the clip is
  off. The choice and distance are kept for the next session, and `slopstudio --cli editor far-clip` reads or
  changes them. The map is never changed.
- **Aim the camera.** **View** > **Camera** moves only the 3D camera: the 2D views, the map and its undo history stay
  as they are. **Level Camera** keeps the camera where it stands, takes away its pitch and turns its heading to the
  nearest 22.5 degrees, as Radiant's **Center** does (<kbd>End</kbd> in the NetRadiant Custom, NetRadiant, GtkRadiant,
  Q3Radiant and DoomEdit profiles). **Focus Camera on Selection** keeps the camera's heading and pitch and moves it
  along its view until the whole selection fits, never closer than 64 units to its centre. Unlike **Frame
  Selection** it leaves the 2D views where they are. With nothing selected it focuses on the last selection you made
  in this map, and hidden objects never count. **Reset Camera Zoom** returns the field of view to your profile's
  after a <kbd>Shift</kbd>+wheel zoom or a saved view's own (<kbd>Ctrl+Alt+Z</kbd> in the TrenchBroom profile). In the
  SlopStudio Default profile's orbiting view, **Level Camera** levels the orbit and **Focus Camera on Selection** turns
  it about the selection. All three are in the **Tools** tab's **Navigate** group and in command search.
- **Step between floors.** **View** > **Camera** > **Camera Floor Up** and **Camera Floor Down** (<kbd>Page Up</kbd>
  and <kbd>Page Down</kbd> in the NetRadiant Custom, NetRadiant, GtkRadiant, Q3Radiant, QeRadiant and DoomEdit
  profiles) lift or drop the first-person camera to the next storey, as Radiant's floor keys do. Every visible brush,
  patch and point entity whose box is under the camera, and everything selected wherever it is, offers a standing
  height 32 units above its top; the camera goes to the nearest one above or below it and keeps its heading. From
  below everything, **Camera Floor Up** first rises to 16 units under the lowest object, and **Camera Floor Down**
  goes there once no floor is lower. On a Doom map the sectors under the camera, and the selected ones, offer their
  floor plus the player's 41-unit eye height, at least 4 units under the ceiling. Hidden and filtered objects never
  count, the status bar says what the camera now stands on, and 2D views set to **Plan Views Follow Camera** follow
  it. In a 2D view, a Doom map's **Raise Floor** and **Lower Floor** keep <kbd>Page Up</kbd> and
  <kbd>Page Down</kbd> while sectors are selected; in the camera the keys always step floors. Both commands are in the
  **Tools** tab's **Navigate** group, and `map camera-focus --floor up|down` reports the same height from the command
  line.
- **Drive the camera from a 2D view.** In the Radiant profiles (NetRadiant Custom, NetRadiant, GtkRadiant, Q3Radiant,
  QeRadiant, DoomEdit and DarkRadiant) the camera's drive keys work while a 2D view has the keyboard, as Radiant's
  camera keys do: the arrows drive it as before, and in NetRadiant Custom <kbd>A</kbd> and <kbd>D</kbd> strafe it.
  A drive key you bind for up, down, look up or look down on the **Camera Keys** tab of **Customize Gestures…** works
  there too. A command that can act keeps its key: on a Doom map **Draw Sector** keeps <kbd>D</kbd>, and a key you give
  a command in **Keyboard Shortcuts** stays that command's. The 2D view keeps its own keys (the arrows, <kbd>+</kbd>,
  <kbd>-</kbd>, <kbd>Home</kbd>, <kbd>F</kbd>, <kbd>Space</kbd>, <kbd>Delete</kbd> and the like), and the fly keys
  still need the camera. NetRadiant Custom steps 32 units or 22.5 degrees per press, as it does, and stops looking up
  or down 1 degree short of vertical; turn **Drive keys step 32 units / 22.5 degrees** off for held, gliding motion.
  Turn the 2D views' share off with **Camera drive keys also work here while no command uses the key** on the
  **2D Plan** tab. **Customize Gestures…** lists any key a command now takes from the camera under **possible shortcut
  overlaps**.
- **Set the camera speed.** **View** > **Camera** > **Increase Camera Speed** and **Decrease Camera Speed**
  (<kbd>Shift</kbd>+<kbd>Keypad +</kbd> and <kbd>Shift</kbd>+<kbd>Keypad -</kbd> in the NetRadiant Custom profile)
  step the speed held camera keys fly and drive at through a fixed list: 50, then 250 to 9750 units per second in steps
  of 250, then 9999. NetRadiant Custom adds or takes 250 within the same limits, so from 50 it goes to 300 and from 9999
  to 9749 where SlopStudio goes to 250 and 9750. **Speed** beside **Textures** above the views shows it, and the status bar
  says each new speed. Each profile keeps its own speed, NetRadiant Custom starting at 500 and the others scaling with
  the size of the map until you change it; **Camera speed for held keys** on the **3D Camera** tab of **Customize
  Gestures…** sets it directly or returns it to **Scale with the map**, and `editor gestures <profile> --set
  camera.moveSpeed=750` does the same from the command line. The fast and slow keys still multiply it while you hold
  them, and mouse look's own movement keeps the map's scale. Both commands are in the **Tools** tab's **Navigate**
  group.
- **Keep the selection in view.** In the NetRadiant Custom and NetRadiant profiles, hold <kbd>Tab</kbd> during mouse
  look: the camera stays on the line through the selection's centre as you turn and fly, and the wheel moves it nearer
  or farther, eight notches halving or doubling the distance. Release the key, or leave mouse look, to fly freely
  again. Outside mouse look <kbd>Tab</kbd> still moves keyboard focus. Choose another key, or none, with **Hold during
  mouse look to keep the selection in view** on the **Camera Keys** tab of **Customize Gestures…**; any profile with
  a first-person camera can use it. `map camera-focus` reports the same camera position from the command line.
- **Keep moving while the camera catches up.** After every change to the map the camera draws its picture of the map
  again. It stays live meanwhile: held fly keys keep flying, mouse look stays on and the keyboard focus stays in the
  camera. Only what reads the map under the pointer waits (a click that selects, a drag that moves or edits), and a
  click made in that moment is taken up as soon as the new picture is there, as long as the camera has not moved.
- **Layout.** The **Layout** menu shows one 2D view, one 3D view, the camera beside a 2D view, four views,
  **Camera Above Plans** (a wide camera above top, front and side), or **Camera Beside Plans**
  (a tall camera beside three stacked plans). Drag the dividers to size the panes;
  each layout remembers its own proportions. Grid, snap and selection framing remain available in a maximised camera.
  **Follow Editor Profile** returns to your profile's arrangement. **Maximize Active View** enlarges the focused pane
  until you restore it, **Equalize View Sizes** evens out the panes, and the link options keep the 2D views centred
  together or following the camera. **Saved Views** stores named camera and plan positions for this map. The
  **Layout** section of the **View** tab offers the same choices as tiles, each picturing its panes with the camera
  pane filled; point at a tile for its full name.
- **Choose the plan panes.** In the three-plan layouts (four views, **Camera Above Plans** and **Camera Beside Plans**)
  turn **Show Top View**, **Show Front View** and **Show Side View** off to hide a plan pane, for example to keep only
  the front and side views beside the camera. They sit in the **Layout** menu, the **View** menu, command search and as
  check boxes in the **Layout** section of the **View** tab, and have no keys until you give them one. One plan pane
  always stays: the last shown pane's command is unavailable. Hiding the pane you were working in makes the next shown
  pane active; a row left empty closes up. **Top View**, **Front View**, **Side View** and the projection list bring a
  hidden pane back, and **Next 2D View** steps only through the shown panes. Each combination of panes remembers its
  own proportions. The choice is saved, applies to every three-plan layout and waits unused in the one-plan layouts;
  it never changes the map or its undo history. `editor layout --panes front,side` sets it from the command line.
- **Show.** The **Show** menu chooses what the 2D views (and matching 3D camera guides) draw: **Things** (Doom) or
  **Entities** (Quake), **Sector Fill** (Doom), **Grid**, **Grid Coordinates**, **Block Grid** (Quake), **Soft Bounds**
  (Quake), **Light Radii** (Quake), **Entity Angles** (Quake), **Vertices**, **Labels**, **Target Links** and **Linked
  Groups** (Quake). The **View** tab has the same options with the grid, snapping, texture locks, layouts and view links.
  On a Doom map, things taken off the views this way are not picked by a click or a rubber band either, so a
  hidden thing never takes a click meant for the line beneath it. Vertices still hold their corners when they are
  not drawn, which is how they start. **Soft Bounds** draws the map's active soft bounds box in the 2D views and 3D
  camera, highlighted in warning amber with an outside count when objects spill past it. **Light Radii** draws falloff
  rings around every visible Quake-family light (tinted by `_color` / `color`); selected lights draw their falloff ring
  in both 2D and 3D even while **Light Radii** is off. **Entity Angles** draws facing direction arrows on point entities
  (from `angle`, `angles`, `mangle`, or idTech4 `rotation`, including Quake's `-1` up and `-2` down) and on selected
  entities in the 3D camera. **Labels** prints each entity's classname and `targetname` (or light brightness) on a
  legible backdrop pill.
- **Visibility Tree.** Above **Filters** on the **View** tab (or via **View** > **Level Sidebars** > **Show Visibility
  Tree**), the searchable **Visibility Tree** brings **Layers & Groups** (with visibility and lock check boxes), **Object
  & Tool Kinds**, **Entity Classes** (press <kbd>Enter</kbd> to select), and **Filter Tags** together under one live
  summary stating how many objects are hidden by each rule in precedence order (**Region → Layers/Groups → Filters →
  Manual Hide**), with one-click reset buttons.
- **Read coordinates off the grid.** Turn on **Show** > **Grid Coordinates** to number the grid lines in every 2D view,
  as NetRadiant Custom's **Show Coordinates** does: values across along the bottom edge, values up along the left edge
  (the right edge in right-to-left languages). The numbers are spaced so they never crowd each other, show the
  fractions a fine grid needs, and stay clear of the status tags in the corners. The pointer readout below the views
  still gives the exact point under the pointer.
- **See the compiler's blocks.** Turn on **Show** > **Block Grid** on a Quake-family map to draw dashed lines where the
  compiler first splits the world into blocks, as NetRadiant Custom's **Show Blocks** does. The size comes from the
  worldspawn `_blocksize` key, which you can set in the **Map** tab: one number for every axis, three for x, y and z,
  and 0 to leave an axis unsplit. Without the key the blocks are 1024 units. The older `blocksize` and `chopsize` keys
  are read too, and a value is read exactly as q3map2 reads it, so a lone second number is ignored and the status bar
  says so. The status tag shows the size, and inside a region the lines stay within it. q3map2-family compilers such
  as SlopMap3 split on these lines; Quake and Quake II compilers such as SlopMap2 do not, so treat the lines as a guide
  for Quake III-family builds. **Export Image** and `map render --block-grid` draw the same lines.
- **Toggle them from anywhere.** **View** > **Show Grid Coordinates** and **Show Block Grid** do the same as the
  **Show** menu, with check marks, and are in command search. Neither has a key, as in NetRadiant Custom; give them
  one in **Help** > **Keyboard Shortcuts**. Both are off until you turn them on, the choice is kept for the next
  session, and neither ever changes the map or its undo history.
- **Filters.** The **Filters** section of the **View** tab hides whole kinds of object in every view, each with a
  count: world brushes, entities, brushes, brush entities, func groups, patches, detail, structural, clip, player
  clip, monster clip, weapon clip, bot clip, hint, skip, caulk, nodraw, area portals, cluster portals, light grid,
  sky, liquids, fog, translucent, decals, point entities, lights, triggers, monsters, items, player starts, paths and
  models, or on a Doom map each category of thing. A ticked kind is shown. The same kinds are checkable commands under **View** > **Filters**,
  in the **Filters** submenu of the view bar's **Select** menu and in command search, so you can give them keys;
  the NetRadiant Custom and NetRadiant profiles use theirs: <kbd>Alt+1</kbd> **World Brushes**, <kbd>Alt+2</kbd>
  **Entities**, <kbd>Alt+3</kbd> **Area Portals**, <kbd>Alt+4</kbd> **Translucent**, <kbd>Alt+5</kbd> **Liquids**,
  <kbd>Alt+6</kbd> **Caulk**, <kbd>Alt+7</kbd> **Clip**, <kbd>Alt+8</kbd> **Paths**, <kbd>Alt+9</kbd> **Cluster Portals**, <kbd>Alt+0</kbd>
  **Lights**, <kbd>Ctrl+D</kbd> **Detail**, <kbd>Ctrl+Shift+D</kbd> **Structural**, <kbd>Ctrl+H</kbd> **Hint**,
  <kbd>Shift+M</kbd> **Models**, <kbd>Ctrl+Shift+T</kbd> **Triggers**, <kbd>Alt+M</kbd> **Bot Clip** and
  <kbd>Shift+D</kbd> **Decals** (<kbd>Ctrl+P</kbd> stays **Go to File**, so **Patches** has no key, and **Light Grid**
  has none in NetRadiant Custom either; **Skip** and **Fog** have no key there). **Invert Filters** hides every kind that is
  shown and shows every kind that is hidden, as Radiant's **Invert filters** does, and **Show Every Kind** brings
  them all back.

  The texture kinds read each face's texture and content flags. **Area Portals** takes a brush with any areaportal
  face or the area portal flag, and Quake II's func_areaportal entities. **Cluster Portals**, **Light Grid** and
  **Bot Clip** (botclip or donotenter) take a brush only when every face is of that kind, and **Decals** a brush with
  any face whose texture is under `decals/`; those four are for Quake III maps, where bot clip also leaves **Clip**.
  **Structural** is the opposite of **Detail**: on Quake II and III maps every brush without the detail flag outside
  func_detail, and on Quake maps worldspawn and every brush entity but func_detail. **Caulk** hides brushes caulked on
  every face, and while it is off the camera also leaves out caulk faces on other brushes, so you see the surfaces
  players see; the 2D views keep each brush's whole outline, as Radiant's do, and the status bar says how many faces
  went. **Hint** takes a brush with a hint face, and **Skip** a brush skipped on every face; while **Skip** is off
  the camera also leaves out the skip sides of other brushes, so hiding it leaves a hint brush's hint face. When the
  faces that go one by one cover a whole brush, say caulk on some sides and skip on the rest, the brush leaves the 2D
  views too. On a Quake map, skip counts as caulk and only ericw-tools' hintskip counts as **Skip**; Quake II maps
  also read the hint and skip surface flags. **Fog** takes Quake III fog volumes: a shader with surfaceparm fog or fogParms, the fog
  content flag, or else, where no shader is known, a texture in a `fog` or `fogs` folder or named after fog, such as
  `sfx/fog_red` (not `fogged_glass`).

  The material kinds read what a surface is made of. On a Quake III map the **Filters** section reads the shader
  scripts of the package you have open, staged edits included, and says how many shaders it read; press **Reload
  Shaders** after changing scripts outside the studio (the camera's **Reload** reads them again too). A face whose
  shader the package defines, or whose image it holds without a script, then goes by that shader: **Translucent**
  takes a brush or patch with any qer_trans, alphaFunc, qer_alphafunc or fog shader, as Radiant's **Translucent**
  filter does; **Liquids** takes surfaceparm water, slime or lava, so a lavarock wall stays and a liquid under any
  name goes; **Sky** takes skyParms or surfaceparm sky; and surfaceparm playerclip, monsterclip, botclip and nodraw
  feed **Player Clip**, **Monster Clip**, **Bot Clip** and **Nodraw**. Faces the package knows nothing about keep
  the name rules, and without a package **Translucent** finds nothing on a Quake III map. Quake II maps read each
  face's own flags instead (the 33% and 66% translucency flags, nodraw and the clip contents), and Quake maps the
  texture names, so `clip` counts as player and monster clip and a `{` fence texture as translucent.

  **Clip** still hides every kind of clip; **Player Clip**, **Monster Clip** and **Weapon Clip** (weapclip and
  fullclip, which stop shots too) hide one at a time, and all four take clip-shaded patches as well as brushes made
  wholly of clip. **Nodraw** hides brushes that draw nothing in game, every face nodraw, so on Quake III maps it also
  takes caulked, clip and trigger brushes whose shaders are nodraw.

  On an idTech4 map (Doom 3, Quake 4, Prey or The Dark Mod; Partial, and untested on real game data) the filters go
  by Doom 3 material names and the material decls (`materials/*.mtr`) of the package you have open and the game's
  base packages, as there are no face flags. **Visportals** hides brushes with a visportal face
  (`textures/editor/visportal`, or a material with the areaportal surface parm), **AAS Solid** and **AAS Obstacle**
  the monsters' navigation brushes (`textures/editor/aassolid` and `aasobstacle`), **Moveable Clip** brushes of
  moveable clip, and **Shadow Casters** the shadow-only brushes (`textures/common/shadow` and its variants, or a
  material that forces shadows and has no stages). **Clip**, **Player Clip** and **Monster Clip** read Doom 3's
  underscore names (`player_clip`, `monster_clip`, `clip_plusmovables`, `collision`), **Nodraw** also takes
  materials with no stages, **Triggers** also takes brushes made wholly of trigger materials such as
  `textures/common/trigmulti`, and **Models** takes every entity whose `model` key names a model file or model decl,
  such as a func_static, but not one whose `model` key is its own name, which is its brushes. Detail, Structural,
  Weapon Clip, Bot Clip, Hint, Skip, Area Portals, Cluster Portals, Light Grid and Fog are not offered there, and
  the five idTech4 kinds are not offered on other maps. None of the idTech4 kinds has a default key.

  **World Brushes** counts worldspawn, func_group and func_detail as the world, as Radiant does, and **Entities**
  is everything else, doors and triggers included. **Brushes** hides every brush whoever owns it but leaves patches
  to **Patches**, as TrenchBroom's **Show Brushes** does. **Point Entities** leaves lights and models to their own
  filters, so you can hide the clutter and keep the lights; a door or other brush entity with no brushes yet stays
  under **Brush Entities**. **Func Groups** hides func_group entities only; the **Scene** tab's groups have their own
  visibility. Filters are separate from hidden objects, so **Show All Hidden**
  leaves them on, and they only change what you see and can pick, never the map. `map filters` reports the same
  kinds and counts from the command line.
- **Filter tags from your game or project.** A game or project can name its own kinds as tags, the way TrenchBroom's
  game configurations do: by texture pattern, Quake III surfaceparm, content or surface flag, or brush entity class.
  Put them in the project manifest under `levelFilterTags`, either written out or as the path of a tag file beside
  the project, or choose **Tag File…** under **Tags** in the **Filters** section. A TrenchBroom game configuration
  (`GameConfig.cfg`) works as it is: its comments, bare names and trailing commas are read as TrenchBroom reads
  them, and a pattern such as `"\**"` keeps its backslash, so it takes textures whose names start with `*`. If a file
  cannot be read, the message names the line. Each tag gets a check box with its count and a checkable **Toggle**
  *tag* **Visible** command in command search, the **Filters** menus and **Help** > **Keyboard Shortcuts**, so you
  can give it a key. A texture, surfaceparm or flag tag hides a brush whose every face matches and, in the camera,
  the matching faces of other brushes one by one; a brush whose faces all go under several tags or kinds together is
  hidden whole. A class tag hides the brush entities of that class. Surfaceparm tags read the shaders of the package
  you have open, as the material kinds do. Tags are remembered with the other kinds, **Invert Filters** flips them
  too and says how many it hid, and **Forget Tag File** stops using the file. The **Tags** line says where the tags
  came from and how many entries it skipped; point at it for the details. Names written entirely in non-Latin
  scripts keep their display text and receive a stable generated command ID.

  ```json
  "levelFilterTags": {
    "brush": [ { "name": "Triggers", "match": "classname", "pattern": "trigger_*" } ],
    "brushface": [ { "name": "Fog", "match": "surfaceparm", "pattern": "fog" },
                   { "name": "Water", "match": "texture", "pattern": "*water*" },
                   { "name": "Trans", "match": "surfaceflag", "flags": [ "trans33", "trans66" ] } ]
  }
  ```

  Texture patterns match the texture's own name, or its path when the pattern has a `/`; `*` and `?` are wildcards,
  `\` makes the next character plain, and case does not matter. Flags are the game's names (as the **Surfaces** tab
  shows them), numbers, or the names a game configuration's `faceattribs` lists.
- **Entity classes.** The **Entity Classes** section of the **View** tab lists every class of the loaded entity
  definitions and every class the map uses, grouped by the part of the name before the first `_` and counted.
  Untick a class, or a whole group, to hide every entity of it in all the views, including ones you add later;
  **Hide All Classes** and **Show All Classes** do the lot, and **Find a class** narrows the list. Each class also has
  a checkable **Toggle** *class* **Visible** command, as in TrenchBroom, that you can find in command search and give
  a key. Class filters last until you open another map and never change the map; **Show Every Kind** clears them
  too. A class whose name holds a comma has no filter, as commas separate the lists filters are kept in.
  `map visibility --class` and `map filters --class` report what they hide.
- **Region.** To work on one area of a big map, choose **Set to Selection** or **Set to View** in the **Region**
  section of the **View** tab (or **Select** > **Set Region to Selection**). **Draw Region** lets you drag the box in
  a 2D view, through the whole map's depth; **Set Region to Brush** uses the selected brushes' bounds and removes
  them, as Radiant does (**Undo** brings them back and keeps the region); and **Region Bounds…** takes the corners
  you type. The views shade or hide what lies outside the box, as Radiant's regions and Hammer's cordon do, and
  **Select Everything in Region** selects what it keeps. SlopStudio remembers each map's region and brings it back
  when you open the map again; **Clear Region** brings the whole map back and forgets it.
  **Compile Region** writes the region beside the map as `<name>-region.map`, unsaved edits included, and compiles
  it with the chosen profile, so `<name>-region` can be loaded in the game to test that area quickly. The region
  map keeps what touches the box, sealed by six brushes just outside it, and gets a player start (where the camera
  stands, or in the middle) if it has none. **Save Region As…** writes the same map anywhere you choose. **Run
  Profile** still builds the whole map.
- **Hide and show.** **Hide Selection** temporarily hides selected objects; **Show All Hidden** clears temporary
  hiding, and **Isolate Selection** hides everything outside the selected objects. All plan panes and the camera
  share this state. Hidden objects stay in the map, its builds and its packages. See [Temporary visibility](manual/levels.md#temporary-visibility)
  for profile shortcuts, undo and the separate scene/filter controls.
- **Export Image** writes an SVG picture of the map for reviews and documentation.

### Temporary visibility

**Hide Selection**, **Show All Hidden** and **Isolate Selection** use session
visibility. NRC and default controls use <kbd>H</kbd> and <kbd>Shift</kbd>+<kbd>H</kbd>
for Hide and Show All. TB uses <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>I</kbd>,
<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>I</kbd> and <kbd>Ctrl</kbd>+<kbd>I</kbd>
for Hide, Show All and Isolate respectively. The context menu follows your
current profile and shortcut overrides.

Hiding clears the object selection. Closed groups hide as a unit; isolating a
brush entity keeps its children, while isolating an individual child keeps its
owner visible and hides its siblings. Isolate considers the whole map, including
locked objects and objects outside the open group. Selecting a hidden object
in the **Objects** list reveals that object without revealing hidden siblings
or ancestors; selecting an entity preserves independently hidden children.
Ordinary plan and camera picks preserve hidden members of a closed group.
Hiding a Doom sector or
linedef also suppresses geometry that depends entirely on hidden records;
isolating a line retains its required vertices and sector references. Isolating
a Doom vertex also retains its incident lines, their endpoints and sector references.

The TB profile records each operation, including selection and object-list
reveal, as one undo step without marking the map modified. NRC and default
profiles keep visibility outside undo. Structural undo/redo tracks surviving
hidden object identities, including compacted Doom record IDs. Operations run
in a cancellable worker; cancellation or a changed document leaves the live
visibility untouched. Finish component, clipping, drawing and surface tools
before using these object commands.

**Show All Hidden** clears temporary hiding only. It leaves type/material/region
filters and the **Scene** tab's saved visibility check boxes in place. Toggle
those controls separately when an object remains invisible. Saving, compiling
and packaging include temporarily hidden objects; reopening starts a new
visibility session. The CLI's `map visibility` command returns the same session
result as selectors without writing a map.

The TB profile hides closed groups as containers. Existing objects moved into
one inherit its temporary hiding; newly authored objects are explicitly shown,
so drawing in a hidden destination does not make the result disappear. Revealing
a child in an open group through the **Objects** list leaves its container hidden.
A closed group remains one selection unit, so row activation reveals its members. Hiding the container
again clears these shown overrides, preserving independently hidden children.
Nested groups and empty descendant groups participate in isolation. **Show All
Hidden** resets both hidden and shown overrides. Undo restores exact states and
selection; deleting and restoring an object or group preserves its identity.
NRC and default profiles hide the current group members as individual objects.
Existing session states retain their meaning when switching profiles.

Moving a group or assigning objects to another layer resets their shown
exceptions, including descendants that inherit their owner's membership.
Moves within a layer preserve them. Undo restores visibility and selection in
the same step; later transient hiding is retained. In TB and default profiles,
**Duplicate**, **Array** and **Create Linked Duplicate** preserve explicit hidden/shown attributes. The inserted
root is revealed while independently hidden descendants stay hidden. Linked
updates rebuild fresh inherited children, so source visibility exceptions do
not spread to other linked groups. New empty groups in hidden destinations also
receive a shown exception. Portable map/clipboard data does not store these
session attributes.

The NRC profile gives new objects and recursive copies fresh inherited temporary
visibility. A hidden source descendant becomes visible in its copy unless the
destination parent still hides it. New geometry, paste and empty groups also
inherit a hidden destination. The profile's **New and duplicated objects** row
in the controls reference describes the policy. Changing profiles affects future
authoring; it preserves existing states and recorded undo/redo results. A pending
placement prepared under a previous policy must be reopened.

Status: Partial. Saved scene visibility still takes precedence over temporary
shown overrides. Direct empty-group hide/show controls, component-mode hiding,
native gestures, full saved-layer/filter equivalence and real-project acceptance remain open.
NRC's automatic hiding of a brush entity after its final child is hidden also
needs parity work: SlopStudio currently derives the hidden label from its children.

### Select and inspect objects

The compact **Create**, **Select**, **Transform**, **Geometry** and **Surfaces** menus above the views bring the
authoring tools together. They use the same commands, profile shortcuts and selection checks as the main menus.
For example, **Transform** > **Duplicate with Offset…** prepares repeated objects, while **Geometry** offers
clipping, hollowing, component editing and patch tools. Unsupported actions are disabled for the current map or selection.

- Click objects in a view or in the **Objects** list on the **Outliner** tab; <kbd>Ctrl</kbd>+click and <kbd>Shift</kbd>+click build a
  multiple selection in either place. In a 2D view, <kbd>Tab</kbd> selects the next object, and
  <kbd>Ctrl</kbd>+<kbd>Tab</kbd> and <kbd>Shift</kbd>+<kbd>Tab</kbd> add the next or previous one. A closed group
  is one stop, and while a group is open the keys stay among the objects inside it. In a Doom map, a
  click inside a room selects its sector.
- In a 2D view a brush or patch answers anywhere on it, not only near its outline. A click inside one selects
  it; where several lie over each other, the topmost in that view comes first. A drag that starts inside a
  selected brush or patch moves the selection, and a drag from anywhere else still does what your editor profile
  says (a rubber band, a new brush or a resize). The line under the views names the object the pointer is over.
- Type in the **Objects** filter to narrow the list by name, or test properties with `key=value`, `key:text`,
  `key!=value`, `key<n` and `key>n`, such as `class=light`, `tag=3`, `texture:brick` or `light>200`. Every term must
  match. <kbd>Enter</kbd> selects everything the filter keeps, and <kbd>Down</kbd> lists recent queries.
- **Select All** (<kbd>Ctrl</kbd>+<kbd>A</kbd>) selects every entity, brush and patch that is not hidden in a
  Quake-family map (never `worldspawn` itself), and every thing in a Doom map; Doom vertices, lines and sectors are
  picked by hand. **Invert Selection** (<kbd>Ctrl</kbd>+<kbd>I</kbd>) works within the same set, and **Select None**
  (<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>A</kbd>) clears the selection.
- The **Edit** menu adds **Select All of This Class**, **Select by Texture…**, **Select Targets**, **Select Sources**,
  **Expand Selection to Whole Entities** (the whole brush entity of every selected brush or patch, as Radiant's
  Expand Selection to Entities does) and, for Doom maps, **Select Connected Geometry**.
- **Select Siblings** and **Select by Source Line Number…** find Quake-family objects by their parents or their
  position in the loaded map text. Both are in **Select**, **Tools > Select** and command search. See
  [Select by hierarchy or source line](manual/levels.md#select-by-hierarchy-or-source-line).
- **Select Connected Entities** adds direct incoming and outgoing entity connections to the current selection.
  NRC binds **Ctrl+Shift+E**. See [Select connected entities](manual/levels.md#select-connected-entities).
- **Select All of Type** selects every selected owner's class, or uses the current material when no entity class
  is selected. In face mode it selects matching faces. NRC binds **Shift+A**. See [Select all of a type](manual/levels.md#select-all-of-a-type).
- **Select by Region**, in the right-click menu and the **Select** menu above the views, follows the active editor
  profile. TB uses each brush's convex volume and removes the selection brushes; NRC uses each brush's bounds,
  removing selected objects for **Inside** and keeping them for **Touching**. The default profile uses combined
  bounds and retains geometry. See [Select by brush volume](manual/levels.md#select-by-brush-volume) before using a consuming command.
- The **Transform** section at the top of the **Inspector** tab shows where the selection's centre is and how big it
  is, with compact three-column X, Y and Z fields and colour-coded axis stripes at default sidebar widths (supporting
  inline arithmetic expressions such as `128/2` or `64+16`). Type a new centre to move it there, or a new size to
  resize it, keeping its lower corner; point entities move but have no size to change. Very narrow sidebars and larger
  text stack the axis fields so the complete numeric range stays readable, while wider sidebars expand to the inline
  four-column matrix. Reflow preserves pending edits and focus; the tab order is Centre X/Y/Z, then Size X/Y/Z in every
  layout. If a pane is narrower than a native control's minimum size, a horizontal scrollbar keeps its contents
  reachable.
- The **Inspector** tab lists the selection's keys and values. Double-click a value, or press <kbd>Enter</kbd>, to
  edit it; colour keys open a colour picker and spawnflags show as check boxes. Right-click a row for **Find Objects
  With This Value** or **Copy Value**. A selected brush lists its faces with texture, shift, rotation and scale; click a
  face in the 3D view to jump to it.
- Right-click an object in a 2D view or the **Objects** list for the map actions menu. **Copy Selector** copies its
  name, such as `entity:3`, for the command line.

### Edit Quake-family maps

Most actions are in the **Edit** menu, the right-click menu of the views and the **Objects** list, and command search
(<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>P</kbd>). Each edit is one undo step.

| To | Do this |
| --- | --- |
| Add an entity | Choose **Add Entity…**, or drag a class from the **Entities** tab onto a 2D view (<kbd>Enter</kbd> or **Place in View** places it in the middle of the view). While the 3D camera is the view in use, <kbd>Enter</kbd> on a class and **Add Entity Here…** in the camera's right-click menu put the entity on the surface under the camera's pointer instead, and **Add Brush Here…** starts its box resting there. The new entity is selected, so its keys are on the **Inspector** at once. The classes come from your [entity definitions](manual/levels.md#check-maps-and-entities), or from the built-in classes of Quake, Quake II, Quake III Arena or the minimal idTech4 set, each marked with its editor colour. |
| Add a brush | Choose a shape on the [**Shapes** tab](manual/levels.md#build-with-shapes) and drag over empty space in a 2D view (profiles such as TrenchBroom and the Radiant family), or in the 3D view with **Draw Brush** on, dragging a footprint and using the wheel for depth. **Add Brush…** previews a box, wedge, cylinder, cone or sphere first. |
| Make a brush entity | Select brushes and choose a class under **Brush Entities** on the **Entities** tab, or **Brush Entity** > **Tie to Entity…** in the right-click menu, as in Hammer and Radiant. With no brushes selected, the class arrives as a new brush where you drop it. **Move to World** gives an entity's brushes back to the world; an entity left with none goes. |
| Create an entity by class | Every point and brush class of your entity definitions has its own **Create** command, such as **Create light** or **Create func_door**, as in TrenchBroom: type the class in command search, or give it keys in **Help** > **Keyboard Shortcuts** (no profile gives them keys, as TrenchBroom does not). A point class goes in at the pointer in the view you used last, or in the middle of that view, its definition box standing on the brush surface or plane there and lined up with the grid, as **Paste at Cursor** places objects. A brush class makes the selected brushes and patches, with those of selected brush entities, into one, so it waits until brushes are selected; the **Brush Entity** menu uses the same commands and shows their keys. **Create Entity…** (**Edit** > **Brush Entities**, the **Create** menu above the views, or the **Tools** tab) lets you type a class instead. The commands follow the loaded definitions, and keys you give a class are kept while a map without it is open. Each is one undo step; a locked or hidden brush, one outside the open group, or a locked current layer refuses it with the reason. |
| Move brushes between entities | Select the brushes and patches, then an item of the entity that should take them, and choose **Move Primitives to Entity** (<kbd>Ctrl</kbd>+<kbd>M</kbd> in the NetRadiant Custom profile): the entity of the item you picked last takes the others and keeps its keys, as NetRadiant Custom does. **Move Primitives to First Entity** uses the item you picked first. **Move Selected to World** gives only the selected brushes and patches back to the world, while their entities keep the rest and their keys. An entity left empty goes, hidden brushes of a selected entity stay where they are, and locked or linked objects refuse the move. Brushes keep their numbers, groups and visibility; one leaving an entity for the world joins its entity's group, or else the open group or current layer. |
| Explode an entity | **Explode Entity** gives every brush and patch of the selected brush entities an entity of its own with the same keys, as bobToolz does. The entity keeps its first brush, and the new pieces are selected with it. **Explode Entity, Unique Names** gives each new piece its own `targetname`, so triggers still fire only the original. Worldspawn, locked and linked entities are refused. |
| Place models and sounds | The **Models** and **Sounds** tabs list the open package's models and sounds, with a preview of the chosen model and a waveform you can play. Drag one onto a view, or choose **Place in View**, for a model entity (the same placement **Stage and Place** and `map place-model` use: MDL and MD2 in Quake maps, MD3, ASE and the other formats SlopMap3 bakes in Quake III maps) or a speaker entity; **Give to Selection** sets the selected entities' `model` or `noise` key instead. Right-click a placed model entity for **Show in Models** and **Edit Source** (its editable source, when one is known). The **Place** section names the class it makes in the open map, and says so when your definitions do not declare it: Quake itself has no model or speaker entity, so a Quake mod must provide them. |
| Duplicate or delete | **Duplicate Selection** copies objects using your profile's placement; **Duplicate with Offset…** previews an exact offset and a **Copies** count for a linear array. <kbd>Delete</kbd> removes the selection; an entity takes its brushes with it. |
| Move | Drag the selection, nudge it one grid step with the keys your profile gives the **Nudge** commands (see [Nudge the selection](manual/levels.md#nudge-the-selection)), or use **Move Selection…**. |
| Rotate or flip | **Rotate 90° Left**, **Rotate 90° Right**, **Flip Horizontal** and **Flip Vertical** work as the active view shows the map, the camera included, and **Roll** and **Pitch** turn about the view's other axes; see [Turn and flip from the view](manual/levels.md#turn-and-flip-from-the-view). **Flip X**, **Flip Y**, **Flip Z**, **Rotate X**, **Rotate Y** and **Rotate Z** (**Edit** > **Transform**, the **Transform** menu above the views, or the **Tools** tab) use the world axis whatever view is active, as NetRadiant Custom's commands do: Rotate X and Rotate Z turn -90° and Rotate Y +90°, each clockwise as the side, top or front view shows it. Doom maps flip along X or Y and turn about Z only. No profile gives them keys, as NetRadiant Custom does not; add your own in **Help** > **Keyboard Shortcuts**. In the NetRadiant Custom and TrenchBroom profiles, every quick turn pivots on the grid point nearest the selection's centre while **Snap** is on, so a brush whose sides differ by an odd number of grid steps stays on the grid; it may move by up to half a step. Other profiles turn about the exact centre; **Customize Editor Gestures** changes this for any profile, and a custom component pivot always wins. Flips mirror about the exact centre, except in the TrenchBroom profile, which rounds it to half the grid while **Snap** is on. **Rotate Selection…** turns by any X, Y and Z angles about the selection centre, the world origin or your own pivot; see [Rotate and scale by exact values](manual/levels.md#rotate-and-scale-by-exact-values). |
| Align | **Transform** > **Align Left**, **Align Right**, **Align Top**, **Align Bottom**, **Centre Horizontally** and **Centre Vertically** line the selected objects up on the edge or centre of the whole selection, as the active 2D view shows it, as Hammer does. An entity moves with its brushes. |
| Shear | Turn on **Transform** > **Shear Tool** (<kbd>G</kbd> in the TrenchBroom profile) and drag the handle in the middle of a side of the selection in any 2D view: that side slides along itself and the opposite side stays put, slanting the selection, as TrenchBroom's shear tool does. On Quake-family maps the camera box's labelled faces become shear handles: a side face slides sideways, or up and down while you hold <kbd>Alt</kbd>, and the top or bottom slides anywhere across itself, snapped to the grid, with a dashed wire showing the result. On a Doom map the tool works in the 2D views, and turning it on with only the 3D view showing brings a 2D view back. <kbd>Escape</kbd> in a 2D view turns the tool off, and choosing an object tool replaces it. **Transform** > **Shear…** slants the selection about its centre by an angle you type. Texture lock follows **Texture Lock**; where the map's face format cannot slant textures, the tool shears without it and says so. |
| Resize | Drag the handles in a 2D view, or the labelled X, Y and Z handles in the 3D view. **Resize Selection…** takes exact sizes and the point that stays in place. **Scale Selection…** multiplies the size by factors, and a negative factor mirrors; see [Rotate and scale by exact values](manual/levels.md#rotate-and-scale-by-exact-values). |
| Cut with a plane | Turn on the **Clip Tool** (<kbd>X</kbd>), place or drag two or three points in any view, use <kbd>Tab</kbd> to choose sides, then <kbd>Enter</kbd> to apply the checked result. **Clip Selection…** accepts an axis plane or three exact XYZ points, with **Preview** before applying. |
| Hollow | **Hollow…** turns each selected brush into walls of the thickness you choose, one per face, overlapping at the edges. **Hollow Touching…** makes walls that meet without overlapping, and **Make Room** builds walls one grid step thick around the outside of each brush and removes it, so the brush becomes the room, as NetRadiant Custom does. See [Make a room with caulk and openings](manual/levels.md#make-a-room-with-caulk-and-openings). |
| Bevel brushes | **Bevel Brush…** (**Geometry**, **Tools > Brush** or the right-click menu) chamfers or rounds sharp edges (1–6 segments) and optionally slices 3+ edge corners on selected brushes, or only on the picked edges in **Edit Edges** mode, with an optional override material while preserving the map's brush dialect in one undo step. |
| Carve (CSG subtract) | **Carve** cuts the selected brushes out of every brush they overlap. The carving brushes stay selected, ready to delete; hidden brushes are left alone. |
| Intersect (CSG) | **Intersect** replaces the selected brushes with the one brush where they all overlap, as TrenchBroom does; each face keeps the texture of the face it came from. |
| Make detail | **Make Detail** stops brushes sealing the map or splitting its visibility: in Quake II and Quake III maps it sets each face's detail flag, and in Quake maps it moves the brushes into a `func_detail` for SlopMap2, as ericw-tools expects. **Make Structural** undoes it, taking only the selected brushes out of a `func_detail`. In the TrenchBroom profile (<kbd>Alt</kbd>+<kbd>S</kbd>) it also moves the selected brushes out of any brush entity to the world, into the open group or current layer, as TrenchBroom does; other flag-based tags stay as they are. |
| Drop to the floor | **Drop to Floor** moves the selected point entities straight down onto the brush or patch below, keeping each class's height above it. |
| Round to the grid | **Round Selection to Grid** rounds every brush vertex, patch control point and point-entity origin of the selection onto the grid on its own, as Radiant's Snap To Grid does, so off-grid shapes are cleaned up where they stand; brush entities round their brushes and keep their origin key. In **Edit Vertices**, **Edit Edges** or **Edit Faces** it rounds only the picked components. It is one undo step, follows **Lock Component UVs**, and leaves a brush the grid would collapse as it was, saying why. The NetRadiant Custom profile runs it with <kbd>Ctrl</kbd>+<kbd>G</kbd>; **Snap Selection to Grid** instead moves each object whole so its corner or origin lands on the grid. In Doom-format maps it snaps objects as **Snap Selection to Grid** does. |
| Merge brushes | **Merge Brushes…** previews their convex union and lets you choose where conflicting materials, mappings and flags come from. |
| Apply a texture | Select brushes or patches and choose **Apply Texture…**, or press <kbd>Enter</kbd> on a tile on the **Textures** tab. **Find and Replace Textures…** finds or swaps one texture across the map, the selection or the picked faces, and **Reveal Material** shows the selection's texture on the **Textures** tab; see [Find, replace and reveal textures](manual/levels.md#find-replace-and-reveal-textures). |
| Align textures | Edit a classic or Valve 220 face's shift, rotation and scale on the **Inspector** tab, or use the **Surfaces** tab. In Face mode, both targets use exactly the [picked face components](manual/levels.md#edit-surfaces-from-component-faces). In object mode, **Target** chooses the selection, patches included, or **Picked Faces**: the faces you pick in the camera with your profile's face-pick click, holding its add key to gather more, or else the face in the **Inspector**. **Adjust** shifts, rotates, scales, fits or centres in steps, adds or subtracts a Radiant **Scale step** (see [Step textures by Radiant increments](manual/levels.md#step-textures-by-radiant-increments)), and has one-click **Flip U** and **Flip V**, **Fit U** and **Fit V** (one repeat across that axis only), **Fit Width** and **Fit Height** (one repeat, keeping the texture's proportions), **Justify Left**, **Right**, **Top** and **Bottom**, **Natural** (the texture at its natural scale, square to the world, as Radiant's Natural does), **Align to Face** (the texture laid along the face's own slope), **Axial**, **2D View** and **Camera** under **Project texture** (see [Fit and project textures](manual/levels.md#fit-and-project-textures)), and **Reset** and **Radiant Reset** (see [Reset textures](manual/levels.md#reset-textures)). **Copy and Paste** carries one face's material, mapping and flags to others. **Surface Alignment…** gives a detailed preview, and **UV Editor…** drags one face's or patch's points over its texture (see [Edit texture coordinates in the UV Editor](manual/levels.md#edit-texture-coordinates-in-the-uv-editor)). To move or flip textures the way the camera shows them, see [Move and flip textures from the camera](manual/levels.md#move-and-flip-textures-from-the-camera). |
| Paint materials | Choose a material in the **Material** box above the views, set the camera tool to **Paint**, then click or drag across surfaces in the 3D view. Each stroke is one undo step. **Sample** picks up a surface's material instead. |
| Reshape a brush | Turn on **Edit Vertices**, **Edit Edges** or **Edit Faces** (**Geometry** or **Tools > Vertices**) to show corners, edge middles or face centres in the plan views and camera. Picks are shared between panes. In a plan view, click stacked handles, use the profile's add/toggle modifier or drag a selection band, then drag them or nudge them with your profile's **Nudge** keys (<kbd>Shift</kbd>: eight grid steps; see [Nudge the selection](manual/levels.md#nudge-the-selection)). The camera supports visible/X-ray picks and XYZ movement; see [camera components](manual/levels.md#move-components-in-the-camera). A corner moved onto another merges with it; **Undo** restores it. **Snap Vertices to Grid** rounds brush corners onto the grid. **Edit Brush Components…** provides exact numbers and a preview. |
| Make curves (Quake III) | **Add Patch…** (<kbd>Shift</kbd>+<kbd>P</kbd> in the NetRadiant Custom profile) creates a plane, cylinder, square cylinder, cone, classic cone, sphere, bevel or end cap fitted to the selection, its cylinders, cones and spheres true circles of as many spans as you choose, and can replace the selection; the **Shapes** tab draws them too, and **Patch Cylinder**, **Patch Sphere** and the other patch shape commands replace the selection with Radiant's own, or, as **Exact Patch Cylinder…**, **Exact Patch Cone…** and **Exact Patch Sphere…**, with the columns, rows and **Square** you choose. New patches are mapped as Radiant maps them: **Natural** on curves and **Cap Texture** on planes ([Add Radiant's patch shapes](manual/levels.md#add-radiants-patch-shapes)). **Edit Patch Control Points…**, **Stitch Patches…**, **Split Patch Rows**, **Split Patch Columns**, **Merge Patches** and **Cap Patch…** reshape, split, join and close patches, with Radiant's bevel, end cap and cylinder seams among the caps, **Convert Selection to Patches** turns brushes or picked faces into flat patches, **Deform Patch…** roughens them from a repeatable seed ([Cap, convert and deform patches](manual/levels.md#cap-convert-and-deform-patches)), and **Edit Vertices** drags their control points in the plan views and camera. The **Patch Rows and Columns** commands, also in the patch editor, insert, add or delete rows and columns without changing the surface, **Transpose**, **Re-disperse** and **Smooth** them, as Radiant's Patch menu does, and **Thicken Patch…** gives patches a back and walls along their open edges, as NetRadiant Custom does. |
| Link entities | Pick the source objects first and the destination last, then choose **Connect Entities**. NRC requires exactly two objects; see the connection rules below. |
| Replace key values | **Edit** > **Replace Key Values…**, or the search button on the **Inspector**'s **Properties** section, finds a value of one key across the map's entities (or the selected ones) and replaces it: the whole value, or with **Match the whole value** off, every occurrence, such as a name's prefix. It counts the matches as you type, and the change is one undo step. |
| Colour lights and entities | Select lights or other entities, or brushes of a brush entity, and choose **Set Entity Colour…** (**Edit** > **Keys**, the right-click menu, or <kbd>K</kbd> in the NetRadiant Custom and NetRadiant profiles). The picker opens on the colour of the entity you picked last, or on the colour you chose last, and the choice is written to the `_color` key of every one of those entities as one undo step. A key already written as 0-255 stays 0-255; a new one is written as 0-1 fractions. **Normalise Entity Colour** scales the last-picked entity's colour so its brightest channel is 1 (black becomes white) and sets it on all of them, as NetRadiant Custom does. World brushes and hidden entities are left alone, and a locked entity refuses the change. |
| Reuse a group of objects | **Export Selection as Prefab…** or **Save Selection…** on the **Prefabs** tab saves a `.vprefab` file, and the tab lists it at once with those in the project and the open package. **Insert Prefab…** places one with a preview, or drag one from the tab onto a 2D view to place it where you drop it. **Replace Selection with Prefab…** puts one where the selection stands, its anchor at the selection's bottom centre, and removes the selection, as one undo step. |

TB and NRC duplicate at the original position by default. SlopStudio Default
moves copies one grid step right and down in the active plan. Change this per
profile in **Customize Gestures…** > **Editing** > **Nudge duplicated objects one
grid step right and down**. A command invoked from the camera uses the last active
plan's axes. **Profile default** restores the profile's own placement.

Held NRC surface-transfer gestures retain the surfaces under the original
camera view while their material preview changes. Picking at face edges follows
the same rule for the initial and subsequent hits, including surfaces cut by
the camera's near plane. Release commits the stroke as one undo step; **Cancel
Stroke** discards the full preview.

The NRC profile enables duplicate commands only in object mode; leave the
vertex, edge or face tool first. A duplicate remains one undo step. **Repeat**
uses its recorded offset even if you subsequently change the preference, and a
pending placement rejects changes to that preference before publication.

**Connect Entities** uses the order you pick objects. In the NRC profile
(**Ctrl+K**), select exactly two objects with different entity owners. Brushes
and patches use their owner, including worldspawn. The source's existing `target`
value takes priority and becomes the destination's `targetname`, even if that
replaces an existing name. Otherwise the destination's name is reused; if both
are empty, a name based on its classname is allocated against the map's names
and target references. Names preserve case and whitespace. Link display and source/target navigation
use exact native property keys, so differently cased custom keys cannot mask a
real connection. Other profiles keep
multi-source connections: the last distinct entity is the destination, its name
takes priority, and worldspawn is excluded.

**KillConnect Entities** (NRC: **Shift+K**) uses the same two-object rules with
`killtarget` instead of `target`. It leaves the source's ordinary target intact.
The action requires a Quake, Nexuiz or Xonotic game context. The current project's
game wins, then its selected installation, then the map's built-in game evidence;
Quake II, Quake III and Doom contexts disable it. Both commands are in **Edit**,
the level **Tools** tab, the context menu and command search. Inspect existing
connections before changing a destination name: other references are retained.

Each changed connection is one undo step. A redundant NRC connection succeeds
without adding history. Selection remains unchanged. Locked records and open
group boundaries are respected; linked groups share ordinary properties
while protected values stay local to their group. Preparation runs with cancellable
progress and rejects a pending result if the map, selection, profile or game
changes. Native-input and cross-platform acceptance remain **Partial**.

**Duplicate, Make Unique** (NRC: **Shift+Space**) copies selected objects into new
entity owners. Selecting part of a brush entity copies its properties and only
the selected brushes or patches; world brushes keep worldspawn as their owner.
Copied `targetname`, `target`, `killtarget` and numbered `target` properties are
renamed together using unused numeric suffixes. For example, a copied `gate`
target and its trigger both become `gate1` when that name is free. Outgoing
references are renamed too, even when their destination is outside the selection;
review those connections after copying. Other properties keep their values.
This command uses the same nudge preference, requires object mode and a Quake-family
text map, and has one undo step. **Repeat** allocates fresh names each time.

For repeated steps, columns or props, set **Copies** in **Duplicate with Offset…** to 1–256 additional copies.
With an X offset of 64, the first copy moves 64 units from the source, the second 128, and the third 192.
The preview shows every copy; **Place** selects them all in one undo step. Copies preserve their owners, textures and
scene memberships. The same workflow copies Doom/Hexen/UDMF things. UDMF copies retain fractional XYZ positions,
comments and unknown thing properties; geometry duplication is unavailable. Entity target
names retain ordinary duplicate behaviour. Use **Duplicate, Make Unique** for
NRC-style names, or **Insert Prefab…** for reusable assemblies. Automation can
combine `map duplicate --make-unique --copies N` with an explicit offset.
An invalid copy or cancellation leaves the entire map unchanged.

**Texture Lock** (on by default) keeps textures fixed to faces as you move, rotate and flip; **Texture Scale Lock**
stretches them when you resize. When exact locking needs explicit texture axes, the edit is refused unless **Allow Valve
220 Conversion** is ticked, which converts every classic face in the map in the same undo step. Your compiler must
support Valve 220.

<details>
<summary>Edits the editor refuses to protect your file</summary>

SlopStudio rewrites only the lines you change, so the rest of the file stays byte for byte. It refuses an edit it
cannot write back safely:

- deleting or copying an object whose brace shares a line with other text;
- changing a texture on a line that holds more than one face, or a texture name the map's syntax would split;
- moving, rotating, flipping, resizing or copying a brush that writes two faces on one line (clip, hollow and carve
  refuse it too);
- a number edit on a face whose numbers continue onto the next line.

A key whose value is written on the next line keeps its old value when you save.

</details>

#### Move the selection with the Translate tool

Use **Translate** on the tool bar, or **Translate Tool** in **Edit** > **Manipulators**, the **Transform** menu above
the views, the **Tools** tab or command search, to move whole brushes, patches and entities along one axis at a time,
as NetRadiant Custom's Translate tool does. Quake-family maps only. The NetRadiant Custom profile gives it
<kbd>W</kbd>; in mouse look <kbd>W</kbd> still moves the camera. Choose it again to go back to **Select**.

1. Select the objects. A manipulator appears on them in every plan view and in the camera: red **X**, green **Y**
   and blue **Z** arrows, a square, and the pivot point at the centre. An arrow that points straight at you is left
   out.
2. Drag an arrow to move along that axis, or drag the square to move across the view. The selection is shown where
   it will land; the status line gives the offset.
3. Release to apply the move as one undo step, or press <kbd>Escape</kbd> to cancel it.

While you drag, the move snaps to the grid when **Snap** is on. Hold <kbd>Shift</kbd> on the square to keep only the
main direction, and hold <kbd>Ctrl</kbd> to land the side of the selection's box nearest a grid line on it instead,
even with **Snap** off. The move follows **Texture Lock**, and a hidden or locked object in the selection, or one
outside the open group, hides the manipulator; the status line says why when you choose the tool. **Translate**
replaces the resize handles, as it does in NetRadiant Custom.

The pivot is shared by every view. It starts at the centre of the selection and follows it. To place it:

- drag the pivot point: each direction you move it lands on the box's minimum, centre or maximum, or on the grid,
  whichever is nearest (with **Snap** off it moves freely; <kbd>Ctrl</kbd> snaps it anyway);
- click the pivot point to keep it where it is while the selection changes, and click it again to let it follow
  the selection;
- or type it in **Set Object Pivot…**.

A placed pivot is drawn filled and ringed, and moves with the selection when you translate it. **Reset Object Pivot**
lets it follow the selection again. Placing the pivot never changes the map. Arrow-key nudges still move the
selection one grid step; see [Nudge the selection](manual/levels.md#nudge-the-selection).

To make the same move from a script, give `map move` several `--object` values, `--to` with an optional `--pivot`, or
`--snap grid` or `--snap bounds` with `--grid`; see [the command line](manual/cli.md).

Another tool's mode, such as **Clip** or the vertex tools, replaces **Translate**; when that mode ends you are back on
**Select**, as in NetRadiant Custom.

#### Turn the selection with the Rotate tool

Use **Rotate** on the tool bar, or **Rotate Tool** in **Edit** > **Manipulators**, the **Transform** menu above the
views, the **Tools** tab or command search, to turn whole brushes, patches and entities by dragging, as NetRadiant
Custom's Rotate tool and TrenchBroom's Rotate Tool do. Quake-family maps only. The NetRadiant Custom and TrenchBroom
profiles give it <kbd>R</kbd>. Choose it again to go back to **Select**.

1. Select the objects. A manipulator appears on them in every plan view and in the camera: red **X**, green **Y**
   and blue **Z** rings, an outer ring, a dotted sphere inside the rings and the pivot point at the centre. A ring
   you would see face-on is left out, because the outer ring does its job; in a plan view the other two rings show
   edge-on as lines. The TrenchBroom profile has no sphere, as TrenchBroom's rotate handle has none.
2. Drag a ring to turn about that axis, drag the outer ring to turn in the view (about your line of sight), or drag
   anywhere inside the rings to turn freely, like a trackball. A dashed wire shows where the selection will end up,
   and the status line gives the angle.
3. Release to apply the turn as one undo step, or press <kbd>Escape</kbd> to cancel it.

While **Snap** is on, a ring turns by the rotation step (15° unless you change **Rotation step** in **Component
Manipulator Options…**); with **Snap** off it turns freely. Hold <kbd>Shift</kbd> to snap any turn, the free one
included, to 15°. The turn uses the same rotation as **Rotate Selection…**: a turn about X, Y or Z is one plain turn,
and any other turn is applied as X, then Y, then Z turns about the pivot. It follows **Texture Lock** and **Allow
Valve 220 Conversion**: a turn whose locked textures the map's texture format cannot hold is refused, with the
reason in the status line, unless the conversion is allowed. A hidden or locked object in the selection, or one outside the
open group, hides the manipulator.

The pivot is the same one **Translate** uses: drag or click the pivot point, or use **Set Object Pivot…** and
**Reset Object Pivot**, as described above. A placed pivot stays where it is when the selection turns. Inside the
rings a click starts a free turn rather than a selection, as in NetRadiant Custom, so choose **Select**, or click
outside the rings, to pick other objects. Under the TrenchBroom profile there is no free turn: a click or drag inside
the rings selects and moves objects as **Select** does. **A drag inside the Rotate tool's rings turns the selection
freely** on the **Editing** tab of **Controls** > **Customize Gestures…** changes this for your profile; see
[Editor profiles](manual/editor-profiles.md). Keyboard users can turn the selection with **Rotate Selection…** and the quarter turns.

To make the same turn from a script, give `map rotate` `--around x,y,z` (or `--axis`) with `--degrees`, and
optionally `--pivot`, `--angle-step` or `--context`; see [the command line](manual/cli.md).

#### Scale the selection with the Scale tool

Use **Scale** on the tool bar, or **Scale Tool** in **Edit** > **Manipulators**, the **Transform** menu above the
views, the **Tools** tab or command search, to size whole brushes, patches and entities by dragging, as NetRadiant
Custom's Scale tool and TrenchBroom's Scale Tool do. Quake-family maps only. The TrenchBroom profile gives it
<kbd>T</kbd>; NetRadiant Custom has no key for it, and you can give it one in **Help** > **Keyboard Shortcuts**.
Choose it again to go back to **Select**.

1. Select the objects. Two kinds of handle appear. In every plan view and in the camera, NetRadiant Custom's
   manipulator sits on the pivot: red **X**, green **Y** and blue **Z** handles ending in squares, a dashed square
   and the pivot point. The box round the selection keeps its resize handles, and in the camera it also gains
   TrenchBroom's edge handles (diamonds) and corner handles (discs) beside the labelled faces.
2. Drag an axis handle to scale along that axis, or the square to scale across the view. The side of the box
   farther from the pivot follows the pointer. A dashed wire shows the result, and the status line gives the
   factors and the new size.
3. Or drag a box handle: a face moves that side, an edge or a corner in the camera moves along its diagonal, so the
   sides it moves keep their proportions.
4. Release to apply the change as one undo step, or press <kbd>Escape</kbd> to cancel it.

While you drag an axis handle or the square:

- the travel snaps to the grid while **Snap** is on;
- <kbd>Shift</kbd> scales the axes equally: an axis handle scales all three, and the square scales the view's two
  axes by whichever changes most;
- <kbd>Ctrl</kbd> lands the new size on the grid, even with **Snap** off.

While you drag a box handle, under any tool:

- <kbd>Shift</kbd> keeps the proportions: the other axes of the view (in a plan view) or of the box (in the camera)
  grow or shrink with the side you drag, and a plan view's corner stays on its diagonal;
- <kbd>Alt</kbd> resizes about the centre, so the opposite side moves the other way.

The keys work as soon as you press them, during the drag. A size never shrinks below the grid, or 1 unit with
**Snap** off. The Scale tool scales about the shared pivot (see the Translate tool above for placing it) and follows
**Texture Scale Lock**; box handles keep the opposite side, or with <kbd>Alt</kbd> the centre, in place. Where a box
handle and the manipulator overlap, the box handle wins. A hidden or locked object in the selection, or one outside
the open group, hides the manipulator. Point entities alone have no size to scale; the status line says so and
suggests moving them instead. Keyboard users can use **Resize Selection…** and **Scale Selection…**.

**Rotate or Scale Tool**, after NetRadiant Custom's command of that name, switches to **Scale** from **Rotate** and
to **Rotate** from anything else, so one key can alternate between the two. In a vertex, edge or face mode it
switches between **Rotate Components** and **Scale Components** instead. No profile gives it a key.

To make the same change from a script, give `map resize` `--drag N` with `--axis x|y|z` or `--view top|front|side`,
and optionally `--equal`, `--grid`, `--size-grid`, `--pivot` or `--context`; see [the command line](manual/cli.md).

#### Transform the selection with the Transform tool

Use **Transform** on the tool bar, or **Transform Tool** in **Edit** > **Manipulators**, the **Transform** menu above
the views, the **Tools** tab or command search, to skew, turn, move and scale whole brushes, patches and entities by
their box, as NetRadiant Custom's Transform tool does. Quake-family maps only. Choose it again to go back to
**Select**. **Select or Transform Tool**, NetRadiant Custom's <kbd>Q</kbd>, switches to **Transform** from
**Select** and back to **Select** from any other tool; in a vertex, edge or face mode it switches between **Move
Components** and **Shear Components** instead. Only the NetRadiant Custom profile gives it a key.

1. Select the objects. In a plan view the manipulator is the selection's box: its sides are lines, its corners are
   squares, and the pivot point sits at the centre. In the camera the lines run round the middle of the box in all
   three directions, with a square at each of their corners.
2. Drag a line to skew: that side slides along itself while the opposite side stays put. Drag a corner to turn the
   selection about the opposite corner. Drag inside the box to move it, or drag just outside a side, or outside a
   corner, to scale along that axis, or both, while the opposite side stays put. A click further out selects as
   **Select** does. Around the centre of the box a drag always moves it, at any text size; when the box is very small
   on screen its lines and corners give way, so zoom in to skew or turn it.
3. A dashed wire shows where a skew, turn or scale will take the selection, and a move shows the selection itself.
   The status line names the drag, its amount and the point it works about. Release to apply it as one undo step,
   or press <kbd>Escape</kbd> to cancel it.

While **Snap** is on, a skew and a move follow the grid, a turn follows the rotation step (15° unless you change it
in **Component Manipulator Options…**) and a scale's travel follows the grid. Hold <kbd>Shift</kbd> to keep a move
to its main direction, to snap a turn to 15° or to keep a scale's proportions; hold <kbd>Ctrl</kbd> to land a move's
box or a scale's size on the grid. In the camera a move slides along the floor; hold <kbd>Alt</kbd> to lift or
lower it instead.

The pivot is the one the other manipulators share (see the Translate tool above). While it follows the selection,
each drag works about the side or corner opposite the one you drag, as in NetRadiant Custom; once you place it,
every skew, turn and scale works about it instead. A skew follows **Texture Lock**, shearing without it where the
map's face format cannot slant textures; a turn follows **Texture Lock** and **Allow Valve 220 Conversion**; a scale
follows **Texture Scale Lock**. A hidden or locked object in the selection, or one outside the open group, hides
the manipulator. **Transform** replaces the resize handles and the **Shear Tool**, and keyboard users can use
**Shear…**, **Rotate Selection…**, **Scale Selection…** and **Move Selection…**.

To make the same edits from a script, slide a side with `map shear` `--side` and `--offset`, and turn, scale or move
with `map rotate --around`, `map resize --factors` and `map move`, each with `--pivot`; see [the command
line](manual/cli.md#slant-a-selection-as-the-shear-and-transform-tools-do).

#### Drag brush planes and build from faces

In the NetRadiant Custom and GtkRadiant profiles, **Select** drags brush planes as Radiant's drag tool does. Quake-family
maps only.

1. Select brushes, or a brush entity.
2. In a 2D view, press over empty space beside the selection and drag. The planes of the selected brushes that face
   the point you pressed, and are seen most nearly edge-on, follow the pointer. Press beyond a corner to take both
   sides there. A sloped face moves out along its own slope, so a wedge grows rather than stretches. A plane of
   another selected brush lying against a dragged one moves with it, so touching brushes stay touching.
3. A dashed wire shows the result and the status line names the planes and the distance. Release to apply it as one
   undo step, or press <kbd>Escape</kbd> to cancel it.

While **Snap** is on the drag follows the grid. A drag that would make a face vanish stops at the furthest grid step
that keeps every face, and the status line says so. Textures stay where they lie in the world, as in NetRadiant
Custom. When no plane faces the press point, for example with only point entities selected, the drag resizes the
selection's box instead.

The NetRadiant Custom profile adds its modifier drags:

| To | Do this |
| --- | --- |
| Drag corners in a 2D view | Hold <kbd>Alt</kbd> and drag from a corner of a selected brush: every corner stacked under the pointer moves. Away from any corner, the corners of the plane under the pointer, or behind the nearest edge, move instead. |
| Drag one plane in the camera | Hold <kbd>Alt</kbd> and drag a face of a selected brush, or just beside it: that plane moves along its own normal, with the planes lying on it, either way round, on the other selected brushes. Press <kbd>Alt</kbd> after you start dragging the selection to lift or lower it instead. |
| Extrude faces | Hold <kbd>Ctrl</kbd>+<kbd>Alt</kbd> and drag the face under the pointer, in a 2D view or the camera. Pull it out to make a new brush from it, or push it in to split a slab off; the selected brushes' faces on the same plane go too. The extrusion follows **Texture Lock**. |

**Customize Editor Gestures** sets these for any profile: **Drag the brush planes facing the pointer** under
**Empty-space drag with selection**, and the keys for the vertex, plane and extrude drags in the 2D views and the
camera. A hidden or locked brush in the selection, one outside the open group, or a vertex, edge or face mode refuses
the drag with the reason.

**Build** on the tool bar, or **Build Tool** in **Edit** > **Manipulators**, the **Transform** menu above the views,
the **Tools** tab or command search (<kbd>B</kbd> in the NetRadiant Custom profile), builds from the selection, after
NetRadiant Custom's Build tool. Choose it again to go back to **Select**.

- Drag a face of a selected brush, or just beside it, in a 2D view or the camera: pull it out to extrude a new brush,
  or push it in to split a slab off, as <kbd>Ctrl</kbd>+<kbd>Alt</kbd> does above.
- Hold <kbd>Shift</kbd> and drag from the selection to lay copies of it end to end along the main direction of the
  drag, each one box length on, as many as the drag covers (up to 64). Dashed boxes show them. Release to add them as
  one undo step. The last copy stays selected, so **Repeat Last Commands** carries the chain on from it.
- A click without a drag selects what is under the pointer, as **Select** does. <kbd>Escape</kbd> cancels a drag.

To make the same edits from a script, use `map drag-planes`, and `map duplicate` with `--delta` and `--copies` for a
chain; see [the command line](manual/cli.md#drag-brush-planes-as-the-select-and-build-tools-do).

#### Nudge the selection

Use the **Nudge** commands to move the selection one grid step at a time. They are in **Edit** > **Nudge**, the
**Tools** tab and command search:

| Command | In a plan view | In the camera |
| --- | --- | --- |
| **Nudge Left**, **Nudge Right** | Left or right across the view | Along the camera's right axis, snapped to the nearest world axis |
| **Nudge Forward**, **Nudge Back** | Up or down the view | Along the horizontal world axis nearest the camera's view |
| **Nudge Depth Up**, **Nudge Depth Down** | Towards or away from you: Z in the top view, Y in the front view, X in the side view | Up or down world Z |
| **Nudge Up Along Z**, **Nudge Down Along Z** | Up or down world Z | Up or down world Z |

The keys come from your editor profile:

- **TrenchBroom**: the arrow keys, and <kbd>Page Up</kbd> and <kbd>Page Down</kbd> for depth, as TrenchBroom has them.
  In the single 3D layout the arrows nudge the camera's way, so you do not need to switch to a 2D view first.
- **NetRadiant Custom**, **GtkRadiant 1.6** and the other Radiant-family profiles, DoomEdit included, whose arrows
  drive the camera: <kbd>Alt</kbd>+arrow keys, and the keypad's <kbd>+</kbd> and <kbd>-</kbd> along world Z. From
  the camera they use the plan view you used last, as NetRadiant Custom does, and they come before **Go Back**,
  **Go Forward** and view zoom while a view has focus.
- **SlopStudio Default** and the other profiles: the arrow keys in the plan views. The default orbiting camera keeps
  the arrows for turning and panning, and so does any camera that flies or drives with them.

<kbd>Shift</kbd> with a nudge key moves eight grid steps, unless your profile gives that key another command, such
as the Radiant profiles' texture shifts. With nothing to nudge, the arrows pan the plan view as before. Give the
commands your own keys in **Help** > **Keyboard Shortcuts**.

A nudge moves the first of these that is active:

1. the sweep destination, while the **Sweep Tool** is on;
2. the shared component pivot, while **Rotate Components** or **Move Component Pivot** is chosen (this does not
   change the map, and **Reset Component Pivot** puts it back);
3. the picked vertices, edges, faces or patch points, and faces picked by **Select Textured**, in **Edit Vertices**,
   **Edit Edges** or **Edit Faces**;
4. the selected objects.

Each nudge of the map is one undo step. It follows **Texture Lock** for objects and **Lock Component UVs** for
components, and a locked object, or one outside the open group, refuses it with the reason. Split and
extrusion nudges stay in a plan view's plane. Doom maps nudge along X and Y only: there <kbd>Page Up</kbd> and
<kbd>Page Down</kbd> still raise and lower the selected sectors' floors, in the TrenchBroom profile too.

To nudge from a script, use `map nudge`, which resolves the same directions for a plan view or a camera; see
[the command line](manual/cli.md).

#### Copy and move in one step

Use the **Duplicate and Move** commands to copy the selection and move the copies one grid step, as one undo step.
They are in **Edit** > **Duplicate and Move**, the **Tools** tab and command search. **Duplicate and Move Left**,
**Right**, **Forward**, **Back**, **Depth Up** and **Depth Down** move the copies the way the matching nudge moves the
selection: across or up the plan view, along its depth axis, or along the camera's nearest axes. The copies are
selected afterwards, so pressing the key again copies the copies; **Repeat Last Commands** replays the copy and its
offset too.

- **TrenchBroom**: <kbd>Ctrl</kbd>+arrow keys, and <kbd>Ctrl</kbd>+<kbd>Page Up</kbd> and
  <kbd>Ctrl</kbd>+<kbd>Page Down</kbd> for depth, as TrenchBroom has them. The views take these keys only while a copy
  can be made: with nothing selected, <kbd>Ctrl</kbd>+arrow keys still pan a plan view, and on a Doom map
  <kbd>Ctrl</kbd>+<kbd>Page Up</kbd> and <kbd>Ctrl</kbd>+<kbd>Page Down</kbd> still raise and lower ceilings.
- The other profiles give them no keys. Add your own in **Help** > **Keyboard Shortcuts**.

The commands copy whole objects, so they are off in **Edit Vertices**, **Edit Edges** and **Edit Faces** and while the
**Sweep Tool** is on. They follow **Texture Lock** and the open group, and a locked object refuses them with the reason.
Doom maps copy things only, along X and Y. To copy and move from a script, add `--duplicate` to `map nudge`; see
[the command line](manual/cli.md).

#### Turn and flip from the view

Use the view-relative turns and flips to turn the selection a quarter turn, or mirror it, about the axes of the view you
work in. They are in **Edit** > **Transform**, the **Transform** menu above the views, the **Tools** tab and command
search:

| Command | In a plan view | In the camera |
| --- | --- | --- |
| **Roll Clockwise**, **Roll Counter-clockwise** | About the view's vertical axis: Y in the top view, Z in the front and side views | About the horizontal world axis nearest the camera's view |
| **Rotate 90° Right**, **Rotate 90° Left** (yaw) | About the axis that points at you, clockwise or counter-clockwise as the view shows it | About world Z, as seen from above |
| **Pitch Clockwise**, **Pitch Counter-clockwise** | About the view's horizontal axis | About the camera's right axis, snapped to the nearest world axis |
| **Flip Horizontal** | Left to right across the view | Along the camera's right axis, snapped to the nearest world axis |
| **Flip Vertical** | Top to bottom | Along world Z |

Clockwise means as you see it looking along the axis: forward for **Roll**, to the right for **Pitch**. The commands
use the view that has focus or that you used last; from the menus and command search, that is the last view you
clicked in. In the single 3D layout they always follow the camera. The NetRadiant Custom and other Radiant-family
profiles keep the last plan view's axes from the camera, as their nudges do.

The keys come from your editor profile:

- **TrenchBroom**: <kbd>Alt</kbd>+<kbd>Up</kbd> and <kbd>Alt</kbd>+<kbd>Down</kbd> roll,
  <kbd>Alt</kbd>+<kbd>Left</kbd> and <kbd>Alt</kbd>+<kbd>Right</kbd> yaw, <kbd>Alt</kbd>+<kbd>Page Up</kbd> and
  <kbd>Alt</kbd>+<kbd>Page Down</kbd> pitch, <kbd>Ctrl</kbd>+<kbd>F</kbd> flips horizontally and
  <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>F</kbd> vertically, as TrenchBroom has them. The views take these keys only while
  the command can act; elsewhere, or with nothing selected, <kbd>Alt</kbd>+<kbd>Left</kbd> and
  <kbd>Alt</kbd>+<kbd>Right</kbd> still go back and forward and <kbd>Ctrl</kbd>+<kbd>F</kbd> still finds.
- **Hammer** and **J.A.C.K.**: <kbd>Ctrl</kbd>+<kbd>L</kbd> flips horizontally and <kbd>Ctrl</kbd>+<kbd>I</kbd>
  vertically. **J.A.C.K.** also turns with <kbd>Ctrl</kbd>+<kbd>R</kbd> (**Rotate 90° Left**) and
  <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>R</kbd> (**Rotate 90° Right**).
- The other profiles give them no keys, and only TrenchBroom binds **Roll** and **Pitch**. Add your own in **Help** >
  **Keyboard Shortcuts**.

A turn rotates the first of these that is active:

1. the sweep destination, while the **Sweep Tool** is on, by the rotation step of the component gizmo (15° unless you
   change it), as TrenchBroom turns its sweep cap by the grid angle;
2. the picked vertices, edges, faces or patch points, in **Edit Vertices**, **Edit Edges** or **Edit Faces**;
3. the selected objects.

Flips wait until you create or cancel the sweep. Each turn or flip of the map is one undo step that follows
**Texture Lock**, and a locked object, or one outside the open group, refuses it with the reason. Turns pivot as quick
turns do in your profile: on the grid point nearest the selection's centre in the TrenchBroom and NetRadiant Custom
profiles while **Snap** is on. The TrenchBroom profile flips about the centre rounded to half the grid, so a selection
that sits on the grid flips in place; set either policy for any profile in **Customize Editor Gestures** >
**Editing**. A custom component pivot always wins. Doom maps take **Rotate 90°** and the flips from the top view, but
not **Roll** or **Pitch**, which would tip the map out of its plane.

To turn or flip from a script, use `map view-transform`, which resolves the same axes for a plan view or a camera;
see [the command line](manual/cli.md).

#### Rotate and scale by exact values

Use **Rotate Selection…** and **Scale Selection…** (the **Edit** menu, the **Transform** menu above the views, the
right-click menu's **Transform** submenu, the **Tools** tab or command search) to type exact values, as NetRadiant Custom's **Arbitrary
Rotation** and **Arbitrary Scale** windows do. In the NetRadiant Custom profile they open with <kbd>Shift</kbd>+<kbd>R</kbd>
and <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>S</kbd>; **Save Map As** keeps <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>S</kbd>, so
the keys do not clash. Other profiles give them no keys; add your own in **Help** > **Keyboard Shortcuts**.

1. Select the objects.
2. Open the window. **Rotate Selection…** takes **About X**, **About Y** and **About Z** angles in degrees and turns the
   selection about X, then Y, then Z, following the right-hand rule. It opens with 45° about the axis of the plan view
   you used last. **Scale Selection…** takes **X factor**, **Y factor** and **Z factor**: 2 doubles the size along that
   axis, 0.5 halves it, and a negative factor mirrors the selection along it. Brush faces and patches still face
   outward after a mirror, and entity and Doom thing headings reflect as **Flip** does.
3. Choose the **Pivot**: the **Selection centre**, the **World origin**, or **Custom coordinates** that you type.
4. Check the preview. **Lock textures to faces** (rotation) and **Stretch textures with the selection** (scale, the
   **Texture Scale Lock** setting) start from your settings; **Allow Valve 220 conversion** lets a locked texture that
   classic faces cannot hold convert the map's classic faces, keeping how they look.
5. Choose **Apply** to make the change and keep the window open, or **OK** to make it and close the window.

The windows do not block the rest of the studio. After **Apply**, and whenever you change the selection or the map, the
preview rebuilds from the current selection, so pressing **Apply** again turns or scales by the same amount once more.
Each **Apply** is one undo step, and **Repeat Transforms** repeats the whole X, Y and Z turn or the factors. A locked
object, or one outside the open group, refuses the change with the reason, and hidden objects stay where they are. Doom
maps turn about Z only and scale in the top view, so their other fields are off. In **Edit Vertices**, **Edit Edges** or
**Edit Faces** the windows turn or scale the picked components instead, about the pivot you choose or your component
pivot, following **Lock Component UVs** rather than the texture options; with nothing picked they wait and say why.

To do the same from a script, use `map rotate --euler x,y,z` or `map resize --factors x,y,z` with an optional
`--pivot`; see [the command line](manual/cli.md). This workflow is **Partial**: it is tested in offscreen and command-line
checks, not yet with native input on macOS or Linux or in long real-project sessions.

#### Repeat object commands

Use **Edit > Repeat > Repeat Last Commands**, **Tools > Transform**, or the command
palette to replay your recorded object moves, rotations, resizing, shears, mirrors
and ordinary duplications on the current selection. The TrenchBroom profile uses
**Ctrl+R**; **Ctrl+Shift+R** clears the sequence. The NetRadiant Custom profile
gives **Ctrl+R** to **Repeat Transforms** instead (see below). Other profiles leave
these keys unassigned so their existing compiler and editor bindings stay available.

Consecutive commands form a sequence. Changing the selection keeps it available
to repeat, but your next new transform or duplication starts a new sequence.
World pivots and transform origins stay where they were recorded; selecting a
different object does not recentre them. Replay uses the current **Texture Lock**
setting. It affects whole objects, including when component mode is active.

Each replay is one undo step, with progress and cancellation. Clear leaves the map
and its undo history intact; Undo and Redo also clear the repeat sequence. Save As
retains it, while reopening starts a new sequence. Component edits, textures, CSG,
clipping, snapping, prefab insertion and arrays with multiple copies are not
recorded. **Copy Repeat Recipe** exports JSON for the
[`map repeat` CLI workflow](LEVEL_REPEAT.md#automation-and-studio-integration).
This workflow is **Partial**, pending wider real-project and native acceptance.

#### Repeat the last transforms

Use **Repeat Transforms** (**Edit** > **Repeat**, **Tools** > **Transform**, or <kbd>Ctrl</kbd>+<kbd>R</kbd> in the
NetRadiant Custom profile) to build an array the way NetRadiant Custom does. SlopStudio remembers the last move,
rotation, scale (a resize or mirror) and shear you made, each kept until you make another of its kind, whether on
whole objects or on picked vertices, edges and faces. With objects selected, **Repeat Transforms** copies them where
they stand, then scales, shears and turns the copies about their centre and moves them, as one undo step. The copies
stay selected, so each press adds the next step of the array. In **Edit Vertices**, **Edit Edges** or **Edit Faces**
it transforms the picked components instead, about their centre or your component pivot, without copying.

The recorded transforms stay when you change the selection or undo; the status bar shows what was repeated, and the
**History** panel names it. **Reset Repeat Transforms** forgets them without changing the map. Snapping, duplicates and
repeats themselves record nothing. **Repeat Transforms** works on Quake-family maps; on a Doom map, use **Repeat Last
Commands**. To repeat transforms from a script, use `map repeat-transforms`; see [the command line](manual/cli.md). This
workflow is **Partial**: it is tested in offscreen and command-line checks, not yet in long real-project sessions.

#### Clip brushes across views

**Clip Tool** shares its numbered points between every plan and camera view.
Two points define a plane along the originating plan's hidden axis. Most camera
profiles use a vertical plane, with a horizontal fallback for a vertical line.
The NetRadiant Custom profile uses the camera policy described below. A third
point defines a sloped plane. Drag a numbered point to adjust it; switching
panes, projections or layouts preserves the plane. **Backspace** removes the
last point; **Escape** cancels a point drag, then leaves clipping.

New camera points land on visible brush faces. Grid snapping stays on the
face; near a boundary that falls outside the grid, the actual face hit is kept.
By default, double-click a brush face to use its exact source plane;
**Alt+double-click** always provides this action. Plan views snap the
two visible coordinates and preserve the point's hidden coordinate.
**Clip Selection… > Three points** provides labelled XYZ fields for numeric
and keyboard editing; **Preview** closes the dialog and shows the draft.

In the NRC profile, placing the second camera point chooses the dominant view
axis. A segment parallel to that axis uses the points' projected screen direction
to find a usable plane. If the plane would only touch an axial outer face of the
selection, its extrusion changes to cut into the brush. The chosen axis and sign
are stored with the actual points and shared by every view; simply moving the
camera never rotates an established plane. Dragging a point can repair a parallel
or outer-face plane. Cancelling the drag restores both the point and its plane.

**Controls > Customize Gestures… > 3D Camera** exposes **Two-point clip plane
follows the camera with outer-face correction** (`camera.clipViewAxis`). It is
on by default only for NRC; other profiles retain their previous behaviour.
The setting can be changed or exported with the other per-profile gestures.
Three real points and exact face matching are independent of this policy.
Overlapping points along the viewing ray need a sideways move or a third point.

For NRC camera point movement, press a numbered point without modifiers, then
hold **Shift** to move along the strongest XY axis or **Alt** to move along Z.
**Alt+Shift** stays vertical. Movement snaps relative to the point's starting
position, preserving any off-grid offset; exact half-grid ties round to the
nearest even grid step. The press anchor stays fixed when changing modifiers.
Hold **Ctrl**, including Ctrl+Shift or Ctrl+Alt, to return to visible brush-face
snapping. Releasing Shift/Alt also returns to surface picking; a miss retains
the previous point. The movement axis and any refusal appear in the readout.

The same **Customize Gestures… > 3D Camera** form offers **Clip-point movement**
(`camera.clipDragStyle`): `world` is NRC's default, `view` uses the axial plane
nearest the camera view with Alt along its depth axis, and `surface` keeps
surface-only dragging. Other profiles default to `surface`. This setting is
independent of the two-point plane policy. Start a drag without modifiers;
modified initial presses retain the profile's other selection/navigation roles.
SlopStudio's plain first-point drag can still add a second point; modified
movement instead moves the current point. Wider scene-edge/vertex/patch snapping
remains incomplete. **Clip Selection…** supplies numeric XYZ alternatives.
Cancelling, changing the view/grid/profile, or replacing the shared plane
discards an unfinished point drag. Applying the checked cut creates one undo step.

**Tab** cycles back, front and both. **Ctrl+Enter** flips the side;
**Shift+Enter** splits into both pieces. **Enter** waits for validation, then
applies its exact result in one undo step. **Checking cut…**, **Checked cut**
and **Cut refused** report the state. Dashed outlines show the kept result;
the original surfaces remain visible. Plan hatching marks the discarded side
at the first point's depth; use the wire result to inspect an oblique cut.

Brushes wholly on the discarded side are removed, including an emptied brush
entity. Untouched brushes remain selected. Patches and point entities are not
cut. Invalid geometry, a protected object or unsafe source text refuses the
whole operation. New cut faces inherit the brush's most-used material and flags
by default, with the native format's default projection. **Clipper Options…**
can use the **Current material** or a **Custom / caulk material** instead.
Choose a material provided by the project's game assets; `common/caulk` is an
editable example, not a universal game resource. Explicit materials preserve
brush contents but start with zero surface flags and value. Existing faces
retain their source text. Changing the current cut material rechecks the plane
and cancels a queued Apply. A map, selection or save-context change cancels an obsolete draft.
Undo restores geometry, owners, scene membership and selection.

**Quick Clip** starts a single cut and exits after it succeeds. A refused cut
keeps the tool and points available for correction. The NetRadiant Custom
profile also starts quick clipping with **Ctrl+left-click/drag** in a plan view
while brushes are selected and no other drawing/component tool is active.
Remap or disable it using **Mouse and camera controls > Quick clip with left
button** (`plan.quickClipModifiers`). Existing custom selection bindings keep
their priority; explicit conflicting choices are rejected.

**Clipper Options…** saves these preferences across sessions and profiles:

| Option | Behaviour |
| --- | --- |
| **Clear points after a successful cut** | On by default. Turn off to keep the plane for adjustment; undo and selection changes still retire it. |
| **Reset to Back** | Off by default. Reset the kept side after successful cuts and when entering the tool, independently of retaining points. |
| **Use two points in plan views** | Off by default. A click away from the handles starts a fresh plane after two points; cancelling the drag restores the previous plane. Camera and numeric editing still accept three. With three points, a further click away starts a new plane in either view. |
| **Double-click** | Choose no cut (default), Clip or Split. Double-click a numbered point to apply the checked result; Alt+double-click in the camera still matches a face. |
| **Wrap/merge when the plane makes no cut** | Off by default. One point, a degenerate plane, or a plane that neither cuts nor removes anything builds a convex hull around the selected brushes and actual placed points. This fills gaps and concavities. |

Opening the options dialog cancels a queued Apply, including when the dialog is
subsequently cancelled. **Clip Selection…** shows the cut material and links to
the same options. Quick clipping always exits on success, regardless of reset
preferences. These settings work locally with AI disabled.

With **Wrap/merge** enabled, the dashed preview explicitly names the hull
operation. New hull faces use the **current material**, independently of the
cut/caulk setting. Exterior source planes retain their materials, UVs and flags;
when several faces support the same plane, the first in selection order supplies
its surface. The last selected brush keeps its identity, owner and scene group.
Empty source brush entities are removed. Undo restores all sources and selection,
and linked groups update through the usual scene service. A failed or locked
cut never falls back to a hull. An enclosed point on a single brush changes
nothing and is refused without adding history.

Use **Clip Selection… > One point (wrap/merge)** for numeric XYZ entry. Numeric
wrap/merge requires actual points rather than an axis/position plane. Up to 64
brushes in the same face format, 2,048 source faces and 4,096 input points are
supported; the hull must remain within ±32768 units, 128 faces and 256 vertices.
This clipper option wraps whole selected brushes. **Merge Brushes** still
requires an exact convex union and refuses gaps.

The wire preview has a 65,536-segment limit and announces truncation. The edit
still validates the full selection. Cuts use a 0.01-unit side tolerance; brushes
entirely within that tolerance refuse a one-sided cut. Native input and
screen-reader acceptance remain unverified.

The CLI uses the same atomic operation:

```sh
slopstudio --cli map clip maps/start.map --object brush:12 --axis x --at 64 --keep back --output maps/clipped.map
slopstudio --cli map clip maps/start.map --object entity:3 --points "0,0,0 64,64,0 0,0,64" --keep both --output maps/split.map
slopstudio --cli map clip maps/start.map --object brush:12 --axis x --at 64 --cut-texture common/caulk --output maps/caulk-cut.map
slopstudio --cli editor clipper --set material=custom --set customTexture=common/caulk --set resetSide=on --dry-run --json
slopstudio --cli map clip maps/start.map --object brush:12 --points "128,0,64" --wrap-merge --wrap-texture stone/wall --output maps/wrapped.map --json
slopstudio --cli editor clipper --set wrapMerge=on --dry-run --json
slopstudio --cli editor gestures netradiant-custom --set camera.clipDragStyle=view --dry-run --json
slopstudio --cli map clip maps/start.map --object brush:12 --points "0,-48,80 0,48,80" --camera-eye "-200,0,120" --camera-forward "1,0,0" --keep both --output maps/camera-split.map --json
slopstudio --cli map clip maps/start.map --object brush:12 --points "0,-48,80 0,48,80" --view-axis z --view-sign 1 --keep both --output maps/replayed-split.map --json
```

Repeat **--object** for several selections. Choose one plane definition.
Unknown, repeated and incomplete options fail before saving; **--dry-run**
prepares the edit without writing an output. The `clipped` JSON count includes
whole brushes removed; `pieces` contains the remaining selection. An empty
`cutTexture` JSON field means inherited material. **map clip** defaults to
inheritance independently of GUI preferences; **--cut-texture** explicitly
chooses the output material for reproducible scripts.

**--wrap-merge** requires **--wrap-texture** and one to three actual **--points**.
For two points, **--view-axis x|y|z** chooses the plane's extrusion axis (default
z); that synthetic third point never joins the hull. A valid cut or whole-side
removal takes precedence. JSON `operation` is `clip` or `wrap-merge`; `changed`
counts source brushes, `clipped` is zero for a wrap, and `inheritedFaces`,
`newFaces` and `wrapTexture` describe its hull surfaces.

Two-point cuts without wrapping require either **--view-axis x|y|z** or both
**--camera-eye x,y,z** and **--camera-forward x,y,z**. The camera options use the
same NRC policy and selected bounds as the GUI; the forward vector need not be
normalised. **--view-sign 1|-1** requires **--view-axis** and defaults to `1`.
Do not combine explicit axis/sign and camera options. Two-point JSON reports
`planeAxis`, `planeDirection` and `cameraPlane`; the first two can replay the
result without a camera. The synthetic third point still never joins wrap/merge.

#### Make a room with caulk and openings

**Status: Partial.** Draw a brush the size of the room you want, select it and choose **Make Room**
(**Geometry** menu, or the **Brush** section of the **Tools** tab). SlopStudio
builds a wall one grid step thick outside each face and removes the brush, so
its volume becomes the room. The walls fill the outer corners, where NetRadiant
Custom leaves them open. It is one undo step.

As in NetRadiant Custom, two options start on:

- **Caulk the wall faces the room does not see**: every wall face except the
  one facing the room takes the game's caulk material, so the compiler leaves
  it out. That is `common/caulk` in Quake III and `skip` in Quake, the same
  faces the **Caulk** filter hides. Quake II has no caulk material, so the walls
  keep their textures until you name one.
- **Leave picked faces open**: faces you pick in face mode (**Edit Faces**), in
  the camera or with **Select Textured** get no wall, so they become openings
  such as doorways or a skylight. The walls beside an opening stop flush with
  it, and the wall faces that line it keep the open face's material.

To change them, choose **Make Room Options…**. Leave **Caulk material** empty
for the game's own caulk, or name a material your game's assets provide. The
line under the options shows which material Make Room will use on the open map.
**Restore Defaults** brings back NetRadiant Custom's behaviour. The options are
saved with your settings, and `editor make-room` reads or changes them from
the command line.

From the command line, `map hollow --mode room` does the same. Add `--caulk`
for the game's caulk or `--caulk-texture NAME` for your own, and repeat
`--open-face face:brushId:faceNumber` (one-based, as `map select-textured`
prints faces) for each opening. The same options also work with
`--mode overlap` and `--mode touch`:

```text
slopstudio --cli map hollow maps/start.map --object brush:12 --mode room --thickness 16 --caulk --open-face face:12:6 --output maps/start-room.map --json
```

#### Hollow, shrink and expand with the CSG Tool

The **CSG Tool** section of the **Tools** tab, after **Brush**, works like
NetRadiant Custom's CSG Tool window. Choose **CSG Tool** (**Geometry** menu or
the command palette) to open the section with the thickness ready to type. Set
the options once; every button, menu item and key then uses them, and they are
saved with your settings.

- **Thickness**: how thick the walls are, and how far **Shrink Brushes** and
  **Expand Brushes** move each face. **Use Grid** copies the grid size.
- **Faces**: which faces of each brush the tool leaves alone. **All but the
  picked faces** skips the faces you pick in face mode, in the camera or with
  **Select Textured**. **Only the picked faces** works on those alone; a brush
  with none picked is left as it is. **All but those facing the 2D view** skips
  the faces at either end along the active 2D view's axis (in the top view, the
  floor and ceiling), and **All but those facing the camera** does the same
  along the 3D camera's view, so hollowing makes a shaft or a passage.
- **Caulk hidden faces**: hidden faces take the material **Make Room Options…**
  names, or the game's own caulk. The line under the options shows which.
- **Keep inner brush**: keeps the brush instead of removing it. The room is
  then solid, so caulk goes on the faces between the walls and the brush, and
  the outside keeps its materials.

Select brushes, or a brush entity, then choose one of these. Each is one undo
step; a skipped face gets no wall, or stays where it is, and the walls beside
it stop flush with it.

- **Shrink Brushes** and **Expand Brushes** move every face in or out by the
  thickness. Textures stay where they are in the world. A brush a shrink would
  flatten is left as it was, and the status bar says why.
- **Hollow with Diagonal Joints** builds the walls outside each brush, so the
  brush becomes the room. Neighbouring walls meet on a mitred joint, with no
  overlap and no gap.
- **Hollow by Wrapping** builds the walls inside each brush, each stopping at
  the walls before it, like **Hollow Touching…**.
- **Hollow by Extruding Faces** builds a wall straight out from each face, its
  sides square to the face, so the outer edges stay open.
- **Hollow by Pulling Faces** builds the walls outside with the corners filled,
  like **Make Room**.

Hidden brushes, and brushes in locked layers or groups, are left as they are.
From the command line, `map hollow` takes `--mode diagonal`, `--mode extrude`,
`--mode wrap` (the same as `touch`) and `--mode pull` (the same as `room`), with
`--keep-inner`. `--exclude-face face:brushId:faceNumber` and `--only-face`
choose faces as **Faces** does with picked faces, and `--exclude-facing x`,
`y`, `z` or a direction such as `0.7,0.7,0` skips the faces facing it.
`map shrink-brushes` and `map expand-brushes` take the same face options with
`--thickness`:

```text
slopstudio --cli map hollow maps/start.map --object brush:12 --mode diagonal --thickness 16 --exclude-facing z --caulk --output maps/start-shaft.map --json
slopstudio --cli map expand-brushes maps/start.map --object brush:12 --thickness 8 --exclude-face face:12:6 --output maps/start-wide.map --json
```

#### Wrap brushes or picked components

**Wrap/Merge** in **Geometry**, the selection context menu and **Tools > Brush**
creates a convex hull directly. The NetRadiant Custom profile assigns
<kbd>Ctrl</kbd>+<kbd>U</kbd>; other profiles can assign a command key. In object
mode, it replaces selected brushes, fills gaps and retains supporting exterior
surfaces as described above. If the clipper is active, its actual points also
join the hull. The clipper's optional fallback setting does not gate this command.

In **Edit Vertices**, **Edit Edges** or **Edit Faces**, the command wraps only
picked components. Edges contribute both ends, faces contribute their corners,
and patches contribute picked controls. Original brushes, patches and component
picks remain; the new brush joins the object selection. Every new face uses the
current material with default UVs and zero contents/surface flags. No source
surface projection is inherited. Flat or insufficient picks are refused; they
never silently expand to the whole source brush.

The new brush uses the last selected object's native entity and scene group.
With no object selection it follows the last component set; a selected point
entity falls back to worldspawn and the current creation context. Locked groups,
editing contexts and linked groups use the normal scene rules. One undo removes
the new hull from every linked group while restoring the previous selection.

**Wrap/Merge with Points…** adds a preview and up to three exact XYZ points.
Choose **Source objects** or **Wrapped brush** to compare geometry, and change
the new face material before applying. Geometry and available package/staging
materials load on a cancellable worker. Invalid inputs clear the old preview
and disable **Apply Wrap/Merge**. Closing the dialog cancels preparation; changes
to the map, selection, clipper points or package context refuse stale results.

Component wrapping accepts up to 256 component sets, 64 source objects and
4,096 input points, including extra points. The resulting hull has the same
128-face, 256-vertex and ±32768-unit limits as whole-brush wrapping. It remains
a convex brush: concavities and interior points do not become separate geometry.

```sh
slopstudio --cli map wrap-merge maps/start.map --object brush:12 --object brush:13 --texture stone/wall --output maps/wrapped.map --json
slopstudio --cli map wrap-merge maps/start.map --set brush:12/face/4 --point "128,0,192" --texture stone/wall --output maps/component-hull.map --json
slopstudio --cli map wrap-merge maps/start.map --set patch:2/vertex/0,2,4,6,8 --texture stone/wall --output maps/patch-hull.map --dry-run --json
```

Repeat **--object** or **--set**, but do not mix them. Component selectors are
**brush:ID/vertex|edge|face/ID,ID** or **patch:ID/vertex/ID,ID**; IDs come from
**map brush-components** and the zero-based `controlPoints` array in
**map inspect --json**. Repeat **--point x,y,z** up to three times.
**--texture** and **--output** are required; **--dry-run** checks
without writing. JSON reports `sourcesRetained`, `brushId`, `sourceBrushes`,
`sourcePatches`, `vertices`, `faces`, `inheritedFaces` and `newFaces`.

#### Move components in the camera

**Edit Vertices**, **Edit Edges** and **Edit Faces** also show handles in the
3D camera. They share picks with the plan views and keep a camera-only layout
in 3D. Selected patches show their control points in every component mode.

Click a handle to select it; use the profile's toggle modifier to add or remove
it. In component mode, the other Ctrl/Shift key adds without removing existing
picks; holding both subtracts. A profile with no toggle modifier uses Ctrl.
For custom chords, an exact configured toggle/add role takes precedence over
the combined-key subtraction alternative.
Drag a rectangle from empty space to select several handles. The TrenchBroom
profile toggles each enclosed handle with a plain lasso and adds with Ctrl;
other profiles replace with a plain lasso and toggle with their toggle key.
**Customize Editor Gestures…** can change this through **Plain component lasso
toggles; toggle modifier adds**, separately for plan and camera views.

In the camera, a click selects every available handle with the same solved
vertex, edge or face geometry. Edge endpoints and face corners must match;
crossing edges or different faces sharing a centre remain separate. This keeps
shared terrain corners together. Plan views select the handles stacked at that
screen position, including different depths. Patch control points can share a
corner with other selected geometry.
The camera picks visible handles by default. **X-ray Component Handles** in
**Geometry** or **Tools > Vertices** includes handles behind surfaces.
**Select All** (or **Ctrl+A**) selects all available handles of the selected
objects, including occluded ones. **Select None** clears component picks;
**Invert Selection** reverses them. These commands preserve the object
selection and component mode, create no geometry history, and cancel pending
edits. Locked/closed-group objects do not expose component handles.

To distinguish overlapping depths, hold **Alt** and scroll over a component
handle: wheel down steps farther, wheel up steps nearer, wrapping at either
end. **Tab** and **Shift+Tab** cycle forwards/backwards at the last component
pick or wheel position in the focused viewport. With no previous position,
they start at the first on-screen picked handle, or the first available handle
if none is picked. **Next/Previous Overlapping Component** in **Geometry >
Component Selection** and **Tools > Component Selection** provide the same
commands for keyboard customisation. Menus retain the last focused view.

Cycling replaces only handles in the small hit area and preserves picks
elsewhere. Coincident geometry stays together; equal-centre crossing edges
and different faces remain separate. If several depths are already picked,
forward cycling starts with the nearest and reverse cycling with the farthest.
The status and accessible description give the overlap number and XYZ position.
Starting a plan drag on a picked depth preserves that single-depth selection.
For plan ordering, near means higher Z in Top, lower Y in Front and higher X in
Side. Camera ordering follows its view direction; **X-ray Component Handles**
controls whether occluded handles participate. Handles behind the camera or
outside the view are excluded even with X-ray enabled.

**Customize Editor Gestures… > Cycle overlapping components with wheel (None
disables)** changes the chord independently for plans and camera. Plain wheel
navigation stays available. Fractional wheel motion accumulates to a notch;
moving to another hit area or changing the view resets it. A truncated handle
context refuses cycling. Wheel/key cycling waits until an active edit ends;
the named commands cancel a pending component edit first. These are SlopStudio
extensions; exact native TB/NRC input parity remains unverified.

Switching between **Edit Vertices**, **Edit Edges** and **Edit Faces** converts
the current picks. A picked face becomes its boundary edges or corners; a
picked edge becomes its endpoints. Converting upwards requires a complete
boundary: both endpoints for an edge, every corner or every boundary edge for
a face. Three sides of a quad do not select that face even though all four
corners are covered. Patch control-point picks survive every mode switch.
Choosing the already active mode still leaves component editing.

**Geometry > Component Selection** and **Tools > Component Selection** provide:

- **Select Touching Edges/Faces**: convert using any incident pick, instead of
  requiring a complete boundary.
- **Grow Component Selection**: add one neighbour step. Vertices connect along
  edges, edges at shared endpoints, and faces across shared boundary edges.
- **Shrink Component Selection**: remove one boundary ring. A wholly selected
  closed brush stays selected because it has no unselected neighbour.
- **Select Connected Components**: follow those neighbours to select the whole
  connected part of each object containing a pick.

Patch points use four neighbours along rows and columns, without diagonals or
wrapping. Shrink also removes the patch's open outer border. These operations
work independently inside each picked brush or patch; they do not jump into
other objects at coincident positions. They preserve object selection and
geometry history and cancel pending edits. Visibility affects which objects
expose handles, but camera occlusion does not prevent topology selection from
reaching a back-facing component. If the handle limit would truncate a
conversion, the command leaves the current mode and picks intact and asks for
fewer selected objects.

The read-only `map select-components` query uses the same rules:

```sh
slopstudio --cli map select-components room.map --set brush:6/face/4 --operation convert --to vertex --json
slopstudio --cli map select-components room.map --set brush:6/vertex/0 --operation convert --to face --coverage touching --json
slopstudio --cli map select-components room.map --set patch:0/vertex/12 --operation grow --steps 2 --json
```

Repeat `--set` for multiple objects. One object must use one source kind;
repeated sets of that kind are merged. `--coverage complete` is the conversion
default. Grow and Shrink accept `--steps 1..256`; `connected` follows the whole
graph. Patch selectors always use `vertex`. JSON includes sorted `sets`,
counts and `selectors` that can be passed as `--set` values to
`map transform-components`. Empty results are valid. The query writes no map
and accepts no `--output`; explicit CLI IDs inspect objects independently of
GUI visibility. Missing/stale IDs fail the whole query. Re-query after any
topology-changing edit.

Closing a map or opening a different one clears its component mode, handles
and picks. Viewport selection commands require an active component mode.

Drag the labelled **X**, **Y** or **Z** control to move along that world axis.
Drag the centre or a selected handle to move in the camera plane. The current
grid snaps the movement distance and preserves spacing between picked handles.
A dashed outline previews the rebuilt brush or patch control grid. **Checking
geometry…** means validation is still running; releasing waits for that result.
Invalid geometry or a locked object leaves the whole selection unchanged.
A valid release creates one map undo step, including across several brushes.

**Esc** cancels a drag, then clears picks, then leaves component mode. A changed
document, selection, camera, grid or tool also cancels a pending drag. Navigation
remains available between edits. **Edit Brush Components…** and **Edit Patch
Control Points…** provide numeric, keyboard-accessible editing. **Remove Selected
Components** and **Delete Selection** use the shared camera/plan picks.

Handle display is bounded to 128 objects and 16,384 handles; a limit message
asks you to select fewer objects. The preview is a wire outline over the original
surface. Numeric and direct rotation, scale and shear controls are described
below. Arbitrary point insertion gestures and full native profile acceptance
remain incomplete. SlopStudio is still pre-alpha.

#### Transform picked components

With **Edit Vertices**, **Edit Edges** or **Edit Faces** active, pick handles and
choose **Transform Components…** from **Geometry** or **Tools > Vertices**.
Choose **Move**, **Rotate**, **Scale** or **Shear**, then enter the values.
Rotation angles are degrees; shear is displacement along one axis per unit
along a different axis. Scale accepts negative factors for reflection.
The default pivot is the centre of the picked corners' combined bounds, across
all affected brushes and patches. **Use a custom pivot** supplies exact XYZ.
**Grid** snaps the resulting corner positions; **No snapping** preserves the
numeric transform. Coincident corners merge only with **Allow coincident
vertices to merge**; every brush must remain a three-dimensional convex solid.

**Rotate 90° Left/Right**, **Rotate Selection…**, **Scale Selection…**,
**Resize Selection…**, **Shear…**, mirroring and grid snapping target picked
components while component mode is active. Resize opens component scale
controls; **Rotate Selection…** turns the picks about X, Y and Z at once.
No picked handles means no edit. Surviving handles stay selected after a
successful transform. Brushes and patch control points share one atomic undo
step; a locked object, invalid solid or changed selection cancels the batch.
The progress window supports cancellation without publishing a partial edit.

**Snap Picked Vertex…** in **Geometry** or **Tools > Vertices** moves one
geometric brush vertex to another existing vertex. Select the source, open the
command and choose a target by brush/vertex ID and XYZ. Targets come from the
editable brushes whose component handles are shown. Coincident source vertices
in several brushes can move together; different source positions are refused.
The TrenchBroom profile also offers **Alt+Shift+click** on the target in any
view. Use overlap cycling first when a plan pick includes different depths.
The exact target bypasses grid rounding and permits coincident-corner merging,
while convexity, scene locks and **Lock Component UVs** still apply. A refused
merge leaves the map untouched; a successful snap has one undo step. Choosing
the source itself changes nothing. Patch points are not quick-snap targets.

Component movement and insertion show labelled X/Y/Z distance segments.
The constrained segment is thicker; a dashed trace means geometry is still
being checked. Axis letters and distances remain visible in high-contrast
themes. Numeric component movement accepts displacements up to ±65536 units
so corners can cross the valid world; resulting corners and pivots remain
bounded by ±32768 units.
In plan views the selected object's name returns when the component drag or
insertion ends, keeping the active distance readout clear.

**Lock Component UVs** is separate from object **Texture Lock** and defaults
off; the TrenchBroom profile toggles it with <kbd>U</kbd>. It applies to
ordinary component drags, numeric transforms and **Round Selection to Grid**,
preserving the original texture coordinates at corresponding brush corners.
Patch control point UV values stay attached to their points.

Some deformations cannot keep every corner's coordinates in one planar face
projection: drag a corner so a side becomes a trapezoid, for example. With
**Fit UVs When Lock Fails** on (the default), that face keeps the coordinates
of three of its corners, preferring corners the edit did not move, and the
other corners drift, as NetRadiant Custom's texture vertex lock does. The status
bar says how many faces were fitted. A classic face that cannot show the fitted
mapping takes the nearest classic mapping instead (one rotation and two scales),
unless **Allow map-wide Valve 220 conversion** is on. Turn **Fit UVs When Lock
Fails** off to refuse such edits instead. Both commands are in **Geometry** and
**Tools > Vertices**, and **Transform Components…** offers the fit for one
transform.

**Allow map-wide Valve 220 conversion** permits classic maps to change mapping
syntax when necessary; all classic faces convert together, preserving untouched
geometry and UVs. Undo restores the dialect. Topology insertion/splitting/removal
and face-plane extrusion use their own documented mapping policies.

Choose **Rotate Components**, **Scale Components** or **Shear Components** in
**Geometry** or the Tools tab to manipulate picked components directly in a
plan or camera view. Drag a labelled rotation ring, an XYZ scale handle or
**All** for uniform scale. Shear labels name the changed axis followed by the
axis that determines the offset: **X/Y** changes X in proportion to Y. Rotate
rings support multiple full turns. Scale can pass through zero into a
reflection, but a flat brush cannot be applied. Use **Move Components** to
return to ordinary dragging. Split and extrusion tools switch back to movement.

**Move Component Pivot** provides XYZ and view-plane pivot handles without
editing geometry or adding undo steps. The custom pivot is shared across views
and numeric component transforms. **Reset Component Pivot** restores the picked
corners' combined bounds centre. A custom pivot lasts until reset, leaving
component mode or opening another map.

**Component Manipulator Options…** provides exact pivot coordinates and
persistent rotation, scale and shear steps. Defaults are 15°, 0.125 and 0.125;
**No snapping** disables a step. Scale snaps factors relative to 1. Pivot
movement uses the current map grid. Direct affine gestures use these angle and
factor steps, without snapping final corner coordinates or merging corners;
use **Transform Components…** for final-grid snapping or an explicit merge.

The dashed preview shows checked geometry. **Checking geometry…** keeps a
release pending until the current result arrives. **Esc**, changing picks or
changing tools cancels it. A rejected result leaves the map untouched; a valid
release creates one undo step. **Transform Components…** and the options dialog
provide keyboard-accessible numeric alternatives to dragging.

For automation, inspect component IDs with `map brush-components`. Patch
control-point IDs are zero-based `row * width + column`. Repeat `--set` once per object, with up to
256 objects and 4,096 component IDs per object:

```sh
slopstudio --cli map transform-components room.map --set brush:6/vertex/0,1,2,3,4,5,6,7 --operation rotate --axis z --angle 15 --pivot 0,0,0 --uv-lock on --allow-valve220 --output rotated.map
slopstudio --cli map transform-components room.map --set brush:6/face/4 --set patch:0/vertex/0,1,2 --operation move --delta 0,0,8 --output reshaped.map
slopstudio --cli map transform-components room.map --set brush:6/vertex/0 --operation snap --target brush:6/vertex/1 --output snapped.map
```

`move` requires `--delta x,y,z`; `rotate` requires `--axis x|y|z` and `--angle`;
`scale` requires `--factors x,y,z`; `shear` requires distinct `--axis` and
`--along` axes and a `--factor`. Optional `--grid`, `--allow-collapse`,
`--uv-lock off|on|fit` (default off), `--dry-run` and `--overwrite` share the
editor's validation and save service. `on` refuses a deformation the exact lock
cannot hold; `fit` keeps three corners instead, and the JSON result counts the
`fittedFaces`. `--allow-valve220` requires UV lock on or fit. Component IDs
describe the current topology; inspect again after editing it.

`snap` requires one `--target brush:ID/vertex/ID` and brush-vertex source sets
at one geometric position. It computes the exact displacement and enables
merging automatically. `--grid`, `--pivot` and `--delta` are refused for this
operation. Dry runs report the target, displacement and collapsed-corner count;
UV policy, locked-object checks and protected output paths are shared with the
other component transforms. The CLI may name any existing brush vertex target.

#### Transform independently picked faces

**Status: Partial.** Faces picked by **Select Textured** can be moved, rotated,
scaled and sheared without selecting their brushes, as in NetRadiant Custom's
face mode:

1. Choose a material and run **Select Textured**.
2. Turn on **Edit Faces**. The status bar says how many picked faces join the
   edit; no brush needs to be selected.
3. Press the arrow keys in a plan view (one grid step, or eight with
   **Shift**), drag with **Rotate Components**, **Scale Components** or
   **Shear Components**, or choose **Transform Components…**. The dialog states
   that it includes faces picked by **Select Textured**.

Face handles you pick on selected brushes move in the same edit, and the
default pivot is the centre of everything picked. The edit uses the shared
component transform: the picked faces' corners move, each brush is rebuilt as a
convex solid, **Lock Component UVs** applies, and the whole edit is one undo
step. Afterwards each pick stays on the face that carries its moved plane; a
face the rebuild removes is dropped, and the status bar says how many picks
remain. **Undo** and **Redo** restore both the faces and their picks.

The edit is refused, leaving the map unchanged, when a picked brush is hidden,
filtered, locked, inside a closed group or changed since the query, or when the
picks span more than 256 brushes. **Edit Vertices** and **Edit Edges** leave
independent faces out, and splitting, extrusion and vertex insertion use handles
only. Every operation moves the face's corners, as TrenchBroom's face tool does
when it moves a face; NetRadiant Custom rotates and scales the face plane
instead, which can give a different shape when the neighbouring faces are not
perpendicular.

From the command line, pass the returned face targets with `--face`:

```sh
slopstudio --cli map select-textured room.map --material stone --json
slopstudio --cli map transform-components room.map --face face:6:5 --operation rotate --axis z --angle 15 --uv-lock on --allow-valve220 --output turned.map
```

See [Move, rotate and scale textured faces](manual/cli.md#move-rotate-and-scale-textured-faces)
for the options and the JSON fields.

#### Add and remove brush corners

Choose **Geometry > Insert Vertex** to add a corner directly in a plan view or
the camera. Point at an edge or face of a selected brush: a diamond with a plus
marks the proposed grid point. Drag it outward until the dashed, checked hull
appears, then release. The point can be anywhere along the edge or face, rather
than only its midpoint. Existing vertex handles keep their selection behaviour.
The TrenchBroom profile also offers **Shift+drag** while **Edit Vertices** is
active. Movement constraints and grid snapping follow your
[component drag profile](manual/editor-profiles.md#move-and-insert-components). With the
TrenchBroom defaults, camera drags stay horizontal, **Alt** moves vertically,
and **Ctrl** uses absolute grid coordinates. Plan views ignore Alt. Press
**Shift** during movement to constrain its dominant axis; the Shift used to
start insertion does not initially constrain it. Other profiles retain
view-plane insertion with an optional Alt Z constraint. Use a front or side
view to raise an edge that is flat in the top view.

Coincident edges or faces of selected brushes are edited together. Each
original corner must survive; an interior, flat, locked or invalid result
refuses the entire edit. **Checking geometry…** means validation is still
running. Releasing waits for the latest result; **Esc**, changing the selection
or losing focus cancels an unfinished drag. Success selects the new
vertices across all panes and creates one undo step. Turn **Insert Vertex** off
or choose **Move Components** to return to ordinary movement. Camera insertion
respects **X-ray Component Handles** and the current visible surfaces.

**Edit Brush Components…** lets you change a brush's topology with a preview.
Enter **New vertex X**, **Y** and **Z**, then choose **Insert Vertex**. The grid
snaps these coordinates. Place the point outside an existing face or edge to
make a new corner; points inside the brush or on its flat surfaces cannot be
stored as additional corners in a brush map. The new corner becomes selected.

Choose vertices, edges or faces, then **Remove Selected Components**. Removing
an edge or face removes all its vertices and rebuilds the solid from those
left. A result that is flat or otherwise invalid is refused. **Undo** restores
the geometry and selection; **Apply** commits the draft as one map edit.
Materials, flags and stored texture parameters are retained, but a deformed
face does not have texture lock.

To split an edge or face in the main views, choose **Edit Edges** or **Edit
Faces**, pick its handles, and turn on **Geometry > Split Edge/Face**. Drag a
handle in a plan view or use the camera's XYZ/centre controls. Each picked
edge midpoint or face centre becomes a new corner at the dragged position.
The dashed outline shows the checked convex result. Release applies it as
one undo step; **Esc** cancels, including while **Checking geometry…** is shown.
The new vertices are selected in every pane so you can continue shaping them.
Turn **Split Edge/Face** off to resume ordinary component movement.

Splitting preserves the original corners. A movement into the brush, a point
that remains flat, a locked object or any invalid result refuses the whole
operation. Use **Edit Brush Components… > Split Selected Edges/Faces** with
the XYZ movement fields for keyboard and numeric editing. The dialog's
**Allow Vertex Collapse** also permits old corners to disappear when needed;
every requested new corner must still survive. **Apply** commits its draft.
For automation, repeat `--brush` in `map insert-vertices` to apply the same
positions to several brushes atomically:

```sh
slopstudio --cli map insert-vertices room.map --brush 0 --brush 1 --position -32,8,16 --output reshaped.map
```

Patches use **Patch Rows and Columns** instead. Deformation texture lock for
these corner edits remains incomplete. Use the dedicated extrusion tool below
to move a brush plane along its normal.

In the plan views or camera, pick handles with **Edit Vertices**, **Edit Edges** or
**Edit Faces**, then use **Geometry > Remove Selected Components** or
**Delete Selection**. Removing an edge or face removes its incident vertices
and rebuilds the convex solid. All affected brushes change as one undo step.
A locked or invalid brush refuses the entire edit. Preparation runs in the
background; **Cancel** leaves geometry, history and component picks unchanged.
Changing the map, selection, tool or profile while preparing also discards the
result. Undo and redo restore the geometry exactly. Removed brush handles are
cleared so their IDs cannot select different corners after rebuilding.

**Delete Selection** follows the active profile. In **NetRadiant Custom**,
**Delete**, **Backspace** and **Z** remove picked brush components. If component
mode has no picks, they delete the selected objects instead. Picked patch points
are kept while picked brush components are removed; patch points alone never
fall back to deleting objects. **TrenchBroom** and the default profile require
picked components while a component tool is active. **Remove Selected
Components** always requires brush component picks, in every profile.

Individual patch control points cannot be removed; use **Patch Rows and
Columns**. In profiles other than NRC, deselect patch points before removing
brush components. Finish active draw, sweep, drag or surface-edit work before
deleting geometry. In TB clip mode, the shared **Delete Selection** command
removes the last clip point without changing map history. Other profiles keep
geometry deletion disabled during clipping; the viewport's existing
**Delete**/**Backspace** clip-point controls remain available.

#### Extrude brush faces

Choose **Geometry > Extrude Faces**, then pick face handles. Drag the camera's
**N** axis or the picked handle in a plan view. The face moves along its outward
normal; adjacent planes stay fixed. Positive distances expand the brush and
negative distances contract it. If the normal points directly into the view,
use another view or **Extrude Faces Precisely…**.

**Split Extrusion** makes a separate brush. Outward extrusion keeps the original
brush and adds the new section; inward extrusion partitions the original brush
at the moved plane. The moved face remains selected in every pane. Turn
**Extrude Faces** off to resume ordinary face component movement.

The dashed preview shows the checked result. Release applies it as one undo
step, including the other linked groups; **Esc** cancels a pending drag. Locked or
invalid geometry refuses the whole edit. Extrusion stops before an original
face disappears. Select one face per brush, up to 128 brushes, with parallel
normals. Opposite normals can move together along the reference face's
direction, but cannot split together. The first selected brush in document
order supplies that reference; **N** and the numeric dialog identify it.
Split sections must be at least 0.02
units thick.

Dragging snaps the distance to grid steps or a face vertex to a grid plane,
whichever needs the smaller adjustment. **Extrude Faces Precisely…** accepts an
exact signed distance and a **Split into separate brushes** checkbox; numeric
distances are not snapped. The current **Texture Lock** setting controls the
moved face's projection. Both split caps retain matching world texture
projection, and materials, surface flags, entity ownership and groups survive
the edit. Other component moves and transforms use the separate
[component UV lock](manual/levels.md#transform-picked-components).

For automation, inspect face IDs with `map brush-components`, then run:

```text
slopstudio map extrude-faces room.map --face 0:5 --distance 16 --split --output room-extruded.map
```

Repeat `--face brush:face` for more brushes; the first option supplies the
reference face. `--grid` enables the same snapping;
`--no-texture-lock` keeps the original world projection. Standard `--dry-run`
and overwrite protections apply. JSON reports changed/created counts and active
faces. An extruded brush keeps its place in the file, but a split adds a new
brush at the end of its entity, so inspect IDs again after saving and reopening
a split (see [Save your work](manual/levels.md#save-your-work)). These tools are available, but full TB/NRC
gesture parity and real-project acceptance remain open; SlopStudio is pre-alpha.

#### Sweep selected faces

In **Edit Faces**, pick one or more brush faces and choose **Geometry > Sweep
Faces…** or **Tools > Brush > Sweep Faces…**. Set the destination translation,
rotation axis and angle, and XYZ scale. **Create Sweep** adds convex sections
between the source and destination, selects the new brushes and records one
undo step. The original brushes remain. Each profile keeps its source entity
and group; linked groups update through the normal scene service.

For direct placement, choose **Sweep Tool** in the same menu or tool shelf
(<kbd>Y</kbd> in the TrenchBroom profile). A compact floating palette shares one
destination with all plan and camera views. Drag **Move** to place the cap,
a labelled rotation ring to turn it, or **Scale** to change its uniform size.
Plans show the ring perpendicular to their view; the camera offers all three
world axes. Successive rotations compose around the destination centre.
The numeric translation, rotation and scale controls stay synchronised.

Movement follows the current grid: in a plan it stays in that plan, and in the
perspective camera it starts on the world XY plane. Hold <kbd>Alt</kbd> to move
vertically in the camera. During movement, <kbd>Shift</kbd> constrains the
strongest axis and <kbd>Ctrl</kbd> snaps to absolute world-grid coordinates.
Start the centre drag with no modifiers or with <kbd>Alt</kbd>; rotation and
scale handles require a plain press. Scale follows the rotated source arm,
snapping to the closest grid-plane crossing; it clamps to 0.01 instead of
reflecting the profile. **Decrease Scale** and **Increase Scale** move that arm
by one grid step, or one world unit with snapping off. Rotation uses the angle
step in **Component Manipulator Options**.

Releasing a handle retains the draft. **Create Sweep**, or <kbd>Enter</kbd> while
a level view has focus, applies the latest checked result. In a level view,
<kbd>[</kbd> and <kbd>]</kbd> change the sweep scale while the tool is active.
Custom shortcuts for these three named commands replace their local defaults;
an explicitly unbound command has no local default. <kbd>Escape</kbd> cancels
the current drag, then resets a changed destination, then leaves an unchanged
tool. Closing the palette or toggling **Sweep Tool** cancels the draft directly.
Changing the grid during a drag cancels that gesture.

**Arc** follows a circular bend with any translation along the rotation axis
added as a rise. **Straight** moves the cap centre along a straight line while
rotating and scaling the profile. **S-bend** follows the combined source normal
and its rotated destination direction. The rotation uses the shortest turn:
330° is −30°, and 360° is unchanged. Opposing source normals cancel; S-bend then
uses a straight centre path. Translation and scale use world axes about the
centre of the combined picked-face bounds.

Choose 1–64 **Segments** and 1–8 **Iterations**; defaults are eight segments and
one iteration. Each iteration continues the previous destination transform,
including its rotation and scale. **Round generated stations to whole units**
starts on. The first source station stays exact, even off-grid; turn rounding
off for fractional stations. A collapsed or out-of-world section is omitted
and listed with its brush, face, iteration and segment. If no valid sections
remain, creation is disabled. Inspect these details before applying.

The preview offers **Sweep and source**, **Swept brushes** and **Source objects**,
using available project/package material images. New faces use **Material** and
default mapping/flags; original surfaces stay unchanged. Changing controls
invalidates the old preview immediately. Closing the dialog cancels preparation;
a changed document, package or face selection prevents a stale result applying.
Nothing is saved until the normal map save operation.

The main views show destination outlines and checked section edges. Pending
caps use dashes; **Show textured preview** expands the palette to inspect the
material-aware source/result preview. A changed map, selection, scene context,
package or editor shortcut/profile closes the viewport tool. Source geometry
is retained until explicit creation, and a stale draft cannot overwrite newer
work.

The tool accepts up to 64 distinct faces and 4096 attempted sections, with
coordinates inside ±32768 units and scale components of at least 0.01. This
workflow is **Partial**: textured section previews within the main camera,
dense production maps, complete TB gesture parity and native platform/input
acceptance remain open.

Inspect face IDs with `map brush-components`, then use the same service through:

```text
slopstudio --cli map sweep maps/start.map --set brush:12/face/4 --delta "64,64,32" --axis "0,0,1" --angle 90 --path arc --segments 8 --texture stone/wall --output maps/swept.map --json
```

Repeat **--set brush:ID/face/IDs** for additional profiles. **--scale x,y,z**,
**--iterations**, **--alignment integer|free** and **--path arc|straight|s-bend**
match the dialog. Standard **--dry-run** and overwrite protections apply. JSON
reports attempted/created counts, new brush IDs and every skipped section;
text output also lists omissions. Reinspect IDs after saving and reopening,
because native map source order can renumber them.

#### Place entities and drag assets in the camera

Aim at a brush or patch, select a point class on the **Entities** tab, then choose **Place at Camera Surface**.
A small centre reticle appears when camera placement is ready.
The entity uses the surface at the camera centre, the current grid and the active **Create in** layer.
Its definition bounds stay outside the surface; classes without bounds use an 8-unit marker.
**Clearance** adds a gap. Sloped surfaces can leave a slightly larger gap after grid snapping.
This checks the sampled surface, not collisions against the rest of the map.

You can also drag directly from the sidebars onto the 3D camera:

- Drag a point entity, brush entity, model, sound or prefab from **Entities**, **Models**, **Sounds** or **Prefabs**
  onto a brush or patch in the 3D view. A live surface reticle, outward normal tick and snapped coordinate pill follow
  the pointer; dropping places the item flush against the hit surface (respecting **Clearance**, grid snapping and the
  active **Create in** layer) or along the camera ray in open space on an empty map.
- Drag a Doom or Hexen thing from **Things** onto a visible sector floor in the 3D view to place it on that floor.
- Drag a tile from **Textures** onto any brush face, patch or Doom surface in the 3D view to paint that surface
  directly as one undo step (dropping a texture tile onto a 2D view applies it to the current selection instead).

Placement and drops commit one undo step and use the same save, recovery and scene-lock checks as plan creation.
Wait for the camera to finish rendering and complete any active drawing or transform before placing.
In binary Doom and Hexen maps, things use native whole-unit coordinates; clearance is ignored and a snapped point
outside the visible floor is refused. UDMF maps also support thing placement (including on sloped floors) while keeping
fractional coordinates.

#### Move, duplicate and resize directly in the camera

In profiles with first-person camera dragging enabled (**Select** tool):

- Drag the selected geometry in the 3D view to move it along the horizontal plane; press or release <kbd>Alt</kbd>
  during the drag to switch seamlessly between horizontal (`XY`) and vertical (`Z`) movement without losing the offset
  moved so far.
- Hold <kbd>Ctrl</kbd> during a 3D move drag (or start the drag with <kbd>Ctrl</kbd> held) to duplicate the selection at
  the dragged offset in one undo step; a plain <kbd>Ctrl</kbd>+click without dragging still toggles selection.
- An on-canvas pill tracks live move and duplicate deltas (`Move` / `Duplicate`) and live **Resize** / **Shear**
  dimensions beside the pointer while dragging in 3D, alongside the top-left HUD summary. <kbd>Esc</kbd> cancels any
  drag before release.

#### Draw brushes from the camera

Choose **Draw Brush** in the camera tool list. To build from an existing floor or wall, aim the centre crosshair at
it and choose **Use Camera Surface**. The construction grid moves to that point and **Direction** chooses the side
towards the camera. A sloped face supplies the nearest X/Y, X/Z or Y/Z plane; this does not create a slanted work plane.
If the view is still rendering or there is no reachable surface, the readout explains why the previous plane stays in use.

You can also choose a plane and enter **Base**, **Depth** and **Direction** yourself. **Use Work Zone** takes the last
selection's depth range, or 0–64 in an empty map. Drag a footprint, use the wheel to change depth, then release to create
one brush. **Positive (+)** and **Negative (−)** extend from the plane along its hidden axis. **Numeric Brush…** uses
the same plane, direction and material for exact bounds or another primitive shape.

The dashed draft appears in the camera and plan views. <kbd>Esc</kbd> or **Cancel Draft** discards it; release commits
one undo step. Changing the camera, plane, direction, grid, selection, material or tool also cancels a draft. Choosing
**Use Camera Surface** discards any current draft before sampling the new plane.

#### Adjust Last Operation

**Status: Partial.** After creating or replacing a shape, bevelling brushes, hollowing or making a room, or running a
move, rotate, scale or shear operation, a compact **Adjust** pill appears in the bottom-leading corner of the viewport
area. Click it or press <kbd>F9</kbd> (<kbd>Shift</kbd>+<kbd>F9</kbd> in Hammer, J.A.C.K., Sledge, Doom Builder and
Ultimate Doom Builder profiles, where <kbd>F9</kbd> runs **Build and Launch**) to expand the **Adjust Last Operation**
card and tweak parameters live — such as cylinder sides, arch sweep, bevel distance and segments, hollow wall thickness
and mode, or exact transform values. Each adjustment atomically undoes and replays that single operation on a candidate
copy of the map, keeping the edit as one undo step without leaving the viewport. Press <kbd>Escape</kbd> to collapse
the card and return focus to the active viewport; any subsequent edit or undo retires the card automatically.

#### Build with shapes

The **Shapes** tab chooses what brush drawing makes, as the object bar does in Hammer and J.A.C.K.: **Box**,
**Wedge**, **Cylinder**, **Cone** and **Sphere** are one brush each, and **Arch**, **Ring**, **Stairs** and **Room** are
several. A shape fills the box you draw, in the map's own face format and the material chosen on the **Textures**
tab, and is one undo step that selects its brushes.

On a Quake III map the tab adds a dedicated **Patch Shapes** section below **Shape** with compact three-column tiles,
as Radiant's Patch menu makes them: **Patch Plane**, **Patch Cylinder**, **Square Patch Cylinder**, **Patch Cone**,
**Classic Patch Cone**, **Patch Sphere**, **Patch Bevel** and **Patch End Cap**. Each is one patch filling the box, mapped as Radiant maps a new patch (see
[Add Radiant's patch shapes](manual/levels.md#add-radiants-patch-shapes)). Patch shapes have their own settings, which start at
Radiant's sizes: **Segments** (4, a nine-column ring) sets how many spans go round a cylinder, cone or sphere,
**Bands** (2, five rows) a sphere's spans from pole to pole, **Columns** and **Rows** (3 each) a patch plane's
control grid, and **Rows** also the control rows along a patch cylinder or cone. **Square** (off) re-disperses the
columns and rows of a round patch once it is mapped, as NetRadiant Custom's **Square** box does: each span's middle
control point goes halfway between its ends, so the patch is made of flat facets but keeps its round texture
mapping. **Patch Cone** narrows in a straight line, as NetRadiant Custom's **Exact Cone** does; **Classic Patch
Cone** is Radiant's cone, full width until its last row, so its sides bulge. Radiant's own densities start their ring
half a turn round, where its **Cylinder**, **Sphere** and **Cone** do: a cylinder of four segments and three rows, a
sphere of four segments and two bands, and every classic cone. Other densities, and the straight cone, start where
NetRadiant Custom's **Exact** shapes do. For a patch shape, **Replace Selected Brushes** also replaces selected patches, and brushes
of a brush entity, putting the patch in that entity.

1. Choose a shape. Its settings appear below it; the box has none.
2. Choose **Draw in a View**, then drag a box in a 2D view or the 3D view. **Add at View Centre** puts one in the
   middle of the active 2D view instead.
3. To turn existing brushes into the shape, select them and choose **Replace Selected Brushes**: the shape fills their
   bounds, as the Radiant editors' arbitrary-sided brush commands do. Brushes of a brush entity are left alone. To
   rebuild each brush in its own bounds instead, brush entities included, see
   [Rebuild brushes as prisms, cones and spheres](manual/levels.md#rebuild-brushes-as-prisms-cones-and-spheres).

| Setting | What it does |
| --- | --- |
| **Axis** | The axis a cylinder or cone runs along, a sphere's poles, a wedge's height, and what an arch or ring turns about. **Across the View** follows the view you draw in, so an arch drawn in the **Front** view stands up as a doorway. |
| **Sides** or **Segments** | How round a cylinder, cone or sphere is, or how many brushes make an arch or ring. A cylinder takes up to 126 sides and a cone up to 127, the most a brush's 128 faces allow; a sphere's sides times **Bands** is at most 128. |
| **Fit** | How a cylinder, cone or sphere sits in the box. **Fill the Box** stretches it to every side of the box. **Round on the Larger Side** builds it as NetRadiant Custom does: round on the box's larger side with a face square to the first axis across the view, so a four-sided cylinder is a square and an eight-sided one keeps the box's own faces; a sphere is a true sphere on the largest side. Such a shape can overhang the box's shorter sides. |
| **Walls** | How thick an arch, ring or room is. Walls as thick as an arch is wide close it into slices. |
| **Sweep** and **Start** | How far round an arch goes, and where it starts, in degrees from the view's right towards its top. |
| **Steps** and **Climbs** | How many solid steps stairs have, and which way they rise: along the longer side, or towards +X, −X, +Y or −Y. |

On a Doom map the tab offers sector shapes instead: **Rectangle** and **Polygon** make one sector, **Stairs** a row
of step sectors each **Step height** above the last, as Doom Builder's stair builder does, and **Grid** the footprint
cut into **Columns** and **Rows**. Choose **Draw in a View** and drag a box in the **Top** view, inside a room or
out in the void, and the shape fills it, as Doom Builder's rectangle and ellipse modes do; keep dragging boxes for
more, and press <kbd>Escape</kbd> to stop. **Add at View Centre** adds one of the **Width** and **Depth** you set in the
middle of the view instead. For a sector of any outline, use **Draw Sector** on the tool bar. Rebuild the nodes
before playing.

#### Add Radiant's patch shapes

**Partial:** NetRadiant Custom's Patch menu, on Quake III maps. Select the brushes or patches a curve should replace,
or nothing, and choose **Patch Cylinder**, **Square Patch Cylinder**, **Patch End Cap**, **Patch Bevel**, **Classic
Patch Cone** or **Patch Sphere** (**Edit** > **Patch Shapes**, the **Create** menu above the views, the **Patches**
section of the **Tools** tab, or command search):

- The patch fills the selection's bounds along the active 2D view's depth axis: Z in **Top**, Y in **Front** and X in
  **Side**. A side thinner than one unit, such as a flat patch's, is widened by the grid. With nothing selected it
  fills the last selection's bounds instead, as Radiant's work zone does.
- It has Radiant's density: nine columns and three rows round a cylinder or cone, five columns for an end cap, three
  for a bevel, and nine by five for a sphere.
- It takes the material chosen on the **Textures** tab and **Natural** mapping by that material's image size.
- The selected brushes and patches go, in the same undo step, and the patch is selected. It joins the brush entity
  of the last selected brush or patch, or else the world. Selected entities and hidden objects are left alone, and a
  brush or patch on a locked layer stops the change.

For other densities, choose **Exact Patch Cylinder…**, **Exact Patch Cone…** or **Exact Patch Sphere…**, NetRadiant
Custom's **Exact** shapes, from the same places. A **Patch Density** dialog asks first:

1. Choose **Columns** round the ring, an odd number from 7 to 31 (13 to start), and **Rows**, from 3 to 31 along a
   cylinder or cone (3 to start) or from 5 to 31 from pole to pole of a sphere (7 to start). Each two columns are one
   span of the true circle round the ring, and each two rows of a sphere one span of its half circle from pole to
   pole; a cylinder's or cone's rows run straight along it. The dialog says which bounds the patch fills and what it replaces.
2. Tick **Square** to re-disperse the columns and rows once the patch is mapped, for a faceted shape.
3. Choose **OK**. The patch fills the bounds as above, its ring starting on the positive side of the first axis
   across, as NetRadiant Custom's **Exact** shapes do. **Cancel** changes nothing.

The dialog remembers your last choice for each shape. **Exact Patch Cone…** makes the straight cone.

**Add Patch…** is NetRadiant Custom's **Simple Patch Mesh**, <kbd>Shift</kbd>+<kbd>P</kbd> in the NetRadiant Custom
profile. It opens the patch editor with a plane across the top of the selection's bounds, square to the active view,
in the **Textures** material with **Cap Texture** mapping. Choose any **Shape**, its **Axis**, **Columns** and **Rows**
(3 to 31), **Segments**, **Bands**, sizes, **Mapping** and **Square**, then **Generate Shape**. Only the settings the
shape uses are enabled: **Rows** for a plane, cylinder or cone, and **Square** for the round shapes. With brushes or patches selected,
**Replace the selected brushes and patches** is ticked, so **Add Patch** puts the patch in their place in one undo
step.

New patches are mapped as Radiant maps them:

- **Natural** on curves: U runs along the columns and V down the rows, a texture repeat every image width or height
  at half a unit a texel, so the texture keeps its proportions along the surface.
- **Cap Texture** on planes: the texture is projected flat across the patch.
- The image size comes from the camera's loaded materials, the texture browser or the open package. When no image
  is found the patch is mapped as 64 by 64 texels, the size of NetRadiant Custom's missing-texture image, and the
  status bar says so; choose **Natural** in the **Surfaces** tab once the material is available.

On the command line, `map add-patch` maps new patches the same way, by `--texture-size W,H`, and `--mapping natural`,
`cap` or `stretch` chooses another layout. `map add-shape` with a patch shape and `--object` replaces brushes and
patches the same way. For an **Exact** shape, add `--ring-start exact`, and `--square` to tick **Square**:

```sh
slopstudio --cli map add-patch base.map --shape classic-cone --axis z --size 128,128,192 --texture textures/base/metal --texture-size 256,256 --output base-cone.map
slopstudio --cli map add-shape base.map --shape patch-cylinder --object brush:3 --object patch:1 --texture base/pipe --texture-size 128,128 --output base-pipe.map
slopstudio --cli map add-shape base.map --shape patch-sphere --sides 6 --bands 3 --ring-start exact --square --object brush:3 --texture base/orb --output base-orb.map
```

#### Cap, convert and deform patches

**Partial:** NetRadiant Custom's **Cap Selection** and **Deform…** and TrenchBroom's **Convert Selection to Patches**,
on Quake III maps.

To close the ends of curved patches, select them and choose **Cap Patch…** (<kbd>Shift</kbd>+<kbd>C</kbd> in the
NetRadiant Custom, GtkRadiant and Q3Radiant profiles):

1. Choose a **Cap style**. **Radial** closes a ring as a flat disc and an open arch along its chord. **Bevel**,
   **Endcap**, **Inverted Bevel**, **Inverted Endcap** and **Cylinder** are NetRadiant Custom's seams: Bevel fills a
   quarter round out to the corner opposite its curve, Endcap closes a half round, the inverted ones fill the space
   outside the curve to its corner controls, and Cylinder closes a ring with straight rows across it. They need
   boundaries of 3 or 5 control points for the bevels, 5 for the end caps and 9 for Cylinder, as Radiant's bevel,
   end cap and cylinder have; a patch whose boundary is another width is left uncapped and the status says why.
2. **Source patch** starts at **All selected patches** when several are selected; hidden patches are not offered.
   The first and last rows are capped unless you choose another **Boundary**.
3. The seam styles take the current material from the **Textures** tab, as Radiant's do, unless you choose another
   **Material**. **Planar** mapping projects the texture flat across each cap at **Map units per tile**; **Match
   boundary** keeps the boundary's texture coordinates.
4. Review the hatched caps in the preview and choose **Add Caps**. All caps are one undo step, each in its source's
   entity, and they are selected.

To turn brushes into patches, select them, or pick faces, and choose **Convert Selection to Patches**
(<kbd>Ctrl</kbd>+<kbd>P</kbd> in the TrenchBroom profile while the focus is in Levels, outside its text fields;
elsewhere, and in a field such as the map path, it stays **Go to File**). Each face becomes a flat 3 by 3 patch in its material, mapped as the face was; a face of more than four
corners becomes several patches, and a triangle one patch with an edge closed to a point. Selected brushes are
replaced, and picked faces keep their brush. The patches are selected and **Edit Vertices** turns on, so you can
reshape them at once. Hidden brushes stay as they are, a brush on a locked layer stops the change, and one **Undo**
brings the brushes back. When the material's image is not found, the patch is mapped as 64 by 64 texels and the
status bar says so.

To roughen patches, select them and choose **Deform Patch…**:

1. Set **Maximum**, in map units (64 to start), and **Axis** (Z to start). Each control point moves along the axis by
   a whole number of units from 0 to the maximum, chosen at random; a negative maximum moves them the other way.
2. **Seed** starts at a new random number each time, and **New Seed** draws another. The same seed, patches and
   settings give the same result, so note it to repeat a deformation.
3. Choose **Deform**. All patches change in one undo step; texture coordinates stay where they were, and hidden
   patches are left alone. The dialog remembers the maximum and axis.

```sh
slopstudio --cli map cap-patch base.map --patch 2 --patch 5 --style cylinder --texture base/pipe_cap --output base-capped.map
slopstudio --cli map convert-patches base.map --object brush:4 --texture-size 256,256 --output base-patches.map
slopstudio --cli map deform-patch base.map --patch 2 --max 16 --axis z --seed 7 --output base-rough.map
```

#### Rebuild brushes as prisms, cones and spheres

**Partial:** NetRadiant Custom's Brush menu shapes, on Quake-family maps. Select brushes, or a brush entity, and choose
**Make Prism…**, **Make Cone…** or **Make Sphere…** (**Edit** > **Brush Shapes**, the **Geometry** menu above the
views, the **Brush Shapes** section of the **Tools** tab, or command search), then give the number of sides. Each brush
is rebuilt in place within its own bounds, round on its larger side with a face square to the first axis, in the
material chosen on the **Textures** tab:

- a prism or cone runs along the active 2D view's depth axis: Z in **Top**, Y in **Front** and X in **Side**. A cone's
  base is at the low end and its point over the middle of the high end.
- a sphere keeps its poles on Z, with as many latitude bands as sides, up to 11 of each.

**Make 3-Sided Prism** to **Make 9-Sided Prism** do the same without asking. In the NetRadiant Custom profile they are
<kbd>Ctrl</kbd>+<kbd>3</kbd> to <kbd>Ctrl</kbd>+<kbd>9</kbd> while a 2D view or the camera has the keyboard and a brush
is selected; anywhere else, or with nothing selected, those keys still switch work modes.

The brushes keep their numbers, their brush entity, layer or group and their place in the file, and the selection stays
as it was. Their faces get a fresh default alignment and keep the brush's content flags. The whole change is one undo
step. Hidden brushes, and brushes too small for that many sides, are left as they were and named in the status bar; a
brush on a locked layer, or outside the open group, stops the change. `map add-shape --in-place --fit circle` does the
same from the [command line](manual/cli.md).

#### Create a brush from typed points

**Partial:** TrenchBroom's debug **Create Brush** as an ordinary command, on Quake-family maps. Choose **Create Brush
from Points…** (**Edit** > **Brush Shapes**, the **Create** menu above the views, the **Brush Shapes** section of the
**Tools** tab, or command search) and type four or more points. The new brush is the convex solid that encloses them.

1. Type the points in **Points**, in any of these forms. Each line can use a different one, and text after `//` is
   ignored:
   - `x,y,z` groups separated by spaces or semicolons: `0,0,0 128,0,0 0,128,0 0,0,64`
   - one or more `x y z` points per line
   - TrenchBroom's bracketed form: `(0 0 0) (128 0 0) (0 128 0) (0 0 64)`
2. **Add Selected Corners** appends the corners of the selected brushes, or of the picked faces, edges and vertices,
   in the same form [Copy Vertex Coordinates](manual/levels.md#copy-vertex-coordinates) writes.
3. Check the material in **Material**; it starts as the one chosen on the **Textures** tab.
4. Watch the status line and the preview. They say how many corners and faces the brush will have, and how many
   points add no corner because they lie inside the brush or on its faces. Points all in one place, on one line or on
   one plane cannot enclose a volume and are refused, as are more than 4,096 points or a result with more than 128
   faces or 256 corners.
5. Choose **Create Brush**.

The brush goes to worldspawn in the map's own face format, into the open group or the active layer, and is selected.
It is one undo step; a locked destination stops it, and a linked group's copies get it too. The dialog remembers the
last points you typed. `map add-brush --points` does the same from the [command line](manual/cli.md).

#### Assemble a brush from clicked points

**Partial:** TrenchBroom's **Brush Tool**, on Quake-family maps. Choose **Assemble Brush Tool** (<kbd>B</kbd> in the
TrenchBroom profile; **Edit** > **Brush Shapes**, the **Create** menu above the views, the **Brush Shapes** section of
the **Tools** tab, or command search). The 2D views and the camera share one set of points, drawn as squares, with the
outline or brush they make. While the tool is on, clicks add points instead of selecting.

In the camera:

- Click a brush face to add a point on the grid in that face's plane. Where no face is under the pointer, the point
  goes on the construction plane that **Draw Brush** uses, the work zone's floor unless you change it.
- Drag from a face to draw a rectangle on its plane, its corners rounded outwards to the grid.
- Double-click a face to add its corners.
- Hold <kbd>Shift</kbd> over a flat outline, which fills to show it can be picked, and drag to extrude it along its
  normal in grid steps.

In a 2D view:

- Click to add a grid point at the depth of the last point, or at the work zone's floor.
- Drag over empty space for a rectangle at that depth. Drag a point to move it, and any points drawn on top of it,
  across the view.
- <kbd>Shift</kbd>-drag a flat outline in a view that shows its side to extrude it: draw a rectangle in **Top**, then
  extrude it upwards in **Front**.

The points are checked in the background as you add them. The readout says how many corners and faces the brush will
have, or why there is no brush yet: fewer than four points, or points on one line or one plane. A dashed line shows
the outline while it is flat and a solid one the checked brush. Press <kbd>Enter</kbd> in any view, or choose **Create
Assembled Brush**, to add it in the material chosen on the **Textures** tab. As with **Create Brush from Points…**, it
goes into the open group or the active layer, is selected and is one undo step, and a locked layer stops it with a
message. The points then clear and the tool stays on.

<kbd>Backspace</kbd> or <kbd>Delete</kbd> removes the last point. <kbd>Esc</kbd> cancels a drag, then clears the points,
then leaves the tool; choosing another tool, such as the clip tool or a vertex mode, also leaves it. Hidden brushes
cannot be clicked. Up to 4,096 points within ±32768 units are kept. `map add-brush --points` with `--extrude dx,dy,dz`
builds the same brushes from the [command line](manual/cli.md). To type or paste exact points, use
[Create Brush from Points…](manual/levels.md#create-a-brush-from-typed-points).

#### Copy vertex coordinates

**Partial:** TrenchBroom's debug **Print Vertices** as an ordinary command. Choose **Copy Vertex Coordinates**
(**Edit** > **Brush Shapes**, the **Geometry** menu above the views, the **Vertices** section of the **Tools** tab, or
command search). With faces, edges or vertices picked in a component mode, it copies their corners; otherwise it copies
every corner of each selected brush, including the brushes of a selected brush entity. Hidden and filtered brushes are
left out, and the map does not change.

Each brush or component gets a comment line such as `// brush:3` or `// brush:3 face:2 base/metal`, followed by its
corners as `(x y z)` at full precision: the shortest decimal that reads back as exactly the stored value. The same text
goes to the **Activity** panel. Paste it into **Create Brush from Points…**, a script or a report.
`map brush-components` lists one or more brushes, with each face's corner coordinates, from the
[command line](manual/cli.md).

#### Work with layers

**Partial:** layers work on Quake, Quake II, Quake III Arena and Doom maps. Create and name them in the **Scene**
section of the **Outliner** tab; these commands use them straight from the views.

| To | Do this |
| --- | --- |
| Select whole layers | Select an object in each layer and choose **Expand Selection to Layers**, as in NetRadiant Custom. Every visible, unlocked object in those layers joins the selection, nested groups included. Closed groups stay whole, and a group with a hidden, locked or filtered member is left out; the status bar says how many. An open group keeps the result inside it. A brush entity joins through its brushes, and worldspawn belongs to no layer. |
| Leave a layer out of exports | Choose the layer in the **Scene** section and tick **Omit from export**. **Export Map…** then leaves it out; see [Import and export maps](manual/levels.md#import-and-export-maps). |
| Move objects to a layer | Choose **Move to Layer…** for a menu of the layers at the pointer, or the **Move to Layer** submenu of the right-click menu, as in TrenchBroom, and pick a layer. The selection moves as one undo step. A member of a closed group moves its whole group, and a brush of a brush entity moves the entity with its brushes. Objects moved into a hidden layer leave the selection. The layer the selection is in already, a locked layer, or locked objects grey the entry out with the reason. Close an open group first: layers hold whole groups. |

In the **NetRadiant Custom** profile, <kbd>Shift</kbd>+<kbd>Q</kbd> opens the layers menu and
<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Q</kbd> expands the selection: NetRadiant Custom's <kbd>Ctrl</kbd>+<kbd>Q</kbd> stays
**Quit** here. Other profiles leave both without keys; add your own in **Help** > **Keyboard Shortcuts**. Both commands
are in the **Select** menu above the views, on the **Tools** tab and in command search.

Expanding the selection adds an undo step in the TrenchBroom profile only, as **Select Siblings** does. Doom lines and
vertices belong to a layer only when you assign them, so expanding from a sector does not add its unassigned lines.
The command line does the same with `editor scene select --expand-layers` and `editor scene move-to-layer`; see
[Expand and move map layers](manual/cli.md#expand-and-move-map-layers).

#### Edit a group

In **Scene**, create a named group and choose **Assign selection**. Clicking any
member then selects the whole closed group, including nested and hidden members.
Transforms move the assembly together. Layers remain separate organisation
containers; they do not select as units.

Choose **Open Group** from **Select**, **Tools > Groups** or command search, or
double-click the group in a viewport. Its contents become editable and other
objects stay visible but cannot be picked or changed. Nested groups remain
closed until opened. The Scene breadcrumb and viewport label show where you are.
Open the containing group before editing individual vertices, edges or faces.

New objects and prefab placements join the open group. **Create in** stays fixed
while it is open. **Close Group** returns to its parent and selects the group;
**Close All Groups** returns to the map and restores the previous creation
destination. Scene has named Open/Close buttons. Double-clicking empty or outside
space also closes the current group when no editing gesture owns that action.

Opening and closing do not dirty the map or add undo steps. Closing cancels
pending component and clip drafts. Locks still apply, and an edit that would
change shared geometry outside the group is refused as a whole. Builds and
packages include the complete map. Group context is not saved between sessions.

**Duplicate**, offset arrays, copy/paste and prefab capture preserve complete
closed groups, nested groups and empty descendants. New groups receive fresh
identities and distinct sibling names. Duplicates stay beside their source;
pasted assemblies and prefabs join **Create in** or the open group. Opening a
group before copying its contents leaves that open ancestor out of the copy.
Partial object copies retain the usual object-copy behaviour. Each insertion,
including its hierarchy, is one undo step.

**Duplicate** on a linked group creates another member of its link set. Copying
one member to the clipboard or a prefab makes an independent group. Copying
two or more members of a set preserves their link with a fresh identity for
each insertion. Groups nested in a linked group are copied with it. Placing a
prefab that contains linked groups turns and moves their frames with it, at any
angle. Group visibility and locks are retained. Clipboard scene metadata that is stale or malformed is
refused before insertion.

Grouped prefabs use `.vprefab` version 2; flat version 1 assets remain supported.
Doom and UDMF thing duplication and arrays also preserve complete groups.
Doom geometry duplication, standalone empty-group copying and automatic removal
of emptied groups remain incomplete.

#### Repeat parts with linked groups

**Status: Partial.** Linked groups keep repeated parts of a level the same, as TrenchBroom's do: a row of pillars,
a window frame, a lamp with its light. Groups that share their content are linked groups, and together they form a
link set. None of them is the original: an edit to the content of any one is made to every other, each in its own
place. (Blender's **Duplicate Linked** is the same idea for meshes; Hammer's instances differ, as they draw another
map file.)

1. In the **Scene** section of the **Outliner** tab, type a name and choose **New group**, then select the objects
   and choose **Assign selection**.
2. Select the group (with it closed, clicking any of its objects selects it) and choose **Create Linked Duplicate**
   (the map views' right-click **Groups** menu, **Tools** tab, **Groups**, or command search;
   <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>D</kbd> in the TrenchBroom profile). The duplicate is a new group beside the first, named after it ("Pillar 2"), linked with it and
   selected. **Linked** follows both names in the **Scene** tree.
3. Move, rotate, mirror or scale the duplicate as a whole, at any angle. Only that group changes; it remembers how
   as its frame.
4. Open any of the groups and change it: edit a brush, a key or a texture's alignment, or add, delete or regroup
   objects. Every other group in the set takes the change at once, turned, mirrored or scaled into its own frame,
   and one **Undo** puts them all back. Inside an open group every change is shared, even one that moves all of its
   content.

Groups can sit inside linked groups. A linked duplicate copies them too and links each nested group with its copy,
so an edit inside a nested group reaches every copy of it; linked groups can hold linked groups. A group cannot hold
a group it is linked with.

While the selection holds a linked group, or one is open, the 2D views and the 3D camera draw a box around every group
of its set with its name, and arrows from the selected group to the others. The selected or open group's box is solid
and the rest of its set dashed. In the camera, boxes and arrows are drawn over the scene with a dark edge, and a name
shows where it fits beside its box, clear of the view's readouts and the selection's resize handles.
**Show > Linked Groups** draws every linked group, fainter, in both.

| Command | What it does |
| --- | --- |
| **Create Linked Duplicate** | Duplicates the selected group beside itself and links the two. **Duplicate** on a linked group adds another member to its set. |
| **Select Linked Groups** | Selects every group linked with the selected ones. |
| **Update Linked Groups** | Makes the rest of the set match the selected group, such as groups out of sync. |
| **Separate Linked Groups** | Takes the selected groups out of their set, keeping their content. Several chosen from one set stay linked with each other; a group left on its own is no longer linked. |
| **Extract Linked Groups** | Moves part of an open linked group, and its counterparts, into a new set. |
| **Add Protected Property…**, **Clear Protected Properties** | Keep entity keys local to one group, or share them again. |

A group out of sync no longer matches the rest of its set. That happens when one edit changes two members of a set
in different ways (SlopStudio keeps both edits, where TrenchBroom refuses the edit; values a member protects do
not count), or when an update passes a locked group by. The status bar and **Activity** say so; the **Scene** tree shows **Linked, out of sync**, the 2D
views and the 3D camera draw the group dash-dotted in the warning colour, and saving lists it. Edit one member again, or select the one
to keep and choose **Update Linked Groups**. The **Scene** section's **Linked duplicate**, **Separate**, **Update
linked** and **Select linked** buttons act on the group chosen in its tree.

Linked groups work on Quake-family maps. Links and frames are saved in the map's SlopStudio scene note, a comment at
the end of the file that other editors skip, so they see ordinary brushes and entities; maps saved by earlier
versions, whose frames were quarter turns and a mirror, still open. To keep groups and linked groups in a map you
also edit in TrenchBroom, see [Share layers and groups with TrenchBroom](manual/levels.md#share-layers-and-groups-with-trenchbroom).

Corresponding objects retain their identities through edits, **Undo**,
save/reopen and transfers of whole sets through copy/paste and prefabs. Creating or updating linked groups
remains one complete undo step even with a one-step history limit. If a
linked operation cannot fit the scene limits, it leaves the map unchanged.
For older linked maps, use **Update Linked Groups** once to establish
correspondence before using extraction or protected properties.

#### Share layers and groups with TrenchBroom

**Status: Partial.** TrenchBroom keeps its layers, groups and linked groups in the map itself, as `func_group`
entities with keys of its own (`_tb_type`, `_tb_id`, `_tb_name`, `_tb_linked_group_id` and `_tb_transformation`), and
an entity lists its protected keys in `_tb_protected_properties`. SlopStudio reads and writes the same keys, so a map
can go back and forth between the two editors with its groups intact.

- **Open** a map TrenchBroom saved: its layers, groups and linked groups appear in the **Scene** tree, each group in its
  layer, the linked groups with their frames and protected keys, so an edit to one reaches the others straight away.
  The `func_group` entities themselves are not listed as entities; their brushes become world brushes in the layer or
  group. A group named the same as a sibling gets a number ("pillar 2"), and TrenchBroom's name is written back.
  Linked groups that no longer match each other open out of sync, and the **Health** tab says which.
- **Save** a map that opened that way and it keeps TrenchBroom's form, so TrenchBroom opens it with the same layers,
  groups and linked groups. To give any map that form, choose **Level map with TrenchBroom groups (*.map)** as the file
  type in **Save As**; later saves keep it, and **Level map (*.map)** goes back to SlopStudio's note alone. A layer's
  colour and **Omit from export**, which SlopStudio does not show, are kept and written back.
- From the CLI, `editor scene save <map> --scene-format trenchbroom --output <file>` writes a map in TrenchBroom's
  form, and `--scene-format slopstudio` takes it out again; any other `editor scene` change accepts the same option.
  See [Command line](manual/cli.md).

A map saved with TrenchBroom groups still carries SlopStudio's scene note, after TrenchBroom's keys. While the note
matches the map, SlopStudio reads the note, because it also holds what TrenchBroom does not keep: hidden and locked
groups, which linked groups are out of sync and which objects correspond. TrenchBroom drops the note when it saves,
and SlopStudio then reads TrenchBroom's keys; a note that no longer matches the map is set aside, and the **Health**
tab says so. A map whose TrenchBroom entities share lines with other text opens with them as ordinary `func_group` entities, as
earlier versions opened it, and the **Health** tab says why.

#### Extract part of a set of linked groups

**Status: Partial.** Open a linked group, select some of its contents, then choose
**Extract Linked Groups** in **Tools > Groups** or command search. The selected
contents become a new set of linked groups across every member. Each original
group keeps its remaining contents. Later edits are shared within each set
independently.

Selecting a brush entity extracts all its geometry. Selecting only some of its
brushes or patches splits the owner, retaining that instance's entity properties
and protection on both halves. Each copy keeps its position, supported turn,
mirror, visibility and parent. Geometry and texture coordinates stay in place.
The operation closes the source group, selects its new counterpart, and keeps
the parent editing context open. One **Undo** restores both families, the original
selection and the open group.

A closed group inside the open one is selected whole. In every member it moves
into the new group with everything in it, keeping its link, frame, name and
visibility, so it stays linked with its counterparts. To take part of a nested
group, open that group instead. When the open group is itself inside a linked
group, every group linked with that one takes the same new structure and stays
in sync.

Every instance must be unlocked, contain the selected corresponding objects and
have some contents left behind; nested groups that move must be unlocked too.
Linked groups around the open group must each hold the same counterparts.
Assign each complete brush entity to its group; resolve geometry explicitly
assigned outside that group before extraction. Legacy or incomplete
correspondence requires **Update Linked Groups** first.
Cancellation, stale selection, scene limits and invalid ownership leave the map
unchanged. Preparation runs in the background with cancellable progress.

The shared CLI operation is:

```sh
slopstudio --cli editor scene extract-linked-groups assembly.map --context <group-UUID> --objects brush:6,entity:4 --output extracted.map --json
```

Use `editor scene list` on the current file to inspect node UUIDs and native
selectors; native object numbers can change when saving. To move a nested group,
list all of its objects in `--objects`. The extraction report returns durable
UUIDs for the new groups and counts the nested groups moved (`nestedGroups`).
Add `--dry-run` to validate without writing, or `--overwrite` to replace an
existing output. Extracted sets use the normal copy/paste and prefab workflows
from their containing editing context.
Native cross-platform acceptance remains an open gate.

#### Keep entity properties local to one linked group

**Status: Partial.** Open a group and select its entities. The entity inspector's
**Protected** column shows **Local**, **Shared** or **Mixed** with a check box.
Use <kbd>Tab</kbd>/<kbd>Shift</kbd>+<kbd>Tab</kbd> to navigate property cells.
Toggle the check box, or focus its cell and press <kbd>Space</kbd> or <kbd>Enter</kbd>, to
change protection for the selected entities. **Local** preserves that instance's
value when a corresponding linked entity changes. A protected key without a
value remains absent. These keys appear under **Protected keys without values**.

Use **Add Protected Property…** in **Tools > Groups** or command search to set a
key and value together. The corresponding entities of the other linked groups keep
their values or absence. Ordinary value edits still work in the inspector. Property keys follow
the editor's case-insensitive matching. Worldspawn properties cannot be protected.

Unchecking a key restores an existing value from an unprotected corresponding
entity, when available. Otherwise it retains the current value or absence.
**Clear Protected Properties** applies this rule to every protected key on the
selected linked entities. Each operation is one undo step. Clearing ignores
unlinked entities; their individual check boxes remain available. Locks and the
open group's editing boundary apply. An open property dialog refuses to commit
if its map, selection or project has changed.

Protection belongs to each group. A linked update preserves the destination's
value whenever either side protects that key, and retains the destination's own
protection flags. Save/reopen, duplication, clipboard and prefab transfers retain
the flags; separating a linked group retains them too. For older linked maps, use
**Update Linked Groups** before adding protection so correspondence is known.
The scene's authoring metadata stays in the native map's editor trailer; the
compiler and package workflows receive the actual entity values and asset paths.

The same services are available through the CLI:

```text
slopstudio --cli editor scene set-protected-property arena.map --objects entity:2 --key targetname --value local_relay --output local.map
slopstudio --cli editor scene protect-properties local.map --objects entity:2 --keys origin,angle --protected true --output protected.map
slopstudio --cli editor scene clear-protected-properties protected.map --objects entity:2 --output shared.map
```

Use `--protected false` to unprotect selected keys, `--value=` for an explicitly
empty value, `--context <group UUID>` to constrain the operation to an open group,
and `--dry-run` to validate before writing. Replacing a file requires `--overwrite`.
`editor scene list --json` reports each entity's protected keys. Native platform
keyboard/screen-reader acceptance and full TB/NRC parity remain unverified.

### Edit Doom-family maps

| To | Do this |
| --- | --- |
| Add things | Choose **Add Thing…** and give a DoomEd number, or drag a thing type from the **Things** tab onto the **Top** view. |
| Draw a sector | Turn on **Draw Sector** (<kbd>D</kbd>), click the corners, then click the first corner again or press <kbd>Enter</kbd>. <kbd>Backspace</kbd> removes the last corner and <kbd>Esc</kbd> drops the shape. **Add Sector…** takes corners typed as `x,y` pairs. New lines join existing vertices and split the lines they land on. |
| Make sectors from lines | Turn on **Make Sector Mode** (**Tools** tab, **Sectors and Lines**) and click inside any closed shape of lines in the **Top** view, as in Doom Builder's Make Sectors mode: the area becomes a new sector, islands of lines inside it included, and lines that faced nothing there open onto it. Clicking inside an existing sector makes it anew. <kbd>Esc</kbd> turns the mode off. |
| Split or flip lines | **Split Linedefs** splits each selected linedef at its middle; **Flip Linedefs** turns it round, sides and all. |
| Curve lines | **Curve Linedefs…** bends each selected linedef into the number of **Segments** you choose, along an arc whose middle **Bulge**s towards the line's front side (a negative bulge, its back), as Doom Builder's curve mode does. Texture offsets carry on along the pieces. |
| Merge vertices | Select vertices, picking the one to keep last, and choose **Merge Vertices**. |
| Join or merge sectors | **Join Sectors** makes the selected sectors one sector, the one picked last. **Merge Sectors** also removes the lines between them, except lines with a special or tag. |
| Make doors | **Make Door…** turns the selected sectors into doors, as Doom Builder does, with the door, track and ceiling textures you choose. |
| Raise and lower | In a 2D view, <kbd>Page Up</kbd> and <kbd>Page Down</kbd> move floors by 8 units, <kbd>Ctrl</kbd> moves ceilings instead, and <kbd>Shift</kbd> makes the step 1. **Brighten Sectors** and **Darken Sectors** change light by 16. In the camera, as in Doom Builder's visual mode, **Raise Surface at Crosshair** and **Lower Surface at Crosshair** move the floor or ceiling you aim at by 8, and **Brighten Sector at Crosshair** and **Darken Sector at Crosshair** change its light, and **Nudge Texture Left**, **Right**, **Up** and **Down at Crosshair** slide the texture of the wall you aim at by one unit. With **Drag Textures in Camera** on, drag a wall's texture with the left button and it follows the pointer, the camera showing it as you go; letting go makes one undo step, and <kbd>Esc</kbd> puts it back. They are in the **Geometry** menu, the **Tools** tab and command search, and you can give them keys in **Help** > **Keyboard Shortcuts**. |
| Align textures | **Align Textures at Crosshair** lines up the walls joined to the one you aim at in the camera that show the same texture, as Doom Builder's auto-align does: the texture runs on across each join and its rows stay level where floors and ceilings change. In a 2D view, **Align Wall Textures** starts from the first selected linedef and keeps to the selected linedefs when you select several. One undo step. |
| Grade sectors | Select three or more sectors in order and choose **Gradient Floors**, **Gradient Ceilings** or **Gradient Brightness**. |
| Edit fields | The **Inspector** edits a thing's type, angle, position and flags, a sector's heights, flats, light, special and tag, a linedef's special, tag or Hexen arguments, flags and both sides' textures and offsets, and a vertex's position. |
| Delete | <kbd>Delete</kbd> removes the selected things, vertices, linedefs or sectors. |

Edits that move or add lines and vertices leave the map's nodes out of date: rebuild them on the **Build** page before
you play. Raising, lowering and grading keep the nodes current.

For UDMF maps, choose **Edit** > **UDMF Properties…** to change any property of the map or of one object, keeping
comments and unknown fields. When a sector (`sector:<id>`) is loaded, the **Surface & Slopes** tab provides visual
controls for **Heights & Light**, **Flat Alignment** (panning, scale and rotation) and **Slope Plane** authoring
(**Pitch**, **Direction** and **Pivot** coordinates, staging `floorplane_*` / `ceilingplane_*` equations or flattening
them). The 3D camera renders UDMF plane slopes, triangular vertex heights (`zfloor` / `zceiling`), flat transforms and
per-tier wall offsets and scales, and supports 3D **Paint**, **Sample** and **Textures** drag-and-drop on UDMF floors,
ceilings and walls. Adding things from the **Things** tab, 2D or 3D floor drops, **Add Thing…**, **Place at Camera
Surface** and the CLI works losslessly and preserves fractional coordinates. Moving, rotating, mirroring, snapping and
resizing work too, and **Duplicate Selection** and **Duplicate with Offset…** copy existing things, including their
optional height. Copies keep game IDs and action arguments, so review these in **UDMF Properties…** when a copy needs
independent behaviour. Ordinary thing additions and copies keep nodes current; polyobject controls require a node
rebuild. Deleting UDMF things and creating or copying UDMF sector geometry remain planned.

### Edit idTech4 maps

Doom 3, Quake 4, Prey and The Dark Mod maps (idTech4) open on the **Levels** page with the same brush, patch and entity
tools as Quake III maps, and follow idTech4's own rules where the games differ.

> [!NOTE]
> **Status: Partial.** idTech4 maps open, edit and save, and the tests cover them with small maps the tests write
> themselves. Nothing here has been tried on maps from the games yet.

#### Open and create idTech4 maps

- A `.map` file that starts with a `Version` line (`Version 2` for Doom 3, Prey and The Dark Mod, `Version 3` for
  Quake 4) opens as an idTech4 map; **Map Info** shows it as **idTech4 MAP (Version 2)**. To open a map without that
  line as idTech4, choose **idTech4** in the engine list on the document bar and choose **Reload**.
- **File** > **New Map…** offers **Doom 3**, **Quake 4**, **Prey** and **The Dark Mod**. The starter room is caulked
  with `textures/common/caulk` and holds a named player start and a light with a `light_radius`. On the command line:
  `slopstudio --cli map new --game doom3 --preset room --output ./maps/test.map`.
- An unedited idTech4 map saves byte for byte, its `Version` line included.

#### Brush entities and their origin

idTech4 stores the brushes and patches of every entity except worldspawn relative to that entity's `origin`, turned by
its `rotation`. SlopStudio shows them where the game draws them and converts them back when it saves:

- Moving a brush entity moves its brushes and its `origin` together; the file keeps the brushes around the origin.
- Typing a new `origin` or `rotation` in the **Inspector** leaves the brushes where they are in the world, and the next
  save writes them around the new origin, so the game draws the entity where you see it.
- Copied brushes hold world coordinates on the clipboard. **Export Selection as Map** writes an idTech4 file, with its
  `Version` line and each entity's brushes around its origin.
- New brushes are written as `brushDef3`, and the studio's own defaults such as `common/caulk` take idTech4's full
  name, `textures/common/caulk`.

#### Names, targets and binds

- Every idTech4 entity has a unique `name`. New entities are named after their class (`light_1`), copies and pasted
  entities get a free name, and a brush entity's `model` key follows its name. **Make Brush Entity** also gives the new
  entity a `model` key and puts its `origin` at the middle of its brushes, as DoomEdit does.
- Arrows run from `target`, `target1`, `target2`… and `bind` keys to the entity with that `name`; a dotted arrow is a
  bind. **Select Connected Entities** follows the same keys.
- **Connect Entities** gives each source the next free target key (`target`, then `target1`, `target2`…) and keeps the targets it
  already had.
- In the **Inspector**, a target or bind value suggests the names in the map, and the row's menu has **Find Entity Named
  …**. A `gui`, `gui2` or `gui3` row has **Open GUI in Code** when the file is in the map's game folder or the project.
- Turning a model, light or other point entity writes its `rotation` key. A turn about the vertical axis updates
  `angle` instead when the entity has one and no `rotation`.

#### Lights

Select an idTech4 light to see what it lights in the 2D views and the camera: a dashed box of its `light_radius`, with
a cross in the 2D views where its shadows are cast from (`light_center`), or the dashed pyramid of a projected light from
its `light_target`, `light_right` and `light_up` keys, clipped by `light_start` and `light_end`. A selected entity with a
`curve_` key, such as a `func_splinemover`, shows the path it follows, with a square at each control point in the 2D
views.

To change a light, select it and choose **Edit Light…** (command palette, or the entity commands of the **Edit** menu):

| Setting | What it writes |
| --- | --- |
| **Kind** | **Point light** (`light_radius`, `light_center`) or **Projected light** (`light_target`, `light_right`, `light_up`, and with **Start** and **End** ticked, `light_start` and `light_end`); switching takes the other kind's keys off |
| **Radius**, **Shadow centre** | Half the size of the lit box on each axis, and where shadows are cast from, relative to the light |
| **Parallel rays** | `parallel`, light from one direction, as from the sun |
| **Colour** | `_color`, red, green and blue from 0 to 1; **Choose…** picks one |
| **Material** | `texture`, the light material that shapes the light |
| **Casts shadows**, **Lights specular highlights**, **Lights diffuse surfaces** | `noshadows`, `nospecular` and `nodiffuse` when cleared |

**OK** writes only the keys that change, as one step you can undo.

#### What idTech4 maps cannot do yet

- TrenchBroom layer and group storage is not offered for idTech4 maps; layers and groups are kept in SlopStudio's own
  note. Prefabs work: a prefab made from an idTech4 map is an idTech4 map itself, and placing one gives its entities free
  names.
- Faces written with three points (an older form some converted maps use) are read in world coordinates, as id's loader
  reads them.
- The camera has no Doom 3 lighting mode. Curves are shown but not edited by handles; change their keys in the
  **Inspector**. Light radii and projections are edited in **Edit Light…** or as keys, not by dragging.

### Undo, redo and recover

- **Undo** (<kbd>Ctrl</kbd>+<kbd>Z</kbd>) and **Redo** (<kbd>Ctrl</kbd>+<kbd>Y</kbd> or
  <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Z</kbd>) step through map edits; their buttons sit at the start of the view
  toolbar. The **History** tab lists every edit; press <kbd>Enter</kbd> on a step to go back or forward to it.
- Map undo is separate from package undo on the **Packages** page.
- In the **TrenchBroom** profile, object picks, **Select All**, **Select None**,
  **Invert Selection**, selection from the object/scene lists and opening or
  closing groups also enter this history. Undo restores selection order and the
  group being edited. These steps do not mark the map modified; every history
  position with the saved contents is labelled **saved**. Choosing a different
  selection after Undo starts a new branch and discards Redo. Repeating the same
  selection keeps Redo. NRC and the default profile keep selection and group
  navigation outside history. Face/component picks, visibility and filters do
  not yet have complete TB selection-history behaviour.
- SlopStudio saves a recovery checkpoint of a changed map every minute. **File** > **Recover Maps…** lists the
  checkpoints; **Restore** opens one as unsaved work and never replaces your map file. The window's check box turns
  checkpoints on or off. Checkpoints stay on your computer.

### Copy and paste between editors

In a Quake-family map, <kbd>Ctrl</kbd>+<kbd>C</kbd> copies the selected entities, brushes and patches as plain `.map`
text, the same entity and brush blocks that TrenchBroom and the Radiant editors exchange. <kbd>Ctrl</kbd>+<kbd>V</kbd>
adds `.map` text from the clipboard at its own coordinates and selects it, whichever editor it came from, and
<kbd>Ctrl</kbd>+<kbd>X</kbd> cuts. **Paste with Offset…** previews the pasted objects at an offset you type. Pasted
brushes keep the face format they were copied in, so paste between maps that use the same format. Doom maps have no
clipboard; use **Duplicate Selection** for things.

### Import and export maps

**Partial:** these commands work on Quake, Quake II and Quake III Arena maps, and are largely untested in real
projects. They are in the **File** menu, the **Create** menu above the views, the **Tools** tab and command search; no
editor profile gives them a key, as in NetRadiant Custom and TrenchBroom.

| To | Do this |
| --- | --- |
| Bring another map into this one | Choose **File** > **Import Map…** and pick a `.map`. SlopStudio reads it in the background and shows what it adds: entities, brushes, patches, groups and layers. Names this map already uses, such as a `targetname` of `door`, get the next free number (`door1`), so the imported links keep pointing at each other; clear **Rename entity names the open map already uses** to keep them. **Import** adds everything at its own coordinates as one undo step and selects it. |
| Import a compiled map | In a Quake III-family map, pick a `.bsp` in **Import Map…**. SlopMap3's convert profile turns it into a `.map` first, in the format of this map's brushes, for the game the file was compiled for (Quake III Arena, Return to Castle Wolfenstein, Enemy Territory, Jedi Knight and others; the project's game decides between games that share a format), with the project's game folder. The window shows the command it ran, and SlopMap3's exit code when it stops without saying why. SlopMap3 must be built or set up in **Compilers**; Quake and Quake II `.bsp` files cannot be converted. |
| Save the selection as a map of its own | Choose **File** > **Export Selection as Map…**. The selected world brushes and patches go inside a worldspawn with this map's keys, followed by the selected entities. Choose **Level map without worldspawn keys** as the file type to leave the keys out. |
| Write a copy without some layers | In the **Scene** section of the **Outliner** tab, choose a layer and tick **Omit from export**; the tree marks it **Omitted from export**. Then choose **File** > **Export Map…**. The copy leaves those layers out, with their groups and objects; the open map keeps its own file and stays as it was. |

Import Map, as in NetRadiant Custom:

- The other map's worldspawn brushes and patches join this map's worldspawn, and its worldspawn keys are left out.
- Complete groups and linked groups keep their structure. Layers are not recreated: everything joins the layer you
  create in, or the group you have open. A locked layer refuses the import.
- Maps whose brushes use a different face format, such as Valve 220 into a classic map, are refused; convert one of
  them first. Patches need a Quake III map.
- There is no clipboard size limit: the whole file is read as a map.

Export Map, as in TrenchBroom, refuses the open map's own file. **Omit from export** is an undoable change to the
layer, saved with the map and written as TrenchBroom's own key, so TrenchBroom sees the same setting. Saving, building
and packaging still include omitted layers. Doom maps can be exported whole, without leaving layers out.

#### Export geometry to a modeller

**Partial:** OBJ export works on Quake, Quake II and Quake III Arena maps and is largely untested in real projects.

| To | Do this |
| --- | --- |
| Take the whole map into Blender or another modeller | Choose **File** > **Export Map as OBJ…**, check the file name and choose **Export**. SlopStudio writes a Wavefront `.obj` with a `.mtl` material library beside it. Hidden objects and layers marked **Omit from export** are left out. |
| Export only part of the map | Select brushes, patches or brush entities and choose **File** > **Export Selection as OBJ…**. |
| Keep tool materials out | Leave **Ignored materials** as it is: faces with caulk, clip, trigger, hint, skip, origin, nodraw and the other tool materials are not written. Add a name on its own line to leave out more; **Restore Tool Materials** brings back the list. |
| Choose how the mesh is split | Set **Group faces** to **By brush and patch**, **By material** or **Into one mesh**. Clear **Write objects (o) instead of groups (g)** for importers that want groups. |
| Get textures in the modeller | Open the game's package or folder first, so the material library names each image. **Material paths** writes them as the game loads them, or relative to the folder of the `.obj`. |

The geometry is the 3D view's: brush faces as single polygons (or triangles with **Split faces into
triangles**), patches as their tessellated quads, with the same texture coordinates. View filters do not apply: a
kind you have filtered out of the views is still written, as TrenchBroom does, so hide objects (**Hide Selection**)
or list their materials under **Ignored materials** to leave them out. Corners that meet are shared within each
object while **Weld shared corners** is on. The file is Y up, as modellers expect; tick **Keep the map's Z-up axes**
to keep the map's own axes. Positions are in map units, one map unit to one OBJ unit, with no scaling: Blender reads
one OBJ unit as one metre, so a 64-unit room arrives 64 m wide. Set the scale when you import, for example 0.03125
(1/32) or 0.0254 (one unit as one inch). If the file name has spaces, the material library takes the name with
underscores (`my room.obj` uses `my_room.mtl`), because the OBJ format separates library names with spaces. Materials whose image the open package does not hold are written with
64 × 64-texel coordinates and a plain colour, and the export lists them. Placed models, point entities and Doom maps
are not exported. The window remembers its choices until SlopStudio closes, and replacing files keeps the old ones in
`.slopstudio/map-backups`.

### Save your work

1. Choose **Save** in the header, or **File** > **Save Map** (<kbd>Ctrl</kbd>+<kbd>S</kbd> while the page has focus).
   SlopStudio writes the map back to its own file, after copying the old file into `.slopstudio/map-backups` beside it.
2. A new map, or one opened from a package, asks for a location first.
3. To write a separate file instead, choose **File** > **Save Map As…** (<kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>S</kbd>).
   SlopStudio suggests the name with `-edited` added and keeps editing the new file.
4. To discard unsaved edits and reload the map as last saved on disk, choose **File** > **Revert Map**. SlopStudio asks
   before discarding unsaved edits; a clean map reloads straight from disk.

> [!IMPORTANT]
> **Save** replaces the file you opened, keeping a backup of the old content. Use **Save Map As…** to leave the
> original untouched, for example for a map inside a game installation.

Saving runs in the background with a **Cancel** button; a cancelled or failed save leaves the destination unchanged.
If the file changed outside SlopStudio after you opened it, **Save** refuses: use **Save Map As…**, or **Reload** to
read the outside version. A map is always saved in the format it was opened in. A WAD is written whole, with its other
maps and lumps kept. SlopStudio does not convert between Doom and Quake formats or between face formats, apart from the
optional Valve 220 conversion.

A Quake-family map from an older editor can hold accented letters or symbols in an 8-bit code page rather than UTF-8,
for example in a level name or a message. SlopStudio keeps those bytes as they are when you save. If you add a
character that no 8-bit page holds, the map is saved as UTF-8 instead and the save report says so.

In Quake-family maps, a brush you reshape keeps its place in the file. Component moves, the brush editor, split
extrusion, clipping, CSG and wrap/merge write the changed brush back where the original stood, so the brushes after it
keep their order and the "entity N, brush M" numbers a compiler reports or **Find Brush by Number…** uses. When an edit
makes several pieces, the first piece takes the original's place and the others join the end of the same entity, as
NetRadiant Custom adds a split fragment. New brushes, copies and pastes also go at the end of their entity, so a brush
added to worldspawn still shifts the numbers of brushes in later entities.

### Check maps and entities

- **Health tab.** Lists map problems, geometric and structural health checks, entity problems, leaks and compiler checks,
  with its tab badge reflecting active health, entity, leak, texture and script problems. With a package open, it also
  checks every texture the map uses. On Quake-family maps, checks detect duplicate brushes, micro or degenerate brushes,
  duplicate or redundant planes (with hull-preserving redundant-plane pruning), off-grid vertices, broken texture axes,
  mixed brush content flags, empty brush entities, empty scene groups, and objects outside soft bounds. On Doom, Hexen
  and UDMF maps, checks detect unclosed sectors, inverted sector heights, zero-length linedefs, two-sided linedef flag
  mismatches (binary `0x0004` and UDMF `twosided`), missing wall textures (exempting double-sky ceilings), unused
  vertices and unused sectors. Filter the list with the **All**, **Errors**, **Warnings** and **Fixable** chips or the
  search box. Selecting a row highlights its affected bounds in both the 2D views and the 3D camera; press
  <kbd>Enter</kbd> or double-click to select all affected objects and frame them, or open the group in the **Outliner**.
  Use **Fix**, **Fix All** (all fixable, selected kind, or current selection), **Ignore**/**Unignore**, and **Ignored**
  above the list, or choose **Tools** > **Repair Map Health Issues**; each repair is one undo step and ignored issue IDs
  are saved on Quake-family worldspawn (`_slopstudio_ignored_issues`). The same checks and repairs are available through
  `slopstudio --cli map repair`.
- **Map tab.** **Worldspawn** edits the map's own keys; **Add Key…** suggests the ones its definition knows.
  **Checklist** shows what a build needs and what is missing, such as a player start, lights, a title, a `wad` key
  for Quake or deathmatch starts for Doom, and placed model collision that is out of date with its model; press
  <kbd>Enter</kbd> on a row to go to what it is about.
  **View** > **Level Sidebars** > **Show Map Statistics** and **Show Worldspawn Keys** open the tab with that section
  expanded and the keyboard in its list; both are in command search and can be given keys.
- **Map Info.** **Partial.** Choose **View** > **Level Sidebars** > **Map Info** (<kbd>M</kbd> in the NetRadiant
  Custom profile, also on the **Tools** tab) to open **Statistics** at its class table, as NetRadiant Custom's Map
  Info does. The totals count brushes, patches and entities, the entities that reach the game, and group entities:
  worldspawn and the entities that hold brushes or patches. An entity reaches the game unless the compiler drops it
  (lights, `misc_model`, `info_null`) or merges it into the world (`func_group`, `func_detail`, `_decal`), by
  NetRadiant Custom's rule. The table lists every class with its count and how many reach the game; choose a heading
  to sort by it, and press <kbd>Enter</kbd> on a class to list its entities in the **Outliner**. On a Doom map it
  counts thing types, in number order. A map saved in TrenchBroom's format keeps each layer and group as a
  `func_group` entity: SlopStudio counts those as layers and groups, not entities, and lists them on a line of their
  own (**Layer and group entities**), so its entity and `func_group` totals are lower than NetRadiant Custom's by that
  number. Neither reaches the game.
- **Layers.** The **Map** tab's **Layers** section lists each layer with its objects and groups, and says in words
  whether it is hidden, locked, left out of exports or where new objects go. Press <kbd>Enter</kbd> on a layer, or
  choose **Manage Layers**, to work on it in the **Outliner**'s **Layers and Groups** section.
- **Map Properties.** **Partial.** Choose the map's soft bounds as TrenchBroom does: **No soft bounds**, **The game's
  bounds** (±4096 for Quake and Quake II maps, ±65536 for Quake III Arena maps) or **Custom bounds**, with each corner
  typed as three numbers or one number for all three. The section says how many objects lie outside. The choice is
  saved in worldspawn's `_tb_soft_map_bounds` key, so TrenchBroom reads the same bounds, and each change is one undo
  step. SlopStudio lists objects outside the soft bounds on **Health**, and **Show** > **Soft Bounds** (**View** > **Show Soft Map Bounds**) draws the bounds box in the 2D views and 3D camera.
- **Mods.** **Available.** Open **Mods**, choose one of the game installation's other folders or type a folder name,
  and choose **Enable**; the buttons under the list disable the chosen mod or move it up or down. The list is saved in
  worldspawn's `_tb_mod` key, which TrenchBroom reads too. SlopStudio resolves each enabled mod folder against the
  selected game installation (falling back to the folder beside the open package or map), mounts its packed archives in
  name order followed by its loose files above the base game packages and below the open package (later mods in `_tb_mod`
  overriding earlier ones), refreshes the 3D camera, material/shader evaluator, surface tools and **Textures** browser,
  and reports any missing mod folders clearly in the **Mods** status line. The folders offered follow the installation in use.
- **Map settings with a group open.** **Map Properties**, **Mods** and the **Worldspawn** keys belong to the whole
  map, so they change while a group is open, as in TrenchBroom, and the group stays open. Other edits outside the
  open group are still refused.
- **Entity definitions.** On the **Map** tab, give a Radiant `.def`, Valve `.fgd` or Quake III `.ent` file, or a
  folder of them, under **Entity Definitions** and choose **Load** (**Browse** picks a file). Left empty, SlopStudio
  looks in the project's `.slopstudio/definitions`, `definitions`, `defs`, `scripts`, `base/scripts` and `entities`
  folders. **Project** > **Load Entity Definitions…** does the same. The map is then checked for unknown classes,
  undeclared keys, invalid values, missing required keys, unknown spawnflags, and targets that name nothing. An `.ent`
  file lists placed entities only, so it cannot check key types or spawnflag names. Opening a definition file from
  **Go to File**, a drop or the command line sets this path only when it is empty; otherwise the file opens as text
  in **Code** with a **Use as Entity Definitions** notice, and a `.ent` in a `maps` folder (a map's own entity lump)
  always opens as text.
- **Definitions and code.** With one entity selected, the inspector's **Defined in** row opens the class's
  definition at its line, and a **Spawn function** row opens the project's code that spawns it in **Code**: the
  QuakeC function named after the class, or `SP_<class>` in C game code, found in the open Code tabs and the
  project's code index. Before the project's code has been read, the row says **Find in project code**; activate it
  to read the code (listed in the Activity Center), and the row then names the function. In **Code**, **Find Maps
  Using Class** lists the project maps that place a class.
- **idTech4 entity definitions.** **Partial.** For a Doom 3-family map (one with a `Version` header), SlopStudio reads
  the game's own `entityDef` declarations: the `def/*.def` files of the selected idTech4 game installation's `.pk4`
  packages and base folder, then those of the project folder (its `def/` folder and its own `.pk4` packages). It
  follows Doom 3's order: a later package replaces an earlier package's file of the same name, a loose file replaces
  a packaged one, the files are read in name order, and the first declaration of a class wins. The reading runs in
  the background, with the status bar's **Activity** ring turning, and starts by itself when such a map opens; it runs
  again when the project or the installation changes. You can also give a `def` folder, a `.def` file or a `.pk4`
  package under **Entity Definitions** and choose **Load**. Each class takes its kind, colour, size, description and
  key types from the editor keys DoomEdit reads (`editor_color`, `editor_mins`/`editor_maxs`, `editor_usage`,
  `editor_var`, `editor_bool`, `editor_snd`, `editor_mat` and the rest), its defaults from the declaration's own keys,
  and everything it inherits through `inherit`. Declarations without editor keys, or with `editor_ignore` or
  DarkRadiant's `editor_visibility` `hidden`, stay out of the class lists; the game can still spawn them. The
  **Inspector**'s **Defined in** row names the `.def` file. SlopStudio is pre-alpha and this has only been tried on
  small test files, not on a game's real data.
- **idTech4 checks.** **Partial.** An idTech4 map is checked by idTech4's rules rather than Quake's: every entity
  but worldspawn should have a `name`, and names must be unique (the game refuses to load a map with two entities of
  one name); `target`, `target1` … and `bind` must name an entity, and an entity must not target or bind itself; an
  entity that owns brushes or patches needs a `model` key equal to its name, because `dmap` names the compiled
  brushes after the entity and the game shows only what `model` names; a light, or an entity with brushes, without a
  name stops `dmap`; and a class needs a `spawnclass` or `spawnfunc` for the game to spawn it. A worldspawn
  `forceEntityNames` key, which names every unnamed entity as the map loads, quiets the missing-name checks.
- **Built-in classes.** With no definitions found, a Quake-family map is checked against the classes of the stock
  game it looks like: Quake, Quake II or Quake III Arena, taken from id Software's GPL game code, with the
  Quake compiler classes SlopMap2 inherits from ericw-tools, such as `func_detail`. A mod's own classes read as unknown until you load its
  definitions, and **Health** and the **Checklist** say which classes were used. An idTech4 map with no game or
  project `entityDef` files gets a minimal built-in set of its core classes (worldspawn, player starts, `light`, the
  common `func_`, `trigger_` and `target_` classes, `path_corner`, `speaker` and `info_location`), written from id
  Software's GPL DOOM-3 game code; a game's own definitions carry far more and always replace it.
- **Dependencies.** Choose **Dependencies** in the header. The scan reads the package or asset folder open on the
  **Packages** page or, with none open, the project's folders. It lists textures, shader images, models, model
  materials and sounds, marking missing and ambiguous ones; with the game's assets indexed (see
  [Package and release](manual/releases.md#before-you-start)), references the game provides show as **Provided by the
  game**. Tick **Problems only** to filter, **Select in Map** to find the objects that use an asset, and **Copy
  JSON** for the full report. **Export Assets…** writes the resolved files of a package to a new package; when the
  scan read the project, **Package Map…** releases the map instead. On an idTech4 map (Partial) it reads the
  package's decl files instead of shader scripts and also lists model decls with their meshes, animations and
  skins, `skin` and `skin_*` skins, `s_shader` and `snd_*` sound shaders with their sound files, `gui` files, a
  light's `texture`, `mtr_*` materials, `def_*` entityDefs, `fx`, particles and the map's own `.script`. A decl only
  the game declares shows as missing unless the review is given the game's decls; compiled `.proc`, `.cm` and
  `.aas` files are build outputs and are not listed.
- **Package Map.** Choose **Package Map** in the header to release the map with its build and every custom asset it
  uses, leaving the game's own files out. See [Package and release](manual/releases.md).
- **Leaks.** **Build** > **Load Leak Trail…** draws a compiler `.pts` or `.lin` file over the map.
- **Portals.** **Build** > **Load Portal File…** outlines the vis portals of a compiler `.prt` file (PRT1, PRT1-AM or
  PRT2) in the 2D views and the camera, to see where visibility is cut and where detail or hint brushes would help.
  **Clear Portals** removes them.

### Build and test the map

- On the document bar, pick a compiler profile and choose **Run Profile** to review and run a compile of the open map.
  The compiler reads the saved file, so SlopStudio asks you to save first. **Copy CLI** copies the matching command.
  The profile you run is remembered for that game (Quake, Quake II, Quake III Arena or Doom), and the next map of the
  game opens with it chosen when it can compile that map.
- **Build** > **Run Last Build** runs again the build you ran last for the project, on the open map: the build
  pipeline, with its launch when it was **Build and Launch**, or the **Run Profile** compile. In the NetRadiant Custom
  profile it is <kbd>F5</kbd>, as there, and **Build and Launch** has no key. **Build** > **Re-run Last Compile**
  replays the open map's newest saved compile exactly as it ran, as TrenchBroom's **Re-run Compilation** does; it is
  available once the map has one. Both run without leaving Levels, and the **Tools** tab's **Region and Build** group
  holds them with **Launch Game**. A saved run, like a project, can come from someone else: when its program is not
  one of your configured compilers, SlopStudio shows the command line and runs it only if you choose **Trust and
  Run** (see [Build and launch](manual/build-and-launch.md#when-a-build-asks-before-running-a-program)).
- **Launch Game** from Levels shows the launch review, with the exact command line, over the map. The launch uses
  the **Launch and Test** settings on the **Build** page, including your own launch profiles and extra arguments;
  see [Build and launch](manual/build-and-launch.md#launch-the-game).
- On the **Build** page, **Use Open Map** builds the map open in Levels and follows it when you open another.
- For Quake, Quake II and Quake III maps, **Build** > **Prepare Build Workspace…** captures the map, unsaved edits
  included, with the open package into a new build folder. **Use in Build** makes it the build input; **Publish
  Prepared Build…** and **Deploy Prepared Build…** package and install the result.

[Build and launch](manual/build-and-launch.md) covers compilers, pipelines, node builders and launching the game.

### Generate a level (optional)

**Generate** in the header plans and builds a sealed level from a short description for Quake, Quake II, Quake III or
Doom. Under **Who plans the rooms**, **The rules, on this machine** needs no AI; **The text model** uses your configured
model, which it names once it is ready, and needs a description to plan from; with it chosen, **AI Settings…** beside
**Preview Request…** opens the AI settings. You review the layout, then open it in Levels as a new, unsaved map or
save it.

**Generator** chooses who builds it:

| Generator | Games and modes | What you get |
| --- | --- | --- |
| **Studio blockout** (Available) | Quake, Quake II, Quake III, Doom; single player, deathmatch, duel | Rooms on a grid of sealed cells, themed textures, liquid pits, monsters |
| **Quake-MapGen** (Partial) | Quake, Quake II, Quake III; single player, deathmatch, duel, capture the flag | Ranked layouts with stairs and raised crossings, a choice of **Map format**, and an **Analysis** of navigation, visibility and lighting |

Quake-MapGen reads the theme from the description, so **Theme**, **Liquid**, **Monsters** and
**Use the project's textures where they fit** are hidden while it is chosen; **Intensity** and **Map format** appear
instead, and **Rooms** goes up to 32 rather than 16. Its findings are advisory: read them under **Details** >
**Analysis**, and keep its full report with **Save Report…**. **Edit with AI** asks your text
model for changes to an open Quake-family map and lists each proposed edit for review before anything changes. AI is
off by default; see [AI assistant](manual/ai.md).

### Work from the keyboard

Every command is also in the menus and in command search. Your [editor profile](manual/editor-profiles.md) can change these
keys, and your own keys in **Help** > **Keyboard Shortcuts** take priority over both. Every Levels command is also
listed, with a short description, in the shared command registry that `slopstudio --cli ui semantics --json` prints,
so scripts and editor profiles name each one by the same id, such as `map.vertex-tool` for **Edit Vertices**.

<details>
<summary>All shortcuts on the Levels page (SlopStudio Default profile)</summary>

| Action | Shortcut |
| --- | --- |
| Open Map / New Map | <kbd>Ctrl</kbd>+<kbd>M</kbd> / <kbd>Ctrl</kbd>+<kbd>N</kbd> |
| Save Map / Save Map As | <kbd>Ctrl</kbd>+<kbd>S</kbd> / <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>S</kbd> |
| Undo / Redo | <kbd>Ctrl</kbd>+<kbd>Z</kbd> / <kbd>Ctrl</kbd>+<kbd>Y</kbd>, <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Z</kbd> |
| Copy / Cut / Paste | <kbd>Ctrl</kbd>+<kbd>C</kbd> / <kbd>Ctrl</kbd>+<kbd>X</kbd> / <kbd>Ctrl</kbd>+<kbd>V</kbd> |
| Duplicate / Delete | <kbd>Ctrl</kbd>+<kbd>D</kbd> / <kbd>Delete</kbd> |
| Select All / Select None / Invert Selection | <kbd>Ctrl</kbd>+<kbd>A</kbd> / <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>A</kbd> / <kbd>Ctrl</kbd>+<kbd>I</kbd> |
| Hide Selection / Show All Hidden | <kbd>H</kbd> / <kbd>Shift</kbd>+<kbd>H</kbd> |
| Smaller Grid / Larger Grid | <kbd>[</kbd> / <kbd>]</kbd> |
| Clip Tool / Draw Sector / 3D Wireframe | <kbd>X</kbd> / <kbd>D</kbd> / <kbd>W</kbd> |
| Raise / Lower Floor (2D view) | <kbd>Page Up</kbd> / <kbd>Page Down</kbd>; add <kbd>Ctrl</kbd> for ceilings, <kbd>Shift</kbd> for steps of 1 |
| Maximize or Restore Active View (this profile only) | <kbd>Ctrl</kbd>+<kbd>Space</kbd> |
| Frame the selection / the whole map (2D view) | <kbd>F</kbd> / <kbd>Home</kbd> |
| Zoom in / out (2D view) | <kbd>+</kbd> / <kbd>-</kbd> |
| Select the next object / add the next or previous (2D view) | <kbd>Tab</kbd> / <kbd>Ctrl</kbd>+<kbd>Tab</kbd>, <kbd>Shift</kbd>+<kbd>Tab</kbd> |
| Nudge the selection | The profile's **Nudge** keys, one grid step (SlopStudio Default: arrow keys in a 2D view); <kbd>Shift</kbd> moves eight steps where that key is free; see [Nudge the selection](manual/levels.md#nudge-the-selection) |
| Pan (2D view) | Arrow keys with nothing selected, or <kbd>Ctrl</kbd>+arrow keys; <kbd>Space</kbd> turns a pan hand on or off |
| Cancel a drag, clear the selection, then leave the view | <kbd>Esc</kbd> |
| Map actions menu | <kbd>Menu</kbd> or <kbd>Shift</kbd>+<kbd>F10</kbd> |

</details>

Keys that edit the map never act while you type in a text field on the Levels page, such as the map path or a
property value, even keys the field has no use for, such as TrenchBroom's <kbd>Ctrl</kbd>+<kbd>P</kbd> or
<kbd>Ctrl</kbd>+<kbd>D</kbd>: the field keeps them, and a key the whole window shares, such as **Go to File**, still
works. Keys that only show something, such as the Face and Map inspectors, still work from a field.

### Use the command line

The `map` commands use the same services as the page. Commands that change a map write a new file named by
`--output`, preview with `--dry-run`, and need `--overwrite` to replace an existing file. For a WAD, name the map with
`--map-name` (or `--map`). Objects are named like `entity:3`, `brush:12`, `patch:0`, `thing:5`, `vertex:12`,
`linedef:12` and `sector:4`.

```sh
slopstudio --cli map inspect ./maps/start.map --json
slopstudio --cli map move ./maps/start.map --object brush:12 --delta 16,0,0 --output ./maps/start-moved.map --dry-run
```

<details>
<summary>Main map commands</summary>

| Command | What it does |
| --- | --- |
| `map inspect` | Show a map's entities, textures, statistics and validation |
| `map find` | List the objects a query matches, as the **Objects** filter does; `--number 0,12` finds the object a compiler names as `Entity 0, Brush 12` |
| `map new` | Create an empty map or starter room |
| `map edit` | Change entity keys, a face's texture and alignment, or Doom sector, linedef and side fields |
| `map add-entity`, `map add-brush`, `map add-thing` | Add a point entity, a brush shape, the brush enclosing typed points (`--points`) or a Doom thing |
| `map delete`, `map duplicate`, `map paste` | Delete objects, copy them with an offset (`map duplicate --copies N` creates a linear array), or insert `.map` text |
| `map import`, `map export` | Add another map at its own coordinates, renaming clashing names, as **Import Map…** does, or write a copy that leaves out layers marked **Omit from export**, as **Export Map…** does |
| `map export-obj` | Write the map's or the given objects' brushes and patches as a Wavefront OBJ and MTL, as **Export Map as OBJ…** and **Export Selection as OBJ…** do |
| `map move`, `map rotate`, `map flip`, `map resize`, `map snap` | Transform objects, with texture lock options |
| `map round-to-grid` | Round each brush vertex, patch control point and point-entity origin of `--object` objects onto `--grid`, or only `--set` components, as **Round Selection to Grid** does; optional `--uv-lock off\|on\|fit` |
| `map repeat` | Replay an exported JSON recipe on the current object targets as one checked edit |
| `map add-shape` | Add a shape of the **Shapes** tab, or replace brushes with one |
| `map clip`, `map hollow`, `map bevel`, `map carve`, `map intersect`, `map merge-brushes`, `map wrap-merge`, `map snap-vertices` | Brush tools; **Wrap/Merge** fills a convex hull from objects or components; `map bevel` chamfers or rounds brush edges and optional corners (`--distance`, `--segments`, `--corners`, `--edge`, `--material`); `map hollow --mode touch` or `room` hollows as **Hollow Touching…** or **Make Room** does, with `--caulk`, `--caulk-texture` and `--open-face` for its caulk and openings |
| `map brush-components`, `map move-components`, `map insert-vertices`, `map remove-components`, `map split-components` | Inspect current component IDs, move components, insert corners with repeated `--position x,y,z`, remove incident vertices, or split edges/faces with `--kind edge\|face`, repeated `--component` IDs and `--delta x,y,z`; edits require `--brush` and `--output` |
| `map transform-components` | Move, rotate, scale or shear brush components and patch control points in one batch, or `snap` one geometric brush vertex to `--target brush:ID/vertex/ID`; repeat `--set object:id/kind/component,component`, choose `--operation`, and supply `--output`; shared validation, undo policy and exact UV lock |
| `map select-components` | Read-only conversion, Grow, Shrink or Connected queries with repeated `--set`; conversion requires `--to` and accepts complete/touching coverage; Grow/Shrink accept `--steps 1..256`; JSON selectors feed component transforms |
| `map extrude-faces` | Move parallel brush planes with repeated `--face brush:face`, signed `--distance` and `--output`; optional `--split`, `--grid` and `--no-texture-lock` |
| `map sweep` | Add straight, arc or S-bend sections from repeated `--set brush:ID/face/IDs`; set destination transform, segments, iterations, material and alignment; retain source objects |
| `map create-entity` | Create an entity of a class of the definitions, as the **Create** commands do: a point class at `--origin x,y,z`, or placed against the map from `--camera`, `--plane-point` or `--ray-origin`; a brush class from the `--object` brushes |
| `map tie-entity`, `map move-to-world`, `map detail` | Make brush entities, give their brushes back to the world (`--selected-only` for just the given ones), and make brushes detail or structural (`--structural --policy trenchbroom` also takes them out of brush entities) |
| `map move-to-entity`, `map explode-entity` | Move brushes and patches into an existing entity (`--target last`, `first` or `entity:N`), and give each brush of an entity its own copy of its keys (`--rename-targetnames` for unique names) |
| `map select-region`, `map drop-to-floor` | List the objects a region selection picks, and drop entities to the floor |
| `map align`, `map shear`, `map region` | Line objects up, slant them, and write a region as a sealed map of its own |
| `map replace-key` | Find and replace a key's values across the entities |
| `map entity-colour` | Set the `_color` of entities and of the entities holding brushes (`--colour`), or normalise it (`--normalise`, `--each` for each its own) |
| `map apply-texture`, `map replace-texture`, `map align-textures` | Texture tools; `map replace-texture --face` replaces only picked faces |
| `map add-patch`, `map edit-patch`, `map stitch-patches`, `map split-patch`, `map merge-patches`, `map cap-patch`, `map patch-matrix`, `map thicken-patch`, `map convert-patches`, `map deform-patch` | Quake III patch tools |
| `map export-prefab`, `map inspect-prefab`, `map insert-prefab` | Save objects as a prefab, inspect one, and place one at `--position` or in place of objects with `--replace` |
| `map connect` | Connect entity owners to the last selected destination; `--profile netradiant-custom` selects NRC naming and two-object rules, `--kill-target` selects KillConnect, and `--game` supplies game context |
| `map draw-sector`, `map draw-stairs`, `map draw-grid`, `map split-linedef`, `map curve-linedefs`, `map flip-linedef`, `map merge-vertices` | Doom geometry tools |
| `map join-sectors`, `map merge-sectors`, `map make-door` | Doom sector tools |
| `map align-walls` | Line up Doom wall textures along the walls joined to one side |
| `map make-sector` | Make a Doom sector of the lines around a point |
| `map shift-sectors`, `map gradient-sectors` | Raise, lower or grade Doom sectors |
| `map inspect-udmf`, `map edit-udmf` | Read and edit UDMF properties |
| `map textures`, `map dependencies` | Check a map's textures and assets against a package or folder; `--installation <id>` marks what the game provides |
| `release plan`, `release publish` | Package and release a map with `--map <map>`; see [Package and release](manual/releases.md) |
| `map render` | Draw an SVG picture of a map |
| `map compile-plan` | Plan a compile with a compiler profile |
| `map recoveries`, `map recover` | List recovery checkpoints and save one to a file |
| `map generate` | Generate a level from a description; `--generator quake-mapgen` builds it with Quake-MapGen, and `--planner ai` asks your text model for the plan |
| `entity definitions`, `entity validate` | List entity classes, and check a map's entities against them |
| `editor scene create-linked-duplicate`, `editor scene select-linked-groups`, `editor scene update-linked-groups`, `editor scene separate-linked-groups` | Duplicate a scene group and link the two, select its link set, make the rest of its set match it, or take groups out of their set (`--id a,b` keeps several linked with each other). `link`, `update-links` and `unlink` still work |
| `editor scene select` | Resolve group selection without writing; use `--objects` and optional `--context <group UUID>`, `--selection` and `--mode replace\|add\|toggle` |
| `editor scene translate` | Move closed groups or objects inside `--context` with `--objects`, `--offset x,y,z` and `--output`; supports `--dry-run` and `--overwrite` |

`slopstudio --cli cli commands` lists every command; see [Command line](manual/cli.md).

</details>

### Place copied objects

**Paste Map Content** (Ctrl+V) follows your profile: TrenchBroom places at the
cursor; other profiles retain the saved coordinates. **Paste at Original
Position**, **Paste at Cursor** and **Paste to Camera** are always available in
**Edit**, search and **Tools > Clipboard**. TB uses Ctrl+Alt+V for original
position; NRC uses Shift+V for camera placement. User key overrides take precedence.

Cursor placement uses the active plan's reference depth or the brush under the
camera pointer. Outside the pane it uses the pane centre. A camera-ray miss uses
a plane 256 units ahead in perspective. In the default profile's orbit view, a
miss stays on the focus plane. **Paste to Camera** centres the assembly using a
snapped translation towards the camera, or the visible focus-plane centre in an
orbit view. Point entities use class bounds, or a 16-unit marker when unknown.
**Paste with Offset…** retains the numeric preview workflow.

To move existing objects to the camera instead, use **Move to Camera** (**Edit** > **Duplicate and Move**, **Tools** >
**Duplicate and Move**, or <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>V</kbd> in the NetRadiant Custom profile). It uses the
**Paste to Camera** rule on the selection: its centre goes to the camera, or the orbit view's focus centre, by a
translation snapped to the grid while **Snap** is on, as one undo step. The objects keep their identities, order and
place in the file, and the clipboard is left alone. In **Edit Vertices**, **Edit Edges** or **Edit Faces** it moves
the picked components. A selection already at the camera stays put. From a script, use `map move --camera`.

These commands preserve ownership, native groups, asset paths and patch UVs,
follow Texture Lock and **Create in**, and add one undo step. The cancellable
worker rejects invalid or stale placement without changing the map. CLI
`map paste` offers camera, plane and ray targets plus `--context`; see
[Clipboard placement](LEVEL_PASTE.md) for exact snapping, limits and remaining
compatibility gaps. **Status: Partial.**

### Learn more

- [Editor profiles and controls](manual/editor-profiles.md)
- [Level editor design and acceptance notes](LEVEL_EDITOR.md)
- [Scene layers, groups and locks](LEVEL_SCENE.md)
- [Placed model appearances](LEVEL_MODEL_APPEARANCE.md)
- [Map format support](SUPPORT_MATRIX.md)


#### Copy and paste face attributes

In the TrenchBroom profile, **Copy Map Selection** (Ctrl+C) copies picked faces.
Without picks, it copies objects. In any profile, **Copy Surface** copies the
picked component faces in Face mode, or the inspected face in object mode.
Normal **Paste Map Content** (Ctrl+V) recognises face text and applies its last
face to picked faces. In object mode only, it uses all selected brush faces when
no faces are picked. Empty component picks and Vertex/Edge mode never expand a
surface edit to whole brushes. See [component-face targets](manual/levels.md#edit-surfaces-from-component-faces).
Geometry and content flags stay in place; one **Undo** restores the batch.
TB face picks cannot be cut.

Face paste transfers material, offsets, rotation, scales and explicit surface
flags/value. Omitted flags preserve existing values. Valve targets keep their
own UV basis and rotate it to the requested angle. **Surfaces > Face attributes**
provides the same mode for the sampled session source. Sampling alone leaves
system clipboard text unchanged. Matrix/non-matrix conversion and patch targets
need another transfer mode. See [Clipboard placement](LEVEL_PASTE.md#face-clipboard)
for limits, cancellation and CLI equivalents.

#### Copy and cut objects

**Copy Map Selection** keeps the owner properties of selected brush-entity
children and copies only those children. **Cut Map Objects** copies whole
objects and removes them as one undo step. Finish component/clipper tools before
cutting. Locks, cancellation, stale selection or clipboard changes preserve the
map; large copies show progress with **Cancel**. Model, sound and texture paths
stay connected to the normal dependency/build/package workflow. See
[object clipboard controls and limits](LEVEL_PASTE.md#copy-and-cut-objects).


### Select by hierarchy or source line

**Partial:** these commands work on Quake, Quake II and Quake III text maps.
Finish component editing, face picking or clipping before using them.

**Select Siblings** replaces the selection with selectable objects sharing its
parents. A brush inside a brush entity selects that entity's other brushes and
patches. A world brush selects the other objects in its layer, including children
of brush entities. Closed groups stay together; an open group limits selection
to its contents. Selecting objects with several parents includes each parent's
children once. Layers remain separate.

In the **TrenchBroom** profile, **Ctrl+B** selects siblings and **Ctrl+Alt+B** runs
the compiler profile. Other profiles expose the command without a default key.
User shortcut overrides continue to take precedence.

**Select by Source Line Number…** accepts positive, one-based line numbers
separated by commas or spaces. A brush face line selects its brush; a patch line
selects its patch. A brush-entity property or bracket line selects its selectable
children. When a requested line also matches a selectable child, only matching
children are selected. Point-entity lines select that entity. The worldspawn
header and comments between objects select nothing. Valid numbers with no match
clear the selection; invalid input shows an error before running the query.
Localised decimal digits, including Arabic/Indic digits, are accepted.

Line numbers refer to the **source text at last open**, as do object diagnostics.
Edits and saves preserve this reference. New or copied objects acquire source
positions when you save and reopen the map. Use the same map revision as a
compiler diagnostic, or save and reopen before looking up its new line numbers.
Deleting an object removes it from these results; Undo restores its source
identity. Closed groups expand a matching member to the whole group. SlopStudio
scene metadata has no group-bracket line, and foreign TB group/layer metadata
conversion is still incomplete.

Both commands respect hidden, locked and filtered objects and the current open
group. A closed group containing an excluded member is excluded as a whole.
If a grouped entity owns geometry explicitly assigned outside that group, the
group is also excluded; regroup its contents before selecting it as one unit.
Selection changes leave saved map contents untouched. TB records one selection
undo step; NRC and default profiles keep selection outside history. Preparation
is cancellable, and changes to the map, selection, tool or filters discard a
stale result. These commands do not provide Doom WAD/UDMF source-line selection
or face/component selection.

The CLI prints stable selectors for subsequent authoring commands:

```sh
slopstudio --cli map select-siblings maps/start.map --object brush:12 --json
slopstudio --cli map select-lines maps/start.map --line "42, 57" --line 80 --json
slopstudio --cli map select-lines maps/start.map --line 42 --context GROUP-ID --exclude brush:4 --json
```

Repeat **--object**, **--line** or **--exclude** as needed. The two query modes
require their own input option. JSON returns `selection`, `source`,
`sourceSha256`, `context`, `queryOnly: true` and `mapWritten: false`;
source-line queries also return sorted, unique `lines` and
`lineBasis: "loaded-source"`. No file is written and no selection session is
persisted. **--output**, **--overwrite** and **--dry-run** are rejected.

### Edit surfaces from component faces

**Status: Partial.** In **Edit Faces**, the picked brush-face components are the
targets for both **Surfaces > Selection** and **Surfaces > Picked Faces**.
Quick adjustments, **Paste Surface**, plain face-record paste and **Surface
Alignment…** use exactly those faces, including faces of brushes selected
through an entity. Patch control-point picks remain intact and do not become
whole-patch surface targets. The camera highlights the picked brush faces as
you change the selection; leaving Face mode restores whole-object highlights.
Empty face picks and **Edit Vertices/Edges** have no component-derived surface
targets. Independent **Select Textured** faces and query-selected whole patches
remain additional surface targets in every mode; see
[textured surfaces](manual/levels.md#select-textured-surfaces). Leave component mode to edit all
whole selected objects.

**Copy Surface** exports the picked component faces as ordered face records and
keeps the last face in the internal surface clipboard. TB's ordinary **Copy**
also uses picked faces; other profiles retain their ordinary object-copy
policy. In object mode, the existing camera/Inspector face targets and whole
brush/patch Selection target still apply. Entering component mode clears old
camera face picks so they cannot silently return when the tool is left.

Surface changes preserve object/component picks and create one content undo
step. Changing component picks or mode cancels queued work and invalidates an
alignment preview. Active geometry gestures block new surface edits. A
selection-inclusive Radiant paste retains the distinction between the hit face
(which receives copied flags) and additional selected faces (which retain their
flags). The shared surface service accepts an explicitly empty captured
selection without expanding it to whole objects.

For automation, **map select-type --mode faces** returns `surfaceTargets` such
as `face:0:2` alongside its zero-based component `selectors`. Each surface target
can be passed directly to **map copy-surface**, **map paste-surface** or material
painting as **--target**. Surface target face numbers are one-based. Queries
remain read-only; authoring commands require an explicit output as usual.

### Step textures by Radiant increments

**Status: Partial.** The **Surfaces** tab's **Adjust** section can step a
texture the way Radiant's Surface Inspector does, on the same target as the
other quick adjustments: the selection, **Picked Faces**, or the picked face
components in Face mode.

- **Rotate about** chooses where **Rotate −** and **Rotate +** turn by the
  **Rotation step**. **Face centre** keeps the middle of each face's texture in
  place. **Texture origin** keeps the offsets, so the texture turns about the
  point where the world origin meets the face's plane (coordinate 0,0 on a
  patch).
- **Scale U −**, **Scale U +**, **Scale V −** and **Scale V +** subtract the
  **Scale step** (0.5 to start with) from each face's texture scale, or add it,
  keeping the texture origin in place. A scale that would reach zero flips its
  sign instead, which mirrors the texture. Brush-primitive faces read their
  scale from the texture matrix, so they need the material's image size from
  the open package. Patches have no scale value: **+** multiplies their texture
  coordinates by the step and **−** divides them by it, as NetRadiant Custom
  does, so a step above 1 works the other way round.

Each command, or a quick burst of them, is one undo step. Hidden objects are
not targets, and a brush in a locked layer refuses the step, with the reason on
the **Surfaces** tab.

The NetRadiant Custom profile starts the **Rotation step** at 45° about the
**Texture origin** and uses that editor's keys: <kbd>Shift</kbd>+<kbd>Page Down</kbd>
for **Rotate Texture −**, <kbd>Shift</kbd>+<kbd>Page Up</kbd> for **Rotate Texture +**,
and <kbd>Ctrl</kbd>+arrow keys for **Texture Scale U −** and **U +** (left and
right) and **V −** and **V +** (down and up). While there is a target these keys
come before the 2D view's <kbd>Ctrl</kbd>+arrow panning; with nothing targeted they
pan as before. Other profiles start at 15° about each **Face centre** and leave
the scale steps without keys. Choosing a profile resets both values; change
them on the tab whenever you like.

Turns follow NetRadiant Custom's direction for each face format. Classic and
Valve 220 faces turn as their stored rotation does; brush-primitive faces always
turn anticlockwise, seen from the front, for **Rotate +**.

On the command line, **map align-textures --scale-step U,V** adds the
increments, and **--degrees N --anchor origin** turns about the texture origin
(**--anchor centre** is the default):

```sh
slopstudio --cli map align-textures room.map --object brush:12 --scale-step 0,0.5 --output scaled.map --json
slopstudio --cli map align-textures room.map --object brush:12 --degrees 45 --anchor origin --output turned.map
```

### Move and flip textures from the camera

**Status: Partial.** These commands move and mirror textures the way the 3D
camera shows them, as TrenchBroom's camera texture keys do, rather than along
each face's own U and V. They are in the **Surfaces** menu under **Move
Textures from Camera**, on the **Tools** tab and in the command palette:

- **Move Textures Up**, **Down**, **Left** and **Right** move the texture one
  grid size, in texels, up, down, left or right on screen.
- The **(Coarse)** forms move twice the grid size; the **(Fine)** forms move
  one texel, whatever the grid.
- **Flip Textures Horizontally** mirrors the texture axis that runs across the
  view, and **Flip Textures Vertically** the one that runs up it, about the
  middle of each face, as **Flip U** and **Flip V** do.

For each face, the texture axis that runs most nearly across the view counts
as horizontal, so a turned or mirrored texture still moves the way you see it,
on classic, Valve 220 and brush-primitive faces and on patches. A patch uses
the direction its texture runs at its middle control point.

The commands act on the faces you picked in the camera or with **Select
Textured**. With no face picked they act on the **Surfaces** tab's target, as
the other quick adjustments do. Each command, or a quick burst of them, is one
undo step. Brush-primitive faces and patches need the material's image size
from the open package to move; flips need none. Hidden objects are not
targets, and a locked layer refuses the edit, with the reason on the
**Surfaces** tab.

The TrenchBroom profile gives them its keys in the camera: the arrow keys
move by the grid, <kbd>Shift</kbd>+arrows coarsely, <kbd>Ctrl</kbd>+arrows
finely, <kbd>Ctrl</kbd>+<kbd>F</kbd> flips horizontally and
<kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>F</kbd> vertically. These keys move
textures only while a face is picked and you are not editing vertices, edges
or faces; otherwise they still nudge, copy and flip the selection. Other
profiles leave the commands without keys; give them your own in
**Help** > **Keyboard Shortcuts**.

On the command line, **map align-textures --camera-shift RIGHT,UP** and
**--camera-flip horizontal|vertical** do the same for a camera named by
**--camera-yaw** and **--camera-pitch**:

```sh
slopstudio --cli map align-textures room.map --face 12:3 --camera-shift 16,0 --camera-yaw 90 --output moved.map --json
```

### Rotate textures by fixed steps

**Status: Partial.** These commands turn textures by a fixed angle, as
TrenchBroom's texture rotation keys do, whatever the **Surfaces** tab's
**Rotation step** says. They are in the **Surfaces** menu under **Rotate
Textures**, on the **Tools** tab and in the command palette:

- **Rotate Textures Clockwise** and **Rotate Textures Counter-clockwise** turn
  the texture 15°.
- The **(Coarse)** forms turn it a quarter turn, 90°; the **(Fine)** forms
  turn it 1°.

Each texture turns the named way as you see the face from the front, the side
the camera shows, on classic, Valve 220 and brush-primitive faces and on
patches, whether the texture reads the right way round or mirrored. The turn
keeps the texture's offsets, so it pivots about the texture origin rather
than the middle of the face; use **Rotate −** and **Rotate +** with **Face
centre** to keep the middle in place.

The commands act on the faces you picked in the camera or with **Select
Textured**, or with no face picked on the **Surfaces** tab's target. Each
command, or a quick burst of them, is one undo step. Patches need the
material's image size from the open package; faces need none. Hidden objects
are not targets, and a locked layer refuses the turn, with the reason on the
**Surfaces** tab.

The TrenchBroom profile gives them its keys in the camera: <kbd>Page Up</kbd>
turns clockwise and <kbd>Page Down</kbd> counter-clockwise, with
<kbd>Shift</kbd> for the coarse turns and <kbd>Ctrl</kbd> for the fine ones.
Like the texture moves, these keys turn textures only while a face is picked
and you are not editing vertices, edges or faces; otherwise they still nudge
and copy the selection along the depth axis. Other profiles leave the commands
without keys.

On the command line, **map align-textures --clockwise N** turns N degrees
clockwise, or counter-clockwise for a negative N:

```sh
slopstudio --cli map align-textures room.map --object brush:12 --clockwise 15 --output turned.map --json
```

### Reset textures

**Status: Partial.** Two commands reset a texture's mapping in one pass,
whatever format each face is written in. They are on the **Surfaces** tab as
**Reset** and **Radiant Reset**, in the **Surfaces** menu, on the **Tools** tab
and in the command palette:

- **Reset Texture Alignment** gives every face no shift and no rotation at
  the default scale (0.5 in Quake III, 1 otherwise) and keeps its kind, as
  TrenchBroom's reset does: classic faces get their natural numbers, Valve 220
  and brush-primitive faces are laid in their own plane, as **Align to Face**
  lays them, and patches get their natural spread.
- **Radiant Texture Reset** resets as NetRadiant Custom's **Reset Texture**
  does: classic faces get their natural numbers, Valve 220 and
  brush-primitive faces take their plane's own basis, and patches are capped,
  projected along their average normal. On floors and ceilings the plane's
  basis runs a quarter turn from **Align to Face**.

Unlike **Align to Face**, neither refuses a sloped classic face, so a
selection that mixes formats needs one pass. Both act on the faces you picked
in the camera or with **Select Textured**, or with no face picked on the
**Surfaces** tab's target, as one undo step. Brush-primitive faces and
patches need the material's image size from the open package. Hidden objects
are not targets, and a locked layer refuses the reset.

The TrenchBroom profile binds <kbd>Shift</kbd>+<kbd>R</kbd> to **Reset Texture
Alignment** and <kbd>Shift</kbd>+<kbd>Alt</kbd>+<kbd>R</kbd> to **Natural
Texture Mapping**, its reset to world-aligned textures. The NetRadiant Custom
profile binds <kbd>Shift</kbd>+<kbd>N</kbd> to **Radiant Texture Reset**.

#### Set texture values across the map

**Reset Textures…**, in the **Surfaces** menu and on the **Tools** tab, sets
absolute values, as bobToolz's window of that name does:

1. In **Apply to**, choose **Selection** (the **Surfaces** tab's target, or
   the picked faces) or **Whole map**: every visible, unlocked surface in the
   open group. What the views hide stays as it is.
2. Tick **Only faces using** and name a texture to change only the surfaces
   that use it. Case and a leading `textures/` do not matter.
3. Tick **Rename to** to give the surfaces another texture.
4. Tick each of **Scale U**, **Scale V**, **Shift U**, **Shift V** and
   **Rotation** you want to set, and give its value. Unticked values stay as
   they are.
5. Choose **Reset**.

Each face keeps its format. Valve 220 faces keep their axes for a new scale
and turn them by the change of rotation. Brush-primitive faces take the values
as Radiant's Surface Inspector reads such a face, which needs the material's
image size. Patches store no scale, shift or rotation, so they take only the
new name. The whole reset is one undo step; a locked target refuses it.

On the command line, **map align-textures** takes **--reset-alignment U,V** and
**--radiant-reset U,V**, and the Reset Textures values as **--set-scale-u**,
**--set-scale-v**, **--set-shift-u**, **--set-shift-v**, **--set-rotation**
and **--rename**, for the **--object** selection or the **--whole-map**,
optionally **--only-texture NAME**:

```sh
slopstudio --cli map align-textures room.map --object brush:12 --radiant-reset 0.5,0.5 --output reset.map --json
slopstudio --cli map align-textures room.map --whole-map --only-texture base_wall/concrete --rename base_wall/metal --set-rotation 0 --output retextured.map
```

### Fit and project textures

**Status: Partial.** These commands fit a texture to a face without
stretching it, and lay one flat projection across several surfaces, as
NetRadiant Custom's Surface Inspector does. They are on the **Surfaces** tab,
in the **Surfaces** menu, on the **Tools** tab and in the command palette.

To fit a texture and keep its proportions:

- **Fit Texture Width** (**Fit Width** on the **Surfaces** tab) fits one
  repeat across each face's width and scales its height by the same amount,
  starting it at the face's edge.
- **Fit Texture Height** (**Fit Height**) does the same down the height.
- **Fit Texture Width Only** and **Fit Texture Height Only** (**Fit U** and
  **Fit V**) fit one axis and leave the other as it is.

For other repeat counts, use **Surface Alignment…**: choose **Fit**, set the
axis to keep to 0 and tick **Keep proportions**.

To project a texture, use the **Project texture** buttons. Each lays the
default texture, with no shift or rotation at the default scale, flat across
the surfaces:

- **Project Texture Axially** (**Axial**) projects each face along the world
  axis it faces most, as **Natural** does, and each patch along the axis
  nearest its facing, rather than spreading the texture along the patch.
- **Project Texture from 2D View** (**2D View**) projects straight from the 2D
  view you used last, so every surface shares one projection, reading the
  right way round from that view.
- **Project Texture from Camera** (**Camera**) projects along the 3D camera's
  view in the same way.

The fits act on the **Surfaces** tab's target. The projections act on the
faces you picked in the camera or with **Select Textured**, or with no face
picked on the **Surfaces** tab's target. Each command, or a quick burst of
them, is one undo step. **Project Texture from Camera** keeps using the
camera's last direction when its pane is hidden. The fits need the material's image size from the open
package, except on brush-primitive faces and patches; the projections need it
on brush-primitive faces and patches. Hidden objects are not targets, and a
locked layer refuses the edit, with the reason on the **Surfaces** tab.

A projection leaves some surfaces as they were, and the **Surfaces** tab says
how many: faces it runs along (the walls, when you project from the **Top**
view), and classic faces whose format cannot hold it. A classic face holds a
projection only where it suits the face's own axis, such as the **Top** view's
on a floor, whereas NetRadiant Custom leaves every classic face alone. When no
targeted surface can take the projection, nothing changes and the tab says
why. Unlike NetRadiant Custom, brush-primitive faces and patches take the same
projection as Valve 220 faces, which reads the right way round, and **Fit
Width** keeps a patch's proportions rather than re-tiling it to one repeat.

NetRadiant Custom has no default keys for these commands, so no profile binds
them; give them your own in **Help** > **Keyboard Shortcuts**.

On the command line, **map align-textures --fit U,V --keep-proportions**,
**--project axial|x|y|z|-x|-y|-z|camera** and **--project-direction X,Y,Z** do
the same:

```sh
slopstudio --cli map align-textures room.map --object brush:12 --fit 1,0 --keep-proportions --package ./assets --output fitted.map
slopstudio --cli map align-textures room.map --object brush:12 --project z --output projected.map --json
```

### Edit texture coordinates in the UV Editor

**Status: Partial.** The **UV Editor** shows one brush face's outline, or one
patch's control grid, laid over its texture, so you can drag the texture into
place by eye, as NetRadiant Custom's TexTool plugin does. It works with
classic, Valve 220 and brush-primitive faces and with Quake III patches.

To edit a face's texture:

1. Pick one face in the camera or in Face mode, or select one brush and choose
   its face in the **Inspector**. For a patch, select just that patch.
2. Choose **UV Editor…** in the **Surfaces** menu, on the **Tools** tab, from
   the right-click menu or in command search.
3. Drag any numbered point. The whole texture follows it, and the point lands
   on the **Snap** grid. When you let go, that point becomes the **anchor**,
   drawn as a ringed cross.
4. Drag another point to turn the texture about the anchor. Hold
   <kbd>Shift</kbd> to turn in **Turn step** increments. Drag the anchor
   itself, or inside the face, to move the texture again.
5. Check the preview beside the view, then choose **Apply**. **Cancel** or
   <kbd>Esc</kbd> leaves the map as it was.

A patch's control points move one at a time: drag a point, or drag across
several to select them, holding <kbd>Ctrl</kbd> to add, and drag one of the
selected points to move them together.

The view's keys work while it has keyboard focus:

| Key | Action |
| --- | --- |
| Arrow keys | Nudge by the snap step (<kbd>Shift</kbd>: eight steps). A face moves as a whole; a patch moves its selected points, or all of them. |
| <kbd>[</kbd> and <kbd>]</kbd> | Turn anticlockwise or clockwise by the **Turn step**, about the anchor or else the centre. <kbd>{</kbd> and <kbd>}</kbd> turn by one degree. |
| <kbd>N</kbd>, <kbd>Shift</kbd>+<kbd>N</kbd> | Step to the next or previous point. |
| <kbd>A</kbd> | Make the current point the anchor, or clear it. |
| <kbd>Ctrl</kbd>+<kbd>A</kbd> | Select every patch point. |
| <kbd>Ctrl</kbd>+<kbd>Z</kbd>, <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Z</kbd> | Undo or redo inside the editor. |
| <kbd>+</kbd>, <kbd>-</kbd>, <kbd>Delete</kbd>, <kbd>Insert</kbd>, the wheel | Zoom (<kbd>Delete</kbd> in and <kbd>Insert</kbd> out, as in TexTool). |
| <kbd>Ctrl</kbd>+arrow keys, right- or middle-drag | Pan. A right-click without dragging opens a menu. |
| <kbd>Home</kbd> or <kbd>F</kbd> | Frame all the points. |
| <kbd>Enter</kbd> | **Apply**. |

The **U** and **V** cells in the point list move a point to exact texel
coordinates; on a face, the whole texture follows. The buttons beside the view
do the same as the keys.

Things to know:

- **Apply** makes every change you made in the editor one undo step. Hidden
  objects, locked layers and objects outside the open group cannot be edited.
- Coordinates are in texels, with U to the right and V down the image. A move
  changes only the face's offsets. A Valve 220 face keeps its scale values, and
  a brush-primitive face turns exactly.
- A classic face whose texture is scaled differently along U and V cannot hold
  every turn. It takes the nearest classic mapping, keeping the anchor in
  place, and the status says so. Tick **Convert to Valve 220 when a turn needs
  it** to keep the turn exactly.
- Brush-primitive faces and patches count their coordinates in repeats, so
  they need the image's size. Without an open package, **Use explicit texture
  size** is ticked at 64 × 64 texels; change it before you edit. Classic and
  Valve 220 faces show a checker when the image is not found.
- The preview shows the face's brush, or the patch, with the edited texture.
  The camera and plan views update when you choose **Apply**.

No profile binds a key to the **UV Editor**, because neither NetRadiant Custom
nor TrenchBroom does; give it one in **Help** > **Keyboard Shortcuts**.

On the command line, `map edit-uv` lists a face's or patch's points in texels
and moves or turns them through the same service:

```sh
slopstudio --cli map edit-uv base.map --target face:3:1 --json
slopstudio --cli map edit-uv base.map --target face:3:1 --rotate 15 --anchor 1 --output base-turned.map
slopstudio --cli map edit-uv curves.map --target patch:0 --move-point 5 --to 32,16 --texture-size 128,128 --output curves-uv.map
```

### Use the Face inspector

**Status: Partial.** The **Face** section at the top of the **Surfaces** tab is
TrenchBroom's Face inspector: the picked face over its texture, with handles to
move, turn and stretch the texture, and the offset, scale and rotation of the
targeted faces. Every change goes straight into the map as one undo step.

To open it, choose **Show Face Inspector** in **View** > **Level Sidebars**, on
the **Tools** tab or in command search. The TrenchBroom profile gives it
<kbd>Ctrl</kbd>+<kbd>3</kbd> wherever the keyboard focus is in **Levels**;
elsewhere <kbd>Ctrl</kbd>+<kbd>3</kbd> still opens **Models**.

To set values on several faces:

1. Pick faces in the camera or in Face mode, or select brushes. With no face
   picked, the section follows the **Surfaces** tab's target, as **Flags** does.
2. Type a value in **Offset U**, **Offset V**, **Scale U**, **Scale V** or
   **Rotation** and press <kbd>Enter</kbd>, or step it with the arrows. The new
   value goes to every targeted face, each in its own format, and the other
   values stay. A field reads **Mixed** when the faces differ; type a value
   there, since its arrows only step a value the faces share.

To place one face's texture by eye:

1. Pick just one brush face. It appears in the view, over its texture, with
   the **pivot** (a ringed cross) at the corner nearest its lower left.
2. Drag inside the face, or one of its points, to move the texture.
3. Drag the disc on the ring to turn the texture about the pivot. Hold
   <kbd>Shift</kbd> to turn in **Rotation step** increments from **Adjust**.
4. Drag a square knob to stretch the texture along U or along V, or the
   diamond to stretch both, about the pivot.
5. Drag the pivot to move it. It snaps to the face's points, and otherwise to
   whole texels.

With the view focused, arrow keys move the texture one texel (<kbd>Shift</kbd>:
eight), <kbd>[</kbd> and <kbd>]</kbd> turn it by the rotation step and
<kbd>{</kbd> and <kbd>}</kbd> by one degree, <kbd>A</kbd> puts the pivot on
the current point and <kbd>N</kbd> steps through the points. The wheel zooms,
a right- or middle-drag pans and <kbd>Home</kbd> frames the face.
<kbd>Ctrl</kbd>+<kbd>Z</kbd> undoes the map as usual.

Things to know:

- The values are those each face's format stores, in texels, map units per
  texel and degrees. A brush-primitive face shows Radiant's reading of its
  matrix, which needs the image size, so open the material's package first.
- A turn or a stretch changes the rotation or scale value, then shifts the
  offsets so the pivot keeps its place on the texture, as in TrenchBroom. The
  new values keep four decimal places.
- Hidden objects are not targets, and a locked layer or a face outside the
  open group refuses the change, with the reason on the **Surfaces** tab.
- Patches keep their own texture coordinates; use the **UV Editor** for them.
  Flags are in the **Flags** section further down the tab.

On the command line, `map face-attributes` reads and sets the same values
through the same service:

```sh
slopstudio --cli map face-attributes base.map --face 3:1 --json
slopstudio --cli map face-attributes base.map --object brush:3 --scale-u 0.5 --scale-v 0.5 --output base-fine.map
slopstudio --cli map face-attributes base.map --face 3:2 --rotation 30 --pivot 0,64,128 --output base-turned.map
```

### Drag textures with the UV tool

**Status: Partial.** The **UV** tool is NetRadiant Custom's UV tool: it lays
one brush face's or one patch's texture grid over the surface in the camera,
so you can move, turn, stretch and skew the texture where you see it. Each drag
is one undo step.

To use it:

1. Choose **UV** on the **Levels** tool bar, **UV Tool** in the **Surfaces**
   menu or the **Tools** tab, or press <kbd>G</kbd> in the NetRadiant Custom
   profile. The camera opens if it was hidden.
2. Click a brush face or a patch in the camera, or pick one face or select one
   patch as for the **UV Editor**. Its texture's repeat lines appear over it,
   with a **pivot** (a ringed cross) at its lower-left corner in texture space
   and a ring about the pivot.
3. Drag:
   - inside the face to move the texture;
   - the ring to turn the texture about the pivot;
   - a repeat line to stretch the texture along U or V, or where two lines
     cross, along both, about the pivot;
   - a repeat line with <kbd>Alt</kbd> held to skew the texture;
   - the pivot to place it;
   - on a patch, a control point, a row or a column to move their texture
     coordinates.
4. Let go to make the change one undo step, or press <kbd>Esc</kbd> during a
   drag to put the texture back. The camera shows the texture where the drag
   puts it, and the status bar shows the move, turn, stretch or skew.

Snapping helps you line textures up with the geometry:

- A drag snaps when it comes within a few pixels: a moved corner onto a repeat
  line, a stretched line onto a corner, a turn or skew so the texture runs
  along an edge, and the pivot onto a line or a corner.
- <kbd>Ctrl</kbd> always snaps to the nearest one.
- <kbd>Shift</kbd> keeps a move or a patch point on one axis, turns in 15°
  steps in every profile, as NetRadiant Custom's tool does, and keeps a
  stretch's proportions.

Choose **UV** again, another tool, or press <kbd>G</kbd> again to return to
**Select**. Plain clicks elsewhere in the camera, other buttons and modified
clicks keep their usual meaning.

Things to know:

- A face's move, turn and stretch set its own offset, rotation and scale
  values, as the **Face** section does, so a classic face stays classic and the
  pivot keeps its place on the texture.
- A skew needs Valve 220 or brush-primitive faces. A classic face takes one
  only when **Allow Valve 220 Conversion** is on, and is then converted.
- Brush-primitive faces and patches need their image's size, so the camera
  must have loaded the material first. When the image is missing from the
  open packages, the tool says so; use the **UV Editor** with a texture size
  instead. A face whose texture runs along it cannot be shown; reset its
  mapping.
- While the tool is on, the camera hides the selection's resize box.
- Hidden objects, locked layers and objects outside the open group cannot be
  edited, and the tool says why in the status bar.
- The keyboard alternatives are the **Face** section and the **UV Editor**.

On the command line, `map edit-uv` stretches and skews about a pivot, and
moves a patch's rows and columns, through the same service:

```sh
slopstudio --cli map edit-uv base.map --target face:3:1 --stretch 2,1 --pivot 0,0 --output base-stretched.map
slopstudio --cli map edit-uv base.map --target face:3:1 --skew-u 0.5 --allow-valve220 --output base-skewed.map
slopstudio --cli map edit-uv curves.map --target patch:0 --rows 2 --offset 8,0 --texture-size 128,64 --output curves-row.map
```

### Set face flags

**Status: Partial.** Quake II and Quake III brush faces carry content flags,
surface flags and a surface value after their texture. The **Flags** section
of the **Surfaces** tab shows and changes them, as NetRadiant Custom's Surface
Inspector and TrenchBroom's Face Inspector do.

To change a face's flags:

1. Pick faces in the camera, or select brushes. With no face picked, the
   section follows the **Surfaces** tab's target.
2. Open the **Surfaces** tab and find **Flags**. Each flag has a box named as
   the game names it, such as **Light** or **Player clip**. A ticked box is set
   on every targeted face; a partly ticked box is set on some of them.
3. Tick or clear a box. A partly ticked box ticks on every face. Only that flag
   changes; each face keeps its other flags.
4. To set the surface value, such as a Quake II light's brightness, type it in
   **Value** and press <kbd>Enter</kbd>. **Value** is empty when the faces'
   values differ.

**Clear Flags** (**Clear Face Flags** in the **Surfaces** menu, on the
**Tools** tab and in command search) clears every flag but detail and sets the
value to 0, as NetRadiant Custom's **Unset** does.

Each change is one undo step, and the boxes follow **Undo**. The detail flag is
shown but cannot be changed here, because it belongs to whole brushes: use
**Make Detail** or **Make Structural**. Bits the game leaves unnamed are kept,
and the section says when any are set. Hidden objects are not targets, and a
locked layer or a face outside the open group refuses the change, with the
reason on the **Surfaces** tab. Quake maps have no face flags, so the section
has no boxes there. A Quake II map whose faces write no flag numbers yet is
still recognised by its header or its Quake II classes, and only the faces you
change gain the numbers. Texture folders alone do not identify the game for
flag edits: modern Quake maps use them too. Changed flags are written as
signed numbers, as NetRadiant Custom and TrenchBroom write them, so
a flag in the top bit, such as **N64 scroll flip** or **No drop**, appears as
a negative number that every compiler reads. On Quake III maps the compiler reads only the detail flag
from a face, and shader surfaceparms decide the rest in game; the section
says so.

On the command line, `map face-flags` reads and changes the same flags by name:

```sh
slopstudio --cli map face-flags base.map --face 3:1 --json
slopstudio --cli map face-flags base.map --object brush:3 --set-content playerclip --output base-clip.map
```

### Select textured surfaces

**Status: Partial.** **Select Textured** in **Edit**, the viewport **Select**
menu, **Tools > Select**, the object context menu and command search uses the
current material. The NRC profile assigns **Ctrl+Shift+A**; other profiles keep
their existing bindings. The read-only **map select-textured** CLI uses the
same query service. Matching materials do not select every parent brush.
Existing object and independent face picks are retained; matching faces and
whole patches are added. Matching ignores case but preserves whitespace. No
match leaves the supplied picks unchanged. Manipulation handles and their mode
are separate from these surface picks.

New results respect hidden objects, view exclusions, locks and the current
open group. Open a closed group before querying its individual surfaces. This
is a deliberate studio boundary: NRC's native brush-face walker does not apply
the same visibility filtering. Existing hidden picks can remain in query
results; an authoring workflow must check their editability before applying
changes. Queries return the complete result or fail; they do not truncate
results beyond 16,384 combined face and matching patch targets.

```console
slopstudio --cli map select-textured maps/start.map --material stone --json
slopstudio --cli map select-textured maps/start.map --material stone --object entity:4 --face face:12:1 --json
```

Use the returned `surfaceTargets` with the normal material or surface commands.
The source hash and ordered brush-geometry fingerprints identify the queried
snapshot. Re-query after source or geometry changes. Surface-only changes do
not alter the geometry fingerprint; face reordering, changed planes or changed
ownership do. See [CLI query details](manual/cli.md#query-textured-level-surfaces).

Plan views draw independent faces with dashed outlines; the camera highlights
their triangles. The viewport readout and accessible descriptions show the
independent face count. **Surfaces** shows the complete target counts. Existing
vertex, edge, face and patch-point picks keep their exact identities and mode.
If adding matching patches would exceed the current component handle capacity,
the complete query is refused; leave component mode or reduce the object picks.

In object mode, **Surfaces > Selection** includes the selected objects and
independent faces. In component mode it includes picked brush-face components,
independent faces and the whole patches selected by this query. Vertex and edge
picks alone do not provide surface targets. **Picked Faces**, **Copy Surface**,
surface alignment and face-attribute paste use the exact face identities.
**Apply Texture** uses the same selection targets. Surface-only edits and their
undo preserve independent face picks, and transforming the picked faces keeps
them on the moved faces. Other changes to geometry or ownership, hiding,
locking, leaving the group boundary and reloading retire them. Undoing such a
change does not revive stale face indices.

**Select None**, or **Escape** in a viewport with independent face picks, first
clears surface and component picks while keeping whole objects. The next clear
leaves component mode if it is active; a further clear removes whole objects.
An active viewport gesture keeps its normal cancellation priority. Query-picked
patches remain whole-object picks until deselected. The existing **Select by
Texture** command continues to select whole objects.

Independent face picks do not become handles, but in **Edit Faces** mode they
move, rotate, scale and shear with the face handles; see
[Transform independently picked faces](manual/levels.md#transform-independently-picked-faces).
Native input, screen-reader behaviour, cross-platform acceptance and
real-project use still need production review.

### Find, replace and reveal textures

**Status: Partial.** **Find and Replace Textures…** (**Edit**, **Tools** >
**Surfaces**, the **Surfaces** menu above the views, the object right-click
menu and command search) opens a window that stays open while you work, as
NetRadiant Custom's Find / Replace window does.

1. Type or choose the texture in **Find**. Picking a tile on the **Textures**
   tab, or an image on the **Textures** surface, fills the field that last had
   focus: **Find** until you click into **Replace with**. The window says which
   field a pick fills. While it is open, <kbd>Enter</kbd> or a double-click on
   a tile fills the field instead of applying the texture.
2. Choose where to look in **Search in**: **Whole map**, **Selected objects**
   (selected brushes and patches, those of selected entities, and Doom lines
   and sectors) or **Picked faces** (faces picked by **Select Textured**,
   **Find** or in the camera, with the whole patches **Select Textured** picked).
3. Read the line under the fields: it counts what will change as you type.
4. Choose **Find** to pick the matching faces and select the matching patches,
   adding to the current picks as **Select Textured** does; on a Doom map it
   selects the lines and sectors instead. Leave **Replace with** empty and
   <kbd>Enter</kbd> finds. Choose **Replace** to change every matching surface
   in scope as one undo step. The window stays open for the next pair;
   **Close** or <kbd>Escape</kbd> hides it.

Hidden objects, view filters, locked objects and anything outside an open
group keep their textures; the count and the status bar say how many uses were
left. Members of a closed group are replaced with the rest of the map, but
**Find** leaves them out until you open the group, as **Select Textured** does.
Replacing keeps each surface's alignment, and face picks survive it.

**Reveal Material** (**Edit**, **Tools** > **Surfaces**, the **Surfaces** menu
and the object right-click menu) shows the selection's material on the
**Textures** tab: it selects and scrolls to the tile, clears a filter that hides
it and makes it the current material for painting and new brushes, as
TrenchBroom's Reveal in texture browser does. Picked faces count first;
otherwise the selected brushes, patches, entities, Doom lines and sectors.
When they use more than one material the command is unavailable, and its
tooltip and status tip name two of them. Neither upstream editor gives these
commands a key; add your own in **Help** > **Keyboard Shortcuts**.

```console
slopstudio --cli map replace-texture maps/start.map --from base/wall --to base/metal --face face:3:1 --face face:3:4 --output maps/start-metal.map
slopstudio --cli map select-textured maps/start.map --material base/wall --object entity:2 --within-selection --json
```

**map replace-texture** takes `--object` objects or `--face` picks; its JSON
reports `scope`, `targets` and `skipped`. See
[Find and replace textures](manual/cli.md#find-and-replace-level-textures). Native
physical input, screen-reader behaviour and macOS and Linux acceptance still
need review.

### Select all of a type

**Status: Partial.** **Select All of Type** is available for Quake-family text
maps in **Edit**, the viewport **Select** menu, **Tools > Select**, the context
menu and command search. NRC uses **Shift+A**. **Select All of This Class**
remains a separate command with its existing behaviour in every profile.

In object mode, the command replaces the current picks with every matching
entity class supplied by the selection. Selected brushes and patches supply
their owner's class; worldspawn supplies no class. Several selected owners can
supply several classes. Class keys and values match exactly, including case
and whitespace. Matching entities include their selectable brush and patch
children, even when the entity has no drawable origin.

When there is no non-world entity class, the command selects brushes and
patches using the **current material** from the texture browser or material
picker. Selecting a world brush, a world patch or nothing therefore uses this
material fallback. Material matching ignores case but keeps whitespace.
A query with no matches clears the selection.

In **Face** mode, the command replaces component picks with matching faces on
selected brushes, including brush geometry represented by selected entities.
It keeps object picks, clears patch-point picks, and creates no map undo step.
A material with no matching faces clears component picks. **Vertex** and
**Edge** modes leave selection unchanged; the GUI disables the action there.
Select fewer objects if the current component handles are truncated. A brush
with invalid geometry cannot contribute a partial face result.

These face picks feed component geometry tools and the shared
[surface-edit and clipboard targets](manual/levels.md#edit-surfaces-from-component-faces).

New results respect hidden objects, filters, locks and the open group. Closed
groups are atomic in object mode; a group with an excluded child is skipped.
An ungrouped entity with an excluded child contributes only permitted children,
without its whole-owner selector. Open a closed group before selecting its
faces. Hidden original picks still supply class names, but do not remain in the
replacement selection unless they are visible results.

Object changes follow the profile's history policy: TB records a non-content
selection step, while NRC and default profiles keep selection outside history.
Unchanged results add no step. Preparation is cancellable; changes to the map,
picks, components, material, filters or history policy discard pending results.
Native map bytes, asset references and compiler/package inputs stay unchanged.

```sh
slopstudio --cli map select-type maps/start.map --object brush:12 --object entity:4 --json
slopstudio --cli map select-type maps/start.map --material stone --json
slopstudio --cli map select-type maps/start.map --mode faces --object entity:2 --material stone --json
```

The CLI accepts repeated **--object**, **--exclude** and an optional **--context**
group. **--material** is required for fallback and face queries; class queries
do not need it. **--mode** defaults to **objects**. The **vertices** and **edges**
modes report an unchanged selection. JSON includes `selection`, `matchedClasses`,
`materialFallback`, `componentSelectionChanged`, `sets`, `selectors`,
`componentCount`, `surfaceTargets`, `sourceSha256`, `queryOnly: true` and `mapWritten: false`.
Face selectors such as `brush:12/face/0,3` use the same form as component
transforms. A false `componentSelectionChanged` means retain existing component
picks. No file or selection session is written; write options and **--line**
are rejected. Empty or missing exact `classname` values are treated as an empty
class, rather than triggering material fallback.

### Select connected entities

**Status: Partial.** In a Quake-family text map, **Select Connected Entities**
adds direct incoming and outgoing `target`/`targetname` connections to the
current object selection. Select an entity, brush or patch; brushes and patches
supply their owner's names. The command is in **Edit**, the viewport **Select**
menu, **Tools > Select**, the context menu and command search. NRC uses
**Ctrl+Shift+E**; TB keeps that key for **Select Complete Tall**.

The original picks keep their order. Incoming matches are added first, then
outgoing matches, without duplicates. Names and keys match exactly, including
case and whitespace. Only the names selected at the start are used: repeat the
command to advance another hop. `killtarget` and other game-specific reference
keys are not part of this NRC command. Entities without an origin or drawable
anchor can match. Worldspawn contributes no names and is never added.

Matching entities include their selectable brush and patch children. New
results respect hidden objects, locks, filters and the open group. Closed groups
stay together; a group with an excluded member is skipped. If one child is
excluded, an ungrouped entity contributes its permitted children without adding
the owner that would implicitly select the excluded child. Existing hidden
picks remain selected and still supply connection names.

The command also works on the object selection while vertex, edge or face mode
is active. Finish clipping or an active drag/stroke first. It uses cancellable
preparation; changes to the map, picks, filters or selection-history policy
discard pending results. TB records one non-content selection undo step, while
NRC and default profiles keep selection outside history. A query that adds
nothing creates no undo step. Saved map contents and compiler/package inputs
remain unchanged. Doom WAD/UDMF connected geometry uses its separate command.

```sh
slopstudio --cli map select-connected maps/start.map --object patch:2 --json
slopstudio --cli map select-connected maps/start.map --object entity:3 --context GROUP-ID --exclude brush:4 --json
```

Repeat **--object** and **--exclude** as needed. The read-only JSON response
contains `selection`, `originalSelection`, `added`, `connectionKeys`,
`transitive: false`, `sourceSha256`, `queryOnly: true` and `mapWritten: false`.
No map or selection session is written. **--line**, **--output**, **--overwrite**
and **--dry-run** are rejected. Separate **Select Sources** and **Select Targets**
currently use the drawing graph and have narrower coverage for patch owners
and entities without anchors; they are not aliases for this combined command.

### Select by brush volume

**Status: Partial.** Use **Select Inside**, **Select Touching** or a **Tall**
command from **Select** above the views, the context menu or command search.
The profile determines both the test and what happens to the source selection:

| Profile | Region test | Source objects |
| --- | --- | --- |
| SlopStudio default and other profiles | Combined selection bounds | Retained; replaces selection when matches exist |
| TrenchBroom | Each selected convex brush independently | Removed by Inside, Touching and Tall; one undo step |
| NetRadiant Custom | Each selected brush's axis-aligned bounds independently | Inside removes all selected objects; Touching retains them and adds matches |

A gap between separate selection brushes is excluded in the TB and NRC profiles.
TB requires only brushes; NRC requires at least one explicitly selected brush.
Open a closed group before using its brushes as volumes. Hidden, filtered, locked
and out-of-context targets are excluded. A closed group is tested as one bounds
unit; a partly hidden or locked group is excluded. Point entities use loaded
class bounds, with a 16-unit box for unknown classes. TB patches use a sampled
quadratic surface and grid-edge intersection; NRC uses their control-grid bounds.

**Select Tall** in TB projects each brush onto the active 2D view. The default and
NRC labels are **Select Complete Tall**. **Select Partial Tall** tests overlap of
the footprint. Both ignore depth; Partial Tall and NRC tall commands are
SlopStudio extensions. TB tall commands require a 2D view. TB shortcuts are
**Ctrl+E** (Inside), **Ctrl+T** (Touching) and **Ctrl+Shift+E** (Tall), subject to
shortcut overrides.

A consuming command removes its source volumes even when nothing matches.
**Undo** restores the objects, scene state and original selection together;
**Redo** restores the selected result. Finish component or clipper tools first.
Large queries run in the shared **Select by Region** progress dialogue; **Cancel
operation** keeps the map and selection unchanged. Changes to the map, selection,
view, profile, filters or entity definitions invalidate a pending result.
Save the edited map before building or packaging it.

The CLI uses the same service. A query never writes the source map:

```sh
slopstudio --cli map select-region maps/start.map --object brush:0 --object brush:4 --policy trenchbroom --mode inside --json
slopstudio --cli map select-region maps/start.map --object brush:0 --policy radiant --mode touching --json
slopstudio --cli map select-region maps/start.map --object brush:0 --policy trenchbroom --mode complete-tall --axis z --output maps/selected.map --dry-run --json
```

Remove **--dry-run** to write the result. Use **--overwrite** to replace an existing
output; the normal document writer checks conflicts and retains a backup.
**--policy bounds** is the default. Modes are **inside**, **touching**,
**complete-tall** and **partial-tall**; **--axis x|y|z** defaults to Z.
**--context** opens a scene group for the operation. **--definitions** loads custom definitions; otherwise the inferred game's built-in
catalogue supplies entity bounds. JSON **objects** lists new matches,
**selection** includes retained NRC Touching sources, **removedObjects** counts
selected sources consumed in the prepared result, and **queryOnly**, **dryRun**
and **mapWritten** distinguish preparation from publication. Selection is session
state; it is reported in JSON and is not stored in the saved .map.

Cross-platform native input, screen readers and dense real-project acceptance
remain unverified. NRC model-derived entity bounds, TB game-specific world-limit
clipping for Tall, and complete foreign group/filter semantics remain integration
gaps. Matching TB's grid-edge patch test does not provide continuous curved-surface
intersection. The default profile's empty query keeps its existing selection.

#### Apply a smart tag

**Partial.** Load game or project tags under **View** > **Filters** > **Tag File…**.
The command palette and **Edit** > **Smart Tags** then offer **Make &lt;tag&gt;**, and
**Make non-&lt;tag&gt;** for flag and classname tags. You can assign keys to these
commands in **Keyboard Shortcuts**; there are no default keys to conflict with
your editor profile.

Select brushes or patches, or pick individual faces. A texture tag applies a
matching material; a surfaceparm tag offers only loaded shaders declaring that
parameter. If several names match, choose one. Texture patterns can also name
an asset outside the open package. A classname tag needs whole objects: choose
a matching brush class, and the tag's optional `texture` is applied before the
brushes are tied to it. **Make non-&lt;tag&gt;** returns matching brush entities to
worldspawn; it does not restore an earlier texture.

Flag tags set or clear their named bits while retaining every other bit.
Detail requires whole brushes; patches have no face flags. Texture and
surfaceparm tags have no remove command: apply another material instead.
Hidden, filtered, locked and out-of-context targets are refused. Open a closed
group before editing individual faces inside it. Preparation is cancellable,
and each completed command is one undo step. Changes appear in the same map,
linked groups, compiler inputs and package workflow as other surface edits.
The GUI currently refuses the whole target brush when any face on it is
filtered, including a pick of a different, visible face on that brush.

`map smart-tag` provides the same edit and choice query from the CLI. Native
input and macOS/Linux acceptance testing remain open.

## Map scripts for idTech4

Doom 3, Quake 4, Prey and The Dark Mod pair each map with a `.script` file —
beside the map in Doom 3 (`maps/test/lab.script`), or under
`scripts/maps/<name>.script` in Quake 4 — and connect entities, animation
frames and worldspawn keys to script functions. SlopStudio discovers those
scripts (from loose folders or mounted `.pk4` packages), checks every entity
call and `$name` reference, visualises execution and entity flow in an
interactive graphical node chart, and generates missing function stubs.

> [!NOTE]
> **Status: Partial.** The parser, discovery service, flow graph, Levels
> workbench and CLI commands share the same core services and are backed by
> automated tests, including real-map verification against Quake 4's
> `game/airdefense1`. SlopStudio is pre-alpha: Doom 3, Prey and The Dark Mod
> edge cases have not yet been broadly tested across full commercial campaigns.
> Highlighting and code outlines for `.script`, `.def` and `.gui` files come
> from the **Code** page; see [Code, scripts and shaders](manual/code.md).

### Open the Map Script workbench and flow chart

When an idTech4 map is open on the **Levels** page, a contextual **Script**
button appears on the viewport toolbar (showing the problem count when issues
exist). Clicking **Script** — or running **Map Script & Flow Chart** from the
command palette or **Tools > idTech4 Scripts & Lights** — opens the **Map
Script** workbench directly below the 2D/3D viewports.

The workbench offers three views:

- **Split** (default): the interactive graphical node chart on the left, with a
  node inspector, clickable **Upstream** / **Downstream** connection lists, and
  a live syntax-highlighted `.script` source preview on the right.
- **Flow Chart**: full-width graphical node chart with minimap, pan/zoom, node
  dragging, keyboard wire navigation, and **Fit** / **Whole** / **Reset**
  controls.
- **Outline**: searchable tables for **Functions**, **Entity Calls**, **Entity
  Refs**, **Anim Hooks**, and **Issues**, paired with the detail and source
  preview pane.

Use the **Expand** button in the workbench header to let the node chart fill
the Levels centre canvas, or restore split view beside the 3D/2D viewports at
any time.

#### Scope and display filters

Large idTech4 maps can contain dozens of routines and hundreds of entity
references. Use the scope strip to narrow the flow chart without editing the
script:

- **All**: every map script flow, trigger chain, animation frame hook, and
  standalone helper, grouped into labelled swimlanes.
- **Map Start**: only flows reachable from **worldspawn** and global `main()`.
- **Focus**: the upstream and downstream neighbourhood of a chosen function,
  entity, or animation hook. When **Follow Map Selection** is enabled under
  **Display**, selecting an entity in the 2D/3D viewport or Outliner
  automatically highlights or focuses it in the chart.
- **Problems**: only nodes and wires connected to script errors or warnings.

Under **Display**, toggle **Entity Targets & Refs**, **Group Bulk Entity Refs
(>3)** (which collapses long per-function entity lists and dynamic
`sys.getEntity("prefix_" + ...)` matches into clean group cards), **Animation
Frame Hooks (.def)**, **External Script Modules**, **Utility Helpers**,
**Global & Namespace Variables**, and **Unreferenced Functions**.

Click **SVG** in the workbench header (or run `map script-graph --svg`) to
export the current view as a standalone dark- or light-theme SVG diagram.

### Script discovery across Doom 3 and Quake 4

SlopStudio checks loose files first and then mounted `.pk4` archives (the open
package and the selected game installation's base packages):

1. Doom 3 companion script beside the map (`maps/x/y.script`).
2. Quake 4 map script (`scripts/maps/y.script` or `script/maps/y.script`).
3. Worldspawn's `script` key when present. When more than one candidate exists
   (for instance, a map whose worldspawn `script` key names a shared script
   while `scripts/maps/<stem>.script` defines its `call` entry point),
   SlopStudio prefers the file defining worldspawn's `call` target as primary
   and includes the others as supporting sources.
4. `#include` directives (followed recursively), `scripts/main.script` /
   `script/doom_main.script`, and matching `.def` files that contain model
   animation `frame <n> call <function>` hooks targeting the map's script.

Scripts read from a `.pk4` archive are marked `[PK4]` in the workbench and
**Health** panel; clicking **Open in Code** extracts a temporary read-only copy
and jumps straight to the target line.

### Inspect entity links and callbacks

idTech4 entities invoke script functions through several keys:

- On **worldspawn**, every key that starts with `call` (`call`, `call2`,
  `call_lights` and so on). Each function starts when the map loads; a missing
  one stops the map from loading, so SlopStudio reports it as an error.
- On other entities, `call`, Quake 4 lifecycle and AI callbacks (`script_*`
  such as `script_postHeal`, `script_init`, `script_death`, `script_damage`,
  `script_first_sight`, `script_used_up`, `spawn_script_*`, `call_*`,
  `enter_script`, `exit_script`, `gui_parm_script*`), and numbered `call<n>` /
  `gui_parm<n>` keys whose values hold a `namespace::function` name. Trailing
  space-separated arguments (such as `tramCar_Scripts::SetIdealTrack ExitC`)
  are preserved separately from the function name.
- On `target_callobjectfunction`, `call` names a method on each target's script
  object rather than a global or namespaced function.

In the **Entity Inspector**:

- Script-call keys show resolved/missing icons and tooltips, offer autocomplete
  suggestions from the map script's defined functions, and provide **Open
  Function in Code**, **Create Function in Map Script**, and **Show in Script
  Flow Chart** in their context menu.
- A **Map Script** section lists every function the selected entity calls and
  every script function that references it via `$name`, `sys.trigger($name)`,
  or dynamic `sys.getEntity("prefix_" + ...)`, alongside a **Script Flow**
  quick button in the entity summary header.

The **Map** tab's **Checklist** also shows a **Map Script** status row, and
**Health > MAP SCRIPT** groups all script findings with one-click **Fix**
support for missing function stubs on loose scripts.

### Create a missing function or new script

When a call key names a function no script defines (on a loose map script),
choose **Create Function in Map Script** from the **Inspector**, **Create
Stub** from the **Map Script** workbench, or **Fix** in the **Health** tab.
SlopStudio adds an empty function stub — placing `ns::fn` inside the last
`namespace ns { }` block (creating missing namespaces cleanly) or at the end of
the file — while leaving the rest of the file byte-identical, then opens the
new body in **Code**:

```sh
slopstudio --cli map script-add-function base/maps/test/lab.map map_lab::open_door --output base/maps/test/lab.script --overwrite --dry-run
```

For a map with no script yet, **Open Map Script** (or **Create Script…** in the
workbench) creates a companion script with a `map_<name>` namespace and `main`
function, and adds the matching `call` key to worldspawn as one undoable edit:

```sh
slopstudio --cli map script-new base/maps/test/lab.map --output base/maps/test/lab.script
```

### Check script references and animation hooks

Scripts reference map entities by their `name` key via `$door_1`,
`sys.getEntity("door_1")`, or dynamic prefix expressions such as
`sys.getEntity("vista_debris_" + i)`:

- A `$name` or static `sys.getEntity("name")` not carried by any entity in the
  map is reported as a `script-entity-missing` warning at its script line.
- Runtime entities spawned by the engine (`$player1`, `$world`, `$null_entity`)
  are recognised and not flagged.
- Dynamic prefix calls match every entity whose `name` begins with the prefix
  and appear as grouped entity cards in the flow chart.
- `sys.trigger($name)` calls and `thread fn()` launches are tracked distinctly
  so trigger chains and concurrent routines stand out clearly in the graph.
- `.def` model animation `frame <n> call <fn>` commands targeting the map's
  script appear as **Anim Hook** entry nodes in both the workbench and CLI.

### Command-line parity

From the command line, `map script` and `map script-graph` share the same
discovery and graph engine as the **Levels** page, including repeatable
`--package` support for `.pk4` archives or full game folders:

```sh
slopstudio --cli map script q4base/maps/game/airdefense1.map --package q4base --json
slopstudio --cli map script-graph q4base/maps/game/airdefense1.map --package q4base --scope start --svg airdefense1-start.svg --overwrite
slopstudio --cli map script-graph q4base/maps/game/airdefense1.map --package q4base --focus npc_anderson_outdoor --svg anderson-flow.svg --overwrite
```

### How the report names problems

Each problem carries a stable code, a severity and, when it is about an
entity, the entity's id:

| Code | Severity | Meaning |
| --- | --- | --- |
| `script-missing` | Warning or note | The map has no script; a warning when its entities call functions |
| `script-call-missing` | Error on worldspawn, warning elsewhere | A call key names a function no script defines |
| `script-call-declared-only` | Warning | The function is declared but never given a body |
| `script-call-empty` | Warning | A call key is empty |
| `script-object-method-unknown` | Note | No script read declares the method `target_callobjectfunction` calls |
| `script-entity-missing` | Warning | `$name` or `sys.getEntity("name")` names no entity in the map |
| `script-main-not-called` | Warning | A `main` inside a namespace that nothing names |
| `script-no-entry` | Note | Nothing in the script runs when the map starts |
| `script-unclosed-brace` and other `script-` codes | Error | The script's own syntax problems |

See [Command line](manual/cli.md#check-idtech4-map-scripts) for every option and the
JSON fields.

## Editor profiles and controls

An editor profile makes the **Levels** page answer the mouse and keyboard like a level editor you already know: which
button pans, how you select, how the camera moves, how the views are laid out and which keys do what. Pick one of 24
profiles, then adjust its gestures and keys to suit you.

> [!NOTE]
> **Status: Partial.** All 24 profiles change the Levels page's gestures, camera, keys and starting layout, and
> automated tests check each one. They are adaptations, not copies of the original editors: native tool modes,
> preference files and some upstream keys are not reproduced, and no profile has been tried with real input devices or
> screen readers yet.

### What a profile changes

- **2D views:** which buttons pan and zoom; how a click selects, adds or toggles; what a drag over empty space does
  (select an area, draw a brush or resize the selection); and, in the Radiant-style profiles, middle-click and arrow-key
  control of the 3D camera, and its other drive keys while no command uses the key.
- **3D camera:** an orthographic view that orbits the map (SlopStudio Default) or a first-person camera with its own
  field of view; the look, orbit and pan drags; what the wheel does; and the keys that fly or drive the camera.
- **Material clicks:** Q3Radiant, GtkRadiant and both NetRadiant profiles sample, paint and paste materials with the
  middle button in the 3D view.
- **Keys:** the keys of Levels commands, such as <kbd>Space</kbd> to duplicate in the Radiant profiles. A profile can
  also take a command's key away when it needs that key for something else: TrenchBroom's <kbd>W</kbd> flies the
  camera, so **3D Wireframe** has no key there.
- **Layout and grid:** how the Levels views are arranged, the grid size you start with when you switch profile, and
  whether choosing or stepping the grid turns **Snap** on (NetRadiant Custom and NetRadiant do; set it per profile on
  the **Editing** tab).
- **Duplicate placement:** TB and NRC start copies at their source position. The
  optional nudge uses one grid step right and down in the active plan; configure
  it per profile on the **Editing** tab. NRC requires object mode for duplication.
- **Sidebars:** which side each Levels sidebar tab starts on, which is open first, and what the tabs are called, such
  as **Entity List** in the Radiant profiles and **Face Edit** in the Hammer ones. Each family of profiles remembers
  the tabs you move; see [Use the sidebars](manual/levels.md#use-the-sidebars). **Browse Editor Profiles…** shows both
  sidebars of the profile you are looking at.

### What a profile does not change

- **Your maps.** Every profile edits the same documents with the same undo, assets and build services. The Hammer
  profile does not add VMF files, and Doom 3 maps open in every profile, not only DarkRadiant's.
- **The rest of the studio.** Other pages, panels and docks stay as they are. The **Models** page and the Mesh Editor
  have their own profiles, modelled on Blender, 3ds Max and MilkShape 3D (see
  [Choose your controls](manual/models.md#choose-your-controls)); they follow the **Blender Style** level profile until
  you choose one there.
- **Native modes and preferences.** Modal tools such as GtkRadiant's edge and vertex dragging, Doom Builder's V, L, S
  and T modes and the gizmos of the scene editors are not reproduced, and preference files from other editors cannot
  be imported. Each profile's block in the [profile reference](manual/editor-profiles.md#profile-reference) lists its gaps.
- **Your own keys.** Keys you set in **Help** > **Keyboard Shortcuts** always win over the profile's.

### Choose a profile

1. On the **Levels** page, choose **Controls** on the view toolbar. The button shows the current profile, such as
   **SlopStudio** or **TrenchBroom**.
2. Choose **Browse Editor Profiles…** to search by name, aliases such as NRC or TB, or engine family.
3. Review the default layout, gestures, command shortcuts and workflow differences, then choose **Use Profile**.
   Browsing does not change your settings. The **Controls like** menu still offers an immediate selection.

The same choice is **Editor profile** in **Settings** > **Appearance and Language** > **Editing**, and the
**Workspace and Editor Profile** step of [first-run setup](manual/first-run.md) opens it with **Choose Editor Profile**.

| Profile | ID | Starting views | Grid |
| --- | --- | --- | --- |
| SlopStudio Default | `slopstudio-default` | One view, 2D first | 64 units |
| TrenchBroom Style | `trenchbroom` | One view, 3D first | 16 units |
| NetRadiant Custom Style | `netradiant-custom` | 3D camera beside a 2D view | 16 units |
| NetRadiant Style | `netradiant` | 3D camera beside a 2D view | 8 units |
| GtkRadiant 1.6.0 Style | `gtkradiant-1-6` | 3D camera beside a 2D view | 8 units |
| GtkRadiant 1.4 Style | `gtkradiant-1-4` | 3D camera beside a 2D view | 8 units |
| GtkRadiant 1.5 Style | `gtkradiant-1-5` | 3D camera beside a 2D view | 8 units |
| QeRadiant Style | `qeradiant` | 3D camera beside a 2D view | 8 units |
| Q3Radiant Style | `q3radiant` | 3D camera beside a 2D view | 8 units |
| DoomEdit Style | `doomedit` | 3D camera beside a 2D view | 8 units |
| BSP Quake Editor Style | `bsp` | Four views: camera, top, front and side | 16 units |
| DarkRadiant Style | `darkradiant` | 3D camera beside a 2D view | 8 units |
| QuArK Style | `quark` | Four views: camera, top, front and side | 16 units |
| Hammer / Worldcraft Style | `hammer` | Four views: camera, top, front and side | 16 units |
| J.A.C.K. Style | `jack` | Four views: camera, top, front and side | 16 units |
| Sledge Style | `sledge` | Four views: camera, top, front and side | 16 units |
| Doom Builder 2 / X Style | `doom-builder` | One view, 2D first | 32 units |
| Ultimate Doom Builder Style | `ultimate-doom-builder` | One view, 2D first | 32 units |
| SLADE Style | `slade` | One view, 2D first | 32 units |
| Eureka Style | `eureka` | One view, 2D first | 16 units |
| Unreal Editor Style | `unreal` | One view, 3D first | 16 units |
| Unity Scene View Style | `unity` | One view, 3D first | 16 units |
| Godot 3D Style | `godot` | One view, 3D first | 16 units |
| Blender Style | `blender` | One view, 3D first | 16 units |

CLI profile selection also accepts familiar names such as `NRC`, `TB`, `GtkRadiant 1.4.0`,
`GtkRadiant 1.5.0`, `GtkRadiant 1.6.0` and `QE Radiant`. These resolve to the same saved
profile IDs. Quote names containing spaces, for example `editor select "GtkRadiant 1.5.0"`.

### See every gesture and key

Choose **Controls** > **Show Every Gesture and Key...** for a searchable list of everything the Levels views answer to
under your profile, including your own changes. The window can stay open beside your work. Where a profile differs
from the editor it follows, the list starts with **Profile adaptations**. Each Levels view also gives a screen reader
its controls after its own description, and **Help** > **Keyboard Shortcuts** lists the keys of every command.

The **Layout** button next to **Controls** can override the profile's arrangement with **One view, 2D first**,
**One view, 3D first**, **3D camera beside a 2D view**, **Four views: camera, top, front and side** or
**Camera Above Plans** (a wide camera above Top, Front and Side), or **Camera Beside Plans**
(a tall camera beside three stacked plans), keeping the
profile's gestures and keys. **Follow Editor Profile** goes back to the profile's own layout.

### Customise gestures and camera keys

1. Choose **Controls** > **Customize Gestures…**. The same window opens from **Customize Gestures…** under
   **Editor profile** in **Settings**, and from **View** > **Customize Editor Gestures…**. It edits the current profile
   only; each profile keeps its own changes.
2. Change fields on the **2D Plan**, **3D Camera**, **Camera Keys** and **Editing** tabs. **Profile default** follows the built-in
   value. Key fields also offer **Custom key**, where you press the key, and **None**, which turns the key off.
3. Read the status line under the tabs. A conflict, such as two gestures on one button, disables **Apply**. If a
   camera key might take priority over a command's key, a button such as **2 possible shortcut overlaps** lists them.
4. Choose **Apply**. Closing the window without applying drops your changes, and **Restore Defaults** sets every field
   back to the profile's own values, ready to apply.

Movement keys are single keys without <kbd>Ctrl</kbd>, <kbd>Alt</kbd> or <kbd>Shift</kbd>, and one key cannot move two
ways. <kbd>Esc</kbd>, <kbd>Tab</kbd>, modifier keys and lock keys are reserved, except that **Hold during mouse look to keep the
selection in view** may be <kbd>Tab</kbd>, since it acts only during mouse look. **Toggle mouse look** may use modifiers.
**Hold to pan** (2D Plan) and **Hold for mouse look** (Camera Keys) work while you hold the key, and stop when you
release it or the view loses focus.

**Camera speed for held keys** (**3D Camera**) is the speed the camera keys fly and drive at: **Scale with the map**,
or a speed from 50 to 9999 units per second. **Increase Camera Speed** and **Decrease Camera Speed** change the same
value. **Camera drive keys also work here while no command uses the key** (**2D Plan**) lets a 2D view pass the
camera's drive keys on, as Radiant's camera keys do; it is on in the Radiant profiles. From the command line,
`camera.moveSpeed=750` (or `auto`) and `plan.cameraDriveKeys=off` set them; see
[Look around the map](manual/levels.md#look-around-the-map).

**Export…** saves your changes to a SlopStudio `.json` file, and **Import…** loads one into the window for you to
apply. A file only imports into the profile it was made for.

The same duplicate preference is available to automation:

```sh
slopstudio --cli editor gestures netradiant-custom --set editing.nudgeAfterDuplicate=on --json
slopstudio --cli editor gestures netradiant-custom --set editing.nudgeAfterDuplicate=default --json
```

The **Editing** tab also has **Choosing or stepping the grid turns Snap on**, which is on in the NetRadiant Custom
and NetRadiant profiles and off elsewhere; `editing.gridChangeEnablesSnap=on|off` sets it from the command line.
**Quick turns pivot on the grid point nearest the selection's centre while Snap is on** is on in the NetRadiant Custom
and TrenchBroom profiles and off elsewhere, so **Rotate 90° Left/Right** and **Rotate X/Y/Z** keep on-grid brushes on the
grid there; `editing.quickTurnSnapsPivot=on|off` sets it from the command line.
**Flips mirror about the selection's centre rounded to half the grid while Snap is on** is on in the TrenchBroom
profile and off elsewhere, so an on-grid selection flips in place and an off-grid one keeps its on-grid sides on the
grid; `editing.flipSnapsPivot=on|off` sets it from the command line.
**A drag inside the Rotate tool's rings turns the selection freely** is on everywhere except the TrenchBroom profile,
whose rotate handle has no free turn, so a click or drag inside the rings selects and moves as **Select** does there;
`editing.objectRotateFreeTurn=on|off` sets it from the command line.

Add `--dry-run` to preview the preference without writing settings. This changes
ordinary and unique GUI duplication; `map duplicate` and **Duplicate with Offset…** use
their explicit offsets.

### Customise command keys

1. Choose **Help** > **Keyboard Shortcuts**, or **Keyboard Shortcuts…** in **Settings** > **Accessibility**.
2. Type part of a command name, a key or a page in the filter. The **Works on** column shows where each key acts.
3. Select the command, choose **Change Keys…** and press the new keys. The window tells you whether they are free, or
   which command they would be taken from.
4. Choose **Assign**. **No Keys** leaves the command without keys; it still runs from its menu and from command search.

- New keys need <kbd>Ctrl</kbd> or <kbd>Alt</kbd>, or a function key, because plain keys are typed in fields and used
  by the views.
- A few commands the studio relies on keep their keys, and you cannot take keys from them.
- **Reset** gives the selected command its default keys again, and **Reset All** does so for every command you changed.
- The list also shows keys the Levels views handle themselves, such as <kbd>F</kbd> to frame the selection. These
  cannot be changed; where a profile gives the same key to a command, the command wins.

### Behaviour every profile shares

- In component mode, **Alt+wheel** cycles overlapping handles; **Tab** and
  **Shift+Tab** cycle at the last component pick in the focused view. These local
  component keys take precedence over assigned commands while that mode is
  active. The named **Next/Previous Overlapping Component** commands can be
  assigned other keys. **Cycle overlapping components with wheel (None
  disables)** in **Customize Editor Gestures…** changes each view's wheel chord.
  An older custom FOV wheel binding keeps its chord and disables conflicting
  new camera cycling; explicitly assigning both to overlapping chords is refused.
- In a 2D view, a right click opens the map actions menu, a left drag on the selection moves it, and the handles
  resize it. In the 3D view, the labelled X, Y and Z handles resize a Quake-family selection.
- The **Draw Brush**, **Paint** and **Sample** camera tools work the same everywhere; while one is active it takes the
  plain left button in the 3D view. New brushes use the material in the **Material** box above the views.
- Every command stays in the menus and command search, whatever key a profile gives it. A command with no default key,
  such as **Cycle Map View** or **Zoom In**, gets one only from a profile or from you, and that key works only on the
  Levels page.
- The 3D view takes its fly keys only while it has focus; elsewhere those keys keep their commands.
- Losing focus, hiding a view or switching profile ends mouse look and camera flight. A selection dragged in the 3D
  view moves as one undo step, and <kbd>Esc</kbd> drops a move still in progress.
- Reduced motion does not slow mouse look or flight, which follow your hand.

### Move and insert components

**Insert Vertex** is available in command search and Geometry for every profile.
In the TrenchBroom profile, **Shift+drag** on an edge or face grid point also
starts insertion while editing vertices. Existing vertex handles retain their
selection role. Customise or disable this gesture with
`plan.componentInsertModifiers` and `camera.componentInsertModifiers` in
**Customize Editor Gestures…**; `none` disables the modifier gesture and leaves
the named tool available. Both fields use the existing profile import/export,
reset and CLI settings.

The TrenchBroom profile enables **World-axis component dragging with live
constraints and snapping** for movement and insertion. Perspective drags stay
horizontal; hold **Alt** for vertical movement. In plan views, movement stays
on the displayed plane and Alt has no effect. Press **Shift** after moving to
constrain the dominant movement axis. Release it to move freely again.

Snapping is relative to the grabbed handle. Hold **Ctrl** (**Cmd** on macOS)
for absolute vertex snapping; this can also align its hidden coordinate to
the grid. Edges and faces keep relative snapping. A Ctrl click still toggles
selection; dragging preserves the selected set when the grabbed geometry is
already selected. Ctrl and Alt may accompany the Shift insertion gesture.
Initial Shift starts insertion without choosing an axis.

`plan.componentAxisDrag` and `camera.componentAxisDrag` independently enable
this behaviour through gesture preferences, import/export and `editor gestures`.
Other profiles keep their existing defaults. Constraint and snap state appear
in the viewport description; numeric component tools remain available in every
profile. Labelled X/Y/Z segments show the movement distance, with a thicker
segment for the constrained axis and dashes while geometry is being checked.
Leaving vertical movement starts a fresh relative trace; the status retains
the total displacement. Complete TB/NRC gesture parity remains planned.

To snap exactly to another corner, pick one geometric brush vertex, then
**Alt+Shift+click** an existing vertex in the TrenchBroom profile. Coincident
picks in several brushes can move together. The target bypasses grid rounding;
merges, scene locks and component UV lock use the normal geometry checks and
one undo step. A drag with this chord moves the grabbed handle instead.

`plan.componentQuickSnapModifiers` and `camera.componentQuickSnapModifiers`
customise or disable this click independently of world-axis dragging. Their TB
default is `shift+alt`; other profiles use `none`. An older conflicting
selection shortcut keeps priority and disables the inherited quick-snap chord;
explicitly assigning both roles to one chord is refused. **Snap Picked Vertex…**
provides a keyboard target list in every profile. Projected plan stacks can
contain several different depths: use overlap cycling to pick one geometric
corner before snapping.

### Use the command line

The `editor` commands read and change the same settings as the studio. Profile IDs and aliases such as `hammer++`,
`udb` or `slade3` both work; settings always store the profile's ID. A change made on the command line applies the
next time the studio loads its settings; it does not control a studio that is already running.

```sh
slopstudio --cli editor profiles
slopstudio --cli editor controls trenchbroom
slopstudio --cli editor select netradiant-custom
slopstudio --cli editor gestures hammer --set camera.flyKeys.forward=I --dry-run --json
slopstudio --cli editor gestures trenchbroom --set plan.componentCycleWheelModifiers=ctrl+alt --set camera.componentCycleWheelModifiers=none
```

| Command | What it does |
| --- | --- |
| `editor profiles` | List every profile with its bindings |
| `editor current` | Show the selected profile |
| `editor select <profile>` | Select a profile |
| `editor controls [profile]` | Print a profile's layout, grid, 2D gestures, 3D camera and keys, with your changes |
| `editor gestures [profile]` | Show, change (`--set field=value`), reset (`--reset`), import (`--input`) or export (`--output`) gesture settings |
| `editor clipper` | Inspect or change shared clipper preferences, including `--set wrapMerge=on`, preview with `--dry-run`, or restore defaults with `--reset` |
| `editor layout [preference]` | Show or set the layout: `profile`, `single-2d`, `single-3d`, `camera-and-plan`, `four-views`, `camera-above-plans` or `camera-beside-plans`; `--panes front,side` (or `all`) chooses the plan panes the three-plan layouts show |
| `editor view-links` | Show or set the linked 2D view and camera-follow options |
| `editor keys` | List the keys you gave commands; `--reset` puts every default back |

Add `--json` for machine-readable output, and `--settings-file <path>` to work on a separate settings file instead of
your own. [Command line](manual/cli.md) covers the rest.

Clipper fields are `material=inherit|current|custom`, `customTexture=<name>`,
`resetPoints=on|off`, `resetSide=on|off`, `twoPointsInPlan=on|off` and
`doubleClick=none|clip|split`, plus `wrapMerge=on|off`. Repeat `--set` for an atomic change. **Quick Clip**
is available as a named command in every profile; NetRadiant Custom additionally
uses Ctrl+left-click in plan views. Its `plan.quickClipModifiers` gesture is
remappable, with `none` disabling it. Existing custom selection chords take
priority over this new default. See [clipping](manual/levels.md#clip-brushes-across-views)
for material, reset and cancellation behaviour.

Camera point behaviour is configured per profile with **Customize Gestures… >
3D Camera** or `editor gestures`: `camera.clipViewAxis=on|off` chooses the
two-point plane policy, and `camera.clipDragStyle=surface|world|view` chooses
modified point movement. NRC defaults to `on` and `world`; other profiles use
`off` and `surface`. Hold Shift or Alt after pressing a point for constrained
movement, or Ctrl to return to brush surfaces. These settings share normal
dry-run, import/export and atomic preference application.

### Profile reference

Each block lists the profile's mouse gestures and the keys that differ from the SlopStudio defaults, which are listed
in [Level editing](manual/levels.md#work-from-the-keyboard). Rows that every profile shares are described under
[Behaviour every profile shares](manual/editor-profiles.md#behaviour-every-profile-shares). On macOS, <kbd>Ctrl</kbd> means <kbd>Cmd</kbd>, for
keys and clicks alike.

<details>
<summary>SlopStudio Default</summary>

ID `slopstudio-default`. One view, 2D first, 64-unit grid. 3D camera: orthographic, orbiting the map.

| Action | 2D view | 3D view |
| --- | --- | --- |
| Pan | Middle drag | Middle drag, <kbd>Shift</kbd>+left drag, <kbd>Ctrl</kbd>+left drag |
| Zoom | Wheel | Wheel |
| Select | Left click; <kbd>Ctrl</kbd>+left click adds or removes one; <kbd>Shift</kbd>+left click adds one | Left click |
| Select by area | Left drag over empty space | — |
| Move the selection | Arrow keys nudge it | — |
| Resize the selection | Left drag its handles | — |
| Orbit | — | Left drag |

| Command | Keys |
| --- | --- |
| Maximize or Restore Active View | <kbd>Ctrl</kbd>+<kbd>Space</kbd> |

Every other command keeps the keys listed in [Level editing](manual/levels.md#work-from-the-keyboard). Not implemented yet: Focus Level View (<kbd>F3</kbd>) and Focus Inspector (<kbd>F8</kbd>).

</details>

<details>
<summary>TrenchBroom Style</summary>

ID `trenchbroom`. One view, 3D first, 16-unit grid. 3D camera: first-person, 90 degree field of view.

**Sweep Tool** uses <kbd>Y</kbd> with brush faces picked. Its active viewport
uses Enter to create and `[` / `]` to decrease/increase scale, with user command
shortcuts taking precedence. See [Sweep selected faces](manual/levels.md#sweep-selected-faces)
for cap movement, rotation, scaling and cancellation.

| Action | 2D view | 3D view |
| --- | --- | --- |
| Pan | Right drag, middle drag | Middle drag |
| Zoom | Wheel | <kbd>Shift</kbd>+wheel zooms the field of view |
| Select | Left click; <kbd>Ctrl</kbd>+left click adds or removes one | Left click; <kbd>Ctrl</kbd>+left click adds or removes one; <kbd>Shift</kbd>+left click picks a face |
| Select by area | <kbd>Shift</kbd>+left drag | — |
| Draw a brush | Left drag over empty space (<kbd>Shift</kbd> square, <kbd>Ctrl</kbd>+<kbd>Shift</kbd> cube) | — |
| Move the selection | Arrow keys nudge it; <kbd>Page Up</kbd> and <kbd>Page Down</kbd> along the view's depth | Arrow keys nudge it along the nearest horizontal axes, <kbd>Page Up</kbd> and <kbd>Page Down</kbd> along Z; left drag it; with <kbd>Alt</kbd>, up and down |
| Resize the selection | Left drag its handles | — |
| Look around | — | Right drag |
| Orbit | — | <kbd>Alt</kbd>+right drag |
| Move forward and back | — | Wheel |
| Fly | — | <kbd>W</kbd> forward, <kbd>S</kbd> back, <kbd>A</kbd> left, <kbd>D</kbd> right, <kbd>Q</kbd> up, <kbd>X</kbd> down; <kbd>Shift</kbd> faster, <kbd>Alt</kbd> slower |

| Command | Keys |
| --- | --- |
| Delete Selection | <kbd>Delete</kbd>, <kbd>Backspace</kbd> |
| Invert Selection | <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>A</kbd> |
| Isolate Selection | <kbd>Ctrl</kbd>+<kbd>I</kbd> |
| Hide Selection / Show All Hidden | <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>I</kbd> / <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>I</kbd> |
| Clip Tool | <kbd>C</kbd> |
| Assemble Brush Tool | <kbd>B</kbd>; <kbd>Enter</kbd> in a view creates the brush |
| Rotate Tool (on, or back to **Select**) | <kbd>R</kbd> |
| Scale Tool (on, or back to **Select**) | <kbd>T</kbd> |
| Shear Tool (on or off) | <kbd>G</kbd> |
| Smaller Grid / Larger Grid | <kbd>-</kbd>, <kbd>[</kbd> / <kbd>+</kbd>, <kbd>=</kbd>, <kbd>]</kbd> |
| Snap to Grid | <kbd>Alt</kbd>+<kbd>0</kbd> |
| Cycle Map View | <kbd>Space</kbd> |
| Frame Selection | <kbd>Ctrl</kbd>+<kbd>U</kbd> |
| Reset 2D Views | No key: TrenchBroom's <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>U</kbd> stays **Read Aloud**; give it one in **Keyboard Shortcuts** |
| Reset Camera Zoom | <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>Z</kbd> |
| Carve | <kbd>Ctrl</kbd>+<kbd>K</kbd> |
| Hollow | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>K</kbd> |
| Show Grid | <kbd>0</kbd> |
| Grid 1 to 256 | <kbd>1</kbd> to <kbd>9</kbd> |
| Edit Vertices / Edit Edges / Edit Faces | <kbd>V</kbd> / <kbd>E</kbd> / <kbd>F</kbd> |
| Snap Vertices to Grid | <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>Shift</kbd>+<kbd>V</kbd> |
| Create Linked Duplicate | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>D</kbd> |
| Lock Component UVs | <kbd>U</kbd> |
| Roll Clockwise / Counter-clockwise | <kbd>Alt</kbd>+<kbd>Up</kbd> / <kbd>Alt</kbd>+<kbd>Down</kbd> |
| Rotate 90° Right / Left (yaw) | <kbd>Alt</kbd>+<kbd>Left</kbd> / <kbd>Alt</kbd>+<kbd>Right</kbd> |
| Pitch Clockwise / Counter-clockwise | <kbd>Alt</kbd>+<kbd>Page Up</kbd> / <kbd>Alt</kbd>+<kbd>Page Down</kbd> |
| Flip Horizontal / Flip Vertical | <kbd>Ctrl</kbd>+<kbd>F</kbd> / <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>F</kbd> |
| Duplicate and Move Left / Right / Forward / Back | <kbd>Ctrl</kbd>+<kbd>Left</kbd> / <kbd>Ctrl</kbd>+<kbd>Right</kbd> / <kbd>Ctrl</kbd>+<kbd>Up</kbd> / <kbd>Ctrl</kbd>+<kbd>Down</kbd> (with nothing to copy, they pan the 2D view) |
| Duplicate and Move Depth Up / Depth Down | <kbd>Ctrl</kbd>+<kbd>Page Up</kbd> / <kbd>Ctrl</kbd>+<kbd>Page Down</kbd> (Doom maps keep them for the ceilings) |
| Show Face Inspector | <kbd>Ctrl</kbd>+<kbd>3</kbd> while the keyboard focus is in **Levels**; elsewhere it still opens **Models** |
| Show Map (the **Map** tab, TrenchBroom's Map inspector) | <kbd>Ctrl</kbd>+<kbd>1</kbd> while the keyboard focus is in **Levels**; elsewhere it still opens **Workspace** |
| Convert Selection to Patches | <kbd>Ctrl</kbd>+<kbd>P</kbd> while the keyboard focus is in **Levels**, outside its text fields, and brushes or faces are selected; elsewhere, and in a text field, it still opens **Go to File** |

**3D Wireframe**, **Draw Sector** and **Grid 0.125** to **Grid 0.5** have no key, as in TrenchBroom;
<kbd>-</kbd> and <kbd>[</kbd> reach the fractional grids. <kbd>V</kbd>, <kbd>E</kbd> and
<kbd>F</kbd> turn on vertex, edge and face editing, as TrenchBroom's tools do;
pressing the key of the current mode turns it off. <kbd>F</kbd> no longer frames
the selection in the 2D views here: use <kbd>Ctrl</kbd>+<kbd>U</kbd>. Patch control
points share vertex editing rather than having their own tool. Object area selection
uses <kbd>Shift</kbd>+drag in the plan view. In component mode, a plain lasso
toggles enclosed handles, while <kbd>Ctrl</kbd> adds them, in both plan and camera.
The component lasso policy is configurable in **Customize Editor Gestures…**.
All profiles share complete-boundary conversion when switching component modes,
plus touching conversion, Grow, Shrink and Connected commands under
**Component Selection**. These are SlopStudio's common topology-selection rules;
they do not establish native shortcut parity with another editor.
For automation, use `editor gestures trenchbroom --set plan.componentBandToggles=off --set camera.componentBandToggles=off`;
`--reset` restores this profile's plain-toggle/Ctrl-add behaviour.
<kbd>Ctrl</kbd>+<kbd>F</kbd> stays **Find** instead of flipping objects.

</details>

<details>
<summary>NetRadiant Custom Style</summary>

ID `netradiant-custom`. 3D camera beside a 2D view, 16-unit grid. 3D camera: first-person, 100 degree field of view.

| Action | 2D view | 3D view |
| --- | --- | --- |
| Pan | Right drag | Right drag |
| Zoom | Wheel, <kbd>Alt</kbd>+right drag | — |
| Select | Left click; again to pick the next object under the pointer; <kbd>Shift</kbd>+left click adds or removes one | Left click; <kbd>Shift</kbd>+left click adds or removes one; <kbd>Ctrl</kbd>+left click picks a face |
| Select by area | <kbd>Shift</kbd>+left drag | — |
| Draw a brush | Left drag over empty space, nothing selected (<kbd>Shift</kbd> square, <kbd>Ctrl</kbd> cube) | — |
| Move the selection | <kbd>Alt</kbd>+arrow keys nudge it; keypad <kbd>+</kbd> and <kbd>-</kbd> along Z | <kbd>Alt</kbd>+arrow keys nudge it in the last 2D view's axes, keypad <kbd>+</kbd> and <kbd>-</kbd> along Z; left drag it; with <kbd>Alt</kbd>, up and down |
| Resize the selection | Left drag its handles, or over empty space beside it | — |
| Steer the 3D camera | Middle click aims it at the point; <kbd>Ctrl</kbd>+middle click moves it there; arrow keys drive it; <kbd>A</kbd> and <kbd>D</kbd> strafe it while no command there can act on the key | — |
| Look around | — | Right click to start or stop, then move the mouse |
| Orbit | — | <kbd>Alt</kbd>+right drag |
| Move forward and back | — | Wheel, toward the pointer |
| Fly while looking | — | <kbd>W</kbd> forward, <kbd>S</kbd> back, <kbd>A</kbd> left, <kbd>D</kbd> right; <kbd>Shift</kbd> faster, <kbd>Alt</kbd> slower |
| Keep the selection in view | — | Hold <kbd>Tab</kbd> while looking; the wheel moves nearer or farther |
| Drive | — | <kbd>Up</kbd> forward, <kbd>Down</kbd> back, <kbd>A</kbd> left, <kbd>D</kbd> right, <kbd>Left</kbd> turn left, <kbd>Right</kbd> turn right; each press steps 32 units or 22.5 degrees; while looking, the turn keys strafe |
| Material and surface clicks | — | Middle click: sample the material and copy the surface; <kbd>Ctrl</kbd>+middle click: wrap the copied surface onto one face; <kbd>Shift</kbd>+middle click: paste values onto the hit and the selection; <kbd>Shift</kbd>+<kbd>Alt</kbd>+middle click: paste mapping values only; <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+middle click: wrap mapping only; <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+middle click: project the copied surface onto the hit and the selection; <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Alt</kbd>+middle click: project mapping only |

| Command | Keys |
| --- | --- |
| Duplicate Selection | <kbd>Space</kbd> |
| Duplicate, Make Unique | <kbd>Shift</kbd>+<kbd>Space</kbd> |
| Delete Selection | <kbd>Delete</kbd>, <kbd>Backspace</kbd>, <kbd>Z</kbd> |
| Select None | <kbd>C</kbd> |
| Invert Selection | <kbd>I</kbd> |
| Next 2D View (keeps the zoom and centres on the selection or the camera) | <kbd>Ctrl</kbd>+<kbd>Tab</kbd> |
| Top View / Front View / Side View | <kbd>Keypad 7</kbd> / <kbd>Keypad 1</kbd> / <kbd>Keypad 3</kbd> |
| 3D View | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>C</kbd> |
| Maximize or Restore Active View | <kbd>F12</kbd> |
| Frame Selection (the 2D views only, with a third to spare) | <kbd>&#96;</kbd> |
| Zoom 100% | No default key, as in NetRadiant Custom |
| Level Camera | <kbd>End</kbd> |
| Next Camera Mode / Previous Camera Mode | <kbd>Shift</kbd>+<kbd>]</kbd> / <kbd>Shift</kbd>+<kbd>[</kbd> |
| Far Clip in Camera (cubic clip) | <kbd>Ctrl</kbd>+<kbd>\\</kbd> |
| Shorter Draw Distance / Longer Draw Distance | <kbd>Ctrl</kbd>+<kbd>[</kbd> / <kbd>Ctrl</kbd>+<kbd>]</kbd> |
| Camera Floor Up / Camera Floor Down | <kbd>Page Up</kbd> / <kbd>Page Down</kbd> |
| Increase Camera Speed / Decrease Camera Speed (from 500 units per second) | <kbd>Shift</kbd>+<kbd>Keypad +</kbd> / <kbd>Shift</kbd>+<kbd>Keypad -</kbd> |
| Carve | <kbd>Shift</kbd>+<kbd>U</kbd> |
| Round Selection to Grid | <kbd>Ctrl</kbd>+<kbd>G</kbd> |
| Repeat Transforms | <kbd>Ctrl</kbd>+<kbd>R</kbd> |
| Rotate Selection… / Scale Selection… | <kbd>Shift</kbd>+<kbd>R</kbd> / <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>S</kbd> |
| Make 3-Sided Prism to Make 9-Sided Prism (in a map view, with a brush selected; otherwise the mode keys) | <kbd>Ctrl</kbd>+<kbd>3</kbd> to <kbd>Ctrl</kbd>+<kbd>9</kbd> |
| Move to Camera | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>V</kbd> |
| Connect Entities | <kbd>Ctrl</kbd>+<kbd>K</kbd> |
| KillConnect Entities (Quake, Nexuiz or Xonotic context) | <kbd>Shift</kbd>+<kbd>K</kbd> |
| Show Grid | <kbd>0</kbd> |
| Grid 1 to 256 | <kbd>1</kbd> to <kbd>9</kbd> |
| Edit Vertices / Edit Edges / Edit Faces | <kbd>V</kbd> / <kbd>E</kbd> / <kbd>F</kbd> |
| Translate Tool (on, or back to **Select**; in mouse look <kbd>W</kbd> moves the camera forward) | <kbd>W</kbd> |
| Rotate Tool (on, or back to **Select**) | <kbd>R</kbd> |
| Scale Tool, Rotate or Scale Tool | No default key, as in NetRadiant Custom; choose your own in **Keyboard Shortcuts** |
| Select or Transform Tool (**Transform** from **Select**, otherwise back to **Select**) | <kbd>Q</kbd> |
| Transform Tool | No default key, as in NetRadiant Custom |
| UV Tool (on, or back to **Select**) | <kbd>G</kbd> |
| Add Patch… (Simple Patch Mesh) | <kbd>Shift</kbd>+<kbd>P</kbd> |
| Cap Patch… (Cap Selection) | <kbd>Shift</kbd>+<kbd>C</kbd> |
| Centre Views on Selection | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Tab</kbd> |
| Insert Patch Rows / Insert Patch Columns | <kbd>Ctrl</kbd>+<kbd>Keypad +</kbd> / <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Keypad +</kbd> |
| Delete Last Patch Rows / Delete Last Patch Columns | <kbd>Ctrl</kbd>+<kbd>Keypad -</kbd> / <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Keypad -</kbd> |
| Invert Patch Facing | <kbd>Ctrl</kbd>+<kbd>I</kbd> |
| Transpose Patch | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>M</kbd> |
| Thicken Patch | <kbd>Ctrl</kbd>+<kbd>T</kbd> |
| Smooth Patch Columns | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>W</kbd> |
| Flip Texture V | <kbd>Shift</kbd>+<kbd>I</kbd> |
| Rotate Texture + / Rotate Texture − (45° about the texture origin) | <kbd>Shift</kbd>+<kbd>Page Up</kbd> / <kbd>Shift</kbd>+<kbd>Page Down</kbd> |
| Texture Scale V + / V − / U − / U + (Radiant scale step) | <kbd>Ctrl</kbd>+<kbd>Up</kbd> / <kbd>Ctrl</kbd>+<kbd>Down</kbd> / <kbd>Ctrl</kbd>+<kbd>Left</kbd> / <kbd>Ctrl</kbd>+<kbd>Right</kbd> |
| Texture Lock | <kbd>Shift</kbd>+<kbd>T</kbd> |
| Show Surfaces (shows the **Surface** tab, or hides it again; in mouse look <kbd>S</kbd> moves the camera back) | <kbd>S</kbd> |
| Map Info (the **Map** tab's **Statistics**, at its class table) | <kbd>M</kbd> |
| Run Last Build (**Build and Launch** has no key here) | <kbd>F5</kbd> |
| Make Detail / Make Structural | <kbd>Alt</kbd>+<kbd>D</kbd> / <kbd>Alt</kbd>+<kbd>S</kbd> |
| Move to Layer menu / Expand Selection to Layers | <kbd>Shift</kbd>+<kbd>Q</kbd> / <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Q</kbd> (NetRadiant Custom's <kbd>Ctrl</kbd>+<kbd>Q</kbd> stays **Quit**) |

**3D Wireframe** has no key. <kbd>V</kbd>, <kbd>E</kbd> and <kbd>F</kbd> turn vertex, edge and face editing on, or off
again in the mode already on, so <kbd>F</kbd> no longer frames the selection in the 2D views here; use <kbd>&#96;</kbd>.
Flip Texture U (<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>I</kbd>) and Smooth Patch Rows (<kbd>Ctrl</kbd>+<kbd>W</kbd>) have no key,
because the studio keeps those for **Initialize Project Manifest** and **Close Package**; give them keys in **Help** >
**Keyboard Shortcuts** if you want them. The texture keys step the **Surfaces** target as NetRadiant Custom's Surface
Inspector does: the **Surfaces** tab starts at a 45° **Rotation step** about the **Texture origin** and a 0.5 **Scale step**,
and <kbd>Ctrl</kbd>+arrow keys pan the 2D view only while nothing is targeted; see
[Step textures by Radiant increments](manual/levels.md#step-textures-by-radiant-increments). **Grid 0.125** to **Grid 0.5**, **Grid 512** and **Grid 1024** have no key, as in NetRadiant Custom;
<kbd>[</kbd> and <kbd>]</kbd> reach them. Choosing or stepping
the grid turns **Snap** on, as NetRadiant Custom does; you can turn that off on the **Editing** tab of
**Customize Gestures…**. Not implemented yet: Fit Texture (<kbd>Ctrl</kbd>+<kbd>F</kbd>) and Expand Selection (<kbd>Shift</kbd>+<kbd>E</kbd>). Copying or wrapping from a patch, and sampling depth or light colour, are not supported.

</details>

<details>
<summary>NetRadiant Style</summary>

ID `netradiant`, also `net-radiant`, `xonotic-netradiant`, `netradiant-classic`. 3D camera beside a 2D view, 8-unit grid. 3D camera: first-person, 110 degree field of view.

| Action | 2D view | 3D view |
| --- | --- | --- |
| Pan | Right drag | — |
| Zoom | Wheel, <kbd>Alt</kbd>+right drag | — |
| Select | Left click; again to pick the next object under the pointer; <kbd>Shift</kbd>+left click adds or removes one | Left click; <kbd>Shift</kbd>+left click adds or removes one; <kbd>Ctrl</kbd>+left click picks a face |
| Select by area | <kbd>Shift</kbd>+left drag | — |
| Draw a brush | Left drag over empty space, nothing selected (<kbd>Shift</kbd> square, <kbd>Ctrl</kbd> cube) | — |
| Move the selection | <kbd>Alt</kbd>+arrow keys nudge it; keypad <kbd>+</kbd> and <kbd>-</kbd> along Z | <kbd>Alt</kbd>+arrow keys nudge it in the last 2D view's axes, keypad <kbd>+</kbd> and <kbd>-</kbd> along Z; left drag it; with <kbd>Alt</kbd>, up and down |
| Resize the selection | Left drag its handles, or over empty space beside it | — |
| Steer the 3D camera | Middle click aims it at the point; <kbd>Ctrl</kbd>+middle click moves it there; arrow keys drive it; <kbd>A</kbd> and <kbd>D</kbd> strafe it while no command there can act on the key | — |
| Look around | — | Right click to start or stop, then move the mouse |
| Move forward and back | — | Wheel, toward the pointer |
| Fly while looking | — | <kbd>W</kbd> forward, <kbd>S</kbd> back, <kbd>A</kbd> left, <kbd>D</kbd> right; <kbd>Shift</kbd> faster, <kbd>Alt</kbd> slower |
| Keep the selection in view | — | Hold <kbd>Tab</kbd> while looking; the wheel moves nearer or farther |
| Drive | — | <kbd>Up</kbd> forward, <kbd>Down</kbd> back, <kbd>A</kbd> left, <kbd>D</kbd> right, <kbd>Left</kbd> turn left, <kbd>Right</kbd> turn right; while looking, the turn keys strafe |
| Material and surface clicks | — | Middle click: sample the material and copy the surface; <kbd>Shift</kbd>+middle click: paste the copied surface on one face |

| Command | Keys |
| --- | --- |
| Duplicate Selection | <kbd>Space</kbd> |
| Delete Selection | <kbd>Backspace</kbd>, <kbd>Z</kbd> |
| Select None | <kbd>Esc</kbd>, <kbd>C</kbd> |
| Invert Selection | <kbd>I</kbd> |
| Next 2D View (keeps the zoom and centres on the selection or the camera) | <kbd>Ctrl</kbd>+<kbd>Tab</kbd> |
| Top View / Front View / Side View | <kbd>Keypad 7</kbd> / <kbd>Keypad 1</kbd> / <kbd>Keypad 3</kbd> |
| 3D View | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>C</kbd> |
| Maximize or Restore Active View | <kbd>F12</kbd> |
| Frame Selection (the 2D views only, with a third to spare) | <kbd>&#96;</kbd>, <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Tab</kbd> |
| Zoom 100% | No default key, as in NetRadiant |
| Level Camera | <kbd>End</kbd> |
| Far Clip in Camera (cubic clip) | <kbd>Ctrl</kbd>+<kbd>\\</kbd> |
| Shorter Draw Distance / Longer Draw Distance | <kbd>Ctrl</kbd>+<kbd>[</kbd> / <kbd>Ctrl</kbd>+<kbd>]</kbd> |
| Camera Floor Up / Camera Floor Down | <kbd>Page Up</kbd> / <kbd>Page Down</kbd> |
| Carve | <kbd>Shift</kbd>+<kbd>U</kbd> |
| Snap Selection to Grid | <kbd>Ctrl</kbd>+<kbd>G</kbd> |
| Connect Entities | <kbd>Ctrl</kbd>+<kbd>K</kbd> |
| Redo Map Edit | <kbd>Ctrl</kbd>+<kbd>Y</kbd> |
| Show Grid | <kbd>0</kbd> |
| Select All of This Class | <kbd>Shift</kbd>+<kbd>A</kbd> |
| Zoom In / Zoom Out | <kbd>Delete</kbd> / <kbd>Insert</kbd> |
| Show Surfaces (shows the **Surface** tab, or hides it again; in mouse look <kbd>S</kbd> moves the camera back) | <kbd>S</kbd> |
| Map Info (the **Map** tab's **Statistics**, at its class table) | <kbd>M</kbd> |
| Run Last Build (**Build and Launch** has no key here) | <kbd>F5</kbd> |
| Grid 1 to 256 | <kbd>1</kbd> to <kbd>9</kbd> |

**Select All** and **3D Wireframe** have no key. The NetRadiant Custom keys for vertex, edge and face editing, the
patch commands, **Make Detail**, **Make Structural**, **Texture Lock**, **Centre Views on Selection** and the texture
rotate and scale steps are not given here, because they were checked against NetRadiant Custom only; the **Surfaces**
tab keeps its 15° **Rotation step** about each **Face centre**. As in NetRadiant, choosing or stepping the grid turns
**Snap** on. Outside mouse look, Tab keeps moving keyboard focus; held during mouse look, it keeps the selection in view, as NetRadiant's free focus does. Discrete camera steps, right-button selection painting and unique-target cloning are not reproduced. The upstream <kbd>Ctrl</kbd>+middle and <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+middle paste chords are unbound; choose one in **Customize Gestures…** if you want them.

</details>

<details>
<summary>GtkRadiant 1.6.0 Style</summary>

ID `gtkradiant-1-6`. 3D camera beside a 2D view, 8-unit grid. 3D camera: first-person, 90 degree field of view.

| Action | 2D view | 3D view |
| --- | --- | --- |
| Pan | Right drag | — |
| Zoom | Wheel, <kbd>Shift</kbd>+right drag | — |
| Select | <kbd>Shift</kbd>+left click selects or deselects; a plain click selects nothing; <kbd>Shift</kbd>+<kbd>Alt</kbd>+left click picks the next object under the pointer | <kbd>Shift</kbd>+left click selects or deselects; a plain click selects nothing; <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+left click picks a face |
| Select by area | <kbd>Alt</kbd>+left drag | — |
| Draw a brush | Left drag over empty space, nothing selected | — |
| Move the selection | <kbd>Alt</kbd>+arrow keys nudge it; keypad <kbd>+</kbd> and <kbd>-</kbd> along Z | <kbd>Alt</kbd>+arrow keys nudge it in the last 2D view's axes, keypad <kbd>+</kbd> and <kbd>-</kbd> along Z; left drag it; with <kbd>Alt</kbd>, up and down |
| Resize the selection | Left drag its handles, or over empty space beside it | — |
| Steer the 3D camera | Middle click aims it at the point; <kbd>Ctrl</kbd>+middle click moves it there; arrow keys drive it; <kbd>,</kbd>, <kbd>.</kbd>, <kbd>D</kbd> and <kbd>C</kbd> strafe, raise and lower it while no command there can act on the key | — |
| Look around | — | Right click to start or stop, then move the mouse |
| Move forward and back | — | Wheel |
| Fly while looking | — | <kbd>Up</kbd> forward, <kbd>Down</kbd> back, <kbd>,</kbd> left, <kbd>.</kbd> right, <kbd>D</kbd> up, <kbd>C</kbd> down, <kbd>Left</kbd> turn left, <kbd>Right</kbd> turn right; <kbd>Shift</kbd> faster, <kbd>Alt</kbd> slower |
| Drive | — | <kbd>Up</kbd> forward, <kbd>Down</kbd> back, <kbd>,</kbd> left, <kbd>.</kbd> right, <kbd>D</kbd> up, <kbd>C</kbd> down, <kbd>Left</kbd> turn left, <kbd>Right</kbd> turn right; while looking, the turn keys strafe |
| Material and surface clicks | — | Middle click: sample the material and copy the surface; <kbd>Shift</kbd>+middle click: paint the material on one surface; <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+middle click: paste the copied surface on one face; <kbd>Ctrl</kbd>+middle click: paste it on the whole brush |

| Command | Keys |
| --- | --- |
| Duplicate Selection | <kbd>Space</kbd> |
| Delete Selection | <kbd>Backspace</kbd> |
| Zoom In / Zoom Out | <kbd>Delete</kbd> / <kbd>Insert</kbd> |
| Select All of This Class | <kbd>Shift</kbd>+<kbd>A</kbd> |
| Invert Selection | <kbd>I</kbd> |
| Next 2D View | <kbd>Ctrl</kbd>+<kbd>Tab</kbd> |
| Frame Selection | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Tab</kbd> |
| Level Camera | <kbd>End</kbd> |
| Camera Floor Up / Camera Floor Down | <kbd>Page Up</kbd> / <kbd>Page Down</kbd> |
| Far Clip in Camera (cubic clip) | <kbd>Ctrl</kbd>+<kbd>\\</kbd> |
| Shorter Draw Distance / Longer Draw Distance | <kbd>Ctrl</kbd>+<kbd>[</kbd> / <kbd>Ctrl</kbd>+<kbd>]</kbd> |
| 3D View | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>C</kbd> |
| Carve | <kbd>Shift</kbd>+<kbd>U</kbd> |
| Snap Selection to Grid | <kbd>Ctrl</kbd>+<kbd>G</kbd> |
| Connect Entities | <kbd>Ctrl</kbd>+<kbd>K</kbd> |
| Load Leak Trail | <kbd>Shift</kbd>+<kbd>L</kbd> |
| Redo Map Edit | <kbd>Ctrl</kbd>+<kbd>Y</kbd> |
| Show Grid | <kbd>0</kbd> |
| Grid 1 to 256 | <kbd>1</kbd> to <kbd>9</kbd> |

**3D Wireframe** has no key. Not implemented yet: Drag Edges (<kbd>E</kbd>), Drag Vertices (<kbd>V</kbd>), Mouse Rotate (<kbd>R</kbd>) and Make Detail (<kbd>Ctrl</kbd>+<kbd>M</kbd>). The camera's <kbd>A</kbd> and <kbd>Z</kbd> pitch keys are not bound. Pasting a surface onto every selected object, and sampling brush depth or light colour, are not supported.

</details>

<details>
<summary>GtkRadiant 1.4 and 1.5 Styles</summary>

IDs `gtkradiant-1-4` and `gtkradiant-1-5`, also `gtk14` and `gtk15`. Both start with a
90-degree camera beside a plan and an 8-unit grid. They follow the 1.4.0-era ZeroRadiant
and GtkRadiant 1.5 sources; the original editor's complete toolset is not reproduced.

| Action | GtkRadiant 1.4 | GtkRadiant 1.5 |
| --- | --- | --- |
| Select | <kbd>Shift</kbd>+left click; <kbd>Shift</kbd>+<kbd>Alt</kbd> cycles stacked objects | Same |
| Select by area | <kbd>Alt</kbd>+left drag | <kbd>Shift</kbd>+left drag |
| Plan pan / zoom | Right drag / <kbd>Shift</kbd>+right drag or wheel | Same |
| Camera look | Right click starts/stops free look | Same |
| Camera steps outside free look | Arrows move/turn, comma/period strafe, <kbd>D</kbd>/<kbd>C</kbd> rise/sink, <kbd>A</kbd>/<kbd>Z</kbd> pitch up/down, from the 2D view too while no command there can act on the key | Same |
| Camera flight during free look | Arrows move/strafe; comma/period, <kbd>D</kbd>/<kbd>C</kbd> also move | Arrow-key translation |
| Sample a surface | Middle click | Middle click |
| Paint material only | <kbd>Shift</kbd>+middle click | Unassigned |
| Paste surface on a brush / face | <kbd>Ctrl</kbd>+middle / <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+middle | Face paste only: <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+middle |

Camera steps outside free look move 32 units or turn 22.5 degrees. Modified arrows remain
available to texture commands there. Both profiles clone with <kbd>Space</kbd>, delete with
<kbd>Backspace</kbd>, zoom the plan with <kbd>Delete</kbd>/<kbd>Insert</kbd>, merge brushes with
<kbd>Ctrl</kbd>+<kbd>U</kbd>, fit textures with <kbd>Shift</kbd>+<kbd>B</kbd>, frame selection with
<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Tab</kbd> and level the camera with <kbd>End</kbd>. <kbd>S</kbd> opens Surface Alignment,
<kbd>Shift</kbd>+<kbd>S</kbd> edits patches, <kbd>Shift</kbd>+<kbd>C</kbd> caps patches, and
<kbd>Shift</kbd>+<kbd>T</kbd> toggles texture lock. Shift+arrows shift texture U/V;
Shift+Page Up/Down rotate using the current Surfaces target and step settings. As in 1.6, Page Up and Page Down
step the camera between floors, and <kbd>Ctrl</kbd>+<kbd>\\</kbd>, <kbd>Ctrl</kbd>+<kbd>[</kbd> and <kbd>Ctrl</kbd>+<kbd>]</kbd>
turn the far clip on and off and shorten or lengthen its draw distance.

1.5 area selection adds members instead of toggling them, and surface paste uses the hit face.
Native replacement-area selection, component manipulators,
Z-checker and preference imports are not reproduced. The 1.4 preset keeps <kbd>Shift</kbd>+<kbd>L</kbd>
for Load Leak Trail; 1.5 leaves it unassigned. Doom 3 maps open the same way in either preset.

</details>

<details>
<summary>QeRadiant Style</summary>

ID `qeradiant`, also `qe-radiant`, `qer`, `qe` or `quake2-radiant`. The classic Quake II
profile uses the camera, plan, Shift selection, Space cloning and Backspace deletion described
under Q3Radiant below. Right drag steers the camera; <kbd>Ctrl</kbd>+right drag pans it.
Texture fitting uses <kbd>Shift</kbd>+<kbd>5</kbd> or <kbd>Ctrl</kbd>+<kbd>F</kbd> while a map view
has focus, using the Surfaces target and current steps.

Q3-specific patch, hide/show, select-similar and texture-lock keys are unassigned, and so is
<kbd>End</kbd> for **Level Camera**, which the QeRadiant manual does not confirm, and
<kbd>Ctrl</kbd>+<kbd>\\</kbd> for **Far Clip in Camera**, which the manual gives to Q3Radiant only. Page Up and
Page Down step the camera between floors, and <kbd>Ctrl</kbd>+<kbd>]</kbd> and <kbd>Ctrl</kbd>+<kbd>[</kbd> shorten
and lengthen the draw distance, as the manual lists them. Those
SlopStudio commands remain available in menus and command search. Whole-entity selection mode,
animated entity previews, Alt+right texture dragging and Z-checker are not reproduced.
Middle-button sampling and surface paste follow the shared studio clipboard rules; sampling
does not automatically repaint the selected objects.

</details>

<details>
<summary>Q3Radiant Style</summary>

ID `q3radiant`, also `q3-radiant`, `quake3-radiant`, `quake-iii-radiant`. 3D camera beside a 2D view, 8-unit grid. 3D camera: first-person, 90 degree field of view.

| Action | 2D view | 3D view |
| --- | --- | --- |
| Pan | Right drag | <kbd>Ctrl</kbd>+right drag |
| Zoom | Wheel | — |
| Select | <kbd>Shift</kbd>+left click selects or deselects; a plain click selects nothing; <kbd>Shift</kbd>+<kbd>Alt</kbd>+left click picks the next object under the pointer | <kbd>Shift</kbd>+left click selects or deselects; a plain click selects nothing; <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+left click picks a face |
| Select by area | <kbd>Alt</kbd>+left drag | — |
| Draw a brush | Left drag over empty space, nothing selected | — |
| Move the selection | <kbd>Alt</kbd>+arrow keys nudge it; keypad <kbd>+</kbd> and <kbd>-</kbd> along Z | <kbd>Alt</kbd>+arrow keys nudge it in the last 2D view's axes, keypad <kbd>+</kbd> and <kbd>-</kbd> along Z; left drag it; with <kbd>Alt</kbd>, up and down |
| Resize the selection | Left drag its handles, or over empty space beside it | — |
| Steer the 3D camera | Middle click aims it at the point; <kbd>Ctrl</kbd>+middle click moves it there; arrow keys drive it in fixed steps of 32 units or 22.5 degrees; <kbd>,</kbd>, <kbd>.</kbd>, <kbd>D</kbd>, <kbd>C</kbd>, <kbd>A</kbd> and <kbd>Z</kbd> strafe, raise, lower and pitch it while no command there can act on the key | — |
| Steer | — | Hold the right button: above or below the centre moves forward or back, left or right turns; the centre stops, and releasing or <kbd>Esc</kbd> ends it |
| Move forward and back | — | Wheel |
| Drive | — | <kbd>Up</kbd> forward, <kbd>Down</kbd> back, <kbd>,</kbd> left, <kbd>.</kbd> right, <kbd>D</kbd> up, <kbd>C</kbd> down, <kbd>Left</kbd> turn left, <kbd>Right</kbd> turn right, <kbd>A</kbd> look up, <kbd>Z</kbd> look down; each press steps 32 units or 22.5 degrees on the ground plane |
| Material and surface clicks | — | Middle click: sample the material and copy the surface; <kbd>Shift</kbd>+middle click: paint the material on one surface; <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+middle click: paste the copied surface on one face; <kbd>Ctrl</kbd>+middle click: paste it on the whole brush |

| Command | Keys |
| --- | --- |
| Duplicate Selection | <kbd>Space</kbd> |
| Delete Selection | <kbd>Backspace</kbd> |
| Zoom In / Zoom Out | <kbd>Delete</kbd> / <kbd>Insert</kbd> |
| Select All of This Class | <kbd>Shift</kbd>+<kbd>A</kbd> |
| Next 2D View | <kbd>Ctrl</kbd>+<kbd>Tab</kbd> |
| Level Camera | <kbd>End</kbd> |
| Camera Floor Up / Camera Floor Down | <kbd>Page Up</kbd> / <kbd>Page Down</kbd> |
| Far Clip in Camera (cubic clip) | <kbd>Ctrl</kbd>+<kbd>\\</kbd> |
| Shorter Draw Distance / Longer Draw Distance | <kbd>Ctrl</kbd>+<kbd>]</kbd> / <kbd>Ctrl</kbd>+<kbd>[</kbd> |
| 3D View | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>C</kbd> |
| Carve | <kbd>Shift</kbd>+<kbd>U</kbd> |
| Snap Selection to Grid | <kbd>Ctrl</kbd>+<kbd>G</kbd> |
| Connect Entities | <kbd>Ctrl</kbd>+<kbd>K</kbd> |
| Redo Map Edit | <kbd>Ctrl</kbd>+<kbd>Y</kbd> |
| Show Grid | <kbd>0</kbd> |
| Select None | <kbd>Esc</kbd> |
| Merge Brushes | <kbd>Ctrl</kbd>+<kbd>U</kbd> |
| Surface Alignment | <kbd>S</kbd> |
| Edit Patch Control Points | <kbd>Shift</kbd>+<kbd>S</kbd> |
| Cap Patch | <kbd>Shift</kbd>+<kbd>C</kbd> |
| Texture Lock | <kbd>Shift</kbd>+<kbd>T</kbd> |
| Shift Texture U − / Shift Texture U + | <kbd>Shift</kbd>+<kbd>Left</kbd> / <kbd>Shift</kbd>+<kbd>Right</kbd> |
| Shift Texture V − / Shift Texture V + | <kbd>Shift</kbd>+<kbd>Down</kbd> / <kbd>Shift</kbd>+<kbd>Up</kbd> |
| Rotate Texture − / Rotate Texture + | <kbd>Shift</kbd>+<kbd>Page Up</kbd> / <kbd>Shift</kbd>+<kbd>Page Down</kbd> |
| Fit Texture 1 × 1 | <kbd>Shift</kbd>+<kbd>5</kbd> |
| Grid 1 to 256 | <kbd>1</kbd> to <kbd>9</kbd> |

**Invert Selection**, **Frame Selection**, **Load Leak Trail**, **3D Wireframe** and **Select All** have no key. Texture shifts use the step values on the **Surfaces** tab, not Q3Radiant's camera-relative shifts, and <kbd>Ctrl</kbd>+arrow scaling is unbound. As in Q3Radiant, <kbd>Ctrl</kbd>+<kbd>[</kbd> lengthens the draw distance and <kbd>Ctrl</kbd>+<kbd>]</kbd> shortens it, the other way round from GtkRadiant. Native preferences, the Z-checker, terrain, and bend and rotation modes are not reproduced.

</details>

<details>
<summary>DarkRadiant Style</summary>

ID `darkradiant`, also `dark-radiant`. 3D camera beside a 2D view, 8-unit grid. 3D camera: first-person, 90 degree field of view.

| Action | 2D view | 3D view |
| --- | --- | --- |
| Pan | Right drag | — |
| Zoom | Wheel, <kbd>Shift</kbd>+right drag | — |
| Select | <kbd>Shift</kbd>+left click selects or deselects; a plain click selects nothing; <kbd>Shift</kbd>+<kbd>Alt</kbd>+left click picks the next object under the pointer | <kbd>Shift</kbd>+left click selects or deselects; a plain click selects nothing; <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+left click picks a face |
| Select by area | <kbd>Alt</kbd>+left drag | — |
| Draw a brush | Left drag over empty space, nothing selected | — |
| Move the selection | <kbd>Alt</kbd>+arrow keys nudge it; keypad <kbd>+</kbd> and <kbd>-</kbd> along Z | <kbd>Alt</kbd>+arrow keys nudge it in the last 2D view's axes, keypad <kbd>+</kbd> and <kbd>-</kbd> along Z; left drag it; with <kbd>Alt</kbd>, up and down |
| Resize the selection | Left drag its handles, or over empty space beside it | — |
| Steer the 3D camera | Middle click aims it at the point; <kbd>Ctrl</kbd>+middle click moves it there; arrow keys drive it; <kbd>,</kbd>, <kbd>.</kbd>, <kbd>D</kbd> and <kbd>C</kbd> strafe, raise and lower it while no command there can act on the key | — |
| Look around | — | Right click to start or stop, then move the mouse |
| Move forward and back | — | Wheel |
| Fly while looking | — | <kbd>W</kbd> forward, <kbd>S</kbd> back, <kbd>A</kbd> left, <kbd>D</kbd> right; <kbd>Shift</kbd> faster, <kbd>Alt</kbd> slower |
| Drive | — | <kbd>Up</kbd> forward, <kbd>Down</kbd> back, <kbd>,</kbd> left, <kbd>.</kbd> right, <kbd>D</kbd> up, <kbd>C</kbd> down, <kbd>Left</kbd> turn left, <kbd>Right</kbd> turn right; while looking, the turn keys strafe |

| Command | Keys |
| --- | --- |
| Duplicate Selection | <kbd>Space</kbd> |
| Delete Selection | <kbd>Backspace</kbd> |
| Zoom In / Zoom Out | <kbd>Delete</kbd> / <kbd>Insert</kbd> |
| Select All of This Class | <kbd>Shift</kbd>+<kbd>A</kbd> |
| Invert Selection | <kbd>I</kbd> |
| Next 2D View | <kbd>Ctrl</kbd>+<kbd>Tab</kbd> |
| Frame Selection | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Tab</kbd> |
| 3D View | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>C</kbd> |
| Carve | <kbd>Shift</kbd>+<kbd>U</kbd> |
| Snap Selection to Grid | <kbd>Ctrl</kbd>+<kbd>G</kbd> |
| Connect Entities | <kbd>Ctrl</kbd>+<kbd>K</kbd> |
| Load Leak Trail | <kbd>Shift</kbd>+<kbd>L</kbd> |
| Redo Map Edit | <kbd>Ctrl</kbd>+<kbd>Y</kbd> |
| Show Grid | <kbd>0</kbd> |
| Open Map | <kbd>Ctrl</kbd>+<kbd>O</kbd> |
| Save Map As | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>S</kbd> |
| Grid 1 to 256 | <kbd>1</kbd> to <kbd>9</kbd> |

**3D Wireframe** has no key. Doom 3 and Quake 4 maps open in every profile; choosing it does not add a Dark Mod game connection.

</details>

<details>
<summary>QuArK Style</summary>

ID `quark`, also `quake-army-knife`. Four views: camera, top, front and side, 16-unit grid. 3D camera: first-person, 90 degree field of view.

| Action | 2D view | 3D view |
| --- | --- | --- |
| Pan | Right drag | Middle drag |
| Zoom | Wheel, middle drag | — |
| Select | Left click; <kbd>Ctrl</kbd>+left click adds or removes one; <kbd>Shift</kbd>+left click adds one | Left click; <kbd>Ctrl</kbd>+left click adds or removes one; <kbd>Shift</kbd>+left click picks a face |
| Select by area | Left drag over empty space | — |
| Move the selection | Arrow keys nudge it | Left drag it; with <kbd>Alt</kbd>, up and down |
| Resize the selection | Left drag its handles | — |
| Look around | — | Right drag |
| Move forward and back | — | Wheel |
| Drive | — | <kbd>Up</kbd> forward, <kbd>Down</kbd> back, <kbd>End</kbd> left, <kbd>Page Down</kbd> right, <kbd>D</kbd> up, <kbd>C</kbd> down, <kbd>Left</kbd> turn left, <kbd>Right</kbd> turn right; while looking, the turn keys strafe |

| Command | Keys |
| --- | --- |
| Open Map | <kbd>Ctrl</kbd>+<kbd>O</kbd> |
| Save Map As | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>S</kbd> |
| Select None | <kbd>Esc</kbd> |

**3D Wireframe** and **Draw Sector** have no key. Not implemented yet: Object Properties (<kbd>Alt</kbd>+<kbd>Enter</kbd>), Focus Object Tree (<kbd>F6</kbd>) and Rename Object (<kbd>F2</kbd>). Four synchronised views replace QuArK's window layout. Its extra selection keys, tree hotkeys, multi-button gestures and project files are not reproduced.

</details>

<details>
<summary>Hammer / Worldcraft Style</summary>

ID `hammer`, also `worldcraft`, `valve-hammer`, `hammer++`, `hammer-plus-plus`. Four views: camera, top, front and side, 16-unit grid. 3D camera: first-person, 90 degree field of view.

| Action | 2D view | 3D view |
| --- | --- | --- |
| Pan | Middle drag | Right drag |
| Zoom | Wheel | — |
| Select | Left click; <kbd>Ctrl</kbd>+left click adds or removes one; <kbd>Shift</kbd>+left click adds one | Left click; <kbd>Ctrl</kbd>+left click adds or removes one; <kbd>Shift</kbd>+left click picks a face |
| Select by area | Left drag over empty space | — |
| Move the selection | Arrow keys nudge it | Left drag it; with <kbd>Alt</kbd>, up and down |
| Resize the selection | Left drag its handles | — |
| Look around | — | Middle drag; <kbd>Z</kbd> turns mouse look on or off |
| Move forward and back | — | Wheel |
| Fly while looking | — | <kbd>W</kbd> forward, <kbd>S</kbd> back, <kbd>A</kbd> left, <kbd>D</kbd> right; <kbd>Shift</kbd> faster, <kbd>Alt</kbd> slower |

| Command | Keys |
| --- | --- |
| Open Map | <kbd>Ctrl</kbd>+<kbd>O</kbd> |
| Save Map As | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>S</kbd> |
| Select None | <kbd>Shift</kbd>+<kbd>Q</kbd> |
| Clip Tool | <kbd>Shift</kbd>+<kbd>X</kbd> |
| Carve | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>C</kbd> |
| Hollow | <kbd>Ctrl</kbd>+<kbd>H</kbd> |
| Snap Selection to Grid | <kbd>Ctrl</kbd>+<kbd>B</kbd> |
| Flip Vertical | <kbd>Ctrl</kbd>+<kbd>I</kbd> |
| Flip Horizontal | <kbd>Ctrl</kbd>+<kbd>L</kbd> |
| Texture Lock | <kbd>Shift</kbd>+<kbd>L</kbd> |
| Frame Selection | <kbd>Ctrl</kbd>+<kbd>E</kbd> |
| Show Grid | <kbd>Shift</kbd>+<kbd>R</kbd> |
| Snap to Grid | <kbd>Shift</kbd>+<kbd>W</kbd> |
| Next 2D View | <kbd>Tab</kbd> |
| Maximize or Restore Active View | <kbd>Shift</kbd>+<kbd>Z</kbd> |
| Build and Launch | <kbd>F9</kbd> |
| Equalize View Sizes | <kbd>Ctrl</kbd>+<kbd>A</kbd> |

**Duplicate Selection**, **Select All**, **3D Wireframe** and **Draw Sector** have no key. Use **Edit** > **Duplicate Selection** and **Edit** > **Select All** instead. Space-drag, duplicate-on-drag, displacements, Source 2 modes and VMF or RMF files are not supported.

</details>

<details>
<summary>J.A.C.K. Style</summary>

ID `jack`, also `j.a.c.k.`, `jackhammer`. Four views: camera, top, front and side, 16-unit grid. 3D camera: first-person, 90 degree field of view.

Mouse gestures and camera keys are the same as **Hammer / Worldcraft Style**.

| Command | Keys |
| --- | --- |
| Open Map | <kbd>Ctrl</kbd>+<kbd>O</kbd> |
| Save Map As | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>S</kbd> |
| Select None | <kbd>Ctrl</kbd>+<kbd>Q</kbd>, <kbd>Shift</kbd>+<kbd>Q</kbd> |
| Clip Tool | <kbd>Shift</kbd>+<kbd>X</kbd> |
| Carve | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>C</kbd> |
| Hollow | <kbd>Ctrl</kbd>+<kbd>U</kbd>, <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>H</kbd> |
| Snap Selection to Grid | <kbd>Ctrl</kbd>+<kbd>B</kbd> |
| Flip Vertical | <kbd>Ctrl</kbd>+<kbd>I</kbd> |
| Flip Horizontal | <kbd>Ctrl</kbd>+<kbd>L</kbd> |
| Texture Lock | <kbd>Shift</kbd>+<kbd>L</kbd> |
| Frame Selection | <kbd>Ctrl</kbd>+<kbd>E</kbd> |
| Show Grid | <kbd>Shift</kbd>+<kbd>R</kbd> |
| Snap to Grid | <kbd>Shift</kbd>+<kbd>W</kbd> |
| Next 2D View | <kbd>Tab</kbd> |
| Maximize or Restore Active View | <kbd>Shift</kbd>+<kbd>Z</kbd> |
| Build and Launch | <kbd>F9</kbd> |
| Isolate Selection | <kbd>Ctrl</kbd>+<kbd>H</kbd> |
| Invert Selection | <kbd>Shift</kbd>+<kbd>I</kbd> |
| Show All Hidden | <kbd>U</kbd> |
| Rotate 90 Degrees Left / Rotate 90 Degrees Right | <kbd>Ctrl</kbd>+<kbd>R</kbd> / <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>R</kbd> |

**Duplicate Selection**, **3D Wireframe** and **Draw Sector** have no key. JMF files, detail and structural modes, texture-tool function keys and texture application gestures are not reproduced.

</details>

<details>
<summary>Sledge Style</summary>

ID `sledge`, also `sledge-editor`, `sledge2`, `sledge-2`. Four views: camera, top, front and side, 16-unit grid. 3D camera: first-person, 60 degree field of view.

| Action | 2D view | 3D view |
| --- | --- | --- |
| Pan | Middle drag; hold <kbd>Space</kbd> and move the pointer; <kbd>Shift</kbd>+arrow keys pan a quarter of the view | — |
| Zoom | Wheel | — |
| Select | Left click; <kbd>Ctrl</kbd>+left click adds or removes one; <kbd>Shift</kbd>+left click adds one | Left click; <kbd>Ctrl</kbd>+left click adds or removes one; <kbd>Shift</kbd>+left click picks a face |
| Select by area | Left drag over empty space | — |
| Move the selection | Arrow keys nudge it | Left drag it; with <kbd>Alt</kbd>, up and down |
| Resize the selection | Left drag its handles | — |
| Look around | — | <kbd>Z</kbd> turns mouse look on or off; hold <kbd>Space</kbd> to look until you let go; while looking, the right button pans and both buttons move along the view |
| Move forward and back | — | Wheel |
| Fly | — | <kbd>W</kbd> forward, <kbd>S</kbd> back, <kbd>A</kbd> left, <kbd>D</kbd> right, <kbd>Q</kbd> up, <kbd>E</kbd> down; <kbd>Shift</kbd> faster, <kbd>Ctrl</kbd> slower (the speed keys work only while looking) |
| Drive | — | <kbd>Left</kbd> turn left, <kbd>Right</kbd> turn right, <kbd>Up</kbd> look up, <kbd>Down</kbd> look down; <kbd>Shift</kbd>+turn keys strafe and <kbd>Shift</kbd>+look keys move up or down |

| Command | Keys |
| --- | --- |
| Open Map | <kbd>Ctrl</kbd>+<kbd>O</kbd> |
| Save Map As | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>S</kbd> |
| Select None | <kbd>Shift</kbd>+<kbd>Q</kbd> |
| Clip Tool | <kbd>Shift</kbd>+<kbd>X</kbd> |
| Carve | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>C</kbd> |
| Hollow | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>H</kbd> |
| Isolate Selection | <kbd>Ctrl</kbd>+<kbd>H</kbd> |
| Show All Hidden | <kbd>U</kbd> |
| Texture Lock | <kbd>Shift</kbd>+<kbd>L</kbd> |
| Show Grid | <kbd>Shift</kbd>+<kbd>R</kbd> |
| Snap to Grid | <kbd>Shift</kbd>+<kbd>W</kbd> |
| Maximize or Restore Active View | <kbd>Shift</kbd>+<kbd>Z</kbd> |
| Build and Launch | <kbd>F9</kbd> |

**Duplicate Selection**, **3D Wireframe** and **Draw Sector** have no key. Navigation speeds, zoom presets, linked wheel zoom, duplicate-on-drag, grouping and tool modes differ from Sledge, and its preferences and RMF or VMF files are not imported.

</details>

<details>
<summary>Doom Builder 2 / X Style</summary>

ID `doom-builder`, also `doom-builder-2`, `doombuilder`, `doombuilder2`, `doom-builder-x`, `db2`, `dbx`. One view, 2D first, 32-unit grid. 3D camera: first-person, 90 degree field of view.

| Action | 2D view | 3D view |
| --- | --- | --- |
| Pan | Middle drag | Middle drag |
| Zoom | Wheel | — |
| Select | Left click; <kbd>Ctrl</kbd>+left click adds or removes one; <kbd>Shift</kbd>+left click adds one | Left click; <kbd>Ctrl</kbd>+left click adds or removes one; <kbd>Shift</kbd>+left click picks a face |
| Select by area | Left drag over empty space | — |
| Move the selection | Arrow keys nudge it | Left drag it; with <kbd>Alt</kbd>, up and down |
| Resize the selection | Left drag its handles | — |
| Look around | — | Right drag |
| Move forward and back | — | Wheel |
| Fly | — | <kbd>E</kbd> forward, <kbd>D</kbd> back, <kbd>S</kbd> left, <kbd>F</kbd> right; <kbd>Shift</kbd> faster, <kbd>Alt</kbd> slower |

| Command | Keys |
| --- | --- |
| Open Map | <kbd>Ctrl</kbd>+<kbd>O</kbd> |
| Save Map As | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>S</kbd> |
| Select None | <kbd>C</kbd> |
| Draw Sector | <kbd>Ctrl</kbd>+<kbd>D</kbd> |
| 3D View | <kbd>W</kbd> |
| Build and Launch | <kbd>F9</kbd> |

**Duplicate Selection**, **3D Wireframe** and **Clip Tool** have no key. Crosshair editing, right-drag movement, gravity, the V, L, S and T modes and wheel height editing are not reproduced; painting and sampling are separate tools.

</details>

<details>
<summary>Ultimate Doom Builder Style</summary>

ID `ultimate-doom-builder`, also `udb`, `gzdoom-builder`, `gzdb`, `gzdoom-builder-bugfix`. One view, 2D first, 32-unit grid. 3D camera: first-person, 90 degree field of view.

Mouse gestures and camera keys are the same as **Doom Builder 2 / X Style**.

| Command | Keys |
| --- | --- |
| Open Map | <kbd>Ctrl</kbd>+<kbd>O</kbd> |
| Save Map As | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>S</kbd> |
| Select None | <kbd>C</kbd> |
| Draw Sector | <kbd>Ctrl</kbd>+<kbd>D</kbd> |
| 3D View | <kbd>Q</kbd> |
| Build and Launch | <kbd>F9</kbd> |

**Duplicate Selection**, **3D Wireframe** and **Clip Tool** have no key. Slopes, 3D floors, gravity and source-port visual effects are not shown.

</details>

<details>
<summary>SLADE Style</summary>

ID `slade`, also `slade3`, `slade-3`. One view, 2D first, 32-unit grid. 3D camera: first-person, 90 degree field of view.

| Action | 2D view | 3D view |
| --- | --- | --- |
| Pan | Right drag | Middle drag |
| Zoom | Wheel | — |
| Select | Left click; <kbd>Ctrl</kbd>+left click adds or removes one; <kbd>Shift</kbd>+left click adds one | Left click; <kbd>Ctrl</kbd>+left click adds or removes one; <kbd>Shift</kbd>+left click picks a face |
| Select by area | Left drag over empty space | — |
| Move the selection | Arrow keys nudge it | Left drag it; with <kbd>Alt</kbd>, up and down |
| Resize the selection | Left drag its handles | — |
| Look around | — | Right drag |
| Move forward and back | — | Wheel |
| Fly | — | <kbd>W</kbd> forward, <kbd>S</kbd> back, <kbd>A</kbd> left, <kbd>D</kbd> right, <kbd>Up</kbd> up, <kbd>Down</kbd> down; <kbd>Shift</kbd> faster, <kbd>Alt</kbd> slower |
| Drive | — | <kbd>Left</kbd> turn left, <kbd>Right</kbd> turn right; while looking, the turn keys strafe |

| Command | Keys |
| --- | --- |
| Open Map | <kbd>Ctrl</kbd>+<kbd>O</kbd> |
| Save Map As | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>S</kbd> |
| Select None | <kbd>C</kbd> |
| 3D View | <kbd>Q</kbd> |
| Snap to Grid | <kbd>Shift</kbd>+<kbd>G</kbd> |
| Zoom In / Zoom Out | <kbd>=</kbd> / <kbd>-</kbd> |

**3D Wireframe**, **Draw Sector** and **Clip Tool** have no key. Painting and sampling are separate tools. The V, L, S and T modes, visual-mode texture gestures and wheel height changes are not reproduced.

</details>

<details>
<summary>Eureka Style</summary>

ID `eureka`, also `eureka-doom`. One view, 2D first, 16-unit grid. 3D camera: first-person, 90 degree field of view.

| Action | 2D view | 3D view |
| --- | --- | --- |
| Pan | Middle drag | Middle drag |
| Zoom | Wheel | — |
| Select | Left click; <kbd>Ctrl</kbd>+left click adds or removes one; <kbd>Shift</kbd>+left click adds one | Left click; <kbd>Ctrl</kbd>+left click adds or removes one; <kbd>Shift</kbd>+left click picks a face |
| Select by area | Left drag over empty space | — |
| Move the selection | Arrow keys nudge it | Left drag it; with <kbd>Alt</kbd>, up and down |
| Resize the selection | Left drag its handles | — |
| Look around | — | Right drag |
| Move forward and back | — | Wheel |
| Fly | — | <kbd>W</kbd> forward, <kbd>S</kbd> back, <kbd>A</kbd> left, <kbd>D</kbd> right, <kbd>Page Up</kbd> up, <kbd>Page Down</kbd> down; <kbd>Alt</kbd> faster, <kbd>Shift</kbd> slower |
| Drive | — | <kbd>Up</kbd> forward, <kbd>Down</kbd> back, <kbd>Left</kbd> turn left, <kbd>Right</kbd> turn right; while looking, the turn keys strafe |

| Command | Keys |
| --- | --- |
| Open Map | <kbd>Ctrl</kbd>+<kbd>O</kbd> |
| Save Map As | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>S</kbd> |
| Duplicate Selection | <kbd>O</kbd> |
| 3D View | <kbd>Tab</kbd> |
| Zoom In / Zoom Out | <kbd>=</kbd> / <kbd>-</kbd> |
| Grid 2 to 1024 | <kbd>1</kbd> to <kbd>9</kbd>, then <kbd>0</kbd> |

**3D Wireframe** and **Draw Sector** have no key. As in Eureka, <kbd>9</kbd> chooses **Grid 512** and <kbd>0</kbd> **Grid 1024**. Letter-held scrolling, right-button line drawing and the V, L, S and T modes are not implemented.

</details>

<details>
<summary>Unreal Editor Style</summary>

ID `unreal`, also `unreal-editor`, `ue4`, `ue5`. One view, 3D first, 16-unit grid. 3D camera: first-person, 90 degree field of view.

| Action | 2D view | 3D view |
| --- | --- | --- |
| Pan | Middle drag, right drag | Middle drag |
| Zoom | Wheel | — |
| Select | Left click; <kbd>Ctrl</kbd>+left click adds or removes one; <kbd>Shift</kbd>+left click adds one | Left click; <kbd>Ctrl</kbd>+left click adds or removes one; <kbd>Shift</kbd>+left click picks a face |
| Select by area | Left drag over empty space | — |
| Move the selection | Arrow keys nudge it | — |
| Resize the selection | Left drag its handles | — |
| Look around | — | Right drag |
| Orbit | — | <kbd>Alt</kbd>+left drag |
| Move forward and back | — | Wheel |
| Fly while looking | — | <kbd>W</kbd> forward, <kbd>S</kbd> back, <kbd>A</kbd> left, <kbd>D</kbd> right, <kbd>E</kbd> up, <kbd>Q</kbd> down; <kbd>Shift</kbd> faster, <kbd>Alt</kbd> slower |

| Command | Keys |
| --- | --- |
| Open Map | <kbd>Ctrl</kbd>+<kbd>O</kbd> |
| Save Map As | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>S</kbd> |
| Duplicate Selection | <kbd>Ctrl</kbd>+<kbd>W</kbd> |
| Frame Selection | <kbd>F</kbd> |
| Show All Hidden | <kbd>Ctrl</kbd>+<kbd>H</kbd> |

**3D Wireframe** and **Draw Sector** have no key. Moving and resizing use SlopStudio's handles and numeric tools. Gizmo modes, left-button camera driving, wheel flight-speed changes and Unreal assets are not reproduced.

</details>

<details>
<summary>Unity Scene View Style</summary>

ID `unity`, also `unity-editor`, `unity-scene-view`. One view, 3D first, 16-unit grid. 3D camera: first-person, 90 degree field of view.

Mouse gestures and camera keys are the same as **Unreal Editor Style**.

| Command | Keys |
| --- | --- |
| Open Map | <kbd>Ctrl</kbd>+<kbd>O</kbd> |
| Save Map As | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>S</kbd> |
| Frame Selection | <kbd>F</kbd> |

**3D Wireframe** and **Draw Sector** have no key. <kbd>Alt</kbd>+right zoom, tool modes, play mode and Unity assets are not reproduced.

</details>

<details>
<summary>Godot 3D Style</summary>

ID `godot`, also `godot-3d`, `godot-editor`. One view, 3D first, 16-unit grid. 3D camera: first-person, 90 degree field of view.

| Action | 2D view | 3D view |
| --- | --- | --- |
| Pan | Middle drag, right drag | <kbd>Shift</kbd>+middle drag |
| Zoom | Wheel | — |
| Select | Left click; <kbd>Shift</kbd>+left click adds or removes one | Left click; <kbd>Shift</kbd>+left click adds or removes one; <kbd>Ctrl</kbd>+left click picks a face |
| Select by area | Left drag over empty space | — |
| Move the selection | Arrow keys nudge it | — |
| Resize the selection | Left drag its handles | — |
| Look around | — | Right drag; <kbd>Shift</kbd>+<kbd>F</kbd> turns mouse look on or off |
| Orbit | — | Middle drag |
| Move forward and back | — | Wheel |
| Fly while looking | — | <kbd>W</kbd> forward, <kbd>S</kbd> back, <kbd>A</kbd> left, <kbd>D</kbd> right, <kbd>E</kbd> up, <kbd>Q</kbd> down; <kbd>Shift</kbd> faster, <kbd>Alt</kbd> slower |

| Command | Keys |
| --- | --- |
| Open Map | <kbd>Ctrl</kbd>+<kbd>O</kbd> |
| Save Map As | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>S</kbd> |
| Frame Selection | <kbd>F</kbd> |
| Top View / Front View / Side View | <kbd>Keypad 7</kbd> / <kbd>Keypad 1</kbd> / <kbd>Keypad 3</kbd> |
| Snap to Grid | <kbd>Y</kbd> |

**3D Wireframe** and **Draw Sector** have no key. Godot nodes, gizmos, keypad perspective switching and wheel flight-speed changes are not reproduced.

</details>

<details>
<summary>Blender Style</summary>

ID `blender`, also `blender-3d`. One view, 3D first, 16-unit grid. 3D camera: first-person, 90 degree field of view.

Mouse gestures and camera keys are the same as **Godot 3D Style**, except that <kbd>Shift</kbd>+<kbd>&#96;</kbd> turns mouse look on or off.

| Command | Keys |
| --- | --- |
| Open Map | <kbd>Ctrl</kbd>+<kbd>O</kbd> |
| Save Map As | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>S</kbd> |
| Duplicate Selection | <kbd>Shift</kbd>+<kbd>D</kbd> |
| Select All | <kbd>A</kbd> |
| Select None | <kbd>Alt</kbd>+<kbd>A</kbd> |
| Frame Selection | <kbd>Keypad .</kbd> |
| Top View / Front View / Side View | <kbd>Keypad 7</kbd> / <kbd>Keypad 1</kbd> / <kbd>Keypad 3</kbd> |
| Snap to Grid | <kbd>Shift</kbd>+<kbd>Tab</kbd> |
| Show All Hidden | <kbd>Alt</kbd>+<kbd>H</kbd> |

**3D Wireframe** and **Draw Sector** have no key. Mesh modes, <kbd>G</kbd>/<kbd>R</kbd>/<kbd>S</kbd> modal transforms, walk gravity and .blend files are not reproduced.

</details>

### DoomEdit and BSP controls

**DoomEdit Style** (`doomedit`, also `doom-edit`, `doom3-radiant` or `d3radiant`)
uses classic Radiant plan editing with right-drag camera steering, Ctrl+right
panning and Ctrl+Shift+right mouse look. Shift+M merges brushes, Ctrl+Shift+H
isolates the selection, 0 toggles the grid, and Home or Ctrl+Tab changes the plan
projection. End levels the camera, Page Up and Page Down step it between floors, and Ctrl+\\ turns the far clip
on and off, with Ctrl+[ lengthening and Ctrl+] shortening it as DoomEdit does. S opens Surface Alignment and Shift+S
opens patch editing. Doom 3
formats, rendering, light/material tools and native texture
gestures are not added by this profile.

**BSP Quake Editor Style** (`bsp`, also `bsp-editor`, `bsp-quake-editor` or `bsp97`) uses
middle-drag mouse look, Shift+middle panning and right-click material sampling.
WASD moves, R/F rises or sinks, and Q/E turns. Ctrl+Space duplicates, Ctrl+X or
keypad minus deletes, backtick selects all, Z opens Surface Alignment and Alt+S
snaps to the grid. Shift selects in plans; a bare drag draws or resizes. The
adapted SlopStudio workspace starts with four views and a 16-unit grid. Native
selection cycling, texture drags, region tools and configuration import are not
reproduced.

Both appear in **Browse Editor Profiles…**, whose preview lists the complete
implemented defaults. Hammer++ names remain aliases for classic Hammer controls;
Hammer++ extensions and Hammer 2 do not have separate implemented presets.

### Learn more

- [Level editing](manual/levels.md)
- [Editor profile design notes and coverage](EDITOR_PROFILES.md)
- [Editor workflow credits and reference revisions](CREDITS.md#editor-workflow-inspirations)

#### Select siblings in the TB profile

**Ctrl+B** runs **Select Siblings** in Levels. **Run Compiler Profile** uses
**Ctrl+Alt+B** in this profile. Other profiles retain their compiler keys and
expose sibling selection through the menus, tool shelf and command search.
Both sibling and source-line selection follow the profile's object-selection
history policy; [the selection manual](manual/levels.md#select-by-hierarchy-or-source-line)
describes group boundaries and source positions.

#### Clipboard placement keys

Ctrl+V places at the cursor in the TB profile and at saved coordinates in other
profiles. TB's Ctrl+Alt+V selects **Paste at Original Position**. NRC's Shift+V
selects **Paste to Camera**, using the snapped translation from assembly centre
to camera, and Ctrl+Shift+V moves the existing selection there with the same
rule (**Move to Camera**). The explicit commands remain available in every
profile, and user shortcut overrides take precedence. See
[Clipboard placement](LEVEL_PASTE.md).


TB **Ctrl+C** copies picked face attributes when faces are picked, otherwise
objects; **Ctrl+X** is disabled for face picks. NRC and other profiles keep object
copy. All profiles can use **Copy Surface**, then normal paste for face text.
Paste applies attributes to the current face/brush selection without moving it.
The profile control reference lists this copy policy alongside paste placement.


**Select by Region** also follows your profile. TB removes the selected brushes
after testing their convex volumes; NRC Inside removes selected objects, while
Touching keeps them. The default profile retains geometry. The controls reference
and command tooltips describe this distinction. See
[Select by brush volume](manual/levels.md#select-by-brush-volume) for undo and shortcuts.

**Temporary visibility** follows the profile too. TB records Hide, Show All,
Isolate and object-list reveal as non-content undo steps. NRC and default
controls keep hiding outside history. Show All leaves saved scene visibility
and filters in effect; the context menu shows the current profile's bindings.
See [Temporary visibility](manual/levels.md#temporary-visibility).

NRC **Ctrl+Shift+E** invokes **Select Connected Entities**, adding direct incoming
and outgoing neighbours. Other profiles expose the command in menus and Tools;
TB retains **Select Complete Tall** on that key. The command follows each
profile's selection-history policy. See
[Select connected entities](manual/levels.md#select-connected-entities).

NRC **Shift+A** runs **Select All of Type**, using all selected entity owners or
the current material. Face mode selects matching brush faces; vertex and edge
modes leave picks unchanged. **Select All of This Class** remains separate,
and other profiles retain their existing class-selection keys. See
[Select all of a type](manual/levels.md#select-all-of-a-type).

## Packages

The Packages page opens game archives and folders so you can browse, preview, extract, check and
compare their contents, and build new packages from them. Every edit is staged first: the package you
opened stays unchanged until you save, and saving writes a new file unless you choose to replace one.

> [!NOTE]
> **Status: Available.** Browsing, previews, extraction, validation, comparison, staged edits and
> Save As work for PAK, WAD, ZIP and PK3 archives and for folders, with automated tests but little
> real-world use.
> Encrypted ZIP entries and compressed WAD2/WAD3 lumps are listed but not read, and very large
> packages have not been tested at scale.

### Supported formats

| Format | Open | Save | Notes |
| --- | --- | --- | --- |
| Folder | Yes | No | Save the staged result as an archive instead. |
| Quake PAK (`.pak`) | Yes | Yes | Always stored uncompressed. |
| Doom IWAD and PWAD (`.wad`) | Yes | Yes | Keeps the lump order, including repeated map names. Lump names are at most 8 characters. |
| Quake WAD2, Half-Life WAD3 (`.wad`, `.wad2`, `.wad3`) | Yes | Yes | Compressed lumps are listed but not read; saved lumps are uncompressed. |
| ZIP and PK3 (`.zip`, `.pk3`, also `.pk4`, `.pkz`) | Yes | Yes | Stored and DEFLATE entries. Encrypted entries and other compression methods are listed but not read; multi-disk archives are refused. |
| Package draft (`.sloppackage`) | Yes | Yes | Your staged edits and their history, described below. |

### Open a package or folder

- Choose **Open Package** on the Packages header, or **File** > **Open Package…**
  (<kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>O</kbd>), and pick an archive.
- Choose **Open Folder**, or **File** > **Open Folder Package…**
  (<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>O</kbd>), to treat a folder on disk as a package.
- Drop an archive onto the window, or reopen one from **File** > **Open Recent**.

On macOS, press <kbd>Cmd</kbd> wherever this page says <kbd>Ctrl</kbd>. Opening runs in the
background with progress and **Cancel**, and the Activity Center records the result. A package with
more than 250,000 entries, including folders, is refused rather than half loaded. **File** >
**Close Package** (<kbd>Ctrl</kbd>+<kbd>W</kbd> while the Packages page has focus) closes it. On the
Code page <kbd>Ctrl</kbd>+<kbd>W</kbd> closes the file's tab instead, so the package you are browsing
stays open.

**New Package** starts an empty document instead. Choose its format: **PK3 package**, **ZIP archive**,
**Quake PAK**, **Doom PWAD**, **Doom IWAD**, **Quake WAD2** or **Half-Life WAD3**.

### Browse the contents

The page has three columns. **Folders** on the left is the package's folder tree. The entry list in
the middle shows the current folder, with back, forward and up buttons and a clickable folder path
above it. The foldable inspector sidebar on the right has four tabs (click the active tab again to
fold it out of the way):

- **Preview**: the decoded pixels of an image, sprite or texture, or the text of a text entry.
- **Details**: what is known about the selected entry, such as image size, model frames or sound format.
- **Staging**: your staged changes, described in [Stage changes](manual/packages.md#stage-changes).
- **Overview**: **Composition By Type**, a chart of how the package divides by type and size.
  Select a slice to filter the list to that type.

Double-click an entry, or press <kbd>Enter</kbd>, to open it where it belongs: images on Textures,
models on Models and sounds on Audio. Maps, shader scripts, entity definitions, scripts, configs,
source code such as `progs.src` and `.c` files, and a WAD's script lumps (`DECORATE`, `ZSCRIPT`,
`MAPINFO`, `SNDINFO`) open from a temporary copy. On the Code page the copy is editable: its **Save**
stages your text back into the open package as a replacement, listed on the **Staging** tab and
recorded in the Activity Center as a package save pending, and the package file is written when you
save the package. An entry of a folder opened as a package opens as the file itself. Right-click an entry for **Open**, **Extract Selected…**, **Stage Replace…**,
**Stage Rename…**, **Stage Delete**, **Unstage** and **Copy Virtual Path**.

Previews are prepared in the background. **Cancel Preview** stops one and **Retry Preview** reads it
again. Large entries are previewed from a sample, which does not prove the whole entry is intact; use
[Validate](manual/packages.md#check-package-integrity) for that.

### Filter the entry list

Type in the filter field above the list (its placeholder reads "Filter entries by path or type"). A
plain word keeps entries whose path or type contains it. Property tests narrow the list further, and
every term you type must hold.

| You type | Keeps entries where |
| --- | --- |
| `ext=wav` | the property equals the value, ignoring case |
| `folder:textures` | the property contains the text |
| `ext!=tga` | the property does not equal the value |
| `size>1mb`, `size<=64k` | a number compares; sizes take `k`, `kb`, `m`, `mb`, `g` or `gb`, counted in 1024s |
| `name:"stone wall"` | quotes hold a value with spaces |

The keys are `path`, `name`, `ext`, `folder`, `type`, `storage`, `kind`, `size` and `packed` (the
compressed size). Types read like `image/png`, `audio/wav` or `text/shader`, and Doom WAD lumps use
types such as `wad-flat`, `wad-sprite`, `wad-patch` and `wad-sound`, so `type:image` keeps every image.

Press <kbd>Enter</kbd> in the filter to select every match and move to the list, where extraction
and staging act on the whole selection. Press <kbd>Down</kbd> in the filter to reuse an earlier
query. The same syntax works in `slopstudio --cli package list <package> --where "<query>"`, and in
other lists such as **Objects** on the Levels page.

### Extract files

1. Select entries in the list.
2. Choose **Extract** on the toolbar (<kbd>Ctrl</kbd>+<kbd>E</kbd>), or **Project** >
   **Extract All Entries…** (<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>E</kbd>) for everything.
3. Choose an output folder.
   A dialog shows the current file and its progress.

Extraction never overwrites existing files: they are skipped. Unsafe names, such as absolute paths or
`..`, and links in the output path are refused. When two selected entries would land on the same
name, as repeated WAD lumps do, **Extraction Paths** lets you give each a separate path.
**Cancel Extract** stops at once: files already extracted stay on disk and the unfinished one is
discarded. You can also drag a few entries out of the list into another folder or program; use
**Extract** for large batches.

### Check package integrity

Choose **Validate** on the Packages header. SlopStudio reads every entry, including each copy of a
repeated WAD lump, checks its size and checksum, and records a SHA-256 hash. A package passes only
when every file verifies with no warnings. **Export JSON…** saves the report. Validation checks the
container, not whether each asset works in the game.

### Compare two packages

Choose **Compare** on the Packages header and pick another archive. SlopStudio pairs entries by path,
ignoring case, and reports added, removed, changed, case-only and unchecked entries; files of equal
size are hashed to prove they match. Search the results, select a row for its paths and hashes, or
choose **Export JSON…**. Comparison and validation both run in the background and can be cancelled.

### Stage changes

Staged changes build a plan for the next save. The list and folders show them at once, but nothing is
written until you save.

| To | Do this |
| --- | --- |
| Add a file | **Project** > **Stage Add File…** (<kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>A</kbd>), then choose the file and its path in the package. |
| Replace an entry | Select it, then **Project** > **Stage Replace…** (<kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>R</kbd>). |
| Edit a script or config | Open it, edit it on the Code page and choose **Save**, which stages the edited text. |
| Rename an entry | Select it, then **Project** > **Stage Rename…** (<kbd>F2</kbd>). |
| Delete entries | Select them, then **Project** > **Stage Delete** (<kbd>Del</kbd>). |
| Make or change folders | **Project** > **New Package Folder…**, or right-click a folder for **Rename Folder…** and **Delete Folder**. |
| Rename or remove Doom maps | **Project** > **WAD Groups…**, which keeps each map's lumps together. |
| Undo or redo | **Edit** > **Undo Package Edit** (<kbd>Ctrl</kbd>+<kbd>Z</kbd>) and **Redo Package Edit** (<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Z</kbd>). |

The same commands sit as icon buttons in the toolbar's **Stage** group; hover over one to see what it
does. The keys act only while the Packages page has focus. SlopStudio keeps its own copy of each file
you add, so changing the original afterwards does not change the staged entry. ZIP and PK3 keep empty
folders. A PAK cannot store them, so saving a PAK with an empty folder is refused. WAD has no folders.

The **Staging** tab lists every change with its conflicts and blockers; right-click one for
**Unstage** or **Show Entry**. Before saving, choose **Review Changes** to compare the staged result
with the source, entry by entry, with the same search and **Export JSON…** as **Compare**. Renaming
or deleting an entry does not update references to it in maps, scripts or shaders, so check those
before you publish.

### Save a new package

1. Choose a **Compression** level: **Store (no compression)**, **Fast**, **Default** or **Best**.
   It applies to ZIP and PK3; PAK and WAD are always stored.
2. Choose **Save As** (<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>S</kbd>) and enter a file name ending in
   `.pk3`, `.zip`, `.pak` or `.wad`. The extension chooses the format.
   A dialog shows progress and offers **Cancel**.
3. When the save finishes, the new archive becomes the open package. An open draft stays open
   instead, with its history.

**Include Staging Manifest**, in the menu beside **Save As** and on by default, also writes
`<name>.manifest.json` with the hashes of every original and final entry. A failed or cancelled save
keeps your staged changes so you can try again.

Output checks also recognise hard links to protected archive, folder and draft
inputs. A destination outside the source folder can still refer to a source
file this way. Checking an existing linked destination may scan protected folder
contents, with progress and cancellation. If the scan cannot be completed or
exceeds its limits, choose a new independent output. Extraction uses the same
source protection. These checks do not reserve the filesystem against changes
by other applications.

#### Replace an existing package

Saving over a file that already exists, including the open package, is opt-in. SlopStudio asks
**Replace Existing Package?** first. If you agree, it writes the new archive beside the old one,
verifies it, and only then moves the original to `<file>.bak`. If a save is interrupted, **File** >
**Recover Packages…** > **Interrupted Saves…** checks the files left behind. When the new package is
already in place and verified, **Finish Reviewed Save…** completes the backup and cleans up.

### Keep work in progress

**File** > **Save Package Draft** (<kbd>Ctrl</kbd>+<kbd>S</kbd> on the Packages page, also an icon on
the toolbar) stores the source content, your staged changes and their undo history in a `.sloppackage`
folder. **File** > **Open Package Draft…** resumes it later, even without the original files; move or
copy the whole folder. SlopStudio also keeps local recovery checkpoints every 30 seconds by default,
and **File** > **Recover Packages…** restores one as a new draft.

### Export part of a package

Select files or folders and choose **Export Selected** on the Packages header to save them as a
separate package. Doom map lumps travel with their whole map. To collect the textures, models and
sounds a map uses, open the map and its package and choose **Dependencies** on the Levels header,
which can export the resolved assets; see [Level editing](manual/levels.md).

To release your own project, map, model or textures for players, with only your own files, release
notes and a readme, use **Package and Release** instead; see [Package and release](manual/releases.md).

### Command-line equivalents

| Task | Command |
| --- | --- |
| Summarise or list | `slopstudio --cli package info <package>`, `package list <package> --where "<query>"` |
| Preview one entry | `slopstudio --cli package preview <package> <entry>` |
| Extract | `slopstudio --cli package extract <package> --output <folder>` |
| Validate | `slopstudio --cli package validate <package>` |
| Compare | `slopstudio --cli package compare <left> <right>` |
| Preview staged edits | `slopstudio --cli package stage <package> --add-file <file> --as <entry>` |
| Save a new package | `slopstudio --cli package save-as <package> <output> --format pk3` |
| Start an empty package | `slopstudio --cli package create <output> --format pk3` |
| Save part of a package | `slopstudio --cli package subset <package> <output> --prefix <folder>` |

For example:

```sh
slopstudio --cli package list ./baseq3/pak0.pk3 --where "type:image size>256k"
slopstudio --cli package validate ./release.pk3 --json
slopstudio --cli package extract ./pak0.pak --output ./out --entry maps/start.bsp --dry-run
slopstudio --cli package compare ./release-1.pk3 ./release-2.pk3 --json
slopstudio --cli package save-as ./mod-folder ./build/mod.pk3 --format pk3 --add-file ./autoexec.cfg --as scripts/autoexec.cfg
```

`package validate` and `package compare` exit with code 4 when they find a problem or a difference.
`package save-as` refuses to write over its source unless you pass `--in-place`, which keeps the
original at `--backup` (by default `<output>.bak`). Add `--dry-run` to see what a write would do.

### Learn more

- [Package and release](manual/releases.md): package your own work for players.
- [Package manager](PACKAGE_MANAGER.md): limits, drafts, recovery and every staging rule.
- [Support matrix](SUPPORT_MATRIX.md#archive-and-package-formats): exact format support.
- [CLI strategy](CLI_STRATEGY.md): every `package` option.

## Package and release

**Package and Release** turns your project, a map, a model or a set of textures into something players
can install. SlopStudio works out which files are yours and which the game already has, gathers every
custom texture, shader, model, sound and script your work uses, and writes the package with a readme,
release notes and a distribution archive. It keeps a changelog and a record of every release, so the
next one can say what changed.

> [!NOTE]
> **Status: Partial.** Planning, release notes and publishing work for Quake, Quake II, Quake III
> Arena, Doom, Heretic and Hexen projects, with automated tests built from generated files. They have
> not been tried with real game installations or real projects yet. A release finds the files that
> maps, models and shader scripts name, and those that QuakeC, Quake III menus and configs, and
> DECORATE, ZScript, SNDINFO and MAPINFO name in full (see
> [Files that game code and scripts load](manual/releases.md#files-that-game-code-and-scripts-load)). Files that
> compiled game code loads, or whose names a script builds while the game runs, must be added by
> hand. Doom 3-era games are not indexed automatically.

### Before you start

1. Open your project on the Workspace page (see [Projects and game installations](manual/projects.md)).
2. Link the game it plays in: select the installation under **Game Installations** and choose
   **Use**, or record it in the project manifest.
3. Index the game's own files: choose **Index Assets** under **Game Installations**, or **Project** >
   **Index Game Assets**. SlopStudio reads the game's own packages once and remembers what they hold.
   Nothing in the installation is changed.

The index is how a release leaves the game's own files out. Without it, SlopStudio cannot tell a
stock texture from yours: anything the project lacks is assumed to come with the game, and the
release says the game's files were not checked. The installation's row on the Workspace page shows
**assets indexed**, **assets not indexed** or **asset index out of date**; an out-of-date index
means the game's packages changed since, so index it again.

### Package a map

1. Open the map on the Levels page and save it.
2. Build it, so the compiled BSP is up to date. The release ships the build, not the `.map` file.
3. Choose **Package Map** on the Levels header, or **Project** > **Package This Map…**. **Package
   Map** on the Build header releases the pipeline's map instead.

The **Package and Release** window opens with the map ticked and reviews the release straight away.
It includes:

- the compiled BSP and the files the engine loads beside it: lighting (`.lit`, `.lux`), bot
  navigation (`.aas`), external lightmaps, the level shot and the `.arena` script;
- every custom texture, shader script, model, skin, sound and music track the map uses, and the
  images inside those shaders and model skins;
- the files the map's custom monsters and items load: the models and sounds a QuakeC spawn function
  precaches, or a DECORATE or ZScript actor's sprites and sounds, with the WAD or script that
  defines the actor (see [Files that game code and scripts load](manual/releases.md#files-that-game-code-and-scripts-load));
- for Doom-family maps, the map's lumps and the custom textures, flats, patches, sprites, sounds and
  music it needs, merged into one WAD.

Files the game provides stay out. A project file with the same path as one of the game's own files
ships, because it replaces the game's version; the review marks it so you can decide whether that is
what you want. An identical copy of a stock file stays out.

### Package a project, model or textures

Choose **Package and Release…** on the Workspace page's **Releases** card, or **Project** >
**Package and Release…**, then pick **What to Release**:

| Choice | Ships |
| --- | --- |
| **Whole project** | Everything in the project the game does not already have: built maps, textures, shaders, models, sounds and scripts. |
| **Maps** | Each ticked map with its build, companions and custom assets. |
| **Models** | Each ticked model with its skins, shader scripts and their images. |
| **Textures** | Each ticked texture folder with its images and the shader scripts that declare shaders in it. |

Tick the items in the list; **Add Files…** adds maps, models or texture folders the list does not
show. Ticks are kept when you switch between choices. **Package This Model…** and **Package These
Textures…** on the **Project** menu start from the model or texture selected in a folder package.

**Also use the open package** layers the package open on the Packages page over the project, for work
you keep in a package rather than in folders. Leave it off unless that package holds your own work.

### Review what ships

The review beside the options updates as you change them:

- The status line says **Ready to publish** or **Not ready**, with the file count, size and package
  name.
- Chips count **Included** files, files **From the game**, files that **Replace** the game's own, and
  **Problems**. Select a chip to open its list.
- **Contents by kind** charts the release by maps, textures, shaders, models, sounds and other files.
- **Included** lists every file with its kind, size and the map, model or script that needs it. A
  warning icon marks a file that replaces one of the game's; a muted icon marks a file that ships
  beside the package, such as native game code, which engines cannot load from a package. A file's
  tooltip, which screen readers read as its description, names the scripts that load it and the
  line in each.
- **From the Game** lists the references the game provides and which of its packages holds each.
- **Problems** lists what blocks publishing first, such as a missing texture or a map that has not
  been built, then advisories, such as uncommitted Git worktree changes (`dirty-worktree`) or a
  sound that a script names but neither the project nor the game has. Activate an unbuilt or
  out-of-date map to open it on the Build page. A model exported or staged from a source that has
  changed since is listed too; refresh it from the Mesh Editor's **Outputs** or with
  `model outputs --refresh stale`.
- **Details** is the whole plan as text.

### Files that game code and scripts load

Maps and models are not the only things that name files. SlopStudio also reads the project's game
code and scripts as text, without running them, and follows the file names written out in them:

| Source | What it follows |
| --- | --- |
| QuakeC (`.qc`, `.qh`) | `precache_model`, `precache_sound` and `precache_file`, and the models and sounds passed to `setmodel`, `sound` and `ambientsound` |
| Quake III menus (`.menu`, and `ui/menus.txt`) | Backgrounds, cursors, models, cinematics and menu sounds, the sounds actions play, the menus `loadMenu` loads, `#include` files, and the configs actions run |
| Configs (`.cfg`, `quake.rc`) | `exec` chains, the sounds `play` plays, Quake III's `music`, maps that `map` starts, and the commands bound to keys or kept in aliases |
| DECORATE and ZScript | Each actor's sprites, sounds and icon, the actors it fires, drops or spawns, and `#include` files |
| SNDINFO | The lump or file each sound name plays, including `$random` and `$alias` |
| MAPINFO and ZMAPINFO | Each map's music and sky, title and intermission pictures, `DoomEdNums` and `include` files |

What happens to the files they name depends on what you release:

- **Whole project.** The project's files ship anyway. The review names the script behind each one
  in **Included**, lists names the game provides under **From the Game**, and lists names that
  nothing provides, or that the release leaves out, under **Problems** as advisories.
- **Maps.** The map's own entities decide. A monster or item that the project's QuakeC defines
  brings the files its spawn function, and the functions it calls, precache. A Doom thing whose
  editor number belongs to a DECORATE or ZScript actor, or a standard Doom monster or item that such
  an actor replaces, brings the actor's sprites and sounds, the actors it fires or drops, and the WAD
  or script that defines them. The map's MAPINFO entry brings its music and sky. A map whose
  entities need the mod's compiled QuakeC says so in the review: release the whole project to ship
  `progs.dat` with it.

A ZDoom sound name that the project's SNDINFO does not define is taken to be one of the engine's
own and is not checked.

### Choose what ships

Some files still cannot be found by reading the project: those that compiled game code (QVM, DLL,
`progs.dat`) or ACS loads, Quake II and Quake III game code written in C, and any file whose name a
script builds while the game runs. The project's release settings handle them:

- **Include sources** ships the `.map` files and source art too.
- In the project manifest, `release.include` lists patterns that always ship, and `release.exclude`
  patterns that never do, such as `"docs/*.txt"` or `"**/*.psd"`. See
  [Release settings](manual/releases.md#release-settings).

Some files never ship from a project: sources such as `.map`, `.psd` and `.blend` (unless you include
sources), compiler leftovers such as `.prt`, `.lin`, `.log` and `.bak`, programs, the project's
`.slopstudio` folder, its output and temporary folders, and Quake-family texture WADs, which the
compiled BSP already contains.

### Describe the release

The **Release** card holds the **Title**, **Version**, **Authors**, **Description**, **Website** and
**Licence**; the **Package** card holds the **Format**, **File name**, **Game folder** and
**Compression**. They start from the project manifest, and publishing saves them back to it.

**Format** offers what the game can load. **Automatic** picks the usual choice:

| Game | Automatic format |
| --- | --- |
| Quake III Arena | PK3 |
| Doom 3, Quake 4, Prey and The Dark Mod | PK4 |
| Quake and Quake II | PAK for a whole project; a ZIP of loose files for maps, models and textures, because the engines only load numbered PAK files and a new one could clash with other releases |
| Doom, Heretic and Hexen | WAD, with other files, such as a readme or native code, beside it |
| Other games | ZIP of loose files |

**File name** and **Game folder** are each a single name, such as `thepit` and `baseq3`. A name
that holds `/`, `\` or `:`, starts with a dot, or ends with a dot or a space is listed under
**Problems** and blocks publishing, because both names become part of the paths the release
writes. Everything a release writes stays inside its output folder.

**Next** beside the version offers the next unreleased version: for pre-release versions (such as
`0.1.0-alpha.5`), it offers the next pre-release, graduating to the release version, minor or major;
for stable versions, it offers patch, minor, major or starting a new pre-release. A version that has
already been released cannot be published again unless you tick **Replace an earlier release of this
version**.

### Write the release notes

The **Notes** tab shows the project's unreleased changes, the release notes and, on the **Readme**
tab, the text file players read.

- To record a change, choose its kind (**Added**, **Changed**, **Deprecated**, **Removed**,
  **Fixed** or **Security**), describe it, and choose **Record Change**. The change goes into the
  Unreleased section of the project's `CHANGELOG.md` straight away. **Project** > **Record a
  Change…** and **Record Change…** on the Workspace **Releases** card do the same from anywhere.
- With no changes recorded, SlopStudio suggests them from what changed since the last release, such
  as maps or textures added and updated, or "First release." for the first one.
- The notes and readme are generated from the plan and the changelog. Edit them freely before
  publishing; **Regenerate** discards your edits and builds them again.
- `{{package-sha256}}` and `{{package-size}}` are filled in with the package's SHA-256 hash and size
  when it is written.

The changelog follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and SlopStudio
rewrites only the parts it changes, so you can also edit it by hand. The readme follows the layout of
the text files that accompany releases in the [/idgames archive](https://www.doomworld.com/idgames/).

### Publish

1. Check the **Output folder**. It defaults to `build/releases/<name>-<version>` in the project.
2. Choose whether to **Write a distribution archive (.zip)** and to **Move unreleased changes under
   this version**.
3. Choose **Publish Release**, or press <kbd>Ctrl</kbd>+<kbd>Enter</kbd> (<kbd>Cmd</kbd>+<kbd>Enter</kbd>
   on macOS).

Publishing runs in the background with progress and **Cancel**, and the Activity Center records it.
The output folder receives:

| File | What it is |
| --- | --- |
| `<name>.pk3`, `.pak`, `.wad` or `.zip` | The package, written and then verified. |
| `<name>.txt` | The readme for players. |
| `RELEASE_NOTES.md` | The release notes, for a website or forum post. |
| `<name>-<version>.zip` | The distribution archive: the package, the readme and any files that ship beside the package, in the layout players extract into the game folder. |

SlopStudio also records the release in the project's `.slopstudio/releases/<version>.json`, with the
package's hash, optional Git branch/commit provenance when inside a Git worktree, and a list of
every file, and moves the changelog's unreleased changes under the new version. Nothing is written
into the game installation, and an existing release is never overwritten unless you choose to replace
it; replaced files are kept with `.bak` added to their names.

When it finishes, **Show Folder** opens the output folder and **Open Package** opens the package on
the Packages page. The version field then says the version has been released: choose **Next** to
start the next one.

### Release history

The Workspace page's **Releases** card shows the number of unreleased changes and the latest
releases, with their package, date and size. Activate a release to open its folder. The next release
compares itself with the latest one recorded, so its notes can list what was added, updated and
removed.

### Check a map's dependencies

**Dependencies** on the Levels header lists what the open map uses, also when no package is open: it
then reads the project's folders, as a release does, and offers **Package Map…** in place of
**Export Assets…**. With an indexed installation, references the game provides show as **Provided by
the game**. See [Level editing](manual/levels.md#check-maps-and-entities).

### Requirements and expansions

By default only the base game counts as provided. A release for an expansion or another mod, such as
Team Arena, names it as a requirement in the project manifest:

```json
"release": {
  "requires": [
    { "name": "Team Arena", "path": "missionpack", "url": "https://example.com/team-arena" }
  ]
}
```

Files under the requirement's folder or package, relative to the installation, then count as
provided, and the notes and readme tell players to install it first. `release.stockSources` instead
sets exactly which of the game's packages count as provided, by their path in the installation, such
as `baseq3/pak0.pk3` and `missionpack/pak0.pk3`; `install register info` lists them.

### Release settings

The project manifest's `release` object holds the release settings. Every field is optional; empty
ones use the project's and game's defaults. Publishing from the window saves the fields you changed.

<details>
<summary>All release fields</summary>

| Field | Meaning |
| --- | --- |
| `title`, `version`, `description`, `website`, `license` | How the release is described. The title defaults to the project name, the version to `1.0.0`. |
| `authors` | A list such as `["Ada <ada@example.com>"]`; the readme splits names from email addresses. |
| `packageName` | The package file name without its extension: a single name, not a path. Defaults to a short form of the title. |
| `packageFormat` | `pk3`, `pk4`, `pak`, `wad` or `zip`. Empty chooses automatically. |
| `gameFolder` | The folder players install into, such as `baseq3`, `id1` or a mod folder: a single folder name, not a path. |
| `stockSources` | The game's packages that count as provided. Empty uses the base game. |
| `requires` | Content a release needs but does not ship: `name`, `path` and `url`. |
| `include`, `exclude` | Patterns of project files that always or never ship. |
| `outputFolder` | Where releases are written. Defaults to `build/releases`. |
| `changelog` | The changelog file. Defaults to `CHANGELOG.md`. |
| `includeSources` | `true` ships `.map` files and source art too. |

</details>

### Command-line equivalents

| Task | Command |
| --- | --- |
| Index the game's own files | `slopstudio --cli install register build <installation>` |
| Check the index, or whether a file is the game's | `install register info <installation>`, `install register check <installation> <path>` |
| Save the index for another machine | `install register export <installation> --output <file>` |
| List what a project can release | `slopstudio --cli release catalog <project>` |
| Review a release | `slopstudio --cli release plan <project> --map <map>` |
| Print the notes or readme | `slopstudio --cli release notes <project> --map <map>`, add `--readme` for the readme |
| Show or record changes | `slopstudio --cli release changelog <project>`, `--add "<change>" --category added` |
| Publish | `slopstudio --cli release publish <project> --map <map> --release-version <version>` (or `--bump patch\|minor\|major\|prerelease`) |
| List published releases | `slopstudio --cli release history <project>` |
| Check a map against the game | `slopstudio --cli map dependencies <map> --package <project> --installation <installation>` |

For example:

```sh
slopstudio --cli install register build quake3-games-quake3
slopstudio --cli release plan ./mymod --map maps/arena1.map --json
slopstudio --cli release changelog ./mymod --add "New arena: The Pit" --category added
slopstudio --cli release publish ./mymod --map maps/arena1.map --release-version 1.0.0 --dry-run
slopstudio --cli release publish ./mymod --release-version 1.1.0 --output ./out/1.1.0
```

Use `--model` or `--texture` instead of `--map` for models and texture folders, and nothing for the
whole project. `--installation <id>` picks the installation, `--register <file>` uses an exported
index instead, for example on a build server without the game, and `--no-stock` skips the game
check. With `--json`, `release plan` lists each name that game code and scripts use under
`scriptReferences`, with the script, the line and what the name resolved to. `release plan` and
`install register info` exit with code 4 when something needs attention.
`release publish` writes nothing with `--dry-run`, and `--no-archive`, `--no-readme`, `--no-notes`,
`--no-record` and `--no-changelog` leave those files out.

### Learn more

- [Project releases](PROJECT_RELEASES.md): how releases are planned, the asset index format and
  every rule.
- [Packages](manual/packages.md): open, check and edit packages by hand.
- [CLI strategy](CLI_STRATEGY.md): every `release` and `install register` option.

## Textures and sprites

The **Textures** page lists the images in a package, decodes them with the
right palette, and opens the Texture Editor for painting, converting and
staging textures for Doom, Quake, Quake II and Quake III projects.

The Texture Editor opens in a tab within **Textures**. **Browser** returns to
the image list without closing the texture document.

> [!NOTE]
> **Status: Partial.** Decoding the classic idTech image formats, the Texture
> Editor and its game export profiles, sprites, WAD3 textures and Doom wall
> definitions work and have automated tests, but they have not been proven in
> real projects or loaded in the games yet.

### Browse textures

Choose **Textures** on the rail, or press <kbd>Ctrl</kbd>+<kbd>4</kbd>
(<kbd>Cmd</kbd> on macOS). The page lists the images in the open package, so
open one first:

- **File** > **Open Package…** opens a PAK, WAD, ZIP or PK3 file.
- **File** > **Open Folder Package…** (<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>O</kbd>)
  treats a folder, such as your project's asset folder, as a package.
- **Go to File** (<kbd>Ctrl</kbd>+<kbd>P</kbd>), or dropping a loose image on
  the window, opens the image's folder as a package and selects the image.

Opening a project does not list its images by itself; the project supplies the
palette instead (see [Choose a palette](manual/textures.md#choose-a-palette)).

Switch between **Tiles** and **List**, and type in the filter to search paths.
Terms such as `ext=wal`, `size>16kb` or `w>=128 format=wal` test the name,
extension, folder, size and number of uses in the open map, and, once an image
is decoded, its width, height and format. Tick **In open map** to list only the
textures the map open in **Levels** uses.

Select an image to decode it. Decoding runs in the background:
**Cancel Preview** stops it, and **Reload Previews** rereads images and
palettes from the package. In the preview, scroll to zoom, drag to pan and
point at a texel to see its palette index. **Zoom to Fit** (<kbd>F</kbd>),
**Actual Size** (<kbd>0</kbd>), **Zoom In** (<kbd>+</kbd>), **Zoom Out**
(<kbd>-</kbd>), **Pixel grid** and **Transparency** (a checkerboard behind
transparent texels) sit above it. **Mip** shows another mip level and
**Sprite frame** steps through a sprite's frames.

The inspector has three tabs: **Details** (format, size, mip levels, palette
source, flags and raw metadata), **Palette** (all 256 swatches, with the
transparent index marked) and **Sprite Creator**.

### Supported image formats

| Format | Typical use | Notes |
| --- | --- | --- |
| Doom patches, flats, `PLAYPAL`, `COLORMAP` | Doom, Heretic, Hexen WADs | Patches keep their offsets. Flats are recognised by size (4096, 4160 or 16384 bytes) in a flat namespace or folder. |
| Quake `.lmp` pictures, WAD2 miptextures | Quake | Miptextures decode all four mip levels. |
| WAD3 miptextures | Half-Life-style WADs | Each texture carries its own palette. Export with **Half-Life · miptexture** or **WAD3 texture**. |
| `.wal`, `.m8`, `.m32` | Quake II engine games | WAL surface flags, content flags and animation names are read. |
| PCX, TGA | Quake II skins and pictures, Quake III | 8-bit PCX only. |
| `.spr`, `.sp2` | Quake, Half-Life and Quake II sprites | See [Work with sprites](manual/textures.md#work-with-sprites). |
| DDS, FTX, SiN `.swl` | Exchange with other tools | **Mip** shows a DDS file's stored mip levels; the editor writes DDS with or without mip levels, and SWL. |
| PNG, JPEG, BMP, GIF, TIFF, WebP | Quake III and source ports | Read through Qt's image plugins, so they depend on your build. |

Images up to 64 MiB decode; one that fails shows the reason instead of a
partial picture.

### Choose a palette

Indexed formats store palette numbers rather than colours, so how they look
depends on the palette. The **Palette** list on the toolbar decides it:

- **Automatic**, the default, uses the palette your project names in its
  manifest (see [Projects](manual/projects.md)), otherwise the one the open package
  ships: `PLAYPAL` for Doom-family WADs, `gfx/palette.lmp` for Quake and
  `pics/colormap.pcx` for Quake II.
- The other entries name a game family, such as **Quake II (generated)** or
  **Doom (generated)**. SlopStudio still looks for that family's real palette,
  first in the open package and then in the selected game installation.

The line under the preview always says where the palette came from. If no real
palette is found, SlopStudio uses a generated stand-in palette and says so:
indexed colours will not match the game. The stand-ins contain no game data.
When neither the project nor package names a palette family, **Automatic** can
infer it from the selected image, such as a Doom flat, before checking the
installation. Its resolved source stays visible when you return to the browser.

### Use a texture in the open map

Right-click an image to use it in the map open in **Levels**. These actions
change the map in memory; save it in **Levels** afterwards (see
[Level editing](manual/levels.md)).

| Action | What it does |
| --- | --- |
| **Select in Open Map** | Selects everything in the map that uses the texture. |
| **Apply to Map Selection** | Puts the texture on every face of the brushes and patches selected in a Quake-family map, as one undoable edit. |
| **Use for Map Painting** | Makes it the paint material and switches **Levels** to its paint tool. |
| **Use in Open Map…** | Replaces a texture the map already uses with this one. |
| **Show in Packages** | Shows the exact package entry. |
| **Edit in Texture Editor** | Opens the image in the Texture Editor once it is decoded; a sprite opens with every frame as a layer. |
| **Show in Materials** | Lists the shaders and materials that read the image on the **Materials** page, drawn the way the game draws them (see [Materials and shaders](manual/materials.md)). |
| **Export PNG…** | Writes the decoded image to a PNG file. |

### Edit a texture

1. Choose **Texture Editor** on the page header to start a new image, or select
   an image and choose **Edit Selected** to edit the mip level or sprite frame
   on screen, keeping its name, WAL flags or patch offsets for export.
   **Open…** in the editor imports a loose image file instead.
2. Pick a tool from the icon-only **Drawing tools** strip beside the canvas, and
   choose a section from the foldable inspector rail (or its section list):
   **Paint**, **Transform**, **Selection**, **Palette**, **Layers**,
   **Package**, **Export**, **Recovery**, **Adjust** or **Frames**. Click the
   active rail icon again to fold the inspector and give the canvas full width.
3. Edit the image, then choose **Save Project** to keep a layered `.vtexture`
   file.

- **Paint**: **Pencil**, **Brush** (square or round, **Replace RGBA** or
  **Blend over**), **Eraser**, **Line**, **Rectangle**, **Ellipse**, **Fill**
  with a tolerance, **Gradient** (linear, radial or reflected, optionally
  dithered), **Clone Stamp** and **Eyedropper**. **Wrap painting** lets strokes
  cross the edges, and **Tile Preview** shows a 3 × 3 repeat so seams stand out.
  Without **Wrap painting**, a stroke dragged off the canvas paints only where
  it crosses the canvas and resumes where the pointer comes back.
  **Mirror** repeats strokes across the centre lines, and with a graphics
  tablet **Pen pressure sets brush width**.
- **Colours**: click any colour swatch (primary, **Secondary color**, or
  **Color to replace** under **Adjust**) to open a non-blocking colour picker
  popover with a 2D saturation/value plane, hue and alpha sliders, hex input,
  **Recent colors**, sampled game-palette swatches, and a **System…** fallback.
  **Swap Colors** exchanges the primary and secondary colours.
- **Active layer footer**: the footer below the canvas displays the active
  layer name and layer count; click it to jump straight to **Layers**.
- **Texture Recovery**: configure automatic texture checkpoints and their
  interval under **Recovery** in the editor or in **Settings** >
  **Appearance and Language** > **Texture Recovery**.
- **Adjust**: brightness, contrast, hue, saturation, lightness, gamma,
  posterize, invert and greyscale; **Blur**, **Sharpen**, **Add noise**,
  **Emboss** and **Find edges**; **Make Seamless** for tiling textures; and
  **Replace with Paint Color**. Each acts on the active layer within the
  selection.
- **Frames**: the visible layers are a sprite's frames. Preview and play them,
  use an onion skin to line them up, and **Import Frames…** to add images as
  layers.
- **Transform**: crop, resample, rotate and flip the canvas, **Offset and Wrap**
  or **Offset Half Size** to bring edge seams into view, and
  **Set Canvas Size** to pad or crop without resampling.
- **Selection**: a rectangle selection limits every edit; copy, cut, paste,
  move, resize or rotate the selected pixels.
- **Palette**: choose the **Game palette**, then **Remap to Palette**
  (optionally dithered) or **Refresh Palette Source**. **Load Palette File…**
  and **Save Palette As…** read and write raw palettes, and **Analyze Colors**
  counts the pixels a palette export would change. Existing pixels keep their
  colours until you remap or export.
- **Layers**: tick a layer to show it and drag layers to reorder them; locks,
  opacity, blend modes, **Import Layer…**, **Merge Down** and **Flatten**.

On the canvas, arrow keys move the pixel cursor, <kbd>Space</kbd> applies the
tool or sets a shape's end points (<kbd>Shift</kbd>+<kbd>Space</kbd> with the
secondary colour), <kbd>Shift</kbd>+arrow keys grow a selection, <kbd>F</kbd>
fits, <kbd>0</kbd> shows actual size and <kbd>Esc</kbd> cancels. Middle-drag
pans. Each stroke is one undo step.

While the canvas has focus, single keys choose tools: <kbd>P</kbd> Pencil,
<kbd>B</kbd> Brush, <kbd>E</kbd> Eraser, <kbd>G</kbd> Fill,
<kbd>Shift</kbd>+<kbd>G</kbd> Gradient, <kbd>I</kbd> Eyedropper, <kbd>M</kbd>
Rectangle Selection, <kbd>L</kbd> Line, <kbd>R</kbd> Rectangle, <kbd>O</kbd>
Ellipse and <kbd>S</kbd> Clone Stamp. <kbd>X</kbd> swaps the colours. For the
Clone Stamp, <kbd>Ctrl</kbd>+click or <kbd>Ctrl</kbd>+<kbd>Space</kbd> sets
where it copies from.

The **Recovery** section keeps background copies of unsaved work; restoring
one opens it as an unsaved draft. Images are 8-bit RGBA or indexed colour, up
to 4,194,304 pixels (for example 2048 × 2048) and 32 layers.

### Export and convert

**Export PNG** on the page header writes the image on screen as a separate PNG
file. For game formats, use the editor's **Export** section:

1. Choose an export profile.
2. Choose **Preview and Validate**. The preview shows the encoded colours, the
   palette's source, alpha changes, engine warnings and every mip level.
3. Choose **Export…** and pick where to write the file.

<details>
<summary>Export profiles</summary>

| Profile | CLI name | Notes |
| --- | --- | --- |
| **PNG · RGBA** | `png` | Full colour and alpha. The target engine must read PNG. |
| **PNG · game palette** | `png-indexed` | Palette indices with an embedded palette. |
| **Targa · RGBA** | `tga` | 32-bit with alpha; suits Quake III. |
| **DDS · BGRA8** | `dds` | Uncompressed, one surface, no mip levels. |
| **FTX · RGBA8** | `ftx` | 32-bit colour and alpha. |
| **PCX · opaque palette** | `pcx` | 8-bit with an embedded palette. |
| **Quake · miptexture** | `quake-miptex` | Four mip levels; sides divisible by 16. |
| **Quake · WAD2 texture** | `quake-wad2` | One miptexture in a new WAD2 file. |
| **Quake II · WAL** | `quake2-wal` | Four mip levels with flags and animation name; index 255 is reserved. |
| **Doom · flat** | `doom-flat` | Exactly 64 × 64 pixels. |
| **Doom · patch** | `doom-patch` | Columns with transparency and offsets. |
| **DDS · BGRA8 with mipmaps** | `dds-mipmaps` | Uncompressed, with every mip level down to 1 × 1. |
| **SiN · SWL** | `sin-swl` | Four mip levels with their own palette, animation name and flags. |
| **Half-Life · miptexture** | `halflife-miptex` | Four mip levels with their own palette; a name starting with `{` is transparent at index 255. |
| **Half-Life · WAD3 texture** | `halflife-wad3` | One miptexture in a new WAD3 file. |
| **Quake · sprite** | `quake-spr` | Each visible layer is a frame. |
| **Half-Life · sprite** | `halflife-spr` | Each visible layer is a frame, with one palette and a rendering mode. |
| **Quake II · sprite** | `quake2-sp2` | An `.sp2` and one PCX per visible layer, written beside it. |

</details>

Indexed profiles need a real palette; a generated stand-in is used only if you
tick **Allow generated palette**. WAD3, Half-Life sprites and SWL store their
own palette, built from the image unless **Stored palette** says otherwise. Choose how transparency is handled with
**Preserve or reject**, **Composite on matte** or **Binary threshold**, and
tick **Use source-port limits** to relax the classic size limits, with
warnings. Exporting never marks the project as saved. To convert many package
images at once, use `asset convert` on the command line.

### Stage a texture into a package or map

1. With the target package open, enter the **Package path** in the editor's
   **Package** section: a path with the profile's extension, such as
   `textures/base/rust.tga`, or a bare lump name for a WAD.
2. Tick **Replace existing entry** if the package already has that file.
3. Choose **Stage Export** to add the texture to the package's staged changes,
   or **Stage and Apply** to also put it on the brushes and patches selected in
   **Levels**.

Quake miptextures go into a WAD2, and Half-Life miptextures into a WAD3, under
the same name as the export. Doom flats and patches go between
`F_START`/`F_END` or `P_START`/`P_END` markers, which are added if missing;
tick **Stage as a sprite frame** for sprite frames (`S_START`/`S_END`).
Type a name in **Define wall texture** to also add a `TEXTURE1` wall texture
made of the patch, so a level can use it straight away. **Stage and Apply** works with PNG or TGA files under
`textures/` in Quake III maps, and with Quake II WAL files or WAD2 miptextures
in Quake-family maps.

Staged textures appear in the browser straight away, but nothing is written
until you save the package in **Packages** and the map in **Levels**,
separately (see [Packages](manual/packages.md)). For Quake, point the map's `wad` key
or the compiler's WAD search path at the saved WAD2. If the WAD had no
`TEXTURE1`, the new one lists only your textures: source ports such as GZDoom
merge it with the game's, but the original Doom needs the game's definitions
copied in.

**Stage Companion Maps** in the **Package** section adds normal, gloss and glow
maps as PNG files beside the texture, named the way DarkPlaces-family ports or
ioquake3's OpenGL2 renderer look for them. On a large canvas this takes a few
seconds: the editor shows its progress and **Cancel Operation** stops it.

### Paint a model skin

In the **Mesh Editor**, **Edit Skin…** opens a model's skin here as a texture
project: the skin is the active layer and a locked **UV guide** layer above it
shows the model's UVs; hide it in the Layers panel to see the skin alone. Choose
**Save Project** when you are done, and the Mesh Editor offers the skin back to
the model ([Paint the skin in Textures and bring it
back](manual/models.md#paint-the-skin-in-textures-and-bring-it-back)). Hide the guide
before you export or stage from here yourself. **Export UV Layout…** writes the
same template as a separate image (PNG, TGA or PCX, at the skin's size) for any
paint program. See [Models](manual/models.md#paint-a-skin-over-the-uvs).

### Work with sprites

- Quake and Half-Life `.spr` sprites, including frame groups, and Quake II
  `.sp2` sprites decode in the browser; choose a frame with **Sprite frame**.
  A `.sp2` file names images stored elsewhere in the package, and up to 256 of
  its frames are loaded. Doom sprite lumps use the patch format and decode like
  patches.
- **Edit Selected** opens a sprite with every frame as a layer, lined up on the
  sprite's origin, with the frame on screen selected. Paint the frames, preview
  them in **Frames**, and export them with **Quake · sprite**, **Half-Life ·
  sprite** or **Quake II · sprite**, or one frame with any other profile.
- Doom sprite frames are patches: export each with **Doom · patch** and stage it
  into the sprite namespace.
- The **Sprite Creator** tab plans a new sprite: choose the **Engine** (Doom or
  Quake), **Name**, **Frames** and **Rotations**, then **Plan Sprite** to list
  the frame names, palette and package staging lines. It writes no files.

Frame groups open as separate frames; exported sprites store single frames,
and a document holds at most 32 frames.

### Edit textures from other pages

- **Levels**: right-click a texture in the map's texture list and choose
  **Edit in Texture Editor**. Doom wall textures built from several patches
  cannot open as one image; edit their patches instead.
- **Models**: right-click a skin row in the model details and choose **Edit Skin
  in Texture Editor**.

The image opens with its name and format kept, so **Stage Export** or **Stage and
Apply** puts it back.

### Generate a texture (optional)

**Generate** on the page header opens the Texture Generator. It draws tiling
variants in the game's format and palette with an image model you have set up,
or makes one from a picture of your own with no AI at all. AI is off by
default; see [AI assistant](manual/ai.md#generate-levels-textures-and-sounds).

### Command-line equivalents

The `texture`, `asset` and `sprite` command families use the same services as
the page. For example:

```sh
slopstudio --cli texture palette ./mymod/pak0.pak --palette quake --json
slopstudio --cli texture export ./wall.vtexture --profile tga --output ./wall.tga --dry-run --json
slopstudio --cli asset convert ./pak0.pk3 --entry textures/base/wall.png --output ./converted --format png --resize 128x128 --dry-run
```

<details>
<summary>All texture and sprite commands</summary>

| Task | Command |
| --- | --- |
| Decode an image or sprite to PNG | `texture decode` |
| Report which palette decodes indexed art, or write it to a file | `texture palette` |
| Create, edit or check a `.vtexture` project | `texture create`, `texture edit`, `texture inspect` |
| List profiles, check an export, or export | `texture profiles`, `texture validate`, `texture export` |
| Stage into a package draft | `texture stage` |
| List or restore recovery copies | `texture recoveries`, `texture recover` |
| Generate a texture, or its source-port companion maps | `texture generate`, `texture derive` |
| Inspect or bulk-convert package images | `asset inspect`, `asset convert` |
| List the formats this build reads | `asset formats --module textures` |
| Plan a sprite | `sprite plan` |
| Put a texture on map objects | `map apply-texture` |

</details>

See [Command line](manual/cli.md) for options and exit codes.

### Learn more

- [Font atlases](manual/fonts.md): create, edit, validate, repack and stage Quake III, Doom 3, OpenJK, `conchars`/`bigchars` and BMFont font atlases.
- [Texture Editor reference](TEXTURE_EDITOR.md): every tool, limit and export rule.
- [Asset formats](ASSET_FORMATS.md) and the [support matrix](SUPPORT_MATRIX.md): exact format variants and limits.
- [AI automation](AI_AUTOMATION.md): how the Texture Generator works.

## Font atlases

The **Font Atlas Editor** creates, inspects, edits, validates, repacks and
exports bitmap font atlases for Quake III Arena, Doom 3, OpenJK, Quake and
Quake II projects. It opens in a tab inside **Textures** so you can switch back
to **Browser** or **Texture Editor** without losing your place.

> [!NOTE]
> **Status: Partial.** Quake III and Doom 3 `.dat` (including multi-page
> atlases and 12 / 24 / 48 pt Doom 3 sets), OpenJK `.fontdat`, fixed 16×16
> `conchars` / `bigchars` grids, AngelCode BMFont `.fnt`, `.slopfont` projects,
> live previews, validation and CLI commands are implemented and tested on
> synthetic fixtures. Testing inside real commercial game engines remains open.

### Open the Font Atlas Editor

- On the **Textures** page header, choose **Font Editor** (or use **Tools** >
  **Textures** > **Font Atlas Editor** or Command Search <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>P</kbd>).
- In the **Textures** browser, right-click a font atlas (`.dat`, `.fontdat`,
  `.fnt`, `.slopfont`), a TrueType/OpenType font (`.ttf`, `.otf`), or a 16×16
  character sheet (`conchars`, `bigchars`) and choose **Edit in Font Atlas Editor**.
- Drop a loose `.slopfont`, `.fontdat`, `.fnt` or `fontImage_*.dat` file onto
  the window to open it directly with its companion atlas pages.

### Inspect and edit glyph bounds

The centre canvas displays the active atlas page with every glyph's UV
rectangle outlined:

- Click any glyph box (or pick a glyph in the **Character Map** tab below the
  canvas) to select it.
- Drag inside the selected box to move its UV crop, or drag any of its eight
  corner/edge handles to resize it in whole pixels.
- Hold <kbd>Shift</kbd> and drag on an imported sheet to carve a fresh UV box
  for the selected glyph.
- On the canvas, arrow keys nudge the selected glyph by 1 px
  (<kbd>Ctrl</kbd>+arrow by 4 px), <kbd>Shift</kbd>+arrow resizes it,
  <kbd>F</kbd> fits the page, <kbd>0</kbd> resets 1:1 zoom, and
  <kbd>+</kbd>/<kbd>-</kbd> zooms. Middle-drag or right-drag pans.
- Open the **View** popover in the header to switch channel inspection
  (**Composite RGBA**, **White on Dark**, **Alpha Channel Only**, **RGB
  Channels Only**), checkerboard transparency, pixel grid, glyph boxes and
  overlap highlights.

In the trailing sidebar's **Glyph** tab:

- The magnified preview at the top draws the selected glyph with orange
  baseline, blue ascender/descender and green origin/advance (`xSkip`) guides.
- **Atlas Rect & UVs** edits page index, `X/Y/W/H`, and offers **Auto-Fit
  Pixels** to tight-crop the UV rectangle to visible alpha pixels.
- **Metrics & Spacing** edits `xSkip`, `top`, `bottom`, `horizOffset`, `pitch`,
  `baseline` and per-glyph `shaderName` (with a live `31`-character counter for
  Quake III and Doom 3).
- **Batch & Repack** adjusts tracking (`ΔxSkip`) across all active glyphs, runs
  **Auto-Fit All Glyphs**, or repacks all glyphs cleanly into a new page size
  and padding.

### Live text preview

The **Live Text Preview** tab below the canvas renders your sample text using
the actual edited atlas pages and glyph metrics, outlining the selected glyph
in Slop Orange. Toggle **^0–^9 Colours** to test Quake III / Doom 3 colour
escape codes, toggle **Guides** to inspect baselines and advance boxes, and
switch scale (`1×`, `2×`, `3×`) or backdrop (**Dark**, **Light**, **Checker**).

### Generate atlases from TrueType or system fonts

Open the **Generate** tab in the sidebar:

1. Pick **System Font** (any installed family) or **TTF / OTF File** (browse
   for a `.ttf` or `.otf` file).
2. Choose point size, weight/style, smoothing, character set (**ASCII
   Printable**, **Extended Latin-1**, **Uppercase & Digits** or **Custom**),
   page size (`128`–`1024`), padding and **Auto multi-page packing** (for 48 pt
   Quake III / Doom 3 fonts that span several 256×256 pages).
3. Under **Appearance & Effects**, choose **White + Alpha (Q3A / Doom 3)** for
   engine-tintable HUD text, **Coloured RGBA**, or **White on Black**, and
   optionally enable **Outline stroke** or **Drop shadow**.
4. Choose **Generate Atlas** to bake the font into the editor (with full undo),
   or choose **Export Doom 3 Set (12 / 24 / 48 pt)…** / **Stage Doom 3 Set
   (12 / 24 / 48 pt)** to build all three standard Doom 3 sizes in one step.

### Validate, save, export and stage

- Check the health chip on the right of the header (**Ready** or error/warning
  count). Click it to open **Problems**, which checks for `shaderName` paths
  longer than 31 bytes, out-of-range or inverted UVs, overlapping glyphs,
  non-power-of-two pages, missing pages and zero advances. Clicking any issue
  jumps straight to the offending glyph and page.
- Choose **Save** (<kbd>Ctrl</kbd>+<kbd>S</kbd>) to keep a lossless `.slopfont`
  project with embedded PNG pages.
- In **Font & Export**, choose the page image format (**TGA**, **PNG**, **DDS**,
  **DDS DXT5**, **PCX**, **Quake LMP** or **QOI**), manage
  atlas pages (**Import Image…** or hand a page to **Texture Editor**), then
  choose **Export Bundle to Folder…** or **Stage Bundle in Package** to stage
  the metrics file and every companion atlas page together as one package undo
  step.

### Command line

The same font atlas services are available from the CLI:

```sh
slopstudio --cli asset font-generate --family "Segoe UI" --format q3-dat --size 24 --output ./out --json
slopstudio --cli asset font-generate --ttf ./myfont.ttf --doom3-set --output ./d3fonts --json
slopstudio --cli asset font-inspect ./out/fonts/fontImage_24.dat --preview ./specimen.png --json
slopstudio --cli asset font-validate ./out/fonts/fontImage_24.dat --strict --json
slopstudio --cli asset font-convert ./out/fonts/fontImage_24.dat --format bmfont --repack --page-size 512 --output ./bm --json
slopstudio --cli asset font-render ./out/fonts/fontImage_24.dat --text "^1HEALTH 100 ^7READY" --scale 2 --output ./hud.png --json
```

## Materials and shaders

The **Materials** page shows every texture, shader and material in a package
the way its game draws it, animated in real time, and lets you edit each one
as text or as a node graph. It covers Doom wall textures and flats, Quake WAD
textures, Quake II WAL textures, Quake III shaders and Doom 3 materials.

> [!NOTE]
> **Status: Partial.** Browsing, the live preview, checking, text and node
> editing and saving work and have automated tests on generated files, but
> they have not been proven on real game packages yet. The preview is drawn
> by SlopStudio itself and approximates each engine: see
> [What the preview leaves out](manual/materials.md#what-the-preview-leaves-out).

### Open materials

Choose **Materials** on the rail, or press <kbd>Ctrl</kbd>+<kbd>8</kbd>
(<kbd>Cmd</kbd> on macOS), with a package open:

- **File** > **Open Package…** opens a PAK, WAD, ZIP or PK3 file, and
  **File** > **Open Folder Package…** a game or mod folder.
- **Open Script** on the page, or dropping a `.shader` or `.mtr` file on the
  window, opens a loose script. Its images and Doom 3 tables come from the
  open package, so open the game's or mod's package first.

You can also jump here from other pages: right-click an image on
**Textures**, or a texture in the **Levels** texture list, and choose **Show
in Materials**. From **Textures** the library lists the materials that read
the image; from **Levels** it selects the material the map uses (Quake III
maps leave out the `textures/` folder, which is added for you).

The page header switches between **Materials** (the live preview, node graph
and script editor) and **Outline** (the parsed stage tree of a single
script). The page reads the package the first time you show it, with progress in
the strip at the top. **Cancel** beside the strip stops a long read and keeps
the library as it was last read; **Read Again** reads it. The foldable
**Library** sidebar on the left shows each material as a swatch (click its tab
to fold it away for full-width preview and editing):
a triangle marks animated materials, and an exclamation mark ones the game
would refuse to draw. **Show as List** switches to a compact list, and
**Animate Swatches** plays animated swatches while they are on screen.
**Library Options** sorts the library (as the game reads it, by name, engine,
script, problems first or most used in maps), sets the swatch size, and
shows or hides base game materials and shadowed definitions. The page keeps
these choices, the tab you were on, its panel sizes and your **Engine View**
choices for next time.

#### The game underneath

A mod or PWAD borrows from its game. When the selected game installation
(see [Add your game installations](manual/projects.md#add-your-game-installations))
is of the package's engine, its base
packages sit beneath the package: images, Doom 3 tables and Doom lumps come
from them too, a PWAD's textures merge with its IWAD's, and the game's own
materials are listed, marked **(base)** and read only. To change one, choose
**Override in Package** on its context menu or under **More**: the material
is copied into a script the game reads after its own
(`scripts/zz_slopstudio_overrides.shader`), where your copy wins. Save to stage
it into the package.

#### Game dialects (idTech 3 and idTech 4)

Quake III and Doom 3 derivatives each extend the script language with their own
keywords, surface types, guide templates and image rules, and drop a material
that uses an unknown keyword:

- **idTech 3**: Quake III Arena (ioquake3, OpenArena, Quake Live, Tremulous,
  Unvanquished), Quake III Arena 1.32, Return to Castle Wolfenstein,
  Wolfenstein: Enemy Territory, Raven idTech 3 (Jedi Knight II, Jedi Academy,
  Elite Force, Soldier of Fortune II), Ritual UberTools (Medal of Honor: Allied
  Assault, FAKK 2, Alice, Elite Force II), DarkPlaces / Xonotic and Call of
  Duty (2003).
- **idTech 4**: Doom 3 (1.3.1 / dhewm3), Doom 3 BFG / RBDOOM-3-BFG, Quake 4,
  Prey (2006), The Dark Mod, Enemy Territory: Quake Wars and Wolfenstein
  (2009).

The page works out each engine's game dialect from the scripts' keywords; to
choose it yourself, use **Library Options** > **idTech 3 Game** or **idTech 4
Game** (also under **Engine View** > **Game**). The choice also sets which of
two scripts defining one name wins (Quake III Arena 1.32 keeps the first), and
which image files resolve (for example `.dds` and Doom 3's precompressed
`dds/<stem>.dds` mirror tree for idTech 4, DarkPlaces and Call of Duty, or
`.tga`/`.jpg`/`.pcx`/`.bmp` only for Quake III 1.32 and Enemy Territory).
Quake 4 and Wolfenstein (2009) `guides/*.guide` templates and ET: Quake Wars
`template`/`useTemplate` declarations expand automatically across the package.

Type in the filter to search names, or use **Filter by Trait** beside the
search box to narrow the library to **Animated**, **Sky**, **Light**, **Fog**,
**Translucent**, **Guides** or **Problems**. The list updates after a short
pause and the open material stays open. Terms test what the material is, as in
the command line's `--where`:

| Term | Keeps |
| --- | --- |
| `animated=yes` | Materials that change over time |
| `engine=doom3` | One engine's materials (`doom`, `quake`, `quake2`, `quake3`, `doom3`) |
| `kind=implicit`, `kind=guide` | Implicit image materials or Quake 4 / Wolfenstein (2009) guide materials |
| `errors>0`, `rejected=yes` | Materials with problems, or ones the game would refuse |
| `surfaceparm=nolightmap`, `sky=yes` | Surface parameters and traits |
| `shadowed=yes` | Definitions another one with the same name overrides |
| `base=yes` | Materials from the game's base packages |

### Preview a material

Choose a material to see it drawn by its engine's rules: Quake III stages,
blending, waves, scrolling and deforms; Doom 3 lighting with a moving light;
Doom sector light and the colormap; Quake and Quake II liquids, skies and
animations. A material that animates plays by itself, unless **Reduce
motion** is on in Accessibility settings. While a newly chosen material's
images load, the preview says **Reading images** rather than showing the last
material.

- **Play** and **Pause** (<kbd>Space</kbd> in the preview), **Restart**, the
  speed menu and the time bar control the clock. <kbd>,</kbd> and
  <kbd>.</kbd> step a tenth of a second.
- The shape menu draws the material on a wall, floor, cube, sphere,
  cylinder or the inside of a room (used for skies and fog); your shape and
  playback speed are kept between sessions.
- The **Channel** menu switches the preview between **Final**, **Diffuse**,
  **Normals**, **Specular**, **Alpha**, **Unlit** and **UV Grid** so you can
  inspect individual maps, tangent normals, alpha channels and UV tiling.
- The **Stages** menu isolates one stage (**Solo Stage**) or draws stages in
  order up to a point (**Up to Stage**); an indicator chip appears in the
  preview while an inspection channel or stage solo is active.
- Drag to turn the shape, <kbd>Shift</kbd>+drag (or drag with the right button)
  to move the light, and scroll to zoom. The arrow keys orbit,
  <kbd>Shift</kbd>+<kbd>Left</kbd> / <kbd>Right</kbd> rotate the light,
  <kbd>+</kbd> and <kbd>-</kbd> zoom, and <kbd>R</kbd>, <kbd>Home</kbd>,
  <kbd>0</kbd>, a left double-click or **Engine View** > **Reset Camera** reset
  the view.
- **Engine View** holds the game's own drawing choices: overbright and
  lightmap brightness for Quake III, sector light, distance shading, fake
  contrast and Boom wrapping for Doom, the renderer and light style for
  Quake, intensity for Quake II, and the interaction style, light and
  ambient light for Doom 3. Use the layout button beside it to dock the preview
  beside the editors instead of above them.
- In the node property panel, colour swatches open a non-blocking colour picker
  popover for live RGB edits (with **System…** available for your OS picker).
- **Engine View** > **Preview Settings** sets everything else as you watch:
  tiling, field of view, a face-on view, the background, the Quake III entity
  colour and light grid, Doom's extra light, Quake's lightmap level, the sky
  that sky surfaces show, and for Doom 3 / idTech 4 the light's radius, angle
  and orbit time, the sound level (also driving `soundMap` stages), **Frob
  highlight (`parm11 = 1`)** for The Dark Mod, and the shader parms and
  globals that drive expressions.

In **Levels**, **View** > **Camera Display** > **Animate Materials in Camera**
plays scrolling, pulsing and animated materials on the camera's faces the same
way; the choice is kept, and **Reduce motion** keeps the faces still. The
camera's still images are the ones this page shows: read over the selected
game installation's base packages and for the game chosen here, so change
either and Levels reads its faces again. A shader that game throws away keeps
its editor image in Levels, and the Levels **Details** button says why.

On an idTech4 map (Doom 3, Quake 4, Prey or The Dark Mod; Partial, and
untested on real game data) Levels reads the material decls in
`materials/*.mtr` of the package and of an idTech4 installation's base
packages, the way the game does: the files in sorted order, a file the package
holds replacing the game's file of that name, and the first decl of a name
winning. A face shows the material's `qer_editorimage`, else its diffuse map,
else its first stage image, and a name no decl defines shows the image of its
own name. `textures/common/` and `textures/editor/` materials count as the
engine's when nothing defines them. With **Package Textures** on, the Levels
texture list offers every material decl under `textures/` and every image no
decl defines by the full name maps write, leaving out companion maps such as
`_local`, `_h`, `_s` and `_d`. Placed models' materials, an MD5 mesh's shaders
included, are read the same way.

Videos on `videoMap` stages play from their RoQ files, looping in Quake III
and, in Doom 3, unless the stage says `loop`, holding the last frame. Doom 3's
heat haze stages ripple whatever is drawn behind them by their normal map, as
the game's heat haze programs do, and its shiny glass and metal stages
(`bumpyEnvironment`) reflect their environment cube map. As in Doom 3, a
material with only a bump map is lit as if white, translucent materials take
the light too, and a surface whose stages are all switched off by their
conditions is not drawn at all.

When the game would refuse a material, the preview shows what it draws
instead (Quake III's default shader, for example) and says why under the
picture. Turn off **Show What the Engine Draws Instead** to see the stages
anyway.

The preview and the swatches draw with your graphics card, through the 3D
renderer chosen in **Settings** > **Appearance and Language** > **3D
Rendering**. If neither OpenGL nor Vulkan works, the preview says why; see
[3D views stay empty](manual/troubleshooting.md#3d-views-stay-empty).

### Edit as nodes

The **Nodes** tab shows the material as a graph: images and coordinate,
colour and geometry nodes feed stages, which feed the material in draw order.
Select a node to edit its properties beside the graph.

- **Add Node** adds a stage, a coordinate change, a colour or alpha
  generator, a deform or a surface setting. Some need a stage: select the
  stage, or a node inside it, first.
- <kbd>Delete</kbd> removes the selected node, and
  <kbd>Alt</kbd>+<kbd>Up</kbd> or <kbd>Alt</kbd>+<kbd>Down</kbd> moves a stage
  or texture modifier earlier or later.
- The arrow keys follow the wires from node to node; <kbd>Enter</kbd> moves to
  the node's properties, and <kbd>S</kbd> on a stage node solos that stage in
  the preview (marking it with a **SOLO** or **UP TO** badge and dimming other
  stages). Right-click for more, such as **Solo Stage in Preview**, **Preview
  Up to This Stage**, wrapping a Doom 3 expression in an operator or a table
  lookup, wrapping a Doom 3 image in an image function (including `downsize`,
  `bias`, `desaturate`, `combinealpha` and `alpha`), expanding a `diffusemap`
  shorthand into a full stage, or **Expand Guide Inline** to turn a Quake 4 or
  Wolfenstein (2009) guide instance into an editable material block.
- Colour properties show an inline swatch button that opens a colour picker,
  and Doom 3 expression fields display their live evaluated value at the
  current preview time, parms and sound level.
- The graph lays itself out so nodes never overlap; drag nodes where you like,
  and **Reset Layout** on the context menu puts them back. **Fit Graph**
  (<kbd>F</kbd> or <kbd>Ctrl</kbd>+<kbd>0</kbd>) keeps node text readable,
  centring on the selected node when the whole graph would be too small;
  **Show Whole Graph** (<kbd>Shift</kbd>+<kbd>F</kbd>) fits everything.
- After you remove a node, the node that fed it is selected; after you add
  one, the new node is.
- In the properties, the mouse wheel scrolls the panel; it changes a choice
  or number only when that control has focus. Holding <kbd>Up</kbd> or
  <kbd>Down</kbd> in a number field is one edit and one undo step.
- Quake III allows four texture modifiers per stage, so a fifth cannot be
  added. A Doom **Animated range** runs from the material to the last picture
  of the same name, and a range of one picture is refused, because Boom stops
  at start-up on one.

Every node edit is a change to the text, so <kbd>Ctrl</kbd>+<kbd>Z</kbd>
undoes it from either tab. The material node's **Name** renames the material;
**More** and the library's context menu also offer **Rename Material**,
**Duplicate Material** (a renamed copy after it) and **Delete Material**.
A name the game would read as several words (a space, a brace or quote, or in
Doom 3 punctuation such as `-` or a word like `table`) is refused.
Maps and models name materials, so a renamed one needs its new name there
too: **Maps** shows where it is used.

### Edit as text

The **Text** tab shows the whole script with highlighting. As you type, the
preview, the graph, **Images** and **Problems** follow, and problems are
underlined where they are. A mistake inside one material affects only that
material, never the ones after it in the file. Switching to another script
and back keeps each one's undo history and place. For games without material
scripts the text is the form their tools use:

| Game | Text | Saved as |
| --- | --- | --- |
| Doom (Boom) | Animation and switch tables in SWANTBLS form | `ANIMATED` and `SWITCHES` lumps |
| Doom (ZDoom ports) | `ANIMDEFS` | The `ANIMDEFS` lump or file |
| Quake II | The WAL header as `.wal_json` | The WAL's header, pixels untouched |
| Quake | None: the name sets animation (`+0`), liquids (`*`) and skies | Read only |

<kbd>Ctrl</kbd>+<kbd>F</kbd> finds text and <kbd>Ctrl</kbd>+<kbd>H</kbd>
replaces it; a one-line keyword reference bar beneath the editor explains the
keyword under the cursor, and <kbd>Ctrl</kbd>+<kbd>Space</kbd> completes
keywords of the material's engine and game dialect, surface parameters, blend
factors, loaded tables, guide templates and image paths (including
`dds/`-mirrored textures).

**New Material** starts a Quake III / idTech 3 or Doom 3 / idTech 4 material
from a template, including game-specific templates for Raven, UberTools,
DarkPlaces, Doom 3 BFG, Quake 4, Prey, The Dark Mod, ET: Quake Wars and
Wolfenstein (2009).

### Check and save

**Problems** lists what the game would warn about or refuse, with the line;
**Whole Package** lists the problems of every material, and Enter goes to
the material and the line. **Images** lists every image the material reads
and where it was found; right-click one to show it in Textures, open it in the
Texture Editor, show it on the Packages page or copy its path. **Details**
sums the material up with the other materials that share its images.

#### Where a material is used

**Maps** lists every map in the package that uses the material and how
often: `.map` sources, compiled Quake, Quake II and Quake III-family maps, and
Doom and UDMF maps. Press <kbd>Enter</kbd> on a map to open it in **Levels**
with the material's faces selected; compiled maps are shown on the
**Packages** page instead. The maps are read the first time the tab opens,
with a ring beside the status bar's **Activity** button while they are read;
**Read Maps Again** reads them after they change. Only the package's own maps
are read, not the base game's.

**Save**, **Revert**, **New Material** and **More** sit beside the editor
tabs, so they are there whichever tab you are on.

**Save** (<kbd>Ctrl</kbd>+<kbd>S</kbd> on the page) writes a loose script in
place. For a script, lump or WAL inside the open package it stages the
change, which you review and save with the package on the **Packages** page.
**More** > **Save All** (<kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>S</kbd>) saves
every text you changed, including ones you moved away from; **More** >
**Unsaved Texts** lists those, to show or discard each one. **Revert** goes
back to the saved text; Undo brings your edits back. A script is saved as it
was written: its line endings (CRLF or LF), Latin-1 or UTF-8, and a UTF-8
byte order mark stay as they were.

A value typed into a property or node (an image path, a sky box, a fog
colour) goes into the script as one line of its directive. A value holding a
brace, a comment (`//` or `/*`), a line break or an unclosed quote would
change the script around it, so it is refused with the reason. A Doom 3
expression or image program nested more than 64 levels deep, or with more
than 256 operators in a row, is not read: the material is marked as
defaulted, and **Problems** says why.

Your edits belong to the package you made them in: they are never saved into
another package, so open that package again to save them. If a script
changes in the package while you edit it, your edits stay and **Problems**
says that saving replaces the newer version. A loose script saved from the
**Code** page, or by another program, after it was read here is read again
when you have not edited it here; with edits of your own, **Save** asks
first: **Overwrite** replaces the newer file, **Reload** shows the file as it
is now (Undo brings your edits back), and **Cancel**, the default, keeps both.
**More** > **Open Script in Code** with unsaved edits here asks to **Save and
Open** or **Discard and Open** first, so Code never shows an older text than
the one on screen. Closing the studio, opening or
closing a package, or opening another script asks what to do with unsaved
material edits: **Save All**, **Discard Edits** or **Cancel**.

**More** also copies the material's name or preview picture, writes the
preview, or a sheet of animation frames, to a PNG, opens a script that is a
file in **Code**, and shows a script on the **Packages** page. Exports run in
the background with progress and **Cancel**, at the preview's full
resolution; a sheet stays within 8192 pixels a side, with smaller frames
when needed, and says so.

### What the preview leaves out

- It draws a single shape without a map: no real lightmaps, no bump-mapped
  map geometry, and Doom 3 materials only with the default interaction.
- Doom 3 programs other than heat haze and `bumpyEnvironment` draw the
  stage's image plainly, and those two are approximations.
- Keywords that act on a whole map (fog, sun, light grid, distance culling),
  Jedi Knight's surface sprites and its glow are read and named under the
  picture, not drawn.
- The Levels camera plays animated materials only with **View** >
  **Camera Display** > **Animate Materials in Camera** on, as a face-on frame
  of each material, and not for Doom maps.

### Command-line equivalents

```sh
slopstudio --cli material list ./baseq3 --where "animated=yes" --json
slopstudio --cli material validate ./mymod --base ./baseq3
slopstudio --cli material render ./baseq3 --material textures/sfx/fire_ctfblue --frames 8 --fps 10 --output fire.png
slopstudio --cli material usage ./mymod --unused
slopstudio --cli material inspect ./scripts/jk.shader --dialect jediknight
slopstudio --cli material override ./mymod --base ./baseq3 --material textures/base_wall/basewall01
```

`material render` draws with the same renderer; add `--renderer opengl` or
`--renderer vulkan` to choose one for that run.

<details>
<summary>All material commands</summary>

| Task | Command |
| --- | --- |
| List the materials in a package or script | `material list` |
| Show one material, its images and problems | `material inspect` |
| Check materials the way the game loads them | `material validate` |
| Draw a material, or an animation sheet, to PNG | `material render` |
| Print the node graph, or apply node edits | `material graph` |
| Apply text edits to a script | `material edit` |
| List templates, start a material from one | `material templates`, `material new` |
| Compile Doom animation and switch tables | `material doom-tables` |
| Show or rewrite a Quake II WAL header | `material wal` |
| List the maps that use a material, or the unused ones | `material usage` |
| Rename, copy or remove a material in a script | `material edit --rename`, `--duplicate`, `--remove` |
| Copy a base game material into your package | `material override` |
| Read with the game's packages beneath, as one game | `--base`, `--include-base`, `--dialect` |

##### Options for every material command

Every command except `templates` and `new` reads a **source**: a package,
folder or WAD, or a loose `.shader` or `.mtr` script, given first or with
`--input`.

| Option | What it does |
| --- | --- |
| `--package <path>` | The folder or package a loose script's images and tables come from |
| `--base <paths>` | The game's own packages beneath the source, lowest first. Separate several with `;` on Windows (quote the value in PowerShell) and `:` on macOS and Linux |
| `--dialect <id>` | `auto`, `quake3`, `quake3-1.32`, `rtcw`, `et`, `jediknight`, `ubertools`, `darkplaces`, `cod1`, `doom3`, `doom3-bfg`, `quake4`, `prey`, `darkmod`, `etqw` or `wolf2009`: which game reads the idTech 3 or idTech 4 scripts |
| `--material <name>` | The material; leave it out when the source defines only one |
| `--engine <id>` | `doom`, `quake`, `quake2`, `quake3` or `doom3` |
| `--palette <id>` | `auto`, `quake`, `quake2`, `doom`, `heretic`, `hexen` or `generic`, for paletted images when the package has none |
| `--no-implicit` | Leave out images no script names |
| `--json` | A JSON report instead of text |

| Command | Its own options |
| --- | --- |
| `list` | `--where <query>`, `--limit N`, `--include-base` |
| `inspect` | `--show-source`, `--no-images`, `--sky <name>`, `--developer-default` |
| `validate` | `--strict` (fail on warnings), `--no-images`, `--where`, `--include-base`, `--sky`, `--developer-default` |
| `render` | `--output <png>` or `--dry-run`, `--overwrite`, `--renderer`; inspection `--channel <final\|diffuse\|normal\|specular\|alpha\|unlit\|uv>`, `--solo-stage N`, `--up-to-stage N` (1-based); framing `--shape`, `--size WxH`, `--time`, `--yaw`, `--pitch`, `--zoom`, `--fov`, `--orthographic`, `--tiling`, `--swatch`; sheets `--frames`, `--fps` or `--cycle`, `--columns`; lighting as in **Preview Settings** (`--lightmap`, `--flat-lightmap`, `--no-overbright`, `--context`, `--grid-ambient`, `--grid-directed`, `--entity-color`, `--doom-light`, `--doom-extralight`, `--no-doom-distance`, `--no-fake-contrast`, `--boom-wrapping`, `--quake-renderer`, `--quake-style`, `--quake-lightmap`, `--alternate`, `--quake2-intensity`, `--light-color`, `--light-angle`, `--light-radius`, `--orbit-seconds`, `--ambient`, `--no-specular`, `--doom3-shading`, `--parms`, `--globals`, `--sound`, `--seed`, `--sky`); `--filter`, `--background`, `--no-checker`, `--editor-image`, `--ignore-rejection`, `--developer-default` |
| `graph` | `--edits <json>`, `--output` or `--dry-run`, `--overwrite`, `--text-kind` |
| `edit` | `--edits <json>` or `--rename`, `--duplicate`, `--remove`; `--script <path>`, `--output` or `--dry-run`, `--overwrite`, `--strict` |
| `templates` | `--engine` |
| `new` | `--template`, `--name`, `--image`, `--output`, `--append`, `--overwrite`, `--dry-run` |
| `doom-tables` | `--output-dir`, `--base`, `--overwrite`, `--dry-run`; reads SWANTBLS text from a `.txt` or `.dat` file |
| `wal` | `--material` (in a package), `--metadata <wal_json>`, `--output`, `--overwrite`, `--dry-run` |
| `usage` | `--unused`, `--where`, `--limit`, `--include-base` (also read the base game's maps) |
| `override` | `--base` (required), `--output-dir`, `--overwrite`, `--dry-run` |

Exit codes: 0 done, 1 failed (or the output exists without `--overwrite`),
2 usage error, 3 not found, 4 validation failed, 5 no 3D renderer could start.

</details>

#### Material edit files

`material edit --edits` and `material graph --edits` read a JSON array of up
to 256 edits, applied in order. Unknown fields, and fields of the wrong type,
are refused. Nothing is written until every edit applies; use `--dry-run` to
see the result.

**Text edits** (`material edit`). Each edit has an `op`:

| `op` | What it does | Fields it reads |
| --- | --- | --- |
| `set` | Replaces a directive's arguments, or adds the directive when it is missing | `stage`, `directive` or `keyword`, `arguments` |
| `add` | Inserts a directive | `stage`, `keyword`, `arguments`, `position` |
| `remove` | Removes a directive | `stage`, `directive` or `keyword` |
| `move` | Moves a directive within its block | `stage`, `directive`, `position` |
| `add-stage` | Inserts a stage; `text` holds its directives, one per line, without braces | `text`, `position` |
| `remove-stage` | Removes a stage | `stage` |
| `move-stage` | Moves a stage to `position` | `stage`, `position` |
| `replace-definition` | Replaces the whole definition, name to closing brace | `text` |
| `add-definition` | Adds a definition to the end of the script | `text` |
| `remove-definition` | Removes the definition | |
| `rename` | Renames the material to `text` | `text` |
| `duplicate` | Adds a copy named `text` right after it | `text` |

`material` names the material (default: `--material`). `stage`, `directive`
and `position` count from 1, as the page does; leave `stage` out to address
the material's global block, and `position` out to append. `keyword`,
`arguments` and `text` are strings, so give `"arguments": "GL_ONE GL_ONE"`,
not an array.

```json
[
  {"op": "set", "material": "textures/mymod/glow", "stage": 1, "keyword": "blendFunc", "arguments": "GL_ONE GL_ONE"},
  {"op": "add", "material": "textures/mymod/glow", "keyword": "surfaceparm", "arguments": "nolightmap", "position": 1},
  {"op": "add-stage", "material": "textures/mymod/glow", "text": "map $lightmap\nblendFunc filter"}
]
```

**Graph edits** (`material graph`). Each edit has an `edit` kind (default
`set`; `op` is accepted in its place):

| `edit` | What it does | Fields it reads |
| --- | --- | --- |
| `set` | Sets a node's property | `node`, `property`, `value` |
| `add` | Adds a node from a template; templates that need a stage take `node` `stage/N` | `template`, `node` |
| `remove` | Removes a node | `node` |
| `move` | Moves a stage or tcMod one step: `step` -1 earlier, 1 later (default 1) | `node`, `step` |
| `wrap` | Doom 3: puts an operator (`value`, such as `multiply`) above an expression node, or an image function above an image | `node`, `value` |
| `unwrap` | Doom 3: replaces an operator node by its first operand | `node` |
| `expand` | Doom 3: turns a `diffusemap`, `bumpmap` or `specularmap` line into a stage block | `node` |
| `expand-guide` | Quake 4 / Wolfenstein (2009): replaces a `guide` material line with its expanded block | `node`, optional `value` |
| `rename` | Renames the material to `value` (setting the `material` node's `name` does the same) | `value` |

Node ids, property ids and template ids come from
`material graph <source> --material <name> --json`: `graph.nodes[].id`
(`material`, `stage/0`, `stage/0/tcmod/0`, `stage/0/rgbgen`, `flags` for a
Quake II texture), each node's `properties[].id`, and `nodeTemplates[].id`.
Node ids count stages from 0, unlike text edits. `value` may be a string,
number or `true`/`false`.

```json
[
  {"edit": "set", "node": "stage/0/rgbgen", "property": "frequency", "value": 2},
  {"edit": "move", "node": "stage/1", "step": -1}
]
```

For a Doom texture choose the text with `--text-kind swantbls` or `animdefs`;
for a Quake II texture the text is `wal-json`, and writing it to a `.wal` file
rewrites that WAL's header (flags, contents, value, next frame).

See the [command-line reference](manual/cli.md) for the shared options and exit
codes.

## Visual effects

The **Effects** page previews and edits visual effects scripts in real-time 3D
and lets you switch seamlessly between an interactive **Node Graph**, a
multi-stage **Timeline** and the live **Script** text. It covers Doom 3
`.fx` and `.prt` declarations, Quake 4 BSE (`effects/*.fx`), Raven idTech 3
`.efx` (Jedi Knight II, Jedi Academy / OpenJK, Soldier of Fortune II, Elite
Force), Call of Duty `.efx`, and later idTech 3 `.particle` systems
(Tremulous, Unvanquished).

> [!NOTE]
> **Status: Partial.** Real-time 3D GPU playback, the stage timeline, node-graph
> and script editing, cross-system conversion and the `fx` command-line tools
> have automated tests on generated scripts and packages, but have not yet been
> proven against full retail game archives.

### Open or create an effect

Choose **Effects** on the mode rail, or press <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>E</kbd>:

- **Built-in Showcase & Templates** appear immediately in the **Effects
  Library** on the left so you can preview and experiment in 3D before opening
  any game package.
- **New Effect** starts a fresh effect from a Doom 3 FX, Doom 3 Particle,
  Quake 4 BSE, Raven EFX, Call of Duty EFX or idTech 3 Particle template.
- **Open Script** (or dropping a `.fx`, `.efx`, `.particle` or `particles/*.prt`
  file onto the window) opens a loose script.
- When a package or folder package is open, **Effects Library** automatically
  scans its scripts over any configured base packages; base effects appear
  read-only and offer **Override in Package**.

### Real-time 3D playback

The 3D viewport runs on SlopStudio's GPU renderer (Vulkan or OpenGL) on a
background lane so playback never blocks editing:

- **Orbit**: drag with the left mouse button (or use arrow keys when focused).
- **Pan**: hold <kbd>Shift</kbd> and drag, drag with the middle mouse button, or
  press <kbd>Shift</kbd>+arrow keys when focused.
- **Zoom**: scroll the mouse wheel (or press <kbd>+</kbd> / <kbd>-</kbd>).
- **Reset camera**: double-click the viewport or press <kbd>R</kbd>,
  <kbd>Home</kbd> or <kbd>0</kbd>.
- **Play / Pause** (<kbd>Space</kbd>), **Step** (<kbd>,</kbd> and
  <kbd>.</kbd> step a tenth of a second), **Restart**, **Loop** and the
  **Speed** selector (`0.25×` to `2×`) control playback. When **Reduce motion**
  is enabled in Accessibility settings, effects do not auto-play and camera
  shake is suppressed.
- **Emitter motion** moves the emitter along **Stationary Origin**, **Projectile
  Flight**, **Orbital Sweep** or **Bouncing Arc** so you can inspect trails,
  velocity tails and locked-vs-world particles in motion.
- **Stage backdrop** switches between **Studio Grid Floor**, **Floor + Impact
  Wall**, **Scale Pedestal** and **Dark Void**; active dynamic lights illuminate
  the floor, wall and 3D debris in real time.
- **Bounds & Gizmos** draws 3D bounding boxes, dynamic light radius rings and
  sound trigger ripples. **Export** writes the current 3D frame or a
  multi-frame animation contact sheet to PNG.

### Interactive timeline

Below the 3D viewport, the **Timeline** lists every stage's start delay and
duration across the effect cycle:

- Click or drag the ruler to scrub to any exact moment in 3D.
- Click a stage bar to select it in the **Node Graph** and **Properties**.
- Drag a bar horizontally to shift its **delay**, or drag its right handle to
  adjust its **duration** in real time.
- Click **S** to solo a single stage in 3D, or **M** to mute it.

### Node graph and script editing

Both editors operate on one script text:

- **Node Graph** displays **Appearance**, **Emission & Shape**, **Motion &
  Physics**, **Size Curve** (with inline curve preview), **Colour & Alpha**
  (with inline RGBA gradient ramp) and **Event** modules wired into each
  **Stage** node and into the **Effect Output** node. Right-click or click
  **Add Stage** to insert particles, oriented shockwave rings, velocity tails,
  energy beams, motion trails, 3D cylinders, branching electricity arcs, dynamic
  lights, surface decals, 3D models/debris, sound cues, camera shakes, screen
  flashes or sub-effects.
- **Properties** edits every parameter of the selected node live, including
  clickable colour pickers and **Open in Materials Studio** handoffs.
- **Script** provides syntax-highlighted editing, **Format**, **Convert System**
  (to translate effects between Doom 3 FX/PRT, Quake 4 BSE, Raven EFX, CoD EFX
  and idTech 3 Particle syntax), **Save / Stage** and **Open in Code**.
- **Assets** lists every referenced material, model, sound and sub-effect with
  package resolution status, and **Problems** lists live diagnostics.

## Models

The **Models** page previews the models in a package and leads to three
editors: the **Mesh Editor** for geometry, UVs, frames, tags and skeletal
models, **Design Prop** for building simple props from primitives, and
**Assemble** for linking models at their tags.

These editors open as tabs within **Models**. Use **Browser** to return to the
asset list; switching tabs or studio pages keeps your current work open.

> [!NOTE]
> **Status: Partial.** Models from Doom source ports to the Doom 3 family
> open and preview, and MDL, MD2, MD3, MD5, IQM, ASE and OBJ can be edited and
> exported. Everything has automated tests, but the decoders have only been
> tested against files built by those tests, not real game files, and the
> modeller's [release checklist](MODELLER_RELEASE.md) is not met yet.

### Preview models

Choose **Models** on the rail, or press <kbd>Ctrl</kbd>+<kbd>3</kbd>
(<kbd>Cmd</kbd> on macOS). The **Models** sidebar lists the models in the open
package, so open a package or a folder first (see [Packages](manual/packages.md));
**Go to File** (<kbd>Ctrl</kbd>+<kbd>P</kbd>) opens a loose model's folder and
selects it. The filter accepts words and terms such as `ext=md5mesh size>64kb`.

Select a model to load it in the background; **Cancel Preview** stops a slow
one. The viewport draws with your graphics card through OpenGL or Vulkan
(**Settings** > **Appearance and Language** > **3D Rendering**; see
[3D views stay empty](manual/troubleshooting.md#3d-views-stay-empty) if it says it
cannot draw):

- Choose **Textured**, **Flat shaded** or **Wireframe**, and tick **Grid**,
  **Axes**, **Edges** or **Cull** (turn backface culling off for single-sided
  models such as flags). Click an axis on the **3D Orientation Gizmo** in the
  upper corner to snap the camera to that axis.
- The view orbits, pans and zooms with the controls of your modeller profile
  (see [Choose your controls](manual/models.md#choose-your-controls)); hover over the view to
  see them. With the viewport focused, arrow keys orbit, <kbd>Shift</kbd>+arrow
  keys pan, <kbd>+</kbd> and <kbd>-</kbd> zoom, <kbd>Home</kbd> frames the model
  and <kbd>0</kbd> resets the view.
- Pick an animation from the list, then **Play** or <kbd>Space</kbd>.
  <kbd>Page Up</kbd> and <kbd>Page Down</kbd> step through frames, and the fps
  box sets the preview speed without changing the file.

The sidebar on the other side has four pages: **Summary** lists frames,
surfaces, tags, vertex and triangle counts, animations and skin paths;
**Skin** changes the preview's materials; **Metadata** shows header fields and
raw details; and **Skeleton** lists the joints, skeletal clips and companion
files of skeletal models. On narrower windows the **Models** browser sidebar
folds automatically to its tab strip so the 3D viewport keeps room.

When the **Mesh Editor** is open as a tab inside **Models**, its menus sit in
a compact **Menu** button on the editor header, the **Outliner** includes a
collapsible **Scene** tree (surfaces, frames, tags, collision and joints) above
components, and **Assemble** groups its actions into **Open**, **Save**,
**Bake & Export** and **Publish** menus beside a foldable **Part** / **Options**
sidebar.

### Supported formats

| Games | Formats | Edit and write |
| --- | --- | --- |
| Doom source ports (GZDoom, Zandronum, Eternity) | KVX voxels, plus MD2 and MD3 through MODELDEF | MD2, MD3 |
| Quake, Hexen II, Quake II, Heretic II | Quake MDL, Hexen II MDL, MD2, Heretic II FM | MDL, MD2 |
| Half-Life and its mods | Half-Life MDL, with its texture and sequence files | Read only |
| Quake III Arena, Team Arena, Elite Force, Darkplaces | MD3, MDR, IQM | MD3, IQM |
| Return to Castle Wolfenstein, Enemy Territory | MDC, MDS, MDM with its MDX | MDS (Return to Castle Wolfenstein skeletons), or MD3, which both games load |
| Jedi Outcast, Jedi Academy, Soldier of Fortune II | Ghoul 2 GLM with its GLA | Export as MD3 |
| Doom 3, Quake 4, Prey, Quake Wars, The Dark Mod | MD5 mesh and animation, LightWave LWO, ASE | MD5 mesh, MD5 animation, ASE |
| Any modeller | Wavefront OBJ, glTF 2.0 (`.gltf`, `.glb`) | OBJ (one frame); glTF is read only |

Some models need other files to be complete. SlopStudio looks for them in the
same package, or in the folder of a loose file and the folders above it:

- An MDM needs its MDX, and a GLM its GLA. Without them the model cannot be
  posed and does not open; the message says where it looked.
- An MD5 mesh picks up every `.md5anim` beside it, and the animations a Doom 3
  `.def` file declares for it, under their declared names.
- A Half-Life model reads `<name>T.mdl` for textures and `<name>01.mdl` onwards
  for animation. Missing ones are named in a warning.

Jedi Outcast player models on the Jedi Academy skeleton are refused:
Jedi Academy remaps them with a table SlopStudio cannot include for licensing
reasons, so open them with the Jedi Outcast `_humanoid.gla`.

<details>
<summary>Every format, with what it keeps</summary>

Run `slopstudio --cli model formats` for the same list with its notes. The
[native formats record](MODEL_FORMATS.md) and the
[support matrix](SUPPORT_MATRIX.md) have the detail.

| Format | Extension | Kept on reading |
| --- | --- | --- |
| Quake MDL | `.mdl` | Every pose, frame groups and timing, indexed skins and skin groups, header fields |
| Hexen II MDL | `.mdl` | Poses, frame groups, skins, separate texture coordinates, model flags |
| Quake II MD2 | `.md2` | Every pose, skin names and skin size |
| Heretic II FM | `.fm` | Frames, skins, mesh nodes as surfaces |
| Quake III MD3 | `.md3` | Surfaces, shaders, every frame and tag |
| MDC | `.mdc` | Base and compressed frames, tags, shaders |
| MDS | `.mds` | Bones, weights, frames, tags |
| MDM and MDX | `.mdm`, `.mdx` | Surfaces and weights; bones and frames |
| MDR | `.mdr` | Bone matrices for every frame, the first level of detail, tags |
| Ghoul 2 | `.glm`, `.gla` | Surfaces and their hierarchy, bolts as tags, weights; the skeleton and frames |
| Inter-Quake Model | `.iqm` | Meshes, joints, weights, animations |
| MD5 | `.md5mesh`, `.md5anim` | Joints, meshes, weights, shaders; hierarchy, bounds and frames |
| LightWave | `.lwo` | The first layer: points, polygons, UV maps, surface names |
| ASCII Scene Export | `.ase` | Objects, materials, mapping |
| Half-Life MDL | `.mdl` | Bones, sequences, body parts, embedded textures, attachments |
| KVX | `.kvx` | The first mip level, as coloured faces |
| Wavefront OBJ | `.obj` | Polygons, UVs, normals, smoothing groups, `usemtl` paths |
| glTF 2.0 | `.gltf`, `.glb` | Meshes, node transforms, skins, animations, morph targets, base colour image names |

</details>

### Skins in the preview

Skins come from the open package: the path the model names, then the same name
with a `.pcx`, `.tga`, `.jpg`, `.png`, `.wal` or `.lmp` extension. MDL,
Half-Life and KVX models carry their own skins or colours. Indexed skins use
the palette chosen on the **Textures** page (see
[Textures and sprites](manual/textures.md#choose-a-palette)).

The **Skin** page changes the preview only: choose a **Preview surface**,
**Material slot**, **MDL skin** or **Skin member**, apply a package `.skin`
file with **Skin File…**, or **Reset**. To change what a model really uses,
edit its materials in the Mesh Editor.

#### Follow a surface to its material

Quake III surfaces name shaders and Doom 3 surfaces name materials, which are
often not the name of any image. **Show in Materials** (on the **Skin** page,
in the Mesh Editor's **Surface** page and in **Design Prop**'s **Surface** tab)
opens the surface's shader or material on the **Materials** page, where you can
edit its stages, blend modes and maps; the image extension a model stores is
ignored, as the game ignores it. When no script declares the name, the studio
shows the image of that name on the **Textures** page instead and says so.
**Show Image** always opens the image. Both need the package that holds the
material to be open.

### Skeletal models

MD5, IQM, MDS, MDM, MDR, Ghoul 2 and Half-Life models animate through joints.
SlopStudio poses every skeletal animation into ordinary frames, so you can
preview, edit and export them like any other model, and the skeleton is kept
alongside:

- The **Skeleton** page lists the joints as a tree and the skeletal clips.
- Edit the bind pose and the vertices you move are re-bound to their joints.
  The bind pose is the frame named `bindpose`, or the first frame when a
  format's first frame is already the bind pose; edits in other frames are not
  re-bound.
- Mesh, UV, surface and frame edits keep each vertex's weights from the vertex
  it came from, never from where it ends up:
  - Cuts such as **Loop Cut**, **Subdivide** and **Bisect** interpolate the
    weights of the edge they split.
  - Copies made by **Extrude**, **Inset** or **Solidify** keep their source's
    joints, even next to another part, and turn with them.
  - **Merge** and **Weld by Distance** give merged vertices the equal blend of
    their weights; with **Preserve Seams** on, differently weighted vertices
    are not welded.
  - Separated or joined surfaces keep their own weights.
  - **Symmetrize** asks for each left and right joint pair (**Detect Pairs**
    fills them from the joint names).
  - **Add Primitive** on a skinned surface asks how the new vertices follow the
    skeleton: rigidly to a joint or to the nearest bones (optionally as a
    surface of its own), or as a new unskinned surface. **Repeat Last** asks
    again.
  - Interpolated vertices can end up with more joints than the surface had;
    the status line counts them, and **Reduce and normalise weights** limits
    them before exporting to a format with a lower limit.

  The status line names interpolated, mirrored, rebound, merged and bound
  weights. An edit that cannot say where a skinned vertex came from is refused.
  See [Skin weights through mesh edits](MODEL_SKIN_PROVENANCE.md) and the
  [tool-by-tool table](MODEL_SKINNING.md#weights-through-other-tools).
- While a surface is skinned, **Duplicate Frame**, **Delete Frame** and **Copy
  Full Pose** are disabled on the bind frame and on frames baked from a
  skeletal clip, and **Insert In-between Frames** between two such frames;
  their tooltip says why. Use **Skeleton** > **Edit Skeletal Animation** to
  resize, copy or interpolate clip poses instead. On frames you edited
  independently they work as usual, and the other frames keep their clips.
  Once every surface is unbound they work on every frame.
- **Save** keeps the skeleton in the `.mesh.json` source.
- Export as MD5 or IQM to keep the joints, as **RTCW Skeletal Model (MDS)…**
  for Return to Castle Wolfenstein (its bones must keep their lengths, as the
  game's do), or as MD3, MD2 or MDL to bake the animation into frames.

The Mesh Editor holds at most 1,024 frames and 1,048,576 frame vertices
(vertices times frames). A larger skeletal model opens with a **working set**:
the clips that fit, in file order, baked into editable frames. This applies
whether you open the file with **Open / Import…** or choose **Mesh Editor** for
a model selected in **Models**. The status line says what was baked and what was
left out, and **Skeleton** shows the working set with a budget meter. The
skeleton keeps every clip, and MD5 and IQM exports write them all; MDL, MD2,
MD3 and OBJ exports name the clips they leave out.

To change it, open **Skeleton** > **Working Set…**, check the clips to bake and
watch the meter, then choose **Apply** or press Enter; **Fit Automatically**
and **Bind Pose Only** set the checklist for you, and **Show Details** lists the
full report. A clip too long to bake cannot be checked.
It is one undoable edit, and a clip whose frames you edited on their own stays
until those edits are undone. **Inverse Kinematics**, **Animation
Curves**, **Edit Animation Keys** and **Transfer Animation Range** list clips
outside the working set too and preview them one sample at a time. See
[the skeletal working set](MODEL_SKELETAL_WORKING_SET.md).

#### Edit joints and weights

Open **Skeleton** > **Edit Skeleton** in the Mesh Editor. Add or rename joints,
reparent them while preserving poses, or delete an unused joint without children
or attachments. The first joint binds every vertex of a single-frame model.
Existing vertex animation is not converted implicitly.

To assign weights, select vertices, edges or faces on one skinned surface,
choose **Assign vertex weight**, then choose a joint and a weight from zero
to one. Other influences share the remainder proportionally. Zero removes this
influence; one assigns the vertices entirely to the joint. **Apply** validates
one undoable edit and updates the animation preview.

Weight edits protect independent frame/normal edits and require a retained bind
pose. Validation explains unsupported imported offsets, missing skinning or
changed clip ranges. Save keeps joints/weights in `.mesh.json`; MD5/IQM exports
retain them and MDL/MD2/MD3 exports use the baked frames. Bone overlays and
viewport joint handles and [staged weight painting](MODEL_WEIGHT_PAINT.md) are available.
See [Skeleton authoring](MODEL_RIG.md)
for precise limits and `model rig` CLI examples.

#### Inspect weights and bind surfaces

Open **Skeleton** > **Skin Weights and Binding…**. **Inspect weights** shows
each vertex's joint weights, sum and issue labels. Choose a weight range or
issue filter and **Select vertices** to return those components to the editor.

For an edit, choose **Bind vertices**, **Rebind existing weights**, **Reduce and
normalise weights** or **Unbind surfaces**, then choose **Review**. Check the
proposed deformation at different preview frames and inspect the **Weights**
table. **Apply** commits one undo step; changed options require another review.

Binding supports one rigid joint or distance weights from nearby joint origins
or bones. First binding and unbinding require complete surfaces. Replacing
existing weights requires its checkbox. Independent frame/normal edits are
protected; attachments and collision keep their own tracks. Rebinding explicitly
reconstructs unusual imported offsets, so review its animation carefully.
The [binding reference](MODEL_SKINNING.md) explains limits, repairs, export
handoff and the `model skinning` CLI. [Staged weight painting](MODEL_WEIGHT_PAINT.md) adds brushes and numeric row editing.

#### Create skeletal animation

Open **Skeleton** > **Edit Skeletal Animation**. **Position bind joint** moves
a joint's rest position while keeping the model and existing animation in place.
Create a clip with **Add skeletal clip**, choose its pose count and FPS, then
use **Transform joint pose** to move or rotate a joint at the desired poses.
Indices start at zero within that clip. **Move descendant joints** keeps the
branch together; model and local axes are available.

Choose **Interpolate poses** and an inclusive endpoint range to fill the poses
between them. This blends the joint hierarchy along rotation arcs. **Copy whole
pose** copies all joints from another sample or the bind pose. Apply returns to
the editor; choose the corresponding clip in **Animation** to preview it.

The dialog also duplicates, renames, resizes and deletes clips. Extending holds
the last pose; shrinking removes the tail. Existing custom ranges, manual tags,
collision tracks and native MDL timing follow structural edits. Pose transforms
leave manual tags and collision in place; refit collision when required. Edits
that would overwrite independent geometry or attachment changes are refused.

Save preserves all joint samples. MD5 animation and IQM exports use those samples;
MDL, MD2 and MD3 use the baked preview frames. Native format limits still apply.
Viewport bone manipulation, [inverse kinematics](MODEL_IK.md),
[animation curves](MODEL_ANIMATION_CURVES.md) and
[persistent constraints and layers](MODEL_ANIMATION_CONSTRAINTS.md) are available. The
[skeletal authoring reference](MODEL_RIG.md#author-skeletal-animation) includes
`model pose` automation and exact limits.

#### Import an animation from another file

Choose **Skeleton** > **Import Animation…**, then **Choose File…** and pick an
md5anim, IQM, MDS, MDR, MDX or GLA file, or another `.mesh.json`. Pick the
**Clip**, give it a **Name** this model does not use yet, and choose the
**Mode**: **Exact (same skeleton)** for animation made for this rig, or
**Retarget (different proportions)** to move motion between characters. The
table lists each joint of this model with the source joint that drives it;
same names match automatically. The clip's events and animation curves come
along unless you clear **Import the clip's events** or **Import the clip's
animation curves** (retargeting captures fresh keys instead of copying them).
The line under it says what the import will do, or why it cannot. **Update
Preview** shows the source and the imported result side by side at the same
**Sample** before anything changes. **Apply** adds the clip as one undo step.
See [clip import and retargeting](MODEL_RIG.md#import-and-retarget-clips).

#### Copy, paste and mirror poses

Show a frame of a skeletal clip, select a joint (or none for the whole rig) and
choose **Skeleton** > **Copy Pose**. **Paste Pose** writes the copy at the
frame you show; it works across clips and across models with the same
skeleton. **Paste Pose Mirrored** puts a copied left-side pose on the right
side, reflected, and **Mirror Pose** swaps the shown pose between left and
right in one step, which turns half of a walk cycle into the other half. The
mirror axis and the left/right joint pairs come from joint names such as
`l_arm`/`r_arm`, `Lhand`/`Rhand` or `Bip01 L Thigh`; a joint that sits off the
centre without a partner is refused rather than mirrored onto itself.

For a range, open **Edit Skeletal Animation**, choose the clip and the first and
last poses, and press **Copy Pose Range** (<kbd>Ctrl</kbd>+<kbd>C</kbd>). Then
choose **Paste pose or keys** (<kbd>Ctrl</kbd>+<kbd>V</kbd>), the destination
clip and first pose, and optionally **Mirror left and right**. Joints with
animation curves receive keys instead of samples: the dialog refuses to paste
over existing keys unless **Replace keys already there** is on, while the
viewport commands replace the keys at the frame you show. Each paste is one
undo step. A copy from a differently named rig lands through the **Joint map**
table, which matches names regardless of case or a `prefix:` namespace and
asks you to choose the rest; see [pose clipboard](MODEL_RIG.md#copy-paste-and-mirror-poses).

### Edit a mesh

1. Select a model and choose **Mesh Editor** on the page header. With no model
   selected it starts a new mesh; **Model > Open / Import…** in the editor
   opens any format above, a `.model.json` design or a `.mesh.json` source.
2. Select faces, vertices or edges in the view or the outliner, and edit them
   with the tools below.
3. Choose **Model > Save** (<kbd>Ctrl</kbd>+<kbd>S</kbd>) to keep an editable
   `.mesh.json` source. Game files are exported separately (see
   [Export and build game files](manual/models.md#export-and-build-game-files)).

#### Bring a model in from Blender

Export **glTF 2.0** from Blender (either **glTF Binary (.glb)** or
**glTF Separate (.gltf + .bin)**) and open it with **Model > Open / Import…**,
or run `slopstudio --cli model import model.glb --output model.mesh.json`.

- Armatures come in as a skeleton with every action that moves a bone as a
  clip; shape key animation comes in as vertex frames.
- Blender's numbers are kept: one Blender unit (one metre) becomes one game
  unit, with Z up as in Blender.
- Each material's **Base Color** image name becomes the surface's material.

From there, export MD5 or IQM to keep the skeleton, or MDL, MD2 or MD3 for
vertex animation. See [glTF 2.0 import](MODEL_FORMATS.md#gltf-20-import)
for what is read and left out.

#### See the model as the game draws it

Choose **Shading** > **Game** to see each surface with what the engine puts on
it, rather than only its image:

- For a Quake model, choose the **Quake renderer**. **Modern port** and
  **Software** keep fullbright colours (eyes, lights) bright in the dark;
  **GLQuake** lights them like the rest. **Software** also shows the skin's
  pixels sharp, as the software renderer draws them.
- Set **Top** and **Bottom** to see team or player colours.
- Leave **Flood fill** on to see the skin the way GLQuake loads it.
- For a Quake III model, open its package first: shader stages such as
  glowing additive layers, scrolling textures and cut-out alpha are drawn.

The line beside the controls says what the preview cannot show, such as
environment mapping. See [Game preview](MODEL_GAME_PREVIEW.md).

#### Paint the skin on the model

Choose **UV** > **Paint Skin…** to paint the active surface's skin where you
see it on the model:

1. Turn the model with **Yaw**, **Pitch** and **Zoom**.
2. Choose **Colour**, **Radius**, **Opacity** and **Hardness**; **Mirror**
   paints the other side of a symmetric model at the same time. **Stamp…**
   paints an image instead of the colour, and the **Smudge** blend drags the
   skin along the stroke.
3. Drag across the model. Strokes cross UV seams without a gap and never
   reach faces hidden behind others. Press <kbd>Esc</kbd> to cancel a stroke.
   To paint in the Mesh Editor's own view instead, turn on **Paint in View**
   and drag there; the other mouse buttons still move the view.
4. Choose **Apply to Model** to put the skin back: a Quake model's skin is
   replaced as one step you can undo, and an image from the open package is
   staged at its own path. Or choose **Save Skin…** to keep a copy as a file.

Where two halves of a model share the same part of the skin, such as a
mirrored left and right side, the stroke paints wherever either half shows
under the brush. A skin that repeats across UVs outside 0 to 1 is painted as
the preview shows it. Closing the dialog with strokes you have neither applied
nor saved asks first: choose **Keep Editing** or **Discard Strokes**. If the
surface's faces, UVs or skin change while the dialog is open, **Apply to
Model** says so and leaves the model alone; open the dialog again on the
changed model.

A Quake skin is painted with palette colours only. See
[Painting Skins](MODEL_SKIN_PAINT.md).

#### Bake occlusion and normal maps

Choose **UV** > **Bake Maps…** to bake a map into the active surface's UV
layout (or every surface's):

- **Ambient occlusion** darkens creases and corners, a good start for a
  hand-painted skin.
- **Tangent-space normals (Doom 3)** make a bump map for Doom 3-era models.
  Choose a detailed model under **High-poly** to project its detail onto this
  one, as Doom 3's renderbump does.
- **Lighting** bakes a simple light and shadow.

Choose **Bake**; the map appears when it is done, and **Cancel Bake** stops a
long one. **Save Map…** writes a PNG or TGA. **Apply to Model** shades a Quake
skin with occlusion or lighting (by **Shade strength**, as one step you can
undo), or, for a skin image from the open package, shades it or stages a
normal map beside it. **Apply to Model** shades the skin as it is when you
apply, so paint applied since the bake is kept, and it refuses, with the
reason, when the faces, UVs or pose it baked have changed. The status bar's
Activity ring turns while a bake runs. See
[Baking Texture Maps](MODEL_BAKE.md).

#### Review what the decoder reported

Many game files open with notes from the decoder. What happens depends on how
much each note matters:

- **Advisory** notes describe how the game treats the file, such as a Doom 3
  ASE multi-material or an MD3 end offset that does not match the file. The
  model opens as usual.
- **Omission** notes mean the decoder left something out, such as a second
  LightWave layer or a declared animation for another skeleton. **Review
  Import** lists every note by severity. Choose **Accept Omissions and Import**
  to edit the model without that data, or **Cancel** (the default, so
  <kbd>Enter</kbd> and <kbd>Esc</kbd> both keep your current model).
- **Damage**, such as triangles that point outside the model, cannot be
  accepted; the import is refused with the reasons.

The saved source keeps the advisories and accepted omissions, and
**Health** > **Import** lists them. The game file itself never changes. See
[Decode issues](MODEL_FORMATS.md#decode-issues) for the full list.

#### Open your sources

Open an editable source the way you open any other file: drop it on the window,
pick it in **Go to File** or **File** > **Open Recent** (under **Models**), or
use **Model > Open / Import…** in the editor. A `.mesh.json` opens in the Mesh
Editor, a `.model.json` in **Design Prop** and an `.assembly.json` in
**Assemble**, never as raw JSON text.

The **Models** list ends with **Editable sources**: the sources in a folder
package and in the project's source folders. Press <kbd>Enter</kbd> or
double-click one to open it. A source saved after its last export or staging
reads **(outputs out of date)**; open it and use **Refresh Stale** under
**Outputs**.

When you choose **Mesh Editor** on a game model and its editable source is
known (a `.mesh.json` of the same name at the same game path, beside the file in
a folder package or in the project's source folders), the studio asks whether
to **Open Editable Source** or **Import This File**. Prefer the source: a game
file cannot store connectivity, curves, collision, clips or seam marks, so an
import starts again from what was exported.

#### Save and review output

The mesh editor checks that a loaded source still has its original contents and
resolved path before saving over it. Saving through a hard-link alias of the
loaded source is also refused; use its original path.

While a source is open the editor watches its file. When another program
(Blender, a script, a second studio, version control) changes it, a notice above
the views says so, with three choices:

- **Reload from Disk** replaces the document with the file. With unsaved edits
  it first asks: **Save Edits As…**, **Discard Edits and Reload** or **Cancel**.
- **Compare** summarises both: surfaces, vertices, triangles and frames in the
  document and on disk, and when the file was saved.
- **Keep Editing** hides the notice until the file changes again. **Save** then
  asks before replacing the changed file: **Save As…**, **Replace Changed File**
  or **Cancel**.

A source that is deleted or moved shows **Source file removed** with
**Save As…**. The editor's own saves never raise the notice. **Design Prop**
likewise refuses to save over a `.model.json` that changed on disk after it was
opened; save it to another path or reopen it. **Assemble** reads its linked parts
again when another program changes them, and says when the `.assembly.json`
itself changed.

CLI authoring commands use the same checks with `--dry-run`, including complete
serialisation and the 64 MiB editable-source limit. A dry run leaves files,
folders and save locks untouched. It does not reserve the destination or test
write permissions, so a subsequent write can still fail.

#### Check source size and undo history

Beside **Keep local recovery copies**, a summary gives the size of the source
against its 64 MiB limit, and how many undo steps are kept and the memory they
hold; hover over it, or read it with a screen reader, for the full account. The
**Undo** and **Redo** tooltips repeat the steps available.

- Sources stay readable JSON while they fit. A larger model, such as a long
  vertex animation or a skeletal model with many clips, saves its geometry and
  joint matrices as packed arrays (source version 12), about half the size, and
  the status line says so after **Save**, since older builds cannot read it.
  Whole-number geometry and simple joint matrices can be smaller as readable
  JSON, so such a model saves readable when only that form fits. `model import`
  and `model edit` report the size and `"encoding"` in `"source"`, and the
  skeletal commands in `"outputSource"`.
- An edit that would take the source over 64 MiB is refused and nothing changes.
  Delete frames, clips, curve keys or embedded skins, or bake fewer clips into
  the [skeletal working set](MODEL_SKELETAL_WORKING_SET.md). A model opened
  over the limit can be reduced, but it cannot be saved or recovered until it
  fits; recovery copies pause and say why.
- **Model** > **Undo History Limit…** sets the memory undo and redo may keep for
  each open model, 64 MiB by default (16–4,096 MiB); the status strip shows the
  source size and the history in use. A step costs only what it changed, so
  moving vertices in one frame costs that frame. When an edit fills history the
  oldest undo steps are discarded and the editor says so once; the step before
  the current one and every redo step are always kept, so **Undo** and **Redo**
  never lose work. A typed value applies when you press Enter or leave the
  field; a lower limit discards old steps at once and says so.

See [Editable Meshes](MODEL_MESH.md#sources-import-and-export) for the source
format and how history memory is counted.

Existing CLI outputs require `--overwrite`, except ordinary in-place collision
edits. Most authoring commands can save back to the loaded `.mesh.json` with
that flag; `model tool`, `model curve-transfer` and `model uv-density` require
separate outputs. Imports and native exports protect their sources. Stroke
recipes, joint maps, replacement curve files and knife path files are protected
even with `--overwrite`, including alternate spellings and hard-link aliases.

Package-backed imports and exports also protect their archive, source folder
contents and portable draft files through hard-link aliases. Frame and assembly
exports, player packages and skin imports use the shared package checks. If a
linked destination needs a large folder scan, validation reports progress and
can be cancelled. If source protection cannot be completed, choose a new output
outside the input package, folder or draft.

#### Shape and clean up geometry

**A tool in progress follows the model.** If you undo, redo or apply another
edit while a move, rotate, scale or similar tool is still running, the tool is
cancelled and the status line says why, so it never applies to faces that have
since changed. Start the tool again on the model as it now is.

**Tune a selection.** After **Select > Select Similar**, **Sharp Edges**,
**Random** or **Checker Deselect**, press <kbd>F9</kbd> to change its
threshold, ratio, seed or spacing; the selection updates without an undo step.

**Put vertices on an exact coordinate.** Select the vertices, then choose
**Mesh > Snap > Align > Flatten X** (or **Y**, **Z**) to line them up on their
centroid, or **Align X to 3D Cursor** with the cursor at X = 0 for a model's
centre line before **Symmetrize**. Typing a value in **Selection position** on
the **Item** page moves the whole selection until its median takes it. **Snap
Selection to Grid** rounds every selected vertex to the Move snap step. Press
<kbd>F9</kbd> to switch between a value, the centroid, the minimum, the
maximum, the grid and the median. With **Symmetry** on, mirror counterparts
follow and centre-line vertices stay on the mirror plane. Seam copies move together, **Apply to** chooses every
frame or the current one, and an alignment that would collapse a face is
refused. See [Align vertices](MODEL_TOOLS.md#align-vertices).

**Add an edge where you need it.** Select two vertices and press <kbd>J</kbd>
(**Vertex > Connect Vertex Path**) to join them with a straight cut (pick three
or more one at a time to cut a path through them in that order), or select
opposite sides of quads and choose **Edge > Connect Edges** to add edges
across them without cutting a whole loop; <kbd>F9</kbd> sets the number of
cuts and their slide. See
[Connect vertices and edges](MODEL_TOOLS.md#connect-vertices-and-edges).

**Weld and conform.** Point at a vertex and choose **Merge > Merge at Target
Under Pointer** to weld the selection onto it, or turn on **Snap > Auto Merge
Vertices** so moves weld what they bring together. Set **Snap to** to
**Face** to slide armour or attachments over a body, **Face Project** to drop
every moving vertex onto the surface behind it, or **Edge Midpoint** to centre
them on an edge; Rotate, Scale and Extrude snap to the same targets, and
**Snap > Pivot at Target Under Pointer** puts the pivot there. **Snap > Place
Vertex…** types exact coordinates for one vertex. See
[Snapping and welding](MODEL_TOOLS.md#snapping-and-welding).

**Catch faces pushed through the model.** When a bevel, inset, spin or similar
tool makes faces cross other faces, the banner says so and **Mesh > Clean Up >
Select New Intersections** selects them; turn on **Refuse New Intersections**
(kept between sessions) to refuse such edits instead. Crossings with other
surfaces count too. See [New intersections](MODEL_TOOLS.md#new-intersections).

**Fix faces that vanish in game.** Choose **Mesh > Normals > Recalculate
Outside** (<kbd>Shift</kbd>+<kbd>N</kbd> in the Blender profile) to turn every
face of the selection, or the whole surface, to face outward, across UV
seams. See [Recalculate outside](MODEL_TOOLS.md#recalculate-outside).

**Make an edge hard or soft.** Select the edges and choose **Normals > Mark
Sharp** for a crisp edge in game lighting, or **Clear Sharp** to smooth it;
**Make Smoothing Group** makes the selected faces one smooth region with a hard
border. The marks are saved with the source and survive **Recalculate
Normals**, and the banner shows the vertices they cost against the MD3, MD2 and
MDL budgets.
See [Hard edges](MODEL_TOOLS.md#hard-edges).

**Remove geometry without leaving holes.** <kbd>X</kbd> opens **Delete**:
**Delete Vertices** and **Delete Edges** remove the faces around them, while
**Dissolve Edges** merges the faces on both sides of the selected edges, for
example to take out a loop. **Mesh > Clean Up > Limited Dissolve** merges
nearly flat faces of an import to meet the MD3, MD2 or MDL budget. See
[Delete and dissolve](MODEL_TOOLS.md#delete-and-dissolve).

**Re-orient, rescale or re-origin the whole model.** Use **Mesh > Transform
Model**: **Origin to Bounds Bottom (Feet)** puts a standing model's feet on the
origin, **Turn Model 90° Left** or **Right** makes an import face +X, **Scale
Model to Height…** scales it to Quake units, and **Transform Model…** takes
exact values, previewing them in the view as you type. Attachment tags, collision boxes, the skeleton and the MDL eye
position move with the geometry in every frame, as one undo step. See
[Transform Model](MODEL_MESH.md#transform-model).

#### Find your way around

The editor is laid out like the Levels page:

- The menu bar starts with **Model**, which holds the document commands:
  **Open / Import…**, **Repair Import…**, **Recover…**, **Save**,
  **Save As…**, the exports, **Stage in Package**, **Stage and Place** and
  **Keep Local Recovery Copies**. The mesh menus follow it.
- The editing header above the view starts with **Undo** and **Redo**, then the
  select modes, **X-ray**, the shading (**Solid**, **Wireframe**, **UV
  Checker**, **Material**), the view preset and **Frame Model**, then
  proportional editing, symmetry, **Delivery targets** and command search.
  When the header is too narrow, the rest fold under the arrow at its end.
- The **outliner** sidebar lists surfaces, frames, tags, collision volumes and
  joints; its **Add** page holds primitives.
- The view sits in the middle, one view or four, with the timeline below
  it. **Customise Controls…** can hide the timeline for a profile.
- The property sidebar holds **Item**, **Tool**, **Surface**, **Animation**,
  **Skeleton**, **Collision**, **Quake MDL**, **Export**, **Health** and
  **View**. Choose a tab to open its page and choose it again to close it.
- The status strip along the bottom shows the last message, the package and
  level the model hands off to, and the recovery state, each on one line. A
  message too long for its space ends in an ellipsis; point at it, or reach it
  with <kbd>Tab</kbd>, to read the whole message. **Export Report…** appears there after an export.
  In **Material** shading the strip also shows the material images: how many
  are ready and how many have a problem, a progress bar and **Cancel** while
  they load, and an **Images** menu with **Reload Images** and **Details…**.

The layout keeps the view in front at large text sizes and on a laptop screen.
Sidebar text, buttons and check boxes wrap rather than widening the sidebar,
and a choice too long for its box shows in full in its list. When the view
would get less than about half the width, the property sidebar folds to its
tabs and the status strip says so; choose a tab to open it again. A sidebar you
open stays open: if both no longer fit beside the view, the other one folds.
The editor's dialogs open within your screen, with their buttons in view; a
dialog with more than fits scrolls.

On the **View** page, **Layout** switches between **One view** and **Four
views**, and each of the four panes can show Perspective, Top, Bottom, Front,
Back, Left or Right, named in its corner (orbiting an orthographic pane changes
its label to **User** when your profile permits orbiting plan panes). Click a
pane to make it the one you work in, or press
<kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>Page Down</kbd> (**Next View**) or
<kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>Page Up</kbd> (**Previous View**); it gets
an accent border and keyboard focus.

The navigation gizmo in the view's top corner (top right, or top left in a
right-to-left layout) shows the axes; click one to look along it. It keeps
clear of the corner text, the tool banner and **Adjust Last Operation**, grows
with the text size and hides in a view too small for it. **View > Navigation
Gizmo** turns it off.

#### Choose your controls

On the **View** page, **Controls like** sets how the editor answers the mouse
and keys:

| Profile | Navigation | Transforms | Layout |
| --- | --- | --- | --- |
| **SlopStudio (Blender-style)** | Middle-drag orbits, <kbd>Shift</kbd>+middle pans, <kbd>Ctrl</kbd>+middle zooms; <kbd>Alt</kbd>+left drag also orbits | <kbd>G</kbd>, <kbd>R</kbd>, <kbd>S</kbd> start at once | One view |
| **Blender** | As above, without the <kbd>Alt</kbd> drag | As above | One view |
| **3ds Max** | Middle-drag pans, <kbd>Alt</kbd>+middle orbits, <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+middle zooms | <kbd>Q</kbd>, <kbd>W</kbd>, <kbd>E</kbd>, <kbd>R</kbd> pick a tool, then drag | Four views: Top, Front, Left, Perspective |
| **MilkShape 3D** | Left drag rotates the 3D view, <kbd>Ctrl</kbd>+left drag pans, <kbd>Shift</kbd>+left drag zooms | <kbd>F1</kbd> to <kbd>F4</kbd> pick a tool, then drag | Four views: Front, Top, Right, Perspective |

Each profile also renames and reorders the sidebar pages the way its editor
does: Blender says **Material**, **Armature** and **Physics**; 3ds Max has
**Create**, **Modify**, **Hierarchy**, **Motion** and **Utilities**; MilkShape
3D has **Model**, **Groups**, **Materials** and **Joints**. The modeller follows
your level editor profile until you choose one here.

- **Show Every Gesture and Key…** lists the whole profile.
- **Customise Controls…** changes any key, mouse gesture, transform style or
  layout, warns when two collide, and saves only what you changed. **Reset**
  goes back to the profile.
- **Export Controls…** saves your changes as a file to share, and
  **Import Controls…** loads one.

Not every tool of those editors exists here. Each profile says what it leaves
out when you hover over it; the [modeller profiles record](MODELLER_PROFILES.md#coverage-gaps)
lists the gaps.

<details>
<summary>Selection and tool keys with the Blender-style controls</summary>

| Action | Keys |
| --- | --- |
| Whole surfaces or their components | <kbd>Tab</kbd> |
| Vertex, edge or face select mode | <kbd>1</kbd>, <kbd>2</kbd>, <kbd>3</kbd> |
| Add to or remove from the selection | <kbd>Shift</kbd>+click |
| Box or circle select | Drag on empty space or <kbd>B</kbd>; <kbd>C</kbd> |
| Edge loop, edge ring | <kbd>Alt</kbd>+click, <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+click |
| Edge loops, edge rings of the selected edges | <kbd>Alt</kbd>+<kbd>L</kbd>, <kbd>Alt</kbd>+<kbd>R</kbd> |
| Linked geometry | <kbd>L</kbd> under the pointer, <kbd>Ctrl</kbd>+<kbd>L</kbd> from the selection |
| Select all, none, invert | <kbd>A</kbd>, <kbd>Alt</kbd>+<kbd>A</kbd>, <kbd>Ctrl</kbd>+<kbd>I</kbd> |
| Hide selected, hide the rest, reveal | <kbd>H</kbd>, <kbd>Shift</kbd>+<kbd>H</kbd>, <kbd>Alt</kbd>+<kbd>H</kbd> |
| X-ray (select hidden parts) | <kbd>Alt</kbd>+<kbd>Z</kbd> |
| Move, rotate, scale | <kbd>G</kbd>, <kbd>R</kbd>, <kbd>S</kbd> |
| Extrude, inset, duplicate | <kbd>E</kbd>, <kbd>I</kbd>, <kbd>Shift</kbd>+<kbd>D</kbd> |
| Loop cut, bevel vertices, make face | <kbd>Ctrl</kbd>+<kbd>R</kbd>, <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>B</kbd>, <kbd>F</kbd> |
| Bevel edges | <kbd>Ctrl</kbd>+<kbd>B</kbd>; wheel or <kbd>Page Up/Down</kbd> changes segments |
| Proportional editing | <kbd>O</kbd> |
| Four views, maximise the view | <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>Q</kbd>, <kbd>Ctrl</kbd>+<kbd>Space</kbd> |
| Next or previous view in four views (every profile) | <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>Page Down</kbd>, <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>Page Up</kbd> |
| Show or hide the sidebars | <kbd>N</kbd> |
| Search Mesh Editor commands | <kbd>F3</kbd> |
| Adjust Last Operation | <kbd>F9</kbd> |
| Next or previous panel (every profile) | <kbd>Ctrl</kbd>+<kbd>Tab</kbd>, <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Tab</kbd> (<kbd>Control</kbd> on a Mac) |

</details>

#### Work from the keyboard

Every profile can be used without a mouse:

- <kbd>Ctrl</kbd>+<kbd>Tab</kbd> moves to the next panel and
  <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Tab</kbd> to the previous one: the
  sidebars, the editing header, the tool shelf, the view, the timeline and
  the status strip. On a Mac, use
  <kbd>Control</kbd>+<kbd>Tab</kbd> and
  <kbd>Control</kbd>+<kbd>Shift</kbd>+<kbd>Tab</kbd>, since
  <kbd>Command</kbd>+<kbd>Tab</kbd> switches applications. They are also
  **View > Next Panel** and **Previous Panel**, and no profile or
  customisation can take them. To switch between the **3D** and **UV** tabs,
  click a tab or use the arrow keys on the tab bar.
- The tool shelf is one stop: move between its buttons with the arrow keys,
  <kbd>Home</kbd> and <kbd>End</kbd>, and press <kbd>Enter</kbd> or
  <kbd>Space</kbd> to use one.
- <kbd>Alt</kbd>+<kbd>O</kbd> opens the **Model** menu (open, save, export,
  stage and recovery), and the other menus open with their underlined
  letters. <kbd>F3</kbd> also finds every **Model** menu command by name,
  **Keep Local Recovery Copies** included.
- With the SlopStudio and Blender controls, <kbd>Tab</kbd> switches between
  whole surfaces and their components, and <kbd>Shift</kbd>+<kbd>Tab</kbd>
  toggles snapping, but only while the view has focus. Everywhere else,
  <kbd>Tab</kbd> and <kbd>Shift</kbd>+<kbd>Tab</kbd> move between controls as
  usual. Use <kbd>Ctrl</kbd>+<kbd>Tab</kbd> to leave the view.
- <kbd>F9</kbd> (or **View > Adjust Last Operation** with the 3ds Max and
  MilkShape 3D controls) opens **Adjust Last Operation** with focus on its
  first setting; <kbd>Esc</kbd> takes you back to the view and leaves the
  panel open. While a setting has focus, its own keys work as in any form:
  <kbd>Space</kbd> ticks a check box and typing edits a number, even where
  your controls give those keys to a command.
- While a tool such as **Move** runs, it keeps every key until <kbd>Enter</kbd>
  confirms or <kbd>Esc</kbd> cancels it.
- Pick edges in the outliner's component table with the arrow keys
  (<kbd>Tab</kbd> leaves the table), then use
  **Select Edge Loops of Selection** (<kbd>Alt</kbd>+<kbd>L</kbd>) or **Select
  Edge Rings of Selection** (<kbd>Alt</kbd>+<kbd>R</kbd>) to grow each one; an
  edge without a loop, such as a quad diagonal, stays as it was and the banner
  says why. In vertex mode, the edges between selected vertices grow. A large
  selection shows progress and can be cancelled. MilkShape 3D keeps these in
  the **Select** menu without keys.
- **Loop Cut** (<kbd>Ctrl</kbd>+<kbd>R</kbd>) starts across the selected edge
  when exactly one edge between quads is selected. Set the cuts with
  <kbd>+</kbd>/<kbd>-</kbd>, <kbd>Page Up/Down</kbd> or a number and press
  <kbd>Enter</kbd>. A pointer over another edge takes over until it moves away.
- In four views, <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>Page Down</kbd> and
  <kbd>Page Up</kbd> make the next or previous pane active, and the screen
  reader names it.
- In the **UV** view, the arrow keys pan (<kbd>Shift</kbd> for small steps) and
  <kbd>+</kbd> and <kbd>-</kbd> zoom.
- Tooltips on the header buttons and the tool shelf, the tool hints and the
  empty **Adjust Last Operation** panel name the keys your profile gives each
  command, including your own changes, or the **View** menu entry where it
  gives none.

In **Customise Controls…**, the key field records one key. <kbd>Tab</kbd> and
<kbd>Shift</kbd>+<kbd>Tab</kbd> move on and <kbd>Esc</kbd> stops recording, so
pick those keys from **Special key** when you want a command to use them.

#### Use a screen reader, high contrast or reduced motion

- The status strip's lines, the sidebar summaries and the dialogs' status
  lines read what they say to a screen reader, under their names (for
  example "Mesh editor status").
- With **Announce results to screen readers** on (Settings, **Alerts and Screen Readers**),
  the editor tells you without moving focus: exports (collision maps and
  controls included), saves, staging, a delivery target moving over its
  limits, a long operation that finished and a tool's prompt as it starts are
  announced; a refused or failed edit, export, placement or tool is announced
  at once, with its reason. A recovery copy that cannot be written is
  announced once, not at every retry. Counts after an edit, values you type
  and a tool's preview while you drag or type are not: a refused **Spin**,
  **Bevel Edges**, **Rip** or **Knife** is announced when you confirm it. With
  speech on, the same messages are read aloud: refusals as failures, a long
  operation's end with **Long tasks that finish**, and other results with
  **Status bar messages**.
- **Delivery targets** describes each format's line, the curve graph names
  the selected key, frame, value, curve and tangents, and the component
  table's **A**, **B** and **C** columns are read as the first, second and
  third vertex index.
- With a high-visibility theme, every preview, including those in the
  skeletal and animation dialogs, uses the high-contrast palette.
- With **Reduce motion** on, no preview plays: **Play / Pause** is off and its
  tooltip says why, and your play key (or **Play or Pause** in command search,
  or <kbd>Space</kbd> in a view) says why in the status strip and to the
  screen reader. <kbd>Page Up</kbd> and <kbd>Page Down</kbd> still step
  frames, and busy bars stand still and name the work instead of moving.
- Numbers in status lines, readouts, tables and the curve graph follow your
  region's format, as the number fields beside them do (in German, a vertex
  at 0.5 reads "0,5" and a clip plays at "12,5 fps"), and counts read
  "1 vertex" or "2 vertices" in each language's plural forms, in English
  until a language's own forms are translated. Copy from the component
  table, saved files and the command line keep "0.5", and so do the Quake MDL
  page's **Eye position** and **Size hint** fields, which hold the file's own
  values: type a full stop for decimals there.

While a transform runs, <kbd>X</kbd>, <kbd>Y</kbd> or <kbd>Z</kbd> constrains it
to an axis, typing a number sets an exact value, <kbd>Ctrl</kbd> snaps and
<kbd>Shift</kbd> slows the pointer. <kbd>Enter</kbd>, <kbd>Space</kbd> or a
click confirms; <kbd>Esc</kbd> or a right-click cancels and leaves the mesh
untouched. With the 3ds Max and MilkShape 3D controls, pick a tool and drag the
selection instead. Every change is one undo step. Changes to the mesh's
structure, such as extrusions and cuts, apply to every animation frame; moves
can apply to **All frames** or the **Current frame**.

To scale or turn several separate pieces in place, such as a row of teeth or
bolts, choose **Mesh > Snap > Pivot at Individual Origins** (or **Pivot >
Individual origins** on the **Item** page): each connected piece then rotates
and scales about its own centre, in the view, with the gizmo and in the numeric
fields. **Mesh > Snap > Normal Transform Axes** (**Transform axes > Normal**)
lines the axes up with the selection's surface; press an axis key twice while a
transform runs to use them, so <kbd>G</kbd> <kbd>Z</kbd> <kbd>Z</kbd> moves along
the normal. With both, each piece uses its own normal. See
[Editable Meshes](MODEL_MESH.md) for the exact rules.

To build half a model and mirror it as you go, turn on **Symmetry X** (or Y or
Z) in the editing header. Extrusions, insets, loop cuts, bevels, dissolves and
the other topology tools then change the other side too, from the side you
selected, in one undo step; moving vertices with <kbd>G</kbd>, <kbd>R</kbd> and
<kbd>S</kbd> or with the gizmo moves their mirror counterparts, and with
proportional editing on, nearby vertices follow with the falloff. **Mesh > Symmetrize > Mirror Faces
Across X** flips a separate piece, such as an ear or a pauldron, to the other
side. See [modelling tools](MODEL_TOOLS.md#proportional-editing-and-symmetry).

To build a low-poly model vertex by vertex over a reference image, as in
MilkShape 3D, choose **Vertex > Poly Build** in a front, side or top view.
Click to place each corner, or click near an existing vertex to reuse it; every
third corner makes a face, and clicking on keeps building a strip. Press
<kbd>N</kbd> for a new face, <kbd>Backspace</kbd> to take back a corner and
<kbd>Enter</kbd> when you are done. Each face is one undo step. With the
MilkShape 3D controls you can put **Poly Build** on <kbd>F6</kbd> in
**Customise Controls…**.

The mesh menus (**View**, **Select**, **Add**, **Mesh**, **Vertex**, **Edge**,
**Face** and **UV**) hold the rest: primitives, merging, dissolving, bisecting,
symmetrising, smoothing, solidify, decimation, normals, UV projections, seams
and packing. The property pages cover the details:

- **Item** and **Tool**: exact transforms, pivots and transform axes, and the
  settings of the active tool.
- **Surface**: UVs, seams, materials, **Show Image**, **Show in Materials**
  (see [Follow a surface to its material](manual/models.md#follow-a-surface-to-its-material)),
  **Manage Surfaces…**, **Manage Material Slots…**, **Skin Variants…** (see
  [Skin variants](manual/models.md#skin-variants)) and **Apply .skin File…**.
- **Animation**: frames, named clips, attachment tags and generated in-between
  frames.
- **Skeleton**: joints and skeletal clips (see [Skeletal models](manual/models.md#skeletal-models)).
- **Collision**: static collision boxes (see [Add collision](manual/models.md#add-collision)).
- **Quake MDL**: indexed skins, frame groups, timing and header flags.
- **Export**: the package path used for staging (exports ask for a file name),
  the MD2 skin size, and the level origin used when placing, with
  **Stage in Package** and **Stage and Place** beside them.
- **Health**: reports duplicate faces, unused vertices, inconsistent winding,
  open boundaries and intersecting faces, with one-step repairs for several of
  them.

The header's **Delivery targets** button says whether the model is ready for
the game you are exporting to, format by format (see
[Delivery targets](manual/models.md#delivery-targets)), and offers **Check Delivery Targets…**,
**Decimate to MD3 Budget (1,999 Triangles)** and **Export Quake III Detail
Levels…**. **Model > Keep Local Recovery Copies** checkpoints unsaved work (the
status strip shows the last copy), and **Model > Recover…** restores a copy as
an unsaved draft.

#### Recover after a crash

When the studio starts after a session that did not close, a notice says how
many mesh and assembly recovery copies are waiting and how many of their
sources changed since. **Review Models** opens the recovery chooser, where each
copy says whether its source is **Source unchanged**, **Source changed since
the copy**, **Source missing** or has **No saved source**. **Restore as Draft**
opens it unsaved. **Save** then offers the original source: when that file still
holds what the copy started from, it is replaced; when it changed since, you
choose **Save As…**, **Replace Changed File** or **Cancel**.

Weight strokes staged in **Paint Skin Weights** and curves staged in
**Animation Curves** are kept too, beside the copy of the model they were
staged on. The chooser lists them as **Staged but not applied**; after
**Restore as Draft** the editor asks whether to **Review Staged Work** (the
dialog opens with the strokes or curves staged again, for you to apply or
cancel) or **Discard Staged Work**. Work staged on another version of the model
is not offered, as its strokes or keys would no longer match.

The oldest mesh copies beyond 32, or beyond 2 GiB in all, are removed at
startup, never one a running studio is still writing. Turn the notice off with
**Offer mesh and assembly copies at startup** under **Settings** > **Appearance
and Language** > **Startup and Recovery**; the copies stay, and **Model** >
**Recover…** still lists them.

**Edge → Edge Slide** moves selected chains or loops along surrounding quad
faces. Follow the preview rails or type a signed fraction, then confirm or
cancel. **Adjust Last Operation** also offers a distance in the reference pose.
Current/all-frame scope, seam copies, undo and CLI use the same service. UVs
stay attached to the moved vertices. See [edge sliding](MODEL_EDGE_SLIDE.md)
for rail direction, selection requirements and limits.

**Edge → Bevel Edges** (**Ctrl+B** in SlopStudio/Blender) creates chamfers or
rounded edge bands. Type a width and change segments with the wheel or
**Page Up/Down**, then confirm or cancel. **Adjust Last Operation** adds
roundness, UV tile size and **Clamp width to fit**, which narrows a bevel that
would run into its neighbours instead of refusing it. Closed corners receive caps; new skin weights
follow the cut geometry across all retained poses. Original face UVs stay
separate, while new bands/caps need atlas packing where appropriate. See
[edge bevel](MODEL_EDGE_BEVEL.md) for width semantics and refusal conditions.

**Mesh → Knife** (**K** in SlopStudio/Blender) cuts a path into the active
surface. Click points, use **N** or right-click for another chain, then
**Enter/Space** to apply or **Esc** to discard. **C** toggles cut-through,
**S** restricts cuts to selected faces, **A** constrains screen angles,
**Shift** snaps midpoints and **Ctrl** ignores geometry snapping. Arrow keys
move the crosshair and **Insert** places points. The preview includes the
hover segment; **Backspace** removes a fixed point. Hidden neighbours retain
their visibility when subdivided. Every pose, UV seam and skin influence uses
the same cut interpolation. F9 adjusts visibility/selection scope. See
[knife cutting](MODEL_KNIFE.md) for projection, snapping and refusal limits.

When two parts pass through each other, select one of them and choose **Face →
Intersect (Knife)** to cut both where they meet, or **Intersect (Union)** to
remove the hidden faces as well and save triangles. **Intersect (Difference)**
carves the other part out of the selection, and **Intersect (Shared Volume)**
keeps only what both parts enclose. When the parts are separate surfaces,
choose the other surface in **F9 > Cut with**. Union, difference and shared
volume need closed parts.

**Face → Spin** and **Edge → Spin** make curved extrusions around the **3D
Cursor**. Type degrees, choose an axis with **X/Y/Z**, and set steps with the
wheel or **Page Up/Down**. **Face → Spin Duplicates** makes radial face copies.
**Enter/Space** confirms, **Esc** cancels and **F9** adjusts the centre, axis,
steps, closure, duplication and UV scale. Detached face profiles can close a
full turn. Review every pose, face orientation and UV packing before exporting;
see [Spin](MODEL_SPIN.md) for skinning behaviour, limits and CLI examples.

**Edge → Screw** and **Face → Screw** turn the selection once around the **3D
Cursor**'s Z axis while climbing, for springs, threads and spiral horns; **F9**
sets the **Axial offset (screw)**, steps and axis. **Face → Array** copies the
selected faces in a row in one step, for chains, railings, ammunition belts and
teeth: **F9** sets the **Count**, the **Offset** and **Relative offset**, a
per-copy **Rotation** and **Scale** about the **Centre**, and a **Merge
distance** that joins neighbouring copies into one piece. Each is one undo step.

<kbd>Alt</kbd>+<kbd>E</kbd> opens the extrude variants. **Extrude Faces Along
Normals** pushes panels and armour plates out along their own normals, keeping
an even thickness at corners; **Extrude Individual Faces** turns each face into
its own spike or block. Move the pointer or type a distance, then press
<kbd>Enter</kbd>. Their side walls get their own UV strips, so they do not smear
the skin; **F9** changes the mode and the wall UV scale (0 keeps the old copied
UVs).

**Edge → Bridge Edge Loops** joins two open loops, **Edge → Bridge Edge Chains**
joins exactly the selected edges of two open borders, and **Face → Bridge Faces**
removes two selected face regions and joins the holes, for joining limbs to a
torso or closing gaps between parts. **F9** adds **Segments** (rings that bend
with the animation) and a **Strip UV** scale that gives the bridge its own UVs.

**Vertex → Rip** and **Edge → Rip** open a selected vertex or connected edge
chain, which may branch into a T, a Y or a loop with a branch; **Rip and Fill**
bridges the gap. **V/Alt+V** start these in the studio
and Blender profiles. The starting pointer chooses the side; **B** swaps it
and **F** toggles filling. Type a distance, constrain with **X/Y/Z**, confirm
with **Enter**, or cancel the whole preview with **Esc**. **F9** adjusts the
offset, side face, fill and UV scale. Every retained pose is updated through
the shared service. See [Rip](MODEL_RIP.md) for rig behaviour, branched
junctions, CLI examples and the current limits. Confirm **Rip** immediately or
enter a zero offset to split without moving; the split survives coincident
positions, other mesh/UV tools and source reopening. **Rip and Fill** requires
movement to create gap faces. **Esc** restores the original connectivity.
Keep the `.mesh.json` source: game-format derivatives generally cannot store
the version-11 connectivity metadata. **Join Surfaces** preserves separate
input islands; **Merge** or **Weld** explicitly connects compatible vertices.

**UV → Texel Density…** (also in the UV toolbar) measures existing islands
against the original texture dimensions. Choose a reference pose, inspect the
per-island results, then preview a target density for each island or for the
combined selection. To match surfaces with different skins, use
`model uv-density --surfaces` (see [texture density](MODEL_UV_DENSITY.md)). Apply creates one undo step. Review overlaps and coverage
before packing or exporting; density adjustments keep island centres fixed and
affect UVs across every pose. See [texture density](MODEL_UV_DENSITY.md) for
material defaults, repair diagnostics, limits and CLI examples.

#### Check UVs before export

1. In the UV view's toolbar, choose a problem in **UV problem overlay**:
   **Stretched faces**, **Overlapping faces**, **Flipped faces** or **Faces
   outside the tile**. Each has its own hatching, and the view's legend counts
   the faces. Set **UV stretch limit** for stretched faces (1.5 by default).
2. Choose **Select Shown Problems** to select those faces, or use **UV → Select
   Overlapping UVs**, **Select Flipped UVs**, **Select Stretched UVs** or
   **Select UVs Outside the Tile**. Selecting never changes the model.
3. Choose **Check UV Health** for a full report in the status line: every count,
   the largest texel-centre error, the vertices an MDL, MD2 or MD3 export would
   store against its limit, and, for a Quake MDL, whether GLQuake's skin flood
   fill reaches painted texels.

Faces on mirrored islands that share skin space with their other half are
reported as stacked mirror halves, not overlaps. Measurements use the
displayed pose and the skin's original size. See
[UV health](MODEL_MESH.md#uv-health) for how each problem is measured.

#### Unwrap along your own seams

1. Mark seams so every island you want can lie flat (a closed shape needs at
   least one seam).
2. Choose **UV → Unwrap (Seams Only)**, or set **Unwrap Method** to
   **Conformal (seams only)** and choose **Unwrap and Pack Faces**.

You get exactly one island per seam-bounded region, flattened with as little
angle distortion as the shape allows, at one density. To hold corners in
place, select them, place them where they should stay and choose **Pin UVs**;
an island with two or more pins keeps them exactly and flattens around them.
Pins are drawn as red diamonds and are saved with the model; **Unpin UVs**
removes them. Pinned islands stay where their pins hold them when the other
islands are packed. In vertex selection, the selected corners are also pinned for
that one unwrap. Turn off **Pack after a conformal unwrap** to keep the
islands where they land. A closed island or one that folds is refused with its
faces named; add a seam there.

#### Tidy UVs

In the UV controls on the **Surface** page (or the **UV** menu):

- **Weld UVs** joins split corners again, such as those **Detach UV Faces**
  split; **Weld Distance** joins corners that are slightly apart.
- **Stitch UVs** joins islands along the seam edges you select, as many pairs
  as you select at once. The largest island of each group stays where it is;
  the others turn and move into place without mirroring or scaling.
- **Align UVs** lines corners up on U or V, or straightens them.
- **Snap UVs to Texels** puts corners on texel centres of the MDL or MD2 skin,
  so the export keeps them exactly.
- **Turn islands when packing** lets **Pack Selected UVs** turn islands a quarter
  turn when that fits them larger; **Pack with surfaces sharing this material**
  packs those surfaces into the same skin.

After Weld, Align, Snap or the Quake front/back layout, **Adjust Last
Operation** (<kbd>F9</kbd> in the Blender profile, or the **View** menu) changes
its settings and replays it in place.

In the UV view, press <kbd>S</kbd> to scale or <kbd>R</kbd> to rotate the
selection (or your profile's keys), move the pointer or type a value, then press
<kbd>Enter</kbd>; <kbd>Esc</kbd> cancels.

#### Lay out a classic Quake skin

Choose **UV → Quake Front/Back Skin Layout** with the model facing +X. Faces
facing forward fill the left half of the skin and the rest the right half,
mirrored, so the MDL stores the outline's corners once as seam vertices. The
status line gives the vertices the MDL would store against its limit. Set the
MDL skin size first; Quake needs a width that is a multiple of 4.

#### Paint a skin over the UVs

1. Choose **Export UV Layout…** in the UV toolbar or the **UV** menu.
2. Check the size (the skin's original size by default), choose the surfaces,
   background, fill and line style, and a PNG, TGA or PCX file, or stage it in
   the open package.
3. Paint over the layout in **Textures** or any paint program.

For a Quake MDL, **Export Member…** and **Replace Member From Image…** on the
MDL page take a skin member out and back, mapped to the model's palette.

#### Paint the skin in Textures and bring it back

1. Select the surface and choose **Edit Skin…** in the UV toolbar or the **UV**
   menu. Textures opens the skin with a locked **UV guide** layer showing the
   UVs; hide it in the Layers panel when you want to see the skin alone.
2. Paint on the skin layer, then choose **Save Project**.
3. Back in **Models**, choose **Apply Skin** in the status strip. A Quake MDL
   member is replaced as one undo step; any other skin is staged over its
   package path. **Dismiss** keeps the model's skin.

Turn on **Apply Saved Skins Automatically** in the UV toolbar to apply every
save at once. The project is kept in the project's `.slopstudio/model-skins`
folder. If you export or stage from Textures yourself, hide the UV guide first.

#### Keep a painted skin after changing UVs

After unwrapping, packing, scaling or moving islands, or after subdividing,
cutting or rebuilding faces, choose **Transfer Skin…** in the UV toolbar. It
repaints the skin for the new UVs from the old one, then replaces the MDL
member as one undo step or stages the image over the old one. With **Match
faces** set to **Automatic**, faces that kept their corners are matched
directly and reshaped or new faces take the paint of the nearest part of the
old surface. Use it straight after those edits: moving vertices or other edits
end the chain.

### Design a prop

**Design Prop** builds a static prop from up to 32 boxes, cylinders and planes:

1. Add parts, then set their size, position and rotation in the **Part** tab.
2. In the **Surface** tab, set each part's material path and UV scale, offset
   and rotation. **UV checker** previews tiling without project textures.
   **Show Image** and **Show in Materials** open the material in the package.
3. Choose **Save Design…** to keep the editable `.model.json` source.
4. Choose **Export MD3…** or **Export OBJ…**, **Stage in Package**, or, with a
   Quake III map open, **Stage and Place** to also add an undoable `misc_model`
   entity.

Props have one frame and no animation, tags or collision mesh. MD3 vertices must
stay within -512 to about 512 units of the origin. **Edit as Mesh** turns the
design into an editable mesh for further work.

### Assemble models at tags

**Assemble** links models through their attachment tags, each part with its own
frame range, speed and phase. Choose **Add Part**, pick the model, parent tag
and offset, then **Apply**. Save the links as an `.assembly.json` file. From
there you can bake one pose into the Mesh Editor (**Bake Pose to Mesh**),
export a pose as OBJ, MD2 or MD3 or a sampled animation as MD2 or MD3, write a
Quake III `animation.cfg` (**Native Animation…**), and review and export a
Quake III player PK3 (**Player Package…**). Assemblies link separate models;
they are not skeletal animation, and game-side animation set-up is still up to
you.

**Attachment blend**, below the preview, sets how parent tags move between
stored frames, in the preview and in every bake. **Quake III renderer** blends
each tag axis the way the game does, so a fast swing or head turn looks as it will
in game, slight skew included. **Shortest arc** keeps the attached part rigid.
Binding native animation or opening a player selects **Quake III renderer**;
older assemblies keep **Shortest arc**. See
[Attachment blend](MODEL_ASSEMBLY.md#attachment-blend).

A part can also hang from a joint of a skeletal parent (MD5, IQM): choose
`joint:<name>` as its **Parent tag**, such as `joint:hand` for a weapon. For a
Doom 3 character, **Open Doom 3 Entity…** builds the recipe from the package's
`def/` files: the body, its `def_head` on the head joint and each `def_attach`
on its joint. See [Joint attachments](MODEL_ASSEMBLY.md#joint-attachments).

To keep the parts' collision in a bake, tick **Include part collision in bakes**:
each part's boxes and hulls are placed as the part is and named after it. See
[Part collision in bakes](MODEL_ASSEMBLY.md#part-collision-in-bakes).

#### Open an existing Quake III player

**Open Player…** turns a player of the current package or folder into a new
assembly in one step. Choose the player and one of its complete skins, then
**Open**. The assembly gets the player's three models, with upper on lower's
`tag_torso` and head on upper's `tag_head`, the chosen skin on each part and the
player's `animation.cfg` as its native animation. **Player Package…** is filled in
with the player's ID, icon, other skins and custom sounds, so you can change a skin
or fix a tag and publish the player again. A player missing a model,
`animation.cfg` or a complete skin says why it cannot be opened.

Nothing in the package changes. The new assembly is unsaved: save it beside the
package, not inside it. To bring in only an `animation.cfg`, use **Native
Animation… > Import from Package…**. See
[Opening a Quake III player](MODEL_ASSEMBLY.md#opening-a-quake-iii-player).

#### Publish a Quake III weapon

**Weapon Package…** writes a weapon's models into one PK3 at
`models/weapons2/<id>/`: the weapon, and optionally its first-person hand, its
spinning barrel and its muzzle flash. Build the weapon as an assembly with the
barrel on the weapon's `tag_barrel` and the flash on its `tag_flash`, choose the
part for each role, then **Review Package** and **Export PK3…**. The review
refuses a weapon without `tag_flash` and other missing tags, so the flash and
barrel cannot end up in the wrong place. **Detail levels** adds lower-detail
models beside each one, and **Weapon sounds** adds named sounds under
`sound/weapons/<id>/` for the weapon's game code to use. Set **Spin about X
(rpm)** on the barrel to see it roll in the preview, and clear **Show muzzle
flash** to see the weapon between shots. See [Weapon packages](MODEL_ASSEMBLY.md#weapon-packages).

#### Publish a Quake II player

**Quake II Player…** writes `players/<id>/` into a PAK: the body as `tris.md2`
with the 198 standard player frames, `weapon.md2` playing in step with it, each
skin and icon as a PCX in the game's palette, and optional sounds and view
weapons. Open the game's `pak0.pak` (or a package with `pics/colormap.pcx`) first
for the palette. A wrong frame count names the standard ranges so you can see
what is missing. Type `package:PATH` in any path to use a model, image or sound
already in the open package. See [Quake II player packages](MODEL_ASSEMBLY.md#quake-ii-player-packages).

#### Publish a Quake III player

**Player Package…** writes one PK3 with the lower, upper and head models, a skin
set and icon for every skin, `animation.cfg`, the materials they use and,
optionally, detail levels and custom sounds. Choose the **Player ID**, **Skin ID**,
**Head part** and icon, then:

- **Team skins (red and blue)** adds the skins team games use. Without them, team
  games show the default team model instead of yours. Give at least one part red
  and blue materials, as a stored [skin variant](manual/models.md#skin-variants) or a `.skin` file.
- **More skins** adds a row per skin. Leave a part's cell empty to use that part's
  stored skin variant of the same name, or its own materials; type a `.skin` path
  (or `package:PATH`) to use a file. An empty **Icon** reuses the package icon.
- **Detail levels** generates one or two lower-detail versions of each part, or
  uses each part's stored [detail levels](MODEL_LOD.md).
- **Custom sounds** takes a sound for any of the 13 player sounds (`death1` to
  `taunt`). Mono WAV is kept; other audio is converted to the 22,050 Hz mono WAV
  Quake III reads. Sounds you leave empty use the game's default sounds.

**Review Package** checks the package before you can export it: every skin must
cover every surface, and upper must have a `tag_weapon` for the player's weapon.
The review lists every file and notes anything the game will fill in, such as a
missing `tag_flag` or default sounds. See
[Native player packages](MODEL_ASSEMBLY.md#native-player-packages).

### Skin variants

**Skin Variants…** on the **Surface** page keeps named skins with the model, such
as `red` and `blue`. A variant gives some surfaces another material; the others
keep their own (primary) material.

1. Type a **Name** and choose **Add**.
2. Select surfaces, type a **Material** and choose **Set Material**. **Use
   Primary** puts a surface back to its own material.
3. Use **Show** to see a variant in the viewport without changing the model.
4. Choose **Apply** to keep the variants as one undo step, then save the source.

**Separate selected faces** and **Duplicate surface** give the new surface what
its origin wears in every variant, as Prepare for Target's splits do, so a split
part keeps its team colour.

**Export .skin…** writes the selected variant as a Quake III `.skin`, and
**Export Doom 3 Skin…** as a Doom 3 skin declaration. Doom 3 skins swap materials
rather than surfaces, so the review explains when a variant cannot be written that
way. Player packages use a part's variants for skins of the same name. See
[Skin variants](MODEL_SKIN_VARIANTS.md) for the rules and the
`model skin-variants` and `model skin-export` commands.

### Add collision

The Mesh Editor's **Collision** page creates static, oriented collision boxes:
add or fit a box to the selection, then move, rotate and size it. For round or
sloped props, **Fit New Hull** fits a convex hull instead, kept within the
**Hull budget** you choose (a map brush, or a Doom 3 trace model's 16 faces); it
moves, scales and animates like a box. **Fit New Animated Hull** fits a separate
hull in every frame, for props that bend or stretch.

For Doom 3, **Export ASE with Collision…** writes the model with one
collision surface per box or hull, so the game collides with those instead of the
render triangles, and warns when the open package's material scripts do not give
the collision material the `collision` keyword. **Export Doom 3 Clip Model…**
writes the selected volume for an entity's `clipmodel` key, and **Export Doom 3
.cm File…** writes a collision model file that Doom 3 reads beside a static model
instead of converting its surfaces. See [Doom 3 collision](MODEL_COLLISION.md#doom-3-collision).
**Export Collision Map…** writes the boxes as brushes in a separate `.map`
file, and **Place Collision in Level** adds them to the open Quake, Quake II or
Quake III map as one undoable edit. To fit a prop placed in the level, select its
model entity there and choose **Place for Selected Model Instance**: the boxes
follow the instance's position, angles and scale.

Placed collision remembers which model it came from. When you change the boxes,
choose **Refresh Placed Collision…**: it lists this model's collision in the open
level as **Current** or **Stale**, and replaces the set you choose in one undoable
edit, instead of adding a second set. The Levels **Checklist** warns when a placed
set is out of date with its model, even with the model closed. Moving the prop in
the level does not move its collision; refresh it afterwards. See
[Recorded placement and refresh](MODEL_COLLISION.md#recorded-placement-and-refresh).

### Export and build game files

| From | How |
| --- | --- |
| Models page | **Export OBJ** writes the current frame of the selected model. |
| Mesh Editor | In the **Model** menu, **Export MD3…**, **Export MD2…**, **Export MDL…** or **Export OBJ Frame…**; **Export Other Format** for **MD5 Mesh…**, **MD5 Animation of Clip…**, **MD5 Animations of All Clips…**, **Inter-Quake Model (IQM)…**, **RTCW Skeletal Model (MDS)…** and **ASE Frame…**; **Stage in Package** or **Stage and Place** for a package and map. |
| Command line | `model build` turns a `.mesh.json` or `.model.json` source into any of those formats (`--target` names the game); `model lod` writes Quake III detail levels; `model targets` lists the delivery targets or checks a model against them. |

Each export checks the limits of its delivery target first, and reports what
the format had to leave out:

- MD3 keeps every frame and tag; Quake III Arena and ioquake3 draw at most 999
  vertices and 1,999 triangles per surface.
- MD2 keeps every frame but needs a single surface (Quake II: up to 2,048
  positions, 4,096 triangles and 512 frames), and refuses models with tags.
- MDL keeps indexed skins and frame groups on a single surface (original Quake:
  up to 1,024 vertices and 2,048 triangles; QuakeSpasm: 2,400 and 4,096), and
  also refuses tags.
- MD5 mesh and IQM keep the joints and weights; a model without joints gets a
  single origin joint (MD5) or is written as a static mesh (IQM). They animate
  through joints, so edits to frames other than the bind pose do not carry
  over; the report lists them, and MD3 keeps them.
- MD5 joints cannot scale: the md5mesh carries bind scale in its weights, and an
  md5anim refuses a pose that scales a joint differently from its bind pose.
  IQM keeps joint scale but only four influences per vertex.
- **MD5 Animation of Clip…** asks which clip to write and at what whole frame
  rate, starting at the clip the current frame belongs to, and reviews the
  result first. **MD5 Animations of All Clips…** (**Export All Clips as MD5…** on
  the **Skeleton** page) writes one `<clip>.md5anim` per clip into a folder.
  **Stage in Package** with a `.md5anim` package path opens the same chooser,
  starting at the clip the path names, such as `walk.md5anim`.
- ASE and OBJ write one frame. OBJ has no material library and leaves out
  tags.
- MDL, MD2 and MD3 have no clip table: a game rebuilds clips from the frame
  names (`stand1`, `stand2` and so on). Clips named that way come back; other
  clip names, ranges and rates are left out, and so is a skeleton.

After an export or a package handoff the status line keeps the most important
note in view, and **Export Report…** beside the recovery controls lists every
note, with what the format left out first. To refuse such exports instead, turn
on **Refuse exports that leave data out** on the **Export** page: an export,
stage or set of detail levels that would leave data out then writes nothing,
and **Export Report…** lists what it would have left out. It matches
`model build --strict` and `model lod --strict`, and lasts while the editor is
open. See
[what each export keeps](MODEL_FORMATS.md#what-each-export-keeps-changes-or-leaves-out)
for the details per format.

#### Keep game files in step with the source

With a project open, every export and **Stage in Package** leaves a receipt in
the project: the source and its contents, the settings used, and the file
written. The **Outputs** list on the **Export** page shows what this source has
delivered and whether each is **Current**, **Source changed**, **Changed
elsewhere**, **Missing** or **Unknown** (exported from unsaved edits).
**Check Outputs** compares them again; **Refresh Stale** exports the stale ones
again from the saved source with the settings they were made with, and never
replaces a file someone else changed. `model outputs` does the same from the
command line (see [Model outputs and receipts](MODEL_OUTPUTS.md)).

The **Package path** starts as the game path the source was imported from, such
as `progs/player.mdl`, so staging puts the model back where it came from.

#### Place models in a level

The Levels page **Models** tab, the Mesh Editor's and **Design Prop**'s
**Stage and Place**, and `map place-model` all place models the same way:

- A Quake III map bakes MD3, ASE, MDC, MD2, OBJ, LWO and FM models into the map
  as `misc_model` (SlopMap3 reads them as q3map2 does), unless the entity
  definitions loaded in the Levels workbench declare only `misc_gamemodel`.
- A Quake or Quake II map places MDL and MD2 models as the class your loaded
  definitions use for models (`misc_model`, else `misc_gamemodel`). Other
  formats place with a warning that only source ports read them, and the studio
  says so when no loaded definition declares the class.
- An idTech4 map (Doom 3, Quake 4, Prey or The Dark Mod; Partial) places LWO,
  ASE and MD5 mesh models as a `func_static` with a `model` key, named
  automatically. A turn is written as `angle` for a yaw and as `rotation` for a
  pitch or roll; a scale other than 1 is refused, as these games have no model
  scale key. In the views, a `model` key can also name a model decl from
  `def/*.def`, and an entity with no `model` key shows its entityDef's model.
- Doom maps have no model entities.

**Stage and Place** uses the entity definitions loaded in the Levels workbench,
commits the new entity as one undoable map edit, selects it and frames it; if
the map was edited, undone or reopened while the model was being prepared,
nothing is staged or placed and you are asked to try again. The **Stage and Place** tooltip
names the formats the open map places.

Right-click a placed entity with a `model` key in a view or the object list for
**Show in Models**, which selects its model on the Models page, and
**Edit Source**, which opens its editable source when one is known.

#### Stage a model with everything it needs

**Stage in Package** stages the model the **Package path** names: an MD3
together with the detail levels the source stores, as one package step that one
undo removes, or one MDL, MD2, md5mesh, md5anim, IQM or ASE file. With **Stage
clips beside an MD5 mesh** (on by default) an md5mesh brings each clip as an
md5anim beside it; with **Stage skins beside an MD3** an MD3 brings
`name_default.skin` and one `name_variant.skin` per skin variant, as Quake III
loads a player part's skins. Each file is checked first (a safe path, shorter
than 64 bytes for MDL, MD2, MD3 and skins, and the format's own header).

Before anything is staged a review lists every file with its role and size and
whether it is **New**, **Replaces a package file** or **Replaces a staged
file**, the materials the model uses with their status in the package, and the
export notes. **Stage** stays unavailable while files would be replaced until
you choose **Replace existing package files**; **Cancel** leaves the package
plan as it was. `model stage` stages the same sets from the command line, adds
generated detail levels (`--lod`), clips (`--md5-clips`) and skins (`--skins`),
and reviews the materials against the package, reporting any that are missing.

#### Delivery targets

Engines and source ports accept different amounts of the same format: the
original Quake draws an MDL of 1,024 vertices, QuakeSpasm one of 2,400, Enemy
Territory an MD3 surface of 1,024 vertices where Quake III stops at 999, and
ioquake3 loads at most 128 IQM joints. Choose the game you are making the model
for, and every export, stage and set of detail levels is checked against it
before anything is written.

1. Open the **Delivery targets** button in the Mesh Editor header. It reads
   **ready**, **check** or **over** for MD3, MD2, MDL and, for skeletal models,
   IQM and MD5, with an icon for each.
2. Choose a target in **MD3 Delivery Target**, **MD2 Delivery Target**,
   **MDL Delivery Target** or **IQM Delivery Target**, and for skeletal models
   **MD5 Mesh Delivery Target** or **MD5 Animation Delivery Target** (Q2PRO's
   MD5 replacement models, for example). Each format starts at
   the target saved with the open project, else the one the game installation
   suggests (Q2PRO for `q2pro.exe`, for example), else its original engine (for
   IQM, the format's own limits). The installation is the one the project
   links, else one of the project's game, else the selected installation, as
   for releases and `model build`. The submenu's title says where the choice
   comes from.
3. Read the blockers listed under each format. Choose one to select what it is
   about: the faces past a surface's budget, the vertices outside the skin tile
   or MD3's range, or the surface. Its tooltip gives the fix. Or choose **Check
   Delivery Targets…** to check every limit across every frame and see each
   blocker with its fix and how close each count is to its limit.
4. Fix the blockers yourself, or let the studio prepare the model (below).
5. Export. An export the target refuses writes nothing; the status line says
   how many limits block it and **Export Report…** lists each with its fix.

**check** means a count taken before the writer shares seam vertices is over a
limit, or the model is too large to scan every MD3 frame as you edit; **Check
Delivery Targets…** gives the exact answer. A choice made in the editor lasts
while the editor is open; choose **Save Targets with the Project** to keep each
format's choice, and the **Refuse exports that leave data out** setting, with
the open project, where `model build` and `model lod` use them too. If the
project manifest cannot be read, nothing is saved and the status line names the
file: fix or restore it, then save again. The targets, their limits and where
each limit comes from are listed in [delivery targets](MODEL_TARGETS.md).

#### Prepare a model for its target

1. Open **Delivery targets** and choose **Prepare for MD3 · Quake III Arena…**
   (or the entry under another format with blockers).
2. Review the changes. Depending on the format they split a surface that is over
   its budget into surfaces that fit, join surfaces into the one MDL and MD2
   hold, decimate what cannot be split, move (or, when it is too large, scale)
   a model into MD3's coordinate range with its tags, and reduce the joint
   influences IQM cannot keep. Notes say what to know, such as an origin that
   moved, the skin variants that now cover a split surface's parts, or stored
   hand-made detail levels to rebuild; the end of the list says what would still
   block the target.
3. Clear a kind of change, such as **Decimate**, to leave it out; the review is
   prepared again without it.
4. Choose **Apply Changes**. Everything listed is one undo step, and the
   changed surfaces are selected. **Cancel** leaves the model as it was.

Names, skin sizes, frame counts, joints and features too small for MD3's
precision are left for you to change; the review and **Check Delivery
Targets…** list them with their fixes.

#### Detail levels

Quake III loads `name_1.md3` and `name_2.md3` beside `name.md3` and draws one
by distance; Enemy Territory also loads `name_3.md3`, and some games load none.
The source can own its detail levels, so they are reviewed, kept and staged with
the model.

1. Choose **Mesh > Clean Up > Detail Levels…**.
2. Set **Detail levels**, up to what the MD3 delivery target loads, and choose
   how each level is made: **Generated: keep a share of the triangles**,
   **Generated: reduce to a triangle count**, or **Hand-made model** with its
   file (**Browse…**). A hand-made level needs the base model's frames and
   surface names.
3. Choose **Review**. The table lists each surface's triangles per level, and
   the text below lists any problem the game would have with the set, such as
   a level with fewer frames, and the distance from which each level shows.
   **Show** displays a level in the viewport without changing the model.
4. Choose **Store in Source** to keep the levels in the source (one undo step;
   save to keep them), or **Export…** to write the base MD3 and its levels.

**Export Quake III Detail Levels…** writes the stored levels, or two halvings
when the source stores none. **Stage in Package** stages an MD3 with its stored
levels as one package step, and the level dependency review lists the levels a
package holds beside each model, so releases ship them. Every file is checked
against the delivery target before any is written; if one of the files already
exists, for example a hand-made `name_1.md3`, one question names every file
that would be replaced, and **Cancel** writes nothing. Afterwards **Export
Report…** lists each file's notes. To check a set that already exists, use
`model lod --inspect` (see [detail levels](MODEL_LOD.md)).

Writing or staging an MD3 replaces only the files written. When the folder or
package already holds detail files the game would load with the new model, such
as a `name_2.md3` from an older set, or an `.mdc` that Return to Castle
Wolfenstein and Enemy Territory load first, the status line and **Export
Report…** name them and say whether the game would read them wrongly. Write the
detail levels again, or remove those files. When the MD3 delivery target loads
fewer levels than the source stores, or none, **Stage in Package** stages the
model with the levels the target loads, and the report says which stay in the
source.

#### Keep constraints on a clip

To keep a hand on a prop, a head looking at a target or a foot planted while
you go on editing the motion, choose **Skeleton** > **Constraints and Layers…**,
pick the clip, set the **Kind**, **Joint** and **Target joint** or **Point**, the
sample range and **Weight**, then **Add Constraint**. **Weight keys** such as
`0:0, 12:1` blend a constraint in over the clip, and **Keep joints within their
limits** makes an IK constraint respect joint limits. To add motion on top of a
clip without touching its keys, key a layer in the same dialog: pick a
**Keyed joint** and **Layer channel**, set keys in the graph or with **Set
Key**, then **Add Layer**; the **Layer weight** channel fades the layer over
the clip. The clip re-evaluates its constraints and layers whenever you change
its keys, solve IK or paste a pose; **Bake Stack** turns the result into plain
samples again. See [constraints and layers](MODEL_ANIMATION_CONSTRAINTS.md).

#### Write game declarations

Games need more than the model file. Choose **Skeleton** > **Game
Declarations…** to generate a Doom 3 model declaration, QuakeC `$frame`
macros, a Quake II frame header, a GZDoom MODELDEF or, for a voxel opened
from a `.kvx`, a GZDoom VOXELDEF from the model, then **Copy** or **Save
As…**. For Doom 3, **Export Model Set…** writes the md5mesh, every clip as an
md5anim and the `.def` into a game folder in one step, and **Stage in
Package** stages the same files into the open package as one package step.

Footsteps, sounds and attack triggers belong on frames: choose **Skeleton** >
**Animation Events…**, pick the clip, **Add Event** and type the command, such
as `sound_body snd_footstep`. Doom 3 declarations write events as frame
commands. See [animation events and game declarations](MODEL_GAME_DECLARATIONS.md).

### Manipulate joints in the viewport

Choose a joint in **Skeleton**, or select **Joints** in the component table.
Use the move, rotate and scale handles; **Geometry** provides numeric values,
snapping, axes and pivots. G/R/S choose the joint handle tool. **Transform children**
moves descendants with the selected joint; turn it off to leave children in place.

The status line identifies the bind pose or the current clip/sample. Bind changes
preserve the mesh and animation; pose changes affect just the displayed sample.
Use **Edit Skeletal Animation** for a range. Previewing leaves the document
unchanged; release commits one undo step and Escape cancels. Changes to the frame,
joint or descendant option also cancel. Independently edited skin or attachment
poses are protected. Fit collision separately after posing.

**X-ray joints** reveals joints through the mesh. Turn it off to pick only visible
origins and bone segments; wireframe always reveals them. The hierarchy and table
provide keyboard access to hidden or overlapping joints. Named joint selection
survives undo, redo and recovery. See [viewport posing](MODEL_RIG.md#pose-joints-in-the-viewport)
for the shared CLI matrix option and current limitations.

### Paint skin weights

Open **Skeleton → Paint Skin Weights** after binding a surface. Choose a joint
and replace, add, subtract or smooth weights. Radius, falloff, visible/through
painting and a selected-row mask control coverage. Joint locks preserve existing
weights; an explicit remainder joint handles reducing a sole influence.

Release a stroke to validate and preview its skeletal poses. Escape cancels
pending coverage. **Undo stroke** and **Redo stroke** work inside the review
window; **Apply staged strokes** commits the batch as one editor undo step.
The weight table and **Paint rows** provide exact keyboard-accessible editing.
Cancel discards the staged batch. See [weight painting](MODEL_WEIGHT_PAINT.md)
for preservation rules, recipe replay and remaining limits.

### Transfer or mirror skin weights

Open **Skeleton → Transfer Skin Weights**. Choose a bound source and a destination
surface, nearest triangle or vertex matching, and a distance limit. For symmetry,
choose a mirror axis and direction; **Joint mapping** pairs exact names or existing
suffix pairs. Destination locks preserve chosen influences. Normal filtering
helps distinguish hard-normal seams and nearby layers; conflicting matches are
refused.

**Review** prepares the candidate without changing the source. Compare original
and resulting poses in **Preview**, inspect exact before/after **Weights**, then
**Apply** one undoable edit. Component selection can restrict an already bound
destination; an unbound destination needs a match for every vertex at full
strength. See [weight transfer](MODEL_WEIGHT_TRANSFER.md) for preservation,
mirroring, joint maps, export handoff and CLI options.

### Place a hand or foot

Open **Skeleton → Inverse Kinematics**. Choose a clip, an end joint
and an inclusive sample range. With **Two bones (exact)** its parent and
grandparent form the chain; for a spine, neck or tail choose **Chain (FABRIK)**
or **Chain (CCD)** and a **Root joint** further up.
Set the target in model units and a pole point on the desired elbow/knee side,
or put the 3D cursor on the spot in the viewport and choose **Target at 3D
Cursor**, or drag the target or pole with the move handle in **Preview**
(**Drag handle**); with **Key the dragged point at the preview sample**, each
drop keys the point at the shown sample so the solve follows an animated
target. To keep a hand on a moving prop, set **Target source** to
**Follow a joint**. **Apply joint limits** keeps the chain inside the limits
set with **Edit Skeleton > Set joint limits**, as Euler angles or, for
shoulders and hips, as **Swing and twist** limits.
**Require target** refuses unreachable poses; **Nearest reachable** clamps
without stretching and reports the remaining distance. Choose whether the
end keeps its orientation or follows the lower bone.

**Review** prepares a candidate in a cancellable worker. Compare before and
after samples in **Preview**, inspect numeric **Results**, then **Apply** one
undoable edit. Changed settings require another review. IK writes dense poses;
independent affected mesh/tag edits are protected. Refit collision and refresh
exports explicitly. See [inverse kinematics](MODEL_IK.md) for exact policies,
CLI use and remaining constraints.

### Edit animation curves

Open **Skeleton → Animation Curves**, choose a clip and joint, then **Capture
Sampled Motion**. Each joint has translation, unwrapped rotation and positive
scale channels. The **Keys** table and numeric fields insert, move and remove
keys and set step, hold-next, linear or cubic interpolation with automatic, clamped, free
or flat tangents. The **Curve** graph offers the same edits with keys and handles.

**Undo draft**, **Redo draft** and **Discard draft** act locally; the 256 newest
drafts are kept. **Review**
samples the curves and validates the resulting skin and attachments. Compare
original/result motion in **Preview**, then **Apply** one document undo step.
Save uses source schema 10 for hold-next curves, or schema 9 for other curves;
native game exports use dense samples.
**Rotation keys** switches a joint between Euler angles and quaternion keys,
which turn along the shortest arc without gimbal lock; the rotation channels
then show an angle view whose keys set quaternion keys.
**Copy Keys** (<kbd>Ctrl</kbd>+<kbd>C</kbd>) copies the shown channel and
**Paste Keys** (<kbd>Ctrl</kbd>+<kbd>V</kbd>) pastes copied keys or a copied
pose into the draft from the **Sample** field on.
To return to pose or IK tools, explicitly **Stage Bake Joint Curves**, review
and apply: motion remains, and undo restores the editable keys. See
[animation curves](MODEL_ANIMATION_CURVES.md) for controls, limits and CLI use.

For groups of keys, open **Skeleton → Edit Animation Keys**. Filter joints and
channels, select rows or an inclusive sample range, then choose retime, duplicate,
remove or reduce. Retiming changes sample times around a pivot and refuses key
collisions; reduction checks continuous channel error, including between samples.
**Review** reports key counts and changes, and previews the resulting motion.
**Apply** commits the whole selection as one undo step. **Copy Keys**
(<kbd>Ctrl</kbd>+<kbd>C</kbd>) copies the selected keys for **Paste Pose** in another
clip or model. See
[key groups](MODEL_ANIMATION_CURVES.md#edit-groups-of-keys) for tangent,
rounding, selection and tolerance rules, and the `model curve-keys` CLI.

To reuse or reverse motion, open **Skeleton → Transfer Animation Range**.
Choose source/destination clips, inclusive source bounds, destination start,
time scale and optional **Reverse source range** or **Match clip rates**.
Select joints/channels on **Tracks**, then **Review** the counts and whole-channel
changes. Inspect original/result destination poses, including adjoining
transitions, before **Apply**. The destination interval is replaced as one undo
step. Stored curves keep their shape; unkeyed motion is captured automatically.
Every mapped key must land on an integer sample. See
[range transfers](MODEL_ANIMATION_CURVES.md#transfer-or-reverse-a-range)
for boundary behaviour and the `model curve-transfer` CLI.

### Edit vertex animation frames

On the Mesh Editor's **Animation** page, **Frame range** works on whole
ranges of frames across every surface. Set **Range first frame** and **Range
last frame**, then choose **Move Frames** (with **Move to frame**),
**Duplicate Range**, **Delete Range**, **Reverse Range** or **Add Ping-Pong
Return**. Attachment tags, collision poses, MDL native groups and clip ranges
follow the frames, and each operation is one undo step. A disabled button's
tooltip says why it cannot run, for example on frames a skinned skeleton
drives.

MDL, MD2 and MD3 files have no clip table, so readers rebuild clips from frame
names such as `stand1`, `stand2`. The **Native clip check** line says which
clips will come back. **Name Frames From Clips** names the chosen clip's
frames, or every clip's, after the clip within 15 characters, starting at
**First frame number**.

The **Frame timeline** beside the frame list shows clips, MDL groups, the frame
range and the current frame. Click or drag to scrub, Shift-drag to select the
range; with the timeline focused, the arrow keys step, **Page Up** and **Page
Down** jump ten frames, and **Shift** extends the range. Turn on **Onion skin**
to see earlier frames dashed and later frames dotted in the 3D view.

To deliver a 30 FPS clip at Quake's 10 Hz, choose the clip, set **New FPS** under
**Resample and loop** and choose **Resample Clip**. **Close Clip Loop** removes
the jump from a cycle's last pose to its first. Skeletal clips have their own
**Resample Skeletal Clip** and **Close Skeletal Loop**; a skeletal clip's
events move with the resampled frames, so a footstep still sounds at the same
moment. A clip that keeps constraints or layers can be resampled to the same
number of frames, cross-faded or have its last frame replaced; for a new frame
count, bake its stack first.

To fix a few frames at once, select the vertices, set the frame range and use
**Range sculpt**: **Transform Selection Over Range** (with the **Geometry**
page's move, rotate and scale), **Blend Selection From Frame** or **Add Pose
Difference**, with a falloff over the range.

To bring in animation from Blender, export one OBJ per frame, then choose
**Import Frames…** under **Frame files** (set **OBJ up axis** to
**Y up** for Blender's default). An MD2, MD3 or MDL of the same mesh imports
all its frames. **Export Range as OBJ…** writes the range back out.

To make a tag follow a hand or muzzle, select its vertices, type the tag name
in **Attachment tags → Name** and choose **Follow Selection**. The tag
remembers its components, even through subdividing and other topology edits,
so after later edits **Refit Anchored Tags** fits it again; only deleting one
of its vertices or faces asks you to fit it afresh. **Geometry → Over the
frame range** makes the 3D view's move, rotate and scale cover the frame range
too, and the live preview shows each frame's share of the falloff. Opening an OBJ asks for its up axis,
scale, material library and loose-data handling. **Toggle Onion Skin** can be
bound to a key in your controls.

See [vertex animation frames](MODEL_VERTEX_ANIMATION.md) for the rules,
limits and the `model frames` command.

### Known limits

- No model format has been tested against real game files in bulk, and no
  MD5, IQM or ASE export has been loaded in the original games yet.
- MDC, MDS, MDM, MDR, Ghoul 2, Half-Life, Hexen II, Heretic II, LightWave and
  KVX models are read only; export them as MD3 or another written format.
- An RTCW MDS written from a model that came from MDS, MDM or MDX does not
  keep its torso blending; the export says so, and a strict export refuses.
- A model opened from a folder reads its companion files (a Ghoul 2 animation,
  Half-Life sequence groups, Doom 3 clips) only from its own folders: names
  that point elsewhere, at a network share or at a device are skipped and
  reported. A glTF that would need more than 256 MiB to decode is refused.
- Tangent-space normal bakes use one tangent frame per triangle, where Doom 3
  blends tangents between vertices; smooth low-poly surfaces can show faint
  facets in game. See [Baking Texture Maps](MODEL_BAKE.md).
- IK drag handles, layer weight curves and joint modal pointer-following
  remain planned. Two-bone and chain IK, persistent constraints and layers,
  clip import and retargeting, bone overlays,
  shared viewport handles and numeric joint,
  weight and skeletal pose tools are available.
  Game animation scripts (Jedi Academy `animation.cfg`,
  Wolfenstein scripts, GZDoom MODELDEF) are not read; Doom 3 `.def` frame
  commands are, and SlopStudio writes Doom 3, QuakeC, Quake II and GZDoom
  declarations.
- A skeletal clip too long for the editable frame budget on its own cannot
  join the working set: edit it through the skeletal tools, which preview one
  sample at a time. See [the working set limits](MODEL_SKELETAL_WORKING_SET.md#limits).
- On skeletal models, merged weights are an equal blend rather than weighted by
  distance, position tools make the frames they edit independent of the
  skeleton, and an unskinned surface must be bound before it can join a skinned
  one. See [Skin weights through mesh edits](MODEL_SKIN_PROVENANCE.md#limits).
- Modifier stacks, including a live mirror modifier, remain planned.
  [Spin](MODEL_SPIN.md) and [Rip](MODEL_RIP.md)
  provide bounded shared GUI/CLI workflows. [Knife](MODEL_KNIFE.md)
  cuts projected paths; [Bevel Edges](MODEL_EDGE_BEVEL.md) provides chamfers
  and rounded bands with joined corners. Both share GUI/CLI validation.
- The [modeller release checklist](MODELLER_RELEASE.md) lists what is still
  open.

### Command-line equivalents

```sh
slopstudio --cli model inspect ./id1/pak0.pak progs/player.mdl --json
slopstudio --cli model import ./prop.obj --output ./prop.mesh.json --dry-run --json
slopstudio --cli model import ./id1/pak0.pak progs/player.mdl --output ./player.mesh.json --dry-run --json
slopstudio --cli model build ./prop.mesh.json --output ./build/prop.md5mesh --dry-run --json
slopstudio --cli model build ./monster.mesh.json --all-clips --output-dir ./build/anims --strict --json
slopstudio --cli model controls --profile 3ds-max --section keys
```

<details>
<summary>All model commands</summary>

| Task | Command |
| --- | --- |
| Inspect a model, or export one frame as OBJ | `model inspect`, `model export` |
| List the formats the studio reads and writes | `model formats` |
| Import a model or design as an editable mesh | `model import` |
| Edit, select or run a mesh tool | `model edit`, `model select`, `model tool` |
| Check topology, UVs, intersections, or repair an import | `model topology`, `model uv` (`--health` for UV problems), `model intersections`, `model repair-import` |
| Surfaces, material slots, skins and appearances | `model surfaces`, `model slots`, `model skin`, `model materials` |
| Named skin variants and their `.skin` or Doom 3 skin files | `model skin-variants`, `model skin-export` |
| Tags, clips and collision | `model tags`, `model animations`, `model collision` |
| Edit, name, resample, import or export vertex animation frames; fit tags to the mesh | `model frames` |
| Joints, weights, bind poses, skeletal clips and the working set | `model rig`, `model pose`, `model skinning`, `model weight-paint`, `model weight-transfer`, `model ik` |
| Quake MDL skins and timing | `model mdl` |
| Editable skeletal keys, tangents and baking | `model curves` |
| Retime, duplicate, remove or reduce selected skeletal keys | `model curve-keys` |
| Copy or reverse a joint-motion range between clips | `model curve-transfer` |
| Inspect or even out texture pixels per model unit across UV islands | `model uv-density` |
| Assemblies, and opening or publishing a Quake III player | `model assembly` |
| Build game files or detail levels | `model build`, `model lod`, `model targets`, `model prepare` |
| Animation events and game declarations (Doom 3 `.def`, QuakeC, Quake II, GZDoom MODELDEF and VOXELDEF) | `model events`, `model declarations` |
| Persistent clip constraints and layers | `model constraints` |
| Controls profiles, and print, check, share or reset controls | `model profiles`, `model controls` |
| Recovery copies | `model recoveries`, `model recover` |
| Receipts of exports and staged models, and refreshing stale ones | `model outputs` |
| Stage a model with its detail levels or clips in a new package | `model stage` |
| Place a model in a Quake-family or Quake III map | `map place-model` |

</details>

See [Command line](manual/cli.md) for options and exit codes.

### Learn more

- [Mesh tools](MODEL_TOOLS.md) and [editable meshes](MODEL_MESH.md): every tool, limit and CLI option.
- [Vertex animation frames](MODEL_VERTEX_ANIMATION.md): frame ranges and names, resampling, the timeline and onion skin, range sculpting, frame import and tags that follow the mesh.
- [Skin weights through mesh edits](MODEL_SKIN_PROVENANCE.md): how edits keep, interpolate and mirror joint weights.
- [Native formats and skeletons](MODEL_FORMATS.md) and [modeller profiles](MODELLER_PROFILES.md).
- [Delivery targets](MODEL_TARGETS.md) and [detail levels](MODEL_LOD.md): each engine's limits, Prepare for Target and linked detail levels.
- [Animation events and game declarations](MODEL_GAME_DECLARATIONS.md): frame commands, Doom 3 `.def` and model sets (written or staged), QuakeC, Quake II and GZDoom MODELDEF and VOXELDEF output.
- [Model design](MODEL_DESIGN.md) and [model assemblies](MODEL_ASSEMBLY.md): props and linked models.
- [Model collision](MODEL_COLLISION.md), [material slots](MODEL_MATERIAL_SLOTS.md) and [skin variants](MODEL_SKIN_VARIANTS.md).
- [Modeller release checklist](MODELLER_RELEASE.md): what has and has not been verified.

## Audio

The **Audio** page lists the sounds in a package, draws their waveforms and
plays them. The audio editor cleans up, converts and delivers game-ready sound
effects, and multitrack sessions arrange several sounds into one.

Waveform editing and multitrack sessions open in tabs within **Audio**.
**Browser** returns to the sound list. Session mixdowns and recovery handoffs
select the receiving editor's tab in the same studio window.

> [!NOTE]
> **Status: Partial.** Browsing, waveform editing, analysis and delivery in
> each game's format work and have automated tests, but have not been proven
> in real projects. Playback needs Qt Multimedia, which Linux release builds do
> not include yet, and recording has not been tested with real audio hardware.

### Browse sounds

Choose **Audio** on the rail, or press <kbd>Ctrl</kbd>+<kbd>5</kbd>
(<kbd>Cmd</kbd> on macOS). The **Sounds** list shows the audio in the open
package, so open a package or a folder first (see [Packages](manual/packages.md));
**Go to File** (<kbd>Ctrl</kbd>+<kbd>P</kbd>) opens a loose sound's folder and
selects it. The filter takes words and terms such as `ext=wav size>1mb` or
`folder:sound/ambience`.

Select a sound to see its waveform and its **Format** tab: codec, channels,
sample rate, bit depth, bitrate and duration. **Metadata** shows the raw header
details. Compressed sounds show their header details in the browser; open them
with **Edit Sound** to see the decoded waveform. A WAV that declares more than
eight channels shows its format without a waveform.

| Format | Browse and play | Edit |
| --- | --- | --- |
| WAV: 8, 16, 24 or 32-bit PCM, 32 or 64-bit float | Yes | Yes |
| Doom digital sound lumps (DMX) | Yes | Yes |
| MP3, FLAC, Ogg Vorbis | Yes | Yes, decoded on import |
| Ogg Opus | Details; playback depends on your system | No |
| Doom PC speaker sounds, MUS, MIDI | No | No |

### Play sounds

Use **Play Sound** (<kbd>Space</kbd>), **Stop Sound** and **Loop Sound** above
the waveform, with **Volume** and a **Position** slider that also seeks within
compressed sounds.

Playback uses Qt Multimedia. Windows and macOS release builds include it; Linux
release builds do not yet, so the playback controls stay disabled there and the
**Volume** tooltip says the build has no audio playback. Everything else on
this page, including editing and export, works without it. If no output device
is available, SlopStudio reports a retryable error: choose an output in your
system's sound settings and press Play again.

### Edit a sound

1. Select a sound and choose **Edit Sound**, or choose **Open Audio…** to open a
   local WAV, DMX, MP3, FLAC or Ogg Vorbis file, a `.vsaudio` project, a
   `.vssession` session or a `.vstake` recording.
2. Drag across the waveform to select a range, or type exact start and end
   frames (the end is exclusive).
3. Apply edits, then save the project or export the result.

The editor works on a separate floating-point copy, so the source file or
package is never changed. **New…** (<kbd>Ctrl</kbd>+<kbd>N</kbd>) starts an
empty sound or a stretch of silence.

- Navigate: <kbd>Left</kbd> and <kbd>Right</kbd> move one frame and
  <kbd>Shift</kbd> extends the selection; **Zoom In**, **Zoom Out**,
  **Fit Sound**, **Fit Selection** and <kbd>Ctrl</kbd>+wheel zoom down to single
  samples.
- Edit: **Copy**, **Cut** and **Paste** sit on the top command bar alongside
  **Edit** (**Trim**, **Delete**, **Fade In**, **Fade Out**, **Select All**,
  **Markers…** and **Select Loop**), **Effects** and **Analyze…**. **Copy**,
  **Cut** and **Paste** move exact samples between audio editors (sample rate
  and channels must match).
- **Effects**: **Insert Silence…**, **Mix Clipboard at Selection Start**,
  **Gain…** (-96 to +24 dB), **Normalize…** (to a peak, -1 dBFS by default),
  **Reverse**, **Convert to Mono**, **Convert Mono to Stereo**,
  **Invert Polarity**, **Remove DC Offset** and **Resample…**, which keeps
  pitch and duration.
- **Play Selection** (or **Play From Cursor** when nothing is selected),
  **Stop**, **Loop**, **Volume** and the zoom controls share one docked
  transport and view bar directly above the waveform; <kbd>Space</kbd>
  auditions while the waveform has focus.

Undo and redo name each edit and keep up to 32 steps. Long operations show
their progress and can be cancelled; a cancelled or failed edit leaves the
sound as it was.

### Save, recover and export

- **Save Project** (<kbd>Ctrl</kbd>+<kbd>S</kbd>) writes a `.vsaudio` project
  that keeps the exact samples, markers and selection; **Save As…** writes a
  copy.
- With **Keep local recovery copies** ticked, unsaved work is checkpointed in
  the background. **Recoveries…** in the editor, or **File** >
  **Recover Audio…**, restores a copy as an unsaved draft. **Settings** >
  **Appearance and Language** > **Startup and Recovery** controls checkpoints
  and the offer at start-up.
- **Export Audio…** (<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>E</kbd>) writes WAV
  as 8, 16, 24 or 32-bit PCM or 32-bit float, with optional dither for integer
  output. Exporting does not mark the project as saved.
- **Export WAV** on the Audio page writes the selected package sound as a
  separate 16-bit WAV.

Export and staging also offer game presets, which mix to mono and resample a
delivery copy while your project keeps its original samples:

| Preset | Output |
| --- | --- |
| Doom | DMX lump, 11025 Hz, 8-bit mono |
| Quake | WAV, 11025 Hz, 8-bit mono |
| Quake II, Quake III | WAV, 22050 Hz, 16-bit mono |

Cues and loops are kept where the format can hold them; the export summary says
what was left out. MP3, FLAC and Ogg Vorbis output are not offered.

### Put a sound in a package or map

- **Stage Sound** adds the result to the open package's staged changes: a WAV
  in a folder, PAK, ZIP or PK3, or a DMX lump in a Doom WAD with a sound name
  such as `DSDOOR` and no extension. Review and save it from **Packages**.
- **Stage & Place in Level…**, with a Quake II or Quake III map open in
  **Levels** and a folder, PAK, ZIP or PK3 package open, converts the sound to
  22050 Hz 16-bit mono, stages it, and adds an undoable `target_speaker` after
  you review its position, looping and target name.

Staged sounds play and open from the Audio page before you save. Save the map
and the package separately (see [Level editing](manual/levels.md) and
[Packages](manual/packages.md)).

### Analyse levels and loudness

**Analyze…** measures the selection, or the whole sound when nothing is
selected, without changing it: sample peak, RMS, DC offset and full-scale
counts per channel, plus true peak and integrated loudness. Untick
**Measure loudness** to skip loudness. The figures describe the sound before
any game conversion, so analyse an exported file to check what the game will
play.

### Multitrack sessions and recording

**Multitrack…** opens a `.vssession` session for arranging mono and stereo
clips on tracks, with fades, automation, buses and sends, up to eight effects
per track, **Tempo / Meter…**, **Range…** edits, and mixdown or **Export
Stems…**. The foldable right sidebar opens on a live **Mixer** tab for the
selected track (**Mute**, **Solo**, scrubbable **Gain** and **Pan**, **Master**
gain with a live peak meter, reset buttons, and quick links to **Effects…**,
**Routing…**, **Automation…** and **Meters…**), beside a **Session** tab for
timing, range, output device and recovery. **To Session** in the waveform
editor brings the current sound into a session. Sessions have undo, saves and
recovery like the editor.

A session offers two ways to record:

- **Single Take…** records one input to a `.vstake` file.
- **Record Tracks…** records up to eight armed tracks against the session's
  backing, with punch-in, repeated loop passes and a review step for picking
  takes.

Recording starts only when you press Record, and stopping keeps what was
captured. Single takes need Qt Multimedia, so they are not available in Linux
release builds; multitrack recording needs the build's native audio support,
and the dialog says when it is unavailable. On macOS, recording needs
microphone permission. Recording has not yet been tested with real audio
hardware, and MIDI, plugins and live automation recording are planned.

### Generate sound effects (optional)

**Generate** on the page header opens the Sound Generator. Choose
**The synthesizer, on this machine**, which needs no AI and makes the same sound
for the same description and seed, or **The sound model** (ElevenLabs or a
custom endpoint) after you turn AI on. Variants are trimmed, faded, normalised
and delivered in the game's format; play them, then choose **Save to Project**,
**Save and Place in Map** or **Open in Audio Editor**. See
[AI assistant](manual/ai.md#generate-levels-textures-and-sounds).

### Command-line equivalents

```sh
slopstudio --cli asset audio-wav ./pak0.pk3 sound/items/pickup.wav --output ./pickup.wav --dry-run
slopstudio --cli asset audio-edit ./sound.wav --operation normalize --db -1 --output ./normalized.wav --dry-run --json
slopstudio --cli asset audio-export ./sound.vsaudio --preset doom --output ./DSWIND.dmx --dry-run --json
slopstudio --cli asset audio-analyze ./sound.vsaudio --json
```

<details>
<summary>All audio commands</summary>

| Task | Command |
| --- | --- |
| Export a package sound as WAV | `asset audio-wav` |
| Inspect, import or convert to a `.vsaudio` project | `asset audio-project` |
| Create an empty or silent sound | `asset audio-new` |
| Edit samples | `asset audio-edit` |
| Deliver with a game preset | `asset audio-export` |
| Measure peaks and loudness | `asset audio-analyze` |
| Read or replace cues and loops | `asset audio-markers` |
| Work with multitrack sessions | `asset audio-session` |
| Review recordings | `asset audio-take`, `asset audio-recording` |
| Review or discard recovery copies | `asset audio-recoveries` |
| Generate a sound effect | `asset audio-generate` |
| Place a Quake II or III speaker | `map place-sound` |

</details>

These commands never open an audio device. See [Command line](manual/cli.md) for
options and exit codes.

### Learn more

- [Audio editor reference](AUDIO_EDITOR.md): formats, limits, sessions, effects and delivery.
- [Recording and review](AUDIO_DUPLEX.md): how multitrack recording works and its platform limits.
- [AI automation](AI_AUTOMATION.md#generating-sounds): how the Sound Generator works.

## Code, scripts and shaders

The **Code** page edits the text files in your project, such as QuakeC,
configs, shader scripts and entity definitions, with highlighting, search,
navigation and careful saves. The **Materials** page reads Quake III shader
scripts and checks the textures they use.

> [!NOTE]
> **Status: Partial.** The editor, project search and built-in navigation work
> and have automated tests, but have not been proven in real projects. Live
> diagnostics and semantic completion need a language server you install
> yourself. The Shaders page reads and checks scripts but cannot edit them
> graphically yet.

### Open files

Choose **Code** on the rail, or press <kbd>Ctrl</kbd>+<kbd>7</kbd>
(<kbd>Cmd</kbd> on macOS). The page header holds **New File**, **Refresh
Tree**, **Save**, **Build**, **Find in Project** and **Index Code**, while the
left sidebar folds down to its **Files** and **Outline** icon tabs and the
**Output** drawer along the foot stays collapsed until diagnostics, search
results or quick info need it. With a project open:

- The **Files** tab lists the project's source and text files. The list fills
  in the background; **Refresh Tree** scans again after you add files outside
  SlopStudio. Files you save or create here appear and update without a
  rescan. Right-click a file or folder (or press the **Menu** key) for
  **Open With**, **New File Here…**, **New Folder…**, **Rename…**, **Move to
  Recycle Bin**, **Find in Folder…**, **Reveal in File Manager**, **Copy Path**
  and **Copy Relative Path**. A renamed file stays open in its tab; Move to
  Recycle Bin asks first and never deletes a file outright.
- The **Outline** tab lists the functions, shaders or entity classes in the
  open file; select one to jump to it. In a file of more than about half a
  megabyte the outline and the built-in diagnostics stand down, as folding
  does, and say so; a language server's diagnostics still show.
- **Go to File** (<kbd>Ctrl</kbd>+<kbd>P</kbd>) opens any project file from
  anywhere in the studio. Your open tabs come first. Type a line after the
  name, such as `client.qc:120` or `client.qc:120:8`, to open the file there,
  or paste a full path to open a file from outside the project. On the Code
  page, shaders and entity definitions open here as text;
  <kbd>Shift</kbd>+<kbd>Enter</kbd> opens any choice as text, a map included.
- **File** > **Open File…** opens any text file, in the project or not.
  **File** > **Open Recent** > **Code Files** reopens a file here.
- Starting SlopStudio with `--open progs/client.qc:120` (or `:120:8`) opens
  the file on the Code page at that line, as a compiler prints it. When
  SlopStudio is already running, the file opens there instead; see
  [Open files from other tools](manual/code.md#open-files-from-other-tools).
- **New Text File** (<kbd>Ctrl</kbd>+<kbd>N</kbd> on this page) starts an
  untitled tab.

Each file opens in its own tab, and a dot marks unsaved changes.
<kbd>Ctrl</kbd>+<kbd>Page Down</kbd> and <kbd>Ctrl</kbd>+<kbd>Page Up</kbd>
move between tabs, and <kbd>Ctrl</kbd>+<kbd>W</kbd> or
<kbd>Ctrl</kbd>+<kbd>F4</kbd> closes one. Right-click a tab for **Close
Others**, **Close to the Right**, **Close Saved**, **Close All**, **Revert
File** and **Copy Path**; closing several files with unsaved changes asks once,
listing them. **Reopen Closed File** (<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>T</kbd>)
brings back the last files you closed, about twenty of them, at the caret and
scroll position they had. **Revert File** discards a tab's unsaved changes and
shows the file as last saved.

The breadcrumb bar above the editor shows the open file's folders; click a
folder to open another file from it. While **Code** is active, the encoding and
save state, caret **Ln** and **Col** (click to go to a line), language mode
(click, or use **View** > **Change Language Mode…**, to read the file as
another language), file problem counter and zoom readout sit in the studio
status bar along the foot of the window. This is how an untitled document
becomes QuakeC before it is saved. The choice is kept for the file in the
session.

When SlopStudio starts again it reopens the files that were open, each at its
caret, selection and scroll position, with the one that was in front in front.

#### Split the editor

**View** > **Editor Groups** > **Split Editor Right**
(<kbd>Ctrl</kbd>+<kbd>\\</kbd>) shows the current file in a second editor
group beside the first, at the same place. Both views are the same document:
an edit, **Undo** and the unsaved mark show in both, and saving either saves
it. Each group has its own tabs, caret, scroll and find bar, and a file can be
open in one group or both. Right-click a tab for **Split Right** and **Move to
Other Group**.

The group you last clicked or typed in is the active one, marked by a line over
its tabs: the readouts, **Problems**, the outline, find, Save, Go to Definition
and every other command act on its file, and a file you open goes into it.

| Action | Keys |
| --- | --- |
| Split Editor Right | <kbd>Ctrl</kbd>+<kbd>\\</kbd> |
| Focus Other Group | <kbd>F6</kbd> |
| Move to Other Group | <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>Right</kbd> or <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>Left</kbd> |
| Next or previous tab in the group | <kbd>Ctrl</kbd>+<kbd>Page Down</kbd>, <kbd>Ctrl</kbd>+<kbd>Page Up</kbd> |

Closing a tab closes that view; only a file's last view asks about unsaved
changes. A group left with no tabs closes, and **Join Groups** brings the
second group's tabs into the first without closing anything. Zoom, word wrap,
whitespace marks and sticky headers are the same in both groups, and folding
belongs to the file, so a fold shows in both views; with word wrap on, a file
shown in both groups of different widths wraps to the wider one. In a
right-to-left layout the second group opens on the left. The session keeps
both groups, their tabs and the active group.

#### Open files from other tools

`slopstudio --open <file>` opens a file from a terminal, a compiler's error
list or another editor. Give a place as compilers print one, such as
`progs/client.qc:120`, `client.qc:120:8` or `client.qc(120,8)`, and the file
opens on the Code page at that line and column. Repeat `--open` for several
files; a relative path is read from the folder the command runs in.

When SlopStudio is already running with the same settings, the files open in
that window, which comes to the front, and the new command ends at once. If a
question is waiting there, they open once you have answered it. A studio that
is busy and does not answer within about three seconds is left alone: a new
window opens the files instead and says why in its status bar. `--new-window`
always starts a separate studio. Studios of other users, and studios started
with another `--settings-file`, never receive each other's files. Windows may
only flash the studio's taskbar button instead of bringing it to the front.

Set up another tool to run the SlopStudio program with arguments like these:

| Tool | Arguments |
| --- | --- |
| A terminal, after a compiler names a place | `--open progs/client.qc:120` |
| Visual Studio Code task | `--open "${file}:${lineNumber}"` |
| Notepad++ **Run** | `--open "$(FULL_CURRENT_PATH):$(CURRENT_LINE)"` |

#### Scripts inside a package

Activate a script, config, shader, source file or a WAD's script lump (such as
`DECORATE`, `ZSCRIPT`, `MAPINFO` or `SNDINFO`) on the **Packages** page and it
opens here. An entry of a folder opened as a package is the file itself. An
entry of a PK3, PAK, ZIP or WAD opens as a copy whose **Save** stages your text
back into the open package, as **Materials** does: the tab is marked saved, and
the package file is written when you save the package. Right-click the tab for
**Reveal in Packages**. **Save File As…** offers the entry's own path under the
project. A path the package holds more than once opens read-only, since Save
could not tell which one to replace.

### Supported files

| Language | Files | Highlighting |
| --- | --- | --- |
| QuakeC | `.qc`, `.qh`, `progs.src`, `csprogs.src`, `menu.src` | Yes |
| Console config | `.cfg`, `.rc`, `.scr`, `.skin`, `KEYCONF` | Yes |
| idTech3 shader | `.shader` | Yes |
| Quake III menu script | `.menu` | Yes |
| Quake III arena and bot info | `.arena`, `.bot` | Yes |
| Map source | `.map`, `.ent` | Yes |
| Entity definitions (QuakeED, Doom 3, forge game data) | `.def`, `.fgd` | Yes |
| idTech4 material, GUI and script | `.mtr`, `.gui`, `.script` | Yes |
| idTech4 declarations | `.sndshd`, `.prt`, `.af`, `.fx`, `.pda`, `.lang`, `.guide` | Yes |
| ACS | `.acs` | Yes |
| DECORATE | `.dec`, `DECORATE` | Yes |
| ZScript | `.zs`, `.zsc`, `ZSCRIPT` | Yes |
| MAPINFO, SNDINFO and ANIMDEFS | `MAPINFO`, `ZMAPINFO`, `EMAPINFO`, `UMAPINFO`, `SNDINFO`, `ANIMDEFS` | Yes |
| DeHackEd and BEX patches | `.deh`, `.bex`, `DEHACKED` | Yes |
| Other ZDoom text lumps | `GLDEFS`, `MENUDEF`, `SBARINFO`, `TEXTURES`, `LANGUAGE`, … | Comments, strings and numbers |
| C and C++ | `.c`, `.cpp`, `.h`, `.hpp`, … | Yes |
| Python, Lua and Meson | `.py`, `.lua`, `meson.build` | Yes |
| INI settings | `.ini`, `.conf` | Yes |
| JSON | `.json`, `.slopworkspace`, `.sloppackage` | Yes |
| Plain text and others | `.txt`, `.md`, `.xml`, `.yaml`, … | No |

A Doom lump is recognised by its name with or without a suffix, so
`DECORATE`, `zmapinfo.txt` and `SNDINFO.lmp` all open in their language.
Comments, strings and code are read in one pass along each line: `//` inside a
string, or `;` between console commands, is never taken for a comment.
**Toggle Line Comment** uses each language's own comment, such as `//` in
Quake III menus and `#` in DeHackEd patches.

A file larger than 256 KiB is highlighted a slice at a time, the lines in view
first, so it opens at once and you can keep reading and typing while the rest
is coloured. The activity ring beside the status bar's **Activity** button
turns until it is done. A theme change colours the open tab straight away and
each other tab when you next show it.

Files open in UTF-8 (with or without a byte-order mark), UTF-16 with a
byte-order mark, or as **8-bit (ISO-8859-1)** text. A file that is not valid
UTF-8, such as a QuakeC script with gold text in its `centerprint` strings or a
cp1252 comment, opens editable in the 8-bit mode and saves back byte for byte;
the readout names the encoding. An 8-bit file cannot hold a character above
U+00FF (such as €): **Save** says which line and column, and **Save File As…**
offers UTF-8 instead. **File** > **Reopen with Encoding…** reads the file again
as UTF-8, as 8-bit text (for 8-bit bytes that happen to read as UTF-8), or as
**DOS (CP437)**: the MS-DOS character set of Doom-era DEHACKED patches, readmes
and configs, whose box drawing, accented letters and signs then show as they
did in DOS. Every byte sequence is valid CP437, so it is never detected; you
choose it, and the tab keeps it when you save, reopen the session or recover
unsaved text. A DOS file holds only the 256 characters of its table, and
**Save** names the line and column of any other, as for 8-bit files.
**Edit** > **Convert Line Endings…** makes the next save use LF or CRLF (one
undoable change), and **Edit** > **Toggle Gold Text** switches the selection
between Quake's white and gold text in an 8-bit file. In an 8-bit file, gold
characters (bytes 0x80-0xFF) show in gold on a gold tint, readable in every
theme, and control characters that fonts draw as nothing, such as 0x85, show as
a small box holding their code; hover over one to read what it is, for example
"Gold 'A' (0xC1)". UTF-32, files with NUL
bytes and files over 4 MiB open read-only, with an explanation. Maps opened with **Go to File** or by dropping
them on the window go to **Levels**; the **Files** tab opens them here as text.
Entity definitions (`.def`, `.fgd`, `.ent`) opened from elsewhere become what
**Levels** checks maps with only when it has no definition path of its own;
otherwise they open here as text, and a notice offers **Use as Entity
Definitions**. A `.ent` file in a `maps` folder is a map's own entity lump and
always opens as text.

### Edit text

The editor indents new lines to match, one step deeper after an opening brace.
<kbd>Tab</kbd> types one step of the file's own indentation (a tab, or as many
spaces as the file indents by), and with several lines selected indents them
all; <kbd>Shift</kbd>+<kbd>Tab</kbd> outdents. In leading spaces,
<kbd>Backspace</kbd> takes a whole step away. <kbd>Home</kbd> goes to the first
character of the line's text, and pressed again to the very start.
<kbd>Shift</kbd>+<kbd>Enter</kbd> starts a new line as <kbd>Enter</kbd> does, so
no invisible line separator ever reaches the saved file; a pasted one becomes a
line break too. Because Tab indents, <kbd>Ctrl</kbd>+<kbd>Tab</kbd> and
<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Tab</kbd> move the keyboard focus out of
the editor.

When the file's folder, or one above it, has an `.editorconfig`, its settings
come first: `indent_style` and `indent_size` set what Tab types, and
`tab_width` how wide a tab is (4 otherwise). Hover over the readout at the
bottom of the editor to see which `.editorconfig` applies and what it sets.
Saving follows it too (see [Save your work](manual/code.md#save-your-work)).

Brackets and quotes close themselves: type `(` and you get `()` with the caret
inside, type `)` and the caret steps over it, and <kbd>Backspace</kbd> right
after `(` deletes both. <kbd>Enter</kbd> between `{` and `}` puts the brace on
its own line with an indented line between. Typing a bracket or quote with text
selected wraps the selection. Nothing closes itself inside a comment, and an
apostrophe after a word stays an apostrophe. **Edit** > **Text** >
**Auto-Close Brackets and Quotes** turns this off and on. Bracket highlighting
and **Go to Bracket** pass over brackets inside strings and comments.

| Action | Keys |
| --- | --- |
| Toggle line comment | <kbd>Ctrl</kbd>+<kbd>/</kbd> |
| Toggle block comment | <kbd>Shift</kbd>+<kbd>Alt</kbd>+<kbd>A</kbd> |
| Duplicate lines | <kbd>Ctrl</kbd>+<kbd>D</kbd> |
| Delete lines | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>K</kbd> |
| Insert a line below or above | <kbd>Ctrl</kbd>+<kbd>Enter</kbd>, <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Enter</kbd> |
| Join lines | <kbd>Ctrl</kbd>+<kbd>J</kbd> |
| Move lines up or down | <kbd>Alt</kbd>+<kbd>Up</kbd>, <kbd>Alt</kbd>+<kbd>Down</kbd> |
| Expand or shrink the selection | <kbd>Shift</kbd>+<kbd>Alt</kbd>+<kbd>Right</kbd>, <kbd>Shift</kbd>+<kbd>Alt</kbd>+<kbd>Left</kbd> |
| Go to the matching bracket | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>\\</kbd> |
| Add a caret above or below | <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>Up</kbd>, <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>Down</kbd> |
| Select a column, up or down | <kbd>Shift</kbd>+<kbd>Alt</kbd>+<kbd>Up</kbd>, <kbd>Shift</kbd>+<kbd>Alt</kbd>+<kbd>Down</kbd>, or <kbd>Alt</kbd>+drag |
| Put a caret on every occurrence | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>L</kbd> |
| Fold or unfold a block | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>[</kbd>, <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>]</kbd> |
| Word wrap | <kbd>Alt</kbd>+<kbd>Z</kbd> |
| Go to line | <kbd>Ctrl</kbd>+<kbd>L</kbd> |
| Go to symbol | <kbd>Ctrl</kbd>+<kbd>T</kbd> |
| Zoom the editor | <kbd>Ctrl</kbd>+<kbd>=</kbd>, <kbd>Ctrl</kbd>+<kbd>-</kbd>, or <kbd>Ctrl</kbd>+wheel |

**Edit** > **Lines** also has **Sort Lines** (the selected lines, ignoring case
first) and **Trim Trailing Whitespace** (the selected lines, or the whole file);
**Edit** > **Text** has **Upper Case** and **Lower Case** (the selection, or the
word at the caret); **Edit** > **Selection** has **Select to Bracket**. Each
edit is one undo step, and a read-only copy says why it cannot be changed.
Expand Selection widens in steps: the word, the inside of the quotes or
brackets around it, those quotes or brackets too, the line, the block, then the
file.

With several carets (added with the keys above, a column dragged with
<kbd>Alt</kbd> held, or one on every use of a name), typing, <kbd>Backspace</kbd>,
<kbd>Delete</kbd>, <kbd>Tab</kbd>, <kbd>Enter</kbd> and the arrow keys act at
each caret. As with one caret, a run of typing undoes in one step, and so does a
run of <kbd>Backspace</kbd> or <kbd>Delete</kbd>; moving the carets starts a new
step. Pasting as many lines as there are carets gives one line to each. <kbd>Esc</kbd>, a click or any other key
goes back to one caret.

Besides `{ }` blocks, comments over several lines (QuakeED entity descriptions
among them) fold, and so do `#if` … `#endif` blocks in C, C++ and QuakeC.
You can also fold a block by clicking its marker in the line-number margin, or
use **View** > **Fold All** and **Unfold All**. **View** > **Sticky Headers**
keeps the first lines of the blocks you are scrolling through pinned above the
text. **View** > **Word Wrap** wraps long lines at the edge of the editor, and
**View** > **Show Whitespace** marks spaces, tabs and line ends; SlopStudio
remembers both, and auto-close, between sessions. Code always reads left to
right, also when the studio's language is written right to left.

### Find and replace

- <kbd>Ctrl</kbd>+<kbd>F</kbd> opens the find bar. <kbd>Enter</kbd> or
  <kbd>F3</kbd> finds the next match, <kbd>Shift</kbd>+<kbd>Enter</kbd> or
  <kbd>Shift</kbd>+<kbd>F3</kbd> the previous one, and <kbd>Esc</kbd> closes
  the bar. Every match in view is shaded, and the bar counts them ("3 of 12").
  A search that finds nothing, as while a word is half typed, leaves the caret
  and the view where they were.
- The buttons beside the field narrow the search, and SlopStudio remembers
  them: **Match case** (Aa), **Whole word** (ab: `self` no longer matches inside
  `self_health`), and **Regular expression** (.\*), matched within each line,
  such as `item_\w+` or `^\s*void\(\)`.
- **In selection** (≡) keeps the search, and Replace All, inside the selected
  text. Select several lines before <kbd>Ctrl</kbd>+<kbd>F</kbd> or
  <kbd>Ctrl</kbd>+<kbd>H</kbd> and it turns on by itself; the range is tinted
  while the bar is open, and closing the bar turns it off.
- <kbd>Ctrl</kbd>+<kbd>H</kbd> adds **Replace with**. **Replace**
  (<kbd>Enter</kbd>) replaces the current match and moves on; **Replace All**
  (<kbd>Ctrl</kbd>+<kbd>Enter</kbd>) replaces every match as one undo step. With
  **Regular expression** on, the replacement can use `$1` or `\1` for a
  captured group, `$0` for the whole match, `$$` for a dollar sign, and `\n` or
  `\t` for a line break or a tab: find `seta (\w+)` and replace with `set \1`.
  A pattern that does not compile says what is wrong in place of the count.

To search the whole project:

1. Choose **Find in Project** (<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>F</kbd>).
   **Find** starts with the selection, or the name at the caret.
2. Type in **Find** and, if you like, set **Match case**, **Whole words**,
   **Regular expression** (with `$1` and `\1` in the replacement, as in the
   find bar), and **Include** or **Exclude** file patterns such as
   `*.qc;*.qh`.
3. Choose **Search**. Results appear in **Search Results**; activate one to open
   its file at that line.
4. To replace, tick **Replace with**, type the replacement (leave it empty to
   delete the matches) and choose **Search** again to review every change
   before and after, then choose **Apply Preview…**.

Applying checks that no file has changed since the preview. Open files receive
ordinary unsaved, undoable edits; other files are saved directly in their
original encoding and line endings. Searches include unsaved text in open tabs.

### Navigate code

| Action | Keys |
| --- | --- |
| Go to Definition | <kbd>F12</kbd>, or <kbd>Ctrl</kbd>+click |
| Show All Definitions | <kbd>Ctrl</kbd>+<kbd>F12</kbd> |
| Go to Project Symbol | <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>T</kbd> |
| Go back or forward | <kbd>Alt</kbd>+<kbd>Left</kbd>, <kbd>Alt</kbd>+<kbd>Right</kbd> |
| Find All References | <kbd>Shift</kbd>+<kbd>F12</kbd> |
| Complete Name | <kbd>Ctrl</kbd>+<kbd>Space</kbd> |
| Quick Info, Parameter Hints | <kbd>Ctrl</kbd>+<kbd>I</kbd>, <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Space</kbd> |
| Rename Symbol | <kbd>F2</kbd> |
| Next or previous problem | <kbd>F8</kbd>, <kbd>Shift</kbd>+<kbd>F8</kbd> |

Without a language server, these come from a project index of declarations.
**Index Code** on the page header builds it, and the **Index** tab shows its
results and keeps your place in them. The index is kept while you type: the
open files' current text stands in for their saved copies, so completion and
**Go to Definition** know a name the moment you have typed it. It is read again
from disk only after a save, a change outside the studio, **Refresh Tree** or
**Refresh Index**, or a switch of project, and only a scan you ask for is listed
in the Activity Center. A refresh reads only what changed: a saved file whose
size and modification time are the same as at the last scan is not read again,
a new or changed file is, and a deleted one drops out. The Index status says how
many files were unchanged. With no project open, a file's own folder is indexed,
not the folders below it; open a project to index all of it.

The **Index** tab also lists the project's **Build entry points**: `progs.src`
files, `Makefile`, `CMakeLists.txt`, `meson.build`, ACS scripts and `.q3asm`
lists. Activate a `progs.src` row to open it and build it with **Build**
(<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>B</kbd>); any other row opens the file.

**Go to Definition** opens the best definition straight away (a function body
before its prototype, a class before a comment naming it), and the status bar
says how many others there are; **Show All Definitions** lists them all. In Doom
3 scripts a qualified name (`map_test::open_door`, `monster_imp::attack`) is
looked up in its own namespace or object. **Go to Project Symbol** finds a name
in any project file. **Quick Info** and pointer
hints show a name's declaration and the comment above it (with a QuakeC
builtin's number); **Parameter Hints** show the call's declaration with the
argument at the caret marked. **Find All References** searches the name as a
whole word in the files of the open file's language (matching any case in
configs, shaders and entity files). Each row under **Search Results** says
whether the use is **code**, a **comment** or a **string**, and the definition
comes first, marked **definition**. **Rename Symbol** prepares the same search
as a replace preview, which you review before **Apply**. It renames the uses in
code only: uses in comments and strings stay as they are, and the status says
how many were left. Turn on **Include comments and strings** under **Search
Results** to rename those too; the preview is prepared again.
Completion offers the language's keywords, the project's names, and the open
file's own names outside its comments (and, in QuakeC, strings).

**Go to Definition** on a path follows it to the asset. Put the caret inside
the string of a `precache_sound`, `precache_model`, `setmodel`, `sound`, a
Quake III menu's image or model, an `exec` in a config, a DECORATE or SNDINFO
name, or on a stage's image in a shader (`map textures/base_wall/foo.tga`), and
<kbd>F12</kbd> or <kbd>Ctrl</kbd>+click opens it on its page: a sound on
**Audio**, a model on **Models**, an image on **Textures**, a shader on
**Materials**, a map on **Levels** and a script here. SlopStudio looks in the
project and the open package and, when neither has it, the game's own packages
(once **Package and Release** has indexed the installation); a list appears
when more than one place has it, and the status bar says when none does. A file in the game's own
packages opens by opening that package on **Packages**, so it is always listed
rather than opened straight away.

Right-click in the editor for **Go to Definition**, **Find All References** and,
in QuakeC, C and entity-definition files, **Find Maps Using Class**, which lists
under **Search Results** the project maps that place the class named at the
caret. In a `.shader` or `.mtr` file, **Preview in Materials** opens the script
on the **Materials** page with the material at the caret selected (it offers to
save your edits first, since Materials reads the saved file). In a `.map` file,
**Open in Levels** opens the saved map there. **Reveal in Files** selects the
open file in the **Files** tab. **Go To Line** (<kbd>Ctrl</kbd>+<kbd>L</kbd>)
takes a line, or a line and column such as `120:8`.

The index reads declarations, never comments, strings or function bodies:
QuakeC functions, builtins (with their numbers), prototypes, fields, globals,
constants and `$frame` names; C macros, types, struct members, enum values,
globals, prototypes and functions; shader names; entity classes from `.def`
and `.fgd` files (an FGD `@BaseClass` is listed as a base class); DECORATE and
ZScript actors, SNDINFO sounds, MAPINFO maps and editor numbers; Quake III
menus; config aliases and cvars; ACS scripts; Doom 3 script objects and GUI
windows. A QuakeC spawn function carries its `QUAKED` comment as its
description rather than appearing twice, and **Go to Definition** goes straight
to a function body before a prototype or an entity class.

The **Problems** tab lists what SlopStudio's checks find in the open file:
unterminated strings, unbalanced braces, unknown shader directives and
malformed key/value pairs. Braces and quotes inside comments, strings and (in
C, QuakeC, ACS and ZScript) character literals, vectors and `#` lines are not
counted. The last build's findings for the open file are listed too, each
with the stage that reported it, and so are a connected language server's.
Problems are underlined from the column where they start; hover over one to
read it. <kbd>F8</kbd> and the problem count above the editor go to the next
one, at its column. **This File** and **Project** at the top of the tab choose
the scope: **Project** adds the problems of every indexed file, with open
files checked as they are now rather than as saved. Right-click a problem to
**Copy** it or **Ask Assistant About This Problem**, which sends the lines
around it. `code check` runs the same checks from the command line.

### Save your work

**Save** (<kbd>Ctrl</kbd>+<kbd>S</kbd>) keeps the file's encoding, byte-order
mark, line endings and final newline, and **Save File As…**
(<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>S</kbd>) writes a copy. **Save All
Files** (<kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>S</kbd> on this page) saves every
open file with unsaved changes, such as the files a project replace edited,
without leaving the tab you are on; an untitled document asks where to go.

- When an `.editorconfig` applies, **Save** and **Save File As…** also do what
  it asks, as one step that **Undo** takes back: `trim_trailing_whitespace`
  removes spaces and tabs at the ends of lines, and `insert_final_newline`
  adds a final line break or removes it. An untitled document's first
  **Save File As…**, and the first save of an empty file such as one **New
  File Here…** made, also take its `end_of_line` (LF, CRLF or CR) and `charset`
  (UTF-8, UTF-8 with a byte-order mark, 8-bit or UTF-16). Files that already
  have content keep their own line endings and encoding.
- If the file changed on disk since you opened it, SlopStudio asks before
  writing; **Cancel** is the default and keeps both versions.
- When another program changes an open file, a tab without unsaved edits
  reloads by itself. For a tab with unsaved edits a notice above the page asks
  first, without moving you to it or stopping your work: **Reload** discards
  your edits, **Keep Mine** keeps them. When several such files change at
  once, such as after a branch switch, the one notice names them all.
- A deleted file can be written again from its tab with **Recreate**. A
  read-only preview that is deleted is not counted as unsaved, so closing it
  or quitting does not ask.
- Quitting with unsaved files asks once, listing them: **Save All**,
  **Discard All**, **Cancel**, or **Review Each…** to answer file by file.
- If the file is a map with unsaved edits in **Levels**, save or discard those
  edits first.
- Unsaved work is checkpointed every few seconds. After a crash, a notice says
  how many unsaved text documents can be recovered; **Review** (or **File** >
  **Recover Text Documents…**) lists the copies. **Recover** puts the edits back
  into the file's own tab, unsaved, when the file is unchanged since, so one
  Undo returns to the file on disk; otherwise it opens a draft whose
  **Save File As…** starts beside the original.

Builds, launches and releases read the files on disk. Before **Run Pipeline**,
**Build and Launch**, **Run Profile**, **Re-run Last Compile**, a Levels
compile, **Prepare Build Workspace** or **Package and Release** starts, any open
file with unsaved changes under the project, the build input's folder or the
map's folder is listed: **Save All and Build** saves them first, **Build Saved
Files** goes ahead with what is on disk, and **Cancel** starts nothing.

Saving also brings the other pages that read the file up to date, without a
**Load** or **Reload** by hand: an entity definition file (`.def`, `.fgd`,
`.ent`, or a `.qc` with `QUAKED` comments) that Levels reads is loaded again;
a `.shader` or `.mtr` refreshes the Levels camera's materials and its material
filters, and Materials reads the script again (where it has unsaved edits of
its own, its **Save** then asks before replacing your version); and the
**Script Outline** reads the script again when it shows it.

### Build QuakeC game code

**Build** on the toolbar (<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>B</kbd>) compiles
the `progs.src` beside the open file, or in the nearest folder above it inside
the project, with a QuakeC compiler you install (FTEQCC or GMQCC). The build
runs in the background and the Code page stays in front; the status bar says
when it finishes and how many problems it found. Press <kbd>F4</kbd> to step
through them: each opens its file here at the line and column the compiler
named. The build is the Build page's **QuakeC progs** pipeline, so its log,
command manifest and **Problems** list are there too. See
[Build QuakeC game code](manual/build-and-launch.md#build-quakec-game-code) for
installing the compiler and where the progs file goes.

### Connect a language server (optional)

A language server, such as `clangd` for C and C++, adds live diagnostics,
symbol information, parameter hints, smarter completion, formatting and
renaming. SlopStudio does not include or install one.

1. Open the **Language Server** tab below the editor.
2. Choose the server program by its full path, then enter the language
   identifier and the file extensions it handles.
3. Add any arguments, one per line, under **Arguments and log**. The same
   section takes **Initialization options** and **Settings** as JSON objects,
   for servers configured that way (clangd's `fallbackFlags`, such as
   `{"fallbackFlags": ["-Icode/game", "-DQAGAME"]}`, help a Quake III game
   folder that has no compile database).
4. Choose **Connect**. **Disconnect** stops the server. The command palette has
   **Connect Language Server**, **Disconnect Language Server** and **Restart
   Language Server** too; they act on the server for the open file's language.

Each project remembers its own servers, one **Profile** for each language,
such as clangd for the C game code and a QuakeC server for the progs. Choose
**Add Profile** and pick **C and C++ (clangd)**, **QuakeC** or **Another
Language**, then set it up as above; **Profile** switches between them and
**Remove Profile** forgets one (disconnect it first). Each profile connects on
its own, so several can run at once, and each file is served by the profile
whose extensions match it. A project with no profiles of its own shows the
**Studio default**, the setup you last connected; connecting, adding or
removing a profile, or turning on automatic connection, makes the set the
project's own. Profiles are kept in your settings on this computer, not in the
project, because program paths and the trust you give a program belong to you
and this machine.

The server runs with your account's permissions and sees the matching files in
your project, including unsaved text, so choose one you trust. It never starts
by itself unless you ask it to:

- Tick **Connect automatically for this project** to start this profile's
  server when the project opens one of its files, such as a restored tab or a
  file you open. Ticking it records the program's path and its SHA-256, shown
  beside the box.
- Before each automatic start the program is read again. If it has changed
  (an update, say), moved or gone, nothing is started: the tab, the status bar
  and the Activity Center say why. Choose **Connect** to approve the program
  as it is now, or clear the box.
- An automatic start is listed in the Activity Center as **Connect Language
  Server Automatically**. **Disconnect** keeps it from reconnecting until the
  project is opened again.

A new project stops the old project's servers. If a server exits unexpectedly it is restarted
automatically, at most three times in three minutes, each restart listed in the
Activity Center; after that the tab says so and waits for you. Work the server
reports, such as indexing a large tree, shows in the tab with its progress and
turns the status bar's activity ring. An open file the server cannot be given
(a read-only preview, or one past the size limits) is named in the tab and
left out, while the others stay shared; commands on it use the project index.
The log under **Arguments and log** grows at its end and keeps your place.
When the server finds no definition or no references (common without a
compile database), the project index answers instead and the status bar says
so. When connected, these commands use it:

| Command | Keys |
| --- | --- |
| Quick Info | <kbd>Ctrl</kbd>+<kbd>I</kbd> |
| Parameter Hints | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Space</kbd> |
| Format Document, Format Selection | <kbd>Alt</kbd>+<kbd>Shift</kbd>+<kbd>F</kbd>, <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>F</kbd> |
| Rename Symbol | <kbd>F2</kbd> |
| Code Actions | <kbd>Ctrl</kbd>+<kbd>.</kbd> |

Rename and code actions show every proposed change in **Search Results** before
you apply them. For the AI-based alternative, right-click in the editor and
choose **Ask Assistant About Selection** (see [AI assistant](manual/ai.md)).

### Inspect shader scripts

Shader scripts and Doom 3 materials have their own page: **Materials** on the
rail (<kbd>Ctrl</kbd>+<kbd>8</kbd>) previews them live and edits them as text
or as nodes; see [Materials and shaders](manual/materials.md). Its **Script Outline**
tab keeps the older tree view of one shader script: choose **Open Script**, or
type a path and choose **Inspect**.

The outline lists every shader with its stages, blend modes and the textures
it references. Textures missing from the open package are marked, so open the
game's or project's package first. The filter searches shader names, stages
and textures.

- Activate a texture row to show the texture, or a shader or stage row to open
  the script in **Code** at that line.
- Right-click a row for **Show Texture**, **Open in Code Editor**, and
  **Copy Shader Name** or **Copy Texture Path**.

The outline is read-only; edit scripts on the **Materials** tab or as plain
text in **Code**. `shader set-stage` on the command line changes one stage
setting and writes the result to a new file; the `material` commands cover
much more (see [Materials and shaders](manual/materials.md)).

### Command-line equivalents

```sh
slopstudio --cli code index ./mymod --find monster --json
slopstudio --cli code check ./mymod/progs
slopstudio --cli asset find ./mymod --find player --whole-word --include "*.qc;*.qh" --json
slopstudio --cli shader inspect ./scripts/common.shader --package ./baseq3 --json
```

<details>
<summary>All code and shader commands</summary>

| Task | Command |
| --- | --- |
| Index symbols and diagnostics | `code index` |
| Run the Problems checks on a file or folder | `code check` |
| Show the `.editorconfig` settings that apply to a file | `code editorconfig` |
| List project source files | `code files` |
| Check a file's encoding and hash | `code text-info` |
| Create, save or copy a file safely | `code text-create`, `code text-save`, `code text-save-as` |
| List or restore recovery copies | `code recoveries`, `code text-recover` |
| Use a language server without the GUI | `code language-server` |
| Search or replace across the project | `asset find`, `asset replace` (add `--regex` for a regular expression, with `$1` or `\1` in `--replace`) |
| Read a shader script and check its textures | `shader inspect` |
| Change one shader stage setting | `shader set-stage` |
| Build QuakeC progs from a `progs.src` | `build run quakec-progs --input ./src/progs.src --watch` |
| List entity classes, check a map's entities | `entity definitions`, `entity validate` |

</details>

The `code text-…` commands and `asset replace` only preview until you add
`--write`. See [Command line](manual/cli.md) for details.

### Learn more

- [Code editor reference](CODE_EDITOR.md): encodings, saving, recovery and limits.
- [Local language services](LANGUAGE_SERVICES.md): setting up servers and what each feature does.
- [Project search](PROJECT_SEARCH.md): scope, limits and partial writes.

## Build and launch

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

### Install the compilers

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

### Point SlopStudio at your compilers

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
[Projects and game installations](manual/projects.md#describe-the-project-with-a-manifest).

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

### Build a map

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

#### Relight an existing BSP externally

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

#### Build QuakeC game code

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

#### Build a Doom 3, Quake 4, Prey or The Dark Mod map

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

#### Make the project's own pipelines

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

#### Run a program of your own in a pipeline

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

#### When a build asks before running a program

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

### Fix build problems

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
ready to ask about; AI stays off unless you turn it on, as described in [AI assistant](manual/ai.md).

Known-issue explanations use the SlopMap2 3.1.0 audit and keep ericw-tools issue
numbers for reference. Reports fixed in that fork no longer add plan or map
preflight warnings. Platform requirements are guidance; retained historical
reports still need case-specific verification. Actual compiler warnings and
errors remain visible. A known issue that matches a warning or error the compiler
printed is added to the run's log as a note; it does not change how the run ended, and
a compile that printed no warnings ends as completed. See the [issue reconciliation](plans/ericw-tools-remaining-bugs-resolution.md)
for the evidence and remaining limits, including older/custom compiler builds.

SlopMap2's `-embedsettings` option can store effective lighting settings in the
BSP; it is opt-in. Keep SlopStudio's command manifests for the complete build.

#### Find a leak

A leaking map, one that is not sealed from the void, puts the leak at the top of **Problems**. With
the map open on the Levels page, activate the leak to draw the compiler's leak trail over the map and
frame it. If the compiler wrote no leak point file, the problem says so. A leak also stops the VIS
stage, because the compiler keeps no portal file to work from.

To draw a trail yourself, choose **Build** > **Load Leak Trail…** and pick a `.pts` or `.lin` file;
**Build** > **Clear Leak Trail** removes it. **Inspect Artifacts** on the Build header reads the
compiled BSP and any leak or portal file beside it.

### Launch the game

Launching needs a game installation profile; add one on the Workspace page first, as described in
[Projects and game installations](manual/projects.md#add-your-game-installations). SlopStudio launches the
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

#### Make your own launch profiles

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

#### Build again

- **Build** > **Run Last Build** runs again the build you ran last for the project, on the open map: the pipeline,
  with its launch when it was **Build and Launch**, or the compiler profile run with **Run Profile** in Levels. In the
  NetRadiant Custom profile it is <kbd>F5</kbd>, as in NetRadiant Custom, and **Build and Launch** has no key there.
- **Build** > **Re-run Last Compile** replays the open map's newest saved compile, the same program, arguments and
  folder, as TrenchBroom's **Re-run Compilation** does. **Run Profile** saves each run under
  `.slopstudio/compiler-runs` in the project, or beside the map with no project open, and the command is available
  once the open map has a saved run there. If saving your edits writes a new file, that file is compiled with the same
  profile instead. A saved run whose program is not one of your configured compilers asks first, as described in
  [When a build asks before running a program](manual/build-and-launch.md#when-a-build-asks-before-running-a-program).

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

#### Allow test maps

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

### Build and launch in one step

**Build and Launch** (<kbd>F5</kbd>, except in the NetRadiant Custom and NetRadiant profiles, where
F5 is **Run Last Build**) on the Build header runs the pipeline and, when it succeeds, launches the
game with the built map, with the same confirmation as **Launch Game**. This is the quickest edit,
build and test loop. The keys on this page are the defaults: an editor profile or your own key
choices can change them, and **Help** > **Keyboard Shortcuts** lists the keys in effect; the
button's tooltip shows its key in the profile you use.

### Share the result

- **Package Map** on the Build header releases the pipeline's map for players: its build, the files
  the engine loads beside it and every custom asset it uses, without the game's own files, with a
  readme and release notes. See [Package and release](manual/releases.md).
- **Add to Package** stages the built map into the open package under `maps/`, or compiled QuakeC at
  the package root, ready for Save As; see [Packages](manual/packages.md#save-a-new-package).
- **Copy Commands** copies every stage's command line, so the same build can run from a shell or CI.

For Quake-family and Doom 3 maps, **Build** > **Prepare Build Workspace…** captures the current map,
including unsaved edits, together with the open package or draft, as verified copies in a new folder.
Choose **Use in Build** to build from that snapshot, so the build uses exactly the assets you staged.
**Build** > **Publish Prepared Build…** then writes a PAK, PK3 or, for Doom 3, a PK4 that holds the
map with its dmap outputs, and **Build** > **Deploy Prepared Build…** reviews and installs that package
into a game folder, optionally launching it. A Doom 3 package is installed as
`zz_slopstudio_<map>.pk4`, so the game reads it before its own packages. Maps that use the game's own
materials may not prepare yet, because their dependency check does not read `.mtr` materials. See [prepared builds](LEVEL_EDITOR.md#prepared-builds-with-current-assets) for the
details.

### Command-line equivalents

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

### Learn more

- [Compiler integration](COMPILER_INTEGRATION.md): profiles, diagnostics, leak detection and the
  licence boundary.
- [Game installations](GAME_INSTALLATIONS.md): profiles and the read-only rule.
- [CLI strategy](CLI_STRATEGY.md): every `build`, `compiler` and `launch` option.

## AI assistant (optional)

SlopStudio can ask a text, image or sound model for help: questions about your
map, code or build, generated levels, textures and sounds, and proposed map
edits. All of it is optional, and nothing is sent anywhere until you turn it
on.

> [!NOTE]
> **Status: Partial.** The Assistant, the generators and the OpenAI, Claude,
> Gemini, ElevenLabs, local and custom connectors are implemented and tested
> offline against each provider's request and answer formats, but they have
> not been proven by users in real projects. The Claude Code, Codex and Custom
> Command connectors are tested against a stand-in program, not the real
> tools. The Local GGUF connector has a test that runs a small model, but only
> in builds with ggml when you name a model, so CI does not run it. Meshy,
> voice features and agentic workflows are Planned.

### AI-free mode

AI-free mode is on when you install SlopStudio. While it is on, no request goes
to any model, local or cloud, and the status bar shows **AI-free**. Editing,
building, packaging, validation, launching and the command line never need
AI, and every generator has a local path that works without it.

A project can also switch AI off for itself, whatever the studio setting:

```sh
slopstudio --cli project init ./mymod --project-ai-free on
```

A project can only make AI stricter; it never turns AI on. Run the same command
with `off` to remove the restriction.

### Choose connectors and models

Everything below is set in **Settings** > **AI and Automation**. Its first
group holds three switches:

- **AI-free mode** turns every AI feature off.
- **Allow cloud AI connectors** lets AI features use connectors that send
  requests off your computer: providers with your API key, Claude Code and
  Codex with your own login, and Custom Command. A project's first request to
  each of them waits for your approval (see
  [Preview and approve requests](manual/ai.md#preview-and-approve-requests)).
- **Allow agentic workflows** is Planned and does nothing yet; it can be opted
  into with either local or cloud connectors once enabled.

**Text Model** sets up the connector that the Assistant, **Generate Level**,
**Edit Map with AI** and `ai ask` use, one connector at a time:

| Field | What it holds |
| --- | --- |
| **Connector** | The connector whose settings are shown below. |
| **Model** | The model's name as the provider or runtime lists it. Choose **Models** to discover available models from the connector and populate auto-completion. For **Local GGUF Model (ggml)**, the `.gguf` file, which **Browse** picks. |
| **Endpoint** | The provider's or runtime's address; empty uses the provider's own. For Claude Code, Codex and Custom Command it reads **Program**: the tool's program, which **Browse** picks for Claude Code and Codex, or Custom Command's command line. The GGUF connector has none. |
| **Key Variable** | For API-key connectors, the environment variable name to read (customisable per provider) with **Refresh Keys** to re-read environment variables without restarting SlopStudio. |
| **Key** | Whether the API key variable was found. For Claude Code, Codex and Custom Command it reads **Sign-in**: the tool keeps its own login. |
| **Status** | What text features use now, and what stops them. |

- **Use This Connector** makes the connector shown the one text features ask.
  It becomes **Reasoning**, or **Local** while cloud connectors are off, so a
  cloud **Reasoning** connector stays chosen for when you allow them again.
  The button is hidden while text features already use that connector, and
  greyed, with the reason in its tooltip, when the settings rule it out.
  **Image Model** and **Sound Model** provide the same **Use This Connector**,
  **Key Variable**, **Refresh Keys** and **Key** controls.
- **Test Connection** asks the connector shown to reply OK and sends nothing
  from your project. It runs as a cancellable task in the **Activity Center**,
  with an inline **Cancel** button while running.
- **Ask Again Before Sending** forgets every approval.

**Preferred Connectors** chooses a connector for each kind of work:

| Row | What uses it |
| --- | --- |
| **Reasoning** | Every text feature. |
| **Image** | **Generate Texture** and `ai image`, with its model under **Image Model**. Only connectors that can draw pictures are listed. |
| **Audio** | **Generate Sound**, with its model under **Sound Model**. Only connectors that make sounds are listed. |
| **Local** | Text features while **Allow cloud AI connectors** is off. Lists **Local/Offline Runtime** and **Local GGUF Model (ggml)**. |
| **Planned capabilities (5)** | Collapsed by default: holds **Coding**, **Vision**, **Voice**, **3D** and **Embeddings** preferences reserved for upcoming features. |

An entry the settings rule out stays listed, greyed, with the reason after its
name and in its tooltip: **(needs cloud connectors)** for a connector that
leaves your computer while cloud connectors are off, and
**(not in this build)** for the GGUF connector in a build without ggml.

### Use a local model

A local runtime keeps every request on your computer and needs no key.

1. Start your runtime, such as Ollama, LM Studio or llama.cpp's server, and
   make sure it has a model.
2. Open **Settings** > **AI and Automation** and untick **AI-free mode**.
3. Under **Text Model**, pick **Local/Offline Runtime** in **Connector**, and
   type the **Model** name exactly as your runtime lists it (for Ollama, as
   `ollama list` shows it).
4. Leave **Endpoint** empty for Ollama's `http://localhost:11434/v1`, or enter
   your runtime's own address.
5. Choose **Use This Connector**.
6. Choose **Test Connection**. It asks the model to reply OK and sends nothing
   from your project.

For pictures, set **Preferred Connectors** > **Image** to
**Local/Offline Runtime**. Under **Image Model**, its **Endpoint** defaults to a
Stable Diffusion web UI, such as AUTOMATIC1111 or Forge, at
`http://127.0.0.1:7860`.

### Use your Claude or ChatGPT login

If you have a Claude or ChatGPT plan, SlopStudio can ask its models through the
tools you already sign in to, with no API key: **Claude Code** for Claude (for
example Opus 5.5), and **Codex** for OpenAI's models. Every text feature works
this way: the Assistant, both level generators, **Edit Map with AI**, and
**Test Connection**.

1. Install the tool and sign in once in a terminal: `claude auth login` for
   Claude Code, or `codex login` for Codex.
2. Open **Settings** > **AI and Automation**, untick **AI-free mode** and tick
   **Allow cloud AI connectors**. Your login still sends requests to Anthropic
   or OpenAI, so they count as cloud requests.
3. Under **Text Model**, pick **Claude Code** or **Codex** in **Connector**.
   **Model** is `claude-opus-5-5` for Claude Code unless you name another (or
   an alias such as `sonnet`); Codex uses its own default unless you name one.
   **Program** shows where the tool was found; choose **Browse** to use
   another copy.
4. Choose **Use This Connector**.
5. Choose **Test Connection**. It first checks that the tool is signed in and
   says how, then asks it to reply OK. If the tool is signed in with an API
   key, it warns you that requests are billed to that key, not to your plan.

SlopStudio runs the tool in a new, empty folder, so it can only answer:

- **Claude Code** runs in print mode with `--safe-mode`: no built-in tools,
  MCP servers, hooks, plugins, `CLAUDE.md` files, memory or saved session.
- **Codex** runs `codex exec` with `--ignore-user-config`, so your
  `config.toml`, with its MCP servers, hooks and plugins, is not loaded; your
  login still is. Its shell and other tools are switched off, it works in a
  read-only sandbox, and it runs with `--ephemeral` and `--ignore-rules`.
- Environment variables that would send requests elsewhere, or bill them to
  an API key, are not passed on. Claude Code gets no `ANTHROPIC_API_KEY`,
  `ANTHROPIC_AUTH_TOKEN`, `ANTHROPIC_BASE_URL`, `CLAUDE_CODE_USE_BEDROCK`,
  `CLAUDE_CODE_USE_VERTEX` or `CLAUDE_CODE_USE_FOUNDRY`; Codex gets no
  `CODEX_API_KEY`, `OPENAI_API_KEY` or `OPENAI_BASE_URL`. To use an API key,
  use the **Claude** or **OpenAI** connector; a **Custom Command** can run a
  tool any other way.
- Cancelling a request, or its timing out, ends the tool and everything it
  started, then removes the run folder.

SlopStudio never reads the tools' credentials. The first request from a
project shows exactly what will run, command and all, in the usual
**Send to …?** dialog. If a tool is too old for an option SlopStudio passes,
the request fails with "… is older than SlopStudio needs" and the command
that updates it.

**Custom Command** runs any other program that answers a prompt, such as
another vendor's command-line tool. SlopStudio cannot tell where the program
sends your prompt, so it counts as a cloud connector even when it runs on your
computer: it needs **Allow cloud AI connectors**, and the first request from a
project asks you first. Enter its command line as the **Program**, with
`{model}`, `{prompt_file}`, `{system_file}`, `{schema_file}` and
`{answer_file}` where the program expects them. **Model** fills `{model}`;
with no model set, `{model}` and the option before it, such as `-m {model}`,
are left out, so the program uses its own default. Without `{prompt_file}`,
the prompt goes to the program's standard input; without `{answer_file}`, its
standard output is the answer. For example, `gemini -m {model}` runs Gemini
CLI with the prompt on standard input. On Windows, name an `.exe`: tools that
npm installed as `.cmd` files work, other batch files do not.

These connectors answer text only. For pictures, set
**Preferred Connectors** > **Image** and its model under **Image Model**: OpenAI,
Gemini, a local runtime or a custom endpoint. For sounds, set **Audio** and its
model under **Sound Model**: ElevenLabs or a custom endpoint. Each generator
also has its own path with no AI.

### Run a GGUF model inside SlopStudio

> [!NOTE]
> **Status: Partial.** Only builds you make yourself with `-Dggml=enabled` can
> run GGUF models; the released packages are built without it.
> **Local GGUF Model (ggml)** still appears in every build's connector lists.
> In a build without ggml, **Preferred Connectors** greys it with
> **(not in this build)**, and its **Key** line and **Test Connection** say how
> to get the runtime.

A build made with `-Dggml=enabled` (see
[Building from source](manual/building-from-source.md#build-with-ggml)) runs a GGUF
language model on the CPU, with no server and nothing leaving your computer.
In other builds, run llama.cpp's own server and use **Local/Offline Runtime**
(see [Use a local model](manual/ai.md#use-a-local-model)).

1. Download a GGUF chat model. Small models are quick on a CPU but plan less
   well.
2. Untick **AI-free mode**. Under **Text Model**, pick
   **Local GGUF Model (ggml)** in **Connector**, then choose **Browse** next to
   **Model** and pick the `.gguf` file. There is no **Endpoint**.
3. Choose **Use This Connector**. With cloud connectors off it becomes
   **Local**, and a cloud **Reasoning** connector stays chosen for when you
   allow them again.
4. Choose **Test Connection**.

The model stays loaded between requests, and its file's SHA-256 is worked out
once. Answers are deterministic: the same question gives the same answer. The
context window is the model's own, up to 32,768 tokens, and the same for every
request. An answer stops at the output limit the feature asks for, at most
32,768 tokens, and says so only when it was actually cut. A request waiting
for another can be cancelled at once, and so can loading a model. When a
feature asks for a structured answer, such as a level plan, the model can only
write text that fits it. Text in your messages that spells out the model's own
control tokens is removed before the model reads it. Quake-MapGen plans with
its own grammar and records the model file's SHA-256 in its report.

### Use a cloud provider

1. Put your provider's API key in an environment variable for your user
   account (see the table below), then choose **Refresh Keys** in **Settings** >
   **AI and Automation** (or restart SlopStudio) so it can read it. You can also
   change the **Key Variable** name if your environment uses another name.
2. Open **Settings** > **AI and Automation**, untick **AI-free mode** and tick
   **Allow cloud AI connectors**.
3. Under **Text Model**, pick the provider in **Connector** and type the
   **Model** name your provider uses. Leave **Endpoint** empty to use the
   provider's own address. The **Key** line says whether the variable was found.
4. Choose **Use This Connector**. For generated pictures or sounds, set
   **Preferred Connectors** > **Image** or **Audio** too.
5. Choose **Test Connection**.

The ID is what the command line takes, as in `--provider claude-code` or
`--set-ai-reasoning local-gguf`.

| Connector | ID | What it does | Key variable | Status |
| --- | --- | --- | --- | --- |
| **OpenAI** | `openai` | Text questions and pictures | `OPENAI_API_KEY` | Available |
| **Claude** | `claude` | Text questions | `ANTHROPIC_API_KEY` | Available |
| **Gemini** | `gemini` | Text questions and pictures | `GEMINI_API_KEY` | Available |
| **ElevenLabs** | `elevenlabs` | Sound effects | `ELEVENLABS_API_KEY` | Available |
| **Custom HTTP Connector** | `custom-http` | Any OpenAI-compatible text or picture endpoint, such as a team proxy, and sound endpoints that take ElevenLabs' request | None | Available |
| **Local/Offline Runtime** | `local-offline` | Text and pictures from programs on your computer | None | Available |
| **Claude Code** | `claude-code` | Text questions, through your Claude plan | None: the tool's own login | Partial |
| **Codex** | `codex` | Text questions, through your ChatGPT plan | None: the tool's own login | Partial |
| **Custom Command** | `custom-command` | Text questions from any program you name; needs cloud connectors allowed | None | Partial |
| **Local GGUF Model (ggml)** | `local-gguf` | Text questions from a `.gguf` file, only in builds made with `-Dggml=enabled`, not in the released packages | None | Partial |
| **Meshy** | `meshy` | Listed for 3D and pictures; sends nothing yet | `MESHY_API_KEY` | Planned |

SlopStudio reads keys only from these environment variables. It never asks you
to type a key into the studio and never stores one in its settings, projects or
logs. Do not paste keys into a question, a map, a script or a context file. A
variable that is set but empty counts as missing.

A key is sent only over `https://`, or to an endpoint on your own computer. If
a connector that sends a key has an `http://` **Endpoint** on another machine,
such as a proxy on your network, nothing is sent and the message asks for an
`https://` address. An `http://` endpoint that needs no key still works.

### Ask the Assistant

Open the **Assistant** panel from **View** > **Assistant Panel** or the
command palette (<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>P</kbd>; press
<kbd>Cmd</kbd> instead of <kbd>Ctrl</kbd> on macOS). These open it with a
question already proposed:

- **Explain** on the **Build** page, or **Explain with Assistant** on a build
  problem, asks about the last build's problems.
- **Ask Assistant About Selection**, or **Ask Assistant About This File** when
  nothing is selected, asks about the code you right-click in the **Code**
  editor.

Then:

1. Use the inline connector picker beside the connection banner to switch
   configured text connectors without leaving the panel, or choose **Connection**
   to adjust settings.
2. Under **Send with the question**, tick what the model should see (the header
   shows an approximate token estimate), or choose **Attach File…** to include
   an additional text, code, shader or map file. Unchanged context items are not
   re-sent in full on follow-up turns in the same conversation.
3. Type your question in the auto-growing input box and choose **Send**
   (<kbd>Ctrl</kbd>+<kbd>Enter</kbd>). Answers stream live across HTTP, harness
   and local GGUF transports.
4. Read the answer, with its token counts (including cached tokens and reported
   cost where available) and the time it took. Each fenced code block offers
   **Copy code** and **Insert in Code** links, and each turn offers **Copy**,
   **Edit & Resend** or **Retry**.
5. Conversations are saved per project in the history dropdown at the top of the
   panel. **New** starts a fresh conversation while keeping the previous one in
   history; the delete button removes a saved conversation.

While the model works, the panel streams output as it arrives and the
**Activity Center** tracks the request; **Cancel** or <kbd>Esc</kbd> stops it.
If a request fails, the question is restored for editing and **Retry** sends it
again. External links in answers are shown and copied, never opened
automatically. In AI-free mode, the panel opens and explains which setting to
change.

### Choose what is sent

Only your question and the items you tick are sent, along with SlopStudio's
own instructions to the model. The page you are on decides what starts ticked:

| Item | What it contains | Ticked at first on |
| --- | --- | --- |
| Selected code, or the open file | The selection, or the file's text (in a long file, the few hundred lines around the caret), with the file's path, its language and numbered lines, so an answer can name a line; untitled files too | **Code** |
| Code problems | What the **Problems** tab lists for the open file | Never |
| The map | The open map's summary and health report | **Levels** |
| Selected map objects | The properties of the selection | **Levels** |
| Build log | The last build's problems and the last lines of each tool's output | **Build** |
| The project | The project manifest | Never |

Point at an item to preview its first lines. Before anything leaves, paths
inside your project become `<project>`, paths in your home folder become `~`
(with either slash, or the doubled backslashes of JSON and logs),
and text shaped like a common provider key becomes `***`. Long items are cut to
their first lines, and the request says so. The key check looks for known
patterns only, so review what you tick.

### Preview and approve requests

**Preview** shows the exact request, without your key, and sends nothing:
readable by default, or the raw request body. For Claude Code, Codex and
Custom Command it shows the command that would run, with the files and input
it would get; for the GGUF connector, what the model would be given.

The first time a project sends to an endpoint off your computer, SlopStudio
shows the request in a **Send to …?** dialog, where **Cancel** is the default
and **Send** sends it. The dialog says where the request goes: to the
provider, with your API key used only to sign in; to Anthropic or OpenAI
through Claude Code or Codex, which sign in with your own login in an empty
folder with their tools turned off; or to your custom command, which sends it
wherever it is set up to. The box below the request,
**Don't ask again for this project and** the host's name, is ticked; untick it
to be asked every time. For a custom command the approval covers that exact
command line: change the command, and SlopStudio asks again. **Ask Again Before Sending** in **Settings** >
**AI and Automation** forgets every approval. Endpoints on your own computer
(`localhost`, loopback addresses and `.localhost` names) never ask, because
nothing leaves it.

### Generate levels, textures and sounds

Each generator has a local way to work with no AI, and an AI way that uses the
connectors above:

| Command | Opens from | Without AI | With AI |
| --- | --- | --- | --- |
| **Generate Level…** | **Generate** on **Levels** | Rules on your computer plan the rooms, with either generator | The text model plans the rooms, and the plan is checked and repaired |
| **Edit Map with AI…** | **Edit with AI** on **Levels** | **Load Proposal…** replays a saved proposal | The text model proposes edits to the open Quake-family map |
| **Generate Texture…** | **Generate** on **Textures** | Starts from a picture of your own | The image model draws variants |
| **Generate Sound…** | **Generate** on **Audio** | The built-in synthesizer makes the sound | The sound model makes it |

Nothing is written or applied until you choose it:

- **Generate Level** shows a layout preview, the plan and its notes.
  **Open in Levels** opens the result as a new, unsaved map; **Save As…** and
  **Save Plan…** write files. With **Generator: Quake-MapGen**, **Details**
  adds **Analysis** (navigation, visibility, lighting and travel findings) and
  **Report**, and **Save Report…** replaces **Save Plan…**.
- **Edit with AI** asks you **What should change?**, then **Ask for Edits**
  lists each proposed edit as **Ready** or **Blocked**, with the reason.
  Untick any you do not want, then choose **Apply Checked**: each edit is an
  ordinary step you can undo. **Save Proposal…** keeps the list. Doom maps are
  not supported.
- **Generate Texture** shows its variants tiled 2 × 2 so seams show.
  **Save to Project** writes the chosen one where the game reads it,
  **Save and Apply to Map Selection** also puts it on the selected faces, and
  **Open in Texture Editor** continues by hand.
- **Generate Sound** lets you play each variant. **Save to Project**,
  **Save and Place in Map** (a `target_speaker` in a Quake II or Quake III map)
  and **Open in Audio Editor** take it further.

When you choose a generator's AI path (always, in **Edit Map with AI**), two
buttons appear:

- **Preview Request…** shows what would go to the model and sends nothing:
  for a provider, the request without your API key; for Claude Code, Codex
  and Custom Command, the command that would run, with the files and input it
  would get; for the GGUF connector, what the model on your computer would be
  given. If the connection is blocked, it says why.
- **AI Settings…** opens **Settings** > **AI and Automation**. Open generator
  windows follow any change to AI settings at once. When the text model is
  ready, **Generate Level** names it in its choice:
  **The text model:** followed by the connector and model.

Like the Assistant, each generator asks before its first request to an
endpoint off your computer. Saved textures and sounds record what made them in
the project's `.slopstudio/generated` folder.

### When a request cannot be sent

The Assistant, the generators, **Status** and **Test Connection** say what is
missing:

| Message | What to do |
| --- | --- |
| AI-free mode is on. | Untick **AI-free mode** in **Settings** > **AI and Automation**. |
| No connector is chosen. | Pick a **Reasoning** or **Local** connector, or choose **Use This Connector**. |
| … has no endpoint. | Enter the **Endpoint**; a custom connector has no default. |
| … sends to …, off this machine, and cloud connectors are not allowed. | Tick **Allow cloud AI connectors**, or use a local runtime. Claude Code, Codex and Custom Command always need it. |
| No model is set for … | Type the **Model** name. |
| … needs an API key in the … environment variable, which is not set. | Set the variable, then choose **Refresh Keys** in **Settings** > **AI and Automation** (or restart SlopStudio). |
| This connector sends an API key, so its endpoint must be an https:// address unless it is on this computer. … | Change the **Endpoint** to an `https://` address, or to one on your own computer. |
| … was not found (looked in: …). | Install Claude Code or Codex, or choose **Browse** next to **Program** and pick the program. |
| … is not signed in. | Run `claude auth login` or `codex login` in a terminal. |
| … is older than SlopStudio needs … | Update the tool: `claude update` for Claude Code, `npm install -g @openai/codex@latest` for Codex. |
| No command is set for Custom Command. | Enter the command line as the **Program**. |
| … is a batch file SlopStudio cannot run safely. | Point **Program** at the `.exe`, or at `node` and the tool's script. |
| This build of SlopStudio has no ggml runtime. | Use a build made with `-Dggml=enabled`, or run llama.cpp's server and use **Local/Offline Runtime**. |
| No GGUF model file is set. | Choose **Browse** next to **Model** and pick a `.gguf` file. The same goes for "… does not exist" and "… is not a .gguf model file". |
| This project turns AI off in its manifest. | Run `project init` with `--project-ai-free off`, as shown under [AI-free mode](manual/ai.md#ai-free-mode). |

### Privacy at a glance

- AI is off until you untick **AI-free mode**, and a project can keep it off.
- Cloud providers, Claude Code, Codex and Custom Command also need
  **Allow cloud AI connectors**.
- Only your question and the items you tick are sent, with project and home
  folder paths shortened and key-shaped text removed.
- **Preview** and **Preview Request…** show the exact request without sending
  it.
- The first request from each project to each outside host needs your
  approval, and **Ask Again Before Sending** resets every approval.
- Keys come only from environment variables and are never stored or shown.
- Generated work is reviewed before anything is written or applied.

### Command-line equivalents

```sh
slopstudio --cli ai status --json
slopstudio --cli ai models --provider local-offline --json
slopstudio --cli ai test-connection --json
slopstudio --cli ai ask --prompt "why does qbsp report a leak?" --context-file build/qbsp.log --stream --dry-run
```

`--dry-run` prints the request without your key and sends nothing. A command
that would send to an endpoint off your computer stops until you add `--yes`.
`ai status` prints `Text:`, `Images:` and `Sounds:` lines that say what each
feature would use now, and a `Connectors` list that gives each one's
`Status`: Available or Planned. `ai test-connection` checks that Claude Code
or Codex is signed in before it asks, as **Test Connection** does.

`--provider` takes a connector ID from the table under
[Use a cloud provider](manual/ai.md#use-a-cloud-provider). Text commands also take
`claude-code`, `codex`, `custom-command` and `local-gguf`; picture and sound
commands do not. For `claude-code`, `codex` and `custom-command`,
`--endpoint` is the program or command line; for `local-gguf`, `--model` is
the `.gguf` file:

```sh
slopstudio --cli ai test-connection --provider claude-code --json
slopstudio --cli ai ask --provider claude-code --model sonnet --prompt "why does qbsp report a leak?" --context-file build/qbsp.log --yes
slopstudio --cli map generate --generator quake-mapgen --prompt "Quake 2 deathmatch, 8 rooms" --planner ai --output maps/qmg.map --report maps/qmg.json --yes
```

<details>
<summary>All AI and generator commands</summary>

| Task | Command |
| --- | --- |
| Show AI settings, keys found and connectors | `ai status`, `ai connectors` |
| Discover available models for a connector | `ai models` |
| Check the text model answers | `ai test-connection` |
| Ask a question, with files as context (`--stream` for live output) | `ai ask` |
| Draw or edit pictures | `ai image` |
| Generate or plan a level | `map generate`, `map plan`; `--generator quake-mapgen` for Quake-MapGen, `--ranker ggml` in ggml builds |
| Propose and apply map edits | `map ai-edit` |
| Generate a texture, or its companion maps | `texture generate`, `texture derive` |
| Generate a sound effect | `asset audio-generate` |

</details>

Settings have matching options, such as `--set-ai-free off`,
`--set-ai-cloud on`, `--set-ai-reasoning claude-code`,
`--set-ai-model claude-code=sonnet`, `--set-ai-model local-gguf=<path to .gguf>`
and `--set-ai-endpoint codex=<path to codex>`. `--set-ai-local` takes only the
connectors that run on your computer, `local-offline` and `local-gguf`. After
saving, the command prints the same `Text:`, `Images:` and `Sounds:` lines as
`ai status`. The other `ai` commands, such as
`ai explain-log`, are early rule-based helpers that run on your computer and
send nothing. See [Command line](manual/cli.md).

### Learn more

- [AI automation](AI_AUTOMATION.md): connectors, generators and their design rules.
- [First-run setup](manual/first-run.md): the AI step of the setup checklist.

## Accessibility and languages

SlopStudio lets you change contrast, text size, colours, motion, focus
visibility and speech, and use the whole studio from the keyboard. This page
also covers interface languages, right-to-left layouts and region formats.

> [!NOTE]
> **Status: Partial.** Every option on this page is implemented and covered by
> automated tests, but testing with real screen readers, physical keyboards and
> each operating system is still to come. The interface is prepared for 47
> languages, but no translation is finished yet, so menus and messages appear
> in English.

### Open the settings

Choose **Settings** on the rail, or press <kbd>Ctrl</kbd>+<kbd>0</kbd>
(<kbd>Cmd</kbd> on macOS). Two categories hold these options:

- **Appearance and Language**: theme, text scale, density, typeface, spacing,
  language and region formats. <kbd>Ctrl</kbd>+<kbd>,</kbd> opens it directly.
- **Accessibility**: colour vision, focus and cursor, motion, timing, alerts,
  screen readers and text-to-speech. **Tools** > **Accessibility Settings**
  opens it directly.

Every option takes effect at once, except the language, and is saved with your
other preferences. The **Search settings** field on the Settings page
(<kbd>Ctrl</kbd>+<kbd>F</kbd>) finds an option by name, and <kbd>Enter</kbd>
moves to it. The first step of [first-run setup](manual/first-run.md) leads to the
same options.

### Theme and contrast

**Theme** offers **Dark** (the default), **System**, **Light**,
**High Contrast Dark** and **High Contrast Light**. **System** follows your
desktop's light or dark colours and, in builds made with Qt 6.10 or later, its
high-contrast mode. **View** > **Toggle High Contrast** switches between a
high-contrast theme and the standard theme of the same lightness.

Status never relies on colour alone: every state also has its own symbol and
words, such as **AI-free** in the status bar.

The saved theme and text scale apply before the studio finishes its initial
row layout. Startup prepares each page before styling its complete widget tree
to reduce repeated work; no extra preference is needed.

### Text size, density and typeface

- **Text scale** goes from 100% to 200% in 25% steps and scales text, icons and
  controls. **View** > **Larger Text**, **Smaller Text** and
  **Reset Text Size** change it in steps.
- **Density**: **Comfortable** gives larger click targets, **Standard** is the
  default and **Compact** fits more on screen.
- **Typeface**: **System typeface**, or any font installed on your computer,
  such as Atkinson Hyperlegible, Lexend or OpenDyslexic. Code keeps its
  fixed-width font; zoom the code editor with
  <kbd>Ctrl</kbd>+<kbd>=</kbd> and <kbd>Ctrl</kbd>+<kbd>-</kbd>.
- **Wider letter and word spacing** adds the extra space between letters and
  words that WCAG 2.2 asks layouts to cope with; many readers with dyslexia
  find it easier to follow.
- **Navigation** chooses how the rail on the left uses its width:
  **Collapse to icons automatically**, **Always show labels** or
  **Icons only**.

### Colour and focus

On **Settings** > **Accessibility**, under **Vision**:

- **Colour vision** recolours status colours so the states you can tell apart
  are the ones that differ: **Standard colours**,
  **Red-green safe (protanopia, deuteranopia)**,
  **Blue-yellow safe (tritanopia)** or **Monochrome (no colour)**. Text and
  contrast stay as they are.
- **Reduce colour saturation** softens accent, selection and status colours
  towards grey without lowering contrast.
- **Thick focus outline** draws the keyboard focus outline three pixels wide
  around every control.
- **Thick text cursor** draws a three-pixel text cursor, growing with the text
  scale.

### Motion and timing

Under **Motion and Timing**:

- **Reduce motion** replaces spinners and animated progress bars with plain
  status text, keeps every busy ring still (including the start-up screen's
  and the one beside the status bar's **Activity** button), opens the rail
  without sliding,
  switches pages without fading, lets the start-up screen go without a fade,
  and stops model animation playback.
- **Stop the text cursor blinking** keeps the cursor steady everywhere.
- **Status messages stay** sets how long status bar messages remain:
  **Standard**, **Three times longer** or **Until the next message**.

### Alerts and screen readers

Under **Alerts and Screen Readers**:

- **Announce results to screen readers** (on by default) asks your screen
  reader, such as Narrator, NVDA, JAWS, VoiceOver or Orca, to announce when a
  long task finishes or fails, and what the status bar reports, without moving
  focus. The Mesh Editor and the modeller's dialogs also announce their
  results and refusals (see
  [Use a screen reader, high contrast or reduced motion](manual/models.md#use-a-screen-reader-high-contrast-or-reduced-motion)).
- **Flash the taskbar when background work finishes** (on by default) flashes
  SlopStudio's taskbar or dock button when a long task ends while another
  window is in front.
- **Play sound cues for task results** (off by default) plays a rising tone
  when a task finishes, a level tone for a warning or cancellation, and a
  falling tone for a failure. Set **Cue volume** and try them with
  **Play Cues**.

Standard controls carry accessible names, and the map and model viewports,
charts and image previews describe their contents in text so a screen reader
can read them. Some custom controls do not report everything yet.

### Read aloud with text-to-speech

SlopStudio speaks with your computer's own voices; nothing goes to a cloud
voice service.

1. Under **Text to Speech**, tick **Read status changes aloud**.
2. Under **Read aloud**, choose what is spoken: **Long tasks that finish**,
   **Failures, warnings, and cancellations** (both on by default) and
   **Status bar messages**.
3. Choose a **Voice**, **Rate**, **Pitch** and **Volume**, then
   **Say Test Phrase** to hear them.

**Tools** > **Read Aloud** (<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>U</kbd>)
reads the selected text, the current line of an editor, the focused list row or
control, or else the latest status message, even when
**Read status changes aloud** is off. Press it again, or choose
**Stop Reading Aloud**, to stop. Password and key fields are never read. The
key works everywhere, the Levels 2D views and 3D view included, whichever
[editor profile](manual/editor-profiles.md) you use: profiles whose own editor uses
<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>U</kbd> for something else leave that
command without a key. If you give **Reset 2D Views** (TrenchBroom's key for
it) <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>U</kbd> yourself, a 2D view takes the
key only while that command can act there, and the key reads aloud everywhere
else.

| System | Speech engine | Notes |
| --- | --- | --- |
| Windows | Windows Speech API | Rate, pitch and volume all apply. |
| macOS | The system's `say` command | Pitch and volume follow the system voice settings. |
| Linux | Speech Dispatcher (`spd-say`), or eSpeak NG or eSpeak | Install one of them to hear speech. |

If no engine can be found, the **Text to Speech** section says why, and every
spoken message still appears on screen. Only the Windows engine has been
checked with real voices so far. To choose an engine, or to silence speech for
one run, set the `SLOPSTUDIO_SPEECH_ENGINE` environment variable to `sapi`,
`say`, `spd-say`, `espeak-ng`, `espeak` or `none`.

### Work from the keyboard

Every command in the menus can be run from the keyboard:

- The command palette (<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>P</kbd> or
  <kbd>Ctrl</kbd>+<kbd>K</kbd>) runs any command by name, such as
  **Toggle High Contrast** or **Larger Text**.
- <kbd>Ctrl</kbd>+<kbd>1</kbd> to <kbd>Ctrl</kbd>+<kbd>0</kbd> switch pages,
  <kbd>Ctrl</kbd>+<kbd>F</kbd> jumps to the page's search or filter, and
  <kbd>Alt</kbd>+<kbd>Left</kbd> and <kbd>Alt</kbd>+<kbd>Right</kbd> go back
  and forward.
- The rail shows its labels while the keyboard is in it, and access keys are
  always underlined in menus.
- In the code editor <kbd>Tab</kbd> indents, so <kbd>Ctrl</kbd>+<kbd>Tab</kbd>
  and <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Tab</kbd> move focus out of it.

**Help** > **Keyboard Shortcuts**, or **Keyboard Shortcuts…** on the
Accessibility settings, lists every command with its keys and the page they
work on. Select a command and choose **Change Keys…** to give it keys of your
own, or **Reset** to restore the default. Your keys take priority over the
level editor's profile keys (see [Editor profiles](manual/editor-profiles.md)).

Some controls inside pages are not yet reachable as commands, tab order has not
been checked everywhere, and a guided keyboard-only setup is still planned.
[A tour of the studio](manual/tour.md) lists the main shortcuts.

### Change the interface language

1. Open **Settings** > **Appearance and Language** and find
   **Language and Region**.
2. Choose a **Language**. The default, **System language** followed by your
   system's language name, follows your operating system whenever SlopStudio
   has that language.
3. Choose **Restart Now** in the notice that appears. The new language shows
   after the restart.

> [!IMPORTANT]
> The translation catalogues list every interface string in all 47 languages,
> but none has been translated and reviewed yet, so menus and messages stay in
> English whichever language you choose. Layout direction and region formats
> already follow your choice.

<details>
<summary>The 47 interface languages</summary>

English, Chinese (Simplified), Chinese (Traditional), Hindi, Spanish (Spain),
Spanish (Latin America), Arabic, French, Bengali, Portuguese (Brazil),
Portuguese (Portugal), Russian, Indonesian, Urdu, German, Japanese, Nigerian
Pidgin, Marathi, Vietnamese, Telugu, Hausa, Turkish, Punjabi, Swahili,
Filipino, Tamil, Persian, Korean, Thai, Malay, Italian, Gujarati, Amharic,
Kannada, Polish, Ukrainian, Romanian, Dutch, Greek, Hungarian, Czech, Swedish,
Bulgarian, Hebrew, Danish, Finnish and Norwegian Bokmål.

</details>

A pseudo-localisation catalogue, which accents and lengthens every string, is
also maintained so testers can check that layouts survive longer text; it is
not offered as a language.

### Right-to-left languages

Arabic, Urdu, Persian and Hebrew are right-to-left. After you restart into one
of them, the whole window mirrors, panels included. **Run Build Pipeline** and
**Launch Game** keep the same spacing at their leading edge in either direction.
The mirrored layout has been checked by automated tests, not yet by native readers.

### Region formats

**Region formats**, also under **Language and Region**, sets how numbers,
dates, times and sizes are written, separately from the language:
**System regional settings** (the default), **Match the interface language**,
or a specific region. A sample shows the result as you choose.

### Command-line equivalents

```sh
slopstudio --cli accessibility report
slopstudio --cli accessibility speak --test
slopstudio --cli localization report --locale ar --json
```

| Command | What it does |
| --- | --- |
| `accessibility report` | Prints every accessibility and language preference, the speech engine and its voice count. |
| `accessibility voices` | Lists the speech engine's voices. |
| `accessibility speak` | Speaks text, or the test phrase with `--test`. |
| `localization targets` | Lists the 47 languages, marking right-to-left ones. |
| `localization report` | Shows right-to-left coverage, formatting samples and translation catalogue status. |

Preferences can also be set with options such as `--set-theme`,
`--set-text-scale`, `--set-color-vision`, `--set-reduced-motion`, `--set-tts`,
`--set-locale` and `--set-region`; `--preferences-report` prints them. See
[Command line](manual/cli.md) for the full list.

### Learn more

- [Accessibility and localisation design](ACCESSIBILITY_LOCALIZATION.md): every option, the language list and test coverage.
- [Initial setup](INITIAL_SETUP.md): the first-run steps for language and accessibility.

## Command line

SlopStudio includes a full command line that runs the same services as the studio. Use it to script
package checks, builds and conversions, to run SlopStudio in CI, or to inspect files without opening
the studio. This page shows how to run it, the options every command shares, and how to use its
output in scripts.

> [!NOTE]
> **Status: Available.** The command line covers every studio area, from projects and packages to
> maps, models, builds and diagnostics, and shares its services and tests with the studio. Like the
> rest of SlopStudio, it has had little real-world use so far.

### Run the command line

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
| Built from source | `builddir/src/slopstudio`, or `builddir\src\slopstudio.exe` on Windows; see [Build from source](manual/building-from-source.md) |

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

### Start the studio with files

Without `--cli`, `slopstudio` starts the studio. These options choose what it opens:

| Option | What it does |
| --- | --- |
| `--open <path>` | Opens the file or folder as dropping it on the window does. Repeat it for several. A place as compilers print one, such as `progs/client.qc:120`, `client.qc:120:8` or `client.qc(120,8)`, opens Code at that line and column. When a studio with the same settings is already running, the files open there and the command ends at once. |
| `--new-window` | Starts a separate studio even when one is running, instead of handing `--open` to it. |
| `--settings-file <path>` | Uses this INI file for settings; only a studio with the same file receives forwarded files. |
| `--no-splash` | Leaves out the start-up screen. |

A running studio that does not answer within about three seconds is left alone and a new window opens
the files. See [Open files from other tools](manual/code.md#open-files-from-other-tools).

```powershell
slopstudio --open progs/client.qc:120 --open progs/world.qc
```

### Options every command shares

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

### Command families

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

### Common recipes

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
[Make the project's own pipelines](manual/build-and-launch.md#make-the-projects-own-pipelines).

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
[Build a Doom 3, Quake 4, Prey or The Dark Mod map](manual/build-and-launch.md#build-a-doom-3-quake-4-prey-or-the-dark-mod-map).

Ask a model through your Claude Code login, or build a level with Quake-MapGen:

```sh
slopstudio --cli ai test-connection --provider claude-code --json
slopstudio --cli ai ask --provider claude-code --model sonnet --prompt "why does qbsp report a leak?" --context-file build/qbsp.log --yes
slopstudio --cli map generate --generator quake-mapgen --prompt "Quake 2 deathmatch, 8 rooms" --output maps/qmg.map --report maps/qmg.json
```

`--provider` takes a connector ID from the table in [Use a cloud provider](manual/ai.md#use-a-cloud-provider),
such as `openai`, `claude`, `gemini`, `elevenlabs`, `local-offline` or `custom-http`; text commands
also take `claude-code`, `codex`, `custom-command` and `local-gguf`. For `claude-code`, `codex` and
`custom-command`, `--endpoint` is the program or command line; for `local-gguf`, `--model` is the
`.gguf` file. Map generation adds `--generator quake-mapgen` for Quake-MapGen, and `--ranker ggml`
ranks its layouts through ggml in builds made with `-Dggml=enabled`; the default, `scalar`, gives the
same scores. AI is off until you allow it; see [AI assistant](manual/ai.md).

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

More examples are on the pages for each area, such as [Packages](manual/packages.md),
[Package and release](manual/releases.md) and [Build and launch](manual/build-and-launch.md).

### Use JSON output in scripts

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

### Exit codes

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

### Model authoring commands

#### Dry runs, imports and auditing

Model authoring `--dry-run` performs the shared source-save checks and complete
serialisation without creating output files, directories or save locks. Model
sources, auxiliary files and package/draft inputs are protected through path
aliases, including hard links to files inside source folders. Ordinary in-place `.mesh.json` editing remains supported
by commands that allow it. See [save and review output](manual/models.md#save-and-review-output)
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
[Decode issues](MODEL_FORMATS.md#decode-issues).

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

#### Mesh, UV and vertex-frame tools

`model uv-density` inspects existing UV islands using `--texture-size N` or
`WIDTHxHEIGHT` and an optional `--reference-frame`; `--surfaces` with
`--texture-size-for SURFACE=WxH` measures several surfaces and skins together. Add `--target`,
`--mode individual|group` and a separate `.mesh.json` `--output` to match
density. `--faces` expands to complete islands; dry-run and output protection
share the editor's document service. See [texture density](MODEL_UV_DENSITY.md).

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
See [vertex animation frames](MODEL_VERTEX_ANIMATION.md#command-line).

`model uv --health` reports stretched, overlapping, flipped, collapsed and
out-of-tile faces, stacked mirror halves, the texel-centre error, native vertex
costs and the MDL flood-fill hazard without writing. `--fail-on` with a quoted
list such as `"overlap,flipped,stretch>2"` exits 4 when any listed problem is
present, for build scripts. See [UV health](MODEL_MESH.md#uv-health).

`model uv-layout` writes a skin template (PNG, TGA or PCX) to paint over, and
`model skin-transfer` repaints an old skin for new UVs from the sources before
and after a UV or face edit (`--mapping auto|faces|projection`; faces whose
topology changed are found by projection onto the old surface).
`model edit --operation uv-weld`, `uv-stitch`, `uv-align` and
`uv-snap-texels` run the UV operators; `uv-pin` and `uv-unpin` store pins that
`uv-unwrap --uv-method conformal` holds while it flattens seam-bounded islands; `model tool --tool uv-quake-frontback` lays out
a Quake front/back skin; `model mdl --operation export-skin` writes an MDL skin
member with its palette indices. See
[UV operators](MODEL_MESH.md#uv-operators) and
[UV layouts and skin transfer](MODEL_MESH.md#uv-layouts-and-skin-transfer).

`model curve-transfer` also requires an output different from its input,
including path aliases, even with `--overwrite` or `--dry-run`.

`model tool --tool knife` cuts paths in a chosen orthographic or perspective
projection. Supply `--path 'u,v;u,v'` or a JSON `--path-file`, optionally with
`--through` and `--faces`. The reference pose determines cuts across all poses;
dry-run, source protection and output validation match the editor. See
[knife options](MODEL_KNIFE.md#automate-a-knife-cut).

`model tool --tool bevel-edges` creates chamfers or rounded bands from explicit
edges. Use `--width`, `--segments 1..32`, `--roundness 0..1`, `--tile-size` and
`--reference-frame`; topology changes across every pose. See
[edge-bevel options](MODEL_EDGE_BEVEL.md#automate-an-edge-bevel).

`model tool --tool rip` opens selected vertices or connected edge chains using
`--side-face N` and `--offset x,y,z`. `--opposite` swaps sides and `--fill`
adds gap faces. `--offset 0,0,0` without `--fill` saves a persistent split
without movement. Filled gaps require movement. The authoring source retains
connectivity through subsequent mesh and UV edits. Topology covers every retained pose; see
[rip options and limits](MODEL_RIP.md#automate-a-rip).

`model tool --tool spin` makes curved face or open-border extrusions, or radial
face copies with `--duplicate`. Set `--centre`, `--axis` or `--axis-vector`,
`--angle`, `--steps`, `--tile-size` and optional `--no-close`. All poses share
the topology; see [spin options](MODEL_SPIN.md#automate-a-spin).

`model tool --tool edge-slide` moves selected edge chains by a signed rail
fraction (`--slide`) or reference-pose distance (`--distance`). Current/all-frame
scope, validation and guarded output match the Mesh Editor. See
[edge-slide options](MODEL_EDGE_SLIDE.md#automate-an-edge-slide).

`model tool --tool align` gives the selected vertices one coordinate:
`--axis x` (or several axes, such as `xz`) with `--value N` or
`--to centroid|min|max`; `--to median --value N` instead moves the selection
until its median takes the value. `model tool --tool snap-grid --grid STEP`
rounds them to the grid. Both move seam copies together, take `--frame all|N`
and `--mirror x|y|z` (mirror counterparts follow) and refuse an edit that would
collapse a face. See
[Align vertices](MODEL_TOOLS.md#align-vertices).

`model tool --tool connect --vertices a,b,c` joins a path of vertices with
straight cuts, and `--tool connect-edges --edges a:b,c:d --cuts N --slide F`
adds edges between selected opposite sides of quads. See
[Connect vertices and edges](MODEL_TOOLS.md#connect-vertices-and-edges).

`model tool --tool recalculate-outside --faces all` turns each connected piece
to face outward (`--inside` for inward); a one-sided piece, or nothing to
change, exits 4. See [Recalculate outside](MODEL_TOOLS.md#recalculate-outside).

`model tool --tool merge --merge target --target-vertex N` welds the selection
onto one vertex, `--tool transform ... --auto-merge D` welds what a move brings
together, and `--tool place --vertices a,b --positions x,y,z;x,y,z` sets exact
positions. See [Snapping and welding](MODEL_TOOLS.md#snapping-and-welding).

`model tool` reports faces a bevel, inset, spin or similar tool made cross as
`introducedIntersections` in JSON (and crossings with other surfaces as
`introducedCrossings`); `--refuse-intersections` refuses such an edit with
exit code 4. See [New intersections](MODEL_TOOLS.md#new-intersections).

`model tool --tool mark-sharp --edges a:b,c:d` makes edges hard for vertex
normals and `--tool clear-sharp` smooths them. See
[Hard edges](MODEL_TOOLS.md#hard-edges).

`model tool --tool delete --mode vertices|edges|faces` deletes faces around
the selection, `--tool dissolve-edges --edges a:b` merges the faces across
edges (`--keep-vertices` keeps the chain's vertices), and
`--tool limited-dissolve --angle 5` merges nearly flat faces. A delete that
would empty the surface, or an edge on a seam or border, exits 4. See
[Delete and dissolve](MODEL_TOOLS.md#delete-and-dissolve).

`model edit --operation transform-model` moves the whole model, with its tags,
collision boxes, skeleton and MDL eye position: `--offset`, `--rotate` and
`--scale` about `--pivot`, or `--origin bounds-centre|bounds-bottom|point`
(`--at x,y,z`). See [Transform Model](MODEL_MESH.md#transform-model).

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
[skin weights through mesh edits](MODEL_SKIN_PROVENANCE.md#what-the-editor-and-cli-report).

`model tool --tool add` on a skinned surface needs a binding for the new
vertices: `--bind-joint NAME` ties them rigidly to one joint and
`--bind nearest-bones` binds each to its closest bones. `--new-surface NAME`
adds the primitive as its own surface instead, unskinned unless a binding is
also given (the editor's **Add as a new surface**). Without a binding on a skinned surface the edit is refused with
exit code 4. See [binding new geometry](MODEL_SKIN_PROVENANCE.md#bind-new-geometry).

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
[frame edits on skeletal models](MODEL_SKIN_PROVENANCE.md#frame-edits-on-skeletal-models).

`model select --select loop` or `--select ring` with `--edges a:b,c:d` (no
`--edge`) grows every listed edge to its loop or ring and joins the results,
as **Select Edge Loops of Selection** and **Select Edge Rings of Selection**
do in the Mesh Editor; without `--edges`, the edges between two `--vertices`
grow, as in the editor's vertex mode. Add `--extend` to keep the given
selection, as the editor does. JSON adds `seeds` and `refused` (each edge
without a loop or ring, with its `reason`); the command exits 4 when no edge
grows or no seed is given. `--edge a:b` still seeds a single loop. See
[selection operators](MODEL_TOOLS.md#selection).

#### Skeletons, skinning and animation

`model weight-transfer` mirrors or transfers weights between surfaces using
nearest vertices or interpolated triangle samples, exact joint maps, locks and
bounded correspondence. It shares the GUI document service, guarded source
writes and dry-run validation. See [weight transfer](MODEL_WEIGHT_TRANSFER.md)
for all options and examples.

`model weight-paint` stages replace/add/subtract/smooth vertex weights with
joint locks and normalised remainders. Supply explicit surface, joint and
vertices, or replay a versioned coverage recipe; `--output .mesh.json` is
required. See [weight painting](MODEL_WEIGHT_PAINT.md) for options, examples
and atomic validation rules.

`model skinning` inspects influences, selects vertices by weight or issue, and
binds, rebinds, reduces or removes skinning. It shares the GUI review service,
guarded source outputs, dry-run and JSON diagnostics. See [skin weights and
binding](MODEL_SKINNING.md#automate-the-workflow) for options and examples.

`model rig` inspects and authors skeleton joints and selected vertex weights.
It supports `list`, `add`, `rename`, `reparent`, `remove` and `weight`, with
guarded `.mesh.json` outputs, `--dry-run`, `--overwrite` and JSON reports.
See [skeleton authoring](MODEL_RIG.md#automate-the-workflow) for options and
examples shared with **Edit Skeleton** in the Mesh Editor.

`model pose` manages skeletal clips, transforms bind joints and pose ranges,
copies joint poses and interpolates hierarchical motion. `--operation copy-out`
writes a pose or key copy to a file, `paste --clipboard` applies one (a copy
from another rig needs `--joint-map`), and `mirror` mirrors a range onto the
left/right partner joints, and `import --source FILE` adds a clip from another
file, exactly or with `--retarget`. Both commands share
the modeller's document service, guarded outputs and dry-run validation. See
[skeletal animation authoring](MODEL_RIG.md#author-skeletal-animation).
`model pose --operation working-set --clips a,b` chooses the clips baked into
editable frames (`-` keeps the bind pose alone; without `--clips` they are fitted
automatically), and its listing reports the working set. `model import` re-bakes
a skeletal model over the editable frame budget, reports `rebaked` and
`workingSet` in JSON, and takes the same `--clips` to choose instead. In both
commands a clip name or index that matches no clip, or names one twice, exits 2;
a choice over the budget exits 4. A model named relative to the working folder
still finds its companion files (md5anim, GLA, `.def`) beside it. See
[the skeletal working set](MODEL_SKELETAL_WORKING_SET.md#use-the-command-line).

`model curve-transfer` copies or reverses a range between clips of the current
rig. Select joints/channels, destination start and a time scale or rate match;
review the JSON destination changes with `--dry-run` before writing. It shares
the GUI's curve, pose and output protections. See
[range-transfer options](MODEL_ANIMATION_CURVES.md#automate-range-transfers).

`model curve-keys` selects stored keys across joints/channels and shares batch
retiming, duplication, removal and continuous-error reduction with **Edit
Animation Keys**. Use range or exact-sample selectors, inspect the JSON channel
reports and validate outputs with `--dry-run`. See
[key-group automation](MODEL_ANIMATION_CURVES.md#automate-key-groups).

`model curves` inspects, captures, edits and bakes persistent skeletal animation
curves, and converts a joint between Euler channels and quaternion rotation
keys (`--operation convert-rotation --to quaternion|euler`,
`set-rotation-key`, `remove-rotation-key`). `model ik --target-keys` and
`--pole-keys` key the IK target and pole at clip samples. Key actions share the GUI's channel, interpolation, tangent and sampled
pose validation, with guarded `.mesh.json` outputs and `--dry-run`. See
[animation curves](MODEL_ANIMATION_CURVES.md#automate-curve-edits) for options
and examples. Native game exports receive sampled motion.

`model constraints` lists and edits a skeletal clip's persistent constraints
(IK, aim, child of, copy transform, foot lock) and layers, with weight keys
(`--weight-keys "0:0,12:1"`) and joint limits inside IK (`--limits yes`), and
`--operation bake` turns them into plain samples. See
[constraints and layers](MODEL_ANIMATION_CONSTRAINTS.md).

`model events` lists and edits animation events, the game-side frame commands
on clip frames (`--operation add --clip N --frame N --command "sound_body
snd_footstep"`). `model declarations --target
doom3|quakec|quake2|gzdoom|gzdoom-voxeldef` prints or writes the Doom 3 model
declaration, QuakeC `$frame` macros, Quake II frame header, GZDoom MODELDEF or
GZDoom VOXELDEF generated from a source; `--target doom3 --set
DIR` writes the md5mesh, every clip's md5anim and the `.def`. See
[game declarations](MODEL_GAME_DECLARATIONS.md).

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
See [inverse kinematics](MODEL_IK.md) for required options and examples.

```sh
slopstudio --cli model ik ./models/monster.mesh.json --clip 0 --first 0 --last 20 --root-joint tail1 --end-joint tail6 --solver fabrik --target 0,-40,8 --pole 0,-20,30 --output ./out/tail.mesh.json --json
```

#### Skins, baking, outputs and recovery

`model game-skin MODEL --output FILE` writes what the engine puts on one
surface, as the Mesh Editor's **Shading > Game** draws it: for Quake MDL skins
the skin group member at `--time`, player colours `--top` and `--bottom`,
`--quake-renderer glquake|modern|software` and GLQuake's flood fill
(`--no-flood-fill` turns it off); for Quake III the surface's shader from
`--package`, composed stage by stage at `--time`. `--glow-output` writes the
unlit layer. See [Game preview](MODEL_GAME_PREVIEW.md).

`model bake MODEL --type ao|object-normal|normal|lighting --output FILE` bakes a
map into the model's UV layout, optionally from a high-poly `--high` model within
`--cage`; `--dry-run` bakes and reports without writing, and `--model-output
FILE.mesh.json` shades the model's MDL skin with an `ao` or `lighting` map.
`model paint-skin MODEL
--strokes FILE --output FILE` replays 3D paint strokes onto a surface's skin;
`--model-output FILE.mesh.json` also writes the model with the painted MDL
skin.
Both report a SHA-256 of the image in JSON. See [Bake maps](MODEL_BAKE.md)
and [Paint skins in 3D](MODEL_SKIN_PAINT.md).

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
[Model outputs and receipts](MODEL_OUTPUTS.md).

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
[Editable Meshes](MODEL_MESH.md#sources-import-and-export).
Joint transforms also accept an exclusive `--matrix` with twelve row-major
3×4 affine values, shared with the viewport handles. See
[viewport posing](MODEL_RIG.md#pose-joints-in-the-viewport) for its contract.

#### Delivery targets, detail levels, assemblies and collision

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
`--dry-run` to review. See [delivery targets](MODEL_TARGETS.md).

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
[what each export keeps](MODEL_FORMATS.md#what-each-export-keeps-changes-or-leaves-out).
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
[detail levels](MODEL_LOD.md).

`model skin-variants SOURCE.mesh.json` lists the named skin variants a source
owns; `--operation add`, `rename --to NEW`, `remove` and `set` need `--name` and
`--output`, and `--surface-material SURFACE=MATERIAL` (repeatable; empty returns
the surface to its primary material) gives surfaces their variant material.
`model skin-export MODEL --output FILE` writes the Quake III `.skin` of the
primary materials or of `--variant NAME`, from an editable source or any native
model; `--format doom3 --variant NAME` writes a Doom 3 skin declaration, with
`--model-path` and `--decl-name`, and exits 4 for a variant a material-to-material
skin cannot express. See [skin variants](MODEL_SKIN_VARIANTS.md).

`model assembly --operation player-review` (and `player-export`) publishes more
skins with `--skin-variants a,b`, `--team-variants` (red and blue),
`--variant-skin NAME:ROLE=PATH` and `--variant-icon NAME=PATH`, detail levels with
`--lod-levels 1-2 --lod-ratio R` or `--lod-recipes`, and custom sounds with
repeated `--sound NAME=PATH`. A PATH starting with `package:` names a package
entry. Review refuses an upper part without `tag_weapon`, a team skin identical to
the model's own materials and any skin that misses a surface (exit 4). See
[native player packages](MODEL_ASSEMBLY.md#native-player-packages).

`model assembly --operation players --package PATH` lists the Quake III players in
a package or folder, with their skins, detail levels, sounds and what stops one
from opening. `model assembly --new --from-player NAME --package PATH --output
FILE.assembly.json` opens one as a new assembly: three package parts on
`tag_torso` and `tag_head`, the `--skin-name` skin (by default `default`) linked
to each part, and native animation from the player's `animation.cfg`. The package
is never written. `--operation doom3-entities --package PATH` lists the Doom 3
entityDefs with a head or attachments, and `--new --from-def NAME --package PATH
--output FILE.assembly.json` opens one with its head and attachments on their
joints (see [opening a Doom 3 entity](MODEL_ASSEMBLY.md#opening-a-doom-3-entity)).
JSON `player.publication.arguments` holds the `player-review`
options that publish the player again. `animation-set --config-entry PATH` reads
an `animation.cfg` entry from `--package`; add `--config-entry-index N` when the
path is repeated. A missing player, model, `animation.cfg` or complete skin exits
4. See [opening a Quake III player](MODEL_ASSEMBLY.md#opening-a-quake-iii-player).

`model assembly --tag-interpolation quake3|shortest-arc` (on `add`, `update` or
`animation-set`; `update` needs no `--part` for it) sets how attachment tags blend
between frames in previews and bakes. See
[attachment blend](MODEL_ASSEMBLY.md#attachment-blend).

`model collision --operation place --instance entity:N` places collision through
a placed model entity's origin, angles and modelscale. Placement records the mesh
source in one `func_group`; `--operation placed --map MAP` lists those records as
`current`, `stale`, `other-source` or `invalid`, and `--operation refresh --map MAP
--output NEW.map` replaces every stale record from this mesh (or `--group entity:N`)
as one undo step each. See
[recorded placement and refresh](MODEL_COLLISION.md#recorded-placement-and-refresh).

`model collision --operation fit-hull --name N [--profile quake3|doom3-trace]
[--max-faces K]` fits a convex hull within a face budget (`fit-animated-hull`
fits one in every frame); `--operation export-ase
--target doom3` writes an ASE with collision surfaces (`--package PATH` checks the
material's `collision` keyword), `--operation export-clipmodel --target doom3
--box N` a Doom 3 clip model and `--operation export-cm --target doom3
--model-path models/X.ase` a Doom 3 `.cm` collision model file. See
[convex hulls](MODEL_COLLISION.md#convex-hulls) and
[Doom 3 collision](MODEL_COLLISION.md#doom-3-collision).

`model assembly --operation weapon-review|weapon-export --weapon-name W
--weapon-part P` publishes a Quake III weapon set, with optional `--lod-levels N`
or `--lod-recipes` and repeatable `--sound NAME=PATH`, and `--operation
q2-player-review|q2-player-export --player-name N --body B --weapon W --q2-skin
NAME=IMAGE` a Quake II player, whose inputs may also be `package:PATH` entries. See [weapon packages](MODEL_ASSEMBLY.md#weapon-packages)
and [Quake II player packages](MODEL_ASSEMBLY.md#quake-ii-player-packages).

### Connect map entities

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

### Move brushes between map entities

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
[Edit Quake-family maps](manual/levels.md#edit-quake-family-maps) for the editing workflow.

### Colour map entities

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

### Create map entities by class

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

### Expand and move map layers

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
was. See [Work with layers](manual/levels.md#work-with-layers) for the editing workflow.

### Keep groups for TrenchBroom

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
[Share layers and groups with TrenchBroom](manual/levels.md#share-layers-and-groups-with-trenchbroom).

### Import maps and export copies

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
[Import and export maps](manual/levels.md#import-and-export-maps).

### Read and set map properties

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
See [Check maps and entities](manual/levels.md#check-maps-and-entities).

### List, inspect and export game and mod packs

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
an alternative to `--definitions`. See [Game and mod packs](manual/levels.md#game-and-mod-packs).

### Check and repair map health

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
[Check maps and entities](manual/levels.md#check-maps-and-entities).

### Check idTech4 map scripts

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
[Map scripts for idTech4](manual/idtech4-scripts.md).

### Export geometry as OBJ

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
See [Export geometry to a modeller](manual/levels.md#export-geometry-to-a-modeller).

### Repeat a compile and set launch arguments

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
[Build again](manual/build-and-launch.md#build-again).

### Replay level edits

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
See [duplication](manual/levels.md#edit-quake-family-maps) for the editing workflow.

**Copy Repeat Recipe** in Levels exports a recorded sequence for automation:

```sh
slopstudio --cli map repeat maps/start.map --recipe repeat.json --object brush:0 --output maps/repeated.map --json
```

The shared core validates the entire sequence before saving. Repeated `--object`
selectors, group `--context`, `--texture-lock on|off`, `--allow-valve220`,
`--dry-run` and `--overwrite` are supported. JSON map results expose
`map.repeatRecipe`; reopened maps have no session recipe. See
[Repeat object commands](LEVEL_REPEAT.md) for the schema and bounded coverage.

### Copy and cut map geometry

`map copy-surface --format map` exports ordered `.map` face records from repeated
`--target face:brushId:faceNumber` options. `paste-surface --clipboard faces.map`
auto-detects them and defaults to `--mode attributes`: last face supplies values,
target contents remain, and absent source surface flags/value preserve the target.
The default JSON copy and parameter paste remain available. See
[face clipboard examples](LEVEL_PASTE.md#cli) for output protections and limits.

`map copy <map> --object brush:0 --output fragment.map` exports selected objects
as `.map` text. `map cut <map> --object entity:1 --clipboard fragment.map --output
remaining.map` exports them and saves the remaining map. Repeat `--object` for
brushes, patches or entities. Create output directories first; existing files
require `--overwrite`, including dry runs. Cut JSON reports `clipboardWritten`
and `mapWritten` separately, so a saved fragment is recoverable if the map save
fails. See [object clipboard examples](LEVEL_PASTE.md#cli). Add `--standalone`
to wrap the copied world brushes in a worldspawn block, as **Export Selection as
Map…** does, and `--worldspawn-keys` to copy the source's worldspawn keys too;
see [Import maps and export copies](manual/cli.md#import-maps-and-export-copies).

### Select level objects by hierarchy or source line

`map select-siblings <map> --object brush:12` returns selectable siblings;
`map select-lines <map> --line "42,57"` finds objects in the loaded source text.
Repeat **--object** or **--line** for multiple inputs. Both accept **--context**
for an open group and repeated **--exclude** selectors for external filters.
They are read-only queries: JSON includes `selection`, `sourceSha256`,
`queryOnly: true` and `mapWritten: false`. Pass returned selectors to normal map
authoring commands. See [Select by hierarchy or source line](manual/levels.md#select-by-hierarchy-or-source-line)
for ownership, group, source-snapshot and undo behaviour.

### Query level objects and faces by type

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
See [Select all of a type](manual/levels.md#select-all-of-a-type) for exact matching,
material fallback, ownership, visibility and history rules.

### Query textured level surfaces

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
[Select textured surfaces](manual/levels.md#select-textured-surfaces).

### Find and replace level textures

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
service; see [Find, replace and reveal textures](manual/levels.md#find-replace-and-reveal-textures).

### Move, rotate and scale textured faces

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
[Transform independently picked faces](manual/levels.md#transform-independently-picked-faces).

### Step textures by Radiant increments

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
[Step textures by Radiant increments](manual/levels.md#step-textures-by-radiant-increments).

### Move and flip textures as a camera sees them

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
[Move and flip textures from the camera](manual/levels.md#move-and-flip-textures-from-the-camera).

### Turn textures clockwise by fixed steps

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
[Rotate textures by fixed steps](manual/levels.md#rotate-textures-by-fixed-steps).

### Reset textures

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
[Reset textures](manual/levels.md#reset-textures).

### Fit and project textures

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
[Fit and project textures](manual/levels.md#fit-and-project-textures).

### Read and set face flags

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
[Set face flags](manual/levels.md#set-face-flags).

### Read and set texture values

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
[Use the Face inspector](manual/levels.md#use-the-face-inspector).

### List and edit texture coordinates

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
[Edit texture coordinates in the UV Editor](manual/levels.md#edit-texture-coordinates-in-the-uv-editor)
and [Drag textures with the UV tool](manual/levels.md#drag-textures-with-the-uv-tool).

### Round level geometry to the grid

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
one code path. See [Edit Quake-family maps](manual/levels.md#edit-quake-family-maps).

### Nudge level objects and components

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
service. See [Nudge the selection](manual/levels.md#nudge-the-selection).

Add **--duplicate** to copy the **--object** selection and move the copies
instead, as the Levels **Duplicate and Move** commands do. JSON adds
`duplicate` and the `copies`:

```sh
slopstudio --cli map nudge room.map --object brush:12 --direction right --duplicate --grid 32 --output copied.map --json
```

See [Copy and move in one step](manual/levels.md#copy-and-move-in-one-step).

### Move level objects to the camera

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

### Move a selection as the Translate tool does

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

See [Move the selection with the Translate tool](manual/levels.md#move-the-selection-with-the-translate-tool).

### Turn a selection as the Rotate tool does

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

See [Turn the selection with the Rotate tool](manual/levels.md#turn-the-selection-with-the-rotate-tool).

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
[Scale the selection with the Scale tool](manual/levels.md#scale-the-selection-with-the-scale-tool).

### Slant a selection as the Shear and Transform tools do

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

See [Transform the selection with the Transform tool](manual/levels.md#transform-the-selection-with-the-transform-tool).

### Drag brush planes as the Select and Build tools do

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
faces](manual/levels.md#drag-brush-planes-and-build-from-faces).

### Repeat transforms on copies or components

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
See [Repeat the last transforms](manual/levels.md#repeat-the-last-transforms).

### Turn and flip level objects as a view shows them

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
service. See [Turn and flip from the view](manual/levels.md#turn-and-flip-from-the-view).

### Flip and turn level objects on world axes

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
mirror service. See [Edit Quake-family maps](manual/levels.md#edit-quake-family-maps).

### Rotate and scale level objects by exact values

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
See [Rotate and scale by exact values](manual/levels.md#rotate-and-scale-by-exact-values).

### Make rooms with caulk and openings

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
See [Make a room with caulk and openings](manual/levels.md#make-a-room-with-caulk-and-openings).

### Read or set the camera's draw distance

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
key and step table. See [Look around the map](manual/levels.md#look-around-the-map)
for the camera commands.

### Add patch shapes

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
[Add Radiant's patch shapes](manual/levels.md#add-radiants-patch-shapes).

**Status: Partial.** The CLI and the Levels editor share the same services.

### Cap, convert and deform patches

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
[Cap, convert and deform patches](manual/levels.md#cap-convert-and-deform-patches).

**Status: Partial.** The CLI and the Levels editor share the same services.

### Rebuild brushes as prisms, cones and spheres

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
See [Rebuild brushes as prisms, cones and spheres](manual/levels.md#rebuild-brushes-as-prisms-cones-and-spheres).

### Create a brush from points and list brush corners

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
[Assemble a brush from clicked points](manual/levels.md#assemble-a-brush-from-clicked-points)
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
See [Create a brush from typed points](manual/levels.md#create-a-brush-from-typed-points)
and [Copy vertex coordinates](manual/levels.md#copy-vertex-coordinates).

### Hollow, shrink and expand as the CSG Tool does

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
[Hollow, shrink and expand with the CSG Tool](manual/levels.md#hollow-shrink-and-expand-with-the-csg-tool).

### Query connected level entities

`map select-connected <map> --object patch:2` adds one hop of incoming and
outgoing `target`/`targetname` connections to the supplied object selectors.
Repeat **--object** for more seeds; **--context** limits results to an open group
and repeated **--exclude** supplies view filters. JSON includes `selection`,
`originalSelection`, `added`, `connectionKeys`, `transitive: false`,
`sourceSha256`, `queryOnly: true` and `mapWritten: false`. No map is written.
See [Select connected entities](manual/levels.md#select-connected-entities) for exact
matching, owner expansion, visibility, group and history behaviour.

### Query temporary level visibility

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

See [Temporary visibility](manual/levels.md#temporary-visibility) for profile behaviour
and remaining native parity limits.

### Query view filters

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
stay as they were. See [Look around the map](manual/levels.md#look-around-the-map) for
what each kind names.

### Query a level camera focus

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
[Look around the map](manual/levels.md#look-around-the-map) for the commands in the
studio.

### Select level objects by volume

`map select-region` supports **--policy bounds|trenchbroom|radiant**. Queries are
read-only; **--output** writes the profile's prepared result, including source
volume deletion. **--dry-run** validates that output without writing it.
JSON distinguishes new matches from the resulting selection and reports whether
a map was written. See [Select by brush volume](manual/levels.md#select-by-brush-volume)
for consuming semantics, modes, definitions and examples.

#### Apply configured smart tags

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

### Learn more

- [CLI strategy](CLI_STRATEGY.md): the full reference for every family, option and output field.
- [Troubleshooting and FAQ](manual/troubleshooting.md): logs, diagnostics bundles and crash reports.

## Troubleshooting and FAQ

This page helps when something goes wrong: SlopStudio will not start, a game or compiler is not found,
a package will not open, or the studio crashed. It also shows where the logs are and what to include
in a bug report. SlopStudio is pre-alpha software, so if nothing here helps, please report the problem.

### SlopStudio will not start

SlopStudio builds are not signed or notarised yet, so your system may warn you before the first start.
Only continue if you got SlopStudio from the project's own
[GitHub repository](https://github.com/themuffinator/SlopStudio) or its
[releases page](https://github.com/themuffinator/SlopStudio/releases).

#### Windows

- **Windows protected your PC** (SmartScreen): choose **More info**, then **Run anyway**.
- A message that `VCRUNTIME140.dll` or `MSVCP140.dll` is missing: install the Microsoft Visual C++
  Redistributable for x64. The portable Windows packages do not include it.
- A message that `Qt6Core.dll` or another Qt file is missing, or a `slopstudio.exe` you built yourself
  exits at once without a message: Windows cannot find Qt. Add Qt's `bin` folder to PATH, as shown in
  [Build from source](manual/building-from-source.md#run-from-the-build-folder). Windows release packages
  include their own Qt files, so this only affects builds you made yourself.

#### macOS

- If macOS says the app cannot be opened because Apple cannot check it for malicious software, or
  because the developer cannot be verified (Gatekeeper), open **System Settings** >
  **Privacy & Security** and choose **Open Anyway**. On macOS 13 and 14 you can also Control-click
  the app and choose **Open**. [Install SlopStudio](manual/install.md) has the details.
- A message about missing Qt libraries from a nightly package: nightly packages for macOS do not
  include the Qt frameworks yet. Use a release, or
  [build SlopStudio from source](manual/building-from-source.md).

#### Linux

- If the AppImage does not start, it usually lacks FUSE 2. Install your distribution's `libfuse2`
  package (`libfuse2t64` on Ubuntu 24.04 and later), or run the AppImage with
  `--appimage-extract-and-run`. Make sure the file is executable first:
  `chmod +x SlopStudio-<version>-linux-x86_64.AppImage`.
- A message that a `GLIBC` version was not found means your system's C library is older than the one
  the build needs. [Install SlopStudio](manual/install.md) lists the systems the AppImage supports; on an
  older system, build from source.
- "error while loading shared libraries: libQt6Widgets.so.6" from a nightly package: nightly packages
  for Linux do not include the Qt libraries yet and need Qt 6.10.1 or newer on the system. Use the
  AppImage, or build SlopStudio from source.

The command line (`slopstudio --cli ...`) needs no display, so it also works over SSH and in CI.
Commands that draw in 3D (`material render`, `render backends`, `render test`) can use only Vulkan
when there is no display; see [3D views stay empty](manual/troubleshooting.md#3d-views-stay-empty).

### 3D views stay empty

The Levels camera, the model views and material previews draw with OpenGL or Vulkan. When neither
works, a view shows **The 3D renderer could not draw this view** with the reason, and material
swatches stay blank.

1. Open **Settings** > **Appearance and Language** > **3D Rendering**. **Status** says what each
   renderer found, or why it could not start.
2. Select **Check Renderers**. It starts both again and draws a test image on each.
3. Choose the other renderer under **Renderer**, or **Automatic**.
4. Update your graphics driver. Vulkan needs a Vulkan 1.0 driver; OpenGL needs OpenGL 3.3 (or
   OpenGL ES 3.0). On macOS, OpenGL works without extra software; Vulkan needs MoltenVK.
5. On Linux without a GPU driver, Mesa's software drivers (`mesa-vulkan-drivers` for Vulkan,
   llvmpipe for OpenGL) work, but slowly. **Status** says **runs on the processor** for them.

From the command line:

```sh
slopstudio --cli render backends
slopstudio --cli render test
slopstudio --cli render set opengl
```

`render backends` lists each renderer with its device and driver, or why it is unavailable.
`render test` exits 4 when a renderer draws its test image wrongly and 5 when none can start. To try
a renderer for one run without changing the setting, add `--renderer vulkan` to a command, or set
the environment variable `SLOPSTUDIO_RENDER_BACKEND` to `opengl` or `vulkan` before starting the
studio.

On a computer with two graphics processors, Vulkan picks the discrete one. To use another, set
`SLOPSTUDIO_VULKAN_DEVICE` to part of its name, such as `Intel`, or to its place in the system's list
of Vulkan devices, counting from 0; `render backends` then names the one in use. OpenGL uses the
graphics processor your operating system assigns to SlopStudio. `SLOPSTUDIO_VULKAN_VALIDATION=1`
turns on the Khronos validation layer, where it is installed, for reports to the developers.

### Find the logs

Each day's sessions write to a log file named `slopstudio-<date>.log`, with the date as `YYYYMMDD` in
UTC, in a `logs` folder in SlopStudio's per-user data folder. The log records the studio's messages,
warnings and errors. The newest 20 day logs are kept; older ones are removed when the studio starts.

| System | Log folder |
| --- | --- |
| Windows | `%APPDATA%\DarkMatterProductions\SlopStudio\logs` |
| macOS | `~/Library/Application Support/DarkMatterProductions/SlopStudio/logs` |
| Linux | `~/.local/share/DarkMatterProductions/SlopStudio/logs` |

`slopstudio --cli diagnostics crashes` prints the folder on any system. Crash reports are kept in the
same folder. [Install SlopStudio](manual/install.md) lists where settings and recovery copies are kept.

### The studio stopped answering for a moment

SlopStudio is meant to show you that it is working: a start-up screen while it starts, a loading pane
or a busy ring where a result will appear, and the status bar's **Activity** button turning while
anything is busy. If the window itself stops answering, the studio notices once it is responding again:

- Every pause of half a second or more is written to the session log as
  `ui-responsiveness: the interface did not respond for N ms`.
- A pause of two seconds or more, which you will have seen as a frozen window, is also recorded in
  the **Activity** panel as **Studio paused**, with how long it lasted.
- **Tools** > **Copy Diagnostic Bundle** includes how many pauses there were this session and the
  longest.

A pause is a defect in the studio, not something you did: work that holds the window should run in
the background. If it keeps happening, note what you were doing and include the diagnostic bundle in
a [bug report](manual/troubleshooting.md#report-a-bug).

If the start-up screen itself is in the way, for example when SlopStudio is started from a script,
start it with `--no-splash`.

### Create a diagnostics bundle

A diagnostics bundle describes your setup for a bug report.

- In the studio, choose **Tools** > **Copy Diagnostic Bundle**
  (<kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>D</kbd>; on macOS, <kbd>Cmd</kbd> takes the place of
  <kbd>Ctrl</kbd>). It copies to the clipboard the version, Qt runtime, platform, language and theme,
  the 3D renderer and what OpenGL and Vulkan found, the open project and package, the log file's path,
  the number of crash reports, where each compiler was found, any keyboard shortcut conflicts and the
  last 60 lines of the session log.
- From the command line, run `slopstudio --cli diagnostics bundle --output ./diagnostics`. It writes
  `slopstudio-diagnostics.json` with the version, Qt and system details, the 3D renderer choice, and
  the studio's command, module, operation-state, interface and localization reports. Add the output of
  `slopstudio --cli render backends` when 3D views are the problem. It leaves out secrets, API keys,
  environment values, home-directory contents and project files.

> [!IMPORTANT]
> The bundle copied from the studio includes file paths, which can contain your user name, and recent
> log lines. Read it before you post it anywhere public.

### Recover after a crash

If SlopStudio closed unexpectedly, the next start shows the notice **The studio closed unexpectedly
last time.** It does not reopen the files that were open, in case one of them caused the crash.

Logging off or shutting the computer down is not a crash: the studio asks about unsaved work as it
does when you close its window, and cancels the shutdown if you choose to keep working. This has
not yet been tested on every system.

- **Reopen Last Session** opens them again when you are ready.
- **View Report** shows the crash report, or **Details** when none could be written.
- **Help** > **Crash Reports…** lists every kept report, newest first, with **Copy Report** and
  **Show in Folder**. `slopstudio --cli diagnostics crashes` lists them too.

Crash reports stay on your computer and are never sent anywhere. To recover unsaved work, use
**File** > **Recover Maps…**, **Recover Packages…**, **Recover Audio…** or **Recover Text Documents…**;
each restores a local checkpoint as an unsaved copy and never replaces your original file. The
choices **Keep a crash report on this machine** and **Reopen the last session at start** are in
**Settings** > **Appearance and Language** under **Startup and Recovery**.

### Start with clean settings

To rule out a settings problem without losing your own settings, start SlopStudio with a new
settings file:

```sh
slopstudio --settings-file ./clean-settings.ini
```

```powershell
.\slopstudio.exe --settings-file "$env:TEMP\slopstudio-clean.ini"
```

The studio starts with default settings and saves its settings only to that file, and crash reports
from that run go to a `crash-reports` folder beside it. Start without the option to return to your
normal settings, which stay untouched. The option works with `--cli` too, and
`slopstudio --cli --settings-report` prints where the settings in use are stored.

### The interface is still in English

SlopStudio is prepared for many languages, but the translations are not finished yet, so the
interface stays in English whichever language you choose. A new language takes effect after a
restart. If you choose a right-to-left language such as Arabic, Hebrew, Persian or Urdu, the layout
mirrors even though the text is still English. To go back, choose English or the
**System language** entry under **Settings** > **Appearance and Language** > **Language**, or run
`slopstudio --cli --set-locale en`. `slopstudio --cli localization report --locale de` shows how far
a language's translation has come.

### Text is too small or too large

- **View** > **Larger Text**, **Smaller Text** and **Reset Text Size** step the text scale between
  100% and 200%.
- **Settings** > **Appearance and Language** > **Text scale** offers 100%, 125%, 150%, 175% and 200%,
  and **Density** makes the layout **Comfortable**, **Standard** or **Compact**.
- SlopStudio also follows your system's display scaling.

From the command line, `slopstudio --cli --set-text-scale 150` sets the scale. See
[Accessibility](manual/accessibility.md) for the other display and reading options.

### Compilers are not found

SlopStudio does not include the compiler programs yet; install SlopMap2, SlopMap3, ZDBSP or
ZokumBSP yourself. Then open the **Toolchain** tab on the Build page: a tool that shows **Not found**
needs **Locate…**, and **Rescan** looks again after you install one. On macOS and Linux, the program
must be executable. SlopStudio finds SlopMap2 and SlopMap3 under their current names
(`slopmap2-bsp`, `slopmap3`) and their earlier ones (`vmt-bsp`, `q3mapx`), but not stock ericw-tools
or q3map2: choose those with **Locate…**. Because stock ericw-tools uses the common program names
`vis` and `light`, check that **Executable** points at the ericw-tools programs and not something
else. Scripts must use the new tool ids, such as `slopmap2-bsp` and `slopmap3`: a `compiler`
command given an old id, such as `ericw-qbsp` or `q3map2`, stops with a message that names the new
one. If **Path from** says **Project manifest (missing)**, fix `compilerToolOverrides` in the
project's manifest.
`slopstudio --cli compiler list` shows where each tool was found and its version. See
[Build and launch](manual/build-and-launch.md).

### A game is not detected

**Detect Installs** on the Workspace page looks only in common Steam folders, including extra Steam
libraries, and common GOG folders. It recognises a game by its folder name, its program and its data files, such as
`doom2.wad`, `id1/pak0.pak`, `baseq2/pak0.pak` or `baseq3/pak0.pk3`. For a game installed elsewhere,
from another store or as a source port, choose **Add** in **Game Installations** and pick its
folder. To scan another Steam library or game folder, run
`slopstudio --cli install detect --root "<folder>"`. Detected games are not saved until you choose
**Import Detected**. See [Projects and game installations](manual/projects.md#add-your-game-installations).

### A release includes the game's own files

A release can only leave out what it knows the game ships. If **Package and Release** says the
game's own files were not checked, or the **From the game** chip shows nothing:

- Link the project to its game installation: select it under **Game Installations** on the
  Workspace page and choose **Use**.
- Choose **Index Assets** for that installation, or **Index Game Assets** in the release window's
  notice. Index it again after the game is patched; its row then says **asset index out of date**.
- A file in your project with the same path as one of the game's ships on purpose, because it
  replaces the game's version. The **Included** list marks it with a warning icon; delete or rename
  your copy if that is not what you want.
- For an expansion or another mod, name it as a requirement in the project manifest. See
  [Package and release](manual/releases.md#requirements-and-expansions).

### A release is missing a file

A release gathers what your maps, models and shader scripts name, and what your QuakeC, Quake III
menus and configs, and DECORATE, ZScript, SNDINFO and MAPINFO name in full. A map release takes only
what the map's own entities and MAPINFO entry use; release the whole project to ship everything.

Files that compiled game code (QVM, DLL, `progs.dat`) or ACS loads, Quake II and Quake III game code
written in C, and files whose names a script builds while the game runs are not found: add them with
`release.include` patterns in the project manifest. The **Problems** list names files that a script
uses but nothing provides. See [Package and release](manual/releases.md#files-that-game-code-and-scripts-load).

### A package will not open

- Check that the format is supported; see [Packages](manual/packages.md#supported-formats).
- Packages with more than 250,000 entries, folders included, or paths more than 128 folders deep are
  refused rather than half loaded. Open a smaller archive or a narrower folder.
- Encrypted ZIP entries, ZIP entries that are neither stored nor DEFLATE-compressed, and compressed
  WAD2 and WAD3 lumps are listed but cannot be read. Split, multi-disk ZIP archives are refused.
- The Activity Center keeps the reason for every failed open. For a damaged archive, run
  `slopstudio --cli package validate <package> --json` to see which entries fail.

### Common questions

#### Game folders stay unchanged

Detection and indexing a game's assets only read, and installation profiles start read-only.
SlopStudio writes into a game folder only for test-map copies you allow and prepared-build deployments
you review, though the game itself may write its own configuration and logs when you launch it.
Releases are written to your project's output folder, never into the game. Removing a profile never
deletes game files.

#### Nothing is sent without your consent

AI features are off by default, and they are the only part of SlopStudio that connects to the
network. Crash reports and diagnostics bundles stay on your computer unless you share them. See
[AI assistant](manual/ai.md).

### Report a bug

Search the [issue tracker](https://github.com/themuffinator/SlopStudio/issues) first, then open a new
issue with:

- the version, from **Help** > **About SlopStudio** or `slopstudio --cli --version`;
- your operating system and how you installed SlopStudio, or that you built it from source;
- what you did, what you expected, and what happened, step by step;
- the diagnostics bundle, and the crash report from **Copy Report** if there was a crash;
- the relevant lines from the session log;
- for a command-line problem, the exact command, its `--json` output and its exit code;
- for a build problem, the list from **Copy All Problems**, on the right-click menu of the Build
  page's **Problems** tab.

Attach maps, packages or other files only if you made them or may share them. Never attach game data
from commercial games.

## Build from source

Build SlopStudio yourself to try the latest changes, debug a problem or contribute. You need a C++20
compiler, Qt 6, Meson, Ninja and Python 3; this page lists them, then walks through configuring,
building, testing, running and packaging.

> [!NOTE]
> The project's CI builds and tests every pull request on Windows, macOS and Linux with Qt 6.10.1.
> Other compilers and Qt versions may work, but CI does not check them. Those CI runs are failing
> at the moment ([Project status](manual/status.md#where-things-stand)), so a build may stop with errors
> on your system too.

### What you need

| Requirement | Notes |
| --- | --- |
| A C++20 compiler and a C compiler | Windows: MSVC 2022 or clang-cl. macOS: Xcode's clang. Linux: GCC or Clang. The C compiler builds the bundled audio decoders. |
| Qt 6 | Core, Gui, Widgets and Network. Optional: Multimedia for sound playback, and Test for one GUI test. On Windows, use the `msvc2022_64` kit. |
| Meson and Ninja | For example `python -m pip install meson ninja`. |
| Python 3 | Configuring and building run small Python steps, and the tests and validation scripts are Python. |
| Git | To clone the source with its submodules. |
| Qt Linguist tools, optional | `lrelease` compiles the translation catalogues; without it the build still succeeds. `lupdate` is used by the translation check in the full validation run. |
| ALSA development files, Linux, optional | For the synchronised recording backend, such as `libasound2-dev` on Debian and Ubuntu. Without them, that backend is left out. |
| An OpenGL 3.3 or Vulkan 1.0 driver, for running | The 3D views and many tests draw with it. No Vulkan SDK is needed to build: the Vulkan headers are in the source, and the loader is opened at run time. On Linux without a GPU, Mesa's `mesa-vulkan-drivers` (lavapipe) works; on Windows, `python scripts/install_software_vulkan.py` puts lavapipe and a Vulkan loader in `build/software-vulkan` (it needs 7-Zip) and prints the two settings that use them. |
| CMake 3.28 or newer, optional | Only for `-Dggml=enabled`: `scripts/build_ggml.py` builds llama.cpp with it, and clones llama.cpp from GitHub unless you give `--source`. |
| glslang, optional | Only when you change the shaders in `src/core/shaders`: `python scripts/build_render_shaders.py` regenerates `src/core/render_shader_data.inc` with `glslangValidator` (Vulkan SDK, or `glslang-tools` on Debian and Ubuntu). |

Meson finds Qt through `qmake6`, so put your Qt installation's `bin` folder on PATH, or make Qt
available to `pkg-config`. On Windows, build from a Developer PowerShell or Developer Command Prompt
for Visual Studio 2022 so Meson finds MSVC, or put LLVM's `clang-cl` on PATH. The commands on this
page call `python`; use `python3` where that is its name on your system.

### Get the source

```sh
git clone --recursive https://github.com/themuffinator/SlopStudio.git
cd SlopStudio
```

If you cloned without `--recursive`, fetch the submodules afterwards:

```sh
git submodule update --init --recursive
```

The submodules hold the source of SlopMap2 and SlopMap3, SlopStudio's own compilers (derived from
ericw-tools and from q3map2 in NetRadiant Custom), and of ZDBSP and ZokumBSP, for building the
compilers yourself and for licence review. The SlopStudio build does not compile them, but one of the
tests checks that they are present. SlopMap2 and SlopMap3 build with CMake; when you build them in
place, SlopStudio finds the programs in their build folders.

### Configure, build and test

```sh
meson setup builddir --backend ninja
meson compile -C builddir
meson test -C builddir --print-errorlogs
```

Meson's default build type is `debug`, which runs noticeably slower. CI configures with
`--buildtype=debugoptimized`, which you can add to `meson setup` too. Tests that draw in 3D skip their
drawing checks when neither OpenGL nor Vulkan starts; set `SLOPSTUDIO_RENDER_REQUIRE=1` to make that a
failure instead, as CI does on Windows and Linux. Most tests use Qt's offscreen platform, where only Vulkan
can draw on Windows and macOS. On Windows, Qt's `bin` folder
must also be on PATH when the tests run, as in
[Run from the build folder](manual/building-from-source.md#run-from-the-build-folder).

To build only the studio and its translation catalogues, without the several hundred test programs,
name the `slopstudio-app` target:

```sh
meson compile -C builddir slopstudio-app
```

### Use the Windows helper script

`scripts/meson_build.ps1` does the whole loop in one command. It needs PowerShell 7 (`pwsh`). It is
written for Windows, and it also runs on macOS and Linux when `pwsh` is installed.

```powershell
pwsh -NoProfile -File scripts/meson_build.ps1
```

The script finds `qmake6` through the `QMAKE` environment variable, the Qt the build folder was
configured with, your PATH, the `Qt6_DIR`, `QTDIR` or `QT_DIR` variables, or `C:\Qt`, and puts Qt's
`bin` folder on PATH. On Windows, when `clang-cl` is on PATH and `CXX` is not set, it builds with
`clang-cl`, re-creating a build folder that was set up with another compiler. It then configures if
needed, compiles, runs the tests and runs the repository's validation scripts.

A build folder that is already configured is left as it is, so a second run compiles only what
changed. Ninja runs Meson again by itself when a build file changes. The script configures again
only when you pass a warning option that differs from the folder's, when Meson itself was updated,
or when you ask with `-Reconfigure` or `-ConfigureOnly`; it says which. It records the Qt it used in
`slopstudio-build-env.json` in the build folder.

> [!NOTE]
> The warning level and warnings-as-errors are part of every compile command. Changing either in a
> build folder compiles every file again, so keep one folder to one set of options and use another
> folder (`-BuildDir`) for a different set.

Only one run of the script uses a build folder at a time. A second run waits for the first, and
says so: two builds in one folder make Ninja compile files again that were up to date, and Windows
cannot relink a program that a test is running.

| Parameter | Effect |
| --- | --- |
| `-BuildDir <folder>` | Build folder to use. The default is `builddir`. |
| `-Backend <name>` | Meson backend for a new build folder. The default is `ninja`. |
| `-WarningLevel <n>` | Meson warning level, such as `2`. Left out, the folder keeps its level. |
| `-WarningsAsErrors` | Fails the build on any warning. Left out, the folder keeps its setting. |
| `-ConfigureOnly` | Configures, again if the folder is configured already, and stops. |
| `-Reconfigure` | Configures again before compiling, and looks for Qt afresh. |
| `-AppOnly` | Compiles the studio and its translation catalogues, the `slopstudio-app` target, and stops: no test programs, tests or validation. |
| `-SkipTests` | Skips the Meson tests. |
| `-SkipValidation` | Skips the validation scripts, which also check the CLI documentation, credits, samples and packaging. |

To check translation extraction without changing your catalogues, put Qt's
`bin` folder on PATH and run `python scripts/extract_translations.py --check --dry-run`.
The check updates temporary source entries for all languages, with translation
text cleared. Reusing existing entries avoids rebuilding every catalogue from
zero. Use `--write` when you want to update the real catalogues and merge their
translations.

### Build options

Set an option when you configure, for example `meson setup builddir -Daudio_playback=disabled`, or
change it later with `meson configure builddir -Daudio_playback=disabled`.

| Option | Default | Effect |
| --- | --- | --- |
| `audio_playback` | `auto` | Plays sounds through Qt Multimedia when it is installed. Without it, the Audio page still decodes, draws and exports sounds. `enabled` makes a missing Qt Multimedia an error. |
| `audio_duplex` | `auto` | The synchronised recording backend: WASAPI, CoreAudio or ALSA. `disabled` builds without it. |
| `compiler_tools` | `disabled` | Reserved for building the external compilers from their submodules; it has no effect yet. |
| `update_channel` | `dev` | `stable`, `beta` or `dev`, recorded in the build and shown in its reports. |
| `github_repo` | `themuffinator/SlopStudio` | The repository, as owner/name, recorded in the build and shown in its reports. |
| `ggml` | `disabled` | Links llama.cpp and ggml for the **Local GGUF Model (ggml)** connector and Quake-MapGen's ggml ranker. Build them first (below). Release packages are built without it. |
| `ggml_prefix` | empty | Where `scripts/build_ggml.py` installed llama.cpp; empty uses `external/ai/ggml`. |

#### Build with ggml

The `ggml` option needs the pinned llama.cpp, built with CMake for the same
compiler and C runtime as SlopStudio. The script builds and installs it into
`external/ai/ggml`, which Git ignores:

```sh
python scripts/build_ggml.py --config Debug
meson setup builddir-ggml -Dggml=enabled
```

Match `--config` to the Meson build type: `Debug` for the default `debug`,
`Release` for `debugoptimized` and `release`. Both install into the same
folder by default, so give each its own with `--prefix`, and pass that folder
to Meson as `-Dggml_prefix`; the script prints the `meson setup` line to use.
Without `--source`, the script clones llama.cpp at the pinned revision; give
`--source <folder>` to build an existing clean checkout of that revision.

On Windows, build llama.cpp with the same compiler as SlopStudio: set `CC` and
`CXX` to `clang-cl` if that is what `scripts/meson_build.ps1` picked, or run the
script from the same Developer PowerShell for MSVC.

To test the build with a small chat model, set `SLOPSTUDIO_TEST_GGUF` to its
`.gguf` path and run `meson test -C builddir-ggml ai-gguf-smoke`; without it,
that test is skipped. The released packages are built without ggml. Builds
without it lose nothing else: **Local/Offline Runtime** can still reach
llama.cpp's own server.

### Run from the build folder

On Linux and macOS:

```sh
./builddir/src/slopstudio
./builddir/src/slopstudio --cli --help
```

On Windows, put Qt's `bin` folder on PATH first, or Windows cannot find the Qt libraries and the
program exits at once:

```powershell
$env:PATH = "C:\Qt\6.10.1\msvc2022_64\bin;$env:PATH"
.\builddir\src\slopstudio.exe
.\builddir\src\slopstudio.exe --cli --help
```

Adjust the path to your Qt version and kit. To keep test runs away from your own settings, add
`--settings-file` with a scratch file, as described in
[Troubleshooting and FAQ](manual/troubleshooting.md#start-with-clean-settings). `--self-test` builds and
paints every page, then exits; CI runs it with the environment variable `QT_QPA_PLATFORM=offscreen`.

### Work in Visual Studio Code

The repository's `.vscode` folder holds tasks and debug configurations. The tasks run the helper
script through `pwsh`, so install PowerShell 7 on macOS and Linux too. Run them from
**Terminal** > **Run Task**.

| Task | What it does |
| --- | --- |
| **SlopStudio: build app** | The default build task: configures if needed, then compiles what changed and links the studio and its translation catalogues. It leaves the test programs alone. The debug configurations that build first run this. |
| **SlopStudio: compile** | Configures if needed, then compiles what changed, test programs included. |
| **SlopStudio: build and validate** | The full check before a commit: compiles everything that changed, runs the tests and runs the validation scripts. |
| **SlopStudio: test** | The default test task: compiles what changed, then runs the Meson tests without the validation scripts. |
| **SlopStudio: build and launch app** | Builds the studio, then starts it with Qt on PATH. |
| **SlopStudio: configure** | Runs Meson's configure step again. The other tasks do this by themselves when it is needed. |
| **SlopStudio: launch app (no build)** | Starts the program you already built. **SlopStudio: launch CLI help (no build)** prints its command-line help. |
| **SlopStudio: build docs site** | Renders this manual as HTML in `build/docs-site` and reports any broken link. |
| **SlopStudio: regenerate branding** | Rebuilds the logo, icons and installer art in `assets/branding`. |
| **SlopStudio: check changelog and version** | Validates `CHANGELOG.md`. |

Every task that builds uses `builddir` with warning level 2 and warnings as errors, so no task
changes the options another one built with, and each compiles only the files that changed since
the last build. The first build of a new or wiped folder compiles everything. If you build in
`builddir` yourself with other options, for example `meson configure builddir -Dwerror=false`, the
next task sets them back and compiles every file again; give such builds their own folder.

Each test is its own program with the studio's libraries linked into it, several hundred in all.
After a change to a library source, the tasks that build the tests link every one of them again,
which takes minutes and rewrites tens of gigabytes. **SlopStudio: build app** links only the
studio, so use it while you work and the others before you commit.

The **Run and Debug** view offers **SlopStudio: debug app** and **SlopStudio: debug CLI help**, each
in four versions: Windows or Unix, and build first or no build. The Windows versions use the Visual
Studio debugger and put `C:\Qt\6.10.1\msvc2022_64\bin` on PATH; edit `.vscode/launch.json` if your
Qt is elsewhere. The Unix versions use GDB on Linux and LLDB on macOS. Debugging needs Microsoft's
C/C++ extension.

### Make a portable package

```sh
python scripts/package_portable.py --binary builddir/src/slopstudio --archive
```

On Windows, pass `builddir/src/slopstudio.exe`. The script stages a versioned folder in `dist`, or in
the folder given with `--output`, with the program under `bin`, the documentation including the
offline user guide, the translation catalogues, the sample projects (leave them out with
`--no-samples`), the licences, platform notes, `package-manifest.json` and `CHECKSUMS.sha256`.
`--archive` also writes a ZIP file, and `--docs-site build/docs-site` adds the HTML manual (build it
first with `python scripts/build_docs_site.py`, which needs `pip install -r scripts/requirements-docs.txt`).
The package does not include the Qt libraries: the release scripts add them for each platform, as
[Releasing](RELEASING.md#run-the-packaging-steps-locally) explains.

### Learn more

- [Contributing](CONTRIBUTING.md): task sizing, validation expectations and credits rules.
- [Architecture](ARCHITECTURE.md): how the studio's modules fit together.
- [Dependencies](DEPENDENCIES.md): every library and tool the build uses.
- [Packaging](PACKAGING.md): release packaging and validation.
