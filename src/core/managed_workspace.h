#pragma once

// Isolated, auto-saved SlopStudio workspaces stored in user data.
//
// A managed workspace gives a creator one self-contained place to author maps,
// textures, models, sounds, shaders and scripts for a specific game
// installation (inheriting its game pack and optional mod packs), while
// keeping progress, workspace-scoped studio settings, open tabs, Git-like
// save points (content-addressed snapshots), third-party credits/licences, and
// packaged releases neatly organized and ready to ship.
//
// Directory layout under `<workspacesRoot>/<id>/`:
//   workspace.json      metadata, target installation, game/mod packs,
//                       standalone flag, workspace settings, and saved tabs
//   content/            game-layout files (maps/, textures/, sound/, models/,
//                       scripts/, ...) plus synced `.slopstudio/project.json`
//   attributions.json   per-file licensing & credits ledger
//   CREDITS.txt         maintained human-readable credits & licence summary
//   .snapshots/         content-addressed SHA-256 object store & save points
//   releases/           packaged release outputs (kept outside content/)

#include "core/game_installation.h"
#include "core/project_manifest.h"

#include <QDateTime>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace slopstudio {

// Which assets appear in the level editor and asset browsers when a workspace
// is active.
enum class WorkspaceAssetScope {
	WorkspaceOnly,
	WorkspaceAndGame,
	GameOnly,
};

QString workspaceAssetScopeId(WorkspaceAssetScope scope);
WorkspaceAssetScope workspaceAssetScopeFromId(const QString& id, bool* ok = nullptr);
QString workspaceAssetScopeDisplayName(WorkspaceAssetScope scope);

// Licensing & attribution review state for a file inside a workspace.
enum class WorkspaceAttributionStatus {
	Original,
	NeedsReview,
	Verified,
};

QString workspaceAttributionStatusId(WorkspaceAttributionStatus status);
WorkspaceAttributionStatus workspaceAttributionStatusFromId(const QString& id, bool* ok = nullptr);
QString workspaceAttributionStatusDisplayName(WorkspaceAttributionStatus status);

struct WorkspaceAttributionEntry {
	QString virtualPath;
	WorkspaceAttributionStatus status = WorkspaceAttributionStatus::NeedsReview;
	// "authored", "incorporated", "generated"
	QString origin = QStringLiteral("incorporated");
	// Short origin hint (e.g. source pack folder or filename, never an
	// exposed local user directory in generated CREDITS.txt).
	QString sourceName;
	QString author;
	QString license;
	QString sourceUrl;
	QString notes;
	QDateTime addedUtc;
	QDateTime reviewedUtc;
};

struct WorkspaceAttributionLedger {
	static constexpr int kFormatVersion = 1;

	QVector<WorkspaceAttributionEntry> entries;

	[[nodiscard]] const WorkspaceAttributionEntry* find(const QString& virtualPath) const;
	[[nodiscard]] WorkspaceAttributionEntry* find(const QString& virtualPath);
	[[nodiscard]] int needsReviewCount() const;
	[[nodiscard]] int verifiedCount() const;
	[[nodiscard]] int originalCount() const;
	[[nodiscard]] QVector<WorkspaceAttributionEntry> pendingEntries() const;
};

// Workspace-scoped SlopStudio preferences saved and restored per workspace.
struct WorkspaceStudioSettings {
	QString editorProfileId;
	QString paletteId;
	QString compilerProfileId;
	QString levelViewLayout;
	double levelGridSize = 0.0;
	bool levelGridSnapSet = false;
	bool levelGridSnap = true;
	bool levelTextureLockSet = false;
	bool levelTextureLock = false;
	bool levelTextureScaleLockSet = false;
	bool levelTextureScaleLock = false;
	WorkspaceAssetScope levelAssetScope = WorkspaceAssetScope::WorkspaceAndGame;
	bool aiFreeModeSet = false;
	bool aiFreeMode = false;
};

// Resumable open tabs, selection state and active surface for a workspace.
struct WorkspaceSessionState {
	QString activeModule = QStringLiteral("workspace");
	QString mapPath;
	QString mapName;
	QStringList codeFiles;
	QString currentCodeFile;
	QStringList secondCodeFiles;
	QString currentSecondCodeFile;
	int activeCodeGroup = 0;
	QStringList modelSources;
	QStringList textureSources;
	QStringList audioSources;
	QJsonObject assetSelections;
	QStringList recentTextures;
};

struct ManagedWorkspace {
	static constexpr int kFormatVersion = 1;

	QString id;
	QString name;
	QString description;
	QString installationId;
	QString gameKey;
	QString gamePackId;
	QStringList modPackIds;
	// Mod folders or archives selected from the linked game installation (read-only).
	QStringList selectedMods;
	QString modDirectory;
	bool standalone = false;
	QString headSnapshotId;
	WorkspaceStudioSettings settings;
	WorkspaceSessionState session;
	QDateTime createdUtc;
	QDateTime updatedUtc;
	QDateTime lastOpenedUtc;

	// Derived filesystem paths populated on load/create (not serialized).
	QString rootPath;
	QString contentPath;
	QString snapshotsPath;
	QString releasesPath;
};

struct WorkspaceSnapshotFile {
	QString virtualPath;
	QString sha256;
	qint64 sizeBytes = 0;
};

struct WorkspaceSnapshot {
	QString id;
	QString parentId;
	QString message;
	QString tag;
	QDateTime createdUtc;
	bool automatic = false;
	QVector<WorkspaceSnapshotFile> files;
	QString attributionsSha256;
	WorkspaceSessionState session;
	int addedCount = 0;
	int modifiedCount = 0;
	int removedCount = 0;
	qint64 totalBytes = 0;
};

struct WorkspaceFileChange {
	QString virtualPath;
	// "added", "modified", or "removed"
	QString kind;
	qint64 previousBytes = 0;
	qint64 currentBytes = 0;
};

struct WorkspaceWorkingDiff {
	QString baseSnapshotId;
	QVector<WorkspaceFileChange> changes;
	int unchangedCount = 0;
	int totalFileCount = 0;
	qint64 totalBytes = 0;

	[[nodiscard]] bool isDirty() const { return !changes.isEmpty(); }
	[[nodiscard]] int addedCount() const;
	[[nodiscard]] int modifiedCount() const;
	[[nodiscard]] int removedCount() const;
};

struct WorkspaceIncorporateOptions {
	// Optional target subfolder inside content/ (e.g. "textures/industrial"
	// or "industrial"). Empty auto-routes by asset type.
	QString targetSubfolder;
	bool overwriteExisting = false;
	WorkspaceAttributionStatus status = WorkspaceAttributionStatus::NeedsReview;
	QString author;
	QString license;
	QString sourceUrl;
	QString notes;
	QString origin = QStringLiteral("incorporated");
};

struct WorkspaceIncorporateItemResult {
	QString sourcePath;
	QString virtualPath;
	QString destinationPath;
	bool copied = false;
	bool skipped = false;
	bool needsAttributionReview = false;
	QString detectedLicenseHint;
	QString error;
};

struct WorkspaceIncorporateResult {
	bool succeeded = false;
	QVector<WorkspaceIncorporateItemResult> items;
	int copiedCount = 0;
	int skippedCount = 0;
	int failedCount = 0;
	QString error;
};

struct WorkspaceCreateRequest {
	QString name;
	QString description;
	QString installationId;
	QString gameKey;
	QString gamePackId;
	QStringList modPackIds;
	QStringList selectedMods;
	QString modDirectory;
	bool standalone = false;
	QString importFromFolder;
	bool createInitialSavePoint = true;
};

struct WorkspaceContentEntry {
	QString virtualPath;
	QString absolutePath;
	// "map", "texture", "model", "sound", "script", "prefab", "other"
	QString category;
	qint64 sizeBytes = 0;
	QDateTime modifiedUtc;
	WorkspaceAttributionStatus attributionStatus = WorkspaceAttributionStatus::Original;
	QString attributionAuthor;
	QString attributionLicense;
	QString attributionNotes;
	bool hasExplicitAttribution = false;
};

// Storage & discovery
QString managedWorkspacesDirectory();
QString managedWorkspacePath(const QString& workspaceId);
QString gamePackIdForGameKey(const QString& gameKey);
QStringList commonWorkspaceLicensePresets();

// Lifecycle CRUD
bool createManagedWorkspace(const WorkspaceCreateRequest& request, const GameInstallationProfile* installation,
	ManagedWorkspace* out, QString* error = nullptr);
bool loadManagedWorkspace(const QString& workspaceIdOrPath, ManagedWorkspace* out, QString* error = nullptr);
bool saveManagedWorkspace(const ManagedWorkspace& workspace, QString* error = nullptr);
bool deleteManagedWorkspace(const QString& workspaceIdOrPath, QString* error = nullptr);
bool duplicateManagedWorkspace(const QString& sourceIdOrPath, const QString& newName, ManagedWorkspace* out, QString* error = nullptr);
QVector<ManagedWorkspace> listManagedWorkspaces(QStringList* warnings = nullptr);
bool isManagedWorkspaceContentPath(const QString& path, QString* workspaceIdOut = nullptr, QString* workspaceRootOut = nullptr);
bool syncManagedWorkspaceProjectManifest(const ManagedWorkspace& workspace, const GameInstallationProfile* installation = nullptr,
	QString* error = nullptr);

// Content browsing, incorporation, and removal
QString suggestedWorkspaceDestination(const QString& sourcePath, const QString& targetSubfolder = {}, const QString& gameKey = {});
QString workspaceContentCategory(const QString& virtualPath);
QVector<WorkspaceContentEntry> listManagedWorkspaceContent(const ManagedWorkspace& workspace, QStringList* warnings = nullptr);
WorkspaceIncorporateResult incorporateFilesIntoWorkspace(const ManagedWorkspace& workspace, const QStringList& sourcePaths,
	const WorkspaceIncorporateOptions& options = {});
bool removeWorkspaceContentFiles(const ManagedWorkspace& workspace, const QStringList& virtualPaths, int* removedCount = nullptr,
	QString* error = nullptr);

// Credits & licensing ledger
bool loadWorkspaceAttributions(const ManagedWorkspace& workspace, WorkspaceAttributionLedger* ledger, QString* error = nullptr);
bool saveWorkspaceAttributions(const ManagedWorkspace& workspace, const WorkspaceAttributionLedger& ledger, QString* error = nullptr);
bool updateWorkspaceAttributions(const ManagedWorkspace& workspace, const QStringList& virtualPaths,
	WorkspaceAttributionStatus status, const QString& author, const QString& license, const QString& sourceUrl,
	const QString& notes, QString* error = nullptr);
QString generateWorkspaceCreditsText(const ManagedWorkspace& workspace, const WorkspaceAttributionLedger& ledger);
bool writeWorkspaceCreditsFile(const ManagedWorkspace& workspace, const WorkspaceAttributionLedger& ledger,
	QString* pathOut = nullptr, QString* error = nullptr);

// Git-like versioning / save points
bool loadWorkspaceSnapshots(const ManagedWorkspace& workspace, QVector<WorkspaceSnapshot>* snapshots, QString* error = nullptr);
bool createWorkspaceSavePoint(ManagedWorkspace* workspace, const QString& message, const QString& tag = {},
	bool automatic = false, WorkspaceSnapshot* created = nullptr, QString* error = nullptr);
WorkspaceWorkingDiff computeWorkspaceWorkingDiff(const ManagedWorkspace& workspace, QString* error = nullptr);
QVector<WorkspaceFileChange> diffWorkspaceSnapshots(const WorkspaceSnapshot& from, const WorkspaceSnapshot& to);
bool restoreWorkspaceSavePoint(ManagedWorkspace* workspace, const QString& snapshotId, bool createSafetySavePoint = true,
	WorkspaceSnapshot* safetySnapshot = nullptr, QString* error = nullptr);
bool deleteWorkspaceSavePoint(ManagedWorkspace* workspace, const QString& snapshotId, QString* error = nullptr);

// Path helpers for workspace-relative session references
QString workspaceRelativeOrAbsolutePath(const ManagedWorkspace& workspace, const QString& path);
QString workspaceResolvedSessionPath(const ManagedWorkspace& workspace, const QString& storedPath);

// JSON serializers
QJsonObject managedWorkspaceJson(const ManagedWorkspace& workspace);
QJsonObject workspaceSnapshotJson(const WorkspaceSnapshot& snapshot);
QJsonObject workspaceWorkingDiffJson(const WorkspaceWorkingDiff& diff);
QJsonObject workspaceAttributionLedgerJson(const WorkspaceAttributionLedger& ledger);

} // namespace slopstudio
