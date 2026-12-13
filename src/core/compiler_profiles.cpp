#include "core/compiler_profiles.h"
#include "core/legacy_names.h"

#include "core/code_files.h"
#include "core/compiler_known_issues.h"
#include "core/quake_map_preflight.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QStringDecoder>
#include <QUuid>

namespace slopstudio {

namespace {

QString normalizedId(const QString& value)
{
	// VibeStudio, the studio's former name, wrote vibemap2-* and vibemap3-* ids.
	return withCurrentStudioName(value.trimmed().toLower().replace('_', '-'));
}

CompilerProfileDescriptor compilerProfile(
	const QString& id,
	const QString& toolId,
	const QString& displayName,
	const QString& engineFamily,
	const QString& stageId,
	const QString& inputDescription,
	const QStringList& inputExtensions,
	const QString& defaultOutputExtension,
	const QString& description,
	const QStringList& defaultArguments,
	bool inputRequired)
{
	CompilerProfileDescriptor descriptor;
	descriptor.id = id;
	descriptor.toolId = toolId;
	descriptor.displayName = displayName;
	descriptor.engineFamily = engineFamily;
	descriptor.stageId = stageId;
	descriptor.inputDescription = inputDescription;
	descriptor.inputExtensions = inputExtensions;
	descriptor.defaultOutputExtension = defaultOutputExtension;
	descriptor.description = description;
	descriptor.defaultArguments = defaultArguments;
	descriptor.inputRequired = inputRequired;
	return descriptor;
}

CompilerArgumentPreset argumentPreset(
	const QString& id,
	const QString& displayName,
	const QString& description,
	const QStringList& arguments,
	bool requiresValue = false,
	const QString& valuePlaceholder = QString())
{
	CompilerArgumentPreset preset;
	preset.id = id;
	preset.displayName = displayName;
	preset.description = description;
	preset.arguments = arguments;
	preset.requiresValue = requiresValue;
	preset.valuePlaceholder = valuePlaceholder;
	return preset;
}

// SlopMap2 bsp targets and map-development switches, from
// external/compilers/slopmap2/src/qbsp/qbsp.cc (game_target_group / common_format_group / map_development_group).
QVector<CompilerArgumentPreset> slopmap2BspPresets()
{
	return {
		argumentPreset(QStringLiteral("bsp2"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Target BSP2"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Writes Quake's extended BSP2 format for large maps."), {QStringLiteral("-bsp2")}),
		argumentPreset(QStringLiteral("hlbsp"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Target Half-Life BSP30"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Writes Half-Life's BSP version 30 format."), {QStringLiteral("-hlbsp")}),
		argumentPreset(QStringLiteral("q2bsp"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Target Quake II BSP"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Writes Quake II's IBSP format."), {QStringLiteral("-q2bsp")}),
		argumentPreset(QStringLiteral("qbism"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Target Qbism BSP"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Writes Qbism's extended Quake II BSP format."), {QStringLiteral("-qbism")}),
		argumentPreset(QStringLiteral("hexen2"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Target Hexen II"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Writes Hexen II's BSP format."), {QStringLiteral("-hexen2")}),
		argumentPreset(QStringLiteral("notex"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Omit textures"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Writes stub texture data for a faster development compile."), {QStringLiteral("-notex")}),
		argumentPreset(QStringLiteral("leaktest"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Fail on leak"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Makes the compile fail instead of continuing when the map leaks."), {QStringLiteral("-leaktest")}),
		argumentPreset(QStringLiteral("wadpath"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Add WAD search path"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Adds a directory that is searched for the map's WAD files."), {QStringLiteral("-wadpath")}, true, QCoreApplication::translate("SlopStudioCompilerProfiles", "directory")),
	};
}

// SlopMap2 vis switches, from external/compilers/slopmap2/src/include/vis/vis.hh.
QVector<CompilerArgumentPreset> slopmap2VisPresets()
{
	return {
		argumentPreset(QStringLiteral("level4"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Full detail (level 4)"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Runs the highest visibility test iteration count."), {QStringLiteral("-level"), QStringLiteral("4")}),
		argumentPreset(QStringLiteral("fast"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Fast vis"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Runs the simple, fast visibility pass for development builds."), {QStringLiteral("-fast")}),
	};
}

// SlopMap2 light switches, from external/compilers/slopmap2/src/light/light.cc.
QVector<CompilerArgumentPreset> slopmap2LightPresets()
{
	return {
		argumentPreset(QStringLiteral("extra4"), QCoreApplication::translate("SlopStudioCompilerProfiles", "4x4 supersampling"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Supersamples lighting at 4x4 for release-quality output."), {QStringLiteral("-extra4")}),
		argumentPreset(QStringLiteral("bounce"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Bounce lighting"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Enables bounced (radiosity-style) lighting."), {QStringLiteral("-bounce")}),
		argumentPreset(QStringLiteral("lit"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Write .lit colour file"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Writes a sibling .lit coloured lighting file next to the BSP."), {QStringLiteral("-lit")}),
		argumentPreset(QStringLiteral("soft"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Soften lighting"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Applies the post-process softening filter."), {QStringLiteral("-soft")}),
		argumentPreset(QStringLiteral("relight"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Write external .relight override"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Writes a standalone RLIT v1 .relight lighting override and leaves the target BSP unmodified."), {QStringLiteral("-relight")}),
		argumentPreset(QStringLiteral("relight-out"), QCoreApplication::translate("SlopStudioCompilerProfiles", "External .relight output path"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Writes the external .relight override to an explicit file path (implies -relight)."), {QStringLiteral("-relight_out")}, true, QCoreApplication::translate("SlopStudioCompilerProfiles", "output.relight")),
		argumentPreset(QStringLiteral("entfile"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Override light entities"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Reads override worldspawn keys, light/lightJunior entities, inline brush-model lighting keys and custom lightstyles from an external .ent or .map file."), {QStringLiteral("-entfile")}, true, QCoreApplication::translate("SlopStudioCompilerProfiles", "entities.ent")),
		argumentPreset(QStringLiteral("relight-entities"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Include entity lighting overrides"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Emits runtime entity lighting overrides (ENTITY_LIGHTS, LIGHTING_ENTITIES and LIGHTSTYLES) into the .relight container (requires -relight)."), {QStringLiteral("-relight_entities")}),
		argumentPreset(QStringLiteral("norelight-entities"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Omit entity lighting overrides"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Suppresses runtime entity lighting override lumps in .relight even when -entfile is used (requires -relight)."), {QStringLiteral("-norelight_entities")}),
		argumentPreset(QStringLiteral("relight-onlyents"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Entity-lighting-only .relight"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Skips world lightmap baking and writes only runtime entity lighting and lightstyle overrides into .relight."), {QStringLiteral("-relight"), QStringLiteral("-onlyents")}),
		argumentPreset(QStringLiteral("relight-compress"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Compress .relight lumps (zlib)"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Zlib-compresses eligible lumps inside the .relight container when smaller than raw (requires -relight)."), {QStringLiteral("-relight_compress")}),
		argumentPreset(QStringLiteral("relight-indirect"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Indirect-only lightmap split"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Also emits bounce/ambient-only indirect lightmaps (INDIRECT_RGBLIGHTING/INDIRECT_HDRLIGHTING) for hybrid real-time engines (requires -relight)."), {QStringLiteral("-relight_indirect")}),
		argumentPreset(QStringLiteral("relight-color-pipeline"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Emit colour pipeline contract"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Writes COLOR_PIPELINE metadata (colours, gamma, overbright scale, exposure, SDR tonemap) into .relight (requires -relight)."), {QStringLiteral("-relight_color_pipeline")}),
		argumentPreset(QStringLiteral("relight-atmosphere"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Emit atmosphere overrides"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Writes ATMOSPHERE sky, sun and fog overrides into .relight (requires -relight)."), {QStringLiteral("-relight_atmosphere")}),
		argumentPreset(QStringLiteral("relight-materials"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Emit surface material overrides"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Writes SURFACE_MATERIALS emissive, bounce and inline mover lighting overrides into .relight (requires -relight)."), {QStringLiteral("-relight_materials")}),
		argumentPreset(QStringLiteral("relight-probes"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Emit reflection probes"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Writes REFLECTION_PROBES with compiler-sampled linear irradiance into .relight (requires -relight)."), {QStringLiteral("-relight_probes")}),
		argumentPreset(QStringLiteral("relight-config"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Relight config JSON"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Loads an optional JSON relight manifest supplying metadata, colour pipeline, atmosphere, surface materials, movers or reflection probes (implies -relight)."), {QStringLiteral("-relight_config")}, true, QCoreApplication::translate("SlopStudioCompilerProfiles", "relight.json")),
		argumentPreset(QStringLiteral("relight-variant"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Relight variant label"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Records an optional mood or variant label in METADATA inside .relight (requires -relight)."), {QStringLiteral("-relight_variant")}, true, QCoreApplication::translate("SlopStudioCompilerProfiles", "dusk")),
		argumentPreset(QStringLiteral("relight-author"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Relight author"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Records an optional author name in METADATA inside .relight (requires -relight)."), {QStringLiteral("-relight_author")}, true, QCoreApplication::translate("SlopStudioCompilerProfiles", "Author Name")),
	};
}

// SlopMap3 general options, from external/compilers/slopmap3/tools/quake3/q3map2/main.cpp and path_init.cpp.
QVector<CompilerArgumentPreset> slopmap3Presets()
{
	return {
		argumentPreset(QStringLiteral("meta"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Meta surfaces"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Enables surface metadata optimisation for the BSP stage."), {QStringLiteral("-meta")}),
		argumentPreset(QStringLiteral("fast"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Fast pass"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Runs the faster, lower quality variant of the stage."), {QStringLiteral("-fast")}),
		argumentPreset(QStringLiteral("fs-basepath"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Set base path"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Points SlopMap3 at the game's base installation directory."), {QStringLiteral("-fs_basepath")}, true, QCoreApplication::translate("SlopStudioCompilerProfiles", "directory")),
		argumentPreset(QStringLiteral("fs-game"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Set mod"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Selects the mod directory used for shaders and assets."), {QStringLiteral("-fs_game")}, true, QCoreApplication::translate("SlopStudioCompilerProfiles", "mod name")),
		argumentPreset(QStringLiteral("threads"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Thread count"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Limits the number of worker threads."), {QStringLiteral("-threads")}, true, QCoreApplication::translate("SlopStudioCompilerProfiles", "count")),
		argumentPreset(QStringLiteral("verbose"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Verbose output"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Prints verbose progress output."), {QStringLiteral("-v")}),
	};
}

// QuakeC switches. FTEQCC's are its -help text and argument parser (engine/qclib/qccmain.c:
// -O0 to -O3, -D<MACRO>=<VALUE>, -Wall); GMQCC takes the same -O levels, -D and -Wall.
QVector<CompilerArgumentPreset> quakecPresets()
{
	CompilerArgumentPreset define = argumentPreset(QStringLiteral("define"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Define macro"),
		QCoreApplication::translate("SlopStudioCompilerProfiles", "Defines a preprocessor macro for the compile, as NAME or NAME=VALUE."), {QStringLiteral("-D")}, true,
		QCoreApplication::translate("SlopStudioCompilerProfiles", "NAME or NAME=VALUE"));
	define.valueJoined = true;
	return {
		argumentPreset(QStringLiteral("o0"), QCoreApplication::translate("SlopStudioCompilerProfiles", "No optimisation"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Compiles without optimisations, the clearest code to debug."), {QStringLiteral("-O0")}),
		argumentPreset(QStringLiteral("o1"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Optimise for size"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Applies the safe optimisations that make the progs smaller."), {QStringLiteral("-O1")}),
		argumentPreset(QStringLiteral("o2"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Optimise more"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Optimises further; some behaviours may change."), {QStringLiteral("-O2")}),
		argumentPreset(QStringLiteral("o3"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Optimise lots"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Adds experimental optimisations that may not suit every engine."), {QStringLiteral("-O3")}),
		argumentPreset(QStringLiteral("wall"), QCoreApplication::translate("SlopStudioCompilerProfiles", "All warnings"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Reports every warning the compiler knows."), {QStringLiteral("-Wall")}),
		define,
	};
}

bool sameFileName(const QString& left, const QString& right)
{
#if defined(Q_OS_WIN)
	return left.compare(right, Qt::CaseInsensitive) == 0;
#else
	return left == right;
#endif
}

// dmap's switches, read from id Software's DOOM-3 GPL source,
// neo/tools/compilers/dmap/dmap.cpp (Dmap, the option loop before the map
// name) at a9c49da5, GPL-3.0-or-later; behaviour only, nothing copied.
QVector<CompilerArgumentPreset> idTech4DmapPresets()
{
	return {
		argumentPreset(QStringLiteral("noaas"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Skip AAS"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Leaves out the monster and bot navigation files (.aas) for a faster compile."), {QStringLiteral("-noAAS")}),
		argumentPreset(QStringLiteral("nocm"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Skip collision model"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Leaves out the collision model (.cm); the game builds one when it loads the map."), {QStringLiteral("-noCM")}),
		argumentPreset(QStringLiteral("nocurves"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Skip patches"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Leaves patch meshes out of the compile."), {QStringLiteral("-noCurves")}),
		argumentPreset(QStringLiteral("lightcarve"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Carve by lights"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Splits surfaces by light volumes, as id's release builds did."), {QStringLiteral("-lightCarve")}),
		argumentPreset(QStringLiteral("verbose"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Verbose output"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Prints dmap's verbose progress output."), {QStringLiteral("-v")}),
	};
}

const CompilerToolDiscovery* findTool(const CompilerRegistrySummary& summary, const QString& toolId)
{
	for (const CompilerToolDiscovery& discovery : summary.tools) {
		if (normalizedId(discovery.descriptor.id) == normalizedId(toolId)) {
			return &discovery;
		}
	}
	return nullptr;
}

QString absoluteCleanPath(const QString& path)
{
	if (path.trimmed().isEmpty()) {
		return {};
	}
	return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}

QString defaultWorkingDirectory(const QString& inputPath)
{
	const QFileInfo info(inputPath);
	if (info.exists()) {
		return QDir::cleanPath(info.absolutePath());
	}
	return QDir::currentPath();
}

QString defaultOutputPath(const QString& inputPath, const QString& extension)
{
	const QFileInfo info(inputPath);
	if (inputPath.trimmed().isEmpty()) {
		return {};
	}
	if (extension.trimmed().isEmpty()) {
		return absoluteCleanPath(inputPath);
	}
	const QString suffix = extension.startsWith('.') ? extension : QStringLiteral(".%1").arg(extension);
	const QString baseName = info.completeBaseName().isEmpty() ? info.fileName() : info.completeBaseName();
	return QDir::cleanPath(QDir(info.absolutePath()).filePath(baseName + suffix));
}

QString siblingPath(const QString& basePath, const QString& extension)
{
	if (basePath.trimmed().isEmpty() || extension.trimmed().isEmpty()) {
		return {};
	}
	const QFileInfo info(basePath);
	const QString suffix = extension.startsWith('.') ? extension : QStringLiteral(".%1").arg(extension);
	const QString baseName = info.completeBaseName().isEmpty() ? info.fileName() : info.completeBaseName();
	return QDir::cleanPath(QDir(info.absolutePath()).filePath(baseName + suffix));
}

bool argumentsContain(const QStringList& arguments, const QString& flag)
{
	for (const QString& argument : arguments) {
		if (argument.compare(flag, Qt::CaseInsensitive) == 0) {
			return true;
		}
	}
	return false;
}

bool extensionMatches(const QString& path, const QStringList& extensions)
{
	if (extensions.isEmpty()) {
		return true;
	}
	const QString suffix = QFileInfo(path).suffix().toLower();
	for (const QString& extension : extensions) {
		QString normalized = extension.toLower();
		if (normalized.startsWith('.')) {
			normalized.remove(0, 1);
		}
		if (suffix == normalized) {
			return true;
		}
	}
	return false;
}

QString displayProgramForMissingExecutable(const CompilerProfileDescriptor& profile, const CompilerToolDiscovery& tool)
{
	if (!tool.descriptor.executableNames.isEmpty()) {
		return tool.descriptor.executableNames.first();
	}
	return profile.toolId;
}

QString quoteCommandPart(const QString& part)
{
	if (part.isEmpty()) {
		return QStringLiteral("\"\"");
	}
	bool needsQuotes = false;
	for (const QChar ch : part) {
		if (ch.isSpace() || ch == '"' || ch == '\'') {
			needsQuotes = true;
			break;
		}
	}
	if (!needsQuotes) {
		return part;
	}
	QString escaped = part;
	escaped.replace(QStringLiteral("\\"), QStringLiteral("\\\\"));
	escaped.replace(QStringLiteral("\""), QStringLiteral("\\\""));
	return QStringLiteral("\"%1\"").arg(escaped);
}

QJsonArray stringArrayJson(const QStringList& values)
{
	QJsonArray array;
	for (const QString& value : values) {
		array.append(value);
	}
	return array;
}

QStringList stringArrayFromJson(const QJsonValue& value)
{
	QStringList values;
	const QJsonArray array = value.toArray();
	for (const QJsonValue& item : array) {
		const QString text = item.toString();
		if (!text.isEmpty()) {
			values.push_back(text);
		}
	}
	return values;
}

QMap<QString, QString> compilerEnvironmentSubset()
{
	QMap<QString, QString> environment;
	QStringList seenKeys;
	for (const QByteArray& key : {QByteArray("PATH"), QByteArray("Path"), QByteArray("HOME"), QByteArray("USERPROFILE"), QByteArray("APPDATA"), QByteArray("XDG_DATA_HOME"), QByteArray("QTDIR")}) {
		const QString normalizedKey = QString::fromLatin1(key).toLower();
		if (seenKeys.contains(normalizedKey)) {
			continue;
		}
		const QByteArray value = qgetenv(key.constData());
		if (!value.isEmpty()) {
			environment.insert(QString::fromLatin1(key), QString::fromLocal8Bit(value).left(4096));
			seenKeys.push_back(normalizedKey);
		}
	}
	return environment;
}

CompilerFileHash compilerFileHash(const QString& path)
{
	CompilerFileHash hash;
	hash.path = QDir::cleanPath(path);
	const QFileInfo info(hash.path);
	hash.exists = info.isFile();
	hash.sizeBytes = hash.exists ? info.size() : 0;
	if (!hash.exists) {
		return hash;
	}

	QFile file(hash.path);
	if (!file.open(QIODevice::ReadOnly)) {
		return hash;
	}
	QCryptographicHash digest(QCryptographicHash::Sha256);
	while (!file.atEnd()) {
		digest.addData(file.read(64 * 1024));
	}
	hash.sha256 = QString::fromLatin1(digest.result().toHex());
	return hash;
}

QJsonObject environmentSubsetJson(const QMap<QString, QString>& environment)
{
	QJsonObject object;
	for (auto it = environment.cbegin(); it != environment.cend(); ++it) {
		object.insert(it.key(), it.value());
	}
	return object;
}

QMap<QString, QString> environmentSubsetFromJson(const QJsonValue& value)
{
	QMap<QString, QString> environment;
	const QJsonObject object = value.toObject();
	for (auto it = object.constBegin(); it != object.constEnd(); ++it) {
		environment.insert(it.key(), it.value().toString());
	}
	return environment;
}

QJsonObject fileHashJson(const CompilerFileHash& hash)
{
	QJsonObject object;
	object.insert(QStringLiteral("path"), hash.path);
	object.insert(QStringLiteral("exists"), hash.exists);
	object.insert(QStringLiteral("sizeBytes"), QString::number(hash.sizeBytes));
	object.insert(QStringLiteral("sha256"), hash.sha256);
	return object;
}

CompilerFileHash fileHashFromJson(const QJsonValue& value)
{
	const QJsonObject object = value.toObject();
	CompilerFileHash hash;
	hash.path = object.value(QStringLiteral("path")).toString();
	hash.exists = object.value(QStringLiteral("exists")).toBool();
	hash.sizeBytes = object.value(QStringLiteral("sizeBytes")).toString().toLongLong();
	hash.sha256 = object.value(QStringLiteral("sha256")).toString();
	return hash;
}

QJsonArray fileHashesJson(const QVector<CompilerFileHash>& hashes)
{
	QJsonArray array;
	for (const CompilerFileHash& hash : hashes) {
		array.append(fileHashJson(hash));
	}
	return array;
}

QVector<CompilerFileHash> fileHashesFromJson(const QJsonValue& value)
{
	QVector<CompilerFileHash> hashes;
	for (const QJsonValue& item : value.toArray()) {
		hashes.push_back(fileHashFromJson(item));
	}
	return hashes;
}

QJsonObject diagnosticJson(const CompilerDiagnostic& diagnostic)
{
	QJsonObject object;
	object.insert(QStringLiteral("level"), diagnostic.level);
	object.insert(QStringLiteral("message"), diagnostic.message);
	object.insert(QStringLiteral("filePath"), diagnostic.filePath);
	object.insert(QStringLiteral("line"), diagnostic.line);
	object.insert(QStringLiteral("column"), diagnostic.column);
	object.insert(QStringLiteral("rawLine"), diagnostic.rawLine);
	object.insert(QStringLiteral("channel"), diagnostic.channel);
	return object;
}

CompilerDiagnostic diagnosticFromJson(const QJsonValue& value)
{
	const QJsonObject object = value.toObject();
	CompilerDiagnostic diagnostic;
	diagnostic.level = object.value(QStringLiteral("level")).toString();
	diagnostic.message = object.value(QStringLiteral("message")).toString();
	diagnostic.filePath = object.value(QStringLiteral("filePath")).toString();
	diagnostic.line = object.value(QStringLiteral("line")).toInt();
	diagnostic.column = object.value(QStringLiteral("column")).toInt();
	diagnostic.rawLine = object.value(QStringLiteral("rawLine")).toString();
	diagnostic.channel = object.value(QStringLiteral("channel")).toString();
	return diagnostic;
}

QJsonArray diagnosticsJson(const QVector<CompilerDiagnostic>& diagnostics)
{
	QJsonArray array;
	for (const CompilerDiagnostic& diagnostic : diagnostics) {
		array.append(diagnosticJson(diagnostic));
	}
	return array;
}

QVector<CompilerDiagnostic> diagnosticsFromJson(const QJsonValue& value)
{
	QVector<CompilerDiagnostic> diagnostics;
	for (const QJsonValue& item : value.toArray()) {
		diagnostics.push_back(diagnosticFromJson(item));
	}
	return diagnostics;
}

CompilerTaskLogEntry taskLogEntry(const QString& level, const QString& message)
{
	return {QDateTime::currentDateTimeUtc(), level, message};
}

QJsonObject gameStagingJson(const CompilerGameStaging& staging)
{
	QJsonArray inputs;
	for (const CompilerFileCopy& copy : staging.inputs) {
		inputs.append(QJsonObject {{QStringLiteral("source"), copy.sourcePath}, {QStringLiteral("destination"), copy.destinationPath}});
	}
	return {
		{QStringLiteral("rootPath"), staging.rootPath},
		{QStringLiteral("gameDirectory"), staging.gameDirectory},
		{QStringLiteral("inputs"), inputs},
		{QStringLiteral("outputDirectory"), staging.outputDirectory},
		{QStringLiteral("outputPrefix"), staging.outputPrefix},
		{QStringLiteral("collectDirectory"), staging.collectDirectory},
		{QStringLiteral("requiredOutputName"), staging.requiredOutputName},
		{QStringLiteral("consoleLogPath"), staging.consoleLogPath},
	};
}

CompilerGameStaging gameStagingFromJson(const QJsonValue& value)
{
	const QJsonObject object = value.toObject();
	CompilerGameStaging staging;
	staging.rootPath = object.value(QStringLiteral("rootPath")).toString();
	staging.gameDirectory = object.value(QStringLiteral("gameDirectory")).toString();
	for (const QJsonValue& item : object.value(QStringLiteral("inputs")).toArray()) {
		const QJsonObject copy = item.toObject();
		staging.inputs.push_back({copy.value(QStringLiteral("source")).toString(), copy.value(QStringLiteral("destination")).toString()});
	}
	staging.outputDirectory = object.value(QStringLiteral("outputDirectory")).toString();
	staging.outputPrefix = object.value(QStringLiteral("outputPrefix")).toString();
	staging.collectDirectory = object.value(QStringLiteral("collectDirectory")).toString();
	staging.requiredOutputName = object.value(QStringLiteral("requiredOutputName")).toString();
	staging.consoleLogPath = object.value(QStringLiteral("consoleLogPath")).toString();
	return staging;
}

QJsonObject taskLogEntryJson(const CompilerTaskLogEntry& entry)
{
	QJsonObject object;
	object.insert(QStringLiteral("timestampUtc"), entry.timestampUtc.toUTC().toString(Qt::ISODate));
	object.insert(QStringLiteral("level"), entry.level);
	object.insert(QStringLiteral("message"), entry.message);
	return object;
}

QJsonArray taskLogJson(const QVector<CompilerTaskLogEntry>& entries)
{
	QJsonArray array;
	for (const CompilerTaskLogEntry& entry : entries) {
		array.append(taskLogEntryJson(entry));
	}
	return array;
}

QVector<CompilerTaskLogEntry> taskLogFromJson(const QJsonValue& value)
{
	QVector<CompilerTaskLogEntry> entries;
	for (const QJsonValue& item : value.toArray()) {
		const QJsonObject object = item.toObject();
		CompilerTaskLogEntry entry;
		entry.timestampUtc = QDateTime::fromString(object.value(QStringLiteral("timestampUtc")).toString(), Qt::ISODate).toUTC();
		entry.level = object.value(QStringLiteral("level")).toString();
		entry.message = object.value(QStringLiteral("message")).toString();
		if (!entry.timestampUtc.isValid()) {
			entry.timestampUtc = QDateTime::currentDateTimeUtc();
		}
		entries.push_back(entry);
	}
	return entries;
}

} // namespace

bool CompilerCommandPlan::isRunnable() const
{
	return profileFound && toolFound && executableAvailable && errors.isEmpty();
}

OperationState CompilerCommandPlan::state() const
{
	if (!errors.isEmpty()) {
		return OperationState::Failed;
	}
	if (isRunnable()) {
		return OperationState::Completed;
	}
	if (profileFound || toolFound || !warnings.isEmpty()) {
		return OperationState::Warning;
	}
	return OperationState::Idle;
}

QVector<CompilerProfileDescriptor> compilerProfileDescriptors()
{
	QVector<CompilerProfileDescriptor> profiles;

	{
		// qbsp accepts "sourcefile.map [destfile.bsp]" (external/compilers/slopmap2/src/qbsp/qbsp.cc).
		CompilerProfileDescriptor qbsp = compilerProfile(
			QStringLiteral("slopmap2-bsp"),
			QStringLiteral("slopmap2-bsp"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "SlopMap2 bsp"),
			QStringLiteral("idTech2"),
			QStringLiteral("qbsp"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Quake .map source"),
			{QStringLiteral("map")},
			QStringLiteral("bsp"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Compiles a Quake-family .map file into an idTech2 BSP."),
			{},
			true);
		qbsp.outputArgumentStyle = CompilerOutputArgumentStyle::Positional;
		qbsp.defaultOutputMode = CompilerDefaultOutputMode::DerivedFromInput;
		// qbsp writes "<bsp>.prt" for vis and "<bsp>.pts" plus "<bsp>.leak.prt" when the map leaks
		// (external/compilers/slopmap2/src/qbsp/outside.cc).
		qbsp.relatedOutputExtensions = {QStringLiteral("prt"), QStringLiteral("pts"), QStringLiteral("leak.prt")};
		qbsp.argumentPresets = slopmap2BspPresets();
		profiles.push_back(qbsp);
	}

	{
		CompilerProfileDescriptor vis = compilerProfile(
			QStringLiteral("slopmap2-vis"),
			QStringLiteral("slopmap2-vis"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "SlopMap2 vis"),
			QStringLiteral("idTech2"),
			QStringLiteral("vis"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Quake BSP"),
			{QStringLiteral("bsp")},
			QStringLiteral("bsp"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Runs visibility processing for a Quake-family BSP."),
			{},
			true);
		vis.defaultOutputMode = CompilerDefaultOutputMode::InPlace;
		// vis loads "<bsp base>.prt" (external/compilers/slopmap2/src/vis/vis.cc).
		vis.requiredCompanionInputExtensions = {QStringLiteral("prt")};
		vis.argumentPresets = slopmap2VisPresets();
		profiles.push_back(vis);
	}

	{
		CompilerProfileDescriptor light = compilerProfile(
			QStringLiteral("slopmap2-light"),
			QStringLiteral("slopmap2-light"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "SlopMap2 light"),
			QStringLiteral("idTech2"),
			QStringLiteral("light"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Quake BSP"),
			{QStringLiteral("bsp")},
			QStringLiteral("bsp"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Runs light compilation for a Quake-family BSP."),
			{},
			true);
		light.defaultOutputMode = CompilerDefaultOutputMode::InPlace;
		// "-lit" writes a sibling coloured lighting file, and "-relight" writes a
		// sibling RLIT v1 override without modifying the BSP (external/compilers/slopmap2/src/light/light.cc).
		light.argumentTriggeredOutputExtensions.insert(QStringLiteral("-lit"), QStringLiteral("lit"));
		light.argumentTriggeredOutputExtensions.insert(QStringLiteral("-relight"), QStringLiteral("relight"));
		light.argumentTriggeredOutputExtensions.insert(QStringLiteral("-relight_config"), QStringLiteral("relight"));
		light.argumentTriggeredOutputExtensions.insert(QStringLiteral("-relightconfig"), QStringLiteral("relight"));
		light.argumentPresets = slopmap2LightPresets();
		profiles.push_back(light);
	}

	{
		// bspinfo takes bsp files only and serialises "<base>.bsp.json"
		// (external/compilers/slopmap2/src/bspinfo/main.cc).
		CompilerProfileDescriptor bspinfo = compilerProfile(
			QStringLiteral("slopmap2-bspinfo"),
			QStringLiteral("slopmap2-bspinfo"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "SlopMap2 bspinfo"),
			QStringLiteral("idTech2"),
			QStringLiteral("inspect"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Quake BSP"),
			{QStringLiteral("bsp")},
			QStringLiteral("bsp.json"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Prints BSP lump sizes and texture usage, and writes a JSON dump beside the BSP."),
			{},
			true);
		bspinfo.defaultOutputMode = CompilerDefaultOutputMode::DerivedFromInput;
		profiles.push_back(bspinfo);
	}

	{
		// bsputil parses options before the single positional bsp path
		// (external/compilers/slopmap2/src/bsputil/bsputil.cc and common/settings.cc).
		CompilerProfileDescriptor check = compilerProfile(
			QStringLiteral("slopmap2-bsputil-check"),
			QStringLiteral("slopmap2-bsputil"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "SlopMap2 bsputil --check"),
			QStringLiteral("idTech2"),
			QStringLiteral("inspect"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Quake BSP"),
			{QStringLiteral("bsp")},
			QString(),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Verifies BSP data consistency and reports problems on the console."),
			{},
			true);
		check.leadingStageArgument = QStringLiteral("--check");
		check.defaultOutputMode = CompilerDefaultOutputMode::NoArtifact;
		profiles.push_back(check);

		CompilerProfileDescriptor entities = compilerProfile(
			QStringLiteral("slopmap2-bsputil-extract-entities"),
			QStringLiteral("slopmap2-bsputil"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "SlopMap2 bsputil --extract-entities"),
			QStringLiteral("idTech2"),
			QStringLiteral("extract"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Quake BSP"),
			{QStringLiteral("bsp")},
			QStringLiteral("ent"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Extracts the BSP entity lump to a sibling .ent file."),
			{},
			true);
		entities.leadingStageArgument = QStringLiteral("--extract-entities");
		entities.defaultOutputMode = CompilerDefaultOutputMode::DerivedFromInput;
		profiles.push_back(entities);

		CompilerProfileDescriptor textures = compilerProfile(
			QStringLiteral("slopmap2-bsputil-extract-textures"),
			QStringLiteral("slopmap2-bsputil"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "SlopMap2 bsputil --extract-textures"),
			QStringLiteral("idTech2"),
			QStringLiteral("extract"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Quake BSP"),
			{QStringLiteral("bsp")},
			QStringLiteral("wad"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Extracts embedded BSP textures to a sibling WAD file."),
			{},
			true);
		textures.leadingStageArgument = QStringLiteral("--extract-textures");
		textures.defaultOutputMode = CompilerDefaultOutputMode::DerivedFromInput;
		profiles.push_back(textures);
	}

	{
		// ZDBSP selects its destination with "-o/--output=FILE" and otherwise writes "tmp.wad"
		// into the working directory (external/compilers/zdbsp/main.cpp).
		CompilerProfileDescriptor zdbsp = compilerProfile(
			QStringLiteral("zdbsp-nodes"),
			QStringLiteral("zdbsp"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "ZDBSP nodes"),
			QStringLiteral("idTech1"),
			QStringLiteral("nodes"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Doom WAD"),
			{QStringLiteral("wad")},
			QStringLiteral("wad"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Builds Doom-family map nodes with ZDBSP."),
			{},
			true);
		zdbsp.outputArgumentStyle = CompilerOutputArgumentStyle::Flag;
		zdbsp.outputArgumentFlag = QStringLiteral("-o");
		zdbsp.defaultOutputMode = CompilerDefaultOutputMode::WorkingDirectoryFile;
		zdbsp.defaultOutputFileName = QStringLiteral("tmp.wad");
		profiles.push_back(zdbsp);
	}

	{
		// ZokumBSP reads "{-o|x output[.wad]}" after the input file and level list
		// (external/compilers/zokumbsp/src/zokumbsp/zenmain.cpp, getOutputFile).
		CompilerProfileDescriptor zokum = compilerProfile(
			QStringLiteral("zokumbsp-nodes"),
			QStringLiteral("zokumbsp"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "ZokumBSP nodes"),
			QStringLiteral("idTech1"),
			QStringLiteral("nodes"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Doom WAD"),
			{QStringLiteral("wad")},
			QStringLiteral("wad"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Builds Doom-family nodes, blockmap, and reject data with ZokumBSP."),
			{},
			true);
		zokum.outputArgumentStyle = CompilerOutputArgumentStyle::Flag;
		zokum.outputArgumentFlag = QStringLiteral("-o");
		zokum.outputArgumentAfterInput = true;
		zokum.defaultOutputMode = CompilerDefaultOutputMode::InPlace;
		profiles.push_back(zokum);
	}

	{
		CompilerProfileDescriptor probe = compilerProfile(
			QStringLiteral("slopmap3-probe"),
			QStringLiteral("slopmap3"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "SlopMap3 help/probe"),
			QStringLiteral("idTech3"),
			QStringLiteral("probe"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "No input"),
			{},
			QString(),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Runs SlopMap3 help/probe output to verify the executable and inspect supported options."),
			{QStringLiteral("-help")},
			false);
		probe.defaultOutputMode = CompilerDefaultOutputMode::NoArtifact;
		profiles.push_back(probe);
	}

	{
		// SlopMap3 dispatches on the first remaining token like q3map2; BSPMain is the fall-through case, so the
		// BSP profile has no leading stage token (tools/quake3/q3map2/main.cpp).
		CompilerProfileDescriptor bsp = compilerProfile(
			QStringLiteral("slopmap3-bsp"),
			QStringLiteral("slopmap3"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "SlopMap3 BSP compile"),
			QStringLiteral("idTech3"),
			QStringLiteral("bsp"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Quake III .map source"),
			{QStringLiteral("map")},
			QStringLiteral("bsp"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Builds a Quake III-family BSP from a .map source through SlopMap3."),
			{QStringLiteral("-meta")},
			true);
		bsp.defaultOutputMode = CompilerDefaultOutputMode::DerivedFromInput;
		bsp.relatedOutputExtensions = {QStringLiteral("prt"), QStringLiteral("srf"), QStringLiteral("lin")};
		bsp.argumentPresets = slopmap3Presets();
		profiles.push_back(bsp);

		CompilerProfileDescriptor vis = compilerProfile(
			QStringLiteral("slopmap3-vis"),
			QStringLiteral("slopmap3"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "SlopMap3 vis"),
			QStringLiteral("idTech3"),
			QStringLiteral("vis"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Quake III BSP"),
			{QStringLiteral("bsp")},
			QStringLiteral("bsp"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Runs the SlopMap3 visibility stage over an existing Quake III-family BSP."),
			{},
			true);
		vis.leadingStageArgument = QStringLiteral("-vis");
		vis.defaultOutputMode = CompilerDefaultOutputMode::InPlace;
		// VisMain loads "<base>.prt" written by the BSP stage (tools/quake3/q3map2/vis.cpp).
		vis.requiredCompanionInputExtensions = {QStringLiteral("prt")};
		vis.argumentPresets = slopmap3Presets();
		profiles.push_back(vis);

		CompilerProfileDescriptor light = compilerProfile(
			QStringLiteral("slopmap3-light"),
			QStringLiteral("slopmap3"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "SlopMap3 light"),
			QStringLiteral("idTech3"),
			QStringLiteral("light"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Quake III BSP"),
			{QStringLiteral("bsp")},
			QStringLiteral("bsp"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Runs the SlopMap3 lighting stage over an existing Quake III-family BSP."),
			{},
			true);
		light.leadingStageArgument = QStringLiteral("-light");
		light.defaultOutputMode = CompilerDefaultOutputMode::InPlace;
		light.argumentTriggeredOutputExtensions.insert(QStringLiteral("-relight"), QStringLiteral("relight"));
		light.argumentTriggeredOutputExtensions.insert(QStringLiteral("-relight_config"), QStringLiteral("relight"));
		light.argumentTriggeredOutputExtensions.insert(QStringLiteral("-relightconfig"), QStringLiteral("relight"));
		light.argumentPresets = slopmap3Presets();
		light.argumentPresets.push_back(argumentPreset(QStringLiteral("relight"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Write external .relight override"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Writes a standalone RLIT v1 .relight lighting override and leaves the target BSP unmodified."), {QStringLiteral("-relight")}));
		light.argumentPresets.push_back(argumentPreset(QStringLiteral("relight-out"), QCoreApplication::translate("SlopStudioCompilerProfiles", "External .relight output path"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Writes the external .relight override to an explicit file path (implies -relight)."), {QStringLiteral("-relightout")}, true, QCoreApplication::translate("SlopStudioCompilerProfiles", "output.relight")));
		light.argumentPresets.push_back(argumentPreset(QStringLiteral("entfile"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Override light entities"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Reads override worldspawn keys, light/lightJunior entities, inline brush-model lighting keys and style waveforms from an external .ent or .map file during -relight."), {QStringLiteral("-entfile")}, true, QCoreApplication::translate("SlopStudioCompilerProfiles", "entities.ent")));
		light.argumentPresets.push_back(argumentPreset(QStringLiteral("relight-entities"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Include entity lighting overrides"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Emits runtime entity lighting overrides (ENTITY_LIGHTS, LIGHTING_ENTITIES and LIGHTSTYLES) into the .relight container (requires -relight)."), {QStringLiteral("-relight_entities")}));
		light.argumentPresets.push_back(argumentPreset(QStringLiteral("norelight-entities"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Omit entity lighting overrides"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Suppresses runtime entity lighting override lumps in .relight even when -entfile is used (requires -relight)."), {QStringLiteral("-norelight_entities")}));
		light.argumentPresets.push_back(argumentPreset(QStringLiteral("relight-onlyents"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Entity-lighting-only .relight"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Skips world lightmap baking and writes only runtime entity lighting and lightstyle overrides into .relight."), {QStringLiteral("-relight"), QStringLiteral("-onlyents")}));
		light.argumentPresets.push_back(argumentPreset(QStringLiteral("relight-compress"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Compress .relight lumps (zlib)"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Zlib-compresses eligible lumps inside the .relight container when smaller than raw (requires -relight)."), {QStringLiteral("-relight_compress")}));
		light.argumentPresets.push_back(argumentPreset(QStringLiteral("relight-indirect"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Indirect-only lightmap split"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Also emits bounce/ambient-only indirect lightmaps (Q3_INDIRECT_LIGHTMAPS/Q3_INDIRECT_HDR) for hybrid real-time engines (requires -relight)."), {QStringLiteral("-relight_indirect")}));
		light.argumentPresets.push_back(argumentPreset(QStringLiteral("relight-color-pipeline"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Emit colour pipeline contract"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Writes COLOR_PIPELINE metadata (colours, gamma, overbright scale, exposure, SDR tonemap) into .relight (requires -relight)."), {QStringLiteral("-relight_color_pipeline")}));
		light.argumentPresets.push_back(argumentPreset(QStringLiteral("relight-atmosphere"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Emit atmosphere overrides"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Writes ATMOSPHERE sky, sun and fog overrides into .relight (requires -relight)."), {QStringLiteral("-relight_atmosphere")}));
		light.argumentPresets.push_back(argumentPreset(QStringLiteral("relight-materials"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Emit surface material overrides"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Writes SURFACE_MATERIALS emissive, bounce and inline mover lighting overrides into .relight (requires -relight)."), {QStringLiteral("-relight_materials")}));
		light.argumentPresets.push_back(argumentPreset(QStringLiteral("relight-probes"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Emit reflection probes"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Writes REFLECTION_PROBES with compiler-sampled linear irradiance into .relight (requires -relight)."), {QStringLiteral("-relight_probes")}));
		light.argumentPresets.push_back(argumentPreset(QStringLiteral("relight-config"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Relight config JSON"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Loads an optional JSON relight manifest supplying metadata, colour pipeline, atmosphere, surface materials, movers or reflection probes (implies -relight)."), {QStringLiteral("-relight_config")}, true, QCoreApplication::translate("SlopStudioCompilerProfiles", "relight.json")));
		light.argumentPresets.push_back(argumentPreset(QStringLiteral("relight-variant"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Relight variant label"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Records an optional mood or variant label in METADATA inside .relight (requires -relight)."), {QStringLiteral("-relight_variant")}, true, QCoreApplication::translate("SlopStudioCompilerProfiles", "dusk")));
		light.argumentPresets.push_back(argumentPreset(QStringLiteral("relight-author"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Relight author"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Records an optional author name in METADATA inside .relight (requires -relight)."), {QStringLiteral("-relight_author")}, true, QCoreApplication::translate("SlopStudioCompilerProfiles", "Author Name")));
		light.argumentPresets.push_back(argumentPreset(QStringLiteral("deluxemap"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Generate deluxemaps"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Generates average light-direction maps alongside lightmaps."), {QStringLiteral("-deluxemap")}));
		light.argumentPresets.push_back(argumentPreset(QStringLiteral("hdr"), QCoreApplication::translate("SlopStudioCompilerProfiles", "HDR RGB9E5 lightmaps and lightgrid"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Stores linear HDR RGB9E5 lightmap pages (Q3_LIGHTMAPS_HDR) and dynamic-entity lightgrid samples (Q3_LIGHTGRID_HDR) inside the .relight container (requires -relight)."), {QStringLiteral("-hdr")}));
		light.argumentPresets.push_back(argumentPreset(QStringLiteral("lightmapsize"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Lightmap page size"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Sets the power-of-two lightmap page dimension in pixels."), {QStringLiteral("-lightmapsize")}, true, QCoreApplication::translate("SlopStudioCompilerProfiles", "256")));
		profiles.push_back(light);

		CompilerProfileDescriptor convert = compilerProfile(
			QStringLiteral("slopmap3-convert"),
			QStringLiteral("slopmap3"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "SlopMap3 convert"),
			QStringLiteral("idTech3"),
			QStringLiteral("convert"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Quake III BSP or .map source"),
			{QStringLiteral("bsp"), QStringLiteral("map")},
			QString(),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Converts a BSP or .map through SlopMap3; the destination depends on the requested -format."),
			{},
			true);
		convert.leadingStageArgument = QStringLiteral("-convert");
		// ConvertBSPMain names its output from the chosen -format (tools/quake3/q3map2/convert_bsp.cpp).
		convert.defaultOutputMode = CompilerDefaultOutputMode::Unknown;
		convert.argumentPresets = slopmap3Presets();
		convert.argumentPresets.push_back(argumentPreset(QStringLiteral("format-map"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Decompile to .map"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Converts a BSP back to a standard .map source file."), {QStringLiteral("-format"), QStringLiteral("map")}));
		convert.argumentPresets.push_back(argumentPreset(QStringLiteral("format-map-bp"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Decompile to Brush Primitives .map"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Converts a BSP back to a Brush Primitives .map source file."), {QStringLiteral("-format"), QStringLiteral("map_bp")}));
		convert.argumentPresets.push_back(argumentPreset(QStringLiteral("format-ase"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Convert to ASE model"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Converts BSP world geometry into an ASCII Scene Export (.ase) mesh."), {QStringLiteral("-format"), QStringLiteral("ase")}));
		convert.argumentPresets.push_back(argumentPreset(QStringLiteral("format-obj"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Convert to OBJ model"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Converts BSP world geometry into a Wavefront (.obj) mesh."), {QStringLiteral("-format"), QStringLiteral("obj")}));
		profiles.push_back(convert);

		CompilerProfileDescriptor pk3 = compilerProfile(
			QStringLiteral("slopmap3-pk3"),
			QStringLiteral("slopmap3"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "SlopMap3 auto-package"),
			QStringLiteral("idTech3"),
			QStringLiteral("package"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Quake III BSP"),
			{QStringLiteral("bsp")},
			QStringLiteral("pk3"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Collects the assets a BSP references into an automatic pk3 package."),
			{},
			true);
		pk3.leadingStageArgument = QStringLiteral("-pk3");
		// pk3BSPMain writes "<engine path>/<name>_autopacked.pk3" (tools/quake3/q3map2/autopk3.cpp).
		pk3.defaultOutputMode = CompilerDefaultOutputMode::Unknown;
		pk3.argumentPresets = slopmap3Presets();
		profiles.push_back(pk3);
	}

	{
		// QuakeC game code. A QuakeC compiler run with no arguments compiles the progs.src in its
		// working folder, and writes the progs file that progs.src names first; FTEQCC also takes
		// "-srcfile <file>" for another source and "-o <file>" for another output
		// (FTEQCC's engine/qclib/qccmain.c, QCC_PR_CommandLinePrecompilerOptions and QCC_main).
		// GMQCC reads progs.src the same way and takes -o; whether it names another source is not
		// confirmed, so it compiles progs.src only. FrikQCC's switches are not confirmed either.
		CompilerProfileDescriptor fteqcc = compilerProfile(
			QStringLiteral("quakec-fteqcc"),
			QStringLiteral("fteqcc"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "FTEQCC progs"),
			QStringLiteral("idTech2"),
			QStringLiteral("qcc"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "QuakeC progs.src"),
			{QStringLiteral("src")},
			QStringLiteral("dat"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Compiles QuakeC game code, a progs.src and the .qc files it lists, into the progs file it names with FTEQCC."),
			{},
			true);
		fteqcc.inputArgumentStyle = CompilerInputArgumentStyle::WorkingDirectoryOnly;
		fteqcc.inputArgumentFlag = QStringLiteral("-srcfile");
		fteqcc.defaultInputFileName = QStringLiteral("progs.src");
		fteqcc.outputArgumentStyle = CompilerOutputArgumentStyle::Flag;
		fteqcc.outputArgumentFlag = QStringLiteral("-o");
		fteqcc.defaultOutputMode = CompilerDefaultOutputMode::DeclaredBySource;
		fteqcc.argumentPresets = quakecPresets();
		// FTEQCC writes the line numbers for a debugger beside the progs, "<progs>.lno"
		// (engine/qclib/qccmain.c, after "Compile finished"); seen from a real build, 2026-11-26.
		fteqcc.relatedOutputExtensions = {QStringLiteral("lno")};
		// FTEQCC's message forms (engine/qclib/qcc_pr_lex.c, QCC_PR_PrintWarning and
		// QCC_PR_ParseError): "file:line: level[ id]: message", "file(line) : level[ id]: message"
		// with -msvcstyle, and ":: level[ id]: message" for a problem with no file, where the
		// generic rules would take a word of the message for the file. The level is error, werror
		// (a warning made an error) or warning; the id is a letter and digits (" Q302", " F307").
		// Checked against a Linux FTEQCC run through WSL on 2026-11-26; the lines it printed are
		// pinned in compiler_profiles_smoke_test.cpp. It prints no column.
		fteqcc.diagnosticPatterns = {
			QStringLiteral(R"re(^(?<file>(?:[A-Za-z]:)?[^:()\r\n]+?):(?<line>\d+): (?<level>error|werror|warning)(?: [A-Z]+\d+)?: (?<message>.+)$)re"),
			QStringLiteral(R"re(^(?<file>(?:[A-Za-z]:)?[^:()\r\n]+?)\((?<line>\d+)\) : (?<level>error|werror|warning)(?: [A-Z]+\d+)?: (?<message>.+)$)re"),
			QStringLiteral(R"re(^:: (?<level>error|werror|warning)(?: [A-Z]+\d+)?: (?<message>.+)$)re"),
		};
		profiles.push_back(fteqcc);

		CompilerProfileDescriptor gmqcc = fteqcc;
		// GMQCC's own message forms and side files are not confirmed: the generic rules read them.
		gmqcc.relatedOutputExtensions.clear();
		gmqcc.diagnosticPatterns.clear();
		gmqcc.id = QStringLiteral("quakec-gmqcc");
		gmqcc.toolId = QStringLiteral("gmqcc");
		gmqcc.displayName = QCoreApplication::translate("SlopStudioCompilerProfiles", "GMQCC progs");
		gmqcc.description = QCoreApplication::translate("SlopStudioCompilerProfiles", "Compiles QuakeC game code from the progs.src in its folder into the progs file it names with GMQCC.");
		gmqcc.inputArgumentFlag.clear();
		profiles.push_back(gmqcc);

		CompilerProfileDescriptor frikqcc = gmqcc;
		frikqcc.id = QStringLiteral("quakec-frikqcc");
		frikqcc.toolId = QStringLiteral("frikqcc");
		frikqcc.displayName = QCoreApplication::translate("SlopStudioCompilerProfiles", "FrikQCC progs");
		frikqcc.description = QCoreApplication::translate("SlopStudioCompilerProfiles", "Compiles QuakeC game code from the progs.src in its folder into the progs file it names with FrikQCC.");
		frikqcc.outputArgumentStyle = CompilerOutputArgumentStyle::None;
		frikqcc.outputArgumentFlag.clear();
		frikqcc.argumentPresets.clear();
		profiles.push_back(frikqcc);
	}

	{
		// dmap is a console command of the Doom 3 engine, not a separate tool:
		// "dmap [options] mapfile" loads maps/<mapfile>.map through the game's
		// file system and writes <map>.proc, then the collision model <map>.cm
		// and the AAS navigation files <map>.aas* beside it in the game folder,
		// or <map>.lin when the map leaks (DOOM-3 neo/tools/compilers/dmap/
		// dmap.cpp Dmap, output.cpp WriteOutputFile, leakfile.cpp LeakFile,
		// neo/cm/CollisionModel_files.cpp; a9c49da5, GPL-3.0-or-later, read for
		// behaviour). So the program is the game, told on its command line where
		// its files are, to run dmap on the staged map and to quit.
		CompilerProfileDescriptor dmap = compilerProfile(
			QStringLiteral("idtech4-dmap"),
			QStringLiteral("idtech4-game"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "idTech4 dmap (game executable)"),
			QStringLiteral("idTech4"),
			QStringLiteral("dmap"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "idTech4 .map source"),
			{QStringLiteral("map")},
			QStringLiteral("proc"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Compiles a Doom 3, Quake 4, Prey or The Dark Mod map with the selected installation's own game executable, which must include the dmap command (Doom 3, dhewm3, RBDOOM-3-BFG, Quake 4, Prey and The Dark Mod do; the original Doom 3 BFG Edition does not). The game opens its window while it compiles and closes when dmap is done. Writes the .proc, the .cm collision model and the .aas navigation files beside the map."),
			{},
			true);
		dmap.programSource = CompilerProgramSource::GameInstallation;
		dmap.inputArgumentStyle = CompilerInputArgumentStyle::GameRelativePath;
		dmap.leadingStageArgument = QStringLiteral("+dmap");
		dmap.trailingArguments = {QStringLiteral("+quit")};
		dmap.defaultOutputMode = CompilerDefaultOutputMode::DerivedFromInput;
		dmap.relatedOutputExtensions = {QStringLiteral("cm"), QStringLiteral("lin")};
		dmap.stagedCompanionInputExtensions = {QStringLiteral("script")};
		dmap.argumentPresets = idTech4DmapPresets();
		profiles.push_back(dmap);
	}

	{
		CompilerProfileDescriptor acs = compilerProfile(
			QStringLiteral("acs-compile"),
			QStringLiteral("acs-acc"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "ACS script compile (ACC)"),
			QStringLiteral("idTech1"),
			QStringLiteral("acs"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "ACS script (.acs)"),
			{QStringLiteral("acs")},
			QStringLiteral("o"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Compiles a Hexen/ZDoom Action Code Script (.acs) into a BEHAVIOR bytecode object (.o)."),
			{},
			true);
		acs.outputArgumentStyle = CompilerOutputArgumentStyle::Positional;
		acs.defaultOutputMode = CompilerDefaultOutputMode::DerivedFromInput;
		profiles.push_back(acs);

		CompilerProfileDescriptor q3lcc = compilerProfile(
			QStringLiteral("q3-lcc-compile"),
			QStringLiteral("q3-lcc"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Quake III QVM C compile (q3lcc)"),
			QStringLiteral("idTech3"),
			QStringLiteral("lcc"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Quake III C source (.c)"),
			{QStringLiteral("c")},
			QStringLiteral("asm"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Compiles a Quake III game-logic C translation unit into QVM assembly (.asm)."),
			{QStringLiteral("-DQ3_VM"), QStringLiteral("-S"), QStringLiteral("-Wf-target=bytecode"), QStringLiteral("-Wf-g")},
			true);
		q3lcc.outputArgumentStyle = CompilerOutputArgumentStyle::Flag;
		q3lcc.outputArgumentFlag = QStringLiteral("-o");
		q3lcc.defaultOutputMode = CompilerDefaultOutputMode::DerivedFromInput;
		profiles.push_back(q3lcc);

		CompilerProfileDescriptor q3asm = compilerProfile(
			QStringLiteral("q3-asm-link"),
			QStringLiteral("q3-asm"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Quake III QVM link (q3asm)"),
			QStringLiteral("idTech3"),
			QStringLiteral("q3asm"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "QVM linker response file (.q3asm)"),
			{QStringLiteral("q3asm")},
			QStringLiteral("qvm"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Assembles and links QVM assembly files listed in a .q3asm file into a .qvm module."),
			{},
			true);
		q3asm.leadingStageArgument = QStringLiteral("-f");
		q3asm.outputArgumentStyle = CompilerOutputArgumentStyle::Flag;
		q3asm.outputArgumentFlag = QStringLiteral("-o");
		q3asm.defaultOutputMode = CompilerDefaultOutputMode::DerivedFromInput;
		profiles.push_back(q3asm);

		CompilerProfileDescriptor studio = compilerProfile(
			QStringLiteral("goldsrc-studiomdl-compile"),
			QStringLiteral("goldsrc-studiomdl"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "GoldSrc StudioMDL compile"),
			QStringLiteral("GoldSrc"),
			QStringLiteral("studiomdl"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "GoldSrc model QC script (.qc)"),
			{QStringLiteral("qc")},
			QStringLiteral("mdl"),
			QCoreApplication::translate("SlopStudioCompilerProfiles", "Compiles SMD reference meshes, animations, and a .qc script into a GoldSrc .mdl model."),
			{},
			true);
		studio.defaultOutputMode = CompilerDefaultOutputMode::DeclaredBySource;
		profiles.push_back(studio);
	}

	for (CompilerProfileDescriptor& descriptor : profiles) {
		descriptor.outputPathArgumentSupported = descriptor.outputArgumentStyle != CompilerOutputArgumentStyle::None;
	}
	return profiles;
}

QVector<CompilerArgumentPreset> compilerArgumentPresetsForProfile(const QString& profileId)
{
	CompilerProfileDescriptor descriptor;
	if (!compilerProfileForId(profileId, &descriptor)) {
		return {};
	}
	return descriptor.argumentPresets;
}

bool compilerArgumentPresetForId(const QString& profileId, const QString& presetId, CompilerArgumentPreset* out)
{
	const QString normalized = normalizedId(presetId);
	for (const CompilerArgumentPreset& preset : compilerArgumentPresetsForProfile(profileId)) {
		if (normalizedId(preset.id) == normalized) {
			if (out) {
				*out = preset;
			}
			return true;
		}
	}
	return false;
}

QStringList compilerProfileIds()
{
	QStringList ids;
	for (const CompilerProfileDescriptor& descriptor : compilerProfileDescriptors()) {
		ids.push_back(descriptor.id);
	}
	return ids;
}

bool compilerProfileForId(const QString& id, CompilerProfileDescriptor* out)
{
	const QString normalized = normalizedId(id);
	for (const CompilerProfileDescriptor& descriptor : compilerProfileDescriptors()) {
		if (normalizedId(descriptor.id) == normalized) {
			if (out) {
				*out = descriptor;
			}
			return true;
		}
	}
	if (normalized == customProgramCompilerProfileId()) {
		if (out) {
			*out = customProgramCompilerProfile();
		}
		return true;
	}
	return false;
}

QString customProgramCompilerProfileId()
{
	return QStringLiteral("custom-program");
}

CompilerProfileDescriptor customProgramCompilerProfile()
{
	// Any game's: the program, its arguments, its folder and what it writes come from the stage
	// (CompilerCommandRequest::userProgram and the fields after it).
	CompilerProfileDescriptor profile = compilerProfile(
		customProgramCompilerProfileId(),
		customProgramCompilerProfileId(),
		QCoreApplication::translate("SlopStudioCompilerProfiles", "Custom program"),
		QString(),
		QStringLiteral("program"),
		QCoreApplication::translate("SlopStudioCompilerProfiles", "Any file, or none"),
		{},
		QString(),
		QCoreApplication::translate("SlopStudioCompilerProfiles", "Runs a program of your own with your arguments in your folder: make, cmake --build, a Quake III game.bat that runs q3lcc and q3asm, or ZDoom's acc. Its output is read for problems like a compiler's, and the files you name are checked and registered."),
		{},
		false);
	profile.programSource = CompilerProgramSource::UserProgram;
	profile.defaultOutputMode = CompilerDefaultOutputMode::NoArtifact;
	return profile;
}

bool compilerProfileRunsUserProgram(const QString& profileId)
{
	return normalizedId(profileId) == customProgramCompilerProfileId();
}

bool compilerProfileRunsGame(const QString& profileId)
{
	CompilerProfileDescriptor profile;
	return compilerProfileForId(profileId, &profile) && profile.programSource == CompilerProgramSource::GameInstallation;
}

QString idTech4DmapStagingRoot(const QString& inputPath)
{
	if (inputPath.trimmed().isEmpty()) {
		return {};
	}
	return QDir::cleanPath(QDir(QFileInfo(inputPath).absolutePath()).filePath(QStringLiteral(".slopstudio/dmap")));
}

namespace {

bool sameCleanPath(const QString& left, const QString& right)
{
	if (left.isEmpty() || right.isEmpty()) {
		return false;
	}
#if defined(Q_OS_WIN)
	return QDir::cleanPath(left).compare(QDir::cleanPath(right), Qt::CaseInsensitive) == 0;
#else
	return QDir::cleanPath(left) == QDir::cleanPath(right);
#endif
}

// The game's command line, the map staging and the outputs of a profile whose
// program is the game itself (idTech4 dmap). Doom 3-engine games read +set on
// their command line before the file system starts (idCommonLocal::
// StartupVariable) and run the other + commands once started (DOOM-3
// neo/framework/Common.cpp, a9c49da5, GPL-3.0-or-later, read for behaviour).
// fs_savepath and fs_devpath both point at the staging root, because dmap
// writes the .proc through the save path and the collision and AAS files
// through the dev path (idFileSystemLocal::OpenFileWrite's base path
// argument), and both are on the search path the map is read from. The
// game's configuration and console log land there too, so the user's own
// configuration and the installation are left alone.
void planGameInstallationCommand(const CompilerCommandRequest& request, CompilerCommandPlan* plan, QStringList* setupArguments)
{
	const GameInstallationProfile& installation = request.gameInstallation;
	if (installation.rootPath.trimmed().isEmpty()) {
		plan->errors << QCoreApplication::translate("SlopStudioCompilerProfiles", "Choose a Doom 3, Quake 4, Prey or The Dark Mod installation: dmap runs inside the game.");
		return;
	}
	if (installation.engineFamily != GameEngineFamily::IdTech4 && installation.engineFamily != GameEngineFamily::Unknown) {
		plan->errors << QCoreApplication::translate("SlopStudioCompilerProfiles", "The installation %1 is %2; dmap needs an idTech4 installation.")
			.arg(installation.displayName, gameEngineFamilyDisplayName(installation.engineFamily));
		return;
	}
	const QString root = QDir::cleanPath(QFileInfo(installation.rootPath).absoluteFilePath());
	if (!QFileInfo(root).isDir()) {
		plan->errors << QCoreApplication::translate("SlopStudioCompilerProfiles", "The installation folder does not exist: %1").arg(QDir::toNativeSeparators(root));
		return;
	}
	// The game the user chose, not another one found on PATH in its place.
	const QString executable = normalizedInstallationPath(installation.executablePath, installation.rootPath);
	if (!executable.isEmpty() && !QFileInfo(executable).isFile()) {
		plan->errors << QCoreApplication::translate("SlopStudioCompilerProfiles", "The installation's game executable does not exist: %1").arg(QDir::toNativeSeparators(executable));
		return;
	}
	if (executable.isEmpty() && plan->executableAvailable) {
		plan->warnings << QCoreApplication::translate("SlopStudioCompilerProfiles", "The installation names no game executable, so dmap runs %1. Set the installation's executable to choose the game.").arg(QDir::toNativeSeparators(plan->program));
	}

	QString baseDirectory = defaultGameDirectory(installation);
	if (baseDirectory.isEmpty()) {
		baseDirectory = QStringLiteral("base");
	}
	const QString mod = request.gameModDirectory.trimmed();
	const QString gameDirectory = mod.isEmpty() ? baseDirectory : mod;
	static const QRegularExpression folderName(QStringLiteral("^[A-Za-z0-9_][A-Za-z0-9_.-]{0,63}$"));
	if (!folderName.match(gameDirectory).hasMatch() || gameDirectory.contains(QStringLiteral(".."))) {
		plan->errors << QCoreApplication::translate("SlopStudioCompilerProfiles", "The game folder must be a single folder name: %1").arg(gameDirectory);
		return;
	}

	const QFileInfo input(plan->inputPath);
	// The game's console splits commands at spaces, so a map name with one
	// would reach dmap as two words.
	static const QRegularExpression mapFileName(QStringLiteral("^[A-Za-z0-9_][A-Za-z0-9_.-]*\\.map$"), QRegularExpression::CaseInsensitiveOption);
	if (plan->inputPath.isEmpty()) {
		return;
	}
	if (!mapFileName.match(input.fileName()).hasMatch()) {
		plan->errors << QCoreApplication::translate("SlopStudioCompilerProfiles", "dmap needs a .map file whose name has only letters, digits, dots, hyphens and underscores: %1").arg(input.fileName());
		return;
	}

	CompilerGameStaging& staging = plan->gameStaging;
	staging.rootPath = request.gameStagingRootPath.trimmed().isEmpty()
		? idTech4DmapStagingRoot(plan->inputPath)
		: QDir::cleanPath(QFileInfo(request.gameStagingRootPath).absoluteFilePath());
	staging.gameDirectory = gameDirectory;
	staging.outputDirectory = QDir::cleanPath(QDir(staging.rootPath).filePath(gameDirectory + QStringLiteral("/maps")));
	staging.outputPrefix = input.completeBaseName() + QLatin1Char('.');
	staging.requiredOutputName = input.completeBaseName() + QStringLiteral(".proc");
	staging.consoleLogPath = QDir::cleanPath(QDir(staging.rootPath).filePath(gameDirectory + QStringLiteral("/qconsole.log")));
	const QString stagedMap = QDir(staging.outputDirectory).filePath(input.fileName());
	if (!sameCleanPath(stagedMap, plan->inputPath)) {
		// The map is copied in, and what dmap writes is copied back beside it.
		staging.inputs.push_back({plan->inputPath, stagedMap});
		for (const QString& extension : plan->profile.stagedCompanionInputExtensions) {
			const QString companion = siblingPath(plan->inputPath, extension);
			if (QFileInfo(companion).isFile()) {
				staging.inputs.push_back({companion, QDir(staging.outputDirectory).filePath(QFileInfo(companion).fileName())});
			}
		}
		staging.collectDirectory = QDir::cleanPath(input.absolutePath());
	}

	*setupArguments = {
		QStringLiteral("+set"), QStringLiteral("fs_basepath"), QDir::toNativeSeparators(root),
		QStringLiteral("+set"), QStringLiteral("fs_savepath"), QDir::toNativeSeparators(staging.rootPath),
		QStringLiteral("+set"), QStringLiteral("fs_devpath"), QDir::toNativeSeparators(staging.rootPath),
	};
	if (!mod.isEmpty()) {
		*setupArguments << QStringLiteral("+set") << QStringLiteral("fs_game") << mod;
	}
	// A window rather than the whole screen, and the console log flushed line
	// by line into the staging folder, where the run reads it.
	*setupArguments << QStringLiteral("+set") << QStringLiteral("r_fullscreen") << QStringLiteral("0")
		<< QStringLiteral("+set") << QStringLiteral("logFile") << QStringLiteral("2");

	plan->knownIssueNotes << QCoreApplication::translate("SlopStudioCompilerProfiles", "dmap runs inside the game: its window opens while the map compiles and closes when dmap is done. The executable must include the dmap command; the original Doom 3 BFG Edition's does not.");
	if (!staging.collectDirectory.isEmpty()) {
		plan->knownIssueNotes << QCoreApplication::translate("SlopStudioCompilerProfiles", "The map is staged in %1 for the game to read, and what dmap writes is copied back beside the map.").arg(QDir::toNativeSeparators(staging.outputDirectory));
	}
}

} // namespace

namespace {

// A custom-program stage's program: an absolute path; a path with a folder in it, from the
// working folder; a bare name, the file of that name in the working folder (a game.bat beside
// the game code), else the program PATH finds (make, cmake, acc). Empty when there is none.
QString resolveUserProgram(const QString& typed, const QString& workingDirectory)
{
	const QString program = typed.trimmed();
	if (program.isEmpty()) {
		return {};
	}
	const QFileInfo info(program);
	if (info.isAbsolute()) {
		return info.isFile() ? QDir::cleanPath(info.absoluteFilePath()) : QString();
	}
	const QString local = QDir::cleanPath(QDir(workingDirectory).absoluteFilePath(program));
	if (program.contains(QLatin1Char('/')) || program.contains(QLatin1Char('\\'))) {
		return QFileInfo(local).isFile() ? local : QString();
	}
	if (QFileInfo(local).isFile()) {
		return local;
	}
	const QString found = QStandardPaths::findExecutable(program);
	return found.isEmpty() ? QString() : QDir::cleanPath(found);
}

// The plan of a stage that runs the user's own program (CompilerProgramSource::UserProgram):
// the program and arguments exactly as given, in the folder given, with the outputs given.
// Workflow reference: TrenchBroom's compilation profiles run a tool task's program with its
// parameters in the profile's working directory (CompilationRunToolTaskRunner in
// lib/TbUiLib/src/CompilationRunner.cpp, v2026.2 at 4c756be1, GPL-3.0-or-later), and NetRadiant
// Custom's build menu runs any command line (radiant/build.cpp at 449778b3, GPL-2.0-or-later).
// Original implementation over SlopStudio's compiler runner; see docs/CREDITS.md.
void planUserProgramCommand(const CompilerCommandRequest& request, CompilerCommandPlan* plan)
{
	plan->inputPath = absoluteCleanPath(request.inputPath);
	const QString root = request.workspaceRootPath.trimmed();
	QString folder = request.workingDirectory.trimmed();
	if (folder.isEmpty()) {
		folder = !plan->inputPath.isEmpty() ? QFileInfo(plan->inputPath).absolutePath() : (!root.isEmpty() ? root : QDir::currentPath());
	} else if (QFileInfo(folder).isRelative() && !root.isEmpty()) {
		folder = QDir(root).absoluteFilePath(folder);
	}
	plan->workingDirectory = absoluteCleanPath(folder);
	if (!QFileInfo(plan->workingDirectory).isDir()) {
		plan->warnings << QCoreApplication::translate("SlopStudioCompilerProfiles", "The working folder %1 does not exist yet; the stage cannot start until it does.")
			.arg(QDir::toNativeSeparators(plan->workingDirectory));
	}

	const QString typed = request.userProgram.trimmed();
	const QString program = resolveUserProgram(typed, plan->workingDirectory);
	plan->toolFound = true;
	plan->tool.descriptor.id = customProgramCompilerProfileId();
	plan->tool.descriptor.integrationId = customProgramCompilerProfileId();
	plan->tool.descriptor.displayName = typed.isEmpty() ? plan->profile.displayName : QFileInfo(typed).fileName();
	plan->tool.descriptor.role = plan->profile.displayName;
	plan->tool.descriptor.versionProbeSupported = false;
	plan->tool.executableAvailable = !program.isEmpty();
	plan->tool.executablePath = program;
	plan->executableAvailable = !program.isEmpty();
	plan->program = program.isEmpty() ? typed : program;
	if (typed.isEmpty()) {
		plan->errors << QCoreApplication::translate("SlopStudioCompilerProfiles", "Name the program this stage runs.");
	} else if (program.isEmpty()) {
		plan->warnings << QCoreApplication::translate("SlopStudioCompilerProfiles", "The program %1 was not found in the working folder or on PATH, so the stage can be reviewed but not run.").arg(typed);
	}
	plan->arguments = request.extraArguments;

	for (const QString& pattern : request.userDiagnosticPatterns) {
		if (pattern.trimmed().isEmpty()) {
			continue;
		}
		const QRegularExpression expression(pattern);
		if (!expression.isValid()) {
			plan->errors << QCoreApplication::translate("SlopStudioCompilerProfiles", "The diagnostic pattern %1 is not a regular expression: %2").arg(pattern, expression.errorString());
			continue;
		}
		plan->profile.diagnosticPatterns << pattern;
	}

	for (const QString& output : request.userOutputPaths) {
		if (output.trimmed().isEmpty()) {
			continue;
		}
		const QString path = QDir::cleanPath(QDir(plan->workingDirectory).absoluteFilePath(output.trimmed()));
		if (plan->expectedOutputPath.isEmpty()) {
			plan->expectedOutputPath = path;
		} else if (path != plan->expectedOutputPath && !plan->additionalExpectedOutputPaths.contains(path)) {
			plan->additionalExpectedOutputPaths << path;
		}
	}
	plan->expectedOutputKnown = !plan->expectedOutputPath.isEmpty();
	if (!request.outputPath.trimmed().isEmpty()) {
		plan->warnings << QCoreApplication::translate("SlopStudioCompilerProfiles", "A custom program is told where to write by its own arguments; the requested output path is not passed to it.");
	}
}

} // namespace

bool addQuake2BspTarget(CompilerCommandRequest* request)
{
	if (!request || normalizedId(request->profileId) != QStringLiteral("slopmap2-bsp")) {
		return false;
	}
	// qbsp's target switches (external/compilers/slopmap2/src/qbsp/qbsp.cc,
	// game_target_group, and -q2rtx, which implies -q2bsp). One the user gave
	// stands: a second target would contradict it.
	static const QStringList targets {QStringLiteral("-q2bsp"), QStringLiteral("-qbism"), QStringLiteral("-q2rtx"), QStringLiteral("-hlbsp"),
		QStringLiteral("-hexen2"), QStringLiteral("-bsp2"), QStringLiteral("-2psb")};
	for (const QString& argument : std::as_const(request->extraArguments)) {
		if (targets.contains(argument.trimmed(), Qt::CaseInsensitive)) {
			return false;
		}
	}
	request->extraArguments.prepend(QStringLiteral("-q2bsp"));
	return true;
}

CompilerCommandPlan buildCompilerCommandPlan(const CompilerCommandRequest& request)
{
	CompilerCommandPlan plan;
	const QString requestedProfileId = normalizedId(request.profileId);
	plan.profileFound = compilerProfileForId(requestedProfileId, &plan.profile);
	if (!plan.profileFound) {
		const QString renamed = renamedCompilerId(requestedProfileId);
		plan.errors << (renamed.isEmpty()
			? QCoreApplication::translate("SlopStudioCompilerProfiles", "Compiler profile is not known.")
			: QCoreApplication::translate("SlopStudioCompilerProfiles", "Compiler profile %1 was renamed %2 when SlopStudio moved to SlopMap2 and SlopMap3.").arg(requestedProfileId, renamed));
		plan.commandLine = compilerCommandLineText(plan.program, plan.arguments);
		return plan;
	}
	if (plan.profile.programSource == CompilerProgramSource::UserProgram) {
		planUserProgramCommand(request, &plan);
		plan.commandLine = compilerCommandLineText(plan.program, plan.arguments);
		return plan;
	}

	CompilerRegistryOptions registryOptions;
	registryOptions.workspaceRootPath = request.workspaceRootPath;
	registryOptions.extraSearchPaths = request.extraSearchPaths;
	registryOptions.executableOverrides = request.executableOverrides;
	registryOptions.probeVersions = false;
	const bool runsGame = plan.profile.programSource == CompilerProgramSource::GameInstallation;
	if (runsGame && !request.gameInstallation.executablePath.trimmed().isEmpty()) {
		// The installation's executable comes first: it is the game the user chose.
		registryOptions.executableOverrides.prepend({plan.profile.toolId, normalizedInstallationPath(request.gameInstallation.executablePath, request.gameInstallation.rootPath)});
	}
	const CompilerRegistrySummary registry = discoverCompilerTools(registryOptions);
	if (const CompilerToolDiscovery* tool = findTool(registry, plan.profile.toolId)) {
		plan.tool = *tool;
		plan.toolFound = true;
		plan.executableAvailable = tool->executableAvailable;
		plan.program = tool->executableAvailable ? tool->executablePath : displayProgramForMissingExecutable(plan.profile, *tool);
		if (!tool->executableAvailable) {
			plan.warnings << QCoreApplication::translate("SlopStudioCompilerProfiles", "Compiler executable was not found; command can be reviewed but not run yet.");
		}
		for (const QString& warning : tool->warnings) {
			plan.warnings << warning;
		}
	} else {
		plan.errors << QCoreApplication::translate("SlopStudioCompilerProfiles", "Compiler registry entry for this profile is missing.");
		plan.program = plan.profile.toolId;
	}

	const bool workingDirectoryOnly = plan.profile.inputArgumentStyle == CompilerInputArgumentStyle::WorkingDirectoryOnly;
	plan.inputPath = absoluteCleanPath(request.inputPath);
	if (plan.inputPath.isEmpty()) {
		if (plan.profile.inputRequired) {
			plan.errors << QCoreApplication::translate("SlopStudioCompilerProfiles", "Input path is required.");
		}
	} else {
		const QFileInfo inputInfo(plan.inputPath);
		if (!inputInfo.isFile()) {
			plan.errors << QCoreApplication::translate("SlopStudioCompilerProfiles", "Input file does not exist.");
		}
		if (!extensionMatches(plan.inputPath, plan.profile.inputExtensions)) {
			// A compiler that reads its whole source from a list file would read a map or a .qc as
			// that list, so for it a wrong file is an error rather than a warning.
			if (workingDirectoryOnly) {
				plan.errors << QCoreApplication::translate("SlopStudioCompilerProfiles", "This compiler reads a %1 file, and %2 is not one.")
					.arg(plan.profile.inputDescription, inputInfo.fileName());
			} else {
				plan.warnings << QCoreApplication::translate("SlopStudioCompilerProfiles", "Input extension does not match the profile's expected file type.");
			}
		}
	}

	plan.workingDirectory = request.workingDirectory.trimmed().isEmpty() ? defaultWorkingDirectory(plan.inputPath) : absoluteCleanPath(request.workingDirectory);
	if (workingDirectoryOnly && !plan.inputPath.isEmpty()) {
		// The tool finds its source, and the files the source lists, from its working folder.
		const QString inputFolder = QDir::cleanPath(QFileInfo(plan.inputPath).absolutePath());
		if (!request.workingDirectory.trimmed().isEmpty() && !sameFileName(plan.workingDirectory, inputFolder)) {
			plan.warnings << QCoreApplication::translate("SlopStudioCompilerProfiles", "This compiler reads its source from its working folder, so it runs in %1 rather than %2.")
				.arg(QDir::toNativeSeparators(inputFolder), QDir::toNativeSeparators(plan.workingDirectory));
		}
		plan.workingDirectory = inputFolder;
	}

	QStringList gameSetupArguments;
	if (runsGame) {
		planGameInstallationCommand(request, &plan, &gameSetupArguments);
		// The game starts in its own folder, where it finds its libraries.
		if (request.workingDirectory.trimmed().isEmpty() && plan.executableAvailable) {
			plan.workingDirectory = QDir::cleanPath(QFileInfo(plan.program).absolutePath());
		}
	}

	const bool outputArgumentSupported = plan.profile.outputArgumentStyle != CompilerOutputArgumentStyle::None;
	const QString requestedOutputPath = request.outputPath.trimmed().isEmpty() ? QString() : absoluteCleanPath(request.outputPath);
	const QString passedOutputPath = outputArgumentSupported ? requestedOutputPath : QString();

	if (!requestedOutputPath.isEmpty() && !outputArgumentSupported) {
		plan.warnings << QCoreApplication::translate("SlopStudioCompilerProfiles", "This compiler profile updates its input in place; the requested output path cannot be passed to the tool and will not be registered as the expected artifact.");
	}

	if (!passedOutputPath.isEmpty()) {
		plan.expectedOutputPath = passedOutputPath;
	} else {
		switch (plan.profile.defaultOutputMode) {
		case CompilerDefaultOutputMode::DerivedFromInput:
			plan.expectedOutputPath = defaultOutputPath(plan.inputPath, plan.profile.defaultOutputExtension);
			break;
		case CompilerDefaultOutputMode::InPlace:
			plan.expectedOutputPath = plan.inputPath;
			break;
		case CompilerDefaultOutputMode::WorkingDirectoryFile:
			plan.expectedOutputPath = QDir::cleanPath(QDir(plan.workingDirectory).filePath(plan.profile.defaultOutputFileName));
			plan.warnings << QCoreApplication::translate("SlopStudioCompilerProfiles", "No output path was requested, so this tool writes its default file (%1) into the working directory.").arg(plan.profile.defaultOutputFileName);
			break;
		case CompilerDefaultOutputMode::Unknown:
			plan.expectedOutputPath.clear();
			plan.expectedOutputKnown = false;
			plan.warnings << QCoreApplication::translate("SlopStudioCompilerProfiles", "This stage decides its own destination, so SlopStudio cannot predict or validate the output artifact.");
			break;
		case CompilerDefaultOutputMode::NoArtifact:
			plan.expectedOutputPath.clear();
			plan.expectedOutputKnown = false;
			break;
		case CompilerDefaultOutputMode::DeclaredBySource:
			plan.expectedOutputPath = compilerSourceDeclaredOutput(plan.inputPath);
			if (plan.expectedOutputPath.isEmpty()) {
				plan.expectedOutputKnown = false;
				if (!plan.inputPath.isEmpty() && QFileInfo(plan.inputPath).isFile()) {
					plan.warnings << QCoreApplication::translate("SlopStudioCompilerProfiles", "%1 names no output SlopStudio can read, so the compiled file cannot be predicted or checked.")
						.arg(QFileInfo(plan.inputPath).fileName());
				}
			}
			break;
		}
	}

	// Never let a derived output collapse onto the input: that would "validate" an untouched input file.
	if (plan.profile.defaultOutputMode != CompilerDefaultOutputMode::InPlace
		&& !plan.expectedOutputPath.isEmpty()
		&& !plan.inputPath.isEmpty()
		&& plan.expectedOutputPath == plan.inputPath) {
		plan.expectedOutputPath.clear();
		plan.expectedOutputKnown = false;
		plan.warnings << QCoreApplication::translate("SlopStudioCompilerProfiles", "The expected output path collapsed onto the input file, so the artifact destination is treated as unknown instead of validating an untouched input.");
	}

	plan.arguments.clear();
	plan.arguments += gameSetupArguments;
	if (!plan.profile.leadingStageArgument.isEmpty()) {
		plan.arguments << plan.profile.leadingStageArgument;
	}
	plan.arguments += plan.profile.defaultArguments;
	plan.arguments += request.extraArguments;
	if (plan.profile.outputArgumentStyle == CompilerOutputArgumentStyle::Flag && !plan.profile.outputArgumentAfterInput && !passedOutputPath.isEmpty()) {
		plan.arguments << plan.profile.outputArgumentFlag << passedOutputPath;
	}
	if (!plan.inputPath.isEmpty()) {
		switch (plan.profile.inputArgumentStyle) {
		case CompilerInputArgumentStyle::Positional:
			plan.arguments << plan.inputPath;
			break;
		case CompilerInputArgumentStyle::Flag:
			if (!plan.profile.inputArgumentFlag.isEmpty()) {
				plan.arguments << plan.profile.inputArgumentFlag;
			}
			plan.arguments << plan.inputPath;
			break;
		case CompilerInputArgumentStyle::WorkingDirectoryOnly: {
			// The working folder is the input's, so the default file needs no argument at all, and
			// another one is named as the tool would find it from there.
			const QString fileName = QFileInfo(plan.inputPath).fileName();
			if (!plan.profile.defaultInputFileName.isEmpty() && sameFileName(fileName, plan.profile.defaultInputFileName)) {
				break;
			}
			if (plan.profile.inputArgumentFlag.isEmpty()) {
				plan.errors << QCoreApplication::translate("SlopStudioCompilerProfiles", "%1 compiles the %2 in its folder and cannot be given another file. Rename %3, or use FTEQCC, which takes -srcfile.")
					.arg(plan.tool.descriptor.displayName.isEmpty() ? plan.profile.toolId : plan.tool.descriptor.displayName, plan.profile.defaultInputFileName, fileName);
			} else {
				plan.arguments << plan.profile.inputArgumentFlag << fileName;
			}
			break;
		}
		case CompilerInputArgumentStyle::GameRelativePath:
			// dmap opens maps/<file> through the game's file system.
			plan.arguments << QStringLiteral("maps/%1").arg(QFileInfo(plan.inputPath).fileName());
			break;
		}
	}
	if (plan.profile.outputArgumentStyle == CompilerOutputArgumentStyle::Positional && !passedOutputPath.isEmpty()) {
		plan.arguments << passedOutputPath;
	}
	if (plan.profile.outputArgumentStyle == CompilerOutputArgumentStyle::Flag && plan.profile.outputArgumentAfterInput && !passedOutputPath.isEmpty()) {
		plan.arguments << plan.profile.outputArgumentFlag << passedOutputPath;
	}
	plan.arguments += plan.profile.trailingArguments;

	const QString artifactBasePath = plan.expectedOutputPath.isEmpty() ? plan.inputPath : plan.expectedOutputPath;
	QString explicitRelightOutputPath;
	for (int i = 0; i + 1 < plan.arguments.size(); ++i) {
		const QString& arg = plan.arguments.at(i);
		if (arg.compare(QStringLiteral("-relight_out"), Qt::CaseInsensitive) == 0 ||
			arg.compare(QStringLiteral("-relightout"), Qt::CaseInsensitive) == 0) {
			const QString rawPath = plan.arguments.at(i + 1).trimmed();
			if (!rawPath.isEmpty()) {
				const QFileInfo outInfo(rawPath);
				explicitRelightOutputPath = outInfo.isAbsolute()
					? QDir::cleanPath(outInfo.absoluteFilePath())
					: QDir::cleanPath(QDir(plan.workingDirectory).absoluteFilePath(rawPath));
			}
		}
	}
	if (!explicitRelightOutputPath.isEmpty() && explicitRelightOutputPath != plan.expectedOutputPath &&
		!plan.additionalExpectedOutputPaths.contains(explicitRelightOutputPath)) {
		plan.additionalExpectedOutputPaths << explicitRelightOutputPath;
	}
	for (auto it = plan.profile.argumentTriggeredOutputExtensions.cbegin(); it != plan.profile.argumentTriggeredOutputExtensions.cend(); ++it) {
		if (!argumentsContain(plan.arguments, it.key())) {
			continue;
		}
		if (it.value().compare(QStringLiteral("relight"), Qt::CaseInsensitive) == 0 && !explicitRelightOutputPath.isEmpty()) {
			continue;
		}
		const QString path = siblingPath(artifactBasePath, it.value());
		if (!path.isEmpty() && path != plan.expectedOutputPath && !plan.additionalExpectedOutputPaths.contains(path)) {
			plan.additionalExpectedOutputPaths << path;
		}
	}
	for (const QString& extension : plan.profile.relatedOutputExtensions) {
		const QString path = siblingPath(artifactBasePath, extension);
		if (!path.isEmpty() && path != plan.expectedOutputPath && !plan.relatedOutputPaths.contains(path)) {
			plan.relatedOutputPaths << path;
		}
	}

	// A companion is written by the stage that writes the input, so while the input itself is not
	// built yet (a pipeline planned before its first run) a missing companion says nothing about
	// a leak; the stage re-plans after the BSP stage and reports it then.
	const bool inputBuilt = !plan.inputPath.isEmpty() && QFileInfo(plan.inputPath).isFile();
	for (const QString& extension : plan.profile.requiredCompanionInputExtensions) {
		const QString companion = siblingPath(plan.inputPath, extension);
		if (!inputBuilt || companion.isEmpty() || QFileInfo(companion).isFile()) {
			continue;
		}
		// Both BSP compilers skip or delete the portal file when the map leaks
		// (external/compilers/slopmap2/src/qbsp/outside.cc and
		// external/compilers/slopmap3/tools/quake3/q3map2/bsp.cpp), so this warning must not name
		// one of them: it fires for the SlopMap3 chain exactly as it does for the SlopMap2 chain.
		plan.warnings << QCoreApplication::translate("SlopStudioCompilerProfiles", "The %1 stage needs %2 beside its input, but that file is missing. This is usually the classic chain where the BSP stage found a leak, so no portal file was kept and the visibility stage cannot run.")
			.arg(plan.profile.stageId, QDir::toNativeSeparators(companion));
	}

	if (plan.profile.toolId.startsWith(QStringLiteral("slopmap2-"), Qt::CaseInsensitive)) {
		const QVector<CompilerKnownIssueDescriptor> profileIssues = compilerKnownIssuesForProfile(plan.profile.id);
		int highValueCount = 0;
		for (const CompilerKnownIssueDescriptor& issue : profileIssues) {
			if (issue.highValue) {
				++highValueCount;
			}
		}
		if (!profileIssues.isEmpty()) {
			// Informational only: tracking upstream issues must not make every SlopMap2 run a warning.
			plan.knownIssueNotes << QCoreApplication::translate("SlopStudioCompilerProfiles", "SlopMap2 known-issue checks active: %1 high-value issues inherited from ericw-tools are tracked for this profile.").arg(highValueCount);
		}
		plan.knownIssueWarnings += slopmap2KnownIssuePlanWarnings(plan.profile.id, plan.inputPath, plan.arguments);
		plan.warnings += plan.knownIssueWarnings;
		if (!request.skipPreflight && QFileInfo(plan.inputPath).suffix().compare(QStringLiteral("map"), Qt::CaseInsensitive) == 0) {
			QString preflightError;
			const QuakeMapPreflightReport preflight = inspectQuakeMapPreflightFile(plan.inputPath, &preflightError);
			if (!preflightError.isEmpty()) {
				plan.preflightWarnings << preflightError;
			}
			plan.preflightWarnings += preflight.warningMessages();
			plan.warnings += plan.preflightWarnings;
		}
	}

	plan.commandLine = compilerCommandLineText(plan.program, plan.arguments);
	return plan;
}

QString compilerSourceDeclaredOutput(const QString& sourcePath)
{
	// FTEQCC reads the first token of a classic progs.src as the output, resolved from the
	// progs.src's folder, after an optional "#!" line; a source that starts with a directive is
	// compiled as QuakeC ("new style"), naming its output with "#output" or "#pragma PROGS_DAT"
	// (engine/qclib/qccmain.c, QCC_main; qcc_pr_lex.c, the output and PROGS_DAT directives).
	QFile file(sourcePath);
	if (sourcePath.trimmed().isEmpty() || !file.open(QIODevice::ReadOnly)) {
		return {};
	}
	// A progs.src is a short list; the output always comes first.
	const QByteArray bytes = file.read(1024 * 1024);
	QStringDecoder decoder(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
	QString text = decoder(bytes);
	if (decoder.hasError()) {
		text = QString::fromLatin1(bytes);
	}
	const QDir folder = QFileInfo(sourcePath).absoluteDir();
	const auto resolve = [&folder](QString name) -> QString {
		name = name.trimmed();
		return name.isEmpty() ? QString() : QDir::cleanPath(folder.absoluteFilePath(name));
	};
	qsizetype at = 0;
	if (text.startsWith(QStringLiteral("#!"))) {
		at = text.indexOf(QLatin1Char('\n'));
		if (at < 0) {
			return {};
		}
	}
	const qsizetype size = text.size();
	for (;;) {
		while (at < size && text.at(at).isSpace()) {
			++at;
		}
		if (text.mid(at, 2) == QStringLiteral("//")) {
			const qsizetype end = text.indexOf(QLatin1Char('\n'), at);
			at = end < 0 ? size : end + 1;
		} else if (text.mid(at, 2) == QStringLiteral("/*")) {
			const qsizetype end = text.indexOf(QStringLiteral("*/"), at + 2);
			at = end < 0 ? size : end + 2;
		} else {
			break;
		}
	}
	if (at >= size) {
		return {};
	}
	if (text.at(at) == QLatin1Char('#')) {
		static const QRegularExpression directive(QStringLiteral(R"re(^[ \t]*#[ \t]*(?:output|pragma[ \t]+PROGS_DAT)[ \t]+(?:"([^"\r\n]+)"|([^\s"]+)))re"),
			QRegularExpression::MultilineOption | QRegularExpression::CaseInsensitiveOption);
		// The last one wins, as each one replaces the destination when the compiler meets it.
		QString name;
		for (auto match = directive.globalMatch(text, at); match.hasNext();) {
			const QRegularExpressionMatch found = match.next();
			name = found.captured(1).isEmpty() ? found.captured(2) : found.captured(1);
		}
		return resolve(name);
	}
	if (text.at(at) == QLatin1Char('"')) {
		const qsizetype end = text.indexOf(QLatin1Char('"'), at + 1);
		return end < 0 ? QString() : resolve(text.mid(at + 1, end - at - 1));
	}
	qsizetype end = at;
	while (end < size && !text.at(end).isSpace() && text.mid(end, 2) != QStringLiteral("//")) {
		++end;
	}
	return resolve(text.mid(at, end - at));
}

QString findCompilerProfileInput(const CompilerProfileDescriptor& profile, const QStringList& rootPaths, int maxEntries, const std::function<bool()>& cancelled)
{
	if (!profile.inputRequired || maxEntries <= 0) {
		return {};
	}
	int visited = 0;
	QSet<QString> seen;
	for (const QString& rootPath : rootPaths) {
		if (rootPath.trimmed().isEmpty()) {
			continue;
		}
		QStringList queue {QDir::cleanPath(QFileInfo(rootPath).absoluteFilePath())};
		while (!queue.isEmpty() && visited < maxEntries) {
			if (cancelled && cancelled()) {
				return {};
			}
			const QString directory = queue.takeFirst();
			const QString key = directory.toLower();
			if (seen.contains(key)) {
				continue;
			}
			seen.insert(key);
			const QFileInfoList entries = QDir(directory).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden,
				QDir::Name | QDir::IgnoreCase);
			QStringList folders;
			QString match;
			for (const QFileInfo& entry : entries) {
				if (++visited > maxEntries) {
					break;
				}
				if (entry.isDir()) {
					// Links could lead out of the project or round in a circle.
					if (!entry.isSymLink() && !isExcludedCodeDirectory(entry.filePath())) {
						folders << entry.absoluteFilePath();
					}
					continue;
				}
				if (!extensionMatches(entry.fileName(), profile.inputExtensions)) {
					continue;
				}
				// A folder's default source (progs.src) wins over its other sources.
				if (!profile.defaultInputFileName.isEmpty() && sameFileName(entry.fileName(), profile.defaultInputFileName)) {
					match = entry.absoluteFilePath();
					break;
				}
				if (match.isEmpty()) {
					match = entry.absoluteFilePath();
				}
			}
			if (!match.isEmpty()) {
				return QDir::cleanPath(match);
			}
			queue += folders;
		}
	}
	return {};
}

QString compilerCommandLineText(const QString& program, const QStringList& arguments)
{
	QStringList parts;
	if (!program.isEmpty()) {
		parts << quoteCommandPart(program);
	}
	for (const QString& argument : arguments) {
		parts << quoteCommandPart(argument);
	}
	return parts.join(' ');
}

QString compilerCommandPlanText(const CompilerCommandPlan& plan)
{
	QStringList lines;
	lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Compiler command plan");
	lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Profile: %1").arg(plan.profileFound ? plan.profile.id : QCoreApplication::translate("SlopStudioCompilerProfiles", "(unknown)"));
	if (plan.profileFound) {
		lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Tool: %1").arg(plan.profile.toolId);
		lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Stage: %1").arg(plan.profile.stageId);
		lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Engine: %1").arg(plan.profile.engineFamily);
	}
	lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "State: %1").arg(operationStateId(plan.state()));
	lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Runnable: %1").arg(plan.isRunnable() ? QCoreApplication::translate("SlopStudioCompilerProfiles", "yes") : QCoreApplication::translate("SlopStudioCompilerProfiles", "no"));
	lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Program: %1").arg(plan.program.isEmpty() ? QCoreApplication::translate("SlopStudioCompilerProfiles", "(not resolved)") : QDir::toNativeSeparators(plan.program));
	lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Working directory: %1").arg(QDir::toNativeSeparators(plan.workingDirectory));
	lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Input: %1").arg(QDir::toNativeSeparators(plan.inputPath));
	lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Expected output: %1").arg(plan.expectedOutputKnown ? QDir::toNativeSeparators(plan.expectedOutputPath) : QCoreApplication::translate("SlopStudioCompilerProfiles", "(unknown)"));
	for (const QString& output : plan.additionalExpectedOutputPaths) {
		lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Expected output: %1").arg(QDir::toNativeSeparators(output));
	}
	for (const QString& output : plan.relatedOutputPaths) {
		lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Related output (optional): %1").arg(QDir::toNativeSeparators(output));
	}
	lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Command line: %1").arg(plan.commandLine);
	if (plan.gameStaging.isActive()) {
		lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Game folder staging: %1").arg(QDir::toNativeSeparators(plan.gameStaging.outputDirectory));
		for (const CompilerFileCopy& copy : plan.gameStaging.inputs) {
			lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Staged before the run: %1 -> %2").arg(QDir::toNativeSeparators(copy.sourcePath), QDir::toNativeSeparators(copy.destinationPath));
		}
		if (!plan.gameStaging.collectDirectory.isEmpty()) {
			lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Outputs copied back to: %1").arg(QDir::toNativeSeparators(plan.gameStaging.collectDirectory));
		}
	}
	if (!plan.profile.argumentPresets.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Argument presets");
		for (const CompilerArgumentPreset& preset : plan.profile.argumentPresets) {
			lines << QStringLiteral("- %1 [%2]: %3%4")
				.arg(preset.displayName, preset.id, preset.arguments.join(' '), preset.requiresValue ? QStringLiteral(" <%1>").arg(preset.valuePlaceholder) : QString());
		}
	}
	if (!plan.knownIssueNotes.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Known issue notes");
		for (const QString& note : plan.knownIssueNotes) {
			lines << QStringLiteral("- %1").arg(note);
		}
	}
	if (!plan.knownIssueWarnings.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Known issue checks");
		for (const QString& warning : plan.knownIssueWarnings) {
			lines << QStringLiteral("- %1").arg(warning);
		}
	}
	if (!plan.preflightWarnings.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Preflight warnings");
		for (const QString& warning : plan.preflightWarnings) {
			lines << QStringLiteral("- %1").arg(warning);
		}
	}
	if (!plan.warnings.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Warnings");
		for (const QString& warning : plan.warnings) {
			lines << QStringLiteral("- %1").arg(warning);
		}
	}
	if (!plan.errors.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Errors");
		for (const QString& error : plan.errors) {
			lines << QStringLiteral("- %1").arg(error);
		}
	}
	return lines.join('\n');
}

CompilerCommandManifest compilerCommandManifestFromPlan(const CompilerCommandPlan& plan)
{
	CompilerCommandManifest manifest;
	manifest.manifestId = QUuid::createUuid().toString(QUuid::WithoutBraces);
	manifest.createdUtc = QDateTime::currentDateTimeUtc();
	manifest.profileId = plan.profileFound ? plan.profile.id : QString();
	manifest.toolId = plan.profileFound ? plan.profile.toolId : QString();
	manifest.stageId = plan.profileFound ? plan.profile.stageId : QString();
	manifest.engineFamily = plan.profileFound ? plan.profile.engineFamily : QString();
	manifest.runnable = plan.isRunnable();
	manifest.state = plan.state();
	manifest.program = plan.program;
	manifest.arguments = plan.arguments;
	manifest.commandLine = plan.commandLine;
	manifest.workingDirectory = plan.workingDirectory;
	manifest.environmentSubset = compilerEnvironmentSubset();
	manifest.knownIssueNotes = plan.knownIssueNotes;
	manifest.knownIssueWarnings = plan.knownIssueWarnings;
	manifest.preflightWarnings = plan.preflightWarnings;
	manifest.expectedOutputKnown = plan.expectedOutputKnown;
	manifest.gameStaging = plan.gameStaging;
	if (plan.profile.programSource == CompilerProgramSource::UserProgram) {
		manifest.diagnosticPatterns = plan.profile.diagnosticPatterns;
	}
	if (!plan.inputPath.isEmpty()) {
		manifest.inputPaths << plan.inputPath;
		manifest.inputHashes.push_back(compilerFileHash(plan.inputPath));
	}
	if (!plan.expectedOutputPath.isEmpty()) {
		manifest.expectedOutputPaths << plan.expectedOutputPath;
	}
	for (const QString& output : plan.additionalExpectedOutputPaths) {
		if (!manifest.expectedOutputPaths.contains(output)) {
			manifest.expectedOutputPaths << output;
		}
	}
	for (const QString& output : manifest.expectedOutputPaths) {
		manifest.outputHashes.push_back(compilerFileHash(output));
	}
	for (const QString& output : plan.relatedOutputPaths) {
		if (!manifest.optionalOutputPaths.contains(output) && !manifest.expectedOutputPaths.contains(output)) {
			manifest.optionalOutputPaths << output;
		}
	}
	manifest.warnings = plan.warnings;
	manifest.errors = plan.errors;

	manifest.taskLog.push_back(taskLogEntry(QStringLiteral("info"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Compiler command plan created.")));
	for (const QString& note : manifest.knownIssueNotes) {
		manifest.taskLog.push_back(taskLogEntry(QStringLiteral("info"), note));
	}
	if (!manifest.profileId.isEmpty()) {
		manifest.taskLog.push_back(taskLogEntry(QStringLiteral("info"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Profile: %1").arg(manifest.profileId)));
	}
	if (!manifest.program.isEmpty()) {
		manifest.taskLog.push_back(taskLogEntry(QStringLiteral("info"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Program: %1").arg(manifest.program)));
	}
	for (const QString& input : manifest.inputPaths) {
		manifest.taskLog.push_back(taskLogEntry(QStringLiteral("info"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Input: %1").arg(input)));
	}
	for (const QString& output : manifest.expectedOutputPaths) {
		manifest.taskLog.push_back(taskLogEntry(QStringLiteral("info"), QCoreApplication::translate("SlopStudioCompilerProfiles", "Expected output: %1").arg(output)));
	}
	for (const QString& warning : manifest.warnings) {
		manifest.taskLog.push_back(taskLogEntry(QStringLiteral("warning"), warning));
	}
	for (const QString& error : manifest.errors) {
		manifest.taskLog.push_back(taskLogEntry(QStringLiteral("error"), error));
	}
	manifest.taskLog.push_back(taskLogEntry(manifest.runnable ? QStringLiteral("info") : QStringLiteral("warning"), manifest.runnable ? QCoreApplication::translate("SlopStudioCompilerProfiles", "Plan is runnable.") : QCoreApplication::translate("SlopStudioCompilerProfiles", "Plan is not runnable yet.")));
	return manifest;
}

QJsonObject compilerGameStagingJson(const CompilerGameStaging& staging)
{
	return gameStagingJson(staging);
}

QJsonObject compilerCommandManifestJson(const CompilerCommandManifest& manifest)
{
	QJsonObject object;
	object.insert(QStringLiteral("schemaVersion"), manifest.schemaVersion);
	object.insert(QStringLiteral("manifestId"), manifest.manifestId);
	object.insert(QStringLiteral("createdUtc"), manifest.createdUtc.toUTC().toString(Qt::ISODate));
	if (manifest.startedUtc.isValid()) {
		object.insert(QStringLiteral("startedUtc"), manifest.startedUtc.toUTC().toString(Qt::ISODate));
	}
	if (manifest.finishedUtc.isValid()) {
		object.insert(QStringLiteral("finishedUtc"), manifest.finishedUtc.toUTC().toString(Qt::ISODate));
	}
	object.insert(QStringLiteral("profileId"), manifest.profileId);
	object.insert(QStringLiteral("toolId"), manifest.toolId);
	object.insert(QStringLiteral("stageId"), manifest.stageId);
	object.insert(QStringLiteral("engineFamily"), manifest.engineFamily);
	object.insert(QStringLiteral("runnable"), manifest.runnable);
	object.insert(QStringLiteral("state"), operationStateId(manifest.state));
	object.insert(QStringLiteral("exitCode"), manifest.exitCode);
	object.insert(QStringLiteral("durationMs"), QString::number(manifest.durationMs));
	object.insert(QStringLiteral("program"), manifest.program);
	object.insert(QStringLiteral("arguments"), stringArrayJson(manifest.arguments));
	object.insert(QStringLiteral("commandLine"), manifest.commandLine);
	object.insert(QStringLiteral("workingDirectory"), manifest.workingDirectory);
	object.insert(QStringLiteral("environmentSubset"), environmentSubsetJson(manifest.environmentSubset));
	object.insert(QStringLiteral("inputPaths"), stringArrayJson(manifest.inputPaths));
	object.insert(QStringLiteral("expectedOutputPaths"), stringArrayJson(manifest.expectedOutputPaths));
	object.insert(QStringLiteral("expectedOutputKnown"), manifest.expectedOutputKnown);
	object.insert(QStringLiteral("optionalOutputPaths"), stringArrayJson(manifest.optionalOutputPaths));
	object.insert(QStringLiteral("registeredOutputPaths"), stringArrayJson(manifest.registeredOutputPaths));
	if (manifest.gameStaging.isActive()) {
		object.insert(QStringLiteral("gameStaging"), gameStagingJson(manifest.gameStaging));
	}
	if (!manifest.diagnosticPatterns.isEmpty()) {
		object.insert(QStringLiteral("diagnosticPatterns"), stringArrayJson(manifest.diagnosticPatterns));
	}
	object.insert(QStringLiteral("inputHashes"), fileHashesJson(manifest.inputHashes));
	object.insert(QStringLiteral("outputHashes"), fileHashesJson(manifest.outputHashes));
	object.insert(QStringLiteral("diagnostics"), diagnosticsJson(manifest.diagnostics));
	object.insert(QStringLiteral("knownIssueNotes"), stringArrayJson(manifest.knownIssueNotes));
	object.insert(QStringLiteral("knownIssueWarnings"), stringArrayJson(manifest.knownIssueWarnings));
	object.insert(QStringLiteral("preflightWarnings"), stringArrayJson(manifest.preflightWarnings));
	object.insert(QStringLiteral("stdout"), manifest.stdoutText);
	object.insert(QStringLiteral("stderr"), manifest.stderrText);
	object.insert(QStringLiteral("warnings"), stringArrayJson(manifest.warnings));
	object.insert(QStringLiteral("errors"), stringArrayJson(manifest.errors));
	object.insert(QStringLiteral("taskLog"), taskLogJson(manifest.taskLog));
	return object;
}

QString compilerCommandManifestText(const CompilerCommandManifest& manifest)
{
	QStringList lines;
	lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Compiler command manifest");
	lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Schema: %1").arg(manifest.schemaVersion);
	lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Manifest ID: %1").arg(manifest.manifestId);
	lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Created UTC: %1").arg(manifest.createdUtc.toUTC().toString(Qt::ISODate));
	lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Profile: %1").arg(manifest.profileId.isEmpty() ? QCoreApplication::translate("SlopStudioCompilerProfiles", "(unknown)") : manifest.profileId);
	lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Tool: %1").arg(manifest.toolId.isEmpty() ? QCoreApplication::translate("SlopStudioCompilerProfiles", "(unknown)") : manifest.toolId);
	lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "State: %1").arg(operationStateId(manifest.state));
	lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Runnable: %1").arg(manifest.runnable ? QCoreApplication::translate("SlopStudioCompilerProfiles", "yes") : QCoreApplication::translate("SlopStudioCompilerProfiles", "no"));
	lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Exit code: %1").arg(manifest.exitCode >= 0 ? QString::number(manifest.exitCode) : QCoreApplication::translate("SlopStudioCompilerProfiles", "not run"));
	lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Duration: %1 ms").arg(manifest.durationMs >= 0 ? QString::number(manifest.durationMs) : QCoreApplication::translate("SlopStudioCompilerProfiles", "not run"));
	lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Command line: %1").arg(manifest.commandLine);
	lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Working directory: %1").arg(QDir::toNativeSeparators(manifest.workingDirectory));
	if (manifest.gameStaging.isActive()) {
		lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Game folder staging: %1").arg(QDir::toNativeSeparators(manifest.gameStaging.outputDirectory));
		if (!manifest.gameStaging.collectDirectory.isEmpty()) {
			lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Outputs copied back to: %1").arg(QDir::toNativeSeparators(manifest.gameStaging.collectDirectory));
		}
	}
	if (!manifest.environmentSubset.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Environment subset");
		for (auto it = manifest.environmentSubset.cbegin(); it != manifest.environmentSubset.cend(); ++it) {
			QString value = it.value();
			if (value.size() > 240) {
				value = QStringLiteral("%1...").arg(value.left(237));
			}
			lines << QStringLiteral("- %1=%2").arg(it.key(), value);
		}
	}
	if (!manifest.inputPaths.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Inputs");
		for (const QString& input : manifest.inputPaths) {
			lines << QStringLiteral("- %1").arg(QDir::toNativeSeparators(input));
		}
	}
	if (!manifest.expectedOutputPaths.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Expected outputs");
		for (const QString& output : manifest.expectedOutputPaths) {
			lines << QStringLiteral("- %1").arg(QDir::toNativeSeparators(output));
		}
	} else if (!manifest.expectedOutputKnown) {
		lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Expected outputs: (unknown for this stage)");
	}
	if (!manifest.optionalOutputPaths.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Related outputs (optional)");
		for (const QString& output : manifest.optionalOutputPaths) {
			lines << QStringLiteral("- %1").arg(QDir::toNativeSeparators(output));
		}
	}
	if (!manifest.registeredOutputPaths.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Registered outputs");
		for (const QString& output : manifest.registeredOutputPaths) {
			lines << QStringLiteral("- %1").arg(QDir::toNativeSeparators(output));
		}
	}
	if (!manifest.inputHashes.isEmpty() || !manifest.outputHashes.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "File hashes");
		for (const CompilerFileHash& hash : manifest.inputHashes) {
			lines << QStringLiteral("- %1 %2 %3")
				.arg(hash.exists ? QCoreApplication::translate("SlopStudioCompilerProfiles", "present") : QCoreApplication::translate("SlopStudioCompilerProfiles", "missing"), hash.sha256.isEmpty() ? QCoreApplication::translate("SlopStudioCompilerProfiles", "(no hash)") : hash.sha256, QDir::toNativeSeparators(hash.path));
		}
		for (const CompilerFileHash& hash : manifest.outputHashes) {
			lines << QStringLiteral("- %1 %2 %3")
				.arg(hash.exists ? QCoreApplication::translate("SlopStudioCompilerProfiles", "present") : QCoreApplication::translate("SlopStudioCompilerProfiles", "missing"), hash.sha256.isEmpty() ? QCoreApplication::translate("SlopStudioCompilerProfiles", "(no hash)") : hash.sha256, QDir::toNativeSeparators(hash.path));
		}
	}
	if (!manifest.diagnostics.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Diagnostics");
		for (const CompilerDiagnostic& diagnostic : manifest.diagnostics) {
			QString location;
			if (!diagnostic.filePath.isEmpty()) {
				location = QStringLiteral(" (%1:%2)").arg(QDir::toNativeSeparators(diagnostic.filePath)).arg(diagnostic.line);
			} else if (diagnostic.line > 0) {
				location = QStringLiteral(" (line %1)").arg(diagnostic.line);
			}
			lines << QStringLiteral("- [%1] %2: %3%4")
				.arg(diagnostic.channel.isEmpty() ? QStringLiteral("stdout") : diagnostic.channel, diagnostic.level, diagnostic.message, location);
		}
	}
	if (!manifest.knownIssueNotes.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Known issue notes");
		for (const QString& note : manifest.knownIssueNotes) {
			lines << QStringLiteral("- %1").arg(note);
		}
	}
	if (!manifest.knownIssueWarnings.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Known issue checks");
		for (const QString& warning : manifest.knownIssueWarnings) {
			lines << QStringLiteral("- %1").arg(warning);
		}
	}
	if (!manifest.preflightWarnings.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Preflight warnings");
		for (const QString& warning : manifest.preflightWarnings) {
			lines << QStringLiteral("- %1").arg(warning);
		}
	}
	if (!manifest.stdoutText.trimmed().isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Stdout");
		lines << manifest.stdoutText.trimmed();
	}
	if (!manifest.stderrText.trimmed().isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Stderr");
		lines << manifest.stderrText.trimmed();
	}
	if (!manifest.taskLog.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioCompilerProfiles", "Task log");
		for (const CompilerTaskLogEntry& entry : manifest.taskLog) {
			lines << QStringLiteral("- [%1] %2: %3").arg(entry.timestampUtc.toUTC().toString(Qt::ISODate), entry.level, entry.message);
		}
	}
	return lines.join('\n');
}

bool saveCompilerCommandManifest(const CompilerCommandManifest& manifest, const QString& path, QString* error)
{
	if (path.trimmed().isEmpty()) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioCompilerProfiles", "Manifest path is required.");
		}
		return false;
	}
	const QFileInfo info(path);
	const QString parentPath = info.absolutePath();
	if (!QDir().mkpath(parentPath)) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioCompilerProfiles", "Failed to create manifest directory: %1").arg(parentPath);
		}
		return false;
	}

	QSaveFile file(info.absoluteFilePath());
	if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		if (error) {
			*error = file.errorString();
		}
		return false;
	}
	const QByteArray bytes = QJsonDocument(compilerCommandManifestJson(manifest)).toJson(QJsonDocument::Indented);
	if (file.write(bytes) != bytes.size()) {
		if (error) {
			*error = file.errorString();
		}
		return false;
	}
	if (!file.commit()) {
		if (error) {
			*error = file.errorString();
		}
		return false;
	}
	return true;
}

bool loadCompilerCommandManifest(const QString& path, CompilerCommandManifest* manifest, QString* error)
{
	if (error) {
		error->clear();
	}
	if (manifest) {
		*manifest = {};
	}
	if (path.trimmed().isEmpty()) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioCompilerProfiles", "Manifest path is required.");
		}
		return false;
	}

	QFile file(path);
	if (!file.open(QIODevice::ReadOnly)) {
		if (error) {
			*error = file.errorString();
		}
		return false;
	}

	QJsonParseError parseError;
	const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
	if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioCompilerProfiles", "Compiler manifest JSON is invalid: %1").arg(parseError.errorString());
		}
		return false;
	}

	const QJsonObject object = document.object();
	CompilerCommandManifest loaded;
	loaded.schemaVersion = object.value(QStringLiteral("schemaVersion")).toInt(CompilerCommandManifest::kSchemaVersion);
	loaded.manifestId = object.value(QStringLiteral("manifestId")).toString();
	loaded.createdUtc = QDateTime::fromString(object.value(QStringLiteral("createdUtc")).toString(), Qt::ISODate).toUTC();
	loaded.startedUtc = QDateTime::fromString(object.value(QStringLiteral("startedUtc")).toString(), Qt::ISODate).toUTC();
	loaded.finishedUtc = QDateTime::fromString(object.value(QStringLiteral("finishedUtc")).toString(), Qt::ISODate).toUTC();
	loaded.profileId = object.value(QStringLiteral("profileId")).toString();
	loaded.toolId = object.value(QStringLiteral("toolId")).toString();
	loaded.stageId = object.value(QStringLiteral("stageId")).toString();
	loaded.engineFamily = object.value(QStringLiteral("engineFamily")).toString();
	loaded.runnable = object.value(QStringLiteral("runnable")).toBool();
	loaded.state = operationStateFromId(object.value(QStringLiteral("state")).toString());
	loaded.exitCode = object.value(QStringLiteral("exitCode")).toInt(-1);
	loaded.durationMs = object.value(QStringLiteral("durationMs")).toString(QStringLiteral("-1")).toLongLong();
	loaded.program = object.value(QStringLiteral("program")).toString();
	loaded.arguments = stringArrayFromJson(object.value(QStringLiteral("arguments")));
	loaded.commandLine = object.value(QStringLiteral("commandLine")).toString();
	loaded.workingDirectory = object.value(QStringLiteral("workingDirectory")).toString();
	loaded.environmentSubset = environmentSubsetFromJson(object.value(QStringLiteral("environmentSubset")));
	loaded.inputPaths = stringArrayFromJson(object.value(QStringLiteral("inputPaths")));
	loaded.expectedOutputPaths = stringArrayFromJson(object.value(QStringLiteral("expectedOutputPaths")));
	loaded.expectedOutputKnown = object.value(QStringLiteral("expectedOutputKnown")).toBool(true);
	loaded.optionalOutputPaths = stringArrayFromJson(object.value(QStringLiteral("optionalOutputPaths")));
	loaded.registeredOutputPaths = stringArrayFromJson(object.value(QStringLiteral("registeredOutputPaths")));
	loaded.gameStaging = gameStagingFromJson(object.value(QStringLiteral("gameStaging")));
	loaded.diagnosticPatterns = stringArrayFromJson(object.value(QStringLiteral("diagnosticPatterns")));
	loaded.inputHashes = fileHashesFromJson(object.value(QStringLiteral("inputHashes")));
	loaded.outputHashes = fileHashesFromJson(object.value(QStringLiteral("outputHashes")));
	loaded.diagnostics = diagnosticsFromJson(object.value(QStringLiteral("diagnostics")));
	loaded.knownIssueNotes = stringArrayFromJson(object.value(QStringLiteral("knownIssueNotes")));
	loaded.knownIssueWarnings = stringArrayFromJson(object.value(QStringLiteral("knownIssueWarnings")));
	loaded.preflightWarnings = stringArrayFromJson(object.value(QStringLiteral("preflightWarnings")));
	loaded.stdoutText = object.value(QStringLiteral("stdout")).toString();
	loaded.stderrText = object.value(QStringLiteral("stderr")).toString();
	loaded.warnings = stringArrayFromJson(object.value(QStringLiteral("warnings")));
	loaded.errors = stringArrayFromJson(object.value(QStringLiteral("errors")));
	loaded.taskLog = taskLogFromJson(object.value(QStringLiteral("taskLog")));
	if (loaded.manifestId.isEmpty()) {
		loaded.manifestId = QUuid::createUuid().toString(QUuid::WithoutBraces);
	}
	if (!loaded.createdUtc.isValid()) {
		loaded.createdUtc = QDateTime::currentDateTimeUtc();
	}
	if (manifest) {
		*manifest = loaded;
	}
	return true;
}

} // namespace slopstudio
