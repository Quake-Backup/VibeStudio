// Code > Build, single compiler runs as build results, and what a Code save
// tells the other pages that read the same file.
//
// Code > Build (Ctrl+Shift+B, and Build on the Code toolbar) finds the QuakeC
// progs.src nearest above the open file and runs the Build page's QuakeC
// pipeline on it in the background, so the Code page stays shown; F4 then steps
// through its problems into the files and lines they name. The compile is the
// shared pipeline's (core/build_pipeline.cpp), so program trust, logs,
// manifests, Problems and Run Last Build behave as they do for a map. Workflow
// reference: Visual Studio Code's Run Build Task (Ctrl+Shift+B) and its
// problem list; original Qt implementation over SlopStudio's pipelines.

#include "app/application_shell.h"
#include "app/fx_workbench.h"
#include "app/material_workbench.h"
#include "app/studio_actions.h"
#include "app/studio_layout.h"
#include "core/compiler_profiles.h"

#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QSignalBlocker>
#include <QStatusBar>
#include <QTabWidget>
#include <QThread>
#include <QToolBar>
#include <QToolButton>

namespace slopstudio {

namespace {

QString cleanAbsolute(const QString& path)
{
	return path.trimmed().isEmpty() ? QString() : QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}

bool samePath(const QString& left, const QString& right)
{
	if (left.trimmed().isEmpty() || right.trimmed().isEmpty()) {
		return false;
	}
#if defined(Q_OS_WIN)
	return cleanAbsolute(left).compare(cleanAbsolute(right), Qt::CaseInsensitive) == 0;
#else
	return cleanAbsolute(left) == cleanAbsolute(right);
#endif
}

// `path` is `folder` or lies inside it.
bool pathInside(const QString& path, const QString& folder)
{
	const QString base = cleanAbsolute(folder);
	const QString candidate = cleanAbsolute(path);
	if (base.isEmpty() || candidate.isEmpty()) {
		return false;
	}
#if defined(Q_OS_WIN)
	const Qt::CaseSensitivity sensitivity = Qt::CaseInsensitive;
#else
	const Qt::CaseSensitivity sensitivity = Qt::CaseSensitive;
#endif
	return candidate.compare(base, sensitivity) == 0 || candidate.startsWith(base.endsWith(QLatin1Char('/')) ? base : base + QLatin1Char('/'), sensitivity);
}

bool extensionListed(const QStringList& extensions, const QString& path)
{
	if (extensions.isEmpty()) {
		return true;
	}
	const QString suffix = QFileInfo(path).suffix();
	for (QString extension : extensions) {
		if (extension.startsWith(QLatin1Char('.'))) {
			extension.remove(0, 1);
		}
		if (extension.compare(suffix, Qt::CaseInsensitive) == 0) {
			return true;
		}
	}
	return false;
}

} // namespace

void ApplicationShell::registerCodeBuildCommands()
{
	StudioCommandRegistration build;
	build.commandId = QStringLiteral("code.build");
	build.group = StudioCommandGroup::Build;
	build.label = tr("Build &QuakeC Progs");
	build.statusTip = tr("Compile the progs.src nearest above the open file in the background, staying on the Code page; F4 then steps through its problems.");
	build.iconName = QStringLiteral("hammer");
	build.handler = [this]() {
		runCodeBuild();
	};
	m_commands->registerCommand(build);
}

void ApplicationShell::addCodeBuildTools(QToolBar* toolBar)
{
	if (!toolBar) {
		return;
	}
	auto* build = createToolButton(QStringLiteral("hammer"), tr("Build"),
		tr("Compile the QuakeC progs.src nearest above the open file without leaving this page. F4 then steps through its problems."));
	build->setObjectName(QStringLiteral("codeBuild"));
	build->setAccessibleName(tr("Build QuakeC progs"));
	build->setAccessibleDescription(tr("Compiles the progs.src nearest above the open file in the background with the Build page's QuakeC pipeline."));
	connect(build, &QToolButton::clicked, this, [this]() {
		runCodeBuild();
	});
	toolBar->addWidget(build);
}

QString ApplicationShell::nearestQuakeCProgsSource(const QString& path) const
{
	if (path.trimmed().isEmpty()) {
		return {};
	}
	const QFileInfo info(path);
	if (info.isFile() && info.suffix().compare(QStringLiteral("src"), Qt::CaseInsensitive) == 0) {
		return cleanAbsolute(info.absoluteFilePath());
	}
	QDir folder(info.isDir() ? info.absoluteFilePath() : info.absolutePath());
	const QString project = cleanAbsolute(m_settings.currentProjectPath());
	// Inside a project the walk stops at its root; outside one, a few folders up.
	const bool insideProject = !project.isEmpty() && pathInside(folder.absolutePath(), project);
	for (int depth = 0; depth < 32; ++depth) {
		const QStringList sources = folder.entryList({QStringLiteral("*.src")}, QDir::Files, QDir::Name | QDir::IgnoreCase);
		for (const QString& name : sources) {
			if (name.compare(QStringLiteral("progs.src"), Qt::CaseInsensitive) == 0) {
				return cleanAbsolute(folder.filePath(name));
			}
		}
		// csprogs.src, qwprogs.src or menu.src when the folder has no progs.src.
		if (!sources.isEmpty()) {
			return cleanAbsolute(folder.filePath(sources.first()));
		}
		if ((insideProject && samePath(folder.absolutePath(), project)) || (!insideProject && depth >= 3) || !folder.cdUp()) {
			break;
		}
	}
	return {};
}

void ApplicationShell::runCodeBuild()
{
	if (m_buildPipelineThread) {
		statusBar()->showMessage(tr("A build is already running; its problems are listed when it finishes."), 6000);
		return;
	}
	if (!m_buildPipelineChoice || !m_buildPipelineInput) {
		return;
	}
	const QString start = m_codeFilePath.isEmpty() ? m_settings.currentProjectPath() : m_codeFilePath;
	const QString source = nearestQuakeCProgsSource(start);
	if (source.isEmpty()) {
		statusBar()->showMessage(m_codeFilePath.isEmpty()
				? tr("Open a QuakeC file, or a project with a progs.src, to build its progs.")
				: tr("No progs.src was found beside %1 or in the folders above it.").arg(QFileInfo(m_codeFilePath).fileName()),
			8000);
		return;
	}

	// The pipeline the Build page has chosen when it reads .src files, else the
	// QuakeC pipeline of the compiler found on this machine (FTEQCC first).
	refreshBuildPipelineChoices();
	QString pipelineId;
	BuildPipelineDescriptor current;
	if (buildPipelineForId(m_buildPipelineChoice->currentData().toString(), projectBuildPipelinesForBuild(), &current)
		&& !current.inputExtensions.isEmpty() && extensionListed(current.inputExtensions, source)) {
		pipelineId = current.id;
	} else {
		const CompilerRegistrySummary registry = projectCompilerRegistry();
		const auto found = [&registry](const QString& toolId) {
			for (const CompilerToolDiscovery& tool : registry.tools) {
				if (tool.descriptor.id == toolId) {
					return tool.executableAvailable;
				}
			}
			return false;
		};
		pipelineId = !found(QStringLiteral("fteqcc")) && found(QStringLiteral("gmqcc")) ? QStringLiteral("quakec-gmqcc") : QStringLiteral("quakec-progs");
	}
	const int index = m_buildPipelineChoice->findData(pipelineId);
	if (index < 0) {
		statusBar()->showMessage(tr("The QuakeC pipeline %1 is not available.").arg(pipelineId), 6000);
		return;
	}
	{
		const QSignalBlocker blocker(m_buildPipelineChoice);
		m_buildPipelineChoice->setCurrentIndex(index);
	}
	// The input is now the user's own choice, not the map open in Levels.
	m_buildInputFollowsMap = false;
	m_buildPipelineInput->setText(QDir::toNativeSeparators(source));
	refreshBuildSurface();
	runSelectedBuildPipeline();
	if (m_buildPipelineThread) {
		statusBar()->showMessage(tr("Building %1 in the background. F4 steps through its problems when it finishes.").arg(QDir::toNativeSeparators(source)), 8000);
	}
}

void ApplicationShell::noteCodeFileSavedForStudio(const QString& path)
{
	const QString saved = cleanAbsolute(path);
	if (saved.isEmpty()) {
		return;
	}
	const QString suffix = QFileInfo(saved).suffix().toLower();
	QStringList refreshed;

	// Entity definitions: a file the loaded set came from, or one in the folders
	// it is read from (a .qc only when it declares classes in QUAKED comments).
	static const QStringList definitionSuffixes {QStringLiteral("def"), QStringLiteral("fgd"), QStringLiteral("ent"), QStringLiteral("qc")};
	if (definitionSuffixes.contains(suffix)) {
		bool reload = false;
		for (const QString& source : std::as_const(m_entityDefinitions.sourcePaths)) {
			reload = reload || samePath(source, saved);
		}
		if (!reload) {
			const QString requested = m_entityDefinitionPath ? m_entityDefinitionPath->text().trimmed() : QString();
			QStringList folders;
			if (requested.isEmpty()) {
				folders = entityDefinitionSearchPaths(m_settings.currentProjectPath());
			} else if (QFileInfo(requested).isDir()) {
				folders << requested;
			}
			for (const QString& folder : std::as_const(folders)) {
				reload = reload || pathInside(saved, folder);
			}
			if (reload && suffix == QStringLiteral("qc")) {
				QFile file(saved);
				reload = file.open(QIODevice::ReadOnly) && file.read(8 * 1024 * 1024).contains("QUAKED");
			}
		}
		if (reload) {
			reloadEntityDefinitions();
			refreshed << tr("the entity definitions");
		}
	}

	// Shader scripts and materials: the Levels camera and its material filters
	// read them, as the Reload button beside the camera does.
	const bool folderPackage = m_packageArchive.isOpen() && m_packageArchive.format() == PackageArchiveFormat::Folder
		&& pathInside(saved, m_packageArchive.sourcePath());
	if (suffix == QStringLiteral("shader") || suffix == QStringLiteral("mtr")) {
		++m_levelPreviewReload;
		refreshLevelViewFilterMaterials();
		refreshLevelMap3D();
		refreshed << tr("the Levels materials");
	} else if (folderPackage) {
		notifyLooseAssetSaved(saved);
	}
	// Materials decides itself whether it shows the file (its loose script, or
	// a file of the open folder package); an unchanged file costs a comparison.
	if (m_materialWorkbench && (suffix == QStringLiteral("shader") || suffix == QStringLiteral("mtr") || folderPackage)) {
		m_materialWorkbench->noteFileChanged(saved);
	}
	if (m_fxWorkbench && (suffix == QStringLiteral("fx") || suffix == QStringLiteral("efx") || suffix == QStringLiteral("prt")
			|| suffix == QStringLiteral("particle") || folderPackage)) {
		m_fxWorkbench->noteFileChanged(saved);
	}

	// The Script Outline, when it shows this script.
	if (!m_advancedShaderDocument.sourcePath.isEmpty() && samePath(m_advancedShaderDocument.sourcePath, saved)) {
		ShaderDocument document;
		QString error;
		if (loadShaderScript(saved, &document, &error)) {
			m_advancedShaderDocument = document;
			QStringList packagePaths;
			if (m_packageArchive.isOpen()) {
				packagePaths << m_packageArchive.sourcePath();
			}
			m_advancedShaderValidation = validateShaderReferences(m_advancedShaderDocument, packagePaths, &m_advancedShaderValidationWarnings);
			refreshAdvancedStudioSurface();
			refreshed << tr("the Script Outline");
		}
	}

	if (!refreshed.isEmpty()) {
		statusBar()->showMessage(tr("Saved %1; also refreshed %2.").arg(QFileInfo(saved).fileName(), QLocale().createSeparatedList(refreshed)), 6000);
	}
}

bool ApplicationShell::compilerProfileTakesLevelMap(const CompilerProfileDescriptor& profile)
{
	// Levels runs a profile on the open map (compilerRequestForLevelMap): a .map source, a Doom
	// WAD, or for the BSP stages the map's compiled BSP. A progs.src profile, or one that takes
	// no input at all, cannot run on it.
	for (const QString& extension : profile.inputExtensions) {
		const QString suffix = extension.startsWith(QLatin1Char('.')) ? extension.mid(1).toLower() : extension.toLower();
		if (suffix == QLatin1String("map") || suffix == QLatin1String("wad") || suffix == QLatin1String("bsp")) {
			return true;
		}
	}
	return false;
}

QString ApplicationShell::compilerProfileInputCandidate(const CompilerProfileDescriptor& profile, QString* origin) const
{
	if (!profile.inputRequired) {
		return {};
	}
	const QString project = m_settings.currentProjectPath();
	const auto suits = [&profile](const QString& candidate) {
		return !candidate.isEmpty() && QFileInfo(candidate).isFile() && extensionListed(profile.inputExtensions, candidate);
	};
	const auto chosen = [origin](const QString& path, const QString& why) {
		if (origin) {
			*origin = why;
		}
		return cleanAbsolute(path);
	};
	// What the Build page is set to build, then what is open.
	QString buildInput = m_buildPipelineInput ? m_buildPipelineInput->text().trimmed() : QString();
	if (!buildInput.isEmpty() && QDir::isRelativePath(buildInput) && !project.isEmpty()) {
		buildInput = QDir(project).absoluteFilePath(buildInput);
	}
	if (suits(buildInput)) {
		return chosen(buildInput, tr("the Build page's input"));
	}
	const QString openMap = openLevelMapBuildPath();
	if (suits(openMap)) {
		return chosen(openMap, tr("the map open in Levels"));
	}
	if (profile.inputArgumentStyle == CompilerInputArgumentStyle::WorkingDirectoryOnly && !m_codeFilePath.isEmpty()) {
		const QString source = nearestQuakeCProgsSource(m_codeFilePath);
		if (suits(source)) {
			return chosen(source, tr("the progs.src above the file open in Code"));
		}
	}
	return {};
}

void ApplicationShell::withCompilerProfileInput(const CompilerProfileDescriptor& profile, const ProjectManifest& manifest,
	const std::function<void(const QString& input, const QString& origin)>& then)
{
	QString origin;
	const QString input = compilerProfileInputCandidate(profile, &origin);
	if (!input.isEmpty() || !profile.inputRequired) {
		then(input, origin);
		return;
	}
	if (m_compilerInputSearchRunning) {
		statusBar()->showMessage(tr("Still looking for an input file in the project."), 4000);
		return;
	}
	// Nothing chosen or open suits the profile: the project's source folders
	// are searched, bounded and off this thread, so a big tree never freezes
	// the window. The Activity task shows the search while it runs.
	QStringList roots;
	const QString root = manifest.rootPath.trimmed().isEmpty() ? m_settings.currentProjectPath() : manifest.rootPath;
	for (const QString& folder : manifest.sourceFolders) {
		roots << QDir(root).absoluteFilePath(folder);
	}
	if (roots.isEmpty() && !root.isEmpty()) {
		roots << root;
	}
	m_compilerInputSearchRunning = true;
	const QString taskId = m_activity.createTask(tr("Find Compiler Input"), profile.displayName, tr("compiler"), OperationState::Running, false);
	m_activity.appendLog(taskId, OperationState::Running, tr("Looking for a %1 in %2.").arg(profile.inputDescription, roots.join(QStringLiteral("; "))));
	refreshActivityCenter(taskId);
	statusBar()->showMessage(tr("Looking for a %1 in the project…").arg(profile.inputDescription));
	auto* thread = QThread::create([this, profile, roots, taskId, then]() {
		const QString found = findCompilerProfileInput(profile, roots);
		QMetaObject::invokeMethod(this, [this, profile, found, taskId, then]() {
			m_compilerInputSearchRunning = false;
			if (found.isEmpty()) {
				m_activity.completeTask(taskId, tr("No %1 was found in the project's source folders.").arg(profile.inputDescription));
			} else {
				m_activity.completeTask(taskId, tr("Found %1.").arg(QDir::toNativeSeparators(found)));
			}
			persistActivityTask(taskId);
			refreshActivityCenter(taskId);
			then(found, found.isEmpty() ? QString() : tr("the first one found in the project's source folders"));
		}, Qt::QueuedConnection);
	});
	connect(thread, &QThread::finished, thread, &QObject::deleteLater);
	thread->start();
}

void ApplicationShell::noteCompilerRunAsLastBuild(const CompilerRunResult& result)
{
	// A run that never started has nothing to list; the result before it stays.
	if (!result.started) {
		return;
	}
	m_lastBuildResult = buildPipelineResultFromCompilerRun(result);
	// Never a pipeline's key (pipeline ids have no colon): the Build page shows
	// its own plan, while Problems and F4 show this run (refreshBuildProblems).
	m_lastBuildKey = QStringLiteral("profile:%1|%2").arg(m_lastBuildResult.pipeline.id, QDir::cleanPath(m_lastBuildResult.inputPath));
	m_lastBuildIsSingleRun = true;
	++m_buildRunSerial;
	refreshBuildProblems(true);
	bool leaked = false;
	for (const BuildPipelineStageResult& stage : std::as_const(m_lastBuildResult.stages)) {
		leaked = leaked || stage.run.leakDetected;
	}
	if ((leaked || !m_lastBuildResult.diagnostics.isEmpty()) && m_buildResultTabs && m_buildProblems) {
		m_buildResultTabs->setCurrentWidget(m_buildProblems);
	}
	syncLeakTrailWithLastBuild();
}

} // namespace slopstudio
