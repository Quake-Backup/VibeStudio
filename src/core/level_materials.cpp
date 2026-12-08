#include "core/level_materials.h"
#include "core/doom_preview_materials.h"
#include "core/level_model_appearance.h"

#include "core/advanced_studio.h"
#include "core/idtech4_decls.h"
#include "core/level_idtech4.h"
#include "core/idtech_image.h"
#include "core/map_assets.h"
#include "core/material_lookup.h"
#include "core/material_script.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonArray>
#include <QMap>
#include <QPainter>
#include <QRegularExpression>

#include <algorithm>
#include <atomic>

namespace slopstudio
{
namespace
{
QString keyFor(QString path) { return path.trimmed().replace(QLatin1Char('\\'), QLatin1Char('/')).toCaseFolded(); }
QString unquote(QString value)
{
	value = value.trimmed();
	if (value.startsWith(QLatin1Char('"')) && value.endsWith(QLatin1Char('"'))) {
		value = value.mid(1, value.size() - 2);
	}
	return value;
}
QStringList imageCandidates(const QString &name)
{
	QStringList paths{name};
	QString base = name;
	const QString extension = QFileInfo(name).suffix().toLower();
	const QStringList extensions{QStringLiteral("tga"), QStringLiteral("jpg"), QStringLiteral("png"), QStringLiteral("jpeg"),
		QStringLiteral("dds")};
	if (extensions.contains(extension)) {
		base.chop(extension.size() + 1);
	} else if (!extension.isEmpty()) {
		return paths;
	}
	for (const QString &suffix : extensions) {
		const QString path = base + QLatin1Char('.') + suffix;
		if (!paths.contains(path)) {
			paths << path;
		}
	}
	return paths;
}

// Caps even palette lookups made by the shared decoder. Ambiguous names cannot
// silently choose a different image from dependency review. Reads are complete:
// a capped prefix must never masquerade as a valid image or shader script.
class BoundedReader final : public PackageArchiveReader
{
  public:
	BoundedReader(const PackageArchiveReader &source, const LevelPreviewAssetOptions &limits, LevelPreviewAssets *report,
				  std::function<bool()> tick)
		: m_source(source), m_limits(limits), m_report(report), m_tick(std::move(tick)), m_entries(source.entries())
	{
		for (qsizetype i = 0; i < m_entries.size(); ++i) {
			if (m_entries[i].kind == PackageEntryKind::File) {
				files[keyFor(m_entries[i].virtualPath)].push_back(i);
			}
		}
	}
	PackageArchiveFormat format() const override { return m_source.format(); }
	QString sourcePath() const override { return m_source.sourcePath(); }
	bool isOpen() const override { return m_source.isOpen(); }
	QVector<PackageEntry> entries() const override { return m_entries; }
	bool readEntryBytes(const QString &path, QByteArray *out, QString *error, qint64 maxBytes = -1) const override
	{
		const auto indexes = files.value(keyFor(path));
		if (indexes.size() != 1) {
			if (error) {
				*error = QCoreApplication::translate("SlopStudioLevelMaterials", "The asset is missing or its name is ambiguous.");
			}
			return false;
		}
		return readEntryAt(indexes.first(), out, error, maxBytes);
	}
	bool readEntryAt(qsizetype index, QByteArray *out, QString *error, qint64 maxBytes = -1) const override
	{
		if (out) {
			out->clear();
		}
		if (!out || index < 0 || index >= m_entries.size() || !m_tick()) {
			return false;
		}
		const auto &entry = m_entries[index];
		const qint64 remaining = std::max<qint64>(0, m_limits.totalReadByteLimit - m_report->readBytes);
		qint64 cap = std::min(std::max<qint64>(0, m_limits.entryByteLimit), remaining);
		if (maxBytes >= 0) {
			cap = std::min(cap, maxBytes);
		}
		if (!entry.readable || !isSafePackageVirtualPath(entry.virtualPath)) {
			if (error) {
				*error = QCoreApplication::translate("SlopStudioLevelMaterials", "The asset is unreadable or has an unsafe package path.");
			}
			return false;
		}
		if (entry.sizeBytes > static_cast<quint64>(cap)) {
			m_report->complete = false;
			if (error) {
				*error = QCoreApplication::translate("SlopStudioLevelMaterials", "The asset exceeds the preview read budget.");
			}
			return false;
		}
		m_report->readBytes += static_cast<qint64>(entry.sizeBytes);
		if (!m_source.readEntryAt(index, out, error, cap + 1) || out->size() != static_cast<qint64>(entry.sizeBytes) || !m_tick()) {
			out->clear();
			if (error && error->isEmpty()) {
				*error = QCoreApplication::translate("SlopStudioLevelMaterials",
													 "The asset changed, was cancelled, or could not be read completely.");
			}
			return false;
		}
		return true;
	}
	const PackageEntry &entry(qsizetype index) const { return m_entries[index]; }
	QMap<QString, QVector<qsizetype>> files;

  private:
	const PackageArchiveReader &m_source;
	const LevelPreviewAssetOptions &m_limits;
	LevelPreviewAssets *m_report;
	std::function<bool()> m_tick;
	QVector<PackageEntry> m_entries;
};
struct ShaderOwner {
	QString path;
	ShaderDefinition shader;
	// Declared in a base package beneath the package (layerId "base:<n>").
	bool base = false;
};
// The base game's declaration the game uses when its own scripts declare a
// name more than once: within one script the first, across scripts the last
// script (ioquake3 and the derivatives) or the first (Quake III 1.32).
// Owners are in script path order.
ShaderOwner gameShaderOwner(const QVector<ShaderOwner> &owners, MaterialDialect dialect)
{
	if (!materialDialectLastScriptWins(dialect)) {
		return owners.first();
	}
	const QString last = owners.last().path;
	for (const auto &owner : owners) {
		if (owner.path == last) {
			return owner;
		}
	}
	return owners.last();
}
struct Request {
	QString key, name, modelPath;
	QImage embedded;
	bool authored = false;
};
} // namespace

namespace
{
std::atomic<int> defaultDialect {static_cast<int>(MaterialDialect::Automatic)};
} // namespace

void setLevelPreviewDefaultDialect(MaterialDialect dialect)
{
	defaultDialect.store(static_cast<int>(dialect), std::memory_order_relaxed);
}

MaterialDialect levelPreviewDefaultDialect()
{
	return static_cast<MaterialDialect>(defaultDialect.load(std::memory_order_relaxed));
}

int LevelPreviewAssets::readyCount() const
{
	return static_cast<int>(std::count_if(materials.cbegin(), materials.cend(), [](const auto &m) { return m.ready(); }));
}
int LevelPreviewAssets::problemCount() const
{
	return unavailableModels + static_cast<int>(std::count_if(materials.cbegin(), materials.cend(), [](const auto &m) {
			   return !m.ready() && m.status != QStringLiteral("builtin");
		   }));
}

namespace
{
LevelPreviewAssets resolvePreviewAssets(const LevelMapDocument &document, const ModelMesh *authoredMesh, const PackageArchiveReader &archive,
									   const LevelPreviewAssetOptions &options, LevelPreviewAssetProgress progress)
{
	LevelPreviewAssets report;
	report.sourcePath = archive.sourcePath();
	if (!archive.isOpen()) {
		report.warnings << QCoreApplication::translate(
			"SlopStudioLevelMaterials",
			"No readable package snapshot is open. Open an asset folder or package, and resolve any staging conflicts.");
	}
	int completed = 0, total = 0;
	const auto tick = [&] {
		if (report.cancelled || (progress && !progress(completed, total))) {
			report.cancelled = true;
			report.complete = false;
			return false;
		}
		return true;
	};
	if (!tick()) {
		return report;
	}
	BoundedReader reader(archive, options, &report, tick);
	if (document.format == LevelMapFormat::DoomWad) {
		resolveDoomPreviewAssets(document, reader, options, &report, [&] {
			completed = int(report.materials.size()); total = report.requestedMaterials;
			return tick();
		});
		return report;
	}
	const bool quake3 = document.engineFamily.compare(QStringLiteral("idTech3"), Qt::CaseInsensitive) == 0;
	// idTech4 faces name Doom 3 materials (materials/*.mtr), and placed models
	// can be model decls (def/*.def) or their entityDef's model.
	const bool idTech4 = levelMapIsIdTech4(document);
	const auto declTick = [&] { return !tick(); };
	QMap<QString, Request> requests;
	for (const auto &use : levelMapTextureUsage(document)) {
		if (!isMapTexturePlaceholder(use.name, document.format)) {
			requests.insert(keyFor(use.name), {keyFor(use.name), use.name, {}, {}});
		}
	}
	if (authoredMesh) {
		for (qsizetype s = 0; s < authoredMesh->surfaces.size(); ++s) {
			if (!tick()) { return report; }
			const auto &surface = authoredMesh->surfaces[s];
			Request request;
			request.key = modelPreviewSurfaceMaterialKey(static_cast<int>(s));
			// Editable metadata aggregates other surfaces into mesh.skinPaths;
			// an unassigned surface must not inherit a neighbour's material.
			request.name = surface.skinPaths.value(0);
			request.authored = true;
			// Only package-relative provenance supplies relative image candidates.
			request.modelPath = isSafePackageVirtualPath(authoredMesh->sourcePath)
				? authoredMesh->sourcePath : QString();
			if (const auto *skin = modelEmbeddedSkinForSurface(*authoredMesh, static_cast<int>(s))) {
				request.embedded = skin->image;
			}
			requests.insert(request.key, std::move(request));
		}
	}
	QHash<QString, IdTechPaletteResolution> palettes;
	const auto paletteFor = [&](const QString &path, const QByteArray &bytes) {
		QString id = options.paletteId;
		if (id.isEmpty() || id == QStringLiteral("auto")) {
			id = path.endsWith(QStringLiteral(".mdl"), Qt::CaseInsensitive)
					 ? QStringLiteral("quake")
					 : defaultIdTechPaletteIdForImage(detectIdTechImageFormat(path, bytes), bytes.size());
		}
		if (!palettes.contains(id)) {
			palettes.insert(id, resolveIdTechPalette(reader, id));
		}
		return palettes.value(id);
	};
	// Placed models use the same read-only package snapshot, including generated
	// or replaced staging entries. Embedded skins stay attached to their surface.
	QMap<QString, LevelModelAppearance> modelPaths;
	QHash<QString, QStringList> modelSelectors;
	QHash<QString, QString> modelValues;
	IdTech4DeclIndex modelDecls;
	if (idTech4 && std::any_of(document.entities.cbegin(), document.entities.cend(), [&](const LevelMapEntity &entity) {
			return !levelModelAppearance(document, entity).cacheKey.isEmpty();
		})) {
		IdTech4DeclScanOptions declOptions;
		declOptions.folders = {QStringLiteral("def")};
		declOptions.maximumFiles = 2048;
		declOptions.maximumFileBytes = 4 * 1024 * 1024;
		declOptions.maximumTotalBytes = 32 * 1024 * 1024;
		declOptions.cancelled = declTick;
		modelDecls = scanIdTech4Decls(reader, declOptions);
		if (modelDecls.cancelled) {
			return report;
		}
		if (!modelDecls.complete) {
			report.complete = false;
			report.warnings << QCoreApplication::translate("SlopStudioLevelMaterials",
				"Some def/*.def files could not be read; models named by model decls or entityDefs may be missing.");
		}
	}
	for (const auto &entity : document.entities) {
		auto appearance = levelModelAppearance(document, entity, options.entityDefinitions.get());
		if (idTech4 && !appearance.cacheKey.isEmpty()) {
			// A model decl wins over a file of the same name; an entity without
			// a model key draws its entityDef's model; its own name is its
			// brushes, and particles are not meshes.
			const IdTech4ModelReference model = idTech4EntityModel(entity, &modelDecls);
			if (model.kind == IdTech4ModelKind::None || model.kind == IdTech4ModelKind::BrushModel || model.kind == IdTech4ModelKind::InlineModel
				|| model.kind == IdTech4ModelKind::Builtin || model.kind == IdTech4ModelKind::Particle || (model.fromClass && model.meshPath.isEmpty())) {
				continue;
			}
			appearance.modelPath = model.meshPath.isEmpty() ? model.value : model.meshPath;
			if (model.kind == IdTech4ModelKind::Unknown) {
				appearance.error = QCoreApplication::translate("SlopStudioLevelMaterials", "No model decl or model file is named %1.").arg(model.value);
			} else if (model.meshPath.isEmpty()) {
				appearance.error = QCoreApplication::translate("SlopStudioLevelMaterials", "The model decl %1 names no mesh.").arg(model.value);
			} else if (!idTech4ModelFileIsDecodable(model.meshPath)) {
				appearance.error = QCoreApplication::translate("SlopStudioLevelMaterials", "%1 is a model format the preview cannot read yet.").arg(model.meshPath);
			}
			modelValues.insert(appearance.cacheKey, model.value);
		}
		if (appearance.fromClassHint && (!archive.isOpen() || !reader.files.contains(keyFor(appearance.modelPath)))) {
			continue;
		}
		if (!appearance.modelPath.isEmpty() && !appearance.modelPath.startsWith(QLatin1Char('*'))) {
			const auto existing = modelPaths.constFind(appearance.cacheKey);
			if (existing == modelPaths.cend() || (existing->fromClassHint && !appearance.fromClassHint)) {
				modelPaths.insert(appearance.cacheKey, appearance);
			}
			modelSelectors[appearance.cacheKey] << QStringLiteral("entity:%1").arg(entity.id);
		}
	}
	// Resolve explicit `model` entities before optional class-hint models so
	// authored placements always win if modelLimit is reached.
	QStringList modelOrder;
	modelOrder.reserve(modelPaths.size());
	for (auto it = modelPaths.cbegin(); it != modelPaths.cend(); ++it) {
		if (!it.value().fromClassHint) {
			modelOrder << it.key();
		}
	}
	for (auto it = modelPaths.cbegin(); it != modelPaths.cend(); ++it) {
		if (it.value().fromClassHint) {
			modelOrder << it.key();
		}
	}
	report.requestedModels = static_cast<int>(modelOrder.size());
	total = report.requestedModels;
	int attemptedModels = 0;
	int modelVertices = 0, modelTriangles = 0;
	QString decodedPath, decodeError, modelHash;
	ModelMesh decoded;
	ModelWorkControl control; control.cancelled = [&] { return !tick(); };
	for (const QString &modelKey : std::as_const(modelOrder)) {
		if (!tick()) {
			return report;
		}
		++completed;
		const auto &appearance = modelPaths.constFind(modelKey).value();
		QString error = appearance.error;
		QJsonObject receipt{{QStringLiteral("key"), modelKey}, {QStringLiteral("modelPath"), appearance.modelPath},
			{QStringLiteral("frame"), appearance.frame}, {QStringLiteral("skin"), appearance.skin}, {QStringLiteral("skinPath"), appearance.skinPath}};
		if (modelValues.contains(modelKey)) {
			receipt.insert(QStringLiteral("model"), modelValues.value(modelKey));
		}
		if (++attemptedModels > std::max(0, options.modelLimit)) {
			if (appearance.fromClassHint) {
				--report.requestedModels;
				continue;
			}
			report.complete = false;
			error = QCoreApplication::translate("SlopStudioLevelMaterials", "Model preview count limit reached.");
		} else if (error.isEmpty()) {
			if (decodedPath != keyFor(appearance.modelPath)) {
				decodedPath = keyFor(appearance.modelPath); decoded = {}; decodeError.clear(); modelHash.clear();
				QByteArray bytes;
				if (reader.readEntryBytes(appearance.modelPath, &bytes, &decodeError, 4 * 1024 * 1024)) {
					const auto palette = paletteFor(appearance.modelPath, bytes);
					modelHash = QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
					decoded = decodeModelMesh(appearance.modelPath, bytes, &palette.palette, control);
					if (!decoded.embeddedSkins.isEmpty() && palette.palette.generated) {
						report.warnings << QCoreApplication::translate("SlopStudioLevelMaterials", "%1 uses a generated skin palette; supply the game's palette for accurate colours.").arg(appearance.modelPath);
					}
				}
			}
			auto prepared = prepareLevelModelAppearance(decoded, appearance, reader, control);
			receipt = prepared.receipt;
			if (modelValues.contains(modelKey)) {
				receipt.insert(QStringLiteral("model"), modelValues.value(modelKey));
			}
			receipt.insert(QStringLiteral("modelSha256"), modelHash);
			error = decodeError.isEmpty() ? prepared.error : decodeError;
			auto model = std::move(prepared.mesh);
			if (error.isEmpty() && prepared.succeeded() && model.triangleCount <= 150000 - modelTriangles && model.vertexCount <= 450000 - modelVertices) {
				modelVertices += model.vertexCount;
				modelTriangles += model.triangleCount;
				if (receipt.value(QStringLiteral("omittedSurfaces")).toInt() > 0) {
					report.warnings << QCoreApplication::translate("SlopStudioLevelMaterials", "%1: compiler skin omitted %2 surface(s).")
						.arg(appearance.modelPath).arg(receipt.value(QStringLiteral("omittedSurfaces")).toInt());
				}
				for (const auto &warning : model.warnings) {
					report.warnings << appearance.modelPath + QStringLiteral(": ") + warning;
				}
				for (auto &surface : model.surfaces) {
					if (surface.frames.size() > 1) {
						surface.frames = {surface.frames.first()};
					}
					Request request;
					request.key = levelModelSurfaceMaterialKey(modelKey, surface.index);
					request.name = surface.skinPaths.value(0, model.skinPaths.value(0));
					request.modelPath = appearance.modelPath;
					if (const auto *skin = modelEmbeddedSkinForSurface(model, surface.index)) {
						request.embedded = skin->image;
					}
					if (!request.name.isEmpty() || !request.embedded.isNull()) {
						requests.insert(request.key, request);
					}
				}
				if (model.frames.size() > 1) {
					model.frames = {model.frames.first()};
				}
				model.frameCount = 1;
				model.embeddedSkins.clear();
				receipt.insert(QStringLiteral("selectors"), QJsonArray::fromStringList(modelSelectors.value(modelKey)));
				report.modelAppearances.append(receipt);
				report.models.insert(modelKey, std::move(model));
				continue;
			}
			if (error.isEmpty()) { error = model.error.isEmpty() ? QCoreApplication::translate("SlopStudioLevelMaterials",
																		"Model geometry is unsupported or exceeds the preview limit.")
										  : model.error; }
		}
		if (appearance.fromClassHint) {
			--report.requestedModels;
			continue;
		}
		++report.unavailableModels;
		report.complete = false;
		receipt.insert(QStringLiteral("status"), QStringLiteral("unavailable")); receipt.insert(QStringLiteral("error"), error);
		receipt.insert(QStringLiteral("selectors"), QJsonArray::fromStringList(modelSelectors.value(modelKey)));
		report.modelAppearances.append(receipt);
		report.warnings << QCoreApplication::translate("SlopStudioLevelMaterials", "%1: %2").arg(appearance.modelPath, error);
	}
	QMap<QString, QVector<ShaderOwner>> shaders;
	QStringList scriptTexts;
	bool scriptsComplete = true;
	if (quake3 && !requests.isEmpty()) {
		int scriptCount = 0, shaderCount = 0;
		qint64 scriptBytes = 0;
		for (auto it = reader.files.cbegin(); it != reader.files.cend(); ++it) {
			if (!it.key().startsWith(QStringLiteral("scripts/")) || !it.key().endsWith(QStringLiteral(".shader"))) {
				continue;
			}
			if (!tick()) {
				return report;
			}
			const auto &entry = reader.entry(it.value().first());
			QByteArray bytes;
			QString error;
			if (++scriptCount > 2048 || entry.sizeBytes > 4 * 1024 * 1024 ||
				scriptBytes + static_cast<qint64>(entry.sizeBytes) > 16 * 1024 * 1024) {
				scriptsComplete = false;
				break;
			}
			scriptBytes += static_cast<qint64>(entry.sizeBytes);
			if (it.value().size() != 1 || !reader.readEntryAt(it.value().first(), &bytes, &error)) {
				scriptsComplete = false;
				continue;
			}
			scriptTexts << QString::fromUtf8(bytes);
			const auto script = parseShaderScriptText(scriptTexts.last(), entry.virtualPath);
			if (!script.issues.isEmpty()) {
				scriptsComplete = false;
			}
			for (const auto &shader : script.shaders) {
				if (++shaderCount > 65536) {
					scriptsComplete = false;
					break;
				}
				shaders[keyFor(shader.name)].push_back({entry.virtualPath, shader, entry.layerId.startsWith(QStringLiteral("base:"))});
			}
			if (shaderCount > 65536) {
				break;
			}
		}
	}
	// Doom 3 / idTech 4 material decls and Quake 4 / Wolfenstein 2009 guide
	// templates, in the decl manager's order: materials/*.mtr and guides/*.guide
	// sorted, a path the package holds hiding the base game's, and the first
	// decl of a name parsed winning.
	IdTech4DeclIndex materialDecls;
	if (idTech4 && !requests.isEmpty()) {
		IdTech4DeclScanOptions declOptions;
		declOptions.folders = {QStringLiteral("materials"), QStringLiteral("guides")};
		declOptions.maximumFiles = 2048;
		declOptions.maximumFileBytes = 4 * 1024 * 1024;
		declOptions.maximumTotalBytes = 32 * 1024 * 1024;
		declOptions.cancelled = declTick;
		materialDecls = scanIdTech4Decls(reader, declOptions);
		if (materialDecls.cancelled) {
			return report;
		}
		scriptsComplete = materialDecls.complete;
		for (const QString &warning : materialDecls.warnings.mid(0, 16)) {
			report.warnings << warning;
		}
	}
	if (!scriptsComplete) {
		report.complete = false;
		report.warnings << (idTech4
			? QCoreApplication::translate("SlopStudioLevelMaterials",
				  "Material decl files are unreadable, ambiguous or exceed the scan budget. "
				  "Material previews are withheld until material lookup is reliable.")
			: QCoreApplication::translate("SlopStudioLevelMaterials",
				  "Shader scripts are unreadable, ambiguous, malformed, or exceed the scan budget. "
				  "Material previews are withheld until shader lookup is reliable."));
	}
	// Each shader/material is read as the Materials page reads it, for one
	// game dialect across the package's scripts, so a face shows the same image.
	const MaterialDialect dialect = (options.materialDialect != MaterialDialect::Automatic
			&& materialDialectEngine(options.materialDialect) == MaterialEngine::Quake3)
		? options.materialDialect
		: (!scriptTexts.isEmpty() ? detectMaterialDialect(scriptTexts, MaterialEngine::Quake3) : MaterialDialect::Automatic);
	scriptTexts.clear();
	MaterialDialect idTech4Dialect = MaterialDialect::Automatic;
	if (idTech4) {
		if (options.materialDialect != MaterialDialect::Automatic
			&& materialDialectEngine(options.materialDialect) == MaterialEngine::Doom3) {
			idTech4Dialect = options.materialDialect;
		} else if (!materialDecls.files.isEmpty()) {
			QStringList declTexts;
			declTexts.reserve(materialDecls.files.size());
			for (const IdTech4DeclFile &file : materialDecls.files) {
				declTexts << file.text;
			}
			idTech4Dialect = detectMaterialDialect(declTexts, MaterialEngine::Doom3);
		}
	}
	report.requestedMaterials = static_cast<int>(requests.size());
	total = completed + report.requestedMaterials;
	QHash<QString, LevelPreviewMaterial> decodedImages;
	for (const Request &request : std::as_const(requests)) {
		if (!tick()) {
			return report;
		}
		++completed;
		if (report.materials.size() >= std::max(0, options.materialLimit)) {
			report.complete = false;
			report.warnings << QCoreApplication::translate("SlopStudioLevelMaterials",
														   "Material preview count limit reached; remaining materials use flat shading.");
			break;
		}
		LevelPreviewMaterial material;
		material.key = request.key;
		material.name = request.name;
		material.status = QStringLiteral("missing");
		// The shader's own warnings, kept apart from the image's: a decoded
		// image is shared by every material that shows it.
		QStringList shaderWarnings;
		const auto resolve = [&] {
			if (!request.embedded.isNull()) {
				material.image = request.embedded;
				material.sourceSize = material.image.size();
				material.status = QStringLiteral("embedded");
				return;
			}
			if (request.authored && request.name.isEmpty()) {
				material.note = QCoreApplication::translate("SlopStudioModelDocument", "No material is assigned to this surface.");
				return;
			}
			const bool modelMaterial = request.authored || !request.modelPath.isEmpty();
			const bool md2OrMd3Model = (authoredMesh && (authoredMesh->format == ModelMeshFormat::Quake2Md2 || authoredMesh->format == ModelMeshFormat::Quake3Md3))
				|| request.modelPath.endsWith(QStringLiteral(".md2"), Qt::CaseInsensitive)
				|| request.modelPath.endsWith(QStringLiteral(".md3"), Qt::CaseInsensitive);
			QString effectiveName = request.name;
			if (md2OrMd3Model) {
				effectiveName.replace(QLatin1Char('\\'), QLatin1Char('/'));
				while (effectiveName.startsWith(QLatin1Char('/'))) {
					effectiveName.remove(0, 1);
				}
			}
			if (!isSafePackageVirtualPath(effectiveName)) {
				material.status = QStringLiteral("unreadable");
				return;
			}
			if (!scriptsComplete) {
				material.status = QStringLiteral("unreadable");
				material.note = report.warnings.last();
				return;
			}
			QStringList candidates = !modelMaterial
									 ? mapTextureCandidatePaths(effectiveName, document.format, document.engineFamily)
									 : imageCandidates(effectiveName);
			if (idTech4 && modelMaterial) {
				candidates = idTech4ImageCandidates(effectiveName);
			}
			if (md2OrMd3Model) {
				candidates = modelSkinCandidatePaths(effectiveName);
			}
			if (!request.modelPath.isEmpty() && !effectiveName.contains(QLatin1Char('/'))) {
				const auto relative = candidates;
				for (const auto &path : relative) {
					candidates << packageVirtualPathParent(request.modelPath) + QLatin1Char('/') + path;
				}
			}
			const QStringList names = !modelMaterial
										  ? mapTextureMaterialCandidates(effectiveName, document.format, document.engineFamily)
										  : QStringList{effectiveName};
			// A Doom 3 decl gives the image the editor shows for it:
			// qer_editorimage, else the diffuse map, else the first stage image
			// (core/material_lookup.h). A name no decl defines is the image of
			// its own name.
			for (const auto &name : idTech4 ? names : QStringList{}) {
				const IdTech4Decl *decl = materialDecls.find(QStringLiteral("material"), name);
				if (!decl) {
					continue;
				}
				const IdTech4DeclFile *file = materialDecls.fileOf(*decl);
				material.shaderPath = file ? file->path : QString();
				bool parsed = false;
				const MaterialDefinition definition = idTech4MaterialDefinition(materialDecls, *decl, &parsed, idTech4Dialect);
				const QString imageName = parsed ? materialDeclaredDisplayImage(definition) : QString();
				if (!definition.engineRejection.isEmpty()) {
					shaderWarnings << QCoreApplication::translate("SlopStudioLevelMaterials",
						"The game marks this material as defaulted and draws its default image instead: %1").arg(definition.engineRejection);
				}
				material.note = parsed && definition.isAnimated()
					? QCoreApplication::translate("SlopStudioLevelMaterials",
						  "Still image of an animated material; View > Camera Display > Animate Materials in Camera plays it in the camera.")
					: QCoreApplication::translate("SlopStudioLevelMaterials",
						  "Editor image only; lighting, bump and specular maps, blending and animation are not simulated.");
				if (imageName.isEmpty() || imageName.startsWith(QLatin1Char('_')) || imageName.startsWith(QLatin1Char('$'))) {
					// No image of its own, or an image the engine makes.
					material.status = isEngineHandledMapTexture(request.name, document.format, document.engineFamily) || !imageName.isEmpty()
						? QStringLiteral("builtin") : QStringLiteral("unsupported");
					return;
				}
				material.status = definition.editorImage.isEmpty() ? QStringLiteral("stage-image") : QStringLiteral("editor-image");
				candidates = idTech4ImageCandidates(imageName);
				break;
			}
			for (const auto &name : idTech4 ? QStringList{} : names) {
				auto owners = shaders.value(keyFor(name));
				if (owners.isEmpty()) {
					continue;
				}
				// The package's own declarations hide the base game's, as a mod
				// replaces a game shader by declaring it again; two in the
				// package stay ambiguous, as dependency review reports them.
				// The game's own scripts are taken as the game takes them.
				if (std::any_of(owners.cbegin(), owners.cend(), [](const ShaderOwner &owner) { return !owner.base; })) {
					owners.erase(std::remove_if(owners.begin(), owners.end(), [](const ShaderOwner &owner) { return owner.base; }), owners.end());
				} else if (owners.size() > 1) {
					owners = {gameShaderOwner(owners, dialect)};
				}
				if (owners.size() != 1) {
					material.status = QStringLiteral("ambiguous");
					material.note = QCoreApplication::translate("SlopStudioLevelMaterials", "Multiple declarations use this shader name.");
					return;
				}
				material.shaderPath = owners.first().path;
				QString imageName;
				const auto &shader = owners.first().shader;
				// The Materials page's reading of this declaration chooses the
				// image (core/material_lookup.h); the catalogue's own reading
				// covers a declaration that parser cannot take.
				const MaterialScript parsed = parseMaterialScript(shader.rawText, MaterialEngine::Quake3, owners.first().path, dialect);
				const MaterialDefinition *definition = parsed.find(shader.name);
				bool animated = false;
				if (definition) {
					imageName = materialDeclaredDisplayImage(*definition);
					if (!imageName.isEmpty()) {
						material.status = definition->editorImage.isEmpty() ? QStringLiteral("stage-image") : QStringLiteral("editor-image");
					}
					animated = definition->isAnimated();
					if (!definition->engineRejection.isEmpty()) {
						shaderWarnings << QCoreApplication::translate("SlopStudioLevelMaterials",
							"The game rejects this shader and draws its default image instead: %1").arg(definition->engineRejection);
					}
				}
				if (!definition) {
					for (const auto &directive : shader.directives) {
						static const QRegularExpression editorImage(QStringLiteral("^qer_editorimage\\s+(.+)$"),
																	QRegularExpression::CaseInsensitiveOption);
						const auto match = editorImage.match(directive);
						if (match.hasMatch()) {
							imageName = unquote(match.captured(1));
							material.status = QStringLiteral("editor-image");
							break;
						}
					}
				}
				if (imageName.isEmpty() && !definition) {
					for (const auto &stage : shader.stages) {
						for (const auto &path : stage.textureReferences) {
							if (!path.startsWith(QLatin1Char('$'))) {
								imageName = path;
								break;
							}
						}
						if (!imageName.isEmpty()) {
							material.status = QStringLiteral("stage-image");
							break;
						}
					}
				}
				material.note = animated
					? QCoreApplication::translate("SlopStudioLevelMaterials",
						  "Still image of an animated shader; View > Camera Display > Animate Materials in Camera plays it in the camera.")
					: QCoreApplication::translate("SlopStudioLevelMaterials",
						  "Static shader image only; lighting, blending, animation, deformation and "
						  "texture-coordinate effects are not simulated.");
				if (imageName.isEmpty()) {
					material.status = QStringLiteral("unsupported");
					return;
				}
				candidates = imageCandidates(imageName);
				break;
			}
			for (const auto &candidate : candidates) {
				const auto indexes = reader.files.value(keyFor(candidate));
				if (indexes.isEmpty()) {
					continue;
				}
				if (indexes.size() != 1) {
					material.status = QStringLiteral("ambiguous");
					return;
				}
				const auto &entry = reader.entry(indexes.first());
				material.imagePath = entry.virtualPath;
				material.sourceLayer = entry.layerId.isEmpty() ? entry.sourceArchiveId : entry.layerId;
				if (decodedImages.contains(keyFor(candidate))) {
					const auto cached = decodedImages.value(keyFor(candidate));
					material.image = cached.image;
					material.sourceSize = cached.sourceSize;
					material.warnings = cached.warnings;
					if (material.status == QStringLiteral("missing")) {
						material.status = QStringLiteral("image");
					}
					return;
				}
				QByteArray bytes;
				QString error;
				if (!reader.readEntryAt(indexes.first(), &bytes, &error)) {
					material.status = QStringLiteral("unreadable");
					material.note = error;
					return;
				}
				// Qt formats need a header check before allocating a decoded image.
				QBuffer buffer(&bytes);
				buffer.open(QIODevice::ReadOnly);
				QImageReader probe(&buffer);
				if (probe.canRead() &&
					(!probe.size().isValid() || static_cast<qint64>(probe.size().width()) * probe.size().height() > 4096 * 4096)) {
					material.status = QStringLiteral("budget");
					report.complete = false;
					material.note =
						QCoreApplication::translate("SlopStudioLevelMaterials", "Image exceeds the 16-megapixel preview decode limit.");
					return;
				}
				const auto palette = paletteFor(entry.virtualPath, bytes);
				const auto decoded = decodeIdTechImage(entry.virtualPath, bytes, palette.palette);
				if (!decoded.decoded || decoded.image.isNull()) {
					material.status = QStringLiteral("unsupported");
					material.note = decoded.error;
					return;
				}
				material.image = decoded.image;
				material.sourceSize = decoded.image.size();
				material.warnings = decoded.warnings;
				if (decoded.paletted && palette.palette.generated) {
					material.warnings << QCoreApplication::translate(
						"SlopStudioLevelMaterials", "A generated palette is used; supply the game's palette for accurate colours.");
				}
				if (material.status == QStringLiteral("missing")) {
					material.status = QStringLiteral("image");
				}
				return;
			}
			material.status =
				isEngineHandledMapTexture(request.name, document.format, document.engineFamily) && material.shaderPath.isEmpty()
					? QStringLiteral("builtin")
					: QStringLiteral("missing");
		};
		resolve();
		if (material.ready()) {
			const int dimension = std::clamp(options.previewDimension, 1, 2048);
			if (material.image.width() > dimension || material.image.height() > dimension) {
				material.image = material.image.scaled(dimension, dimension, Qt::KeepAspectRatio, Qt::SmoothTransformation);
			}
			material.image = material.image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
			const bool cached = !material.imagePath.isEmpty() && decodedImages.contains(keyFor(material.imagePath));
			if (!cached && material.image.sizeInBytes() > std::max<qint64>(0, options.imageByteLimit - report.imageBytes)) {
				material.image = {};
				material.status = QStringLiteral("budget");
				report.complete = false;
				material.note = QCoreApplication::translate("SlopStudioLevelMaterials", "Material image memory budget reached.");
			} else if (!cached) {
				report.imageBytes += material.image.sizeInBytes();
				if (!material.imagePath.isEmpty()) {
					decodedImages.insert(keyFor(material.imagePath), material);
				}
			}
		}
		material.warnings = shaderWarnings + material.warnings;
		report.materials.push_back(std::move(material));
	}
	tick();
	return report;
}
} // namespace

LevelPreviewAssets resolveLevelPreviewAssets(const LevelMapDocument &document, const PackageArchiveReader &archive,
	const LevelPreviewAssetOptions &options, LevelPreviewAssetProgress progress)
{
	return resolvePreviewAssets(document, nullptr, archive, options, std::move(progress));
}

QString modelPreviewSurfaceMaterialKey(int surface) { return QStringLiteral("authored-surface:%1").arg(surface); }

LevelPreviewAssets resolveModelPreviewAssets(const ModelMesh &mesh, const PackageArchiveReader &archive,
	const LevelPreviewAssetOptions &options, LevelPreviewAssetProgress progress)
{
	LevelMapDocument context;
	const bool quake2 = mesh.format == ModelMeshFormat::Quake2Md2 || mesh.sourcePath.endsWith(QStringLiteral(".md2"), Qt::CaseInsensitive);
	const bool quake1 = mesh.format == ModelMeshFormat::QuakeMdl || mesh.sourcePath.endsWith(QStringLiteral(".mdl"), Qt::CaseInsensitive);
	// An MD5 mesh's shaders are Doom 3 materials.
	const bool doom3 = mesh.format == ModelMeshFormat::Md5Mesh || mesh.sourcePath.endsWith(QStringLiteral(".md5mesh"), Qt::CaseInsensitive);
	context.format = quake1 || quake2 ? LevelMapFormat::QuakeMap : LevelMapFormat::Quake3Map;
	context.engineFamily = quake1 ? QStringLiteral("idTech1") : quake2 ? QStringLiteral("idTech2") : doom3 ? QString::fromLatin1(kLevelMapIdTech4Family) : QStringLiteral("idTech3");
	return resolvePreviewAssets(context, &mesh, archive, options, std::move(progress));
}

QHash<QString, QSize> levelPreviewTextureSizes(const LevelPreviewAssets &assets)
{
	QHash<QString, QSize> sizes;
	for (const auto &material : assets.materials) {
		if (material.ready()) {
			sizes.insert(material.key, material.sourceSize);
		}
	}
	return sizes;
}
namespace
{
QImage makeEntityBoxTexture(const QColor &color)
{
	constexpr int kSize = 32;
	QImage image(kSize, kSize, QImage::Format_ARGB32_Premultiplied);
	image.fill(color);
	QPainter painter(&image);
	const QColor border(std::max(10, color.red() / 3), std::max(10, color.green() / 3), std::max(10, color.blue() / 3));
	painter.setPen(QPen(border, 2));
	painter.setBrush(Qt::NoBrush);
	painter.drawRect(1, 1, kSize - 2, kSize - 2);
	const QColor highlight = color.lighter(132);
	painter.setPen(QPen(highlight, 1));
	painter.drawRect(2, 2, kSize - 5, kSize - 5);
	return image;
}
} // namespace

QHash<int, QImage> levelPreviewSurfaceImages(const ModelMesh &mesh, const LevelPreviewAssets &assets)
{
	QHash<QString, QImage> byName;
	for (const auto &material : assets.materials) {
		if (material.ready()) {
			byName.insert(material.key, material.image);
		}
	}
	QHash<QRgb, QImage> entityBoxTextures;
	QHash<int, QImage> images;
	for (const auto &surface : mesh.surfaces) {
		const auto found = byName.constFind(keyFor(surface.name));
		if (found != byName.cend()) {
			images.insert(surface.index, *found);
			continue;
		}
		QColor boxColor;
		if (levelEntityBoxColorFromSurfaceName(surface.name, &boxColor)) {
			auto cached = entityBoxTextures.constFind(boxColor.rgba());
			if (cached == entityBoxTextures.cend()) {
				cached = entityBoxTextures.insert(boxColor.rgba(), makeEntityBoxTexture(boxColor));
			}
			images.insert(surface.index, *cached);
		}
	}
	return images;
}
QJsonObject levelPreviewAssetsJson(const LevelPreviewAssets &assets)
{
	QJsonArray materials;
	for (const auto &material : assets.materials) {
		QJsonArray inputs;
		for (const auto& input : material.inputs) {
			inputs.append(QJsonObject {{QStringLiteral("entryIndex"), qint64(input.entryIndex)}, {QStringLiteral("sourceOrdinal"), input.sourceOrdinal},
				{QStringLiteral("path"), input.path}, {QStringLiteral("namespace"), input.namespaceId}, {QStringLiteral("layer"), input.layer},
				{QStringLiteral("role"), input.role}, {QStringLiteral("bytes"), qint64(input.sizeBytes)}});
		}
		materials.append(QJsonObject{{QStringLiteral("key"), material.key},
									 {QStringLiteral("name"), material.name},
									 {QStringLiteral("status"), material.status},
									 {QStringLiteral("imagePath"), material.imagePath},
									 {QStringLiteral("shaderPath"), material.shaderPath},
									 {QStringLiteral("sourceLayer"), material.sourceLayer},
									 {QStringLiteral("width"), material.sourceSize.width()},
									 {QStringLiteral("height"), material.sourceSize.height()},
									 {QStringLiteral("previewWidth"), material.image.width()},
									 {QStringLiteral("previewHeight"), material.image.height()},
									 {QStringLiteral("note"), material.note},
									 {QStringLiteral("warnings"), QJsonArray::fromStringList(material.warnings)}, {QStringLiteral("inputs"), inputs}});
	}
	return {{QStringLiteral("sourcePath"), assets.sourcePath},
			{QStringLiteral("complete"), assets.complete},
			{QStringLiteral("cancelled"), assets.cancelled},
			{QStringLiteral("requestedMaterials"), assets.requestedMaterials},
			{QStringLiteral("readyMaterials"), assets.readyCount()},
			{QStringLiteral("problems"), assets.problemCount()},
			{QStringLiteral("requestedModels"), assets.requestedModels},
			{QStringLiteral("readyModels"), static_cast<int>(assets.models.size())},
			{QStringLiteral("modelAppearances"), assets.modelAppearances},
			{QStringLiteral("readBytes"), assets.readBytes},
			{QStringLiteral("imageBytes"), assets.imageBytes},
			{QStringLiteral("materials"), materials},
			{QStringLiteral("warnings"), QJsonArray::fromStringList(assets.warnings)}};
}
QString levelPreviewAssetsText(const LevelPreviewAssets &assets)
{
	QStringList lines{QCoreApplication::translate("SlopStudioLevelMaterials", "Materials: %1/%2 ready; models: %3/%4 ready.")
						  .arg(assets.readyCount())
						  .arg(assets.requestedMaterials)
						  .arg(assets.models.size())
						  .arg(assets.requestedModels)};
	for (const auto &material : assets.materials) {
		lines << QStringLiteral("%1 — %2%3")
					 .arg(material.name, material.status,
						  material.imagePath.isEmpty() ? QString()
													   : QStringLiteral(" [%1] %2 × %3")
															 .arg(material.imagePath)
															 .arg(material.sourceSize.width())
															 .arg(material.sourceSize.height()));
		if (!material.note.isEmpty()) {
			lines << material.note;
		}
		lines += material.warnings;
		for (const auto& input : material.inputs) {
			lines << QCoreApplication::translate("SlopStudioLevelMaterials", "  %1: %2 · namespace %3 · directory occurrence %4")
				.arg(input.role, input.path, input.namespaceId).arg(input.sourceOrdinal);
		}
	}
	for (const auto& value : assets.modelAppearances) {
		const auto appearance = value.toObject();
		const auto skin = appearance.value(QStringLiteral("skin")).toString();
		lines << QCoreApplication::translate("SlopStudioLevelMaterials", "Model %1 · frame %2 · skin %3 · %4")
			.arg(appearance.value(QStringLiteral("modelPath")).toString()).arg(appearance.value(QStringLiteral("frame")).toInt())
			.arg(skin.isEmpty() ? QCoreApplication::translate("SlopStudioLevelMaterials", "Default") : skin, appearance.value(QStringLiteral("status")).toString());
		for (const auto& selector : appearance.value(QStringLiteral("selectors")).toArray()) { lines << QStringLiteral("  ") + selector.toString(); }
		for (const auto& item : appearance.value(QStringLiteral("inputs")).toArray()) {
			const auto input = item.toObject();
			lines << QStringLiteral("  %1: %2 [%3] SHA-256 %4").arg(input.value(QStringLiteral("role")).toString(),
				input.value(QStringLiteral("path")).toString(), input.value(QStringLiteral("layer")).toString(), input.value(QStringLiteral("sha256")).toString());
		}
		for (const auto& item : appearance.value(QStringLiteral("surfaces")).toArray()) {
			const auto surface = item.toObject();
			lines << QStringLiteral("  %1: %2 → %3").arg(surface.value(QStringLiteral("name")).toString(), surface.value(QStringLiteral("sourceMaterial")).toString(),
				surface.value(QStringLiteral("retained")).toBool() ? surface.value(QStringLiteral("material")).toString() : QCoreApplication::translate("SlopStudioLevelMaterials", "omitted by compiler skin"));
		}
		if (!appearance.value(QStringLiteral("error")).toString().isEmpty()) { lines << appearance.value(QStringLiteral("error")).toString(); }
	}
	lines += assets.warnings;
	return lines.join(QLatin1Char('\n'));
}
} // namespace slopstudio
