// idTech4 assets in the Levels editor: Doom 3 material decls on faces, the
// texture browser's material names, placed models (files, model decls,
// entityDef models, brush models) and their orientation, the idTech4 view
// filters and the dependency review's idTech4 keys. Every fixture is
// synthetic and written here: a base game folder beneath a mod folder, and
// the mod again as a .pk4.

#include "core/idtech4_decls.h"
#include "core/level_dependencies.h"
#include "core/level_idtech4.h"
#include "core/level_map.h"
#include "core/level_materials.h"
#include "core/level_model_appearance.h"
#include "core/level_model_instance.h"
#include "core/level_model_placement.h"
#include "core/level_smart_tags.h"
#include "core/level_view_filters.h"
#include "core/map_assets.h"
#include "core/map_preview_mesh.h"
#include "core/material_library.h"
#include "core/model_design.h"
#include "core/model_md5.h"
#include "core/model_mesh.h"
#include "core/package_archive.h"
#include "core/package_staging.h"
#include "core/studio_semantics.h"
#include "tests/level_material_test_helpers.h"

#include <QCoreApplication>
#include <QDir>
#include <QSet>
#include <QTemporaryDir>

#include <cmath>
#include <iostream>
#include <memory>

using namespace slopstudio;

namespace {

int failures = 0;

bool expect(bool value, const char* message, const QString& detail = {})
{
	if (!value) {
		++failures;
		std::cerr << "FAIL: " << message;
		if (!detail.isEmpty()) {
			std::cerr << ": " << detail.toUtf8().constData();
		}
		std::cerr << '\n';
	}
	return value;
}

bool put(const QString& root, const QString& path, const QByteArray& bytes)
{
	return tests::putMaterialFile(QDir(root).filePath(path), bytes);
}

// A brushDef3 box from (x0 y0 z0) to (x1 y1 z1), one material on each face
// (+Z, -Z, +X, -X, +Y, -Y), or the first for every face.
QByteArray box(double x0, double y0, double z0, double x1, double y1, double z1, const QStringList& materials)
{
	const QString planes[6] {QStringLiteral("0 0 1 %1").arg(-z1), QStringLiteral("0 0 -1 %1").arg(z0), QStringLiteral("1 0 0 %1").arg(-x1),
		QStringLiteral("-1 0 0 %1").arg(x0), QStringLiteral("0 1 0 %1").arg(-y1), QStringLiteral("0 -1 0 %1").arg(y0)};
	QString text = QStringLiteral("{\n brushDef3\n {\n");
	for (int face = 0; face < 6; ++face) {
		text += QStringLiteral("  ( %1 ) ( ( 0.03125 0 0 ) ( 0 0.03125 0 ) ) \"%2\" 0 0 0\n").arg(planes[face], materials.value(face, materials.first()));
	}
	text += QStringLiteral(" }\n}\n");
	return text.toLatin1();
}

QByteArray entity(const QList<QPair<QByteArray, QByteArray>>& keys, const QByteArray& brushes = {})
{
	QByteArray text = "{\n";
	for (const auto& key : keys) {
		text += "\"" + key.first + "\" \"" + key.second + "\"\n";
	}
	return text + brushes + "}\n";
}

QByteArray fixtureMap()
{
	QByteArray world;
	int x = 0;
	const auto next = [&](const QStringList& materials) {
		world += box(x, 0, 0, x + 64, 64, 64, materials);
		x += 128;
	};
	next({QStringLiteral("textures/test/wall")});
	next({QStringLiteral("textures/editor/visportal"), QStringLiteral("textures/common/nodraw")});
	next({QStringLiteral("textures/editor/aassolid")});
	next({QStringLiteral("textures/editor/aasobstacle")});
	next({QStringLiteral("textures/common/player_clip")});
	next({QStringLiteral("textures/common/monster_clip")});
	next({QStringLiteral("textures/common/moveable_clip")});
	next({QStringLiteral("textures/common/shadow")});
	next({QStringLiteral("textures/common/trigmulti")});
	next({QStringLiteral("textures/mod/portal")});
	next({QStringLiteral("textures/mod/shadowcast")});
	next({QStringLiteral("textures/test/implicit")});
	next({QStringLiteral("textures/test/shadowed")});
	next({QStringLiteral("textures/common/nodraw")});
	next({QStringLiteral("textures/mod/water")});
	QByteArray map = "Version 2\n";
	map += entity({{"classname", "worldspawn"}}, world);
	map += entity({{"classname", "func_static"}, {"name", "func_static_1"}, {"model", "func_static_1"}}, box(0, 256, 0, 64, 320, 64, {QStringLiteral("textures/test/stagewall")}));
	map += entity({{"classname", "func_static"}, {"name", "crate_1"}, {"model", "models/test/crate.md5mesh"}, {"origin", "128 512 0"},
		{"rotation", "0 1 0 -1 0 0 0 0 1"}});
	map += entity({{"classname", "func_static"}, {"name", "crate_2"}, {"model", "test_crate_decl"}, {"origin", "256 512 0"}});
	map += entity({{"classname", "item_test"}, {"name", "item_1"}, {"origin", "384 512 0"}});
	map += entity({{"classname", "monster_test"}, {"name", "monster_1"}, {"origin", "512 512 0"}});
	map += entity({{"classname", "trigger_multiple"}, {"name", "trigger_1"}}, box(0, 640, 0, 64, 704, 64, {QStringLiteral("textures/common/trigmulti")}));
	map += entity({{"classname", "light"}, {"name", "light_1"}, {"origin", "0 0 128"}, {"texture", "lights/test_light"}});
	map += entity({{"classname", "speaker"}, {"name", "speaker_1"}, {"origin", "64 0 128"}, {"s_shader", "test_sound"}});
	map += entity({{"classname", "func_static"}, {"name", "gui_1"}, {"origin", "640 512 0"}, {"model", "models/test/crate.md5mesh"}, {"gui", "guis/test.gui"},
		{"skin", "test_skin"}, {"snd_open", "missing_sound"}, {"def_debris", "func_test_def"}});
	map += entity({{"classname", "func_emitter"}, {"name", "emitter_1"}, {"origin", "768 512 0"}, {"model", "smoke.prt"}});
	return map;
}

QByteArray md5Mesh(QString* error)
{
	// A one-part design through the MD3 writer, then the MD5 writer, so the
	// mesh is the studio's own output.
	ModelDesign design;
	ModelDesignPart part;
	part.material = QStringLiteral("textures/test/wall");
	part.size = {32, 32, 48};
	design.parts = {part};
	const QByteArray md3 = exportModelDesign(design, QStringLiteral("md3"), error);
	const ModelMesh mesh = decodeModelMesh(QStringLiteral("models/test/crate.md3"), md3);
	return exportModelMd5Mesh(mesh, {}, error);
}

bool writeFixture(const QString& base, const QString& mod, QString* error)
{
	bool ok = true;
	// The base game.
	ok &= put(base, QStringLiteral("materials/base.mtr"),
		"// Synthetic decls written by the test.\n"
		"textures/test/wall\n{\n\tqer_editorimage textures/test/wall_ed\n\tdiffusemap textures/test/wall_d\n\tbumpmap textures/test/wall_local\n}\n"
		"textures/test/stagewall\n{\n\tdiffusemap textures/test/stage_d\n}\n"
		"/* the mod's a_mod.mtr sorts first and wins */\n"
		"textures/test/shadowed\n{\n\tqer_editorimage textures/test/base_choice\n\tdiffusemap textures/test/base_choice\n}\n"
		"textures/editor/visportal\n{\n\tqer_editorimage textures/editor/visportal\n\tareaportal\n\tnoshadows\n}\n"
		"textures/common/nodraw\n{\n\tqer_editorimage textures/common/nodraw\n\tnonsolid\n\tnoshadows\n}\n");
	ok &= put(base, QStringLiteral("materials/override.mtr"), "textures/test/override\n{\n\tqer_editorimage textures/test/base_choice\n}\n");
	ok &= put(base, QStringLiteral("def/base.def"),
		"entityDef item_test\n{\n\t\"model\" \"models/test/crate.md5mesh\"\n}\n"
		"model test_crate_decl\n{\n\tmesh models/test/crate.md5mesh\n\tanim idle models/test/crate_idle.md5anim\n}\n"
		"entityDef monster_base\n{\n\t\"model\" \"test_crate_decl\"\n}\n"
		"entityDef monster_test\n{\n\t\"inherit\" \"monster_base\"\n}\n");
	for (const char* image : {"textures/test/wall_ed.png", "textures/test/wall_d.png", "textures/test/wall_local.png", "textures/test/stage_d.png",
			 "textures/test/base_choice.png", "textures/test/implicit.png", "textures/test/implicit_local.png", "textures/test/implicit_h.png",
			 "textures/editor/visportal.png"}) {
		ok &= put(base, QString::fromLatin1(image), tests::materialImage(16, 16));
	}
	// The mod.
	ok &= put(mod, QStringLiteral("materials/a_mod.mtr"),
		"textures/test/shadowed\n{\n\tqer_editorimage textures/test/mod_choice\n\tdiffusemap textures/test/mod_choice\n}\n"
		"textures/mod/glass\n{\n\tqer_editorimage textures/mod/glass\n\ttranslucent\n\t{\n\t\tblend blend\n\t\tmap textures/mod/glass\n\t}\n}\n"
		"textures/mod/portal\n{\n\tareaportal\n\tnoshadows\n}\n"
		"textures/mod/shadowcast\n{\n\tforceShadows\n\tnoFragment\n}\n"
		"textures/mod/water\n{\n\twater\n\t{\n\t\tblend add\n\t\tmap textures/mod/water_d\n\t}\n}\n"
		"material textures/mod/typed\n{\n\tqer_editorimage textures/mod/glass\n\tdiffusemap textures/mod/glass\n}\n"
		"lights/test_light\n{\n\t{\n\t\tmap textures/mod/glass\n\t}\n}\n");
	ok &= put(mod, QStringLiteral("materials/override.mtr"), "textures/test/override\n{\n\tqer_editorimage textures/test/mod_choice\n}\n");
	ok &= put(mod, QStringLiteral("materials/sub/ignored.mtr"), "textures/test/ignored\n{\n\tqer_editorimage textures/test/mod_choice\n}\n");
	for (const char* image : {"textures/test/mod_choice.png", "textures/mod/glass.png", "textures/mod/water_d.png"}) {
		ok &= put(mod, QString::fromLatin1(image), tests::materialImage(8, 8, true));
	}
	const QByteArray mesh = md5Mesh(error);
	ok &= expect(!mesh.isEmpty(), "the synthetic MD5 mesh", error ? *error : QString());
	ok &= put(mod, QStringLiteral("models/test/crate.md5mesh"), mesh);
	ok &= put(mod, QStringLiteral("skins/test.skin"), "skin test_skin\n{\n\tmodel models/test/crate.md5mesh\n\ttextures/test/wall textures/mod/glass\n}\n");
	ok &= put(mod, QStringLiteral("sound/test.sndshd"), "test_sound\n{\n\tminDistance 1\n\tsound/test/beep.wav\n}\n");
	ok &= put(mod, QStringLiteral("sound/test/beep.wav"), "RIFF");
	ok &= put(mod, QStringLiteral("guis/test.gui"), "windowDef Desktop { rect 0, 0, 640, 480 }\n");
	ok &= put(mod, QStringLiteral("def/mod.def"), "entityDef func_test_def\n{\n\t\"spawnclass\" \"idStaticEntity\"\n}\n");
	ok &= put(mod, QStringLiteral("maps/test.script"), "void main() {}\n");
	return ok;
}

bool loadMap(const QByteArray& bytes, LevelMapDocument* document)
{
	LevelMapLoadRequest request;
	request.path = QStringLiteral("maps/test.map");
	request.mapName = QStringLiteral("test.map");
	QString error;
	return expect(loadLevelMapBytes(request, bytes, document, &error), "the idTech4 fixture loads", error)
		&& expect(levelMapIsIdTech4(*document), "the fixture is an idTech4 map", document->engineFamily);
}

int brushWith(const LevelMapDocument& document, const QString& material, int entityId = -1)
{
	for (const LevelMapBrush& brush : document.brushes) {
		if (!brush.faces.isEmpty() && brush.faces.first().textureName == material && (entityId < 0 || brush.entityId == entityId)) {
			return brush.id;
		}
	}
	return -1;
}

int entityNamed(const LevelMapDocument& document, const QString& name)
{
	for (const LevelMapEntity& entity : document.entities) {
		if (levelMapIdTech4EntityName(entity) == name) {
			return entity.id;
		}
	}
	return -1;
}

const LevelMapEntity* entityById(const LevelMapDocument& document, int id)
{
	for (const LevelMapEntity& entity : document.entities) {
		if (entity.id == id) {
			return &entity;
		}
	}
	return nullptr;
}

QSet<QString> refs(const QVector<LevelMapSelectionRef>& matches)
{
	QSet<QString> ids;
	for (const LevelMapSelectionRef& ref : matches) {
		ids.insert(levelMapSelectionRefId(ref));
	}
	return ids;
}

QString brushRef(int id)
{
	return levelMapSelectionRefId({LevelMapSelectionKind::QuakeBrush, id});
}

QString entityRef(int id)
{
	return levelMapSelectionRefId({LevelMapSelectionKind::Entity, id});
}

QString joined(const QSet<QString>& values)
{
	QStringList list(values.cbegin(), values.cend());
	list.sort();
	return list.join(QLatin1Char(','));
}

void checkDeclIndex()
{
	IdTech4DeclIndex index;
	index.addFile({QStringLiteral("materials/one.mtr"), QString(), false,
					  QStringLiteral("// comment { not a decl }\ntable sinTable { { 0, 1 } }\n\"textures/Quoted/Name\" { qer_editorimage x }\n"
									 "material textures/typed { }\nguide textures/guided generic_shader( \"textures/guided\" )\n"
									 "textures/dup { first }\ntextures/dup { second }\nentityDef inside_mtr { }\n")},
		QStringLiteral("material"));
	index.addFile({QStringLiteral("materials/two.mtr"), QString(), false, QStringLiteral("textures/dup { third }\nbroken name {\n")},
		QStringLiteral("material"));
	expect(index.find(QStringLiteral("table"), QStringLiteral("sinTable")) != nullptr, "typed tables are indexed by type");
	expect(index.find(QStringLiteral("material"), QStringLiteral("TEXTURES\\quoted\\name.tga")) != nullptr,
		"names are canonical: case, backslashes and the extension do not matter");
	expect(index.find(QStringLiteral("material"), QStringLiteral("textures/typed")) && index.find(QStringLiteral("material"), QStringLiteral("textures/typed"))->typed,
		"a material keyword types the decl");
	expect(index.find(QStringLiteral("material"), QStringLiteral("textures/guided")) != nullptr, "a Quake 4 guide instance is a material");
	expect(index.find(QStringLiteral("entitydef"), QStringLiteral("inside_mtr")) && !index.find(QStringLiteral("material"), QStringLiteral("inside_mtr")),
		"another decl type in a material file keeps its type");
	const IdTech4Decl* dup = index.find(QStringLiteral("material"), QStringLiteral("textures/dup"));
	expect(dup && index.text(*dup).contains(QStringLiteral("first")), "the first decl parsed wins, in a file and across files",
		dup ? index.text(*dup) : QString());
	int shadowed = 0;
	for (const IdTech4Decl& decl : index.decls) {
		shadowed += decl.shadowed ? 1 : 0;
	}
	expect(shadowed == 2, "later decls of a name are shadowed", QString::number(shadowed));
	expect(!index.find(QStringLiteral("material"), QStringLiteral("broken")) && !index.find(QStringLiteral("material"), QStringLiteral("name")) && !index.warnings.isEmpty(),
		"a decl whose name is not followed by a brace is skipped with a warning", index.warnings.join(QLatin1Char('|')));
	const IdTech4Decl* entityDef = index.find(QStringLiteral("entitydef"), QStringLiteral("inside_mtr"));
	expect(entityDef && index.text(*entityDef).startsWith(QStringLiteral("entityDef")), "decl text keeps its type keyword");
	expect(idTech4CanonicalDeclName(QStringLiteral(" Models\\Foo.LWO ")) == QLatin1String("models/foo"), "canonical names");
	expect(isIdTech4CompanionImage(QStringLiteral("textures/a/b_local")) && isIdTech4CompanionImage(QStringLiteral("textures/a/b_d"))
			&& !isIdTech4CompanionImage(QStringLiteral("textures/a/b")),
		"companion images");
	expect(idTech4EngineHandledMaterialReason(QStringLiteral("textures/common/caulk")) == QLatin1String("idtech4-common-family")
			&& idTech4EngineHandledMaterialReason(QStringLiteral("textures/editor/visportal")) == QLatin1String("idtech4-editor-family")
			&& idTech4EngineHandledMaterialReason(QStringLiteral("_default")) == QLatin1String("idtech4-builtin")
			&& idTech4EngineHandledMaterialReason(QStringLiteral("textures/base_wall/a")).isEmpty(),
		"engine-handled material names");
	expect(idTech4ImageCandidates(QStringLiteral("textures/a/b")).mid(0, 3)
			== QStringList {QStringLiteral("textures/a/b"), QStringLiteral("textures/a/b.tga"), QStringLiteral("textures/a/b.jpg")},
		"image candidates try TGA, then JPG");
}

void checkScan(const MaterialLayeredReader& layered)
{
	IdTech4DeclScanOptions options;
	options.folders = {QStringLiteral("materials")};
	const IdTech4DeclIndex index = scanIdTech4Decls(layered, options);
	expect(index.complete && !index.cancelled, "the decl scan completes", index.warnings.join(QLatin1Char('|')));
	QStringList paths;
	for (const IdTech4DeclFile& file : index.files) {
		paths << file.path;
	}
	expect(paths == QStringList {QStringLiteral("materials/a_mod.mtr"), QStringLiteral("materials/base.mtr"), QStringLiteral("materials/override.mtr")},
		"materials/*.mtr in sorted order, not its subfolders, each path once", paths.join(QLatin1Char(',')));
	const IdTech4Decl* shadowed = index.find(QStringLiteral("material"), QStringLiteral("textures/test/shadowed"));
	expect(shadowed && index.fileOf(*shadowed)->path == QLatin1String("materials/a_mod.mtr"), "the first file in sorted order wins");
	const IdTech4Decl* override = index.find(QStringLiteral("material"), QStringLiteral("textures/test/override"));
	expect(override && !index.fileOf(*override)->base && index.text(*override).contains(QStringLiteral("mod_choice")),
		"the mod's file of a path hides the base game's");
	const IdTech4Decl* wall = index.find(QStringLiteral("material"), QStringLiteral("textures/test/wall"));
	expect(wall && index.fileOf(*wall)->base, "base decls are marked");
	IdTech4DeclScanOptions cancelled;
	cancelled.cancelled = [] { return true; };
	expect(scanIdTech4Decls(layered, cancelled).cancelled, "a cancelled scan says so");
}

void checkPreview(const LevelMapDocument& document, const PackageArchiveReader& reader, const char* label)
{
	const LevelPreviewAssets assets = resolveLevelPreviewAssets(document, reader);
	const auto status = [&](const QString& key) {
		const LevelPreviewMaterial* material = tests::materialNamed(assets, key);
		return material ? material->status + QLatin1Char(' ') + material->imagePath : QStringLiteral("absent");
	};
	const QString where = QString::fromLatin1(label);
	expect(status(QStringLiteral("textures/test/wall")) == QLatin1String("editor-image textures/test/wall_ed.png"), "qer_editorimage comes first",
		where + QLatin1String(": ") + status(QStringLiteral("textures/test/wall")));
	expect(status(QStringLiteral("textures/test/stagewall")) == QLatin1String("stage-image textures/test/stage_d.png"), "else the diffuse map",
		where + QLatin1String(": ") + status(QStringLiteral("textures/test/stagewall")));
	expect(status(QStringLiteral("textures/test/implicit")) == QLatin1String("image textures/test/implicit.png"), "a name no decl defines is its own image",
		where + QLatin1String(": ") + status(QStringLiteral("textures/test/implicit")));
	expect(status(QStringLiteral("textures/test/shadowed")) == QLatin1String("editor-image textures/test/mod_choice.png"),
		"the decl in the first sorted file wins", where + QLatin1String(": ") + status(QStringLiteral("textures/test/shadowed")));
	expect(status(QStringLiteral("textures/editor/visportal")) == QLatin1String("editor-image textures/editor/visportal.png"),
		"an editor material from the base game", where + QLatin1String(": ") + status(QStringLiteral("textures/editor/visportal")));
	expect(status(QStringLiteral("textures/common/trigmulti")).startsWith(QStringLiteral("builtin")), "an engine material without decl or image is built in",
		where + QLatin1String(": ") + status(QStringLiteral("textures/common/trigmulti")));
	expect(status(QStringLiteral("textures/mod/portal")).startsWith(QStringLiteral("unsupported")), "a decl with no image cannot be shown",
		where + QLatin1String(": ") + status(QStringLiteral("textures/mod/portal")));
	const LevelPreviewMaterial* wall = tests::materialNamed(assets, QStringLiteral("textures/test/wall"));
	expect(wall && wall->shaderPath == QLatin1String("materials/base.mtr") && wall->sourceLayer.startsWith(QStringLiteral("base:")) && wall->ready(),
		"the face records its decl file and base layer", where);

	// Models: a file, a model decl, an entityDef's model, an inherited one; a
	// brush model and a particle are not drawn as meshes.
	QStringList keys = assets.models.keys();
	keys.sort();
	expect(keys == QStringList {QStringLiteral("idtech4-class:item_test"), QStringLiteral("idtech4-class:monster_test"), QStringLiteral("models/test/crate.md5mesh"),
						QStringLiteral("test_crate_decl")},
		"placed models resolve through files, decls and entityDefs", where + QLatin1String(": ") + keys.join(QLatin1Char(',')));
	expect(assets.requestedModels == 4 && assets.unavailableModels == 0, "no model is missing", where + QLatin1String(": ") + assets.warnings.join(QLatin1Char('|')));
	const LevelPreviewMaterial* surface = tests::materialNamed(assets, levelModelSurfaceMaterialKey(QStringLiteral("models/test/crate.md5mesh"), 0));
	expect(surface && surface->status == QLatin1String("editor-image") && surface->imagePath == QLatin1String("textures/test/wall_ed.png"),
		"an MD5 mesh's shader is a Doom 3 material", where + QLatin1String(": ") + (surface ? surface->status : QString()));

	LevelMapPreviewMeshOptions options;
	options.modelMeshes = assets.models;
	const LevelMapPreviewMesh mesh = buildLevelMapPreviewMesh(document, options);
	expect(mesh.modelInstances == 5, "the camera draws every resolved model instance", where + QLatin1String(": ") + QString::number(mesh.modelInstances));
}

void checkModels(const LevelMapDocument& document)
{
	const LevelMapEntity* brushModel = entityById(document, entityNamed(document, QStringLiteral("func_static_1")));
	const LevelMapEntity* crate = entityById(document, entityNamed(document, QStringLiteral("crate_1")));
	const LevelMapEntity* item = entityById(document, entityNamed(document, QStringLiteral("item_1")));
	const LevelMapEntity* emitter = entityById(document, entityNamed(document, QStringLiteral("emitter_1")));
	if (!expect(brushModel && crate && item && emitter, "fixture entities")) {
		return;
	}
	expect(levelModelAppearance(document, *brushModel).cacheKey.isEmpty() && !levelEntityPlacesModel(*brushModel)
			&& levelEntityModelPath(*brushModel).isEmpty() && idTech4EntityModelValue(*brushModel).kind == IdTech4ModelKind::BrushModel,
		"a model key naming the entity itself is its brushes");
	expect(levelModelAppearance(document, *crate).modelPath == QLatin1String("models/test/crate.md5mesh") && levelEntityPlacesModel(*crate),
		"a model file places a model");
	expect(levelModelAppearance(document, *item).cacheKey == QLatin1String("idtech4-class:item_test") && !levelEntityPlacesModel(*item),
		"an entity without a model key asks for its class's model");
	expect(idTech4EntityModelValue(*emitter).kind == IdTech4ModelKind::Particle, "a .prt model is a particle system");
	expect(idTech4ModelValueIsFile(QStringLiteral("models/a.LWO")) && idTech4ModelValueIsFile(QStringLiteral("models/a.ma"))
			&& !idTech4ModelValueIsFile(QStringLiteral("monster_zombie")) && idTech4ModelFileIsDecodable(QStringLiteral("a.ase"))
			&& !idTech4ModelFileIsDecodable(QStringLiteral("a.ma")),
		"model file suffixes");

	// `rotation` rows are the local axes in world space: this one turns +X to +Y.
	const LevelModelInstanceTransform transform = levelModelInstanceTransform(*crate);
	const auto affine = levelModelInstanceAffine(transform);
	const LevelMapVec3 tip = applyLevelModelInstanceAffine(affine, 1, 0, 0);
	expect(transform.hasAxis && std::abs(tip.x - 128) < 1e-9 && std::abs(tip.y - 513) < 1e-9 && std::abs(tip.z) < 1e-9,
		"rotation turns the model", QStringLiteral("%1 %2 %3").arg(tip.x).arg(tip.y).arg(tip.z));
	const QVector3D mapped = levelModelInstanceMatrix(transform).map(QVector3D(0, 1, 0));
	expect(std::abs(mapped.x() - 127.0f) < 1e-4f && std::abs(mapped.y() - 512.0f) < 1e-4f, "the preview matrix agrees",
		QStringLiteral("%1 %2").arg(mapped.x()).arg(mapped.y()));
	LevelMapEntity yawOnly = *crate;
	yawOnly.properties.removeIf([](const LevelMapProperty& property) { return property.key == QLatin1String("rotation"); });
	yawOnly.properties.append({QStringLiteral("angle"), QStringLiteral("90"), 0});
	const LevelMapVec3 yawTip = applyLevelModelInstanceAffine(levelModelInstanceAffine(levelModelInstanceTransform(yawOnly)), 1, 0, 0);
	expect(!levelModelInstanceTransform(yawOnly).hasAxis && std::abs(yawTip.x - 128) < 1e-6 && std::abs(yawTip.y - 513) < 1e-6,
		"without rotation, angle turns the model as before");
}

void checkPlacement(const LevelMapDocument& source)
{
	LevelMapDocument document = source;
	LevelModelPlacementRequest request;
	request.virtualPath = QStringLiteral("models/test/crate.md5mesh");
	request.origin = {32, 32, 0, true};
	request.angles = {0, 90, 0, true};
	LevelModelPlacementResult placed;
	QString error;
	expect(levelModelPlacementSuffixes(document) == QStringList {QStringLiteral("lwo"), QStringLiteral("ase"), QStringLiteral("md5mesh")},
		"idTech4 maps place LWO, ASE and MD5 meshes");
	expect(chooseLevelModelEntityClass(document, nullptr) == QLatin1String("func_static"), "idTech4 models are func_static entities");
	if (expect(placeLevelModelEntity(&document, request, &placed, &error), "an MD5 mesh places", error)) {
		const LevelMapEntity* entity = entityById(document, placed.entityId);
		expect(placed.entityClass == QLatin1String("func_static") && entity && entity->className == QLatin1String("func_static"), "the class is func_static",
			placed.entityClass);
		bool angle = false;
		bool model = false;
		for (const LevelMapProperty& property : entity ? entity->properties : QVector<LevelMapProperty>{}) {
			angle = angle || (property.key == QLatin1String("angle") && property.value == QLatin1String("90"));
			model = model || (property.key == QLatin1String("model") && property.value == request.virtualPath);
			expect(property.key != QLatin1String("angles") && property.key != QLatin1String("modelscale"), "no Quake III keys", property.key);
		}
		expect(angle && model, "a yaw is written as angle, the file as model");
	}
	request.angles = {30, 45, 10, true};
	if (expect(placeLevelModelEntity(&document, request, &placed, &error), "a pitched model places", error)) {
		const LevelMapEntity* entity = entityById(document, placed.entityId);
		bool explicitRotation = false;
		const LevelMapIdTech4Axis axis = entity ? levelMapIdTech4EntityAxis(*entity, &explicitRotation) : LevelMapIdTech4Axis {};
		// The same turn through the Quake III angles reading: column i of
		// its matrix is axis row i.
		LevelMapEntity angles;
		angles.properties = {{QStringLiteral("angles"), QStringLiteral("30 45 10"), 0}};
		const auto reference = levelModelInstanceAffine(levelModelInstanceTransform(angles));
		bool same = explicitRotation;
		for (int row = 0; row < 3; ++row) {
			for (int column = 0; column < 3; ++column) {
				same = same && std::abs(axis[static_cast<size_t>(row * 3 + column)] - reference[static_cast<size_t>(column * 4 + row)]) < 1e-5;
			}
		}
		expect(same, "pitch and roll are written as the rotation idAngles::ToMat3 gives",
			entity ? levelMapIdTech4RotationText(axis) : QString());
	}
	request.angles = {0, 0, 0, true};
	request.modelscale = 2;
	expect(!placeLevelModelEntity(&document, request, &placed, &error) && !error.isEmpty(), "idTech4 has no model scale key", error);
	request.modelscale = 1;
	request.virtualPath = QStringLiteral("models/test/crate.md3");
	expect(!checkLevelModelPlacement(document, request, &placed, &error), "an MD3 is not an idTech4 placement", error);
	LevelMapDocument quake3 = source;
	quake3.engineFamily = QStringLiteral("idTech3");
	expect(chooseLevelModelEntityClass(quake3, nullptr) == QLatin1String("misc_model") && levelModelPlacementSuffixes(quake3).contains(QStringLiteral("md3")),
		"Quake III maps keep misc_model");
}

void checkFilters(const LevelMapDocument& document, const PackageArchiveReader& reader)
{
	QStringList offered;
	for (const LevelViewFilter& filter : levelViewFilters(document)) {
		offered << filter.id;
	}
	for (const char* id : {"visportals", "aas-solid", "aas-obstacle", "moveable-clip", "shadows", "patches", "decals", "caulk", "nodraw", "clip", "models"}) {
		expect(offered.contains(QString::fromLatin1(id)), "idTech4 maps offer the kind", QString::fromLatin1(id));
	}
	for (const char* id : {"botclip", "areaportals", "detail", "structural", "hint", "skip", "fog", "lightgrid", "clusterportals", "weapon-clip"}) {
		expect(!offered.contains(QString::fromLatin1(id)), "idTech4 maps do not offer the kind", QString::fromLatin1(id));
	}
	LevelMapDocument quake3 = document;
	quake3.engineFamily = QStringLiteral("idTech3");
	QStringList quake3Offered;
	for (const LevelViewFilter& filter : levelViewFilters(quake3)) {
		quake3Offered << filter.id;
	}
	expect(!quake3Offered.contains(QStringLiteral("visportals")) && quake3Offered.contains(QStringLiteral("botclip")), "Quake III maps keep their kinds");

	const auto brush = [&](const char* material) { return brushRef(brushWith(document, QString::fromLatin1(material))); };
	const int trigger = entityNamed(document, QStringLiteral("trigger_1"));
	const auto check = [&](const QString& kind, const QSet<QString>& wanted, const LevelViewFilterMaterials& materials, const char* label) {
		const QSet<QString> got = refs(levelViewFilterMatches(document, kind, materials));
		expect(got == wanted, label, kind + QLatin1String(": ") + joined(got) + QLatin1String(" wanted ") + joined(wanted));
	};
	const LevelViewFilterMaterials none;
	check(QStringLiteral("visportals"), {brush("textures/editor/visportal")}, none, "visportals by name");
	check(QStringLiteral("aas-solid"), {brush("textures/editor/aassolid")}, none, "AAS solid by name");
	check(QStringLiteral("aas-obstacle"), {brush("textures/editor/aasobstacle")}, none, "AAS obstacle by name");
	check(QStringLiteral("player-clip"), {brush("textures/common/player_clip")}, none, "player clip by Doom 3's name");
	check(QStringLiteral("monster-clip"), {brush("textures/common/monster_clip")}, none, "monster clip by Doom 3's name");
	check(QStringLiteral("moveable-clip"), {brush("textures/common/moveable_clip")}, none, "moveable clip by name");
	check(QStringLiteral("clip"), {brush("textures/common/player_clip"), brush("textures/common/monster_clip"), brush("textures/common/moveable_clip")}, none,
		"clip takes every Doom 3 clip");
	check(QStringLiteral("shadows"), {brush("textures/common/shadow")}, none, "shadow casters by name");
	check(QStringLiteral("nodraw"), {brush("textures/common/nodraw")}, none, "nodraw by name");
	check(QStringLiteral("triggers"), {entityRef(trigger), brush("textures/common/trigmulti")}, none, "triggers: trigger_ entities and loose trigger brushes");
	check(QStringLiteral("models"),
		{entityRef(entityNamed(document, QStringLiteral("crate_1"))), entityRef(entityNamed(document, QStringLiteral("crate_2"))),
			entityRef(entityNamed(document, QStringLiteral("gui_1")))},
		none, "models: entities whose model key names a file or decl");
	check(QStringLiteral("lights"), {entityRef(entityNamed(document, QStringLiteral("light_1")))}, none, "lights by class");
	const QSet<QString> points = refs(levelViewFilterMatches(document, QStringLiteral("point-entities")));
	expect(!points.contains(entityRef(entityNamed(document, QStringLiteral("crate_1")))) && points.contains(entityRef(entityNamed(document, QStringLiteral("item_1")))),
		"a func_static with a model is a model, not a point entity", joined(points));
	const QSet<QString> brushEntities = refs(levelViewFilterMatches(document, QStringLiteral("brush-entities")));
	expect(brushEntities.contains(entityRef(entityNamed(document, QStringLiteral("func_static_1"))))
			&& !brushEntities.contains(entityRef(entityNamed(document, QStringLiteral("crate_1")))),
		"a func_static with only a model is not a brush entity", joined(brushEntities));

	// The package's material decls decide the material kinds.
	const LevelViewFilterMaterials materials = scanLevelViewFilterMaterials(reader);
	expect(!materials.doom3.isEmpty() && materials.findDoom3(QStringLiteral("textures/mod/portal.tga")) && materials.findDoom3(QStringLiteral("TEXTURES/MOD/PORTAL"))
			&& materials.findDoom3(QStringLiteral("textures/mod/portal"))->areaPortal,
		"Doom 3 decls are read for the filters, by whole name");
	check(QStringLiteral("visportals"), {brush("textures/editor/visportal"), brush("textures/mod/portal")}, materials, "visportals by surface parm");
	check(QStringLiteral("shadows"), {brush("textures/common/shadow"), brush("textures/mod/shadowcast")}, materials, "shadow casters by forceShadows");
	check(QStringLiteral("nodraw"),
		{brush("textures/editor/visportal"), brush("textures/mod/portal"), brush("textures/mod/shadowcast"), brush("textures/common/nodraw")}, materials,
		"a material without stages draws nothing");
	check(QStringLiteral("liquids"), {brush("textures/mod/water")}, materials, "liquids by surface parm");
	for (const char* kind : {"visportals", "aas-solid", "aas-obstacle", "moveable-clip", "shadows"}) {
		const QString id = levelViewFilterCommandId(QString::fromLatin1(kind));
		CommandPaletteEntry entry;
		expect(commandPaletteEntryForCommandId(id, &entry) && !entry.label.isEmpty() && !entry.summary.isEmpty(), "palette entry", id);
		expect(levelViewFilterReadsMaterials(QString::fromLatin1(kind)), "the idTech4 kinds read materials", id);
	}
	expect(levelViewFilterCommandId(QStringLiteral("aas-solid")) == QLatin1String("map.filterAasSolid")
			&& levelViewFilterCommandId(QStringLiteral("visportals")) == QLatin1String("map.filterVisportals"),
		"command ids");
}

const LevelDependency* row(const LevelDependencyReport& report, const QString& kind, const QString& reference)
{
	for (const LevelDependency& dependency : report.dependencies) {
		if (dependency.kind == kind && dependency.reference.compare(reference, Qt::CaseInsensitive) == 0) {
			return &dependency;
		}
	}
	return nullptr;
}

void checkDependencies(const LevelMapDocument& document, const PackageArchive& mod, const PackageArchive& base)
{
	LevelDependencyOptions options;
	options.stockDecls = std::make_shared<const IdTech4DeclIndex>(scanIdTech4Decls(base));
	const LevelDependencyReport report = inspectLevelDependencies(document, mod, {}, options);
	const auto status = [&](const char* kind, const char* reference) {
		const LevelDependency* found = row(report, QString::fromLatin1(kind), QString::fromLatin1(reference));
		return found ? levelDependencyStatusId(found->status) + QLatin1Char(' ') + found->resolvedPath : QStringLiteral("absent");
	};
	const auto check = [&](const char* kind, const char* reference, const QString& wanted, const char* label) {
		expect(status(kind, reference) == wanted, label, QString::fromLatin1(kind) + QLatin1Char(' ') + QString::fromLatin1(reference) + QLatin1String(": ") + status(kind, reference));
	};
	check("texture", "textures/test/shadowed", QStringLiteral("resolved materials/a_mod.mtr"), "a face material resolves to its decl file");
	check("shader-image", "textures/test/mod_choice", QStringLiteral("resolved textures/test/mod_choice.png"), "the decl's stage image is listed");
	check("texture", "textures/test/wall", QStringLiteral("stock materials/base.mtr"), "a material only the game declares is the game's");
	check("texture", "textures/common/trigmulti", QStringLiteral("builtin "), "engine materials are built in");
	check("model", "models/test/crate.md5mesh", QStringLiteral("resolved models/test/crate.md5mesh"), "a model file resolves");
	check("model-def", "test_crate_decl", QStringLiteral("stock def/base.def"), "a model decl the game declares");
	check("skin", "test_skin", QStringLiteral("resolved skins/test.skin"), "a skin decl resolves");
	check("model-material", "textures/mod/glass", QStringLiteral("resolved materials/a_mod.mtr"), "a skin's materials are listed");
	check("sound-shader", "test_sound", QStringLiteral("resolved sound/test.sndshd"), "a sound shader resolves");
	check("sound", "sound/test/beep.wav", QStringLiteral("resolved sound/test/beep.wav"), "a sound shader's files are listed");
	check("sound-shader", "missing_sound", QStringLiteral("missing "), "an undeclared sound shader is missing");
	check("gui", "guis/test.gui", QStringLiteral("resolved guis/test.gui"), "a GUI file resolves");
	check("light-material", "lights/test_light", QStringLiteral("resolved materials/a_mod.mtr"), "a light's material resolves");
	check("entity-def", "func_test_def", QStringLiteral("resolved def/mod.def"), "a def_ key names an entityDef");
	check("particle", "smoke.prt", QStringLiteral("missing "), "an undeclared particle is missing");
	check("map-script", "maps/test.script", QStringLiteral("resolved maps/test.script"), "the map's script is listed");
	expect(!row(report, QStringLiteral("model"), QStringLiteral("func_static_1")) && !row(report, QStringLiteral("model-def"), QStringLiteral("func_static_1")),
		"a brush model is not a dependency");
	expect(report.limitations.join(QLatin1Char(' ')).contains(QStringLiteral(".proc")), "the limitations name the dmap outputs");

	// Without the game's decls, a material only the game declares is missing.
	const LevelDependencyReport alone = inspectLevelDependencies(document, mod);
	const LevelDependency* wall = row(alone, QStringLiteral("texture"), QStringLiteral("textures/test/wall"));
	expect(wall && wall->status == LevelDependencyStatus::Missing, "without the game's decls the game's material is missing");
}

void checkBrowser(const LevelMapDocument& document, const PackageArchiveReader& reader)
{
	const QVector<IdTech4PackageMaterial> materials = idTech4PackageMaterials(reader);
	QHash<QString, IdTech4PackageMaterial> byName;
	QStringList names;
	for (const IdTech4PackageMaterial& material : materials) {
		byName.insert(material.name, material);
		names << material.name;
	}
	expect(byName.contains(QStringLiteral("textures/test/wall")) && byName.value(QStringLiteral("textures/test/wall")).declared
			&& byName.value(QStringLiteral("textures/test/wall")).base && byName.value(QStringLiteral("textures/test/wall")).image == QLatin1String("textures/test/wall_ed.png"),
		"a base decl with its editor image", names.join(QLatin1Char(',')));
	expect(byName.contains(QStringLiteral("textures/test/implicit")) && !byName.value(QStringLiteral("textures/test/implicit")).declared,
		"an image no decl defines is a material");
	for (const char* companion : {"textures/test/implicit_local", "textures/test/implicit_h", "textures/test/wall_d", "textures/test/wall_local", "textures/test/wall_ed"}) {
		const bool listed = byName.contains(QString::fromLatin1(companion));
		// wall_ed is an image no decl defines and no companion suffix.
		if (QByteArray(companion).endsWith("_ed")) {
			expect(listed, "an editor image without a decl is listed as its own material", QString::fromLatin1(companion));
		} else {
			expect(!listed, "companion maps are not materials", QString::fromLatin1(companion));
		}
	}
	expect(byName.contains(QStringLiteral("textures/mod/portal")) && byName.value(QStringLiteral("textures/mod/portal")).image.isEmpty(),
		"a decl-only material without an image is still offered");
	expect(!byName.contains(QStringLiteral("lights/test_light")) && !byName.contains(QStringLiteral("textures/test/ignored")),
		"lights and decls outside materials/ are not textures");
	expect(byName.value(QStringLiteral("textures/test/shadowed")).image == QLatin1String("textures/test/mod_choice.png"), "the winning decl's image");
	QStringList sorted = names;
	sorted.sort(Qt::CaseInsensitive);
	expect(names == sorted, "sorted by name");
	expect(levelSmartTagPackageMaterials(reader, document) == names, "smart tags offer the same names");
}

void checkAudit(const LevelMapDocument& document, const PackageArchiveReader& reader)
{
	expect(mapTextureMaterialCandidates(QStringLiteral("textures/a/b.tga"), LevelMapFormat::Quake3Map, QStringLiteral("idTech4"))
			== QStringList {QStringLiteral("textures/a/b.tga"), QStringLiteral("textures/a/b")},
		"Doom 3 names are whole; the extension drops");
	expect(mapTextureMaterialCandidates(QStringLiteral("base_wall/a"), LevelMapFormat::Quake3Map, QStringLiteral("idTech4"))
			== QStringList {QStringLiteral("base_wall/a")},
		"no textures/ folder is added");
	expect(isEngineHandledMapTexture(QStringLiteral("textures/common/caulk"), LevelMapFormat::Quake3Map, QStringLiteral("idTech4")),
		"common materials are engine handled");
	const MapTextureAudit audit = auditLevelMapTextures(document, reader, false);
	const auto reference = [&](const QString& name) -> const MapTextureReference* {
		for (const MapTextureReference& item : audit.references) {
			if (item.lookupKey == name) {
				return &item;
			}
		}
		return nullptr;
	};
	const MapTextureReference* shadowed = reference(QStringLiteral("textures/test/shadowed"));
	expect(shadowed && shadowed->resolution == MapTextureResolution::ResolvedByShader && shadowed->noteId == QLatin1String("idtech4-material-decl")
			&& shadowed->resolvedPath == QLatin1String("materials/a_mod.mtr"),
		"the audit resolves faces by decl", shadowed ? shadowed->resolvedPath + QLatin1Char(' ') + shadowed->noteId : QString());
	const MapTextureReference* implicit = reference(QStringLiteral("textures/test/implicit"));
	expect(implicit && implicit->resolution == MapTextureResolution::ResolvedEntry, "an implicit material resolves to its image");
	const MapTextureReference* trigger = reference(QStringLiteral("textures/common/trigmulti"));
	expect(trigger && trigger->engineHandled && !trigger->isMissing(), "engine materials are not missing");
}

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	QTemporaryDir temp;
	if (!expect(temp.isValid(), "temporary folder")) {
		return 1;
	}
	const QString base = temp.filePath(QStringLiteral("game/base"));
	const QString mod = temp.filePath(QStringLiteral("mod"));
	QString error;
	if (!expect(writeFixture(base, mod, &error), "fixture files", error)) {
		return 1;
	}
	auto baseArchive = std::make_shared<PackageArchive>();
	auto modArchive = std::make_shared<PackageArchive>();
	if (!expect(baseArchive->load(base, &error) && modArchive->load(mod, &error), "open the fixture folders", error)) {
		return 1;
	}
	const MaterialLayeredReader layered(modArchive, {baseArchive});
	LevelMapDocument document;
	if (!loadMap(fixtureMap(), &document)) {
		return 1;
	}
	checkDeclIndex();
	checkScan(layered);
	checkPreview(document, layered, "folders");
	checkModels(document);
	checkPlacement(document);
	checkFilters(document, layered);
	checkDependencies(document, *modArchive, *baseArchive);
	checkBrowser(document, layered);
	checkAudit(document, layered);

	// The mod as a .pk4 over the base game reads the same.
	PackageStagingModel staging;
	PackageWriteRequest write;
	write.destinationPath = temp.filePath(QStringLiteral("mod.pk4"));
	if (expect(staging.loadBaseArchive(*modArchive, &error), "stage the mod", error)
		&& expect(staging.writeArchive(write).succeeded(), "write the mod as a .pk4")) {
		auto pk4 = std::make_shared<PackageArchive>();
		if (expect(pk4->load(write.destinationPath, &error), "open the .pk4", error)) {
			const MaterialLayeredReader packed(pk4, {baseArchive});
			checkPreview(document, packed, "pk4");
		}
	}

	if (failures > 0) {
		std::cerr << failures << " idTech4 asset check(s) failed\n";
		return 1;
	}
	std::cout << "idTech4 assets: decls, faces, models, placement, filters, dependencies, browser and audit passed.\n";
	return 0;
}
