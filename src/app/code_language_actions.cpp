#include "app/application_shell.h"
#include "app/code_editor.h"
#include "app/code_language_panel.h"
#include "app/project_search_panel.h"
#include "app/syntax_highlight.h"

#include <QDir>
#include <QFileInfo>
#include <QListWidget>
#include <QStatusBar>
#include <QTabWidget>
#include <QTextBlock>
#include <QTextCursor>
#include <QToolButton>

namespace slopstudio {

// Where a name is defined, the best-ranked definitions only, for the built-in
// reference list and rename to put first (also code_rename.cpp).
QVector<CodeTextReferenceLocation> codeDefinitionLocations(const QVector<CodeSymbol>& definitions);

QWidget* ApplicationShell::buildCodeLanguagePanel()
{
	m_codeLanguagePanel = new CodeLanguagePanel;
	// The connection for the open file follows m_codeFilePath, whichever
	// editor group has the focus.
	m_codeLanguagePanel->activeDocument = [this]() { return m_codeFilePath; };
	m_codeLanguagePanel->openDocuments = [this]() {
		QStringList paths;
		for (const auto& tab : std::as_const(m_codeTabs)) {
			if (!tab.path.isEmpty() && !tab.packageCopy) { paths << tab.path; }
		}
		return paths;
	};
	// Each project's profiles live in the user's settings, keyed by its root.
	m_codeLanguagePanel->loadProjectProfiles = [this](const QString& root) { return m_settings.projectLanguageServers(root); };
	m_codeLanguagePanel->saveProjectProfiles = [this](const QString& root, const QJsonObject& profiles) {
		m_settings.setProjectLanguageServers(root, profiles);
		m_settings.sync();
	};
	m_codeLanguagePanel->setFallbackPreferences(m_settings.languageServerPreferences());
	m_codeLanguagePanel->setRootPath(m_settings.currentProjectPath());
	m_codeEditor->languageCompletionsRequested = [this](int kind, const QString& trigger) { return requestCodeLanguageCompletions(kind, trigger); };
	m_codeEditor->languageCompletionTrigger = [this](const QString& trigger) { return m_codeLanguagePanel->client()->ready() && m_codeLanguagePanel->client()->completionTriggers().contains(trigger); };
	m_codeEditor->languageCompletionCancelled = [this]() {
		if (m_codeCompletionRequest >= 0) { m_codeLanguagePanel->client()->cancelRequest(m_codeCompletionRequest); m_codeCompletionRequest = -1; }
	};
	m_codeLanguagePanel->preferencesChanged = [this](const QJsonObject& preferences) { m_settings.setLanguageServerPreferences(preferences); m_settings.sync(); };
	m_codeLanguagePanel->snapshots = [this](const QString& language, const QStringList& extensions, QStringList* skipped) {
		QVector<LanguageDocument> documents;
		const QDir root(m_settings.currentProjectPath());
		qint64 total = 0;
		for (const auto& tab : m_codeTabs) {
			if (tab.path.isEmpty() || tab.packageCopy || !extensions.contains(QFileInfo(tab.path).suffix().toLower())) { continue; }
			const QString relative = root.relativeFilePath(tab.path);
			if (QDir::isAbsolutePath(relative) || relative == QStringLiteral("..") || relative.startsWith(QStringLiteral("../"))) { continue; }
			// A read-only preview (legacy encoding, control characters), an
			// incomplete file or one past the limits is not shared; the others
			// still are, and requests on it fall back to the built-in index.
			const qint64 chars = tab.document->characterCount() - 1;
			if (!tab.source.editable() || tab.truncated || chars > textDocumentByteLimit || total + chars * 2 > 64ll * 1024 * 1024 || documents.size() >= 128) {
				if (skipped) { skipped->push_back(tab.path); }
				continue;
			}
			total += chars * 2;
			const QString id = language == QStringLiteral("cpp") && QFileInfo(tab.path).suffix().toLower() == QStringLiteral("c") ? QStringLiteral("c") : language;
			documents << LanguageDocument {tab.path, id, tab.document->toRawText().replace(QChar(0x2029), QLatin1Char('\n'))};
		}
		return documents;
	};
	// Several profiles' connections can run at once; each change names its own,
	// and each connection has its own Activity task.
	m_codeLanguagePanel->connectionChanged = [this](LanguageServerClient* client) {
		if (!client) { return; }
		const QString state = client->state();
		if (!client->ready() && m_codeEditor) { m_codeEditor->dismissCompletions(); }
		if (!client->ready()) { retireCodeQuickInfo(tr("The language connection ended. Request Quick Info after reconnecting."), true); }
		if (!client->ready()) { retireCodeSignatureHelp(); }
		if (!client->ready()) { retireCodeFormatting(tr("The language connection ended. Request formatting after reconnecting.")); }
		if (!client->ready() && m_codeSearchPanel) { m_codeSearchPanel->invalidateReferences(tr("The language connection ended. Reconnect and request the language operation again.")); }
		QString task = m_codeLanguageActivityIds.value(client);
		if (state == QStringLiteral("starting")) {
			const int attempt = m_codeLanguagePanel->autoRestartAttempt(client);
			const bool automatic = m_codeLanguagePanel->startedAutomatically(client);
			task = m_activity.createTask(attempt > 0 ? tr("Restart Language Server") : automatic ? tr("Connect Language Server Automatically") : tr("Language Server"),
				client->rootPath(), QStringLiteral("code"), OperationState::Running, false);
			m_codeLanguageActivityIds.insert(client, task);
			if (attempt > 0) {
				m_activity.appendWarning(task, tr("The language server exited unexpectedly; restarting it automatically (attempt %1 of %2).").arg(attempt).arg(CodeLanguagePanel::autoRestartLimit));
			} else if (automatic) {
				m_activity.appendLog(task, OperationState::Running, tr("Connect automatically for this project is on, and the program's SHA-256 matches the one you approved."));
			}
		} else if (state == QStringLiteral("ready") && !task.isEmpty()) {
			m_activity.completeTask(task, tr("Connected to %1. Matching open documents are shared with the local server.").arg(client->serverName()));
		} else if (state == QStringLiteral("failed") && !task.isEmpty()) { m_activity.failTask(task, client->error()); }
		else if (state == QStringLiteral("stopped") && !task.isEmpty()) { m_activity.completeTask(task, tr("Language server disconnected.")); }
		if (!task.isEmpty()) { persistActivityTask(task); refreshActivityCenter(task); }
		// The task is over once the connection has stopped or failed.
		if (state == QStringLiteral("stopped") || state == QStringLiteral("failed")) { m_codeLanguageActivityIds.remove(client); }
		refreshCodeDiagnostics();
	};
	// A changed, moved or missing program is never started automatically.
	m_codeLanguagePanel->automaticConnectionRefused = [this](const QString& message) {
		const QString task = m_activity.createTask(tr("Connect Language Server Automatically"), QDir::toNativeSeparators(m_settings.currentProjectPath()),
			QStringLiteral("code"), OperationState::Running, false);
		m_activity.failTask(task, message);
		persistActivityTask(task);
		refreshActivityCenter(task);
		statusBar()->showMessage(message, 15000);
	};
	// Only reports on the open file change Problems, and a burst of them (one
	// per shared document after each sync) rebuilds it once.
	m_codeLanguagePanel->diagnosticsChanged = [this](const LanguageDiagnostics& report) {
		if (!hasCodeDocument() || m_codeFilePath.isEmpty() || report.filePath.isEmpty()
			|| normalizeDocumentWatchPath(report.filePath) != normalizeDocumentWatchPath(m_codeFilePath)) { return; }
		scheduleCodeLanguageDiagnosticsRefresh();
	};
	return m_codeLanguagePanel;
}

void ApplicationShell::scheduleCodeLanguageDiagnosticsRefresh()
{
	if (m_codeDiagnosticsRefreshQueued) { return; }
	m_codeDiagnosticsRefreshQueued = true;
	QTimer::singleShot(0, this, [this]() {
		m_codeDiagnosticsRefreshQueued = false;
		refreshCodeDiagnostics();
	});
}

void ApplicationShell::scheduleCodeLanguageSync()
{
	++m_codeLanguageEpoch;
	retireCodeFormatting(tr("The source context changed. Request formatting again."));
	retireCodeQuickInfo(tr("The source context changed. Request Quick Info again."), true);
	if (m_codeEditor) { m_codeEditor->dismissLanguageCompletions(); }
	if (m_codeSearchPanel) { m_codeSearchPanel->invalidateReferences(tr("The source context changed. Request the language operation again.")); }
	if (!m_codeLanguagePanel) { return; }
	m_codeLanguagePanel->setRootPath(m_settings.currentProjectPath());
	m_codeLanguagePanel->scheduleSync();
	// Retire live server locations immediately, before the debounce elapses.
	// A shared open file whose text just changed no longer matches; otherwise
	// (a save, a closed tab) its text is compared.
	const auto* client = m_codeLanguagePanel->client();
	if (client->ready() && m_codeDiagnostics && hasCodeDocument() && client->documentVersion(m_codeFilePath) > 0
		&& (m_codeSourceKnownChanged || !client->matchesDocument(m_codeFilePath, m_codeEditor->document()->toRawText().replace(QChar(0x2029), QLatin1Char('\n'))))) {
		for (int row = m_codeDiagnostics->count() - 1; row >= 0; --row) {
			if (m_codeDiagnostics->item(row)->data(Qt::UserRole + 8).isValid()) { delete m_codeDiagnostics->takeItem(row); }
		}
		if (m_codeHighlighter) { m_codeHighlighter->clearDiagnostics(); }
	}
}

void ApplicationShell::appendCodeLanguageDiagnostics(QVector<StudioDiagnosticMarker>* markers)
{
	if (!m_codeLanguagePanel || !m_codeLanguagePanel->client()->ready() || !hasCodeDocument() || m_codeFilePath.isEmpty()) { return; }
	const auto* client = m_codeLanguagePanel->client();
	const auto report = client->diagnostics(m_codeFilePath);
	if (!report.error.isEmpty()) {
		auto* failed = new QListWidgetItem(tr("Language diagnostics failed: %1").arg(report.error), m_codeDiagnostics); failed->setFlags(Qt::ItemIsEnabled); return;
	}
	if (!report.received) {
		if (client->documentVersion(m_codeFilePath) > 0) {
			auto* waiting = new QListWidgetItem(tr("Waiting for language server diagnostics…"), m_codeDiagnostics); waiting->setFlags(Qt::ItemIsEnabled);
		}
		return;
	}
	const auto& tab = m_codeTabs[m_codeTab];
	// A report can arrive during the GUI debounce. Only publish locations for
	// a version that is still the text currently visible to the user.
	if (!client->matchesDocument(tab.path, tab.document->toRawText().replace(QChar(0x2029), QLatin1Char('\n')))) { return; }
	const int revision = tab.document->revision();
	const bool versioned = report.versioned && report.version == client->documentVersion(tab.path);
	for (const auto& diagnostic : report.items) {
		const auto& at = diagnostic.location;
		const QString severity = diagnostic.severity == 1 ? QStringLiteral("error") : diagnostic.severity == 2 ? QStringLiteral("warning") : QStringLiteral("info");
		const QString severityText = diagnostic.severity == 1 ? tr("Error") : diagnostic.severity == 2 ? tr("Warning") : diagnostic.severity == 4 ? tr("Hint") : tr("Information");
		const QString label = tr("Language server · %1 · %2:%3 · %4").arg(severityText).arg(at.line + 1).arg(at.character + 1).arg(diagnostic.message)
			+ (versioned ? QString() : tr(" (unversioned report; location unavailable)"));
		auto* item = new QListWidgetItem(label, m_codeDiagnostics);
		item->setToolTip(diagnostic.source + QLatin1Char(' ') + diagnostic.code + QLatin1Char('\n') + diagnostic.message);
		item->setData(Qt::UserRole + 8, report.version);
		const QTextBlock block = tab.document->findBlockByNumber(at.line);
		if (!versioned || !block.isValid() || at.character > block.length() - 1) { item->setFlags(Qt::ItemIsEnabled); continue; }
		item->setData(Qt::UserRole, at.line + 1);
		item->setData(Qt::UserRole + 4, at.character + 1);
		item->setData(Qt::UserRole + 9, tab.searchId);
		item->setData(Qt::UserRole + 10, revision);
		markers->push_back({at.line + 1, at.character + 1, at.endLine == at.line ? at.endCharacter - at.character : 0, severity, diagnostic.message});
	}
	if (report.limited) { m_codeDiagnostics->addItem(tr("Some language diagnostics were omitted or shortened because their ranges, content or size were invalid.")); }
}

bool ApplicationShell::activateCodeLanguageDiagnostic(QListWidgetItem* item)
{
	if (!item || !item->data(Qt::UserRole + 8).isValid()) { return false; }
	if (!hasCodeDocument() || !m_codeLanguagePanel || !m_codeLanguagePanel->client()->ready()
		|| item->data(Qt::UserRole + 9).toString() != m_codeTabs[m_codeTab].searchId
		|| item->data(Qt::UserRole + 10).toInt() != m_codeEditor->document()->revision()
		|| item->data(Qt::UserRole + 8).toInt() != m_codeLanguagePanel->client()->documentVersion(m_codeFilePath)) {
		statusBar()->showMessage(tr("The diagnostic has no current document version. Wait for updated language diagnostics.")); return true;
	}
	rememberPlace(); moveCodeCaretTo(item->data(Qt::UserRole).toInt(), item->data(Qt::UserRole + 4).toInt()); return true;
}

bool ApplicationShell::requestCodeLanguageDefinition()
{
	if (!m_codeLanguagePanel || !m_codeLanguagePanel->client()->ready() || !m_codeLanguagePanel->client()->supportsDefinition()) { return false; }
	if (!m_codeLanguagePanel->synchronizeNow() || m_codeLanguagePanel->client()->documentVersion(m_codeFilePath) == 0) { return false; }
	const QPointer<QTextDocument> document = m_codeEditor->document();
	const int revision = document->revision(), position = m_codeEditor->textCursor().position();
	const quint64 epoch = m_codeLanguageEpoch;
	const QString word = codeIdentifierAtCaret();
	const QTextCursor cursor = m_codeEditor->textCursor();
	const int request = m_codeLanguagePanel->client()->definition(m_codeFilePath, cursor.blockNumber(), cursor.positionInBlock(),
		[this, document, revision, position, word, epoch](const QVector<LanguageLocation>& locations, const QString& error) {
			if (!document || m_codeLanguageEpoch != epoch || m_codeEditor->document() != document || document->revision() != revision || m_codeEditor->textCursor().position() != position || currentMode() != StudioMode::Code) { return; }
			// Without a compile database a server often knows only the open
			// file; the built-in index may still know the name.
			if (!error.isEmpty() || locations.isEmpty()) {
				goToIndexedDefinition(word, error.isEmpty() ? tr("The language server found no definition; showing project index matches.")
					: tr("The language server could not resolve the definition (%1); showing project index matches.").arg(error));
				return;
			}
			QVector<CodeSymbol> matches;
			for (const auto& at : locations) {
				CodeSymbol symbol;
				symbol.name = word; symbol.kind = QStringLiteral("language-server");
				symbol.filePath = at.filePath; symbol.relativePath = QDir(m_settings.currentProjectPath()).relativeFilePath(at.filePath);
				symbol.line = at.line + 1; symbol.column = at.character + 1;
				matches << symbol;
			}
			showCodeDefinitions(matches, word);
		});
	if (request < 0) { return false; }
	statusBar()->showMessage(tr("Resolving definition with the language server… Keep the caret here to open the result."), 15000);
	return true;
}

bool ApplicationShell::requestCodeLanguageCompletions(int triggerKind, const QString& trigger)
{
	if (!m_codeLanguagePanel || !m_codeEditor || !hasCodeDocument() || m_codeEditor->isReadOnly() || currentMode() != StudioMode::Code
		|| !m_codeLanguagePanel->client()->ready() || !m_codeLanguagePanel->client()->supportsCompletion()) { return false; }
	if (!m_codeLanguagePanel->synchronizeNow() || m_codeLanguagePanel->client()->documentVersion(m_codeFilePath) == 0) { return false; }
	const auto token = m_codeEditor->beginLanguageCompletions();
	const QPointer<QTextDocument> document = m_codeEditor->document();
	const QString path = m_codeFilePath;
	const int revision = document->revision(), position = m_codeEditor->textCursor().position();
	const quint64 epoch = m_codeLanguageEpoch;
	const auto cursor = m_codeEditor->textCursor();
	m_codeCompletionRequest = m_codeLanguagePanel->client()->completion(path, cursor.blockNumber(), cursor.positionInBlock(), triggerKind, trigger,
		[this, token, document, path, revision, position, epoch](const LanguageCompletions& result) {
			if (!m_codeEditor->languageCompletionCurrent(token) || m_codeLanguageEpoch != epoch || currentMode() != StudioMode::Code) { return; }
			m_codeCompletionRequest = -1;
			m_codeEditor->finishLanguageCompletions(token, result, [this, document, path, revision, position, epoch, version = result.version](const LanguageCompletionItem& item) {
				if (!document || m_codeEditor->document() != document || m_codeFilePath != path || document->revision() != revision
					|| m_codeEditor->textCursor().position() != position || m_codeEditor->isReadOnly() || m_codeLanguageEpoch != epoch || currentMode() != StudioMode::Code
					|| !m_codeLanguagePanel->client()->ready() || m_codeLanguagePanel->client()->documentVersion(path) != version) {
					statusBar()->showMessage(tr("This completion is out of date. Request suggestions again.")); return false;
				}
				QString error;
				if (!m_codeEditor->applyLanguageCompletion(item, &error)) { statusBar()->showMessage(error); return false; }
				statusBar()->showMessage(tr("Completion applied to the unsaved document. Undo reverts its related edits too."), 5000); return true;
			}, [this, token, path, epoch, version = result.version](int choice, const LanguageCompletionItem& item) {
				if (m_codeCompletionRequest >= 0) { m_codeLanguagePanel->client()->cancelRequest(m_codeCompletionRequest); }
				m_codeCompletionRequest = m_codeLanguagePanel->client()->resolveCompletion(path, version, item,
					[this, token, choice, epoch](const LanguageCompletionItem& resolved, const QString& error) {
						if (m_codeLanguageEpoch != epoch || currentMode() != StudioMode::Code || !m_codeEditor->languageCompletionCurrent(token)) { return; }
						m_codeCompletionRequest = -1;
						if (!m_codeEditor->finishLanguageCompletionResolve(token, choice, resolved, error)) { return; }
						if (!error.isEmpty()) { statusBar()->showMessage(error, 15000); }
						else if (m_codeEditor->languageCompletionCurrent(token)) { statusBar()->showMessage(tr("Completion ready: %1").arg(resolved.label), 15000); }
					});
				if (m_codeCompletionRequest < 0) {
					const auto error = tr("The language server could not resolve this suggestion. Request completions again.");
					m_codeEditor->finishLanguageCompletionResolve(token, choice, {}, error); statusBar()->showMessage(error);
				} else { statusBar()->showMessage(tr("Resolving %1… Escape cancels.").arg(item.label), 15000); }
			});
			QString status = result.error.isEmpty() ? tr("Language server suggestions: %1").arg(result.items.size()) : result.error;
			if (result.incomplete || result.limited) { status += tr(" · Partial list; keep typing to request updated suggestions."); }
			if (result.skipped > 0) { status += tr(" · Unsupported or invalid suggestions skipped: %1").arg(result.skipped); }
			if (!result.error.isEmpty() || result.items.isEmpty()) { status += tr(" · Local completion remains available."); }
			if (m_codeCompletionRequest >= 0) { status += tr(" · Resolving selected suggestion… Escape cancels."); }
			statusBar()->showMessage(status, 15000);
		});
	if (m_codeCompletionRequest < 0) { m_codeEditor->dismissCompletions(); return false; }
	statusBar()->showMessage(tr("Loading language server completions… Escape cancels."), 15000); return true;
}

void ApplicationShell::findCodeTextReferences(const QString& word)
{
	if (!m_codeSearchPanel || word.isEmpty()) { return; }
	if (m_codeSearchPanel->busy()) { statusBar()->showMessage(tr("Wait for the current search, or cancel it before finding references.")); return; }
	if (m_codeOutputTabs) { m_codeOutputTabs->setCurrentWidget(m_codeSearchPanel); }
	const QString project = m_settings.currentProjectPath();
	AssetTextSearchRequest request;
	request.rootPath = project.isEmpty() ? QFileInfo(m_codeFilePath).absolutePath() : project;
	request.findText = word;
	request.wholeWords = true;
	// The open file's language family only (a .qc name in .qc and .qh files,
	// not in maps or notes); engine configs, shaders and entity files spell
	// names in any case.
	request.extensions = codeLanguageFamilySuffixes();
	const StudioLanguage language = currentCodeLanguage();
	request.caseSensitive = !(language == StudioLanguage::Config || language == StudioLanguage::ShaderScript || language == StudioLanguage::EntityDef
		|| language == StudioLanguage::MapSource || language == StudioLanguage::Ini);
	// Each hit is read as code, comment or string, and the definition the
	// index knows is listed first; all are listed.
	CodeTextReferenceRequest references;
	references.search = request;
	references.includeCommentsAndStrings = true;
	references.definitions = codeDefinitionLocations(codeDefinitionsOf(word));
	m_codeSearchPanel->startCodeReferences(references);
	if (!request.extensions.isEmpty()) {
		statusBar()->showMessage(tr("Searching %1 in .%2 files. Find In Project Files searches every text file.").arg(word, request.extensions.join(QStringLiteral(", ."))), 6000);
	}
}

QVector<CodeTextReferenceLocation> codeDefinitionLocations(const QVector<CodeSymbol>& definitions)
{
	int best = 0;
	const QVector<CodeSymbol> ranked = rankedCodeDefinitions(definitions, &best);
	QVector<CodeTextReferenceLocation> locations;
	for (int index = 0; index < best && index < ranked.size(); ++index) {
		const CodeSymbol& symbol = ranked.at(index);
		if (!symbol.filePath.isEmpty() && symbol.line > 0) { locations.push_back({symbol.filePath, symbol.line, symbol.column}); }
	}
	return locations;
}

bool ApplicationShell::requestCodeLanguageReferences(const QString& word)
{
	if (!m_codeLanguagePanel || !m_codeSearchPanel || !m_codeEditor || !hasCodeDocument()
		|| !m_codeLanguagePanel->client()->ready() || !m_codeLanguagePanel->client()->supportsReferences()) { return false; }
	if (m_codeSearchPanel->busy()) { statusBar()->showMessage(tr("Wait for the current search, or cancel it before finding references.")); return true; }
	if (!m_codeLanguagePanel->synchronizeNow() || m_codeLanguagePanel->client()->documentVersion(m_codeFilePath) == 0) { return false; }
	const QPointer<LanguageServerClient> client = m_codeLanguagePanel->client();
	const auto requestId = std::make_shared<int>(-1);
	const auto cursor = m_codeEditor->textCursor();
	const quint64 epoch = m_codeLanguageEpoch;
	const auto buffers = m_codeSearchPanel->captureBuffers ? m_codeSearchPanel->captureBuffers() : QVector<AssetTextBuffer> {};
	const auto token = m_codeSearchPanel->beginReferences(client->rootPath(), word.isEmpty() ? tr("Symbol at caret") : word, client->serverName(),
		[client, requestId]() { if (client && *requestId >= 0) { client->cancelRequest(*requestId); } });
	if (token == 0) { return true; }
	if (m_codeOutputTabs) { m_codeOutputTabs->setCurrentWidget(m_codeSearchPanel); }
	*requestId = client->references(m_codeFilePath, cursor.blockNumber(), cursor.positionInBlock(), true,
		[this, token, epoch, buffers, word](const LanguageReferences& result) {
			if (m_codeLanguageEpoch != epoch) { m_codeSearchPanel->invalidateReferences(tr("The source context changed. Find references again.")); return; }
			// None from the server (often so without a compile database): the
			// whole-word text search across the language's files follows.
			if (result.error.isEmpty() && result.items.isEmpty() && result.skipped == 0 && !word.isEmpty() && m_codeSearchPanel->semanticRequestCurrent(token)) {
				const QString note = tr("The language server found no references to %1; showing whole-word text matches instead.").arg(word);
				m_codeSearchPanel->invalidateReferences(note);
				findCodeTextReferences(word);
				statusBar()->showMessage(note, 8000);
				return;
			}
			LanguageReferenceRequest request; request.references = result; request.buffers = buffers;
			m_codeSearchPanel->finishReferences(token, std::move(request));
		});
	if (*requestId < 0) {
		LanguageReferenceRequest request; request.references.error = tr("The language server could not start the reference request.");
		m_codeSearchPanel->finishReferences(token, std::move(request));
	}
	return true;
}

} // namespace slopstudio
