#include "app/application_shell.h"
#include "core/package_copy.h"
#include "core/package_copy_store.h"
#include <QTemporaryDir>

#include "app/code_editor.h"
#include "app/code_language_panel.h"
#include "app/code_recovery.h"
#include "app/studio_actions.h"
#include "app/studio_layout.h"
#include "app/studio_runtime.h"
#include "app/syntax_highlight.h"

#include <QAbstractUndoItem>
#include <QCursor>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QStatusBar>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QUuid>

#include <algorithm>
#include <functional>

namespace slopstudio {
namespace {

QString textPathIdentity(const QString& path)
{
	if (path.isEmpty()) { return {}; }
	const QFileInfo info(path);
	QString identity = info.canonicalFilePath();
	if (identity.isEmpty()) { identity = info.absoluteFilePath(); }
	identity = QDir::cleanPath(identity);
#ifdef Q_OS_WIN
	identity = identity.toCaseFolded();
#endif
	return identity;
}

// Whether `path` is `root` or lies inside it, comparing the written paths
// (either may not exist yet), case-blind on Windows.
bool isSameOrInsidePath(const QString& path, const QString& root)
{
	const QString candidate = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
	QString folder = QDir::cleanPath(QFileInfo(root).absoluteFilePath());
#ifdef Q_OS_WIN
	const Qt::CaseSensitivity sensitivity = Qt::CaseInsensitive;
#else
	const Qt::CaseSensitivity sensitivity = Qt::CaseSensitive;
#endif
	if (candidate.compare(folder, sensitivity) == 0) { return true; }
	if (!folder.endsWith(QLatin1Char('/'))) { folder += QLatin1Char('/'); }
	return candidate.startsWith(folder, sensitivity);
}

} // namespace

bool ApplicationShell::hasCodeDocument() const
{
	return m_codeTab >= 0 && m_codeTab < m_codeTabs.size();
}

QString ApplicationShell::codeTabName(int index) const
{
	if (index < 0 || index >= m_codeTabs.size()) { return {}; }
	const auto& tab = m_codeTabs.at(index);
	return tab.path.isEmpty() ? tab.draftName : QFileInfo(tab.path).fileName();
}

int ApplicationShell::codeTabIndexOf(const QTextDocument* document) const
{
	if (!document) { return -1; }
	for (int index = 0; index < m_codeTabs.size(); ++index) {
		if (m_codeTabs.at(index).document == document) { return index; }
	}
	return -1;
}

void ApplicationShell::createCodeDocument()
{
	if (addCodeTab({}, tr("Untitled %1").arg(++m_codeDraftSerial))) {
		setMode(StudioMode::Code);
		m_codeEditor->setFocus(Qt::OtherFocusReason);
		statusBar()->showMessage(tr("New text document. Save to choose its name and location."), 4000);
	}
}

bool ApplicationShell::saveCodeFileAsFromUi()
{
	if (!hasCodeDocument() || m_codeSaveRunning || m_codeProjectReplaceRunning) { return false; }
	const auto& tab = m_codeTabs.at(m_codeTab);
	if (!tab.source.editable()) { statusBar()->showMessage(tab.source.error); return false; }
	const QTextDocument* document = tab.document;
	// An 8-bit file holding a character it cannot store is offered as UTF-8.
	std::optional<TextEncoding> encoding;
	{
		const QString text = document->toRawText().replace(QChar(0x2029), QLatin1Char('\n'));
		const qsizetype unencodable = firstUnencodableCharacter(tab.source.encoding, text);
		if (unencodable >= 0) {
			const QString message = unencodableCharacterMessage(tab.source.encoding, text, unencodable);
			QMessageBox question(QMessageBox::Question, tr("Save As UTF-8"),
				tab.source.encoding == TextEncoding::Cp437
					? tr("%1\n\nSave the document as UTF-8 instead? Every character is kept, but box drawing and accented letters become several bytes each, which DOS programs show differently.").arg(message)
					: tr("%1\n\nSave the document as UTF-8 instead? Every character is kept, but bytes 0x80-0xFF such as Quake's gold text become two-byte UTF-8 sequences.").arg(message),
				QMessageBox::Cancel, this);
			question.setObjectName(QStringLiteral("codeSaveAsUtf8"));
			question.setTextFormat(Qt::PlainText);
			auto* convert = question.addButton(tr("Save as UTF-8"), QMessageBox::AcceptRole);
			convert->setObjectName(QStringLiteral("saveCodeAsUtf8"));
			question.setDefaultButton(QMessageBox::Cancel);
			question.exec();
			if (question.clickedButton() != convert) { return false; }
			encoding = TextEncoding::Utf8;
		}
	}
	const int asking = codeTabIndexOf(document);
	if (asking < 0) { return false; }
	// A recovered draft's suggestion is its source's full path when that
	// folder still exists, so Save As starts beside the original; a package
	// entry is proposed at its own path under the project.
	const QString initial = codeSaveAsInitialPath(asking);
	// The picker needs the proposed folder to exist. Folders made for it are
	// removed again unless the file is saved inside them.
	QString createdRoot;
	{
		const QString projectRoot = m_settings.currentProjectPath();
		const QString folder = QFileInfo(initial).absolutePath();
		if (!projectRoot.isEmpty() && !QFileInfo(folder).isDir() && isSameOrInsidePath(folder, projectRoot)) {
			QString top = folder;
			while (!QFileInfo(QFileInfo(top).absolutePath()).isDir() && QFileInfo(top).absolutePath() != top) { top = QFileInfo(top).absolutePath(); }
			if (QDir().mkpath(folder)) { createdRoot = top; }
		}
	}
	// The studio owns overwrite review so it can retain the exact destination
	// hash while the question is visible, including on native file pickers.
	const QString path = QFileDialog::getSaveFileName(this, tr("Save File As"), initial, tr("All files (*)"), nullptr, QFileDialog::DontConfirmOverwrite);
	if (!createdRoot.isEmpty() && (path.isEmpty() || !isSameOrInsidePath(QFileInfo(path).absolutePath(), createdRoot))) {
		// Only folders that are still empty: nothing else is ever deleted.
		for (QString dir = QFileInfo(initial).absolutePath(); isSameOrInsidePath(dir, createdRoot); dir = QFileInfo(dir).absolutePath()) {
			if (!QDir().rmdir(dir) || dir == createdRoot) { break; }
		}
	}
	if (path.isEmpty()) { return false; }
	const TextFileWriteTarget target = inspectTextWriteTarget(path);
	if (target.isValid() && target.existed) {
		QMessageBox question(QMessageBox::Warning, tr("Replace File"),
			tr("Replace %1 with this document?\n\nCancel keeps both files unchanged.").arg(QDir::toNativeSeparators(target.path)),
			QMessageBox::Cancel, this);
		question.setObjectName(QStringLiteral("codeSaveAsOverwrite"));
		question.setTextFormat(Qt::PlainText);
		auto* replace = question.addButton(tr("Replace"), QMessageBox::DestructiveRole);
		replace->setObjectName(QStringLiteral("replaceCodeDestination"));
		question.setDefaultButton(QMessageBox::Cancel);
		question.exec();
		if (question.clickedButton() != replace) { return false; }
	}
	const int index = codeTabIndexOf(document);
	if (index < 0) { return false; }
	activateCodeTab(index);
	QString error;
	if (saveCodeDocumentAsIn(target, encoding, &error)) { return true; }
	QMessageBox::warning(this, tr("Save Failed"), error);
	return false;
}

bool ApplicationShell::saveCodeDocumentAs(const TextFileWriteTarget& target, QString* error)
{
	return saveCodeDocumentAsIn(target, std::nullopt, error);
}

bool ApplicationShell::saveCodeDocumentAsIn(const TextFileWriteTarget& target, std::optional<TextEncoding> encoding, QString* error)
{
	if (error) { error->clear(); }
	const auto blocked = [&](const QString& message) {
		if (error) { *error = message; }
		statusBar()->showMessage(message);
		return false;
	};
	if (!hasCodeDocument() || !m_codeEditor) { return blocked(tr("No file is open in the editor.")); }
	if (m_codeSaveRunning || m_codeProjectReplaceRunning) { return blocked(tr("Another Code save is still running.")); }
	// Any copy session's folder, this studio's or one a crash left behind.
	if ((m_sessionCopies && packageCopyStorageContainsPath(m_sessionCopies->path(), target.path))
		|| packageCopyStorageContainsPath(packageCopyDirectory(), target.path)) {
		return blocked(tr("Temporary package copies are removed when the studio closes. Choose a project or another permanent folder."));
	}
	if (!target.isValid()) { return blocked(target.error); }
	const QString identity = textPathIdentity(target.path);
	const auto matches = [&](const QString& path) { return !path.isEmpty() && textPathIdentity(path) == identity; };
	QTextDocument* document = m_codeTabs.at(m_codeTab).document;
	for (const auto& tab : m_codeTabs) {
		if (tab.document != document && matches(tab.path) && tab.document->isModified()) {
			return blocked(tr("The destination has unsaved edits in another Code tab. Save those edits or choose another path."));
		}
	}
	if (matches(m_levelMapDocument.sourcePath) && levelMapHasUnsavedEdits()) {
		return blocked(tr("The destination has unsaved edits in Levels. Save the map or choose another path."));
	}
	if (m_packageArchive.isOpen() && matches(m_packageArchive.sourcePath())) {
		return blocked(tr("The destination is the open package. Choose a separate text file, then stage it into the package."));
	}
	const QScopedValueRollback<bool> saving(m_codeSaveRunning, true);
	const QString oldPath = m_codeTabs.at(m_codeTab).path;
	TextFileDocument format = m_codeTabs.at(m_codeTab).source;
	if (encoding && *encoding != format.encoding) { convertTextEncoding(&format, *encoding); }
	prepareCodeDocumentSave(document, target.path, &format); // the destination's .editorconfig; a draft takes its end_of_line and charset (code_editor.cpp)
	const auto result = saveTextFileAs(format, document->toRawText().replace(QChar(0x2029), QLatin1Char('\n')), target, false);
	if (!result.succeeded) {
		recordActivity(tr("Save File As"), target.path, QStringLiteral("code"), OperationState::Failed, result.error);
		return blocked(result.error);
	}
	// Keep the current document, including its cursor and undo stack. A clean
	// tab of the destination is redundant after the reviewed replacement.
	for (int index = static_cast<int>(m_codeTabs.size()) - 1; index >= 0; --index) {
		if (m_codeTabs.at(index).document != document && matches(m_codeTabs.at(index).path)) { closeCodeTab(index); }
	}
	const int index = codeTabIndexOf(document);
	storeCodeTabView(index);
	auto& tab = m_codeTabs[index];
	tab.path = target.path;
	// Never by detection: 8-bit bytes that happen to be valid UTF-8 would
	// turn the tab into a UTF-8 one.
	tab.source = decodeTextFileAs(result.outputBytes, format.encoding);
	tab.source.encodingForced = format.encodingForced;
	tab.source.path = target.path;
	tab.source.resolvedPath = target.resolvedPath;
	tab.packageCopy = false;
	tab.packageNote.clear();
	tab.packageTooltip.clear();
	tab.truncated = false;
	tab.highlighter->setLanguage(studioLanguageForPath(target.path));
	document->setModified(false);
	retireCodeRecovery(index);
	if (!oldPath.isEmpty()) {
		const QString watched = normalizeDocumentWatchPath(oldPath);
		if (!watchedPathHeld(watched)) { m_documentWatcher.unregisterPath(watched); m_ignoredExternalChanges.remove(watched); }
	}
	m_documentWatcher.registerPath(target.path, DocumentWatchRole::CodeEditor);
	m_documentWatcher.refreshBaseline(target.path);
	m_ignoredExternalChanges.remove(normalizeDocumentWatchPath(target.path));
	invalidateDefinitionIndex();
	m_settings.recordRecentFile(QStringLiteral("code"), target.path);
	activateCodeTab(index);
	refreshCodeTabLabels();
	refreshCodeFileStatus(tr("Saved"));
	// The Files row, a shared Levels map, the manifest and the other surfaces
	// that read the file, as after every Code write (code_tab_actions.cpp).
	codeFileSaved(target.path);
	recordSessionIfChanged();
	refreshCommandEnablement();
	recordActivity(tr("Save File As"), target.path, QStringLiteral("code"), OperationState::Completed,
		tr("Saved %1.").arg(QDir::toNativeSeparators(target.path)));
	statusBar()->showMessage(tr("Saved %1.").arg(QDir::toNativeSeparators(target.path)), 4000);
	if (m_codeLanguagePanel) { m_codeLanguagePanel->documentSaved(target.path, m_codeTabs[index].source.text); }
	return true;
}

void ApplicationShell::initializeCodeRecovery()
{
	m_codeRecoveryWriter = new CodeRecoveryWriter(textRecoveryDirectory(), this);
	m_codeRecoveryWriter->finished = [this](const QString& id, const QString& path, const QString& error) {
		bool current = false;
		for (int index = 0; index < m_codeTabs.size(); ++index) {
			auto& tab = m_codeTabs[index];
			if (tab.recoveryId != id) { continue; }
			current = true;
			const QString status = error.isEmpty() && !path.isEmpty() ? tr("Recovery copy saved") : tr("Recovery failed: %1").arg(error);
			if (!error.isEmpty() && tab.recoveryError != error) { recordActivity(tr("Text recovery failed"), tab.path, QStringLiteral("code"), OperationState::Warning, error); }
			tab.recoveryError = error;
			if (tab.recoveryStatus == status) { continue; }
			tab.recoveryStatus = status;
			if (index == m_codeTab) { refreshCodeFileStatus(m_codeDirty ? tr("Modified") : QString()); }
			refreshCodeTabLabels();
		}
		if (!current && !error.isEmpty()) {
			recordActivity(tr("Text recovery cleanup failed"), {}, QStringLiteral("code"), OperationState::Warning, error);
		}
	};
	auto* timer = new QTimer(this);
	timer->setObjectName(QStringLiteral("codeRecoveryTimer"));
	timer->setInterval(5000);
	timer->setTimerType(Qt::CoarseTimer);
	connect(timer, &QTimer::timeout, this, &ApplicationShell::checkpointCodeDocuments);
	timer->start();
	// Copies a crash left behind are listed on a worker and offered in the
	// notice bar, after any notice already showing (the crash notice).
	if (m_noticeBar) {
		connect(m_noticeBar, &NoticeBar::dismissed, this, [this]() {
			if (!m_codeRecoveryNoticeVisible) {
				QTimer::singleShot(0, this, &ApplicationShell::offerCodeRecoveryNotice);
				return;
			}
			m_codeRecoveryNoticeVisible = false;
			// Closed by the user, it is not offered again; replaced by another
			// notice, it comes back after that one.
			if (m_noticeBar->isHidden()) { m_codeRecoveryNoticeCount = 0; }
			else { QTimer::singleShot(0, this, &ApplicationShell::offerCodeRecoveryNotice); }
		});
	}
	m_codeRecoveryDiscovery = new CodeRecoveryDiscovery(this);
	m_codeRecoveryDiscovery->setObjectName(QStringLiteral("codeRecoveryDiscovery"));
	m_codeRecoveryDiscovery->finished = [this](const CodeRecoveryInventory& inventory) {
		if (inventory.cancelled || (inventory.copies == 0 && inventory.error.isEmpty())) { return; }
		const QString summary = inventory.error.isEmpty()
			? tr("%n unsaved text document(s) can be recovered.", nullptr, inventory.copies)
			: tr("Text recovery copies could not be listed: %1").arg(inventory.error);
		recordActivity(tr("Text recovery available"), textRecoveryDirectory(), QStringLiteral("code"), OperationState::Warning, summary);
		if (inventory.copies == 0) { statusBar()->showMessage(summary); return; }
		m_codeRecoveryNoticeCount = inventory.copies;
		offerCodeRecoveryNotice();
	};
	m_codeRecoveryDiscovery->start(textRecoveryDirectory());
}

void ApplicationShell::offerCodeRecoveryNotice()
{
	if (m_codeRecoveryNoticeCount <= 0 || !m_noticeBar || !m_noticeBar->isHidden()) { return; }
	m_noticeBar->showNotice(QStringLiteral("warning"), tr("Unsaved text"),
		tr("%n unsaved text document(s) can be recovered.", nullptr, m_codeRecoveryNoticeCount));
	m_codeRecoveryNoticeVisible = true;
	auto* review = m_noticeBar->addAction(tr("Review"), QStringLiteral("history"), true);
	review->setObjectName(QStringLiteral("noticeReviewTextRecovery"));
	review->setAccessibleName(tr("Review text recovery copies"));
	review->setToolTip(tr("Choose a copy to put back into its file's tab, or to open as a draft when the file changed since."));
	connect(review, &QPushButton::clicked, this, [this]() {
		m_codeRecoveryNoticeCount = 0;
		m_noticeBar->dismiss();
		recoverCodeDocumentFromUi();
	});
}

void ApplicationShell::retireCodeRecovery(int index)
{
	if (!m_codeRecoveryWriter || index < 0 || index >= m_codeTabs.size()) { return; }
	auto& tab = m_codeTabs[index];
	m_codeRecoveryWriter->retire(tab.recoveryId);
	tab.recoveryId = QUuid::createUuid().toString(QUuid::WithoutBraces);
	tab.recoveryStatus.clear();
	tab.recoveryError.clear();
}

void ApplicationShell::checkpointCodeDocuments()
{
	if (!m_codeRecoveryWriter || m_codeRecoveryClosing || !m_settings.codeRecoveryEnabled()) { return; }
	if (hasCodeDocument()) { storeCodeTabView(m_codeTab); }
	// Tabs and the readout are relabelled only when a recovery status
	// changed: an idle studio re-sets no tab text or accessible name.
	bool statusChanged = false;
	const auto setStatus = [&statusChanged](CodeTab& tab, const QString& status) {
		if (tab.recoveryStatus != status) { tab.recoveryStatus = status; statusChanged = true; }
	};
	for (int index = 0; index < m_codeTabs.size(); ++index) {
		auto& tab = m_codeTabs[index];
		// A package copy that Save stages back into the package is real work too.
		if (!tab.document->isModified() || !tab.source.editable() || (tab.packageCopy && !codeTabStagesIntoPackage(index))
			|| !m_codeRecoveryWriter->needsCheckpoint(tab.recoveryId, tab.document->revision())) { continue; }
		if (tab.document->characterCount() - 1 > textDocumentByteLimit) {
			const QString error = tr("Recovery is unavailable for text larger than 4 MiB.");
			if (tab.recoveryError != error) { recordActivity(tr("Text recovery failed"), tab.path, QStringLiteral("code"), OperationState::Warning, error); }
			tab.recoveryError = error;
			setStatus(tab, error);
			continue;
		}
		TextRecoverySnapshot snapshot;
		snapshot.source = tab.source;
		snapshot.text = tab.document->toRawText().replace(QChar(0x2029), QLatin1Char('\n'));
		snapshot.title = codeTabName(index);
		snapshot.anchor = tab.anchor;
		snapshot.position = tab.position;
		snapshot.scroll = tab.scroll;
		snapshot.horizontalScroll = tab.horizontalScroll;
		m_codeRecoveryWriter->checkpoint(tab.recoveryId, tab.document->revision(), std::move(snapshot));
		setStatus(tab, tr("Saving recovery copy…"));
	}
	if (!statusChanged) { return; }
	refreshCodeTabLabels();
	if (hasCodeDocument()) { refreshCodeFileStatus(m_codeDirty ? tr("Modified") : QString()); }
}

bool ApplicationShell::recoverCodeDocument(const QString& path, QString* error)
{
	if (error) { error->clear(); }
	TextFileDocument recovered;
	const auto record = inspectTextRecovery(path, &recovered);
	if (!record.isValid()) { if (error) { *error = record.error; } return false; }
	// A copy no running studio writes (a crash leftover) is adopted: the
	// recovered document's checkpoints replace it, and saving or discarding
	// that document removes it. A copy another studio still writes stays.
	const bool live = record.ownerProcessId > 0 && studioProcessIsRunning(record.ownerProcessId);
	const bool adopt = !live && m_codeRecoveryWriter
		&& std::none_of(m_codeTabs.cbegin(), m_codeTabs.cend(), [&](const CodeTab& open) { return open.recoveryId == record.id; });
	// The source is unchanged since the copy was made: its own tab gets the
	// edits back, unsaved, as one undoable change.
	const QFileInfo origin(record.sourcePath);
	// A package entry's edits were made on a temporary extracted copy: they
	// come back as a draft named after the entry, never into that copy.
	const bool temporaryCopy = !record.sourcePath.isEmpty() && packageCopyStorageContainsPath(packageCopyDirectory(), record.sourcePath);
	if (!temporaryCopy && !record.sourcePath.isEmpty() && !record.sourceSha256.isEmpty() && origin.isFile()) {
		const TextFileDocument current = readTextFile(record.sourcePath);
		int index = codeTabIndexOf(record.sourcePath);
		const bool openWithEdits = index >= 0 && m_codeTabs.at(index).document->isModified();
		if (current.readable && !current.truncated && current.sha256 == record.sourceSha256 && !openWithEdits
			&& (index >= 0 || openCodeFile(record.sourcePath))) {
			index = codeTabIndexOf(record.sourcePath);
			// The edits were made in the recorded encoding; a file reopened as
			// 8-bit text may detect as UTF-8, and CP437 is never detected.
			if (index >= 0 && m_codeTabs.at(index).source.encoding != record.encoding
				&& (record.encoding == TextEncoding::Utf8 || textEncodingIsEightBit(record.encoding))) {
				const TextFileDocument forced = readTextFileAs(record.sourcePath, record.encoding);
				if (forced.editable()) { applyCodeTabSource(index, forced); }
			}
			if (index >= 0 && m_codeTabs.at(index).source.editable() && !m_codeTabs.at(index).packageCopy
				&& m_codeTabs.at(index).source.sha256 == record.sourceSha256 && applyRecoveredCodeText(index, recovered.text)) {
				auto& tab = m_codeTabs[index];
				tab.anchor = record.anchor;
				tab.position = record.position;
				tab.scroll = record.scroll;
				tab.horizontalScroll = record.horizontalScroll;
				// A pending Convert Line Endings comes back too: the copy's text
				// may equal the disk while its line endings do not.
				const bool uniform = !recovered.lineEndings.isEmpty()
					&& std::all_of(recovered.lineEndings.cbegin(), recovered.lineEndings.cend(), [&](TextLineEnding line) { return line == recovered.preferredLineEnding; });
				if (uniform && recovered.preferredLineEnding != tab.source.preferredLineEnding) {
					convertCodeTabLineEndings(index, recovered.preferredLineEnding);
				}
				const bool same = !tab.document->isModified();
				// A copy that matches the file on disk has nothing left to keep.
				if (adopt && same) { m_codeRecoveryWriter->retire(record.id); }
				else if (adopt) { tab.recoveryId = record.id; }
				activateCodeTab(index);
				refreshCodeTabLabels();
				setMode(StudioMode::Code);
				if (same) {
					statusBar()->showMessage(tr("The recovery copy matches %1 on disk; nothing was changed.").arg(origin.fileName()));
					return true;
				}
				recordActivity(tr("Recovered unsaved text"), record.sourcePath, QStringLiteral("code"), OperationState::Completed,
					tr("Put the unsaved edits from %1 back into %2. Undo returns to the file on disk.")
						.arg(QDir::toNativeSeparators(path), QDir::toNativeSeparators(record.sourcePath)));
				statusBar()->showMessage(tr("Recovered the unsaved edits into %1. They are not saved yet; Undo returns to the file on disk.").arg(origin.fileName()));
				return true;
			}
		}
	}
	QString title = QFileInfo(record.title).fileName();
	if (title.isEmpty()) { title = tr("Untitled"); }
	if (!addCodeTab({}, tr("%1 (recovered %2)").arg(title).arg(++m_codeDraftSerial))) { return false; }
	auto& tab = m_codeTabs[m_codeTab];
	tab.source = std::move(recovered);
	// Save As starts beside the source when its folder still exists.
	tab.suggestedName = !temporaryCopy && !record.sourcePath.isEmpty() && origin.absoluteDir().exists() ? origin.absoluteFilePath() : origin.fileName();
	{
		const QSignalBlocker blocker(tab.document);
		tab.document->setPlainText(tab.source.text);
		tab.document->setModified(true);
	}
	if (tab.document->toRawText().replace(QChar(0x2029), QLatin1Char('\n')) != tab.source.text) {
		tab.document->setModified(false);
		closeCodeTab(m_codeTab);
		if (error) { *error = tr("The recovery text cannot be represented by this editor without changes."); }
		return false;
	}
	tab.anchor = record.anchor;
	tab.position = record.position;
	tab.scroll = record.scroll;
	tab.horizontalScroll = record.horizontalScroll;
	if (adopt) { tab.recoveryId = record.id; }
	tab.highlighter->highlightDocument();
	activateCodeTab(m_codeTab);
	refreshCodeTabLabels();
	setMode(StudioMode::Code);
	recordActivity(tr("Recovered text draft"), path, QStringLiteral("code"), OperationState::Completed,
		tr("Restored unsaved text from %1. Use Save As to choose its destination.").arg(QDir::toNativeSeparators(record.sourcePath)));
	statusBar()->showMessage(record.sourcePath.isEmpty()
		? tr("Recovered as a draft. Save As chooses where to write it; the original file is unchanged.")
		: tr("Recovered as a draft: %1 changed since the copy was made, is missing, or is open with unsaved edits. Save As starts in its folder; the file is unchanged.")
			.arg(origin.fileName()));
	return true;
}

void ApplicationShell::recoverCodeDocumentFromUi()
{
	const QString path = chooseTextRecovery(this, textRecoveryDirectory());
	if (path.isEmpty()) { return; }
	QString error;
	if (!recoverCodeDocument(path, &error)) { QMessageBox::warning(this, tr("Recovery Failed"), error); }
}

bool ApplicationShell::applyRecoveredCodeText(int index, const QString& text)
{
	if (index < 0 || index >= m_codeTabs.size()) { return false; }
	QTextDocument* document = m_codeTabs.at(index).document;
	const QString current = document->toRawText().replace(QChar(0x2029), QLatin1Char('\n'));
	if (current == text) { return true; }
	// Only the changed middle is replaced, so undo, highlighting and the
	// language server see one small edit rather than a whole new document.
	const qsizetype limit = std::min(current.size(), text.size());
	qsizetype prefix = 0;
	while (prefix < limit && current[prefix] == text[prefix]) { ++prefix; }
	qsizetype suffix = 0;
	while (suffix < limit - prefix && current[current.size() - 1 - suffix] == text[text.size() - 1 - suffix]) { ++suffix; }
	// Never split a surrogate pair at either edge.
	if (prefix > 0 && prefix < current.size() && current[prefix].isLowSurrogate()) { --prefix; }
	if (suffix > 0 && current[current.size() - suffix].isLowSurrogate()) { --suffix; }
	QTextCursor cursor(document);
	cursor.beginEditBlock();
	cursor.setPosition(static_cast<int>(prefix));
	cursor.setPosition(static_cast<int>(current.size() - suffix), QTextCursor::KeepAnchor);
	cursor.insertText(text.mid(prefix, text.size() - prefix - suffix));
	cursor.endEditBlock();
	if (document->toRawText().replace(QChar(0x2029), QLatin1Char('\n')) != text) {
		document->undo();
		return false;
	}
	return true;
}

namespace {

// One step on a QTextDocument's own undo stack for a change outside its
// text (the line endings a save writes). Added inside an edit block, Qt
// marks the document modified and undo returns it to clean.
class CodeFormatUndoItem final : public QAbstractUndoItem {
public:
	explicit CodeFormatUndoItem(std::function<void(bool undo)> apply) : m_apply(std::move(apply)) {}
	void undo() override { m_apply(true); }
	void redo() override { m_apply(false); }

private:
	std::function<void(bool undo)> m_apply;
};

// Where a menu chosen from the palette or a menu bar appears: at the caret.
QPoint codeMenuPosition(const QPlainTextEdit* editor)
{
	return editor ? editor->viewport()->mapToGlobal(editor->cursorRect().bottomLeft()) : QCursor::pos();
}

} // namespace

void ApplicationShell::registerCodeDocumentCommands()
{
	const auto add = [this](const QString& commandId, StudioCommandGroup group, const QString& label, const QString& statusTip,
		const QString& iconName, std::function<void()> handler) {
		StudioCommandRegistration registration;
		registration.commandId = commandId;
		registration.group = group;
		registration.label = label;
		registration.statusTip = statusTip;
		registration.iconName = iconName;
		registration.handler = std::move(handler);
		m_commands->registerCommand(registration);
	};
	add(QStringLiteral("code.reopenWithEncoding"), StudioCommandGroup::File, tr("Reopen with Encoding…"),
		tr("Read the open file again as UTF-8, as 8-bit ISO-8859-1 text such as Quake gold text, or as DOS code page 437 text such as a DEHACKED patch or an old readme."),
		QStringLiteral("refresh"), [this]() { chooseCodeTabEncoding(); });
	add(QStringLiteral("code.convertLineEndings"), StudioCommandGroup::Edit, tr("Convert Line Endings…"),
		tr("Write every line break of the open file as LF or CRLF when it is next saved. Undo reverses the conversion."),
		QStringLiteral("list"), [this]() { chooseCodeTabLineEnding(); });
	add(QStringLiteral("code.toggleGoldText"), StudioCommandGroup::Edit, tr("Toggle Gold Text"),
		tr("Switch the selected characters between Quake's white and gold console text, in an 8-bit (ISO-8859-1) file."),
		QStringLiteral("palette"), [this]() { toggleCodeGoldText(); });
}

void ApplicationShell::chooseCodeTabEncoding()
{
	if (!hasCodeDocument()) { statusBar()->showMessage(tr("Open a file to reopen it with another encoding.")); return; }
	const TextEncoding current = m_codeTabs.at(m_codeTab).source.encoding;
	QMenu menu(this);
	menu.setObjectName(QStringLiteral("codeEncodingMenu"));
	menu.setAccessibleName(tr("Reopen with encoding"));
	menu.setToolTipsVisible(true);
	for (const auto encoding : {TextEncoding::Utf8, TextEncoding::Latin1, TextEncoding::Cp437}) {
		QAction* action = menu.addAction(textEncodingLabel(encoding));
		action->setObjectName(QStringLiteral("codeEncoding") + textEncodingName(encoding).remove(QLatin1Char('-')));
		action->setCheckable(true);
		action->setChecked(encoding == current);
		action->setData(static_cast<int>(encoding));
		action->setToolTip(encoding == TextEncoding::Latin1
			? tr("Each byte is one character and is saved back exactly: Quake gold text, cp1252 and other 8-bit text.")
			: encoding == TextEncoding::Cp437
			? tr("The MS-DOS character set, saved back byte for byte: box drawing, accented letters and signs in DEHACKED patches, readmes and DOS configs.")
			: tr("Unicode text. Bytes that are not valid UTF-8 cannot be opened this way."));
	}
	QAction* chosen = menu.exec(codeMenuPosition(m_codeEditor));
	if (chosen && hasCodeDocument()) { reopenCodeTabWithEncoding(m_codeTab, static_cast<TextEncoding>(chosen->data().toInt())); }
}

void ApplicationShell::chooseCodeTabLineEnding()
{
	if (!hasCodeDocument()) { statusBar()->showMessage(tr("Open a file to convert its line endings.")); return; }
	const auto& source = m_codeTabs.at(m_codeTab).source;
	const bool uniform = std::all_of(source.lineEndings.cbegin(), source.lineEndings.cend(),
		[&](TextLineEnding ending) { return ending == source.preferredLineEnding; });
	QMenu menu(this);
	menu.setObjectName(QStringLiteral("codeLineEndingMenu"));
	menu.setAccessibleName(tr("Convert line endings"));
	for (const auto ending : {TextLineEnding::Lf, TextLineEnding::CrLf}) {
		QAction* action = menu.addAction(ending == TextLineEnding::Lf ? tr("LF (Unix, macOS)") : tr("CRLF (Windows, DOS)"));
		action->setCheckable(true);
		action->setChecked(uniform && source.preferredLineEnding == ending);
		action->setData(static_cast<int>(ending));
	}
	QAction* chosen = menu.exec(codeMenuPosition(m_codeEditor));
	if (chosen && hasCodeDocument()) { convertCodeTabLineEndings(m_codeTab, static_cast<TextLineEnding>(chosen->data().toInt())); }
}

bool ApplicationShell::applyCodeTabSource(int index, const TextFileDocument& source)
{
	if (index < 0 || index >= m_codeTabs.size() || !source.readable) { return false; }
	CodeTab& tab = m_codeTabs[index];
	invalidateDefinitionIndex();
	retireCodeRecovery(index);
	tab.source = source;
	tab.truncated = source.truncated;
	if (!tab.truncated && !tab.path.isEmpty()) {
		m_ignoredExternalChanges.remove(normalizeDocumentWatchPath(tab.path));
		m_documentWatcher.registerPath(tab.path, DocumentWatchRole::CodeEditor);
	}
	if (index == m_codeTab) { storeCodeTabView(index); }
	// The other editor group's view of it comes back after the new text.
	const std::function<void()> restoreOtherView = keepOtherCodeGroupView(tab.document);
	{
		const QSignalBlocker documentBlocker(tab.document);
		tab.document->setPlainText(source.text);
		if (tab.source.editable() && tab.document->toRawText().replace(QChar(0x2029), QLatin1Char('\n')) != source.text) {
			tab.source.error = tr("This file contains characters the editor cannot preserve. This preview is read-only.");
		}
		tab.document->setModified(false);
	}
	// The blocked signals kept the highlighter from seeing the new text;
	// a large file is highlighted in time slices.
	tab.highlighter->highlightDocument();
	if (index == m_codeTab) {
		m_codeTab = -1;
		activateCodeTab(index);
	}
	restoreOtherView();
	refreshCodeTabLabels();
	return true;
}

bool ApplicationShell::reopenCodeTabWithEncoding(int index, TextEncoding encoding)
{
	if (index < 0 || index >= m_codeTabs.size()) { return false; }
	const auto blocked = [this](const QString& message) { statusBar()->showMessage(message); return false; };
	const QString name = codeTabName(index);
	const QString label = textEncodingLabel(encoding);
	if (m_codeTabs.at(index).path.isEmpty()) {
		return blocked(tr("%1 is not saved to a file yet, so there is nothing to reopen. Save it first.").arg(name));
	}
	if (m_codeTabs.at(index).truncated) { return blocked(tr("%1 is larger than 4 MiB and stays a read-only preview in any encoding.").arg(name)); }
	// A package entry's copy on disk is the entry as it was opened, not what
	// has been staged since, so reading it again would bring old text back.
	if (m_codeTabs.at(index).packageCopy) {
		return blocked(tr("%1 is a copy of a package entry, so it cannot be reopened in another encoding. Save it as a file first.").arg(name));
	}
	if (m_codeTabs.at(index).document->isModified()) {
		const QTextDocument* document = m_codeTabs.at(index).document;
		QMessageBox question(QMessageBox::Warning, tr("Reopen with Encoding"),
			tr("Reopen %1 as %2? Its unsaved edits will be discarded.\n\nCancel keeps the edits.").arg(name, label), QMessageBox::Cancel, this);
		question.setObjectName(QStringLiteral("codeReopenEncoding"));
		question.setTextFormat(Qt::PlainText);
		auto* reopen = question.addButton(tr("Discard and Reopen"), QMessageBox::DestructiveRole);
		reopen->setObjectName(QStringLiteral("reopenCodeEncoding"));
		question.setDefaultButton(QMessageBox::Cancel);
		question.exec();
		if (question.clickedButton() != reopen) { return false; }
		index = codeTabIndexOf(document);
		if (index < 0) { return false; }
	}
	const QString path = m_codeTabs.at(index).path;
	const TextFileDocument source = readTextFileAs(path, encoding);
	if (!source.readable) { return blocked(tr("File could not be opened: %1 — %2").arg(QDir::toNativeSeparators(path), source.error)); }
	if (!source.editable()) {
		return blocked(tr("%1 is not valid %2 text, so it stays open as %3.").arg(name, label, textEncodingLabel(m_codeTabs.at(index).source.encoding)));
	}
	if (!applyCodeTabSource(index, source)) { return false; }
	statusBar()->showMessage(tr("Reopened %1 as %2.").arg(name, label), 4000);
	// The session keeps the chosen encoding, so the tab comes back in it.
	scheduleCodeSessionViews();
	return true;
}

void ApplicationShell::applyCodeSessionEncoding(int index, const QString& encodingName)
{
	if (index < 0 || index >= m_codeTabs.size() || encodingName.isEmpty()) { return; }
	const auto encoding = textEncodingFromName(encodingName);
	CodeTab& tab = m_codeTabs[index];
	// Only a clean tab of a file on disk, as it has just been opened.
	if (!encoding || tab.path.isEmpty() || tab.packageCopy || tab.truncated || !tab.source.readable || tab.document->isModified()) { return; }
	// Detection read it the same way: the choice only has to be remembered.
	if (tab.source.encoding == *encoding) { tab.source.encodingForced = true; return; }
	// A file that is no longer valid in that encoding stays as detected.
	const TextFileDocument source = readTextFileAs(tab.path, *encoding);
	if (source.editable()) { applyCodeTabSource(index, source); }
}

bool ApplicationShell::convertCodeTabLineEndings(int index, TextLineEnding ending)
{
	if (index < 0 || index >= m_codeTabs.size()) { return false; }
	const auto blocked = [this](const QString& message) { statusBar()->showMessage(message); return false; };
	CodeTab& tab = m_codeTabs[index];
	const QString name = codeTabName(index);
	if (!tab.source.editable() || tab.packageCopy) { return blocked(tr("%1 is read-only, so its line endings cannot be converted.").arg(name)); }
	const TextFileDocument before = tab.source;
	if (std::all_of(before.lineEndings.cbegin(), before.lineEndings.cend(), [ending](TextLineEnding line) { return line == ending; })
		&& before.preferredLineEnding == ending) {
		statusBar()->showMessage(tr("%1 already uses %2 line endings.").arg(name, textLineEndingName(ending)), 4000);
		return true;
	}
	convertTextLineEndings(&tab.source, ending);
	// Undo puts the old separators back while the tab still holds the same
	// disk snapshot; after a save it converts back to the old prevailing one.
	const QPointer<QTextDocument> document = tab.document;
	auto* step = new CodeFormatUndoItem([this, document, before, ending](bool undo) {
		const int changed = codeTabIndexOf(document);
		if (changed < 0) { return; }
		TextFileDocument& source = m_codeTabs[changed].source;
		if (!undo) { convertTextLineEndings(&source, ending); }
		else if (source.sha256 == before.sha256 && source.encoding == before.encoding) {
			source.lineEndings = before.lineEndings;
			source.preferredLineEnding = before.preferredLineEnding;
			source.formatConverted = before.formatConverted;
		} else { convertTextLineEndings(&source, before.preferredLineEnding); }
		refreshCodeTabLabels();
		if (changed == m_codeTab) { refreshCodeFileStatus(m_codeDirty ? tr("Modified") : QString()); }
	});
	{
		QTextCursor block(tab.document);
		block.beginEditBlock();
		tab.document->appendUndoItem(step);
		block.endEditBlock();
	}
	const int current = codeTabIndexOf(document);
	refreshCodeTabLabels();
	if (current == m_codeTab) {
		m_codeDirty = document->isModified();
		refreshCodeFileStatus(m_codeDirty ? tr("Modified") : QString());
	}
	statusBar()->showMessage(tr("%1 will be saved with %2 line endings. Undo reverses the conversion.").arg(name, textLineEndingName(ending)), 4000);
	return true;
}

bool ApplicationShell::toggleCodeGoldText()
{
	const auto blocked = [this](const QString& message) { statusBar()->showMessage(message); return false; };
	if (!hasCodeDocument() || !m_codeEditor) { return blocked(tr("Open an 8-bit file and select text to toggle its gold text.")); }
	const CodeTab& tab = m_codeTabs.at(m_codeTab);
	if (!tab.source.editable() || tab.packageCopy || m_codeEditor->isReadOnly()) { return blocked(tr("%1 is read-only.").arg(codeTabName(m_codeTab))); }
	if (tab.source.encoding != TextEncoding::Latin1) {
		return blocked(tr("Gold text needs an 8-bit (ISO-8859-1) file. Use Reopen with Encoding to read this file as 8-bit text first."));
	}
	QTextCursor cursor = m_codeEditor->textCursor();
	if (!cursor.hasSelection()) { return blocked(tr("Select the text to switch between white and gold.")); }
	qsizetype changed = 0;
	// Paragraph separators (U+2029) in the selection are left alone, so the
	// lines stay as they are.
	const QString toggled = toggleQuakeGoldText(cursor.selectedText(), &changed);
	if (changed == 0) { return blocked(tr("The selection has no characters with a gold counterpart.")); }
	const int anchor = cursor.anchor();
	const int position = cursor.position();
	cursor.beginEditBlock();
	cursor.insertText(toggled);
	cursor.endEditBlock();
	cursor.setPosition(anchor);
	cursor.setPosition(position, QTextCursor::KeepAnchor);
	m_codeEditor->setTextCursor(cursor);
	const int flipped = static_cast<int>(changed);
	statusBar()->showMessage(tr("Toggled gold text on %n character(s).", nullptr, flipped), 4000);
	return true;
}

} // namespace slopstudio
