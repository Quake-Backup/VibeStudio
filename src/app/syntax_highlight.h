#pragma once

// Syntax highlighting for the text/script surfaces the studio edits.
//
// Languages are data: each descriptor names its comment and string syntax and
// its word lists, and one left-to-right scanner reads every line with them, so
// a comment token inside a string or a quote inside a comment is never taken
// for what it is not. Which files get which language comes from the single
// table in core/code_files (codeFileLanguageId). Colours come from the active
// studio theme so high-contrast themes stay readable. Highlighting never
// changes document text.
//
// A large document is highlighted in short slices on the event loop, the lines
// in view first, with the work shown in the shared work tracker, so opening,
// reloading or re-theming a big map or script never holds the window.

#include <QColor>
#include <QElapsedTimer>
#include <QHash>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QSyntaxHighlighter>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextLayout>
#include <QVector>

class QPlainTextEdit;
class QTextDocument;
class QTimer;

namespace slopstudio {

// New languages are added at the end; ids (studioLanguageId) are what is
// stored, never these values.
enum class StudioLanguage {
	PlainText,
	Config,          // .cfg / .rc / autoexec
	ShaderScript,    // idTech3 .shader
	QuakeC,          // .qc / .qh / progs.src
	MapSource,       // .map / q3map2 .ent entity lists
	EntityDef,       // .def (QuakeED and Doom 3) / .fgd
	Ini,             // .ini / .conf
	Json,
	Cpp,             // C and C++ sources and headers
	Python,
	Meson,
	Lua,
	Quake3Menu,      // Quake III .menu scripts
	InfoBlock,       // Quake III .arena / .bot info blocks
	Acs,             // ZDoom ACS
	Decorate,        // ZDoom DECORATE
	ZScript,         // GZDoom ZScript
	MapInfo,         // (Z/E/U)MAPINFO
	SndInfo,         // SNDINFO
	AnimDefs,        // ANIMDEFS
	Dehacked,        // DeHackEd / BEX patches
	ZDoomLump,       // other ZDoom text lumps (GLDEFS, MENUDEF, ...)
	Doom3Material,   // idTech4 .mtr
	Doom3Gui,        // idTech4 .gui
	Doom3Script,     // idTech4 .script
	Doom3Decl,       // other idTech4 declarations (.sndshd, .prt, .af, .fx, ...)
};

// What a single-quoted run is in a language.
enum class StudioSingleQuote {
	None,       // an ordinary character
	String,     // a string (Python, Lua, Meson; ZScript names)
	Character,  // a character literal (C)
	Vector,     // a vector literal, read as a number (QuakeC '0 0 1')
};

struct StudioLanguageDescriptor {
	StudioLanguage language = StudioLanguage::PlainText;
	// Stable, and the same id core/code_files gives the files.
	QString id;
	// Translated; rebuilt by each call so it follows a language change.
	QString displayName;
	// What selects the language (".qc", "progs.src", "DECORATE"), read from
	// core/code_files: the one table of file types.
	QStringList extensions;
	// The first token is the one Toggle Line Comment inserts.
	QStringList lineCommentTokens;
	// Line comments count only as the first thing on a line (INI ";").
	bool lineCommentsAtLineStart = false;
	QString blockCommentStart;
	QString blockCommentEnd;
	QStringList keywords;
	QStringList secondaryKeywords;
	// Words beginning with one of these read as keywords, or as secondary
	// keywords (cvar namespaces such as "cg_", action functions such as "A_").
	QStringList keywordPrefixes;
	QStringList secondaryPrefixes;
	// Named values: blend modes, waveforms, menu constants.
	QStringList constants;
	QStringList constantPrefixes;
	bool caseSensitiveKeywords = false;
	bool doubleQuoteStrings = true;
	// Backslash escapes inside strings; off where "\" is a path separator.
	bool stringEscapes = true;
	StudioSingleQuote singleQuote = StudioSingleQuote::None;
	// "#" as the first thing on a line starts a preprocessor directive.
	bool preprocessor = false;
	// Python and Meson triple-quoted strings across lines.
	bool tripleQuotedStrings = false;
	// Lua [[long strings]] and --[[long comments]], with = levels.
	bool longBrackets = false;
	// A word followed by "/" runs on as a path ("textures/base_wall/a").
	bool pathWords = false;
	// "key" "value" lines read the key as a name (map entities, decls).
	bool keyValuePairs = false;
};

struct StudioSyntaxTheme {
	QColor text;
	QColor comment;
	QColor keyword;
	QColor secondaryKeyword;
	QColor stringLiteral;
	QColor number;
	QColor directive;
	QColor identifier;
	QColor errorUnderline;
	QColor warningUnderline;
	QColor currentLine;
	// Quake's gold characters (bytes 0x80-0xFF of an 8-bit file): the text,
	// and the tint behind it that sets it apart from every other colour. The
	// text meets 4.5:1 against the tint and the editor's background (7:1 in
	// the high-visibility themes).
	QColor goldText;
	QColor goldBackground;
	bool highContrast = false;
};

struct StudioDiagnosticMarker {
	int line = 0;          // 1-based
	int column = 0;        // 1-based, 0 means whole line
	int length = 0;        // 0 means to end of line
	QString severity;      // "error" | "warning" | "info"
	QString message;
};

// Every language, in a stable order (the Change Language Mode list).
QVector<StudioLanguageDescriptor> studioLanguageDescriptors();
StudioLanguage studioLanguageForPath(const QString& path);
// Ids, and a few forgiving aliases ("c", "qc", "zs"); unknown ids are plain text.
StudioLanguage studioLanguageFromId(const QString& id);
QString studioLanguageId(StudioLanguage language);
QString studioLanguageDisplayName(StudioLanguage language);
bool studioLanguageDescriptorFor(StudioLanguage language, StudioLanguageDescriptor* out = nullptr);

StudioSyntaxTheme studioSyntaxTheme(bool lightTheme, bool highContrast);

// Give the highlighter its document in the constructor: it watches the
// document's edits around QSyntaxHighlighter's own, which a later
// setDocument() would bypass.
class StudioSyntaxHighlighter final : public QSyntaxHighlighter {
	Q_OBJECT

public:
	explicit StudioSyntaxHighlighter(QTextDocument* document = nullptr);
	~StudioSyntaxHighlighter() override;

	// Both highlight the document again as highlightDocument() does.
	void setLanguage(StudioLanguage language);
	[[nodiscard]] StudioLanguage language() const;
	void setTheme(const StudioSyntaxTheme& theme);
	void setDiagnostics(const QVector<StudioDiagnosticMarker>& diagnostics);
	void clearDiagnostics();
	[[nodiscard]] QVector<StudioDiagnosticMarker> diagnostics() const;
	// 8-bit (ISO-8859-1) text, as a QuakeC file with gold text opens: its
	// characters U+0080-U+00FF are the bytes 0x80-0xFF, Quake's gold
	// characters, and take the theme's gold format over their syntax colour.
	// Highlights the document again when it changes. Off by default.
	void setEightBitText(bool eightBit);
	[[nodiscard]] bool eightBitText() const;
	// In every document, control characters (C0 codes but tab, DEL and the
	// C1 codes 0x80-0x9F), which fonts draw as nothing, are left a place twice
	// their width with no ink, for the box the code editor draws there.

	// Highlights the whole document again, after its text was replaced with
	// the document's signals blocked. A small document is done at once; a
	// large one in short slices on the event loop, the lines in view first.
	// A document an editor stopped showing waits until showIn() brings it back.
	void highlightDocument();
	// Call when `editor` starts showing this document: its visible lines go
	// first, and highlighting skipped while the document was hidden (a theme
	// change, a reload) happens now.
	void showIn(QPlainTextEdit* editor);
	// Whether part of the document still waits for highlighting.
	[[nodiscard]] bool highlightPending() const;
	// Finishes the waiting highlighting now.
	void finishPendingHighlight();
	// Documents longer than this many characters are highlighted in slices.
	static constexpr int kProgressiveCharacterLimit = 256 * 1024;

protected:
	void highlightBlock(const QString& text) override;

private:
	enum Role : quint8 {
		RoleText,
		RoleComment,
		RoleKeyword,
		RoleSecondary,
		RoleString,
		RoleNumber,
		RoleDirective,
		RoleValue,
		RoleIdentifier,
		RoleCount,
	};

	void rebuildFormats();
	void rebuildWords();
	// Reads one line into m_roles and returns the state the next line starts in.
	int scanBlock(const QString& text, int previousState);
	void scanCode(const QString& text, int from, int to, int firstNonSpace);
	void markStringPairs(const QString& text);
	[[nodiscard]] Role wordRole(const QString& text, int from, int length) const;
	void markDiagnostics(int lineNumber, int length);
	// Marks the line's gold characters (1, in 8-bit text) and control
	// characters (2) in m_characters.
	void markCharacters(const QString& text);
	// Hands the scanned roles to QSyntaxHighlighter (setFormat) or straight to
	// a block's layout.
	void applyRoles(int length);
	[[nodiscard]] QVector<QTextLayout::FormatRange> roleRanges(int length) const;
	[[nodiscard]] QTextCharFormat markedFormat(Role role, quint8 mark) const;
	// The format for a run of one role, problem mark and character mark.
	[[nodiscard]] QTextCharFormat runFormat(Role role, quint8 mark, quint8 character) const;
	// The end of the run of characters sharing what decides their format.
	[[nodiscard]] int runEnd(int index, int length) const;
	void keepCurrentBlock();

	// Progressive highlighting.
	[[nodiscard]] bool isLarge() const;
	[[nodiscard]] bool hiddenFromEditor() const;
	void startSweep();
	void stopSweep();
	void scheduleSlice();
	void runSlice(qint64 budgetNs);
	void highlightVisibleBlocks(qint64 deadlineNs, const QElapsedTimer& clock);
	int highlightDirectly(QTextBlock block, int previousState);
	void deferBlock(const QTextBlock& block);
	void beginEditRun();
	void endEditRun();
	void refreshWork();
	// Highlights again the lines that held a mark before, wherever edits have
	// moved them since, and the lines that hold one now.
	void rehighlightMarkedLines();

	StudioLanguage m_language = StudioLanguage::PlainText;
	StudioLanguageDescriptor m_descriptor;
	StudioSyntaxTheme m_theme;
	QTextCharFormat m_formats[RoleCount];
	QSet<QString> m_keywords;
	QSet<QString> m_secondary;
	QSet<QString> m_constants;
	// Characters that may open a comment, string or directive.
	bool m_special[128] = {};

	// One role per character of the line being read, and its problem marks
	// (1 warning, 2 error).
	QVector<quint8> m_roles;
	QVector<quint8> m_marks;
	bool m_lineMarked = false;
	// Gold (1) and control (2) characters of the line, while it has any.
	QVector<quint8> m_characters;
	bool m_lineCharacters = false;
	bool m_eightBit = false;
	struct StringSpan {
		int start = 0;
		int end = 0;   // one past the closing quote
	};
	QVector<StringSpan> m_strings;

	// One cursor at the start of each line marked last; the document moves
	// cursors with its edits, so they find the lines after lines move.
	QVector<QTextCursor> m_markedLines;
	QVector<StudioDiagnosticMarker> m_diagnostics;
	QHash<int, QVector<StudioDiagnosticMarker>> m_diagnosticsByLine;

	// The editor last showing the document, for visible-first slices.
	QPointer<QPlainTextEdit> m_editor;
	QTimer* m_sliceTimer = nullptr;
	// A full pass from the top: where it has reached, and the visible lines
	// already done ahead of it.
	bool m_sweepActive = false;
	QTextCursor m_sweepNext;
	int m_visibleFirst = -1;
	int m_visibleLast = -1;
	int m_sweepDone = 0;
	int m_sweepTotal = 0;
	// Lines an edit left for later because highlighting them would have held
	// the keystroke: from the first through the last, then on while the line
	// state keeps changing.
	bool m_resumeActive = false;
	QTextCursor m_resumeFrom;
	QTextCursor m_resumeUntil;
	QElapsedTimer m_workClock;
	qint64 m_lastProgressMs = 0;
	int m_workToken = 0;
	// Skipped while hidden; highlightDocument() runs on showIn().
	bool m_deferred = false;
	// A run of QSyntaxHighlighter's own (an edit, a marked line) that stops
	// highlighting after its budget in a large document.
	bool m_budgetedRun = false;
	int m_runBlocks = 0;
	QElapsedTimer m_runClock;
	// Leaves every block as it is during QSyntaxHighlighter's queued full pass
	// over a large document; the slices do that work.
	bool m_absorbing = false;
};

} // namespace slopstudio
