#pragma once

// idTech model geometry.
//
// `asset_tools` reads model headers for metadata; this module decodes the
// geometry itself so a model can actually be drawn, exported, and validated
// against the skins it asks for.
//
// Format knowledge comes from public specifications and released id Software
// sources:
// - Quake MDL (IDPO 6): the Quake Specifications, chapter 5
//   (https://www.gamers.org/dEngine/quake/spec/quake-spec34/qkspec_5.htm) and
//   the released Quake source `modelgen.h`.
// - Quake II MD2 (IDP2 8): the released Quake II source `qfiles.h`, and the
//   normal-index table from `anorms.h`.
// - Quake III MD3 (IDP3 15): the released Quake III Arena source `md3.h`.
// - The formats decoded in model_format_*.cpp (MDC, MDR, IQM, MD5, MDS,
//   MDM/MDX, Ghoul 2, Half-Life MDL, Hexen II, Heretic II FM, LightWave, ASE
//   and KVX) name their sources in their own files and in docs/CREDITS.md.
//
// No commercial model, skin, or animation data is embedded here. Vertex normals
// for MDL and MD2 are reconstructed from the published normal table, which is a
// mathematical constant of the format rather than game content.

#include "core/idtech_image.h"
#include "core/model_work.h"

#include <QByteArray>
#include <QImage>
#include <QPair>
#include <QSet>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>
#include <array>

namespace slopstudio {

class PackageArchiveReader;

enum class ModelMeshFormat {
	Unknown,
	QuakeMdl,       // IDPO version 6
	Quake2Md2,      // IDP2 version 8
	Quake3Md3,      // IDP3 version 15
	Mdc,            // IDPC version 2: RTCW / Wolfenstein: Enemy Territory compressed MD3
	Mdr,            // RDM5 version 2: skeletal, ioquake3 and Elite Force
	Iqm,            // INTERQUAKEMODEL version 2: skeletal, ioquake3 and later ports
	WavefrontObj,   // bounded polygonal interchange
	Md5Mesh,        // MD5Version 10 text mesh: Doom 3, Quake 4, Prey, ET: Quake Wars
	Md5Anim,        // MD5Version 10 text animation: a skeleton and one clip, no geometry
	Mds,            // MDSW version 4: RTCW skeletal
	Mdm,            // MDMW version 3: Enemy Territory skeletal mesh (bones in an MDX)
	Mdx,            // MDXW version 2: Enemy Territory bones and frames, no geometry
	Glm,            // 2LGM version 6: Ghoul 2 mesh (Jedi Outcast, Jedi Academy, SoF II)
	Gla,            // 2LGA version 6: Ghoul 2 animation, no geometry
	HalfLifeMdl,    // IDST version 10: GoldSrc studio model
	Hexen2Mdl,      // RAPO version 50: Hexen II mission-pack alias model
	LightWave,      // FORM LWO2 / LWOB: LightWave static models (Doom 3, Quake 4)
	Ase,            // *3DSMAX_ASCIIEXPORT: ASCII scene export (Doom 3, q3map2 misc_model)
	HereticFm,      // Heretic II flexible model (chunked "header" + "frames")
	Kvx,            // Build-engine voxel model, used by ZDoom-family Doom ports
	Gltf,           // glTF 2.0 (.gltf JSON or binary .glb): interchange with skins, animation and morph targets
	Md4,            // IDP4 version 1: Quake III skeletal model
	Tan,            // TAN  version 2: Ritual / UberTools vertex-animated model (FAKK2, MoHAA)
	Skb,            // SKL  versions 3-4: Ritual skeletal mesh (FAKK2, American McGee's Alice)
	Skd,            // SKMD versions 5-6: Ritual skeletal mesh (MoHAA)
	Blwo,           // BRM  108/110: Doom 3 BFG binary LightWave / ASE static render model (.blwo / .base)
	KingpinMdx,     // IDPX version 4: Kingpin: Life of Crime vertex-animated model (.mdx)
	DaikatanaDkm,   // DKMD versions 1-2: Ion Storm Daikatana model (.dkm)
	DarkPlacesDpm,  // DARKPLACESMODEL type 2: DarkPlaces skeletal model (.dpm)
	Bmd5Mesh,       // MD5 binary mesh: Doom 3 BFG Edition (.bmd5mesh)
	Bmd5Anim,       // MD5 binary animation: Doom 3 BFG Edition (.bmd5anim)
	GoldSrcSmd,     // Half-Life / GoldSrc Valve Studiomdl Data (.smd)
	Iqe,            // Inter-Quake Export text format (.iqe)
	MagicaVoxel,    // Ephtracy MagicaVoxel chunked voxel model (.vox)
	DarkPlacesZym,  // ZYMOTICMODEL type 1 big-endian skeletal model (.zym)
	AnachronoxMda,  // Ion Storm Anachronox MDA! model wrapper (.mda)
	Stl,            // 3D Systems Stereolithography binary/ASCII (.stl)
	Ply,            // Stanford Polygon File Format ASCII/binary (.ply)
};

struct ModelVec3 {
	float x = 0.0f;
	float y = 0.0f;
	float z = 0.0f;
};

// ---------------------------------------------------------------------------
// Skeletons
//
// The skeletal formats of idTech3 and idTech4 games (MD5, MDS, MDM/MDX, MDR,
// IQM, Ghoul 2) and GoldSrc studio models all reduce to one representation: a
// joint hierarchy with a model-space bind pose, per-vertex joint influences,
// and clips of model-space joint matrices. Every vertex is the weighted sum of
// its influences, each an offset in its joint's bind space carried by that
// joint's matrix:
//
//     position = sum(weight * (M[joint] * offset))
//
// Formats that store bind-pose vertices with inverse bind matrices (IQM,
// Half-Life, Ghoul 2) are converted on import by expressing each vertex in
// its joint's bind space. Decoders also bake the bind pose and every clip into
// ordinary frames (see core/model_skeleton.h), so the viewport, mesh tools and
// vertex-animation exports (MD3, MD2, MDL) work on skeletal models unchanged,
// and skeletal exports (MD5) read the joints and influences kept here.
// ---------------------------------------------------------------------------

struct ModelQuat {
	float x = 0.0f;
	float y = 0.0f;
	float z = 0.0f;
	float w = 1.0f;
};

// An affine transform, row-major 3x4: rotation and scale in the left 3x3,
// translation in the last column. Points are column vectors: p' = M * p.
struct ModelJointMatrix {
	float m[12] = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f};
};

// How far inverse kinematics may turn a joint (core/model_ik.h): its
// parent-local rotation relative to its bind pose's, as X-then-Y-then-Z Euler
// degrees (the animation curves' convention), each within [minimum, maximum].
// Swing-twist limits instead split that rotation into a twist about the
// joint's own bind axis `twistAxis` (0-2), kept within that axis's bounds, and
// a swing (a rotation vector in degrees across the other two axes), kept
// inside the ellipse those axes' bounds span; their bounds must include zero.
// Editable sources keep enabled limits (mesh version 15).
struct ModelJointLimits {
	bool enabled = false;
	std::array<double, 3> minimum{-180.0, -180.0, -180.0};
	std::array<double, 3> maximum{180.0, 180.0, 180.0};
	bool swingTwist = false;
	int twistAxis = 0;
	bool operator==(const ModelJointLimits&) const = default;
};

struct ModelJoint {
	QString name;
	// An earlier joint, or -1 for a root.
	int parent = -1;
	// The bind pose in model space.
	ModelJointMatrix bind;
	// Format-specific bits kept for round trips (MD5 anim component flags,
	// MDS/MDM bone flags, Ghoul 2 bone flags).
	quint32 flags = 0;
	ModelJointLimits limits{};
};

struct ModelJointInfluence {
	int joint = 0;
	float weight = 0.0f;
	// The vertex position in the joint's bind space.
	ModelVec3 offset;
	// The normal direction in joint bind space. Its length can retain inverse
	// bind scale: skinning blends transformed vectors and normalizes the sum.
	// Zero means no stored normal, so baked normals are rebuilt from faces.
	ModelVec3 normalOffset;
};

// Parallel to a surface's vertices: vertex v's influences are
// influences[first[v]] .. influences[first[v] + count[v] - 1]. Empty for a
// surface that does not follow the skeleton.
struct ModelSurfaceSkinning {
	QVector<int> first;
	QVector<int> count;
	QVector<ModelJointInfluence> influences;
	[[nodiscard]] bool isEmpty() const { return first.isEmpty(); }
};

// An attachment point that follows a joint: MDS/MDM/MDR/Ghoul 2 tags and
// Doom 3 joints used as attachments. Baked into ModelMesh::tags per frame.
struct ModelSkeletalTag {
	QString name;
	int joint = 0;
	// The tag's transform relative to its joint.
	ModelJointMatrix offset;
};

// A game-side frame command on one frame of a clip, numbered from zero within
// the clip: a Doom 3 `frame` command ("sound_body snd_footstep"), a footstep,
// a melee or fire trigger. Editable sources keep them (mesh version 15) and the
// game declarations (core/model_game_declarations.h) write them out.
struct ModelAnimationEvent {
	int frame = 0;
	QString command;
	QStringList args;
	bool operator==(const ModelAnimationEvent&) const = default;
};

// Step holds the left value between keys; StepNext holds the right value.
// Exact key times always return that key's own value, so reversing a step is lossless.
enum class ModelCurveInterpolation { Step, Linear, Cubic, StepNext };
enum class ModelCurveTangent { Auto, Clamped, Free, Flat };
struct ModelPoseCurveKey {
	int frame = 0;
	double value = 0, inSlope = 0, outSlope = 0;
	ModelCurveInterpolation interpolation = ModelCurveInterpolation::Linear;
	ModelCurveTangent tangent = ModelCurveTangent::Clamped;
	bool operator==(const ModelPoseCurveKey &) const = default;
};
// A quaternion rotation key (core/model_rotation_tracks.h): the joint's
// parent-local rotation at `frame` as x, y, z, w. Linear slerps to the next
// key, Cubic follows squad through the neighbouring keys, Step holds this key
// and StepNext the next one.
struct ModelPoseQuatKey {
	int frame = 0;
	std::array<double, 4> value{0.0, 0.0, 0.0, 1.0};
	ModelCurveInterpolation interpolation = ModelCurveInterpolation::Linear;
	bool operator==(const ModelPoseQuatKey &) const = default;
};
struct ModelPoseCurves {
	QString joint;
	// Parent-local tx/ty/tz, rx/ry/rz (degrees, X then Y then Z), sx/sy/sz.
	// All nine channels are present. Samples outside the key range hold endpoints.
	std::array<QVector<ModelPoseCurveKey>, 9> channels;
	// Quaternion rotation keys. When present they hold the joint's rotation
	// and rx, ry and rz each keep one zero key at sample 0, unused (see
	// core/model_rotation_tracks.h). Editable sources keep them (mesh version 15).
	QVector<ModelPoseQuatKey> rotation{};
	bool operator==(const ModelPoseCurves &) const = default;
};
// A persistent constraint of a skeletal clip (core/model_animation_constraints.h),
// evaluated over the clip's base samples into its dense frames.
enum class ModelClipConstraintKind { Ik, Aim, ChildOf, CopyTransform, FootLock };
struct ModelClipConstraint {
	QString name;
	ModelClipConstraintKind kind = ModelClipConstraintKind::Ik;
	// The constrained joint: the IK end joint, the joint that aims, follows,
	// copies or is locked.
	QString joint;
	// Ik and FootLock: the chain's first joint; empty uses the joint's
	// grandparent (two bones).
	QString rootJoint;
	// The joint followed: Ik and Aim aim at it, ChildOf follows it,
	// CopyTransform copies it. Empty uses the fixed `point` (Ik, Aim).
	QString target;
	// Ik and Aim: a fixed model-space target, or an offset in the target
	// joint's space when `target` is set.
	std::array<double, 3> point{};
	// Ik: the pole; Aim: the up direction.
	std::array<double, 3> pole{};
	bool usePole = true;
	// Aim: the joint axis that points at the target, 0-2 for +X, +Y, +Z and
	// 3-5 for -X, -Y, -Z.
	int axis = 0;
	// Inclusive sample range; -1 runs to the clip's last sample.
	int first = 0, last = -1;
	// Blend from the unconstrained pose (0) to the constrained one (1).
	double weight = 1.0;
	bool enabled = true;
	// Ik and FootLock: keep the chain's joints within their limits
	// (ModelJoint::limits).
	bool limits = false;
	// Optional weight keys over the clip's samples, values 0-1, that scale
	// `weight` sample by sample; empty keeps `weight` constant.
	QVector<ModelPoseCurveKey> weightKeys{};
	bool operator==(const ModelClipConstraint&) const = default;
};
// An animation layer over a clip's base samples, before its constraints:
// additive layers add translation and Euler degrees and multiply scale on the
// joints they key; override layers replace those channels. Weight blends,
// scaled sample by sample by the optional weight keys (values 0-1).
struct ModelClipLayer {
	QString name;
	bool additive = true;
	double weight = 1.0;
	bool enabled = true;
	QVector<ModelPoseCurves> curves;
	QVector<ModelPoseCurveKey> weightKeys{};
	bool operator==(const ModelClipLayer&) const = default;
};

struct ModelSkeletalClip {
	QString name;
	// The file the clip came from when it is not the mesh file (an md5anim,
	// an MDX or a GLA); empty when it is.
	QString sourcePath;
	// Zero leaves playback timing unspecified.
	double framesPerSecond = 0.0;
	bool loops = true;
	// One entry per frame, each holding one model-space matrix per joint.
	QVector<QVector<ModelJointMatrix>> frames;
	// Optional per-frame bounds from the file, parallel to `frames`.
	QVector<ModelVec3> frameMins;
	QVector<ModelVec3> frameMaxs;
	// Editable source curves; native exporters consume the validated dense frames.
	QVector<ModelPoseCurves> curves{};
	// Game-side frame commands (mesh version 15).
	QVector<ModelAnimationEvent> events{};
	// The evaluation stack (core/model_animation_constraints.h): layers then
	// constraints over `base`, the samples before them, which `frames` must
	// equal once evaluated. All empty for a clip without a stack.
	QVector<ModelClipLayer> layers{};
	QVector<ModelClipConstraint> constraints{};
	QVector<QVector<ModelJointMatrix>> base{};
};

struct ModelSkeleton {
	QVector<ModelJoint> joints;
	QVector<ModelSkeletalClip> clips;
	QVector<ModelSkeletalTag> tags;
	// The format family the skeleton came from: "md5", "mds", "mdm", "mdr",
	// "iqm", "ghoul2" or "studio".
	QString sourceFormat;
	// Which baked frame range belongs to which clip; -1 for the bind pose.
	// Filled by bakeModelSkeleton (core/model_skeleton.h).
	QVector<int> bakedClipForFrame;
	[[nodiscard]] bool isEmpty() const { return joints.isEmpty(); }
};

struct ModelTriangle {
	// Indices into the surface's vertex list for the current frame.
	// Counter-clockwise front faces: cross(b-a, c-a) points outward. Native
	// MDL/MD2/MD3 clockwise order is converted only at import/export boundaries.
	int a = 0;
	int b = 0;
	int c = 0;
};

struct ModelTexCoord {
	float u = 0.0f;
	float v = 0.0f;
};

// One animation frame's worth of positions for a single surface. Positions and
// normals are parallel arrays indexed the same way as `ModelSurface::texCoords`.
struct ModelFrameGeometry {
	QVector<ModelVec3> positions;
	QVector<ModelVec3> normals;
};

// Transient edit provenance (see core/model_vertex_origins.h): which vertices
// of the model before an edit each vertex came from, with their blend weights.
// Only an edit in progress on a skeletal model fills it; applyModelEdit
// consumes and clears it, so documents, history, recovery and files never
// carry it.
struct ModelVertexOrigin {
	// A surface and vertex of the model before the edit.
	int surface = -1;
	int vertex = -1;
	double weight = 1.0;
	// Mirrored through these model planes: 1 X, 2 Y, 4 Z.
	quint8 mirror = 0;
	bool operator==(const ModelVertexOrigin&) const = default;
};
// Parallel to a surface's vertices: vertex v came from sources[first[v]] ..
// sources[first[v] + count[v] - 1]. No sources marks new geometry.
struct ModelSurfaceOrigins {
	bool tracked = false;
	// Set by edge bevel, knife, spin and rip, which write the surface's
	// complete influences themselves; the vectors below are then empty.
	bool authored = false;
	QVector<int> first;
	QVector<int> count;
	QVector<ModelVertexOrigin> sources;
	// ModelVertexOriginFlag bits per vertex.
	QVector<quint8> flags;
	[[nodiscard]] bool isEmpty() const { return !tracked; }
};

struct ModelSurface {
	int index = -1;
	QString name;
	int vertexCount = 0;
	QVector<ModelTriangle> triangles;
	QVector<ModelTexCoord> texCoords;
	// One entry per model frame, each holding `vertexCount` positions.
	QVector<ModelFrameGeometry> frames;
	QStringList skinPaths;
	QStringList warnings;
	// Authoring seam marks partition UV charts before their coordinates diverge.
	// Canonical indexed edge pairs; native game files retain the resulting UVs,
	// while these editable-source marks remain in .mesh.json.
	QSet<QPair<int, int>> uvSeams{};
	// Joint influences for skeletal models, parallel to the vertices.
	ModelSurfaceSkinning skinning{};
	// Optional authoring connectivity, parallel to indexed vertices. Equal
	// identities may connect only when every pose position also matches.
	// UV/normal copies retain identity; detached geometry receives a new one.
	// Empty preserves legacy position-inferred adjacency. Labels are local
	// to this surface and are stored in editable mesh version 11.
	QVector<int> topologyVertices{};
	// Sharp (hard) edges for vertex normals, as pairs of topology identities
	// (lower first), so they survive renumbering. Mark Sharp materialises the
	// identities; Recalculate Normals and Shade Smooth split normals along them.
	// Stored in editable mesh version 16 (core/model_topology_tools.h).
	QSet<QPair<int, int>> sharpEdges{};
	// UV corners (indexed vertices) pinned for a conformal unwrap: they keep
	// their UVs while the rest of their island flattens around them. Stored
	// in editable mesh version 17; applyModelEdit carries them through other
	// edits (core/model_uv_pins.h).
	QSet<int> uvPins{};
	// Transient: filled only while applyModelEdit reconciles a skeletal model.
	ModelSurfaceOrigins editOrigins{};
};

struct ModelFrameInfo {
	int index = -1;
	QString name;
	ModelVec3 mins;
	ModelVec3 maxs;
	ModelVec3 origin;
	float radius = 0.0f;
};

// A named animation inferred from frame names, which is how MDL and MD2 encode
// animations: consecutive frames sharing a name stem with a trailing number.
struct ModelAnimation {
	QString name;
	int firstFrame = 0;
	int frameCount = 0;
	// Zero leaves playback timing unspecified. Positive rates persist in mesh v6.
	double framesPerSecond = 0;
	// Game-side frame commands of a vertex-animated model (mesh version 15).
	// Skeletal models keep theirs on ModelSkeletalClip.
	QVector<ModelAnimationEvent> events{};
};

struct ModelTag {
	QString name;
	int frameIndex = 0;
	ModelVec3 origin;
	// Row-major 3x3 orientation.
	float axis[9] = {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f};
};

// How an attachment tag follows mesh components (core/model_tag_follow.h):
// what Follow Selection fitted it to, kept in editable sources so Refit
// Anchored Tags can fit it again after geometry edits. The surface's vertex
// and triangle counts when it was fitted tell a stale anchor apart.
struct ModelTagAnchor {
	QString tag;
	int surface = 0;
	QString surfaceName;
	QVector<int> vertices;
	QVector<int> faces;
	// ModelTagFollowMode: 0 rigid, 1 centroid, 2 surface.
	int mode = 0;
	int referenceFrame = 0;
	// The fitted frames; -1 and -1 for every frame.
	int first = -1;
	int last = -1;
	int vertexCount = 0;
	int triangleCount = 0;
	// A geometry edit removed an anchored vertex or face, or split the
	// components across surfaces; the tag must be fitted again by hand.
	bool removed = false;
	bool operator==(const ModelTagAnchor&) const = default;
};

struct ModelCollisionPose {
	ModelVec3 centre;
	ModelVec3 size{16, 16, 16};
	ModelVec3 rotation;
	// A hull's shape in this pose (ModelCollisionBox::hull layout); empty keeps
	// the volume's own shape, which mirrors pose zero.
	QVector<ModelVec3> hull{};
};

// Source-only collision boxes. Rotation is in model axes,
// X then Y then Z, matching the shared transform service. Game mesh formats do
// not carry these volumes; explicit map handoff turns them into clip brushes.
struct ModelCollisionBox {
	QString name;
	ModelVec3 centre;
	ModelVec3 size{16, 16, 16};
	ModelVec3 rotation;
	// Empty for a static box; otherwise exactly one pose per mesh frame.
	// The scalar fields mirror frame zero for compatibility. Use
	// setModelCollisionFrames to replace a track and maintain that invariant.
	QVector<ModelCollisionPose> framePoses{};
	// Empty for a box. Otherwise a convex hull: points in the box frame, each
	// coordinate within -0.5..0.5, scaled by size (core/model_collision_hull.h).
	QVector<ModelVec3> hull{};
};

// A skin stored inside the model itself. MDL carries indexed pixels that need a
// palette; MD2 and MD3 reference external files instead.
struct ModelEmbeddedSkin {
	int index = -1;
	QString name;
	QImage image;
	int groupFrameCount = 0;
	// MDL pixels retain their original palette indices, including fullbright and
	// player-colour ranges. image is a derived preview of the first member only.
	QVector<QByteArray> indexedFrames{};
	// Empty for a single skin; otherwise strictly increasing cumulative seconds.
	QVector<float> intervals{};
};

struct ModelMdlFrameGroup {
	int firstFrame = 0;
	// Empty denotes one native single frame. A nonempty array denotes a native
	// group, including a group of one, and gives each pose's cumulative end time.
	QVector<float> intervals{};
	[[nodiscard]] int frameCount() const { return intervals.isEmpty() ? 1 : int(intervals.size()); }
};

struct ModelMdlSettings {
	bool enabled = false;
	QSize skinSize{256, 256};
	// The file carries indices, not colours. These RGB triplets are retained for
	// source/preview fidelity; exporting MDL does not embed or replace a palette.
	QByteArray palette{};
	bool paletteGenerated = false;
	ModelVec3 eyePosition{};
	quint32 flags = 0;
	int syncType = 0;
	float size = 0;
	QVector<ModelMdlFrameGroup> frameGroups{};
};

// A detail level the editable source owns (core/model_lod.h). Quake III loads
// name_1.md3, name_2.md3 and so on beside name.md3; a generated level reduces
// the level above it, and a hand-made level is another model file.
struct ModelLodRecipeLevel {
	// 1 for name_1.md3, up to the detail levels the delivery target loads.
	int level = 1;
	// Generated: keep `ratio` (0.05-0.95) of the previous level's triangles,
	// or reduce the whole model to `targetTriangles` when that is set.
	bool generated = true;
	double ratio = 0.5;
	int targetTriangles = 0;
	bool preserveBoundary = true;
	// Hand-made: the level's model (an editable source or a native model),
	// absolute or relative to the base source's folder.
	QString source{};
	bool operator==(const ModelLodRecipeLevel&) const = default;
};

// A named skin the editable source owns (core/model_skin_variants.h), such as
// red or blue: the material of each surface it binds, by surface name. Every
// other surface keeps its primary material (skin slot 0).
struct ModelSkinVariantBinding {
	QString surface;
	QString material;
	bool operator==(const ModelSkinVariantBinding&) const = default;
};
struct ModelSkinVariant {
	QString name;
	QVector<ModelSkinVariantBinding> bindings{};
	bool operator==(const ModelSkinVariant&) const = default;
};

// How much a decode problem matters to editing (core/model_decode_issues.h).
// Advisory: engine behaviour worth knowing that loses no model data.
// Omission: data the decoder left out on purpose (an extra layer, a clip
// that does not fit, a texture file it could not read); editing needs the
// user's acceptance. Damage: lost or invalid data (dropped triangles, a
// truncated chain); never editable. A warning no decoder classified counts
// as damage.
enum class ModelDecodeIssueSeverity {
	Advisory,
	Omission,
	Damage,
};

struct ModelDecodeIssue {
	// Stable kebab-case identifier for JSON and tests, such as
	// "md3-end-offset"; "unclassified" for a warning no decoder classified.
	QString id;
	ModelDecodeIssueSeverity severity = ModelDecodeIssueSeverity::Damage;
	// The surface the issue belongs to, or -1 for the whole model.
	int surface = -1;
	// The same translated text the decoder put in `warnings`.
	QString text;
	// An omission the user accepted when importing the model for editing.
	bool accepted = false;
	bool operator==(const ModelDecodeIssue&) const = default;
};

struct ModelMesh {
	QString sourcePath;
	ModelMeshFormat format = ModelMeshFormat::Unknown;
	QString formatId;
	QString formatName;
	int version = 0;
	bool geometryAvailable = false;
	QVector<ModelSurface> surfaces;
	QVector<ModelFrameInfo> frames;
	QVector<ModelAnimation> animations;
	QVector<ModelTag> tags;
	QVector<ModelEmbeddedSkin> embeddedSkins;
	QStringList skinPaths;
	int frameCount = 0;
	int surfaceCount = 0;
	int vertexCount = 0;
	int triangleCount = 0;
	int tagCount = 0;
	int skinCount = 0;
	ModelVec3 mins;
	ModelVec3 maxs;
	QStringList detailLines;
	QStringList warnings;
	QString error;
	// MD2 ST coordinates are measured in pixels of this skin. Retained on import
	// and in editable sources; other formats and older sources start at 256x256.
	QSize md2SkinSize{256, 256};
	ModelMdlSettings mdl{};
	QVector<ModelCollisionBox> collisionBoxes{};
	// Skeletal models keep their joints, clips and joint-following tags here;
	// the frames above hold the baked bind pose and clips.
	ModelSkeleton skeleton{};
	// Companion files the decode read besides the model itself (md5anim, MDX,
	// GLA, Half-Life texture or sequence files), in the order read.
	QStringList companionPaths{};
	// The detail levels an editable source owns, in level order; empty when
	// it records none (decoded game models never carry a recipe).
	QVector<ModelLodRecipeLevel> detailLevels{};
	// Named skins an editable source owns, in the order the artist made them;
	// empty for decoded game models.
	QVector<ModelSkinVariant> skinVariants{};
	// Tags fitted to mesh components, for Refit Anchored Tags; editable
	// sources only (source version 19).
	QVector<ModelTagAnchor> tagAnchors{};
	// A decoded model: every entry of `warnings` and the surfaces' warnings,
	// classified (core/model_decode_issues.h). An editable source: the
	// advisories and accepted omissions recorded when it was imported, while
	// its warnings stay empty.
	QVector<ModelDecodeIssue> issues{};

	[[nodiscard]] bool isValid() const;
	// Bounds across every frame, used to frame the model in a viewport.
	[[nodiscard]] float boundingRadius() const;
};

// Nearest direction in the shared 162-entry MDL/MD2 normal table.
int modelAliasNormalIndex(const ModelVec3& normal);
ModelVec3 modelAliasNormal(int index);
// Consistency audit for the two MD2 render streams. Decode retains failures as
// surface warnings, so every editable adoption route refuses lossy data.
bool validateModelMd2Commands(const QByteArray& bytes, QString* error = nullptr, const ModelWorkControl& control = {});

QString modelMeshFormatId(ModelMeshFormat format);
QString modelMeshFormatDisplayName(ModelMeshFormat format);
ModelMeshFormat detectModelMeshFormat(const QString& virtualPath, const QByteArray& bytes);

// Files a model refers to besides itself: the animations beside an MD5 mesh,
// the MDX an MDM's bones live in, the GLA a Ghoul 2 mesh names, a Half-Life
// model's texture and sequence files. Paths use '/'. A path the model names
// relative to the game folder ("models/players/_humanoid/_humanoid.gla") is
// tried as given; the file-system source also tries it against every folder
// above the model. Either function may be empty, which disables that lookup.
struct ModelCompanionSource {
	// Reads one file; false when it does not exist or cannot be read.
	std::function<bool(const QString& path, QByteArray* bytes, QString* error)> read;
	// The files directly inside `directory` whose lower-case suffix is one of
	// `suffixes` (without the dot), as full paths in the source's terms, sorted.
	std::function<QStringList(const QString& directory, const QStringList& suffixes)> list;
	// What one decode may read besides the model itself.
	int maxFiles = 128;
	qint64 maxBytes = 256LL * 1024LL * 1024LL;
};

// Companions from inside a package, by virtual path.
[[nodiscard]] ModelCompanionSource modelCompanionsFromArchive(const PackageArchiveReader& archive, const ModelWorkControl& control = {});
// Companions on disk around a loose model file.
[[nodiscard]] ModelCompanionSource modelCompanionsFromFileSystem(const QString& modelPath);

// `palette` colours MDL's embedded indexed skins. Pass a resolved package
// palette; a null pointer falls back to the generated Quake ramp.
ModelMesh decodeModelMesh(const QString& virtualPath, const QByteArray& bytes, const IdTechPalette* palette = nullptr,
	const ModelWorkControl& control = {});
// The same, reading companion files (animations, bones, textures) through
// `companions`. Formats that need none ignore it.
ModelMesh decodeModelMesh(const QString& virtualPath, const QByteArray& bytes, const IdTechPalette* palette,
	const ModelWorkControl& control, const ModelCompanionSource& companions);
// Decodes a loose file on disk with its companions.
ModelMesh decodeModelMeshFile(const QString& path, const IdTechPalette* palette = nullptr, const ModelWorkControl& control = {});
ModelMesh decodeModelMeshFromArchive(const PackageArchiveReader& archive, const QString& virtualPath, const QString& paletteId = QString(),
	const ModelWorkControl& control = {});

// True when the format stores joints (whether or not this file holds
// geometry), so a skeleton panel and skeletal exports apply.
[[nodiscard]] bool modelMeshFormatIsSkeletal(ModelMeshFormat format);
// True when the file holds only animation (md5anim, MDX, GLA): it decodes to
// a skeleton and clips with no surfaces.
[[nodiscard]] bool modelMeshFormatIsAnimationOnly(ModelMeshFormat format);
// The lower-case file suffixes (without the dot) the studio reads as models.
[[nodiscard]] QStringList modelMeshFileSuffixes();

// The embedded skin a surface shows: the one named by its first skin path
// (Half-Life textures, KVX palettes), else the model's first. Null when the
// model embeds none.
[[nodiscard]] const ModelEmbeddedSkin* modelEmbeddedSkinForSurface(const ModelMesh& mesh, int surface);

// What the studio knows about one format, for `model formats`, the format
// pickers and the docs.
struct ModelFormatCapability {
	ModelMeshFormat format = ModelMeshFormat::Unknown;
	QString id;
	QString name;
	QStringList suffixes;
	// "idtech1" (through Doom source ports), "idtech2", "idtech3", "idtech4",
	// "goldsrc" or "interchange".
	QStringList engines;
	// Untranslated game and port names.
	QStringList games;
	bool skeletal = false;
	bool animationOnly = false;
	// What the decoder reads besides the file, as suffixes or patterns.
	QStringList companions;
	// The studio writes this format too (see modelExportFormatIds).
	bool writes = false;
	// Translated: what is kept and what is not.
	QString notes;
};
[[nodiscard]] QVector<ModelFormatCapability> modelFormatCapabilities();

// Resolves each `skinPaths` entry against the archive, trying the idTech image
// extensions, and returns the first that decodes. Empty when none resolve.
QStringList modelSkinCandidatePaths(const QString& skinPath);
QImage resolveModelSkin(const PackageArchiveReader& archive, const ModelMesh& mesh, const QString& paletteId = QString(), QString* resolvedPathOut = nullptr);

QStringList modelMeshSummaryLines(const ModelMesh& mesh);
QString modelMeshSummaryText(const ModelMesh& mesh);

// The clips the MDL, MD2 and MD3 readers infer from frame names: consecutive
// frames sharing a name stem with a trailing number ("stand1", "stand2"), with
// no frame rate. Exporters compare a model's clips with these to tell whether
// its clip names and ranges come back from a file that has no clip table.
[[nodiscard]] QVector<ModelAnimation> modelAnimationsFromFrameNames(const QVector<ModelFrameInfo>& frames);

// Wavefront OBJ export of one frame, so a model can leave the studio for an
// external modeller. Returns an empty string when the frame has no geometry.
QString exportModelFrameObj(const ModelMesh& mesh, int frameIndex, const QString& materialName = QString(),
	const ModelWorkControl& control = {}, QString* error = nullptr);

} // namespace slopstudio
