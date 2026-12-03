#include "core/material_library.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QSet>
#include <QStringDecoder>
#include <QtEndian>

#include <algorithm>

namespace slopstudio {
namespace {

struct Text {
	Q_DECLARE_TR_FUNCTIONS(SlopStudioMaterials)
};

QString suffixOf(const QString& path)
{
	const QString name = packageVirtualPathFileName(path);
	const int dot = name.lastIndexOf(QLatin1Char('.'));
	return dot < 0 ? QString() : name.mid(dot + 1).toLower();
}

QString withoutSuffix(const QString& path)
{
	const int slash = path.lastIndexOf(QLatin1Char('/'));
	const int dot = path.lastIndexOf(QLatin1Char('.'));
	return dot > slash ? path.left(dot) : path;
}

QString decodeText(const QByteArray& bytes)
{
	QStringDecoder decoder(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
	QString text = decoder(bytes);
	if (decoder.hasError()) {
		text = QString::fromLatin1(bytes);
	}
	return text;
}

bool isImageSuffix(const QString& suffix)
{
	static const QSet<QString> suffixes {QStringLiteral("tga"), QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("png"),
		QStringLiteral("pcx"), QStringLiteral("bmp"), QStringLiteral("dds")};
	return suffixes.contains(suffix);
}

// Doom 3 companion images are inputs to materials, not materials.
bool isDoom3CompanionImage(const QString& base)
{
	static const QStringList suffixes {QStringLiteral("_local"), QStringLiteral("_h"), QStringLiteral("_s"), QStringLiteral("_bmp"),
		QStringLiteral("_norm"), QStringLiteral("_spec"), QStringLiteral("_add"), QStringLiteral("_glow"), QStringLiteral("_fx")};
	const QString lower = base.toLower();
	for (const QString& suffix : suffixes) {
		if (lower.endsWith(suffix)) {
			return true;
		}
	}
	return false;
}

MaterialLibraryEntry entryFor(const MaterialDefinition& definition)
{
	MaterialLibraryEntry entry;
	entry.name = definition.name;
	entry.engine = definition.engine;
	entry.kind = definition.kind;
	entry.sourcePath = definition.sourcePath;
	entry.sourceLayer = definition.sourceLayer;
	entry.line = definition.span.line;
	entry.animated = definition.isAnimated();
	entry.sky = definition.isSky();
	entry.light = definition.isLight();
	entry.fog = definition.isFog();
	entry.translucent = definition.translucent || definition.coverage == QStringLiteral("translucent")
		|| (definition.engine == MaterialEngine::Quake2 && (definition.classic.surfaceFlags & (kQuake2SurfTrans33 | kQuake2SurfTrans66)) != 0);
	entry.rejected = !definition.engineRejection.isEmpty();
	entry.stageCount = static_cast<int>(definition.stages.size());
	entry.errors = definition.errorCount();
	entry.warnings = definition.warningCount();
	entry.images = definition.imageReferences();
	entry.thumbnailImage = definition.editorImage;
	if (entry.thumbnailImage.isEmpty()) {
		for (const MaterialStage& stage : definition.stages) {
			if (stage.imageKind == MaterialImageKind::File && !stage.imagePath.isEmpty()) {
				entry.thumbnailImage = stage.imagePath;
				break;
			}
		}
	}
	if (entry.thumbnailImage.isEmpty() && !definition.classic.kind.isEmpty()) {
		entry.thumbnailImage = definition.name;
	}
	return entry;
}

// Doom 3 table lookups against every table the library holds (one script
// cannot know the others'); run whenever the scripts or tables change,
// before the entries count errors and rejections.
void checkLibraryTables(QVector<MaterialScript>* scripts, const MaterialTableSet& tables)
{
	const auto find = [&tables](const QString& name) { return tables.find(name); };
	for (MaterialScript& script : *scripts) {
		if (script.engine != MaterialEngine::Doom3) {
			continue;
		}
		for (MaterialDefinition& definition : script.materials) {
			checkMaterialTables(&definition, find);
		}
	}
}

} // namespace

MaterialLayeredReader::MaterialLayeredReader(std::shared_ptr<const PackageArchiveReader> package, QVector<std::shared_ptr<const PackageArchiveReader>> base)
	: m_package(std::move(package)), m_base(std::move(base))
{
	m_base.removeAll(nullptr);
	// Lowest layer first; a path a higher layer also has is hidden, as the
	// game's search path hides it. Within one layer every entry stays (a WAD
	// repeats lump names).
	QVector<QVector<PackageEntry>> layers;
	for (int index = 0; index <= m_base.size(); ++index) {
		const PackageArchiveReader* source = layer(index);
		layers.push_back(source ? source->entries() : QVector<PackageEntry>());
	}
	QSet<QString> above;
	QVector<QVector<bool>> hidden(layers.size());
	for (int index = static_cast<int>(layers.size()) - 1; index >= 0; --index) {
		QSet<QString> mine;
		hidden[index].resize(layers.at(index).size());
		for (qsizetype entry = 0; entry < layers.at(index).size(); ++entry) {
			const PackageEntry& item = layers.at(index).at(entry);
			const QString key = item.virtualPath.toLower();
			hidden[index][entry] = item.kind == PackageEntryKind::File && above.contains(key);
			mine.insert(key);
		}
		above.unite(mine);
	}
	for (int index = 0; index < layers.size(); ++index) {
		const bool baseLayer = index < m_base.size();
		for (qsizetype entry = 0; entry < layers.at(index).size(); ++entry) {
			if (hidden.at(index).at(entry)) {
				continue;
			}
			PackageEntry item = layers.at(index).at(entry);
			if (baseLayer) {
				item.layerId = QStringLiteral("base:%1").arg(index);
			}
			if (item.kind == PackageEntryKind::File) {
				// Later entries win, as readEntryBytes searched from the end.
				m_pathIndex.insert(item.virtualPath.toLower(), m_entries.size());
			}
			m_entries.push_back(item);
			m_sources.push_back({index, entry});
		}
	}
}

const PackageArchiveReader* MaterialLayeredReader::layer(int index) const
{
	if (index >= 0 && index < m_base.size()) {
		return m_base.at(index).get();
	}
	return index == m_base.size() ? m_package.get() : nullptr;
}

PackageArchiveFormat MaterialLayeredReader::format() const
{
	return m_package ? m_package->format() : PackageArchiveFormat::Unknown;
}

QString MaterialLayeredReader::sourcePath() const
{
	return m_package ? m_package->sourcePath() : QString();
}

QString MaterialLayeredReader::wadMagic() const
{
	return m_package ? m_package->wadMagic() : QString();
}

bool MaterialLayeredReader::isOpen() const
{
	return m_package && m_package->isOpen();
}

bool MaterialLayeredReader::readEntryBytes(const QString& virtualPath, QByteArray* out, QString* error, qint64 maxBytes) const
{
	const auto found = m_pathIndex.constFind(virtualPath.toLower());
	if (found != m_pathIndex.constEnd()) {
		return readEntryAt(*found, out, error, maxBytes);
	}
	if (error) {
		*error = Text::tr("%1 is not in the package or its base packages.").arg(virtualPath);
	}
	return false;
}

bool MaterialLayeredReader::readEntryAt(qsizetype index, QByteArray* out, QString* error, qint64 maxBytes) const
{
	if (index < 0 || index >= m_sources.size()) {
		if (error) {
			*error = Text::tr("No entry %1.").arg(index);
		}
		return false;
	}
	const Source& source = m_sources.at(index);
	const PackageArchiveReader* reader = layer(source.layer);
	return reader && reader->readEntryAt(source.index, out, error, maxBytes);
}

bool MaterialLayeredReader::isBaseEntry(qsizetype index) const
{
	return index >= 0 && index < m_sources.size() && m_sources.at(index).layer < m_base.size();
}

int MaterialLibrary::indexOf(const QString& name, MaterialEngine engine) const
{
	return indexOfKind(name, engine, QString());
}

int MaterialLibrary::indexOfKind(const QString& name, MaterialEngine engine, const QString& kind) const
{
	const QString key = materialLookupKey(name);
	int fallback = -1;
	const auto consider = [&](int index) {
		const MaterialLibraryEntry& entry = entries.at(index);
		if (engine != MaterialEngine::Unknown && entry.engine != engine) {
			return false;
		}
		if (!kind.isEmpty() && entry.kind != kind) {
			return false;
		}
		if (!entry.shadowed) {
			return true;
		}
		if (fallback < 0) {
			fallback = index;
		}
		return false;
	};
	if (indexCurrent()) {
		const auto found = m_byName.constFind(key);
		if (found == m_byName.constEnd()) {
			return -1;
		}
		for (int index : *found) {
			if (consider(index)) {
				return index;
			}
		}
		return fallback;
	}
	for (int index = 0; index < entries.size(); ++index) {
		if (materialLookupKey(entries.at(index).name) == key && consider(index)) {
			return index;
		}
	}
	return fallback;
}

void MaterialLibrary::rebuildIndex()
{
	m_byName.clear();
	m_byImage.clear();
	for (int index = 0; index < entries.size(); ++index) {
		const MaterialLibraryEntry& entry = entries.at(index);
		m_byName[materialLookupKey(entry.name)].push_back(index);
		QSet<QString> images;
		for (const QString& reference : entry.images) {
			images.insert(materialLookupKey(withoutSuffix(reference)));
		}
		for (const QString& image : std::as_const(images)) {
			m_byImage[image].push_back(index);
		}
	}
	m_indexedSize = entries.size();
}

MaterialDefinition MaterialLibrary::definition(int entry) const
{
	if (entry < 0 || entry >= entries.size()) {
		return {};
	}
	const MaterialLibraryEntry& item = entries.at(entry);
	if (item.scriptIndex >= 0 && item.scriptIndex < scripts.size()) {
		const MaterialScript& script = scripts.at(item.scriptIndex);
		if (item.materialIndex >= 0 && item.materialIndex < script.materials.size()) {
			return script.materials.at(item.materialIndex);
		}
	}
	if (item.scriptIndex == -1 && item.materialIndex >= 0 && item.materialIndex < ownDefinitions.size()) {
		return ownDefinitions.at(item.materialIndex);
	}
	if (item.scriptIndex == -2 && item.materialIndex >= 0 && item.materialIndex < implicitDefinitions.size()) {
		return implicitDefinitions.at(item.materialIndex);
	}
	return {};
}

const MaterialScript* MaterialLibrary::script(int entry) const
{
	if (entry < 0 || entry >= entries.size()) {
		return nullptr;
	}
	const int index = entries.at(entry).scriptIndex;
	return index >= 0 && index < scripts.size() ? &scripts.at(index) : nullptr;
}

QVector<MaterialEngine> MaterialLibrary::engines() const
{
	QVector<MaterialEngine> list;
	for (const MaterialLibraryEntry& entry : entries) {
		if (!list.contains(entry.engine)) {
			list.push_back(entry.engine);
		}
	}
	std::sort(list.begin(), list.end(), [](MaterialEngine a, MaterialEngine b) { return static_cast<int>(a) < static_cast<int>(b); });
	return list;
}

int MaterialLibrary::count(MaterialEngine engine) const
{
	return static_cast<int>(std::count_if(entries.cbegin(), entries.cend(), [engine](const MaterialLibraryEntry& entry) { return entry.engine == engine; }));
}

QVector<int> MaterialLibrary::entriesUsingImage(const QString& image) const
{
	QVector<int> result;
	const QString key = materialLookupKey(withoutSuffix(image));
	if (indexCurrent()) {
		// Indexes were pushed in entry order, so the list is sorted.
		return m_byImage.value(key);
	}
	for (int index = 0; index < entries.size(); ++index) {
		for (const QString& reference : entries.at(index).images) {
			if (materialLookupKey(withoutSuffix(reference)) == key) {
				result.push_back(index);
				break;
			}
		}
	}
	return result;
}

void MaterialLibrary::replaceScript(int scriptIndex, const MaterialScript& script)
{
	if (scriptIndex < 0 || scriptIndex >= scripts.size()) {
		return;
	}
	scripts[scriptIndex] = script;
	if (script.engine == MaterialEngine::Doom3) {
		MaterialTableSet rebuilt;
		MaterialGuideSet rebuiltGuides;
		for (const MaterialScript& each : std::as_const(scripts)) {
			rebuilt.addAll(each.tables);
			rebuiltGuides.addAll(each.guides);
		}
		rebuilt.addStandIns();
		tables = rebuilt;
		guides = rebuiltGuides;
		if (!guides.isEmpty()) {
			for (MaterialScript& each : scripts) {
				if (each.engine == MaterialEngine::Doom3) {
					expandMaterialGuides(&each, guides);
				}
			}
		}
		checkLibraryTables(&scripts, tables);
	}
	rebuildEntries();
}

int MaterialLibrary::addScript(const MaterialScript& script)
{
	scripts.push_back(script);
	if (script.engine == MaterialEngine::Doom3) {
		tables.addAll(script.tables);
		guides.addAll(script.guides);
		if (!guides.isEmpty()) {
			for (MaterialScript& each : scripts) {
				if (each.engine == MaterialEngine::Doom3) {
					expandMaterialGuides(&each, guides);
				}
			}
		}
		checkLibraryTables(&scripts, tables);
	}
	rebuildEntries();
	return static_cast<int>(scripts.size()) - 1;
}

int MaterialLibrary::adoptScript(MaterialScript script, const QString& virtualPath)
{
	if (!virtualPath.isEmpty()) {
		script.path = virtualPath;
	}
	for (int index = 0; index < scripts.size() && !script.path.isEmpty(); ++index) {
		if (scripts.at(index).path.compare(script.path, Qt::CaseInsensitive) == 0) {
			replaceScript(index, script);
			return index;
		}
	}
	return addScript(script);
}

QString materialScriptVirtualPath(const QString& filePath, const QString& packageRoot, MaterialEngine engine)
{
	const QFileInfo file(filePath);
	if (!packageRoot.isEmpty() && QFileInfo(packageRoot).isDir()) {
		const QString relative = QDir(packageRoot).relativeFilePath(file.absoluteFilePath());
		if (!relative.startsWith(QStringLiteral("../")) && relative != QStringLiteral("..") && !QDir::isAbsolutePath(relative)) {
			return relative;
		}
	}
	const QString folder = engine == MaterialEngine::Doom3 ? QStringLiteral("materials/") : QStringLiteral("scripts/");
	return folder + file.fileName();
}

void MaterialLibrary::rebuildEntries()
{
	entries.clear();
	QSet<QString> defined;
	const auto fromBase = [this](const QString& path) { return !basePaths.isEmpty() && basePaths.contains(path.toLower()); };
	for (int scriptIndex = 0; scriptIndex < scripts.size(); ++scriptIndex) {
		const MaterialScript& script = scripts.at(scriptIndex);
		const bool baseScript = fromBase(script.path);
		for (int materialIndex = 0; materialIndex < script.materials.size(); ++materialIndex) {
			MaterialLibraryEntry entry = entryFor(script.materials.at(materialIndex));
			entry.scriptIndex = scriptIndex;
			entry.materialIndex = materialIndex;
			entry.base = baseScript;
			if (entry.sourcePath.isEmpty()) {
				entry.sourcePath = script.path;
			}
			defined.insert(materialLookupKey(entry.name));
			entries.push_back(entry);
		}
	}
	for (int index = 0; index < ownDefinitions.size(); ++index) {
		MaterialLibraryEntry entry = entryFor(ownDefinitions.at(index));
		entry.scriptIndex = -1;
		entry.materialIndex = index;
		entry.base = fromBase(entry.sourcePath);
		entries.push_back(entry);
	}
	implicitDefinitions.clear();
	for (const QString& image : std::as_const(implicitImages)) {
		QString name = withoutSuffix(image);
		if (implicitEngine == MaterialEngine::Doom3 && name.startsWith(QStringLiteral("dds/"), Qt::CaseInsensitive)) {
			name = name.mid(4);
		}
		if (defined.contains(materialLookupKey(name))) {
			continue;
		}
		MaterialDefinition definition = implicitEngine == MaterialEngine::Doom3 ? implicitDoom3Material(name)
																				 : implicitQuake3Material(name, MaterialSurfaceContext::World, image);
		definition.sourcePath = image;
		MaterialLibraryEntry entry = entryFor(definition);
		entry.scriptIndex = -2;
		entry.materialIndex = static_cast<int>(implicitDefinitions.size());
		entry.thumbnailImage = image;
		entry.base = fromBase(image);
		implicitDefinitions.push_back(definition);
		entries.push_back(entry);
	}
	resolveShadowing();
	if (!listBase) {
		entries.erase(std::remove_if(entries.begin(), entries.end(), [](const MaterialLibraryEntry& entry) { return entry.base; }), entries.end());
	}
	rebuildIndex();
}

void MaterialLibrary::resolveShadowing()
{
	// Group by engine and name; Doom walls (TEXTURE1/TEXTURE2) and flats
	// (F_START..F_END) are separate namespaces, so their kind joins the key.
	QHash<QString, QVector<int>> groups;
	for (int index = 0; index < entries.size(); ++index) {
		const MaterialLibraryEntry& entry = entries.at(index);
		QString key = materialEngineId(entry.engine) + QLatin1Char('|') + materialLookupKey(entry.name);
		if (entry.engine == MaterialEngine::Doom) {
			key += QLatin1Char('|') + entry.kind;
		}
		groups[key].push_back(index);
	}
	for (auto it = groups.cbegin(); it != groups.cend(); ++it) {
		const QVector<int>& members = it.value();
		if (members.size() < 2) {
			continue;
		}
		int winner = members.first();
		const MaterialEngine engine = entries.at(winner).engine;
		if (engine == MaterialEngine::Quake3) {
			// ioquake3 and the derivatives: the alphabetically last script
			// wins; Quake III 1.32: the first. Inside one script, its first
			// definition.
			const bool lastWins = materialDialectLastScriptWins(dialect);
			for (int member : members) {
				const QString path = entries.at(member).sourcePath.toLower();
				const QString best = entries.at(winner).sourcePath.toLower();
				if (lastWins ? path > best : path < best) {
					winner = member;
				}
			}
		}
		// Doom 3 keeps the first definition parsed, files in sorted order;
		// classic entries keep the last lump, which the scan put first.
		for (int member : members) {
			if (member == winner) {
				continue;
			}
			entries[member].shadowed = true;
			entries[member].shadowedBy = entries.at(winner).sourcePath;
		}
	}
}

MaterialEngine detectMaterialEngine(const PackageArchiveReader& reader)
{
	int shaders = 0;
	int mtr = 0;
	int wal = 0;
	int miptex = 0;
	int flats = 0;
	int doomLumps = 0;
	int truecolor = 0;
	for (const PackageEntry& entry : reader.entries()) {
		if (entry.kind != PackageEntryKind::File) {
			continue;
		}
		const QString suffix = suffixOf(entry.virtualPath);
		const QString lower = entry.virtualPath.toLower();
		if (suffix == QStringLiteral("shader")) {
			++shaders;
		} else if (suffix == QStringLiteral("mtr") || suffix == QStringLiteral("guide")) {
			++mtr;
		} else if (suffix == QStringLiteral("wal")) {
			++wal;
		} else if (entry.wadLumpType == 0x44 || entry.wadLumpType == 0x43) {
			++miptex;
		} else if (entry.typeHint == QStringLiteral("wad-flat") || lower.startsWith(QStringLiteral("flats/"))) {
			++flats;
		} else if (lower == QStringLiteral("texture1") || lower == QStringLiteral("pnames") || lower == QStringLiteral("playpal")) {
			++doomLumps;
		} else if (lower.startsWith(QStringLiteral("dds/textures/")) && suffix == QStringLiteral("dds")) {
			++mtr;
		} else if (lower.startsWith(QStringLiteral("textures/")) && isImageSuffix(suffix)) {
			++truecolor;
		}
	}
	if (mtr > 0) {
		return MaterialEngine::Doom3;
	}
	if (shaders > 0) {
		return MaterialEngine::Quake3;
	}
	if (wal > 0) {
		return MaterialEngine::Quake2;
	}
	if (miptex > 0) {
		return MaterialEngine::Quake;
	}
	if (flats > 0 || doomLumps > 0) {
		return MaterialEngine::Doom;
	}
	if (truecolor > 0) {
		return MaterialEngine::Quake3;
	}
	return MaterialEngine::Unknown;
}

MaterialLibrary scanMaterialLibrary(std::shared_ptr<const PackageArchiveReader> reader, const MaterialLibraryOptions& options,
	const MaterialLibraryProgress& progress)
{
	if (!reader) {
		return {};
	}
	QVector<std::shared_ptr<const PackageArchiveReader>> base = options.baseReaders;
	base.removeAll(nullptr);
	std::shared_ptr<const PackageArchiveReader> source = reader;
	if (!base.isEmpty()) {
		source = std::make_shared<MaterialLayeredReader>(reader, base);
	}
	MaterialLibrary library = scanMaterialLibrary(*source, options, progress);
	library.reader = source;
	library.baseCount = static_cast<int>(base.size());
	return library;
}

MaterialLibrary scanMaterialLibrary(const PackageArchiveReader& reader, const MaterialLibraryOptions& options, const MaterialLibraryProgress& progress)
{
	MaterialLibrary library;
	library.sourcePath = reader.sourcePath();
	library.listBase = options.listBaseMaterials;
	const QVector<PackageEntry> entries = reader.entries();
	// What comes from a base package: its paths, and Doom lump names whose
	// last (winning) lump is in one.
	if (const auto* layered = dynamic_cast<const MaterialLayeredReader*>(&reader); layered && layered->baseCount() > 0) {
		QHash<QString, bool> lumps;
		for (qsizetype index = 0; index < entries.size(); ++index) {
			const PackageEntry& entry = entries.at(index);
			if (entry.kind != PackageEntryKind::File) {
				continue;
			}
			const bool base = layered->isBaseEntry(index);
			if (base) {
				library.basePaths.insert(entry.virtualPath.toLower());
			}
			lumps.insert(withoutSuffix(packageVirtualPathFileName(entry.virtualPath)).toLower(), base);
		}
		// A lump the package repeats (a PWAD's TEXTURE1 or flat) is the
		// package's: Doom finds the last one.
		for (auto it = lumps.cbegin(); it != lumps.cend(); ++it) {
			if (it.value()) {
				library.basePaths.insert(it.key());
			} else {
				library.basePaths.remove(it.key());
			}
		}
	}
	const auto wanted = [&](MaterialEngine engine) { return options.engines.isEmpty() || options.engines.contains(engine); };
	const auto report = [&](int done, int total, const QString& phase) {
		if (progress && !progress(done, total, phase)) {
			library.cancelled = true;
			library.complete = false;
			return false;
		}
		return true;
	};
	qint64 totalBytes = 0;

	// 1. Scripts, in sorted path order.
	QVector<int> scriptEntries;
	for (int index = 0; index < entries.size(); ++index) {
		const PackageEntry& entry = entries.at(index);
		if (entry.kind != PackageEntryKind::File) {
			continue;
		}
		const MaterialEngine engine = materialEngineForScriptPath(entry.virtualPath);
		if (engine != MaterialEngine::Unknown && wanted(engine)) {
			scriptEntries.push_back(index);
		}
	}
	std::sort(scriptEntries.begin(), scriptEntries.end(), [&](int a, int b) {
		return entries.at(a).virtualPath.compare(entries.at(b).virtualPath, Qt::CaseInsensitive) < 0;
	});
	if (scriptEntries.size() > options.maximumScripts) {
		library.warnings << Text::tr("Only the first %1 of %2 scripts are read.").arg(options.maximumScripts).arg(scriptEntries.size());
		scriptEntries.resize(options.maximumScripts);
		library.complete = false;
	}
	const QString scriptsPhase = Text::tr("Reading material scripts");
	// Read every script first: one dialect covers all of a game's Quake III
	// scripts, worked out from them together.
	struct ScriptText {
		int entry = 0;
		QString text;
	};
	QVector<ScriptText> texts;
	QStringList quake3Texts;
	QStringList doom3Texts;
	for (int position = 0; position < scriptEntries.size(); ++position) {
		if (!report(position, static_cast<int>(scriptEntries.size()), scriptsPhase)) {
			return library;
		}
		const PackageEntry& entry = entries.at(scriptEntries.at(position));
		if (entry.sizeBytes > static_cast<quint64>(options.maximumScriptBytes) || totalBytes + static_cast<qint64>(entry.sizeBytes) > options.maximumTotalBytes) {
			library.warnings << Text::tr("%1 is skipped: it is larger than the read budget.").arg(entry.virtualPath);
			library.complete = false;
			continue;
		}
		QByteArray bytes;
		QString error;
		if (!reader.readEntryAt(scriptEntries.at(position), &bytes, &error, options.maximumScriptBytes)) {
			library.warnings << Text::tr("%1 could not be read: %2").arg(entry.virtualPath, error);
			continue;
		}
		totalBytes += bytes.size();
		texts.push_back({scriptEntries.at(position), decodeText(bytes)});
		const MaterialEngine scriptEngine = materialEngineForScriptPath(entry.virtualPath);
		if (scriptEngine == MaterialEngine::Quake3) {
			quake3Texts << texts.last().text;
		} else if (scriptEngine == MaterialEngine::Doom3) {
			doom3Texts << texts.last().text;
		}
	}
	library.dialect = (options.dialect != MaterialDialect::Automatic && materialDialectEngine(options.dialect) == MaterialEngine::Quake3)
		? options.dialect
		: detectMaterialDialect(quake3Texts, MaterialEngine::Quake3);
	library.doom3Dialect = (options.dialect != MaterialDialect::Automatic && materialDialectEngine(options.dialect) == MaterialEngine::Doom3)
		? options.dialect
		: detectMaterialDialect(doom3Texts, MaterialEngine::Doom3);
	for (const ScriptText& item : std::as_const(texts)) {
		const PackageEntry& entry = entries.at(item.entry);
		const MaterialEngine scriptEngine = materialEngineForScriptPath(entry.virtualPath);
		const MaterialDialect scriptDialect = scriptEngine == MaterialEngine::Doom3 ? library.doom3Dialect : library.dialect;
		MaterialScript script = parseMaterialScript(item.text, scriptEngine, entry.virtualPath, scriptDialect);
		const QString layer = entry.layerId.isEmpty() ? entry.sourceArchiveId : entry.layerId;
		for (MaterialDefinition& definition : script.materials) {
			definition.sourceLayer = layer;
		}
		if (script.engine == MaterialEngine::Doom3) {
			library.tables.addAll(script.tables);
			library.guides.addAll(script.guides);
		}
		library.scripts.push_back(script);
	}
	if (!library.guides.isEmpty()) {
		for (MaterialScript& script : library.scripts) {
			if (script.engine == MaterialEngine::Doom3) {
				expandMaterialGuides(&script, library.guides);
			}
		}
	}
	library.tables.addStandIns();
	checkLibraryTables(&library.scripts, library.tables);

	// 2. Images no script defines: Quake III or Doom 3 implicit materials.
	const MaterialEngine detected = detectMaterialEngine(reader);
	if (options.includeImplicit && (detected == MaterialEngine::Quake3 || detected == MaterialEngine::Doom3) && wanted(detected)) {
		library.implicitEngine = detected;
		QSet<QString> seen;
		const bool allowDds = detected == MaterialEngine::Doom3 || library.dialect == MaterialDialect::DarkPlaces
			|| library.dialect == MaterialDialect::CallOfDuty;
		// Prefer uncompressed textures/ over dds/textures/ when both exist.
		for (int pass = 0; pass < (detected == MaterialEngine::Doom3 ? 2 : 1); ++pass) {
			for (const PackageEntry& entry : entries) {
				if (entry.kind != PackageEntryKind::File) {
					continue;
				}
				const bool ddsMirror = pass == 1;
				if (!ddsMirror && !entry.virtualPath.startsWith(QStringLiteral("textures/"), Qt::CaseInsensitive)) {
					continue;
				}
				if (ddsMirror && !entry.virtualPath.startsWith(QStringLiteral("dds/textures/"), Qt::CaseInsensitive)) {
					continue;
				}
				const QString suffix = suffixOf(entry.virtualPath);
				if (!isImageSuffix(suffix) || (suffix == QStringLiteral("dds") && !allowDds)) {
					continue;
				}
				QString base = withoutSuffix(entry.virtualPath);
				if (ddsMirror) {
					base = base.mid(4); // strip leading "dds/"
				}
				if (detected == MaterialEngine::Doom3 && isDoom3CompanionImage(base)) {
					continue;
				}
				const QString key = materialLookupKey(base);
				if (seen.contains(key)) {
					continue;
				}
				seen.insert(key);
				library.implicitImages << entry.virtualPath;
			}
		}
		std::sort(library.implicitImages.begin(), library.implicitImages.end(), [](const QString& a, const QString& b) {
			return a.compare(b, Qt::CaseInsensitive) < 0;
		});
	}

	// 3. Classic textures.
	if (options.includeClassic) {
		if (wanted(MaterialEngine::Doom)
			&& std::any_of(entries.cbegin(), entries.cend(), [](const PackageEntry& entry) {
				   const QString name = packageVirtualPathFileName(entry.virtualPath).toUpper();
				   return entry.typeHint == QStringLiteral("wad-flat") || name == QStringLiteral("TEXTURE1") || name == QStringLiteral("PNAMES")
					   || entry.virtualPath.startsWith(QStringLiteral("flats/"), Qt::CaseInsensitive);
			   })) {
			const QString doomPhase = Text::tr("Reading Doom textures");
			if (!report(0, 1, doomPhase)) {
				return library;
			}
			PackageReadControl control;
			control.isCancelled = [&]() { return !report(0, 1, doomPhase); };
			auto catalog = std::make_shared<DoomMaterialCatalog>(readDoomMaterialCatalog(reader, control));
			library.warnings += catalog->warnings;
			const QVector<MaterialDefinition> doomDefinitions = doomMaterialDefinitions(*catalog, [&](int done, int total) {
				return done % 64 != 0 || report(done, total, doomPhase);
			});
			if (library.cancelled) {
				return library;
			}
			for (MaterialDefinition definition : doomDefinitions) {
				definition.sourcePath = definition.classic.definitionLump.isEmpty() ? definition.name : definition.classic.definitionLump;
				library.ownDefinitions.push_back(definition);
			}
			library.doomCatalog = catalog;
		}
		if (wanted(MaterialEngine::Quake)) {
			QStringList names;
			QVector<int> indexes;
			for (int index = 0; index < entries.size(); ++index) {
				const PackageEntry& entry = entries.at(index);
				if (entry.kind == PackageEntryKind::File && (entry.wadLumpType == 0x44 || entry.wadLumpType == 0x43)) {
					names << packageVirtualPathFileName(entry.virtualPath);
					indexes << index;
				}
			}
			for (int position = 0; position < indexes.size(); ++position) {
				if (position % 64 == 0 && !report(position, static_cast<int>(indexes.size()), Text::tr("Reading Quake textures"))) {
					return library;
				}
				const PackageEntry& entry = entries.at(indexes.at(position));
				QByteArray header;
				QString error;
				QSize size;
				if (reader.readEntryAt(indexes.at(position), &header, &error, 24) && header.size() >= 24) {
					size = QSize(static_cast<int>(qFromLittleEndian<quint32>(header.constData() + 16)),
						static_cast<int>(qFromLittleEndian<quint32>(header.constData() + 20)));
				}
				MaterialDefinition definition = quakeMaterialDefinition(names.at(position), names, size);
				definition.sourcePath = entry.virtualPath;
				definition.sourceLayer = entry.layerId.isEmpty() ? entry.sourceArchiveId : entry.layerId;
				library.ownDefinitions.push_back(definition);
			}
		}
		if (wanted(MaterialEngine::Quake2)) {
			QHash<QString, Quake2WalInfo> infos;
			QHash<QString, QString> paths;
			QStringList order;
			for (int index = 0; index < entries.size(); ++index) {
				const PackageEntry& entry = entries.at(index);
				if (entry.kind != PackageEntryKind::File || suffixOf(entry.virtualPath) != QStringLiteral("wal")) {
					continue;
				}
				QByteArray header;
				QString error;
				Quake2WalInfo info;
				if (!reader.readEntryAt(index, &header, &error, 100) || !readQuake2WalInfo(header, &info, &error)) {
					library.warnings << Text::tr("%1 is not a readable WAL: %2").arg(entry.virtualPath, error);
					continue;
				}
				QString name = withoutSuffix(entry.virtualPath);
				if (name.startsWith(QStringLiteral("textures/"), Qt::CaseInsensitive)) {
					name = name.mid(9);
				}
				infos.insert(materialLookupKey(name), info);
				paths.insert(materialLookupKey(name), entry.virtualPath);
				order << name;
			}
			// ericw-tools .wal_json sidecars override the WAL header.
			for (int index = 0; index < entries.size(); ++index) {
				const PackageEntry& entry = entries.at(index);
				if (entry.kind != PackageEntryKind::File || suffixOf(entry.virtualPath) != QStringLiteral("wal_json")) {
					continue;
				}
				QString name = withoutSuffix(entry.virtualPath);
				if (name.startsWith(QStringLiteral("textures/"), Qt::CaseInsensitive)) {
					name = name.mid(9);
				}
				QByteArray bytes;
				QString error;
				if (!reader.readEntryAt(index, &bytes, &error, 64 * 1024)) {
					continue;
				}
				const QString key = materialLookupKey(name);
				// A WAL whose header name is blank is still listed once.
				const bool listed = infos.contains(key);
				Quake2WalInfo info = infos.value(key);
				if (!listed) {
					info.name = name;
					order << name;
					paths.insert(key, entry.virtualPath);
				}
				if (parseQuake2WalInfoText(decodeText(bytes), &info, &error)) {
					infos.insert(key, info);
				} else {
					library.warnings << Text::tr("%1: %2").arg(entry.virtualPath, error);
				}
			}
			for (const QString& name : std::as_const(order)) {
				const Quake2WalInfo info = infos.value(materialLookupKey(name));
				MaterialDefinition definition = quake2MaterialDefinition(name, info, [&](const QString& next, Quake2WalInfo* out) {
					const auto found = infos.constFind(materialLookupKey(next));
					if (found == infos.constEnd()) {
						return false;
					}
					*out = *found;
					return true;
				});
				definition.sourcePath = paths.value(materialLookupKey(name));
				library.ownDefinitions.push_back(definition);
			}
		}
	}
	library.rebuildEntries();
	if (library.entries.size() > options.maximumEntries) {
		library.warnings << Text::tr("Only the first %1 materials are listed.").arg(options.maximumEntries);
		library.entries.resize(options.maximumEntries);
		library.rebuildIndex();
		library.complete = false;
	}
	report(1, 1, Text::tr("Materials ready"));
	return library;
}

StudioQueryProperties materialLibraryEntryQueryProperties(const MaterialLibraryEntry& entry, const MaterialDefinition& definition)
{
	StudioQueryProperties properties;
	const auto yesNo = [](bool value) { return value ? QStringLiteral("yes") : QStringLiteral("no"); };
	properties.insert(QStringLiteral("name"), entry.name);
	properties.insert(QStringLiteral("engine"), materialEngineId(entry.engine));
	properties.insert(QStringLiteral("kind"), entry.kind);
	properties.insert(QStringLiteral("source"), entry.sourcePath);
	properties.insert(QStringLiteral("stages"), QString::number(entry.stageCount));
	properties.insert(QStringLiteral("images"), QString::number(entry.images.size()));
	properties.insert(QStringLiteral("animated"), yesNo(entry.animated));
	properties.insert(QStringLiteral("sky"), yesNo(entry.sky));
	properties.insert(QStringLiteral("light"), yesNo(entry.light));
	properties.insert(QStringLiteral("fog"), yesNo(entry.fog));
	properties.insert(QStringLiteral("translucent"), yesNo(entry.translucent));
	properties.insert(QStringLiteral("rejected"), yesNo(entry.rejected));
	properties.insert(QStringLiteral("shadowed"), yesNo(entry.shadowed));
	properties.insert(QStringLiteral("base"), yesNo(entry.base));
	properties.insert(QStringLiteral("errors"), QString::number(entry.errors));
	properties.insert(QStringLiteral("warnings"), QString::number(entry.warnings));
	properties.insert(QStringLiteral("frames"), QString::number(definition.classic.frames.size()));
	if (!definition.sort.isEmpty()) {
		properties.insert(QStringLiteral("sort"), definition.sort);
	}
	properties.insert(QStringLiteral("cull"), materialCullId(definition.cull));
	for (const QString& parm : definition.surfaceParms) {
		properties.insert(parm, QStringLiteral("yes"));
		properties.insert(QStringLiteral("surfaceparm"), parm);
	}
	for (const QString& flag : definition.flags) {
		properties.insert(flag, QStringLiteral("yes"));
	}
	if (definition.engine == MaterialEngine::Quake2) {
		for (const QString& flag : quake2FlagIds(definition.classic.surfaceFlags, quake2SurfaceFlagDescriptors())) {
			properties.insert(flag, QStringLiteral("yes"));
		}
		properties.insert(QStringLiteral("value"), QString::number(definition.classic.surfaceValue));
	}
	// Each stage's blend pair (and its written form) and each image is a
	// value of its own, so `blend=gl_one gl_one` and `image=<path>` match one
	// of them exactly; `:` still finds a part of any.
	QStringList blends;
	for (const MaterialStage& stage : definition.stages) {
		blends << materialBlendFactorId(stage.blend.source) + QLatin1Char(' ') + materialBlendFactorId(stage.blend.destination);
		if (!stage.blend.written.isEmpty()) {
			blends << stage.blend.written;
		}
	}
	blends.removeDuplicates();
	for (const QString& blend : std::as_const(blends)) {
		properties.insert(QStringLiteral("blend"), blend);
	}
	for (const QString& image : entry.images) {
		properties.insert(QStringLiteral("image"), image);
	}
	return properties;
}

QJsonObject materialLibraryEntryJson(const MaterialLibraryEntry& entry)
{
	QJsonObject object;
	object.insert(QStringLiteral("name"), entry.name);
	object.insert(QStringLiteral("engine"), materialEngineId(entry.engine));
	object.insert(QStringLiteral("kind"), entry.kind);
	object.insert(QStringLiteral("source"), entry.sourcePath);
	if (entry.line > 0) {
		object.insert(QStringLiteral("line"), entry.line);
	}
	object.insert(QStringLiteral("stages"), entry.stageCount);
	object.insert(QStringLiteral("animated"), entry.animated);
	object.insert(QStringLiteral("sky"), entry.sky);
	object.insert(QStringLiteral("light"), entry.light);
	object.insert(QStringLiteral("fog"), entry.fog);
	object.insert(QStringLiteral("translucent"), entry.translucent);
	object.insert(QStringLiteral("rejected"), entry.rejected);
	object.insert(QStringLiteral("errors"), entry.errors);
	object.insert(QStringLiteral("warnings"), entry.warnings);
	if (entry.shadowed) {
		object.insert(QStringLiteral("shadowedBy"), entry.shadowedBy);
	}
	if (entry.base) {
		object.insert(QStringLiteral("base"), true);
	}
	QJsonArray images;
	for (const QString& image : entry.images) {
		images.append(image);
	}
	object.insert(QStringLiteral("images"), images);
	return object;
}

QJsonObject materialLibraryJson(const MaterialLibrary& library, bool includeEntries)
{
	QJsonObject object;
	object.insert(QStringLiteral("source"), library.sourcePath);
	object.insert(QStringLiteral("complete"), library.complete);
	object.insert(QStringLiteral("scripts"), library.scripts.size());
	if (std::any_of(library.scripts.cbegin(), library.scripts.cend(), [](const MaterialScript& script) { return script.engine == MaterialEngine::Quake3; })) {
		object.insert(QStringLiteral("dialect"), materialDialectId(library.dialect));
	}
	if (std::any_of(library.scripts.cbegin(), library.scripts.cend(), [](const MaterialScript& script) { return script.engine == MaterialEngine::Doom3; })) {
		object.insert(QStringLiteral("doom3Dialect"), materialDialectId(library.doom3Dialect));
	}
	if (!library.guides.isEmpty()) {
		object.insert(QStringLiteral("guides"), library.guides.all().size());
	}
	if (library.baseCount > 0) {
		object.insert(QStringLiteral("basePackages"), library.baseCount);
	}
	object.insert(QStringLiteral("materials"), library.entries.size());
	QJsonObject counts;
	for (MaterialEngine engine : library.engines()) {
		counts.insert(materialEngineId(engine), library.count(engine));
	}
	object.insert(QStringLiteral("engines"), counts);
	QJsonArray tables;
	for (const QString& name : library.tables.names()) {
		const MaterialTable* table = library.tables.find(name);
		QJsonObject item;
		item.insert(QStringLiteral("name"), name);
		item.insert(QStringLiteral("values"), table ? table->values.size() : 0);
		item.insert(QStringLiteral("generated"), table && table->generated);
		tables.append(item);
	}
	object.insert(QStringLiteral("tables"), tables);
	QJsonArray warnings;
	for (const QString& warning : library.warnings) {
		warnings.append(warning);
	}
	object.insert(QStringLiteral("warnings"), warnings);
	if (includeEntries) {
		QJsonArray entries;
		for (const MaterialLibraryEntry& entry : library.entries) {
			entries.append(materialLibraryEntryJson(entry));
		}
		object.insert(QStringLiteral("entries"), entries);
	}
	return object;
}

QStringList materialLibrarySummaryLines(const MaterialLibrary& library)
{
	QStringList lines;
	const int materialCount = static_cast<int>(library.entries.size());
	lines << Text::tr("%n material(s)", nullptr, materialCount);
	for (MaterialEngine engine : library.engines()) {
		lines << Text::tr("  %1 (%2): %3").arg(materialEngineDisplayName(engine), materialEngineGeneration(engine)).arg(library.count(engine));
	}
	const int scriptCount = static_cast<int>(library.scripts.size());
	if (scriptCount > 0) {
		lines << Text::tr("%n script(s)", nullptr, scriptCount);
		if (std::any_of(library.scripts.cbegin(), library.scripts.cend(), [](const MaterialScript& script) { return script.engine == MaterialEngine::Quake3; })) {
			lines << Text::tr("Shaders read as %1").arg(materialDialectDisplayName(library.dialect));
		}
		if (std::any_of(library.scripts.cbegin(), library.scripts.cend(), [](const MaterialScript& script) { return script.engine == MaterialEngine::Doom3; })) {
			lines << Text::tr("Materials read as %1").arg(materialDialectDisplayName(library.doom3Dialect));
		}
	}
	if (!library.guides.isEmpty()) {
		lines << Text::tr("%n guide template(s)", nullptr, static_cast<int>(library.guides.all().size()));
	}
	if (library.baseCount > 0) {
		lines << Text::tr("%n base package(s) beneath the package", nullptr, library.baseCount);
	}
	int errors = 0;
	int rejected = 0;
	int shadowed = 0;
	for (const MaterialLibraryEntry& entry : library.entries) {
		errors += entry.errors;
		rejected += entry.rejected ? 1 : 0;
		shadowed += entry.shadowed ? 1 : 0;
	}
	if (rejected > 0) {
		lines << Text::tr("%n material(s) the engine would drop", nullptr, rejected);
	}
	if (shadowed > 0) {
		lines << Text::tr("%n definition(s) shadowed by another of the same name", nullptr, shadowed);
	}
	if (errors > 0) {
		lines << Text::tr("%n error(s)", nullptr, errors);
	}
	lines += library.warnings;
	return lines;
}

} // namespace slopstudio
