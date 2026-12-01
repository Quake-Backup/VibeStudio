#include "app/map_viewport_overlay_worker.h"
#include <QMetaObject>
#include <QPointer>
#include <QTimer>
#include <new>

namespace slopstudio {
struct MapViewportOverlayWorker::Work {
	MapViewportOverlayRequest request;
	MapViewportOverlayResult result;
	std::atomic_bool cancelled = false;
};

MapViewportOverlayWorker::MapViewportOverlayWorker(QObject* parent) : QObject(parent)
{
	m_pool.setMaxThreadCount(1);
}
MapViewportOverlayWorker::~MapViewportOverlayWorker()
{
	completed = {};
	cancel();
	m_pool.waitForDone();
}
bool MapViewportOverlayWorker::busy() const { return m_running || m_pending.has_value(); }
void MapViewportOverlayWorker::cancel()
{
	m_pending.reset();
	if (m_work) { m_work->cancelled = true; }
}
void MapViewportOverlayWorker::request(MapViewportOverlayRequest request)
{
	if (m_pending && sameMapViewportOverlayKey(m_pending->key,request.key)) { return; }
	if (!m_pending && m_work && !m_work->cancelled && sameMapViewportOverlayKey(m_work->request.key,request.key)) { return; }
	if (m_work) { m_work->cancelled = true; }
	m_pending = std::move(request);
	if (!m_running && !m_startScheduled) {
		m_startScheduled = true;
		QTimer::singleShot(0,this,[this] { m_startScheduled = false; startNext(); });
	}
}
void MapViewportOverlayWorker::startNext()
{
	if (m_running || !m_pending) { return; }
	auto work = std::make_shared<Work>(); work->request = std::move(*m_pending); m_pending.reset(); m_work = work;
	work->result.key = work->request.key;
	m_running = true;
	QPointer<MapViewportOverlayWorker> self(this);
	m_pool.start([self, work] {
		try {
			work->result.failed = !renderMapViewportOverlays(work->request,&work->result,&work->cancelled);
		} catch (const std::bad_alloc&) {
			work->result.failed = true;
		}
		if (self) {
			QMetaObject::invokeMethod(self, [self, work] {
				if (!self) { return; }
				self->m_running = false;
				if (self->m_work == work) { self->m_work.reset(); }
				const auto callback = self->completed;
				self->startNext();
				if (!work->cancelled && callback) { callback(work->result); }
			}, Qt::QueuedConnection);
		}
	});
}
} // namespace slopstudio
