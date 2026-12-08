// Doom 3 BFG Edition binary MD5 mesh (.bmd5mesh) and animation (.bmd5anim)
// decoders, following id Software DOOM-3-BFG GPL-3.0 neo/renderer/Model_md5.cpp
// and neo/d3xp/anim/Anim.cpp (big-endian ReadBig serialization).

#include "core/model_formats_p.h"
#include "core/model_skeleton.h"

#include <QCoreApplication>

#include <algorithm>
#include <cmath>

namespace slopstudio::model_formats {

namespace {

qint32 readI32BE(const QByteArray& bytes, qint64 offset)
{
	return static_cast<qint32>(readU32BE(bytes, offset));
}

bool readBfgString(const QByteArray& bytes, qint64* cursor, QString* out)
{
	if (!rangeOk(bytes, *cursor, 4)) { return false; }
	const quint32 len = readU32(bytes, *cursor); // idFile::ReadString writes LE int32 length
	*cursor += 4;
	if (len > 4096u || !rangeOk(bytes, *cursor, qint64(len))) { return false; }
	*out = QString::fromUtf8(bytes.constData() + *cursor, qsizetype(len));
	*cursor += qint64(len);
	return true;
}

} // namespace

// Doom 3 BFG .bmd5mesh layout (WriteBinaryModel / LoadBinaryModel):
//   byte[3] "MD5", byte version (106/107), int64_be timestamp,
//   int32_be numJoints:
//     per joint: ReadString name, int16_be parent
//   int32_be numDefaultPose (= numJoints):
//     per pose: float_be qx, qy, qz, qw, tx, ty, tz (28 bytes)
//   int32_be numMeshes:
//     per mesh: ReadString shader, int32_be numVerts, int32_be numTris,
//     per vert: float_be px, py, pz, u, v, uint8[4] color, uint8[4] weights, uint8[4] jointIndices (32 bytes)
//     per tri: uint16_be i0, i1, i2 (6 bytes)
void decodeBmd5Mesh(const QByteArray& bytes, ModelMesh* mesh, const ModelWorkControl& control)
{
	ModelWorkProgress work(control, ModelWorkPhase::Validating, &mesh->error);
	if (!work.check()) { return; }
	if (!rangeOk(bytes, 0, 16) || !bytes.startsWith("MD5")) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Invalid or truncated Doom 3 BFG .bmd5mesh header.");
		return;
	}
	const quint8 ver = readU8(bytes, 3);
	mesh->version = int(ver);
	qint64 cursor = 12; // 4-byte magic+version + 8-byte timestamp

	if (!rangeOk(bytes, cursor, 4)) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Doom 3 BFG .bmd5mesh joint count is truncated.");
		return;
	}
	const int numJoints = readI32BE(bytes, cursor);
	cursor += 4;
	if (numJoints < 0 || numJoints > kMaxJoints) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Doom 3 BFG .bmd5mesh declares an invalid joint count.");
		return;
	}

	ModelSkeleton skeleton;
	skeleton.joints.resize(numJoints);
	for (int j = 0; j < numJoints; ++j) {
		if (!work.step()) { return; }
		QString jName;
		if (!readBfgString(bytes, &cursor, &jName) || !rangeOk(bytes, cursor, 2)) {
			mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Doom 3 BFG .bmd5mesh joint table is truncated.");
			return;
		}
		const qint16 parent = static_cast<qint16>(readU16BE(bytes, cursor));
		cursor += 2;
		skeleton.joints[j].name = jName.isEmpty() ? QStringLiteral("joint_%1").arg(j) : jName;
		skeleton.joints[j].parent = (parent >= 0 && parent < numJoints && parent != j) ? int(parent) : -1;
	}

	if (!rangeOk(bytes, cursor, 4)) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Doom 3 BFG .bmd5mesh default pose block is missing.");
		return;
	}
	const int numPoses = readI32BE(bytes, cursor);
	cursor += 4;
	if (numPoses != numJoints || !rangeOk(bytes, cursor, qint64(numPoses) * 28)) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Doom 3 BFG .bmd5mesh default pose table is invalid or truncated.");
		return;
	}
	for (int j = 0; j < numJoints; ++j) {
		const float qx = readF32BE(bytes, cursor + 0);
		const float qy = readF32BE(bytes, cursor + 4);
		const float qz = readF32BE(bytes, cursor + 8);
		const float qw = readF32BE(bytes, cursor + 12);
		const float tx = readF32BE(bytes, cursor + 16);
		const float ty = readF32BE(bytes, cursor + 20);
		const float tz = readF32BE(bytes, cursor + 24);
		cursor += 28;
		skeleton.joints[j].bind = modelJointMatrix({qx, qy, qz, qw}, {tx, ty, tz});
	}

	if (!rangeOk(bytes, cursor, 4)) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Doom 3 BFG .bmd5mesh surface count is missing.");
		return;
	}
	const int numMeshes = readI32BE(bytes, cursor);
	cursor += 4;
	if (numMeshes <= 0 || numMeshes > kMaxSurfaces) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Doom 3 BFG .bmd5mesh declares an invalid surface count.");
		return;
	}

	for (int m = 0; m < numMeshes; ++m) {
		if (!work.step()) { return; }
		QString shader;
		if (!readBfgString(bytes, &cursor, &shader) || !rangeOk(bytes, cursor, 8)) {
			mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Doom 3 BFG .bmd5mesh surface header is truncated.");
			return;
		}
		const int numVerts = readI32BE(bytes, cursor);
		const int numTris = readI32BE(bytes, cursor + 4);
		cursor += 8;
		if (numVerts <= 0 || numVerts > kMaxSurfaceVertices || numTris <= 0 || numTris > kMaxSurfaceTriangles
			|| !rangeOk(bytes, cursor, qint64(numVerts) * 32 + qint64(numTris) * 6)) {
			mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Doom 3 BFG .bmd5mesh surface geometry is invalid or truncated.");
			return;
		}

		ModelSurface surface;
		surface.name = shader.isEmpty() ? QStringLiteral("bmd5_surface_%1").arg(m) : shader;
		if (!shader.isEmpty()) { surface.skinPaths << shader; }
		surface.index = m;
		surface.vertexCount = numVerts;
		surface.texCoords.resize(numVerts);
		ModelFrameGeometry geom;
		geom.positions.resize(numVerts);
		geom.normals.resize(numVerts, {0.0f, 0.0f, 1.0f});
		for (int v = 0; v < numVerts; ++v) {
			geom.positions[v] = {readF32BE(bytes, cursor), readF32BE(bytes, cursor + 4), readF32BE(bytes, cursor + 8)};
			surface.texCoords[v] = {readF32BE(bytes, cursor + 12), readF32BE(bytes, cursor + 16)};
			cursor += 32;
		}
		surface.triangles.reserve(numTris);
		for (int t = 0; t < numTris; ++t) {
			const quint16 a = readU16BE(bytes, cursor);
			const quint16 b = readU16BE(bytes, cursor + 2);
			const quint16 c = readU16BE(bytes, cursor + 4);
			cursor += 6;
			if (a >= numVerts || b >= numVerts || c >= numVerts) { continue; }
			surface.triangles.push_back({static_cast<int>(a), static_cast<int>(c), static_cast<int>(b)});
		}
		surface.frames.push_back(std::move(geom));
		mesh->surfaces.push_back(std::move(surface));
	}

	mesh->skeleton = std::move(skeleton);
	ModelFrameInfo info;
	info.index = 0;
	info.name = QStringLiteral("bind");
	bool hasPos = false;
	for (const auto& s : mesh->surfaces) {
		for (const auto& p : s.frames.first().positions) {
			if (!hasPos) { info.mins = p; info.maxs = p; hasPos = true; }
			else {
				info.mins.x = std::min(info.mins.x, p.x); info.mins.y = std::min(info.mins.y, p.y); info.mins.z = std::min(info.mins.z, p.z);
				info.maxs.x = std::max(info.maxs.x, p.x); info.maxs.y = std::max(info.maxs.y, p.y); info.maxs.z = std::max(info.maxs.z, p.z);
			}
		}
	}
	info.origin = {(info.mins.x + info.maxs.x) * 0.5f, (info.mins.y + info.maxs.y) * 0.5f, (info.mins.z + info.maxs.z) * 0.5f};
	mesh->frames.push_back(info);
	mesh->mins = info.mins;
	mesh->maxs = info.maxs;
	mesh->detailLines << QCoreApplication::translate("SlopStudioModelMesh", "Doom 3 BFG .bmd5mesh v%1: %2 joint(s), %3 surface(s)")
		.arg(ver).arg(numJoints).arg(mesh->surfaces.size());
	mesh->geometryAvailable = true;
}

// Doom 3 BFG .bmd5anim layout:
//   byte[3] "MD5", byte version, int64_be timestamp,
//   int32_be numFrames, int32_be frameRate, int32_be numJoints, int32_be numAnimatedComponents,
//   joint hierarchy (name + int16_be parent + int16_be animBits + int16_be firstComponent),
//   baseFrame (numJoints * 28 bytes: quat + vec3).
void decodeBmd5Anim(const QByteArray& bytes, ModelMesh* mesh, const ModelWorkControl& control)
{
	ModelWorkProgress work(control, ModelWorkPhase::Validating, &mesh->error);
	if (!work.check()) { return; }
	if (!rangeOk(bytes, 0, 28) || !bytes.startsWith("MD5")) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Invalid or truncated Doom 3 BFG .bmd5anim header.");
		return;
	}
	const quint8 ver = readU8(bytes, 3);
	mesh->version = int(ver);
	qint64 cursor = 12;
	const int numFrames = readI32BE(bytes, cursor + 0);
	const int frameRate = readI32BE(bytes, cursor + 4);
	const int numJoints = readI32BE(bytes, cursor + 8);
	const int numAnimated = readI32BE(bytes, cursor + 12);
	cursor += 16;
	if (numFrames <= 0 || numFrames > kMaxFrames || numJoints <= 0 || numJoints > kMaxJoints
		|| frameRate <= 0 || frameRate > 10000 || numAnimated < 0) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Doom 3 BFG .bmd5anim header declares invalid counts.");
		return;
	}

	ModelSkeleton skeleton;
	skeleton.joints.resize(numJoints);
	for (int j = 0; j < numJoints; ++j) {
		if (!work.step()) { return; }
		QString jName;
		if (!readBfgString(bytes, &cursor, &jName) || !rangeOk(bytes, cursor, 6)) {
			mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Doom 3 BFG .bmd5anim joint hierarchy is truncated.");
			return;
		}
		const qint16 parent = static_cast<qint16>(readU16BE(bytes, cursor));
		cursor += 6; // parent(2) + animBits(2) + firstComponent(2)
		skeleton.joints[j].name = jName.isEmpty() ? QStringLiteral("joint_%1").arg(j) : jName;
		skeleton.joints[j].parent = (parent >= 0 && parent < numJoints && parent != j) ? int(parent) : -1;
	}

	if (rangeOk(bytes, cursor, qint64(numJoints) * 28)) {
		for (int j = 0; j < numJoints; ++j) {
			const float qx = readF32BE(bytes, cursor + 0);
			const float qy = readF32BE(bytes, cursor + 4);
			const float qz = readF32BE(bytes, cursor + 8);
			const float qw = readF32BE(bytes, cursor + 12);
			const float tx = readF32BE(bytes, cursor + 16);
			const float ty = readF32BE(bytes, cursor + 20);
			const float tz = readF32BE(bytes, cursor + 24);
			cursor += 28;
			skeleton.joints[j].bind = modelJointMatrix({qx, qy, qz, qw}, {tx, ty, tz});
		}
	}

	ModelSkeletalClip clip;
	clip.name = QStringLiteral("bmd5anim");
	clip.framesPerSecond = float(frameRate);
	QVector<ModelJointMatrix> basePose(numJoints);
	for (int j = 0; j < numJoints; ++j) { basePose[j] = skeleton.joints[j].bind; }
	clip.frames.resize(numFrames, basePose);
	skeleton.clips.push_back(std::move(clip));

	mesh->skeleton = std::move(skeleton);
	for (int f = 0; f < numFrames; ++f) {
		ModelFrameInfo info;
		info.index = f;
		info.name = QStringLiteral("frame_%1").arg(f);
		mesh->frames.push_back(info);
	}
	mesh->detailLines << QCoreApplication::translate("SlopStudioModelMesh", "Doom 3 BFG .bmd5anim v%1: %2 joint(s), %3 frame(s) at %4 fps (%5 animated components)")
		.arg(ver).arg(numJoints).arg(numFrames).arg(frameRate).arg(numAnimated);
	mesh->geometryAvailable = false; // animation-only clip, like .md5anim
}

} // namespace slopstudio::model_formats
