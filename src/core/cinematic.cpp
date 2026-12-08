// SPDX-License-Identifier: GPL-3.0-only
// Quake II (.cin) and idTech3/4 (.roq) cinematic decoders, encoders, and exporters.
// Layouts derived from id Software Quake II cl_cin.c, Quake III Arena cl_cin.c
// (GPL-2.0-or-later), Dr. Tim Ferguson's idroq.txt specification, and PakFu
// src/formats/{cin,roq}_cinematic.cpp (revision 13111e4c07513548a29fd7eb74fc9d004c44aa59).
// See docs/CREDITS.md.
#include "core/cinematic.h"

#include "core/audio_export.h"
#include "core/audio_resample.h"
#include "core/extra_image.h"
#include "core/idtech_image.h"
#include "core/texture_export.h"
#include "core/texture_formats.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QImageWriter>
#include <QSaveFile>
#include <QtEndian>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>

namespace slopstudio {
namespace {

constexpr int kCinFps = 14;
constexpr int kCinHuffTableBytes = 65536;
constexpr quint16 kRoqMagic = 0x1084u;
constexpr quint32 kRoqMagicSize = 0xffffffffu;
constexpr quint16 kRoqInfo = 0x1001u;
constexpr quint16 kRoqQuadCodebook = 0x1002u;
constexpr quint16 kRoqQuadVq = 0x1011u;
constexpr quint16 kRoqQuadJpeg = 0x1012u;
constexpr quint16 kRoqQuadHang = 0x1013u;
constexpr quint16 kRoqSoundMono = 0x1020u;
constexpr quint16 kRoqSoundStereo = 0x1021u;
constexpr quint16 kRoqPacket = 0x1030u;
constexpr int kRoqSampleRate = 22050;

bool spanOk(const QByteArray& bytes, qint64 pos, qint64 len)
{
	return pos >= 0 && len >= 0 && pos <= bytes.size() && len <= bytes.size() - pos;
}

quint16 u16(const QByteArray& b, qint64 at) { return qFromLittleEndian<quint16>(b.constData() + at); }
quint32 u32(const QByteArray& b, qint64 at) { return qFromLittleEndian<quint32>(b.constData() + at); }
quint32 u24(const QByteArray& b, qint64 at)
{
	const auto* p = reinterpret_cast<const uchar*>(b.constData() + at);
	return quint32(p[0]) | (quint32(p[1]) << 8) | (quint32(p[2]) << 16);
}
void appendU16(QByteArray& out, quint16 v) { char b[2]; qToLittleEndian(v, b); out.append(b, 2); }
void appendU32(QByteArray& out, quint32 v) { char b[4]; qToLittleEndian(v, b); out.append(b, 4); }
void appendRoqChunk(QByteArray& out, quint16 type, quint16 arg, const QByteArray& payload)
{
	appendU16(out, type);
	appendU32(out, quint32(payload.size()));
	appendU16(out, arg);
	out.append(payload);
}

// ---------------------------------------------------------------------------
// Quake II CIN Huffman tables
// ---------------------------------------------------------------------------
struct CinHuffNode {
	int count = 0;
	int children[2]{-1, -1};
	bool used = false;
};

struct CinHuffTree {
	std::array<CinHuffNode, 512> nodes{};
	int root = 0;
};

void buildCinHuffTree(const uchar hist[256], CinHuffTree* tree)
{
	for (int i = 0; i < 512; ++i) { tree->nodes[i] = {}; }
	for (int i = 0; i < 256; ++i) { tree->nodes[i].count = hist[i]; }
	const auto smallest = [&](int count) {
		int best = std::numeric_limits<int>::max(), bestIdx = -1;
		for (int i = 0; i < count; ++i) {
			if (!tree->nodes[i].used && tree->nodes[i].count > 0 && tree->nodes[i].count < best) {
				best = tree->nodes[i].count;
				bestIdx = i;
			}
		}
		if (bestIdx >= 0) { tree->nodes[bestIdx].used = true; }
		return bestIdx;
	};
	int numNodes = 256;
	while (numNodes + 1 < 512) {
		const int c0 = smallest(numNodes);
		if (c0 < 0) { break; }
		const int c1 = smallest(numNodes);
		if (c1 < 0) { break; }
		tree->nodes[numNodes].children[0] = c0;
		tree->nodes[numNodes].children[1] = c1;
		tree->nodes[numNodes].count = tree->nodes[c0].count + tree->nodes[c1].count;
		++numNodes;
	}
	tree->root = std::max(0, numNodes - 1);
}

QVector<QRgb> parseCinPalette(const uchar* p)
{
	QVector<QRgb> pal(256);
	int scale = 2;
	for (int i = 0; i < 768; ++i) { if (p[i] > 63) { scale = 0; break; } }
	for (int i = 0; i < 256; ++i) {
		quint8 r = quint8(p[i * 3 + 0] << scale);
		quint8 g = quint8(p[i * 3 + 1] << scale);
		quint8 b = quint8(p[i * 3 + 2] << scale);
		if (scale == 2) { r |= (r >> 6); g |= (g >> 6); b |= (b >> 6); }
		pal[i] = qRgba(r, g, b, 255);
	}
	return pal;
}

QVector<QRgb> defaultGrayPalette()
{
	QVector<QRgb> pal(256);
	for (int i = 0; i < 256; ++i) { pal[i] = qRgb(i, i, i); }
	return pal;
}

CinematicDecodeResult decodeCinInternal(const QByteArray& bytes, int maxFrames, bool decodeAudio, const std::function<bool()>& isCancelled)
{
	CinematicDecodeResult res;
	const auto fail = [&](const QString& msg) { res.error = msg; return res; };
	if (bytes.size() < 20 + kCinHuffTableBytes) {
		return fail(QCoreApplication::translate("SlopStudioCinematic", "CIN header or Huffman table is truncated."));
	}
	const quint32 w = u32(bytes, 0), h = u32(bytes, 4), rate = u32(bytes, 8), bps = u32(bytes, 12), ch = u32(bytes, 16);
	if (w == 0 || h == 0 || w > 1024 || h > 1024) {
		return fail(QCoreApplication::translate("SlopStudioCinematic", "Invalid CIN dimensions (%1x%2).").arg(w).arg(h));
	}
	const bool hasAudio = rate != 0;
	if (hasAudio && (rate < 8000 || rate > 48000 || bps < 1 || bps > 2 || ch < 1 || ch > 2)) {
		return fail(QCoreApplication::translate("SlopStudioCinematic", "Invalid CIN audio header parameters."));
	}
	res.info.format = QStringLiteral("cin");
	res.info.width = int(w);
	res.info.height = int(h);
	res.info.fps = double(kCinFps);
	res.info.hasAudio = hasAudio;
	res.info.audioSampleRate = hasAudio ? int(rate) : 0;
	res.info.audioChannels = hasAudio ? int(ch) : 0;
	res.info.audioBitsPerSample = hasAudio ? int(bps * 8) : 0;

	QVector<CinHuffTree> trees(256);
	const auto* huffBytes = reinterpret_cast<const uchar*>(bytes.constData() + 20);
	for (int prev = 0; prev < 256; ++prev) {
		buildCinHuffTree(huffBytes + prev * 256, &trees[prev]);
	}
	int audioSize1 = 0, audioSize2 = 0;
	if (hasAudio) {
		const int align = int(bps * ch);
		audioSize1 = int(rate / kCinFps) * align;
		audioSize2 = (rate % kCinFps != 0) ? (int(rate / kCinFps) + 1) * align : audioSize1;
		res.audio.channels = int(ch);
		res.audio.sampleRate = int(rate);
	}

	QVector<QRgb> palette = defaultGrayPalette();
	qint64 pos = 20 + kCinHuffTableBytes;
	int audioToggle = 0;
	const int pixels = int(w * h);
	QByteArray rawAudio;

	while (pos + 4 <= bytes.size()) {
		if (isCancelled && isCancelled()) { return fail(QCoreApplication::translate("SlopStudioCinematic", "CIN decoding cancelled.")); }
		const quint32 cmd = u32(bytes, pos);
		pos += 4;
		if (cmd == 2) { break; } // End of CIN
		if (cmd == 1) {
			if (!spanOk(bytes, pos, 768)) { return fail(QCoreApplication::translate("SlopStudioCinematic", "CIN palette chunk is truncated.")); }
			palette = parseCinPalette(reinterpret_cast<const uchar*>(bytes.constData() + pos));
			pos += 768;
		}
		if (!spanOk(bytes, pos, 8)) { break; }
		const quint32 chunkSize = u32(bytes, pos);
		const quint32 decodedSize = u32(bytes, pos + 4);
		pos += 8;
		if (chunkSize < 4 || !spanOk(bytes, pos, qint64(chunkSize) - 4)) {
			return fail(QCoreApplication::translate("SlopStudioCinematic", "CIN frame payload is truncated."));
		}
		const qint64 compSize = qint64(chunkSize) - 4;
		const bool wantFrame = int(res.frames.size()) < maxFrames;
		if (wantFrame) {
			if (int(decodedSize) != pixels) {
				return fail(QCoreApplication::translate("SlopStudioCinematic", "CIN decoded frame size does not match video dimensions."));
			}
			QImage img(int(w), int(h), QImage::Format_ARGB32);
			if (img.isNull()) { return fail(QCoreApplication::translate("SlopStudioCinematic", "Unable to allocate CIN frame image.")); }
			const auto* comp = reinterpret_cast<const uchar*>(bytes.constData() + pos);
			qint64 dp = 0;
			int prev = 0, bitPos = 0;
			quint8 v = 0;
			for (int i = 0; i < pixels; ++i) {
				int node = trees[prev].root;
				const auto& nodes = trees[prev].nodes;
				while (node >= 256) {
					if (bitPos == 0) {
						if (dp >= compSize) { return fail(QCoreApplication::translate("SlopStudioCinematic", "CIN Huffman bitstream ended early.")); }
						v = comp[dp++];
						bitPos = 8;
					}
					const int bit = v & 1;
					v >>= 1;
					--bitPos;
					const int next = nodes[node].children[bit];
					if (next < 0) { return fail(QCoreApplication::translate("SlopStudioCinematic", "Invalid CIN Huffman node.")); }
					node = next;
				}
				const int y = i / int(w), x = i % int(w);
				reinterpret_cast<QRgb*>(img.scanLine(y))[x] = palette[node];
				prev = node;
			}
			res.frames.append(std::move(img));
		}
		pos += compSize;
		if (hasAudio) {
			const int aBytes = audioToggle ? audioSize2 : audioSize1;
			audioToggle ^= 1;
			if (!spanOk(bytes, pos, aBytes)) { break; }
			if (decodeAudio && wantFrame && aBytes > 0) {
				rawAudio.append(bytes.constData() + pos, aBytes);
			}
			pos += aBytes;
		}
		++res.info.frameCount;
	}
	if (res.info.frameCount == 0) {
		return fail(QCoreApplication::translate("SlopStudioCinematic", "CIN file contains no frames."));
	}
	if (decodeAudio && hasAudio && !rawAudio.isEmpty()) {
		const auto* p = reinterpret_cast<const uchar*>(rawAudio.constData());
		if (bps == 1) {
			res.audio.samples.resize(rawAudio.size());
			for (qsizetype i = 0; i < rawAudio.size(); ++i) { res.audio.samples[i] = (float(p[i]) - 128.0f) / 128.0f; }
		} else {
			const qsizetype count = rawAudio.size() / 2;
			res.audio.samples.resize(count);
			for (qsizetype i = 0; i < count; ++i) { res.audio.samples[i] = float(qint16(qFromLittleEndian<quint16>(p + i * 2))) / 32768.0f; }
		}
	}
	res.info.durationMs = qint64(std::llround(double(res.info.frameCount) * 1000.0 / res.info.fps));
	res.info.detailLines << QCoreApplication::translate("SlopStudioCinematic", "Format: Quake II CIN · %1x%2 · %3 fps · %4 frame(s)")
		.arg(res.info.width).arg(res.info.height).arg(res.info.fps, 0, 'f', 1).arg(res.info.frameCount);
	if (hasAudio) {
		res.info.detailLines << QCoreApplication::translate("SlopStudioCinematic", "Audio: %1 Hz, %2 ch, %3-bit PCM")
			.arg(res.info.audioSampleRate).arg(res.info.audioChannels).arg(res.info.audioBitsPerSample);
	}
	res.succeeded = true;
	return res;
}

// ---------------------------------------------------------------------------
// id ROQ YUV, VQ, and DPCM audio tables
// ---------------------------------------------------------------------------
struct RoqYuvTables {
	int yy[256]{}, ub[256]{}, vr[256]{}, ug[256]{}, vg[256]{};
};

const RoqYuvTables& roqYuvTables()
{
	static const RoqYuvTables t = [] {
		RoqYuvTables out;
		const float tub = (1.77200f / 2.0f) * 64.0f + 0.5f;
		const float tvr = (1.40200f / 2.0f) * 64.0f + 0.5f;
		const float tug = (0.34414f / 2.0f) * 64.0f + 0.5f;
		const float tvg = (0.71414f / 2.0f) * 64.0f + 0.5f;
		for (int i = 0; i < 256; ++i) {
			const float x = float(2 * i - 255);
			out.ub[i] = int(tub * x + 32.0f);
			out.vr[i] = int(tvr * x + 32.0f);
			out.ug[i] = int(-tug * x);
			out.vg[i] = int(-tvg * x + 32.0f);
			out.yy[i] = (i << 6) | (i >> 2);
		}
		return out;
	}();
	return t;
}

QRgb roqYuvToRgb(quint8 y, quint8 u, quint8 v)
{
	const auto& t = roqYuvTables();
	const int yy = t.yy[y];
	const int r = std::clamp((yy + t.vr[v]) >> 6, 0, 255);
	const int g = std::clamp((yy + t.ug[u] + t.vg[v]) >> 6, 0, 255);
	const int b = std::clamp((yy + t.ub[u]) >> 6, 0, 255);
	return qRgba(r, g, b, 255);
}

void rgbToRoqYuv(QRgb c, quint8& y, quint8& u, quint8& v)
{
	const double r = qRed(c), g = qGreen(c), b = qBlue(c);
	y = quint8(std::clamp<int>(int(std::lround(0.299 * r + 0.587 * g + 0.114 * b)), 0, 255));
	u = quint8(std::clamp<int>(int(std::lround(-0.168736 * r - 0.331264 * g + 0.5 * b + 128.0)), 0, 255));
	v = quint8(std::clamp<int>(int(std::lround(0.5 * r - 0.418688 * g - 0.081312 * b + 128.0)), 0, 255));
}

const std::array<qint16, 256>& roqDpcmTable()
{
	static const std::array<qint16, 256> tbl = [] {
		std::array<qint16, 256> t{};
		for (int i = 0; i < 128; ++i) {
			t[i] = qint16(i * i);
			t[i + 128] = qint16(-(i * i));
		}
		return t;
	}();
	return tbl;
}

quint8 encodeRoqDpcmDelta(int targetDelta)
{
	const int clamped = std::clamp(targetDelta, -16129, 16129);
	const bool neg = clamped < 0;
	const int mag = std::abs(clamped);
	int idx = int(std::lround(std::sqrt(double(mag))));
	idx = std::clamp(idx, 0, 127);
	return quint8(neg ? (idx + 128) : idx);
}

struct RoqCell2 { quint8 y[4]{}; quint8 u = 128; quint8 v = 128; };
struct RoqCell4 { quint8 idx[4]{}; };

CinematicDecodeResult decodeRoqInternal(const QByteArray& bytes, int maxFrames, bool decodeAudio, const std::function<bool()>& isCancelled)
{
	CinematicDecodeResult res;
	const auto fail = [&](const QString& msg) { res.error = msg; return res; };
	if (bytes.size() < 8 || u16(bytes, 0) != kRoqMagic || u32(bytes, 2) != kRoqMagicSize) {
		return fail(QCoreApplication::translate("SlopStudioCinematic", "Not a valid id ROQ cinematic."));
	}
	const quint16 fpsRaw = u16(bytes, 6);
	res.info.format = QStringLiteral("roq");
	res.info.fps = double(fpsRaw == 0 ? 30 : fpsRaw);
	res.info.audioSampleRate = kRoqSampleRate;
	res.info.audioBitsPerSample = 16;

	std::array<RoqCell2, 256> cb2{};
	std::array<RoqCell4, 256> cb4{};
	QVector<quint8> yCur, uCur, vCur, yLast, uLast, vLast;
	bool hasLast = false;
	const auto& dpcm = roqDpcmTable();

	const auto processChunk = [&](quint16 type, quint16 arg, const char* data, qsizetype size, auto& selfRef) -> bool {
		if (type == kRoqInfo && size >= 8) {
			res.info.width = int(qFromLittleEndian<quint16>(data));
			res.info.height = int(qFromLittleEndian<quint16>(data + 2));
			return true;
		}
		if (type == kRoqPacket) {
			qsizetype off = 0;
			int left = arg == 0 ? 1000000 : int(arg);
			while (left-- > 0 && off + 8 <= size) {
				const quint16 subType = qFromLittleEndian<quint16>(data + off);
				const quint32 subSize = quint32(uchar(data[off + 2])) | (quint32(uchar(data[off + 3])) << 8) | (quint32(uchar(data[off + 4])) << 16);
				const quint16 subArg = qFromLittleEndian<quint16>(data + off + 6);
				off += 8;
				if (off + qsizetype(subSize) > size) { break; }
				if (!selfRef(subType, subArg, data + off, qsizetype(subSize), selfRef)) { return false; }
				off += qsizetype(subSize);
			}
			return true;
		}
		if (type == kRoqSoundMono || type == kRoqSoundStereo) {
			const int ch = (type == kRoqSoundStereo) ? 2 : 1;
			res.info.hasAudio = true;
			if (res.info.audioChannels == 0) { res.info.audioChannels = ch; }
			if (decodeAudio && size > 0) {
				res.audio.channels = res.info.audioChannels;
				res.audio.sampleRate = kRoqSampleRate;
				if (ch == 1) {
					int prev = int(qint16(arg));
					for (qsizetype i = 0; i < size && res.audio.samples.size() < AudioSampleLimit; ++i) {
						prev = int(qint16((prev + dpcm[uchar(data[i])]) & 0xffff));
						res.audio.samples.push_back(float(prev) / 32768.0f);
					}
				} else {
					int prevL = int(qint16(arg & 0xff00u));
					int prevR = int(qint16((arg & 0x00ffu) << 8));
					for (qsizetype i = 0; i + 1 < size && res.audio.samples.size() + 2 <= AudioSampleLimit; i += 2) {
						prevL = int(qint16((prevL + dpcm[uchar(data[i])]) & 0xffff));
						prevR = int(qint16((prevR + dpcm[uchar(data[i + 1])]) & 0xffff));
						res.audio.samples.push_back(float(prevL) / 32768.0f);
						res.audio.samples.push_back(float(prevR) / 32768.0f);
					}
				}
			}
			return true;
		}
		if (type == kRoqQuadCodebook) {
			int nv1 = (arg >> 8) & 0xff;
			if (nv1 == 0) { nv1 = 256; }
			int nv2 = arg & 0xff;
			if (nv2 == 0) {
				const qsizetype rem = size - qsizetype(nv1) * 6;
				if (rem > 0 && (rem % 4) == 0) { nv2 = int(std::min<qsizetype>(256, rem / 4)); }
			}
			if (size < qsizetype(nv1) * 6 + qsizetype(nv2) * 4) { return false; }
			qsizetype p = 0;
			for (int i = 0; i < nv1; ++i, p += 6) {
				cb2[i] = {{uchar(data[p]), uchar(data[p + 1]), uchar(data[p + 2]), uchar(data[p + 3])}, uchar(data[p + 4]), uchar(data[p + 5])};
			}
			for (int i = 0; i < nv2; ++i, p += 4) {
				cb4[i] = {{uchar(data[p]), uchar(data[p + 1]), uchar(data[p + 2]), uchar(data[p + 3])}};
			}
			return true;
		}
		if (type == kRoqQuadVq) {
			++res.info.frameCount;
			if (int(res.frames.size()) >= maxFrames) { return true; }
			const int w = res.info.width, h = res.info.height;
			if (w <= 0 || h <= 0 || w > 2048 || h > 2048 || (w % 16) != 0 || (h % 16) != 0) { return false; }
			const int pixels = w * h;
			if (yCur.size() != pixels) { yCur.resize(pixels); uCur.resize(pixels); vCur.resize(pixels); }
			if (!hasLast || yLast.size() != pixels) {
				yLast.fill(0, pixels); uLast.fill(128, pixels); vLast.fill(128, pixels);
				hasLast = true;
			}
			yCur = yLast; uCur = uLast; vCur = vLast;

			const auto put2 = [&](int x, int y, const RoqCell2& c) {
				if (x < 0 || y < 0 || x + 1 >= w || y + 1 >= h) { return; }
				const int i = y * w + x;
				yCur[i] = c.y[0]; yCur[i + 1] = c.y[1]; yCur[i + w] = c.y[2]; yCur[i + w + 1] = c.y[3];
				uCur[i] = uCur[i + 1] = uCur[i + w] = uCur[i + w + 1] = c.u;
				vCur[i] = vCur[i + 1] = vCur[i + w] = vCur[i + w + 1] = c.v;
			};
			const auto putFlat2 = [&](int x, int y, quint8 yy, quint8 uu, quint8 vv) {
				if (x < 0 || y < 0 || x + 1 >= w || y + 1 >= h) { return; }
				const int i = y * w + x;
				yCur[i] = yCur[i + 1] = yCur[i + w] = yCur[i + w + 1] = yy;
				uCur[i] = uCur[i + 1] = uCur[i + w] = uCur[i + w + 1] = uu;
				vCur[i] = vCur[i + 1] = vCur[i + w] = vCur[i + w + 1] = vv;
			};
			const auto put4 = [&](int x, int y, const RoqCell4& q) {
				put2(x, y, cb2[q.idx[0]]); put2(x + 2, y, cb2[q.idx[1]]);
				put2(x, y + 2, cb2[q.idx[2]]); put2(x + 2, y + 2, cb2[q.idx[3]]);
			};
			const auto put8 = [&](int x, int y, const RoqCell4& q) {
				for (int n = 0; n < 4; ++n) {
					const auto& c = cb2[q.idx[n]];
					const int ox = (n & 1) * 4, oy = (n & 2) * 2;
					putFlat2(x + ox, y + oy, c.y[0], c.u, c.v);
					putFlat2(x + ox + 2, y + oy, c.y[1], c.u, c.v);
					putFlat2(x + ox, y + oy + 2, c.y[2], c.u, c.v);
					putFlat2(x + ox + 2, y + oy + 2, c.y[3], c.u, c.v);
				}
			};
			const auto motion = [&](int x, int y, int dx, int dy, int sz) {
				const int sx = x + dx, sy = y + dy;
				if (sx < 0 || sy < 0 || sx + sz > w || sy + sz > h || x < 0 || y < 0 || x + sz > w || y + sz > h) { return; }
				for (int row = 0; row < sz; ++row) {
					for (int col = 0; col < sz; ++col) {
						const int si = (sy + row) * w + sx + col, di = (y + row) * w + x + col;
						yCur[di] = yLast[si]; uCur[di] = uLast[si]; vCur[di] = vLast[si];
					}
				}
			};
			const qint8 biasX = qint8((arg >> 8) & 0xff), biasY = qint8(arg & 0xff);
			qsizetype p = 0;
			quint16 vqflg = 0;
			int pairs = 0;
			const auto nextId = [&](int& out) -> bool {
				if (pairs == 0) {
					if (p + 2 > size) { return false; }
					vqflg = qFromLittleEndian<quint16>(data + p);
					p += 2;
					pairs = 8;
				}
				out = int((vqflg & 0xc000u) >> 14);
				vqflg <<= 2;
				--pairs;
				return true;
			};
			int xpos = 0, ypos = 0;
			while (p < size && ypos < h) {
				for (int yp = ypos; yp < ypos + 16; yp += 8) {
					for (int xp = xpos; xp < xpos + 16; xp += 8) {
						if (p >= size && pairs == 0) { break; }
						int id = 0;
						if (!nextId(id)) { return false; }
						if (id == 0) { continue; }
						if (id == 1) {
							if (p >= size) { return false; }
							const uchar b = uchar(data[p++]);
							motion(xp, yp, 8 - int((b >> 4) & 0xf) - biasX, 8 - int(b & 0xf) - biasY, 8);
						} else if (id == 2) {
							if (p >= size) { return false; }
							put8(xp, yp, cb4[uchar(data[p++])]);
						} else {
							for (int k = 0; k < 4; ++k) {
								const int x = xp + ((k & 1) ? 4 : 0), y = yp + ((k & 2) ? 4 : 0);
								int sub = 0;
								if (!nextId(sub)) { return false; }
								if (sub == 0) { continue; }
								if (sub == 1) {
									if (p >= size) { return false; }
									const uchar b = uchar(data[p++]);
									motion(x, y, 8 - int((b >> 4) & 0xf) - biasX, 8 - int(b & 0xf) - biasY, 4);
								} else if (sub == 2) {
									if (p >= size) { return false; }
									put4(x, y, cb4[uchar(data[p++])]);
								} else {
									if (p + 4 > size) { return false; }
									put2(x, y, cb2[uchar(data[p++])]);
									put2(x + 2, y, cb2[uchar(data[p++])]);
									put2(x, y + 2, cb2[uchar(data[p++])]);
									put2(x + 2, y + 2, cb2[uchar(data[p++])]);
								}
							}
						}
					}
				}
				xpos += 16;
				if (xpos >= w) { xpos = 0; ypos += 16; }
			}
			yLast = yCur; uLast = uCur; vLast = vCur;
			QImage img(w, h, QImage::Format_ARGB32);
			for (int y = 0; y < h; ++y) {
				auto* dst = reinterpret_cast<QRgb*>(img.scanLine(y));
				for (int x = 0; x < w; ++x) {
					const int idx = y * w + x;
					dst[x] = roqYuvToRgb(yCur[idx], uCur[idx], vCur[idx]);
				}
			}
			res.frames.append(std::move(img));
			return true;
		}
		Q_UNUSED(kRoqQuadJpeg); Q_UNUSED(kRoqQuadHang);
		return true;
	};

	qint64 pos = 8;
	while (pos + 8 <= bytes.size()) {
		if (isCancelled && isCancelled()) { return fail(QCoreApplication::translate("SlopStudioCinematic", "ROQ decoding cancelled.")); }
		const quint16 type = u16(bytes, pos);
		const quint32 sz = u24(bytes, pos + 2);
		const quint16 arg = u16(bytes, pos + 6);
		pos += 8;
		if (!spanOk(bytes, pos, sz)) { break; }
		if (!processChunk(type, arg, bytes.constData() + pos, qsizetype(sz), processChunk)) {
			return fail(QCoreApplication::translate("SlopStudioCinematic", "Failed to decode ROQ chunk 0x%1.").arg(type, 4, 16, QLatin1Char('0')));
		}
		pos += sz;
	}
	if (res.info.width <= 0 || res.info.height <= 0 || res.info.frameCount <= 0) {
		return fail(QCoreApplication::translate("SlopStudioCinematic", "ROQ file contains no decodable video frames."));
	}
	res.info.durationMs = qint64(std::llround(double(res.info.frameCount) * 1000.0 / res.info.fps));
	res.info.detailLines << QCoreApplication::translate("SlopStudioCinematic", "Format: id ROQ · %1x%2 · %3 fps · %4 frame(s)")
		.arg(res.info.width).arg(res.info.height).arg(res.info.fps, 0, 'f', 1).arg(res.info.frameCount);
	if (res.info.hasAudio) {
		res.info.detailLines << QCoreApplication::translate("SlopStudioCinematic", "Audio: %1 Hz, %2 ch, 16-bit DPCM")
			.arg(res.info.audioSampleRate).arg(res.info.audioChannels);
	}
	res.succeeded = true;
	return res;
}

} // namespace

bool looksLikeRoqCinematic(const QByteArray& bytes)
{
	return bytes.size() >= 8 && u16(bytes, 0) == kRoqMagic && u32(bytes, 2) == kRoqMagicSize;
}

bool looksLikeCinCinematic(const QString& virtualPath, const QByteArray& bytes)
{
	if (QFileInfo(virtualPath).suffix().compare(QStringLiteral("cin"), Qt::CaseInsensitive) != 0) { return false; }
	if (bytes.size() < 20 + kCinHuffTableBytes) { return false; }
	const quint32 w = u32(bytes, 0), h = u32(bytes, 4), rate = u32(bytes, 8), bps = u32(bytes, 12), ch = u32(bytes, 16);
	if (w == 0 || h == 0 || w > 1024 || h > 1024) { return false; }
	if (rate != 0 && (rate < 8000 || rate > 48000 || bps < 1 || bps > 2 || ch < 1 || ch > 2)) { return false; }
	return true;
}

bool inspectCinematicBytes(const QString& virtualPath, const QByteArray& bytes, CinematicInfo* info,
	QImage* firstFrame, QString* error, const std::function<bool()>& isCancelled)
{
	if (error) { error->clear(); }
	const int limit = firstFrame ? 1 : 0;
	const CinematicDecodeResult res = looksLikeRoqCinematic(bytes)
		? decodeRoqInternal(bytes, limit, false, isCancelled)
		: (looksLikeCinCinematic(virtualPath, bytes) ? decodeCinInternal(bytes, limit, false, isCancelled) : CinematicDecodeResult{});
	if (!res.succeeded) {
		if (error) { *error = res.error.isEmpty() ? QCoreApplication::translate("SlopStudioCinematic", "Not a supported CIN or ROQ cinematic.") : res.error; }
		return false;
	}
	if (info) { *info = res.info; }
	if (firstFrame && !res.frames.isEmpty()) { *firstFrame = res.frames.first(); }
	return true;
}

CinematicDecodeResult decodeCinematicBytes(const QString& virtualPath, const QByteArray& bytes,
	int maxFrames, const std::function<bool()>& isCancelled)
{
	const int cap = std::clamp(maxFrames, 1, 16384);
	if (looksLikeRoqCinematic(bytes)) { return decodeRoqInternal(bytes, cap, true, isCancelled); }
	if (looksLikeCinCinematic(virtualPath, bytes)) { return decodeCinInternal(bytes, cap, true, isCancelled); }
	CinematicDecodeResult res;
	res.error = QCoreApplication::translate("SlopStudioCinematic", "Unrecognised cinematic format; expected Quake II .cin or id .roq.");
	return res;
}

QByteArray encodeCinCinematic(const QVector<QImage>& frames, const AudioClip* audio,
	const CinematicEncodeOptions& options, QString* error, const std::function<bool()>& isCancelled)
{
	if (error) { error->clear(); }
	const auto fail = [&](const QString& msg) { if (error) { *error = msg; } return QByteArray(); };
	if (frames.isEmpty()) { return fail(QCoreApplication::translate("SlopStudioCinematic", "At least one frame is required to encode a CIN cinematic.")); }
	const int w = frames.first().width(), h = frames.first().height();
	if (w <= 0 || h <= 0 || w > 1024 || h > 1024) {
		return fail(QCoreApplication::translate("SlopStudioCinematic", "CIN frame dimensions must be between 1x1 and 1024x1024."));
	}

	QVector<QImage> normFrames;
	normFrames.reserve(frames.size());
	for (const QImage& src : frames) {
		if (src.isNull()) { return fail(QCoreApplication::translate("SlopStudioCinematic", "CIN input contains an empty frame.")); }
		normFrames << (src.size() == QSize(w, h) ? src.convertToFormat(QImage::Format_ARGB32) : src.scaled(w, h).convertToFormat(QImage::Format_ARGB32));
	}
	QVector<QRgb> palColors = buildTexturePalette(normFrames, 256);
	if (palColors.isEmpty()) { return fail(QCoreApplication::translate("SlopStudioCinematic", "Unable to build CIN palette.")); }
	palColors.resize(256, qRgb(0, 0, 0));
	IdTechPalette pal;
	pal.id = QStringLiteral("cin"); pal.colors = palColors;

	QVector<QByteArray> indexedFrames;
	indexedFrames.reserve(normFrames.size());
	std::array<std::array<qint64, 256>, 256> counts{};
	for (const QImage& frame : normFrames) {
		if (isCancelled && isCancelled()) { return fail(QCoreApplication::translate("SlopStudioCinematic", "CIN encoding cancelled.")); }
		const QImage idxImg = quantizeToIdTechPalette(frame, pal, options.dither);
		QByteArray pix(w * h, '\0');
		int prev = 0;
		for (int y = 0; y < h; ++y) {
			const uchar* row = idxImg.constScanLine(y);
			std::memcpy(pix.data() + y * w, row, size_t(w));
			for (int x = 0; x < w; ++x) {
				++counts[prev][row[x]];
				prev = row[x];
			}
		}
		indexedFrames.append(std::move(pix));
	}

	// Build 64 KiB histogram table (1..255 for observed symbols so every code exists).
	QByteArray histograms(kCinHuffTableBytes, '\0');
	struct HuffCode { quint64 bits = 0; int len = 0; };
	QVector<std::array<HuffCode, 256>> codeTable(256);
	for (int prev = 0; prev < 256; ++prev) {
		qint64 maxC = 0;
		for (int s = 0; s < 256; ++s) { maxC = std::max(maxC, counts[prev][s]); }
		uchar rowHist[256]{};
		int active = 0;
		for (int s = 0; s < 256; ++s) {
			if (counts[prev][s] > 0) {
				rowHist[s] = uchar(std::clamp<qint64>((counts[prev][s] * 255 + maxC - 1) / std::max<qint64>(1, maxC), 1, 255));
				++active;
			}
		}
		// Ensure at least two active symbols so every Huffman tree has a valid root >= 256.
		if (active == 0) { rowHist[0] = 1; rowHist[1] = 1; }
		else if (active == 1) { rowHist[rowHist[0] ? 1 : 0] = 1; }
		std::memcpy(histograms.data() + prev * 256, rowHist, 256);

		CinHuffTree tree;
		buildCinHuffTree(rowHist, &tree);
		const auto walk = [&](int node, quint64 bits, int depth, auto& self) -> void {
			if (node < 256) {
				codeTable[prev][node] = {bits, depth};
				return;
			}
			const int c0 = tree.nodes[node].children[0];
			const int c1 = tree.nodes[node].children[1];
			if (c0 >= 0) { self(c0, bits, depth + 1, self); }
			if (c1 >= 0) { self(c1, bits | (quint64(1) << depth), depth + 1, self); }
		};
		walk(tree.root, 0, 0, walk);
	}

	const bool hasAudio = audio && !audio->samples.isEmpty() && audio->channels >= 1 && audio->channels <= 2 && audio->sampleRate >= 8000 && audio->sampleRate <= 48000;
	const quint32 aRate = hasAudio ? quint32(audio->sampleRate) : 0u;
	const quint32 aBps = hasAudio ? 2u : 0u;
	const quint32 aCh = hasAudio ? quint32(audio->channels) : 0u;
	const int align = int(aBps * aCh);
	const int aSize1 = hasAudio ? int(aRate / kCinFps) * align : 0;
	const int aSize2 = hasAudio ? ((aRate % kCinFps != 0) ? (int(aRate / kCinFps) + 1) * align : aSize1) : 0;

	QByteArray out;
	appendU32(out, quint32(w));
	appendU32(out, quint32(h));
	appendU32(out, aRate);
	appendU32(out, aBps);
	appendU32(out, aCh);
	out.append(histograms);

	qsizetype audioSampleCursor = 0;
	for (qsizetype fi = 0; fi < indexedFrames.size(); ++fi) {
		if (isCancelled && isCancelled()) { return fail(QCoreApplication::translate("SlopStudioCinematic", "CIN encoding cancelled.")); }
		if (fi == 0) {
			appendU32(out, 1u); // Palette change
			out.append(encodeRawTexturePalette(palColors));
		} else {
			appendU32(out, 0u);
		}
		const QByteArray& pix = indexedFrames.at(fi);
		QByteArray comp;
		comp.reserve(pix.size());
		quint8 curByte = 0;
		int bitPos = 0;
		int prev = 0;
		for (qsizetype i = 0; i < pix.size(); ++i) {
			const uchar sym = uchar(pix.at(i));
			const auto code = codeTable[prev][sym];
			for (int b = 0; b < code.len; ++b) {
				if ((code.bits >> b) & 1u) { curByte |= uchar(1u << bitPos); }
				if (++bitPos == 8) { comp.append(char(curByte)); curByte = 0; bitPos = 0; }
			}
			prev = sym;
		}
		if (bitPos > 0) { comp.append(char(curByte)); }
		appendU32(out, quint32(comp.size() + 4));
		appendU32(out, quint32(pix.size()));
		out.append(comp);

		if (hasAudio) {
			const int chunkBytes = (fi & 1) ? aSize2 : aSize1;
			const int sampleCount = chunkBytes / 2;
			for (int s = 0; s < sampleCount; ++s) {
				const float v = (audioSampleCursor < audio->samples.size()) ? std::clamp(audio->samples.at(audioSampleCursor++), -1.0f, 1.0f) : 0.0f;
				const qint16 pcm = qint16(std::clamp<int>(int(std::lround(v * 32767.0f)), -32768, 32767));
				appendU16(out, quint16(pcm));
			}
		}
	}
	appendU32(out, 2u); // End of CIN
	return out;
}

QByteArray encodeRoqCinematic(const QVector<QImage>& frames, const AudioClip* audio,
	const CinematicEncodeOptions& options, QString* error, const std::function<bool()>& isCancelled)
{
	if (error) { error->clear(); }
	const auto fail = [&](const QString& msg) { if (error) { *error = msg; } return QByteArray(); };
	if (frames.isEmpty()) { return fail(QCoreApplication::translate("SlopStudioCinematic", "At least one frame is required to encode a ROQ cinematic.")); }
	const int w = frames.first().width(), h = frames.first().height();
	if (w <= 0 || h <= 0 || w > 2048 || h > 2048 || (w % 16) != 0 || (h % 16) != 0) {
		return fail(QCoreApplication::translate("SlopStudioCinematic", "ROQ frame dimensions must be positive multiples of 16 (up to 2048x2048)."));
	}
	const quint16 fps = quint16(std::clamp(options.fps, 1, 60));

	AudioClip roqAudio;
	bool hasAudio = false;
	if (audio && !audio->samples.isEmpty() && audio->channels >= 1 && audio->channels <= 2) {
		if (audio->sampleRate == kRoqSampleRate) {
			roqAudio = *audio;
			hasAudio = true;
		} else {
			const auto resampled = resampleAudioClip(*audio, kRoqSampleRate);
			if (resampled.succeeded()) { roqAudio = resampled.clip; hasAudio = true; }
		}
	}

	QByteArray out;
	appendU16(out, kRoqMagic);
	appendU32(out, kRoqMagicSize);
	appendU16(out, fps);

	QByteArray infoPayload;
	appendU16(infoPayload, quint16(w));
	appendU16(infoPayload, quint16(h));
	appendU16(infoPayload, 8u);
	appendU16(infoPayload, 4u);
	appendRoqChunk(out, kRoqInfo, 0u, infoPayload);

	qsizetype audioFrameCursor = 0;
	double audioAccum = 0.0;
	qint64 audioEmitted = 0;
	const auto& dpcm = roqDpcmTable();

	for (qsizetype fi = 0; fi < frames.size(); ++fi) {
		if (isCancelled && isCancelled()) { return fail(QCoreApplication::translate("SlopStudioCinematic", "ROQ encoding cancelled.")); }
		const QImage img = (frames.at(fi).size() == QSize(w, h) ? frames.at(fi) : frames.at(fi).scaled(w, h)).convertToFormat(QImage::Format_ARGB32);
		QVector<quint8> yPlane(w * h), uPlane(w * h), vPlane(w * h);
		for (int y = 0; y < h; ++y) {
			const auto* row = reinterpret_cast<const QRgb*>(img.constScanLine(y));
			for (int x = 0; x < w; ++x) {
				const int i = y * w + x;
				rgbToRoqYuv(row[x], yPlane[i], uPlane[i], vPlane[i]);
			}
		}

		// Collect all 2x2 cells and build a compact 256-entry codebook by deterministic sampling + nearest assignment.
		const int cellsX = w / 2, cellsY = h / 2;
		QVector<RoqCell2> allCells;
		allCells.reserve(cellsX * cellsY);
		for (int cy = 0; cy < cellsY; ++cy) {
			for (int cx = 0; cx < cellsX; ++cx) {
				const int i = (cy * 2) * w + cx * 2;
				RoqCell2 c;
				c.y[0] = yPlane[i]; c.y[1] = yPlane[i + 1]; c.y[2] = yPlane[i + w]; c.y[3] = yPlane[i + w + 1];
				c.u = quint8((int(uPlane[i]) + uPlane[i + 1] + uPlane[i + w] + uPlane[i + w + 1]) / 4);
				c.v = quint8((int(vPlane[i]) + vPlane[i + 1] + vPlane[i + w] + vPlane[i + w + 1]) / 4);
				allCells.append(c);
			}
		}
		std::array<RoqCell2, 256> cb2{};
		const int nv1 = std::min<int>(256, int(allCells.size()));
		for (int i = 0; i < nv1; ++i) {
			const qsizetype pick = (qsizetype(i) * allCells.size()) / nv1;
			cb2[i] = allCells.at(pick);
		}
		// One Lloyd refinement iteration for crisp colors.
		QVector<quint8> cellAssign(allCells.size(), 0);
		for (int iter = 0; iter < 2; ++iter) {
			std::array<std::array<qint64, 7>, 256> sums{};
			for (qsizetype ci = 0; ci < allCells.size(); ++ci) {
				const auto& c = allCells.at(ci);
				int best = 0, bestD = 0x7fffffff;
				for (int k = 0; k < nv1; ++k) {
					const auto& e = cb2[k];
					const int d = (int(c.y[0]) - e.y[0]) * (int(c.y[0]) - e.y[0])
						+ (int(c.y[1]) - e.y[1]) * (int(c.y[1]) - e.y[1])
						+ (int(c.y[2]) - e.y[2]) * (int(c.y[2]) - e.y[2])
						+ (int(c.y[3]) - e.y[3]) * (int(c.y[3]) - e.y[3])
						+ 2 * (int(c.u) - e.u) * (int(c.u) - e.u)
						+ 2 * (int(c.v) - e.v) * (int(c.v) - e.v);
					if (d < bestD) { bestD = d; best = k; if (d == 0) { break; } }
				}
				cellAssign[ci] = quint8(best);
				sums[best][0] += c.y[0]; sums[best][1] += c.y[1]; sums[best][2] += c.y[2]; sums[best][3] += c.y[3];
				sums[best][4] += c.u; sums[best][5] += c.v; sums[best][6] += 1;
			}
			if (iter == 0) {
				for (int k = 0; k < nv1; ++k) {
					if (sums[k][6] > 0) {
						const qint64 n = sums[k][6];
						cb2[k].y[0] = quint8(sums[k][0] / n); cb2[k].y[1] = quint8(sums[k][1] / n);
						cb2[k].y[2] = quint8(sums[k][2] / n); cb2[k].y[3] = quint8(sums[k][3] / n);
						cb2[k].u = quint8(sums[k][4] / n); cb2[k].v = quint8(sums[k][5] / n);
					}
				}
			}
		}

		// Emit codebook (nv1 2x2 entries, 0 4x4 entries — every 4x4 uses CCC with 4 2x2 indices).
		QByteArray cbPayload;
		cbPayload.reserve(nv1 * 6);
		for (int i = 0; i < nv1; ++i) {
			cbPayload.append(char(cb2[i].y[0])); cbPayload.append(char(cb2[i].y[1]));
			cbPayload.append(char(cb2[i].y[2])); cbPayload.append(char(cb2[i].y[3]));
			cbPayload.append(char(cb2[i].u)); cbPayload.append(char(cb2[i].v));
		}
		const quint16 cbArg = quint16(((nv1 == 256 ? 0 : nv1) << 8) | 0);
		appendRoqChunk(out, kRoqQuadCodebook, cbArg, cbPayload);

		// Emit VQ chunk: every 8x8 -> CCC (3), every 4x4 -> CCC (3) + 4 cellAssign indices.
		// Because each 8x8 emits 1 + 4 = 5 type-codes, pack type words cleanly into a stream.
		QByteArray vqPayload;
		int typeWordOffset = -1;
		quint16 typeWord = 0;
		int typeCount = 0;
		const auto emitType = [&](int code) {
			if (typeCount == 0) {
				typeWordOffset = int(vqPayload.size());
				vqPayload.append('\0'); vqPayload.append('\0');
				typeWord = 0;
			}
			typeWord |= quint16((code & 3) << (14 - typeCount * 2));
			if (++typeCount == 8) {
				qToLittleEndian(typeWord, vqPayload.data() + typeWordOffset);
				typeCount = 0;
			}
		};
		for (int ypos = 0; ypos < h; ypos += 16) {
			for (int xpos = 0; xpos < w; xpos += 16) {
				for (int yp = ypos; yp < ypos + 16; yp += 8) {
					for (int xp = xpos; xp < xpos + 16; xp += 8) {
						emitType(3); // 8x8 subdivide
						for (int k = 0; k < 4; ++k) {
							const int x = xp + ((k & 1) ? 4 : 0), y = yp + ((k & 2) ? 4 : 0);
							emitType(3); // 4x4 -> four 2x2 cells
							const int cx = x / 2, cy = y / 2;
							vqPayload.append(char(cellAssign[cy * cellsX + cx]));
							vqPayload.append(char(cellAssign[cy * cellsX + cx + 1]));
							vqPayload.append(char(cellAssign[(cy + 1) * cellsX + cx]));
							vqPayload.append(char(cellAssign[(cy + 1) * cellsX + cx + 1]));
						}
					}
				}
			}
		}
		if (typeCount > 0 && typeWordOffset >= 0) {
			qToLittleEndian(typeWord, vqPayload.data() + typeWordOffset);
		}
		appendRoqChunk(out, kRoqQuadVq, 0u, vqPayload);

		if (hasAudio) {
			audioAccum += double(kRoqSampleRate) / double(fps);
			const qint64 target = qint64(audioAccum);
			const int wantFrames = int(std::max<qint64>(0, target - audioEmitted));
			audioEmitted += wantFrames;
			if (wantFrames > 0) {
				const auto sampleAt = [&](qsizetype frameIdx, int ch) -> qint16 {
					const qsizetype sIdx = frameIdx * roqAudio.channels + ch;
					const float v = (sIdx < roqAudio.samples.size()) ? std::clamp(roqAudio.samples.at(sIdx), -1.0f, 1.0f) : 0.0f;
					return qint16(std::clamp<int>(int(std::lround(v * 32767.0f)), -32768, 32767));
				};
				if (roqAudio.channels == 1) {
					int prev = 0;
					QByteArray audioBytes;
					audioBytes.reserve(wantFrames);
					for (int i = 0; i < wantFrames; ++i) {
						const int targetS = sampleAt(audioFrameCursor++, 0);
						const quint8 code = encodeRoqDpcmDelta(targetS - prev);
						prev = int(qint16((prev + dpcm[code]) & 0xffff));
						audioBytes.append(char(code));
					}
					appendRoqChunk(out, kRoqSoundMono, 0u, audioBytes);
				} else {
					int prevL = 0, prevR = 0;
					QByteArray audioBytes;
					audioBytes.reserve(wantFrames * 2);
					for (int i = 0; i < wantFrames; ++i) {
						const int tL = sampleAt(audioFrameCursor, 0);
						const int tR = sampleAt(audioFrameCursor++, 1);
						const quint8 cL = encodeRoqDpcmDelta(tL - prevL);
						const quint8 cR = encodeRoqDpcmDelta(tR - prevR);
						prevL = int(qint16((prevL + dpcm[cL]) & 0xffff));
						prevR = int(qint16((prevR + dpcm[cR]) & 0xffff));
						audioBytes.append(char(cL));
						audioBytes.append(char(cR));
					}
					appendRoqChunk(out, kRoqSoundStereo, 0u, audioBytes);
				}
			}
		}
	}
	return out;
}

CinematicExportReport exportCinematicToDirectory(const QString& virtualPath, const QByteArray& bytes,
	const CinematicExportOptions& options, const std::function<bool()>& isCancelled)
{
	CinematicExportReport report;
	if (options.outputDirectory.trimmed().isEmpty()) {
		report.error = QCoreApplication::translate("SlopStudioCinematic", "Output directory is required.");
		return report;
	}
	const CinematicDecodeResult decoded = decodeCinematicBytes(virtualPath, bytes, options.maxFrames, isCancelled);
	if (!decoded.succeeded) {
		report.error = decoded.error;
		return report;
	}
	report.info = decoded.info;
	QString fmt = options.imageFormat.trimmed().toLower();
	if (fmt.isEmpty()) { fmt = QStringLiteral("png"); }
	const QString ext = (fmt == QStringLiteral("jpeg")) ? QStringLiteral("jpg") : fmt;
	const QString prefix = options.prefix.trimmed().isEmpty() ? QStringLiteral("frame") : options.prefix.trimmed();
	const QDir dir(options.outputDirectory);
	if (!options.dryRun && !dir.exists() && !QDir().mkpath(dir.absolutePath())) {
		report.error = QCoreApplication::translate("SlopStudioCinematic", "Unable to create cinematic export directory.");
		return report;
	}

	const auto writeFile = [&](const QString& path, const QByteArray& data) -> bool {
		if (QFileInfo::exists(path) && !options.overwrite) {
			report.error = QCoreApplication::translate("SlopStudioCinematic", "Output file already exists: %1").arg(path);
			return false;
		}
		if (options.dryRun) { return true; }
		QSaveFile f(path);
		if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit()) {
			report.error = QCoreApplication::translate("SlopStudioCinematic", "Unable to write output file: %1").arg(path);
			return false;
		}
		return true;
	};

	for (qsizetype i = 0; i < decoded.frames.size(); ++i) {
		if (isCancelled && isCancelled()) {
			report.error = QCoreApplication::translate("SlopStudioCinematic", "Cinematic export cancelled.");
			return report;
		}
		const QString path = dir.filePath(QStringLiteral("%1_%2.%3").arg(prefix).arg(int(i), 4, 10, QLatin1Char('0')).arg(ext));
		QByteArray payload;
		if (fmt == QStringLiteral("qoi")) {
			payload = encodeQoiImage(decoded.frames.at(i), &report.error, isCancelled);
		} else if (fmt == QStringLiteral("tga")) {
			TextureExportOptions texOpt; texOpt.format = TextureExportFormat::Targa;
			const auto enc = encodeTextureExport(decoded.frames.at(i), texOpt);
			payload = enc.bytes; report.error = enc.error;
		} else {
			QBuffer buf(&payload);
			buf.open(QIODevice::WriteOnly);
			QImageWriter writer(&buf, (fmt == QStringLiteral("jpg") ? QByteArray("jpeg") : fmt.toLatin1()));
			if (!writer.write(decoded.frames.at(i))) { report.error = writer.errorString(); }
		}
		if (payload.isEmpty() || !writeFile(path, payload)) { return report; }
		report.framePaths << path;
		++report.framesExported;
	}
	if (options.exportAudioWav && !decoded.audio.samples.isEmpty()) {
		const QString wavPath = dir.filePath(prefix + QStringLiteral("_audio.wav"));
		const QByteArray wavBytes = encodeAudioWav(decoded.audio, AudioWavOptions{}, &report.error);
		if (wavBytes.isEmpty() || !writeFile(wavPath, wavBytes)) { return report; }
		report.audioPath = wavPath;
		report.audioExported = true;
	}
	report.succeeded = true;
	return report;
}

} // namespace slopstudio
