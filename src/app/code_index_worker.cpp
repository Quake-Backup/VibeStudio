#include "app/code_index_worker.h"

#include <QSet>
#include <QThread>
#include <QTimer>

#include <algorithm>
#include <atomic>

namespace slopstudio {

QStringList codeCompletionWords(const QString& text, const QStringList& lineComments, const QString& blockStart, const QString& blockEnd, bool skipStrings)
{
	QSet<QString> words;
	const qsizetype size = text.size();
	const auto startsAt = [&](qsizetype at, const QString& token) { return !token.isEmpty() && QStringView(text).mid(at).startsWith(token); };
	const auto nameStart = [](QChar ch) { return ch.isLetter() || ch == QLatin1Char('_'); };
	const auto nameChar = [](QChar ch) { return ch.isLetterOrNumber() || ch == QLatin1Char('_'); };
	for (qsizetype at = 0; at < size;) {
		const QChar ch = text.at(at);
		if (startsAt(at, blockStart) && !blockEnd.isEmpty()) {
			const qsizetype end = text.indexOf(blockEnd, at + blockStart.size());
			at = end < 0 ? size : end + blockEnd.size();
			continue;
		}
		bool comment = false;
		for (const QString& token : lineComments) {
			if (startsAt(at, token)) { comment = true; break; }
		}
		if (comment) {
			const qsizetype end = text.indexOf(QLatin1Char('\n'), at);
			at = end < 0 ? size : end + 1;
			continue;
		}
		if (skipStrings && ch == QLatin1Char('"')) {
			qsizetype end = at + 1;
			while (end < size && text.at(end) != QLatin1Char('"') && text.at(end) != QLatin1Char('\n')) {
				end += text.at(end) == QLatin1Char('\\') ? 2 : 1;
			}
			at = std::min(size, end + 1);
			continue;
		}
		if (nameStart(ch)) {
			qsizetype end = at + 1;
			while (end < size && nameChar(text.at(end))) { ++end; }
			if (end - at >= 3) { words.insert(text.mid(at, end - at)); }
			at = end;
			continue;
		}
		// A digit run, with what follows it (1e5, 0x1F), is not a name.
		if (ch.isDigit()) {
			qsizetype end = at + 1;
			while (end < size && nameChar(text.at(end))) { ++end; }
			at = end;
			continue;
		}
		++at;
	}
	return QStringList(words.cbegin(), words.cend());
}

bool sameCodeSymbols(const QVector<CodeSymbol>& left, const QVector<CodeSymbol>& right)
{
	return std::equal(left.cbegin(), left.cend(), right.cbegin(), right.cend(), [](const CodeSymbol& a, const CodeSymbol& b) {
		return a.line == b.line && a.column == b.column && a.name == b.name && a.kind == b.kind && a.container == b.container;
	});
}

struct CodeIndexWorker::Work {
	std::atomic_bool cancel {false};
	std::atomic_int files {0};
	std::atomic_int symbols {0};
	CodeWorkspaceIndex result;
	quint64 serial = 0;
};

CodeIndexWorker::CodeIndexWorker(QObject* parent) : QObject(parent)
{
	setObjectName(QStringLiteral("codeIndexWorker"));
	m_progressTimer = new QTimer(this);
	m_progressTimer->setInterval(100);
	connect(m_progressTimer, &QTimer::timeout, this, [this]() {
		if (m_work && m_work->serial == m_serial && progress) { progress(m_work->files.load(), m_work->symbols.load()); }
	});
}

CodeIndexWorker::~CodeIndexWorker()
{
	reset();
	if (m_thread) {
		m_thread->disconnect(this);
		m_thread->wait();
		delete m_thread;
	}
}

void CodeIndexWorker::start(CodeWorkspaceIndexRequest request)
{
	reset();
	m_root = request.rootPath;
	m_pending = std::move(request);
	m_background = m_nextStartBackground;
	m_nextStartBackground = false;
	setBackgroundRunning(m_background);
	if (started) { started(); }
	startPending();
}

void CodeIndexWorker::endBackground()
{
	m_background = false;
	setBackgroundRunning(false);
}

void CodeIndexWorker::setBackgroundRunning(bool running)
{
	if (m_backgroundRunning == running) { return; }
	m_backgroundRunning = running;
	if (backgroundRunning) { backgroundRunning(running); }
}

void CodeIndexWorker::cancel()
{
	if (m_pending) {
		// A queued request has not started reading; still publish its explicit
		// cancellation, rather than the old worker's superseded report.
		CodeWorkspaceIndex result;
		result.rootPath = m_root;
		result.complete = false;
		result.cancelled = true;
		result.state = OperationState::Cancelled;
		reset();
		if (completed) { completed(result); }
	} else if (m_work) { m_work->cancel = true; }
}

void CodeIndexWorker::reset()
{
	++m_serial;
	m_pending.reset();
	m_root.clear();
	if (m_work) { m_work->cancel = true; }
	m_progressTimer->stop();
	setBackgroundRunning(false);
}

void CodeIndexWorker::startPending()
{
	if (m_thread || !m_pending) { return; }
	auto work = std::make_shared<Work>();
	work->serial = m_serial;
	m_work = work;
	CodeWorkspaceIndexRequest request = std::move(*m_pending);
	m_pending.reset();
	request.isCancelled = [work]() { return work->cancel.load(); };
	request.progress = [work](int files, int symbols) { work->files = files; work->symbols = symbols; };
	m_thread = QThread::create([work, request = std::move(request)]() { work->result = indexCodeWorkspace(request); });
	connect(m_thread, &QThread::finished, this, [this, work]() {
		QThread* finishedThread = m_thread;
		m_thread = nullptr;
		finishedThread->wait();
		finishedThread->deleteLater();
		m_progressTimer->stop();
		m_work.reset();
		if (work->serial == m_serial) {
			setBackgroundRunning(false);
			if (work->cancel) {
				work->result.cancelled = true;
				work->result.complete = false;
				work->result.state = OperationState::Cancelled;
			}
			if (completed) { completed(work->result); }
		}
		startPending();
	});
	m_progressTimer->start();
	m_thread->start();
}

} // namespace slopstudio
