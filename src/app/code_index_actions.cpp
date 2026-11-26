#include "app/application_shell.h"

#include "app/code_editor.h"
#include "app/code_index_worker.h"
#include "app/code_language_panel.h"
#include "app/studio_actions.h"
#include "app/studio_progress.h"
#include "app/studio_runtime.h"
#include "app/syntax_highlight.h"

#include <QAction>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollBar>
#include <QStatusBar>
#include <QTabWidget>
#include <QTextBlock>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace slopstudio {
namespace {

// The size past which a tab's symbols are not read live on every pause, as
// for the outline: its indexed (snapshot) symbols are used instead.
constexpr qsizetype kLiveSymbolCharacterLimit = 512 * 1024;

bool sameIndexPath(const QString& left, const QString& right)
{
	return normalizeDocumentWatchPath(left) == normalizeDocumentWatchPath(right);
}

QString relativeIndexPath(const QString& root, const QString& path)
{
	return root.isEmpty() ? QFileInfo(path).fileName() : QDir(root).relativeFilePath(path);
}

// Identifies an Index panel row across refreshes.
QString indexRowKey(const QString& path, int line, const QString& name)
{
	return normalizeDocumentWatchPath(path) + QChar(0) + QString::number(line) + QChar(0) + name;
}

// A build entry point row's file and kind (CodeBuildEntryPoint). Such rows
// carry no Qt::UserRole + 3 path, so the list's open-at-line handler leaves
// them to the Index panel's own.
constexpr int kIndexEntryPointRole = Qt::UserRole + 11;
constexpr int kIndexEntryPointKindRole = Qt::UserRole + 12;

} // namespace

// The name a tab's text is read as for a language the user chose for it
// (code_problems_actions.cpp).
QString checkPathForLanguage(const QString& path, StudioLanguage language);

QString ApplicationShell::codeIndexRoot() const
{
	const QString project = m_settings.currentProjectPath();
	if (!project.isEmpty()) { return QFileInfo(project).absoluteFilePath(); }
	return m_codeFilePath.isEmpty() || m_codeFileIsPackageCopy ? QString() : QFileInfo(m_codeFilePath).absolutePath();
}

QWidget* ApplicationShell::buildCodeIndexPanel()
{
	m_codeIndexPanel = new QWidget;
	m_codeIndexPanel->setObjectName(QStringLiteral("codeIndexPanel"));
	m_codeIndexPanel->setAccessibleName(tr("Project source index"));
	auto* layout = new QVBoxLayout(m_codeIndexPanel);
	layout->setContentsMargins(0, 0, 0, 0);
	m_codeIndexStatus = new QLabel(tr("Choose Index Code to scan project definitions."));
	m_codeIndexStatus->setObjectName(QStringLiteral("codeIndexStatus"));
	m_codeIndexStatus->setTextFormat(Qt::PlainText);
	m_codeIndexStatus->setWordWrap(true);
	m_codeIndexStatus->setAccessibleName(tr("Source index status"));
	layout->addWidget(m_codeIndexStatus);
	auto* controls = new QHBoxLayout;
	auto* refresh = new QPushButton(tr("Refresh Index"));
	refresh->setObjectName(QStringLiteral("codeIndexRefresh"));
	refresh->setAccessibleName(tr("Refresh project source index"));
	connect(refresh, &QPushButton::clicked, this, [this]() { startCodeIndex(); });
	controls->addWidget(refresh);
	m_codeIndexProgress = new QProgressBar;
	m_codeIndexProgress->setAccessibleName(tr("Indexing source files"));
	m_codeIndexProgress->setRange(0, 0);
	m_codeIndexProgress->setTextVisible(false);
	m_codeIndexProgress->hide();
	controls->addWidget(m_codeIndexProgress, 1);
	m_codeIndexCancel = new QPushButton(tr("Cancel"));
	m_codeIndexCancel->setObjectName(QStringLiteral("codeIndexCancel"));
	m_codeIndexCancel->setAccessibleName(tr("Cancel source indexing"));
	m_codeIndexCancel->setEnabled(false);
	connect(m_codeIndexCancel, &QPushButton::clicked, this, [this]() { cancelCodeIndex(); });
	controls->addWidget(m_codeIndexCancel);
	layout->addLayout(controls);
	m_codeIndexFilter = new QLineEdit;
	m_codeIndexFilter->setObjectName(QStringLiteral("codeIndexFilter"));
	m_codeIndexFilter->setPlaceholderText(tr("Filter symbols and source paths"));
	m_codeIndexFilter->setAccessibleName(tr("Filter indexed symbols and files"));
	m_codeIndexFilter->setClearButtonEnabled(true);
	connect(m_codeIndexFilter, &QLineEdit::textChanged, this, [this]() { refreshCodeIndexResults(); });
	layout->addWidget(m_codeIndexFilter);
	layout->addWidget(m_advancedCodeTree, 1);
	m_advancedCodeTree->setAccessibleName(tr("Indexed symbols and source files"));
	m_advancedCodeTree->setAccessibleDescription(tr("Activate a symbol to open its source location, or a build entry point to build a progs.src or open the file. The status reports cancelled or incomplete scans."));
	// The row the user is on is found again after each refresh.
	connect(m_advancedCodeTree, &QListWidget::currentItemChanged, this, [this](QListWidgetItem* current) {
		if (current && current->data(Qt::UserRole + 7).isValid()) { m_codeIndexSelectionKey = current->data(Qt::UserRole + 7).toString(); }
	});
	// A build entry point: a QuakeC progs list is opened and built with
	// Code > Build (which builds the progs.src the open file is, or lies under);
	// a Makefile, CMakeLists.txt, meson.build, ACS script or .q3asm list opens.
	connect(m_advancedCodeTree, &QListWidget::itemActivated, this, [this](QListWidgetItem* item) {
		const QString path = item ? item->data(kIndexEntryPointRole).toString() : QString();
		if (path.isEmpty()) { return; }
		// Opening the file can refresh this list, which deletes the row.
		const bool builds = item->data(kIndexEntryPointKindRole).toString() == QStringLiteral("progs-src");
		if (!openCodeFileAt(path, 1, 1)) { return; }
		if (!builds) {
			if (m_codeEditor) { m_codeEditor->setFocus(Qt::OtherFocusReason); }
			return;
		}
		QAction* build = m_commands ? m_commands->action(QStringLiteral("code.build")) : nullptr;
		if (!build || !build->isEnabled()) {
			statusBar()->showMessage(tr("Code > Build is not available now; %1 is open instead.").arg(QFileInfo(path).fileName()), 6000);
			return;
		}
		build->trigger();
	});
	m_codeIndexRefreshTimer = new QTimer(this);
	m_codeIndexRefreshTimer->setSingleShot(true);
	m_codeIndexRefreshTimer->setInterval(400);
	connect(m_codeIndexRefreshTimer, &QTimer::timeout, this, [this]() { refreshDefinitionIndexQuietly(); });
	m_codeIndexWorker = new CodeIndexWorker(this);
	// A scan the user asked for (Refresh Index, Index Code, a waiting Go to
	// Definition) is an Activity task. One the studio starts on its own, after
	// a save or a change on disk, or when completion asks for names, is not:
	// it still shows in this panel, and the status bar's ring turns while it runs.
	const auto beginIndexTask = [this]() {
		m_codeIndexActivityId = m_activity.createTask(tr("Index Code"), QDir::toNativeSeparators(codeIndexRoot()), QStringLiteral("code"), OperationState::Running, true);
		refreshActivityCenter(m_codeIndexActivityId);
	};
	m_codeIndexWorker->backgroundRunning = [token = 0](bool running) mutable {
		// Only the shared tracker is touched: the end can come from the worker's
		// destructor, when the shell is already going.
		if (running) {
			token = studioWorkTracker().begin(tr("Index Code"));
		} else {
			studioWorkTracker().end(token);
			token = 0;
		}
	};
	m_codeIndexWorker->started = [this, beginIndexTask]() {
		m_codeIndexProgress->show();
		m_codeIndexCancel->setEnabled(true);
		m_codeIndexStatus->setText(tr("Indexing %1…").arg(QDir::toNativeSeparators(codeIndexRoot())));
		if (m_codeIndexWorker->background()) {
			m_codeIndexActivityId.clear();
			return;
		}
		beginIndexTask();
	};
	m_codeIndexWorker->progress = [this, beginIndexTask](int files, int symbols) {
		const QString status = tr("Indexing: %1 file(s), %2 symbol(s)…").arg(files).arg(symbols);
		m_codeIndexStatus->setText(status);
		if (m_codeIndexActivityId.isEmpty() && m_pendingDefinitionDocument) {
			// Go to Definition is waiting on this scan, so it is the user's own after all.
			m_codeIndexWorker->endBackground();
			beginIndexTask();
		}
		if (!m_codeIndexActivityId.isEmpty()) {
			m_activity.setProgress(m_codeIndexActivityId, files, 0, status);
		}
	};
	m_codeIndexWorker->completed = [this](const CodeWorkspaceIndex& index) {
		m_codeIndexProgress->hide();
		m_codeIndexCancel->setEnabled(false);
		const bool hasTask = !m_codeIndexActivityId.isEmpty();
		if (!sameIndexPath(index.rootPath, codeIndexRoot())) {
			// The project (or a loose file's folder) changed under the scan: its
			// result is dropped, and the index follows the new root quietly.
			// Nothing here concerns the language server, whose text is unchanged.
			// The scan that follows is a quiet one, so the list follows now.
			if (hasTask) { retireCodeIndexTask(tr("Source context changed; this result was discarded.")); }
			clearDefinitionIndex();
			if (m_codeIndexRequested && !codeIndexRoot().isEmpty()) { m_codeIndexRefreshTimer->start(); }
			return;
		}
		QString counts = tr("%1 file(s), %2 symbol(s), %3 skipped").arg(index.files.size()).arg(index.symbols.size()).arg(index.filesSkipped);
		if (index.filesReused > 0) { counts += tr(", %n unchanged and not read again", nullptr, index.filesReused); }
		// A cancelled scan keeps the previous complete index for this root, if
		// there is one, rather than replacing it with a partial list. Either way
		// the result is kept, so completion cannot restart the same scan on every
		// keystroke; Refresh is explicit.
		const bool keepPrevious = index.cancelled && m_definitionIndexValid && sameIndexPath(m_definitionIndex.rootPath, index.rootPath) && !m_definitionIndex.symbols.isEmpty();
		if (!keepPrevious) {
			m_definitionIndex = index;
			m_advancedCodeIndex = index;
		}
		m_definitionIndexValid = true;
		const bool loose = m_settings.currentProjectPath().isEmpty();
		QString status = index.cancelled ? tr("Index cancelled — %1. Refresh to try again.").arg(counts)
			: index.state == OperationState::Failed ? tr("Index failed — %1").arg(index.warnings.join(QLatin1Char('\n')))
			: !index.complete ? tr("Partial index — %1. Inspect warnings below.").arg(counts)
			: tr("Index ready — %1").arg(counts);
		if (keepPrevious) { status += tr(" The previous index is still in use."); }
		if (loose && index.state != OperationState::Failed) { status += tr(" Only this file's folder is indexed; open a project to index its folders."); }
		m_codeIndexStatus->setText(status);
		m_codeIndexStatus->setAccessibleDescription(status);
		if (hasTask) {
			for (const auto& warning : index.warnings) { m_activity.appendWarning(m_codeIndexActivityId, warning); }
			if (index.cancelled) { m_activity.cancelTask(m_codeIndexActivityId, status); }
			else if (index.state == OperationState::Failed) { m_activity.failTask(m_codeIndexActivityId, status); }
			else { m_activity.completeTask(m_codeIndexActivityId, status); }
			persistActivityTask(m_codeIndexActivityId);
			refreshActivityCenter(m_codeIndexActivityId);
			refreshAdvancedStudioSurface();
		} else {
			// A quiet refresh changes this panel's list and nothing else.
			refreshCodeIndexResults();
		}
		if (m_projectSymbolPicker && m_projectSymbolPicker->isVisible()) { showProjectSymbolPicker(); }
		// The Problems tab's Project scope lists the index's findings.
		codeIndexProblemsChanged();
		const bool resume = !index.cancelled && m_pendingDefinitionDocument
			&& m_codeEditor->document() == m_pendingDefinitionDocument
			&& m_pendingDefinitionDocument->revision() == m_pendingDefinitionRevision
			&& m_codeEditor->textCursor().position() == m_pendingDefinitionPosition
			&& currentMode() == StudioMode::Code;
		m_pendingDefinitionDocument.clear();
		if (resume) { goToIndexedDefinition(m_pendingDefinitionWord, m_pendingDefinitionNote, m_pendingDefinitionAll); }
	};
	return m_codeIndexPanel;
}

void ApplicationShell::refreshCodeIndexResults()
{
	if (!m_advancedCodeTree) { return; }
	const QString query = m_codeIndexFilter ? m_codeIndexFilter->text().trimmed() : QString();
	const QString selected = m_codeIndexSelectionKey;
	const int scroll = m_advancedCodeTree->verticalScrollBar()->value();
	const QSignalBlocker blocker(m_advancedCodeTree);
	m_advancedCodeTree->clear();
	const auto note = [this](const QString& text) {
		auto* item = new QListWidgetItem(text, m_advancedCodeTree);
		item->setFlags(Qt::ItemIsEnabled);
	};
	QListWidgetItem* current = nullptr;
	const auto location = [&](const QString& label, const QString& path, int line, int column, const QString& name, const QString& accessible) {
		auto* item = new QListWidgetItem(label, m_advancedCodeTree);
		item->setData(Qt::UserRole, line);
		item->setData(Qt::UserRole + 3, path);
		item->setData(Qt::UserRole + 4, column);
		const QString key = indexRowKey(path, line, name);
		item->setData(Qt::UserRole + 7, key);
		item->setToolTip(tr("%1\nActivate to open line %2.").arg(QDir::toNativeSeparators(path)).arg(line));
		if (!accessible.isEmpty()) { item->setData(Qt::AccessibleTextRole, accessible); }
		if (!current && !selected.isEmpty() && key == selected) { current = item; }
	};
	int matches = 0;
	// The open tabs' current symbols stand in for the ones read from disk, so
	// the list follows typing without a new scan.
	const QVector<CodeSymbol> symbols = m_advancedCodeIndex.rootPath.isEmpty() ? QVector<CodeSymbol>() : codeProjectSymbols();
	for (const auto& symbol : symbols) {
		if (!query.isEmpty() && !symbol.name.contains(query, Qt::CaseInsensitive) && !symbol.relativePath.contains(query, Qt::CaseInsensitive)) { continue; }
		if (++matches > 1000) { continue; }
		const QString kind = codeSymbolKindLabel(symbol.kind);
		location(QStringLiteral("%1 %2  %3:%4").arg(kind, symbol.name, symbol.relativePath).arg(symbol.line), symbol.filePath, symbol.line, symbol.column, symbol.name,
			tr("%1, %2, %3 line %4").arg(symbol.name, kind, symbol.relativePath).arg(symbol.line));
	}
	if (matches == 0) { note(tr("No matching symbols in the available index.")); }
	else if (matches > 1000) { note(tr("Showing 1000 of %1 matching symbols. Narrow the filter to see others.").arg(matches)); }
	// The files that build the project's code: a QuakeC progs list builds with
	// Code > Build when activated, the others open.
	bool entryHeading = false;
	for (const CodeBuildEntryPoint& entry : std::as_const(m_advancedCodeIndex.buildEntryPoints)) {
		if (!query.isEmpty() && !entry.relativePath.contains(query, Qt::CaseInsensitive)) { continue; }
		if (!entryHeading) { note(tr("Build entry points")); entryHeading = true; }
		const QString kind = codeBuildEntryPointLabel(entry.kind);
		const bool builds = entry.kind == QStringLiteral("progs-src");
		auto* item = new QListWidgetItem(builds ? tr("%1  %2 · activate to build").arg(entry.relativePath, kind) : tr("%1  %2").arg(entry.relativePath, kind), m_advancedCodeTree);
		item->setData(kIndexEntryPointRole, entry.filePath);
		item->setData(kIndexEntryPointKindRole, entry.kind);
		const QString key = indexRowKey(entry.filePath, 0, entry.kind);
		item->setData(Qt::UserRole + 7, key);
		item->setToolTip(builds ? tr("%1\nActivate to build it with Code > Build.").arg(QDir::toNativeSeparators(entry.filePath))
			: tr("%1\nActivate to open it.").arg(QDir::toNativeSeparators(entry.filePath)));
		item->setData(Qt::AccessibleTextRole, builds ? tr("%1, %2, activate to build").arg(entry.relativePath, kind) : tr("%1, %2").arg(entry.relativePath, kind));
		if (!current && !selected.isEmpty() && key == selected) { current = item; }
	}
	note(tr("Files"));
	int files = 0;
	for (const auto& file : m_advancedCodeIndex.files) {
		if (!query.isEmpty() && !file.relativePath.contains(query, Qt::CaseInsensitive)) { continue; }
		if (++files > 200) { continue; }
		location(file.fromBuffer ? tr("%1 (open buffer)").arg(file.relativePath) : file.relativePath, file.filePath, 1, 1, QString(), {});
	}
	if (files > 200) { note(tr("Showing 200 of %1 matching files. Narrow the filter to see others.").arg(files)); }
	for (const auto& warning : m_advancedCodeIndex.warnings) { note(warning); }
	for (const auto& diagnostic : m_advancedCodeIndex.diagnostics.mid(0, 200)) {
		location(tr("%1:%2 — %3").arg(diagnostic.relativePath).arg(diagnostic.line).arg(diagnostic.message), diagnostic.filePath, std::max(1, diagnostic.line), diagnostic.column, diagnostic.message, {});
	}
	if (m_advancedCodeIndex.diagnostics.size() > 200) { note(tr("More diagnostics are available from code index on the CLI.")); }
	if (current) {
		m_advancedCodeTree->setCurrentItem(current);
	}
	m_advancedCodeTree->verticalScrollBar()->setValue(scroll);
}

void ApplicationShell::cancelCodeIndex()
{
	if (!m_codeIndexWorker) { return; }
	m_pendingDefinitionDocument.clear();
	m_codeIndexRefreshTimer->stop();
	m_codeIndexStatus->setText(tr("Cancelling source indexing…"));
	m_codeIndexCancel->setEnabled(false);
	m_codeIndexWorker->cancel();
}

void ApplicationShell::retireCodeIndexTask(const QString& reason)
{
	if (m_codeIndexActivityId.isEmpty()) { return; }
	m_activity.cancelTask(m_codeIndexActivityId, reason);
	persistActivityTask(m_codeIndexActivityId);
	// The task is over and nothing later may write to it.
	m_codeIndexActivityId.clear();
	refreshActivityCenter();
}

// Something on disk or the root changed (a save, a reload, a closed tab, a
// change outside the studio, another project): the language server hears of
// it, and the index is read again from disk after a pause. While that runs
// the current index stays in use; only a different root empties it. Typing
// does not come here (see codeSourceChanged()).
void ApplicationShell::invalidateDefinitionIndex()
{
	scheduleCodeLanguageSync();
	m_pendingDefinitionDocument.clear();
	const QString root = codeIndexRoot();
	const bool sameRoot = !root.isEmpty() && m_definitionIndexValid && sameIndexPath(m_definitionIndex.rootPath, root);
	if (!m_codeIndexWorker) { return; }
	if (m_codeIndexWorker->busy()) {
		// The scan in hand may have read the files before the change.
		retireCodeIndexTask(tr("Source context changed; the index will be refreshed."));
		m_codeIndexWorker->reset();
		m_codeIndexProgress->hide();
		m_codeIndexCancel->setEnabled(false);
	}
	m_codeIndexRefreshTimer->stop();
	if (!sameRoot) { clearDefinitionIndex(); }
	if (m_codeIndexRequested && !root.isEmpty()) { m_codeIndexRefreshTimer->start(); }
}

void ApplicationShell::clearDefinitionIndex()
{
	m_pendingDefinitionDocument.clear();
	m_definitionIndexValid = false;
	m_definitionIndex = {};
	m_advancedCodeIndex = {};
	m_codeLiveSymbols.clear();
	if (m_advancedCodeTree) {
		const QSignalBlocker blocker(m_advancedCodeTree);
		m_advancedCodeTree->clear();
	}
	if (m_codeIndexStatus) { m_codeIndexStatus->setText(tr("Source context changed. The index needs a refresh.")); }
}

void ApplicationShell::refreshDefinitionIndexQuietly()
{
	if (!m_codeIndexWorker || codeIndexRoot().isEmpty()) { return; }
	if (m_codeIndexWorker->busy() && sameIndexPath(m_codeIndexWorker->requestedRoot(), codeIndexRoot())) { return; }
	m_codeIndexWorker->setNextStartBackground(true);
	startCodeIndex();
	m_codeIndexWorker->setNextStartBackground(false);
}

// Starts (or restarts) the index worker. It never touches language-server
// state: no text changed because an index started.
void ApplicationShell::startCodeIndex()
{
	const QString root = codeIndexRoot();
	if (root.isEmpty()) {
		statusBar()->showMessage(tr("Open a project or a saved source file to index its definitions."));
		return;
	}
	m_codeIndexRefreshTimer->stop();
	if (m_codeIndexWorker->busy()) { retireCodeIndexTask(tr("Replaced by a newer scan of the index.")); }
	if (!m_definitionIndex.rootPath.isEmpty() && !sameIndexPath(m_definitionIndex.rootPath, root)) { clearDefinitionIndex(); }
	m_codeIndexRequested = true;
	CodeWorkspaceIndexRequest request;
	request.rootPath = root;
	// A loose file with no project indexes its own folder's files only: its
	// folder may be the Desktop, Downloads or a game's whole install.
	if (m_settings.currentProjectPath().isEmpty()) { request.maxDepth = 0; }
	// Saved files unchanged since the last scan of this root (same size and
	// time) are taken from it rather than read and scanned again.
	if (m_definitionIndexValid && sameIndexPath(m_definitionIndex.rootPath, root)) { request.previous = m_definitionIndex.cache; }
	qint64 snapshotBytes = 0;
	for (const auto& tab : m_codeTabs) {
		if (tab.path.isEmpty() || tab.packageCopy || !tab.source.editable()) { continue; }
		const QString relative = QDir(root).relativeFilePath(tab.path);
		if (QDir::isAbsolutePath(relative) || relative == QStringLiteral("..") || relative.startsWith(QStringLiteral("../"))) { continue; }
		if (request.maxDepth == 0 && relative.contains(QLatin1Char('/'))) { continue; }
		// Snapshot bounded text on the GUI thread; all parsing and disk reads
		// take place in the worker. Even clean tabs can retain a declined disk
		// edit. A scan starts on a save or a change on disk, not on typing.
		const qint64 bytes = qint64(tab.document->characterCount()) * sizeof(QChar);
		if (bytes > request.maxFileBytes * 2 || snapshotBytes + bytes > request.maxTotalBytes) {
			request.buffers.push_back({tab.path, QString(), tr("The open buffer exceeds the source index snapshot limit.")});
			continue;
		}
		snapshotBytes += bytes;
		request.buffers.push_back({tab.path, tab.document->toRawText().replace(QChar(0x2029), QLatin1Char('\n')), {}});
	}
	m_codeIndexWorker->start(std::move(request));
}

QString ApplicationShell::ensureDefinitionIndex()
{
	const QString root = codeIndexRoot();
	if (root.isEmpty()) {
		// Nothing to index (an untitled draft without a project): the old
		// project's names go. No source changed, so the server is not told.
		if (!m_definitionIndex.rootPath.isEmpty() || (m_codeIndexWorker && !m_codeIndexWorker->requestedRoot().isEmpty())) {
			if (m_codeIndexWorker && m_codeIndexWorker->busy()) {
				retireCodeIndexTask(tr("Source context changed; this result was discarded."));
				m_codeIndexWorker->reset();
				m_codeIndexProgress->hide();
				m_codeIndexCancel->setEnabled(false);
			}
			m_codeIndexRefreshTimer->stop();
			clearDefinitionIndex();
		}
		return {};
	}
	// An index for this root, even one a refresh is replacing, is used as it is.
	if (m_definitionIndexValid && sameIndexPath(m_definitionIndex.rootPath, root)) { return root; }
	if (m_codeIndexWorker && (!m_codeIndexWorker->busy() || !sameIndexPath(m_codeIndexWorker->requestedRoot(), root))) {
		// Started by the studio itself (completion asking for names, Go to
		// Definition before it says it is waiting): a quiet scan.
		m_codeIndexWorker->setNextStartBackground(true);
		startCodeIndex();
		m_codeIndexWorker->setNextStartBackground(false);
	}
	return root;
}

void ApplicationShell::codeSourceChanged(QTextDocument* document, int position, int removed, int added)
{
	Q_UNUSED(position);
	if (!document || (removed == 0 && added == 0)) { return; }
	// Serials of closed tabs' documents are dropped now and then. A stale one
	// is harmless: every cache also holds a guarded pointer to its document,
	// so a new document at a reused address never matches an old entry.
	if (!m_codeTextSerials.contains(document) && m_codeTextSerials.size() > m_codeTabs.size() + 16) {
		QHash<const QTextDocument*, quint64> live;
		for (const CodeTab& tab : std::as_const(m_codeTabs)) {
			if (m_codeTextSerials.contains(tab.document)) { live.insert(tab.document, m_codeTextSerials.value(tab.document)); }
		}
		m_codeTextSerials = live;
	}
	m_codeTextSerials.insert(document, ++m_codeTextSerialCounter);
	const int tab = codeTabIndexOf(document);
	if (tab < 0 || m_codeTabs.at(tab).path.isEmpty()) { return; }
	// The language server follows the text; the project index is kept, and
	// this tab's symbols are read again from its text when next needed.
	m_codeSourceKnownChanged = m_codeEditor && document == m_codeEditor->document();
	scheduleCodeLanguageSync();
	m_codeSourceKnownChanged = false;
}

quint64 ApplicationShell::codeTextSerial(const QTextDocument* document) const
{
	return m_codeTextSerials.value(document, 0);
}

QVector<CodeSymbol> ApplicationShell::codeLiveSymbols(int tab)
{
	if (tab < 0 || tab >= m_codeTabs.size()) { return {}; }
	const CodeTab& codeTab = m_codeTabs.at(tab);
	if (!codeTab.document || (codeTab.path.isEmpty() && codeTab.languageOverride.isEmpty())
		|| codeTab.document->characterCount() > kLiveSymbolCharacterLimit) { return {}; }
	// A language chosen for the tab (an untitled draft's too) decides what
	// its symbols are, as it does its colours and checks.
	const QString scanPath = codeTab.languageOverride.isEmpty() ? codeTab.path : checkPathForLanguage(codeTab.path, codeTabLanguage(tab));
	CodeLiveSymbolCache& cache = m_codeLiveSymbols[codeTab.searchId];
	const quint64 serial = codeTextSerial(codeTab.document);
	if (cache.document != codeTab.document || cache.serial != serial || cache.path != scanPath) {
		cache.document = codeTab.document;
		cache.serial = serial;
		cache.path = scanPath;
		cache.symbols = codeSymbolsInText(scanPath, codeTab.document->toPlainText());
		for (CodeSymbol& symbol : cache.symbols) { symbol.filePath = codeTab.path; }
	}
	return cache.symbols;
}

QVector<CodeSymbol> ApplicationShell::codeProjectSymbols()
{
	const CodeWorkspaceIndex& index = m_definitionIndex;
	if (index.rootPath.isEmpty()) { return index.symbols; }
	// Open tabs the index read (from disk or as a snapshot): their current
	// text's symbols replace the indexed ones. Paths are matched as the
	// indexer wrote them first, and by normalized path only when that fails.
	QHash<QString, int> exact;
	for (int tab = 0; tab < m_codeTabs.size(); ++tab) {
		const CodeTab& codeTab = m_codeTabs.at(tab);
		if (codeTab.path.isEmpty() || codeTab.packageCopy || !codeTab.source.editable() || !codeTab.document
			|| codeTab.document->characterCount() > kLiveSymbolCharacterLimit) { continue; }
		exact.insert(QDir::cleanPath(QFileInfo(codeTab.path).absoluteFilePath()), tab);
	}
	QHash<QString, int> overlaid; // index file path -> tab
	QHash<QString, int> unmatched = exact;
	for (const CodeSourceFile& file : index.files) {
		const auto found = exact.constFind(file.filePath);
		if (found != exact.cend()) { overlaid.insert(file.filePath, found.value()); unmatched.remove(file.filePath); }
	}
	if (!unmatched.isEmpty()) {
		QHash<QString, int> normalized;
		for (auto it = unmatched.cbegin(); it != unmatched.cend(); ++it) { normalized.insert(normalizeDocumentWatchPath(it.key()), it.value()); }
		for (const CodeSourceFile& file : index.files) {
			const auto found = normalized.constFind(normalizeDocumentWatchPath(file.filePath));
			if (found != normalized.cend()) { overlaid.insert(file.filePath, found.value()); }
		}
	}
	QVector<CodeSymbol> symbols;
	symbols.reserve(index.symbols.size());
	for (const CodeSymbol& symbol : index.symbols) {
		if (!overlaid.contains(symbol.filePath)) { symbols.push_back(symbol); }
	}
	for (auto it = overlaid.cbegin(); it != overlaid.cend(); ++it) {
		for (CodeSymbol symbol : codeLiveSymbols(it.value())) {
			symbol.filePath = it.key();
			symbol.relativePath = relativeIndexPath(index.rootPath, it.key());
			symbols.push_back(symbol);
		}
	}
	// Caches of closed tabs go.
	for (auto it = m_codeLiveSymbols.begin(); it != m_codeLiveSymbols.end();) {
		if (!it->document) { it = m_codeLiveSymbols.erase(it); } else { ++it; }
	}
	return symbols;
}

QVector<CodeSymbol> ApplicationShell::codeDefinitionsOf(const QString& word)
{
	QVector<CodeSymbol> matches;
	if (word.isEmpty() || !m_codeEditor) { return matches; }
	// A qualified Doom 3 script name (`ns::fn`, `obj::method`) is looked up
	// by its last part, preferring the symbols its qualifier contains.
	const qsizetype separator = word.lastIndexOf(QStringLiteral("::"));
	const QString name = separator >= 0 ? word.mid(separator + 2) : word;
	const QString qualifier = separator >= 0 ? word.left(separator) : QString();
	// The open file's own definitions come from its text as it reads now.
	QVector<CodeSymbol> own = m_codeTab >= 0 && m_codeTab < m_codeTabs.size() && m_codeTabs.at(m_codeTab).document == m_codeEditor->document()
		&& m_codeEditor->document()->characterCount() <= kLiveSymbolCharacterLimit ? codeLiveSymbols(m_codeTab) : codeSymbolsInText(m_codeFilePath, m_codeEditor->toPlainText());
	for (CodeSymbol symbol : own) {
		if (symbol.name == name) {
			symbol.filePath = m_codeFilePath;
			matches << symbol;
		}
	}
	const QString current = normalizeDocumentWatchPath(m_codeFilePath);
	for (const CodeSymbol& symbol : codeProjectSymbols()) {
		if (symbol.name == name && normalizeDocumentWatchPath(symbol.filePath) != current) { matches << symbol; }
	}
	if (!qualifier.isEmpty()) {
		QVector<CodeSymbol> qualified;
		for (const CodeSymbol& symbol : std::as_const(matches)) {
			if (symbol.container == qualifier || symbol.container.endsWith(QStringLiteral("::") + qualifier)) { qualified << symbol; }
		}
		if (!qualified.isEmpty()) { matches = qualified; }
	}
	return rankedCodeDefinitions(matches);
}

void ApplicationShell::goToIndexedDefinition(const QString& word, const QString& note, bool all)
{
	if (!m_codeEditor || m_codeFilePath.isEmpty()) {
		statusBar()->showMessage(tr("Open a file in the code editor first."));
		return;
	}
	const QString lead = note.isEmpty() ? QString() : note + QLatin1Char(' ');
	if (word.isEmpty()) {
		statusBar()->showMessage(lead + tr("Put the caret on a name to go to where it is defined."));
		return;
	}
	setMode(StudioMode::Code);
	ensureDefinitionIndex();
	if (!m_definitionIndexValid && m_codeIndexWorker && m_codeIndexWorker->busy()) {
		m_pendingDefinitionDocument = m_codeEditor->document();
		m_pendingDefinitionRevision = m_codeEditor->document()->revision();
		m_pendingDefinitionPosition = m_codeEditor->textCursor().position();
		m_pendingDefinitionWord = word;
		m_pendingDefinitionNote = note;
		m_pendingDefinitionAll = all;
		statusBar()->showMessage(lead + tr("Indexing project definitions… Keep the caret here to open the result."));
		return;
	}
	// The current file is immediate; other open tabs' current text stands in
	// for their saved files, so unsaved definitions replace saved ones.
	int best = 0;
	const QVector<CodeSymbol> matches = rankedCodeDefinitions(codeDefinitionsOf(word), &best);
	if (matches.isEmpty()) {
		statusBar()->showMessage(lead + (m_definitionIndex.complete
			? tr("No definition of %1 was found in this file or the project.").arg(word)
			: tr("No definition of %1 in the available index. Refresh Index and inspect incomplete-scan warnings.").arg(word)));
		return;
	}
	if (all || best != 1) {
		showCodeDefinitions(matches, word);
		if (matches.size() > 1 && !note.isEmpty()) { statusBar()->showMessage(note, 8000); }
		return;
	}
	// One definition outranks the rest (a function over its prototype and
	// its QUAKED comment): go there, and say where the others are.
	showCodeDefinitions({matches.first()}, word);
	const CodeSymbol& symbol = matches.first();
	if (!sameIndexPath(m_codeFilePath, symbol.filePath)) { return; }
	QString message = lead + tr("%1, %2 in %3; Alt+Left goes back.").arg(symbol.name, codeSymbolKindLabel(symbol.kind), QFileInfo(symbol.filePath).fileName());
	if (matches.size() > 1) { message += QLatin1Char(' ') + tr("%n other definition(s): Show All Definitions (Ctrl+F12).", nullptr, int(matches.size()) - 1); }
	statusBar()->showMessage(message, 8000);
}

void ApplicationShell::showAllCodeDefinitions()
{
	if (!m_codeEditor || m_codeFilePath.isEmpty()) {
		statusBar()->showMessage(tr("Open a file in the code editor first."));
		return;
	}
	goToIndexedDefinition(codeIdentifierAtCaret(), {}, true);
}

void ApplicationShell::showProjectSymbolPicker()
{
	if (!m_codeEditor) { return; }
	setMode(StudioMode::Code);
	const QString root = ensureDefinitionIndex();
	if (root.isEmpty()) {
		statusBar()->showMessage(tr("Open a project or a saved source file to search its symbols."));
		return;
	}
	if (!m_projectSymbolPicker) {
		m_projectSymbolPicker = new QuickOpenDialog(this);
		m_projectSymbolPicker->setObjectName(QStringLiteral("projectSymbolPicker"));
		QuickOpenPurpose purpose;
		purpose.title = tr("Go to Project Symbol");
		purpose.placeholder = tr("Type part of a function, field, shader or class name");
		purpose.listName = tr("Symbols in the project");
		purpose.emptyHint = tr("No symbols are indexed yet. Wait for the index, or choose Index Code.");
		purpose.noMatchHint = tr("No symbol matches \"%1\".");
		purpose.keyHelp = tr("Enter opens the highlighted symbol; Escape closes.");
		m_projectSymbolPicker->setPurpose(purpose);
		connect(m_projectSymbolPicker, &QuickOpenDialog::entryChosen, this, [this](const QString& key) {
			bool ok = false;
			const int index = key.mid(2).toInt(&ok);
			if (!ok || index < 0 || index >= m_projectSymbolMatches.size()) { return; }
			const CodeSymbol symbol = m_projectSymbolMatches.at(index);
			if (openCodeFileAt(symbol.filePath, std::max(1, symbol.line), symbol.column) && m_codeEditor) { m_codeEditor->setFocus(Qt::OtherFocusReason); }
		});
		// A connected server that offers workspace symbols is asked as the user
		// types; its answers are listed first, beside the index's.
		m_projectSymbolQueryTimer = new QTimer(this);
		m_projectSymbolQueryTimer->setSingleShot(true);
		m_projectSymbolQueryTimer->setInterval(200);
		if (auto* filter = m_projectSymbolPicker->findChild<QLineEdit*>()) {
			connect(filter, &QLineEdit::textChanged, m_projectSymbolQueryTimer, qOverload<>(&QTimer::start));
		}
		connect(m_projectSymbolQueryTimer, &QTimer::timeout, this, [this]() {
			auto* client = m_codeLanguagePanel ? m_codeLanguagePanel->client() : nullptr;
			auto* filter = m_projectSymbolPicker ? m_projectSymbolPicker->findChild<QLineEdit*>() : nullptr;
			if (!client || !filter || !client->ready() || !client->supportsWorkspaceSymbols() || !m_projectSymbolPicker->isVisible()) { return; }
			if (m_projectSymbolRequest >= 0) { client->cancelRequest(m_projectSymbolRequest); }
			const int first = int(m_projectSymbolMatches.size());
			m_projectSymbolRequest = client->workspaceSymbols(filter->text().trimmed(), [this, first](const QVector<LanguageWorkspaceSymbol>& found, const QString& error) {
				m_projectSymbolRequest = -1;
				if (!m_projectSymbolPicker || !m_projectSymbolPicker->isVisible() || !error.isEmpty()) { return; }
				// Index entries keep their places; the server's are appended.
				m_projectSymbolMatches.resize(first);
				QVector<QuickOpenEntry> entries;
				const QString base = codeIndexRoot();
				for (const auto& item : found) {
					CodeSymbol symbol;
					symbol.name = item.name; symbol.kind = QStringLiteral("language-server"); symbol.container = item.container;
					symbol.filePath = item.location.filePath; symbol.relativePath = relativeIndexPath(base, item.location.filePath);
					symbol.line = item.location.line + 1; symbol.column = item.location.character + 1;
					entries.push_back({QStringLiteral("s:%1").arg(m_projectSymbolMatches.size()), symbol.name,
						QStringLiteral("%1:%2").arg(symbol.relativePath).arg(symbol.line), item.container.isEmpty() ? tr("language server") : tr("language server · %1").arg(item.container)});
					m_projectSymbolMatches.push_back(symbol);
				}
				m_projectSymbolPicker->setOpenEntries(entries);
			});
		});
	}
	if (m_projectSymbolRequest >= 0 && m_codeLanguagePanel) { m_codeLanguagePanel->client()->cancelRequest(m_projectSymbolRequest); m_projectSymbolRequest = -1; }
	m_projectSymbolMatches = codeProjectSymbols();
	// The open file's own symbols are current even when it is not indexed.
	if (m_codeTab >= 0 && !m_codeFilePath.isEmpty()) {
		const QString current = normalizeDocumentWatchPath(m_codeFilePath);
		bool indexed = false;
		for (const CodeSymbol& symbol : std::as_const(m_projectSymbolMatches)) {
			if (normalizeDocumentWatchPath(symbol.filePath) == current) { indexed = true; break; }
		}
		if (!indexed) {
			for (CodeSymbol symbol : codeLiveSymbols(m_codeTab)) {
				symbol.relativePath = relativeIndexPath(root, m_codeFilePath);
				m_projectSymbolMatches.push_back(symbol);
			}
		}
	}
	QVector<QuickOpenEntry> entries;
	entries.reserve(m_projectSymbolMatches.size());
	for (int index = 0; index < m_projectSymbolMatches.size(); ++index) {
		const CodeSymbol& symbol = m_projectSymbolMatches.at(index);
		const QString kind = codeSymbolKindLabel(symbol.kind);
		entries.push_back({QStringLiteral("i:%1").arg(index), symbol.name, QStringLiteral("%1:%2").arg(symbol.relativePath).arg(symbol.line),
			symbol.container.isEmpty() ? kind : tr("%1 · %2").arg(kind, symbol.container)});
	}
	const bool waiting = !m_definitionIndexValid && m_codeIndexWorker && m_codeIndexWorker->busy();
	m_projectSymbolPicker->setEntries(entries, waiting ? tr("Indexing the project… The list fills in when it finishes.")
		: !m_definitionIndex.complete ? tr("The index is incomplete; see the Index panel's warnings.") : QString());
	m_projectSymbolPicker->setOpenEntries({});
	if (!m_projectSymbolPicker->isVisible()) {
		m_projectSymbolPicker->focusFilter();
		m_projectSymbolPicker->show();
		m_projectSymbolPicker->raise();
		m_projectSymbolPicker->activateWindow();
	}
	m_projectSymbolQueryTimer->start();
}

QStringList ApplicationShell::codeLanguageFamilySuffixes() const
{
	StudioLanguageDescriptor descriptor;
	if (!studioLanguageDescriptorFor(studioLanguageForPath(m_codeFilePath), &descriptor) || descriptor.language == StudioLanguage::PlainText) { return {}; }
	QStringList suffixes;
	for (const QString& extension : descriptor.extensions) {
		if (extension.startsWith(QLatin1Char('.'))) { suffixes << extension.mid(1).toLower(); }
	}
	// The headers and companions the descriptor's own list leaves out.
	if (suffixes.contains(QStringLiteral("qc"))) { suffixes << QStringLiteral("qh"); }
	if (suffixes.contains(QStringLiteral("c")) || suffixes.contains(QStringLiteral("cpp")) || suffixes.contains(QStringLiteral("h"))) {
		suffixes << QStringLiteral("c") << QStringLiteral("cc") << QStringLiteral("cpp") << QStringLiteral("cxx") << QStringLiteral("h") << QStringLiteral("hh") << QStringLiteral("hpp") << QStringLiteral("hxx") << QStringLiteral("inl");
	}
	suffixes.removeDuplicates();
	return suffixes;
}

void ApplicationShell::registerCodeIntelligenceCommands()
{
	const auto add = [this](const QString& id, StudioCommandGroup group, const QString& section, const QString& label, const QString& description,
		const QString& icon, std::function<void()> handler) {
		StudioCommandRegistration command;
		command.commandId = id; command.group = group; command.menuSection = section;
		command.label = label; command.statusTip = description;
		command.iconName = icon; command.handler = std::move(handler);
		m_commands->registerCommand(command);
	};
	add(QStringLiteral("code.goToProjectSymbol"), StudioCommandGroup::Edit, QString(), tr("Go to &Project Symbol…"),
		tr("Find a function, field, shader or class in any project file by name, from the index and a connected language server."), QStringLiteral("hash"),
		[this]() { showProjectSymbolPicker(); });
	add(QStringLiteral("code.allDefinitions"), StudioCommandGroup::Edit, QString(), tr("Show &All Definitions"),
		tr("List every definition of the name at the caret, best first: this file's, then the project's."), QStringLiteral("find"),
		[this]() { showAllCodeDefinitions(); });
	// Each acts on the project's profile for the open file's language (the
	// Language Server tab shows it), or on the profile shown there.
	add(QStringLiteral("code.languageServer.connect"), StudioCommandGroup::Tools, tr("Code"), tr("Connect Language Server"),
		tr("Start this project's language server for the open file's language, as set on the Code page's Language Server tab."), QStringLiteral("code"),
		[this]() {
			if (!m_codeLanguagePanel) { return; }
			setMode(StudioMode::Code);
			if (m_codeOutputTabs) { m_codeOutputTabs->setCurrentWidget(m_codeLanguagePanel); }
			if (m_settings.currentProjectPath().isEmpty()) { statusBar()->showMessage(tr("Open a project to connect a language server.")); return; }
			m_codeLanguagePanel->setRootPath(m_settings.currentProjectPath());
			m_codeLanguagePanel->showProfileFor(m_codeFilePath);
			const QString state = m_codeLanguagePanel->shownClient()->state();
			if (state != QStringLiteral("stopped") && state != QStringLiteral("failed")) { statusBar()->showMessage(tr("The language server is already running.")); return; }
			m_codeLanguagePanel->connectServer();
		});
	add(QStringLiteral("code.languageServer.disconnect"), StudioCommandGroup::Tools, tr("Code"), tr("Disconnect Language Server"),
		tr("Stop the language server for the open file's language and cancel its requests; the built-in index stays available."), QStringLiteral("code"),
		[this]() {
			if (!m_codeLanguagePanel) { return; }
			m_codeLanguagePanel->showProfileFor(m_codeFilePath);
			m_codeLanguagePanel->disconnectServer();
			statusBar()->showMessage(tr("Language server disconnected."), 4000);
		});
	add(QStringLiteral("code.languageServer.restart"), StudioCommandGroup::Tools, tr("Code"), tr("Restart Language Server"),
		tr("Stop the language server for the open file's language and start it again with the current settings, such as after it stopped responding."), QStringLiteral("refresh"),
		[this]() {
			if (!m_codeLanguagePanel) { return; }
			if (m_settings.currentProjectPath().isEmpty()) { statusBar()->showMessage(tr("Open a project to connect a language server.")); return; }
			m_codeLanguagePanel->setRootPath(m_settings.currentProjectPath());
			m_codeLanguagePanel->showProfileFor(m_codeFilePath);
			m_codeLanguagePanel->restartServer();
			statusBar()->showMessage(tr("Restarting the language server…"), 4000);
		});
}

} // namespace slopstudio
