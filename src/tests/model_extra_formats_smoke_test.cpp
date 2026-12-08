#include "core/model_document.h"
#include "core/model_mesh.h"
#include "core/model_skeleton.h"

#include <QCoreApplication>
#include <QtEndian>

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>

using namespace slopstudio;

namespace {

bool check(bool cond, const char* msg)
{
	if (!cond) {
		std::cerr << "FAIL: " << msg << "\n";
		return false;
	}
	return true;
}

void putI32Le(QByteArray* out, qint32 v)
{
	uchar b[4]; qToLittleEndian<qint32>(v, b); out->append(reinterpret_cast<const char*>(b), 4);
}

void putU32Le(QByteArray* out, quint32 v)
{
	uchar b[4]; qToLittleEndian<quint32>(v, b); out->append(reinterpret_cast<const char*>(b), 4);
}

void putF32Le(QByteArray* out, float v)
{
	quint32 bits = 0; std::memcpy(&bits, &v, 4); putU32Le(out, bits);
}

void putI32Be(QByteArray* out, qint32 v)
{
	uchar b[4]; qToBigEndian<qint32>(v, b); out->append(reinterpret_cast<const char*>(b), 4);
}

void putU16Be(QByteArray* out, quint16 v)
{
	uchar b[2]; qToBigEndian<quint16>(v, b); out->append(reinterpret_cast<const char*>(b), 2);
}

void putFixed(QByteArray* out, const char* text, int size)
{
	QByteArray buf(size, '\0');
	const int n = std::min<int>(size - 1, static_cast<int>(std::strlen(text)));
	std::memcpy(buf.data(), text, static_cast<size_t>(n));
	out->append(buf);
}

ModelMesh makeSyntheticSkeletalMesh()
{
	ModelMesh mesh;
	mesh.geometryAvailable = true;
	mesh.format = ModelMeshFormat::WavefrontObj;
	mesh.formatId = QStringLiteral("obj");
	mesh.frameCount = 2;
	mesh.surfaceCount = 1;
	mesh.vertexCount = 3;
	mesh.triangleCount = 1;

	ModelJoint j0; j0.name = QStringLiteral("root"); j0.parent = -1; j0.bind = modelJointIdentity();
	ModelJoint j1; j1.name = QStringLiteral("tip"); j1.parent = 0; j1.bind = modelJointMatrix({0, 0, 0, 1}, {0, 0, 16});
	mesh.skeleton.joints = {j0, j1};

	ModelSkeletalClip clip;
	clip.name = QStringLiteral("idle");
	clip.framesPerSecond = 20.0;
	for (int f = 0; f < 2; ++f) {
		QVector<ModelJointMatrix> framePose(2);
		framePose[0] = modelJointIdentity();
		framePose[1] = modelJointMatrix({0, 0, 0, 1}, {static_cast<float>(f * 4), 0, 16});
		clip.frames.push_back(framePose);
	}
	mesh.skeleton.clips.push_back(clip);
	mesh.skeleton.bakedClipForFrame = {-1, 0};

	ModelSurface surf;
	surf.index = 0;
	surf.name = QStringLiteral("body");
	surf.vertexCount = 3;
	surf.skinPaths = {QStringLiteral("textures/body.tga")};
	surf.triangles = {{0, 1, 2}};
	surf.texCoords = {{0.0f, 0.0f}, {1.0f, 0.0f}, {0.5f, 1.0f}};
	surf.skinning.first = {0, 1, 2};
	surf.skinning.count = {1, 1, 1};
	surf.skinning.influences = {
		ModelJointInfluence{0, 1.0f, {0, 0, 0}, {0, -1, 0}},
		ModelJointInfluence{0, 1.0f, {16, 0, 0}, {0, -1, 0}},
		ModelJointInfluence{1, 1.0f, {0, 0, 0}, {0, -1, 0}},
	};

	for (int f = 0; f < 2; ++f) {
		ModelFrameGeometry fg;
		fg.positions = {{0, 0, 0}, {16, 0, 0}, {static_cast<float>(f * 4), 0, 16}};
		fg.normals = {{0, -1, 0}, {0, -1, 0}, {0, -1, 0}};
		surf.frames.push_back(fg);
		ModelFrameInfo fi; fi.index = f; fi.name = QStringLiteral("frame_%1").arg(f);
		mesh.frames.push_back(fi);
	}
	mesh.surfaces.push_back(surf);

	for (int f = 0; f < 2; ++f) {
		ModelTag tag;
		tag.name = QStringLiteral("tag_weapon");
		tag.frameIndex = f;
		tag.origin = {static_cast<float>(f * 2), 0, 8};
		mesh.tags.push_back(tag);
	}
	return mesh;
}

QByteArray buildSyntheticMd4()
{
	// Minimal IDP4 v1 with 1 frame, 1 bone, 1 LOD, 1 surface, 3 verts, 1 tri.
	const int headerSize = 96;
	const int frameSize = 56 + 48; // bounds/radius/origin(40) + name(16) + 1 bone(48)
	const int ofsFrames = headerSize;
	const int ofsLods = ofsFrames + frameSize;
	const int lodHeaderSize = 12;
	const int surfHeaderSize = 168;
	const int surfTrisBytes = 12;
	const int surfVertsBytes = 3 * (24 + 20);
	const int surfSize = surfHeaderSize + surfTrisBytes + surfVertsBytes;
	const int lodSize = lodHeaderSize + surfSize;
	const int totalSize = ofsLods + lodSize;

	QByteArray b;
	b.append("IDP4", 4);
	putI32Le(&b, 1); // version
	putFixed(&b, "synth_md4", 64);
	putI32Le(&b, 1); // numFrames
	putI32Le(&b, 1); // numBones
	putI32Le(&b, ofsFrames);
	putI32Le(&b, 1); // numLODs
	putI32Le(&b, ofsLods);
	putI32Le(&b, totalSize);
	// Frame 0: 40 bytes bounds/radius/origin + 16-byte name + 1 bone 3x4 identity
	for (int i = 0; i < 10; ++i) { putF32Le(&b, 0.0f); }
	putFixed(&b, "idle_0", 16);
	const float id3x4[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
	for (float v : id3x4) { putF32Le(&b, v); }
	// LOD 0 header (12 bytes): numSurfaces, ofsSurfaces, ofsEnd
	putI32Le(&b, 1); putI32Le(&b, lodHeaderSize); putI32Le(&b, lodSize);
	// Surface header (168 bytes)
	b.append("IDP4", 4); // surface ident
	putFixed(&b, "body", 64);
	putFixed(&b, "textures/md4", 64);
	putI32Le(&b, 0); // shaderIndex (132)
	putI32Le(&b, 0); // ofsHeader (136)
	putI32Le(&b, 3); // numVerts (140)
	putI32Le(&b, surfHeaderSize + surfTrisBytes); // ofsVerts (144)
	putI32Le(&b, 1); // numTriangles (148)
	putI32Le(&b, surfHeaderSize); // ofsTriangles (152)
	putI32Le(&b, 0); // numBoneReferences (156)
	putI32Le(&b, surfSize); // ofsBoneReferences (160)
	putI32Le(&b, surfSize); // ofsEnd (164)
	// Triangle 0
	putI32Le(&b, 0); putI32Le(&b, 1); putI32Le(&b, 2);
	// 3 vertices
	const float pts[3][3] = {{0, 0, 0}, {10, 0, 0}, {0, 10, 0}};
	for (int v = 0; v < 3; ++v) {
		putF32Le(&b, 0); putF32Le(&b, 0); putF32Le(&b, 1); // normal
		putF32Le(&b, 0.0f); putF32Le(&b, 0.0f); // uv
		putI32Le(&b, 1); // numWeights
		putI32Le(&b, 0); // boneIndex
		putF32Le(&b, 1.0f); // boneWeight
		putF32Le(&b, pts[v][0]); putF32Le(&b, pts[v][1]); putF32Le(&b, pts[v][2]);
	}
	return b;
}

QByteArray buildSyntheticRitualSkel(const char ident[4], qint32 version)
{
	const bool hasMorphs = version >= 5;
	const int headerSize = 152;
	const int surfHeaderSize = 100;
	const int trisBytes = 12;
	const int vertBytes = 3 * ((hasMorphs ? 28 : 24) + 20);
	const int surfSize = surfHeaderSize + trisBytes + vertBytes;
	const int totalSize = headerSize + surfSize;

	QByteArray b(headerSize, '\0');
	std::memcpy(b.data(), ident, 4);
	qToLittleEndian<qint32>(version, reinterpret_cast<uchar*>(b.data() + 4));
	std::memcpy(b.data() + 8, "ritual_test", 11);
	qToLittleEndian<qint32>(1, reinterpret_cast<uchar*>(b.data() + 72)); // numSurfaces
	qToLittleEndian<qint32>(1, reinterpret_cast<uchar*>(b.data() + 76)); // numBones
	qToLittleEndian<qint32>(headerSize, reinterpret_cast<uchar*>(b.data() + 84)); // ofsSurfaces
	qToLittleEndian<qint32>(totalSize, reinterpret_cast<uchar*>(b.data() + 88)); // ofsEnd
	if (version >= 6) {
		const float scale = 1.0f;
		quint32 bits = 0; std::memcpy(&bits, &scale, 4);
		qToLittleEndian<quint32>(bits, reinterpret_cast<uchar*>(b.data() + 148));
	}

	QByteArray surf(surfHeaderSize, '\0');
	std::memcpy(surf.data() + 4, "mesh0", 5);
	qToLittleEndian<qint32>(1, reinterpret_cast<uchar*>(surf.data() + 68)); // numTris
	qToLittleEndian<qint32>(3, reinterpret_cast<uchar*>(surf.data() + 72)); // numVerts
	qToLittleEndian<qint32>(surfHeaderSize, reinterpret_cast<uchar*>(surf.data() + 80)); // ofsTris
	qToLittleEndian<qint32>(surfHeaderSize + trisBytes, reinterpret_cast<uchar*>(surf.data() + 84)); // ofsVerts
	qToLittleEndian<qint32>(surfSize, reinterpret_cast<uchar*>(surf.data() + 92)); // ofsSurfEnd
	b.append(surf);
	putI32Le(&b, 0); putI32Le(&b, 1); putI32Le(&b, 2);
	const float pts[3][3] = {{0, 0, 0}, {10, 0, 0}, {0, 10, 0}};
	for (int v = 0; v < 3; ++v) {
		putF32Le(&b, 0); putF32Le(&b, 0); putF32Le(&b, 1);
		putF32Le(&b, 0.0f); putF32Le(&b, 0.0f);
		putI32Le(&b, 1); // numWeights
		if (hasMorphs) { putI32Le(&b, 0); } // numMorphs
		putI32Le(&b, 0); putF32Le(&b, 1.0f);
		putF32Le(&b, pts[v][0]); putF32Le(&b, pts[v][1]); putF32Le(&b, pts[v][2]);
	}
	return b;
}

QByteArray buildSyntheticBlwo()
{
	// Doom 3 BFG binary render model (BRM v108) with 1 surface, 3 verts, 1 tri.
	QByteArray b;
	putI32Be(&b, (static_cast<qint32>('B') << 24) | (static_cast<qint32>('R') << 16) | (static_cast<qint32>('M') << 8) | 108);
	putI32Be(&b, 0); // timestamp
	putI32Be(&b, 1); // numSurfaces
	// Surface 0: id (BE), material idString (LE len + bytes), hasGeometry (1B)
	putI32Be(&b, 0);
	const QByteArray mat = "textures/bfg_metal";
	putI32Le(&b, mat.size());
	b.append(mat);
	b.append(char(1));
	// bounds (6x f32Le)
	for (int i = 0; i < 6; ++i) { putF32Le(&b, i < 3 ? 0.0f : 10.0f); }
	putI32Be(&b, 0); // ambientViewCount (v108)
	b.append(QByteArray(4, '\0')); // 4 boolean flags
	putI32Be(&b, 3); // numVerts
	putI32Be(&b, 3); // vertsInFile
	const float pts[3][3] = {{0, 0, 0}, {10, 0, 0}, {0, 10, 0}};
	for (int i = 0; i < 3; ++i) {
		putF32Le(&b, pts[i][0]); putF32Le(&b, pts[i][1]); putF32Le(&b, pts[i][2]);
		putU16Be(&b, 0); putU16Be(&b, 0);
		b.append(QByteArray("\x80\x80\xFF\x00", 4));
		b.append(QByteArray(12, '\xFF'));
	}
	putI32Be(&b, 0); // prelightCount (v108)
	putI32Be(&b, 3); // numIndexes
	putU16Be(&b, 0); putU16Be(&b, 1); putU16Be(&b, 2);
	putI32Be(&b, 0); // silCount
	putI32Be(&b, 0); // domCount
	putI32Be(&b, 0); // shadowVerts
	putI32Be(&b, 0); // shadowCap
	putI32Be(&b, 0); // shadowIndexes
	return b;
}

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	const ModelMesh src = makeSyntheticSkeletalMesh();

	// 1. glTF JSON & binary GLB writers + round-trip decode (with skinning & animation!).
	for (const QString& fmt : {QStringLiteral("gltf"), QStringLiteral("glb")}) {
		QString err;
		const QByteArray out = exportEditableModel(src, fmt, 0, &err);
		if (!check(!out.isEmpty() && err.isEmpty(), "export glTF/GLB")) { return EXIT_FAILURE; }
		const ModelMesh dec = decodeModelMesh(QStringLiteral("test.") + fmt, out);
		if (!check(dec.isValid() && dec.surfaces.size() == 1 && dec.surfaces[0].triangles.size() == 1, "decode exported glTF/GLB")) {
			return EXIT_FAILURE;
		}
		if (!check(dec.skeleton.joints.size() == 2 && !dec.skeleton.clips.isEmpty(), "glTF/GLB preserves skeleton and clip")) {
			return EXIT_FAILURE;
		}
	}

	// 2. LWO2 writer + round-trip decode.
	{
		QString err;
		const QByteArray lwo = exportEditableModel(src, QStringLiteral("lwo"), 0, &err);
		if (!check(lwo.startsWith("FORM") && err.isEmpty(), "export LWO2")) { return EXIT_FAILURE; }
		const ModelMesh dec = decodeModelMesh(QStringLiteral("prop.lwo"), lwo);
		if (!check(dec.isValid() && dec.surfaces.size() == 1 && dec.surfaces[0].triangles.size() == 1, "decode exported LWO2")) {
			return EXIT_FAILURE;
		}
	}

	// 3. MDC writer (multi-frame + tags) + round-trip decode.
	{
		QString err;
		const QByteArray mdc = exportEditableModel(src, QStringLiteral("mdc"), 0, &err);
		if (!check(mdc.startsWith("IDPC") && err.isEmpty(), "export MDC")) { return EXIT_FAILURE; }
		const ModelMesh dec = decodeModelMesh(QStringLiteral("weapon.mdc"), mdc);
		if (!check(dec.isValid() && dec.frameCount == 2 && dec.surfaces.size() == 1 && !dec.tags.isEmpty(), "decode exported MDC")) {
			return EXIT_FAILURE;
		}
	}

	// 4. MD4 decoder on synthetic IDP4 binary.
	{
		const QByteArray md4 = buildSyntheticMd4();
		const ModelMesh dec = decodeModelMesh(QStringLiteral("char.md4"), md4);
		if (!check(dec.isValid() && dec.format == ModelMeshFormat::Md4 && dec.surfaces.size() == 1 && dec.surfaces[0].triangles.size() == 1,
			"decode synthetic MD4")) {
			return EXIT_FAILURE;
		}
	}

	// 5. BLWO, SKB, and SKD decoders on synthetic fixtures.
	{
		const QByteArray blwo = buildSyntheticBlwo();
		const ModelMesh dec = decodeModelMesh(QStringLiteral("models/crate.blwo"), blwo);
		if (!check(dec.isValid() && dec.format == ModelMeshFormat::Blwo && dec.surfaces.size() == 1 && dec.surfaces[0].triangles.size() == 1,
			"decode synthetic BLWO")) {
			return EXIT_FAILURE;
		}
		const ModelMesh decSkb = decodeModelMesh(QStringLiteral("models/hero.skb"), buildSyntheticRitualSkel("SKL ", 4));
		if (!check(decSkb.isValid() && decSkb.format == ModelMeshFormat::Skb && decSkb.surfaces.size() == 1 && decSkb.surfaces[0].triangles.size() == 1,
			"decode synthetic SKB")) {
			return EXIT_FAILURE;
		}
		const ModelMesh decSkd = decodeModelMesh(QStringLiteral("models/soldier.skd"), buildSyntheticRitualSkel("SKMD", 6));
		if (!check(decSkd.isValid() && decSkd.format == ModelMeshFormat::Skd && decSkd.surfaces.size() == 1 && decSkd.surfaces[0].triangles.size() == 1,
			"decode synthetic SKD")) {
			return EXIT_FAILURE;
		}
	}

	// 6. Verify all new export formats appear in modelExportFormatIds().
	const QStringList ids = modelExportFormatIds();
	for (const QString& expected : {QStringLiteral("mdc"), QStringLiteral("lwo"), QStringLiteral("gltf"), QStringLiteral("glb")}) {
		if (!check(ids.contains(expected), "new model export format listed")) { return EXIT_FAILURE; }
	}

	return EXIT_SUCCESS;
}
