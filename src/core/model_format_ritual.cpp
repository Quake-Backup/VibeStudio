// SPDX-License-Identifier: GPL-3.0-only
// Ritual Entertainment / UberTools model formats:
// - TAN ("TAN " version 2): FAKK2 / Medal of Honor: Allied Assault vertex-animated models.
// - SKB ("SKL " versions 3-4): Heavy Metal: F.A.K.K. 2 / American McGee's Alice skeletal meshes.
// - SKD ("SKMD" versions 5-6): Medal of Honor: Allied Assault skeletal meshes.
// Layouts derived from public UberTools/OpenMoHAA format documentation and PakFu
// src/formats/model.cpp (revision 13111e4c07513548a29fd7eb74fc9d004c44aa59); see docs/CREDITS.md.
#include "core/model_decode_issues.h"
#include "core/model_formats_p.h"

#include <QCoreApplication>

#include <algorithm>
#include <cmath>

namespace slopstudio::model_formats {
namespace {

constexpr double kPi = 3.14159265358979323846;

ModelVec3 tanLatLongNormal(quint16 packed)
{
	const double lat = double((packed >> 8) & 0xff) * (2.0 * kPi) / 256.0;
	const double lng = double(packed & 0xff) * (2.0 * kPi) / 256.0;
	return ModelVec3{float(std::cos(lat) * std::sin(lng)), float(std::sin(lat) * std::sin(lng)), float(std::cos(lng))};
}

void decodeRitualSkelMesh(const QByteArray& bytes, const QByteArray& expectedIdent, int verA, int verB, const QString& label,
	ModelMesh* mesh, const ModelWorkControl& control)
{
	ModelWorkProgress work(control, ModelWorkPhase::Validating, &mesh->error);
	if (!work.check()) { return; }
	if (!rangeOk(bytes, 0, 148) || bytes.left(4) != expectedIdent) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The %1 header is truncated or has an invalid signature.").arg(label);
		return;
	}
	mesh->version = readI32(bytes, 4);
	if (mesh->version != verA && mesh->version != verB) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Unsupported %1 version %2 (expected %3 or %4).")
			.arg(label).arg(mesh->version).arg(verA).arg(verB);
		return;
	}
	const QString internalName = readFixedName(bytes, 8, 64);
	const int numSurfaces = readI32(bytes, 72);
	const int numBones = readI32(bytes, 76);
	const qint64 ofsSurfaces = readI32(bytes, 84);
	const qint64 ofsEnd = readI32(bytes, 88);

	if (numSurfaces <= 0 || numSurfaces > kMaxSurfaces || numBones < 0 || numBones > kMaxJoints * 4) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The %1 header declares counts outside the supported range.").arg(label);
		return;
	}
	if (ofsSurfaces < 148 || ofsSurfaces >= bytes.size() || ofsEnd <= ofsSurfaces || ofsEnd > bytes.size()) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The %1 header offsets are out of bounds.").arg(label);
		return;
	}

	float meshScale = 0.52f;
	if (mesh->version >= 6 && rangeOk(bytes, 148, 4)) {
		const float scale = readF32(bytes, 148);
		if (std::isfinite(scale) && scale > 0.0f) { meshScale = scale * 0.52f; }
	}
	if (!internalName.isEmpty()) {
		mesh->detailLines << QCoreApplication::translate("SlopStudioModelMesh", "Internal name: %1").arg(internalName);
	}
	mesh->detailLines << QCoreApplication::translate("SlopStudioModelMesh", "Declared bones: %1 · Surfaces: %2 · Mesh scale: %3")
		.arg(numBones).arg(numSurfaces).arg(double(meshScale), 0, 'f', 3);

	ModelFrameInfo bindFrame;
	bindFrame.index = 0;
	bindFrame.name = QStringLiteral("bind");
	mesh->frames.append(bindFrame);

	constexpr qint64 kSurfHeaderSize = 100;
	const bool hasMorphs = mesh->version >= 5;
	qint64 surfOff = ofsSurfaces;
	for (int s = 0; s < numSurfaces; ++s) {
		if (!work.step()) { return; }
		if (surfOff + kSurfHeaderSize > ofsEnd) {
			mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "%1 surface %2 header is out of bounds.").arg(label).arg(s);
			return;
		}
		const QString surfName = readFixedName(bytes, surfOff + 4, 64);
		const int numTris = readI32(bytes, surfOff + 68);
		const int numVerts = readI32(bytes, surfOff + 72);
		const qint64 ofsTris = readI32(bytes, surfOff + 80);
		const qint64 ofsVerts = readI32(bytes, surfOff + 84);
		const qint64 ofsSurfEnd = readI32(bytes, surfOff + 92);

		if (numVerts <= 0 || numVerts > kMaxSurfaceVertices || numTris < 0 || numTris > kMaxSurfaceTriangles || ofsSurfEnd <= kSurfHeaderSize) {
			mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "%1 surface %2 declares invalid counts.").arg(label).arg(s);
			return;
		}
		const qint64 surfEnd = surfOff + ofsSurfEnd;
		if (surfEnd > ofsEnd) {
			mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "%1 surface %2 exceeds file bounds.").arg(label).arg(s);
			return;
		}

		ModelSurface surface;
		surface.index = mesh->surfaces.size();
		surface.name = surfName.isEmpty() ? QStringLiteral("surface%1").arg(surface.index) : surfName;
		surface.vertexCount = numVerts;
		surface.texCoords.reserve(numVerts);
		ModelFrameGeometry geom;
		geom.positions.reserve(numVerts);
		geom.normals.reserve(numVerts);

		qint64 vptr = surfOff + ofsVerts;
		const qint64 vertexBaseBytes = hasMorphs ? 28 : 24;
		for (int v = 0; v < numVerts; ++v) {
			if ((v & 255) == 0 && !work.step()) { return; }
			if (vptr < surfOff || vptr + vertexBaseBytes > surfEnd) {
				mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "%1 surface %2 vertices are truncated.").arg(label).arg(s);
				return;
			}
			const float nx = readF32(bytes, vptr);
			const float ny = readF32(bytes, vptr + 4);
			const float nz = readF32(bytes, vptr + 8);
			const float tu = readF32(bytes, vptr + 12);
			const float tv = readF32(bytes, vptr + 16);
			const int numWeights = readI32(bytes, vptr + 20);
			const int numMorphs = hasMorphs ? readI32(bytes, vptr + 24) : 0;
			if (numWeights < 0 || numWeights > kMaxInfluencesPerVertex * 2 || numMorphs < 0 || numMorphs > 65536) {
				mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "%1 surface %2 vertex %3 has invalid weight or morph counts.")
					.arg(label).arg(s).arg(v);
				return;
			}
			const qint64 weightsOff = vptr + vertexBaseBytes + qint64(numMorphs) * 16;
			const qint64 weightBytes = qint64(numWeights) * 20;
			if (weightsOff + weightBytes > surfEnd) {
				mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "%1 surface %2 vertex %3 weights exceed surface bounds.")
					.arg(label).arg(s).arg(v);
				return;
			}
			ModelVec3 pos{0.0f, 0.0f, 0.0f};
			float totalW = 0.0f;
			for (int w = 0; w < numWeights; ++w) {
				const qint64 wo = weightsOff + qint64(w) * 20;
				const float bw = readF32(bytes, wo + 4);
				const float ox = readF32(bytes, wo + 8);
				const float oy = readF32(bytes, wo + 12);
				const float oz = readF32(bytes, wo + 16);
				if (std::isfinite(bw) && bw > 0.0f && std::isfinite(ox) && std::isfinite(oy) && std::isfinite(oz)) {
					pos.x += ox * bw; pos.y += oy * bw; pos.z += oz * bw;
					totalW += bw;
				}
			}
			if (totalW <= 0.0f && numWeights > 0) {
				pos.x = readF32(bytes, weightsOff + 8);
				pos.y = readF32(bytes, weightsOff + 12);
				pos.z = readF32(bytes, weightsOff + 16);
			}
			pos.x *= meshScale; pos.y *= meshScale; pos.z *= meshScale;
			ModelVec3 norm{std::isfinite(nx) ? nx : 0.0f, std::isfinite(ny) ? ny : 0.0f, std::isfinite(nz) ? nz : 1.0f};
			const float nLen = std::sqrt(norm.x * norm.x + norm.y * norm.y + norm.z * norm.z);
			if (nLen > 1e-6f) { norm.x /= nLen; norm.y /= nLen; norm.z /= nLen; }
			else { norm = {0.0f, 0.0f, 1.0f}; }

			geom.positions.append(isFinite(pos) ? pos : ModelVec3{});
			geom.normals.append(norm);
			surface.texCoords.append(ModelTexCoord{std::isfinite(tu) ? tu : 0.0f, std::isfinite(tv) ? tv : 0.0f});
			vptr = weightsOff + weightBytes;
		}
		surface.frames.append(std::move(geom));

		const qint64 triOff = surfOff + ofsTris;
		if (triOff < surfOff || triOff + qint64(numTris) * 12 > surfEnd) {
			mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "%1 surface %2 triangles are out of bounds.").arg(label).arg(s);
			return;
		}
		surface.triangles.reserve(numTris);
		for (int t = 0; t < numTris; ++t) {
			const int a = readI32(bytes, triOff + qint64(t) * 12);
			const int b = readI32(bytes, triOff + qint64(t) * 12 + 4);
			const int c = readI32(bytes, triOff + qint64(t) * 12 + 8);
			if (a >= 0 && a < numVerts && b >= 0 && b < numVerts && c >= 0 && c < numVerts) {
				surface.triangles.append(ModelTriangle{a, c, b});
			}
		}
		mesh->surfaces.append(std::move(surface));
		surfOff = surfEnd;
		if (surfOff >= ofsEnd) { break; }
	}
	if (mesh->surfaces.isEmpty()) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "%1 contains no decodable surfaces.").arg(label);
		return;
	}
	mesh->geometryAvailable = true;
}

} // namespace

void decodeTan(const QByteArray& bytes, ModelMesh* mesh, const ModelWorkControl& control)
{
	ModelWorkProgress work(control, ModelWorkPhase::Validating, &mesh->error);
	if (!work.check()) { return; }
	constexpr qint64 kTanHeaderSize = 176;
	if (!rangeOk(bytes, 0, kTanHeaderSize) || bytes.left(4) != QByteArrayLiteral("TAN ")) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The TAN header is truncated or has an invalid signature.");
		return;
	}
	mesh->version = readI32(bytes, 4);
	if (mesh->version != 2) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Unsupported TAN version %1; only version 2 is decoded.").arg(mesh->version);
		return;
	}
	const QString internalName = readFixedName(bytes, 8, 64);
	const int numFrames = readI32(bytes, 72);
	const int numTags = readI32(bytes, 76);
	const int numSurfaces = readI32(bytes, 80);
	const float totalTime = readF32(bytes, 84);
	const qint64 ofsFrames = readI32(bytes, 100);
	const qint64 ofsSurfaces = readI32(bytes, 104);
	const qint64 ofsEnd = readI32(bytes, 172);

	if (numFrames <= 0 || numFrames > kMaxFrames || numSurfaces <= 0 || numSurfaces > kMaxSurfaces || numTags < 0 || numTags > kMaxTags) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The TAN header declares counts outside the supported range.");
		return;
	}
	if (ofsEnd < kTanHeaderSize || ofsEnd > bytes.size() || !rangeOk(bytes, ofsFrames, qint64(numFrames) * 48) || ofsSurfaces < kTanHeaderSize || ofsSurfaces > ofsEnd) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The TAN header offsets are out of bounds.");
		return;
	}
	if (!internalName.isEmpty()) {
		mesh->detailLines << QCoreApplication::translate("SlopStudioModelMesh", "Internal name: %1").arg(internalName);
	}
	if (std::isfinite(totalTime) && totalTime > 0.0f) {
		mesh->detailLines << QCoreApplication::translate("SlopStudioModelMesh", "Declared duration: %1 s").arg(double(totalTime), 0, 'f', 3);
	}

	struct TanFrameTransform {
		float scale[3]{};
		float offset[3]{};
	};
	QVector<TanFrameTransform> frameTransforms(numFrames);
	mesh->frames.reserve(numFrames);
	for (int f = 0; f < numFrames; ++f) {
		if (!work.step()) { return; }
		const qint64 fb = ofsFrames + qint64(f) * 48;
		ModelFrameInfo info;
		info.index = f;
		readVec3(bytes, fb, &info.mins);
		readVec3(bytes, fb + 12, &info.maxs);
		info.name = QStringLiteral("frame_%1").arg(f);
		for (int a = 0; a < 3; ++a) {
			frameTransforms[f].scale[a] = readF32(bytes, fb + 24 + a * 4);
			frameTransforms[f].offset[a] = readF32(bytes, fb + 36 + a * 4);
		}
		mesh->frames.append(info);
	}

	constexpr qint64 kTanSurfHeaderSize = 104;
	qint64 surfOff = ofsSurfaces;
	qint64 totalSlots = 0;
	for (int s = 0; s < numSurfaces; ++s) {
		if (!work.step()) { return; }
		if (surfOff + kTanSurfHeaderSize > ofsEnd || bytes.mid(qsizetype(surfOff), 4) != QByteArrayLiteral("TAN ")) {
			mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "TAN surface %1 header is invalid or truncated.").arg(s);
			return;
		}
		const QString surfName = readFixedName(bytes, surfOff + 4, 64);
		const int surfFrames = readI32(bytes, surfOff + 68);
		const int numVerts = readI32(bytes, surfOff + 72);
		const int numTris = readI32(bytes, surfOff + 80);
		const qint64 ofsTris = readI32(bytes, surfOff + 84);
		const qint64 ofsSt = readI32(bytes, surfOff + 92);
		const qint64 ofsXyz = readI32(bytes, surfOff + 96);
		const qint64 ofsSurfEnd = readI32(bytes, surfOff + 100);

		if (surfFrames <= 0 || numVerts <= 0 || numVerts > kMaxSurfaceVertices || numTris < 0 || numTris > kMaxSurfaceTriangles || ofsSurfEnd <= kTanSurfHeaderSize) {
			mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "TAN surface %1 declares invalid counts.").arg(s);
			return;
		}
		const qint64 surfEnd = surfOff + ofsSurfEnd;
		const int usableFrames = std::min(surfFrames, numFrames);
		if (surfEnd > ofsEnd || totalSlots + qint64(numVerts) * usableFrames > kMaxVertexSlots) {
			mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "TAN surface %1 exceeds bounds or vertex budget.").arg(s);
			return;
		}
		totalSlots += qint64(numVerts) * usableFrames;

		const qint64 triOff = surfOff + ofsTris;
		const qint64 stOff = surfOff + ofsSt;
		const qint64 xyzOff = surfOff + ofsXyz;
		if (triOff < surfOff || triOff + qint64(numTris) * 12 > surfEnd
			|| stOff < surfOff || stOff + qint64(numVerts) * 8 > surfEnd
			|| xyzOff < surfOff || xyzOff + qint64(numVerts) * qint64(usableFrames) * 8 > surfEnd) {
			mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "TAN surface %1 data blocks are out of bounds.").arg(s);
			return;
		}

		ModelSurface surface;
		surface.index = mesh->surfaces.size();
		surface.name = surfName.isEmpty() ? QStringLiteral("surface%1").arg(surface.index) : surfName;
		surface.vertexCount = numVerts;
		surface.texCoords.reserve(numVerts);
		for (int v = 0; v < numVerts; ++v) {
			const float u = readF32(bytes, stOff + qint64(v) * 8);
			const float tv = readF32(bytes, stOff + qint64(v) * 8 + 4);
			surface.texCoords.append(ModelTexCoord{std::isfinite(u) ? u : 0.0f, std::isfinite(tv) ? tv : 0.0f});
		}
		surface.triangles.reserve(numTris);
		for (int t = 0; t < numTris; ++t) {
			const int a = readI32(bytes, triOff + qint64(t) * 12);
			const int b = readI32(bytes, triOff + qint64(t) * 12 + 4);
			const int c = readI32(bytes, triOff + qint64(t) * 12 + 8);
			if (a >= 0 && a < numVerts && b >= 0 && b < numVerts && c >= 0 && c < numVerts) {
				surface.triangles.append(ModelTriangle{a, c, b});
			}
		}
		surface.frames.reserve(numFrames);
		for (int f = 0; f < usableFrames; ++f) {
			if (!work.step()) { return; }
			ModelFrameGeometry geom;
			geom.positions.resize(numVerts);
			geom.normals.resize(numVerts);
			const auto& tf = frameTransforms[f];
			const qint64 fBase = xyzOff + qint64(f) * qint64(numVerts) * 8;
			for (int v = 0; v < numVerts; ++v) {
				const qint64 vb = fBase + qint64(v) * 8;
				const float px = float(readU16(bytes, vb)) * tf.scale[0] + tf.offset[0];
				const float py = float(readU16(bytes, vb + 2)) * tf.scale[1] + tf.offset[1];
				const float pz = float(readU16(bytes, vb + 4)) * tf.scale[2] + tf.offset[2];
				geom.positions[v] = ModelVec3{std::isfinite(px) ? px : 0.0f, std::isfinite(py) ? py : 0.0f, std::isfinite(pz) ? pz : 0.0f};
				geom.normals[v] = tanLatLongNormal(readU16(bytes, vb + 6));
			}
			surface.frames.append(std::move(geom));
		}
		while (surface.frames.size() < numFrames && !surface.frames.isEmpty()) {
			surface.frames.append(surface.frames.last());
		}
		mesh->surfaces.append(std::move(surface));
		surfOff = surfEnd;
		if (surfOff >= ofsEnd) { break; }
	}
	if (mesh->surfaces.isEmpty()) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "TAN contains no decodable surfaces.");
		return;
	}
	mesh->animations = modelAnimationsFromFrameNames(mesh->frames);
	mesh->geometryAvailable = true;
}

void decodeSkb(const QByteArray& bytes, ModelMesh* mesh, const ModelWorkControl& control)
{
	decodeRitualSkelMesh(bytes, QByteArrayLiteral("SKL "), 3, 4, QStringLiteral("SKB"), mesh, control);
}

void decodeSkd(const QByteArray& bytes, ModelMesh* mesh, const ModelWorkControl& control)
{
	decodeRitualSkelMesh(bytes, QByteArrayLiteral("SKMD"), 5, 6, QStringLiteral("SKD"), mesh, control);
}

} // namespace slopstudio::model_formats
