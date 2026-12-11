#include "app/application_shell.h"
#include "app/level_document_dialog.h"
#include "app/studio_charts.h"
#include "app/studio_theme.h"
#include "app/studio_widgets.h"
#include "app/workspace_dialogs.h"
#include "app/workspace_widgets.h"
#include "core/level_map.h"
#include "core/managed_workspace.h"
#include "core/studio_settings.h"

#include <QAction>
#include <QApplication>
#include <QBuffer>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QtEndian>

#include <functional>
#include <iostream>

using namespace slopstudio;

namespace {

bool g_ok = true;

bool expect(bool condition, const char* message, const QString& detail = {})
{
	if (!condition) {
		g_ok = false;
		std::cerr << "FAIL: " << message;
		if (!detail.isEmpty()) {
			std::cerr << " [" << detail.toStdString() << "]";
		}
		std::cerr << '\n';
	}
	return condition;
}

void settle(int passes = 8)
{
	for (int i = 0; i < passes; ++i) {
		QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
	}
}

bool until(const std::function<bool()>& ready, int timeoutMs = 15000)
{
	QElapsedTimer timer;
	timer.start();
	while (!ready() && timer.elapsed() < timeoutMs) {
		QEventLoop loop;
		QTimer::singleShot(20, &loop, &QEventLoop::quit);
		loop.exec(QEventLoop::ExcludeUserInputEvents);
	}
	return ready();
}

bool writeBytes(const QString& path, const QByteArray& bytes)
{
	QDir().mkpath(QFileInfo(path).absolutePath());
	QFile file(path);
	return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

QByteArray readBytes(const QString& path)
{
	QFile file(path);
	return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QByteArray makePngBytes(const QColor& base, const QColor& stripe)
{
	QImage img(64, 64, QImage::Format_RGBA8888);
	img.fill(base);
	for (int y = 0; y < 64; y += 8) {
		for (int x = 0; x < 64; ++x) {
			img.setPixelColor(x, y, stripe);
			if (y + 1 < 64) {
				img.setPixelColor(x, y + 1, stripe);
			}
		}
	}
	QByteArray out;
	QBuffer buf(&out);
	buf.open(QIODevice::WriteOnly);
	img.save(&buf, "PNG");
	return out;
}

QByteArray makeMinimalWavBytes()
{
	// 16-bit mono PCM, 22050 Hz, 256 samples of a simple square tone.
	const quint32 sampleRate = 22050;
	const quint16 numChannels = 1;
	const quint16 bitsPerSample = 16;
	const quint32 sampleCount = 256;
	const quint32 dataSize = sampleCount * (bitsPerSample / 8);
	const quint32 chunkSize = 36 + dataSize;
	const quint32 byteRate = sampleRate * numChannels * (bitsPerSample / 8);
	const quint16 blockAlign = numChannels * (bitsPerSample / 8);

	QByteArray wav;
	wav.reserve(static_cast<int>(44 + dataSize));
	const auto appendU16 = [&wav](quint16 v) {
		char b[2];
		qToLittleEndian(v, b);
		wav.append(b, 2);
	};
	const auto appendU32 = [&wav](quint32 v) {
		char b[4];
		qToLittleEndian(v, b);
		wav.append(b, 4);
	};

	wav.append("RIFF", 4);
	appendU32(chunkSize);
	wav.append("WAVE", 4);
	wav.append("fmt ", 4);
	appendU32(16);
	appendU16(1);
	appendU16(numChannels);
	appendU32(sampleRate);
	appendU32(byteRate);
	appendU16(blockAlign);
	appendU16(bitsPerSample);
	wav.append("data", 4);
	appendU32(dataSize);
	for (quint32 i = 0; i < sampleCount; ++i) {
		const qint16 sample = ((i / 16) % 2 == 0) ? 4000 : -4000;
		char b[2];
		qToLittleEndian(sample, b);
		wav.append(b, 2);
	}
	return wav;
}

bool writeMinimalPak(const QString& path, const QVector<QPair<QString, QByteArray>>& entries)
{
	QByteArray pak;
	pak.resize(12);
	QVector<QPair<quint32, quint32>> extents;
	extents.reserve(entries.size());
	for (const auto& entry : entries) {
		const quint32 offset = static_cast<quint32>(pak.size());
		pak.append(entry.second);
		extents.push_back({offset, static_cast<quint32>(entry.second.size())});
	}
	const quint32 dirOffset = static_cast<quint32>(pak.size());
	const quint32 dirSize = static_cast<quint32>(entries.size() * 64);
	for (int i = 0; i < entries.size(); ++i) {
		QByteArray nameBytes = entries[i].first.toUtf8();
		nameBytes.truncate(55);
		QByteArray record(64, '\0');
		memcpy(record.data(), nameBytes.constData(), static_cast<size_t>(nameBytes.size()));
		qToLittleEndian(extents[i].first, record.data() + 56);
		qToLittleEndian(extents[i].second, record.data() + 60);
		pak.append(record);
	}
	memcpy(pak.data(), "PACK", 4);
	qToLittleEndian(dirOffset, pak.data() + 4);
	qToLittleEndian(dirSize, pak.data() + 8);
	return writeBytes(path, pak);
}

QStringList textureListIds(const QListWidget* list)
{
	QStringList out;
	if (!list) {
		return out;
	}
	for (int i = 0; i < list->count(); ++i) {
		if (const QListWidgetItem* item = list->item(i)) {
			const QString id = item->data(Qt::UserRole).toString();
			if (!id.isEmpty()) {
				out << id;
			}
		}
	}
	return out;
}

void collectTreePayloads(const QTreeWidgetItem* item, QStringList* out)
{
	if (!item || !out) {
		return;
	}
	const QString payload = item->data(0, Qt::UserRole).toString();
	if (!payload.isEmpty()) {
		out->append(payload);
	}
	for (int i = 0; i < item->childCount(); ++i) {
		collectTreePayloads(item->child(i), out);
	}
}

QStringList soundTreePayloads(const QTreeWidget* tree)
{
	QStringList out;
	if (!tree) {
		return out;
	}
	for (int i = 0; i < tree->topLevelItemCount(); ++i) {
		collectTreePayloads(tree->topLevelItem(i), &out);
	}
	return out;
}

void triggerScopeMenuAction(ApplicationShell& shell, const QString& buttonName, const QString& actionName)
{
	auto* btn = shell.findChild<QToolButton*>(buttonName);
	if (!btn || !btn->menu()) {
		return;
	}
	for (QAction* act : btn->menu()->actions()) {
		if (act->objectName() == actionName) {
			act->trigger();
			return;
		}
	}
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
	if (!expect(temp.isValid(), "temporary fixture directory")) {
		return 1;
	}

	const QString workspacesRoot = temp.filePath(QStringLiteral("workspaces"));
	qputenv("SLOPSTUDIO_WORKSPACES_DIR", workspacesRoot.toUtf8());
	StudioSettings::setOverrideFilePath(temp.filePath(QStringLiteral("settings.ini")));

	// 1. Create a mock Quake II installation with retail pak0.pak, Yamagi source port, and 2 installed mods (xatrix & foundry_extra)
	const QString q2Root = temp.filePath(QStringLiteral("games/quake2"));
	const QString q2Base = QDir(q2Root).filePath(QStringLiteral("baseq2"));
	const QString q2Xatrix = QDir(q2Root).filePath(QStringLiteral("xatrix"));
	const QString q2Extra = QDir(q2Root).filePath(QStringLiteral("foundry_extra"));
	const QByteArray retailTexBytes = makePngBytes(QColor(68, 86, 108), QColor(110, 140, 172));
	const QByteArray xatrixTexBytes = makePngBytes(QColor(126, 86, 152), QColor(200, 140, 224));
	const QByteArray retailWavBytes = makeMinimalWavBytes();
	expect(writeMinimalPak(QDir(q2Base).filePath(QStringLiteral("pak0.pak")), {
		{QStringLiteral("textures/retail/q2_steel.png"), retailTexBytes},
		{QStringLiteral("sound/retail/q2_alarm.wav"), retailWavBytes},
	}), "write mock Quake II retail pak0.pak");
	expect(writeMinimalPak(QDir(q2Xatrix).filePath(QStringLiteral("pak0.pak")), {
		{QStringLiteral("textures/xatrix/xatrix_panel.png"), xatrixTexBytes},
	}), "write mock xatrix mod pak0.pak");
	expect(writeMinimalPak(QDir(q2Extra).filePath(QStringLiteral("pak0.pak")), {
		{QStringLiteral("textures/extra/extra_grate.png"), retailTexBytes},
	}), "write mock foundry_extra mod pak0.pak");
	const QString q2PortExe = QDir(q2Root).filePath(QStringLiteral("yquake2.exe"));
	expect(writeBytes(q2PortExe, QByteArrayLiteral("MZ")), "write mock yquake2 source port executable");

	GameInstallationProfile q2Install;
	q2Install.id = QStringLiteral("q2-mock-install");
	q2Install.gameKey = QStringLiteral("quake2");
	q2Install.displayName = QStringLiteral("Quake II (Mock Retail)");
	q2Install.rootPath = q2Root;
	q2Install.executablePath = q2PortExe;
	q2Install.launchProfileId = QStringLiteral("quake2-source-port");
	q2Install.launchExtraArguments = QStringLiteral("+set developer 1");
	q2Install.basePackagePaths = {QDir(q2Base).filePath(QStringLiteral("pak0.pak"))};
	q2Install = normalizedGameInstallationProfile(q2Install);
	expect(q2Install.gamePackId == QStringLiteral("quake2") && q2Install.sourcePortName == QStringLiteral("Yamagi Quake II"),
		"Quake II installation auto-assigns game pack and infers Yamagi Quake II source port");

	StudioSettings settings;
	settings.setRestoreSession(false);
	settings.setReducedMotion(true);
	settings.setTheme(StudioTheme::Dark);
	settings.setTextScalePercent(100);
	settings.upsertGameInstallation(q2Install);
	settings.setSelectedGameInstallation(q2Install.id);
	settings.sync();
	applyStudioTheme(app, studioThemeTokens(StudioTheme::Dark, UiDensity::Standard, 100));

	// Prepare external assets to incorporate into the workspace
	const QString externalDir = temp.filePath(QStringLiteral("downloads/industrial_pack"));
	const QString extTexPath = QDir(externalDir).filePath(QStringLiteral("foundry_brick.png"));
	const QString extTrimPath = QDir(externalDir).filePath(QStringLiteral("foundry_trim.png"));
	const QString extSoundPath = QDir(externalDir).filePath(QStringLiteral("foundry_hum.wav"));
	const QByteArray brickPng = makePngBytes(QColor(178, 82, 42), QColor(232, 132, 26));
	const QByteArray trimPng = makePngBytes(QColor(92, 98, 108), QColor(216, 168, 64));
	expect(writeBytes(extTexPath, brickPng), "write external brick texture");
	expect(writeBytes(extTrimPath, trimPng), "write external trim texture");
	expect(writeBytes(extSoundPath, makeMinimalWavBytes()), "write external ambient sound");
	expect(writeBytes(QDir(externalDir).filePath(QStringLiteral("LICENSE.txt")),
		QByteArrayLiteral("CC-BY-4.0 Industrial Foundry Pack by Alex K.\n")), "write external LICENSE.txt");

	const QString captureRoot = qEnvironmentVariable("SLOPSTUDIO_TEST_CAPTURE_ROOT");
	const auto captureFrame = [&](ApplicationShell& shell, const QString& fileName, QWidget* overlayPopup = nullptr) {
		if (captureRoot.isEmpty()) {
			return;
		}
		QDir().mkpath(captureRoot);
		settle(10);
		QPixmap frame = shell.grab();
		if (overlayPopup && overlayPopup->isVisible()) {
			const QPixmap popupPix = overlayPopup->grab();
			const QPoint offset = shell.mapFromGlobal(overlayPopup->pos());
			QPainter painter(&frame);
			painter.drawPixmap(offset, popupPix);
			painter.end();
		}
		frame.save(QDir(captureRoot).filePath(fileName));
	};

	QString createdWorkspaceId;
	QString firstSavePointId;

	{
		ApplicationShell shell;
		shell.resize(1440, 900);
		shell.show();
		settle();

		// 1b. Verify super-simple Empty Workspace state on fresh launch & Settings > Game Installations
		auto* wsStack = shell.findChild<QStackedWidget*>(QStringLiteral("workspacePageStack"));
		expect(wsStack && wsStack->currentIndex() == 0, "fresh shell starts on super-simple empty Workspace chooser");

		// Inspect Settings > Game Installations (auto-assigned pack, source port, discovered selectable mods)
		if (auto* manageInstAct = shell.findChild<QAction*>(QStringLiteral("install.manage"))) {
			manageInstAct->trigger();
			settle(8);
		}
		auto* discoveredModsList = shell.findChild<QListWidget*>(QStringLiteral("installDiscoveredMods"));
		auto* installExeEdit = shell.findChild<QLineEdit*>(QStringLiteral("installEditExecutable"));
		expect(discoveredModsList && discoveredModsList->count() >= 2,
			"Settings > Game Installations discovers installed mods (xatrix, foundry_extra)",
			QStringLiteral("count=%1").arg(discoveredModsList ? discoveredModsList->count() : -1));
		expect(installExeEdit && installExeEdit->text().contains(QStringLiteral("yquake2")),
			"Settings > Game Installations displays per-install source port executable");
		captureFrame(shell, QStringLiteral("settings-game-installations-dark.png"));

		// Verify New Workspace dialog hides manual Game Pack dropdown (auto-assigned!) and lists discovered mods as selectable
		{
			ManagedWorkspaceDialog newWsDlg(settings.gameInstallations(), q2Install.id, nullptr, &shell);
			newWsDlg.show();
			settle(6);
			auto* gamePackCombo = newWsDlg.findChild<QComboBox*>(QStringLiteral("workspaceGamePackCombo"));
			auto* modsList = newWsDlg.findChild<QListWidget*>(QStringLiteral("workspaceModPacksList"));
			expect(gamePackCombo && !gamePackCombo->isVisible(),
				"New Workspace hides manual Game Pack dropdown when linked installation auto-assigns a pack");
			bool foundXatrix = false;
			bool foundExtra = false;
			for (int i = 0; modsList && i < modsList->count(); ++i) {
				const QString t = modsList->item(i)->text();
				if (t.contains(QStringLiteral("xatrix"), Qt::CaseInsensitive)) { foundXatrix = true; }
				if (t.contains(QStringLiteral("foundry_extra"), Qt::CaseInsensitive)) { foundExtra = true; }
			}
			expect(foundXatrix && foundExtra, "New Workspace pulls all installed mods from the game installation as selectable mods");
			if (!captureRoot.isEmpty()) {
				QDir().mkpath(captureRoot);
				newWsDlg.grab().save(QDir(captureRoot).filePath(QStringLiteral("new-workspace-dialog-dark.png")));
			}
			newWsDlg.close();
		}

		// Return to Workspace before creating workspaces
		shell.findChild<QAction*>(QStringLiteral("shell.mode.workspace"))->trigger();
		settle(6);

		// Also create a second workspace so quick-switchers & empty chooser display multiple workspaces.
		WorkspaceCreateRequest secondReq;
		secondReq.name = QStringLiteral("Cryo Depot");
		secondReq.installationId = q2Install.id;
		secondReq.createInitialSavePoint = true;
		QString error;
		expect(shell.createManagedWorkspaceFromRequest(secondReq, &error), "create secondary managed workspace", error);

		// 2. Create and activate primary isolated managed workspace bound to Quake II + selected xatrix mod
		WorkspaceCreateRequest req;
		req.name = QStringLiteral("Iron Foundry");
		req.description = QStringLiteral("Single-player Quake II industrial campaign episode.");
		req.installationId = q2Install.id;
		req.selectedMods = {QStringLiteral("xatrix")};
		req.standalone = false;
		req.createInitialSavePoint = true;

		expect(shell.createManagedWorkspaceFromRequest(req, &error), "create & open managed workspace in shell", error);
		expect(shell.hasActiveManagedWorkspace(), "active managed workspace set");
		expect(wsStack && wsStack->currentIndex() == 1, "active workspace switches Workspace page to streamlined active hub");
		expect(shell.activeManagedWorkspace()->gameKey == QStringLiteral("quake2")
				&& shell.activeManagedWorkspace()->gamePackId == QStringLiteral("quake2")
				&& shell.activeManagedWorkspace()->selectedMods.contains(QStringLiteral("xatrix")),
			"workspace inherits Quake II game pack and selected installed mod");
		expect(shell.openPackageDisplayName() == QStringLiteral("Iron Foundry"),
			"mounted workspace package uses workspace display name instead of 'content'", shell.openPackageDisplayName());
		if (auto* pipelineChoice = shell.findChild<QComboBox*>(QStringLiteral("buildPipelineChoice"))) {
			expect(pipelineChoice->currentData().toString() == QStringLiteral("quake2-full"),
				"Quake II managed workspace automatically selects Quake II full compile pipeline",
				pipelineChoice->currentData().toString());
		}
		createdWorkspaceId = shell.activeManagedWorkspaceId();

		// Verify NewLevelMapDialog inherits the active workspace's Quake II pack cleanly
		{
			NewLevelMapDialog newMapDlg(&shell);
			newMapDlg.setInitialPacks(shell.activeManagedWorkspace()->gamePackId, shell.activeManagedWorkspace()->modPackIds);
			expect(newMapDlg.request().game == QStringLiteral("quake2"), "NewLevelMapDialog pre-selects workspace game pack");
		}

		// Create a Quake II starter map and config script inside the workspace content/
		LevelMapCreateRequest mapReq;
		mapReq.game = QStringLiteral("quake2");
		mapReq.starterRoom = true;
		expect(shell.createLevelDocument(mapReq, &error), "create starter map", error);
		const QString mapPath = QDir(shell.activeManagedWorkspace()->contentPath).filePath(QStringLiteral("maps/foundry01.map"));
		expect(shell.saveLevelDocument(mapPath, true, &error), "save starter map in workspace content", error);
		const QString scriptPath = QDir(shell.activeManagedWorkspace()->contentPath).filePath(QStringLiteral("scripts/foundry.cfg"));
		expect(writeBytes(scriptPath, QByteArrayLiteral("// Foundry workspace config\nset foundry_mode 1\n")), "write workspace script");
		shell.openPathFromCommandLine(scriptPath);
		settle(8);

		// 3. Incorporate external textures & sound into the workspace (auto-flagged for credits/licence review)
		WorkspaceIncorporateOptions incOpts;
		incOpts.targetSubfolder = QStringLiteral("foundry");
		incOpts.status = WorkspaceAttributionStatus::NeedsReview;
		const WorkspaceIncorporateResult incRes = shell.incorporateIntoActiveWorkspace({extTexPath, extTrimPath, extSoundPath}, incOpts);
		expect(incRes.succeeded && incRes.copiedCount == 3, "incorporate 3 external assets into active workspace", incRes.error);

		// Mark one texture Verified so Credits panel shows both Needs Review and Verified entries cleanly
		expect(updateWorkspaceAttributions(*shell.activeManagedWorkspace(),
			{QStringLiteral("textures/foundry/foundry_trim.png")},
			WorkspaceAttributionStatus::Verified,
			QStringLiteral("Alex K."), QStringLiteral("CC-BY-4.0"), QStringLiteral("https://example.org/foundry-pack"),
			QStringLiteral("Verified against pack LICENSE.txt."), &error), "verify one texture credit", error);

		// Create a named save point
		expect(shell.createActiveWorkspaceSavePoint(QStringLiteral("Starter room & foundry texture pack"), QStringLiteral("v0.1"), &error),
			"create active workspace save point", error);
		firstSavePointId = shell.activeManagedWorkspace()->headSnapshotId;
		expect(!firstSavePointId.isEmpty(), "save point head id recorded");

		// 4. Test Level Editor asset scope filtering (Workspace + Game vs Workspace Only vs Game Only)
		shell.findChild<QAction*>(QStringLiteral("shell.mode.levels"))->trigger();
		settle(8);
		if (auto* texturesTab = shell.findChild<QAction*>(QStringLiteral("map.sidebar.textures"))) {
			texturesTab->trigger();
		}
		settle(8);

		auto* texList = shell.findChild<QListWidget*>(QStringLiteral("levelMapTextures"));
		auto* soundTree = shell.findChild<QTreeWidget*>(QStringLiteral("levelSoundList"));
		expect(texList != nullptr && soundTree != nullptr, "Levels texture list and sound tree exist");

		// Trigger Workspace + Game scope and wait for async folder package + retail baseq2 & selected xatrix mod readers
		triggerScopeMenuAction(shell, QStringLiteral("levelTextureScope"), QStringLiteral("levelTextureScopeWorkspaceGame"));
		const bool loadedBothTex = until([&]() {
			const QStringList ids = textureListIds(texList);
			return ids.contains(QStringLiteral("foundry/foundry_brick"), Qt::CaseInsensitive)
				&& ids.contains(QStringLiteral("retail/q2_steel"), Qt::CaseInsensitive)
				&& ids.contains(QStringLiteral("xatrix/xatrix_panel"), Qt::CaseInsensitive);
		});
		expect(loadedBothTex, "Workspace + Game texture browser shows workspace, base retail, and selected installation mod textures",
			textureListIds(texList).join(QStringLiteral(", ")));
		until([]() { return false; }, 350);
		captureFrame(shell, QStringLiteral("level-editor-workspace-and-game-textures.png"));

		// Check Sound browser under Workspace + Game
		if (auto* soundsTab = shell.findChild<QAction*>(QStringLiteral("map.sidebar.sounds"))) {
			soundsTab->trigger();
		}
		settle(8);
		const bool loadedBothSounds = until([&]() {
			const QStringList sounds = soundTreePayloads(soundTree);
			return sounds.contains(QStringLiteral("sound:sound/foundry/foundry_hum.wav"), Qt::CaseInsensitive)
				&& sounds.contains(QStringLiteral("sound:sound/retail/q2_alarm.wav"), Qt::CaseInsensitive);
		});
		expect(loadedBothSounds, "Workspace + Game sound browser shows both workspace and retail game sounds",
			soundTreePayloads(soundTree).join(QStringLiteral(", ")));

		// Switch to Workspace Only -> retail texture & retail sound must be filtered out
		if (auto* texturesTab = shell.findChild<QAction*>(QStringLiteral("map.sidebar.textures"))) {
			texturesTab->trigger();
		}
		settle(6);
		triggerScopeMenuAction(shell, QStringLiteral("levelTextureScope"), QStringLiteral("levelTextureScopeWorkspace"));
		settle(10);
		{
			const QStringList texIds = textureListIds(texList);
			expect(texIds.contains(QStringLiteral("foundry/foundry_brick"), Qt::CaseInsensitive)
					&& !texIds.contains(QStringLiteral("retail/q2_steel"), Qt::CaseInsensitive),
				"Workspace Only texture filter keeps workspace textures and hides retail textures",
				texIds.join(QStringLiteral(", ")));
		}
		until([]() { return false; }, 350);
		captureFrame(shell, QStringLiteral("level-editor-workspace-only-textures.png"));

		if (auto* soundsTab = shell.findChild<QAction*>(QStringLiteral("map.sidebar.sounds"))) {
			soundsTab->trigger();
		}
		settle(8);
		{
			const QStringList sounds = soundTreePayloads(soundTree);
			expect(sounds.contains(QStringLiteral("sound:sound/foundry/foundry_hum.wav"), Qt::CaseInsensitive)
					&& !sounds.contains(QStringLiteral("sound:sound/retail/q2_alarm.wav"), Qt::CaseInsensitive),
				"Workspace Only sound filter hides retail game sounds", sounds.join(QStringLiteral(", ")));
		}

		// Switch to Game Content Only -> workspace textures & sounds must be filtered out
		if (auto* texturesTab = shell.findChild<QAction*>(QStringLiteral("map.sidebar.textures"))) {
			texturesTab->trigger();
		}
		settle(6);
		triggerScopeMenuAction(shell, QStringLiteral("levelTextureScope"), QStringLiteral("levelTextureScopeGame"));
		settle(10);
		{
			const QStringList texIds = textureListIds(texList);
			expect(!texIds.contains(QStringLiteral("foundry/foundry_brick"), Qt::CaseInsensitive)
					&& texIds.contains(QStringLiteral("retail/q2_steel"), Qt::CaseInsensitive),
				"Game Content Only texture filter shows only retail game textures", texIds.join(QStringLiteral(", ")));
		}

		// Restore Workspace Only as saved preference for session persistence check
		triggerScopeMenuAction(shell, QStringLiteral("levelTextureScope"), QStringLiteral("levelTextureScopeWorkspace"));
		settle(6);

		// 4b. Test global Status Bar Workspace Quick-Switcher Popover directly from Levels
		QToolButton* projectChip = nullptr;
		for (QToolButton* btn : shell.findChildren<QToolButton*>(QStringLiteral("statusChip"))) {
			if (btn->accessibleName() == QLatin1String("Project status")) {
				projectChip = btn;
				break;
			}
		}
		expect(projectChip != nullptr, "status bar exposes Project/Workspace status chip");
		if (projectChip) {
			projectChip->click();
			settle(6);
			auto* statusPopover = shell.findChild<StudioPopover*>(QStringLiteral("statusWorkspacePopover"));
			expect(statusPopover && statusPopover->isVisible(), "clicking Project/Workspace status chip opens quick-switcher popover from Levels");
			bool foundSwitchBtn = false;
			bool foundCloseBtn = false;
			if (statusPopover) {
				for (const QPushButton* btn : statusPopover->findChildren<QPushButton*>()) {
					if (btn->text().contains(QStringLiteral("Cryo Depot"))) { foundSwitchBtn = true; }
					if (btn->text().contains(QStringLiteral("Close Workspace"))) { foundCloseBtn = true; }
				}
			}
			expect(foundSwitchBtn && foundCloseBtn,
				"status workspace popover includes 1-click Switch Workspace entry and Close Workspace button");
			captureFrame(shell, QStringLiteral("level-editor-status-workspace-popover.png"), statusPopover);
			if (statusPopover) {
				statusPopover->hide();
				settle(4);
			}
		}

		// 5. Modify a file, verify live uncommitted working row, then restore save point
		const QString brickInContent = QDir(shell.activeManagedWorkspace()->contentPath).filePath(QStringLiteral("textures/foundry/foundry_brick.png"));
		expect(writeBytes(brickInContent, QByteArrayLiteral("CORRUPTED_EDIT")), "modify workspace texture after save point");
		expect(shell.restoreActiveWorkspaceSavePoint(firstSavePointId, &error), "restore save point from shell", error);
		expect(readBytes(brickInContent) == brickPng, "restored workspace texture matches saved snapshot bytes");

		// 6. Inspect reworked Workspace module panels & capture showcase screenshots
		shell.findChild<QAction*>(QStringLiteral("shell.mode.workspace"))->trigger();
		settle(10);

		auto* managedList = shell.findChild<QListWidget*>(QStringLiteral("managedWorkspacesList"));
		auto* contentChart = shell.findChild<CompositionChart*>(QStringLiteral("workspaceContentChart"));
		auto* contentList = shell.findChild<QListWidget*>(QStringLiteral("workspaceContentList"));
		auto* savePointsList = shell.findChild<QListWidget*>(QStringLiteral("workspaceSavePointsList"));
		auto* creditsList = shell.findChild<QListWidget*>(QStringLiteral("workspaceCreditsList"));
		auto* creditsEditor = shell.findChild<QWidget*>(QStringLiteral("workspaceCreditsEditorPanel"));
		auto* hubTabs = shell.findChild<QTabWidget*>(QStringLiteral("workspaceContextTabs"));
		expect(managedList && managedList->count() >= 2, "Managed Workspaces list displays active and secondary workspaces");
		expect(contentChart && contentChart->isVisible() && !contentChart->slices().isEmpty(),
			"Workspace Content displays graphical CompositionChart breakdown");
		expect(contentList && contentList->count() >= 4, "Workspace Content panel lists maps, scripts, textures and sounds",
			QStringLiteral("count=%1").arg(contentList ? contentList->count() : -1));
		expect(savePointsList && savePointsList->count() >= 3, "Workspace Save Points lists initial, v0.1, and safety save points",
			QStringLiteral("count=%1").arg(savePointsList ? savePointsList->count() : -1));
		expect(creditsList && creditsList->count() == 2, "Workspace Credits panel defaults to pending assets needing review (2 pending)",
			QStringLiteral("count=%1").arg(creditsList ? creditsList->count() : -1));

		if (hubTabs) {
			hubTabs->setCurrentIndex(0); // Content
			captureFrame(shell, QStringLiteral("managed-workspace-content-dark.png"));

			hubTabs->setCurrentIndex(1); // Save Points
			captureFrame(shell, QStringLiteral("managed-workspace-savepoints-dark.png"));

			hubTabs->setCurrentIndex(2); // Credits
			creditsList->clearSelection();
			settle(4);
			expect(creditsEditor && !creditsEditor->isVisible(), "Credits inline editor hides progressively when nothing is selected");
			if (creditsList && creditsList->count() > 0) {
				creditsList->setCurrentRow(0);
				settle(4);
			}
			expect(creditsEditor && creditsEditor->isVisible(), "Credits inline editor reveals when an asset row is selected");
			captureFrame(shell, QStringLiteral("managed-workspace-credits-dark.png"));

			hubTabs->setCurrentIndex(0);
		}

		// Light theme capture for visual verification
		settings.setTheme(StudioTheme::Light);
		settings.sync();
		applyStudioTheme(app, studioThemeTokens(StudioTheme::Light, UiDensity::Standard, 100));
		captureFrame(shell, QStringLiteral("managed-workspace-content-light.png"));

		// 6b. Test incorporating an entry directly from an external PAK archive into the active workspace
		settings.setTheme(StudioTheme::Dark);
		settings.sync();
		applyStudioTheme(app, studioThemeTokens(StudioTheme::Dark, UiDensity::Standard, 100));
		shell.openPathFromCommandLine(QDir(q2Base).filePath(QStringLiteral("pak0.pak")));
		expect(until([&]() { return shell.openPackageDisplayName().compare(QStringLiteral("pak0.pak"), Qt::CaseInsensitive) == 0; }),
			"external pak0.pak mounted for archive incorporation test");
		const WorkspaceIncorporateResult archiveInc = shell.incorporatePackageEntriesIntoActiveWorkspace({QStringLiteral("textures/retail/q2_steel.png")});
		expect(archiveInc.succeeded && archiveInc.copiedCount == 1, "incorporate entry from external PAK archive into workspace", archiveInc.error);
		expect(QFileInfo::exists(QDir(shell.activeManagedWorkspace()->contentPath).filePath(QStringLiteral("textures/retail/q2_steel.png"))),
			"archive-incorporated texture copied into workspace content/");
		{
			WorkspaceAttributionLedger ledger;
			expect(loadWorkspaceAttributions(*shell.activeManagedWorkspace(), &ledger)
					&& ledger.find(QStringLiteral("textures/retail/q2_steel.png")) != nullptr
					&& ledger.find(QStringLiteral("textures/retail/q2_steel.png"))->notes.contains(QStringLiteral("pak0.pak")),
				"archive-incorporated asset flagged for credits review naming source pak0.pak");
		}
		// Remount workspace content before testing Close / Switch / Reopen cycle
		shell.openProjectAsPackage();
		expect(until([&]() { return shell.openPackageDisplayName() == QStringLiteral("Iron Foundry"); }),
			"remounted workspace content before closing");

		// Persist Levels mode on Iron Foundry, then test Close Workspace -> super-simple Empty Landing State -> Switch -> Reopen!
		shell.findChild<QAction*>(QStringLiteral("shell.mode.levels"))->trigger();
		settle(6);
		if (auto* closeWsAct = shell.findChild<QAction*>(QStringLiteral("workspace.close"))) {
			closeWsAct->trigger();
			settle(10);
		}
		expect(!shell.hasActiveManagedWorkspace(), "Close Workspace clears active managed workspace after auto-saving");
		expect(wsStack && wsStack->currentIndex() == 0, "Close Workspace returns to super-simple empty Workspace chooser");
		expect(managedList && managedList->count() >= 2, "Empty Workspace chooser displays all saved workspaces cleanly");
		captureFrame(shell, QStringLiteral("workspace-empty-dark.png"));

		settings.setTheme(StudioTheme::Light);
		settings.sync();
		applyStudioTheme(app, studioThemeTokens(StudioTheme::Light, UiDensity::Standard, 100));
		captureFrame(shell, QStringLiteral("workspace-empty-light.png"));

		// Verify zero files were placed inside the read-only game installation directory
		expect(!QFileInfo::exists(QDir(q2Root).filePath(QStringLiteral(".slopstudio")))
				&& !QFileInfo::exists(QDir(q2Root).filePath(QStringLiteral("workspace.json")))
				&& !QFileInfo::exists(QDir(q2Root).filePath(QStringLiteral("foundry"))),
			"game installation directory remains clean and untouched by workspaces and game packs");
	}

	// 7. Reopen the managed workspace in a fresh ApplicationShell and verify settings & session resumed
	{
		settings.setTheme(StudioTheme::Dark);
		settings.sync();
		applyStudioTheme(app, studioThemeTokens(StudioTheme::Dark, UiDensity::Standard, 100));

		ApplicationShell resumedShell;
		resumedShell.resize(1440, 900);
		resumedShell.show();
		settle();

		QString error;
		expect(resumedShell.openManagedWorkspace(createdWorkspaceId, &error), "reopen managed workspace in new shell", error);
		expect(until([&]() { return resumedShell.levelDocument().format != LevelMapFormat::Unknown; }),
			"resumed workspace reopened its saved level map");
		expect(resumedShell.levelAssetScope() == WorkspaceAssetScope::WorkspaceOnly,
			"resumed workspace restored saved level asset scope preference");
		const auto* modeStack = resumedShell.findChild<QStackedWidget*>(QStringLiteral("modeStack"));
		expect(modeStack && StudioMode(modeStack->currentIndex()) == StudioMode::Levels,
			"resumed workspace restored saved active module (Levels)");

		// 8. Standalone workspace disables retail game content completely
		ManagedWorkspace updated = *resumedShell.activeManagedWorkspace();
		updated.standalone = true;
		expect(saveManagedWorkspace(updated, &error), "enable standalone flag on workspace", error);
		expect(resumedShell.openManagedWorkspace(createdWorkspaceId, &error), "reopen workspace as standalone", error);
		settle(8);
		expect(resumedShell.levelAssetScope() == WorkspaceAssetScope::WorkspaceOnly,
			"standalone workspace enforces Workspace Only scope");
	}

	if (g_ok) {
		std::cout << "Managed workspace UI smoke test passed.\n";
	}
	return g_ok ? 0 : 1;
}
