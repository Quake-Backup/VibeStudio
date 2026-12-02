#pragma once

#include "core/level_map.h"

#include <QDateTime>
#include <functional>
#include <optional>

namespace slopstudio
{

// A harmless map comment keeps a deliberately chosen Quake II target distinct
// from Quake's identical text grammar after reopening in GUI/CLI or recovery.
inline constexpr auto kQuake2MapTargetHeader = "// SlopStudio target: quake2\n";

// What the first line of a Quake-family .map says about its game. Quake and
// Quake II share one text grammar, so editors say which in a leading comment:
// SlopStudio writes kQuake2MapTargetHeader, TrenchBroom "// Game: Quake 2".
//   Quake2: either of those (TrenchBroom's name may read "Quake II", or carry
//           a suffix such as "Quake 2 RTX").
//   Other:  TrenchBroom's "// Game:" naming any other game. The map says it is
//           not a Quake II map, whatever else it holds.
//   None:   the first line says nothing about the game.
// Only that line is read, so the head of a file is enough.
enum class QuakeMapDeclaredGame { None, Quake2, Other };
QuakeMapDeclaredGame quakeMapDeclaredGame(QStringView text);
// The same for a map file, of which only the first line is read; None when
// the file cannot be read.
QuakeMapDeclaredGame quakeMapFileDeclaredGame(const QString& path);

struct LevelMapCreateRequest {
	// Any built-in game pack identifier (for example doom, doom2, heretic,
	// hexen, strife, chex-quest, doom-udmf, quake, hexen2, halflife, quake2,
	// heretic2, sin, kingpin, daikatana, sof, quake3, rtcw, wolfet, jk2, ja,
	// stvef, sof2, mohaa, openarena, xonotic, doom3, quake4, prey, darkmod,
	// or etqw). idTech 4 games write a Version header.
	QString game = QStringLiteral("quake3");
	QString name = QStringLiteral("Untitled");
	QString mapName = QStringLiteral("MAP01");
	bool starterRoom = true;
	QString wallTexture;
	QString floorTexture;
	QString ceilingTexture;
	// Optional compatible mod pack identifiers layered on top of `game`. Any
	// selected mod directories are written to `_tb_mod` on Quake-family maps.
	QStringList modPacks;
};

// The stock wall texture and the floor and ceiling flats of a binary
// Doom-family map format: names the format's own IWAD holds. A new map's
// starter room uses them, and so does an edit that has to make up a wall or a
// sector in a map with none to copy. Heretic and Strife keep Doom's map format
// with other texture sets, which the format cannot tell apart: give such a
// map its own names (LevelMapCreateRequest's textures).
struct LevelMapDoomDefaultTextures {
	QString wall;
	QString floor;
	QString ceiling;
};
LevelMapDoomDefaultTextures levelMapDoomDefaultTextures(LevelMapDoomFormat format);

// A Doom or Hexen starter room takes levelMapDoomDefaultTextures() for each
// texture the request leaves empty.
bool createLevelMap(const LevelMapCreateRequest& request, LevelMapDocument* document, QString* error = nullptr);

struct LevelDocumentSaveRequest {
	QString path;
	bool dryRun = false;
	bool overwrite = false;
	bool keepBackup = true;
	// Empty selects <destination folder>/.slopstudio/map-backups.
	QString backupDirectory;
	// How to write the scene; empty keeps the document's. A save that writes
	// carries the choice on to the document (adoptLevelDocumentSave).
	std::optional<LevelSceneStorage> sceneStorage;
	std::function<bool()> isCancelled;
};

// Serializes an immutable snapshot, checks source conflicts, backs up replaced
// content, and commits atomically. No source or session state changes on failure.
LevelMapSaveReport writeLevelDocument(const LevelMapDocument& document, const LevelDocumentSaveRequest& request);
// Publishes map text that is not a whole document, such as Export Selection as
// Map's, with the same backup, conflict and atomic-commit rules. Refuses to
// write over `protectedPath`, the open map's own file. `request.sceneStorage`
// is not used.
LevelMapSaveReport writeLevelMapBytes(const QByteArray& bytes, const LevelDocumentSaveRequest& request, const QString& protectedPath = {});
void adoptLevelDocumentSave(LevelMapDocument* document, const LevelMapSaveReport& report);

struct LevelMapRecovery {
	QString path;
	QString sourcePath;
	QString mapName;
	QString engineFamily;
	QString format;
	QDateTime writtenUtc;
	quint64 revision = 0;
	qint64 payloadBytes = 0;
	QByteArray contentHash;
	QByteArray sourceContentHash;
	bool doomGeometryChanged = false;
	QString error;
	[[nodiscard]] bool isValid() const { return error.isEmpty() && !path.isEmpty() && payloadBytes > 0; }
};

// One self-contained, versioned record: bounded JSON metadata plus map bytes.
// The UUID is caller-owned so separate documents/instances cannot overwrite one
// another. A record never writes to its stored source path while being restored.
QString writeLevelMapRecovery(const LevelMapDocument& document, const QString& directory, const QString& id, QString* error = nullptr,
							  std::function<bool()> isCancelled = {});
LevelMapRecovery inspectLevelMapRecovery(const QString& path);
QVector<LevelMapRecovery> listLevelMapRecoveries(const QString& directory);
bool restoreLevelMapRecovery(const QString& path, LevelMapDocument* document, QString* error = nullptr);
bool removeLevelMapRecovery(const QString& directory, const QString& id, QString* error = nullptr);

} // namespace slopstudio
