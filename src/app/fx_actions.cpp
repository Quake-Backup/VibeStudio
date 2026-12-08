// The Effects Studio workbench inside ApplicationShell: reads the open package
// view (staged edits included) over base packages, stages FX script edits back
// into PackageStagingModel, and connects referenced materials and scripts to
// Materials, Packages and Code.

#include "app/application_shell.h"

#include "app/fx_workbench.h"
#include "app/material_workbench.h"
#include "app/studio_layout.h"
#include "core/package_staging.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QPushButton>
#include <QStatusBar>
#include <QVBoxLayout>

namespace slopstudio {

QWidget* ApplicationShell::buildEffectsPage()
{
	auto* header = new PageHeader(QStringLiteral("effects"), tr("Effects"));
	header->setAccessibleName(tr("Effects Studio header"));
	m_pageHeaders.insert(static_cast<int>(StudioMode::Effects), header);

	auto* newFx = createButton(tr("New Effect"), QStringLiteral("plus"), QStringLiteral("primary"));
	newFx->setObjectName(QStringLiteral("effectsNewHeaderButton"));
	newFx->setAccessibleName(tr("Create a new visual effect from template"));
	connect(newFx, &QPushButton::clicked, this, [this]() {
		if (m_fxWorkbench) {
			m_fxWorkbench->showNewEffectDialog();
		}
	});
	header->addActionWidget(newFx);

	auto* openFx = createButton(tr("Open Script"), QStringLiteral("folder-open"));
	openFx->setObjectName(QStringLiteral("effectsOpenHeaderButton"));
	openFx->setAccessibleName(tr("Open FX script file"));
	openFx->setToolTip(tr("Open a Doom 3 .fx/.prt, Quake 4 BSE .fx, Raven/CoD .efx or idTech 3 .particle script."));
	connect(openFx, &QPushButton::clicked, this, [this]() {
		const QString path = QFileDialog::getOpenFileName(this, tr("Open FX Script"), QString(),
			tr("FX scripts (*.fx *.prt *.efx *.particle);;All files (*.*)"));
		if (!path.isEmpty()) {
			openFxScript(path);
		}
	});
	header->addActionWidget(openFx);

	auto* exportSheet = createButton(tr("Export Sheet"), QStringLiteral("film"));
	exportSheet->setAccessibleName(tr("Export animation contact sheet"));
	exportSheet->setToolTip(tr("Render a multi-frame 3D animation contact sheet PNG for the active effect."));
	connect(exportSheet, &QPushButton::clicked, this, [this]() {
		if (m_fxWorkbench) {
			m_fxWorkbench->chooseExportPreview(true);
		}
	});
	header->addActionWidget(exportSheet);

	auto* body = new QWidget;
	auto* bodyLayout = new QVBoxLayout(body);
	bodyLayout->setContentsMargins(6, 4, 6, 6);
	bodyLayout->setSpacing(0);
	bodyLayout->addWidget(buildFxWorkbench(), 1);

	auto* page = new QWidget;
	page->setObjectName(QStringLiteral("studioPage"));
	page->setAttribute(Qt::WA_StyledBackground, true);
	auto* pageLayout = new QVBoxLayout(page);
	pageLayout->setContentsMargins(0, 0, 0, 0);
	pageLayout->setSpacing(0);
	pageLayout->addWidget(header);
	pageLayout->addWidget(body, 1);
	return page;
}

QWidget* ApplicationShell::buildFxWorkbench()
{
	m_fxWorkbench = new FxWorkbench;
	const auto packageBusy = [this](QString* error) {
		if (m_packageSaveRunning || m_packageReadRunning || m_packageExtractionRunning) {
			if (error) {
				*error = tr("The package is busy; save the effect again when it is idle.");
			}
			return true;
		}
		if (!m_packageStaging.isLoaded()) {
			if (error) {
				*error = tr("Open a package before staging an effect script into it.");
			}
			return true;
		}
		return false;
	};

	FxWorkbenchHost host;
	host.stageFile = [this, packageBusy](const QByteArray& bytes, const QString& virtualPath, QString* error) {
		if (packageBusy(error)) {
			return false;
		}
		if (m_packageStaging.sourceFormat() == PackageArchiveFormat::Wad) {
			if (error) {
				*error = tr("A WAD holds lumps, not FX script paths: %1 cannot be staged into it.").arg(virtualPath);
			}
			return false;
		}
		if (!m_packageStaging.addBytes(bytes, virtualPath, error, PackageStageConflictResolution::ReplaceExisting)) {
			return false;
		}
		refreshPackageStagingSummary();
		recordActivity(tr("FX script staged"), virtualPath, QStringLiteral("effects"), OperationState::Warning, tr("Package save pending"));
		syncFxWorkbench();
		return true;
	};
	host.openMaterial = [this](const QString& ref) {
		setMode(StudioMode::Shaders);
		if (m_materialWorkbench) {
			m_materialWorkbench->revealMaterial(ref);
		}
	};
	host.openInCode = [this](const QString& path, int line) { openCodeFileAt(path, std::max(1, line)); };
	host.revealInPackage = [this](const QString& path) { revealPackageEntry(path); };
	host.baseReader = [this](const QString& path) -> std::shared_ptr<const PackageArchiveReader> {
		for (const std::shared_ptr<const PackageArchiveReader>& reader : levelBaseReaders()) {
			if (reader && QFileInfo(reader->sourcePath()).absoluteFilePath().compare(path, Qt::CaseInsensitive) == 0) {
				return reader;
			}
		}
		return nullptr;
	};
	host.loadState = [this]() { return m_settings.shellLayoutState(QStringLiteral("fxWorkbench")); };
	host.saveState = [this](const QByteArray& state) { m_settings.setShellLayoutState(QStringLiteral("fxWorkbench"), state); };

	m_fxWorkbench->setHost(host);
	connect(m_fxWorkbench, &FxWorkbench::statusMessage, this, [this](const QString& message) { statusBar()->showMessage(message); });
	connect(m_fxWorkbench, &FxWorkbench::contentChanged, this, [this]() { refreshSurfaceStates(); });

	syncFxWorkbench();
	return m_fxWorkbench;
}

void ApplicationShell::syncFxWorkbench()
{
	if (!m_fxWorkbench) {
		return;
	}
	m_fxWorkbench->setReducedMotion(m_settings.accessibilityPreferences().reducedMotion);
	if (!m_packageArchive.isOpen()) {
		m_fxWorkbench->clearPackage();
		return;
	}
	m_fxWorkbench->setBasePackages(materialBasePackagePaths());
	const QString key = packageViewKey();
	if (key == m_fxWorkbench->packageRevision()) {
		return;
	}
	m_fxWorkbench->setPackage(std::make_shared<PackageArchive>(packageViewArchive()), packageOpenPath(), key);
}

bool ApplicationShell::openFxScript(const QString& path)
{
	if (!m_fxWorkbench) {
		return false;
	}
	if (!confirmFxEditsHandled(tr("Save unsaved FX changes before opening %1?").arg(QFileInfo(path).fileName()))) {
		return false;
	}
	QString err;
	if (!m_fxWorkbench->openScript(path, &err)) {
		statusBar()->showMessage(err.isEmpty() ? tr("Could not open FX script.") : err);
		return false;
	}
	setMode(StudioMode::Effects);
	refreshSurfaceStates();
	return true;
}

bool ApplicationShell::confirmFxEditsHandled(const QString& question)
{
	if (!m_fxWorkbench || !m_fxWorkbench->hasUnsavedChanges()) {
		return true;
	}
	QMessageBox box(this);
	box.setIcon(QMessageBox::Question);
	box.setWindowTitle(tr("Unsaved Effects Changes"));
	box.setText(tr("Effect '%1' has unsaved edits.\n%2").arg(m_fxWorkbench->currentEffectName(), question));
	QPushButton* saveBtn = box.addButton(tr("Save"), QMessageBox::AcceptRole);
	QPushButton* discardBtn = box.addButton(tr("Discard"), QMessageBox::DestructiveRole);
	box.addButton(tr("Cancel"), QMessageBox::RejectRole);
	box.exec();
	if (box.clickedButton() == saveBtn) {
		QString err;
		if (!m_fxWorkbench->saveCurrent(&err)) {
			if (!err.isEmpty()) {
				QMessageBox::warning(this, tr("Save Effect"), err);
			}
			return false;
		}
		return true;
	}
	if (box.clickedButton() == discardBtn) {
		m_fxWorkbench->discardUnsavedChanges();
		return true;
	}
	return false;
}

} // namespace slopstudio
