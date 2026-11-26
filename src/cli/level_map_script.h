#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace slopstudio::cli {

struct LevelMapScriptCliResult {
	int exitCode = 0;
	QString error;
	QJsonObject payload;
	QStringList lines;
};

// idTech4 map scripts (core/level_map_script.h).
//
// map script <map>: the report the Levels page shows: the map's script
// (maps/x/y.script beside maps/x/y.map, or --script FILE), its functions,
// every call key of every entity resolved to a function or reported missing,
// the entities the script names, and the issues. --include-script FILE
// (repeatable) and --script-folder DIR add scripts the map's script is
// compiled with; its #include lines are read from the map's game folder when
// they exist there.
//
// map script-add-function <map> <name>: adds `void name() { }` to the map's
// script (into namespace ns for ns::name, creating it when needed), written to
// --output with --dry-run and --overwrite as other map commands are. Nothing
// changes when the program already has the function.
//
// map script-new <map>: a new script for the map (namespace map_<name> with
// an empty main) written to --output, and the worldspawn key that runs it.
LevelMapScriptCliResult runLevelMapScript(const QStringList& arguments);

} // namespace slopstudio::cli
