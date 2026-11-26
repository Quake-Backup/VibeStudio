#pragma once

// Plain-text code editor with a line-number gutter and a current-line band.
//
// The gutter and band read the active studio theme when they paint, so they
// follow theme switches without being told. Everything else, including
// syntax highlighting and diagnostics, stays with the shell.

#include <QFont>
#include <QHash>
#include <QPlainTextEdit>
#include <QPointer>
#include <QRect>
#include <QRegularExpression>
#include <QTextCursor>
#include <QTextDocument>
#include <QVector>
#include <QWidget>
#include "core/language_completion.h"

#include <functional>

class QCompleter;
class QLabel;
class QLineEdit;
class QStandardItemModel;
class QTimer;
class QToolButton;

namespace slopstudio {

class CodeFoldState;
struct CodeEditSyntax;
struct EditorConfigSettings;
struct TextFileDocument;

// What the editors know of the file a document holds, kept with the document
// so every editor showing it (either half of a split, a tab shown again)
// follows: its path, for the .editorconfig settings that apply to it
// (core/editor_config.h), and whether it is 8-bit (ISO-8859-1) text, whose
// bytes 0x80-0xFF are Quake's gold characters. The .editorconfig files are
// read again each time; the editors showing the document take its tab width
// and indentation at once, and its highlighter the 8-bit flag.
void setCodeDocumentFile(QTextDocument* document, const QString& path, bool eightBit);
// The settings last read for the document's file; none apply to a document
// without a file.
[[nodiscard]] EditorConfigSettings codeDocumentEditorConfig(const QTextDocument* document);
// Whether the document holds 8-bit text, as setCodeDocumentFile last said.
[[nodiscard]] bool codeDocumentIsEightBit(const QTextDocument* document);
// A line for the file's status tooltip naming the .editorconfig files that
// apply and what they set; empty when none applies.
[[nodiscard]] QString codeDocumentEditorConfigNote(const QTextDocument* document);
// Just before the document is saved to `path`: the fixes its .editorconfig
// asks for at save time (trailing spaces and tabs trimmed, the final newline
// added or taken away) as one undoable edit, and, for a file not yet written
// in any format (`format` with no bytes and no format chosen), its
// end_of_line and charset. Returns whether the text changed. Saving an
// .editorconfig makes every open document read its settings again.
bool prepareCodeDocumentSave(QTextDocument* document, const QString& path, TextFileDocument* format = nullptr);

class StudioCodeEditor final : public QPlainTextEdit {
public:
	explicit StudioCodeEditor(QWidget* parent = nullptr);
	~StudioCodeEditor() override;
	void setDocument(QTextDocument* document);
	void setReadOnly(bool readOnly);
	// Shared validated insertion; tab stops track only this unsaved document.
	bool applyLanguageCompletion(const LanguageCompletionItem& item, QString* error = nullptr);
	bool snippetActive() const;
	bool navigateSnippet(int direction);
	bool finishSnippet(bool moveToFinal = false);
	bool chooseSnippetValue(int index);
	void replaceSnippetSelection(const QString& text);
	QString snippetStatus() const;
	QStringList snippetChoices() const;
	std::function<void()> snippetChanged;

	[[nodiscard]] int lineNumberAreaWidth() const;
	void paintLineNumbers(QPaintEvent* event);

	// Line operations over the selected lines, or the caret's line. Each is
	// one undo step and does nothing in a read-only editor.
	// Comments the lines with `token` at their shared indentation, or removes
	// it when every non-blank line already starts with it.
	bool toggleLineComment(const QString& token);
	// Copies the lines below themselves and moves the selection onto the copy,
	// so repeating it keeps duplicating downward.
	bool duplicateLines();
	// Swaps the lines with the line above (direction < 0) or below.
	bool moveLines(int direction);
	// Indents the selected lines by one unit, or outdents them (direction < 0)
	// by up to one unit, as one undo step, keeping the lines selected.
	bool indentLines(int direction);
	// The file's indentation unit. Its .editorconfig decides first: a tab for
	// indent_style = tab, indent_size spaces for space. Otherwise, a tab when
	// most indented lines start with one, otherwise as many spaces as the
	// commonest step between the indentation of neighbouring lines (2 to 8,
	// or the .editorconfig's indent_size) over the first 2,000 lines; a tab
	// when nothing is indented yet. Worked out once per revision.
	[[nodiscard]] QString indentUnit() const;
	// The width of a tab, in spaces: the file's .editorconfig tab_width (or
	// indent_size), otherwise 4. Tab stops, columns and indentation use it.
	[[nodiscard]] int tabWidth() const;
	// Takes the document's file settings (setCodeDocumentFile) again: the tab
	// width and indentation. Showing a document does it too.
	void applyDocumentFile();
	// Deletes the lines, leaving the caret at its column in the line after.
	bool deleteLines();
	// Opens an empty line below (direction > 0) or above the caret's line, at
	// its indentation (one unit deeper below a line ending in an opening
	// brace), and puts the caret on it.
	bool insertLine(int direction);
	// Joins the lines, or the caret's line and the next, putting one space
	// where each line break and the next line's indentation were.
	bool joinLines();
	// Sorts two or more selected lines, ignoring case and then by case; false
	// when fewer than two lines are selected.
	bool sortLines();
	// Upper- or lower-cases the selection, or the word at the caret.
	bool changeCase(bool upper);
	// Removes spaces and tabs from the ends of the selected lines, or of every
	// line when nothing is selected; returns how many lines changed.
	int trimTrailingWhitespace();
	// Wraps the selection, or the text of the caret's line, in `start` and
	// `end` (a block comment), or takes them away when it is wrapped already.
	bool toggleBlockComment(const QString& start, const QString& end);
	// Widens the selection by a step: the word at the caret, the inside of
	// the quotes or brackets around it, those quotes or brackets as well, the
	// whole line, the lines of the enclosing block, then the file. Shrinking
	// steps back through the selections expanding made.
	bool expandSelection();
	bool shrinkSelection();
	// Moves the caret to the bracket that pairs with the one beside it, or to
	// the closing bracket of the innermost pair around it. Brackets in
	// comments and strings do not count. False when there is none.
	bool goToMatchingBracket();
	// Selects the innermost bracket pair around the caret, brackets included.
	bool selectToMatchingBracket();

	// Several carets. addCaret puts one more on the line above (direction <
	// 0) or below the outermost one, at its column; extendColumnSelection
	// grows a column (box) selection by a line, one caret per line, as Alt
	// with a drag does; selectAllOccurrences puts a caret on every use of the
	// selection, or of the word at the caret. Typing, Backspace, Delete, Tab,
	// Enter, paste and the arrow keys then act at every caret. As with one
	// caret, a run of typing (Enter and Tab start one) is one undo step, and
	// so is a run of Backspace or of Delete, until a caret moves or another
	// key or command comes between; every other edit is a step of its own.
	// Escape, a click or any other key goes back to one caret.
	[[nodiscard]] int caretCount() const;
	// The carets, the editor's own first, as document cursors.
	[[nodiscard]] QVector<QTextCursor> carets() const;
	bool addCaret(int direction);
	bool extendColumnSelection(int direction);
	int selectAllOccurrences();
	void clearExtraCarets();

	// Typing aids, on unless turned off: an opening bracket or quote typed
	// before a space, the end of the line or a closing bracket gets its
	// partner; typing that partner steps over it; Backspace between the two
	// deletes both; Enter between brackets opens an indented line between
	// them; a bracket or quote typed over a selection wraps it. Never in
	// comments, and brackets not inside strings.
	void setAutoClosePairs(bool enabled);
	[[nodiscard]] bool autoClosePairs() const;
	// Long lines wrap at the edge of the view; off by default.
	void setWordWrap(bool enabled);
	[[nodiscard]] bool wordWrap() const;
	// Spaces, tabs and line ends show as faint marks, in each document shown.
	void setShowWhitespace(bool enabled);
	[[nodiscard]] bool showWhitespace() const;

	// Shades every match of `expression` in view, as the find bar asks: with
	// a scope (scopeStart < scopeEnd), only the matches inside it, and the
	// scope is tinted too. An empty or invalid expression shades nothing.
	void setSearchHighlight(const QRegularExpression& expression, int scopeStart = -1, int scopeEnd = -1);
	void clearSearchHighlight();
	// The start of each match shaded now, first to last.
	[[nodiscard]] QVector<int> searchHighlights() const;

	// The problem the shell reports at a document position, shown as the
	// tooltip over an underlined range; empty where there is none.
	std::function<QString(int offset)> problemAt;
	// What the last hover showed of its own, so a language server's hover
	// text arriving after it can follow it: the problem underlined there, and
	// what the character under the pointer is when characterNote() names it.
	// Empty when there was neither.
	[[nodiscard]] QString hoverProblem() const;
	// What the character at `position` is, for the hover: in an 8-bit
	// document, Quake's gold and special characters ("Gold 'A' (0xC1)",
	// "Quake character 0x85, 0x05 with the high bit set"); in any document, a
	// control character's code. Empty for any other character.
	[[nodiscard]] QString characterNote(int position) const;
	// Control characters (C0 codes but tab, DEL and the C1 codes 0x80-0x9F),
	// which fonts draw as nothing, each get a small box holding their code in
	// hex, drawn over the place the highlighter leaves for it; gold in an
	// 8-bit document. These are the boxes in view, in viewport coordinates,
	// each with its character's document position.
	[[nodiscard]] QVector<QPair<QRect, int>> controlCharacterMarks() const;

	// Zoom scales the studio's monospace font for this editor alone, in the
	// steps a browser uses (50% to 300%); the gutter and tab stops follow.
	// Ctrl with the mouse wheel zooms too. The shell keeps the level.
	void setBaseFont(const QFont& font);
	[[nodiscard]] int zoomPercent() const;
	// Clamped to 50..300; returns the level now in effect.
	int setZoomPercent(int percent);
	// The next step up or down; false when already at that end.
	bool zoomInStep();
	bool zoomOutStep();
	// Called after each change of zoom with the new level.
	std::function<void(int)> zoomChanged;
	// Ctrl+click on a name asks for its definition; the shell answers.
	std::function<void()> definitionRequested;
	// A normal tooltip dwell requests information without moving the caret.
	// The shell also provides an explicit keyboard command and documentation pane.
	std::function<bool(int offset, const QPoint& globalPosition)> quickInfoRequested;
	std::function<void()> quickInfoDismissed;
	bool requestQuickInfoAt(const QPoint& viewportPosition, const QPoint& globalPosition);
	void dismissQuickInfoHint();

	// Requests semantic suggestions when a connected provider accepts the request,
	// otherwise uses `completionsFor` (file/project names and language keywords).
	// Typing updates the list, Enter or Tab accepts an item, and Escape cancels.
	// False when no request started and no local name matches the typed prefix.
	bool showCompletions();
	std::function<QStringList(const QString& prefix)> completionsFor;
	[[nodiscard]] QCompleter* completer() const;
	bool showLocalCompletions();
	quint64 beginLanguageCompletions();
	bool languageCompletionCurrent(quint64 token) const;
	bool finishLanguageCompletions(quint64 token, const LanguageCompletions& result, std::function<bool(const LanguageCompletionItem&)> accept,
		std::function<void(int, const LanguageCompletionItem&)> resolve = {});
	bool finishLanguageCompletionResolve(quint64 token, int choice, const LanguageCompletionItem& item, const QString& error);
	void dismissCompletions();
	void dismissLanguageCompletions();
	std::function<bool(int triggerKind, const QString& trigger)> languageCompletionsRequested;
	std::function<bool(const QString&)> languageCompletionTrigger;
	std::function<void()> languageCompletionCancelled;
	// Parameter hints use the normal editing path and never change source text.
	std::function<void(const QString&)> signatureHelpTyped;
	std::function<bool()> signatureHelpDismissed;

	// Folding hides the lines inside a brace pair, a block comment, or (where
	// the language has a preprocessor) #if ... #endif that spans three lines
	// or more, keeping its opening and closing lines in view. Braces in
	// comments and quoted strings do not count. A fold stays with its opening line
	// through edits elsewhere, opens again once its braces stop pairing, and
	// opens when the caret moves into it. Each line that can fold has a
	// chevron in the gutter, and a folded line ends in a badge counting the
	// lines it hides; a click on either unfolds it.
	// Folds the innermost pair holding the caret that is not folded yet;
	// false when there is none.
	bool foldAtCaret();
	// Unfolds the fold on the caret's line; false when there is none.
	bool unfoldAtCaret();
	// Folds or unfolds the pair opening on `line` (1-based), as a click on
	// its chevron does; false when no pair opens there.
	bool toggleFold(int line);
	// Folds or unfolds every pair in the file; each returns how many changed.
	int foldAll();
	int unfoldAll();
	// The lines (1-based) whose pair is folded, first to last.
	[[nodiscard]] QVector<int> foldedLines() const;
	// The line (1-based) whose chevron is at `position` in the gutter, or 0.
	// Beside the sticky strip there is none: the lines there are pinned ones.
	[[nodiscard]] int foldMarkerLineAt(const QPoint& position) const;
	// The height of the sticky strip at the top of the view, 0 when hidden.
	[[nodiscard]] int stickyHeaderHeight() const;
	// What a click on the chevron of `line` (1-based) would do.
	[[nodiscard]] QString foldMarkerToolTip(int line) const;
	// Called when a fold closes or opens, with the first and last lines
	// (1-based) it hides or shows again.
	std::function<void(int firstLine, int lastLine, bool folded)> foldChanged;

	// Sticky headers: while the top of the view is inside { } blocks whose
	// opening lines have scrolled away, those lines stay pinned above the
	// text, outermost first and at most three; a brace alone on its line is
	// stood for by the line before it, the function's or shader's name. A
	// click on one moves the caret to it.
	void setStickyHeadersEnabled(bool enabled);
	[[nodiscard]] bool stickyHeadersEnabled() const;
	// The lines (1-based) pinned now, outermost first.
	[[nodiscard]] QVector<int> stickyHeaderLines() const;
	// For the pinned strip, which the editor paints and answers for.
	void paintStickyHeaders(QPaintEvent* event, QWidget* surface);
	void stickyHeaderClicked(int y);

	// Every use of the name at the caret, as a whole word and in its own
	// case, is shaded while the caret rests on it and nothing is selected,
	// once the name is used more than once. These are those uses, first to
	// last, as document positions.
	[[nodiscard]] QVector<int> highlightedUses() const;

protected:
	void insertFromMimeData(const QMimeData* source) override;
	bool viewportEvent(QEvent* event) override;
	bool eventFilter(QObject* watched, QEvent* event) override;
	void resizeEvent(QResizeEvent* event) override;
	void wheelEvent(QWheelEvent* event) override;
	void mousePressEvent(QMouseEvent* event) override;
	void mouseReleaseEvent(QMouseEvent* event) override;
	void mouseMoveEvent(QMouseEvent* event) override;
	void changeEvent(QEvent* event) override;
	void paintEvent(QPaintEvent* event) override;
	// Enter (and Shift+Enter, which never types an invisible line separator)
	// keeps the line's indentation, one unit deeper after an opening brace;
	// Tab inserts one indentation unit, or indents selected lines, and
	// Shift+Tab outdents; Backspace in leading spaces removes back to the
	// previous unit; a closing brace typed on a blank line steps back one
	// unit; Home goes to the first non-blank character, then to the start.
	void keyPressEvent(QKeyEvent* event) override;

private:
	// What the file's language makes a comment or a string, for brackets,
	// pairs and block comments; read from the document's highlighter.
	[[nodiscard]] CodeEditSyntax editSyntax() const;
	// 0 in code, 1 in a quoted string, 2 in a comment, for the place before
	// `column` (0-based) in `block`.
	[[nodiscard]] int characterKind(const QTextBlock& block, int column) const;
	// The position of the bracket pairing with the one at `position`, or -1.
	[[nodiscard]] int matchingBracket(int position) const;
	// The opening bracket of the innermost pair holding `position`, or -1.
	[[nodiscard]] int enclosingBracket(int position) const;
	void insertNewLine();
	void insertIndent();
	bool typeAutoPair(QChar typed);
	bool backspacePair();
	bool backspaceIndent();
	void smartHome(bool select);
	[[nodiscard]] bool autoCloserAt(int position, QChar closer) const;
	void forgetAutoClosers();
	[[nodiscard]] CodeFoldState* foldState() const;
	void documentContentsChanged(int position, int removed, int added);
	// Multiple carets: the keys they take, an edit at each of them as one
	// undo step, and the column selection between two corners (visual
	// columns, tabs counted to their stops). An edit that can join a run of
	// its kind joins the last one's undo step while the carets stand where
	// it left them and nothing else has changed the document since.
	enum class CaretRun { None, Typing, Backspace, Delete };
	bool multiCaretKey(QKeyEvent* event);
	void editAtCarets(const std::function<void(QTextCursor&)>& edit, CaretRun run = CaretRun::None, bool joinsRun = false);
	[[nodiscard]] bool caretRunContinues(CaretRun run) const;
	void setCarets(QVector<QTextCursor> carets);
	void setColumnSelection(int anchorLine, int anchorColumn, int line, int column);
	[[nodiscard]] int visualColumn(const QTextCursor& cursor) const;
	[[nodiscard]] int positionAtColumn(const QTextBlock& block, int column) const;
	void updateLineNumberAreaWidth();
	void initializeSnippet();
	void runSnippetEdit(const std::function<void()>& operation);
	void snippetContextChanged();
	void snippetDocumentChanged(int position, int removed, int added);
	bool adjustSnippetRanges(int target, int position, int removed, int added);
	void selectSnippetStop(int index);
	void publishSnippetState();
	void appendSnippetSelections(QList<QTextEdit::ExtraSelection>* selections);
	QPointer<QTextDocument> m_snippetDocument;
	QMetaObject::Connection m_snippetConnection;
	QVector<CompletionSnippetStop> m_snippetStops;
	QVector<bool> m_snippetRetired;
	QTextCursor m_snippetFinal;
	QString m_snippetDescription;
	QString m_snippetNotice;
	qint64 m_snippetUtf8Bytes = 0;
	int m_snippetStop = -1;
	bool m_snippetEditing = false, m_snippetMirroring = false, m_snippetMoved = false;
	void updateLineNumberArea(const QRect& rect, int dy);
	void highlightCurrentLine();
	void applyZoom();
	void handleKey(QKeyEvent* event);
	void narrowCompletions();
	void initializeCompletion();
	void ensureCompleter();
	void showCompletionPopup();
	void resolveCompletionChoice(int choice);
	void updateCompletionRow(int choice);
	void acceptCompletionChoice(int choice);
	void queueLanguageCompletions(int kind, const QString& trigger);
	void insertCompletion(const QString& completion);
	[[nodiscard]] QString wordBeforeCaret() const;
	// Each line (0-based) opening a foldable pair, with the line closing it.
	// Read afresh whenever the text has changed since, however the change
	// was announced; empty for a file too large to fold.
	[[nodiscard]] const QHash<int, int>& foldRegions() const;
	// The badges after folded lines in view, each with the folded line
	// (0-based), where they are painted and clicked.
	[[nodiscard]] QVector<QPair<QRect, int>> foldBadges() const;
	// The current-line band, bracket pair, and uses, worked out once however
	// many changes ask for them in one turn.
	void scheduleHighlight();
	[[nodiscard]] int foldColumnWidth() const;
	bool setFolded(int line, bool folded);
	// Hides exactly the lines inside folded pairs, dropping folds whose
	// braces no longer pair.
	void applyFolds();
	// Unfolds whatever hides the caret's line.
	void revealCaret();
	// Unfolds the folds that overlap lines `first` to `last` (0-based).
	void unfoldLines(int first, int last);
	void updateStickyHeaders();

	QWidget* m_lineNumberArea = nullptr;
	QFont m_baseFont;
	int m_zoomPercent = 100;
	// Wheel travel not yet worth a whole step, for high-resolution wheels.
	int m_wheelZoom = 0;
	QCompleter* m_completer = nullptr;
	QStandardItemModel* m_completionModel = nullptr;
	QTimer* m_completionTimer = nullptr;
	QPointer<QTextDocument> m_completionDocument;
	int m_completionRevision = -1, m_completionPosition = -1;
	quint64 m_completionToken = 0;
	bool m_languageCompletion = false, m_completionIncomplete = false, m_populatingCompletions = false;
	int m_resolvingCompletion = -1;
	bool m_completionAcceptPending = false;
	QVector<QString> m_completionResolveErrors;
	std::function<void(int, const LanguageCompletionItem&)> m_resolveLanguageCompletion;
	QVector<LanguageCompletionItem> m_languageCompletionItems;
	std::function<bool(const LanguageCompletionItem&)> m_acceptLanguageCompletion;
	// Brace pairs, worked out again after each edit or change of document.
	mutable QHash<int, int> m_foldRegions;
	mutable QPointer<const QTextDocument> m_foldRegionsDocument;
	mutable int m_foldRegionsRevision = -1;
	mutable bool m_foldRegionsDirty = true;
	bool m_applyingFolds = false;
	bool m_highlightScheduled = false;
	QWidget* m_stickyHeader = nullptr;
	// The lines (0-based) pinned, outermost first.
	QVector<int> m_stickyLines;
	bool m_stickyHeadersEnabled = true;
	// Set when the caret moves, so the next pass keeps it clear of the strip;
	// a scroll by wheel or bar alone leaves the view where the user put it.
	bool m_caretMovedSinceHighlight = false;
	bool m_overFoldBadge = false;
	bool m_quickInfoHintActive = false;
	QVector<int> m_highlightedUses;
	// The name whose uses are shaded, and its pattern, compiled once per name.
	QString m_usesName;
	QRegularExpression m_usesPattern;
	// The view's brace pairs are kept, shifted by lines added or removed,
	// until a short pause after typing works them out again.
	[[nodiscard]] const QHash<int, int>& foldRegionsForView() const;
	QTimer* m_foldRegionsTimer = nullptr;
	QMetaObject::Connection m_contentsConnection;
	int m_lastBlockCount = 1;
	mutable QPointer<CodeFoldState> m_foldState;
	mutable QPointer<QTextDocument> m_foldStateDocument;
	mutable QString m_indentUnit;
	mutable QPointer<const QTextDocument> m_indentDocument;
	mutable int m_indentRevision = -1;
	bool m_autoClosePairs = true;
	bool m_showWhitespace = false;
	// Closing brackets and quotes typed for the user, each where it sits now.
	QVector<QPair<QTextCursor, QChar>> m_autoClosers;
	// The selections expanding replaced, last first, while nothing is edited.
	QVector<QPair<int, int>> m_expansions;
	int m_expansionRevision = -1;
	QRegularExpression m_searchExpression;
	QTextCursor m_searchScope;
	QVector<int> m_searchHighlights;
	QString m_hoverProblem;
	// The carets besides the editor's own, and the column selection's
	// corners while one is being made (by keys or by an Alt drag).
	QVector<QTextCursor> m_extraCarets;
	bool m_columnDragging = false;
	int m_columnAnchorLine = -1;
	int m_columnAnchorColumn = 0;
	int m_columnLine = -1;
	int m_columnColumn = 0;
	int m_columnRevision = -1;
	// Set while the carets themselves move the editor's caret; any other move
	// of it goes back to one caret.
	bool m_movingCarets = false;
	// The run the last edit at several carets left: its kind, where the
	// carets stood (sorted positions), and the document's undo commands and
	// length then. Any caret move, other edit or command ends it.
	CaretRun m_caretRun = CaretRun::None;
	QVector<int> m_caretRunPositions;
	int m_caretRunUndoSteps = -1;
	int m_caretRunCharacters = -1;
	QPointer<QTextDocument> m_caretRunDocument;
};

// In-file find bar for the code editor. It opens with Ctrl+F on the Code
// surface and closes with Escape. Enter finds the next match and Shift+Enter
// the previous one; the search wraps at either end of the file, and the bar
// reports where the current match sits ("3 of 12"). Typing searches as you go,
// starting from the current match so the selection grows in place, and a
// search that finds nothing leaves the caret and the view where they were.
// Match case, Whole word and Regular expression narrow the search the way
// project search does (a replacement may use $1 or \1); In selection keeps
// it inside the lines selected when the bar opened. Every match in view is
// shaded while the bar shows.
class CodeFindBar final : public QWidget {
public:
	enum FindOption { MatchCase = 0x1, WholeWord = 0x2, RegularExpression = 0x4 };

	explicit CodeFindBar(QPlainTextEdit* editor, QWidget* parent = nullptr);

	// The options as FindOption flags; the shell keeps them between sessions.
	[[nodiscard]] int options() const;
	void setOptions(int options);
	std::function<void(int options)> optionsChanged;
	// Whether finds and Replace All stay inside the scope: the selection the
	// bar opened with when it spanned lines, or the one turned on with it.
	[[nodiscard]] bool inSelection() const;
	void setInSelection(bool enabled);
	// Why the find text cannot be searched (an expression that does not
	// compile), or an empty string.
	[[nodiscard]] QString patternError() const;
	// What the bar says about the matches: "3 of 12", "No matches", …
	[[nodiscard]] QString countText() const;

	// Shows the bar, seeds it from a single-line editor selection, and focuses
	// the field with its text selected so typing replaces it.
	void activate();
	// The same with the replace row showing, as Ctrl+H opens it: the find
	// field takes focus while it is empty, the replace field once it is not.
	void activateReplace();
	// Select the next or previous match relative to the caret. False when the
	// field is empty or the text does not occur anywhere in the file.
	bool findNext();
	bool findPrevious();
	// Replaces the selection when it is a match, then selects the next one; a
	// selection that is not a match only moves to the next. True when
	// something was replaced.
	bool replaceCurrent();
	// Replaces every match in the file as one undo step; returns how many.
	int replaceAll();
	[[nodiscard]] QString text() const;
	[[nodiscard]] QLineEdit* field() const;
	[[nodiscard]] QLineEdit* replaceField() const;
	[[nodiscard]] bool replaceShown() const;
	[[nodiscard]] int matchCount() const;
	// Recounts after the document changes underneath the bar.
	void refreshCount();

protected:
	bool eventFilter(QObject* watched, QEvent* event) override;
	void showEvent(QShowEvent* event) override;
	void hideEvent(QHideEvent* event) override;

private:
	struct Match {
		int start = -1;
		int end = -1;
		QRegularExpressionMatch match;
	};
	bool find(bool backward, bool fromSelectionStart = false);
	// Enables the replace row only while the editor can be changed, and says
	// in the row why when it cannot.
	void syncReadOnly();
	// The find text as the options make it, compiled once per change.
	[[nodiscard]] const QRegularExpression& expression() const;
	// The first match at or after `position`, or the last one starting
	// before it, inside the scope; start -1 when there is none.
	[[nodiscard]] Match findFrom(int position, bool backward) const;
	// The document range searched: the scope, or the whole file.
	[[nodiscard]] std::pair<int, int> searchRange() const;
	// Whether the In selection scope still names a selection in the open
	// document; with the toggle on and no usable scope, nothing matches.
	[[nodiscard]] bool scopeUsable() const;
	// What a match is replaced with: the replacement, with groups filled in
	// for a regular expression.
	[[nodiscard]] QString replacementFor(const Match& match) const;
	void optionToggled();
	void updateEditorHighlight();
	// Counts again a moment after the last key typed in the field.
	void scheduleCount();

	QPlainTextEdit* m_editor = nullptr;
	QLineEdit* m_field = nullptr;
	QWidget* m_replaceRow = nullptr;
	QLineEdit* m_replaceField = nullptr;
	QLabel* m_count = nullptr;
	QToolButton* m_matchCase = nullptr;
	QToolButton* m_wholeWord = nullptr;
	QToolButton* m_regularExpression = nullptr;
	QToolButton* m_inSelection = nullptr;
	QTimer* m_countTimer = nullptr;
	// The In selection scope, from its start to its end; edits move it.
	QTextCursor m_scope;
	mutable QRegularExpression m_expression;
	mutable QString m_expressionKey;
	mutable QString m_patternError;
	int m_matchCount = 0;
};

} // namespace slopstudio
