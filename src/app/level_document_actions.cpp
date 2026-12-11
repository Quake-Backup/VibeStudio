#include "app/application_shell.h"
#include "app/level_document_dialog.h"
#include "app/material_workbench.h"
#include "core/package_copy.h"
#include "core/package_copy_store.h"
#include "app/map_viewport.h"
#include "app/studio_progress.h"
#include "app/ui_primitives.h"

#include <QCloseEvent>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QEventLoop>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStatusBar>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextDocument>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>

namespace slopstudio
{
namespace
{
QString mapWriteIdentity(const QString& path)
{
	if (path.isEmpty()) {
		return {};
	}
	const QFileInfo info(path);
	QString identity = QDir::cleanPath(info.canonicalFilePath().isEmpty() ? info.absoluteFilePath() : info.canonicalFilePath());
#ifdef Q_OS_WIN
	identity = identity.toCaseFolded();
#endif
	return identity;
}
bool isTemporaryPackageCopyPath(const QString& path, const PackageCopySession* copies)
{
	return copies && copies->isValid() && packageCopyStorageContainsPath(copies->path(), path);
}

// Closing requests cancellation but keeps the parent modal until the worker
// acknowledges it. No edit or second save can race the snapshot being saved.
class MapSaveProgress final : public QDialog
{
public:
	using QDialog::QDialog;
	std::function<void()> cancel;
	void reject() override
	{
		if (cancel) {
			cancel();
		}
	}

protected:
	void closeEvent(QCloseEvent* event) override
	{
		reject();
		event->ignore();
	}
};
} // namespace

void ApplicationShell::retireLevelRecovery()
{
	if (m_levelRecoveryWriter) {
		m_levelRecoveryWriter->retire();
	}

}

void ApplicationShell::adoptLevelMapDocument(LevelMapDocument document)
{
	retireLevelRecovery();
	m_levelMapDocument = std::move(document);
	m_levelMapDocument.insertionVisibility = m_levelControls.insertionVisibility;
	++m_levelMapLoadSerial;
	m_levelPackAutoDetect = true;
	m_levelPackResolvedKey.clear();
	m_leakTrailPath.clear();
	m_levelMapViewportKey.clear();
	m_levelMapViewportSourceKey.clear();
	if (m_levelMapViewport) {
		m_levelMapViewport->clearDocument();
	}
	if (m_levelMapPath) {
		m_levelMapPath->setText(m_levelMapDocument.sourcePath);
	}
	if (m_levelMapName && m_levelMapDocument.format == LevelMapFormat::DoomWad) {
		m_levelMapName->setEditText(m_levelMapDocument.mapName);
	}
	// The profile last run from Levels for this game, else the format's own.
	selectLevelCompilerProfileForMap();
	registerWatchedDocument(m_levelMapDocument.sourcePath, DocumentWatchRole::LevelMap, m_levelMapDocument.mapName);
	refreshLevelMapNameChoices();
	refreshLevelMapWorkbench();
	refreshSurfaceStates();
	setMode(StudioMode::Levels);
	if (m_levelViewLayout != LevelViewLayout::Single2D && !levelMap3DShowing()) {
		applyLevelViewLayout(m_levelViewLayout);
	}
}

bool ApplicationShell::createLevelDocument(const LevelMapCreateRequest& request, QString* error)
{
	LevelMapDocument document;
	if (!createLevelMap(request, &document, error)) {
		return false;
	}
	if (!confirmLevelMapEditsHandled(tr("Save before creating another map?"))) {
		return false;
	}
	adoptLevelMapDocument(std::move(document));
	setActiveLevelGamePack(request.game, request.modPacks, false, true);
	statusBar()->showMessage(tr("Created %1. Choose Save to set its file location.").arg(m_levelMapDocument.mapName));
	return true;
}

void ApplicationShell::newLevelMapFromUi()
{
	NewLevelMapDialog dialog(this);
	if (m_activeManagedWorkspace && !m_activeManagedWorkspace->gamePackId.isEmpty()) {
		dialog.setInitialPacks(m_activeManagedWorkspace->gamePackId, m_activeManagedWorkspace->modPackIds);
	}
	if (dialog.exec() != QDialog::Accepted) {
		return;
	}
	QString error;
	if (!createLevelDocument(dialog.request(), &error) && !error.isEmpty()) {
		statusBar()->showMessage(error);
	}
}

bool ApplicationShell::saveLevelDocument(const QString& path, bool overwrite, QString* error)
{
	if (error) {
		error->clear();
	}
	const QString target = mapWriteIdentity(path);
	const auto blocked = [&](const QString& message) {
		if (error) {
			*error = message;
		}
		statusBar()->showMessage(message);
		return false;
	};
	if (isTemporaryPackageCopyPath(path, m_sessionCopies.get())) {
		return blocked(tr("Temporary package copies are removed when the studio closes. Choose a project or another permanent folder."));
	}
	for (const auto& tab : m_codeTabs) {
		if (mapWriteIdentity(tab.path) == target && tab.document && tab.document->isModified()) {
			return blocked(tr("The same file has unsaved Code edits. Save the map to another path or resolve those edits first."));
		}
	}
	const bool sharedPackage = m_packageArchive.isOpen() && mapWriteIdentity(m_packageArchive.sourcePath()) == target;
	if (sharedPackage && (!m_packageStaging.operations().isEmpty() || m_packageSaveRunning || m_packageReadRunning || m_packageExtractionRunning)) {
		return blocked(tr(
			"This WAD has staged changes or an active package operation. Save the map to another path or finish that package work first."));
	}
	// Adopt the save and refresh other clean views before their watcher can
	// mistake our write for an outside edit during the modal event loop.
	const QSignalBlocker watcherBlocker(m_documentWatchTimer);
	m_levelMapState->setState(OperationState::Running, tr("Saving"));
	LevelDocumentSaveRequest request;
	request.path = path;
	request.overwrite = overwrite;
	MapSaveProgress progress(this);
	progress.setWindowTitle(tr("Save Map"));
	progress.setWindowModality(Qt::WindowModal);
	progress.setAccessibleName(progress.windowTitle());
	auto* layout = new QVBoxLayout(&progress);
	auto* label = new QLabel(tr("Saving %1").arg(QDir::toNativeSeparators(path)));
	label->setWordWrap(true);
	layout->addWidget(label);
	auto* bar = new QProgressBar;
	bar->setRange(0, 0);
	bar->setAccessibleName(tr("Saving map"));
	layout->addWidget(bar);
	auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
	layout->addWidget(buttons);
	LevelMapSaveReport report;
	const auto snapshot = m_levelMapDocument;
	request.isCancelled = []() { return QThread::currentThread()->isInterruptionRequested(); };
	auto* worker = QThread::create([snapshot, request, &report]() { report = writeLevelDocument(snapshot, request); });
	progress.cancel = [&]() {
		worker->requestInterruption();
		buttons->setEnabled(false);
		label->setText(tr("Cancelling map save…"));
	};
	connect(buttons, &QDialogButtonBox::rejected, &progress, &QDialog::reject);
	bool finished = false;
	QEventLoop events;
	connect(worker, &QThread::finished, &progress, [&]() {
		finished = true;
		if (progress.isVisible()) {
			progress.accept();
		}
		events.quit();
	});
	const int workToken = studioWorkTracker().begin(tr("Saving %1").arg(QFileInfo(path).fileName()));
	// Fast saves complete without flashing a modal dialog; slower writes show
	// the cancellable progress dialog after a short delay.
	QTimer::singleShot(200, &progress, [&]() {
		if (!finished) {
			progress.open();
		}
	});
	worker->start();
	if (!finished) {
		events.exec();
	}
	worker->wait();
	studioWorkTracker().end(workToken);
	delete worker;
	if (!report.succeeded()) {
		const QString message = report.errors.join(QStringLiteral("; "));
		if (error) {
			*error = message;
		}
		m_levelMapState->setState(OperationState::Failed, tr("Save failed"));
		m_levelMapState->setDetail(message);
		recordActivity(tr("Level map save failed"), path, QStringLiteral("level-map"), OperationState::Failed, message);
		statusBar()->showMessage(message);
		return false;
	}
	const QString previousSourceKey = QStringLiteral("%1|%2").arg(snapshot.sourcePath,snapshot.mapName);
	const bool unchangedDuringSave = m_levelMapDocument.revision == snapshot.revision
		&& m_levelMapDocument.sourcePath == snapshot.sourcePath
		&& m_levelMapDocument.mapName == snapshot.mapName;
	const bool preserveViewport = m_levelMapViewportSourceKey == previousSourceKey && unchangedDuringSave;
	if (unchangedDuringSave) {
		adoptLevelDocumentSave(&m_levelMapDocument, report);
	} else {
		// Newer edits arrived while the modal save dialog ran: keep the new
		// file binding and hash without marking the newer revision saved.
		m_levelMapDocument.sourcePath = report.outputPath;
		m_levelMapDocument.outputPath = report.outputPath;
		m_levelMapDocument.sourceContentHash = report.contentHash;
		m_levelMapDocument.sceneStorage = report.sceneStorage;
		if (m_levelMapDocument.format != LevelMapFormat::DoomWad) {
			m_levelMapDocument.mapName = QFileInfo(report.outputPath).fileName();
		}
		m_levelMapDocument.savedUndoDepth = -1;
		m_levelMapDocument.editState = QStringLiteral("modified");
	}
	if (preserveViewport) {
		// First save / Save As rebinds this document. Keep its component picks,
		// tool and camera just as for an ordinary edit; draft publication still
		// checks the changed save identity and cancels any pending gesture.
		m_levelMapViewportSourceKey = QStringLiteral("%1|%2").arg(m_levelMapDocument.sourcePath,m_levelMapDocument.mapName);
	}
	copyLevelBookmarksAfterSave();
	for (int index = 0; index < m_codeTabs.size(); ++index) {
		if (mapWriteIdentity(m_codeTabs.at(index).path) == target) {
			reloadCodeTab(index);
		}
	}
	if (sharedPackage) {
		loadPackagePath(report.outputPath);
	}
	retireLevelRecovery();
	m_levelMapPath->setText(report.outputPath);
	m_levelMapNamesPath.clear();
	refreshLevelMapNameChoices();
	registerWatchedDocument(report.outputPath, DocumentWatchRole::LevelMap, m_levelMapDocument.mapName);
	m_settings.recordRecentFile(QStringLiteral("map"), report.outputPath);
	recordActivity(tr("Level map saved"), report.outputPath, QStringLiteral("level-map"),
				   report.warnings.isEmpty() ? OperationState::Completed : OperationState::Warning, levelMapSaveReportText(report),
				   report.warnings);
	refreshLevelMapWorkbench();
	refreshSurfaceStates();
	notifyActiveWorkspaceContentChanged(report.outputPath);
	statusBar()->showMessage(m_levelBookmarkError.isEmpty() ? tr("Saved %1").arg(QDir::toNativeSeparators(report.outputPath))
		: tr("Map saved. Saved views need attention: %1").arg(m_levelBookmarkError));
	return true;
}

bool ApplicationShell::saveLevelMapFromUi()
{
	if (m_levelMapDocument.format == LevelMapFormat::Unknown) {
		return false;
	}
	const QString path = m_levelMapDocument.sourcePath;
	if (path.isEmpty() || isTemporaryPackageCopyPath(path, m_sessionCopies.get())) {
		return saveLevelMapAsFromUi();
	}
	return saveLevelDocument(path, true);
}

bool ApplicationShell::saveLevelMapAsFromUi()
{
	if (m_levelMapDocument.format == LevelMapFormat::Unknown) {
		return false;
	}
	const QString suffix = m_levelMapDocument.format == LevelMapFormat::DoomWad ? QStringLiteral("wad") : QStringLiteral("map");
	QString directory =
		m_levelMapDocument.sourcePath.isEmpty() ? m_settings.currentProjectPath() : QFileInfo(m_levelMapDocument.sourcePath).absolutePath();
	if (m_levelMapDocument.sourcePath.isEmpty() && m_activeManagedWorkspace && !m_activeManagedWorkspace->contentPath.isEmpty()) {
		const QString mapsDir = QDir(m_activeManagedWorkspace->contentPath).filePath(QStringLiteral("maps"));
		QDir().mkpath(mapsDir);
		directory = mapsDir;
	}
	if (isTemporaryPackageCopyPath(directory, m_sessionCopies.get())) {
		const QString packageDirectory = m_packageArchive.isOpen() && !m_packageArchive.sourcePath().isEmpty()
			? QFileInfo(m_packageArchive.sourcePath()).absolutePath() : QString();
		const QStringList candidates{m_settings.currentProjectPath(), packageDirectory,
			QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation), QDir::homePath()};
		directory.clear();
		for (const QString& candidate : candidates) {
			if (!candidate.isEmpty() && QFileInfo(candidate).isDir() && !isTemporaryPackageCopyPath(candidate, m_sessionCopies.get())) {
				directory = QFileInfo(candidate).absoluteFilePath();
				break;
			}
		}
	}
	const QString basename = m_levelMapDocument.sourcePath.isEmpty()
								 ? m_levelMapDocument.mapName
								 : QFileInfo(m_levelMapDocument.sourcePath).completeBaseName() + QStringLiteral("-edited");
	const QString suggested = QDir(directory).filePath(basename + QLatin1Char('.') + suffix);
	if (suffix == QStringLiteral("wad")) {
		const QString output = QFileDialog::getSaveFileName(this, tr("Save Level Map As"), suggested, tr("Doom WAD (*.wad)"));
		// QFileDialog has already confirmed replacement of an existing destination.
		return !output.isEmpty() && saveLevelDocument(output, true);
	}
	// The second type also writes the layers and groups as TrenchBroom's
	// func_group entities, so TrenchBroom opens the map with the same groups
	// (core/level_scene_trenchbroom.h). Later saves keep the choice.
	const QString plainType = tr("Level map (*.map)");
	const QString trenchBroomType = tr("Level map with TrenchBroom groups (*.map)");
	QString chosenType = m_levelMapDocument.sceneStorage == LevelSceneStorage::TrenchBroom ? trenchBroomType : plainType;
	const QString output =
		QFileDialog::getSaveFileName(this, tr("Save Level Map As"), suggested, plainType + QStringLiteral(";;") + trenchBroomType, &chosenType);
	if (output.isEmpty()) {
		return false;
	}
	const LevelSceneStorage previous = m_levelMapDocument.sceneStorage;
	m_levelMapDocument.sceneStorage = chosenType == trenchBroomType ? LevelSceneStorage::TrenchBroom : LevelSceneStorage::SlopStudio;
	if (!saveLevelDocument(output, true)) {
		m_levelMapDocument.sceneStorage = previous;
		return false;
	}
	return true;
}

void ApplicationShell::checkpointLevelDocument()
{
	if (m_levelRecoveryWriter && m_settings.levelRecoveryEnabled() && m_levelRecoveryWriter->checkpoint(m_levelMapDocument)) {
		statusBar()->showMessage(tr("Saving map recovery checkpoint…"));
	}
}

bool ApplicationShell::recoverLevelDocument(const QString& path, QString* error)
{
	LevelMapDocument document;
	if (!restoreLevelMapRecovery(path, &document, error)) {
		return false;
	}
	if (!confirmLevelMapEditsHandled(tr("Save before restoring a recovery checkpoint?"))) {
		return false;
	}
	adoptLevelMapDocument(std::move(document));
	// Adopting a map retires this session's checkpoint, and that may be the
	// very record just restored. The restored map is unsaved work, so it gets
	// a checkpoint of its own now rather than at the next minute's tick;
	// quietly, since the message below is the one to read.
	if (m_levelRecoveryWriter && m_settings.levelRecoveryEnabled() && !m_levelRecoveryWriter->checkpoint(m_levelMapDocument, false)
		&& m_levelRecoveryWriter->busy()) {
		// A write of the map this one replaced is still finishing, and one
		// write runs at a time: ask once more when it has had time to.
		QTimer::singleShot(500, m_levelRecoveryWriter, [this]() {
			if (m_settings.levelRecoveryEnabled()) {
				m_levelRecoveryWriter->checkpoint(m_levelMapDocument, false);
			}
		});
	}
	statusBar()->showMessage(tr("Recovery opened. Review the map and save to keep it."));
	return true;
}

bool ApplicationShell::canRevertLevelMap() const
{
	return m_levelMapDocument.format != LevelMapFormat::Unknown
		&& !m_levelMapDocument.sourcePath.isEmpty()
		&& !isTemporaryPackageCopyPath(m_levelMapDocument.sourcePath, m_sessionCopies.get())
		&& QFileInfo::exists(m_levelMapDocument.sourcePath);
}

bool ApplicationShell::revertLevelDocument(bool confirm, QString* error)
{
	if (error) {
		error->clear();
	}
	const auto fail = [&](const QString& message) {
		if (error) {
			*error = message;
		}
		statusBar()->showMessage(message, 5000);
		return false;
	};
	if (m_levelMapDocument.format == LevelMapFormat::Unknown) {
		return fail(tr("Open a map before reverting it."));
	}
	const QString path = m_levelMapDocument.sourcePath;
	if (path.isEmpty() || isTemporaryPackageCopyPath(path, m_sessionCopies.get())) {
		return fail(tr("This map has no saved file on disk to revert to."));
	}
	if (!QFileInfo::exists(path)) {
		return fail(tr("The saved map file no longer exists on disk: %1").arg(QDir::toNativeSeparators(path)));
	}
	if (confirm && levelMapHasUnsavedEdits()
		&& !confirmDestructiveAction(tr("Revert Map"),
			tr("Discard unsaved edits to %1 and reload it from disk? Undo cannot bring them back.").arg(m_levelMapDocument.mapName),
			tr("Revert"))) {
		return false;
	}
	const QSignalBlocker watcherBlocker(m_documentWatchTimer);
	LevelMapLoadRequest loadRequest;
	loadRequest.path = path;
	if (m_levelMapDocument.format == LevelMapFormat::DoomWad) {
		loadRequest.mapName = m_levelMapDocument.mapName;
	}
	loadRequest.engineHint = m_levelMapDocument.engineFamily;
	LevelMapDocument reloaded;
	QString loadError;
	if (!loadLevelMap(loadRequest, &reloaded, &loadError)) {
		return fail(tr("Could not reload %1: %2").arg(QFileInfo(path).fileName(), loadError));
	}
	adoptLevelMapDocument(std::move(reloaded));
	recordActivity(tr("Level map reverted"), path, QStringLiteral("level-map"), OperationState::Completed, tr("Reloaded from disk"));
	statusBar()->showMessage(tr("Reverted %1 from disk.").arg(QFileInfo(path).fileName()), 4000);
	return true;
}

bool ApplicationShell::revertLevelMapFromUi()
{
	return revertLevelDocument(true);
}

void ApplicationShell::notifyLooseAssetSaved(const QString& savedPath)
{
	if (savedPath.trimmed().isEmpty()) {
		return;
	}
	const auto pathInsideRoot = [](const QString& filePath, const QString& rootPath) {
		if (rootPath.trimmed().isEmpty()) {
			return false;
		}
		const QString cleanFile = mapWriteIdentity(filePath);
		const QString cleanRoot = mapWriteIdentity(rootPath);
		if (cleanFile.isEmpty() || cleanRoot.isEmpty()) {
			return false;
		}
		if (cleanFile == cleanRoot) {
			return true;
		}
		const QString prefix = cleanRoot.endsWith(QLatin1Char('/')) ? cleanRoot : cleanRoot + QLatin1Char('/');
		return cleanFile.startsWith(prefix);
	};

	const bool inFolderPackage = m_packageArchive.isOpen() && m_packageArchive.format() == PackageArchiveFormat::Folder
		&& pathInsideRoot(savedPath, m_packageArchive.sourcePath());
	const bool inProject = !m_settings.currentProjectPath().isEmpty() && pathInsideRoot(savedPath, m_settings.currentProjectPath());
	const bool inMapFolder = !m_levelMapDocument.sourcePath.isEmpty()
		&& pathInsideRoot(savedPath, QFileInfo(m_levelMapDocument.sourcePath).absolutePath());
	if (!inFolderPackage && !inProject && !inMapFolder) {
		return;
	}

	++m_levelPreviewReload;
	m_levelPackagePreviewKey.clear();
	refreshLevelAssetBrowsers();
	refreshLevelViewFilterMaterials();
	if (m_levelMapDocument.format != LevelMapFormat::Unknown) {
		refreshLevelTextureAudit();
		refreshLevelMap3D();
	}
	if (m_materialWorkbench) {
		m_materialWorkbench->noteFileChanged(savedPath);
	}
}

void ApplicationShell::recoverLevelMapFromUi()
{
	const QString path = chooseLevelMapRecovery(this, levelMapRecoveryDirectory());
	if (path.isEmpty()) {
		return;
	}
	QString error;
	if (!recoverLevelDocument(path, &error) && !error.isEmpty()) {
		statusBar()->showMessage(error);
	}
}

} // namespace slopstudio
