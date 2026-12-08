// SPDX-License-Identifier: GPL-3.0-only
// Best-effort idTech BSP -> .map decompiler.
// Reconstructs exact brush-plane geometry from Quake II / Quake III / RBSP / FBSP
// brush + brushside + plane lumps, and extruded face solids from Quake / Half-Life
// BSP face/edge/vertex lumps.
// Conventions follow public idTech BSP specs, ericw-tools bsputil --decompile,
// q3map2 -convert, and PakFu src/formats/bsp_decompiler.cpp; see docs/CREDITS.md.
#include "core/bsp_decompiler.h"

#include "core/bsp_inspect.h"

#include <QCoreApplication>
#include <QFile>
#include <QTextStream>
#include <QtEndian>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace slopstudio {
namespace {

struct Vec3 {
	double x = 0.0, y = 0.0, z = 0.0;
};

Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 operator*(Vec3 a, double s) { return {a.x * s, a.y * s, a.z * s}; }
double dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
double length(Vec3 a) { return std::sqrt(dot(a, a)); }
Vec3 normalize(Vec3 a)
{
	const double l = length(a);
	return l > 1e-9 ? Vec3{a.x / l, a.y / l, a.z / l} : Vec3{0.0, 0.0, 1.0};
}

quint16 u16(const QByteArray& b, qint64 at) { return qFromLittleEndian<quint16>(b.constData() + at); }
qint16 i16(const QByteArray& b, qint64 at) { return qint16(u16(b, at)); }
quint32 u32(const QByteArray& b, qint64 at) { return qFromLittleEndian<quint32>(b.constData() + at); }
qint32 i32(const QByteArray& b, qint64 at) { return qint32(u32(b, at)); }
float f32(const QByteArray& b, qint64 at) { quint32 raw = u32(b, at); float v = 0; std::memcpy(&v, &raw, 4); return v; }

bool rangeOk(const QByteArray& b, qint64 off, qint64 len)
{
	return off >= 0 && len >= 0 && off <= b.size() && len <= b.size() - off;
}

QString fmtNum(double v)
{
	if (!std::isfinite(v) || std::abs(v) < 1e-6) { return QStringLiteral("0"); }
	const double rounded = std::round(v);
	if (std::abs(v - rounded) < 1e-4) { return QString::number(qint64(rounded)); }
	return QString::number(v, 'f', 3);
}

QString sanitizeTexture(QString name)
{
	name = name.trimmed();
	name.replace('\\', '/');
	if (name.startsWith(QStringLiteral("textures/"), Qt::CaseInsensitive)) {
		name = name.mid(9);
	}
	name.replace(' ', '_');
	return name.isEmpty() ? QStringLiteral("common/caulk") : name;
}

QString formatPlaneFace(Vec3 p0, Vec3 p1, Vec3 p2, const QString& tex)
{
	return QStringLiteral("( %1 %2 %3 ) ( %4 %5 %6 ) ( %7 %8 %9 ) %10 0 0 0 1 1\n")
		.arg(fmtNum(p0.x), fmtNum(p0.y), fmtNum(p0.z),
			fmtNum(p1.x), fmtNum(p1.y), fmtNum(p1.z),
			fmtNum(p2.x), fmtNum(p2.y), fmtNum(p2.z),
			sanitizeTexture(tex));
}

// Emits three non-collinear points lying on plane dot(n, x) = dist, ordered so
// cross(p1 - p0, p2 - p0) aligns with -n (idTech .map plane convention:
// normal = normalize(cross(p0 - p1, p2 - p1)) or cross(p2 - p0, p1 - p0) pointing outward).
QString formatPlaneFromEquation(Vec3 normal, double dist, const QString& tex)
{
	const Vec3 n = normalize(normal);
	const Vec3 up = (std::abs(n.z) < 0.9) ? Vec3{0.0, 0.0, 1.0} : Vec3{1.0, 0.0, 0.0};
	const Vec3 u = normalize(cross(up, n));
	const Vec3 v = normalize(cross(n, u));
	const Vec3 origin = n * dist;
	const double s = 64.0;
	// Standard idTech .map face plane: (p0, p1, p2) clockwise when viewed from outside -> cross(p2-p0, p1-p0) = +n.
	const Vec3 p0 = origin;
	const Vec3 p1 = origin + v * s;
	const Vec3 p2 = origin + u * s;
	return formatPlaneFace(p0, p1, p2, tex);
}

QString buildBoxBrush(Vec3 mins, Vec3 maxs, const QString& tex)
{
	QString out;
	out += QStringLiteral("{\n");
	out += formatPlaneFromEquation({1, 0, 0}, maxs.x, tex);
	out += formatPlaneFromEquation({-1, 0, 0}, -mins.x, tex);
	out += formatPlaneFromEquation({0, 1, 0}, maxs.y, tex);
	out += formatPlaneFromEquation({0, -1, 0}, -mins.y, tex);
	out += formatPlaneFromEquation({0, 0, 1}, maxs.z, tex);
	out += formatPlaneFromEquation({0, 0, -1}, -mins.z, tex);
	out += QStringLiteral("}\n");
	return out;
}

QString buildExtrudedTriangleBrush(Vec3 a, Vec3 b, Vec3 c, double thickness, const QString& tex)
{
	const Vec3 n = normalize(cross(b - a, c - a));
	if (length(cross(b - a, c - a)) < 1e-4) { return {}; }
	const Vec3 offset = n * (-std::max(1.0, thickness));
	const Vec3 a2 = a + offset, b2 = b + offset, c2 = c + offset;
	QString out;
	out += QStringLiteral("{\n");
	// Front face (normal +n), back face (normal -n), and 3 side walls.
	out += formatPlaneFace(a, c, b, tex);
	out += formatPlaneFace(a2, b2, c2, tex);
	out += formatPlaneFace(a, b, b2, tex);
	out += formatPlaneFace(b, c, c2, tex);
	out += formatPlaneFace(c, a, a2, tex);
	out += QStringLiteral("}\n");
	return out;
}

struct LumpSpan {
	qint64 off = 0;
	qint64 len = 0;
	bool valid = false;
};

LumpSpan readLump(const QByteArray& bytes, qint64 tableOffset, int index)
{
	const qint64 at = tableOffset + qint64(index) * 8;
	if (!rangeOk(bytes, at, 8)) { return {}; }
	const quint32 off = u32(bytes, at);
	const quint32 len = u32(bytes, at + 4);
	if (!rangeOk(bytes, off, len)) { return {}; }
	return {qint64(off), qint64(len), true};
}

QString fixedAscii(const QByteArray& bytes, qint64 off, qint64 maxLen)
{
	QByteArray out;
	for (qint64 i = 0; i < maxLen && rangeOk(bytes, off + i, 1); ++i) {
		const char ch = bytes.at(qsizetype(off + i));
		if (ch == '\0') { break; }
		out.append(ch);
	}
	return QString::fromLatin1(out).trimmed();
}

} // namespace

QString bspDecompileModeId(BspDecompileMode mode)
{
	switch (mode) {
	case BspDecompileMode::Best: return QStringLiteral("best");
	case BspDecompileMode::GeometryOnly: return QStringLiteral("geomonly");
	case BspDecompileMode::EntitiesOnly: return QStringLiteral("entities");
	case BspDecompileMode::Hull: return QStringLiteral("hull");
	}
	return QStringLiteral("best");
}

bool parseBspDecompileMode(const QString& text, BspDecompileMode* mode)
{
	const QString id = text.trimmed().toLower();
	if (id.isEmpty() || id == QStringLiteral("best")) { if (mode) { *mode = BspDecompileMode::Best; } return true; }
	if (id == QStringLiteral("geomonly") || id == QStringLiteral("geometry")) { if (mode) { *mode = BspDecompileMode::GeometryOnly; } return true; }
	if (id == QStringLiteral("entities") || id == QStringLiteral("ent")) { if (mode) { *mode = BspDecompileMode::EntitiesOnly; } return true; }
	if (id == QStringLiteral("hull")) { if (mode) { *mode = BspDecompileMode::Hull; } return true; }
	return false;
}

BspDecompileResult decompileBspBytes(const QByteArray& bytes, const BspDecompileOptions& options)
{
	BspDecompileResult res;
	const BspInspection info = inspectBspBytes(QStringLiteral("<memory>.bsp"), bytes);
	if (!info.valid) {
		res.error = info.error.isEmpty() ? QCoreApplication::translate("SlopStudioBspDecompiler", "Unable to inspect BSP header for decompilation.") : info.error;
		return res;
	}
	res.formatId = info.familyId;

	// Build brushes per submodel index (model 0 = worldspawn, 1..N = *1..*N brush entities).
	QMap<int, QStringList> modelBrushes;
	int totalBrushes = 0;

	const QByteArray magic = bytes.left(4);
	const qint32 ver = bytes.size() >= 8 ? i32(bytes, 4) : 0;
	const bool isQ3Family = info.family == BspFamily::Quake3;
	const bool isQ2Family = info.family == BspFamily::Quake2;
	const bool isQ1Family = info.family == BspFamily::Quake;

	if (options.mode != BspDecompileMode::EntitiesOnly) {
		if (isQ3Family && (magic == "IBSP" || magic == "RBSP" || magic == "FBSP")) {
			const bool cod1 = (magic == "IBSP" && ver == 59);
			const bool raven = (magic == "RBSP" || magic == "FBSP");
			const qint64 tbl = 8;
			const LumpSpan shaders = readLump(bytes, tbl, cod1 ? 0 : 1);
			const LumpSpan planes = readLump(bytes, tbl, cod1 ? 4 : 2);
			const LumpSpan models = readLump(bytes, tbl, cod1 ? 27 : 7);
			const LumpSpan brushes = readLump(bytes, tbl, cod1 ? 6 : 8);
			const LumpSpan brushSides = readLump(bytes, tbl, cod1 ? 5 : 9);
			const int sideStride = raven ? 12 : 8;
			const int modelStride = cod1 ? 48 : 40;
			const int modelCount = models.valid ? int(models.len / modelStride) : 0;
			const int brushCount = brushes.valid ? int(brushes.len / 12) : 0;
			const int sideCount = brushSides.valid ? int(brushSides.len / sideStride) : 0;
			const int planeCount = planes.valid ? int(planes.len / 16) : 0;
			const int shaderCount = shaders.valid ? int(shaders.len / 72) : 0;
			res.modelCount = modelCount;

			for (int m = 0; m < modelCount && totalBrushes < options.maxBrushes; ++m) {
				const qint64 mOff = models.off + qint64(m) * modelStride;
				const Vec3 bmin{f32(bytes, mOff), f32(bytes, mOff + 4), f32(bytes, mOff + 8)};
				const Vec3 bmax{f32(bytes, mOff + 12), f32(bytes, mOff + 16), f32(bytes, mOff + 20)};
				if (options.mode == BspDecompileMode::Hull) {
					modelBrushes[m] << buildBoxBrush(bmin, bmax, QStringLiteral("common/caulk"));
					++totalBrushes;
					continue;
				}
				const int firstBrush = i32(bytes, mOff + (cod1 ? 40 : 32));
				const int numBrushes = i32(bytes, mOff + (cod1 ? 44 : 36));
				for (int bi = 0; bi < numBrushes && totalBrushes < options.maxBrushes; ++bi) {
					const int bIdx = firstBrush + bi;
					if (bIdx < 0 || bIdx >= brushCount) { continue; }
					const qint64 bOff = brushes.off + qint64(bIdx) * 12;
					const int firstSide = i32(bytes, bOff);
					const int numSides = i32(bytes, bOff + 4);
					if (numSides < 4 || firstSide < 0 || firstSide + numSides > sideCount) { continue; }
					QString bText = QStringLiteral("{\n");
					int writtenSides = 0;
					for (int si = 0; si < numSides; ++si) {
						const qint64 sOff = brushSides.off + qint64(firstSide + si) * sideStride;
						const int planeIdx = i32(bytes, sOff);
						const int shaderIdx = i32(bytes, sOff + 4);
						if (planeIdx < 0 || planeIdx >= planeCount) { continue; }
						const qint64 pOff = planes.off + qint64(planeIdx) * 16;
						const Vec3 n{f32(bytes, pOff), f32(bytes, pOff + 4), f32(bytes, pOff + 8)};
						const double dist = f32(bytes, pOff + 12);
						const QString tex = (shaderIdx >= 0 && shaderIdx < shaderCount)
							? fixedAscii(bytes, shaders.off + qint64(shaderIdx) * 72, 64)
							: QStringLiteral("common/caulk");
						bText += formatPlaneFromEquation(n, dist, tex);
						++writtenSides;
					}
					bText += QStringLiteral("}\n");
					if (writtenSides >= 4) {
						modelBrushes[m] << bText;
						++totalBrushes;
					}
				}
			}
		} else if (isQ2Family) {
			const bool qbism = (magic == "QBSP");
			const qint64 tbl = 8;
			const LumpSpan planes = readLump(bytes, tbl, 1);
			const LumpSpan texinfo = readLump(bytes, tbl, 5);
			const LumpSpan models = readLump(bytes, tbl, 13);
			const LumpSpan brushes = readLump(bytes, tbl, 14);
			const LumpSpan brushSides = readLump(bytes, tbl, 15);
			const int sideStride = qbism ? 8 : 4;
			const int texStride = (ver == 41) ? 180 : 76; // SiN IBSP41 vs Quake II IBSP38
			const int modelCount = models.valid ? int(models.len / 48) : 0;
			const int brushCount = brushes.valid ? int(brushes.len / 12) : 0;
			const int sideCount = brushSides.valid ? int(brushSides.len / sideStride) : 0;
			const int planeCount = planes.valid ? int(planes.len / 20) : 0;
			const int texCount = texinfo.valid ? int(texinfo.len / texStride) : 0;
			res.modelCount = modelCount;

			if (options.mode == BspDecompileMode::Hull) {
				for (int m = 0; m < modelCount && totalBrushes < options.maxBrushes; ++m) {
					const qint64 mOff = models.off + qint64(m) * 48;
					const Vec3 bmin{f32(bytes, mOff), f32(bytes, mOff + 4), f32(bytes, mOff + 8)};
					const Vec3 bmax{f32(bytes, mOff + 12), f32(bytes, mOff + 16), f32(bytes, mOff + 20)};
					modelBrushes[m] << buildBoxBrush(bmin, bmax, QStringLiteral("e1u1/metal1_1"));
					++totalBrushes;
				}
			} else {
				for (int bi = 0; bi < brushCount && totalBrushes < options.maxBrushes; ++bi) {
					const qint64 bOff = brushes.off + qint64(bi) * 12;
					const int firstSide = i32(bytes, bOff);
					const int numSides = i32(bytes, bOff + 4);
					if (numSides < 4 || firstSide < 0 || firstSide + numSides > sideCount) { continue; }
					QString bText = QStringLiteral("{\n");
					int writtenSides = 0;
					for (int si = 0; si < numSides; ++si) {
						const qint64 sOff = brushSides.off + qint64(firstSide + si) * sideStride;
						const int planeIdx = qbism ? int(u32(bytes, sOff)) : int(u16(bytes, sOff));
						const int texIdx = qbism ? int(i32(bytes, sOff + 4)) : int(i16(bytes, sOff + 2));
						if (planeIdx < 0 || planeIdx >= planeCount) { continue; }
						const qint64 pOff = planes.off + qint64(planeIdx) * 20;
						const Vec3 n{f32(bytes, pOff), f32(bytes, pOff + 4), f32(bytes, pOff + 8)};
						const double dist = f32(bytes, pOff + 12);
						const QString tex = (texIdx >= 0 && texIdx < texCount)
							? fixedAscii(bytes, texinfo.off + qint64(texIdx) * texStride + 40, 32)
							: QStringLiteral("e1u1/metal1_1");
						bText += formatPlaneFromEquation(n, dist, tex);
						++writtenSides;
					}
					bText += QStringLiteral("}\n");
					if (writtenSides >= 4) {
						modelBrushes[0] << bText;
						++totalBrushes;
					}
				}
			}
		} else if (isQ1Family) {
			const bool bsp2Full = (magic == "BSP2");
			const bool widenedEdges = (magic == "BSP2" || magic == "2PSB");
			const qint64 tbl = 4;
			const LumpSpan textures = readLump(bytes, tbl, 2);
			const LumpSpan verts = readLump(bytes, tbl, 3);
			const LumpSpan texinfo = readLump(bytes, tbl, 6);
			const LumpSpan faces = readLump(bytes, tbl, 7);
			const LumpSpan edges = readLump(bytes, tbl, 12);
			const LumpSpan surfEdges = readLump(bytes, tbl, 13);
			const LumpSpan models = readLump(bytes, tbl, 14);
			// BSP2 widens dface_t to 28 bytes; 2PSB (RMQ) keeps 20-byte dface_t with 32-bit dedge_t.
			const int faceStride = bsp2Full ? 28 : 20;
			const int edgeStride = widenedEdges ? 8 : 4;
			const int modelCount = models.valid ? int(models.len / 64) : 0;
			const int vertCount = verts.valid ? int(verts.len / 12) : 0;
			const int edgeCount = edges.valid ? int(edges.len / edgeStride) : 0;
			const int surfEdgeCount = surfEdges.valid ? int(surfEdges.len / 4) : 0;
			const int faceCount = faces.valid ? int(faces.len / faceStride) : 0;
			const int texInfoCount = texinfo.valid ? int(texinfo.len / 40) : 0;
			res.modelCount = modelCount;

			QStringList miptexNames;
			if (textures.valid && textures.len >= 4) {
				const int numTex = std::clamp(i32(bytes, textures.off), 0, 16384);
				for (int i = 0; i < numTex; ++i) {
					const qint32 ofs = i32(bytes, textures.off + 4 + qint64(i) * 4);
					if (ofs > 0 && rangeOk(bytes, textures.off + ofs, 16)) {
						miptexNames << fixedAscii(bytes, textures.off + ofs, 16);
					} else {
						miptexNames << QStringLiteral("stone");
					}
				}
			}

			for (int m = 0; m < modelCount && totalBrushes < options.maxBrushes; ++m) {
				const qint64 mOff = models.off + qint64(m) * 64;
				const Vec3 bmin{f32(bytes, mOff), f32(bytes, mOff + 4), f32(bytes, mOff + 8)};
				const Vec3 bmax{f32(bytes, mOff + 12), f32(bytes, mOff + 16), f32(bytes, mOff + 20)};
				if (options.mode == BspDecompileMode::Hull) {
					modelBrushes[m] << buildBoxBrush(bmin, bmax, QStringLiteral("stone"));
					++totalBrushes;
					continue;
				}
				const int firstFace = i32(bytes, mOff + 56);
				const int numFaces = i32(bytes, mOff + 60);
				for (int fi = 0; fi < numFaces && totalBrushes < options.maxBrushes; ++fi) {
					const int fIdx = firstFace + fi;
					if (fIdx < 0 || fIdx >= faceCount) { continue; }
					const qint64 fOff = faces.off + qint64(fIdx) * faceStride;
					const int firstEdge = bsp2Full ? i32(bytes, fOff + 8) : i32(bytes, fOff + 4);
					const int numEdges = bsp2Full ? i32(bytes, fOff + 12) : int(i16(bytes, fOff + 8));
					const int tiIdx = bsp2Full ? i32(bytes, fOff + 16) : int(i16(bytes, fOff + 10));
					if (numEdges < 3 || numEdges > 64 || firstEdge < 0 || firstEdge + numEdges > surfEdgeCount) { continue; }
					QString tex = QStringLiteral("stone");
					if (tiIdx >= 0 && tiIdx < texInfoCount) {
						const int mipIdx = i32(bytes, texinfo.off + qint64(tiIdx) * 40 + 32);
						if (mipIdx >= 0 && mipIdx < miptexNames.size()) { tex = miptexNames.at(mipIdx); }
					}
					QVector<Vec3> poly;
					poly.reserve(numEdges);
					for (int e = 0; e < numEdges; ++e) {
						const int se = i32(bytes, surfEdges.off + qint64(firstEdge + e) * 4);
						const int eIdx = std::abs(se);
						if (eIdx >= edgeCount) { continue; }
						const qint64 eOff = edges.off + qint64(eIdx) * edgeStride;
						const int vIdx = widenedEdges ? int(u32(bytes, eOff + (se >= 0 ? 0 : 4))) : int(u16(bytes, eOff + (se >= 0 ? 0 : 2)));
						if (vIdx >= 0 && vIdx < vertCount) {
							const qint64 vOff = verts.off + qint64(vIdx) * 12;
							poly.push_back({f32(bytes, vOff), f32(bytes, vOff + 4), f32(bytes, vOff + 8)});
						}
					}
					for (int k = 1; k + 1 < poly.size() && totalBrushes < options.maxBrushes; ++k) {
						const QString brush = buildExtrudedTriangleBrush(poly[0], poly[k], poly[k + 1], options.faceExtrudeThickness, tex);
						if (!brush.isEmpty()) {
							modelBrushes[m] << brush;
							++totalBrushes;
						}
					}
				}
			}
			if (options.mode == BspDecompileMode::Best) {
				res.warnings << QCoreApplication::translate("SlopStudioBspDecompiler", "Quake/Half-Life BSPs omit original brush planes; faces were extruded into %1-unit solid brushes.").arg(options.faceExtrudeThickness);
			}
		}
	}

	// Emit .map text
	QString mapOut;
	QTextStream ts(&mapOut);
	ts << "// Decompiled by SlopStudio BSP Decompiler (format: " << info.familyId << ", mode: " << bspDecompileModeId(options.mode) << ")\n";

	const auto writeEntity = [&](const BspEntitySummary& ent, int modelIndex) {
		ts << "{\n";
		bool wroteClassname = false;
		for (const BspEntityKeyValue& kv : ent.properties) {
			if (kv.key.compare(QStringLiteral("model"), Qt::CaseInsensitive) == 0 && modelIndex > 0) {
				continue; // Replaced by inline brushes for *N brush entities.
			}
			if (kv.key.compare(QStringLiteral("classname"), Qt::CaseInsensitive) == 0) { wroteClassname = true; }
			QString val = kv.value;
			val.replace('"', '\'');
			ts << "\"" << kv.key << "\" \"" << val << "\"\n";
		}
		if (!wroteClassname) {
			ts << "\"classname\" \"" << (ent.className.isEmpty() ? QStringLiteral("worldspawn") : ent.className) << "\"\n";
		}
		if (modelIndex >= 0 && modelBrushes.contains(modelIndex)) {
			for (const QString& b : modelBrushes.value(modelIndex)) { ts << b; }
		}
		ts << "}\n";
		++res.entityCount;
	};

	if (options.mode == BspDecompileMode::GeometryOnly) {
		BspEntitySummary world;
		world.className = QStringLiteral("worldspawn");
		world.properties.push_back({QStringLiteral("classname"), QStringLiteral("worldspawn")});
		writeEntity(world, 0);
	} else if (!info.entities.isEmpty()) {
		bool wroteWorld = false;
		for (const BspEntitySummary& ent : info.entities) {
			int mIdx = -1;
			if (!wroteWorld && ent.className.compare(QStringLiteral("worldspawn"), Qt::CaseInsensitive) == 0) {
				mIdx = 0;
				wroteWorld = true;
			} else {
				for (const BspEntityKeyValue& kv : ent.properties) {
					if (kv.key.compare(QStringLiteral("model"), Qt::CaseInsensitive) == 0 && kv.value.startsWith(QLatin1Char('*'))) {
						bool ok = false;
						const int parsed = kv.value.mid(1).toInt(&ok);
						if (ok && parsed > 0) { mIdx = parsed; }
					}
				}
			}
			writeEntity(ent, mIdx);
		}
		if (!wroteWorld && modelBrushes.contains(0)) {
			BspEntitySummary world;
			world.className = QStringLiteral("worldspawn");
			world.properties.push_back({QStringLiteral("classname"), QStringLiteral("worldspawn")});
			writeEntity(world, 0);
		}
	} else {
		BspEntitySummary world;
		world.className = QStringLiteral("worldspawn");
		world.properties.push_back({QStringLiteral("classname"), QStringLiteral("worldspawn")});
		writeEntity(world, 0);
	}

	res.brushCount = totalBrushes;
	res.mapText = mapOut;
	res.succeeded = true;
	return res;
}

BspDecompileResult decompileBspFile(const QString& path, const BspDecompileOptions& options)
{
	BspDecompileResult res;
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		res.error = QCoreApplication::translate("SlopStudioBspDecompiler", "Unable to open BSP file: %1").arg(path);
		return res;
	}
	return decompileBspBytes(f.readAll(), options);
}

} // namespace slopstudio
