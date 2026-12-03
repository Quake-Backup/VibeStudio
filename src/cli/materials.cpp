#include "cli/materials.h"

#include "cli/render.h"

#include "core/idtech_image.h"
#include "core/material_classic.h"
#include "core/material_eval.h"
#include "core/material_graph.h"
#include "core/material_images.h"
#include "core/material_library.h"
#include "core/material_model.h"
#include "core/material_override.h"
#include "core/material_usage.h"
#include "core/material_render.h"
#include "core/material_script.h"
#include "core/material_video.h"
#include "core/package_archive.h"
#include "core/studio_query.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageWriter>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPainter>
#include <QSaveFile>

#include <algorithm>
#include <climits>
#include <cmath>
#include <initializer_list>
#include <memory>

namespace slopstudio::cli {

namespace {

struct Text {
	Q_DECLARE_TR_FUNCTIONS(MaterialsCli)
};

// CliExitCode values (cli/cli.cpp).
constexpr int kFailure = 1;
constexpr int kUsage = 2;
constexpr int kNotFound = 3;
constexpr int kValidationFailed = 4;
constexpr int kUnavailable = 5;

constexpr qint64 kMaximumEditBytes = 4LL * 1024 * 1024;
constexpr qint64 kMaximumWalBytes = 16LL * 1024 * 1024;
constexpr int kMaximumSheetSide = 16384;

MaterialsCliResult fail(int code, const QString& message)
{
	MaterialsCliResult result;
	result.exitCode = code;
	result.error = message;
	return result;
}

QString native(const QString& path)
{
	return QDir::toNativeSeparators(path);
}

struct Arguments {
	QSet<QString> seen;
	QHash<QString, QString> values;
	QStringList positional;

	[[nodiscard]] bool has(const QString& key) const { return seen.contains(key); }
	[[nodiscard]] bool hasValue(const QString& key) const { return values.contains(key); }
	[[nodiscard]] QString value(const QString& key) const { return values.value(key); }
};

// Every option appears at most once; values use separate or --option=value
// forms, as in the other CLI modules.
bool parseArguments(const QStringList& arguments, QSet<QString> flags, QSet<QString> options, Arguments* parsed, QString* error)
{
	flags.unite(QSet<QString> {QStringLiteral("--cli"), QStringLiteral("--json"), QStringLiteral("--quiet"), QStringLiteral("--verbose"),
		QStringLiteral("--no-color")});
	options.unite(QSet<QString> {QStringLiteral("--settings-file"), QStringLiteral("--locale"), QStringLiteral("--catalog-root")});
	for (int i = 1; i < arguments.size(); ++i) {
		const QString argument = arguments.at(i);
		if (!argument.startsWith(QLatin1Char('-')) || argument == QStringLiteral("-")) {
			parsed->positional.append(argument);
			continue;
		}
		const qsizetype equal = argument.indexOf(QLatin1Char('='));
		const QString key = equal < 0 ? argument : argument.left(equal);
		if (parsed->seen.contains(key)) {
			*error = Text::tr("Repeated option: %1.").arg(key);
			return false;
		}
		parsed->seen.insert(key);
		if (flags.contains(key) && equal < 0) {
			continue;
		}
		if (!options.contains(key)) {
			*error = Text::tr("Unknown or invalid option: %1.").arg(key);
			return false;
		}
		const QString value = equal < 0 ? arguments.value(++i) : argument.mid(equal + 1);
		// Negative numbers are values, not options.
		bool numeric = false;
		value.left(value.indexOf(QLatin1Char(','))).toDouble(&numeric);
		if (value.isEmpty() || (value.startsWith(QStringLiteral("--")) && !numeric)) {
			*error = Text::tr("Option %1 requires a value.").arg(key);
			return false;
		}
		parsed->values.insert(key, value);
	}
	return true;
}

QSet<QString> sourceOptions()
{
	return {QStringLiteral("--input"), QStringLiteral("--package"), QStringLiteral("--base"), QStringLiteral("--engine"),
		QStringLiteral("--palette"), QStringLiteral("--material"), QStringLiteral("--dialect")};
}

bool readNumber(const Arguments& args, const QString& key, double minimum, double maximum, double* out, QString* error)
{
	if (!args.hasValue(key)) {
		return true;
	}
	bool ok = false;
	const double value = args.value(key).toDouble(&ok);
	if (!ok || !std::isfinite(value) || value < minimum || value > maximum) {
		*error = Text::tr("%1 needs a number from %2 to %3.").arg(key, QString::number(minimum), QString::number(maximum));
		return false;
	}
	*out = value;
	return true;
}

bool readInteger(const Arguments& args, const QString& key, int minimum, int maximum, int* out, QString* error)
{
	if (!args.hasValue(key)) {
		return true;
	}
	bool ok = false;
	const int value = args.value(key).toInt(&ok);
	if (!ok || value < minimum || value > maximum) {
		*error = Text::tr("%1 needs a whole number from %2 to %3.").arg(key, QString::number(minimum), QString::number(maximum));
		return false;
	}
	*out = value;
	return true;
}

// "r,g,b", "r,g,b,a" (0-255) or a colour name or #hex.
bool readColor(const QString& text, QColor* color)
{
	const QStringList parts = text.split(QLatin1Char(','));
	if (parts.size() == 3 || parts.size() == 4) {
		int channels[4] = {0, 0, 0, 255};
		for (int i = 0; i < parts.size(); ++i) {
			bool ok = false;
			channels[i] = parts.at(i).trimmed().toInt(&ok);
			if (!ok || channels[i] < 0 || channels[i] > 255) {
				return false;
			}
		}
		*color = QColor(channels[0], channels[1], channels[2], channels[3]);
		return true;
	}
	const QColor named = QColor::fromString(text.trimmed());
	if (!named.isValid()) {
		return false;
	}
	*color = named;
	return true;
}

bool samePath(const QString& a, const QString& b)
{
	const QString left = QFileInfo(a).absoluteFilePath();
	const QString right = QFileInfo(b).absoluteFilePath();
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
	// The usual file systems there ignore case.
	return left.compare(right, Qt::CaseInsensitive) == 0;
#else
	return left == right;
#endif
}

// Reads a file the command was given. Returns 0, or the exit code: not
// found, too large for what it should hold (a usage error), or unreadable.
int readFileBytes(const QString& path, qint64 limit, QByteArray* bytes, QString* error)
{
	const QFileInfo info(path);
	if (!info.exists()) {
		*error = Text::tr("%1 does not exist.").arg(native(path));
		return kNotFound;
	}
	if (info.isDir()) {
		*error = Text::tr("%1 is a folder; give a file name.").arg(native(path));
		return kUsage;
	}
	if (info.size() > limit) {
		const qint64 mebibytes = limit / (1024 * 1024);
		*error = Text::tr("%1 is larger than %2 MiB.").arg(native(path)).arg(mebibytes);
		return kUsage;
	}
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly)) {
		*error = Text::tr("Could not read %1: %2").arg(native(path), file.errorString());
		return kFailure;
	}
	*bytes = file.read(limit + 1);
	if (bytes->size() > limit) {
		const qint64 mebibytes = limit / (1024 * 1024);
		*error = Text::tr("%1 is larger than %2 MiB.").arg(native(path)).arg(mebibytes);
		return kUsage;
	}
	return 0;
}

bool writeBytes(const QString& path, const QByteArray& bytes, QString* error)
{
	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
		*error = Text::tr("Could not write %1: %2").arg(native(path), file.errorString());
		return false;
	}
	return true;
}

bool writeImage(const QString& path, const QImage& image, QString* error)
{
	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly)) {
		*error = Text::tr("Could not write %1: %2").arg(native(path), file.errorString());
		return false;
	}
	QImageWriter writer(&file, QFileInfo(path).suffix().toLower().toLatin1());
	if (!writer.write(image)) {
		*error = Text::tr("Could not write %1: %2").arg(native(path), writer.errorString());
		file.cancelWriting();
		return false;
	}
	if (!file.commit()) {
		*error = Text::tr("Could not write %1: %2").arg(native(path), file.errorString());
		return false;
	}
	return true;
}

// --- Sources -------------------------------------------------------------

// What a command reads: a package, folder or WAD scanned into a library, or
// a loose material script with the folder around it (the parent of scripts/
// or materials/) for images and Doom 3 tables.
struct MaterialSource {
	QString path;
	std::shared_ptr<PackageArchive> archive;
	// --base packages, lowest first: images, tables, Doom lumps and base
	// materials beneath the package.
	QVector<std::shared_ptr<PackageArchive>> bases;
	MaterialLibrary library;
	// The loose script's index in library.scripts, or -1.
	int looseScript = -1;
	QString looseScriptFile;
	// Why images could not be searched, when they could not.
	QString imageWarning;
	std::shared_ptr<MaterialImageCache> cache = std::make_shared<MaterialImageCache>();
};

int sourceArgument(const Arguments& args, QString* path, QString* error)
{
	const QStringList rest = args.positional.mid(2);
	const bool input = args.hasValue(QStringLiteral("--input"));
	if (rest.size() > (input ? 0 : 1) || (!input && rest.isEmpty())) {
		*error = Text::tr("Give one source: a package, folder, WAD or material script, positionally or with --input.");
		return kUsage;
	}
	*path = input ? args.value(QStringLiteral("--input")) : rest.first();
	return 0;
}

int noPositional(const Arguments& args, QString* error)
{
	if (args.positional.size() > 2) {
		*error = Text::tr("Unexpected argument: %1.").arg(args.positional.at(2));
		return kUsage;
	}
	return 0;
}

// The game folder a loose script belongs to: the parent of its scripts/ or
// materials/ folder. Anywhere else the caller names it with --package, so a
// script in a busy folder never indexes that whole folder.
QString looseScriptRoot(const QFileInfo& script)
{
	QDir folder = script.absoluteDir();
	const QString name = folder.dirName().toLower();
	if ((name == QStringLiteral("scripts") || name == QStringLiteral("materials") || name == QStringLiteral("guides")) && folder.cdUp()) {
		return folder.absolutePath();
	}
	return {};
}

int openSource(const Arguments& args, const QString& path, MaterialSource* source, QString* error)
{
	const QFileInfo info(path);
	if (path.isEmpty() || !info.exists()) {
		*error = Text::tr("%1 does not exist.").arg(native(path));
		return kNotFound;
	}
	source->path = info.absoluteFilePath();
	const bool script = info.isFile() && isMaterialScriptPath(source->path);
	const bool explicitRoot = args.hasValue(QStringLiteral("--package"));
	QString root = args.value(QStringLiteral("--package"));
	if (explicitRoot && !QFileInfo::exists(root)) {
		*error = Text::tr("The package %1 does not exist.").arg(native(root));
		return kNotFound;
	}
	if (args.hasValue(QStringLiteral("--palette"))) {
		const QString palette = args.value(QStringLiteral("--palette")).trimmed();
		if (palette.compare(QStringLiteral("auto"), Qt::CaseInsensitive) != 0 && !idTechPaletteDescriptorForId(palette)) {
			*error = Text::tr("Unknown palette %1; use auto, %2.").arg(palette, idTechPaletteIds().join(QStringLiteral(", ")));
			return kUsage;
		}
	}
	if (root.isEmpty()) {
		root = script ? looseScriptRoot(info) : source->path;
	}
	QString loadError;
	QString rootWarning;
	auto archive = std::make_shared<PackageArchive>();
	if (root.isEmpty()) {
		rootWarning = Text::tr("Images were not searched: pass --package with the folder or package that holds them.");
	} else if (archive->load(root, &loadError)) {
		source->archive = archive;
	} else if (!script || explicitRoot) {
		*error = Text::tr("Could not open %1: %2").arg(native(root), loadError);
		return kFailure;
	} else {
		rootWarning = Text::tr("Images were not searched: %1 could not be opened (%2).").arg(native(root), loadError);
	}
	MaterialDialect dialect = MaterialDialect::Automatic;
	if (args.hasValue(QStringLiteral("--dialect")) && !materialDialectFromId(args.value(QStringLiteral("--dialect")), &dialect)) {
		QStringList ids;
		for (MaterialDialect each : materialDialects()) {
			ids << materialDialectId(each);
		}
		*error = Text::tr("Unknown dialect %1; use %2.").arg(args.value(QStringLiteral("--dialect")), ids.join(QStringLiteral(", ")));
		return kUsage;
	}
	// Several base packages are separated as in PATH; the first is lowest.
	if (args.hasValue(QStringLiteral("--base"))) {
		for (const QString& basePath : args.value(QStringLiteral("--base")).split(QDir::listSeparator(), Qt::SkipEmptyParts)) {
			if (!QFileInfo::exists(basePath)) {
				*error = Text::tr("The base package %1 does not exist.").arg(native(basePath));
				return kNotFound;
			}
			auto base = std::make_shared<PackageArchive>();
			if (!base->load(basePath, &loadError)) {
				*error = Text::tr("Could not open the base package %1: %2").arg(native(basePath), loadError);
				return kFailure;
			}
			source->bases.push_back(base);
		}
	}
	MaterialLibraryOptions options;
	options.includeImplicit = !args.has(QStringLiteral("--no-implicit"));
	options.dialect = dialect;
	for (const std::shared_ptr<PackageArchive>& base : std::as_const(source->bases)) {
		options.baseReaders.push_back(base);
	}
	if (source->archive) {
		source->library = scanMaterialLibrary(std::shared_ptr<const PackageArchiveReader>(source->archive), options);
	}
	if (source->library.sourcePath.isEmpty()) {
		source->library.sourcePath = source->path;
	}
	if (!source->archive && source->bases.isEmpty()) {
		source->imageWarning = rootWarning;
	}
	if (!script) {
		return 0;
	}
	// A loose script is read as its package's game reads the rest.
	const bool packageShaders = std::any_of(source->library.scripts.cbegin(), source->library.scripts.cend(),
		[](const MaterialScript& each) { return each.engine == MaterialEngine::Quake3; });
	const bool packageMaterials = std::any_of(source->library.scripts.cbegin(), source->library.scripts.cend(),
		[](const MaterialScript& each) { return each.engine == MaterialEngine::Doom3; });
	const MaterialEngine looseEngine = materialEngineForScriptPath(source->path);
	MaterialDialect looseDialect = MaterialDialect::Automatic;
	if (dialect != MaterialDialect::Automatic && (looseEngine == MaterialEngine::Unknown || materialDialectEngine(dialect) == looseEngine)) {
		looseDialect = dialect;
	} else if (looseEngine == MaterialEngine::Quake3 && packageShaders) {
		looseDialect = source->library.dialect;
	} else if (looseEngine == MaterialEngine::Doom3 && packageMaterials) {
		looseDialect = source->library.doom3Dialect;
	}
	MaterialScript parsed;
	if (!loadMaterialScript(source->path, &parsed, &loadError, MaterialEngine::Unknown, looseDialect)) {
		*error = loadError;
		return kFailure;
	}
	if (parsed.engine == MaterialEngine::Quake3 && !packageShaders) {
		source->library.dialect = parsed.dialect;
	} else if (parsed.engine == MaterialEngine::Doom3 && !packageMaterials) {
		source->library.doom3Dialect = parsed.dialect;
	}
	if (parsed.engine == MaterialEngine::Doom3) {
		source->library.guides.addAll(parsed.guides);
		if (!source->library.guides.isEmpty()) {
			expandMaterialGuides(&parsed, source->library.guides);
		}
	}
	source->looseScriptFile = source->path;
	// The script joins the package where the game would read it, replacing a
	// package script at that path (core/material_library.h).
	const QString virtualPath = source->archive ? materialScriptVirtualPath(source->path, root, parsed.engine) : QString();
	source->looseScript = source->library.adoptScript(parsed, virtualPath);
	return 0;
}

int readEngine(const Arguments& args, MaterialEngine* engine, QString* error)
{
	*engine = MaterialEngine::Unknown;
	if (!args.hasValue(QStringLiteral("--engine"))) {
		return 0;
	}
	*engine = materialEngineFromId(args.value(QStringLiteral("--engine")));
	if (*engine == MaterialEngine::Unknown) {
		*error = Text::tr("Unknown engine %1; use doom, quake, quake2, quake3 or doom3.").arg(args.value(QStringLiteral("--engine")));
		return kUsage;
	}
	return 0;
}

// The entry for a name: the loose script's own definition first, then the
// one the game would use.
int findEntry(const MaterialSource& source, const QString& name, MaterialEngine engine)
{
	const QString key = materialLookupKey(name);
	if (source.looseScript >= 0) {
		for (int index = 0; index < source.library.entries.size(); ++index) {
			const MaterialLibraryEntry& entry = source.library.entries.at(index);
			if (entry.scriptIndex == source.looseScript && materialLookupKey(entry.name) == key) {
				return index;
			}
		}
	}
	return source.library.indexOf(name, engine);
}

// --material, or the only material the source (or its loose script) holds.
int chooseEntry(const Arguments& args, const MaterialSource& source, int* entry, QString* error)
{
	MaterialEngine engine = MaterialEngine::Unknown;
	if (const int code = readEngine(args, &engine, error)) {
		return code;
	}
	if (args.hasValue(QStringLiteral("--material"))) {
		*entry = findEntry(source, args.value(QStringLiteral("--material")), engine);
		if (*entry < 0) {
			*error = Text::tr("No material named %1 in %2.").arg(args.value(QStringLiteral("--material")), native(source.path));
			return kNotFound;
		}
		return 0;
	}
	QVector<int> candidates;
	for (int index = 0; index < source.library.entries.size(); ++index) {
		const MaterialLibraryEntry& item = source.library.entries.at(index);
		if ((source.looseScript < 0 || item.scriptIndex == source.looseScript) && !item.shadowed && !item.base) {
			candidates.push_back(index);
		}
	}
	if (candidates.size() == 1) {
		*entry = candidates.first();
		return 0;
	}
	if (candidates.isEmpty()) {
		*error = Text::tr("%1 defines no materials.").arg(native(source.path));
		return kNotFound;
	}
	const int count = static_cast<int>(candidates.size());
	*error = Text::tr("Name the material with --material; %1 defines %n material(s).", nullptr, count).arg(native(source.path));
	return kUsage;
}

// Entries a listing or check covers: the loose script's when one was given,
// then --engine and --where.
int selectEntries(const Arguments& args, const MaterialSource& source, QVector<int>* selected, QString* error)
{
	MaterialEngine engine = MaterialEngine::Unknown;
	if (const int code = readEngine(args, &engine, error)) {
		return code;
	}
	const StudioQuery query = parseStudioQuery(args.value(QStringLiteral("--where")));
	// A comparison needs a number; one that is not would match nothing.
	for (const StudioQueryTerm& term : query.terms) {
		const bool numeric = term.op == QStringLiteral("<") || term.op == QStringLiteral(">") || term.op == QStringLiteral("<=")
			|| term.op == QStringLiteral(">=");
		if (numeric && !parseStudioQueryNumber(term.value, nullptr)) {
			*error = Text::tr("--where %1%2%3 compares with a number; give one, such as stages>1.").arg(term.key, term.op, term.value);
			return kUsage;
		}
	}
	QSet<QString> knownKeys;
	for (int index = 0; index < source.library.entries.size(); ++index) {
		const MaterialLibraryEntry& entry = source.library.entries.at(index);
		if (source.looseScript >= 0 && entry.scriptIndex != source.looseScript) {
			continue;
		}
		if (engine != MaterialEngine::Unknown && entry.engine != engine) {
			continue;
		}
		if (entry.base && !args.has(QStringLiteral("--include-base"))) {
			continue;
		}
		if (!query.isEmpty()) {
			const StudioQueryProperties properties = materialLibraryEntryQueryProperties(entry, source.library.definition(index));
			for (const QString& key : properties.uniqueKeys()) {
				knownKeys.insert(key);
			}
			if (!studioQueryMatches(query, properties, entry.name)) {
				continue;
			}
		}
		selected->push_back(index);
	}
	// A key no material has is a typo even when the selection is not empty:
	// engin!=doom holds for every material.
	if (!query.isEmpty() && !knownKeys.isEmpty()) {
		const QStringList unknown = studioQueryUnknownKeys(query, knownKeys);
		if (!unknown.isEmpty()) {
			*error = Text::tr("No material has %1; check the --where keys.").arg(unknown.join(QStringLiteral(", ")));
			return kUsage;
		}
	}
	return 0;
}

MaterialImageSource imageSource(const Arguments& args, const MaterialSource& source)
{
	MaterialImageSource images;
	// The package over its base packages when it has some; a loose script
	// without a package reads the base packages directly.
	images.archive = source.library.reader ? source.library.reader : source.archive;
	if (!images.archive) {
		for (const std::shared_ptr<PackageArchive>& base : source.bases) {
			images.fallbacks.push_back(base);
		}
	}
	images.revision = source.path;
	images.doomCatalog = source.library.doomCatalog;
	// Which file names a stage's image may also be found under, as the
	// library's game loads them (ioquake3's extra extensions, 1.32's tga->jpg).
	images.extensionRule = materialImageExtensionRule(source.library.dialect);
	images.paletteId = args.value(QStringLiteral("--palette"));
	images.quake2Sky = args.value(QStringLiteral("--sky"));
	images.doomSky = args.value(QStringLiteral("--sky"));
	images.developerDefault = args.has(QStringLiteral("--developer-default"));
	images.cache = source.cache.get();
	return images;
}

// A definition with its Doom 3 table lookups checked against every table
// the source loads, as the game sees them (a table no script defines
// defaults the material).
MaterialDefinition checkedDefinition(const MaterialSource& source, int index)
{
	MaterialDefinition definition = source.library.definition(index);
	checkMaterialTables(&definition, [&source](const QString& name) { return source.library.tables.find(name); });
	return definition;
}

// Where an entry's text lives on disk or in the package, for messages.
QString entryLocation(const MaterialSource& source, const MaterialLibraryEntry& entry)
{
	return entry.scriptIndex >= 0 && entry.scriptIndex == source.looseScript ? native(source.looseScriptFile) : entry.sourcePath;
}

// Checks an output path before anything is written: its folder exists, it
// is not a package being read, and it is new unless --overwrite.
int checkOutput(const Arguments& args, const MaterialSource* source, const QString& path, QString* error)
{
	const QFileInfo info(path);
	if (info.exists() && info.isDir()) {
		*error = Text::tr("%1 is a folder; give a file name.").arg(native(path));
		return kUsage;
	}
	if (!info.absoluteDir().exists()) {
		*error = Text::tr("The folder for %1 does not exist.").arg(native(path));
		return kNotFound;
	}
	if (source) {
		QVector<std::shared_ptr<PackageArchive>> read = source->bases;
		read.push_back(source->archive);
		for (const std::shared_ptr<PackageArchive>& archive : std::as_const(read)) {
			if (archive && QFileInfo(archive->sourcePath()).isFile() && samePath(archive->sourcePath(), path)) {
				*error = Text::tr("%1 is a package being read; write somewhere else.").arg(native(path));
				return kUsage;
			}
		}
	}
	if (info.exists() && !args.has(QStringLiteral("--overwrite"))) {
		*error = Text::tr("%1 already exists; use --overwrite to replace it.").arg(native(path));
		return kFailure;
	}
	return 0;
}

QString diagnosticLine(const QString& path, const MaterialDiagnostic& diagnostic)
{
	QString location = path.isEmpty() ? QStringLiteral("-") : path;
	if (diagnostic.line > 0) {
		location += QStringLiteral(":%1").arg(diagnostic.line);
		if (diagnostic.column > 0) {
			location += QStringLiteral(":%1").arg(diagnostic.column);
		}
	}
	return QStringLiteral("%1: %2: %3 [%4]").arg(location, materialDiagnosticSeverityId(diagnostic.severity), diagnostic.message,
		diagnostic.code);
}

QString entryLine(const MaterialSource& source, const MaterialLibraryEntry& entry)
{
	// The trait words are the --where keys, so they stay untranslated.
	QStringList traits;
	if (entry.animated) {
		traits << QStringLiteral("animated");
	}
	if (entry.sky) {
		traits << QStringLiteral("sky");
	}
	if (entry.light) {
		traits << QStringLiteral("light");
	}
	if (entry.fog) {
		traits << QStringLiteral("fog");
	}
	if (entry.translucent) {
		traits << QStringLiteral("translucent");
	}
	if (entry.rejected) {
		traits << QStringLiteral("rejected");
	}
	if (entry.shadowed) {
		traits << QStringLiteral("shadowed");
	}
	if (entry.errors > 0) {
		traits << QStringLiteral("errors=%1").arg(entry.errors);
	}
	if (entry.warnings > 0) {
		traits << QStringLiteral("warnings=%1").arg(entry.warnings);
	}
	QString location = entryLocation(source, entry);
	if (entry.line > 0) {
		location += QStringLiteral(":%1").arg(entry.line);
	}
	const int stages = entry.stageCount;
	const QString kind = QStringLiteral("%1 %2").arg(materialEngineId(entry.engine), entry.kind);
	const QString traitText = traits.isEmpty() ? QString() : QStringLiteral(" [%1]").arg(traits.join(QLatin1Char(' ')));
	return Text::tr("%1  %2, %n stage(s)%3  %4", nullptr, stages).arg(entry.name, kind, traitText, location);
}

QJsonArray imageReport(const MaterialDefinition& definition, const MaterialImageSet& images, QStringList* lines)
{
	QJsonArray array;
	const QStringList references = definition.imageReferences();
	if (!references.isEmpty()) {
		*lines << Text::tr("Images:");
	}
	for (const QString& reference : references) {
		QJsonObject item;
		item.insert(QStringLiteral("reference"), reference);
		if (const MaterialTexturePtr texture = images.find(reference)) {
			item.insert(QStringLiteral("status"), texture->status);
			item.insert(QStringLiteral("path"), texture->path);
			item.insert(QStringLiteral("width"), texture->width);
			item.insert(QStringLiteral("height"), texture->height);
			item.insert(QStringLiteral("paletted"), texture->hasIndices());
			if (!texture->note.isEmpty()) {
				item.insert(QStringLiteral("note"), texture->note);
			}
			QString line = QStringLiteral("  %1: %2").arg(reference, texture->status);
			if (texture->isValid()) {
				line += QStringLiteral(" %1x%2").arg(texture->width).arg(texture->height);
			}
			if (!texture->path.isEmpty() && texture->path != reference) {
				line += QStringLiteral(" <- %1").arg(texture->path);
			}
			if (!texture->note.isEmpty()) {
				line += QStringLiteral(" (%1)").arg(texture->note);
			}
			*lines << line;
		} else if (const MaterialCubeTexturePtr cube = images.findCube(reference)) {
			item.insert(QStringLiteral("status"), cube->status);
			item.insert(QStringLiteral("cube"), true);
			item.insert(QStringLiteral("complete"), cube->isValid());
			if (!cube->note.isEmpty()) {
				item.insert(QStringLiteral("note"), cube->note);
			}
			*lines << QStringLiteral("  %1: %2 %3").arg(reference, cube->status, cube->isValid() ? Text::tr("cube") : Text::tr("incomplete cube"));
		} else if (const MaterialImageLeaf* leaf = images.findProgramLeaf(reference)) {
			item.insert(QStringLiteral("status"), leaf->status);
			item.insert(QStringLiteral("path"), leaf->path);
			item.insert(QStringLiteral("width"), leaf->width);
			item.insert(QStringLiteral("height"), leaf->height);
			item.insert(QStringLiteral("paletted"), false);
			if (!leaf->note.isEmpty()) {
				item.insert(QStringLiteral("note"), leaf->note);
			}
			QString line = QStringLiteral("  %1: %2").arg(reference, leaf->status);
			if (leaf->isValid()) {
				line += QStringLiteral(" %1x%2").arg(leaf->width).arg(leaf->height);
			}
			if (!leaf->path.isEmpty() && leaf->path != reference) {
				line += QStringLiteral(" <- %1").arg(leaf->path);
			}
			if (!leaf->note.isEmpty()) {
				line += QStringLiteral(" (%1)").arg(leaf->note);
			}
			*lines << line;
		} else {
			// The status id, as in the lines above, with a translated note.
			item.insert(QStringLiteral("status"), QStringLiteral("missing"));
			*lines << QStringLiteral("  %1: %2 (%3)").arg(reference, QStringLiteral("missing"), Text::tr("not found"));
		}
		array.append(item);
	}
	return array;
}

QString definitionText(const MaterialSource& source, int index, const MaterialDefinition& definition)
{
	if (const MaterialScript* script = source.library.script(index)) {
		if (definition.span.isValid() && definition.span.end <= script->text.size()) {
			return script->text.mid(definition.span.start, definition.span.length());
		}
	}
	if (definition.kind == QStringLiteral("implicit") && definition.engine == MaterialEngine::Doom3) {
		return implicitDoom3MaterialText(definition.name);
	}
	return {};
}

bool readArchiveEntry(const PackageArchiveReader& archive, const QString& virtualPath, qint64 limit, QByteArray* bytes, QString* error)
{
	const QVector<PackageEntry> entries = archive.entries();
	for (const PackageEntry& entry : entries) {
		if (entry.kind == PackageEntryKind::File && entry.virtualPath.compare(virtualPath, Qt::CaseInsensitive) == 0) {
			return archive.readEntryBytes(entry.virtualPath, bytes, error, limit);
		}
	}
	*error = Text::tr("%1 is not in the package.").arg(virtualPath);
	return false;
}

// The text a graph edit changes, read from where the material lives.
struct EditableText {
	QString text;
	QString path;
	// Quake II: the WAL whose header the text describes.
	QByteArray walBytes;
};

int editableText(const MaterialSource& source, int index, const MaterialDefinition& definition, MaterialTextKind kind, EditableText* out,
	QString* error)
{
	const MaterialLibraryEntry& entry = source.library.entries.at(index);
	switch (kind) {
	case MaterialTextKind::Quake3Shader:
	case MaterialTextKind::Doom3Material: {
		const MaterialScript* script = source.library.script(index);
		if (!script) {
			*error = Text::tr("%1 has no script text yet; start one with material new.").arg(definition.name);
			return kValidationFailed;
		}
		out->text = script->text;
		out->path = entry.scriptIndex == source.looseScript ? source.looseScriptFile : script->path;
		return 0;
	}
	case MaterialTextKind::DoomSwantbls:
	case MaterialTextKind::DoomAnimdefs: {
		const std::shared_ptr<const DoomMaterialCatalog> catalog = source.library.doomCatalog;
		if (!catalog) {
			*error = Text::tr("%1 has no Doom textures or flats.").arg(native(source.path));
			return kNotFound;
		}
		if (kind == MaterialTextKind::DoomSwantbls) {
			out->text = swantblsText(catalog->ranges, catalog->switches);
			out->path = QStringLiteral("SWANTBLS");
		} else {
			out->text = catalog->animdefsText;
			out->path = catalog->animdefsPath.isEmpty() ? QStringLiteral("ANIMDEFS") : catalog->animdefsPath;
		}
		return 0;
	}
	case MaterialTextKind::Quake2WalJson: {
		// The package over its base packages, so a base texture reads too.
		const std::shared_ptr<const PackageArchiveReader> reader = source.library.reader ? source.library.reader : source.archive;
		if (!reader || !readArchiveEntry(*reader, entry.sourcePath, kMaximumWalBytes, &out->walBytes, error)) {
			if (error->isEmpty()) {
				*error = Text::tr("%1 could not be read.").arg(entry.sourcePath);
			}
			return kFailure;
		}
		Quake2WalInfo info;
		if (!readQuake2WalInfo(out->walBytes, &info, error)) {
			return kValidationFailed;
		}
		out->text = quake2WalInfoText(info);
		out->path = entry.sourcePath;
		return 0;
	}
	case MaterialTextKind::None:
		break;
	}
	*error = Text::tr("%1 has no text to edit.").arg(definition.name);
	return kValidationFailed;
}

// A Doom texture or flat and the names after it in its namespace, in
// namespace order (F_START..F_END for flats, TEXTURE1 then TEXTURE2 for
// walls), for adding an animated range (MaterialGraphEdit::related).
QStringList doomNamespaceFrom(const MaterialSource& source, const MaterialDefinition& definition)
{
	QStringList names;
	if (const std::shared_ptr<const DoomMaterialCatalog> catalog = source.library.doomCatalog) {
		if (definition.kind == QStringLiteral("doom-flat")) {
			names = catalog->flats;
		} else {
			for (const DoomCompositeTexture& texture : catalog->textures) {
				names << texture.name;
			}
		}
	}
	for (qsizetype index = 0; index < names.size(); ++index) {
		if (names.at(index).compare(definition.name, Qt::CaseInsensitive) == 0) {
			return names.mid(index);
		}
	}
	return {definition.name};
}

// The text kinds a material of an engine is written in.
bool textKindFits(MaterialEngine engine, MaterialTextKind kind)
{
	switch (engine) {
	case MaterialEngine::Quake3:
		return kind == MaterialTextKind::Quake3Shader;
	case MaterialEngine::Doom3:
		return kind == MaterialTextKind::Doom3Material;
	case MaterialEngine::Doom:
		return kind == MaterialTextKind::DoomSwantbls || kind == MaterialTextKind::DoomAnimdefs;
	case MaterialEngine::Quake2:
		return kind == MaterialTextKind::Quake2WalJson;
	default:
		break;
	}
	return kind == MaterialTextKind::None;
}

// --- list ----------------------------------------------------------------

MaterialsCliResult listCommand(const QStringList& arguments)
{
	QSet<QString> options = sourceOptions();
	options.unite(QSet<QString> {QStringLiteral("--where"), QStringLiteral("--limit")});
	Arguments args;
	QString error;
	if (!parseArguments(arguments, {QStringLiteral("--no-implicit"), QStringLiteral("--include-base")}, options, &args, &error)) {
		return fail(kUsage, error);
	}
	QString path;
	if (const int code = sourceArgument(args, &path, &error)) {
		return fail(code, error);
	}
	int limit = INT_MAX;
	if (!readInteger(args, QStringLiteral("--limit"), 1, INT_MAX, &limit, &error)) {
		return fail(kUsage, error);
	}
	MaterialSource source;
	if (const int code = openSource(args, path, &source, &error)) {
		return fail(code, error);
	}
	QVector<int> selected;
	if (const int code = selectEntries(args, source, &selected, &error)) {
		return fail(code, error);
	}
	const int matched = static_cast<int>(selected.size());
	const int shown = std::min(matched, limit);
	MaterialsCliResult result;
	QJsonObject payload = materialLibraryJson(source.library, false);
	QJsonArray entries;
	result.lines = materialLibrarySummaryLines(source.library);
	for (int i = 0; i < shown; ++i) {
		const MaterialLibraryEntry& entry = source.library.entries.at(selected.at(i));
		QJsonObject item = materialLibraryEntryJson(entry);
		item.insert(QStringLiteral("location"), entryLocation(source, entry));
		entries.append(item);
		result.lines << entryLine(source, entry);
	}
	if (matched == 0) {
		result.lines << Text::tr("No materials match.");
	} else if (shown < matched) {
		const int hidden = matched - shown;
		result.lines << Text::tr("%n more not shown; raise --limit to see them.", nullptr, hidden);
	}
	payload.insert(QStringLiteral("source"), source.path);
	payload.insert(QStringLiteral("matched"), matched);
	payload.insert(QStringLiteral("shown"), shown);
	payload.insert(QStringLiteral("entries"), entries);
	result.payload = payload;
	return result;
}

// --- inspect -------------------------------------------------------------

MaterialsCliResult inspectCommand(const QStringList& arguments)
{
	QSet<QString> options = sourceOptions();
	options.unite(QSet<QString> {QStringLiteral("--sky")});
	Arguments args;
	QString error;
	if (!parseArguments(arguments,
			{QStringLiteral("--no-images"), QStringLiteral("--show-source"), QStringLiteral("--no-implicit"), QStringLiteral("--developer-default")},
			options, &args, &error)) {
		return fail(kUsage, error);
	}
	QString path;
	if (const int code = sourceArgument(args, &path, &error)) {
		return fail(code, error);
	}
	MaterialSource source;
	if (const int code = openSource(args, path, &source, &error)) {
		return fail(code, error);
	}
	int index = -1;
	if (const int code = chooseEntry(args, source, &index, &error)) {
		return fail(code, error);
	}
	const MaterialLibraryEntry& entry = source.library.entries.at(index);
	const MaterialDefinition definition = checkedDefinition(source, index);
	MaterialsCliResult result;
	QJsonObject payload;
	payload.insert(QStringLiteral("source"), source.path);
	payload.insert(QStringLiteral("location"), entryLocation(source, entry));
	payload.insert(QStringLiteral("entry"), materialLibraryEntryJson(entry));
	payload.insert(QStringLiteral("material"), materialDefinitionJson(definition));
	payload.insert(QStringLiteral("graph"), materialGraphJson(buildMaterialGraph(definition, defaultMaterialTextKind(definition))));
	result.lines = materialDefinitionSummaryLines(definition);
	if (entry.shadowed) {
		result.lines << Text::tr("Shadowed: the game uses the definition in %1.").arg(entry.shadowedBy);
	}
	if (!definition.engineRejection.isEmpty()) {
		result.lines << Text::tr("The engine drops this material: %1").arg(definition.engineRejection);
	}
	if (!args.has(QStringLiteral("--no-images"))) {
		const MaterialImageSet images = resolveMaterialImages(definition, imageSource(args, source));
		payload.insert(QStringLiteral("images"), imageReport(definition, images, &result.lines));
		payload.insert(QStringLiteral("missingImages"), QJsonArray::fromStringList(images.missing()));
		if (!images.palette.isEmpty()) {
			payload.insert(QStringLiteral("palette"), images.paletteSource);
			payload.insert(QStringLiteral("paletteGenerated"), images.paletteGenerated);
		}
		for (const QString& warning : images.warnings) {
			result.lines << Text::tr("Warning: %1").arg(warning);
		}
	}
	if (!source.imageWarning.isEmpty()) {
		payload.insert(QStringLiteral("imageWarning"), source.imageWarning);
		result.lines << source.imageWarning;
	}
	const QString location = entryLocation(source, entry);
	QJsonArray diagnostics;
	for (const MaterialDiagnostic& diagnostic : definition.diagnostics) {
		diagnostics.append(materialDiagnosticJson(diagnostic));
		result.lines << diagnosticLine(location, diagnostic);
	}
	payload.insert(QStringLiteral("diagnostics"), diagnostics);
	// What else reads the same images, as the page's Details tab lists.
	QStringList sharedWith;
	{
		QSet<int> seen;
		const QString ownKey = materialLookupKey(definition.name);
		for (const QString& reference : definition.imageReferences()) {
			for (int other : source.library.entriesUsingImage(reference)) {
				if (!seen.contains(other) && materialLookupKey(source.library.entries.at(other).name) != ownKey) {
					seen.insert(other);
					sharedWith << source.library.entries.at(other).name;
				}
			}
		}
		sharedWith.sort(Qt::CaseInsensitive);
	}
	constexpr int kSharedShown = 40;
	const int sharedCount = static_cast<int>(sharedWith.size());
	payload.insert(QStringLiteral("sharedWith"), QJsonArray::fromStringList(sharedWith.mid(0, kSharedShown)));
	payload.insert(QStringLiteral("sharedWithCount"), sharedCount);
	if (sharedCount > 0) {
		result.lines << Text::tr("Materials sharing its images:");
		for (const QString& name : sharedWith.mid(0, kSharedShown)) {
			result.lines << QStringLiteral("  ") + name;
		}
		if (sharedCount > kSharedShown) {
			const int more = sharedCount - kSharedShown;
			result.lines << QStringLiteral("  ") + Text::tr("and %n more", nullptr, more);
		}
	}
	// The text the page's Text tab shows: the definition, or for Doom and
	// Quake II textures the SWANTBLS, ANIMDEFS or .wal_json text.
	QString text = definitionText(source, index, definition);
	MaterialTextKind textKind = text.isEmpty() ? MaterialTextKind::None : defaultMaterialTextKind(definition);
	if (text.isEmpty()) {
		const MaterialTextKind classicKind = defaultMaterialTextKind(definition);
		if (classicKind == MaterialTextKind::DoomSwantbls || classicKind == MaterialTextKind::DoomAnimdefs
			|| classicKind == MaterialTextKind::Quake2WalJson) {
			EditableText editable;
			QString ignored;
			if (editableText(source, index, definition, classicKind, &editable, &ignored) == 0) {
				text = editable.text;
				textKind = classicKind;
			}
		}
	}
	if (!text.isEmpty()) {
		payload.insert(QStringLiteral("text"), text);
		payload.insert(QStringLiteral("textKind"), materialTextKindId(textKind));
		if (args.has(QStringLiteral("--show-source"))) {
			result.lines << QString() << text;
		}
	}
	result.payload = payload;
	return result;
}

// --- validate ------------------------------------------------------------

MaterialsCliResult validateCommand(const QStringList& arguments)
{
	QSet<QString> options = sourceOptions();
	options.unite(QSet<QString> {QStringLiteral("--where"), QStringLiteral("--sky")});
	Arguments args;
	QString error;
	if (!parseArguments(arguments,
			{QStringLiteral("--no-images"), QStringLiteral("--strict"), QStringLiteral("--no-implicit"), QStringLiteral("--developer-default"),
				QStringLiteral("--include-base")},
			options, &args, &error)) {
		return fail(kUsage, error);
	}
	QString path;
	if (const int code = sourceArgument(args, &path, &error)) {
		return fail(code, error);
	}
	MaterialSource source;
	if (const int code = openSource(args, path, &source, &error)) {
		return fail(code, error);
	}
	QVector<int> selected;
	const bool oneMaterial = args.hasValue(QStringLiteral("--material"));
	if (oneMaterial) {
		int index = -1;
		if (const int code = chooseEntry(args, source, &index, &error)) {
			return fail(code, error);
		}
		selected.push_back(index);
	} else if (const int code = selectEntries(args, source, &selected, &error)) {
		return fail(code, error);
	}
	const bool filtered = oneMaterial || args.hasValue(QStringLiteral("--where")) || args.hasValue(QStringLiteral("--engine"));

	int errors = 0;
	int warnings = 0;
	int infos = 0;
	int missingImages = 0;
	QJsonArray problems;
	QJsonArray rejected;
	MaterialsCliResult result;
	const auto add = [&](const MaterialDiagnostic& diagnostic, const QString& location, MaterialEngine engine) {
		switch (diagnostic.severity) {
		case MaterialDiagnosticSeverity::Error:
			++errors;
			break;
		case MaterialDiagnosticSeverity::Warning:
			++warnings;
			break;
		case MaterialDiagnosticSeverity::Info:
			++infos;
			break;
		}
		QJsonObject item = materialDiagnosticJson(diagnostic);
		item.insert(QStringLiteral("location"), location);
		item.insert(QStringLiteral("engine"), materialEngineId(engine));
		problems.append(item);
		result.lines << diagnosticLine(location, diagnostic);
	};
	const auto note = [&](MaterialDiagnosticSeverity severity, const QString& code, const QString& message, const QString& material,
						  const QString& location, MaterialEngine engine, int line = 0) {
		MaterialDiagnostic diagnostic;
		diagnostic.severity = severity;
		diagnostic.code = code;
		diagnostic.message = message;
		diagnostic.material = material;
		diagnostic.line = line;
		add(diagnostic, location, engine);
	};

	// Problems outside any one material: script syntax, the Doom texture
	// lumps, and what the scan could not read.
	QSet<int> scripts;
	for (int index : std::as_const(selected)) {
		if (source.library.entries.at(index).scriptIndex >= 0) {
			scripts.insert(source.library.entries.at(index).scriptIndex);
		}
	}
	if (!filtered) {
		for (int index = 0; index < source.library.scripts.size(); ++index) {
			if (source.looseScript < 0 || index == source.looseScript) {
				scripts.insert(index);
			}
		}
	}
	QList<int> scriptOrder = scripts.values();
	std::sort(scriptOrder.begin(), scriptOrder.end());
	for (int index : std::as_const(scriptOrder)) {
		const MaterialScript& script = source.library.scripts.at(index);
		const QString location = index == source.looseScript ? native(source.looseScriptFile) : script.path;
		for (const MaterialDiagnostic& diagnostic : script.diagnostics) {
			add(diagnostic, location, script.engine);
		}
	}
	if (!filtered && source.looseScript < 0) {
		if (source.library.doomCatalog) {
			for (const MaterialDiagnostic& diagnostic : source.library.doomCatalog->diagnostics) {
				add(diagnostic, source.library.doomCatalog->animdefsPath, MaterialEngine::Doom);
			}
			for (const QString& warning : source.library.doomCatalog->warnings) {
				note(MaterialDiagnosticSeverity::Warning, QStringLiteral("doom-catalog"), warning, QString(), source.path, MaterialEngine::Doom);
			}
		}
	}
	// What the scan could not read is about the source, not the selection,
	// so a filtered check reports it too: a material it skipped may be the
	// one that shadows or rejects the ones checked.
	for (const QString& warning : source.library.warnings) {
		note(MaterialDiagnosticSeverity::Warning, QStringLiteral("scan"), warning, QString(), source.path, MaterialEngine::Unknown);
	}
	if (!source.library.complete && source.library.warnings.isEmpty()) {
		note(MaterialDiagnosticSeverity::Warning, QStringLiteral("scan"), Text::tr("The scan did not read the whole source."), QString(), source.path,
			MaterialEngine::Unknown);
	}

	const bool checkImages = !args.has(QStringLiteral("--no-images")) && source.imageWarning.isEmpty();
	if (!args.has(QStringLiteral("--no-images")) && !source.imageWarning.isEmpty()) {
		note(MaterialDiagnosticSeverity::Warning, QStringLiteral("images-not-searched"), source.imageWarning, QString(), source.path,
			MaterialEngine::Unknown);
	}
	const MaterialImageSource images = imageSource(args, source);
	for (int index : std::as_const(selected)) {
		const MaterialLibraryEntry& entry = source.library.entries.at(index);
		const MaterialDefinition definition = checkedDefinition(source, index);
		const QString location = entryLocation(source, entry);
		for (const MaterialDiagnostic& diagnostic : definition.diagnostics) {
			add(diagnostic, location, definition.engine);
		}
		if (!definition.engineRejection.isEmpty()) {
			rejected.append(definition.name);
			if (definition.errorCount() == 0) {
				note(MaterialDiagnosticSeverity::Error, QStringLiteral("engine-rejects"), definition.engineRejection, definition.name, location,
					definition.engine, definition.span.line);
			}
		}
		if (entry.shadowed) {
			note(MaterialDiagnosticSeverity::Warning, QStringLiteral("shadowed"),
				Text::tr("%1 is defined again in %2; the game uses that definition.").arg(definition.name, entry.shadowedBy), definition.name,
				location, definition.engine, definition.span.line);
		}
		if (!checkImages) {
			continue;
		}
		const MaterialImageSet resolved = resolveMaterialImages(definition, images);
		for (const QString& reference : resolved.missing()) {
			++missingImages;
			QString message;
			switch (definition.engine) {
			case MaterialEngine::Quake3:
				message = Text::tr("%1: image %2 was not found; Quake III drops the shader and draws its default shader.");
				break;
			case MaterialEngine::Doom3:
				message = Text::tr("%1: image %2 was not found; Doom 3 draws its default image instead.");
				break;
			default:
				message = Text::tr("%1: image %2 was not found.");
				break;
			}
			note(MaterialDiagnosticSeverity::Error, QStringLiteral("missing-image"), message.arg(definition.name, reference), definition.name,
				location, definition.engine, definition.span.line);
		}
	}

	const int checked = static_cast<int>(selected.size());
	result.lines << Text::tr("Checked %1: %2, %3.")
						.arg(Text::tr("%n material(s)", nullptr, checked), Text::tr("%n error(s)", nullptr, errors),
							Text::tr("%n warning(s)", nullptr, warnings));
	if (missingImages > 0 && source.bases.isEmpty()) {
		result.lines << Text::tr("Pass --base with the game's own package or folder to find images this one borrows.");
	}
	const bool strict = args.has(QStringLiteral("--strict"));
	const bool passed = errors == 0 && (!strict || warnings == 0);
	QJsonObject payload;
	payload.insert(QStringLiteral("source"), source.path);
	payload.insert(QStringLiteral("checked"), checked);
	payload.insert(QStringLiteral("errors"), errors);
	payload.insert(QStringLiteral("warnings"), warnings);
	payload.insert(QStringLiteral("infos"), infos);
	payload.insert(QStringLiteral("missingImages"), missingImages);
	payload.insert(QStringLiteral("rejected"), rejected);
	payload.insert(QStringLiteral("complete"), source.library.complete);
	payload.insert(QStringLiteral("strict"), strict);
	payload.insert(QStringLiteral("passed"), passed);
	payload.insert(QStringLiteral("problems"), problems);
	result.payload = payload;
	if (!passed) {
		result.exitCode = kValidationFailed;
		result.error = strict && errors == 0 ? Text::tr("Material validation found warnings (--strict).") : Text::tr("Material validation found errors.");
	}
	return result;
}

// --- render --------------------------------------------------------------

// "index=value,index=value" into values[0..count-1]; records the indexes set.
bool readIndexedValues(const Arguments& args, const QString& key, double* values, int count, QSet<int>* given)
{
	if (!args.hasValue(key)) {
		return true;
	}
	for (const QString& pair : args.value(key).split(QLatin1Char(','))) {
		const QStringList parts = pair.split(QLatin1Char('='));
		bool indexOk = false;
		bool valueOk = false;
		const int index = parts.value(0).trimmed().toInt(&indexOk);
		const double value = parts.value(1).trimmed().toDouble(&valueOk);
		if (parts.size() != 2 || !indexOk || !valueOk || index < 0 || index >= count || !std::isfinite(value) || std::abs(value) > 1000000.0) {
			return false;
		}
		values[index] = value;
		if (given) {
			given->insert(index);
		}
	}
	return true;
}

// Options for the framing and even light the library swatch
// (renderMaterialSwatch) sets itself, so --swatch refuses them rather than
// dropping them. Every other render option reaches the swatch.
const QStringList& swatchFixedOptions()
{
	static const QStringList options {QStringLiteral("--shape"), QStringLiteral("--yaw"), QStringLiteral("--pitch"), QStringLiteral("--zoom"),
		QStringLiteral("--fov"), QStringLiteral("--tiling"), QStringLiteral("--orthographic"), QStringLiteral("--flat-lightmap"),
		QStringLiteral("--doom-light"), QStringLiteral("--no-doom-distance"), QStringLiteral("--light-angle"), QStringLiteral("--orbit-seconds")};
	return options;
}

int readRenderOptions(const Arguments& args, MaterialRenderOptions* options, QString* error)
{
	if (args.hasValue(QStringLiteral("--size"))) {
		const QStringList parts = args.value(QStringLiteral("--size")).toLower().split(QLatin1Char('x'));
		bool widthOk = false;
		bool heightOk = false;
		const int width = parts.value(0).toInt(&widthOk);
		const int height = parts.value(1).toInt(&heightOk);
		if (parts.size() != 2 || !widthOk || !heightOk || width < 16 || height < 16 || width > 4096 || height > 4096) {
			*error = Text::tr("--size needs WIDTHxHEIGHT from 16x16 to 4096x4096, such as 512x384.");
			return kUsage;
		}
		options->size = QSize(width, height);
	}
	if (args.hasValue(QStringLiteral("--shape"))) {
		MaterialPreviewShape shape = MaterialPreviewShape::Wall;
		if (!materialPreviewShapeFromId(args.value(QStringLiteral("--shape")), &shape)) {
			QStringList ids;
			for (MaterialPreviewShape each : materialPreviewShapes()) {
				ids << materialPreviewShapeId(each);
			}
			*error = Text::tr("Unknown shape %1; use %2.").arg(args.value(QStringLiteral("--shape")), ids.join(QStringLiteral(", ")));
			return kUsage;
		}
		options->shape = shape;
	}
	options->pitch = defaultMaterialPreviewPitch(options->shape);
	MaterialPreviewLighting& lighting = options->lighting;
	int seed = static_cast<int>(options->seed);
	if (!readNumber(args, QStringLiteral("--time"), 0.0, 86400.0, &options->time, error)
		|| !readNumber(args, QStringLiteral("--yaw"), -360.0, 360.0, &options->yaw, error)
		|| !readNumber(args, QStringLiteral("--pitch"), -89.0, 89.0, &options->pitch, error)
		|| !readNumber(args, QStringLiteral("--zoom"), 0.1, 10.0, &options->zoom, error)
		|| !readNumber(args, QStringLiteral("--fov"), 10.0, 150.0, &options->fieldOfView, error)
		|| !readNumber(args, QStringLiteral("--tiling"), 0.0, 64.0, &options->tiling, error)
		|| !readNumber(args, QStringLiteral("--lightmap"), 0.0, 4.0, &lighting.lightmap, error)
		|| !readInteger(args, QStringLiteral("--doom-light"), 0, 255, &lighting.doomLight, error)
		|| !readInteger(args, QStringLiteral("--doom-extralight"), 0, 2, &lighting.doomExtraLight, error)
		|| !readInteger(args, QStringLiteral("--quake-lightmap"), 0, 255, &lighting.quakeLightmap, error)
		|| !readNumber(args, QStringLiteral("--quake2-intensity"), 1.0, 4.0, &lighting.quake2Intensity, error)
		|| !readNumber(args, QStringLiteral("--ambient"), 0.0, 1.0, &lighting.doom3Ambient, error)
		|| !readNumber(args, QStringLiteral("--sound"), 0.0, 1.0, &options->eval.sound, error)
		|| !readInteger(args, QStringLiteral("--seed"), 0, INT_MAX, &seed, error)
		|| !readInteger(args, QStringLiteral("--grid-ambient"), 0, 255, &lighting.gridAmbient, error)
		|| !readInteger(args, QStringLiteral("--grid-directed"), 0, 255, &lighting.gridDirected, error)
		|| !readNumber(args, QStringLiteral("--light-radius"), 0.0, 65536.0, &lighting.lightRadius, error)
		|| !readNumber(args, QStringLiteral("--orbit-seconds"), 0.5, 600.0, &lighting.lightOrbitSeconds, error)) {
		return kUsage;
	}
	options->seed = static_cast<quint32>(seed);
	if (args.hasValue(QStringLiteral("--orbit-seconds")) && args.hasValue(QStringLiteral("--light-angle"))) {
		*error = Text::tr("--light-angle holds the light still; --orbit-seconds times its orbit. Give one of them.");
		return kUsage;
	}
	if (args.hasValue(QStringLiteral("--light-angle"))) {
		if (!readNumber(args, QStringLiteral("--light-angle"), -360.0, 360.0, &lighting.lightAngle, error)) {
			return kUsage;
		}
		lighting.lightOrbit = false;
	}
	if (args.hasValue(QStringLiteral("--context"))) {
		const QString context = args.value(QStringLiteral("--context")).toLower();
		if (context == QStringLiteral("world")) {
			options->context = MaterialSurfaceContext::World;
		} else if (context == QStringLiteral("model")) {
			options->context = MaterialSurfaceContext::Model;
		} else if (context == QStringLiteral("2d")) {
			options->context = MaterialSurfaceContext::TwoD;
		} else {
			*error = Text::tr("Unknown context %1; use world, model or 2d.").arg(args.value(QStringLiteral("--context")));
			return kUsage;
		}
	}
	if (args.hasValue(QStringLiteral("--quake-renderer"))
		&& !materialQuakeRendererFromId(args.value(QStringLiteral("--quake-renderer")), &lighting.quakeRenderer)) {
		*error = Text::tr("Unknown Quake renderer %1; use glquake, modern or software.").arg(args.value(QStringLiteral("--quake-renderer")));
		return kUsage;
	}
	if (args.hasValue(QStringLiteral("--quake-style"))) {
		const QString style = args.value(QStringLiteral("--quake-style"));
		bool numbered = false;
		const int number = style.toInt(&numbered);
		QString pattern;
		if (numbered) {
			for (const QuakeLightStyle& each : quakeLightStyles()) {
				if (each.number == number) {
					pattern = each.pattern;
				}
			}
		} else {
			pattern = style.toLower();
			const bool letters = std::all_of(pattern.cbegin(), pattern.cend(), [](QChar c) { return c >= QLatin1Char('a') && c <= QLatin1Char('z'); });
			if (!letters || pattern.size() > 64) {
				pattern.clear();
			}
		}
		if (pattern.isEmpty()) {
			*error = Text::tr("--quake-style needs a style number from 0 to 11 or a pattern of up to 64 letters a-z, such as mmnmmommommnonmmonqnmmo.");
			return kUsage;
		}
		lighting.quakeStyle = pattern;
	}
	if (args.hasValue(QStringLiteral("--light-color")) && !readColor(args.value(QStringLiteral("--light-color")), &lighting.lightColor)) {
		*error = Text::tr("--light-color needs r,g,b from 0 to 255, a colour name or #rrggbb.");
		return kUsage;
	}
	if (args.hasValue(QStringLiteral("--background"))) {
		const QString background = args.value(QStringLiteral("--background"));
		if (background.compare(QStringLiteral("none"), Qt::CaseInsensitive) == 0) {
			options->background = QColor(0, 0, 0, 0);
			options->checker = false;
		} else if (!readColor(background, &options->background)) {
			*error = Text::tr("--background needs r,g,b from 0 to 255, a colour name, #rrggbb or none.");
			return kUsage;
		}
	}
	if (args.hasValue(QStringLiteral("--doom3-shading"))) {
		const QString shading = args.value(QStringLiteral("--doom3-shading")).toLower();
		if (shading == QStringLiteral("vanilla")) {
			lighting.doom3Shading = MaterialDoom3Shading::Vanilla;
		} else if (shading == QStringLiteral("bfg")) {
			lighting.doom3Shading = MaterialDoom3Shading::Bfg;
		} else {
			*error = Text::tr("Unknown Doom 3 shading %1; use vanilla or bfg.").arg(args.value(QStringLiteral("--doom3-shading")));
			return kUsage;
		}
	}
	if (args.hasValue(QStringLiteral("--filter")) && !materialFilteringFromId(args.value(QStringLiteral("--filter")), &options->filtering)) {
		*error = Text::tr("Unknown filter %1; use engine, nearest or bilinear.").arg(args.value(QStringLiteral("--filter")));
		return kUsage;
	}
	if (args.hasValue(QStringLiteral("--channel")) && !materialPreviewChannelFromId(args.value(QStringLiteral("--channel")), &options->channel)) {
		QStringList ids;
		for (MaterialPreviewChannel each : materialPreviewChannels()) {
			ids << materialPreviewChannelId(each);
		}
		*error = Text::tr("Unknown channel %1; use %2.").arg(args.value(QStringLiteral("--channel")), ids.join(QStringLiteral(", ")));
		return kUsage;
	}
	// Quake III's entity colour (rgbGen entity, alphaGen entity) is parm0-3.
	if (args.hasValue(QStringLiteral("--entity-color"))) {
		QColor color;
		if (!readColor(args.value(QStringLiteral("--entity-color")), &color)) {
			*error = Text::tr("--entity-color needs r,g,b or r,g,b,a from 0 to 255, a colour name or #rrggbb.");
			return kUsage;
		}
		options->eval.parms[0] = color.redF();
		options->eval.parms[1] = color.greenF();
		options->eval.parms[2] = color.blueF();
		options->eval.parms[3] = color.alphaF();
	}
	QSet<int> parmsGiven;
	if (!readIndexedValues(args, QStringLiteral("--parms"), options->eval.parms.data(), static_cast<int>(options->eval.parms.size()), &parmsGiven)) {
		*error = Text::tr("--parms needs index=value pairs with indexes 0 to 11, such as 0=1,1=0.5,4=2.");
		return kUsage;
	}
	if (args.hasValue(QStringLiteral("--entity-color")) && (parmsGiven.contains(0) || parmsGiven.contains(1) || parmsGiven.contains(2) || parmsGiven.contains(3))) {
		*error = Text::tr("--entity-color sets parms 0 to 3; leave them out of --parms.");
		return kUsage;
	}
	if (!readIndexedValues(args, QStringLiteral("--globals"), options->eval.globals.data(), static_cast<int>(options->eval.globals.size()), nullptr)) {
		*error = Text::tr("--globals needs index=value pairs with indexes 0 to 7, such as 0=1,3=0.5.");
		return kUsage;
	}
	options->orthographic = args.has(QStringLiteral("--orthographic"));
	lighting.lightmapSpot = !args.has(QStringLiteral("--flat-lightmap"));
	lighting.overbright = !args.has(QStringLiteral("--no-overbright"));
	lighting.doomDistance = !args.has(QStringLiteral("--no-doom-distance"));
	lighting.doomFakeContrast = !args.has(QStringLiteral("--no-fake-contrast"));
	lighting.doomBoomWrapping = args.has(QStringLiteral("--boom-wrapping"));
	lighting.doom3Specular = !args.has(QStringLiteral("--no-specular"));
	options->alternate = args.has(QStringLiteral("--alternate"));
	options->editorImage = args.has(QStringLiteral("--editor-image"));
	options->honourRejection = !args.has(QStringLiteral("--ignore-rejection"));
	options->developerDefault = args.has(QStringLiteral("--developer-default"));
	if (args.has(QStringLiteral("--no-checker"))) {
		options->checker = false;
	}
	return 0;
}

MaterialsCliResult renderCommand(const QStringList& arguments)
{
	QSet<QString> options = sourceOptions();
	options.unite(QSet<QString> {QStringLiteral("--output"), QStringLiteral("--frames"), QStringLiteral("--fps"), QStringLiteral("--columns"),
		QStringLiteral("--time"), QStringLiteral("--shape"), QStringLiteral("--size"), QStringLiteral("--yaw"), QStringLiteral("--pitch"),
		QStringLiteral("--zoom"), QStringLiteral("--fov"), QStringLiteral("--tiling"), QStringLiteral("--context"), QStringLiteral("--lightmap"),
		QStringLiteral("--doom-light"), QStringLiteral("--doom-extralight"), QStringLiteral("--quake-renderer"), QStringLiteral("--quake-style"),
		QStringLiteral("--quake-lightmap"), QStringLiteral("--quake2-intensity"), QStringLiteral("--light-color"), QStringLiteral("--light-angle"),
		QStringLiteral("--doom3-shading"), QStringLiteral("--ambient"), QStringLiteral("--parms"), QStringLiteral("--sound"), QStringLiteral("--filter"),
		QStringLiteral("--background"), QStringLiteral("--seed"), QStringLiteral("--sky"), QStringLiteral("--renderer"), QStringLiteral("--grid-ambient"),
		QStringLiteral("--grid-directed"), QStringLiteral("--light-radius"), QStringLiteral("--orbit-seconds"), QStringLiteral("--globals"),
		QStringLiteral("--entity-color"), QStringLiteral("--channel"), QStringLiteral("--solo-stage"), QStringLiteral("--up-to-stage")});
	const QSet<QString> flags {QStringLiteral("--dry-run"), QStringLiteral("--overwrite"), QStringLiteral("--swatch"), QStringLiteral("--orthographic"),
		QStringLiteral("--flat-lightmap"), QStringLiteral("--no-overbright"), QStringLiteral("--no-doom-distance"), QStringLiteral("--no-fake-contrast"),
		QStringLiteral("--boom-wrapping"), QStringLiteral("--no-specular"), QStringLiteral("--alternate"), QStringLiteral("--editor-image"),
		QStringLiteral("--ignore-rejection"), QStringLiteral("--developer-default"), QStringLiteral("--no-checker"), QStringLiteral("--no-implicit"),
		QStringLiteral("--cycle")};
	Arguments args;
	QString error;
	if (!parseArguments(arguments, flags, options, &args, &error)) {
		return fail(kUsage, error);
	}
	QString path;
	if (const int code = sourceArgument(args, &path, &error)) {
		return fail(code, error);
	}
	const bool dry = args.has(QStringLiteral("--dry-run"));
	const QString output = args.value(QStringLiteral("--output"));
	if (output.isEmpty() && !dry) {
		return fail(kUsage, Text::tr("Give --output for the image, or --dry-run to render without writing."));
	}
	if (!output.isEmpty() && !QImageWriter::supportedImageFormats().contains(QFileInfo(output).suffix().toLower().toLatin1())) {
		return fail(kUsage, Text::tr("%1 has no image type SlopStudio can write; use .png.").arg(native(output)));
	}
	int frames = 1;
	double fps = 10.0;
	int columns = 0;
	if (!readInteger(args, QStringLiteral("--frames"), 1, 240, &frames, &error) || !readNumber(args, QStringLiteral("--fps"), 0.1, 120.0, &fps, &error)
		|| !readInteger(args, QStringLiteral("--columns"), 1, 240, &columns, &error)) {
		return fail(kUsage, error);
	}
	const bool cycle = args.has(QStringLiteral("--cycle"));
	if (cycle && args.hasValue(QStringLiteral("--fps"))) {
		return fail(kUsage, Text::tr("--cycle spreads the frames over one loop of the material; leave out --fps."));
	}
	if (args.hasValue(QStringLiteral("--solo-stage")) && args.hasValue(QStringLiteral("--up-to-stage"))) {
		return fail(kUsage, Text::tr("Give --solo-stage or --up-to-stage, not both."));
	}
	int soloStageOneBased = 0;
	bool soloStageUpTo = false;
	if (args.hasValue(QStringLiteral("--solo-stage"))) {
		if (!readInteger(args, QStringLiteral("--solo-stage"), 1, 1024, &soloStageOneBased, &error)) {
			return fail(kUsage, error);
		}
	} else if (args.hasValue(QStringLiteral("--up-to-stage"))) {
		if (!readInteger(args, QStringLiteral("--up-to-stage"), 1, 1024, &soloStageOneBased, &error)) {
			return fail(kUsage, error);
		}
		soloStageUpTo = true;
	}
	const bool swatch = args.has(QStringLiteral("--swatch"));
	if (swatch) {
		QStringList refused;
		for (const QString& option : swatchFixedOptions()) {
			if (args.has(option)) {
				refused << option;
			}
		}
		if (!refused.isEmpty()) {
			return fail(kUsage, Text::tr("--swatch draws the library swatch with its own framing and lighting; leave out %1.")
									.arg(refused.join(QStringLiteral(", "))));
		}
	}
	MaterialSource source;
	if (const int code = openSource(args, path, &source, &error)) {
		return fail(code, error);
	}
	int index = -1;
	if (const int code = chooseEntry(args, source, &index, &error)) {
		return fail(code, error);
	}
	const MaterialDefinition definition = source.library.definition(index);
	MaterialRenderOptions render;
	render.shape = defaultMaterialPreviewShape(definition);
	if (const int code = readRenderOptions(args, &render, &error)) {
		return fail(code, error);
	}
	if (soloStageOneBased > 0) {
		const int stageCount = static_cast<int>(definition.stages.size());
		if (stageCount == 0) {
			return fail(kValidationFailed, Text::tr("%1 has no stages to isolate.").arg(definition.name));
		}
		if (soloStageOneBased > stageCount) {
			return fail(kUsage, Text::tr("%1 has %n stage(s); choose a 1-based stage from 1 to %2.", nullptr, stageCount).arg(definition.name).arg(stageCount));
		}
		render.soloStage = soloStageOneBased - 1;
		render.soloStageUpTo = soloStageUpTo;
	}
	if (!applyRendererChoice(arguments, &error)) {
		return fail(kUsage, error);
	}
	const int side = std::min(render.size.width(), render.size.height());
	const QSize frameSize = swatch ? QSize(side, side) : render.size;
	columns = columns > 0 ? std::min(columns, frames) : static_cast<int>(std::ceil(std::sqrt(static_cast<double>(frames))));
	const int rows = (frames + columns - 1) / columns;
	if (static_cast<qint64>(columns) * frameSize.width() > kMaximumSheetSide || static_cast<qint64>(rows) * frameSize.height() > kMaximumSheetSide) {
		return fail(kUsage, Text::tr("The frame sheet would be wider or taller than %1 pixels; lower --size or --frames.").arg(kMaximumSheetSide));
	}
	if (!output.isEmpty()) {
		if (const int code = checkOutput(args, &source, output, &error)) {
			return fail(code, error);
		}
	}

	const MaterialImageSet images = resolveMaterialImages(definition, imageSource(args, source));
	QImage sheet;
	QJsonArray frameList;
	QStringList notes;
	bool fallback = false;
	QString renderer;
	// --cycle: the frames divide one loop, as the page's Export Animation
	// Sheet does, so the sheet repeats seamlessly.
	const double cycleSeconds = cycle ? materialCycleSeconds(definition, images) : 0.0;
	const double step = cycle ? cycleSeconds / frames : 1.0 / fps;
	for (int frame = 0; frame < frames; ++frame) {
		const double time = render.time + frame * step;
		MaterialRenderOptions frameOptions = render;
		frameOptions.time = time;
		const MaterialRenderResult rendered = swatch ? renderMaterialSwatch(definition, images, source.library.tables, side, time, frameOptions)
													 : renderMaterial(definition, images, source.library.tables, frameOptions);
		if (rendered.image.isNull()) {
			const QString detail = rendered.errorDetail.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(rendered.errorDetail);
			return fail(kUnavailable, Text::tr("%1 could not be drawn: %2").arg(definition.name, rendered.error + detail));
		}
		renderer = rendered.renderer;
		if (frames == 1) {
			sheet = rendered.image;
		} else {
			if (sheet.isNull()) {
				sheet = QImage(columns * frameSize.width(), rows * frameSize.height(), QImage::Format_ARGB32);
				sheet.fill(Qt::transparent);
			}
			QPainter painter(&sheet);
			painter.drawImage(QPoint((frame % columns) * frameSize.width(), (frame / columns) * frameSize.height()), rendered.image);
		}
		for (const QString& each : std::as_const(rendered.notes)) {
			if (!notes.contains(each)) {
				notes << each;
			}
		}
		fallback = fallback || rendered.fallback;
		QJsonObject item;
		item.insert(QStringLiteral("time"), time);
		item.insert(QStringLiteral("frameIndex"), rendered.frameIndex);
		item.insert(QStringLiteral("frameName"), rendered.frameName);
		item.insert(QStringLiteral("stagesDrawn"), rendered.stagesDrawn);
		item.insert(QStringLiteral("fallback"), rendered.fallback);
		item.insert(QStringLiteral("milliseconds"), std::round(rendered.milliseconds * 100.0) / 100.0);
		item.insert(QStringLiteral("notes"), QJsonArray::fromStringList(rendered.notes));
		frameList.append(item);
	}
	if (!dry && !writeImage(output, sheet, &error)) {
		return fail(kFailure, error);
	}

	MaterialsCliResult result;
	QJsonObject payload;
	payload.insert(QStringLiteral("source"), source.path);
	payload.insert(QStringLiteral("material"), definition.name);
	payload.insert(QStringLiteral("engine"), materialEngineId(definition.engine));
	payload.insert(QStringLiteral("shape"), swatch ? QStringLiteral("swatch") : materialPreviewShapeId(render.shape));
	payload.insert(QStringLiteral("channel"), materialPreviewChannelId(render.channel));
	if (render.soloStage >= 0) {
		payload.insert(QStringLiteral("soloStage"), render.soloStage + 1);
		payload.insert(QStringLiteral("soloStageUpTo"), render.soloStageUpTo);
	}
	payload.insert(QStringLiteral("width"), sheet.width());
	payload.insert(QStringLiteral("height"), sheet.height());
	payload.insert(QStringLiteral("frameWidth"), frameSize.width());
	payload.insert(QStringLiteral("frameHeight"), frameSize.height());
	payload.insert(QStringLiteral("frameCount"), frames);
	payload.insert(QStringLiteral("fps"), 1.0 / step);
	if (cycle) {
		payload.insert(QStringLiteral("cycleSeconds"), cycleSeconds);
	}
	payload.insert(QStringLiteral("columns"), columns);
	payload.insert(QStringLiteral("frames"), frameList);
	payload.insert(QStringLiteral("fallback"), fallback);
	payload.insert(QStringLiteral("renderer"), renderer);
	payload.insert(QStringLiteral("notes"), QJsonArray::fromStringList(notes));
	payload.insert(QStringLiteral("missingImages"), QJsonArray::fromStringList(images.missing()));
	payload.insert(QStringLiteral("outputPath"), output.isEmpty() ? QString() : QFileInfo(output).absoluteFilePath());
	payload.insert(QStringLiteral("written"), !dry);
	payload.insert(QStringLiteral("dryRun"), dry);
	result.payload = payload;
	const QString shapeName = swatch ? Text::tr("Swatch") : materialPreviewShapeDisplayName(render.shape);
	result.lines << Text::tr("%1 (%2): %3, %4x%5, %n frame(s).", nullptr, frames)
						.arg(definition.name, materialEngineDisplayName(definition.engine), shapeName)
						.arg(frameSize.width())
						.arg(frameSize.height());
	if (fallback) {
		result.lines << Text::tr("The engine would not draw this material; the preview shows what it draws instead.");
	}
	for (const QString& each : std::as_const(notes)) {
		result.lines << Text::tr("Note: %1").arg(each);
	}
	if (!source.imageWarning.isEmpty()) {
		result.lines << source.imageWarning;
	} else {
		for (const QString& missing : images.missing()) {
			result.lines << Text::tr("Missing image: %1").arg(missing);
		}
	}
	result.lines << (dry ? Text::tr("Dry run: nothing written.") : Text::tr("Wrote %1.").arg(native(output)));
	return result;
}

// --- graph ---------------------------------------------------------------

QStringList graphLines(const MaterialGraph& graph)
{
	QStringList lines;
	const int nodes = static_cast<int>(graph.nodes.size());
	const int links = static_cast<int>(graph.links.size());
	lines << Text::tr("Graph of %1 (%2): %3, %4.")
				 .arg(graph.material, materialTextKindId(graph.textKind), Text::tr("%n node(s)", nullptr, nodes), Text::tr("%n link(s)", nullptr, links));
	for (const MaterialGraphNode& node : graph.nodes) {
		QString line = QStringLiteral("  %1  [%2] %3").arg(node.id, node.kind, node.title);
		if (!node.subtitle.isEmpty()) {
			line += QStringLiteral(": ") + node.subtitle;
		}
		if (node.inactive) {
			line += QLatin1Char(' ') + Text::tr("(not drawn)");
		}
		lines << line;
		for (const MaterialGraphProperty& property : node.properties) {
			lines << QStringLiteral("      %1 = %2").arg(property.id, property.value);
		}
	}
	if (!graph.links.isEmpty()) {
		lines << Text::tr("Links:");
		for (const MaterialGraphLink& link : graph.links) {
			lines << QStringLiteral("  %1.%2 -> %3.%4").arg(link.fromNode, link.fromPort, link.toNode, link.toPort);
		}
	}
	return lines;
}

MaterialsCliResult graphCommand(const QStringList& arguments)
{
	QSet<QString> options = sourceOptions();
	options.unite(QSet<QString> {QStringLiteral("--text-kind"), QStringLiteral("--edits"), QStringLiteral("--output")});
	Arguments args;
	QString error;
	if (!parseArguments(arguments, {QStringLiteral("--dry-run"), QStringLiteral("--overwrite"), QStringLiteral("--no-implicit")}, options, &args,
			&error)) {
		return fail(kUsage, error);
	}
	QString path;
	if (const int code = sourceArgument(args, &path, &error)) {
		return fail(code, error);
	}
	const bool editing = args.hasValue(QStringLiteral("--edits"));
	const bool dry = args.has(QStringLiteral("--dry-run"));
	const QString output = args.value(QStringLiteral("--output"));
	if (!editing && (args.hasValue(QStringLiteral("--output")) || dry)) {
		return fail(kUsage, Text::tr("--output and --dry-run go with --edits."));
	}
	if (editing && output.isEmpty() && !dry) {
		return fail(kUsage, Text::tr("Give --output for the edited text, or --dry-run to check the edits without writing."));
	}
	QVector<MaterialGraphEdit> edits;
	if (editing) {
		QByteArray bytes;
		if (const int code = readFileBytes(args.value(QStringLiteral("--edits")), kMaximumEditBytes, &bytes, &error)) {
			return fail(code, error);
		}
		if (!parseMaterialGraphEditsJson(bytes, &edits, &error)) {
			return fail(kUsage, error);
		}
	}
	MaterialSource source;
	if (const int code = openSource(args, path, &source, &error)) {
		return fail(code, error);
	}
	int index = -1;
	if (const int code = chooseEntry(args, source, &index, &error)) {
		return fail(code, error);
	}
	const MaterialDefinition definition = source.library.definition(index);
	MaterialTextKind kind = defaultMaterialTextKind(definition);
	if (args.hasValue(QStringLiteral("--text-kind")) && !materialTextKindFromId(args.value(QStringLiteral("--text-kind")), &kind)) {
		return fail(kUsage, Text::tr("Unknown text kind %1; use quake3-shader, doom3-material, swantbls, animdefs or wal-json.")
								.arg(args.value(QStringLiteral("--text-kind"))));
	}
	if (!textKindFits(definition.engine, kind)) {
		return fail(kUsage, Text::tr("%1 is a %2 material, not written as %3; Doom textures take swantbls or animdefs, Quake II ones wal-json.")
								.arg(definition.name, materialEngineDisplayName(definition.engine), materialTextKindId(kind)));
	}
	const MaterialGraph graph = buildMaterialGraph(definition, kind);
	MaterialsCliResult result;
	QJsonObject payload;
	payload.insert(QStringLiteral("source"), source.path);
	QJsonArray templates;
	for (const MaterialGraphNodeTemplate& each : materialGraphNodeTemplates(definition.engine, kind)) {
		QJsonObject item;
		item.insert(QStringLiteral("id"), each.id);
		item.insert(QStringLiteral("category"), each.category);
		item.insert(QStringLiteral("title"), each.title);
		item.insert(QStringLiteral("description"), each.description);
		item.insert(QStringLiteral("needsStage"), each.needsStage);
		templates.append(item);
	}
	payload.insert(QStringLiteral("nodeTemplates"), templates);
	if (!editing) {
		payload.insert(QStringLiteral("graph"), materialGraphJson(graph));
		result.lines = graphLines(graph);
		result.payload = payload;
		return result;
	}

	EditableText text;
	if (const int code = editableText(source, index, definition, kind, &text, &error)) {
		return fail(code, error);
	}
	QStringList related {definition.name};
	for (const MaterialFrame& frame : definition.classic.frames) {
		related << frame.name;
	}
	QString focus;
	QString materialName = definition.name;
	const MaterialDialect activeDialect = kind == MaterialTextKind::Doom3Material ? source.library.doom3Dialect : source.library.dialect;
	for (int number = 0; number < edits.size(); ++number) {
		MaterialGraphEdit edit = edits.at(number);
		if (edit.related.isEmpty()) {
			edit.related = related;
		}
		if (edit.kind == MaterialGraphEditKind::ExpandGuide && edit.value.isEmpty() && definition.guideExpanded && !definition.guideSourceText.isEmpty()) {
			edit.value = definition.guideSourceText;
		}
		const bool addsRange = edit.kind == MaterialGraphEditKind::AddNode
			&& (edit.nodeTemplate == QStringLiteral("doom.range") || edit.nodeTemplate == QStringLiteral("doom.animdefs.range"));
		if (addsRange && edit.value.isEmpty()) {
			edit.value = definition.kind == QStringLiteral("doom-flat") ? QStringLiteral("flat") : QStringLiteral("texture");
		}
		// A new Doom range runs to the last picture with the same name: the
		// core reads it from the names after the material in its namespace.
		if (addsRange) {
			edit.related = doomNamespaceFrom(source, definition);
		}
		const MaterialGraphEditResult applied = applyMaterialGraphEdit(text.text, kind, materialName, edit, text.path, activeDialect);
		if (!applied.ok) {
			return fail(kValidationFailed, Text::tr("Edit %1 (%2 %3): %4")
											   .arg(number + 1)
											   .arg(materialGraphEditKindId(edit.kind), edit.node, applied.error));
		}
		text.text = applied.text;
		focus = applied.focusNode;
		if (!applied.renamedTo.isEmpty()) {
			materialName = applied.renamedTo;
		}
	}
	QByteArray bytes = text.text.toUtf8();
	const bool walOutput = kind == MaterialTextKind::Quake2WalJson && QFileInfo(output).suffix().compare(QStringLiteral("wal"), Qt::CaseInsensitive) == 0;
	if (walOutput) {
		Quake2WalInfo info;
		if (!readQuake2WalInfo(text.walBytes, &info, &error) || !parseQuake2WalInfoText(text.text, &info, &error)) {
			return fail(kValidationFailed, error);
		}
		bytes = text.walBytes;
		if (!rewriteQuake2WalHeader(&bytes, info, &error)) {
			return fail(kValidationFailed, error);
		}
	}
	// What the edited text says about this material now.
	QJsonArray diagnostics;
	if (kind == MaterialTextKind::Quake3Shader || kind == MaterialTextKind::Doom3Material) {
		MaterialScript edited = parseMaterialScript(text.text, kind == MaterialTextKind::Doom3Material ? MaterialEngine::Doom3 : MaterialEngine::Quake3,
			text.path, activeDialect);
		if (kind == MaterialTextKind::Doom3Material && !source.library.guides.isEmpty()) {
			expandMaterialGuides(&edited, source.library.guides);
		}
		if (const MaterialDefinition* changed = edited.find(materialName)) {
			for (const MaterialDiagnostic& diagnostic : changed->diagnostics) {
				diagnostics.append(materialDiagnosticJson(diagnostic));
				result.lines << diagnosticLine(native(text.path), diagnostic);
			}
			payload.insert(QStringLiteral("graph"), materialGraphJson(buildMaterialGraph(*changed, kind)));
		}
	}
	if (!output.isEmpty()) {
		if (const int code = checkOutput(args, &source, output, &error)) {
			return fail(code, error);
		}
	}
	if (!dry && !writeBytes(output, bytes, &error)) {
		return fail(kFailure, error);
	}
	const int applied = static_cast<int>(edits.size());
	payload.insert(QStringLiteral("material"), materialName);
	payload.insert(QStringLiteral("textKind"), materialTextKindId(kind));
	payload.insert(QStringLiteral("edits"), applied);
	payload.insert(QStringLiteral("focusNode"), focus);
	payload.insert(QStringLiteral("diagnostics"), diagnostics);
	payload.insert(QStringLiteral("outputPath"), output.isEmpty() ? QString() : QFileInfo(output).absoluteFilePath());
	payload.insert(QStringLiteral("written"), !dry);
	payload.insert(QStringLiteral("dryRun"), dry);
	if (dry && !walOutput) {
		payload.insert(QStringLiteral("text"), text.text);
	}
	result.payload = payload;
	result.lines.prepend(Text::tr("Applied %n graph edit(s) to %1.", nullptr, applied).arg(definition.name));
	result.lines << (dry ? Text::tr("Dry run: nothing written.") : Text::tr("Wrote %1.").arg(native(output)));
	return result;
}

// --- edit ----------------------------------------------------------------

MaterialsCliResult editCommand(const QStringList& arguments)
{
	QSet<QString> options = sourceOptions();
	options.unite(QSet<QString> {QStringLiteral("--edits"), QStringLiteral("--script"), QStringLiteral("--output"), QStringLiteral("--rename"),
		QStringLiteral("--duplicate")});
	Arguments args;
	QString error;
	if (!parseArguments(arguments, {QStringLiteral("--dry-run"), QStringLiteral("--overwrite"), QStringLiteral("--strict"), QStringLiteral("--remove")},
			options, &args, &error)) {
		return fail(kUsage, error);
	}
	QString path;
	if (const int code = sourceArgument(args, &path, &error)) {
		return fail(code, error);
	}
	// One whole-definition edit of --material, instead of a JSON file.
	const int shortcuts = (args.hasValue(QStringLiteral("--rename")) ? 1 : 0) + (args.hasValue(QStringLiteral("--duplicate")) ? 1 : 0)
		+ (args.has(QStringLiteral("--remove")) ? 1 : 0);
	if (shortcuts > 1 || (shortcuts == 1 && args.hasValue(QStringLiteral("--edits")))) {
		return fail(kUsage, Text::tr("Give one of --edits, --rename, --duplicate or --remove."));
	}
	if (shortcuts == 1 && !args.hasValue(QStringLiteral("--material"))) {
		return fail(kUsage, Text::tr("--rename, --duplicate and --remove need --material."));
	}
	if (shortcuts == 0 && !args.hasValue(QStringLiteral("--edits"))) {
		return fail(kUsage, Text::tr("Give the edits as a JSON file with --edits, or one of --rename, --duplicate or --remove with --material."));
	}
	const bool dry = args.has(QStringLiteral("--dry-run"));
	const QString output = args.value(QStringLiteral("--output"));
	if (output.isEmpty() && !dry) {
		return fail(kUsage, Text::tr("Give --output for the edited script, or --dry-run to check the edits without writing."));
	}
	QVector<MaterialEdit> edits;
	if (shortcuts == 1) {
		MaterialEdit edit;
		edit.material = args.value(QStringLiteral("--material"));
		if (args.hasValue(QStringLiteral("--rename"))) {
			edit.kind = MaterialEditKind::RenameDefinition;
			edit.text = args.value(QStringLiteral("--rename"));
		} else if (args.hasValue(QStringLiteral("--duplicate"))) {
			edit.kind = MaterialEditKind::DuplicateDefinition;
			edit.text = args.value(QStringLiteral("--duplicate"));
		} else {
			edit.kind = MaterialEditKind::RemoveDefinition;
		}
		edits.push_back(edit);
	} else {
		QByteArray editBytes;
		if (const int code = readFileBytes(args.value(QStringLiteral("--edits")), kMaximumEditBytes, &editBytes, &error)) {
			return fail(code, error);
		}
		if (!parseMaterialEditsJson(editBytes, args.value(QStringLiteral("--material")), &edits, &error)) {
			return fail(kUsage, error);
		}
	}
	MaterialSource source;
	if (const int code = openSource(args, path, &source, &error)) {
		return fail(code, error);
	}
	int scriptIndex = source.looseScript;
	if (scriptIndex >= 0 && args.hasValue(QStringLiteral("--script"))) {
		return fail(kUsage, Text::tr("--script picks a script in a package; %1 is a script already.").arg(native(source.path)));
	}
	if (scriptIndex < 0 && args.hasValue(QStringLiteral("--script"))) {
		const QString wanted = QDir::fromNativeSeparators(args.value(QStringLiteral("--script")));
		QStringList known;
		for (int index = 0; index < source.library.scripts.size(); ++index) {
			const QString& scriptPath = source.library.scripts.at(index).path;
			if (scriptPath.compare(wanted, Qt::CaseInsensitive) == 0) {
				scriptIndex = index;
			}
			known << scriptPath;
		}
		if (scriptIndex < 0) {
			constexpr int kListed = 10;
			const int count = static_cast<int>(known.size());
			if (count == 0) {
				return fail(kNotFound, Text::tr("%1 has no script %2, and no material scripts at all.").arg(native(source.path), wanted));
			}
			QString list = known.mid(0, kListed).join(QStringLiteral(", "));
			if (count > kListed) {
				const int more = count - kListed;
				list += QLatin1Char(' ') + Text::tr("and %n more", nullptr, more);
			}
			return fail(kNotFound, Text::tr("%1 has no script %2; its scripts are %3.").arg(native(source.path), wanted, list));
		}
	} else if (scriptIndex < 0) {
		if (!args.hasValue(QStringLiteral("--material"))) {
			return fail(kUsage, Text::tr("Name the script with --script, or a material it defines with --material."));
		}
		int entry = -1;
		if (const int code = chooseEntry(args, source, &entry, &error)) {
			return fail(code, error);
		}
		scriptIndex = source.library.entries.at(entry).scriptIndex;
		if (scriptIndex < 0) {
			return fail(kValidationFailed, Text::tr("%1 is not defined in a script.").arg(args.value(QStringLiteral("--material"))));
		}
	}
	const MaterialScript& script = source.library.scripts.at(scriptIndex);
	const QString scriptLocation = scriptIndex == source.looseScript ? native(source.looseScriptFile) : script.path;
	// --rename and --duplicate: a name the engine's lexer reads back as one.
	if (shortcuts == 1 && !args.has(QStringLiteral("--remove"))) {
		const QString newName = args.value(args.hasValue(QStringLiteral("--rename")) ? QStringLiteral("--rename") : QStringLiteral("--duplicate")).trimmed();
		QString nameError;
		if (!isValidMaterialName(script.engine, newName, &nameError)) {
			return fail(kUsage, nameError.isEmpty() ? Text::tr("%1 is not a valid material name.").arg(newName) : nameError);
		}
	}
	const MaterialEditResult edited = applyMaterialEdits(script, edits);
	if (!edited.ok) {
		return fail(kValidationFailed, edited.error);
	}
	MaterialsCliResult result;
	QJsonArray diagnostics;
	int errors = 0;
	for (const MaterialDiagnostic& diagnostic : edited.script.allDiagnostics()) {
		if (diagnostic.severity == MaterialDiagnosticSeverity::Error) {
			++errors;
		}
		diagnostics.append(materialDiagnosticJson(diagnostic));
		result.lines << diagnosticLine(scriptLocation, diagnostic);
	}
	if (errors > 0 && args.has(QStringLiteral("--strict"))) {
		return fail(kValidationFailed, Text::tr("The edited script has %n error(s); nothing written (--strict).", nullptr, errors));
	}
	if (!output.isEmpty()) {
		if (const int code = checkOutput(args, &source, output, &error)) {
			return fail(code, error);
		}
	}
	if (!dry && !writeBytes(output, edited.text.toUtf8(), &error)) {
		return fail(kFailure, error);
	}
	QJsonArray materials;
	for (const MaterialDefinition& each : edited.script.materials) {
		materials.append(each.name);
	}
	const int applied = static_cast<int>(edits.size());
	QJsonObject payload;
	payload.insert(QStringLiteral("source"), source.path);
	payload.insert(QStringLiteral("script"), scriptLocation);
	payload.insert(QStringLiteral("edits"), applied);
	payload.insert(QStringLiteral("changeStart"), edited.changeStart);
	payload.insert(QStringLiteral("changeEnd"), edited.changeEnd);
	payload.insert(QStringLiteral("materials"), materials);
	payload.insert(QStringLiteral("errors"), errors);
	payload.insert(QStringLiteral("diagnostics"), diagnostics);
	payload.insert(QStringLiteral("outputPath"), output.isEmpty() ? QString() : QFileInfo(output).absoluteFilePath());
	payload.insert(QStringLiteral("written"), !dry);
	payload.insert(QStringLiteral("dryRun"), dry);
	if (dry) {
		payload.insert(QStringLiteral("text"), edited.text);
	}
	result.payload = payload;
	result.lines.prepend(Text::tr("Applied %n edit(s) to %1.", nullptr, applied).arg(scriptLocation));
	result.lines << (dry ? Text::tr("Dry run: nothing written.") : Text::tr("Wrote %1.").arg(native(output)));
	return result;
}

// --- templates and new -----------------------------------------------------

MaterialsCliResult templatesCommand(const QStringList& arguments)
{
	Arguments args;
	QString error;
	if (!parseArguments(arguments, {}, {QStringLiteral("--engine")}, &args, &error)) {
		return fail(kUsage, error);
	}
	if (const int code = noPositional(args, &error)) {
		return fail(code, error);
	}
	MaterialEngine engine = MaterialEngine::Unknown;
	if (const int code = readEngine(args, &engine, &error)) {
		return fail(code, error);
	}
	MaterialsCliResult result;
	QJsonArray list;
	for (const MaterialTemplate& each : materialTemplates(engine)) {
		QJsonObject item;
		item.insert(QStringLiteral("id"), each.id);
		item.insert(QStringLiteral("engine"), materialEngineId(each.engine));
		item.insert(QStringLiteral("name"), each.displayName);
		item.insert(QStringLiteral("description"), each.description);
		item.insert(QStringLiteral("body"), each.body);
		list.append(item);
		result.lines << QStringLiteral("%1  %2  %3: %4").arg(each.id, materialEngineId(each.engine), each.displayName, each.description);
	}
	result.payload.insert(QStringLiteral("templates"), list);
	return result;
}

MaterialsCliResult newCommand(const QStringList& arguments)
{
	Arguments args;
	QString error;
	if (!parseArguments(arguments, {QStringLiteral("--append"), QStringLiteral("--overwrite"), QStringLiteral("--dry-run")},
			{QStringLiteral("--template"), QStringLiteral("--name"), QStringLiteral("--image"), QStringLiteral("--output")}, &args, &error)) {
		return fail(kUsage, error);
	}
	if (const int code = noPositional(args, &error)) {
		return fail(code, error);
	}
	if (!args.hasValue(QStringLiteral("--template")) || !args.hasValue(QStringLiteral("--name"))) {
		return fail(kUsage, Text::tr("Give --template (see material templates) and --name for the new material."));
	}
	MaterialTemplate materialTemplate;
	if (!materialTemplateById(args.value(QStringLiteral("--template")), &materialTemplate)) {
		return fail(kNotFound, Text::tr("Unknown template %1; list them with material templates.").arg(args.value(QStringLiteral("--template"))));
	}
	const QString name = args.value(QStringLiteral("--name")).trimmed();
	// The engine's own lexer decides what reads back as one name.
	QString nameError;
	if (!isValidMaterialName(materialTemplate.engine, name, &nameError)) {
		return fail(kUsage, nameError.isEmpty() ? Text::tr("%1 is not a valid material name.").arg(name) : nameError);
	}
	const QString text = instantiateMaterialTemplate(materialTemplate, name, args.value(QStringLiteral("--image")));
	const MaterialScript check = parseMaterialScript(text, materialTemplate.engine);
	const MaterialDefinition* created = check.find(name);
	if (!created || created->errorCount() > 0) {
		return fail(kValidationFailed, Text::tr("The template does not make a valid material named %1.").arg(name));
	}
	const QString output = args.value(QStringLiteral("--output"));
	const bool append = args.has(QStringLiteral("--append"));
	const bool dry = args.has(QStringLiteral("--dry-run"));
	if (append && output.isEmpty()) {
		return fail(kUsage, Text::tr("--append needs --output naming the script to add to."));
	}
	// The engine reads a script by its extension: Quake III text in a .mtr
	// (or Doom 3 text in a .shader) is read wrongly or dropped.
	const MaterialEngine outputEngine = output.isEmpty() ? MaterialEngine::Unknown : materialEngineForScriptPath(output);
	if (outputEngine != MaterialEngine::Unknown && outputEngine != materialTemplate.engine) {
		const QString extension = materialTemplate.engine == MaterialEngine::Doom3 ? QStringLiteral(".mtr") : QStringLiteral(".shader");
		return fail(kUsage, Text::tr("%1 is a %2 template; write it to a %3 script.")
								.arg(materialTemplate.id, materialEngineDisplayName(materialTemplate.engine), extension));
	}
	QString written = text;
	if (!written.endsWith(QLatin1Char('\n'))) {
		written += QLatin1Char('\n');
	}
	if (append) {
		if (!QFileInfo::exists(output)) {
			return fail(kNotFound, Text::tr("%1 does not exist; leave out --append to create it.").arg(native(output)));
		}
		MaterialScript script;
		// Read as its extension says; only a script without one takes the
		// template's engine.
		if (!loadMaterialScript(output, &script, &error, outputEngine == MaterialEngine::Unknown ? materialTemplate.engine : MaterialEngine::Unknown)) {
			return fail(kFailure, error);
		}
		if (script.find(name)) {
			return fail(kValidationFailed, Text::tr("%1 already defines %2.").arg(native(output), name));
		}
		MaterialEdit edit;
		edit.kind = MaterialEditKind::AddDefinition;
		edit.text = text;
		const MaterialEditResult edited = applyMaterialEdit(script, edit);
		if (!edited.ok) {
			return fail(kValidationFailed, edited.error);
		}
		written = edited.text;
	} else if (!output.isEmpty()) {
		if (const int code = checkOutput(args, nullptr, output, &error)) {
			return fail(code, error);
		}
	}
	if (!output.isEmpty() && !dry && !writeBytes(output, written.toUtf8(), &error)) {
		return fail(kFailure, error);
	}
	MaterialsCliResult result;
	result.payload.insert(QStringLiteral("template"), materialTemplate.id);
	result.payload.insert(QStringLiteral("engine"), materialEngineId(materialTemplate.engine));
	result.payload.insert(QStringLiteral("name"), name);
	result.payload.insert(QStringLiteral("text"), text);
	result.payload.insert(QStringLiteral("outputPath"), output.isEmpty() ? QString() : QFileInfo(output).absoluteFilePath());
	result.payload.insert(QStringLiteral("appended"), append);
	result.payload.insert(QStringLiteral("written"), !output.isEmpty() && !dry);
	result.payload.insert(QStringLiteral("dryRun"), dry);
	if (output.isEmpty()) {
		result.lines = text.split(QLatin1Char('\n'));
		while (!result.lines.isEmpty() && result.lines.constLast().isEmpty()) {
			result.lines.removeLast();
		}
	} else if (dry) {
		result.lines << Text::tr("Dry run: nothing written.");
	} else {
		result.lines << (append ? Text::tr("Added %1 to %2.") : Text::tr("Wrote %1 to %2.")).arg(name, native(output));
	}
	return result;
}

// --- doom-tables -----------------------------------------------------------

MaterialsCliResult doomTablesCommand(const QStringList& arguments)
{
	Arguments args;
	QString error;
	if (!parseArguments(arguments, {QStringLiteral("--dry-run"), QStringLiteral("--overwrite")},
			{QStringLiteral("--input"), QStringLiteral("--output-dir"), QStringLiteral("--base")}, &args, &error)) {
		return fail(kUsage, error);
	}
	QString path;
	if (const int code = sourceArgument(args, &path, &error)) {
		return fail(code, error);
	}
	const QFileInfo info(path);
	if (!info.exists()) {
		return fail(kNotFound, Text::tr("%1 does not exist.").arg(native(path)));
	}
	QVector<DoomAnimationRange> ranges;
	QVector<DoomSwitchPair> switches;
	QString animationSource;
	QString switchSource;
	int animdefs = 0;
	MaterialSource source;
	const QString suffix = info.suffix().toLower();
	if (info.isFile() && (suffix == QStringLiteral("txt") || suffix == QStringLiteral("dat"))) {
		QByteArray bytes;
		if (const int code = readFileBytes(path, kMaximumEditBytes, &bytes, &error)) {
			return fail(code, error);
		}
		QVector<MaterialDiagnostic> diagnostics;
		if (!parseSwantblsText(QString::fromUtf8(bytes), &ranges, &switches, &diagnostics)) {
			QStringList problems;
			for (const MaterialDiagnostic& diagnostic : std::as_const(diagnostics)) {
				problems << diagnosticLine(native(path), diagnostic);
			}
			return fail(kValidationFailed, problems.isEmpty() ? Text::tr("%1 is not SWANTBLS text.").arg(native(path)) : problems.join(QLatin1Char('\n')));
		}
		animationSource = QStringLiteral("swantbls");
		switchSource = QStringLiteral("swantbls");
	} else {
		if (const int code = openSource(args, path, &source, &error)) {
			return fail(code, error);
		}
		if (!source.library.doomCatalog) {
			return fail(kNotFound, Text::tr("%1 has no Doom textures or flats.").arg(native(path)));
		}
		ranges = source.library.doomCatalog->ranges;
		switches = source.library.doomCatalog->switches;
		animationSource = source.library.doomCatalog->animationSource;
		switchSource = source.library.doomCatalog->switchSource;
		animdefs = static_cast<int>(source.library.doomCatalog->animdefs.size());
	}
	const QString text = swantblsText(ranges, switches);
	const QByteArray animated = boomAnimatedLump(ranges);
	const QByteArray switchLump = boomSwitchesLump(switches);
	const bool dry = args.has(QStringLiteral("--dry-run"));
	QJsonArray outputs;
	if (args.hasValue(QStringLiteral("--output-dir"))) {
		const QDir folder(args.value(QStringLiteral("--output-dir")));
		const QVector<std::pair<QString, QByteArray>> files {{folder.filePath(QStringLiteral("ANIMATED.lmp")), animated},
			{folder.filePath(QStringLiteral("SWITCHES.lmp")), switchLump}, {folder.filePath(QStringLiteral("SWANTBLS.txt")), text.toUtf8()}};
		if (!folder.exists() && !dry && !QDir().mkpath(folder.absolutePath())) {
			return fail(kFailure, Text::tr("Could not create %1.").arg(native(folder.absolutePath())));
		}
		for (const auto& file : files) {
			if (folder.exists()) {
				if (const int code = checkOutput(args, source.archive ? &source : nullptr, file.first, &error)) {
					return fail(code, error);
				}
			}
			outputs.append(QFileInfo(file.first).absoluteFilePath());
		}
		if (!dry) {
			for (const auto& file : files) {
				if (!writeBytes(file.first, file.second, &error)) {
					return fail(kFailure, error);
				}
			}
		}
	}
	MaterialsCliResult result;
	QJsonArray rangeList;
	for (const DoomAnimationRange& range : std::as_const(ranges)) {
		QJsonObject item;
		item.insert(QStringLiteral("type"), range.texture ? QStringLiteral("texture") : QStringLiteral("flat"));
		item.insert(QStringLiteral("first"), range.first);
		item.insert(QStringLiteral("last"), range.last);
		item.insert(QStringLiteral("tics"), range.tics);
		item.insert(QStringLiteral("decals"), range.decals);
		item.insert(QStringLiteral("source"), range.source);
		rangeList.append(item);
	}
	QJsonArray switchList;
	for (const DoomSwitchPair& pair : std::as_const(switches)) {
		QJsonObject item;
		item.insert(QStringLiteral("off"), pair.off);
		item.insert(QStringLiteral("on"), pair.on);
		item.insert(QStringLiteral("episode"), pair.episode);
		item.insert(QStringLiteral("source"), pair.source);
		switchList.append(item);
	}
	result.payload.insert(QStringLiteral("source"), info.absoluteFilePath());
	result.payload.insert(QStringLiteral("animationSource"), animationSource);
	result.payload.insert(QStringLiteral("switchSource"), switchSource);
	result.payload.insert(QStringLiteral("ranges"), rangeList);
	result.payload.insert(QStringLiteral("switches"), switchList);
	result.payload.insert(QStringLiteral("animdefsEntries"), animdefs);
	result.payload.insert(QStringLiteral("swantbls"), text);
	result.payload.insert(QStringLiteral("outputs"), outputs);
	result.payload.insert(QStringLiteral("written"), !outputs.isEmpty() && !dry);
	result.payload.insert(QStringLiteral("dryRun"), dry);
	const int rangeCount = static_cast<int>(ranges.size());
	const int switchCount = static_cast<int>(switches.size());
	result.lines << Text::tr("%1 (%2), %3 (%4).")
						.arg(Text::tr("%n animated range(s)", nullptr, rangeCount), animationSource, Text::tr("%n switch(es)", nullptr, switchCount),
							switchSource);
	if (animdefs > 0) {
		result.lines << Text::tr("ANIMDEFS also defines %n entry(s); ports that read it use those first.", nullptr, animdefs);
	}
	if (outputs.isEmpty()) {
		result.lines << QString() << text.trimmed();
	} else if (dry) {
		result.lines << Text::tr("Dry run: nothing written.");
	} else {
		for (const QJsonValue& written : std::as_const(outputs)) {
			result.lines << Text::tr("Wrote %1.").arg(native(written.toString()));
		}
	}
	return result;
}

// --- wal -------------------------------------------------------------------

MaterialsCliResult walCommand(const QStringList& arguments)
{
	Arguments args;
	QString error;
	if (!parseArguments(arguments, {QStringLiteral("--dry-run"), QStringLiteral("--overwrite")},
			{QStringLiteral("--input"), QStringLiteral("--material"), QStringLiteral("--metadata"), QStringLiteral("--output")}, &args, &error)) {
		return fail(kUsage, error);
	}
	QString path;
	if (const int code = sourceArgument(args, &path, &error)) {
		return fail(code, error);
	}
	const QFileInfo info(path);
	if (!info.exists()) {
		return fail(kNotFound, Text::tr("%1 does not exist.").arg(native(path)));
	}
	QByteArray bytes;
	QString walPath = info.absoluteFilePath();
	MaterialSource source;
	if (info.isFile() && info.suffix().compare(QStringLiteral("wal"), Qt::CaseInsensitive) == 0) {
		if (const int code = readFileBytes(path, kMaximumWalBytes, &bytes, &error)) {
			return fail(code, error);
		}
	} else {
		if (!args.hasValue(QStringLiteral("--material"))) {
			return fail(kUsage, Text::tr("Name the texture with --material, such as e1u1/floor1_3."));
		}
		source.path = info.absoluteFilePath();
		source.archive = std::make_shared<PackageArchive>();
		if (!source.archive->load(path, &error)) {
			return fail(kFailure, Text::tr("Could not open %1: %2").arg(native(path), error));
		}
		walPath = quake2WalPath(args.value(QStringLiteral("--material")));
		if (!readArchiveEntry(*source.archive, walPath, kMaximumWalBytes, &bytes, &error)) {
			return fail(kNotFound, error);
		}
	}
	Quake2WalInfo wal;
	if (!readQuake2WalInfo(bytes, &wal, &error)) {
		return fail(kValidationFailed, error);
	}
	const bool dry = args.has(QStringLiteral("--dry-run"));
	const QString output = args.value(QStringLiteral("--output"));
	const bool rewriting = args.hasValue(QStringLiteral("--metadata"));
	// Without --metadata the output is the .wal_json sidecar: refuse a .wal
	// name, which would replace a texture with JSON text.
	if (!rewriting && !output.isEmpty()
		&& (QFileInfo(output).suffix().compare(QStringLiteral("wal"), Qt::CaseInsensitive) == 0 || samePath(output, path))) {
		return fail(kUsage, Text::tr("--output without --metadata writes the .wal_json sidecar; name it .wal_json, or add --metadata to rewrite the WAL."));
	}
	if (rewriting) {
		if (output.isEmpty() && !dry) {
			return fail(kUsage, Text::tr("Give --output for the rewritten WAL, or --dry-run to check the metadata."));
		}
		QByteArray metadata;
		if (const int code = readFileBytes(args.value(QStringLiteral("--metadata")), kMaximumEditBytes, &metadata, &error)) {
			return fail(code, error);
		}
		Quake2WalInfo edited = wal;
		if (!parseQuake2WalInfoText(QString::fromUtf8(metadata), &edited, &error)) {
			return fail(kValidationFailed, error);
		}
		if (edited.size != wal.size) {
			return fail(kValidationFailed, Text::tr("The metadata gives a different size; a WAL header cannot resize its pixels."));
		}
		if (!rewriteQuake2WalHeader(&bytes, edited, &error)) {
			return fail(kValidationFailed, error);
		}
		wal = edited;
	}
	if (!output.isEmpty()) {
		if (const int code = checkOutput(args, source.archive ? &source : nullptr, output, &error)) {
			return fail(code, error);
		}
		if (!dry && !writeBytes(output, rewriting ? bytes : quake2WalInfoText(wal).toUtf8(), &error)) {
			return fail(kFailure, error);
		}
	}
	const QStringList surfaceFlags = quake2FlagIds(wal.surfaceFlags, quake2SurfaceFlagDescriptors());
	const QStringList contentFlags = quake2FlagIds(wal.contentFlags, quake2ContentFlagDescriptors());
	MaterialsCliResult result;
	result.payload.insert(QStringLiteral("path"), walPath);
	result.payload.insert(QStringLiteral("name"), wal.name);
	result.payload.insert(QStringLiteral("nextFrame"), wal.nextFrame);
	result.payload.insert(QStringLiteral("width"), wal.size.width());
	result.payload.insert(QStringLiteral("height"), wal.size.height());
	result.payload.insert(QStringLiteral("surfaceFlags"), static_cast<qint64>(wal.surfaceFlags));
	result.payload.insert(QStringLiteral("surfaceFlagIds"), QJsonArray::fromStringList(surfaceFlags));
	result.payload.insert(QStringLiteral("contentFlags"), static_cast<qint64>(wal.contentFlags));
	result.payload.insert(QStringLiteral("contentFlagIds"), QJsonArray::fromStringList(contentFlags));
	result.payload.insert(QStringLiteral("value"), wal.value);
	result.payload.insert(QStringLiteral("sidecar"), quake2WalInfoText(wal));
	result.payload.insert(QStringLiteral("rewritten"), rewriting);
	result.payload.insert(QStringLiteral("outputPath"), output.isEmpty() ? QString() : QFileInfo(output).absoluteFilePath());
	result.payload.insert(QStringLiteral("written"), !output.isEmpty() && !dry);
	result.payload.insert(QStringLiteral("dryRun"), dry);
	result.lines << Text::tr("WAL %1: %2x%3").arg(wal.name).arg(wal.size.width()).arg(wal.size.height());
	result.lines << Text::tr("Next frame: %1").arg(wal.nextFrame.isEmpty() ? QStringLiteral("-") : wal.nextFrame);
	result.lines << Text::tr("Surface flags: %1").arg(surfaceFlags.isEmpty() ? QStringLiteral("-") : surfaceFlags.join(QStringLiteral(", ")));
	result.lines << Text::tr("Content flags: %1").arg(contentFlags.isEmpty() ? QStringLiteral("-") : contentFlags.join(QStringLiteral(", ")));
	result.lines << Text::tr("Value: %1").arg(wal.value);
	if (!output.isEmpty()) {
		result.lines << (dry ? Text::tr("Dry run: nothing written.") : Text::tr("Wrote %1.").arg(native(output)));
	}
	return result;
}

// --- usage -----------------------------------------------------------------

// The key MaterialUsageIndex::maps names a map by.
QString usageMapKey(const MaterialMapUse& use)
{
	return use.mapName.isEmpty() ? use.mapPath : (use.mapPath.isEmpty() ? use.mapName : use.mapPath + QLatin1Char(':') + use.mapName);
}

// The package's own maps; with --include-base the base packages' maps too,
// as core/material_usage.h reads them (each WAD on its own, a map the
// package replaces left out, uses marked base). `baseMaps` names the base
// maps that use something.
MaterialUsageIndex scanSourceUsage(const MaterialSource& source, bool includeBase, QStringList* baseMaps)
{
	const std::shared_ptr<const PackageArchiveReader> reader = includeBase && source.library.reader ? source.library.reader : source.archive;
	MaterialUsageIndex usage = scanMaterialUsage(*reader, {}, includeBase ? MaterialUsageScope::WithBase : MaterialUsageScope::Package);
	for (auto it = usage.uses.cbegin(); it != usage.uses.cend(); ++it) {
		for (const MaterialMapUse& use : it.value()) {
			const QString key = usageMapKey(use);
			if (use.base && !baseMaps->contains(key)) {
				*baseMaps << key;
			}
		}
	}
	baseMaps->sort(Qt::CaseInsensitive);
	return usage;
}

// Which maps use a material, every material's use count, or the materials
// no map uses (--unused).
MaterialsCliResult usageCommand(const QStringList& arguments)
{
	QSet<QString> options = sourceOptions();
	options.unite(QSet<QString> {QStringLiteral("--where"), QStringLiteral("--limit")});
	Arguments args;
	QString error;
	if (!parseArguments(arguments, {QStringLiteral("--unused"), QStringLiteral("--no-implicit"), QStringLiteral("--include-base")}, options, &args,
			&error)) {
		return fail(kUsage, error);
	}
	QString path;
	if (const int code = sourceArgument(args, &path, &error)) {
		return fail(code, error);
	}
	int limit = INT_MAX;
	if (!readInteger(args, QStringLiteral("--limit"), 1, INT_MAX, &limit, &error)) {
		return fail(kUsage, error);
	}
	if (args.has(QStringLiteral("--unused")) && args.hasValue(QStringLiteral("--material"))) {
		return fail(kUsage, Text::tr("Give --material or --unused, not both."));
	}
	MaterialSource source;
	if (const int code = openSource(args, path, &source, &error)) {
		return fail(code, error);
	}
	if (!source.archive) {
		return fail(kUsage, Text::tr("Maps are read from a package, folder or WAD; %1 is a loose script.").arg(native(source.path)));
	}
	QStringList baseMaps;
	const MaterialUsageIndex usage = scanSourceUsage(source, args.has(QStringLiteral("--include-base")), &baseMaps);
	MaterialsCliResult result;
	QJsonObject payload;
	payload.insert(QStringLiteral("source"), source.path);
	payload.insert(QStringLiteral("maps"), QJsonArray::fromStringList(usage.maps));
	payload.insert(QStringLiteral("baseMaps"), QJsonArray::fromStringList(baseMaps));
	payload.insert(QStringLiteral("complete"), usage.complete);
	result.lines << Text::tr("%n map(s) read.", nullptr, static_cast<int>(usage.maps.size()));
	for (const QString& warning : usage.warnings) {
		result.lines << Text::tr("Warning: %1").arg(warning);
	}
	const auto useLine = [](const MaterialMapUse& use) {
		QString where = use.mapPath;
		if (!use.mapName.isEmpty()) {
			where = where.isEmpty() ? use.mapName : where + QLatin1Char(':') + use.mapName;
		}
		QString line = QStringLiteral("  %1  %2 x %3").arg(where, use.textureName).arg(use.count);
		if (!use.lines.isEmpty()) {
			QStringList numbers;
			for (int number : use.lines) {
				numbers << QString::number(number);
			}
			line += QLatin1Char(' ') + Text::tr("(lines %1)").arg(numbers.join(QStringLiteral(", ")));
		}
		return line;
	};
	if (args.hasValue(QStringLiteral("--material"))) {
		const QString name = args.value(QStringLiteral("--material"));
		const QVector<MaterialMapUse> uses = usage.usesOf(name);
		QJsonArray items;
		int total = 0;
		for (const MaterialMapUse& use : uses) {
			items.append(materialMapUseJson(use));
			total += use.count;
			result.lines << useLine(use);
		}
		result.lines.insert(1, uses.isEmpty() ? Text::tr("No map uses %1.").arg(name)
											  : Text::tr("%1 is used %n time(s):", nullptr, total).arg(name));
		payload.insert(QStringLiteral("material"), name);
		payload.insert(QStringLiteral("uses"), items);
		payload.insert(QStringLiteral("total"), total);
		result.payload = payload;
		return result;
	}
	QVector<int> selected;
	if (const int code = selectEntries(args, source, &selected, &error)) {
		return fail(code, error);
	}
	struct Row {
		int entry = -1;
		int total = 0;
	};
	QVector<Row> rows;
	for (int entry : std::as_const(selected)) {
		const MaterialLibraryEntry& item = source.library.entries.at(entry);
		if (item.shadowed) {
			continue;
		}
		const int total = usage.useCount(item.name);
		if (args.has(QStringLiteral("--unused")) ? total == 0 : total > 0) {
			rows.push_back({entry, total});
		}
	}
	std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.total > b.total; });
	QJsonArray items;
	const int shown = std::min(limit, static_cast<int>(rows.size()));
	for (int index = 0; index < shown; ++index) {
		const MaterialLibraryEntry& item = source.library.entries.at(rows.at(index).entry);
		QJsonObject object;
		object.insert(QStringLiteral("name"), item.name);
		object.insert(QStringLiteral("engine"), materialEngineId(item.engine));
		object.insert(QStringLiteral("uses"), rows.at(index).total);
		items.append(object);
		result.lines << QStringLiteral("  %1  %2").arg(item.name).arg(rows.at(index).total);
	}
	const int matched = static_cast<int>(rows.size());
	result.lines.insert(1, args.has(QStringLiteral("--unused")) ? Text::tr("%n material(s) no map uses:", nullptr, matched)
																: Text::tr("%n material(s) used by maps:", nullptr, matched));
	if (shown < matched) {
		result.lines << Text::tr("%n more not shown; raise --limit to see them.", nullptr, matched - shown);
	}
	payload.insert(args.has(QStringLiteral("--unused")) ? QStringLiteral("unused") : QStringLiteral("used"), items);
	payload.insert(QStringLiteral("matched"), matched);
	result.payload = payload;
	return result;
}

// --- override --------------------------------------------------------------

// The page's Override in Package: copies a base game material into the
// folder the game mounts above the base, where the game finds the copy first
// (core/material_override.h).
MaterialsCliResult overrideCommand(const QStringList& arguments)
{
	QSet<QString> options = sourceOptions();
	options.unite(QSet<QString> {QStringLiteral("--output-dir")});
	Arguments args;
	QString error;
	if (!parseArguments(arguments, {QStringLiteral("--dry-run"), QStringLiteral("--overwrite"), QStringLiteral("--no-implicit")}, options, &args,
			&error)) {
		return fail(kUsage, error);
	}
	QString path;
	if (const int code = sourceArgument(args, &path, &error)) {
		return fail(code, error);
	}
	if (!args.hasValue(QStringLiteral("--material"))) {
		return fail(kUsage, Text::tr("Name the base game material to copy with --material."));
	}
	if (!args.hasValue(QStringLiteral("--base"))) {
		return fail(kUsage, Text::tr("Give the game's own package or folder with --base; the copy overrides a material from it."));
	}
	MaterialSource source;
	if (const int code = openSource(args, path, &source, &error)) {
		return fail(code, error);
	}
	if (source.looseScript >= 0 || !source.archive) {
		return fail(kUsage, Text::tr("Give the package or folder to copy into, not a loose script."));
	}
	QString outputDir = args.value(QStringLiteral("--output-dir"));
	if (outputDir.isEmpty()) {
		if (!QFileInfo(source.path).isDir()) {
			return fail(kUsage, Text::tr("%1 is a package file; give --output-dir with the folder the game mounts above its base.").arg(native(source.path)));
		}
		outputDir = source.path;
	}
	const QFileInfo folderInfo(outputDir);
	if (!folderInfo.exists()) {
		return fail(kNotFound, Text::tr("The folder %1 does not exist.").arg(native(outputDir)));
	}
	if (!folderInfo.isDir()) {
		return fail(kUsage, Text::tr("%1 is not a folder; --output-dir takes the folder to copy into.").arg(native(outputDir)));
	}
	int index = -1;
	if (const int code = chooseEntry(args, source, &index, &error)) {
		return fail(code, error);
	}
	const MaterialLibraryEntry& entry = source.library.entries.at(index);
	if (!entry.base) {
		return fail(kValidationFailed,
			Text::tr("%1 is already the package's own material (%2); only a base game material is copied.").arg(entry.name, entryLocation(source, entry)));
	}
	const MaterialDialect activeDialect = entry.engine == MaterialEngine::Doom3 ? source.library.doom3Dialect : source.library.dialect;
	MaterialOverride copy;
	if (!materialOverrideForEntry(source.library, index, activeDialect, &copy, &error)) {
		return fail(kValidationFailed, error);
	}
	// Package paths are relative and stay inside the folder.
	const QString relative = QDir::cleanPath(copy.virtualPath);
	if (relative.isEmpty() || QDir::isAbsolutePath(relative) || relative == QStringLiteral("..") || relative.startsWith(QStringLiteral("../"))) {
		return fail(kValidationFailed, Text::tr("%1 is not a path inside the package.").arg(copy.virtualPath));
	}
	const QString target = QDir(folderInfo.absoluteFilePath()).filePath(relative);
	const QFileInfo targetInfo(target);
	if (targetInfo.exists() && targetInfo.isDir()) {
		return fail(kUsage, Text::tr("%1 is a folder; the copy cannot go there.").arg(native(target)));
	}
	const bool dry = args.has(QStringLiteral("--dry-run"));
	QByteArray bytes;
	bool appended = false;
	if (copy.copiesFile()) {
		if (targetInfo.exists() && !args.has(QStringLiteral("--overwrite"))) {
			return fail(kFailure, Text::tr("%1 already exists; use --overwrite to replace it.").arg(native(target)));
		}
		bytes = copy.fileBytes;
	} else {
		// The override script gathers every copy: a new one, or this one added
		// to the end of it.
		QString existing;
		if (targetInfo.exists()) {
			MaterialScript script;
			if (!loadMaterialScript(target, &script, &error, copy.engine, activeDialect)) {
				return fail(kFailure, error);
			}
			existing = script.text;
		}
		QString text;
		if (!materialOverrideScriptText(existing, copy, activeDialect, &text, &error)) {
			return fail(kValidationFailed, error);
		}
		appended = !existing.trimmed().isEmpty();
		bytes = text.toUtf8();
	}
	if (!dry) {
		if (!QDir().mkpath(targetInfo.absolutePath())) {
			return fail(kFailure, Text::tr("Could not create %1.").arg(native(targetInfo.absolutePath())));
		}
		if (!writeBytes(target, bytes, &error)) {
			return fail(kFailure, error);
		}
	}
	MaterialsCliResult result;
	result.payload.insert(QStringLiteral("source"), source.path);
	result.payload.insert(QStringLiteral("material"), copy.name);
	result.payload.insert(QStringLiteral("engine"), materialEngineId(copy.engine));
	result.payload.insert(QStringLiteral("from"), entryLocation(source, entry));
	result.payload.insert(QStringLiteral("fromLayer"), entry.sourceLayer);
	result.payload.insert(QStringLiteral("virtualPath"), relative);
	result.payload.insert(QStringLiteral("copy"), copy.copiesFile() ? QStringLiteral("file") : QStringLiteral("definition"));
	if (!copy.copiesFile()) {
		result.payload.insert(QStringLiteral("text"), copy.definitionText);
		result.payload.insert(QStringLiteral("dialect"), materialDialectId(activeDialect));
	}
	result.payload.insert(QStringLiteral("bytes"), static_cast<qint64>(bytes.size()));
	result.payload.insert(QStringLiteral("appended"), appended);
	result.payload.insert(QStringLiteral("outputPath"), QFileInfo(target).absoluteFilePath());
	result.payload.insert(QStringLiteral("written"), !dry);
	result.payload.insert(QStringLiteral("dryRun"), dry);
	result.lines << (appended ? Text::tr("%1 (from %2) goes at the end of %3.") : Text::tr("%1 (from %2) goes into %3."))
						.arg(copy.name, entryLocation(source, entry), relative);
	result.lines << (dry ? Text::tr("Dry run: nothing written.") : Text::tr("Wrote %1.").arg(native(target)));
	return result;
}

} // namespace

QStringList materialCommandActions()
{
	return {QStringLiteral("list"), QStringLiteral("inspect"), QStringLiteral("validate"), QStringLiteral("render"), QStringLiteral("graph"),
		QStringLiteral("edit"), QStringLiteral("templates"), QStringLiteral("new"), QStringLiteral("doom-tables"), QStringLiteral("wal"),
		QStringLiteral("usage"), QStringLiteral("override")};
}

MaterialsCliResult runMaterialCommand(const QString& action, const QStringList& arguments)
{
	if (action == QStringLiteral("list")) {
		return listCommand(arguments);
	}
	if (action == QStringLiteral("inspect")) {
		return inspectCommand(arguments);
	}
	if (action == QStringLiteral("validate")) {
		return validateCommand(arguments);
	}
	if (action == QStringLiteral("render")) {
		return renderCommand(arguments);
	}
	if (action == QStringLiteral("graph")) {
		return graphCommand(arguments);
	}
	if (action == QStringLiteral("edit")) {
		return editCommand(arguments);
	}
	if (action == QStringLiteral("templates")) {
		return templatesCommand(arguments);
	}
	if (action == QStringLiteral("new")) {
		return newCommand(arguments);
	}
	if (action == QStringLiteral("doom-tables")) {
		return doomTablesCommand(arguments);
	}
	if (action == QStringLiteral("wal")) {
		return walCommand(arguments);
	}
	if (action == QStringLiteral("usage")) {
		return usageCommand(arguments);
	}
	if (action == QStringLiteral("override")) {
		return overrideCommand(arguments);
	}
	if (action.isEmpty()) {
		return fail(kUsage, Text::tr("Give a material command: %1.").arg(materialCommandActions().join(QStringLiteral(", "))));
	}
	return fail(kUsage, Text::tr("Unknown material command %1; use %2.").arg(action, materialCommandActions().join(QStringLiteral(", "))));
}

} // namespace slopstudio::cli
