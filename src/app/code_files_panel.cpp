#include "app/code_files_panel.h"
#include "app/code_files_worker.h"
#include "app/studio_progress.h"

#include <QContextMenuEvent>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>

#include <algorithm>

namespace slopstudio {
namespace {
QString pathKey(const QString& path)
{
	const QString cleaned = QDir::cleanPath(QDir::fromNativeSeparators(path));
#ifdef Q_OS_WIN
	return cleaned.toCaseFolded();
#else
	return cleaned;
#endif
}

// The path of `absolute` below `root`, or false when it is not below it.
bool relativeToRoot(const QString& root, const QString& absolute, QString* relative)
{
	const QString path = QDir(root).relativeFilePath(absolute);
	if (path.isEmpty() || path == QStringLiteral(".") || QDir::isAbsolutePath(path) || path == QStringLiteral("..")
		|| path.startsWith(QStringLiteral("../"))) {
		return false;
	}
	if (relative) { *relative = path; }
	return true;
}

// Whether a folder on the way to `relative` is one a scan leaves out.
bool inExcludedFolder(const QString& relative)
{
	const QString folder = QFileInfo(relative).path();
	if (folder == QStringLiteral(".")) { return false; }
	for (const QString& part : folder.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
		if (isExcludedCodeDirectory(part)) { return true; }
	}
	return false;
}
} // namespace

CodeFilesPanel::CodeFilesPanel(QTreeWidget* tree, QLineEdit* filter, QWidget* parent)
	: QWidget(parent), m_tree(tree), m_filter(filter)
{
	setObjectName(QStringLiteral("codeFilesPanel"));
	setAccessibleName(tr("Project files"));
	auto* layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->addWidget(m_filter);
	m_status = new QLabel;
	m_status->setObjectName(QStringLiteral("codeFilesStatus"));
	m_status->setTextFormat(Qt::PlainText);
	m_status->setWordWrap(true);
	m_status->setAccessibleName(tr("Project file scan status"));
	layout->addWidget(m_status);
	auto* controls = new QHBoxLayout;
	m_progress = new QProgressBar;
	m_progress->setAccessibleName(tr("Scanning project files"));
	m_progress->setRange(0, 0);
	m_progress->setTextVisible(false);
	m_progress->hide();
	controls->addWidget(m_progress, 1);
	m_cancel = new QPushButton(tr("Cancel"));
	m_cancel->setObjectName(QStringLiteral("codeFilesCancel"));
	m_cancel->setAccessibleName(tr("Cancel project file scan"));
	m_cancel->setEnabled(false);
	// Shown beside the progress bar only while a scan runs.
	m_cancel->hide();
	connect(m_cancel, &QPushButton::clicked, this, &CodeFilesPanel::cancel);
	controls->addWidget(m_cancel);
	layout->addLayout(controls);
	m_details = new QLabel;
	m_details->setObjectName(QStringLiteral("codeFilesWarnings"));
	m_details->setTextFormat(Qt::PlainText);
	m_details->setWordWrap(true);
	m_details->setAccessibleName(tr("Project file scan warnings"));
	m_details->hide();
	layout->addWidget(m_details);
	m_queryStatus = new QLabel;
	m_queryStatus->setObjectName(QStringLiteral("codeFilesFilterStatus"));
	m_queryStatus->setTextFormat(Qt::PlainText);
	m_queryStatus->setWordWrap(true);
	m_queryStatus->setAccessibleName(tr("Project file filter status"));
	m_queryStatus->hide();
	layout->addWidget(m_queryStatus);
	layout->addWidget(m_tree, 1);
	m_tree->setUniformRowHeights(true);
	// The menu comes from the pointer (on the viewport) or the keyboard (the
	// Menu key or Shift+F10, on the tree itself).
	m_tree->installEventFilter(this);
	m_tree->viewport()->installEventFilter(this);
	m_rowsTimer = new QTimer(this);
	m_rowsTimer->setSingleShot(true);
	connect(m_rowsTimer, &QTimer::timeout, this, &CodeFilesPanel::appendRows);
	m_worker = new CodeFilesWorker(this);
	m_worker->progress = [this](int files, int entries) {
		setStatus(tr("Scanning: %1 file(s), %2 entries checked…").arg(files).arg(entries));
		if (m_announced && operationProgress) { operationProgress(files, entries); }
	};
	m_worker->completed = [this](const CodeFilesResult& result) { applyResult(result); };
	connect(m_filter, &QLineEdit::textChanged, this, &CodeFilesPanel::filterFiles);
	setStatus(tr("Open a project to list its files."));
}

CodeFilesPanel::~CodeFilesPanel()
{
	// Only the shared tracker is touched: the shell may already be going.
	if (m_workToken) { studioWorkTracker().end(m_workToken); }
}

bool CodeFilesPanel::eventFilter(QObject* watched, QEvent* event)
{
	if (event->type() == QEvent::ContextMenu && m_tree && (watched == m_tree || watched == m_tree->viewport())) {
		if (!contextMenuRequested || m_root.isEmpty()) { return false; }
		auto* menuEvent = static_cast<QContextMenuEvent*>(event);
		QTreeWidgetItem* item = nullptr;
		QPoint global = menuEvent->globalPos();
		if (menuEvent->reason() == QContextMenuEvent::Keyboard) {
			item = m_tree->currentItem();
			if (item) { global = m_tree->viewport()->mapToGlobal(m_tree->visualItemRect(item).center()); }
		} else {
			const QPoint local = watched == m_tree ? m_tree->viewport()->mapFrom(m_tree, menuEvent->pos()) : menuEvent->pos();
			item = m_tree->itemAt(local);
		}
		bool folder = false;
		const QString path = pathForItem(item, &folder);
		if (!path.isEmpty()) { contextMenuRequested(path, folder, global); }
		return true;
	}
	return QWidget::eventFilter(watched, event);
}

QString CodeFilesPanel::pathForItem(const QTreeWidgetItem* item, bool* folder) const
{
	if (folder) { *folder = false; }
	if (item) {
		const QString file = item->data(0, Qt::UserRole).toString();
		if (!file.isEmpty()) { return file; }
		const QString directory = item->data(0, Qt::UserRole + 1).toString();
		if (!directory.isEmpty()) {
			if (folder) { *folder = true; }
			return directory;
		}
	}
	if (m_root.isEmpty()) { return {}; }
	if (folder) { *folder = true; }
	return m_root;
}

void CodeFilesPanel::setStatus(const QString& text)
{
	m_status->setText(text);
	m_status->setAccessibleDescription(text);
}

void CodeFilesPanel::placeholder(const QString& text)
{
	auto* item = new QTreeWidgetItem(m_tree, {text});
	item->setToolTip(0, text);
	item->setFlags(Qt::NoItemFlags);
}

void CodeFilesPanel::removePlaceholder()
{
	for (int index = m_tree->topLevelItemCount() - 1; index >= 0; --index) {
		QTreeWidgetItem* item = m_tree->topLevelItem(index);
		if (item->flags() == Qt::NoItemFlags && item->data(0, Qt::UserRole).toString().isEmpty() && item->data(0, Qt::UserRole + 1).toString().isEmpty()) {
			delete item;
		}
	}
}

void CodeFilesPanel::endScan(const CodeFilesResult& result)
{
	m_busy = false;
	if (m_announced) {
		if (operationFinished) { operationFinished(result); }
	} else if (m_workToken) {
		studioWorkTracker().end(m_workToken);
		m_workToken = 0;
	}
}

void CodeFilesPanel::retire()
{
	m_rowsTimer->stop();
	m_worker->reset();
	if (m_busy) {
		CodeFilesResult retired;
		retired.rootPath = m_root;
		retired.complete = false;
		retired.cancelled = true;
		retired.state = OperationState::Cancelled;
		endScan(retired);
	}
}

void CodeFilesPanel::setRootPath(const QString& root, bool force)
{
	const QString path = root.trimmed().isEmpty() ? QString() : QDir::cleanPath(QFileInfo(root).absoluteFilePath());
	if (pathKey(path) != pathKey(m_root)) {
		retire();
		m_root = path;
		m_requested = false;
		m_result = {};
		m_expanded.clear();
		m_keptFolders.clear();
		m_directories.clear();
		m_properties.clear();
		m_pathIndex.clear();
		m_tree->clear();
		m_selectedPath.clear();
	}
	if (m_root.isEmpty()) {
		m_tree->clear();
		placeholder(tr("Open a project to list its files."));
		setStatus(tr("No project open."));
		m_progress->hide();
		m_cancel->setEnabled(false);
		m_cancel->hide();
		m_details->hide();
		return;
	}
	if (force || !m_requested) { startScan(false); }
}

void CodeFilesPanel::refresh()
{
	startScan(true);
}

void CodeFilesPanel::startScan(bool announced)
{
	if (m_root.isEmpty()) { return; }
	retire();
	m_requested = true;
	m_busy = true;
	m_announced = announced;
	++m_scansStarted;
	m_progress->setRange(0, 0);
	m_progress->show();
	m_cancel->setEnabled(true);
	m_cancel->show();
	m_details->hide();
	setStatus(tr("Scanning project files…"));
	// The user's own scan is an Activity task (the shell's callbacks); one the
	// studio starts itself only turns the work ring, as the code index does.
	if (announced) {
		if (operationStarted) { operationStarted(); }
	} else {
		m_workToken = studioWorkTracker().begin(tr("Scan Project Files"));
	}
	CodeFilesRequest request;
	request.rootPath = m_root;
	m_worker->start(std::move(request));
}

void CodeFilesPanel::cancel()
{
	if (!m_busy) { return; }
	m_cancel->setEnabled(false);
	setStatus(tr("Cancelling project file scan…"));
	if (m_rowsTimer->isActive()) {
		m_rowsTimer->stop();
		m_result.files.resize(m_nextFile);
		m_result.complete = false;
		m_result.cancelled = true;
		m_result.state = OperationState::Cancelled;
		finish();
	} else { m_worker->cancel(); }
}

void CodeFilesPanel::applyResult(const CodeFilesResult& result)
{
	if (!m_busy || pathKey(result.rootPath) != pathKey(m_root)) { return; }
	m_result = result;
	m_selectedPath = m_tree->currentItem() ? m_tree->currentItem()->data(0, Qt::UserRole).toString() : m_currentPath;
	m_expanded.clear();
	for (int index = 0; index < m_tree->topLevelItemCount(); ++index) {
		const auto* item = m_tree->topLevelItem(index);
		if (item->isExpanded()) { m_expanded.insert(item->text(0)); }
	}
	m_tree->clear();
	m_properties.clear();
	m_pathIndex.clear();
	m_directories.clear();
	m_nextFile = 0;
	m_progress->setRange(0, int(result.files.size()));
	m_progress->setValue(0);
	setStatus(tr("Showing %1 project file(s)…").arg(result.files.size()));
	m_rowsTimer->start(0);
}

QTreeWidgetItem* CodeFilesPanel::folderRow(const QString& relativeFolder)
{
	if (relativeFolder.isEmpty() || relativeFolder == QStringLiteral(".")) { return nullptr; }
	if (QTreeWidgetItem* existing = m_directories.value(relativeFolder)) { return existing; }
	auto* row = new QTreeWidgetItem(m_tree, {relativeFolder});
	row->setFlags(row->flags() & ~Qt::ItemIsSelectable);
	const QString absolute = QDir::cleanPath(QDir(m_root).filePath(relativeFolder));
	row->setData(0, Qt::UserRole + 1, absolute);
	row->setToolTip(0, QDir::toNativeSeparators(absolute));
	row->setExpanded(m_expanded.contains(relativeFolder));
	m_directories.insert(relativeFolder, row);
	return row;
}

QTreeWidgetItem* CodeFilesPanel::addFileRow(const CodeFileEntry& file, const StudioQuery& query)
{
	const QFileInfo info(file.relativePath);
	QTreeWidgetItem* parent = info.path() == QStringLiteral(".") ? nullptr : folderRow(info.path());
	auto* item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_tree);
	item->setText(0, info.fileName());
	item->setData(0, Qt::UserRole, file.filePath);
	item->setToolTip(0, QDir::toNativeSeparators(file.filePath));
	const auto properties = codeFileQueryProperties(file);
	m_properties.insert(file.filePath, properties);
	m_pathIndex.insert(pathKey(file.filePath), file.filePath);
	item->setHidden(!studioQueryMatches(query, properties, file.relativePath));
	return item;
}

void CodeFilesPanel::appendRows()
{
	QElapsedTimer elapsed;
	elapsed.start();
	const QSignalBlocker blocker(m_tree);
	const StudioQuery query = parseStudioQuery(m_filter->text());
	int added = 0;
	while (m_nextFile < m_result.files.size() && added++ < 128 && elapsed.elapsed() < 5) {
		addFileRow(m_result.files.at(m_nextFile++), query);
	}
	m_progress->setValue(m_nextFile);
	if (m_nextFile < m_result.files.size()) { m_rowsTimer->start(0); }
	else { finish(); }
}

void CodeFilesPanel::refreshCountStatus()
{
	setStatus(m_result.cancelled ? tr("Scan cancelled — %1 file(s). Refresh Tree to try again.").arg(m_result.files.size())
		: !m_result.error.isEmpty() ? tr("File scan failed.")
		: !m_result.complete ? tr("Partial file list — %1 file(s).").arg(m_result.files.size())
		: tr("%1 project file(s).").arg(m_result.files.size()));
}

void CodeFilesPanel::finish()
{
	m_progress->hide();
	m_cancel->setEnabled(false);
	m_cancel->hide();
	{
		// Folders made this session that hold no listed file yet stay shown.
		const QSignalBlocker blocker(m_tree);
		for (auto it = m_keptFolders.begin(); it != m_keptFolders.end();) {
			if (QFileInfo(QDir(m_root).filePath(*it)).isDir()) {
				folderRow(*it);
				++it;
			} else {
				it = m_keptFolders.erase(it);
			}
		}
	}
	if (m_result.files.isEmpty() && m_directories.isEmpty()) {
		placeholder(m_result.cancelled ? tr("The file scan was cancelled.") : !m_result.error.isEmpty() ? m_result.error
			: m_result.complete ? tr("No source files were found.") : tr("The partial scan found no source files."));
	}
	refreshCountStatus();
	const QString detail = !m_result.error.isEmpty() ? m_result.error : m_result.warnings.join(QLatin1Char('\n'));
	m_details->setText(detail);
	m_details->setVisible(!detail.isEmpty());
	m_tree->sortItems(0, Qt::AscendingOrder);
	followCurrentPath();
	filterFiles();
	endScan(m_result);
}

void CodeFilesPanel::setCurrentPath(const QString& path)
{
	const bool changed = pathKey(path) != pathKey(m_currentPath);
	m_currentPath = path;
	m_selectedPath = path;
	// A file the list did not have was made outside the studio, perhaps with
	// others beside it: its row comes at once, and a quiet rescan finds the
	// rest. Ordinary tab switches reuse the catalog, cancelled scans too.
	if (changed && !path.isEmpty() && !m_pathIndex.contains(pathKey(path))) {
		updateFile(path);
		if (!m_busy && m_pathIndex.contains(pathKey(path))) {
			followCurrentPath();
			startScan(false);
			return;
		}
	}
	followCurrentPath();
}

void CodeFilesPanel::updateFile(const QString& path)
{
	if (m_root.isEmpty() || path.trimmed().isEmpty()) { return; }
	const QFileInfo info(path);
	const QString absolute = QDir::cleanPath(info.absoluteFilePath());
	const QString key = pathKey(absolute);
	const QString known = m_pathIndex.value(key);
	if (!info.isFile()) {
		if (!known.isEmpty()) { removePath(known); }
		return;
	}
	if (!known.isEmpty()) {
		auto properties = m_properties.find(known);
		if (properties != m_properties.end()) { properties->insert(QStringLiteral("size"), QString::number(info.size())); }
		for (auto& file : m_result.files) {
			if (pathKey(file.filePath) == key) { file.sizeBytes = info.size(); break; }
		}
		filterFiles();
		return;
	}
	// Before the first scan there is no list to add to, and a scan still
	// running lists the file itself.
	if (!m_requested || m_busy) { return; }
	QString relative;
	if (!relativeToRoot(m_root, absolute, &relative) || !isCodeFileCandidate(absolute) || inExcludedFolder(relative)) { return; }
	const CodeFileEntry entry {absolute, relative, codeFileLanguageId(absolute), info.size(), projectFileKindId(absolute)};
	const auto position = std::lower_bound(m_result.files.begin(), m_result.files.end(), relative,
		[](const CodeFileEntry& file, const QString& value) { return file.relativePath < value; });
	m_result.files.insert(position, entry);
	{
		const QSignalBlocker blocker(m_tree);
		removePlaceholder();
		QTreeWidgetItem* row = addFileRow(entry, parseStudioQuery(m_filter->text()));
		if (QTreeWidgetItem* parent = row->parent()) { parent->sortChildren(0, Qt::AscendingOrder); }
		m_tree->sortItems(0, Qt::AscendingOrder);
	}
	filterFiles();
	if (!m_busy) { refreshCountStatus(); }
	followCurrentPath();
}

void CodeFilesPanel::removePath(const QString& path)
{
	if (m_root.isEmpty() || path.trimmed().isEmpty()) { return; }
	const QString key = pathKey(QFileInfo(path).absoluteFilePath());
	const QString prefix = key + QLatin1Char('/');
	const auto covered = [&](const QString& candidate) {
		if (candidate.isEmpty()) { return false; }
		const QString candidateKey = pathKey(candidate);
		return candidateKey == key || candidateKey.startsWith(prefix);
	};
	for (auto it = m_properties.begin(); it != m_properties.end();) {
		if (covered(it.key())) {
			m_pathIndex.remove(pathKey(it.key()));
			it = m_properties.erase(it);
		} else {
			++it;
		}
	}
	m_result.files.erase(std::remove_if(m_result.files.begin(), m_result.files.end(),
		[&](const CodeFileEntry& file) { return covered(file.filePath); }), m_result.files.end());
	{
		const QSignalBlocker blocker(m_tree);
		for (int index = m_tree->topLevelItemCount() - 1; index >= 0; --index) {
			QTreeWidgetItem* top = m_tree->topLevelItem(index);
			const QString folder = top->data(0, Qt::UserRole + 1).toString();
			if (folder.isEmpty()) {
				if (covered(top->data(0, Qt::UserRole).toString())) { delete top; }
				continue;
			}
			const QString relative = top->text(0);
			if (covered(folder)) {
				m_directories.remove(relative);
				m_keptFolders.remove(relative);
				delete top;
				continue;
			}
			for (int child = top->childCount() - 1; child >= 0; --child) {
				if (covered(top->child(child)->data(0, Qt::UserRole).toString())) { delete top->child(child); }
			}
			if (top->childCount() == 0 && !m_keptFolders.contains(relative)) {
				m_directories.remove(relative);
				delete top;
			}
		}
		if (m_result.files.isEmpty() && m_directories.isEmpty() && m_tree->topLevelItemCount() == 0) {
			placeholder(tr("No source files were found."));
		}
	}
	filterFiles();
	if (!m_busy) { refreshCountStatus(); }
}

void CodeFilesPanel::addFolder(const QString& path)
{
	QString relative;
	if (m_root.isEmpty() || !relativeToRoot(m_root, QDir::cleanPath(QFileInfo(path).absoluteFilePath()), &relative)
		|| inExcludedFolder(relative + QStringLiteral("/file"))) {
		return;
	}
	m_keptFolders.insert(relative);
	{
		const QSignalBlocker blocker(m_tree);
		removePlaceholder();
		folderRow(relative);
		m_tree->sortItems(0, Qt::AscendingOrder);
	}
	filterFiles();
}

void CodeFilesPanel::followCurrentPath()
{
	const QSignalBlocker blocker(m_tree);
	m_tree->clearSelection();
	m_tree->setCurrentItem(nullptr);
	if (m_selectedPath.isEmpty()) { return; }
	for (QTreeWidgetItemIterator it(m_tree); *it; ++it) {
		const QString path = (*it)->data(0, Qt::UserRole).toString();
		if (!path.isEmpty() && pathKey(path) == pathKey(m_selectedPath)) {
			m_tree->setCurrentItem(*it);
			m_tree->scrollToItem(*it);
			break;
		}
	}
}

void CodeFilesPanel::filterFiles()
{
	const StudioQuery query = parseStudioQuery(m_filter->text());
	const QStringList unknown = studioQueryUnknownKeys(query, {QStringLiteral("path"), QStringLiteral("name"), QStringLiteral("ext"),
		QStringLiteral("folder"), QStringLiteral("size"), QStringLiteral("language"), QStringLiteral("kind")});
	m_queryStatus->setText(unknown.isEmpty() ? QString() : tr("Unknown filter field(s): %1").arg(unknown.join(QStringLiteral(", "))));
	m_queryStatus->setVisible(!unknown.isEmpty());
	for (QTreeWidgetItemIterator it(m_tree); *it; ++it) {
		const QString path = (*it)->data(0, Qt::UserRole).toString();
		if (path.isEmpty()) { continue; }
		const auto properties = m_properties.constFind(path);
		(*it)->setHidden(properties == m_properties.constEnd() || !studioQueryMatches(query, *properties, properties->value(QStringLiteral("path"))));
	}
	for (auto it = m_directories.cbegin(); it != m_directories.cend(); ++it) {
		QTreeWidgetItem* directory = it.value();
		bool any = false;
		for (int i = 0; i < directory->childCount(); ++i) { any |= !directory->child(i)->isHidden(); }
		directory->setHidden(!any && !(query.isEmpty() && m_keptFolders.contains(it.key())));
		if (any && !query.isEmpty()) { directory->setExpanded(true); }
	}
}

} // namespace slopstudio
