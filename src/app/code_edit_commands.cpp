// Line, text, bracket, selection and view commands for the code editor.
// Each acts on the open file through StudioCodeEditor, as one undo step;
// read-only copies refuse the edits and say why, as the other line
// operations do. The view and typing toggles are kept in StudioSettings.

#include "app/application_shell.h"

#include "app/code_editor.h"
#include "app/studio_actions.h"
#include "app/syntax_highlight.h"

#include <QAction>
#include <QStatusBar>

#include <functional>

namespace slopstudio {

void ApplicationShell::registerCodeEditCommands()
{
	const auto add = [this](const QString& id, StudioCommandGroup group, const QString& section, const QString& label, const QString& description,
						 const QString& icon, std::function<void()> handler, bool checkable = false) {
		StudioCommandRegistration command;
		command.commandId = id;
		command.group = group;
		command.menuSection = section;
		command.label = label;
		command.statusTip = description;
		command.iconName = icon;
		command.checkable = checkable;
		command.handler = std::move(handler);
		m_commands->registerCommand(command);
	};
	// An edit on the open file; a read-only copy says why nothing happens, and
	// an edit with nothing to work on says so.
	const auto edit = [this](const std::function<bool(StudioCodeEditor*)>& operation, const QString& nothing = QString()) {
		if (!m_codeEditor || !hasCodeDocument()) {
			return;
		}
		if (m_codeEditor->isReadOnly()) {
			statusBar()->showMessage(tr("This file is a read-only copy; open the original to edit it."));
			return;
		}
		if (!operation(m_codeEditor) && !nothing.isEmpty()) {
			statusBar()->showMessage(nothing, 3000);
		}
	};
	// A move of the caret or selection, which read-only files allow too.
	const auto move = [this](const std::function<bool(StudioCodeEditor*)>& operation, const QString& nothing) {
		if (m_codeEditor && hasCodeDocument() && !operation(m_codeEditor)) {
			statusBar()->showMessage(nothing, 3000);
		}
	};
	const QString lines = tr("Lines");
	const QString text = tr("Text");
	const QString selection = tr("Selection");

	add(QStringLiteral("code.deleteLines"), StudioCommandGroup::Edit, lines, tr("De&lete Lines"),
		tr("Delete the selected lines, or the caret's line."), QStringLiteral("trash"),
		[edit]() { edit([](StudioCodeEditor* editor) { return editor->deleteLines(); }); });
	add(QStringLiteral("code.insertLineBelow"), StudioCommandGroup::Edit, lines, tr("Insert Line &Below"),
		tr("Open an empty line below the caret's line, at its indentation, and move the caret onto it."), QStringLiteral("add"),
		[edit]() { edit([](StudioCodeEditor* editor) { return editor->insertLine(1); }); });
	add(QStringLiteral("code.insertLineAbove"), StudioCommandGroup::Edit, lines, tr("Insert Line &Above"),
		tr("Open an empty line above the caret's line, at its indentation, and move the caret onto it."), QStringLiteral("add"),
		[edit]() { edit([](StudioCodeEditor* editor) { return editor->insertLine(-1); }); });
	add(QStringLiteral("code.joinLines"), StudioCommandGroup::Edit, lines, tr("&Join Lines"),
		tr("Join the selected lines, or the caret's line and the next, with a space between."), QStringLiteral("code"),
		[edit]() { edit([](StudioCodeEditor* editor) { return editor->joinLines(); }, tr("There is no line below to join.")); });
	add(QStringLiteral("code.sortLines"), StudioCommandGroup::Edit, lines, tr("&Sort Lines"),
		tr("Sort the selected lines alphabetically, ignoring case first."), QStringLiteral("list"),
		[edit]() { edit([](StudioCodeEditor* editor) { return editor->sortLines(); }, tr("Select two or more lines to sort.")); });
	add(QStringLiteral("code.trimTrailingWhitespace"), StudioCommandGroup::Edit, lines, tr("&Trim Trailing Whitespace"),
		tr("Remove spaces and tabs from the ends of the selected lines, or of every line in the file."), QStringLiteral("code"),
		[this]() {
			if (!m_codeEditor || !hasCodeDocument()) {
				return;
			}
			if (m_codeEditor->isReadOnly()) {
				statusBar()->showMessage(tr("This file is a read-only copy; open the original to edit it."));
				return;
			}
			const int changed = m_codeEditor->trimTrailingWhitespace();
			statusBar()->showMessage(changed > 0 ? tr("Trailing whitespace removed from %n line(s).", nullptr, changed)
								 : tr("No line ends in spaces or tabs."), 3000);
		});
	add(QStringLiteral("code.upperCase"), StudioCommandGroup::Edit, text, tr("&Upper Case"),
		tr("Change the selection, or the word at the caret, to upper case."), QStringLiteral("code"),
		[edit]() { edit([](StudioCodeEditor* editor) { return editor->changeCase(true); }, tr("Select text, or put the caret on a word.")); });
	add(QStringLiteral("code.lowerCase"), StudioCommandGroup::Edit, text, tr("&Lower Case"),
		tr("Change the selection, or the word at the caret, to lower case."), QStringLiteral("code"),
		[edit]() { edit([](StudioCodeEditor* editor) { return editor->changeCase(false); }, tr("Select text, or put the caret on a word.")); });
	add(QStringLiteral("code.toggleBlockComment"), StudioCommandGroup::Edit, text, tr("Toggle &Block Comment"),
		tr("Wrap the selection, or the caret's line, in the file type's block comment, or take it away."), QStringLiteral("code"),
		[this, edit]() {
			// The language the open document is highlighted as, which follows
			// a language chosen for the tab.
			StudioLanguageDescriptor descriptor;
			studioLanguageDescriptorFor(m_codeHighlighter ? m_codeHighlighter->language() : studioLanguageForPath(m_codeFilePath), &descriptor);
			if (descriptor.blockCommentStart.isEmpty() || descriptor.blockCommentEnd.isEmpty()) {
				statusBar()->showMessage(tr("This file type has no block comments."), 3000);
				return;
			}
			edit([&descriptor](StudioCodeEditor* editor) { return editor->toggleBlockComment(descriptor.blockCommentStart, descriptor.blockCommentEnd); });
		});
	add(QStringLiteral("code.expandSelection"), StudioCommandGroup::Edit, selection, tr("&Expand Selection"),
		tr("Widen the selection: the word, the inside of quotes or brackets, the brackets too, the line, the block, then the file."), QStringLiteral("code"),
		[move]() { move([](StudioCodeEditor* editor) { return editor->expandSelection(); }, tr("The whole file is selected.")); });
	add(QStringLiteral("code.shrinkSelection"), StudioCommandGroup::Edit, selection, tr("S&hrink Selection"),
		tr("Go back to the selection before the last Expand Selection."), QStringLiteral("code"),
		[move]() { move([](StudioCodeEditor* editor) { return editor->shrinkSelection(); }, tr("Nothing to shrink back to.")); });
	add(QStringLiteral("code.goToBracket"), StudioCommandGroup::Edit, selection, tr("Go to &Bracket"),
		tr("Move the caret to the bracket that pairs with the one beside it, or to the end of the brackets around it."), QStringLiteral("code"),
		[move]() { move([](StudioCodeEditor* editor) { return editor->goToMatchingBracket(); }, tr("No bracket pair is beside or around the caret.")); });
	add(QStringLiteral("code.selectToBracket"), StudioCommandGroup::Edit, selection, tr("Select to B&racket"),
		tr("Select the innermost bracket pair around the caret, brackets included."), QStringLiteral("code"),
		[move]() { move([](StudioCodeEditor* editor) { return editor->selectToMatchingBracket(); }, tr("No bracket pair is beside or around the caret.")); });

	// Several carets: what the editor does then is in StudioCodeEditor.
	const auto carets = [this](const std::function<bool(StudioCodeEditor*)>& operation, const QString& nothing) {
		if (!m_codeEditor || !hasCodeDocument()) {
			return;
		}
		if (operation(m_codeEditor)) {
			statusBar()->showMessage(tr("%n caret(s). Escape goes back to one.", nullptr, m_codeEditor->caretCount()), 3000);
		} else {
			statusBar()->showMessage(nothing, 3000);
		}
	};
	add(QStringLiteral("code.addCaretAbove"), StudioCommandGroup::Edit, selection, tr("Add Caret &Above"),
		tr("Put another caret on the line above, at the same column; typing then edits at every caret."), QStringLiteral("code"),
		[carets]() { carets([](StudioCodeEditor* editor) { return editor->addCaret(-1); }, tr("There is no line above.")); });
	add(QStringLiteral("code.addCaretBelow"), StudioCommandGroup::Edit, selection, tr("Add Caret Be&low"),
		tr("Put another caret on the line below, at the same column; typing then edits at every caret."), QStringLiteral("code"),
		[carets]() { carets([](StudioCodeEditor* editor) { return editor->addCaret(1); }, tr("There is no line below.")); });
	add(QStringLiteral("code.columnSelectUp"), StudioCommandGroup::Edit, selection, tr("Column Select &Up"),
		tr("Grow a column (box) selection up a line, with a caret on each line; Alt with a drag does the same."), QStringLiteral("code"),
		[carets]() { carets([](StudioCodeEditor* editor) { return editor->extendColumnSelection(-1); }, tr("There is no line above.")); });
	add(QStringLiteral("code.columnSelectDown"), StudioCommandGroup::Edit, selection, tr("Column Select &Down"),
		tr("Grow a column (box) selection down a line, with a caret on each line; Alt with a drag does the same."), QStringLiteral("code"),
		[carets]() { carets([](StudioCodeEditor* editor) { return editor->extendColumnSelection(1); }, tr("There is no line below.")); });
	add(QStringLiteral("code.selectAllOccurrences"), StudioCommandGroup::Edit, selection, tr("Select All &Occurrences"),
		tr("Put a caret on every use of the selection, or of the word at the caret, to change them all at once."), QStringLiteral("code"),
		[carets]() { carets([](StudioCodeEditor* editor) { return editor->selectAllOccurrences() > 0; }, tr("Select text, or put the caret on a word.")); });

	// Toggles, kept between sessions.
	add(QStringLiteral("code.autoClosePairs"), StudioCommandGroup::Edit, text, tr("Auto-&Close Brackets and Quotes"),
		tr("Type a bracket's or quote's partner with it, step over it, and delete both with Backspace."), QStringLiteral("code"),
		[this]() {
			const bool enabled = !m_settings.codeAutoClosePairs();
			m_settings.setCodeAutoClosePairs(enabled);
			if (m_codeEditor) {
				m_codeEditor->setAutoClosePairs(enabled);
			}
			m_commands->setChecked(QStringLiteral("code.autoClosePairs"), enabled);
			statusBar()->showMessage(enabled ? tr("Brackets and quotes close themselves.") : tr("Brackets and quotes are typed one at a time."), 3000);
		}, true);
	add(QStringLiteral("code.wordWrap"), StudioCommandGroup::View, QString(), tr("&Word Wrap"),
		tr("Wrap long lines at the edge of the code editor instead of scrolling sideways."), QStringLiteral("code"),
		[this]() {
			const bool enabled = !m_settings.codeWordWrap();
			m_settings.setCodeWordWrap(enabled);
			if (m_codeEditor) {
				m_codeEditor->setWordWrap(enabled);
			}
			m_commands->setChecked(QStringLiteral("code.wordWrap"), enabled);
			statusBar()->showMessage(enabled ? tr("Word wrap on.") : tr("Word wrap off."), 3000);
		}, true);
	add(QStringLiteral("code.showWhitespace"), StudioCommandGroup::View, QString(), tr("Show W&hitespace"),
		tr("Show spaces, tabs and line ends in the code editor as faint marks."), QStringLiteral("code"),
		[this]() {
			const bool enabled = !m_settings.codeShowWhitespace();
			m_settings.setCodeShowWhitespace(enabled);
			if (m_codeEditor) {
				m_codeEditor->setShowWhitespace(enabled);
			}
			m_commands->setChecked(QStringLiteral("code.showWhitespace"), enabled);
			statusBar()->showMessage(enabled ? tr("Whitespace shown.") : tr("Whitespace hidden."), 3000);
		}, true);
	for (const auto& [id, enabled] : {std::pair {QStringLiteral("code.autoClosePairs"), m_settings.codeAutoClosePairs()},
			 std::pair {QStringLiteral("code.wordWrap"), m_settings.codeWordWrap()},
			 std::pair {QStringLiteral("code.showWhitespace"), m_settings.codeShowWhitespace()}}) {
		m_commands->setChecked(id, enabled);
	}
}

void ApplicationShell::configureCodeEditing()
{
	if (!m_codeEditor || !m_codeFindBar) {
		return;
	}
	m_codeEditor->setAutoClosePairs(m_settings.codeAutoClosePairs());
	m_codeEditor->setWordWrap(m_settings.codeWordWrap());
	m_codeEditor->setShowWhitespace(m_settings.codeShowWhitespace());
	m_codeFindBar->setOptions(m_settings.codeFindOptions());
	m_codeFindBar->optionsChanged = [this](int options) {
		m_settings.setCodeFindOptions(options);
	};
}

} // namespace slopstudio
