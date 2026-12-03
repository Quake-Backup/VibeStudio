#pragma once

// idTech4 (Doom 3, Quake 4, Prey, The Dark Mod) declarations in a package:
// materials, model decls, entityDefs, skins, sound shaders and the rest,
// found the way the game's decl manager finds them, so the Levels views, the
// texture browser and dependency review agree on what a name means.
//
// The decl manager reads each registered folder (materials/*.mtr,
// skins/*.skin, sound/*.sndshd, def/*.def, fx/*.fx, particles/*.prt, af/*.af,
// newpdas/*.pda) with its files in case-insensitive sorted order; a path the
// mod holds hides the base game's file of that path. In a file, a decl is
// `[type] name { ... }`, the type defaulting to the folder's. Names are made
// canonical (lower case, forward slashes, the extension from the last dot
// dropped) and the first decl of a type and name parsed wins.
//
// A placed entity's model is, in the game's order, a model decl, else a model
// file (.lwo, .ase, .ma, .flt, .md5mesh, .md3), a particle (.prt) or, when the
// value is the entity's own name, the brush model dmap builds from the
// entity's brushes. An entity without a model key takes its entityDef's.
//
// Behaviour reference: id Software's DOOM-3 GPL source at a9c49da5
// (GPL-3.0-or-later with id's additional terms): neo/framework/DeclManager.cpp
// (idDeclFile::LoadAndParse, MakeNameCanonical, RegisterDeclFolder),
// neo/game/Game_local.cpp (the game's decl folders), neo/renderer/
// RenderModelManager.cpp (GetModel's suffixes), neo/game/GameEdit.cpp
// (ParseSpawnArgsToRenderEntity), neo/framework/DeclSkin.cpp,
// neo/framework/FileSystem.cpp (ListFiles reads a folder, not its
// subfolders) and neo/renderer/Image_files.cpp (R_LoadImage's TGA then JPG).
// Read for behaviour, not copied; see docs/CREDITS.md.

#include "core/level_map.h"
#include "core/material_model.h"
#include "core/material_script.h"

#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

namespace slopstudio {

class PackageArchiveReader;

// A name as the decl manager keys it: lower case, `\` as `/`, without the
// extension that begins at the last dot.
[[nodiscard]] QString idTech4CanonicalDeclName(const QString& name);

// One decl folder the game registers: "materials", ".mtr", "material".
struct IdTech4DeclFolder {
	QString folder;
	QString extension;
	QString defaultType;
};
// Doom 3's folders in registration order (the engine's, then the game's).
[[nodiscard]] QVector<IdTech4DeclFolder> idTech4DeclFolders();

struct IdTech4DeclFile {
	// The virtual path as the package spells it.
	QString path;
	// The entry's layer id, or its source archive id; "base:<n>" for a file
	// from a base package beneath the package (MaterialLayeredReader).
	QString layer;
	bool base = false;
	QString text;
};

struct IdTech4Decl {
	// Lower case: "material", "table", "skin", "sound", "entitydef",
	// "mapdef", "model", "fx", "particle", "articulatedfigure", "pda",
	// "email", "video", "audio", "guide" (a Quake 4 material instance).
	QString type;
	// As the file writes it, and its canonical key.
	QString name;
	QString key;
	int file = -1;
	// The decl's text, from its type keyword (or its name when it has none)
	// through its closing brace.
	qsizetype start = 0;
	qsizetype end = 0;
	// 1-based line of the name.
	int line = 0;
	bool typed = false;
	// Another decl of this type and name was parsed first and wins.
	bool shadowed = false;
};

struct IdTech4DeclIndex {
	// Decl files read, in the order the game parses them.
	QVector<IdTech4DeclFile> files;
	QVector<IdTech4Decl> decls;
	// Quake 4 / Wolfenstein 2009 `guide` templates and ETQW `template` definitions.
	MaterialGuideSet guides;
	QStringList warnings;
	// False when a file was unreadable, ambiguous or over budget.
	bool complete = true;
	bool cancelled = false;
	qint64 readBytes = 0;

	// The winning decl of a type for a name (canonicalised here); null when
	// none.
	[[nodiscard]] const IdTech4Decl* find(const QString& type, const QString& name) const;
	[[nodiscard]] const IdTech4DeclFile* fileOf(const IdTech4Decl& decl) const;
	// The decl's text with its type keyword in front, as the decl parsers
	// expect it ("entityDef name { ... }"), even when the file leaves the
	// folder's default type unsaid.
	[[nodiscard]] QString text(const IdTech4Decl& decl) const;
	// The winning decls of a type, sorted by canonical name.
	[[nodiscard]] QVector<const IdTech4Decl*> winners(const QString& type) const;
	[[nodiscard]] bool isEmpty() const { return decls.isEmpty(); }

	// Adds one file's decls; files must come in the game's order.
	void addFile(IdTech4DeclFile file, const QString& defaultType);

private:
	QHash<QString, int> m_winners;
};

struct IdTech4DeclScanOptions {
	// Folder names from idTech4DeclFolders() to read; empty reads them all.
	QStringList folders;
	int maximumFiles = 4096;
	qint64 maximumFileBytes = 8LL * 1024 * 1024;
	qint64 maximumTotalBytes = 128LL * 1024 * 1024;
	// Polled between files; returning true stops the scan.
	std::function<bool()> cancelled;
};

// Reads the decl files of the chosen folders through `reader` (a package, or a
// package over its base packages) in the game's order. Reads go through
// readEntryAt, so a caller's bounded reader keeps its budget.
[[nodiscard]] IdTech4DeclIndex scanIdTech4Decls(const PackageArchiveReader& reader, const IdTech4DeclScanOptions& options = {});

// --- Materials --------------------------------------------------------------

// A Doom 3 / idTech 4 material read from its decl (expanding Quake 4 /
// Wolfenstein 2009 guides and ETQW templates when loaded into `index.guides`),
// with `ok` false when the decl does not parse as one.
[[nodiscard]] MaterialDefinition idTech4MaterialDefinition(const IdTech4DeclIndex& index, const IdTech4Decl& decl, bool* ok = nullptr,
	MaterialDialect dialect = MaterialDialect::Automatic);
// The images the game reads for a material's stages: stage maps, animation
// frames and image-program leaves, without the editor image, cube maps,
// videos, render targets and the engine's own images (_white, _black, ...).
[[nodiscard]] QStringList idTech4MaterialStageImages(const MaterialDefinition& definition);
// Paths to try for an image name: the name, then TGA, JPG, PNG, JPEG, DDS
// and the idTech 4 precompressed `dds/<stem>.dds` mirror.
[[nodiscard]] QStringList idTech4ImageCandidates(const QString& image);
// Companion maps (_local, _h, _s, _d, _bmp, _norm, _spec, _add, _glow, _fx)
// are inputs to a material, not materials.
[[nodiscard]] bool isIdTech4CompanionImage(const QString& pathWithoutExtension);
// Why the engine or the editor provides a face material itself, as an
// untranslated token, or empty: "idtech4-common-family" (textures/common/*),
// "idtech4-editor-family" (textures/editor/*), "idtech4-builtin" (_default,
// _white and the other names starting with an underscore).
[[nodiscard]] QString idTech4EngineHandledMaterialReason(const QString& name);

struct IdTech4PackageMaterial {
	// The full name maps write ("textures/base_wall/lfwall13f3").
	QString name;
	// The image the editor shows for it: qer_editorimage, else the diffuse or
	// first stage image, else the implicit material's own image; the path the
	// package holds, empty when none of the candidates is there.
	QString image;
	// From a base package beneath the package.
	bool base = false;
	// Declared by a decl (false: an image no decl defines).
	bool declared = false;
};
// Every material a texture browser offers for an idTech4 map: the winning
// material decls under textures/, then images under textures/ that no decl
// defines, without companion maps, sorted by name. Engine-handled names stay
// in. Only materials/*.mtr is read.
[[nodiscard]] QVector<IdTech4PackageMaterial> idTech4PackageMaterials(const PackageArchiveReader& reader, const IdTech4DeclScanOptions& options = {},
	bool* complete = nullptr);

// --- Models -----------------------------------------------------------------

enum class IdTech4ModelKind {
	None,
	// The entity's own brushes: its model key is its own name.
	BrushModel,
	// "*1": a compiled inline model.
	InlineModel,
	// A model file the renderer loads by its suffix.
	File,
	// A .prt particle system.
	Particle,
	// A model decl (def/*.def `model name { mesh ... }`).
	Decl,
	// An engine model: _beam, _sprite and other names starting with "_".
	Builtin,
	// Neither a decl nor a file the renderer loads.
	Unknown,
};

struct IdTech4ModelReference {
	IdTech4ModelKind kind = IdTech4ModelKind::None;
	// The value the entity (or its entityDef) gives.
	QString value;
	// The file to draw: the value for a File, the decl's mesh (through its
	// inherit chain) for a Decl.
	QString meshPath;
	// The skin the decl names, if any.
	QString skin;
	// The model decl, when the value names one.
	QString declName;
	// The value came from the entity's entityDef, not its own keys.
	bool fromClass = false;
	// The entityDef that gave it.
	QString className;
};

// Whether a model value names a file the idTech4 renderer loads (by suffix).
[[nodiscard]] bool idTech4ModelValueIsFile(const QString& value);
// Whether the suffix is one SlopStudio decodes for a preview.
[[nodiscard]] bool idTech4ModelFileIsDecodable(const QString& path);
// What an entity's model key names, without decls: BrushModel, InlineModel,
// File, Particle, Builtin, None, or Decl for any other value (a decl the
// package may define).
[[nodiscard]] IdTech4ModelReference idTech4EntityModelValue(const LevelMapEntity& entity);
// The same with the package's decls: a decl wins over a file of the same
// name, as ParseSpawnArgsToRenderEntity looks it up first; an entity with no
// model key takes the model its entityDef's inherit chain gives. `decls` may
// be null.
[[nodiscard]] IdTech4ModelReference idTech4EntityModel(const LevelMapEntity& entity, const IdTech4DeclIndex* decls);
// A model decl's mesh and skin through its inherit chain; empty when the
// decl is missing or names no mesh.
[[nodiscard]] QString idTech4ModelDeclMesh(const IdTech4DeclIndex& decls, const QString& name, QString* skin = nullptr,
	QStringList* anims = nullptr);
// A key of an entityDef through its inherit chain (a missing key comes from
// the parent); empty when none gives it.
[[nodiscard]] QString idTech4EntityDefValue(const IdTech4DeclIndex& decls, const QString& className, const QString& key);
// The surface-to-material pairs of a skin decl, in order; `model` lines are
// left out.
[[nodiscard]] QVector<QPair<QString, QString>> idTech4SkinMappings(const IdTech4DeclIndex& decls, const QString& skin);
// The sound files a sound shader decl plays (words that end in .wav or .ogg).
[[nodiscard]] QStringList idTech4SoundShaderFiles(const IdTech4DeclIndex& decls, const QString& shader);

} // namespace slopstudio
