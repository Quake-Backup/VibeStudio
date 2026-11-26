#include "app/application_shell.h"
#include "app/code_editor.h"
#include "app/code_language_panel.h"
#include "app/project_search_panel.h"

#include <QFileInfo>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QRegularExpression>
#include <QStatusBar>
#include <QTabWidget>
#include <QTextCursor>
#include <QTextDocument>

namespace slopstudio {

// The best-ranked definitions' places (code_language_actions.cpp).
QVector<CodeTextReferenceLocation> codeDefinitionLocations(const QVector<CodeSymbol>& definitions);

void ApplicationShell::renameCodeSymbol()
{
	if (!m_codeEditor || !hasCodeDocument() || m_codeEditor->isReadOnly() || m_codeSaveRunning || m_codeProjectReplaceRunning || !m_codeSearchPanel) {
		statusBar()->showMessage(tr("Open an editable Code document and finish any pending save before renaming.")); return;
	}
	setMode(StudioMode::Code);
	if (m_codeSearchPanel->busy()) { statusBar()->showMessage(tr("Finish or cancel the current search before renaming.")); return; }
	if (!m_codeLanguagePanel || !m_codeLanguagePanel->client()->ready() || !m_codeLanguagePanel->client()->supportsRename()
		|| !m_codeLanguagePanel->synchronizeNow() || m_codeLanguagePanel->client()->documentVersion(m_codeFilePath) == 0) {
		// No server shares this file: a reviewed whole-word replace instead.
		renameCodeSymbolFromIndex(); return;
	}
	const QPointer<LanguageServerClient> client = m_codeLanguagePanel->client();
	const auto requestId = std::make_shared<int>(-1);
	const QString path = m_codeFilePath; const auto cursor = m_codeEditor->textCursor();
	const quint64 epoch = m_codeLanguageEpoch;
	const QPointer<QTextDocument> document = m_codeEditor->document(); const int revision = document->revision();
	QTextCursor wordCursor(cursor); wordCursor.select(QTextCursor::WordUnderCursor); const QString word = wordCursor.selectedText();
	const auto buffers = m_codeSearchPanel->captureBuffers ? m_codeSearchPanel->captureBuffers() : QVector<AssetTextBuffer> {};
	QHash<QString, int> versions;
	for (const auto& buffer : buffers) { const int version = client->documentVersion(buffer.filePath); if (version > 0) { versions.insert(buffer.filePath, version); } }
	const auto token = m_codeSearchPanel->beginReferences(client->rootPath(), word, client->serverName(),
		[client, requestId]() { if (client && *requestId >= 0) { client->cancelRequest(*requestId); } }, true);
	if (!token) { return; }
	if (m_codeOutputTabs) { m_codeOutputTabs->setCurrentWidget(m_codeSearchPanel); }
	const auto current = [this, client, document, path, revision, epoch, token]() {
		return client && client->ready() && document && document == m_codeEditor->document() && document->revision() == revision
			&& path == m_codeFilePath && epoch == m_codeLanguageEpoch && currentMode() == StudioMode::Code && !m_codeSaveRunning
			&& !m_codeProjectReplaceRunning && !m_codeEditor->isReadOnly() && m_codeSearchPanel->semanticRequestCurrent(token);
	};
	const auto chooseName = [this, client, requestId, token, path, cursor, buffers, versions, current](const LanguageRenamePreparation& preparation) {
		*requestId = -1;
		if (!current()) { m_codeSearchPanel->invalidateReferences(tr("The source context changed. Request rename again.")); return; }
		if (!preparation.error.isEmpty()) { LanguageRenameRequest request; request.rename.error = preparation.error; m_codeSearchPanel->finishRename(token, request); return; }
		QInputDialog dialog(this); dialog.setObjectName(QStringLiteral("codeRenameName"));
		dialog.setWindowTitle(tr("Rename Symbol")); dialog.setAccessibleName(tr("New symbol name")); dialog.setLabelText(tr("New name for %1:").arg(preparation.placeholder));
		dialog.setInputMode(QInputDialog::TextInput); dialog.setTextValue(preparation.placeholder); dialog.setOkButtonText(tr("Preview Rename"));
		if (auto* label = dialog.findChild<QLabel*>()) { label->setTextFormat(Qt::PlainText); label->setWordWrap(true); }
		if (auto* field = dialog.findChild<QLineEdit*>()) { field->setMaxLength(1024); field->setAccessibleName(tr("New symbol name")); }
		if (dialog.exec() != QDialog::Accepted) { m_codeSearchPanel->invalidateReferences(tr("Rename cancelled.")); return; }
		if (!current()) { m_codeSearchPanel->invalidateReferences(tr("The source context changed. Request rename again.")); return; }
		LanguageRenameRequest request; request.symbol = preparation.placeholder; request.newName = dialog.textValue(); request.buffers = buffers; request.versions = versions;
		if (!validLanguageRenameName(request.newName)) { request.rename.error = tr("Enter a nonempty name without line breaks or control characters."); m_codeSearchPanel->finishRename(token, request); return; }
		*requestId = client->rename(path, cursor.blockNumber(), cursor.positionInBlock(), request.newName,
			[this, current, token, requestId, request](const LanguageRename& result) mutable {
				*requestId = -1; if (!current()) { m_codeSearchPanel->invalidateReferences(tr("The source context changed. Request rename again.")); return; }
				request.rename = result; m_codeSearchPanel->finishRename(token, std::move(request));
			});
		if (*requestId < 0) { request.rename.error = tr("The language server could not start rename."); m_codeSearchPanel->finishRename(token, request); }
	};
	if (client->supportsPrepareRename()) {
		*requestId = client->prepareRename(path, cursor.blockNumber(), cursor.positionInBlock(), chooseName);
		if (*requestId < 0) { LanguageRenameRequest request; request.rename.error = tr("The language server could not prepare rename."); m_codeSearchPanel->finishRename(token, request); }
	} else { LanguageRenamePreparation preparation; preparation.placeholder = word; chooseName(preparation); }
}

// Without a language server, rename is a project replace of the name as a
// whole word, in the open file's language family, prepared as a preview the
// user reviews under Search Results before anything is written. Open tabs'
// unsaved text is what is searched and edited.
void ApplicationShell::renameCodeSymbolFromIndex()
{
	const QString word = codeIdentifierAtCaret();
	if (word.isEmpty()) { statusBar()->showMessage(tr("Put the caret on a name to rename it.")); return; }
	if (m_settings.currentProjectPath().isEmpty() && m_codeFilePath.isEmpty()) { statusBar()->showMessage(tr("Save the document before renaming across files.")); return; }
	const QPointer<QTextDocument> document = m_codeEditor->document(); const int revision = document->revision();
	QInputDialog dialog(this); dialog.setObjectName(QStringLiteral("codeRenameName"));
	dialog.setWindowTitle(tr("Rename Symbol")); dialog.setAccessibleName(tr("New symbol name"));
	dialog.setLabelText(tr("New name for %1. Without a language server every whole-word use in code in the language's project files is replaced (uses in comments and strings only when you include them); review the preview before applying:").arg(word));
	dialog.setInputMode(QInputDialog::TextInput); dialog.setTextValue(word); dialog.setOkButtonText(tr("Preview Rename"));
	if (auto* label = dialog.findChild<QLabel*>()) { label->setTextFormat(Qt::PlainText); label->setWordWrap(true); }
	if (auto* field = dialog.findChild<QLineEdit*>()) { field->setMaxLength(1024); field->setAccessibleName(tr("New symbol name")); }
	if (dialog.exec() != QDialog::Accepted) { statusBar()->showMessage(tr("Rename cancelled.")); return; }
	if (!document || document != m_codeEditor->document() || document->revision() != revision || m_codeSaveRunning || m_codeProjectReplaceRunning || m_codeSearchPanel->busy()) {
		statusBar()->showMessage(tr("The source context changed. Request rename again.")); return;
	}
	const QString name = dialog.textValue().trimmed();
	static const QRegularExpression identifier(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
	if (!identifier.match(name).hasMatch() || name == word) {
		statusBar()->showMessage(tr("Enter a different name of letters, digits and underscores, not starting with a digit.")); return;
	}
	const QString project = m_settings.currentProjectPath();
	AssetTextSearchRequest request;
	request.rootPath = project.isEmpty() ? QFileInfo(m_codeFilePath).absolutePath() : project;
	request.findText = word; request.replaceText = name;
	request.replace = true; request.dryRun = true; request.wholeWords = true; request.caseSensitive = true;
	request.extensions = codeLanguageFamilySuffixes();
	if (m_codeOutputTabs) { m_codeOutputTabs->setCurrentWidget(m_codeSearchPanel); }
	// Uses in comments and strings stay as they are unless Include comments
	// and strings is turned on under Search Results; the definition is first.
	CodeTextReferenceRequest rename;
	rename.search = request;
	rename.includeCommentsAndStrings = false;
	rename.definitions = codeDefinitionLocations(codeDefinitionsOf(word));
	m_codeSearchPanel->startCodeReferences(rename);
	statusBar()->showMessage(tr("Preview of renaming %1 to %2 under Search Results: no language server shares this file, so whole-word uses in code are listed; uses in comments and strings are left out unless you include them. Review them, then Apply.").arg(word, name), 15000);
}

} // namespace slopstudio
