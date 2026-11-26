# Editable Meshes

Front faces use counter-clockwise winding in editable meshes and OBJ. Native
MDL/MD2/MD3 boundaries convert to/from the engines' clockwise order, preserving
UV/normal corner identities. Both MD2 render streams use the same conversion.
Older editable native imports require orientation review; their stored triangles
are retained. See [engine acceptance and compatibility](MODEL_ENGINE_ACCEPTANCE.md)
for the independent checks, source-port findings and reproduction steps.

Collision component mode selects static or animated boxes through viewport edges, the table
or the Collision inspector. Existing transform handles and Geometry fields move
and rotate in the chosen transform axes and scale in each box's local axes, with shared pivots,
snapping, validated previews and one undo step per gesture. Collision remains
independent of render mesh transforms, follows frame copy/insertion/deletion,
and exports a selected stored pose to a separate static map; see
[Model Collision](MODEL_COLLISION.md) for authoring and level/CLI handoff.

**Models > Mesh Editor** opens the selected model, in any format listed in
[Native Model Formats](MODEL_FORMATS.md), as an editable copy, or
starts with a cube when no model is selected. **Design Prop > Edit as Mesh**
bakes the current primitive geometry into this editor. The primitive design
remains a separate parametric source. An already open mesh document is kept
when another model is selected; close it before opening another baked design.

**Models > Assemble** links separate models through named tags, with independent
frame ranges and playback settings. Its `.assembly.json` recipe stays separate
from mesh sources; **Bake Pose to Mesh** enters this editor with one composed pose
and **Bake Animation…** creates a sampled sequence with saved clip timing.
See [Model Assemblies](MODEL_ASSEMBLY.md) for source protection,
package context and current limits.

The Models browser loads every decoded format on a cancellable worker.
Animation-only MDX, GLA and `.md5anim` files provide a skeleton and frames
without geometry.
**Cancel Preview** stops the current request; select the model again to retry.
Changing the selection or staged package revision retires the old result.
Returning to Models or invoking a model command keeps the selected preview's
warnings and cancellation state until the source, selection or palette changes.
Mesh Editor waits for decoding to finish and requires geometry for a selected
model. Export OBJ is unavailable while loading or when the format has no
decoded geometry. Frames, attachment poses,
MDL indexed skins and native groups remain in the decoded copy; the mesh
editor provides native MDL playback controls. The browser resolves each
surface's primary material, including alternate image extensions, and retains
the native raw-header drawer alongside geometry and material diagnostics.

Model package reads verify one unambiguous entry in full, with a 64 MiB limit
on both stored and expanded payloads. Palette and material reads are bounded
and cancellable too. MDL's 4,194,304 frame-vertex limit applies after native
groups expand; MD3 shares that limit across all surfaces, including padded
frames. Cancellation discards partial geometry, frames, tags and skins. The
maximum editable grid has viewport and component-authoring latency coverage,
including all-face, all-vertex and all-edge selection and pose changes. A Windows
release audit also exercises source save/reopen, dense-selection recovery,
one-frame OBJ export/reimport and cancelled source serialization through the
production worker services. It checks complete source identity, recovery context
and preservation of the saved file. The geometry limits and 64 MiB serialized
source limit are separate constraints. Dense translucent overlap, varied
materials/surfaces, full editor-to-package handoff and cross-platform performance
remain open; see the [release evidence](MODELLER_RELEASE.md).

## Editing

Blender-style edit mode (menus, modal G/R/S/E/I tools, region and loop
selection, the 3D cursor, inset, loop cut, merge, symmetrize, decimate and
more) is described in [Mesh Tools](MODEL_TOOLS.md).

**Repair Import…** prepares a reviewed copy of a damaged `.mesh.json`, MDL, MD2
or MD3 before normal editable-model admission. The original Open / Import path
remains strict. The repair review shows exact zero-based source surface, face,
pose, vertex and seam indices alongside a preview of the prepared copy. Selecting
a change with a pose moves the preview to that pose. **Save and Open Copy**
requires a new `.mesh.json` destination, checks the reviewed input's identity
before saving and again immediately before publishing,
then opens the saved copy for ordinary editing, undo, recovery, native export
and project/package handoff. Cancel leaves the current editor and files intact.

Repair removes faces with out-of-range indices, repeated vertex indices or a
collapse in any stored pose. Each such face is removed across every pose; the
report identifies the first collapsing pose. Remaining face order, every vertex
(including unused vertices), positions, UVs and usable normals are retained.
Only unusable normals are rebuilt from area-weighted adjacent surviving faces
in that pose. If those faces cannot supply a direction, the proposal explicitly
reports a +Z fallback. Seam marks whose edges no longer exist are removed.
Materials, skins, MDL indexed groups/timing, tags, frame origins, saved clips
and collision boxes retain their existing values. This is an import baseline,
not an undo step that restores invalid geometry into the editor.

Preparation rejects incomplete native decodes or decode warnings, missing
coordinate arrays, invalid positions/UVs or metadata, and any repair that would
remove every face of a surface. It never guesses lost data or silently discards
surfaces or poses. The source parser's finite coordinate and structural limits
remain enforced. The complete operation is bounded by normal editable-model
limits and 16,777,216 face poses, and runs with progress and cancellation. This
does not repair malformed OBJ polygons, truncated native records, intersections,
winding, duplicate faces or intentional overlapping parts; use the relevant
authoring and Health workflows after admission.

`model repair-import <source> --json` prepares the same plan without writing.
`--output <new.mesh.json>` saves the repaired copy; `--dry-run` with an output
also validates serialization and the destination without publishing. Overwrite
is deliberately unavailable. JSON includes the input SHA-256, total changes,
and per-surface `removedFaces` (original index, reason, first invalid pose),
`rebuiltNormals` (pose and exact vertex/fallback indices), and `removedSeams`
(original endpoint pairs). Pose `-1` means a topology-wide index fault. Invalid
arguments return 2, source/destination IO failures 1, unsupported or unrepairable
data 4, and complete preparation/save 0. Positional and `--input` source forms
work; duplicate, unknown and unrelated editing flags are rejected.

**Surface > Manage Surfaces** provides rename, face separation/movement,
duplication, joining and deletion across every animation pose. It preserves exact
geometry attributes and ordered material slots, with explicit consent for
incoming material replacement when moving or joining. Resulting faces stay
selected for UV and geometry finishing. See [Surface Authoring](MODEL_SURFACES.md)
for partition rules, native-name repair, limits and the shared `model surfaces` CLI.

Choose **Surfaces** to retain a selection across multiple surfaces and transform
them with one common pivot. Numeric and viewport transforms include unused
vertices, share current/all-frame scope, and retain the set through undo and
recovery. The table, viewport and active material inspector stay synchronized.
See [whole-surface selection](MODEL_SURFACES.md#select-and-transform-surfaces) for
selection rules, CLI selectors and tag/collision integration boundaries.

Choose a surface and select faces, vertices, or edges in the component table. The table
supports extended selection and Select All without creating a widget for every
component. Clicking the preview selects a face; Control-click toggles it. In
Vertices mode, click a point to select that exact index on the active surface;
Control-click toggles it. Selected points use square markers. Filled views pick
only visible points; **X-ray Vertices** explicitly enables hidden points, shown
with hollow markers. Wireframe permits selection through the mesh. Coincident
points resolve to the lowest index; use the table to select a particular seam
copy. Edges mode lists each indexed
endpoint pair, its length in the current frame, and its incident-face count.
Click near an edge on a visible face to select it; Control-click toggles it.
Selected edges use dashed lines in both the 3D and UV views. Filled views respect
occlusion. Endpoint identities persist through transforms, undo, and recovery;
topology edits remap them explicitly. Coincident UV seams remain separate edges.

Selection and frame changes retain the component table and compact selected-row
ranges. Edge order and incidence are prepared with the document, shared with the
inspector, and restored with undo/redo. Select All in edge mode reuses prepared
edge and connected-vertex sets; unused vertices are excluded. Initial column
sizing samples a bounded
number of rows; columns remain resizable and retain chosen widths across pose
updates. Font, style and language changes size them again. Full cell values
remain available to accessibility and tooltips.
Vertex projection, occlusion, indexing and marker images run on the same
cancellable worker as the mesh. Markers stay aligned with its displayed pose;
picks wait for current geometry. A screen-space index preserves exact distance
and lowest-index ties, including X-ray selection. Marker centres align to physical
pixels, with white/black visible points, hollow dotted hidden points and outlined
filled selection squares. Selection-only marker changes reuse the mesh image.
Oblique silhouette points use coverage from their own connected faces within
the marker footprint; unrelated foreground faces cannot reveal a hidden point.

The Geometry inspector provides numeric translation, X/Y/Z rotation, nonuniform
scale, and a pivot. Position transforms apply to all frames or the current frame.
Mirroring requires the entire surface and all frames so winding stays consistent.
Extrude and Duplicate Faces use the Offset controls. Subdivision splits touched
edges in neighbouring triangles too, avoiding new T-junctions within indexed
topology. Extrude, subdivide, duplicate, delete, and flip operate on every frame.
A partial transform, extrude, duplicate, delete and flip refresh normals only
around the vertices they change, keeping seams smooth and sharp edges hard
(docs/MODEL_TOOLS.md). Recalculate Normals uses area-weighted normals at shared indices; existing UV and
hard-normal seams remain separate indices. Collapsed triangles and invalid
coordinates cause the whole edit to fail without changing the document.

Geometry's **Transform axes** selects **World** (default), **Selection**, or
**Custom** for numeric edits and the gizmo. Selection uses the first nondegenerate
selected face by index, or the first face touching a selected edge/vertex. X
follows that triangle's first edge, Z its winding normal, and Y completes the
orthogonal basis. Whole-surface selection uses the active surface. Tags use their
native orientation; collision boxes use their own rotation. The displayed pose
supplies fixed axes for all affected frames. The basis is chosen again for each
new operation; no object hierarchy or persistent local coordinate system is added.
Isolated vertices and wholly degenerate selections require World or Custom axes.
Custom reveals three XYZ orientation angles in degrees. Pivots remain in model
coordinates. Extrude and Duplicate Faces also interpret Offset in the chosen axes.

**Normal** orients the axes by the selection's surface rather than one face. Z is
the area-weighted normal of the faces whose three corners are all selected, or the
average vertex normal when there are no such faces (a lone vertex or an edge). X
follows the longest border edge of those faces projected onto the plane (the
longest edge between selected vertices when there are no faces), so a quad's
diagonal never decides it; when no edge gives a direction X is the world axis least
aligned with Z. Y completes a right-handed basis. A selection whose faces cancel
out, such as a closed box, has no facing direction and keeps world axes. The
displayed pose supplies the axes, as it does for Selection.

**Gizmo** provides Move, Rotate, and Scale tools in those axes. Move uses labelled
X/Y/Z arrows and a centre square for view-plane movement. Rotate uses labelled
rings; an edge-on ring follows the tangent at the grabbed point. Scale uses axis
boxes and a centre box for uniform scaling; dragging the centre right or up
increases the scale. Scale gestures remain positive; use numeric transforms for
explicit mirroring. Move/scale axes too closely aligned with the view are hidden.
Geometry's **Pivot** selects the model origin, selection bounds centre (the GUI
default), custom coordinates, or **Individual origins**. The displayed pose supplies
the selection pivot, which stays fixed for every affected frame.

**Individual origins** transforms each connected piece of the selection about the
centre of its own bounds, so scaling a row of separate teeth or panels shrinks each
in place and rotating two bolts turns each on its own axis. Selected vertices that a
triangle edge joins, or that are seam copies at one position, belong to one piece;
pieces that touch only at a shared vertex therefore move as one piece. With
**Normal** axes every piece also uses its own normal axes, so a move along local Z
pushes each panel out along its own normal. A piece without one facing direction
(a closed shape) keeps the selection's axes. Proportional editing measures each
falloff vertex to the selection as before and moves it with the piece of its
nearest selected vertex; symmetry counterparts follow their source's piece. Whole
surfaces each pivot on their own bounds centre. Tags, collision boxes and joints
are single items and pivot on their own centre. The modal G/R/S keys, the gizmo
(whose preview shows every piece turning about its own centre) and numeric
transforms all use the same pieces; `model edit --operation transform` and
`model tool --tool transform` take `--pivot-mode individual` and
`--transform-space normal`. Numeric transforms scale about that
pivot, rotate in X/Y/Z order, then translate, all in the chosen basis. Normals use
the corresponding inverse transpose. Collision sizing always uses each box's
intrinsic axes to keep boxes rectangular; its movement and rotation follow the
chosen transform axes. A viewport label identifies non-world axes.

Rotate also provides **Free** trackball rotation: drag the round centre handle
or empty space inside the dashed circle. The axis rings retain priority outside
the centre handle. The circle stays 172 logical pixels across in orthographic
and perspective views; dragging beyond it follows the rim. A drag captures its
starting view, pivot and transform basis. Each update measures from that same
starting point, so sampling frequency does not accumulate drift and returning
to the start is neutral. Opposite rim points produce a screen-plane half turn.
Meshes, whole surfaces, tags and static/animated collision use the same control.
Free rotation changes authored geometry or poses; it adds no persistent object
transform or hierarchy.

The preview does not modify the document. Release validates and commits one undo
step using the Geometry inspector's frame scope. Escape, focus loss, resizing, or
changing the selection, frame, camera, tool, axes, pivot, snap settings, or frame scope
cancels the gesture. Playback pauses when a drag begins. An invalid drag position
keeps the last valid preview and shows an explanation; releasing there cancels.
Returning to a valid position allows the gesture to continue.

**Snap** applies to the active gizmo and Apply Transform. Each tool has its own
step: Move accepts 0.000001–1,000,000 model units, Rotate 0.000001–180 degrees, and
Scale 0.000001–10,000. Translation rounds the delta in the chosen axes rather than final positions.
Scale rounds the distance from 1, preserving neutral axes; a step of 0.25 gives
factors such as 0.75, 1, 1.25, and 1.5. Half-step ties round away from zero (away
from 1 for scale). Zero-scale results fail; to flatten a selection onto one
coordinate use [Align Vertices](MODEL_TOOLS.md#align-vertices). Numeric Apply Transform uses all three
configured steps when Snap is enabled. Extrusion and duplication do not use Snap.
Free rotation preserves its screen-space rotation axis and snaps the total
shortest-arc angle to the nearest step multiple within 0–180 degrees. The XYZ
preview reports the equivalent rotation in the chosen transform axes; its
components are not snapped a second time. To reproduce that result numerically
or through the CLI, use those XYZ angles, axes and pivot with angle snapping off.
The view selector provides exact Top (XY), Front (XZ), and Side (YZ)
orthographic planes, an orbit view, and perspective. Numeric transforms and the
component table provide a keyboard alternative to the gizmo.

Split Edges inserts one midpoint per selected indexed edge, interpolating its UVs,
positions, and normalized normals in every frame. Every incident triangle is
split, including unselected neighbours. The two child edges stay selected.

**Fill Boundary Loops** in Geometry closes explicitly selected holes. In Edges
mode, select at least one indexed boundary edge per intended hole; each seed
expands to its complete loop. A boundary edge belongs to exactly one face.
The displayed pose chooses the triangles, and the same cap must be valid in
every stored animation pose. The transform frame scope does not restrict this
topology operation. All selected loops commit together as one undo step; new
faces become the selection for UV projection, detachment, seam editing or normal
recalculation. Existing positions, normals, UVs, seam marks, materials, tags,
collision volumes and other surfaces remain intact. A cap initially reuses its
boundary UVs and normals; finish those attributes explicitly before export.

Loops may be concave, contain collinear corners or be nonplanar. The service
tries axis projections in descending projected-area order and uses deterministic
ear clipping without adding vertices. At least one simple axis projection must
support the chosen triangles in each pose; strongly folded loops can therefore
be refused even when another 3D triangulation exists. It does not search every
possible cap or optimize triangle quality. Branching or inconsistently directed
boundaries, crossings, collapsed cap faces, existing interior edges and new
intersections with the active surface are refused. Coplanar area overlaps also
fail, preventing a filled sheet or UV island from being covered a second time.
Isolated point contact and common geometric boundary edges are allowed,
including distinct seam indices. Other surfaces and pre-existing intersections
are outside this check. Floating-point checks use scale-relative tolerances;
they are not exact geometric predicates or a whole-model collision certificate.

Each loop is limited to 1,024 vertices and an operation to 16,777,216 work checks,
in addition to the document's ordinary triangle/storage limits. Long work runs
with progress and Cancel; failure leaves every loop and pose unchanged. Undo,
recovery, editable-source saves, native export and package/level handoff use the
existing document paths. This operation adds no dependency, source schema or
setup preference.

`model edit <source> --operation fill-boundary-loops --edges a:b,c:d --output <new.mesh.json>`
uses the same service. `--surface N` defaults to 0; optional `--source-frame N`
chooses the reference pose and defaults to 0. Omit `--frame` or use `--frame all`.
Faces/vertices and single-frame scope are rejected. Dry-run and output/overwrite
protections apply; geometry failures return 4, usage errors 2, and write failures
1. Use `model topology --json` to inspect boundary endpoint indices first.

**Bridge Boundary Loops** joins two open boundaries on the active surface. In
Edges mode, select at least one boundary edge on each intended loop. Both loops
must be closed, disjoint and consistently wound; they may have different vertex
counts. Use Manage Surfaces > Join first when the boundaries belong to separate
surfaces, reviewing material adoption there. The bridge consumes both complete
loops and adds exactly `first count + second count` triangles without adding or
moving vertices. New faces become the selection for further editing.

The displayed pose is the reference. Canonical loop ordering and the closest
available vertex pair determine the initial alignment. **Bridge twist** advances
the second anchor around its aligned loop; positive and negative offsets wrap
by that loop's vertex count. The accepted range is -1,023 to 1,023. For this fixed
alignment, a bounded dynamic program chooses the lowest sum of squared cross-edge
lengths within each of two seam orientations. The cheaper strip is tried first,
then the other if validation fails. This is a deterministic choice among those
two candidates, not an exhaustive search for every possible valid bridge.
Adjust the twist, reference pose or geometry when neither candidate works.

Bridging spans every stored pose regardless of the transform scope. Collapsed
triangles, new strip self-intersections and intersections with existing faces
on the active surface are refused atomically. Shared geometric edges and isolated
point contacts are allowed. Existing intersections, other surfaces and the motion
between stored poses are outside this check. It shares filling's floating-point
tolerances, 1,024-vertex loop limit and 16,777,216-work-check budget; it is not a
whole-model collision certificate. Cancel or failure changes no pose or history.

Original positions, UVs, normals, seam marks and material slots remain exact;
tags, collision, clip timing and other surfaces are retained. Without the options
below, the new faces reuse boundary attributes. Detach/Unwrap, UV projection and
Recalculate Normals provide the finishing handoff. Undo, recovery, native export
and package/level handoff use the ordinary document services, with no new
dependency or setup preference.

**Edge > Bridge Edge Loops** in the Mesh Editor runs the same bridge, and
**Adjust Last Operation** (F9) changes it afterwards:

- **Segments** (0–64) inserts that many rings of new vertices between the two
  sides. Each ring vertex sits on one bridge edge at an equal fraction in every
  pose, and blends its two ends' UVs, normals and skin weights, so a limb
  joined to a torso can bend. Each original strip triangle becomes a stack of
  quads with one triangle at its apex.
- **Strip UV units per repeat** gives the bridge its own UV strip: the strip
  gets its own copies of both sides' vertices (same positions and connectivity)
  with U running along the sides, scaled to their average length, and V across
  the gap; both sides and, for loops, the column where U wraps are marked as
  seams. Zero reuses the border UVs as before.
- **Selected edges only (open chains)**, or **Edge > Bridge Edge Chains**,
  bridges exactly the selected edges as two open, unbranched boundary chains
  instead of the loops they seed: gaps between parts, slits and partial
  borders. Each chain runs opposite to its faces, so the strip winds with both
  neighbours, and the chains' first vertices pair up. Twist does not apply.

**Face > Bridge Faces** removes two selected face regions and bridges the two
holes in one undo step, the way limbs are joined to a body or two boxes are
joined by a tube. Each region must be surrounded by other faces so that removing
it leaves one hole; vertices only the regions used are removed. Segments, twist
and the UV strip apply as above.

`model edit <source> --operation bridge-boundary-loops --edges 0:1,4:5 --bridge-twist 1 --source-frame 0 --output <new.mesh.json>`
uses the same service. Twist and reference frame default to 0. `--surface N`
chooses the active surface; `--frame all` is the only supported frame scope.
Faces/vertices, repeated twist/reference options and malformed values are usage
errors. `--bridge-twist` is exclusive to bridging. `--bridge-segments N`,
`--tile-size T` and `--bridge-open` (open chains; no twist) add the options above,
and `--operation bridge-faces --faces …` bridges two face regions with the same
segments, twist and tile size. Dry-run and output
protection follow filling's rules and exit codes. Existing outputs require
`--overwrite`; explicitly saving back to the loaded editable source is supported
through its ordinary fingerprint check. Native exports protect their inputs.

Weld by Distance considers selected vertices and the endpoints/corners of selected
edges/faces. It uses the lowest-index compatible vertex as a fixed anchor and
keeps that anchor's positions, UVs, and normals. Every frame must satisfy the
distance; nearby chains cannot pull a vertex farther from its anchor. Zero means
exact positions; nonzero distances range from 0.000001 to 1,000,000 model units.
Preserve Seams is enabled by default and requires matching UVs and normals in
every frame. Turning it off explicitly permits those attributes to merge.
Welding removes faces whose indices collapse and compacts unused vertices. It
rejects removing every face, new duplicate faces, new nonmanifold edges or
inconsistent shared-edge winding, and geometric collapse in any pose. It does
not repair existing topology; use the Health inspector to inspect it. Dense searches
stop after 4,194,304 candidate/frame comparisons with an actionable error.

The **Health** inspector scans the active surface on the document worker, with
progress and Cancel. Choose a finding category and **Select Findings** to show
its indexed faces, vertices or edges in the component table and previews.
Counts distinguish duplicate faces, unused vertices, disconnected vertex fans,
inconsistent shared-edge winding, nonmanifold edges and boundary edges. A face
component connects through indexed edges; point-only contact does not join it.
Coincident UV and normal seam copies stay distinct. Boundaries are informational:
open props and split seams need not be closed. Reports become stale after edits
or a surface change and require another inspection.

Repairs cover the **entire active surface in every pose**, independent of the
current component selection. Each repair commits one undo step and remaps the
selection, source seam marks and recovery data:

- **Remove Duplicate Faces** keeps the lowest face index for each set of three
  vertex indices, regardless of winding. Review deliberately two-sided copies
  before applying it. Other unused vertices remain until explicitly removed.
- **Remove Unused Vertices** removes only samples referenced by no face, retaining
  the exact UVs, positions and normals of surviving vertices in every pose.
- **Split Disconnected Fans** gives each face fan touching only at a vertex its
  own vertex copy. The fan with the lowest face index retains the original;
  selected vertices expand to their surviving copies. No point moves.
- **Split Nonmanifold Edges** separates connections where more than two faces
  share an indexed edge. At its endpoints, face corners remain connected through
  existing two-face edges; disconnected groups receive exact vertex copies.
  The group with the lowest face index retains the original index. This keeps
  a coherent shell together when an extra fin touches its edge, without choosing
  face pairs by angle or changing the choice across poses. Every face and its
  winding, UVs and normals stay intact. Selected endpoints and edges expand to
  their actual copies, and seam marks follow face corners. Disconnected fans at
  vertices away from branching edges stay untouched. Splitting can create open
  boundaries; it does not choose which faces to delete, make a closed solid,
  orient faces, or repair geometric intersections. Welding copies together can
  restore the original problem. Inspect the result before continuing authoring
  or native export, and retain the editable source alongside game derivatives.
- **Orient Faces** makes shared-edge winding consistent, keeping each connected
  component's lowest-index face as the orientation seed. It does not infer
  outside direction or change authored normals. Use Flip Faces for the opposite
  orientation and Recalculate Normals when desired, or
  [Recalculate Outside](MODEL_TOOLS.md#recalculate-outside), which works across UV
  seams and decides which side is out. Duplicate faces, branching
  edges and nonorientable components must be resolved before orientation succeeds.

Repairs preserve materials, tags and all animated attributes. Storage limits,
invalid results or cancellation leave the entire candidate uncommitted. There
is no automatic closure of all boundaries. Repair Import can prepare specific
index/collapse/normal repairs before admission, as described above. Use Fill Boundary Loops for explicitly chosen holes; its
intersection checks cover only the proposed caps on the active surface. Inspect
and manually select the intended faces for deletion or detachment in other
workflows; topology health is not a watertightness or collision certificate.

`model topology <source> --surface N --json` retains its edge/incident-face list
and adds `health`: duplicate-face groups, unused vertex indices, disconnected
fans with face groups, boundary/nonmanifold/winding edge pairs, and the face
component count. Inspection succeeds even when findings exist. `model edit`
accepts `--operation remove-duplicate-faces|remove-unused-vertices|split-disconnected-fans|split-nonmanifold-edges|orient-faces`
with the usual output, dry-run and overwrite protections. These surface repairs
reject component selectors and a single-frame scope to avoid ambiguous intent.
The default surface is 0 and scope is all frames. An unrepairable candidate
returns 4; invalid arguments return 2 and output/write failures return 1.
Use separate outputs to review successive repairs.

**Health > Geometry intersections > Inspect Intersections** scans geometric
face crossings and coplanar area overlaps within and between every surface.
Choose **All poses** (default) or **Current pose**. Each finding identifies one
stored pose, both surface and face indices, and its contact type. Indices are
zero-based; surface names appear in the detail. **Show First Face** and
**Show Second Face** pause playback, show that pose and select the exact face
for ordinary transforms, deletion, detachment or other authoring. Findings
are review information: intentionally overlapping model parts can be valid.
Inspection itself changes no geometry, selection, source, undo or recovery.

Reports use the current document revision. Geometry edits invalidate them;
changing the displayed pose also invalidates a Current pose report. Selection
and camera changes do not invalidate an All poses report. Scanning runs on the
document worker with progress and Cancel. Failure or cancellation preserves
the last complete report and source. Findings are formatted on demand, avoiding
a widget for every pair. The report is session state, with no new source schema
or setup preference. Inspect again after repair and before export or package
handoff; native export and level placement remain explicit operations.

The shared contact predicate also validates boundary fills and bridges. It
reports a positive-length contact entering either triangle's interior and
positive coplanar overlap area, including opposite winding and separate seam
indices. Shared geometric boundary segments and isolated point contacts are
allowed. Bounds and a spatial hierarchy skip separated faces; every requested
stored pose is checked independently. Motion between poses, enclosed solids
with no surface crossing, point-only contacts, and collision-volume behavior
are outside this scan. Floating-point predicates use scale-relative tolerances,
so the report is not an exact geometric or watertightness certificate.

An inspection is bounded to 4,194,304 face poses, 67,108,864 candidate face pairs,
268,435,456 spatial-node visits and 65,536 findings. A finding is one pair in one
pose; a persistent overlap can appear in several poses. Exceeding a limit
fails explicitly without adopting a partial report. Choose one pose, restrict
the CLI surface scope, or reduce the geometry when the corresponding workload
limit is reached. These diagnostic limits supplement normal document limits.

`model intersections <source> [--frame all|N] [--surface all|N] --json` uses the
same service; both selectors default to `all`. A surface filter includes every
pair involving that surface, including pairs with another surface. JSON retains
exact `firstSurface`, `firstFace`, `secondSurface`, `secondFace`, `frame` and
`kind` (`crossing` or `coplanar-overlap`) per finding, plus `complete`,
`framesScanned`, `facePoses`, `candidatePairs` and `nodeChecks`. Scope values of
`-1` in the report mean all. Findings do not make a completed inspection fail.
Usage errors return 2, read errors 1, invalid sources or exhausted scan limits 4,
and complete reports 0. Positional and `--input` sources, spaced and inline
selector forms work; duplicate, unknown and write options are rejected.

The Surface inspector edits ordered material slots and the selected preview binding, transforms
selected UVs, or projects them onto XY, XZ, or YZ. UV projection uses model units;
a scale of `0.015625` maps 64 units to one tile. Face UV operations split corners
shared with unselected faces, preserving the latter's mapping in every frame.
Explicitly selected vertices or edge endpoints take precedence over this
face-local isolation and update all faces using those indices.
The UV tab supports the same face, vertex, and indexed-edge selection. **Pick
Islands** changes face picking to select a complete chart; Control-click toggles
the chart. **Select Islands** expands the current components to all touched
charts and changes the table to Faces. Islands connect through shared indexed
edges; marked seams, split indices, boundaries, and nonmanifold edges stop that
connection. Point-only contact does not join charts. A seam must cut all paths
between regions to separate them; marking a single edge on a closed surface
does not necessarily create another island.

In Surface, **Mark UV Seams** and **Clear UV Seams** edit selected edges. Dotted
lines show marked seams, dashed lines show selected edges, and hatching shows
selected faces. Ordinary wires draw first, seams above them, selected edges
above seams, and selected square markers last. Selected markers remain visible
at coincident UV corners. Hatching covers the union of selected faces once,
including reversed or overlapping UV faces; unselected holes stay clear.
**Detach UV Faces** splits selected faces from unselected
neighbours without moving UVs, poses, or normals. Clearing marks does not weld
already split indices; **Weld UVs** does (see [UV operators](#uv-operators)). These operations share document undo, source saves, and
recovery. Splits, subdivision, duplication, deletion, and welding remap marks.

Middle-drag or the arrow keys pan the UV view (Shift+arrows in 4 px steps),
the wheel zooms around the pointer and + and - zoom about the centre, **F**
frames the selection, and **Home** frames all UVs. Toolbar actions provide both framing
commands. The texture repeats beyond the unit tile and retains its aspect ratio.
Drag the centre square with **Move** enabled to preview a UV offset; release
validates one undo step. Escape, focus loss, resize, and selection/source changes
cancel it. Numeric UV Offset is the keyboard alternative. **Snap UV Offset**
rounds either offset to multiples of UV Grid, where one unit is one texture tile.
It starts disabled with a step of 0.125. Half-step ties round away from zero.

UV preparation and drawing stay on the cancellable preview worker. The image
has a 4,194,304-pixel ceiling, including extreme aspect ratios. Selection fills
cancel exactly shared internal borders and simplify exactly collinear contour
segments. The separate wire and pick geometry retains every indexed edge and
face. Wires use the studio's antialiased 2D line painter (`app/wire_lines`); opaque tile reuse skips
only pixels already proven unchanged by another stroke of the same color.
This changes neither mesh data nor GUI/CLI authoring, history, recovery or export.

**UV Pivot** chooses the origin (default), selection bounding-box centre, or
custom U/V coordinates. Scale and rotation act around this pivot before adding
the offset. Projection calculates the pivot in projected model coordinates.
The selection centre covers all selected UVs together. **Individual Islands**
instead scales and rotates each selected chart around its own bounding-box
centre, then adds the same snapped offset. Select complete islands first using
Pick Islands or Select Islands. Partial islands and mixed vertex/edge selections
are rejected with an actionable message; the operation never silently expands
the selection. Projection calculates each chart's centre in projected coordinates
from the displayed pose. Negative UV scales mirror the mapping without changing
mesh winding.

Independent transforms split vertex indices shared across selected islands or
with unselected faces, including marked seams and point-only contacts. Every
pose's positions and authored normals are copied exactly. Unselected UVs, unused
vertices, materials, tags and other surfaces stay intact. The complete edit
checks global vertex/animation storage capacity and commits one undo step;
cancellation or invalid coordinates leave the source and selection unchanged.
Source saves, recovery, native export and package/level handoff retain these
resolved splits through the existing document services. Pivot choice is an
editor operation setting; it does not change the source schema. Dragging the
move handle still uses the ordinary face/component offset operation.

**Unwrap and Pack Faces** generates charts from selected faces in the displayed
animation pose, respecting marked seams and existing indexed splits. It can add
cuts to flatten curved surfaces; isolated interior seam tips may need adjacent
cuts. For islands bounded by your seams alone, use the conformal method
([Conformal unwrap](#conformal-unwrap)). Positions and normals are copied exactly across every animation pose when
corners split. **Pack Selected UVs** keeps existing island shapes, orientation and
relative UV scale while arranging them in one tile. Select Islands first to pack
whole islands. These actions require a face selection and commit one undo step.

**Atlas Width** defaults to 512 pixels. **Same as width** keeps **Atlas Height**
equal to it by default; turn this off for a rectangular texture. Both dimensions
accept 32–4096 pixels, including non-power-of-two sizes such as 320×200. Match the
intended material image: packing preserves flattened chart proportions in
texture pixels, with a common density target for unwrapped charts. Repacking
preserves existing orientation, shape and relative UV scale for those dimensions.
Packing uses independent axis limits
inside xatlas, rather than stretching a square result. A bounded density search
fits one atlas; it does not guarantee optimal occupancy.

**Atlas Padding** defaults to 4 pixels, accepts 0–64, and must remain below one
eighth of the smaller dimension. It reserves space around charts and the atlas
border, with bilinear filtering space included. UVs remain normalized; no image
is created, resized or repainted and material assignments stay intact. Atlas
dimensions are session operation controls, not saved model metadata. Set MD2
skin dimensions separately when exporting; MDL skins retain their actual image
dimensions. With Unwrap and Pack Faces or Pack Selected UVs, unselected UVs stay
fixed and may overlap the selected atlas.

**Pack Around Unselected** packs complete selected islands into remaining space.
Use Select Islands first. Unselected faces on the active surface stay fixed, as
do faces on other surfaces sharing any nonempty material slot. Slot paths match
case-insensitively with slash normalization, including alternate slots. Shader
aliases or different paths resolving to the same image are not inferred; review
those bindings before packing. Other materials do not occupy this atlas.

**Fixed-region packing** offers **Fit uniformly** (default), which finds one
shared scale for the moving islands, and **Keep current UV scale**, which keeps
their texel density and refuses if they do not fit. Both preserve island shape,
orientation and relative density. Atlas dimensions and padding apply. Fixed UVs
must lie within the 0–1 tile; repeating or multi-tile regions are refused.
Existing overlap between fixed regions is allowed and remains untouched.
Selected islands must have noncollapsed, nonoverlapping faces internally.

Packing uses conservative texel masks and a deterministic bounded search, so
it can leave unused space and may refuse a layout that a different arrangement
could fit. It does not rotate islands (Pack Selected UVs can; see
[UV operators](#uv-operators)). The raster workspace is preflighted
against the allocation budget (at most 6 MiB for three 4096-square bitmaps), and
raster/search work stops at 250 million units. Mesh/topology storage and overlap
verification retain their existing document limits. Progress and Cancel use the
normal document worker. Failure leaves the model, selection and history intact;
success is one undo step, preserving all pose positions/normals and remapping
seams if shared corners split. Save, recovery, native export and package/level
handoffs use the resulting ordinary UVs. Images are not repainted by packing;
**Transfer Skin…** repaints them afterwards ([skin transfer](#uv-layouts-and-skin-transfer)).
Pins are per operation (a conformal unwrap's selected vertices), not stored in
the source; persistent per-corner pins and multi-tile packing remain integration
work.

The [xatlas service](DEPENDENCIES.md#xatlas) behind Unwrap and Pack Faces and Pack
Selected UVs runs offline on the document worker with progress and Cancel.
It retains indexed boundaries, preserves chart
shape during packing, caps library allocation at 256 MiB and validates generated
faces before adoption. Degenerate or internally overlapping islands, excessive
corner splits, memory exhaustion and cancelled work leave the source unchanged.
Overlap verification stops after eight million broad-phase comparisons with a
message to reduce the selection. Texture-painting and package handoffs continue
to use the document's material paths and normal export/staging services.

### UV health

UV health finds what a skin layout gets wrong before an export or the game shows
it. It reads the model and never edits it. For one surface it measures, against
a reference pose and the skin's original size:

- **Stretch**: for each face, the singular values σ1 ≥ σ2 of the map from its
  reference-pose triangle to texels, against its island's density ρ (the square
  root of the island's texel area over its model area). Stretch is
  `max(σ1/ρ, ρ/σ2)`: 1 is an exact isometry up to the island's own scale, and
  2 means texels twice as long, or half as long, as the island average. Faces
  over the stretch limit (default 1.5) are stretched. Each island also reports
  its largest angle distortion `σ1/σ2` and area ratios `σ1σ2/ρ²`.
- **Flipped** faces wind against the rest of their island in UV space: a fold,
  or a face wound backwards in 3D. An island that mostly winds backwards is
  **mirrored**, often deliberately, and its faces are not counted as flipped.
- **Overlapping** faces share UV area with another face of the same winding.
  Faces that share area only with the faces of a mirrored island are reported as
  **stacked mirror halves** instead: the usual way symmetrical idTech models
  save skin space. Shared edges and corners never count. The sweep is the one
  packing refuses with; it stops after 50 million bounding-box tests and says so.
- **Outside the tile**: faces with a corner outside 0–1, and those corners. MDL
  and MD2 exports refuse them.
- **Collapsed** faces have coincident UVs or no area in the reference pose; they
  are left out of the other measurements.
- **Texel-centre error**: the largest distance, in texels, from a used corner to
  the texel centre the MDL and MD2 writers round it to.
- **Native vertices**: what the MDL writer stores after pairing onseam corners
  (and draws, with seam copies), the positions and drawn position/texel pairs the
  MD2 writer stores, and MD3's one vertex per UV corner, beside each format's
  default delivery-target limit. MDL needs MDL settings, one surface and UVs in
  the tile; MD2 one surface and UVs in the tile.
- **Flood fill**: GLQuake-style MDL loading flood-fills the colour connected to
  the first skin texel (see [Quake MDL](#quake-mdl)). For an MDL source, health
  measures that 4-connected region in the first skin's indices and counts the
  texels the UVs use inside it. A first texel of index 0 or 255 is not filled.

In the UV view, **UV problem overlay** shades one kind at a time: dotted faces
are stretched, cross-hatched faces overlap, horizontally hatched faces are
flipped and vertically hatched faces leave the dashed 0–1 tile. A legend in the
view's status chip, and in its accessible description, names the pattern and
counts the faces, so the overlay never relies on colour. **UV stretch limit**
applies to the stretch overlay. Health is measured on the view's render worker
against the displayed pose and the displayed material's original size (else
the MDL or MD2 skin size), and is replaced when the layout, pose or limit
changes. **Select Shown Problems**, and **UV → Select Overlapping UVs**,
**Select Flipped UVs**, **Select Stretched UVs** and **Select UVs Outside the
Tile**, select the affected faces on the document worker without changing the
model or its history. **Check UV Health** (UV toolbar and UV menu) reports every
count, the texel-centre error, the native vertex costs and the flood-fill hazard
in the status line.

`model uv --health` reports the same measurements; `--fail-on` exits 4 when a
listed problem is present, for automation. See [CLI](#cli).

### UV operators

Each operator is one undo step through the document service, so the CLI
(`model edit --operation uv-weld|uv-stitch|uv-align|uv-snap-texels|uv-pin|uv-unpin`),
recovery and saves share it. Settings sit in the Surface panel's UV controls;
the commands are also in the **UV** menu and can take keys in **Controls**.
**Adjust Last Operation** (F9 in the Blender profile) changes the last one's
settings and replays it in place: the weld distance, the alignment, the snap
grid (texel centres or corners, and a grid size where 0 keeps the skin's), and
for **Quake Front/Back Skin Layout** the facing axis.

- **Weld UVs** joins the selected corners with their split copies: corners whose
  positions and normals match bit for bit in every pose, with the same topology
  identity and skin influences, and whose UVs lie within **Weld Distance** (zero
  by default) of the corner they join. Joined corners take their mean UV and the
  copies are removed, so Weld exactly undoes **Detach UV Faces**, seam marks
  included. Faces that would collapse or duplicate are refused.
- **Stitch UVs** works on boundary edges of UV seams in edge selection: it
  finds each edge's split copy on another island and joins every pair of
  islands the selected edges connect in one run. In each group of connected
  islands the largest stays put (the lowest-numbered on a tie); the others are
  placed breadth first, each turned and moved rigidly (an orthogonal Procrustes
  fit of its seam corners onto every island already placed that it shares a
  seam with; never a reflection or a scale). The seam corners then snap
  together, those that match in every pose weld, and the seam marks it joined
  are cleared. Islands joined in a loop meet at the corners of the last seam
  as well, which may bend those faces slightly. A mirrored island anywhere in a
  group refuses the stitch; the status line says how many islands joined.
- **Pin UVs** and **Unpin UVs** mark the selected corners (vertices, edge ends or
  face corners) for a conformal unwrap. Pins are drawn in the UV view as a red
  diamond with a white cross, distinct from selection by shape, and are saved
  with the model (editable source version 17); see Conformal unwrap.
- **Align UVs** lines the selected corners up at the lowest, middle or highest U
  or V, or **Straighten** puts them on the line between the two corners farthest
  apart along their principal direction. Faces sharing those corners follow.
- **Snap UVs to Texels** moves the selected corners to texel centres (where the
  MDL and MD2 writers round UVs, so the export's UV error becomes zero) or texel
  corners, on the MDL skin size for an MDL source, else the MD2 skin size.
  `--uv-snap-size` chooses another grid on the command line.
- **Turn islands when packing** lets **Pack Selected UVs** (and a packed
  conformal unwrap) also try every island a quarter turn round, with its long
  side along U and then along V, keeping whichever fits densest. xatlas's own
  chart rotation transposes charts, which mirrors them, so it stays off: the
  studio turns islands itself before packing and refuses any result whose UV
  winding changed.
- **Pack with surfaces sharing this material** packs every face of the other
  surfaces bound to the same material slot (case-insensitive, slash-normalised
  paths, the rule Pack Around Unselected uses) into the same atlas as the
  selected faces, so no island overlaps another across the shared skin. Each
  surface's corners split as a single-surface pack splits them.

In the UV view, the profile's **Scale** and **Rotate** keys (S and R in the
studio and Blender profiles) start a modal transform of the selection about its
centre: move the pointer, or type a value, then Enter or a click applies one
undo step and Escape or a right click cancels. X or U and Y or V limit a scale
to one axis; Control snaps scale to 0.1 and rotation to 15 degrees. The live
value is in the status line and the view's accessible description.

### Conformal unwrap

**Unwrap Method → Conformal (seams only)** in the UV controls, or **UV → Unwrap
(Seams Only)**, flattens each island the selected faces form with least squares
conformal maps (Lévy, Petitjean, Ray and Maillot, SIGGRAPH 2002): one chart per
region bounded by marked seams, split UV corners and mesh boundaries, and no
other cut. Each triangle contributes its two Cauchy-Riemann residuals in its
own reference-pose frame, weighted by the inverse square root of its area, and a
Jacobi-scaled conjugate-gradient least-squares solve in double precision finds
the map, at most 20,000 iterations per island, checking for Cancel throughout.

Unpinned islands are pinned at their two boundary corners farthest apart and
scaled to their model area, so density is uniform. Corners pinned with **Pin
UVs**, and in vertex selection the selected vertices too, are pins: every
island with two or more pins keeps them at their current UVs exactly (one pin
alone is ignored), as Blender's pins do.

Pins (`ModelSurface::uvPins`, core/model_uv_pins.h) are saved in the editable
source as each surface's ascending `uvPins` corner indices; a source with pins
is version 17, and one without stays at the version its other content needs.
They follow their corners through edits: UV moves, packing and unwraps keep
corner indices, and a corner an unwrap or packer splits passes its pin to the
copy; compaction, Weld UVs and Stitch UVs remap pins with the corners; any
other edit that renumbers corners keeps a pin on each corner whose
reference-pose position and UV are unchanged, so a corner the edit removed or
rebuilt loses its pin.
**Pack after a conformal unwrap** (on by default) packs the islands with the
atlas settings, keeping their shapes, orientation and relative density;
otherwise they lie in a row at one density inside the tile. Islands held by two
or more pins are never packed (as in Blender): they stay where their pins put
them, and the packed islands may overlap them, so follow with **Pack Around
Unselected** when they share the tile. A closed island
(no boundary) is refused with its faces named so a seam can be added, as is an
island that folds over or overlaps itself when flattened. Every pose, normal,
seam mark and skin influence survives corner splits, and failure or Cancel
changes nothing.

`model edit --operation uv-unwrap --uv-method conformal` runs the same unwrap;
`--uv-pins` lists extra pinned vertices for that run, `--no-pack` keeps the
row, and JSON adds an `unwrap` object with each island's faces, iterations,
mean and largest angle distortion (σ1/σ2) and area-ratio range.
`model edit --operation uv-pin|uv-unpin` stores or removes pins, and `model uv
--json` lists a surface's pins.

### UV layouts and skin transfer

**Export UV Layout…** (UV toolbar and UV menu) draws a skin template to paint
over: the active surface, the surfaces sharing its material, or all surfaces, at
the displayed material's original size or the MDL or MD2 skin size (1 to 4096
pixels per side). Lines are crisp single texels unless **Smooth lines** is on;
island boundaries (marked seams and split edges) draw in magenta above the other
edges; islands can be filled with a tint each; faces beyond the tile can be
drawn inside it. The layout renders and encodes as PNG, TGA or PCX (palette
indices, Quake palette or the MDL's) on the document worker with progress and
Cancel, then is saved through the guarded writer or staged in the open package.
`model uv-layout` does the same from the command line.

**Transfer Skin…** repaints a skin after UV or face edits. Each new UV triangle
is rasterised at texel centres and sampled from the old skin. **Match faces**
chooses how a new face finds where it was painted:

- **Automatic** (the default) matches a face by index when it still has the
  same corners in the reference pose, which every UV edit keeps, and finds the
  others by projection.
- **By face** matches by index only; faces only one side has are reported and
  left unpainted.
- **By projection** finds every texel's point on the new surface (in the
  reference pose) and samples the old skin at the nearest point of the old
  surface, through a bounding volume hierarchy of the old faces and the
  closest-point-on-triangle test (Ericson, *Real-Time Collision Detection*,
  2005). Subdivided, poked, decimated, cut or rebuilt faces keep the paint of
  the surface they replaced.

Nearest sampling copies texels and palette indices exactly (islands moved by
whole texels, turned a quarter turn, scaled or mirrored reproduce their
pixels); bilinear blends and maps indexed skins to the nearest palette entry.
Islands are padded outward by up to 64 texels. The "before" surface is the
surface as it was before the first of the UV or face edits made in a row on it;
any other edit (such as moving vertices) ends the chain. An MDL member is
replaced as one undo step; an external skin is staged over its package path or
saved to a new file. The original image is read from the package, not the
downsampled preview. `model skin-transfer` takes the two sources and the old
skin directly, with `--mapping auto|faces|projection` and `--reference-frame`.
The report lists faces found by projection and the farthest any of their
texels lay from the old surface; faces collapsed in either layout are reported
and left unpainted. Geometry the old surface never had takes the paint of its
nearest old face.

### Skin edit round trip

**Edit Skin…** writes the active surface's skin (the displayed material's
original image, or the current MDL member as an indexed image in the model's
palette) as a texture project (`.vtexture`, core/model_skin_roundtrip.h) in the
open project's `.slopstudio/model-skins` folder, or the studio's local data
folder with no project open, and opens it in the Textures workbench. The skin is
the active, editable layer; above it a locked **UV guide** layer at half opacity
holds the surface's UV layout (yellow edges, magenta island boundaries), which
the Layers panel can hide. The Mesh Editor watches the file
(core/document_watch.h): when Textures saves the project, the skin is read back
on the document worker without the guide layer, and the status strip offers
**Apply Skin** and **Dismiss** (also **UV → Apply Skin from Textures**). Apply
replaces an MDL member as one undo step, texels whose colour still matches
their palette entry keeping their index and changed texels mapping to the
nearest palette colour (fullbright entries only for exact matches), or stages an
external skin over its package path (PNG, TGA, JPEG or PCX by the path's
extension) and refreshes the preview. With **Apply Saved Skins Automatically**
(UV toolbar, saved as `model/skinRoundTripAutoApply`) each save is applied at
once. Edit Skin starts from the model's current skin each time; the project
writer keeps the previous file as its backup, and a save not yet applied must be
applied or dismissed first. Exporting or staging from Textures with the guide
layer shown would include it; the round trip never does. For an MDL, **Export
Member…** writes the member as PCX or
indexed PNG with its exact palette indices (`model mdl --operation export-skin`)
and **Replace Member From Image…** brings any image of the skin size back as one
undo step: an image in the model's own palette keeps its indices; other colours
map to the nearest palette entry outside the fullbright range. **Show Material**
opens a surface whose material resolves to a Quake III shader or Doom 3 material
in the Materials workbench, and image materials in Textures. For MD2, the Export
page warns when the resolved PCX skin's size differs from the MD2 skin size.

UV chart analysis and drawing run on a cancellable worker with one active job
and a replaceable pending request. The view reports when it is updating and
waits for the displayed result before accepting picks. Its image is capped at
4,194,304 pixels with uniformly reduced resolution for larger views; paths are
clipped before drawing. No animation poses are copied into the UV worker.

Material mode resolves each surface's selected preview slot (primary by default) from an immutable snapshot of the
open package and its staged edits. Replacement, deletion, package undo, reload,
and palette changes refresh both views without reopening the mesh. Geometry-only
edits reuse the resolved images. Missing or ambiguous images use the checker.
**Show Image** opens the related texture workflow and **Show in Materials** the
shader or material in the Materials workbench.

The open `.mesh.json` is watched through the shared `core/document_watch`
service (role Auxiliary, document id `model-source`): a content fingerprint
taken at open and after every save, file-system notifications as hints and a
one-second poll, skipped while the worker runs. A substantive change (modified,
replaced, removed or recreated, not a touch) shows a notice with **Reload from
Disk**, **Compare** and **Keep Editing**. Keep Editing records the file's
fingerprint so the same content is not reported again; **Save** over the file
then asks for **Save As…**, **Replace Changed File** (which re-inspects the file
and adopts it as the save baseline through `ModelDocument::adoptSourceOnDisk`;
a later change is refused again) or **Cancel**. Design Prop records the SHA-256
of the `.model.json` it opened (`loadModelDesign`) and passes it to
`saveModelDesignBytes`, which refuses an existing file with other content.
Assemble watches its `.assembly.json` and the loose files its parts and skins link
(app/model_assembly_source_watch.cpp): a part rewritten on disk reads the inputs
again, since they are read-only snapshots; a changed assembly file is reported,
and Save still refuses to replace it. **Preview slot** is a transient
per-surface choice; **Assign Material** edits that selected binding. **Manage
Material Slots** reviews additions, replacement, removal, reordering and clearing
as one undoable all-pose edit. See [Material Slots](MODEL_MATERIAL_SLOTS.md) for
limits, embedded MDL handling, export semantics and the matching `model slots` CLI.

Material images load on a separate worker. Their state sits in the Mesh
Editor's status strip in Material shading: a progress bar and Cancel while they
load, and an **Images** menu with Reload Images and per-surface Details. A
newer source or material binding retires older work; Cancel stays cancelled
until Reload Images or a binding change. The shared level
resolver follows Quake III `qer_editorimage`, then the first usable shader-stage
image. These are static images; shader lighting, blending, animation, deformation,
and texture-coordinate effects are not simulated. Unsafe paths, duplicate names,
unreliable shader lookup, and read/decode limits produce diagnostics.

The modeller resolves at most 32 surfaces, reads at most 16 MiB per entry and
64 MiB overall, and retains at most 64 MiB of preview images. Qt image headers
are checked against a 16-megapixel decode limit; previews are downsampled to
1,024 pixels per side. Shader scanning has its own bounded file/count budget.
Cancellation is checked around each bounded read/decode. Reload Images reuses
the current package snapshot; reload the package to accept external edits to base
assets. Imported replacements retain independent bytes; stage the file again to
accept changes to its original. Selected-package exports protect original import
paths even after flattening the plan into a dependency subset.
Relative skin paths use package-relative model provenance only, never arbitrary
filesystem directories.

The Animation inspector duplicates, deletes, and renames frames. Duplicating a
frame carries its attachment tags; insertions and deletions adjust stored clip
ranges. **Animation clips** adds, renames, changes, and deletes saved inclusive
frame ranges. Clips may overlap or contain one pose. New and renamed clip names
must be unique, use 1–128 characters, and have no surrounding spaces or control
characters. Imported duplicate names remain distinguishable by their clip indices.
Deleting a clip retains all its frames. A source supports up to 1,024 clips.

Choose a clip to preview only its range, or **All frames** for the full model.
Stepping wraps within the chosen range; selecting a frame outside it restores
All frames. **Preview FPS** (0.001–1,000) adjusts this session's speed. Selecting
a clip uses its saved FPS when specified. **Saved clip FPS** and **Apply Clip FPS**
retain a rate in the editable source in one undo step; zero means unspecified.
Add Clip also uses that field. FPS edits do not resample geometry or change
native MDL group timing. Native game animation timing needs separate configuration.
Reduced motion
disables automatic playback while retaining explicit frame selection: the
timeline's **Play / Pause** is disabled, with a tooltip that says why and that
Page Up and Page Down still step frames. The **Play or Pause** command keeps
its key and command search entry, and like Space in a view it answers with the
same reason in the status strip and to the screen reader. Every preview in the
modeller's dialogs starts still. Clip editing,
Copy Full Pose and insertion are disabled during playback.

**Smooth preview** starts enabled in the mesh editor and is also session-only.
It blends positions and normal directions between saved poses and uses the same
rigid attachment interpolation as Insert In-between Frames. The last pose blends
back to the first pose **of the selected clip**. Playback follows elapsed time,
so delayed display updates skip ahead instead of slowing the animation. Turn the
option off to inspect discrete stored frames. Pausing or stepping returns to the
current stored pose; smooth playback hides transform handles until paused.
No generated geometry, clip timing or preference is written by this control.

The preview omits collapsed transient triangles and uses geometric face normals
when normal directions cancel. Incompatible attachment poses are hidden between
frames; mismatched surface vertex counts retain the stored surface pose. Text and
accessible status identify surface incompatibilities and, when tags are shown,
attachment incompatibilities. Exact stored poses remain
inspectable. Creating permanent in-between frames still requires full validation
and refuses invalid geometry or ambiguous normals.

**Copy Full Pose** copies positions, normals, frame origin and every attachment
from **Copy from frame** into the displayed frame, across all surfaces. It
retains the destination frame name, UVs, materials, clip ranges and other poses.
The source must be a different existing frame.

**Insert In-between Frames** generates evenly spaced poses between the displayed
frame and its next adjacent frame. Positions and origins blend linearly;
endpoint normals are normalized, blended and normalized again. Rigid attachment
orientations use shortest-arc quaternion interpolation. Reflected attachment
bases retain their handedness when both endpoints agree. Opposite handedness,
cancelling normals, or a collapsed triangle in any generated pose rejects the
entire edit. Original positions, normals and attachment bases remain exact.
All surfaces participate, independently of component selection or Geometry scope.
The operation checks the total-frame and frame-vertex limits before allocation,
runs on the cancellable document worker, and commits one undo step.

Clips containing both endpoint frames expand to include the new poses. A clip
ending at the first endpoint stays unchanged; clips starting at the next frame
or later shift forward. Generated names use a prefix (at most 123 characters)
followed by `_001`, `_002`, and so on. Left empty, the prefix is the name stem
both endpoint frames share (`walk_001`), so MDL, MD2 and MD3 readers keep the
new frames in the clip; without a shared stem it is `blend`. Native export
still enforces its shorter name limits.

**Frame range** moves, duplicates, deletes, reverses and ping-pongs ranges of
frames, keeping tags, collision poses, MDL groups and clip ranges in step, and
**Name Frames From Clips** names frames so clips survive files without a clip
table. See [vertex animation frames](MODEL_VERTEX_ANIMATION.md). Linked parts use the separate
[assembly editor](MODEL_ASSEMBLY.md); game timing configuration remains release work.

### Transform Model

**Mesh > Transform Model** re-orients, rescales or re-origins the whole model,
as idTech delivery expects: models face +X, use Quake units (a player is 56
units tall) and keep their origin at the feet or centre. One edit moves every
part together, so nothing is left behind:

| Part | What happens |
| --- | --- |
| Surfaces | Every position and normal in every pose. A mirror (negative scale) reverses winding on every surface, so faces keep facing out. |
| Attachment tags | Origins move and axes turn in every frame. Axes stay orthonormal: a non-uniform scale keeps the forward and up directions, and a mirror recomputes the left axis so tags stay right-handed. |
| Frames | Each frame's origin, which MD3 measures the frame radius about. |
| Collision boxes | Centre, size and rotation of the box and of every collision pose. A convex hull's points reflect with a mirror, in the volume and in every pose. A rotated box under a non-uniform scale would shear and is refused. |
| Skeleton | Bind joints, every clip frame and its bounds, skeletal tag offsets and the influences' bind offsets, so baking the skeleton again gives the transformed frames. Skeletal models take rotation, a positive uniform scale and translation only; rotating a model whose root joints have animation curves is refused. |
| Clip stacks | A clip's base samples move with its frames. Layer translation keys scale (an override layer on a root joint also moves), fixed constraint targets and IK poles move, a target joint's offset scales and an aim's up direction turns. Rotating a model is refused when an override layer, or an additive layer with translation keys, places a root joint, or when a constraint would solve differently after the turn (IK without a pole bends towards a fixed direction); bake the clip's stack first. |
| Quake MDL | The eye position. |

Bounds and radii are recomputed. The edit always covers every frame, keeps
the selection, and is one undo step; **Adjust Last Operation** changes the
move, rotation, scale and pivot. The commands:

- **Transform Model…**: offset, rotation (degrees, X then Y then Z), scale and
  pivot (the 3D cursor by default) in one dialog. The view previews the result
  as you type, without touching the document or its history; a value the
  edit would refuse is named under the fields, and **Cancel** puts the view
  back.
- **Origin to Bounds Centre**, **Origin to Bounds Bottom (Feet)**, **Origin to
  3D Cursor** and **Origin to Selection** (also in the **Snap** menu) move the
  model so that point lands on the origin; the bounds are measured in the
  displayed pose.
- **Turn Model 90° Left** and **Turn Model 90° Right** turn it about Z, to
  face an import along +X.
- **Scale Model to Height…** scales it uniformly about the origin to a height
  along Z in the displayed pose (56 units by default).

The CLI equivalent is `model edit --operation transform-model` (see
[CLI](#cli)).

### Quake III skin assignments

In **Surface**, **Apply .skin File…** imports a local Quake III surface-to-shader
file. **Apply Package .skin…** selects an exact `.skin` occurrence from the open
staged package. The picker reads metadata only; reading, validation and applying
the assignments use the normal cancellable document worker. A package revision
change invalidates an open picker. **Last Skin Import Details…** shows the last
successful import's before/after material paths, exact package occurrence,
unused bindings and ignored attachment markers. Opening another source clears
this receipt. Reapplying matching assignments reports that no undo step was added.

Every model surface must have a binding before anything changes. Matching follows
Quake III: surface names are lowercase and a final underscore plus one character
is removed from the model's name (`BODY_1` matches `body`). Binding names are
case-insensitive. A single binding may cover several surfaces with the same
engine name. Duplicate binding names are rejected; extra bindings are reported.
Empty `tag_` attachment records are ignored using the original renderer's
case-sensitive substring convention. This operation does not alter attachment
poses. Missing bindings fail instead of assigning a default shader.

The bounded parser accepts ASCII text, quoted names, line/block comments and an
optional UTF-8 BOM. Files must be 1 byte–64 KiB, contain at most 256 records, and
use names and shader paths of at most 63 bytes. Each record requires a comma;
shader paths must be safe package-relative paths with forward slashes. Wildcard
assignments and source-port-specific hiding directives are not interpreted.
Malformed, ambiguous, oversized and cancelled imports leave the source and
history unchanged. Package reads verify the complete entry before applying it.

Applying a skin replaces only each surface's primary material in one undo step.
Alternate material slots, geometry, poses, UVs, normals, tags and collision remain
intact. Material/UV previews refresh through the shared package resolver; ordinary
save, recovery, export, staging and dependency review retain the assigned paths.
This is an explicit authoring import, with no live link to the `.skin` file and
no automatic runtime skin selection in the browser or level view. Export the
modified model and review its materials for the target game. Embedded MDL skins
use the Quake MDL inspector instead.
For a reusable override that preserves the model source, use an
[assembly's linked skin](MODEL_ASSEMBLY.md#linked-skins). Its file or exact package
reference drives preview and bakes through the same parser and material resolver.

The shared CLI accepts local files, archives/folders and saved package drafts:

```sh
slopstudio --cli model skin ./prop.mesh.json --file ./default.skin --output ./prop-skinned.mesh.json --dry-run --json
slopstudio --cli model skin ./prop.mesh.json --package ./assets.sloppackage --entry models/prop/default.skin --output ./prop-skinned.mesh.json --json
```

Use `--entry-index N` for an exact zero-based occurrence; also passing `--entry`
guards its path. JSON includes input byte count/SHA-256, the selected index,
before/after mappings, ignored markers and unused bindings. `--dry-run` validates
the full edit and destination without writing. Existing destinations require
`--overwrite`; package/draft inputs and the skin file are protected. Output is
an editable `.mesh.json`; `model build` creates the native derivative. Exit codes
are 0 for success, 1 for source/package/write failure, 2 for usage or protected
input paths, and 4 for invalid skin data or edits.

### Attachment Tags

Animation > Attachment tags creates, duplicates, renames, and deletes named
attachments across every frame. **Follow Selection** fits a tag to selected
mesh components in every frame, for vertex-animated models (see
[make a tag follow the mesh](MODEL_VERTEX_ANIMATION.md#make-a-tag-follow-the-mesh)). Tags are model-wide; choose **Tags** in the
component table to select one attachment by name. **Show Tags** draws its origin
as a diamond with labelled local X/Y/Z axes through the model. Tag mode keeps
these markers visible. Picking an origin and selecting its table row share the
same selection, undo and recovery state.

Enter a unique name of 1–63 printable ASCII characters without surrounding
spaces. Creation adds an identity orientation at the entered origin in every
pose. **Use Selection Centre** fills that origin from selected mesh components
in the displayed pose before creation. A model supports 16 tags per frame.

**Set Origin**, **Reset Orientation**, **Copy Tag Pose**, numeric transforms and
the move/rotate gizmos use the all/current-frame scope shared with Geometry.
Copying retains the source pose before changing destinations. Geometry's
selection pivot is the displayed tag origin; an all-frame edit uses that same
fixed point in every pose. World-axis movement/angle snapping matches the CLI.
Tags are rigid frames: scale is unavailable, and imported orientation and basis
handedness are preserved until explicitly changed. Rotation applies a delta to
the stored basis without an Euler-angle round trip. Reset Orientation explicitly
aligns the axes with model X/Y/Z. Playback disables the tag pose form.

MD3 export and package/level handoff retain all tag poses. MD2 refuses tagged
models; OBJ frame export reports omitted attachments and records that limitation
in a file comment. Smooth preview blends attachment poses as described above.
The [assembly editor](MODEL_ASSEMBLY.md) consumes these named tags. Original-engine
acceptance and the remaining assembly release work stay on the release gate.

Undo/redo restores mesh data and component selection. History keeps at most
100 steps and at most the **Undo history limit** of memory: 64 MiB unless the
Mesh Editor's setting changes it (`model/historyBudgetMiB`, 16–4,096 MiB). The
limit applies to each open document, including the copies tool dialogs such as
weight painting keep while they stage work. When an edit fills history, the
oldest undo steps go first, and history always keeps the step before the current
one, even when that step alone is over the limit. Redo steps are newer work than
any undo step, so history never discards them: **Undo** and **Redo** only move
through history. History memory excludes the current model, so stepping back from
large steps to a small earlier state can pass the limit by up to one step's size;
the next edit replaces the redo steps and trims again. Lowering **Undo history
limit** applies when the value is committed (Enter, leaving the field or a step
button), discards the oldest undo steps at once and says so; typing a larger
value never trims on the way.

History memory is measured rather than estimated per state
(`core/model_document_memory.h`). Undo states share every array an edit did not
change, through Qt's implicit sharing, so the accounting counts each heap block
once, keyed by its address, however many states hold it, and charges history
only for blocks the current state does not share. A step therefore costs what it
changed: moving vertices in one frame of the 16-frame maximum grid holds that
frame's positions and normals, about 1.7 MiB with their spare capacity, so a
64 MiB limit keeps about 39 such steps where the earlier per-state estimate of
the whole model kept one. A skeletal weight edit that re-bakes every baked frame
holds those frames and the replaced influences. A pose edit on a clip outside the
working set holds only that clip's changed joint matrices. The count covers
positions, normals, triangles, UVs, seams, topology identities, frame and clip
metadata, tags, collision, embedded skins, MDL data, the skeleton (joints, every
clip's joint matrices, bounds and curves), skinning influences, selections and
cached topology indexes, plus each step's own record. It is the memory history
holds beyond the current model, not the process's total. The Mesh Editor shows
the source size, the steps kept and the memory they hold in its recovery row
(the full account is the summary's tooltip and accessible description) and in
the **Undo** and **Redo** tooltips, and says once per document when history
discarded steps, including after **Adjust Last Operation** and a working-set
change. The Animation Curves dialog keeps its 256 newest drafts and
still compares them with the stored curve. Returning to the saved state clears
the modified marker.

Internal revision fingerprints hash each bulk array on its own with SHA-256:
a surface's triangles, its texture coordinates, and every pose's positions and
normals. The identity is the hash of the rest of the source in its packed form
followed by each array's length and digest in model order, so skeletal clips
and influences cost a few strings rather than millions of JSON numbers. A
document keeps the digests of the state it summarised last
(core/model_fingerprint.h). Arrays are shared between states until an edit
writes to them, so an edit hashes only the arrays it replaced: one pose for a
frame-local move, where every pose of the model was hashed before. Arrays that
do need hashing are shared between up to eight threads once they pass 512 KiB
together. Validation follows the same rule: an edit checks the poses and clip
stacks it replaced against the state it started from, which had already passed
(the `validBaseline` argument of `validateEditableModel`), and a document does
not validate its own state again before each edit. Reuse never changes an
answer; `model-edit-reuse-smoke` compares each reused result with a full one.
`model_edit_benchmark [cells] [frames]` prints the cost of the common document
operations for a grid of that size as JSON; its timings describe one machine
and are not test thresholds.
The same pass gives the exact size of the packed source. When that passes the
source limit, the exact readable size is measured too, from the packed size and
the bulk arrays' numbers, without writing the readable source. This avoids building a full JSON geometry tree merely to detect
changes. Source saves, recovery payloads and external-change checks use the
serialised source and file checksums; internal revisions are not
interchangeable with file hashes.

## Sources, Import, And Export

Save writes an atomic `.mesh.json` authoring document. It stores every surface's
triangles, UVs, positions and normals for every frame, material references,
frame names and origins, animation ranges, and attachment tags. Schema identifier
is `slopstudio.mesh`. Numbers are written as the shortest decimal that reads back
as the same float, for example `-8.864461` where earlier versions wrote the
`-8.864460945129395` of the widened double; both forms load the same float, and
readable sources are about half their earlier size. Negative zero is written as
zero, as JSON numbers are.

A source whose readable arrays would pass the 64 MiB limit is written as version
`12`, which declares `"packedArrays": "base64-le32"` and stores its bulk arrays as
one base64 string of little-endian 32-bit values each: every surface's
`triangles`, `uvs`, `uvSeams` and `topologyVertices`, every frame's `positions`
and `normals`, every skeletal clip's `frames` (all of its joint matrices, frame
after frame, twelve floats each), `mins` and `maxs`, and every skinned surface's
`count` and `influences` (the joint index, then the weight, offset and normal
offset as seven floats). Names, joints, tags, curves, collision, skins and
settings stay readable JSON. A version 12 reader accepts either form for each of
these fields; strings in earlier versions, partial items, invalid base64 and
non-finite floats are refused. Packed arrays also store negative zero as zero,
so a source loads the same model whichever form it was written in. A document
that fits keeps its readable form and version below, so ordinary sources stay
easy to compare. Persistent connectivity uses version `11`. A surface may
store `topologyVertices`, one integer per indexed vertex in the range
`0..vertexCount-1`. Equal identities connect only when positions match in
every stored pose. UV and normal copies share an identity; detached regions
and duplicated geometry retain separate identities at coincident positions.
Labels are surface-local; their numeric values have no user-facing meaning.
Absent identities retain legacy position-inferred adjacency. A present array
must be complete and is rejected in versions before 11. Skeleton, curve, MDL,
animation and collision data remain optional according to the source content.
Game-format derivatives generally cannot retain this authoring metadata;
keep the `.mesh.json` source to preserve intentional separation on reopening.

Without explicit connectivity, sources with editable skeletal curves use
version `9` (or `10` for hold-next keys),
which stores nine parent-local channels per joint alongside dense clip samples.
See [animation curves](MODEL_ANIMATION_CURVES.md) for validation and explicit
baking. Sources with a skeleton but no curves use version `8`, which adds a
`skeleton` object: joints with their bind matrices, per-surface skinning, clips
of model-space joint matrices and skeletal tags (see
[skeletons](MODEL_FORMATS.md#skeletons)). Animated collision tracks use version `7`. Otherwise,
sources with a positive saved clip FPS use version `6`, with
optional MDL and collision fields. Clip entries optionally contain a numeric
`framesPerSecond` from 0.001 to 1,000; absence means unspecified. That field is
rejected in older versions. Sources without saved rates, native MDL or collision use version `3`.
Native MDL metadata uses version `4`; sources with collision use version `5`,
with optional retained MDL metadata. See [Collision Authoring](MODEL_COLLISION.md).
Each surface includes `uvSeams`, an array of
unique existing indexed edge pairs in ascending endpoint order. New saves use
model-level `md2SkinSize: [width, height]` in versions 3–12. Versions 1 and 2
remain readable, defaulting to 256 by 256 pixels; version 1 has no seam marks. Older studio
versions may not read the new schema. Geometry bounds and counts are derived on load.
The original game file is not adopted as the authoring save target. Saving back
to a loaded source checks its content fingerprint and refuses external changes;
use Save As or reload explicitly. A failed load or edit leaves the current
document intact. Export does not mark the source as saved.

The shared model file service reads and stages output in cancellable 256 KiB
blocks. It records the reviewed destination's resolved path and SHA-256, then
checks both again immediately before publication. New files use an atomic rename
that cannot replace an existing destination. Existing files use an atomic save
and a lock shared by cooperating model writers. An unrelated application can
still change an existing file after the final check; that narrow filesystem race
is not claimed to be eliminated.

Import, editing, saving, and export run on a document worker. Longer operations
show their phase, progress, and Cancel control. Editing controls and shortcuts
are disabled until the worker returns; the displayed document stays intact on
failure or cancellation. Closing requests cancellation and defers closing until
the worker finishes. Cancellation after a successful file commit remains a
successful save or export. Geometry, validation, editable JSON conversion, and
MDL/MD2/MD3/OBJ writing check cancellation within their loops. Native decoder calls,
Qt JSON parsing/encoding, and PNG codecs check it before and after each bounded
call. Mesh package handoff prepares native bytes on that worker, then validates
the current package destination before staging. Package-plan publication and
parts of the view refresh still need a responsiveness audit at authoring limits.

Sources are limited to 64 MiB, 32 surfaces, 65,536 vertices, 131,072 triangles,
1,024 frames, 1,024 clips, and 1,048,576 total frame vertices. All frames share topology and
UV indices.

The 64 MiB limit applies to the size a source can be saved in: the packed size,
or the readable size when the packed form is over the limit and the readable
one is smaller. Short decimals can beat base64 for whole-number geometry and
near-identity joint matrices, so such a source is saved readable rather than
refused. Every edit projects the size exactly, in the same pass as the revision
fingerprint. The automatic encoding writes readable JSON while it fits, and
tries the other form when the first passes the limit. An edit that would take a source over the limit is refused with its
size and changes nothing, unless it makes a source that is already over the
limit smaller, so a model opened over the limit can be reduced. Such a model
opens with a notice and can be inspected and exported, but saving refuses with
its size and recovery copies pause and say why. Saves, recovery copies,
`model import`, `model edit`, collision outputs, import repairs and editable
assembly bakes write sources through one serialiser, so the CLI and the editor
write the same bytes. `model import` and `model edit` report `source` (`bytes`,
`encoding`, `limitBytes`), and the skeletal writers (`model pose`, `model rig`,
`model skinning`, `model ik`, `model curves`, `model curve-keys`,
`model curve-transfer`, `model weight-paint`, `model weight-transfer` and
`model skin`) report the same object as `outputSource`; the text adds
a line when the source was packed, and so does the Mesh Editor's status line
after a save. A recovery copy whose component selection would not fit
beside a source near the limit keeps the model, the active surface and the named
attachment, collision or joint selection, and leaves the vertex, face, edge and
surface selection out.

At the geometry limits, a realistic vertex-animated grid (fractional positions
across ±4,096 units, unit normals at arbitrary angles, 1,048,576 frame vertices)
saves in 34.7 MiB packed; its readable form would be 71.0 MiB, and 122.2 MiB with
the 17-digit numbers of earlier versions, which could not be saved. A 64-joint
skinned model with 40 clips of 45 frames in its skeleton, 745,472 baked frame
vertices and curves on two clips saves in 33.7 MiB packed (67.2 MiB readable,
117.7 MiB before). `model-source-budget-smoke` measures both, saves, reopens and
recovers them bit-exactly, and covers the refusal. It also checks that the
readable size follows exactly from the packed one for varied numbers, and that
a 360,000-pose skeleton whose packed form passes the limit is measured, edited,
saved and recovered in its readable form.
 Imported UV seams are not welded implicitly. Native models with
decoder errors or warnings cannot be imported as editable sources.
Topology expansion checks vertex and frame-storage limits before appending
poses; this also bounds temporary working geometry. A dense edit may need a
smaller selection even when later compaction would reduce its final vertex count.

MDL, MD2 and MD3 geometry import uses the shared native decoders. MDL retains
every indexed skin member, native frame grouping, cumulative group times, flags,
sync type, eye position and size hint. Every other decoded format imports through
the same decoders. Skeletal models keep their skeleton and are re-baked to at
most 1,024 frames when their animation is longer; see
[Native Model Formats](MODEL_FORMATS.md).

### OBJ polygon interchange

Open `.obj` in the mesh editor, select an OBJ in the package Models browser, or
run `model import prop.obj --output prop.mesh.json`. All routes share the same
bounded decoder. Save the editable source, assign or review package materials,
then export/stage the appropriate game format. Automatic level placement still
uses MD3 and a Quake III map.

Import retains positions, face winding, separate position/UV/normal indices,
hard normal and UV splits, and direct `usemtl` package paths. Object/group/material
combinations become uniquely named surfaces. Concave planar polygons are
triangulated without removing their corners; self-intersecting, repeated-corner,
collapsed and non-planar polygons fail with a line diagnostic. Supplied normals
are normalized and take precedence over smoothing groups. Missing normals use
area-weighted smoothing groups, or one flat normal per polygon when smoothing is
off. Missing UVs start at zero. UV V is converted from OBJ's bottom origin to the
studio's top origin once. No implicit axis, unit, scale, winding or welding
conversion is performed by default; `model import --obj-up y --obj-scale N`
and frame import convert Blender's Y-up, -Z-forward output and scale positions
(see [OBJ import settings](MODEL_VERTEX_ANIMATION.md#obj-import-settings)).

Positive and relative negative indices, UTF-8 names/BOM, comments, CRLF and
backslash continuations are accepted. Faces must reference already-declared
entries and use a consistent index form. Limits are 64 MiB of source, 64 KiB per
logical line, 1,024 corners per polygon, 65,536 entries in each attribute list,
32 surface combinations and the ordinary authoring limits after seam splitting.
Intersection and triangulation work has a shared 16-million-check budget;
triangulate complex source polygons before importing when it is exceeded.
Cancellation is polled inside parsing, triangulation and assembly.

Wavefront `mtllib` material libraries beside a loose OBJ are read: a material
with a diffuse map (`map_Kd`) binds that image, and shading statements with no
idTech equivalent are noted. Without the library file, or inside a package,
`usemtl` names are treated as direct package-relative material references; an
empty assignment clears the material. OBJ export explicitly clears unassigned
surfaces so they cannot inherit a preceding surface's material. Lines, points
and vertices no face uses are dropped with a note (or refused with
`--obj-loose refuse`). Free-form curves/surfaces, vertex colours, non-unit
position weights, 3D UVs, unknown records and external commands fail instead of
being discarded. Empty object/group declarations carry no geometry. One OBJ
holds one pose; an OBJ sequence imports as frames of an existing model (see
[vertex animation frames](MODEL_VERTEX_ANIMATION.md#import-frames-from-other-files)).

The package browser streams and verifies the selected OBJ on a worker, then
resolves each surface's package material independently. Loading, Cancel Preview,
failure and material diagnostics remain visible. A newer selection or package
snapshot retires old work; cancelled/failed models can be selected again to retry.
Ambiguous package paths, oversized payloads, short reads and late checksum
failures cannot produce an editable model. Staged OBJ bytes and textures use the
same immutable package view as other studio surfaces. Native model previews
share this worker, with their frame, skin, palette and tag data preserved.

### Quake MDL

The **Quake MDL** inspector edits native skin slots, members, groups and header
settings. Add Skin accepts opaque 8-bit indexed PNG with all 256 palette entries,
single-plane PCX, Quake LMP/miptextures, WAL or M8. Native mip images contribute
their base level; the complete stored mip chain must validate. The first skin
prepares an ordinary mesh for MDL export. Later skins must match its dimensions and palette exactly; there
is no implicit RGB quantization or palette remapping on import. **Replace Member
From Image…** is the explicit colour route: it maps any image of the skin size
to the model's palette (see [skin edit round trip](#skin-edit-round-trip)).

**Quake Front/Back Skin Layout** (UV menu; `model tool --tool
uv-quake-frontback`) builds the classic Quake skin: the selected faces (all
faces when none are selected) whose corners' stored normals point along the
facing axis (+X, Quake's forward axis, by default) fill the left half of the
skin, seen from in front with +Z up; the others fill the right half with the
same projection, so the back reads mirrored as in id Software's skins. Both
halves share one outline fitted inside a one-texel margin and every corner sits
on a texel centre, so a back corner lies exactly half the skin width to the
right of its front copy and the MDL writer stores the pair once as an onseam
vertex. The skin size is the MDL skin size (else the MD2 skin size), and Quake
needs its width to be a multiple of 4. The status line, and `mdlLayout` in the
CLI's JSON, give the vertices the MDL would store, how many sit on the seam, and
the target's limit. Faces seen edge-on from the axis project to slivers; mark
seams and use a conformal unwrap for those parts instead. Equal RGB colours still retain distinct pixel
indices, including player-colour and fullbright ranges. Index 255 remains opaque.

**Import Package Texture…** reads the current package snapshot, including texture
edits staged by the Texture Editor. Filter paths, select the exact zero-based
entry, then add a skin or replace/append the inspector's selected member. Entry
numbers distinguish repeated WAD names. A changed package invalidates an open
picker; an accepted import copies the chosen snapshot into one model undo step.
It does not save the package or keep a live texture binding.

Embedded image palettes are authoritative. For images using an external palette,
the active palette family selects candidate paths in the package; the first
existing candidate must be unique, readable and valid. Missing candidates use
the model's palette, including its generated-preview status. Corrupt/ambiguous
candidates stop the import instead of falling back. Existing model dimensions
and RGB palette bytes must match exactly. PNG/WAD3 transparency, truncated mips,
unverified streams and cancelled work cannot change source or history. Reads and
decoding run on the normal cancellable document worker with a 64 MiB input limit
and 16 megapixel base-level limit. These rules also apply to the CLI.

Replace Member changes its pixels without changing timing. Append Member adds
the chosen hold duration; promoting a single image assigns that duration to both
images. Apply Member Duration shifts later cumulative end times. Remove Member
retains a timed group of one; Remove Skin removes its slot and shifts later skin
numbers. Source skins allow 256 slots, 256 members per group and 16 megapixels
across all members; native export has narrower limits. Load Palette accepts
exactly 768 RGB bytes and rebuilds previews without changing indices. Loose MDL
imports initially use a generated preview palette; package imports can carry a
resolved palette. The generated/imported distinction stays visible in the source.

Preview Member loads the selected member on a worker and displays it on the
model and UV view. It is session-only and resets when the source or skin selection
changes. Normal material preview uses the first embedded image.

Native preview selects a native frame and skin slot independently. **Stored
timing (software Quake)** loops each group's cumulative intervals; a single native
frame can still have an animated skin. **Original GLQuake timing** uses the first
pose interval uniformly and cycles four skin slots at 10 Hz, ignoring skin times.
Groups shorter than four repeat; longer groups use the last member assigned to
each modulo-four slot. Both modes display exact poses; clip FPS and Smooth
preview are disabled while native timing is active. This samples the published
schedules with bounded double arithmetic, not the original engines' numerical
overflow or rendering effects. Original-engine acceptance remains required.

Preview Native Timing prepares the selected skin's images on a cancellable worker
and starts at Seek time. Play / Pause retains the native time; Seek Time samples
without automatic motion. Reduced motion prevents play but permits seeking.
Entity phase is an explicit 0–1 second offset for random-sync software models;
synchronized models and original GLQuake ignore it. The default phase is zero,
so every preview is reproducible. Native preview does not advance between native
frames; game code controls those transitions. Selecting an ordinary pose/clip or
Use Clip Timing returns to the normal transport. Document changes retire cached
images. Playback, seek and phase never change source, history, recovery or export.
Prepared images total at most 64 MiB, share pixel storage on ticks, and update
both model and UV views through coalesced raster work. The UI seek range is one
day; the CLI sampler also accepts larger finite nonnegative times.

The studio preview does not emulate Quake player-colour translations, indexed
fullbright lighting or model-flag effects. Those indices and flag bits are
preserved for the game; current previews show their palette colours with the
studio's material lighting.

GLQuake-style renderers also flood-fill the colour connected to the top-left
texel of the first skin as background to reduce mipmap halos. If that connected
region includes used UVs, its colours can change in game. Keep background padding
separate from used UV regions and check the target renderer. The studio preserves
every exported index; member and native-timing previews do not emulate this
texture preprocessing. The optional [engine rendering check](MODEL_ENGINE_ACCEPTANCE.md#offscreen-native-rendering)
uses a generated palette/guard texel and a deliberate failing control to expose
the difference. Index 255 is not an authoring transparency option.

Group Range assigns uniform hold durations to an inclusive pose range. Ungroup
Range creates individual native frames. Untouched portions of existing groups
retain their individual durations. Apply Current Pose Duration changes the pose
selected above the viewport. Native groups and game frame numbers are separate
from editor clips. Changing grouping can require updating game code. Duplicating
a grouped pose copies its hold time; deleting removes it. In-betweens inside a
group divide the preceding pose's hold time without extending the group; insertion
between native frames creates single frames. All operations use normal document
validation, undo, recovery and cancellation.

MDL sources use schema 4 for native settings and exact Base64 indexed arrays,
schema 5 with static collision, schema 6 with saved clip FPS, or schema 7 with
animated collision. Sources without these features remain schema 3;
schemas 1–9 continue to open. Preview images
are derived from indices and the source palette. The palette itself is external
to the exported MDL, so game colours depend on the target installation.

Export MDL targets original Quake's renderers by default: one surface, 256
total poses, 1,024 stored vertices, 2,048 triangles, 32 skin slots, no
attachment tags, and 15-character printable ASCII pose names. Skin width must be
divisible by four, height at most 480, and each image at most 307,200 pixels.
QuakeSpasm, FTE and DarkPlaces allow more; choose them as the
[delivery target](MODEL_TARGETS.md) to export to their limits. UVs must stay within
0–1 and round to texel centres. Exact all-pose position/normal duplicates share
storage; compatible half-width UV seams use the native seam bit and per-triangle
front/back flag. Mixed seam directions are split deterministically. Packing
preserves coordinates but does not guarantee a global minimum vertex count.

All poses share one byte-coordinate scale. Export reports maximum position,
normal-angle and UV errors and refuses collapsed or reversed triangles. Bounds and radius
are recomputed; flags, eye position, sync, size hint, groups and indexed images
are retained. Source-only clip metadata and external material paths are reported.
OBJ explicitly reports omitted native data. Stage in Package accepts `.mdl` paths,
typically `progs/name.mdl`; **Stage and Place** places an MDL or MD2 in a Quake
or Quake II map and an MD3 or ASE in a Quake III map (core/level_model_placement.h).
Save the authoring source alongside native derivatives.

MD2 export includes every pose, frame name, and ordered external skin slot,
including repeated paths. **Export > MD2 skin width/height > Apply Skin Size**
changes the dimensions through undo/history and recovery. Imported MD2 dimensions
are retained; new meshes and older source schemas default to 256 by 256. These
settings describe the matching PCX skin; changing them does not resize an image.

The default target is the original Quake II renderers: one surface, 512
frames, 2,048 position/normal vertices, 4,096 triangles, 32 skin slots, and
skins at most 640 by 480 pixels. The Q2PRO [delivery target](MODEL_TARGETS.md)
allows 1,024 frames, 6,144 triangles and 6,144 drawn vertices. Skin paths must be safe package-relative PCX names of at most
63 printable ASCII characters; frame names allow 15. Attachment tags, embedded
images, and multi-surface output are refused. Exact position/normal duplicates
across **every** pose can share XYZ indices while retaining separate UV indices.
No pose-dependent weld or normal averaging occurs.

Each pose uses byte coordinates within its own bounds. Normals select the nearest
of the format's 162 directions. UVs select the nearest skin texel centre, clamping
boundary coordinates 0 and 1 to the first and last texels; UVs outside that tile
are refused because the original software renderer does not wrap them safely.
Software triangles and GL strip commands use the same winding, XYZ indices and
texel coordinates. Every pose is checked for quantization collapse or reversal;
failures identify the face/frame and produce no output. Export/staging diagnostics
report maximum Euclidean position, angular normal, and per-axis UV errors.

MD2 cannot store surface names, explicit frame origins, custom animation ranges,
or seam marks; these remain in the authoring source. The browser infers native
animation groups from frame names. Keep the source alongside game derivatives.
The decoder now samples MD2 UV texel centres consistently with the original GL
convention; existing `.mesh.json` UV values are not migrated or shifted.
Skin-image dimensions and PCX contents still need package/material review; the
writer does not load or convert images. Skin filenames must use the lowercase
`.pcx` suffix understood by the original engine. Editable MD2 import audits GL
strips/fans against the indexed faces and texel coordinates, refusing malformed
or disagreeing streams instead of discarding renderer-specific data. Software-only
files with no GL stream can still be edited; export creates a complete stream.
Source-port-specific limits, optimized output strips, and preservation of differing
GL-only geometry remain open.

MD3 export includes all frames, materials, and tags. It targets the Quake III
renderer's working limits of 999 vertices and 1,999 triangles per surface
(`RB_CheckOverflow` drops the game at 1,000 and 2,000, and ioquake3 refuses them
at load), rather than the looser nominal file-format limits; see
[delivery targets](MODEL_TARGETS.md). Model coordinates must quantize to
1/64 units within -512 through 511.984375; triangles that collapse at that
precision are rejected in every frame. Frame names must fit 15 printable ASCII
characters and surface, material, and tag names 63. No fields are silently
truncated. Surface names must also remain unique after Quake III lowercases them
and strips a trailing underscore-plus-character. MD3 cannot retain embedded images or explicit clip-range metadata;
the latter stays in the authoring source and is identified in export notes.
The browser infers animation groups from frame names; configure ranges and
timing separately for the target game.

OBJ export writes the selected frame's geometry, UVs, normals, groups, and primary
material assignments. It has no animation, attachment tags, or MTL companion.
Tagged exports report omitted attachments in export notes and an OBJ comment;
export notes also identify omitted animation poses and clips. The editable source retains them.
Names that cannot be represented unambiguously as OBJ tokens are refused.

The package browser's **Export OBJ** and CLI `model export` retain their separate
one-frame geometry interchange contract. The CLI's optional `--material` assigns
one material name to all surfaces; use the editable mesh export above to retain
per-surface assignments. Neither route writes textures or an MTL companion.
Omission notes identify other poses, attachments and native skin data. JSON puts
them in `notes`; raw OBJ stdout stays unchanged, with notes on stderr.

Both browser and CLI now use `core/model_frame_export` and the guarded model
file service. Review precedes serialization; changed destinations, links,
directories and competing writers fail without truncating an existing file.
Explicit overwrite cannot replace a loose model source, the input archive, its
source folder contents, a portable draft or retained staged payload/history
storage. Choose an output outside that storage, then use package staging for
intentional package changes. Output and loose input are bounded to 64 MiB.
Dry run prepares the same result and checks the same protections without creating
files, directories or locks. As with other guarded model saves, a noncooperating
external writer can still race an existing-file replacement after its final check.

Browser export captures the displayed mesh/frame and immutable package reader,
then runs serialization and writing on the existing document worker. Progress
and cancellation remain available; changing selection cannot change the captured
output, and nested exports are blocked. Studio close requests cancellation and
resumes after the worker stops. Cancellation before publication preserves any
existing output; cancellation after a completed commit reports success.

Seam marks are authoring metadata stored only in `.mesh.json` and recovery.
MD2, MD3 and OBJ preserve resolved UV corners and split indices, but do not store
the marks or split geometry merely because an edge is marked. Move or detach
selected faces/islands to create independent UV corners when needed by export.

**Stage in Package** and **Stage and Place** (in the **Model** menu and on the
**Export** page, beside the package path and level origin they use) share the
primitive designer's package/map service. The package-path extension selects the format: MDL, MD2,
MD3, md5mesh, md5anim, IQM or ASE, each checked by `checkModelStageEntry`
(core/model_stage.h). An MD3 stages with its stored detail levels as one package
step; **Stage clips beside an MD5 mesh** and **Stage skins beside an MD3** add
`prepareModelStageExtras` (md5anims of every clip; `name_default.skin` and
`name_<variant>.skin` from `writeModelQ3Skin`) on the same worker. Before
anything is staged, the shell's `reviewModelStageSet` compares each entry with
the package plan (new, replaces a package file, replaces a staged file) and
`inspectModelMaterialDependencies` reviews the materials against the package
view; app/model_stage_review_dialog.h shows both with the export notes, and
staging over existing files needs **Replace existing package files** there. An
editor hosted without a package plan stages directly. Placement goes through the shared service (core/level_model_placement.h): a
Quake III map bakes MD3, ASE, MDC, MD2, OBJ, LWO and FM as `misc_model`, a Quake
map places MDL and MD2 (other formats with a source-port warning) as the class the
loaded definitions use. The shell places through `placeLevelModelEntity` with the
Levels workbench's loaded definitions, prepares the package and the map on
copies, and commits the entity through the guarded level committer (captured
before staging) before adopting the package plan; the new entity is selected.
`ModelDesignContext::mapRevision` changes with every map edit, undo or reload,
and the Mesh Editor and **Design Prop** refuse a placement whose map changed
while the model was prepared, staging nothing. Package replacement remains explicit. Save the editable source,
package plan, and map separately. `model stage` prepares the same sets
(`prepareModelStageSet`: MD3 detail levels, md5mesh clips) with a material review
against the package (`inspectModelMaterialDependencies`) and writes a new package
or draft. Dependency review and compiler handoff follow
[Model Design And Level Handoff](MODEL_DESIGN.md).

## Recovery

Closing the studio during a mesh operation first cancels the operation and waits
for it to finish. The editor then resolves unsaved changes and continues the
studio close. Cancel in the unsaved prompt keeps both open and withdraws that
close request. An in-progress move preview is cancelled before closing.

**Model > Keep Local Recovery Copies** is enabled by default; the status strip
shows the recovery state, and when the preference is off it says so. Every
five seconds the editor
checks for unsaved changes and sends the latest mesh, selection, and frame to a
background writer. Copies live in the application data folder's `model-recovery`
directory, shown by Recover. An explicit settings file keeps them beside that
file. Disabling the preference stops pending writes and retains committed copies.
Save, Discard on close, or undo back to the clean state retires the current copy.

Staged sessions are kept with the copy (core/model_session_draft.h,
app/model_session_drafts.cpp). While **Paint Skin Weights** or **Animation
Curves** is open, the editor keeps a copy of the model it started from, even an
unmodified one, and a background writer (app/model_session_draft_writer.h)
writes the staged work beside it as `<copy id>.weight-paint.vsmeshsession` or
`<copy id>.animation-curves.vsmeshsession`: a one-line JSON header (owner,
base document fingerprint, stroke, sample or key counts, payload SHA-256)
followed by the weight-paint stroke recipe (core/model_weight_stroke_recipe.h,
the format `model weight-paint --stroke-file` reads) or one clip's joint curves.
Closing the dialog removes the sidecar. The chooser lists a copy's sidecars;
restoring the copy offers them for review, and Review restages the strokes, each
as its own undo step, or the curve draft, in the dialog; a sidecar whose base
fingerprint differs from the restored model is refused. A sidecar written by a
build that still hashed the model as one stream is matched against that
earlier fingerprint, so staged work survives the upgrade. Discarding a copy
discards its sidecars, and the retention policy removes sidecars whose copy is
gone once the studio that wrote them has stopped.

Recover lists up to 128 small headers, including time and source provenance.
Restore as Draft verifies the SHA-256 payload and complete mesh before replacing
the editor document. Reading and validation run on a cancellable worker. A
restored document is modified and has no save-path binding; Save asks for a mesh
source destination. The selected recovery copy remains available. Copies owned
by a running studio cannot be discarded in the chooser.

The version-1 `.vsmeshrecovery` envelope contains a header of at most 64 KiB and
an editable JSON payload of at most 64 MiB. Checkpoints replace atomically;
failed or cancelled writes retain the preceding copy. The last completed
checkpoint bounds recovery after an interruption; unsaved work after it may be
lost. Recovery is local and independent of AI connectors, packages, and game files.
Edge selections are stored as canonical endpoint pairs in the payload. Older
version-1 copies without that optional field restore with an empty edge selection.
The optional `tag` selection field stores one existing attachment name without
mesh component indices. Older copies without it retain their component selection.

## CLI

`model animations` reports `framesPerSecond` for each clip (zero means
unspecified). Set it with `model edit --operation set-clip-fps --clip N
--clip-fps 23.976 --output ./timed.mesh.json`; zero clears the rate. `add-clip`
also accepts `--clip-fps`. Positive rates must be 0.001–1,000; repeated or
inapplicable rate options are rejected. Mesh timing changes share validation,
undo and recovery with the GUI and never alter native MDL schedules.

```sh
slopstudio --cli model import ./samples/models/angled-panel.model.json --output ./out/panel.mesh.json --dry-run --json
slopstudio --cli model import ./samples/models/angled-panel.model.json --output ./out/panel.mesh.json
slopstudio --cli model import ./id1/pak0.pak progs/player.mdl --palette quake --output ./out/player.mesh.json --dry-run --json
slopstudio --cli model edit ./out/panel.mesh.json --operation transform --surface 0 --faces all --offset 0,0,8 --output ./out/raised.mesh.json
slopstudio --cli model edit ./out/raised.mesh.json --operation duplicate-frame --frame 0 --name pose02 --output ./out/animated.mesh.json
slopstudio --cli model build ./out/animated.mesh.json --output ./out/panel.md3 --dry-run --json
slopstudio --cli model materials ./out/panel.mesh.json --package ./assets --json
slopstudio --cli model topology ./out/panel.mesh.json --surface 0 --json
slopstudio --cli model edit ./out/animated.mesh.json --operation add-tag --name tag_weapon --tag-origin 0,0,24 --output ./out/tagged.mesh.json
slopstudio --cli model tags ./out/tagged.mesh.json --frame all --json
slopstudio --cli model edit ./out/tagged.mesh.json --operation transform-tag --tag tag_weapon --frame 1 --rotate 0,0,31 --snap-angle 15 --pivot-mode selection --output ./out/posed.mesh.json --dry-run --json
slopstudio --cli model edit ./out/panel.mesh.json --operation transform --faces all --rotate 0,0,31 --snap-angle 15 --scale 1.27,1,1 --snap-scale 0.25 --pivot-mode selection --output ./out/turned.mesh.json --dry-run --json
slopstudio --cli model uv ./out/panel.mesh.json --surface 0 --json
slopstudio --cli model uv ./out/panel.mesh.json --health --texture-size 256x256 --fail-on "overlap,flipped,outside,stretch>2" --json
slopstudio --cli model edit ./out/panel.mesh.json --operation uv-unwrap --faces all --uv-method conformal --uv-allow-rotation --output ./out/conformal.mesh.json --dry-run --json
slopstudio --cli model edit ./out/seamed.mesh.json --operation uv-weld --faces 0,1 --uv-weld-tolerance 0.001 --output ./out/welded.mesh.json
slopstudio --cli model edit ./out/seamed.mesh.json --operation uv-stitch --edges 6:7 --output ./out/stitched.mesh.json
slopstudio --cli model edit ./out/panel.mesh.json --operation uv-align --vertices 0,1,2 --uv-align v-min --output ./out/aligned.mesh.json
slopstudio --cli model edit ./out/panel.mesh.json --operation uv-snap-texels --faces all --uv-snap-size 256x128 --output ./out/snapped.mesh.json
slopstudio --cli model edit ./out/panel.mesh.json --operation uv-pin --vertices 0,3 --output ./out/pinned.mesh.json
slopstudio --cli model edit ./out/panel.mesh.json --operation uv-pack --faces all --uv-allow-rotation --uv-pack-surfaces 1,2 --output ./out/shared.mesh.json
slopstudio --cli model tool ./out/player.mesh.json --tool uv-quake-frontback --axis x --faces all --output ./out/frontback.mesh.json --json
slopstudio --cli model uv-layout ./out/panel.mesh.json --size 256x256 --surfaces material --fill 0.2 --output ./out/panel_uv.png
slopstudio --cli model skin-transfer --from ./out/panel.mesh.json --to ./out/packed.mesh.json --texture ./skins/panel.png --output ./skins/panel_packed.png --json
slopstudio --cli model skin-transfer --from ./out/panel.mesh.json --to ./out/subdivided.mesh.json --texture ./skins/panel.png --output ./skins/panel_subdivided.png --mapping auto --json
slopstudio --cli model mdl ./out/player.mesh.json --operation export-skin --skin 0 --member 0 --output ./skins/player_0.pcx
slopstudio --cli model edit ./out/panel.mesh.json --operation uv-unwrap --faces all --uv-atlas-size 512 --uv-padding 4 --output ./out/atlas.mesh.json --dry-run --json
slopstudio --cli model edit ./out/atlas.mesh.json --operation uv-pack --faces all --uv-atlas-size 512x128 --uv-padding 4 --output ./out/packed.mesh.json
slopstudio --cli model edit ./out/atlas.mesh.json --operation uv-pack-around --faces 0,1 --uv-islands --uv-atlas-size 512x128 --uv-padding 4 --uv-pack-scale preserve --output ./out/around-painted.mesh.json --dry-run --json
slopstudio --cli model edit ./out/panel.mesh.json --operation uv-mark-seams --edges 0:2 --output ./out/seamed.mesh.json
slopstudio --cli model edit ./out/seamed.mesh.json --operation uv-transform --faces 0 --uv-islands --uv-pivot-mode selection --uv-rotation 90 --uv-offset 0.07,0 --uv-grid 0.125 --output ./out/mapped.mesh.json --dry-run --json
slopstudio --cli model edit ./out/seamed.mesh.json --operation uv-transform --faces all --uv-pivot-mode islands --uv-scale 0.75,0.75 --uv-rotation 90 --output ./out/individual.mesh.json --dry-run --json
slopstudio --cli model edit ./out/panel.mesh.json --operation split-edges --edges 0:2 --output ./out/split.mesh.json --dry-run --json
slopstudio --cli model edit ./out/panel.mesh.json --operation weld --vertices all --weld-distance 0.001 --output ./out/welded.mesh.json --dry-run --json
slopstudio --cli model recoveries --json
slopstudio --cli model recover ./copy.vsmeshrecovery --output ./out/recovered.mesh.json --dry-run --json
```

`model import` accepts any model the studio decodes (OBJ, MDL, MD2, MD3, MDC,
MD5 mesh, IQM, ASE, LWO, MDR, MDS, MDM, GLM, FM and KVX), a primitive
`.model.json`, or an existing mesh source. The input is a loose file, or a
package entry named as `<package> <entry>` (or `--package` and `--entry`): an
archive, folder or portable draft is read the way the Mesh Editor reads it, with
the companions inside the package (md5anim, MDX, GLA) and the package's palette,
and the source records the entry path (for example `progs/player.mdl`) as its
`source`. The output may not be written inside that package, folder or draft,
or over a hard link to one of its files. `--palette` chooses the palette family
MDL skins decode with when the package has no palette of its own (a loose MDL
always uses the generated stand-in of that family). JSON adds `input` (the file,
or `package!entry`) and `sourcePath`. `model edit` accepts a mesh source and one operation: `transform`,
`extrude`, `subdivide`, `split-edges`, `weld`, `fill-boundary-loops`, `bridge-boundary-loops`, `bridge-faces`,
`duplicate-faces`, `delete-faces`, `flip-faces`, `normals`,
`remove-duplicate-faces`, `remove-unused-vertices`, `split-disconnected-fans`, `split-nonmanifold-edges`, `orient-faces`,
`uv-transform`, `uv-project`, `uv-mark-seams`, `uv-clear-seams`, `uv-detach`, `uv-unwrap`, `uv-pack`, `uv-pack-around`,
`material`, `md2-skin-size`, `duplicate-frame`, `delete-frame`, `rename-frame`, or
the tag operations below. `--surface` defaults to zero. `--faces` and `--vertices` accept
`all` or comma-separated zero-based indices. Component operations require an
explicit selection. `--frame all|N` defaults to all; frame operations require N.
`--edges` accepts `all` or comma-separated endpoint pairs such as `0:2,2:3`;
either endpoint order is accepted and canonicalized. Split requires edge selection.
Weld uses `--weld-distance` (default 0.001) and preserves seams unless
`--merge-seams` is explicitly supplied. Both operations always span every frame.

Transforms use `--offset x,y,z`, `--rotate x,y,z`, `--scale x,y,z`, and
`--pivot x,y,z`. `--pivot-mode origin|selection|custom` selects the pivot; the CLI
default preserves a custom pivot at 0,0,0. Non-custom modes reject `--pivot`.
For all-frame selection-centred transforms, `--pivot-frame N` selects the pose
whose bounds supply the fixed pivot (default 0). Frame-local transforms use the
edited pose and reject `--pivot-frame`. Optional `--snap-grid N`, `--snap-angle N`,
and `--snap-scale N` use the GUI's translation, degree, and factor snapping rules;
zero disables each step. Positive ranges match the GUI controls above. Pivot and
snap flags require `transform` or `transform-tag`; tags reject scale and scale snapping.
UV operations use `--uv-scale u,v`, `--uv-offset u,v`,
`--uv-rotation degrees`, and `--projection xy|xz|yz`. `--uv-pivot-mode origin|selection|islands`
chooses a pivot; `--uv-pivot u,v` chooses a custom pivot (optionally with
`--uv-pivot-mode custom`). The default is origin. `--uv-grid N` snaps the offset,
with the same zero/off and positive range as translation snapping, in UV units.
Pivot/grid options require `uv-transform` or `uv-project`. `--uv-islands` expands
the selected components to chart faces before a UV transform, projection,
detach, unwrap or pack. Seam marking/clearing requires `--edges`; detaching requires faces or
island expansion. A selected seam edge touches both of its incident islands.
`islands` uses a separate bounding-box pivot for every complete selected chart.
It rejects partial islands and explicit vertex/edge selections unless
`--uv-islands` expands them first. Projection uses `--frame N` (pose 0 for
`all`); splitting copies geometry and authored normals in all poses. Each pivot
mode flag may appear only once; custom coordinates cannot accompany `islands`.
`uv-unwrap`, `uv-pack` and `uv-pack-around` require faces or island expansion. `--uv-atlas-size N`
sets a square atlas; `--uv-atlas-size WIDTHxHEIGHT` sets independent dimensions
(for example, `512x128`). Both forms and `--uv-padding N` use the editor's
dimension/padding defaults and bounds above. Repeated size or padding flags,
malformed dimensions, and padding too large for the shorter axis are rejected.
Unwrap uses `--frame N` as the geometry reference, or pose 0 for `all`; corner
splits always preserve every pose. Existing UV islands are uniformly scaled
and translated by packing. `uv-pack-around` requires complete islands and treats
unselected/shared-material faces as fixed obstacles as described above.
`--uv-pack-scale fit|preserve` chooses uniform fitting or unchanged UV scale for
that operation only, defaults to `fit`, and cannot be repeated. The other two
atlas operations do not treat unselected UVs as obstacles. Images are not
repainted. Atlas-size/padding flags are refused on unrelated operations.
Atlas size, padding and packing scale accept both separated and `--flag=value`
syntax; duplicates are rejected across both forms.
Material assignment uses
`--material path`; frame naming uses `--name`. Authoring write commands support JSON and
dry-run. Existing outputs require `--overwrite`; source fingerprint checks
still apply when editing a loaded source in place. Dry runs now use the complete
document-save preparation: source contents/resolved path, destination rules,
editable validation, serialisation and the 64 MiB byte limit. They recheck the
destination after preparation without creating directories, staging files or
locks, and do not change the document's path, saved fingerprint, dirty state or
undo/redo history. Dry runs do not reserve a destination or test write permissions.
Ordinary source saving remains supported; a different hard-link name for that
source is refused. Protected import/export and auxiliary-input paths recognise
hard links as well as canonical aliases. Save-preparation failures use the
ordinary output-failure status (1 for mesh authoring and build commands);
operation validation still uses 4. Collision keeps its existing failure status 4.
`model build` accepts either
source type, infers MD2/MD3/OBJ from the output extension (or `--format`), and uses
`--frame N` for OBJ. Its JSON reports `authoringSeams` and
`seamMarksExported: false`; text output explains source-only marks when present.
MD2 JSON adds `md2SkinSize`, ordered `skinSlots`, `storedVertices`, `maxPositionError`, `maxUvError`,
`maxNormalAngleDegrees`, and `exportNotes`. `model edit --operation md2-skin-size
--skin-size 320,200` saves target dimensions; integer values from 1 through 8192
can be stored, while MD2 export enforces its narrower renderer limits. The flag
is exclusive to that operation. `model build --dry-run --json` reports export
limits and quantization before writing. Assign a PCX material with `--operation
material --material models/panel/skin.pcx` and review it with `model materials`.
That legacy operation edits only the primary slot. Use `model slots` to author
all external skins in order, including alternates that must also satisfy MD2's
PCX constraints. Preview one alternate with `model materials --surface N
--material-slot N`; preview choices do not change source or export order.

`model animations <source> [--clip N]` lists stored clips by zero-based index,
name, inclusive `firstFrame`/`lastFrame` and `frameCount`. JSON also reports the
model's total `frameCount`. It accepts the same editable/native inputs as
`model topology`, supports text/JSON, and writes nothing. Empty clip lists are
valid. Invalid `--clip` indices return usage error 2.

Animation editing uses the same `model edit` output, dry-run and overwrite rules:

| Operation | Required options | Scope |
| --- | --- | --- |
| `add-clip` | `--name text --first-frame N --last-frame N` | Inclusive range; default `--frame all` |
| `rename-clip` | `--clip N --name text` | Existing clip by index; all-frame scope |
| `set-clip-range` | `--clip N --first-frame N --last-frame N` | Inclusive range; all-frame scope |
| `delete-clip` | `--clip N` | Clip metadata only; all-frame scope |
| `insert-inbetweens` | `--frame N` | Between N and N+1 across every surface/tag |
| `copy-frame-pose` | `--frame N --source-frame M` | Copy M into N across every surface/tag |

Insertion accepts `--insert-count N` (default 1, 1–1022 within total storage
limits) and `--name prefix` (default `blend`). Clip edits reject component and
surface selectors; pose operations also always span all surfaces. Range, clip,
source-frame and insert-count options are restricted to their relevant edits.
Invalid generated geometry or names return validation failure 4 without writing.
Preview speed is not a CLI authoring property. For example:

```sh
slopstudio --cli model animations ./out/animated.mesh.json --json
slopstudio --cli model edit ./out/animated.mesh.json --operation add-clip --name attack --first-frame 0 --last-frame 1 --output ./out/clipped.mesh.json
slopstudio --cli model edit ./out/clipped.mesh.json --operation insert-inbetweens --frame 0 --insert-count 3 --name attack --output ./out/blended.mesh.json --dry-run --json
```

`model recoveries [--directory <folder>]` reports headers, with each copy's
staged `sessions`; `payloadVerified` is false until restoration. `model recover
<copy> --output <new.mesh.json>` verifies the payload and writes a new editable
source; `--strokes-output <strokes.json>` also writes the staged weight strokes
for `model weight-paint --stroke-file`, and `--curves-output <curves.json>` the
staged joint curves for `model curves --operation replace --curves` (exit 3 when
the copy keeps none, 4 when they were staged on another version). It supports dry-run and JSON, and
always protects existing files, the original source, and the recovery copy;
`--overwrite` is rejected. Invalid recovery contents return exit code 4,
destination/read/write failures 1, usage errors 2, and success 0.

`model materials <source> --package <archive-folder-or-draft> [--palette <id>]`
uses the same bounded image resolver as the editor. It accepts editable mesh,
primitive design, OBJ, MDL, MD2, and MD3 sources, and reports each surface's image/shader
paths, dimensions, source layer, warnings, and preview limitations. It supports
text and JSON and writes nothing. Success returns 0, source-read failure 1,
usage errors 2, package-open failure 3, and invalid source or material problems 4.
Choose external slots with `--surface N --material-slot N`, embedded MDL pixels
with `--skin N --member N`, or exact package `.skin` bindings with `--entry`
and/or `--entry-index`. These separate preview modes share **Models > Skin**
and leave authored bindings unchanged. See
[model browser appearances](MODEL_MATERIAL_SLOTS.md#model-browser-appearances)
for reset, palette, cancellation, receipts and export handoff behavior.

`model topology <source> [--surface N]` lists sorted indexed edges and incident
face indices and topology-health findings for one surface, defaulting to zero.
Its JSON `health` field includes the exact finding indices described above. It accepts the same source
formats as `model materials`, supports text/JSON, and writes nothing. Success
returns 0, read failure 1, usage errors 2, and invalid source 4. Use its endpoints
for `model edit --edges`; table row numbers are display order, not edge identifiers.

`model uv <source> [--surface N]` reports islands in deterministic face order,
their face/vertex indices, UV bounds, and marked seam pairs. It has the same
source formats and exit codes as `model topology`, supports text/JSON, and
writes nothing. Disconnected but coincident indexed corners stay separate.

`model uv <source> --health` reports [UV health](#uv-health) instead:
stretched, overlapping, flipped, collapsed and out-of-tile faces (with their
indices), stacked mirror halves, overlapping pairs (the first 1,000), mirrored
islands, per-island stretch, angle distortion and area ratios, the largest
texel-centre error, the native MDL, MD2 and MD3 vertex counts with their limits,
and for an MDL source the flood-fill region. `--texture-size N|WIDTHxHEIGHT`
defaults to the MDL skin size for an MDL source, else the MD2 skin size;
`--reference-frame N` defaults to 0 and `--stretch-limit N` to 1.5.
`--fail-on` takes a comma-separated list of `overlap`, `flipped`, `outside`,
`collapsed`, `stretch>N` (or `stretch=N`, which also sets the limit) and
`flood-fill`, and exits 4 when any is present, still printing the report with
`failOn` and `failed` lists. Quote the list in shells, where `>` redirects.
Usage errors return 2 and an unreadable source 1.

`model edit` runs the [UV operators](#uv-operators) as `uv-weld`
(`--uv-weld-tolerance` 0 to 1, default 0), `uv-stitch` (`--edges`),
`uv-align` (`--uv-align u-min|u-centre|u-max|v-min|v-centre|v-max|straighten`)
and `uv-snap-texels` (`--uv-snap centres|corners`, `--uv-snap-size N|WxH`);
`uv-pin` and `uv-unpin` store or remove pins on the selected corners and take
no UV settings. `uv-unwrap` takes `--uv-method automatic|conformal`; a
conformal unwrap holds the stored pins, also takes `--uv-pins` (vertex indices
pinned for that run) and `--no-pack`, and JSON adds `unwrap`. `model uv --json`
lists each surface's `pins`, and `model inspect --json` counts `uvPins`.
`uv-pack` (and a packed conformal unwrap) takes `--uv-allow-rotation`;
`uv-pack` also takes `--uv-pack-surfaces N,N` for surfaces sharing the active
surface's material. Options of another operation are usage errors (2).

`model tool --tool uv-quake-frontback [--axis x|y|z]` lays out the
[Quake front/back skin](#quake-mdl) and reports `mdlLayout` (skin size,
stored and onseam vertices, UV corners and limit).

`model uv-layout <source> --output layout.png|.tga|.pcx` draws a
[UV layout](#uv-layouts-and-skin-transfer): `--size` (default the MDL or MD2
skin size), `--surface N`, `--surfaces all|material|N,N`, `--background
transparent|white|black`, `--fill 0..1`, `--no-tints`, `--no-seams`,
`--line-width`, `--antialias`, `--wrap` and, for PCX, `--palette`.
`model skin-transfer --from before.mesh.json --to after.mesh.json --texture
old.png|.pcx --output new.png|.tga|.pcx` repaints a skin for changed UVs or
faces with `--mapping auto|faces|projection` (default auto),
`--reference-frame N`, `--surface`, `--size`, `--filter nearest|bilinear`,
`--padding 0..64` and `--no-wrap`; JSON adds `mapping`, and the `transfer`
report lists `projectedFaces` and `maxProjectionDistance`. Both write through the guarded model writer: `--dry-run`
validates, existing outputs need `--overwrite`, and inputs and their aliases are
protected. `model mdl --operation export-skin --skin N --member N --output
member.pcx|png` writes a member with its exact palette indices under the same
rules.

`model tags <source> [--frame all|N] [--tag name]` reports each named origin and
its nine orientation components (three local basis vectors in model coordinates).
It accepts the same inputs as `model topology`, supports text/JSON and writes
nothing. JSON includes `tagCount` per frame, total `frames`, and the filtered
`tags` array. Unknown names and invalid frame indices return usage status 2.

Tag edits use `--operation add-tag|duplicate-tag|rename-tag|delete-tag|set-tag-origin|reset-tag-orientation|transform-tag|copy-tag-pose`.
All except `add-tag` require an existing `--tag name`; mesh component selectors
and scale options are refused. Add/duplicate/rename use `--name` for the new
identity. Identity operations require `--frame all` (the default). `add-tag`
accepts an optional `--tag-origin x,y,z` (default zero) and initial `--rotate x,y,z`.
`set-tag-origin` requires the absolute origin. `copy-tag-pose` requires
`--source-frame N` and copies that pose into the selected all/current-frame scope.
`reset-tag-orientation` explicitly writes identity axes in that scope.
`transform-model` moves the whole model, as [Transform Model](#transform-model)
does: `--offset`, `--rotate` and `--scale` about `--pivot x,y,z` (default
0,0,0), or `--origin bounds-centre|bounds-bottom|point` (with `--at x,y,z`,
and without `--offset`) measured in `--source-frame N` (default 0). It covers
every frame and refuses component selectors and `--frame N` with exit code 2.

```sh
slopstudio --cli model edit ./models/import.mesh.json --operation transform-model --rotate 0,0,90 --scale 2,2,2 --output ./models/facing-x.mesh.json --json
slopstudio --cli model edit ./models/import.mesh.json --operation transform-model --origin bounds-bottom --output ./models/feet.mesh.json --dry-run --json
```

`transform-tag` shares `--offset`, `--rotate`, `--snap-grid`, `--snap-angle`,
`--pivot`, `--pivot-mode` and `--pivot-frame` semantics with mesh transforms;
selection-centred pivots use the tag origin in the reference pose. Dry runs,
guarded source publication, validation and exit statuses match other mesh edits.

### Native MDL CLI

`model mdl <source.mesh.json>` inspects native settings, skin members and group
times in text or JSON. JSON includes a palette SHA-256 rather than image payloads.
Use `--input` instead of the positional source if preferred. Mutations require
`--operation` and `--output <source.mesh.json>`; `--dry-run` validates without
writing, and existing targets require `--overwrite`. Normal guarded source save
and history rules apply.

Read-only timing inspection adds `--time <seconds>`, with optional
`--native-frame N --skin N --timing stored|glquake --sync-phase <seconds>`.
Frame/skin default to zero, timing to `stored`, and phase to zero. The JSON
`sample` gives the zero-based pose/member and each cycle length (zero when no
cycle is used). These options require `--time` and cannot be combined
with mutations, output paths, dry-run or overwrite. For example:

```sh
slopstudio --cli model mdl ./models/prop.mesh.json --time 0.23 --native-frame 0 --skin 0 --timing stored --json
slopstudio --cli model mdl ./models/prop.mesh.json --time 0.23 --timing glquake --json
```

| Operation | Required options | Optional options |
| --- | --- | --- |
| `add-skin` | Skin source (below) | `--name <label>` |
| `replace-member` | `--skin N --member N` and skin source | — |
| `append-member` | `--skin N --duration <seconds>` and skin source | — |
| `remove-skin` | `--skin N` | — |
| `remove-member` | `--skin N --member N` | — |
| `skin-duration` | `--skin N --member N --duration <seconds>` | — |
| `group` | `--first-frame N --last-frame N --duration <seconds>` | — |
| `ungroup` | `--first-frame N --last-frame N` | — |
| `pose-duration` | `--frame N --duration <seconds>` | — |
| `header` | — | `--flags <uint32|0xhex> --sync 0|1 --eye x,y,z --mdl-size <number>` |
| `palette` | `--palette-file <768-byte RGB file>` | — |

Skin sources are mutually exclusive: `--image <file>` accepts indexed PNG, PCX,
LMP, miptexture, WAL or M8; `--package <archive|folder|draft.sloppackage>` requires
exactly one `--entry <unique-path>` or `--entry-index N`. Package indexes match
`package list --json` for that snapshot. Optional `--palette <family>` selects
package palette candidate paths (default `quake`), not a remapping operation.
It applies only to package sources. JSON `skinSource` records path/index, source
byte count/SHA-256, `paletteKind` (`embedded`, `package`, `model`), palette
path/index when applicable, generated status and palette SHA-256. Outputs cannot
replace package/draft inputs, even with `--overwrite`.

```sh
slopstudio --cli model mdl ./models/prop.mesh.json --operation add-skin --package ./textures.sloppackage --entry textures/prop.png --output ./out/prop.mesh.json --dry-run --json
slopstudio --cli model mdl ./models/prop.mesh.json --operation replace-member --skin 0 --member 1 --package ./textures.wad --entry-index 7 --output ./out/prop.mesh.json --json
```

Indices are zero-based; durations range from 0.000001 to 3600 seconds. Header
options change only the supplied values. Repeated, unknown or inapplicable
options are refused. Exit codes are 0 success, 1 read/write failure, 2 argument
errors, and 4 invalid native data. Build the derivative with
`model build <source.mesh.json> --output <name.mdl>`; its JSON reports stored
vertices, skin dimensions/count, native frames, precision errors and format notes.

## Release Status

Professional release acceptance remains open. The [modeller release gate](MODELLER_RELEASE.md)
records outstanding topology/UV, engine, platform, accessibility and performance
work, together with the scope of each accepted milestone. Native Quake III
animation configuration is available through [assemblies](MODEL_ASSEMBLY.md#quake-iii-native-animation).
The software preview uses
per-pixel depth for intersections and picking, retains texture coordinates when
clipping at the near plane, and composites transparent textures in depth order.
Its colour, depth and picking buffers are capped at 8,388,608 pixels;
larger viewports use a uniformly reduced render resolution. A cancellable worker
projects immutable mesh/material snapshots, prepares picking data, and paints
filled or wireframe images. Camera requests coalesce, while model and material
changes retire stale results. Selection and style changes reuse valid projection
data. Rendering state is visible and exposed in the accessible description.
Picks wait until the displayed camera and pose catch up. A conservative spatial
index retains exact continuous coverage, depth and texture-alpha checks; it
does not rebuild the scene for every pointer query. Wireframe remains an
intentional view through the whole mesh, with the same asynchronous completion
contract. Shared surface edges draw once, and selected edges retain a thicker
dashed cue above ordinary wires. Stroke widths scale with display density;
high-visibility themes use thicker strokes. Clipping keeps original selectable
edges distinct from the camera's cut boundary. Attachment markers follow the
displayed snapshot.

`model-viewport-latency-smoke` exercises an original grid with 65,536 vertices,
130,050 distinct triangles and 16 poses (1,048,576 frame vertices). It reports
API-call time, time to a completed image, heartbeat count and maximum event-loop
gap for camera, frame, selection, material, wireframe (including all faces
selected), picking and replacement
operations. `SLOPSTUDIO_MODELLER_MAX_EVENT_GAP_MS` optionally enforces an explicit
machine/build budget; the default reports measurements with a suite watchdog.
`SLOPSTUDIO_MODELLER_MAX_WIREFRAME_MS` optionally limits completed-image time
for wireframe mode changes, orbit and all-face selection on that machine/build.
`model-editor-latency-smoke` uses the same mesh in the real editor with the
studio dark theme and standard density to measure
preparation, component mode changes, Select All, vertex picks and pose refreshes.
It checks stable table rows, compact selection and displayed pose values;
`SLOPSTUDIO_MODELLER_MAX_AUTHORING_GAP_MS` optionally enforces the local UI budget.
`SLOPSTUDIO_MODELLER_TRACE_AUTHORING_EVENTS=1` adds the eight longest GUI event
dispatches taking at least 20 ms per stage, for diagnosis only. Default timing
runs omit that instrumentation.
`model-edit-latency-smoke` times maximum-size edits in core (completion,
cancellation at 0, 50 and 90 per cent of progress, history and working set,
save and recovery copy; `SLOPSTUDIO_MODELLER_FULL_LATENCY=1` adds delete,
extrude, flip and the realistic float and skeletal fixtures) and the editor's
worker path (largest event-loop gap and Cancel latency, optionally bounded by
`SLOPSTUDIO_MODELLER_MAX_EDIT_MS`, `_MAX_CANCEL_MS` and `_MAX_EDIT_GAP_MS`).
Profiling that path showed the stall was not the edit or the document copy
(implicitly shared, under 0.1 ms) but repainting: disabling the editing area
for the work, and enabling it again, repainted every control, the 3D view and
the component table. The editor now disables the area without painting while
the window-modal progress surface blocks input, and paints it once when the
work ends.
Full save/recovery/export and worst-case translucent overlap remain separate
performance gates. See the recorded build and limits in
[Modeller Release](MODELLER_RELEASE.md).

## Quake III Native Animation

Native Quake III player timing can be authored in the linked [assembly workflow](MODEL_ASSEMBLY.md#quake-iii-native-animation). Its `animation.cfg` retains lower/upper frame offsets, loop tails, reverse playback and header metadata alongside the original models; composed bakes require their own frame mapping.

## Native Player Publication

A native lower/upper/head assembly can now use **Player Package…** to review its
models, skin assignments, animation, icon and dependency closure before publishing
a deterministic PK3. All source poses remain in separate MD3s and local assembly
transforms are baked into their native geometry and tags. Mesh edits, materials,
linked skins and staged project assets feed the existing shared services; sources
stay separate. See [native player packages](MODEL_ASSEMBLY.md#native-player-packages).
