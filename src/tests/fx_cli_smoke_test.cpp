#include "cli/fx.h"
#include "tests/render_test_support.h"

#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QTemporaryDir>

#include <iostream>

namespace {

bool expect(bool condition, const char* message)
{
	if (!condition) {
		std::cerr << "FAIL: " << message << '\n';
		return false;
	}
	return true;
}

} // namespace

int main(int argc, char** argv)
{
	QGuiApplication app(argc, argv);
	bool ok = true;

	QTemporaryDir tmp;
	ok &= expect(tmp.isValid(), "Temporary directory required.");

	// 1. `fx templates`
	{
		const auto r = slopstudio::cli::runFxCommand(QStringLiteral("templates"), {QStringLiteral("fx"), QStringLiteral("templates")});
		ok &= expect(r.exitCode == 0, "fx templates should succeed.");
		ok &= expect(r.payload.value(QStringLiteral("templates")).toArray().size() >= 6, "fx templates should list all 6+ templates.");
	}

	// 2. `fx new`
	const QString bsePath = tmp.filePath(QStringLiteral("effects/blaster.fx"));
	QDir().mkpath(QFileInfo(bsePath).absolutePath());
	{
		const auto r = slopstudio::cli::runFxCommand(QStringLiteral("new"),
			{QStringLiteral("fx"), QStringLiteral("new"), QStringLiteral("--template"), QStringLiteral("q4-blaster-impact"),
				QStringLiteral("--name"), QStringLiteral("effects/test/blaster"), QStringLiteral("--output"), bsePath});
		ok &= expect(r.exitCode == 0 && QFileInfo::exists(bsePath), "fx new should write the BSE script.");
	}

	// 3. `fx list`
	{
		const auto r = slopstudio::cli::runFxCommand(QStringLiteral("list"), {QStringLiteral("fx"), QStringLiteral("list"), bsePath});
		ok &= expect(r.exitCode == 0 && r.payload.value(QStringLiteral("count")).toInt() == 1, "fx list should find the written effect.");
	}

	// 4. `fx inspect`
	{
		const auto r = slopstudio::cli::runFxCommand(QStringLiteral("inspect"), {QStringLiteral("fx"), QStringLiteral("inspect"), bsePath});
		ok &= expect(r.exitCode == 0 && r.payload.value(QStringLiteral("stageCount")).toInt() >= 4, "fx inspect should report stages.");
	}

	// 5. `fx validate`
	{
		const auto r = slopstudio::cli::runFxCommand(QStringLiteral("validate"), {QStringLiteral("fx"), QStringLiteral("validate"), bsePath});
		ok &= expect(r.exitCode == 0 && r.payload.value(QStringLiteral("errors")).toInt() == 0, "fx validate should pass on clean template.");
	}

	// 6. `fx graph`
	{
		const auto r = slopstudio::cli::runFxCommand(QStringLiteral("graph"), {QStringLiteral("fx"), QStringLiteral("graph"), bsePath});
		ok &= expect(r.exitCode == 0 && r.payload.value(QStringLiteral("nodeCount")).toInt() >= 6, "fx graph should return node graph JSON.");
	}

	// 7. `fx edit`
	const QString editedPath = tmp.filePath(QStringLiteral("effects/blaster_edited.fx"));
	{
		const QString editsJson = QStringLiteral(R"([{"edit":"add-stage","stageKind":"electricity","value":"cli_arc"}])");
		const auto r = slopstudio::cli::runFxCommand(QStringLiteral("edit"),
			{QStringLiteral("fx"), QStringLiteral("edit"), bsePath, QStringLiteral("--edits"), editsJson, QStringLiteral("--output"), editedPath});
		ok &= expect(r.exitCode == 0 && QFileInfo::exists(editedPath), "fx edit should apply JSON graph edit and save.");
		const auto inspectEdited = slopstudio::cli::runFxCommand(QStringLiteral("inspect"),
			{QStringLiteral("fx"), QStringLiteral("inspect"), editedPath});
		ok &= expect(inspectEdited.payload.value(QStringLiteral("stageCount")).toInt() >= 7, "Edited FX should contain added stage.");
	}

	// 8. `fx convert`
	const QString efxPath = tmp.filePath(QStringLiteral("effects/blaster.efx"));
	{
		const auto r = slopstudio::cli::runFxCommand(QStringLiteral("convert"),
			{QStringLiteral("fx"), QStringLiteral("convert"), editedPath, QStringLiteral("--to"), QStringLiteral("raven-efx"),
				QStringLiteral("--output"), efxPath});
		ok &= expect(r.exitCode == 0 && QFileInfo::exists(efxPath), "fx convert should convert BSE to Raven EFX.");
		const auto inspectEfx = slopstudio::cli::runFxCommand(QStringLiteral("inspect"),
			{QStringLiteral("fx"), QStringLiteral("inspect"), efxPath});
		ok &= expect(inspectEfx.exitCode == 0 && inspectEfx.payload.value(QStringLiteral("system")).toString() == QStringLiteral("raven-efx"),
			"Converted Raven EFX file should parse cleanly as raven-efx.");
	}

	// 9. `fx render` (when GPU renderer is available)
	const int noRenderer = slopstudio::test_support::exitCodeWithoutRenderer("fx_cli_smoke_test");
	if (noRenderer < 0) {
		const QString pngPath = tmp.filePath(QStringLiteral("blaster_3d.png"));
		const auto r = slopstudio::cli::runFxCommand(QStringLiteral("render"),
			{QStringLiteral("fx"), QStringLiteral("render"), editedPath, QStringLiteral("--time"), QStringLiteral("0.25"),
				QStringLiteral("--size"), QStringLiteral("320x200"), QStringLiteral("--output"), pngPath});
		ok &= expect(r.exitCode == 0 && QFileInfo::exists(pngPath), "fx render should output a 3D PNG.");
		const QImage img(pngPath);
		ok &= expect(!img.isNull() && img.width() == 320 && img.height() == 200, "Rendered PNG should be valid 320x200.");
	}

	// 10. Usage errors on missing arguments.
	{
		const auto r = slopstudio::cli::runFxCommand(QStringLiteral("inspect"), {QStringLiteral("fx"), QStringLiteral("inspect")});
		ok &= expect(r.exitCode == 2, "fx inspect with no source path should return usage exit code 2.");
	}

	if (!ok) {
		return 1;
	}
	std::cout << "fx_cli_smoke_test passed.\n";
	return 0;
}
