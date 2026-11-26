#include "app/application_shell.h"
#include "app/code_editor.h"
#include "app/code_recovery.h"
#include "app/studio_layout.h"
#include "app/studio_theme.h"
#include "app/syntax_highlight.h"
#include "app/ui_primitives.h"
#include "core/editor_config.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QDialog>
#include <QLineEdit>
#include <QToolButton>
#include <QFont>
#include <QFontMetricsF>
#include <QImage>
#include <QSet>
#include <QTextLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextBlock>
#include <QTextCursor>
#include <QTimer>
#include <QThread>
#include <QTranslator>
#include <QUuid>

#include <cmath>
#include <iostream>

using namespace slopstudio;
namespace {
bool expect(bool condition, const char* message)
{
	if (!condition) { std::cerr << message << '\n'; }
	else if (qEnvironmentVariableIsSet("SLOPSTUDIO_TEST_TRACE")) { std::cerr << "PASS: " << message << std::endl; }
	return condition;
}
bool writeFile(const QString& path, const QByteArray& bytes)
{
	QFile file(path);
	return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}
QByteArray readFile(const QString& path)
{
	QFile file(path);
	return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}
bool waitFor(const std::function<bool()>& done)
{
	QElapsedTimer timer;
	timer.start();
	while (!done() && timer.elapsed() < 15000) { QCoreApplication::processEvents(); QThread::msleep(2); }
	return done();
}
class ExpandedLabels final : public QTranslator {
public:
	bool isEmpty() const override { return false; }
	QString translate(const char* context, const char* source, const char*, int) const override
	{
		if (QByteArray(context) != "CodeRecovery" && QByteArray(context) != "slopstudio::ApplicationShell") { return {}; }
		const QString text = QString::fromUtf8(source);
		return QStringLiteral("[%1%2]").arg(text, QStringLiteral(" ~").repeated(text.size() / 6));
	}
};
// What the Code readout tells a screen reader: encoding, line endings, state.
QString readoutDescription(QWidget& shell)
{
	for (auto* widget : shell.findChildren<QWidget*>()) {
		if (widget->accessibleName() == QStringLiteral("Editor encoding, line endings, and save state")) { return widget->accessibleDescription(); }
	}
	return {};
}
qint64 recordOwner(const QString& path)
{
	return QJsonDocument::fromJson(readFile(path)).object().value(QStringLiteral("ownerProcessId")).toInteger();
}
bool render(QWidget& widget, const QString& name)
{
	const QString evidence = qEnvironmentVariable("SLOPSTUDIO_TEXT_TEST_EVIDENCE");
	QImage image(widget.size(), QImage::Format_ARGB32_Premultiplied);
	image.fill(Qt::transparent);
	widget.render(&image);
	return !image.isNull() && (evidence.isEmpty() || image.save(QDir(evidence).filePath(name)));
}
// Rejects whatever modal dialog is up that a check did not expect.
void rejectModal()
{
	if (auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget())) { dialog->reject(); }
}
// Tabs as a set (Code IDE round, tabs lane): & in names, the caret and
// language readouts, Ctrl+W, Save All, Revert, Close Saved and to the Right,
// Reopen Closed File, Change Language Mode, the question before a build reads
// files from disk, and the session's carets.
bool checkTabsAsASet(const QTemporaryDir& temp)
{
	bool ok = true;
	const QDir folder(temp.filePath(QStringLiteral("tabs")));
	QDir().mkpath(folder.path());
	const QString alpha = folder.filePath(QStringLiteral("alpha.qc"));
	const QString beta = folder.filePath(QStringLiteral("beta.cfg"));
	const QString ampersand = folder.filePath(QStringLiteral("R&D.cfg"));
	const QString gamma = folder.filePath(QStringLiteral("gamma.cfg"));
	const QByteArray gammaBytes("seta gamma 1\n\tx\nseta three 3\n");
	ok &= expect(writeFile(alpha, "void() alpha =\n{\n};\n") && writeFile(beta, "seta beta 1\n") && writeFile(ampersand, "seta rd 1\n")
		&& writeFile(gamma, gammaBytes), "write the tab fixtures");
	{
		StudioSettings settings;
		settings.setRestoreSession(true);
		settings.sync();
	}
	const auto tabFor = [](QTabBar* tabs, const QString& path) {
		for (int index = 0; index < tabs->count(); ++index) {
			if (tabs->tabToolTip(index).section(QLatin1Char('\n'), 0, 0) == QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath())) { return index; }
		}
		return -1;
	};
	QTimer answer;
	{
		ApplicationShell shell;
		shell.findChild<QTimer*>(QStringLiteral("codeRecoveryTimer"))->stop();
		shell.resize(1440, 1000);
		shell.show();
		shell.beginSession(false);
		auto* editor = shell.findChild<QPlainTextEdit*>(QStringLiteral("codeEditor"));
		auto* tabs = shell.findChild<QTabBar*>(QStringLiteral("codeTabs"));
		auto* caret = shell.findChild<QToolButton*>(QStringLiteral("codeCaretReadout"));
		auto* language = shell.findChild<QToolButton*>(QStringLiteral("codeLanguageReadout"));
		auto* input = shell.findChild<QLineEdit*>(QStringLiteral("buildPipelineInput"));
		const auto action = [&shell](const char* id) { return shell.findChild<QAction*>(QString::fromLatin1(id)); };
		for (const char* id : {"code.saveAll", "code.closeAll", "code.closeSaved", "code.closeToRight", "code.reopenClosed", "code.revert",
				 "code.changeLanguage", "code.toggleComment", "code.closeFile", "code.new", "package.close", "build.runPipeline"}) {
			if (!action(id)) { std::cerr << "missing command " << id << '\n'; return false; }
		}
		if (!editor || !tabs || !caret || !language || !input) { return expect(false, "the Code page has its tabs, editor, readouts and build input"); }
		for (const QString& path : {alpha, beta, ampersand, gamma}) { shell.openPathFromCommandLine(path); }
		ok &= expect(tabs->count() == 4 && tabFor(tabs, gamma) == tabs->currentIndex(), "four files open in four tabs, the last in front");
		const int rd = tabFor(tabs, ampersand);
		ok &= expect(rd >= 0 && tabs->tabText(rd) == QStringLiteral("R&&D.cfg") && tabs->accessibleTabName(rd) == QStringLiteral("R&D.cfg"),
			"an & in a file name shows in its tab rather than becoming a mnemonic, and is read as it is");

		QTextCursor line(editor->document()->findBlockByNumber(1));
		line.movePosition(QTextCursor::EndOfBlock);
		editor->setTextCursor(line);
		ok &= expect(!caret->isHidden() && caret->text() == QStringLiteral("Ln 2, Col 6") && caret->accessibleName() == QStringLiteral("Line 2, column 6"),
			"the caret readout gives the line and column, a tab counting to the next stop");
		line.movePosition(QTextCursor::StartOfBlock, QTextCursor::KeepAnchor);
		editor->setTextCursor(line);
		ok &= expect(caret->text() == QStringLiteral("Ln 2, Col 1 (2 selected)") && caret->accessibleName().startsWith(QStringLiteral("Line 2, column 1, 2 character")),
			"the caret readout counts the selection, for a screen reader too");
		ok &= expect(!language->isHidden() && language->text() == QStringLiteral("Console Config") && language->accessibleName().contains(QStringLiteral("Console Config")),
			"the language readout names the file's language");
		ok &= expect(action("code.closeFile")->shortcuts().contains(QKeySequence(QStringLiteral("Ctrl+W")))
			&& action("package.close")->shortcutContext() != Qt::WindowShortcut,
			"Ctrl+W closes the Code tab on Code, and Close Package takes it only on Packages");

		// Save All writes every edited file and leaves the user on their tab.
		tabs->setCurrentIndex(tabFor(tabs, alpha));
		editor->moveCursor(QTextCursor::End);
		editor->insertPlainText(QStringLiteral("// a\n"));
		tabs->setCurrentIndex(tabFor(tabs, beta));
		editor->moveCursor(QTextCursor::End);
		editor->insertPlainText(QStringLiteral("// b\n"));
		tabs->setCurrentIndex(tabFor(tabs, gamma));
		ok &= expect(action("code.saveAll")->isEnabled(), "Save All is offered while files have unsaved changes");
		action("code.saveAll")->trigger();
		ok &= expect(readFile(alpha).endsWith("// a\n") && readFile(beta).endsWith("// b\n") && tabs->currentIndex() == tabFor(tabs, gamma)
			&& !action("code.saveAll")->isEnabled(), "Save All writes every edited file without leaving the tab in front");

		// Revert File asks, then shows the file as last saved.
		editor->moveCursor(QTextCursor::End);
		editor->insertPlainText(QStringLiteral("seta reverted 1\n"));
		bool reverted = false;
		QObject::connect(&answer, &QTimer::timeout, &shell, [&]() {
			auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
			if (!box) { return; }
			for (QAbstractButton* button : box->buttons()) {
				if (button->text() == QStringLiteral("Revert")) { reverted = true; button->click(); return; }
			}
			box->reject();
		});
		answer.start(5);
		action("code.revert")->trigger();
		answer.stop();
		QObject::disconnect(&answer, nullptr, &shell, nullptr);
		ok &= expect(reverted && editor->toPlainText() == QString::fromUtf8(gammaBytes) && !editor->document()->isModified(), "Revert File discards the unsaved changes after asking");

		// Close Saved keeps only the file with unsaved changes; Reopen Closed
		// File brings the last one closed back at its caret.
		tabs->setCurrentIndex(tabFor(tabs, alpha));
		editor->setTextCursor(QTextCursor(editor->document()->findBlockByNumber(1)));
		const int placed = editor->textCursor().position();
		tabs->setCurrentIndex(tabFor(tabs, beta));
		editor->insertPlainText(QStringLiteral("// dirty\n"));
		action("code.closeSaved")->trigger();
		ok &= expect(tabs->count() == 1 && tabFor(tabs, beta) == 0 && action("code.reopenClosed")->isEnabled(), "Close Saved closes the files without unsaved changes");
		action("code.reopenClosed")->trigger();
		ok &= expect(tabFor(tabs, alpha) >= 0 && tabs->currentIndex() == tabFor(tabs, alpha) && editor->textCursor().position() == placed && placed > 0,
			"Reopen Closed File brings the last closed file back at its caret");
		action("code.reopenClosed")->trigger();
		ok &= expect(tabs->currentIndex() == tabFor(tabs, ampersand) && tabs->count() == 3, "Reopen Closed File steps back through the closed files");

		// Close to the Right asks once about the files it would lose.
		editor->insertPlainText(QStringLiteral("// rd\n"));
		tabs->setCurrentIndex(tabFor(tabs, alpha));
		editor->insertPlainText(QStringLiteral("// alpha\n"));
		tabs->setCurrentIndex(tabFor(tabs, beta));
		const QByteArray alphaBefore = readFile(alpha);
		bool listedTwo = false;
		QObject::connect(&answer, &QTimer::timeout, &shell, [&]() {
			auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
			if (box && box->objectName() == QStringLiteral("codeUnsavedFiles")) {
				listedTwo = box->text().startsWith(QStringLiteral("2 ")) && box->informativeText().contains(QDir::toNativeSeparators(alpha));
				box->button(QMessageBox::Discard)->click();
			} else { rejectModal(); }
		});
		answer.start(5);
		action("code.closeToRight")->trigger();
		answer.stop();
		QObject::disconnect(&answer, nullptr, &shell, nullptr);
		ok &= expect(listedTwo && tabs->count() == 1 && tabFor(tabs, beta) == 0 && readFile(alpha) == alphaBefore,
			"Close to the Right asks once about two unsaved files, and Discard All closes them unwritten");

		// An untitled document read as QuakeC: highlighting, readout, comments.
		action("code.new")->trigger();
		editor->insertPlainText(QStringLiteral("void() main =\n{\n};\n"));
		bool chosen = false;
		QObject::connect(&answer, &QTimer::timeout, &shell, [&]() {
			auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
			if (!dialog || dialog->objectName() != QStringLiteral("codeLanguageDialog")) { rejectModal(); return; }
			auto* filter = dialog->findChild<QLineEdit*>(QStringLiteral("codeLanguageFilter"));
			auto* list = dialog->findChild<QListWidget*>(QStringLiteral("codeLanguageList"));
			if (!filter || !list) { dialog->reject(); return; }
			filter->setText(QStringLiteral("QuakeC"));
			chosen = list->currentItem() && list->currentItem()->data(Qt::UserRole).toString() == QStringLiteral("quakec");
			dialog->accept();
		});
		answer.start(5);
		action("code.changeLanguage")->trigger();
		answer.stop();
		QObject::disconnect(&answer, nullptr, &shell, nullptr);
		ok &= expect(chosen && language->text() == QStringLiteral("QuakeC") && language->accessibleName().contains(QStringLiteral("chosen")),
			"Change Language Mode filters the languages and reads an untitled document as QuakeC");
		editor->setTextCursor(QTextCursor(editor->document()->firstBlock()));
		action("code.toggleComment")->trigger();
		ok &= expect(editor->document()->firstBlock().text().startsWith(QStringLiteral("// ")), "Toggle Line Comment uses the chosen language's comment");

		// The build reads files from disk: unsaved ones are asked about first.
		tabs->setCurrentIndex(tabFor(tabs, beta));
		input->setText(folder.filePath(QStringLiteral("missing.map")));
		bool askedBuild = false;
		QObject::connect(&answer, &QTimer::timeout, &shell, [&]() {
			auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
			if (box && box->objectName() == QStringLiteral("codeBuildUnsavedFiles")) {
				askedBuild = box->informativeText() == QDir::toNativeSeparators(beta) && box->findChild<QPushButton*>(QStringLiteral("buildSavedCodeFiles"));
				box->button(QMessageBox::Cancel)->click();
			} else { rejectModal(); }
		});
		answer.start(5);
		action("build.runPipeline")->trigger();
		answer.stop();
		QObject::disconnect(&answer, nullptr, &shell, nullptr);
		ok &= expect(askedBuild && action("build.runPipeline")->isEnabled() && editor->document()->isModified() && !readFile(beta).contains("// dirty"),
			"Run Pipeline names the unsaved file under its input's folder, and Cancel starts nothing");
		QObject::connect(&answer, &QTimer::timeout, &shell, [&]() {
			auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
			if (auto* save = box ? box->findChild<QPushButton*>(QStringLiteral("saveCodeTabsAndBuild")) : nullptr) { save->click(); } else { rejectModal(); }
		});
		answer.start(5);
		action("build.runPipeline")->trigger();
		ok &= expect(readFile(beta).contains("// dirty") && !editor->document()->isModified(), "Save All and Build writes the files before the pipeline starts");
		ok &= expect(waitFor([&]() { return action("build.runPipeline")->isEnabled(); }), "the pipeline run on the missing input ends");
		answer.stop();
		QObject::disconnect(&answer, nullptr, &shell, nullptr);

		// The session keeps each tab's caret, written after a tab change, not
		// on every caret move.
		QTextCursor kept(editor->document()->firstBlock());
		kept.setPosition(3);
		editor->setTextCursor(kept);
		shell.openPathFromCommandLine(alpha);
		const auto betaView = [&beta]() {
			for (const StudioSession::CodeView& view : StudioSettings().lastSession().codeViews) {
				if (QFileInfo(view.path) == QFileInfo(beta)) { return view.position; }
			}
			return -1;
		};
		ok &= expect(waitFor([&]() { return betaView() == 3; }), "a tab change writes each tab's caret into the session");
		// The tab change's own write comes a moment after it; once it is in,
		// caret moves alone write nothing.
		QElapsedTimer idle;
		idle.start();
		while (idle.elapsed() < 2500) { QCoreApplication::processEvents(); QThread::msleep(5); }
		const auto recorded = StudioSettings().lastSession().codeViews;
		editor->moveCursor(QTextCursor::End);
		idle.restart();
		while (idle.elapsed() < 2500) { QCoreApplication::processEvents(); QThread::msleep(5); }
		ok &= expect(StudioSettings().lastSession().codeViews == recorded, "moving the caret alone does not write the session again");
		QObject::connect(&answer, &QTimer::timeout, &shell, [&]() {
			if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()); box && box->button(QMessageBox::Discard)) {
				box->button(QMessageBox::Discard)->click();
			} else { rejectModal(); }
		});
		answer.start(5);
		ok &= expect(shell.close(), "the studio closes once the untitled document is discarded");
		answer.stop();
		QObject::disconnect(&answer, nullptr, &shell, nullptr);
	}
	{
		// The next start reopens the files at their carets, the one in front
		// in front.
		ApplicationShell restored;
		restored.findChild<QTimer*>(QStringLiteral("codeRecoveryTimer"))->stop();
		restored.resize(1440, 1000);
		restored.show();
		restored.beginSession(true);
		auto* editor = restored.findChild<QPlainTextEdit*>(QStringLiteral("codeEditor"));
		auto* tabs = restored.findChild<QTabBar*>(QStringLiteral("codeTabs"));
		if (!editor || !tabs) { return expect(false, "the restored studio has its Code page"); }
		ok &= expect(tabs->count() == 2 && tabs->currentIndex() == tabFor(tabs, alpha) && editor->document()->toPlainText().startsWith(QStringLiteral("void() alpha")),
			"the session reopens its files with the one that was in front in front");
		tabs->setCurrentIndex(tabFor(tabs, beta));
		ok &= expect(editor->textCursor().position() == 3, "a reopened tab comes back at its caret");
		restored.close();
	}
	return ok;
}

// Code IDE round 2 (editor lane): a file's .editorconfig on the Code page (the
// indentation and tab width, the status tooltip, the save-time fixes as one
// undo step, end_of_line and charset for a draft and a new empty file, and a
// saved .editorconfig reaching the open files), and Quake gold text in an
// 8-bit file (the gold format, a box over a C1 character, the hover note).
bool checkEditorConfigAndGoldText(const QTemporaryDir& temp)
{
	bool ok = true;
	const QDir folder(temp.filePath(QStringLiteral("editorconfig")));
	QDir().mkpath(folder.path());
	const QString config = folder.filePath(QStringLiteral(".editorconfig"));
	ok &= expect(writeFile(config, "root = true\n[*.qc]\nindent_style = space\nindent_size = 3\ntab_width = 6\ntrim_trailing_whitespace = true\n"
		"insert_final_newline = true\n[*.cfg]\nend_of_line = crlf\ncharset = utf-8-bom\n"), "write the .editorconfig fixture");
	const QString script = folder.filePath(QStringLiteral("trim.qc"));
	const QString gold = folder.filePath(QStringLiteral("gold.qc"));
	const QString utf8 = folder.filePath(QStringLiteral("utf8.qc"));
	const QString empty = folder.filePath(QStringLiteral("empty.cfg"));
	ok &= expect(writeFile(script, "void() a =\n{\n\tx;\n};") && writeFile(gold, "centerprint(\"\xc1\x85!\");\n") && writeFile(utf8, "// \xc3\x81\n")
		&& writeFile(empty, QByteArray()), "write the Code fixtures");
	ApplicationShell shell;
	shell.findChild<QTimer*>(QStringLiteral("codeRecoveryTimer"))->stop();
	shell.resize(1440, 1000);
	shell.show();
	auto* editor = dynamic_cast<StudioCodeEditor*>(shell.findChild<QPlainTextEdit*>(QStringLiteral("codeEditor")));
	auto* save = shell.findChild<QAction*>(QStringLiteral("code.save"));
	auto* create = shell.findChild<QAction*>(QStringLiteral("code.new"));
	if (!editor || !save || !create) { return expect(false, "the Code page has its editor and Save"); }
	QTimer answer;
	QObject::connect(&answer, &QTimer::timeout, &shell, [&]() { rejectModal(); });
	answer.start(20);

	// The indentation, the tab width and the status tooltip follow the file.
	shell.openPathFromCommandLine(script);
	QTextDocument* scriptDocument = editor->document();
	const qreal space = QFontMetricsF(editor->font()).horizontalAdvance(QLatin1Char(' '));
	ok &= expect(editor->indentUnit() == QStringLiteral("   ") && editor->tabWidth() == 6 && std::abs(editor->tabStopDistance() - 6 * space) < 0.5,
		"the .editorconfig's indent_size and tab_width set the indentation and the tab stops");
	ok &= expect(readoutDescription(shell).contains(QStringLiteral("EditorConfig")) && readoutDescription(shell).contains(QDir::toNativeSeparators(config))
		&& readoutDescription(shell).contains(QStringLiteral("tab width 6")), "the status tooltip says which .editorconfig applies and what it sets");

	// Save trims trailing whitespace and adds the final newline, as one undo step.
	QTextCursor end(editor->document()->firstBlock());
	end.movePosition(QTextCursor::EndOfBlock);
	editor->setTextCursor(end);
	editor->insertPlainText(QStringLiteral("   "));
	save->trigger();
	ok &= expect(readFile(script) == "void() a =\n{\n\tx;\n};\n" && !editor->document()->isModified(), "Save trims trailing whitespace and adds the final newline");
	editor->undo();
	ok &= expect(editor->toPlainText() == QStringLiteral("void() a =   \n{\n\tx;\n};") && editor->document()->isModified(), "the save-time fixes undo in one step");
	editor->redo();
	ok &= expect(!editor->document()->isModified(), "redo returns to the saved text");

	// A draft saved as a .cfg, and a new empty .cfg, take end_of_line and charset.
	create->trigger();
	editor->insertPlainText(QStringLiteral("seta a 1\nseta b 2"));
	QString error;
	ok &= expect(shell.saveCodeDocumentAs(inspectTextWriteTarget(folder.filePath(QStringLiteral("new.cfg"))), &error)
		&& readFile(folder.filePath(QStringLiteral("new.cfg"))) == QByteArray("\xEF\xBB\xBF" "seta a 1\r\nseta b 2"), "a draft's Save As takes end_of_line and charset");
	shell.openPathFromCommandLine(empty);
	editor->insertPlainText(QStringLiteral("a\nb"));
	save->trigger();
	ok &= expect(readFile(empty) == QByteArray("\xEF\xBB\xBF" "a\r\nb"), "a new empty file's first save takes end_of_line and charset");

	// Saving the .editorconfig reaches the files open in other tabs.
	shell.openPathFromCommandLine(config);
	const QTextCursor size = editor->document()->find(QStringLiteral("indent_size = 3"));
	if (!size.isNull()) {
		QTextCursor change(size);
		change.insertText(QStringLiteral("indent_size = 5"));
	}
	save->trigger();
	ok &= expect(waitFor([&]() { return codeDocumentEditorConfig(scriptDocument).indentSize == 5; }), "a saved .editorconfig is read again for the open files");

	// Quake gold text in an 8-bit file.
	shell.openPathFromCommandLine(gold);
	QTextDocument* goldDocument = editor->document();
	const int line = goldDocument->firstBlock().position();
	ok &= expect(codeDocumentIsEightBit(goldDocument) && editor->toPlainText().startsWith(QStringLiteral("centerprint(\"Á\u0085!\");")),
		"the gold-text file opens as 8-bit text");
	const auto formatAt = [goldDocument](int column) {
		for (const QTextLayout::FormatRange& range : goldDocument->firstBlock().layout()->formats()) {
			if (column >= range.start && column < range.start + range.length) { return range.format; }
		}
		return QTextCharFormat();
	};
	bool goldColour = false;
	for (const bool light : {false, true}) {
		for (const bool contrast : {false, true}) {
			goldColour = goldColour || formatAt(13).foreground().color() == studioSyntaxTheme(light, contrast).goldText;
		}
	}
	ok &= expect(goldColour && formatAt(13).background().style() != Qt::NoBrush && formatAt(12).foreground().color() != formatAt(13).foreground().color(),
		"a gold character has the theme's gold format");
	ok &= expect(formatAt(14).fontLetterSpacingType() == QFont::PercentageSpacing && formatAt(14).fontLetterSpacing() > 100.0,
		"a C1 character is given room for its box");
	QCoreApplication::processEvents();
	const auto marks = editor->controlCharacterMarks();
	const bool marked = marks.size() == 1 && marks.first().second == line + 14 && marks.first().first.width() >= qRound(1.6 * QFontMetricsF(editor->font()).horizontalAdvance(QLatin1Char(' ')));
	ok &= expect(marked, "the C1 character 0x85 has a box in view, twice a character wide");
	if (marked) {
		const QImage view = editor->viewport()->grab().toImage();
		QSet<QRgb> colours;
		const QRect box = marks.first().first.intersected(view.rect());
		for (int y = box.top(); y <= box.bottom(); ++y) {
			for (int x = box.left(); x <= box.right(); ++x) { colours.insert(view.pixel(x, y)); }
		}
		ok &= expect(colours.size() > 2, "the box over the C1 character is drawn, with its code");
	}
	ok &= expect(editor->characterNote(line + 13) == QStringLiteral("Gold 'A' (0xC1)") && editor->characterNote(line + 14).contains(QStringLiteral("0x85"))
		&& editor->characterNote(line + 15).isEmpty(), "the gold and C1 characters say what they are");
	QTextCursor goldCaret(goldDocument);
	goldCaret.setPosition(line + 13);
	const QPoint over = editor->cursorRect(goldCaret).center() + QPoint(2, 0);
	editor->requestQuickInfoAt(over, editor->viewport()->mapToGlobal(over));
	ok &= expect(editor->hoverProblem().contains(QStringLiteral("Gold 'A' (0xC1)")), "hovering a gold character says what it is");
	editor->dismissQuickInfoHint();
	shell.openPathFromCommandLine(utf8);
	ok &= expect(!codeDocumentIsEightBit(editor->document()) && editor->characterNote(editor->document()->firstBlock().position() + 3).isEmpty(),
		"a UTF-8 file's A with an acute accent is a letter, not gold");
	answer.stop();
	QObject::disconnect(&answer, nullptr, &shell, nullptr);
	QObject::connect(&answer, &QTimer::timeout, &shell, [&]() {
		if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()); box && box->button(QMessageBox::Discard)) {
			box->button(QMessageBox::Discard)->click();
		} else { rejectModal(); }
	});
	answer.start(5);
	ok &= expect(shell.close(), "the studio closes after the .editorconfig checks");
	answer.stop();
	return ok;
}
} // namespace

int main(int argc, char** argv)
{
	// Only direct widget/service calls: no input injection or OS screen capture.
	qputenv("QT_QPA_PLATFORM", "offscreen");
	QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
	QApplication app(argc, argv);
#ifdef Q_OS_WIN
	app.setFont(QFont(QStringLiteral("Segoe UI"), 10));
#endif
	QTemporaryDir temp;
	if (!temp.isValid()) { return 1; }
	StudioSettings::setOverrideFilePath(temp.filePath(QStringLiteral("settings.ini")));
	applyStudioTheme(app, studioThemeTokens(StudioTheme::Dark, UiDensity::Standard, 100));
	bool ok = true;
	{
		ApplicationShell shell;
		shell.findChild<QTimer*>(QStringLiteral("codeRecoveryTimer"))->stop();
		auto* editor = shell.findChild<QPlainTextEdit*>(QStringLiteral("codeEditor"));
		auto* tabs = shell.findChild<QTabBar*>(QStringLiteral("codeTabs"));
		auto* save = shell.findChild<QAction*>(QStringLiteral("code.save"));
		auto* saveAs = shell.findChild<QAction*>(QStringLiteral("code.saveAs"));
		auto* create = shell.findChild<QAction*>(QStringLiteral("code.new"));
		auto* close = shell.findChild<QAction*>(QStringLiteral("code.closeFile"));
		if (!editor || !tabs || !save || !saveAs || !create || !close) { return 1; }
		create->trigger();
		QTextDocument* first = editor->document();
		ok &= expect(tabs->count() == 1 && !editor->isReadOnly() && save->isEnabled() && saveAs->isEnabled(), "an empty draft is writable and can be saved without a project");
		editor->insertPlainText(QStringLiteral("first\n雪"));
		const QString previousDirectory = QDir::currentPath();
		writeFile(temp.filePath(QStringLiteral("unrelated.qc")), "void() unrelated_symbol = {};\n");
		QDir::setCurrent(temp.path());
		const auto names = dynamic_cast<StudioCodeEditor*>(editor)->completionsFor(QStringLiteral("fir"));
		QDir::setCurrent(previousDirectory);
		ok &= expect(names.contains(QStringLiteral("first")) && !names.contains(QStringLiteral("unrelated_symbol")), "draft completions must not index the working directory without a project");
		create->trigger();
		QTextDocument* second = editor->document();
		editor->insertPlainText(QStringLiteral("second"));
		ok &= expect(first != second && tabs->count() == 2 && tabs->tabText(0) != tabs->tabText(1), "draft tabs have distinct identities and names");
		shell.checkpointCodeDocuments();
		ok &= expect(waitFor([&]() { return listTextRecoveries(textRecoveryDirectory()).records.size() == 2; }), "both unsaved drafts receive independent recovery copies");
		tabs->setCurrentIndex(0);
		ok &= expect(editor->document() == first && editor->toPlainText() == QStringLiteral("first\n雪"), "switching draft tabs retains separate buffers");
		QTimer answer;
		bool pickerSeen = false;
		QObject::connect(&answer, &QTimer::timeout, &shell, [&]() {
			if (auto* picker = qobject_cast<QFileDialog*>(QApplication::activeModalWidget())) { pickerSeen = true; picker->reject(); }
		});
		answer.start(5);
		save->trigger();
		answer.stop();
		ok &= expect(pickerSeen && first->isModified() && tabs->count() == 2, "cancelling the first Save retains the unsaved draft");
		QObject::disconnect(&answer, nullptr, &shell, nullptr);
		const QString targetPath = temp.filePath(QStringLiteral("draft.qc"));
		QString error;
		const int caret = editor->textCursor().position();
		ok &= expect(shell.saveCodeDocumentAs(inspectTextWriteTarget(targetPath), &error)
			&& readFile(targetPath) == QStringLiteral("first\n雪").toUtf8() && editor->document() == first
			&& !first->isModified() && editor->textCursor().position() == caret, "Save As adopts the path without replacing the document or cursor");
		ok &= expect(tabs->tabText(0) == QStringLiteral("draft.qc") && tabs->tabButton(0, QTabBar::RightSide)->accessibleName().contains(QStringLiteral("draft.qc")), "Save As refreshes tab and close-button accessible names");
		ok &= expect(waitFor([&]() { return listTextRecoveries(textRecoveryDirectory()).records.size() == 1; }), "Save As retires only the saved document's recovery copy");
		editor->undo();
		ok &= expect(first->isModified() && editor->toPlainText().isEmpty(), "Save As preserves undo history");
		editor->redo();
		ok &= expect(!first->isModified(), "redo to the saved contents restores the clean state");
		tabs->setCurrentIndex(1);
		const auto stale = inspectTextWriteTarget(targetPath);
		ok &= expect(writeFile(targetPath, "external") && !shell.saveCodeDocumentAs(stale, &error)
			&& second->isModified() && readFile(targetPath) == "external", "a destination changed after review must keep both buffers and the disk file");
		bool sawOverwriteReview = false;
		QObject::connect(&answer, &QTimer::timeout, &shell, [&]() {
			if (auto* picker = qobject_cast<QFileDialog*>(QApplication::activeModalWidget())) {
				picker->selectFile(targetPath);
				QMetaObject::invokeMethod(picker, "accept", Qt::DirectConnection);
			} else if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
				if (auto* replace = box->findChild<QPushButton*>(QStringLiteral("replaceCodeDestination"))) {
					sawOverwriteReview = box->defaultButton() == box->button(QMessageBox::Cancel);
					writeFile(targetPath, "changed during Save As review");
					replace->click();
				} else { box->accept(); }
			}
		});
		answer.start(5);
		saveAs->trigger();
		answer.stop();
		QObject::disconnect(&answer, nullptr, &shell, nullptr);
		ok &= expect(sawOverwriteReview && second->isModified() && tabs->count() == 2
			&& readFile(targetPath) == "changed during Save As review", "Save As defaults to Cancel and rejects a destination changed during its actual overwrite dialog");
		ok &= expect(shell.saveCodeDocumentAs(inspectTextWriteTarget(targetPath), &error)
			&& tabs->count() == 1 && editor->document() == second && readFile(targetPath) == "second", "replacing a clean destination tab retains the saving tab's undo history");
		editor->insertPlainText(QStringLiteral(" modified"));
		create->trigger();
		QTextDocument* third = editor->document();
		editor->insertPlainText(QStringLiteral("third"));
		ok &= expect(!shell.saveCodeDocumentAs(inspectTextWriteTarget(targetPath), &error)
			&& readFile(targetPath) == "second" && tabs->count() == 2, "Save As refuses a destination with another tab's unsaved edits");
		QObject::connect(&answer, &QTimer::timeout, &shell, [&]() {
			if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) { box->button(QMessageBox::Cancel)->click(); }
		});
		answer.start(5);
		close->trigger();
		answer.stop();
		ok &= expect(tabs->count() == 2 && editor->document() == third && third->isModified(), "cancelling close retains the selected draft");
		QObject::disconnect(&answer, nullptr, &shell, nullptr);
		QObject::connect(&answer, &QTimer::timeout, &shell, [&]() {
			if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) { box->button(QMessageBox::Discard)->click(); }
		});
		answer.start(5);
		close->trigger();
		answer.stop();
		ok &= expect(tabs->count() == 1 && editor->document() == second, "discard closes only the intended draft");
		create->trigger();
		const QString emptyPath = temp.filePath(QStringLiteral("empty.txt"));
		ok &= expect(shell.saveCodeDocumentAs(inspectTextWriteTarget(emptyPath), &error)
			&& QFile::exists(emptyPath) && QFileInfo(emptyPath).size() == 0, "saving a clean empty draft creates a real file");
		shell.resize(1440, 1000);
		shell.show();
		create->trigger();
		editor->insertPlainText(QStringLiteral("// New script\nvoid() main =\n{\n};\n"));
		app.processEvents();
		ok &= expect(render(shell, QStringLiteral("code-draft-100.png")), "render the unsaved document workbench");
		const QString originalPath = temp.filePath(QStringLiteral("recovery.cfg"));
		const QByteArray originalBytes = QByteArray::fromHex("feff0061000d000a0062");
		ok &= expect(writeFile(originalPath, originalBytes), "write restoration fixture");
		TextRecoverySnapshot snapshot {readTextFile(originalPath), QStringLiteral("restored\n雪"), QStringLiteral("recovery.cfg")};
		snapshot.position = 5;
		snapshot.anchor = 1;
		const QString checkpoint = writeTextRecovery(snapshot, textRecoveryDirectory(), QUuid::createUuid().toString(QUuid::WithoutBraces), &error);
		ok &= expect(shell.recoverCodeDocument(checkpoint, &error) && editor->toPlainText() == snapshot.text
			&& editor->document()->isModified() && editor->textCursor().position() == 5 && editor->textCursor().anchor() == 1
			&& readFile(originalPath) == originalBytes, "restoring opens a draft with its caret and selection, leaving the source untouched");
		QByteArray recoveredBytes;
		encodeTextFile(snapshot.source, snapshot.text, &recoveredBytes);
		const QString recoveredPath = temp.filePath(QStringLiteral("recovered.cfg"));
		ok &= expect(shell.saveCodeDocumentAs(inspectTextWriteTarget(recoveredPath), &error)
			&& readFile(recoveredPath) == recoveredBytes && QFile::exists(checkpoint) && readFile(originalPath) == originalBytes,
			"recovered Save As retains encoding and the imported copy without overwriting the original");
		ExpandedLabels translator;
		app.installTranslator(&translator);
		applyStudioTheme(app, studioThemeTokens(StudioTheme::HighContrastDark, UiDensity::Standard, 200));
		dynamic_cast<StudioCodeEditor*>(editor)->setBaseFont(studioMonospaceFont());
		shell.setLayoutDirection(Qt::RightToLeft);
		shell.resize(1920, 1440);
		app.processEvents();
		ok &= expect(render(shell, QStringLiteral("code-draft-200.png")), "render expanded RTL text lifecycle at 200 percent");
		QObject::disconnect(&answer, nullptr, &shell, nullptr);
		bool recoveryBrowserSeen = false;
		QObject::connect(&answer, &QTimer::timeout, &shell, [&]() {
			auto* dialog = QApplication::activeModalWidget();
			if (!dialog || dialog->objectName() != QStringLiteral("codeRecoveryDialog")) { return; }
			auto* list = dialog->findChild<QListWidget*>(QStringLiteral("codeRecoveryList"));
			if (!list || list->count() == 0) { return; }
			list->setCurrentRow(0);
			auto* details = dialog->findChild<QPlainTextEdit*>(QStringLiteral("codeRecoveryDetails"));
			ok &= expect(dialog->layoutDirection() == Qt::RightToLeft && details && details->isReadOnly()
				&& details->focusPolicy() != Qt::NoFocus && details->toPlainText().contains(QStringLiteral("original")), "recovery details must support keyboard scrolling in RTL layouts");
			auto* restore = dialog->findChild<QPushButton*>(QStringLiteral("restoreCodeRecovery"));
			auto* discard = dialog->findChild<QPushButton*>(QStringLiteral("discardCodeRecovery"));
			recoveryBrowserSeen = restore && restore->isEnabled() && discard && !discard->isEnabled();
			ok &= expect(render(*dialog, QStringLiteral("code-recovery-200.png")), "render the recovery browser with RTL expanded labels");
			restore->click();
		});
		answer.start(5);
		const QString chosen = chooseTextRecovery(&shell, textRecoveryDirectory());
		answer.stop();
		ok &= expect(recoveryBrowserSeen && !chosen.isEmpty(), "the recovery browser restores verified copies and protects live owners from discard");
		app.removeTranslator(&translator);
		shell.checkpointCodeDocuments();
		ok &= expect(waitFor([&]() { return listTextRecoveries(textRecoveryDirectory()).records.size() >= 3; }), "checkpoint unsaved documents before testing close cancellation");
		const int countBeforeClose = static_cast<int>(listTextRecoveries(textRecoveryDirectory()).records.size());
		QObject::disconnect(&answer, nullptr, &shell, nullptr);
		// Several unsaved files are asked about once, in a list; Review Each
		// falls back to a question per file.
		int closeQuestions = 0;
		bool listed = false;
		QObject::connect(&answer, &QTimer::timeout, &shell, [&]() {
			auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
			if (!box) { return; }
			if (box->objectName() == QStringLiteral("codeUnsavedFiles")) {
				auto* each = box->findChild<QPushButton*>(QStringLiteral("reviewCodeTabsEach"));
				listed = each && box->defaultButton() == box->button(QMessageBox::SaveAll) && box->button(QMessageBox::Discard)
					&& box->informativeText().count(QLatin1Char('\n')) >= 1;
				if (each) { each->click(); }
				return;
			}
			box->button(++closeQuestions == 1 ? QMessageBox::Discard : QMessageBox::Cancel)->click();
		});
		answer.start(5);
		ok &= expect(!shell.close(), "a later Cancel must abort window closure");
		answer.stop();
		ok &= expect(listed && closeQuestions == 2, "quitting lists every unsaved file in one question, Save All first, and Review Each asks per file");
		ok &= expect(listTextRecoveries(textRecoveryDirectory()).records.size() == countBeforeClose, "window close cancellation retains recovery for previously considered documents");
		QObject::disconnect(&answer, nullptr, &shell, nullptr);
		QObject::connect(&answer, &QTimer::timeout, &shell, [&]() {
			if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) { box->button(QMessageBox::Discard)->click(); }
		});
		answer.start(5);
		ok &= expect(shell.close(), "approved discards allow the window to close");
		answer.stop();
		ok &= expect(waitFor([&]() { return listTextRecoveries(textRecoveryDirectory()).records.size() == 1; }) && QFile::exists(checkpoint), "approved closure retires owned copies and preserves the imported checkpoint");
	}
	{
		// Bytes that are valid UTF-8 by coincidence: gold "C" then gold ")" is
		// UTF-8 for "é".
		const QString gold = temp.filePath(QStringLiteral("gold.qc"));
		const QByteArray goldBytes("centerprint(\"\xc3\xa9\");\r\n");
		ok &= expect(writeFile(gold, goldBytes), "write gold-text fixture");
		// A copy no running studio owns (a crash), for a file unchanged since.
		const QString crashed = temp.filePath(QStringLiteral("crashed.qc"));
		ok &= expect(writeFile(crashed, "void() crashed =\r\n{\r\n};\r\n"), "write crash fixture");
		TextRecoverySnapshot snapshot {readTextFile(crashed), QStringLiteral("void() crashed =\n{\n\tdprint(\"back\");\n};\n"), QStringLiteral("crashed.qc")};
		snapshot.position = 20;
		snapshot.anchor = 20;
		QString error;
		const QString leftover = writeTextRecovery(snapshot, textRecoveryDirectory(), QUuid::createUuid().toString(QUuid::WithoutBraces), &error);
		auto header = QJsonDocument::fromJson(readFile(leftover)).object();
		header.insert(QStringLiteral("ownerProcessId"), 0);
		ok &= expect(!leftover.isEmpty() && writeFile(leftover, QJsonDocument(header).toJson(QJsonDocument::Compact)), "leave a crash-style recovery copy");
		ApplicationShell shell;
		shell.findChild<QTimer*>(QStringLiteral("codeRecoveryTimer"))->stop();
		auto* editor = shell.findChild<QPlainTextEdit*>(QStringLiteral("codeEditor"));
		auto* tabs = shell.findChild<QTabBar*>(QStringLiteral("codeTabs"));
		auto* save = shell.findChild<QAction*>(QStringLiteral("code.save"));
		auto* saveAs = shell.findChild<QAction*>(QStringLiteral("code.saveAs"));
		if (!editor || !tabs || !save || !saveAs) { return 1; }
		const auto recoveryNotice = [&]() -> NoticeBar* {
			for (auto* bar : shell.findChildren<NoticeBar*>()) {
				if (!bar->isHidden() && bar->text().contains(QStringLiteral("can be recovered"))) { return bar; }
			}
			return nullptr;
		};
		ok &= expect(waitFor([&]() { return recoveryNotice() != nullptr; })
			&& recoveryNotice()->findChild<QPushButton*>(QStringLiteral("noticeReviewTextRecovery")), "the start-up notice offers the unsaved text a crash left, with Review");
		ok &= expect(shell.findChild<QAction*>(QStringLiteral("code.reopenWithEncoding")) && shell.findChild<QAction*>(QStringLiteral("code.convertLineEndings"))
			&& shell.findChild<QAction*>(QStringLiteral("code.toggleGoldText")), "the encoding, line-ending and gold-text commands are registered");
		shell.openPathFromCommandLine(gold);
		const int goldTab = tabs->currentIndex();
		ok &= expect(readoutDescription(shell).contains(QStringLiteral("UTF-8")) && editor->toPlainText().contains(QStringLiteral("é")), "bytes that also read as UTF-8 open as UTF-8");
		// B21: an idle checkpoint with nothing modified relabels nothing.
		tabs->setTabText(goldTab, QStringLiteral("sentinel"));
		shell.checkpointCodeDocuments();
		ok &= expect(tabs->tabText(goldTab) == QStringLiteral("sentinel"), "an idle recovery checkpoint leaves tab labels alone");
		ok &= expect(shell.reopenCodeTabWithEncoding(goldTab, TextEncoding::Latin1) && editor->toPlainText() == QStringLiteral("centerprint(\"Ã©\");\n")
			&& readoutDescription(shell).contains(QStringLiteral("ISO-8859-1")) && !editor->isReadOnly() && tabs->tabText(goldTab) == QStringLiteral("gold.qc"),
			"Reopen with Encoding reads the same bytes as 8-bit text");
		editor->setTextCursor(editor->document()->find(QStringLiteral("Ã©"), 0, QTextDocument::FindCaseSensitively));
		ok &= expect(shell.toggleCodeGoldText() && editor->toPlainText() == QStringLiteral("centerprint(\"C)\");\n")
			&& editor->textCursor().selectedText() == QStringLiteral("C)"), "Toggle Gold Text flips the selection by 0x80 and keeps it selected");
		editor->undo();
		ok &= expect(editor->toPlainText() == QStringLiteral("centerprint(\"Ã©\");\n") && !editor->document()->isModified(), "Toggle Gold Text is one undoable edit");
		QTextCursor start(editor->document());
		editor->setTextCursor(start);
		editor->insertPlainText(QStringLiteral("ÿ"));
		save->trigger();
		ok &= expect(readFile(gold) == QByteArray("\xff") + goldBytes && !editor->document()->isModified(), "an 8-bit Save writes the file back byte for byte");
		ok &= expect(!shell.reopenCodeTabWithEncoding(goldTab, TextEncoding::Utf8) && readoutDescription(shell).contains(QStringLiteral("ISO-8859-1"))
			&& editor->toPlainText().startsWith(QStringLiteral("ÿ")), "a file that is not valid UTF-8 cannot be reopened as UTF-8 and stays as it was");
		editor->insertPlainText(QStringLiteral("x"));
		QTimer answer;
		QString answerWith = QStringLiteral("cancel");
		bool asked = false;
		QObject::connect(&answer, &QTimer::timeout, &shell, [&]() {
			auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
			if (!box || box->objectName() != QStringLiteral("codeReopenEncoding")) { return; }
			asked = box->defaultButton() == box->button(QMessageBox::Cancel);
			if (answerWith == QStringLiteral("cancel")) { box->button(QMessageBox::Cancel)->click(); }
			else if (auto* reopen = box->findChild<QPushButton*>(QStringLiteral("reopenCodeEncoding"))) { reopen->click(); }
		});
		answer.start(5);
		ok &= expect(!shell.reopenCodeTabWithEncoding(goldTab, TextEncoding::Latin1) && asked && editor->document()->isModified(), "reopening a tab with unsaved edits asks first, and Cancel keeps them");
		answerWith = QStringLiteral("reopen");
		asked = false;
		ok &= expect(shell.reopenCodeTabWithEncoding(goldTab, TextEncoding::Latin1) && asked && !editor->document()->isModified()
			&& editor->toPlainText() == QStringLiteral("ÿcenterprint(\"Ã©\");\n"), "Discard and Reopen reads the file again");
		answer.stop();
		QObject::disconnect(&answer, nullptr, &shell, nullptr);
		// Convert Line Endings: one undoable change in the saved format.
		ok &= expect(shell.convertCodeTabLineEndings(goldTab, TextLineEnding::Lf) && editor->document()->isModified()
			&& !readoutDescription(shell).contains(QStringLiteral("· CRLF")) && readoutDescription(shell).contains(QStringLiteral("· LF")), "converting line endings marks the tab modified and shows in the readout");
		editor->undo();
		ok &= expect(!editor->document()->isModified() && readoutDescription(shell).contains(QStringLiteral("· CRLF")), "Undo reverses the conversion and the tab is clean again");
		editor->redo();
		save->trigger();
		ok &= expect(readFile(gold) == QByteArray("\xff" "centerprint(\"\xc3\xa9\");\n") && !editor->document()->isModified()
			&& readoutDescription(shell).contains(QStringLiteral("ISO-8859-1")), "Save writes the converted line endings and keeps the 8-bit encoding");
		// B8: the crash leftover goes back into its unchanged file's tab.
		ok &= expect(shell.recoverCodeDocument(leftover, &error) && editor->toPlainText() == snapshot.text && editor->document()->isModified()
			&& editor->textCursor().position() == 20 && tabs->tabText(tabs->currentIndex()).startsWith(QStringLiteral("crashed.qc"))
			&& readFile(crashed) == QByteArray("void() crashed =\r\n{\r\n};\r\n"), "Recover puts the edits back into the unchanged file's own tab, unsaved");
		shell.checkpointCodeDocuments();
		ok &= expect(waitFor([&]() { return recordOwner(leftover) == QCoreApplication::applicationPid(); }), "the recovered tab adopts the crash's copy");
		editor->undo();
		ok &= expect(editor->toPlainText() == QStringLiteral("void() crashed =\n{\n};\n") && !editor->document()->isModified(), "one Undo returns to the file on disk");
		ok &= expect(waitFor([&]() { return !QFile::exists(leftover); }), "back on the disk text, the adopted copy is retired");
		// A source that changed since: a draft whose Save As starts beside it.
		const QString changed = temp.filePath(QStringLiteral("changed.qc"));
		ok &= expect(writeFile(changed, "old\n"), "write changed-source fixture");
		const QString draftCopy = writeTextRecovery(TextRecoverySnapshot {readTextFile(changed), QStringLiteral("draft text\n"), QStringLiteral("changed.qc")},
			textRecoveryDirectory(), QUuid::createUuid().toString(QUuid::WithoutBraces), &error);
		ok &= expect(writeFile(changed, "changed on disk\n") && shell.recoverCodeDocument(draftCopy, &error) && editor->toPlainText() == QStringLiteral("draft text\n")
			&& tabs->tabText(tabs->currentIndex()).contains(QStringLiteral("recovered")) && readFile(changed) == "changed on disk\n", "a source changed since recovers as a draft");
		QString suggested;
		QObject::connect(&answer, &QTimer::timeout, &shell, [&]() {
			if (auto* picker = qobject_cast<QFileDialog*>(QApplication::activeModalWidget())) { suggested = picker->selectedFiles().value(0); picker->reject(); }
		});
		answer.start(5);
		saveAs->trigger();
		answer.stop();
		ok &= expect(QFileInfo(suggested).fileName() == QStringLiteral("changed.qc") && QDir(QFileInfo(suggested).absolutePath()) == QDir(temp.path()),
			"a recovered draft's Save As starts beside its source");
	}
	ok &= checkTabsAsASet(temp);
	ok &= checkEditorConfigAndGoldText(temp);
	StudioSettings::setOverrideFilePath({});
	return ok ? 0 : 1;
}
