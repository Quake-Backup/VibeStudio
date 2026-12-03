#include "app/model_document_work.h"
#include "app/studio_accessibility.h"

#include <QApplication>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEventLoop>
#include <QLabel>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <atomic>
#include <memory>

namespace slopstudio
{
namespace
{
struct Work
{
	QString error;
	std::atomic_bool cancelled = false;
	std::atomic<ModelWorkPhase> phase = ModelWorkPhase::Validating;
	std::atomic<qint64> completed = 0, total = 0;
	bool success = false;
};
QString phaseText(ModelWorkPhase phase)
{
	switch (phase)
	{
	case ModelWorkPhase::Reading:
		return QCoreApplication::translate("SlopStudioModelEditor", "Reading model…");
	case ModelWorkPhase::Validating:
		return QCoreApplication::translate("SlopStudioModelEditor", "Validating mesh…");
	case ModelWorkPhase::Editing:
		return QCoreApplication::translate("SlopStudioModelEditor", "Editing mesh…");
	case ModelWorkPhase::Serializing:
		return QCoreApplication::translate("SlopStudioModelEditor", "Preparing model data…");
	case ModelWorkPhase::Writing:
		return QCoreApplication::translate("SlopStudioModelEditor", "Writing model…");
	case ModelWorkPhase::Committing:
		return QCoreApplication::translate("SlopStudioModelEditor", "Committing output…");
	}
	return {};
}
ModelWorkReporter &workReporter()
{
	static ModelWorkReporter reporter;
	return reporter;
}
class ProgressDialog final : public QDialog
{
  public:
	ProgressDialog(QWidget *parent, const QString &title, std::shared_ptr<Work> work) : QDialog(parent), m_work(std::move(work))
	{
		setObjectName(QStringLiteral("meshOperationDialog"));
		setWindowTitle(title);
		setAccessibleName(title);
		setWindowModality(Qt::WindowModal);
		resize(std::max(440, fontMetrics().averageCharWidth() * 50), fontMetrics().lineSpacing() * 6);
		auto *layout = new QVBoxLayout(this);
		m_status = new QLabel;
		m_status->setObjectName(QStringLiteral("meshOperationStatus"));
		m_status->setTextFormat(Qt::PlainText);
		m_status->setWordWrap(true);
		m_status->setAccessibleName(QCoreApplication::translate("SlopStudioModelEditor", "Model operation status"));
		layout->addWidget(m_status);
		m_progress = new QProgressBar;
		m_progress->setObjectName(QStringLiteral("meshOperationProgress"));
		m_progress->setAccessibleName(QCoreApplication::translate("SlopStudioModelEditor", "Model operation progress"));
		layout->addWidget(m_progress);
		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
		m_cancel = buttons->button(QDialogButtonBox::Cancel);
		m_cancel->setObjectName(QStringLiteral("cancelMeshOperation"));
		connect(buttons, &QDialogButtonBox::rejected, this, [this] { reject(); });
		layout->addWidget(buttons);
		refresh();
	}
	void refresh()
	{
		const bool cancelled = m_work->cancelled.load(std::memory_order_relaxed);
		const auto status = cancelled ? QCoreApplication::translate("SlopStudioModelEditor", "Cancelling model operation…")
									  : phaseText(m_work->phase.load(std::memory_order_relaxed));
		// The name stays "Model operation status"; the phase is its
		// description, as on every other modeller status line.
		setLiveStatus(m_status, status);
		m_progress->setAccessibleDescription(status);
		setAccessibleDescription(status);
		if (cancelled)
		{
			m_cancel->setEnabled(false);
			return;
		}
		const auto total = m_work->total.load(std::memory_order_relaxed);
		const auto done = m_work->completed.load(std::memory_order_relaxed);
		if (total > 0)
		{
			m_progress->setRange(0, 1000);
			m_progress->setFormat(QStringLiteral("%p%"));
			m_progress->setValue(int(std::clamp(double(done) / double(total), 0.0, 1.0) * 1000));
		}
		else
		{
			// No total yet: a still bar under reduced motion.
			setBusyProgress(m_progress, studioReducedMotion(), status);
		}
	}

  protected:
	void reject() override
	{
		m_work->cancelled.store(true, std::memory_order_relaxed);
		refresh();
	}
	void closeEvent(QCloseEvent *event) override
	{
		reject();
		event->ignore();
	}

  private:
	std::shared_ptr<Work> m_work;
	QLabel *m_status = nullptr;
	QProgressBar *m_progress = nullptr;
	QPushButton *m_cancel = nullptr;
};
} // namespace

bool runModelTask(QWidget *parent, const QString &title, ModelTask task, QString *error, bool durableWrite,
				  std::function<void()> *cancelAction)
{
	if (error)
	{
		error->clear();
	}
	if (!task)
	{
		return false;
	}
	auto work = std::make_shared<Work>();
	if (cancelAction)
	{
		*cancelAction = [work] { work->cancelled.store(true, std::memory_order_relaxed); };
	}
	// The window's activity indicator shows the worker while it runs; the
	// entry ends on every way out of this function (finished, failed,
	// cancelled, or the window closed meanwhile).
	struct ReportedWork
	{
		int token = 0;
		~ReportedWork()
		{
			if (token != 0 && workReporter().end)
				workReporter().end(token);
		}
	} reported{workReporter().begin ? workReporter().begin(title) : 0};
	const QPointer<QWidget> guardedParent(parent);
	// Heap-allocated with a guarded owner so destroying `parent` during the
	// nested event loop never double-frees a stack object.
	QPointer<ProgressDialog> progress(new ProgressDialog(parent, title, work));
	struct ProgressGuard
	{
		QPointer<ProgressDialog> &dialog;
		~ProgressGuard()
		{
			if (dialog)
				delete dialog.data();
		}
	} progressGuard{progress};
	QEventLoop loop;
	QTimer delay, updates;
	delay.setSingleShot(true);
	QObject::connect(&delay, &QTimer::timeout, progress,
					 [progress, guardedParent, hadParent = parent != nullptr]
					 {
						 if (progress && (!hadParent || guardedParent))
							 progress->show();
					 });
	QObject::connect(&updates, &QTimer::timeout, progress,
					 [progress, &work, token = reported.token]
					 {
						 if (progress)
							 progress->refresh();
						 if (token == 0 || !workReporter().progress)
							 return;
						 // Per mille keeps large counts in an int; -1 while there is no total.
						 const auto total = work->total.load(std::memory_order_relaxed);
						 const auto done = work->completed.load(std::memory_order_relaxed);
						 const bool measured = total > 0 && !work->cancelled.load(std::memory_order_relaxed);
						 workReporter().progress(token, measured ? int(std::clamp(double(done) / double(total), 0.0, 1.0) * 1000) : -1);
					 });
	auto *thread = QThread::create(
		[work, task = std::move(task)]
		{
			ModelWorkControl control;
			control.cancelled = [work] { return work->cancelled.load(std::memory_order_relaxed); };
			control.progress = [work](ModelWorkPhase phase, qint64 completed, qint64 total)
			{
				work->phase.store(phase, std::memory_order_relaxed);
				work->completed.store(completed, std::memory_order_relaxed);
				work->total.store(total, std::memory_order_relaxed);
			};
			try
			{
				work->success = task(&work->error, control);
			}
			catch (const std::bad_alloc &)
			{
				work->error = QCoreApplication::translate(
					"SlopStudioModelEditor", "Not enough memory to complete the model operation. The current document is unchanged.");
			}
		});
	QObject::connect(thread, &QThread::finished, &loop, &QEventLoop::quit);
	delay.start(150);
	updates.start(75);
	thread->start();
	loop.exec();
	delay.stop();
	updates.stop();
	if (thread->isRunning())
	{
		work->cancelled.store(true, std::memory_order_relaxed);
	}
	thread->wait();
	delete thread;
	// Only while the progress surface itself holds activation: a user who
	// moved to another application or window during the work keeps it.
	const bool hadActivation = progress && progress->isVisible() && QApplication::activeWindow() == progress.data();
	if (progress)
		progress->hide();
	// Closing the progress surface can leave no window active (the offscreen
	// platform and some window managers do not hand activation back to its
	// parent), and keyboard focus would then go nowhere. Return activation
	// to the window that ran the work, so the caller's focus comes back.
	if (hadActivation && guardedParent && guardedParent->window() && guardedParent->window()->isVisible() && !guardedParent->window()->isActiveWindow())
	{
		guardedParent->window()->activateWindow();
	}
	if (cancelAction)
	{
		*cancelAction = {};
	}
	if (work->cancelled.load(std::memory_order_relaxed) && !(durableWrite && work->success))
	{
		work->success = false;
		work->error = QCoreApplication::translate("SlopStudioModelDocument", "Model operation cancelled.");
	}
	if (error)
	{
		*error = work->error;
	}
	if (!work->success)
	{
		return false;
	}
	return true;
}
bool runModelDocumentWork(QWidget *parent, const QString &title, ModelDocument *document, ModelDocumentJob job, QString *error,
						  bool durableWrite, std::function<void()> *cancelAction)
{
	if (!document || !job)
	{
		if (error)
		{
			error->clear();
		}
		return false;
	}
	auto candidate = *document;
	if (!runModelTask(
			parent, title, [&](QString *failure, const ModelWorkControl &control) { return job(candidate, failure, control); }, error,
			durableWrite, cancelAction))
	{
		return false;
	}
	*document = std::move(candidate);
	return true;
}
void setModelWorkReporter(ModelWorkReporter reporter)
{
	workReporter() = std::move(reporter);
}
} // namespace slopstudio
