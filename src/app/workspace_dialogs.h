#pragma once

#include "core/game_installation.h"
#include "core/managed_workspace.h"

#include <QDialog>
#include <QString>
#include <QStringList>
#include <QVector>

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;

namespace slopstudio {

// Create or edit a managed workspace: target installation, inherited game pack
// and mod packs, standalone mode, and workspace-scoped SlopStudio settings.
class ManagedWorkspaceDialog final : public QDialog {
	Q_OBJECT

public:
	ManagedWorkspaceDialog(const QVector<GameInstallationProfile>& installations, const QString& defaultInstallationId,
		const ManagedWorkspace* editingWorkspace = nullptr, QWidget* parent = nullptr);

	[[nodiscard]] WorkspaceCreateRequest createRequest() const;
	void applyEditsTo(ManagedWorkspace* workspace) const;

signals:
	void manageInstallationsRequested();

private:
	void onInstallationChanged();
	void onGamePackChanged();
	void onStandaloneToggled(bool standalone);
	void refreshAvailableMods(const QStringList& checkedInstalledMods, const QStringList& checkedPackIds);
	void updateValidation();

	QVector<GameInstallationProfile> m_installations;
	bool m_editMode = false;
	bool m_updating = false;

	QLineEdit* m_name = nullptr;
	QLineEdit* m_description = nullptr;
	QComboBox* m_installation = nullptr;
	QLabel* m_installationHint = nullptr;
	QLabel* m_gamePackLabel = nullptr;
	QComboBox* m_gamePack = nullptr;
	QLabel* m_packInheritanceHint = nullptr;
	QLabel* m_modsLabel = nullptr;
	QListWidget* m_modPacks = nullptr;
	QLineEdit* m_modDirectory = nullptr;
	QCheckBox* m_standalone = nullptr;
	QComboBox* m_editorProfile = nullptr;
	QComboBox* m_assetScope = nullptr;
	QLineEdit* m_importFolder = nullptr;
	QPushButton* m_okButton = nullptr;
};

// Incorporate external files or folders into the active managed workspace with
// smart destination routing and upfront credits/licence guidance.
class IncorporateAssetsDialog final : public QDialog {
	Q_OBJECT

public:
	IncorporateAssetsDialog(const ManagedWorkspace& workspace, const QStringList& sourcePaths,
		const QString& suggestedSubfolder = {}, QWidget* parent = nullptr);

	[[nodiscard]] WorkspaceIncorporateOptions options() const;

private:
	void refreshPreview();

	ManagedWorkspace m_workspace;
	QStringList m_sourcePaths;

	QLineEdit* m_subfolder = nullptr;
	QListWidget* m_previewList = nullptr;
	QComboBox* m_status = nullptr;
	QLineEdit* m_author = nullptr;
	QComboBox* m_license = nullptr;
	QLineEdit* m_sourceUrl = nullptr;
	QLineEdit* m_notes = nullptr;
	QCheckBox* m_overwrite = nullptr;
};

// Inspect working-tree or save-point file changes before creating/restoring.
class SavePointDiffDialog final : public QDialog {
	Q_OBJECT

public:
	SavePointDiffDialog(const QString& title, const QString& subtitle, const QVector<WorkspaceFileChange>& changes,
		QWidget* parent = nullptr);
};

// Preview and export the generated CREDITS.txt for a managed workspace.
class CreditsPreviewDialog final : public QDialog {
	Q_OBJECT

public:
	CreditsPreviewDialog(const QString& workspaceName, const QString& creditsText, QWidget* parent = nullptr);

	[[nodiscard]] bool copyIntoContentRequested() const { return m_copyIntoContent; }

private:
	bool m_copyIntoContent = false;
};

} // namespace slopstudio
