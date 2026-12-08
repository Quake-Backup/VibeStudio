// SPDX-License-Identifier: GPL-3.0-only
// Round 3 3D model decoders:
// - Half-Life / GoldSrc SMD (Valve Studiomdl Data v1: nodes, skeleton, triangles)
// - Inter-Quake Export IQE (Lee Salzman's text companion to IQM)
// - MagicaVoxel VOX (Ephtracy RIFF VOX chunked voxel models -> meshed faces)
// - DarkPlaces ZYM (ZYMOTICMODEL type 1 big-endian skeletal models)
// - Anachronox MDA (Ion Storm MDA! model/profile container + companion/embedded MD2)
// - STL (3D Systems binary & ASCII stereolithography)
// - PLY (Stanford Polygon File Format, ASCII and binary LE/BE)
//
// All implementations are original from public specifications and released GPL
// engine headers (see docs/CREDITS.md). No commercial game assets are embedded.
#include "core/model_decode_issues.h"
#include "core/model_formats_p.h"
#include "core/model_skeleton.h"

#include <QCoreApplication>
#include <QHash>
#include <QImage>
#include <QSet>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>

namespace slopstudio::model_formats {

namespace {

// ---------------------------------------------------------------------------
// Shared text & math helpers
// ---------------------------------------------------------------------------

QStringList splitQuotedTokens(const QString& line)
{
	QStringList out;
	const qsizetype n = line.size();
	qsizetype i = 0;
	while (i < n) {
		while (i < n && line.at(i).isSpace()) {
			++i;
		}
		if (i >= n) {
			break;
		}
		if (line.at(i) == QLatin1Char('"')) {
			++i;
			QString token;
			while (i < n && line.at(i) != QLatin1Char('"')) {
				if (line.at(i) == QLatin1Char('\\') && i + 1 < n) {
					++i;
				}
				token.append(line.at(i++));
			}
			if (i < n && line.at(i) == QLatin1Char('"')) {
				++i;
			}
			out.append(token);
		} else {
			const qsizetype start = i;
			while (i < n && !line.at(i).isSpace()) {
				++i;
			}
			out.append(line.mid(start, i - start));
		}
	}
	return out;
}

ModelVec3 normalizedOrUp(const ModelVec3& n)
{
	const float len = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
	if (!std::isfinite(len) || len <= 1e-7f) {
		return {0.0f, 0.0f, 1.0f};
	}
	return {n.x / len, n.y / len, n.z / len};
}

ModelVec3 triangleFaceNormal(const ModelVec3& a, const ModelVec3& b, const ModelVec3& c)
{
	const float ux = b.x - a.x;
	const float uy = b.y - a.y;
	const float uz = b.z - a.z;
	const float vx = c.x - a.x;
	const float vy = c.y - a.y;
	const float vz = c.z - a.z;
	return normalizedOrUp({uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx});
}

// GoldSrc / Valve SMD Euler angles in radians (rx around X, ry around Y, rz around Z):
// R = Rz(rz) * Ry(ry) * Rx(rx).
ModelJointMatrix smdEulerMatrix(float tx, float ty, float tz, float rx, float ry, float rz)
{
	const float cx = std::cos(rx), sx = std::sin(rx);
	const float cy = std::cos(ry), sy = std::sin(ry);
	const float cz = std::cos(rz), sz = std::sin(rz);
	ModelJointMatrix mat;
	mat.m[0] = cy * cz;
	mat.m[1] = sx * sy * cz - cx * sz;
	mat.m[2] = cx * sy * cz + sx * sz;
	mat.m[3] = tx;
	mat.m[4] = cy * sz;
	mat.m[5] = sx * sy * sz + cx * cz;
	mat.m[6] = cx * sy * sz - sx * cz;
	mat.m[7] = ty;
	mat.m[8] = -sy;
	mat.m[9] = sx * cy;
	mat.m[10] = cx * cy;
	mat.m[11] = tz;
	return mat;
}

QString uniqueJointName(const QString& raw, QSet<QString>& used, int fallbackIndex)
{
	QString base = raw.trimmed();
	if (base.isEmpty()) {
		base = QStringLiteral("joint_%1").arg(fallbackIndex);
	}
	QString candidate = base;
	int suffix = 1;
	while (used.contains(candidate.toLower())) {
		candidate = QStringLiteral("%1_%2").arg(base).arg(++suffix);
	}
	used.insert(candidate.toLower());
	return candidate;
}

// Reorders joints so every parent strictly precedes its children, returning oldToNew mapping.
QVector<int> topologicalJointOrder(const QVector<int>& rawParents, QVector<int>* newOrderOut)
{
	const int n = int(rawParents.size());
	QVector<int> oldToNew(n, -1);
	QVector<int> order;
	order.reserve(n);
	QVector<bool> placed(n, false);
	for (int pass = 0; pass < n && int(order.size()) < n; ++pass) {
		bool progressed = false;
		for (int i = 0; i < n; ++i) {
			if (placed[i]) {
				continue;
			}
			const int p = rawParents[i];
			if (p < 0 || p >= n || p == i || placed[p]) {
				oldToNew[i] = int(order.size());
				order.append(i);
				placed[i] = true;
				progressed = true;
			}
		}
		if (!progressed) {
			// Break any cycle by making remaining nodes roots.
			for (int i = 0; i < n; ++i) {
				if (!placed[i]) {
					oldToNew[i] = int(order.size());
					order.append(i);
					placed[i] = true;
				}
			}
		}
	}
	if (newOrderOut) {
		*newOrderOut = order;
	}
	return oldToNew;
}

void finalizeStaticSingleFrame(ModelMesh* mesh, const QString& frameName)
{
	ModelFrameInfo frame;
	frame.index = 0;
	frame.name = frameName.isEmpty() ? QStringLiteral("frame0") : frameName;
	mesh->frames = {frame};
	mesh->frameCount = 1;
	mesh->surfaceCount = int(mesh->surfaces.size());
	mesh->geometryAvailable = !mesh->surfaces.isEmpty();
}

// ---------------------------------------------------------------------------
// MagicaVoxel default 256-colour palette (public Ephtracy specification)
// ---------------------------------------------------------------------------

constexpr quint32 kVoxDefaultPalette[256] = {
	0x00000000, 0xffffffff, 0xffccffff, 0xff99ffff, 0xff66ffff, 0xff33ffff, 0xff00ffff, 0xffffccff,
	0xffccccff, 0xff99ccff, 0xff66ccff, 0xff33ccff, 0xff00ccff, 0xffff99ff, 0xffcc99ff, 0xff9999ff,
	0xff6699ff, 0xff3399ff, 0xff0099ff, 0xffff66ff, 0xffcc66ff, 0xff9966ff, 0xff6666ff, 0xff3366ff,
	0xff0066ff, 0xffff33ff, 0xffcc33ff, 0xff9933ff, 0xff6633ff, 0xff3333ff, 0xff0033ff, 0xffff00ff,
	0xffcc00ff, 0xff9900ff, 0xff6600ff, 0xff3300ff, 0xff0000ff, 0xffffffcc, 0xffccffcc, 0xff99ffcc,
	0xff66ffcc, 0xff33ffcc, 0xff00ffcc, 0xffffcccc, 0xffcccccc, 0xff99cccc, 0xff66cccc, 0xff33cccc,
	0xff00cccc, 0xffff99cc, 0xffcc99cc, 0xff9999cc, 0xff6699cc, 0xff3399cc, 0xff0099cc, 0xffff66cc,
	0xffcc66cc, 0xff9966cc, 0xff6666cc, 0xff3366cc, 0xff0066cc, 0xffff33cc, 0xffcc33cc, 0xff9933cc,
	0xff6633cc, 0xff3333cc, 0xff0033cc, 0xffff00cc, 0xffcc00cc, 0xff9900cc, 0xff6600cc, 0xff3300cc,
	0xff0000cc, 0xffffff99, 0xffccff99, 0xff99ff99, 0xff66ff99, 0xff33ff99, 0xff00ff99, 0xffffcc99,
	0xffcccc99, 0xff99cc99, 0xff66cc99, 0xff33cc99, 0xff00cc99, 0xffff9999, 0xffcc9999, 0xff999999,
	0xff669999, 0xff339999, 0xff009999, 0xffff6699, 0xffcc6699, 0xff996699, 0xff666699, 0xff336699,
	0xff006699, 0xffff3399, 0xffcc3399, 0xff993399, 0xff663399, 0xff333399, 0xff003399, 0xffff0099,
	0xffcc0099, 0xff990099, 0xff660099, 0xff330099, 0xff000099, 0xffffff66, 0xffccff66, 0xff99ff66,
	0xff66ff66, 0xff33ff66, 0xff00ff66, 0xffffcc66, 0xffcccc66, 0xff99cc66, 0xff66cc66, 0xff33cc66,
	0xff00cc66, 0xffff9966, 0xffcc9966, 0xff999966, 0xff669966, 0xff339966, 0xff009966, 0xffff6666,
	0xffcc6666, 0xff996666, 0xff666666, 0xff336666, 0xff006666, 0xffff3366, 0xffcc3366, 0xff993366,
	0xff663366, 0xff333366, 0xff003366, 0xffff0066, 0xffcc0066, 0xff990066, 0xff660066, 0xff330066,
	0xff000066, 0xffffff33, 0xffccff33, 0xff99ff33, 0xff66ff33, 0xff33ff33, 0xff00ff33, 0xffffcc33,
	0xffcccc33, 0xff99cc33, 0xff66cc33, 0xff33cc33, 0xff00cc33, 0xffff9933, 0xffcc9933, 0xff999933,
	0xff669933, 0xff339933, 0xff009933, 0xffff6633, 0xffcc6633, 0xff996633, 0xff666633, 0xff336633,
	0xff006633, 0xffff3333, 0xffcc3333, 0xff993333, 0xff663333, 0xff333333, 0xff003333, 0xffff0033,
	0xffcc0033, 0xff990033, 0xff660033, 0xff330033, 0xff000033, 0xffffff00, 0xffccff00, 0xff99ff00,
	0xff66ff00, 0xff33ff00, 0xff00ff00, 0xffffcc00, 0xffcccc00, 0xff99cc00, 0xff66cc00, 0xff33cc00,
	0xff00cc00, 0xffff9900, 0xffcc9900, 0xff999900, 0xff669900, 0xff339900, 0xff009900, 0xffff6600,
	0xffcc6600, 0xff996600, 0xff666600, 0xff336600, 0xff006600, 0xffff3300, 0xffcc3300, 0xff993300,
	0xff663300, 0xff333300, 0xff003300, 0xffff0000, 0xffcc0000, 0xff990000, 0xff660000, 0xff330000,
	0xff0000ee, 0xff0000dd, 0xff0000bb, 0xff0000aa, 0xff000088, 0xff000077, 0xff000055, 0xff000044,
	0xff000022, 0xff000011, 0xff00ee00, 0xff00dd00, 0xff00bb00, 0xff00aa00, 0xff008800, 0xff007700,
	0xff005500, 0xff004400, 0xff002200, 0xff001100, 0xffee0000, 0xffdd0000, 0xffbb0000, 0xffaa0000,
	0xff880000, 0xff770000, 0xff550000, 0xff440000, 0xff220000, 0xff110000, 0xffeeeeee, 0xffdddddd,
	0xffbbbbbb, 0xffaaaaaa, 0xff888888, 0xff777777, 0xff555555, 0xff444444, 0xff222222, 0xff111111,
};

// ---------------------------------------------------------------------------
// PLY property reading helpers
// ---------------------------------------------------------------------------

enum class PlyScalarType {
	Int8,
	UInt8,
	Int16,
	UInt16,
	Int32,
	UInt32,
	Float32,
	Float64,
	Unknown,
};

PlyScalarType parsePlyType(const QString& name)
{
	const QString t = name.toLower();
	if (t == QStringLiteral("char") || t == QStringLiteral("int8")) { return PlyScalarType::Int8; }
	if (t == QStringLiteral("uchar") || t == QStringLiteral("uint8")) { return PlyScalarType::UInt8; }
	if (t == QStringLiteral("short") || t == QStringLiteral("int16")) { return PlyScalarType::Int16; }
	if (t == QStringLiteral("ushort") || t == QStringLiteral("uint16")) { return PlyScalarType::UInt16; }
	if (t == QStringLiteral("int") || t == QStringLiteral("int32")) { return PlyScalarType::Int32; }
	if (t == QStringLiteral("uint") || t == QStringLiteral("uint32")) { return PlyScalarType::UInt32; }
	if (t == QStringLiteral("float") || t == QStringLiteral("float32")) { return PlyScalarType::Float32; }
	if (t == QStringLiteral("double") || t == QStringLiteral("float64")) { return PlyScalarType::Float64; }
	return PlyScalarType::Unknown;
}

int plyTypeByteSize(PlyScalarType type)
{
	switch (type) {
	case PlyScalarType::Int8:
	case PlyScalarType::UInt8:
		return 1;
	case PlyScalarType::Int16:
	case PlyScalarType::UInt16:
		return 2;
	case PlyScalarType::Int32:
	case PlyScalarType::UInt32:
	case PlyScalarType::Float32:
		return 4;
	case PlyScalarType::Float64:
		return 8;
	case PlyScalarType::Unknown:
		return 0;
	}
	return 0;
}

bool readPlyBinaryScalar(const QByteArray& bytes, qint64& offset, PlyScalarType type, bool bigEndian, double* out)
{
	const int sz = plyTypeByteSize(type);
	if (sz <= 0 || !rangeOk(bytes, offset, sz)) {
		return false;
	}
	double v = 0.0;
	switch (type) {
	case PlyScalarType::Int8:
		v = double(readI8(bytes, offset));
		break;
	case PlyScalarType::UInt8:
		v = double(readU8(bytes, offset));
		break;
	case PlyScalarType::Int16:
		v = double(bigEndian ? qint16(readU16BE(bytes, offset)) : readI16(bytes, offset));
		break;
	case PlyScalarType::UInt16:
		v = double(bigEndian ? readU16BE(bytes, offset) : readU16(bytes, offset));
		break;
	case PlyScalarType::Int32:
		v = double(bigEndian ? qint32(readU32BE(bytes, offset)) : readI32(bytes, offset));
		break;
	case PlyScalarType::UInt32:
		v = double(bigEndian ? readU32BE(bytes, offset) : readU32(bytes, offset));
		break;
	case PlyScalarType::Float32:
		v = double(bigEndian ? readF32BE(bytes, offset) : readF32(bytes, offset));
		break;
	case PlyScalarType::Float64: {
		quint64 raw = 0;
		if (bigEndian) {
			raw = (quint64(readU32BE(bytes, offset)) << 32) | quint64(readU32BE(bytes, offset + 4));
		} else {
			raw = quint64(readU32(bytes, offset)) | (quint64(readU32(bytes, offset + 4)) << 32);
		}
		std::memcpy(&v, &raw, sizeof(v));
		break;
	}
	case PlyScalarType::Unknown:
		return false;
	}
	offset += sz;
	if (out) {
		*out = v;
	}
	return true;
}

} // namespace

// ---------------------------------------------------------------------------
// 1. Half-Life / GoldSrc SMD (.smd)
// ---------------------------------------------------------------------------

void decodeGoldSrcSmd(const QString& path, const QByteArray& bytes, ModelMesh* mesh, const ModelWorkControl& control)
{
	ModelWorkProgress work(control, ModelWorkPhase::Validating, &mesh->error);
	if (!work.check()) {
		return;
	}
	if (bytes.size() > kMaxTextBytes) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The SMD file exceeds the %1 MiB text limit.")
			.arg(kMaxTextBytes / (1024 * 1024));
		return;
	}

	const QString text = QString::fromUtf8(bytes);
	const QStringList lines = text.split(QLatin1Char('\n'));

	enum class Section { None, Nodes, Skeleton, Triangles };
	Section section = Section::None;

	bool sawVersion = false;
	struct RawNode {
		int id = -1;
		QString name;
		int parentId = -1;
	};
	QVector<RawNode> rawNodes;
	QHash<int, int> nodeIdToRawIndex;

	struct RawTimePose {
		int time = 0;
		QHash<int, ModelJointMatrix> localsByNodeId;
	};
	QVector<RawTimePose> timePoses;

	struct SmdSurfaceBuild {
		QString material;
		QVector<ModelVec3> positions;
		QVector<ModelVec3> normals;
		QVector<ModelTexCoord> texCoords;
		QVector<ModelTriangle> triangles;
		QVector<QVector<QPair<int, float>>> rawWeights; // (nodeId, weight)
		bool hasSkinWeights = false;
	};
	QVector<SmdSurfaceBuild> surfBuilds;
	QHash<QString, int> materialToSurface;

	int triState = 0; // 0 = expect material, 1..3 = expect vertex 0..2
	int currentSurfaceIdx = -1;
	std::array<ModelVec3, 3> triPos{};
	std::array<ModelVec3, 3> triNorm{};
	std::array<ModelTexCoord, 3> triUv{};
	std::array<QVector<QPair<int, float>>, 3> triWeights{};

	for (int lineNo = 0; lineNo < lines.size(); ++lineNo) {
		if (!work.step()) {
			return;
		}
		QString line = lines.at(lineNo);
		const qsizetype commentPos = line.indexOf(QStringLiteral("//"));
		if (commentPos >= 0) {
			line = line.left(commentPos);
		}
		const QString trimmed = line.trimmed();
		if (trimmed.isEmpty()) {
			continue;
		}

		if (section == Section::None) {
			const QStringList toks = splitQuotedTokens(trimmed);
			if (toks.isEmpty()) {
				continue;
			}
			const QString head = toks.at(0).toLower();
			if (head == QStringLiteral("version")) {
				bool ok = false;
				const int ver = toks.size() >= 2 ? toks.at(1).toInt(&ok) : 0;
				if (!ok || ver != 1) {
					mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Unsupported SMD version %1 (expected version 1).")
						.arg(toks.value(1));
					return;
				}
				sawVersion = true;
				mesh->version = ver;
			} else if (head == QStringLiteral("nodes")) {
				section = Section::Nodes;
			} else if (head == QStringLiteral("skeleton")) {
				section = Section::Skeleton;
			} else if (head == QStringLiteral("triangles")) {
				section = Section::Triangles;
				triState = 0;
			}
			continue;
		}

		if (trimmed.compare(QStringLiteral("end"), Qt::CaseInsensitive) == 0) {
			section = Section::None;
			triState = 0;
			continue;
		}

		if (section == Section::Nodes) {
			const QStringList toks = splitQuotedTokens(trimmed);
			if (toks.size() < 3) {
				continue;
			}
			bool okId = false;
			bool okParent = false;
			const int id = toks.at(0).toInt(&okId);
			const int parent = toks.at(2).toInt(&okParent);
			if (!okId || !okParent) {
				continue;
			}
			if (rawNodes.size() >= kMaxJoints) {
				mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The SMD skeleton exceeds %1 joints.").arg(kMaxJoints);
				return;
			}
			nodeIdToRawIndex.insert(id, int(rawNodes.size()));
			rawNodes.append({id, toks.at(1), parent});
		} else if (section == Section::Skeleton) {
			const QStringList toks = splitQuotedTokens(trimmed);
			if (toks.isEmpty()) {
				continue;
			}
			if (toks.at(0).compare(QStringLiteral("time"), Qt::CaseInsensitive) == 0 && toks.size() >= 2) {
				if (timePoses.size() >= kMaxFrames) {
					mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The SMD skeleton exceeds %1 frames.").arg(kMaxFrames);
					return;
				}
				RawTimePose pose;
				pose.time = toks.at(1).toInt();
				timePoses.append(std::move(pose));
			} else if (toks.size() >= 7 && !timePoses.isEmpty()) {
				bool okId = false;
				const int id = toks.at(0).toInt(&okId);
				if (!okId) {
					continue;
				}
				const float tx = toks.at(1).toFloat();
				const float ty = toks.at(2).toFloat();
				const float tz = toks.at(3).toFloat();
				const float rx = toks.at(4).toFloat();
				const float ry = toks.at(5).toFloat();
				const float rz = toks.at(6).toFloat();
				const ModelJointMatrix m = smdEulerMatrix(tx, ty, tz, rx, ry, rz);
				if (isFinite(m)) {
					timePoses.last().localsByNodeId.insert(id, m);
				}
			}
		} else if (section == Section::Triangles) {
			if (triState == 0) {
				QString mat = trimmed;
				if (mat.isEmpty()) {
					mat = QStringLiteral("default");
				}
				auto it = materialToSurface.constFind(mat);
				if (it == materialToSurface.constEnd()) {
					if (surfBuilds.size() >= kMaxSurfaces) {
						mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The SMD file exceeds %1 material surfaces.").arg(kMaxSurfaces);
						return;
					}
					currentSurfaceIdx = int(surfBuilds.size());
					materialToSurface.insert(mat, currentSurfaceIdx);
					SmdSurfaceBuild sb;
					sb.material = mat;
					surfBuilds.append(std::move(sb));
				} else {
					currentSurfaceIdx = it.value();
				}
				triState = 1;
			} else {
				const QStringList toks = splitQuotedTokens(trimmed);
				if (toks.size() < 9) {
					triState = 0;
					continue;
				}
				const int corner = triState - 1;
				const int parentBone = toks.at(0).toInt();
				triPos[size_t(corner)] = {toks.at(1).toFloat(), toks.at(2).toFloat(), toks.at(3).toFloat()};
				triNorm[size_t(corner)] = normalizedOrUp({toks.at(4).toFloat(), toks.at(5).toFloat(), toks.at(6).toFloat()});
				triUv[size_t(corner)] = {toks.at(7).toFloat(), 1.0f - toks.at(8).toFloat()};
				triWeights[size_t(corner)].clear();
				if (toks.size() >= 10) {
					const int links = toks.at(9).toInt();
					for (int k = 0; k < links && (10 + k * 2 + 1) < toks.size(); ++k) {
						const int bId = toks.at(10 + k * 2).toInt();
						const float w = toks.at(10 + k * 2 + 1).toFloat();
						if (std::isfinite(w) && w > 0.0f) {
							triWeights[size_t(corner)].append({bId, w});
						}
					}
				}
				if (triWeights[size_t(corner)].isEmpty() && nodeIdToRawIndex.contains(parentBone)) {
					triWeights[size_t(corner)].append({parentBone, 1.0f});
				}

				if (triState == 3) {
					SmdSurfaceBuild& sb = surfBuilds[currentSurfaceIdx];
					if (sb.triangles.size() >= kMaxSurfaceTriangles || sb.positions.size() + 3 > kMaxSurfaceVertices) {
						mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "SMD surface \"%1\" exceeds the geometry limit.")
							.arg(sb.material);
						return;
					}
					const int baseIdx = int(sb.positions.size());
					for (int c = 0; c < 3; ++c) {
						if (!isFinite(triPos[size_t(c)])) {
							triPos[size_t(c)] = {0.0f, 0.0f, 0.0f};
						}
						sb.positions.append(triPos[size_t(c)]);
						sb.normals.append(triNorm[size_t(c)]);
						sb.texCoords.append(triUv[size_t(c)]);
						if (!triWeights[size_t(c)].isEmpty()) {
							sb.hasSkinWeights = true;
						}
						sb.rawWeights.append(triWeights[size_t(c)]);
					}
					sb.triangles.append({baseIdx, baseIdx + 1, baseIdx + 2});
					triState = 0;
				} else {
					++triState;
				}
			}
		}
	}

	if (!sawVersion && rawNodes.isEmpty() && surfBuilds.isEmpty()) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The file does not look like a GoldSrc SMD model (missing \"version 1\").");
		return;
	}
	if (mesh->version == 0) {
		mesh->version = 1;
	}

	// Build topologically ordered skeleton from nodes + skeleton time frames.
	QHash<int, int> nodeIdToJoint;
	if (!rawNodes.isEmpty()) {
		QVector<int> rawParents(rawNodes.size(), -1);
		for (int i = 0; i < rawNodes.size(); ++i) {
			const auto it = nodeIdToRawIndex.constFind(rawNodes.at(i).parentId);
			rawParents[i] = (it != nodeIdToRawIndex.constEnd() && it.value() != i) ? it.value() : -1;
		}
		QVector<int> order;
		const QVector<int> oldToNew = topologicalJointOrder(rawParents, &order);

		QVector<int> parents(order.size(), -1);
		QVector<ModelJointMatrix> bindLocal(order.size(), modelJointIdentity());
		QSet<QString> usedNames;
		mesh->skeleton.sourceFormat = QStringLiteral("smd");
		mesh->skeleton.joints.reserve(order.size());

		for (int j = 0; j < order.size(); ++j) {
			const RawNode& rn = rawNodes.at(order.at(j));
			nodeIdToJoint.insert(rn.id, j);
			const int rawParent = rawParents.at(order.at(j));
			const int mappedParent = (rawParent >= 0 && oldToNew.at(rawParent) < j) ? oldToNew.at(rawParent) : -1;
			parents[j] = mappedParent;

			ModelJoint joint;
			joint.name = uniqueJointName(rn.name, usedNames, j);
			joint.parent = mappedParent;
			mesh->skeleton.joints.append(joint);

			if (!timePoses.isEmpty() && timePoses.first().localsByNodeId.contains(rn.id)) {
				bindLocal[j] = timePoses.first().localsByNodeId.value(rn.id);
			}
		}

		const QVector<ModelJointMatrix> bindModel = modelJointsToModelSpace(parents, bindLocal);
		if (bindModel.size() == mesh->skeleton.joints.size()) {
			for (int j = 0; j < mesh->skeleton.joints.size(); ++j) {
				mesh->skeleton.joints[j].bind = bindModel.at(j);
			}
		}

		// Build a skeletal clip whenever there are multiple frames, or when this is an animation-only SMD.
		if (timePoses.size() > 1 || (surfBuilds.isEmpty() && !timePoses.isEmpty())) {
			ModelSkeletalClip clip;
			clip.name = pathStem(path);
			if (clip.name.isEmpty()) {
				clip.name = QStringLiteral("sequence");
			}
			clip.framesPerSecond = 30.0;
			clip.loops = true;
			QVector<ModelJointMatrix> prevLocal = bindLocal;
			clip.frames.reserve(timePoses.size());
			for (const RawTimePose& tp : timePoses) {
				if (!work.step()) {
					return;
				}
				QVector<ModelJointMatrix> frameLocal = prevLocal;
				for (int j = 0; j < order.size(); ++j) {
					const int nodeId = rawNodes.at(order.at(j)).id;
					const auto it = tp.localsByNodeId.constFind(nodeId);
					if (it != tp.localsByNodeId.constEnd()) {
						frameLocal[j] = it.value();
					}
				}
				prevLocal = frameLocal;
				clip.frames.append(modelJointsToModelSpace(parents, frameLocal));
			}
			mesh->skeleton.clips.append(std::move(clip));
		}
	}

	// Build surfaces.
	for (int s = 0; s < surfBuilds.size(); ++s) {
		const SmdSurfaceBuild& sb = surfBuilds.at(s);
		if (sb.triangles.isEmpty()) {
			continue;
		}
		ModelSurface surface;
		surface.index = int(mesh->surfaces.size());
		surface.name = sb.material;
		surface.vertexCount = int(sb.positions.size());
		surface.triangles = sb.triangles;
		surface.texCoords = sb.texCoords;
		if (!sb.material.isEmpty() && sb.material != QStringLiteral("default")) {
			surface.skinPaths << sb.material;
		}

		ModelFrameGeometry frame0;
		frame0.positions = sb.positions;
		frame0.normals = sb.normals;
		surface.frames = {frame0};

		if (!mesh->skeleton.isEmpty() && sb.hasSkinWeights) {
			int maxLinks = 1;
			for (const auto& wlist : sb.rawWeights) {
				maxLinks = std::max(maxLinks, int(wlist.size()));
			}
			maxLinks = std::clamp(maxLinks, 1, kMaxInfluencesPerVertex);
			QVector<int> jIdx(surface.vertexCount * maxLinks, 0);
			QVector<float> jWt(surface.vertexCount * maxLinks, 0.0f);
			for (int v = 0; v < surface.vertexCount; ++v) {
				const auto& wlist = sb.rawWeights.at(v);
				int written = 0;
				for (const auto& pair : wlist) {
					if (written >= maxLinks) {
						break;
					}
					const auto jit = nodeIdToJoint.constFind(pair.first);
					if (jit != nodeIdToJoint.constEnd() && pair.second > 0.0f) {
						jIdx[v * maxLinks + written] = jit.value();
						jWt[v * maxLinks + written] = pair.second;
						++written;
					}
				}
				if (written == 0) {
					jIdx[v * maxLinks] = 0;
					jWt[v * maxLinks] = 1.0f;
				}
			}
			QString skinErr;
			if (!modelSkinningFromBindPose(mesh->skeleton, sb.positions, sb.normals, jIdx, jWt, maxLinks, &surface.skinning, &skinErr)) {
				mesh->error = skinErr;
				return;
			}
			normalizeModelSkinningWeights(&surface.skinning);
		}
		mesh->surfaces.append(std::move(surface));
	}

	if (mesh->surfaces.isEmpty() && mesh->skeleton.isEmpty()) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The SMD file contains neither geometry nor skeleton frames.");
		return;
	}

	mesh->geometryAvailable = !mesh->surfaces.isEmpty();
	if (!mesh->skeleton.isEmpty()) {
		ModelSkeletonBakeOptions bakeOpts;
		bakeOpts.includeBindPose = mesh->skeleton.clips.isEmpty();
		QString bakeErr;
		if (!bakeModelSkeleton(mesh, bakeOpts, &bakeErr, control)) {
			mesh->error = bakeErr;
			return;
		}
	} else {
		finalizeStaticSingleFrame(mesh, QStringLiteral("bind"));
	}

	mesh->detailLines << QCoreApplication::translate("SlopStudioModelMesh", "GoldSrc SMD v1: %1 joint(s), %2 skeleton time frame(s), %3 surface(s).")
		.arg(mesh->skeleton.joints.size()).arg(timePoses.size()).arg(mesh->surfaces.size());
}

// ---------------------------------------------------------------------------
// 2. Inter-Quake Export (.iqe)
// ---------------------------------------------------------------------------

void decodeIqe(const QString& path, const QByteArray& bytes, ModelMesh* mesh, const ModelWorkControl& control)
{
	Q_UNUSED(path);
	ModelWorkProgress work(control, ModelWorkPhase::Validating, &mesh->error);
	if (!work.check()) {
		return;
	}
	if (bytes.size() > kMaxTextBytes) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The IQE file exceeds the %1 MiB text limit.")
			.arg(kMaxTextBytes / (1024 * 1024));
		return;
	}

	const QString text = QString::fromUtf8(bytes);
	const QStringList lines = text.split(QLatin1Char('\n'));

	bool sawHeader = false;
	struct RawJoint {
		QString name;
		int parent = -1;
	};
	QVector<RawJoint> rawJoints;
	QVector<ModelJointMatrix> bindLocals;

	struct IqeSurfaceBuild {
		QString name;
		QString material;
		int globalVertexBase = 0;
		QVector<ModelVec3> positions;
		QVector<ModelVec3> normals;
		QVector<ModelTexCoord> texCoords;
		QVector<ModelTriangle> triangles;
		QVector<QVector<QPair<int, float>>> weights;
		bool hasWeights = false;
	};
	QVector<IqeSurfaceBuild> surfBuilds;
	int totalVerticesSoFar = 0;

	struct RawClip {
		QString name;
		double fps = 30.0;
		bool loops = false;
		QVector<QVector<ModelJointMatrix>> localFrames;
	};
	QVector<RawClip> rawClips;
	bool inAnimation = false;
	bool inFrame = false;

	auto ensureSurface = [&]() -> IqeSurfaceBuild& {
		if (surfBuilds.isEmpty()) {
			IqeSurfaceBuild sb;
			sb.name = QStringLiteral("mesh0");
			sb.globalVertexBase = totalVerticesSoFar;
			surfBuilds.append(std::move(sb));
		}
		return surfBuilds.last();
	};

	for (int lineNo = 0; lineNo < lines.size(); ++lineNo) {
		if (!work.step()) {
			return;
		}
		QString raw = lines.at(lineNo);
		if (lineNo == 0 && raw.trimmed().startsWith(QStringLiteral("# Inter-Quake Export"), Qt::CaseInsensitive)) {
			sawHeader = true;
			continue;
		}
		const qsizetype hashPos = raw.indexOf(QLatin1Char('#'));
		if (hashPos >= 0) {
			raw = raw.left(hashPos);
		}
		const QString trimmed = raw.trimmed();
		if (trimmed.isEmpty()) {
			continue;
		}
		const QStringList toks = splitQuotedTokens(trimmed);
		if (toks.isEmpty()) {
			continue;
		}
		const QString cmd = toks.at(0).toLower();

		if (cmd == QStringLiteral("joint")) {
			if (rawJoints.size() >= kMaxJoints) {
				mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The IQE skeleton exceeds %1 joints.").arg(kMaxJoints);
				return;
			}
			const QString jName = toks.size() >= 2 ? toks.at(1) : QStringLiteral("joint_%1").arg(rawJoints.size());
			const int parent = toks.size() >= 3 ? toks.at(2).toInt() : -1;
			rawJoints.append({jName, parent});
			inAnimation = false;
			inFrame = false;
		} else if (cmd == QStringLiteral("poses")) {
			inAnimation = false;
			inFrame = false;
		} else if (cmd == QStringLiteral("animation")) {
			if (rawClips.size() >= kMaxFrames) {
				continue;
			}
			RawClip clip;
			clip.name = toks.size() >= 2 && !toks.at(1).isEmpty() ? toks.at(1) : QStringLiteral("anim_%1").arg(rawClips.size());
			rawClips.append(std::move(clip));
			inAnimation = true;
			inFrame = false;
		} else if (cmd == QStringLiteral("framerate") && inAnimation && !rawClips.isEmpty() && toks.size() >= 2) {
			const double fps = toks.at(1).toDouble();
			if (std::isfinite(fps) && fps > 0.0) {
				rawClips.last().fps = fps;
			}
		} else if (cmd == QStringLiteral("loop") && inAnimation && !rawClips.isEmpty()) {
			rawClips.last().loops = true;
		} else if (cmd == QStringLiteral("frame") && inAnimation && !rawClips.isEmpty()) {
			if (rawClips.last().localFrames.size() >= kMaxFrames) {
				mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "IQE animation exceeds %1 frames.").arg(kMaxFrames);
				return;
			}
			rawClips.last().localFrames.append(QVector<ModelJointMatrix>{});
			inFrame = true;
		} else if (cmd == QStringLiteral("pq") || cmd == QStringLiteral("pm") || cmd == QStringLiteral("pa")) {
			ModelJointMatrix m = modelJointIdentity();
			if (cmd == QStringLiteral("pq") && toks.size() >= 8) {
				const ModelVec3 t{toks.at(1).toFloat(), toks.at(2).toFloat(), toks.at(3).toFloat()};
				const ModelQuat q = modelQuatNormalized({toks.at(4).toFloat(), toks.at(5).toFloat(), toks.at(6).toFloat(), toks.at(7).toFloat()});
				ModelVec3 s{1.0f, 1.0f, 1.0f};
				if (toks.size() >= 11) {
					s = {toks.at(8).toFloat(), toks.at(9).toFloat(), toks.at(10).toFloat()};
				}
				m = modelJointMatrix(q, t, s);
			} else if (cmd == QStringLiteral("pm") && toks.size() >= 13) {
				m.m[3] = toks.at(1).toFloat();
				m.m[7] = toks.at(2).toFloat();
				m.m[11] = toks.at(3).toFloat();
				m.m[0] = toks.at(4).toFloat();
				m.m[1] = toks.at(5).toFloat();
				m.m[2] = toks.at(6).toFloat();
				m.m[4] = toks.at(7).toFloat();
				m.m[5] = toks.at(8).toFloat();
				m.m[6] = toks.at(9).toFloat();
				m.m[8] = toks.at(10).toFloat();
				m.m[9] = toks.at(11).toFloat();
				m.m[10] = toks.at(12).toFloat();
			} else if (cmd == QStringLiteral("pa") && toks.size() >= 7) {
				const float tx = toks.at(1).toFloat(), ty = toks.at(2).toFloat(), tz = toks.at(3).toFloat();
				const float rx = toks.at(4).toFloat(), ry = toks.at(5).toFloat(), rz = toks.at(6).toFloat();
				m = smdEulerMatrix(tx, ty, tz, rx, ry, rz);
			}
			if (!isFinite(m)) {
				m = modelJointIdentity();
			}
			if (inFrame && !rawClips.isEmpty() && !rawClips.last().localFrames.isEmpty()) {
				rawClips.last().localFrames.last().append(m);
			} else {
				bindLocals.append(m);
			}
		} else if (cmd == QStringLiteral("mesh")) {
			if (surfBuilds.size() >= kMaxSurfaces) {
				mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The IQE file exceeds %1 meshes.").arg(kMaxSurfaces);
				return;
			}
			IqeSurfaceBuild sb;
			sb.name = toks.size() >= 2 && !toks.at(1).isEmpty() ? toks.at(1) : QStringLiteral("mesh%1").arg(surfBuilds.size());
			sb.globalVertexBase = totalVerticesSoFar;
			surfBuilds.append(std::move(sb));
			inAnimation = false;
			inFrame = false;
		} else if (cmd == QStringLiteral("material")) {
			IqeSurfaceBuild& sb = ensureSurface();
			if (toks.size() >= 2) {
				sb.material = toks.at(1);
			}
		} else if (cmd == QStringLiteral("vp") && toks.size() >= 4) {
			IqeSurfaceBuild& sb = ensureSurface();
			if (sb.positions.size() >= kMaxSurfaceVertices) {
				mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "IQE mesh \"%1\" exceeds the vertex limit.").arg(sb.name);
				return;
			}
			ModelVec3 p{toks.at(1).toFloat(), toks.at(2).toFloat(), toks.at(3).toFloat()};
			if (!isFinite(p)) {
				p = {0.0f, 0.0f, 0.0f};
			}
			sb.positions.append(p);
			++totalVerticesSoFar;
		} else if (cmd == QStringLiteral("vn") && toks.size() >= 4) {
			IqeSurfaceBuild& sb = ensureSurface();
			sb.normals.append(normalizedOrUp({toks.at(1).toFloat(), toks.at(2).toFloat(), toks.at(3).toFloat()}));
		} else if (cmd == QStringLiteral("vt") && toks.size() >= 3) {
			IqeSurfaceBuild& sb = ensureSurface();
			float u = toks.at(1).toFloat();
			float v = toks.at(2).toFloat();
			if (!std::isfinite(u)) { u = 0.0f; }
			if (!std::isfinite(v)) { v = 0.0f; }
			sb.texCoords.append({u, v});
		} else if (cmd == QStringLiteral("vb") && toks.size() >= 3) {
			IqeSurfaceBuild& sb = ensureSurface();
			QVector<QPair<int, float>> wlist;
			for (int k = 1; k + 1 < toks.size(); k += 2) {
				const int jIdx = toks.at(k).toInt();
				const float w = toks.at(k + 1).toFloat();
				if (std::isfinite(w) && w > 0.0f) {
					wlist.append({jIdx, w});
				}
			}
			if (!wlist.isEmpty()) {
				sb.hasWeights = true;
			}
			sb.weights.append(std::move(wlist));
		} else if ((cmd == QStringLiteral("fm") || cmd == QStringLiteral("fa")) && toks.size() >= 4) {
			IqeSurfaceBuild& sb = ensureSurface();
			const bool absolute = (cmd == QStringLiteral("fa"));
			QVector<int> poly;
			poly.reserve(toks.size() - 1);
			for (int k = 1; k < toks.size(); ++k) {
				int idx = toks.at(k).toInt();
				if (absolute) {
					idx -= sb.globalVertexBase;
				}
				if (idx < 0 || idx >= sb.positions.size()) {
					poly.clear();
					break;
				}
				poly.append(idx);
			}
			// IQE/IQM triangles wind clockwise; flip (b, c) to SlopStudio CCW.
			for (int k = 1; k + 1 < poly.size(); ++k) {
				if (sb.triangles.size() >= kMaxSurfaceTriangles) {
					mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "IQE mesh \"%1\" exceeds the triangle limit.").arg(sb.name);
					return;
				}
				sb.triangles.append({poly.at(0), poly.at(k + 1), poly.at(k)});
			}
		}
	}

	if (!sawHeader && rawJoints.isEmpty() && surfBuilds.isEmpty()) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The file does not look like an Inter-Quake Export (.iqe) model.");
		return;
	}
	mesh->version = 1;

	// Build skeleton if joints exist.
	QVector<int> oldToNew;
	if (!rawJoints.isEmpty()) {
		QVector<int> rawParents(rawJoints.size(), -1);
		for (int i = 0; i < rawJoints.size(); ++i) {
			const int p = rawJoints.at(i).parent;
			rawParents[i] = (p >= 0 && p < rawJoints.size() && p != i) ? p : -1;
		}
		QVector<int> order;
		oldToNew = topologicalJointOrder(rawParents, &order);

		QVector<int> parents(order.size(), -1);
		QVector<ModelJointMatrix> orderedBind(order.size(), modelJointIdentity());
		QSet<QString> usedNames;
		mesh->skeleton.sourceFormat = QStringLiteral("iqe");
		mesh->skeleton.joints.reserve(order.size());

		for (int j = 0; j < order.size(); ++j) {
			const int orig = order.at(j);
			const int rawParent = rawParents.at(orig);
			const int mappedParent = (rawParent >= 0 && oldToNew.at(rawParent) < j) ? oldToNew.at(rawParent) : -1;
			parents[j] = mappedParent;

			ModelJoint joint;
			joint.name = uniqueJointName(rawJoints.at(orig).name, usedNames, j);
			joint.parent = mappedParent;
			mesh->skeleton.joints.append(joint);
			if (orig < bindLocals.size()) {
				orderedBind[j] = bindLocals.at(orig);
			}
		}

		const QVector<ModelJointMatrix> bindModel = modelJointsToModelSpace(parents, orderedBind);
		if (bindModel.size() == mesh->skeleton.joints.size()) {
			for (int j = 0; j < mesh->skeleton.joints.size(); ++j) {
				mesh->skeleton.joints[j].bind = bindModel.at(j);
			}
		}

		for (const RawClip& rc : rawClips) {
			if (rc.localFrames.isEmpty()) {
				continue;
			}
			ModelSkeletalClip clip;
			clip.name = rc.name;
			clip.framesPerSecond = rc.fps;
			clip.loops = rc.loops;
			clip.frames.reserve(rc.localFrames.size());
			for (const QVector<ModelJointMatrix>& rawFrame : rc.localFrames) {
				QVector<ModelJointMatrix> frameLocal = orderedBind;
				for (int j = 0; j < order.size(); ++j) {
					const int orig = order.at(j);
					if (orig < rawFrame.size()) {
						frameLocal[j] = rawFrame.at(orig);
					}
				}
				clip.frames.append(modelJointsToModelSpace(parents, frameLocal));
			}
			mesh->skeleton.clips.append(std::move(clip));
		}
	}

	// Build surfaces.
	for (const IqeSurfaceBuild& sb : surfBuilds) {
		if (sb.positions.isEmpty() || sb.triangles.isEmpty()) {
			continue;
		}
		ModelSurface surface;
		surface.index = int(mesh->surfaces.size());
		surface.name = sb.name;
		surface.vertexCount = int(sb.positions.size());
		surface.triangles = sb.triangles;
		if (!sb.material.isEmpty()) {
			surface.skinPaths << sb.material;
		}
		surface.texCoords = sb.texCoords;
		if (surface.texCoords.size() < surface.vertexCount) {
			surface.texCoords.resize(surface.vertexCount, ModelTexCoord{0.0f, 0.0f});
		} else if (surface.texCoords.size() > surface.vertexCount) {
			surface.texCoords.resize(surface.vertexCount);
		}

		ModelFrameGeometry frame0;
		frame0.positions = sb.positions;
		if (sb.normals.size() == surface.vertexCount) {
			frame0.normals = sb.normals;
		} else {
			frame0.normals = modelFaceNormals(surface, frame0.positions);
		}
		surface.frames = {frame0};

		if (!mesh->skeleton.isEmpty() && sb.hasWeights) {
			int maxLinks = 1;
			for (const auto& wl : sb.weights) {
				maxLinks = std::max(maxLinks, int(wl.size()));
			}
			maxLinks = std::clamp(maxLinks, 1, kMaxInfluencesPerVertex);
			QVector<int> jIdx(surface.vertexCount * maxLinks, 0);
			QVector<float> jWt(surface.vertexCount * maxLinks, 0.0f);
			for (int v = 0; v < surface.vertexCount; ++v) {
				int written = 0;
				if (v < sb.weights.size()) {
					for (const auto& pair : sb.weights.at(v)) {
						if (written >= maxLinks) {
							break;
						}
						if (pair.first >= 0 && pair.first < oldToNew.size() && pair.second > 0.0f) {
							jIdx[v * maxLinks + written] = oldToNew.at(pair.first);
							jWt[v * maxLinks + written] = pair.second;
							++written;
						}
					}
				}
				if (written == 0) {
					jIdx[v * maxLinks] = 0;
					jWt[v * maxLinks] = 1.0f;
				}
			}
			QString skinErr;
			if (!modelSkinningFromBindPose(mesh->skeleton, frame0.positions, frame0.normals, jIdx, jWt, maxLinks, &surface.skinning, &skinErr)) {
				mesh->error = skinErr;
				return;
			}
			normalizeModelSkinningWeights(&surface.skinning);
		}
		mesh->surfaces.append(std::move(surface));
	}

	if (mesh->surfaces.isEmpty() && mesh->skeleton.isEmpty()) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The IQE file contains no meshes or joints.");
		return;
	}

	mesh->geometryAvailable = !mesh->surfaces.isEmpty();
	if (!mesh->skeleton.isEmpty()) {
		ModelSkeletonBakeOptions bakeOpts;
		bakeOpts.includeBindPose = true;
		QString bakeErr;
		if (!bakeModelSkeleton(mesh, bakeOpts, &bakeErr, control)) {
			mesh->error = bakeErr;
			return;
		}
	} else {
		finalizeStaticSingleFrame(mesh, QStringLiteral("bind"));
	}

	mesh->detailLines << QCoreApplication::translate("SlopStudioModelMesh", "Inter-Quake Export (IQE): %1 surface(s), %2 joint(s), %3 clip(s).")
		.arg(mesh->surfaces.size()).arg(mesh->skeleton.joints.size()).arg(mesh->skeleton.clips.size());
}

// ---------------------------------------------------------------------------
// 3. MagicaVoxel (.vox)
// ---------------------------------------------------------------------------

void decodeMagicaVoxel(const QByteArray& bytes, ModelMesh* mesh, const ModelWorkControl& control)
{
	ModelWorkProgress work(control, ModelWorkPhase::Validating, &mesh->error);
	if (!work.check()) {
		return;
	}
	if (bytes.size() < 20 || !bytes.startsWith(QByteArrayLiteral("VOX "))) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The file is not a MagicaVoxel VOX model.");
		return;
	}
	const quint32 version = readU32(bytes, 4);
	mesh->version = int(version);
	if (bytes.mid(8, 4) != QByteArrayLiteral("MAIN")) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The VOX file is missing its MAIN container chunk.");
		return;
	}
	const quint32 mainContent = readU32(bytes, 12);
	const quint32 mainChildren = readU32(bytes, 16);
	const qint64 childrenStart = 20 + qint64(mainContent);
	const qint64 childrenEnd = std::min<qint64>(bytes.size(), childrenStart + qint64(mainChildren));
	if (childrenStart > bytes.size()) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The VOX MAIN chunk extends past the end of the file.");
		return;
	}

	struct VoxCell {
		quint8 x = 0;
		quint8 y = 0;
		quint8 z = 0;
		quint8 color = 1;
	};
	int sizeX = 0, sizeY = 0, sizeZ = 0;
	QVector<VoxCell> voxels;
	std::array<QRgb, 256> palette{};
	for (int i = 0; i < 256; ++i) {
		const quint32 c = kVoxDefaultPalette[i];
		const int r = int(c & 0xffu);
		const int g = int((c >> 8) & 0xffu);
		const int b = int((c >> 16) & 0xffu);
		const int a = int((c >> 24) & 0xffu);
		palette[size_t(i)] = qRgba(r, g, b, a);
	}
	bool hasCustomPalette = false;
	int modelCount = 0;

	qint64 pos = childrenStart;
	while (pos + 12 <= childrenEnd) {
		if (!work.step()) {
			return;
		}
		const QByteArray id = bytes.mid(qsizetype(pos), 4);
		const quint32 contentSz = readU32(bytes, pos + 4);
		const quint32 childSz = readU32(bytes, pos + 8);
		const qint64 contentOff = pos + 12;
		const qint64 nextPos = contentOff + qint64(contentSz) + qint64(childSz);
		if (nextPos > bytes.size() || nextPos <= pos) {
			break;
		}

		if (id == QByteArrayLiteral("SIZE") && contentSz >= 12) {
			if (modelCount == 0) {
				sizeX = int(readU32(bytes, contentOff));
				sizeY = int(readU32(bytes, contentOff + 4));
				sizeZ = int(readU32(bytes, contentOff + 8));
			}
			++modelCount;
		} else if (id == QByteArrayLiteral("XYZI") && contentSz >= 4 && voxels.isEmpty()) {
			const quint32 numVoxels = readU32(bytes, contentOff);
			const quint32 maxPossible = (contentSz - 4) / 4;
			const quint32 count = std::min(numVoxels, std::min<quint32>(maxPossible, 500000u));
			voxels.reserve(int(count));
			for (quint32 i = 0; i < count; ++i) {
				const qint64 vOff = contentOff + 4 + qint64(i) * 4;
				VoxCell c;
				c.x = readU8(bytes, vOff);
				c.y = readU8(bytes, vOff + 1);
				c.z = readU8(bytes, vOff + 2);
				c.color = readU8(bytes, vOff + 3);
				if (c.color > 0) {
					voxels.append(c);
				}
			}
		} else if (id == QByteArrayLiteral("RGBA") && contentSz >= 1024) {
			hasCustomPalette = true;
			for (int i = 0; i < 255; ++i) {
				const qint64 cOff = contentOff + qint64(i) * 4;
				const int r = readU8(bytes, cOff);
				const int g = readU8(bytes, cOff + 1);
				const int b = readU8(bytes, cOff + 2);
				const int a = readU8(bytes, cOff + 3);
				palette[size_t(i + 1)] = qRgba(r, g, b, a == 0 ? 255 : a);
			}
		}
		pos = nextPos;
	}

	if (voxels.isEmpty()) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The VOX file contains no filled voxels.");
		return;
	}

	// Compute bounds from actual voxels if SIZE wasn't set or was smaller.
	for (const VoxCell& c : voxels) {
		sizeX = std::max(sizeX, int(c.x) + 1);
		sizeY = std::max(sizeY, int(c.y) + 1);
		sizeZ = std::max(sizeZ, int(c.z) + 1);
	}
	if (sizeX <= 0 || sizeY <= 0 || sizeZ <= 0 || sizeX > 256 || sizeY > 256 || sizeZ > 256) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The VOX grid size %1 x %2 x %3 is outside the 256^3 limit.")
			.arg(sizeX).arg(sizeY).arg(sizeZ);
		return;
	}

	QVector<quint8> grid(sizeX * sizeY * sizeZ, 0);
	const auto gridIndex = [&](int x, int y, int z) -> int {
		return (z * sizeY + y) * sizeX + x;
	};
	for (const VoxCell& c : voxels) {
		if (c.x < sizeX && c.y < sizeY && c.z < sizeZ) {
			grid[gridIndex(c.x, c.y, c.z)] = c.color;
		}
	}
	const auto isSolid = [&](int x, int y, int z) -> bool {
		if (x < 0 || y < 0 || z < 0 || x >= sizeX || y >= sizeY || z >= sizeZ) {
			return false;
		}
		return grid.at(gridIndex(x, y, z)) != 0;
	};

	const float pivotX = float(sizeX) * 0.5f;
	const float pivotY = float(sizeY) * 0.5f;

	ModelSurface surface;
	surface.index = 0;
	surface.name = QStringLiteral("voxels");
	surface.skinPaths << QStringLiteral("palette");

	ModelFrameGeometry frame0;
	auto emitQuad = [&](const ModelVec3& p0, const ModelVec3& p1, const ModelVec3& p2, const ModelVec3& p3,
						const ModelVec3& n, quint8 colorIdx) -> bool {
		if (frame0.positions.size() + 4 > kMaxSurfaceVertices || surface.triangles.size() + 2 > kMaxSurfaceTriangles) {
			return false;
		}
		const int base = int(frame0.positions.size());
		const float u = (float(colorIdx & 15) + 0.5f) / 16.0f;
		const float v = (float(colorIdx >> 4) + 0.5f) / 16.0f;
		frame0.positions.append(p0);
		frame0.positions.append(p1);
		frame0.positions.append(p2);
		frame0.positions.append(p3);
		frame0.normals.append(n);
		frame0.normals.append(n);
		frame0.normals.append(n);
		frame0.normals.append(n);
		surface.texCoords.append({u, v});
		surface.texCoords.append({u, v});
		surface.texCoords.append({u, v});
		surface.texCoords.append({u, v});
		surface.triangles.append({base, base + 1, base + 2});
		surface.triangles.append({base, base + 2, base + 3});
		return true;
	};

	for (const VoxCell& c : voxels) {
		if (!work.step()) {
			return;
		}
		const int ix = c.x, iy = c.y, iz = c.z;
		const float x0 = float(ix) - pivotX, x1 = x0 + 1.0f;
		const float y0 = float(iy) - pivotY, y1 = y0 + 1.0f;
		const float z0 = float(iz), z1 = z0 + 1.0f;
		bool ok = true;
		if (!isSolid(ix, iy, iz + 1)) {
			ok &= emitQuad({x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}, {0.0f, 0.0f, 1.0f}, c.color);
		}
		if (!isSolid(ix, iy, iz - 1)) {
			ok &= emitQuad({x0, y1, z0}, {x1, y1, z0}, {x1, y0, z0}, {x0, y0, z0}, {0.0f, 0.0f, -1.0f}, c.color);
		}
		if (!isSolid(ix + 1, iy, iz)) {
			ok &= emitQuad({x1, y0, z0}, {x1, y1, z0}, {x1, y1, z1}, {x1, y0, z1}, {1.0f, 0.0f, 0.0f}, c.color);
		}
		if (!isSolid(ix - 1, iy, iz)) {
			ok &= emitQuad({x0, y1, z0}, {x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {-1.0f, 0.0f, 0.0f}, c.color);
		}
		if (!isSolid(ix, iy + 1, iz)) {
			ok &= emitQuad({x1, y1, z0}, {x0, y1, z0}, {x0, y1, z1}, {x1, y1, z1}, {0.0f, 1.0f, 0.0f}, c.color);
		}
		if (!isSolid(ix, iy - 1, iz)) {
			ok &= emitQuad({x0, y0, z0}, {x1, y0, z0}, {x1, y0, z1}, {x0, y0, z1}, {0.0f, -1.0f, 0.0f}, c.color);
		}
		if (!ok) {
			mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The meshed VOX model exceeds the surface geometry cap.");
			return;
		}
	}

	surface.vertexCount = int(frame0.positions.size());
	surface.frames = {std::move(frame0)};
	mesh->surfaces = {std::move(surface)};

	// 16x16 embedded palette texture (matching KVX).
	QImage palImg(16, 16, QImage::Format_RGBA8888);
	for (int idx = 0; idx < 256; ++idx) {
		palImg.setPixel(idx & 15, idx >> 4, palette[size_t(idx)]);
	}
	ModelEmbeddedSkin skin;
	skin.index = 0;
	skin.name = QStringLiteral("palette");
	skin.image = palImg;
	mesh->embeddedSkins = {skin};

	finalizeStaticSingleFrame(mesh, QStringLiteral("voxels"));
	mesh->detailLines << QCoreApplication::translate("SlopStudioModelMesh", "MagicaVoxel VOX v%1: %2 x %3 x %4 grid, %5 filled voxel(s), %6.")
		.arg(version).arg(sizeX).arg(sizeY).arg(sizeZ).arg(voxels.size())
		.arg(hasCustomPalette ? QCoreApplication::translate("SlopStudioModelMesh", "embedded RGBA palette")
							  : QCoreApplication::translate("SlopStudioModelMesh", "default MagicaVoxel palette"));
}

// ---------------------------------------------------------------------------
// 4. DarkPlaces ZYM (ZYMOTICMODEL type 1, big-endian)
// ---------------------------------------------------------------------------

void decodeDarkPlacesZym(const QByteArray& bytes, ModelMesh* mesh, const ModelWorkControl& control)
{
	ModelWorkProgress work(control, ModelWorkPhase::Validating, &mesh->error);
	if (!work.check()) {
		return;
	}
	// Header: 12-byte id + 11 x 4B ints/floats (68B) + 9 lumps x 8B (72B) = 140 bytes.
	if (bytes.size() < 140 || !bytes.startsWith(QByteArrayView("ZYMOTICMODEL", 12))) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The file is not a DarkPlaces ZYM model.");
		return;
	}
	const qint32 type = qint32(readU32BE(bytes, 12));
	if (type != 1) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Unsupported ZYM model type %1 (only type 1 is supported).").arg(type);
		return;
	}
	mesh->version = type;

	const qint32 numVerts = qint32(readU32BE(bytes, 48));
	const qint32 numTris = qint32(readU32BE(bytes, 52));
	const qint32 numShaders = qint32(readU32BE(bytes, 56));
	const qint32 numBones = qint32(readU32BE(bytes, 60));
	const qint32 numScenes = qint32(readU32BE(bytes, 64));

	if (numVerts <= 0 || numVerts > kMaxSurfaceVertices || numTris <= 0 || numTris > kMaxSurfaceTriangles
		|| numShaders <= 0 || numShaders > kMaxSurfaces || numBones <= 0 || numBones > kMaxJoints
		|| numScenes < 0 || numScenes > kMaxFrames) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "ZYM header counts are outside supported limits.");
		return;
	}

	struct ZymLump {
		qint64 start = 0;
		qint64 length = 0;
	};
	std::array<ZymLump, 9> lumps{};
	for (int i = 0; i < 9; ++i) {
		lumps[size_t(i)].start = qint64(qint32(readU32BE(bytes, 68 + i * 8)));
		lumps[size_t(i)].length = qint64(qint32(readU32BE(bytes, 72 + i * 8)));
		if (lumps[size_t(i)].length > 0 && !rangeOk(bytes, lumps[size_t(i)].start, lumps[size_t(i)].length)) {
			mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "ZYM lump %1 extends past the end of the file.").arg(i);
			return;
		}
	}
	const ZymLump& lumpScenes = lumps[0];
	const ZymLump& lumpPoses = lumps[1];
	const ZymLump& lumpBones = lumps[2];
	const ZymLump& lumpVertBoneCounts = lumps[3];
	const ZymLump& lumpVerts = lumps[4];
	const ZymLump& lumpTexCoords = lumps[5];
	const ZymLump& lumpRender = lumps[6];
	const ZymLump& lumpShaders = lumps[7];

	if (lumpBones.length < qint64(numBones) * 40 || lumpVertBoneCounts.length < qint64(numVerts) * 4
		|| lumpTexCoords.length < qint64(numVerts) * 8) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Required ZYM bone, weight-count, or UV lumps are truncated.");
		return;
	}

	// Read bones (40 bytes each: char name[32], int32 flags, int32 parent).
	QVector<int> rawParents(numBones, -1);
	QVector<QString> rawNames(numBones);
	QVector<quint32> rawFlags(numBones, 0);
	for (int b = 0; b < numBones; ++b) {
		const qint64 off = lumpBones.start + qint64(b) * 40;
		rawNames[b] = readFixedName(bytes, off, 32);
		rawFlags[b] = readU32BE(bytes, off + 32);
		const qint32 p = qint32(readU32BE(bytes, off + 36));
		rawParents[b] = (p >= 0 && p < numBones && p != b) ? p : -1;
	}
	QVector<int> order;
	const QVector<int> oldToNew = topologicalJointOrder(rawParents, &order);
	QVector<int> parents(numBones, -1);
	QSet<QString> usedNames;
	mesh->skeleton.sourceFormat = QStringLiteral("zym");
	mesh->skeleton.joints.reserve(numBones);
	for (int j = 0; j < numBones; ++j) {
		const int orig = order.at(j);
		const int rp = rawParents.at(orig);
		parents[j] = (rp >= 0 && oldToNew.at(rp) < j) ? oldToNew.at(rp) : -1;
		ModelJoint joint;
		joint.name = uniqueJointName(rawNames.at(orig), usedNames, j);
		joint.parent = parents[j];
		joint.flags = rawFlags.at(orig);
		joint.bind = modelJointIdentity();
		mesh->skeleton.joints.append(joint);
	}

	// Read poses (48 bytes per bone per pose: 3x4 row-major big-endian floats in model space).
	const qint64 poseStride = qint64(numBones) * 48;
	const int numPoses = poseStride > 0 ? int(std::min<qint64>(lumpPoses.length / poseStride, kMaxFrames)) : 0;
	QVector<QVector<ModelJointMatrix>> poses;
	poses.reserve(numPoses);
	for (int p = 0; p < numPoses; ++p) {
		if (!work.step()) {
			return;
		}
		QVector<ModelJointMatrix> frameMats(numBones, modelJointIdentity());
		for (int orig = 0; orig < numBones; ++orig) {
			const qint64 mOff = lumpPoses.start + qint64(p) * poseStride + qint64(orig) * 48;
			ModelJointMatrix mat;
			for (int k = 0; k < 12; ++k) {
				mat.m[k] = readF32BE(bytes, mOff + k * 4);
			}
			if (isFinite(mat)) {
				frameMats[oldToNew.at(orig)] = mat;
			}
		}
		poses.append(std::move(frameMats));
	}
	if (!poses.isEmpty()) {
		for (int j = 0; j < numBones; ++j) {
			mesh->skeleton.joints[j].bind = poses.first().at(j);
		}
	}

	// Read scenes (72 bytes each).
	if (numScenes > 0 && lumpScenes.length >= qint64(numScenes) * 72 && !poses.isEmpty()) {
		for (int s = 0; s < numScenes; ++s) {
			const qint64 off = lumpScenes.start + qint64(s) * 72;
			const QString sceneName = readFixedName(bytes, off, 32);
			const float fps = readF32BE(bytes, off + 60);
			const qint32 start = qint32(readU32BE(bytes, off + 64));
			const qint32 length = qint32(readU32BE(bytes, off + 68));
			if (start < 0 || length <= 0 || start >= poses.size()) {
				continue;
			}
			ModelSkeletalClip clip;
			clip.name = sceneName.isEmpty() ? QStringLiteral("scene_%1").arg(s) : sceneName;
			clip.framesPerSecond = (std::isfinite(fps) && fps > 0.0f) ? double(fps) : 10.0;
			clip.loops = true;
			const int end = std::min(int(poses.size()), start + length);
			for (int f = start; f < end; ++f) {
				clip.frames.append(poses.at(f));
			}
			if (!clip.frames.isEmpty()) {
				mesh->skeleton.clips.append(std::move(clip));
			}
		}
	} else if (poses.size() > 1) {
		ModelSkeletalClip clip;
		clip.name = QStringLiteral("poses");
		clip.framesPerSecond = 10.0;
		clip.frames = poses;
		mesh->skeleton.clips.append(std::move(clip));
	}

	// Read vertex bone counts and weighted offsets.
	QVector<int> vertBoneCounts(numVerts, 0);
	qint64 totalBoneVerts = 0;
	for (int v = 0; v < numVerts; ++v) {
		const qint32 c = qint32(readU32BE(bytes, lumpVertBoneCounts.start + qint64(v) * 4));
		if (c <= 0 || c > kMaxInfluencesPerVertex) {
			mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "ZYM vertex %1 declares an invalid bone count (%2).").arg(v).arg(c);
			return;
		}
		vertBoneCounts[v] = c;
		totalBoneVerts += c;
	}
	if (lumpVerts.length < totalBoneVerts * 16) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "ZYM vertex lump is shorter than declared by vertbonecounts.");
		return;
	}

	ModelSurfaceSkinning fullSkinning;
	fullSkinning.first.reserve(numVerts);
	fullSkinning.count.reserve(numVerts);
	fullSkinning.influences.reserve(int(totalBoneVerts));
	qint64 vCursor = lumpVerts.start;
	for (int v = 0; v < numVerts; ++v) {
		if (!work.step()) {
			return;
		}
		const int cnt = vertBoneCounts.at(v);
		fullSkinning.first.append(int(fullSkinning.influences.size()));
		fullSkinning.count.append(cnt);
		const float invWeight = 1.0f / float(cnt);
		for (int k = 0; k < cnt; ++k) {
			const qint32 rawBone = qint32(readU32BE(bytes, vCursor));
			const float ox = readF32BE(bytes, vCursor + 4);
			const float oy = readF32BE(bytes, vCursor + 8);
			const float oz = readF32BE(bytes, vCursor + 12);
			vCursor += 16;
			ModelJointInfluence inf;
			inf.joint = (rawBone >= 0 && rawBone < numBones) ? oldToNew.at(rawBone) : 0;
			inf.weight = invWeight;
			inf.offset = {std::isfinite(ox) ? ox : 0.0f, std::isfinite(oy) ? oy : 0.0f, std::isfinite(oz) ? oz : 0.0f};
			fullSkinning.influences.append(inf);
		}
	}

	QVector<ModelTexCoord> fullUvs(numVerts);
	for (int v = 0; v < numVerts; ++v) {
		const float u = readF32BE(bytes, lumpTexCoords.start + qint64(v) * 8);
		const float t = readF32BE(bytes, lumpTexCoords.start + qint64(v) * 8 + 4);
		fullUvs[v] = {std::isfinite(u) ? u : 0.0f, std::isfinite(t) ? t : 0.0f};
	}

	QStringList shaderNames;
	for (int s = 0; s < numShaders; ++s) {
		QString name;
		if (lumpShaders.length >= qint64(s + 1) * 32) {
			name = readFixedName(bytes, lumpShaders.start + qint64(s) * 32, 32);
		}
		if (name.isEmpty()) {
			name = QStringLiteral("shader_%1").arg(s);
		}
		shaderNames.append(name);
	}

	// Parse lump_render: per-shader triangle counts + vertex index triplets (or flat index table fallback).
	QVector<QVector<ModelTriangle>> shaderTris(numShaders);
	qint64 rCursor = lumpRender.start;
	const qint64 rEnd = lumpRender.start + lumpRender.length;
	int parsedTris = 0;
	for (int s = 0; s < numShaders && rCursor + 4 <= rEnd; ++s) {
		const qint32 triCount = qint32(readU32BE(bytes, rCursor));
		rCursor += 4;
		if (triCount < 0 || triCount > numTris || rCursor + qint64(triCount) * 12 > rEnd) {
			parsedTris = 0;
			break;
		}
		for (int t = 0; t < triCount; ++t) {
			const qint32 a = qint32(readU32BE(bytes, rCursor));
			const qint32 b = qint32(readU32BE(bytes, rCursor + 4));
			const qint32 c = qint32(readU32BE(bytes, rCursor + 8));
			rCursor += 12;
			if (a >= 0 && a < numVerts && b >= 0 && b < numVerts && c >= 0 && c < numVerts) {
				// DarkPlaces renders clockwise; flip to SlopStudio CCW.
				shaderTris[s].append({a, c, b});
				++parsedTris;
			}
		}
	}
	if (parsedTris == 0 && lumpRender.length >= qint64(numTris) * 12) {
		shaderTris[0].clear();
		for (int t = 0; t < numTris; ++t) {
			const qint64 off = lumpRender.start + qint64(t) * 12;
			const qint32 a = qint32(readU32BE(bytes, off));
			const qint32 b = qint32(readU32BE(bytes, off + 4));
			const qint32 c = qint32(readU32BE(bytes, off + 8));
			if (a >= 0 && a < numVerts && b >= 0 && b < numVerts && c >= 0 && c < numVerts) {
				shaderTris[0].append({a, c, b});
				++parsedTris;
			}
		}
	}
	if (parsedTris == 0) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The ZYM render lump contains no valid triangles.");
		return;
	}

	// Emit one surface per non-empty shader.
	for (int s = 0; s < numShaders; ++s) {
		if (shaderTris.at(s).isEmpty()) {
			continue;
		}
		ModelSurface surface;
		surface.index = int(mesh->surfaces.size());
		surface.name = shaderNames.at(s);
		surface.skinPaths << shaderNames.at(s);
		surface.vertexCount = numVerts;
		surface.texCoords = fullUvs;
		surface.triangles = shaderTris.at(s);
		surface.skinning = fullSkinning;
		mesh->surfaces.append(std::move(surface));
	}

	mesh->geometryAvailable = !mesh->surfaces.isEmpty();
	ModelSkeletonBakeOptions bakeOpts;
	bakeOpts.includeBindPose = mesh->skeleton.clips.isEmpty();
	QString bakeErr;
	if (!bakeModelSkeleton(mesh, bakeOpts, &bakeErr, control)) {
		mesh->error = bakeErr;
		return;
	}
	mesh->detailLines << QCoreApplication::translate("SlopStudioModelMesh", "DarkPlaces ZYM type 1: %1 bone(s), %2 pose(s), %3 scene(s), %4 shader(s).")
		.arg(numBones).arg(poses.size()).arg(numScenes).arg(numShaders);
}

// ---------------------------------------------------------------------------
// 5. Anachronox MDA ("MDA!" v3 wrapper + embedded or companion MD2)
// ---------------------------------------------------------------------------

void decodeAnachronoxMda(const QString& path, const QByteArray& bytes, ModelMesh* mesh, const ModelWorkControl& control, Companions& companions)
{
	ModelWorkProgress work(control, ModelWorkPhase::Validating, &mesh->error);
	if (!work.check()) {
		return;
	}
	if (bytes.size() < 24 || bytes.left(4) != QByteArrayLiteral("MDA!")) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The file is not an Anachronox MDA model (missing \"MDA!\" magic).");
		return;
	}
	const quint32 version = readU32(bytes, 4);
	mesh->version = int(version);
	const quint32 numProfiles = readU32(bytes, 8);
	const quint32 numSkins = readU32(bytes, 12);

	// Extract referenced base MD2 path and skin/texture names from printable ASCII fields
	// and check for an embedded IDP2 blob (standard or companion .md2).
	QString baseModelPath;
	QStringList referencedSkins;
	// Standard MDA! v3 stores a 64-byte base model name or NUL-terminated path after the 16/20-byte header.
	if (bytes.size() >= 84) {
		const QString candidate = readFixedName(bytes, 16, 64);
		if (candidate.endsWith(QStringLiteral(".md2"), Qt::CaseInsensitive)) {
			baseModelPath = candidate;
		}
	}

	// Scan for printable .md2 / image path tokens and any embedded IDP2 payload.
	const qsizetype embeddedIdp2 = bytes.indexOf(QByteArrayLiteral("IDP2"));
	QByteArray md2Bytes;
	QString resolvedMd2Path;
	if (embeddedIdp2 >= 0 && embeddedIdp2 + 68 <= bytes.size()) {
		md2Bytes = bytes.mid(embeddedIdp2);
		resolvedMd2Path = pathStem(path) + QStringLiteral(".md2");
	} else if (companions.canRead()) {
		QStringList candidates;
		if (!baseModelPath.isEmpty()) {
			QString norm = baseModelPath;
			norm.replace(QLatin1Char('\\'), QLatin1Char('/'));
			candidates << norm;
			const QString dir = pathDirectory(path);
			if (!dir.isEmpty() && !norm.contains(QLatin1Char('/'))) {
				candidates << joinPath(dir, norm);
			}
		}
		const QString stemMd2 = joinPath(pathDirectory(path), pathStem(path) + QStringLiteral(".md2"));
		if (!candidates.contains(stemMd2, Qt::CaseInsensitive)) {
			candidates << stemMd2;
		}
		for (const QString& cand : candidates) {
			QByteArray candidateBytes;
			if (companions.read(cand, &candidateBytes) && candidateBytes.startsWith(QByteArrayLiteral("IDP2"))) {
				md2Bytes = std::move(candidateBytes);
				resolvedMd2Path = cand;
				break;
			}
		}
	}

	// Collect any skin texture paths embedded as ASCII strings in the MDA header/profiles (before any embedded IDP2).
	const qsizetype scanLimit = embeddedIdp2 >= 0 ? embeddedIdp2 : std::min<qsizetype>(bytes.size(), 65536);
	QByteArray run;
	for (qsizetype i = 16; i < scanLimit; ++i) {
		const unsigned char ch = static_cast<unsigned char>(bytes.at(i));
		if (ch >= 32 && ch < 127) {
			run.append(char(ch));
		} else {
			if (run.size() >= 5) {
				const QString s = QString::fromLatin1(run).trimmed();
				if ((s.endsWith(QStringLiteral(".tga"), Qt::CaseInsensitive)
					 || s.endsWith(QStringLiteral(".png"), Qt::CaseInsensitive)
					 || s.endsWith(QStringLiteral(".bmp"), Qt::CaseInsensitive)
					 || s.endsWith(QStringLiteral(".pcx"), Qt::CaseInsensitive)
					 || s.endsWith(QStringLiteral(".atd"), Qt::CaseInsensitive))
					&& !referencedSkins.contains(s, Qt::CaseInsensitive)) {
					referencedSkins << s;
				} else if (baseModelPath.isEmpty() && s.endsWith(QStringLiteral(".md2"), Qt::CaseInsensitive)) {
					baseModelPath = s;
				}
			}
			run.clear();
		}
	}

	if (md2Bytes.isEmpty()) {
		mesh->error = QCoreApplication::translate(
			"SlopStudioModelMesh",
			"Anachronox MDA v%1 (%2 profile(s), %3 skin(s)) references companion base mesh \"%4\", which was not found alongside it.")
			.arg(version)
			.arg(numProfiles)
			.arg(numSkins)
			.arg(baseModelPath.isEmpty() ? (pathStem(path) + QStringLiteral(".md2")) : baseModelPath);
		return;
	}

	const ModelMesh baseMesh = decodeModelMesh(resolvedMd2Path, md2Bytes, nullptr, control);
	if (!baseMesh.error.isEmpty()) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Anachronox MDA base mesh decode failed: %1").arg(baseMesh.error);
		return;
	}

	mesh->surfaces = baseMesh.surfaces;
	mesh->frames = baseMesh.frames;
	mesh->animations = baseMesh.animations;
	mesh->tags = baseMesh.tags;
	mesh->skinPaths = baseMesh.skinPaths;
	for (const QString& skin : referencedSkins) {
		if (!mesh->skinPaths.contains(skin, Qt::CaseInsensitive)) {
			mesh->skinPaths << skin;
		}
		if (!mesh->surfaces.isEmpty() && !mesh->surfaces[0].skinPaths.contains(skin, Qt::CaseInsensitive)) {
			mesh->surfaces[0].skinPaths << skin;
		}
	}
	mesh->md2SkinSize = baseMesh.md2SkinSize;
	mesh->geometryAvailable = baseMesh.geometryAvailable;
	mesh->frameCount = baseMesh.frameCount;
	mesh->surfaceCount = baseMesh.surfaceCount;
	mesh->detailLines << QCoreApplication::translate(
		"SlopStudioModelMesh",
		"Anachronox MDA v%1: %2 profile(s), %3 skin(s), base mesh \"%4\" (%5).")
		.arg(version)
		.arg(numProfiles)
		.arg(numSkins)
		.arg(resolvedMd2Path)
		.arg(embeddedIdp2 >= 0 ? QCoreApplication::translate("SlopStudioModelMesh", "embedded")
							   : QCoreApplication::translate("SlopStudioModelMesh", "companion"));
}

// ---------------------------------------------------------------------------
// 6. Stereolithography (.stl, binary and ASCII)
// ---------------------------------------------------------------------------

void decodeStl(const QByteArray& bytes, ModelMesh* mesh, const ModelWorkControl& control)
{
	ModelWorkProgress work(control, ModelWorkPhase::Validating, &mesh->error);
	if (!work.check()) {
		return;
	}

	// Distinguish binary STL vs ASCII STL carefully (some binary STLs start with "solid ").
	bool isBinary = false;
	quint32 binaryTriCount = 0;
	if (bytes.size() >= 84) {
		binaryTriCount = readU32(bytes, 80);
		const qint64 expectedSize = 84 + qint64(binaryTriCount) * 50;
		const bool looksAscii = bytes.trimmed().startsWith("solid") && bytes.left(std::min<qsizetype>(bytes.size(), 1024)).contains("facet");
		if (expectedSize == bytes.size() && binaryTriCount > 0 && !looksAscii) {
			isBinary = true;
		} else if (!looksAscii && binaryTriCount > 0 && expectedSize <= bytes.size()) {
			isBinary = true;
		}
	}

	ModelSurface surface;
	surface.index = 0;
	surface.name = QStringLiteral("stl_mesh");
	ModelFrameGeometry frame0;
	mesh->version = 1;

	if (isBinary) {
		if (binaryTriCount > quint32(kMaxSurfaceTriangles) || binaryTriCount * 3u > quint32(kMaxSurfaceVertices)) {
			mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Binary STL triangle count (%1) exceeds limits.").arg(binaryTriCount);
			return;
		}
		const QString headerStr = readFixedName(bytes, 0, 80);
		frame0.positions.reserve(int(binaryTriCount * 3));
		frame0.normals.reserve(int(binaryTriCount * 3));
		surface.texCoords.reserve(int(binaryTriCount * 3));
		surface.triangles.reserve(int(binaryTriCount));

		for (quint32 i = 0; i < binaryTriCount; ++i) {
			if (!work.step()) {
				return;
			}
			const qint64 off = 84 + qint64(i) * 50;
			const ModelVec3 storedNorm{readF32(bytes, off), readF32(bytes, off + 4), readF32(bytes, off + 8)};
			const ModelVec3 v0{readF32(bytes, off + 12), readF32(bytes, off + 16), readF32(bytes, off + 20)};
			const ModelVec3 v1{readF32(bytes, off + 24), readF32(bytes, off + 28), readF32(bytes, off + 32)};
			const ModelVec3 v2{readF32(bytes, off + 36), readF32(bytes, off + 40), readF32(bytes, off + 44)};
			if (!isFinite(v0) || !isFinite(v1) || !isFinite(v2)) {
				continue;
			}
			const float nLen = std::sqrt(storedNorm.x * storedNorm.x + storedNorm.y * storedNorm.y + storedNorm.z * storedNorm.z);
			const ModelVec3 norm = (std::isfinite(nLen) && nLen > 1e-6f)
				? ModelVec3{storedNorm.x / nLen, storedNorm.y / nLen, storedNorm.z / nLen}
				: triangleFaceNormal(v0, v1, v2);
			const int base = int(frame0.positions.size());
			frame0.positions.append(v0);
			frame0.positions.append(v1);
			frame0.positions.append(v2);
			frame0.normals.append(norm);
			frame0.normals.append(norm);
			frame0.normals.append(norm);
			surface.texCoords.append({0.0f, 0.0f});
			surface.texCoords.append({1.0f, 0.0f});
			surface.texCoords.append({0.5f, 1.0f});
			surface.triangles.append({base, base + 1, base + 2});
		}
		mesh->detailLines << QCoreApplication::translate("SlopStudioModelMesh", "Binary STL: %1 triangle(s)%2.")
			.arg(surface.triangles.size())
			.arg(headerStr.isEmpty() ? QString() : QStringLiteral(" (\"%1\")").arg(headerStr.left(48)));
	} else {
		if (bytes.size() > kMaxTextBytes) {
			mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The ASCII STL file exceeds the text size limit.");
			return;
		}
		const QStringList lines = QString::fromLatin1(bytes).split(QLatin1Char('\n'));
		ModelVec3 facetNormal{0.0f, 0.0f, 1.0f};
		bool haveFacetNormal = false;
		QVector<ModelVec3> loopVerts;
		QString solidName;

		for (const QString& raw : lines) {
			if (!work.step()) {
				return;
			}
			const QString trimmed = raw.trimmed();
			if (trimmed.isEmpty()) {
				continue;
			}
			const QStringList toks = trimmed.split(QLatin1Char(' '), Qt::SkipEmptyParts);
			if (toks.isEmpty()) {
				continue;
			}
			const QString kw = toks.at(0).toLower();
			if (kw == QStringLiteral("solid") && solidName.isEmpty() && toks.size() >= 2) {
				solidName = toks.mid(1).join(QLatin1Char(' '));
			} else if (kw == QStringLiteral("facet") && toks.size() >= 5 && toks.at(1).compare(QStringLiteral("normal"), Qt::CaseInsensitive) == 0) {
				facetNormal = {toks.at(2).toFloat(), toks.at(3).toFloat(), toks.at(4).toFloat()};
				const float nLen = std::sqrt(facetNormal.x * facetNormal.x + facetNormal.y * facetNormal.y + facetNormal.z * facetNormal.z);
				haveFacetNormal = std::isfinite(nLen) && nLen > 1e-6f;
				if (haveFacetNormal) {
					facetNormal = {facetNormal.x / nLen, facetNormal.y / nLen, facetNormal.z / nLen};
				}
				loopVerts.clear();
			} else if (kw == QStringLiteral("vertex") && toks.size() >= 4) {
				const ModelVec3 v{toks.at(1).toFloat(), toks.at(2).toFloat(), toks.at(3).toFloat()};
				if (isFinite(v)) {
					loopVerts.append(v);
				}
			} else if (kw == QStringLiteral("endfacet") && loopVerts.size() >= 3) {
				for (int k = 1; k + 1 < loopVerts.size(); ++k) {
					if (surface.triangles.size() >= kMaxSurfaceTriangles || frame0.positions.size() + 3 > kMaxSurfaceVertices) {
						mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "ASCII STL exceeds the geometry cap.");
						return;
					}
					const ModelVec3& a = loopVerts.at(0);
					const ModelVec3& b = loopVerts.at(k);
					const ModelVec3& c = loopVerts.at(k + 1);
					const ModelVec3 n = haveFacetNormal ? facetNormal : triangleFaceNormal(a, b, c);
					const int base = int(frame0.positions.size());
					frame0.positions.append(a);
					frame0.positions.append(b);
					frame0.positions.append(c);
					frame0.normals.append(n);
					frame0.normals.append(n);
					frame0.normals.append(n);
					surface.texCoords.append({0.0f, 0.0f});
					surface.texCoords.append({1.0f, 0.0f});
					surface.texCoords.append({0.5f, 1.0f});
					surface.triangles.append({base, base + 1, base + 2});
				}
				loopVerts.clear();
			}
		}
		if (!solidName.isEmpty()) {
			surface.name = solidName;
		}
		mesh->detailLines << QCoreApplication::translate("SlopStudioModelMesh", "ASCII STL: %1 triangle(s).").arg(surface.triangles.size());
	}

	if (surface.triangles.isEmpty()) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The STL file contains no triangles.");
		return;
	}
	surface.vertexCount = int(frame0.positions.size());
	surface.frames = {std::move(frame0)};
	mesh->surfaces = {std::move(surface)};
	finalizeStaticSingleFrame(mesh, QStringLiteral("stl"));
}

// ---------------------------------------------------------------------------
// 7. Stanford PLY (.ply, ASCII + binary little/big endian)
// ---------------------------------------------------------------------------

void decodePly(const QByteArray& bytes, ModelMesh* mesh, const ModelWorkControl& control)
{
	ModelWorkProgress work(control, ModelWorkPhase::Validating, &mesh->error);
	if (!work.check()) {
		return;
	}
	if (!bytes.startsWith(QByteArrayLiteral("ply"))) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The file is not a Stanford PLY model (missing \"ply\" header).");
		return;
	}

	enum class PlyEncoding { Unknown, Ascii, BinaryLE, BinaryBE };
	PlyEncoding encoding = PlyEncoding::Unknown;

	struct PlyProp {
		QString name;
		bool isList = false;
		PlyScalarType countType = PlyScalarType::Unknown;
		PlyScalarType itemType = PlyScalarType::Unknown;
	};
	struct PlyElement {
		QString name;
		int count = 0;
		QVector<PlyProp> props;
	};
	QVector<PlyElement> elements;

	// Parse header up to "end_header".
	qint64 dataOffset = -1;
	qint64 pos = 0;
	const qint64 headerCap = std::min<qint64>(bytes.size(), 262144);
	while (pos < headerCap) {
		qint64 nl = bytes.indexOf('\n', qsizetype(pos));
		qint64 lineEnd = (nl < 0) ? bytes.size() : nl;
		QString line = QString::fromLatin1(bytes.mid(qsizetype(pos), qsizetype(lineEnd - pos))).trimmed();
		pos = (nl < 0) ? bytes.size() : (nl + 1);
		if (line.isEmpty() || line.startsWith(QStringLiteral("comment"), Qt::CaseInsensitive)
			|| line.startsWith(QStringLiteral("obj_info"), Qt::CaseInsensitive)) {
			continue;
		}
		if (line == QStringLiteral("end_header")) {
			dataOffset = pos;
			break;
		}
		const QStringList toks = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
		if (toks.isEmpty()) {
			continue;
		}
		if (toks.at(0) == QStringLiteral("format") && toks.size() >= 2) {
			if (toks.at(1) == QStringLiteral("ascii")) {
				encoding = PlyEncoding::Ascii;
			} else if (toks.at(1) == QStringLiteral("binary_little_endian")) {
				encoding = PlyEncoding::BinaryLE;
			} else if (toks.at(1) == QStringLiteral("binary_big_endian")) {
				encoding = PlyEncoding::BinaryBE;
			}
		} else if (toks.at(0) == QStringLiteral("element") && toks.size() >= 3) {
			PlyElement elem;
			elem.name = toks.at(1);
			elem.count = toks.at(2).toInt();
			if (elem.count < 0 || elem.count > kMaxSurfaceVertices) {
				mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "PLY element \"%1\" count (%2) is outside limits.")
					.arg(elem.name).arg(elem.count);
				return;
			}
			elements.append(std::move(elem));
		} else if (toks.at(0) == QStringLiteral("property") && !elements.isEmpty()) {
			PlyProp prop;
			if (toks.size() >= 5 && toks.at(1) == QStringLiteral("list")) {
				prop.isList = true;
				prop.countType = parsePlyType(toks.at(2));
				prop.itemType = parsePlyType(toks.at(3));
				prop.name = toks.at(4);
			} else if (toks.size() >= 3) {
				prop.isList = false;
				prop.itemType = parsePlyType(toks.at(1));
				prop.name = toks.at(2);
			} else {
				continue;
			}
			if (prop.itemType == PlyScalarType::Unknown || (prop.isList && prop.countType == PlyScalarType::Unknown)) {
				mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "PLY property \"%1\" uses an unsupported scalar type.").arg(prop.name);
				return;
			}
			elements.last().props.append(std::move(prop));
		}
	}

	if (dataOffset < 0 || encoding == PlyEncoding::Unknown) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The PLY header is incomplete or specifies an unsupported encoding.");
		return;
	}
	mesh->version = 1;

	QVector<ModelVec3> positions;
	QVector<ModelVec3> normals;
	QVector<ModelTexCoord> texCoords;
	QVector<ModelTriangle> triangles;
	bool hasNormals = false;

	if (encoding == PlyEncoding::Ascii) {
		const QStringList lines = QString::fromLatin1(bytes.mid(qsizetype(dataOffset))).split(QLatin1Char('\n'));
		int lineIdx = 0;
		auto nextNonEmpty = [&]() -> QStringList {
			while (lineIdx < lines.size()) {
				const QString t = lines.at(lineIdx++).trimmed();
				if (!t.isEmpty()) {
					return t.split(QLatin1Char(' '), Qt::SkipEmptyParts);
				}
			}
			return {};
		};

		for (const PlyElement& elem : elements) {
			if (elem.name == QStringLiteral("vertex")) {
				positions.reserve(elem.count);
				normals.reserve(elem.count);
				texCoords.reserve(elem.count);
				for (int i = 0; i < elem.count; ++i) {
					if (!work.step()) {
						return;
					}
					const QStringList toks = nextNonEmpty();
					if (toks.isEmpty()) {
						mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "ASCII PLY vertex data ended early.");
						return;
					}
					ModelVec3 p{0.0f, 0.0f, 0.0f};
					ModelVec3 n{0.0f, 0.0f, 0.0f};
					ModelTexCoord uv{0.0f, 0.0f};
					int tokCursor = 0;
					for (const PlyProp& prop : elem.props) {
						if (prop.isList) {
							const int cnt = tokCursor < toks.size() ? toks.at(tokCursor++).toInt() : 0;
							tokCursor += std::max(0, cnt);
							continue;
						}
						const float val = tokCursor < toks.size() ? toks.at(tokCursor++).toFloat() : 0.0f;
						const float safe = std::isfinite(val) ? val : 0.0f;
						if (prop.name == QStringLiteral("x")) { p.x = safe; }
						else if (prop.name == QStringLiteral("y")) { p.y = safe; }
						else if (prop.name == QStringLiteral("z")) { p.z = safe; }
						else if (prop.name == QStringLiteral("nx")) { n.x = safe; hasNormals = true; }
						else if (prop.name == QStringLiteral("ny")) { n.y = safe; hasNormals = true; }
						else if (prop.name == QStringLiteral("nz")) { n.z = safe; hasNormals = true; }
						else if (prop.name == QStringLiteral("s") || prop.name == QStringLiteral("u") || prop.name == QStringLiteral("texture_u")) { uv.u = safe; }
						else if (prop.name == QStringLiteral("t") || prop.name == QStringLiteral("v") || prop.name == QStringLiteral("texture_v")) { uv.v = safe; }
					}
					positions.append(p);
					normals.append(n);
					texCoords.append(uv);
				}
			} else if (elem.name == QStringLiteral("face")) {
				for (int i = 0; i < elem.count; ++i) {
					if (!work.step()) {
						return;
					}
					const QStringList toks = nextNonEmpty();
					if (toks.isEmpty()) {
						break;
					}
					int tokCursor = 0;
					for (const PlyProp& prop : elem.props) {
						if (prop.isList) {
							const int cnt = tokCursor < toks.size() ? toks.at(tokCursor++).toInt() : 0;
							QVector<int> poly;
							for (int k = 0; k < cnt && tokCursor < toks.size(); ++k) {
								poly.append(toks.at(tokCursor++).toInt());
							}
							if (prop.name == QStringLiteral("vertex_indices") || prop.name == QStringLiteral("vertex_index")) {
								for (int k = 1; k + 1 < poly.size(); ++k) {
									const int a = poly.at(0), b = poly.at(k), c = poly.at(k + 1);
									if (a >= 0 && a < positions.size() && b >= 0 && b < positions.size() && c >= 0 && c < positions.size()
										&& triangles.size() < kMaxSurfaceTriangles) {
										triangles.append({a, b, c});
									}
								}
							}
						} else {
							++tokCursor;
						}
					}
				}
			} else {
				for (int i = 0; i < elem.count; ++i) {
					nextNonEmpty();
				}
			}
		}
	} else {
		const bool bigEndian = (encoding == PlyEncoding::BinaryBE);
		qint64 cursor = dataOffset;
		for (const PlyElement& elem : elements) {
			if (elem.name == QStringLiteral("vertex")) {
				positions.reserve(elem.count);
				normals.reserve(elem.count);
				texCoords.reserve(elem.count);
				for (int i = 0; i < elem.count; ++i) {
					if (!work.step()) {
						return;
					}
					ModelVec3 p{0.0f, 0.0f, 0.0f};
					ModelVec3 n{0.0f, 0.0f, 0.0f};
					ModelTexCoord uv{0.0f, 0.0f};
					for (const PlyProp& prop : elem.props) {
						if (prop.isList) {
							double cntD = 0.0;
							if (!readPlyBinaryScalar(bytes, cursor, prop.countType, bigEndian, &cntD)) {
								mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Binary PLY vertex data is truncated.");
								return;
							}
							const int cnt = std::max(0, int(cntD));
							for (int k = 0; k < cnt; ++k) {
								if (!readPlyBinaryScalar(bytes, cursor, prop.itemType, bigEndian, nullptr)) {
									mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Binary PLY vertex list is truncated.");
									return;
								}
							}
							continue;
						}
						double valD = 0.0;
						if (!readPlyBinaryScalar(bytes, cursor, prop.itemType, bigEndian, &valD)) {
							mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Binary PLY vertex data is truncated.");
							return;
						}
						const float safe = std::isfinite(valD) ? float(valD) : 0.0f;
						if (prop.name == QStringLiteral("x")) { p.x = safe; }
						else if (prop.name == QStringLiteral("y")) { p.y = safe; }
						else if (prop.name == QStringLiteral("z")) { p.z = safe; }
						else if (prop.name == QStringLiteral("nx")) { n.x = safe; hasNormals = true; }
						else if (prop.name == QStringLiteral("ny")) { n.y = safe; hasNormals = true; }
						else if (prop.name == QStringLiteral("nz")) { n.z = safe; hasNormals = true; }
						else if (prop.name == QStringLiteral("s") || prop.name == QStringLiteral("u") || prop.name == QStringLiteral("texture_u")) { uv.u = safe; }
						else if (prop.name == QStringLiteral("t") || prop.name == QStringLiteral("v") || prop.name == QStringLiteral("texture_v")) { uv.v = safe; }
					}
					positions.append(p);
					normals.append(n);
					texCoords.append(uv);
				}
			} else if (elem.name == QStringLiteral("face")) {
				for (int i = 0; i < elem.count; ++i) {
					if (!work.step()) {
						return;
					}
					for (const PlyProp& prop : elem.props) {
						if (prop.isList) {
							double cntD = 0.0;
							if (!readPlyBinaryScalar(bytes, cursor, prop.countType, bigEndian, &cntD)) {
								mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Binary PLY face data is truncated.");
								return;
							}
							const int cnt = std::clamp(int(cntD), 0, 4096);
							QVector<int> poly;
							poly.reserve(cnt);
							for (int k = 0; k < cnt; ++k) {
								double idxD = 0.0;
								if (!readPlyBinaryScalar(bytes, cursor, prop.itemType, bigEndian, &idxD)) {
									mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Binary PLY face index is truncated.");
									return;
								}
								poly.append(int(idxD));
							}
							if (prop.name == QStringLiteral("vertex_indices") || prop.name == QStringLiteral("vertex_index")) {
								for (int k = 1; k + 1 < poly.size(); ++k) {
									const int a = poly.at(0), b = poly.at(k), c = poly.at(k + 1);
									if (a >= 0 && a < positions.size() && b >= 0 && b < positions.size() && c >= 0 && c < positions.size()
										&& triangles.size() < kMaxSurfaceTriangles) {
										triangles.append({a, b, c});
									}
								}
							}
						} else {
							if (!readPlyBinaryScalar(bytes, cursor, prop.itemType, bigEndian, nullptr)) {
								mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "Binary PLY face property is truncated.");
								return;
							}
						}
					}
				}
			} else {
				for (int i = 0; i < elem.count; ++i) {
					for (const PlyProp& prop : elem.props) {
						if (prop.isList) {
							double cntD = 0.0;
							if (!readPlyBinaryScalar(bytes, cursor, prop.countType, bigEndian, &cntD)) {
								break;
							}
							for (int k = 0; k < std::max(0, int(cntD)); ++k) {
								if (!readPlyBinaryScalar(bytes, cursor, prop.itemType, bigEndian, nullptr)) {
									break;
								}
							}
						} else {
							readPlyBinaryScalar(bytes, cursor, prop.itemType, bigEndian, nullptr);
						}
					}
				}
			}
		}
	}

	if (positions.isEmpty() || triangles.isEmpty()) {
		mesh->error = QCoreApplication::translate("SlopStudioModelMesh", "The PLY file contains no valid triangulated faces.");
		return;
	}

	ModelSurface surface;
	surface.index = 0;
	surface.name = QStringLiteral("ply_mesh");
	surface.vertexCount = int(positions.size());
	surface.triangles = std::move(triangles);
	surface.texCoords = std::move(texCoords);

	ModelFrameGeometry frame0;
	frame0.positions = std::move(positions);
	if (hasNormals && normals.size() == frame0.positions.size()) {
		for (ModelVec3& n : normals) {
			n = normalizedOrUp(n);
		}
		frame0.normals = std::move(normals);
	} else {
		frame0.normals = modelFaceNormals(surface, frame0.positions);
	}
	surface.frames = {std::move(frame0)};
	mesh->surfaces = {std::move(surface)};
	finalizeStaticSingleFrame(mesh, QStringLiteral("ply"));

	const QString encName = encoding == PlyEncoding::Ascii ? QStringLiteral("ASCII")
		: (encoding == PlyEncoding::BinaryLE ? QStringLiteral("binary little-endian") : QStringLiteral("binary big-endian"));
	mesh->detailLines << QCoreApplication::translate("SlopStudioModelMesh", "Stanford PLY (%1): %2 vertices, %3 triangles.")
		.arg(encName).arg(mesh->surfaces.first().vertexCount).arg(mesh->surfaces.first().triangles.size());
}

} // namespace slopstudio::model_formats
