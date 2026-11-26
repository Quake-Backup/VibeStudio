#pragma once

#include "core/code_files.h"
#include <QHash>
#include <QPoint>
#include <QSet>
#include <QWidget>

class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QTimer;
class QTreeWidget;
class QTreeWidgetItem;

namespace slopstudio {

class CodeFilesWorker;

// The worker owns filesystem access. This panel applies a bounded result in
// small event-loop batches and filters only its metadata snapshot.
class CodeFilesPanel final : public QWidget {
	Q_OBJECT
public:
	explicit CodeFilesPanel(QTreeWidget* tree, QLineEdit* filter, QWidget* parent = nullptr);
	~CodeFilesPanel() override;
	// Scans the first time a root is shown, and again when `force` asks. Such
	// a scan is the studio's own: it shows here and turns the status bar's
	// work ring, but adds no Activity task.
	void setRootPath(const QString& root, bool force = false);
	// A scan the user asked for (Refresh Tree): reported through the
	// operation callbacks, which make it an Activity task.
	void refresh();
	void cancel();
	void setCurrentPath(const QString& path);
	void filterFiles();
	// One file changed, appeared or went: its row and metadata follow without
	// a rescan. Paths outside the root, or that the list does not take, are
	// ignored; a scan still running picks the file up itself.
	void updateFile(const QString& path);
	// Takes a file, or a folder and everything under it, out of the list.
	void removePath(const QString& path);
	// Shows a folder that holds no listed file yet, such as one just created.
	void addFolder(const QString& path);
	// The file or folder a row stands for (folders as absolute paths); the
	// root for no row.
	[[nodiscard]] QString pathForItem(const QTreeWidgetItem* item, bool* folder = nullptr) const;
	[[nodiscard]] QString rootPath() const { return m_root; }
	bool busy() const { return m_busy; }
	// Whether the scan running now, or the last one, was asked for by the user.
	[[nodiscard]] bool announced() const { return m_announced; }
	// Scans started so far, announced or not.
	[[nodiscard]] int scansStarted() const { return m_scansStarted; }
	const CodeFilesResult& result() const { return m_result; }
	std::function<void()> operationStarted;
	std::function<void(int files, int entries)> operationProgress;
	std::function<void(const CodeFilesResult&)> operationFinished;
	// The tree's context menu, from the pointer or the keyboard: the row's
	// path (the root for empty space), whether it is a folder, and where to
	// show the menu.
	std::function<void(const QString& path, bool folder, const QPoint& globalPosition)> contextMenuRequested;

protected:
	bool eventFilter(QObject* watched, QEvent* event) override;

private:
	void startScan(bool announced);
	void retire();
	void applyResult(const CodeFilesResult& result);
	void appendRows();
	QTreeWidgetItem* addFileRow(const CodeFileEntry& file, const StudioQuery& query);
	QTreeWidgetItem* folderRow(const QString& relativeFolder);
	void finish();
	void endScan(const CodeFilesResult& result);
	void followCurrentPath();
	void setStatus(const QString& text);
	void placeholder(const QString& text);
	void removePlaceholder();
	void refreshCountStatus();
	QString m_root;
	QString m_currentPath;
	QString m_selectedPath;
	CodeFilesResult m_result;
	bool m_requested = false;
	bool m_busy = false;
	bool m_announced = false;
	int m_scansStarted = 0;
	int m_workToken = 0;
	int m_nextFile = 0;
	QSet<QString> m_expanded;
	// Folders shown although they hold no listed file yet, by relative path.
	QSet<QString> m_keptFolders;
	QHash<QString, QTreeWidgetItem*> m_directories;
	QHash<QString, StudioQueryProperties> m_properties;
	// Listed files by comparison key (separators and, on Windows, case
	// folded), to the path m_properties holds them under.
	QHash<QString, QString> m_pathIndex;
	CodeFilesWorker* m_worker = nullptr;
	QTreeWidget* m_tree = nullptr;
	QLineEdit* m_filter = nullptr;
	QLabel* m_status = nullptr;
	QLabel* m_details = nullptr;
	QLabel* m_queryStatus = nullptr;
	QProgressBar* m_progress = nullptr;
	QPushButton* m_cancel = nullptr;
	QTimer* m_rowsTimer = nullptr;
};

} // namespace slopstudio
