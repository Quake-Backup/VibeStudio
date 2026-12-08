#include "core/idtech4_decls.h"
#include "core/idtech4_decl.h"

#include "core/material_lookup.h"
#include "core/material_script.h"
#include "core/model_doom3_entity_import.h"
#include "core/model_md5.h"
#include "core/package_archive.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QMap>
#include <QSet>

#include <algorithm>
#include <optional>

namespace slopstudio {

namespace {

struct Text {
	Q_DECLARE_TR_FUNCTIONS(SlopStudioIdTech4Decls)
};

// The decl types the engine and the game register (DeclManager.cpp
// RegisterDeclType, Game_local.cpp), lower case, and the canonical spelling
// a parser expects in front of a decl that leaves its type unsaid.
const QHash<QString, QString>& declTypeSpellings()
{
	static const QHash<QString, QString> types {
		{QStringLiteral("table"), QStringLiteral("table")},
		{QStringLiteral("material"), QStringLiteral("material")},
		{QStringLiteral("skin"), QStringLiteral("skin")},
		{QStringLiteral("sound"), QStringLiteral("sound")},
		{QStringLiteral("entitydef"), QStringLiteral("entityDef")},
		{QStringLiteral("mapdef"), QStringLiteral("mapDef")},
		{QStringLiteral("fx"), QStringLiteral("fx")},
		{QStringLiteral("particle"), QStringLiteral("particle")},
		{QStringLiteral("articulatedfigure"), QStringLiteral("articulatedFigure")},
		{QStringLiteral("pda"), QStringLiteral("pda")},
		{QStringLiteral("email"), QStringLiteral("email")},
		{QStringLiteral("video"), QStringLiteral("video")},
		{QStringLiteral("audio"), QStringLiteral("audio")},
		{QStringLiteral("model"), QStringLiteral("model")},
		{QStringLiteral("export"), QStringLiteral("export")},
		{QStringLiteral("template"), QStringLiteral("template")},
	};
	return types;
}

// Decl tokens come from the shared idLexer reading (core/idtech4_decl.h);
// this cursor walks them the way the index reads a file.
struct Token {
	QString text;
	qsizetype start = 0;
	qsizetype end = 0;
	int line = 0;
	bool quoted = false;
	[[nodiscard]] bool isOpen() const { return !quoted && text == QLatin1String("{"); }
	[[nodiscard]] bool isClose() const { return !quoted && text == QLatin1String("}"); }
};

class Scanner {
public:
	explicit Scanner(const QString& text)
		: m_tokens(tokenizeIdTech4Decls(text).tokens), m_textSize(text.size())
	{
	}

	std::optional<Token> next()
	{
		if (m_index >= m_tokens.size()) {
			m_position = m_textSize;
			return std::nullopt;
		}
		const IdTech4DeclToken& token = m_tokens.at(m_index++);
		m_position = token.end;
		return Token {token.text, token.offset, token.end, token.line, token.quoted};
	}

	// Past the section whose opening brace was just read; false when the file
	// ends first.
	bool skipSection()
	{
		int depth = 1;
		while (depth > 0) {
			const std::optional<Token> token = next();
			if (!token) {
				return false;
			}
			depth += token->isOpen() ? 1 : token->isClose() ? -1 : 0;
		}
		return true;
	}

	[[nodiscard]] qsizetype position() const { return m_position; }

private:
	QVector<IdTech4DeclToken> m_tokens;
	qsizetype m_index = 0;
	qsizetype m_textSize = 0;
	qsizetype m_position = 0;
};


QString winnerKey(const QString& type, const QString& key)
{
	return type + QLatin1Char('|') + key;
}

QString suffixOf(const QString& path)
{
	const qsizetype slash = path.lastIndexOf(QLatin1Char('/'));
	const qsizetype dot = path.lastIndexOf(QLatin1Char('.'));
	return dot > slash && dot >= 0 ? path.mid(dot + 1).toLower() : QString();
}

QString withoutSuffix(const QString& path)
{
	const qsizetype slash = path.lastIndexOf(QLatin1Char('/'));
	const qsizetype dot = path.lastIndexOf(QLatin1Char('.'));
	return dot > slash && dot >= 0 ? path.left(dot) : path;
}

QString cleanPath(QString path)
{
	path = path.trimmed();
	path.replace(QLatin1Char('\\'), QLatin1Char('/'));
	return path;
}

QString propertyValue(const LevelMapEntity& entity, const QString& key, bool* present = nullptr)
{
	for (const LevelMapProperty& property : entity.properties) {
		if (property.key.compare(key, Qt::CaseInsensitive) == 0) {
			if (present) {
				*present = true;
			}
			return property.value;
		}
	}
	if (present) {
		*present = false;
	}
	return {};
}

// The body tokens of a decl, between its outer braces.
QVector<Token> bodyTokens(const QString& text)
{
	QVector<Token> tokens;
	Scanner scanner(text);
	bool inside = false;
	int depth = 0;
	while (const std::optional<Token> token = scanner.next()) {
		if (!inside) {
			if (token->isOpen()) {
				inside = true;
				depth = 1;
			}
			continue;
		}
		if (token->isOpen()) {
			++depth;
		} else if (token->isClose() && --depth == 0) {
			break;
		}
		tokens.push_back(*token);
	}
	return tokens;
}

} // namespace

QString idTech4CanonicalDeclName(const QString& name)
{
	QString key = name.trimmed().toLower();
	key.replace(QLatin1Char('\\'), QLatin1Char('/'));
	const qsizetype dot = key.lastIndexOf(QLatin1Char('.'));
	if (dot >= 0) {
		key.truncate(dot);
	}
	return key;
}

QVector<IdTech4DeclFolder> idTech4DeclFolders()
{
	return {
		{QStringLiteral("materials"), QStringLiteral(".mtr"), QStringLiteral("material")},
		{QStringLiteral("guides"), QStringLiteral(".guide"), QStringLiteral("guide")},
		{QStringLiteral("skins"), QStringLiteral(".skin"), QStringLiteral("skin")},
		{QStringLiteral("sound"), QStringLiteral(".sndshd"), QStringLiteral("sound")},
		{QStringLiteral("def"), QStringLiteral(".def"), QStringLiteral("entitydef")},
		{QStringLiteral("fx"), QStringLiteral(".fx"), QStringLiteral("fx")},
		{QStringLiteral("effects"), QStringLiteral(".fx"), QStringLiteral("effect")},
		{QStringLiteral("particles"), QStringLiteral(".prt"), QStringLiteral("particle")},
		{QStringLiteral("af"), QStringLiteral(".af"), QStringLiteral("articulatedfigure")},
		{QStringLiteral("newpdas"), QStringLiteral(".pda"), QStringLiteral("pda")},
	};
}

const IdTech4Decl* IdTech4DeclIndex::find(const QString& type, const QString& name) const
{
	const auto found = m_winners.constFind(winnerKey(type.toLower(), idTech4CanonicalDeclName(name)));
	return found == m_winners.cend() ? nullptr : &decls.at(found.value());
}

const IdTech4DeclFile* IdTech4DeclIndex::fileOf(const IdTech4Decl& decl) const
{
	return decl.file >= 0 && decl.file < files.size() ? &files.at(decl.file) : nullptr;
}

QString IdTech4DeclIndex::text(const IdTech4Decl& decl) const
{
	const IdTech4DeclFile* file = fileOf(decl);
	if (!file) {
		return {};
	}
	const QString body = file->text.mid(decl.start, decl.end - decl.start);
	if (decl.typed || decl.type == QLatin1String("material")) {
		return body;
	}
	return declTypeSpellings().value(decl.type, decl.type) + QLatin1Char(' ') + body;
}

QVector<const IdTech4Decl*> IdTech4DeclIndex::winners(const QString& type) const
{
	QVector<const IdTech4Decl*> found;
	const QString wanted = type.toLower();
	for (const IdTech4Decl& decl : decls) {
		if (!decl.shadowed && decl.type == wanted) {
			found.push_back(&decl);
		}
	}
	std::sort(found.begin(), found.end(), [](const IdTech4Decl* left, const IdTech4Decl* right) { return left->key < right->key; });
	return found;
}

void IdTech4DeclIndex::addFile(IdTech4DeclFile file, const QString& defaultType)
{
	const int fileIndex = static_cast<int>(files.size());
	files.push_back(std::move(file));
	const IdTech4DeclFile& stored = files.last();
	const QString& text = stored.text;
	Scanner scanner(text);
	const auto warn = [&](int line, const QString& message) {
		if (warnings.size() < 256) {
			warnings << QStringLiteral("%1:%2: %3").arg(stored.path).arg(line).arg(message);
		}
	};
	const auto record = [&](IdTech4Decl decl) {
		decl.file = fileIndex;
		decl.key = idTech4CanonicalDeclName(decl.name);
		const QString key = winnerKey(decl.type, decl.key);
		// The first decl of a type and name parsed wins (LoadAndParse keeps
		// the earlier one and warns).
		decl.shadowed = m_winners.contains(key);
		if (!decl.shadowed) {
			m_winners.insert(key, static_cast<int>(decls.size()));
		}
		decls.push_back(std::move(decl));
	};
	// Quake 4 / Wolfenstein 2009 `guides/*.guide` files hold guide templates
	// (`guide name( params ) { ... }`), not material decls.
	if (defaultType == QLatin1String("guide")) {
		const MaterialScript parsed = parseMaterialScript(text, MaterialEngine::Doom3, stored.path, MaterialDialect::Quake4);
		guides.addAll(parsed.guides);
		for (const MaterialGuideTemplate& tpl : parsed.guides) {
			IdTech4Decl decl;
			decl.type = QStringLiteral("guide");
			decl.name = tpl.name;
			decl.start = tpl.span.start;
			decl.end = tpl.span.end;
			decl.line = tpl.span.line;
			decl.typed = true;
			record(decl);
		}
		return;
	}
	while (std::optional<Token> token = scanner.next()) {
		if (token->isOpen()) {
			warn(token->line, Text::tr("A brace appears where a decl name was expected."));
			scanner.skipSection();
			continue;
		}
		if (token->isClose()) {
			warn(token->line, Text::tr("An unmatched closing brace is skipped."));
			continue;
		}
		const qsizetype declStart = token->start;
		QString type = token->quoted ? QString() : token->text.toLower();
		bool typed = declTypeSpellings().contains(type);
		// Quake 4 / Wolfenstein 2009 guide instances name a material from a template:
		// `guide name template( arguments )`, without braces. Inline guide templates
		// (`guide name( params ) { ... }`) also occur in some .mtr files.
		if (type == QLatin1String("guide")) {
			const std::optional<Token> name = scanner.next();
			if (!name || name->isOpen() || name->isClose()) {
				break;
			}
			qsizetype end = name->end;
			bool inlineTemplate = false;
			while (std::optional<Token> part = scanner.next()) {
				end = part->end;
				if (part->isOpen()) {
					inlineTemplate = true;
					scanner.skipSection();
					end = scanner.position();
					break;
				}
				if (part->isClose()) {
					break;
				}
				if (part->text.contains(QLatin1Char(')'))) {
					break;
				}
			}
			IdTech4Decl decl;
			decl.type = inlineTemplate ? QStringLiteral("guide") : QStringLiteral("material");
			decl.name = name->text;
			decl.start = declStart;
			decl.end = end;
			decl.line = name->line;
			decl.typed = true;
			record(decl);
			if (inlineTemplate) {
				const MaterialScript parsed = parseMaterialScript(this->text(decls.last()), MaterialEngine::Doom3, stored.path, MaterialDialect::Quake4);
				guides.addAll(parsed.guides);
			}
			continue;
		}
		std::optional<Token> name = token;
		if (typed) {
			name = scanner.next();
			if (!name) {
				warn(token->line, Text::tr("A decl type without a definition ends the file."));
				break;
			}
			if (name->isOpen()) {
				warn(name->line, Text::tr("A decl has a type but no name."));
				scanner.skipSection();
				continue;
			}
		} else {
			type = defaultType;
			if (type.isEmpty()) {
				warn(token->line, Text::tr("A decl without a type is skipped."));
				continue;
			}
		}
		const std::optional<Token> open = scanner.next();
		if (!open) {
			warn(name->line, Text::tr("The decl %1 has no body.").arg(name->text));
			break;
		}
		if (!open->isOpen()) {
			// LoadAndParse skips a decl whose name is not followed by a brace.
			warn(name->line, Text::tr("The decl %1 is skipped: its name is not followed by a brace.").arg(name->text));
			continue;
		}
		const bool closed = scanner.skipSection();
		if (!closed) {
			warn(name->line, Text::tr("The decl %1 has no closing brace.").arg(name->text));
		}
		if (type == QLatin1String("export")) {
			continue;
		}
		IdTech4Decl decl;
		decl.type = type;
		decl.name = name->text;
		decl.start = typed ? declStart : name->start;
		decl.end = scanner.position();
		decl.line = name->line;
		decl.typed = typed;
		record(decl);
		if (type == QLatin1String("template")) {
			const MaterialScript parsed = parseMaterialScript(this->text(decls.last()), MaterialEngine::Doom3, stored.path, MaterialDialect::QuakeWars);
			guides.addAll(parsed.guides);
		}
		if (!closed) {
			break;
		}
	}
}

IdTech4DeclIndex scanIdTech4Decls(const PackageArchiveReader& reader, const IdTech4DeclScanOptions& options)
{
	IdTech4DeclIndex index;
	if (!reader.isOpen()) {
		return index;
	}
	const QVector<PackageEntry> entries = reader.entries();
	int filesRead = 0;
	for (const IdTech4DeclFolder& folder : idTech4DeclFolders()) {
		if (!options.folders.isEmpty() && !options.folders.contains(folder.folder, Qt::CaseInsensitive)) {
			continue;
		}
		// ListFiles: the folder's own files, not its subfolders', each path
		// once, sorted without regard to case.
		QMap<QString, QVector<qsizetype>> paths;
		const QString prefix = folder.folder + QLatin1Char('/');
		for (qsizetype at = 0; at < entries.size(); ++at) {
			const PackageEntry& entry = entries.at(at);
			if (entry.kind != PackageEntryKind::File) {
				continue;
			}
			const QString path = cleanPath(entry.virtualPath);
			if (!path.startsWith(prefix, Qt::CaseInsensitive) || !path.endsWith(folder.extension, Qt::CaseInsensitive)
				|| path.indexOf(QLatin1Char('/'), prefix.size()) >= 0) {
				continue;
			}
			paths[path.toLower()].push_back(at);
		}
		for (auto it = paths.cbegin(); it != paths.cend(); ++it) {
			if (options.cancelled && options.cancelled()) {
				index.cancelled = true;
				index.complete = false;
				return index;
			}
			const qsizetype at = it.value().last();
			const PackageEntry& entry = entries.at(at);
			if (it.value().size() > 1) {
				index.complete = false;
				index.warnings << Text::tr("%1 is in the package more than once; the last copy is read.").arg(entry.virtualPath);
			}
			if (++filesRead > options.maximumFiles) {
				index.complete = false;
				index.warnings << Text::tr("Only the first %1 decl files are read.").arg(options.maximumFiles);
				return index;
			}
			if (entry.sizeBytes > static_cast<quint64>(std::max<qint64>(0, options.maximumFileBytes))
				|| static_cast<qint64>(entry.sizeBytes) > options.maximumTotalBytes - index.readBytes) {
				index.complete = false;
				index.warnings << Text::tr("%1 is skipped: it is larger than the decl read budget.").arg(entry.virtualPath);
				continue;
			}
			QByteArray bytes;
			QString error;
			if (!entry.readable || !reader.readEntryAt(at, &bytes, &error, options.maximumFileBytes)) {
				index.complete = false;
				index.warnings << Text::tr("%1 could not be read: %2").arg(entry.virtualPath, error.isEmpty() ? Text::tr("unreadable entry") : error);
				continue;
			}
			index.readBytes += bytes.size();
			IdTech4DeclFile file;
			file.path = entry.virtualPath;
			file.layer = entry.layerId.isEmpty() ? entry.sourceArchiveId : entry.layerId;
			file.base = entry.layerId.startsWith(QLatin1String("base:"));
			// Decl files are ASCII; Latin-1 keeps byte offsets and never fails.
			file.text = QString::fromLatin1(bytes);
			index.addFile(std::move(file), folder.defaultType);
		}
	}
	return index;
}

MaterialDefinition idTech4MaterialDefinition(const IdTech4DeclIndex& index, const IdTech4Decl& decl, bool* ok, MaterialDialect dialect)
{
	const IdTech4DeclFile* file = index.fileOf(decl);
	const MaterialScript script = parseMaterialScript(index.text(decl), MaterialEngine::Doom3, file ? file->path : QString(), dialect);
	if (ok) {
		*ok = !script.materials.isEmpty();
	}
	MaterialDefinition definition = script.materials.isEmpty() ? MaterialDefinition() : script.materials.first();
	if (!script.materials.isEmpty() && !index.guides.isEmpty()) {
		expandMaterialGuide(&definition, index.guides, dialect);
	}
	if (file) {
		definition.sourcePath = file->path;
		definition.sourceLayer = file->layer;
	}
	return definition;
}

QStringList idTech4MaterialStageImages(const MaterialDefinition& definition)
{
	QStringList images;
	QSet<QString> seen;
	const auto add = [&](const QString& path) {
		const QString trimmed = cleanPath(path);
		if (trimmed.isEmpty() || trimmed.startsWith(QLatin1Char('_')) || trimmed.startsWith(QLatin1Char('$')) || trimmed == QLatin1String("-")) {
			return;
		}
		const QString key = trimmed.toCaseFolded();
		if (!seen.contains(key)) {
			seen.insert(key);
			images << trimmed;
		}
	};
	const auto addProgram = [&](int program) {
		if (program < 0 || program >= definition.imagePrograms.size()) {
			return;
		}
		for (const QString& leaf : materialImageProgramImages(definition.imagePrograms, program)) {
			add(leaf);
		}
	};
	for (const MaterialStage& stage : definition.stages) {
		if (stage.imageKind == MaterialImageKind::File) {
			add(stage.imagePath);
		}
		for (const QString& frame : stage.animationFrames) {
			add(frame);
		}
		addProgram(stage.imageProgram);
		for (int program : stage.fragmentMaps) {
			addProgram(program);
		}
	}
	return images;
}

QStringList idTech4ImageCandidates(const QString& image)
{
	const QString name = cleanPath(image);
	QStringList paths {name};
	const QString suffix = suffixOf(name);
	static const QStringList extensions {QStringLiteral("tga"), QStringLiteral("jpg"), QStringLiteral("png"), QStringLiteral("jpeg"),
		QStringLiteral("dds")};
	QString stem = name;
	if (extensions.contains(suffix)) {
		stem = withoutSuffix(name);
	} else if (!suffix.isEmpty()) {
		return paths;
	}
	for (const QString& extension : extensions) {
		const QString path = stem + QLatin1Char('.') + extension;
		if (!paths.contains(path, Qt::CaseInsensitive)) {
			paths << path;
		}
	}
	// idTech 4 precompressed DDS mirror (`dds/<stem>.dds`).
	if (!stem.startsWith(QLatin1String("dds/"), Qt::CaseInsensitive)) {
		const QString ddsMirror = QStringLiteral("dds/") + stem + QStringLiteral(".dds");
		if (!paths.contains(ddsMirror, Qt::CaseInsensitive)) {
			paths << ddsMirror;
		}
	}
	return paths;
}

bool isIdTech4CompanionImage(const QString& pathWithoutExtension)
{
	static const QStringList suffixes {QStringLiteral("_local"), QStringLiteral("_h"), QStringLiteral("_s"), QStringLiteral("_d"), QStringLiteral("_bmp"),
		QStringLiteral("_norm"), QStringLiteral("_spec"), QStringLiteral("_add"), QStringLiteral("_glow"), QStringLiteral("_fx")};
	const QString lower = pathWithoutExtension.toLower();
	return std::any_of(suffixes.cbegin(), suffixes.cend(), [&lower](const QString& suffix) { return lower.endsWith(suffix); });
}

QString idTech4EngineHandledMaterialReason(const QString& name)
{
	const QString lower = cleanPath(name).toLower();
	if (lower.isEmpty()) {
		return {};
	}
	if (lower.startsWith(QLatin1String("textures/common/"))) {
		return QStringLiteral("idtech4-common-family");
	}
	if (lower.startsWith(QLatin1String("textures/editor/"))) {
		return QStringLiteral("idtech4-editor-family");
	}
	if (lower.startsWith(QLatin1Char('_'))) {
		return QStringLiteral("idtech4-builtin");
	}
	return {};
}

QVector<IdTech4PackageMaterial> idTech4PackageMaterials(const PackageArchiveReader& reader, const IdTech4DeclScanOptions& options, bool* complete)
{
	IdTech4DeclScanOptions materialsOnly = options;
	materialsOnly.folders = {QStringLiteral("materials"), QStringLiteral("guides")};
	const IdTech4DeclIndex index = scanIdTech4Decls(reader, materialsOnly);
	if (complete) {
		*complete = index.complete;
	}
	QHash<QString, QString> images;
	QHash<QString, bool> imageBase;
	QVector<const PackageEntry*> textureImages;
	const QVector<PackageEntry> entries = reader.entries();
	static const QStringList imageSuffixes {QStringLiteral("tga"), QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("png"),
		QStringLiteral("pcx"), QStringLiteral("bmp"), QStringLiteral("dds")};
	for (const PackageEntry& entry : entries) {
		if (entry.kind != PackageEntryKind::File) {
			continue;
		}
		const QString path = cleanPath(entry.virtualPath);
		if (!imageSuffixes.contains(suffixOf(path))) {
			continue;
		}
		images.insert(path.toLower(), entry.virtualPath);
		imageBase.insert(path.toLower(), entry.layerId.startsWith(QLatin1String("base:")));
		if (path.startsWith(QLatin1String("textures/"), Qt::CaseInsensitive)
			|| path.startsWith(QLatin1String("dds/textures/"), Qt::CaseInsensitive)) {
			textureImages.push_back(&entry);
		}
	}
	const auto existing = [&](const QString& image) {
		for (const QString& candidate : idTech4ImageCandidates(image)) {
			const auto found = images.constFind(candidate.toLower());
			if (found != images.cend()) {
				return found.value();
			}
		}
		return QString();
	};
	QVector<IdTech4PackageMaterial> materials;
	QSet<QString> declared;
	for (const IdTech4Decl* decl : index.winners(QStringLiteral("material"))) {
		declared.insert(decl->key);
		if (!decl->key.startsWith(QLatin1String("textures/"))) {
			continue;
		}
		IdTech4PackageMaterial material;
		material.name = decl->name;
		material.declared = true;
		const IdTech4DeclFile* file = index.fileOf(*decl);
		material.base = file && file->base;
		// The editor image most decls name, without parsing the decl; the
		// parsed material's display image otherwise.
		QString image;
		const QString text = index.text(*decl);
		Scanner scanner(text);
		while (std::optional<Token> token = scanner.next()) {
			if (!token->quoted && token->text.compare(QLatin1String("qer_editorimage"), Qt::CaseInsensitive) == 0) {
				if (const std::optional<Token> value = scanner.next(); value && !value->isOpen() && !value->isClose()) {
					image = value->text;
				}
				break;
			}
		}
		if (image.isEmpty()) {
			image = materialDeclaredDisplayImage(idTech4MaterialDefinition(index, *decl));
		}
		material.image = existing(image.isEmpty() ? decl->name : image);
		materials.push_back(material);
	}
	QSet<QString> implicit;
	for (const PackageEntry* entry : std::as_const(textureImages)) {
		QString stem = withoutSuffix(cleanPath(entry->virtualPath));
		if (stem.startsWith(QLatin1String("dds/"), Qt::CaseInsensitive)) {
			stem = stem.mid(4);
		}
		const QString key = idTech4CanonicalDeclName(stem);
		if (declared.contains(key) || implicit.contains(key) || isIdTech4CompanionImage(stem)) {
			continue;
		}
		implicit.insert(key);
		IdTech4PackageMaterial material;
		material.name = stem;
		material.image = entry->virtualPath;
		material.base = entry->layerId.startsWith(QLatin1String("base:"));
		materials.push_back(material);
	}
	std::sort(materials.begin(), materials.end(), [](const IdTech4PackageMaterial& left, const IdTech4PackageMaterial& right) {
		return left.name.compare(right.name, Qt::CaseInsensitive) < 0;
	});
	return materials;
}

bool idTech4ModelValueIsFile(const QString& value)
{
	// RenderModelManager GetModel: the static, MD5 and MD3 loaders by suffix.
	static const QStringList suffixes {QStringLiteral("lwo"), QStringLiteral("ase"), QStringLiteral("ma"), QStringLiteral("flt"),
		QStringLiteral("md5mesh"), QStringLiteral("md3")};
	return suffixes.contains(suffixOf(cleanPath(value)));
}

bool idTech4ModelFileIsDecodable(const QString& path)
{
	static const QStringList suffixes {QStringLiteral("lwo"), QStringLiteral("ase"), QStringLiteral("md5mesh"), QStringLiteral("md3")};
	return suffixes.contains(suffixOf(cleanPath(path)));
}

namespace {

IdTech4ModelReference classifyModelValue(const QString& raw, const QString& entityName)
{
	IdTech4ModelReference reference;
	const QString value = cleanPath(raw);
	reference.value = value;
	if (value.isEmpty()) {
		return reference;
	}
	if (value.startsWith(QLatin1Char('*'))) {
		reference.kind = IdTech4ModelKind::InlineModel;
	} else if (!entityName.trimmed().isEmpty() && value.compare(entityName.trimmed(), Qt::CaseInsensitive) == 0) {
		// dmap names an entity's brush model after the entity.
		reference.kind = IdTech4ModelKind::BrushModel;
	} else if (value.startsWith(QLatin1Char('_'))) {
		reference.kind = IdTech4ModelKind::Builtin;
	} else if (suffixOf(value) == QLatin1String("prt")) {
		reference.kind = IdTech4ModelKind::Particle;
	} else if (idTech4ModelValueIsFile(value)) {
		reference.kind = IdTech4ModelKind::File;
		reference.meshPath = value;
	} else {
		reference.kind = IdTech4ModelKind::Decl;
		reference.declName = value;
	}
	return reference;
}

} // namespace

IdTech4ModelReference idTech4EntityModelValue(const LevelMapEntity& entity)
{
	IdTech4ModelReference reference = classifyModelValue(propertyValue(entity, QStringLiteral("model")), propertyValue(entity, QStringLiteral("name")));
	reference.className = entity.className;
	return reference;
}

IdTech4ModelReference idTech4EntityModel(const LevelMapEntity& entity, const IdTech4DeclIndex* decls)
{
	IdTech4ModelReference reference = idTech4EntityModelValue(entity);
	if (!decls) {
		return reference;
	}
	if (reference.kind == IdTech4ModelKind::None) {
		const QString classModel = idTech4EntityDefValue(*decls, entity.className, QStringLiteral("model"));
		if (classModel.trimmed().isEmpty()) {
			return reference;
		}
		reference = classifyModelValue(classModel, QString());
		reference.fromClass = true;
		reference.className = entity.className;
	}
	if (reference.kind != IdTech4ModelKind::File && reference.kind != IdTech4ModelKind::Decl) {
		return reference;
	}
	// ParseSpawnArgsToRenderEntity looks for a model decl before a file.
	if (decls->find(QStringLiteral("model"), reference.value)) {
		reference.kind = IdTech4ModelKind::Decl;
		reference.declName = reference.value;
		reference.meshPath = idTech4ModelDeclMesh(*decls, reference.value, &reference.skin);
	} else if (reference.kind == IdTech4ModelKind::Decl) {
		reference.kind = IdTech4ModelKind::Unknown;
	}
	return reference;
}

QString idTech4ModelDeclMesh(const IdTech4DeclIndex& decls, const QString& name, QString* skin, QStringList* anims)
{
	QString mesh;
	QString foundSkin;
	QStringList animations;
	QSet<QString> visited;
	QString current = name;
	// The inherit chain, child first: a key the child sets wins.
	for (int depth = 0; depth < 32 && !current.trimmed().isEmpty(); ++depth) {
		const QString key = idTech4CanonicalDeclName(current);
		if (visited.contains(key)) {
			break;
		}
		visited.insert(key);
		const IdTech4Decl* decl = decls.find(QStringLiteral("model"), current);
		if (!decl) {
			break;
		}
		const QVector<Doom3ModelDecl> parsed = parseDoom3ModelDecls(decls.text(*decl));
		if (parsed.isEmpty()) {
			break;
		}
		const Doom3ModelDecl& model = parsed.first();
		if (mesh.isEmpty()) {
			mesh = model.meshPath;
		}
		if (foundSkin.isEmpty()) {
			foundSkin = model.skin;
		}
		for (const auto& anim : model.anims) {
			if (!animations.contains(anim.second, Qt::CaseInsensitive)) {
				animations << anim.second;
			}
		}
		current = model.inherit;
	}
	if (skin) {
		*skin = foundSkin;
	}
	if (anims) {
		*anims = animations;
	}
	return cleanPath(mesh);
}

QString idTech4EntityDefValue(const IdTech4DeclIndex& decls, const QString& className, const QString& key)
{
	QSet<QString> visited;
	QString current = className;
	for (int depth = 0; depth < 32 && !current.trimmed().isEmpty(); ++depth) {
		const QString canonical = idTech4CanonicalDeclName(current);
		if (visited.contains(canonical)) {
			break;
		}
		visited.insert(canonical);
		const IdTech4Decl* decl = decls.find(QStringLiteral("entitydef"), current);
		if (!decl) {
			break;
		}
		const QVector<ModelDoom3EntityDef> parsed = parseModelDoom3EntityDefs(decls.text(*decl), decls.fileOf(*decl) ? decls.fileOf(*decl)->path : QString());
		if (parsed.isEmpty()) {
			break;
		}
		QString inherit;
		bool found = false;
		QString value;
		for (const auto& pair : parsed.first().keys) {
			// idDict::Set keeps the last value of a repeated key.
			if (pair.first.compare(key, Qt::CaseInsensitive) == 0) {
				found = true;
				value = pair.second;
			}
			if (pair.first.compare(QLatin1String("inherit"), Qt::CaseInsensitive) == 0) {
				inherit = pair.second;
			}
		}
		// A key the child has, even empty, hides the parent's (SetDefaults).
		if (found) {
			return value;
		}
		current = inherit;
	}
	return {};
}

QVector<QPair<QString, QString>> idTech4SkinMappings(const IdTech4DeclIndex& decls, const QString& skin)
{
	QVector<QPair<QString, QString>> mappings;
	const IdTech4Decl* decl = decls.find(QStringLiteral("skin"), skin);
	if (!decl) {
		return mappings;
	}
	// idDeclSkin::Parse: pairs of words; `model <name>` associates a model.
	const QVector<Token> tokens = bodyTokens(decls.text(*decl));
	for (qsizetype index = 0; index + 1 < tokens.size(); index += 2) {
		if (tokens.at(index).text.compare(QLatin1String("model"), Qt::CaseInsensitive) == 0) {
			continue;
		}
		mappings.push_back({tokens.at(index).text, tokens.at(index + 1).text});
	}
	return mappings;
}

QStringList idTech4SoundShaderFiles(const IdTech4DeclIndex& decls, const QString& shader)
{
	QStringList files;
	const IdTech4Decl* decl = decls.find(QStringLiteral("sound"), shader);
	if (!decl) {
		return files;
	}
	for (const Token& token : bodyTokens(decls.text(*decl))) {
		const QString suffix = suffixOf(token.text);
		if ((suffix == QLatin1String("wav") || suffix == QLatin1String("ogg")) && !files.contains(cleanPath(token.text), Qt::CaseInsensitive)) {
			files << cleanPath(token.text);
		}
	}
	return files;
}

} // namespace slopstudio
