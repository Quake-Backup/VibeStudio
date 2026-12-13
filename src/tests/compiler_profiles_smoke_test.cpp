#include "core/compiler_profiles.h"
#include "core/compiler_runner.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtEndian>

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <thread>

namespace {

int fail(const char* message)
{
	std::cerr << message << "\n";
	return EXIT_FAILURE;
}

bool touchFile(const QString& path)
{
	QFile file(path);
	if (!file.open(QIODevice::WriteOnly)) {
		return false;
	}
	file.write("fixture");
	return true;
}

bool writeTextFile(const QString& path, const QByteArray& text)
{
	QFile file(path);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		return false;
	}
	file.write(text);
	return true;
}

bool writeMinimalQuakeBsp(const QString& path)
{
	QByteArray bytes(4 + 15 * 8, '\0');
	qToLittleEndian<qint32>(29, reinterpret_cast<uchar*>(bytes.data()));
	return writeTextFile(path, bytes);
}

// IBSP v46: a 4-byte ident, a 4-byte version and 18 directory entries of 8 bytes
// (external/compilers/slopmap3/tools/quake3/q3map2/q3map2.h, dheader_t).
bool writeMinimalQuake3Bsp(const QString& path)
{
	QByteArray bytes(8 + 18 * 8, '\0');
	bytes.replace(0, 4, "IBSP");
	qToLittleEndian<qint32>(46, reinterpret_cast<uchar*>(bytes.data()) + 4);
	return writeTextFile(path, bytes);
}

bool backdateFile(const QString& path, int secondsAgo)
{
	QFile file(path);
	if (!file.open(QIODevice::ReadWrite)) {
		return false;
	}
	return file.setFileTime(QDateTime::currentDateTimeUtc().addSecs(-secondsAgo), QFileDevice::FileModificationTime);
}

QString siblingPath(const QString& path, const QString& suffix)
{
	const QFileInfo info(path);
	return info.absolutePath() + QStringLiteral("/") + info.completeBaseName() + suffix;
}

QString fakeOutputPath(const QStringList& appArgs)
{
	const int outputFlagIndex = appArgs.indexOf(QStringLiteral("-o"));
	if (outputFlagIndex >= 0 && outputFlagIndex + 1 < appArgs.size()) {
		return appArgs.at(outputFlagIndex + 1);
	}
	const QString last = appArgs.last();
	if (last.startsWith(QStringLiteral("--"))) {
		return {};
	}
	return last;
}

// What a real FTEQCC printed, all of it on stderr: a Linux build of 2026-10-05
// (fte-team/fteqw, engine/qclib) run through WSL by a Windows .cmd wrapper on
// 2026-11-26, compiling a fixture progs.src ("../build/progs.dat", defs.qc,
// main.qc). The failing main.qc assigned to an unknown name; the fixed one kept
// an unused local, and its defs.qc was not Quake's system defs. Pinned so the
// FTEQCC patterns keep reading these exact lines.
const char* const kRealFteqccFailure =
	"FTEQCC: Oct  5 2026\n"
	"Source file: progs.src\n"
	"outputfile: ../build/progs.dat\n"
	"compiling defs.qc\n"
	"compiling main.qc\n"
	"in function main (line 9),\n"
	"main.qc:11: error: Unknown value \"missing_value\".\n"
	"\n"
	"************ ERROR ************\n"
	"compilation errors\n";
const char* const kRealFteqccWarnings =
	"FTEQCC: Oct  5 2026\n"
	"Source file: progs.src\n"
	"outputfile: ../build/progs.dat\n"
	"compiling defs.qc\n"
	"compiling main.qc\n"
	"in function main (line 9),\n"
	":: warning Q208: system defs not recognised from quake nor clones, probably buggy (sys)defs.qc\n"
	"in function helper (line 3),\n"
	"main.qc:4: warning Q302: float unused  no references.\n"
	"Writing ../build/progs.dat\n"
	"Compile finished: ../build/progs.dat (id format)\n"
	"Done. 2 warnings\n";

// Stands in for a QuakeC compiler: like FTEQCC run with no source argument it reads progs.src in
// its working folder (or the file after -srcfile), writes the progs file the source names first, or
// the -o file, and reports in FTEQCC's two location styles and MSVC's
// (engine/qclib/qcc_pr_lex.c, QCC_PR_PrintWarning).
int runFakeQuakeC(const QStringList& appArgs)
{
	const int sourceFlag = appArgs.indexOf(QStringLiteral("-srcfile"));
	const QString source = sourceFlag >= 0 && sourceFlag + 1 < appArgs.size() ? appArgs.at(sourceFlag + 1) : QStringLiteral("progs.src");
	QFile file(source);
	if (!file.open(QIODevice::ReadOnly)) {
		std::cout << "************ ERROR ************\nCouldn't open file " << source.toStdString() << "\n" << std::flush;
		return 1;
	}
	// The first word after // comments, as FTEQCC reads a classic progs.src.
	QString withoutComments = QString::fromUtf8(file.readAll());
	withoutComments.remove(QRegularExpression(QStringLiteral("//[^\\n]*")));
	const QString output = withoutComments.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts).value(0);
	const int outputFlag = appArgs.indexOf(QStringLiteral("-o"));
	const QString destination = outputFlag >= 0 && outputFlag + 1 < appArgs.size() ? appArgs.at(outputFlag + 1)
		: QDir::cleanPath(QFileInfo(source).absoluteDir().filePath(output));
	std::cout << "Source file: " << source.toStdString() << "\n";
	if (appArgs.contains(QStringLiteral("--fake-qcc-real"))) {
		// What a real FTEQCC printed for a fixture with an unknown name (see kRealFteqccFailure).
		std::cerr << kRealFteqccFailure << std::flush;
		return 1;
	}
	if (appArgs.contains(QStringLiteral("--fake-qcc-errors"))) {
		std::cout << "defs.qc:12: error: Unknown value \"foo\".\n";
		std::cout << "progs/w.qc(40) : warning F307: type mismatch for =\n";
		std::cout << "g_main.c(123,9): error C2065: 'x': undeclared identifier\n";
		std::cout << "************ ERROR ************\ncompilation errors\n" << std::flush;
		return 1;
	}
	writeTextFile(destination, QByteArray("\x06\x00\x00\x00progs", 9));
	std::cout << "Compile Complete\n\nDone. 0 warnings\n" << std::flush;
	return EXIT_SUCCESS;
}

int runFakeCompiler(const QStringList& appArgs)
{
	if (appArgs.contains(QStringLiteral("--fake-qcc"))) {
		return runFakeQuakeC(appArgs);
	}
	if (appArgs.contains(QStringLiteral("--fake-q3-leak"))) {
		// q3map2 removes "<source>.lin" at startup, LeakFile() rewrites it when the map leaks, and the
		// process still exits 0. The output carries a "******* leaked *******" banner and an
		// "Entity <n>, Brush <m>: Entity leaked" line with no classname and no coordinates
		// (external/compilers/slopmap3/tools/quake3/q3map2/bsp.cpp, leakfile.cpp and
		// tools/quake3/common/inout.cpp).
		QString sourcePath;
		for (const QString& argument : appArgs) {
			if (argument.endsWith(QStringLiteral(".map"), Qt::CaseInsensitive)) {
				sourcePath = argument;
			}
		}
		writeTextFile(siblingPath(sourcePath, QStringLiteral(".lin")), QByteArray("0 0 0\n"));
		writeMinimalQuake3Bsp(siblingPath(sourcePath, QStringLiteral(".bsp")));
		std::cout << "**********************\n";
		std::cout << "******* leaked *******\n";
		std::cout << "**********************\n";
		std::cout << "Entity 3, Brush 0: Entity leaked\n" << std::flush;
		return EXIT_SUCCESS;
	}

	const QString outputPath = fakeOutputPath(appArgs);
	if (!outputPath.isEmpty()) {
		if (appArgs.contains(QStringLiteral("--fake-empty-output"))) {
			writeTextFile(outputPath, QByteArray());
		} else if (outputPath.endsWith(QStringLiteral(".bsp"), Qt::CaseInsensitive)) {
			writeMinimalQuakeBsp(outputPath);
		} else {
			touchFile(outputPath);
		}
	}
	if (appArgs.contains(QStringLiteral("--print-temp"))) {
		std::cout << "TMP=" << qgetenv("TMP").constData() << "\n";
		std::cout << "TMPDIR=" << qgetenv("TMPDIR").constData() << "\n";
	}

	if (appArgs.contains(QStringLiteral("--fake-stream"))) {
		std::cout << "STREAM-LINE-1\n" << std::flush;
		std::this_thread::sleep_for(std::chrono::milliseconds(1500));
		std::cout << "STREAM-LINE-2\n" << std::flush;
		return EXIT_SUCCESS;
	}

	if (appArgs.contains(QStringLiteral("--fake-fatal"))) {
		// ericw-tools common/log.cc and q3map2 tools/quake3/common/inout.cpp both print a banner
		// line followed by the real message.
		std::cout << "************ ERROR ************\r\n";
		std::cout << "Failed to open maps/missing.map: No such file\r\n" << std::flush;
		return 1;
	}

	if (appArgs.contains(QStringLiteral("--fake-leak"))) {
		const QString leakPath = QFileInfo(outputPath).absolutePath() + QStringLiteral("/") + QFileInfo(outputPath).completeBaseName() + QStringLiteral(".pts");
		writeTextFile(leakPath, QByteArray("0 0 0\n"));
		std::cout << "WARNING: Reached occupant \"info_player_start\" at (32 64 -16), no filling performed.\n";
		std::cout << "Leak file written to " << leakPath.toLocal8Bit().constData() << "\n" << std::flush;
		return EXIT_SUCCESS;
	}

	if (appArgs.contains(QStringLiteral("--fake-leaktest"))) {
		// With -leaktest qbsp writes the leak files first and then aborts with exit code 1 on purpose
		// (external/compilers/slopmap2/src/qbsp/outside.cc).
		writeTextFile(siblingPath(outputPath, QStringLiteral(".pts")), QByteArray("0 0 0\n"));
		std::cout << "WARNING: Reached occupant \"info_player_start\" at (32 64 -16), no filling performed.\n";
		std::cout << "Aborting because -leaktest was used.\n" << std::flush;
		return 1;
	}

	if (appArgs.contains(QStringLiteral("--fake-ericw-diagnostics"))) {
		std::cout << "---- light / ericw-tools v2.0.0-alpha ----\n";
		std::cout << "WARNING: maps/start.final.map[line 12]: brush bounds out of range\n";
		std::cout << "WARNING: 34: microbrush\n";
		std::cout << "0 errors, 0 warnings\n";
		std::cout << "Error count: 0\n";
		std::cout << "no warnings were produced\n";
		std::cout << "Aborting because -leaktest was used is not what happened here\n" << std::flush;
		std::cerr << "WARNING: stderr side warning\n" << std::flush;
		return EXIT_SUCCESS;
	}

	if (appArgs.contains(QStringLiteral("--fake-colored"))) {
		// ericw-tools 2 colours its console output with ANSI escape sequences.
		std::cout << "\x1b[0m\x1b[33mimg::ConvertTextures: WARNING: invalid size data for brick_wall\x1b[0m\n";
		std::cout << "\x1b[33mWARNING: 34: microbrush\x1b[0m\n";
		std::cout << "\x1b]0;qbsp\x07Processing hull 0...\n" << std::flush;
		return EXIT_SUCCESS;
	}

	if (appArgs.contains(QStringLiteral("--fake-read-stdin"))) {
		// Stands in for a tool that waits on its input ("press a key to continue"): it only ends
		// once its input reaches end-of-file.
		char byte = 0;
		while (std::cin.get(byte)) {
		}
		std::cout << "STDIN-CLOSED\n" << std::flush;
		return EXIT_SUCCESS;
	}

	if (appArgs.contains(QStringLiteral("--fake-ordinary-output"))) {
		// What every healthy SlopMap2 run prints: qbsp's lump table
		// (external/compilers/slopmap2/src/common/bspfile.cc, PrintLumpSize), and light's face counts
		// and palette notice (src/light/trace_embree.cc, src/common/imglib.cc).
		std::cout << "     12 clipnodes            96\n";
		std::cout << "     40 marksurfaces         80\n";
		std::cout << "\t3 shadow-casting skip faces\n";
		std::cout << "INFO: using built-in palette.\n" << std::flush;
		return EXIT_SUCCESS;
	}

	if (appArgs.contains(QStringLiteral("--fake-progress"))) {
		// SlopMap2 redraws its progress with a carriage return and no line feed
		// (external/compilers/slopmap2/src/common/log.cc, logging::percent), so a message printed
		// mid-phase arrives behind every snapshot drawn before it.
		std::cout << "[  0%]  ...\r[ 10%]  est: 00:00:03\r[.   ]\rWARNING: 34: microbrush\n";
		std::cout << "[ 50%]  est: 00:00:01\r[100%] time elapsed: 00:00:01\n" << std::flush;
		if (appArgs.contains(QStringLiteral("--fake-progress-fatal"))) {
			std::cout << "[ 42%]  est: 00:00:03\r************ ERROR ************\n";
			std::cout << "Failed to open maps/missing.map: No such file\n" << std::flush;
			return 1;
		}
		return EXIT_SUCCESS;
	}

	if (appArgs.contains(QStringLiteral("--fake-issue-diagnostic"))) {
		// A real warning that the upstream issue catalogue has context for (#192, custom palettes).
		std::cout << "WARNING: unable to load palette from gfx/palette.lmp\n" << std::flush;
		return EXIT_SUCCESS;
	}

	if (appArgs.contains(QStringLiteral("--fake-path-diagnostics"))) {
		// A dotted folder, a .cpp file and a dotted texture folder: each holds a shorter listed
		// extension (.c, .c, .wal) before the real one.
		std::cout << "WARNING: C:/Users/john.clark/maps/e1m1.map:120: brush with duplicate planes\n";
		std::cout << "common/mathlib.cpp:44: warning: unused variable\n";
		std::cout << "WARNING: unable to find texture textures/base.wall/metal.tga\n" << std::flush;
		return EXIT_SUCCESS;
	}

	if (appArgs.contains(QStringLiteral("--fake-quiet"))) {
		return EXIT_SUCCESS;
	}

	std::cout << "\"maps/start.final.map\":7: warning: fake compiler warning\n";
	return EXIT_SUCCESS;
}

bool hasProfile(const QString& id)
{
	return slopstudio::compilerProfileIds().contains(id);
}

bool joinContains(const QStringList& values, const QString& text)
{
	return values.join('\n').contains(text, Qt::CaseInsensitive);
}

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	const QStringList appArgs = QCoreApplication::arguments();
	if (appArgs.contains(QStringLiteral("--fake-compiler"))) {
		return runFakeCompiler(appArgs);
	}

	const QVector<slopstudio::CompilerProfileDescriptor> profiles = slopstudio::compilerProfileDescriptors();
	if (profiles.size() < 15) {
		return fail("Expected SlopMap2, helper, Doom node-builder, and SlopMap3 stage profiles.");
	}
	for (const QString& id : {QStringLiteral("slopmap2-bsp"), QStringLiteral("slopmap2-vis"), QStringLiteral("slopmap2-light"),
			QStringLiteral("zdbsp-nodes"), QStringLiteral("zokumbsp-nodes"), QStringLiteral("slopmap3-probe"), QStringLiteral("slopmap3-bsp")}) {
		if (!hasProfile(id)) {
			return fail("Expected existing compiler profile ids to stay stable.");
		}
	}
	for (const QString& id : {QStringLiteral("slopmap3-vis"), QStringLiteral("slopmap3-light"), QStringLiteral("slopmap3-convert"),
			QStringLiteral("slopmap3-pk3"), QStringLiteral("slopmap2-bspinfo"), QStringLiteral("slopmap2-bsputil-check"),
			QStringLiteral("slopmap2-bsputil-extract-entities"), QStringLiteral("slopmap2-bsputil-extract-textures")}) {
		if (!hasProfile(id)) {
			return fail("Expected new stage and helper profiles.");
		}
	}

	slopstudio::CompilerArgumentPreset wadPathPreset;
	if (!slopstudio::compilerArgumentPresetForId(QStringLiteral("slopmap2-bsp"), QStringLiteral("wadpath"), &wadPathPreset)
		|| !wadPathPreset.requiresValue
		|| wadPathPreset.arguments != QStringList{QStringLiteral("-wadpath")}) {
		return fail("Expected a qbsp -wadpath preset that asks for a value.");
	}
	slopstudio::CompilerArgumentPreset litPreset;
	if (!slopstudio::compilerArgumentPresetForId(QStringLiteral("slopmap2-light"), QStringLiteral("lit"), &litPreset)
		|| litPreset.requiresValue
		|| litPreset.arguments != QStringList{QStringLiteral("-lit")}) {
		return fail("Expected a value-free light -lit preset.");
	}
	slopstudio::CompilerArgumentPreset sm2RelightPreset;
	if (!slopstudio::compilerArgumentPresetForId(QStringLiteral("slopmap2-light"), QStringLiteral("relight"), &sm2RelightPreset)
		|| sm2RelightPreset.requiresValue
		|| sm2RelightPreset.arguments != QStringList{QStringLiteral("-relight")}) {
		return fail("Expected a value-free slopmap2-light -relight preset.");
	}
	slopstudio::CompilerArgumentPreset sm2RelightEntsPreset;
	if (!slopstudio::compilerArgumentPresetForId(QStringLiteral("slopmap2-light"), QStringLiteral("relight-entities"), &sm2RelightEntsPreset)
		|| sm2RelightEntsPreset.requiresValue
		|| sm2RelightEntsPreset.arguments != QStringList{QStringLiteral("-relight_entities")}) {
		return fail("Expected a value-free slopmap2-light -relight_entities preset.");
	}
	slopstudio::CompilerArgumentPreset sm2OnlyEntsPreset;
	if (!slopstudio::compilerArgumentPresetForId(QStringLiteral("slopmap2-light"), QStringLiteral("relight-onlyents"), &sm2OnlyEntsPreset)
		|| sm2OnlyEntsPreset.requiresValue
		|| sm2OnlyEntsPreset.arguments != QStringList{QStringLiteral("-relight"), QStringLiteral("-onlyents")}) {
		return fail("Expected a value-free slopmap2-light -relight -onlyents preset.");
	}
	for (const QString& id : {QStringLiteral("relight-compress"), QStringLiteral("relight-indirect"), QStringLiteral("relight-color-pipeline"),
		QStringLiteral("relight-atmosphere"), QStringLiteral("relight-materials"), QStringLiteral("relight-probes")}) {
		slopstudio::CompilerArgumentPreset p;
		if (!slopstudio::compilerArgumentPresetForId(QStringLiteral("slopmap2-light"), id, &p) || p.requiresValue) {
			return fail("Expected value-free slopmap2-light optional relight preset.");
		}
		if (!slopstudio::compilerArgumentPresetForId(QStringLiteral("slopmap3-light"), id, &p) || p.requiresValue) {
			return fail("Expected value-free slopmap3-light optional relight preset.");
		}
	}
	slopstudio::CompilerArgumentPreset relightConfigPreset;
	if (!slopstudio::compilerArgumentPresetForId(QStringLiteral("slopmap2-light"), QStringLiteral("relight-config"), &relightConfigPreset)
		|| !relightConfigPreset.requiresValue
		|| relightConfigPreset.arguments != QStringList{QStringLiteral("-relight_config")}) {
		return fail("Expected value-taking slopmap2-light -relight_config preset.");
	}
	if (!slopstudio::compilerArgumentPresetForId(QStringLiteral("slopmap3-light"), QStringLiteral("relight-config"), &relightConfigPreset)
		|| !relightConfigPreset.requiresValue
		|| relightConfigPreset.arguments != QStringList{QStringLiteral("-relight_config")}) {
		return fail("Expected value-taking slopmap3-light -relight_config preset.");
	}
	slopstudio::CompilerArgumentPreset sm3RelightPreset;
	if (!slopstudio::compilerArgumentPresetForId(QStringLiteral("slopmap3-light"), QStringLiteral("relight"), &sm3RelightPreset)
		|| sm3RelightPreset.requiresValue
		|| sm3RelightPreset.arguments != QStringList{QStringLiteral("-relight")}) {
		return fail("Expected a value-free slopmap3-light -relight preset.");
	}
	slopstudio::CompilerArgumentPreset sm3RelightEntsPreset;
	if (!slopstudio::compilerArgumentPresetForId(QStringLiteral("slopmap3-light"), QStringLiteral("relight-entities"), &sm3RelightEntsPreset)
		|| sm3RelightEntsPreset.requiresValue
		|| sm3RelightEntsPreset.arguments != QStringList{QStringLiteral("-relight_entities")}) {
		return fail("Expected a value-free slopmap3-light -relight_entities preset.");
	}
	slopstudio::CompilerArgumentPreset sm3OnlyEntsPreset;
	if (!slopstudio::compilerArgumentPresetForId(QStringLiteral("slopmap3-light"), QStringLiteral("relight-onlyents"), &sm3OnlyEntsPreset)
		|| sm3OnlyEntsPreset.requiresValue
		|| sm3OnlyEntsPreset.arguments != QStringList{QStringLiteral("-relight"), QStringLiteral("-onlyents")}) {
		return fail("Expected a value-free slopmap3-light -relight -onlyents preset.");
	}
	slopstudio::CompilerArgumentPreset sm3HdrPreset;
	if (!slopstudio::compilerArgumentPresetForId(QStringLiteral("slopmap3-light"), QStringLiteral("hdr"), &sm3HdrPreset)
		|| sm3HdrPreset.requiresValue
		|| sm3HdrPreset.arguments != QStringList{QStringLiteral("-hdr")}) {
		return fail("Expected a value-free slopmap3-light -hdr preset.");
	}
	QStringList qbspPresetArguments;
	for (const slopstudio::CompilerArgumentPreset& preset : slopstudio::compilerArgumentPresetsForProfile(QStringLiteral("slopmap2-bsp"))) {
		qbspPresetArguments += preset.arguments;
	}
	for (const QString& expected : {QStringLiteral("-bsp2"), QStringLiteral("-hlbsp"), QStringLiteral("-qbism"), QStringLiteral("-hexen2"), QStringLiteral("-notex"), QStringLiteral("-leaktest")}) {
		if (!qbspPresetArguments.contains(expected)) {
			return fail("Expected the documented SlopMap2 bsp target presets.");
		}
	}
	QStringList slopmap3PresetArguments;
	for (const slopstudio::CompilerArgumentPreset& preset : slopstudio::compilerArgumentPresetsForProfile(QStringLiteral("slopmap3-bsp"))) {
		slopmap3PresetArguments += preset.arguments;
	}
	for (const QString& expected : {QStringLiteral("-meta"), QStringLiteral("-fast"), QStringLiteral("-fs_basepath"), QStringLiteral("-fs_game"), QStringLiteral("-threads"), QStringLiteral("-v")}) {
		if (!slopmap3PresetArguments.contains(expected)) {
			return fail("Expected the documented SlopMap3 presets.");
		}
	}

	QTemporaryDir tempDir;
	if (!tempDir.isValid()) {
		return fail("Expected temporary workspace.");
	}
	QDir root(tempDir.path());
	if (!root.mkpath(QStringLiteral("external/compilers/slopmap2/build/src/qbsp")) || !root.mkpath(QStringLiteral("maps"))) {
		return fail("Expected fake workspace directories.");
	}

#if defined(Q_OS_WIN)
	const QString qbspName = QStringLiteral("slopmap2-bsp.exe");
#else
	const QString qbspName = QStringLiteral("slopmap2-bsp");
#endif
	if (!touchFile(root.filePath(QStringLiteral("external/compilers/slopmap2/build/src/qbsp/%1").arg(qbspName)))) {
		return fail("Expected fake qbsp executable.");
	}
	const QString mapPath = root.filePath(QStringLiteral("maps/start.final.map"));
	if (!writeTextFile(mapPath, R"MAP(
{
"classname" "worldspawn"
"wad" "C:\Users\Mapper\quake\id1\gfx.wad"
}
{
"classname" "misc_external_map"
"_external_map" "..\prefabs\room.map"
}
)MAP")) {
		return fail("Expected fake map file.");
	}

	slopstudio::CompilerCommandRequest request;
	request.profileId = QStringLiteral("slopmap2-bsp");
	request.inputPath = mapPath;
	request.workspaceRootPath = tempDir.path();
	const slopstudio::CompilerCommandPlan plan = slopstudio::buildCompilerCommandPlan(request);
	if (!plan.profileFound || !plan.toolFound) {
		return fail("Expected profile and tool to resolve.");
	}
	if (!plan.isRunnable()) {
		return fail("Expected fake qbsp plan to be runnable.");
	}
	if (!plan.expectedOutputPath.endsWith(QStringLiteral("start.final.bsp"))) {
		return fail("Expected qbsp default output path to preserve dotted filename stem.");
	}
	if (!plan.commandLine.contains(QStringLiteral("start.final.map"))) {
		return fail("Expected command line to include map input.");
	}
	if (!joinContains(plan.relatedOutputPaths, QStringLiteral("start.final.pts"))
		|| !joinContains(plan.relatedOutputPaths, QStringLiteral("start.final.prt"))) {
		return fail("Expected qbsp leak point and portal files among the related outputs.");
	}
	if (plan.knownIssueNotes.isEmpty()) {
		return fail("Expected informational SlopMap2 known-issue notes in the command plan.");
	}
	if (joinContains(plan.warnings, QStringLiteral("high-value upstream issues are tracked"))) {
		return fail("Expected the known-issue tracking summary to stay informational instead of warning.");
	}
	if (plan.preflightWarnings.isEmpty() || !joinContains(plan.preflightWarnings, QStringLiteral("#194"))) {
		return fail("Expected Quake map preflight warnings in command plan.");
	}
	const slopstudio::CompilerCommandManifest manifest = slopstudio::compilerCommandManifestFromPlan(plan);
	if (manifest.taskLog.isEmpty() || manifest.expectedOutputPaths.isEmpty() || manifest.optionalOutputPaths.isEmpty()) {
		return fail("Expected manifest task log, output paths, and optional outputs.");
	}
	if (manifest.knownIssueNotes.isEmpty() || manifest.preflightWarnings.isEmpty()) {
		return fail("Expected manifest to carry known-issue notes and preflight warnings.");
	}
	if (!slopstudio::compilerCommandManifestJson(manifest).contains(QStringLiteral("taskLog"))
		|| !slopstudio::compilerCommandManifestJson(manifest).contains(QStringLiteral("optionalOutputPaths"))) {
		return fail("Expected manifest JSON task log and optional outputs.");
	}
	const QString manifestPath = root.filePath(QStringLiteral("build/qbsp-manifest.json"));
	QString saveError;
	if (!slopstudio::saveCompilerCommandManifest(manifest, manifestPath, &saveError) || !QFile::exists(manifestPath)) {
		return fail("Expected manifest save to create a JSON file.");
	}
	slopstudio::CompilerCommandManifest loadedManifest;
	if (!slopstudio::loadCompilerCommandManifest(manifestPath, &loadedManifest, &saveError)
		|| loadedManifest.profileId != manifest.profileId
		|| loadedManifest.optionalOutputPaths != manifest.optionalOutputPaths
		|| loadedManifest.knownIssueNotes != manifest.knownIssueNotes) {
		return fail("Expected manifest load to round-trip profile id, optional outputs, and notes.");
	}

	slopstudio::CompilerRunRequest dryPreflightRequest;
	dryPreflightRequest.command = request;
	dryPreflightRequest.dryRun = true;
	QVector<slopstudio::CompilerTaskLogEntry> dryPreflightLog;
	slopstudio::CompilerRunCallbacks dryPreflightCallbacks;
	dryPreflightCallbacks.logEntry = [&dryPreflightLog](const slopstudio::CompilerTaskLogEntry& entry) {
		dryPreflightLog.push_back(entry);
	};
	const slopstudio::CompilerRunResult dryPreflightResult = slopstudio::runCompilerCommand(dryPreflightRequest, dryPreflightCallbacks);
	bool sawKnownIssueNote = false;
	bool sawCategorizedPreflightWarning = false;
	for (const slopstudio::CompilerTaskLogEntry& entry : dryPreflightLog) {
		sawKnownIssueNote = sawKnownIssueNote || (entry.level == QStringLiteral("info") && entry.message.contains(QStringLiteral("Known issue note")));
		sawCategorizedPreflightWarning = sawCategorizedPreflightWarning || entry.message.contains(QStringLiteral("Preflight warning"));
	}
	if (dryPreflightResult.state != slopstudio::OperationState::Warning || !sawKnownIssueNote || !sawCategorizedPreflightWarning) {
		return fail("Expected categorized SlopMap2 findings to surface before a dry-run process launch.");
	}

	slopstudio::CompilerRunRequest runRequest;
	runRequest.command = request;
	runRequest.command.outputPath = root.filePath(QStringLiteral("maps/start-run.bsp"));
	runRequest.command.extraArguments = {QStringLiteral("--fake-compiler"), QStringLiteral("--print-temp")};
	runRequest.command.executableOverrides.push_back({QStringLiteral("slopmap2-bsp"), QCoreApplication::applicationFilePath()});
	runRequest.manifestPath = root.filePath(QStringLiteral("build/qbsp-run-manifest.json"));
	runRequest.registerOutputs = true;
	const slopstudio::CompilerRunResult runResult = slopstudio::runCompilerCommand(runRequest);
	if (runResult.state != slopstudio::OperationState::Warning || !runResult.started) {
		return fail("Expected fake compiler run to complete with parsed warning.");
	}
	if (runResult.stdoutText.isEmpty() || runResult.diagnostics.isEmpty()) {
		return fail("Expected compiler stdout and parsed diagnostics.");
	}
	if (!runResult.stdoutText.contains(QStringLiteral("slopstudio-compiler-"))) {
		return fail("Expected runner to provide an isolated compiler temp directory.");
	}
	if (!runResult.diagnostics.first().filePath.endsWith(QStringLiteral("start.final.map"))
		|| runResult.diagnostics.first().line != 7
		|| runResult.diagnostics.first().channel != QStringLiteral("stdout")) {
		return fail("Expected diagnostics to preserve dotted filenames, line numbers, and channel.");
	}
	if (runResult.registeredOutputPaths.isEmpty() || !QFile::exists(runRequest.command.outputPath)) {
		return fail("Expected compiler output registration.");
	}
	if (!QFile::exists(runRequest.manifestPath)) {
		return fail("Expected compiler run manifest save.");
	}

	slopstudio::CompilerRunRequest badArtifactRequest = runRequest;
	badArtifactRequest.command.outputPath = root.filePath(QStringLiteral("maps/start-empty.bsp"));
	badArtifactRequest.command.extraArguments = {QStringLiteral("--fake-compiler"), QStringLiteral("--fake-empty-output")};
	badArtifactRequest.manifestPath.clear();
	const slopstudio::CompilerRunResult badArtifactResult = slopstudio::runCompilerCommand(badArtifactRequest);
	if (badArtifactResult.state != slopstudio::OperationState::Failed || !joinContains(badArtifactResult.manifest.errors, QStringLiteral("artifact validation"))) {
		return fail("Expected post-run artifact validation to fail empty BSP outputs after a successful process exit.");
	}

	slopstudio::CompilerRunRequest invalidWorkingDirRequest = runRequest;
	invalidWorkingDirRequest.command.workingDirectory = root.filePath(QStringLiteral("missing-workdir"));
	invalidWorkingDirRequest.manifestPath.clear();
	const slopstudio::CompilerRunResult invalidWorkingDirResult = slopstudio::runCompilerCommand(invalidWorkingDirRequest);
	if (invalidWorkingDirResult.started || invalidWorkingDirResult.state != slopstudio::OperationState::Failed) {
		return fail("Expected missing working directory to stop the process before launch.");
	}
	if (invalidWorkingDirResult.manifest.errors.isEmpty() || !invalidWorkingDirResult.manifest.errors.last().contains(QStringLiteral("working directory"))) {
		return fail("Expected missing working directory error to be surfaced.");
	}

	// qbsp writes "<bsp>.pts" on a leak and still exits 0 (ericw-tools qbsp/outside.cc).
	slopstudio::CompilerRunRequest leakRequest = runRequest;
	leakRequest.command.outputPath = root.filePath(QStringLiteral("maps/leaky.bsp"));
	leakRequest.command.extraArguments = {QStringLiteral("--fake-compiler"), QStringLiteral("--fake-leak")};
	leakRequest.manifestPath.clear();
	const slopstudio::CompilerRunResult leakResult = slopstudio::runCompilerCommand(leakRequest);
	if (!leakResult.leakDetected || leakResult.exitCode != 0) {
		return fail("Expected a leak to be detected after a zero-exit qbsp run.");
	}
	if (leakResult.leakOccupantClassname != QStringLiteral("info_player_start") || leakResult.leakPointText != QStringLiteral("32 64 -16")) {
		return fail("Expected the leaked occupant classname and coordinates.");
	}
	if (!joinContains(leakResult.manifest.warnings, QStringLiteral("LEAK"))
		|| !joinContains(leakResult.manifest.warnings, QStringLiteral("info_player_start"))) {
		return fail("Expected a prominent leak warning naming the occupant.");
	}
	if (!joinContains(leakResult.registeredOutputPaths, QStringLiteral("leaky.pts"))) {
		return fail("Expected the leak point file to be registered as a produced artifact.");
	}

	// "-leaktest" makes qbsp write the leak files and then exit 1 on purpose; the one run the user
	// asked to fail on a leak must still be the run that explains the leak.
	slopstudio::CompilerRunRequest leakTestRequest = runRequest;
	leakTestRequest.command.outputPath = root.filePath(QStringLiteral("maps/leaktest.bsp"));
	leakTestRequest.command.extraArguments = {QStringLiteral("--fake-compiler"), QStringLiteral("--fake-leaktest"), QStringLiteral("-leaktest")};
	leakTestRequest.manifestPath.clear();
	const slopstudio::CompilerRunResult leakTestResult = slopstudio::runCompilerCommand(leakTestRequest);
	if (leakTestResult.state != slopstudio::OperationState::Failed || leakTestResult.exitCode == 0) {
		return fail("Expected the -leaktest abort to stay a failed run.");
	}
	if (!leakTestResult.leakDetected || !leakTestResult.leakPointFilePath.endsWith(QStringLiteral("leaktest.pts"))) {
		return fail("Expected a leak to be diagnosed even when the compile aborts with a non-zero exit code.");
	}
	if (!joinContains(leakTestResult.manifest.warnings, QStringLiteral("is not sealed"))
		|| !joinContains(leakTestResult.manifest.warnings, QStringLiteral("info_player_start"))
		|| !joinContains(leakTestResult.manifest.warnings, QStringLiteral("-leaktest"))) {
		return fail("Expected the -leaktest exit code to be explained beside the leak warning.");
	}

	// qbsp only deletes a stale .pts when neither -onlyents nor -convert is used
	// (external/compilers/slopmap2/src/qbsp/qbsp.cc), so a leftover file is not evidence of a leak.
	slopstudio::CompilerRunRequest staleLeakRequest = runRequest;
	staleLeakRequest.command.outputPath = root.filePath(QStringLiteral("maps/onlyents.bsp"));
	staleLeakRequest.command.extraArguments = {QStringLiteral("--fake-compiler"), QStringLiteral("--fake-quiet"), QStringLiteral("-onlyents")};
	staleLeakRequest.manifestPath.clear();
	const QString stalePointsPath = root.filePath(QStringLiteral("maps/onlyents.pts"));
	if (!writeTextFile(stalePointsPath, QByteArray("0 0 0\n")) || !backdateFile(stalePointsPath, 3600)) {
		return fail("Expected a stale leak point fixture.");
	}
	const slopstudio::CompilerRunResult staleLeakResult = slopstudio::runCompilerCommand(staleLeakRequest);
	if (staleLeakResult.state == slopstudio::OperationState::Failed) {
		return fail("Expected an entity-only recompile beside a stale leak point file to succeed.");
	}
	if (staleLeakResult.leakDetected || joinContains(staleLeakResult.manifest.warnings, QStringLiteral("is not sealed"))) {
		return fail("Expected a leak point file that predates the run not to be reported as a fresh leak.");
	}
	bool sawStaleLeakNote = false;
	for (const slopstudio::CompilerTaskLogEntry& entry : staleLeakResult.manifest.taskLog) {
		sawStaleLeakNote = sawStaleLeakNote || entry.message.contains(QStringLiteral("predates this run"));
	}
	if (!sawStaleLeakNote) {
		return fail("Expected the stale leak point file to be explained in the task log.");
	}

	const QString cleanBspPath = root.filePath(QStringLiteral("maps/quiet.bsp"));
	if (!writeMinimalQuakeBsp(cleanBspPath)) {
		return fail("Expected clean BSP fixture.");
	}
	slopstudio::CompilerCommandRequest lightRequest;
	lightRequest.profileId = QStringLiteral("slopmap2-light");
	lightRequest.inputPath = cleanBspPath;
	lightRequest.workspaceRootPath = tempDir.path();
	lightRequest.executableOverrides.push_back({QStringLiteral("slopmap2-light"), QCoreApplication::applicationFilePath()});
	const slopstudio::CompilerCommandPlan cleanLightPlan = slopstudio::buildCompilerCommandPlan(lightRequest);
	if (!cleanLightPlan.warnings.isEmpty() || !cleanLightPlan.knownIssueWarnings.isEmpty()) {
		return fail("Expected a clean SlopMap2 light plan to carry no warnings.");
	}
	if (cleanLightPlan.knownIssueNotes.isEmpty()) {
		return fail("Expected informational known-issue notes on a clean SlopMap2 light plan.");
	}
	slopstudio::CompilerRunRequest cleanRunRequest;
	cleanRunRequest.command = lightRequest;
	cleanRunRequest.command.extraArguments = {QStringLiteral("--fake-compiler"), QStringLiteral("--fake-quiet")};
	cleanRunRequest.registerOutputs = true;
	const slopstudio::CompilerRunResult cleanRunResult = slopstudio::runCompilerCommand(cleanRunRequest);
	if (cleanRunResult.state != slopstudio::OperationState::Completed) {
		return fail("Expected a warning-free SlopMap2 run to reach Completed.");
	}

	// Every healthy SlopMap2 run prints words the upstream issue catalogue also uses: the lump table
	// names "clipnodes" and "marksurfaces" (#136), light counts its "skip faces" (#255) and notes the
	// "built-in palette" (#192). None of those lines is a diagnostic, so the run stays clean.
	slopstudio::CompilerRunRequest ordinaryLightRequest = cleanRunRequest;
	ordinaryLightRequest.command.extraArguments = {QStringLiteral("--fake-compiler"), QStringLiteral("--fake-ordinary-output")};
	const slopstudio::CompilerRunResult ordinaryLightResult = slopstudio::runCompilerCommand(ordinaryLightRequest);
	if (ordinaryLightResult.state != slopstudio::OperationState::Completed || !ordinaryLightResult.manifest.warnings.isEmpty()
		|| !ordinaryLightResult.manifest.knownIssueWarnings.isEmpty()
		|| joinContains(ordinaryLightResult.manifest.knownIssueNotes, QStringLiteral("matches upstream issue"))) {
		return fail("Expected a healthy SlopMap2 light run to reach Completed with no upstream issue attached.");
	}
	const QString plainMapPath = root.filePath(QStringLiteral("maps/plain.map"));
	if (!writeTextFile(plainMapPath, QByteArray("{\n\"classname\" \"worldspawn\"\n}\n"))) {
		return fail("Expected a plain map fixture.");
	}
	slopstudio::CompilerRunRequest ordinaryBspRequest;
	ordinaryBspRequest.command.profileId = QStringLiteral("slopmap2-bsp");
	ordinaryBspRequest.command.inputPath = plainMapPath;
	ordinaryBspRequest.command.outputPath = root.filePath(QStringLiteral("maps/plain.bsp"));
	ordinaryBspRequest.command.workspaceRootPath = tempDir.path();
	ordinaryBspRequest.command.extraArguments = {QStringLiteral("--fake-compiler"), QStringLiteral("--fake-ordinary-output")};
	ordinaryBspRequest.command.executableOverrides.push_back({QStringLiteral("slopmap2-bsp"), QCoreApplication::applicationFilePath()});
	if (!slopstudio::buildCompilerCommandPlan(ordinaryBspRequest.command).warnings.isEmpty()) {
		return fail("Expected a plain map to plan a SlopMap2 bsp run without warnings.");
	}
	const slopstudio::CompilerRunResult ordinaryBspResult = slopstudio::runCompilerCommand(ordinaryBspRequest);
	if (ordinaryBspResult.state != slopstudio::OperationState::Completed || !ordinaryBspResult.manifest.warnings.isEmpty()
		|| !ordinaryBspResult.manifest.knownIssueWarnings.isEmpty()
		|| joinContains(ordinaryBspResult.manifest.knownIssueNotes, QStringLiteral("matches upstream issue"))) {
		return fail("Expected a healthy SlopMap2 bsp run, lump table and all, to reach Completed with no upstream issue attached.");
	}
	// A real diagnostic still gains its upstream context, as a note beside it and not as a second warning.
	slopstudio::CompilerRunRequest issueRequest = cleanRunRequest;
	issueRequest.command.extraArguments = {QStringLiteral("--fake-compiler"), QStringLiteral("--fake-issue-diagnostic")};
	const slopstudio::CompilerRunResult issueResult = slopstudio::runCompilerCommand(issueRequest);
	if (issueResult.state != slopstudio::OperationState::Warning || issueResult.manifest.warnings.size() != 1
		|| !issueResult.manifest.knownIssueWarnings.isEmpty()
		|| !joinContains(issueResult.manifest.knownIssueNotes, QStringLiteral("upstream issue #192"))) {
		return fail("Expected a matching compiler warning to gain an upstream issue note without a warning of its own.");
	}

	// "-lit" writes a sibling coloured lighting file (ericw-tools light/light.cc).
	slopstudio::CompilerCommandRequest litRequest = lightRequest;
	litRequest.extraArguments = {QStringLiteral("-lit")};
	const slopstudio::CompilerCommandPlan litPlan = slopstudio::buildCompilerCommandPlan(litRequest);
	if (!joinContains(litPlan.additionalExpectedOutputPaths, QStringLiteral("quiet.lit"))) {
		return fail("Expected light -lit to add the sibling .lit file to the expected outputs.");
	}
	const slopstudio::CompilerCommandManifest litManifest = slopstudio::compilerCommandManifestFromPlan(litPlan);
	if (!joinContains(litManifest.expectedOutputPaths, QStringLiteral("quiet.lit")) || litManifest.outputHashes.size() != litManifest.expectedOutputPaths.size()) {
		return fail("Expected the .lit artifact to be hashed with the other expected outputs.");
	}

	// ericw-tools locations are "<source>[line N]"; zero-count summaries are not diagnostics.
	slopstudio::CompilerRunRequest diagnosticsRequest = cleanRunRequest;
	diagnosticsRequest.command.extraArguments = {QStringLiteral("--fake-compiler"), QStringLiteral("--fake-ericw-diagnostics")};
	const slopstudio::CompilerRunResult diagnosticsResult = slopstudio::runCompilerCommand(diagnosticsRequest);
	if (diagnosticsResult.diagnostics.size() != 3) {
		return fail("Expected exactly the three SlopMap2-style diagnostics and no zero-count false positives.");
	}
	for (const slopstudio::CompilerDiagnostic& diagnostic : diagnosticsResult.diagnostics) {
		if (diagnostic.rawLine.contains('\r')) {
			return fail("Expected CRLF output to be normalized before diagnostics are recorded.");
		}
		if (diagnostic.message.contains(QStringLiteral("0 errors"))
			|| diagnostic.message.contains(QStringLiteral("Error count"))
			|| diagnostic.message.contains(QStringLiteral("no warnings"))
			|| diagnostic.message.contains(QStringLiteral("leaktest"))) {
			return fail("Expected status lines not to be classified as diagnostics.");
		}
	}
	if (diagnosticsResult.diagnostics.at(0).line != 12 || !diagnosticsResult.diagnostics.at(0).filePath.endsWith(QStringLiteral("start.final.map"))) {
		return fail("Expected the SlopMap2 <source>[line N] location form to be parsed.");
	}
	if (diagnosticsResult.diagnostics.at(1).line != 34 || !diagnosticsResult.diagnostics.at(1).filePath.isEmpty()) {
		return fail("Expected a bare 'WARNING: <line>:' diagnostic to capture the line number only.");
	}
	if (diagnosticsResult.diagnostics.at(2).channel != QStringLiteral("stderr")
		|| diagnosticsResult.diagnostics.at(0).channel != QStringLiteral("stdout")) {
		return fail("Expected stdout and stderr diagnostics to stay distinguishable.");
	}

	// Progress is redrawn with carriage returns: only what a terminal would show is the line.
	slopstudio::CompilerRunRequest progressRequest = cleanRunRequest;
	progressRequest.command.extraArguments = {QStringLiteral("--fake-compiler"), QStringLiteral("--fake-progress")};
	const slopstudio::CompilerRunResult progressResult = slopstudio::runCompilerCommand(progressRequest);
	if (progressResult.diagnostics.size() != 1 || progressResult.diagnostics.at(0).line != 34
		|| progressResult.diagnostics.at(0).message != QStringLiteral("WARNING: 34: microbrush")
		|| progressResult.diagnostics.at(0).rawLine.contains(QLatin1Char('\r'))) {
		return fail("Expected a warning printed behind carriage-return progress to keep its line number and a clean message.");
	}
	QStringList progressLog;
	for (const slopstudio::CompilerTaskLogEntry& entry : progressResult.manifest.taskLog) {
		progressLog << entry.message;
	}
	if (!progressLog.contains(QStringLiteral("[100%] time elapsed: 00:00:01")) || progressLog.join(QLatin1Char('\n')).contains(QLatin1Char('\r'))
		|| progressLog.join(QLatin1Char('\n')).contains(QStringLiteral("[ 10%]"))) {
		return fail("Expected overwritten progress snapshots to stay out of the compiler log.");
	}
	progressRequest.command.extraArguments << QStringLiteral("--fake-progress-fatal");
	const slopstudio::CompilerRunResult progressFatalResult = slopstudio::runCompilerCommand(progressRequest);
	if (progressFatalResult.state != slopstudio::OperationState::Failed || progressFatalResult.diagnostics.size() != 2
		|| progressFatalResult.diagnostics.last().level != QStringLiteral("error")
		|| progressFatalResult.diagnostics.last().message != QStringLiteral("Failed to open maps/missing.map: No such file")
		|| !progressFatalResult.diagnostics.last().rawLine.startsWith(QStringLiteral("************ ERROR ************"))) {
		return fail("Expected a fatal error banner printed behind progress to be joined with its message.");
	}

	// A path ends at its real extension, not at the first listed one inside it.
	slopstudio::CompilerRunRequest pathRequest = cleanRunRequest;
	pathRequest.command.extraArguments = {QStringLiteral("--fake-compiler"), QStringLiteral("--fake-path-diagnostics")};
	const slopstudio::CompilerRunResult pathResult = slopstudio::runCompilerCommand(pathRequest);
	if (pathResult.diagnostics.size() != 3) {
		return fail("Expected the three path diagnostics.");
	}
	if (!pathResult.diagnostics.at(0).filePath.endsWith(QStringLiteral("john.clark/maps/e1m1.map")) || pathResult.diagnostics.at(0).line != 120) {
		return fail("Expected a dotted folder name not to cut a diagnostic's path short.");
	}
	if (!pathResult.diagnostics.at(1).filePath.endsWith(QStringLiteral("common/mathlib.cpp")) || pathResult.diagnostics.at(1).line != 44) {
		return fail("Expected a .cpp file not to be read as a .c file.");
	}
	if (!pathResult.diagnostics.at(2).filePath.endsWith(QStringLiteral("textures/base.wall/metal.tga")) || pathResult.diagnostics.at(2).line != 0) {
		return fail("Expected a dotted texture folder not to be read as a .wal file.");
	}

	// Colour escapes are taken out before a line is parsed or logged.
	slopstudio::CompilerRunRequest coloredRequest = cleanRunRequest;
	coloredRequest.command.extraArguments = {QStringLiteral("--fake-compiler"), QStringLiteral("--fake-colored")};
	const slopstudio::CompilerRunResult coloredResult = slopstudio::runCompilerCommand(coloredRequest);
	if (coloredResult.diagnostics.size() != 2
		|| coloredResult.diagnostics.at(0).message != QStringLiteral("img::ConvertTextures: WARNING: invalid size data for brick_wall")
		|| coloredResult.diagnostics.at(1).line != 34) {
		return fail("Expected coloured compiler output to be parsed as if it were plain.");
	}
	QStringList coloredLog;
	for (const slopstudio::CompilerTaskLogEntry& entry : coloredResult.manifest.taskLog) {
		coloredLog << entry.message;
	}
	if (coloredLog.join(QLatin1Char('\n')).contains(QChar(0x1b)) || !coloredLog.contains(QStringLiteral("Processing hull 0..."))) {
		return fail("Expected colour escapes to be taken out of the compiler log, and the text around them kept.");
	}

	slopstudio::CompilerRunRequest fatalRequest = cleanRunRequest;
	fatalRequest.command.extraArguments = {QStringLiteral("--fake-compiler"), QStringLiteral("--fake-fatal")};
	const slopstudio::CompilerRunResult fatalResult = slopstudio::runCompilerCommand(fatalRequest);
	if (fatalResult.state != slopstudio::OperationState::Failed || fatalResult.diagnostics.isEmpty()) {
		return fail("Expected a fatal fake compiler run to fail with a diagnostic.");
	}
	const slopstudio::CompilerDiagnostic fatalDiagnostic = fatalResult.diagnostics.first();
	if (fatalDiagnostic.level != QStringLiteral("error")
		|| fatalDiagnostic.message != QStringLiteral("Failed to open maps/missing.map: No such file")
		|| !fatalDiagnostic.rawLine.contains(QStringLiteral("************ ERROR ************"))) {
		return fail("Expected the fatal error banner and its message to be joined into one diagnostic.");
	}

	// Output has to be streamed: cancellation is only requested once the first line arrives.
	slopstudio::CompilerRunRequest streamRequest = cleanRunRequest;
	streamRequest.command.extraArguments = {QStringLiteral("--fake-compiler"), QStringLiteral("--fake-stream")};
	bool sawStreamedLine = false;
	slopstudio::CompilerRunCallbacks streamCallbacks;
	streamCallbacks.logEntry = [&sawStreamedLine](const slopstudio::CompilerTaskLogEntry& entry) {
		if (entry.message.contains(QStringLiteral("STREAM-LINE-1"))) {
			sawStreamedLine = true;
		}
	};
	streamCallbacks.cancellationRequested = [&sawStreamedLine]() {
		return sawStreamedLine;
	};
	const slopstudio::CompilerRunResult streamResult = slopstudio::runCompilerCommand(streamRequest, streamCallbacks);
	if (!sawStreamedLine) {
		return fail("Expected compiler output lines to be streamed while the process is still running.");
	}
	if (!streamResult.cancelled || streamResult.stdoutText.contains(QStringLiteral("STREAM-LINE-2"))) {
		return fail("Expected streamed output to allow cancellation before the process finished.");
	}

	// A time limit stops a run that outlives it: the fake tool runs for a second and a half, and the
	// runner's shortest limit is one second. Zero means no limit, so the same run finishes.
	slopstudio::CompilerRunRequest limitedRequest = cleanRunRequest;
	limitedRequest.command.extraArguments = {QStringLiteral("--fake-compiler"), QStringLiteral("--fake-stream")};
	limitedRequest.timeoutMs = 1;
	const slopstudio::CompilerRunResult limitedResult = slopstudio::runCompilerCommand(limitedRequest);
	if (!limitedResult.timedOut || limitedResult.state != slopstudio::OperationState::Failed) {
		return fail("Expected a positive time limit to stop a run that outlives it.");
	}
	limitedRequest.timeoutMs = 0;
	const slopstudio::CompilerRunResult unlimitedResult = slopstudio::runCompilerCommand(limitedRequest);
	if (unlimitedResult.timedOut || unlimitedResult.exitCode != 0 || unlimitedResult.state != slopstudio::OperationState::Completed
		|| !unlimitedResult.stdoutText.contains(QStringLiteral("STREAM-LINE-2"))) {
		return fail("Expected a time limit of zero to mean no limit.");
	}

	// Nothing is written to a tool, so its input is closed: one that waits on it gets end-of-file
	// and carries on instead of sitting there until the run is stopped.
	slopstudio::CompilerRunRequest stdinRequest = cleanRunRequest;
	stdinRequest.command.extraArguments = {QStringLiteral("--fake-compiler"), QStringLiteral("--fake-read-stdin")};
	stdinRequest.timeoutMs = 15000;
	const slopstudio::CompilerRunResult stdinResult = slopstudio::runCompilerCommand(stdinRequest);
	if (stdinResult.timedOut || !stdinResult.stdoutText.contains(QStringLiteral("STDIN-CLOSED"))) {
		return fail("Expected a tool that reads its input to get end-of-file.");
	}

	slopstudio::CompilerManifestRerunRequest rerunRequest;
	rerunRequest.registerOutputs = false;
	rerunRequest.timeoutMs = 30000;
	const slopstudio::CompilerRunResult rerunResult = slopstudio::rerunCompilerCommandManifest(cleanRunResult.manifest, rerunRequest);
	if (!rerunResult.started || !rerunResult.registeredOutputPaths.isEmpty()) {
		return fail("Expected the request-shaped manifest rerun to honour registerOutputs=false.");
	}

	// A rerun replays the stored command, never the previous execution's outcome.
	slopstudio::CompilerCommandManifest repairedManifest = fatalResult.manifest;
	if (repairedManifest.errors.isEmpty()) {
		return fail("Expected the failed run manifest to record its errors.");
	}
	repairedManifest.arguments.replaceInStrings(QStringLiteral("--fake-fatal"), QStringLiteral("--fake-quiet"));
	repairedManifest.commandLine = slopstudio::compilerCommandLineText(repairedManifest.program, repairedManifest.arguments);
	slopstudio::CompilerManifestRerunRequest repairedRerunRequest;
	repairedRerunRequest.timeoutMs = 30000;
	QVector<slopstudio::CompilerTaskLogEntry> repairedLog;
	slopstudio::CompilerRunCallbacks repairedCallbacks;
	repairedCallbacks.logEntry = [&repairedLog](const slopstudio::CompilerTaskLogEntry& entry) {
		repairedLog.push_back(entry);
	};
	const slopstudio::CompilerRunResult repairedResult = slopstudio::rerunCompilerCommandManifest(repairedManifest, repairedRerunRequest, repairedCallbacks);
	if (repairedResult.state != slopstudio::OperationState::Completed) {
		return fail("Expected a repaired rerun to reach Completed instead of inheriting the previous run's findings.");
	}
	if (!repairedResult.manifest.errors.isEmpty() || !repairedResult.manifest.warnings.isEmpty()
		|| !repairedResult.manifest.knownIssueWarnings.isEmpty() || !repairedResult.manifest.preflightWarnings.isEmpty()) {
		return fail("Expected a rerun not to carry the previous run's warnings and errors.");
	}
	for (const slopstudio::CompilerTaskLogEntry& entry : repairedLog) {
		if (entry.message.contains(QStringLiteral("Preflight error"))) {
			return fail("Expected a rerun not to replay the previous run's errors into its task log.");
		}
	}

	// q3map2 writes "<source>.lin" on a leak and still exits 0, and names neither a classname nor
	// coordinates (external/compilers/slopmap3/tools/quake3/q3map2/leakfile.cpp).
	const QString q3LeakMapPath = root.filePath(QStringLiteral("maps/q3leak.map"));
	if (!writeTextFile(q3LeakMapPath, QByteArray("{\n\"classname\" \"worldspawn\"\n}\n"))) {
		return fail("Expected a Quake III map fixture.");
	}
	slopstudio::CompilerRunRequest q3LeakRequest;
	q3LeakRequest.command.profileId = QStringLiteral("slopmap3-bsp");
	q3LeakRequest.command.inputPath = q3LeakMapPath;
	q3LeakRequest.command.workspaceRootPath = tempDir.path();
	q3LeakRequest.command.extraArguments = {QStringLiteral("--fake-compiler"), QStringLiteral("--fake-q3-leak")};
	q3LeakRequest.command.executableOverrides.push_back({QStringLiteral("slopmap3"), QCoreApplication::applicationFilePath()});
	const slopstudio::CompilerRunResult q3LeakResult = slopstudio::runCompilerCommand(q3LeakRequest);
	if (!q3LeakResult.leakDetected || !q3LeakResult.leakPointFilePath.endsWith(QStringLiteral("q3leak.lin"))) {
		return fail("Expected a SlopMap3 leak to be detected from its .lin leak file.");
	}
	if (!q3LeakResult.leakOccupantClassname.isEmpty() || !q3LeakResult.leakPointText.isEmpty()) {
		return fail("Expected no invented occupant classname or leak coordinates for a SlopMap3 leak.");
	}
	if (!joinContains(q3LeakResult.manifest.warnings, QStringLiteral("is not sealed"))) {
		return fail("Expected a prominent leak warning for the SlopMap3 BSP stage.");
	}

	// vis needs the portal file qbsp deletes when the map leaks (ericw-tools vis/vis.cc).
	slopstudio::CompilerCommandRequest visRequest;
	visRequest.profileId = QStringLiteral("slopmap2-vis");
	visRequest.inputPath = cleanBspPath;
	visRequest.workspaceRootPath = tempDir.path();
	const slopstudio::CompilerCommandPlan visPlan = slopstudio::buildCompilerCommandPlan(visRequest);
	if (!joinContains(visPlan.warnings, QStringLiteral("quiet.prt")) || !joinContains(visPlan.warnings, QStringLiteral("leak"))) {
		return fail("Expected a clear warning when the vis stage has no portal file.");
	}
	if (!writeTextFile(root.filePath(QStringLiteral("maps/quiet.prt")), QByteArray("PRT1\n"))) {
		return fail("Expected portal fixture.");
	}
	const slopstudio::CompilerCommandPlan visPlanWithPortals = slopstudio::buildCompilerCommandPlan(visRequest);
	if (joinContains(visPlanWithPortals.warnings, QStringLiteral("quiet.prt"))) {
		return fail("Expected the portal warning to disappear once the .prt file exists.");
	}

	const QString wadPath = root.filePath(QStringLiteral("maps/doom.wad"));
	if (!touchFile(wadPath)) {
		return fail("Expected fake WAD file.");
	}
	slopstudio::CompilerCommandRequest zdbspRequest;
	zdbspRequest.profileId = QStringLiteral("zdbsp-nodes");
	zdbspRequest.inputPath = wadPath;
	zdbspRequest.outputPath = root.filePath(QStringLiteral("maps/doom-nodes.wad"));
	zdbspRequest.workspaceRootPath = tempDir.path();
	const slopstudio::CompilerCommandPlan zdbspPlan = slopstudio::buildCompilerCommandPlan(zdbspRequest);
	if (!zdbspPlan.profileFound || !zdbspPlan.toolFound || !zdbspPlan.errors.isEmpty()) {
		return fail("Expected ZDBSP profile and tool to resolve.");
	}
	const int zdbspOutputFlagIndex = zdbspPlan.arguments.indexOf(QStringLiteral("-o"));
	if (zdbspOutputFlagIndex < 0 || zdbspPlan.arguments.value(zdbspOutputFlagIndex + 1) != QDir::cleanPath(zdbspRequest.outputPath)) {
		return fail("Expected ZDBSP to receive its output through -o.");
	}
	if (zdbspPlan.arguments.last() != QDir::cleanPath(wadPath)) {
		return fail("Expected the ZDBSP input WAD to stay the trailing positional argument.");
	}

	slopstudio::CompilerCommandRequest zdbspDefaultRequest = zdbspRequest;
	zdbspDefaultRequest.outputPath.clear();
	zdbspDefaultRequest.workingDirectory = root.filePath(QStringLiteral("maps"));
	const slopstudio::CompilerCommandPlan zdbspDefaultPlan = slopstudio::buildCompilerCommandPlan(zdbspDefaultRequest);
	if (zdbspDefaultPlan.expectedOutputPath == QDir::cleanPath(wadPath)) {
		return fail("Expected the ZDBSP default output never to collapse onto the input WAD.");
	}
	if (!zdbspDefaultPlan.expectedOutputPath.endsWith(QStringLiteral("tmp.wad"))) {
		return fail("Expected the ZDBSP default output to be tmp.wad in the working directory.");
	}

	slopstudio::CompilerCommandRequest zokumRequest = zdbspRequest;
	zokumRequest.profileId = QStringLiteral("zokumbsp-nodes");
	const slopstudio::CompilerCommandPlan zokumPlan = slopstudio::buildCompilerCommandPlan(zokumRequest);
	const int zokumOutputFlagIndex = zokumPlan.arguments.indexOf(QStringLiteral("-o"));
	if (zokumOutputFlagIndex <= zokumPlan.arguments.indexOf(QDir::cleanPath(wadPath))
		|| zokumPlan.arguments.value(zokumOutputFlagIndex + 1) != QDir::cleanPath(zokumRequest.outputPath)) {
		return fail("Expected ZokumBSP to receive -o after the input WAD.");
	}

	const QString q3BspPath = root.filePath(QStringLiteral("maps/arena.bsp"));
	if (!writeMinimalQuakeBsp(q3BspPath)) {
		return fail("Expected fake Quake III BSP input.");
	}
	slopstudio::CompilerCommandRequest q3VisRequest;
	q3VisRequest.profileId = QStringLiteral("slopmap3-vis");
	q3VisRequest.inputPath = q3BspPath;
	q3VisRequest.workspaceRootPath = tempDir.path();
	q3VisRequest.extraArguments = {QStringLiteral("-fast")};
	const slopstudio::CompilerCommandPlan q3VisPlan = slopstudio::buildCompilerCommandPlan(q3VisRequest);
	if (q3VisPlan.arguments.value(0) != QStringLiteral("-vis")) {
		return fail("Expected the SlopMap3 stage token to stay argument 0 ahead of user extras.");
	}
	if (q3VisPlan.arguments.last() != QDir::cleanPath(q3BspPath)) {
		return fail("Expected SlopMap3 to receive the map file as the trailing argument.");
	}
	slopstudio::CompilerCommandRequest q3LightRequest = q3VisRequest;
	q3LightRequest.profileId = QStringLiteral("slopmap3-light");
	if (slopstudio::buildCompilerCommandPlan(q3LightRequest).arguments.value(0) != QStringLiteral("-light")) {
		return fail("Expected the SlopMap3 light stage token first.");
	}
	slopstudio::CompilerCommandRequest q3RelightRequest = q3LightRequest;
	q3RelightRequest.extraArguments = {QStringLiteral("-relight"), QStringLiteral("-hdr")};
	const slopstudio::CompilerCommandPlan q3RelightPlan = slopstudio::buildCompilerCommandPlan(q3RelightRequest);
	if (!q3RelightPlan.additionalExpectedOutputPaths.contains(QDir::cleanPath(root.filePath(QStringLiteral("maps/arena.relight"))))) {
		return fail("Expected slopmap3-light -relight to declare a sibling .relight output.");
	}
	q3RelightRequest.extraArguments = {QStringLiteral("-relightout"), QStringLiteral("custom_override.relight")};
	const slopstudio::CompilerCommandPlan q3ExplicitRelightPlan = slopstudio::buildCompilerCommandPlan(q3RelightRequest);
	if (!q3ExplicitRelightPlan.additionalExpectedOutputPaths.contains(QDir::cleanPath(root.filePath(QStringLiteral("maps/custom_override.relight"))))) {
		return fail("Expected slopmap3-light -relightout to declare the explicit .relight output.");
	}
	slopstudio::CompilerCommandRequest q3ConvertRequest = q3VisRequest;
	q3ConvertRequest.profileId = QStringLiteral("slopmap3-convert");
	if (slopstudio::buildCompilerCommandPlan(q3ConvertRequest).arguments.value(0) != QStringLiteral("-convert")) {
		return fail("Expected the SlopMap3 convert stage token first.");
	}
	slopstudio::CompilerCommandRequest q3Pk3Request = q3VisRequest;
	q3Pk3Request.profileId = QStringLiteral("slopmap3-pk3");
	const slopstudio::CompilerCommandPlan q3Pk3Plan = slopstudio::buildCompilerCommandPlan(q3Pk3Request);
	if (q3Pk3Plan.arguments.value(0) != QStringLiteral("-pk3")) {
		return fail("Expected the SlopMap3 pk3 stage token first.");
	}
	if (q3Pk3Plan.expectedOutputKnown || !q3Pk3Plan.expectedOutputPath.isEmpty()) {
		return fail("Expected the SlopMap3 auto-package destination to be reported as unknown.");
	}

	slopstudio::CompilerCommandRequest slopmap3BspRequest;
	slopmap3BspRequest.profileId = QStringLiteral("slopmap3-bsp");
	slopmap3BspRequest.inputPath = mapPath;
	slopmap3BspRequest.workspaceRootPath = tempDir.path();
	slopmap3BspRequest.extraArguments = {QStringLiteral("-fast")};
	const slopstudio::CompilerCommandPlan slopmap3BspPlan = slopstudio::buildCompilerCommandPlan(slopmap3BspRequest);
	if (slopmap3BspPlan.arguments.value(0) != QStringLiteral("-meta")) {
		return fail("Expected the SlopMap3 BSP profile to keep -meta first so BSPMain stays the dispatch target.");
	}

	slopstudio::CompilerCommandRequest bspinfoRequest;
	bspinfoRequest.profileId = QStringLiteral("slopmap2-bspinfo");
	bspinfoRequest.inputPath = cleanBspPath;
	bspinfoRequest.workspaceRootPath = tempDir.path();
	const slopstudio::CompilerCommandPlan bspinfoPlan = slopstudio::buildCompilerCommandPlan(bspinfoRequest);
	if (bspinfoPlan.arguments != QStringList{QDir::cleanPath(cleanBspPath)}) {
		return fail("Expected bspinfo to receive only its BSP path.");
	}
	if (!bspinfoPlan.expectedOutputPath.endsWith(QStringLiteral("quiet.bsp.json"))) {
		return fail("Expected bspinfo to declare its JSON dump as the expected artifact.");
	}
	slopstudio::CompilerCommandRequest bsputilRequest = bspinfoRequest;
	bsputilRequest.profileId = QStringLiteral("slopmap2-bsputil-check");
	const slopstudio::CompilerCommandPlan bsputilPlan = slopstudio::buildCompilerCommandPlan(bsputilRequest);
	if (bsputilPlan.arguments.value(0) != QStringLiteral("--check") || bsputilPlan.arguments.last() != QDir::cleanPath(cleanBspPath)) {
		return fail("Expected bsputil operations before the positional BSP path.");
	}
	if (!bsputilPlan.expectedOutputPath.isEmpty()) {
		return fail("Expected bsputil --check to declare no output artifact.");
	}
	slopstudio::CompilerCommandRequest bsputilEntitiesRequest = bspinfoRequest;
	bsputilEntitiesRequest.profileId = QStringLiteral("slopmap2-bsputil-extract-entities");
	const slopstudio::CompilerCommandPlan bsputilEntitiesPlan = slopstudio::buildCompilerCommandPlan(bsputilEntitiesRequest);
	if (bsputilEntitiesPlan.arguments.value(0) != QStringLiteral("--extract-entities")
		|| !bsputilEntitiesPlan.expectedOutputPath.endsWith(QStringLiteral("quiet.ent"))) {
		return fail("Expected bsputil --extract-entities to write a sibling .ent file.");
	}

	slopstudio::CompilerCommandRequest slopmap3ProbeRequest;
	slopmap3ProbeRequest.profileId = QStringLiteral("slopmap3-probe");
	slopmap3ProbeRequest.workspaceRootPath = tempDir.path();
	const slopstudio::CompilerCommandPlan slopmap3ProbePlan = slopstudio::buildCompilerCommandPlan(slopmap3ProbeRequest);
	if (!slopmap3ProbePlan.profileFound || !slopmap3ProbePlan.toolFound || !slopmap3ProbePlan.errors.isEmpty()) {
		return fail("Expected SlopMap3 probe to allow no input path.");
	}
	if (!slopmap3ProbePlan.arguments.contains(QStringLiteral("-help"))) {
		return fail("Expected SlopMap3 probe command to include help argument.");
	}

	// QuakeC: the compiler reads progs.src in its working folder and writes the progs it names.
	for (const QString& id : {QStringLiteral("quakec-fteqcc"), QStringLiteral("quakec-gmqcc"), QStringLiteral("quakec-frikqcc")}) {
		slopstudio::CompilerProfileDescriptor qcc;
		if (!slopstudio::compilerProfileForId(id, &qcc) || qcc.inputArgumentStyle != slopstudio::CompilerInputArgumentStyle::WorkingDirectoryOnly
			|| qcc.defaultOutputMode != slopstudio::CompilerDefaultOutputMode::DeclaredBySource || qcc.inputExtensions != QStringList {QStringLiteral("src")}
			|| qcc.defaultInputFileName != QStringLiteral("progs.src")) {
			return fail("Expected QuakeC profiles that compile the progs.src in their working folder into the output it declares.");
		}
	}
	QStringList qccPresetArguments;
	for (const slopstudio::CompilerArgumentPreset& preset : slopstudio::compilerArgumentPresetsForProfile(QStringLiteral("quakec-fteqcc"))) {
		qccPresetArguments += preset.arguments;
	}
	slopstudio::CompilerArgumentPreset definePreset;
	if (!qccPresetArguments.contains(QStringLiteral("-O0")) || !qccPresetArguments.contains(QStringLiteral("-O3"))
		|| !slopstudio::compilerArgumentPresetForId(QStringLiteral("quakec-fteqcc"), QStringLiteral("define"), &definePreset)
		|| !definePreset.requiresValue || !definePreset.valueJoined || definePreset.arguments != QStringList {QStringLiteral("-D")}) {
		return fail("Expected FTEQCC optimisation presets and a joined -D define preset.");
	}

	if (!root.mkpath(QStringLiteral("mod/src/progs")) || !writeTextFile(root.filePath(QStringLiteral("mod/src/progs.src")), "// the mod's progs\n../progs.dat\ndefs.qc\nprogs/w.qc\n")
		|| !writeTextFile(root.filePath(QStringLiteral("mod/src/csprogs.src")), "\"../csprogs.dat\"\ncsqc.qc\n")
		|| !writeTextFile(root.filePath(QStringLiteral("mod/src/defs.qc")), "void() main = {};\n")) {
		return fail("Expected QuakeC fixtures.");
	}
	const QString progsSource = QDir::cleanPath(root.filePath(QStringLiteral("mod/src/progs.src")));
	const QString progsOutput = QDir::cleanPath(root.filePath(QStringLiteral("mod/progs.dat")));
	if (slopstudio::compilerSourceDeclaredOutput(progsSource) != progsOutput
		|| slopstudio::compilerSourceDeclaredOutput(root.filePath(QStringLiteral("mod/src/csprogs.src"))) != QDir::cleanPath(root.filePath(QStringLiteral("mod/csprogs.dat")))) {
		return fail("Expected a progs.src's first word, after comments and in quotes, to name its output from its own folder.");
	}
	const QString newStyle = root.filePath(QStringLiteral("mod/src/menu.src"));
	if (!writeTextFile(newStyle, "#pragma target fte\n#output \"../menu.dat\"\n#include \"menu.qc\"\n")
		|| slopstudio::compilerSourceDeclaredOutput(newStyle) != QDir::cleanPath(root.filePath(QStringLiteral("mod/menu.dat")))) {
		return fail("Expected a progs.src that starts with a directive to name its output with #output.");
	}
	const QString silent = root.filePath(QStringLiteral("mod/src/empty.src"));
	if (!writeTextFile(silent, "// nothing here\n") || !slopstudio::compilerSourceDeclaredOutput(silent).isEmpty()) {
		return fail("Expected a progs.src with no first word to declare no output.");
	}

	slopstudio::CompilerCommandRequest qccRequest;
	qccRequest.profileId = QStringLiteral("quakec-fteqcc");
	qccRequest.inputPath = progsSource;
	qccRequest.workspaceRootPath = tempDir.path();
	qccRequest.executableOverrides.push_back({QStringLiteral("fteqcc"), QCoreApplication::applicationFilePath()});
	const slopstudio::CompilerCommandPlan qccPlan = slopstudio::buildCompilerCommandPlan(qccRequest);
	if (!qccPlan.isRunnable() || qccPlan.workingDirectory != QDir::cleanPath(root.filePath(QStringLiteral("mod/src")))
		|| qccPlan.expectedOutputPath != progsOutput || !qccPlan.arguments.isEmpty()) {
		return fail("Expected FTEQCC to run with no input argument in the progs.src's folder, expecting the progs it declares.");
	}
	slopstudio::CompilerCommandRequest csqcRequest = qccRequest;
	csqcRequest.inputPath = root.filePath(QStringLiteral("mod/src/csprogs.src"));
	const slopstudio::CompilerCommandPlan csqcPlan = slopstudio::buildCompilerCommandPlan(csqcRequest);
	if (csqcPlan.arguments != QStringList({QStringLiteral("-srcfile"), QStringLiteral("csprogs.src")})
		|| !csqcPlan.expectedOutputPath.endsWith(QStringLiteral("mod/csprogs.dat"))) {
		return fail("Expected another source file to be named with -srcfile, from the working folder.");
	}
	slopstudio::CompilerCommandRequest gmqccRequest = csqcRequest;
	gmqccRequest.profileId = QStringLiteral("quakec-gmqcc");
	if (slopstudio::buildCompilerCommandPlan(gmqccRequest).errors.isEmpty()) {
		return fail("Expected GMQCC, with no confirmed source switch, to refuse a file not named progs.src.");
	}
	slopstudio::CompilerCommandRequest mapAsSource = qccRequest;
	mapAsSource.inputPath = mapPath;
	if (slopstudio::buildCompilerCommandPlan(mapAsSource).errors.isEmpty()) {
		return fail("Expected a map handed to a QuakeC compiler to be an error, not compiled as a progs.src.");
	}
	slopstudio::CompilerCommandRequest movedRequest = qccRequest;
	movedRequest.workingDirectory = tempDir.path();
	const slopstudio::CompilerCommandPlan movedPlan = slopstudio::buildCompilerCommandPlan(movedRequest);
	if (movedPlan.workingDirectory != qccPlan.workingDirectory || !joinContains(movedPlan.warnings, QStringLiteral("working folder"))) {
		return fail("Expected a QuakeC compile to run in its source's folder and say so when another was asked for.");
	}

	slopstudio::CompilerRunRequest qccRun;
	qccRun.command = qccRequest;
	qccRun.command.extraArguments = {QStringLiteral("--fake-compiler"), QStringLiteral("--fake-qcc")};
	qccRun.registerOutputs = true;
	const slopstudio::CompilerRunResult qccResult = slopstudio::runCompilerCommand(qccRun);
	if (qccResult.state != slopstudio::OperationState::Completed || !QFileInfo::exists(progsOutput)
		|| !qccResult.registeredOutputPaths.contains(progsOutput) || !qccResult.diagnostics.isEmpty()) {
		std::cerr << slopstudio::compilerRunResultText(qccResult).toStdString() << "\n";
		return fail("Expected a clean QuakeC compile to write, check and register the declared progs.");
	}
	qccRun.command.extraArguments << QStringLiteral("--fake-qcc-errors");
	const slopstudio::CompilerRunResult qccErrors = slopstudio::runCompilerCommand(qccRun);
	if (qccErrors.state != slopstudio::OperationState::Failed || qccErrors.diagnostics.size() != 4) {
		return fail("Expected a failed QuakeC compile to report its three located problems and the fatal banner.");
	}
	const slopstudio::CompilerDiagnostic& defsError = qccErrors.diagnostics.at(0);
	const slopstudio::CompilerDiagnostic& idWarning = qccErrors.diagnostics.at(1);
	const slopstudio::CompilerDiagnostic& msvcError = qccErrors.diagnostics.at(2);
	if (defsError.filePath != QStringLiteral("defs.qc") || defsError.line != 12 || defsError.level != QStringLiteral("error")) {
		return fail("Expected FTEQCC's file:line: error: to give the .qc file, line and level.");
	}
	if (idWarning.filePath != QStringLiteral("progs/w.qc") || idWarning.line != 40 || idWarning.level != QStringLiteral("warning")) {
		return fail("Expected a warning with an id between the level and the colon to be read as a warning at its line.");
	}
	if (msvcError.filePath != QStringLiteral("g_main.c") || msvcError.line != 123 || msvcError.column != 9 || msvcError.level != QStringLiteral("error")) {
		return fail("Expected MSVC's file(line,column): error C2065: to give the C file, line, column and level.");
	}

	// A profile's own pattern is tried before the generic rules.
	const QVector<slopstudio::CompilerDiagnostic> patterned = slopstudio::compilerOutputDiagnostics(
		QStringLiteral("acc: Line 7 in file \"scripts/door.acs\" ... Missing semicolon.\n"), QStringLiteral("stdout"),
		{QStringLiteral(R"re(^acc:\s+Line\s+(?<line>\d+)\s+in\s+file\s+"(?<file>[^"]+)"\s+\.\.\.\s+(?<message>.+)$)re")});
	if (patterned.size() != 1 || patterned.at(0).filePath != QStringLiteral("scripts/door.acs") || patterned.at(0).line != 7
		|| patterned.at(0).message != QStringLiteral("Missing semicolon.") || patterned.at(0).level != QStringLiteral("error")) {
		return fail("Expected a profile's diagnostic pattern to read the file, line and message it names.");
	}
	const QVector<slopstudio::CompilerDiagnostic> werror = slopstudio::compilerOutputDiagnostics(QStringLiteral("w.qc:3: werror F302: unreferenced local\n"));
	if (werror.size() != 1 || werror.at(0).level != QStringLiteral("error") || werror.at(0).filePath != QStringLiteral("w.qc") || werror.at(0).line != 3) {
		return fail("Expected FTEQCC's werror to be read as an error.");
	}

	// A real FTEQCC's lines, read with the FTEQCC profile's own patterns: the file, line, level and
	// message (FTEQCC prints no column), the no-file "::" form without a file taken from its message,
	// and the fatal banner with its reason.
	slopstudio::CompilerProfileDescriptor fteqccProfile;
	slopstudio::compilerProfileForId(QStringLiteral("quakec-fteqcc"), &fteqccProfile);
	if (fteqccProfile.diagnosticPatterns.size() != 3 || fteqccProfile.relatedOutputExtensions != QStringList {QStringLiteral("lno")}) {
		return fail("Expected FTEQCC's three message forms as patterns and its .lno line-number file as a related output.");
	}
	const QVector<slopstudio::CompilerDiagnostic> realFailure = slopstudio::compilerOutputDiagnostics(QString::fromLatin1(kRealFteqccFailure),
		QStringLiteral("stderr"), fteqccProfile.diagnosticPatterns);
	if (realFailure.size() != 2 || realFailure.at(0).filePath != QStringLiteral("main.qc") || realFailure.at(0).line != 11 || realFailure.at(0).column != 0
		|| realFailure.at(0).level != QStringLiteral("error") || realFailure.at(0).message != QStringLiteral("Unknown value \"missing_value\".")
		|| realFailure.at(0).channel != QStringLiteral("stderr") || realFailure.at(1).message != QStringLiteral("compilation errors")
		|| realFailure.at(1).level != QStringLiteral("error") || !realFailure.at(1).filePath.isEmpty()) {
		return fail("Expected a real FTEQCC error to give main.qc line 11, the error level and the message after it, then the fatal banner's reason.");
	}
	const QVector<slopstudio::CompilerDiagnostic> realWarnings = slopstudio::compilerOutputDiagnostics(QString::fromLatin1(kRealFteqccWarnings),
		QStringLiteral("stderr"), fteqccProfile.diagnosticPatterns);
	if (realWarnings.size() != 2 || !realWarnings.at(0).filePath.isEmpty() || realWarnings.at(0).line != 0 || realWarnings.at(0).level != QStringLiteral("warning")
		|| realWarnings.at(0).message != QStringLiteral("system defs not recognised from quake nor clones, probably buggy (sys)defs.qc")
		|| realWarnings.at(1).filePath != QStringLiteral("main.qc") || realWarnings.at(1).line != 4 || realWarnings.at(1).level != QStringLiteral("warning")
		|| realWarnings.at(1).message != QStringLiteral("float unused  no references.")) {
		return fail("Expected FTEQCC's no-file :: warning to name no file, and its located warning to give main.qc line 4 and the message.");
	}
	// The -msvcstyle form, from the same printer (engine/qclib/qcc_pr_lex.c).
	const QVector<slopstudio::CompilerDiagnostic> msvcStyle = slopstudio::compilerOutputDiagnostics(QStringLiteral("progs/w.qc(40) : warning F307: type mismatch for =\n"),
		QStringLiteral("stderr"), fteqccProfile.diagnosticPatterns);
	if (msvcStyle.size() != 1 || msvcStyle.at(0).filePath != QStringLiteral("progs/w.qc") || msvcStyle.at(0).line != 40
		|| msvcStyle.at(0).message != QStringLiteral("type mismatch for =")) {
		return fail("Expected FTEQCC's -msvcstyle warning to give the file, line and message.");
	}
	if (!qccPlan.relatedOutputPaths.contains(QDir::cleanPath(root.filePath(QStringLiteral("mod/progs.lno"))))) {
		return fail("Expected the FTEQCC plan to register the progs's .lno beside it when it appears.");
	}
	slopstudio::CompilerRunRequest realRun = qccRun;
	realRun.command.extraArguments = {QStringLiteral("--fake-compiler"), QStringLiteral("--fake-qcc"), QStringLiteral("--fake-qcc-real")};
	const slopstudio::CompilerRunResult realRunResult = slopstudio::runCompilerCommand(realRun);
	if (realRunResult.state != slopstudio::OperationState::Failed || realRunResult.exitCode != 1 || realRunResult.diagnostics.size() != 2
		|| realRunResult.diagnostics.at(0).message != QStringLiteral("Unknown value \"missing_value\".") || realRunResult.diagnostics.at(0).channel != QStringLiteral("stderr")
		|| realRunResult.manifest.exitCode != 1 || realRunResult.manifest.state != slopstudio::OperationState::Failed) {
		std::cerr << slopstudio::compilerRunResultText(realRunResult).toStdString() << "\n";
		return fail("Expected a run that prints a real FTEQCC failure on stderr to fail with exit code 1 and its two diagnostics.");
	}

	// A custom-program stage's plan: the user's own program with its arguments, folder, outputs and
	// patterns, and nothing added; any game's, needing no input, and not one of the registry's.
	slopstudio::CompilerProfileDescriptor customProfile;
	if (!slopstudio::compilerProfileForId(QStringLiteral("custom-program"), &customProfile)
		|| customProfile.programSource != slopstudio::CompilerProgramSource::UserProgram || !customProfile.engineFamily.isEmpty() || customProfile.inputRequired
		|| slopstudio::compilerProfileIds().contains(QStringLiteral("custom-program")) || !slopstudio::compilerProfileRunsUserProgram(QStringLiteral("Custom_Program"))) {
		return fail("Expected the custom-program profile to be found by id, for any game, with no input, and not listed among the compilers.");
	}
	if (!root.mkpath(QStringLiteral("custom/src/tools")) || !writeTextFile(root.filePath(QStringLiteral("custom/src/build.cmd")), "@echo off\n")
		|| !writeTextFile(root.filePath(QStringLiteral("custom/src/tools/gen.cmd")), "@echo off\n")) {
		return fail("Expected custom program fixtures.");
	}
	const QString customFolder = QDir::cleanPath(root.filePath(QStringLiteral("custom/src")));
	slopstudio::CompilerCommandRequest customRequest;
	customRequest.profileId = QStringLiteral("custom-program");
	customRequest.workspaceRootPath = root.filePath(QStringLiteral("custom"));
	customRequest.workingDirectory = QStringLiteral("src");
	customRequest.userProgram = QStringLiteral("build.cmd");
	customRequest.extraArguments = {QStringLiteral("-j4"), QStringLiteral("two words")};
	customRequest.userOutputPaths = {QStringLiteral("out/game.dll"), root.filePath(QStringLiteral("custom/game.pdb")), QStringLiteral("out/game.dll")};
	customRequest.userDiagnosticPatterns = {QStringLiteral(R"re(^(?<file>[^:\s]+\.c):(?<line>\d+): (?<message>syntax error.*)$)re")};
	const slopstudio::CompilerCommandPlan customPlan = slopstudio::buildCompilerCommandPlan(customRequest);
	if (!customPlan.isRunnable() || customPlan.program != QDir(customFolder).filePath(QStringLiteral("build.cmd")) || customPlan.workingDirectory != customFolder
		|| customPlan.arguments != customRequest.extraArguments || customPlan.expectedOutputPath != QDir(customFolder).filePath(QStringLiteral("out/game.dll"))
		|| customPlan.additionalExpectedOutputPaths != QStringList {QDir::cleanPath(root.filePath(QStringLiteral("custom/game.pdb")))}
		|| customPlan.profile.diagnosticPatterns != customRequest.userDiagnosticPatterns || !customPlan.commandLine.contains(QStringLiteral("\"two words\""))) {
		std::cerr << slopstudio::compilerCommandPlanText(customPlan).toStdString() << "\n";
		return fail("Expected a custom program found in its working folder (from the project), its arguments as given and its outputs from that folder.");
	}
	const slopstudio::CompilerCommandManifest customManifest = slopstudio::compilerCommandManifestFromPlan(customPlan);
	slopstudio::CompilerCommandManifest customLoaded;
	const QString customManifestPath = root.filePath(QStringLiteral("custom/run.json"));
	if (customManifest.diagnosticPatterns != customRequest.userDiagnosticPatterns || customManifest.toolId != QStringLiteral("custom-program")
		|| !slopstudio::saveCompilerCommandManifest(customManifest, customManifestPath)
		|| !slopstudio::loadCompilerCommandManifest(customManifestPath, &customLoaded) || customLoaded.diagnosticPatterns != customRequest.userDiagnosticPatterns
		|| !slopstudio::compilerCommandManifestFromPlan(qccPlan).diagnosticPatterns.isEmpty()) {
		return fail("Expected a custom program's patterns kept in its manifest, so a rerun reads its output alike, and a compiler's left to its profile.");
	}
	slopstudio::CompilerCommandRequest customVariant = customRequest;
	customVariant.userProgram = QStringLiteral("tools/gen.cmd");
	if (slopstudio::buildCompilerCommandPlan(customVariant).program != QDir(customFolder).filePath(QStringLiteral("tools/gen.cmd"))) {
		return fail("Expected a custom program path with a folder in it to be the working folder's.");
	}
#if defined(Q_OS_WIN)
	customVariant.userProgram = QStringLiteral("cmd");
#else
	customVariant.userProgram = QStringLiteral("sh");
#endif
	const slopstudio::CompilerCommandPlan pathPlan = slopstudio::buildCompilerCommandPlan(customVariant);
	if (!pathPlan.isRunnable() || !QFileInfo(pathPlan.program).isAbsolute() || QFileInfo(pathPlan.program).completeBaseName() != customVariant.userProgram) {
		return fail("Expected a bare custom program name that is not in the working folder to be found on PATH.");
	}
	customVariant.userProgram = QStringLiteral("slopstudio-no-such-program-for-the-test");
	const slopstudio::CompilerCommandPlan missingPlan = slopstudio::buildCompilerCommandPlan(customVariant);
	if (missingPlan.isRunnable() || !missingPlan.errors.isEmpty() || !joinContains(missingPlan.warnings, customVariant.userProgram)) {
		return fail("Expected a custom program nothing finds to leave a reviewable plan that cannot run, naming it.");
	}
	customVariant.userProgram.clear();
	if (slopstudio::buildCompilerCommandPlan(customVariant).errors.isEmpty()) {
		return fail("Expected a custom-program stage with no program to be an error.");
	}
	customVariant = customRequest;
	customVariant.userDiagnosticPatterns = {QStringLiteral("(unclosed")};
	if (slopstudio::buildCompilerCommandPlan(customVariant).errors.isEmpty()) {
		return fail("Expected a diagnostic pattern that is not a regular expression to be an error.");
	}
	customVariant = customRequest;
	customVariant.userOutputPaths.clear();
	customVariant.workingDirectory = QStringLiteral("not-made-yet");
	const slopstudio::CompilerCommandPlan noOutputPlan = slopstudio::buildCompilerCommandPlan(customVariant);
	if (noOutputPlan.expectedOutputKnown || !noOutputPlan.expectedOutputPath.isEmpty() || !joinContains(noOutputPlan.warnings, QStringLiteral("not-made-yet"))) {
		return fail("Expected a custom program with no outputs to declare no artifact, and a missing working folder to be named.");
	}

	// A bounded search finds the shallowest input, skipping build and VCS folders.
	if (!root.mkpath(QStringLiteral("search/.git/deep")) || !root.mkpath(QStringLiteral("search/b/c"))
		|| !writeTextFile(root.filePath(QStringLiteral("search/.git/deep/hidden.map")), "{}\n")
		|| !writeTextFile(root.filePath(QStringLiteral("search/b/c/deep.map")), "{}\n")
		|| !writeTextFile(root.filePath(QStringLiteral("search/b/shallow.map")), "{}\n")) {
		return fail("Expected search fixtures.");
	}
	slopstudio::CompilerProfileDescriptor qbspProfile;
	slopstudio::compilerProfileForId(QStringLiteral("slopmap2-bsp"), &qbspProfile);
	if (!slopstudio::findCompilerProfileInput(qbspProfile, {root.filePath(QStringLiteral("search"))}).endsWith(QStringLiteral("search/b/shallow.map"))
		|| !slopstudio::findCompilerProfileInput(qbspProfile, {root.filePath(QStringLiteral("search"))}, 2).isEmpty()) {
		return fail("Expected the input search to take the shallowest match, skip .git, and stop at its entry limit.");
	}

	slopstudio::CompilerCommandRequest unknownRequest;
	unknownRequest.profileId = QStringLiteral("unknown");
	const slopstudio::CompilerCommandPlan unknownPlan = slopstudio::buildCompilerCommandPlan(unknownRequest);
	if (unknownPlan.errors.isEmpty()) {
		return fail("Expected unknown profile error.");
	}

	return EXIT_SUCCESS;
}
