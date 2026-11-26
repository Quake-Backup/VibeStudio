// The Activity panel and the work ring as the shell drives them: a recorded
// task leaves the user's selection alone, first-run setup's buttons leave no
// task running, and Detect Game Installations runs in the background with a
// busy state and Cancel. Runs under the offscreen platform; the detection
// only reads the default Steam and GOG library folders.

#include "app/application_shell.h"
#include "app/studio_progress.h"
#include "core/studio_settings.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QListWidget>
#include <QPushButton>
#include <QTemporaryDir>
#include <QThread>

#include <functional>
#include <iostream>

using namespace slopstudio;

namespace {

bool expect(bool ok, const char* message, const QString& detail = {})
{
	if (!ok) {
		std::cerr << message;
		if (!detail.isEmpty()) {
			std::cerr << ": " << detail.toUtf8().constData();
		}
		std::cerr << '\n';
	}
	return ok;
}

bool until(const std::function<bool()>& ready, int milliseconds)
{
	QElapsedTimer clock;
	clock.start();
	while (!ready() && clock.elapsed() < milliseconds) {
		QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
		QThread::msleep(5);
	}
	return ready();
}

QAbstractButton* buttonNamed(QWidget& root, const QString& accessibleName)
{
	for (QAbstractButton* button : root.findChildren<QAbstractButton*>()) {
		if (button->accessibleName() == accessibleName) {
			return button;
		}
	}
	return nullptr;
}

} // namespace

int main(int argc, char** argv)
{
	qputenv("QT_QPA_PLATFORM", "offscreen");
#ifdef Q_OS_WIN
	qputenv("QT_QPA_FONTDIR", QDir(qEnvironmentVariable("SystemRoot")).filePath(QStringLiteral("Fonts")).toLocal8Bit());
#endif
	QApplication app(argc, argv);
	QTemporaryDir temp;
	if (!temp.isValid()) {
		return 1;
	}
	StudioSettings::setOverrideFilePath(temp.filePath(QStringLiteral("settings.ini")));
	{
		StudioSettings settings;
		settings.setRestoreSession(false);
		settings.setReducedMotion(true);
		settings.sync();
	}

	bool ok = true;
	{
		ApplicationShell shell;
		shell.show();
		auto* tasks = shell.findChild<QListWidget*>(QStringLiteral("activityTasks"));
		QAbstractButton* start = buttonNamed(shell, QStringLiteral("Start or resume setup"));
		QAbstractButton* next = buttonNamed(shell, QStringLiteral("Advance setup step"));
		auto* detect = shell.findChild<QAction*>(QStringLiteral("game.detectInstallations"));
		auto* cancel = shell.findChild<QAction*>(QStringLiteral("activity.cancel"));
		auto* detectButton = shell.findChild<QPushButton*>(QStringLiteral("detectInstallations"));
		if (!expect(tasks && start && next && detect && cancel && detectButton, "the Activity list, setup buttons and detection controls exist")) {
			return 1;
		}
		WorkTracker& tracker = studioWorkTracker();
		const auto rowState = [tasks](const QString& title) {
			for (int row = 0; row < tasks->count(); ++row) {
				if (tasks->item(row)->text().contains(title)) {
					return tasks->item(row)->data(Qt::UserRole + 1).toString();
				}
			}
			return QString();
		};
		const auto runningRows = [tasks](const QString& title) {
			int count = 0;
			for (int row = 0; row < tasks->count(); ++row) {
				count += tasks->item(row)->text().contains(title) && tasks->item(row)->data(Qt::UserRole + 1).toString() == QStringLiteral("running") ? 1 : 0;
			}
			return count;
		};
		// Whatever the start-up runs in the background settles first.
		until([&tracker] { return tracker.activeCount() == 0; }, 60000);
		const int idleWork = tracker.activeCount();

		// Start and Next record notes of the step that finish at once: the
		// setup itself waits on the user and is not running work.
		start->click();
		for (int step = 0; step < 3 && next->isEnabled(); ++step) {
			next->click();
		}
		QCoreApplication::processEvents();
		ok &= expect(tracker.activeCount() == idleWork, "setup's Start and Next leave no work running",
			QStringLiteral("%1 running, %2 before").arg(tracker.activeCount()).arg(idleWork));
		ok &= expect(runningRows(QStringLiteral("First-Run Setup")) <= 1, "only the setup's own task is in progress",
			QString::number(runningRows(QStringLiteral("First-Run Setup"))));

		// A task recorded while the user reads another leaves their selection
		// alone.
		ok &= expect(tasks->count() > 2, "the Activity list holds several tasks");
		tasks->setCurrentRow(tasks->count() - 1);
		const QString chosen = tasks->currentItem() ? tasks->currentItem()->data(Qt::UserRole).toString() : QString();
		const auto setupRows = [tasks]() {
			int count = 0;
			for (int row = 0; row < tasks->count(); ++row) {
				count += tasks->item(row)->text().contains(QStringLiteral("First-Run Setup")) ? 1 : 0;
			}
			return count;
		};
		const int setupRowsBefore = setupRows();
		next->isEnabled() ? next->click() : start->click();
		QCoreApplication::processEvents();
		ok &= expect(setupRows() == setupRowsBefore + 1, "a task was recorded");
		ok &= expect(!chosen.isEmpty() && tasks->currentItem() && tasks->currentItem()->data(Qt::UserRole).toString() == chosen,
			"recording a task keeps the selected one selected",
			tasks->currentItem() ? tasks->currentItem()->text() : QStringLiteral("nothing"));

		// Detection runs in the background: while it does, its task runs, the
		// work ring counts it, and Detect waits.
		const QString title = QStringLiteral("Detect Game Installations");
		detect->trigger();
		ok &= expect(rowState(title) == QStringLiteral("running") && tracker.activeCount() > idleWork, "detection shows as running work at once",
			rowState(title));
		ok &= expect(!detectButton->isEnabled() && !detect->isEnabled() && cancel->isEnabled(), "Detect waits while the scan runs, and it can be cancelled",
			QStringLiteral("button %1, command %2, cancel %3").arg(detectButton->isEnabled()).arg(detect->isEnabled()).arg(cancel->isEnabled()));
		ok &= expect(until([&] { return rowState(title) != QStringLiteral("running"); }, 120000), "the scan finishes");
		ok &= expect(rowState(title) == QStringLiteral("completed") || rowState(title) == QStringLiteral("warning"), "a finished scan reports its result",
			rowState(title));
		ok &= expect(detectButton->isEnabled() && detect->isEnabled() && tracker.activeCount() == idleWork, "Detect is offered again and no work is left");

		// Cancelled at once, the scan stops and says so.
		detect->trigger();
		ok &= expect(rowState(title) == QStringLiteral("running"), "a second scan starts");
		cancel->trigger();
		const bool ended = until([&] { return rowState(title) != QStringLiteral("running"); }, 120000);
		ok &= expect(ended && rowState(title) == QStringLiteral("cancelled"), "a cancelled scan ends Cancelled",
			QStringLiteral("%1 after %2").arg(rowState(title), ended ? QStringLiteral("ending") : QStringLiteral("the wait")));
		ok &= expect(detectButton->isEnabled() && tracker.activeCount() == idleWork, "and leaves nothing running");
	}
	return ok ? 0 : 1;
}
