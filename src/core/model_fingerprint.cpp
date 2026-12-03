#include "core/model_fingerprint.h"
#include "core/model_document.h"

#include <QCryptographicHash>
#include <QJsonDocument>
#include <QtEndian>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <system_error>
#include <thread>
#include <vector>

namespace slopstudio
{
namespace
{
// JSON treats positive and negative zero as the same value. Preserve that
// authoring equivalence while encoding finite IEEE float values exactly.
quint32 canonicalFloat(float value)
{
	return value == 0 ? 0 : std::bit_cast<quint32>(value);
}

class GeometryHash
{
  public:
	GeometryHash(QCryptographicHash &hash, const ModelWorkControl &control, QString *error, qint64 completed = 0)
		: m_hash(hash), m_control(control), m_error(error), m_completed(completed)
	{
	}
	bool word(quint32 value)
	{
		qToLittleEndian(value, m_buffer.data() + m_used);
		m_used += sizeof(value);
		return m_used < m_buffer.size() || flush();
	}
	bool count(qsizetype value) { return word(quint32(quint64(value))) && word(quint32(quint64(value) >> 32)); }
	bool number(float value) { return word(canonicalFloat(value)); }
	bool vector(ModelVec3 value) { return number(value.x) && number(value.y) && number(value.z); }
	// A block digest: a whole number of words, so word() keeps its room.
	bool digest(const QByteArray &value)
	{
		Q_ASSERT(value.size() % qsizetype(sizeof(quint32)) == 0);
		for (const char byte : value)
		{
			m_buffer[m_used++] = byte;
			if (m_used == m_buffer.size() && !flush())
			{
				return false;
			}
		}
		return true;
	}
	bool flush()
	{
		m_completed += m_used;
		if (!modelWorkCheckpoint(m_control, ModelWorkPhase::Serializing, m_completed, 0, m_error))
		{
			return false;
		}
		m_hash.addData(QByteArrayView(m_buffer.data(), qsizetype(m_used)));
		m_used = 0;
		return true;
	}

  private:
	QCryptographicHash &m_hash;
	const ModelWorkControl &m_control;
	QString *m_error;
	std::array<char, 8192> m_buffer{};
	size_t m_used = 0;
	qint64 m_completed = 0;
};

bool sameFloat(float a, float b)
{
	return canonicalFloat(a) == canonicalFloat(b);
}
bool sameVec3(const ModelVec3 &a, const ModelVec3 &b)
{
	return sameFloat(a.x, b.x) && sameFloat(a.y, b.y) && sameFloat(a.z, b.z);
}
bool sameMatrix(const ModelJointMatrix &a, const ModelJointMatrix &b)
{
	for (int i = 0; i < 12; ++i)
		if (!sameFloat(a.m[i], b.m[i]))
			return false;
	return true;
}
template <typename T, typename Eq>
bool sameVec(const QVector<T> &a, const QVector<T> &b, Eq eq)
{
	if (a.size() != b.size())
		return false;
	if (a.constData() == b.constData())
		return true;
	for (qsizetype i = 0; i < a.size(); ++i)
		if (!eq(a.at(i), b.at(i)))
			return false;
	return true;
}
bool sameSkinning(const ModelSurfaceSkinning &a, const ModelSurfaceSkinning &b)
{
	return sameVec(a.first, b.first, std::equal_to<int>{}) && sameVec(a.count, b.count, std::equal_to<int>{}) &&
		   sameVec(a.influences, b.influences, [](const ModelJointInfluence &x, const ModelJointInfluence &y) {
			   return x.joint == y.joint && sameFloat(x.weight, y.weight) && sameVec3(x.offset, y.offset) &&
					  sameVec3(x.normalOffset, y.normalOffset);
		   });
}
bool sameMetadataMesh(const ModelMesh &a, const ModelMesh &b)
{
	if (a.md2SkinSize != b.md2SkinSize || a.sourcePath != b.sourcePath || a.surfaces.size() != b.surfaces.size() ||
		a.frames.size() != b.frames.size() || a.animations.size() != b.animations.size() || a.tags.size() != b.tags.size() ||
		a.embeddedSkins.size() != b.embeddedSkins.size() || a.collisionBoxes.size() != b.collisionBoxes.size() ||
		a.detailLevels != b.detailLevels || a.skinVariants != b.skinVariants || a.tagAnchors != b.tagAnchors || a.issues != b.issues)
		return false;
	if (a.mdl.enabled != b.mdl.enabled)
		return false;
	if (a.mdl.enabled)
	{
		if (a.mdl.skinSize != b.mdl.skinSize || a.mdl.palette != b.mdl.palette || a.mdl.paletteGenerated != b.mdl.paletteGenerated ||
			!sameVec3(a.mdl.eyePosition, b.mdl.eyePosition) || a.mdl.flags != b.mdl.flags || a.mdl.syncType != b.mdl.syncType ||
			!sameFloat(a.mdl.size, b.mdl.size) ||
			!sameVec(a.mdl.frameGroups, b.mdl.frameGroups, [](const ModelMdlFrameGroup &x, const ModelMdlFrameGroup &y) {
				return x.firstFrame == y.firstFrame && sameVec(x.intervals, y.intervals, sameFloat);
			}))
			return false;
	}
	for (qsizetype i = 0; i < a.surfaces.size(); ++i)
	{
		const auto &sa = a.surfaces.at(i), &sb = b.surfaces.at(i);
		if (sa.name != sb.name || sa.skinPaths != sb.skinPaths || !sameVec(sa.topologyVertices, sb.topologyVertices, std::equal_to<int>{}) ||
			sa.sharpEdges != sb.sharpEdges || sa.uvPins != sb.uvPins || !sameSkinning(sa.skinning, sb.skinning))
			return false;
	}
	if (!sameVec(a.frames, b.frames, [](const ModelFrameInfo &x, const ModelFrameInfo &y) {
			return x.name == y.name && sameVec3(x.origin, y.origin);
		}))
		return false;
	if (!sameVec(a.animations, b.animations, [](const ModelAnimation &x, const ModelAnimation &y) {
			return x.name == y.name && x.firstFrame == y.firstFrame && x.frameCount == y.frameCount &&
				   x.framesPerSecond == y.framesPerSecond && x.events == y.events;
		}))
		return false;
	if (!sameVec(a.tags, b.tags, [](const ModelTag &x, const ModelTag &y) {
			if (x.name != y.name || x.frameIndex != y.frameIndex || !sameVec3(x.origin, y.origin))
				return false;
			for (int k = 0; k < 9; ++k)
				if (!sameFloat(x.axis[k], y.axis[k]))
					return false;
			return true;
		}))
		return false;
	if (!sameVec(a.embeddedSkins, b.embeddedSkins, [&](const ModelEmbeddedSkin &x, const ModelEmbeddedSkin &y) {
			if (x.name != y.name)
				return false;
			if (a.mdl.enabled)
				return x.groupFrameCount == y.groupFrameCount && x.indexedFrames == y.indexedFrames &&
					   sameVec(x.intervals, y.intervals, sameFloat);
			return x.image.cacheKey() == y.image.cacheKey();
		}))
		return false;
	if (!sameVec(a.collisionBoxes, b.collisionBoxes, [](const ModelCollisionBox &x, const ModelCollisionBox &y) {
			return x.name == y.name && sameVec3(x.centre, y.centre) && sameVec3(x.size, y.size) && sameVec3(x.rotation, y.rotation) &&
				   sameVec(x.hull, y.hull, sameVec3) &&
				   sameVec(x.framePoses, y.framePoses, [](const ModelCollisionPose &px, const ModelCollisionPose &py) {
					   return sameVec3(px.centre, py.centre) && sameVec3(px.size, py.size) && sameVec3(px.rotation, py.rotation) &&
							  sameVec(px.hull, py.hull, sameVec3);
				   });
		}))
		return false;
	const auto &ska = a.skeleton, &skb = b.skeleton;
	if (ska.isEmpty() != skb.isEmpty())
		return false;
	if (!ska.isEmpty())
	{
		if (ska.sourceFormat != skb.sourceFormat || !sameVec(ska.bakedClipForFrame, skb.bakedClipForFrame, std::equal_to<int>{}) ||
			!sameVec(ska.joints, skb.joints, [](const ModelJoint &x, const ModelJoint &y) {
				return x.name == y.name && x.parent == y.parent && sameMatrix(x.bind, y.bind) && x.flags == y.flags && x.limits == y.limits;
			}) ||
			!sameVec(ska.tags, skb.tags, [](const ModelSkeletalTag &x, const ModelSkeletalTag &y) {
				return x.name == y.name && x.joint == y.joint && sameMatrix(x.offset, y.offset);
			}) ||
			!sameVec(ska.clips, skb.clips, [](const ModelSkeletalClip &x, const ModelSkeletalClip &y) {
				const auto samePoses = [](const QVector<QVector<ModelJointMatrix>> &pa, const QVector<QVector<ModelJointMatrix>> &pb) {
					return sameVec(pa, pb, [](const QVector<ModelJointMatrix> &fa, const QVector<ModelJointMatrix> &fb) {
						return sameVec(fa, fb, sameMatrix);
					});
				};
				return x.name == y.name && x.sourcePath == y.sourcePath && x.framesPerSecond == y.framesPerSecond && x.loops == y.loops &&
					   samePoses(x.frames, y.frames) && sameVec(x.frameMins, y.frameMins, sameVec3) &&
					   sameVec(x.frameMaxs, y.frameMaxs, sameVec3) && x.curves == y.curves && x.events == y.events &&
					   x.layers == y.layers && x.constraints == y.constraints && samePoses(x.base, y.base);
			}))
			return false;
	}
	return true;
}

// Keep metadata identity tied to the source serializer, including MDL
// settings, indexed skins, material paths, poses, clips and attachment tags.
// The packed form keeps skeletal clips and influences in a few strings.
// Geometry is hashed separately: constructing millions of tiny JSON arrays
// merely to detect an edit is unnecessary allocation and latency.
QByteArray metadataBytes(const ModelMesh &mesh, QString *error, const ModelWorkControl &control, const ModelStateBlocks *known = nullptr,
						 ModelMesh *strippedOut = nullptr)
{
	ModelMesh metadata = mesh;
	for (auto &surface : metadata.surfaces)
	{
		surface.triangles.clear();
		surface.texCoords.clear();
		surface.uvSeams.clear();
		surface.frames.clear();
	}
	if (known && !known->metadataBytes.isEmpty() && sameMetadataMesh(metadata, known->metadataMesh))
	{
		if (strippedOut)
			*strippedOut = std::move(metadata);
		return known->metadataBytes;
	}
	const auto json = editableModelJson(metadata, error, control, ModelSourceEncoding::Packed);
	const auto bytes = json.isEmpty() ? QByteArray() : QJsonDocument(json).toJson(QJsonDocument::Compact);
	if (strippedOut && !bytes.isEmpty())
		*strippedOut = std::move(metadata);
	return bytes;
}

qint64 packedSourceBytes(const ModelMesh &mesh, qsizetype metadata)
{
	qint64 bytes = metadata;
	for (const auto &surface : mesh.surfaces)
	{
		bytes += modelSourcePackedSurfaceLength(surface);
	}
	return bytes;
}

QVector<QPair<int, int>> sortedSeams(const ModelSurface &surface)
{
	auto seams = surface.uvSeams.values();
	std::sort(seams.begin(), seams.end());
	return seams;
}

enum class BlockKind
{
	Vectors,
	Triangles,
	TexCoords
};

struct BlockJob
{
	BlockKind kind = BlockKind::Vectors;
	const void *data = nullptr;
	qsizetype count = 0;
	int slot = 0;
	[[nodiscard]] qint64 bytes() const { return qint64(count) * (kind == BlockKind::TexCoords ? 8 : 12); }
};

// One array's digest over the same little-endian words the stream writes.
// It reads only its own array, so several run at once.
QByteArray hashBlock(const BlockJob &job)
{
	QCryptographicHash hash(QCryptographicHash::Sha256);
	// 1,536 vectors or triangles, or 2,304 texture coordinates, at a time.
	std::array<char, 18432> buffer;
	const qsizetype width = job.kind == BlockKind::TexCoords ? 8 : 12;
	const qsizetype batch = qsizetype(buffer.size()) / width;
	for (qsizetype first = 0; first < job.count; first += batch)
	{
		const qsizetype used = std::min(batch, job.count - first);
		char *out = buffer.data();
		const auto put = [&out](quint32 value)
		{
			qToLittleEndian(value, out);
			out += sizeof(value);
		};
		switch (job.kind)
		{
		case BlockKind::Vectors:
		{
			const auto *values = static_cast<const ModelVec3 *>(job.data) + first;
			for (qsizetype index = 0; index < used; ++index)
			{
				put(canonicalFloat(values[index].x));
				put(canonicalFloat(values[index].y));
				put(canonicalFloat(values[index].z));
			}
			break;
		}
		case BlockKind::Triangles:
		{
			const auto *values = static_cast<const ModelTriangle *>(job.data) + first;
			for (qsizetype index = 0; index < used; ++index)
			{
				put(quint32(values[index].a));
				put(quint32(values[index].b));
				put(quint32(values[index].c));
			}
			break;
		}
		case BlockKind::TexCoords:
		{
			const auto *values = static_cast<const ModelTexCoord *>(job.data) + first;
			for (qsizetype index = 0; index < used; ++index)
			{
				put(canonicalFloat(values[index].u));
				put(canonicalFloat(values[index].v));
			}
			break;
		}
		}
		hash.addData(QByteArrayView(buffer.data(), used * width));
	}
	return hash.result();
}

// Below this, starting threads costs more than the hashing they would share.
constexpr qint64 parallelHashBytes = 512 * 1024;
constexpr unsigned maximumHashHelpers = 7;

// Gives every bulk array of one model a digest slot, taking the digest from
// the blocks of an earlier state when the array is the same shared array, and
// hashes the rest.
class BlockPlan
{
  public:
	explicit BlockPlan(const ModelStateBlocks *known) : m_known(known)
	{
		// Slot 0: every empty array.
		m_digests.push_back(QCryptographicHash::hash(QByteArrayView(), QCryptographicHash::Sha256));
	}
	int vectors(const QVector<ModelVec3> &array)
	{
		return resolve(array, m_known ? &m_known->vectors : nullptr, &m_next.vectors, BlockKind::Vectors);
	}
	int triangles(const QVector<ModelTriangle> &array)
	{
		return resolve(array, m_known ? &m_known->triangles : nullptr, &m_next.triangles, BlockKind::Triangles);
	}
	int texCoords(const QVector<ModelTexCoord> &array)
	{
		return resolve(array, m_known ? &m_known->texCoords : nullptr, &m_next.texCoords, BlockKind::TexCoords);
	}
	[[nodiscard]] const QByteArray &digest(int slot) const { return m_digests[size_t(slot)]; }
	[[nodiscard]] qint64 hashedBytes() const { return m_hashedBytes; }

	// Checkpoints run on the calling thread only (core/model_work.h); helper
	// threads hash blocks and nothing else.
	bool run(const ModelWorkControl &control, QString *error)
	{
		for (const auto &job : m_jobs)
		{
			m_hashedBytes += job.bytes();
		}
		std::atomic<size_t> next{0};
		std::atomic<qint64> completed{0};
		std::atomic<bool> stop{false};
		const auto work = [&](bool checkpoints)
		{
			for (;;)
			{
				const auto index = next.fetch_add(1, std::memory_order_relaxed);
				if (index >= m_jobs.size() || stop.load(std::memory_order_relaxed))
				{
					return;
				}
				const auto &job = m_jobs[index];
				m_digests[size_t(job.slot)] = hashBlock(job);
				const auto done = completed.fetch_add(job.bytes(), std::memory_order_relaxed) + job.bytes();
				if (checkpoints && !modelWorkCheckpoint(control, ModelWorkPhase::Serializing, done, 0, error))
				{
					stop.store(true, std::memory_order_relaxed);
					return;
				}
			}
		};
		// Joined on every way out of this function, an exception included.
		struct Helpers
		{
			std::vector<std::thread> threads;
			~Helpers()
			{
				for (auto &thread : threads)
				{
					if (thread.joinable())
					{
						thread.join();
					}
				}
			}
		};
		Helpers joined;
		auto &helpers = joined.threads;
		if (m_hashedBytes >= parallelHashBytes && m_jobs.size() > 1)
		{
			const unsigned cores = std::max(1u, std::thread::hardware_concurrency());
			const unsigned wanted = std::min({cores - 1, maximumHashHelpers, unsigned(m_jobs.size() - 1)});
			try
			{
				for (unsigned helper = 0; helper < wanted; ++helper)
				{
					helpers.emplace_back(work, false);
				}
			}
			catch (const std::system_error &)
			{
				// No more threads to be had: the ones started and this one finish the work.
			}
		}
		try
		{
			work(true);
		}
		catch (...)
		{
			stop.store(true, std::memory_order_relaxed);
			throw;
		}
		for (auto &helper : helpers)
		{
			helper.join();
		}
		return !stop.load(std::memory_order_relaxed);
	}

	ModelStateBlocks take()
	{
		const auto fill = [this](auto &blocks)
		{
			for (auto it = blocks.begin(); it != blocks.end(); ++it)
			{
				it->digest = m_digests[size_t(m_slots.value(it.key()))];
			}
		};
		fill(m_next.vectors);
		fill(m_next.triangles);
		fill(m_next.texCoords);
		return std::move(m_next);
	}

  private:
	template <typename T>
	int resolve(const QVector<T> &array, const QHash<const void *, ModelStateBlocks::Block<T>> *known,
				QHash<const void *, ModelStateBlocks::Block<T>> *next, BlockKind kind)
	{
		if (array.isEmpty())
		{
			return 0;
		}
		const void *key = array.constData();
		// The same array again in this model, such as a duplicated pose.
		if (const auto seen = next->constFind(key); seen != next->cend())
		{
			if (seen->array.size() == array.size())
			{
				return m_slots.value(key);
			}
			// One allocation seen at two lengths: hash this use on its own.
			const int slot = int(m_digests.size());
			m_digests.emplace_back();
			m_jobs.push_back({kind, key, array.size(), slot});
			return slot;
		}
		const int slot = int(m_digests.size());
		m_digests.emplace_back();
		const auto earlier = known ? known->constFind(key) : typename QHash<const void *, ModelStateBlocks::Block<T>>::const_iterator();
		if (known && earlier != known->cend() && earlier->array.size() == array.size())
		{
			m_digests.back() = earlier->digest;
		}
		else
		{
			m_jobs.push_back({kind, key, array.size(), slot});
		}
		m_slots.insert(key, slot);
		next->insert(key, {array, {}});
		return slot;
	}

	const ModelStateBlocks *m_known;
	ModelStateBlocks m_next;
	QHash<const void *, int> m_slots;
	std::vector<QByteArray> m_digests;
	std::vector<BlockJob> m_jobs;
	qint64 m_hashedBytes = 0;
};
} // namespace

QByteArray modelStateFingerprint(const ModelMesh &mesh, QString *error, const ModelWorkControl &control)
{
	return summarizeModelState(mesh, error, control).fingerprint;
}

ModelStateSummary summarizeModelState(const ModelMesh &mesh, QString *error, const ModelWorkControl &control, ModelStateBlocks *blocks)
{
	ModelMesh strippedMetadata;
	const auto bytes = metadataBytes(mesh, error, control, blocks, blocks ? &strippedMetadata : nullptr);
	if (bytes.isEmpty())
	{
		return {};
	}
	ModelStateSummary summary;
	summary.packedSourceBytes = packedSourceBytes(mesh, bytes.size());

	struct SurfaceSlots
	{
		int triangles = 0;
		int texCoords = 0;
		QVector<QPair<int, int>> poses;
	};
	BlockPlan plan(blocks);
	QVector<SurfaceSlots> layout;
	layout.reserve(mesh.surfaces.size());
	for (const auto &surface : mesh.surfaces)
	{
		SurfaceSlots entry;
		entry.triangles = plan.triangles(surface.triangles);
		entry.texCoords = plan.texCoords(surface.texCoords);
		entry.poses.reserve(surface.frames.size());
		for (const auto &pose : surface.frames)
		{
			entry.poses.append({plan.vectors(pose.positions), plan.vectors(pose.normals)});
		}
		layout.append(entry);
	}
	if (!plan.run(control, error))
	{
		return {};
	}

	// The identity: the metadata, then every array's length and digest in
	// model order. Lengths and order are part of it; what was reused is not.
	QCryptographicHash hash(QCryptographicHash::Sha256);
	// The hash domain keeps the former name: saved fingerprints must not change.
	static constexpr char domain[] = "VibeStudio model revision 3";
	hash.addData(QByteArrayView(domain, sizeof(domain)));
	GeometryHash stream(hash, control, error, plan.hashedBytes());
	if (!stream.count(bytes.size()) || !stream.flush())
	{
		return {};
	}
	hash.addData(bytes);
	if (!stream.count(mesh.surfaces.size()))
	{
		return {};
	}
	for (qsizetype index = 0; index < mesh.surfaces.size(); ++index)
	{
		const auto &surface = mesh.surfaces.at(index);
		const auto &entry = layout.at(index);
		if (!stream.count(surface.triangles.size()) || !stream.digest(plan.digest(entry.triangles)) ||
			!stream.count(surface.texCoords.size()) || !stream.digest(plan.digest(entry.texCoords)))
		{
			return {};
		}
		const auto seams = sortedSeams(surface);
		if (!stream.count(seams.size()))
		{
			return {};
		}
		for (const auto &seam : seams)
		{
			if (!stream.word(quint32(seam.first)) || !stream.word(quint32(seam.second)))
			{
				return {};
			}
		}
		if (!stream.count(surface.frames.size()))
		{
			return {};
		}
		for (qsizetype pose = 0; pose < surface.frames.size(); ++pose)
		{
			const auto &geometry = surface.frames.at(pose);
			if (!stream.count(geometry.positions.size()) || !stream.digest(plan.digest(entry.poses.at(pose).first)) ||
				!stream.count(geometry.normals.size()) || !stream.digest(plan.digest(entry.poses.at(pose).second)))
			{
				return {};
			}
		}
	}
	if (!stream.flush())
	{
		return {};
	}
	summary.fingerprint = hash.result();
	if (blocks)
	{
		*blocks = plan.take();
		blocks->metadataMesh = std::move(strippedMetadata);
		blocks->metadataBytes = bytes;
	}
	return summary;
}

QByteArray modelStateLegacyFingerprint(const ModelMesh &mesh, QString *error, const ModelWorkControl &control)
{
	const auto bytes = metadataBytes(mesh, error, control);
	if (bytes.isEmpty())
	{
		return {};
	}
	QCryptographicHash hash(QCryptographicHash::Sha256);
	// The hash domain keeps the former name: saved fingerprints must not change.
	static constexpr char domain[] = "VibeStudio model revision 2";
	hash.addData(QByteArrayView(domain, sizeof(domain)));
	GeometryHash geometry(hash, control, error);
	if (!geometry.count(bytes.size()) || !geometry.flush())
	{
		return {};
	}
	hash.addData(bytes);
	if (!geometry.count(mesh.surfaces.size()))
	{
		return {};
	}
	for (const auto &surface : mesh.surfaces)
	{
		if (!geometry.count(surface.triangles.size()))
		{
			return {};
		}
		for (const auto &triangle : surface.triangles)
		{
			if (!geometry.word(quint32(triangle.a)) || !geometry.word(quint32(triangle.b)) || !geometry.word(quint32(triangle.c)))
			{
				return {};
			}
		}
		if (!geometry.count(surface.texCoords.size()))
		{
			return {};
		}
		for (const auto &uv : surface.texCoords)
		{
			if (!geometry.number(uv.u) || !geometry.number(uv.v))
			{
				return {};
			}
		}
		const auto seams = sortedSeams(surface);
		if (!geometry.count(seams.size()))
		{
			return {};
		}
		for (const auto &seam : seams)
		{
			if (!geometry.word(quint32(seam.first)) || !geometry.word(quint32(seam.second)))
			{
				return {};
			}
		}
		if (!geometry.count(surface.frames.size()))
		{
			return {};
		}
		for (const auto &pose : surface.frames)
		{
			if (!geometry.count(pose.positions.size()))
			{
				return {};
			}
			for (const auto point : pose.positions)
			{
				if (!geometry.vector(point))
				{
					return {};
				}
			}
			if (!geometry.count(pose.normals.size()))
			{
				return {};
			}
			for (const auto normal : pose.normals)
			{
				if (!geometry.vector(normal))
				{
					return {};
				}
			}
		}
	}
	if (!geometry.flush())
	{
		return {};
	}
	return hash.result();
}
} // namespace slopstudio
