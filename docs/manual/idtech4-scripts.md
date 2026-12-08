# Map scripts for idTech4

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
> from the **Code** page; see [Code, scripts and shaders](code.md).

## Open the Map Script workbench and flow chart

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

### Scope and display filters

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

## Script discovery across Doom 3 and Quake 4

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

## Inspect entity links and callbacks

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

## Create a missing function or new script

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

## Check script references and animation hooks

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

## Command-line parity

From the command line, `map script` and `map script-graph` share the same
discovery and graph engine as the **Levels** page, including repeatable
`--package` support for `.pk4` archives or full game folders:

```sh
slopstudio --cli map script q4base/maps/game/airdefense1.map --package q4base --json
slopstudio --cli map script-graph q4base/maps/game/airdefense1.map --package q4base --scope start --svg airdefense1-start.svg --overwrite
slopstudio --cli map script-graph q4base/maps/game/airdefense1.map --package q4base --focus npc_anderson_outdoor --svg anderson-flow.svg --overwrite
```

## How the report names problems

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

See [Command line](cli.md#check-idtech4-map-scripts) for every option and the
JSON fields.
