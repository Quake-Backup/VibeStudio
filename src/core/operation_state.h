#pragma once

#include <QDateTime>
#include <QMap>
#include <QMutex>
#include <QString>
#include <QStringList>
#include <QVector>

namespace slopstudio {

enum class OperationState {
	Idle,
	Queued,
	Loading,
	Running,
	Warning,
	Failed,
	Cancelled,
	Completed,
};

struct OperationProgress {
	int current = 0;
	int total = 0;
};

struct OperationLogEntry {
	QDateTime timestampUtc;
	OperationState state = OperationState::Idle;
	QString message;
};

struct OperationStateTransition {
	QDateTime timestampUtc;
	OperationState state = OperationState::Idle;
	qint64 elapsedMs = 0;
	QString message;
};

struct OperationTask {
	QString id;
	QString title;
	QString detail;
	QString source;
	OperationState state = OperationState::Idle;
	OperationProgress progress;
	QString resultSummary;
	QStringList warnings;
	// The newest kMaximumTaskLogEntries lines at most; `droppedLogEntries`
	// counts the older ones let go, so an entry's place in the whole log is
	// droppedLogEntries + its index.
	QVector<OperationLogEntry> log;
	qint64 droppedLogEntries = 0;
	// One entry per change of state, not per log line.
	QVector<OperationStateTransition> transitions;
	bool cancellable = false;
	QDateTime createdUtc;
	QDateTime updatedUtc;
	QDateTime finishedUtc;
	qint64 durationMs = 0;
};

class OperationStateModel final {
public:
	// A compiler can print millions of lines: a task keeps the newest this
	// many, and drops the oldest in blocks so a long run costs no more per
	// line than a short one.
	static constexpr int kMaximumTaskLogEntries = 20000;

	// Task ids are "task-<run>-<n>": the run token differs between models
	// (and so between sessions), so a stored history from an earlier session
	// never shares an id with a task of this one.
	OperationStateModel();

	[[nodiscard]] QString runToken() const;
	QString createTask(const QString& title, const QString& detail, const QString& source, OperationState initialState = OperationState::Queued, bool cancellable = false);
	bool contains(const QString& taskId) const;
	OperationTask task(const QString& taskId) const;
	QVector<OperationTask> tasks() const;

	bool transitionTask(const QString& taskId, OperationState state, const QString& message = QString());
	bool setProgress(const QString& taskId, int current, int total, const QString& message = QString());
	bool appendLog(const QString& taskId, OperationState state, const QString& message);
	bool appendWarning(const QString& taskId, const QString& warning);
	bool completeTask(const QString& taskId, const QString& resultSummary);
	bool failTask(const QString& taskId, const QString& resultSummary);
	bool cancelTask(const QString& taskId, const QString& resultSummary = QString());
	bool clearTerminalTasks();
	// Bounds a long session's history: keeps every task that is not finished,
	// every task named in `keepIds`, and the newest `maximumTerminal` finished
	// tasks. Returns the ids of the tasks it dropped.
	QStringList pruneTerminalTasks(int maximumTerminal, const QStringList& keepIds = {});

	QMap<OperationState, int> stateCounts() const;
	QString summaryText() const;

private:
	OperationTask* findTask(const QString& taskId);
	void touch(OperationTask& task, OperationState state);
	void recordTransition(OperationTask& task, OperationState state, const QString& message);
	static void appendLogEntry(OperationTask& task, OperationState state, const QString& message);

	QVector<OperationTask> m_tasks;
	QString m_runToken;
	int m_nextId = 1;
};

// One line a worker thread produced for a task, with the progress it reports
// when it is a stage boundary (current and total of -1 leave progress alone).
struct OperationLogLine {
	OperationState state = OperationState::Running;
	QString message;
	int progressCurrent = -1;
	int progressTotal = -1;
};

// Lines a worker thread produces for one task, handed to the interface thread
// in batches: one queued call per line of compiler output floods the event
// queue. Thread-safe.
class OperationLogBuffer final {
public:
	// Adds a line. True when the buffer was empty, so the caller schedules one
	// drain for the whole batch.
	bool push(OperationLogLine line);
	// The lines pushed since the last take(), oldest first.
	QVector<OperationLogLine> take();
	[[nodiscard]] qsizetype pending() const;

private:
	mutable QMutex m_mutex;
	QVector<OperationLogLine> m_lines;
};

// Applies lines taken from a buffer to the task, in order. Returns how many
// were applied (none when the task is gone).
int applyOperationLogLines(OperationStateModel& model, const QString& taskId, const QVector<OperationLogLine>& lines);

QString operationStateId(OperationState state);
QString operationStateDisplayName(OperationState state);
OperationState operationStateFromId(const QString& id);
QStringList operationStateIds();
bool operationStateIsTerminal(OperationState state);
bool operationStateAllowsCancellation(OperationState state);
int operationProgressPercent(const OperationProgress& progress);
qint64 operationTaskElapsedMs(const OperationTask& task, const QDateTime& atUtc = QDateTime());
QString operationTaskTimelineText(const OperationTask& task);

} // namespace slopstudio
