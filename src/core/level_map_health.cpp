#include "core/level_map_health.h"

#include "core/level_brush.h"
#include "core/level_face_flags.h"
#include "core/level_grid_round.h"
#include "core/level_history_p.h"
#include "core/level_map_inspector.h"
#include "core/level_material_paint.h"
#include "core/level_scene.h"
#include "core/level_surface.h"
#include "core/level_udmf.h"
#include "core/map_geometry.h"

#include <QCoreApplication>
#include <QHash>
#include <QJsonArray>
#include <QMap>
#include <QSet>

#include <algorithm>
#include <array>
#include <cmath>
#include <tuple>

namespace slopstudio {

namespace {

struct Text {
	Q_DECLARE_TR_FUNCTIONS(SlopStudioLevelHealth)
};

bool isQuakeFamily(const LevelMapDocument& document)
{
	return document.format == LevelMapFormat::QuakeMap || document.format == LevelMapFormat::Quake3Map;
}

const LevelMapEntity* worldspawnEntity(const LevelMapDocument& document)
{
	for (const LevelMapEntity& entity : document.entities) {
		if (entity.className.compare(QStringLiteral("worldspawn"), Qt::CaseInsensitive) == 0) {
			return &entity;
		}
	}
	return nullptr;
}

bool hasPropertyValue(const LevelMapEntity& entity, const char* key)
{
	for (const LevelMapProperty& property : entity.properties) {
		if (property.key.compare(QLatin1String(key), Qt::CaseInsensitive) == 0 && !property.value.trimmed().isEmpty()) {
			return true;
		}
	}
	return false;
}

bool isFiniteVec(const LevelMapVec3& value)
{
	return value.valid && std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

double vecLength(const LevelMapVec3& value)
{
	return std::sqrt(value.x * value.x + value.y * value.y + value.z * value.z);
}

LevelMapVec3 crossVec(const LevelMapVec3& a, const LevelMapVec3& b)
{
	return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x, true};
}

double dotVec(const LevelMapVec3& a, const LevelMapVec3& b)
{
	return a.x * b.x + a.y * b.y + a.z * b.z;
}

double brushVolume(const MapBrushGeometry& geometry)
{
	if (!geometry.solved || geometry.faces.isEmpty()) {
		return 0.0;
	}
	const LevelMapVec3 origin {(geometry.mins.x + geometry.maxs.x) * 0.5, (geometry.mins.y + geometry.maxs.y) * 0.5,
		(geometry.mins.z + geometry.maxs.z) * 0.5, true};
	struct UniquePlane {
		double nx = 0.0;
		double ny = 0.0;
		double nz = 0.0;
		double d = 0.0;
	};
	QVector<UniquePlane> seenPlanes;
	seenPlanes.reserve(geometry.faces.size());
	double volume6 = 0.0;
	for (const MapFacePolygon& face : geometry.faces) {
		if (face.points.size() < 3) {
			continue;
		}
		if (face.plane.valid) {
			bool duplicate = false;
			for (const UniquePlane& prior : seenPlanes) {
				const double dot = prior.nx * face.plane.normalX + prior.ny * face.plane.normalY + prior.nz * face.plane.normalZ;
				if (dot > 0.99999 && std::abs(prior.d - face.plane.distance) < 0.05) {
					duplicate = true;
					break;
				}
			}
			if (duplicate) {
				continue;
			}
			seenPlanes.push_back({face.plane.normalX, face.plane.normalY, face.plane.normalZ, face.plane.distance});
		}
		const LevelMapVec3 p0 {face.points.at(0).x - origin.x, face.points.at(0).y - origin.y, face.points.at(0).z - origin.z, true};
		for (int i = 1; i + 1 < face.points.size(); ++i) {
			const LevelMapVec3 p1 {face.points.at(i).x - origin.x, face.points.at(i).y - origin.y, face.points.at(i).z - origin.z, true};
			const LevelMapVec3 p2 {face.points.at(i + 1).x - origin.x, face.points.at(i + 1).y - origin.y, face.points.at(i + 1).z - origin.z, true};
			volume6 += std::abs(dotVec(p0, crossVec(p1, p2)));
		}
	}
	return volume6 / 6.0;
}

QByteArray canonicalBrushSignature(const MapBrushGeometry& geometry)
{
	using QuantizedPoint = std::tuple<qint64, qint64, qint64>;
	QVector<QuantizedPoint> points;
	for (const MapFacePolygon& face : geometry.faces) {
		for (const LevelMapVec3& point : face.points) {
			if (!isFiniteVec(point)) {
				continue;
			}
			points.push_back({static_cast<qint64>(std::llround(point.x * 20.0)), static_cast<qint64>(std::llround(point.y * 20.0)),
				static_cast<qint64>(std::llround(point.z * 20.0))});
		}
	}
	if (points.size() < 4) {
		return {};
	}
	std::sort(points.begin(), points.end());
	points.erase(std::unique(points.begin(), points.end()), points.end());
	if (points.size() < 4) {
		return {};
	}
	QByteArray key;
	key.reserve(static_cast<qsizetype>(points.size()) * 24 + 16);
	key.append(QByteArray::number(geometry.entityId));
	key.append('|');
	for (const QuantizedPoint& p : points) {
		key.append(QByteArray::number(std::get<0>(p)));
		key.append(',');
		key.append(QByteArray::number(std::get<1>(p)));
		key.append(',');
		key.append(QByteArray::number(std::get<2>(p)));
		key.append(';');
	}
	return key;
}

bool offGridCoordinate(double value, double grid)
{
	if (!std::isfinite(value) || grid <= 0.0) {
		return false;
	}
	const double snapped = std::round(value / grid) * grid;
	return std::abs(value - snapped) > 1e-3;
}

bool isBrokenTextureFace(const LevelMapBrushFace& face)
{
	if (face.explicitTextureMatrix) {
		for (double entry : face.textureMatrix) {
			if (!std::isfinite(entry)) {
				return true;
			}
		}
		const double det = face.textureMatrix[0] * face.textureMatrix[4] - face.textureMatrix[1] * face.textureMatrix[3];
		return !std::isfinite(det) || std::abs(det) < 1e-8;
	}
	if (face.explicitTextureAxes) {
		if (!isFiniteVec(face.uAxis) || !isFiniteVec(face.vAxis) || !std::isfinite(face.scaleX) || !std::isfinite(face.scaleY)
			|| !std::isfinite(face.uOffset) || !std::isfinite(face.vOffset)) {
			return true;
		}
		if (std::abs(face.scaleX) < 1e-6 || std::abs(face.scaleY) < 1e-6) {
			return true;
		}
		const double uLen = vecLength(face.uAxis);
		const double vLen = vecLength(face.vAxis);
		if (uLen < 1e-6 || vLen < 1e-6) {
			return true;
		}
		const double crossLen = vecLength(crossVec(face.uAxis, face.vAxis));
		return crossLen < 1e-6 * uLen * vLen;
	}
	return !std::isfinite(face.shiftX) || !std::isfinite(face.shiftY) || !std::isfinite(face.rotation) || !std::isfinite(face.scaleX)
		|| !std::isfinite(face.scaleY) || std::abs(face.scaleX) < 1e-6 || std::abs(face.scaleY) < 1e-6;
}

bool facePlaneNormalDistance(const LevelMapBrushFace& face, LevelMapVec3* normal, double* distance)
{
	if (face.explicitPlane && isFiniteVec(face.planeNormal) && std::isfinite(face.planeDistance)) {
		const double len = vecLength(face.planeNormal);
		if (len < 1e-9) {
			return false;
		}
		*normal = {face.planeNormal.x / len, face.planeNormal.y / len, face.planeNormal.z / len, true};
		*distance = face.planeDistance / len;
		return true;
	}
	if (!isFiniteVec(face.p0) || !isFiniteVec(face.p1) || !isFiniteVec(face.p2)) {
		return false;
	}
	const LevelMapVec3 ab {face.p0.x - face.p1.x, face.p0.y - face.p1.y, face.p0.z - face.p1.z, true};
	const LevelMapVec3 cb {face.p2.x - face.p1.x, face.p2.y - face.p1.y, face.p2.z - face.p1.z, true};
	const LevelMapVec3 raw = crossVec(ab, cb);
	const double len = vecLength(raw);
	if (len < 1e-9) {
		return false;
	}
	*normal = {raw.x / len, raw.y / len, raw.z / len, true};
	*distance = -dotVec(*normal, face.p1);
	return true;
}

bool parseSelectorRef(const QString& selector, LevelMapSelectionRef* ref)
{
	const qsizetype colon = selector.indexOf(QLatin1Char(':'));
	if (colon <= 0) {
		return false;
	}
	const QString kind = selector.left(colon);
	bool ok = false;
	const int id = selector.mid(colon + 1).toInt(&ok);
	if (!ok || id < 0) {
		return false;
	}
	if (kind == QLatin1String("brush")) {
		*ref = {LevelMapSelectionKind::QuakeBrush, id};
		return true;
	}
	if (kind == QLatin1String("entity")) {
		*ref = {LevelMapSelectionKind::Entity, id};
		return true;
	}
	if (kind == QLatin1String("patch")) {
		*ref = {LevelMapSelectionKind::QuakePatch, id};
		return true;
	}
	if (kind == QLatin1String("thing")) {
		*ref = {LevelMapSelectionKind::DoomThing, id};
		return true;
	}
	if (kind == QLatin1String("sector")) {
		*ref = {LevelMapSelectionKind::DoomSector, id};
		return true;
	}
	if (kind == QLatin1String("linedef")) {
		*ref = {LevelMapSelectionKind::DoomLinedef, id};
		return true;
	}
	if (kind == QLatin1String("vertex")) {
		*ref = {LevelMapSelectionKind::DoomVertex, id};
		return true;
	}
	return false;
}

bool selectionRefExists(const LevelMapDocument& document, const LevelMapSelectionRef& ref)
{
	switch (ref.kind) {
	case LevelMapSelectionKind::QuakeBrush:
		return std::any_of(document.brushes.cbegin(), document.brushes.cend(), [&](const auto& item) { return item.id == ref.objectId; });
	case LevelMapSelectionKind::Entity:
		return std::any_of(document.entities.cbegin(), document.entities.cend(), [&](const auto& item) { return item.id == ref.objectId; });
	case LevelMapSelectionKind::QuakePatch:
		return std::any_of(document.patches.cbegin(), document.patches.cend(), [&](const auto& item) { return item.id == ref.objectId; });
	case LevelMapSelectionKind::DoomThing:
		return std::any_of(document.doomThings.cbegin(), document.doomThings.cend(), [&](const auto& item) { return item.id == ref.objectId; });
	case LevelMapSelectionKind::DoomSector:
		return std::any_of(document.doomSectors.cbegin(), document.doomSectors.cend(), [&](const auto& item) { return item.id == ref.objectId; });
	case LevelMapSelectionKind::DoomLinedef:
		return std::any_of(document.doomLinedefs.cbegin(), document.doomLinedefs.cend(), [&](const auto& item) { return item.id == ref.objectId; });
	case LevelMapSelectionKind::DoomVertex:
		return std::any_of(document.doomVertices.cbegin(), document.doomVertices.cend(), [&](const auto& item) { return item.id == ref.objectId; });
	default:
		return false;
	}
}

bool doomTextureMissing(const QString& name)
{
	const QString trimmed = name.trimmed();
	return trimmed.isEmpty() || trimmed == QLatin1String("-");
}

bool doomSkyFlat(const QString& name)
{
	return name.trimmed().compare(QLatin1String("F_SKY1"), Qt::CaseInsensitive) == 0
		|| name.trimmed().compare(QLatin1String("F_SKY"), Qt::CaseInsensitive) == 0;
}

QString preferredDoomWallTexture(const LevelMapDocument& document)
{
	QHash<QString, int> counts;
	QString best;
	int bestCount = 0;
	const auto note = [&](const QString& name) {
		const QString trimmed = name.trimmed();
		if (trimmed.isEmpty() || trimmed == QLatin1String("-")) {
			return;
		}
		const int count = ++counts[trimmed];
		if (count > bestCount) {
			bestCount = count;
			best = trimmed;
		}
	};
	for (const LevelMapDoomSidedef& side : document.doomSidedefs) {
		note(side.middleTexture);
		note(side.lowerTexture);
		note(side.upperTexture);
	}
	if (!best.isEmpty()) {
		return best;
	}
	return document.doomFormat == LevelMapDoomFormat::Hexen ? QStringLiteral("FOREST01") : QStringLiteral("STARTAN3");
}

int sceneGroupDepth(const LevelSceneState& state, const QString& id)
{
	int depth = 0;
	QString current = id;
	QSet<QString> visited;
	while (!current.isEmpty() && !visited.contains(current)) {
		visited.insert(current);
		const LevelSceneNode* node = levelSceneNode(state, current);
		if (!node || node->parentId.isEmpty()) {
			break;
		}
		current = node->parentId;
		++depth;
	}
	return depth;
}

QString severityId(LevelMapIssueSeverity severity)
{
	switch (severity) {
	case LevelMapIssueSeverity::Error:
		return QStringLiteral("error");
	case LevelMapIssueSeverity::Warning:
		return QStringLiteral("warning");
	case LevelMapIssueSeverity::Info:
		return QStringLiteral("info");
	}
	return QStringLiteral("warning");
}

} // namespace

QString levelHealthKindId(LevelHealthIssueKind kind)
{
	switch (kind) {
	case LevelHealthIssueKind::DuplicateBrush:
		return QStringLiteral("duplicate-brush");
	case LevelHealthIssueKind::MicroBrush:
		return QStringLiteral("micro-brush");
	case LevelHealthIssueKind::RedundantPlanes:
		return QStringLiteral("redundant-planes");
	case LevelHealthIssueKind::OffGridVertices:
		return QStringLiteral("off-grid-vertices");
	case LevelHealthIssueKind::BrokenTextureAxes:
		return QStringLiteral("broken-texture-axes");
	case LevelHealthIssueKind::MixedContentsBrush:
		return QStringLiteral("mixed-contents-brush");
	case LevelHealthIssueKind::EmptyEntity:
		return QStringLiteral("empty-entity");
	case LevelHealthIssueKind::EmptyGroup:
		return QStringLiteral("empty-group");
	case LevelHealthIssueKind::OutsideSoftBounds:
		return QStringLiteral("outside-soft-bounds");
	case LevelHealthIssueKind::UnclosedSector:
		return QStringLiteral("unclosed-sector");
	case LevelHealthIssueKind::InvertedSectorHeight:
		return QStringLiteral("inverted-sector-height");
	case LevelHealthIssueKind::ZeroLengthLinedef:
		return QStringLiteral("zero-length-linedef");
	case LevelHealthIssueKind::MissingWallTexture:
		return QStringLiteral("missing-wall-texture");
	case LevelHealthIssueKind::UnusedVertex:
		return QStringLiteral("unused-vertex");
	case LevelHealthIssueKind::UnusedSector:
		return QStringLiteral("unused-sector");
	case LevelHealthIssueKind::LinedefFlagMismatch:
		return QStringLiteral("linedef-flag-mismatch");
	}
	return QStringLiteral("duplicate-brush");
}

bool levelHealthKindFromId(const QString& id, LevelHealthIssueKind* kind)
{
	const QString key = id.trimmed().toLower();
	if (key == QLatin1String("duplicate-brush")) {
		*kind = LevelHealthIssueKind::DuplicateBrush;
	} else if (key == QLatin1String("micro-brush")) {
		*kind = LevelHealthIssueKind::MicroBrush;
	} else if (key == QLatin1String("redundant-planes")) {
		*kind = LevelHealthIssueKind::RedundantPlanes;
	} else if (key == QLatin1String("off-grid-vertices")) {
		*kind = LevelHealthIssueKind::OffGridVertices;
	} else if (key == QLatin1String("broken-texture-axes")) {
		*kind = LevelHealthIssueKind::BrokenTextureAxes;
	} else if (key == QLatin1String("mixed-contents-brush")) {
		*kind = LevelHealthIssueKind::MixedContentsBrush;
	} else if (key == QLatin1String("empty-entity")) {
		*kind = LevelHealthIssueKind::EmptyEntity;
	} else if (key == QLatin1String("empty-group")) {
		*kind = LevelHealthIssueKind::EmptyGroup;
	} else if (key == QLatin1String("outside-soft-bounds")) {
		*kind = LevelHealthIssueKind::OutsideSoftBounds;
	} else if (key == QLatin1String("unclosed-sector")) {
		*kind = LevelHealthIssueKind::UnclosedSector;
	} else if (key == QLatin1String("inverted-sector-height")) {
		*kind = LevelHealthIssueKind::InvertedSectorHeight;
	} else if (key == QLatin1String("zero-length-linedef")) {
		*kind = LevelHealthIssueKind::ZeroLengthLinedef;
	} else if (key == QLatin1String("missing-wall-texture")) {
		*kind = LevelHealthIssueKind::MissingWallTexture;
	} else if (key == QLatin1String("unused-vertex")) {
		*kind = LevelHealthIssueKind::UnusedVertex;
	} else if (key == QLatin1String("unused-sector")) {
		*kind = LevelHealthIssueKind::UnusedSector;
	} else if (key == QLatin1String("linedef-flag-mismatch")) {
		*kind = LevelHealthIssueKind::LinedefFlagMismatch;
	} else {
		return false;
	}
	return true;
}

QString levelHealthKindDisplayName(LevelHealthIssueKind kind)
{
	switch (kind) {
	case LevelHealthIssueKind::DuplicateBrush:
		return Text::tr("Duplicate brush");
	case LevelHealthIssueKind::MicroBrush:
		return Text::tr("Micro or degenerate brush");
	case LevelHealthIssueKind::RedundantPlanes:
		return Text::tr("Duplicate or redundant planes");
	case LevelHealthIssueKind::OffGridVertices:
		return Text::tr("Off-grid vertices");
	case LevelHealthIssueKind::BrokenTextureAxes:
		return Text::tr("Broken texture axes");
	case LevelHealthIssueKind::MixedContentsBrush:
		return Text::tr("Mixed brush content flags");
	case LevelHealthIssueKind::EmptyEntity:
		return Text::tr("Empty brush entity");
	case LevelHealthIssueKind::EmptyGroup:
		return Text::tr("Empty group");
	case LevelHealthIssueKind::OutsideSoftBounds:
		return Text::tr("Outside soft bounds");
	case LevelHealthIssueKind::UnclosedSector:
		return Text::tr("Unclosed sector");
	case LevelHealthIssueKind::InvertedSectorHeight:
		return Text::tr("Inverted sector height");
	case LevelHealthIssueKind::ZeroLengthLinedef:
		return Text::tr("Zero-length linedef");
	case LevelHealthIssueKind::MissingWallTexture:
		return Text::tr("Missing wall texture");
	case LevelHealthIssueKind::UnusedVertex:
		return Text::tr("Unused vertex");
	case LevelHealthIssueKind::UnusedSector:
		return Text::tr("Unused sector");
	case LevelHealthIssueKind::LinedefFlagMismatch:
		return Text::tr("Two-sided linedef flag mismatch");
	}
	return Text::tr("Map health issue");
}

QStringList allLevelHealthKindIds()
{
	return {
		QStringLiteral("duplicate-brush"),
		QStringLiteral("micro-brush"),
		QStringLiteral("redundant-planes"),
		QStringLiteral("off-grid-vertices"),
		QStringLiteral("broken-texture-axes"),
		QStringLiteral("mixed-contents-brush"),
		QStringLiteral("empty-entity"),
		QStringLiteral("empty-group"),
		QStringLiteral("outside-soft-bounds"),
		QStringLiteral("unclosed-sector"),
		QStringLiteral("inverted-sector-height"),
		QStringLiteral("zero-length-linedef"),
		QStringLiteral("missing-wall-texture"),
		QStringLiteral("unused-vertex"),
		QStringLiteral("unused-sector"),
		QStringLiteral("linedef-flag-mismatch"),
	};
}

QStringList levelMapIgnoredHealthIssues(const LevelMapDocument& document)
{
	QStringList result;
	if (!isQuakeFamily(document)) {
		return result;
	}
	const LevelMapEntity* world = worldspawnEntity(document);
	if (!world) {
		return result;
	}
	for (const LevelMapProperty& property : world->properties) {
		if (property.key.compare(QLatin1String(kLevelMapIgnoredHealthKey), Qt::CaseInsensitive) == 0) {
			for (const QString& part : property.value.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
				const QString trimmed = part.trimmed();
				if (!trimmed.isEmpty() && !result.contains(trimmed)) {
					result << trimmed;
				}
			}
			break;
		}
	}
	return result;
}

bool setLevelMapIgnoredHealthIssues(LevelMapDocument* document, const QStringList& ignored, QString* error)
{
	if (error) {
		error->clear();
	}
	if (!document || !isQuakeFamily(*document)) {
		if (error) {
			*error = Text::tr("Ignored health issues are stored on Quake-family maps.");
		}
		return false;
	}
	const LevelMapEntity* world = worldspawnEntity(*document);
	if (!world) {
		if (error) {
			*error = Text::tr("The map has no worldspawn entity to store ignored issues.");
		}
		return false;
	}
	QStringList cleaned;
	for (const QString& entry : ignored) {
		const QString trimmed = entry.trimmed();
		if (!trimmed.isEmpty() && !trimmed.contains(QLatin1Char(';')) && !trimmed.contains(QLatin1Char('"')) && !cleaned.contains(trimmed)) {
			cleaned << trimmed;
		}
	}
	cleaned.sort();
	const QStringList current = levelMapIgnoredHealthIssues(*document);
	if (cleaned == current) {
		return true;
	}
	const int worldId = world->id;
	const auto revision = document->revision;
	const bool ok = editLevelMapWorldSettings(document, [&](LevelMapDocument* edited) {
		return cleaned.isEmpty()
			? removeLevelMapEntitiesProperty(edited, {worldId}, QLatin1String(kLevelMapIgnoredHealthKey), error)
			: setLevelMapEntitiesProperty(edited, {worldId}, QLatin1String(kLevelMapIgnoredHealthKey), {cleaned.join(QLatin1Char(';'))}, error);
	});
	if (ok && document->revision != revision && !document->undoStack.isEmpty()) {
		document->undoStack.last().description = Text::tr("Update ignored health issues");
		document->undoStack.last().undoDescription = Text::tr("Restore ignored health issues");
	}
	return ok;
}

bool setLevelMapHealthIssueIgnored(LevelMapDocument* document, const QString& issueId, bool ignored, QString* error)
{
	if (!document) {
		return setLevelMapIgnoredHealthIssues(document, {}, error);
	}
	QStringList list = levelMapIgnoredHealthIssues(*document);
	const QString trimmed = issueId.trimmed();
	if (trimmed.isEmpty()) {
		return true;
	}
	if (ignored) {
		if (!list.contains(trimmed)) {
			list << trimmed;
		}
	} else {
		list.removeAll(trimmed);
	}
	return setLevelMapIgnoredHealthIssues(document, list, error);
}

LevelHealthReport analyzeLevelMapHealth(const LevelMapDocument& document, const LevelHealthOptions& options)
{
	LevelHealthReport report;
	if (document.format == LevelMapFormat::Unknown) {
		return report;
	}

	QSet<QString> ignored = options.ignoredIds;
	for (const QString& id : levelMapIgnoredHealthIssues(document)) {
		ignored.insert(id);
	}

	const auto kindAllowed = [&](LevelHealthIssueKind kind) {
		return options.onlyKinds.isEmpty() || options.onlyKinds.contains(levelHealthKindId(kind));
	};

	const auto pushIssue = [&](LevelHealthIssue issue) {
		issue.kindId = levelHealthKindId(issue.kind);
		if (!options.onlyKinds.isEmpty() && !options.onlyKinds.contains(issue.kindId)) {
			return;
		}
		if (!options.onlySelectors.isEmpty()) {
			bool matched = false;
			for (const QString& selector : std::as_const(issue.selectors)) {
				if (options.onlySelectors.contains(selector)) {
					matched = true;
					break;
				}
			}
			if (!matched) {
				return;
			}
		}
		const bool isIgnored = ignored.contains(issue.id) || ignored.contains(issue.kindId);
		issue.ignored = isIgnored;
		if (isIgnored) {
			++report.ignoredCount;
			if (!options.includeIgnored) {
				return;
			}
		}
		if (issue.severity == LevelMapIssueSeverity::Error) {
			++report.errorCount;
		} else if (issue.severity == LevelMapIssueSeverity::Warning) {
			++report.warningCount;
		} else {
			++report.infoCount;
		}
		if (issue.fixable && !issue.ignored) {
			++report.fixableCount;
		}
		report.issues.push_back(std::move(issue));
	};

	if (isQuakeFamily(document)) {
		const bool needBrushGeometry = kindAllowed(LevelHealthIssueKind::DuplicateBrush)
			|| kindAllowed(LevelHealthIssueKind::MicroBrush)
			|| kindAllowed(LevelHealthIssueKind::RedundantPlanes)
			|| (options.gridSize > 0.0 && kindAllowed(LevelHealthIssueKind::OffGridVertices));
		const QVector<MapBrushGeometry> solvedBrushes = needBrushGeometry ? buildLevelMapBrushGeometry(document) : QVector<MapBrushGeometry>();
		QHash<int, const MapBrushGeometry*> geometryByBrushId;
		geometryByBrushId.reserve(solvedBrushes.size());
		for (const MapBrushGeometry& geom : solvedBrushes) {
			geometryByBrushId.insert(geom.brushId, &geom);
		}

		QHash<QByteArray, int> seenBrushSignatures;
		QSet<int> entitiesWithGeometry;
		const LevelFaceFlagGame flagGame = levelFaceFlagGame(document);

		for (const LevelMapBrush& brush : document.brushes) {
			entitiesWithGeometry.insert(brush.entityId);
			const QString selector = QStringLiteral("brush:%1").arg(brush.id);
			const MapBrushGeometry* geom = geometryByBrushId.value(brush.id, nullptr);

			if (geom && kindAllowed(LevelHealthIssueKind::MicroBrush)) {
				if (!geom->solved) {
					LevelHealthIssue issue;
					issue.kind = LevelHealthIssueKind::MicroBrush;
					issue.severity = LevelMapIssueSeverity::Error;
					issue.id = QStringLiteral("micro-brush:%1").arg(selector);
					issue.title = Text::tr("Degenerate brush %1").arg(brush.id);
					issue.message = Text::tr("Brush %1 has degenerate or unbounded geometry.").arg(brush.id);
					issue.selectors = {selector};
					issue.fixable = true;
					issue.fixLabel = Text::tr("Delete degenerate brush");
					pushIssue(std::move(issue));
				} else {
					const double dx = geom->maxs.x - geom->mins.x;
					const double dy = geom->maxs.y - geom->mins.y;
					const double dz = geom->maxs.z - geom->mins.z;
					const double vol = brushVolume(*geom);
					if (dx < 0.5 || dy < 0.5 || dz < 0.5 || vol < 1.0) {
						LevelHealthIssue issue;
						issue.kind = LevelHealthIssueKind::MicroBrush;
						issue.severity = LevelMapIssueSeverity::Warning;
						issue.id = QStringLiteral("micro-brush:%1").arg(selector);
						issue.title = Text::tr("Micro brush %1").arg(brush.id);
						issue.message = Text::tr("Brush %1 is thinner than 0.5 units or smaller than 1 cubic unit.").arg(brush.id);
						issue.selectors = {selector};
						issue.fixable = true;
						issue.fixLabel = Text::tr("Delete micro brush");
						pushIssue(std::move(issue));
					}
				}
			}

			if (geom && geom->solved && kindAllowed(LevelHealthIssueKind::DuplicateBrush)) {
				const QByteArray signature = canonicalBrushSignature(*geom);
				if (!signature.isEmpty()) {
					const auto existing = seenBrushSignatures.constFind(signature);
					if (existing != seenBrushSignatures.cend()) {
						LevelHealthIssue issue;
						issue.kind = LevelHealthIssueKind::DuplicateBrush;
						issue.severity = LevelMapIssueSeverity::Warning;
						issue.id = QStringLiteral("duplicate-brush:%1").arg(selector);
						issue.title = Text::tr("Duplicate brush %1").arg(brush.id);
						issue.message = Text::tr("Brush %1 has identical geometry to brush %2.").arg(brush.id).arg(existing.value());
						issue.selectors = {selector};
						issue.fixable = true;
						issue.fixLabel = Text::tr("Delete duplicate brush");
						pushIssue(std::move(issue));
					} else {
						seenBrushSignatures.insert(signature, brush.id);
					}
				}
			}

			if (geom && geom->solved && kindAllowed(LevelHealthIssueKind::RedundantPlanes)) {
				int clippedAway = 0;
				int duplicatePlanes = 0;
				QVector<int> redundantFaceIndices;
				struct PlaneEntry {
					LevelMapVec3 normal;
					double distance = 0.0;
				};
				QVector<PlaneEntry> planes;
				planes.reserve(brush.faces.size());
				for (int faceIndex = 0; faceIndex < brush.faces.size(); ++faceIndex) {
					const bool clipped = faceIndex < geom->faces.size() && geom->faces.at(faceIndex).points.size() < 3;
					if (clipped) {
						++clippedAway;
					}
					bool dup = false;
					LevelMapVec3 normal;
					double distance = 0.0;
					if (facePlaneNormalDistance(brush.faces.at(faceIndex), &normal, &distance)) {
						for (const PlaneEntry& prior : planes) {
							if (dotVec(prior.normal, normal) > 0.99999 && std::abs(prior.distance - distance) < 0.05) {
								dup = true;
								break;
							}
						}
						if (dup) {
							++duplicatePlanes;
						} else if (!clipped) {
							planes.push_back({normal, distance});
						}
					}
					if (clipped || dup) {
						redundantFaceIndices.push_back(faceIndex);
					}
				}
				if (!redundantFaceIndices.isEmpty()) {
					const int remainingFaces = static_cast<int>(brush.faces.size()) - static_cast<int>(redundantFaceIndices.size());
					LevelHealthIssue issue;
					issue.kind = LevelHealthIssueKind::RedundantPlanes;
					issue.severity = LevelMapIssueSeverity::Warning;
					issue.id = QStringLiteral("redundant-planes:%1").arg(selector);
					issue.title = Text::tr("Redundant planes on brush %1").arg(brush.id);
					issue.message = duplicatePlanes > 0
						? Text::tr("Brush %1 has %n duplicate or redundant plane(s).", nullptr, static_cast<int>(redundantFaceIndices.size())).arg(brush.id)
						: Text::tr("Brush %1 has %n fully clipped-away face(s).", nullptr, clippedAway).arg(brush.id);
					issue.selectors = {selector};
					issue.faceIndices = redundantFaceIndices;
					issue.fixable = remainingFaces >= 4;
					if (issue.fixable) {
						issue.fixLabel = Text::tr("Prune redundant planes");
					}
					pushIssue(std::move(issue));
				}
			}

			if (geom && geom->solved && options.gridSize > 0.0 && kindAllowed(LevelHealthIssueKind::OffGridVertices)) {
				bool offGrid = false;
				for (const MapFacePolygon& face : geom->faces) {
					for (const LevelMapVec3& point : face.points) {
						if (offGridCoordinate(point.x, options.gridSize) || offGridCoordinate(point.y, options.gridSize)
							|| offGridCoordinate(point.z, options.gridSize)) {
							offGrid = true;
							break;
						}
					}
					if (offGrid) {
						break;
					}
				}
				if (offGrid) {
					LevelHealthIssue issue;
					issue.kind = LevelHealthIssueKind::OffGridVertices;
					issue.severity = LevelMapIssueSeverity::Warning;
					issue.id = QStringLiteral("off-grid-vertices:%1").arg(selector);
					issue.title = Text::tr("Off-grid vertices on brush %1").arg(brush.id);
					issue.message = Text::tr("Brush %1 has vertices off the %2-unit grid.").arg(brush.id).arg(options.gridSize, 0, 'g', 6);
					issue.selectors = {selector};
					issue.fixable = true;
					issue.fixLabel = Text::tr("Round vertices to grid");
					pushIssue(std::move(issue));
				}
			}

			if (kindAllowed(LevelHealthIssueKind::BrokenTextureAxes)) {
				QVector<int> brokenFaces;
				for (int faceIndex = 0; faceIndex < brush.faces.size(); ++faceIndex) {
					if (isBrokenTextureFace(brush.faces.at(faceIndex))) {
						brokenFaces.push_back(faceIndex);
					}
				}
				if (!brokenFaces.isEmpty()) {
					LevelHealthIssue issue;
					issue.kind = LevelHealthIssueKind::BrokenTextureAxes;
					issue.severity = LevelMapIssueSeverity::Warning;
					issue.id = QStringLiteral("broken-texture-axes:%1").arg(selector);
					issue.title = Text::tr("Broken texture axes on brush %1").arg(brush.id);
					issue.message = Text::tr("Brush %1 has %n face(s) with degenerate or zero-scale texture alignment.", nullptr, static_cast<int>(brokenFaces.size())).arg(brush.id);
					issue.selectors = {selector};
					issue.faceIndices = brokenFaces;
					issue.fixable = true;
					issue.fixLabel = Text::tr("Reset face texture alignment");
					pushIssue(std::move(issue));
				}
			}

			if (flagGame != LevelFaceFlagGame::None && brush.faces.size() >= 2 && kindAllowed(LevelHealthIssueKind::MixedContentsBrush)) {
				const quint32 firstMask = static_cast<quint32>(brush.faces.first().contentFlags);
				bool mixed = false;
				for (int faceIndex = 1; faceIndex < brush.faces.size(); ++faceIndex) {
					if (static_cast<quint32>(brush.faces.at(faceIndex).contentFlags) != firstMask) {
						mixed = true;
						break;
					}
				}
				if (mixed) {
					LevelHealthIssue issue;
					issue.kind = LevelHealthIssueKind::MixedContentsBrush;
					issue.severity = LevelMapIssueSeverity::Warning;
					issue.id = QStringLiteral("mixed-contents-brush:%1").arg(selector);
					issue.title = Text::tr("Mixed content flags on brush %1").arg(brush.id);
					issue.message = Text::tr("Brush %1 mixes different face content flags across its sides.").arg(brush.id);
					issue.selectors = {selector};
					issue.fixable = true;
					issue.fixLabel = Text::tr("Unify brush content flags");
					pushIssue(std::move(issue));
				}
			}
		}

		for (const LevelMapPatch& patch : document.patches) {
			entitiesWithGeometry.insert(patch.entityId);
			if (options.gridSize > 0.0 && kindAllowed(LevelHealthIssueKind::OffGridVertices)) {
				bool offGrid = false;
				for (const LevelMapVec3& point : patch.controlPoints) {
					if (offGridCoordinate(point.x, options.gridSize) || offGridCoordinate(point.y, options.gridSize)
						|| offGridCoordinate(point.z, options.gridSize)) {
						offGrid = true;
						break;
					}
				}
				if (offGrid) {
					const QString selector = QStringLiteral("patch:%1").arg(patch.id);
					LevelHealthIssue issue;
					issue.kind = LevelHealthIssueKind::OffGridVertices;
					issue.severity = LevelMapIssueSeverity::Warning;
					issue.id = QStringLiteral("off-grid-vertices:%1").arg(selector);
					issue.title = Text::tr("Off-grid control points on patch %1").arg(patch.id);
					issue.message = Text::tr("Patch %1 has control points off the %2-unit grid.").arg(patch.id).arg(options.gridSize, 0, 'g', 6);
					issue.selectors = {selector};
					issue.fixable = true;
					issue.fixLabel = Text::tr("Round control points to grid");
					pushIssue(std::move(issue));
				}
			}
		}

		if (kindAllowed(LevelHealthIssueKind::EmptyEntity)) {
			for (const LevelMapEntity& entity : document.entities) {
				if (entitiesWithGeometry.contains(entity.id) || entity.className.compare(QStringLiteral("worldspawn"), Qt::CaseInsensitive) == 0) {
					continue;
				}
				const QString lowerClass = entity.className.trimmed().toLower();
				const bool brushClass = lowerClass.startsWith(QLatin1String("func_")) || lowerClass.startsWith(QLatin1String("trigger_"));
				if (brushClass && !hasPropertyValue(entity, "model")) {
					const QString selector = QStringLiteral("entity:%1").arg(entity.id);
					LevelHealthIssue issue;
					issue.kind = LevelHealthIssueKind::EmptyEntity;
					issue.severity = LevelMapIssueSeverity::Warning;
					issue.id = QStringLiteral("empty-entity:%1").arg(selector);
					issue.title = Text::tr("Empty entity %1 (%2)").arg(entity.id).arg(entity.className);
					issue.message = Text::tr("Brush entity %1 (%2) owns no brushes or patches.").arg(entity.id).arg(entity.className);
					issue.selectors = {selector};
					issue.fixable = true;
					issue.fixLabel = Text::tr("Delete empty entity");
					pushIssue(std::move(issue));
				}
			}
		}

		if (kindAllowed(LevelHealthIssueKind::OutsideSoftBounds)) {
			const LevelMapSoftBounds bounds = levelMapSoftBounds(document);
			if (bounds.valid) {
				for (const QString& selector : levelMapObjectsOutsideBounds(document, bounds.mins, bounds.maxs)) {
					LevelHealthIssue issue;
					issue.kind = LevelHealthIssueKind::OutsideSoftBounds;
					issue.severity = LevelMapIssueSeverity::Warning;
					issue.id = QStringLiteral("outside-soft-bounds:%1").arg(selector);
					issue.title = Text::tr("Outside soft bounds: %1").arg(selector);
					issue.message = Text::tr("%1 extends beyond the map's soft bounds.").arg(selector);
					issue.selectors = {selector};
					issue.fixable = false;
					pushIssue(std::move(issue));
				}
			}
		}
	}

	if (document.format == LevelMapFormat::DoomWad) {
		const bool binaryDoom = document.doomFormat != LevelMapDoomFormat::Udmf;
		const bool udmfEditable = document.doomFormat == LevelMapDoomFormat::Udmf && document.doomUdmf != nullptr;
		const bool canEditProperties = binaryDoom || udmfEditable;

		QHash<int, const LevelMapDoomVertex*> verticesById;
		verticesById.reserve(document.doomVertices.size());
		for (const LevelMapDoomVertex& v : document.doomVertices) {
			verticesById.insert(v.id, &v);
		}
		QHash<int, const LevelMapDoomSidedef*> sidedefsById;
		sidedefsById.reserve(document.doomSidedefs.size());
		for (const LevelMapDoomSidedef& s : document.doomSidedefs) {
			sidedefsById.insert(s.id, &s);
		}
		QHash<int, const LevelMapDoomSector*> sectorsById;
		sectorsById.reserve(document.doomSectors.size());
		for (const LevelMapDoomSector& s : document.doomSectors) {
			sectorsById.insert(s.id, &s);
		}

		QSet<int> usedVertices;
		QSet<int> usedSectors;
		QHash<int, QHash<int, int>> sectorVertexBalance;
		QHash<int, QSet<int>> sectorLinedefs;

		for (const LevelMapDoomLinedef& line : document.doomLinedefs) {
			usedVertices.insert(line.startVertex);
			usedVertices.insert(line.endVertex);
			const LevelMapDoomVertex* va = verticesById.value(line.startVertex, nullptr);
			const LevelMapDoomVertex* vb = verticesById.value(line.endVertex, nullptr);
			const LevelMapDoomSidedef* front = sidedefsById.value(line.frontSidedef, nullptr);
			const LevelMapDoomSidedef* back = sidedefsById.value(line.backSidedef, nullptr);
			const LevelMapDoomSector* fs = front ? sectorsById.value(front->sector, nullptr) : nullptr;
			const LevelMapDoomSector* bs = back ? sectorsById.value(back->sector, nullptr) : nullptr;

			if (fs) {
				usedSectors.insert(fs->id);
			}
			if (bs) {
				usedSectors.insert(bs->id);
			}

			const bool zeroLength = line.startVertex == line.endVertex
				|| (va && vb && std::hypot(vb->x - va->x, vb->y - va->y) < 1e-6);
			if (zeroLength && kindAllowed(LevelHealthIssueKind::ZeroLengthLinedef)) {
				const QString selector = QStringLiteral("linedef:%1").arg(line.id);
				LevelHealthIssue issue;
				issue.kind = LevelHealthIssueKind::ZeroLengthLinedef;
				issue.severity = LevelMapIssueSeverity::Warning;
				issue.id = QStringLiteral("zero-length-linedef:%1").arg(selector);
				issue.title = Text::tr("Zero-length linedef %1").arg(line.id);
				issue.message = Text::tr("Linedef %1 connects identical or coincident vertices (%2 and %3).")
									.arg(line.id)
									.arg(line.startVertex)
									.arg(line.endVertex);
				issue.selectors = {selector};
				issue.fixable = binaryDoom;
				if (binaryDoom) {
					issue.fixLabel = Text::tr("Delete zero-length linedef");
				}
				pushIssue(std::move(issue));
			}

			// Directed half-edge balance per sector (matching doom_preview_geometry.cpp).
			if (!zeroLength && va && vb) {
				if (fs && (!bs || fs->id != bs->id)) {
					++sectorVertexBalance[fs->id][line.startVertex];
					--sectorVertexBalance[fs->id][line.endVertex];
					sectorLinedefs[fs->id].insert(line.id);
				}
				if (bs && (!fs || fs->id != bs->id)) {
					++sectorVertexBalance[bs->id][line.endVertex];
					--sectorVertexBalance[bs->id][line.startVertex];
					sectorLinedefs[bs->id].insert(line.id);
				}
			}

			// Two-sided linedef flag mismatch (0x0004).
			if (!zeroLength && kindAllowed(LevelHealthIssueKind::LinedefFlagMismatch)) {
				constexpr int kTwoSidedFlag = 0x0004;
				const bool flaggedTwoSided = (line.flags & kTwoSidedFlag) != 0;
				const bool hasBack = line.backSidedef >= 0;
				if (flaggedTwoSided != hasBack) {
					const QString selector = QStringLiteral("linedef:%1").arg(line.id);
					LevelHealthIssue issue;
					issue.kind = LevelHealthIssueKind::LinedefFlagMismatch;
					issue.severity = flaggedTwoSided ? LevelMapIssueSeverity::Error : LevelMapIssueSeverity::Warning;
					issue.id = QStringLiteral("linedef-flag-mismatch:%1").arg(selector);
					issue.title = Text::tr("Two-sided flag mismatch on linedef %1").arg(line.id);
					issue.message = flaggedTwoSided
						? Text::tr("Linedef %1 is flagged two-sided but has no back sidedef.").arg(line.id)
						: Text::tr("Linedef %1 has a back sidedef but is not flagged two-sided.").arg(line.id);
					issue.selectors = {selector};
					issue.fixable = canEditProperties;
					if (canEditProperties) {
						issue.fixLabel = flaggedTwoSided ? Text::tr("Clear two-sided flag") : Text::tr("Set two-sided flag");
					}
					pushIssue(std::move(issue));
				}
			}

			// Missing wall textures on 1-sided middle and 2-sided stepped upper/lower walls.
			if (!zeroLength && front && fs && kindAllowed(LevelHealthIssueKind::MissingWallTexture)) {
				QStringList missingTargets;
				QStringList missingDescriptions;
				if (!back || !bs) {
					if (doomTextureMissing(front->middleTexture)) {
						missingTargets << QStringLiteral("side:%1:middle").arg(front->id);
						missingDescriptions << Text::tr("front middle");
					}
				} else {
					const bool bothSky = doomSkyFlat(fs->ceilingTexture) && doomSkyFlat(bs->ceilingTexture);
					if (fs->floorHeight < bs->floorHeight && doomTextureMissing(front->lowerTexture)) {
						missingTargets << QStringLiteral("side:%1:lower").arg(front->id);
						missingDescriptions << Text::tr("front lower");
					}
					if (bs->floorHeight < fs->floorHeight && doomTextureMissing(back->lowerTexture)) {
						missingTargets << QStringLiteral("side:%1:lower").arg(back->id);
						missingDescriptions << Text::tr("back lower");
					}
					if (!bothSky && fs->ceilingHeight > bs->ceilingHeight && doomTextureMissing(front->upperTexture)) {
						missingTargets << QStringLiteral("side:%1:upper").arg(front->id);
						missingDescriptions << Text::tr("front upper");
					}
					if (!bothSky && bs->ceilingHeight > fs->ceilingHeight && doomTextureMissing(back->upperTexture)) {
						missingTargets << QStringLiteral("side:%1:upper").arg(back->id);
						missingDescriptions << Text::tr("back upper");
					}
				}
				if (!missingTargets.isEmpty()) {
					const QString selector = QStringLiteral("linedef:%1").arg(line.id);
					LevelHealthIssue issue;
					issue.kind = LevelHealthIssueKind::MissingWallTexture;
					issue.severity = LevelMapIssueSeverity::Warning;
					issue.id = QStringLiteral("missing-wall-texture:%1").arg(selector);
					issue.title = Text::tr("Missing wall texture on linedef %1").arg(line.id);
					issue.message = Text::tr("Linedef %1 is missing required %2 texture(s).").arg(line.id).arg(missingDescriptions.join(Text::tr(", ")));
					issue.selectors = {selector};
					issue.materialTargets = missingTargets;
					issue.fixable = canEditProperties;
					if (canEditProperties) {
						issue.fixLabel = Text::tr("Fill missing wall texture");
					}
					pushIssue(std::move(issue));
				}
			}
		}

		for (const LevelMapDoomSidedef& side : document.doomSidedefs) {
			usedSectors.insert(side.sector);
		}

		for (const LevelMapDoomSector& sector : document.doomSectors) {
			const QString selector = QStringLiteral("sector:%1").arg(sector.id);
			if (!usedSectors.contains(sector.id)) {
				if (kindAllowed(LevelHealthIssueKind::UnusedSector)) {
					LevelHealthIssue issue;
					issue.kind = LevelHealthIssueKind::UnusedSector;
					issue.severity = LevelMapIssueSeverity::Info;
					issue.id = QStringLiteral("unused-sector:%1").arg(selector);
					issue.title = Text::tr("Unused sector %1").arg(sector.id);
					issue.message = Text::tr("Sector %1 is not referenced by any sidedef.").arg(sector.id);
					issue.selectors = {selector};
					issue.fixable = binaryDoom;
					if (binaryDoom) {
						issue.fixLabel = Text::tr("Delete unused sector");
					}
					pushIssue(std::move(issue));
				}
				continue;
			}

			if (sector.floorHeight > sector.ceilingHeight && kindAllowed(LevelHealthIssueKind::InvertedSectorHeight)) {
				LevelHealthIssue issue;
				issue.kind = LevelHealthIssueKind::InvertedSectorHeight;
				issue.severity = LevelMapIssueSeverity::Warning;
				issue.id = QStringLiteral("inverted-sector-height:%1").arg(selector);
				issue.title = Text::tr("Inverted sector height on sector %1").arg(sector.id);
				issue.message = Text::tr("Sector %1 has floor height %2 above ceiling height %3.")
									.arg(sector.id)
									.arg(sector.floorHeight)
									.arg(sector.ceilingHeight);
				issue.selectors = {selector};
				issue.fixable = canEditProperties;
				if (canEditProperties) {
					issue.fixLabel = Text::tr("Set ceiling to floor height");
				}
				pushIssue(std::move(issue));
			}

			if (kindAllowed(LevelHealthIssueKind::UnclosedSector)) {
				const auto balance = sectorVertexBalance.value(sector.id);
				int openVertices = 0;
				for (int count : balance) {
					if (count != 0) {
						++openVertices;
					}
				}
				if (openVertices > 0) {
					LevelHealthIssue issue;
					issue.kind = LevelHealthIssueKind::UnclosedSector;
					issue.severity = LevelMapIssueSeverity::Error;
					issue.id = QStringLiteral("unclosed-sector:%1").arg(selector);
					issue.title = Text::tr("Unclosed sector %1").arg(sector.id);
					issue.message = Text::tr("Sector %1 has an open or flipped boundary (%n unbalanced vertex/vertices).", nullptr, openVertices)
										.arg(sector.id);
					issue.selectors = {selector};
					issue.fixable = false;
					pushIssue(std::move(issue));
				}
			}
		}

		if (kindAllowed(LevelHealthIssueKind::UnusedVertex)) {
			for (const LevelMapDoomVertex& vertex : document.doomVertices) {
				if (!usedVertices.contains(vertex.id)) {
					const QString selector = QStringLiteral("vertex:%1").arg(vertex.id);
					LevelHealthIssue issue;
					issue.kind = LevelHealthIssueKind::UnusedVertex;
					issue.severity = LevelMapIssueSeverity::Info;
					issue.id = QStringLiteral("unused-vertex:%1").arg(selector);
					issue.title = Text::tr("Unused vertex %1").arg(vertex.id);
					issue.message = Text::tr("Vertex %1 is not used by any linedef.").arg(vertex.id);
					issue.selectors = {selector};
					issue.fixable = binaryDoom;
					if (binaryDoom) {
						issue.fixLabel = Text::tr("Delete unused vertex");
					}
					pushIssue(std::move(issue));
				}
			}
		}
	}

	if (kindAllowed(LevelHealthIssueKind::EmptyGroup)) {
		// Single O(G) bottom-up pass: collect groups that own objects directly
		// or have any descendant node, without invoking O(G + M) levelSceneMembers per group.
		QHash<QString, QString> parentById;
		parentById.reserve(document.scene.nodes.size());
		QSet<QString> parentsWithChildren;
		for (const LevelSceneNode& node : document.scene.nodes) {
			parentById.insert(node.id, node.parentId);
			if (!node.parentId.isEmpty()) {
				parentsWithChildren.insert(node.parentId);
			}
		}
		QSet<QString> nonEmptyNodes;
		for (const LevelSceneNode& node : document.scene.nodes) {
			if (!node.objects.isEmpty()) {
				QString current = node.id;
				while (!current.isEmpty() && !nonEmptyNodes.contains(current)) {
					nonEmptyNodes.insert(current);
					current = parentById.value(current);
				}
			}
		}
		for (const LevelSceneNode& node : document.scene.nodes) {
			if (node.kind != LevelSceneNodeKind::Group || parentsWithChildren.contains(node.id) || nonEmptyNodes.contains(node.id)) {
				continue;
			}
			const QString selector = QStringLiteral("group:%1").arg(node.id);
			LevelHealthIssue issue;
			issue.kind = LevelHealthIssueKind::EmptyGroup;
			issue.severity = LevelMapIssueSeverity::Info;
			issue.id = QStringLiteral("empty-group:%1").arg(selector);
			issue.title = Text::tr("Empty group “%1”").arg(node.name);
			issue.message = Text::tr("Group “%1” has no objects or subgroups.").arg(node.name);
			issue.selectors = {selector};
			issue.fixable = true;
			issue.fixLabel = Text::tr("Remove empty group");
			pushIssue(std::move(issue));
		}
	}

	return report;
}

bool repairLevelMapHealth(LevelMapDocument* document, const QVector<LevelHealthIssue>& targets, const LevelHealthOptions& options,
	LevelHealthRepairReport* report, QString* error)
{
	if (error) {
		error->clear();
	}
	if (report) {
		*report = {};
	}
	if (!document || document->format == LevelMapFormat::Unknown) {
		if (error) {
			*error = Text::tr("Open a map before repairing health issues.");
		}
		return false;
	}

	QVector<LevelMapSelectionRef> toDelete;
	QSet<QString> deleteSeen;
	QStringList groupsToRemove;
	QVector<LevelMapSelectionRef> toRound;
	QSet<QString> roundSeen;
	QVector<LevelSurfaceFace> facesToReset;
	QSet<QPair<int, int>> resetSeen;
	QVector<int> brushesToUnify;
	QSet<int> unifySeen;
	QVector<int> sectorsToFixHeight;
	QSet<int> sectorHeightSeen;
	QVector<LevelMaterialTarget> doomTexturesToFill;
	QSet<LevelMaterialTarget> doomTextureSeen;
	QVector<int> brushesToPrune;
	QSet<int> pruneSeen;
	QVector<int> linedefsToFixFlag;
	QSet<int> linedefFlagSeen;

	for (const LevelHealthIssue& issue : targets) {
		if (!issue.fixable) {
			continue;
		}
		switch (issue.kind) {
		case LevelHealthIssueKind::DuplicateBrush:
		case LevelHealthIssueKind::MicroBrush:
		case LevelHealthIssueKind::EmptyEntity:
		case LevelHealthIssueKind::ZeroLengthLinedef:
		case LevelHealthIssueKind::UnusedVertex:
		case LevelHealthIssueKind::UnusedSector:
			for (const QString& selector : issue.selectors) {
				LevelMapSelectionRef ref;
				if (!deleteSeen.contains(selector) && parseSelectorRef(selector, &ref)) {
					deleteSeen.insert(selector);
					toDelete.push_back(ref);
				}
			}
			break;
		case LevelHealthIssueKind::EmptyGroup:
			for (const QString& selector : issue.selectors) {
				if (selector.startsWith(QLatin1String("group:"))) {
					const QString groupId = selector.mid(6);
					if (!groupId.isEmpty() && !groupsToRemove.contains(groupId)) {
						groupsToRemove.push_back(groupId);
					}
				}
			}
			break;
		case LevelHealthIssueKind::OffGridVertices:
			for (const QString& selector : issue.selectors) {
				LevelMapSelectionRef ref;
				if (!roundSeen.contains(selector) && parseSelectorRef(selector, &ref)) {
					roundSeen.insert(selector);
					toRound.push_back(ref);
				}
			}
			break;
		case LevelHealthIssueKind::BrokenTextureAxes:
			for (const QString& selector : issue.selectors) {
				LevelMapSelectionRef ref;
				if (parseSelectorRef(selector, &ref) && ref.kind == LevelMapSelectionKind::QuakeBrush) {
					for (int faceIndex : issue.faceIndices) {
						const QPair<int, int> key {ref.objectId, faceIndex};
						if (!resetSeen.contains(key)) {
							resetSeen.insert(key);
							facesToReset.push_back({ref.objectId, faceIndex});
						}
					}
				}
			}
			break;
		case LevelHealthIssueKind::MixedContentsBrush:
			for (const QString& selector : issue.selectors) {
				LevelMapSelectionRef ref;
				if (parseSelectorRef(selector, &ref) && ref.kind == LevelMapSelectionKind::QuakeBrush && !unifySeen.contains(ref.objectId)) {
					unifySeen.insert(ref.objectId);
					brushesToUnify.push_back(ref.objectId);
				}
			}
			break;
		case LevelHealthIssueKind::InvertedSectorHeight:
			for (const QString& selector : issue.selectors) {
				LevelMapSelectionRef ref;
				if (parseSelectorRef(selector, &ref) && ref.kind == LevelMapSelectionKind::DoomSector && !sectorHeightSeen.contains(ref.objectId)) {
					sectorHeightSeen.insert(ref.objectId);
					sectorsToFixHeight.push_back(ref.objectId);
				}
			}
			break;
		case LevelHealthIssueKind::MissingWallTexture:
			for (const QString& targetId : issue.materialTargets) {
				LevelMaterialTarget target;
				if (parseLevelMaterialTarget(targetId, &target, nullptr) && !doomTextureSeen.contains(target)) {
					doomTextureSeen.insert(target);
					doomTexturesToFill.push_back(target);
				}
			}
			break;
		case LevelHealthIssueKind::RedundantPlanes:
			for (const QString& selector : issue.selectors) {
				LevelMapSelectionRef ref;
				if (parseSelectorRef(selector, &ref) && ref.kind == LevelMapSelectionKind::QuakeBrush && !pruneSeen.contains(ref.objectId)) {
					pruneSeen.insert(ref.objectId);
					brushesToPrune.push_back(ref.objectId);
				}
			}
			break;
		case LevelHealthIssueKind::LinedefFlagMismatch:
			for (const QString& selector : issue.selectors) {
				LevelMapSelectionRef ref;
				if (parseSelectorRef(selector, &ref) && ref.kind == LevelMapSelectionKind::DoomLinedef && !linedefFlagSeen.contains(ref.objectId)) {
					linedefFlagSeen.insert(ref.objectId);
					linedefsToFixFlag.push_back(ref.objectId);
				}
			}
			break;
		case LevelHealthIssueKind::OutsideSoftBounds:
		case LevelHealthIssueKind::UnclosedSector:
			break;
		}
	}

	if (toDelete.isEmpty() && groupsToRemove.isEmpty() && toRound.isEmpty() && facesToReset.isEmpty() && brushesToUnify.isEmpty()
		&& sectorsToFixHeight.isEmpty() && doomTexturesToFill.isEmpty() && brushesToPrune.isEmpty() && linedefsToFixFlag.isEmpty()) {
		if (error) {
			*error = Text::tr("None of the requested health issues have an automatic fix.");
		}
		return false;
	}

	const auto originalSelection = document->selection;
	LevelHealthRepairReport result;
	QString lastFailure;
	{
		detail::LevelMapHistoryScope history(*document);
		const int undoStart = static_cast<int>(document->undoStack.size());

	// 0. Prune duplicate or fully clipped-away brush planes (ID-preserving).
	if (!brushesToPrune.isEmpty() && isQuakeFamily(*document)) {
		QHash<int, const LevelMapBrush*> brushById;
		brushById.reserve(document->brushes.size());
		for (const LevelMapBrush& brush : std::as_const(document->brushes)) {
			brushById.insert(brush.id, &brush);
		}
		QMap<int, LevelMapBrush> prunedMap;
		for (int brushId : std::as_const(brushesToPrune)) {
			if (deleteSeen.contains(QStringLiteral("brush:%1").arg(brushId))) {
				continue;
			}
			const LevelMapBrush* brush = brushById.value(brushId, nullptr);
			if (!brush) {
				continue;
			}
			const MapBrushGeometry geom = solveBrushGeometry(brush->faces, brush->id, brush->entityId);
			if (!geom.solved) {
				continue;
			}
			struct PlaneEntry {
				LevelMapVec3 normal;
				double distance = 0.0;
			};
			QVector<PlaneEntry> keptPlanes;
			keptPlanes.reserve(brush->faces.size());
			LevelMapBrush pruned = *brush;
			pruned.faces.clear();
			pruned.faces.reserve(brush->faces.size());
			for (int fi = 0; fi < brush->faces.size(); ++fi) {
				if (fi < geom.faces.size() && geom.faces.at(fi).points.size() < 3) {
					continue;
				}
				LevelMapVec3 normal;
				double distance = 0.0;
				bool dup = false;
				if (facePlaneNormalDistance(brush->faces.at(fi), &normal, &distance)) {
					for (const PlaneEntry& prior : keptPlanes) {
						if (dotVec(prior.normal, normal) > 0.99999 && std::abs(prior.distance - distance) < 0.05) {
							dup = true;
							break;
						}
					}
					if (!dup) {
						keptPlanes.push_back({normal, distance});
					}
				}
				if (!dup) {
					pruned.faces.push_back(brush->faces.at(fi));
				}
			}
			if (pruned.faces.size() >= 4 && pruned.faces.size() < brush->faces.size()) {
				pruned.faceCount = static_cast<int>(pruned.faces.size());
				prunedMap.insert(brushId, std::move(pruned));
			}
		}
		if (!prunedMap.isEmpty()) {
			const QString pruneDesc = Text::tr("Prune redundant planes on %n brush(es)", nullptr, static_cast<int>(prunedMap.size()));
			QString stepError;
			if (pruneLevelMapBrushPlanes(document, prunedMap, pruneDesc, &stepError)) {
				const int count = static_cast<int>(prunedMap.size());
				result.prunedBrushes += count;
				result.fixedIssues += count;
				result.summaryLines << Text::tr("Pruned redundant planes on %n brush(es).", nullptr, count);
			} else if (prunedMap.size() > 1) {
				// Retry individually so one locked or shared-line brush does not block the rest.
				int count = 0;
				for (auto it = prunedMap.cbegin(); it != prunedMap.cend(); ++it) {
					QString itemError;
					if (pruneLevelMapBrushPlanes(document, {{it.key(), it.value()}},
							Text::tr("Prune redundant planes on brush %1").arg(it.key()), &itemError)) {
						++count;
					} else if (!itemError.isEmpty()) {
						lastFailure = itemError;
						result.skipped << itemError;
					}
				}
				if (count > 0) {
					result.prunedBrushes += count;
					result.fixedIssues += count;
					result.summaryLines << Text::tr("Pruned redundant planes on %n brush(es).", nullptr, count);
				}
			} else if (!stepError.isEmpty()) {
				lastFailure = stepError;
				result.skipped << stepError;
			}
		}
	}

	// 1. Round off-grid vertices/control points onto the grid (ID-preserving).
	QVector<LevelMapSelectionRef> liveRound;
	for (const LevelMapSelectionRef& ref : std::as_const(toRound)) {
		if (!deleteSeen.contains(levelMapSelectionRefId(ref)) && selectionRefExists(*document, ref)) {
			liveRound.push_back(ref);
		}
	}
	if (!liveRound.isEmpty() && options.gridSize > 0.0) {
		setLevelMapSelection(document, liveRound);
		LevelMapGridRoundRequest roundRequest;
		roundRequest.grid = options.gridSize;
		LevelMapGridRoundReport roundReport;
		QString stepError;
		if (roundLevelMapSelectionToGrid(document, roundRequest, &roundReport, &stepError)) {
			const int rounded = roundReport.brushes + roundReport.patches + roundReport.entities;
			if (rounded > 0) {
				result.roundedObjects += rounded;
				result.fixedIssues += rounded;
				result.summaryLines << Text::tr("Rounded %n object(s) onto the %1-unit grid.", nullptr, rounded).arg(options.gridSize, 0, 'g', 6);
			}
			result.skipped += roundReport.skipped;
		} else {
			lastFailure = stepError;
			result.skipped << stepError;
		}
	}

	// 2. Reset broken texture axes/matrices (ID-preserving).
	QVector<LevelSurfaceFace> liveFaces;
	for (const LevelSurfaceFace& face : std::as_const(facesToReset)) {
		if (deleteSeen.contains(QStringLiteral("brush:%1").arg(face.brushId))) {
			continue;
		}
		const auto it = std::find_if(document->brushes.cbegin(), document->brushes.cend(), [&](const auto& b) { return b.id == face.brushId; });
		if (it != document->brushes.cend() && face.faceIndex >= 0 && face.faceIndex < it->faces.size()) {
			liveFaces.push_back(face);
		}
	}
	if (!liveFaces.isEmpty()) {
		const double defaultScale = levelSurfaceDefaultScale(*document);
		LevelSurfaceRequest surfaceRequest;
		surfaceRequest.operation = LevelSurfaceOperation::Reset;
		surfaceRequest.x = defaultScale;
		surfaceRequest.y = defaultScale;
		LevelSurfaceEditPlan plan;
		QString stepError;
		if (prepareLevelSurfaceEdit(*document, liveFaces, surfaceRequest, {}, &plan, &stepError) && plan.faceCount() > 0
			&& commitLevelSurfaceEdit(document, plan, &stepError)) {
			result.resetFaces += plan.faceCount();
			result.fixedIssues += plan.brushCount();
			result.summaryLines << Text::tr("Reset texture alignment on %n face(s).", nullptr, plan.faceCount());
		} else if (!stepError.isEmpty()) {
			lastFailure = stepError;
			result.skipped << stepError;
		}
	}

	// 3. Unify mixed brush content flags to the majority face mask (ID-preserving on face-flag maps).
	int unifiedBrushes = 0;
	for (int brushId : std::as_const(brushesToUnify)) {
		if (deleteSeen.contains(QStringLiteral("brush:%1").arg(brushId))) {
			continue;
		}
		const auto it = std::find_if(document->brushes.cbegin(), document->brushes.cend(), [&](const auto& b) { return b.id == brushId; });
		if (it == document->brushes.cend() || it->faces.size() < 2) {
			continue;
		}
		QMap<quint32, int> counts;
		for (const LevelMapBrushFace& face : it->faces) {
			counts[static_cast<quint32>(face.contentFlags)] += 1;
		}
		quint32 targetMask = static_cast<quint32>(it->faces.first().contentFlags);
		int bestCount = counts.value(targetMask, 0);
		for (auto c = counts.cbegin(); c != counts.cend(); ++c) {
			if (c.value() > bestCount) {
				bestCount = c.value();
				targetMask = c.key();
			}
		}
		bool brushChanged = false;
		const bool targetDetail = (targetMask & kLevelFaceDetailContent) != 0;
		bool detailMixed = false;
		for (const LevelMapBrushFace& face : it->faces) {
			if (((static_cast<quint32>(face.contentFlags) & kLevelFaceDetailContent) != 0) != targetDetail) {
				detailMixed = true;
				break;
			}
		}
		if (detailMixed) {
			setLevelMapSelection(document, {{LevelMapSelectionKind::QuakeBrush, brushId}});
			int changedDetail = 0;
			QString stepError;
			if (setLevelMapSelectionDetail(document, targetDetail, &changedDetail, &stepError)) {
				brushChanged |= changedDetail > 0;
			} else {
				lastFailure = stepError;
				result.skipped << stepError;
			}
		}
		const auto refreshed = std::find_if(document->brushes.cbegin(), document->brushes.cend(), [&](const auto& b) { return b.id == brushId; });
		if (refreshed != document->brushes.cend()) {
			const quint32 nonDetailTarget = targetMask & ~kLevelFaceDetailContent;
			QVector<LevelSurfaceFace> brushFaces;
			quint32 anyOther = 0;
			for (int faceIndex = 0; faceIndex < refreshed->faces.size(); ++faceIndex) {
				const quint32 mask = static_cast<quint32>(refreshed->faces.at(faceIndex).contentFlags) & ~kLevelFaceDetailContent;
				anyOther |= mask;
				brushFaces.push_back({brushId, faceIndex});
			}
			LevelFaceFlagsEdit flagEdit;
			flagEdit.setContent = nonDetailTarget;
			flagEdit.clearContent = anyOther & ~nonDetailTarget;
			if (flagEdit.changesSomething()) {
				LevelFaceFlagsReport flagReport;
				QString stepError;
				if (setLevelMapFaceFlags(document, brushFaces, flagEdit, &flagReport, &stepError)) {
					brushChanged |= flagReport.changedFaces > 0;
				} else if (!stepError.isEmpty()) {
					lastFailure = stepError;
					result.skipped << stepError;
				}
			}
		}
		if (brushChanged) {
			++unifiedBrushes;
			++result.fixedIssues;
		}
	}
	if (unifiedBrushes > 0) {
		result.unifiedBrushes = unifiedBrushes;
		result.summaryLines << Text::tr("Unified content flags on %n brush(es).", nullptr, unifiedBrushes);
	}

	// 3b. Repair inverted Doom/Hexen/UDMF sector heights (ID-preserving).
	if (!sectorsToFixHeight.isEmpty() && document->format == LevelMapFormat::DoomWad) {
		if (document->doomFormat == LevelMapDoomFormat::Udmf && document->doomUdmf) {
			QVector<LevelUdmfPropertyEdit> edits;
			for (int sectorId : std::as_const(sectorsToFixHeight)) {
				const auto it = std::find_if(document->doomSectors.cbegin(), document->doomSectors.cend(),
					[&](const auto& s) { return s.id == sectorId; });
				if (it != document->doomSectors.cend() && it->floorHeight > it->ceilingHeight) {
					edits.push_back({QStringLiteral("sector:%1").arg(sectorId), QStringLiteral("heightceiling"),
						QString::number(it->floorHeight), false});
				}
			}
			if (!edits.isEmpty()) {
				QString stepError;
				if (editLevelMapUdmfProperties(document, edits, &stepError)) {
					result.repairedSectors += static_cast<int>(edits.size());
					result.fixedIssues += static_cast<int>(edits.size());
					result.summaryLines << Text::tr("Fixed inverted heights on %n sector(s).", nullptr, static_cast<int>(edits.size()));
				} else if (!stepError.isEmpty()) {
					lastFailure = stepError;
					result.skipped << stepError;
				}
			}
		} else {
			int repairedSectors = 0;
			for (int sectorId : std::as_const(sectorsToFixHeight)) {
				if (deleteSeen.contains(QStringLiteral("sector:%1").arg(sectorId))) {
					continue;
				}
				const auto it = std::find_if(document->doomSectors.cbegin(), document->doomSectors.cend(),
					[&](const auto& s) { return s.id == sectorId; });
				if (it == document->doomSectors.cend() || it->floorHeight <= it->ceilingHeight) {
					continue;
				}
				QString stepError;
				if (setLevelMapSectorProperty(document, sectorId, QStringLiteral("ceilingheight"), QString::number(it->floorHeight), &stepError)) {
					++repairedSectors;
					++result.fixedIssues;
				} else if (!stepError.isEmpty()) {
					lastFailure = stepError;
					result.skipped << stepError;
				}
			}
			if (repairedSectors > 0) {
				result.repairedSectors += repairedSectors;
				result.summaryLines << Text::tr("Fixed inverted heights on %n sector(s).", nullptr, repairedSectors);
			}
		}
	}

	// 3c. Fill missing Doom/Hexen/UDMF wall textures using the shared material-paint service (ID-preserving).
	if (!doomTexturesToFill.isEmpty() && document->format == LevelMapFormat::DoomWad) {
		const QString fillTexture = preferredDoomWallTexture(*document);
		LevelMaterialPaintPlan paintPlan;
		QString stepError;
		if (prepareLevelMaterialPaint(*document, doomTexturesToFill, fillTexture, &paintPlan, &stepError)
			&& paintPlan.changedCount() > 0 && commitLevelMaterialPaint(document, paintPlan, &stepError)) {
			result.repairedTextures += paintPlan.changedCount();
			result.fixedIssues += paintPlan.changedCount();
			result.summaryLines << Text::tr("Filled %n missing wall texture(s) with %1.", nullptr, paintPlan.changedCount()).arg(fillTexture);
		} else if (!stepError.isEmpty()) {
			lastFailure = stepError;
			result.skipped << stepError;
		}
	}

	// 3d. Fix Doom/Hexen/UDMF two-sided linedef flag mismatches (ID-preserving).
	if (!linedefsToFixFlag.isEmpty() && document->format == LevelMapFormat::DoomWad) {
		QHash<int, const LevelMapDoomLinedef*> linedefById;
		linedefById.reserve(document->doomLinedefs.size());
		for (const LevelMapDoomLinedef& line : std::as_const(document->doomLinedefs)) {
			linedefById.insert(line.id, &line);
		}
		constexpr int kTwoSidedFlag = 0x0004;
		if (document->doomFormat == LevelMapDoomFormat::Udmf) {
			QVector<LevelUdmfPropertyEdit> edits;
			for (int linedefId : std::as_const(linedefsToFixFlag)) {
				if (deleteSeen.contains(QStringLiteral("linedef:%1").arg(linedefId))) {
					continue;
				}
				const LevelMapDoomLinedef* line = linedefById.value(linedefId, nullptr);
				if (!line) {
					continue;
				}
				const bool hasBack = line->backSidedef >= 0;
				const bool flagged = (line->flags & kTwoSidedFlag) != 0;
				if (flagged != hasBack) {
					edits.push_back({QStringLiteral("linedef:%1").arg(linedefId), QStringLiteral("twosided"),
						hasBack ? QStringLiteral("true") : QStringLiteral("false"), false});
				}
			}
			if (!edits.isEmpty()) {
				QString stepError;
				if (editLevelMapUdmfProperties(document, edits, &stepError)) {
					result.repairedLinedefs += static_cast<int>(edits.size());
					result.fixedIssues += static_cast<int>(edits.size());
					result.summaryLines << Text::tr("Fixed two-sided flags on %n linedef(s).", nullptr, static_cast<int>(edits.size()));
				} else if (!stepError.isEmpty()) {
					lastFailure = stepError;
					result.skipped << stepError;
				}
			}
		} else {
			int repairedLines = 0;
			for (int linedefId : std::as_const(linedefsToFixFlag)) {
				if (deleteSeen.contains(QStringLiteral("linedef:%1").arg(linedefId))) {
					continue;
				}
				const LevelMapDoomLinedef* line = linedefById.value(linedefId, nullptr);
				if (!line) {
					continue;
				}
				const bool hasBack = line->backSidedef >= 0;
				const bool flagged = (line->flags & kTwoSidedFlag) != 0;
				if (flagged == hasBack) {
					continue;
				}
				const int updatedFlags = hasBack ? (line->flags | kTwoSidedFlag) : (line->flags & ~kTwoSidedFlag);
				QString stepError;
				if (setLevelMapLinedefProperty(document, linedefId, QStringLiteral("flags"), QString::number(updatedFlags), &stepError)) {
					++repairedLines;
					++result.fixedIssues;
				} else if (!stepError.isEmpty()) {
					lastFailure = stepError;
					result.skipped << stepError;
				}
			}
			if (repairedLines > 0) {
				result.repairedLinedefs += repairedLines;
				result.summaryLines << Text::tr("Fixed two-sided flags on %n linedef(s).", nullptr, repairedLines);
			}
		}
	}

	// 4. Delete duplicate/micro brushes, empty entities, and binary Doom/Hexen
	// degenerate linedefs/unused geometry last so ID renumbering never shifts
	// targets of earlier in-place repairs.
	QVector<LevelMapSelectionRef> liveDeletes;
	for (const LevelMapSelectionRef& ref : std::as_const(toDelete)) {
		if (selectionRefExists(*document, ref)) {
			liveDeletes.push_back(ref);
		}
	}
	if (!liveDeletes.isEmpty()) {
		QString stepError;
		if (deleteLevelMapObjects(document, liveDeletes, &stepError)) {
			result.deletedObjects += static_cast<int>(liveDeletes.size());
			result.fixedIssues += static_cast<int>(liveDeletes.size());
			result.summaryLines << Text::tr("Deleted %n broken or duplicate object(s).", nullptr, static_cast<int>(liveDeletes.size()));
		} else {
			lastFailure = stepError;
			result.skipped << stepError;
		}
	}

	// 5. Remove empty groups (deepest first; addressed by stable UUID).
	std::sort(groupsToRemove.begin(), groupsToRemove.end(), [&](const QString& a, const QString& b) {
		return sceneGroupDepth(document->scene, a) > sceneGroupDepth(document->scene, b);
	});
	int removedGroups = 0;
	for (const QString& groupId : std::as_const(groupsToRemove)) {
		if (!levelSceneNode(document->scene, groupId)) {
			continue;
		}
		QString stepError;
		if (removeLevelSceneNode(document, groupId, &stepError)) {
			++removedGroups;
			++result.fixedIssues;
		} else {
			lastFailure = stepError;
			result.skipped << stepError;
		}
	}
	if (removedGroups > 0) {
		result.removedGroups = removedGroups;
		result.summaryLines << Text::tr("Removed %n empty group(s).", nullptr, removedGroups);
	}

	// Restore selection only when object IDs did not shift due to deletions.
	if (result.deletedObjects == 0) {
		QVector<LevelMapSelectionRef> restoredSelection;
		for (const LevelMapSelectionRef& ref : originalSelection) {
			if (selectionRefExists(*document, ref)) {
				restoredSelection.push_back(ref);
			}
		}
		setLevelMapSelection(document, restoredSelection);
	} else {
		clearLevelMapSelection(document);
	}

	const int stepsAdded = static_cast<int>(document->undoStack.size()) - undoStart;
	if (stepsAdded > 1) {
		const QString desc = Text::tr("Repair %n map health issue(s)", nullptr, std::max(1, result.fixedIssues));
		const QString undoDesc = Text::tr("Undo map health repair");
		QString collapseError;
		collapseLevelMapUndoSteps(document, stepsAdded, desc, undoDesc, &collapseError);
	} else if (stepsAdded == 1 && !document->undoStack.isEmpty()) {
		document->undoStack.last().description = Text::tr("Repair %n map health issue(s)", nullptr, std::max(1, result.fixedIssues));
		document->undoStack.last().undoDescription = Text::tr("Undo map health repair");
	}
	}

	if (report) {
		*report = result;
	}
	if (!result.changed()) {
		if (error) {
			*error = !lastFailure.isEmpty() ? lastFailure : Text::tr("No health issues were changed.");
		}
		return false;
	}
	return true;
}

QJsonObject levelHealthReportJson(const LevelHealthReport& report)
{
	QJsonArray issues;
	for (const LevelHealthIssue& issue : report.issues) {
		QJsonArray faces;
		for (int face : issue.faceIndices) {
			faces.append(face);
		}
		QJsonObject row;
		row.insert(QStringLiteral("id"), issue.id);
		row.insert(QStringLiteral("kind"), issue.kindId);
		row.insert(QStringLiteral("severity"), severityId(issue.severity));
		row.insert(QStringLiteral("title"), issue.title);
		row.insert(QStringLiteral("message"), issue.message);
		row.insert(QStringLiteral("selectors"), QJsonArray::fromStringList(issue.selectors));
		if (!faces.isEmpty()) {
			row.insert(QStringLiteral("faceIndices"), faces);
		}
		if (!issue.materialTargets.isEmpty()) {
			row.insert(QStringLiteral("materialTargets"), QJsonArray::fromStringList(issue.materialTargets));
		}
		row.insert(QStringLiteral("fixable"), issue.fixable);
		row.insert(QStringLiteral("ignored"), issue.ignored);
		if (!issue.fixLabel.isEmpty()) {
			row.insert(QStringLiteral("fixLabel"), issue.fixLabel);
		}
		issues.append(row);
	}
	QJsonObject object;
	object.insert(QStringLiteral("issueCount"), static_cast<int>(report.issues.size()));
	object.insert(QStringLiteral("errorCount"), report.errorCount);
	object.insert(QStringLiteral("warningCount"), report.warningCount);
	object.insert(QStringLiteral("infoCount"), report.infoCount);
	object.insert(QStringLiteral("fixableCount"), report.fixableCount);
	object.insert(QStringLiteral("ignoredCount"), report.ignoredCount);
	object.insert(QStringLiteral("issues"), issues);
	return object;
}

QStringList levelHealthReportLines(const LevelHealthReport& report)
{
	QStringList lines;
	if (report.issues.isEmpty()) {
		lines << Text::tr("No geometric or structural health issues found.");
		return lines;
	}
	lines << Text::tr("Health checks: %n issue(s) (%1 fixable, %2 ignored).", nullptr, static_cast<int>(report.issues.size()))
				 .arg(report.fixableCount)
				 .arg(report.ignoredCount);
	for (const LevelHealthIssue& issue : report.issues) {
		const QString tag = issue.ignored ? Text::tr(" [ignored]") : (issue.fixable ? Text::tr(" [fixable]") : QString());
		lines << QStringLiteral("  [%1] %2: %3%4").arg(severityId(issue.severity), issue.kindId, issue.message, tag);
	}
	return lines;
}

QJsonObject levelHealthRepairReportJson(const LevelHealthRepairReport& report)
{
	QJsonObject object;
	object.insert(QStringLiteral("changed"), report.changed());
	object.insert(QStringLiteral("fixedIssues"), report.fixedIssues);
	object.insert(QStringLiteral("deletedObjects"), report.deletedObjects);
	object.insert(QStringLiteral("prunedBrushes"), report.prunedBrushes);
	object.insert(QStringLiteral("roundedObjects"), report.roundedObjects);
	object.insert(QStringLiteral("resetFaces"), report.resetFaces);
	object.insert(QStringLiteral("unifiedBrushes"), report.unifiedBrushes);
	object.insert(QStringLiteral("removedGroups"), report.removedGroups);
	object.insert(QStringLiteral("repairedSectors"), report.repairedSectors);
	object.insert(QStringLiteral("repairedTextures"), report.repairedTextures);
	object.insert(QStringLiteral("repairedLinedefs"), report.repairedLinedefs);
	object.insert(QStringLiteral("summaryLines"), QJsonArray::fromStringList(report.summaryLines));
	object.insert(QStringLiteral("skipped"), QJsonArray::fromStringList(report.skipped));
	return object;
}

} // namespace slopstudio
