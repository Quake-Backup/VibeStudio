#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace slopstudio::cli {

struct FxCliResult {
	int exitCode = 0;
	QString error;
	QJsonObject payload;
	QStringList lines;
};

// `fx <action>`: list, inspect, validate, render, graph, edit, convert,
// templates and new, sharing core/fx_* with the Effects Studio page.
[[nodiscard]] FxCliResult runFxCommand(const QString& action, const QStringList& arguments);
[[nodiscard]] QStringList fxCommandActions();

} // namespace slopstudio::cli
