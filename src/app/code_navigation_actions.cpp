// Code page navigation: the Files tab's menu and file housekeeping, opening
// files from outside the project or at a line, following an asset path from a
// script to the page that shows it, and the links between Code, Levels and
// Materials (spawn functions, the maps that place a class, shader previews).

#include "app/application_shell.h"

#include "app/code_editor.h"
#include "app/code_files_panel.h"
#include "app/code_index_worker.h"
#include "app/material_workbench.h"
#include "app/project_search_panel.h"
#include "app/studio_actions.h"
#include "app/studio_icons.h"
#include "app/studio_layout.h"
#include "app/studio_sidebar.h"
#include "app/syntax_highlight.h"
#include "core/code_files.h"
#include "core/game_asset_register.h"
#include "core/project_text_search.h"
#include "core/release_script_refs.h"

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QStatusBar>
#include <QTabWidget>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QUrl>

#include <algorithm>

namespace slopstudio {
namespace {

// Above this many characters a reference lookup reads only the caret's line,
// as the other live analysis stands down for large files.
constexpr int kAssetScanCharacterLimit = 512 * 1024;

QString nativeFilePath(const QString& path)
{
	return QDir::toNativeSeparators(path);
}

// A path for comparison: absolute, cleaned and, where the file system
// ignores case (Windows), case-folded.
QString pathKey(const QString& path)
{
	const QString normalized = normalizeDocumentWatchPath(path);
#ifdef Q_OS_WIN
	return normalized.toCaseFolded();
#else
	return normalized;
#endif
}

bool samePath(const QString& left, const QString& right)
{
	return !left.isEmpty() && !right.isEmpty() && pathKey(left) == pathKey(right);
}

// Whether `candidate` is `path` or lies inside the folder `path`.
bool pathCovers(const QString& path, const QString& candidate)
{
	if (path.isEmpty() || candidate.isEmpty()) { return false; }
	const QString key = pathKey(path);
	const QString other = pathKey(candidate);
	return other == key || other.startsWith(key + QLatin1Char('/'));
}

// `candidate` moved with `from` to `to`.
QString movedPath(const QString& from, const QString& to, const QString& candidate)
{
	if (samePath(candidate, from)) { return to; }
	return QDir::cleanPath(QDir(to).filePath(QDir(from).relativeFilePath(candidate)));
}

// Whether one file or folder name works on every desktop system. Windows
// refuses these characters and names, and a ':' there even writes the text
// into a hidden stream of an empty file, so they are refused everywhere.
bool portableNamePart(const QString& part)
{
	if (part.isEmpty() || part == QStringLiteral(".") || part == QStringLiteral("..")) { return false; }
	if (part.endsWith(QLatin1Char('.')) || part.endsWith(QLatin1Char(' '))) { return false; }
	for (const QChar ch : part) {
		if (ch.unicode() < 0x20 || QStringLiteral(":*?\"<>|").contains(ch)) { return false; }
	}
	static const QRegularExpression reserved(QStringLiteral("^(con|prn|aux|nul|com[1-9]|lpt[1-9])(\\..*)?$"), QRegularExpression::CaseInsensitiveOption);
	return !reserved.match(part).hasMatch();
}

// A new file or folder name typed by the user: one or more path parts below
// `folder`, never above it or absolute.
bool namedPathBelow(const QString& folder, const QString& typed, QString* path)
{
	const QString name = QDir::fromNativeSeparators(typed.trimmed());
	if (name.isEmpty() || QDir::isAbsolutePath(name) || name.startsWith(QLatin1Char('/'))) { return false; }
	for (const QString& part : name.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
		if (!portableNamePart(part)) { return false; }
	}
	const QString result = QDir::cleanPath(QDir(folder).filePath(name));
	if (!pathCovers(folder, result) || samePath(result, folder)) { return false; }
	*path = result;
	return true;
}

// The text under the caret that may name an asset: the quoted string holding
// it, or else the run of path characters around it.
struct CaretToken {
	QString text;
	bool quoted = false;
};

CaretToken tokenAtCaret(const QString& line, int column)
{
	int open = -1;
	for (int index = 0; index < line.size(); ++index) {
		const QChar ch = line.at(index);
		if (open >= 0 && ch == QLatin1Char('\\') && index + 1 < line.size()) {
			++index;
			continue;
		}
		// A comment outside a string ends what can be a reference.
		if (open < 0 && ch == QLatin1Char('/') && index + 1 < line.size() && line.at(index + 1) == QLatin1Char('/')) {
			break;
		}
		if (ch != QLatin1Char('"')) { continue; }
		if (open < 0) {
			open = index;
		} else {
			if (column > open && column <= index) { return {line.mid(open + 1, index - open - 1), true}; }
			open = -1;
		}
	}
	if (open >= 0 && column > open) { return {line.mid(open + 1), true}; }
	const auto pathCharacter = [](QChar ch) {
		return ch.isLetterOrNumber() || ch == QLatin1Char('_') || ch == QLatin1Char('/') || ch == QLatin1Char('\\')
			|| ch == QLatin1Char('.') || ch == QLatin1Char('-') || ch == QLatin1Char('+') || ch == QLatin1Char('$');
	};
	int start = std::clamp(column, 0, int(line.size()));
	int end = start;
	while (start > 0 && pathCharacter(line.at(start - 1))) { --start; }
	while (end < line.size() && pathCharacter(line.at(end))) { ++end; }
	return {line.mid(start, end - start), false};
}

// The material declared around `position` in a .shader or .mtr script: the
// top-level block holding it, or the declaration on its line between blocks.
QString materialNameAt(const QString& text, int position)
{
	int depth = 0;
	QString word;
	QString name;
	QString block;
	bool lineComment = false;
	bool blockComment = false;
	bool quoted = false;
	const int end = std::clamp(position, 0, int(text.size()));
	for (int index = 0; index < end; ++index) {
		const QChar ch = text.at(index);
		const QChar next = index + 1 < text.size() ? text.at(index + 1) : QChar();
		if (lineComment) {
			if (ch != QLatin1Char('\n')) { continue; }
			lineComment = false;
		}
		if (blockComment) {
			if (ch == QLatin1Char('*') && next == QLatin1Char('/')) {
				blockComment = false;
				++index;
			}
			continue;
		}
		if (quoted) {
			quoted = ch != QLatin1Char('"');
			continue;
		}
		if (ch == QLatin1Char('/') && next == QLatin1Char('/')) {
			lineComment = true;
			++index;
			continue;
		}
		if (ch == QLatin1Char('/') && next == QLatin1Char('*')) {
			blockComment = true;
			++index;
			continue;
		}
		if (ch == QLatin1Char('"')) {
			quoted = true;
			continue;
		}
		if (ch == QLatin1Char('{')) {
			if (depth == 0) {
				block = word.isEmpty() ? name : word;
				word.clear();
				name.clear();
			}
			++depth;
			continue;
		}
		if (ch == QLatin1Char('}')) {
			depth = std::max(0, depth - 1);
			if (depth == 0) { block.clear(); }
			word.clear();
			continue;
		}
		if (depth > 0) { continue; }
		if (ch.isSpace()) {
			if (!word.isEmpty()) {
				name = word;
				word.clear();
			}
			continue;
		}
		word += ch;
	}
	if (depth > 0) { return block; }
	QString rest;
	for (int index = end; index < text.size() && !text.at(index).isSpace() && text.at(index) != QLatin1Char('{'); ++index) {
		rest += text.at(index);
	}
	return !word.isEmpty() || !rest.isEmpty() ? word + rest : name;
}

QString assetKindLabel(const QString& kind)
{
	if (kind == QStringLiteral("sound")) { return ApplicationShell::tr("Sound"); }
	if (kind == QStringLiteral("music")) { return ApplicationShell::tr("Music"); }
	if (kind == QStringLiteral("model")) { return ApplicationShell::tr("Model"); }
	if (kind == QStringLiteral("video")) { return ApplicationShell::tr("Video"); }
	if (kind == QStringLiteral("script")) { return ApplicationShell::tr("Script"); }
	if (kind == QStringLiteral("map")) { return ApplicationShell::tr("Map"); }
	if (kind == QStringLiteral("image") || kind == QStringLiteral("graphic") || kind == QStringLiteral("sprite") || kind == QStringLiteral("texture")) {
		return ApplicationShell::tr("Image");
	}
	return ApplicationShell::tr("File");
}

// Where a game path opens: the page's name.
QString pageLabelForPath(const QString& path)
{
	const QString suffix = QFileInfo(path).suffix().toLower();
	if (suffix == QStringLiteral("map") || suffix == QStringLiteral("bsp")) { return ApplicationShell::tr("Levels"); }
	if (suffix == QStringLiteral("shader") || suffix == QStringLiteral("mtr")) { return ApplicationShell::tr("Materials"); }
	switch (assetPreviewKindForPath(path)) {
	case AssetPreviewKind::Image: return ApplicationShell::tr("Textures");
	case AssetPreviewKind::Model: return ApplicationShell::tr("Models");
	case AssetPreviewKind::Audio: return ApplicationShell::tr("Audio");
	default: break;
	}
	return isCodeFileCandidate(path) ? ApplicationShell::tr("Code") : ApplicationShell::tr("Packages");
}

struct AssetTarget {
	QString path;
	QString source;
	QString page;
	std::function<void()> open;
	// Opening it replaces the open package with a base package.
	bool replacesPackage = false;
};

} // namespace

void ApplicationShell::registerCodeNavigationCommands()
{
	const auto add = [this](const QString& id, StudioCommandGroup group, const QString& label, const QString& tip, const QString& icon,
						 std::function<void()> handler) {
		StudioCommandRegistration command;
		command.commandId = id;
		command.group = group;
		command.label = label;
		command.statusTip = tip;
		command.iconName = icon;
		command.handler = std::move(handler);
		m_commands->registerCommand(command);
	};
	add(QStringLiteral("code.openFile"), StudioCommandGroup::File, tr("Open &File…"),
		tr("Open any text file in the Code editor, from the project or anywhere else."), QStringLiteral("folder-open"),
		[this]() { openCodeFileFromDisk(); });
	add(QStringLiteral("code.revealInFiles"), StudioCommandGroup::Edit, tr("Reveal in Files"),
		tr("Select the open file in the Code page's Files tab."), QStringLiteral("reveal"),
		[this]() { revealCodeFileInFiles(); });
	add(QStringLiteral("code.previewMaterial"), StudioCommandGroup::Edit, tr("Preview in &Materials"),
		tr("Open the shader or material script on the Materials page, with the material at the caret selected."), QStringLiteral("shader"),
		[this]() { previewCodeMaterial(); });
	add(QStringLiteral("code.findMapsUsingClass"), StudioCommandGroup::Edit, tr("Find Maps Using Class"),
		tr("List the project maps that place the entity class named at the caret, under Search Results."), QStringLiteral("map"),
		[this]() { findMapsUsingCodeClass(); });
}

void ApplicationShell::installCodeNavigationUi()
{
	if (!m_codeFilesPanel || m_codeFilesPanel->contextMenuRequested) { return; }
	m_codeFilesPanel->contextMenuRequested = [this](const QString& path, bool folder, const QPoint& globalPosition) {
		showCodeFilesMenu(path, folder, globalPosition);
	};
}

void ApplicationShell::addCodeEditorMenuEntries(QMenu* menu)
{
	if (!menu || !m_commands) { return; }
	const QString path = m_codeFilePath;
	const QString suffix = QFileInfo(path).suffix().toLower();
	QList<QAction*> entries;
	if (QAction* definition = m_commands->action(QStringLiteral("code.goToDefinition")); definition && hasCodeDocument()) { entries << definition; }
	if (QAction* references = m_commands->action(QStringLiteral("code.findReferences")); references && !path.isEmpty()) { entries << references; }
	const bool classSource = suffix == QStringLiteral("qc") || suffix == QStringLiteral("qh") || suffix == QStringLiteral("def")
		|| suffix == QStringLiteral("fgd") || suffix == QStringLiteral("ent") || suffix == QStringLiteral("c");
	if (QAction* maps = m_commands->action(QStringLiteral("code.findMapsUsingClass")); maps && classSource) { entries << maps; }
	if (!entries.isEmpty()) {
		menu->addSeparator();
		menu->addActions(entries);
	}
	if (path.isEmpty()) { return; }
	menu->addSeparator();
	if (QAction* preview = m_commands->action(QStringLiteral("code.previewMaterial"));
		preview && (suffix == QStringLiteral("shader") || suffix == QStringLiteral("mtr"))) {
		menu->addAction(preview);
	}
	if (suffix == QStringLiteral("map")) {
		QAction* levels = menu->addAction(studioIcon(QStringLiteral("levels")), tr("Open in Levels"));
		levels->setObjectName(QStringLiteral("codeOpenInLevels"));
		levels->setStatusTip(tr("Open the saved map on the Levels page."));
		connect(levels, &QAction::triggered, this, [this, path]() {
			const int tab = codeTabIndexOf(path);
			if (tab >= 0 && m_codeTabs.at(tab).document->isModified()) {
				QMessageBox box(QMessageBox::Question, tr("Open in Levels"),
					tr("Levels reads the map from disk. Save %1 first?").arg(QFileInfo(path).fileName()), QMessageBox::Cancel, this);
				QPushButton* save = box.addButton(tr("Save and Open"), QMessageBox::AcceptRole);
				QPushButton* saved = box.addButton(tr("Open the Saved Map"), QMessageBox::DestructiveRole);
				box.setDefaultButton(save);
				box.exec();
				if (box.clickedButton() == save) {
					activateCodeTab(tab);
					if (!saveCodeFile()) { return; }
				} else if (box.clickedButton() != saved) {
					return;
				}
			}
			if (!confirmLevelMapEditsHandled(tr("Save before opening %1?").arg(QFileInfo(path).fileName()))) { return; }
			loadLevelMapPath(path);
			setMode(StudioMode::Levels);
		});
	}
	if (QAction* reveal = m_commands->action(QStringLiteral("code.revealInFiles")); reveal && !m_codeFileIsPackageCopy) { menu->addAction(reveal); }
}

// ---------------------------------------------------------------------------
// The Files tab
// ---------------------------------------------------------------------------

void ApplicationShell::showCodeFilesMenu(const QString& path, bool folder, const QPoint& globalPosition)
{
	if (!m_codeFilesPanel || path.isEmpty()) { return; }
	const QString root = m_codeFilesPanel->rootPath();
	const QFileInfo info(path);
	const bool isRoot = folder && samePath(path, root);
	const QString targetFolder = folder ? path : info.absolutePath();
	QMenu menu(this);
	menu.setObjectName(QStringLiteral("codeFilesMenu"));
	menu.setAccessibleName(folder ? tr("Folder actions") : tr("File actions"));
	const auto addEntry = [&menu](QMenu* into, const QString& objectName, const QString& icon, const QString& text) {
		QAction* action = (into ? into : &menu)->addAction(icon.isEmpty() ? QIcon() : studioIcon(icon), text);
		action->setObjectName(objectName);
		return action;
	};
	if (!folder) {
		connect(addEntry(nullptr, QStringLiteral("codeFilesOpen"), QStringLiteral("open"), tr("Open")), &QAction::triggered, this, [this, path]() {
			if (openCodeFile(path)) { setMode(StudioMode::Code); }
		});
		QMenu* with = menu.addMenu(tr("Open With"));
		with->setObjectName(QStringLiteral("codeFilesOpenWith"));
		const QString suffix = info.suffix().toLower();
		const QString kind = projectFileKindId(path);
		if (kind == QStringLiteral("map")) {
			connect(addEntry(with, QStringLiteral("codeFilesOpenLevels"), QStringLiteral("levels"), tr("Levels")), &QAction::triggered, this, [this, path]() {
				if (!confirmLevelMapEditsHandled(tr("Save before opening %1?").arg(QFileInfo(path).fileName()))) { return; }
				loadLevelMapPath(path);
				setMode(StudioMode::Levels);
			});
		}
		if ((suffix == QStringLiteral("shader") || suffix == QStringLiteral("mtr")) && m_materialWorkbench) {
			connect(addEntry(with, QStringLiteral("codeFilesOpenMaterials"), QStringLiteral("shader"), tr("Materials")), &QAction::triggered, this, [this, path]() {
				openMaterialScript(path);
				setMode(StudioMode::Shaders);
			});
		}
		const bool entityLump = suffix == QStringLiteral("ent") && info.absoluteDir().dirName().compare(QStringLiteral("maps"), Qt::CaseInsensitive) == 0;
		if ((suffix == QStringLiteral("def") || suffix == QStringLiteral("fgd") || (suffix == QStringLiteral("ent") && !entityLump)) && m_entityDefinitionPath) {
			connect(addEntry(with, QStringLiteral("codeFilesUseDefinitions"), QStringLiteral("entity"), tr("Levels, as Entity Definitions")), &QAction::triggered, this, [this, path]() {
				m_entityDefinitionPath->setText(path);
				reloadEntityDefinitions();
				setMode(StudioMode::Levels);
			});
		}
		if (kind == QStringLiteral("image") || kind == QStringLiteral("model") || kind == QStringLiteral("audio") || kind == QStringLiteral("package")) {
			connect(addEntry(with, QStringLiteral("codeFilesOpenAsset"), QStringLiteral("open"), pageLabelForPath(path)), &QAction::triggered, this, [this, path]() {
				openDroppedPath(path);
			});
		}
		connect(addEntry(with, QStringLiteral("codeFilesOpenText"), QStringLiteral("code"), tr("Code, as Text")), &QAction::triggered, this, [this, path]() {
			if (openCodeFile(path)) { setMode(StudioMode::Code); }
		});
		menu.addSeparator();
	}
	connect(addEntry(nullptr, QStringLiteral("codeFilesNewFile"), QStringLiteral("add"), tr("New File Here…")), &QAction::triggered, this,
		[this, targetFolder]() { createCodeFileIn(targetFolder); });
	connect(addEntry(nullptr, QStringLiteral("codeFilesNewFolder"), QStringLiteral("folder"), tr("New Folder…")), &QAction::triggered, this,
		[this, targetFolder]() { createCodeFolderIn(targetFolder); });
	if (!isRoot) {
		connect(addEntry(nullptr, QStringLiteral("codeFilesRename"), QStringLiteral("rename"), tr("Rename…")), &QAction::triggered, this,
			[this, path, folder]() { renameCodeFilesPath(path, folder); });
#ifdef Q_OS_WIN
		const QString trashLabel = tr("Move to Recycle Bin");
#else
		const QString trashLabel = tr("Move to Trash");
#endif
		connect(addEntry(nullptr, QStringLiteral("codeFilesDelete"), QStringLiteral("delete"), trashLabel), &QAction::triggered, this,
			[this, path, folder]() { trashCodeFilesPath(path, folder); });
	}
	menu.addSeparator();
	connect(addEntry(nullptr, QStringLiteral("codeFilesFindInFolder"), QStringLiteral("search"), tr("Find in Folder…")), &QAction::triggered, this,
		[this, targetFolder]() { findInCodeFolder(targetFolder); });
	connect(addEntry(nullptr, QStringLiteral("codeFilesReveal"), QStringLiteral("external"), tr("Reveal in File Manager")), &QAction::triggered, this,
		[this, targetFolder]() {
			if (!QDesktopServices::openUrl(QUrl::fromLocalFile(targetFolder))) {
				statusBar()->showMessage(tr("The file manager could not show %1.").arg(nativeFilePath(targetFolder)));
				return;
			}
			statusBar()->showMessage(tr("Showed %1 in the file manager.").arg(nativeFilePath(targetFolder)), 4000);
		});
	connect(addEntry(nullptr, QStringLiteral("codeFilesCopyPath"), QStringLiteral("copy"), tr("Copy Path")), &QAction::triggered, this, [this, path]() {
		QGuiApplication::clipboard()->setText(nativeFilePath(path));
		statusBar()->showMessage(tr("Copied %1.").arg(nativeFilePath(path)), 4000);
	});
	connect(addEntry(nullptr, QStringLiteral("codeFilesCopyRelativePath"), QStringLiteral("copy"), tr("Copy Relative Path")), &QAction::triggered, this,
		[this, path, root]() {
			// Game and project paths use forward slashes on every system.
			const QString relative = QDir(root).relativeFilePath(path);
			QGuiApplication::clipboard()->setText(relative);
			statusBar()->showMessage(tr("Copied %1.").arg(relative), 4000);
		});
	menu.exec(globalPosition);
}

void ApplicationShell::createCodeFileIn(const QString& folder)
{
	bool accepted = false;
	const QString typed = QInputDialog::getText(this, tr("New File"), tr("Name of the new file in %1:").arg(nativeFilePath(folder)),
		QLineEdit::Normal, QString(), &accepted);
	if (!accepted || typed.trimmed().isEmpty()) { return; }
	QString path;
	if (!namedPathBelow(folder, typed, &path)) {
		statusBar()->showMessage(tr("Give the new file a name inside %1.").arg(nativeFilePath(folder)));
		return;
	}
	if (QFileInfo::exists(path)) {
		statusBar()->showMessage(tr("%1 already exists.").arg(nativeFilePath(path)));
		return;
	}
	if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
		statusBar()->showMessage(tr("The folder for %1 could not be created.").arg(nativeFilePath(path)));
		return;
	}
	// Through the same checked write as Save As, from an empty UTF-8 document.
	const TextFileWriteTarget target = inspectTextWriteTarget(path);
	if (!target.isValid()) {
		QMessageBox::warning(this, tr("New File"), target.error);
		return;
	}
	const TextFileSaveResult result = saveTextFileAs(decodeTextFile({}), QString(), target, false);
	if (!result.succeeded) {
		QMessageBox::warning(this, tr("New File"), result.error);
		return;
	}
	if (m_codeFilesPanel) { m_codeFilesPanel->updateFile(path); }
	recordActivity(tr("New File"), nativeFilePath(path), QStringLiteral("code"), OperationState::Completed, tr("Created %1.").arg(QFileInfo(path).fileName()));
	if (openCodeFile(path)) { setMode(StudioMode::Code); }
	statusBar()->showMessage(tr("Created %1.").arg(nativeFilePath(path)), 4000);
}

void ApplicationShell::createCodeFolderIn(const QString& folder)
{
	bool accepted = false;
	const QString typed = QInputDialog::getText(this, tr("New Folder"), tr("Name of the new folder in %1:").arg(nativeFilePath(folder)),
		QLineEdit::Normal, QString(), &accepted);
	if (!accepted || typed.trimmed().isEmpty()) { return; }
	QString path;
	if (!namedPathBelow(folder, typed, &path)) {
		statusBar()->showMessage(tr("Give the new folder a name inside %1.").arg(nativeFilePath(folder)));
		return;
	}
	if (QFileInfo::exists(path)) {
		statusBar()->showMessage(tr("%1 already exists.").arg(nativeFilePath(path)));
		return;
	}
	if (!QDir().mkpath(path)) {
		statusBar()->showMessage(tr("%1 could not be created.").arg(nativeFilePath(path)));
		return;
	}
	if (m_codeFilesPanel) { m_codeFilesPanel->addFolder(path); }
	statusBar()->showMessage(tr("Created the folder %1.").arg(nativeFilePath(path)), 4000);
}

void ApplicationShell::renameCodeFilesPath(const QString& path, bool folder)
{
	const QFileInfo info(path);
	if (!info.exists()) {
		statusBar()->showMessage(tr("%1 is no longer there.").arg(nativeFilePath(path)));
		if (m_codeFilesPanel) { m_codeFilesPanel->removePath(path); }
		return;
	}
	const QString project = m_settings.currentProjectPath();
	if (!project.isEmpty() && pathCovers(path, projectManifestPath(project))) {
		statusBar()->showMessage(tr("The project manifest keeps its name; rename the project from the Workspace page."));
		return;
	}
	if (m_packageArchive.isOpen() && pathCovers(path, m_packageArchive.sourcePath())) {
		statusBar()->showMessage(tr("%1 is the open package. Close it before renaming it.").arg(nativeFilePath(m_packageArchive.sourcePath())));
		return;
	}
	if (pathCovers(path, m_levelMapDocument.sourcePath) && levelMapHasUnsavedEdits()) {
		statusBar()->showMessage(tr("The map open in Levels has unsaved edits. Save it before renaming %1.").arg(info.fileName()));
		return;
	}
	bool accepted = false;
	const QString typed = QInputDialog::getText(this, folder ? tr("Rename Folder") : tr("Rename File"),
		tr("New name for %1:").arg(info.fileName()), QLineEdit::Normal, info.fileName(), &accepted).trimmed();
	if (!accepted || typed.isEmpty() || typed == info.fileName()) { return; }
	if (typed.contains(QLatin1Char('/')) || typed.contains(QLatin1Char('\\')) || typed == QStringLiteral(".") || typed == QStringLiteral("..")) {
		statusBar()->showMessage(tr("A new name cannot hold a folder; use New Folder and move the file in the file manager."));
		return;
	}
	if (!portableNamePart(typed)) {
		statusBar()->showMessage(tr("%1 cannot be used as a name: it holds one of : * ? \" < > |, ends in a dot or space, or is a name Windows reserves.").arg(typed));
		return;
	}
	const QString target = QDir::cleanPath(info.absoluteDir().filePath(typed));
	// A change of case only is the same file on Windows and macOS.
	const bool caseOnly = typed.compare(info.fileName(), Qt::CaseInsensitive) == 0;
	if (QFileInfo::exists(target) && !caseOnly) {
		statusBar()->showMessage(tr("%1 already exists.").arg(nativeFilePath(target)));
		return;
	}
	// Qt renames a change of case in place where the two names are one file,
	// and refuses (leaving the file alone) where they are two.
	const bool renamed = folder ? QDir().rename(path, target) : QFile::rename(path, target);
	if (!renamed) {
		QMessageBox::warning(this, folder ? tr("Rename Folder") : tr("Rename File"),
			tr("%1 could not be renamed. Another program may be using it.").arg(nativeFilePath(path)));
		return;
	}
	// Open tabs follow the file: same document, undo history and caret.
	bool retargeted = false;
	for (int index = 0; index < m_codeTabs.size(); ++index) {
		CodeTab& tab = m_codeTabs[index];
		if (tab.path.isEmpty() || tab.packageCopy || !pathCovers(path, tab.path)) { continue; }
		const QString oldPath = tab.path;
		const QString newPath = movedPath(path, target, oldPath);
		tab.path = newPath;
		tab.source.path = newPath;
		tab.source.resolvedPath = QFileInfo(newPath).canonicalFilePath().isEmpty() ? newPath : QFileInfo(newPath).canonicalFilePath();
		if (tab.languageOverride.isEmpty()) { tab.highlighter->setLanguage(studioLanguageForPath(newPath)); }
		const QString watched = normalizeDocumentWatchPath(oldPath);
		if (!watchedPathHeld(watched)) {
			m_documentWatcher.unregisterPath(watched);
			m_ignoredExternalChanges.remove(watched);
		}
		m_documentWatcher.registerPath(newPath, DocumentWatchRole::CodeEditor);
		m_documentWatcher.refreshBaseline(newPath);
		m_settings.recordRecentFile(QStringLiteral("code"), newPath);
		if (index == m_codeTab) { m_codeFilePath = newPath; }
		retargeted = true;
	}
	if (m_entityDefinitionPath && pathCovers(path, m_entityDefinitionPath->text().trimmed())) {
		m_entityDefinitionPath->setText(movedPath(path, target, m_entityDefinitionPath->text().trimmed()));
		reloadEntityDefinitions();
	}
	if (pathCovers(path, m_levelMapDocument.sourcePath)) { loadLevelMapPath(movedPath(path, target, m_levelMapDocument.sourcePath)); }
	if (m_codeFilesPanel) {
		m_codeFilesPanel->removePath(path);
		if (folder) { refreshCodeWorkspaceTree(true); }
		else { m_codeFilesPanel->updateFile(target); }
	}
	invalidateDefinitionIndex();
	if (retargeted) {
		refreshCodeTabLabels();
		if (hasCodeDocument()) {
			refreshCodeFileStatus(m_codeDirty ? tr("Modified") : QString());
			followCodeFileInTree(m_codeFilePath);
		}
		scheduleCodeLanguageSync();
		recordSessionIfChanged();
		refreshCommandEnablement();
	}
	recordActivity(folder ? tr("Rename Folder") : tr("Rename File"), nativeFilePath(target), QStringLiteral("code"), OperationState::Completed,
		tr("Renamed %1 to %2.").arg(info.fileName(), typed));
	statusBar()->showMessage(tr("Renamed %1 to %2.").arg(info.fileName(), typed), 4000);
}

void ApplicationShell::trashCodeFilesPath(const QString& path, bool folder)
{
	const QFileInfo info(path);
	if (!info.exists()) {
		if (m_codeFilesPanel) { m_codeFilesPanel->removePath(path); }
		return;
	}
	const QString project = m_settings.currentProjectPath();
	if (!project.isEmpty() && pathCovers(path, projectManifestPath(project))) {
		statusBar()->showMessage(tr("The project manifest cannot be moved to the bin from here."));
		return;
	}
	if (m_packageArchive.isOpen() && pathCovers(path, m_packageArchive.sourcePath())) {
		statusBar()->showMessage(tr("%1 is the open package. Close it first.").arg(nativeFilePath(m_packageArchive.sourcePath())));
		return;
	}
	if (pathCovers(path, m_levelMapDocument.sourcePath)) {
		statusBar()->showMessage(tr("%1 is open in Levels. Close the map first.").arg(QFileInfo(m_levelMapDocument.sourcePath).fileName()));
		return;
	}
	QVector<QTextDocument*> openDocuments;
	for (const CodeTab& tab : std::as_const(m_codeTabs)) {
		if (tab.path.isEmpty() || tab.packageCopy || !pathCovers(path, tab.path)) { continue; }
		if (tab.document->isModified()) {
			statusBar()->showMessage(tr("%1 has unsaved edits in Code. Save or close it first.").arg(QFileInfo(tab.path).fileName()));
			return;
		}
		openDocuments << tab.document;
	}
#ifdef Q_OS_WIN
	const QString title = tr("Move to Recycle Bin");
	const QString question = folder ? tr("Move the folder %1 and everything in it to the Recycle Bin?").arg(nativeFilePath(path))
					: tr("Move %1 to the Recycle Bin?").arg(nativeFilePath(path));
#else
	const QString title = tr("Move to Trash");
	const QString question = folder ? tr("Move the folder %1 and everything in it to the Trash?").arg(nativeFilePath(path))
					: tr("Move %1 to the Trash?").arg(nativeFilePath(path));
#endif
	QMessageBox box(QMessageBox::Warning, title, question, QMessageBox::Cancel, this);
	box.setObjectName(QStringLiteral("codeFilesTrashQuestion"));
	box.setTextFormat(Qt::PlainText);
	QPushButton* move = box.addButton(title, QMessageBox::DestructiveRole);
	move->setObjectName(QStringLiteral("codeFilesTrashConfirm"));
	box.setDefaultButton(QMessageBox::Cancel);
	box.exec();
	if (box.clickedButton() != move) { return; }
	// The system's bin only: if it is unavailable nothing is deleted.
	if (!QFile::moveToTrash(path)) {
		QMessageBox::warning(this, title, tr("%1 could not be moved to the bin, so nothing was deleted.").arg(nativeFilePath(path)));
		return;
	}
	for (QTextDocument* document : std::as_const(openDocuments)) {
		if (const int index = codeTabIndexOf(document); index >= 0) { closeCodeTab(index); }
	}
	if (m_codeFilesPanel) { m_codeFilesPanel->removePath(path); }
	invalidateDefinitionIndex();
	recordActivity(title, nativeFilePath(path), QStringLiteral("code"), OperationState::Completed, tr("Moved %1 to the bin.").arg(info.fileName()));
	statusBar()->showMessage(tr("Moved %1 to the bin.").arg(info.fileName()), 4000);
}

void ApplicationShell::findInCodeFolder(const QString& folder)
{
	if (!m_codeSearchPanel || !m_codeFilesPanel) { return; }
	setMode(StudioMode::Code);
	if (m_codeOutputTabs) { m_codeOutputTabs->setCurrentWidget(m_codeSearchPanel); }
	const QString root = m_codeFilesPanel->rootPath();
	const QString relative = samePath(folder, root) ? QString() : QDir(root).relativeFilePath(folder);
	// Search Results takes an include pattern; a pattern with a slash matches
	// the path below the project, and its wildcard spans folders.
	if (auto* include = m_codeSearchPanel->findChild<QLineEdit*>(QStringLiteral("projectSearchInclude"))) {
		include->setText(relative.isEmpty() ? QString() : relative + QStringLiteral("/*"));
	}
	if (auto* filters = m_codeSearchPanel->findChild<QToolButton*>(QStringLiteral("projectSearchFilters")); filters && !relative.isEmpty()) {
		filters->setChecked(true);
	}
	if (m_codeFind) {
		m_codeFind->setFocus(Qt::OtherFocusReason);
		m_codeFind->selectAll();
	}
	statusBar()->showMessage(relative.isEmpty() ? tr("Find in the whole project: type what to find, then choose Search.")
						     : tr("Find in %1: type what to find, then choose Search.").arg(relative), 6000);
}

void ApplicationShell::openCodeFileFromDisk()
{
	const QString start = !m_codeFilePath.isEmpty() && !m_codeFileIsPackageCopy ? QFileInfo(m_codeFilePath).absolutePath() : m_settings.currentProjectPath();
	const QString patterns = QStringLiteral("*.qc *.qh *.src *.cfg *.rc *.shader *.mtr *.def *.fgd *.ent *.map *.menu *.txt *.json *.ini *.c *.h *.cpp *.acs *.zs *.zsc *.deh *.bex *.lua *.py");
	const QStringList paths = QFileDialog::getOpenFileNames(this, tr("Open File"), start,
		tr("Scripts, configs and code (%1);;All files (*)").arg(patterns));
	bool opened = false;
	for (const QString& path : paths) { opened |= openCodeFile(QFileInfo(path).absoluteFilePath()); }
	if (opened) { setMode(StudioMode::Code); }
}

void ApplicationShell::revealCodeFileInFiles()
{
	if (m_codeFilePath.isEmpty() || !m_codeFilesPanel || !m_codeTree) {
		statusBar()->showMessage(tr("Open a saved file in the code editor first."));
		return;
	}
	setMode(StudioMode::Code);
	if (m_codeLeadingSidebar) {
		m_codeLeadingSidebar->showPage(QStringLiteral("files"));
	} else if (auto* tabs = findChild<QTabWidget*>(QStringLiteral("codeSideTabs"))) {
		tabs->setCurrentWidget(m_codeFilesPanel);
	}
	m_codeFilesPanel->setCurrentPath(m_codeFilePath);
	if (m_codeFilesPanel->busy()) {
		// The scan marks the file's row when it is done.
		m_codeTree->setFocus(Qt::OtherFocusReason);
		statusBar()->showMessage(tr("Finding %1 in the Files list…").arg(QFileInfo(m_codeFilePath).fileName()), 4000);
		return;
	}
	QTreeWidgetItem* row = m_codeTree->currentItem();
	if (row && row->isHidden() && m_codeTreeFilter && !m_codeTreeFilter->text().isEmpty()) {
		// The filter hides it: clear it, and the row shows again.
		m_codeTreeFilter->clear();
		m_codeFilesPanel->setCurrentPath(m_codeFilePath);
		row = m_codeTree->currentItem();
	}
	if (!row || !samePath(row->data(0, Qt::UserRole).toString(), m_codeFilePath)) {
		statusBar()->showMessage(m_codeFileIsPackageCopy ? tr("%1 is a copy from a package; reveal it on the Packages page.").arg(QFileInfo(m_codeFilePath).fileName())
								 : tr("%1 is not in the project's file list.").arg(nativeFilePath(m_codeFilePath)));
		return;
	}
	for (QTreeWidgetItem* parent = row->parent(); parent; parent = parent->parent()) { parent->setExpanded(true); }
	m_codeTree->scrollToItem(row);
	m_codeTree->setFocus(Qt::OtherFocusReason);
}

// ---------------------------------------------------------------------------
// Following references
// ---------------------------------------------------------------------------

bool ApplicationShell::openCodeAssetReferenceAtCaret()
{
	if (!m_codeEditor || !hasCodeDocument() || m_codeFilePath.isEmpty()) { return false; }
	const QTextCursor cursor = m_codeEditor->textCursor();
	const QTextBlock block = cursor.block();
	const CaretToken token = tokenAtCaret(block.text(), cursor.positionInBlock());
	const QString reference = QDir::fromNativeSeparators(token.text.trimmed());
	if (reference.isEmpty()) { return false; }
	const CodeTab& tab = m_codeTabs.at(m_codeTab);
	const QString project = m_settings.currentProjectPath();
	QString virtualPath = tab.packageVirtualPath;
	if (virtualPath.isEmpty()) {
		const QString relative = project.isEmpty() ? QString() : QDir(project).relativeFilePath(m_codeFilePath);
		virtualPath = relative.isEmpty() || QDir::isAbsolutePath(relative) || relative.startsWith(QStringLiteral("..")) ? QFileInfo(m_codeFilePath).fileName() : relative;
	}
	const QString suffix = QFileInfo(virtualPath).suffix().toLower();

	// What the reference names: its kind and the game paths to try.
	QString kind;
	QStringList candidates;
	QString lumpName;
	QString shaderName;
	if (suffix == QStringLiteral("shader") || suffix == QStringLiteral("mtr")) {
		// A stage's or the editor's image: "map textures/base_wall/foo.tga".
		// Words without a folder (blend modes, keywords) are not paths.
		if (token.quoted || !reference.contains(QLatin1Char('/')) || reference.startsWith(QLatin1Char('$'))) { return false; }
		kind = QStringLiteral("texture");
		candidates << reference;
		const QString stem = QFileInfo(reference).suffix().isEmpty() ? reference : reference.left(reference.size() - QFileInfo(reference).suffix().size() - 1);
		for (const char* extension : {".tga", ".jpg", ".png", ".dds"}) {
			const QString candidate = stem + QLatin1String(extension);
			if (!candidates.contains(candidate, Qt::CaseInsensitive)) { candidates << candidate; }
		}
		shaderName = stem;
	} else {
		const QString language = scriptLanguageForPath(virtualPath);
		if (language.isEmpty()) { return false; }
		const QString text = m_codeEditor->document()->characterCount() <= kAssetScanCharacterLimit
			? m_codeEditor->toPlainText()
			: (language == QStringLiteral("quakec") ? QStringLiteral("void() caret = {\n%1\n};\n").arg(block.text()) : block.text());
		const int line = m_codeEditor->document()->characterCount() <= kAssetScanCharacterLimit ? block.blockNumber() + 1
			: (language == QStringLiteral("quakec") ? 2 : 1);
		ScriptReferenceScan scan;
		QStringList includes;
		scanScriptText(language, text, virtualPath, {}, &scan, &includes);
		const ScriptAssetReference* found = nullptr;
		for (const ScriptAssetReference& candidate : std::as_const(scan.references)) {
			if (candidate.line != line) { continue; }
			if (candidate.reference.compare(reference, Qt::CaseInsensitive) == 0 || candidate.candidates.contains(reference, Qt::CaseInsensitive)
				|| (!candidate.lumpName.isEmpty() && candidate.lumpName.compare(reference, Qt::CaseInsensitive) == 0)
				|| (!candidate.shaderName.isEmpty() && candidate.shaderName.compare(reference, Qt::CaseInsensitive) == 0)
				|| (!candidate.soundName.isEmpty() && candidate.soundName.compare(reference, Qt::CaseInsensitive) == 0)) {
				found = &candidate;
				break;
			}
		}
		if (found) {
			kind = found->kind;
			candidates = found->candidates;
			lumpName = found->lumpName;
			shaderName = found->shaderName;
		} else if (includes.contains(reference, Qt::CaseInsensitive)) {
			// #include and include name another script, beside this one or
			// from the project's root.
			kind = QStringLiteral("script");
			const QString folder = QFileInfo(virtualPath).path();
			candidates << (folder == QStringLiteral(".") ? reference : folder + QLatin1Char('/') + reference) << reference;
		} else {
			return false;
		}
	}

	QVector<AssetTarget> targets;
	QSet<QString> seen;
	const auto addTarget = [&](AssetTarget target) {
		const QString key = target.source + QLatin1Char('\n') + target.path.toCaseFolded();
		if (!seen.contains(key)) {
			seen.insert(key);
			targets.push_back(std::move(target));
		}
	};
	// The open package, staged edits included.
	const PackageArchive& package = packageViewArchive();
	if (package.isOpen()) {
		const QString packageName = QFileInfo(package.sourcePath()).fileName();
		for (const PackageEntry& entry : package.entries()) {
			const bool matches = std::any_of(candidates.cbegin(), candidates.cend(), [&](const QString& candidate) {
				return entry.virtualPath.compare(candidate, Qt::CaseInsensitive) == 0;
			}) || (!lumpName.isEmpty() && QFileInfo(entry.virtualPath).completeBaseName().compare(lumpName, Qt::CaseInsensitive) == 0);
			if (!matches) { continue; }
			const QString virtualEntry = entry.virtualPath;
			addTarget({virtualEntry, tr("Open package %1").arg(packageName), pageLabelForPath(virtualEntry), [this, virtualEntry]() { openPackageEntry(virtualEntry); }});
		}
		if (kind == QStringLiteral("texture") || kind == QStringLiteral("image")) {
			if (const QString texture = resolveTextureReference(shaderName.isEmpty() ? reference : shaderName); !texture.isEmpty()) {
				addTarget({texture, tr("Open package %1").arg(packageName), pageLabelForPath(texture), [this, texture]() { openPackageEntry(texture); }});
			}
		}
	}
	// Loose files: below the project, or a folder above the script that holds
	// the game path ("mymod/progs/ogre.mdl" for "mymod/src/weapons.qc").
	QStringList folders;
	const QString scriptFolder = QFileInfo(m_codeFilePath).absolutePath();
	const bool inProject = !project.isEmpty() && pathCovers(project, scriptFolder);
	for (QDir folder(scriptFolder); ; ) {
		folders << folder.absolutePath();
		// Up to the project's root, or a few levels for a file outside it.
		if ((inProject && samePath(folder.absolutePath(), project)) || folders.size() >= 8 || !folder.cdUp()) { break; }
	}
	if (!project.isEmpty() && !folders.contains(QFileInfo(project).absoluteFilePath())) { folders << QFileInfo(project).absoluteFilePath(); }
	if (!tab.packageCopy) {
		for (const QString& folder : std::as_const(folders)) {
			for (const QString& candidate : std::as_const(candidates)) {
				const QString absolute = QDir::cleanPath(QDir(folder).filePath(candidate));
				if (!QFileInfo(absolute).isFile()) { continue; }
				const QString label = !project.isEmpty() && pathCovers(project, absolute) ? QDir(project).relativeFilePath(absolute) : nativeFilePath(absolute);
				addTarget({label, tr("Project"), pageLabelForPath(absolute), [this, absolute]() {
					const QString fileSuffix = QFileInfo(absolute).suffix().toLower();
					if (fileSuffix == QStringLiteral("shader") || fileSuffix == QStringLiteral("mtr")) {
						openMaterialScript(absolute);
						setMode(StudioMode::Shaders);
					} else if (assetPreviewKindForPath(absolute) == AssetPreviewKind::Text || isCodeFileCandidate(absolute)) {
						if (projectFileKindId(absolute) == QStringLiteral("map")) {
							openDroppedPath(absolute);
						} else if (openCodeFile(absolute)) {
							setMode(StudioMode::Code);
						}
					} else {
						openDroppedPath(absolute);
					}
				}});
			}
		}
	}
	// A Quake III shader the project's scripts declare.
	if (!shaderName.isEmpty() && m_definitionIndexValid) {
		for (const CodeSymbol& symbol : std::as_const(m_definitionIndex.symbols)) {
			if (symbol.kind != QStringLiteral("shader") || symbol.name.compare(shaderName, Qt::CaseInsensitive) != 0) { continue; }
			const QString script = symbol.filePath;
			const QString name = symbol.name;
			addTarget({name, tr("Project shader %1").arg(symbol.relativePath), tr("Materials"), [this, script, name]() {
				openMaterialScript(script);
				setMode(StudioMode::Shaders);
				if (m_materialWorkbench) { m_materialWorkbench->revealMaterial(name); }
			}});
		}
	}
	// The game's own packages, from the installation's asset register when it
	// has been built (Package and Release indexes it). Opening one of these
	// replaces the open package, so it is always offered, never taken.
	// Only when nothing nearer has it: a project or package file of the same
	// path is the one the game loads.
	GameInstallationProfile installation;
	if (targets.isEmpty() && selectedGameInstallation(&installation)) {
		GameAssetRegister stock;
		if (gameAssetRegisterStatus(installation, &stock).loaded) {
			for (const QString& candidate : std::as_const(candidates)) {
				const GameAssetRegisterFile* file = stock.file(candidate);
				const GameAssetRegisterSource* source = file ? stock.source(file->source) : nullptr;
				if (!source || source->absolutePath.isEmpty()) { continue; }
				const QString packagePath = source->absolutePath;
				const QString entryPath = file->path;
				AssetTarget target {entryPath, tr("Base package %1").arg(source->label.isEmpty() ? source->relativePath : source->label),
					pageLabelForPath(entryPath), [this, packagePath, entryPath]() {
						if (!confirmStagedPackageChangesHandled()) { return; }
						loadPackagePath(packagePath);
						if (m_packageArchive.isOpen() && samePath(m_packageArchive.sourcePath(), packagePath)) {
							openPackageEntry(entryPath);
						}
					}};
				target.replacesPackage = true;
				addTarget(std::move(target));
			}
		}
	}

	if (targets.isEmpty()) {
		statusBar()->showMessage(tr("%1 \"%2\" is not in the project, the open package or the game's base packages.").arg(assetKindLabel(kind), reference));
		return true;
	}
	if (targets.size() == 1 && !targets.first().replacesPackage) {
		rememberPlace();
		targets.first().open();
		return true;
	}
	if (!m_codeAssetPicker) {
		m_codeAssetPicker = new QuickOpenDialog(this);
		m_codeAssetPicker->setObjectName(QStringLiteral("codeAssetPicker"));
		m_codeAssetPicker->setPurpose({tr("Open Asset"), tr("Type part of the asset's path or where it is"), tr("Matching assets"),
			tr("No asset to open."), tr("No asset matches \"%1\"."), tr("Enter opens the asset on its page; one from a base package opens that package in Packages. Escape closes.")});
	}
	disconnect(m_codeAssetPicker, &QuickOpenDialog::entryChosen, this, nullptr);
	connect(m_codeAssetPicker, &QuickOpenDialog::entryChosen, this, [this, targets](const QString& key) {
		bool ok = false;
		const int index = key.toInt(&ok);
		if (!ok || index < 0 || index >= targets.size()) { return; }
		rememberPlace();
		targets.at(index).open();
	});
	QVector<QuickOpenEntry> entries;
	for (int index = 0; index < targets.size(); ++index) {
		entries.push_back({QString::number(index), targets.at(index).path, targets.at(index).source, targets.at(index).page});
	}
	m_codeAssetPicker->setEntries(entries);
	m_codeAssetPicker->show();
	m_codeAssetPicker->raise();
	m_codeAssetPicker->activateWindow();
	m_codeAssetPicker->focusFilter();
	return true;
}

void ApplicationShell::previewCodeMaterial()
{
	if (!hasCodeDocument() || m_codeFilePath.isEmpty() || !m_codeEditor) {
		statusBar()->showMessage(tr("Open a .shader or .mtr script in the code editor first."));
		return;
	}
	const QString suffix = QFileInfo(m_codeFilePath).suffix().toLower();
	if (suffix != QStringLiteral("shader") && suffix != QStringLiteral("mtr")) {
		statusBar()->showMessage(tr("Preview in Materials works on .shader and .mtr scripts."));
		return;
	}
	if (!m_materialWorkbench) { return; }
	const QString path = m_codeFilePath;
	if (m_codeEditor->document()->isModified()) {
		QMessageBox box(QMessageBox::Question, tr("Preview in Materials"),
			tr("Materials reads %1 from disk. Save your edits first?").arg(QFileInfo(path).fileName()), QMessageBox::Cancel, this);
		box.setObjectName(QStringLiteral("codePreviewMaterialSave"));
		QPushButton* save = box.addButton(tr("Save and Preview"), QMessageBox::AcceptRole);
		save->setObjectName(QStringLiteral("codePreviewMaterialSaveButton"));
		QPushButton* saved = box.addButton(tr("Preview the Saved Text"), QMessageBox::DestructiveRole);
		box.setDefaultButton(save);
		box.exec();
		if (box.clickedButton() == save) {
			if (!saveCodeFile()) { return; }
		} else if (box.clickedButton() != saved) {
			return;
		}
	}
	const QString name = materialNameAt(m_codeEditor->toPlainText(), m_codeEditor->textCursor().position());
	openMaterialScript(path);
	setMode(StudioMode::Shaders);
	if (!name.isEmpty()) { m_materialWorkbench->revealMaterial(name); }
	statusBar()->showMessage(name.isEmpty() ? tr("Showing %1 on the Materials page.").arg(QFileInfo(path).fileName())
						: tr("Showing %1 from %2 on the Materials page.").arg(name, QFileInfo(path).fileName()), 4000);
}

void ApplicationShell::findMapsUsingCodeClass()
{
	if (!m_codeEditor || !hasCodeDocument() || !m_codeSearchPanel) {
		statusBar()->showMessage(tr("Open a file in the code editor first."));
		return;
	}
	QString name = m_codeEditor->textCursor().selectedText().trimmed();
	if (name.contains(QChar::ParagraphSeparator) || name.contains(QLatin1Char(' '))) { name.clear(); }
	if (name.isEmpty()) {
		// A quoted class name ("monster_army") or the identifier at the caret.
		const CaretToken token = tokenAtCaret(m_codeEditor->textCursor().block().text(), m_codeEditor->textCursor().positionInBlock());
		name = token.quoted ? token.text.trimmed() : codeIdentifierAtCaret();
	}
	static const QRegularExpression className(QStringLiteral(R"(^[A-Za-z_][A-Za-z0-9_]*$)"));
	if (name.isEmpty() || !className.match(name).hasMatch()) {
		statusBar()->showMessage(tr("Put the caret on an entity class name to find the maps that place it."));
		return;
	}
	const QString project = m_settings.currentProjectPath();
	const QString root = !project.isEmpty() ? project : (m_codeFileIsPackageCopy || m_codeFilePath.isEmpty() ? QString() : QFileInfo(m_codeFilePath).absolutePath());
	if (root.isEmpty()) {
		statusBar()->showMessage(tr("Open a project to search its maps."));
		return;
	}
	setMode(StudioMode::Code);
	if (m_codeOutputTabs) { m_codeOutputTabs->setCurrentWidget(m_codeSearchPanel); }
	AssetTextSearchRequest request;
	request.rootPath = root;
	// Map editors write each key and value quoted, one space apart.
	request.findText = QStringLiteral("\"classname\" \"%1\"").arg(name);
	request.includeGlobs = {QStringLiteral("*.map")};
	request.caseSensitive = false;
	m_codeSearchPanel->startSearch(request);
	statusBar()->showMessage(tr("Searching the project's maps for %1…").arg(name), 4000);
}

// ---------------------------------------------------------------------------
// Entity definitions and spawn functions
// ---------------------------------------------------------------------------

void ApplicationShell::openEntityDefinitionFile(const QString& path)
{
	const QFileInfo info(path);
	// Quake engines and ericw-tools read maps/<name>.ent as the map's own
	// replacement entity lump: text to edit, never a definition set.
	const bool entityLump = info.suffix().compare(QStringLiteral("ent"), Qt::CaseInsensitive) == 0
		&& info.absoluteDir().dirName().compare(QStringLiteral("maps"), Qt::CaseInsensitive) == 0;
	const QString current = m_entityDefinitionPath ? m_entityDefinitionPath->text().trimmed() : QString();
	const bool alreadyUsed = samePath(current, path);
	// Away from Code, a file opened while Levels has no definition path of its
	// own becomes it, as before; a path already set is never replaced unasked.
	if (!entityLump && m_entityDefinitionPath && currentMode() != StudioMode::Code && (current.isEmpty() || alreadyUsed)) {
		m_entityDefinitionPath->setText(path);
		reloadEntityDefinitions();
		setMode(StudioMode::Levels);
		return;
	}
	if (!openCodeFile(path)) { return; }
	setMode(StudioMode::Code);
	if (entityLump) {
		statusBar()->showMessage(tr("%1 is a map's entity lump, opened as text. Levels keeps its entity definitions.").arg(info.fileName()), 6000);
	} else if (m_entityDefinitionPath && !alreadyUsed) {
		offerEntityDefinitionPath(path);
	}
}

void ApplicationShell::offerEntityDefinitionPath(const QString& path)
{
	if (!m_entityDefinitionPath) { return; }
	const QString name = QFileInfo(path).fileName();
	// The bar holds one notice; one already shown (a recovery offer) stays.
	if (!m_noticeBar || m_noticeBar->isVisible()) {
		statusBar()->showMessage(tr("Opened %1 as text. To check maps with it, choose it under Levels > Entity definitions.").arg(name), 8000);
		return;
	}
	const QString current = m_entityDefinitionPath->text().trimmed();
	m_noticeBar->showNotice(QStringLiteral("info"), tr("Opened %1 as text.").arg(name),
		current.isEmpty() ? tr("Levels finds entity definitions in the project's usual folders. Check maps with this file instead?")
				  : tr("Levels reads entity definitions from %1. Check maps with this file instead?").arg(nativeFilePath(current)));
	QPushButton* use = m_noticeBar->addAction(tr("Use as Entity Definitions"), QStringLiteral("entity"), true);
	use->setObjectName(QStringLiteral("noticeUseEntityDefinitions"));
	connect(use, &QPushButton::clicked, this, [this, path]() {
		m_noticeBar->dismiss();
		m_entityDefinitionPath->setText(path);
		reloadEntityDefinitions();
		statusBar()->showMessage(tr("Levels now reads entity definitions from %1.").arg(nativeFilePath(path)), 6000);
	});
}

bool ApplicationShell::entitySpawnFunction(const QString& className, CodeSymbol* symbol, bool* indexReady)
{
	if (indexReady) { *indexReady = false; }
	if (className.trimmed().isEmpty() || !symbol) { return false; }
	const QString root = codeIndexRoot();
	const bool ready = m_definitionIndexValid && !root.isEmpty() && samePath(m_definitionIndex.rootPath, root);
	if (indexReady) { *indexReady = ready; }
	const QString cName = QStringLiteral("SP_") + className;
	std::optional<CodeSymbol> best;
	QSet<QString> openPaths;
	const auto consider = [&](const CodeSymbol& candidate) {
		if (candidate.kind != QStringLiteral("function")) { return; }
		const QString suffix = QFileInfo(candidate.filePath).suffix().toLower();
		const bool quakeC = (suffix == QStringLiteral("qc") || suffix == QStringLiteral("qh")) && candidate.name.compare(className, Qt::CaseInsensitive) == 0;
		const bool gameC = (suffix == QStringLiteral("c") || suffix == QStringLiteral("cpp")) && candidate.name.compare(cName, Qt::CaseInsensitive) == 0;
		if (!quakeC && !gameC) { return; }
		// A definition in a .qc beats one in a header.
		if (!best || (suffix != QStringLiteral("qh") && QFileInfo(best->filePath).suffix().compare(QStringLiteral("qh"), Qt::CaseInsensitive) == 0)) { best = candidate; }
	};
	// Open files first, as they are now (unsaved edits included); their
	// saved copies in the index are passed over.
	for (int tab = 0; tab < m_codeTabs.size(); ++tab) {
		const CodeTab& codeTab = m_codeTabs.at(tab);
		const QString suffix = QFileInfo(codeTab.path).suffix().toLower();
		if (codeTab.path.isEmpty() || codeTab.packageCopy
			|| (suffix != QStringLiteral("qc") && suffix != QStringLiteral("qh") && suffix != QStringLiteral("c") && suffix != QStringLiteral("cpp"))) {
			continue;
		}
		openPaths.insert(pathKey(codeTab.path));
		for (const CodeSymbol& candidate : codeLiveSymbols(tab)) { consider(candidate); }
	}
	if (ready) {
		for (const CodeSymbol& candidate : std::as_const(m_definitionIndex.symbols)) {
			if (!openPaths.contains(pathKey(candidate.filePath))) { consider(candidate); }
		}
	}
	if (!best) { return false; }
	*symbol = *best;
	return true;
}

void ApplicationShell::findEntitySpawnFunction()
{
	if (codeIndexRoot().isEmpty()) {
		statusBar()->showMessage(tr("Open a project to look for spawn functions in its code."));
		return;
	}
	// Asked for, so it is an Activity task like Index Code.
	startCodeIndex();
	statusBar()->showMessage(tr("Reading the project's code to find the spawn function…"), 4000);
	if (!m_spawnFunctionTimer) {
		m_spawnFunctionTimer = new QTimer(this);
		m_spawnFunctionTimer->setInterval(300);
		connect(m_spawnFunctionTimer, &QTimer::timeout, this, [this]() {
			if (m_codeIndexWorker && m_codeIndexWorker->busy()) { return; }
			m_spawnFunctionTimer->stop();
			// Never under an edit in progress in the inspector.
			const QWidget* focus = QApplication::focusWidget();
			const bool editing = m_entityInspector && focus && m_entityInspector->viewport()->isAncestorOf(focus);
			if (m_entityInspector && !editing && currentMode() == StudioMode::Levels) { refreshEntityInspector(); }
		});
	}
	m_spawnFunctionTimer->start();
}

AiContextItem ApplicationShell::codeAssistantContextItem(const QString& id) const
{
	AiContextItem result;
	result.id = id;
	if (!m_codeEditor || !hasCodeDocument()) { return result; }
	const QString project = m_settings.currentProjectPath();
	const QString name = m_codeFilePath.isEmpty() ? codeTabName(m_codeTab) : QFileInfo(m_codeFilePath).fileName();
	QString shown = name;
	if (!m_codeFilePath.isEmpty() && !m_codeFileIsPackageCopy) {
		const QString relative = project.isEmpty() ? QString() : QDir(project).relativeFilePath(m_codeFilePath);
		shown = relative.isEmpty() || QDir::isAbsolutePath(relative) || relative.startsWith(QStringLiteral("..")) ? nativeFilePath(m_codeFilePath) : relative;
	} else if (m_codeFileIsPackageCopy && !m_codeTabs.at(m_codeTab).packageVirtualPath.isEmpty()) {
		shown = m_codeTabs.at(m_codeTab).packageVirtualPath;
	}
	const QString language = studioLanguageDisplayName(studioLanguageForPath(m_codeFilePath.isEmpty() ? name : m_codeFilePath));
	const QTextDocument* document = m_codeEditor->document();
	const int lineCount = document->blockCount();
	// "  12| text", numbered from `firstLine` (from 1), so an answer can say
	// which line it means.
	const auto numbered = [](const QStringList& lines, int firstLine, int lastLine) {
		const int width = int(QString::number(lastLine).size());
		QStringList out;
		out.reserve(lines.size());
		for (int index = 0; index < lines.size(); ++index) { out << QStringLiteral("%1| %2").arg(firstLine + index, width).arg(lines.at(index)); }
		return out.join(QLatin1Char('\n'));
	};
	if (id == QStringLiteral("code-selection")) {
		const QTextCursor cursor = m_codeEditor->textCursor();
		if (!cursor.hasSelection()) { return result; }
		QString selected = cursor.selectedText();
		// QTextCursor separates selected paragraphs with U+2029.
		selected.replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
		const QStringList lines = selected.split(QLatin1Char('\n'));
		const int first = document->findBlock(cursor.selectionStart()).blockNumber() + 1;
		const int last = first + int(lines.size()) - 1;
		result.label = tr("Selected code in %1").arg(name);
		result.text = tr("%1 (%2), lines %3 to %4 of %5:").arg(shown, language).arg(first).arg(last).arg(lineCount) + QLatin1Char('\n')
			+ numbered(lines, first, last);
		return result;
	}
	if (id == QStringLiteral("code-file")) {
		// The whole file when it fits, otherwise the lines around the caret,
		// grown both ways within what the Assistant sends (400 lines, 24 KiB).
		constexpr int kLines = 360;
		constexpr qint64 kBytes = 20 * 1024;
		const QTextBlock caret = m_codeEditor->textCursor().block();
		QTextBlock before = caret;
		QTextBlock after = caret;
		QStringList lines {caret.text()};
		QStringList earlier;
		qint64 bytes = caret.text().toUtf8().size() + 8;
		bool grew = true;
		while (grew && lines.size() + earlier.size() < kLines) {
			grew = false;
			if (const QTextBlock previous = before.previous(); previous.isValid()) {
				const qint64 cost = previous.text().toUtf8().size() + 8;
				if (bytes + cost > kBytes) { break; }
				earlier.prepend(previous.text());
				bytes += cost;
				before = previous;
				grew = true;
			}
			if (const QTextBlock next = after.next(); next.isValid() && lines.size() + earlier.size() < kLines) {
				const qint64 cost = next.text().toUtf8().size() + 8;
				if (bytes + cost > kBytes) { break; }
				lines << next.text();
				bytes += cost;
				after = next;
				grew = true;
			}
		}
		const int first = before.blockNumber() + 1;
		const int last = after.blockNumber() + 1;
		const bool whole = first == 1 && last == lineCount;
		result.label = whole ? name : tr("%1, lines %2 to %3").arg(name).arg(first).arg(last);
		const QString header = whole ? tr("%1 (%2), %n line(s); the caret is on line %3:", nullptr, lineCount).arg(shown, language).arg(caret.blockNumber() + 1)
					     : tr("%1 (%2), lines %3 to %4 of %5 around the caret, which is on line %6:").arg(shown, language).arg(first).arg(last).arg(lineCount).arg(caret.blockNumber() + 1);
		result.text = header + QLatin1Char('\n') + numbered(earlier + lines, first, last);
		return result;
	}
	if (id == QStringLiteral("code-problems") && m_codeDiagnostics) {
		QStringList rows;
		for (int row = 0; row < m_codeDiagnostics->count() && rows.size() < 200; ++row) {
			const QListWidgetItem* item = m_codeDiagnostics->item(row);
			// Notes ("No problems found") are not problems.
			if (item->flags() == Qt::NoItemFlags || item->text().trimmed().isEmpty()) { continue; }
			rows << QStringLiteral("- ") + item->text();
		}
		if (rows.isEmpty()) { return result; }
		result.label = tr("Problems in %1").arg(name);
		result.text = tr("Problems listed for %1 (%2):").arg(shown, language) + QLatin1Char('\n') + rows.join(QLatin1Char('\n'));
	}
	return result;
}

void ApplicationShell::openPathFromCommandLineAt(const QString& path, int line, int column)
{
	const QFileInfo info(path);
	const QString absolute = info.absoluteFilePath();
	// A line means the text, whatever page the file opens on otherwise.
	if (line > 0 && info.isFile() && (isCodeFileCandidate(absolute) || assetPreviewKindForPath(absolute) == AssetPreviewKind::Text)) {
		if (openCodeFileAt(absolute, line, column)) { return; }
	}
	openPathFromCommandLine(absolute);
}

} // namespace slopstudio
