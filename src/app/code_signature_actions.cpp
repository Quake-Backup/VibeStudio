#include "app/application_shell.h"
#include "app/code_editor.h"
#include "app/code_language_panel.h"
#include "app/code_signature_panel.h"
#include "core/project_text_search.h"

#include <QSet>
#include <QTextBlock>
#include <QTextCursor>
#include <QTimer>

#include <algorithm>

namespace slopstudio {

QWidget* ApplicationShell::buildCodeSignaturePanel()
{
	m_codeSignature = new CodeSignaturePanel; m_codeSignature->hide();
	m_codeSignatureTimer = new QTimer(this); m_codeSignatureTimer->setSingleShot(true); m_codeSignatureTimer->setInterval(120);
	connect(m_codeSignatureTimer, &QTimer::timeout, this, [this]() { requestCodeSignatureHelp(); });
	m_codeSignature->dismissed = [this]() { retireCodeSignatureHelp(); if (m_codeEditor) { m_codeEditor->setFocus(Qt::OtherFocusReason); } };
	m_codeEditor->signatureHelpDismissed = [this]() { return retireCodeSignatureHelp(); };
	m_codeEditor->signatureHelpTyped = [this](const QString& text) {
		const auto* client = m_codeLanguagePanel ? m_codeLanguagePanel->client() : nullptr;
		const bool server = client && client->ready() && client->supportsSignatureHelp() && client->documentVersion(m_codeFilePath) > 0;
		if (server ? client->signatureTriggers(m_codeSignatureActive).contains(text)
			: text == QStringLiteral("(") || (m_codeSignatureActive && (text == QStringLiteral(",") || text == QStringLiteral(")")))) { queueCodeSignatureHelp(2, text); }
	};
	connect(m_codeEditor, &QPlainTextEdit::textChanged, this, [this]() { codeSignatureContextChanged(); });
	connect(m_codeEditor, &QPlainTextEdit::cursorPositionChanged, this, [this]() { codeSignatureContextChanged(); });
	return m_codeSignature;
}

bool ApplicationShell::retireCodeSignatureHelp()
{
	const bool shown = m_codeSignature && !m_codeSignature->isHidden();
	++m_codeSignatureToken; m_codeSignatureActive = false; m_codeSignatureRetrigger = false; m_codeSignatureBuiltIn = false;
	m_codeSignatureDocument.clear(); m_codeSignaturePath.clear();
	if (m_codeSignatureTimer) { m_codeSignatureTimer->stop(); }
	const int request = m_codeSignatureRequest; m_codeSignatureRequest = -1;
	if (request >= 0 && m_codeLanguagePanel) { m_codeLanguagePanel->client()->cancelRequest(request); }
	if (m_codeSignature) { m_codeSignature->clear(); m_codeSignature->hide(); }
	return shown;
}

void ApplicationShell::codeSignatureContextChanged()
{
	if (!m_codeSignatureActive) { return; }
	if (!hasCodeDocument() || currentMode() != StudioMode::Code || m_codeSignatureDocument != m_codeEditor->document()
		|| m_codeSignaturePath != m_codeFilePath || m_codeEditor->textCursor().hasSelection()) { retireCodeSignatureHelp(); return; }
	queueCodeSignatureHelp(3);
}

bool ApplicationShell::queueCodeSignatureHelp(int triggerKind, const QString& trigger)
{
	if (!m_codeSignature || !m_codeEditor || !hasCodeDocument() || currentMode() != StudioMode::Code || m_codeEditor->textCursor().hasSelection()) { return false; }
	// No server shares this file (or the hints on show came from the index):
	// the call's declaration from the index. A file not yet shared is
	// synchronized once on an explicit or typed request, not on caret moves.
	const auto* client = m_codeLanguagePanel ? m_codeLanguagePanel->client() : nullptr;
	const bool server = client && client->ready() && client->supportsSignatureHelp() && !m_codeFilePath.isEmpty();
	bool shared = server && client->documentVersion(m_codeFilePath) > 0;
	if (server && !shared && triggerKind != 3) { shared = m_codeLanguagePanel->synchronizeNow() && client->documentVersion(m_codeFilePath) > 0; }
	if (!shared || (triggerKind == 3 && m_codeSignatureBuiltIn)) { return showBuiltInParameterHints(triggerKind); }
	const int request = m_codeSignatureRequest; m_codeSignatureRequest = -1; ++m_codeSignatureToken;
	if (request >= 0) { m_codeLanguagePanel->client()->cancelRequest(request); }
	m_codeSignatureRetrigger = m_codeSignatureActive && !m_codeSignatureBuiltIn; m_codeSignatureActive = true; m_codeSignatureBuiltIn = false;
	m_codeSignatureDocument = m_codeEditor->document(); m_codeSignaturePath = m_codeFilePath;
	m_codeSignatureTriggerKind = triggerKind; m_codeSignatureTrigger = trigger;
	m_codeSignature->begin(m_codeLanguagePanel->client()->serverName()); m_codeSignatureTimer->stop();
	if (triggerKind == 1) { requestCodeSignatureHelp(); } else { m_codeSignatureTimer->start(); }
	return true;
}

namespace {

// The call the caret is in: the name before the innermost "(" still open
// before it, within a few lines, and how many top-level commas follow that
// "(" up to the caret. Strings and comments are skipped. False outside a call.
bool callAtCaret(const QString& text, QString* callee, int* argument)
{
	QVector<qsizetype> opens;
	QVector<int> commas;
	for (qsizetype at = 0; at < text.size(); ++at) {
		const QChar ch = text.at(at);
		if (ch == QLatin1Char('/') && at + 1 < text.size() && text.at(at + 1) == QLatin1Char('/')) {
			const qsizetype end = text.indexOf(QLatin1Char('\n'), at);
			if (end < 0) { return false; } // The caret is in a comment.
			at = end;
		} else if (ch == QLatin1Char('/') && at + 1 < text.size() && text.at(at + 1) == QLatin1Char('*')) {
			const qsizetype end = text.indexOf(QStringLiteral("*/"), at + 2);
			if (end < 0) { return false; }
			at = end + 1;
		} else if (ch == QLatin1Char('"') || ch == QLatin1Char('\'')) {
			qsizetype end = at + 1;
			while (end < text.size() && text.at(end) != ch && text.at(end) != QLatin1Char('\n')) { end += text.at(end) == QLatin1Char('\\') ? 2 : 1; }
			if (end >= text.size()) { return false; } // The caret is in a string.
			at = end;
		} else if (ch == QLatin1Char('(')) {
			opens << at; commas << 0;
		} else if (ch == QLatin1Char(')')) {
			if (!opens.isEmpty()) { opens.removeLast(); commas.removeLast(); }
		} else if (ch == QLatin1Char(',')) {
			if (!commas.isEmpty()) { ++commas.last(); }
		} else if ((ch == QLatin1Char(';') || ch == QLatin1Char('{') || ch == QLatin1Char('}'))) {
			// A statement ends: no call spans it.
			opens.clear(); commas.clear();
		}
	}
	while (!opens.isEmpty()) {
		qsizetype end = opens.last();
		while (end > 0 && text.at(end - 1).isSpace()) { --end; }
		qsizetype start = end;
		while (start > 0 && (text.at(start - 1).isLetterOrNumber() || text.at(start - 1) == QLatin1Char('_'))) { --start; }
		if (start < end && !text.at(start).isDigit()) {
			*callee = text.mid(start, end - start);
			*argument = commas.last();
			return true;
		}
		// A bracket that is not a call ("(a + b)") holds the caret: look outward.
		opens.removeLast(); commas.removeLast();
	}
	return false;
}

// The parameters of a declaration's first parenthesised list after `name`
// (C: "void f(int a, int b)") or before it (QuakeC: "void(float a) f"), as
// label ranges.
QVector<LanguageSignatureParameter> declarationParameters(const QString& label, const QString& name)
{
	QVector<LanguageSignatureParameter> parameters;
	const qsizetype named = label.indexOf(name);
	qsizetype open = named >= 0 ? label.indexOf(QLatin1Char('('), named + name.size()) : -1;
	if (open < 0) { open = label.indexOf(QLatin1Char('(')); }
	if (open < 0) { return parameters; }
	int depth = 0;
	qsizetype start = open + 1;
	for (qsizetype at = open; at < label.size(); ++at) {
		const QChar ch = label.at(at);
		if (ch == QLatin1Char('(')) { ++depth; continue; }
		if (ch != QLatin1Char(')') && !(ch == QLatin1Char(',') && depth == 1)) { continue; }
		if (ch == QLatin1Char(')') && --depth > 0) { continue; }
		qsizetype first = start, last = at;
		while (first < last && label.at(first).isSpace()) { ++first; }
		while (last > first && label.at(last - 1).isSpace()) { --last; }
		if (last > first && !(parameters.isEmpty() && ch == QLatin1Char(')') && label.mid(first, last - first) == QStringLiteral("void"))) {
			LanguageSignatureParameter parameter;
			parameter.label = label.mid(first, last - first);
			parameter.offset = int(first);
			parameter.length = int(last - first);
			parameters << parameter;
		}
		start = at + 1;
		if (ch == QLatin1Char(')')) { break; }
	}
	return parameters;
}

} // namespace

bool ApplicationShell::showBuiltInParameterHints(int triggerKind)
{
	// Up to 32 lines before the caret are enough for any call in these languages.
	const QTextCursor caret = m_codeEditor->textCursor();
	QTextBlock block = caret.block();
	QString text = block.text().left(caret.positionInBlock());
	for (int lines = 0; lines < 32 && block.previous().isValid() && text.size() < 8192; ++lines) {
		block = block.previous();
		text.prepend(block.text() + QLatin1Char('\n'));
	}
	QString callee;
	int argument = 0;
	const auto unavailable = [this, triggerKind](const QString& reason) {
		retireCodeSignatureHelp();
		if (triggerKind == 1) { m_codeSignature->clear(reason); m_codeSignature->show(); }
		return false;
	};
	if (!callAtCaret(text, &callee, &argument)) { return unavailable(tr("Put the caret inside a call's parentheses for its parameter hints.")); }
	ensureDefinitionIndex();
	LanguageSignatureHelp help;
	help.filePath = m_codeFilePath;
	QSet<QString> seen;
	for (const CodeSymbol& symbol : codeDefinitionsOf(callee)) {
		if (help.signatures.size() >= 8) { break; }
		if (!symbol.signature.contains(QLatin1Char('(')) || seen.contains(symbol.signature)) { continue; }
		seen.insert(symbol.signature);
		LanguageSignatureInformation signature;
		signature.label = symbol.signature.left(2000);
		signature.parameters = declarationParameters(signature.label, callee);
		signature.activeParameter = signature.parameters.isEmpty() ? -1 : std::min(argument, int(signature.parameters.size()) - 1);
		if (!symbol.documentation.isEmpty()) { signature.documentation = {QStringLiteral("plaintext"), symbol.documentation.left(4000), {}}; }
		help.signatures << signature;
	}
	if (help.signatures.isEmpty()) { return unavailable(tr("No parameter list for %1 in this file or the project index.").arg(callee)); }
	help.activeSignature = 0;
	// A new call (or the first request) starts at the best-ranked overload;
	// moving within the same call keeps the user's choice.
	if (m_codeSignatureActive && m_codeSignatureBuiltIn && m_codeSignature->report().signatures.size() == help.signatures.size()
		&& m_codeSignature->report().activeSignature >= 0 && m_codeSignature->report().signatures.value(0).label == help.signatures.value(0).label) {
		help.activeSignature = m_codeSignature->report().activeSignature;
	}
	const int request = m_codeSignatureRequest; m_codeSignatureRequest = -1; ++m_codeSignatureToken;
	if (request >= 0 && m_codeLanguagePanel) { m_codeLanguagePanel->client()->cancelRequest(request); }
	m_codeSignatureTimer->stop();
	m_codeSignatureActive = true; m_codeSignatureBuiltIn = true;
	m_codeSignatureDocument = m_codeEditor->document(); m_codeSignaturePath = m_codeFilePath;
	m_codeSignature->finish(help, tr("Project index"));
	return true;
}

void ApplicationShell::requestCodeSignatureHelp()
{
	if (!m_codeSignatureActive || !m_codeLanguagePanel || !m_codeLanguagePanel->client()->ready()
		|| !m_codeLanguagePanel->synchronizeNow() || m_codeLanguagePanel->client()->documentVersion(m_codeFilePath) == 0) { retireCodeSignatureHelp(); return; }
	const auto document = m_codeSignatureDocument;
	if (!document || document != m_codeEditor->document() || m_codeSignaturePath != m_codeFilePath || m_codeEditor->textCursor().hasSelection()) { retireCodeSignatureHelp(); return; }
	const int revision = document->revision(), caret = m_codeEditor->textCursor().position();
	const auto cursor = m_codeEditor->textCursor(); const QString path = m_codeFilePath, provider = m_codeLanguagePanel->client()->serverName();
	const quint64 token = m_codeSignatureToken, epoch = m_codeLanguageEpoch; const bool explicitRequest = m_codeSignatureTriggerKind == 1;
	m_codeSignatureRequest = m_codeLanguagePanel->client()->signatureHelp(path, cursor.blockNumber(), cursor.positionInBlock(),
		m_codeSignatureTriggerKind, m_codeSignatureTrigger, m_codeSignatureRetrigger, m_codeSignature->report(),
		[this, document, revision, caret, path, provider, token, epoch, explicitRequest](const LanguageSignatureHelp& result) {
			if (token != m_codeSignatureToken || !m_codeSignatureActive) { return; }
			m_codeSignatureRequest = -1;
			if (!document || document != m_codeEditor->document() || path != m_codeFilePath || document->revision() != revision
				|| m_codeEditor->textCursor().position() != caret || m_codeEditor->textCursor().hasSelection() || m_codeLanguageEpoch != epoch
				|| currentMode() != StudioMode::Code || !m_codeLanguagePanel->client()->ready() || m_codeLanguagePanel->client()->documentVersion(path) != result.version
				|| (result.error.isEmpty() && assetTextSnapshotHash(document->toRawText().replace(QChar(0x2029), QLatin1Char('\n'))) != result.sourceSha256)) { retireCodeSignatureHelp(); return; }
			if (result.error.isEmpty() && result.signatures.isEmpty() && !result.limited && result.skipped == 0 && !explicitRequest) { retireCodeSignatureHelp(); return; }
			m_codeSignature->finish(result, provider); m_codeSignatureActive = result.error.isEmpty() && !result.signatures.isEmpty();
		});
	if (m_codeSignatureRequest < 0) {
		m_codeSignatureActive = false; m_codeSignature->clear(tr("Parameter hints could not start for this document. Request them after reconnecting.")); m_codeSignature->show();
	}
}

} // namespace slopstudio
