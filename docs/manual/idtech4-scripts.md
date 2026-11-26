# Map scripts for idTech4

Doom 3, Quake 4, Prey and The Dark Mod run a script beside each map:
`maps/test/lab.map` has `maps/test/lab.script`. SlopStudio reads that script
with the map, shows which functions the map's entities call, checks the
entities the script names, and adds a function when an entity calls one that
does not exist yet.

> [!NOTE]
> **Status: Partial.** The map-script check and both edits work from the
> command line and are the service the **Levels** page uses; automated tests
> cover them with small scripts the tests write. SlopStudio is pre-alpha: none
> of this has been tried on real Doom 3, Quake 4, Prey or The Dark Mod maps,
> and Quake 4 and Prey are assumed to follow Doom 3's map-script rules without
> having been checked against their games. Highlighting and the outline of
> `.script` and `.gui` files come from the **Code** page itself; see
> [Code, scripts and shaders](code.md).

## Open a map's script

The game looks for the script at one place only: the map's path with `.map`
replaced by `.script`, in the same folder. On the **Levels** page:

1. Open the map and choose **Open Map Script** (command palette, or the brush
   entity commands of the **Edit** menu). The script opens on the **Code** page
   at its `main` function.
2. The **Health** tab has a **MAP SCRIPT** section with every problem the
   report finds. Press <kbd>Enter</kbd> on a row to select the entity it is
   about, or to open the script at the line it is about.
3. In the **Inspector**, open the menu of a `call` row (right-click, or the
   <kbd>Menu</kbd> key) and choose **Open Function in Code** to go to the
   function that key starts.

The report is read again the next time the **Levels** page refreshes after
the map or its script file changes, for example when you select something.

From the command line, `map script` prints the same report:

```sh
slopstudio --cli map script base/maps/test/lab.map
```

It names the script it read, what runs when the map starts, each function in
the script with the entities that call it and the entities it names, and
every problem found.

## Find what an entity calls

idTech4 entities name script functions in keys:

- On **worldspawn**, every key that starts with `call` (`call`, `call2`,
  `call_lights` and so on). Each function starts when the map loads. A missing
  one stops the map from loading, so SlopStudio reports it as an error.
- On any other entity, the `call` key. Triggers start the function when they
  fire; a missing one only draws a warning in the game, and the trigger then
  does nothing.
- On `target_callobjectfunction`, `call` names a method that each of the
  entity's targets runs on its own script object. SlopStudio lists these but
  can only find the method when a script it read declares it.

A function name may be qualified with namespaces, such as `map_lab::open_door`.
Names are looked up as the game does: from the outermost scope, and a name a
namespace lacks is looked for in the namespaces around it.

For one entity, the report lists each call key with the function it reaches
and its line, or says that it is missing. `--json` adds the entity id
(`entity:<id>`), the key's line in the map and the function's file and line,
for scripts and the Levels page alike.

## Create a missing function

When a call key names a function no script defines, choose **Create Function
in Map Script** from that `call` row's menu in the **Inspector**. SlopStudio
adds an empty function to the map's script, creating the script first if the
map has none, saves the file and opens it on the **Code** page inside the new
function:

- `map_lab::open_door` goes into the last `namespace map_lab { }` block of the
  script, before its closing brace. A namespace the script does not have yet is
  created, inside the nearest one it does have.
- A name without `::` goes at the end of the file.

Everything else in the script stays exactly as it was, line endings included;
the new lines use the script's own line endings, indentation and brace style.
The caret lands inside the new function's body.

```sh
slopstudio --cli map script-add-function base/maps/test/lab.map map_lab::open_door --output base/maps/test/lab.script --overwrite --dry-run
```

Remove `--dry-run` to write the file. Nothing changes when the program already
has the function, whether in the map's script or in a script it is compiled
with. SlopStudio refuses to add a method of an object the script declares, a
name the script language does not accept, and a script whose braces or
comments do not balance, since the right place for the function would be a
guess: fix the script on the **Code** page first.

## Start a script for a new map

A map without a script can have one made for it. On the **Levels** page,
**Open Map Script** offers to create it; the new script is saved beside the
map, and worldspawn gets the `call` key that starts its `main`, as one step you
can undo. From the command line:

```sh
slopstudio --cli map script-new base/maps/test/lab.map --output base/maps/test/lab.script
```

The new script holds an empty `main` inside namespace `map_lab`, the way id's
own map scripts are laid out. A `main` inside a namespace only runs when
worldspawn names it, so the command also says which key to add to worldspawn:
`call` with the value `map_lab::main`, or the first free `call` key when
worldspawn already has one. Until that key is there, the report warns that
`map_lab::main` never runs.

## Check script references

Scripts name map entities by their `name` key, as `$door_1` or
`sys.getEntity("door_1")`. The report checks each one against the map:

- a name no entity in the map carries is a warning, at its line in the script;
- names the game spawns itself, such as `$player1`, are not reported;
- a name that differs from an entity's only in letter case is matched, as a
  last resort.

The report also lists the script's own problems: unbalanced braces, a string
or comment that is never closed, and a function, object or variable defined
twice in one scope.

## Read the game's scripts too

A map's script is compiled after the game's own scripts, so it can call their
functions. Give the report those scripts so their functions count:

- `--script-folder DIR` reads every `.script` file under a folder, such as
  the game's or your mod's `script` folder (up to 4,000 files or 64 MiB);
- `--include-script FILE` adds one file, and may be repeated;
- `#include` lines in the map's script are read from the map's game folder,
  the folder above `maps`, when the files are there.

Problems and entity references inside those scripts are not reported against
the map.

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
