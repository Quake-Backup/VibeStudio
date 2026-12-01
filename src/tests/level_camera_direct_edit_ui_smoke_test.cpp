#include "app/application_shell.h"
#include "app/level_palette_tree.h"
#include "app/map_viewport.h"
#include "app/model_viewport.h"
#include "app/studio_theme.h"
#include "core/level_prefab.h"
#include "core/level_scene.h"
#include "core/level_scene_locks.h"
#include "tests/doom_preview_test_helpers.h"
#include "tests/render_test_support.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFont>
#include <QKeyEvent>
#include <QListWidget>
#include <QMimeData>
#include <QMouseEvent>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTimer>

#include <cmath>
#include <iostream>
#include <memory>

using namespace slopstudio;

namespace {

bool expect(bool value, const char* message, const QString& detail = {})
{
	if (!value) {
		std::cerr << "FAIL: " << message;
		if (!detail.isEmpty()) {
			std::cerr << ": " << detail.toStdString();
		}
		std::cerr << '\n';
	}
	return value;
}

void drain(int milliseconds = 30)
{
	QEventLoop loop;
	QTimer::singleShot(milliseconds, &loop, &QEventLoop::quit);
	loop.exec(QEventLoop::ExcludeUserInputEvents);
}

bool until(const std::function<bool()>& ready)
{
	QElapsedTimer elapsed;
	elapsed.start();
	while (!ready() && elapsed.elapsed() < 30000) {
		drain();
	}
	return ready();
}

bool settle(ModelViewport& view)
{
	return until([&] {
		QImage target(view.size(), QImage::Format_ARGB32_Premultiplied);
		target.fill(Qt::transparent);
		view.render(&target);
		return view.acceptsSceneInput() && !view.isRendering();
	});
}

void paintThemes(QApplication& app, ModelViewport& view)
{
	for (const StudioTheme theme : {StudioTheme::Dark, StudioTheme::Light, StudioTheme::HighContrastDark}) {
		applyStudioTheme(app, studioThemeTokens(theme, UiDensity::Standard, 100));
		view.setHighContrast(theme == StudioTheme::HighContrastDark);
		QImage target(view.size(), QImage::Format_ARGB32_Premultiplied);
		target.fill(Qt::transparent);
		view.render(&target);
	}
	applyStudioTheme(app, studioThemeTokens(StudioTheme::Dark, UiDensity::Standard, 100));
	view.setHighContrast(false);
	settle(view);
}

QString entityKeyValue(const LevelMapEntity& entity, const QString& key)
{
	for (const LevelMapProperty& property : entity.properties) {
		if (property.key.compare(key, Qt::CaseInsensitive) == 0) {
			return property.value;
		}
	}
	return {};
}

} // namespace

int main(int argc, char** argv)
{
	qputenv("QT_QPA_PLATFORM", "offscreen");
#ifdef Q_OS_WIN
	qputenv("QT_QPA_FONTDIR", QDir(qEnvironmentVariable("SystemRoot")).filePath("Fonts").toLocal8Bit());
#endif
	QApplication app(argc, argv);
	if (const int skip = slopstudio::test_support::exitCodeWithoutRenderer("level-camera-direct-edit-ui-smoke"); skip >= 0) {
		return skip;
	}
#ifdef Q_OS_WIN
	QApplication::setFont(QFont(QStringLiteral("Segoe UI")));
#endif

	QTemporaryDir temp;
	QString error;
	bool ok = temp.isValid();
	StudioSettings::setOverrideFilePath(temp.filePath("settings.ini"));
	StudioSettings settings;
	settings.setReducedMotion(true);
	settings.setRestoreSession(false);
	settings.setSelectedEditorProfileId(QStringLiteral("trenchbroom"));
	settings.setLevelViewLayoutPreference(QStringLiteral("four-views"));
	settings.sync();
	applyStudioTheme(app, studioThemeTokens(StudioTheme::Dark, UiDensity::Standard, 100));

	// Build a clean Quake map fixture with one box brush and two scene layers (one locked).
	LevelMapCreateRequest create;
	create.starterRoom = false;
	LevelMapDocument fixture;
	ok &= createLevelMap(create, &fixture, &error);
	ok &= addLevelMapBoxBrush(&fixture, {-64, -64, 0, true}, {64, 64, 64, true}, QStringLiteral("studio/camera"), nullptr, &error);
	QString layerId;
	QString lockedId;
	ok &= createLevelSceneNode(&fixture, LevelSceneNodeKind::Layer, QStringLiteral("Drops"), {}, &layerId, &error);
	ok &= createLevelSceneNode(&fixture, LevelSceneNodeKind::Layer, QStringLiteral("Locked"), {}, &lockedId, &error);
	ok &= setLevelSceneLocked(&fixture, lockedId, true, &error);

	const QString sourcePath = temp.filePath("direct_edit.map");
	ok &= tests::doom::write(sourcePath, serializeLevelMap(fixture).bytes);

	// Also create a small standalone prefab on disk to test 3D prefab surface drops.
	LevelMapDocument prefabSource;
	ok &= createLevelMap(create, &prefabSource, &error);
	int prefabBrushId = -1;
	ok &= addLevelMapBoxBrush(&prefabSource, {-16, -16, 0, true}, {16, 16, 32, true}, QStringLiteral("studio/prefab"), &prefabBrushId, &error);
	setLevelMapSelection(&prefabSource, {{LevelMapSelectionKind::QuakeBrush, prefabBrushId}});
	LevelPrefab prefab;
	LevelPrefabCreateRequest prefabReq;
	prefabReq.name = QStringLiteral("Crate");
	ok &= expect(createLevelPrefab(prefabSource, prefabReq, &prefab, nullptr, &error), "create prefab fixture", error);
	const QString prefabPath = temp.filePath("crate.vprefab");
	ok &= expect(writeLevelPrefab(prefab, prefabPath, true, false, nullptr, &error), "write prefab fixture", error);

	ApplicationShell shell;
	shell.resize(1700, 1100);
	shell.show();
	shell.openPathFromCommandLine(sourcePath);
	shell.findChild<QAction*>("shell.mode.levels")->trigger();

	auto* camera = shell.findChild<ModelViewport*>("mapPreview3D");
	auto* textures = shell.findChild<QListWidget*>("levelMapTextures");
	auto* clearance = shell.findChild<QDoubleSpinBox*>("levelCameraPlacementClearance");
	auto* destination = shell.findChild<QComboBox*>("levelSceneCreation");
	auto* undoAction = shell.findChild<QAction*>("map.undo");
	if (!expect(camera && textures && clearance && destination && undoAction, "camera direct edit widgets exist")) {
		return 1;
	}
	ok &= until([&] { return shell.levelDocument().sourcePath == sourcePath && camera->acceptsSceneInput() && camera->hasMesh(); });
	ok &= expect(camera->acceptDrops(), "3D camera accepts drag-and-drop in level camera mode");

	// Aim squarely at the -X face (x = -64, normal = -1, 0, 0).
	camera->setCameraView({-200, 0, 32}, 0, 0);
	ok &= settle(*camera);
	const QPointF aim(camera->width() * 0.5, camera->height() * 0.5);
	clearance->setValue(0.0);
	destination->setCurrentIndex(destination->findData(layerId));

	// 1. Live 3D surface drop preview & theme rendering (entity and texture payloads).
	ok &= expect(camera->beginPaletteDropPreview(QStringLiteral("entity:light"), aim), "begin 3D entity drop preview");
	ok &= expect(camera->paletteDropActive() && camera->paletteDropHasSurface()
			&& std::abs(camera->paletteDropSurface().position[0] + 64.0) < 1e-4
			&& camera->paletteDropSurface().normal[0] < -0.999
			&& camera->paletteDropSummary().contains(QStringLiteral("light")),
		"3D drop preview samples exact wall point and normal", camera->paletteDropSummary());
	paintThemes(app, *camera);

	ok &= expect(camera->beginPaletteDropPreview(QStringLiteral("texture:base/brick"), aim), "begin 3D texture drop preview");
	ok &= expect(camera->paletteDropActive() && camera->paletteDropHasSurface()
			&& camera->paletteDropSummary().contains(QStringLiteral("base/brick")),
		"3D texture drop preview reports surface material", camera->paletteDropSummary());
	paintThemes(app, *camera);
	camera->clearPaletteDropPreview();
	ok &= expect(!camera->paletteDropActive(), "clearPaletteDropPreview clears active drop state");

	// 2. MapTextureList emits texture:<name> MIME payload for dragging from Textures browser.
	auto* textureList = dynamic_cast<MapTextureList*>(textures);
	ok &= expect(textureList != nullptr && textureList->dragEnabled(), "Textures list is a draggable MapTextureList");
	if (textureList && textureList->count() > 0) {
		QListWidgetItem* firstTile = textureList->item(0);
		std::unique_ptr<QMimeData> mime(textureList->textureMimeData({firstTile}));
		const QString payload = mime ? QString::fromUtf8(mime->data(QString::fromLatin1(kMapPaletteMimeType))) : QString();
		ok &= expect(payload.startsWith(QStringLiteral("texture:")) && payload.contains(QStringLiteral("studio/camera")),
			"MapTextureList produces texture:<name> MIME data", payload);
	}

	const QByteArray baseline = serializeLevelMap(shell.levelDocument()).bytes;

	// 3. Entity drop onto 3D surface + single undo.
	const qsizetype baseEntities = shell.levelDocument().entities.size();
	ok &= expect(camera->dropPalettePayloadAt(QStringLiteral("entity:light"), aim), "drop entity onto 3D wall");
	ok &= expect(shell.levelDocument().entities.size() == baseEntities + 1, "entity drop adds one entity", shell.statusBar()->currentMessage());
	if (shell.levelDocument().entities.size() == baseEntities + 1) {
		const LevelMapEntity& placed = shell.levelDocument().entities.last();
		ok &= expect(placed.className == QStringLiteral("light") && placed.origin.x <= -72.0 && placed.origin.y == 0.0 && placed.origin.z == 32.0
				&& levelSceneMembership(shell.levelDocument().scene, QStringLiteral("entity:%1").arg(placed.id)) == layerId,
			"dropped entity sits flush outside wall on active creation layer");
	}
	undoAction->trigger();
	ok &= expect(serializeLevelMap(shell.levelDocument()).bytes == baseline, "single undo reverts 3D entity drop");
	ok &= settle(*camera);

	// 4. Brush entity drop onto 3D surface + single undo.
	const qsizetype baseBrushes = shell.levelDocument().brushes.size();
	ok &= expect(camera->dropPalettePayloadAt(QStringLiteral("brush-entity:func_detail"), aim), "drop brush entity onto 3D wall");
	ok &= expect(shell.levelDocument().brushes.size() == baseBrushes + 1 && shell.levelDocument().entities.size() == baseEntities + 1
			&& shell.levelDocument().entities.last().className == QStringLiteral("func_detail"),
		"brush entity drop creates box brush tied to func_detail", shell.statusBar()->currentMessage());
	undoAction->trigger();
	ok &= expect(serializeLevelMap(shell.levelDocument()).bytes == baseline, "single undo reverts 3D brush-entity drop");
	ok &= settle(*camera);

	// 5. Model drop onto 3D surface + single undo (default map is Quake III -> .md3).
	ok &= expect(camera->dropPalettePayloadAt(QStringLiteral("model:models/mapobjects/lamp.md3"), aim), "drop model onto 3D wall");
	ok &= expect(shell.levelDocument().entities.size() == baseEntities + 1
			&& entityKeyValue(shell.levelDocument().entities.last(), QStringLiteral("model")) == QStringLiteral("models/mapobjects/lamp.md3")
			&& shell.levelDocument().entities.last().origin.x <= -72.0,
		"model drop creates model entity outside wall", shell.statusBar()->currentMessage());
	undoAction->trigger();
	ok &= expect(serializeLevelMap(shell.levelDocument()).bytes == baseline, "single undo reverts 3D model drop");
	ok &= settle(*camera);

	// 6. Sound drop onto 3D surface + single undo (Quake III retains sound/ prefix).
	ok &= expect(camera->dropPalettePayloadAt(QStringLiteral("sound:sound/ambience/hum.wav"), aim), "drop sound onto 3D wall");
	ok &= expect(shell.levelDocument().entities.size() == baseEntities + 1
			&& entityKeyValue(shell.levelDocument().entities.last(), QStringLiteral("noise")) == QStringLiteral("sound/ambience/hum.wav")
			&& shell.levelDocument().entities.last().origin.x <= -72.0,
		"sound drop creates speaker entity outside wall", shell.statusBar()->currentMessage());
	undoAction->trigger();
	ok &= expect(serializeLevelMap(shell.levelDocument()).bytes == baseline, "single undo reverts 3D sound drop");
	ok &= settle(*camera);

	// 7. Prefab drop onto 3D surface + single undo.
	ok &= expect(camera->dropPalettePayloadAt(QStringLiteral("prefab-file:") + prefabPath, aim), "drop prefab onto 3D wall");
	ok &= expect(shell.levelDocument().brushes.size() == baseBrushes + 1, "prefab drop inserts prefab brush", shell.statusBar()->currentMessage());
	undoAction->trigger();
	ok &= expect(serializeLevelMap(shell.levelDocument()).bytes == baseline, "single undo reverts 3D prefab drop");
	ok &= settle(*camera);

	// 8. Texture drop onto hit 3D brush face paints only that face + single undo.
	ok &= expect(camera->dropPalettePayloadAt(QStringLiteral("texture:base/metal"), aim), "drop texture onto 3D brush face");
	int metalFaces = 0;
	int originalFaces = 0;
	for (const LevelMapBrushFace& face : shell.levelDocument().brushes.first().faces) {
		if (face.textureName == QStringLiteral("base/metal")) {
			++metalFaces;
		} else if (face.textureName == QStringLiteral("studio/camera")) {
			++originalFaces;
		}
	}
	ok &= expect(metalFaces == 1 && originalFaces == 5, "texture drop paints only the hit brush face", shell.statusBar()->currentMessage());
	undoAction->trigger();
	ok &= expect(serializeLevelMap(shell.levelDocument()).bytes == baseline, "single undo reverts 3D texture drop");
	ok &= settle(*camera);

	// 9. Locked creation layer refuses 3D entity drop without mutating document.
	destination->setCurrentIndex(destination->findData(lockedId));
	ok &= expect(camera->dropPalettePayloadAt(QStringLiteral("entity:light"), aim), "dispatch drop on locked layer");
	ok &= expect(serializeLevelMap(shell.levelDocument()).bytes == baseline, "locked creation layer refuses 3D entity drop",
		shell.statusBar()->currentMessage());
	destination->setCurrentIndex(destination->findData(layerId));

	// 10. Void/space drop places entity along camera ray cleanly when aiming into empty space.
	camera->setCameraView({-200, 0, 32}, 180, 0);
	ok &= settle(*camera);
	ok &= expect(camera->dropPalettePayloadAt(QStringLiteral("entity:info_null"), aim), "drop entity into open space");
	ok &= expect(shell.levelDocument().entities.size() == baseEntities + 1
			&& shell.levelDocument().entities.last().className == QStringLiteral("info_null")
			&& shell.levelDocument().entities.last().origin.x < -300.0,
		"void drop places entity along view ray", shell.statusBar()->currentMessage());
	undoAction->trigger();
	ok &= expect(serializeLevelMap(shell.levelDocument()).bytes == baseline, "single undo reverts 3D void drop");

	// 11. 3D Duplicate-Drag: semantic signal + live mouse/keyboard Alt+Ctrl drag and HUD pills.
	camera->setCameraView({-200, 0, 32}, 0, 0);
	ok &= settle(*camera);
	// Click brush 0 to select it.
	{
		const QPointF globalAim = camera->mapToGlobal(aim.toPoint());
		QMouseEvent press(QEvent::MouseButtonPress, aim, globalAim, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
		QMouseEvent release(QEvent::MouseButtonRelease, aim, globalAim, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
		QCoreApplication::sendEvent(camera, &press);
		QCoreApplication::sendEvent(camera, &release);
	}
	ok &= until([&] { return !shell.levelDocument().selection.isEmpty(); });
	ok &= settle(*camera);

	// Direct duplicateMoveRequested signal verification (exact offset + 1 undo).
	const QByteArray selectedBytes = serializeLevelMap(shell.levelDocument()).bytes;
	Q_EMIT camera->duplicateMoveRequested(128.0, 0.0, 0.0);
	ok &= expect(shell.levelDocument().brushes.size() == baseBrushes + 1, "duplicateMoveRequested duplicates brush",
		shell.statusBar()->currentMessage());
	if (shell.levelDocument().brushes.size() == baseBrushes + 1) {
		LevelMapVec3 low, high;
		ok &= expect(levelMapSelectionBounds(shell.levelDocument(), &low, &high)
				&& std::abs(low.x - 64.0) < 1e-4 && std::abs(high.x - 192.0) < 1e-4,
			"duplicated brush is selected at the exact offset");
	}
	undoAction->trigger();
	ok &= expect(serializeLevelMap(shell.levelDocument()).bytes == selectedBytes, "single undo reverts 3D duplicate-drag");
	ok &= settle(*camera);

	// Live mouse drag on selected brush: press -> move -> Alt vertical toggle -> Ctrl duplicate toggle -> render pill -> release.
	{
		const QPointF startPos = aim;
		const QPointF horizPos = aim + QPointF(48.0, 0.0);
		const QPointF vertPos = aim + QPointF(48.0, -48.0);
		QMouseEvent press(QEvent::MouseButtonPress, startPos, camera->mapToGlobal(startPos.toPoint()),
			Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
		QCoreApplication::sendEvent(camera, &press);

		QMouseEvent moveHoriz(QEvent::MouseMove, horizPos, camera->mapToGlobal(horizPos.toPoint()),
			Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
		QCoreApplication::sendEvent(camera, &moveHoriz);
		ok &= expect(camera->isMovingSelection() && !camera->isMovingVertically() && !camera->isDuplicatingSelection(),
			"plain 3D drag starts horizontal move");

		QKeyEvent altPress(QEvent::KeyPress, Qt::Key_Alt, Qt::AltModifier);
		QCoreApplication::sendEvent(camera, &altPress);
		ok &= expect(camera->isMovingVertically(), "pressing Alt mid-drag switches 3D move to vertical");

		QMouseEvent moveVert(QEvent::MouseMove, vertPos, camera->mapToGlobal(vertPos.toPoint()),
			Qt::NoButton, Qt::LeftButton, Qt::AltModifier | Qt::ControlModifier);
		QCoreApplication::sendEvent(camera, &moveVert);
		ok &= expect(camera->isMovingVertically() && camera->isDuplicatingSelection(),
			"holding Ctrl during 3D drag switches live drag to duplicate mode");
		paintThemes(app, *camera);

		QMouseEvent release(QEvent::MouseButtonRelease, vertPos, camera->mapToGlobal(vertPos.toPoint()),
			Qt::LeftButton, Qt::NoButton, Qt::AltModifier | Qt::ControlModifier);
		QCoreApplication::sendEvent(camera, &release);
		ok &= expect(!camera->isMovingSelection(), "releasing mouse ends 3D move/duplicate drag");
		ok &= expect(shell.levelDocument().brushes.size() == baseBrushes + 1,
			"releasing Ctrl+Alt 3D drag commits duplicated brush at offset", shell.statusBar()->currentMessage());
		undoAction->trigger();
		ok &= expect(serializeLevelMap(shell.levelDocument()).bytes == selectedBytes, "undo reverts live Ctrl+Alt duplicate drag");
	}
	ok &= settle(*camera);

	// 12. Exercise live Resize HUD pill painting in Dark / Light / High-Contrast themes.
	const auto handles = camera->selectionResizeHandles();
	for (int h = 0; h < kBoxResizeFaceHandles; ++h) {
		if (std::isfinite(handles[h].x()) && std::isfinite(handles[h].y())) {
			if (camera->beginSelectionResize(handles[h])) {
				camera->updateSelectionResize(handles[h] + QPointF(24.0, 0.0), Qt::AltModifier);
				paintThemes(app, *camera);
				camera->finishSelectionResize(false);
			}
			break;
		}
	}

	// 13. Doom 3D floor drop accepts floor and rejects ceiling.
	LevelMapCreateRequest doomCreate;
	doomCreate.game = QStringLiteral("doom");
	doomCreate.starterRoom = true;
	ok &= shell.createLevelDocument(doomCreate, &error);
	ok &= settle(*camera);
	const qsizetype baseThings = shell.levelDocument().doomThings.size();
	camera->setCameraView({-64, -64, 64}, 0, -89);
	ok &= settle(*camera);
	ok &= expect(camera->dropPalettePayloadAt(QStringLiteral("thing:1"), aim), "drop Doom thing onto floor");
	ok &= expect(shell.levelDocument().doomThings.size() == baseThings + 1
			&& shell.levelDocument().doomThings.last().x == -64 && shell.levelDocument().doomThings.last().y == -64,
		"Doom floor drop creates thing at floor coordinates", shell.statusBar()->currentMessage());
	undoAction->trigger();
	ok &= settle(*camera);
	camera->setCameraView({-64, -64, 64}, 0, 89);
	ok &= settle(*camera);
	ok &= expect(camera->dropPalettePayloadAt(QStringLiteral("thing:1"), aim), "dispatch Doom thing drop on ceiling");
	ok &= expect(shell.levelDocument().doomThings.size() == baseThings, "Doom ceiling rejects thing drop");

	return ok ? 0 : 1;
}
