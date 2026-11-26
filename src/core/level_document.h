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

struct LevelMapCreateRequest {
	// quake, quake2, quake3, doom, or hexen. Stable CLI/profile identifiers.
	QString game = QStringLiteral("quake3");
	QString name = QStringLiteral("Untitled");
	QString mapName = QStringLiteral("MAP01");
	bool starterRoom = true;
	QString wallTexture;
	QString floorTexture;
	QString ceilingTexture;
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
