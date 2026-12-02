// The Code page's Problems tab: the open file's text checks (the same ones
// `code check` runs), the last build's findings for it, a language server's
// diagnostics, and in the Project scope every indexed file's problems, with
// open tabs' current text in place of their saved files.

#include "app/application_shell.h"

#include "app/code_editor.h"
#include "app/code_index_worker.h"
#include "app/studio_icons.h"
#include "app/studio_layout.h"
#include "app/studio_widgets.h"
#include "app/syntax_highlight.h"
#include "core/advanced_studio.h"
#include "core/build_pipeline.h"
#include "core/document_watch.h"

#include <QApplication>
#include <QButtonGroup>
#include <QClipboard>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QListWidget>
#include <QMenu>
#include <QScrollBar>
#include <QStatusBar>
#include <QTextBlock>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace slopstudio {
namespace {

// Past this size the outline and the checks stand down while the user types
// (the same limit as kLiveCodeAnalysisCharacterLimit in application_shell.cpp).
constexpr qsizetype kLiveProblemCharacterLimit = 512 * 1024;
// The Project scope lists this many rows of other files' problems.
constexpr int kMaximumProjectProblems = 500;

// Problems rows hold: UserRole the line, UserRole + 3 the file for a row of
// another file, UserRole + 4 the column; language-server rows add UserRole + 8
// and up (code_language_actions.cpp).
constexpr int kLineRole = Qt::UserRole;
constexpr int kPathRole = Qt::UserRole + 3;
constexpr int kColumnRole = Qt::UserRole + 4;

// A row that says something rather than naming a problem.
QListWidgetItem* noteItem(const QString& text)
{
	auto* item = new QListWidgetItem(text);
	item->setFlags(Qt::NoItemFlags);
	return item;
}

} // namespace

// The path the checks read a file as when the user chose its language: the
// checks pick their rules (C literals, shader directives, key/value pairs)
// by file name. The outline (code_index_actions.cpp) reads it the same way.
QString checkPathForLanguage(const QString& path, StudioLanguage language);
QString checkPathForLanguage(const QString& path, StudioLanguage language)
{
	const QString folder = QFileInfo(path).path();
	const QString base = QFileInfo(path).completeBaseName().isEmpty() ? QStringLiteral("document") : QFileInfo(path).completeBaseName();
	const auto as = [&](const char* suffix) { return QDir(folder).filePath(base + QLatin1Char('.') + QLatin1String(suffix)); };
	switch (language) {
	case StudioLanguage::Config: return as("cfg");
	case StudioLanguage::ShaderScript: return as("shader");
	case StudioLanguage::QuakeC: return as("qc");
	case StudioLanguage::MapSource: return as("map");
	case StudioLanguage::EntityDef: return as("def");
	case StudioLanguage::Cpp: return as("c");
	case StudioLanguage::Acs: return as("acs");
	case StudioLanguage::Decorate: return as("dec");
	case StudioLanguage::ZScript: return as("zs");
	case StudioLanguage::Doom3Script: return as("script");
	case StudioLanguage::Doom3Gui: return as("gui");
	case StudioLanguage::Doom3Material: return as("mtr");
	case StudioLanguage::Quake3Menu: return as("menu");
	case StudioLanguage::InfoBlock: return as("arena");
	default: return as("txt");
	}
}

QWidget* ApplicationShell::buildCodeProblemsPanel()
{
	auto* panel = new QWidget;
	panel->setObjectName(QStringLiteral("codeProblemsPanel"));
	panel->setAccessibleName(tr("Problems"));
	auto* layout = new QVBoxLayout(panel);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(2);

	// This file, or the whole project.
	auto* scopes = new QHBoxLayout;
	scopes->setContentsMargins(0, 0, 0, 0);
	scopes->setSpacing(2);
	m_codeProblemsFileScope = createToolButton(QStringLiteral("file"), tr("This File"), tr("List the problems in the open file."), true);
	m_codeProblemsFileScope->setObjectName(QStringLiteral("codeProblemsFileScope"));
	m_codeProblemsFileScope->setAccessibleName(tr("Problems in this file"));
	m_codeProblemsProjectScope = createToolButton(QStringLiteral("folder"), tr("Project"),
		tr("List the problems in every indexed project file. Open files are checked as they are now, unsaved edits included."), true);
	m_codeProblemsProjectScope->setObjectName(QStringLiteral("codeProblemsProjectScope"));
	m_codeProblemsProjectScope->setAccessibleName(tr("Problems in the project"));
	auto* group = new QButtonGroup(panel);
	group->setExclusive(true);
	for (QToolButton* button : {m_codeProblemsFileScope, m_codeProblemsProjectScope}) {
		button->setCheckable(true);
		button->setAutoRaise(true);
		group->addButton(button);
		scopes->addWidget(button);
	}
	m_codeProblemsFileScope->setChecked(true);
	connect(m_codeProblemsFileScope, &QToolButton::clicked, this, [this]() { setCodeProblemsScope(CodeProblemsScope::File); });
	connect(m_codeProblemsProjectScope, &QToolButton::clicked, this, [this]() { setCodeProblemsScope(CodeProblemsScope::Project); });
	scopes->addStretch(1);
	layout->addLayout(scopes);

	m_codeDiagnostics = new QListWidget;
	m_codeDiagnostics->setObjectName(QStringLiteral("codeDiagnostics"));
	m_codeDiagnostics->setAccessibleName(tr("Code diagnostics"));
	m_codeDiagnostics->setAccessibleDescription(tr("Problems the checks, the last build and a language server found. Activate a row to go to its line; "
												   "the context menu copies a problem or asks the Assistant about it."));
	// A row names a line in the open file; a row of another file names that
	// file too, which opens first.
	connect(m_codeDiagnostics, &QListWidget::itemActivated, this, [this](QListWidgetItem* item) { activateCodeProblem(item); });
	m_codeDiagnostics->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(m_codeDiagnostics, &QWidget::customContextMenuRequested, this, [this](const QPoint& position) { showCodeProblemMenu(position); });
	layout->addWidget(m_codeDiagnostics, 1);

	// An index the Project scope asked for is listed when it is ready.
	m_codeProblemsIndexWait = new QTimer(this);
	m_codeProblemsIndexWait->setInterval(250);
	connect(m_codeProblemsIndexWait, &QTimer::timeout, this, [this]() {
		if (m_codeIndexWorker && m_codeIndexWorker->busy()) { return; }
		m_codeProblemsIndexWait->stop();
		if (m_codeProblemsScope == CodeProblemsScope::Project) { refreshCodeDiagnostics(); }
	});

	// An underlined problem says what it is when hovered, language server or not.
	if (m_codeEditor) {
		m_codeEditor->problemAt = [this](int offset) { return codeProblemAt(offset); };
	}
	return panel;
}

void ApplicationShell::setCodeProblemsScope(CodeProblemsScope scope)
{
	m_codeProblemsScope = scope;
	if (m_codeProblemsFileScope && m_codeProblemsProjectScope) {
		const QSignalBlocker fileBlocker(m_codeProblemsFileScope);
		const QSignalBlocker projectBlocker(m_codeProblemsProjectScope);
		m_codeProblemsFileScope->setChecked(scope == CodeProblemsScope::File);
		m_codeProblemsProjectScope->setChecked(scope == CodeProblemsScope::Project);
	}
	// The Project scope reads the index, which is read again from disk now so
	// that files changed outside the studio are current; the list shows the
	// last index meanwhile and follows when the new one is ready.
	if (scope == CodeProblemsScope::Project && !codeIndexRoot().isEmpty()) {
		refreshDefinitionIndexQuietly();
		if (m_codeProblemsIndexWait) { m_codeProblemsIndexWait->start(); }
	}
	refreshCodeDiagnostics();
}

void ApplicationShell::codeIndexProblemsChanged()
{
	if (m_codeProblemsScope == CodeProblemsScope::Project) { refreshCodeDiagnostics(); }
}

QVector<CodeDiagnostic> ApplicationShell::codeLiveProblems(int tab)
{
	if (tab < 0 || tab >= m_codeTabs.size()) { return {}; }
	const CodeTab& entry = m_codeTabs[tab];
	if (!entry.document || entry.path.isEmpty() || entry.document->characterCount() > kLiveProblemCharacterLimit) { return {}; }
	// Read again only after the text changes: a tab switch or a pause with no
	// edit reuses the last findings.
	const quint64 serial = codeTextSerial(entry.document);
	// A language chosen for the tab decides the rules, as it does the colours.
	const QString checkPath = entry.languageOverride.isEmpty() ? entry.path : checkPathForLanguage(entry.path, codeTabLanguage(tab));
	CodeProblemCache& cache = m_codeProblemCache[entry.searchId];
	if (cache.document == entry.document && cache.serial == serial && cache.revision == entry.document->revision() && cache.path == checkPath) {
		return cache.findings;
	}
	cache.document = entry.document;
	cache.serial = serial;
	cache.revision = entry.document->revision();
	cache.path = checkPath;
	cache.findings = codeTextDiagnostics(m_settings.currentProjectPath(), checkPath, entry.document->toPlainText());
	if (checkPath != entry.path) {
		const QString relative = m_settings.currentProjectPath().isEmpty() ? QFileInfo(entry.path).fileName() : QDir(m_settings.currentProjectPath()).relativeFilePath(entry.path);
		for (CodeDiagnostic& finding : cache.findings) {
			finding.filePath = entry.path;
			finding.relativePath = relative;
		}
	}
	return cache.findings;
}

void ApplicationShell::refreshCodeDiagnostics()
{
	if (!m_codeDiagnostics) {
		return;
	}
	// The open file changed, or was saved: its outline follows.
	refreshCodeOutline();
	// The row the user is on is found again by its line and text, and the
	// list keeps its scroll.
	const QListWidgetItem* selected = m_codeDiagnostics->currentItem();
	const int selectedLine = selected ? selected->data(kLineRole).toInt() : 0;
	const QString selectedPath = selected ? selected->data(kPathRole).toString() : QString();
	const QString selectedText = selected ? selected->text() : QString();
	const int scroll = m_codeDiagnostics->verticalScrollBar()->value();
	const auto restorePlace = [&]() {
		if (selectedLine > 0) {
			QListWidgetItem* match = nullptr;
			for (int row = 0; row < m_codeDiagnostics->count() && !match; ++row) {
				QListWidgetItem* item = m_codeDiagnostics->item(row);
				if (item->data(kLineRole).toInt() == selectedLine && item->data(kPathRole).toString() == selectedPath && item->text() == selectedText) { match = item; }
			}
			if (match) {
				const QSignalBlocker blocker(m_codeDiagnostics);
				m_codeDiagnostics->setCurrentItem(match);
			}
		}
		m_codeDiagnostics->verticalScrollBar()->setValue(scroll);
	};
	// Stale cache entries go with their documents.
	for (auto it = m_codeProblemCache.begin(); it != m_codeProblemCache.end();) {
		it = it->document.isNull() ? m_codeProblemCache.erase(it) : std::next(it);
	}
	m_codeDiagnostics->clear();
	m_codeProblemMarks.clear();
	m_codeProblemMarksDocument = m_codeEditor ? m_codeEditor->document() : nullptr;
	if (m_codeProblems) {
		m_codeProblems->setVisible(false);
	}
	if (m_codeOutputDrawer) {
		m_codeOutputDrawer->setTitle(tr("Output"));
	}
	const bool project = m_codeProblemsScope == CodeProblemsScope::Project;
	if (project && m_codeIndexWorker && m_codeIndexWorker->busy() && m_codeProblemsIndexWait) {
		m_codeProblemsIndexWait->start();
	}
	if (m_codeFilePath.isEmpty() || !m_codeEditor) {
		if (!project || hasCodeDocument()) {
			m_codeDiagnostics->addItem(noteItem(hasCodeDocument() ? tr("Save the document with a file extension to check its language diagnostics.") : tr("Open a file to see its diagnostics.")));
		}
		if (m_codeHighlighter) {
			m_codeHighlighter->clearDiagnostics();
		}
		if (project) { appendCodeProjectProblems(); }
		restorePlace();
		return;
	}

	// The check reads the whole document on this thread a moment after every
	// pause in typing. Past the size at which folding stands down it would
	// hold the editor each time, so the list says so instead; a language
	// server's diagnostics still follow.
	if (m_codeEditor->document()->characterCount() > kLiveProblemCharacterLimit) {
		m_codeDiagnostics->addItem(noteItem(tr("This file is too large for the live outline and diagnostics.")));
	}
	// The editor's checks leave out the remarks that only suit a read-only
	// sample (long lines, the words ERROR or WARNING); each finding carries its
	// line and column, so nothing is read back out of a translated string.
	QVector<StudioDiagnosticMarker> markers;
	for (const CodeDiagnostic& finding : codeLiveProblems(m_codeTab)) {
		auto* item = new QListWidgetItem(finding.line > 0
			? QCoreApplication::translate("SlopStudioAssetTools", "line %1: %2").arg(QString::number(finding.line), finding.message) : finding.message);
		if (finding.line > 0) {
			markers.push_back({finding.line, finding.column, 0, finding.severity, finding.message});
			item->setData(kLineRole, finding.line);
			item->setData(kColumnRole, finding.column);
		} else {
			item->setFlags(Qt::ItemIsEnabled);
		}
		m_codeDiagnostics->addItem(item);
	}
	appendCodeBuildProblems(&markers);
	appendCodeLanguageDiagnostics(&markers);
	if (m_codeDiagnostics->count() == 0) {
		m_codeDiagnostics->addItem(noteItem(tr("No diagnostics for this file.")));
	}
	if (m_codeHighlighter) {
		m_codeHighlighter->setDiagnostics(markers);
	}
	for (const StudioDiagnosticMarker& marker : std::as_const(markers)) {
		m_codeProblemMarks.push_back({marker.line, marker.column, marker.length, marker.message});
	}
	// The count beside the readout, shown while there is something to count.
	const int count = static_cast<int>(markers.size());
	if (m_codeProblems) {
		m_codeProblems->setText(tr("%n problem(s)", nullptr, count));
		m_codeProblems->setAccessibleDescription(m_codeProblems->text());
		m_codeProblems->setVisible(count > 0);
	}
	if (m_codeOutputDrawer) {
		m_codeOutputDrawer->setTitle(count > 0 ? tr("Output · %n problem(s)", nullptr, count) : tr("Output"));
		if (count > 0 && !m_codeOutputDrawer->isExpanded()) {
			m_codeOutputDrawer->setExpanded(true);
		}
	}
	if (project) { appendCodeProjectProblems(); }
	restorePlace();
}

void ApplicationShell::appendCodeBuildProblems(QVector<StudioDiagnosticMarker>* markers)
{
	if (m_codeFilePath.isEmpty() || m_lastBuildResult.stages.isEmpty()) { return; }
	const QString open = normalizeDocumentWatchPath(m_codeFilePath);
	const int lineCount = m_codeEditor ? m_codeEditor->document()->blockCount() : 0;
	for (const BuildPipelineStageResult& stage : m_lastBuildResult.stages) {
		for (const CompilerDiagnostic& diagnostic : stage.run.diagnostics) {
			// Resolved as the Build page's Problems list resolves it.
			const QString path = buildStageDiagnosticPath(stage, diagnostic);
			if (path.isEmpty() || diagnostic.line <= 0 || normalizeDocumentWatchPath(path) != open) { continue; }
			const bool error = diagnostic.level == QStringLiteral("error");
			const QString severity = error ? tr("Error") : tr("Warning");
			const int column = std::max(0, diagnostic.column);
			auto* item = new QListWidgetItem(studioIcon(error ? QStringLiteral("error") : QStringLiteral("warning"), error ? StudioIconTone::Danger : StudioIconTone::Warning),
				column > 0 ? tr("%1 · %2 · %3:%4 · %5").arg(stage.stage.displayName, severity).arg(diagnostic.line).arg(column).arg(diagnostic.message)
						   : tr("%1 · %2 · line %3 · %4").arg(stage.stage.displayName, severity).arg(diagnostic.line).arg(diagnostic.message));
			item->setToolTip(tr("From the last build; the file may have changed since.\n%1").arg(diagnostic.rawLine.isEmpty() ? diagnostic.message : diagnostic.rawLine));
			item->setData(Qt::AccessibleTextRole, tr("%1 from %2, line %3: %4").arg(severity, stage.stage.displayName).arg(diagnostic.line).arg(diagnostic.message));
			// A line the file no longer has is listed but not marked.
			if (diagnostic.line > lineCount) {
				item->setFlags(Qt::ItemIsEnabled);
				m_codeDiagnostics->addItem(item);
				continue;
			}
			item->setData(kLineRole, diagnostic.line);
			item->setData(kColumnRole, column);
			m_codeDiagnostics->addItem(item);
			markers->push_back({diagnostic.line, column, 0, error ? QStringLiteral("error") : QStringLiteral("warning"),
				QStringLiteral("%1: %2").arg(stage.stage.displayName, diagnostic.message)});
		}
	}
}

void ApplicationShell::appendCodeProjectProblems()
{
	m_codeDiagnostics->addItem(noteItem(tr("Other project files")));
	if (m_advancedCodeIndex.rootPath.isEmpty()) {
		m_codeDiagnostics->addItem(noteItem(m_codeIndexWorker && m_codeIndexWorker->busy() ? tr("Indexing the project…")
			: tr("Index the project (Index Code) to list the problems in its other files.")));
		return;
	}
	// Open tabs are checked as they are now; the index read their saved files.
	QHash<QString, int> openTabs;
	for (int tab = 0; tab < m_codeTabs.size(); ++tab) {
		if (!m_codeTabs[tab].path.isEmpty()) { openTabs.insert(normalizeDocumentWatchPath(m_codeTabs[tab].path), tab); }
	}
	const QString current = m_codeFilePath.isEmpty() ? QString() : normalizeDocumentWatchPath(m_codeFilePath);
	struct Row {
		QString path;
		QString relative;
		int line = 0;
		int column = 0;
		QString message;
	};
	QVector<Row> rows;
	for (const CodeDiagnostic& diagnostic : std::as_const(m_advancedCodeIndex.diagnostics)) {
		if (diagnostic.source != QStringLiteral("check")) { continue; }
		const QString key = normalizeDocumentWatchPath(diagnostic.filePath);
		if (key == current || openTabs.contains(key)) { continue; }
		rows.push_back({diagnostic.filePath, diagnostic.relativePath, diagnostic.line, diagnostic.column, diagnostic.message});
	}
	for (auto it = openTabs.cbegin(); it != openTabs.cend(); ++it) {
		if (it.key() == current) { continue; }
		const QString path = m_codeTabs[it.value()].path;
		const QString relative = QDir(m_advancedCodeIndex.rootPath).relativeFilePath(path);
		for (const CodeDiagnostic& finding : codeLiveProblems(it.value())) {
			rows.push_back({path, relative, finding.line, finding.column, finding.message});
		}
	}
	std::sort(rows.begin(), rows.end(), [](const Row& left, const Row& right) {
		return left.relative != right.relative ? left.relative < right.relative : left.line < right.line;
	});
	if (rows.isEmpty()) {
		m_codeDiagnostics->addItem(noteItem(tr("No problems in the other indexed files.")));
	}
	for (int index = 0; index < std::min<int>(int(rows.size()), kMaximumProjectProblems); ++index) {
		const Row& row = rows[index];
		auto* item = new QListWidgetItem(row.line > 0 ? tr("%1:%2: %3").arg(QDir::toNativeSeparators(row.relative)).arg(row.line).arg(row.message)
												   : tr("%1: %2").arg(QDir::toNativeSeparators(row.relative), row.message));
		item->setToolTip(tr("%1\nActivate to open line %2.").arg(QDir::toNativeSeparators(row.path)).arg(row.line));
		item->setData(Qt::AccessibleTextRole, tr("%1, line %2: %3").arg(QFileInfo(row.path).fileName()).arg(row.line).arg(row.message));
		if (row.line > 0) {
			item->setData(kLineRole, row.line);
			item->setData(kPathRole, row.path);
			item->setData(kColumnRole, row.column);
		} else {
			item->setFlags(Qt::ItemIsEnabled);
		}
		m_codeDiagnostics->addItem(item);
	}
	if (rows.size() > kMaximumProjectProblems) {
		m_codeDiagnostics->addItem(noteItem(tr("Showing %1 of %2 problems in other files. code check on the command line lists them all.")
			.arg(kMaximumProjectProblems).arg(rows.size())));
	}
	if (!m_advancedCodeIndex.complete) {
		m_codeDiagnostics->addItem(noteItem(tr("The index is partial: some files were not read, and may have problems not listed here.")));
	}
}

void ApplicationShell::activateCodeProblem(QListWidgetItem* item)
{
	if (!item || !m_codeEditor) {
		return;
	}
	if (activateCodeLanguageDiagnostic(item)) { return; }
	const int line = item->data(kLineRole).toInt();
	if (line <= 0) {
		return;
	}
	const int column = item->data(kColumnRole).toInt();
	const QString path = item->data(kPathRole).toString();
	if (!path.isEmpty()) {
		openCodeFileAt(path, line, column);
		return;
	}
	rememberPlace();
	moveCodeCaretTo(line, column);
}

void ApplicationShell::showCodeProblemMenu(const QPoint& position)
{
	if (!m_codeDiagnostics) { return; }
	// The menu key opens it for the current row.
	QListWidgetItem* item = m_codeDiagnostics->itemAt(position);
	if (!item) { item = m_codeDiagnostics->currentItem(); }
	const bool problem = item && item->data(kLineRole).toInt() > 0;
	if (item) { m_codeDiagnostics->setCurrentItem(item); }
	QMenu menu(m_codeDiagnostics);
	menu.setObjectName(QStringLiteral("codeProblemMenu"));
	QAction* go = menu.addAction(tr("Go to Problem"));
	go->setEnabled(problem);
	QAction* copy = menu.addAction(studioIcon(QStringLiteral("copy")), tr("Copy"));
	copy->setEnabled(item != nullptr);
	QAction* copyAll = menu.addAction(tr("Copy All"));
	copyAll->setEnabled(m_codeDiagnostics->count() > 0);
	menu.addSeparator();
	QAction* ask = menu.addAction(studioIcon(QStringLiteral("sparkle")), tr("Ask Assistant About This Problem"));
	ask->setEnabled(problem);
	QAction* chosen = menu.exec(m_codeDiagnostics->viewport()->mapToGlobal(position));
	if (!chosen) { return; }
	if (chosen == go) {
		activateCodeProblem(item);
	} else if (chosen == copy && item) {
		QApplication::clipboard()->setText(item->text());
		statusBar()->showMessage(tr("Problem copied."), 3000);
	} else if (chosen == copyAll) {
		QStringList all;
		for (int row = 0; row < m_codeDiagnostics->count(); ++row) {
			const QListWidgetItem* entry = m_codeDiagnostics->item(row);
			if (entry->data(kLineRole).toInt() > 0) { all << entry->text(); }
		}
		QApplication::clipboard()->setText(all.join(QLatin1Char('\n')));
		statusBar()->showMessage(tr("%n problem(s) copied.", nullptr, int(all.size())), 3000);
	} else if (chosen == ask) {
		askAssistantAboutCodeProblem(item);
	}
}

void ApplicationShell::askAssistantAboutCodeProblem(QListWidgetItem* item)
{
	if (!item || !m_codeEditor) { return; }
	const int line = item->data(kLineRole).toInt();
	if (line <= 0) { return; }
	const QString problem = item->text();
	const QString path = item->data(kPathRole).toString();
	if (!path.isEmpty() && !openCodeFileAt(path, line)) { return; }
	// The Assistant reads the selection: the problem's line and two either side.
	QTextDocument* document = m_codeEditor->document();
	const QTextBlock first = document->findBlockByNumber(std::max(0, line - 3));
	const QTextBlock last = document->findBlockByNumber(std::min(document->blockCount() - 1, line + 1));
	if (!first.isValid() || !last.isValid()) { return; }
	QTextCursor selection(first);
	selection.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
	m_codeEditor->setTextCursor(selection);
	showAssistant(tr("Explain this problem in %1, line %2, and how to fix it: %3").arg(QFileInfo(m_codeFilePath).fileName()).arg(line).arg(problem),
		{QStringLiteral("code-selection")});
}

QString ApplicationShell::codeProblemAt(int offset) const
{
	if (!m_codeEditor || m_codeProblemMarksDocument != m_codeEditor->document()) { return {}; }
	const QTextBlock block = m_codeEditor->document()->findBlock(offset);
	if (!block.isValid()) { return {}; }
	const int line = block.blockNumber() + 1;
	const int column = offset - block.position() + 1;
	QStringList messages;
	for (const CodeProblemMark& mark : m_codeProblemMarks) {
		if (mark.line != line) { continue; }
		// A mark with no column covers the line; one with no length, the rest of it.
		const bool covers = mark.column <= 0 || (column >= mark.column && (mark.length <= 0 || column < mark.column + mark.length));
		if (covers && !messages.contains(mark.message)) { messages << mark.message; }
	}
	return messages.join(QLatin1Char('\n'));
}

void ApplicationShell::goToCodeProblem(int direction)
{
	if (!m_codeEditor || m_codeFilePath.isEmpty()) {
		statusBar()->showMessage(tr("Open a file in the code editor first."), 3000);
		return;
	}
	// The diagnostics list's rows of the open file, in file order, each naming
	// its line. Rows of other files (the Project scope) are not stepped through.
	QVector<QListWidgetItem*> problems;
	for (int row = 0; row < m_codeDiagnostics->count(); ++row) {
		QListWidgetItem* item = m_codeDiagnostics->item(row);
		if (item->data(kLineRole).toInt() > 0 && item->data(kPathRole).toString().isEmpty()) {
			problems << item;
		}
	}
	std::stable_sort(problems.begin(), problems.end(), [](const QListWidgetItem* left, const QListWidgetItem* right) {
		return left->data(kLineRole).toInt() < right->data(kLineRole).toInt();
	});
	if (problems.isEmpty()) {
		statusBar()->showMessage(tr("No problems in this file."), 3000);
		return;
	}
	const int caretLine = m_codeEditor->textCursor().blockNumber() + 1;
	int index = -1;
	// From the problem F8 went to last, with the caret still there, the next
	// one in order: several problems can share a line.
	if (m_lastCodeProblem >= 0 && m_lastCodeProblem < problems.size() && m_codeEditor->textCursor().position() == m_lastCodeProblemPosition
		&& problems.at(m_lastCodeProblem)->data(kLineRole).toInt() == caretLine) {
		index = static_cast<int>((m_lastCodeProblem + (direction > 0 ? 1 : static_cast<int>(problems.size()) - 1)) % problems.size());
	} else if (direction > 0) {
		for (int candidate = 0; candidate < problems.size() && index < 0; ++candidate) {
			if (problems.at(candidate)->data(kLineRole).toInt() > caretLine) {
				index = candidate;
			}
		}
		index = index < 0 ? 0 : index;
	} else {
		for (int candidate = static_cast<int>(problems.size()) - 1; candidate >= 0 && index < 0; --candidate) {
			if (problems.at(candidate)->data(kLineRole).toInt() < caretLine) {
				index = candidate;
			}
		}
		index = index < 0 ? static_cast<int>(problems.size()) - 1 : index;
	}
	QListWidgetItem* problem = problems.at(index);
	if (activateCodeLanguageDiagnostic(problem)) {
		m_lastCodeProblem = index;
		m_lastCodeProblemPosition = m_codeEditor->textCursor().position();
		return;
	}
	// Alt+Left comes back from where F8 left.
	rememberPlace();
	moveCodeCaretTo(problem->data(kLineRole).toInt(), problem->data(kColumnRole).toInt());
	m_lastCodeProblem = index;
	m_lastCodeProblemPosition = m_codeEditor->textCursor().position();
	{
		const QSignalBlocker blocker(m_codeDiagnostics);
		m_codeDiagnostics->setCurrentItem(problem);
	}
	m_codeDiagnostics->scrollToItem(problem);
	statusBar()->showMessage(tr("Problem %1 of %2: %3").arg(index + 1).arg(problems.size()).arg(problem->text()), 8000);
}

} // namespace slopstudio
