#include "app/application_shell.h"

#include "app/audio_editor_dialog.h"
#include "app/audio_session_dialog.h"
#include "app/studio_actions.h"
#include "app/studio_icons.h"
#include "app/studio_layout.h"
#include "app/studio_widgets.h"
#include "app/texture_editor_dialog.h"
#include "app/workspace_dialogs.h"
#include "app/workspace_widgets.h"
#include "core/legacy_names.h"
#include "core/managed_workspace.h"
#include "core/project_manifest.h"
#include "core/workspace_document.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QSignalBlocker>
#include <QStatusBar>
#include <QTabWidget>
#include <QTimer>
#include <QUrl>

#include <algorithm>

namespace slopstudio {

namespace {

QString moduleId(StudioMode mode)
{
	return workspaceModuleIds().value(int(mode), QStringLiteral("workspace"));
}

StudioMode moduleMode(const QString& id)
{
	const int index = workspaceModuleIds().indexOf(id);
	return index < 0 ? StudioMode::Workspace : StudioMode(index);
}

bool samePath(const QString& left, const QString& right)
{
	if (left.isEmpty() || right.isEmpty()) {
		return false;
	}
	const QFileInfo a(left);
	const QFileInfo b(right);
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
	const QString pa = a.exists() ? a.canonicalFilePath() : a.absoluteFilePath();
	const QString pb = b.exists() ? b.canonicalFilePath() : b.absoluteFilePath();
	return pa.compare(pb, Qt::CaseInsensitive) == 0;
#else
	return a.exists() && b.exists() ? a.canonicalFilePath() == b.canonicalFilePath() : a.absoluteFilePath() == b.absoluteFilePath();
#endif
}

QString categoryIconName(const QString& category)
{
	if (category == QLatin1String("map")) {
		return QStringLiteral("map");
	}
	if (category == QLatin1String("texture")) {
		return QStringLiteral("textures");
	}
	if (category == QLatin1String("model")) {
		return QStringLiteral("cube");
	}
	if (category == QLatin1String("sound")) {
		return QStringLiteral("speaker");
	}
	if (category == QLatin1String("script")) {
		return QStringLiteral("code");
	}
	if (category == QLatin1String("prefab")) {
		return QStringLiteral("layers");
	}
	return QStringLiteral("file");
}

QString attributionBadgeState(WorkspaceAttributionStatus status)
{
	switch (status) {
	case WorkspaceAttributionStatus::Original:
		return QStringLiteral("muted");
	case WorkspaceAttributionStatus::NeedsReview:
		return QStringLiteral("warning");
	case WorkspaceAttributionStatus::Verified:
		return QStringLiteral("completed");
	}
	return QStringLiteral("muted");
}

} // namespace

// ---------------------------------------------------------------------------
// Portable .slopworkspace file actions (kept backwards-compatible)
// ---------------------------------------------------------------------------

bool ApplicationShell::saveWorkspaceTo(const QString& path, bool overwrite, QString* error)
{
	const auto session = currentSession();
	WorkspaceDocument document;
	document.projectPath = m_settings.currentProjectPath();
	document.packagePath = session.packagePath;
	document.mapPath = session.mapPath;
	document.mapName = session.mapName;
	document.codeFiles = session.codeFiles;
	document.currentCodeFile = session.currentCodeFile;
	for (const StudioSession::CodeView& view : session.codeViews) {
		if (view.group == 1 && !view.path.isEmpty() && !document.secondCodeFiles.contains(view.path)) {
			document.secondCodeFiles << view.path;
		}
	}
	if (!document.secondCodeFiles.isEmpty()) {
		document.currentSecondCodeFile = document.secondCodeFiles.contains(session.currentSecondCodeFile)
			? session.currentSecondCodeFile : document.secondCodeFiles.first();
		document.activeCodeGroup = session.activeCodeGroup == 1 ? 1 : 0;
	}
	document.activeModule = moduleId(currentMode());
	document.extensions = m_workspaceExtensions;
	document.modelSources = openModelSourcePaths();
	if (!document.packagePath.isEmpty()) {
		for (const auto& item : QVector<QPair<StudioMode, QListWidget*>> {
				 {StudioMode::Textures, m_textureEntries},
				 {StudioMode::Models, m_modelEntries},
				 {StudioMode::Audio, m_audioEntries},
			 }) {
			if (item.second && item.second->currentItem()) {
				const auto selected = item.second->currentItem()->data(Qt::UserRole).toString();
				if (!selected.isEmpty()) {
					document.assetSelections.insert(moduleId(item.first), selected);
				}
			}
		}
	}
	QByteArray expected;
	if (samePath(path, m_workspaceDocumentPath)) {
		expected = m_workspaceRevision;
	} else if (QFileInfo::exists(path)) {
		if (!overwrite) {
			if (error) {
				*error = tr("The workspace exists. Choose another path or explicitly replace it.");
			}
			return false;
		}
		WorkspaceDocument existing;
		if (!readWorkspaceDocument(path, &existing, &expected, error)) {
			return false;
		}
	}
	QByteArray revision;
	if (!writeWorkspaceDocument(path, document, expected, &revision, error)) {
		return false;
	}
	m_workspaceDocumentPath = QFileInfo(path).absoluteFilePath();
	m_workspaceRevision = revision;
	m_settings.recordRecentFile(QStringLiteral("workspace"), m_workspaceDocumentPath);
	m_settings.sync();
	refreshWorkspaceDashboard();
	refreshSurfaceStates();
	scheduleStatusChipRefresh();
	refreshCommandEnablement();
	statusBar()->showMessage(tr("Workspace saved: %1. Unsaved editor content remains in its document and recovery store.")
		.arg(QFileInfo(m_workspaceDocumentPath).fileName()));
	return true;
}

bool ApplicationShell::openWorkspaceFrom(const QString& path, QString* error)
{
	WorkspaceDocument document;
	QByteArray revision;
	if (!readWorkspaceDocument(path, &document, &revision, error)) {
		return false;
	}
	if (m_packageReadRunning || m_packageSaveRunning || m_packageExtractionRunning || m_levelMapLoadRunning) {
		if (error) {
			*error = tr("Wait for the current package or map operation before opening a workspace.");
		}
		return false;
	}
	const bool reviewedPackage = !document.packagePath.isEmpty() && QFileInfo::exists(document.packagePath)
		&& !samePath(packageOpenPath(), document.packagePath);
	if (reviewedPackage && !confirmStagedPackageChangesHandled()) {
		if (error) {
			*error = tr("Workspace opening cancelled; the current package was kept.");
		}
		return false;
	}
	const auto packagePath = packageOpenPath();
	const auto packageRevision = m_packageStaging.revision();
	const bool reviewedMap = !document.mapPath.isEmpty() && QFileInfo::exists(document.mapPath)
		&& (!samePath(m_levelMapDocument.sourcePath, document.mapPath)
			|| (!document.mapName.isEmpty() && m_levelMapDocument.mapName != document.mapName));
	if (reviewedMap && !confirmLevelMapEditsHandled(tr("Save before opening this workspace?"))) {
		if (error) {
			*error = tr("Workspace opening cancelled; the current map was kept.");
		}
		return false;
	}
	const auto mapPath = m_levelMapDocument.sourcePath;
	const auto mapRevision = m_levelMapDocument.revision;
	const auto mapLoad = m_levelMapLoadSerial;
	if (!document.projectPath.isEmpty() && QFileInfo(document.projectPath).isDir()) {
		openProjectPath(document.projectPath);
	}
	StudioSession session;
	session.packagePath = document.packagePath;
	session.mapPath = document.mapPath;
	session.mapName = document.mapName;
	session.codeFiles = document.codeFiles;
	session.currentCodeFile = document.currentCodeFile;
	if (!document.secondCodeFiles.isEmpty()) {
		for (const QString& file : std::as_const(document.codeFiles)) {
			if (!document.secondCodeFiles.contains(file) || file == document.currentCodeFile) {
				StudioSession::CodeView view;
				view.path = file;
				view.group = 0;
				session.codeViews << view;
			}
		}
		for (const QString& file : std::as_const(document.secondCodeFiles)) {
			if (!session.codeFiles.contains(file)) {
				session.codeFiles << file;
			}
			StudioSession::CodeView view;
			view.path = file;
			view.group = 1;
			session.codeViews << view;
		}
		session.currentSecondCodeFile = document.currentSecondCodeFile;
		session.activeCodeGroup = document.activeCodeGroup;
	}
	reopenSession(session,
		[this, reviewedPackage, packagePath, packageRevision] {
			return reviewedPackage && packageOpenPath() == packagePath && m_packageStaging.revision() == packageRevision;
		},
		[this, reviewedMap, mapPath, mapRevision, mapLoad] {
			return reviewedMap && m_levelMapDocument.sourcePath == mapPath && m_levelMapDocument.revision == mapRevision
				&& m_levelMapLoadSerial == mapLoad;
		});
	const auto restoreStatus = statusBar()->currentMessage();
	int unavailableSelections = 0;
	if (samePath(packageOpenPath(), document.packagePath)) {
		const auto& entries = packageViewArchive().entries();
		for (auto it = document.assetSelections.begin(); it != document.assetSelections.end(); ++it) {
			int matches = 0;
			for (const auto& entry : entries) {
				if (entry.virtualPath.compare(it.value().toString(), Qt::CaseInsensitive) == 0) {
					++matches;
				}
			}
			if (matches != 1 || !showAssetEntry(moduleMode(it.key()), it.value().toString())) {
				++unavailableSelections;
			}
		}
	} else {
		unavailableSelections = document.assetSelections.size();
	}
	for (const auto& source : std::as_const(document.modelSources)) {
		if (QFileInfo(source).isFile()) {
			openModelSourcePath(source);
		}
	}
	setMode(moduleMode(document.activeModule));
	m_workspaceDocumentPath = QFileInfo(path).absoluteFilePath();
	m_workspaceRevision = revision;
	m_workspaceExtensions = document.extensions;
	m_settings.recordRecentFile(QStringLiteral("workspace"), m_workspaceDocumentPath);
	m_settings.sync();
	refreshWorkspaceDashboard();
	refreshSurfaceStates();
	scheduleStatusChipRefresh();
	refreshCommandEnablement();
	const auto missing = workspaceMissingReferences(document);
	QStringList status {tr("Workspace opened: %1.").arg(QFileInfo(path).fileName())};
	if (!restoreStatus.isEmpty() && !session.isEmpty()) {
		status << restoreStatus;
	}
	if (!missing.isEmpty()) {
		status << tr("Missing references: %1.").arg(missing.join(QStringLiteral(", ")));
	}
	if (unavailableSelections) {
		status << tr("Unavailable or ambiguous asset selections: %1.").arg(unavailableSelections);
	}
	statusBar()->showMessage(status.join(QLatin1Char(' ')));
	return true;
}

void ApplicationShell::openWorkspaceFile()
{
	const QString initial = !m_workspaceDocumentPath.isEmpty() ? m_workspaceDocumentPath : projectDialogDirectory();
	const auto path = QFileDialog::getOpenFileName(this, tr("Open Workspace"), initial,
		tr("SlopStudio workspace (*.slopworkspace)") + QStringLiteral(";;") + tr("VibeStudio workspace (*.vibeworkspace)"));
	if (path.isEmpty()) {
		return;
	}
	QString error;
	if (!openWorkspaceFrom(path, &error)) {
		QMessageBox::warning(this, tr("Workspace Open Failed"), error);
	}
}

void ApplicationShell::saveCurrentWorkspaceFile()
{
	if (m_workspaceDocumentPath.isEmpty()) {
		saveWorkspaceFile();
		return;
	}
	QString error;
	if (!saveWorkspaceTo(m_workspaceDocumentPath, false, &error)) {
		QMessageBox::warning(this, tr("Workspace Save Failed"), error);
	}
}

void ApplicationShell::saveWorkspaceFile()
{
	QString initial = m_workspaceDocumentPath;
	if (initial.isEmpty()) {
		const QString dir = projectDialogDirectory();
		const QString projectPath = m_settings.currentProjectPath();
		QString slug = releaseSlug(QFileInfo(projectPath).fileName());
		if (slug.isEmpty()) {
			slug = QStringLiteral("workspace");
		}
		initial = dir.isEmpty() ? (slug + QStringLiteral(".slopworkspace")) : QDir(dir).filePath(slug + QStringLiteral(".slopworkspace"));
	}
	auto path = QFileDialog::getSaveFileName(this, tr("Save Workspace As"), initial, tr("SlopStudio workspace (*.slopworkspace)"));
	if (path.isEmpty()) {
		return;
	}
	if (QFileInfo(path).suffix().isEmpty()) {
		path += QStringLiteral(".slopworkspace");
	}
	QString error;
	if (!saveWorkspaceTo(path, true, &error)) {
		QMessageBox::warning(this, tr("Workspace Save Failed"), error);
	}
}

// ---------------------------------------------------------------------------
// Managed Workspaces (isolated, auto-saved work areas with versioning & credits)
// ---------------------------------------------------------------------------

void ApplicationShell::registerManagedWorkspaceCommands()
{
	if (!m_commands) {
		return;
	}
	const auto add = [this](const QString& id, const QString& label, const QString& tip, const QString& icon,
						 std::function<void()> handler, bool separatorBefore = false) {
		StudioCommandRegistration reg;
		reg.commandId = id;
		reg.group = StudioCommandGroup::File;
		reg.menuSection = tr("Workspaces");
		reg.label = label;
		reg.statusTip = tip;
		reg.iconName = icon;
		reg.separatorBefore = separatorBefore;
		reg.handler = std::move(handler);
		m_commands->registerCommand(reg);
	};

	add(QStringLiteral("workspace.new"), tr("&New Workspace…"),
		tr("Create a new isolated, auto-saved workspace bound to a game installation."), QStringLiteral("plus"),
		[this]() { createManagedWorkspaceFromUi(); }, true);
	add(QStringLiteral("workspace.settings"), tr("Workspace Se&ttings…"),
		tr("Configure the active workspace's installation, game/mod packs, standalone mode, and studio settings."), QStringLiteral("settings"),
		[this]() { editActiveManagedWorkspaceFromUi(); });
	add(QStringLiteral("workspace.incorporateFiles"), tr("&Incorporate Files into Workspace…"),
		tr("Copy external textures, sounds, models, maps or scripts into the active workspace and flag them for credits/licence review."),
		QStringLiteral("import"), [this]() { incorporateFilesFromUi(); });
	add(QStringLiteral("workspace.incorporateFolder"), tr("Incorporate F&older into Workspace…"),
		tr("Copy an external folder of assets into the active workspace and flag them for credits/licence review."),
		QStringLiteral("folder-open"), [this]() { incorporateFolderFromUi(); });
	add(QStringLiteral("workspace.savePoint"), tr("Create Save &Point…"),
		tr("Snapshot the active workspace's content, attributions, and tabs so you can inspect changes or restore later."),
		QStringLiteral("history"), [this]() { createSavePointFromUi(); });
	add(QStringLiteral("workspace.reviewCredits"), tr("Review &Credits & Licences"),
		tr("Open the Credits & Licences tab for the active workspace to review incorporated third-party assets before packaging."),
		QStringLiteral("book"), [this]() {
			setMode(StudioMode::Workspace);
			showWorkspaceHubTab(QStringLiteral("credits"));
		});
	add(QStringLiteral("workspace.previewCredits"), tr("Preview CREDITS.txt…"),
		tr("Preview or export the generated CREDITS.txt summary for the active workspace."),
		QStringLiteral("file"), [this]() { previewWorkspaceCreditsFromUi(); });
}

bool ApplicationShell::createManagedWorkspaceFromRequest(const WorkspaceCreateRequest& request, QString* error)
{
	GameInstallationProfile matchedInstall;
	const GameInstallationProfile* installPtr = nullptr;
	if (!request.installationId.isEmpty()) {
		for (const GameInstallationProfile& profile : m_settings.gameInstallations()) {
			if (sameGameInstallationId(profile.id, request.installationId)) {
				matchedInstall = profile;
				installPtr = &matchedInstall;
				break;
			}
		}
	}
	ManagedWorkspace created;
	if (!createManagedWorkspace(request, installPtr, &created, error)) {
		return false;
	}
	recordActivity(tr("Workspace Created"), created.name, QStringLiteral("workspace"), OperationState::Completed,
		tr("Isolated workspace created at %1.").arg(QDir::toNativeSeparators(created.rootPath)));
	return openManagedWorkspace(created.id, error);
}

bool ApplicationShell::openManagedWorkspace(const QString& workspaceIdOrPath, QString* error)
{
	if (m_packageReadRunning || m_packageSaveRunning || m_packageExtractionRunning || m_levelMapLoadRunning) {
		if (error) {
			*error = tr("Wait for the current package or map operation before switching workspaces.");
		}
		return false;
	}

	ManagedWorkspace target;
	if (!loadManagedWorkspace(workspaceIdOrPath, &target, error)) {
		return false;
	}

	// Auto-save current managed workspace progress before switching away.
	if (m_activeManagedWorkspace && m_activeManagedWorkspace->id != target.id) {
		saveActiveManagedWorkspaceState();
	}

	// Guard unsaved package or map edits before switching.
	const bool switchingPackage = !samePath(packageOpenPath(), target.contentPath);
	if (switchingPackage && !confirmStagedPackageChangesHandled()) {
		if (error) {
			*error = tr("Workspace switch cancelled; the current package was kept.");
		}
		return false;
	}
	const QString targetMapPath = workspaceResolvedSessionPath(target, target.session.mapPath);
	const bool switchingMap = !targetMapPath.isEmpty() && QFileInfo::exists(targetMapPath)
		&& (!samePath(m_levelMapDocument.sourcePath, targetMapPath)
			|| (!target.session.mapName.isEmpty() && m_levelMapDocument.mapName != target.session.mapName));
	if (switchingMap && !confirmLevelMapEditsHandled(tr("Save before switching to workspace %1?").arg(target.name))) {
		if (error) {
			*error = tr("Workspace switch cancelled; the current map was kept.");
		}
		return false;
	}

	const QScopedValueRollback<bool> restoringGuard(m_restoringManagedWorkspace, true);

	target.lastOpenedUtc = QDateTime::currentDateTimeUtc();
	m_activeManagedWorkspace = target;
	m_settings.setActiveManagedWorkspaceId(target.id);

	// Select linked game installation so builds, asset register, base readers,
	// and game/mod packs inherit automatically.
	const GameInstallationProfile* linkedInstallPtr = nullptr;
	GameInstallationProfile linkedInstall;
	if (!target.installationId.isEmpty()) {
		for (const GameInstallationProfile& profile : m_settings.gameInstallations()) {
			if (sameGameInstallationId(profile.id, target.installationId)) {
				linkedInstall = profile;
				linkedInstallPtr = &linkedInstall;
				m_settings.setSelectedGameInstallation(profile.id);
				break;
			}
		}
	}
	syncManagedWorkspaceProjectManifest(target, linkedInstallPtr);
	saveManagedWorkspace(target);
	m_settings.sync();

	// Apply workspace-scoped SlopStudio settings.
	applyManagedWorkspaceSettings(target);

	// Open the workspace's isolated content folder as the active project AND
	// mount it directly as the live package so Levels, Textures, Models, Audio,
	// Materials and Packages work seamlessly together.
	openProjectPath(target.contentPath);
	if (QFileInfo(target.contentPath).isDir()) {
		loadPackagePath(target.contentPath);
	}

	// Inherit the workspace's game pack & mod packs cleanly in the Level Editor.
	if (!target.gamePackId.isEmpty()) {
		m_levelPackAutoDetect = true;
		m_levelGamePackId = target.gamePackId;
		m_levelModPackIds = target.modPackIds;
	}
	refreshActiveLevelPack(true);
	refreshLevelBaseReaders();

	// Resume saved session state (map, code tabs, authoring sources, selections).
	StudioSession session;
	session.packagePath = target.contentPath;
	session.mapPath = targetMapPath;
	session.mapName = target.session.mapName;
	for (const QString& stored : std::as_const(target.session.codeFiles)) {
		const QString resolved = workspaceResolvedSessionPath(target, stored);
		if (!resolved.isEmpty() && !session.codeFiles.contains(resolved)) {
			session.codeFiles << resolved;
		}
	}
	session.currentCodeFile = workspaceResolvedSessionPath(target, target.session.currentCodeFile);
	if (!target.session.secondCodeFiles.isEmpty()) {
		for (const QString& file : std::as_const(session.codeFiles)) {
			StudioSession::CodeView view;
			view.path = file;
			view.group = 0;
			session.codeViews << view;
		}
		for (const QString& stored : std::as_const(target.session.secondCodeFiles)) {
			const QString resolved = workspaceResolvedSessionPath(target, stored);
			if (resolved.isEmpty()) {
				continue;
			}
			if (!session.codeFiles.contains(resolved)) {
				session.codeFiles << resolved;
			}
			StudioSession::CodeView view;
			view.path = resolved;
			view.group = 1;
			session.codeViews << view;
		}
		session.currentSecondCodeFile = workspaceResolvedSessionPath(target, target.session.currentSecondCodeFile);
		session.activeCodeGroup = target.session.activeCodeGroup == 1 ? 1 : 0;
	}
	reopenSession(session,
		[] { return true; },
		[] { return true; });

	for (const QString& storedModel : std::as_const(target.session.modelSources)) {
		const QString resolved = workspaceResolvedSessionPath(target, storedModel);
		if (QFileInfo(resolved).isFile()) {
			openModelSourcePath(resolved);
		}
	}
	for (const QString& storedTex : std::as_const(target.session.textureSources)) {
		const QString resolved = workspaceResolvedSessionPath(target, storedTex);
		if (QFileInfo(resolved).isFile()) {
			showTextureEditor(false);
			if (m_textureEditorDialog) {
				m_textureEditorDialog->openFromPath(resolved);
			}
		}
	}
	for (const QString& storedAudio : std::as_const(target.session.audioSources)) {
		const QString resolved = workspaceResolvedSessionPath(target, storedAudio);
		if (QFileInfo(resolved).isFile()) {
			showAudioEditor(false, resolved);
		}
	}
	if (!target.session.recentTextures.isEmpty()) {
		m_recentMapTextures = target.session.recentTextures;
	}
	if (samePath(packageOpenPath(), target.contentPath)) {
		for (auto it = target.session.assetSelections.begin(); it != target.session.assetSelections.end(); ++it) {
			showAssetEntry(moduleMode(it.key()), it.value().toString());
		}
	}

	if (!target.session.activeModule.isEmpty()) {
		setMode(moduleMode(target.session.activeModule));
	}

	refreshGameInstallations();
	refreshLevelAssetScopeControls();
	refreshLevelMapTextures();
	refreshLevelAssetBrowsers();
	refreshWorkspaceDashboard();
	refreshManagedWorkspacePanels();
	refreshSurfaceStates();
	scheduleStatusChipRefresh();
	refreshCommandEnablement();

	WorkspaceAttributionLedger ledger;
	loadWorkspaceAttributions(target, &ledger);
	const int pending = ledger.needsReviewCount();
	statusBar()->showMessage(pending > 0
			? tr("Workspace ready: %1 (%n asset(s) awaiting credit review before packaging).", nullptr, pending).arg(target.name)
			: tr("Workspace ready: %1 (auto-saved).").arg(target.name), 6000);
	return true;
}

void ApplicationShell::captureActiveManagedWorkspaceState()
{
	if (!m_activeManagedWorkspace || m_restoringManagedWorkspace) {
		return;
	}
	ManagedWorkspace& ws = *m_activeManagedWorkspace;
	const StudioSession session = currentSession();

	WorkspaceSessionState captured;
	captured.activeModule = moduleId(currentMode());
	captured.mapPath = workspaceRelativeOrAbsolutePath(ws, session.mapPath);
	captured.mapName = session.mapName;
	for (const QString& file : session.codeFiles) {
		const QString stored = workspaceRelativeOrAbsolutePath(ws, file);
		if (!stored.isEmpty() && !captured.codeFiles.contains(stored)) {
			captured.codeFiles << stored;
		}
	}
	captured.currentCodeFile = workspaceRelativeOrAbsolutePath(ws, session.currentCodeFile);
	for (const StudioSession::CodeView& view : session.codeViews) {
		if (view.group == 1 && !view.path.isEmpty()) {
			const QString stored = workspaceRelativeOrAbsolutePath(ws, view.path);
			if (!stored.isEmpty() && !captured.secondCodeFiles.contains(stored)) {
				captured.secondCodeFiles << stored;
			}
		}
	}
	if (!captured.secondCodeFiles.isEmpty()) {
		captured.currentSecondCodeFile = workspaceRelativeOrAbsolutePath(ws, session.currentSecondCodeFile);
		captured.activeCodeGroup = session.activeCodeGroup == 1 ? 1 : 0;
	}
	for (const QString& modelSrc : openModelSourcePaths()) {
		const QString stored = workspaceRelativeOrAbsolutePath(ws, modelSrc);
		if (!stored.isEmpty() && !captured.modelSources.contains(stored)) {
			captured.modelSources << stored;
		}
	}
	if (m_textureEditorDialog && !m_textureEditorDialog->projectPath().isEmpty()) {
		captured.textureSources << workspaceRelativeOrAbsolutePath(ws, m_textureEditorDialog->projectPath());
	}
	if (m_audioEditorDialog && !m_audioEditorDialog->projectPath().isEmpty()) {
		captured.audioSources << workspaceRelativeOrAbsolutePath(ws, m_audioEditorDialog->projectPath());
	}
	if (m_audioSessionDialog && !m_audioSessionDialog->sessionPath().isEmpty()) {
		const QString stored = workspaceRelativeOrAbsolutePath(ws, m_audioSessionDialog->sessionPath());
		if (!captured.audioSources.contains(stored)) {
			captured.audioSources << stored;
		}
	}
	for (const auto& item : QVector<QPair<StudioMode, QListWidget*>> {
			 {StudioMode::Textures, m_textureEntries},
			 {StudioMode::Models, m_modelEntries},
			 {StudioMode::Audio, m_audioEntries},
		 }) {
		if (item.second && item.second->currentItem()) {
			const QString selected = item.second->currentItem()->data(Qt::UserRole).toString();
			if (!selected.isEmpty()) {
				captured.assetSelections.insert(moduleId(item.first), selected);
			}
		}
	}
	captured.recentTextures = m_recentMapTextures.mid(0, 32);
	ws.session = captured;

	// Capture workspace-scoped studio settings.
	ws.settings.levelAssetScope = ws.standalone ? WorkspaceAssetScope::WorkspaceOnly : m_levelAssetScope;
	if (m_levelMapGrid && m_levelMapGrid->currentData().isValid()) {
		ws.settings.levelGridSize = m_levelMapGrid->currentData().toDouble();
	}
	if (m_levelMapSnap) {
		ws.settings.levelGridSnapSet = true;
		ws.settings.levelGridSnap = m_levelMapSnap->isChecked();
	}
	ws.settings.levelTextureLockSet = true;
	ws.settings.levelTextureLock = m_settings.levelTextureLock();
	ws.settings.levelTextureScaleLockSet = true;
	ws.settings.levelTextureScaleLock = m_settings.levelTextureScaleLock();
	ws.settings.levelViewLayout = m_settings.levelViewLayoutPreference();
	ws.updatedUtc = QDateTime::currentDateTimeUtc();
}

void ApplicationShell::applyManagedWorkspaceSettings(const ManagedWorkspace& workspace)
{
	const WorkspaceStudioSettings& s = workspace.settings;
	m_levelAssetScope = workspace.standalone ? WorkspaceAssetScope::WorkspaceOnly : s.levelAssetScope;
	if (!s.editorProfileId.isEmpty() && s.editorProfileId != m_settings.selectedEditorProfileId()) {
		m_settings.setSelectedEditorProfileId(s.editorProfileId);
	}
	if (!s.levelViewLayout.isEmpty()) {
		m_settings.setLevelViewLayoutPreference(s.levelViewLayout);
	}
	if (s.levelTextureLockSet) {
		m_settings.setLevelTextureLock(s.levelTextureLock);
	}
	if (s.levelTextureScaleLockSet) {
		m_settings.setLevelTextureScaleLock(s.levelTextureScaleLock);
	}
	if (m_levelMapGrid && s.levelGridSize > 0.0) {
		const int idx = m_levelMapGrid->findData(s.levelGridSize);
		if (idx >= 0) {
			m_levelMapGrid->setCurrentIndex(idx);
		}
	}
	if (m_levelMapSnap && s.levelGridSnapSet) {
		m_levelMapSnap->setChecked(s.levelGridSnap);
	}
	// When browsing textures in Levels, turn on workspace/game texture listing if the scope calls for it.
	if (m_levelAssetScope == WorkspaceAssetScope::WorkspaceOnly || m_levelAssetScope == WorkspaceAssetScope::WorkspaceAndGame
		|| m_levelAssetScope == WorkspaceAssetScope::GameOnly) {
		m_levelPackageTextureKey.clear();
	}
}

bool ApplicationShell::saveActiveManagedWorkspaceState()
{
	if (!m_activeManagedWorkspace || m_restoringManagedWorkspace) {
		return false;
	}
	captureActiveManagedWorkspaceState();
	return saveManagedWorkspace(*m_activeManagedWorkspace);
}

void ApplicationShell::scheduleManagedWorkspaceAutoSave()
{
	if (!m_activeManagedWorkspace || m_restoringManagedWorkspace) {
		return;
	}
	if (!m_workspaceAutoSaveTimer) {
		m_workspaceAutoSaveTimer = new QTimer(this);
		m_workspaceAutoSaveTimer->setSingleShot(true);
		m_workspaceAutoSaveTimer->setInterval(1200);
		connect(m_workspaceAutoSaveTimer, &QTimer::timeout, this, [this]() {
			saveActiveManagedWorkspaceState();
		});
	}
	m_workspaceAutoSaveTimer->start();
}

void ApplicationShell::closeActiveManagedWorkspace()
{
	if (!m_activeManagedWorkspace) {
		return;
	}
	saveActiveManagedWorkspaceState();
	m_activeManagedWorkspace.reset();
	m_settings.setActiveManagedWorkspaceId(QString());
	m_settings.sync();
	refreshLevelAssetScopeControls();
	refreshManagedWorkspacePanels();
}

void ApplicationShell::setLevelAssetScope(WorkspaceAssetScope scope)
{
	if (m_activeManagedWorkspace && m_activeManagedWorkspace->standalone) {
		scope = WorkspaceAssetScope::WorkspaceOnly;
	}
	m_levelAssetScope = scope;
	m_settings.setShellLayoutState(QStringLiteral("levelAssets/scope"), workspaceAssetScopeId(scope).toUtf8());
	if (m_activeManagedWorkspace) {
		m_activeManagedWorkspace->settings.levelAssetScope = scope;
		scheduleManagedWorkspaceAutoSave();
	}
	m_levelPackageTextureKey.clear();
	m_levelModelListKey.clear();
	m_levelSoundListKey.clear();
	refreshLevelBaseReaders();
	refreshLevelAssetScopeControls();
	refreshLevelMapTextures();
	refreshLevelAssetBrowsers();
}

void ApplicationShell::syncLevelAssetScopeToWorkspace()
{
	if (m_activeManagedWorkspace && m_activeManagedWorkspace->standalone && m_levelAssetScope != WorkspaceAssetScope::WorkspaceOnly) {
		m_levelAssetScope = WorkspaceAssetScope::WorkspaceOnly;
	}
	refreshLevelAssetScopeControls();
}

void ApplicationShell::reloadActiveWorkspacePackageIfOpen()
{
	if (!m_activeManagedWorkspace) {
		return;
	}
	if (m_packageReadRunning || m_packageSaveRunning || m_packageExtractionRunning) {
		return;
	}
	// Reload the folder package view cleanly when no unsaved staging edits would be lost.
	if (!m_packageStaging.isModified() && (!m_packageArchive.isOpen() || samePath(packageOpenPath(), m_activeManagedWorkspace->contentPath))) {
		loadPackagePath(m_activeManagedWorkspace->contentPath);
	}
	m_levelPackageTextureKey.clear();
	m_levelModelListKey.clear();
	m_levelSoundListKey.clear();
	refreshLevelMapTextures();
	refreshLevelAssetBrowsers();
	refreshCodeWorkspaceTree(true);
}

WorkspaceIncorporateResult ApplicationShell::incorporateIntoActiveWorkspace(const QStringList& sourcePaths,
	const WorkspaceIncorporateOptions& options)
{
	WorkspaceIncorporateResult result;
	if (!m_activeManagedWorkspace) {
		result.error = tr("Create or open a workspace before incorporating files.");
		return result;
	}
	result = incorporateFilesIntoWorkspace(*m_activeManagedWorkspace, sourcePaths, options);
	if (result.copiedCount > 0) {
		m_activeManagedWorkspace->updatedUtc = QDateTime::currentDateTimeUtc();
		saveManagedWorkspace(*m_activeManagedWorkspace);
		reloadActiveWorkspacePackageIfOpen();
		refreshWorkspaceDashboard();
		refreshManagedWorkspacePanels();
		refreshSurfaceStates();
		scheduleStatusChipRefresh();

		int pendingAdded = 0;
		for (const WorkspaceIncorporateItemResult& item : result.items) {
			if (item.copied && item.needsAttributionReview) {
				++pendingAdded;
			}
		}
		recordActivity(tr("Incorporated Workspace Assets"), m_activeManagedWorkspace->name, QStringLiteral("workspace"),
			pendingAdded > 0 ? OperationState::Warning : OperationState::Completed,
			pendingAdded > 0
				? tr("Copied %n file(s) into workspace; check credits and licence before packaging.", nullptr, result.copiedCount)
				: tr("Copied %n file(s) into workspace.", nullptr, result.copiedCount));
		statusBar()->showMessage(pendingAdded > 0
				? tr("Incorporated %n file(s) into %1. Notes set to verify credits and licence before packaging.", nullptr, result.copiedCount)
					  .arg(m_activeManagedWorkspace->name)
				: tr("Incorporated %n file(s) into %1.", nullptr, result.copiedCount).arg(m_activeManagedWorkspace->name), 7000);
	}
	return result;
}

bool ApplicationShell::createActiveWorkspaceSavePoint(const QString& message, const QString& tag, QString* error)
{
	if (!m_activeManagedWorkspace) {
		if (error) {
			*error = tr("Open or create a workspace before creating a save point.");
		}
		return false;
	}
	captureActiveManagedWorkspaceState();
	WorkspaceSnapshot created;
	if (!createWorkspaceSavePoint(&(*m_activeManagedWorkspace), message, tag, false, &created, error)) {
		return false;
	}
	recordActivity(tr("Workspace Save Point"), m_activeManagedWorkspace->name, QStringLiteral("workspace"), OperationState::Completed,
		tr("%1 (%2): +%3 ~%4 -%5").arg(created.message, created.id).arg(created.addedCount).arg(created.modifiedCount).arg(created.removedCount));
	refreshWorkspaceDashboard();
	refreshManagedWorkspacePanels();
	statusBar()->showMessage(tr("Save point created: %1 (%2)").arg(created.message, created.id), 6000);
	return true;
}

bool ApplicationShell::restoreActiveWorkspaceSavePoint(const QString& snapshotId, QString* error)
{
	if (!m_activeManagedWorkspace) {
		if (error) {
			*error = tr("Open or create a workspace before restoring a save point.");
		}
		return false;
	}
	if (!confirmLevelMapEditsHandled(tr("Save or discard current map edits before restoring a save point?"))) {
		if (error) {
			*error = tr("Save point restore cancelled.");
		}
		return false;
	}
	if (!confirmStagedPackageChangesHandled()) {
		if (error) {
			*error = tr("Save point restore cancelled.");
		}
		return false;
	}
	WorkspaceSnapshot safety;
	if (!restoreWorkspaceSavePoint(&(*m_activeManagedWorkspace), snapshotId, true, &safety, error)) {
		return false;
	}
	reloadActiveWorkspacePackageIfOpen();
	if (!m_levelMapDocument.sourcePath.isEmpty() && QFileInfo::exists(m_levelMapDocument.sourcePath)) {
		loadLevelMapPath(m_levelMapDocument.sourcePath);
	}
	refreshWorkspaceDashboard();
	refreshManagedWorkspacePanels();
	refreshSurfaceStates();
	recordActivity(tr("Restored Save Point"), m_activeManagedWorkspace->name, QStringLiteral("workspace"), OperationState::Completed,
		safety.id.isEmpty()
			? tr("Restored workspace to %1.").arg(snapshotId)
			: tr("Restored workspace to %1 (auto-saved previous state as %2).").arg(snapshotId, safety.id));
	statusBar()->showMessage(safety.id.isEmpty()
			? tr("Workspace restored to save point %1.").arg(snapshotId)
			: tr("Workspace restored to %1. Previous changes were auto-saved as %2.").arg(snapshotId, safety.id), 7000);
	return true;
}

// ---------------------------------------------------------------------------
// Interactive UI slots for Workspace management
// ---------------------------------------------------------------------------

void ApplicationShell::createManagedWorkspaceFromUi()
{
	ManagedWorkspaceDialog dialog(m_settings.gameInstallations(), m_settings.selectedGameInstallationId(), nullptr, this);
	if (dialog.exec() != QDialog::Accepted) {
		return;
	}
	QString error;
	if (!createManagedWorkspaceFromRequest(dialog.createRequest(), &error)) {
		QMessageBox::warning(this, tr("Could Not Create Workspace"), error);
	}
}

void ApplicationShell::editActiveManagedWorkspaceFromUi()
{
	if (!m_activeManagedWorkspace) {
		statusBar()->showMessage(tr("Open or create a workspace first."));
		return;
	}
	ManagedWorkspaceDialog dialog(m_settings.gameInstallations(), m_activeManagedWorkspace->installationId, &(*m_activeManagedWorkspace), this);
	if (dialog.exec() != QDialog::Accepted) {
		return;
	}
	dialog.applyEditsTo(&(*m_activeManagedWorkspace));
	GameInstallationProfile linked;
	const GameInstallationProfile* linkedPtr = nullptr;
	if (!m_activeManagedWorkspace->installationId.isEmpty()) {
		for (const GameInstallationProfile& profile : m_settings.gameInstallations()) {
			if (sameGameInstallationId(profile.id, m_activeManagedWorkspace->installationId)) {
				linked = profile;
				linkedPtr = &linked;
				m_settings.setSelectedGameInstallation(profile.id);
				break;
			}
		}
	}
	QString error;
	if (!saveManagedWorkspace(*m_activeManagedWorkspace, &error)) {
		QMessageBox::warning(this, tr("Could Not Save Workspace Settings"), error);
		return;
	}
	syncManagedWorkspaceProjectManifest(*m_activeManagedWorkspace, linkedPtr);
	applyManagedWorkspaceSettings(*m_activeManagedWorkspace);
	m_levelPackAutoDetect = true;
	m_levelGamePackId = m_activeManagedWorkspace->gamePackId;
	m_levelModPackIds = m_activeManagedWorkspace->modPackIds;
	refreshActiveLevelPack(true);
	m_levelPackageTextureKey.clear();
	m_levelModelListKey.clear();
	m_levelSoundListKey.clear();
	refreshLevelBaseReaders();
	refreshLevelAssetScopeControls();
	refreshLevelMapTextures();
	refreshLevelAssetBrowsers();
	refreshGameInstallations();
	refreshWorkspaceDashboard();
	refreshManagedWorkspacePanels();
	refreshSurfaceStates();
	scheduleStatusChipRefresh();
	statusBar()->showMessage(tr("Workspace settings saved for %1.").arg(m_activeManagedWorkspace->name), 5000);
}

void ApplicationShell::duplicateSelectedManagedWorkspaceFromUi()
{
	QString sourceId;
	QString sourceName;
	if (m_managedWorkspacesList && m_managedWorkspacesList->currentItem()) {
		sourceId = m_managedWorkspacesList->currentItem()->data(Qt::UserRole).toString();
		sourceName = m_managedWorkspacesList->currentItem()->data(WorkspaceItemRole::Title).toString();
	} else if (m_activeManagedWorkspace) {
		sourceId = m_activeManagedWorkspace->id;
		sourceName = m_activeManagedWorkspace->name;
	}
	if (sourceId.isEmpty()) {
		return;
	}
	bool ok = false;
	const QString copyName = QInputDialog::getText(this, tr("Duplicate Workspace"),
		tr("Name for the duplicated workspace:"), QLineEdit::Normal, tr("%1 (Copy)").arg(sourceName), &ok).trimmed();
	if (!ok || copyName.isEmpty()) {
		return;
	}
	ManagedWorkspace duplicated;
	QString error;
	if (!duplicateManagedWorkspace(sourceId, copyName, &duplicated, &error)) {
		QMessageBox::warning(this, tr("Duplicate Failed"), error);
		return;
	}
	refreshManagedWorkspaceList();
	openManagedWorkspace(duplicated.id);
}

void ApplicationShell::deleteSelectedManagedWorkspaceFromUi()
{
	QString targetId;
	QString targetName;
	if (m_managedWorkspacesList && m_managedWorkspacesList->currentItem()) {
		targetId = m_managedWorkspacesList->currentItem()->data(Qt::UserRole).toString();
		targetName = m_managedWorkspacesList->currentItem()->data(WorkspaceItemRole::Title).toString();
	}
	if (targetId.isEmpty()) {
		return;
	}
	if (!confirmDestructiveAction(tr("Delete Workspace"),
			tr("Delete workspace \"%1\" and all files and save points inside its isolated folder? This cannot be undone.").arg(targetName),
			tr("Delete Workspace"))) {
		return;
	}
	const bool deletingActive = m_activeManagedWorkspace && m_activeManagedWorkspace->id == targetId;
	if (deletingActive) {
		closeActiveManagedWorkspace();
		closeProject();
	}
	QString error;
	if (!deleteManagedWorkspace(targetId, &error)) {
		QMessageBox::warning(this, tr("Delete Failed"), error);
		return;
	}
	refreshWorkspaceDashboard();
	refreshManagedWorkspacePanels();
	statusBar()->showMessage(tr("Deleted workspace %1.").arg(targetName), 5000);
}

void ApplicationShell::incorporateFilesFromUi(const QString& suggestedSubfolder, const QString& fileFilter, const QString& dialogTitle)
{
	if (!m_activeManagedWorkspace) {
		const auto answer = QMessageBox::question(this, tr("No Active Workspace"),
			tr("Incorporating files copies them into an isolated managed workspace and tracks credits/licences for packaging.\n\nCreate a new workspace now?"),
			QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Yes);
		if (answer == QMessageBox::Yes) {
			createManagedWorkspaceFromUi();
		}
		if (!m_activeManagedWorkspace) {
			return;
		}
	}
	const QString title = dialogTitle.isEmpty() ? tr("Select Files to Incorporate into Workspace") : dialogTitle;
	const QString filter = fileFilter.isEmpty() ? tr("All Files (*)") : fileFilter;
	const QStringList chosen = QFileDialog::getOpenFileNames(this, title, QString(), filter);
	if (chosen.isEmpty()) {
		return;
	}
	IncorporateAssetsDialog dialog(*m_activeManagedWorkspace, chosen, suggestedSubfolder, this);
	if (dialog.exec() != QDialog::Accepted) {
		return;
	}
	const WorkspaceIncorporateResult outcome = incorporateIntoActiveWorkspace(chosen, dialog.options());
	if (!outcome.succeeded && outcome.copiedCount == 0 && !outcome.error.isEmpty()) {
		QMessageBox::warning(this, tr("Incorporate Failed"), outcome.error);
		return;
	}
	// If invoked from Levels textures while "In This Map" was shown, switch to showing workspace textures so the newly incorporated ones appear immediately!
	if (currentMode() == StudioMode::Levels && !m_levelTexturesAll && suggestedSubfolder.startsWith(QStringLiteral("textures"), Qt::CaseInsensitive)) {
		m_levelTexturesAll = true;
		m_settings.setShellLayoutState(QStringLiteral("levelTextures/all"), QByteArrayLiteral("on"));
		refreshLevelAssetScopeControls();
		refreshLevelMapTextures();
	}
}

void ApplicationShell::incorporateFolderFromUi(const QString& suggestedSubfolder)
{
	if (!m_activeManagedWorkspace) {
		createManagedWorkspaceFromUi();
		if (!m_activeManagedWorkspace) {
			return;
		}
	}
	const QString folder = QFileDialog::getExistingDirectory(this, tr("Select Folder to Incorporate into Workspace"));
	if (folder.isEmpty()) {
		return;
	}
	IncorporateAssetsDialog dialog(*m_activeManagedWorkspace, {folder}, suggestedSubfolder, this);
	if (dialog.exec() != QDialog::Accepted) {
		return;
	}
	const WorkspaceIncorporateResult outcome = incorporateIntoActiveWorkspace({folder}, dialog.options());
	if (!outcome.succeeded && outcome.copiedCount == 0 && !outcome.error.isEmpty()) {
		QMessageBox::warning(this, tr("Incorporate Failed"), outcome.error);
	}
}

void ApplicationShell::removeSelectedWorkspaceContentFromUi()
{
	if (!m_activeManagedWorkspace || !m_workspaceContentList) {
		return;
	}
	QStringList paths;
	for (const QListWidgetItem* item : m_workspaceContentList->selectedItems()) {
		const QString vpath = item->data(Qt::UserRole).toString();
		if (!vpath.isEmpty()) {
			paths << vpath;
		}
	}
	if (paths.isEmpty()) {
		return;
	}
	if (!confirmDestructiveAction(tr("Remove from Workspace"),
			tr("Remove %n file(s) from workspace \"%1\"? Earlier save points keep copies if you need them back.", nullptr, int(paths.size()))
				.arg(m_activeManagedWorkspace->name),
			tr("Remove"))) {
		return;
	}
	int removed = 0;
	QString error;
	if (!removeWorkspaceContentFiles(*m_activeManagedWorkspace, paths, &removed, &error)) {
		QMessageBox::warning(this, tr("Remove Failed"), error);
		return;
	}
	reloadActiveWorkspacePackageIfOpen();
	refreshWorkspaceDashboard();
	refreshManagedWorkspacePanels();
	statusBar()->showMessage(tr("Removed %n file(s) from %1.", nullptr, removed).arg(m_activeManagedWorkspace->name), 5000);
}

void ApplicationShell::openSelectedWorkspaceContentFromUi()
{
	if (!m_workspaceContentList || !m_workspaceContentList->currentItem()) {
		return;
	}
	const QString absPath = m_workspaceContentList->currentItem()->data(Qt::UserRole + 1).toString();
	if (!absPath.isEmpty() && QFileInfo::exists(absPath)) {
		openDroppedPath(absPath);
	}
}

void ApplicationShell::createSavePointFromUi(const QString& message, const QString& tag)
{
	if (!m_activeManagedWorkspace) {
		statusBar()->showMessage(tr("Open or create a workspace before creating a save point."));
		return;
	}
	QString finalMsg = message.trimmed();
	QString finalTag = tag.trimmed();
	if (finalMsg.isEmpty() && m_workspaceSavePointMessage && !m_workspaceSavePointMessage->text().trimmed().isEmpty()) {
		finalMsg = m_workspaceSavePointMessage->text().trimmed();
		if (finalTag.isEmpty() && m_workspaceSavePointTag) {
			finalTag = m_workspaceSavePointTag->text().trimmed();
		}
	}
	if (finalMsg.isEmpty()) {
		bool ok = false;
		finalMsg = QInputDialog::getText(this, tr("Create Save Point"),
			tr("Describe this save point (e.g. \"Blocked out main hall\" or \"Before texture pass\"):"),
			QLineEdit::Normal, QString(), &ok).trimmed();
		if (!ok || finalMsg.isEmpty()) {
			return;
		}
	}
	QString error;
	if (!createActiveWorkspaceSavePoint(finalMsg, finalTag, &error)) {
		QMessageBox::warning(this, tr("Save Point Failed"), error);
		return;
	}
	if (m_workspaceSavePointMessage) {
		m_workspaceSavePointMessage->clear();
	}
	if (m_workspaceSavePointTag) {
		m_workspaceSavePointTag->clear();
	}
}

void ApplicationShell::inspectSavePointDiffFromUi()
{
	if (!m_activeManagedWorkspace) {
		return;
	}
	const QListWidgetItem* item = m_workspaceSavePointsList ? m_workspaceSavePointsList->currentItem() : nullptr;
	const QString snapId = item ? item->data(Qt::UserRole).toString() : QString();
	if (snapId.isEmpty()) {
		const WorkspaceWorkingDiff diff = computeWorkspaceWorkingDiff(*m_activeManagedWorkspace);
		SavePointDiffDialog dialog(tr("Working Changes — %1").arg(m_activeManagedWorkspace->name),
			diff.isDirty()
				? tr("%1 file(s) changed since save point %2 (+%3 ~%4 -%5).")
					  .arg(diff.changes.size())
					  .arg(diff.baseSnapshotId.isEmpty() ? tr("(none)") : diff.baseSnapshotId)
					  .arg(diff.addedCount()).arg(diff.modifiedCount()).arg(diff.removedCount())
				: tr("Working tree matches the latest save point."),
			diff.changes, this);
		dialog.exec();
		return;
	}
	QVector<WorkspaceSnapshot> snapshots;
	loadWorkspaceSnapshots(*m_activeManagedWorkspace, &snapshots);
	const WorkspaceSnapshot* chosen = nullptr;
	const WorkspaceSnapshot* parent = nullptr;
	for (const WorkspaceSnapshot& s : snapshots) {
		if (s.id == snapId) {
			chosen = &s;
			break;
		}
	}
	if (!chosen) {
		return;
	}
	if (!chosen->parentId.isEmpty()) {
		for (const WorkspaceSnapshot& s : snapshots) {
			if (s.id == chosen->parentId) {
				parent = &s;
				break;
			}
		}
	}
	const WorkspaceSnapshot empty;
	const QVector<WorkspaceFileChange> changes = diffWorkspaceSnapshots(parent ? *parent : empty, *chosen);
	SavePointDiffDialog dialog(tr("Save Point %1 — %2").arg(chosen->id, chosen->message),
		tr("Recorded %1 · %n file(s) total (+%2 ~%3 -%4).", nullptr, int(chosen->files.size()))
			.arg(QLocale().toString(chosen->createdUtc.toLocalTime(), QLocale::ShortFormat))
			.arg(chosen->addedCount).arg(chosen->modifiedCount).arg(chosen->removedCount),
		changes, this);
	dialog.exec();
}

void ApplicationShell::restoreSelectedSavePointFromUi()
{
	if (!m_activeManagedWorkspace || !m_workspaceSavePointsList || !m_workspaceSavePointsList->currentItem()) {
		return;
	}
	const QString snapId = m_workspaceSavePointsList->currentItem()->data(Qt::UserRole).toString();
	const QString label = m_workspaceSavePointsList->currentItem()->data(WorkspaceItemRole::Title).toString();
	if (snapId.isEmpty()) {
		return;
	}
	const auto answer = QMessageBox::question(this, tr("Restore Save Point"),
		tr("Restore workspace \"%1\" to save point \"%2\" (%3)?\n\nAny uncommitted changes in your workspace will be auto-saved as a safety save point first so nothing is lost.")
			.arg(m_activeManagedWorkspace->name, label, snapId),
		QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Yes);
	if (answer != QMessageBox::Yes) {
		return;
	}
	QString error;
	if (!restoreActiveWorkspaceSavePoint(snapId, &error)) {
		QMessageBox::warning(this, tr("Restore Failed"), error);
	}
}

void ApplicationShell::deleteSelectedSavePointFromUi()
{
	if (!m_activeManagedWorkspace || !m_workspaceSavePointsList || !m_workspaceSavePointsList->currentItem()) {
		return;
	}
	const QString snapId = m_workspaceSavePointsList->currentItem()->data(Qt::UserRole).toString();
	const QString label = m_workspaceSavePointsList->currentItem()->data(WorkspaceItemRole::Title).toString();
	if (snapId.isEmpty()) {
		return;
	}
	if (!confirmDestructiveAction(tr("Delete Save Point"),
			tr("Delete save point \"%1\" (%2)? Your current working files will not be touched.").arg(label, snapId),
			tr("Delete"))) {
		return;
	}
	QString error;
	if (!deleteWorkspaceSavePoint(&(*m_activeManagedWorkspace), snapId, &error)) {
		QMessageBox::warning(this, tr("Delete Failed"), error);
		return;
	}
	refreshWorkspaceSavePointsPanel();
	refreshWorkspaceDashboard();
	statusBar()->showMessage(tr("Deleted save point %1.").arg(snapId), 4000);
}

void ApplicationShell::applySelectedCreditsFromUi(WorkspaceAttributionStatus status)
{
	if (!m_activeManagedWorkspace || !m_workspaceCreditsList) {
		return;
	}
	QStringList paths;
	for (const QListWidgetItem* item : m_workspaceCreditsList->selectedItems()) {
		const QString vpath = item->data(Qt::UserRole).toString();
		if (!vpath.isEmpty()) {
			paths << vpath;
		}
	}
	if (paths.isEmpty()) {
		statusBar()->showMessage(tr("Select one or more workspace files to update their credits and licence."));
		return;
	}
	const QString author = m_workspaceCreditsAuthor ? m_workspaceCreditsAuthor->text().trimmed() : QString();
	const QString license = m_workspaceCreditsLicense ? m_workspaceCreditsLicense->currentText().trimmed() : QString();
	const QString url = m_workspaceCreditsUrl ? m_workspaceCreditsUrl->text().trimmed() : QString();
	const QString notes = m_workspaceCreditsNotes ? m_workspaceCreditsNotes->text().trimmed() : QString();

	QString error;
	if (!updateWorkspaceAttributions(*m_activeManagedWorkspace, paths, status, author, license, url, notes, &error)) {
		QMessageBox::warning(this, tr("Could Not Update Credits"), error);
		return;
	}
	refreshWorkspaceDashboard();
	refreshManagedWorkspacePanels();
	statusBar()->showMessage(tr("Updated credits for %n file(s) as %1.", nullptr, int(paths.size()))
		.arg(workspaceAttributionStatusDisplayName(status)), 5000);
}

void ApplicationShell::previewWorkspaceCreditsFromUi()
{
	if (!m_activeManagedWorkspace) {
		statusBar()->showMessage(tr("Open or create a workspace to preview its credits."));
		return;
	}
	WorkspaceAttributionLedger ledger;
	loadWorkspaceAttributions(*m_activeManagedWorkspace, &ledger);
	const QString text = generateWorkspaceCreditsText(*m_activeManagedWorkspace, ledger);
	CreditsPreviewDialog dialog(m_activeManagedWorkspace->name, text, this);
	if (dialog.exec() == QDialog::Accepted && dialog.copyIntoContentRequested()) {
		const QString dest = QDir(m_activeManagedWorkspace->contentPath).filePath(QStringLiteral("CREDITS.txt"));
		QFile out(dest);
		if (out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
			out.write(text.toUtf8());
			out.close();
			reloadActiveWorkspacePackageIfOpen();
			refreshManagedWorkspacePanels();
			statusBar()->showMessage(tr("Wrote CREDITS.txt into %1 so it ships with your package.").arg(m_activeManagedWorkspace->name), 5000);
		}
	}
}

void ApplicationShell::showWorkspaceHubTab(const QString& tabId)
{
	if (!m_workspaceContextTabs) {
		return;
	}
	for (int i = 0; i < m_workspaceContextTabs->count(); ++i) {
		if (QWidget* w = m_workspaceContextTabs->widget(i); w && w->property("workspaceTabId").toString() == tabId) {
			m_workspaceContextTabs->setCurrentIndex(i);
			return;
		}
	}
}

// ---------------------------------------------------------------------------
// Workspace Panel Refreshers
// ---------------------------------------------------------------------------

void ApplicationShell::refreshManagedWorkspacePanels()
{
	refreshManagedWorkspaceList();
	refreshWorkspaceContentPanel();
	refreshWorkspaceSavePointsPanel();
	refreshWorkspaceCreditsPanel();
}

void ApplicationShell::refreshManagedWorkspaceList()
{
	if (!m_managedWorkspacesList) {
		return;
	}
	const QSignalBlocker blocker(m_managedWorkspacesList);
	const QString previousId = m_managedWorkspacesList->currentItem()
		? m_managedWorkspacesList->currentItem()->data(Qt::UserRole).toString()
		: QString();
	m_managedWorkspacesList->clear();

	const QVector<ManagedWorkspace> workspaces = listManagedWorkspaces();
	if (m_managedWorkspacesSummary) {
		m_managedWorkspacesSummary->setText(tr("%n workspace(s)", nullptr, int(workspaces.size())));
	}
	const QString activeId = activeManagedWorkspaceId();
	const QLocale locale;
	for (const ManagedWorkspace& ws : workspaces) {
		const bool isActive = !activeId.isEmpty() && ws.id == activeId;
		WorkspaceAttributionLedger ledger;
		loadWorkspaceAttributions(ws, &ledger);
		const int pendingCredits = ledger.needsReviewCount();

		const QString gameName = ws.gameKey.isEmpty() || ws.gameKey == QStringLiteral("custom")
			? tr("Custom")
			: gameDefinitionForKey(ws.gameKey).displayName;
		QStringList detailParts {gameName};
		if (!ws.modPackIds.isEmpty()) {
			detailParts << ws.modPackIds.join(QStringLiteral(", "));
		}
		if (ws.standalone) {
			detailParts << tr("Standalone");
		}
		const QDateTime stamp = ws.lastOpenedUtc.isValid() ? ws.lastOpenedUtc : ws.updatedUtc;
		const QString when = stamp.isValid() ? locale.toString(stamp.toLocalTime(), QLocale::ShortFormat) : QString();

		auto* item = new QListWidgetItem(studioIcon(QStringLiteral("home"), isActive ? StudioIconTone::Accent : StudioIconTone::Muted),
			ws.name, m_managedWorkspacesList);
		item->setData(Qt::UserRole, ws.id);
		item->setData(WorkspaceItemRole::Title, ws.name);
		item->setData(WorkspaceItemRole::Detail, detailParts.join(QStringLiteral(" · ")));
		item->setData(WorkspaceItemRole::TrailingMeta, when);
		if (isActive) {
			item->setData(WorkspaceItemRole::BadgeText, tr("Active"));
			item->setData(WorkspaceItemRole::BadgeState, QStringLiteral("accent"));
		}
		if (pendingCredits > 0) {
			item->setData(WorkspaceItemRole::SecondaryBadgeText, tr("%n credit(s)", nullptr, pendingCredits));
			item->setData(WorkspaceItemRole::SecondaryBadgeState, QStringLiteral("warning"));
		}
		item->setToolTip(tr("%1\n%2\nFolder: %3").arg(ws.name, detailParts.join(QStringLiteral(" · ")), QDir::toNativeSeparators(ws.rootPath)));
		item->setData(Qt::AccessibleTextRole, tr("%1, %2").arg(ws.name, detailParts.join(QStringLiteral(", "))));
		if (ws.id == previousId || (previousId.isEmpty() && isActive)) {
			m_managedWorkspacesList->setCurrentItem(item);
		}
	}
	if (workspaces.isEmpty()) {
		auto* empty = new QListWidgetItem(tr("No workspaces yet. Click New Workspace… to create one."), m_managedWorkspacesList);
		empty->setFlags(Qt::NoItemFlags);
	}
	const bool hasSelected = m_managedWorkspacesList->currentItem()
		&& m_managedWorkspacesList->currentItem()->flags().testFlag(Qt::ItemIsSelectable);
	if (m_openManagedWorkspaceBtn) { m_openManagedWorkspaceBtn->setEnabled(hasSelected); }
	if (m_editManagedWorkspaceBtn) { m_editManagedWorkspaceBtn->setEnabled(m_activeManagedWorkspace.has_value()); }
	if (m_duplicateManagedWorkspaceBtn) { m_duplicateManagedWorkspaceBtn->setEnabled(hasSelected); }
	if (m_deleteManagedWorkspaceBtn) { m_deleteManagedWorkspaceBtn->setEnabled(hasSelected); }
	fitWorkspaceLists();
}

void ApplicationShell::refreshWorkspaceContentPanel()
{
	if (!m_workspaceContentList) {
		return;
	}
	const QSignalBlocker blocker(m_workspaceContentList);
	m_workspaceContentList->clear();
	const bool active = m_activeManagedWorkspace.has_value();
	if (m_workspaceContentIncorporateBtn) { m_workspaceContentIncorporateBtn->setEnabled(active); }
	if (m_workspaceContentIncorporateFolderBtn) { m_workspaceContentIncorporateFolderBtn->setEnabled(active); }
	if (!active) {
		auto* empty = new QListWidgetItem(tr("Create or open a workspace to manage maps, textures, models, sounds, and scripts here."),
			m_workspaceContentList);
		empty->setFlags(Qt::NoItemFlags);
		if (m_workspaceContentOpenBtn) { m_workspaceContentOpenBtn->setEnabled(false); }
		if (m_workspaceContentRemoveBtn) { m_workspaceContentRemoveBtn->setEnabled(false); }
		return;
	}

	const QString needle = m_workspaceContentFilter ? m_workspaceContentFilter->text().trimmed().toCaseFolded() : QString();
	const QString categoryFilter = m_workspaceContentCategory ? m_workspaceContentCategory->currentData().toString() : QString();
	const QVector<WorkspaceContentEntry> entries = listManagedWorkspaceContent(*m_activeManagedWorkspace);
	const QLocale locale;
	int shown = 0;
	for (const WorkspaceContentEntry& entry : entries) {
		if (!categoryFilter.isEmpty() && entry.category != categoryFilter) {
			continue;
		}
		if (!needle.isEmpty() && !entry.virtualPath.toCaseFolded().contains(needle)
			&& !entry.attributionAuthor.toCaseFolded().contains(needle)
			&& !entry.attributionLicense.toCaseFolded().contains(needle)) {
			continue;
		}
		auto* item = new QListWidgetItem(studioIcon(categoryIconName(entry.category),
			entry.attributionStatus == WorkspaceAttributionStatus::NeedsReview ? StudioIconTone::Warning : StudioIconTone::Muted),
			entry.virtualPath, m_workspaceContentList);
		item->setData(Qt::UserRole, entry.virtualPath);
		item->setData(Qt::UserRole + 1, entry.absolutePath);
		item->setData(WorkspaceItemRole::Title, QFileInfo(entry.virtualPath).fileName());
		item->setData(WorkspaceItemRole::Detail, entry.virtualPath);
		item->setData(WorkspaceItemRole::MiddleElideDetail, true);
		item->setData(WorkspaceItemRole::TrailingMeta, locale.formattedDataSize(entry.sizeBytes));
		if (entry.hasExplicitAttribution || entry.attributionStatus == WorkspaceAttributionStatus::NeedsReview) {
			item->setData(WorkspaceItemRole::BadgeText, workspaceAttributionStatusDisplayName(entry.attributionStatus));
			item->setData(WorkspaceItemRole::BadgeState, attributionBadgeState(entry.attributionStatus));
		}
		QString tip = entry.virtualPath;
		if (!entry.attributionNotes.isEmpty()) {
			tip += QLatin1Char('\n') + entry.attributionNotes;
		}
		item->setToolTip(tip);
		item->setData(Qt::AccessibleTextRole, tr("%1, %2").arg(entry.virtualPath, workspaceAttributionStatusDisplayName(entry.attributionStatus)));
		++shown;
	}
	if (shown == 0) {
		auto* empty = new QListWidgetItem(entries.isEmpty()
				? tr("Workspace content is empty. Use Incorporate Files… or create a new map to start adding content.")
				: tr("No workspace files match the current filter."),
			m_workspaceContentList);
		empty->setFlags(Qt::NoItemFlags);
	}
	if (m_workspaceContentOpenBtn) { m_workspaceContentOpenBtn->setEnabled(false); }
	if (m_workspaceContentRemoveBtn) { m_workspaceContentRemoveBtn->setEnabled(false); }
}

void ApplicationShell::refreshWorkspaceSavePointsPanel()
{
	if (!m_workspaceSavePointsList) {
		return;
	}
	const QSignalBlocker blocker(m_workspaceSavePointsList);
	m_workspaceSavePointsList->clear();
	const bool active = m_activeManagedWorkspace.has_value();
	if (m_workspaceCreateSavePointBtn) { m_workspaceCreateSavePointBtn->setEnabled(active); }
	if (m_workspaceSavePointMessage) { m_workspaceSavePointMessage->setEnabled(active); }
	if (m_workspaceSavePointTag) { m_workspaceSavePointTag->setEnabled(active); }
	if (m_workspaceDiffSavePointBtn) { m_workspaceDiffSavePointBtn->setEnabled(active); }
	if (!active) {
		if (m_workspaceWorkingStatus) {
			m_workspaceWorkingStatus->setText(tr("Open a workspace to record Git-like save points and restore earlier versions."));
		}
		auto* empty = new QListWidgetItem(tr("No active workspace."), m_workspaceSavePointsList);
		empty->setFlags(Qt::NoItemFlags);
		if (m_workspaceRestoreSavePointBtn) { m_workspaceRestoreSavePointBtn->setEnabled(false); }
		if (m_workspaceDeleteSavePointBtn) { m_workspaceDeleteSavePointBtn->setEnabled(false); }
		return;
	}

	const WorkspaceWorkingDiff diff = computeWorkspaceWorkingDiff(*m_activeManagedWorkspace);
	if (m_workspaceWorkingStatus) {
		if (diff.isDirty()) {
			m_workspaceWorkingStatus->setText(tr("Working changes since %1: +%2 added, ~%3 modified, -%4 removed (%5 total files).")
				.arg(diff.baseSnapshotId.isEmpty() ? tr("start") : diff.baseSnapshotId)
				.arg(diff.addedCount()).arg(diff.modifiedCount()).arg(diff.removedCount()).arg(diff.totalFileCount));
		} else {
			m_workspaceWorkingStatus->setText(tr("Clean — all %n workspace file(s) match save point %1.", nullptr, diff.totalFileCount)
				.arg(diff.baseSnapshotId.isEmpty() ? tr("(initial)") : diff.baseSnapshotId));
		}
	}

	QVector<WorkspaceSnapshot> snapshots;
	loadWorkspaceSnapshots(*m_activeManagedWorkspace, &snapshots);
	const QLocale locale;
	for (auto it = snapshots.crbegin(); it != snapshots.crend(); ++it) {
		const WorkspaceSnapshot& snap = *it;
		const bool isHead = snap.id == m_activeManagedWorkspace->headSnapshotId;
		auto* item = new QListWidgetItem(studioIcon(QStringLiteral("history"), isHead ? StudioIconTone::Accent : StudioIconTone::Muted),
			snap.message, m_workspaceSavePointsList);
		item->setData(Qt::UserRole, snap.id);
		item->setData(WorkspaceItemRole::Title, snap.message);
		item->setData(WorkspaceItemRole::Detail, tr("%1 · +%2 ~%3 -%4 · %n file(s)", nullptr, int(snap.files.size()))
			.arg(snap.id).arg(snap.addedCount).arg(snap.modifiedCount).arg(snap.removedCount));
		item->setData(WorkspaceItemRole::TrailingMeta, locale.toString(snap.createdUtc.toLocalTime(), QLocale::ShortFormat));
		if (isHead) {
			item->setData(WorkspaceItemRole::BadgeText, tr("Current"));
			item->setData(WorkspaceItemRole::BadgeState, QStringLiteral("accent"));
		} else if (snap.automatic) {
			item->setData(WorkspaceItemRole::BadgeText, tr("Auto"));
			item->setData(WorkspaceItemRole::BadgeState, QStringLiteral("muted"));
		}
		if (!snap.tag.isEmpty()) {
			item->setData(WorkspaceItemRole::SecondaryBadgeText, snap.tag);
			item->setData(WorkspaceItemRole::SecondaryBadgeState, QStringLiteral("completed"));
		}
		item->setToolTip(tr("%1 (%2)\n%3").arg(snap.message, snap.id, locale.toString(snap.createdUtc.toLocalTime(), QLocale::LongFormat)));
	}
	if (snapshots.isEmpty()) {
		auto* empty = new QListWidgetItem(tr("No save points yet. Enter a description above and click Create Save Point."), m_workspaceSavePointsList);
		empty->setFlags(Qt::NoItemFlags);
	}
	if (m_workspaceRestoreSavePointBtn) { m_workspaceRestoreSavePointBtn->setEnabled(false); }
	if (m_workspaceDeleteSavePointBtn) { m_workspaceDeleteSavePointBtn->setEnabled(false); }
}

void ApplicationShell::refreshWorkspaceCreditsPanel()
{
	if (!m_workspaceCreditsList) {
		return;
	}
	const QSignalBlocker blocker(m_workspaceCreditsList);
	m_workspaceCreditsList->clear();
	const bool active = m_activeManagedWorkspace.has_value();
	if (m_workspaceCreditsPreviewBtn) { m_workspaceCreditsPreviewBtn->setEnabled(active); }
	if (!active) {
		auto* empty = new QListWidgetItem(tr("Open a workspace to track credits and licences for incorporated third-party assets."),
			m_workspaceCreditsList);
		empty->setFlags(Qt::NoItemFlags);
		populateCreditsEditorFromSelection();
		return;
	}

	const int filterMode = m_workspaceCreditsFilter ? m_workspaceCreditsFilter->currentId() : 0;
	const QVector<WorkspaceContentEntry> entries = listManagedWorkspaceContent(*m_activeManagedWorkspace);
	WorkspaceAttributionLedger ledger;
	loadWorkspaceAttributions(*m_activeManagedWorkspace, &ledger);

	int shown = 0;
	for (const WorkspaceContentEntry& entry : entries) {
		const WorkspaceAttributionEntry* attr = ledger.find(entry.virtualPath);
		const WorkspaceAttributionStatus status = attr ? attr->status : WorkspaceAttributionStatus::Original;
		if (filterMode == 0 && status != WorkspaceAttributionStatus::NeedsReview) {
			continue;
		}
		if (filterMode == 2 && status != WorkspaceAttributionStatus::Verified) {
			continue;
		}
		if (filterMode == 3 && status != WorkspaceAttributionStatus::Original) {
			continue;
		}
		const QString author = attr ? attr->author : QString();
		const QString license = attr ? attr->license : QString();
		const QString notes = attr ? attr->notes : QString();
		QString detail;
		if (!author.isEmpty() || !license.isEmpty()) {
			QStringList parts;
			if (!author.isEmpty()) { parts << author; }
			if (!license.isEmpty()) { parts << license; }
			detail = parts.join(QStringLiteral(" · "));
		} else if (!notes.isEmpty()) {
			detail = notes;
		} else {
			detail = entry.virtualPath;
		}
		auto* item = new QListWidgetItem(studioIcon(categoryIconName(entry.category),
			status == WorkspaceAttributionStatus::NeedsReview ? StudioIconTone::Warning
				: status == WorkspaceAttributionStatus::Verified ? StudioIconTone::Success : StudioIconTone::Muted),
			entry.virtualPath, m_workspaceCreditsList);
		item->setData(Qt::UserRole, entry.virtualPath);
		item->setData(WorkspaceItemRole::Title, entry.virtualPath);
		item->setData(WorkspaceItemRole::Detail, detail);
		item->setData(WorkspaceItemRole::BadgeText, workspaceAttributionStatusDisplayName(status));
		item->setData(WorkspaceItemRole::BadgeState, attributionBadgeState(status));
		item->setToolTip(tr("%1\nStatus: %2\nAuthor: %3\nLicence: %4\nNotes: %5")
			.arg(entry.virtualPath, workspaceAttributionStatusDisplayName(status),
				author.isEmpty() ? tr("(none)") : author, license.isEmpty() ? tr("(none)") : license,
				notes.isEmpty() ? tr("(none)") : notes));
		++shown;
	}
	if (shown == 0) {
		const QString msg = filterMode == 0
			? tr("All workspace assets have cleared credits and licence checks.")
			: tr("No workspace files match this credits filter.");
		auto* empty = new QListWidgetItem(msg, m_workspaceCreditsList);
		empty->setFlags(Qt::NoItemFlags);
	}
	populateCreditsEditorFromSelection();
}

void ApplicationShell::populateCreditsEditorFromSelection()
{
	const QScopedValueRollback<bool> guard(m_updatingCreditsEditor, true);
	const bool active = m_activeManagedWorkspace.has_value();
	const QList<QListWidgetItem*> selected = m_workspaceCreditsList ? m_workspaceCreditsList->selectedItems() : QList<QListWidgetItem*> {};
	bool hasSelectable = false;
	QString firstPath;
	for (const QListWidgetItem* item : selected) {
		if (!item->data(Qt::UserRole).toString().isEmpty()) {
			hasSelectable = true;
			firstPath = item->data(Qt::UserRole).toString();
			break;
		}
	}
	for (QWidget* w : QVector<QWidget*> {m_workspaceCreditsAuthor, m_workspaceCreditsLicense, m_workspaceCreditsUrl, m_workspaceCreditsNotes,
			 m_workspaceCreditsMarkVerifiedBtn, m_workspaceCreditsMarkOriginalBtn, m_workspaceCreditsMarkPendingBtn}) {
		if (w) {
			w->setEnabled(active && hasSelectable);
		}
	}
	if (!active || !hasSelectable) {
		if (m_workspaceCreditsAuthor) { m_workspaceCreditsAuthor->clear(); }
		if (m_workspaceCreditsLicense) { m_workspaceCreditsLicense->setCurrentText(QString()); }
		if (m_workspaceCreditsUrl) { m_workspaceCreditsUrl->clear(); }
		if (m_workspaceCreditsNotes) { m_workspaceCreditsNotes->clear(); }
		return;
	}
	WorkspaceAttributionLedger ledger;
	loadWorkspaceAttributions(*m_activeManagedWorkspace, &ledger);
	if (const WorkspaceAttributionEntry* entry = ledger.find(firstPath)) {
		if (m_workspaceCreditsAuthor) { m_workspaceCreditsAuthor->setText(entry->author); }
		if (m_workspaceCreditsLicense) { m_workspaceCreditsLicense->setCurrentText(entry->license); }
		if (m_workspaceCreditsUrl) { m_workspaceCreditsUrl->setText(entry->sourceUrl); }
		if (m_workspaceCreditsNotes) {
			m_workspaceCreditsNotes->setText(entry->notes);
			m_workspaceCreditsNotes->setCursorPosition(0);
		}
	} else {
		if (m_workspaceCreditsAuthor) { m_workspaceCreditsAuthor->clear(); }
		if (m_workspaceCreditsLicense) { m_workspaceCreditsLicense->setCurrentText(QStringLiteral("Original / Own Work")); }
		if (m_workspaceCreditsUrl) { m_workspaceCreditsUrl->clear(); }
		if (m_workspaceCreditsNotes) { m_workspaceCreditsNotes->clear(); }
	}
}

} // namespace slopstudio
