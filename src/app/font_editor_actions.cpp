#include "app/application_shell.h"

#include "app/font_editor_dialog.h"
#include "app/texture_editor_dialog.h"
#include "core/font_atlas.h"
#include "core/fontdat.h"

#include <QFileInfo>
#include <QListWidget>
#include <QStatusBar>

namespace slopstudio {

void ApplicationShell::showFontEditor(bool editSelected)
{
	if (!m_fontEditorDialog) {
		auto* editor = new FontEditorDialog(this);
		m_fontEditorDialog = editor;

		editor->context = [this]() {
			FontEditorContext ctx;
			ctx.packagePath = m_packageStaging.sourcePath();
			ctx.projectDirectory = projectDialogDirectory();
			ctx.canStage = m_packageStaging.isLoaded()
				&& !m_packageExtractionRunning
				&& !m_packageSaveRunning
				&& !m_packageReadRunning;
			ctx.palette = m_paletteResolutionValid ? m_paletteResolution : IdTechPaletteResolution{};
			if (!ctx.palette.palette.isValid()) {
				ctx.palette.requestedPaletteId = activePaletteId();
				ctx.palette.palette = generatedIdTechPalette(ctx.palette.requestedPaletteId);
			}
			return ctx;
		};

		editor->stageBundle = [this](const FontAtlasExportBundle& bundle, bool replace, QString* error) {
			if (m_packageExtractionRunning || m_packageSaveRunning || m_packageReadRunning) {
				if (error) { *error = tr("Wait for the package operation to finish before staging a font atlas."); }
				return false;
			}
			if (!m_packageStaging.isLoaded()) {
				if (error) { *error = tr("Open or create a package before staging a font atlas."); }
				return false;
			}
			auto next = m_packageStaging;
			if (!next.beginOperationGroup(tr("Stage font atlas"), error)) {
				return false;
			}
			for (const FontAtlasOutputFile& f : bundle.files) {
				const auto normalized = normalizePackageVirtualPath(f.virtualPath, false);
				if (!normalized.isSafe()
					|| !next.addBytes(f.bytes, normalized.normalizedPath, error,
						replace ? PackageStageConflictResolution::ReplaceExisting : PackageStageConflictResolution::Block)) {
					if (error && error->isEmpty()) {
						*error = tr("Choose a safe package path for %1.").arg(f.virtualPath);
					}
					return false;
				}
			}
			if (!next.endOperationGroup(true, error) || !next.summary().canSave) {
				if (error && error->isEmpty()) {
					*error = tr("Resolve package conflicts or tick Replace existing package entries.");
				}
				return false;
			}
			m_packageStaging = std::move(next);
			refreshPackageStagingSummary();
			recordActivity(tr("Font Atlas Staged"),
				bundle.files.isEmpty() ? QString() : bundle.files.first().virtualPath,
				QStringLiteral("package"), OperationState::Completed,
				tr("Staged %n font atlas file(s) for package save.", nullptr, static_cast<int>(bundle.files.size())));
			return true;
		};

		editor->editPageInTextureEditor = [this](const QImage& image, const QString& label) {
			if (image.isNull()) {
				return;
			}
			showTextureEditor(false);
			if (m_textureEditorDialog) {
				QString err;
				m_textureEditorDialog->setImage(image, label.isEmpty() ? QStringLiteral("font_atlas_page.tga") : label, &err);
			}
		};

		editor->activity = [this](const QString& title, const QString& path, const QString& summary) {
			recordActivity(title, path, QStringLiteral("texture"), OperationState::Completed, summary);
			if (!path.isEmpty() && QFileInfo::exists(path)) {
				notifyLooseAssetSaved(path);
			}
		};

		const auto preferences = m_settings.accessibilityPreferences();
		editor->setHighContrast(preferences.theme == StudioTheme::HighContrastDark
			|| preferences.theme == StudioTheme::HighContrastLight);
	}

	m_fontEditorDialog->refreshContext();
	showStudioEditor(StudioMode::Textures, m_fontEditorDialog);

	if (editSelected) {
		const QString selected = selectedWorkbenchAssetPath(StudioMode::Textures);
		if (!selected.isEmpty()) {
			openPackageFontInFontEditor(selected);
		}
	}
}

void ApplicationShell::openPackageFontInFontEditor(const QString& virtualPath)
{
	if (!m_packageArchive.isOpen()) {
		statusBar()->showMessage(tr("Open a package before loading %1 into the Font Atlas Editor.").arg(virtualPath));
		return;
	}
	QByteArray bytes;
	QString err;
	if (!readIdTechImageEntry(m_packageArchive, virtualPath, &bytes, &err)) {
		statusBar()->showMessage(err.isEmpty() ? tr("Unable to read %1 from the open package.").arg(virtualPath) : err);
		return;
	}
	showFontEditor(false);
	if (!m_fontEditorDialog) {
		return;
	}
	if (!m_fontEditorDialog->openFromBytes(virtualPath, bytes, &m_packageArchive, &err)) {
		statusBar()->showMessage(err.isEmpty() ? tr("Unable to open %1 in the Font Atlas Editor.").arg(virtualPath) : err);
	}
}

void ApplicationShell::openFontPathInFontEditor(const QString& filePath)
{
	showFontEditor(false);
	if (!m_fontEditorDialog) {
		return;
	}
	QString err;
	if (!m_fontEditorDialog->openFromPath(filePath, &err)) {
		statusBar()->showMessage(err.isEmpty() ? tr("Unable to open %1 in the Font Atlas Editor.").arg(filePath) : err);
	}
}

} // namespace slopstudio
