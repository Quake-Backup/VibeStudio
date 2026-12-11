// The Code page's tabs as a set: saving one without bringing it forward,
// Save All, closing several at once with one question, Reopen Closed File,
// Revert File, the language a tab is read as, the caret and language
// readouts, the views the session keeps, the questions asked before a build
// reads files from disk, and package entries whose Save stages them back into
// the open package.

#include "app/application_shell.h"

#include "app/code_editor.h"
#include "app/code_files_panel.h"
#include "app/code_language_panel.h"
#include "app/studio_actions.h"
#include "app/studio_icons.h"
#include "app/studio_layout.h"
#include "app/syntax_highlight.h"
#include "core/asset_tools.h"
#include "core/code_files.h"
#include "core/package_staging.h"
#include "core/release_script_refs.h"

#include <QAction>
#include <QClipboard>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QScopeGuard>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QStatusBar>
#include <QTabBar>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <QLocale>

#include <algorithm>
#include <utility>

namespace slopstudio {
namespace {

// About twenty closed tabs can come back, newest first.
constexpr int kClosedCodeTabLimit = 20;
// The session's views are written this long after the last tab change.
constexpr int kCodeSessionViewDelayMs = 1500;
// A question lists this many files by name, then says how many more.
constexpr int kListedFileLimit = 12;

QString nativeCodePath(const QString& path)
{
	return QDir::toNativeSeparators(path);
}

bool sameCodePath(const QString& left, const QString& right)
{
	if (left.isEmpty() || right.isEmpty()) {
		return false;
	}
	QString a = QFileInfo(left).canonicalFilePath();
	QString b = QFileInfo(right).canonicalFilePath();
	if (a.isEmpty() || b.isEmpty()) {
		a = QDir::cleanPath(QFileInfo(left).absoluteFilePath());
		b = QDir::cleanPath(QFileInfo(right).absoluteFilePath());
	}
#ifdef Q_OS_WIN
	return a.compare(b, Qt::CaseInsensitive) == 0;
#else
	return a == b;
#endif
}

// Whether path lies inside folder (the folder itself excluded).
bool codePathInside(const QString& path, const QString& folder)
{
	if (path.isEmpty() || folder.isEmpty()) {
		return false;
	}
	const QString file = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
	QString root = QDir::cleanPath(QFileInfo(folder).absoluteFilePath());
	if (!root.endsWith(QLatin1Char('/'))) {
		root += QLatin1Char('/');
	}
#ifdef Q_OS_WIN
	return file.startsWith(root, Qt::CaseInsensitive);
#else
	return file.startsWith(root);
#endif
}

// The arrow and page keys in a filter field move through the list under it.
class ListKeysFromField final : public QObject {
public:
	ListKeysFromField(QListWidget* list, QObject* parent)
		: QObject(parent)
		, m_list(list)
	{
	}

protected:
	bool eventFilter(QObject* watched, QEvent* event) override
	{
		if (event->type() == QEvent::KeyPress) {
			const int key = static_cast<QKeyEvent*>(event)->key();
			if (key == Qt::Key_Down || key == Qt::Key_Up || key == Qt::Key_PageDown || key == Qt::Key_PageUp) {
				QCoreApplication::sendEvent(m_list, event);
				return true;
			}
		}
		return QObject::eventFilter(watched, event);
	}

private:
	QListWidget* m_list = nullptr;
};

} // namespace

void ApplicationShell::registerCodeTabCommands()
{
	const auto add = [this](const QString& commandId, StudioCommandGroup group, const QString& label, const QString& statusTip,
						 const QString& iconName, bool destructive, std::function<void()> handler) {
		StudioCommandRegistration registration;
		registration.commandId = commandId;
		registration.group = group;
		registration.label = label;
		registration.statusTip = statusTip;
		registration.iconName = iconName;
		registration.destructive = destructive;
		registration.handler = std::move(handler);
		m_commands->registerCommand(registration);
	};
	add(QStringLiteral("code.saveAll"), StudioCommandGroup::File, tr("Save A&ll Files"),
		tr("Save every open file with unsaved changes; an untitled document asks where to go, and a package entry stages into the package."),
		QStringLiteral("save"), false, [this]() { saveAllCodeTabs(); });
	add(QStringLiteral("code.revert"), StudioCommandGroup::File, tr("Re&vert File"),
		tr("Discard the current file's unsaved changes and read it again as it was last saved."), QStringLiteral("undo"), true,
		[this]() { revertCodeTab(m_codeTab); });
	add(QStringLiteral("code.closeAll"), StudioCommandGroup::File, tr("Close All Files"),
		tr("Close every open file, asking once about any with unsaved changes."), QStringLiteral("close"), false,
		[this]() { closeAllCodeTabs(); });
	add(QStringLiteral("code.closeSaved"), StudioCommandGroup::File, tr("Close Saved Files"),
		tr("Close every open file that has no unsaved changes."), QStringLiteral("close"), false, [this]() { closeSavedCodeTabs(); });
	add(QStringLiteral("code.closeToRight"), StudioCommandGroup::File, tr("Close Files to the Right"),
		tr("Close the open files after the current one, asking once about any with unsaved changes."), QStringLiteral("close"), false,
		[this]() { closeCodeTabsToRight(m_codeTab); });
	add(QStringLiteral("code.reopenClosed"), StudioCommandGroup::File, tr("Reopen Closed File"),
		tr("Open the file closed last again, at the caret and view it had."), QStringLiteral("history"), false,
		[this]() { reopenClosedCodeTab(); });
	add(QStringLiteral("code.changeLanguage"), StudioCommandGroup::View, tr("Change &Language Mode…"),
		tr("Choose the language the current file is highlighted and checked as, or go back to the one its name implies."),
		QStringLiteral("code"), false, [this]() { chooseCodeLanguage(); });
	refreshCodeTabCommands();
}

void ApplicationShell::refreshCodeTabCommands()
{
	if (!m_commands) {
		return;
	}
	bool unsaved = false;
	bool saved = false;
	for (int index = 0; index < m_codeTabs.size(); ++index) {
		unsaved = unsaved || codeTabNeedsSaving(index);
		saved = saved || (m_codeTabs.at(index).document && !m_codeTabs.at(index).document->isModified());
	}
	const bool current = hasCodeDocument();
	m_commands->setEnabled(QStringLiteral("code.saveAll"), unsaved);
	m_commands->setEnabled(QStringLiteral("code.closeAll"), !m_codeTabs.isEmpty());
	m_commands->setEnabled(QStringLiteral("code.closeSaved"), saved);
	// Tabs and groups as the active group shows them (code_split_actions.cpp).
	const int tabsInGroup = m_codeTabBar ? m_codeTabBar->count() : 0;
	m_commands->setEnabled(QStringLiteral("code.closeToRight"), current && m_codeTabBar && m_codeTabBar->currentIndex() + 1 < tabsInGroup);
	m_commands->setEnabled(QStringLiteral("code.splitRight"), current);
	m_commands->setEnabled(QStringLiteral("code.moveToOtherGroup"), current && (codeEditorSplit() || tabsInGroup > 1));
	m_commands->setEnabled(QStringLiteral("code.focusOtherGroup"), codeEditorSplit());
	m_commands->setEnabled(QStringLiteral("code.joinGroups"), codeEditorSplit());
	// The tabs changed: the other group's editor follows its file's read-only
	// state, and the row of tabs what shows.
	refreshCodeGroups();
	m_commands->setEnabled(QStringLiteral("code.reopenClosed"), !m_closedCodeTabs.isEmpty());
	m_commands->setEnabled(QStringLiteral("code.revert"), current && m_codeTabs.at(m_codeTab).document->isModified()
		&& (!m_codeTabs.at(m_codeTab).path.isEmpty()));
	m_commands->setEnabled(QStringLiteral("code.changeLanguage"), current);
}

StudioLanguage ApplicationShell::codeTabLanguage(int index) const
{
	if (index < 0 || index >= m_codeTabs.size()) {
		return StudioLanguage::PlainText;
	}
	const CodeTab& tab = m_codeTabs.at(index);
	return tab.languageOverride.isEmpty() ? studioLanguageForPath(tab.path) : studioLanguageFromId(tab.languageOverride);
}

StudioLanguage ApplicationShell::currentCodeLanguage() const
{
	return codeTabLanguage(m_codeTab);
}

bool ApplicationShell::codeTabStagesIntoPackage(int index) const
{
	if (index < 0 || index >= m_codeTabs.size()) {
		return false;
	}
	const CodeTab& tab = m_codeTabs.at(index);
	return tab.packageCopy && !tab.packageVirtualPath.isEmpty() && !tab.packageKey.isEmpty();
}

bool ApplicationShell::codeTabNeedsSaving(int index) const
{
	if (index < 0 || index >= m_codeTabs.size()) {
		return false;
	}
	const CodeTab& tab = m_codeTabs.at(index);
	return tab.document && tab.document->isModified() && tab.source.editable() && (!tab.packageCopy || codeTabStagesIntoPackage(index));
}

QString ApplicationShell::codePackageIdentity() const
{
	return m_packageStaging.isLoaded() ? QDir::cleanPath(QFileInfo(packageOpenPath()).absoluteFilePath()) : QString();
}

// ---------------------------------------------------------------------------
// Saving
// ---------------------------------------------------------------------------

bool ApplicationShell::saveCodeTab(int index)
{
	if (index < 0 || index >= m_codeTabs.size() || !m_codeEditor) {
		statusBar()->showMessage(tr("No file is open in the editor."));
		return false;
	}
	if (m_codeTabs.at(index).path.isEmpty()) {
		// An untitled document has nowhere to go until the user says where; it
		// comes forward where a group shows it.
		revealCodeTab(index);
		return saveCodeFileAsFromUi();
	}
	const CodeTab& tab = m_codeTabs.at(index);
	if (!tab.source.editable()) {
		statusBar()->showMessage(tab.truncated ? tr("Only the start of this file is shown, so it cannot be saved.")
											   : (tab.source.error.isEmpty() ? tr("This file is read-only.") : tab.source.error));
		return false;
	}
	if (tab.packageCopy) {
		if (codeTabStagesIntoPackage(index)) {
			return stageCodeTabIntoPackage(index);
		}
		statusBar()->showMessage(tr("This is a read-only copy of a package entry. Save File As keeps your edits in a file of its own."));
		return false;
	}
	if (m_codeSaveRunning || m_codeProjectReplaceRunning) {
		return false;
	}
	if (levelMapHasUnsavedEdits() && sameCodePath(m_levelMapDocument.sourcePath, tab.path)) {
		statusBar()->showMessage(tr("Save or close the modified map in Levels before saving this file."));
		return false;
	}
	const QScopedValueRollback<bool> saving(m_codeSaveRunning, true);
	prepareCodeDocumentSave(tab.document, tab.path, &m_codeTabs[index].source); // .editorconfig save-time fixes (code_editor.cpp)
	const TextFileDocument source = tab.source;
	QTextDocument* document = tab.document;
	// toPlainText() converts non-breaking spaces and Unicode soft line breaks.
	// Only Qt's paragraph separators belong to the editor's LF representation.
	const QString text = document->toRawText().replace(QChar(0x2029), QLatin1Char('\n'));
	TextFileSaveResult result = saveTextFile(source, text, false);
	if (result.conflict && (!result.currentSha256.isEmpty() || result.canRecreate)) {
		const bool recreate = result.canRecreate;
		QMessageBox question(QMessageBox::Warning, tr("File Changed On Disk"),
			recreate
				? tr("%1 was deleted after it was opened. Recreate it from this tab?\n\nCancel keeps your unsaved edits in the editor.").arg(nativeCodePath(source.path))
				: tr("%1 changed after it was opened. Overwrite the current disk contents with your edited text?\n\nCancel keeps both the disk file and your unsaved edits.").arg(nativeCodePath(source.path)),
			QMessageBox::Cancel, this);
		question.setObjectName(QStringLiteral("codeSaveConflict"));
		question.setTextFormat(Qt::PlainText);
		auto* overwrite = question.addButton(recreate ? tr("Recreate") : tr("Overwrite"), QMessageBox::DestructiveRole);
		overwrite->setObjectName(recreate ? QStringLiteral("recreateCodeFile") : QStringLiteral("overwriteCodeFile"));
		question.setDefaultButton(QMessageBox::Cancel);
		question.exec();
		if (question.clickedButton() != overwrite) {
			return false;
		}
		// Another external change while the question was visible is not approved.
		result = saveTextFile(source, text, false, result.currentSha256, recreate);
	}
	if (!result.succeeded) {
		QMessageBox::warning(this, tr("Save Failed"), tr("%1 could not be written: %2").arg(nativeCodePath(source.path), result.error));
		recordActivity(tr("Save File"), nativeCodePath(source.path), QStringLiteral("code"), OperationState::Failed, result.error);
		return false;
	}
	// The question may have run the event loop: the tab is found again by its
	// document, which stays the same.
	index = codeTabIndexOf(document);
	if (index < 0) {
		return true;
	}
	// Read back in the encoding the file was written in, never detected again:
	// an 8-bit file whose new bytes happen to be valid UTF-8 stays 8-bit.
	TextFileDocument savedSource = decodeTextFileAs(result.outputBytes, source.encoding);
	savedSource.path = source.path;
	savedSource.resolvedPath = source.resolvedPath;
	savedSource.encodingForced = source.encodingForced;
	m_codeTabs[index].source = std::move(savedSource);
	retireCodeRecovery(index);
	{
		// The saved text is the new clean state for undo to return to.
		const QSignalBlocker documentBlocker(document);
		document->setModified(false);
	}
	if (index == m_codeTab) {
		m_codeDirty = false;
	}
	refreshCodeTabLabels();
	if (index == m_codeTab && m_codeStatus) {
		refreshCodeFileStatus(tr("Saved"));
	}
	recordActivity(tr("Save File"), nativeCodePath(source.path), QStringLiteral("code"), OperationState::Completed,
		tr("Wrote %1.").arg(nativeCodePath(source.path)));
	if (m_codeLanguagePanel) {
		m_codeLanguagePanel->documentSaved(source.path, text);
	}
	codeFileSaved(source.path);
	if (index == m_codeTab) {
		refreshCodeDiagnostics();
	}
	refreshCommandEnablement();
	return true;
}

void ApplicationShell::codeFileSaved(const QString& path)
{
	if (path.isEmpty()) {
		return;
	}
	// The studio wrote these bytes itself; the watcher must not report them
	// back as a change made outside the studio. A change declined before is
	// overwritten now, so the next one outside is news again. Its definitions
	// may have moved, so the project's are gathered again when next asked.
	invalidateDefinitionIndex();
	m_documentWatcher.refreshBaseline(path);
	m_ignoredExternalChanges.remove(normalizeDocumentWatchPath(path));
	// A language chosen for the tab outlasts Save As to a new name.
	if (const int tab = codeTabIndexOf(path); tab >= 0 && !m_codeTabs.at(tab).languageOverride.isEmpty()) {
		m_codeTabs[tab].highlighter->setLanguage(codeTabLanguage(tab));
		if (tab == m_codeTab) {
			refreshCodeLanguageReadout();
		}
	}
	// The Files tab updates this one file's row and size (a query on size
	// asks the disk again) rather than scanning the project.
	if (m_codeFilesPanel) {
		m_codeFilesPanel->updateFile(path);
	}
	// A shared map open in Levels follows the file, unless it holds edits of
	// its own (Save refuses that case; a project replace leaves it).
	if (sameCodePath(m_levelMapDocument.sourcePath, path) && !levelMapHasUnsavedEdits()) {
		loadLevelMapPath(path);
	}
	// Entity definitions, Levels materials, Materials and the Script Outline (code_build_actions.cpp).
	noteCodeFileSavedForStudio(path);
	notifyActiveWorkspaceContentChanged(path);
	const QString project = m_settings.currentProjectPath();
	if (!project.isEmpty() && sameCodePath(projectManifestPath(project), path)) {
		// The dashboard ends by refreshing the context panels itself.
		refreshWorkspaceDashboard();
		refreshSetupPanel();
		refreshTexturePaletteSources();
	}
}

bool ApplicationShell::saveAllCodeTabs()
{
	QVector<const QTextDocument*> unsaved;
	for (int index = 0; index < m_codeTabs.size(); ++index) {
		if (codeTabNeedsSaving(index)) {
			unsaved << m_codeTabs.at(index).document;
		}
	}
	if (unsaved.isEmpty()) {
		statusBar()->showMessage(tr("Every open file is saved."), 3000);
		return true;
	}
	// The tab in front stays in front, unless an untitled document comes
	// forward to be named.
	const QTextDocument* front = hasCodeDocument() ? m_codeTabs.at(m_codeTab).document : nullptr;
	const int frontGroup = activeCodeGroup();
	int saved = 0;
	for (const QTextDocument* document : std::as_const(unsaved)) {
		const int index = codeTabIndexOf(document);
		if (index >= 0 && codeTabNeedsSaving(index) && saveCodeTab(index)) {
			++saved;
		}
	}
	// Back in the group the user was in, too.
	if (codeEditorSplit() && activeCodeGroup() != frontGroup) {
		setActiveCodeGroup(frontGroup);
	}
	if (const int back = codeTabIndexOf(front); back >= 0 && back != m_codeTab) {
		activateCodeTab(back);
	}
	refreshCodeTabLabels();
	const int total = static_cast<int>(unsaved.size());
	if (saved == total) {
		statusBar()->showMessage(tr("Saved %n file(s).", nullptr, saved), 4000);
		return true;
	}
	statusBar()->showMessage(tr("Saved %1 of %2 files; the others keep their unsaved changes.").arg(saved).arg(total));
	return false;
}

bool ApplicationShell::stageCodeTabIntoPackage(int index)
{
	if (!codeTabStagesIntoPackage(index)) {
		return false;
	}
	const QString virtualPath = m_codeTabs.at(index).packageVirtualPath;
	const auto refuse = [this, &virtualPath](const QString& message) {
		statusBar()->showMessage(message);
		recordActivity(tr("Stage into Package"), virtualPath, QStringLiteral("code"), OperationState::Failed, message);
		return false;
	};
	if (m_packageSaveRunning || m_packageReadRunning || m_packageExtractionRunning) {
		return refuse(tr("The package is busy; save %1 again when it is idle.").arg(virtualPath));
	}
	if (!m_packageStaging.isLoaded() || codePackageIdentity() != m_codeTabs.at(index).packageKey) {
		return refuse(tr("%1 was opened from a package that is no longer open. Save File As keeps your edits in a file of its own.").arg(virtualPath));
	}
	QTextDocument* document = m_codeTabs.at(index).document;
	const TextFileDocument source = m_codeTabs.at(index).source;
	const QString text = document->toRawText().replace(QChar(0x2029), QLatin1Char('\n'));
	QByteArray bytes;
	QString error;
	if (!encodeTextFile(source, text, &bytes, &error)) {
		QMessageBox::warning(this, tr("Save Failed"), tr("%1 could not be staged: %2").arg(virtualPath, error));
		return refuse(error);
	}
	// Another surface may have staged this entry since it was opened here,
	// such as Materials or a replace on Packages.
	QByteArray current;
	QString readError;
	if (packageViewArchive().readEntryBytes(virtualPath, &current, &readError) && current != source.originalBytes) {
		QMessageBox question(QMessageBox::Warning, tr("Package Entry Changed"),
			tr("%1 changed in the package after it was opened here. Replace it with your edited text?\n\nCancel keeps both the package and your unsaved edits.").arg(virtualPath),
			QMessageBox::Cancel, this);
		question.setObjectName(QStringLiteral("codePackageConflict"));
		question.setTextFormat(Qt::PlainText);
		auto* replace = question.addButton(tr("Replace"), QMessageBox::DestructiveRole);
		replace->setObjectName(QStringLiteral("replacePackageEntry"));
		question.setDefaultButton(QMessageBox::Cancel);
		question.exec();
		if (question.clickedButton() != replace) {
			return false;
		}
		index = codeTabIndexOf(document);
		if (index < 0 || !m_packageStaging.isLoaded() || codePackageIdentity() != m_codeTabs.at(index).packageKey) {
			return refuse(tr("The package changed while the question was open. Save %1 again.").arg(virtualPath));
		}
	}
	// A WAD takes lumps: a Doom WAD's script lumps (DECORATE, MAPINFO, ...)
	// sit outside the flat, patch and sprite namespaces; a texture WAD has
	// none.
	const bool wad = m_packageStaging.sourceFormat() == PackageArchiveFormat::Wad;
	const QString magic = m_packageStaging.sourceWadMagic().toUpper();
	const QString lumpNamespace = magic == QStringLiteral("PWAD") || magic == QStringLiteral("IWAD") ? QStringLiteral("global") : QString();
	const bool staged = wad ? m_packageStaging.addWadBytes(bytes, QFileInfo(virtualPath).fileName(), lumpNamespace, 0, true, &error)
							: m_packageStaging.addBytes(bytes, virtualPath, &error, PackageStageConflictResolution::ReplaceExisting);
	if (!staged) {
		QMessageBox::warning(this, tr("Save Failed"), tr("%1 could not be staged into the package: %2").arg(virtualPath, error));
		return refuse(error);
	}
	TextFileDocument stagedSource = decodeTextFileAs(bytes, source.encoding);
	stagedSource.path = source.path;
	stagedSource.resolvedPath = source.resolvedPath;
	stagedSource.encodingForced = source.encodingForced;
	CodeTab& tab = m_codeTabs[index];
	tab.source = std::move(stagedSource);
	tab.packageNote = tr("Staged into %1: package save pending").arg(QFileInfo(m_packageArchive.sourcePath()).fileName());
	retireCodeRecovery(index);
	{
		const QSignalBlocker documentBlocker(document);
		document->setModified(false);
	}
	if (index == m_codeTab) {
		m_codeDirty = false;
	}
	refreshPackageStagingSummary();
	syncMaterialWorkbench();
	// What reads the package (the Levels materials, Materials) follows as it
	// does after any Code write; the copy on disk itself is unchanged.
	codeFileSaved(m_codeTabs.at(index).path);
	recordActivity(tr("Code staged"), virtualPath, QStringLiteral("code"), OperationState::Warning, tr("Package save pending"));
	refreshCodeTabLabels();
	if (index == m_codeTab && m_codeStatus) {
		refreshCodeFileStatus(tr("Staged"));
	}
	statusBar()->showMessage(tr("Staged %1 into the package. Save the package to write it.").arg(virtualPath), 6000);
	refreshCommandEnablement();
	return true;
}

QString ApplicationShell::codeSaveAsInitialPath(int index) const
{
	if (index < 0 || index >= m_codeTabs.size()) {
		return {};
	}
	const CodeTab& tab = m_codeTabs.at(index);
	if (!tab.path.isEmpty() && !tab.packageCopy) {
		return tab.path;
	}
	QString folder = m_settings.currentProjectPath();
	if (folder.isEmpty()) {
		// Never the process's working directory.
		folder = tab.path.isEmpty() || tab.packageCopy ? QDir::homePath() : QFileInfo(tab.path).absolutePath();
	}
	// A package entry goes back where it lives in the package, under the project.
	const QString name = tab.packageCopy && !tab.packageVirtualPath.isEmpty() ? tab.packageVirtualPath
		: (tab.path.isEmpty() ? (tab.suggestedName.isEmpty() ? QStringLiteral("untitled.txt") : tab.suggestedName) : QFileInfo(tab.path).fileName());
	return QDir(folder).filePath(name);
}

void ApplicationShell::revealCodeTabInPackages(int index)
{
	if (index < 0 || index >= m_codeTabs.size() || m_codeTabs.at(index).packageVirtualPath.isEmpty()) {
		return;
	}
	if (codePackageIdentity() != m_codeTabs.at(index).packageKey && !m_codeTabs.at(index).packageKey.isEmpty()) {
		statusBar()->showMessage(tr("The package this copy came from is no longer open."));
		return;
	}
	revealPackageEntry(m_codeTabs.at(index).packageVirtualPath);
}

bool ApplicationShell::openPackageEntryInCode(const QString& virtualPath, qsizetype entryIndex)
{
	const QFileInfo entry(virtualPath);
	const QString suffix = entry.suffix().toLower();
	const bool wad = m_packageArchive.format() == PackageArchiveFormat::Wad;
	// WAD lumps have no extension: DECORATE, ZSCRIPT, MAPINFO and SNDINFO are
	// known by name.
	const QString lumpLanguage = wad ? scriptLanguageForLump(entry.fileName()) : QString();
	const bool text = assetPreviewKindForPath(virtualPath) == AssetPreviewKind::Text
		|| (!suffix.isEmpty() && isCodeFileCandidate(virtualPath)) || entry.fileName().compare(QStringLiteral("progs.src"), Qt::CaseInsensitive) == 0
		|| suffix == QStringLiteral("map") || suffix == QStringLiteral("shader") || suffix == QStringLiteral("mtr")
		|| suffix == QStringLiteral("def") || suffix == QStringLiteral("fgd") || suffix == QStringLiteral("ent") || !lumpLanguage.isEmpty();
	if (!text) {
		return false;
	}
	// The entries of a folder opened as a package are files on disk: the file
	// itself opens, unless the package has staged a change to it.
	if (m_packageArchive.format() == PackageArchiveFormat::Folder) {
		const QString file = QDir(m_packageArchive.sourcePath()).filePath(virtualPath);
		bool staged = false;
		for (const PackageStageOperation& operation : m_packageStaging.operations()) {
			staged = staged || operation.virtualPath.compare(virtualPath, Qt::CaseInsensitive) == 0
				|| operation.targetVirtualPath.compare(virtualPath, Qt::CaseInsensitive) == 0;
		}
		if (!staged && QFileInfo(file).isFile()) {
			openDroppedPath(file);
			statusBar()->showMessage(tr("Opened %1 from the folder package.").arg(nativeCodePath(file)));
			return true;
		}
	}
	// Whether the entry's path names it alone: only then can Save put the
	// edited text back in its place.
	int occurrences = 0;
	for (const PackageEntry& candidate : packageViewArchive().entries()) {
		occurrences += candidate.virtualPath.compare(virtualPath, Qt::CaseInsensitive) == 0 ? 1 : 0;
	}
	const QString identity = codePackageIdentity();
	const QString copy = extractPackageEntryCopy(virtualPath, entryIndex);
	if (copy.isEmpty()) {
		return true;
	}
	const QString packageName = QFileInfo(m_packageArchive.sourcePath()).fileName();
	openDroppedPath(copy);
	if (const int tab = codeTabIndexOf(copy); currentMode() == StudioMode::Code && tab >= 0) {
		CodeTab& opened = m_codeTabs[tab];
		opened.packageCopy = true;
		opened.packageVirtualPath = virtualPath;
		// A path the package holds more than once cannot be staged by path.
		opened.packageKey = occurrences == 1 ? identity : QString();
		const bool stages = codeTabStagesIntoPackage(tab);
		opened.packageNote = stages ? tr("Copy of an entry in %1: Save stages it into the package").arg(packageName)
									: tr("Read-only copy from %1").arg(packageName);
		opened.packageTooltip = tr("%1 in %2").arg(virtualPath, nativeCodePath(m_packageArchive.sourcePath()));
		if (!lumpLanguage.isEmpty() && opened.languageOverride.isEmpty()) {
			const StudioLanguage language = studioLanguageFromId(lumpLanguage);
			if (studioLanguageId(language) == lumpLanguage) {
				opened.languageOverride = lumpLanguage;
				opened.highlighter->setLanguage(language);
			}
		}
		m_codeTab = -1;
		activateCodeTab(tab);
		refreshCodeTabLabels();
		statusBar()->showMessage(stages ? tr("Opened %1 from %2. Save stages your edits into the package.").arg(virtualPath, packageName)
										: tr("Opened a read-only copy of %1 from %2.").arg(virtualPath, packageName));
		return true;
	}
	statusBar()->showMessage(tr("Opened a temporary copy of %1 from %2.").arg(virtualPath, packageName));
	return true;
}

// ---------------------------------------------------------------------------
// Questions about unsaved files
// ---------------------------------------------------------------------------

bool ApplicationShell::confirmCodeTabsHandled(const QString& question, const QVector<const QTextDocument*>& documents)
{
	QVector<const QTextDocument*> unsaved;
	QStringList names;
	for (const QTextDocument* document : documents) {
		const int index = codeTabIndexOf(document);
		if (index >= 0 && codeTabNeedsSaving(index)) {
			unsaved << document;
			const CodeTab& tab = m_codeTabs.at(index);
			names << (tab.packageCopy ? tab.packageVirtualPath : (tab.path.isEmpty() ? codeTabName(index) : nativeCodePath(tab.path)));
		}
	}
	if (unsaved.isEmpty()) {
		return true;
	}
	bool eachInTurn = unsaved.size() == 1;
	if (!eachInTurn) {
		QMessageBox box(QMessageBox::Warning, tr("Unsaved Files"),
			tr("%n open file(s) have unsaved changes. %1", nullptr, static_cast<int>(unsaved.size())).arg(question),
			QMessageBox::SaveAll | QMessageBox::Discard | QMessageBox::Cancel, this);
		box.setObjectName(QStringLiteral("codeUnsavedFiles"));
		box.setTextFormat(Qt::PlainText);
		QStringList listed = names.mid(0, kListedFileLimit);
		if (names.size() > kListedFileLimit) {
			listed << tr("and %n more", nullptr, static_cast<int>(names.size() - kListedFileLimit));
		}
		box.setInformativeText(listed.join(QLatin1Char('\n')));
		box.button(QMessageBox::Discard)->setText(tr("Discard All"));
		QPushButton* each = box.addButton(tr("Review Each…"), QMessageBox::ActionRole);
		each->setObjectName(QStringLiteral("reviewCodeTabsEach"));
		box.setDefaultButton(QMessageBox::SaveAll);
		box.setEscapeButton(QMessageBox::Cancel);
		box.exec();
		QAbstractButton* clicked = box.clickedButton();
		if (!clicked || clicked == box.button(QMessageBox::Cancel)) {
			return false;
		}
		if (clicked == box.button(QMessageBox::Discard)) {
			return true;
		}
		if (clicked == box.button(QMessageBox::SaveAll)) {
			for (const QTextDocument* document : std::as_const(unsaved)) {
				const int index = codeTabIndexOf(document);
				if (index >= 0 && codeTabNeedsSaving(index) && !saveCodeTab(index)) {
					return false;
				}
			}
			return true;
		}
		eachInTurn = true;
	}
	for (const QTextDocument* document : std::as_const(unsaved)) {
		const int index = codeTabIndexOf(document);
		if (index < 0 || !codeTabNeedsSaving(index)) {
			continue;
		}
		// Shown for its question, not a move of the user's, where a group
		// shows it.
		const QScopedValueRollback<bool> quiet(m_restoringPlace, true);
		revealCodeTab(index);
		const CodeTab& tab = m_codeTabs.at(index);
		const QMessageBox::StandardButton answer = QMessageBox::question(this, tr("Unsaved File"),
			tr("%1 has unsaved changes. %2").arg(tab.packageCopy ? tab.packageVirtualPath : (tab.path.isEmpty() ? codeTabName(index) : nativeCodePath(tab.path)), question),
			QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
		if (answer == QMessageBox::Cancel || (answer == QMessageBox::Save && !saveCodeTab(codeTabIndexOf(document)))) {
			return false;
		}
	}
	return true;
}

bool ApplicationShell::confirmCodeTabsSavedForBuild()
{
	// The folders a build, launch or release reads from: the project, the
	// build input's and the open map's.
	QStringList roots;
	const auto addRoot = [&roots](const QString& folder) {
		if (!folder.isEmpty()) {
			roots << folder;
		}
	};
	addRoot(m_settings.currentProjectPath());
	const QString input = m_buildPipelineInput ? m_buildPipelineInput->text().trimmed() : QString();
	if (!input.isEmpty()) {
		addRoot(QFileInfo(input).absolutePath());
	}
	if (!m_levelMapDocument.sourcePath.isEmpty()) {
		addRoot(QFileInfo(m_levelMapDocument.sourcePath).absolutePath());
	}
	QVector<const QTextDocument*> unsaved;
	QStringList names;
	for (int index = 0; index < m_codeTabs.size(); ++index) {
		const CodeTab& tab = m_codeTabs.at(index);
		if (tab.path.isEmpty() || tab.packageCopy || !codeTabNeedsSaving(index)) {
			continue;
		}
		const bool read = sameCodePath(tab.path, input)
			|| std::any_of(roots.cbegin(), roots.cend(), [&tab](const QString& root) { return codePathInside(tab.path, root); });
		if (read) {
			unsaved << tab.document;
			names << nativeCodePath(tab.path);
		}
	}
	if (unsaved.isEmpty()) {
		return true;
	}
	QMessageBox box(QMessageBox::Question, tr("Unsaved Files"),
		tr("%n open file(s) have unsaved changes. The build reads files from disk, so it would not include them.", nullptr,
			static_cast<int>(unsaved.size())),
		QMessageBox::Cancel, this);
	box.setObjectName(QStringLiteral("codeBuildUnsavedFiles"));
	box.setTextFormat(Qt::PlainText);
	QStringList listed = names.mid(0, kListedFileLimit);
	if (names.size() > kListedFileLimit) {
		listed << tr("and %n more", nullptr, static_cast<int>(names.size() - kListedFileLimit));
	}
	box.setInformativeText(listed.join(QLatin1Char('\n')));
	QPushButton* saveAll = box.addButton(tr("Save All and Build"), QMessageBox::AcceptRole);
	saveAll->setObjectName(QStringLiteral("saveCodeTabsAndBuild"));
	QPushButton* savedOnly = box.addButton(tr("Build Saved Files"), QMessageBox::DestructiveRole);
	savedOnly->setObjectName(QStringLiteral("buildSavedCodeFiles"));
	box.setDefaultButton(saveAll);
	box.setEscapeButton(QMessageBox::Cancel);
	box.exec();
	if (box.clickedButton() == savedOnly) {
		statusBar()->showMessage(tr("Building the saved files; %n open file(s) keep unsaved changes the build does not see.", nullptr,
			static_cast<int>(unsaved.size())));
		return true;
	}
	if (box.clickedButton() != saveAll) {
		statusBar()->showMessage(tr("Build cancelled; the open files keep their unsaved changes."));
		return false;
	}
	for (const QTextDocument* document : std::as_const(unsaved)) {
		const int index = codeTabIndexOf(document);
		if (index >= 0 && codeTabNeedsSaving(index) && !saveCodeTab(index)) {
			statusBar()->showMessage(tr("Build cancelled: %1 was not saved.").arg(names.value(static_cast<int>(unsaved.indexOf(document)))));
			return false;
		}
	}
	return true;
}

// ---------------------------------------------------------------------------
// Closing and reopening
// ---------------------------------------------------------------------------

void ApplicationShell::closeCodeTabs(const QVector<const QTextDocument*>& documents)
{
	if (documents.isEmpty() || !confirmCodeTabsHandled(tr("Save before closing?"), documents)) {
		return;
	}
	const QScopedValueRollback<bool> confirmed(m_codeTabsCloseConfirmed, true);
	for (auto it = documents.crbegin(); it != documents.crend(); ++it) {
		const int index = codeTabIndexOf(*it);
		if (index >= 0) {
			closeCodeTab(index);
		}
	}
}

void ApplicationShell::closeAllCodeTabs()
{
	QVector<const QTextDocument*> documents;
	for (const CodeTab& tab : std::as_const(m_codeTabs)) {
		documents << tab.document;
	}
	closeCodeTabs(documents);
}

void ApplicationShell::closeSavedCodeTabs()
{
	QVector<const QTextDocument*> documents;
	for (const CodeTab& tab : std::as_const(m_codeTabs)) {
		if (tab.document && !tab.document->isModified()) {
			documents << tab.document;
		}
	}
	if (documents.isEmpty()) {
		statusBar()->showMessage(tr("Every open file has unsaved changes."), 3000);
		return;
	}
	closeCodeTabs(documents);
}

void ApplicationShell::closeCodeTabsToRight(int index)
{
	if (index < 0 || index >= m_codeTabs.size()) {
		return;
	}
	// To the right in the active group's tabs; a file the other group shows
	// stays open there (code_split_actions.cpp).
	const int group = activeCodeGroup();
	QTabBar* const bar = codeGroupTabBar(group);
	const int from = codeGroupTabOf(group, m_codeTabs.at(index).document);
	QVector<const QTextDocument*> documents;
	for (int candidate = from + 1; bar && from >= 0 && candidate < bar->count(); ++candidate) {
		if (const int other = codeTabAt(group, candidate); other >= 0) {
			documents << m_codeTabs.at(other).document;
		}
	}
	closeCodeGroupTabs(group, documents);
}

void ApplicationShell::rememberClosedCodeTab(int index)
{
	if (index < 0 || index >= m_codeTabs.size()) {
		return;
	}
	// Copies of package entries are not files to come back to.
	const CodeTab& tab = m_codeTabs.at(index);
	if (tab.path.isEmpty() || tab.packageCopy) {
		return;
	}
	if (index == m_codeTab) {
		storeCodeTabView(index);
	}
	ClosedCodeTab closed;
	closed.path = tab.path;
	closed.languageOverride = tab.languageOverride;
	closed.encoding = tab.source.encodingForced && tab.source.readable ? textEncodingName(tab.source.encoding) : QString();
	closed.anchor = m_codeTabs.at(index).anchor;
	closed.position = m_codeTabs.at(index).position;
	closed.scroll = m_codeTabs.at(index).scroll;
	closed.horizontalScroll = m_codeTabs.at(index).horizontalScroll;
	// A file only the other group shows comes back at the view it had there.
	if (codeEditorSplit() && codeGroupTabOf(activeCodeGroup(), tab.document) < 0) {
		const int other = 1 - activeCodeGroup();
		if (const int barIndex = codeGroupTabOf(other, tab.document); barIndex >= 0) {
			const StudioSession::CodeView view = codeGroupView(other, barIndex);
			closed.anchor = view.anchor;
			closed.position = view.position;
			closed.scroll = view.scroll;
			closed.horizontalScroll = view.horizontalScroll;
		}
	}
	m_closedCodeTabs.removeIf([&closed](const ClosedCodeTab& earlier) { return sameCodePath(earlier.path, closed.path); });
	m_closedCodeTabs.push_back(closed);
	while (m_closedCodeTabs.size() > kClosedCodeTabLimit) {
		m_closedCodeTabs.removeFirst();
	}
}

void ApplicationShell::reopenClosedCodeTab()
{
	int gone = 0;
	while (!m_closedCodeTabs.isEmpty()) {
		const ClosedCodeTab closed = m_closedCodeTabs.takeLast();
		if (const int open = codeTabIndexOf(closed.path); open >= 0) {
			setMode(StudioMode::Code);
			activateCodeTab(open);
			refreshCodeTabCommands();
			return;
		}
		if (!QFileInfo(closed.path).isFile()) {
			++gone;
			continue;
		}
		{
			const QScopedValueRollback<bool> quietly(m_addingCodeTabsQuietly, true);
			if (!addCodeTab(closed.path)) {
				refreshCodeTabCommands();
				return;
			}
		}
		const int index = codeTabIndexOf(closed.path);
		StudioSession::CodeView view;
		view.path = closed.path;
		view.anchor = closed.anchor;
		view.position = closed.position;
		view.scroll = closed.scroll;
		view.horizontalScroll = closed.horizontalScroll;
		view.language = closed.languageOverride;
		view.encoding = closed.encoding;
		applyCodeSessionView(index, view);
		setMode(StudioMode::Code);
		activateCodeTab(index);
		if (m_codeEditor) {
			m_codeEditor->setFocus(Qt::OtherFocusReason);
		}
		refreshCodeTabCommands();
		statusBar()->showMessage(tr("Reopened %1.").arg(codeTabName(index)), 3000);
		return;
	}
	refreshCodeTabCommands();
	statusBar()->showMessage(gone > 0 ? tr("The closed files are no longer on disk.") : tr("No closed file to reopen."), 3000);
}

void ApplicationShell::revertCodeTab(int index)
{
	if (index < 0 || index >= m_codeTabs.size()) {
		statusBar()->showMessage(tr("Open a file in the code editor first."));
		return;
	}
	if (m_codeTabs.at(index).path.isEmpty()) {
		statusBar()->showMessage(tr("An untitled document has no saved copy to revert to."));
		return;
	}
	const QString name = codeTabName(index);
	QTextDocument* document = m_codeTabs.at(index).document;
	if (document->isModified()
		&& !confirmDestructiveAction(tr("Revert File"), tr("Discard the unsaved changes to %1 and show it as last saved? Undo cannot bring them back.").arg(name),
			tr("Revert"))) {
		return;
	}
	index = codeTabIndexOf(document);
	if (index < 0) {
		return;
	}
	if (m_codeTabs.at(index).packageCopy) {
		// A package copy's saved state is the text it last staged, or the
		// entry as it was opened.
		CodeTab& tab = m_codeTabs[index];
		if (index == m_codeTab) {
			storeCodeTabView(index);
		}
		// The other group's view of it comes back after the text too.
		const auto keepOtherView = qScopeGuard(keepOtherCodeGroupView(tab.document));
		{
			const QSignalBlocker blocker(tab.document);
			tab.document->setPlainText(tab.source.text);
			tab.document->setModified(false);
		}
		tab.highlighter->rehighlight();
		retireCodeRecovery(index);
		if (index == m_codeTab) {
			m_codeTab = -1;
			activateCodeTab(index);
		}
		refreshCodeTabLabels();
	} else if (!reloadCodeTab(index)) {
		return;
	}
	recordActivity(tr("Revert File"), name, QStringLiteral("code"), OperationState::Completed, tr("Discarded the unsaved changes."));
	statusBar()->showMessage(tr("Reverted %1.").arg(name), 3000);
	refreshCommandEnablement();
}

// ---------------------------------------------------------------------------
// Language
// ---------------------------------------------------------------------------

void ApplicationShell::setCodeTabLanguage(int index, const QString& languageId)
{
	if (index < 0 || index >= m_codeTabs.size()) {
		return;
	}
	CodeTab& tab = m_codeTabs[index];
	// Choosing what the name implies anyway is following the name.
	const QString chosen = !languageId.isEmpty() && studioLanguageFromId(languageId) == studioLanguageForPath(tab.path) && !tab.path.isEmpty()
		? QString() : languageId;
	tab.languageOverride = chosen;
	tab.highlighter->setLanguage(codeTabLanguage(index));
	if (index == m_codeTab) {
		refreshCodeFileStatus(m_codeDirty ? tr("Modified") : QString());
		refreshCodeDiagnostics();
	}
	scheduleCodeSessionViews();
	statusBar()->showMessage(chosen.isEmpty() ? tr("%1 follows its file name: %2.").arg(codeTabName(index), studioLanguageDisplayName(codeTabLanguage(index)))
											  : tr("%1 is read as %2.").arg(codeTabName(index), studioLanguageDisplayName(codeTabLanguage(index))),
		4000);
}

void ApplicationShell::chooseCodeLanguage()
{
	if (!hasCodeDocument()) {
		statusBar()->showMessage(tr("Open a file in the code editor first."));
		return;
	}
	const QTextDocument* document = m_codeTabs.at(m_codeTab).document;
	const QString path = m_codeTabs.at(m_codeTab).path;
	const QString current = m_codeTabs.at(m_codeTab).languageOverride;
	QDialog dialog(this);
	dialog.setObjectName(QStringLiteral("codeLanguageDialog"));
	dialog.setWindowTitle(tr("Change Language Mode"));
	auto* layout = new QVBoxLayout(&dialog);
	auto* filter = new QLineEdit;
	filter->setObjectName(QStringLiteral("codeLanguageFilter"));
	filter->setPlaceholderText(tr("Filter languages"));
	filter->setAccessibleName(tr("Language filter"));
	filter->setClearButtonEnabled(true);
	auto* list = new QListWidget;
	list->setObjectName(QStringLiteral("codeLanguageList"));
	list->setAccessibleName(tr("Languages"));
	list->setAccessibleDescription(tr("The language the file is highlighted, commented and checked as. Enter chooses one."));
	filter->installEventFilter(new ListKeysFromField(list, filter));
	auto* automatic = new QListWidgetItem(tr("From the file name (%1)").arg(studioLanguageDisplayName(studioLanguageForPath(path))), list);
	automatic->setData(Qt::UserRole, QString());
	list->setCurrentItem(automatic);
	for (const StudioLanguageDescriptor& descriptor : studioLanguageDescriptors()) {
		auto* item = new QListWidgetItem(descriptor.displayName, list);
		item->setData(Qt::UserRole, descriptor.id);
		QStringList patterns;
		for (const QString& extension : descriptor.extensions) {
			patterns << QStringLiteral("*.%1").arg(extension);
		}
		item->setToolTip(patterns.join(QLatin1Char(' ')));
		if (!current.isEmpty() && descriptor.id == current) {
			list->setCurrentItem(item);
		}
	}
	auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	layout->addWidget(filter);
	layout->addWidget(list, 1);
	layout->addWidget(buttons);
	connect(filter, &QLineEdit::textChanged, &dialog, [list](const QString& text) {
		const QString needle = text.trimmed();
		QListWidgetItem* first = nullptr;
		for (int row = 0; row < list->count(); ++row) {
			QListWidgetItem* item = list->item(row);
			const bool shown = needle.isEmpty() || item->text().contains(needle, Qt::CaseInsensitive)
				|| item->toolTip().contains(needle, Qt::CaseInsensitive) || item->data(Qt::UserRole).toString().contains(needle, Qt::CaseInsensitive);
			item->setHidden(!shown);
			if (shown && !first) {
				first = item;
			}
		}
		if (first && (!list->currentItem() || list->currentItem()->isHidden())) {
			list->setCurrentItem(first);
		}
	});
	connect(filter, &QLineEdit::returnPressed, &dialog, &QDialog::accept);
	connect(list, &QListWidget::itemActivated, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	filter->setFocus(Qt::OtherFocusReason);
	if (dialog.exec() != QDialog::Accepted || !list->currentItem() || list->currentItem()->isHidden()) {
		return;
	}
	setCodeTabLanguage(codeTabIndexOf(document), list->currentItem()->data(Qt::UserRole).toString());
}

// ---------------------------------------------------------------------------
// The caret and language readouts
// ---------------------------------------------------------------------------

void ApplicationShell::buildCodeStatusReadouts()
{
	m_codeCaretReadout = createToolButton(QString(), QString(), tr("Go to a line."), true);
	m_codeCaretReadout->setObjectName(QStringLiteral("codeCaretReadout"));
	m_codeCaretReadout->setAutoRaise(true);
	m_codeCaretReadout->setVisible(false);
	connect(m_codeCaretReadout, &QToolButton::clicked, this, [this]() {
		goToCodeLine();
	});
	m_codeLanguageReadout = createToolButton(QString(), QString(), tr("Choose the language this file is highlighted and checked as."), true);
	m_codeLanguageReadout->setObjectName(QStringLiteral("codeLanguageReadout"));
	m_codeLanguageReadout->setAutoRaise(true);
	m_codeLanguageReadout->setVisible(false);
	connect(m_codeLanguageReadout, &QToolButton::clicked, this, [this]() {
		chooseCodeLanguage();
	});
	if (m_codeEditor) {
		connect(m_codeEditor, &QPlainTextEdit::cursorPositionChanged, this, &ApplicationShell::refreshCodeCaretReadout);
		connect(m_codeEditor, &QPlainTextEdit::selectionChanged, this, &ApplicationShell::refreshCodeCaretReadout);
	}
}

void ApplicationShell::refreshCodeCaretReadout()
{
	if (!m_codeCaretReadout) {
		return;
	}
	const bool shown = hasCodeDocument() && m_codeEditor && m_codeEditor->document() == m_codeTabs.at(m_codeTab).document;
	if (!shown) {
		m_codeCaretReadout->setVisible(false);
		return;
	}
	const QTextCursor cursor = m_codeEditor->textCursor();
	const QTextBlock block = cursor.block();
	// Columns count a tab to the next tab stop, as compilers and the gutter do.
	const qreal space = QFontMetricsF(m_codeEditor->font()).horizontalAdvance(QLatin1Char(' '));
	const int tabWidth = space > 0 ? std::max(1, qRound(m_codeEditor->tabStopDistance() / space)) : 4;
	const QString text = block.text();
	const int end = std::min(cursor.positionInBlock(), static_cast<int>(text.size()));
	int column = 1;
	for (int at = 0; at < end; ++at) {
		column = text.at(at) == QLatin1Char('\t') ? ((column - 1) / tabWidth + 1) * tabWidth + 1 : column + 1;
	}
	const int line = block.blockNumber() + 1;
	QString label = tr("Ln %1, Col %2").arg(line).arg(column);
	QString spoken = tr("Line %1, column %2").arg(line).arg(column);
	if (cursor.hasSelection()) {
		const int characters = std::abs(cursor.position() - cursor.anchor());
		label = tr("%1 (%n selected)", nullptr, characters).arg(label);
		spoken = tr("%1, %n character(s) selected", nullptr, characters).arg(spoken);
	}
	if (m_codeCaretReadout->text() != label) {
		m_codeCaretReadout->setText(label);
	}
	if (m_codeCaretReadout->accessibleName() != spoken) {
		m_codeCaretReadout->setAccessibleName(spoken);
	}
	m_codeCaretReadout->setVisible(true);
}

void ApplicationShell::refreshCodeLanguageReadout()
{
	if (!m_codeLanguageReadout) {
		return;
	}
	if (!hasCodeDocument()) {
		m_codeLanguageReadout->setVisible(false);
		return;
	}
	const QString name = studioLanguageDisplayName(currentCodeLanguage());
	const bool chosen = !m_codeTabs.at(m_codeTab).languageOverride.isEmpty();
	m_codeLanguageReadout->setText(name);
	m_codeLanguageReadout->setAccessibleName(chosen ? tr("Language: %1, chosen for this file").arg(name) : tr("Language: %1").arg(name));
	m_codeLanguageReadout->setToolTip(chosen ? tr("%1, chosen for this file. Click to choose another, or to follow the file name again.").arg(name)
											 : tr("%1, from the file name. Click to choose another.").arg(name));
	m_codeLanguageReadout->setVisible(true);
}

// ---------------------------------------------------------------------------
// The session's views
// ---------------------------------------------------------------------------

void ApplicationShell::scheduleCodeSessionViews()
{
	if (!m_recordingSession) {
		return;
	}
	if (!m_codeSessionViewTimer) {
		m_codeSessionViewTimer = new QTimer(this);
		m_codeSessionViewTimer->setObjectName(QStringLiteral("codeSessionViewTimer"));
		m_codeSessionViewTimer->setSingleShot(true);
		m_codeSessionViewTimer->setInterval(kCodeSessionViewDelayMs);
		connect(m_codeSessionViewTimer, &QTimer::timeout, this, &ApplicationShell::writeCodeSessionViews);
	}
	m_codeSessionViewTimer->start();
}

void ApplicationShell::writeCodeSessionViews()
{
	// Only a working session records one, as recordSessionIfChanged() says.
	if (!m_recordingSession || m_sessionOfferPending || m_secondaryInstance) {
		return;
	}
	const StudioSession session = currentSession();
	m_recordedSession = session;
	m_settings.setLastSession(session);
	m_settings.sync();
}

void ApplicationShell::applyCodeSessionView(int index, const StudioSession::CodeView& view)
{
	if (index < 0 || index >= m_codeTabs.size()) {
		return;
	}
	// Before the view, which a re-read would otherwise reset.
	applyCodeSessionEncoding(index, view.encoding);
	CodeTab& tab = m_codeTabs[index];
	tab.anchor = view.anchor;
	tab.position = view.position;
	tab.scroll = view.scroll;
	tab.horizontalScroll = view.horizontalScroll;
	if (!view.language.isEmpty() && studioLanguageId(studioLanguageFromId(view.language)) == view.language) {
		tab.languageOverride = view.language;
		tab.highlighter->setLanguage(codeTabLanguage(index));
	}
}

// ---------------------------------------------------------------------------
// Files changed outside the studio
// ---------------------------------------------------------------------------

void ApplicationShell::askAboutExternalCodeChanges()
{
	// Clean tabs reload by themselves. For tabs with unsaved edits the
	// question is a notice rather than a modal box: nothing waits on an
	// answer, the user stays on their own tab, and changes that arrive while
	// it is up join it. Each change is reported once by the watcher, so the
	// events wait here until the notice is answered.
	QVector<DocumentChangeEvent> dirty;
	for (const DocumentChangeEvent& event : std::as_const(m_externalCodeChanges)) {
		const int tab = codeTabIndexOf(event.path);
		if (tab < 0) {
			continue;
		}
		if (!m_codeTabs.at(tab).document->isModified()) {
			reloadCodeTab(tab);
			continue;
		}
		dirty.removeIf([&event](const DocumentChangeEvent& earlier) { return earlier.path == event.path; });
		dirty << event;
	}
	m_externalCodeChanges = dirty;
	const char* const noticeProperty = "codeExternalChangesTitle";
	const bool shown = m_noticeBar && !m_noticeBar->isHidden();
	const bool ours = shown && m_noticeBar->property(noticeProperty).toString() == m_noticeBar->title();
	if (dirty.isEmpty()) {
		if (ours) {
			m_noticeBar->dismiss();
		}
		return;
	}
	if (!m_noticeBar || (shown && !ours)) {
		// Another notice holds the bar: Save still asks before writing over a
		// file that changed, so the edits are safe without one more.
		m_externalCodeChanges.clear();
		statusBar()->showMessage(tr("%n open file(s) with unsaved changes changed on disk; Save asks before writing over them.", nullptr,
			static_cast<int>(dirty.size())));
		return;
	}
	QStringList names;
	for (const DocumentChangeEvent& event : std::as_const(dirty)) {
		names << QFileInfo(event.path).fileName();
	}
	const int count = static_cast<int>(dirty.size());
	const QString title = count == 1 ? tr("%1 changed on disk").arg(names.first()) : tr("%n open file(s) changed on disk", nullptr, count);
	const QString text = count == 1
		? tr("It changed outside the studio while the editor holds unsaved changes to it. Reload discards those changes; Keep Mine keeps them, and the next Save writes over the file.")
		: tr("%1 changed outside the studio while the editor holds unsaved changes to them. Reload All discards those changes; Keep Mine keeps them, and the next Save of each writes over its file.")
			  .arg(QLocale().createSeparatedList(names));
	// Showing replaces the notice up now, which counts as dismissing it: the
	// earlier version of this one must not take its events with it.
	m_noticeBar->setProperty(noticeProperty, QString());
	m_noticeBar->showNotice(QStringLiteral("warning"), title, text);
	m_noticeBar->setProperty(noticeProperty, title);
	QPushButton* reload = m_noticeBar->addAction(count == 1 ? tr("Reload") : tr("Reload All"), QStringLiteral("refresh"));
	reload->setObjectName(QStringLiteral("noticeReloadChangedCodeTabs"));
	QPushButton* keep = m_noticeBar->addAction(tr("Keep Mine"), QString(), true);
	keep->setObjectName(QStringLiteral("noticeKeepChangedCodeTabs"));
	connect(reload, &QPushButton::clicked, this, [this]() {
		const QVector<DocumentChangeEvent> events = std::exchange(m_externalCodeChanges, {});
		int reloaded = 0;
		for (const DocumentChangeEvent& event : events) {
			if (const int tab = codeTabIndexOf(event.path); tab >= 0 && reloadCodeTab(tab)) {
				++reloaded;
			}
		}
		m_noticeBar->dismiss();
		statusBar()->showMessage(tr("Reloaded %n file(s) from disk.", nullptr, reloaded), 4000);
	});
	connect(keep, &QPushButton::clicked, this, [this]() {
		const QVector<DocumentChangeEvent> events = std::exchange(m_externalCodeChanges, {});
		for (const DocumentChangeEvent& event : events) {
			// Keeping adopts the new bytes as the baseline, so this change is not
			// asked about again; a later one is.
			m_documentWatcher.refreshBaseline(event.path);
			m_ignoredExternalChanges.insert(event.path, event.current);
		}
		m_noticeBar->dismiss();
		statusBar()->showMessage(tr("Keeping the editor copies of %n file(s).", nullptr, static_cast<int>(events.size())), 4000);
	});
	// Closing the notice decides nothing: Save still asks before writing over
	// a changed file.
	connect(m_noticeBar, &NoticeBar::dismissed, this, [this, title, noticeProperty]() {
		if (m_noticeBar->property(noticeProperty).toString() == title) {
			m_noticeBar->setProperty(noticeProperty, QString());
			m_externalCodeChanges.clear();
		}
	}, Qt::SingleShotConnection);
}

} // namespace slopstudio
