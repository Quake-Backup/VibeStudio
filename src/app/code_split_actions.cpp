// The Code page's split view: two editor groups side by side, each with its
// own tabs, editor, find bar, caret and scroll, over the same open files. A
// file open in both groups is one document seen twice, so its text, undo
// history, unsaved state and saving are shared, while each view keeps its own
// caret and scroll. Commands act on the active group, the one last focused or
// clicked (setActiveCodeGroup), and the session keeps both groups' tabs.
//
// While a group is active its views are the CodeTab views (anchor, position,
// scroll) the rest of the Code page reads and writes; the other group keeps
// its views as cursors in its own tabs, so edits made in the active group move
// them with the text. A group left with no tab closes: the second simply goes,
// and when the first empties the second group's tabs move into it, so the one
// group of an unsplit page is always the first.

#include "app/application_shell.h"

#include "app/code_editor.h"
#include "app/studio_actions.h"
#include "app/studio_docks.h"
#include "app/studio_icons.h"
#include "app/studio_layout.h"
#include "app/syntax_highlight.h"
#include "app/ui_primitives.h"

#include <QAction>
#include <QApplication>
#include <QEvent>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStatusBar>
#include <QTabBar>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <utility>

namespace slopstudio {
namespace {

// Hands a watched object's events to the shell; true takes the event.
class CodeSplitEventHook final : public QObject {
public:
	using Hook = std::function<bool(QObject*, QEvent*)>;
	CodeSplitEventHook(Hook hook, QObject* parent)
		: QObject(parent)
		, m_hook(std::move(hook))
	{
	}
	// The shell is closing: nothing is handed on any more.
	void retire()
	{
		m_hook = {};
	}

protected:
	bool eventFilter(QObject* watched, QEvent* event) override
	{
		return m_hook ? m_hook(watched, event) : QObject::eventFilter(watched, event);
	}

private:
	Hook m_hook;
};

// The line over the active group's tabs. It takes the theme's selection
// colour, which every theme (high-visibility ones too) keeps distinct, and
// its place over one group of two says which is active without colour.
class CodeGroupAccent final : public QWidget {
public:
	explicit CodeGroupAccent(QWidget* parent)
		: QWidget(parent)
	{
		setObjectName(QStringLiteral("codeGroupAccent"));
		setAttribute(Qt::WA_TransparentForMouseEvents);
		setFocusPolicy(Qt::NoFocus);
		hide();
	}

protected:
	void paintEvent(QPaintEvent*) override
	{
		QPainter painter(this);
		painter.fillRect(rect(), palette().color(QPalette::Highlight));
	}
};

// The tab bars over the editor groups. Each lies over its group's pane and is
// as wide as it, so the tabs stay above their editor however the groups share
// the width and whichever way the page reads (the splitter mirrors the panes
// in a right-to-left layout; the bars follow their geometry).
class CodeTabRow final : public QWidget {
public:
	explicit CodeTabRow(QWidget* parent = nullptr)
		: QWidget(parent)
	{
		setObjectName(QStringLiteral("codeTabRow"));
		setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
	}

	void setGroup(int group, QTabBar* bar, QWidget* pane, QWidget* accent)
	{
		Slot& slot = m_groups.at(static_cast<size_t>(group));
		slot.bar = bar;
		slot.pane = pane;
		slot.accent = accent;
		bar->setParent(this);
		accent->setParent(this);
		updateGeometry();
		place();
	}

	void place()
	{
		const int thickness = std::max(2, fontMetrics().height() / 9);
		const int origin = mapToGlobal(QPoint(0, 0)).x();
		for (const Slot& slot : m_groups) {
			if (!slot.bar) {
				continue;
			}
			QRect area(0, 0, width(), height());
			if (slot.pane && !slot.pane->isHidden()) {
				area = QRect(slot.pane->mapToGlobal(QPoint(0, 0)).x() - origin, 0, slot.pane->width(), height());
			}
			if (slot.bar->geometry() != area) {
				slot.bar->setGeometry(area);
			}
			if (slot.accent) {
				const QRect line(area.left(), 0, area.width(), thickness);
				if (slot.accent->geometry() != line) {
					slot.accent->setGeometry(line);
				}
				slot.accent->raise();
			}
		}
	}

	QSize sizeHint() const override
	{
		QSize hint(0, 0);
		for (const Slot& slot : m_groups) {
			if (slot.bar && !slot.bar->isHidden()) {
				const QSize bar = slot.bar->sizeHint();
				hint.rwidth() += bar.width();
				hint.setHeight(std::max(hint.height(), bar.height()));
			}
		}
		return hint;
	}

	QSize minimumSizeHint() const override
	{
		return {0, sizeHint().height()};
	}

protected:
	bool event(QEvent* event) override
	{
		// A bar's tabs or font changed (it has no layout of ours to tell).
		if (event->type() == QEvent::LayoutRequest) {
			updateGeometry();
			place();
		}
		return QWidget::event(event);
	}

	void resizeEvent(QResizeEvent* event) override
	{
		QWidget::resizeEvent(event);
		place();
	}

private:
	struct Slot {
		QPointer<QTabBar> bar;
		QPointer<QWidget> pane;
		QPointer<QWidget> accent;
	};
	std::array<Slot, 2> m_groups;
};

QTextCursor codeViewCursor(QTextDocument* document, int anchor, int position)
{
	QTextCursor cursor(document);
	const int last = std::max(0, document->characterCount() - 1);
	cursor.setPosition(std::clamp(anchor, 0, last));
	cursor.setPosition(std::clamp(position, 0, last), QTextCursor::KeepAnchor);
	return cursor;
}

} // namespace

struct ApplicationShell::CodeSplitState {
	// One tab of a group. While the group is not the active one, its caret and
	// selection are kept as a cursor, which the document moves with edits made
	// in the other group, and its scroll as the bars' values.
	struct View {
		QPointer<QTextDocument> document;
		QTextCursor cursor;
		int scroll = 0;
		int horizontalScroll = 0;
	};
	struct Group {
		QPointer<QWidget> pane;
		QPointer<QTabBar> tabBar;
		QPointer<StudioCodeEditor> editor;
		QPointer<CodeFindBar> findBar;
		QPointer<QWidget> accent;
		// In the order the tab bar shows them.
		QVector<View> tabs;
	};
	std::array<Group, 2> groups;
	int active = 0;
	bool split = false;
	QPointer<QSplitter> splitter;
	QPointer<QWidget> row;
	QPointer<QObject> hook;
	// Set while a bar's current tab is set here, not by the user.
	bool syncingBars = false;
	// Set while the groups are being rearranged; focus changes wait.
	bool changing = false;
	bool guarded = false;
	// Set while one editor follows the other's zoom.
	bool zooming = false;
};

// ---------------------------------------------------------------------------
// Building the editor area
// ---------------------------------------------------------------------------

QWidget* ApplicationShell::buildCodeEditorArea(const QList<QWidget*>& strip)
{
	m_codeSplitState = std::make_shared<CodeSplitState>();
	CodeSplitState& state = *m_codeSplitState;
	CodeSplitState::Group& first = state.groups[0];
	first.tabBar = m_codeTabBar;
	first.editor = m_codeEditor;
	first.findBar = m_codeFindBar;

	// Clicks on a group's tabs or text make it active; a middle click closes a
	// tab; the panes' geometry places the tabs over them.
	auto* hook = new CodeSplitEventHook(
		[this](QObject* watched, QEvent* event) {
			if (!m_codeSplitState) {
				return false;
			}
			CodeSplitState& split = *m_codeSplitState;
			for (int group = 0; group < 2; ++group) {
				const CodeSplitState::Group& candidate = split.groups[static_cast<size_t>(group)];
				if (candidate.pane && watched == candidate.pane.data()) {
					const QEvent::Type type = event->type();
					if (type == QEvent::Resize || type == QEvent::Move || type == QEvent::Show || type == QEvent::Hide) {
						if (auto* row = static_cast<CodeTabRow*>(split.row.data())) {
							row->place();
						}
					}
					return false;
				}
				if (candidate.tabBar && watched == candidate.tabBar.data()) {
					if (event->type() == QEvent::MouseButtonPress && split.split && group != split.active) {
						setActiveCodeGroup(group);
					}
					if (event->type() == QEvent::MouseButtonRelease) {
						const auto* mouse = static_cast<QMouseEvent*>(event);
						const int index = mouse->button() == Qt::MiddleButton ? candidate.tabBar->tabAt(mouse->position().toPoint()) : -1;
						if (index >= 0) {
							closeCodeGroupTab(group, index);
							return true;
						}
					}
					return false;
				}
				if (candidate.editor && watched == candidate.editor->viewport() && event->type() == QEvent::MouseButtonPress && split.split
					&& group != split.active) {
					setActiveCodeGroup(group);
					return false;
				}
			}
			return false;
		},
		this);
	state.hook = hook;

	auto* row = new CodeTabRow;
	state.row = row;
	state.splitter = createSplitter(Qt::Horizontal, QStringLiteral("codeEditorGroups"), tr("Editor groups"));
	auto* pane = new QWidget;
	pane->setObjectName(QStringLiteral("codeFirstGroup"));
	auto* paneLayout = new QVBoxLayout(pane);
	paneLayout->setContentsMargins(0, 0, 0, 0);
	paneLayout->setSpacing(0);
	paneLayout->addWidget(m_codeFindBar);
	paneLayout->addWidget(m_codeEditor, 1);
	first.pane = pane;
	first.accent = new CodeGroupAccent(row);
	state.splitter->addWidget(pane);
	row->setGroup(0, m_codeTabBar, pane, first.accent);
	wireCodeGroupTabBar(0);
	pane->installEventFilter(hook);
	m_codeEditor->viewport()->installEventFilter(hook);

	// The group holding the keyboard focus is the active one.
	connect(qApp, &QApplication::focusChanged, this, [this](QWidget*, QWidget* now) {
		if (!m_codeSplitState || !m_codeSplitState->split || m_codeSplitState->changing || !now) {
			return;
		}
		const int group = codeGroupOf(now);
		if (group >= 0 && group != m_codeSplitState->active) {
			setActiveCodeGroup(group);
		}
	});

	auto* area = new QWidget;
	area->setObjectName(QStringLiteral("codeEditorArea"));
	auto* layout = new QVBoxLayout(area);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	layout->addWidget(row);
	for (QWidget* widget : strip) {
		layout->addWidget(widget);
	}
	layout->addWidget(state.splitter, 1);
	row->hide();
	return area;
}

void ApplicationShell::wireCodeGroupTabBar(int group)
{
	QTabBar* bar = codeGroupTabBar(group);
	if (!bar || !m_codeSplitState) {
		return;
	}
	bar->setObjectName(group == 0 ? QStringLiteral("codeTabs") : QStringLiteral("codeSplitTabs"));
	bar->setAccessibleName(group == 0 ? tr("Open files") : tr("Open files in the second group"));
	bar->setDocumentMode(true);
	// Each tab gets the studio's own close button (addCodeGroupTab), not the
	// style's, so it matches the rest of the shell's icons.
	bar->setTabsClosable(false);
	bar->setMovable(true);
	bar->setExpanding(false);
	bar->setUsesScrollButtons(true);
	bar->setElideMode(Qt::ElideMiddle);
	bar->setFocusPolicy(Qt::TabFocus);
	bar->setContextMenuPolicy(Qt::CustomContextMenu);
	bar->setVisible(false);
	if (m_codeSplitState->hook) {
		bar->installEventFilter(m_codeSplitState->hook);
	}
	connect(bar, &QTabBar::currentChanged, this, [this, group](int barIndex) {
		if (!m_codeSplitState || m_codeSplitState->syncingBars || barIndex < 0) {
			return;
		}
		const int index = codeTabAt(group, barIndex);
		if (index < 0) {
			return;
		}
		if (group != m_codeSplitState->active) {
			// Shows the group's tab in front, the one just chosen.
			setActiveCodeGroup(group);
		} else if (index != m_codeTab) {
			activateCodeTab(index);
		}
	});
	connect(bar, &QTabBar::tabMoved, this, [this, group](int from, int to) {
		if (!m_codeSplitState) {
			return;
		}
		QVector<CodeSplitState::View>& tabs = m_codeSplitState->groups[static_cast<size_t>(group)].tabs;
		if (from < 0 || to < 0 || from >= tabs.size() || to >= tabs.size()) {
			return;
		}
		tabs.move(from, to);
		scheduleCodeSessionViews();
	});
	connect(bar, &QTabBar::customContextMenuRequested, this, [this, group](const QPoint& position) {
		// The menu acts on the tab clicked, in its own group.
		setActiveCodeGroup(group);
		showCodeTabMenu(position);
	});
}

void ApplicationShell::ensureCodeSecondGroup()
{
	if (!m_codeSplitState || m_codeSplitState->groups[1].editor || !m_codeSplitState->splitter) {
		return;
	}
	CodeSplitState& state = *m_codeSplitState;
	CodeSplitState::Group& second = state.groups[1];
	StudioCodeEditor* first = state.groups[0].editor;

	auto* editor = new StudioCodeEditor;
	editor->setObjectName(QStringLiteral("codeSplitEditor"));
	editor->setAccessibleName(tr("Code editor, second group"));
	editor->setAccessibleDescription(tr("Edits project scripts, configs, shaders, and QuakeC with syntax highlighting and compiler diagnostics."));
	editor->setLineWrapMode(QPlainTextEdit::NoWrap);
	editor->setBaseFont(studioMonospaceFont());
	editor->setZoomPercent(first ? first->zoomPercent() : m_settings.codeZoomPercent());
	editor->setContextMenuPolicy(Qt::CustomContextMenu);
	editor->setMinimumHeight(200);
	editor->setPlaceholderText(tr("Choose a file under Project files to edit it here."));
	editor->setDocument(m_codeEmptyDocument);
	editor->setReadOnly(true);
	second.editor = editor;
	auto* findBar = new CodeFindBar(editor);
	findBar->setObjectName(QStringLiteral("codeSplitFindBar"));
	findBar->setOptions(m_settings.codeFindOptions());
	second.findBar = findBar;

	auto* pane = new QWidget;
	pane->setObjectName(QStringLiteral("codeSecondGroup"));
	auto* layout = new QVBoxLayout(pane);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	layout->addWidget(findBar);
	layout->addWidget(editor, 1);
	second.pane = pane;
	auto* bar = new QTabBar;
	second.tabBar = bar;
	second.accent = new CodeGroupAccent(state.row);
	state.splitter->addWidget(pane);
	if (QSplitterHandle* handle = state.splitter->handle(1)) {
		handle->setAccessibleName(tr("Editor group divider"));
		handle->setAccessibleDescription(tr("Drag to share the width between the two editor groups."));
	}
	if (auto* row = static_cast<CodeTabRow*>(state.row.data())) {
		row->setGroup(1, bar, pane, second.accent);
	}
	wireCodeGroupTabBar(1);
	pane->installEventFilter(state.hook);
	editor->viewport()->installEventFilter(state.hook);
	wireCodeSecondEditor();
	guardCodeEditorCallbacks();
	// The view toggles reach both groups' editors; the shell's handler has
	// changed the setting by the time the queued call reads it.
	for (const QString& id : {QStringLiteral("code.stickyHeaders"), QStringLiteral("code.wordWrap"), QStringLiteral("code.showWhitespace"),
			 QStringLiteral("code.autoClosePairs")}) {
		if (QAction* action = m_commands ? m_commands->action(id) : nullptr) {
			connect(action, &QAction::toggled, this, [this]() {
				QTimer::singleShot(0, this, [this]() {
					applyCodeViewSettings();
				});
			});
		}
	}
	applyCodeViewSettings();
	// Keyboard order: the first group's editor, then the second's tabs and editor.
	if (first) {
		QWidget::setTabOrder(first, bar);
		QWidget::setTabOrder(bar, editor);
	}
	pane->hide();
	bar->hide();
}

void ApplicationShell::wireCodeSecondEditor()
{
	if (!m_codeSplitState) {
		return;
	}
	StudioCodeEditor* editor = m_codeSplitState->groups[1].editor;
	CodeFindBar* findBar = m_codeSplitState->groups[1].findBar;
	if (!editor || !findBar) {
		return;
	}
	connect(editor, &QWidget::customContextMenuRequested, this, [this, editor](const QPoint& position) {
		showCodeEditorMenu(editor, position);
	});
	// What the first editor's own connections do for it (the outline, the
	// caret readout, parameter hints and Quick Info), for this one while it is
	// the active editor.
	connect(editor, &QPlainTextEdit::textChanged, this, [this, editor]() {
		if (editor != m_codeEditor) {
			return;
		}
		if (m_codeOutlineTimer) {
			m_codeOutlineTimer->start();
		}
		codeSignatureContextChanged();
	});
	connect(editor, &QPlainTextEdit::cursorPositionChanged, this, [this, editor]() {
		if (editor != m_codeEditor) {
			return;
		}
		refreshCodeCaretReadout();
		followCodeOutline();
		if (m_codeQuickInfoRequest >= 0) {
			retireCodeQuickInfo(tr("The caret moved. Request Quick Info again."), m_codeQuickInfoPersistent);
		}
		codeSignatureContextChanged();
	});
	connect(editor, &QPlainTextEdit::selectionChanged, this, [this, editor]() {
		if (editor == m_codeEditor) {
			refreshCodeCaretReadout();
		}
	});
	// The match count reads the document from its start: it follows a moment
	// after the last key, as the first group's does.
	auto* countTimer = new QTimer(findBar);
	countTimer->setSingleShot(true);
	countTimer->setInterval(200);
	connect(countTimer, &QTimer::timeout, findBar, [findBar]() {
		if (findBar->isVisible()) {
			findBar->refreshCount();
		}
	});
	connect(editor, &QPlainTextEdit::textChanged, countTimer, [findBar, countTimer]() {
		if (findBar->isVisible()) {
			countTimer->start();
		}
	});
	// The find options are one setting, the same in both groups' bars.
	CodeFindBar* firstBar = m_codeSplitState->groups[0].findBar;
	findBar->optionsChanged = [this, firstBar](int options) {
		m_settings.setCodeFindOptions(options);
		if (firstBar && firstBar->options() != options) {
			firstBar->setOptions(options);
		}
	};
	if (firstBar) {
		const auto saved = firstBar->optionsChanged;
		firstBar->optionsChanged = [saved, findBar](int options) {
			if (saved) {
				saved(options);
			}
			if (findBar->options() != options) {
				findBar->setOptions(options);
			}
		};
	}
}

void ApplicationShell::guardCodeEditorCallbacks()
{
	if (!m_codeSplitState || m_codeSplitState->guarded) {
		return;
	}
	StudioCodeEditor* first = m_codeSplitState->groups[0].editor;
	StudioCodeEditor* second = m_codeSplitState->groups[1].editor;
	if (!first || !second) {
		return;
	}
	m_codeSplitState->guarded = true;
	// What each part of the Code page gave the first editor. Every one reads
	// the active editor, so a view that is not active either becomes active
	// first (a click asks for a definition) or asks for nothing (a hover).
	const auto snippetChanged = first->snippetChanged;
	const auto problemAt = first->problemAt;
	const auto zoomChanged = first->zoomChanged;
	const auto definitionRequested = first->definitionRequested;
	const auto quickInfoRequested = first->quickInfoRequested;
	const auto quickInfoDismissed = first->quickInfoDismissed;
	const auto completionsFor = first->completionsFor;
	const auto languageCompletionsRequested = first->languageCompletionsRequested;
	const auto languageCompletionTrigger = first->languageCompletionTrigger;
	const auto languageCompletionCancelled = first->languageCompletionCancelled;
	const auto signatureHelpTyped = first->signatureHelpTyped;
	const auto signatureHelpDismissed = first->signatureHelpDismissed;
	const auto foldChanged = first->foldChanged;
	for (StudioCodeEditor* view : {first, second}) {
		const auto activate = [this, view]() {
			if (const int group = codeGroupOf(view); group >= 0 && group != activeCodeGroup()) {
				setActiveCodeGroup(group);
			}
		};
		view->snippetChanged = snippetChanged;
		view->problemAt = [this, view, problemAt](int offset) {
			return problemAt && view == m_codeEditor ? problemAt(offset) : QString();
		};
		// One zoom level for both groups: views of one file share its layout,
		// and so its font.
		view->zoomChanged = [this, view, zoomChanged](int percent) {
			if (!m_codeSplitState || m_codeSplitState->zooming) {
				return;
			}
			{
				const QScopedValueRollback<bool> zooming(m_codeSplitState->zooming, true);
				for (StudioCodeEditor* other : codeEditorViews()) {
					if (other != view) {
						other->setZoomPercent(percent);
					}
				}
			}
			if (zoomChanged) {
				zoomChanged(percent);
			}
		};
		view->definitionRequested = [this, view, activate, definitionRequested]() {
			activate();
			if (definitionRequested && view == m_codeEditor) {
				definitionRequested();
			}
		};
		view->quickInfoRequested = [this, view, quickInfoRequested](int offset, const QPoint& globalPosition) {
			return quickInfoRequested && view == m_codeEditor && quickInfoRequested(offset, globalPosition);
		};
		view->quickInfoDismissed = [this, view, quickInfoDismissed]() {
			if (quickInfoDismissed && view == m_codeEditor) {
				quickInfoDismissed();
			}
		};
		view->completionsFor = [this, view, activate, completionsFor](const QString& prefix) {
			activate();
			return completionsFor && view == m_codeEditor ? completionsFor(prefix) : QStringList();
		};
		view->languageCompletionsRequested = [this, view, languageCompletionsRequested](int triggerKind, const QString& trigger) {
			return languageCompletionsRequested && view == m_codeEditor && languageCompletionsRequested(triggerKind, trigger);
		};
		view->languageCompletionTrigger = [this, view, languageCompletionTrigger](const QString& trigger) {
			return languageCompletionTrigger && view == m_codeEditor && languageCompletionTrigger(trigger);
		};
		// A request the view started is cancelled even once the other is active.
		view->languageCompletionCancelled = languageCompletionCancelled;
		view->signatureHelpTyped = [this, view, signatureHelpTyped](const QString& text) {
			if (signatureHelpTyped && view == m_codeEditor) {
				signatureHelpTyped(text);
			}
		};
		view->signatureHelpDismissed = [this, view, signatureHelpDismissed]() {
			return signatureHelpDismissed && view == m_codeEditor && signatureHelpDismissed();
		};
		view->foldChanged = foldChanged;
	}
}

void ApplicationShell::retireCodeSplitCallbacks()
{
	if (!m_codeSplitState) {
		return;
	}
	if (auto* hook = static_cast<CodeSplitEventHook*>(m_codeSplitState->hook.data())) {
		hook->retire();
	}
	for (CodeSplitState::Group& group : m_codeSplitState->groups) {
		if (StudioCodeEditor* editor = group.editor) {
			editor->dismissCompletions();
			editor->snippetChanged = {};
			editor->problemAt = {};
			editor->zoomChanged = {};
			editor->definitionRequested = {};
			editor->quickInfoRequested = {};
			editor->quickInfoDismissed = {};
			editor->completionsFor = {};
			editor->languageCompletionsRequested = {};
			editor->languageCompletionTrigger = {};
			editor->languageCompletionCancelled = {};
			editor->signatureHelpTyped = {};
			editor->signatureHelpDismissed = {};
			editor->foldChanged = {};
		}
		if (group.findBar) {
			group.findBar->optionsChanged = {};
		}
	}
}

// ---------------------------------------------------------------------------
// Groups and their tabs
// ---------------------------------------------------------------------------

bool ApplicationShell::codeEditorSplit() const
{
	return m_codeSplitState && m_codeSplitState->split;
}

int ApplicationShell::activeCodeGroup() const
{
	return m_codeSplitState ? m_codeSplitState->active : 0;
}

QTabBar* ApplicationShell::codeGroupTabBar(int group) const
{
	if (!m_codeSplitState) {
		return group == 0 ? m_codeTabBar : nullptr;
	}
	return group == 0 || group == 1 ? m_codeSplitState->groups[static_cast<size_t>(group)].tabBar.data() : nullptr;
}

int ApplicationShell::codeGroupOf(const QWidget* widget) const
{
	if (!m_codeSplitState || !widget) {
		return -1;
	}
	for (int group = 0; group < 2; ++group) {
		const CodeSplitState::Group& candidate = m_codeSplitState->groups[static_cast<size_t>(group)];
		for (const QWidget* part : {static_cast<const QWidget*>(candidate.pane.data()), static_cast<const QWidget*>(candidate.tabBar.data())}) {
			if (part && (part == widget || part->isAncestorOf(widget))) {
				return group;
			}
		}
	}
	return -1;
}

int ApplicationShell::codeGroupTabOf(int group, const QTextDocument* document) const
{
	if (!m_codeSplitState || !document || group < 0 || group > 1) {
		return -1;
	}
	const QVector<CodeSplitState::View>& tabs = m_codeSplitState->groups[static_cast<size_t>(group)].tabs;
	for (int barIndex = 0; barIndex < tabs.size(); ++barIndex) {
		if (tabs.at(barIndex).document == document) {
			return barIndex;
		}
	}
	return -1;
}

int ApplicationShell::codeTabAt(int group, int barIndex) const
{
	if (!m_codeSplitState || group < 0 || group > 1) {
		return -1;
	}
	const QVector<CodeSplitState::View>& tabs = m_codeSplitState->groups[static_cast<size_t>(group)].tabs;
	return barIndex >= 0 && barIndex < tabs.size() ? codeTabIndexOf(tabs.at(barIndex).document.data()) : -1;
}

QVector<StudioCodeEditor*> ApplicationShell::codeEditorViews() const
{
	QVector<StudioCodeEditor*> editors;
	if (m_codeEditor) {
		editors << m_codeEditor;
	}
	if (m_codeSplitState) {
		for (const CodeSplitState::Group& group : m_codeSplitState->groups) {
			if (group.editor && group.editor.data() != m_codeEditor) {
				editors << group.editor.data();
			}
		}
	}
	return editors;
}

int ApplicationShell::addCodeGroupTab(int group, QTextDocument* document, int after)
{
	if (!m_codeSplitState || !document || group < 0 || group > 1) {
		return -1;
	}
	if (const int existing = codeGroupTabOf(group, document); existing >= 0) {
		return existing;
	}
	CodeSplitState::Group& candidate = m_codeSplitState->groups[static_cast<size_t>(group)];
	if (!candidate.tabBar) {
		return -1;
	}
	const int at = after >= 0 && after < candidate.tabs.size() ? after + 1 : static_cast<int>(candidate.tabs.size());
	CodeSplitState::View view;
	view.document = document;
	view.cursor = QTextCursor(document);
	candidate.tabs.insert(at, view);
	{
		const QScopedValueRollback<bool> syncing(m_codeSplitState->syncingBars, true);
		const QSignalBlocker blocker(candidate.tabBar);
		const int added = candidate.tabBar->insertTab(at, QString());
		auto* close = new QToolButton;
		close->setObjectName(QStringLiteral("codeTabClose"));
		close->setIcon(studioIcon(QStringLiteral("close"), StudioIconTone::Muted));
		close->setIconSize(QSize(12, 12));
		close->setAutoRaise(true);
		// The tab, Ctrl+F4, and the tab's menu close it from the keyboard.
		close->setFocusPolicy(Qt::NoFocus);
		connect(close, &QToolButton::clicked, this, [this, close]() {
			for (int owner = 0; owner < 2; ++owner) {
				QTabBar* bar = codeGroupTabBar(owner);
				for (int tab = 0; bar && tab < bar->count(); ++tab) {
					if (bar->tabButton(tab, QTabBar::RightSide) == close) {
						closeCodeGroupTab(owner, tab);
						return;
					}
				}
			}
		});
		candidate.tabBar->setTabButton(added, QTabBar::RightSide, close);
	}
	refreshCodeGroups();
	return at;
}

bool ApplicationShell::takeCodeGroupTab(int group, int barIndex)
{
	if (!m_codeSplitState || group < 0 || group > 1) {
		return false;
	}
	CodeSplitState::Group& candidate = m_codeSplitState->groups[static_cast<size_t>(group)];
	if (!candidate.tabBar || barIndex < 0 || barIndex >= candidate.tabs.size()) {
		return false;
	}
	const bool current = candidate.tabBar->currentIndex() == barIndex;
	candidate.tabs.removeAt(barIndex);
	const QScopedValueRollback<bool> syncing(m_codeSplitState->syncingBars, true);
	const QSignalBlocker blocker(candidate.tabBar);
	// The bar deletes the tab's close button.
	candidate.tabBar->removeTab(barIndex);
	return current;
}

void ApplicationShell::removeCodeGroupTab(int group, int barIndex)
{
	if (!m_codeSplitState || group < 0 || group > 1) {
		return;
	}
	CodeSplitState& state = *m_codeSplitState;
	CodeSplitState::Group& candidate = state.groups[static_cast<size_t>(group)];
	if (barIndex < 0 || barIndex >= candidate.tabs.size()) {
		return;
	}
	const bool wasCurrent = takeCodeGroupTab(group, barIndex);
	if (candidate.tabs.isEmpty()) {
		// A group left with no tab closes; the first group never goes, so an
		// empty first group takes the second's tabs.
		if (state.split) {
			if (group == 1 && state.active == 0) {
				hideCodeSecondGroup();
			} else {
				joinCodeGroups();
			}
		}
		return;
	}
	if (wasCurrent) {
		const int next = std::min(barIndex, static_cast<int>(candidate.tabs.size()) - 1);
		if (group == state.active) {
			{
				const QScopedValueRollback<bool> syncing(state.syncingBars, true);
				const QSignalBlocker blocker(candidate.tabBar);
				candidate.tabBar->setCurrentIndex(next);
			}
			activateCodeTab(codeTabAt(group, next));
		} else {
			showInactiveCodeGroupTab(group, next);
		}
	}
	refreshCodeGroups();
}

void ApplicationShell::showInactiveCodeGroupTab(int group, int barIndex)
{
	if (!m_codeSplitState || group < 0 || group > 1 || group == m_codeSplitState->active) {
		return;
	}
	CodeSplitState::Group& candidate = m_codeSplitState->groups[static_cast<size_t>(group)];
	StudioCodeEditor* editor = candidate.editor;
	if (!editor || barIndex < 0 || barIndex >= candidate.tabs.size()) {
		return;
	}
	CodeSplitState::View& view = candidate.tabs[barIndex];
	const int index = codeTabIndexOf(view.document.data());
	if (index < 0) {
		return;
	}
	QTextDocument* previous = editor->document();
	if (previous != view.document) {
		// The view being left is kept with its tab.
		if (const int left = codeGroupTabOf(group, previous); left >= 0) {
			CodeSplitState::View& kept = candidate.tabs[left];
			kept.cursor = editor->textCursor();
			kept.scroll = editor->verticalScrollBar()->value();
			kept.horizontalScroll = editor->horizontalScrollBar()->value();
		}
		view.document->setDefaultFont(editor->font());
		editor->setDocument(view.document);
		editor->setTabStopDistance(QFontMetricsF(editor->font()).horizontalAdvance(QLatin1Char(' ')) * 4.0);
	}
	const CodeTab& tab = m_codeTabs.at(index);
	editor->setReadOnly(!tab.source.editable() || (tab.packageCopy && !codeTabStagesIntoPackage(index)));
	editor->setPlaceholderText({});
	if (!view.cursor.isNull() && view.cursor.document() == view.document) {
		editor->setTextCursor(view.cursor);
	}
	editor->verticalScrollBar()->setValue(view.scroll);
	editor->horizontalScrollBar()->setValue(view.horizontalScroll);
	tab.highlighter->showIn(editor);
	if (previous != view.document) {
		followCodeHighlighter(previous);
	}
	const QScopedValueRollback<bool> syncing(m_codeSplitState->syncingBars, true);
	const QSignalBlocker blocker(candidate.tabBar);
	candidate.tabBar->setCurrentIndex(barIndex);
}

bool ApplicationShell::closeCodeGroupTab(int group, int barIndex)
{
	if (!m_codeSplitState || group < 0 || group > 1) {
		return false;
	}
	CodeSplitState& state = *m_codeSplitState;
	const CodeSplitState::Group& candidate = state.groups[static_cast<size_t>(group)];
	if (barIndex < 0 || barIndex >= candidate.tabs.size()) {
		return false;
	}
	QTextDocument* document = candidate.tabs.at(barIndex).document;
	const int index = codeTabIndexOf(document);
	if (index < 0) {
		removeCodeGroupTab(group, barIndex);
		return true;
	}
	if (!state.split || codeGroupTabOf(1 - group, document) < 0) {
		// Its last view: the file closes, asking first about unsaved edits.
		if (group != state.active) {
			setActiveCodeGroup(group);
		}
		return closeCodeTab(index);
	}
	// The other group still shows it, with its text, undo history and unsaved
	// edits, so nothing is asked.
	const QString name = codeTabName(index);
	removeCodeGroupTab(group, barIndex);
	refreshCodeTabLabels();
	scheduleCodeSessionViews();
	statusBar()->showMessage(tr("Closed one view of %1; the other group still shows it.").arg(name), 3000);
	return true;
}

void ApplicationShell::closeCodeGroupTabs(int group, const QVector<const QTextDocument*>& documents)
{
	if (documents.isEmpty()) {
		return;
	}
	// Only the files no other group shows close, so only they are asked about.
	QVector<const QTextDocument*> closing;
	for (const QTextDocument* document : documents) {
		if (!codeEditorSplit() || codeGroupTabOf(1 - group, document) < 0) {
			closing << document;
		}
	}
	if (!confirmCodeTabsHandled(tr("Save before closing?"), closing)) {
		return;
	}
	const QScopedValueRollback<bool> confirmed(m_codeTabsCloseConfirmed, true);
	for (auto it = documents.crbegin(); it != documents.crend(); ++it) {
		if (group == 1 && !codeEditorSplit()) {
			break;
		}
		if (const int at = codeGroupTabOf(group, *it); at >= 0) {
			closeCodeGroupTab(group, at);
		}
	}
}

void ApplicationShell::dropCodeDocumentFromOtherGroup(const QTextDocument* document)
{
	if (!codeEditorSplit()) {
		return;
	}
	const int other = 1 - activeCodeGroup();
	if (const int at = codeGroupTabOf(other, document); at >= 0) {
		removeCodeGroupTab(other, at);
	}
}

void ApplicationShell::setActiveCodeGroup(int group, bool focus)
{
	if (!m_codeSplitState || group < 0 || group > 1) {
		return;
	}
	CodeSplitState& state = *m_codeSplitState;
	CodeSplitState::Group& to = state.groups[static_cast<size_t>(group)];
	if ((group == 1 && !state.split) || !to.editor) {
		return;
	}
	if (group != state.active) {
		const QScopedValueRollback<bool> changing(state.changing, true);
		CodeSplitState::Group& from = state.groups[static_cast<size_t>(state.active)];
		// Hints and lists belong to the editor being left.
		if (m_codeEditor) {
			m_codeEditor->dismissCompletions();
		}
		retireCodeSignatureHelp();
		// The group being left keeps its views with its tabs...
		if (hasCodeDocument()) {
			storeCodeTabView(m_codeTab);
		}
		for (CodeSplitState::View& view : from.tabs) {
			const int index = codeTabIndexOf(view.document.data());
			if (index < 0) {
				continue;
			}
			const CodeTab& tab = m_codeTabs.at(index);
			view.cursor = codeViewCursor(tab.document, tab.anchor, tab.position);
			view.scroll = tab.scroll;
			view.horizontalScroll = tab.horizontalScroll;
		}
		// ...and the arriving group's become the files' views: the tab it shows
		// as its editor has it, the others as they were kept.
		for (const CodeSplitState::View& view : std::as_const(to.tabs)) {
			const int index = codeTabIndexOf(view.document.data());
			if (index < 0) {
				continue;
			}
			CodeTab& tab = m_codeTabs[index];
			const bool shown = to.editor->document() == view.document;
			const QTextCursor cursor = shown ? to.editor->textCursor() : view.cursor;
			if (!cursor.isNull()) {
				tab.anchor = cursor.anchor();
				tab.position = cursor.position();
			}
			tab.scroll = shown ? to.editor->verticalScrollBar()->value() : view.scroll;
			tab.horizontalScroll = shown ? to.editor->horizontalScrollBar()->value() : view.horizontalScroll;
		}
		state.active = group;
		m_codeEditor = to.editor;
		m_codeTabBar = to.tabBar;
		m_codeFindBar = to.findBar;
		// One set of find options for both groups' bars.
		if (m_codeFindBar && m_codeFindBar->options() != m_settings.codeFindOptions()) {
			m_codeFindBar->setOptions(m_settings.codeFindOptions());
		}
		const int index = codeTabAt(group, to.tabBar ? to.tabBar->currentIndex() : -1);
		m_codeTab = -1;
		if (index >= 0) {
			// Showing a group is not a move to come back to.
			const QScopedValueRollback<bool> quiet(m_restoringPlace, true);
			activateCodeTab(index);
		} else {
			// A group with no tab yet (while a session comes back).
			m_codeHighlighter = m_codeEmptyHighlighter;
			m_codeFilePath.clear();
			m_codeDirty = false;
			m_codeFileIsPackageCopy = false;
			if (m_codeStatus) {
				m_codeStatus->setText(tr("No file open."));
				m_codeStatus->setToolTip(QString());
			}
			refreshCodeCaretReadout();
			refreshCodeLanguageReadout();
			followCodeFileInTree(QString());
			refreshCodeDiagnostics();
			refreshCommandEnablement();
		}
		refreshCodeZoomReadout();
		if (m_codeEditor->snippetChanged) {
			m_codeEditor->snippetChanged();
		}
		scheduleCodeSessionViews();
	}
	refreshCodeGroups();
	refreshCodeTabCommands();
	// Keys typed go to the active group: focus held in the other group's
	// editor or find bar (a click on this group's tabs, a question about one
	// of its files) comes over with it, as it does with `focus`.
	const int focusedGroup = codeGroupOf(QApplication::focusWidget());
	if ((focus || (focusedGroup >= 0 && focusedGroup != group)) && m_codeEditor) {
		const QScopedValueRollback<bool> changing(state.changing, true);
		m_codeEditor->setFocus(Qt::OtherFocusReason);
	}
}

void ApplicationShell::revealCodeTab(int index)
{
	if (index < 0 || index >= m_codeTabs.size()) {
		return;
	}
	const QTextDocument* document = m_codeTabs.at(index).document;
	if (codeEditorSplit() && codeGroupTabOf(activeCodeGroup(), document) < 0) {
		const int other = 1 - activeCodeGroup();
		if (const int at = codeGroupTabOf(other, document); at >= 0) {
			// Shown only in the other group: it comes forward there.
			QTabBar* bar = codeGroupTabBar(other);
			{
				const QScopedValueRollback<bool> syncing(m_codeSplitState->syncingBars, true);
				const QSignalBlocker blocker(bar);
				bar->setCurrentIndex(at);
			}
			setActiveCodeGroup(other);
			return;
		}
	}
	activateCodeTab(index);
}

StudioSession::CodeView ApplicationShell::codeGroupView(int group, int barIndex) const
{
	StudioSession::CodeView view;
	view.group = group;
	if (!m_codeSplitState || group < 0 || group > 1) {
		return view;
	}
	const CodeSplitState::Group& candidate = m_codeSplitState->groups[static_cast<size_t>(group)];
	if (barIndex < 0 || barIndex >= candidate.tabs.size()) {
		return view;
	}
	const CodeSplitState::View& stored = candidate.tabs.at(barIndex);
	const int index = codeTabIndexOf(stored.document.data());
	if (index < 0) {
		return view;
	}
	const CodeTab& tab = m_codeTabs.at(index);
	view.path = tab.path;
	view.language = tab.languageOverride;
	const StudioCodeEditor* editor = candidate.editor;
	if (editor && editor->document() == tab.document) {
		// The tab in front: where its editor has it now.
		const QTextCursor cursor = editor->textCursor();
		view.anchor = cursor.anchor();
		view.position = cursor.position();
		view.scroll = editor->verticalScrollBar()->value();
		view.horizontalScroll = editor->horizontalScrollBar()->value();
	} else if (group == m_codeSplitState->active) {
		view.anchor = tab.anchor;
		view.position = tab.position;
		view.scroll = tab.scroll;
		view.horizontalScroll = tab.horizontalScroll;
	} else {
		view.anchor = stored.cursor.isNull() ? 0 : stored.cursor.anchor();
		view.position = stored.cursor.isNull() ? 0 : stored.cursor.position();
		view.scroll = stored.scroll;
		view.horizontalScroll = stored.horizontalScroll;
	}
	return view;
}

void ApplicationShell::setCodeGroupView(int group, int barIndex, const StudioSession::CodeView& view)
{
	if (!m_codeSplitState || group < 0 || group > 1) {
		return;
	}
	CodeSplitState::Group& candidate = m_codeSplitState->groups[static_cast<size_t>(group)];
	if (barIndex < 0 || barIndex >= candidate.tabs.size()) {
		return;
	}
	CodeSplitState::View& stored = candidate.tabs[barIndex];
	const int index = codeTabIndexOf(stored.document.data());
	if (index < 0) {
		return;
	}
	CodeTab& tab = m_codeTabs[index];
	const QTextCursor cursor = codeViewCursor(tab.document, view.anchor, view.position);
	if (group == m_codeSplitState->active) {
		tab.anchor = cursor.anchor();
		tab.position = cursor.position();
		tab.scroll = view.scroll;
		tab.horizontalScroll = view.horizontalScroll;
	} else {
		stored.cursor = cursor;
		stored.scroll = view.scroll;
		stored.horizontalScroll = view.horizontalScroll;
	}
	if (StudioCodeEditor* editor = candidate.editor; editor && editor->document() == tab.document) {
		editor->setTextCursor(cursor);
		editor->verticalScrollBar()->setValue(view.scroll);
		editor->horizontalScrollBar()->setValue(view.horizontalScroll);
	}
}

std::function<void()> ApplicationShell::keepOtherCodeGroupView(QTextDocument* document)
{
	if (!codeEditorSplit() || !document) {
		return [] {};
	}
	const int other = 1 - activeCodeGroup();
	const int barIndex = codeGroupTabOf(other, document);
	if (barIndex < 0) {
		return [] {};
	}
	// As numbers: replacing the text collapses every cursor in it.
	const StudioSession::CodeView view = codeGroupView(other, barIndex);
	return [this, other, view, kept = QPointer<QTextDocument>(document)]() {
		if (!kept || !codeEditorSplit() || other == activeCodeGroup()) {
			return;
		}
		if (const int at = codeGroupTabOf(other, kept.data()); at >= 0) {
			setCodeGroupView(other, at, view);
		}
	};
}

void ApplicationShell::followCodeHighlighter(QTextDocument* document)
{
	if (!document || document == m_codeEmptyDocument) {
		return;
	}
	const int index = codeTabIndexOf(document);
	if (index < 0) {
		return;
	}
	for (StudioCodeEditor* editor : codeEditorViews()) {
		if (editor->document() == document) {
			m_codeTabs.at(index).highlighter->showIn(editor);
			return;
		}
	}
}

void ApplicationShell::refreshCodeGroups()
{
	if (!m_codeSplitState) {
		return;
	}
	CodeSplitState& state = *m_codeSplitState;
	bool anyTabs = false;
	// Only a change of what shows lays the row out again (the recovery timer
	// relabels the tabs, and so comes here, every few seconds).
	bool changed = false;
	for (int group = 0; group < 2; ++group) {
		CodeSplitState::Group& candidate = state.groups[static_cast<size_t>(group)];
		if (!candidate.tabBar) {
			continue;
		}
		const bool shown = group == 0 || state.split;
		if (candidate.pane && candidate.pane->isHidden() == shown) {
			candidate.pane->setVisible(shown);
			changed = true;
		}
		const bool tabs = shown && !candidate.tabs.isEmpty();
		anyTabs = anyTabs || tabs;
		if (candidate.tabBar->isHidden() == tabs) {
			candidate.tabBar->setVisible(tabs);
			changed = true;
		}
		const bool marked = state.split && group == state.active;
		if (candidate.accent && candidate.accent->isHidden() == marked) {
			candidate.accent->setVisible(marked);
			changed = true;
		}
		QString description;
		if (!state.split) {
			description = tr("One tab per open file; a dot marks unsaved changes. Ctrl+Page Down and Ctrl+Page Up move between them, and Ctrl+F4 closes one.");
		} else if (marked) {
			description = group == 0
				? tr("The first editor group's open files. It is the active group, which commands act on. A dot marks unsaved changes; Ctrl+Page Down and Ctrl+Page Up move between the tabs, Ctrl+F4 closes one, and F6 goes to the other group.")
				: tr("The second editor group's open files. It is the active group, which commands act on. A dot marks unsaved changes; Ctrl+Page Down and Ctrl+Page Up move between the tabs, Ctrl+F4 closes one, and F6 goes to the other group.");
		} else {
			description = group == 0 ? tr("The first editor group's open files. F6 or a click makes it the active group.")
									 : tr("The second editor group's open files. F6 or a click makes it the active group.");
		}
		if (candidate.tabBar->accessibleDescription() != description) {
			candidate.tabBar->setAccessibleDescription(description);
		}
		// The other group's editor is read-only as its file is.
		if (group != state.active && candidate.editor) {
			const int index = codeTabIndexOf(candidate.editor->document());
			const bool readOnly = index < 0 || !m_codeTabs.at(index).source.editable()
				|| (m_codeTabs.at(index).packageCopy && !codeTabStagesIntoPackage(index));
			if (candidate.editor->isReadOnly() != readOnly) {
				candidate.editor->setReadOnly(readOnly);
			}
		}
	}
	if (auto* row = static_cast<CodeTabRow*>(state.row.data()); row && changed) {
		if (row->isHidden() == anyTabs) {
			row->setVisible(anyTabs);
		}
		row->updateGeometry();
		row->place();
	}
}

// ---------------------------------------------------------------------------
// The group commands
// ---------------------------------------------------------------------------

void ApplicationShell::registerCodeSplitCommands()
{
	const auto add = [this](const QString& commandId, const QString& label, const QString& statusTip, const QString& iconName,
						 std::function<void()> handler) {
		StudioCommandRegistration registration;
		registration.commandId = commandId;
		registration.group = StudioCommandGroup::View;
		registration.menuSection = tr("Editor Groups");
		registration.label = label;
		registration.statusTip = statusTip;
		registration.iconName = iconName;
		registration.handler = std::move(handler);
		m_commands->registerCommand(registration);
	};
	add(QStringLiteral("code.splitRight"), tr("Split Editor &Right"),
		tr("Show the current file in a second editor group beside this one. Both views share its text, undo history and unsaved changes; each keeps its own caret and scroll."),
		trailingPanelGlyph(layoutDirection()), [this]() { splitCodeEditor(); });
	add(QStringLiteral("code.moveToOtherGroup"), tr("&Move to Other Group"),
		tr("Move the current file's tab into the other editor group, opening a second group beside this one if there is none."),
		QStringLiteral("move"), [this]() { moveCodeTabToOtherGroup(); });
	add(QStringLiteral("code.focusOtherGroup"), tr("&Focus Other Group"), tr("Move the keyboard focus to the other editor group, which commands then act on."),
		QStringLiteral("reveal"), [this]() { focusOtherCodeGroup(); });
	add(QStringLiteral("code.joinGroups"), tr("&Join Groups"),
		tr("Go back to one editor group: the second group's tabs join the first's, and no file is closed."), QStringLiteral("merge"),
		[this]() { joinCodeGroups(); });
	refreshCodeTabCommands();
}

void ApplicationShell::splitCodeEditor()
{
	if (!m_codeSplitState || !hasCodeDocument()) {
		statusBar()->showMessage(tr("Open a file in the code editor first."));
		return;
	}
	CodeSplitState& state = *m_codeSplitState;
	QTextDocument* document = m_codeTabs.at(m_codeTab).document;
	const QString name = codeTabName(m_codeTab);
	storeCodeTabView(m_codeTab);
	const StudioSession::CodeView here = codeGroupView(state.active, codeGroupTabOf(state.active, document));
	ensureCodeSecondGroup();
	if (!state.groups[1].editor) {
		return;
	}
	{
		const QScopedValueRollback<bool> changing(state.changing, true);
		if (!state.split) {
			state.split = true;
			refreshCodeGroups();
			const int width = std::max(2, state.splitter->width());
			state.splitter->setSizes({width / 2, width - width / 2});
		}
		const int target = 1 - state.active;
		CodeSplitState::Group& other = state.groups[static_cast<size_t>(target)];
		int barIndex = codeGroupTabOf(target, document);
		if (barIndex < 0) {
			// The new view opens where this one is.
			barIndex = addCodeGroupTab(target, document, other.tabBar->currentIndex());
			setCodeGroupView(target, barIndex, here);
		}
		const QScopedValueRollback<bool> syncing(state.syncingBars, true);
		const QSignalBlocker blocker(other.tabBar);
		other.tabBar->setCurrentIndex(barIndex);
	}
	setActiveCodeGroup(1 - state.active, true);
	refreshCodeTabLabels();
	statusBar()->showMessage(state.active == 1 ? tr("%1 is open in both groups; the second group is active.").arg(name)
												: tr("%1 is open in both groups; the first group is active.").arg(name),
		4000);
}

void ApplicationShell::moveCodeTabToOtherGroup()
{
	if (!m_codeSplitState || !hasCodeDocument()) {
		statusBar()->showMessage(tr("Open a file in the code editor first."));
		return;
	}
	CodeSplitState& state = *m_codeSplitState;
	const int from = state.active;
	QTextDocument* document = m_codeTabs.at(m_codeTab).document;
	const QString name = codeTabName(m_codeTab);
	if (!state.split && state.groups[static_cast<size_t>(from)].tabs.size() < 2) {
		statusBar()->showMessage(tr("%1 is the only open file. Split Editor Right shows it in a second group as well.").arg(name), 4000);
		return;
	}
	storeCodeTabView(m_codeTab);
	const StudioSession::CodeView here = codeGroupView(from, codeGroupTabOf(from, document));
	ensureCodeSecondGroup();
	if (!state.groups[1].editor) {
		return;
	}
	const int target = 1 - from;
	{
		const QScopedValueRollback<bool> changing(state.changing, true);
		if (!state.split) {
			state.split = true;
			refreshCodeGroups();
			const int width = std::max(2, state.splitter->width());
			state.splitter->setSizes({width / 2, width - width / 2});
		}
		CodeSplitState::Group& other = state.groups[static_cast<size_t>(target)];
		int barIndex = codeGroupTabOf(target, document);
		if (barIndex < 0) {
			barIndex = addCodeGroupTab(target, document, other.tabBar->currentIndex());
		}
		// The view moves with it, caret and scroll.
		setCodeGroupView(target, barIndex, here);
		const QScopedValueRollback<bool> syncing(state.syncingBars, true);
		const QSignalBlocker blocker(other.tabBar);
		other.tabBar->setCurrentIndex(barIndex);
	}
	setActiveCodeGroup(target, true);
	// The group it came from lets it go; a group left with no tab closes.
	if (const int left = codeGroupTabOf(from, document); left >= 0 && codeEditorSplit()) {
		removeCodeGroupTab(from, left);
	}
	refreshCodeTabLabels();
	scheduleCodeSessionViews();
	statusBar()->showMessage(codeEditorSplit() ? tr("Moved %1 to the other group.").arg(name)
											   : tr("Moved %1; its group had no other file, so the groups joined.").arg(name),
		4000);
}

void ApplicationShell::focusOtherCodeGroup()
{
	if (!codeEditorSplit()) {
		statusBar()->showMessage(tr("There is one editor group. Split Editor Right opens a second."), 4000);
		return;
	}
	setActiveCodeGroup(1 - activeCodeGroup(), true);
	const QString name = hasCodeDocument() ? codeTabName(m_codeTab) : QString();
	statusBar()->showMessage(activeCodeGroup() == 1 ? tr("Second group: %1.").arg(name) : tr("First group: %1.").arg(name), 3000);
}

void ApplicationShell::joinCodeGroups()
{
	if (!codeEditorSplit()) {
		statusBar()->showMessage(tr("There is one editor group already."), 3000);
		return;
	}
	CodeSplitState& state = *m_codeSplitState;
	CodeSplitState::Group& first = state.groups[0];
	CodeSplitState::Group& second = state.groups[1];
	const int active = state.active;
	const int other = 1 - active;
	const QScopedValueRollback<bool> changing(state.changing, true);
	// The file in front of the active group stays in front, where it was.
	const auto frontOf = [this, &state](int group) -> QTextDocument* {
		const QTabBar* bar = state.groups[static_cast<size_t>(group)].tabBar;
		const int index = bar ? codeTabAt(group, bar->currentIndex()) : -1;
		return index >= 0 ? m_codeTabs.at(index).document : nullptr;
	};
	QTextDocument* front = hasCodeDocument() ? m_codeTabs.at(m_codeTab).document : nullptr;
	if (!front) {
		front = frontOf(active);
	}
	if (!front) {
		front = frontOf(other);
	}
	const QWidget* focused = QApplication::focusWidget();
	const bool hadFocus = focused && codeGroupOf(focused) >= 0;
	if (hasCodeDocument()) {
		storeCodeTabView(m_codeTab);
	}
	// A file only the other group shows keeps the view it had there.
	for (int barIndex = 0; barIndex < state.groups[static_cast<size_t>(other)].tabs.size(); ++barIndex) {
		QTextDocument* document = state.groups[static_cast<size_t>(other)].tabs.at(barIndex).document;
		const int index = codeTabIndexOf(document);
		if (!document || index < 0 || codeGroupTabOf(active, document) >= 0) {
			continue;
		}
		const StudioSession::CodeView view = codeGroupView(other, barIndex);
		CodeTab& tab = m_codeTabs[index];
		tab.anchor = view.anchor;
		tab.position = view.position;
		tab.scroll = view.scroll;
		tab.horizontalScroll = view.horizontalScroll;
	}
	// The second group's tabs follow the first's.
	const QVector<CodeSplitState::View> moving = second.tabs;
	for (const CodeSplitState::View& view : moving) {
		if (view.document) {
			addCodeGroupTab(0, view.document);
		}
	}
	state.active = 0;
	m_codeEditor = first.editor;
	m_codeTabBar = first.tabBar;
	m_codeFindBar = first.findBar;
	m_codeTab = -1;
	if (m_codeFindBar && m_codeFindBar->options() != m_settings.codeFindOptions()) {
		m_codeFindBar->setOptions(m_settings.codeFindOptions());
	}
	hideCodeSecondGroup();
	if (const int index = codeTabIndexOf(front); index >= 0) {
		const QScopedValueRollback<bool> quiet(m_restoringPlace, true);
		activateCodeTab(index);
	} else if (const int index = codeTabAt(0, first.tabBar->currentIndex()); index >= 0) {
		const QScopedValueRollback<bool> quiet(m_restoringPlace, true);
		activateCodeTab(index);
	}
	if (hadFocus && m_codeEditor) {
		m_codeEditor->setFocus(Qt::OtherFocusReason);
	}
	refreshCodeZoomReadout();
	if (m_codeEditor && m_codeEditor->snippetChanged) {
		m_codeEditor->snippetChanged();
	}
	refreshCodeTabLabels();
	refreshCodeGroups();
	scheduleCodeSessionViews();
}

void ApplicationShell::hideCodeSecondGroup()
{
	if (!m_codeSplitState) {
		return;
	}
	CodeSplitState& state = *m_codeSplitState;
	CodeSplitState::Group& second = state.groups[1];
	const QScopedValueRollback<bool> changing(state.changing, true);
	const QWidget* focused = QApplication::focusWidget();
	const bool hadFocus = focused && second.pane && second.pane->isAncestorOf(focused);
	if (second.tabBar) {
		const QScopedValueRollback<bool> syncing(state.syncingBars, true);
		const QSignalBlocker blocker(second.tabBar);
		while (second.tabBar->count() > 0) {
			second.tabBar->removeTab(second.tabBar->count() - 1);
		}
	}
	second.tabs.clear();
	if (second.findBar) {
		second.findBar->hide();
	}
	if (StudioCodeEditor* editor = second.editor) {
		QTextDocument* previous = editor->document();
		editor->setDocument(m_codeEmptyDocument);
		editor->setReadOnly(true);
		editor->setPlaceholderText(tr("Choose a file under Project files to edit it here."));
		followCodeHighlighter(previous);
	}
	state.split = false;
	if (state.active == 1) {
		state.active = 0;
		m_codeEditor = state.groups[0].editor;
		m_codeTabBar = state.groups[0].tabBar;
		m_codeFindBar = state.groups[0].findBar;
	}
	refreshCodeGroups();
	refreshCodeTabCommands();
	if (hadFocus && m_codeEditor) {
		m_codeEditor->setFocus(Qt::OtherFocusReason);
	}
	scheduleCodeSessionViews();
}

// ---------------------------------------------------------------------------
// The editor's menu, settings and the session
// ---------------------------------------------------------------------------

void ApplicationShell::showCodeEditorMenu(StudioCodeEditor* editor, const QPoint& position)
{
	if (!editor) {
		return;
	}
	// A right-click acts in the group it was made in.
	if (const int group = codeGroupOf(editor); group >= 0 && group != activeCodeGroup()) {
		setActiveCodeGroup(group);
	}
	if (editor != m_codeEditor) {
		return;
	}
	// Without a selection the entries act on what was clicked, so the caret
	// goes there first.
	if (!m_codeEditor->textCursor().hasSelection()) {
		m_codeEditor->setTextCursor(m_codeEditor->cursorForPosition(position));
	}
	std::unique_ptr<QMenu> menu(m_codeEditor->createStandardContextMenu(position));
	menu->setObjectName(QStringLiteral("codeEditorMenu"));
	// Go to Definition, references, maps using a class, Materials, Levels.
	addCodeEditorMenuEntries(menu.get());
	menu->addSeparator();
	QAction* ask = menu->addAction(studioIcon(QStringLiteral("sparkle")),
		m_codeEditor->textCursor().hasSelection() ? tr("Ask Assistant About Selection") : tr("Ask Assistant About This File"));
	ask->setEnabled(hasCodeDocument());
	if (menu->exec(m_codeEditor->viewport()->mapToGlobal(position)) == ask) {
		askAssistantAboutCode();
	}
}

void ApplicationShell::applyCodeViewSettings()
{
	for (StudioCodeEditor* editor : codeEditorViews()) {
		if (editor->stickyHeadersEnabled() != m_settings.codeStickyHeaders()) {
			editor->setStickyHeadersEnabled(m_settings.codeStickyHeaders());
		}
		if (editor->autoClosePairs() != m_settings.codeAutoClosePairs()) {
			editor->setAutoClosePairs(m_settings.codeAutoClosePairs());
		}
		if (editor->wordWrap() != m_settings.codeWordWrap()) {
			editor->setWordWrap(m_settings.codeWordWrap());
		}
		if (editor->showWhitespace() != m_settings.codeShowWhitespace()) {
			editor->setShowWhitespace(m_settings.codeShowWhitespace());
		}
	}
}

int ApplicationShell::restoreCodeSplitSession(const StudioSession& session, int* failed)
{
	if (!m_codeSplitState || !session.codeSplit()) {
		return 0;
	}
	QVector<StudioSession::CodeView> views;
	for (const StudioSession::CodeView& view : session.codeViews) {
		// A file that is gone was counted when the first group came back.
		if (view.group == 1 && !view.path.isEmpty() && QFileInfo::exists(view.path)) {
			views << view;
		}
	}
	if (views.isEmpty()) {
		return 0;
	}
	CodeSplitState& state = *m_codeSplitState;
	const QScopedValueRollback<bool> quiet(m_restoringPlace, true);
	if (state.groups[0].tabs.isEmpty()) {
		// None of the first group's files came back: the second group's open
		// as the only group.
		int opened = 0;
		{
			const QScopedValueRollback<bool> quietly(m_addingCodeTabsQuietly, true);
			for (const StudioSession::CodeView& view : std::as_const(views)) {
				if (codeTabIndexOf(view.path) >= 0) {
					continue;
				}
				if (addCodeTab(view.path)) {
					++opened;
					applyCodeSessionView(codeTabIndexOf(view.path), view);
				} else if (failed) {
					++*failed;
				}
			}
		}
		const int front = codeTabIndexOf(session.currentSecondCodeFile);
		if (front >= 0) {
			activateCodeTab(front);
		} else if (!m_codeTabs.isEmpty()) {
			activateCodeTab(static_cast<int>(m_codeTabs.size()) - 1);
		}
		return opened;
	}
	ensureCodeSecondGroup();
	if (!state.groups[1].editor) {
		return 0;
	}
	if (!state.split) {
		state.split = true;
		refreshCodeGroups();
		const int width = std::max(2, state.splitter->width());
		state.splitter->setSizes({width / 2, width - width / 2});
	}
	// The second group is filled while it is the active one, so its files'
	// views are the ones set.
	setActiveCodeGroup(1);
	int opened = 0;
	for (const StudioSession::CodeView& view : std::as_const(views)) {
		if (const int index = codeTabIndexOf(view.path); index >= 0) {
			const int barIndex = addCodeGroupTab(1, m_codeTabs.at(index).document);
			setCodeGroupView(1, barIndex, view);
			continue;
		}
		const QScopedValueRollback<bool> quietly(m_addingCodeTabsQuietly, true);
		if (addCodeTab(view.path)) {
			++opened;
			applyCodeSessionView(codeTabIndexOf(view.path), view);
		} else if (failed) {
			++*failed;
		}
	}
	if (state.groups[1].tabs.isEmpty()) {
		joinCodeGroups();
		return opened;
	}
	int front = codeGroupTabOf(1, [&]() -> const QTextDocument* {
		const int index = codeTabIndexOf(session.currentSecondCodeFile);
		return index >= 0 ? m_codeTabs.at(index).document : nullptr;
	}());
	if (front < 0) {
		front = static_cast<int>(state.groups[1].tabs.size()) - 1;
	}
	{
		const QScopedValueRollback<bool> syncing(state.syncingBars, true);
		const QSignalBlocker blocker(state.groups[1].tabBar);
		state.groups[1].tabBar->setCurrentIndex(front);
	}
	m_codeTab = -1;
	activateCodeTab(codeTabAt(1, front));
	if (session.activeCodeGroup != 1) {
		setActiveCodeGroup(0);
	}
	refreshCodeTabLabels();
	return opened;
}

} // namespace slopstudio
