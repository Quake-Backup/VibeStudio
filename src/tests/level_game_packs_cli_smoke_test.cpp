#include "core/entity_definitions.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>

#include <cstdlib>
#include <iostream>

using namespace slopstudio;

namespace {

bool expect(bool condition, const char* message, const QString& detail = {})
{
	if (!condition) {
		std::cerr << "FAIL: " << message;
		if (!detail.isEmpty()) {
			std::cerr << " (" << detail.toStdString() << ")";
		}
		std::cerr << "\n";
	}
	return condition;
}

struct CliRun {
	int exitCode = -1;
	QByteArray stdoutBytes;
	QByteArray stderrBytes;
	QJsonObject json;
};

CliRun runCli(const QString& binary, const QStringList& args)
{
	CliRun out;
	QProcess proc;
	proc.start(binary, QStringList {QStringLiteral("--cli")} + args);
	if (!proc.waitForFinished(30000)) {
		proc.kill();
		return out;
	}
	out.exitCode = proc.exitCode();
	out.stdoutBytes = proc.readAllStandardOutput();
	out.stderrBytes = proc.readAllStandardError();
	const QJsonDocument doc = QJsonDocument::fromJson(out.stdoutBytes);
	if (doc.isObject()) {
		out.json = doc.object();
	}
	return out;
}

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	if (argc < 2) {
		std::cerr << "Usage: level_game_packs_cli_smoke_test <slopstudio-binary>\n";
		return EXIT_FAILURE;
	}
	const QString binary = QString::fromLocal8Bit(argv[1]);
	QTemporaryDir temp;
	if (!temp.isValid()) {
		return EXIT_FAILURE;
	}
	const QDir dir(temp.path());
	bool ok = true;

	// 1. map packs --json
	{
		const CliRun r = runCli(binary, {QStringLiteral("map"), QStringLiteral("packs"), QStringLiteral("--json")});
		ok &= expect(r.exitCode == 0 && r.json.value(QStringLiteral("gameCount")).toInt() >= 38
				&& r.json.value(QStringLiteral("modCount")).toInt() >= 60,
			"map packs --json reports all 38+ game packs and 60+ mod packs", QString::fromUtf8(r.stderrBytes));
	}

	// 2. map packs --engine idtech1 --json and --game quake --json
	{
		const CliRun r1 = runCli(binary, {QStringLiteral("map"), QStringLiteral("packs"), QStringLiteral("--engine"), QStringLiteral("idtech1"), QStringLiteral("--json")});
		ok &= expect(r1.exitCode == 0 && r1.json.value(QStringLiteral("gameCount")).toInt() >= 8, "map packs --engine idtech1 lists 8+ games including Doom 64");

		const CliRun r2 = runCli(binary, {QStringLiteral("map"), QStringLiteral("packs"), QStringLiteral("--game"), QStringLiteral("quake"), QStringLiteral("--json")});
		ok &= expect(r2.exitCode == 0 && r2.json.value(QStringLiteral("gameCount")).toInt() == 1 && r2.json.value(QStringLiteral("modCount")).toInt() >= 12,
			"map packs --game quake lists Quake and its 12+ compatible mods (including Re-release & MG1)");

		const CliRun r3 = runCli(binary, {
			QStringLiteral("map"), QStringLiteral("pack-inspect"), QStringLiteral("quake2"),
			QStringLiteral("--mods"), QStringLiteral("mod-q2-rerelease,mod-q2-muffmode"),
			QStringLiteral("--class"), QStringLiteral("info_player_arena"), QStringLiteral("--json"),
		});
		ok &= expect(r3.exitCode == 0 && r3.json.value(QStringLiteral("className")).toString() == QStringLiteral("info_player_arena"),
			"map pack-inspect --class resolves Muff Mode info_player_arena");

		const CliRun r4 = runCli(binary, {
			QStringLiteral("map"), QStringLiteral("pack-inspect"), QStringLiteral("quake4"),
			QStringLiteral("--mods"), QStringLiteral("mod-q4-awakening"),
			QStringLiteral("--class"), QStringLiteral("monster_valkaryne"), QStringLiteral("--json"),
		});
		ok &= expect(r4.exitCode == 0 && r4.json.value(QStringLiteral("className")).toString() == QStringLiteral("monster_valkaryne"),
			"map pack-inspect --class resolves Quake 4: The Awakening monster_valkaryne");
	}

	// 3. map pack-inspect with stacked mods + class/thing queries + exports
	{
		const QString fgdOut = dir.filePath(QStringLiteral("quake_ad.fgd"));
		const QString defOut = dir.filePath(QStringLiteral("quake_ad.def"));
		const QString jsonOut = dir.filePath(QStringLiteral("quake_ad.sloppack.json"));
		const CliRun r = runCli(binary, {
			QStringLiteral("map"), QStringLiteral("pack-inspect"), QStringLiteral("quake"),
			QStringLiteral("--mods"), QStringLiteral("mod-quake-ad,mod-quake-copper"),
			QStringLiteral("--export-fgd"), fgdOut,
			QStringLiteral("--export-def"), defOut,
			QStringLiteral("--export-json"), jsonOut,
			QStringLiteral("--overwrite"), QStringLiteral("--json"),
		});
		ok &= expect(r.exitCode == 0 && QFileInfo::exists(fgdOut) && QFileInfo::exists(defOut) && QFileInfo::exists(jsonOut),
			"map pack-inspect exports FGD, DEF, and JSON", QString::fromUtf8(r.stderrBytes));
		const EntityDefinitionCatalogue parsedFgd = loadEntityDefinitions({fgdOut});
		EntityClassDefinition drole;
		ok &= expect(!parsedFgd.isEmpty() && parsedFgd.classForName(QStringLiteral("monster_drole"), &drole),
			"CLI-exported FGD loads cleanly with mod classes");

		const CliRun thingQuery = runCli(binary, {
			QStringLiteral("map"), QStringLiteral("pack-inspect"), QStringLiteral("doom2"),
			QStringLiteral("--mods"), QStringLiteral("mod-id24"),
			QStringLiteral("--thing"), QStringLiteral("3007"), QStringLiteral("--json"),
		});
		ok &= expect(thingQuery.exitCode == 0 && thingQuery.json.value(QStringLiteral("thing")).toObject().value(QStringLiteral("type")).toInt() == 3007,
			"map pack-inspect --thing resolves ID24 thing 3007");

		const CliRun classQuery = runCli(binary, {
			QStringLiteral("map"), QStringLiteral("pack-inspect"), QStringLiteral("quake3"),
			QStringLiteral("--mods"), QStringLiteral("mod-q3-defrag"),
			QStringLiteral("--class"), QStringLiteral("target_startTimer"), QStringLiteral("--json"),
		});
		ok &= expect(classQuery.exitCode == 0 && classQuery.json.value(QStringLiteral("className")).toString() == QStringLiteral("target_startTimer"),
			"map pack-inspect --class resolves DeFRaG target_startTimer");
	}

	// 4. map new with --mods + map pack-detect + entity validate --pack
	{
		const QString adMap = dir.filePath(QStringLiteral("crypt.map"));
		const CliRun created = runCli(binary, {
			QStringLiteral("map"), QStringLiteral("new"),
			QStringLiteral("--game"), QStringLiteral("quake"),
			QStringLiteral("--mods"), QStringLiteral("mod-quake-ad"),
			QStringLiteral("--preset"), QStringLiteral("room"),
			QStringLiteral("--output"), adMap, QStringLiteral("--overwrite"), QStringLiteral("--json"),
		});
		ok &= expect(created.exitCode == 0 && QFileInfo::exists(adMap), "map new creates Quake + AD map", QString::fromUtf8(created.stderrBytes));

		const CliRun detected = runCli(binary, {QStringLiteral("map"), QStringLiteral("pack-detect"), adMap, QStringLiteral("--json")});
		ok &= expect(detected.exitCode == 0 && detected.json.value(QStringLiteral("gamePackId")).toString() == QStringLiteral("quake")
				&& detected.json.value(QStringLiteral("modPackIds")).toArray().contains(QStringLiteral("mod-quake-ad")),
			"map pack-detect detects Quake + AD on newly created map", QString::fromUtf8(detected.stdoutBytes));

		const CliRun validated = runCli(binary, {
			QStringLiteral("entity"), QStringLiteral("validate"), adMap,
			QStringLiteral("--pack"), QStringLiteral("quake"),
			QStringLiteral("--mods"), QStringLiteral("mod-quake-ad"),
			QStringLiteral("--json"),
		});
		ok &= expect(validated.exitCode == 0, "entity validate --pack validates starter map cleanly", QString::fromUtf8(validated.stderrBytes));
	}

	// 5. map new --game doom-udmf + map pack-detect
	{
		const QString udmfWad = dir.filePath(QStringLiteral("udmf_test.wad"));
		const CliRun created = runCli(binary, {
			QStringLiteral("map"), QStringLiteral("new"),
			QStringLiteral("--game"), QStringLiteral("doom-udmf"),
			QStringLiteral("--preset"), QStringLiteral("room"),
			QStringLiteral("--output"), udmfWad, QStringLiteral("--overwrite"), QStringLiteral("--json"),
		});
		ok &= expect(created.exitCode == 0 && QFileInfo::exists(udmfWad), "map new creates doom-udmf WAD", QString::fromUtf8(created.stderrBytes));

		const CliRun detected = runCli(binary, {
			QStringLiteral("map"), QStringLiteral("pack-detect"), udmfWad,
			QStringLiteral("--map-name"), QStringLiteral("MAP01"), QStringLiteral("--json"),
		});
		ok &= expect(detected.exitCode == 0 && detected.json.value(QStringLiteral("gamePackId")).toString() == QStringLiteral("doom-udmf"),
			"map pack-detect detects doom-udmf WAD", QString::fromUtf8(detected.stdoutBytes));
	}

	return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
