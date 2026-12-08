// SPDX-License-Identifier: GPL-3.0-only
// Native writers for glTF 2.0 (.gltf / .glb), LightWave LWO2 (.lwo), and
// RTCW / Enemy Territory MDC ("IDPC" v2). Implemented from public specifications
// (Khronos glTF 2.0, NewTek LightWave LWO2 IFF, GPL RTCW mdcHeader_t/mdcSurface_t).
// See docs/CREDITS.md.
#include "core/model_extra_writers.h"

#include "core/model_skeleton.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtEndian>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <numbers>

namespace slopstudio {
namespace {

QByteArray fail(QString* error, const QString& msg)
{
	if (error) { *error = msg; }
	return {};
}

void appendLe16(QByteArray& out, quint16 v) { char b[2]; qToLittleEndian(v, b); out.append(b, 2); }
void appendLe32(QByteArray& out, quint32 v) { char b[4]; qToLittleEndian(v, b); out.append(b, 4); }
void appendLeF32(QByteArray& out, float v) { quint32 bits = 0; std::memcpy(&bits, &v, 4); appendLe32(out, bits); }

void appendBe16(QByteArray& out, quint16 v) { char b[2]; qToBigEndian(v, b); out.append(b, 2); }
void appendBe32(QByteArray& out, quint32 v) { char b[4]; qToBigEndian(v, b); out.append(b, 4); }
void appendBeF32(QByteArray& out, float v) { quint32 bits = 0; std::memcpy(&bits, &v, 4); appendBe32(out, bits); }

void padTo4(QByteArray& out, char fill = '\0')
{
	while ((out.size() & 3) != 0) { out.append(fill); }
}

// Inverse of model_format_gltf.cpp's toGame(x, y, z) = (x, -z, y):
// game (x, y, z) -> glTF (x, z, -y).
ModelVec3 gameToGltfVec(const ModelVec3& v) { return {v.x, v.z, -v.y}; }

ModelJointMatrix gameToGltfMatrix(const ModelJointMatrix& m)
{
	// axisInverse = [1 0 0; 0 0 1; 0 -1 0], axis = [1 0 0; 0 0 -1; 0 1 0]
	static const ModelJointMatrix toGltf{{1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, -1.0f, 0.0f, 0.0f}};
	static const ModelJointMatrix fromGltf{{1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, -1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f}};
	return modelJointMultiply(toGltf, modelJointMultiply(m, fromGltf));
}

void appendGltfColumnMajorMat4(QByteArray& bin, const ModelJointMatrix& m)
{
	// ModelJointMatrix is row-major 3x4; glTF MAT4 is column-major 4x4.
	const float col[16] = {
		m.m[0], m.m[4], m.m[8], 0.0f,
		m.m[1], m.m[5], m.m[9], 0.0f,
		m.m[2], m.m[6], m.m[10], 0.0f,
		m.m[3], m.m[7], m.m[11], 1.0f
	};
	for (float f : col) { appendLeF32(bin, f); }
}

// LWO2 helpers
void appendLwoString(QByteArray& out, const QString& s)
{
	QByteArray utf = s.toLatin1();
	out.append(utf);
	out.append('\0');
	if ((out.size() & 1) != 0) { out.append('\0'); }
}

void appendLwoVx(QByteArray& out, quint32 index)
{
	if (index < 0xff00u) {
		appendBe16(out, quint16(index));
	} else {
		appendBe32(out, 0xff000000u | (index & 0x00ffffffu));
	}
}

void appendIffChunk(QByteArray& out, const char id[4], const QByteArray& payload)
{
	out.append(id, 4);
	appendBe32(out, quint32(payload.size()));
	out.append(payload);
	if ((payload.size() & 1) != 0) { out.append('\0'); }
}

// MDC helpers (matching model_format_mdc.cpp)
constexpr double kMdcPi = 3.14159265358979323846;
constexpr double kMdcDistScale = 0.05;
constexpr double kMdcTagAngleScale = 360.0 / 32700.0;

const std::array<ModelVec3, 256>& mdcExportNormalTable()
{
	static const std::array<ModelVec3, 256> table = [] {
		std::array<ModelVec3, 256> normals{};
		const int rings[15] = {0, -1, -2, -3, -4, -5, -6, -7, 1, 2, 3, 4, 5, 6, 7};
		int index = 0;
		for (const int ring : rings) {
			const double lat = double(ring) * (kMdcPi / 16.0);
			const int count = 32 - 4 * std::abs(ring);
			for (int step = 0; step < count && index < 256; ++step) {
				const double ang = double(step) * (2.0 * kMdcPi / double(count));
				normals[size_t(index++)] = {float(std::cos(lat) * std::cos(ang)), float(std::cos(lat) * std::sin(ang)), float(std::sin(lat))};
			}
		}
		return normals;
	}();
	return table;
}

quint16 packMd3LatLongNormal(const ModelVec3& n)
{
	const double len = std::sqrt(double(n.x) * n.x + double(n.y) * n.y + double(n.z) * n.z);
	if (len < 1e-6) { return 0; }
	const double nx = n.x / len, ny = n.y / len, nz = std::clamp(n.z / len, -1.0, 1.0);
	if (std::abs(nx) < 1e-6 && std::abs(ny) < 1e-6) { return nz > 0.0 ? 0u : 128u; }
	const int lat = int(std::lround(std::atan2(ny, nx) * (256.0 / (2.0 * kMdcPi)))) & 0xff;
	const int lng = int(std::lround(std::acos(nz) * (256.0 / (2.0 * kMdcPi)))) & 0xff;
	return quint16((lat << 8) | lng);
}

quint8 nearestMdcNormalIndex(const ModelVec3& n)
{
	const auto& table = mdcExportNormalTable();
	int best = 0;
	double bestDot = -2.0;
	for (int i = 0; i < 256; ++i) {
		const double d = double(n.x) * table[i].x + double(n.y) * table[i].y + double(n.z) * table[i].z;
		if (d > bestDot) { bestDot = d; best = i; }
	}
	return quint8(best);
}

void writeFixedAscii(QByteArray& dst, qsizetype offset, qsizetype limit, const QString& text)
{
	const QByteArray latin = text.toLatin1().left(limit - 1);
	std::memcpy(dst.data() + offset, latin.constData(), size_t(latin.size()));
}

void putLe16(QByteArray& dst, qsizetype offset, qint16 v) { qToLittleEndian(v, dst.data() + offset); }
void putLe32(QByteArray& dst, qsizetype offset, qint32 v) { qToLittleEndian(v, dst.data() + offset); }
void putLeF32(QByteArray& dst, qsizetype offset, float v) { quint32 bits = 0; std::memcpy(&bits, &v, 4); qToLittleEndian(bits, dst.data() + offset); }

} // namespace

QByteArray exportModelGltf(const ModelMesh& mesh, bool binaryGlb, int frame, QString* error,
	const ModelWorkControl& control, ModelExportReport* report)
{
	ModelWorkProgress work(control, ModelWorkPhase::Serializing, error);
	if (!work.check()) { return {}; }
	if (mesh.surfaces.isEmpty()) {
		return fail(error, QCoreApplication::translate("SlopStudioModelDocument", "Cannot export an empty model to glTF 2.0."));
	}
	const int frameIdx = std::clamp(frame, 0, std::max(0, int(mesh.frames.size()) - 1));
	const bool hasSkeleton = !mesh.skeleton.joints.isEmpty();

	QByteArray bin;
	QJsonArray bufferViews;
	QJsonArray accessors;
	QJsonArray materials;
	QJsonArray primitives;

	const auto addView = [&](const QByteArray& chunk, int target) -> int {
		padTo4(bin);
		const int byteOffset = int(bin.size());
		bin.append(chunk);
		QJsonObject bv{{QStringLiteral("buffer"), 0}, {QStringLiteral("byteOffset"), byteOffset}, {QStringLiteral("byteLength"), int(chunk.size())}};
		if (target > 0) { bv.insert(QStringLiteral("target"), target); }
		const int idx = int(bufferViews.size());
		bufferViews.append(bv);
		return idx;
	};
	const auto addAccessor = [&](int bv, int componentType, int count, const QString& type,
		const QJsonArray& minVal = {}, const QJsonArray& maxVal = {}) -> int {
		QJsonObject acc{
			{QStringLiteral("bufferView"), bv},
			{QStringLiteral("componentType"), componentType},
			{QStringLiteral("count"), count},
			{QStringLiteral("type"), type}
		};
		if (!minVal.isEmpty()) { acc.insert(QStringLiteral("min"), minVal); }
		if (!maxVal.isEmpty()) { acc.insert(QStringLiteral("max"), maxVal); }
		const int idx = int(accessors.size());
		accessors.append(acc);
		return idx;
	};

	const QVector<ModelJointMatrix> bindPose = hasSkeleton ? modelSkeletonBindPose(mesh.skeleton) : QVector<ModelJointMatrix>{};

	for (int s = 0; s < mesh.surfaces.size(); ++s) {
		if (!work.step()) { return {}; }
		const ModelSurface& surf = mesh.surfaces.at(s);
		if (surf.vertexCount <= 0 || surf.triangles.isEmpty()) { continue; }
		const bool skinned = hasSkeleton && !surf.skinning.isEmpty() && surf.skinning.first.size() == surf.vertexCount;
		const int useFrame = skinned ? 0 : std::clamp(frameIdx, 0, std::max(0, int(surf.frames.size()) - 1));
		if (useFrame >= surf.frames.size()) { continue; }
		const ModelFrameGeometry& geom = surf.frames.at(useFrame);
		if (geom.positions.size() < surf.vertexCount) { continue; }

		QByteArray posBytes, normBytes, uvBytes, idxBytes, jointsBytes, weightsBytes;
		posBytes.reserve(surf.vertexCount * 12);
		normBytes.reserve(surf.vertexCount * 12);
		uvBytes.reserve(surf.vertexCount * 8);
		float minP[3] = {std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
		float maxP[3] = {-std::numeric_limits<float>::max(), -std::numeric_limits<float>::max(), -std::numeric_limits<float>::max()};

		for (int v = 0; v < surf.vertexCount; ++v) {
			const ModelVec3 p = gameToGltfVec(geom.positions.at(v));
			const ModelVec3 n = v < geom.normals.size() ? gameToGltfVec(geom.normals.at(v)) : ModelVec3{0.0f, 1.0f, 0.0f};
			const ModelTexCoord uv = v < surf.texCoords.size() ? surf.texCoords.at(v) : ModelTexCoord{};
			appendLeF32(posBytes, p.x); appendLeF32(posBytes, p.y); appendLeF32(posBytes, p.z);
			minP[0] = std::min(minP[0], p.x); minP[1] = std::min(minP[1], p.y); minP[2] = std::min(minP[2], p.z);
			maxP[0] = std::max(maxP[0], p.x); maxP[1] = std::max(maxP[1], p.y); maxP[2] = std::max(maxP[2], p.z);
			appendLeF32(normBytes, n.x); appendLeF32(normBytes, n.y); appendLeF32(normBytes, n.z);
			appendLeF32(uvBytes, uv.u); appendLeF32(uvBytes, uv.v);

			if (skinned) {
				quint16 j4[4]{0, 0, 0, 0};
				float w4[4]{0.0f, 0.0f, 0.0f, 0.0f};
				const int start = surf.skinning.first.at(v);
				const int cnt = surf.skinning.count.at(v);
				QVector<QPair<float, int>> sorted;
				for (int k = 0; k < cnt && start + k < surf.skinning.influences.size(); ++k) {
					const auto& inf = surf.skinning.influences.at(start + k);
					sorted.push_back({inf.weight, std::clamp(inf.joint, 0, int(mesh.skeleton.joints.size()) - 1)});
				}
				std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
				float wSum = 0.0f;
				for (int k = 0; k < 4 && k < sorted.size(); ++k) {
					j4[k] = quint16(sorted[k].second);
					w4[k] = sorted[k].first;
					wSum += w4[k];
				}
				if (wSum > 1e-6f) { for (int k = 0; k < 4; ++k) { w4[k] /= wSum; } }
				else { w4[0] = 1.0f; }
				for (int k = 0; k < 4; ++k) { appendLe16(jointsBytes, j4[k]); }
				for (int k = 0; k < 4; ++k) { appendLeF32(weightsBytes, w4[k]); }
			}
		}

		const bool useU16 = surf.vertexCount <= 65535;
		idxBytes.reserve(int(surf.triangles.size()) * 3 * (useU16 ? 2 : 4));
		for (const ModelTriangle& tri : surf.triangles) {
			if (useU16) {
				appendLe16(idxBytes, quint16(tri.a)); appendLe16(idxBytes, quint16(tri.b)); appendLe16(idxBytes, quint16(tri.c));
			} else {
				appendLe32(idxBytes, quint32(tri.a)); appendLe32(idxBytes, quint32(tri.b)); appendLe32(idxBytes, quint32(tri.c));
			}
		}

		const int posAcc = addAccessor(addView(posBytes, 34962), 5126, surf.vertexCount, QStringLiteral("VEC3"),
			QJsonArray{double(minP[0]), double(minP[1]), double(minP[2])},
			QJsonArray{double(maxP[0]), double(maxP[1]), double(maxP[2])});
		const int normAcc = addAccessor(addView(normBytes, 34962), 5126, surf.vertexCount, QStringLiteral("VEC3"));
		const int uvAcc = addAccessor(addView(uvBytes, 34962), 5126, surf.vertexCount, QStringLiteral("VEC2"));
		const int idxAcc = addAccessor(addView(idxBytes, 34963), useU16 ? 5123 : 5125, int(surf.triangles.size()) * 3, QStringLiteral("SCALAR"));

		QJsonObject attrs{{QStringLiteral("POSITION"), posAcc}, {QStringLiteral("NORMAL"), normAcc}, {QStringLiteral("TEXCOORD_0"), uvAcc}};
		if (skinned) {
			attrs.insert(QStringLiteral("JOINTS_0"), addAccessor(addView(jointsBytes, 34962), 5123, surf.vertexCount, QStringLiteral("VEC4")));
			attrs.insert(QStringLiteral("WEIGHTS_0"), addAccessor(addView(weightsBytes, 34962), 5126, surf.vertexCount, QStringLiteral("VEC4")));
		}

		const QString matName = !surf.skinPaths.isEmpty() ? surf.skinPaths.first() : surf.name;
		const int matIdx = int(materials.size());
		materials.append(QJsonObject{{QStringLiteral("name"), matName}});

		primitives.append(QJsonObject{
			{QStringLiteral("attributes"), attrs},
			{QStringLiteral("indices"), idxAcc},
			{QStringLiteral("material"), matIdx},
			{QStringLiteral("mode"), 4}
		});
	}
	if (primitives.isEmpty()) {
		return fail(error, QCoreApplication::translate("SlopStudioModelDocument", "No triangles could be exported to glTF 2.0."));
	}

	QJsonArray nodes;
	QJsonArray sceneNodes;
	QJsonObject meshNode{{QStringLiteral("name"), QStringLiteral("model")}, {QStringLiteral("mesh"), 0}};
	if (hasSkeleton) { meshNode.insert(QStringLiteral("skin"), 0); }
	nodes.append(meshNode);
	sceneNodes.append(0);

	QJsonArray skins;
	QJsonArray animations;
	if (hasSkeleton) {
		const QVector<int> parents = modelJointParents(mesh.skeleton);
		const QVector<ModelJointMatrix> localBind = modelJointsToLocalSpace(parents, bindPose);
		const QVector<ModelJointMatrix> invBind = modelSkeletonInverseBindPose(mesh.skeleton);
		QVector<QJsonArray> childrenOf(mesh.skeleton.joints.size());
		QJsonArray jointNodeIndices;
		for (int j = 0; j < mesh.skeleton.joints.size(); ++j) {
			jointNodeIndices.append(1 + j);
			if (parents[j] >= 0 && parents[j] < mesh.skeleton.joints.size()) {
				childrenOf[parents[j]].append(1 + j);
			} else {
				sceneNodes.append(1 + j);
			}
		}
		for (int j = 0; j < mesh.skeleton.joints.size(); ++j) {
			const ModelJointMatrix lm = gameToGltfMatrix(localBind.value(j, modelJointIdentity()));
			const ModelVec3 t = modelJointTranslation(lm);
			const ModelQuat r = modelJointRotation(lm);
			const ModelVec3 sc = modelJointScale(lm);
			QJsonObject jNode{
				{QStringLiteral("name"), mesh.skeleton.joints.at(j).name},
				{QStringLiteral("translation"), QJsonArray{double(t.x), double(t.y), double(t.z)}},
				{QStringLiteral("rotation"), QJsonArray{double(r.x), double(r.y), double(r.z), double(r.w)}},
				{QStringLiteral("scale"), QJsonArray{double(sc.x), double(sc.y), double(sc.z)}}
			};
			if (!childrenOf[j].isEmpty()) { jNode.insert(QStringLiteral("children"), childrenOf[j]); }
			nodes.append(jNode);
		}
		QByteArray ibmBytes;
		ibmBytes.reserve(int(mesh.skeleton.joints.size()) * 64);
		for (int j = 0; j < mesh.skeleton.joints.size(); ++j) {
			appendGltfColumnMajorMat4(ibmBytes, gameToGltfMatrix(invBind.value(j, modelJointIdentity())));
		}
		const int ibmAcc = addAccessor(addView(ibmBytes, 0), 5126, int(mesh.skeleton.joints.size()), QStringLiteral("MAT4"));
		skins.append(QJsonObject{{QStringLiteral("joints"), jointNodeIndices}, {QStringLiteral("inverseBindMatrices"), ibmAcc}});

		for (const ModelSkeletalClip& clip : mesh.skeleton.clips) {
			if (clip.frames.isEmpty()) { continue; }
			const float fps = clip.framesPerSecond > 0.0 ? static_cast<float>(clip.framesPerSecond) : 30.0f;
			const int fCount = int(clip.frames.size());
			QByteArray timeBytes;
			timeBytes.reserve(fCount * 4);
			for (int f = 0; f < fCount; ++f) { appendLeF32(timeBytes, float(f) / fps); }
			const int timeAcc = addAccessor(addView(timeBytes, 0), 5126, fCount, QStringLiteral("SCALAR"),
				QJsonArray{0.0}, QJsonArray{double(fCount - 1) / double(fps)});

			QJsonArray channels, samplers;
			for (int j = 0; j < mesh.skeleton.joints.size(); ++j) {
				QByteArray tBytes, rBytes, sBytes;
				tBytes.reserve(fCount * 12); rBytes.reserve(fCount * 16); sBytes.reserve(fCount * 12);
				for (int f = 0; f < fCount; ++f) {
					const QVector<ModelJointMatrix> locals = modelJointsToLocalSpace(parents, clip.frames.at(f));
					const ModelJointMatrix lm = gameToGltfMatrix(locals.value(j, modelJointIdentity()));
					const ModelVec3 t = modelJointTranslation(lm);
					const ModelQuat r = modelJointRotation(lm);
					const ModelVec3 sc = modelJointScale(lm);
					appendLeF32(tBytes, t.x); appendLeF32(tBytes, t.y); appendLeF32(tBytes, t.z);
					appendLeF32(rBytes, r.x); appendLeF32(rBytes, r.y); appendLeF32(rBytes, r.z); appendLeF32(rBytes, r.w);
					appendLeF32(sBytes, sc.x); appendLeF32(sBytes, sc.y); appendLeF32(sBytes, sc.z);
				}
				const auto addTrack = [&](const QByteArray& trackBytes, const QString& accType, const QString& path) {
					const int outAcc = addAccessor(addView(trackBytes, 0), 5126, fCount, accType);
					const int samplerIdx = int(samplers.size());
					samplers.append(QJsonObject{{QStringLiteral("input"), timeAcc}, {QStringLiteral("output"), outAcc}, {QStringLiteral("interpolation"), QStringLiteral("LINEAR")}});
					channels.append(QJsonObject{{QStringLiteral("sampler"), samplerIdx},
						{QStringLiteral("target"), QJsonObject{{QStringLiteral("node"), 1 + j}, {QStringLiteral("path"), path}}}});
				};
				addTrack(tBytes, QStringLiteral("VEC3"), QStringLiteral("translation"));
				addTrack(rBytes, QStringLiteral("VEC4"), QStringLiteral("rotation"));
				addTrack(sBytes, QStringLiteral("VEC3"), QStringLiteral("scale"));
			}
			animations.append(QJsonObject{
				{QStringLiteral("name"), clip.name.isEmpty() ? QStringLiteral("clip") : clip.name},
				{QStringLiteral("channels"), channels},
				{QStringLiteral("samplers"), samplers}
			});
		}
	} else if (mesh.frames.size() > 1 && report) {
		report->omissions << QCoreApplication::translate("SlopStudioModelDocument", "Non-skeletal glTF export writes the selected frame only; other vertex-animated poses remain in the editable source.");
	}

	padTo4(bin);
	QJsonObject bufferObj{{QStringLiteral("byteLength"), int(bin.size())}};
	if (!binaryGlb) {
		bufferObj.insert(QStringLiteral("uri"), QStringLiteral("data:application/octet-stream;base64,") + QString::fromLatin1(bin.toBase64()));
	}
	QJsonObject root{
		{QStringLiteral("asset"), QJsonObject{{QStringLiteral("version"), QStringLiteral("2.0")}, {QStringLiteral("generator"), QStringLiteral("SlopStudio")}}},
		{QStringLiteral("scene"), 0},
		{QStringLiteral("scenes"), QJsonArray{QJsonObject{{QStringLiteral("nodes"), sceneNodes}}}},
		{QStringLiteral("nodes"), nodes},
		{QStringLiteral("meshes"), QJsonArray{QJsonObject{{QStringLiteral("name"), QStringLiteral("model")}, {QStringLiteral("primitives"), primitives}}}},
		{QStringLiteral("materials"), materials},
		{QStringLiteral("buffers"), QJsonArray{bufferObj}},
		{QStringLiteral("bufferViews"), bufferViews},
		{QStringLiteral("accessors"), accessors}
	};
	if (!skins.isEmpty()) { root.insert(QStringLiteral("skins"), skins); }
	if (!animations.isEmpty()) { root.insert(QStringLiteral("animations"), animations); }

	if (!binaryGlb) {
		return QJsonDocument(root).toJson(QJsonDocument::Indented);
	}
	QByteArray jsonChunk = QJsonDocument(root).toJson(QJsonDocument::Compact);
	padTo4(jsonChunk, ' ');
	QByteArray glb;
	const quint32 totalLen = quint32(12 + 8 + jsonChunk.size() + 8 + bin.size());
	glb.reserve(int(totalLen));
	glb.append("glTF", 4);
	appendLe32(glb, 2u);
	appendLe32(glb, totalLen);
	appendLe32(glb, quint32(jsonChunk.size()));
	glb.append("JSON", 4);
	glb.append(jsonChunk);
	appendLe32(glb, quint32(bin.size()));
	glb.append("BIN\0", 4);
	glb.append(bin);
	return glb;
}

QByteArray exportModelLwo(const ModelMesh& mesh, int frame, QString* error,
	const ModelWorkControl& control, ModelExportReport* report)
{
	ModelWorkProgress work(control, ModelWorkPhase::Serializing, error);
	if (!work.check()) { return {}; }
	if (mesh.surfaces.isEmpty()) {
		return fail(error, QCoreApplication::translate("SlopStudioModelDocument", "Cannot export an empty model to LightWave LWO2."));
	}
	const int frameIdx = std::clamp(frame, 0, std::max(0, int(mesh.frames.size()) - 1));
	if (mesh.frames.size() > 1 && report) {
		report->omissions << QCoreApplication::translate("SlopStudioModelDocument", "LightWave LWO2 is a static object format; only the selected frame is exported.");
	}

	QByteArray tagsPayload, pntsPayload, vmapPayload, polsPayload, ptagPayload, surfChunks;
	QStringList tagNames;
	vmapPayload.append("TXUV", 4);
	appendBe16(vmapPayload, 2u);
	appendLwoString(vmapPayload, QStringLiteral("UVMap"));
	polsPayload.append("FACE", 4);
	ptagPayload.append("SURF", 4);

	quint32 pointCursor = 0;
	quint32 polyCursor = 0;
	for (int s = 0; s < mesh.surfaces.size(); ++s) {
		if (!work.step()) { return {}; }
		const ModelSurface& surf = mesh.surfaces.at(s);
		if (surf.vertexCount <= 0 || surf.triangles.isEmpty()) { continue; }
		const int useFrame = std::clamp(frameIdx, 0, std::max(0, int(surf.frames.size()) - 1));
		if (useFrame >= surf.frames.size()) { continue; }
		const ModelFrameGeometry& geom = surf.frames.at(useFrame);
		if (geom.positions.size() < surf.vertexCount) { continue; }

		const QString matName = !surf.skinPaths.isEmpty() ? surf.skinPaths.first() : surf.name;
		int tagIdx = tagNames.indexOf(matName);
		if (tagIdx < 0) {
			tagIdx = int(tagNames.size());
			tagNames.append(matName);
			appendLwoString(tagsPayload, matName);
			QByteArray surfBody;
			appendLwoString(surfBody, matName);
			appendLwoString(surfBody, QString()); // source name (empty)
			// SMAN smoothing angle sub-chunk (default smooth 89.5 deg = 1.56207 rad)
			surfBody.append("SMAN", 4);
			appendBe16(surfBody, 4u);
			appendBeF32(surfBody, 1.56207f);
			appendIffChunk(surfChunks, "SURF", surfBody);
		}
		const quint32 basePoint = pointCursor;
		for (int v = 0; v < surf.vertexCount; ++v) {
			const ModelVec3& p = geom.positions.at(v);
			// Inverse of decodeLightWave: swap Y and Z -> LightWave (x, z, y)
			appendBeF32(pntsPayload, p.x);
			appendBeF32(pntsPayload, p.z);
			appendBeF32(pntsPayload, p.y);
			const ModelTexCoord uv = v < surf.texCoords.size() ? surf.texCoords.at(v) : ModelTexCoord{};
			appendLwoVx(vmapPayload, basePoint + quint32(v));
			appendBeF32(vmapPayload, uv.u);
			appendBeF32(vmapPayload, 1.0f - uv.v);
		}
		pointCursor += quint32(surf.vertexCount);

		for (const ModelTriangle& tri : surf.triangles) {
			// Inverse of decodeLightWave's (a, c, b) flip: emit (a, c, b) in LightWave CW order.
			appendBe16(polsPayload, 3u);
			appendLwoVx(polsPayload, basePoint + quint32(tri.a));
			appendLwoVx(polsPayload, basePoint + quint32(tri.c));
			appendLwoVx(polsPayload, basePoint + quint32(tri.b));
			appendLwoVx(ptagPayload, polyCursor++);
			appendBe16(ptagPayload, quint16(tagIdx));
		}
	}
	if (polyCursor == 0) {
		return fail(error, QCoreApplication::translate("SlopStudioModelDocument", "No triangles could be exported to LightWave LWO2."));
	}

	QByteArray layrPayload;
	appendBe16(layrPayload, 0u); // layer number
	appendBe16(layrPayload, 0u); // flags
	appendBeF32(layrPayload, 0.0f); appendBeF32(layrPayload, 0.0f); appendBeF32(layrPayload, 0.0f); // pivot
	appendLwoString(layrPayload, QStringLiteral("Layer1"));

	QByteArray body;
	body.append("LWO2", 4);
	appendIffChunk(body, "TAGS", tagsPayload);
	appendIffChunk(body, "LAYR", layrPayload);
	appendIffChunk(body, "PNTS", pntsPayload);
	appendIffChunk(body, "VMAP", vmapPayload);
	appendIffChunk(body, "POLS", polsPayload);
	appendIffChunk(body, "PTAG", ptagPayload);
	body.append(surfChunks);

	QByteArray lwo;
	lwo.reserve(8 + body.size());
	lwo.append("FORM", 4);
	appendBe32(lwo, quint32(body.size()));
	lwo.append(body);
	return lwo;
}

QByteArray exportModelMdc(const ModelMesh& mesh, QString* error, const ModelWorkControl& control, ModelExportReport* report)
{
	ModelWorkProgress work(control, ModelWorkPhase::Serializing, error);
	if (!work.check()) { return {}; }
	if (mesh.surfaces.isEmpty() || mesh.frames.isEmpty()) {
		return fail(error, QCoreApplication::translate("SlopStudioModelDocument", "Cannot export an empty model to MDC."));
	}
	const int frameCount = int(mesh.frames.size());
	const int surfaceCount = int(mesh.surfaces.size());
	if (!mesh.skeleton.isEmpty() && report) {
		report->omissions << QCoreApplication::translate("SlopStudioModelDocument", "MDC stores baked vertex frames; skeleton joints and weights remain in the editable source.");
	}

	// Collect unique tag names in order.
	QStringList tagNames;
	for (const ModelTag& tag : mesh.tags) {
		if (!tagNames.contains(tag.name)) { tagNames.append(tag.name); }
	}
	const int tagCount = int(tagNames.size());

	// 1. Frames block (frameCount * 56 bytes)
	QByteArray framesBytes(frameCount * 56, '\0');
	for (int f = 0; f < frameCount; ++f) {
		const ModelFrameInfo& info = mesh.frames.at(f);
		const qsizetype off = qsizetype(f) * 56;
		putLeF32(framesBytes, off + 0, info.mins.x); putLeF32(framesBytes, off + 4, info.mins.y); putLeF32(framesBytes, off + 8, info.mins.z);
		putLeF32(framesBytes, off + 12, info.maxs.x); putLeF32(framesBytes, off + 16, info.maxs.y); putLeF32(framesBytes, off + 20, info.maxs.z);
		putLeF32(framesBytes, off + 24, info.origin.x); putLeF32(framesBytes, off + 28, info.origin.y); putLeF32(framesBytes, off + 32, info.origin.z);
		putLeF32(framesBytes, off + 36, info.radius);
		writeFixedAscii(framesBytes, off + 40, 16, info.name.isEmpty() ? QStringLiteral("frame_%1").arg(f) : info.name);
	}

	// 2. Tag names (tagCount * 64) + compressed tags (frameCount * tagCount * 12)
	QByteArray tagNameBytes(tagCount * 64, '\0');
	for (int i = 0; i < tagCount; ++i) { writeFixedAscii(tagNameBytes, qsizetype(i) * 64, 64, tagNames.at(i)); }
	QByteArray tagDataBytes(frameCount * tagCount * 12, '\0');
	for (const ModelTag& tag : mesh.tags) {
		const int ti = tagNames.indexOf(tag.name);
		if (ti < 0 || tag.frameIndex < 0 || tag.frameIndex >= frameCount) { continue; }
		const qsizetype off = (qsizetype(tag.frameIndex) * tagCount + ti) * 12;
		putLe16(tagDataBytes, off + 0, qint16(std::clamp<long long>(std::llround(tag.origin.x * 64.0), -32768, 32767)));
		putLe16(tagDataBytes, off + 2, qint16(std::clamp<long long>(std::llround(tag.origin.y * 64.0), -32768, 32767)));
		putLe16(tagDataBytes, off + 4, qint16(std::clamp<long long>(std::llround(tag.origin.z * 64.0), -32768, 32767)));
		// Forward vector is axis[0..2], up is axis[6..8] (rows of tag.axis).
		const double fx = tag.axis[0], fy = tag.axis[1], fz = tag.axis[2];
		const double yaw = std::atan2(fy, fx) * (180.0 / kMdcPi);
		const double pitch = -std::atan2(fz, std::sqrt(fx * fx + fy * fy)) * (180.0 / kMdcPi);
		const double roll = 0.0;
		putLe16(tagDataBytes, off + 6, qint16(std::clamp<long long>(std::llround(pitch / kMdcTagAngleScale), -32768, 32767)));
		putLe16(tagDataBytes, off + 8, qint16(std::clamp<long long>(std::llround(yaw / kMdcTagAngleScale), -32768, 32767)));
		putLe16(tagDataBytes, off + 10, qint16(std::clamp<long long>(std::llround(roll / kMdcTagAngleScale), -32768, 32767)));
	}

	// 3. Surfaces
	QByteArray surfacesBytes;
	for (int s = 0; s < surfaceCount; ++s) {
		if (!work.step()) { return {}; }
		const ModelSurface& surf = mesh.surfaces.at(s);
		const int vCount = surf.vertexCount;
		const int tCount = int(surf.triangles.size());
		const int shCount = int(surf.skinPaths.size());

		// Build base frames and compressed delta frames.
		QVector<int> baseFrameIndices;
		QVector<qint16> frameBaseTable(frameCount, 0);
		QVector<qint16> frameCompTable(frameCount, -1);
		QByteArray baseXyzBytes;
		QByteArray compXyzBytes;
		int numBaseFrames = 0;
		int numCompFrames = 0;

		for (int f = 0; f < frameCount; ++f) {
			const ModelFrameGeometry& geom = surf.frames.at(std::min(f, int(surf.frames.size()) - 1));
			bool canCompress = false;
			int refBase = numBaseFrames - 1;
			if (refBase >= 0) {
				const ModelFrameGeometry& baseGeom = surf.frames.at(std::min(baseFrameIndices.at(refBase), int(surf.frames.size()) - 1));
				canCompress = true;
				for (int v = 0; v < vCount; ++v) {
					const ModelVec3& p = geom.positions.at(v);
					const ModelVec3& b = baseGeom.positions.at(v);
					if (std::abs(p.x - b.x) > 127.0 * kMdcDistScale || std::abs(p.y - b.y) > 127.0 * kMdcDistScale || std::abs(p.z - b.z) > 127.0 * kMdcDistScale) {
						canCompress = false;
						break;
					}
				}
			}
			if (canCompress) {
				const ModelFrameGeometry& baseGeom = surf.frames.at(std::min(baseFrameIndices.at(refBase), int(surf.frames.size()) - 1));
				frameBaseTable[f] = qint16(refBase);
				frameCompTable[f] = qint16(numCompFrames++);
				for (int v = 0; v < vCount; ++v) {
					const ModelVec3& p = geom.positions.at(v);
					const ModelVec3& b = baseGeom.positions.at(v);
					const quint32 dx = quint32(std::clamp<long long>(std::llround((p.x - b.x) / kMdcDistScale) + 127, 0, 255));
					const quint32 dy = quint32(std::clamp<long long>(std::llround((p.y - b.y) / kMdcDistScale) + 127, 0, 255));
					const quint32 dz = quint32(std::clamp<long long>(std::llround((p.z - b.z) / kMdcDistScale) + 127, 0, 255));
					const quint32 nIdx = nearestMdcNormalIndex(v < geom.normals.size() ? geom.normals.at(v) : ModelVec3{0, 0, 1});
					appendLe32(compXyzBytes, dx | (dy << 8) | (dz << 16) | (nIdx << 24));
				}
			} else {
				frameBaseTable[f] = qint16(numBaseFrames++);
				frameCompTable[f] = -1;
				baseFrameIndices.append(f);
				for (int v = 0; v < vCount; ++v) {
					const ModelVec3& p = geom.positions.at(v);
					appendLe16(baseXyzBytes, quint16(qint16(std::clamp<long long>(std::llround(p.x * 64.0), -32768, 32767))));
					appendLe16(baseXyzBytes, quint16(qint16(std::clamp<long long>(std::llround(p.y * 64.0), -32768, 32767))));
					appendLe16(baseXyzBytes, quint16(qint16(std::clamp<long long>(std::llround(p.z * 64.0), -32768, 32767))));
					appendLe16(baseXyzBytes, packMd3LatLongNormal(v < geom.normals.size() ? geom.normals.at(v) : ModelVec3{0, 0, 1}));
				}
			}
		}

		QByteArray shaderBytes(shCount * 68, '\0');
		for (int i = 0; i < shCount; ++i) {
			writeFixedAscii(shaderBytes, qsizetype(i) * 68, 64, surf.skinPaths.at(i));
			putLe32(shaderBytes, qsizetype(i) * 68 + 64, i);
		}
		QByteArray triBytes;
		triBytes.reserve(tCount * 12);
		for (const ModelTriangle& tri : surf.triangles) {
			// MDC uses idTech3 CW winding; decodeMdc swaps (b, c) back to CCW.
			appendLe32(triBytes, quint32(tri.a));
			appendLe32(triBytes, quint32(tri.c));
			appendLe32(triBytes, quint32(tri.b));
		}
		QByteArray stBytes;
		stBytes.reserve(vCount * 8);
		for (int v = 0; v < vCount; ++v) {
			const ModelTexCoord uv = v < surf.texCoords.size() ? surf.texCoords.at(v) : ModelTexCoord{};
			appendLeF32(stBytes, uv.u);
			appendLeF32(stBytes, uv.v);
		}
		QByteArray baseTblBytes, compTblBytes;
		for (int f = 0; f < frameCount; ++f) { appendLe16(baseTblBytes, quint16(frameBaseTable[f])); }
		if (numCompFrames > 0) {
			for (int f = 0; f < frameCount; ++f) { appendLe16(compTblBytes, quint16(frameCompTable[f])); }
		}

		QByteArray sRec(124, '\0');
		std::memcpy(sRec.data(), "IDPC", 4);
		writeFixedAscii(sRec, 4, 64, surf.name);
		putLe32(sRec, 68, 0); // flags
		putLe32(sRec, 72, numCompFrames);
		putLe32(sRec, 76, numBaseFrames);
		putLe32(sRec, 80, shCount);
		putLe32(sRec, 84, vCount);
		putLe32(sRec, 88, tCount);

		const auto appendBlock = [&](qsizetype ofsField, const QByteArray& block) {
			putLe32(sRec, ofsField, qint32(sRec.size()));
			sRec.append(block);
		};
		appendBlock(92, triBytes);
		appendBlock(96, shaderBytes);
		appendBlock(100, stBytes);
		appendBlock(104, baseXyzBytes);
		appendBlock(108, compXyzBytes);
		appendBlock(112, baseTblBytes);
		appendBlock(116, compTblBytes);
		padTo4(sRec);
		putLe32(sRec, 120, qint32(sRec.size()));
		surfacesBytes.append(sRec);
	}

	QByteArray mdc(112, '\0');
	std::memcpy(mdc.data(), "IDPC", 4);
	putLe32(mdc, 4, 2); // version 2
	writeFixedAscii(mdc, 8, 64, mesh.sourcePath.isEmpty() ? QStringLiteral("model.mdc") : mesh.sourcePath);
	putLe32(mdc, 72, 0); // flags
	putLe32(mdc, 76, frameCount);
	putLe32(mdc, 80, tagCount);
	putLe32(mdc, 84, surfaceCount);
	putLe32(mdc, 88, int(mesh.skinPaths.size()));

	putLe32(mdc, 92, qint32(mdc.size())); mdc.append(framesBytes);
	putLe32(mdc, 96, qint32(mdc.size())); mdc.append(tagNameBytes);
	putLe32(mdc, 100, qint32(mdc.size())); mdc.append(tagDataBytes);
	putLe32(mdc, 104, qint32(mdc.size())); mdc.append(surfacesBytes);
	putLe32(mdc, 108, qint32(mdc.size()));
	return mdc;
}

} // namespace slopstudio
