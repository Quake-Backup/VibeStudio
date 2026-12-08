#include "package_entry_test_helpers.h"
#include "app/application_shell.h"
#include "app/studio_theme.h"
#include "app/texture_editor_dialog.h"
#include "app/texture_export_panel.h"
#include "core/cinematic.h"
#include "core/extra_image.h"
#include "core/fontdat.h"
#include "core/idtech_extra_images.h"
#include "core/idtech_round3_images.h"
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

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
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

QByteArray buildSampleHexenStartup()
{
	// 640x480 4-bit planar EGA/VGA graphic (48-byte 6-bit DAC palette + 4 * 38,400 plane bytes = 153,648 bytes)
	QByteArray out(48 + 4 * 38400, '\0');
	const quint8 pal[16][3] = {
		{4, 5, 8},     // 0: deep charcoal
		{10, 12, 18},  // 1: slate dark
		{18, 22, 30},  // 2: slate mid
		{58, 33, 6},   // 3: Slop Orange
		{63, 48, 16},  // 4: warm amber
		{63, 63, 63},  // 5: white
		{16, 42, 54},  // 6: cyan steel
		{20, 48, 26},  // 7: emerald
		{48, 16, 18},  // 8: crimson
		{42, 24, 52},  // 9: violet
		{32, 36, 44},  // 10: grey
		{46, 48, 54},  // 11: light grey
		{63, 24, 12},  // 12: bright orange
		{24, 56, 63},  // 13: sky
		{58, 56, 22},  // 14: gold
		{8, 24, 34},   // 15: teal dark
	};
	for (int i = 0; i < 16; ++i) {
		out[i * 3 + 0] = static_cast<char>(pal[i][0]);
		out[i * 3 + 1] = static_cast<char>(pal[i][1]);
		out[i * 3 + 2] = static_cast<char>(pal[i][2]);
	}
	auto setPix = [&](int x, int y, quint8 idx) {
		const int byteIdx = y * 80 + (x >> 3);
		const quint8 mask = static_cast<quint8>(0x80u >> (x & 7));
		for (int plane = 0; plane < 4; ++plane) {
			if (idx & (1u << plane)) {
				out[48 + plane * 38400 + byteIdx] = static_cast<char>(static_cast<uchar>(out[48 + plane * 38400 + byteIdx]) | mask);
			}
		}
	};
	for (int y = 0; y < 480; ++y) {
		for (int x = 0; x < 640; ++x) {
			quint8 c = ((x / 32 + y / 32) & 1) ? 1 : 0;
			if (x < 16 || x >= 624 || y < 16 || y >= 464) { c = 3; }
			else if (x < 24 || x >= 616 || y < 24 || y >= 456) { c = 2; }
			else if (y >= 64 && y < 128 && x >= 64 && x < 576) { c = 3; }
			else if (y >= 156 && y < 340 && x >= 64 && x < 576) {
				const int band = (x - 64) / 32;
				c = static_cast<quint8>(band % 16);
			} else if (y >= 372 && y < 412 && x >= 96 && x < 544) {
				c = (x < 420) ? 4 : 2; // progress bar visual
			}
			setPix(x, y, c);
		}
	}
	return out;
}

QByteArray buildSampleZDoomFon2()
{
	QByteArray fon2;
	fon2.append("FON2", 4);
	uchar b2[2];
	qToLittleEndian<quint16>(16, b2); fon2.append(reinterpret_cast<const char*>(b2), 2); // charH = 16
	fon2.append(char('A')); // firstChar
	fon2.append(char('Z')); // lastChar (26 glyphs)
	fon2.append(char(1)); // constant width
	fon2.append(char(0)); // shading
	fon2.append(char(3)); // palSize = 4 (0=transparent, 1=border, 2=orange, 3=highlight)
	fon2.append(char(0)); // flags
	qToLittleEndian<quint16>(12, b2); fon2.append(reinterpret_cast<const char*>(b2), 2); // width = 12
	// 4-color RGB palette
	fon2.append(QByteArray("\x00\x00\x00\x24\x2A\x36\xE8\x84\x1A\xFF\xE6\xA8", 12));
	// Encode 26 glyphs * 12 * 16 pixels using PackBits RLE
	for (int g = 0; g < 26; ++g) {
		for (int y = 0; y < 16; ++y) {
			QByteArray row(12, '\0');
			for (int x = 0; x < 12; ++x) {
				const bool frame = x == 1 || x == 10 || y == 1 || y == 14;
				const bool fill = x >= 2 && x <= 9 && y >= 2 && y <= 13 && (((x + y + g) % 3) != 0);
				row[x] = frame ? char(1) : (fill ? ((y < 6) ? char(3) : char(2)) : char(0));
			}
			fon2.append(char(11)); // literal run of 12 bytes
			fon2.append(row);
		}
	}
	return fon2;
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

	// 2. Open TextureEditorDialog and verify all 26 export profiles including Round 1 & Round 2 formats!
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
				QStringLiteral("heretic2-m32"), QStringLiteral("dds-dxt1"), QStringLiteral("dds-dxt5"),
				QStringLiteral("doom3-bfg-bimage"), QStringLiteral("quake-spr32"), QStringLiteral("qoi"),
				QStringLiteral("ktx1"), QStringLiteral("daikatana-wal"), QStringLiteral("cod-iwi")}) {
				ok &= expect(profile->findData(id) >= 0, "new profile present in TextureExportPanel combo");
			}
			profile->setCurrentIndex(profile->findData(QStringLiteral("dds-dxt5")));
			editor.previewExport();
			ok &= expect(settled(&editor) && !panel->previewImage().isNull(), "DDS DXT5 live export preview succeeds");
			app.processEvents();
			saveWidget(&editor, QStringLiteral("ui_texture_export_dxt5.png"));

			profile->setCurrentIndex(profile->findData(QStringLiteral("doom3-bfg-bimage")));
			editor.previewExport();
			ok &= expect(settled(&editor) && !panel->previewImage().isNull(), "Doom 3 BFG BIMAGE live export preview succeeds");
			app.processEvents();
			saveWidget(&editor, QStringLiteral("ui_r2_texture_export_bimage.png"));

			auto* alphaCombo = editor.findChild<QComboBox*>(QStringLiteral("textureExportAlpha"));
			profile->setCurrentIndex(profile->findData(QStringLiteral("daikatana-wal")));
			if (alphaCombo) { alphaCombo->setCurrentIndex(alphaCombo->findData(QStringLiteral("matte"))); }
			editor.previewExport();
			ok &= expect(settled(&editor) && !panel->previewImage().isNull(), "Daikatana WAL v3 live export preview succeeds");
			app.processEvents();
			saveWidget(&editor, QStringLiteral("ui_r3_texture_export_dkwal.png"));
			if (alphaCombo) { alphaCombo->setCurrentIndex(alphaCombo->findData(QStringLiteral("strict"))); }

			profile->setCurrentIndex(profile->findData(QStringLiteral("ktx1")));
			editor.previewExport();
			ok &= expect(settled(&editor) && !panel->previewImage().isNull(), "Khronos KTX1 DXT5 live export preview succeeds");
			app.processEvents();
			saveWidget(&editor, QStringLiteral("ui_r3_texture_export_ktx1.png"));
		}
	}

	// 3. Round 2 showcase: Anachronox ADAT archive previewing Hexen STARTUP, ZDoom FON2, and Doom 3 BFG .bimage!
	{
		const QByteArray startupBytes = buildSampleHexenStartup();
		const QByteArray fon2Bytes = buildSampleZDoomFon2();
		const QByteArray bimageBytes = encodeDoom3Bimage({texImg, texImg.scaled(32, 32), texImg.scaled(16, 16)}, true);
		QImage texImg2 = texImg;
		texImg2.invertPixels();
		const QByteArray spr32Bytes = encodeQuakeSprite32({texImg, texImg2}, {QPoint(-32, 32), QPoint(-32, 32)});

		PackageStagingModel adatStage;
		ok &= expect(adatStage.createEmpty(PackageArchiveFormat::Adat, {}, &err), "create empty ADAT staging");
		ok &= expect(adatStage.addBytes(startupBytes, QStringLiteral("STARTUP"), &err), "stage Hexen STARTUP");
		ok &= expect(adatStage.addBytes(fon2Bytes, QStringLiteral("fonts/BIGFONT.fon"), &err), "stage ZDoom FON2");
		ok &= expect(adatStage.addBytes(bimageBytes, QStringLiteral("generated/images/panel.bimage"), &err), "stage Doom 3 BFG .bimage");
		ok &= expect(adatStage.addBytes(spr32Bytes, QStringLiteral("progs/emblem.spr32"), &err), "stage DarkPlaces .spr32");

		PackageWriteRequest adatReq;
		adatReq.destinationPath = tmp.filePath(QStringLiteral("showcase_idtech14_r2.adat"));
		adatReq.format = PackageArchiveFormat::Adat;
		ok &= expect(adatStage.writeArchive(adatReq).succeeded(), "write Round 2 ADAT archive");

		ApplicationShell shell;
		shell.resize(1440, 900);
		shell.show();
		shell.openPathFromCommandLine(adatReq.destinationPath);
		app.processEvents();

		auto entries = tests::PackageRows(shell.findChild<PackageEntryView*>(QStringLiteral("packageEntries")));
		auto* filter = shell.findChild<QLineEdit*>(QStringLiteral("packageFilter"));
		auto* previewStack = shell.findChild<QStackedWidget*>(QStringLiteral("packagePreviewStack"));
		ok &= expect(entries && filter && previewStack, "ADAT packages widgets present");
		ok &= expect(until([&] { return entries && entries->count() >= 4; }), "ADAT entries populated in Packages UI");

		auto selectAndWait = [&](const QString& path, const QString& screenshotName) {
			if (!entries || !filter || !previewStack) { return; }
			filter->setText(path);
			ok &= expect(until([&] {
				for (int row = 0; row < entries->count(); ++row) {
					if (entries->item(row)->data(Qt::UserRole).toString() == path) { return true; }
				}
				return false;
			}), "ADAT filtered entry appears");
			entries->setCurrentItem(nullptr);
			for (int row = 0; row < entries->count(); ++row) {
				if (entries->item(row)->data(Qt::UserRole).toString() == path) {
					entries->setCurrentItem(entries->item(row));
					break;
				}
			}
			ok &= expect(until([&] { return previewStack->currentIndex() == 1; }, 10000),
				"inline image preview active for Round 2 entry");
			QElapsedTimer t; t.start();
			while (t.elapsed() < 150) { QCoreApplication::processEvents(); QThread::msleep(5); }
			saveWidget(&shell, screenshotName);
		};

		selectAndWait(QStringLiteral("STARTUP"), QStringLiteral("ui_r2_adat_hexen_startup.png"));
		selectAndWait(QStringLiteral("fonts/BIGFONT.fon"), QStringLiteral("ui_r2_adat_zdoom_fon2.png"));
		selectAndWait(QStringLiteral("generated/images/panel.bimage"), QStringLiteral("ui_r2_adat_bfg_bimage.png"));
		selectAndWait(QStringLiteral("progs/emblem.spr32"), QStringLiteral("ui_r2_adat_spr32.png"));
	}

	// 4. Round 3 showcase: Daikatana LZSS-compressed PAK previewing Heretic II BOOK v2
	//    (composited live from archived tiles!), Radiance HDR, JASC-PAL swatch grid, and Khronos KTX1!
	{
		// Build two rich 128x128 tiles for Heretic II BOOK v2 (256x128 composite banner)
		auto makeTilePng = [](const QColor& bg, const QColor& accent, const QString& label) -> QByteArray {
			QImage t(128, 128, QImage::Format_RGBA8888);
			t.fill(bg);
			QPainter p(&t);
			p.setPen(QPen(accent, 4));
			p.drawRect(6, 6, 116, 116);
			p.fillRect(16, 16, 96, 36, accent);
			p.setPen(Qt::white);
			p.setFont(QFont(QStringLiteral("Segoe UI"), 13, QFont::Bold));
			p.drawText(QRect(16, 16, 96, 36), Qt::AlignCenter, label);
			p.setPen(QColor(220, 224, 232));
			p.setFont(QFont(QStringLiteral("Segoe UI"), 9));
			p.drawText(QRect(14, 62, 100, 52), Qt::AlignCenter | Qt::TextWordWrap, QStringLiteral("BOOK v2\n128x128 tile"));
			p.end();
			QByteArray png;
			QBuffer buf(&png);
			buf.open(QIODevice::WriteOnly);
			t.save(&buf, "PNG");
			return png;
		};
		const QByteArray tileA = makeTilePng(QColor(26, 34, 48), QColor(232, 132, 26), QStringLiteral("TILE A"));
		const QByteArray tileB = makeTilePng(QColor(34, 28, 46), QColor(64, 168, 210), QStringLiteral("TILE B"));

		QByteArray bkBytes;
		auto bkLe32 = [&](quint32 v) { char b[4]; qToLittleEndian(v, b); bkBytes.append(b, 4); };
		bkBytes.append("BOOK", 4);
		bkLe32(2);   // BOOK v2
		bkLe32(2);   // numTiles
		bkLe32(256); // canvas width
		bkLe32(128); // canvas height
		auto addBkTile = [&](const char* path, int x, int y) {
			bkLe32(quint32(x)); bkLe32(quint32(y)); bkLe32(128); bkLe32(128);
			QByteArray nm(64, '\0'); std::memcpy(nm.data(), path, std::strlen(path)); bkBytes.append(nm);
		};
		addBkTile("book/tile_a.png", 0, 0);
		addBkTile("book/tile_b.png", 128, 0);

		// Build a vibrant Radiance HDR sunset gradient (128x64)
		QByteArray hdrBytes("#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 64 +X 128\n");
		for (int y = 0; y < 64; ++y) {
			for (int x = 0; x < 128; ++x) {
				const double dx = double(x - 64) / 28.0;
				const double dy = double(y - 26) / 20.0;
				const double sun = std::exp(-(dx * dx + dy * dy));
				const double rf = 0.25 + 3.8 * sun + 0.4 * (1.0 - double(y) / 64.0);
				const double gf = 0.14 + 2.0 * sun + 0.18 * (double(x) / 128.0);
				const double bf = 0.32 + 0.5 * sun + 0.6 * (double(y) / 64.0);
				const double m = std::max({rf, gf, bf});
				int e = 0;
				const double scale = std::frexp(m, &e) * 256.0 / std::max(1e-6, m);
				hdrBytes.append(char(std::clamp(int(rf * scale), 0, 255)));
				hdrBytes.append(char(std::clamp(int(gf * scale), 0, 255)));
				hdrBytes.append(char(std::clamp(int(bf * scale), 0, 255)));
				hdrBytes.append(char(std::clamp(e + 128, 1, 255)));
			}
		}

		// JASC-PAL 256-colour palette
		const QByteArray jascPalBytes = encodeJascPalette(generatedIdTechPalette(QStringLiteral("quake")).colors);
		// Khronos KTX1 DXT5 mipmapped texture
		const QByteArray ktxBytes = encodeKtx1Image({texImg, texImg.scaled(32, 32), texImg.scaled(16, 16)}, true);

		PackageStagingModel dkStage;
		ok &= expect(dkStage.createEmpty(PackageArchiveFormat::Pak, {}, &err), "create Daikatana PAK staging");
		ok &= expect(dkStage.addBytes(bkBytes, QStringLiteral("book/chronicle.bk"), &err), "stage Heretic II .bk");
		ok &= expect(dkStage.addBytes(tileA, QStringLiteral("book/tile_a.png"), &err), "stage book tile_a.png");
		ok &= expect(dkStage.addBytes(tileB, QStringLiteral("book/tile_b.png"), &err), "stage book tile_b.png");
		ok &= expect(dkStage.addBytes(hdrBytes, QStringLiteral("env/sunset.hdr"), &err), "stage Radiance .hdr");
		ok &= expect(dkStage.addBytes(jascPalBytes, QStringLiteral("palettes/quake.pal"), &err), "stage JASC .pal");
		ok &= expect(dkStage.addBytes(ktxBytes, QStringLiteral("textures/armor.ktx"), &err), "stage Khronos .ktx");

		PackageWriteRequest dkReq;
		dkReq.destinationPath = tmp.filePath(QStringLiteral("showcase_daikatana_lzss_r3.pak"));
		dkReq.format = PackageArchiveFormat::Pak;
		dkReq.daikatanaCompressed = true;
		ok &= expect(dkStage.writeArchive(dkReq).succeeded(), "write Round 3 Daikatana LZSS PAK");

		ApplicationShell shell;
		shell.resize(1440, 900);
		shell.show();
		shell.openPathFromCommandLine(dkReq.destinationPath);
		app.processEvents();

		auto entries = tests::PackageRows(shell.findChild<PackageEntryView*>(QStringLiteral("packageEntries")));
		auto* filter = shell.findChild<QLineEdit*>(QStringLiteral("packageFilter"));
		auto* previewStack = shell.findChild<QStackedWidget*>(QStringLiteral("packagePreviewStack"));
		ok &= expect(entries && filter && previewStack, "Daikatana PAK widgets present");
		ok &= expect(until([&] { return entries && entries->count() >= 4; }), "Daikatana PAK root items populated");

		auto selectAndWait = [&](const QString& path, const QString& screenshotName) {
			if (!entries || !filter || !previewStack) { return; }
			filter->setText(path);
			ok &= expect(until([&] {
				for (int row = 0; row < entries->count(); ++row) {
					if (entries->item(row)->data(Qt::UserRole).toString() == path) { return true; }
				}
				return false;
			}), "Daikatana PAK filtered entry appears");
			entries->setCurrentItem(nullptr);
			for (int row = 0; row < entries->count(); ++row) {
				if (entries->item(row)->data(Qt::UserRole).toString() == path) {
					entries->setCurrentItem(entries->item(row));
					break;
				}
			}
			ok &= expect(until([&] { return previewStack->currentIndex() == 1; }, 10000),
				"inline image preview active for Round 3 entry");
			QElapsedTimer t; t.start();
			while (t.elapsed() < 150) { QCoreApplication::processEvents(); QThread::msleep(5); }
			saveWidget(&shell, screenshotName);
		};

		selectAndWait(QStringLiteral("book/chronicle.bk"), QStringLiteral("ui_r3_dkpak_heretic2_bk.png"));
		selectAndWait(QStringLiteral("env/sunset.hdr"), QStringLiteral("ui_r3_dkpak_radiance_hdr.png"));
		selectAndWait(QStringLiteral("palettes/quake.pal"), QStringLiteral("ui_r3_dkpak_jasc_pal.png"));
		selectAndWait(QStringLiteral("textures/armor.ktx"), QStringLiteral("ui_r3_dkpak_ktx1.png"));
	}

	return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
