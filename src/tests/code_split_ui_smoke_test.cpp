// The Code page's split view (Code IDE round 2, tabs lane): Split Editor Right
// shows a file in a second editor group over the same document, so edits,
// undo and the unsaved state are shared while each view keeps its caret; the
// active group follows clicks and the focus, and commands (save, find, toggle
// comment, go to line, zoom, folding, revert) act on it; closing the last tab
// of a group closes the group, and only a file's last view asks about unsaved
// edits; Move to Other Group and Join Groups; the session reopens both groups;
// right-to-left layouts mirror the groups, and 200% text keeps the tabs over
// their editors.

#include "app/application_shell.h"
#include "app/code_editor.h"
#include "app/studio_theme.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFont>
#include <QImage>
#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QSplitter>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextCursor>
#include <QThread>
#include <QTimer>
#include <QToolButton>

#include <cmath>
#include <iostream>

using namespace slopstudio;

namespace {

bool expect(bool condition, const char* message)
{
	if (!condition) {
		std::cerr << "FAIL: " << message << '\n';
	} else if (qEnvironmentVariableIsSet("SLOPSTUDIO_TEST_TRACE")) {
		std::cerr << "PASS: " << message << std::endl;
	}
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

bool waitFor(const std::function<bool()>& done, int milliseconds = 15000)
{
	QElapsedTimer timer;
	timer.start();
	while (!done() && timer.elapsed() < milliseconds) {
		QCoreApplication::processEvents();
		QThread::msleep(2);
	}
	return done();
}

void settle()
{
	for (int pass = 0; pass < 5; ++pass) {
		QCoreApplication::processEvents();
	}
}

int tabFor(const QTabBar* tabs, const QString& path)
{
	for (int index = 0; tabs && index < tabs->count(); ++index) {
		if (tabs->tabToolTip(index).section(QLatin1Char('\n'), 0, 0) == QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath())) {
			return index;
		}
	}
	return -1;
}

// The group the tab bars say is active (0 or 1), or -1 on an unsplit page.
int activeGroup(QWidget& shell)
{
	const QString marker = QStringLiteral("It is the active group");
	auto* first = shell.findChild<QTabBar*>(QStringLiteral("codeTabs"));
	auto* second = shell.findChild<QTabBar*>(QStringLiteral("codeSplitTabs"));
	if (second && second->accessibleDescription().contains(marker)) {
		return 1;
	}
	if (first && first->accessibleDescription().contains(marker)) {
		return 0;
	}
	return -1;
}

void click(QWidget* widget, Qt::MouseButton button = Qt::LeftButton, QPoint at = QPoint(12, 12))
{
	QMouseEvent press(QEvent::MouseButtonPress, QPointF(at), widget->mapToGlobal(QPointF(at)), button, button, Qt::NoModifier);
	QCoreApplication::sendEvent(widget, &press);
	QMouseEvent release(QEvent::MouseButtonRelease, QPointF(at), widget->mapToGlobal(QPointF(at)), button, Qt::NoButton, Qt::NoModifier);
	QCoreApplication::sendEvent(widget, &release);
	settle();
}

void placeCaret(QPlainTextEdit* editor, int block, int column = 0)
{
	QTextCursor cursor(editor->document()->findBlockByNumber(block));
	cursor.movePosition(QTextCursor::Right, QTextCursor::MoveAnchor, column);
	editor->setTextCursor(cursor);
}

// Whether a tab bar lies over its group's pane, as wide as it.
bool overPane(QWidget& shell, const QWidget* bar, const QWidget* pane)
{
	if (!bar || !pane) {
		return false;
	}
	const int barX = bar->mapTo(&shell, QPoint(0, 0)).x();
	const int paneX = pane->mapTo(&shell, QPoint(0, 0)).x();
	return std::abs(barX - paneX) <= 1 && std::abs(bar->width() - pane->width()) <= 1 && bar->height() > 0;
}

bool render(QWidget& widget, const QString& name)
{
	const QString evidence = qEnvironmentVariable("SLOPSTUDIO_TEXT_TEST_EVIDENCE");
	QImage image(widget.size(), QImage::Format_ARGB32_Premultiplied);
	image.fill(Qt::transparent);
	widget.render(&image);
	return !image.isNull() && (evidence.isEmpty() || image.save(QDir(evidence).filePath(name)));
}

void rejectModal()
{
	if (auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget())) {
		dialog->reject();
	}
}

bool checkSplitView(const QTemporaryDir& temp)
{
	bool ok = true;
	const QDir folder(temp.filePath(QStringLiteral("split")));
	QDir().mkpath(folder.path());
	const QString alpha = folder.filePath(QStringLiteral("alpha.qc"));
	const QString beta = folder.filePath(QStringLiteral("beta.cfg"));
	const QString gamma = folder.filePath(QStringLiteral("gamma.cfg"));
	const QByteArray alphaBytes("void() alpha =\n{\n\tlocal float a;\n\ta = 1;\n\ta = 2;\n};\n");
	ok &= expect(writeFile(alpha, alphaBytes) && writeFile(beta, "seta beta 1\nseta two 2\nseta three 3\n") && writeFile(gamma, "seta gamma 1\n"),
		"write the split view fixtures");
	{
		StudioSettings settings;
		settings.setRestoreSession(true);
		settings.sync();
	}
	QTimer answer;
	int betaCaret = -1;
	{
		ApplicationShell shell;
		shell.findChild<QTimer*>(QStringLiteral("codeRecoveryTimer"))->stop();
		shell.resize(1440, 1000);
		shell.show();
		shell.activateWindow();
		waitFor([&]() { return shell.isActiveWindow(); }, 3000);
		shell.beginSession(false);
		const auto action = [&shell](const char* id) { return shell.findChild<QAction*>(QString::fromLatin1(id)); };
		for (const char* id : {"code.splitRight", "code.moveToOtherGroup", "code.focusOtherGroup", "code.joinGroups", "code.closeFile", "code.save",
				 "code.toggleComment", "code.goToLine", "shell.focusSearch", "code.zoomIn", "code.zoomReset", "code.foldAll", "code.unfoldAll",
				 "code.revert"}) {
			if (!action(id)) {
				std::cerr << "missing command " << id << '\n';
				return false;
			}
		}
		ok &= expect(action("code.splitRight")->shortcuts().contains(QKeySequence(QStringLiteral("Ctrl+\\")))
				&& action("code.focusOtherGroup")->shortcuts().contains(QKeySequence(QStringLiteral("F6")))
				&& action("code.moveToOtherGroup")->shortcuts().contains(QKeySequence(QStringLiteral("Ctrl+Alt+Right")))
				&& action("code.moveToOtherGroup")->shortcuts().contains(QKeySequence(QStringLiteral("Ctrl+Alt+Left"))),
			"the group commands have their keys: Ctrl+\\ splits, F6 changes group, Ctrl+Alt+Right or Left moves a tab");
		auto* editor = dynamic_cast<StudioCodeEditor*>(shell.findChild<QPlainTextEdit*>(QStringLiteral("codeEditor")));
		auto* tabs = shell.findChild<QTabBar*>(QStringLiteral("codeTabs"));
		auto* caret = shell.findChild<QToolButton*>(QStringLiteral("codeCaretReadout"));
		auto* language = shell.findChild<QToolButton*>(QStringLiteral("codeLanguageReadout"));
		if (!editor || !tabs || !caret || !language) {
			return expect(false, "the Code page has its editor, tabs and readouts");
		}
		ok &= expect(!shell.findChild<QPlainTextEdit*>(QStringLiteral("codeSplitEditor")), "the second group is made only when the page is split");

		shell.openPathFromCommandLine(alpha);
		shell.openPathFromCommandLine(beta);
		tabs->setCurrentIndex(tabFor(tabs, alpha));
		placeCaret(editor, 2);
		ok &= expect(action("code.splitRight")->isEnabled() && !action("code.joinGroups")->isEnabled() && !action("code.focusOtherGroup")->isEnabled(),
			"with one group, Split is offered and Join and Focus Other Group are not");
		action("code.splitRight")->trigger();
		settle();
		auto* second = dynamic_cast<StudioCodeEditor*>(shell.findChild<QPlainTextEdit*>(QStringLiteral("codeSplitEditor")));
		auto* secondTabs = shell.findChild<QTabBar*>(QStringLiteral("codeSplitTabs"));
		auto* firstPane = shell.findChild<QWidget*>(QStringLiteral("codeFirstGroup"));
		auto* secondPane = shell.findChild<QWidget*>(QStringLiteral("codeSecondGroup"));
		auto* groups = shell.findChild<QSplitter*>(QStringLiteral("codeEditorGroups"));
		auto* firstFind = shell.findChild<QWidget*>(QStringLiteral("codeFindBar"));
		auto* secondFind = shell.findChild<QWidget*>(QStringLiteral("codeSplitFindBar"));
		if (!second || !secondTabs || !firstPane || !secondPane || !groups || !firstFind || !secondFind) {
			return expect(false, "Split Editor Right makes the second group: its editor, tabs, find bar and pane");
		}
		ok &= expect(second->isVisible() && secondTabs->isVisible() && secondTabs->count() == 1 && second->document() == editor->document()
				&& tabs->count() == 2,
			"Split Editor Right shows the current file in a second group, the same document in both");
		ok &= expect(second->textCursor().blockNumber() == 2 && activeGroup(shell) == 1 && action("code.joinGroups")->isEnabled(),
			"the new view opens at the first view's caret, and its group is the active one");
		ok &= expect(firstPane->mapTo(&shell, QPoint(0, 0)).x() < secondPane->mapTo(&shell, QPoint(0, 0)).x() && overPane(shell, tabs, firstPane)
				&& overPane(shell, secondTabs, secondPane),
			"the second group opens on the right, and each group's tabs sit over its editor");
		ok &= expect(groups->handle(1) && !groups->handle(1)->accessibleName().isEmpty(), "the divider between the groups has an accessible name");
		int accents = 0;
		bool accentOverActive = false;
		for (QWidget* accent : shell.findChildren<QWidget*>(QStringLiteral("codeGroupAccent"))) {
			if (accent->isVisibleTo(&shell)) {
				++accents;
				accentOverActive = std::abs(accent->mapTo(&shell, QPoint(0, 0)).x() - secondTabs->mapTo(&shell, QPoint(0, 0)).x()) <= 1;
			}
		}
		ok &= expect(accents == 1 && accentOverActive, "a line over the active group's tabs marks it");

		// One document: an edit, the unsaved mark and Undo are shared; each
		// view keeps its caret.
		second->moveCursor(QTextCursor::End);
		second->insertPlainText(QStringLiteral("// shared\n"));
		ok &= expect(editor->toPlainText().endsWith(QStringLiteral("// shared\n")) && editor->document()->isModified()
				&& tabs->tabText(tabFor(tabs, alpha)).contains(QChar(0x2022)) && secondTabs->tabText(0).contains(QChar(0x2022)),
			"an edit in one view shows in the other, and both tabs mark the file unsaved");
		ok &= expect(editor->textCursor().blockNumber() == 2 && second->textCursor().atEnd(), "each view keeps its own caret");
		editor->undo();
		ok &= expect(!second->toPlainText().contains(QStringLiteral("// shared")) && !second->document()->isModified()
				&& !secondTabs->tabText(0).contains(QChar(0x2022)),
			"Undo in the other view takes the shared edit back, and the file is clean again");

		// The active group follows a click and the keyboard focus.
		click(editor->viewport());
		ok &= expect(activeGroup(shell) == 0, "a click in the first group's text makes it the active group");
		// The keyboard focus moves only in an active window.
		if (shell.isActiveWindow()) {
			second->setFocus(Qt::OtherFocusReason);
			ok &= expect(waitFor([&]() { return activeGroup(shell) == 1; }, 3000), "the group holding the keyboard focus becomes the active one");
		} else {
			click(second->viewport());
		}
		action("code.focusOtherGroup")->trigger();
		settle();
		ok &= expect(activeGroup(shell) == 0 && (!shell.isActiveWindow() || editor->hasFocus()), "Focus Other Group moves the focus and the active group");
		click(second->viewport());

		// Commands act on the active group: the second shows beta, the first alpha.
		shell.openPathFromCommandLine(beta);
		settle();
		ok &= expect(secondTabs->count() == 2 && second->document() != editor->document() && tabs->count() == 2
				&& tabs->currentIndex() == tabFor(tabs, alpha),
			"opening a file in the active group adds its tab there and leaves the other group as it was");
		ok &= expect(language->text() == QStringLiteral("Console Config"), "the language readout names the active group's file");
		click(editor->viewport());
		ok &= expect(language->text() == QStringLiteral("QuakeC"), "the readouts follow the group made active");
		placeCaret(editor, 2);
		action("code.toggleComment")->trigger();
		ok &= expect(editor->document()->findBlockByNumber(2).text().trimmed().startsWith(QStringLiteral("//"))
				&& !second->document()->firstBlock().text().startsWith(QStringLiteral("//")),
			"Toggle Line Comment comments the active group's line only");
		click(second->viewport());
		placeCaret(second, 0);
		action("code.toggleComment")->trigger();
		ok &= expect(second->document()->firstBlock().text().startsWith(QStringLiteral("//")) && caret->text().startsWith(QStringLiteral("Ln 1,")),
			"in the second group it comments that group's file, and the caret readout follows it");
		action("code.save")->trigger();
		ok &= expect(readFile(beta).startsWith("//") && !second->document()->isModified() && editor->document()->isModified() && readFile(alpha) == alphaBytes,
			"Save writes the active group's file and leaves the other group's unsaved");
		placeCaret(editor, 0);
		QObject::connect(&answer, &QTimer::timeout, &shell, [&]() {
			auto* dialog = qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
			if (dialog && dialog->objectName() == QStringLiteral("codeGoToLine")) {
				dialog->setTextValue(QStringLiteral("3"));
				dialog->accept();
			} else {
				rejectModal();
			}
		});
		answer.start(5);
		action("code.goToLine")->trigger();
		answer.stop();
		QObject::disconnect(&answer, nullptr, &shell, nullptr);
		ok &= expect(second->textCursor().blockNumber() == 2 && editor->textCursor().blockNumber() == 0, "Go To Line moves the active group's caret");
		action("shell.focusSearch")->trigger();
		settle();
		ok &= expect(secondFind->isVisible() && !firstFind->isVisible(), "Find opens the active group's find bar");
		secondFind->hide();
		action("code.zoomIn")->trigger();
		ok &= expect(second->zoomPercent() > 100 && editor->zoomPercent() == second->zoomPercent(),
			"zoom is one level for both groups, whose views share the text's layout");
		action("code.zoomReset")->trigger();
		ok &= expect(editor->zoomPercent() == 100 && second->zoomPercent() == 100, "Reset Zoom resets both groups");

		// Folding belongs to the file, so both views of it show the fold.
		secondTabs->setCurrentIndex(tabFor(secondTabs, alpha));
		settle();
		ok &= expect(activeGroup(shell) == 1 && second->document() == editor->document(), "a tab chosen in the second group shows its file there");
		action("code.foldAll")->trigger();
		ok &= expect(!second->foldedLines().isEmpty() && editor->foldedLines() == second->foldedLines(), "a fold made in one view shows in the other");
		action("code.unfoldAll")->trigger();
		ok &= expect(editor->foldedLines().isEmpty(), "unfolding shows in both views");

		// Revert reads the file again: the other group's view keeps its place.
		click(editor->viewport());
		placeCaret(editor, 4, 2);
		const int kept = editor->textCursor().position();
		click(second->viewport());
		bool reverted = false;
		QObject::connect(&answer, &QTimer::timeout, &shell, [&]() {
			auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
			if (!box) {
				return;
			}
			for (QAbstractButton* button : box->buttons()) {
				if (button->text() == QStringLiteral("Revert")) {
					reverted = true;
					button->click();
					return;
				}
			}
			box->reject();
		});
		answer.start(5);
		action("code.revert")->trigger();
		answer.stop();
		QObject::disconnect(&answer, nullptr, &shell, nullptr);
		ok &= expect(reverted && second->toPlainText().toUtf8() == alphaBytes && !editor->document()->isModified() && editor->textCursor().position() == kept,
			"Revert reads the file again, and the other group's view of it keeps its caret");

		// Closing one of two views asks nothing; the last view of an unsaved
		// file asks; a group left with no tab closes.
		bool asked = false;
		QObject::connect(&answer, &QTimer::timeout, &shell, [&]() {
			if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
				asked = true;
				if (QAbstractButton* discard = box->button(QMessageBox::Discard)) {
					discard->click();
				} else {
					box->reject();
				}
			}
		});
		answer.start(5);
		second->moveCursor(QTextCursor::End);
		second->insertPlainText(QStringLiteral("x"));
		action("code.closeFile")->trigger();
		settle();
		ok &= expect(!asked && secondTabs->count() == 1 && tabFor(tabs, alpha) >= 0 && editor->document()->isModified(),
			"closing one view of a file with unsaved edits asks nothing; the other view keeps them");
		action("code.closeFile")->trigger();
		settle();
		ok &= expect(!asked && !second->isVisible() && !secondTabs->isVisible() && activeGroup(shell) == -1 && tabs->count() == 2,
			"closing the last tab of the second group closes the group, and its file stays open in the first");
		tabs->setCurrentIndex(tabFor(tabs, alpha));
		action("code.closeFile")->trigger();
		settle();
		ok &= expect(asked && tabFor(tabs, alpha) < 0 && tabs->count() == 1, "closing a file's last view asks about its unsaved edits");
		asked = false;
		answer.stop();
		QObject::disconnect(&answer, nullptr, &shell, nullptr);

		// Move to Other Group splits the page with the tab; moving the first
		// group's last tab joins the groups.
		shell.openPathFromCommandLine(alpha);
		shell.openPathFromCommandLine(gamma);
		action("code.moveToOtherGroup")->trigger();
		settle();
		ok &= expect(second->isVisible() && secondTabs->count() == 1 && tabFor(secondTabs, gamma) == 0 && tabFor(tabs, gamma) < 0 && activeGroup(shell) == 1,
			"Move to Other Group opens the second group with the tab, and the first lets it go");
		click(editor->viewport());
		tabs->setCurrentIndex(tabFor(tabs, beta));
		action("code.closeFile")->trigger();
		settle();
		ok &= expect(tabs->count() == 1 && tabFor(tabs, alpha) == 0, "the first group keeps alpha alone");
		action("code.moveToOtherGroup")->trigger();
		settle();
		ok &= expect(!second->isVisible() && activeGroup(shell) == -1 && tabs->count() == 2 && tabFor(tabs, alpha) >= 0 && tabFor(tabs, gamma) >= 0
				&& tabs->currentIndex() == tabFor(tabs, alpha),
			"moving the first group's last tab leaves it empty, so the groups join with that file in front");

		// The tab menu offers the groups; middle-clicking a tab closes it.
		QStringList entries;
		QObject::connect(&answer, &QTimer::timeout, &shell, [&]() {
			if (auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget())) {
				for (QAction* item : menu->actions()) {
					entries << item->text();
				}
				menu->close();
			}
		});
		answer.start(5);
		Q_EMIT tabs->customContextMenuRequested(tabs->tabRect(0).center());
		answer.stop();
		QObject::disconnect(&answer, nullptr, &shell, nullptr);
		ok &= expect(entries.contains(QStringLiteral("Spli&t Right")) && entries.contains(QStringLiteral("Move to Other &Group")),
			"a tab's menu offers Split Right and Move to Other Group");

		// The arrangement the session keeps: gamma, alpha | alpha, beta.
		tabs->setCurrentIndex(tabFor(tabs, alpha));
		action("code.splitRight")->trigger();
		shell.openPathFromCommandLine(beta);
		settle();
		ok &= expect(tabs->count() == 2 && secondTabs->count() == 2 && tabFor(secondTabs, beta) == secondTabs->currentIndex() && activeGroup(shell) == 1,
			"the page is split again with beta in front of the second group");
		placeCaret(second, 1, 3);
		betaCaret = second->textCursor().position();
		const auto recorded = [&]() {
			const StudioSession session = StudioSettings().lastSession();
			for (const StudioSession::CodeView& view : session.codeViews) {
				if (view.group == 1 && QFileInfo(view.path) == QFileInfo(beta)) {
					return session.activeCodeGroup == 1 && QFileInfo(session.currentSecondCodeFile) == QFileInfo(beta) && view.position == betaCaret;
				}
			}
			return false;
		};
		// A tab change writes the session's views a moment later.
		secondTabs->setCurrentIndex(tabFor(secondTabs, alpha));
		secondTabs->setCurrentIndex(tabFor(secondTabs, beta));
		ok &= expect(betaCaret > 0 && second->textCursor().position() == betaCaret && waitFor(recorded),
			"the session records both groups, the active one and each view's caret");
		QObject::connect(&answer, &QTimer::timeout, &shell, [&]() {
			if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()); box && box->button(QMessageBox::Discard)) {
				box->button(QMessageBox::Discard)->click();
			} else {
				rejectModal();
			}
		});
		answer.start(5);
		ok &= expect(shell.close(), "the studio closes");
		answer.stop();
		QObject::disconnect(&answer, nullptr, &shell, nullptr);
	}
	{
		// The next start reopens both groups, each with its file in front. It
		// starts at 175% text in high contrast, so one step reaches 200%.
		{
			StudioSettings settings;
			AccessibilityPreferences preferences = settings.accessibilityPreferences();
			preferences.textScalePercent = 175;
			preferences.theme = StudioTheme::HighContrastDark;
			settings.setAccessibilityPreferences(preferences);
			settings.sync();
		}
		ApplicationShell restored;
		restored.findChild<QTimer*>(QStringLiteral("codeRecoveryTimer"))->stop();
		restored.resize(1440, 1000);
		restored.show();
		restored.beginSession(true);
		if (QAction* code = restored.findChild<QAction*>(QStringLiteral("shell.mode.code"))) {
			code->trigger();
		}
		settle();
		auto* editor = dynamic_cast<StudioCodeEditor*>(restored.findChild<QPlainTextEdit*>(QStringLiteral("codeEditor")));
		auto* second = dynamic_cast<StudioCodeEditor*>(restored.findChild<QPlainTextEdit*>(QStringLiteral("codeSplitEditor")));
		auto* tabs = restored.findChild<QTabBar*>(QStringLiteral("codeTabs"));
		auto* secondTabs = restored.findChild<QTabBar*>(QStringLiteral("codeSplitTabs"));
		auto* firstPane = restored.findChild<QWidget*>(QStringLiteral("codeFirstGroup"));
		auto* secondPane = restored.findChild<QWidget*>(QStringLiteral("codeSecondGroup"));
		const auto action = [&restored](const char* id) { return restored.findChild<QAction*>(QString::fromLatin1(id)); };
		if (!editor || !second || !tabs || !secondTabs || !firstPane || !secondPane) {
			return expect(false, "the restored studio reopens the second group");
		}
		ok &= expect(second->isVisible() && tabs->count() == 2 && tabFor(tabs, gamma) == 0 && tabFor(tabs, alpha) == tabs->currentIndex()
				&& secondTabs->count() == 2 && tabFor(secondTabs, alpha) == 0 && tabFor(secondTabs, beta) == secondTabs->currentIndex(),
			"the session reopens each group's tabs in order with its file in front");
		ok &= expect(activeGroup(restored) == 1 && second->textCursor().position() == betaCaret && editor->document()->toPlainText().startsWith(QStringLiteral("void() alpha")),
			"the second group is active again, at its caret");

		// Right to left: the groups trade sides, the tabs follow them, and the
		// text still reads left to right.
		restored.setLayoutDirection(Qt::RightToLeft);
		settle();
		ok &= expect(secondPane->mapTo(&restored, QPoint(0, 0)).x() < firstPane->mapTo(&restored, QPoint(0, 0)).x() && overPane(restored, tabs, firstPane)
				&& overPane(restored, secondTabs, secondPane) && editor->layoutDirection() == Qt::LeftToRight && second->layoutDirection() == Qt::LeftToRight,
			"in a right-to-left layout the second group opens on the left, its tabs over it, and both editors read left to right");

		// 200% text in a high-visibility theme: the step from 175% gives both
		// groups' editors the larger font, and the tabs stay over their groups.
		const int before = editor->fontMetrics().height();
		if (QAction* larger = action("view.textLarger")) {
			larger->trigger();
		}
		settle();
		ok &= expect(editor->fontMetrics().height() > before && editor->fontMetrics().height() == second->fontMetrics().height()
				&& overPane(restored, tabs, firstPane) && overPane(restored, secondTabs, secondPane)
				&& secondTabs->height() >= secondTabs->sizeHint().height() - 1,
			"at 200% text both groups' editors grow alike and their tabs stay over them");
		ok &= expect(StudioSettings().accessibilityPreferences().textScalePercent == 200 && render(restored, QStringLiteral("code-split-200-rtl.png")),
			"the split page renders at 200% in a right-to-left, high-contrast layout");
		restored.setLayoutDirection(Qt::LeftToRight);
		settle();

		// A middle click closes one view; Join Groups brings every tab into one group.
		click(secondTabs, Qt::MiddleButton, secondTabs->tabRect(tabFor(secondTabs, alpha)).center());
		ok &= expect(secondTabs->count() == 1 && tabFor(tabs, alpha) >= 0, "a middle click closes that view of the file");
		action("code.joinGroups")->trigger();
		settle();
		ok &= expect(!second->isVisible() && activeGroup(restored) == -1 && tabs->count() == 3 && tabFor(tabs, beta) == tabs->currentIndex()
				&& editor->document()->toPlainText().contains(QStringLiteral("seta beta")),
			"Join Groups brings the second group's tabs into the first, its file in front");
		QTimer closing;
		QObject::connect(&closing, &QTimer::timeout, &restored, [&]() {
			if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()); box && box->button(QMessageBox::Discard)) {
				box->button(QMessageBox::Discard)->click();
			} else {
				rejectModal();
			}
		});
		closing.start(5);
		restored.close();
		closing.stop();
	}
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
	if (!temp.isValid()) {
		return 1;
	}
	StudioSettings::setOverrideFilePath(temp.filePath(QStringLiteral("settings.ini")));
	applyStudioTheme(app, studioThemeTokens(StudioTheme::Dark, UiDensity::Standard, 100));
	const bool ok = checkSplitView(temp);
	StudioSettings::setOverrideFilePath({});
	return ok ? 0 : 1;
}
