// The Materials workbench inside the shell: it reads the package view (staged
// edits included) over the selected game installation's base packages, and
// saves through the package's staging, so material edits join the same undo,
// review and save as every other package change. Its Maps tab opens maps in
// Levels with the material's faces selected.

#include "app/application_shell.h"

#include "app/asset_views.h"
#include "app/level_material_animator.h"
#include "app/material_tasks.h"
#include "app/material_workbench.h"
#include "app/model_viewport.h"
#include "app/studio_actions.h"
#include "core/game_installation.h"
#include "core/level_idtech4.h"
#include "core/level_map.h"
#include "core/level_map_inspector.h"
#include "core/material_library.h"
#include "core/package_staging.h"

#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QPushButton>
#include <QStatusBar>
#include <QTabWidget>
#include <QTimer>

#include <algorithm>
#include <memory>

namespace slopstudio {

QWidget* ApplicationShell::buildMaterialWorkbench()
{
	m_materialWorkbench = new MaterialWorkbench;
	const auto packageBusy = [this](QString* error) {
		if (m_packageSaveRunning || m_packageReadRunning || m_packageExtractionRunning) {
			if (error) {
				*error = tr("The package is busy; save the material again when it is idle.");
			}
			return true;
		}
		if (!m_packageStaging.isLoaded()) {
			if (error) {
				*error = tr("Open the package the material belongs to before saving into it.");
			}
			return true;
		}
		return false;
	};
	MaterialWorkbenchHost host;
	host.stageFile = [this, packageBusy](const QByteArray& bytes, const QString& virtualPath, QString* error) {
		if (packageBusy(error)) {
			return false;
		}
		if (m_packageStaging.sourceFormat() == PackageArchiveFormat::Wad) {
			if (error) {
				*error = tr("A WAD holds lumps, not files: %1 cannot be staged into it.").arg(virtualPath);
			}
			return false;
		}
		if (!m_packageStaging.addBytes(bytes, virtualPath, error, PackageStageConflictResolution::ReplaceExisting)) {
			return false;
		}
		refreshPackageStagingSummary();
		recordActivity(tr("Material staged"), virtualPath, QStringLiteral("shader"), OperationState::Warning, tr("Package save pending"));
		syncMaterialWorkbench();
		return true;
	};
	host.stageLump = [this, packageBusy](const QByteArray& bytes, const QString& name, QString* error) {
		if (packageBusy(error)) {
			return false;
		}
		if (m_packageStaging.sourceFormat() != PackageArchiveFormat::Wad) {
			if (error) {
				*error = tr("Only a WAD takes the %1 lump.").arg(name);
			}
			return false;
		}
		if (!m_packageStaging.addWadBytes(bytes, name, QString(), 0, true, error)) {
			return false;
		}
		refreshPackageStagingSummary();
		recordActivity(tr("Lump staged"), name, QStringLiteral("shader"), OperationState::Warning, tr("Package save pending"));
		syncMaterialWorkbench();
		return true;
	};
	host.showTexture = [this](const QString& reference) { showTextureReference(reference); };
	host.openInCode = [this](const QString& path, int line) { openCodeFileAt(path, std::max(1, line)); };
	host.openMapUse = [this](const MaterialMapUse& use, const QString& material, QString* error) { return openMaterialMapUse(use, material, error); };
	host.editImage = [this](const QString& reference) { editMaterialImageInTextureEditor(reference); };
	host.revealInPackage = [this](const QString& path) { revealPackageEntry(path); };
	host.loadState = [this]() { return m_settings.shellLayoutState(QStringLiteral("materialsWorkbench")); };
	host.saveState = [this](const QByteArray& state) { m_settings.setShellLayoutState(QStringLiteral("materialsWorkbench"), state); };
	// The base packages Levels has read already, while their files are as read.
	host.baseReader = [this](const QString& path) -> std::shared_ptr<const PackageArchiveReader> {
		for (const std::shared_ptr<const PackageArchiveReader>& reader : levelBaseReaders()) {
			if (reader && QFileInfo(reader->sourcePath()).absoluteFilePath().compare(path, Qt::CaseInsensitive) == 0) {
				return reader;
			}
		}
		return nullptr;
	};
	m_materialWorkbench->setHost(host);
	connect(m_materialWorkbench, &MaterialWorkbench::statusMessage, this, [this](const QString& message) { statusBar()->showMessage(message); });
	connect(m_materialWorkbench, &MaterialWorkbench::contentChanged, this, [this]() { refreshSurfaceStates(); });
	// Levels reads shaders for the same game, its dialogs and tools included:
	// its faces follow the choice.
	setLevelPreviewDefaultDialect(m_materialWorkbench->dialectChoice());
	connect(m_materialWorkbench, &MaterialWorkbench::dialectChanged, this, [this]() {
		setLevelPreviewDefaultDialect(m_materialWorkbench->dialectChoice());
		++m_levelPreviewReload;
		refreshLevelViewFilterMaterials();
		if (m_levelMapDocument.format != LevelMapFormat::Unknown) {
			refreshLevelMap3D();
		}
	});
	syncMaterialWorkbench();
	return m_materialWorkbench;
}

MaterialDialect ApplicationShell::materialDialectChoice() const
{
	if (m_materialWorkbench) {
		return m_materialWorkbench->dialectChoice();
	}
	// Before the Materials page is first shown, its kept choice.
	const QJsonObject state = QJsonDocument::fromJson(m_settings.shellLayoutState(QStringLiteral("materialsWorkbench"))).object();
	MaterialDialect dialect = MaterialDialect::Automatic;
	materialDialectFromId(state.value(QStringLiteral("dialect")).toString(), &dialect);
	return dialect;
}

namespace {

QString pathModificationStamp(const QString& path)
{
	const QFileInfo info(path);
	QString stamp = path + QLatin1Char('@') + QString::number(info.lastModified().toMSecsSinceEpoch());
	if (info.isDir()) {
		static const QStringList subdirs {
			QStringLiteral("textures"), QStringLiteral("scripts"), QStringLiteral("materials"),
			QStringLiteral("guides"), QStringLiteral("dds"),
			QStringLiteral("models"), QStringLiteral("sound"), QStringLiteral("sprites"), QStringLiteral("progs"),
		};
		const QDir dir(path);
		for (const QString& sub : subdirs) {
			const QFileInfo child(dir.filePath(sub));
			if (child.isDir()) {
				stamp += QLatin1Char(':') + sub + QLatin1Char('@') + QString::number(child.lastModified().toMSecsSinceEpoch());
			}
		}
	}
	return stamp;
}

} // namespace

QString ApplicationShell::levelBaseReadersKey() const
{
	QStringList parts;
	for (const QString& path : materialBasePackagePaths()) {
		parts << pathModificationStamp(path);
	}
	return parts.join(QLatin1Char('|'));
}

void ApplicationShell::refreshLevelBaseReaders()
{
	const QStringList paths = materialBasePackagePaths();
	const QString key = levelBaseReadersKey();
	if (key == m_levelBaseReadersKey || key == m_levelBaseLoadingKey) {
		return;
	}
	if (!m_levelBaseLane) {
		m_levelBaseLane = new MaterialTaskLane(this);
	}
	if (paths.isEmpty()) {
		m_levelBaseLane->cancel();
		m_levelBaseLoadingKey.clear();
		m_levelBaseReaders.clear();
		m_levelBaseReadersKey = key;
		return;
	}
	m_levelBaseLoadingKey = key;
	// The Materials page may have read them already: those are not read and
	// hashed again.
	QHash<QString, std::shared_ptr<const PackageArchiveReader>> known;
	if (m_materialWorkbench) {
		for (const QString& path : paths) {
			if (std::shared_ptr<const PackageArchiveReader> reader = m_materialWorkbench->loadedBasePackage(path)) {
				known.insert(path, std::move(reader));
			}
		}
	}
	QPointer<ApplicationShell> self(this);
	m_levelBaseLane->submit([paths, key, self, known](const MaterialTaskLane::Cancelled& cancelled) -> std::function<void()> {
		QVector<std::shared_ptr<const PackageArchiveReader>> readers;
		PackageReadControl control;
		control.isCancelled = cancelled;
		for (const QString& path : paths) {
			if (std::shared_ptr<const PackageArchiveReader> reader = known.value(path)) {
				readers.push_back(std::move(reader));
				continue;
			}
			auto archive = std::make_shared<PackageArchive>();
			QString error;
			// One that does not open is left out, as on the Materials page.
			if (archive->load(path, &error, control)) {
				readers.push_back(std::move(archive));
			}
			if (cancelled()) {
				return {};
			}
		}
		return [self, key, readers]() {
			if (!self || self->m_levelBaseLoadingKey != key) {
				return;
			}
			self->m_levelBaseLoadingKey.clear();
			self->m_levelBaseReaders = readers;
			self->m_levelBaseReadersKey = key;
			// Faces, texture/model/sound browsers and filters read without them read again.
			++self->m_levelPreviewReload;
			self->m_levelPackageTextureKey.clear();
			self->m_levelModelListKey.clear();
			self->m_levelSoundListKey.clear();
			self->refreshLevelViewFilterMaterials();
			self->refreshLevelMapTextures();
			self->refreshLevelAssetBrowsers();
			if (self->m_levelMapDocument.format != LevelMapFormat::Unknown) {
				self->refreshLevelMap3D();
				if (levelMapIsIdTech4(self->m_levelMapDocument)) {
					self->m_levelMapScriptReport.reset();
					self->refreshLevelMapWorkbench();
				}
			}
		};
	});
}

QVector<std::shared_ptr<const PackageArchiveReader>> ApplicationShell::levelBaseReaders() const
{
	return m_levelBaseReadersKey == levelBaseReadersKey() ? m_levelBaseReaders : QVector<std::shared_ptr<const PackageArchiveReader>>();
}

std::shared_ptr<const PackageArchiveReader> ApplicationShell::levelMaterialReader(std::shared_ptr<const PackageArchiveReader> package) const
{
	const QVector<std::shared_ptr<const PackageArchiveReader>> bases = levelBaseReaders();
	if (bases.isEmpty()) {
		return package;
	}
	if (!package) {
		if (bases.size() == 1) {
			return bases.first();
		}
		return std::make_shared<MaterialLayeredReader>(bases.last(), bases.mid(0, bases.size() - 1));
	}
	return std::make_shared<MaterialLayeredReader>(std::move(package), bases);
}

void ApplicationShell::syncMaterialWorkbench()
{
	if (!m_materialWorkbench) {
		return;
	}
	m_materialWorkbench->setReducedMotion(m_settings.accessibilityPreferences().reducedMotion);
	if (m_levelMaterialAnimator) {
		m_levelMaterialAnimator->setReducedMotion(m_settings.accessibilityPreferences().reducedMotion);
	}
	if (!m_packageArchive.isOpen()) {
		m_materialWorkbench->clearPackage();
		return;
	}
	// A different game installation or enabled `_tb_mod` list changes what lies
	// beneath the package.
	m_materialWorkbench->setBasePackages(materialBasePackagePaths());
	// The view only changes with the staging revision; copy it only then.
	const QString key = packageViewKey();
	if (key == m_materialWorkbench->packageRevision()) {
		return;
	}
	m_materialWorkbench->setPackage(std::make_shared<PackageArchive>(packageViewArchive()), packageOpenPath(), key);
}

QStringList ApplicationShell::materialBasePackagePaths() const
{
	const QString open = m_packageArchive.isOpen() ? QFileInfo(packageOpenPath()).absoluteFilePath() : QString();
	const auto appendUnique = [&](QStringList* out, const QString& candidate) {
		const QString absolute = QFileInfo(candidate).absoluteFilePath();
		if (absolute.isEmpty() || !QFileInfo::exists(absolute)) {
			return;
		}
		// The open package itself is never beneath itself.
		if (!open.isEmpty() && absolute.compare(open, Qt::CaseInsensitive) == 0) {
			return;
		}
		for (const QString& existing : std::as_const(*out)) {
			if (existing.compare(absolute, Qt::CaseInsensitive) == 0) {
				return;
			}
		}
		*out << absolute;
	};

	QStringList paths;
	// A standalone managed workspace intentionally excludes retail game content.
	if (m_activeManagedWorkspace && m_activeManagedWorkspace->standalone) {
		return paths;
	}
	GameInstallationProfile installation;
	bool hasInstall = false;
	if (m_activeManagedWorkspace && !m_activeManagedWorkspace->installationId.isEmpty()) {
		for (const GameInstallationProfile& candidate : m_settings.gameInstallations()) {
			if (sameGameInstallationId(candidate.id, m_activeManagedWorkspace->installationId)) {
				installation = candidate;
				hasInstall = true;
				break;
			}
		}
	}
	if (!hasInstall) {
		hasInstall = selectedGameInstallation(&installation);
	}
	bool installMatches = false;
	if (hasInstall) {
		const GameEngineFamily family = installation.engineFamily;
		if (m_activeManagedWorkspace && !m_activeManagedWorkspace->installationId.isEmpty()
			&& sameGameInstallationId(installation.id, m_activeManagedWorkspace->installationId)) {
			// A workspace bound to an installation inherits its retail game & mod content.
			installMatches = true;
		} else if (m_packageArchive.isOpen()) {
			// Only an installation of the package's own engine: a Quake III
			// install says nothing about a Doom PWAD's textures.
			const PackageArchive& view = packageViewArchive();
			const MaterialEngine engine = detectMaterialEngine(view);
			installMatches = family == GameEngineFamily::Unknown;
			switch (engine) {
			case MaterialEngine::Doom:
				installMatches = installMatches || family == GameEngineFamily::IdTech1;
				break;
			case MaterialEngine::Quake:
			case MaterialEngine::Quake2:
				installMatches = installMatches || family == GameEngineFamily::IdTech2;
				break;
			case MaterialEngine::Quake3:
				installMatches = installMatches || family == GameEngineFamily::IdTech3;
				break;
			case MaterialEngine::Doom3:
				installMatches = installMatches || family == GameEngineFamily::IdTech4;
				break;
			case MaterialEngine::Unknown:
				if (view.format() == PackageArchiveFormat::Wad) {
					installMatches = family == GameEngineFamily::IdTech1;
				} else if (levelMapIsIdTech4(m_levelMapDocument)) {
					installMatches = installMatches || family == GameEngineFamily::IdTech4;
				} else {
					installMatches = true;
				}
				break;
			}
		} else if (m_levelMapDocument.format != LevelMapFormat::Unknown) {
			installMatches = family == GameEngineFamily::Unknown
				|| (m_levelMapDocument.format == LevelMapFormat::DoomWad && family == GameEngineFamily::IdTech1)
				|| (m_levelMapDocument.format == LevelMapFormat::QuakeMap && family == GameEngineFamily::IdTech2)
				|| (m_levelMapDocument.format == LevelMapFormat::Quake3Map
					&& (levelMapIsIdTech4(m_levelMapDocument) ? family == GameEngineFamily::IdTech4 : family == GameEngineFamily::IdTech3));
		}
		if (installMatches) {
			for (const QString& path : installation.basePackagePaths) {
				appendUnique(&paths, QDir(installation.rootPath).absoluteFilePath(path));
			}
			// Include the workspace's selected installation mods (and mod pack folders)
			// cleanly read-only from the linked installation.
			if (m_activeManagedWorkspace && !installation.rootPath.isEmpty()) {
				QStringList wsModRefs;
				for (const QString& selected : m_activeManagedWorkspace->selectedMods) {
					if (!selected.trimmed().isEmpty() && !wsModRefs.contains(selected.trimmed(), Qt::CaseInsensitive)) {
						wsModRefs << selected.trimmed();
					}
				}
				if (!m_activeManagedWorkspace->modDirectory.trimmed().isEmpty()
					&& !wsModRefs.contains(m_activeManagedWorkspace->modDirectory.trimmed(), Qt::CaseInsensitive)) {
					wsModRefs << m_activeManagedWorkspace->modDirectory.trimmed();
				}
				for (const QString& modId : m_activeManagedWorkspace->modPackIds) {
					LevelModPack mod;
					if (levelModPackForId(modId, &mod) && !mod.modDirectory.isEmpty() && !wsModRefs.contains(mod.modDirectory, Qt::CaseInsensitive)) {
						wsModRefs << mod.modDirectory;
					}
				}
				const QVector<DiscoveredGameMod> discovered = wsModRefs.isEmpty()
					? QVector<DiscoveredGameMod>()
					: discoverGameInstallationMods(installation);
				for (const QString& ref : wsModRefs) {
					bool mountedFromDiscovery = false;
					for (const DiscoveredGameMod& mod : discovered) {
						if (mod.id.compare(ref, Qt::CaseInsensitive) == 0
							|| mod.directoryName.compare(ref, Qt::CaseInsensitive) == 0) {
							mountedFromDiscovery = true;
							for (const QString& pkgPath : mod.packagePaths) {
								appendUnique(&paths, pkgPath);
							}
							if (!mod.isArchiveFile && QFileInfo(mod.absolutePath).isDir()) {
								appendUnique(&paths, mod.absolutePath);
							}
							break;
						}
					}
					if (!mountedFromDiscovery) {
						const QString modPath = QDir(installation.rootPath).filePath(ref);
						if (QFileInfo(modPath).exists()) {
							appendUnique(&paths, modPath);
						}
					}
				}
			}
		}
	}

	// Loose Quake-family maps opened without an open package automatically mount
	// their parent asset folder (e.g. `<dir>` for `<dir>/maps/foo.map`) when it
	// contains textures/models/scripts or packed archives, layered above the
	// game installation's base packages and below explicit `_tb_mod` overrides.
	if (!m_packageArchive.isOpen()
		&& (m_levelMapDocument.format == LevelMapFormat::QuakeMap || m_levelMapDocument.format == LevelMapFormat::Quake3Map)) {
		for (const QString& loosePath : resolveLevelMapLooseAssetPaths(m_levelMapDocument)) {
			appendUnique(&paths, loosePath);
		}
	}

	// Enabled `_tb_mod` folders on Quake-family maps layer above base game
	// packages (and below the active open package) in `_tb_mod` order.
	if (m_levelMapDocument.format == LevelMapFormat::QuakeMap || m_levelMapDocument.format == LevelMapFormat::Quake3Map) {
		const QString gameRoot = (hasInstall && installMatches) ? installation.rootPath : QString();
		const QString fallbackRoot = levelMapModFallbackRoot(m_levelMapDocument, open);
		const QVector<LevelMapModAssetLayer> modLayers = resolveLevelMapModAssetLayers(m_levelMapDocument, gameRoot, fallbackRoot);
		for (const QString& modPath : levelMapModAssetPaths(modLayers)) {
			appendUnique(&paths, modPath);
		}
	}
	return paths;
}

namespace {

const QString kAnimateMaterialsKey = QStringLiteral("levelAnimateMaterials");

} // namespace

void ApplicationShell::registerLevelMaterialAnimationCommand()
{
	if (!m_commands) {
		return;
	}
	StudioCommandRegistration command;
	command.commandId = QStringLiteral("map.animateMaterials");
	command.group = StudioCommandGroup::View;
	command.label = tr("Animate Materials in Camera");
	command.statusTip = tr("Play scrolling, pulsing and animated materials on the camera's faces, drawn as the Materials page draws them. "
						   "Reduce motion keeps them still. The choice is kept.");
	command.iconName = QStringLiteral("film");
	command.checkable = true;
	command.menuSection = tr("Camera Display");
	command.handler = [this]() {
		const bool on = m_settings.shellLayoutState(kAnimateMaterialsKey) != QByteArrayLiteral("on");
		m_settings.setShellLayoutState(kAnimateMaterialsKey, on ? QByteArrayLiteral("on") : QByteArrayLiteral("off"));
		if (QAction* action = m_commands->action(QStringLiteral("map.animateMaterials")); action && action->isChecked() != on) {
			action->setChecked(on);
		}
		if (m_levelMaterialAnimator) {
			m_levelMaterialAnimator->setEnabled(on);
		}
		const bool still = m_settings.accessibilityPreferences().reducedMotion;
		statusBar()->showMessage(!on ? tr("The camera shows materials still.")
			: still					  ? tr("Animate Materials in Camera is on, but Reduce motion keeps them still.")
									  : tr("Animated materials play in the camera."),
			5000);
	};
	if (QAction* action = m_commands->registerCommand(command)) {
		action->setChecked(m_settings.shellLayoutState(kAnimateMaterialsKey) == QByteArrayLiteral("on"));
	}
}

void ApplicationShell::refreshLevelMaterialAnimation(const ModelMesh& mesh, const QHash<int, QImage>& stillImages)
{
	if (!m_levelMap3D) {
		return;
	}
	if (!m_levelMaterialAnimator) {
		m_levelMaterialAnimator = new LevelMaterialAnimator(m_levelMap3D, this);
	}
	m_levelMaterialAnimator->setReducedMotion(m_settings.accessibilityPreferences().reducedMotion);
	m_levelMaterialAnimator->setEnabled(m_settings.shellLayoutState(kAnimateMaterialsKey) == QByteArrayLiteral("on"));
	// Doom faces carry the camera's own flat and wall keys, not material names.
	if (mesh.surfaces.isEmpty() || m_levelMapDocument.format == LevelMapFormat::DoomWad || !m_packageArchive.isOpen()) {
		m_levelMaterialAnimator->stop();
		return;
	}
	// The base packages the camera's still images were read over.
	const QVector<std::shared_ptr<const PackageArchiveReader>> bases = levelBaseReaders();
	const MaterialDialect dialect = materialDialectChoice();
	const QString key = packageViewKey() + QLatin1Char('|') + (bases.isEmpty() ? QString() : m_levelBaseReadersKey) + QLatin1Char('|')
		+ materialDialectId(dialect);
	if (key != m_levelMaterialAnimatorKey) {
		m_levelMaterialAnimatorKey = key;
		m_levelMaterialAnimator->setPackage(std::make_shared<PackageArchive>(packageViewArchive()), bases, dialect);
	}
	// idTech4 faces name Doom 3 materials, which share the Quake III text form.
	MaterialEngine engine = m_levelMapDocument.format == LevelMapFormat::Quake3Map ? MaterialEngine::Quake3 : MaterialEngine::Unknown;
	if (levelMapIsIdTech4(m_levelMapDocument)) {
		engine = MaterialEngine::Doom3;
	}
	m_levelMaterialAnimator->setSurfaces(mesh, engine, stillImages);
}

void ApplicationShell::editMaterialImageInTextureEditor(const QString& reference)
{
	if (resolveTextureReference(reference).isEmpty()) {
		showTextureReference(reference);
		return;
	}
	showTextureReference(reference);
	// The Texture Editor edits the texture the Textures page has decoded: wait
	// for this one to finish decoding, then open it.
	auto* wait = new QTimer(this);
	wait->setInterval(100);
	auto started = std::make_shared<QElapsedTimer>();
	started->start();
	connect(wait, &QTimer::timeout, this, [this, wait, started]() {
		const bool ready = m_texturePreview && m_texturePreview->hasImage() && !m_texturePreviewPending;
		if (!ready && started->elapsed() < 20000) {
			return;
		}
		wait->stop();
		wait->deleteLater();
		if (ready) {
			showTextureEditor(true);
		} else {
			statusBar()->showMessage(tr("The texture is still loading; choose Edit in Texture Editor on the Textures page once it shows."));
		}
	});
	wait->start();
}

void ApplicationShell::showMaterialMapUses()
{
	if (!m_materialWorkbench) {
		return;
	}
	syncMaterialWorkbench();
	setMode(StudioMode::Shaders);
	if (m_shaderPageTabs) {
		m_shaderPageTabs->setCurrentIndex(0);
	}
	m_materialWorkbench->showMapUses();
}

bool ApplicationShell::openMaterialMapUse(const MaterialMapUse& use, const QString& material, QString* error)
{
	const auto failed = [error](const QString& message) {
		if (error) {
			*error = message;
		}
		return false;
	};
	if (use.kind == MaterialMapKind::Bsp) {
		return failed(tr("Compiled maps do not open in Levels; open the map's .map source."));
	}
	// The map's file: the open WAD itself, a file of a folder package, or a
	// copy of an entry inside an archive.
	const QString packagePath = packageOpenPath();
	QString path;
	if (use.kind == MaterialMapKind::DoomMap && use.mapPath.isEmpty()) {
		path = packagePath;
	} else if (QFileInfo(packagePath).isDir()) {
		path = QDir(packagePath).filePath(use.mapPath);
	}
	if (path.isEmpty() || !QFileInfo(path).isFile()) {
		const QVector<PackageEntry> entries = packageViewArchive().entries();
		const bool inPackage = std::any_of(entries.cbegin(), entries.cend(),
			[&](const PackageEntry& entry) { return entry.virtualPath.compare(use.mapPath, Qt::CaseInsensitive) == 0; });
		if (!inPackage) {
			return failed(tr("%1 is in a base package; open it from that package.").arg(use.mapPath));
		}
		path = extractPackageEntryCopy(use.mapPath);
		if (path.isEmpty()) {
			return failed(tr("%1 could not be copied out of the package.").arg(use.mapPath));
		}
	}
	if (!confirmLevelMapEditsHandled(tr("Save the open map before opening %1?").arg(QFileInfo(path).fileName()))) {
		return failed(tr("The open map was kept."));
	}
	// A WAD map is named by its marker; Levels reads the name from its field.
	if (m_levelMapName && use.kind == MaterialMapKind::DoomMap) {
		m_levelMapName->setEditText(use.mapName);
	}
	loadLevelMapPath(path);
	if (QDir::cleanPath(m_levelMapDocument.sourcePath).compare(QDir::cleanPath(path), Qt::CaseInsensitive) != 0) {
		return failed(tr("%1 did not open; see Levels for why.").arg(QDir::toNativeSeparators(path)));
	}
	setMode(StudioMode::Levels);
	selectLevelMapObjectsByTexture(use.textureName.isEmpty() ? material : use.textureName);
	return true;
}

void ApplicationShell::showMaterialsForImage(const QString& virtualPath)
{
	if (!m_materialWorkbench) {
		return;
	}
	syncMaterialWorkbench();
	setMode(StudioMode::Shaders);
	if (m_shaderPageTabs) {
		m_shaderPageTabs->setCurrentIndex(0);
	}
	m_materialWorkbench->showMaterialsUsingImage(virtualPath);
}

void ApplicationShell::showMaterialNamed(const QString& name)
{
	if (!m_materialWorkbench) {
		return;
	}
	syncMaterialWorkbench();
	// Before the page shows (which reads the package), so the material is
	// picked when the library is ready.
	m_materialWorkbench->revealMaterial(name);
	setMode(StudioMode::Shaders);
	if (m_shaderPageTabs) {
		m_shaderPageTabs->setCurrentIndex(0);
	}
}

bool ApplicationShell::confirmMaterialEditsHandled(const QString& question)
{
	if (!m_materialWorkbench || !m_materialWorkbench->hasUnsavedChanges()) {
		return true;
	}
	const QStringList titles = m_materialWorkbench->unsavedTextTitles();
	const int count = static_cast<int>(titles.size());
	QMessageBox box(this);
	box.setIcon(QMessageBox::Warning);
	box.setWindowTitle(tr("Unsaved Material Edits"));
	box.setText(count == 1 ? tr("%1 has unsaved changes.").arg(titles.first())
						   : tr("%n material text(s) have unsaved changes.", nullptr, count));
	box.setInformativeText(question);
	if (count > 1) {
		box.setDetailedText(titles.join(QLatin1Char('\n')));
	}
	// Save All stages package texts into the package (saved with it) and
	// writes loose scripts in place.
	QPushButton* save = box.addButton(tr("Save All"), QMessageBox::AcceptRole);
	QPushButton* discard = box.addButton(tr("Discard Edits"), QMessageBox::DestructiveRole);
	box.addButton(QMessageBox::Cancel);
	box.setDefaultButton(save);
	box.exec();
	if (box.clickedButton() == discard) {
		m_materialWorkbench->discardUnsavedChanges();
		return true;
	}
	if (box.clickedButton() == save) {
		QString error;
		if (m_materialWorkbench->saveAll(&error)) {
			return true;
		}
		// Shown, not only in the status bar: the step the user asked for stops.
		QMessageBox::warning(this, tr("Unsaved Material Edits"), error);
		return false;
	}
	return false;
}

void ApplicationShell::openMaterialScript(const QString& path)
{
	if (!m_materialWorkbench) {
		return;
	}
	// The open script's edits are asked about before another one replaces it.
	if (!confirmMaterialEditsHandled(tr("Save them before opening %1?").arg(QFileInfo(path).fileName()))) {
		return;
	}
	syncMaterialWorkbench();
	QString error;
	if (!m_materialWorkbench->openScript(path, &error)) {
		statusBar()->showMessage(error);
		return;
	}
	if (m_shaderPageTabs) {
		m_shaderPageTabs->setCurrentIndex(0);
	}
	recordActivity(tr("Material script opened"), QDir::toNativeSeparators(path), QStringLiteral("shader"), OperationState::Completed,
		QFileInfo(path).fileName());
}

} // namespace slopstudio
