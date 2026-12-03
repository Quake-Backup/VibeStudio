// The Mesh Editor's Game preview (UVSKIN-08): Shading > Game draws each
// surface with what the engine would put on it (core/model_game_preview.h),
// with the renderer, player colours and flood fill chosen here and the time
// running while the preview animates (held still under reduced motion).
#include "app/model_editor_dialog.h"
#include "app/model_viewport.h"
#include "app/studio_progress.h"
#include "core/material_library.h"
#include "core/material_script.h"
#include "core/model_game_preview.h"

#include <QBoxLayout>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QLabel>
#include <QPointer>
#include <QSpinBox>
#include <QThread>
#include <QTimer>

#include <algorithm>
#include <atomic>
#include <cmath>

namespace slopstudio
{

struct ModelEditorDialog::GameShaders
{
	QString key;
	// Tells one resolved set from the next with the same key (the empty set
	// shown while the scan runs, then its result).
	quint64 generation = 0;
	QHash<int, MaterialDefinition> definitions;
	QHash<int, MaterialImageSet> images;
};

// The skin each surface last composed to, with what it was composed from:
// the same inputs hand the viewport the same QImage, so it neither converts
// it again nor redraws its views. Only time-dependent surfaces compose again
// as the clock runs: a skin group or animMap at each new frame, a shader
// with tcMod or wave colours at each tick.
struct ModelEditorDialog::GameSkinCache
{
	struct Entry
	{
		QString key;
		bool ok = false;
		QString error;
		ModelGameSkin skin;
	};
	QHash<int, Entry> surfaces;
};

namespace
{
quint64 nextGameShadersGeneration()
{
	// The scan worker numbers its result too.
	static std::atomic<quint64> generation{0};
	return ++generation;
}
// What a surface's composition depends on in time: empty when nothing, else
// the skin group member, the animMap frames, or the time itself for stages
// that move continuously. `animated` says whether time matters at all.
QString gameSkinTimeKey(const ModelMesh &mesh, int surface, const MaterialDefinition *definition, const MaterialImageSet *images, double time,
						bool *animated)
{
	*animated = false;
	if (mesh.mdl.enabled && !mesh.embeddedSkins.isEmpty())
	{
		// As composeModelQuakeSkin picks the member (Quake's R_AliasSetupSkin).
		const ModelEmbeddedSkin *chosen = modelEmbeddedSkinForSurface(mesh, surface);
		if (!chosen)
			chosen = &mesh.embeddedSkins.first();
		if (chosen->intervals.isEmpty() || chosen->intervals.last() <= 0.0f)
			return {};
		*animated = true;
		const double cycle = chosen->intervals.last();
		const double within = time - std::floor(time / cycle) * cycle;
		int member = 0;
		while (member < chosen->intervals.size() - 1 && chosen->intervals.at(member) <= within)
			++member;
		return QString::number(member);
	}
	if (!definition || !images || definition->engine != MaterialEngine::Quake3)
		return {};
	QStringList frames;
	for (const auto &stage : definition->stages)
	{
		const bool animatedTexMod = std::any_of(stage.tcMods.cbegin(), stage.tcMods.cend(), [](const MaterialTexMod &mod) {
			return mod.kind == MaterialTexModKind::Scroll || mod.kind == MaterialTexModKind::Rotate ||
				   mod.kind == MaterialTexModKind::Stretch || mod.kind == MaterialTexModKind::Turbulent;
		});
		if (animatedTexMod || stage.rgbGen.source == MaterialColorSource::Wave || stage.alphaGen.source == MaterialColorSource::Wave)
		{
			// Tenths of a second, the timer's tick: a pick between ticks reuses it.
			*animated = true;
			return QStringLiteral("t") + QString::number(qint64(std::floor(time * 10.0)));
		}
		if (stage.imageKind == MaterialImageKind::Animation && !stage.animationFrames.isEmpty())
		{
			*animated = true;
			const qint64 index = qint64(std::floor(time * stage.animationFrequency));
			const qint64 count = stage.animationFrames.size();
			frames << QString::number(((index % count) + count) % count);
		}
	}
	return frames.join(QLatin1Char(','));
}

// The material name a surface asks for: its first skin path without the
// image extension, as Quake III looks shaders up.
QString shaderName(const ModelSurface &surface)
{
	QString name = surface.skinPaths.value(0);
	name.replace(QLatin1Char('\\'), QLatin1Char('/'));
	const int dot = int(name.lastIndexOf(QLatin1Char('.')));
	if (dot > int(name.lastIndexOf(QLatin1Char('/'))))
		name.truncate(dot);
	return name;
}
} // namespace

void ModelEditorDialog::addGamePreviewControls(QBoxLayout *row)
{
	m_gameRow = new QWidget;
	m_gameRow->setObjectName(QStringLiteral("meshGamePreview"));
	m_gameRow->setAccessibleName(QCoreApplication::translate("SlopStudioModelEditor", "Game preview"));
	auto *layout = new QHBoxLayout(m_gameRow);
	layout->setContentsMargins(0, 0, 0, 0);
	m_gameRenderer = new QComboBox;
	m_gameRenderer->setObjectName(QStringLiteral("meshGameRenderer"));
	m_gameRenderer->setAccessibleName(QCoreApplication::translate("SlopStudioModelEditor", "Quake renderer"));
	m_gameRenderer->setToolTip(QCoreApplication::translate("SlopStudioModelEditor",
		"How a Quake model's skin is drawn: GLQuake lights fullbright colours like the rest; modern ports keep them bright; "
		"the software renderer also samples point-wise."));
	m_gameRenderer->addItem(QCoreApplication::translate("SlopStudioModelEditor", "Modern port"), int(MaterialQuakeRenderer::ModernPort));
	m_gameRenderer->addItem(QCoreApplication::translate("SlopStudioModelEditor", "GLQuake"), int(MaterialQuakeRenderer::GLQuake));
	m_gameRenderer->addItem(QCoreApplication::translate("SlopStudioModelEditor", "Software"), int(MaterialQuakeRenderer::Software));
	layout->addWidget(m_gameRenderer);
	const auto colour = [&](const QString &name, const QString &accessible, const QString &prefix) {
		auto *spin = new QSpinBox;
		spin->setObjectName(name);
		spin->setRange(-1, 13);
		spin->setValue(-1);
		// -1 shows the skin's own colours.
		spin->setSpecialValueText(QCoreApplication::translate("SlopStudioModelEditor", "Skin colours"));
		spin->setPrefix(prefix);
		spin->setAccessibleName(accessible);
		spin->setToolTip(QCoreApplication::translate("SlopStudioModelEditor", "A Quake player colour row (0 to 13), as the color command sets it."));
		layout->addWidget(spin);
		return spin;
	};
	m_gameTop = colour(QStringLiteral("meshGameTopColour"), QCoreApplication::translate("SlopStudioModelEditor", "Player top colour"),
		QCoreApplication::translate("SlopStudioModelEditor", "Top "));
	m_gameBottom = colour(QStringLiteral("meshGameBottomColour"), QCoreApplication::translate("SlopStudioModelEditor", "Player bottom colour"),
		QCoreApplication::translate("SlopStudioModelEditor", "Bottom "));
	m_gameFloodFill = new QCheckBox(QCoreApplication::translate("SlopStudioModelEditor", "Flood fill"));
	m_gameFloodFill->setObjectName(QStringLiteral("meshGameFloodFill"));
	m_gameFloodFill->setAccessibleName(QCoreApplication::translate("SlopStudioModelEditor", "GLQuake flood fill"));
	m_gameFloodFill->setChecked(true);
	m_gameFloodFill->setToolTip(QCoreApplication::translate("SlopStudioModelEditor",
		"GLQuake and the GL ports fill the skin's background colour region from its edges when they load it; the software renderer does not."));
	layout->addWidget(m_gameFloodFill);
	m_gameStatus = new QLabel;
	m_gameStatus->setObjectName(QStringLiteral("meshGameStatus"));
	m_gameStatus->setTextFormat(Qt::PlainText);
	m_gameStatus->setAccessibleName(QCoreApplication::translate("SlopStudioModelEditor", "Game preview status"));
	m_gameStatus->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	layout->addWidget(m_gameStatus, 1);
	m_gameTimer = new QTimer(this);
	m_gameTimer->setObjectName(QStringLiteral("meshGameClock"));
	m_gameTimer->setInterval(100);
	connect(m_gameTimer, &QTimer::timeout, this, [this] { refreshGamePreview(); });
	connect(m_gameRenderer, &QComboBox::currentIndexChanged, this, [this] { refreshGamePreview(); });
	connect(m_gameTop, &QSpinBox::valueChanged, this, [this] { refreshGamePreview(); });
	connect(m_gameBottom, &QSpinBox::valueChanged, this, [this] { refreshGamePreview(); });
	connect(m_gameFloodFill, &QCheckBox::toggled, this, [this] { refreshGamePreview(); });
	m_gameRow->hide();
	row->addWidget(m_gameRow, 2);
}

void ModelEditorDialog::resolveGameShaders()
{
	const auto &mesh = m_document.mesh();
	if (!m_materialSource.archive || (mesh.mdl.enabled && !mesh.embeddedSkins.isEmpty()))
		return;
	QStringList names;
	for (const auto &surface : mesh.surfaces)
		names << shaderName(surface);
	const QString key = m_materialSource.revision + QLatin1Char('|') + names.join(QLatin1Char('|'));
	if (m_gameShaders && m_gameShaders->key == key)
		return;
	m_gameShaders = std::make_shared<GameShaders>();
	m_gameShaders->key = key;
	m_gameShaders->generation = nextGameShadersGeneration();
	// The library scan and image reads run on a worker; the result arrives
	// as a whole, so a half-read set never shows.
	const auto source = m_materialSource;
	const QPointer<ModelEditorDialog> self(this);
	if (m_gameShaderCancel)
		m_gameShaderCancel->store(true, std::memory_order_relaxed);
	auto cancel = std::make_shared<std::atomic_bool>(false);
	m_gameShaderCancel = cancel;
	auto *thread = QThread::create([self, source, names, key, cancel] {
		if (cancel->load(std::memory_order_relaxed))
			return;
		auto shaders = std::make_shared<GameShaders>();
		shaders->key = key;
		shaders->generation = nextGameShadersGeneration();
		MaterialLibraryOptions options;
		options.engines = {MaterialEngine::Quake3};
		const MaterialLibrary library = scanMaterialLibrary(*source.archive, options);
		if (cancel->load(std::memory_order_relaxed))
			return;
		MaterialImageSource images;
		images.archive = source.archive;
		images.revision = source.revision;
		images.paletteId = source.paletteId;
		images.maximumDimension = 512;
		for (int surface = 0; surface < names.size(); ++surface) {
			if (cancel->load(std::memory_order_relaxed))
				return;
			if (names.at(surface).isEmpty())
				continue;
			const int entry = library.indexOf(names.at(surface), MaterialEngine::Quake3);
			const MaterialDefinition definition = entry >= 0 ? library.definition(entry)
															 : implicitQuake3Material(names.at(surface), MaterialSurfaceContext::Model);
			shaders->definitions.insert(surface, definition);
			shaders->images.insert(surface, resolveMaterialImages(definition, images));
		}
		if (cancel->load(std::memory_order_relaxed))
			return;
		QMetaObject::invokeMethod(
			qApp, [self, shaders] {
				if (self && self->m_gameShaders && self->m_gameShaders->key == shaders->key) {
					self->m_gameShaders = shaders;
					self->refreshGamePreview();
				}
			},
			Qt::QueuedConnection);
	});
	const int token = studioWorkTracker().begin(QCoreApplication::translate("SlopStudioModelEditor", "Reading Game preview shaders"));
	m_gameShaderThreads.append({thread, token});
	connect(thread, &QThread::finished, this, [this, thread, token] {
		m_gameShaderThreads.removeOne({thread, token});
		studioWorkTracker().end(token);
		thread->deleteLater();
	});
	thread->start();
}

void ModelEditorDialog::stopGameShaderWorkers()
{
	if (m_gameShaderCancel)
		m_gameShaderCancel->store(true, std::memory_order_relaxed);
	const auto threads = m_gameShaderThreads;
	m_gameShaderThreads.clear();
	for (const auto &[thread, token] : threads) {
		if (thread) {
			thread->disconnect(this);
			thread->wait();
			delete thread;
		}
		studioWorkTracker().end(token);
	}
}

void ModelEditorDialog::refreshGamePreview()
{
	const bool active = m_renderMode && m_renderMode->currentIndex() == 4;
	if (m_gameRow)
		m_gameRow->setVisible(active);
	auto views = panes();
	if (!views.contains(m_preview))
		views.append(m_preview);
	if (!active) {
		if (m_gameTimer)
			m_gameTimer->stop();
		m_gameSkinCache.reset();
		for (auto *pane : std::as_const(views))
			if (pane && pane->gameSkinsActive())
				pane->setGameSkins({}, {}, false);
		return;
	}
	resolveGameShaders();
	const auto &mesh = m_document.mesh();
	ModelGamePreviewOptions options;
	options.quakeRenderer = MaterialQuakeRenderer(m_gameRenderer->currentData().toInt());
	options.topColor = m_gameTop->value();
	options.bottomColor = m_gameBottom->value();
	options.floodFill = m_gameFloodFill->isChecked();
	// Time runs while the preview animates; reduced motion holds it at zero.
	const bool still = m_preview->reducedMotion();
	if (!m_gameClock.isValid())
		m_gameClock.start();
	// A hidden editor holds the time last shown (showEvent lets go).
	if (!isVisible() && m_gameHeldTime < 0)
		m_gameHeldTime = m_gameShownTime;
	options.time = still ? 0.0 : m_gameHeldTime >= 0 ? m_gameHeldTime : double(m_gameClock.elapsed()) / 1000.0;
	if (!still)
		m_gameShownTime = options.time;
	QHash<int, QImage> skins, glows;
	QStringList notes;
	bool nearest = false;
	bool animated = false;
	if (!m_gameSkinCache)
		m_gameSkinCache = std::make_shared<GameSkinCache>();
	// Everything but the time that every surface's composition reads.
	const QString common = QStringLiteral("%1|%2|%3|%4|%5|%6")
							   .arg(int(options.quakeRenderer))
							   .arg(options.topColor)
							   .arg(options.bottomColor)
							   .arg(options.floodFill ? 1 : 0)
							   .arg(QString::fromLatin1(m_document.revisionFingerprint().toHex()))
							   .arg(m_gameShaders ? m_gameShaders->generation : 0);
	for (int surface = 0; surface < mesh.surfaces.size(); ++surface) {
		const MaterialDefinition *definition = m_gameShaders && m_gameShaders->definitions.contains(surface) ? &m_gameShaders->definitions[surface] : nullptr;
		const MaterialImageSet *images = m_gameShaders && m_gameShaders->images.contains(surface) ? &m_gameShaders->images[surface] : nullptr;
		const QImage fallback = m_surfaceImages.value(surface);
		// Only a surface drawn with its plain image reads the fallback (as
		// composeModelGameSkin chooses), so only then does its image count.
		const bool usesFallback = !(mesh.mdl.enabled && !mesh.embeddedSkins.isEmpty()) &&
								  !(definition && images && definition->engine == MaterialEngine::Quake3);
		bool timed = false;
		const QString key = common + QLatin1Char('|') + (usesFallback ? QString::number(fallback.cacheKey()) : QString()) + QLatin1Char('|') +
							gameSkinTimeKey(mesh, surface, definition, images, options.time, &timed);
		animated = animated || timed;
		auto &entry = m_gameSkinCache->surfaces[surface];
		if (entry.key != key) {
			entry = {};
			entry.key = key;
			entry.ok = composeModelGameSkin(mesh, surface, definition, images, fallback, options, &entry.skin, &entry.error);
			// How many compositions ran, for the tests of this cache.
			m_gameRow->setProperty("gameSkinsComposed", m_gameRow->property("gameSkinsComposed").toInt() + 1);
		}
		const ModelGameSkin &skin = entry.skin;
		if (!entry.ok) {
			if (!entry.error.isEmpty() && !notes.contains(entry.error))
				notes << entry.error;
			continue;
		}
		skins.insert(surface, skin.base);
		if (!skin.glow.isNull())
			glows.insert(surface, skin.glow);
		nearest = nearest || skin.nearest;
		for (const QString &note : std::as_const(skin.notes))
			if (!notes.contains(note))
				notes << note;
	}
	for (auto it = m_gameSkinCache->surfaces.begin(); it != m_gameSkinCache->surfaces.end();)
		it = it.key() >= mesh.surfaces.size() ? m_gameSkinCache->surfaces.erase(it) : std::next(it);
	for (auto *pane : std::as_const(views))
		if (pane)
			pane->setGameSkins(skins, glows, nearest);
	// A hidden editor keeps its clock but not its timer (hideEvent).
	if (animated && !still && isVisible()) {
		if (!m_gameTimer->isActive())
			m_gameTimer->start();
	} else {
		m_gameTimer->stop();
	}
	const QString summary = skins.isEmpty() ? QCoreApplication::translate("SlopStudioModelEditor", "Nothing to draw as the game would; Material images are shown.")
											: notes.join(QLatin1Char(' '));
	if (m_gameStatus->text() != summary) {
		m_gameStatus->setText(summary);
		m_gameStatus->setToolTip(summary);
		m_gameStatus->setAccessibleDescription(summary);
	}
}

} // namespace slopstudio
