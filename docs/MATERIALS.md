# Materials, Shaders And Textures

The Materials page and the `material` CLI family manage the surface
appearance of idTech 1 to 4 games in one place: Doom wall textures and flats
with their animations and switches, Quake WAD textures, Quake II WAL textures,
Quake III shaders and Doom 3 materials. Every material can be browsed, drawn
the way its engine draws it (animated, in real time), checked the way its
engine loads it, and edited either as text or as a node graph.

Status: **Partial**. The module has automated tests on generated fixtures
only and has not been proven against real game packages.

## Shape Of The Module

| Layer | Files | Role |
|---|---|---|
| Model | `src/core/material_model.*` | One definition type for all five engines: directives with their exact source spans, stages, expressions, image programs, deforms, sky and fog parameters, classic frames, switches, WAL flags, diagnostics and the reason an engine would drop the material |
| Scripts | `src/core/material_script.*` | Quake III and Doom 3 lexers and parsers, the Doom 3 expression grammar, text edits that keep comments and layout, templates, implicit materials |
| Classic | `src/core/material_classic.*` | Doom composites, flats, vanilla and Boom animation and switch tables, SWANTBLS and ANIMDEFS text; Quake texture names; Quake II WAL headers and `.wal_json` |
| Evaluation | `src/core/material_eval.*` | Quake III wave tables and noise, Doom 3 expressions and tables, classic frame timing, Quake light styles |
| Images | `src/core/material_images.*` | Engine lookup order, decoding, image programs, cube maps, Doom composition, palettes and colormaps, a shared byte-bounded cache and a shared per-package index |
| Video | `src/core/material_video.*` | RoQ videos for `videoMap`, decoded frame by frame on demand |
| Renderer | `src/core/material_render*.cpp`, `src/core/shaders/material_*` | Each engine's drawing rules on six preview shapes (wall, floor, cube, sphere, cylinder, room): per-vertex and per-stage values on the CPU, every pixel in GLSL shaders on the studio's 3D renderer (OpenGL or Vulkan; see [3D rendering](ARCHITECTURE.md#project-core)) |
| Library | `src/core/material_library.*` | Scans a package over its base packages: scripts, implicit shaders, classic textures; the Quake III dialect; which duplicate the game uses |
| Usage | `src/core/material_usage.*` | Which maps in a package use which materials |
| Lookup | `src/core/material_lookup.*` | The material a level face's texture name finds, for the Levels page |
| Graph | `src/core/material_graph.*` | Node graphs built from definitions, and graph edits turned into text edits |
| Override | `src/core/material_override.*` | Where a copy of a base material goes so the game reads it before (or after) the base one: **Override in Package** and `material override` |
| CLI | `src/cli/materials.*` | `material list`, `inspect`, `validate`, `render`, `graph`, `edit`, `templates`, `new`, `doom-tables`, `wal`, `usage`, `override` |
| GUI | `src/app/material_*.cpp` | The Materials workbench on the **Materials** page (the `shell.mode.shaders` mode) |

The GUI and the CLI call the same functions; nothing the page shows is worked
out a second way.

## One Text, Two Editors

The text is the single source of a material. The node graph is built from the
parsed definition, and a graph edit (set a property, add or remove a node,
move a stage or tcMod, wrap or unwrap a Doom 3 expression, expand a Doom 3
shorthand) is translated into text edits by `applyMaterialGraphEdit`. The text
is parsed again and the graph rebuilt from it, so the two cannot disagree.
Node ids are paths (`stage/0/tcmod/1`, `stage/0/color/red/e/a`) and survive
rebuilds, so the selection and the positions the user dragged nodes to stay;
when a graph edit moves or removes a stage or tcMod, or wraps a node, the
dragged positions and the selection follow their nodes. While a graph edit's
text edits are applied, only the material's own definition is read again.

Text edits patch only the directive spans they change: comments, indentation
and the rest of the script are kept byte for byte. Moving a stage moves its
lines whole, comments included, and SWANTBLS edits change only the lines they
touch, keeping comments, columns and line endings. Enemy Territory's implicit
stages have no text of their own, so stage edits on them are refused with an
explanation. On the page a graph edit
reaches the editor as one replacement of the changed range, so Undo and Redo
in the text cover graph edits too. Whole definitions are edited the same way:
renaming (the material node's **Name**, or `rename`), a duplicate placed after
the original with its comments and layout (`duplicate`), and removal; a rename
or copy onto a name the script already defines is refused, and so is a name
the engine's own lexer would split (`isValidMaterialName`: Doom 3 punctuation,
a leading digit or a decl type word; Quake III spaces, braces, quotes or a
leading comment).

Classic engines have no material scripts, so their editable text is the form
their tools already use:

| Engine | Text | Saved as |
|---|---|---|
| Doom with ANIMDEFS | Hexen/ZDoom `ANIMDEFS` | The `ANIMDEFS` lump or file |
| Doom otherwise | Boom SWANTBLS (`DEFSWANI.DAT` columns: `speed last first`, `episode texture1 texture2`) | Boom `ANIMATED` and `SWITCHES` lumps |
| Quake II | ericw-tools `.wal_json` | The WAL's own header, rewritten without touching its pixels |
| Quake | None: the texture name sets animation, liquids and skies | Read only |

## Engine Rules

The rules below were checked against the GPL source releases listed in
[Credits](CREDITS.md#materials-shaders-and-textures-2026-10-08).

Both script parsers first match the braces of the whole file, as the engines
find each definition's extent before parsing it, and then read every
definition, stage and table only up to its own closing brace. A mistake inside
one material (a keyword with no value, a stage inside a stage) therefore
defaults or drops that material alone and never hides the ones after it; an
unmatched `{` still runs to the end of the file, as in both engines.

- **Quake III** follows ioquake3 unless a dialect says otherwise (below). An
  unknown keyword, noise outside `rgbGen`,
  more than four tcMods, a malformed `fogParms` colour or a missing image
  drops the whole shader, and the
  engine draws its default shader instead; the preview does the same and says
  why. `blendFunc`, `rgbGen` or `alphaGen` with no parameter is a warning: the
  line is ignored and the shader kept. Under the `quake3` dialect a missing
  opening or closing brace makes the game ignore the whole file (iortcw: a
  missing opening brace only), so every shader of that file is reported
  rejected with a `script-ignored` problem. Default `rgbGen` is
  `identityLighting` for opaque and `GL_ONE`/
  `GL_SRC_ALPHA` source blends, depth writes follow the blend unless
  `depthWrite` is given, and sort defaults follow `polygonOffset`, fog, sky
  and blending: skies sort as `sky`, a shader with no stages as `fog`, and the
  first blended stage decides the rest. Waves use the engine's 1024-entry
  tables, noise its seeded
  table, and every tcMod (`scroll`, `scale`, `rotate`, `stretch`, `turb`,
  `transform`, `swap`, `entityTranslate`, `offset`, `page`), deform, tcGen and
  colour/alpha generator (including `alphaGen dot` and `oneMinusDot`) uses its
  formula; `clampTime` caps stage animation time, `animMapPhase` offsets
  animated frames, a zero `deformVertexes wave` spread is 100, an explicit
  tcGen beats `map $lightmap`'s default, `skyParms` needs all three
  parameters, and `nomipmaps` (material-level or stage-level) draws without
  mip levels.
  Overbright lighting halves stages and doubles the display. Within one file
  the first definition wins; across files the alphabetically last script
  wins (ioquake3 reads scripts in reverse order).
- **Doom 3 and idTech 4** parse expressions right-associatively at every level, as
  `idMaterial` does, with tables appending their first value and the `%`
  operator truncating. An unknown keyword, an unknown blend factor, `sort`
  with no value, `vertexParm` outside 0-3, `fragmentMap` outside 0-7 or a
  lookup into a table no loaded script defines defaults the material (the
  table check is a warning while the game's `tables.mtr` is not loaded).
  Coverage follows the last coverage keyword in the text, and `vertexParm`
  fills its missing values as the engine does. Interactions
  pair bump, diffuse and specular stages as the engine flushes them, light
  colour is twice the light stage, and shading is either the ARB2 interaction
  with the specular table or the BFG `pow(N.H, 10)` form. A material with bumps
  but no diffuse, specular or `texgen reflect` stage is lit through an implicit
  `diffusemap _white`, as `AddImplicitStages` adds it; translucent materials
  are lit too (additively, before their other stages). When every stage is
  conditioned off, or there are no stages, nothing is drawn; a perforated
  surface with no active alpha-tested stage fills solid. The material-level
  `clamp`, `zeroclamp` and `alphazeroclamp` are every stage's default,
  lighting stages included, and a stage's own repeat keyword or stage-level
  `nomipmaps` overrides it;
  `zeroclamp` borders are opaque black and `alphazeroclamp` white with no
  alpha. `soundMap` stages draw a procedural oscilloscope texture driven by
  the preview's sound amplitude. Image programs evaluate `heightmap`,
  `addnormals`, `smoothnormals`, `add`, `scale`, `bias`, `downsize`,
  `invertalpha`, `invertcolor`, `makeintensity`, `makealpha`, `desaturate`,
  `combinealpha` and `alpha`. Image lookup tries TGA, JPG, PNG and JPEG, plus
  direct `.dds` and idTech 4's precompressed `dds/<stem>.dds` mirror tree
  (implicit textures under `dds/textures/` are also scanned). Quake 4 and
  Wolfenstein (2009) `guides/*.guide` templates and ET: Quake Wars
  `template`/`useTemplate` definitions expand automatically across the library
  and can be expanded inline into editable material blocks. Built-in images
  (`_white`, `_currentRender` and the rest) are not listed among a material's
  images. The first decl of a name wins.
- **Doom** composes wall textures from patches, keeps flats as indices, and
  shades through `COLORMAP` by sector light, distance and fake contrast.
  Walls and flats are separate namespaces, so a wall and a flat of one name
  are both listed and neither shadows the other; walls in a ZDoom PK3's
  `textures/` folder resolve. A missing patch is listed among the missing
  images with a `missing-patch` problem (an error when the IWAD is read or the
  patch number is outside `PNAMES`, a warning for a PWAD read alone).
  Vanilla wraps rows at 128 (tutti-frutti on short textures); Boom wrapping
  is an option. Animations come from ANIMDEFS, then Boom `ANIMATED`, then the
  vanilla table; switches from Boom `SWITCHES`, then the vanilla list.
- **Quake** gathers `+0`..`+9` and `+a`..`+j` frames at 0.2 s each, warps
  liquids, draws two-layer skies and fullbright colours, and lights through
  styles at 10 Hz, with GLQuake, modern-port and software renderers. Loose
  replacements of `*` liquids are also found under the `#` spelling some
  source ports use.
- **Quake II** follows the WAL next-frame chain at 2 Hz, flowing and warping
  surfaces, `trans33`/`trans66`, the `intensity` setting and env sky boxes.

## idTech 3 And idTech 4 Dialects

Derivatives of Quake III and Doom 3 read the same core script formats but each
adds its own keywords, surface types, decl directives and image lookup rules.
The library resolves one **dialect** per engine family across a package's
scripts (`MaterialLibrary::dialect` for idTech 3, `MaterialLibrary::doom3Dialect`
for idTech 4):

### idTech 3 Dialects

| Dialect (`--dialect`) | Games covered | Adds | Which script wins a name |
|---|---|---|---|
| `quake3` | Quake III Arena (ioquake3), OpenArena, Quake Live, Tremulous, Unvanquished | Base ioquake3 + renderer2 `stage` / specular keywords | The alphabetically last |
| `quake3-1.32` | Quake III Arena 1.32 | Strict 1.32 rules | The alphabetically first (shader text hash) |
| `rtcw` | Return to Castle Wolfenstein (iortcw, RealRTCW) | Fog, sun, light grid and compression keywords; `nomipmap`; stage `map16`, `map32`, `mapcomp`, `mapnocomp`, `animmapcomp`, `animmapnocomp`, `fog` | The alphabetically last |
| `et` | Wolfenstein: Enemy Territory, ET: Legacy | Wolfenstein's, plus `distanceCull`, `implicitMap`, `implicitMask`, `implicitBlend`, the `lightmap` stage and `tcMod swap` | The alphabetically last |
| `jediknight` | Raven idTech 3 (Jedi Knight II, Jedi Academy, Elite Force, Soldier of Fortune II) | `material`, `sun`, `surfacelight`, `lightColor`, `deform`, `noglfog`, `noTC`, `hitLocation`, `hitMaterial`, `clampTime`; stage `clampanimMap`, `oneshotanimMap`, `glow`, `alphaGen dot`/`oneMinusDot`, `surfaceSprites` and `ss` options | The alphabetically last |
| `ubertools` | Ritual UberTools (Medal of Honor: Allied Assault, FAKK 2, American McGee's Alice, Elite Force II) | `surfaceColor`, `surfaceAngle`, `surfaceCreases`, `spriteGen`, `spriteScale`, `noEntityMerge`, `force32bit`; stage `nextbundle`, `animMapPhase`, `animMapOnce`, `clampAnimMapOnce`, `tcMod offset`/`waveTranS`/`waveTranT`, `rgbGen lightingSpherical`/`fromEntity`/`fromClient`, `alphaGen distFade`/`heightFade`, `blendFunc alphaadd` | The alphabetically last |
| `darkplaces` | DarkPlaces, Xonotic, Nexuiz | `dpglossintensitymod`, `dpglossexponentmod`, `dpreflectcube`, `dpwater`, `dprefract`, `dpcamera`, `dppolygonoffset`, `dpnoshadow`, `dpnomipmaps`, `dpnopicmip`, `dp_*`, `tcMod page`, `.dds` image lookup | The alphabetically last |
| `cod1` | Call of Duty (2003) | Surface types (`bark`, `asphalt`, `mantleOn`, `mantleOver`, `plaster`, `brick`), `sun`, `lightmap`, `.dds` image lookup | The alphabetically last |

### idTech 4 Dialects

| Dialect (`--dialect`) | Games covered | Adds |
|---|---|---|
| `doom3` | Doom 3 (1.3.1, RoE, Lost Mission, dhewm3) | Strict Doom 3 1.3.1 `idMaterial` rules |
| `doom3-bfg` | Doom 3 BFG Edition, RBDOOM-3-BFG | `rmaomap`, `roughnessmap`, `metallicmap`, `aomap`, `parallaxmap`, `stereoDepth`, `ambientRimColor`, `subsurface`, `env_probe`, `glslProgram` |
| `quake4` | Quake 4, OpenQ4 | `guides/*.guide` templates and `guide` instances, `materialType`, `materialImage`, `hitEffect`, `impactEffect`, `potCorrection`, `vehicleClip`/`flyClip`/`shotClip`/`sightClip`, `newStage`, `fragmentParm`, `glowMap`, `specularExp` |
| `prey` | Prey (2006) | `matter_*` surface types, `wallwalk`, `spiritwalk`, `spiritproxy`, `deathwalk`, `skybox_portal`, `portalRenderMap`, `skyboxRenderMap`, `deform corona`/`beam`/`jitter` |
| `darkmod` | The Dark Mod | `ambientCubicLight`, `cubicLight`, `lightFalloffCubeMap`, `isLightGemSurf`, `frobStage`/`frobbable`/`frobHighlight`, surface types (`squeakboard`, `brokeglass`, `armor_*`) |
| `etqw` | Enemy Territory: Quake Wars | `template` / `useTemplate` expansion, `parameters < ... >`, `surfaceType`, `surfaceTypeMap`, `megaTexture`, `detailTexture`, `detailMap`, `bumpScale`, `climate`, `atmosphere_*`, `occluder`, `minSpec` |
| `wolf2009` | Wolfenstein (2009) | Quake 4 keywords and `.guide` templates plus `veil`, `veilMaterial`, `veilOnly`, `realWorldOnly`, `glowMap`, `emissiveMap`, `havokMaterial` |

Each idTech 3 dialect also loads its own image files, and a stage whose image
the game cannot load drops the shader:

| Dialect | Image files tried |
|---|---|
| Quake III Arena (ioquake3), Wolfenstein (iortcw) | The written name, then `.tga`, `.jpg`, `.jpeg`, `.png`, `.pcx`, `.bmp` |
| Quake III Arena 1.32, Enemy Territory | `.tga` (retried as `.jpg`), and `.jpg`, `.pcx` and `.bmp` as written; anything else loads nothing |
| Raven idTech 3 (Jedi Knight, Elite Force, SoF2) | `.jpg`, `.tga`, `.png` |
| Ritual UberTools (MoHAA, FAKK 2, Alice, EF2) | The written name, then `.tga`, `.jpg`, `.jpeg`, `.ftx`, `.pcx`, `.bmp`, `.png` |
| DarkPlaces / Xonotic | The written name, then `.tga`, `.png`, `.jpg`, `.jpeg`, `.dds`, `.pcx`, `.bmp` |
| Call of Duty (2003) | The written name, then `.dds`, `.tga`, `.jpg`, `.jpeg`, `.png`, `.bmp` |
| Doom 3 and all idTech 4 dialects | The written name, then `.tga`, `.jpg`, `.png`, `.jpeg`, `.dds`, and `dds/<stem>.dds` |

Sky box faces follow the same rule (`materialImageExtensionRule`).

**Automatic** (the default) picks each engine's dialect from its scripts'
keywords, ignoring comments. A keyword belonging only to another derivative is
reported with the game it belongs to. The preview draws what a 32-bit display
without texture compression would (`map32`, `mapnocomp`), plays
`oneshotanimMap` once and holds the last frame, applies `tcMod swap`, `offset`,
`entityTranslate` and `page`, evaluates `alphaGen dot`/`oneMinusDot`, clamps
time with `clampTime`, draws `soundMap` procedurally, and names what it leaves
out (surface-sprite stages, bloom glow, non-stock ARB/GLSL programs, map-wide
keywords).

## Base Packages

A mod or PWAD borrows from the game it runs on. The library can read a
package over **base packages**, lowest first (`MaterialLayeredReader`): every
entry of every layer is listed, the package's last, and a path a higher layer
also has is hidden, as the game's search path hides it. So images and Doom 3
tables come from the base packages, a PWAD's textures, flats, patches and
lumps merge with its IWAD's (Doom finds the last lump of a name), and base
materials join the library marked **base**. A package's definition of a base
name follows the dialect's script order. On the page the base packages are
the selected game installation's, when it is of the package's engine family;
base materials show read only, and **Override in Package** copies one into
`scripts/zz_slopstudio_overrides.shader` (`00_` where the first definition wins:
Quake III 1.32 and Doom 3) or, for a Quake II WAL, copies the file; the rule
lives in `core/material_override` and `material override` uses it too. A
package overridden before the rename to SlopStudio keeps adding to its
`vibestudio_overrides` script, so every copy stays in the one file. The CLI
takes `--base`, and lists or checks base materials only with
`--include-base`.

## Videos

`videoMap` stages play RoQ files (`video/` is added to a bare name and `.roq`
to one without an extension). `MaterialVideo` reads the chunk index when the
image set is resolved and decodes frames when they are drawn: codebooks of
2x2 and 4x4 YCbCr cells, 16 x 16 macroblocks of four 8 x 8 blocks coded as
kept, moved (with the frame's mean motion), one 4x4 cell, or split into
quarters, and Doom 3's JPEG frames. Frames are decoded into two buffers in
turn, as id's decoder does, so a kept block shows the frame before the
previous one. Videos larger than 2048 pixels a side are refused, and at most
100,000 frames are indexed. Snapshots every few frames bound the cost
of going back. Quake III loops shader videos; Doom 3 holds the last frame
unless the stage says `loop`. A file that is not RoQ (a Quake II `.cin`)
keeps the moving stand-in, with the reason in **Images**.

## Doom 3 Programs

Doom 3 stages may run ARB vertex and fragment programs, which are game data.
The stock heat haze programs (`heatHaze`, `heatHazeWithMask`,
`heatHazeWithMaskAndVertex`) are approximated from their documented inputs:
the frame drawn so far is read at each pixel moved by `fragmentMap 1`'s
normal map, scrolled by `vertexParm 0` and scaled by `vertexParm 1`, by the
`fragmentMap 2` mask and by the vertex colour. The stock `bumpyEnvironment`
program (glass and polished metal) is approximated as the `fragmentMap 0` cube
map seen in the view direction reflected about the surface normal, bent by
the `fragmentMap 1` normal map. `vertexParm` and `fragmentMap` values are kept
on the stage (with whether a map is a cube map), and fragment-map images and
cube maps join the material's images. Other programs draw the stage's image
plainly, with a note.

## Maps That Use A Material

`scanMaterialUsage` reads every map in a package for the materials it names:
`.map` sources of every idTech editor (faces after their plane and texture
matrix groups, `patchDef2/3` names), Quake, Half-Life and BSP2 BSPs (faces to
texinfo to miptex), Quake II BSPs (texinfo), Quake III, Wolfenstein and Jedi
Knight BSPs (surfaces to shaders), Doom WAD maps (SIDEDEFS and SECTORS), UDMF
`TEXTMAP` and maps in nested WADs. Names match with or without Quake III's
`textures/` folder. Over base packages the scan reads the package's own maps
(`MaterialUsageScope::Package`, the default), a PWAD in its own lump order.
With `MaterialUsageScope::WithBase` each base package's maps join, read one
layer at a time and marked base; a map the package replaces is counted once,
from the package. The page's **Maps** tab and `material usage` show the
result; Enter on a `.map` or Doom map opens it in Levels with the material's
faces selected (a map inside an archive is copied out first), and compiled
maps are shown on the Packages page. `MaterialLookup` gives the Levels page the
other direction: the definition a face's name finds (an implicit shader when
none does; a Quake III or Doom 3 name written with an extension finds the
material without it), the image editors show for it, and a face-on frame for
animated textures.

## Animated Materials In The Levels Camera

**View** > **Camera Display** > **Animate Materials in Camera** (off until
turned on, and kept) plays animated materials on the Levels camera's faces.
`LevelMaterialAnimator` (`src/app/level_material_animator.*`) reads the
package over the same base packages as the Materials page through
`MaterialLookup`, finds the faces whose material changes over time (Quake III
and the derivatives' shaders, Quake and Quake II texture animations), and
eight times a second has the material renderer draw each one face-on, in the
background, at most 24 at once. Only those faces' images change, through
`ModelViewport::updateSurfaceSkinImages`, so the selection and any drag or
stroke in progress carry on; turning it off, or reduce motion, puts the still
images back. Doom faces keep their still images (the camera names them by
its own flat and wall keys).

The still images follow the Materials page too. Levels reads the package over
the same base packages: the shell loads them once in the background
(`ApplicationShell::refreshLevelBaseReaders`, keyed by path and modification
time, since reading hashes each file) and layers every Levels material reader
over that one set (`levelMaterialReader`, through `MaterialLayeredReader`): the
camera's preview (`LevelPreviewWorker`), the animator, the editing dialogs'
previews (primitives, brush points, sweeps, wraps, merges, placement, prefabs,
patch caps and stitches, surfaces and the UV editor), the material view
filters and the surface tools' image sizes. So a mod's faces that name the
game's textures and shaders are drawn, sized and filtered; until the set has
loaded they read the package alone, and Levels reads again when it arrives.
`src/core/level_materials.cpp` finds a shader's declaration in the same catalogue as
dependency review: the package's own declaration hides the game's, a name
declared twice in the package stays ambiguous, a name the game's own scripts
declare twice is taken as the game takes it, and the read budgets hold. It
then reads that declaration with the Materials parser, for the Quake III game
chosen on the Materials page (`LevelPreviewAssetOptions::materialDialect`,
whose default the shell sets for every Levels preview with
`setLevelPreviewDefaultDialect`; the CLI keeps Automatic), and shows the image the Materials page shows for it
(`materialDeclaredDisplayImage`). A shader that game throws away keeps its
editor image in the camera, with a warning in **Details**; an animated one
says that the camera command plays it. Changing the game on the Materials page
or the selected installation reads the Levels camera again, still images and
animations both. The Levels texture list shows the camera's images, and says
in its tooltip when one comes from the game's base packages.

## idTech4 Maps In Levels

An idTech4 map (Doom 3, Quake 4, Prey, The Dark Mod; `levelMapIsIdTech4`)
names whole Doom 3 materials, `textures/base_wall/lfwall13f3`, and Levels
reads them the way the game's decl manager does (`src/core/idtech4_decls.*`):

- **Decl files.** `scanIdTech4Decls` reads each registered folder
  (`materials/*.mtr`, `guides/*.guide`, `skins/*.skin`, `sound/*.sndshd`,
  `def/*.def`, `fx/*.fx`, `particles/*.prt`, `af/*.af`, `newpdas/*.pda`): the
  folder's own files, not its subfolders, in case-insensitive sorted order, a
  path the package holds hiding the base game's file of that path. A decl is
  `[type] name { ... }`, the type defaulting to the folder's; Quake 4 /
  Wolfenstein (2009) `guide` instances and ET: Quake Wars `template` /
  `useTemplate` materials expand against loaded guide templates so their real
  editor and stage images resolve. Names are canonical (lower case, forward
  slashes, the extension from the last dot dropped) and the first decl of a
  type and name parsed wins, so a mod replaces a game material by replacing its
  file, or by declaring it in a file that sorts first.
- **Faces.** `resolveLevelPreviewAssets` reads the material decls and guide
  templates through the bounded reader and takes the image
  `materialDeclaredDisplayImage` gives: `qer_editorimage`, else the diffuse
  map, else the first stage image. A name no decl defines is the image of its
  own name (TGA, JPG, PNG, JPEG, DDS and `dds/<stem>.dds`).
  `textures/common/*`, `textures/editor/*` and names starting with `_` are
  engine-handled: drawn when the base packages define them, built in
  otherwise. An MD5 mesh's shaders, and every placed model's materials, are
  Doom 3 materials too. The camera, the animator (which looks names up as
  `MaterialEngine::Doom3`) and the material view filters read the package over
  the base packages of an idTech4 installation; a package with materials of
  its own needs the selected installation to be idTech4, and one without
  takes the installation of the open map's engine.
- **Texture browser.** With **Package Textures** on, `idTech4PackageMaterials`
  lists the winning material decls under `textures/` from the package and its
  base packages, then images under `textures/` that no decl defines, without
  companion maps (`_local`, `_h`, `_s`, `_d`, `_bmp`, `_norm`, `_spec`,
  `_add`, `_glow`, `_fx`), by their full names. Each carries the image the
  editor shows for it. Faces the map uses show the camera's images.
- **Models.** A `model` key is, in the game's order, a model decl
  (`def/*.def` `model name { mesh ... }`, through its `inherit` chain), else a
  model file (`.lwo`, `.ase`, `.md5mesh` and `.md3` are previewed; `.ma` and
  `.flt` are named but not read), a particle system (`.prt`, not drawn) or,
  when it is the entity's own name, the brush model dmap builds from the
  entity's brushes, which is not a file. An entity without a model key draws
  the model its entityDef gives (`idtech4-class:<class>` in the preview
  cache). Models turn by `rotation` (the axis rows) before `angle`.
- **Placement.** Models are placed as `func_static` entities with a `model`
  key (LWO, ASE and MD5 meshes); a yaw is written as `angle`, a pitch or roll
  as `rotation`, and a scale other than 1 is refused, as idTech4 has no model
  scale key.
- **Audit and dependency review.** `map textures` resolves faces by decl
  (`idtech4-material-decl`). Dependency review lists face materials with their
  decl file and stage images (not the editor image), model decls with their
  mesh, animations and skin, model files with their materials, `skin` and
  `skin_*` skins with their materials, `s_shader` and `snd_*` sound shaders
  with their sound files, `gui`, `gui2` and `gui3` files, a light's `texture`,
  `mtr_*` materials, `def_*` entityDefs, `fx` and particles, and the map's
  `maps/<name>.script`. `LevelDependencyOptions::stockDecls` (the game's own
  decls) makes a decl only the game declares Stock; without it such
  references are Missing. Compiled `.proc`, `.cm` and `.aas` files are build
  outputs and are not listed.

## The Workbench

The page lists every material of the open package (or loose script) as
swatches, filtered by the studio query language over the same properties the
CLI's `--where` reads. Choosing one shows:

- a live preview, playing by itself when the material animates (unless
  reduced motion is on), with play, restart, speed, a time scrubber, the
  preview shape, **Channel** inspection (**Final**, **Diffuse**, **Normals**,
  **Specular**, **Alpha**, **Unlit**, **UV Grid**), **Stages** soloing (**Solo
  Stage** or **Up to Stage**, with a non-colour-only HUD indicator chip), and
  the engine's own view options (overbright, lightmap brightness and surface
  type for Quake III; sector light, distance, fake contrast, Boom wrapping and
  switch state for Doom; renderer, light style and alternate frames for Quake;
  intensity for Quake II; interaction shading, light orbit, specular, ambient
  light, light colour, **Frob highlight (`parm11 = 1`)** for The Dark Mod and
  the developer `_default` for Doom 3). Dragging orbits, Shift+drag moves the
  light, the wheel zooms; the arrow keys, plus, minus, Home, Space, comma and
  full stop do the same from the keyboard. Frames resize to keep playback near
  30 frames a second;
- the **Nodes** tab: the graph and the selected node's properties, with Add
  Node by category, Remove (Delete), Move Earlier and Later (Alt+Up and
  Alt+Down), stage soloing (`S`, **Solo Stage in Preview**, **Preview Up to
  This Stage**, with a **SOLO** / **UP TO** badge on the active stage),
  operator and image-function wrapping for Doom 3, **Expand Guide Inline** for
  Quake 4 / Wolfenstein (2009) guide materials, inline colour swatches, live
  evaluated Doom 3 expression readouts in the property panel, and Enter to
  edit. The graph lays itself out as a tree growing from the output, each
  input in its own band, so nodes never overlap (**Reset Layout** returns
  dragged ones); **Fit Graph** keeps node text readable and centres on the
  selection when the whole graph would be too small, **Show Whole Graph**
  (Shift+F) fits everything. Property edits are sent once the control's own
  event has finished, the wheel over a choice or number scrolls the panel
  unless that control has focus, and a held Up or Down key is one edit. After
  Remove the selection moves to the node that fed the removed one, after Add
  to the new node;
- the **Text** tab: the script with dialect-aware highlighting, the parser's
  problems underlined, a one-line keyword reference bar tracking the cursor,
  and Ctrl+Space completions for dialect keywords, surfaceparms, blend factors,
  tables, guide templates and images (including `dds/`-mirrored textures);
- **Images**: every image the material reads, where the engine found it, and
  what is missing;
- **Problems**: what the engine would warn about or reject, with the line;
- **Details**: the summary (including resolved game dialect, guide template
  status, referenced Doom 3 tables, live evaluated stage expressions) and the
  other materials sharing its images.

Saving writes a loose script in place, or stages the change into the open
package through the package staging model, so it joins the package's review,
undo and save; **Save All** does so for every text with unsaved changes.
Each text belongs to the package it was read from: its document key includes
the package, so an edit is never staged into another package, and a script
that changed in the package while it was edited keeps the edits, with a
problem saying that saving replaces the newer version. Each buffered text
keeps its own `QTextDocument` and highlighter, so undo history and the cursor
survive switching away. Closing the studio, opening or closing a package and
opening another script ask about unsaved material edits
(`ApplicationShell::confirmMaterialEditsHandled`: Save All, Discard Edits or
Cancel). **Save**, **Revert**, **New Material** and **More** sit beside the
editor tabs, so they show on every tab; Ctrl+Alt+S is **Save All**, and
**More** > **Unsaved Texts** lists the texts with unsaved changes that are not
open.
**New Material** starts from a template (`material templates` lists them) in
the current script, or in a new `scripts/` or `materials/` script.

The page also has:

- **Library Options**: sort (as the game reads them, by name, engine,
  script, problems first, most used in maps), swatch size, base game
  materials, shadowed definitions, and the Quake III game (also under
  **Engine View** > **Game**);
- a context menu on materials and the **More** menu: Save All, Save Script
  As, Rename, Duplicate, Delete, Override in Package, Copy Name, Copy Preview
  Image, Export Preview Image, Export Animation Sheet, Open Script in Code
  (scripts that are files), Show in Packages, Find Uses in Maps and Preview
  Settings;
- **Preview Settings**: tiling, field of view, orthographic, background,
  checkerboard, Quake III entity colour and light grid, Doom extra light,
  Quake lightmap level, the sky for Quake II and Doom sky surfaces, and Doom 3
  light radius, angle and orbit time, sound level, shader parms 0-11 and
  globals 0-7;
- **Problems** for the material or the **Whole Package**; a **Maps** tab;
  **Images** with Show in Textures, Edit Image in Texture Editor (shown on
  Textures and opened in the editor once decoded), Show in Packages and Copy
  Path;
- find and replace in the text (Ctrl+F, Ctrl+H) and completion (Ctrl+Space)
  of the engine's and game's keywords and the package's images.

The view (list or grid, swatch size, order, base materials, dialect, tab,
splitter sizes, preview choices and **Engine View** choices) is kept between
sessions. The filter applies after a short pause and never opens another
material.

Scans, image decoding, frames, exports and map reading run off the GUI
thread; a newer request replaces an older one, and nothing scans until the
page is shown. Each task lane keeps one worker thread, and its
`currentStopFlag()` is the frame's `MaterialRenderOptions::cancelFlag`, so a
superseded frame is skipped or stopped on the render device too. The map
scan, image reading and exports register with the shared work tracker (the
status bar's Activity ring and the page's busy indicators); exports have
progress and **Cancel**, draw at the preview's full resolution, and keep
sheets within 8192 pixels a side. Swatches are drawn at the screen's pixel
ratio, from a byte-bounded cache. Previews keep their textures on the render
device between frames: each texture object has an upload key that is never
reused, and palettes, colormaps and mesh indices are keyed by their contents
(video frames are uploaded each time). The workbench and Levels share the
shell's base package readers. A library script that has not been edited is
shown from the library's own parse.

## Accessibility And Localisation

The graph is exposed to screen readers as a list of nodes, each with its
stage and title ("Stage 2: Coordinates"), what feeds it, what it feeds and
what can be done with it, with press and menu actions; selection changes and
the result of each graph edit are announced. Property choices show
translatable labels while writing the engine keyword, and numbers, paths and
expressions stay left to right in right-to-left layouts.
Every control has a name and a description, ports differ by shape as well as
colour, swatch badges use shapes (a triangle for animated materials, an
exclamation for dropped ones), and node text scales with the text size
preference through the graph's zoom. Right to left, the graph's flow and the
arrow keys mirror. All text is translatable.

## Limits And Integration Gaps

- Renders are approximations on preview shapes: no real lightmaps or
  bump-mapped geometry from a map, no Doom 3 GLSL or ARB fragment programs
  beyond the interaction (and stock heat haze / `bumpyEnvironment`
  approximations), and procedural approximation for `soundMap`.
- Previews, swatches and `material render` need a working 3D renderer. Where
  neither OpenGL nor Vulkan starts, the preview says why (and points to
  **Settings** > **Appearance and Language** > **3D Rendering**), swatches stay
  blank and `material render` exits 5. The shaders match the former CPU
  renderer to within two levels apart from isolated pixels at texel and
  triangle edges, and OpenGL and Vulkan match each other.
- Quake III dialects: keywords that act on the map, not the surface (fog,
  sun, light grid, distance culling, surface materials), surface sprites and
  the bloom glow pass are read and named, not drawn.
- Doom 3 ARB programs other than the stock heat haze family and
  `bumpyEnvironment` draw the stage's image plainly; those two are
  approximations of the programs' effect.
- Quake II `.cin` cinematics are not decoded; they are not shader videos.
- ANIMDEFS `rand` frame durations are continuous rather than whole tics.
- The image file orders for Wolfenstein, Raven, UberTools, DarkPlaces and Call
  of Duty follow those games' public sources and documented rules but are
  untested on commercial game data.
- The older `shader inspect` and `shader set-stage` commands still use the
  earlier `ShaderDocument` parser, without dialects, engine rejection or base
  packages; `material validate` and `material edit` are the engine-accurate
  commands.
- A Doom wall and flat of one name are told apart on the page, but **Show in
  Materials** from Levels does not yet say which one a face uses (the wall is
  tried first), and the **Maps** tab counts their uses together.
- Base packages on the page are the selected game installation's; a package
  of a different engine family gets none.
- In the Levels camera, animated faces show the face-on frame of their
  material (no lightmaps or vertex deforms of the map), and Doom faces do
  not animate.
- idTech4 support is Partial and untested on real Doom 3, Doom 3 BFG, Quake 4,
  Prey, The Dark Mod, ET: Quake Wars or Wolfenstein (2009) data. The material
  view filters read decls through the material library, which also reads
  `.mtr` files outside `materials/`; skins are not applied to placed models in
  the camera; cube-map and video stages are not listed as dependencies; what
  GUI files, entityDefs and scripts name in turn is not reviewed; and the
  texture browser reads the decls on a worker, within a 32 MiB budget, once
  per package and base set, filling in when the read finishes.
- Dependency review, build and packaging read the package alone by design:
  they list and ship what the package itself must carry, and the game
  supplies its base packages. `map preview` and the other CLI commands read
  the package they are given.
