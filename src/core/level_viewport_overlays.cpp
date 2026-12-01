#include "core/level_viewport_overlays.h"

#include "core/level_entity_colour.h"
#include "core/level_idtech4.h"

#include <QCoreApplication>
#include <QRegularExpression>
#include <QStringList>

#include <algorithm>
#include <cmath>

namespace slopstudio {

namespace {

struct Text {
	Q_DECLARE_TR_FUNCTIONS(SlopStudioLevelViewportOverlays)
};

constexpr double kPi = 3.14159265358979323846;

const LevelMapProperty* findProperty(const LevelMapEntity& entity, const char* key)
{
	for (const LevelMapProperty& property : entity.properties) {
		if (property.key.compare(QLatin1String(key), Qt::CaseInsensitive) == 0) {
			return &property;
		}
	}
	return nullptr;
}

bool normalizeVec(double x, double y, double z, LevelMapVec3* out)
{
	const double len = std::sqrt(x * x + y * y + z * z);
	if (!std::isfinite(len) || len < 1e-6) {
		return false;
	}
	*out = {x / len, y / len, z / len, true};
	return true;
}

bool parsePitchYawRoll(const QString& text, LevelMapVec3* forward)
{
	const QStringList parts = text.trimmed().split(QRegularExpression(QStringLiteral(R"(\s+)")), Qt::SkipEmptyParts);
	if (parts.size() < 2) {
		return false;
	}
	bool okPitch = false;
	bool okYaw = false;
	const double pitchDeg = parts.at(0).toDouble(&okPitch);
	const double yawDeg = parts.at(1).toDouble(&okYaw);
	if (!okPitch || !okYaw || !std::isfinite(pitchDeg) || !std::isfinite(yawDeg)) {
		return false;
	}
	const double pitch = pitchDeg * kPi / 180.0;
	const double yaw = yawDeg * kPi / 180.0;
	const double cp = std::cos(pitch);
	const double sp = std::sin(pitch);
	const double cy = std::cos(yaw);
	const double sy = std::sin(yaw);
	// Quake / idTech convention: positive pitch tilts downward (-Z).
	return normalizeVec(cp * cy, cp * sy, -sp, forward);
}

bool isDefaultDirectionalClass(const QString& className)
{
	const QString lower = className.trimmed().toLower();
	return lower.startsWith(QLatin1String("info_player_"))
		|| lower.startsWith(QLatin1String("monster_"))
		|| lower.startsWith(QLatin1String("team_ctf_"))
		|| lower == QLatin1String("info_teleport_destination")
		|| lower == QLatin1String("misc_teleporter_dest")
		|| lower == QLatin1String("target_teleporter")
		|| lower == QLatin1String("info_intermission")
		|| lower == QLatin1String("light_spot");
}

} // namespace

LevelEntityHeading levelMapEntityHeading(const LevelMapEntity& entity)
{
	LevelEntityHeading result;
	if (!entity.origin.valid || entity.className.compare(QStringLiteral("worldspawn"), Qt::CaseInsensitive) == 0) {
		return result;
	}

	// 1. idTech4 explicit 3x3 rotation matrix: first row is forward (+X).
	if (const LevelMapProperty* rotation = findProperty(entity, "rotation")) {
		const QStringList parts = rotation->value.trimmed().split(QRegularExpression(QStringLiteral(R"(\s+)")), Qt::SkipEmptyParts);
		if (parts.size() >= 3) {
			bool ok0 = false, ok1 = false, ok2 = false;
			const double x = parts.at(0).toDouble(&ok0);
			const double y = parts.at(1).toDouble(&ok1);
			const double z = parts.at(2).toDouble(&ok2);
			if (ok0 && ok1 && ok2 && normalizeVec(x, y, z, &result.forward)) {
				result.valid = true;
				result.explicitKey = true;
				return result;
			}
		}
	}

	// 2. angles or mangle ("pitch yaw roll").
	for (const char* key : {"angles", "mangle"}) {
		if (const LevelMapProperty* prop = findProperty(entity, key)) {
			if (parsePitchYawRoll(prop->value, &result.forward)) {
				result.valid = true;
				result.explicitKey = true;
				return result;
			}
		}
	}

	// 3. Scalar angle key (-1 = up, -2 = down, else yaw in degrees).
	if (const LevelMapProperty* angle = findProperty(entity, "angle")) {
		bool ok = false;
		const double deg = angle->value.trimmed().toDouble(&ok);
		if (ok && std::isfinite(deg)) {
			result.valid = true;
			result.explicitKey = true;
			if (std::abs(deg + 1.0) < 1e-3) {
				result.forward = {0.0, 0.0, 1.0, true};
			} else if (std::abs(deg + 2.0) < 1e-3) {
				result.forward = {0.0, 0.0, -1.0, true};
			} else {
				const double rad = deg * kPi / 180.0;
				result.forward = {std::cos(rad), std::sin(rad), 0.0, true};
			}
			return result;
		}
	}

	// 4. Default engine heading (+X / East) for directional spawn & monster classes.
	if (isDefaultDirectionalClass(entity.className)) {
		result.valid = true;
		result.explicitKey = false;
		result.forward = {1.0, 0.0, 0.0, true};
	}
	return result;
}

LevelEntityLightRadius levelMapEntityLightRadius(const LevelMapEntity& entity)
{
	LevelEntityLightRadius result;
	if (!entity.origin.valid || entity.className.compare(QStringLiteral("worldspawn"), Qt::CaseInsensitive) == 0) {
		return result;
	}
	// idTech4 box/projected lights are drawn by levelMapIdTech4LightVolume().
	if (findProperty(entity, "light_radius") || findProperty(entity, "light_target")) {
		return result;
	}

	const QString lowerClass = entity.className.trimmed().toLower();
	const bool isLightClass = lowerClass == QLatin1String("light") || lowerClass.startsWith(QLatin1String("light_"));
	if (lowerClass == QLatin1String("light_environment")) {
		return result;
	}

	double radius = 0.0;
	bool hasExplicitLight = false;
	if (const LevelMapProperty* lightProp = findProperty(entity, "light")) {
		const QString first = lightProp->value.trimmed().section(QRegularExpression(QStringLiteral(R"(\s+)")), 0, 0);
		bool ok = false;
		const double val = first.toDouble(&ok);
		if (ok && std::isfinite(val) && val > 0.0) {
			radius = val;
			hasExplicitLight = true;
		}
	} else if (const LevelMapProperty* hlLight = findProperty(entity, "_light")) {
		const QStringList parts = hlLight->value.trimmed().split(QRegularExpression(QStringLiteral(R"(\s+)")), Qt::SkipEmptyParts);
		if (parts.size() >= 4) {
			bool ok = false;
			const double val = parts.at(3).toDouble(&ok);
			if (ok && std::isfinite(val) && val > 0.0) {
				radius = val;
				hasExplicitLight = true;
			}
		} else if (!parts.isEmpty()) {
			bool ok = false;
			const double val = parts.at(0).toDouble(&ok);
			if (ok && std::isfinite(val) && val > 0.0) {
				radius = val;
				hasExplicitLight = true;
			}
		}
	}

	if (!hasExplicitLight) {
		if (!isLightClass) {
			return result;
		}
		radius = 300.0;
	}

	result.valid = true;
	result.origin = entity.origin;
	result.radius = std::clamp(radius, 8.0, 8192.0);

	for (const char* colorKey : {"_color", "color"}) {
		if (const LevelMapProperty* prop = findProperty(entity, colorKey)) {
			LevelEntityColour parsed;
			if (parseLevelEntityColour(prop->value, &parsed)) {
				result.color = parsed.color();
				break;
			}
		}
	}
	return result;
}

QVector<std::array<LevelMapVec3, 2>> levelLightRadiusSphereSegments(const LevelMapVec3& origin, double radius, int segments)
{
	QVector<std::array<LevelMapVec3, 2>> out;
	if (!origin.valid || !std::isfinite(radius) || radius <= 0.0) {
		return out;
	}
	const int steps = std::clamp(segments, 8, 64);
	out.reserve(steps * 3);
	const auto addRing = [&](int axisA, int axisB) {
		auto pointAt = [&](int idx) -> LevelMapVec3 {
			const double angle = (2.0 * kPi * static_cast<double>(idx % steps)) / static_cast<double>(steps);
			const double ca = std::cos(angle) * radius;
			const double sb = std::sin(angle) * radius;
			double coords[3] = {origin.x, origin.y, origin.z};
			coords[axisA] += ca;
			coords[axisB] += sb;
			return {coords[0], coords[1], coords[2], true};
		};
		for (int i = 0; i < steps; ++i) {
			out.push_back({pointAt(i), pointAt(i + 1)});
		}
	};
	addRing(0, 1); // XY
	addRing(0, 2); // XZ
	addRing(1, 2); // YZ
	return out;
}

LevelSoftBoundsOverlay levelMapSoftBoundsOverlay(const LevelMapDocument& document)
{
	LevelSoftBoundsOverlay result;
	const LevelMapSoftBounds bounds = levelMapSoftBounds(document);
	result.bounds = bounds;
	if (!bounds.valid) {
		return result;
	}
	result.valid = true;
	result.outsideCount = static_cast<int>(levelMapObjectsOutsideBounds(document, bounds.mins, bounds.maxs).size());

	const double x0 = bounds.mins.x, y0 = bounds.mins.y, z0 = bounds.mins.z;
	const double x1 = bounds.maxs.x, y1 = bounds.maxs.y, z1 = bounds.maxs.z;
	const LevelMapVec3 c[8] = {
		{x0, y0, z0, true},
		{x1, y0, z0, true},
		{x1, y1, z0, true},
		{x0, y1, z0, true},
		{x0, y0, z1, true},
		{x1, y0, z1, true},
		{x1, y1, z1, true},
		{x0, y1, z1, true},
	};
	static constexpr int kEdges[12][2] = {
		{0, 1}, {1, 2}, {2, 3}, {3, 0},
		{4, 5}, {5, 6}, {6, 7}, {7, 4},
		{0, 4}, {1, 5}, {2, 6}, {3, 7},
	};
	result.edges.reserve(12);
	for (const auto& e : kEdges) {
		result.edges.push_back({c[e[0]], c[e[1]]});
	}
	return result;
}

QString levelMapEntityViewportLabel(const LevelMapEntity& entity)
{
	const QString cls = entity.className.trimmed();
	if (cls.isEmpty()) {
		return {};
	}
	auto shorten = [](QString text) {
		text = text.trimmed();
		if (text.size() > 24) {
			text = text.left(23) + QChar(0x2026);
		}
		return text;
	};
	if (const LevelMapProperty* name = findProperty(entity, "targetname")) {
		if (!name->value.trimmed().isEmpty()) {
			return QStringLiteral("%1 (%2)").arg(cls, shorten(name->value));
		}
	}
	if (const LevelMapProperty* id4Name = findProperty(entity, "name")) {
		const QString trimmed = id4Name->value.trimmed();
		if (!trimmed.isEmpty() && trimmed.compare(cls, Qt::CaseInsensitive) != 0) {
			return QStringLiteral("%1 (%2)").arg(cls, shorten(trimmed));
		}
	}
	if (cls.compare(QStringLiteral("light"), Qt::CaseInsensitive) == 0 || cls.startsWith(QLatin1String("light_"), Qt::CaseInsensitive)) {
		if (const LevelMapProperty* light = findProperty(entity, "light")) {
			const QString intensity = light->value.trimmed().section(QRegularExpression(QStringLiteral(R"(\s+)")), 0, 0);
			if (!intensity.isEmpty()) {
				return QStringLiteral("%1 (%2)").arg(cls, intensity);
			}
		}
	}
	return cls;
}

LevelVisibilityBreakdown levelMapVisibilityBreakdown(const QSet<QString>& regionHidden, const QSet<QString>& layerGroupHidden,
	const QSet<QString>& filterHidden, const QSet<QString>& manualHidden)
{
	LevelVisibilityBreakdown breakdown;
	QSet<QString> claimed;
	for (const QString& id : regionHidden) {
		if (!claimed.contains(id)) {
			claimed.insert(id);
			++breakdown.regionHidden;
		}
	}
	for (const QString& id : layerGroupHidden) {
		if (!claimed.contains(id)) {
			claimed.insert(id);
			++breakdown.layerGroupHidden;
		}
	}
	for (const QString& id : filterHidden) {
		if (!claimed.contains(id)) {
			claimed.insert(id);
			++breakdown.filterHidden;
		}
	}
	for (const QString& id : manualHidden) {
		if (!claimed.contains(id)) {
			claimed.insert(id);
			++breakdown.manualHidden;
		}
	}
	breakdown.totalHidden = static_cast<int>(claimed.size());
	return breakdown;
}

QString LevelVisibilityBreakdown::summaryText() const
{
	if (totalHidden <= 0) {
		return Text::tr("All objects visible (precedence: Region → Layers/Groups → Filters → Manual Hide).");
	}
	QStringList parts;
	if (regionHidden > 0) {
		parts << Text::tr("%n by Region", nullptr, regionHidden);
	}
	if (layerGroupHidden > 0) {
		parts << Text::tr("%n by Layers/Groups", nullptr, layerGroupHidden);
	}
	if (filterHidden > 0) {
		parts << Text::tr("%n by Filters", nullptr, filterHidden);
	}
	if (manualHidden > 0) {
		parts << Text::tr("%n manually hidden", nullptr, manualHidden);
	}
	return Text::tr("Hidden: %n object(s) (%1).", nullptr, totalHidden).arg(parts.join(QStringLiteral(" · ")));
}

} // namespace slopstudio
