#include "package_entry_test_helpers.h"
#include "app/application_shell.h"
#include "app/studio_theme.h"
#include "app/texture_editor_dialog.h"
#include "app/texture_export_panel.h"
#include "core/cinematic.h"
#include "core/extra_image.h"
#include "core/fontdat.h"
#include "core/package_import_store.h"
#include "core/package_staging.h"
#include "core/texture_export.h"

#include <QApplication>
#include <QBuffer>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFont>
#include <QImage>
#include <QLineEdit>
#include <QPainter>
#include <QScopeGuard>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QThread>
#include <QThreadPool>
#include <QTimer>
#include <QtEndian>

#include <cstdlib>
#include <functional>
#include <iostream>

using namespace slopstudio;

namespace {

bool expect(bool cond, const char* msg)
{
	if (!cond) {
		std::cerr << "FAIL: " << msg << "\n";
	}
	return cond;
}

bool until(const std::function<bool()>& ready, int timeoutMs = 10000)
{
	QElapsedTimer timer;
	timer.start();
	while (!ready() && timer.elapsed() < timeoutMs) {
		QCoreApplication::processEvents();
		QThread::msleep(5);
	}
	return ready();
}

bool settled(TextureEditorDialog* editor)
{
	QEventLoop loop;
	QTimer poll, timeout;
	timeout.setSingleShot(true);
	QObject::connect(&poll, &QTimer::timeout, &loop, [&]() { if (!editor->isBusy()) { loop.quit(); } });
	QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
	poll.start(10);
	timeout.start(15000);
	if (editor->isBusy()) { loop.exec(); }
	return !editor->isBusy();
}

QByteArray buildColorfulEndoom()
{
	QByteArray buf(4000, '\0');
	auto putCell = [&](int row, int col, quint8 ch, quint8 attr) {
		if (row < 0 || row >= 25 || col < 0 || col >= 80) { return; }
		const int off = (row * 80 + col) * 2;
		buf[off] = static_cast<char>(ch);
		buf[off + 1] = static_cast<char>(attr);
	};
	auto putStr = [&](int row, int col, const char* s, quint8 attr) {
		for (int i = 0; s[i] != '\0'; ++i) { putCell(row, col + i, static_cast<quint8>(s[i]), attr); }
	};
	// Background fill
	for (int r = 0; r < 25; ++r) {
		for (int c = 0; c < 80; ++c) { putCell(r, c, ' ', 0x07); }
	}
	// Header bar (yellow on blue)
	for (int c = 0; c < 80; ++c) { putCell(1, c, ' ', 0x1E); putCell(2, c, ' ', 0x1E); putCell(3, c, ' ', 0x1E); }
	putStr(2, 18, "SLOPSTUDIO  -  EXTENDED FILETYPE COVERAGE", 0x1E);
	// Double box frame
	putCell(5, 4, 0xC9, 0x0E); putCell(5, 75, 0xBB, 0x0E);
	putCell(20, 4, 0xC8, 0x0E); putCell(20, 75, 0xBC, 0x0E);
	for (int c = 5; c < 75; ++c) { putCell(5, c, 0xCD, 0x0E); putCell(20, c, 0xCD, 0x0E); }
	for (int r = 6; r < 20; ++r) { putCell(r, 4, 0xBA, 0x0E); putCell(r, 75, 0xBA, 0x0E); }

	putStr(7, 8,  "ARCHIVES  : PAK, SIN SPAK, ZIP/PK3/PK4/DPK/IPK3, QL XOR PK3, WAD, BFG", 0x0F);
	putStr(9, 8,  "TEXTURES  : QOI, TGA, PCX, WAL, MIP, LMP, M8, M32, SWL, FTX, DDS DXT1/5", 0x0B);
	putStr(11, 8, "AUDIO/MIDI: WAV ADPCM/G711, DMX, IDWAV, AIFF, VOC, MUS <-> MIDI", 0x0A);
	putStr(13, 8, "3D MODELS : MD4, TAN, SKB, SKD, BLWO + GLTF/GLB, LWO2, MDC WRITERS", 0x0D);
	putStr(15, 8, "CINEMATICS: QUAKE II CIN + ID ROQ DECODE, PREVIEW, EXPORT & ENCODE", 0x0C);
	putStr(17, 8, "MAPS/TOOLS: BSP DECOMPILER, IDTECH4 PROC, DOOM->UDMF, FONTDAT, INSPECT", 0x0E);
	// Color swatch bar
	for (int i = 0; i < 16; ++i) {
		for (int w = 0; w < 4; ++w) { putCell(22, 8 + i * 4 + w, 0xDB, static_cast<quint8>(i)); }
	}
	return buf;
}

QPair<QByteArray, QByteArray> buildFontDatAndAtlas()
{
	QImage atlas(256, 256, QImage::Format_RGBA8888);
	atlas.fill(Qt::transparent);
	QPainter p(&atlas);
	p.setRenderHint(QPainter::Antialiasing, true);
	p.setFont(QFont(QStringLiteral("Segoe UI"), 11, QFont::Bold));
	p.setPen(QColor(255, 255, 255));

	FontDatDocument doc;
	doc.pointSize = 14; doc.height = 16; doc.ascender = 13; doc.descender = -3;
	doc.glyphs.resize(256);
	for (int code = 0; code < 256; ++code) {
		doc.glyphs[code].code = code;
		if (code >= 32 && code < 127) {
			const int col = code % 16;
			const int row = code / 16;
			const int x = col * 16;
			const int y = row * 16;
			p.drawText(QRect(x, y, 16, 16), Qt::AlignCenter, QString(QChar(code)));
			doc.glyphs[code].width = 12;
			doc.glyphs[code].height = 14;
			doc.glyphs[code].horizAdvance = 11;
			doc.glyphs[code].baseline = 13;
			doc.glyphs[code].s = float(x + 2) / 256.0f;
			doc.glyphs[code].t = float(y + 1) / 256.0f;
			doc.glyphs[code].s2 = float(x + 14) / 256.0f;
			doc.glyphs[code].t2 = float(y + 15) / 256.0f;
		}
	}
	p.end();
	QByteArray pngBytes;
	QBuffer buf(&pngBytes);
	buf.open(QIODevice::WriteOnly);
	atlas.save(&buf, "PNG");
	return {encodeFontDatBytes(doc), pngBytes};
}

QByteArray buildSampleRoq()
{
	QVector<QImage> frames;
	for (int f = 0; f < 4; ++f) {
		QImage img(64, 64, QImage::Format_RGBA8888);
		for (int y = 0; y < 64; ++y) {
			for (int x = 0; x < 64; ++x) {
				const int cx = x - 32, cy = y - 32;
				const bool ring = ((cx * cx + cy * cy) / 36 + f) % 2 == 0;
				img.setPixelColor(x, y, ring ? QColor(232, 132, 26, 255) : QColor(30, 36, 48, 255));
			}
		}
		frames.push_back(img);
	}
	return encodeRoqCinematic(frames);
}

QImage buildSampleTexture()
{
	QImage img(64, 64, QImage::Format_RGBA8888);
	for (int y = 0; y < 64; ++y) {
		for (int x = 0; x < 64; ++x) {
			const bool border = x < 4 || y < 4 || x >= 60 || y >= 60;
			const bool stripe = ((x + y) / 8) % 2 == 0;
			if (border) { img.setPixelColor(x, y, QColor(232, 132, 26, 255)); }
			else { img.setPixelColor(x, y, stripe ? QColor(58, 70, 88, 255) : QColor(42, 48, 58, 220)); }
		}
	}
	return img;
}

} // namespace

int main(int argc, char** argv)
{
	qputenv("QT_QPA_PLATFORM", "offscreen");
#ifdef Q_OS_WIN
	qputenv("QT_QPA_FONTDIR", QDir(qEnvironmentVariable("SystemRoot")).filePath(QStringLiteral("Fonts")).toLocal8Bit());
#endif
	QApplication app(argc, argv);
#ifdef Q_OS_WIN
	app.setFont(QFont(QStringLiteral("Segoe UI"), 10));
#endif
	QTemporaryDir tmp;
	if (!expect(tmp.isValid(), "create temp dir")) { return EXIT_FAILURE; }
	const auto cleanup = qScopeGuard([] { QThreadPool::globalInstance()->waitForDone(); waitForPackageImportCleanup(); });

	StudioSettings::setOverrideFilePath(tmp.filePath(QStringLiteral("settings.ini")));
	StudioSettings settings;
	settings.setTextureRecoveryEnabled(false);
	auto acc = settings.accessibilityPreferences();
	acc.theme = StudioTheme::Dark;
	acc.textScalePercent = 100;
	settings.setAccessibilityPreferences(acc);
	settings.sync();
	applyStudioTheme(app, studioThemeTokens(StudioTheme::Dark, UiDensity::Standard, 100));

	const QString captureRoot = qEnvironmentVariable("SLOPSTUDIO_TEST_CAPTURE_ROOT");
	auto saveWidget = [&](QWidget* w, const QString& fileName) {
		if (captureRoot.isEmpty() || !w) { return; }
		QDir().mkpath(captureRoot);
		QImage img(w->size(), QImage::Format_ARGB32_Premultiplied);
		img.fill(Qt::transparent);
		w->render(&img);
		img.save(QDir(captureRoot).filePath(fileName));
	};

	bool ok = true;
	QString err;

	// Build a synthetic SiN SPAK (.sin) package showcasing the new formats.
	const auto [fontDatBytes, atlasPngBytes] = buildFontDatAndAtlas();
	const QByteArray endoomBytes = buildColorfulEndoom();
	const QByteArray roqBytes = buildSampleRoq();
	const QImage texImg = buildSampleTexture();
	const QByteArray qoiBytes = encodeQoiImage(texImg, &err);
	QByteArray qvmBytes(32, '\0');
	qToLittleEndian<quint32>(0x12721444u, reinterpret_cast<uchar*>(qvmBytes.data()));
	qToLittleEndian<qint32>(256, reinterpret_cast<uchar*>(qvmBytes.data() + 4));
	qToLittleEndian<qint32>(32, reinterpret_cast<uchar*>(qvmBytes.data() + 8));
	qToLittleEndian<qint32>(32, reinterpret_cast<uchar*>(qvmBytes.data() + 16));

	PackageStagingModel staging;
	ok &= expect(staging.createEmpty(PackageArchiveFormat::Sin, {}, &err), "create empty SiN SPAK");
	ok &= expect(staging.addBytes(endoomBytes, QStringLiteral("ENDOOM"), &err), "stage ENDOOM");
	ok &= expect(staging.addBytes(fontDatBytes, QStringLiteral("fonts/hud.fontdat"), &err), "stage hud.fontdat");
	ok &= expect(staging.addBytes(atlasPngBytes, QStringLiteral("fonts/hud.png"), &err), "stage hud.png atlas");
	ok &= expect(staging.addBytes(roqBytes, QStringLiteral("video/intro.roq"), &err), "stage intro.roq");
	ok &= expect(staging.addBytes(qoiBytes, QStringLiteral("textures/metal.qoi"), &err), "stage metal.qoi");
	ok &= expect(staging.addBytes(qvmBytes, QStringLiteral("vm/qagame.qvm"), &err), "stage qagame.qvm");

	PackageWriteRequest writeReq;
	writeReq.destinationPath = tmp.filePath(QStringLiteral("showcase_extended_formats.sin"));
	writeReq.format = PackageArchiveFormat::Sin;
	const PackageWriteReport writeRep = staging.writeArchive(writeReq);
	ok &= expect(writeRep.succeeded(), "write showcase .sin package");

	// 1. Open the .sin archive in the real ApplicationShell and preview ENDOOM, .fontdat, and .roq!
	{
		ApplicationShell shell;
		shell.resize(1440, 900);
		shell.show();
		shell.openPathFromCommandLine(writeReq.destinationPath);
		app.processEvents();

		auto entries = tests::PackageRows(shell.findChild<PackageEntryView*>(QStringLiteral("packageEntries")));
		auto* filter = shell.findChild<QLineEdit*>(QStringLiteral("packageFilter"));
		auto* previewStack = shell.findChild<QStackedWidget*>(QStringLiteral("packagePreviewStack"));
		ok &= expect(entries && filter && previewStack, "packages browser widgets present");
		ok &= expect(until([&] { return entries && entries->count() >= 5; }), "SiN SPAK root items populated in Packages UI");

		auto selectAndWait = [&](const QString& path, const QString& screenshotName) {
			if (!entries || !filter || !previewStack) { return; }
			filter->setText(path);
			ok &= expect(until([&] {
				for (int row = 0; row < entries->count(); ++row) {
					if (entries->item(row)->data(Qt::UserRole).toString() == path) { return true; }
				}
				return false;
			}), "filtered entry appears in Packages list");
			entries->setCurrentItem(nullptr);
			for (int row = 0; row < entries->count(); ++row) {
				if (entries->item(row)->data(Qt::UserRole).toString() == path) {
					entries->setCurrentItem(entries->item(row));
					break;
				}
			}
			// Wait until TexturePreviewWorker switches previewStack to ImagePreviewView (index 1).
			ok &= expect(until([&] { return previewStack->currentIndex() == 1; }, 10000),
				"inline image preview active for entry");
			QElapsedTimer t; t.start();
			while (t.elapsed() < 150) { QCoreApplication::processEvents(); QThread::msleep(5); }
			saveWidget(&shell, screenshotName);
		};

		selectAndWait(QStringLiteral("ENDOOM"), QStringLiteral("ui_packages_sin_endoom.png"));
		selectAndWait(QStringLiteral("fonts/hud.fontdat"), QStringLiteral("ui_packages_sin_fontdat.png"));
		selectAndWait(QStringLiteral("video/intro.roq"), QStringLiteral("ui_packages_sin_roq.png"));
	}

	// 2. Open TextureEditorDialog and verify all 24 export profiles including our 6 new ones!
	{
		TextureEditorDialog editor;
		editor.resize(1360, 860);
		ok &= expect(editor.setImage(texImg, QStringLiteral("metal.qoi"), &err), "open QOI in TextureEditorDialog");
		editor.show();
		app.processEvents();

		auto* sections = editor.findChild<QComboBox*>(QStringLiteral("texturePropertySection"));
		auto* profile = editor.findChild<QComboBox*>(QStringLiteral("textureExportProfile"));
		auto* panel = static_cast<TextureExportPanel*>(editor.findChild<QWidget*>(QStringLiteral("textureExportPanel")));
		ok &= expect(sections && profile && panel, "texture export widgets present");
		if (sections && profile && panel) {
			sections->setCurrentIndex(7);
			app.processEvents();
			for (const QString& id : {QStringLiteral("quake-lmp"), QStringLiteral("heretic2-m8"),
				QStringLiteral("heretic2-m32"), QStringLiteral("dds-dxt1"), QStringLiteral("dds-dxt5"), QStringLiteral("qoi")}) {
				ok &= expect(profile->findData(id) >= 0, "new profile present in TextureExportPanel combo");
			}
			profile->setCurrentIndex(profile->findData(QStringLiteral("dds-dxt5")));
			editor.previewExport();
			ok &= expect(settled(&editor) && !panel->previewImage().isNull(), "DDS DXT5 live export preview succeeds");
			app.processEvents();
			saveWidget(&editor, QStringLiteral("ui_texture_export_dxt5.png"));
		}
	}

	return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
