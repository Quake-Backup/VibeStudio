#include "core/level_patch.h"
#include "core/quake_map_preflight.h"

#include "core/level_patch_tools.h"

#include <QCoreApplication>
#include <QPointF>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <utility>

namespace slopstudio {
namespace {
bool fail(QString* error, const char* message)
{
	if (error) {
		*error = QCoreApplication::translate("SlopStudioLevelPatch", message);
	}
	return false;
}
bool finitePoint(const LevelMapVec3& p)
{
	return p.valid && std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) && std::abs(p.x) <= 1048576 &&
	       std::abs(p.y) <= 1048576 && std::abs(p.z) <= 1048576;
}
bool dimension(int n)
{
	return n >= 3 && n <= kLevelPatchMaxDimension && n % 2 == 1;
}
QString number(double n)
{
	return QString::number(n == 0.0 ? 0.0 : n, 'g', 17);
}

QStringList commentsIn(const QString& text)
{
	QStringList result;
	for (qsizetype i = 0; i < text.size();) {
		if (text.at(i) == QLatin1Char('"')) {
			++i;
			while (i < text.size()) {
				if (text.at(i) == QLatin1Char('\\')) {
					i += 2;
				} else if (text.at(i++) == QLatin1Char('"')) {
					break;
				}
			}
		} else if (text.mid(i, 2) == QStringLiteral("//")) {
			const qsizetype end = text.indexOf(QLatin1Char('\n'), i);
			result << text.mid(i, end < 0 ? -1 : end - i);
			i = end < 0 ? text.size() : end + 1;
		} else if (text.mid(i, 2) == QStringLiteral("/*")) {
			const qsizetype end = text.indexOf(QStringLiteral("*/"), i + 2);
			if (end < 0) {
				break;
			}
			result << text.mid(i, end + 2 - i);
			i = end + 2;
		} else {
			++i;
		}
	}
	return result;
}
} // namespace

QString levelPatchMaterialToken(const QString& material, bool patchDef3)
{
	QString name = material.trimmed();
	if (!patchDef3 && name.startsWith(QStringLiteral("textures/"), Qt::CaseInsensitive)) {
		name.remove(0, 9);
	}
	return name;
}

bool validateLevelPatch(const LevelMapPatch& patch, QString* error)
{
	if (error) {
		error->clear();
	}
	if (!patch.controlGridNormalized || !dimension(patch.width) || !dimension(patch.height)) {
		return fail(error, QT_TRANSLATE_NOOP("SlopStudioLevelPatch",
		                                     "A patch needs an odd, rectangular control grid of 3 to 31 points on each axis."));
	}
	const int count = patch.width * patch.height;
	if (patch.controlPoints.size() != count || patch.controlU.size() != count || patch.controlV.size() != count) {
		return fail(error,
		            QT_TRANSLATE_NOOP("SlopStudioLevelPatch", "Every patch control point needs a position and two texture coordinates."));
	}
	for (int i = 0; i < count; ++i) {
		if (!finitePoint(patch.controlPoints.at(i)) || !std::isfinite(patch.controlU.at(i)) || !std::isfinite(patch.controlV.at(i)) ||
		    std::abs(patch.controlU.at(i)) > 1048576 || std::abs(patch.controlV.at(i)) > 1048576) {
			return fail(error, QT_TRANSLATE_NOOP("SlopStudioLevelPatch",
			                                     "Patch positions and texture coordinates must be finite and within ±1048576."));
		}
	}
	if (patch.textureName.isEmpty() || patch.textureName.size() > 1024 || patch.textureName.contains(QStringLiteral("//")) ||
	    patch.textureName.contains(QStringLiteral("/*"))) {
		return fail(error, QT_TRANSLATE_NOOP("SlopStudioLevelPatch", "A patch needs a valid shader or texture name."));
	}
	for (QChar ch : patch.textureName) {
		if (ch.isSpace() || !ch.isPrint() || ch == QLatin1Char('"') || ch == QLatin1Char('\\')) {
			return fail(error, QT_TRANSLATE_NOOP("SlopStudioLevelPatch",
			                                     "A patch texture name cannot contain whitespace, quotes or backslashes."));
		}
	}
	if (!quakeMapWordIsTextureName(patch.textureName)) {
		return fail(error, QT_TRANSLATE_NOOP("SlopStudioLevelPatch", "A patch texture name cannot be only brackets or numbers in brackets."));
	}
	if (patch.fixedSubdivisions &&
	    (patch.subdivisionsX < 1 || patch.subdivisionsX > 64 || patch.subdivisionsY < 1 || patch.subdivisionsY > 64)) {
		return fail(error, QT_TRANSLATE_NOOP("SlopStudioLevelPatch", "Fixed patch subdivision counts must be between 1 and 64."));
	}
	if (patch.headerTail.size() > 16) {
		return fail(error, QT_TRANSLATE_NOOP("SlopStudioLevelPatch", "The patch header has too many extension fields."));
	}
	for (double field : patch.headerTail) {
		if (!std::isfinite(field)) {
			return fail(error, QT_TRANSLATE_NOOP("SlopStudioLevelPatch", "Patch header fields must be finite."));
		}
	}
	return true;
}

void refreshLevelPatchBounds(LevelMapPatch* patch)
{
	if (!patch) {
		return;
	}
	patch->mins = {};
	patch->maxs = {};
	for (const auto& p : patch->controlPoints) {
		if (!patch->mins.valid) {
			patch->mins = patch->maxs = p;
		} else {
			patch->mins.x = std::min(patch->mins.x, p.x);
			patch->maxs.x = std::max(patch->maxs.x, p.x);
			patch->mins.y = std::min(patch->mins.y, p.y);
			patch->maxs.y = std::max(patch->maxs.y, p.y);
			patch->mins.z = std::min(patch->mins.z, p.z);
			patch->maxs.z = std::max(patch->maxs.z, p.z);
		}
	}
}

QStringList levelPatchShapeIds()
{
	return {QStringLiteral("plane"), QStringLiteral("cylinder"), QStringLiteral("square-cylinder"), QStringLiteral("cone"),
		QStringLiteral("classic-cone"), QStringLiteral("sphere"), QStringLiteral("bevel"), QStringLiteral("endcap")};
}

QStringList levelPatchCreateMappingIds()
{
	return {QStringLiteral("stretch"), QStringLiteral("natural"), QStringLiteral("cap"), QStringLiteral("radiant")};
}

QString levelPatchCreateMappingId(LevelPatchCreateMapping mapping)
{
	return levelPatchCreateMappingIds().value(static_cast<int>(mapping));
}

bool parseLevelPatchCreateMapping(const QString& id, LevelPatchCreateMapping* mapping)
{
	const qsizetype index = levelPatchCreateMappingIds().indexOf(id.trimmed().toLower());
	if (index < 0 || !mapping) {
		return false;
	}
	*mapping = static_cast<LevelPatchCreateMapping>(index);
	return true;
}

QStringList levelPatchRingStartIds()
{
	return {QStringLiteral("auto"), QStringLiteral("exact")};
}

QString levelPatchRingStartId(LevelPatchRingStart start)
{
	return levelPatchRingStartIds().value(static_cast<int>(start));
}

bool parseLevelPatchRingStart(const QString& id, LevelPatchRingStart* start)
{
	const qsizetype index = levelPatchRingStartIds().indexOf(id.trimmed().toLower());
	if (index < 0 || !start) {
		return false;
	}
	*start = static_cast<LevelPatchRingStart>(index);
	return true;
}

namespace {
// Cosine and sine of `step` parts of a turn of `steps`, exact on quarter
// turns, so a four-span ring lands on whole corners.
std::pair<double, double> turn(int step, int steps)
{
	const int quarter = ((4 * step) % (4 * steps) + 4 * steps) % (4 * steps);
	if (quarter % steps == 0) {
		switch (quarter / steps) {
		case 0: return {1.0, 0.0};
		case 1: return {0.0, 1.0};
		case 2: return {-1.0, 0.0};
		default: return {0.0, -1.0};
		}
	}
	const double angle = 2.0 * 3.14159265358979323846 * step / steps;
	return {std::cos(angle), std::sin(angle)};
}

// A circle of `segments` quadratic arcs as control points: the ends on the
// circle and each middle where the tangents at its ends meet, which is how
// NetRadiant Custom builds its exact cylinders (radiant/patch.cpp,
// Patch::ConstructPrefab, ExactCylinder; GPL-2.0-or-later, revision
// 8216133984031afaa9a857b56ea66dd9c3d54b26). Original implementation.
QVector<QPointF> circleControls(int segments, int start, int steps)
{
	QVector<QPointF> ring;
	for (int span = 0; span <= segments; ++span) {
		const auto [c0, s0] = turn(start + span * 2, steps);
		ring << QPointF(c0, s0);
		if (span == segments) {
			break;
		}
		const auto [c1, s1] = turn(start + span * 2 + 2, steps);
		const auto [chord, ignored] = turn(2, steps);
		ring << QPointF((c0 + c1) / (1.0 + chord), (s0 + s1) / (1.0 + chord));
	}
	return ring;
}
} // namespace

bool createLevelPatch(const LevelPatchCreateRequest& request, LevelMapPatch* patch, QString* error)
{
	if (!patch) {
		return fail(error, QT_TRANSLATE_NOOP("SlopStudioLevelPatch", "Missing patch destination."));
	}
	if (!finitePoint(request.center) || !finitePoint(request.size) || request.size.x < 1 || request.size.y < 1 || request.size.z < 1) {
		return fail(error, QT_TRANSLATE_NOOP("SlopStudioLevelPatch",
		                                     "Patch sizes must be positive and the center must contain finite coordinates."));
	}
	const QString& shape = request.shape;
	if (!levelPatchShapeIds().contains(shape)) {
		return fail(error, QT_TRANSLATE_NOOP("SlopStudioLevelPatch",
			"Patch shape must be plane, cylinder, square-cylinder, cone, classic-cone, sphere, bevel or endcap."));
	}
	if (!std::isfinite(request.textureScale) || request.textureScale <= 0 || request.textureScale > 1024) {
		return fail(error, QT_TRANSLATE_NOOP("SlopStudioLevelPatch", "The patch texture scale must be a positive number of map units per texel, up to 1024."));
	}
	if (request.plane != QStringLiteral("xy") && request.plane != QStringLiteral("xz") && request.plane != QStringLiteral("yz")) {
		return fail(error, QT_TRANSLATE_NOOP("SlopStudioLevelPatch", "Patch plane must be xy, xz or yz."));
	}
	if (request.axis < 0 || request.axis > 2) {
		return fail(error, QT_TRANSLATE_NOOP("SlopStudioLevelPatch", "The patch axis must be x, y or z."));
	}
	const bool classicCone = shape == QStringLiteral("classic-cone");
	const bool round = shape == QStringLiteral("cylinder") || shape == QStringLiteral("cone") || classicCone || shape == QStringLiteral("sphere");
	if (round && (request.segments < 3 || request.segments > (kLevelPatchMaxDimension - 1) / 2)) {
		return fail(error, QT_TRANSLATE_NOOP("SlopStudioLevelPatch", "A round patch needs 3 to 15 segments around it."));
	}
	if (shape == QStringLiteral("sphere") && (request.bands < 2 || request.bands > (kLevelPatchMaxDimension - 1) / 2)) {
		return fail(error, QT_TRANSLATE_NOOP("SlopStudioLevelPatch", "A sphere needs 2 to 15 bands from pole to pole."));
	}
	LevelMapPatch built;
	if (shape == QStringLiteral("plane")) {
		built.width = request.columns;
	} else if (round) {
		built.width = request.segments * 2 + 1;
	} else if (shape == QStringLiteral("square-cylinder")) {
		built.width = 9;
	} else {
		built.width = shape == QStringLiteral("bevel") ? 3 : 5;
	}
	built.height = shape == QStringLiteral("sphere") ? request.bands * 2 + 1 : request.rows;
	built.textureName = levelPatchMaterialToken(request.texture, request.keepTexturePrefix);
	built.controlGridNormalized = true;
	built.definitionDirty = true;
	if (!dimension(built.width) || !dimension(built.height)) {
		return fail(error, QT_TRANSLATE_NOOP("SlopStudioLevelPatch", "Patch grid dimensions must be odd numbers from 3 to 31."));
	}
	// The profile across the axis, in units of the half size, one point per
	// column. Bevel, end cap and square cylinder follow Radiant's prefabs.
	QVector<QPointF> ring;
	if (round) {
		// NetRadiant Custom's fixed Cylinder (9 by 3), Sphere (9 by 5) and Cone
		// prefabs begin their rows half a turn round (Patch::ConstructPrefab's
		// pCylIndex, the first control on the negative side of the first axis
		// across); its Exact Cylinder, Sphere and Cone, the only way to other
		// densities and to a straight cone, begin at angle 0. A four-segment
		// cylinder of more than three rows is one only Exact Cylinder makes.
		const bool prefab = request.ringStart == LevelPatchRingStart::Auto
			&& (classicCone || (shape == QStringLiteral("cylinder") && request.segments == 4 && request.rows == 3)
				|| (shape == QStringLiteral("sphere") && request.segments == 4 && request.bands == 2));
		ring = circleControls(request.segments, prefab ? request.segments : 0, request.segments * 2);
	} else if (shape == QStringLiteral("square-cylinder")) {
		ring = {{-1, -1}, {0, -1}, {1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}};
	} else if (shape == QStringLiteral("bevel")) {
		ring = {{-1, -1}, {1, -1}, {1, 1}};
	} else if (shape == QStringLiteral("endcap")) {
		ring = {{1, -1}, {1, 1}, {0, 1}, {-1, 1}, {-1, -1}};
	}
	// A sphere's meridian, one point per row: half a turn of a circle from
	// straight down (the bottom pole) to straight up, so each row's radius is
	// the point's cosine and its height the sine.
	const QVector<QPointF> meridian =
		shape == QStringLiteral("sphere") ? circleControls(request.bands, -request.bands, request.bands * 4) : QVector<QPointF>{};
	// Local axes across (a, b) and along (c) the axis, permuted cyclically
	// as Radiant's prefabs are, so every axis keeps the patch's facing.
	const int across = request.axis == 2 ? 0 : (request.axis == 1 ? 2 : 1);
	const int up = request.axis == 2 ? 1 : (request.axis == 1 ? 0 : 2);
	const int along = request.axis;
	const auto component = [](LevelMapVec3& p, int index) -> double& { return index == 0 ? p.x : (index == 1 ? p.y : p.z); };
	const auto sizeOf = [&request](int index) { return index == 0 ? request.size.x : (index == 1 ? request.size.y : request.size.z); };
	for (int row = 0; row < built.height; ++row) {
		const double v = static_cast<double>(row) / (built.height - 1);
		for (int col = 0; col < built.width; ++col) {
			const double u = static_cast<double>(col) / (built.width - 1);
			LevelMapVec3 p = request.center;
			if (shape == QStringLiteral("plane")) {
				if (request.plane == QStringLiteral("xy")) {
					p.x += (u - 0.5) * request.size.x;
					p.y += (v - 0.5) * request.size.y;
				} else if (request.plane == QStringLiteral("xz")) {
					p.x += (u - 0.5) * request.size.x;
					p.z += (v - 0.5) * request.size.z;
				} else {
					p.y += (u - 0.5) * request.size.y;
					p.z += (v - 0.5) * request.size.z;
				}
			} else if (shape == QStringLiteral("sphere")) {
				const QPointF& at = meridian.at(row);
				component(p, across) += ring.at(col).x() * sizeOf(across) * 0.5 * at.x();
				component(p, up) += ring.at(col).y() * sizeOf(up) * 0.5 * at.x();
				component(p, along) += at.y() * sizeOf(along) * 0.5;
			} else {
				double taper = shape == QStringLiteral("cone") ? 1.0 - v : 1.0;
				if (classicCone) {
					// Radiant's Cone: full-width rings closing on the last row,
					// the quadratic whose width along the axis is 1 - v * v. Its
					// on-curve rows lie on that curve, and each middle control
					// where the tangents at its span's ends meet, 1 - a * b, so
					// three rows give NetRadiant Custom's full, full, tip.
					const double step = 1.0 / (built.height - 1);
					taper = row % 2 == 0 ? 1.0 - v * v : 1.0 - (v - step) * (v + step);
				}
				component(p, across) += ring.at(col).x() * sizeOf(across) * 0.5 * taper;
				component(p, up) += ring.at(col).y() * sizeOf(up) * 0.5 * taper;
				component(p, along) += (v - 0.5) * sizeOf(along);
			}
			built.controlPoints << p;
			built.controlU << u;
			built.controlV << v;
		}
	}
	refreshLevelPatchBounds(&built);
	if (!validateLevelPatch(built, error)) {
		return false;
	}
	// The texture, as NetRadiant Custom maps a new prefab: a plane takes Cap
	// Texture and the rest Natural, by the image's size at the default scale.
	// Workflow reference: NRC radiant/patch.cpp Patch::ConstructPrefab at
	// 449778b3 (GPL-2.0-or-later). Original implementation; see
	// docs/CREDITS.md.
	LevelPatchCreateMapping mapping = request.mapping;
	if (mapping == LevelPatchCreateMapping::Radiant) {
		mapping = shape == QStringLiteral("plane") ? LevelPatchCreateMapping::Cap : LevelPatchCreateMapping::Natural;
	}
	if (mapping != LevelPatchCreateMapping::Stretch) {
		const QSize image = request.imageSize.width() > 0 && request.imageSize.height() > 0 ? request.imageSize : QSize(64, 64);
		const double unitsU = image.width() * request.textureScale, unitsV = image.height() * request.textureScale;
		const bool mapped = mapping == LevelPatchCreateMapping::Natural ? naturalLevelPatchTexture(&built, unitsU, unitsV, error)
																		 : planarLevelPatchTexture(&built, unitsU, unitsV, error);
		if (!mapped) {
			return false;
		}
	}
	// NetRadiant Custom's Square box (DoNewPatchDlg's redisperse, applied by
	// Scene_PatchConstructPrefab after Patch::ConstructPrefab has mapped the
	// patch): Re-disperse Columns, then Rows, moving only the controls.
	// Workflow reference: NRC radiant/patchmanip.cpp at 449778b3
	// (GPL-2.0-or-later). Original implementation; see docs/CREDITS.md.
	if (request.square) {
		for (const LevelPatchMatrixOperation operation : {LevelPatchMatrixOperation::RedisperseColumns, LevelPatchMatrixOperation::RedisperseRows}) {
			if (!applyLevelPatchMatrixOperation(&built, operation, error)) {
				return false;
			}
		}
	}
	*patch = built;
	return true;
}

QStringList levelPatchDefinition(const LevelMapPatch& patch)
{
	QStringList lines{QStringLiteral("{")};
	lines.append(commentsIn(patch.sourceLines.join(QLatin1Char('\n'))));
	lines << (patch.fixedSubdivisions ? QStringLiteral("patchDef3") : QStringLiteral("patchDef2")) << QStringLiteral("{")
	      << patch.textureName;
	QStringList header{QString::number(patch.width), QString::number(patch.height)};
	if (patch.fixedSubdivisions) {
		header << QString::number(patch.subdivisionsX) << QString::number(patch.subdivisionsY);
	}
	for (double field : patch.headerTail) {
		header << number(field);
	}
	lines << QStringLiteral("( %1 )").arg(header.join(QLatin1Char(' '))) << QStringLiteral("(");
	for (int col = 0; col < patch.width; ++col) {
		QStringList points;
		for (int row = 0; row < patch.height; ++row) {
			const int i = row * patch.width + col;
			const auto p = patch.controlPoints.value(i);
			points << QStringLiteral("( %1 %2 %3 %4 %5 )")
			              .arg(number(p.x), number(p.y), number(p.z), number(patch.controlU.value(i)), number(patch.controlV.value(i)));
		}
		lines << QStringLiteral("( %1 )").arg(points.join(QLatin1Char(' ')));
	}
	lines << QStringLiteral(")") << QStringLiteral("}") << QStringLiteral("}");
	return lines;
}

bool moveLevelPatchPoints(LevelMapPatch* patch, const QVector<int>& points, const LevelMapVec3& delta, double grid, QString* error)
{
	if (!patch || !validateLevelPatch(*patch, error)) {
		return false;
	}
	if (points.isEmpty() || !finitePoint(delta) || !std::isfinite(grid) || grid < 0) {
		return fail(error, QT_TRANSLATE_NOOP("SlopStudioLevelPatch",
		                                     "Select control points and enter a finite movement and non-negative grid size."));
	}
	LevelMapPatch result = *patch;
	QSet<int> moved;
	for (int i : points) {
		if (i < 0 || i >= result.controlPoints.size()) {
			return fail(error, QT_TRANSLATE_NOOP("SlopStudioLevelPatch", "A selected patch control point does not exist."));
		}
		if (moved.contains(i)) {
			continue;
		}
		moved.insert(i);
		auto& p = result.controlPoints[i];
		p = snapLevelMapPosition({p.x + delta.x, p.y + delta.y, p.z + delta.z, true}, grid);
	}
	if (!validateLevelPatch(result, error)) {
		return false;
	}
	refreshLevelPatchBounds(&result);
	result.definitionDirty = result.geometryDirty = true;
	*patch = result;
	return true;
}

bool subdivideLevelPatch(LevelMapPatch* patch, bool columns, QString* error)
{
	if (!patch || !validateLevelPatch(*patch, error)) {
		return false;
	}
	const int length = columns ? patch->width : patch->height;
	if (length * 2 - 1 > kLevelPatchMaxDimension) {
		return fail(error, QT_TRANSLATE_NOOP("SlopStudioLevelPatch", "Subdividing this axis would exceed 31 control points."));
	}
	LevelMapPatch result = *patch;
	result.width = columns ? length * 2 - 1 : patch->width;
	result.height = columns ? patch->height : length * 2 - 1;
	result.controlPoints.resize(result.width * result.height);
	result.controlU.resize(result.controlPoints.size());
	result.controlV.resize(result.controlPoints.size());
	const int cross = columns ? patch->height : patch->width;
	for (int line = 0; line < cross; ++line) {
		for (int segment = 0; segment < (length - 1) / 2; ++segment) {
			const auto source = [&](int n) {
				return columns ? line * patch->width + segment * 2 + n : (segment * 2 + n) * patch->width + line;
			};
			const double weights[5][3]{{1, 0, 0}, {0.5, 0.5, 0}, {0.25, 0.5, 0.25}, {0, 0.5, 0.5}, {0, 0, 1}};
			for (int n = 0; n < 5; ++n) {
				const int out = columns ? line * result.width + segment * 4 + n : (segment * 4 + n) * result.width + line;
				LevelMapVec3 p{0, 0, 0, true};
				double u = 0, v = 0;
				for (int k = 0; k < 3; ++k) {
					const int in = source(k);
					const double w = weights[n][k];
					const auto q = patch->controlPoints.at(in);
					p.x += q.x * w;
					p.y += q.y * w;
					p.z += q.z * w;
					u += patch->controlU.at(in) * w;
					v += patch->controlV.at(in) * w;
				}
				result.controlPoints[out] = p;
				result.controlU[out] = u;
				result.controlV[out] = v;
			}
		}
	}
	result.definitionDirty = result.geometryDirty = true;
	refreshLevelPatchBounds(&result);
	*patch = result;
	return true;
}

bool invertLevelPatch(LevelMapPatch* patch, QString* error)
{
	if (!patch || !validateLevelPatch(*patch, error)) {
		return false;
	}
	for (int row = 0; row < patch->height; ++row) {
		for (int col = 0; col < patch->width / 2; ++col) {
			const int a = row * patch->width + col, b = row * patch->width + patch->width - 1 - col;
			std::swap(patch->controlPoints[a], patch->controlPoints[b]);
			std::swap(patch->controlU[a], patch->controlU[b]);
			std::swap(patch->controlV[a], patch->controlV[b]);
		}
	}
	patch->definitionDirty = patch->geometryDirty = true;
	return true;
}
} // namespace slopstudio
