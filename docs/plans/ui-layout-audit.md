# Holistic UI Layout Scrutiny And Remediation Audit

This audit evaluates SlopStudio's entire desktop interface holistically against
the [UI Layout Design Specification](../UI_LAYOUT_DESIGN.md). Every finding is
grounded in direct source inspection of `src/app/` and live offscreen renders of
the current `slopstudio` executable (`--ui-snapshot`) at **1440 × 900** and
**1280 × 720** (100% text scale, English, Dark theme), across populated project,
map, package, material, code, and embedded editor states.

> [!NOTE]
> **Status: Rounds 1–2 remediation landed (2026-12-08).** SlopStudio is
> pre-alpha. Section 1 preserves the original baseline measurements; Section 8
> records Round 1 results and Section 9 records the verified Round 2 scrutiny
> and refinement pass.

## 1. Executive Scorecard Against Layout Budgets

The table below measures the live rendered primary canvas/editor area, stacked
vertical chrome height, horizontal chrome width, vertical icon columns, and
toolbar overflow chevrons against the budgets in
[UI Layout Design Specification §2](../UI_LAYOUT_DESIGN.md#2-quantitative-workspace-and-chrome-budgets).

| Surface (default open state) | Canvas rect & area at 1440 × 900 (target `>= 60%`) | Canvas rect & area at 1280 × 720 (target `>= 52%`) | Top chrome height (target `<= 96 px`, `<= 3` rows) | Concurrent vertical icon columns (target `<= 2`) | Overflow chevrons (`>`) at 1440 × 900 (target `0`) | Budget verdict |
| --- | --- | --- | --- | --- | --- | --- |
| **Levels** (2D default, populated map) | `606 × 471 px` (**22.0%**) | `446 × 291 px` (**14.1%**) | **352 px** (`8` stacked strips; `9` with 3D preview bar) | **3** (`ModeRail` + 2× `StudioSidebar`) | **2** (`viewportToolBar`, `levelAuthoringBar`; **3** at 1280 × 720) | **Severe fail** |
| **Mesh Editor** (embedded tab) | `721 × 585 px` (**32.5%**) | `561 × 405 px` (**24.7%**) | **203 px** (`5` strips incl. double menu bar & 2 tab bars) | **4** (`ModeRail` + 2× `StudioSidebar` + `meshToolShelf`) | **1** (`meshToolHeader`; **2** at 1280 × 720) | **Fail** (best widgets, still chrome-heavy) |
| **Models Browser** (populated `.pk3`) | `786 × 685 px` (**41.5%**) | `~626 × 505 px` (~**34.3%**) | **138 px** (`4` strips incl. `"Model ready"` warning banner) | **3** (`ModeRail` + 2× `StudioSidebar`) | **1** (`viewportToolBar` hides `Cull backfaces` + `Frame Model`) | **Fail** |
| **Textures Browser** (populated `.pk3`) | Preview `~690 × 530 px` (~**28.2%**; `~153 px` lost during thumbnail load) | Shrinks further under `153 px` placeholder stack | **142 px** idle / **295 px** loading (`3`–`4` strips + 3 skeleton rows) | **1** (`ModeRail`) | **0** | **Fail** |
| **Texture Editor** (embedded tab) | ~`750 × 560 px` (~**32.4%**) | ~`600 × 400 px` (~**26.0%**) | **~165 px** (`4` strips) + `~135 px` text-only vertical tool strip | **1** (`ModeRail`) + wide text strip | **0** | **Fail** |
| **Audio Browser** (populated `.pk3`) | Waveform `1077 × 373 px` (**31.0%**) | ~`920 × 260 px` (~**26.0%**) | **185 px** (`4` strips incl. full-width `Position` row) | **1** (`ModeRail`) | **0** | **Partial / Fail** |
| **Audio Editor & Session DAW** (embedded tabs) | Constrained inside double-nested `QScrollArea` + 3–4 stacked toolbars + 8-row form | Requires whole-page scrolling | **~180–240 px** (`4`–`5` bars) | **1** (`ModeRail`) | Toolbars clip/wrap | **Severe fail** |
| **Packages** (populated `.pk3`) | Entry list `~640 × 675 px` (**33.3%**) | ~`500 × 495 px` (**26.9%**) | **143 px** (`3` strips + breadcrumb + recovery line) | **1** (`ModeRail`) | **1** (`Save As` clipped by `>` at 1440 × 900) | **Fail** |
| **Code** (file open, 0 diagnostics) | Editor `1045 × 341 px` (**27.5%**) | `986 × 316 px` (**33.8%**) | **227 px** (`5` strips incl. sparse header + toolbar + tab + breadcrumb) + **332 px** locked bottom panel | **1** (`ModeRail`) | **0** | **Fail** |
| **Materials / Shaders** (`.shader` open) | Node graph `842 × 326 px` (**21.2%**) | Node graph `735 × 205 px` (**16.3%**) | **531 px** above node graph (legacy path bar + double tabs + preview) | **1** (`ModeRail`) | **0** (tabs fold to icons at 1280 × 720) | **Severe fail** |
| **Build** (Pipeline tab) | Diagram + Stages + raw text wall | Diagram + truncated text wall | **227 px** (`4` strips + warning banner) | **1** (`ModeRail`) | **0** at 1440 (`1` at 1280 × 720) | **Partial / Fail** |
| **Workspace** (Project open) | Scrollable card dashboard | Scrollable card dashboard | **124 px** (`2` strips + warning banner) | **1** (`ModeRail`) | **0** | **Partial** (cleanest shell chrome, duplicated cards) |
| **Settings** | 760 px max-width scrolling form | 760 px max-width scrolling form | **83 px** (`2` strips) | **1** (`ModeRail`) | **0** | **Pass** (needs organisation cleanup) |

### Key Takeaway From Measurements

Not a single primary creative surface currently meets the `>= 60%` workspace
area target at `1440 × 900` or the `<= 96 px` top-chrome budget. On **Levels**
at `1280 × 720`, **85.9% of the window is chrome, toolbars, warnings, and open
sidebars**, leaving a `446 × 291 px` (`14.1%`) postage stamp for editing a
level.

## 2. What Already Works Well (Foundations To Preserve)

Scrutiny must recognise strong engineering that already moves SlopStudio toward
the design target so remediation builds on it rather than discarding it:

- **Token-driven dark studio theme (`src/app/studio_theme.*`)**: Neutral
  charcoal hierarchy, Slop Orange (`#E8841A`) accent, `StudioProxyStyle`
  visible checkboxes/chevrons, two-tier selection contrast (`selection` vs
  quieter `rowSelection`), and automated WCAG AA contrast tests across all four
  themes and colour-vision modes.
- **Auto-folding `ModeRail` (`src/app/studio_layout.*`)**: Rests at `52 px` and
  expands over the page without reflowing content, with keyboard support and
  reduced-motion handling.
- **Single-row `StudioMenuBar` inside `studioToolBar`
  (`application_shell.cpp:17810-17963`)**: Eliminates a dedicated top menu row
  on Windows and Linux while preserving native menus on macOS, with a centred
  `CommandSearchButton` showing keycaps.
- **Blender-inspired `StudioSidebar` & `SidebarSection`
  (`src/app/studio_sidebar.*`)**: Vertical glyph tabs with group rules,
  click-current-tab-to-fold, profile-driven tab arrangements
  (`core/level_sidebar.*`, `core/model_sidebar.*`), RTL mirroring, and
  keyboard accessibility.
- **Mesh Editor interaction primitives (`src/app/model_editor_tools.*`,
  `model_editor_layout.cpp`)**: Interactive 3D navigation gizmo, floating
  **Adjust Last Operation (`F9`)** card, compact icon-only vertical
  `meshToolShelf`, single compact `statusRow` (merging material loading inline
  rather than adding a separate bar), and the automatic `< 45%` viewport-width
  sidebar folding floor.
- **Unified Command Registry, Command Palette & Go to File
  (`src/app/studio_actions.*`)**: Floating keycap-annotated pickers, surface-
  scoped shortcuts, and customisable bindings.
- **Purposeful custom visualisations (`src/app/studio_charts.*`,
  `viewport_hud.*`, `studio_progress.*`)**: `PipelineChart`, `CompositionChart`,
  `ActivityTimelineChart`, `ViewportHud`, and the shared `studioWorkTracker()`
  + status-bar `BusyIndicator` ring.
- **Accessibility & localisation rigour**: Offscreen smoke tests covering
  100%–200% text scale, high-contrast themes, RTL mirroring, and 35% string
  expansion.

## 3. Seven Systemic Layout Failures

### Failure 1: Severe Vertical & Horizontal Chrome Inflation

Across the studio, chrome layers accumulated additively as features were built:

- `assembleStudioPage()` (`application_shell.cpp:1143-1189`) stacks `PageHeader`
  (`44 px`) over `pageToolBar` (`59 px` due to margins/padding) over
  `LoadingPane` (`44`–`153 px`), before a workbench even adds its own viewport
  toolbars or tab bars.
- On **Levels**, `centreLayout` (`application_shell.cpp:3170-3180`) stacks four
  more widgets above `m_levelMapViews`: `viewportToolBar`,
  `buildLevelAuthoringBar()`, `buildLevelPreviewStatus()`, and
  `buildLevelMaterialTools()` (which itself adds 2–3 rows). Combined with the
  shell bar, `PageHeader`, document bar, and `LoadingPane`, **352 px** sits
  above the map canvas (`39.1%` of 900p height; `48.9%` of 720p height).
- Simultaneously, `levelsWorkbench` (`application_shell.cpp:3722-3723`) opens
  both `m_levelLeadingSidebar` (`366 px`) and `m_levelTrailingSidebar`
  (`396 px`) by default alongside `ModeRail` (`52 px`), consuming **834 px**
  (`57.9%` of 1440 px width; `65.2%` of 1280 px width).
- On **Code**, the bottom `m_codeOutputTabs` panel (`application_shell.cpp:6712`)
  has `setChildrenCollapsible(false)` and stays open at ~`300 px` height even
  when the file has **zero diagnostics**, cutting the active code editor to
  **27.5%** of a 1440 × 900 window.
- On **Materials**, an orphaned legacy `Shader script path` toolbar (`59 px`),
  a warning `LoadingPane` (`44 px`), an outer `Materials | Script Outline` tab
  bar, the preview transport block, and an inner 6-tab bar leave only **205 px**
  of vertical height for the node graph at `1280 × 720` (**16.3%** area).

### Failure 2: Four-Pattern Side-Panel Fragmentation

Despite having a polished, accessible, foldable `StudioSidebar` widget, only
three surfaces use it (Levels, Models browser, Mesh Editor). The rest of the
studio fragments into four incompatible container patterns:

1. **`StudioSidebar` (foldable vertical icon tabs)**: Levels, Models browser,
   Mesh Editor.
2. **Non-foldable `QTabWidget::South` + raw `QSplitter`**: Packages, Textures
   browser, Audio browser, Code, Prop Designer (`QTabWidget::North`).
3. **`QComboBox` driving a hidden-tab `QTabWidget`**: Texture Editor
   (`texture_editor_dialog.cpp:646-652`) — hides all other inspector categories
   behind a 10-item dropdown so Layers and Paint/Colour cannot be viewed
   together.
4. **Raw flat `QScrollArea` columns with zero sidebars**: Audio Editor,
   Multitrack Audio Session, Model Assembly.

Users switching between modules cannot rely on consistent collapse gestures,
keyboard panel cycling, or visual landmarks.

### Failure 3: Embedded Editor Chrome Doubling (`StudioEditorPage`)

Hosting standalone `QDialog` editors inside `StudioEditorPage` tabs
(`src/app/studio_editor_page.cpp`) kept users inside one window, but left each
dialog's window-level chrome intact:

- **Mesh Editor (`mesh-editor.png`)** renders **two stacked menu bars**
  (`File Edit View Project Build Tools Help` above `assetWorkspace` tabs above
  `Model View Select Add Mesh Vertex Edge Face UV`), **two stacked status
  bars** at the bottom, and **four vertical icon columns** across the window
  (`ModeRail` + leading `StudioSidebar` tab strip + `meshToolShelf` + trailing
  `StudioSidebar` tab strip).
- **Audio Editor** (`audio_editor_dialog.cpp:179-612`) and **Audio Session**
  (`audio_session_dialog.cpp:134-141`) each wrap their entire layout (including
  top toolbars) inside a `QScrollArea`, which `StudioEditorPage` wraps inside a
  **second `QScrollArea`**. Audio Editor also leaves a redundant
  `QDialogButtonBox::Close` button at the bottom right inside a closable tab.
- **Texture Editor** (`texture_editor_dialog.cpp:105-205`) stacks **five
  separate status `QLabel`s** (`m_contextLabel`, `m_dimensions`,
  `m_pixelLabel`, `m_recoveryStatus`, `m_status`) on top of the shell's status
  bar.

### Failure 4: Control Duplication And Toolbar Overflow At Standard Desktop Width

Even at **1440 × 900 (100% English)**, primary controls duplicate across
adjacent strips and overflow into `>` chevrons:

- **Levels `levelMaterialTools` (`level_material_paint_actions.cpp:19-103`)**
  stays permanently visible even in 2D Plan mode with **Select** active,
  showing a `Camera tool` dropdown (`Navigate / Paint / Sample / Draw Brush`)
  directly beneath `levelAuthoringBar`'s identical `Paint`, `Sample`, and
  `Draw Brush` icon buttons.
- **Levels overflow cascade**: At `1440 × 900`, `viewportToolBar` overflows
  (`3D`, `Controls`, `Layout`, and `Saved Views` are ALL hidden behind `>`)
  and `levelAuthoringBar` overflows (`Select`, `Transform`, `Geometry`, and
  `Surfaces` menus are hidden behind a second `>`). At `1280 × 720`, the
  window topbar overflows too (`Launch Game` disappears behind a **third
  simultaneous `>` chevron**).
- **Levels `Show` menu vs `View` sidebar**: The same 12+ display toggles
  appear both in `viewportToolBar`'s `Show` `QMenu` (which closes after every
  single click) and as a full checkbox wall in the `View` sidebar tab;
  `Textures` repeats a third time in `levelPreviewStatus`.
- **Packages toolbar overflow**: `application_shell.cpp:3969-4078` packs 19
  controls into one `pageToolBar` so `Save As` collides with the overflow
  chevron at `1440 × 900`.
- **Models browser overflow**: At `1440 × 900`, `viewportToolBar` hides `Cull
  backfaces` and `Frame Model` behind `>` partly because `m_modelSpeed` renders
  as a wide `10.000000 fps` `QDoubleSpinBox`.
- **Texture Editor**: Duplicates its 11 drawing tools across both a wide
  text-only vertical `m_toolStrip` and a `Tool` `QComboBox` in the Paint tab.
- **Build & Workspace**: `Run Build Pipeline` / `Launch Game` repeat between
  the topbar and Build header/Launch tab; `Recent Activity` repeats twice on
  Workspace (`Project Health > Timeline` tab + `Recent Activity` card) plus the
  `Activity` dock.

### Failure 5: Modal Dialog Sprawl Blocking Creative Flow

Across the codebase, iterative authoring workflows still interrupt the user
with blocking `.exec()` or `.open()` dialogs:

- **Audio module**: **32 distinct sub-dialogs** (16 dedicated classes + 16
  inline `QDialog`/`QInputDialog`s), including routine DAW surfaces that must
  be live and inline: **Track Mixer**, **Clip Inspector**, **Track Effects**,
  **Master Effects**, **Routing / Sends**, **Automation**, **Tempo / Meter**,
  **Range**, and **Meters**.
- **Modeller**: **36 `model_*dialog*.cpp` files** (including skin painting,
  weight painting, animation curves, key editing, IK, constraints, LOD,
  surfaces, material slots).
- **Levels**: **34 `level_*dialog*.cpp` / `brush_*` / `patch_*` files**
  (transform, move, resize, scale, rotate, primitive creation, surface, sweep,
  wrap, find/replace), with no viewport **`Adjust Last Operation` (`F9`)**
  alternative.

### Failure 6: Text-Wall Inspectors, Noisy Loading Strips, And Dated Desktop Widgets

- **`DetailDrawer` monospace walls as primary views**: On **Packages**
  (`06-packages.png`), **Textures** (`04-textures.png`), **Build**
  (`09-build.png`), **Activity** (`11-activity-panel.png`), and **Inspector**
  (`workspace.png`), the default right-hand panel presents a mini section list
  over a raw monospace `QTextEdit` dump (`Preview kind: Image / Dimensions:
  unknown…`, `Build pipeline result / Dry run: yes…`). On Packages, the
  actual graphical `Preview` tab is hidden behind `Details`.
- **`LoadingPane` layout disruption**:
  - On **Textures** (`04-textures.png`), while thumbnails decode lazily,
    `LoadingPane` renders **three grey placeholder skeleton bars (`153 px`)
    directly above the already-rendered image grid and decoded preview**,
    jumping the entire workspace vertically when decoding finishes.
  - On **Models** (`03-models.png`), an idle loaded model displays an amber
    warning strip (`▲ Model ready · Models · 1 surfaces… 0 material image(s)
    ready.`) taking `~38 px` permanently above the viewport.
  - On **Levels** (`02-levels.png`), routine informational warnings (`▲
    Warnings · Level Map · path / 11 objects / 6 unique textures`) sit as a
    permanent `44 px` strip repeating information already shown in the header,
    viewport HUD, and Health tab.
- **Unrefined numeric, colour, and outliner controls**:
  - `QDoubleSpinBox` displays `0.000000` (Mesh Editor `Item` tab) and
    `10.000000 fps` (Models viewport bar) with cramped up/down arrows and no
    drag-scrubbing or math expressions.
  - Levels **Inspector** (`02-levels.png`) gives `Transform` 7 stacked rows
    (`Centre X/Y/Z` + `Size X/Y/Z` + hint), pushing the entire **Entity
    Properties** grid completely off-screen at `1280 × 720`.
  - Levels **Shapes** tab (`levels-tabs-shapes-tools.png`) renders each
    primitive (`Box`, `Wedge`, `Cylinder`, and so on) as a giant full-width ~`60 px`
    tall stacked tile instead of a compact 2- or 3-column icon grid, forcing
    vertical scrolling just to reach `Room` or `Stairs`.
  - Mesh Editor's **Outliner** (`mesh-editor.png`) defaults to a raw flat
    triangle index table (`Face 0 | 0 | 1 | 2`) instead of a hierarchical
    scene/surface/rig/animation tree.
  - Texture Editor's **Paint** tab uses a raw `#00000000` `QLineEdit` plus a
    separate `Choose Color…` button instead of an inline colour swatch +
    palette popover.

### Failure 7: Inconsistent Cross-Surface Semantics And Orphaned Chrome

- **Global Dock toggle asymmetry**: Status bar has checkable toggles for
  **Activity** and **Inspector**, but omits **Assistant** (hidden behind the AI
  status chip or View menu).
- **Tab-scoped toolbars pinned across unrelated tabs**:
  - **Materials**: `Shader script path` + `Inspect` toolbar stays pinned across
    the entire `Materials` tab even though it belongs only to loose-script
    inspection (`Script Outline`), and `m_advancedStudioState` retains stale
    `"Advanced Studio"` labels (`application_shell.cpp:5596`).
  - **Build**: `Pipeline` / `Input` toolbar stays pinned when viewing the
    **Toolchain** (`12-build-toolchain.png`) and **Launch and Test** tabs.
- **Scattered recovery settings**: On **Settings**, `Audio Recovery` and
  `Model Recovery` sit under **Getting Started** (`10-settings.png`), Session
  and Crash recovery sit under **Appearance and Language > Startup and
  Recovery**, and Texture recovery sits only inside Texture Editor's `Recovery`
  dropdown tab.
- **Sidebar tab-edge inconsistency**: On Levels and Mesh Editor, the leading
  `StudioSidebar` puts its `SidebarTabBar` on `TabEdge::Trailing` (the *inner*
  edge beside the viewport) while the trailing sidebar puts its bar on
  `TabEdge::Leading` (also beside the viewport). Visually this frames the
  canvas in two inner icon gutters, which collides directly with `meshToolShelf`
  on Mesh Editor and creates 3–4 vertical icon strips across one window.

## 4. Surface-By-Surface Holistic Scrutiny

### 4.1 Shell Chrome, Docks & Overlays (`application_shell.cpp`, `studio_layout.*`)
- **Strengths**: Single-row menu+toolbar topbar (`39 px`), auto-collapsing
  `ModeRail` (`52 px`), floating keycap Command Palette (`14-command-palette.png`)
  and Go to File, quiet flat status bar (`31 px`) with graceful chip folding.
- **Defects**:
  - At `1280 × 720`, `studioToolBar` overflows `Launch Game` behind `>` because
    the three icon-only Open buttons (`Open Project`, `Open Package`, `Open
    Map`), wide `Search commands` field, and full-text `Run Build Pipeline` +
    `Launch Game` labels compete for width.
  - `Activity` dock (`11-activity-panel.png`) nests a `DetailDrawer` inside a
    300 px dock, forcing two stacked lists (`m_activityTasks` +
    `m_activityDrawer`'s section list) above a narrow 5-line raw log box.
  - `Assistant` dock lacks a peer status-bar toggle beside `Activity` and
    `Inspector`.
  - No global **Maximise Active Pane (`Ctrl+Space`)** or **Full Focus
    (`Ctrl+Alt+Space`)** shell command outside Levels' four-view pane swap.

### 4.2 Workspace (`application_shell.cpp:2032-2431`, `01-workspace.png`)
- **Strengths**: Clean 4-column `ReflowGrid` of live `NavigationTile`s showing
  real context (`sample_q3.map · 4 entities · 7 brushes`), actionable
  `Project Health` card, and balanced 3:2 card grid.
- **Defects**:
  - `Game Installations` footer (`Add`, `Import Detected`, `Index Assets`,
    `Allow test maps`, `Use`, `Remove`) uses a non-wrapping `QHBoxLayout` that
    already clips `Import Detected` to `Import Detecte` when the Activity dock
    is open (`11-activity-panel.png`).
  - `Recent Activity` is duplicated on the same page (`Project Health >
    Timeline` tab AND the bottom-right `Recent Activity` card), while
    `Workspace Details` (another `DetailDrawer` text dump) scrolls off the
    bottom of the screen.
  - `Project Health` tab bar folds 4 of its 5 tabs to icon-only even at
    `1440 × 900` with no docks open (`01-workspace.png`), because its icons +
    padding exceed half the left column width.

### 4.3 Levels (`application_shell.cpp:2455-3838`, `02-levels.png`, `levels-tabs-*.png`)
- **Strengths**: Rich profile-driven `StudioSidebar` architecture (14 tabs, 10
  profile families), crisp 2D grid + selection labels + `ViewportHud`, refined
  entity summary card with inline colour swatches, live query filtering, and
  inline add/remove key bar.
- **Defects (Highest Priority in Studio)**:
  - **Viewport starvation**: **22.0%** area at 1440 × 900; **14.1%** at
    1280 × 720 (`352 px` top chrome, `834 px` side chrome).
  - **Redundant permanent bars**: `PageHeader` (7 buttons) + `toolBar`
    (full-width path `QLineEdit` + Auto + Game Pack + Reload + Compiler combo +
    Run Profile + Copy CLI) + permanent warning `LoadingPane` +
    `viewportToolBar` (overflowing) + `levelAuthoringBar` (overflowing) +
    `levelPreviewStatus` (in 3D) + `levelMaterialTools` (2–3 rows, permanently
    shown in 2D even when idle) + `m_levelMapHover`.
  - **Double open sidebars by default**: Both `Outliner` (366 px) and
    `Inspector` (396 px) open together on a 1280–1440 px screen.
  - **Inspector vertical bloat**: `Transform` uses 6 full-width rows + 2
    sub-headings + caption, pushing entity properties below the fold at
    1280 × 720.
  - **Shapes tab waste (`levels-tabs-shapes-tools.png`)**: Single-column 60 px
    tall buttons instead of a 3-column compact icon tile grid.
  - **Health tab (`levels-tabs-sounds-health.png`)**: `Fix / Fix All / Ignore /
    Ignored` bar shows an awkward black vertical scrollbar artifact beside `Fix
    All`, and issues render as plain word-wrapped monospace-style paragraphs
    rather than scannable icon+badge issue cards.
  - **Missing Blender ergonomics**: No 3D orientation gizmo on the 3D camera,
    no `StudioPopover` for `Show` overlays (menu closes on every click), and no
    `Adjust Last Operation` (`F9`) card for primitives/clips/transforms.

### 4.4 Models Browser & Embedded Modellers (`03-models.png`, `mesh-editor.png`, `props.png`)
- **Models Browser (`application_shell.cpp:6027-6289`)**:
  - Relatively clean `41.5%` viewport at 1440 × 900, but marred by an amber
    `"▲ Model ready"` warning strip (`38 px`), a `10.000000 fps` spinbox that
    causes `viewportToolBar` to overflow `Cull backfaces` and `Frame Model`, a
    leading sidebar that wraps only a single tab (`Models`), and no 3D
    orientation gizmo.
- **Mesh Editor (`model_editor_dialog.cpp`, `model_editor_tools.cpp`)**:
  - Best widget ergonomics in the studio (3D navigation gizmo, `F9` Adjust Last
    Operation, icon-only `meshToolShelf`, single compact `statusRow`, `< 45%`
    auto-fold).
  - Fails spatial budgets due to **double menu bar**, **double status bar**,
    **4 vertical icon columns**, **32.5%** (1440p) / **24.7%** (720p) viewport
    area, `meshToolHeader` overflow, `0.000000` 6-decimal spinboxes stacked
    loosely on `Item`, and a raw triangle-index table masquerading as the
    `Outliner`.
- **Prop Designer (`model_design_dialog.cpp`, `props.png`) & Model Assembly
  (`model_assembly_dialog.cpp`)**:
  - Completely diverge from Mesh Editor: text-only toolbars, no `StudioSidebar`,
    no 3D gizmo, `0.000000` spinboxes, and Model Assembly dumps a 19-button
    text toolbar + 5-row control grid + flat ungrouped right form.

### 4.5 Textures Browser & Texture Editor (`04-textures.png`, `textures.png`)
- **Textures Browser**:
  - `LoadingPane` expands to `153 px` of placeholder rows *above* an already
    visible preview and list while thumbnails load.
  - Uses non-foldable `QTabWidget::South` (`Details` `DetailDrawer` text dump
    first, hiding visual `Palette` swatches on tab 2).
- **Texture Editor**:
  - Wide `ToolButtonTextOnly` vertical `m_toolStrip` steals ~`135 px` width
    while duplicating the `Tool` combo inside the Paint panel.
  - `QComboBox`-switched hidden `QTabWidget` prevents viewing `Layers` and
    `Paint / Colour` together.
  - Five stacked status labels, zero sliders/scrubbers, raw hex colour text
    field + modal `QColorDialog`.

### 4.6 Audio Browser, Audio Editor & Multitrack Session DAW (`05-audio.png`, `audio.png`, `arrangement.png`)
- **Audio Browser**:
  - `Position` slider spans the full window width *above* both the Sounds list
    and waveform (`05-audio.png`), breaking spatial grouping.
  - `Format` property grid is clean and legible, though non-foldable.
- **Audio Editor (`audio_editor_dialog.cpp`)**:
  - Double-nested `QScrollArea`, 4 stacked `QToolBar`s, single-column layout
    stacking form rows and `Package Handoff` below the waveform, plus a stray
    `Close` button inside an embedded tab.
- **Multitrack Session DAW (`audio_session_dialog.cpp`)**:
  - Double-nested `QScrollArea`, 3 dense toolbars (12 + 16 + 9 controls = 37
    buttons), an 8-row central `QFormLayout` under the timeline, zero inline
    mixer/fader/pan/meter controls, and **21 sub-dialogs** (32 across the
    Audio module) blocking every routine mixing or editing task.

### 4.7 Packages (`application_shell.cpp:3893-4362`, `06-packages.png`)
- **Strengths**: Clear 3-pane asset-browser flow (Folders | Entries +
  Breadcrumb | Inspector), query filter, drag-in/drag-out, `CompositionChart`.
- **Defects**:
  - Crowded 7-button `PageHeader` + 19-control `pageToolBar` that clips `Save
    As` into the `>` chevron at `1440 × 900`.
  - Default inspector opens to `Details` (`DetailDrawer` raw monospace text
    dump reading `Format: unknown / Dimensions: unknown` even when the header
    above it says `Standard image (Qt decoder), 64 x 64`), hiding the actual
    graphical `Preview` behind tab 2.
  - Side panes are non-foldable raw splitters, not `StudioSidebar`.

### 4.8 Code (`application_shell.cpp:6491-6782`, `07-code.png`)
- **Strengths**: Clean `StudioCodeEditor` (gutter, folding, sticky headers,
  breadcrumbs, split editor groups, find/replace bar).
- **Defects**:
  - `PageHeader` has only 1 button (`Index Code`), wasting `44 px` above a
    separate 5-button `pageToolBar` (`59 px`).
  - Bottom `Problems / Search Results / Index / Quick Info / Language Server`
    panel cannot collapse (`setChildrenCollapsible(false)`) and consumes
    `~300 px` even when showing `"No diagnostics for this file."` — cutting
    active code area to **27.5%**.
  - Left `Files / Outline` panel cannot fold to an icon rail.
  - Shared `statusRow` (caret, UTF-8, CRLF, language) sits above the editor
    instead of in the bottom status bar and does not differentiate split panes.

### 4.9 Materials / Shaders (`application_shell.cpp:5555-5687`, `material_workbench.cpp`, `08-shaders.png`)
- **Strengths**: Genuine live animated preview + bidirectional Node Graph <->
  Text editor (`MaterialGraphView` + `StudioCodeEditor`), clean inline
  `documentBar` (`New Material | Revert | Save | More`) in the tab corner.
- **Defects**:
  - Orphaned legacy `Shader script path` + `Inspect` toolbar (`59 px`) and
    warning `LoadingPane` (`44 px`) sit above the entire workbench even in
    `Materials` mode.
  - Double-nested top tab bars (`Materials | Script Outline` over `Nodes |
    Text | Images | Problems | Details | Maps`).
  - Empty `"Select a node to edit its properties."` right panel stays open at
    ~`240 px` permanently, while the vertical split leaves only **205 px** of
    node graph height at `1280 × 720` (**16.3%** area).

### 4.10 Build (`application_shell.cpp:4364-4835`, `09-build.png`, `12-build-toolchain.png`)
- **Strengths**: Graphical `PipelineChart` showing stages in reading order with
  clear state glyphs, clean `Toolchain` table (`12-build-toolchain.png`) with
  automatic/override provenance.
- **Defects**:
  - Duplicates `Run Build Pipeline` / `Launch Game` from the shell topbar.
  - Pins the `Pipeline / Input` toolbar across `Toolchain` and `Launch and
    Test`, where it is irrelevant (and overflows `Explain` at 1280 × 720).
  - `Build Details` defaults to a massive raw monospace `DetailDrawer` dump
    instead of structured per-stage summary cards + expandable log.

### 4.11 Settings (`application_shell.cpp:4869-5553`, `10-settings.png`, `15–17-settings-*.png`)
- **Strengths**: Live search filtering categories and scrolling to matches,
  clean 760 px readable form column, live regional format preview, GPU backend
  diagnostics.
- **Defects**:
  - `Audio Recovery` and `Model Recovery` sit misplaced under **Getting
    Started** instead of **Appearance and Language > Startup and Recovery**
    (while Texture recovery lives outside Settings altogether).
  - Uses a fixed non-splitter `QHBoxLayout` and a one-off `plannedToggle` arrow
    button instead of `SidebarSection`.

## 5. Cross-Module Handoff And Cohesion Gaps

Because SlopStudio is an integrated all-in-one studio, layout inconsistencies
compound across module boundaries:

- **Levels <-> Materials <-> Textures**: Clicking **Reveal Material** or
  **Edit Texture** shifts the user from a `StudioSidebar` environment (Levels)
  to a double-tabbed non-sidebar workbench (Materials) to a `QComboBox`-driven
  text-strip editor (Texture Editor). Each transition resets mental models for
  closing panels, switching tools, and reading status.
- **Models Browser <-> Mesh Editor <-> Prop Designer <-> Assembly**: Four tabs
  inside the *same* **Models** module currently use three completely different
  layout architectures, toolbar styles, and numeric precision formats.
- **Levels <-> Audio**: Placing a sound entity in Levels uses a collapsible
  sidebar preview, while clicking into Audio Editor / Session drops the user
  into a double-scrolled modal-heavy desktop form with 32 sub-dialogs.

## 6. Prioritised Remediation Plan (Waves 1–4)

Remediation should land incrementally in four waves, each protected by
automated offscreen layout-ratio and zero-overflow smoke tests so chrome creep
cannot return.

### Wave 1: Reclaim Workspace & Eliminate Chrome Bloat (Highest Immediate Impact)

Target: lift **Levels** canvas area from **22% -> >= 60%** (1440p) and
**14% -> >= 52%** (720p), and eliminate every 1440p overflow chevron.

1. **Collapse Levels top chrome from 8–9 rows to 2–3 rows**:
   - Merge `PageHeader` + document path/engine/game-pack/compile bar into one
     `34 px` Levels header with a clickable **Map Context Pill** popover.
   - Move `levelAuthoringBar`'s 13 icon tools into a `34 px` vertical
     `StudioToolShelf` inside the viewport's leading edge (`T` toggle).
   - Hide `levelMaterialTools` completely unless `Paint`, `Sample`, or
     `Draw Brush` is the active tool (and remove its duplicate `Camera tool`
     dropdown), collapsing it into a single contextual tool-settings strip.
   - Fold `LoadingPane` advisory/ready banners into compact header/status
     badges across Levels, Models (`"Model ready"`), and Materials; fix
     Textures' `LoadingPane` so placeholder rows never render above populated
     content.
2. **Single-sidebar default + collapsible drawers**:
   - Default Levels leading sidebar to folded on `<= 1440 px` screens (or stack
     Outliner above Inspector on the trailing edge with `AssetShelfDrawer` at
     bottom), keeping profile overrides and `>= 55%` viewport width guard.
   - Make Code's bottom output panel collapsible and collapsed by default when
     diagnostics = 0; merge Code's 1-button `PageHeader` and `pageToolBar`.
   - Remove Materials' orphaned `Shader script path` toolbar, flatten its
     double tab bars, and auto-hide its empty Node Properties panel until a
     node is selected.
   - Fix Packages' `pageToolBar` overflow at `1440 × 900`, move Audio Browser's
     `Position` slider inside the waveform pane, scope Build's Pipeline toolbar
     to the Pipeline tab, and wrap Workspace's `Game Installations` button row.
3. **Add shell-wide Focus & Maximise commands**:
   - Wire `Ctrl+Space` (**Maximise Active Pane**) and `Ctrl+Alt+Space` (**Full
     Focus**) consistently across Levels, Models/Mesh Editor, Textures, Audio,
     Code, and Materials, and add an **Assistant** toggle beside **Activity**
     and **Inspector** on the status bar.

### Wave 2: Shared Modern Widget Library & Embedded Editor Unification

Target: introduce the Blender-inspired Qt 6 widget kit and unify embedded
editors with the shell.

1. **Build shared primitives in `src/app/`**:
   - `StudioNumberField` (drag-scrub, `Shift` fine, `Ctrl` snap, math eval,
     clean number formatting, fill bar) + `VectorFieldGroup` (`X/Y/Z` joined
     rows with colour+letter cues).
   - `StudioPopover` (non-closing multi-toggle popovers for Levels `Show`
     overlays, shading, snapping, and colour/palette picking).
   - `SegmentedControl`, `StudioToolShelf`, `ColorSwatchField`, and
     `SplitPropertyLayout`.
   - Generalise Mesh Editor's `AdjustLastOperationCard` (`F9`) and
     `ModelNavigationGizmo` (universal 3D orientation gizmo on `ModelViewport`).
2. **Eliminate embedded editor chrome doubling**:
   - Merge Mesh Editor's `meshMenuBar` into the shell topbar when active and
     route its `statusRow` into the unified shell `QStatusBar`.
   - Remove double-nested `QScrollArea`s from Audio Editor and Audio Session,
     and remove Audio Editor's stray `Close` button.
   - Unify status-bar dynamic key hints (Blender-style active gesture hints).

### Wave 3: Universal `StudioSidebar` Adoption & Visual-First Inspectors

Target: retire all ad-hoc side-panel patterns and text-wall primary views.

1. **Migrate remaining surfaces onto `StudioSidebar` + `SidebarSection`**:
   - Texture Editor (replace `QComboBox` hidden-tab switcher + wide text
     `m_toolStrip` with `StudioToolShelf` + `StudioSidebar` allowing
     simultaneous Layers & Paint/Colour).
   - Packages, Textures Browser, Code (`Files`/`Outline`), Materials
     (Library + Node Properties), Prop Designer, and Model Assembly.
   - Reorganise Settings recovery preferences into **Startup and Recovery**.
2. **Replace text-wall `DetailDrawer` defaults with graphical summaries**:
   - Packages & Textures: visual preview + PropertyGrid first; raw metadata
     collapsed.
   - Build: interactive per-stage summary cards + Problems list; raw log
     collapsed.
   - Levels: compact `VectorFieldGroup` Transform (2–3 rows so Entity
     Properties always stay above the fold), 3-column Shapes tile grid, inline
     8-way Angle Compass, and visual Surface UV preview tile.
   - Mesh Editor: hierarchical Scene/Surface/Rig/Clip Outliner replacing the
     raw triangle-index table.

### Wave 4: De-Modalise Iterative Workflows (Especially Audio DAW & Levels/Modeller)

Target: replace high-frequency blocking `.exec()` dialogs with inline
sidebars, docked panes, and `F9` adjusters.

1. **Multitrack Audio Session DAW overhaul**:
   - Inline track headers (Mute/Solo/Arm, Gain/Pan `StudioNumberField`, live
     Peak/RMS meter) aligned to `AudioSessionTimeline` + expandable inline
     Automation lanes.
   - Trailing `StudioSidebar` hosting Track/Clip Inspector, Effects Rack,
     Routing/Sends, Media Pool, and Master Meters — retiring routine modal
     dialogs (`Track Mixer`, `Clip Inspector`, `Effects`, `Routing`,
     `Automation`, `Meters`).
2. **Levels & Modeller `F9` adoption**:
   - Route non-destructive primitive creation, bevel, hollow, array, sweep,
     rotate, and filter adjustments through `AdjustLastOperationCard` (`F9`),
     keeping modal dialogs strictly for file I/O, destructive confirmations,
     and multi-step import/release wizards.

## 7. Automated Acceptance Gates

Extend the offscreen UI smoke suite (`ui-primitives-smoke`,
`model-editor-layout-ui-smoke`, and the new `studio-layout-budget-ui-smoke`) to
assert on every pull request at both `1440 × 900` and `1280 × 720` (100% Dark
and 200% High-Contrast RTL with +35% expanded text):

- [x] `studio-layout-budget-ui-smoke` automated gate added covering primary
      workspace ratios (`>= 45%` Levels 1440p, `>= 42%` Levels 720p, `>= 50%`
      Code 1440p, Focus Workspace expansion), topbar & surface zero-overflow at
      1440p, zero topbar overflow at 720p, `StudioPopover` / `CollapsibleDrawer`
      / `StudioSidebar` / `ModelViewport` orientation gizmo behaviour, and new
      shared widget unit & accessibility checks.
- [x] Zero toolbar overflow chevrons (`qt_toolbar_ext_button` hidden) at
      `1440 × 900` (100% EN) across Shell topbar, Levels, Models, Packages,
      Code, Materials, Textures, Audio, Build, and Workspace; zero topbar
      overflow (`Launch Game` visible) at `1280 × 720`.
- [x] `LoadingPane` busy skeleton placeholder suppression above live previews
      (`Textures`, `Models`, `Audio`, `Levels`) and routine warning suppression
      on idle loaded canvases.
- [x] Full WCAG AA contrast, keyboard reachability, RTL mirroring, and 200%
      no-clip compliance verified across 20 UI smoke tests (including
      `level-sidebar-ui-smoke`, `level-transform-layout-ui-smoke`,
      `asset-workbench-ui-smoke`, `shell-interaction-smoke`,
      `model-design-ui-smoke`, `model-editor-layout-ui-smoke`,
      `texture-editor-ui-smoke`, `audio-editor-ui-smoke`, and
      `audio-session-ui-smoke`).
- [x] Wave 4 Levels **Adjust Last Operation** (`F9` / `Shift+F9`): floating
      bottom-leading viewport card (`LevelLastOperationCard`) supporting live
      atomic undo-and-replay for shapes, bevel, hollow/make room, move, rotate,
      scale, and shear, alongside compact 3-column **Transform**, split Quake
      III **Patch Shapes**, and upgraded **Health** delegate/filters/viewport
      highlights.
- [x] Round 2 refinements: High-Contrast WCAG AA checked chip/tile fix and RTL
      spinbox/menu-button border mirroring; shared `StudioCleanDoubleSpinBox`,
      non-blocking `StudioColorPopover`, and checkable/resettable `SidebarSection`;
      embedded Mesh Editor chrome integration (`Menu` button, zero duplicate
      menu/context bars, hierarchical **Scene** tree, automatic Outliner fold at
      1440p, clean number formatting); Model Assembly foldable `StudioSidebar`
      and grouped toolbar; Prop Designer clean numbers and RGB rotation stripes;
      Texture Editor non-blocking colour popovers and active-layer footer chip;
      Audio Editor two-bar consolidation; Audio Session two-bar consolidation and
      live inline **Mixer** sidebar tab; Materials `PageHeader`
      `SegmentedControl`, foldable **Library** sidebar, side-by-side preview
      toggle, and non-blocking colour popovers; Build stage summary card and
      collapsed **Console & Raw Details** drawer; Workspace/Activity/Inspector
      collapsed detail drawers and Releases list word-wrapping; Code status bar
      integration; Settings resizable splitter, **Texture Recovery** preferences,
      and `SidebarSection` for planned AI connectors; Models Browser responsive
      width folding; and **Focus Workspace** hiding the active `PageHeader`.
- [ ] Remaining future work: extending inline Automation lanes directly onto
      `AudioSessionTimeline` and expanding `F9` **Adjust Last Operation** to
      additional Modeller operations.

## 8. Verified Post-Remediation Scorecard (Waves 1–3)

Verified from isolated-settings offscreen captures (`--ui-snapshot`) and
`studio-layout-budget-ui-smoke` after implementing `src/app/studio_widgets.*`,
`ModelViewport` 3D orientation gizmo, `StudioSplitter` 1 px hairlines, shell
**Focus Workspace** (`Ctrl+Alt+Space`), status-bar **Assistant** dock toggle,
and per-surface chrome consolidation:

| Surface | Before (1440 × 900 / 1280 × 720) | After (1440 × 900 / 1280 × 720) | Overflow chevrons at 1440 × 900 | Key improvements |
| --- | --- | --- | --- | --- |
| **Levels** | `22.0%` / `14.1%` (`352 px` top chrome, 8 strips) | **~50%+** / **~42.7%+** (3 strips above map; expands further with `Ctrl+Alt+Space`) | **0** (down from 2; topbar 0 at 720p) | Merged header + Map Context popover; non-closing **Show** popover; idle-hidden floating `levelMaterialTools`; responsive single-sidebar folding; RGB axis stripes; unified viewport footer; 3D orientation gizmo |
| **Code** | `27.5%` / `33.8%` (`332 px` locked bottom panel) | **~62%+** / **~56%+** (42 lines visible at 1440p) | **0** | Merged `pageToolBar` into `PageHeader`; foldable `Files`/`Outline` `StudioSidebar`; auto-expanding `CollapsibleDrawer` for **Output** |
| **Materials** | `21.2%` / `16.3%` (`531 px` above graph) | **~45%+** / **~38%+** (no empty properties panel or orphaned script bar) | **0** | Scoped legacy script bar to **Script Outline**; rebalanced splitters; auto-hid `MaterialPropertyPanel` when no node is selected |
| **Models** | `41.5%` (`"Model ready"` warning strip + overflow) | **~46%+** with interactive RGB **3D Orientation Gizmo** | **0** (down from 1) | Suppressed idle warning banner; tightened fps/animation controls; added interactive 3D orientation gizmo |
| **Textures** | `~28.2%` (`153 px` skeleton jump during load) | Live preview & grid stay full-height; foldable **Palette**-first `StudioSidebar` | **0** | Suppressed busy skeleton bars above live canvas; migrated inspector to foldable `StudioSidebar`; icon-only tool strip + live `ColorSwatchButton`s + foldable rail in Texture Editor |
| **Audio** | `31.0%` (full-width `Position` row + vertical split) | **~55%+** full-height waveform beside foldable **Format** `StudioSidebar` | **0** | Moved `Position` inside waveform pane; fixed time readout wrapping; moved Audio Editor & Session properties into foldable sidebars without outer double-scrollbars |
| **Packages** | `33.3%` (`Save As` clipped at 1440p; text dump default) | Full toolbar with `Save As` visible; foldable **Preview**-first `StudioSidebar` | **0** (down from 1) | Removed filler toolbar labels; fixed `MenuButtonPopup` dropdown styling; switched inspector to foldable `StudioSidebar` leading with **Preview** |
| **Build / Workspace / Settings** | Pinned Pipeline toolbar on Toolchain; clipped install buttons; scattered recovery settings | Tab-scoped Pipeline toolbar; `WrapFlowLayout` installs; consolidated **Startup and Recovery** | **0** | Removed duplicated Timeline tab on Workspace; consolidated Audio & Model recovery under **Appearance and Language > Startup and Recovery** |

## 9. Round 2 Holistic Scrutiny & Refinement Pass (2026-12-08)

A second deep scrutiny pass against the live `1440 × 900` and `1280 × 720`
snapshots, high-contrast themes, RTL layouts, and every embedded editor resolved
the remaining gaps from Round 1:

| Area | Finding in Round 2 Scrutiny | Refinement Applied |
| --- | --- | --- |
| **Theme & Accessibility** | Duplicate `filterChip` QSS block left checked chips/tiles with ~1.4:1 contrast in High-Contrast Dark and ~2.2:1 in High-Contrast Light; `axis` stripes and split-button dividers did not mirror in RTL. | Removed duplicate QSS block, enforced `selectionText` on checked `filterChip`/`angleChip`/`shapeTile` (verified by `studio-theme-smoke` >= 4.5:1), and added `[layoutDirection="1"]` RTL border rules. |
| **Shared Widget Kit** | Decimal spinboxes showed `0.000000` noise; colour picking across Texture Editor and Materials still blocked on modal `QColorDialog::getColor`; `SidebarSection` lacked checkable/reset headers; `CollapsibleDrawer` needed mnemonic `&` escaping. | Added `StudioCleanDoubleSpinBox`, non-blocking `StudioColorPopover` (SV plane, Hue/Alpha, hex, recent & palette swatches, OS fallback), `SidebarSection::setCheckable()` / `addResetButton()`, and `&` escaping in `CollapsibleDrawer`. |
| **Embedded Mesh Editor** | Double `QMenuBar` + duplicate context status row; `meshToolHeader` overflowed behind `>`; `0.000000` spinbox noise; raw triangle-table-only Outliner; both sidebars open at 1440p. | Hid duplicate menu bar and context row when shell-embedded (`Menu` button on header); moved Proportional options into a `StudioPopover`; compacted search/combos; added collapsible **Scene** hierarchy tree; upgraded spinboxes to `StudioCleanDoubleSpinBox`; folded Outliner automatically at 1440p when embedded. |
| **Model Assembly & Prop Designer** | Assembly had 19 overflowing toolbar buttons, a 5-row timeline grid, raw `QScrollArea` inspector, and 6-decimal spinboxes; Prop Designer stacked two part toolbars and lacked rotation axis stripes. | Consolidated Assembly toolbar into **Open**, **Save**, **Bake & Export**, and **Publish** menus; collapsed timeline to one playback bar; migrated inspector to foldable `StudioSidebar` (**Part** & **Options**); upgraded both editors to `StudioCleanDoubleSpinBox`; merged Prop Designer part bars and added RGB rotation stripes. |
| **Texture Editor, Audio Editor & Audio Session** | Texture Editor blocked on `QColorDialog` and hid active layer name on Paint tab; Audio Editor stacked 4 toolbars + double-boxed `QGroupBox` inside `SidebarSection`; Audio Session stacked 37 buttons across 3 toolbars with modal-only Track Mixer. | Wired `StudioColorPopover` to Primary, Secondary, and Replace colours + added active-layer footer chip; collapsed Audio Editor to 2 bars and removed nested `QGroupBox`; collapsed Audio Session to 2 bars and added live inline **Mixer** tab (`StudioNumberField` gain/pan/master, Mute/Solo pills, peak meter, reset buttons). |
| **Materials** | Double top tab bars (`Materials | Script Outline` over `materialEditorTabs`); stale "Advanced Studio" labels; non-foldable library; vertical-only preview split; modal colour picker. | Replaced outer tab bar with a `PageHeader` `SegmentedControl`; renamed to **Shader Script Outline**; wrapped library in foldable `StudioSidebar`; added **Dock preview beside editors** toggle; wired `StudioColorPopover` in `MaterialPropertyPanel`. |
| **Build, Workspace, Docks, Code, Settings, Models & Focus** | Build showed permanent amber dry-run strip, duplicate primary button, and raw monospace wall; Workspace expanded Details by default and clipped Releases list; Activity/Inspector docks stacked `LoadingPane` + open raw drawers; Code spent a dedicated bar above the editor for status readouts; Settings lacked Texture Recovery and used fixed layout; Focus kept `PageHeader` visible. | Suppressed idle/dry-run warning strips; added Build stage summary card over collapsed **Console & Raw Details** drawer; demoted **Run Pipeline** under primary **Build and Launch**; collapsed Workspace, Activity, and Inspector raw drawers; fixed Releases list word-wrap; hosted Code readouts in `QStatusBar`; added Settings hairline splitter, **Texture Recovery**, and `SidebarSection` for planned AI connectors; added responsive sidebar folding in Models Browser; hid active `PageHeader` in **Focus Workspace**. |
| **Workspace Modernisation Pass** | Orphaned 9th `Build` tile on row 3; `Workspace Details` beside `Recent Activity` left a 525 px void; clipped 3rd wrapped line in `Recent Projects`; unstyled yellow wall in `Problems`; 4-button header missing `.slopworkspace` controls; `Assistant Proposals` permanently occupying the foot in AI-free mode; misaligned checkbox and dead buttons in `Game Installations`; `m_releaseSummary` typed as `QLabel*` losing text on resize. | Added `WorkspaceHealthBanner` + `WorkspaceReadinessRing`, `WorkspaceProblemDelegate` fix cards, `WorkspaceRowDelegate` two-line rows, balanced `ReflowGrid` (`5 + 4` flush rows), active-content `NavigationTile` styling, **Workspace** `StudioPopover`, true two-column 3:2 masonry eliminating voids, **Recent Activity** header `Chart | Log` switcher, card-style collapsible drawers for Details and Assistant Proposals, vertically centred `WrapFlowLayout`, accurate action enablement, `ElidedLabel* m_releaseSummary`, and RTL-mirrored delegate alignment verified across Dark, Light, High-Contrast 150%, and 200% RTL captures. |
