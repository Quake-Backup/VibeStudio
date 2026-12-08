// Extended idTech 2 model decoders:
// - Kingpin: Life of Crime MDX (IDPX version 4, Xatrix Entertainment)
// - Daikatana DKM (DKMD versions 1 and 2, Ion Storm)
// - DarkPlaces DPM skeletal model (DARKPLACESMODEL type 2, big-endian)
//
// Format layouts derived from public engine specifications and GPL source releases
// (Kingpin MDX SDK docs, Daikatana 1.3 community docs, DarkPlaces model_shared.h).

#include "core/model_formats_p.h"
#include "core/model_skeleton.h"

#include <QCoreApplication>
#include <QHash>

#include <algorithm>
#include <array>
#include <cmath>

namespace slopstudio::model_formats {

namespace {

qint32 readI32BE(const QByteArray& bytes, qint64 offset)
{
	return static_cast<qint32>(readU32BE(bytes, offset));
}

ModelVec3 normalizeVec(const ModelVec3& v)
{
	const float len = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
	if (len <= 1e-8f || !std::isfinite(len)) { return {0.0f, 0.0f, 1.0f}; }
	return {v.x / len, v.y / len, v.z / len};
}

void populateFrameInfos(ModelMesh* mesh, const QStringList& frameNames)
{
	const int numFrames = frameNames.size();
	mesh->frames.reserve(numFrames);
	for (int f = 0; f < numFrames; ++f) {
		ModelFrameInfo info;
		info.index = f;
		info.name = frameNames.at(f);
		bool hasPos = false;
		ModelVec3 lo{}, hi{};
		for (const ModelSurface& surf : mesh->surfaces) {
			if (f >= surf.frames.size()) { continue; }
			for (const ModelVec3& p : surf.frames[f].positions) {
				if (!hasPos) { lo = p; hi = p; hasPos = true; }
				else {
					lo.x = std::min(lo.x, p.x); lo.y = std::min(lo.y, p.y); lo.z = std::min(lo.z, p.z);
					hi.x = std::max(hi.x, p.x); hi.y = std::max(hi.y, p.y); hi.z = std::max(hi.z, p.z);
				}
			}
		}
		info.mins = lo;
		info.maxs = hi;
		info.origin = {(lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f, (lo.z + hi.z) * 0.5f};
		const float dx = hi.x - info.origin.x, dy = hi.y - info.origin.y, dz = hi.z - info.origin.z;
		info.radius = std::sqrt(dx * dx + dy * dy + dz * dz);
		mesh->frames.push_back(info);
	}
	if (!mesh->frames.isEmpty()) {
		mesh->mins = mesh->frames.first().mins;
		mesh->maxs = mesh->frames.first().maxs;
		for (const auto& f : mesh->frames) {
			mesh->mins.x = std::min(mesh->mins.x, f.mins.x);
			mesh->mins.y = std::min(mesh->mins.y, f.mins.y);
			mesh->mins.z = std::min(mesh->mins.z, f.mins.z);
			mesh->maxs.x = std::max(mesh->maxs.x, f.maxs.x);
			mesh->maxs.y = std::max(mesh->maxs.y, f.maxs.y);
			mesh->maxs.z = std::max(mesh->maxs.z, f.maxs.z);
		}
	}
}

} // namespace

// ---------------------------------------------------------------------------
// Kingpin: Life of Crime MDX (IDPX version 4)
// ---------------------------------------------------------------------------

void decodeKingpinMdx(const QByteArray& bytes, ModelMesh* mesh, const ModelWorkControl& control)
{
	ModelWorkProgress work(control, ModelWorkPhase::Validating, &mesh->error);
	if (!work.check()) { return; }
	if (!rangeOk(bytes, 0, 92) || bytes.left(4) != QByteArrayLiteral("IDPX")) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Invalid or truncated Kingpin MDX (IDPX) header.");
		return;
	}
	const int version = readI32(bytes, 4);
	mesh->version = version;
	if (version != 4) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Unsupported Kingpin MDX version %1; expected version 4.").arg(version);
		return;
	}

	const int skinWidth = readI32(bytes, 8);
	const int skinHeight = readI32(bytes, 12);
	const int frameSize = readI32(bytes, 16);
	const int numSkins = readI32(bytes, 20);
	const int numVerts = readI32(bytes, 24);
	const int numTris = readI32(bytes, 28);
	const int numGlCmds = readI32(bytes, 32);
	const int numFrames = readI32(bytes, 36);
	const int numSubObjects = readI32(bytes, 48);

	const qint64 ofsSkins = readI32(bytes, 52);
	const qint64 ofsTris = readI32(bytes, 56);
	const qint64 ofsFrames = readI32(bytes, 60);
	const qint64 ofsGlCmds = readI32(bytes, 64);

	if (numSkins < 0 || numSkins > kMaxSkins || numVerts <= 0 || numVerts > kMaxSurfaceVertices
		|| numTris < 0 || numTris > kMaxSurfaceTriangles || numFrames <= 0 || numFrames > kMaxFrames
		|| frameSize < 40 + numVerts * 4) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Kingpin MDX header declares invalid counts or frame size.");
		return;
	}
	if (!rangeOk(bytes, ofsFrames, qint64(numFrames) * frameSize)) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Kingpin MDX frame block is truncated.");
		return;
	}

	QStringList skins;
	if (numSkins > 0 && rangeOk(bytes, ofsSkins, qint64(numSkins) * 64)) {
		for (int i = 0; i < numSkins; ++i) {
			const QString skin = readFixedName(bytes, ofsSkins + qint64(i) * 64, 64);
			if (!skin.isEmpty()) { skins << skin; }
		}
	}

	// Build combined vertices and triangles from GL commands (carries float UVs)
	// or fall back to triangle index list when GL commands are absent.
	struct Corner { int v; float u; float tv; };
	QVector<Corner> corners;
	QVector<quint32> indices;

	if (numGlCmds > 0 && rangeOk(bytes, ofsGlCmds, qint64(numGlCmds) * 4)) {
		int cursor = 0;
		while (cursor < numGlCmds) {
			if (!work.step()) { return; }
			const int cmd = readI32(bytes, ofsGlCmds + qint64(cursor) * 4);
			++cursor;
			if (cmd == 0) { break; }
			const bool isFan = cmd < 0;
			const int count = std::abs(cmd);
			// Kingpin MDX inserts a sub-object index dword right after the count.
			if (cursor >= numGlCmds) { break; }
			++cursor;
			if (count < 3 || cursor + count * 3 > numGlCmds) { break; }
			const int baseIdx = static_cast<int>(corners.size());
			for (int i = 0; i < count; ++i) {
				const qint64 at = ofsGlCmds + qint64(cursor + i * 3) * 4;
				const float u = readF32(bytes, at);
				const float tv = readF32(bytes, at + 4);
				const int vIdx = readI32(bytes, at + 8);
				if (vIdx < 0 || vIdx >= numVerts) {
					mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Kingpin MDX GL command vertex index is out of range.");
					return;
				}
				corners.push_back({vIdx, u, tv});
			}
			cursor += count * 3;
			for (int i = 2; i < count; ++i) {
				if (isFan) {
					indices << quint32(baseIdx) << quint32(baseIdx + i) << quint32(baseIdx + i - 1);
				} else if ((i & 1) == 0) {
					indices << quint32(baseIdx + i - 2) << quint32(baseIdx + i) << quint32(baseIdx + i - 1);
				} else {
					indices << quint32(baseIdx + i - 1) << quint32(baseIdx + i) << quint32(baseIdx + i - 2);
				}
			}
		}
	}

	if (indices.isEmpty() && numTris > 0 && rangeOk(bytes, ofsTris, qint64(numTris) * 12)) {
		corners.resize(numVerts);
		for (int v = 0; v < numVerts; ++v) { corners[v] = {v, 0.0f, 0.0f}; }
		for (int t = 0; t < numTris; ++t) {
			const qint64 at = ofsTris + qint64(t) * 12;
			const int a = readU16(bytes, at);
			const int b = readU16(bytes, at + 2);
			const int c = readU16(bytes, at + 4);
			if (a >= numVerts || b >= numVerts || c >= numVerts) { continue; }
			indices << quint32(a) << quint32(c) << quint32(b);
		}
	}

	if (corners.isEmpty() || indices.isEmpty()) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Kingpin MDX contains no decodable triangles.");
		return;
	}
	if (qint64(corners.size()) * numFrames > kMaxVertexSlots) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Kingpin MDX exceeds vertex slot budget.");
		return;
	}

	ModelSurface surface;
	surface.index = 0;
	surface.name = QStringLiteral("kingpin_mesh");
	surface.vertexCount = static_cast<int>(corners.size());
	surface.skinPaths = skins;
	surface.triangles.reserve(indices.size() / 3);
	for (qsizetype i = 0; i + 2 < indices.size(); i += 3) {
		surface.triangles.push_back({static_cast<int>(indices[i]), static_cast<int>(indices[i + 1]), static_cast<int>(indices[i + 2])});
	}
	surface.texCoords.reserve(corners.size());
	for (const Corner& c : corners) {
		surface.texCoords.push_back({c.u, c.tv});
	}

	QStringList frameNames;
	surface.frames.reserve(numFrames);
	for (int f = 0; f < numFrames; ++f) {
		if (!work.step()) { return; }
		const qint64 fAt = ofsFrames + qint64(f) * frameSize;
		const ModelVec3 scale{readF32(bytes, fAt), readF32(bytes, fAt + 4), readF32(bytes, fAt + 8)};
		const ModelVec3 trans{readF32(bytes, fAt + 12), readF32(bytes, fAt + 16), readF32(bytes, fAt + 20)};
		const QString name = readFixedName(bytes, fAt + 24, 16);
		frameNames << (name.isEmpty() ? QStringLiteral("frame_%1").arg(f) : name);
		const qint64 vertsAt = fAt + 40;

		ModelFrameGeometry geom;
		geom.positions.resize(corners.size());
		geom.normals.resize(corners.size());
		for (qsizetype i = 0; i < corners.size(); ++i) {
			const qint64 vAt = vertsAt + qint64(corners[i].v) * 4;
			geom.positions[i] = {
				scale.x * float(readU8(bytes, vAt + 0)) + trans.x,
				scale.y * float(readU8(bytes, vAt + 1)) + trans.y,
				scale.z * float(readU8(bytes, vAt + 2)) + trans.z
			};
			geom.normals[i] = modelAliasNormal(int(readU8(bytes, vAt + 3)));
		}
		surface.frames.push_back(std::move(geom));
	}

	mesh->surfaces.push_back(std::move(surface));
	populateFrameInfos(mesh, frameNames);
	mesh->detailLines << QCoreApplication::translate("SlopStudioModelMesh", "Kingpin IDPX v%1: %2 vertices, %3 triangles, %4 frame(s), %5 sub-object(s), skin %6 × %7")
		.arg(version).arg(numVerts).arg(mesh->surfaces.first().triangles.size()).arg(numFrames).arg(numSubObjects).arg(skinWidth).arg(skinHeight);
	mesh->geometryAvailable = true;
}

// ---------------------------------------------------------------------------
// Daikatana DKM (DKMD versions 1 and 2)
// ---------------------------------------------------------------------------

void decodeDaikatanaDkm(const QByteArray& bytes, ModelMesh* mesh, const ModelWorkControl& control)
{
	ModelWorkProgress work(control, ModelWorkPhase::Validating, &mesh->error);
	if (!work.check()) { return; }
	if (!rangeOk(bytes, 0, 100) || bytes.left(4) != QByteArrayLiteral("DKMD")) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Invalid or truncated Daikatana DKM (DKMD) header.");
		return;
	}
	const int version = readI32(bytes, 4);
	mesh->version = version;
	if (version != 1 && version != 2) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Unsupported Daikatana DKM version %1; expected version 1 or 2.").arg(version);
		return;
	}

	// Daikatana DKMD header (100 bytes):
	// 0: magic[4], 4: version, 8: origin[3] (12B), 20: framesize, 24: num_skins,
	// 28: num_xyz, 32: num_st, 36: num_tris, 40: num_glcmds, 44: num_frames,
	// 48: num_surfaces, 52: ofs_skins, 56: ofs_st, 60: ofs_tris, 64: ofs_frames,
	// 68: ofs_glcmds, 72: ofs_surfaces, 76: ofs_end.
	// Note: v1/v2 frame vertices are 4 bytes (v1: 3*u8 + u8 norm) or 5 bytes (v2: u32 packed 11/10/11 + u8 norm).
	const int frameSize = readI32(bytes, 20);
	const int numSkins = readI32(bytes, 24);
	const int numXyz = readI32(bytes, 28);
	const int numSt = readI32(bytes, 32);
	const int numTris = readI32(bytes, 36);
	const int numFrames = readI32(bytes, 44);
	const int numSurfaces = readI32(bytes, 48);
	const qint64 ofsSkins = readI32(bytes, 52);
	const qint64 ofsSt = readI32(bytes, 56);
	const qint64 ofsTris = readI32(bytes, 60);
	const qint64 ofsFrames = readI32(bytes, 64);

	const int vertStride = (version == 2) ? 5 : 4;
	if (numSkins < 0 || numSkins > kMaxSkins || numXyz <= 0 || numXyz > kMaxSurfaceVertices
		|| numSt <= 0 || numSt > kMaxSurfaceVertices || numTris <= 0 || numTris > kMaxSurfaceTriangles
		|| numFrames <= 0 || numFrames > kMaxFrames || frameSize < 40 + numXyz * vertStride) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Daikatana DKM header declares invalid counts or frame size.");
		return;
	}
	if (!rangeOk(bytes, ofsSt, qint64(numSt) * 4) || !rangeOk(bytes, ofsTris, qint64(numTris) * 12)
		|| !rangeOk(bytes, ofsFrames, qint64(numFrames) * frameSize)) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Daikatana DKM geometry or frame data is truncated.");
		return;
	}

	QStringList skins;
	if (numSkins > 0 && rangeOk(bytes, ofsSkins, qint64(numSkins) * 64)) {
		for (int i = 0; i < numSkins; ++i) {
			const QString skin = readFixedName(bytes, ofsSkins + qint64(i) * 64, 64);
			if (!skin.isEmpty()) { skins << skin; }
		}
	}

	// Combine (xyz, st) pairs from triangle records (12 bytes: 3*u16 xyz + 3*u16 st).
	QVector<QPair<int, int>> corners;
	QHash<quint64, quint32> cornerMap;
	QVector<quint32> indices;
	indices.reserve(numTris * 3);
	for (int t = 0; t < numTris; ++t) {
		if (!work.step()) { return; }
		const qint64 at = ofsTris + qint64(t) * 12;
		quint32 tri[3];
		for (int k = 0; k < 3; ++k) {
			const int v = readU16(bytes, at + k * 2);
			const int st = readU16(bytes, at + 6 + k * 2);
			if (v >= numXyz || st >= numSt) {
				mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Daikatana DKM triangle index is out of range.");
				return;
			}
			const quint64 key = (quint64(v) << 32) | quint64(st);
			auto it = cornerMap.constFind(key);
			if (it == cornerMap.cend()) {
				const quint32 idx = quint32(corners.size());
				corners.push_back({v, st});
				cornerMap.insert(key, idx);
				tri[k] = idx;
			} else {
				tri[k] = it.value();
			}
		}
		indices << tri[0] << tri[2] << tri[1];
	}
	if (qint64(corners.size()) * numFrames > kMaxVertexSlots) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Daikatana DKM exceeds vertex slot budget.");
		return;
	}

	ModelSurface surface;
	surface.index = 0;
	surface.name = QStringLiteral("dkm_mesh");
	surface.vertexCount = static_cast<int>(corners.size());
	surface.skinPaths = skins;
	surface.triangles.reserve(indices.size() / 3);
	for (qsizetype i = 0; i + 2 < indices.size(); i += 3) {
		surface.triangles.push_back({static_cast<int>(indices[i]), static_cast<int>(indices[i + 1]), static_cast<int>(indices[i + 2])});
	}
	surface.texCoords.reserve(corners.size());
	for (const auto& c : corners) {
		const qint64 stAt = ofsSt + qint64(c.second) * 4;
		const float s = float(readI16(bytes, stAt)) / 256.0f;
		const float tv = float(readI16(bytes, stAt + 2)) / 256.0f;
		surface.texCoords.push_back({s, tv});
	}

	QStringList frameNames;
	surface.frames.reserve(numFrames);
	for (int f = 0; f < numFrames; ++f) {
		if (!work.step()) { return; }
		const qint64 fAt = ofsFrames + qint64(f) * frameSize;
		const ModelVec3 scale{readF32(bytes, fAt), readF32(bytes, fAt + 4), readF32(bytes, fAt + 8)};
		const ModelVec3 trans{readF32(bytes, fAt + 12), readF32(bytes, fAt + 16), readF32(bytes, fAt + 20)};
		const QString name = readFixedName(bytes, fAt + 24, 16);
		frameNames << (name.isEmpty() ? QStringLiteral("frame_%1").arg(f) : name);
		const qint64 vertsAt = fAt + 40;

		ModelFrameGeometry geom;
		geom.positions.resize(corners.size());
		geom.normals.resize(corners.size());
		for (qsizetype i = 0; i < corners.size(); ++i) {
			const qint64 vAt = vertsAt + qint64(corners[i].first) * vertStride;
			if (version == 2) {
				const quint32 packed = readU32(bytes, vAt);
				const float rx = float(packed & 0x7FFu);
				const float ry = float((packed >> 11) & 0x3FFu);
				const float rz = float((packed >> 21) & 0x7FFu);
				geom.positions[i] = {scale.x * rx + trans.x, scale.y * ry + trans.y, scale.z * rz + trans.z};
				geom.normals[i] = modelAliasNormal(int(readU8(bytes, vAt + 4)));
			} else {
				geom.positions[i] = {
					scale.x * float(readU8(bytes, vAt + 0)) + trans.x,
					scale.y * float(readU8(bytes, vAt + 1)) + trans.y,
					scale.z * float(readU8(bytes, vAt + 2)) + trans.z
				};
				geom.normals[i] = modelAliasNormal(int(readU8(bytes, vAt + 3)));
			}
		}
		surface.frames.push_back(std::move(geom));
	}

	mesh->surfaces.push_back(std::move(surface));
	populateFrameInfos(mesh, frameNames);
	mesh->detailLines << QCoreApplication::translate("SlopStudioModelMesh", "Daikatana DKMD v%1: %2 vertices, %3 triangles, %4 frame(s), %5 surface(s)")
		.arg(version).arg(numXyz).arg(numTris).arg(numFrames).arg(std::max(1, numSurfaces));
	mesh->geometryAvailable = true;
}

// ---------------------------------------------------------------------------
// DarkPlaces DPM skeletal model (DARKPLACESMODEL type 2, big-endian)
// ---------------------------------------------------------------------------

void decodeDarkPlacesDpm(const QByteArray& bytes, ModelMesh* mesh, const ModelWorkControl& control)
{
	ModelWorkProgress work(control, ModelWorkPhase::Validating, &mesh->error);
	if (!work.check()) { return; }
	if (!rangeOk(bytes, 0, 104) || !bytes.startsWith(QByteArrayView("DARKPLACESMODEL", 15))) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Invalid or truncated DarkPlaces DPM header.");
		return;
	}
	const int type = readI32BE(bytes, 16);
	mesh->version = type;
	if (type != 2) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Unsupported DarkPlaces DPM type %1; expected type 2.").arg(type);
		return;
	}

	const int numBones = readI32BE(bytes, 56);
	const int numMeshes = readI32BE(bytes, 60);
	const int numFrames = readI32BE(bytes, 64);
	const qint64 ofsBones = readI32BE(bytes, 68);
	const qint64 ofsMeshes = readI32BE(bytes, 72);
	const qint64 ofsFrames = readI32BE(bytes, 76);

	if (numBones <= 0 || numBones > kMaxJoints || numMeshes <= 0 || numMeshes > kMaxSurfaces
		|| numFrames <= 0 || numFrames > kMaxFrames) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "DarkPlaces DPM declares invalid bone, mesh, or frame counts.");
		return;
	}
	// dpmbone_t = char name[32] + int parent + int flags (40 bytes BE)
	// dpmframe_t = char name[32] + float mins[3] + maxs[3] + yawradius + allradius + int ofs_bonepositions (68 bytes BE)
	// dpmmesh_t = char shadername[32] + int num_verts + num_tris + ofs_verts + ofs_texcoords + ofs_indices + ofs_groupids (56 bytes BE)
	if (!rangeOk(bytes, ofsBones, qint64(numBones) * 40)
		|| !rangeOk(bytes, ofsMeshes, qint64(numMeshes) * 56)
		|| !rangeOk(bytes, ofsFrames, qint64(numFrames) * 68)) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "DarkPlaces DPM header tables are truncated.");
		return;
	}

	ModelSkeleton skeleton;
	skeleton.joints.resize(numBones);
	for (int b = 0; b < numBones; ++b) {
		if (!work.step()) { return; }
		const qint64 at = ofsBones + qint64(b) * 40;
		skeleton.joints[b].name = readFixedName(bytes, at, 32);
		if (skeleton.joints[b].name.isEmpty()) { skeleton.joints[b].name = QStringLiteral("bone_%1").arg(b); }
		const int parent = readI32BE(bytes, at + 32);
		skeleton.joints[b].parent = (parent >= 0 && parent < numBones && parent != b) ? parent : -1;
	}

	// Read frames and per-frame bone 3x4 matrices.
	ModelSkeletalClip clip;
	clip.name = QStringLiteral("dpm_frames");
	clip.framesPerSecond = 20.0f;
	clip.frames.resize(numFrames);
	QStringList frameNames;
	for (int f = 0; f < numFrames; ++f) {
		if (!work.step()) { return; }
		const qint64 fAt = ofsFrames + qint64(f) * 68;
		const QString name = readFixedName(bytes, fAt, 32);
		frameNames << (name.isEmpty() ? QStringLiteral("frame_%1").arg(f) : name);
		const qint64 ofsPos = readI32BE(bytes, fAt + 64);
		if (!rangeOk(bytes, ofsPos, qint64(numBones) * 48)) {
			mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "DarkPlaces DPM frame bone matrices are truncated.");
			return;
		}
		clip.frames[f].resize(numBones);
		for (int b = 0; b < numBones; ++b) {
			const qint64 mAt = ofsPos + qint64(b) * 48;
			ModelJointMatrix mat;
			for (int k = 0; k < 12; ++k) {
				mat.m[k] = readF32BE(bytes, mAt + k * 4);
			}
			clip.frames[f][b] = isFinite(mat) ? mat : ModelJointMatrix{};
		}
	}
	for (int b = 0; b < numBones; ++b) {
		skeleton.joints[b].bind = clip.frames.first().at(b);
	}
	skeleton.clips.push_back(std::move(clip));

	// Read meshes.
	for (int m = 0; m < numMeshes; ++m) {
		if (!work.step()) { return; }
		const qint64 mAt = ofsMeshes + qint64(m) * 56;
		const QString shader = readFixedName(bytes, mAt, 32);
		const int numVerts = readI32BE(bytes, mAt + 32);
		const int numTris = readI32BE(bytes, mAt + 36);
		const qint64 ofsVerts = readI32BE(bytes, mAt + 40);
		const qint64 ofsTexCoords = readI32BE(bytes, mAt + 44);
		const qint64 ofsIndices = readI32BE(bytes, mAt + 48);
		if (numVerts <= 0 || numVerts > kMaxSurfaceVertices || numTris <= 0 || numTris > kMaxSurfaceTriangles) { continue; }
		if (!rangeOk(bytes, ofsTexCoords, qint64(numVerts) * 8) || !rangeOk(bytes, ofsIndices, qint64(numTris) * 12)) {
			mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "DarkPlaces DPM mesh UV or index block is truncated.");
			return;
		}

		ModelSurface surface;
		surface.index = m;
		surface.name = shader.isEmpty() ? QStringLiteral("mesh_%1").arg(m) : shader;
		surface.vertexCount = numVerts;
		if (!shader.isEmpty()) { surface.skinPaths << shader; }
		surface.texCoords.resize(numVerts);
		for (int v = 0; v < numVerts; ++v) {
			surface.texCoords[v] = {readF32BE(bytes, ofsTexCoords + qint64(v) * 8), readF32BE(bytes, ofsTexCoords + qint64(v) * 8 + 4)};
		}
		surface.triangles.reserve(numTris);
		for (int t = 0; t < numTris; ++t) {
			const int a = readI32BE(bytes, ofsIndices + qint64(t) * 12);
			const int b = readI32BE(bytes, ofsIndices + qint64(t) * 12 + 4);
			const int c = readI32BE(bytes, ofsIndices + qint64(t) * 12 + 8);
			if (a < 0 || a >= numVerts || b < 0 || b >= numVerts || c < 0 || c >= numVerts) { continue; }
			surface.triangles.push_back({a, c, b});
		}

		// Variable-length dpmvertex_t stream: int numbones; dpmbonevert_t[numbones] (32 bytes each: origin[3], influence, normal[3], bonenum).
		surface.skinning.first.resize(numVerts);
		surface.skinning.count.resize(numVerts);
		qint64 vCursor = ofsVerts;
		for (int v = 0; v < numVerts; ++v) {
			if (!work.step()) { return; }
			if (!rangeOk(bytes, vCursor, 4)) {
				mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "DarkPlaces DPM vertex stream is truncated.");
				return;
			}
			const int boneCount = readI32BE(bytes, vCursor);
			vCursor += 4;
			if (boneCount <= 0 || boneCount > kMaxInfluencesPerVertex || !rangeOk(bytes, vCursor, qint64(boneCount) * 32)) {
				mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "DarkPlaces DPM vertex bone weights are invalid or truncated.");
				return;
			}
			surface.skinning.first[v] = static_cast<int>(surface.skinning.influences.size());
			surface.skinning.count[v] = boneCount;
			for (int k = 0; k < boneCount; ++k) {
				const qint64 bAt = vCursor + qint64(k) * 32;
				ModelJointInfluence inf;
				inf.offset = {readF32BE(bytes, bAt), readF32BE(bytes, bAt + 4), readF32BE(bytes, bAt + 8)};
				inf.weight = readF32BE(bytes, bAt + 12);
				inf.normalOffset = normalizeVec({readF32BE(bytes, bAt + 16), readF32BE(bytes, bAt + 20), readF32BE(bytes, bAt + 24)});
				const int boneIdx = readI32BE(bytes, bAt + 28);
				inf.joint = (boneIdx >= 0 && boneIdx < numBones) ? boneIdx : 0;
				surface.skinning.influences.push_back(inf);
			}
			vCursor += qint64(boneCount) * 32;
		}
		mesh->surfaces.push_back(std::move(surface));
	}

	if (mesh->surfaces.isEmpty()) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "DarkPlaces DPM contains no decodable meshes.");
		return;
	}
	mesh->skeleton = std::move(skeleton);
	if (!bakeModelSkeleton(mesh, ModelSkeletonBakeOptions{}, &mesh->error, control)) {
		if (mesh->error.isEmpty()) {
			mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Unable to bake DarkPlaces DPM skeletal frames.");
		}
		return;
	}
	for (qsizetype i = 0; i < mesh->frames.size() && i < frameNames.size(); ++i) {
		mesh->frames[i].name = frameNames.at(i);
	}
	mesh->detailLines << QCoreApplication::translate("SlopStudioModelMesh", "DarkPlaces DPM type 2: %1 bone(s), %2 mesh(es), %3 frame(s)")
		.arg(numBones).arg(mesh->surfaces.size()).arg(numFrames);
	mesh->geometryAvailable = true;
}

} // namespace slopstudio::model_formats
