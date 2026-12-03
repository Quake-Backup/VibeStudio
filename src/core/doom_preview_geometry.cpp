#include "core/doom_preview_geometry.h"
#include "core/level_scene.h"
#include "core/level_udmf.h"
#include "core/level_visibility.h"

#include <QCoreApplication>
#include <QHash>
#include <QMap>
#include <QSet>
#include <algorithm>
#include <cmath>

namespace slopstudio {

QString doomPreviewMaterialKey(const QString& name, bool flat)
{
	return (flat ? QStringLiteral("flats/") : QStringLiteral("textures/")) + name.trimmed().toCaseFolded();
}

namespace {
struct Edge { QPointF a, b; };
struct Boundary {
	QVector<Edge> edges;
	QHash<int, int> balance;
	QSet<int> vertexIds;
	bool invalid = false;
};
struct UdmfPlane {
	bool active = false;
	double a = 0.0, b = 0.0, c = 1.0, d = 0.0;
	double heightAt(double x, double y, double fallback) const
	{
		if (!active || std::abs(c) <= 1e-9) {
			return fallback;
		}
		const double z = -(a * x + b * y + d) / c;
		return std::isfinite(z) ? z : fallback;
	}
	LevelMapVec3 normal(bool ceiling) const
	{
		if (!active || std::abs(c) <= 1e-9) {
			return {0.0, 0.0, ceiling ? -1.0 : 1.0, true};
		}
		const double len = std::sqrt(a * a + b * b + c * c);
		if (!std::isfinite(len) || len <= 1e-9) {
			return {0.0, 0.0, ceiling ? -1.0 : 1.0, true};
		}
		const double sign = ((ceiling ? -c : c) < 0.0) ? -1.0 : 1.0;
		return {sign * a / len, sign * b / len, sign * c / len, true};
	}
};
struct UdmfFlatTransform {
	double panX = 0.0, panY = 0.0;
	double scaleX = 1.0, scaleY = 1.0;
	double rotationDeg = 0.0;
};
struct UdmfSectorVisual {
	UdmfPlane floorPlane;
	UdmfPlane ceilingPlane;
	UdmfFlatTransform floorTransform;
	UdmfFlatTransform ceilingTransform;
};
struct UdmfWallPartTransform {
	double offsetX = 0.0, offsetY = 0.0;
	double scaleX = 1.0, scaleY = 1.0;
};
struct UdmfSidedefVisual {
	UdmfWallPartTransform top;
	UdmfWallPartTransform mid;
	UdmfWallPartTransform bottom;
};
struct UdmfVertexHeights {
	bool hasFloor = false, hasCeiling = false;
	double zFloor = 0.0, zCeiling = 0.0;
};
bool finite(const LevelMapDoomVertex& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::abs(v.x) <= 1e7 && std::abs(v.y) <= 1e7; }
bool named(const QString& name) { return !name.trimmed().isEmpty() && name != QStringLiteral("-"); }
double xAt(const Edge& edge, double y) { return edge.a.x() + (edge.b.x() - edge.a.x()) * ((y - edge.a.y()) / (edge.b.y() - edge.a.y())); }

bool udmfNumber(const QHash<QString, double>& props, const char* key, double* out)
{
	const auto it = props.constFind(QLatin1String(key));
	if (it == props.cend() || !std::isfinite(it.value())) {
		return false;
	}
	*out = it.value();
	return true;
}

UdmfPlane planeFromThreePoints(const LevelMapVec3& p0, const LevelMapVec3& p1, const LevelMapVec3& p2, bool ceiling)
{
	const double ux = p1.x - p0.x, uy = p1.y - p0.y, uz = p1.z - p0.z;
	const double vx = p2.x - p0.x, vy = p2.y - p0.y, vz = p2.z - p0.z;
	double nx = uy * vz - uz * vy;
	double ny = uz * vx - ux * vz;
	double nz = ux * vy - uy * vx;
	const double len = std::sqrt(nx * nx + ny * ny + nz * nz);
	if (!std::isfinite(len) || len <= 1e-9 || std::abs(nz) <= 1e-7) {
		return {};
	}
	const double sign = ((ceiling ? -nz : nz) < 0.0) ? -1.0 : 1.0;
	nx = sign * nx / len;
	ny = sign * ny / len;
	nz = sign * nz / len;
	const double d = -(nx * p0.x + ny * p0.y + nz * p0.z);
	return {true, nx, ny, nz, d};
}

QPointF udmfFlatUv(double x, double y, double width, double height, const UdmfFlatTransform& transform)
{
	const double baseU = x;
	const double baseV = -y;
	double rotU = baseU;
	double rotV = baseV;
	if (std::abs(transform.rotationDeg) > 1e-9) {
		constexpr double kDegToRad = 3.14159265358979323846 / 180.0;
		const double rad = transform.rotationDeg * kDegToRad;
		const double c = std::cos(rad);
		const double s = std::sin(rad);
		rotU = baseU * c - baseV * s;
		rotV = baseU * s + baseV * c;
	}
	const double sx = std::abs(transform.scaleX) > 1e-9 ? transform.scaleX : 1.0;
	const double sy = std::abs(transform.scaleY) > 1e-9 ? transform.scaleY : 1.0;
	return {(rotU * sx + transform.panX) / width, (rotV * sy + transform.panY) / height};
}
}

DoomPreviewGeometry buildDoomPreviewGeometry(const LevelMapDocument& document, const LevelMapPreviewMeshOptions& options)
{
	DoomPreviewGeometry result;
	const auto hidden = levelMapHiddenObjects(document);
	QHash<int, const LevelMapDoomVertex*> vertices;
	QHash<int, const LevelMapDoomSidedef*> sides;
	QHash<int, const LevelMapDoomSector*> sectors;
	for (const auto& v : document.doomVertices) { vertices.insert(v.id, &v); }
	for (const auto& s : document.doomSidedefs) { sides.insert(s.id, &s); }
	for (const auto& s : document.doomSectors) { sectors.insert(s.id, &s); }

	// Extract optional UDMF sector slope planes, vertex heights, and flat/wall transforms.
	QHash<int, UdmfSectorVisual> udmfSectors;
	QHash<int, UdmfSidedefVisual> udmfSidedefs;
	QHash<int, UdmfVertexHeights> udmfVertexHeights;
	if (document.doomFormat == LevelMapDoomFormat::Udmf && document.doomUdmf) {
		for (const LevelUdmfBlock& block : document.doomUdmf->blocks) {
			if (block.type == QLatin1String("sector")) {
				QHash<QString, double> nums;
				for (const LevelUdmfProperty& prop : block.properties) {
					if (prop.kind == LevelUdmfValueKind::Number && prop.value.isDouble()) {
						nums.insert(prop.name, prop.value.toDouble());
					}
				}
				UdmfSectorVisual vis;
				double a = 0, b = 0, c = 0, d = 0;
				if (udmfNumber(nums, "floorplane_a", &a) && udmfNumber(nums, "floorplane_b", &b)
					&& udmfNumber(nums, "floorplane_c", &c) && udmfNumber(nums, "floorplane_d", &d) && std::abs(c) > 1e-9) {
					vis.floorPlane = {true, a, b, c, d};
				}
				if (udmfNumber(nums, "ceilingplane_a", &a) && udmfNumber(nums, "ceilingplane_b", &b)
					&& udmfNumber(nums, "ceilingplane_c", &c) && udmfNumber(nums, "ceilingplane_d", &d) && std::abs(c) > 1e-9) {
					vis.ceilingPlane = {true, a, b, c, d};
				}
				udmfNumber(nums, "xpanningfloor", &vis.floorTransform.panX);
				udmfNumber(nums, "ypanningfloor", &vis.floorTransform.panY);
				udmfNumber(nums, "xscalefloor", &vis.floorTransform.scaleX);
				udmfNumber(nums, "yscalefloor", &vis.floorTransform.scaleY);
				udmfNumber(nums, "rotationfloor", &vis.floorTransform.rotationDeg);
				udmfNumber(nums, "xpanningceiling", &vis.ceilingTransform.panX);
				udmfNumber(nums, "ypanningceiling", &vis.ceilingTransform.panY);
				udmfNumber(nums, "xscaleceiling", &vis.ceilingTransform.scaleX);
				udmfNumber(nums, "yscaleceiling", &vis.ceilingTransform.scaleY);
				udmfNumber(nums, "rotationceiling", &vis.ceilingTransform.rotationDeg);
				udmfSectors.insert(block.index, vis);
			} else if (block.type == QLatin1String("sidedef")) {
				QHash<QString, double> nums;
				for (const LevelUdmfProperty& prop : block.properties) {
					if (prop.kind == LevelUdmfValueKind::Number && prop.value.isDouble()) {
						nums.insert(prop.name, prop.value.toDouble());
					}
				}
				UdmfSidedefVisual vis;
				udmfNumber(nums, "offsetx_top", &vis.top.offsetX);
				udmfNumber(nums, "offsety_top", &vis.top.offsetY);
				udmfNumber(nums, "scalex_top", &vis.top.scaleX);
				udmfNumber(nums, "scaley_top", &vis.top.scaleY);
				udmfNumber(nums, "offsetx_mid", &vis.mid.offsetX);
				udmfNumber(nums, "offsety_mid", &vis.mid.offsetY);
				udmfNumber(nums, "scalex_mid", &vis.mid.scaleX);
				udmfNumber(nums, "scaley_mid", &vis.mid.scaleY);
				udmfNumber(nums, "offsetx_bottom", &vis.bottom.offsetX);
				udmfNumber(nums, "offsety_bottom", &vis.bottom.offsetY);
				udmfNumber(nums, "scalex_bottom", &vis.bottom.scaleX);
				udmfNumber(nums, "scaley_bottom", &vis.bottom.scaleY);
				udmfSidedefs.insert(block.index, vis);
			} else if (block.type == QLatin1String("vertex")) {
				UdmfVertexHeights vh;
				for (const LevelUdmfProperty& prop : block.properties) {
					if (prop.kind != LevelUdmfValueKind::Number || !prop.value.isDouble()) {
						continue;
					}
					if (prop.name == QLatin1String("zfloor")) {
						vh.hasFloor = true;
						vh.zFloor = prop.value.toDouble();
					} else if (prop.name == QLatin1String("zceiling")) {
						vh.hasCeiling = true;
						vh.zCeiling = prop.value.toDouble();
					}
				}
				if (vh.hasFloor || vh.hasCeiling) {
					udmfVertexHeights.insert(block.index, vh);
				}
			}
		}
	}

	// Pass 1: gather sector boundaries first so triangular UDMF vertex heights
	// can resolve their slope plane before walls are extruded.
	QHash<int, Boundary> boundaries;
	for (const auto& line : document.doomLinedefs) {
		const auto* a = vertices.value(line.startVertex);
		const auto* b = vertices.value(line.endVertex);
		const auto* front = sides.value(line.frontSidedef);
		const auto* back = sides.value(line.backSidedef);
		const auto* fs = front ? sectors.value(front->sector) : nullptr;
		const auto* bs = back ? sectors.value(back->sector) : nullptr;
		const bool valid = a && b && finite(*a) && finite(*b) && (a->x != b->x || a->y != b->y);
		for (int pass = 0; pass < 2; ++pass) {
			const auto* own = pass ? bs : fs;
			if (!own || (fs && bs && fs->id == bs->id)) { continue; }
			auto& boundary = boundaries[own->id];
			if (!valid) { boundary.invalid = true; continue; }
			const auto* from = pass ? b : a; const auto* to = pass ? a : b;
			boundary.edges << Edge {{from->x, from->y}, {to->x, to->y}};
			boundary.vertexIds.insert(from->id);
			boundary.vertexIds.insert(to->id);
			++boundary.balance[from->id]; --boundary.balance[to->id];
		}
	}

	// Resolve ZDoom-style triangular sector vertex heights (zfloor / zceiling) when no explicit plane is set.
	if (!udmfVertexHeights.isEmpty()) {
		for (const auto& sector : document.doomSectors) {
			const auto boundary = boundaries.value(sector.id);
			if (boundary.invalid || boundary.vertexIds.size() != 3) {
				continue;
			}
			auto& vis = udmfSectors[sector.id];
			const QList<int> vIds = boundary.vertexIds.values();
			const auto* v0 = vertices.value(vIds[0]);
			const auto* v1 = vertices.value(vIds[1]);
			const auto* v2 = vertices.value(vIds[2]);
			if (!v0 || !v1 || !v2) {
				continue;
			}
			const auto h0 = udmfVertexHeights.value(vIds[0]);
			const auto h1 = udmfVertexHeights.value(vIds[1]);
			const auto h2 = udmfVertexHeights.value(vIds[2]);
			if (!vis.floorPlane.active && (h0.hasFloor || h1.hasFloor || h2.hasFloor)) {
				vis.floorPlane = planeFromThreePoints(
					{v0->x, v0->y, h0.hasFloor ? h0.zFloor : double(sector.floorHeight), true},
					{v1->x, v1->y, h1.hasFloor ? h1.zFloor : double(sector.floorHeight), true},
					{v2->x, v2->y, h2.hasFloor ? h2.zFloor : double(sector.floorHeight), true}, false);
			}
			if (!vis.ceilingPlane.active && (h0.hasCeiling || h1.hasCeiling || h2.hasCeiling)) {
				vis.ceilingPlane = planeFromThreePoints(
					{v0->x, v0->y, h0.hasCeiling ? h0.zCeiling : double(sector.ceilingHeight), true},
					{v1->x, v1->y, h1.hasCeiling ? h1.zCeiling : double(sector.ceilingHeight), true},
					{v2->x, v2->y, h2.hasCeiling ? h2.zCeiling : double(sector.ceilingHeight), true}, true);
			}
		}
	}

	const auto sectorFloorZ = [&](const LevelMapDoomSector& sector, double x, double y) {
		const auto it = udmfSectors.constFind(sector.id);
		return it != udmfSectors.cend() ? it->floorPlane.heightAt(x, y, double(sector.floorHeight)) : double(sector.floorHeight);
	};
	const auto sectorCeilingZ = [&](const LevelMapDoomSector& sector, double x, double y) {
		const auto it = udmfSectors.constFind(sector.id);
		return it != udmfSectors.cend() ? it->ceilingPlane.heightAt(x, y, double(sector.ceilingHeight)) : double(sector.ceilingHeight);
	};

	int triangles = 0;
	const int limit = std::max(0, options.triangleLimit);
	const auto cancelled = [&] { if (options.isCancelled && options.isCancelled()) { result.cancelled = true; } return result.cancelled; };
	const auto add = [&](DoomPreviewPolygon polygon) {
		const int count = static_cast<int>(polygon.points.size()) - 2;
		if (triangles + count > limit) { result.truncated = true; return false; }
		triangles += count;
		result.polygons << std::move(polygon);
		return true;
	};
	for (const auto& line : document.doomLinedefs) {
		if (cancelled()) { return result; }
		const auto* a = vertices.value(line.startVertex);
		const auto* b = vertices.value(line.endVertex);
		const auto* front = sides.value(line.frontSidedef);
		const auto* back = sides.value(line.backSidedef);
		const auto* fs = front ? sectors.value(front->sector) : nullptr;
		const auto* bs = back ? sectors.value(back->sector) : nullptr;
		const bool valid = a && b && finite(*a) && finite(*b) && (a->x != b->x || a->y != b->y);
		if (!valid || !fs) { continue; }
		for (int pass = 0; pass < (bs ? 2 : 1); ++pass) {
			const auto& side = *(pass ? back : front);
			const auto& own = *(pass ? bs : fs);
			if (hidden.contains(levelMapSelectionRefId({LevelMapSelectionKind::DoomLinedef, line.id}))
				|| hidden.contains(levelMapSelectionRefId({LevelMapSelectionKind::DoomSector, own.id}))) { continue; }
			const auto* other = pass ? fs : bs;
			const auto* from = pass ? b : a; const auto* to = pass ? a : b;
			const double length = std::hypot(to->x - from->x, to->y - from->y);
			const double ownFloorA = sectorFloorZ(own, from->x, from->y);
			const double ownFloorB = sectorFloorZ(own, to->x, to->y);
			const double ownCeilA = sectorCeilingZ(own, from->x, from->y);
			const double ownCeilB = sectorCeilingZ(own, to->x, to->y);
			const double otherFloorA = other ? sectorFloorZ(*other, from->x, from->y) : ownFloorA;
			const double otherFloorB = other ? sectorFloorZ(*other, to->x, to->y) : ownFloorB;
			const double otherCeilA = other ? sectorCeilingZ(*other, from->x, from->y) : ownCeilA;
			const double otherCeilB = other ? sectorCeilingZ(*other, to->x, to->y) : ownCeilB;
			const auto sideVis = udmfSidedefs.value(side.id);

			const auto wall = [&](LevelMaterialKind kind, double lowA, double lowB, double highA, double highB, const QString& texture) {
				lowA = std::max(lowA, ownFloorA);
				lowB = std::max(lowB, ownFloorB);
				highA = std::min(highA, ownCeilA);
				highB = std::min(highB, ownCeilB);
				if ((highA <= lowA && highB <= lowB) || (other && !named(texture))) { return; }
				const auto key = doomPreviewMaterialKey(texture, false);
				const auto size = options.textureSizes.value(key, QSize(64, 128));
				const double width = std::max(1, size.width()), height = std::max(1, size.height());
				const UdmfWallPartTransform& part = kind == LevelMaterialKind::WallUpper ? sideVis.top
					: (kind == LevelMaterialKind::WallLower ? sideVis.bottom : sideVis.mid);
				const double scaleX = std::abs(part.scaleX) > 1e-9 ? part.scaleX : 1.0;
				const double scaleY = std::abs(part.scaleY) > 1e-9 ? part.scaleY : 1.0;
				const double offX = double(side.offsetX) + part.offsetX;
				const double offY = double(side.offsetY) + part.offsetY;
				// Doom wall anchors, adapted from Chocolate Doom 3.1.0 r_segs.c,
				// R_StoreWallRange/R_RenderMaskedSegRange (GPL-2.0-or-later).
				// Copyright (C) 1993-1996 Id Software, Inc.; 2005-2014 Simon Howard.
				// https://github.com/chocolate-doom/chocolate-doom/blob/chocolate-doom-3.1.0/src/doom/r_segs.c
				// This adaptation is distributed under GPL-3.0-or-later; no warranty.
				double anchor = own.ceilingHeight;
				if (kind == LevelMaterialKind::WallUpper && other) { anchor = line.flags & 8 ? own.ceilingHeight : other->ceilingHeight + height; }
				else if (kind == LevelMaterialKind::WallLower && other) { anchor = line.flags & 16 ? own.ceilingHeight : other->floorHeight; }
				else if (kind == LevelMaterialKind::WallMiddle) {
					anchor = line.flags & 16 ? (other ? std::max(own.floorHeight, other->floorHeight) : own.floorHeight) + height
						: (other ? std::min(own.ceilingHeight, other->ceilingHeight) : own.ceilingHeight);
				}
				anchor += offY;
				if (kind == LevelMaterialKind::WallMiddle && other) {
					lowA = std::max(lowA, anchor - height); highA = std::min(highA, anchor);
					lowB = std::max(lowB, anchor - height); highB = std::min(highB, anchor);
				}
				if (highA <= lowA && highB <= lowB) { return; }
				DoomPreviewPolygon polygon;
				polygon.material = key;
				const auto uvAt = [&](double along, double z) -> QPointF {
					return {(offX + along * scaleX) / width, ((anchor - z) * scaleY) / height};
				};
				if (highA > lowA && highB > lowB) {
					polygon.points = {{from->x, from->y, lowA, true}, {to->x, to->y, lowB, true}, {to->x, to->y, highB, true}, {from->x, from->y, highA, true}};
					polygon.uv = {uvAt(0.0, lowA), uvAt(length, lowB), uvAt(length, highB), uvAt(0.0, highA)};
				} else if (highA > lowA) {
					// When sloped planes cross along the linedef (highB < lowB), clip at the
					// exact crossing parameter t instead of stretching the triangle to `to`.
					const double dA = highA - lowA;
					const double dB = lowB - highB;
					const double t = (dB > 0.0 && (dA + dB) > 1e-9) ? std::clamp(dA / (dA + dB), 0.0, 1.0) : 1.0;
					const double crossX = from->x + (to->x - from->x) * t;
					const double crossY = from->y + (to->y - from->y) * t;
					const double crossZ = lowA + (lowB - lowA) * t;
					polygon.points = {{from->x, from->y, lowA, true}, {crossX, crossY, crossZ, true}, {from->x, from->y, highA, true}};
					polygon.uv = {uvAt(0.0, lowA), uvAt(length * t, crossZ), uvAt(0.0, highA)};
				} else {
					const double dA = lowA - highA;
					const double dB = highB - lowB;
					const double t = (dA > 0.0 && (dA + dB) > 1e-9) ? std::clamp(dA / (dA + dB), 0.0, 1.0) : 0.0;
					const double crossX = from->x + (to->x - from->x) * t;
					const double crossY = from->y + (to->y - from->y) * t;
					const double crossZ = lowA + (lowB - lowA) * t;
					polygon.points = {{crossX, crossY, crossZ, true}, {to->x, to->y, lowB, true}, {to->x, to->y, highB, true}};
					polygon.uv = {uvAt(length * t, crossZ), uvAt(length, lowB), uvAt(length, highB)};
				}
				polygon.normal = {(to->y - from->y) / length, -(to->x - from->x) / length, 0, true};
				polygon.owner = {LevelMapSelectionKind::DoomLinedef, line.id}; polygon.target = {kind, side.id};
				if (add(std::move(polygon))) { ++result.walls; }
			};
			if (!other) {
				wall(LevelMaterialKind::WallMiddle, ownFloorA, ownFloorB, ownCeilA, ownCeilB, side.middleTexture);
			} else {
				wall(LevelMaterialKind::WallLower, ownFloorA, ownFloorB, otherFloorA, otherFloorB, side.lowerTexture);
				wall(LevelMaterialKind::WallUpper, otherCeilA, otherCeilB, ownCeilA, ownCeilB, side.upperTexture);
				wall(LevelMaterialKind::WallMiddle, std::max(ownFloorA, otherFloorA), std::max(ownFloorB, otherFloorB),
					std::min(ownCeilA, otherCeilA), std::min(ownCeilB, otherCeilB), side.middleTexture);
			}
		}
	}
	// Work is bounded independently of output: a malformed comb may have many
	// active edges without producing any useful triangles. No GUI work occurs here.
	qint64 work = 0;
	for (const auto& sector : document.doomSectors) {
		if (hidden.contains(levelMapSelectionRefId({LevelMapSelectionKind::DoomSector, sector.id}))) { continue; }
		if (cancelled()) { return result; }
		const auto boundary = boundaries.value(sector.id);
		if (boundary.edges.isEmpty()) { continue; }
		const auto sectorVis = udmfSectors.value(sector.id);
		const bool sloped = sectorVis.floorPlane.active || sectorVis.ceilingPlane.active;
		bool heightsValid = sector.floorHeight <= sector.ceilingHeight;
		if (sloped && !heightsValid) {
			for (const Edge& edge : boundary.edges) {
				if (sectorFloorZ(sector, edge.a.x(), edge.a.y()) <= sectorCeilingZ(sector, edge.a.x(), edge.a.y()) + 1e-4) {
					heightsValid = true;
					break;
				}
			}
		}
		bool valid = !boundary.invalid && heightsValid;
		for (int balance : boundary.balance) { valid &= balance == 0; }
		QMap<double, QVector<int>> starts;
		QMap<double, QVector<Edge>> horizontals;
		QVector<double> levels;
		for (int i = 0; i < boundary.edges.size(); ++i) {
			const auto& edge = boundary.edges[i];
			levels << edge.a.y() << edge.b.y();
			if (edge.a.y() != edge.b.y()) { starts[std::min(edge.a.y(), edge.b.y())] << i; }
			else { horizontals[edge.a.y()] << edge; }
		}
		std::sort(levels.begin(), levels.end()); levels.erase(std::unique(levels.begin(), levels.end()), levels.end());
		QVector<int> active;
		QVector<QVector<QPointF>> pieces;
		int needed = 0;
		for (int band = 0; valid && band + 1 < levels.size(); ++band) {
			if (cancelled()) { return result; }
			const double y0 = levels[band], y1 = levels[band + 1], mid = (y0 + y1) * 0.5;
			active.removeIf([&](int index) { const auto& e = boundary.edges[index]; return std::max(e.a.y(), e.b.y()) <= y0; });
			active += starts.value(y0);
			work += active.size();
			if (work > 4000000) { result.truncated = true; valid = false; break; }
			std::sort(active.begin(), active.end(), [&](int a, int b) { return xAt(boundary.edges[a], mid) < xAt(boundary.edges[b], mid); });
			if (active.size() % 2) { valid = false; break; }
			// All edge order, including across holes, must remain consistent in
			// this slab. Crossings are invalid topology, not a licence to fill it.
			for (int i = 1; i < active.size(); ++i) {
				const auto& left = boundary.edges[active[i-1]]; const auto& right = boundary.edges[active[i]];
				if (xAt(left, y0) > xAt(right, y0) + 1e-8 || xAt(left, y1) > xAt(right, y1) + 1e-8
					|| std::abs(xAt(left, mid) - xAt(right, mid)) < 1e-8) { valid = false; break; }
				for (double y : {y0, y1}) {
					if (std::abs(xAt(left, y) - xAt(right, y)) < 1e-8
						&& !((left.a.y() == y || left.b.y() == y) && (right.a.y() == y || right.b.y() == y))) { valid = false; break; }
				}
			}
			for (double y : {y0, y1}) {
				if (!valid) { break; }
				auto rows = horizontals.value(y);
				std::sort(rows.begin(), rows.end(), [](const Edge& a, const Edge& b) { return std::min(a.a.x(), a.b.x()) < std::min(b.a.x(), b.b.x()); });
				double previous = -1e100;
				for (const auto& horizontal : rows) {
					const double left = std::min(horizontal.a.x(), horizontal.b.x()), right = std::max(horizontal.a.x(), horizontal.b.x());
					if (left < previous - 1e-8) { valid = false; break; } previous = right;
					const auto first = std::lower_bound(active.cbegin(), active.cend(), left - 1e-8,
						[&](int index, double x) { return xAt(boundary.edges[index], y) < x; });
					for (auto it = first; it != active.cend(); ++it) {
						const auto& edge = boundary.edges[*it]; const double x = xAt(edge, y);
						if (x > right + 1e-8) { break; }
						if (++work > 4000000) { result.truncated = true; valid = false; break; }
						if ((x > left + 1e-8 && x < right - 1e-8) || (edge.a.y() != y && edge.b.y() != y)) { valid = false; break; }
					}
				}
			}
			for (int i = 0; valid && i < active.size(); i += 2) {
				const auto& left = boundary.edges[active[i]]; const auto& right = boundary.edges[active[i+1]];
				QVector<QPointF> polygon {{xAt(left, y0), y0}, {xAt(right, y0), y0}, {xAt(right, y1), y1}, {xAt(left, y1), y1}};
				for (int c = int(polygon.size()) - 1; c >= 0; --c) { if (polygon[c] == polygon[(c + 1) % polygon.size()]) { polygon.removeAt(c); } }
				if (polygon.size() < 3) { continue; }
				needed += 2 * (int(polygon.size()) - 2);
				if (needed > limit - triangles) { result.truncated = true; valid = false; break; }
				pieces << std::move(polygon);
			}
		}
		if (!valid || pieces.isEmpty()) {
			result.warnings << QCoreApplication::translate("DoomPreview", "Sector %1: floor/ceiling preview omitted because its boundary is open, intersecting, degenerate, or exceeds the preview budget.").arg(sector.id);
			continue;
		}
		for (int ceiling = 0; ceiling < 2; ++ceiling) {
			const auto key = doomPreviewMaterialKey(ceiling ? sector.ceilingTexture : sector.floorTexture, true);
			const auto size = options.textureSizes.value(key, QSize(64, 64));
			const double width = std::max(1, size.width());
			const double height = std::max(1, size.height());
			const UdmfFlatTransform& transform = ceiling ? sectorVis.ceilingTransform : sectorVis.floorTransform;
			const UdmfPlane& plane = ceiling ? sectorVis.ceilingPlane : sectorVis.floorPlane;
			for (auto piece : pieces) {
				if (ceiling) { std::reverse(piece.begin(), piece.end()); }
				DoomPreviewPolygon polygon;
				polygon.material = key;
				for (const auto& p : piece) {
					const double z = ceiling ? sectorCeilingZ(sector, p.x(), p.y()) : sectorFloorZ(sector, p.x(), p.y());
					polygon.points << LevelMapVec3 {p.x(), p.y(), z, true};
					polygon.uv << udmfFlatUv(p.x(), p.y(), width, height, transform);
				}
				polygon.normal = plane.normal(ceiling != 0);
				polygon.owner = {LevelMapSelectionKind::DoomSector, sector.id};
				polygon.target = {ceiling ? LevelMaterialKind::SectorCeiling : LevelMaterialKind::SectorFloor, sector.id};
				add(std::move(polygon));
			}
			if (ceiling) { ++result.ceilings; } else { ++result.floors; }
		}
	}
	return result;
}

} // namespace slopstudio
