#include "app/level_preview_worker.h"
#include "app/studio_progress.h"
#include "core/map_assets.h"
#include "core/doom_preview_geometry.h"
#include "core/entity_definitions.h"
#include "core/level_model_appearance.h"
#include "core/material_library.h"
#include "core/package_staging.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QThread>
#include <QTimer>
#include <atomic>

namespace slopstudio
{
namespace
{
QString materialKey(const LevelPreviewRequest &request)
{
	QCryptographicHash hash(QCryptographicHash::Sha256);
	const auto add = [&](const QString &value) {
		hash.addData(value.toUtf8());
		hash.addData(QByteArrayView("\0", 1));
	};
	add(request.assetKey);
	add(request.options.paletteId);
	add(materialDialectId(request.options.materialDialect));
	add(request.baseKey);
	add(request.document.engineFamily);
	add(QString::number(static_cast<int>(request.document.format)));
	if (request.options.entityDefinitions) {
		add(QString::number(request.options.entityDefinitions->classes.size()));
		for (const auto &source : request.options.entityDefinitions->sourcePaths) {
			add(source);
		}
	}
	for (const auto &use : levelMapTextureUsage(request.document)) {
		add(use.name);
	}
	if (request.document.format == LevelMapFormat::DoomWad) {
		QStringList materialKinds;
		for (const auto& side : request.document.doomSidedefs) {
			for (const auto& name : {side.upperTexture, side.lowerTexture, side.middleTexture}) { materialKinds << doomPreviewMaterialKey(name, false); }
		}
		for (const auto& sector : request.document.doomSectors) {
			materialKinds << doomPreviewMaterialKey(sector.floorTexture, true) << doomPreviewMaterialKey(sector.ceilingTexture, true);
		}
		materialKinds.removeDuplicates(); materialKinds.sort();
		for (const auto& material : materialKinds) { add(material); }
	}
	QStringList models;
	for (const auto &entity : request.document.entities) {
		const auto appearance = levelModelAppearance(request.document, entity, request.options.entityDefinitions.get());
		// An idTech4 entity without a model key may draw its class's model,
		// so its class key counts too.
		if (!appearance.cacheKey.isEmpty()) {
			models << QString::number(entity.id) + QLatin1Char(':') + appearance.cacheKey;
		}
	}
	models.removeDuplicates();
	models.sort();
	for (const auto &model : models) {
		add(model);
	}
	add(QString::number(request.options.materialLimit));
	add(QString::number(request.options.modelLimit));
	add(QString::number(request.options.entryByteLimit));
	add(QString::number(request.options.totalReadByteLimit));
	add(QString::number(request.options.imageByteLimit));
	add(QString::number(request.options.previewDimension));
	return QString::fromLatin1(hash.result().toHex());
}
} // namespace
struct LevelPreviewWorker::Work {
	std::atomic_bool cancelled{false};
	std::atomic_int done{0}, total{0};
	quint64 serial = 0;
	QString cacheKey;
	MapBrushGeometryCache geometryCache;
	LevelPreviewResult result;
};
LevelPreviewWorker::LevelPreviewWorker(QObject *parent) : QObject(parent)
{
	// Precise, as the camera's own fly and drive timers are: a coarse timer on
	// Windows is a low-priority WM_TIMER that only arrives once the message
	// queue is empty, so while paints outlast their update requests (a slow
	// camera, a busy machine) the debounce never fired and the camera waited
	// for its rebuild indefinitely.
	m_timer = new QTimer(this);
	m_timer->setTimerType(Qt::PreciseTimer);
	m_timer->setInterval(100);
	connect(m_timer, &QTimer::timeout, this, [this] {
		if (m_work && m_work->serial == m_serial) {
			const int done = m_work->done.load();
			const int total = m_work->total.load();
			if (m_workToken && total > 0) {
				studioWorkTracker().setProgress(m_workToken, {done, total});
			}
			if (progress) {
				progress(done, total);
			}
		}
	});
	m_debounce = new QTimer(this);
	m_debounce->setTimerType(Qt::PreciseTimer);
	m_debounce->setSingleShot(true);
	m_debounce->setInterval(60);
	connect(m_debounce, &QTimer::timeout, this, &LevelPreviewWorker::startPending);
}
LevelPreviewWorker::~LevelPreviewWorker()
{
	reset();
	if (m_thread) {
		m_thread->disconnect(this);
		m_thread->wait();
		delete m_thread;
	}
}
bool LevelPreviewWorker::busy() const { return m_thread || m_pending.has_value(); }
void LevelPreviewWorker::reset()
{
	++m_serial;
	m_pending.reset();
	if (m_work) {
		m_work->cancelled = true;
	}
	if (m_workToken) {
		studioWorkTracker().end(m_workToken);
		m_workToken = 0;
	}
	m_timer->stop();
	m_debounce->stop();
}
void LevelPreviewWorker::cancel()
{
	LevelPreviewResult result;
	if (m_pending) {
		result.sourceKey = m_pending->sourceKey;
		result.loadSerial = m_pending->loadSerial;
		result.revision = m_pending->document.revision;
	} else if (m_work) {
		result.sourceKey = m_work->result.sourceKey;
		result.loadSerial = m_work->result.loadSerial;
		result.revision = m_work->result.revision;
	}
	reset();
	result.assets.cancelled = true;
	result.assets.complete = false;
	if (completed) {
		completed(result);
	}
}
void LevelPreviewWorker::request(LevelPreviewRequest request)
{
	reset();
	m_pending = std::move(request);
	if (started) {
		started();
	}
	m_debounce->start();
}
void LevelPreviewWorker::flushPending()
{
	if (m_debounce && m_debounce->isActive()) {
		m_debounce->stop();
		startPending();
	}
}
void LevelPreviewWorker::startPending()
{
	if (m_thread || !m_pending) {
		return;
	}
	auto request = std::move(*m_pending);
	m_pending.reset();
	auto work = std::make_shared<Work>();
	m_work = work;
	work->serial = m_serial;
	// A value snapshot keeps mutable cache state confined to the worker. A
	// retired request can never update the next request's published cache.
	work->geometryCache = m_cachedGeometry;
	work->result.sourceKey = request.sourceKey;
	work->result.loadSerial = request.loadSerial;
	work->result.revision = request.document.revision;
	// Building the material-set key can itself walk a large map. Keep it off
	// the GUI thread along with decoding and geometry reconstruction.
	if (!m_workToken) {
		m_workToken = studioWorkTracker().begin(QCoreApplication::translate("LevelPreviewWorker", "Building 3D level preview"));
	}
	m_thread = QThread::create([work, request = std::move(request), cacheKey = m_cacheKey, assets = m_cachedAssets]() mutable {
		try {
			work->cacheKey = materialKey(request);
			const bool cached = work->cacheKey == cacheKey;
			if (cached) {
				work->result.assets = assets;
			}
			if (!cached) {
				if (request.staging) {
					PackageReadControl control; control.isCancelled = [work] { return work->cancelled.load(); };
					request.archive = std::make_shared<PackageStagingArchive>(*request.staging, PackageStagingReadMode::CompletePlan, control);
				}
				// The game's base and enabled `_tb_mod` packages beneath the open
				// package (or stacked on their own when a loose map is open).
				if (!request.baseReaders.isEmpty()) {
					if (request.archive) {
						request.archive = std::make_shared<MaterialLayeredReader>(request.archive, request.baseReaders);
					} else if (request.baseReaders.size() == 1) {
						request.archive = request.baseReaders.first();
					} else {
						auto top = request.baseReaders.last();
						auto below = request.baseReaders.mid(0, request.baseReaders.size() - 1);
						request.archive = std::make_shared<MaterialLayeredReader>(std::move(top), std::move(below));
					}
				}
				PackageArchive empty;
				work->result.assets = resolveLevelPreviewAssets(request.document, request.archive ? *request.archive : empty,
																request.options, [work](int done, int total) {
																	work->done = done;
																	work->total = total;
																	return !work->cancelled.load();
																});
			}
			if (work->cancelled || work->result.assets.cancelled) {
				return;
			}
			work->done = 0;
			work->total = 0;
			LevelMapPreviewMeshOptions options;
			options.modelMeshes = work->result.assets.models;
			options.textureSizes = levelPreviewTextureSizes(work->result.assets);
			options.isCancelled = [work] { return work->cancelled.load(); };
			options.brushGeometryCache = &work->geometryCache;
			options.hiddenFaces = request.hiddenFaces;
			options.entityDefinitions = request.options.entityDefinitions;
			options.includePointEntityBoxes = request.includePointEntityBoxes;
			work->result.preview = buildLevelMapPreviewMesh(request.document, options);
			work->result.geometryCache = work->geometryCache.statistics();
		} catch (const std::exception &error) {
			work->result.error = QString::fromUtf8(error.what());
		} catch (...) {
			work->result.error = QCoreApplication::translate("LevelPreviewWorker", "Unable to build the level preview.");
		}
	});
	connect(m_thread, &QThread::finished, this, [this, work] {
		auto *thread = m_thread;
		m_thread = nullptr;
		thread->wait();
		thread->deleteLater();
		m_timer->stop();
		m_work.reset();
		if (m_workToken) {
			studioWorkTracker().end(m_workToken);
			m_workToken = 0;
		}
		if (work->serial == m_serial && !work->cancelled) {
			if (work->result.error.isEmpty() && !work->result.assets.cancelled) {
				m_cacheKey = work->cacheKey;
				m_cachedAssets = work->result.assets;
				if (!work->result.preview.cancelled) { m_cachedGeometry = work->geometryCache; }
			}
			if (completed) {
				completed(work->result);
			}
		}
		if (!m_debounce->isActive()) {
			startPending();
		}
	});
	m_timer->start();
	m_thread->start();
}
} // namespace slopstudio
