#include "core/level_model_placement.h"

#include "core/level_idtech4.h"
#include "core/package_archive.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QLocale>

#include <cmath>

namespace slopstudio
{
namespace
{
bool fail(QString *error, const QString &message)
{
	if (error)
		*error = message;
	return false;
}
// Numbers in map keys use the C locale and drop trailing zeros.
QString number(double value)
{
	return QString::number(value, 'g', 10);
}
} // namespace

QString chooseLevelModelEntityClass(const EntityDefinitionCatalogue *definitions)
{
	// misc_model is the class SlopMap3 (like q3map2) bakes models from, and the
	// one the Quake-family definitions most often declare.
	if (definitions)
	{
		for (const QString &candidate : {QStringLiteral("misc_model"), QStringLiteral("misc_gamemodel")})
		{
			if (definitions->classForName(candidate))
				return candidate;
		}
	}
	return QStringLiteral("misc_model");
}

QString chooseLevelModelEntityClass(const LevelMapDocument &document, const EntityDefinitionCatalogue *definitions)
{
	// Doom 3's static models are func_static entities with a model key.
	if (levelMapIsIdTech4(document))
		return QStringLiteral("func_static");
	return chooseLevelModelEntityClass(definitions);
}

QStringList levelModelPlacementSuffixes(const LevelMapDocument &document)
{
	// The static and MD5 loaders of RenderModelManager that SlopStudio also
	// previews.
	if (levelMapIsIdTech4(document))
		return {QStringLiteral("lwo"), QStringLiteral("ase"), QStringLiteral("md5mesh")};
	return levelModelPlacementSuffixes(document.format);
}

QStringList levelModelPlacementSuffixes(LevelMapFormat format)
{
	switch (format)
	{
	case LevelMapFormat::Quake3Map:
		// What q3map2's picomodel loader (and so SlopMap3) reads.
		return {QStringLiteral("md3"), QStringLiteral("ase"), QStringLiteral("mdc"), QStringLiteral("md2"),
				QStringLiteral("obj"), QStringLiteral("lwo"), QStringLiteral("fm")};
	case LevelMapFormat::QuakeMap:
		// The original engines' own formats; source ports read more.
		return {QStringLiteral("mdl"), QStringLiteral("md2")};
	case LevelMapFormat::DoomWad:
	case LevelMapFormat::Unknown:
		break;
	}
	return {};
}

bool checkLevelModelPlacement(const LevelMapDocument &document, const LevelModelPlacementRequest &request, LevelModelPlacementResult *result,
							  QString *error)
{
	LevelModelPlacementResult checked;
	if (document.format != LevelMapFormat::QuakeMap && document.format != LevelMapFormat::Quake3Map)
		return fail(error, document.format == LevelMapFormat::DoomWad
							   ? QCoreApplication::translate("SlopStudioLevelModelPlacement",
															 "Doom maps have no model entities; things take their sprites from the game.")
							   : QCoreApplication::translate("SlopStudioLevelModelPlacement", "Open a Quake-family map to place a model."));
	const bool idTech4 = levelMapIsIdTech4(document);
	const auto normalized = normalizePackageVirtualPath(request.virtualPath, false);
	// q3map2 keeps model paths in MAX_QPATH (64); idTech4 keys hold far more.
	const int pathLimit = idTech4 ? 256 : 64;
	if (!normalized.isSafe() || normalized.normalizedPath.isEmpty() || normalized.normalizedPath.toUtf8().size() >= pathLimit)
		return fail(error, idTech4 ? QCoreApplication::translate("SlopStudioLevelModelPlacement", "Choose a safe model package path shorter than 256 bytes.")
								   : QCoreApplication::translate("SlopStudioLevelModelPlacement", "Choose a safe model package path shorter than 64 bytes."));
	const QString suffix = QFileInfo(normalized.normalizedPath).suffix().toLower();
	const auto loaded = levelModelPlacementSuffixes(document);
	if (idTech4 && !loaded.contains(suffix))
		return fail(error, QCoreApplication::translate("SlopStudioLevelModelPlacement",
													   "An idTech4 map places LWO, ASE and MD5 mesh models; %1 is not one.")
							   .arg(normalized.normalizedPath));
	if (idTech4 && std::isfinite(request.modelscale) && request.modelscale != 1.0)
		return fail(error, QCoreApplication::translate("SlopStudioLevelModelPlacement",
													   "idTech4 entities have no model scale key; scale the model itself before placing it."));
	if (!idTech4 && document.format == LevelMapFormat::Quake3Map && !loaded.contains(suffix))
		return fail(error, QCoreApplication::translate("SlopStudioLevelModelPlacement",
													   "A Quake III map bakes MD3, ASE, MDC, MD2, OBJ, LWO and FM models; %1 is not one.")
							   .arg(normalized.normalizedPath));
	if (document.format == LevelMapFormat::QuakeMap && !loaded.contains(suffix))
		checked.warnings << QCoreApplication::translate("SlopStudioLevelModelPlacement",
														"Quake and Quake II load MDL and MD2 models; %1 loads only in source ports that read .%2 files.")
								.arg(normalized.normalizedPath, suffix);
	const auto finite = [](const LevelMapVec3 &v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); };
	if (!finite(request.origin) || !finite(request.angles) || !std::isfinite(request.modelscale) || request.modelscale <= 0)
		return fail(error, QCoreApplication::translate("SlopStudioLevelModelPlacement",
													   "Model placement needs finite coordinates and angles, and a scale above zero."));
	checked.entityClass = request.entityClass.trimmed().isEmpty() ? chooseLevelModelEntityClass(document, request.definitions) : request.entityClass.trimmed();
	if (checked.entityClass.contains(QLatin1Char('"')) || checked.entityClass.contains(QLatin1Char(' ')) || checked.entityClass.contains(QLatin1Char('\n')))
		return fail(error, QCoreApplication::translate("SlopStudioLevelModelPlacement", "An entity class is one word without quotes."));
	// SlopMap3 bakes misc_model whatever the game's definitions say.
	const bool baked = !idTech4 && document.format == LevelMapFormat::Quake3Map && checked.entityClass == QStringLiteral("misc_model");
	// func_static is in every idTech4 game's entityDefs.
	const bool stockStatic = idTech4 && checked.entityClass == QStringLiteral("func_static");
	if (!baked && !stockStatic && request.definitions && !request.definitions->isEmpty() && !request.definitions->classForName(checked.entityClass))
		checked.warnings << QCoreApplication::translate("SlopStudioLevelModelPlacement",
														"No loaded definition declares %1, so make sure your game or mod has it.")
								.arg(checked.entityClass);
	if (result)
		*result = std::move(checked);
	return true;
}

bool placeLevelModelEntity(LevelMapDocument *document, const LevelModelPlacementRequest &request, LevelModelPlacementResult *result,
						   QString *error)
{
	if (!document)
		return fail(error, QCoreApplication::translate("SlopStudioLevelModelPlacement", "Open a Quake-family map to place a model."));
	LevelModelPlacementResult placed;
	if (!checkLevelModelPlacement(*document, request, &placed, error))
		return false;
	QVector<LevelMapProperty> properties{{QStringLiteral("model"), normalizePackageVirtualPath(request.virtualPath, false).normalizedPath, 0}};
	const auto &a = request.angles;
	if (levelMapIsIdTech4(*document))
	{
		// idTech4 reads `rotation` before `angle`; pitch and roll need the
		// matrix. idAngles(pitch, yaw, roll).ToMat3() gives its rows.
		if (a.x != 0 || a.z != 0)
		{
			const double radians = 3.14159265358979323846 / 180.0;
			const double sp = std::sin(a.x * radians), cp = std::cos(a.x * radians);
			const double sy = std::sin(a.y * radians), cy = std::cos(a.y * radians);
			const double sr = std::sin(a.z * radians), cr = std::cos(a.z * radians);
			const LevelMapIdTech4Axis axis{{cp * cy, cp * sy, -sp, sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, sr * cp, cr * sp * cy + sr * sy,
				cr * sp * sy - sr * cy, cr * cp}};
			properties.append({QStringLiteral("rotation"), levelMapIdTech4RotationText(axis), 0});
		}
		else if (a.y != 0)
			properties.append({QStringLiteral("angle"), number(a.y), 0});
	}
	else
	{
		if (a.x != 0 || a.z != 0)
			properties.append({QStringLiteral("angles"), QStringLiteral("%1 %2 %3").arg(number(a.x), number(a.y), number(a.z)), 0});
		else if (a.y != 0)
			properties.append({QStringLiteral("angle"), number(a.y), 0});
		if (request.modelscale != 1.0)
			properties.append({QStringLiteral("modelscale"), number(request.modelscale), 0});
	}
	LevelMapVec3 origin = request.origin;
	origin.valid = true;
	if (!addLevelMapEntity(document, placed.entityClass, origin, properties, &placed.entityId, error))
		return false;
	if (result)
		*result = std::move(placed);
	return true;
}

QString levelEntityModelPath(const LevelMapEntity &entity)
{
	for (const auto &property : entity.properties)
	{
		if (property.key.compare(QStringLiteral("model"), Qt::CaseInsensitive) == 0)
		{
			const QString value = property.value.trimmed();
			// "*1" names the entity's own brushes, not a file; so does an idTech4
			// model key that is the entity's own name (no suffix either).
			return value.startsWith(QLatin1Char('*')) || QFileInfo(value).suffix().isEmpty() ? QString() : value;
		}
	}
	return {};
}

} // namespace slopstudio
