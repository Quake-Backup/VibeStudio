// SPDX-License-Identifier: GPL-3.0-only
// Doom 3 BFG / RBDOOM-3-BFG binary LightWave / static render model (.blwo).
// Layout derived from Doom 3 BFG GPLv3 idRenderModelStatic::LoadBinaryModel and
// PakFu src/formats/model.cpp load_blwo (revision 13111e4c07513548a29fd7eb74fc9d004c44aa59).
// See docs/CREDITS.md.
#include "core/model_decode_issues.h"
#include "core/model_formats_p.h"

#include <QCoreApplication>
#include <QSet>

#include <cmath>
#include <limits>

namespace slopstudio::model_formats {
namespace {

constexpr quint32 kBlwoMagic108 = (quint32('B') << 24) | (quint32('R') << 16) | (quint32('M') << 8) | 108u;
constexpr quint32 kBlwoMagic110 = (quint32('B') << 24) | (quint32('R') << 16) | (quint32('M') << 8) | 110u;

struct BlwoReader {
	const QByteArray* bytes = nullptr;
	qint64 pos = 0;

	bool canRead(qint64 n) const { return n >= 0 && bytes && rangeOk(*bytes, pos, n); }
	bool skip(qint64 n) { if (!canRead(n)) { return false; } pos += n; return true; }
	bool u8(quint8* out) { if (!canRead(1)) { return false; } *out = readU8(*bytes, pos); pos += 1; return true; }
	bool boolBe(bool* out) { quint8 v = 0; if (!u8(&v)) { return false; } *out = v != 0; return true; }
	bool u16Be(quint16* out) { if (!canRead(2)) { return false; } *out = readU16BE(*bytes, pos); pos += 2; return true; }
	bool u32Be(quint32* out) { if (!canRead(4)) { return false; } *out = readU32BE(*bytes, pos); pos += 4; return true; }
	bool i32Be(qint32* out) { quint32 v = 0; if (!u32Be(&v)) { return false; } *out = qint32(v); return true; }
	bool i32Le(qint32* out) { if (!canRead(4)) { return false; } *out = readI32(*bytes, pos); pos += 4; return true; }
	bool f32Le(float* out) { if (!canRead(4)) { return false; } *out = readF32(*bytes, pos); pos += 4; return true; }
	bool vec3Le(ModelVec3* out)
	{
		if (!canRead(12)) { return false; }
		out->x = readF32(*bytes, pos); out->y = readF32(*bytes, pos + 4); out->z = readF32(*bytes, pos + 8);
		pos += 12;
		return true;
	}
	bool idString(QString* out)
	{
		qint32 len = 0;
		if (!i32Le(&len) || len < 0 || len > 1024 * 1024 || !canRead(len)) { return false; }
		if (out) { *out = QString::fromUtf8(bytes->constData() + pos, len); }
		pos += len;
		return true;
	}
};

float halfToFloat(quint16 h)
{
	const int sign = (h & 0x8000u) ? -1 : 1;
	const int exp = int((h >> 10u) & 0x1fu);
	const int mant = int(h & 0x03ffu);
	if (exp == 0) {
		return mant == 0 ? 0.0f : float(sign) * std::ldexp(float(mant) / 1024.0f, -14);
	}
	if (exp == 31) { return 0.0f; }
	return float(sign) * std::ldexp(1.0f + float(mant) / 1024.0f, exp - 15);
}

} // namespace

void decodeBlwo(const QByteArray& bytes, ModelMesh* mesh, const ModelWorkControl& control)
{
	ModelWorkProgress work(control, ModelWorkPhase::Validating, &mesh->error);
	if (!work.check()) { return; }
	BlwoReader cur{&bytes, 0};
	quint32 magic = 0;
	qint32 timestamp = 0, numSurfaces = 0;
	if (!cur.u32Be(&magic) || !cur.i32Be(&timestamp) || !cur.i32Be(&numSurfaces)) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The BLWO header is truncated.");
		return;
	}
	Q_UNUSED(timestamp);
	const bool is108 = magic == kBlwoMagic108;
	const bool is110 = magic == kBlwoMagic110;
	if (!is108 && !is110) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Unsupported BLWO binary render model signature.");
		return;
	}
	mesh->version = is108 ? 108 : 110;
	if (numSurfaces < 0 || numSurfaces > kMaxSurfaces) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "BLWO declares an invalid surface count.");
		return;
	}

	ModelFrameInfo rest;
	rest.index = 0;
	rest.name = QStringLiteral("static");
	mesh->frames.append(rest);

	QSet<QString> seenSkins;
	for (int s = 0; s < numSurfaces; ++s) {
		if (!work.step()) { return; }
		qint32 surfId = 0;
		QString material;
		bool hasGeometry = false;
		if (!cur.i32Be(&surfId) || !cur.idString(&material) || !cur.boolBe(&hasGeometry)) {
			mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "BLWO surface %1 header is truncated.").arg(s);
			return;
		}
		if (!hasGeometry) { continue; }

		ModelVec3 bmin, bmax;
		if (!cur.vec3Le(&bmin) || !cur.vec3Le(&bmax)) {
			mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "BLWO surface %1 bounds are truncated.").arg(s);
			return;
		}
		if (is108) {
			qint32 ambientViewCount = 0;
			if (!cur.i32Be(&ambientViewCount)) {
				mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "BLWO surface %1 metadata is truncated.").arg(s);
				return;
			}
		}
		bool flag = false;
		for (int f = 0; f < 4; ++f) {
			if (!cur.boolBe(&flag)) {
				mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "BLWO surface %1 flags are truncated.").arg(s);
				return;
			}
		}
		qint32 numVerts = 0, vertsInFile = 0;
		if (!cur.i32Be(&numVerts) || !cur.i32Be(&vertsInFile) || numVerts < 0 || numVerts > 65535 || vertsInFile < 0 || vertsInFile > 65535) {
			mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "BLWO surface %1 vertex count is invalid.").arg(s);
			return;
		}
		ModelSurface surface;
		surface.index = mesh->surfaces.size();
		surface.name = !material.isEmpty() ? material : QStringLiteral("surface_%1").arg(surfId);
		if (!material.isEmpty()) {
			surface.skinPaths.append(material);
			if (!seenSkins.contains(material)) { seenSkins.insert(material); mesh->skinPaths.append(material); }
		}
		ModelFrameGeometry geom;
		const bool readVerts = vertsInFile > 0 && numVerts > 0;
		if (readVerts) {
			surface.vertexCount = numVerts;
			surface.texCoords.reserve(numVerts);
			geom.positions.reserve(numVerts);
			geom.normals.reserve(numVerts);
			for (int v = 0; v < numVerts; ++v) {
				if ((v & 255) == 0 && !work.step()) { return; }
				ModelVec3 pos;
				quint16 stU = 0, stV = 0;
				quint8 normalBytes[4]{};
				if (!cur.vec3Le(&pos) || !cur.u16Be(&stU) || !cur.u16Be(&stV)
					|| !cur.u8(&normalBytes[0]) || !cur.u8(&normalBytes[1]) || !cur.u8(&normalBytes[2]) || !cur.u8(&normalBytes[3])
					|| !cur.skip(12)) { // tangent[4] + color[4] + color2[4]
					mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "BLWO surface %1 vertex %2 is truncated.").arg(s).arg(v);
					return;
				}
				ModelVec3 norm{
					float(normalBytes[0]) * (2.0f / 255.0f) - 1.0f,
					float(normalBytes[1]) * (2.0f / 255.0f) - 1.0f,
					float(normalBytes[2]) * (2.0f / 255.0f) - 1.0f
				};
				const float nLen = std::sqrt(norm.x * norm.x + norm.y * norm.y + norm.z * norm.z);
				if (nLen > 1e-5f) { norm.x /= nLen; norm.y /= nLen; norm.z /= nLen; }
				else { norm = {0.0f, 0.0f, 1.0f}; }
				geom.positions.append(isFinite(pos) ? pos : ModelVec3{});
				geom.normals.append(norm);
				surface.texCoords.append(ModelTexCoord{halfToFloat(stU), halfToFloat(stV)});
			}
		}
		if (is108) {
			qint32 prelightCount = 0;
			if (!cur.i32Be(&prelightCount) || prelightCount < 0 || prelightCount > 65535 || !cur.skip(qint64(prelightCount) * 16)) {
				mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "BLWO surface %1 prelight data is invalid.").arg(s);
				return;
			}
		}
		qint32 numIndexes = 0;
		if (!cur.i32Be(&numIndexes) || numIndexes < 0 || numIndexes > kMaxSurfaceTriangles * 3) {
			mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "BLWO surface %1 index count is invalid.").arg(s);
			return;
		}
		if (numIndexes > 0) {
			if (readVerts) {
				surface.triangles.reserve(numIndexes / 3);
				for (int t = 0; t + 2 < numIndexes; t += 3) {
					quint16 i0 = 0, i1 = 0, i2 = 0;
					if (!cur.u16Be(&i0) || !cur.u16Be(&i1) || !cur.u16Be(&i2)) {
						mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "BLWO surface %1 index data is truncated.").arg(s);
						return;
					}
					if (i0 < numVerts && i1 < numVerts && i2 < numVerts) {
						surface.triangles.append(ModelTriangle{int(i0), int(i2), int(i1)});
					}
				}
				if ((numIndexes % 3) != 0 && !cur.skip(qint64(numIndexes % 3) * 2)) {
					mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "BLWO surface %1 trailing indices are truncated.").arg(s);
					return;
				}
			} else if (!cur.skip(qint64(numIndexes) * 2)) {
				mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "BLWO surface %1 indices are truncated.").arg(s);
				return;
			}
		}
		// Skip optional silhouette/shadow/dominant-triangle tables so the next surface aligns cleanly.
		qint32 silCount = 0;
		if (!cur.i32Be(&silCount) || silCount < 0 || silCount > kMaxSurfaceTriangles * 3 || !cur.skip(qint64(silCount) * 2)) {
			break;
		}
		qint32 domCount = 0;
		if (!cur.i32Be(&domCount) || domCount < 0 || domCount > 65535 || !cur.skip(qint64(domCount) * 28)) {
			break;
		}
		qint32 shadowVerts = 0;
		if (!cur.i32Be(&shadowVerts) || shadowVerts < 0 || shadowVerts > 65535 * 2 || !cur.skip(qint64(shadowVerts) * 16)) {
			break;
		}
		qint32 shadowCap = 0;
		if (!cur.i32Be(&shadowCap) || shadowCap < 0) { break; }
		qint32 shadowIndexes = 0;
		if (!cur.i32Be(&shadowIndexes) || shadowIndexes < 0 || shadowIndexes > kMaxSurfaceTriangles * 6 || !cur.skip(qint64(shadowIndexes) * 2)) {
			break;
		}

		if (readVerts && !surface.triangles.isEmpty()) {
			surface.frames.append(std::move(geom));
			mesh->surfaces.append(std::move(surface));
		}
	}
	if (mesh->surfaces.isEmpty()) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "BLWO contains no decodable surfaces.");
		return;
	}
	mesh->skinCount = int(mesh->skinPaths.size());
	mesh->geometryAvailable = true;
}

} // namespace slopstudio::model_formats
