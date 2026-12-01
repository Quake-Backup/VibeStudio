#include "core/level_map.h"
#include "core/level_viewport_overlays.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSet>
#include <QTemporaryDir>

#include <cmath>
#include <iostream>

using namespace slopstudio;

namespace {

bool expect(bool condition, const char* label, const QString& detail = {})
{
	if (!condition) {
		std::cerr << "FAIL: " << label;
		if (!detail.isEmpty()) {
			std::cerr << " (" << detail.toStdString() << ")";
		}
		std::cerr << '\n';
	}
	return condition;
}

bool near(double a, double b, double eps = 1e-4)
{
	return std::abs(a - b) <= eps;
}

LevelMapEntity makeEntity(const QString& cls, const QVector<QPair<QString, QString>>& props, LevelMapVec3 origin = {0, 0, 0, true})
{
	LevelMapEntity entity;
	entity.id = 1;
	entity.className = cls;
	entity.origin = origin;
	for (const auto& [k, v] : props) {
		entity.properties.push_back({k, v, 0});
	}
	return entity;
}

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	bool ok = true;

	// 1. Entity heading parsing: angle (0, 90, -1 up, -2 down), angles, mangle, idTech4 rotation, defaults.
	{
		const auto h90 = levelMapEntityHeading(makeEntity(QStringLiteral("info_player_start"), {{QStringLiteral("angle"), QStringLiteral("90")}}));
		ok &= expect(h90.valid && h90.explicitKey && near(h90.forward.x, 0.0) && near(h90.forward.y, 1.0) && near(h90.forward.z, 0.0),
			"angle 90 points +Y");

		const auto hUp = levelMapEntityHeading(makeEntity(QStringLiteral("func_button"), {{QStringLiteral("angle"), QStringLiteral("-1")}}));
		ok &= expect(hUp.valid && hUp.explicitKey && near(hUp.forward.z, 1.0), "angle -1 points +Z (up)");

		const auto hDown = levelMapEntityHeading(makeEntity(QStringLiteral("func_button"), {{QStringLiteral("angle"), QStringLiteral("-2")}}));
		ok &= expect(hDown.valid && hDown.explicitKey && near(hDown.forward.z, -1.0), "angle -2 points -Z (down)");

		const auto hAngles = levelMapEntityHeading(makeEntity(QStringLiteral("info_intermission"), {{QStringLiteral("angles"), QStringLiteral("45 180 0")}}));
		ok &= expect(hAngles.valid && hAngles.explicitKey && hAngles.forward.x < -0.6 && hAngles.forward.z < -0.6,
			"angles pitch 45 yaw 180 tilts downward and west");

		const auto hMangle = levelMapEntityHeading(makeEntity(QStringLiteral("light"), {{QStringLiteral("mangle"), QStringLiteral("-30 90 0")}}));
		ok &= expect(hMangle.valid && hMangle.explicitKey && hMangle.forward.y > 0.8 && hMangle.forward.z > 0.4,
			"mangle -30 90 tilts upward and north");

		const auto hRot = levelMapEntityHeading(makeEntity(QStringLiteral("monster_zombie"),
			{{QStringLiteral("rotation"), QStringLiteral("0 1 0 -1 0 0 0 0 1")}}));
		ok &= expect(hRot.valid && hRot.explicitKey && near(hRot.forward.x, 0.0) && near(hRot.forward.y, 1.0),
			"idTech4 rotation row 0 gives forward vector");

		const auto hDefault = levelMapEntityHeading(makeEntity(QStringLiteral("info_player_start"), {}));
		ok &= expect(hDefault.valid && !hDefault.explicitKey && near(hDefault.forward.x, 1.0),
			"directional spawn class defaults to +X heading");

		const auto hNone = levelMapEntityHeading(makeEntity(QStringLiteral("light"), {}));
		ok &= expect(!hNone.valid, "plain light without orientation key has no heading");
	}

	// 2. Light radius & color parsing + 3D meridian sphere segments.
	{
		const auto lDefault = levelMapEntityLightRadius(makeEntity(QStringLiteral("light"), {}));
		ok &= expect(lDefault.valid && near(lDefault.radius, 300.0) && !lDefault.color.isValid(), "light defaults to 300 units");

		const auto lExplicit = levelMapEntityLightRadius(makeEntity(QStringLiteral("light"),
			{{QStringLiteral("light"), QStringLiteral("450")}, {QStringLiteral("_color"), QStringLiteral("1 0.5 0")}}, {16, 32, 64, true}));
		ok &= expect(lExplicit.valid && near(lExplicit.radius, 450.0) && lExplicit.color.isValid() && lExplicit.color.red() == 255
			&& lExplicit.color.green() >= 127 && lExplicit.color.blue() == 0,
			"explicit light radius and fractional _color parsed");

		const auto lId4 = levelMapEntityLightRadius(makeEntity(QStringLiteral("light"),
			{{QStringLiteral("light_radius"), QStringLiteral("200 200 200")}}));
		ok &= expect(!lId4.valid, "idTech4 box light deferred to idTech4 volume renderer");

		const auto lSun = levelMapEntityLightRadius(makeEntity(QStringLiteral("light_environment"), {}));
		ok &= expect(!lSun.valid, "light_environment skipped");

		const auto segs = levelLightRadiusSphereSegments({16, 32, 64, true}, 256.0, 24);
		ok &= expect(segs.size() == 72, "3 orthogonal 24-segment rings emit 72 segments", QString::number(segs.size()));
		for (const auto& s : segs) {
			const double d = std::hypot(s[0].x - 16.0, std::hypot(s[0].y - 32.0, s[0].z - 64.0));
			ok &= expect(near(d, 256.0, 1e-3), "ring vertex sits on light sphere radius");
			break;
		}
	}

	// 3. Soft bounds overlay & outside count.
	{
		QTemporaryDir temp;
		if (!expect(temp.isValid(), "temp dir valid")) {
			return 1;
		}
		const QString mapPath = QDir(temp.path()).filePath(QStringLiteral("bounds.map"));
		QFile f(mapPath);
		const QByteArray bytes =
			"// Game: Quake\n{\n\"classname\" \"worldspawn\"\n"
			"{\n( 0 64 64 ) ( 0 0 64 ) ( 0 0 0 ) brick 0 0 0 1 1\n"
			"( 64 0 0 ) ( 64 0 64 ) ( 64 64 64 ) brick 0 0 0 1 1\n"
			"( 0 0 0 ) ( 0 0 64 ) ( 64 0 64 ) brick 0 0 0 1 1\n"
			"( 64 64 64 ) ( 0 64 64 ) ( 0 64 0 ) brick 0 0 0 1 1\n"
			"( 64 64 0 ) ( 0 64 0 ) ( 0 0 0 ) brick 0 0 0 1 1\n"
			"( 0 0 64 ) ( 0 64 64 ) ( 64 64 64 ) brick 0 0 0 1 1\n}\n}\n"
			"{\n\"classname\" \"info_player_start\"\n\"origin\" \"9000 0 0\"\n}\n";
		ok &= expect(f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size(), "write bounds fixture");
		f.close();
		LevelMapDocument doc;
		QString error;
		ok &= expect(loadLevelMap({mapPath}, &doc, &error), "load bounds fixture", error);
		const LevelSoftBoundsOverlay overlay = levelMapSoftBoundsOverlay(doc);
		ok &= expect(overlay.valid && overlay.edges.size() == 12 && overlay.outsideCount == 1,
			"soft bounds overlay emits 12 edges and detects 1 outside entity", QString::number(overlay.outsideCount));
		ok &= expect(setLevelMapSoftBounds(&doc, {LevelMapSoftBoundsMode::Disabled, {}, {}}, &error), "disable soft bounds", error);
		ok &= expect(!levelMapSoftBoundsOverlay(doc).valid, "disabled soft bounds yields invalid overlay");
	}

	// 4. Contextual entity labels.
	{
		ok &= expect(levelMapEntityViewportLabel(makeEntity(QStringLiteral("info_player_start"), {})) == QStringLiteral("info_player_start"),
			"plain entity label");
		ok &= expect(levelMapEntityViewportLabel(makeEntity(QStringLiteral("func_door"), {{QStringLiteral("targetname"), QStringLiteral("exit_gate")}}))
			== QStringLiteral("func_door (exit_gate)"), "targetname appended to label");
		ok &= expect(levelMapEntityViewportLabel(makeEntity(QStringLiteral("light"), {{QStringLiteral("light"), QStringLiteral("350")}}))
			== QStringLiteral("light (350)"), "light intensity appended to label");
	}

	// 5. Visibility precedence breakdown (Region -> Layers/Groups -> Filters -> Manual Hide).
	{
		const QSet<QString> reg {QStringLiteral("brush:0"), QStringLiteral("brush:1")};
		const QSet<QString> lay {QStringLiteral("brush:1"), QStringLiteral("brush:2")};
		const QSet<QString> flt {QStringLiteral("brush:2"), QStringLiteral("entity:1"), QStringLiteral("entity:2")};
		const QSet<QString> man {QStringLiteral("entity:2"), QStringLiteral("entity:3")};
		const LevelVisibilityBreakdown b = levelMapVisibilityBreakdown(reg, lay, flt, man);
		ok &= expect(b.regionHidden == 2 && b.layerGroupHidden == 1 && b.filterHidden == 2 && b.manualHidden == 1 && b.totalHidden == 6,
			"visibility precedence deduplicates in exact Region -> Layers -> Filters -> Manual order", b.summaryText());
		ok &= expect(b.summaryText().contains(QStringLiteral("6")), "summary text mentions total hidden count", b.summaryText());
	}

	return ok ? 0 : 1;
}
