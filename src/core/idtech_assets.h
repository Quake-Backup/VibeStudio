#pragma once

#include <QByteArray>
#include <QImage>
#include <QString>
#include <QStringList>

namespace slopstudio {

struct IdTechAssetInspection {
	bool recognized = false;
	QString formatId;
	QString formatName;
	QString title;
	QString summary;
	QStringList detailLines;
	QImage previewImage;
	QString error;
};

[[nodiscard]] bool isEndoomPath(const QString& virtualPath);
[[nodiscard]] QImage renderEndoomImage(const QByteArray& bytes, QString* plainText = nullptr);
[[nodiscard]] bool isKnownIdTechBinaryAssetPath(const QString& virtualPath);
[[nodiscard]] IdTechAssetInspection inspectIdTechAssetBytes(const QString& virtualPath, const QByteArray& bytes, quint64 totalBytes = 0);

} // namespace slopstudio
