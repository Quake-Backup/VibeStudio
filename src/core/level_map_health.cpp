#include "core/level_map_health.h"

#include "core/level_face_flags.h"
#include "core/level_grid_round.h"
#include "core/level_map_inspector.h"
#include "core/level_scene.h"
#include "core/level_surface.h"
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
	double volume6 = 0.0;
	for (const MapFacePolygon& face : geometry.faces) {
		if (face.points.size() < 3) {
			continue;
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
	default:
		return false;
	}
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
				struct PlaneEntry {
					LevelMapVec3 normal;
					double distance = 0.0;
				};
				QVector<PlaneEntry> planes;
				planes.reserve(brush.faces.size());
				for (int faceIndex = 0; faceIndex < brush.faces.size(); ++faceIndex) {
					if (faceIndex < geom->faces.size() && geom->faces.at(faceIndex).points.size() < 3) {
						++clippedAway;
					}
					LevelMapVec3 normal;
					double distance = 0.0;
					if (facePlaneNormalDistance(brush.faces.at(faceIndex), &normal, &distance)) {
						bool dup = false;
						for (const PlaneEntry& prior : planes) {
							if (dotVec(prior.normal, normal) > 0.99999 && std::abs(prior.distance - distance) < 0.05) {
								dup = true;
								break;
							}
						}
						if (dup) {
							++duplicatePlanes;
						} else {
							planes.push_back({normal, distance});
						}
					}
				}
				if (clippedAway > 0 || duplicatePlanes > 0) {
					LevelHealthIssue issue;
					issue.kind = LevelHealthIssueKind::RedundantPlanes;
					issue.severity = LevelMapIssueSeverity::Warning;
					issue.id = QStringLiteral("redundant-planes:%1").arg(selector);
					issue.title = Text::tr("Redundant planes on brush %1").arg(brush.id);
					issue.message = duplicatePlanes > 0
						? Text::tr("Brush %1 has %n duplicate or redundant plane(s).", nullptr, std::max(duplicatePlanes, clippedAway)).arg(brush.id)
						: Text::tr("Brush %1 has %n fully clipped-away face(s).", nullptr, clippedAway).arg(brush.id);
					issue.selectors = {selector};
					issue.fixable = false;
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

	if (kindAllowed(LevelHealthIssueKind::EmptyGroup)) {
		QSet<QString> parentsWithChildren;
		for (const LevelSceneNode& node : document.scene.nodes) {
			if (!node.parentId.isEmpty()) {
				parentsWithChildren.insert(node.parentId);
			}
		}
		for (const LevelSceneNode& node : document.scene.nodes) {
			if (node.kind != LevelSceneNodeKind::Group || parentsWithChildren.contains(node.id)) {
				continue;
			}
			if (levelSceneMembers(document, node.id, true).isEmpty()) {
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

	for (const LevelHealthIssue& issue : targets) {
		if (!issue.fixable) {
			continue;
		}
		switch (issue.kind) {
		case LevelHealthIssueKind::DuplicateBrush:
		case LevelHealthIssueKind::MicroBrush:
		case LevelHealthIssueKind::EmptyEntity:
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
		case LevelHealthIssueKind::RedundantPlanes:
		case LevelHealthIssueKind::OutsideSoftBounds:
			break;
		}
	}

	if (toDelete.isEmpty() && groupsToRemove.isEmpty() && toRound.isEmpty() && facesToReset.isEmpty() && brushesToUnify.isEmpty()) {
		if (error) {
			*error = Text::tr("None of the requested health issues have an automatic fix.");
		}
		return false;
	}

	const auto originalSelection = document->selection;
	const int undoStart = static_cast<int>(document->undoStack.size());
	LevelHealthRepairReport result;
	QString lastFailure;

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

	// 4. Delete duplicate/micro brushes and empty entities last so integer ID
	// renumbering never shifts targets of earlier in-place repairs.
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
	object.insert(QStringLiteral("roundedObjects"), report.roundedObjects);
	object.insert(QStringLiteral("resetFaces"), report.resetFaces);
	object.insert(QStringLiteral("unifiedBrushes"), report.unifiedBrushes);
	object.insert(QStringLiteral("removedGroups"), report.removedGroups);
	object.insert(QStringLiteral("summaryLines"), QJsonArray::fromStringList(report.summaryLines));
	object.insert(QStringLiteral("skipped"), QJsonArray::fromStringList(report.skipped));
	return object;
}

} // namespace slopstudio
