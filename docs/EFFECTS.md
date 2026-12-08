# Effects Studio

The **Effects** page (`StudioMode::Effects`, `shell.mode.effects`) and the `fx`
CLI family inspect, preview in real-time 3D, validate, convert and edit visual
effects scripts for idTech 3 and idTech 4 games:

- **Doom 3 FX** (`fx/*.fx` — `fx <name> { ... }`)
- **Doom 3 Particles** (`particles/*.prt` — `particle <name> { ... }`)
- **Quake 4 / OpenQ4 BSE** (`effects/*.fx` — `effect <name> { segment ... }`)
- **Raven idTech 3 EFX** (`effects/**/*.efx` — Jedi Knight II, Jedi Academy / OpenJK, Soldier of Fortune II, Elite Force)
- **Call of Duty EFX** (`fx/**/*.efx` — Call of Duty, United Offensive, Call of Duty 2)
- **Later idTech 3 Particle Systems** (`scripts/**/*.particle` — Tremulous, Unvanquished `particleSystem` / `ejector`)

Status: **Partial**. Automated tests cover generated scripts, layered packages,
node-graph edits, cross-system conversion, deterministic 3D simulation, GPU
rendering and GUI interaction, but real retail game packages have not been
exercised end to end yet.

## Shape Of The Module

| Layer | Files | Role |
|---|---|---|
| Model | `src/core/fx_model.*` | Unified effect IR (`FxDefinition`, `FxStage`, envelopes, distributions, motion, diagnostics) shared across all six FX systems |
| Scripts | `src/core/fx_script.*` | Format auto-detection, resilient parsers and idiomatic writers for all six FX systems, validation, cross-system conversion and built-in templates |
| Library | `src/core/fx_library.*` | Scans open packages and base packages (`MaterialLayeredReader`) for `.fx`, `.prt`, `.efx` and `.particle` scripts with override path resolution |
| Graph | `src/core/fx_graph.*` | Deterministic node graph built from `FxDefinition`, automatic layered DAG layout, stable node IDs (`stage/N/...`) and graph-to-script edits (`applyFxGraphEdit`) |
| Simulation | `src/core/fx_sim.*` | Deterministic, scrubbable 3D physics and envelope evaluator supporting billboards, oriented rings, velocity tails, motion trails/ribbons, beams, 3D cylinders, procedural branching electricity, dynamic lights, surface decals, physics debris/models, sound cues, camera shake, screen flash and Doom 3 `.fx` -> `.prt` expansion |
| Renderer | `src/core/fx_render.*`, `src/core/shaders/fx_stage.*` | Real-time GPU 3D renderer over `core/render_device` (Vulkan and OpenGL): HDR `Rgba16` scene pass, dynamically lit studio stage (floor grid, impact wall, pedestal, dark void), package texture/model lookup with procedural GPU fallback shapes, antialiased 3D debug gizmos (`ModelWire`) and contact-sheet PNG export |
| CLI | `src/cli/fx.*` | `fx list`, `inspect`, `validate`, `render`, `graph`, `edit`, `convert`, `templates`, `new` |
| GUI | `src/app/fx_*.cpp` | Effects Studio workbench (`FxWorkbench`), live 3D GPU preview (`FxPreviewView`), interactive stage timeline (`FxTimelineView`), node graph canvas (`FxGraphView`), contextual property inspector (`FxPropertyPanel`), syntax highlighter (`FxScriptHighlighter`) and shell wiring (`fx_actions.cpp`) |

## One Script, Dual Editing

The script text is the single source of truth. Selecting a node in the **Node
Graph**, tweaking any control in **Properties**, adding/duplicating/reordering/
removing stages, or dragging timing bars in the **Timeline** produces an
`FxGraphEdit` applied as a single undoable text replacement via
`applyFxGraphEdit`. The text is parsed again immediately so the **Node Graph**,
**Timeline**, **Script**, **Assets**, **Problems** and live **3D Preview** stay
synchronised.

## Cross-Module Integration

- **Packages & Staging**: Saving a package FX script stages it directly into
  `PackageStagingModel`; base game effects open read-only and offer **Override
  in Package**.
- **Materials Studio**: Clicking the material handoff button on an Appearance
  node or activating a material in **Assets** opens that material in
  **Materials** (`StudioMode::Shaders`).
- **Code Editor**: Loose scripts can jump straight into **Code** at the
  declaration line, and saves made in **Code** reload unmodified FX buffers.
- **Asset Format Catalogue & idTech 4 Decls**: `.fx`, `.efx` and `.particle`
  are registered in `core/asset_formats`, and `effects/*.fx` joins
  `idTech4DeclFolders()`.
