#pragma once

// Quake Live Beta XOR-obfuscated PK3 stream helpers.
//
// Format reference: PakFu `src/zip/quakelive_pk3_crypto.{h,cpp}` at revision
// 13111e4c07513548a29fd7eb74fc9d004c44aa59 (GPL-3.0), which derives the
// 1024-byte repeating XOR table from Luigi Auriemma's `quakelivedec.c`
// (GPL-2.0-or-later). See `docs/CREDITS.md`.

#include <QByteArray>
#include <QIODevice>

namespace slopstudio {

// True when the first four bytes XOR-decoded at stream offset 0 match a ZIP
// local file, central directory, end-of-central-directory, or data descriptor
// signature (`PK\x03\x04`, `PK\x05\x06`, or `PK\x07\x08`).
[[nodiscard]] bool looksLikeQuakeLiveEncryptedZip(const QByteArray& prefix);

// Symmetric XOR transform applied in place at `streamOffset` bytes from the
// start of the PK3 stream.
void xorQuakeLiveBytes(char* data, qsizetype length, qint64 streamOffset);

// Random-access, read-only QIODevice adapter that XOR-transforms bytes from an
// already-open underlying random-access QIODevice (such as PackageContentDevice)
// without writing temporary files.
class QuakeLiveXorDevice final : public QIODevice {
public:
	explicit QuakeLiveXorDevice(QIODevice* source);

	bool open(OpenMode mode = QIODevice::ReadOnly) override;
	void close() override;
	bool seek(qint64 position) override;
	[[nodiscard]] qint64 size() const override;
	[[nodiscard]] qint64 bytesAvailable() const override;

protected:
	qint64 readData(char* data, qint64 maximum) override;
	qint64 writeData(const char*, qint64) override;

private:
	QIODevice* m_source = nullptr;
	qint64 m_offset = 0;
};

} // namespace slopstudio
