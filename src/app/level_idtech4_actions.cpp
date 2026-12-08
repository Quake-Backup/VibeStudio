// idTech4 map scripts on the Levels page: discovery (loose files and mounted
// .pk4 packages), the Health section, the interactive Map Script Workbench &
// graphical node chart, Entity Inspector actions, and Open Map Script.

#include "app/application_shell.h"
#include "app/level_light_dialog.h"
#include "app/level_script_workbench.h"
#include "app/map_viewport.h"
#include "app/model_viewport.h"
#include "app/studio_actions.h"
#include "app/studio_icons.h"
#include "app/studio_theme.h"

#include "core/level_idtech4.h"
#include "core/level_map_script.h"
#include "core/level_viewport_overlays.h"
#include "core/operation_state.h"
#include "core/package_archive.h"
#include "core/package_copy_store.h"

#include <QAction>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMessageBox>
#include <QSaveFile>
#include <QSet>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QToolButton>

#include <algorithm>
#include <cmath>
#include <memory>

namespace slopstudio {

namespace {

constexpr int kHealthIssueIdRole = Qt::UserRole + 10;
constexpr int kHealthIssueKindRole = Qt::UserRole + 11;
constexpr int kHealthIssueFixableRole = Qt::UserRole + 12;
constexpr int kHealthIsHeaderRole = Qt::UserRole + 14;
constexpr int kHealthIssueTitleRole = Qt::UserRole + 16;
constexpr int kHealthIssueDetailRole = Qt::UserRole + 17;
constexpr int kHealthIssueSeverityRole = Qt::UserRole + 18;
constexpr int kHealthScriptArchiveRole = Qt::UserRole + 21;
constexpr int kHealthScriptVirtualRole = Qt::UserRole + 22;

// The script file's identity for the cache: its path, size and time.
QString scriptFileStamp(const QString& path)
{
	const QFileInfo info(path);
	if (!info.isFile()) {
		return QStringLiteral("missing:%1").arg(path);
	}
	return QStringLiteral("%1:%2:%3").arg(path).arg(info.size()).arg(info.lastModified().toMSecsSinceEpoch());
}

bool writeScriptFile(const QString& path, const QString& text, QString* error)
{
	QDir().mkpath(QFileInfo(path).absolutePath());
	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly)) {
		*error = file.errorString();
		return false;
	}
	const QByteArray bytes = text.toUtf8();
	if (file.write(bytes) != bytes.size() || !file.commit()) {
		*error = file.errorString();
		return false;
	}
	return true;
}

QString scriptIssueDisplayTitle(const QString& code)
{
	if (code == QLatin1String("script-call-missing")) {
		return ApplicationShell::tr("Missing map script function");
	}
	if (code == QLatin1String("script-call-declared-only")) {
		return ApplicationShell::tr("Declared-only map script function");
	}
	if (code == QLatin1String("script-call-empty")) {
		return ApplicationShell::tr("Empty script call key");
	}
	if (code == QLatin1String("script-entity-missing")) {
		return ApplicationShell::tr("Script references missing entity");
	}
	if (code == QLatin1String("script-no-entry")) {
		return ApplicationShell::tr("Map script has no entry point");
	}
	if (code == QLatin1String("script-main-not-called")) {
		return ApplicationShell::tr("Namespaced main() is not called");
	}
	return code;
}

QString sanitizedVirtualRelativePath(const QString& virtualPath)
{
	QString clean = virtualPath;
	clean.replace(QLatin1Char('\\'), QLatin1Char('/'));
	while (clean.startsWith(QLatin1Char('/'))) {
		clean.remove(0, 1);
	}
	QStringList safe;
	for (const QString& part : clean.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
		if (part == QLatin1String(".") || part == QLatin1String("..")) {
			continue;
		}
		QString piece = part;
		piece.replace(QLatin1Char(':'), QLatin1Char('_'));
		safe << piece;
	}
	return safe.isEmpty() ? QStringLiteral("map.script") : safe.join(QLatin1Char('/'));
}

} // namespace

int ApplicationShell::selectedLevelIdTech4Light() const
{
	if (!levelMapIsIdTech4(m_levelMapDocument) || m_levelMapDocument.selectionKind != LevelMapSelectionKind::Entity) {
		return -1;
	}
	for (const LevelMapEntity& entity : m_levelMapDocument.entities) {
		if (entity.id == m_levelMapDocument.selectedObjectId) {
			return levelMapIdTech4EntityIsLight(entity) ? entity.id : -1;
		}
	}
	return -1;
}

void ApplicationShell::editLevelMapLightFromUi()
{
	const int lightId = selectedLevelIdTech4Light();
	const LevelMapEntity* light = nullptr;
	for (const LevelMapEntity& entity : m_levelMapDocument.entities) {
		if (entity.id == lightId) {
			light = &entity;
		}
	}
	if (!light) {
		statusBar()->showMessage(tr("Select one idTech4 light to edit it."), 6000);
		return;
	}
	const QString name = levelMapIdTech4EntityName(*light).isEmpty() ? QStringLiteral("entity:%1").arg(lightId) : levelMapIdTech4EntityName(*light);
	LevelLightDialog dialog(levelMapIdTech4LightSettings(*light), name, this);
	if (dialog.exec() != QDialog::Accepted) {
		return;
	}
	QString error;
	const quint64 before = m_levelMapDocument.revision;
	if (!applyLevelMapIdTech4Light(&m_levelMapDocument, lightId, dialog.settings(), &error)) {
		statusBar()->showMessage(tr("The light could not be changed: %1").arg(error), 8000);
		return;
	}
	if (m_levelMapDocument.revision == before) {
		statusBar()->showMessage(tr("The light already has those settings."), 4000);
		return;
	}
	recordActivity(tr("Level map light edited"), name, QStringLiteral("level-map"), OperationState::Completed, tr("Unsaved map edit"));
	refreshLevelMapWorkbench();
	statusBar()->showMessage(tr("Light %1 edited; Undo puts it back.").arg(name), 6000);
}

void ApplicationShell::refreshLevelCameraGuides()
{
	if (!m_levelMap3D) {
		return;
	}
	QVector<ModelViewport::GuideLines> guides;
	const bool quakeFamily = m_levelMapDocument.format == LevelMapFormat::QuakeMap || m_levelMapDocument.format == LevelMapFormat::Quake3Map;
	const auto vec = [](const LevelMapVec3& point) {
		return ModelVec3 {static_cast<float>(point.x), static_cast<float>(point.y), static_cast<float>(point.z)};
	};
	if (quakeFamily) {
		// Soft map bounds wireframe box when Show > Soft Bounds is enabled.
		if (m_levelMapShowSoftBounds && m_levelMapShowSoftBounds->isChecked()) {
			const LevelSoftBoundsOverlay bounds = levelMapSoftBoundsOverlay(m_levelMapDocument);
			if (bounds.valid && !bounds.edges.isEmpty()) {
				ModelViewport::GuideLines box;
				box.dashed = true;
				box.color = bounds.outsideCount > 0 ? QColor(245, 130, 68) : QColor(120, 185, 250);
				for (const auto& edge : bounds.edges) {
					box.segments.push_back({vec(edge[0]), vec(edge[1])});
				}
				guides.push_back(std::move(box));
			}
		}

		QSet<int> selected;
		for (const LevelMapSelectionRef& ref : std::as_const(m_levelMapDocument.selection)) {
			if (ref.kind == LevelMapSelectionKind::Entity) {
				selected.insert(ref.objectId);
			}
		}
		const bool showAllLights = m_levelMapShowLightRadii && m_levelMapShowLightRadii->isChecked();
		const bool showAngles = !m_levelMapShowEntityAngles || m_levelMapShowEntityAngles->isChecked();
		const bool isIdTech4 = levelMapIsIdTech4(m_levelMapDocument);
		for (const LevelMapEntity& entity : std::as_const(m_levelMapDocument.entities)) {
			const bool isSelected = selected.contains(entity.id);
			if (m_levelMapViewport && m_levelMapViewport->isHidden(LevelMapSelectionKind::Entity, entity.id)) {
				continue;
			}
			// idTech4 light volumes and spline curves (for selected entities).
			if (isIdTech4 && isSelected) {
				if (levelMapIdTech4EntityIsLight(entity)) {
					const LevelMapIdTech4LightVolume volume = levelMapIdTech4LightVolume(entity);
					if (volume.valid) {
						ModelViewport::GuideLines lines;
						lines.dashed = true;
						for (const auto& edge : volume.edges) {
							lines.segments.push_back({vec(edge[0]), vec(edge[1])});
						}
						guides.push_back(std::move(lines));
					}
				}
				const LevelMapIdTech4Curve curve = levelMapIdTech4EntityCurve(entity);
				if (curve.valid && curve.samples.size() >= 2) {
					ModelViewport::GuideLines lines;
					for (qsizetype index = 1; index < curve.samples.size(); ++index) {
						lines.segments.push_back({vec(curve.samples.at(index - 1)), vec(curve.samples.at(index))});
					}
					guides.push_back(std::move(lines));
				}
			}

			// Quake / Q2 / Q3 light falloff rings (selected lights always, or all when toggled).
			if (isSelected || showAllLights) {
				const LevelEntityLightRadius light = levelMapEntityLightRadius(entity);
				if (light.valid) {
					ModelViewport::GuideLines rings;
					rings.dashed = true;
					if (light.color.isValid()) {
						rings.color = light.color.lighter(120);
					}
					for (const auto& seg : levelLightRadiusSphereSegments(light.origin, light.radius, 24)) {
						rings.segments.push_back({vec(seg[0]), vec(seg[1])});
					}
					guides.push_back(std::move(rings));
				}
			}

			// Selected point-entity facing direction arrow in 3D.
			if (isSelected && showAngles && entity.origin.valid) {
				const LevelEntityHeading heading = levelMapEntityHeading(entity);
				if (heading.valid) {
					constexpr double kLen = 28.0;
					constexpr double kHead = 7.0;
					const LevelMapVec3 tip {entity.origin.x + heading.forward.x * kLen, entity.origin.y + heading.forward.y * kLen,
						entity.origin.z + heading.forward.z * kLen, true};
					LevelMapVec3 up = std::abs(heading.forward.z) < 0.9 ? LevelMapVec3 {0.0, 0.0, 1.0, true} : LevelMapVec3 {1.0, 0.0, 0.0, true};
					LevelMapVec3 side {
						heading.forward.y * up.z - heading.forward.z * up.y,
						heading.forward.z * up.x - heading.forward.x * up.z,
						heading.forward.x * up.y - heading.forward.y * up.x,
						true,
					};
					const double sLen = std::sqrt(side.x * side.x + side.y * side.y + side.z * side.z);
					if (sLen > 1e-6) {
						side.x /= sLen; side.y /= sLen; side.z /= sLen;
					}
					const LevelMapVec3 wingA {tip.x - heading.forward.x * kHead + side.x * 4.5, tip.y - heading.forward.y * kHead + side.y * 4.5,
						tip.z - heading.forward.z * kHead + side.z * 4.5, true};
					const LevelMapVec3 wingB {tip.x - heading.forward.x * kHead - side.x * 4.5, tip.y - heading.forward.y * kHead - side.y * 4.5,
						tip.z - heading.forward.z * kHead - side.z * 4.5, true};
					ModelViewport::GuideLines arrow;
					arrow.color = QColor(120, 210, 250);
					arrow.segments.push_back({vec(entity.origin), vec(tip)});
					arrow.segments.push_back({vec(tip), vec(wingA)});
					arrow.segments.push_back({vec(tip), vec(wingB)});
					guides.push_back(std::move(arrow));
				}
			}
		}
	}
	m_levelMap3D->setGuideLines(guides);
}

const LevelMapScriptReport* ApplicationShell::levelMapScriptReportNow()
{
	if (!levelMapIsIdTech4(m_levelMapDocument) || m_levelMapDocument.sourcePath.isEmpty()) {
		m_levelMapScriptReport.reset();
		m_levelMapScriptReportKey.clear();
		return nullptr;
	}
	// Kick off async base-package loading if the installation's .pk4s aren't loaded yet.
	if (m_levelBaseReadersKey != levelBaseReadersKey()) {
		refreshLevelBaseReaders();
	}

	QStringList stamps;
	stamps << m_levelMapDocument.sourcePath;
	stamps << QString::number(m_levelMapDocument.revision);
	stamps << scriptFileStamp(levelMapCompanionScriptPath(m_levelMapDocument.sourcePath));
	const QString gameFolder = levelMapScriptGameFolder(m_levelMapDocument.sourcePath);
	if (!gameFolder.isEmpty()) {
		const QDir root(gameFolder);
		QString worldScript;
		for (const LevelMapEntity& ent : m_levelMapDocument.entities) {
			if (ent.className.compare(QStringLiteral("worldspawn"), Qt::CaseInsensitive) == 0) {
				worldScript = levelMapIdTech4WorldspawnScriptKey(ent);
				break;
			}
		}
		for (const QString& rel : levelMapScriptCandidateVirtualPaths(m_levelMapDocument.sourcePath, worldScript)) {
			stamps << scriptFileStamp(root.filePath(rel));
		}
	}
	const PackageArchive& pkg = packageViewArchive();
	stamps << (pkg.isOpen() ? packageViewKey() : QString());
	stamps << m_levelBaseReadersKey;
	const QString key = stamps.join(QLatin1Char('|'));
	if (m_levelMapScriptReport && key == m_levelMapScriptReportKey) {
		return m_levelMapScriptReport.get();
	}

	const std::shared_ptr<const PackageArchiveReader> reader = levelMaterialReader(
		pkg.isOpen() ? std::make_shared<PackageArchive>(pkg) : nullptr);

	LevelMapScriptDiscoveryOptions discoverOptions;
	discoverOptions.mapPath = m_levelMapDocument.sourcePath;
	discoverOptions.archive = reader.get();
	discoverOptions.scanGameScripts = true;
	discoverOptions.scanDefFrameCalls = true;

	const LevelMapScriptDiscoveryResult discovered = levelMapDiscoverScripts(m_levelMapDocument, discoverOptions);
	m_levelMapScriptReport = std::make_shared<LevelMapScriptReport>(levelMapScriptReport(m_levelMapDocument, discovered.request));
	m_levelMapScriptReportKey = key;
	if (!discovered.error.isEmpty()) {
		statusBar()->showMessage(tr("The map script could not be read: %1").arg(discovered.error), 8000);
	}
	return m_levelMapScriptReport.get();
}

int ApplicationShell::levelMapScriptProblemCount()
{
	const LevelMapScriptReport* report = levelMapScriptReportNow();
	return report ? report->errorCount() + report->warningCount() : 0;
}

void ApplicationShell::appendLevelMapScriptHealth()
{
	const LevelMapScriptReport* report = levelMapScriptReportNow();
	if (!report || !m_levelMapValidation) {
		return;
	}
	const int problems = report->errorCount() + report->warningCount();
	const OperationState state = report->errorCount() > 0 ? OperationState::Failed
		: report->warningCount() > 0                     ? OperationState::Warning
														 : OperationState::Completed;
	const QString scriptName = !report->scriptVirtualPath.isEmpty()
		? report->scriptVirtualPath
		: QFileInfo(report->scriptPath).fileName();

	int companionFns = 0;
	for (const LevelMapScriptFunction& fn : report->functions) {
		if (fn.source == 0) {
			++companionFns;
		}
	}
	QString summary;
	if (!report->scriptFound) {
		summary = tr("MAP SCRIPT [%1]\nNo %2 found for this map. Open Map Script creates one.").arg(operationStateDisplayName(state), scriptName);
	} else {
		const QString sourceTag = report->scriptFromArchive ? tr(" (PK4)") : QString();
		const QString hookPart = report->animHooks.isEmpty()
			? QString()
			: tr(" · %1 anim hooks").arg(report->animHooks.size());
		summary = tr("MAP SCRIPT [%1]\n%2%3 · %4 fns · %5 calls%6 · %n problem(s)", nullptr, problems)
					  .arg(operationStateDisplayName(state), scriptName, sourceTag)
					  .arg(companionFns)
					  .arg(report->calls.size())
					  .arg(hookPart);
	}
	auto* header = new QListWidgetItem(summary);
	header->setData(Qt::UserRole + 2, operationStateId(state));
	header->setData(kHealthIsHeaderRole, true);
	header->setToolTip(report->scriptFromArchive
			? tr("%1\nArchive: %2\nDouble-click to open the Map Script workbench.").arg(report->scriptVirtualPath, QDir::toNativeSeparators(report->scriptArchivePath))
			: QDir::toNativeSeparators(report->scriptPath));
	header->setData(Qt::UserRole, QStringLiteral("script-workbench"));
	m_levelMapValidation->addItem(header);

	int shown = 0;
	for (const LevelMapScriptIssue& issue : report->issues) {
		if (issue.severity == LevelMapIssueSeverity::Info || issue.code == QStringLiteral("script-missing")) {
			continue;
		}
		if (shown++ >= 40) {
			auto* more = new QListWidgetItem(tr("%n further script problem(s) not listed.", nullptr, problems - shown + 1));
			more->setFlags(more->flags() & ~Qt::ItemIsEnabled);
			m_levelMapValidation->addItem(more);
			break;
		}
		const bool isErr = issue.severity == LevelMapIssueSeverity::Error;
		auto* item = new QListWidgetItem(
			studioIcon(isErr ? QStringLiteral("error") : QStringLiteral("warning"), isErr ? StudioIconTone::Danger : StudioIconTone::Warning),
			tr("  %1 %2").arg(issue.code, issue.message));
		// An issue about an entity selects it; one about the script opens it there.
		if (issue.entityId >= 0) {
			item->setData(Qt::UserRole, QStringLiteral("entity:%1").arg(issue.entityId));
		} else if (!issue.path.isEmpty()) {
			item->setData(Qt::UserRole, QStringLiteral("script:%1:%2:%3").arg(issue.path).arg(issue.line).arg(issue.column));
			if (issue.path == report->scriptPath && report->scriptFromArchive) {
				item->setData(kHealthScriptArchiveRole, report->scriptArchivePath);
				item->setData(kHealthScriptVirtualRole, report->scriptVirtualPath);
			}
		}
		item->setData(Qt::UserRole + 2, operationStateId(isErr ? OperationState::Failed : OperationState::Warning));
		item->setData(kHealthIssueKindRole, issue.code);
		item->setData(kHealthIssueTitleRole, scriptIssueDisplayTitle(issue.code));
		item->setData(kHealthIssueDetailRole, issue.message);
		item->setData(kHealthIssueSeverityRole, static_cast<int>(issue.severity));
		if (issue.canCreateFunction && !issue.functionName.isEmpty() && !report->scriptFromArchive) {
			item->setData(kHealthIssueIdRole, QStringLiteral("script-fix:%1").arg(issue.functionName));
			item->setData(kHealthIssueFixableRole, true);
			item->setToolTip(tr("%1\nQuick fix: Create function stub %2 in map script.").arg(issue.message, issue.functionName));
		} else {
			item->setToolTip(issue.message);
		}
		m_levelMapValidation->addItem(item);
	}
}

bool ApplicationShell::openLevelMapScriptSelector(const QString& selector)
{
	if (selector == QStringLiteral("script-workbench")) {
		toggleLevelScriptWorkbench(true);
		return true;
	}
	if (!selector.startsWith(QStringLiteral("script:"))) {
		return false;
	}
	// script:<path>[:<line>:<column>]; the path itself may hold a drive colon.
	QString rest = selector.mid(7);
	int line = 1;
	int column = 1;
	const QStringList parts = rest.split(QLatin1Char(':'));
	if (parts.size() >= 3) {
		bool lineOk = false;
		bool columnOk = false;
		const int parsedLine = parts.at(parts.size() - 2).toInt(&lineOk);
		const int parsedColumn = parts.last().toInt(&columnOk);
		if (lineOk && columnOk) {
			line = std::max(1, parsedLine);
			column = std::max(1, parsedColumn);
			rest = parts.mid(0, parts.size() - 2).join(QLatin1Char(':'));
		}
	}
	const LevelMapScriptReport* report = levelMapScriptReportNow();
	if (report && report->scriptFromArchive && rest == report->scriptPath) {
		return openLevelMapScriptLocation(rest, report->scriptArchivePath, report->scriptVirtualPath, line, column);
	}
	return openLevelMapScriptLocation(rest, QString(), QString(), line, column);
}

bool ApplicationShell::openLevelMapScriptLocation(const QString& path, const QString& archivePath, const QString& virtualPath, int line, int column)
{
	const int targetLine = std::max(1, line);
	const int targetColumn = std::max(1, column);
	if (archivePath.isEmpty() && !path.isEmpty() && QFileInfo(path).isFile()) {
		return openCodeFileAt(path, targetLine, targetColumn);
	}

	// Read from mounted packages or directly from archivePath into a temporary session copy.
	const QString lookupPath = !virtualPath.isEmpty() ? virtualPath : path;
	QByteArray bytes;
	QString readError;
	bool loaded = false;

	const PackageArchive& pkg = packageViewArchive();
	if (const std::shared_ptr<const PackageArchiveReader> reader = levelMaterialReader(
			pkg.isOpen() ? std::make_shared<PackageArchive>(pkg) : nullptr)) {
		if (!lookupPath.isEmpty() && reader->readEntryBytes(lookupPath, &bytes, &readError)) {
			loaded = true;
		}
	}
	if (!loaded && !archivePath.isEmpty() && !lookupPath.isEmpty()) {
		PackageArchive direct;
		if (direct.load(archivePath, &readError) && direct.readEntryBytes(lookupPath, &bytes, &readError)) {
			loaded = true;
		}
	}
	if (!loaded) {
		if (!path.isEmpty() && QFileInfo(path).isFile()) {
			return openCodeFileAt(path, targetLine, targetColumn);
		}
		statusBar()->showMessage(tr("Could not open %1: %2").arg(lookupPath, readError.isEmpty() ? tr("file not found") : readError), 8000);
		return false;
	}

	QString baseDir;
	if (m_sessionCopies && m_sessionCopies->isValid()) {
		baseDir = QDir(m_sessionCopies->path()).filePath(QStringLiteral("idtech4-scripts"));
	} else {
		auto tempDir = std::make_shared<QTemporaryDir>();
		if (!tempDir->isValid()) {
			statusBar()->showMessage(tr("Could not create a temporary copy folder for %1.").arg(lookupPath), 8000);
			return false;
		}
		baseDir = tempDir->path();
		m_packageCopyLeases.push_back(std::move(tempDir));
	}

	const QString copyPath = QDir(baseDir).filePath(sanitizedVirtualRelativePath(lookupPath));
	QDir().mkpath(QFileInfo(copyPath).absolutePath());
	bool needsWrite = true;
	if (QFile existing(copyPath); existing.exists() && existing.size() == bytes.size() && existing.open(QIODevice::ReadOnly)) {
		needsWrite = existing.readAll() != bytes;
	}
	if (needsWrite) {
		QSaveFile out(copyPath);
		if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate) || out.write(bytes) != bytes.size() || !out.commit()) {
			statusBar()->showMessage(tr("Could not write temporary script copy: %1").arg(out.errorString()), 8000);
			return false;
		}
	}
	const bool opened = openCodeFileAt(copyPath, targetLine, targetColumn);
	if (opened && !archivePath.isEmpty()) {
		statusBar()->showMessage(tr("Opened %1 from %2 (read-only package copy).").arg(lookupPath, QFileInfo(archivePath).fileName()), 6000);
	}
	return opened;
}

void ApplicationShell::openLevelMapScript()
{
	if (!levelMapIsIdTech4(m_levelMapDocument)) {
		statusBar()->showMessage(tr("Map scripts belong to idTech4 maps (Doom 3, Quake 4, Prey and The Dark Mod)."), 6000);
		return;
	}
	if (m_levelMapDocument.sourcePath.isEmpty()) {
		statusBar()->showMessage(tr("Save the map first: its script is discovered from the map's game folder or beside it."), 6000);
		return;
	}
	const LevelMapScriptReport* report = levelMapScriptReportNow();
	if (report && report->scriptFound) {
		int line = 1;
		int col = 1;
		if (!report->startFunctions.isEmpty() && report->startFunctions.first() < report->functions.size()) {
			const LevelMapScriptFunction& fn = report->functions.at(report->startFunctions.first());
			if (fn.source == 0) {
				line = std::max(1, fn.line);
				col = std::max(1, fn.column);
			}
		} else if (report->hasMain()) {
			line = std::max(1, report->functions.at(report->mainFunction).line);
		}
		openLevelMapScriptLocation(report->scriptPath, report->scriptArchivePath, report->scriptVirtualPath, line, col);
		return;
	}

	const QString scriptPath = levelMapCompanionScriptPath(m_levelMapDocument.sourcePath);
	const auto answer = QMessageBox::question(this, tr("Create Map Script"),
		tr("%1 has no script yet. Create %2 beside it, with an empty main function the map starts?")
			.arg(QFileInfo(m_levelMapDocument.sourcePath).fileName(), QFileInfo(scriptPath).fileName()),
		QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Yes);
	if (answer != QMessageBox::Yes) {
		return;
	}
	const LevelMapScriptTemplate made = levelMapScriptTemplate(m_levelMapDocument.sourcePath, &m_levelMapDocument);
	QString error;
	if (!writeScriptFile(scriptPath, made.text, &error)) {
		statusBar()->showMessage(tr("The map script could not be written: %1").arg(error), 8000);
		return;
	}
	// A namespaced main runs only when worldspawn names it: one undoable key.
	QString addedKey;
	if (!made.worldspawnKey.isEmpty() && !made.mainFunction.isEmpty()) {
		for (const LevelMapEntity& entity : m_levelMapDocument.entities) {
			if (entity.className.compare(QStringLiteral("worldspawn"), Qt::CaseInsensitive) == 0) {
				if (setLevelMapEntityProperty(&m_levelMapDocument, entity.id, made.worldspawnKey, made.mainFunction, &error)) {
					addedKey = made.worldspawnKey;
				}
				break;
			}
		}
	}
	m_levelMapScriptReport.reset();
	refreshLevelMapWorkbench();
	openCodeFileAt(scriptPath, std::max(1, made.line), std::max(1, made.column));
	statusBar()->showMessage(addedKey.isEmpty()
			? tr("Created %1.").arg(QDir::toNativeSeparators(scriptPath))
			: tr("Created %1; worldspawn's %2 key now starts its main function.").arg(QDir::toNativeSeparators(scriptPath), addedKey),
		8000);
}

void ApplicationShell::openLevelMapScriptCall(int entityId, const QString& key)
{
	const LevelMapScriptReport* report = levelMapScriptReportNow();
	if (!report) {
		return;
	}
	for (const int index : report->callsOfEntity(entityId)) {
		const LevelMapScriptCall& call = report->calls.at(index);
		if (call.key.compare(key, Qt::CaseInsensitive) == 0 && call.resolved && (!call.path.isEmpty() || !call.virtualPath.isEmpty())) {
			openLevelMapScriptLocation(call.path, call.archivePath, call.virtualPath, std::max(1, call.line), std::max(1, call.column));
			return;
		}
	}
	statusBar()->showMessage(tr("No script function answers this key."), 6000);
}

void ApplicationShell::createLevelMapScriptFunction(int entityId, const QString& key)
{
	const LevelMapScriptReport* report = levelMapScriptReportNow();
	if (!report || m_levelMapDocument.sourcePath.isEmpty()) {
		return;
	}
	QString functionName;
	for (const int index : report->callsOfEntity(entityId)) {
		const LevelMapScriptCall& call = report->calls.at(index);
		if (call.key.compare(key, Qt::CaseInsensitive) == 0 && call.canCreateFunction) {
			functionName = call.value.trimmed();
		}
	}
	if (functionName.isEmpty()) {
		statusBar()->showMessage(tr("This key names nothing a map script function can be made for."), 6000);
		return;
	}
	createLevelMapScriptFunctionNamed(functionName);
}

void ApplicationShell::createLevelMapScriptFunctionNamed(const QString& functionName)
{
	const QString trimmed = functionName.trimmed();
	if (trimmed.isEmpty() || !levelMapIsIdTech4(m_levelMapDocument) || m_levelMapDocument.sourcePath.isEmpty()) {
		return;
	}
	const LevelMapScriptReport* report = levelMapScriptReportNow();
	if (report && report->scriptFromArchive) {
		statusBar()->showMessage(tr("The map script is inside a read-only .pk4 archive. Extract it to a loose file before adding stubs."), 8000);
		return;
	}
	const QString scriptPath = (report && report->scriptFound && !report->scriptPath.isEmpty() && QFileInfo(report->scriptPath).isFile())
		? report->scriptPath
		: levelMapCompanionScriptPath(m_levelMapDocument.sourcePath);

	QString text;
	QString error;
	bool exists = false;
	if (QFile file(scriptPath); file.exists()) {
		if (!file.open(QIODevice::ReadOnly)) {
			statusBar()->showMessage(tr("The map script could not be read: %1").arg(file.errorString()), 8000);
			return;
		}
		text = QString::fromUtf8(file.readAll());
		exists = true;
	}
	if (!exists) {
		text = levelMapScriptTemplate(m_levelMapDocument.sourcePath, &m_levelMapDocument).text;
	}
	const LevelMapScriptEdit edit = levelMapScriptAddFunction(text, trimmed);
	if (!edit.succeeded) {
		statusBar()->showMessage(edit.error, 8000);
		return;
	}
	if ((edit.changed || !exists) && !writeScriptFile(scriptPath, edit.text, &error)) {
		statusBar()->showMessage(tr("The map script could not be written: %1").arg(error), 8000);
		return;
	}
	m_levelMapScriptReport.reset();
	refreshLevelMapWorkbench();
	openCodeFileAt(scriptPath, std::max(1, edit.line), std::max(1, edit.column));
	statusBar()->showMessage(edit.alreadyDefined ? tr("%1 is already defined.").arg(trimmed)
												 : tr("Added %1 to %2.").arg(trimmed, QFileInfo(scriptPath).fileName()),
		6000);
}

void ApplicationShell::promptCreateLevelMapScriptFunction()
{
	if (!levelMapIsIdTech4(m_levelMapDocument) || m_levelMapDocument.sourcePath.isEmpty()) {
		statusBar()->showMessage(tr("Open a saved idTech4 map to add a map script function."), 6000);
		return;
	}
	const LevelMapScriptReport* report = levelMapScriptReportNow();
	if (report && report->scriptFromArchive) {
		statusBar()->showMessage(tr("This script lives inside a read-only .pk4 archive."), 6000);
		return;
	}
	QString suggestion = levelMapScriptNamespaceName(m_levelMapDocument.sourcePath) + QStringLiteral("::onTrigger");
	if (report && !report->functions.isEmpty()) {
		for (const LevelMapScriptFunction& fn : report->functions) {
			if (fn.source == 0 && fn.qualifiedName.contains(QStringLiteral("::"))) {
				const qsizetype sep = fn.qualifiedName.lastIndexOf(QStringLiteral("::"));
				suggestion = fn.qualifiedName.left(sep + 2) + QStringLiteral("onTrigger");
				break;
			}
		}
	}
	bool ok = false;
	const QString name = QInputDialog::getText(this, tr("Add Map Script Function"),
		tr("Function name (for example map_level::openDoor):"), QLineEdit::Normal, suggestion, &ok);
	if (ok && !name.trimmed().isEmpty()) {
		createLevelMapScriptFunctionNamed(name.trimmed());
	}
}

void ApplicationShell::assignLevelMapScriptCallToSelection(const QString& qualifiedName)
{
	const QString fn = qualifiedName.trimmed();
	if (fn.isEmpty() || !levelMapIsIdTech4(m_levelMapDocument)) {
		return;
	}
	const QVector<int> ids = selectedLevelMapEntityIds();
	if (ids.isEmpty()) {
		statusBar()->showMessage(tr("Select an entity in the map first to assign its call key to %1.").arg(fn), 6000);
		return;
	}
	const int entityId = ids.first();
	QString key = QStringLiteral("call");
	for (const LevelMapEntity& ent : m_levelMapDocument.entities) {
		if (ent.id == entityId && ent.className.compare(QStringLiteral("worldspawn"), Qt::CaseInsensitive) == 0) {
			// Pick the first free worldspawn call key if `call` is already used.
			QSet<QString> used;
			for (const LevelMapProperty& p : ent.properties) {
				used.insert(p.key.toLower());
			}
			if (used.contains(QStringLiteral("call"))) {
				for (int n = 2; n < 32; ++n) {
					const QString candidate = QStringLiteral("call%1").arg(n);
					if (!used.contains(candidate)) {
						key = candidate;
						break;
					}
				}
			}
			break;
		}
	}
	QString error;
	if (!setLevelMapEntityProperty(&m_levelMapDocument, entityId, key, fn, &error)) {
		statusBar()->showMessage(tr("Could not assign %1: %2").arg(key, error), 6000);
		return;
	}
	recordActivity(tr("Assigned map script call"), QStringLiteral("entity:%1 %2=%3").arg(entityId).arg(key, fn),
		QStringLiteral("level-map"), OperationState::Completed, tr("Unsaved map edit"));
	refreshLevelMapWorkbench();
	statusBar()->showMessage(tr("Set entity #%1 %2 = %3 (Undo reverses it).").arg(entityId).arg(key, fn), 6000);
}

void ApplicationShell::selectLevelMapEntitiesFromScript(const QVector<int>& entityIds, bool frame)
{
	QVector<LevelMapSelectionRef> refs;
	refs.reserve(entityIds.size());
	for (int id : entityIds) {
		const LevelMapSelectionRef ref {LevelMapSelectionKind::Entity, id};
		if (levelMapObjectExists(m_levelMapDocument, ref)) {
			refs.push_back(ref);
		}
	}
	if (refs.isEmpty()) {
		statusBar()->showMessage(tr("None of those entities exist in the open map."), 4000);
		return;
	}
	QString error;
	if (!setLevelMapUserSelection(refs, &error)) {
		statusBar()->showMessage(error, 5000);
		return;
	}
	setMode(StudioMode::Levels);
	refreshLevelMapWorkbench();
	if (frame) {
		frameLevelMapSelection();
	}
	statusBar()->showMessage(refs.size() == 1
			? tr("Selected entity #%1 from map script.").arg(refs.first().objectId)
			: tr("Selected %1 entities from map script.").arg(refs.size()),
		4000);
}

void ApplicationShell::exportLevelScriptGraphSvgFromUi()
{
	if (!m_levelScriptWorkbench) {
		return;
	}
	const QString baseName = QFileInfo(m_levelMapDocument.sourcePath).completeBaseName();
	const QString suggestedDir = QFileInfo(m_levelMapDocument.sourcePath).isFile()
		? QFileInfo(m_levelMapDocument.sourcePath).absolutePath()
		: m_settings.currentProjectPath();
	const QString suggested = QDir(suggestedDir).filePath(
		QStringLiteral("%1-script-flow.svg").arg(baseName.isEmpty() ? QStringLiteral("map") : baseName));
	const QString outPath = QFileDialog::getSaveFileName(this, tr("Export Map Script Flow Chart (SVG)"),
		suggested, tr("Scalable Vector Graphics (*.svg);;All Files (*)"));
	if (outPath.isEmpty()) {
		return;
	}
	QString error;
	const bool dark = !currentStudioTheme().light;
	if (!m_levelScriptWorkbench->exportSvgToFile(outPath, dark, &error)) {
		statusBar()->showMessage(tr("Could not export SVG: %1").arg(error), 8000);
		return;
	}
	recordActivity(tr("Exported map script flow chart"), QDir::toNativeSeparators(outPath),
		QStringLiteral("level-map"), OperationState::Completed, tr("SVG diagram"));
	statusBar()->showMessage(tr("Exported script flow chart to %1.").arg(QDir::toNativeSeparators(outPath)), 6000);
}

void ApplicationShell::refreshLevelScriptWorkbench()
{
	const bool isId4 = levelMapIsIdTech4(m_levelMapDocument);
	if (m_levelMapScriptButtonAction) {
		m_levelMapScriptButtonAction->setVisible(isId4);
	}
	if (!isId4) {
		if (m_levelScriptWorkbench && m_levelScriptWorkbench->isVisible()) {
			toggleLevelScriptWorkbench(false);
		}
		if (m_levelScriptWorkbench) {
			m_levelScriptWorkbench->clearData();
		}
		return;
	}

	const LevelMapScriptReport* report = levelMapScriptReportNow();
	if (m_levelMapScriptButton) {
		const int problems = report ? (report->errorCount() + report->warningCount()) : 0;
		const QString label = problems > 0 ? tr("Script (%1)").arg(problems) : tr("Script");
		m_levelMapScriptButton->setText(label);
		const StudioIconTone tone = (report && report->errorCount() > 0) ? StudioIconTone::Danger
			: (problems > 0)                                             ? StudioIconTone::Warning
																		 : StudioIconTone::Normal;
		m_levelMapScriptButton->setIcon(studioIcon(QStringLiteral("code"), tone));
	}

	if (!m_levelScriptWorkbench) {
		return;
	}
	if (m_levelScriptWorkbench->isVisible()) {
		if (report) {
			m_levelScriptWorkbench->setData(&m_levelMapDocument, *report);
			if (m_levelMapDocument.selectionKind == LevelMapSelectionKind::Entity && m_levelMapDocument.selectedObjectId >= 0) {
				m_levelScriptWorkbench->syncMapSelection(m_levelMapDocument.selectedObjectId);
			}
		} else {
			m_levelScriptWorkbench->clearData();
		}
	}
}

void ApplicationShell::toggleLevelScriptWorkbench(bool visible)
{
	if (!m_levelScriptWorkbench || !m_levelCentreSplitter || !m_levelViewsHost) {
		return;
	}
	const bool show = visible && levelMapIsIdTech4(m_levelMapDocument);
	if (show) {
		setMode(StudioMode::Levels);
	}
	if (!show && m_levelScriptWorkbench->expanded()) {
		m_levelScriptWorkbench->setExpanded(false);
		m_levelViewsHost->show();
	}
	m_levelScriptWorkbench->setVisible(show);
	if (m_levelMapScriptButton) {
		const QSignalBlocker blocker(m_levelMapScriptButton);
		m_levelMapScriptButton->setChecked(show);
	}
	if (m_commands) {
		if (QAction* act = m_commands->action(QStringLiteral("map.toggleMapScript"))) {
			const QSignalBlocker blocker(act);
			act->setChecked(show);
		}
	}
	if (show) {
		if (const LevelMapScriptReport* report = levelMapScriptReportNow()) {
			m_levelScriptWorkbench->setData(&m_levelMapDocument, *report);
			if (m_levelMapDocument.selectionKind == LevelMapSelectionKind::Entity && m_levelMapDocument.selectedObjectId >= 0) {
				m_levelScriptWorkbench->syncMapSelection(m_levelMapDocument.selectedObjectId);
			}
		}
		const int totalH = std::max(400, m_levelCentreSplitter->height());
		const QList<int> sizes = m_levelCentreSplitter->sizes();
		if (sizes.size() == 2 && sizes.at(1) < 160) {
			m_levelCentreSplitter->setSizes({totalH / 2, totalH - totalH / 2});
		}
	}
}

void ApplicationShell::showLevelScriptWorkbenchForEntity(int entityId)
{
	if (!levelMapIsIdTech4(m_levelMapDocument) || entityId < 0) {
		return;
	}
	toggleLevelScriptWorkbench(true);
	if (m_levelScriptWorkbench) {
		m_levelScriptWorkbench->focusEntity(entityId);
	}
}

void ApplicationShell::showLevelScriptWorkbenchForFunction(const QString& qualifiedName)
{
	if (!levelMapIsIdTech4(m_levelMapDocument) || qualifiedName.trimmed().isEmpty()) {
		return;
	}
	toggleLevelScriptWorkbench(true);
	if (m_levelScriptWorkbench) {
		m_levelScriptWorkbench->focusFunction(qualifiedName.trimmed());
	}
}

} // namespace slopstudio
