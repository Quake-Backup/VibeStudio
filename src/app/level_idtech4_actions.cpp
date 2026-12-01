// idTech4 map scripts on the Levels page: the report behind the Health
// section and the inspector's script actions, and Open Map Script. The
// script itself is read and changed through core/level_map_script.h; this
// file only puts it in front of the user.

#include "app/application_shell.h"
#include "app/level_light_dialog.h"
#include "app/map_viewport.h"
#include "app/model_viewport.h"

#include "core/level_idtech4.h"
#include "core/level_map_script.h"
#include "core/level_viewport_overlays.h"
#include "core/operation_state.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMessageBox>
#include <QSaveFile>
#include <QSet>
#include <QStatusBar>

namespace slopstudio {

namespace {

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
	const QString scriptPath = levelMapCompanionScriptPath(m_levelMapDocument.sourcePath);
	const QString key = QStringLiteral("%1|%2|%3").arg(m_levelMapDocument.sourcePath).arg(m_levelMapDocument.revision).arg(scriptFileStamp(scriptPath));
	if (m_levelMapScriptReport && key == m_levelMapScriptReportKey) {
		return m_levelMapScriptReport.get();
	}
	LevelMapScriptRequest request;
	QString error;
	request.scriptExists = levelMapReadCompanionScript(m_levelMapDocument.sourcePath, &request.scriptText, &error);
	m_levelMapScriptReport = std::make_shared<LevelMapScriptReport>(levelMapScriptReport(m_levelMapDocument, request));
	m_levelMapScriptReportKey = key;
	if (!error.isEmpty()) {
		statusBar()->showMessage(tr("The map script could not be read: %1").arg(error), 8000);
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
	const QString scriptName = QFileInfo(report->scriptPath).fileName();
	QString summary;
	if (!report->scriptFound) {
		summary = tr("MAP SCRIPT [%1]\nNo %2 beside the map. Open Map Script creates one.").arg(operationStateDisplayName(state), scriptName);
	} else {
		summary = tr("MAP SCRIPT [%1]\n%2: %n problem(s)", nullptr, problems).arg(operationStateDisplayName(state), scriptName);
	}
	auto* header = new QListWidgetItem(summary);
	header->setData(Qt::UserRole + 2, operationStateId(state));
	header->setToolTip(QDir::toNativeSeparators(report->scriptPath));
	if (report->scriptFound) {
		header->setData(Qt::UserRole, QStringLiteral("script:%1").arg(report->scriptPath));
	}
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
		auto* item = new QListWidgetItem(tr("  %1 %2").arg(issue.code, issue.message));
		// An issue about an entity selects it; one about the script opens it there.
		if (issue.entityId >= 0) {
			item->setData(Qt::UserRole, QStringLiteral("entity:%1").arg(issue.entityId));
		} else if (!issue.path.isEmpty()) {
			item->setData(Qt::UserRole, QStringLiteral("script:%1:%2:%3").arg(issue.path).arg(issue.line).arg(issue.column));
		}
		item->setData(Qt::UserRole + 2, operationStateId(issue.severity == LevelMapIssueSeverity::Error ? OperationState::Failed : OperationState::Warning));
		m_levelMapValidation->addItem(item);
	}
}

bool ApplicationShell::openLevelMapScriptSelector(const QString& selector)
{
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
	openCodeFileAt(rest, line, column);
	return true;
}

void ApplicationShell::openLevelMapScript()
{
	if (!levelMapIsIdTech4(m_levelMapDocument)) {
		statusBar()->showMessage(tr("Map scripts belong to idTech4 maps (Doom 3, Quake 4, Prey and The Dark Mod)."), 6000);
		return;
	}
	if (m_levelMapDocument.sourcePath.isEmpty()) {
		statusBar()->showMessage(tr("Save the map first: its script is the file of the same name beside it."), 6000);
		return;
	}
	const QString scriptPath = levelMapCompanionScriptPath(m_levelMapDocument.sourcePath);
	if (QFileInfo(scriptPath).isFile()) {
		const LevelMapScriptReport* report = levelMapScriptReportNow();
		int line = 1;
		if (report && report->hasMain()) {
			line = std::max(1, report->functions.at(report->mainFunction).line);
		}
		openCodeFileAt(scriptPath, line, 1);
		return;
	}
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
		if (call.key.compare(key, Qt::CaseInsensitive) == 0 && call.resolved && !call.path.isEmpty()) {
			openCodeFileAt(call.path, std::max(1, call.line), std::max(1, call.column));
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
	const QString scriptPath = levelMapCompanionScriptPath(m_levelMapDocument.sourcePath);
	QString text;
	QString error;
	const bool exists = levelMapReadCompanionScript(m_levelMapDocument.sourcePath, &text, &error);
	if (!error.isEmpty()) {
		statusBar()->showMessage(tr("The map script could not be read: %1").arg(error), 8000);
		return;
	}
	if (!exists) {
		text = levelMapScriptTemplate(m_levelMapDocument.sourcePath, &m_levelMapDocument).text;
	}
	const LevelMapScriptEdit edit = levelMapScriptAddFunction(text, functionName);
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
	statusBar()->showMessage(edit.alreadyDefined ? tr("%1 is already defined.").arg(functionName)
												 : tr("Added %1 to %2.").arg(functionName, QFileInfo(scriptPath).fileName()),
		6000);
}

} // namespace slopstudio
