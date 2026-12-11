# UI Layout Design Specification

This specification defines the target spatial architecture, chrome budgets, modern
widget grammar, and graphical communication patterns for SlopStudio's desktop
interface. It complements [UX design](UX_DESIGN.md) (behavioural feedback and
visible work), [Branding](BRANDING.md) (colours, typography and voice),
[Accessibility and localisation](ACCESSIBILITY_LOCALIZATION.md), and the editor
profile records ([Editor profiles](EDITOR_PROFILES.md) and
[Modeller profiles and layout](MODELLER_PROFILES.md)).

> [!NOTE]
> **Status: Design target (Rounds 1–2 remediation landed).** SlopStudio is
> pre-alpha. Core primitives specified here (`ModeRail`, `StudioSidebar`,
> `SidebarSection` with checkable/resettable headers, `StudioNumberField`,
> `StudioCleanDoubleSpinBox`, `StudioPopover`, `StudioColorPopover`,
> `SegmentedControl`, `CollapsibleDrawer`, `ViewportHud`, `PipelineChart`,
> 3D orientation gizmos, and floating **Adjust Last Operation** (`F9`) cards)
> are implemented across the studio; see the
> [holistic UI layout audit](plans/ui-layout-audit.md) for verified
> before/after measurements and remaining work.

## 1. Design Philosophy: Blender-Inspired Spatial Efficiency

Classic idTech toolchains scattered work across separate editors, floating tool
windows, and modal dialogs. Modern creative suites — most notably Blender's
non-overlapping area system, region overlays, popovers, and direct-manipulation
widgets — demonstrate that deep technical power does not require permanent
visual clutter.

SlopStudio adopts six layout principles tuned to Qt 6 Widgets and multi-surface
idTech production:

1. **The active work surface is the hero.** Every pixel spent on redundant
   headers, empty chrome strips, duplicate buttons, or permanently open
   secondary panels steals space from the map, mesh, texture, material graph,
   waveform, or code the user is authoring.
2. **Non-overlapping tiled areas with lightweight region overlays.** Avoid
   floating tool palettes and blocking modal dialogs during iterative
   editing. Keep the window as clean tiled areas where optional shelves and
   inspectors collapse to slim rails or float translucently over viewport
   edges.
3. **One slim header per context.** Global navigation belongs in the window
   topbar; surface-local controls belong in a single compact editor header.
   Never stack a global bar, a page banner, a document-path toolbar, a status
   banner, a viewport toolbar, a tool bar, and a tool-options bar above the
   same canvas.
4. **Progressive disclosure through popovers, collapsible sections, and on-demand
   drawers.** Keep full functionality one click or one keystroke away without
   rendering every checkbox, option field, and raw text dump simultaneously.
   Group display overlays, shading modes, and snapping rules behind compact
   header popovers rather than permanently expanded rows.
5. **Direct manipulation and live feedback over modal stops.** Prefer
   scrubbable inline values, canvas gizmos, non-blocking popovers, and a
   floating **Adjust Last Operation** (`F9`) card over `.exec()` dialogs.
   Reserve modal dialogs for file pickers, destructive confirmations, and
   one-shot import or release wizards.
6. **One shared studio grammar across every surface.** Levels, Models,
   Textures, Audio, Packages, Code, Materials, Build, Workspace, and embedded
   editors must speak the same spatial language — the same foldable sidebars,
   the same collapsible sections, the same numeric inputs, the same focus
   shortcuts, and the same status conventions — while still honouring each
   surface's domain needs and familiarity profiles.

## 2. Quantitative Workspace And Chrome Budgets

Layout quality must be measurable, not subjective. Every primary creative
surface is held to explicit spatial budgets tested offscreen at **1440 × 900**
(typical desktop/workstation) and **1280 × 720** (standard 13–14 inch laptop or
1080p at 150% display scaling), at 100% text scale in English, with graceful
degradation rules up to 200% text scale, +35% translation expansion, and
right-to-left layouts.

| Metric | Default state target (1440 × 900) | Default state target (1280 × 720) | Maximised / Focus target | Hard ceiling / failure threshold |
| --- | --- | --- | --- | --- |
| Primary canvas / editor area ratio | `>= 60%` of window area | `>= 52%` of window area | `>= 82%` (`Ctrl+Space`), `>= 90%` (Full Focus) | `< 45%` at 1440 × 900 or `< 38%` at 1280 × 720 |
| Vertical chrome above primary canvas (including window topbar) | `<= 96 px` (`2`–`3` slim rows) | `<= 96 px` (`<= 13.5%` of height) | `<= 60 px` (`Ctrl+Space`), `0`–`30 px` (Full Focus) | `> 132 px` or `> 3` stacked bars above any canvas |
| Bottom chrome below primary canvas (including status bar) | `<= 52 px` (`1`–`2` slim rows) | `<= 48 px` | `<= 28 px` | `> 60 px` unless user explicitly opened a bottom drawer |
| Default open sidebars on viewport surfaces | At most **one** open sidebar (`260`–`320 px`) | At most **one** open sidebar (`240`–`280 px`) | `0` open sidebars | Two full-width sidebars (`> 650 px` combined) open by default |
| Concurrent vertical icon columns across window width | `<= 2` (`ModeRail` + at most one sidebar tab rail or tool shelf) | `<= 2` | `<= 1` | `>= 3` simultaneous vertical icon columns |
| Primary toolbar overflow chevrons (`>`) at 1440 × 900 (100% EN) | `0` overflow chevrons | `<= 1` secondary overflow only | `0` | Any primary authoring or view action hidden behind `>` at 1440 × 900 |
| Visible duplicate controls on screen simultaneously | `0` | `0` | `0` | Same command or mode selector shown twice in adjacent bars |
| Blocking modal dialogs in iterative edit loops | `0` for transform, paint, mix, clip, UV, or property tweaks | `0` | `0` | Modal `.exec()` required for routine parameter or mixer edits |

### Responsive Degradation Order (Narrow Windows And 150–200% Text Scale)

When horizontal or vertical room runs short, every surface yields space in one
predictable order rather than clipping labels or pushing viewports below the
45% width floor:

1. **Collapse secondary tool-header text labels** to icon-only buttons with
   complete tooltips and accessible names.
2. **Fold non-active sidebars automatically** to their icon tab rail (matching
   the Mesh Editor's 45% viewport-width floor), announcing the fold in the
   status bar and to assistive technology.
3. **Collapse bottom drawers** (Code output, Asset Shelf, Timeline) to a slim
   toggle tab bar unless actively focused.
4. **Move trailing header commands into an overflow menu**, keeping the active
   mode, active tool, primary view toggle, and Undo/Redo visible last.
5. **Switch split-column property forms** (`40%` label : `60%` value) to
   stacked label-over-value rows only when the sidebar falls below `26 em`.

## 3. Window And Area Architecture

SlopStudio keeps a single unified shell frame so switching between authoring
surfaces never shifts the outer chrome or doubles menus and status bars.

```mermaid
flowchart TB
    Topbar["1. Window Topbar (32 px): Menus | Back/Fwd | Centred Command Search | Build & Launch"]
    subgraph Body["Main Work Area"]
        direction LR
        Rail["ModeRail (48-52 px, auto-expand overlay)"]
        subgraph Surface["Active Surface (Zero Redundant Page Banner)"]
            direction TB
            Header["2. Single Editor / Surface Header (30-34 px): Context Chip + Mode/View Popovers + Primary Actions"]
            subgraph Mid["Primary Tiled Workspace (>= 60% Area)"]
                direction LR
                Shelf["Optional Icon Tool Shelf (34 px, T toggle)"]
                Canvas["Primary Viewport / Graph / Timeline / Code Canvas (with HUD, 3D Gizmo, F9 Card)"]
                Side["Single Trailing StudioSidebar (280-320 px, N toggle; Outliner + Properties stackable)"]
            end
            Drawer["Optional Collapsible Bottom Drawer (Closed by Default: Asset Shelf / Output / Timeline)"]
        end
        Dock["Global Utility Dock (Closed by Default: Activity | Inspector | Assistant)"]
    end
    Status["3. Unified Status Bar (26 px): Active Tool & Key Hints | Work Ring + Panel Toggles | Health Chips"]

    Topbar --> Body
    Body --> Status
```

### 3.1 Window Topbar (`32 px`)

One slim row owns window-wide chrome:

- **Leading**: Compact `StudioMenuBar` (native menu bar on macOS) + Back/Forward
  navigation history buttons (`Alt+Left` / `Alt+Right`). Omit redundant
  icon-only **Open Project / Package / Map** buttons from the topbar once
  `Ctrl+P` (Go to File), **File** > **Open**, and **Command Search** cover
  opening without competing with page actions.
- **Centre**: `CommandSearchButton` (`Ctrl+Shift+P` / `F3`), eliding cleanly
  before any other topbar item overflows.
- **Trailing**: Compact global **Build** (`F7`) and **Launch** (`Ctrl+G`)
  actions — treated as the studio's single global run cluster so individual
  pages (especially **Build**) do not duplicate them verbatim directly below.

### 3.2 Leading `ModeRail` (`48`–`52 px`)

The existing auto-expanding `ModeRail` (`Automatic`, `Expanded`, `Compact`) is
a strong space-saving foundation and remains the single window-edge navigation
column:

- Rests at `48`–`52 px` icon-only and opens *over* the page on deliberate hover
  or keyboard focus, never reflowing the canvas.
- When an embedded editor is open (Mesh Editor, Texture Editor, Audio Session),
  the `ModeRail` stays stable as the outer anchor; no second full-height icon
  rail should sit directly beside it.

### 3.3 Single-Row Surface Header Discipline

Every surface replaces stacked `PageHeader` + `pageToolBar` + `viewportToolBar`
+ document-path bars with **one context-aware header row** (`30`–`34 px`), plus
at most **one conditional secondary strip** when an active tool or document
tab bar genuinely requires it:

- **Document identity moves into a clickable context pill** inside the header
  (showing file name, modified dot, WAD map selector when applicable, and game
  pack badge — clicking opens a compact popover with full path, reload, game
  pack switcher, and save/export actions instead of burning a permanent 59 px
  full-width path text box).
- **Mode and view controls use Blender-style grouped controls and popovers**:
  - Left: active mode/projection selector, Undo/Redo, primary tool or edit mode
    segmented pills.
  - Centre: transform orientation / snap / grid / pivot compact controls.
  - Right: **Display / Overlays** popover (`eye` + chevron), **Shading /
    Render** segmented pills + popover, **Layout / Views** popover, and at most
    one primary action button.
- **Active-tool options appear only for the active tool.** When **Select** or
  **Navigate** is active, paint/material-target/clipper strips do not exist on
  screen. Selecting **Paint**, **Clip**, **Draw Brush**, or **Brush** reveals a
  slim single-line tool-settings bar (or populates the **Tool** popover/sidebar
  top strip) with only that tool's parameters.
- **Transient status banners must never push the canvas when idle or mildly
  informational.** `LoadingPane` reserves its banner strictly for active
  blocking errors or in-progress work without a preview. Completed/ready states
  (such as `"Model ready"`) and routine advisory counts belong as compact
  clickable badges in the header or status bar — never as a 40–153 px strip
  shoving the viewport down. Skeleton placeholder rows appear *in place of*
  empty panes, never stacked above already-populated lists and previews.

### 3.4 Single-Sidebar Default And Collapsible Asset Shelf

Opening two 340+ px sidebars on opposite sides of a viewport is the single
largest cause of horizontal workspace starvation on 1280–1440 px screens.

- **Default trailing stack (Blender Layout model)**: Viewport surfaces start
  with **one** open trailing `StudioSidebar` (`280`–`320 px` at 100% scale),
  optionally vertically split when two persistent views are needed simultaneously
  (for example **Outliner** above **Inspector** on Levels and Mesh Editor, or
  **Layers** above **Tool/Colour** in Texture Editor).
- **Leading sidebar starts folded (or merged into an optional Asset Shelf)**:
  On surfaces that offer a leading browser sidebar (`StudioSidebar`), keep its
  tab rail on the **outer** edge (or fold it closed by default on `<= 1440 px`
  screens) so clicking a tab opens it on demand and clicking again folds it
  back to a compact rail — OR move browsable libraries (Textures, Entities,
  Models, Sounds, Prefabs, Materials) into a collapsible **Asset Shelf** drawer
  along the bottom edge (toggleable with a single key, like Blender 4.0's Asset
  Shelf), leaving 100% of the leading width to the canvas and slim icon tool
  shelf.
- **Profile overrides respected**: Profiles whose upstream mental model uses
  two open docks (for example Hammer or Radiant on ultrawide monitors `>= 1920 px`)
  may keep both open when viewport width stays `>= 55%`; below that threshold,
  the non-active sidebar auto-folds automatically.
- **No double vertical rails on the same side**: Never place a leading
  `StudioSidebar` tab rail on the *inner* edge next to an icon tool shelf
  (which creates three to four vertical icon strips across one window). Either
  dock the tool shelf cleanly inside the viewport's leading edge with the
  leading sidebar folded, or place the sidebar tab rail cleanly along one
  consistent edge per side.

### 3.5 Embedded Editor Chrome Merging (`StudioEditorPage`)

Authoring editors embedded inside **Models**, **Textures**, and **Audio** tabs
must feel native to the studio shell rather than framed desktop windows taped
inside scroll areas:

- **One menu bar, never two.** An embedded editor must never mount a second
  `QMenuBar` beneath the shell's `StudioMenuBar`. Editor-specific menus
  (`Mesh`, `Vertex`, `Edge`, `Face`, `UV`, `Track`, `Canvas`) either merge
  contextually into the shell's topbar while that tab is active, or live as a
  compact **Editor Menu** cluster inside the editor's single header row when
  running standalone.
- **One status bar, never two.** Embedded editors publish their selection
  stats, cursor coordinates, memory/budget readout, and active-tool key hints
  directly into the shell's unified `QStatusBar` (via a shared `StatusContext`
  slot) rather than stacking a second status bar directly above the shell's
  status bar.
- **No double-nested `QScrollArea`s.** `StudioEditorPage` hosts the editor at
  the viewport's natural size with internal scrollable sidebars/panels only —
  never scrolling the entire canvas, toolbars, and timeline as a giant web
  page.
- **No stray dialog buttons.** Embedded tabs omit `QDialogButtonBox::Close`
  because the tab's close button and `Ctrl+W` already own closing.

### 3.6 Focus Modes And Area Maximisation (Universal)

Borrowed directly from Blender's `Ctrl+Space` and `Ctrl+Alt+Space`:

- **Maximise Active Pane (`Ctrl+Space`, profile-remappable)**: Temporarily
  expands the focused viewport, graph, timeline, or code pane to fill the
  entire surface area, keeping the surface header and status bar visible.
  Pressing again restores exact prior splitter proportions and sidebars.
- **Full Focus / Clean Canvas (`Ctrl+Alt+Space`)**: Additionally hides the
  surface header, sidebars, tool shelf, and bottom drawer, leaving only the
  canvas, minimal HUD readouts, and the status bar (with a subtle **Restore**
  pill or `Esc` / shortcut exit).
- **Quick Region Toggles**: Consistent single-key or Chord toggles across all
  canvas editors for **Tool Shelf** (`T` when viewport focused, or profile
  equivalent), **Sidebar / Inspector** (`N`), **Bottom Drawer / Asset Shelf**,
  and **Adjust Last Operation** (`F9`).

### 3.7 Unified Dynamic Status Bar (`26 px`)

Following Blender's status bar, the bottom bar serves three high-signal roles
without growing taller:

1. **Leading — Dynamic Key & Gesture Hints + Transient Result**: While hovering
   a viewport or running a modal tool/drag, displays concise keycap-styled live
   hints for the active gesture (for example `LMB Move · Shift Fine · Ctrl Snap
   · X/Y/Z Axis · Esc Cancel`). Briefly swaps to action confirmation text for
   3–5 seconds after a command completes, then returns to live hints.
2. **Centre-Trailing — Active Document Micro-Stats**: Compact contextual counts
   for the active surface (for example `Sel: 1 brush (6 faces)` on Levels,
   `24 verts · 12 tris` on Mesh Editor, `Ln 14, Col 8 · UTF-8 · QuakeC` on
   Code, `0:01.24 / 0:04.50 · 48 kHz` on Audio).
3. **Trailing — Work Ring, Panel Toggles & Health Chips**: Turning/filling
   `BusyIndicator` + toggles for **Activity**, **Inspector**, and **Assistant**
   (all three global docks represented consistently) + quiet flat health chips
   (Project, Package, Game, Compilers, AI) that fold cleanly to icons when
   width tightens.

## 4. Modern Widget Catalogue

Standard desktop form widgets (`QDoubleSpinBox` with six decimal places,
isolated `QCheckBox` walls, hex `QLineEdit` + modal colour buttons, raw
`QComboBox` tab switchers, text-wall `DetailDrawer`s) create visual noise and
slow down iterative creation. SlopStudio should standardise ten modern Qt 6
widget primitives in `src/app/` — all driven by `StudioThemeTokens` and tested
against dark, light, high-contrast, 200% text scale, and RTL layouts.

| Widget Primitive | Blender Inspiration | Behaviour & Visual Design | Replaces | Accessibility Contract |
| --- | --- | --- | --- | --- |
| **`StudioNumberField`** | Number button / Drag slider | Flat rounded pill (`@input` bg) with muted label on leading side and formatted value + unit on trailing side (`64 u`, `90°`, `75%`). Horizontal drag scrubs smoothly (`Shift` = 0.1× precision, `Ctrl` = snap step). Single click enters inline text edit with basic math evaluation (`128/2`, `+16`). Bounded ranges render a subtle `@accentSubtle` / `@selection` fill bar behind the value. Subtle `<` `>` nudge chevrons appear on hover. | `QDoubleSpinBox` showing `0.000000`, `QSpinBox` + separate `QSlider` pairs | `QAccessible::SpinBox` role; `Up`/`Down`/`PageUp`/`PageDown` stepping; direct keyboard numeric typing; LTR numeric isolate in RTL; high-contrast border and focus ring. |
| **`VectorFieldGroup`** | Joined `X`/`Y`/`Z` property stack | Stacks 2–4 `StudioNumberField`s (e.g., Location `X/Y/Z`, Rotation, Scale, UV `U/V`) with `0 px` gap, shared outer radius, `1 px` internal hairline, and a 3 px axis colour stripe paired with explicit `X`/`Y`/`Z` letters (Red/Green/Blue adapted by `ColorVision`). Supports drag-across-rows to edit all axes simultaneously (Blender's vertical multi-drag). | 3–6 loose stacked `QDoubleSpinBox` rows with redundant margins | Each axis is an individual focusable `StudioNumberField` with explicit accessible name (`"Centre X"`). Axis letters always visible alongside colour bars. |
| **`StudioPopover`** | Header Popovers (Overlays, Shading, Snapping) | Non-blocking frameless panel anchored to a header `QToolButton`, styled via `prepareFloatingPanel()`, holding compact grouped toggles, `StudioNumberField`s, or grids. Dismisses on `Esc` or outside click; stays open while clicking multiple checkboxes inside (unlike `QMenu`, which closes after every single toggle). | Massive `QMenu`s that close on every checkbox click; permanently visible 15-checkbox strips | Traps focus cleanly inside while open (`Tab`/`Shift+Tab`), `Esc` restores focus to anchor button, announced as popup panel. |
| **`SegmentedControl`** | Joined Enum / Mode Pills | Zero-gap horizontal strip of exclusive checkable `QToolButton`s with shared outer border radius (`segment="true"` already started in `studio_theme.cpp` — promote to a first-class widget class supporting icon-only, icon+text, and compact modes). | Wide `QComboBox` dropdowns for 2–4 frequent options (2D/3D, Wire/Solid/Material, Vertex/Edge/Face, All/Entities/Brushes/Patches) | Radio-group keyboard navigation (`Left`/`Right` arrows, single Tab stop or explicit focus), checked state exposed via `QAccessible::RadioButton`. |
| **`StudioToolShelf`** | 3D Viewport `T` Tool Shelf | Compact `34`–`38 px` single-column vertical strip of `20 px` icon buttons, optionally floating with subtle translucent backdrop inside the viewport's leading edge, toggleable via `T`. Supports press-and-hold or corner dot for grouped sub-tools (e.g., Box / Circle / Lasso select; Box / Cylinder / Arch primitive). | Wide `ToolButtonTextOnly` vertical toolbars (Texture Editor) and overflowing horizontal tool rows (Levels) | Single Tab stop with `Up`/`Down` arrow navigation (`makeToolBarKeyboardReachable`), full tooltips with active profile shortcut, icon scaling with text scale. |
| **`SidebarSection` (Enhanced)** | Collapsible Panel + Header Checkbox | Extend existing `SidebarSection` so headers can host an inline enable/disable checkbox (e.g., `[✓] Fog`, `[✓] Proportional`, `[✓] Onion Skin`), a compact status badge, and reset-to-default icon. Disabled sections auto-collapse to one slim row. | Static `QGroupBox` frames and flat walls of disabled grey controls | Header toggle and disclosure chevron are separate focusable controls with clear expanded/checked states. |
| **`ColorSwatchField`** | Colour button + HSV/Palette Popover | Full-width clickable colour bar (split opaque/alpha preview over checker grid) displaying RGB/hex or palette index on hover. Clicking opens a non-blocking `StudioPopover` containing an HSV colour wheel/box, `StudioNumberField` RGB/HSV sliders, active game's indexed `PLAYPAL` swatch grid, recent colours, and an eyedropper button. | Hex `QLineEdit` + separate `Choose Color…` modal `QColorDialog` button | Keyboard `Enter`/`Space` opens popover; colour value spoken in text (hex + palette index name); no colour-only meaning. |
| **`AdjustLastOperationCard`** | `F9` Redo Panel | Generalise Mesh Editor's floating `meshLastOperation` card into a shared viewport primitive used by **Levels** (add brush/shape, clip, hollow, array, bevel, sweep, rotate), **Mesh Editor** (all mesh/UV/selection operators), **Texture Editor** (filter/adjust/gradient/resize), and **Audio** (fade/gain/resample/effects). Starts collapsed as a slim pill (`> Add Cylinder`) in the bottom-leading corner of the viewport; expands on click or `F9` to live-adjust parameters with single-step undo replacement. | Blocking modal parameter dialogs that force undo + re-open to tweak a number | `F9` focuses first field; `Esc` collapses card and returns focus to viewport; scrolls cleanly inside viewport bounds at 200% scale. |
| **`AssetShelfDrawer`** | Blender 4.0 Asset Shelf | Collapsible horizontal drawer docked at the bottom of viewport surfaces, showing filterable icon tiles (Textures, Entities, Prefabs, Models, Sounds, Materials) with category pills and tile-size scrubber. Drag directly onto 2D/3D canvas; hides to a `24 px` toggle bar when not needed. | Permanently open `366 px` left browser sidebars eating canvas width | Native `QListView` keyboard navigation, `Enter` to place/apply, accessible tile counts and tooltips. |
| **`SplitPropertyLayout`** | Blender Split-Column Properties | Custom layout helper for sidebar forms: `40%` right-aligned muted label beside `60%` expanding control (compact, scannable, aligned vertical gutter), automatically switching to stacked label-over-control when sidebar width `< 26 em` or text scale `>= 150%`. | `QFormLayout::WrapAllRows` everywhere (which doubles vertical scrolling height even at 100% scale) | Preserves buddy label linkage and reading-order mirroring in RTL. |

### Visual Refinement Of Existing Tokens (`studio_theme.cpp`)

SlopStudio's neutral charcoal + Slop Orange (`#E8841A`) palette and WCAG AA
contrast discipline are strong. Five subtle token refinements align the visual
feel with modern Blender-grade calm density:

- **Tighter hierarchy between chrome and canvas**: Keep canvas/viewport
  backgrounds deep dark (`#181A1E`–`#1E1E1E`), editor headers quiet charcoal
  (`#282828`), sidebars recessed (`#2B2B2B`), cards/sections gently stepped
  (`#323232`), and numeric input pills recessed (`#222222` with hover highlight
  rather than heavy high-contrast borders around every single box).
- **Border restraint**: Replace heavy 1 px borders around every nested list,
  card, and toolbar with tonal surface stepping (`@appBackground` -> `@surface`
  -> `@panel`) and subtle `1 px` dividers (`@borderSubtle`) only between major
  areas. Keep full `2 px` outlines in both high-visibility themes.
- **Hairline splitters (`1 px` visual, `6 px` hit target)**: Paint splitters as
  a crisp `1 px` `@borderSubtle` rule while preserving a `6 px` grab handle and
  `@accent` hover line — eliminating chunky dark gaps between panes.
- **Precision formatting**: Display human-clean numbers (`0`, `32`, `1.5`,
  `90°`, `10 fps`) instead of raw `0.000000` or `10.000000 fps` trailing-zero
  noise, expanding precision only while actively editing or when fractional
  digits are non-zero.
- **Compact `Standard` density**: Reduce page-toolbar vertical bloat (currently
  up to `59 px` on several pages) to `30`–`34 px` at `Standard` density so two
  headers fit in `~66 px` instead of `~142 px`.

## 5. Purposeful Graphical Elements

Graphical elements should replace dense monospace walls and dry tables wherever
a visual cue lets the user read state or manipulate data faster — always paired
with text, pattern, or shape cues so nothing depends on colour alone.

| Surface | Graphical Element | What It Communicates & Enables | Replaces |
| --- | --- | --- | --- |
| **All 3D Viewports** (Levels 3D, Mesh Editor, Models, Prop Designer, Assembly) | **Interactive 3D Orientation Gizmo** + camera projection/ortho toggle buttons | Shows world `X/Y/Z` axes in real time; click any axis bubble to snap orthographic view, drag to orbit. Extract Mesh Editor's `ModelNavigationGizmo` into `ModelViewport` so every 3D viewport gets it automatically. | Memorising view hotkeys or hunting in menus on Levels/Models |
| **All Viewports & Canvases** | **Translucent On-Canvas HUD Chips & Live Gesture Readouts** | View identity, grid/snap state, active modal delta (`ΔX +64, ΔY 0`), brush dimensions, and angle arcs painted directly beside the pointer/selection on canvas. | Separate bottom readout strips and permanently visible status lines |
| **Levels Entity Inspector** | **Inline 8-Direction Angle Compass + Colour Swatch + Link Pill** | Compact graphical dial right on the `angle`/`angles` row (click N/NE/E/SE/S/SW/W/NW or drag arrow) + clickable target-link jump badges (`-> door_01`). | Hidden footer chips + raw numeric typing for cardinal angles |
| **Levels Surfaces & UV** | **Visual Texture Alignment Preview Tile** | Interactive thumbnail showing U/V shift, scale, and rotation grid overlay directly on the face texture, with drag-to-offset and quick Fit / Reset buttons. | Blind numeric trial-and-error in `Offset U/V` spinboxes |
| **Levels & Modeller Health** | **Engine Limit & Budget Sparkbars** | Horizontal threshold gauges for format limits (Quake MDL `2048` verts, MD3 `1000` tris/surface, Doom segs/sidedefs, lightmap/entity caps) with tick marks and numeric fraction. | Text-only budget strings buried in status strips |
| **Audio Browser & DAW** | **Inline Track Peak/RMS Meters, Mini-Waveforms & Pan Arcs** | Per-track compact horizontal/vertical level meters with clip indicators, dB readout, pan knob/slider, and mute/solo/arm pills directly in the track header beside the timeline. | Modal `AudioMeterDialog` and modal `Track Mixer` dialogs |
| **Packages & Textures** | **Visual First-Class Asset Preview Card + Interactive Composition Bar** | Show decoded texture/waveform/3D thumbnail *first* in the inspector above a clean key/value PropertyGrid, with clickable `CompositionChart` slices that filter the entry list — relegating raw `DetailDrawer` text to an expandable **Raw Metadata** section. | `DetailDrawer` monospace text dumps occupying the entire right panel by default |
| **Build Pipeline** | **Interactive Stage Cards Over `PipelineChart`** | Clicking any node in `PipelineChart` (Source -> BSP -> VIS -> LIGHT -> Artifact) highlights its structured summary card (exit code, duration, warnings/errors count, outputs, clickable problem rows), with raw stdout/stderr behind an expandable **Log** toggle. | Giant raw monospace `Build Details` text wall |
| **Materials Node Graph** | **Colour-Coded Socket Shapes, Live Node Thumbnails & Mini-Map** | Distinct socket shapes + colours for Image, Wave, Blend, Expression, and Stage connections; optional live micro-preview on stage nodes; collapsible corner mini-map for complex Doom 3 `.mtr` graphs. | Plain homogeneous nodes without visual dataflow cues |
| **Workspace Dashboard** | **Visual Readiness Ring Banner + Active-Content Jump Tiles + Inline Fix Cards** | `WorkspaceHealthBanner` pairs a circular readiness ring (`WorkspaceReadinessRing`), semantic state badge, and single quick-fix action (or quick-start strip when empty); balanced 2-row `NavigationTile`s indicate active surfaces; `WorkspaceProblemDelegate` and `WorkspaceRowDelegate` replace text-only rows. | Static warning strips, orphaned jump rows, duplicate timelines, and clipped wrapped list text |

## 6. Target Surface Blueprints

Each of SlopStudio's ten modes and six embedded editors applies the same
grammar while respecting its unique workflow:

### 6.1 Workspace (Landing Module & Active Hub)

- **Empty / Closed State (`workspaceEmptyState`)**: When no workspace is open,
  the landing page renders a calm, centred welcome chooser with zero dashboard
  clutter: **Workspaces** title, **+ New Workspace** (primary), **Open…**
  (portable `.slopworkspace` file or external folder), **Game Installations**
  (shortcut to **Settings → Game Installations**), a clean **Your Workspaces**
  list for one-click opening, and a collapsed **Recent External Folders** drawer
  (hidden when empty).
- **Active Workspace Header (`34 px`)**: Concise target game, source port,
  selected mods, and auto-save metadata on the left | four crisp controls on the
  right: clickable **Workspace Switcher** pill (`StudioPopover` with 1-click
  **Switch Workspace**, **Settings…**, **Incorporate…**, **Game Installations…**,
  and **Close Workspace**), live **Save Point** button (showing uncommitted
  count), **Package…**, and **⋯** overflow menu.
- **Readiness Banner (`WorkspaceHealthBanner`)**: Single slim banner beneath the
  header pairing a circular readiness ring (`WorkspaceReadinessRing`), state
  badge, and one matching contextual quick action (**Review Credits**, **Index
  Assets**, **Create Save Point**, **Initialize Manifest**, or **Detect
  Installs**).
- **Single Focused Body**: One calm, generous **Workspace Hub** card (no
  redundant 9-tile grid competing with the left rail, no stacked right-column
  cards, and no duplicate Activity card) with four top-level tabs:
  1. **Content**: clickable `CompositionChart` category bar + drag-and-drop file
     list + split **Incorporate…** button + contextual **Review Credit**.
  2. **Save Points**: live **Uncommitted working changes** row + Enter-to-commit
     inline bar + diff/restore.
  3. **Credits**: summary strip + filter pills + progressive-disclosure inline
     attribution editor (hidden until rows are selected) + `CREDITS.txt`
     preview.
  4. **More**: progressive-disclosure switcher hosting **Overview** (linked
     installation, auto-assigned game pack, source port, active mods, and
     collapsed **Workspace Details** / **Assistant Proposals** drawers),
     **Problems**, **Search**, **Releases**, and **Links & Git**.
- **Global Status Bar Integration**: Clicking the Workspace chip on the bottom
  status bar opens a non-blocking `StudioPopover` anchored cleanly upward inside
  the studio window from any surface for quick save points, asset incorporation,
  credit review, **Close Workspace**, and 1-click workspace switching, while the
  adjacent Package chip reports workspace file count instead of repeating the
  workspace name.

### 6.2 Levels (Primary 2D/3D Level Editor)

- **Top Chrome (`2` rows total, `~66 px` including Window Topbar)**:
  - **Row 1**: Window Topbar (`32 px`).
  - **Row 2**: Single **Levels Header (`34 px`)**:
    - Leading: Clickable **Map Context Pill** (`sample_q3.map*` · `Quake III`
      popover holding path, WAD map selector, Game Pack switcher, Reload,
      Dependencies, Save, New/Open Map) + `Undo` / `Redo`.
    - Centre: **Grid** compact dropdown (`64 u`) + **Snap** toggle + **Active
      Tool Settings** inline popover (shows **Material Picker** only when
      Paint/Sample/Draw Brush is active, **Clip** options when Clip is active,
      etc.).
    - Trailing: **2D / 3D / Quad Layout** segmented pills + **Layout** popover
      (with Saved Views & View Links inside) + **Overlays (`Show`)**
      `StudioPopover` (multi-toggle without auto-closing) + **Controls**
      profile pill + **Quick Compile / Package** split action.
- **Main Area (`>= 65%` canvas at 1440 × 900, `>= 58%` at 1280 × 720)**:
  - **Leading**: Compact `34 px` vertical icon **`StudioToolShelf`** (`T`
    toggle) inside the viewport's leading edge (Select, Translate, Rotate,
    Scale, Transform, Draw Brush, Clip, Components, Paint/Sample, Build, UV,
    Draw Sector) — replacing the overflowing horizontal `levelAuthoringBar`.
  - **Centre**: 1-pane, 2-pane, or 4-pane synchronized 2D/3D viewports with
    universal **3D Orientation Gizmo**, `ViewportHud`, and bottom-leading
    collapsible **`AdjustLastOperationCard` (`F9`)**.
  - **Trailing**: Single open **`StudioSidebar`** (`300 px`, `N` toggle)
    defaulting to stacked **Outliner** (top, collapsible) + **Inspector**
    (bottom, with compact `VectorFieldGroup` Transform taking 2–3 tight rows so
    Entity Properties remain immediately visible above the fold), plus grouped
    tabs (`Inspector`, `Surfaces`, `Tools`, `Map`, `View`, `Health`, `History`).
  - **Bottom Drawer (collapsed by default)**: **`AssetShelfDrawer`** switching
    between `Textures`, `Entities`, `Shapes`, `Models`, `Sounds`, and `Prefabs`
    for instant drag-and-drop without stealing `366 px` of permanent horizontal
    width. (Profiles such as Radiant or Hammer can still dock any browser tab
    to the leading `StudioSidebar` on wide monitors.)
- **Bottom Chrome**: Unified Status Bar showing live hover coordinates,
  selection dimensions (`128 × 64 × 32`), and active-tool key hints — removing
  both `m_levelMapHover` and `m_levelMaterialPaintStatus` as extra stacked
  bars.

### 6.3 Models Browser & Embedded Modellers (Mesh Editor, Prop Designer, Assembly)

- **Models Browser**:
  - Merge `PageHeader` and `viewportToolBar` into one `34 px` Models header
    (Model count pill, Shading segmented pills, Animation & Play/fps scrub
    field, Overlays popover, **Mesh Editor** primary button, **More** menu for
    Prop Designer / Assemble / Export OBJ / Package).
  - Suppress `LoadingPane` for `"Model ready"` idle/completed state (move
    missing-skin advisories into a clickable badge on the viewport HUD or
    **Skins** sidebar tab).
  - Fold leading model list automatically on narrow screens or keep a single
    compact `240 px` list + `280 px` trailing `StudioSidebar`, plus the 3D
    Orientation Gizmo on the preview viewport.
- **Mesh Editor (`StudioEditorPage`)**:
  - **Merge `meshMenuBar` into the shell's topbar** when the Mesh Editor tab is
    active (eliminating the double menu bar), and **move `statusRow` metrics
    into the shell's Status Bar** (eliminating the double status bar).
  - Replace the raw `Face 0: 0 1 2` triangle index table in the Outliner with a
    **hierarchical Scene Outliner** (Model -> Surfaces -> Joints/Rig -> Tags ->
    Collision -> Animation Clips), relegating raw vertex/face tables to an
    optional **Data** sub-view.
  - Convert `Item` / `Surface` / `Animation` / `Skeleton` / `Collision` numeric
    fields from `6`-decimal `QDoubleSpinBox`es to `StudioNumberField` +
    `VectorFieldGroup` in `SplitPropertyLayout`.
  - Keep the leading sidebar folded by default at `<= 1440 px` (or stack
    Outliner above Properties on the trailing edge like Blender's Layout
    workspace) so `ModeRail` + `meshToolShelf` + `3D/UV` canvas achieves
    `>= 65%` viewport area.
  - Promote **UV** editing to a synchronized split option beside 3D (like
    Blender's UV Editing workspace) as well as tabbed toggle.
- **Prop Designer & Model Assembly**:
  - Migrate both from ad-hoc text-only toolbars and flat scroll forms onto
    `StudioSidebar` + `StudioNumberField` + `VectorFieldGroup` + shared 3D
    Orientation Gizmo + unified header, sharing the exact same visual language
    as Mesh Editor.

### 6.4 Textures Browser & Embedded Texture Editor

- **Textures Browser**:
  - Fix `LoadingPane` so thumbnail decoding uses a subtle corner `BusyIndicator`
    or slim single-line progress bar — **never** stacking 3 placeholder skeleton
    rows (`153 px`) above an already-populated grid and preview.
  - Combine the filter/palette/mip/view controls cleanly into a single slim
    header/browser bar, and adopt `StudioSidebar` for the trailing inspector
    (leading with visual **Palette** swatches + compact **Properties** grid,
    with raw `DetailDrawer` text collapsible).
- **Texture Editor (`StudioEditorPage`)**:
  - Replace the wide `ToolButtonTextOnly` vertical `m_toolStrip` with a `34 px`
    icon-only `StudioToolShelf` (eliminating the duplicate `Tool` `QComboBox`
    in the Paint tab).
  - Replace the `QComboBox`-driven hidden `QTabWidget` with a real
    `StudioSidebar` (tabs: `Tool`, `Layers & Frames`, `Palette & Colour`,
    `Transform & Adjust`, `Export & Package`) — allowing **Layers** and **Colour
    Swatches** to remain visible simultaneously (stacked or pinned) while
    painting.
  - Replace all 5 stacked status `QLabel`s with unified shell Status Bar
    telemetry (canvas size, zoom %, pixel coordinates & RGBA/index under
    cursor, save/recovery state).
  - Replace `QSpinBox` brush/adjustment controls and hex `QLineEdit` colour
    fields with `StudioNumberField` scrubbers and `ColorSwatchField` popovers.

### 6.5 Audio Browser, Single-Clip Editor & Multitrack Audio Session (DAW)

- **Audio Browser**:
  - Move the full-width `Position` seek bar *inside* the right-hand waveform
    column (directly under the waveform transport, not spanning across the
    left Sounds list).
  - Adopt `StudioSidebar` for the Sounds browser and Format/Metadata inspector.
- **Single-Clip Audio Editor (`StudioEditorPage`)**:
  - Remove the double-nested `QScrollArea` and the stray `QDialogButtonBox::Close`.
  - Collapse the **4 stacked `QToolBar`s** into **1 slim Editor Header**
    (File/Undo + Edit/Effects popover + Zoom/Fit) + **1 docked Transport &
    Selection Bar** directly beneath the full-bleed `AudioWaveformView`
    (Play/Stop/Loop/Volume scrubber + inline Start/End `StudioNumberField`s).
  - Move **Package Handoff**, **Markers**, **Analysis**, and **Recovery** into
    a collapsible trailing `StudioSidebar` (`N` toggle), freeing `>= 65%` of
    the tab for the waveform canvas.
- **Multitrack Audio Session (`StudioEditorPage`)**:
  - Remove the double-nested `QScrollArea` and the 8-row central `QFormLayout`
    under the timeline.
  - Adopt a modern DAW 3-zone tiled layout:
    - **Top Transport & Timing Header (`36 px`)**: File/Undo + Play/Stop/Record/Loop
      + Musical/Frame Clock (`bar.beat.tick` scrubber) + Tempo/Meter pill +
      Snap & Ruler toggles + Export/Stems menu.
    - **Centre**: Synchronised **Track Headers** (with inline **Mute / Solo /
      Arm**, **Gain & Pan `StudioNumberField`s**, and compact **Live Peak/RMS
      Meter**) aligned row-for-row with the zoomable **`AudioSessionTimeline`**
      (supporting inline expandable **Automation Lanes**).
    - **Trailing `StudioSidebar` (`N` toggle)**: Non-blocking **Track & Clip
      Inspector**, **Effects Rack**, **Routing / Sends**, **Media Pool**, and
      **Master Meters** — eliminating at least half of Audio's **32 sub-dialogs**
      from routine mixing and arranging.

### 6.6 Packages

- Trim the 7-button `PageHeader` + 19-control overflowing `pageToolBar` into:
  - **Header (`34 px`)**: Package identity pill + primary **Save As** / **Open
    Package** actions + **Tools** menu (`Validate`, `Compare`, `Audit Models`,
    `Export Selected`, `New Package`).
  - **Action Strip (`32 px`, zero overflow at 1440 px)**: Query Filter |
    `Extract` split-button | Staging actions (`Add`, `Replace`, `Rename`,
    `Delete`, `Review Changes`) + Undo/Redo | Compression pill.
- Adopt `StudioSidebar` for the trailing inspector, defaulting to **Visual
  Preview + Compact PropertyGrid** (with **Staging**, **Overview**
  `CompositionChart`, and collapsible **Raw Details** tabs) rather than
  leading with a raw monospace `DetailDrawer` dump.

### 6.7 Code

- Merge the sparse `PageHeader` (`Index Code` only) and `pageToolBar` into one
  unified **Code Header** (`34 px`: New, Save, Build, Find in Project, Split
  Editor, Index Code) — saving `44 px` vertically immediately.
- Make the left **Files / Outline** panel a foldable `StudioSidebar` (`N`/Ctrl+B
  toggle) and make the bottom **Problems / Search / Index / Quick Info /
  Language Server** panel **collapsible to a 26 px tab bar** (closed by default
  when diagnostics = 0, auto-opening only on errors or explicit search),
  raising editor canvas area from `27.5%` to `>= 65%`.
- Move file encoding, line endings, caret `Ln/Col`, language, and zoom readout
  into the unified bottom Status Bar (keeping only per-pane **Breadcrumb**
  above each split editor pane).

### 6.8 Materials / Shaders

- Remove the orphaned legacy `Shader script path` + `Inspect` toolbar and stale
  `"Advanced Studio"` `LoadingPane` banner above `MaterialWorkbench`.
- Flatten the double-nested top tab bars (`Materials | Script Outline` over
  `Nodes | Text | Images | Problems | Details | Maps`) into **one** tab row
  with **Script Outline** as a view/sidebar mode.
- Convert the left Material Library and right Node Property Panel into foldable
  `StudioSidebar`s (auto-hiding the empty `"Select a node to edit its
  properties."` panel when no node is selected), and allow the 3D Material
  Preview to dock beside the node graph (or float/collapse) so the **Node
  Graph** gets `>= 50%` of the workspace even at `1280 × 720`.

### 6.9 Build

- Remove duplicate **Run Pipeline** / **Launch Game** buttons where the global
  topbar already provides them (or make the Build page header own **Build &
  Launch** + **Cancel** while the global topbar shows compact status/run
  icons).
- Scope the **Pipeline / Input** toolbar strictly inside the **Pipeline** tab
  so it does not sit orphaned over **Toolchain** and **Launch and Test**.
- Upgrade `Build Details` from a raw monospace text wall to structured
  per-stage summary cards (duration, status badge, clickable Problems list,
  output artifacts) with raw stdout/stderr inside an expandable **Console
  Log** drawer.

### 6.10 Settings

- Replace the non-resizable `QHBoxLayout` with a clean responsive split, provide
  a dedicated **Game Installations** category (read-only installation profiles,
  auto-assigned built-in game packs stored in SlopStudio, per-installation
  source port / launch profile / launch arguments / compiler / palette settings,
  and non-destructive discovery of installed mods), unify recovery settings
  under **Startup and Recovery**, and use shared `SidebarSection` primitives.

## 7. Accessibility, Localisation, And Profile Preservation

Every refinement in this specification is bound by SlopStudio's non-negotiable
accessibility and adaptability standards:

- **WCAG AA contrast & colour-vision independence**: Every `StudioNumberField`,
  `VectorFieldGroup` axis stripe, `StudioPopover`, 3D gizmo axis, audio meter,
  and budget gauge must meet 4.5:1 text / 3:1 UI contrast across Dark, Light,
  High-Contrast Dark, High-Contrast Light, and all `ColorVision` modes — never
  communicating state or axis identity by colour alone.
- **Full keyboard equivalence**: Every drag-scrubbable field accepts direct
  typed numbers and arrow stepping; every popover and floating `F9` card traps
  focus cleanly and closes on `Esc`; every region is reachable via `Ctrl+Tab`
  panel cycling without getting trapped in viewports or code tabs.
- **100%–200% scaling, +35% string expansion, and RTL mirroring**: All custom
  widgets derive sizes from `QFontMetrics` and `StudioThemeTokens`, never fixed
  pixel traps. Popovers clamp to the screen; split-column forms collapse to
  stacked rows when narrow; numeric values, file paths, and timelines preserve
  correct bidirectional isolation.
- **Reduced motion**: Popover appearance, sidebar folds, focus transitions, and
  progress rings become instant/static under **Reduce motion**.
- **24 Level & 4 Modeller editor profiles**: Profile families continue to
  control keymaps, mouse gestures, viewport layouts, and sidebar tab
  naming/placement through data tables (`core/level_sidebar.h`,
  `core/model_sidebar.h`). Modern defaults apply without breaking upstream
  muscle memory.
