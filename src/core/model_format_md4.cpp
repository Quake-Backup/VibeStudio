// SPDX-License-Identifier: GPL-3.0-only
// Quake III Arena skeletal MD4 ("IDP4" version 1).
// Layout derived from public idTech3 md4.h / qfiles.h and PakFu src/formats/model.cpp
// (revision 13111e4c07513548a29fd7eb74fc9d004c44aa59); see docs/CREDITS.md.
#include "core/model_decode_issues.h"
#include "core/model_formats_p.h"
#include "core/model_skeleton.h"

#include <QCoreApplication>
#include <QSet>

#include <algorithm>
#include <cmath>

namespace slopstudio::model_formats {

void decodeMd4(const QByteArray& bytes, ModelMesh* mesh, const ModelWorkControl& control)
{
	ModelWorkProgress work(control, ModelWorkPhase::Validating, &mesh->error);
	if (!work.check()) { return; }
	if (!rangeOk(bytes, 0, 96) || bytes.left(4) != QByteArrayLiteral("IDP4")) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The MD4 header is truncated or has an invalid signature.");
		return;
	}
	mesh->version = readI32(bytes, 4);
	if (mesh->version != 1) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Unsupported MD4 version %1; only IDP4 version 1 is decoded.").arg(mesh->version);
		return;
	}
	const QString internalName = readFixedName(bytes, 8, 64);
	const int numFrames = readI32(bytes, 72);
	const int numBones = readI32(bytes, 76);
	const qint64 ofsFrames = readI32(bytes, 80);
	const int numLods = readI32(bytes, 84);
	const qint64 ofsLods = readI32(bytes, 88);
	const qint64 ofsEnd = readI32(bytes, 92);

	if (numFrames <= 0 || numFrames > kMaxFrames || numBones <= 0 || numBones > kMaxJoints || numLods <= 0 || numLods > 64) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The MD4 header declares counts outside the supported range.");
		return;
	}
	if (ofsEnd < 96 || ofsEnd > bytes.size() || ofsFrames < 96 || ofsLods < 96 || ofsLods + 12 > ofsEnd) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The MD4 header offsets are out of bounds.");
		return;
	}
	constexpr qint64 kFrameFixedBytes = 56;
	constexpr qint64 kBoneMatrixBytes = 48;
	const qint64 frameStride = kFrameFixedBytes + qint64(numBones) * kBoneMatrixBytes;
	if (!rangeOk(bytes, ofsFrames, frameStride * numFrames)) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The MD4 frame table exceeds the file size.");
		return;
	}

	if (!internalName.isEmpty()) {
		mesh->detailLines << QCoreApplication::translate("SlopStudioModelMesh", "Internal name: %1").arg(internalName);
	}
	mesh->detailLines << QCoreApplication::translate("SlopStudioModelMesh", "Bones: %1 · Frames: %2 · LODs: %3").arg(numBones).arg(numFrames).arg(numLods);

	// Read all frames' bone matrices (MD4 has no explicit parent table; bones are roots).
	QVector<QVector<ModelJointMatrix>> framePoses(numFrames, QVector<ModelJointMatrix>(numBones));
	QStringList frameNames;
	frameNames.reserve(numFrames);
	for (int f = 0; f < numFrames; ++f) {
		if (!work.step()) { return; }
		const qint64 fBase = ofsFrames + qint64(f) * frameStride;
		frameNames << readFixedName(bytes, fBase + 40, 16);
		for (int b = 0; b < numBones; ++b) {
			const qint64 bBase = fBase + kFrameFixedBytes + qint64(b) * kBoneMatrixBytes;
			ModelJointMatrix mat;
			for (int i = 0; i < 12; ++i) {
				mat.m[i] = readF32(bytes, bBase + i * 4);
			}
			if (!isFinite(mat)) {
				mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "MD4 frame %1 bone %2 contains non-finite matrix values.").arg(f).arg(b);
				return;
			}
			framePoses[f][b] = mat;
		}
	}

	mesh->skeleton.joints.reserve(numBones);
	for (int b = 0; b < numBones; ++b) {
		ModelJoint joint;
		joint.name = QStringLiteral("bone_%1").arg(b);
		joint.parent = -1;
		joint.bind = framePoses[0][b];
		mesh->skeleton.joints.append(joint);
	}
	if (numFrames > 1) {
		ModelSkeletalClip clip;
		clip.name = QStringLiteral("md4_anim");
		clip.framesPerSecond = 20.0;
		clip.frames.reserve(numFrames);
		for (int f = 0; f < numFrames; ++f) {
			clip.frames.append(framePoses[f]);
		}
		mesh->skeleton.clips.append(std::move(clip));
	}

	// Read LOD 0 header (accepting both LOD-relative and absolute offsets as tools vary).
	const int lodNumSurfaces = readI32(bytes, ofsLods);
	const qint64 lodOfsSurfaces = readI32(bytes, ofsLods + 4);
	const qint64 lodOfsEnd = readI32(bytes, ofsLods + 8);
	if (lodNumSurfaces <= 0 || lodNumSurfaces > kMaxSurfaces || lodOfsSurfaces <= 0 || lodOfsEnd <= 0) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The MD4 LOD header values are invalid.");
		return;
	}
	qint64 surfOff = ofsLods + lodOfsSurfaces;
	qint64 lodEnd = ofsLods + lodOfsEnd;
	if (!(lodEnd > ofsLods && lodEnd <= ofsEnd && surfOff >= ofsLods && surfOff < lodEnd)) {
		// Fallback for tools writing absolute offsets inside md4LOD_t.
		if (lodOfsEnd > ofsLods && lodOfsEnd <= ofsEnd && lodOfsSurfaces >= ofsLods && lodOfsSurfaces < lodOfsEnd) {
			surfOff = lodOfsSurfaces;
			lodEnd = lodOfsEnd;
		} else {
			mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The MD4 LOD offsets are out of bounds.");
			return;
		}
	}

	constexpr qint64 kSurfHeaderBytes = 168;
	QSet<QString> seenSkins;
	for (int s = 0; s < lodNumSurfaces; ++s) {
		if (!work.step()) { return; }
		if (surfOff + kSurfHeaderBytes > lodEnd || bytes.mid(qsizetype(surfOff), 4) != QByteArrayLiteral("IDP4")) {
			mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "MD4 surface %1 header is invalid or truncated.").arg(s);
			return;
		}
		const QString surfName = readFixedName(bytes, surfOff + 4, 64);
		const QString shaderName = readFixedName(bytes, surfOff + 68, 64);
		const int numVerts = readI32(bytes, surfOff + 140);
		const qint64 ofsVerts = readI32(bytes, surfOff + 144);
		const int numTris = readI32(bytes, surfOff + 148);
		const qint64 ofsTris = readI32(bytes, surfOff + 152);
		const int numBoneRefs = readI32(bytes, surfOff + 156);
		const qint64 ofsBoneRefs = readI32(bytes, surfOff + 160);
		const qint64 ofsSurfEnd = readI32(bytes, surfOff + 164);

		if (numVerts <= 0 || numVerts > kMaxSurfaceVertices || numTris < 0 || numTris > kMaxSurfaceTriangles
			|| numBoneRefs < 0 || numBoneRefs > kMaxJoints || ofsSurfEnd <= kSurfHeaderBytes) {
			mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "MD4 surface %1 declares invalid counts.").arg(s);
			return;
		}
		const qint64 surfEnd = surfOff + ofsSurfEnd;
		if (surfEnd > lodEnd || surfEnd > ofsEnd) {
			mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "MD4 surface %1 exceeds file bounds.").arg(s);
			return;
		}
		const qint64 boneRefOff = surfOff + ofsBoneRefs;
		if (boneRefOff < surfOff || boneRefOff + qint64(numBoneRefs) * 4 > surfEnd) {
			mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "MD4 surface %1 bone references are out of bounds.").arg(s);
			return;
		}
		QVector<int> boneRefs(numBoneRefs);
		for (int i = 0; i < numBoneRefs; ++i) { boneRefs[i] = readI32(bytes, boneRefOff + qint64(i) * 4); }

		ModelSurface surface;
		surface.index = mesh->surfaces.size();
		surface.name = surfName.isEmpty() ? QStringLiteral("surface%1").arg(surface.index) : surfName;
		surface.vertexCount = numVerts;
		if (!shaderName.isEmpty()) {
			surface.skinPaths.append(shaderName);
			if (!seenSkins.contains(shaderName)) { seenSkins.insert(shaderName); mesh->skinPaths.append(shaderName); }
		}
		surface.texCoords.reserve(numVerts);
		surface.skinning.first.reserve(numVerts);
		surface.skinning.count.reserve(numVerts);

		qint64 vptr = surfOff + ofsVerts;
		if (vptr < surfOff || vptr >= surfEnd) {
			mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "MD4 surface %1 vertex offset is invalid.").arg(s);
			return;
		}
		for (int v = 0; v < numVerts; ++v) {
			if ((v & 255) == 0 && !work.step()) { return; }
			if (vptr + 24 > surfEnd) {
				mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "MD4 surface %1 vertices are truncated.").arg(s);
				return;
			}
			const ModelVec3 normal{readF32(bytes, vptr), readF32(bytes, vptr + 4), readF32(bytes, vptr + 8)};
			const float u = readF32(bytes, vptr + 12);
			const float tv = readF32(bytes, vptr + 16);
			const int numWeights = readI32(bytes, vptr + 20);
			if (numWeights < 0 || numWeights > kMaxInfluencesPerVertex || vptr + 24 + qint64(numWeights) * 20 > surfEnd) {
				mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "MD4 surface %1 vertex %2 has invalid weights.").arg(s).arg(v);
				return;
			}
			surface.texCoords.append(ModelTexCoord{std::isfinite(u) ? u : 0.0f, std::isfinite(tv) ? tv : 0.0f});
			surface.skinning.first.append(int(surface.skinning.influences.size()));
			int added = 0;
			for (int w = 0; w < numWeights; ++w) {
				const qint64 wo = vptr + 24 + qint64(w) * 20;
				const int boneIdx = readI32(bytes, wo);
				const float weight = readF32(bytes, wo + 4);
				const ModelVec3 offset{readF32(bytes, wo + 8), readF32(bytes, wo + 12), readF32(bytes, wo + 16)};
				int globalBone = boneIdx;
				if (boneIdx >= 0 && boneIdx < boneRefs.size() && boneRefs[boneIdx] >= 0 && boneRefs[boneIdx] < numBones) {
					globalBone = boneRefs[boneIdx];
				}
				if (globalBone >= 0 && globalBone < numBones && std::isfinite(weight) && weight > 0.0f && isFinite(offset)) {
					ModelJointInfluence inf;
					inf.joint = globalBone;
					inf.weight = weight;
					inf.offset = offset;
					inf.normalOffset = isFinite(normal) ? normal : ModelVec3{0.0f, 0.0f, 1.0f};
					surface.skinning.influences.append(inf);
					++added;
				}
			}
			if (added == 0) {
				ModelJointInfluence inf;
				inf.joint = 0;
				inf.weight = 1.0f;
				surface.skinning.influences.append(inf);
				added = 1;
			}
			surface.skinning.count.append(added);
			vptr += 24 + qint64(numWeights) * 20;
		}

		const qint64 triOff = surfOff + ofsTris;
		if (triOff < surfOff || triOff + qint64(numTris) * 12 > surfEnd) {
			mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "MD4 surface %1 triangles are out of bounds.").arg(s);
			return;
		}
		surface.triangles.reserve(numTris);
		for (int t = 0; t < numTris; ++t) {
			const int a = readI32(bytes, triOff + qint64(t) * 12);
			const int b = readI32(bytes, triOff + qint64(t) * 12 + 4);
			const int c = readI32(bytes, triOff + qint64(t) * 12 + 8);
			if (a >= 0 && a < numVerts && b >= 0 && b < numVerts && c >= 0 && c < numVerts) {
				// idTech3 uses CW front faces; emit CCW for the studio mesh.
				surface.triangles.append(ModelTriangle{a, c, b});
			}
		}
		mesh->surfaces.append(std::move(surface));
		surfOff = surfEnd;
		if (surfOff >= lodEnd) { break; }
	}
	if (mesh->surfaces.isEmpty()) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "MD4 contains no decodable surfaces.");
		return;
	}
	mesh->skinCount = int(mesh->skinPaths.size());
	mesh->geometryAvailable = true;
	if (!bakeModelSkeleton(mesh, ModelSkeletonBakeOptions{}, &mesh->error, control)) { return; }
}

} // namespace slopstudio::model_formats
