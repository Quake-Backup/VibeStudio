#include "app/code_editor.h"

#include "app/studio_layout.h"
#include "app/studio_theme.h"
#include "app/syntax_highlight.h"
#include "core/editor_config.h"
#include "core/project_text_search.h"
#include "core/text_document.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QSet>
#include <QHideEvent>
#include <QShowEvent>
#include <QTextLayout>
#include <QTextOption>
#include <QEvent>
#include <QFontMetricsF>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QAbstractItemView>
#include <QCompleter>
#include <QHelpEvent>
#include <QMouseEvent>
#include <QScopedValueRollback>
#include <QToolTip>
#include <QScrollBar>
#include <QTimer>
#include <QLineEdit>
#include <QMetaObject>
#include <QPainter>
#include <QRegularExpression>
#include <QPaintEvent>
#include <QSignalBlocker>
#include <QTextBlock>
#include <QTextDocument>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <array>
#include <numeric>
#include <tuple>

namespace slopstudio {

// How many lines of one document are folded, and whether any of its lines may
// still be hidden, so an edit in a file without folds does no fold work. It
// belongs to the document, as the fold marks do, and lives as long as it.
class CodeFoldState final : public QObject {
public:
	explicit CodeFoldState(QTextDocument* document)
		: QObject(document)
	{
		setObjectName(QStringLiteral("studioCodeFoldState"));
	}
	int marks = 0;
	bool hidden = false;
};

// The file a document holds, as setCodeDocumentFile() last said: its path,
// whether it is 8-bit text, and the .editorconfig settings read for it. It
// belongs to the document, as the fold state does; every one alive is
// listed, so a saved .editorconfig can be read again for each.
class CodeDocumentFile final : public QObject {
public:
	explicit CodeDocumentFile(QTextDocument* document)
		: QObject(document)
	{
		setObjectName(QStringLiteral("studioCodeDocumentFile"));
		all().insert(this);
	}
	~CodeDocumentFile() override
	{
		all().remove(this);
	}
	static QSet<CodeDocumentFile*>& all()
	{
		static QSet<CodeDocumentFile*> files;
		return files;
	}
	QString path;
	bool eightBit = false;
	EditorConfigSettings settings;
};

// What a language makes a comment or a string. Brackets and pairs inside
// those do not count; block comments come from here too.
struct CodeEditSyntax {
	QStringList lineComments;
	// Line comments count only as the first thing on a line (INI ";").
	bool lineCommentsAtLineStart = false;
	QString blockStart;
	QString blockEnd;
	// Whether ' quotes a string, character or vector ('0 0 1' in QuakeC).
	bool singleQuotes = true;
	// Whether a backslash escapes the next character in a string.
	bool stringEscapes = true;
	// Whether # at the start of a line is a preprocessor directive, so
	// #if ... #endif fold.
	bool preprocessor = false;
};

namespace {

// Matches are counted up to this many; past it the bar says "10000+".
constexpr int kFindCountLimit = 10000;

// The kinds characterKind() reports.
constexpr int kCodeKind = 0;
constexpr int kStringKind = 1;
constexpr int kCommentKind = 2;

// The syntax of each language, worked out once: building the descriptors
// rebuilds every keyword list.
const CodeEditSyntax& editSyntaxFor(StudioLanguage language)
{
	static QHash<int, CodeEditSyntax> cache;
	const auto found = cache.constFind(static_cast<int>(language));
	if (found != cache.cend()) {
		return *found;
	}
	StudioLanguageDescriptor descriptor;
	studioLanguageDescriptorFor(language, &descriptor);
	CodeEditSyntax syntax;
	syntax.lineComments = descriptor.lineCommentTokens;
	syntax.lineCommentsAtLineStart = descriptor.lineCommentsAtLineStart;
	syntax.blockStart = descriptor.blockCommentStart;
	syntax.blockEnd = descriptor.blockCommentEnd;
	// Where ' is prose (an apostrophe in a config, shader or entity
	// description) it pairs with nothing.
	syntax.singleQuotes = descriptor.singleQuote != StudioSingleQuote::None;
	syntax.stringEscapes = descriptor.stringEscapes;
	syntax.preprocessor = descriptor.preprocessor;
	return *cache.insert(static_cast<int>(language), syntax);
}

// The C-like syntax used when no highlighter says otherwise.
const CodeEditSyntax& defaultEditSyntax()
{
	static const CodeEditSyntax syntax = [] {
		CodeEditSyntax fallback;
		fallback.lineComments = {QStringLiteral("//")};
		fallback.blockStart = QStringLiteral("/*");
		fallback.blockEnd = QStringLiteral("*/");
		fallback.preprocessor = true;
		return fallback;
	}();
	return syntax;
}

// Whether a line comment token starts at `index`, as the language allows.
bool lineCommentAt(const QString& text, qsizetype index, const CodeEditSyntax& syntax)
{
	const QChar ch = text.at(index);
	for (const QString& token : syntax.lineComments) {
		if (!token.isEmpty() && ch == token.at(0) && QStringView(text).mid(index).startsWith(token)) {
			return !syntax.lineCommentsAtLineStart || QStringView(text).left(index).trimmed().isEmpty();
		}
	}
	return false;
}

// Whether a block comment is still open where `block` starts. The highlighter
// keeps what is open at the end of a line in the low four bits of its state:
// 1 a block comment, 2 a QuakeED entity description inside one, 6 a Lua long
// comment. A line not highlighted yet (-1) counts as code.
bool startsInBlockComment(const QTextBlock& block, const CodeEditSyntax& syntax)
{
	if (syntax.blockStart.isEmpty()) {
		return false;
	}
	const QTextBlock previous = block.previous();
	if (!previous.isValid() || previous.userState() < 0) {
		return false;
	}
	const int open = previous.userState() & 0xF;
	return open == 1 || open == 2 || open == 6;
}

// Classifies each character of a line as code, string or comment, starting
// inside a block comment when `blockComment` is set, and returns whether the
// line ends inside one. `kinds` may be null when only the end state matters;
// `stopAt` ends the scan early (the kind of the place before it is in
// `*kindAt`).
bool classifyLine(const QString& text, bool blockComment, const CodeEditSyntax& syntax, QVector<uchar>* kinds, int stopAt = -1, int* kindAt = nullptr)
{
	if (kinds) {
		kinds->resize(text.size());
	}
	// Block comments need both delimiters; a language without them has none
	// open, whatever its highlighter's state says.
	const bool blocks = !syntax.blockStart.isEmpty() && !syntax.blockEnd.isEmpty();
	blockComment = blockComment && blocks;
	QChar quote;
	bool lineComment = false;
	const qsizetype limit = stopAt >= 0 ? std::min<qsizetype>(stopAt, text.size()) : text.size();
	for (qsizetype i = 0; i < limit; ++i) {
		const QChar ch = text.at(i);
		uchar kind = kCodeKind;
		if (lineComment) {
			kind = kCommentKind;
		} else if (blockComment) {
			kind = kCommentKind;
			if (QStringView(text).mid(i).startsWith(syntax.blockEnd)) {
				for (qsizetype j = 0; j < syntax.blockEnd.size() && i + j < text.size(); ++j) {
					if (kinds) {
						(*kinds)[i + j] = kCommentKind;
					}
				}
				i += syntax.blockEnd.size() - 1;
				blockComment = false;
				continue;
			}
		} else if (!quote.isNull()) {
			kind = kStringKind;
			if (ch == QLatin1Char('\\') && syntax.stringEscapes) {
				if (kinds) {
					(*kinds)[i] = kStringKind;
					if (i + 1 < text.size()) {
						(*kinds)[i + 1] = kStringKind;
					}
				}
				++i;
				continue;
			}
			if (ch == quote) {
				quote = QChar();
			}
		} else if (ch == QLatin1Char('"') || (ch == QLatin1Char('\'') && syntax.singleQuotes)) {
			quote = ch;
			kind = kStringKind;
		} else if (blocks && QStringView(text).mid(i).startsWith(syntax.blockStart)) {
			blockComment = true;
			kind = kCommentKind;
			for (qsizetype j = 0; j < syntax.blockStart.size() && i + j < text.size(); ++j) {
				if (kinds) {
					(*kinds)[i + j] = kCommentKind;
				}
			}
			i += syntax.blockStart.size() - 1;
			continue;
		} else if (lineCommentAt(text, i, syntax)) {
			lineComment = true;
			kind = kCommentKind;
		}
		if (kinds) {
			(*kinds)[i] = kind;
		}
	}
	if (kindAt) {
		// The place before `stopAt`: inside whatever is still open there.
		*kindAt = lineComment || blockComment ? kCommentKind : !quote.isNull() ? kStringKind : kCodeKind;
	}
	if (kinds) {
		for (qsizetype i = limit; i < kinds->size(); ++i) {
			(*kinds)[i] = kCodeKind;
		}
	}
	return blockComment;
}

bool isNameCharacter(QChar ch)
{
	return ch.isLetterOrNumber() || ch == QLatin1Char('_');
}

QChar closerFor(QChar opener)
{
	switch (opener.unicode()) {
	case '(': return QLatin1Char(')');
	case '[': return QLatin1Char(']');
	case '{': return QLatin1Char('}');
	case '"': return QLatin1Char('"');
	case '\'': return QLatin1Char('\'');
	default: return {};
	}
}

QChar openerFor(QChar closer)
{
	switch (closer.unicode()) {
	case ')': return QLatin1Char('(');
	case ']': return QLatin1Char('[');
	case '}': return QLatin1Char('{');
	default: return {};
	}
}

bool isOpeningBracket(QChar ch)
{
	return ch == QLatin1Char('(') || ch == QLatin1Char('[') || ch == QLatin1Char('{');
}

bool isClosingBracket(QChar ch)
{
	return ch == QLatin1Char(')') || ch == QLatin1Char(']') || ch == QLatin1Char('}');
}

// The C0 codes but tab, DEL, and the C1 codes: characters fonts draw as
// nothing, which get a box with their code instead.
bool isControlCharacter(QChar ch)
{
	const char16_t code = ch.unicode();
	return (code < 0x20 && code != u'\t') || (code >= 0x7f && code <= 0x9f);
}

// Every code editor alive, so a document's file settings reach each editor
// showing it.
QSet<StudioCodeEditor*>& liveCodeEditors()
{
	static QSet<StudioCodeEditor*> editors;
	return editors;
}

CodeDocumentFile* documentFileOf(const QTextDocument* document, bool create)
{
	if (!document) {
		return nullptr;
	}
	for (QObject* child : document->children()) {
		if (auto* file = dynamic_cast<CodeDocumentFile*>(child)) {
			return file;
		}
	}
	return create ? new CodeDocumentFile(const_cast<QTextDocument*>(document)) : nullptr;
}

// Each editor showing `document` takes its file settings again.
void documentFileChanged(const QTextDocument* document)
{
	for (StudioCodeEditor* editor : std::as_const(liveCodeEditors())) {
		if (editor->document() == document) {
			editor->applyDocumentFile();
		}
	}
}

void applyDocumentFileSettings(CodeDocumentFile* file, QTextDocument* document)
{
	file->settings = file->path.isEmpty() ? EditorConfigSettings {} : resolveEditorConfig(file->path);
	for (QObject* child : document->children()) {
		if (auto* highlighter = qobject_cast<StudioSyntaxHighlighter*>(child)) {
			highlighter->setEightBitText(file->eightBit);
		}
	}
	documentFileChanged(document);
}

// "0xC1": a byte as Quake mods write it.
QString byteName(char16_t code)
{
	return QStringLiteral("0x") + QString::number(code, 16).rightJustified(2, QLatin1Char('0')).toUpper();
}

// Zoom levels, as a browser steps them.
constexpr std::array<int, 13> kZoomSteps = {50, 67, 75, 80, 90, 100, 110, 125, 150, 175, 200, 250, 300};

QColor blend(const QColor& from, const QColor& to, double amount)
{
	return QColor::fromRgbF(
		static_cast<float>(from.redF() + (to.redF() - from.redF()) * amount),
		static_cast<float>(from.greenF() + (to.greenF() - from.greenF()) * amount),
		static_cast<float>(from.blueF() + (to.blueF() - from.blueF()) * amount));
}

// Paints the gutter on behalf of the editor, which owns the text layout, and
// folds or unfolds a pair when its chevron is clicked.
class LineNumberArea final : public QWidget {
public:
	explicit LineNumberArea(StudioCodeEditor* editor)
		: QWidget(editor)
		, m_editor(editor)
	{
		setAccessibleName(QCoreApplication::translate("SlopStudioCodeEditor", "Line numbers"));
		setMouseTracking(true);
	}

	QSize sizeHint() const override
	{
		return {m_editor->lineNumberAreaWidth(), 0};
	}

protected:
	void paintEvent(QPaintEvent* event) override
	{
		m_editor->paintLineNumbers(event);
	}

	void mousePressEvent(QMouseEvent* event) override
	{
		// Beside the sticky strip, a click goes to the pinned line, not to the
		// line scrolled under it.
		if (event->button() == Qt::LeftButton && event->position().y() < m_editor->stickyHeaderHeight()) {
			m_editor->stickyHeaderClicked(qRound(event->position().y()));
			event->accept();
			return;
		}
		const int line = m_editor->foldMarkerLineAt(event->position().toPoint());
		if (event->button() == Qt::LeftButton && line > 0) {
			m_editor->toggleFold(line);
			event->accept();
			return;
		}
		QWidget::mousePressEvent(event);
	}

	void mouseMoveEvent(QMouseEvent* event) override
	{
		const bool overMarker = m_editor->foldMarkerLineAt(event->position().toPoint()) > 0;
		if (overMarker != (cursor().shape() == Qt::PointingHandCursor)) {
			setCursor(overMarker ? Qt::PointingHandCursor : Qt::ArrowCursor);
		}
		QWidget::mouseMoveEvent(event);
	}

	bool event(QEvent* event) override
	{
		if (event->type() == QEvent::ToolTip) {
			const auto* help = static_cast<QHelpEvent*>(event);
			const int line = m_editor->foldMarkerLineAt(help->pos());
			if (line > 0) {
				QToolTip::showText(help->globalPos(), m_editor->foldMarkerToolTip(line), this);
			} else {
				QToolTip::hideText();
			}
			return true;
		}
		return QWidget::event(event);
	}

private:
	StudioCodeEditor* m_editor = nullptr;
};

// The strip above the text holding the opening lines of the blocks the top of
// the view is inside. The editor paints it and answers its clicks.
class StickyHeader final : public QWidget {
public:
	explicit StickyHeader(StudioCodeEditor* editor)
		: QWidget(editor->viewport())
		, m_editor(editor)
	{
		setObjectName(QStringLiteral("codeStickyHeader"));
		setAccessibleName(QCoreApplication::translate("SlopStudioCodeEditor", "Enclosing blocks"));
		setCursor(Qt::PointingHandCursor);
		hide();
	}

protected:
	void paintEvent(QPaintEvent* event) override
	{
		m_editor->paintStickyHeaders(event, this);
	}

	// Every press, release, and double click stops here, so none reaches the
	// lines scrolled under the strip (a Ctrl+click's release would otherwise
	// go to the definition of what lies beneath).
	void mousePressEvent(QMouseEvent* event) override
	{
		if (event->button() == Qt::LeftButton) {
			m_editor->stickyHeaderClicked(qRound(event->position().y()));
		}
		event->accept();
	}

	void mouseReleaseEvent(QMouseEvent* event) override
	{
		event->accept();
	}

	void mouseDoubleClickEvent(QMouseEvent* event) override
	{
		event->accept();
	}

	void mouseMoveEvent(QMouseEvent* event) override
	{
		event->accept();
	}

	void wheelEvent(QWheelEvent* event) override
	{
		// The wheel still scrolls the text.
		event->ignore();
	}

private:
	StudioCodeEditor* m_editor = nullptr;
};

// Marks a line whose brace pair is folded. The document owns it, so the mark
// moves with the line through edits above it, and it keeps the document's
// count of folds as it comes and goes.
class FoldMark final : public QTextBlockUserData {
public:
	explicit FoldMark(CodeFoldState* state)
		: m_state(state)
	{
		if (m_state) {
			++m_state->marks;
		}
	}
	~FoldMark() override
	{
		if (m_state) {
			--m_state->marks;
		}
	}

private:
	QPointer<CodeFoldState> m_state;
};

bool hasFoldMark(const QTextBlock& block)
{
	return dynamic_cast<const FoldMark*>(block.userData()) != nullptr;
}

// For each line that opens a foldable region closing two or more lines
// further on, the line that closes it (0-based): a brace pair, a block
// comment (a QuakeED entity description among them), or, where the language
// has a preprocessor, #if ... #endif. Braces in the language's comments and
// in quoted strings do not count; a line opening more than one region folds
// to the one closing last.
// Past this many characters a file does not fold: the brace scan reads the
// whole file after each pause in typing, which a very large .map would feel.
constexpr int kFoldCharacterLimit = 512 * 1024;

QHash<int, int> braceRegions(const QTextDocument* document, const CodeEditSyntax& syntax)
{
	QHash<int, int> regions;
	if (document->characterCount() > kFoldCharacterLimit) {
		return regions;
	}
	const auto fold = [&regions](int start, int end) {
		if (end - start >= 2) {
			regions[start] = std::max(regions.value(start, 0), end);
		}
	};
	QVector<int> open;
	QVector<int> conditionals;
	bool blockComment = false;
	int commentStart = -1;
	const bool blocks = !syntax.blockStart.isEmpty() && !syntax.blockEnd.isEmpty();
	for (QTextBlock block = document->begin(); block.isValid(); block = block.next()) {
		const QString text = block.text();
		const int line = block.blockNumber();
		if (syntax.preprocessor && !blockComment) {
			const QStringView directive = QStringView(text).trimmed();
			if (directive.startsWith(QLatin1Char('#'))) {
				const QStringView word = directive.mid(1).trimmed();
				if (word.startsWith(QLatin1String("if"))) {
					conditionals << line;
				} else if (word.startsWith(QLatin1String("endif")) && !conditionals.isEmpty()) {
					fold(conditionals.takeLast(), line);
				}
			}
		}
		QChar quote;
		for (qsizetype i = 0; i < text.size(); ++i) {
			const QChar ch = text.at(i);
			if (blockComment) {
				if (ch == syntax.blockEnd.at(0) && QStringView(text).mid(i).startsWith(syntax.blockEnd)) {
					blockComment = false;
					i += syntax.blockEnd.size() - 1;
					fold(commentStart, line);
				}
				continue;
			}
			if (!quote.isNull()) {
				if (ch == QLatin1Char('\\') && syntax.stringEscapes) {
					++i;
				} else if (ch == quote) {
					quote = QChar();
				}
				continue;
			}
			if (lineCommentAt(text, i, syntax)) {
				break;
			}
			if (blocks && ch == syntax.blockStart.at(0) && QStringView(text).mid(i).startsWith(syntax.blockStart)) {
				blockComment = true;
				commentStart = line;
				i += syntax.blockStart.size() - 1;
			} else if (ch == QLatin1Char('"') || (ch == QLatin1Char('\'') && syntax.singleQuotes)) {
				quote = ch;
			} else if (ch == QLatin1Char('{')) {
				open << line;
			} else if (ch == QLatin1Char('}') && !open.isEmpty()) {
				fold(open.takeLast(), line);
			}
		}
	}
	return regions;
}

// A chevron pointing down (open) or toward the text's end (folded).
void drawFoldChevron(QPainter& painter, const QRectF& cell, bool folded, const QColor& color)
{
	const qreal size = std::max<qreal>(3.0, cell.height() * 0.2);
	const QPointF c = cell.center();
	QPolygonF chevron;
	if (folded) {
		chevron << QPointF(c.x() - size * 0.5, c.y() - size) << QPointF(c.x() + size * 0.5, c.y()) << QPointF(c.x() - size * 0.5, c.y() + size);
	} else {
		chevron << QPointF(c.x() - size, c.y() - size * 0.5) << QPointF(c.x(), c.y() + size * 0.5) << QPointF(c.x() + size, c.y() - size * 0.5);
	}
	painter.save();
	painter.setRenderHint(QPainter::Antialiasing);
	QPen pen(color, std::max<qreal>(1.2, size * 0.4));
	pen.setCapStyle(Qt::RoundCap);
	pen.setJoinStyle(Qt::RoundJoin);
	painter.setPen(pen);
	painter.drawPolyline(chevron);
	painter.restore();
}

} // namespace

void setCodeDocumentFile(QTextDocument* document, const QString& path, bool eightBit)
{
	if (!document) {
		return;
	}
	CodeDocumentFile* file = documentFileOf(document, true);
	file->path = path;
	file->eightBit = eightBit;
	applyDocumentFileSettings(file, document);
}

EditorConfigSettings codeDocumentEditorConfig(const QTextDocument* document)
{
	const CodeDocumentFile* file = documentFileOf(document, false);
	return file ? file->settings : EditorConfigSettings {};
}

bool codeDocumentIsEightBit(const QTextDocument* document)
{
	const CodeDocumentFile* file = documentFileOf(document, false);
	return file && file->eightBit;
}

QString codeDocumentEditorConfigNote(const QTextDocument* document)
{
	const CodeDocumentFile* file = documentFileOf(document, false);
	if (!file || !file->settings.applies()) {
		return {};
	}
	QStringList sources;
	for (const QString& source : file->settings.sources()) {
		sources << QDir::toNativeSeparators(source);
	}
	QStringList lines {QCoreApplication::translate("SlopStudioCodeEditor", "EditorConfig: %1, from %2")
			.arg(editorConfigSummary(file->settings), QLocale().createSeparatedList(sources))};
	lines += file->settings.warnings;
	return lines.join(QLatin1Char('\n'));
}

bool prepareCodeDocumentSave(QTextDocument* document, const QString& path, TextFileDocument* format)
{
	if (!document || path.isEmpty()) {
		return false;
	}
	// Read now: the .editorconfig may have changed since the file was shown.
	const EditorConfigSettings settings = resolveEditorConfig(path);
	bool changed = false;
	if (settings.applies()) {
		const QString text = document->toRawText().replace(QChar(0x2029), QLatin1Char('\n'));
		const QVector<TextFileEdit> edits = editorConfigSaveEdits(text, settings);
		if (!edits.isEmpty()) {
			// One undo step, from the last edit back, so the offsets hold.
			QTextCursor cursor(document);
			cursor.beginEditBlock();
			for (auto edit = edits.crbegin(); edit != edits.crend(); ++edit) {
				cursor.setPosition(static_cast<int>(edit->offset));
				cursor.setPosition(static_cast<int>(edit->offset + edit->length), QTextCursor::KeepAnchor);
				if (edit->replacement.isEmpty()) {
					cursor.removeSelectedText();
				} else {
					cursor.insertText(edit->replacement);
				}
			}
			cursor.endEditBlock();
			changed = true;
		}
		const QString saved = changed ? document->toRawText().replace(QChar(0x2029), QLatin1Char('\n')) : text;
		if (format && applyEditorConfigToNewFile(format, settings, saved)) {
			// A new file saved as 8-bit text shows its gold characters.
			if (CodeDocumentFile* file = documentFileOf(document, false); file && file->eightBit != (format->encoding == TextEncoding::Latin1)) {
				file->eightBit = format->encoding == TextEncoding::Latin1;
				applyDocumentFileSettings(file, document);
			}
		}
	}
	// A saved .editorconfig changes what applies to the open files: each reads
	// its settings again once the save has written it.
	if (QFileInfo(path).fileName() == QStringLiteral(".editorconfig")) {
		QTimer::singleShot(0, QCoreApplication::instance(), []() {
			const QSet<CodeDocumentFile*> files = CodeDocumentFile::all();
			for (CodeDocumentFile* file : files) {
				if (CodeDocumentFile::all().contains(file)) {
					applyDocumentFileSettings(file, static_cast<QTextDocument*>(file->parent()));
				}
			}
		});
	}
	return changed;
}

StudioCodeEditor::StudioCodeEditor(QWidget* parent)
	: QPlainTextEdit(parent)
{
	liveCodeEditors().insert(this);
	// Code reads left to right in every locale; the bars around it follow the
	// interface direction. In a right-to-left interface the gutter would
	// otherwise sit over the text with an empty margin on the other side.
	setLayoutDirection(Qt::LeftToRight);
	m_lineNumberArea = new LineNumberArea(this);
	initializeCompletion();
	initializeSnippet();
	// Brace pairs for the gutter and the sticky strip follow a moment after
	// typing stops; meanwhile they move with the lines added or removed.
	m_foldRegionsTimer = new QTimer(this);
	m_foldRegionsTimer->setSingleShot(true);
	m_foldRegionsTimer->setInterval(150);
	connect(m_foldRegionsTimer, &QTimer::timeout, this, [this]() {
		static_cast<void>(foldRegions());
		updateStickyHeaders();
		m_lineNumberArea->update();
		viewport()->update();
	});
	m_contentsConnection = connect(document(), &QTextDocument::contentsChange, this, &StudioCodeEditor::documentContentsChanged);
	m_lastBlockCount = document()->blockCount();
	// A bracket typed for the user stays one to step over while the caret
	// stays on its line, before it.
	connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this]() {
		if (m_autoClosers.isEmpty()) {
			return;
		}
		const QTextCursor caret = textCursor();
		m_autoClosers.erase(std::remove_if(m_autoClosers.begin(), m_autoClosers.end(), [&caret](const QPair<QTextCursor, QChar>& closer) {
			return closer.first.isNull() || closer.first.block() != caret.block() || closer.first.position() < caret.position();
		}), m_autoClosers.end());
	});
	connect(this, &QPlainTextEdit::textChanged, this, &StudioCodeEditor::dismissQuickInfoHint);
	connect(this, &QPlainTextEdit::cursorPositionChanged, this, &StudioCodeEditor::dismissQuickInfoHint);
	connect(verticalScrollBar(), &QScrollBar::valueChanged, this, &StudioCodeEditor::dismissQuickInfoHint);
	connect(horizontalScrollBar(), &QScrollBar::valueChanged, this, &StudioCodeEditor::dismissQuickInfoHint);
	connect(this, &QPlainTextEdit::blockCountChanged, this, [this](int) {
		updateLineNumberAreaWidth();
	});
	connect(this, &QPlainTextEdit::updateRequest, this, [this](const QRect& rect, int dy) {
		updateLineNumberArea(rect, dy);
	});
	// A keystroke moves the caret and changes the text; the band, bracket
	// pair, and uses are worked out once for both. setPlainText() moves the
	// cursor back to the start without always announcing it, which the same
	// deferred pass covers. Scrolling brings other uses into view.
	connect(this, &QPlainTextEdit::cursorPositionChanged, this, &StudioCodeEditor::scheduleHighlight);
	connect(this, &QPlainTextEdit::textChanged, this, &StudioCodeEditor::scheduleHighlight);
	connect(verticalScrollBar(), &QScrollBar::valueChanged, this, &StudioCodeEditor::scheduleHighlight);
	m_stickyHeader = new StickyHeader(this);
	// The pinned lines scroll sideways with the text.
	// A sideways scroll moves the viewport's children, the strip with them;
	// it is put back in place, and repainted scrolled as the text is.
	connect(horizontalScrollBar(), &QScrollBar::valueChanged, this, &StudioCodeEditor::updateStickyHeaders);
	connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this]() {
		m_caretMovedSinceHighlight = true;
	});
	// A fold stays with its opening line; an edit that unpairs its braces,
	// or a caret moved into it, opens it.
	connect(this, &QPlainTextEdit::textChanged, this, [this]() {
		m_foldRegionsDirty = true;
		m_foldRegionsTimer->start();
		applyFolds();
	});
	connect(this, &QPlainTextEdit::cursorPositionChanged, this, &StudioCodeEditor::revealCaret);
	// The caret moved by anything but the carets themselves (a find, Go to
	// Line, an undo) leaves one caret.
	connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this]() {
		if (!m_movingCarets && !m_extraCarets.isEmpty() && !m_columnDragging) {
			clearExtraCarets();
		}
	});
	viewport()->setMouseTracking(true);
	updateLineNumberAreaWidth();
	highlightCurrentLine();
}

StudioCodeEditor::~StudioCodeEditor()
{
	liveCodeEditors().remove(this);
	snippetChanged = {};
	finishSnippet();
}

int StudioCodeEditor::tabWidth() const
{
	const CodeDocumentFile* file = documentFileOf(document(), false);
	return file && file->settings.tabWidth > 0 ? file->settings.tabWidth : 4;
}

void StudioCodeEditor::applyDocumentFile()
{
	// Tab stops are measured in the font, so they follow zoom too (applyZoom).
	setTabStopDistance(QFontMetricsF(font()).horizontalAdvance(QLatin1Char(' ')) * tabWidth());
	m_lineNumberArea->update();
	viewport()->update();
}

QString StudioCodeEditor::characterNote(int position) const
{
	if (position < 0 || position >= document()->characterCount() - 1) {
		return {};
	}
	const char16_t code = document()->characterAt(position).unicode();
	if (codeDocumentIsEightBit(document())) {
		// Quake's console font: 0x80-0xFF are gold copies of 0x00-0x7F, and
		// 0x10-0x1B are its gold brackets and digits (FTEQCC's \[ \] \0-\9).
		if (code >= 0xa1 && code <= 0xfe) {
			return QCoreApplication::translate("SlopStudioCodeEditor", "Gold '%1' (%2)").arg(QString(QChar(static_cast<char16_t>(code ^ 0x80))), byteName(code));
		}
		if (code == 0xa0) {
			return QCoreApplication::translate("SlopStudioCodeEditor", "Gold space (%1)").arg(byteName(code));
		}
		if (code >= 0x80) {
			if (code > 0xff) {
				return {};
			}
			return QCoreApplication::translate("SlopStudioCodeEditor", "Quake character %1, %2 with the high bit set").arg(byteName(code), byteName(code ^ 0x80));
		}
		if (code == 0x10 || code == 0x11) {
			return QCoreApplication::translate("SlopStudioCodeEditor", "Quake gold bracket '%1' (%2)").arg(code == 0x10 ? QStringLiteral("[") : QStringLiteral("]"), byteName(code));
		}
		if (code >= 0x12 && code <= 0x1b) {
			return QCoreApplication::translate("SlopStudioCodeEditor", "Quake gold digit %1 (%2)").arg(code - 0x12).arg(byteName(code));
		}
		if (isControlCharacter(QChar(code))) {
			return QCoreApplication::translate("SlopStudioCodeEditor", "Quake character %1").arg(byteName(code));
		}
		return {};
	}
	if (isControlCharacter(QChar(code))) {
		return QCoreApplication::translate("SlopStudioCodeEditor", "Control character U+%1").arg(QString::number(code, 16).rightJustified(4, QLatin1Char('0')).toUpper());
	}
	return {};
}

QVector<QPair<QRect, int>> StudioCodeEditor::controlCharacterMarks() const
{
	QVector<QPair<QRect, int>> marks;
	constexpr int kMarkLimit = 4000;
	const int bottom = viewport()->height();
	for (QTextBlock block = firstVisibleBlock(); block.isValid() && marks.size() < kMarkLimit; block = block.next()) {
		if (!block.isVisible()) {
			continue;
		}
		const QRectF geometry = blockBoundingGeometry(block).translated(contentOffset());
		if (geometry.top() > bottom) {
			break;
		}
		const QTextLayout* layout = block.layout();
		if (!layout || layout->lineCount() == 0) {
			continue;
		}
		const QString text = block.text();
		for (qsizetype index = 0; index < text.size() && marks.size() < kMarkLimit; ++index) {
			if (!isControlCharacter(text.at(index))) {
				continue;
			}
			const int column = static_cast<int>(index);
			const QTextLine line = layout->lineForTextPosition(column);
			if (!line.isValid()) {
				continue;
			}
			const qreal from = line.cursorToX(column);
			const qreal to = line.cursorToX(column + 1);
			const QRectF place(geometry.left() + layout->position().x() + std::min(from, to), geometry.top() + layout->position().y() + line.y(),
				std::abs(to - from), line.height());
			marks.append({place.toAlignedRect(), block.position() + column});
		}
	}
	return marks;
}

void StudioCodeEditor::scheduleHighlight()
{
	if (m_highlightScheduled) {
		return;
	}
	m_highlightScheduled = true;
	QMetaObject::invokeMethod(this, [this]() {
		m_highlightScheduled = false;
		highlightCurrentLine();
		updateStickyHeaders();
		// A caret moved under the strip, by Up at the top of the view or a
		// find, is brought out below it. One above the view, where a tab or a
		// reload that restores its scroll position leaves it, stays there:
		// only from the first block shown on is its position known.
		if (m_caretMovedSinceHighlight && stickyHeaderHeight() > 0
			&& textCursor().block().blockNumber() >= firstVisibleBlock().blockNumber()) {
			const int covered = stickyHeaderHeight() - cursorRect().top();
			if (covered > 0) {
				const int lineHeight = std::max(1, fontMetrics().lineSpacing());
				verticalScrollBar()->setValue(std::max(0, verticalScrollBar()->value() - (covered + lineHeight - 1) / lineHeight));
				updateStickyHeaders();
			}
		}
		m_caretMovedSinceHighlight = false;
		m_lineNumberArea->update();
	}, Qt::QueuedConnection);
}

void StudioCodeEditor::setStickyHeadersEnabled(bool enabled)
{
	m_stickyHeadersEnabled = enabled;
	updateStickyHeaders();
}

bool StudioCodeEditor::stickyHeadersEnabled() const
{
	return m_stickyHeadersEnabled;
}

int StudioCodeEditor::stickyHeaderHeight() const
{
	return m_stickyHeader && m_stickyHeader->isVisible() ? m_stickyHeader->height() : 0;
}

QVector<int> StudioCodeEditor::stickyHeaderLines() const
{
	QVector<int> lines;
	for (const int line : m_stickyLines) {
		lines << line + 1;
	}
	return lines;
}

void StudioCodeEditor::updateStickyHeaders()
{
	if (!m_stickyHeader) {
		return;
	}
	constexpr int kMostPinned = 3;
	QVector<int> lines;
	const QTextBlock top = firstVisibleBlock();
	if (m_stickyHeadersEnabled && top.isValid()) {
		const QHash<int, int>& regions = foldRegionsForView();
		// The blocks holding `line` whose opening lines are above the view,
		// innermost last.
		const auto holding = [&regions, &top](int line) {
			QVector<int> starts;
			for (auto it = regions.cbegin(); it != regions.cend(); ++it) {
				if (it.key() < top.blockNumber() && it.key() < line && line <= it.value()) {
					starts << it.key();
				}
			}
			std::sort(starts.begin(), starts.end());
			return starts;
		};
		// The strip covers the view's top lines, so what it pins is what holds
		// the first line below it.
		QVector<int> starts = holding(top.blockNumber());
		starts = holding(top.blockNumber() + static_cast<int>(std::min<qsizetype>(starts.size(), kMostPinned)));
		if (starts.size() > kMostPinned) {
			starts = starts.mid(starts.size() - kMostPinned);
		}
		for (const int start : std::as_const(starts)) {
			QTextBlock header = document()->findBlockByNumber(start);
			// Pairs from before the last edit can name a line no longer there.
			if (!header.isValid()) {
				continue;
			}
			// A brace alone on its line: its block is named by the line before.
			if (header.text().trimmed() == QStringLiteral("{")) {
				QTextBlock previous = header.previous();
				while (previous.isValid() && previous.text().trimmed().isEmpty()) {
					previous = previous.previous();
				}
				header = previous.isValid() ? previous : header;
			}
			lines << header.blockNumber();
		}
	}
	m_stickyLines = lines;
	// What the strip shows, for screen readers: the pinned lines' text.
	QStringList spoken;
	for (const int line : std::as_const(lines)) {
		spoken << document()->findBlockByNumber(line).text().trimmed();
	}
	m_stickyHeader->setAccessibleDescription(spoken.join(QStringLiteral("; ")));
	const int lineHeight = fontMetrics().lineSpacing();
	m_stickyHeader->setGeometry(0, 0, viewport()->width(), static_cast<int>(lines.size()) * lineHeight + (lines.isEmpty() ? 0 : 1));
	m_stickyHeader->setVisible(!lines.isEmpty());
	m_stickyHeader->update();
	m_lineNumberArea->update();
}

void StudioCodeEditor::paintStickyHeaders(QPaintEvent* event, QWidget* surface)
{
	Q_UNUSED(event);
	const StudioThemeTokens& theme = currentStudioTheme();
	const StudioThemeColors& c = theme.colors;
	QPainter painter(surface);
	painter.fillRect(surface->rect(), theme.highContrast ? c.input : blend(c.input, c.panel, 0.5));
	const int lineHeight = fontMetrics().lineSpacing();
	for (int row = 0; row < m_stickyLines.size(); ++row) {
		const QTextBlock block = document()->findBlockByNumber(m_stickyLines.at(row));
		if (!block.isValid() || !block.layout()) {
			continue;
		}
		// Laid out before it is drawn, with its highlighting, as the editor
		// draws it and scrolled sideways as the text is. A wrapped line
		// shows its first row only, so each pinned line keeps one row.
		blockBoundingRect(block);
		painter.save();
		painter.setClipRect(QRect(0, row * lineHeight, surface->width(), lineHeight));
		block.layout()->draw(&painter, QPointF(contentOffset().x(), row * lineHeight));
		painter.restore();
	}
	painter.setPen(theme.highContrast ? c.text : c.border);
	painter.drawLine(0, surface->height() - 1, surface->width(), surface->height() - 1);
}

void StudioCodeEditor::stickyHeaderClicked(int y)
{
	const int row = y / std::max(1, fontMetrics().lineSpacing());
	if (row < 0 || row >= m_stickyLines.size()) {
		return;
	}
	setTextCursor(QTextCursor(document()->findBlockByNumber(m_stickyLines.at(row))));
	centerCursor();
	setFocus(Qt::MouseFocusReason);
}

int StudioCodeEditor::foldColumnWidth() const
{
	return fontMetrics().height();
}

int StudioCodeEditor::lineNumberAreaWidth() const
{
	int digits = 1;
	int maximum = std::max(1, blockCount());
	while (maximum >= 10) {
		maximum /= 10;
		++digits;
	}
	// Room for at least three digits so the text does not shift at line 100,
	// then the fold chevrons' column.
	digits = std::max(digits, 3);
	return 12 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits + foldColumnWidth();
}

void StudioCodeEditor::paintLineNumbers(QPaintEvent* event)
{
	const StudioThemeTokens& theme = currentStudioTheme();
	const StudioThemeColors& c = theme.colors;
	QPainter painter(m_lineNumberArea);
	painter.fillRect(event->rect(), theme.highContrast ? c.input : blend(c.input, c.panel, 0.6));
	painter.setPen(c.borderSubtle);
	painter.drawLine(m_lineNumberArea->width() - 1, event->rect().top(), m_lineNumberArea->width() - 1, event->rect().bottom());
	painter.setFont(font());

	const int currentBlock = textCursor().blockNumber();
	QTextBlock block = firstVisibleBlock();
	int blockNumber = block.blockNumber();
	int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
	int bottom = top + qRound(blockBoundingRect(block).height());
	const int lineHeight = fontMetrics().height();
	const int foldColumn = foldColumnWidth();
	const int foldLeft = m_lineNumberArea->width() - foldColumn - 2;
	const QHash<int, int>& regions = foldRegionsForView();
	while (block.isValid() && top <= event->rect().bottom()) {
		if (block.isVisible() && bottom >= event->rect().top()) {
			painter.setPen(blockNumber == currentBlock ? c.text : c.textFaint);
			painter.drawText(0, top, foldLeft - 2, lineHeight, Qt::AlignRight | Qt::AlignVCenter,
				QString::number(blockNumber + 1));
			// A folded pair's chevron is drawn at full strength, so it is
			// found among the open ones.
			if (regions.contains(blockNumber)) {
				const bool folded = hasFoldMark(block);
				drawFoldChevron(painter, QRectF(foldLeft, top, foldColumn, lineHeight), folded, folded ? c.text : c.textFaint);
			}
		}
		block = block.next();
		top = bottom;
		bottom = top + qRound(blockBoundingRect(block).height());
		++blockNumber;
	}
	// Beside the pinned strip, the pinned lines' own numbers, not those of the
	// lines scrolled under it.
	if (!m_stickyLines.isEmpty() && m_stickyHeader && m_stickyHeader->isVisible()) {
		const int stripHeight = m_stickyHeader->height();
		const int stickyLineHeight = fontMetrics().lineSpacing();
		painter.fillRect(QRect(0, 0, m_lineNumberArea->width() - 1, stripHeight), theme.highContrast ? c.input : blend(c.input, c.panel, 0.5));
		painter.setPen(c.textFaint);
		for (int row = 0; row < m_stickyLines.size(); ++row) {
			painter.drawText(0, row * stickyLineHeight, foldLeft - 2, stickyLineHeight, Qt::AlignRight | Qt::AlignVCenter,
				QString::number(m_stickyLines.at(row) + 1));
		}
		painter.setPen(theme.highContrast ? c.text : c.border);
		painter.drawLine(0, stripHeight - 1, m_lineNumberArea->width(), stripHeight - 1);
	}
}

void StudioCodeEditor::setBaseFont(const QFont& font)
{
	m_baseFont = font;
	applyZoom();
}

int StudioCodeEditor::zoomPercent() const
{
	return m_zoomPercent;
}

int StudioCodeEditor::setZoomPercent(int percent)
{
	const int clamped = std::clamp(percent, kZoomSteps.front(), kZoomSteps.back());
	if (clamped != m_zoomPercent) {
		m_zoomPercent = clamped;
		applyZoom();
		if (zoomChanged) {
			zoomChanged(m_zoomPercent);
		}
	}
	return m_zoomPercent;
}

bool StudioCodeEditor::zoomInStep()
{
	const auto next = std::upper_bound(kZoomSteps.cbegin(), kZoomSteps.cend(), m_zoomPercent);
	if (next == kZoomSteps.cend()) {
		return false;
	}
	setZoomPercent(*next);
	return true;
}

bool StudioCodeEditor::zoomOutStep()
{
	const auto next = std::lower_bound(kZoomSteps.cbegin(), kZoomSteps.cend(), m_zoomPercent);
	if (next == kZoomSteps.cbegin()) {
		return false;
	}
	setZoomPercent(*std::prev(next));
	return true;
}

void StudioCodeEditor::applyZoom()
{
	QFont zoomed = m_baseFont;
	if (m_baseFont.pointSizeF() > 0) {
		zoomed.setPointSizeF(m_baseFont.pointSizeF() * m_zoomPercent / 100.0);
	} else if (m_baseFont.pixelSize() > 0) {
		zoomed.setPixelSize(std::max(4, qRound(m_baseFont.pixelSize() * m_zoomPercent / 100.0)));
	}
	setFont(zoomed);
	// Tab stops are measured in the font, so they grow with it.
	setTabStopDistance(QFontMetricsF(zoomed).horizontalAdvance(QLatin1Char(' ')) * tabWidth());
}

void StudioCodeEditor::wheelEvent(QWheelEvent* event)
{
	// An editable text view only scrolls on Ctrl+wheel; the studio zooms, as a
	// browser or an IDE does. A notch is 120 units, however the wheel reports.
	if (event->modifiers() & Qt::ControlModifier) {
		m_wheelZoom += event->angleDelta().y();
		while (m_wheelZoom >= 120) {
			m_wheelZoom -= 120;
			zoomInStep();
		}
		while (m_wheelZoom <= -120) {
			m_wheelZoom += 120;
			zoomOutStep();
		}
		event->accept();
		return;
	}
	QPlainTextEdit::wheelEvent(event);
}

void StudioCodeEditor::mousePressEvent(QMouseEvent* event)
{
	// Alt with a drag selects a column, one caret per line; any other click
	// goes back to one caret.
	const auto columnAt = [this](const QPoint& point) {
		const QTextCursor at = cursorForPosition(point);
		const qreal width = std::max<qreal>(1.0, QFontMetricsF(font()).horizontalAdvance(QLatin1Char(' ')));
		const qreal x = point.x() - contentOffset().x() - document()->documentMargin();
		return std::pair<int, int> {at.blockNumber(), std::max(0, qRound(x / width))};
	};
	if (event->button() == Qt::LeftButton && (event->modifiers() & Qt::AltModifier)) {
		const auto [line, column] = columnAt(event->position().toPoint());
		m_columnDragging = true;
		setColumnSelection(line, column, line, column);
		setFocus(Qt::MouseFocusReason);
		event->accept();
		return;
	}
	clearExtraCarets();
	// A click on a folded line's badge unfolds it.
	if (event->button() == Qt::LeftButton) {
		for (const auto& [badge, line] : foldBadges()) {
			if (badge.contains(event->position().toPoint())) {
				setFolded(line, false);
				event->accept();
				return;
			}
		}
	}
	QPlainTextEdit::mousePressEvent(event);
}

void StudioCodeEditor::mouseMoveEvent(QMouseEvent* event)
{
	dismissQuickInfoHint();
	if (m_columnDragging && (event->buttons() & Qt::LeftButton)) {
		const QPoint point = event->position().toPoint();
		const qreal width = std::max<qreal>(1.0, QFontMetricsF(font()).horizontalAdvance(QLatin1Char(' ')));
		const int column = std::max(0, qRound((point.x() - contentOffset().x() - document()->documentMargin()) / width));
		setColumnSelection(m_columnAnchorLine, m_columnAnchorColumn, cursorForPosition(point).blockNumber(), column);
		event->accept();
		return;
	}
	QPlainTextEdit::mouseMoveEvent(event);
	bool overBadge = false;
	for (const auto& badge : foldBadges()) {
		overBadge = overBadge || badge.first.contains(event->position().toPoint());
	}
	if (overBadge != m_overFoldBadge) {
		m_overFoldBadge = overBadge;
		viewport()->setCursor(overBadge ? Qt::PointingHandCursor : Qt::IBeamCursor);
	}
}

bool StudioCodeEditor::requestQuickInfoAt(const QPoint& point, const QPoint& global)
{
	dismissQuickInfoHint();
	m_hoverProblem.clear();
	if (!viewport()->rect().contains(point) || point.y() < stickyHeaderHeight()) { return false; }
	for (const auto& badge : foldBadges()) { if (badge.first.contains(point)) { return false; } }
	auto at = cursorForPosition(point); const auto rect = cursorRect(at);
	if (point.y() < rect.top() || point.y() > rect.bottom()) { return false; }
	if (point.x() < rect.left() && at.positionInBlock() > 0) { at.movePosition(QTextCursor::PreviousCharacter); }
	const auto line = at.block().text();
	const bool onText = at.positionInBlock() < line.size() && !line[at.positionInBlock()].isSpace();
	// An underlined problem says what it is with or without a language
	// server; a marked range may cover spaces too.
	if (problemAt && at.positionInBlock() <= line.size()) { m_hoverProblem = problemAt(at.position()).trimmed(); }
	// A gold or control character says what it is, after any problem there.
	if (const QString note = at.positionInBlock() < line.size() ? characterNote(at.position()) : QString(); !note.isEmpty()) {
		m_hoverProblem = m_hoverProblem.isEmpty() ? note : m_hoverProblem + QLatin1Char('\n') + note;
	}
	bool requested = false;
	if (quickInfoRequested && onText) { requested = quickInfoRequested(at.position(), global); }
	if (!m_hoverProblem.isEmpty()) {
		// Shown at once; a language server's answer arriving later replaces
		// it, and can lead with hoverProblem() to keep it.
		QToolTip::showText(global, QStringLiteral("<p style='white-space:pre-wrap'>") + m_hoverProblem.toHtmlEscaped() + QStringLiteral("</p>"), this);
		requested = true;
	}
	m_quickInfoHintActive = requested; return m_quickInfoHintActive;
}

QString StudioCodeEditor::hoverProblem() const
{
	return m_hoverProblem;
}

void StudioCodeEditor::dismissQuickInfoHint()
{
	if (!m_quickInfoHintActive) { return; }
	m_quickInfoHintActive = false; QToolTip::hideText();
	if (quickInfoDismissed) { quickInfoDismissed(); }
}

bool StudioCodeEditor::viewportEvent(QEvent* event)
{
	if (event->type() == QEvent::ToolTip) {
		const auto* help = static_cast<QHelpEvent*>(event);
		requestQuickInfoAt(help->pos(), help->globalPos()); return true;
	}
	if (event->type() == QEvent::Leave || event->type() == QEvent::Hide) { dismissQuickInfoHint(); }
	return QPlainTextEdit::viewportEvent(event);
}

namespace {

QString foldBadgeLabel(int hiddenLines)
{
	return QStringLiteral("\u2026 %1").arg(QCoreApplication::translate("SlopStudioCodeEditor", "%n line(s)", nullptr, hiddenLines));
}

} // namespace

QVector<QPair<QRect, int>> StudioCodeEditor::foldBadges() const
{
	// Worked out from the layout each time, not kept from the last paint: a
	// paint of only the caret's rectangle would forget the badges below it.
	QVector<QPair<QRect, int>> badges;
	const QHash<int, int>& regions = foldRegionsForView();
	const QFontMetrics metrics(font());
	const int bottom = viewport()->height();
	for (QTextBlock block = firstVisibleBlock(); block.isValid(); block = block.next()) {
		if (!block.isVisible()) {
			continue;
		}
		const QRectF geometry = blockBoundingGeometry(block).translated(contentOffset());
		if (geometry.top() > bottom) {
			break;
		}
		const int end = hasFoldMark(block) ? regions.value(block.blockNumber(), -1) : -1;
		const QTextLayout* layout = block.layout();
		if (end < 0 || !layout || layout->lineCount() == 0) {
			continue;
		}
		const QTextLine last = layout->lineAt(layout->lineCount() - 1);
		const QString label = foldBadgeLabel(end - block.blockNumber() - 1);
		const qreal x = geometry.left() + layout->position().x() + last.x() + last.naturalTextWidth() + metrics.horizontalAdvance(QLatin1Char(' '));
		const qreal y = geometry.top() + layout->position().y() + last.y();
		badges.append({QRect(qRound(x), qRound(y) + 1, metrics.horizontalAdvance(label) + 12, qRound(last.height()) - 2), block.blockNumber()});
	}
	return badges;
}

void StudioCodeEditor::paintEvent(QPaintEvent* event)
{
	QPlainTextEdit::paintEvent(event);
	// Each folded line ends in a badge counting the lines it hides.
	const QHash<int, int>& regions = foldRegionsForView();
	const StudioThemeTokens& theme = currentStudioTheme();
	QPainter painter(viewport());
	for (const auto& [badge, line] : foldBadges()) {
		if (!badge.intersects(event->rect())) {
			continue;
		}
		const QString label = foldBadgeLabel(regions.value(line) - line - 1);
		painter.setRenderHint(QPainter::Antialiasing);
		painter.setPen(theme.highContrast ? theme.colors.text : theme.colors.borderSubtle);
		painter.setBrush(blend(theme.colors.input, theme.colors.text, theme.light ? 0.06 : 0.10));
		painter.drawRoundedRect(QRectF(badge).adjusted(0.5, 0.5, -0.5, -0.5), 3, 3);
		painter.setPen(theme.highContrast ? theme.colors.text : theme.colors.textMuted);
		painter.drawText(badge, Qt::AlignCenter, label);
	}
	// Control characters, which fonts draw as nothing, as a box holding their
	// code in hex in the room the highlighter leaves; gold in 8-bit text,
	// where they are Quake's characters. The text itself is untouched.
	const QVector<QPair<QRect, int>> controls = controlCharacterMarks();
	if (!controls.isEmpty()) {
		const StudioSyntaxTheme syntax = studioSyntaxTheme(theme.light, theme.highContrast);
		const QColor ink = codeDocumentIsEightBit(document()) ? syntax.goldText : (theme.highContrast ? theme.colors.text : theme.colors.textMuted);
		QFont small = font();
		if (small.pointSizeF() > 0) {
			small.setPointSizeF(std::max(5.0, small.pointSizeF() * 0.62));
		} else if (small.pixelSize() > 0) {
			small.setPixelSize(std::max(6, qRound(small.pixelSize() * 0.62)));
		}
		const QFontMetrics smallMetrics(small);
		painter.save();
		painter.setFont(small);
		painter.setRenderHint(QPainter::Antialiasing);
		for (const auto& [place, position] : controls) {
			if (!place.intersects(event->rect())) {
				continue;
			}
			const QRect box = place.adjusted(1, 2, -1, -2);
			painter.setPen(QPen(ink, theme.highContrast ? 1.5 : 1.0));
			painter.setBrush(blend(theme.colors.input, ink, theme.highContrast ? 0.25 : 0.14));
			painter.drawRoundedRect(QRectF(box).adjusted(0.5, 0.5, -0.5, -0.5), 2, 2);
			const QString label = QString::number(document()->characterAt(position).unicode(), 16).rightJustified(2, QLatin1Char('0')).toUpper();
			if (smallMetrics.horizontalAdvance(label) <= box.width() - 2) {
				painter.setPen(ink);
				painter.drawText(box, Qt::AlignCenter, label);
			}
		}
		painter.restore();
	}
	// The carets besides the editor's own, drawn as its caret is.
	for (const QTextCursor& caret : std::as_const(m_extraCarets)) {
		const QRect rect = cursorRect(caret);
		if (rect.intersects(event->rect())) {
			painter.fillRect(QRect(rect.left(), rect.top(), std::max(2, cursorWidth()), rect.height()), theme.colors.text);
		}
	}
}

const QHash<int, int>& StudioCodeEditor::foldRegions() const
{
	// The revision moves as an edit begins, before the caret signal that can
	// reach here ahead of textChanged; a stale answer there would drop the
	// marks of every fold below the edit.
	const QTextDocument* text = document();
	if (m_foldRegionsDirty || m_foldRegionsDocument != text || m_foldRegionsRevision != text->revision()) {
		m_foldRegions = braceRegions(text, editSyntax());
		m_foldRegionsDocument = text;
		m_foldRegionsRevision = text->revision();
		m_foldRegionsDirty = false;
		m_foldRegionsTimer->stop();
	}
	return m_foldRegions;
}

const QHash<int, int>& StudioCodeEditor::foldRegionsForView() const
{
	// The pairs worked out before the last edits, moved with their lines,
	// until the pause after typing; another document's are never shown.
	if (m_foldRegionsDocument != document()) {
		return foldRegions();
	}
	if (m_foldRegionsDirty || m_foldRegionsRevision != document()->revision()) {
		if (!m_foldRegionsTimer->isActive()) {
			m_foldRegionsTimer->start();
		}
	}
	return m_foldRegions;
}

void StudioCodeEditor::documentContentsChanged(int position, int removed, int added)
{
	Q_UNUSED(removed);
	Q_UNUSED(added);
	const int blocks = document()->blockCount();
	const int delta = blocks - m_lastBlockCount;
	m_lastBlockCount = blocks;
	if (delta == 0 || m_foldRegions.isEmpty() || m_foldRegionsDocument != document()) {
		return;
	}
	// Lines below the edit move by the lines it added or removed.
	const int line = document()->findBlock(position).blockNumber();
	QHash<int, int> shifted;
	for (auto it = m_foldRegions.cbegin(); it != m_foldRegions.cend(); ++it) {
		const int start = it.key() > line ? it.key() + delta : it.key();
		const int end = it.value() > line ? it.value() + delta : it.value();
		if (start >= 0 && end - start >= 2 && end < blocks) {
			shifted[start] = std::max(shifted.value(start, 0), end);
		}
	}
	m_foldRegions = shifted;
}

CodeFoldState* StudioCodeEditor::foldState() const
{
	QTextDocument* text = document();
	if (!m_foldState || m_foldStateDocument != text) {
		m_foldState.clear();
		for (QObject* child : text->children()) {
			if (auto* state = dynamic_cast<CodeFoldState*>(child)) {
				m_foldState = state;
				break;
			}
		}
		if (!m_foldState) {
			m_foldState = new CodeFoldState(text);
		}
		m_foldStateDocument = text;
	}
	return m_foldState;
}

void StudioCodeEditor::applyFolds()
{
	if (m_applyingFolds) {
		return;
	}
	QTextDocument* text = document();
	// Most files have no folds, and nothing to do: the document keeps count
	// of its fold marks, so this costs nothing per keystroke.
	CodeFoldState* state = foldState();
	if (state->marks <= 0 && !state->hidden) {
		return;
	}
	{
		const QScopedValueRollback<bool> guard(m_applyingFolds, true);
		const QHash<int, int>& regions = foldRegions();
		int hideUntil = -1;
		int from = -1;
		int to = -1;
		bool hidden = false;
		for (QTextBlock block = text->begin(); block.isValid(); block = block.next()) {
			const int line = block.blockNumber();
			const bool visible = line >= hideUntil;
			hidden = hidden || !visible;
			if (block.isVisible() != visible) {
				block.setVisible(visible);
				from = from < 0 ? block.position() : from;
				to = block.position() + block.length();
			}
			if (hasFoldMark(block)) {
				const int end = regions.value(line, -1);
				if (end < 0) {
					// Enter at the start of a folded line leaves the mark on
					// the new blank line above; it goes with the line it was on.
					const QTextBlock next = block.next();
					if (block.text().trimmed().isEmpty() && next.isValid() && regions.contains(next.blockNumber()) && !hasFoldMark(next)) {
						QTextBlock moved = next;
						moved.setUserData(new FoldMark(state));
					}
					block.setUserData(nullptr);
				} else {
					hideUntil = std::max(hideUntil, end);
				}
			}
		}
		state->hidden = hidden;
		if (from >= 0) {
			text->markContentsDirty(from, std::min(to, text->characterCount()) - from);
			viewport()->update();
			m_lineNumberArea->update();
		}
	}
	// An edit can leave the caret on a line a fold now hides, such as a new
	// line typed at the end of a folded one; that fold opens.
	if (!textCursor().block().isVisible()) {
		revealCaret();
	}
}

void StudioCodeEditor::revealCaret()
{
	const QTextBlock caret = textCursor().block();
	if (caret.isVisible() || m_applyingFolds) {
		return;
	}
	const int line = caret.blockNumber();
	const QHash<int, int>& regions = foldRegions();
	int first = 0;
	int last = 0;
	for (QTextBlock block = document()->begin(); block.isValid() && block.blockNumber() < line; block = block.next()) {
		const int end = regions.value(block.blockNumber(), -1);
		if (end > line && hasFoldMark(block)) {
			block.setUserData(nullptr);
			if (first == 0) {
				first = block.blockNumber() + 2;
				last = end;
			}
		}
	}
	applyFolds();
	ensureCursorVisible();
	if (foldChanged && first > 0) {
		foldChanged(first, last, false);
	}
}

void StudioCodeEditor::unfoldLines(int first, int last)
{
	const QHash<int, int>& regions = foldRegions();
	bool changed = false;
	for (QTextBlock block = document()->begin(); block.isValid() && block.blockNumber() <= last; block = block.next()) {
		if (hasFoldMark(block) && regions.value(block.blockNumber(), -1) >= first) {
			block.setUserData(nullptr);
			changed = true;
		}
	}
	if (changed) {
		applyFolds();
	}
}

bool StudioCodeEditor::setFolded(int line, bool folded)
{
	const int end = foldRegions().value(line, -1);
	QTextBlock block = document()->findBlockByNumber(line);
	if (end < 0 || !block.isValid() || hasFoldMark(block) == folded) {
		return false;
	}
	if (folded) {
		// The caret leaves the lines about to be hidden for the fold's own line.
		const int caret = textCursor().blockNumber();
		if (caret > line && caret < end) {
			QTextCursor cursor = textCursor();
			cursor.setPosition(block.position() + block.length() - 1);
			setTextCursor(cursor);
		}
		block.setUserData(new FoldMark(foldState()));
	} else {
		block.setUserData(nullptr);
	}
	applyFolds();
	ensureCursorVisible();
	if (foldChanged) {
		foldChanged(line + 2, end, folded);
	}
	return true;
}

bool StudioCodeEditor::foldAtCaret()
{
	const int line = textCursor().blockNumber();
	const QHash<int, int>& regions = foldRegions();
	int innermost = -1;
	for (auto it = regions.cbegin(); it != regions.cend(); ++it) {
		if (it.key() <= line && line <= it.value() && it.key() > innermost && !hasFoldMark(document()->findBlockByNumber(it.key()))) {
			innermost = it.key();
		}
	}
	return innermost >= 0 && setFolded(innermost, true);
}

bool StudioCodeEditor::unfoldAtCaret()
{
	return setFolded(textCursor().blockNumber(), false);
}

bool StudioCodeEditor::toggleFold(int line)
{
	const QTextBlock block = document()->findBlockByNumber(line - 1);
	return block.isValid() && setFolded(line - 1, !hasFoldMark(block));
}

int StudioCodeEditor::foldAll()
{
	const QHash<int, int> regions = foldRegions();
	const int caret = textCursor().blockNumber();
	int outermost = -1;
	int count = 0;
	for (auto it = regions.cbegin(); it != regions.cend(); ++it) {
		QTextBlock block = document()->findBlockByNumber(it.key());
		if (!hasFoldMark(block)) {
			block.setUserData(new FoldMark(foldState()));
			++count;
		}
		if (it.key() < caret && caret < it.value() && (outermost < 0 || it.key() < outermost)) {
			outermost = it.key();
		}
	}
	// The caret waits on the outermost fold's line rather than inside it.
	if (outermost >= 0) {
		const QTextBlock block = document()->findBlockByNumber(outermost);
		QTextCursor cursor = textCursor();
		cursor.setPosition(block.position() + block.length() - 1);
		setTextCursor(cursor);
	}
	applyFolds();
	ensureCursorVisible();
	return count;
}

int StudioCodeEditor::unfoldAll()
{
	int count = 0;
	for (QTextBlock block = document()->begin(); block.isValid(); block = block.next()) {
		if (hasFoldMark(block)) {
			block.setUserData(nullptr);
			++count;
		}
	}
	applyFolds();
	return count;
}

QVector<int> StudioCodeEditor::highlightedUses() const
{
	return m_highlightedUses;
}

QVector<int> StudioCodeEditor::foldedLines() const
{
	QVector<int> lines;
	for (QTextBlock block = document()->begin(); block.isValid(); block = block.next()) {
		if (hasFoldMark(block)) {
			lines << block.blockNumber() + 1;
		}
	}
	return lines;
}

int StudioCodeEditor::foldMarkerLineAt(const QPoint& position) const
{
	if (position.x() < m_lineNumberArea->width() - foldColumnWidth() - 4 || position.y() < stickyHeaderHeight()) {
		return 0;
	}
	const QHash<int, int>& regions = foldRegionsForView();
	for (QTextBlock block = firstVisibleBlock(); block.isValid(); block = block.next()) {
		if (!block.isVisible()) {
			continue;
		}
		const QRectF geometry = blockBoundingGeometry(block).translated(contentOffset());
		if (geometry.top() > position.y()) {
			break;
		}
		if (position.y() < geometry.bottom()) {
			return regions.contains(block.blockNumber()) ? block.blockNumber() + 1 : 0;
		}
	}
	return 0;
}

QString StudioCodeEditor::foldMarkerToolTip(int line) const
{
	const int end = foldRegionsForView().value(line - 1, -1);
	if (end < 0) {
		return {};
	}
	return hasFoldMark(document()->findBlockByNumber(line - 1))
		? QCoreApplication::translate("SlopStudioCodeEditor", "Unfold lines %1 to %2").arg(line + 1).arg(end)
		: QCoreApplication::translate("SlopStudioCodeEditor", "Fold lines %1 to %2").arg(line + 1).arg(end);
}

void StudioCodeEditor::mouseReleaseEvent(QMouseEvent* event)
{
	if (m_columnDragging) {
		m_columnDragging = false;
		event->accept();
		return;
	}
	// The press put the caret on the name; a click, not a drag, asks for it.
	QPlainTextEdit::mouseReleaseEvent(event);
	if (event->button() == Qt::LeftButton && (event->modifiers() & Qt::ControlModifier) && !textCursor().hasSelection() && definitionRequested) {
		definitionRequested();
	}
}

QString StudioCodeEditor::wordBeforeCaret() const
{
	const QTextCursor cursor = textCursor();
	const QString line = cursor.block().text().left(cursor.positionInBlock());
	return line.mid(languageWordStart(line, int(line.size())));
}

void StudioCodeEditor::insertCompletion(const QString& completion)
{
	if (isReadOnly() || m_completionDocument != document()) { return; }
	// What was typed of the name is replaced, in one undo step, so the case
	// the completion has is the case that ends up in the file.
	runSnippetEdit([&]() {
		QTextCursor cursor = textCursor();
		cursor.beginEditBlock();
		cursor.setPosition(cursor.position() - int(wordBeforeCaret().size()), QTextCursor::KeepAnchor);
		cursor.insertText(completion);
		cursor.endEditBlock();
		setTextCursor(cursor);
	});
}

void StudioCodeEditor::resizeEvent(QResizeEvent* event)
{
	QPlainTextEdit::resizeEvent(event);
	const QRect contents = contentsRect();
	m_lineNumberArea->setGeometry(QRect(contents.left(), contents.top(), lineNumberAreaWidth(), contents.height()));
	updateStickyHeaders();
}

namespace {

// The first and last line a selection covers. A selection that ends at the
// very start of a line does not take that line with it.
std::pair<QTextBlock, QTextBlock> selectedLineRange(const QPlainTextEdit* editor)
{
	const QTextCursor cursor = editor->textCursor();
	const int start = std::min(cursor.anchor(), cursor.position());
	const int end = std::max(cursor.anchor(), cursor.position());
	const QTextDocument* document = editor->document();
	const QTextBlock first = document->findBlock(start);
	QTextBlock last = document->findBlock(end);
	if (end > start && last.position() == end && last != first) {
		last = last.previous();
	}
	return {first, last};
}

QString linesText(const QTextBlock& first, const QTextBlock& last)
{
	QStringList lines;
	for (QTextBlock block = first; block.isValid(); block = block.next()) {
		lines << block.text();
		if (block == last) {
			break;
		}
	}
	return lines.join(QLatin1Char('\n'));
}

int leadingWhitespace(const QString& text)
{
	int count = 0;
	while (count < text.size() && text.at(count).isSpace()) {
		++count;
	}
	return count;
}

} // namespace

bool StudioCodeEditor::toggleLineComment(const QString& token)
{
	if (token.isEmpty() || isReadOnly()) {
		return false;
	}
	const auto [first, last] = selectedLineRange(this);
	bool any = false;
	bool allCommented = true;
	int column = -1;
	for (QTextBlock block = first; block.isValid(); block = block.next()) {
		const QString text = block.text();
		const int indent = leadingWhitespace(text);
		if (indent < text.size()) {
			any = true;
			allCommented = allCommented && text.mid(indent).startsWith(token);
			column = column < 0 ? indent : std::min(column, indent);
		}
		if (block == last) {
			break;
		}
	}
	if (!any) {
		return false;
	}
	QTextCursor edit(document());
	edit.beginEditBlock();
	for (QTextBlock block = first; block.isValid(); block = block.next()) {
		const QString text = block.text();
		const int indent = leadingWhitespace(text);
		if (indent < text.size()) {
			if (allCommented) {
				int length = static_cast<int>(token.size());
				if (indent + length < text.size() && text.at(indent + length) == QLatin1Char(' ')) {
					++length;
				}
				edit.setPosition(block.position() + indent);
				edit.setPosition(block.position() + indent + length, QTextCursor::KeepAnchor);
				edit.removeSelectedText();
			} else {
				edit.setPosition(block.position() + column);
				edit.insertText(token + QLatin1Char(' '));
			}
		}
		if (block == last) {
			break;
		}
	}
	edit.endEditBlock();
	return true;
}

bool StudioCodeEditor::duplicateLines()
{
	if (isReadOnly()) {
		return false;
	}
	const auto [first, last] = selectedLineRange(this);
	// Folds around the lines open first, so no hidden line is copied unseen.
	unfoldLines(first.blockNumber(), last.blockNumber());
	const QString copy = linesText(first, last);
	const int end = last.position() + last.length() - 1;
	// Plain positions: a QTextCursor copy would follow the edit below.
	const int anchor = textCursor().anchor();
	const int position = textCursor().position();
	QTextCursor edit(document());
	edit.beginEditBlock();
	edit.setPosition(end);
	edit.insertText(QLatin1Char('\n') + copy);
	edit.endEditBlock();
	const int shift = static_cast<int>(copy.size()) + 1;
	QTextCursor moved(document());
	moved.setPosition(anchor + shift);
	moved.setPosition(position + shift, QTextCursor::KeepAnchor);
	setTextCursor(moved);
	return true;
}

bool StudioCodeEditor::moveLines(int direction)
{
	if (isReadOnly() || direction == 0) {
		return false;
	}
	const auto [first, last] = selectedLineRange(this);
	const QTextBlock neighbour = direction < 0 ? first.previous() : last.next();
	if (!neighbour.isValid()) {
		return false;
	}
	// Folds around the lines and their neighbour open first, so no hidden
	// line moves unseen.
	unfoldLines(std::min(first.blockNumber(), neighbour.blockNumber()), std::max(last.blockNumber(), neighbour.blockNumber()));
	const QString moving = linesText(first, last);
	const QString other = neighbour.text();
	// Plain positions: a QTextCursor copy would follow the edit below.
	const int anchor = textCursor().anchor();
	const int position = textCursor().position();
	QTextCursor edit(document());
	edit.beginEditBlock();
	if (direction < 0) {
		edit.setPosition(neighbour.position());
		edit.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
		edit.insertText(moving + QLatin1Char('\n') + other);
	} else {
		edit.setPosition(first.position());
		edit.setPosition(neighbour.position() + neighbour.length() - 1, QTextCursor::KeepAnchor);
		edit.insertText(other + QLatin1Char('\n') + moving);
	}
	edit.endEditBlock();
	const int shift = (direction < 0 ? -1 : 1) * (static_cast<int>(other.size()) + 1);
	QTextCursor moved(document());
	moved.setPosition(anchor + shift);
	moved.setPosition(position + shift, QTextCursor::KeepAnchor);
	setTextCursor(moved);
	return true;
}

namespace {

// The unit the file's own indentation shows.
QString detectIndentUnit(const QTextDocument* text)
{
	// Tabs or spaces by how most indented lines begin; with spaces, the step
	// most often seen between the indentation of neighbouring lines, so a
	// doc comment's " *" or a continuation line does not decide it.
	constexpr int kLinesRead = 2000;
	int tabLines = 0;
	int spaceLines = 0;
	int narrowest = 0;
	std::array<int, 9> steps {};
	int previous = 0;
	int read = 0;
	for (QTextBlock block = text->begin(); block.isValid() && read < kLinesRead; block = block.next()) {
		const QString line = block.text();
		const int indent = leadingWhitespace(line);
		if (indent == line.size()) {
			continue;
		}
		++read;
		if (line.startsWith(QLatin1Char('\t'))) {
			++tabLines;
			previous = -1;
			continue;
		}
		if (indent > 0) {
			++spaceLines;
			narrowest = narrowest == 0 ? indent : std::min(narrowest, indent);
		}
		if (previous >= 0) {
			const int step = std::abs(indent - previous);
			if (step >= 2 && step <= 8) {
				++steps[static_cast<size_t>(step)];
			}
		}
		previous = indent;
	}
	QString unit = QStringLiteral("\t");
	if (spaceLines > tabLines) {
		int best = 0;
		for (int step = 2; step <= 8; ++step) {
			if (steps[static_cast<size_t>(step)] > (best > 0 ? steps[static_cast<size_t>(best)] : 0)) {
				best = step;
			}
		}
		unit = QString(best > 0 ? best : std::clamp(narrowest, 2, 8), QLatin1Char(' '));
	}
	return unit;
}

} // namespace

QString StudioCodeEditor::indentUnit() const
{
	const QTextDocument* text = document();
	if (m_indentDocument != text || m_indentRevision != text->revision()) {
		m_indentUnit = detectIndentUnit(text);
		m_indentDocument = text;
		m_indentRevision = text->revision();
	}
	// The file's .editorconfig decides where it says: indent_style first,
	// then indent_size for how many spaces a step is.
	const CodeDocumentFile* file = documentFileOf(text, false);
	if (!file) {
		return m_indentUnit;
	}
	const EditorConfigSettings& settings = file->settings;
	const bool tabs = settings.indentWithTabs.value_or(m_indentUnit == QStringLiteral("\t"));
	if (tabs) {
		return QStringLiteral("\t");
	}
	if (settings.indentSize > 0) {
		return QString(settings.indentSize, QLatin1Char(' '));
	}
	// indent_style = space with no size: the file's own step of spaces, or a
	// tab's width where it has none.
	return m_indentUnit != QStringLiteral("\t") ? m_indentUnit : QString(tabWidth(), QLatin1Char(' '));
}

bool StudioCodeEditor::deleteLines()
{
	if (isReadOnly()) {
		return false;
	}
	const auto [first, last] = selectedLineRange(this);
	unfoldLines(first.blockNumber(), last.blockNumber());
	const int column = textCursor().positionInBlock();
	int start = first.position();
	int end = last.position() + last.length();
	// The last line has no line break after it; the one before it goes.
	if (!last.next().isValid()) {
		end = last.position() + last.length() - 1;
		start = first.previous().isValid() ? first.position() - 1 : first.position();
	}
	QTextCursor edit(document());
	edit.beginEditBlock();
	edit.setPosition(start);
	edit.setPosition(end, QTextCursor::KeepAnchor);
	edit.removeSelectedText();
	edit.endEditBlock();
	// The line that followed now starts where the first deleted one did; at
	// the end of the file, the caret goes to the line before.
	const QTextBlock target = document()->findBlock(start);
	QTextCursor caret(document());
	caret.setPosition(target.position() + std::min(column, std::max(0, target.length() - 1)));
	setTextCursor(caret);
	ensureCursorVisible();
	return true;
}

bool StudioCodeEditor::insertLine(int direction)
{
	if (isReadOnly() || direction == 0) {
		return false;
	}
	const QTextBlock block = textCursor().block();
	const QString text = block.text();
	QString indent = text.left(leadingWhitespace(text));
	QTextCursor edit(document());
	edit.beginEditBlock();
	if (direction > 0) {
		if (text.trimmed().endsWith(QLatin1Char('{'))) {
			indent += indentUnit();
		}
		edit.setPosition(block.position() + block.length() - 1);
		edit.insertText(QLatin1Char('\n') + indent);
	} else {
		const int start = block.position();
		edit.setPosition(start);
		edit.insertText(indent + QLatin1Char('\n'));
		edit.setPosition(start + static_cast<int>(indent.size()));
	}
	edit.endEditBlock();
	setTextCursor(edit);
	ensureCursorVisible();
	return true;
}

bool StudioCodeEditor::joinLines()
{
	if (isReadOnly()) {
		return false;
	}
	auto [first, last] = selectedLineRange(this);
	if (first == last) {
		last = first.next();
	}
	if (!last.isValid() || last == first) {
		return false;
	}
	unfoldLines(first.blockNumber(), last.blockNumber());
	const int firstNumber = first.blockNumber();
	const int joins = last.blockNumber() - firstNumber;
	QTextCursor edit(document());
	edit.beginEditBlock();
	int joinAt = 0;
	for (int step = 0; step < joins; ++step) {
		const QTextBlock current = document()->findBlockByNumber(firstNumber);
		const QTextBlock next = current.next();
		if (!next.isValid()) {
			break;
		}
		const QString left = current.text();
		const QString right = next.text();
		const int skip = leadingWhitespace(right);
		const bool space = !left.isEmpty() && !left.back().isSpace() && skip < right.size();
		edit.setPosition(current.position() + current.length() - 1);
		edit.setPosition(next.position() + skip, QTextCursor::KeepAnchor);
		edit.insertText(space ? QStringLiteral(" ") : QString());
		joinAt = edit.position();
	}
	edit.endEditBlock();
	QTextCursor caret(document());
	caret.setPosition(joinAt);
	setTextCursor(caret);
	return true;
}

bool StudioCodeEditor::sortLines()
{
	if (isReadOnly()) {
		return false;
	}
	const auto [first, last] = selectedLineRange(this);
	if (first == last) {
		return false;
	}
	unfoldLines(first.blockNumber(), last.blockNumber());
	QStringList lines = linesText(first, last).split(QLatin1Char('\n'));
	const QStringList before = lines;
	std::stable_sort(lines.begin(), lines.end(), [](const QString& left, const QString& right) {
		const int folded = QString::compare(left, right, Qt::CaseInsensitive);
		return folded != 0 ? folded < 0 : QString::compare(left, right, Qt::CaseSensitive) < 0;
	});
	const int start = first.position();
	const int end = last.position() + last.length() - 1;
	if (lines != before) {
		QTextCursor edit(document());
		edit.beginEditBlock();
		edit.setPosition(start);
		edit.setPosition(end, QTextCursor::KeepAnchor);
		edit.insertText(lines.join(QLatin1Char('\n')));
		edit.endEditBlock();
	}
	QTextCursor selection(document());
	selection.setPosition(start);
	selection.setPosition(end, QTextCursor::KeepAnchor);
	setTextCursor(selection);
	return true;
}

bool StudioCodeEditor::changeCase(bool upper)
{
	if (isReadOnly()) {
		return false;
	}
	QTextCursor cursor = textCursor();
	if (!cursor.hasSelection()) {
		const QString text = cursor.block().text();
		int from = cursor.positionInBlock();
		int to = from;
		while (from > 0 && isNameCharacter(text.at(from - 1))) {
			--from;
		}
		while (to < text.size() && isNameCharacter(text.at(to))) {
			++to;
		}
		if (from == to) {
			return false;
		}
		cursor.setPosition(cursor.block().position() + from);
		cursor.setPosition(cursor.block().position() + to, QTextCursor::KeepAnchor);
	}
	const int start = cursor.selectionStart();
	const bool forward = cursor.position() >= cursor.anchor();
	const QString selected = cursor.selectedText();
	const QString changed = upper ? selected.toUpper() : selected.toLower();
	if (changed != selected) {
		cursor.beginEditBlock();
		cursor.insertText(changed);
		cursor.endEditBlock();
	}
	QTextCursor selection(document());
	const int end = start + static_cast<int>(changed.size());
	selection.setPosition(forward ? start : end);
	selection.setPosition(forward ? end : start, QTextCursor::KeepAnchor);
	setTextCursor(selection);
	return true;
}

int StudioCodeEditor::trimTrailingWhitespace()
{
	if (isReadOnly()) {
		return 0;
	}
	QTextBlock first = document()->begin();
	QTextBlock last = document()->lastBlock();
	if (textCursor().hasSelection()) {
		std::tie(first, last) = selectedLineRange(this);
	}
	const int firstNumber = first.blockNumber();
	const int lastNumber = last.blockNumber();
	int changed = 0;
	QTextCursor edit(document());
	edit.beginEditBlock();
	for (QTextBlock block = document()->findBlockByNumber(firstNumber); block.isValid() && block.blockNumber() <= lastNumber; block = block.next()) {
		const QString text = block.text();
		qsizetype keep = text.size();
		while (keep > 0 && (text.at(keep - 1) == QLatin1Char(' ') || text.at(keep - 1) == QLatin1Char('\t'))) {
			--keep;
		}
		if (keep < text.size()) {
			edit.setPosition(block.position() + static_cast<int>(keep));
			edit.setPosition(block.position() + static_cast<int>(text.size()), QTextCursor::KeepAnchor);
			edit.removeSelectedText();
			++changed;
		}
	}
	edit.endEditBlock();
	return changed;
}

bool StudioCodeEditor::toggleBlockComment(const QString& start, const QString& end)
{
	if (isReadOnly() || start.isEmpty() || end.isEmpty()) {
		return false;
	}
	QTextCursor cursor = textCursor();
	int from = cursor.selectionStart();
	int to = cursor.selectionEnd();
	if (!cursor.hasSelection()) {
		// The text of the caret's line, without its indentation and trailing
		// spaces; on a blank line, an empty comment with the caret inside.
		const QTextBlock block = cursor.block();
		const QString text = block.text();
		qsizetype trailing = text.size();
		while (trailing > 0 && text.at(trailing - 1).isSpace()) {
			--trailing;
		}
		const int lead = leadingWhitespace(text);
		if (lead >= trailing) {
			cursor.beginEditBlock();
			cursor.insertText(start + QStringLiteral("  ") + end);
			cursor.endEditBlock();
			cursor.setPosition(cursor.position() - static_cast<int>(end.size()) - 1);
			setTextCursor(cursor);
			return true;
		}
		from = block.position() + lead;
		to = block.position() + static_cast<int>(trailing);
	}
	QTextCursor read(document());
	read.setPosition(from);
	read.setPosition(to, QTextCursor::KeepAnchor);
	const QString selected = read.selectedText();
	const qsizetype lead = leadingWhitespace(selected);
	qsizetype tail = selected.size();
	while (tail > lead && selected.at(tail - 1).isSpace()) {
		--tail;
	}
	const QStringView inner = QStringView(selected).mid(lead, tail - lead);
	QTextCursor edit(document());
	edit.beginEditBlock();
	int newStart = from;
	int newEnd = to;
	if (inner.size() >= start.size() + end.size() && inner.startsWith(start) && inner.endsWith(end)) {
		// Taken away, with the space each side of the text when there is one.
		const int open = from + static_cast<int>(lead);
		const int close = from + static_cast<int>(tail) - static_cast<int>(end.size());
		int closeFrom = close;
		if (closeFrom > open + start.size() && document()->characterAt(closeFrom - 1) == QLatin1Char(' ')) {
			--closeFrom;
		}
		edit.setPosition(closeFrom);
		edit.setPosition(close + static_cast<int>(end.size()), QTextCursor::KeepAnchor);
		edit.removeSelectedText();
		int openTo = open + static_cast<int>(start.size());
		if (openTo < closeFrom && document()->characterAt(openTo) == QLatin1Char(' ')) {
			++openTo;
		}
		edit.setPosition(open);
		edit.setPosition(openTo, QTextCursor::KeepAnchor);
		edit.removeSelectedText();
		newEnd = to - (close + static_cast<int>(end.size()) - closeFrom) - (openTo - open);
	} else {
		edit.setPosition(to);
		edit.insertText(QLatin1Char(' ') + end);
		edit.setPosition(from);
		edit.insertText(start + QLatin1Char(' '));
		newEnd = to + static_cast<int>(start.size() + end.size()) + 2;
	}
	edit.endEditBlock();
	QTextCursor selection(document());
	selection.setPosition(newStart);
	selection.setPosition(newEnd, QTextCursor::KeepAnchor);
	setTextCursor(selection);
	return true;
}

bool StudioCodeEditor::indentLines(int direction)
{
	if (isReadOnly()) {
		return false;
	}
	const auto [first, last] = selectedLineRange(this);
	const QString unit = indentUnit();
	// With nothing selected the caret stays a caret, moved with its text, so
	// the next key types instead of replacing the line.
	const QTextCursor original = textCursor();
	const bool keepCaret = !original.hasSelection();
	const int caretBlock = original.blockNumber();
	int caretColumn = original.positionInBlock();
	QTextCursor cursor(document());
	cursor.beginEditBlock();
	for (QTextBlock block = first; block.isValid(); block = block.next()) {
		const QString text = block.text();
		if (direction > 0) {
			if (!text.trimmed().isEmpty()) {
				cursor.setPosition(block.position());
				cursor.insertText(unit);
				if (block.blockNumber() == caretBlock) {
					caretColumn += static_cast<int>(unit.size());
				}
			}
		} else {
			// Up to one unit: a tab, or up to the unit's width in spaces (four
			// when the unit is a tab).
			const int spaceWidth = unit == QStringLiteral("\t") ? 4 : static_cast<int>(unit.size());
			int remove = 0;
			if (text.startsWith(QLatin1Char('\t'))) {
				remove = 1;
			} else {
				while (remove < text.size() && remove < spaceWidth && text.at(remove) == QLatin1Char(' ')) {
					++remove;
				}
			}
			if (remove > 0) {
				cursor.setPosition(block.position());
				cursor.setPosition(block.position() + remove, QTextCursor::KeepAnchor);
				cursor.removeSelectedText();
				if (block.blockNumber() == caretBlock) {
					caretColumn = std::max(0, caretColumn - remove);
				}
			}
		}
		if (block == last) {
			break;
		}
	}
	cursor.endEditBlock();
	if (keepCaret) {
		const QTextBlock block = document()->findBlockByNumber(caretBlock);
		QTextCursor caret(document());
		caret.setPosition(block.position() + std::min(caretColumn, std::max(0, block.length() - 1)));
		setTextCursor(caret);
		return true;
	}
	// Keep the whole lines selected so Tab can be pressed again.
	QTextCursor selection(document());
	selection.setPosition(first.position());
	selection.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
	setTextCursor(selection);
	return true;
}

void StudioCodeEditor::keyPressEvent(QKeyEvent* event)
{
	if (!m_extraCarets.isEmpty() && multiCaretKey(event)) {
		event->accept();
		return;
	}
	const bool languageSession = m_languageCompletion || m_completionTimer->isActive();
	const bool incomplete = m_completionIncomplete;
	// While completions show, the list takes the keys that choose one or
	// close it; any other key types, and narrows the list as it goes.
	if (m_completer && m_completer->popup()->isVisible()) {
		switch (event->key()) {
		case Qt::Key_Return:
		case Qt::Key_Enter:
		case Qt::Key_Escape:
		case Qt::Key_Tab:
		case Qt::Key_Backtab:
			event->ignore();
			return;
		default:
			break;
		}
	}
	if (snippetActive() && (event->key() == Qt::Key_Tab || event->key() == Qt::Key_Backtab)
		&& !(event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))) {
		navigateSnippet(event->key() == Qt::Key_Backtab || event->modifiers().testFlag(Qt::ShiftModifier) ? -1 : 1); event->accept(); return;
	}
	if (event->matches(QKeySequence::Undo) || event->matches(QKeySequence::Redo)) { finishSnippet(); }
	runSnippetEdit([&]() { handleKey(event); });
	const bool plain = !(event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier));
	if (!isReadOnly() && plain && !event->text().isEmpty() && signatureHelpTyped) { signatureHelpTyped(event->text()); }
	if (!isReadOnly() && plain && !textCursor().hasSelection() && languageCompletionTrigger && languageCompletionTrigger(event->text())) {
		queueLanguageCompletions(2, event->text());
	} else if (!isReadOnly() && plain && languageSession && (!wordBeforeCaret().isEmpty())
		&& (!event->text().isEmpty() || event->key() == Qt::Key_Backspace)) {
		queueLanguageCompletions(incomplete ? 3 : 1, {});
	} else { narrowCompletions(); }
}

void StudioCodeEditor::handleKey(QKeyEvent* event)
{
	const Qt::KeyboardModifiers modifiers = event->modifiers() & ~Qt::KeypadModifier;
	// Tab indents, so Ctrl+Tab and Ctrl+Shift+Tab are the keyboard's way out.
	// QPlainTextEdit refuses focus changes while Tab is text, so this goes to
	// QWidget's own focus chain.
	if (event->key() == Qt::Key_Tab && modifiers == Qt::ControlModifier) {
		QWidget::focusNextPrevChild(true);
		return;
	}
	if ((event->key() == Qt::Key_Backtab || event->key() == Qt::Key_Tab) && modifiers == (Qt::ControlModifier | Qt::ShiftModifier)) {
		QWidget::focusNextPrevChild(false);
		return;
	}
	// Home goes to the line's first non-blank character, and from there to
	// the start; Shift+Home selects the same way. Read-only text too.
	if (event->key() == Qt::Key_Home && (modifiers == Qt::NoModifier || modifiers == Qt::ShiftModifier)) {
		smartHome(modifiers == Qt::ShiftModifier);
		return;
	}
	if (isReadOnly()) {
		QPlainTextEdit::keyPressEvent(event);
		return;
	}
	QTextCursor cursor = textCursor();
	const bool enter = event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter;
	// Shift+Enter is Qt's line separator (U+2028): one line on screen, but
	// glued to the next one in the saved file. It starts a line, as Enter does.
	if ((enter && (modifiers == Qt::NoModifier || modifiers == Qt::ShiftModifier)) || event->matches(QKeySequence::InsertLineSeparator)) {
		insertNewLine();
		return;
	}
	// Where no command takes Ctrl+Enter (an editor outside the Code page), it
	// still opens a line below, and Ctrl+Shift+Enter one above.
	if (enter && (modifiers == Qt::ControlModifier || modifiers == (Qt::ControlModifier | Qt::ShiftModifier))) {
		insertLine(modifiers.testFlag(Qt::ShiftModifier) ? -1 : 1);
		return;
	}
	const bool multiLine = cursor.hasSelection()
		&& document()->findBlock(cursor.anchor()) != document()->findBlock(cursor.position());
	if (event->key() == Qt::Key_Tab && modifiers == Qt::NoModifier) {
		if (multiLine) {
			indentLines(1);
		} else {
			insertIndent();
		}
		return;
	}
	if (event->key() == Qt::Key_Backtab) {
		indentLines(-1);
		return;
	}
	if (event->key() == Qt::Key_Backspace && modifiers == Qt::NoModifier && !cursor.hasSelection() && (backspacePair() || backspaceIndent())) {
		return;
	}
	// A character typed with no command key, or with AltGr (Ctrl+Alt).
	const Qt::KeyboardModifiers command = modifiers & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
	const bool typing = event->text().size() == 1 && event->text().at(0).isPrint()
		&& (command == Qt::NoModifier || command == (Qt::ControlModifier | Qt::AltModifier));
	if (typing && m_autoClosePairs && typeAutoPair(event->text().at(0))) {
		return;
	}
	if (event->text() == QStringLiteral("}") && !cursor.hasSelection()) {
		const QString before = cursor.block().text().left(cursor.positionInBlock());
		// The unit is only worked out on a blank, indented line.
		const QString unit = !before.isEmpty() && before.trimmed().isEmpty() ? indentUnit() : QString();
		if (!unit.isEmpty() && before.endsWith(unit)) {
			cursor.beginEditBlock();
			cursor.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor, static_cast<int>(unit.size()));
			cursor.insertText(QStringLiteral("}"));
			cursor.endEditBlock();
			setTextCursor(cursor);
			return;
		}
	}
	QPlainTextEdit::keyPressEvent(event);
}

void StudioCodeEditor::insertNewLine()
{
	QTextCursor cursor = textCursor();
	cursor.beginEditBlock();
	cursor.removeSelectedText();
	const QString line = cursor.block().text();
	const int column = cursor.positionInBlock();
	// The indent the new line needs is what lies before the caret: from
	// inside the leading whitespace, the rest of it moves down with the text.
	QString indent = line.left(std::min(leadingWhitespace(line), column));
	const QString before = line.left(column).trimmed();
	const QChar opener = before.isEmpty() ? QChar() : before.back();
	// Between a bracket and its partner, with nothing but spaces between,
	// the partner moves to a line of its own and the caret waits, indented,
	// on the line between.
	const QString after = line.mid(column);
	const int afterSpaces = leadingWhitespace(after);
	const bool between = isOpeningBracket(opener) && afterSpaces < after.size() && after.at(afterSpaces) == closerFor(opener);
	if (opener == QLatin1Char('{') || between) {
		const QString inner = indent + indentUnit();
		if (between) {
			cursor.setPosition(cursor.position() + afterSpaces, QTextCursor::KeepAnchor);
			cursor.insertText(QLatin1Char('\n') + inner + QLatin1Char('\n') + indent);
			cursor.setPosition(cursor.position() - static_cast<int>(indent.size()) - 1);
		} else {
			cursor.insertText(QLatin1Char('\n') + inner);
		}
	} else {
		cursor.insertText(QLatin1Char('\n') + indent);
	}
	cursor.endEditBlock();
	setTextCursor(cursor);
	ensureCursorVisible();
}

void StudioCodeEditor::insertIndent()
{
	QTextCursor cursor = textCursor();
	const QString unit = indentUnit();
	cursor.beginEditBlock();
	cursor.removeSelectedText();
	if (unit == QStringLiteral("\t")) {
		cursor.insertText(unit);
	} else {
		// Spaces up to the next multiple of the unit, counting a tab before
		// the caret as reaching the next tab stop.
		const int width = static_cast<int>(unit.size());
		const int tab = tabWidth();
		const QString before = cursor.block().text().left(cursor.positionInBlock());
		int column = 0;
		for (const QChar ch : before) {
			column = ch == QLatin1Char('\t') ? (column / tab + 1) * tab : column + 1;
		}
		cursor.insertText(QString(width - column % width, QLatin1Char(' ')));
	}
	cursor.endEditBlock();
	setTextCursor(cursor);
	ensureCursorVisible();
}

bool StudioCodeEditor::backspaceIndent()
{
	QTextCursor cursor = textCursor();
	const int column = cursor.positionInBlock();
	if (column == 0) {
		return false;
	}
	const QString before = cursor.block().text().left(column);
	if (std::any_of(before.cbegin(), before.cend(), [](QChar ch) { return ch != QLatin1Char(' '); })) {
		return false;
	}
	// In leading spaces, back to the previous multiple of the unit (a tab's
	// width, where the unit is a tab).
	const QString unit = indentUnit();
	const int width = unit == QStringLiteral("\t") ? tabWidth() : static_cast<int>(unit.size());
	const int remove = column % width == 0 ? width : column % width;
	if (remove <= 1) {
		return false;
	}
	cursor.beginEditBlock();
	cursor.setPosition(cursor.position() - remove, QTextCursor::KeepAnchor);
	cursor.removeSelectedText();
	cursor.endEditBlock();
	setTextCursor(cursor);
	return true;
}

bool StudioCodeEditor::backspacePair()
{
	if (!m_autoClosePairs) {
		return false;
	}
	QTextCursor cursor = textCursor();
	const QString line = cursor.block().text();
	const int column = cursor.positionInBlock();
	if (column == 0 || column >= line.size()) {
		return false;
	}
	const QChar closer = closerFor(line.at(column - 1));
	if (closer.isNull() || line.at(column) != closer || !autoCloserAt(cursor.position(), closer)) {
		return false;
	}
	cursor.beginEditBlock();
	cursor.setPosition(cursor.position() - 1);
	cursor.setPosition(cursor.position() + 2, QTextCursor::KeepAnchor);
	cursor.removeSelectedText();
	cursor.endEditBlock();
	setTextCursor(cursor);
	return true;
}

bool StudioCodeEditor::typeAutoPair(QChar typed)
{
	QTextCursor cursor = textCursor();
	const QString line = cursor.block().text();
	const int column = cursor.positionInBlock();
	const QChar next = column < line.size() ? line.at(column) : QChar();
	const QChar previous = column > 0 ? line.at(column - 1) : QChar();
	const bool quote = typed == QLatin1Char('"') || (typed == QLatin1Char('\'') && editSyntax().singleQuotes);
	// A closer typed for the user is stepped over when typed again.
	if (!cursor.hasSelection() && (isClosingBracket(typed) || quote) && next == typed && autoCloserAt(cursor.position(), typed)) {
		m_autoClosers.erase(std::remove_if(m_autoClosers.begin(), m_autoClosers.end(), [&cursor](const QPair<QTextCursor, QChar>& tracked) {
			return tracked.first.position() == cursor.position();
		}), m_autoClosers.end());
		cursor.movePosition(QTextCursor::NextCharacter);
		setTextCursor(cursor);
		return true;
	}
	if (!isOpeningBracket(typed) && !quote) {
		return false;
	}
	const QChar closer = closerFor(typed);
	if (cursor.hasSelection()) {
		// A bracket or quote typed over a selection goes around it, which
		// stays selected; not inside a snippet field, where typing replaces.
		if (snippetActive()) {
			return false;
		}
		const int start = cursor.selectionStart();
		const int end = cursor.selectionEnd();
		QTextCursor edit(document());
		edit.beginEditBlock();
		edit.setPosition(end);
		edit.insertText(QString(closer));
		edit.setPosition(start);
		edit.insertText(QString(typed));
		edit.endEditBlock();
		QTextCursor selection(document());
		selection.setPosition(start + 1);
		selection.setPosition(end + 1, QTextCursor::KeepAnchor);
		setTextCursor(selection);
		return true;
	}
	const int kind = characterKind(cursor.block(), column);
	if (kind == kCommentKind || (kind == kStringKind && !quote)) {
		return false;
	}
	// Only before a space, the end of the line, or a closing bracket or
	// separator, so typing in front of a word types just the one character.
	const bool room = next.isNull() || next.isSpace() || isClosingBracket(next) || next == QLatin1Char(',') || next == QLatin1Char(';');
	if (!room) {
		return false;
	}
	if (quote) {
		// Inside a string the quote ends it; after a word it is an apostrophe.
		if (kind == kStringKind || isNameCharacter(previous) || previous == typed) {
			return false;
		}
	}
	cursor.beginEditBlock();
	cursor.insertText(QString(typed) + closer);
	cursor.endEditBlock();
	cursor.movePosition(QTextCursor::PreviousCharacter);
	setTextCursor(cursor);
	QTextCursor tracked(document());
	tracked.setPosition(cursor.position());
	m_autoClosers.append({tracked, closer});
	if (m_autoClosers.size() > 64) {
		m_autoClosers.removeFirst();
	}
	return true;
}

void StudioCodeEditor::smartHome(bool select)
{
	QTextCursor cursor = textCursor();
	const QTextBlock block = cursor.block();
	const QTextLayout* layout = block.layout();
	const int column = cursor.positionInBlock();
	// On a wrapped line's later rows Home keeps to the row, as it always has.
	if (layout && layout->lineCount() > 1 && layout->lineForTextPosition(column).lineNumber() > 0) {
		cursor.movePosition(QTextCursor::StartOfLine, select ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
		setTextCursor(cursor);
		return;
	}
	const int indent = leadingWhitespace(block.text());
	const int target = column == indent ? 0 : indent;
	cursor.setPosition(block.position() + target, select ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
	setTextCursor(cursor);
}

void StudioCodeEditor::changeEvent(QEvent* event)
{
	QPlainTextEdit::changeEvent(event);
	if (event->type() == QEvent::FontChange) {
		updateLineNumberAreaWidth();
	}
	if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange || event->type() == QEvent::FontChange) {
		highlightCurrentLine();
		m_lineNumberArea->update();
	}
}

void StudioCodeEditor::updateLineNumberAreaWidth()
{
	setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);
}

void StudioCodeEditor::updateLineNumberArea(const QRect& rect, int dy)
{
	if (dy != 0) {
		m_lineNumberArea->scroll(0, dy);
	} else {
		m_lineNumberArea->update(0, rect.y(), m_lineNumberArea->width(), rect.height());
	}
	if (rect.contains(viewport()->rect())) {
		updateLineNumberAreaWidth();
	}
}

void StudioCodeEditor::highlightCurrentLine()
{
	QList<QTextEdit::ExtraSelection> selections;
	if (!isReadOnly()) {
		const StudioThemeTokens& theme = currentStudioTheme();
		QTextEdit::ExtraSelection line;
		// A faint band, or an outline-strength one in the high-visibility
		// themes, so the caret's line is findable without hiding selection.
		line.format.setBackground(theme.highContrast ? theme.colors.panelRaised : blend(theme.colors.input, theme.colors.text, theme.light ? 0.04 : 0.05));
		line.format.setProperty(QTextFormat::FullWidthSelection, true);
		line.cursor = textCursor();
		line.cursor.clearSelection();
		selections.append(line);
	}
	// The In selection scope and every find match in view, while the find
	// bar asks for them, under the uses and the bracket pair.
	m_searchHighlights.clear();
	if (!m_searchScope.isNull() && m_searchScope.hasSelection()) {
		const StudioThemeTokens& theme = currentStudioTheme();
		QTextEdit::ExtraSelection scope;
		scope.format.setBackground(blend(theme.colors.input, theme.colors.accent, theme.highContrast ? 0.18 : 0.08));
		scope.cursor = m_searchScope;
		selections.append(scope);
	}
	if (m_searchExpression.isValid() && !m_searchExpression.pattern().isEmpty()) {
		constexpr int kShadeLimit = 1000;
		const StudioThemeTokens& theme = currentStudioTheme();
		const int scopeStart = m_searchScope.isNull() ? 0 : m_searchScope.selectionStart();
		const int scopeEnd = m_searchScope.isNull() ? document()->characterCount() : m_searchScope.selectionEnd();
		const int bottom = viewport()->height();
		for (QTextBlock block = firstVisibleBlock(); block.isValid() && m_searchHighlights.size() < kShadeLimit; block = block.next()) {
			if (!block.isVisible()) {
				continue;
			}
			if (blockBoundingGeometry(block).translated(contentOffset()).top() > bottom) {
				break;
			}
			QRegularExpressionMatchIterator matches = m_searchExpression.globalMatch(block.text());
			while (matches.hasNext() && m_searchHighlights.size() < kShadeLimit) {
				const QRegularExpressionMatch match = matches.next();
				const int start = block.position() + static_cast<int>(match.capturedStart());
				const int end = block.position() + static_cast<int>(match.capturedEnd());
				if (end == start || start < scopeStart || end > scopeEnd) {
					continue;
				}
				QTextEdit::ExtraSelection shade;
				shade.format.setBackground(blend(theme.colors.input, theme.colors.warning, theme.highContrast ? 0.55 : 0.30));
				if (theme.highContrast) {
					shade.format.setUnderlineStyle(QTextCharFormat::SingleUnderline);
					shade.format.setUnderlineColor(theme.colors.text);
				}
				shade.cursor = QTextCursor(document());
				shade.cursor.setPosition(start);
				shade.cursor.setPosition(end, QTextCursor::KeepAnchor);
				selections.append(shade);
				m_searchHighlights << start;
			}
		}
	}
	// Every use of the name at the caret, when it has more than one, so a
	// variable's uses show at a glance. Whole words in the name's own case;
	// capped, so a common word in a long file stays cheap.
	m_highlightedUses.clear();
	if (!textCursor().hasSelection()) {
		const QTextBlock block = textCursor().block();
		const QString line = block.text();
		qsizetype start = textCursor().positionInBlock();
		qsizetype end = start;
		while (start > 0 && isNameCharacter(line.at(start - 1))) {
			--start;
		}
		while (end < line.size() && isNameCharacter(line.at(end))) {
			++end;
		}
		const QString name = line.mid(start, end - start);
		if (name.size() >= 2 && !name.at(0).isDigit()) {
			// The lines in view and a screenful either side: scrolling works
			// them out again, and typing in a large file never scans all of it.
			constexpr int kUseLimit = 1000;
			// Compiled once per name, not on each caret move or scroll step.
			if (name != m_usesName) {
				m_usesName = name;
				m_usesPattern = QRegularExpression(QStringLiteral("(?<![\\w])%1(?![\\w])").arg(QRegularExpression::escape(name)),
					QRegularExpression::UseUnicodePropertiesOption);
				m_usesPattern.optimize();
			}
			const QRegularExpression& pattern = m_usesPattern;
			const int lineHeight = std::max(1, fontMetrics().height());
			const int margin = std::max(40, viewport()->height() / lineHeight);
			QTextBlock from = firstVisibleBlock();
			for (int step = 0; step < margin && from.previous().isValid(); ++step) {
				from = from.previous();
			}
			const int lastLine = firstVisibleBlock().blockNumber() + 2 * margin + viewport()->height() / lineHeight;
			QVector<QTextCursor> uses;
			for (QTextBlock scan = from; scan.isValid() && scan.blockNumber() <= lastLine && uses.size() < kUseLimit; scan = scan.next()) {
				QRegularExpressionMatchIterator matches = pattern.globalMatch(scan.text());
				while (matches.hasNext() && uses.size() < kUseLimit) {
					const QRegularExpressionMatch match = matches.next();
					QTextCursor use(document());
					use.setPosition(scan.position() + static_cast<int>(match.capturedStart()));
					use.setPosition(scan.position() + static_cast<int>(match.capturedEnd()), QTextCursor::KeepAnchor);
					uses << use;
				}
			}
			if (uses.size() > 1) {
				const StudioThemeTokens& theme = currentStudioTheme();
				for (const QTextCursor& use : std::as_const(uses)) {
					QTextEdit::ExtraSelection shade;
					shade.format.setBackground(blend(theme.colors.input, theme.colors.text, theme.light ? 0.10 : 0.14));
					// The high-visibility themes underline them as well.
					if (theme.highContrast) {
						shade.format.setUnderlineStyle(QTextCharFormat::SingleUnderline);
						shade.format.setUnderlineColor(theme.colors.text);
					}
					shade.cursor = use;
					selections.append(shade);
					m_highlightedUses << use.selectionStart();
				}
			}
		}
	}
	// The bracket beside the caret and its partner, outside comments and
	// strings, found by counting nesting within a few thousand characters.
	int at = -1;
	int match = -1;
	{
		const QTextCursor caret = textCursor();
		const QString line = caret.block().text();
		const int column = caret.positionInBlock();
		for (const int candidate : {column, column - 1}) {
			if (candidate >= 0 && candidate < line.size() && (isOpeningBracket(line.at(candidate)) || isClosingBracket(line.at(candidate)))) {
				const int partner = matchingBracket(caret.block().position() + candidate);
				if (partner >= 0) {
					at = caret.block().position() + candidate;
					match = partner;
					break;
				}
			}
		}
	}
	if (at >= 0) {
		if (match >= 0) {
			const StudioThemeTokens& theme = currentStudioTheme();
			for (const int index : {at, match}) {
				QTextEdit::ExtraSelection pair;
				pair.format.setBackground(blend(theme.colors.input, theme.colors.accent, theme.highContrast ? 0.6 : 0.35));
				pair.format.setFontWeight(QFont::Bold);
				pair.cursor = QTextCursor(document());
				pair.cursor.setPosition(index);
				pair.cursor.setPosition(index + 1, QTextCursor::KeepAnchor);
				selections.append(pair);
			}
		}
	}
	// The other carets' selections, coloured as the editor's own selection.
	if (!m_extraCarets.isEmpty()) {
		const QPalette colours = palette();
		for (const QTextCursor& caret : std::as_const(m_extraCarets)) {
			if (caret.hasSelection()) {
				QTextEdit::ExtraSelection selected;
				selected.format.setBackground(colours.brush(QPalette::Highlight));
				selected.format.setForeground(colours.brush(QPalette::HighlightedText));
				selected.cursor = caret;
				selections.append(selected);
			}
		}
	}
	appendSnippetSelections(&selections); setExtraSelections(selections);
}

CodeEditSyntax StudioCodeEditor::editSyntax() const
{
	// The highlighter belongs to the document, so a tab's own language (and
	// a language the user chose for it) comes with the document.
	for (QObject* child : document()->children()) {
		if (const auto* highlighter = qobject_cast<StudioSyntaxHighlighter*>(child)) {
			return editSyntaxFor(highlighter->language());
		}
	}
	return defaultEditSyntax();
}

int StudioCodeEditor::characterKind(const QTextBlock& block, int column) const
{
	const CodeEditSyntax syntax = editSyntax();
	int kind = kCodeKind;
	classifyLine(block.text(), startsInBlockComment(block, syntax), syntax, nullptr, std::max(0, column), &kind);
	return kind;
}

int StudioCodeEditor::matchingBracket(int position) const
{
	const QTextBlock origin = document()->findBlock(position);
	if (!origin.isValid()) {
		return -1;
	}
	const CodeEditSyntax syntax = editSyntax();
	QString text = origin.text();
	int index = position - origin.position();
	if (index < 0 || index >= text.size()) {
		return -1;
	}
	const QChar bracket = text.at(index);
	const bool forward = isOpeningBracket(bracket);
	if (!forward && !isClosingBracket(bracket)) {
		return -1;
	}
	const QChar partner = forward ? closerFor(bracket) : openerFor(bracket);
	QVector<uchar> kinds;
	bool blockComment = classifyLine(text, startsInBlockComment(origin, syntax), syntax, &kinds);
	if (kinds.value(index) != kCodeKind) {
		return -1;
	}
	// Counted in characters either way, so a stray bracket in a large file
	// stays cheap; brackets in comments and strings are passed over.
	constexpr int kSearchLimit = 20000;
	int scanned = 0;
	int depth = 0;
	QTextBlock block = origin;
	for (;;) {
		index += forward ? 1 : -1;
		while (index < 0 || index >= text.size()) {
			block = forward ? block.next() : block.previous();
			if (!block.isValid() || ++scanned > kSearchLimit) {
				return -1;
			}
			text = block.text();
			blockComment = classifyLine(text, forward ? blockComment : startsInBlockComment(block, syntax), syntax, &kinds);
			index = forward ? 0 : static_cast<int>(text.size()) - 1;
		}
		if (++scanned > kSearchLimit) {
			return -1;
		}
		if (kinds.at(index) != kCodeKind) {
			continue;
		}
		const QChar ch = text.at(index);
		if (ch == bracket) {
			++depth;
		} else if (ch == partner) {
			if (depth == 0) {
				return block.position() + index;
			}
			--depth;
		}
	}
}

int StudioCodeEditor::enclosingBracket(int position) const
{
	const CodeEditSyntax syntax = editSyntax();
	QTextBlock block = document()->findBlock(position);
	if (!block.isValid()) {
		return -1;
	}
	QString text = block.text();
	QVector<uchar> kinds;
	classifyLine(text, startsInBlockComment(block, syntax), syntax, &kinds);
	int index = position - block.position();
	QVector<QChar> closed;
	constexpr int kSearchLimit = 20000;
	int scanned = 0;
	for (;;) {
		--index;
		while (index < 0) {
			block = block.previous();
			if (!block.isValid() || ++scanned > kSearchLimit) {
				return -1;
			}
			text = block.text();
			classifyLine(text, startsInBlockComment(block, syntax), syntax, &kinds);
			index = static_cast<int>(text.size()) - 1;
		}
		if (++scanned > kSearchLimit) {
			return -1;
		}
		if (index >= text.size() || kinds.at(index) != kCodeKind) {
			continue;
		}
		const QChar ch = text.at(index);
		if (isClosingBracket(ch)) {
			closed << ch;
		} else if (isOpeningBracket(ch)) {
			if (closed.isEmpty()) {
				return block.position() + index;
			}
			closed.removeLast();
		}
	}
}

bool StudioCodeEditor::goToMatchingBracket()
{
	const QTextCursor caret = textCursor();
	const QString line = caret.block().text();
	const int column = caret.positionInBlock();
	const int base = caret.block().position();
	// The bracket after the caret, then the one before it: the caret lands on
	// the same side of the partner, so a second press comes back.
	for (const int candidate : {column, column - 1}) {
		if (candidate < 0 || candidate >= line.size() || !(isOpeningBracket(line.at(candidate)) || isClosingBracket(line.at(candidate)))) {
			continue;
		}
		const int partner = matchingBracket(base + candidate);
		if (partner >= 0) {
			QTextCursor moved(document());
			moved.setPosition(candidate == column ? partner : partner + 1);
			setTextCursor(moved);
			ensureCursorVisible();
			return true;
		}
	}
	const int opener = enclosingBracket(caret.position());
	const int closer = opener >= 0 ? matchingBracket(opener) : -1;
	if (closer < 0) {
		return false;
	}
	QTextCursor moved(document());
	moved.setPosition(closer);
	setTextCursor(moved);
	ensureCursorVisible();
	return true;
}

bool StudioCodeEditor::selectToMatchingBracket()
{
	const QTextCursor caret = textCursor();
	const QString line = caret.block().text();
	const int column = caret.positionInBlock();
	const int base = caret.block().position();
	int opener = -1;
	int closer = -1;
	for (const int candidate : {column, column - 1}) {
		if (caret.hasSelection() || candidate < 0 || candidate >= line.size()) {
			continue;
		}
		const QChar ch = line.at(candidate);
		if (isOpeningBracket(ch) || isClosingBracket(ch)) {
			const int partner = matchingBracket(base + candidate);
			if (partner >= 0) {
				opener = std::min(base + candidate, partner);
				closer = std::max(base + candidate, partner);
				break;
			}
		}
	}
	if (opener < 0) {
		opener = enclosingBracket(caret.selectionStart());
		closer = opener >= 0 ? matchingBracket(opener) : -1;
		// A selection reaching past the pair takes the next pair out.
		while (opener >= 0 && closer >= 0 && closer < caret.selectionEnd()) {
			opener = enclosingBracket(opener);
			closer = opener >= 0 ? matchingBracket(opener) : -1;
		}
	}
	if (opener < 0 || closer < 0) {
		return false;
	}
	QTextCursor selection(document());
	selection.setPosition(opener);
	selection.setPosition(closer + 1, QTextCursor::KeepAnchor);
	setTextCursor(selection);
	ensureCursorVisible();
	return true;
}

bool StudioCodeEditor::expandSelection()
{
	const QTextCursor current = textCursor();
	const int start = current.selectionStart();
	const int end = current.selectionEnd();
	QVector<QPair<int, int>> candidates;
	const QTextBlock first = document()->findBlock(start);
	const QTextBlock last = document()->findBlock(end);
	// The word at the caret.
	if (first == last) {
		const QString text = first.text();
		int from = start - first.position();
		int to = end - first.position();
		while (from > 0 && isNameCharacter(text.at(from - 1))) {
			--from;
		}
		while (to < text.size() && isNameCharacter(text.at(to))) {
			++to;
		}
		candidates.append({first.position() + from, first.position() + to});
		// The quoted string holding it: its inside, then its quotes as well.
		const CodeEditSyntax syntax = editSyntax();
		QVector<uchar> kinds;
		classifyLine(text, startsInBlockComment(first, syntax), syntax, &kinds);
		const auto inString = [&kinds](int index) {
			return index >= 0 && index < kinds.size() && kinds.at(index) == kStringKind;
		};
		const int left = start - first.position();
		const int right = end - first.position();
		if (inString(left) || inString(left - 1)) {
			int open = inString(left) ? left : left - 1;
			while (inString(open - 1)) {
				--open;
			}
			int close = std::max(right, open);
			while (inString(close)) {
				++close;
			}
			if (close - open >= 2 && (text.at(open) == QLatin1Char('"') || text.at(open) == QLatin1Char('\''))) {
				candidates.append({first.position() + open + 1, first.position() + close - 1});
				candidates.append({first.position() + open, first.position() + close});
			}
		}
	}
	// The innermost bracket pair around the selection: inside, then with its brackets.
	int opener = enclosingBracket(start);
	int closer = opener >= 0 ? matchingBracket(opener) : -1;
	while (opener >= 0 && closer >= 0 && closer < end) {
		opener = enclosingBracket(opener);
		closer = opener >= 0 ? matchingBracket(opener) : -1;
	}
	if (opener >= 0 && closer >= 0) {
		candidates.append({opener + 1, closer});
		candidates.append({opener, closer + 1});
	}
	// The whole lines, then the lines of the block around them, then the file.
	candidates.append({first.position(), last.position() + last.length() - 1});
	const QHash<int, int>& regions = foldRegions();
	int bestStart = -1;
	int bestEnd = -1;
	for (auto it = regions.cbegin(); it != regions.cend(); ++it) {
		if (it.key() <= first.blockNumber() && it.value() >= last.blockNumber() && (bestStart < 0 || it.key() > bestStart)) {
			bestStart = it.key();
			bestEnd = it.value();
		}
	}
	if (bestStart >= 0) {
		const QTextBlock open = document()->findBlockByNumber(bestStart);
		const QTextBlock close = document()->findBlockByNumber(bestEnd);
		if (open.isValid() && close.isValid()) {
			candidates.append({open.position(), close.position() + close.length() - 1});
		}
	}
	candidates.append({0, document()->characterCount() - 1});
	int chosenStart = -1;
	int chosenEnd = -1;
	for (const auto& [from, to] : std::as_const(candidates)) {
		if (from <= start && to >= end && to - from > end - start && (chosenStart < 0 || to - from < chosenEnd - chosenStart)) {
			chosenStart = from;
			chosenEnd = to;
		}
	}
	if (chosenStart < 0) {
		return false;
	}
	if (m_expansionRevision != document()->revision()) {
		m_expansions.clear();
	}
	m_expansions.append({current.anchor(), current.position()});
	m_expansionRevision = document()->revision();
	QTextCursor selection(document());
	selection.setPosition(chosenStart);
	selection.setPosition(chosenEnd, QTextCursor::KeepAnchor);
	setTextCursor(selection);
	return true;
}

bool StudioCodeEditor::shrinkSelection()
{
	if (m_expansions.isEmpty() || m_expansionRevision != document()->revision()) {
		m_expansions.clear();
		return false;
	}
	const auto [anchor, position] = m_expansions.takeLast();
	const QTextCursor current = textCursor();
	// Only back through what expanding made, inside what is selected now.
	if (std::min(anchor, position) < current.selectionStart() || std::max(anchor, position) > current.selectionEnd()) {
		m_expansions.clear();
		return false;
	}
	QTextCursor selection(document());
	selection.setPosition(anchor);
	selection.setPosition(position, QTextCursor::KeepAnchor);
	setTextCursor(selection);
	return true;
}

void StudioCodeEditor::setAutoClosePairs(bool enabled)
{
	m_autoClosePairs = enabled;
	forgetAutoClosers();
}

bool StudioCodeEditor::autoClosePairs() const
{
	return m_autoClosePairs;
}

void StudioCodeEditor::setWordWrap(bool enabled)
{
	setLineWrapMode(enabled ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
	updateStickyHeaders();
}

bool StudioCodeEditor::wordWrap() const
{
	return lineWrapMode() != QPlainTextEdit::NoWrap;
}

void StudioCodeEditor::setShowWhitespace(bool enabled)
{
	m_showWhitespace = enabled;
	QTextOption option = document()->defaultTextOption();
	constexpr QTextOption::Flags marks = QTextOption::ShowTabsAndSpaces | QTextOption::ShowLineAndParagraphSeparators;
	const QTextOption::Flags wanted = enabled ? (option.flags() | marks) : (option.flags() & ~marks);
	// Changing the option lays out the whole document again, so only when it differs.
	if (wanted != option.flags()) {
		option.setFlags(wanted);
		document()->setDefaultTextOption(option);
	}
}

bool StudioCodeEditor::showWhitespace() const
{
	return m_showWhitespace;
}

void StudioCodeEditor::setSearchHighlight(const QRegularExpression& expression, int scopeStart, int scopeEnd)
{
	m_searchExpression = expression.isValid() ? expression : QRegularExpression();
	m_searchScope = QTextCursor();
	if (scopeStart >= 0 && scopeEnd > scopeStart) {
		m_searchScope = QTextCursor(document());
		m_searchScope.setPosition(std::min(scopeStart, document()->characterCount() - 1));
		m_searchScope.setPosition(std::min(scopeEnd, document()->characterCount() - 1), QTextCursor::KeepAnchor);
	}
	scheduleHighlight();
}

void StudioCodeEditor::clearSearchHighlight()
{
	if (m_searchExpression.pattern().isEmpty() && m_searchScope.isNull()) {
		return;
	}
	m_searchExpression = QRegularExpression();
	m_searchScope = QTextCursor();
	scheduleHighlight();
}

QVector<int> StudioCodeEditor::searchHighlights() const
{
	return m_searchHighlights;
}

bool StudioCodeEditor::autoCloserAt(int position, QChar closer) const
{
	if (position < 0 || position >= document()->characterCount() || document()->characterAt(position) != closer) {
		return false;
	}
	return std::any_of(m_autoClosers.cbegin(), m_autoClosers.cend(), [position, closer](const QPair<QTextCursor, QChar>& tracked) {
		return !tracked.first.isNull() && tracked.first.position() == position && tracked.second == closer;
	});
}

void StudioCodeEditor::forgetAutoClosers()
{
	m_autoClosers.clear();
}

// ---------------------------------------------------------------------------
// Multiple carets
// ---------------------------------------------------------------------------

int StudioCodeEditor::caretCount() const
{
	return 1 + static_cast<int>(m_extraCarets.size());
}

QVector<QTextCursor> StudioCodeEditor::carets() const
{
	QVector<QTextCursor> all {textCursor()};
	all += m_extraCarets;
	return all;
}

void StudioCodeEditor::clearExtraCarets()
{
	m_columnAnchorLine = -1;
	m_columnRevision = -1;
	m_caretRun = CaretRun::None;
	if (m_extraCarets.isEmpty()) {
		return;
	}
	m_extraCarets.clear();
	scheduleHighlight();
	viewport()->update();
}

void StudioCodeEditor::setCarets(QVector<QTextCursor> list)
{
	// Carets put anywhere end a run of typing; an edit at them starts the
	// next one (editAtCarets).
	m_caretRun = CaretRun::None;
	// One caret per place: carets that edits ran together, or whose
	// selections overlap, become one, so nothing is typed or pasted twice.
	QVector<QTextCursor> valid;
	for (const QTextCursor& caret : std::as_const(list)) {
		if (!caret.isNull() && caret.document() == document()) {
			valid << caret;
		}
	}
	if (valid.isEmpty()) {
		clearExtraCarets();
		return;
	}
	const int mainPosition = valid.first().position();
	QVector<QTextCursor> sorted = valid;
	std::stable_sort(sorted.begin(), sorted.end(), [](const QTextCursor& left, const QTextCursor& right) {
		return left.selectionStart() < right.selectionStart()
			|| (left.selectionStart() == right.selectionStart() && left.selectionEnd() < right.selectionEnd());
	});
	QVector<QTextCursor> unique;
	for (const QTextCursor& caret : std::as_const(sorted)) {
		if (!unique.isEmpty()) {
			QTextCursor& last = unique.last();
			const bool same = caret.selectionStart() == last.selectionStart() && caret.selectionEnd() == last.selectionEnd();
			if (same || caret.selectionStart() < last.selectionEnd()) {
				if (caret.selectionEnd() > last.selectionEnd()) {
					const int start = last.selectionStart();
					last.setPosition(start);
					last.setPosition(caret.selectionEnd(), QTextCursor::KeepAnchor);
				}
				continue;
			}
		}
		unique << caret;
	}
	// The main caret stays the one that holds where it was.
	for (int index = 0; index < unique.size(); ++index) {
		if (unique.at(index).selectionStart() <= mainPosition && mainPosition <= unique.at(index).selectionEnd()) {
			unique.move(index, 0);
			break;
		}
	}
	{
		const QScopedValueRollback<bool> moving(m_movingCarets, true);
		setTextCursor(unique.takeFirst());
	}
	m_extraCarets = unique;
	ensureCursorVisible();
	scheduleHighlight();
	viewport()->update();
}

int StudioCodeEditor::visualColumn(const QTextCursor& cursor) const
{
	const QString before = cursor.block().text().left(cursor.positionInBlock());
	const int tab = tabWidth();
	int column = 0;
	for (const QChar ch : before) {
		column = ch == QLatin1Char('\t') ? (column / tab + 1) * tab : column + 1;
	}
	return column;
}

int StudioCodeEditor::positionAtColumn(const QTextBlock& block, int column) const
{
	const QString text = block.text();
	const int tab = tabWidth();
	int at = 0;
	int index = 0;
	while (index < text.size()) {
		const int next = text.at(index) == QLatin1Char('\t') ? (at / tab + 1) * tab : at + 1;
		if (next > column) {
			break;
		}
		at = next;
		++index;
	}
	return block.position() + index;
}

void StudioCodeEditor::setColumnSelection(int anchorLine, int anchorColumn, int line, int column)
{
	const int step = line >= anchorLine ? 1 : -1;
	// The line being moved to holds the editor's own caret; the others
	// follow from the anchor's line.
	QVector<QTextCursor> list;
	for (int current = line;; current -= step) {
		const QTextBlock block = document()->findBlockByNumber(current);
		if (block.isValid()) {
			QTextCursor caret(document());
			caret.setPosition(positionAtColumn(block, anchorColumn));
			caret.setPosition(positionAtColumn(block, column), QTextCursor::KeepAnchor);
			list << caret;
		}
		if (current == anchorLine) {
			break;
		}
	}
	setCarets(list);
	m_columnAnchorLine = anchorLine;
	m_columnAnchorColumn = anchorColumn;
	m_columnLine = line;
	m_columnColumn = column;
	m_columnRevision = document()->revision();
}

bool StudioCodeEditor::extendColumnSelection(int direction)
{
	if (direction == 0) {
		return false;
	}
	// A column selection carries on while nothing else has changed;
	// otherwise one starts from the editor's own caret and its selection.
	if (m_columnAnchorLine < 0 || m_columnRevision != document()->revision() || textCursor().blockNumber() != m_columnLine) {
		QTextCursor anchor = textCursor();
		anchor.setPosition(textCursor().anchor());
		m_columnAnchorLine = textCursor().blockNumber();
		m_columnAnchorColumn = anchor.block() == textCursor().block() ? visualColumn(anchor) : visualColumn(textCursor());
		m_columnLine = m_columnAnchorLine;
		m_columnColumn = visualColumn(textCursor());
	}
	const int line = m_columnLine + (direction > 0 ? 1 : -1);
	if (line < 0 || line >= document()->blockCount()) {
		return false;
	}
	setColumnSelection(m_columnAnchorLine, m_columnAnchorColumn, line, m_columnColumn);
	return true;
}

bool StudioCodeEditor::addCaret(int direction)
{
	if (direction == 0) {
		return false;
	}
	const QVector<QTextCursor> all = carets();
	const auto outer = std::minmax_element(all.cbegin(), all.cend(), [](const QTextCursor& left, const QTextCursor& right) {
		return left.blockNumber() < right.blockNumber();
	});
	const QTextCursor& from = direction < 0 ? *outer.first : *outer.second;
	const QTextBlock target = direction < 0 ? from.block().previous() : from.block().next();
	if (!target.isValid()) {
		return false;
	}
	QTextCursor added(document());
	added.setPosition(positionAtColumn(target, visualColumn(from)));
	QVector<QTextCursor> list = all;
	list << added;
	setCarets(list);
	return true;
}

int StudioCodeEditor::selectAllOccurrences()
{
	QTextCursor cursor = textCursor();
	QString needle = cursor.selectedText();
	bool wholeWord = false;
	if (needle.isEmpty()) {
		// The word at the caret, as a whole word.
		const QString line = cursor.block().text();
		int from = cursor.positionInBlock();
		int to = from;
		while (from > 0 && isNameCharacter(line.at(from - 1))) {
			--from;
		}
		while (to < line.size() && isNameCharacter(line.at(to))) {
			++to;
		}
		needle = line.mid(from, to - from);
		wholeWord = true;
	}
	if (needle.isEmpty() || needle.contains(QChar(0x2029))) {
		return 0;
	}
	QString pattern = QRegularExpression::escape(needle);
	if (wholeWord) {
		pattern = QStringLiteral("(?<![\\w])%1(?![\\w])").arg(pattern);
	}
	const QRegularExpression expression(pattern, QRegularExpression::UseUnicodePropertiesOption);
	// The occurrence the caret is on stays the editor's own caret.
	constexpr int kCaretLimit = 1000;
	QVector<QTextCursor> list;
	QTextCursor own;
	for (QTextBlock block = document()->begin(); block.isValid() && list.size() < kCaretLimit; block = block.next()) {
		QRegularExpressionMatchIterator matches = expression.globalMatch(block.text());
		while (matches.hasNext() && list.size() < kCaretLimit) {
			const QRegularExpressionMatch match = matches.next();
			QTextCursor occurrence(document());
			occurrence.setPosition(block.position() + static_cast<int>(match.capturedStart()));
			occurrence.setPosition(block.position() + static_cast<int>(match.capturedEnd()), QTextCursor::KeepAnchor);
			if (own.isNull() && occurrence.selectionStart() <= cursor.position() && cursor.position() <= occurrence.selectionEnd()) {
				own = occurrence;
			} else {
				list << occurrence;
			}
		}
	}
	if (!own.isNull()) {
		list.prepend(own);
	}
	setCarets(list);
	return caretCount();
}

bool StudioCodeEditor::caretRunContinues(CaretRun run) const
{
	// The same kind of edit, at the carets the last one left, with nothing
	// done to the document since (an undo, another edit, a save) and no caret
	// moved: as QTextDocument merges typing at one caret.
	const QTextDocument* text = document();
	if (run == CaretRun::None || run != m_caretRun || m_caretRunDocument != text || !text->isModified()
		|| text->availableUndoSteps() != m_caretRunUndoSteps || text->characterCount() != m_caretRunCharacters) {
		return false;
	}
	QVector<int> positions;
	for (const QTextCursor& caret : carets()) {
		if (caret.hasSelection()) {
			return false;
		}
		positions << caret.position();
	}
	std::sort(positions.begin(), positions.end());
	return positions == m_caretRunPositions;
}

void StudioCodeEditor::editAtCarets(const std::function<void(QTextCursor&)>& edit, CaretRun run, bool joinsRun)
{
	finishSnippet();
	dismissCompletions();
	forgetAutoClosers();
	const bool join = joinsRun && caretRunContinues(run);
	const QScopedValueRollback<bool> moving(m_movingCarets, true);
	QVector<QTextCursor> all = carets();
	// From the last back, so each edit leaves the places before it alone; the
	// cursors follow the edits made at the others.
	QVector<int> order(all.size());
	std::iota(order.begin(), order.end(), 0);
	std::sort(order.begin(), order.end(), [&all](int left, int right) {
		return all.at(left).selectionStart() > all.at(right).selectionStart();
	});
	QTextCursor group(document());
	if (join) {
		group.joinPreviousEditBlock();
	} else {
		group.beginEditBlock();
	}
	for (const int index : std::as_const(order)) {
		edit(all[index]);
	}
	group.endEditBlock();
	setCarets(all);
	// The run this edit leaves for the next key to join, while every caret
	// stands without a selection.
	if (run == CaretRun::None || m_extraCarets.isEmpty()) {
		return;
	}
	QVector<int> positions;
	for (const QTextCursor& caret : carets()) {
		if (caret.hasSelection()) {
			return;
		}
		positions << caret.position();
	}
	std::sort(positions.begin(), positions.end());
	m_caretRun = run;
	m_caretRunPositions = positions;
	m_caretRunDocument = document();
	m_caretRunUndoSteps = document()->availableUndoSteps();
	m_caretRunCharacters = document()->characterCount();
}

bool StudioCodeEditor::multiCaretKey(QKeyEvent* event)
{
	const Qt::KeyboardModifiers modifiers = event->modifiers() & ~Qt::KeypadModifier;
	const int key = event->key();
	if (key == Qt::Key_Escape) {
		clearExtraCarets();
		return true;
	}
	// A modifier pressed on its own (Shift before Shift+arrow, Ctrl before a
	// chord) is not a key to act on: the carets stay as they are.
	switch (key) {
	case Qt::Key_Shift:
	case Qt::Key_Control:
	case Qt::Key_Alt:
	case Qt::Key_AltGr:
	case Qt::Key_Meta:
	case Qt::Key_Super_L:
	case Qt::Key_Super_R:
	case Qt::Key_Hyper_L:
	case Qt::Key_Hyper_R:
	case Qt::Key_CapsLock:
	case Qt::Key_NumLock:
	case Qt::Key_ScrollLock:
		return true;
	default:
		break;
	}
	// Moving: every caret goes the same way, Shift selecting as it goes.
	const bool shift = modifiers.testFlag(Qt::ShiftModifier);
	const Qt::KeyboardModifiers moveModifiers = modifiers & ~Qt::ShiftModifier;
	QTextCursor::MoveOperation move = QTextCursor::NoMove;
	if (moveModifiers == Qt::NoModifier) {
		switch (key) {
		case Qt::Key_Left: move = QTextCursor::PreviousCharacter; break;
		case Qt::Key_Right: move = QTextCursor::NextCharacter; break;
		case Qt::Key_Up: move = QTextCursor::Up; break;
		case Qt::Key_Down: move = QTextCursor::Down; break;
		case Qt::Key_Home: move = QTextCursor::StartOfBlock; break;
		case Qt::Key_End: move = QTextCursor::EndOfBlock; break;
		default: break;
		}
	} else if (moveModifiers == Qt::ControlModifier && (key == Qt::Key_Left || key == Qt::Key_Right)) {
		move = key == Qt::Key_Left ? QTextCursor::PreviousWord : QTextCursor::NextWord;
	}
	if (move != QTextCursor::NoMove) {
		QVector<QTextCursor> all = carets();
		for (QTextCursor& caret : all) {
			if (!shift && caret.hasSelection() && (move == QTextCursor::PreviousCharacter || move == QTextCursor::NextCharacter)) {
				// An arrow collapses a selection to the side it points to.
				caret.setPosition(move == QTextCursor::PreviousCharacter ? caret.selectionStart() : caret.selectionEnd());
			} else {
				caret.movePosition(move, shift ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
			}
		}
		m_columnAnchorLine = -1;
		setCarets(all);
		return true;
	}
	if (isReadOnly()) {
		clearExtraCarets();
		return false;
	}
	// A run of Backspace, of Delete, or of typing is one undo step, as at one
	// caret; Enter and Tab start a run of typing of their own.
	if (key == Qt::Key_Backspace && (modifiers == Qt::NoModifier || modifiers == Qt::ShiftModifier)) {
		editAtCarets([](QTextCursor& caret) {
			if (caret.hasSelection()) {
				caret.removeSelectedText();
			} else {
				caret.deletePreviousChar();
			}
		}, CaretRun::Backspace, true);
		return true;
	}
	if (key == Qt::Key_Delete && modifiers == Qt::NoModifier) {
		editAtCarets([](QTextCursor& caret) {
			if (caret.hasSelection()) {
				caret.removeSelectedText();
			} else {
				caret.deleteChar();
			}
		}, CaretRun::Delete, true);
		return true;
	}
	if ((key == Qt::Key_Return || key == Qt::Key_Enter) && (modifiers == Qt::NoModifier || modifiers == Qt::ShiftModifier)) {
		editAtCarets([](QTextCursor& caret) {
			const QString line = caret.block().text();
			caret.insertText(QLatin1Char('\n') + line.left(std::min(leadingWhitespace(line), caret.positionInBlock())));
		}, CaretRun::Typing, false);
		return true;
	}
	if (key == Qt::Key_Tab && modifiers == Qt::NoModifier) {
		const QString unit = indentUnit();
		QVector<QTextCursor> all = carets();
		if (std::none_of(all.cbegin(), all.cend(), [](const QTextCursor& caret) { return caret.hasSelection(); })) {
			editAtCarets([&unit](QTextCursor& caret) {
				caret.insertText(unit);
			}, CaretRun::Typing, false);
			return true;
		}
		// As with one caret, Tab over selected text indents its lines, each
		// line once however many carets cover it, as one undo step.
		finishSnippet();
		dismissCompletions();
		forgetAutoClosers();
		const QScopedValueRollback<bool> moving(m_movingCarets, true);
		QSet<int> lines;
		for (const QTextCursor& caret : std::as_const(all)) {
			const QTextBlock first = document()->findBlock(caret.selectionStart());
			QTextBlock last = document()->findBlock(caret.selectionEnd());
			// A selection ending at the start of a line does not take that line.
			if (caret.hasSelection() && last.blockNumber() > first.blockNumber() && caret.selectionEnd() == last.position()) {
				last = last.previous();
			}
			for (int line = first.blockNumber(); line <= last.blockNumber(); ++line) {
				lines.insert(line);
			}
		}
		QList<int> order(lines.cbegin(), lines.cend());
		std::sort(order.begin(), order.end(), std::greater<int>());
		QTextCursor group(document());
		group.beginEditBlock();
		for (const int line : std::as_const(order)) {
			QTextCursor at(document()->findBlockByNumber(line));
			at.insertText(unit);
		}
		group.endEditBlock();
		setCarets(all);
		return true;
	}
	const Qt::KeyboardModifiers command = modifiers & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
	const bool typing = !event->text().isEmpty() && event->text().at(0).isPrint()
		&& (command == Qt::NoModifier || command == (Qt::ControlModifier | Qt::AltModifier));
	if (typing) {
		const QString text = event->text();
		const QChar typed = text.size() == 1 ? text.at(0) : QChar();
		const bool wraps = m_autoClosePairs && !typed.isNull() && !closerFor(typed).isNull();
		editAtCarets([&text, typed, wraps](QTextCursor& caret) {
			if (wraps && caret.hasSelection()) {
				// As with one caret, a bracket or quote typed over a selection
				// goes around it, which stays selected.
				const int start = caret.selectionStart();
				const int end = caret.selectionEnd();
				QTextCursor edit(caret.document());
				edit.setPosition(end);
				edit.insertText(QString(closerFor(typed)));
				edit.setPosition(start);
				edit.insertText(QString(typed));
				caret.setPosition(start + 1);
				caret.setPosition(end + 1, QTextCursor::KeepAnchor);
				return;
			}
			caret.insertText(text);
		}, CaretRun::Typing, true);
		return true;
	}
	if (event->matches(QKeySequence::Paste)) {
		// Pasting at several carets puts the text (or one line each, when the
		// clipboard holds as many lines as there are carets) at every one.
		paste();
		return true;
	}
	// Anything else (a shortcut the editor handles, undo, a page key) goes
	// back to one caret first.
	clearExtraCarets();
	return false;
}

// ---------------------------------------------------------------------------
// CodeFindBar
// ---------------------------------------------------------------------------

CodeFindBar::CodeFindBar(QPlainTextEdit* editor, QWidget* parent)
	: QWidget(parent)
	, m_editor(editor)
{
	setObjectName(QStringLiteral("codeFindBar"));
	setAttribute(Qt::WA_StyledBackground, true);
	setAccessibleName(QCoreApplication::translate("SlopStudioCodeEditor", "Find in file"));
	// Find on the first row, replace on a second one that only Ctrl+H shows.
	auto* rows = new QVBoxLayout(this);
	rows->setContentsMargins(8, 4, 6, 4);
	rows->setSpacing(4);
	auto* layout = new QHBoxLayout;
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(4);
	rows->addLayout(layout);

	m_field = new QLineEdit(this);
	m_field->setObjectName(QStringLiteral("codeFindField"));
	m_field->setPlaceholderText(QCoreApplication::translate("SlopStudioCodeEditor", "Find in file"));
	m_field->setAccessibleName(QCoreApplication::translate("SlopStudioCodeEditor", "Find in file"));
	m_field->setAccessibleDescription(QCoreApplication::translate("SlopStudioCodeEditor", "Enter finds the next match, Shift+Enter the previous one, and Escape closes the find bar."));
	m_field->setClearButtonEnabled(true);
	m_field->installEventFilter(this);
	layout->addWidget(m_field, 1);

	m_count = new QLabel(this);
	m_count->setObjectName(QStringLiteral("fieldHint"));
	m_count->setAccessibleName(QCoreApplication::translate("SlopStudioCodeEditor", "Find matches"));
	layout->addWidget(m_count);

	// The options are short glyphs, as code editors draw them; each says what
	// it does in its tooltip and accessible name, and shows its state by
	// being pressed in, not by colour alone.
	const auto option = [this, layout](const QString& glyph, const QString& name, const QString& tip, const char* objectName) {
		auto* button = new QToolButton(this);
		button->setObjectName(QString::fromLatin1(objectName));
		button->setText(glyph);
		button->setCheckable(true);
		button->setAutoRaise(true);
		button->setFocusPolicy(Qt::TabFocus);
		button->setToolTip(tip);
		button->setAccessibleName(name);
		layout->addWidget(button);
		return button;
	};
	m_matchCase = option(QStringLiteral("Aa"), QCoreApplication::translate("SlopStudioCodeEditor", "Match case"),
		QCoreApplication::translate("SlopStudioCodeEditor", "Match case"), "codeFindMatchCase");
	m_wholeWord = option(QStringLiteral("ab"), QCoreApplication::translate("SlopStudioCodeEditor", "Whole word"),
		QCoreApplication::translate("SlopStudioCodeEditor", "Whole word: letters, digits and _ either side end a match"), "codeFindWholeWord");
	QFont underlined = m_wholeWord->font();
	underlined.setUnderline(true);
	m_wholeWord->setFont(underlined);
	m_regularExpression = option(QStringLiteral(".*"), QCoreApplication::translate("SlopStudioCodeEditor", "Regular expression"),
		QCoreApplication::translate("SlopStudioCodeEditor", "Regular expression, matched within each line; a replacement can use $1 or \\1 for a group"), "codeFindRegex");
	m_inSelection = option(QStringLiteral("≡"), QCoreApplication::translate("SlopStudioCodeEditor", "In selection"),
		QCoreApplication::translate("SlopStudioCodeEditor", "In selection: find and replace only inside the lines selected when the bar opened"), "codeFindInSelection");
	// Searching for code: the fields read left to right in every locale.
	m_field->setLayoutDirection(Qt::LeftToRight);
	m_countTimer = new QTimer(this);
	m_countTimer->setSingleShot(true);
	m_countTimer->setInterval(100);
	connect(m_countTimer, &QTimer::timeout, this, &CodeFindBar::refreshCount);

	QToolButton* previous = createToolButton(QStringLiteral("chevron-up"), QCoreApplication::translate("SlopStudioCodeEditor", "Previous Match"), QCoreApplication::translate("SlopStudioCodeEditor", "Select the previous match (Shift+Enter or Shift+F3)."), false);
	QToolButton* next = createToolButton(QStringLiteral("chevron-down"), QCoreApplication::translate("SlopStudioCodeEditor", "Next Match"), QCoreApplication::translate("SlopStudioCodeEditor", "Select the next match (Enter or F3)."), false);
	QToolButton* close = createToolButton(QStringLiteral("close"), QCoreApplication::translate("SlopStudioCodeEditor", "Close Find"), QCoreApplication::translate("SlopStudioCodeEditor", "Hide the find bar (Escape)."), false);
	for (QToolButton* button : {previous, next, close}) {
		setBaseIconSize(button, QSize(14, 14));
		layout->addWidget(button);
	}

	m_replaceRow = new QWidget(this);
	auto* replaceLayout = new QHBoxLayout(m_replaceRow);
	replaceLayout->setContentsMargins(0, 0, 0, 0);
	replaceLayout->setSpacing(4);
	m_replaceField = new QLineEdit(m_replaceRow);
	m_replaceField->setObjectName(QStringLiteral("codeReplaceField"));
	m_replaceField->setPlaceholderText(QCoreApplication::translate("SlopStudioCodeEditor", "Replace with"));
	m_replaceField->setAccessibleName(QCoreApplication::translate("SlopStudioCodeEditor", "Replace with"));
	m_replaceField->setAccessibleDescription(QCoreApplication::translate("SlopStudioCodeEditor", "Enter replaces the selected match and moves to the next, Ctrl+Enter replaces every match, and Escape closes the bar."));
	m_replaceField->setClearButtonEnabled(true);
	m_replaceField->setLayoutDirection(Qt::LeftToRight);
	m_replaceField->installEventFilter(this);
	replaceLayout->addWidget(m_replaceField, 1);
	auto* replaceOne = new QToolButton(m_replaceRow);
	replaceOne->setObjectName(QStringLiteral("codeReplaceOne"));
	replaceOne->setText(QCoreApplication::translate("SlopStudioCodeEditor", "Replace"));
	replaceOne->setToolTip(QCoreApplication::translate("SlopStudioCodeEditor", "Replace the selected match and select the next (Enter)."));
	replaceOne->setAccessibleName(QCoreApplication::translate("SlopStudioCodeEditor", "Replace"));
	auto* replaceEvery = new QToolButton(m_replaceRow);
	replaceEvery->setObjectName(QStringLiteral("codeReplaceAll"));
	replaceEvery->setText(QCoreApplication::translate("SlopStudioCodeEditor", "Replace All"));
	replaceEvery->setToolTip(QCoreApplication::translate("SlopStudioCodeEditor", "Replace every match in the file as one undo step (Ctrl+Enter)."));
	replaceEvery->setAccessibleName(QCoreApplication::translate("SlopStudioCodeEditor", "Replace All"));
	for (QToolButton* button : {replaceOne, replaceEvery}) {
		button->setToolButtonStyle(Qt::ToolButtonTextOnly);
		button->setAutoRaise(true);
		button->setFocusPolicy(Qt::TabFocus);
		replaceLayout->addWidget(button);
	}
	rows->addWidget(m_replaceRow);
	m_replaceRow->hide();
	connect(replaceOne, &QToolButton::clicked, this, [this]() {
		replaceCurrent();
	});
	connect(replaceEvery, &QToolButton::clicked, this, [this]() {
		replaceAll();
	});

	connect(m_field, &QLineEdit::textChanged, this, [this]() {
		// Searching as the user types starts from the current match, so adding
		// characters narrows the selection in place instead of jumping ahead.
		// The count follows a moment after the last key.
		if (m_field->text().isEmpty()) {
			refreshCount();
			updateEditorHighlight();
			return;
		}
		find(false, true);
		scheduleCount();
	});
	for (QToolButton* button : {m_matchCase, m_wholeWord, m_regularExpression}) {
		connect(button, &QToolButton::toggled, this, &CodeFindBar::optionToggled);
	}
	connect(m_inSelection, &QToolButton::toggled, this, [this](bool checked) {
		setInSelection(checked);
	});
	connect(previous, &QToolButton::clicked, this, [this]() {
		findPrevious();
	});
	connect(next, &QToolButton::clicked, this, [this]() {
		findNext();
	});
	connect(close, &QToolButton::clicked, this, [this]() {
		hide();
		if (m_editor) {
			m_editor->setFocus(Qt::OtherFocusReason);
		}
	});
	if (m_editor) {
		// Read-only changes arrive as an event on the editor.
		m_editor->installEventFilter(this);
	}
	syncReadOnly();
	hide();
}

void CodeFindBar::syncReadOnly()
{
	const bool writable = m_editor && !m_editor->isReadOnly();
	m_replaceRow->setEnabled(writable);
	m_replaceField->setPlaceholderText(writable ? QCoreApplication::translate("SlopStudioCodeEditor", "Replace with") : QCoreApplication::translate("SlopStudioCodeEditor", "Read-only file"));
	m_replaceField->setToolTip(writable ? QString() : QCoreApplication::translate("SlopStudioCodeEditor", "This file is open read-only, so nothing in it can be replaced."));
}

void CodeFindBar::activateReplace()
{
	activate();
	syncReadOnly();
	m_replaceRow->show();
	if (!m_field->text().isEmpty()) {
		// Select the match Enter would replace: the one at or after the caret.
		find(false, true);
		refreshCount();
		if (m_replaceRow->isEnabled()) {
			m_replaceField->setFocus(Qt::ShortcutFocusReason);
			m_replaceField->selectAll();
		}
	}
}

int CodeFindBar::options() const
{
	return (m_matchCase->isChecked() ? MatchCase : 0) | (m_wholeWord->isChecked() ? WholeWord : 0)
		| (m_regularExpression->isChecked() ? RegularExpression : 0);
}

void CodeFindBar::setOptions(int options)
{
	{
		const QSignalBlocker caseBlocker(m_matchCase);
		const QSignalBlocker wordBlocker(m_wholeWord);
		const QSignalBlocker regexBlocker(m_regularExpression);
		m_matchCase->setChecked(options & MatchCase);
		m_wholeWord->setChecked(options & WholeWord);
		m_regularExpression->setChecked(options & RegularExpression);
	}
	if (isVisible()) {
		refreshCount();
		updateEditorHighlight();
	}
}

void CodeFindBar::optionToggled()
{
	if (!m_field->text().isEmpty()) {
		find(false, true);
	}
	refreshCount();
	updateEditorHighlight();
	if (optionsChanged) {
		optionsChanged(options());
	}
}

bool CodeFindBar::inSelection() const
{
	return m_inSelection->isChecked() && !m_scope.isNull() && m_scope.hasSelection();
}

bool CodeFindBar::scopeUsable() const
{
	return m_editor && !m_scope.isNull() && m_scope.hasSelection() && m_scope.document() == m_editor->document();
}

void CodeFindBar::setInSelection(bool enabled)
{
	if (enabled && m_editor && (m_scope.isNull() || !m_scope.hasSelection() || m_scope.document() != m_editor->document())) {
		// The scope is what is selected now; with nothing selected there is none.
		const QTextCursor selection = m_editor->textCursor();
		m_scope = selection.hasSelection() ? selection : QTextCursor();
	}
	if (!enabled) {
		m_scope = QTextCursor();
	}
	const bool on = enabled && !m_scope.isNull();
	{
		const QSignalBlocker blocker(m_inSelection);
		m_inSelection->setChecked(on);
	}
	refreshCount();
	updateEditorHighlight();
	if (enabled && !on) {
		m_count->setText(QCoreApplication::translate("SlopStudioCodeEditor", "Select the text to search in first."));
		m_field->setAccessibleDescription(m_count->text());
	}
}

QString CodeFindBar::patternError() const
{
	static_cast<void>(expression());
	return m_patternError;
}

QString CodeFindBar::countText() const
{
	return m_count->text();
}

const QRegularExpression& CodeFindBar::expression() const
{
	const QString key = QString::number(options()) + QLatin1Char(':') + m_field->text();
	if (key != m_expressionKey) {
		m_expressionKey = key;
		m_expression = textSearchExpression(m_field->text(), m_matchCase->isChecked(), m_wholeWord->isChecked(),
			m_regularExpression->isChecked(), &m_patternError);
	}
	return m_expression;
}

std::pair<int, int> CodeFindBar::searchRange() const
{
	if (!m_editor) {
		return {0, 0};
	}
	if (m_inSelection->isChecked()) {
		if (scopeUsable()) {
			return {m_scope.selectionStart(), m_scope.selectionEnd()};
		}
		// The selection searched in is gone (another tab, its lines deleted, a
		// reload): nothing matches until a new one is chosen, never the whole file.
		const int caret = m_editor->textCursor().position();
		return {caret, caret};
	}
	return {0, m_editor->document()->characterCount() - 1};
}

CodeFindBar::Match CodeFindBar::findFrom(int position, bool backward) const
{
	Match found;
	const QRegularExpression& pattern = expression();
	if (!m_editor || m_field->text().isEmpty() || !pattern.isValid()) {
		return found;
	}
	const QTextDocument* document = m_editor->document();
	const auto [rangeStart, rangeEnd] = searchRange();
	position = std::clamp(position, rangeStart, rangeEnd);
	QTextBlock block = document->findBlock(position);
	if (!backward) {
		// Matching from inside the line keeps what lies before in view of
		// look-behinds and whole words.
		int offset = position - block.position();
		for (; block.isValid() && block.position() <= rangeEnd; block = block.next(), offset = 0) {
			QRegularExpressionMatchIterator matches = pattern.globalMatch(block.text(), offset);
			while (matches.hasNext()) {
				const QRegularExpressionMatch match = matches.next();
				const int start = block.position() + static_cast<int>(match.capturedStart());
				const int end = block.position() + static_cast<int>(match.capturedEnd());
				if (end == start || start < rangeStart) {
					continue;
				}
				if (end > rangeEnd) {
					return found;
				}
				return {start, end, match};
			}
		}
		return found;
	}
	for (; block.isValid() && block.position() + block.length() > rangeStart; block = block.previous()) {
		Match last;
		QRegularExpressionMatchIterator matches = pattern.globalMatch(block.text());
		while (matches.hasNext()) {
			const QRegularExpressionMatch match = matches.next();
			const int start = block.position() + static_cast<int>(match.capturedStart());
			const int end = block.position() + static_cast<int>(match.capturedEnd());
			if (start >= position) {
				break;
			}
			if (end == start || start < rangeStart || end > rangeEnd) {
				continue;
			}
			last = {start, end, match};
		}
		if (last.start >= 0) {
			return last;
		}
	}
	return found;
}

QString CodeFindBar::replacementFor(const Match& match) const
{
	return m_regularExpression->isChecked() ? expandTextSearchReplacement(m_replaceField->text(), match.match) : m_replaceField->text();
}

void CodeFindBar::scheduleCount()
{
	m_countTimer->start();
}

void CodeFindBar::updateEditorHighlight()
{
	auto* editor = dynamic_cast<StudioCodeEditor*>(m_editor);
	if (!editor) {
		return;
	}
	if (!isVisible()) {
		editor->clearSearchHighlight();
		return;
	}
	const bool scoped = inSelection() && m_scope.document() == m_editor->document();
	const auto [start, end] = scoped ? searchRange() : std::pair<int, int> {-1, -1};
	const bool searching = !m_field->text().isEmpty() && expression().isValid();
	editor->setSearchHighlight(searching ? expression() : QRegularExpression(), start, end);
}

void CodeFindBar::showEvent(QShowEvent* event)
{
	QWidget::showEvent(event);
	updateEditorHighlight();
}

void CodeFindBar::hideEvent(QHideEvent* event)
{
	QWidget::hideEvent(event);
	// Closing the bar ends In selection; a page change only hides the shading.
	if (isHidden()) {
		m_scope = QTextCursor();
		const QSignalBlocker blocker(m_inSelection);
		m_inSelection->setChecked(false);
	}
	if (auto* editor = dynamic_cast<StudioCodeEditor*>(m_editor)) {
		editor->clearSearchHighlight();
	}
}

bool CodeFindBar::replaceCurrent()
{
	const QString needle = m_field->text();
	if (needle.isEmpty() || !m_editor || m_editor->isReadOnly()) {
		return false;
	}
	if (!expression().isValid()) {
		refreshCount();
		return false;
	}
	QTextCursor cursor = m_editor->textCursor();
	bool replaced = false;
	if (cursor.hasSelection()) {
		const Match match = findFrom(cursor.selectionStart(), false);
		if (match.start == cursor.selectionStart() && match.end == cursor.selectionEnd()) {
			cursor.beginEditBlock();
			cursor.insertText(replacementFor(match));
			cursor.endEditBlock();
			m_editor->setTextCursor(cursor);
			replaced = true;
		}
	}
	find(false);
	refreshCount();
	return replaced;
}

int CodeFindBar::replaceAll()
{
	const QString needle = m_field->text();
	if (needle.isEmpty() || !m_editor || m_editor->isReadOnly()) {
		return 0;
	}
	const QRegularExpression& pattern = expression();
	if (!pattern.isValid()) {
		refreshCount();
		return 0;
	}
	// Every match is found first and replaced from the last back, so a
	// replacement that contains the find text is never replaced again and
	// each position stays good until its turn.
	QTextDocument* document = m_editor->document();
	const auto [rangeStart, rangeEnd] = searchRange();
	struct Change {
		int start;
		int end;
		QString text;
	};
	QVector<Change> changes;
	for (QTextBlock block = document->findBlock(rangeStart); block.isValid() && block.position() <= rangeEnd; block = block.next()) {
		QRegularExpressionMatchIterator matches = pattern.globalMatch(block.text());
		while (matches.hasNext()) {
			const QRegularExpressionMatch match = matches.next();
			const int start = block.position() + static_cast<int>(match.capturedStart());
			const int end = block.position() + static_cast<int>(match.capturedEnd());
			if (end == start || start < rangeStart || end > rangeEnd) {
				continue;
			}
			changes.append({start, end, replacementFor({start, end, match})});
		}
	}
	if (!changes.isEmpty()) {
		QTextCursor edit(document);
		edit.beginEditBlock();
		for (auto change = changes.crbegin(); change != changes.crend(); ++change) {
			edit.setPosition(change->start);
			edit.setPosition(change->end, QTextCursor::KeepAnchor);
			edit.insertText(change->text);
		}
		edit.endEditBlock();
	}
	const int count = static_cast<int>(changes.size());
	refreshCount();
	m_count->setText(QCoreApplication::translate("SlopStudioCodeEditor", "%n replaced", nullptr, count));
	m_field->setAccessibleDescription(m_count->text());
	return count;
}

QLineEdit* CodeFindBar::replaceField() const
{
	return m_replaceField;
}

bool CodeFindBar::replaceShown() const
{
	return m_replaceRow->isVisible();
}

void CodeFindBar::activate()
{
	if (m_editor) {
		const QTextCursor cursor = m_editor->textCursor();
		const QString selected = cursor.selectedText();
		// QTextCursor reports a line break inside a selection as U+2029. A
		// selection within a line is what to find; one across lines is where
		// to find it, and turns In selection on.
		if (!selected.isEmpty() && !selected.contains(QChar(0x2029))) {
			const QSignalBlocker blocker(m_field);
			m_field->setText(selected);
		} else if (!selected.isEmpty()) {
			m_scope = cursor;
			const QSignalBlocker blocker(m_inSelection);
			m_inSelection->setChecked(true);
		}
	}
	show();
	m_replaceRow->hide();
	m_field->setFocus(Qt::ShortcutFocusReason);
	m_field->selectAll();
	refreshCount();
	updateEditorHighlight();
}

bool CodeFindBar::findNext()
{
	const bool found = find(false);
	refreshCount();
	return found;
}

bool CodeFindBar::findPrevious()
{
	const bool found = find(true);
	refreshCount();
	return found;
}

QString CodeFindBar::text() const
{
	return m_field->text();
}

QLineEdit* CodeFindBar::field() const
{
	return m_field;
}

int CodeFindBar::matchCount() const
{
	return m_matchCount;
}

bool CodeFindBar::find(bool backward, bool fromSelectionStart)
{
	updateEditorHighlight();
	const QString needle = m_field->text();
	if (needle.isEmpty() || !m_editor) {
		refreshCount();
		return false;
	}
	if (!expression().isValid()) {
		refreshCount();
		return false;
	}
	// Found without moving the editor's caret, so a search that finds
	// nothing, as while a word is still being typed, leaves the caret, the
	// selection and the view where they were.
	const QTextCursor current = m_editor->textCursor();
	const int from = backward || fromSelectionStart ? current.selectionStart() : current.selectionEnd();
	Match match = findFrom(from, backward);
	if (match.start < 0) {
		// Wrap around and try once more from the other end of the range.
		const auto [rangeStart, rangeEnd] = searchRange();
		match = findFrom(backward ? rangeEnd : rangeStart, backward);
	}
	if (match.start < 0) {
		return false;
	}
	QTextCursor selection(m_editor->document());
	selection.setPosition(match.start);
	selection.setPosition(match.end, QTextCursor::KeepAnchor);
	m_editor->setTextCursor(selection);
	m_editor->ensureCursorVisible();
	return true;
}

void CodeFindBar::refreshCount()
{
	m_countTimer->stop();
	m_matchCount = 0;
	int current = 0;
	const QString needle = m_field->text();
	const bool valid = !needle.isEmpty() && expression().isValid();
	if (valid && m_editor) {
		// One pass over the lines in range, the current match found on the way.
		const QRegularExpression& pattern = expression();
		const QTextCursor selection = m_editor->textCursor();
		const auto [rangeStart, rangeEnd] = searchRange();
		for (QTextBlock block = m_editor->document()->findBlock(rangeStart); block.isValid() && block.position() <= rangeEnd && m_matchCount < kFindCountLimit;
			 block = block.next()) {
			QRegularExpressionMatchIterator matches = pattern.globalMatch(block.text());
			while (matches.hasNext() && m_matchCount < kFindCountLimit) {
				const QRegularExpressionMatch match = matches.next();
				const int start = block.position() + static_cast<int>(match.capturedStart());
				const int end = block.position() + static_cast<int>(match.capturedEnd());
				if (end == start || start < rangeStart || end > rangeEnd) {
					continue;
				}
				++m_matchCount;
				if (selection.hasSelection() && start == selection.selectionStart() && end == selection.selectionEnd()) {
					current = m_matchCount;
				}
			}
		}
	}
	if (needle.isEmpty()) {
		m_count->clear();
	} else if (!valid) {
		m_count->setText(m_patternError);
	} else if (m_inSelection->isChecked() && !scopeUsable()) {
		m_count->setText(QCoreApplication::translate("SlopStudioCodeEditor", "Select the text to search in first."));
	} else if (m_matchCount == 0) {
		m_count->setText(QCoreApplication::translate("SlopStudioCodeEditor", "No matches"));
	} else if (m_matchCount >= kFindCountLimit) {
		m_count->setText(QCoreApplication::translate("SlopStudioCodeEditor", "%1+ matches").arg(kFindCountLimit));
	} else if (current > 0) {
		m_count->setText(QCoreApplication::translate("SlopStudioCodeEditor", "%1 of %2").arg(current).arg(m_matchCount));
	} else {
		m_count->setText(QCoreApplication::translate("SlopStudioCodeEditor", "%n match(es)", nullptr, m_matchCount));
	}
	m_field->setAccessibleDescription(m_count->text());
}

bool CodeFindBar::eventFilter(QObject* watched, QEvent* event)
{
	if (watched == m_editor && event->type() == QEvent::ReadOnlyChange) {
		syncReadOnly();
		return false;
	}
	if (watched == m_replaceField && event->type() == QEvent::KeyPress) {
		const auto* key = static_cast<QKeyEvent*>(event);
		if (key->key() == Qt::Key_Escape) {
			hide();
			if (m_editor) {
				m_editor->setFocus(Qt::OtherFocusReason);
			}
			return true;
		}
		if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
			if (key->modifiers().testFlag(Qt::ControlModifier)) {
				replaceAll();
			} else {
				replaceCurrent();
			}
			return true;
		}
	}
	if (watched == m_replaceField && event->type() == QEvent::ShortcutOverride) {
		const auto* key = static_cast<QKeyEvent*>(event);
		if (key->key() == Qt::Key_Escape || key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
			event->accept();
			return true;
		}
	}
	if (watched == m_field && event->type() == QEvent::KeyPress) {
		const auto* key = static_cast<QKeyEvent*>(event);
		if (key->key() == Qt::Key_Escape) {
			hide();
			if (m_editor) {
				m_editor->setFocus(Qt::OtherFocusReason);
			}
			return true;
		}
		if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
			if (key->modifiers().testFlag(Qt::ShiftModifier)) {
				findPrevious();
			} else {
				findNext();
			}
			return true;
		}
	}
	// Escape and Enter belong to the bar while its field has focus, even
	// where a surface shortcut also uses the key (Ctrl+Enter opens a line in
	// the editor; here it finds the next match).
	if (watched == m_field && event->type() == QEvent::ShortcutOverride) {
		const int key = static_cast<QKeyEvent*>(event)->key();
		if (key == Qt::Key_Escape || key == Qt::Key_Return || key == Qt::Key_Enter) {
			event->accept();
			return true;
		}
	}
	return QWidget::eventFilter(watched, event);
}

} // namespace slopstudio
