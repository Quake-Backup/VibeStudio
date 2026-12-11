#pragma once

#include "core/ai_connectors.h"
#include "core/compiler_registry.h"
#include "core/game_installation.h"
#include "core/level_clipper.h"
#include "core/model_editor_controls.h"
#include "core/operation_state.h"

#include <QByteArray>
#include <QDateTime>
#include <QJsonObject>
#include <QSettings>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVector>

#include <memory>
#include <array>

namespace slopstudio {

struct PackageDraftSaveLimits;
struct PackageCopyLimits;
struct LevelViewLinks;
struct LevelEditorControls;
struct LevelPlanPanes;
struct LevelRoomPreferences;
struct LevelCsgToolPreferences;
struct GameLaunchProfile;
struct BuildProgramTrustRecord;

// The build a project ran last (Run Last Build): a build pipeline, run with
// or without a launch, or a compiler profile run from Levels on the open map.
struct StudioBuildRunRecord {
	// "pipeline" or "profile".
	QString kind;
	QString id;
	bool launch = false;
	QString inputPath;
	QDateTime timeUtc;

	[[nodiscard]] bool isValid() const { return (kind == QLatin1String("pipeline") || kind == QLatin1String("profile")) && !id.trimmed().isEmpty(); }
};

enum class StudioTheme {
	System,
	Dark,
	Light,
	HighContrastDark,
	HighContrastLight,
};

enum class UiDensity {
	Comfortable,
	Standard,
	Compact,
};

enum class SetupStep {
	WelcomeAccess,
	WorkspaceProfile,
	ProjectsPackages,
	GameInstallations,
	Toolchains,
	AiAutomation,
	CliIntegration,
	ReviewFinish,
};

// Which colour differences state colours can rely on. Every state also has a
// glyph, hatch, or word, so colour is never the only cue in any of these.
enum class ColorVision {
	Typical,
	RedGreen,    // protanopia and deuteranopia: no red against green
	BlueYellow,  // tritanopia: no blue against green or yellow
	Monochrome,  // achromatopsia: lightness only
};

// How long a timed status bar message stays.
enum class MessageDuration {
	Standard,
	Longer,         // three times as long
	UntilReplaced,  // until the next message
};

struct AccessibilityPreferences {
	// A target id from core/localization, or "system" to follow the
	// operating system's language (the default).
	QString localeName = QStringLiteral("system");
	// How numbers, dates, and sizes are written: "system" (the operating
	// system's regional settings, the default), "language" (the interface
	// language's conventions), or a BCP 47 locale such as "en-GB".
	QString formatLocaleName = QStringLiteral("system");
	int textScalePercent = 100;
	StudioTheme theme = StudioTheme::Dark;
	UiDensity density = UiDensity::Standard;
	bool reducedMotion = false;
	// Vision.
	ColorVision colorVision = ColorVision::Typical;
	bool reducedSaturation = false;
	bool thickFocusIndicator = false;
	bool thickTextCursor = false;
	bool steadyTextCursor = false;
	// The interface typeface; empty keeps the system's.
	QString uiFontFamily;
	bool wideTextSpacing = false;
	// Timing and alerts.
	MessageDuration messageDuration = MessageDuration::Standard;
	bool visualAlerts = true;
	// Short tones for task results: rising when one finishes, level for a
	// warning or a cancellation, falling for a failure.
	bool soundCues = false;
	int soundCueVolume = 60;  // 0 to 100
	// Screen readers and speech.
	bool screenReaderAnnouncements = true;
	bool textToSpeechEnabled = false;
	// Which events are read aloud: "task-results", "task-problems",
	// "status-messages".
	QStringList speechEvents = {QStringLiteral("task-results"), QStringLiteral("task-problems")};
	// A voice id from the speech engine; empty is its default voice.
	QString speechVoice;
	int speechRate = 0;    // -10 to 10
	int speechPitch = 0;   // -10 to 10
	int speechVolume = 100;  // 0 to 100
};

struct SetupProgress {
	SetupStep currentStep = SetupStep::WelcomeAccess;
	bool started = false;
	bool skipped = false;
	bool completed = false;
	QDateTime lastUpdatedUtc;
};

struct SetupSummary {
	QString status;
	QString currentStepId;
	QString currentStepName;
	QString currentStepDescription;
	QString nextAction;
	QStringList completedItems;
	QStringList pendingItems;
	QStringList warnings;
};

struct RecentProject {
	QString path;
	QString displayName;
	QDateTime lastOpenedUtc;
	bool exists = false;
};

// A persisted activity task. The log is stored as a bounded tail: if it did not
// fit, `logTruncated` is set and `droppedLogEntryCount` says how many older
// entries were dropped, so "task history" never silently pretends to be whole.
struct RecentActivityTask {
	QString id;
	QString title;
	QString detail;
	QString source;
	OperationState state = OperationState::Idle;
	OperationProgress progress;
	QString resultSummary;
	QStringList warnings;
	QVector<OperationLogEntry> log;
	QVector<OperationStateTransition> transitions;
	bool cancellable = false;
	bool logTruncated = false;
	int droppedLogEntryCount = 0;
	QDateTime createdUtc;
	QDateTime updatedUtc;
	QDateTime finishedUtc;
	qint64 durationMs = 0;
};

// What was open when the studio last closed: the package, the map (and which
// map, for a WAD), and the code editor's tabs with the one in front.
struct StudioSession {
	QString packagePath;
	QString mapPath;
	QString mapName;
	QStringList codeFiles;
	QString currentCodeFile;
	// Where each code tab's caret, selection and view were, the language
	// chosen for it (a studioLanguageId, empty to follow the file name) and
	// the encoding chosen with Reopen with Encoding (a textEncodingName such
	// as "CP437", empty when the encoding was detected).
	struct CodeView {
		QString path;
		int anchor = 0;
		int position = 0;
		int scroll = 0;
		int horizontalScroll = 0;
		QString language;
		QString encoding;
		// The editor group the tab is in: 0 the first, 1 the second of a split
		// Code page. A file open in both groups has a view in each.
		int group = 0;
		friend bool operator==(const CodeView&, const CodeView&) = default;
	};
	// Each group's tabs in order, as views. codeFiles lists every open file
	// (the first group's, then those only the second holds), so a build that
	// knows one group still reopens them all.
	QVector<CodeView> codeViews;
	// A split Code page: the second group's file in front, and the group that
	// had the focus (0 or 1). currentCodeFile is the first group's.
	QString currentSecondCodeFile;
	int activeCodeGroup = 0;
	[[nodiscard]] bool codeSplit() const
	{
		for (const CodeView& view : codeViews) {
			if (view.group == 1) {
				return true;
			}
		}
		return false;
	}
	// The process of the studio that recorded it, so a second studio started
	// while the first runs can tell the session is not its own.
	qint64 ownerProcessId = 0;
	// When that process started (ms since the epoch, UTC; 0 when unknown):
	// a process id is reused once its process ends, so the id alone can name
	// an unrelated program.
	qint64 ownerProcessStartedMs = 0;

	[[nodiscard]] bool isEmpty() const;
	// The same documents open, the views aside: a caret that moved is no
	// reason to write the record again.
	friend bool operator==(const StudioSession& left, const StudioSession& right)
	{
		// Which group each file is in counts; where its caret is does not.
		const auto groups = [](const StudioSession& session) {
			QStringList second;
			for (const CodeView& view : session.codeViews) {
				if (view.group != 0) {
					second << view.path;
				}
			}
			return second;
		};
		return left.packagePath == right.packagePath && left.mapPath == right.mapPath && left.mapName == right.mapName
			&& left.codeFiles == right.codeFiles && left.currentCodeFile == right.currentCodeFile
			&& left.currentSecondCodeFile == right.currentSecondCodeFile && left.activeCodeGroup == right.activeCodeGroup
			&& groups(left) == groups(right) && left.ownerProcessId == right.ownerProcessId && left.ownerProcessStartedMs == right.ownerProcessStartedMs;
	}
};

class StudioSettings final {
public:
	// Schema history:
	//   1  initial layout
	//   2  normalised theme/density/locale ids, dropped unused v1 keys,
	//      richer recent-activity records
	static constexpr int kSchemaVersion = 2;
	static constexpr int kMaximumRecentProjects = 12;
	static constexpr int kMaximumRecentActivityTasks = 24;
	static constexpr int kMaximumRecentFiles = 10;
	static constexpr int kMaximumRecentCommands = 6;
	static constexpr int kMaximumGameInstallationProfiles = 32;
	static constexpr int kMaximumCompilerToolPathOverrides = 32;
	static constexpr int kMinimumTextScalePercent = 100;
	static constexpr int kMaximumTextScalePercent = 200;
	// Bounds for the persisted tail of a task log.
	static constexpr int kMaximumActivityLogEntries = 400;
	static constexpr int kMaximumActivityLogBytes = 64 * 1024;
	static constexpr int kMaximumActivityTransitions = 64;

	// Inspection reads existing values without creating or migrating a store.
	enum class AccessMode { ReadWrite, ReadOnly };
	explicit StudioSettings(AccessMode access = AccessMode::ReadWrite);
	explicit StudioSettings(const QString& filePath, AccessMode access = AccessMode::ReadWrite);
	~StudioSettings();

	StudioSettings(const StudioSettings&) = delete;
	StudioSettings& operator=(const StudioSettings&) = delete;

	// Store selection precedence, highest first:
	//   1. the explicit StudioSettings(filePath) INI constructor
	//   2. the process-wide override file path (also an INI file), set by the
	//      CLI's --settings-file flag and by tests
	//   3. the platform default store (registry/plist/ini) for the running
	//      organization and application name
	// The override is a plain process-global: set it once during start-up,
	// before any StudioSettings instance is constructed.
	static void setOverrideFilePath(const QString& filePath);
	static QString overrideFilePath();

	QString storageLocation() const;
	QSettings::Status status() const;
	// Number of writes that were refused because the store is read-only. A caller
	// that reports success on a refused write would be lying to the user, so
	// mutating commands check this.
	int discardedWriteCount() const;
	void sync();

	// The schema version stored in the file. After a successful migration this
	// equals kSchemaVersion; for a store written by a newer build it is that
	// newer number and the instance is read-only.
	int schemaVersion() const;
	// True when the store was written by a newer build than this binary. The
	// store is then never rewritten, because its unknown keys cannot be
	// migrated backwards safely.
	bool storedSchemaIsNewer() const;
	bool isReadOnly() const;
	// Human-readable notes about what ensureSchema() did (or refused to do).
	QStringList migrationNotes() const;

	// The remembered projects, newest first, each checked on disk (`exists`).
	QVector<RecentProject> recentProjects() const;
	// The same list without touching the disk: `exists` is left false. For
	// counts and summaries, which must not wait on a folder on an offline
	// network share.
	QVector<RecentProject> recentProjectsUnchecked() const;
	QString currentProjectPath() const;
	void setCurrentProjectPath(const QString& path);
	// Active auto-saved managed workspace id (empty when none or using a loose project folder).
	QString activeManagedWorkspaceId() const;
	void setActiveManagedWorkspaceId(const QString& workspaceId);
	void recordRecentProject(const QString& path, const QString& displayName = QString(), const QDateTime& openedUtc = QDateTime::currentDateTimeUtc());
	void removeRecentProject(const QString& path);
	void clearRecentProjects();
	// Recently opened documents of one kind ("package", "map", "code"), newest
	// first and at most kMaximumRecentFiles per kind. Paths are stored as given
	// after cleaning; ones that no longer exist are left for the reader to
	// skip, so a removable drive coming back restores them.
	QStringList recentFiles(const QString& kind) const;
	void recordRecentFile(const QString& kind, const QString& path);
	void removeRecentFile(const QString& kind, const QString& path);
	void clearRecentFiles();
	QVector<RecentActivityTask> recentActivityTasks() const;
	void recordRecentActivityTask(const RecentActivityTask& task);
	// Records several tasks with one read and one write of the history. They
	// are merged oldest first: the last one ends at the head of the list, and
	// a task already stored under the same id is replaced.
	void recordRecentActivityTasks(const QVector<RecentActivityTask>& tasks);
	void clearRecentActivityTasks();

	QVector<GameInstallationProfile> gameInstallations() const;
	void upsertGameInstallation(GameInstallationProfile profile);
	void removeGameInstallation(const QString& id);
	void clearGameInstallations();
	QString selectedGameInstallationId() const;
	void setSelectedGameInstallation(const QString& id);
	// The game folder the Build page last launched an installation into: a
	// mod's folder, or empty for the base game.
	QString launchGameDirectory(const QString& installationId) const;
	void setLaunchGameDirectory(const QString& installationId, const QString& folder);
	// Build and launch memory (studio_settings_build.cpp): the extra engine
	// arguments every launch of an installation adds, as typed; the user's own
	// launch profiles (core/build_pipeline.h); the build a project ran last
	// (an empty path is "no project"); and the compiler profile last run from
	// Levels for a game ("quake", "quake2", "quake3" or "doom").
	QString launchExtraArguments(const QString& installationId) const;
	void setLaunchExtraArguments(const QString& installationId, const QString& arguments);
	QVector<GameLaunchProfile> userGameLaunchProfiles() const;
	void setUserGameLaunchProfiles(const QVector<GameLaunchProfile>& profiles);
	StudioBuildRunRecord lastBuildRun(const QString& projectPath) const;
	void setLastBuildRun(const QString& projectPath, const StudioBuildRunRecord& record);
	QString levelCompilerProfile(const QString& gameKey) const;
	void setLevelCompilerProfile(const QString& gameKey, const QString& profileId);
	// Programs from a project or a saved run the user has trusted, per project
	// or map folder (core/build_program_trust.h). Kept here, never in the
	// project.
	QVector<BuildProgramTrustRecord> trustedBuildPrograms() const;
	void setTrustedBuildPrograms(const QVector<BuildProgramTrustRecord>& records);
	// Commands last run from the command palette, newest first, at most
	// kMaximumRecentCommands.
	QStringList recentCommands() const;
	void recordRecentCommand(const QString& commandId);
	// The queries typed into one filter (by filter id), most recent first,
	// each once whatever its case, at most twelve.
	QStringList recentFilterQueries(const QString& filterId) const;
	void recordFilterQuery(const QString& filterId, const QString& query);

	AccessibilityPreferences accessibilityPreferences() const;
	void setAccessibilityPreferences(const AccessibilityPreferences& preferences);
	void setLocaleName(const QString& localeName);
	void setTextScalePercent(int textScalePercent);
	void setTheme(StudioTheme theme);
	void setDensity(UiDensity density);
	void setReducedMotion(bool reducedMotion);
	void setTextToSpeechEnabled(bool enabled);
	QString selectedEditorProfileId() const;
	void setSelectedEditorProfileId(const QString& id);
	QJsonObject editorGestureOverrides(const QString& profile, QString* error = nullptr) const;
	LevelEditorControls effectiveLevelEditorControls(const QString& profile, QString* error = nullptr) const;
	bool setEditorGestureOverrides(const QString& profile, const QJsonObject& overrides, QString* error = nullptr);
	// Modeller: the controls profile, its overrides and the sidebar state per
	// profile family (studio_settings_modeller.cpp). An unset profile follows
	// the level editor's: Blender Style there starts the modeller as Blender.
	QString modelEditorProfileId() const;
	void setModelEditorProfileId(const QString& id);
	QJsonObject modelEditorControlOverrides(const QString& profile) const;
	bool setModelEditorControlOverrides(const QString& profile, const QJsonObject& overrides, QString* error = nullptr);
	ModelEditorControls effectiveModelEditorControls(const QString& profile, QStringList* warnings = nullptr) const;
	QJsonObject modelSidebarState(const QString& family) const;
	void setModelSidebarState(const QString& family, const QJsonObject& state);
	QVector<CompilerToolPathOverride> compilerToolPathOverrides() const;
	void upsertCompilerToolPathOverride(const CompilerToolPathOverride& override);
	void removeCompilerToolPathOverride(const QString& toolId);
	void clearCompilerToolPathOverrides();
	AiAutomationPreferences aiAutomationPreferences() const;
	void setAiAutomationPreferences(const AiAutomationPreferences& preferences);
	// Sending project context off this machine is agreed once per project and
	// destination (such as "claude@api.anthropic.com"), after the user has
	// seen what goes. An empty project path stands for work outside a project.
	bool aiContextConsentGiven(const QString& projectPath, const QString& destination) const;
	void setAiContextConsentGiven(const QString& projectPath, const QString& destination, bool given);
	void clearAiContextConsent();

	SetupProgress setupProgress() const;
	SetupSummary setupSummary() const;
	void startOrResumeSetup(SetupStep step);
	void advanceSetup();
	void skipSetup();
	void completeSetup();
	void resetSetup();

	int selectedMode() const;
	void setSelectedMode(int modeIndex);

	// Whether the studio reopens the previous session at start; on unless the
	// user turns it off.
	bool restoreSession() const;
	void setRestoreSession(bool enabled);
	StudioSession lastSession() const;
	void setLastSession(const StudioSession& session);
	// Whether a crash leaves a report on this machine for the next start to
	// offer; on unless the user turns it off. Reports are never sent anywhere.
	bool crashReports() const;
	void setCrashReports(bool enabled);
	// The 3D renderer: "automatic" (the default), "opengl" or "vulkan", as
	// core/render_device.h spells them; anything else reads back as
	// "automatic". SLOPSTUDIO_RENDER_BACKEND and the CLI's --renderer
	// override it for one run without changing it.
	QString renderBackendPreference() const;
	void setRenderBackendPreference(const QString& id);
	// Local, asynchronous checkpoints of modified maps; separate from crash logs.
	bool levelRecoveryEnabled() const;
	// "profile" follows the interaction profile; other values are
	// levelViewLayoutId() identifiers. Layout and interaction are independent.
	QString levelViewLayoutPreference() const;
	bool setLevelViewLayoutPreference(const QString& id);
	// The plan panes the three-plan layouts show (core/level_editor_controls.h),
	// saved as levelPlanPanesId(); every pane when unset or unreadable. False
	// when the panes are refused (none shown) or the store is read-only.
	LevelPlanPanes levelPlanPanes() const;
	bool setLevelPlanPanes(const LevelPlanPanes& panes);
	LevelViewLinks levelViewLinks() const;
	bool setLevelViewLinks(const LevelViewLinks& links);
	bool levelTextureLock() const;
	void setLevelTextureLock(bool enabled);
	bool levelComponentUvLock() const;
	LevelClipperPreferences levelClipperPreferences() const;
	bool setLevelClipperPreferences(const LevelClipperPreferences& preferences);
	// Make Room's caulk and open-face options (core/level_hollow.h).
	LevelRoomPreferences levelRoomPreferences() const;
	bool setLevelRoomPreferences(const LevelRoomPreferences& preferences);
	// The CSG Tool's thickness, face policy, caulk and keep-inner options.
	LevelCsgToolPreferences levelCsgToolPreferences() const;
	bool setLevelCsgToolPreferences(const LevelCsgToolPreferences& preferences);
	void setLevelComponentUvLock(bool enabled);
	// With component UV lock on: fit three corners where an exact lock cannot
	// hold, instead of refusing the edit. On by default, as Radiant and
	// TrenchBroom never refuse.
	bool levelComponentUvFit() const;
	void setLevelComponentUvFit(bool enabled);
	std::array<double,3> levelComponentTransformSteps() const;
	bool setLevelComponentTransformSteps(const std::array<double,3>& steps);
	bool levelTextureScaleLock() const;
	void setLevelTextureScaleLock(bool enabled);
	bool levelAllowValve220() const;
	void setLevelAllowValve220(bool enabled);
	// The colour Set Entity Colour last wrote, each channel 0-1; white until
	// one is chosen. It seeds the picker when the entity has no colour yet.
	std::array<double,3> levelEntityColour() const;
	void setLevelEntityColour(const std::array<double,3>& unit);
	void setLevelRecoveryEnabled(bool enabled);
	bool codeRecoveryEnabled() const;
	void setCodeRecoveryEnabled(bool enabled);
	// Inert local-tool preferences; opening a project never launches a server.
	QJsonObject languageServerPreferences() const;
	void setLanguageServerPreferences(const QJsonObject& preferences);
	// The language-server profiles one project keeps (code/languageServerProjects,
	// one JSON object keyed by the project's normalized root): {"profiles": [...],
	// "current": n}, each profile as languageServerPreferences() holds one, plus
	// "automatic": {program, sha256} once Connect automatically is approved. Empty
	// for a project with none, which shows languageServerPreferences(). Kept in
	// the user's settings rather than the project manifest: program paths belong
	// to this machine, and an approval to start a program is this user's trust in
	// that exact file, never something a shared project may carry. An object
	// without profiles forgets the project; the 64 most recently written are kept.
	QJsonObject projectLanguageServers(const QString& projectPath) const;
	void setProjectLanguageServers(const QString& projectPath, const QJsonObject& servers);
	bool audioRecoveryEnabled() const;
	void setAudioRecoveryEnabled(bool enabled);
	bool audioRecoveryNotifyAtStartup() const;
	void setAudioRecoveryNotifyAtStartup(bool enabled);
	// Mesh tools refuse edits that make faces cross (model/refuseIntersections).
	bool modelRefuseIntersections() const;
	void setModelRefuseIntersections(bool refuse);
	// Offer mesh and assembly recovery copies at startup (on by default).
	bool modelRecoveryNotifyAtStartup() const;
	void setModelRecoveryNotifyAtStartup(bool enabled);
	bool modelRecoveryEnabled() const;
	void setModelRecoveryEnabled(bool enabled);
	// The memory Mesh Editor undo history may keep beyond the current model
	// (model/historyBudgetMiB), 16-4096 MiB, 64 by default.
	int modelHistoryBudgetMiB() const;
	void setModelHistoryBudgetMiB(int mib);
	// Whether a skin saved in Textures after Edit Skin… is applied to the
	// model at once (model/skinRoundTripAutoApply) rather than offered; off
	// by default.
	bool modelSkinAutoApply() const;
	void setModelSkinAutoApply(bool enabled);
	QStringList packagePublicationDirectories() const;
	void rememberPackagePublicationDirectory(const QString& path);
	bool packageRecoveryEnabled() const;
	void setPackageRecoveryEnabled(bool enabled);
	int packageRecoveryIntervalSeconds() const;
	void setPackageRecoveryIntervalSeconds(int seconds);
	int packageRecoveryMaximumMiB() const;
	void setPackageRecoveryMaximumMiB(int mib);
	int packageRecoveryMaximumCopies() const;
	void setPackageRecoveryMaximumCopies(int copies);
	int packageImportMaximumMiB() const;
	void setPackageImportMaximumMiB(int mib);
	int packageImportMaximumFiles() const;
	void setPackageImportMaximumFiles(int files);
	int packageDraftMaximumMiB() const;
	void setPackageDraftMaximumMiB(int mib);
	int packageDraftMaximumFiles() const;
	void setPackageDraftMaximumFiles(int files);
	PackageDraftSaveLimits packageDraftSaveLimits() const;
	PackageCopyLimits packageCopyLimits() const;
	void setPackageCopyLimits(const PackageCopyLimits& limits);
	bool textureRecoveryEnabled() const;
	void setTextureRecoveryEnabled(bool enabled);
	int textureRecoveryIntervalSeconds() const;
	void setTextureRecoveryIntervalSeconds(int seconds);
	// The code editor's zoom, in percent of the studio's monospace text size:
	// 100 until the user zooms, and always within 50 to 300.
	int codeZoomPercent() const;
	void setCodeZoomPercent(int percent);
	// Whether the code editor pins the opening lines of the blocks the top of
	// its view is inside; on unless the user turns it off.
	bool codeStickyHeaders() const;
	void setCodeStickyHeaders(bool enabled);
	// Code editor typing aids and view options, each kept as the user last
	// left it: brackets and quotes close themselves (on by default), long
	// lines wrap at the edge of the view (off), and spaces, tabs and line
	// separators show as marks (off).
	bool codeAutoClosePairs() const;
	void setCodeAutoClosePairs(bool enabled);
	bool codeWordWrap() const;
	void setCodeWordWrap(bool enabled);
	bool codeShowWhitespace() const;
	void setCodeShowWhitespace(bool enabled);
	// The in-file find bar's options as flags (1 match case, 2 whole word,
	// 4 regular expression); none by default.
	int codeFindOptions() const;
	void setCodeFindOptions(int options);
	// Keys the user gave commands in place of their defaults, by command id,
	// in portable key-sequence text; an empty list is a command the user left
	// without keys. Setting the map replaces every earlier one.
	QHash<QString, QStringList> userShortcuts() const;
	void setUserShortcuts(const QHash<QString, QStringList>& shortcuts);

	QByteArray shellGeometry() const;
	void setShellGeometry(const QByteArray& geometry);
	QByteArray shellWindowState() const;
	void setShellWindowState(const QByteArray& windowState);
	// Sizes of the studio's main splitter. QMainWindow::saveState() only covers
	// toolbars and dock widgets, so the splitter has to be persisted separately.
	QByteArray shellSplitterState() const;
	void setShellSplitterState(const QByteArray& splitterState);
	// How the mode rail spends its width: "automatic" (icons, opening over
	// the page on hover or focus; the default), "expanded" (labels pinned
	// open), or "compact" (icons only).
	QString shellModeRailBehaviour() const;
	void setShellModeRailBehaviour(const QString& behaviour);
	// Saved sizes for one named work-surface splitter, so each page keeps the
	// panel widths the user chose. Keys are stable object names such as
	// "levelsWorkbench"; unknown keys read back empty.
	QByteArray shellLayoutState(const QString& key) const;
	void setShellLayoutState(const QString& key, const QByteArray& state);

private:
	void ensureSchema();
	void runMigrations(int storedVersion);
	void writeValue(const QString& key, const QVariant& value);
	void removeKey(const QString& key);
	void writeRecentProjects(const QVector<RecentProject>& projects);
	void writeRecentActivityTasks(const QVector<RecentActivityTask>& tasks);
	static RecentActivityTask normalizedRecentActivityTask(const RecentActivityTask& task);
	void writeGameInstallations(const QVector<GameInstallationProfile>& profiles);
	void writeCompilerToolPathOverrides(const QVector<CompilerToolPathOverride>& overrides);

	std::unique_ptr<QSettings> m_settings;
	QStringList m_migrationNotes;
	bool m_storedSchemaIsNewer = false;
	bool m_readOnly = false;
	int m_discardedWrites = 0;
};


// Bridges the in-memory task model to the persisted history record, keeping the
// log/transition tails inside the documented bounds. Without `withLog` the
// record leaves the log and transitions out (counting the log as dropped)
// and copies none of it.
RecentActivityTask recentActivityTaskFromOperationTask(const OperationTask& task, bool withLog = true);

QString normalizedProjectPath(const QString& path);
QString recentProjectDisplayName(const QString& path, const QString& preferredName = QString());
QStringList supportedLocaleNames();
QString normalizedLocaleName(const QString& localeName);
QString themeId(StudioTheme theme);
QString themeDisplayName(StudioTheme theme);
StudioTheme themeFromId(const QString& id);
QStringList themeIds();
QString densityId(UiDensity density);
QString densityDisplayName(UiDensity density);
UiDensity densityFromId(const QString& id);
QStringList densityIds();
QString colorVisionId(ColorVision vision);
ColorVision colorVisionFromId(const QString& id);
QStringList colorVisionIds();
QString messageDurationId(MessageDuration duration);
MessageDuration messageDurationFromId(const QString& id);
QStringList messageDurationIds();
// The events speech can follow, in the order Settings lists them.
QStringList speechEventIds();
// Known event ids only, each once, in speechEventIds() order.
QStringList normalizedSpeechEvents(const QStringList& events);
// The preference's value, or "system", spelled the way it is stored.
QString normalizedFormatLocaleName(const QString& formatLocaleName);
int normalizedTextScalePercent(int textScalePercent);
QString setupStepId(SetupStep step);
QString setupStepDisplayName(SetupStep step);
QString setupStepDescription(SetupStep step);
SetupStep setupStepFromId(const QString& id);
QVector<SetupStep> setupSteps();

} // namespace slopstudio
