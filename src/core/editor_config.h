#pragma once

// EditorConfig (https://spec.editorconfig.org/): which .editorconfig files
// apply to a file, from its folder up to one marked `root = true` or the top
// of the drive, and what their matching sections set. Files nearer the file
// and later sections win; `unset` takes a property back out. The Code page
// takes its indentation, tab width and save-time fixes from here, new files
// and first saves of drafts take `end_of_line` and `charset`, and
// `code editorconfig` prints what applies and where it was set.

#include "core/text_document.h"

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QStringView>
#include <QVector>

#include <optional>

namespace slopstudio {

// One property as the files resolve it: its value (lower case for the
// properties the specification defines) and the line that set it.
struct EditorConfigProperty {
	QString name;
	QString value;
	// The .editorconfig file, absolute, with '/' separators.
	QString file;
	// 1-based.
	int line = 0;
	// The section's glob, as written between its brackets.
	QString section;
};

// An .editorconfig file found on the way up.
struct EditorConfigFile {
	QString path;
	bool root = false;
	// Why it could not be read; it then sets nothing.
	QString error;
};

struct EditorConfigSettings {
	// The file asked about: absolute and clean, with '/' separators.
	QString path;
	// Every .editorconfig read, nearest first; the last is the root one, or
	// the one nearest the top of the drive.
	QVector<EditorConfigFile> files;
	// The properties in effect: the defined ones first (indent_style,
	// indent_size, tab_width, end_of_line, charset, trim_trailing_whitespace,
	// insert_final_newline), then any others by name.
	QVector<EditorConfigProperty> properties;
	// Values the studio cannot use, each naming its file and line.
	QStringList warnings;

	// What the properties mean; empty or 0 where they are unset or unusable.
	// indent_style: true for tab, false for space.
	std::optional<bool> indentWithTabs;
	// indent_size, or tab_width where indent_size is "tab" (or unset with
	// indent_style = tab).
	int indentSize = 0;
	// tab_width, or indent_size where only that is set.
	int tabWidth = 0;
	std::optional<TextLineEnding> endOfLine;
	std::optional<TextEncoding> charset;
	// utf-8-bom, and the UTF-16 charsets, which this studio reads by their mark.
	bool charsetByteOrderMark = false;
	std::optional<bool> insertFinalNewline;
	std::optional<bool> trimTrailingWhitespace;

	[[nodiscard]] bool applies() const { return !properties.isEmpty(); }
	// The property in effect with this (lower-case) name, or nullptr.
	[[nodiscard]] const EditorConfigProperty* property(QStringView name) const;
	// The .editorconfig files that set a property in effect, nearest first.
	[[nodiscard]] QStringList sources() const;
};

// Reads the .editorconfig files that apply to `filePath`, which need not
// exist yet (a file about to be created). At most 64 folders are climbed.
// Section globs match case-insensitively on Windows, as its file names do.
EditorConfigSettings resolveEditorConfig(const QString& filePath);

// Whether a section glob matches `relativePath`, the path of a file relative
// to the folder of the .editorconfig, with '/' separators ("src/a.qc"). A glob
// without a '/' matches the file name at any depth; one with a '/' matches
// from that folder. `*` matches within one folder name, `**` across folders,
// `?` one character, `[abc]`, `[!abc]` and `[a-c]` one of (or none of) a set,
// `{a,b}` either string (nested too), and `{1..3}` a whole number in range;
// a backslash takes the next character literally.
bool editorConfigGlobMatches(const QString& glob, const QString& relativePath, Qt::CaseSensitivity sensitivity = Qt::CaseSensitive);

// The settings as the `code editorconfig` command reports them.
QJsonObject editorConfigJson(const EditorConfigSettings& settings);
// What the settings do, briefly and translated: "tab indentation, tab width 4,
// LF, UTF-8, trims trailing whitespace, ends with a newline". Empty when
// nothing applies.
QString editorConfigSummary(const EditorConfigSettings& settings);

// The edits a save makes as the settings ask: spaces and tabs taken off the
// ends of lines (trim_trailing_whitespace = true) and a final newline added
// or taken away (insert_final_newline). `text` uses LF line breaks; the edits
// are in ascending order and do not overlap. An empty text gets no newline.
QVector<TextFileEdit> editorConfigSaveEdits(QStringView text, const EditorConfigSettings& settings);

// For a file not yet written in any format (an empty one, or a draft) whose
// format nobody chose: takes `end_of_line` and `charset` from the settings.
// 8-bit text is only chosen when `text` fits in it. Returns whether the
// format changed; it then marks it converted, so the next save writes it.
bool applyEditorConfigToNewFile(TextFileDocument* format, const EditorConfigSettings& settings, QStringView text);

} // namespace slopstudio
