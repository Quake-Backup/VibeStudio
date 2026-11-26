# Code Editor Documents

The Code workspace keeps a separate document, undo history, source snapshot,
encoding, and line-ending record for every tab. **Save** and **Ctrl+S** preserve
the file's format. Saving does not reload the editor or clear undo history.
The readout, its tooltip, and its accessible description identify the encoding,
byte-order mark (BOM), line endings, and save state.

## New Documents And Save As

**New Text File** in File, the Code toolbar, or its empty state creates an
independent untitled tab. **Ctrl+N** is scoped to Code. Drafts use UTF-8 without
a BOM and LF endings. Editing, in-file find/replace, line operations and undo
work before a file exists. Language outlines, diagnostics and project references
use a real file extension after saving.

**Save File As** (**Ctrl+Shift+S** in Code) chooses a destination; **Save** on a
draft opens the same picker, even for an empty document. Cancelling keeps the
draft. Closing a modified draft asks Save, Discard or Cancel. Save As preserves
the document, caret, undo history and format, then adopts the new language,
recent-file entry, watcher and project-tree location. The original file need
not still exist.

Replacing a destination requires review. Its contents and resolved path must
still match at commit; a previously absent file that appears also blocks the
write. A dirty destination Code tab or Levels map blocks saving. A clean
duplicate Code tab is closed while the saving tab retains its undo history.
Clean Levels maps and project-manifest panels refresh. The open package cannot
be a text-save destination. Complete, supported package text previews can use
Save As to create editable extracted files; staging them back remains explicit.
The destination must be outside this window's temporary package-copy storage,
including paths through directory aliases. Refusal preserves unsaved text, undo,
the current file and the copy's read-only state. Code and Levels share this
destination policy through the package service.

## Formats And Preservation

Editable formats are valid UTF-8, with or without a BOM, UTF-16 LE/BE with a
BOM, and **8-bit (ISO-8859-1)** text. A file with no BOM that is not valid
UTF-8, such as QuakeC "gold text" (bytes 0x80-0xFF in `centerprint` strings) or
a cp1252 comment, opens editable in the 8-bit mode: each byte is one character
and Save writes it back byte for byte. Quake's low console glyphs (bytes
0x01-0x1F, such as the gold brackets and digits) are kept in this mode too. The
saved file keeps its encoding and BOM. UTF-32, an odd UTF-16 payload, NUL bytes
and, in UTF-8, other control characters open as read-only previews with an
explanation. Files above 4 MiB are also read-only and truncated. Opening a
preview never authorizes a lossy conversion.

An 8-bit file cannot store a character above U+00FF. Save refuses one with its
line and column, for example "Line 12, column 8: '€' (U+20AC) cannot be stored
in this 8-bit (ISO-8859-1) file", and **Save File As** offers to save the
document as UTF-8 instead. Every check after encoding decodes the new bytes in
the file's own encoding, never by detection, so new 8-bit bytes that happen to
be valid UTF-8 (gold "C" then gold ")" is UTF-8 for "é") stay 8-bit.

**Reopen with Encoding** (File menu or palette, `code.reopenWithEncoding`)
reads the file again as UTF-8, as 8-bit ISO-8859-1 text or as **DOS
(CP437)**. Use the 8-bit choice for an 8-bit file whose bytes all happen to be
valid UTF-8, which detection opens as UTF-8. A tab with unsaved edits asks
before discarding them, and an encoding the file is not valid in is refused,
leaving the tab as it was.

CP437 is the IBM PC / MS-DOS code page of Doom-era text: DEHACKED patches,
readmes and DOS configs with box drawing, accented letters, Greek and maths
signs. It is a second 8-bit mode with its own lossless 256-entry table both
ways, taken from the Unicode Consortium's
[CP437 mapping](https://www.unicode.org/Public/MAPPINGS/VENDORS/MICSFT/PC/CP437.TXT)
(`TextEncoding::Cp437` in `core/text_document`): bytes 0x00-0x7F are ASCII,
controls included, and 0x80-0xFF are 128 distinct characters such as `╔`
(0xC9), `═` (0xCD), `é` (0x82) and a no-break space (0xFF). Every byte sequence
is valid CP437, so detection never picks it; it is only ever chosen, here or
with `--encoding cp437` on the command line. As in ISO-8859-1, bytes 0x01-0x1F
are kept, a DOS end-of-file byte is kept, there is no BOM, and Save refuses a
character outside the table with its line and column ("... cannot be stored in
this DOS (CP437) file"); **Save File As** then offers UTF-8, saying that box
drawing and accented letters become several bytes each. The chosen encoding is
kept by Save and Save As, by reloads after changes on disk, by text recovery
(`"encoding": "CP437"`), and by the session: each reopened tab is read again
in the encoding recorded for it (`StudioSession::CodeView::encoding`, empty
when the encoding was detected). **Reopen Closed File** does not keep it yet. **Toggle Gold Text**
(`code.toggleGoldText`) flips the selected characters between Quake's white and
gold console text (XOR 0x80) as one undoable edit, in 8-bit tabs only; line
breaks and the 0x80-0x9F glyphs are left alone.

In an 8-bit (ISO-8859-1) tab, bytes 0x80-0xFF are Quake's gold characters and
show in the theme's gold over a gold tint, bold in the high-visibility themes,
whatever comment or string they sit in (`StudioSyntaxHighlighter::setEightBitText`,
which the tab sets as it is shown). The gold meets 4.5:1 against its tint and
the editor's background, and 7:1 in the high-visibility themes. Control
characters (the C0 codes other than tab, DEL and the C1 codes 0x80-0x9F),
which fonts draw as nothing, are given twice a character's width and no ink,
and the editor draws a small box holding the code in hex there (gold in an
8-bit tab), so none is ever invisible; the text is untouched. Hovering a
character says what it is: "Gold 'A' (0xC1)", "Gold space (0xA0)", "Quake
character 0x85, 0x05 with the high bit set", "Quake gold bracket '[' (0x10)",
"Quake gold digit 0 (0x12)", or, outside 8-bit text, "Control character
U+0085"; a language server's hover follows it. In a UTF-8 or CP437 tab, U+00C1
is a letter like any other.

A trailing DOS end-of-file byte (0x1A) is kept out of the editor text and
written back on save; the readout says "DOS end-of-file marker".

LF, CRLF, lone CR, and Unicode paragraph separators are recognized. A no-edit
save retains the original bytes and does not rewrite the file. Mixed-ending
files retain the separators of matched lines. Changed runs reuse corresponding
source separators, and additional lines use the most common original ending;
ties use the first encountered ending. Files with no separators use LF for new
lines. Repeated or reordered identical lines are matched in source order, so
ambiguous mixed separators can be reassigned within an edited run.

The editor preserves the presence or absence of a final newline, non-breaking
spaces, Unicode soft line breaks, and non-ASCII text. Explicitly adding or
removing a final paragraph changes that final-newline state. Undo changes editor
text; Save serializes that text against the most recent saved snapshot.

**Convert Line Endings** (Edit menu or palette, `code.convertLineEndings`)
makes the next save write every line break as LF or CRLF, including lines
added later. It is one undoable change: the tab becomes modified, the readout
shows the new ending, and Undo puts the old separators back (after a save in
between, it converts back to the old prevailing ending).

## EditorConfig

A file's `.editorconfig` settings apply as the
[EditorConfig specification](https://spec.editorconfig.org/) describes
(`core/editor_config`). The files are read from the file's folder up to one
with `root = true` in its preamble, or to the top of the drive. Sections match
by glob: `*` within a folder name, `**` across folders, `?`, `[abc]`,
`[!abc]`, `[a-c]`, `{a,b}` (nested too), `{1..3}`, and a backslash for a
literal character; a glob with a `/` is a path from its own file's folder, and
on Windows file names match in any case. Later sections and nearer files win,
and `unset` takes a property back out. Each tab reads its settings again when
it is shown and on every save, and saving an `.editorconfig` makes every open
file read its settings again. The status readout's tooltip names the files
that apply, what they set, and any value the studio cannot use.

- `indent_style` and `indent_size` set the indentation that Tab, Enter and the
  line commands use, ahead of the indentation detected from the file;
  `tab_width` (or `indent_size` alone) sets the tab stops, the caret
  readout's columns and column selections (4 otherwise).
- `trim_trailing_whitespace = true` takes spaces and tabs off the ends of
  lines, and `insert_final_newline` adds a final line break (`true`; never to
  an empty file) or takes every trailing one away (`false`). Both happen on
  Save and Save As, before the text is encoded, as one undo step; package
  entries staged with Save are left as they are.
- `end_of_line` (`lf`, `crlf`, `cr`) and `charset` (`utf-8`, `utf-8-bom`,
  `latin1`, `utf-16le`, `utf-16be`) set the format of a file not yet written
  in any: a draft's first Save As, and the first save of an empty file such as
  one **New File Here…** made. A file with content keeps its own format
  (**Convert Line Endings** and **Reopen with Encoding** change it), a format
  chosen for a draft wins, and `latin1` is used only when the text fits in it.
  An 8-bit file saved this way shows its gold text at once.
- Other properties, such as `max_line_length`, are listed by
  `code editorconfig` but not used.

## Save Conflicts And Other Workspaces

Each save checks the current file's SHA-256 and resolved path against the
source snapshot, even before the file watcher has reported a change. A changed
file prompts before overwrite; **Cancel** is the default and keeps both the
disk file and unsaved editor text. Overwrite approves only the disk contents
observed when the prompt opened. Another change during the prompt blocks the
write. Unreadable or oversized files and changed link targets cannot be silently
overwritten. A deleted file can be restored from its open tab after a **Recreate**
confirmation. The original resolved parent must still be present and unchanged,
and a file that reappears during review blocks recreation. This workflow uses
the tab's original format; it does not guess a new encoding.

Writes use an atomic temporary-file commit after another source check. Existing
symbolic links keep their link path and write the originally resolved target.
These checks address normal concurrent edits; they do not provide a filesystem
transaction against a hostile swap between the final check and rename.

An affected map with unsaved Levels edits blocks Code Save. Saving a shared
clean map reloads Levels. A successful save refreshes the file watcher baseline,
invalidates the source symbol/size caches, updates the tab's format snapshot
(read back in the tab's own encoding, never detected again), and records the
result in Activity. Save, Save As, Save All, a package copy's staging save
and the files a project replace writes all finish through one
`codeFileSaved()` step: the watcher baseline, the index, the file's own Files
row (no project rescan), a shared clean Levels map, the project manifest, and
the entity definitions, Levels materials, Materials and Script Outline that
read the file.

`saveCodeTab()` saves any tab without bringing it forward; **Save All Files**
(Ctrl+Alt+S on Code; Save Map As keeps Ctrl+Alt+S on Levels) uses it for every
tab with unsaved changes and stays on the user's tab, naming untitled drafts
through Save As. Quitting, **Close All**, **Close Others**, **Close Saved** and
**Close to the Right** ask one question listing every unsaved file (Save All,
Discard All, Cancel, or Review Each for the old per-file question). Closed tabs
with a path go on a stack of 20 with their caret, selection, scroll and chosen
language for **Reopen Closed File** (Ctrl+Shift+T on Code). **Revert File**
confirms, then reads the file again. Ctrl+W closes the Code tab; Close Package
keeps Ctrl+W only while Packages has focus.

Build and packaging consume saved files through their existing services. Run
Pipeline, Build and Launch (through Run Pipeline), Run Profile, Re-run Last
Compile, the Levels compile, Prepare Build Workspace and Package and Release
first call `confirmCodeTabsSavedForBuild()`: modified, editable tabs under the
project root, the build input's folder or the open map's folder are listed with
**Save All and Build**, **Build Saved Files** and **Cancel**. Untitled drafts
and package copies are not files a build reads and are left out.

A package entry opened in Code becomes a Code tab in one of two ways. In a
folder opened as a package the entry is the file on disk, opened directly,
unless the package has staged a change to that path. An archive entry (PK3,
PAK, ZIP, WAD) opens as a temporary copy that records its virtual path and the
open package; while that path is unique in the package, Save encodes the text
with the tab's format and stages it with `addBytes` (or `addWadBytes` for a
WAD lump) as a replacement, as the Materials page does. The tab is then clean,
its format snapshot is the staged bytes, Activity records "Package save
pending", and the package file is written by the package's own save. Saving
into a package other than the one the copy came from is refused, and a staged
replacement of the same entry by another surface since the copy was opened asks
before it is replaced. A repeated path opens read-only. Packages opens every
Code file type this way, `progs.src` and C sources included, and a WAD's
script lumps (`DECORATE`, `ZSCRIPT`, `MAPINFO`, `SNDINFO`) with their language.

The language a tab is read as is its path's unless chosen with **Change
Language Mode…** (the language readout in the status row opens it). The choice
is stored per tab (`CodeTab::languageOverride`), sets the highlighter and
**Toggle Line Comment**, and is kept per path in the session. The status row
also shows `Ln N, Col M` with tabs counted to the next stop and the selection
size; it opens Go to Line and carries the position as its accessible name.

The session (`StudioSession::codeViews`) keeps each tab's caret, selection,
scroll and chosen language. Session equality ignores the views, so the
once-a-second session check never rewrites settings for a caret move; the views
are written a moment after a tab change or close and when the studio closes.
Restoring adds the tabs without bringing each forward, applies their views, and
shows the one that was in front once, so start-up analyses one file rather
than every one.

## Split View

**Split Editor Right** (Ctrl+\\ on Code) shows the page as two editor groups
side by side (`app/code_split_actions.cpp`). `m_codeTabs` stays the list of open
documents, one per file whatever shows it; each group has its own tab bar,
`StudioCodeEditor`, find bar and list of tabs naming those documents in bar
order. A file open in both groups is one `QTextDocument` with two views, as Qt
supports, so text, undo history, the modified state, recovery, language-server
synchronization and saving are shared, and each view has its own caret,
selection and scroll.

The active group is the one last focused or clicked (a click on its tabs or
text, `QApplication::focusChanged`, **Focus Other Group** on F6), and the one a
right-click or a tab chosen in it makes active. While a group is active,
`m_codeEditor`, `m_codeTabBar`, `m_codeFindBar` and `m_codeTab` are its editor,
tabs, find bar and file in front, and the `CodeTab` views (anchor, position,
scroll) are its views, so every other part of the page (readouts, Problems,
outline, breadcrumb, find, completion, parameter hints, Quick Info, Go to
Definition, navigation history, Save, Save All, recovery) acts on it unchanged.
Switching stores the leaving group's views with its tabs as `QTextCursor`s,
which the document moves with edits made in the other group, and loads the
arriving group's. Focus held in the other group moves with the switch, so keys
go to the active editor. The callbacks the page gives the first editor are
wrapped for both: a click (Ctrl+click for a definition) makes a view active
first, and a hover over a view that is not active asks for nothing. A file
opened, or brought forward with `activateCodeTab()`, shows in the active group,
gaining a tab there when only the other group had one; questions about unsaved
files bring a file forward where it is already shown (`revealCodeTab()`).

Closing a tab closes that view (`closeCodeGroupTab()`); only a file's last view
asks about unsaved edits and closes the document (`closeCodeTab()`, which also
serves Close All, Close Saved, quitting and a deleted file). Close Others and
Close to the Right work in the active group's tabs and ask once about the files
no other group shows. A group left without tabs closes; the first group never
goes, so when it empties the second group's tabs move into it, and **Join
Groups** does the same on request. **Move to Other Group** (Ctrl+Alt+Right or
Left) takes the tab and its view across, opening the second group when there is
none.

A reload from disk, Revert, Reopen with Encoding and a package copy's revert
replace a document's text, which collapses every cursor in it: the other
group's view is read as numbers first and put back afterwards
(`keepOtherCodeGroupView()`). A highlighter tracks one editor for its
visible-first slices and defers work while that editor shows another file, so
when an editor lets go of a document the highlighter follows the other view of
it (`followCodeHighlighter()`). Folds are marks on the document's blocks and
show in both views. Zoom is one level for both groups, and word wrap,
whitespace marks, sticky headers and bracket closing are applied to both,
because two views of a document share its layout and font; with word wrap on,
Qt wraps a document shown at two widths to the wider view.

The tab bars sit in a row over the groups (`CodeTabRow`), each placed over its
group's pane from the pane's geometry, so they stay above their editors however
the splitter divides the width, in a right-to-left layout (the splitter mirrors
the panes; each editor stays left to right) and at any text scale. The active
group carries a line in the theme's selection colour over its tabs and says so
in its tab bar's accessible description; the divider has an accessible name.
The session records each group's tabs as `CodeView`s with a `group` (0 or 1),
the second group's file in front (`currentSecondCodeFile`) and the active
group; `codeFiles` lists every file once, the first group's first, so a build
without split view reopens them all in one group.

Outside changes are read once per watcher poll, and a question open from one
poll (a map or package reload) holds back the next rather than stacking
another. Unsaved Code tabs that changed are asked about in one non-modal notice
(**Reload** / **Reload All** or **Keep Mine**) that later changes join, so
nothing waits on an answer and the user stays on their own tab. Keep Mine
adopts the new bytes as the watch baseline; closing the notice decides nothing,
and Save still asks before writing over the changed file. A deleted read-only
preview is not marked unsaved, so it never blocks closing its tab or quitting.

[Project Search](PROJECT_SEARCH.md) snapshots all named project Code tabs,
including inactive and unsaved documents, and shares the editor's codec, so
8-bit files are searched and indexed too. Reviewed replacements in open
documents are undoable and remain unsaved; unopened files are saved atomically,
and a replacement an 8-bit file cannot store fails for that file with its line
and column. Changed snapshots and unsaved Levels maps block application. The
source index also uses the editor's codec; other language-specific analysis and
external compilers still have their own decoding assumptions.
Optional [local language services](LANGUAGE_SERVICES.md) provide diagnostics,
Quick Info, semantic completion, Go to Definition and Find All References for matching open
documents without saving buffers. Reference results use current open snapshots
and refuse stale navigation; textual lookup remains available without a server.
Diagnostics accept push or document pull providers. Pulled reports follow the
current synchronized version, with cached results, visible failures and a native
Refresh diagnostics control. Successful Save/Save As notify interested servers
after writing and synchronizing; rejected writes emit no save notification.
Quick Info (Ctrl+I) displays a symbol's type and documentation in a selectable
pane; pointer dwell requests a short hint without moving the caret. Both use the
current source snapshot and leave source, undo and save state unchanged.
Semantic snippet completions select editable fields with Tab/Shift+Tab navigation,
linked occurrences, nested defaults and native choices. The field bar exposes
progress and Finish; Escape ends navigation at the current caret. Insertion with
imports and each later mirrored edit use normal unsaved Undo steps. Ordinary
single-edit completion within a field also updates its mirrors. Document changes,
external edits and Undo/Redo retire the session. See
[Local Language Services](LANGUAGE_SERVICES.md#completion) for syntax, limits and
the handoff when another completion starts. Recovery, project indexing, saving,
compilation and package staging continue through the shared document workflow.
Format Document (Alt+Shift+F) and Format Selection (Ctrl+Alt+F) request validated
edits from the same connection. Each applies as one unsaved Undo step, preserves
the normal save/recovery workflow, and cancels when its source context changes.
A nonmodal progress dialog and Activity expose cancellation and the result.

## Syntax Highlighting

One language table, in `core/code_files` (`codeFileLanguageId`), decides each
file's language for the catalog, Find in Project's default scope, the
highlighter, Toggle Line Comment and keyword completion. A suffix decides
first; an extensionless file, or one whose suffix does not decide (`.txt`,
`.lmp`, `.enu`), is matched by its Doom lump name (`DECORATE`, `ZMAPINFO`,
`SNDINFO`, `LANGUAGE`). The highlighter's descriptors
(`app/syntax_highlight`, `studioLanguageDescriptors()`) carry a stable id, a
translated display name, the file patterns from that table, comment and
string syntax, and word lists; the shader and idTech4 material keywords are
the Materials page's lists from `core/material_script`.

Languages: QuakeC, console configs, idTech3 shaders, Quake III menus and
arena/bot info blocks, map source and q3map2 entity lists, entity definitions
(QuakeED blocks are content; Doom 3 `/* */` are comments), INI, JSON
(including `.slopworkspace` and `.sloppackage`), C and C++, Python, Meson, Lua,
ACS, DECORATE, ZScript, MAPINFO, SNDINFO, ANIMDEFS, DeHackEd/BEX, other ZDoom
text lumps, and idTech4 materials, GUIs, scripts and declarations.

Each line is read once, left to right: comments, strings (with or without
backslash escapes, as the language has them), character or vector literals
and preprocessor lines are found first, and keywords, numbers and names are
looked up in word sets only inside the code between them. A line ends in a
state (block comment, QuakeED description, Python or Meson triple-quoted
string, Lua long bracket with its level) that the next line starts from.
Problem marks are kept by line and join the syntax colour as an underline;
their messages are shown by the editor, not stored in the text formats.

Documents above 256 KiB are highlighted progressively: the first slice (about
8 ms) runs at once, the lines in view before the rest, and later slices run on
the event loop until the pass reaches the end, registered with the shared work
tracker so the status bar's activity ring turns. An edit's own highlighting in
such a document stops after the same budget, and the slices carry an opened or
closed block comment on from there, so typing `/*` near the top never holds
the keystroke. A theme change, reload or language change on a tab that is not
shown waits until the tab is shown again. QSyntaxHighlighter's own queued pass
over a large document attached at construction is absorbed rather than run in
one go.

## Project Files

The **Files** panel lists source and text filenames from a background catalog.
Directory traversal and file-size reads run off the UI thread; rows are added in
small batches so editing can continue while the tree fills. The panel and Activity
show scanning, success, cancellation, failure, and partial results. **Cancel** stops
the current scan; **Refresh Tree** starts another. Entering Code again reuses the
current catalog, including a cancelled one.

The catalog includes idTech scripts, maps and entity definitions, idTech4
materials, GUIs, scripts and declarations, Doom and ZDoom lumps (`.zs`, `.deh`,
`.bex`, `DECORATE`, `SNDINFO.lmp`, ...), C/C++ sources and headers, QuakeC
headers and `progs.src`, build/configuration text, and common text formats. A
filename is only a discovery hint: opening still validates the file's encoding,
size and editability through the document service. The catalog's `language`
values are the same ids the highlighter uses (see Syntax Highlighting).

Filters read the catalog snapshot without filesystem access. Words match relative
paths; `path`, `name`, `ext`, `folder`, `size`, `language`, and `kind` support the shared
property query syntax, such as `language=cpp size>10kb`. Unknown fields have an
inline explanation. Refresh preserves the selected file, expanded folders and
filter. Switching projects retires earlier work before any results can enter the
new tree.

Only **Refresh Tree** is an Activity task. A scan the studio starts itself (a
project opening, an outside change, a replacement across files) shows in the
panel and turns the status bar's work ring, as the code index's quiet scans do,
but adds nothing to the Activity history. A single file that changed, appeared or
went is updated in place by `CodeFilesPanel::updateFile()`: its row and size
follow without a rescan, so saving a file, or making one from the panel, never
walks the project again. Opening a file the list did not have (one made outside
the studio) adds its row at once and then rescans quietly, since others may
have been made beside it. Empty folders made from the panel stay listed for the
session.

The tree has a context menu (the pointer, the **Menu** key or
<kbd>Shift</kbd>+<kbd>F10</kbd>):

- **Open**, and **Open With**: **Code, as Text**, **Levels** for a map,
  **Materials** for a `.shader` or `.mtr`, and **Levels, as Entity Definitions**
  for a `.def`, `.fgd` or a non-lump `.ent`.
- **New File Here…** creates an empty UTF-8 file through the same checked write
  as **Save File As** and opens it; **New Folder…** creates a folder. Both refuse
  names that leave the folder.
- **Rename…** renames the file or folder. Open tabs inside it keep their
  document, undo history and caret and follow the new path, as do the watcher,
  recent files, the Levels entity-definition path and a clean map open in
  Levels. The project manifest, the open package and a map with unsaved edits
  in Levels are refused.
- **Move to Recycle Bin** (**Move to Trash** on macOS and Linux) asks first, then
  uses the system bin only: when the bin is unavailable nothing is deleted. A
  file with unsaved edits in Code, or open as the map or the package, is
  refused; clean tabs of what was moved are closed.
- **Find in Folder…** sets **Search Results**' **Include** pattern to the folder
  and puts the cursor in **Find**.
- **Reveal in File Manager**, **Copy Path** and **Copy Relative Path** (forward
  slashes, below the project).

**File** > **Open File…** (`code.openFile`) opens any text file, inside the
project or not; **Reveal in Files** (`code.revealInFiles`) selects the open file's
row, clearing a filter that hides it.

The default list stops at 4,000 files or 100,000 directory entries and explicitly
reports partial results. It excludes links and prunes `.git`, `.hg`, `.svn`,
`.agents`, `.slopstudio`, `node_modules`, `__pycache__`, `build`, `builddir*`,
`dist`, and `external` at every depth. A linked project root is rejected. Filtering
a partial catalog only searches the files already gathered; use a narrower project
root or the CLI's larger file bound to inspect more. Unopened external changes
require **Refresh Tree**.

`code files` uses the same catalog and metadata filters without reading contents:

```sh
slopstudio --cli code files ./mymod --where "ext=qc size>1kb" --max-files 4000 --json
```

`--max-files` accepts 1–20,000. JSON's `codeFiles` object contains matching `files`
with `filePath`, `relativePath`, `language` and `sizeBytes`; `filesScanned` counts
the catalog before filtering. It also reports `complete`, `cancelled`,
`entriesVisited`, `directoriesExcluded`, `linksExcluded`, `warnings` and `error`.
Exit 0 means complete, 1 a failed root, 2 invalid arguments or unknown fields,
and 4 a partial scan. `code tree` remains an alias for `code index`.

## Go To File Across The Studio

**Go to File** (**Ctrl+P**) opens immediately with recent paths while a background
worker checks their availability and gathers project files and the open package's
entry metadata. It now includes C/C++ and other source candidates, loose images,
models and audio, maps, package files, and `.vtexture` / `.vsaudio` documents.
Opening uses the existing surface routing and document validation; finding a name
does not assert that its contents are valid. Package payloads are not read during
discovery, and opening a package entry still follows the normal preview/copy path.

Routing has three exceptions for text. Chosen while the Code page is current, a
script, shader, material or entity-definition file opens in Code rather than on
Materials or Levels (maps still open in Levels). <kbd>Shift</kbd>+<kbd>Enter</kbd>
(or <kbd>Shift</kbd>+double-click) opens the choice as text in Code wherever it
would go. And a place typed after the name, `client.qc:120`, `client.qc:120:8`
or `client.qc(120,8)` as compilers print it, filters on the name only and opens
the file at that line and column. A full path typed or pasted in, with or
without a line, lists that file even outside the project. The open Code tabs,
untitled drafts included, lead the list as **Open** and are not listed again
below; choosing one switches to its tab.

Definitions (`.def`, `.fgd`, `.ent`) opened from Go to File, a drop, the command
line or a recent entry replace the Levels entity-definition path only when that
path is empty and the Code page is not current. Otherwise the file opens as text
and a notice offers **Use as Entity Definitions**; an existing path or folder is
never replaced unasked. A `.ent` file in a `maps` folder is a map's replacement
entity lump (Quake engines and ericw-tools read `maps/<name>.ent` that way) and
always opens as text. **File** > **Open Recent** > **Code Files** reopens a file
in Code, whatever page a drop of it would choose.

The studio's `--open <path>` takes the same place suffix: `--open
progs/client.qc:120:8` opens Code there. A file whose name really ends in
`:<number>` opens as it is.

The picker and Activity show progress, cancellation, errors and partial results.
**Cancel Scan** keeps the gathered subset; **Refresh** scans the current context
again. Closing the picker retires its work. Project changes and package replacement
close the picker so an older entry cannot be opened against a new context.
Reopening takes a fresh snapshot, including externally added files.

Recent paths lead and are deduplicated against project files. A query typed while
scanning is retained, and incoming results preserve the selected entry when it
still matches. Ranking prefers name prefixes, then word prefixes, then letters
in order in the folder/name. Large lists rank in small event-loop batches and
show at most 200 matches; changing a query retires unfinished ranking, and stale
rows cannot be activated. The same ranking serves the symbol picker.

Discovery shares the Files panel's exclusions and link/containment rules. It
stops at 20,000 project candidates or 100,000 filesystem entries, plus at most
100,000 package metadata entries. A partial list says so: typing filters only
what was gathered and does not search the skipped remainder. Use a narrower
project root or browse the package directly when these bounds are reached.

The equivalent project catalog is available without the GUI:

```sh
slopstudio --cli project files ./mymod --where "kind=image" --max-files 20000 --json
```

`project files` defaults to 20,000 candidates, accepts the same 1–20,000 bound,
query fields and exit statuses as `code files`, and returns a `projectFiles`
JSON object with the same metadata plus `kind`. Kinds are `code`, `map`,
`package`, `image`, `model`, `audio`, `texture-project` and `audio-project`;
binary candidates have an empty `language`. WAD names are cataloged as packages;
opening inspects their contents to choose maps or resources. The CLI lists the
project root only; recent paths and entries from the GUI's open package remain
session context.

`quick-open-ui-smoke` covers asynchronous discovery, replacement/cancellation,
metadata bounds, rapid query changes, yielding during large lists, selection
preservation, shell opening and project switching, place suffixes, open tabs
leading the list, pasted full paths, Shift+Enter and the Code page's text
routing. Its render checks cover
normal and enlarged high-contrast RTL layouts. Physical keyboard, screen-reader,
and non-Windows acceptance remain separate manual/platform gates.

## Project Definitions And Completion

Project symbol scanning runs in a cancellable background worker. **Index Code**
and the **Index** output panel show progress, results, warnings, and cancellation;
Activity records the operation too. Completion can request the same index while
still offering local names and language keywords. A cancelled scan stays cancelled
until **Refresh Index** or a source-context change requests new work.

The Index filter searches symbol names and relative source paths without rereading
files. Activate a symbol, file, or diagnostic to open its source location. The
list shows up to 1,000 matching symbols, 200 files and 200 diagnostics, with a
message when more results exist; narrow the filter or inspect CLI output.

Open, supported Code documents supply immutable snapshots to the worker, including
unsaved changes and files deleted on disk. Edits do not discard the index: each
open tab's symbols are read again from its current text, cached by a per-document
edit serial (a document's `revision()` can repeat after Undo), and stand in for
that file's indexed symbols wherever the index is read: completion, Go to
Definition, the Index panel and Go to Project Symbol. Typing therefore never
starts a scan or touches the language server's pending requests (those follow the
text through `codeSourceChanged()`). The worker rereads the project from disk,
quietly and without an Activity task, after a save, a reload, a closed tab, a
change outside the studio or **Refresh Tree**; the previous index stays in use
until the new one is ready, and only a different root (another project, or
another loose file's folder) empties it. Untitled documents and package previews
do not become project source paths. With no project, the root is the file's own
folder and only its files are read (`CodeWorkspaceIndexRequest::maxDepth` 0); the
Index status says so. A cancelled refresh keeps the previous index for the root.

A refresh is incremental. Each scan returns its per-file results
(`CodeWorkspaceIndex::cache`: path, size, modification time, symbols and
diagnostics of every saved file it read), and the next scan of the same root
passes them back as `CodeWorkspaceIndexRequest::previous`. The directory walk
stats every candidate from the listing it already has; a file whose size and
modification time match its entry is taken from it unread and unscanned, a
changed or new file is read, and a deleted one drops out because the walk no
longer finds it. Open tabs' snapshots still take precedence and are never cached.
Results are reused only for the same root read the same way (extensions, symbol
query, file and symbol limits: the cache's `settingsKey`), and reused bytes count
against the 64 MiB input bound like read ones, so an incremental scan indexes
exactly what a full one would. A file modified within two seconds of the scan
that read it is not kept for reuse, so an edit in the same clock tick (or on a
FAT drive's two-second clock) is always read; neither is a file whose symbols
were cut short. `bytesReadFromDisk` and `filesReused` report what a scan read,
and the Index status says how many files were unchanged and not read again.
`code index` on the command line has no previous scan and always reads
everything; its output and exit codes are unchanged.

The outline and the completion word list are cached the same way: the outline is
rebuilt only when the open file's symbols differ (keeping its scroll), and the
file's own completion words are collected once per edit, skipping comments by the
language's tokens (and double-quoted strings in C-like languages). Config's cvar
prefixes (`cg_`, `r_`) are not offered as names. The Index panel keeps its
current row across refreshes and lists only project facts: symbols, build entry
points, files, warnings and diagnostics.

**Go to Definition** waits for a needed index only when there is none yet for the
root, without blocking editing. It resumes navigation only while the same document
revision and caret position remain active. Changing projects or cancelling discards
that pending jump. When one match outranks the others it opens directly, and the
status bar names how many others **Show All Definitions** (**Ctrl+F12**) lists;
otherwise the picker opens, with each match's kind and declaration. **Go to
Project Symbol** (**Ctrl+Alt+T**) lists the index's symbols (open files' current
ones included) with kind and path, and merges a connected server's
`workspace/symbol` answers as you type. Built-in **Quick Info**, pointer hints and
**Parameter Hints** read the best-ranked declaration's `signature`, `documentation`
and builtin number; parameter hints find the innermost open call before the caret
(skipping strings and comments) and count its top-level commas. Without a server,
**Rename Symbol** prepares a whole-word, case-sensitive replace preview in the
language family's files under Search Results, and **Find All References** runs the
same whole-word search (case-insensitive for configs, shaders, entity and map
files). Both run `prepareCodeTextReferences` (`core/language_references.h`): each
hit's file is read again as searched (the open snapshot, or the saved file checked
against the search's hash) and tokenized as its language by `codeTextRegions`
(`core/advanced_studio.h`, over the shared script tokenizer), so each row says
**code**, **comment** or **string**, and the hit at the best-ranked definition is
listed first as **definition**. A reference list keeps every hit; a rename leaves
comment and string hits out, and prepares each file's change again from its code
hits alone, until **Include comments and strings** (shown under Search Results
for a rename only) is turned on, which prepares the preview again. A file that
changed between the search and the tagging makes the result partial, so it cannot
be applied. A tool explicitly connected in the **Language Server** output panel
takes precedence for matching documents that support semantic definitions or
completion. Ctrl+Space and server trigger characters request suggestions;
selecting one applies its replacement and related edits to the unsaved document
in one Undo step. Stale replies are discarded, and local completion remains
available when the server is disconnected, unsupported or returns no usable list.
Providers may defer documentation and imports until a suggestion is highlighted.
Resolution shows progress; accepting early waits for the complete edit set.
Escape, typing or switching source context cancels it. Resolution failures never
insert only the primary text. Resolved details remain literal tooltip text.
See [Local Language Services](LANGUAGE_SERVICES.md) for setup and current limits.

**Parameter Hints** (**Ctrl+Shift+Space**) shows call overloads and the active
argument above the editor. Provider trigger characters can open it while typing;
edits and caret movement update active hints after a short pause. Select an
overload, expand Documentation, or use Escape/Close to dismiss. Active parameters
have emphasis and a numbered text label. Source/tab/project changes retire stale
replies. This view shares the current unsaved buffer and never edits text or
changes the normal save-before-build/package workflow. See
[Parameter Hints](LANGUAGE_SERVICES.md#parameter-hints) for limits and CLI use.

F2 opens **Rename Symbol** when the connected tool supports it. The provider
validates the symbol before the name prompt, then Search Results offers a review
of all proposed project edits. Apply keeps open tabs unsaved with one Undo step
per document and saves unopened targets with source guards. Source changes or
disconnect invalidate the preview. Save modified tabs before building or staging
them into a package. The complete workflow and CLI plan-hash guard are documented
in [Rename Symbol](LANGUAGE_SERVICES.md#rename-symbol).

**Code Actions** (**Ctrl+.**) lists provider quick fixes and refactorings for the
caret or selection, including preferred actions and unavailable reasons. A
chosen action may resolve its edits asynchronously before Search Results review.
Apply uses the same unsaved-tab Undo, source guards and disk-save path as rename.
Commands and resource operations are unsupported. See
[Code Actions](LANGUAGE_SERVICES.md#code-actions) for limits and CLI selection.

The scanner accepts strict UTF-8 and BOM-marked UTF-16 through the document codec.
It prunes generated, dependency, and version-control folders before descending and
skips filesystem links and junctions. A root that itself is a link is rejected.
An explicitly open document inside an excluded folder can still supply a buffer.
Without a project, a saved file's folder supplies the root; an empty workspace
never scans the process working directory.

The symbol worker covers completion and definitions. The Files panel has its own
background metadata catalog, with shared source-directory exclusions.

Symbols are read from tokens of the shared script tokenizer
(`core/script_tokenizer.h`, also used by the release planner's script scan and
the local text check), so comments, strings, function bodies and preprocessor
conditions never yield one. Each symbol has a stable kind id (shown through
`codeSymbolKindLabel`), its declaration as one line, the comment above it (or
after it on its line) and, where there is one, what holds it:

| Source | Symbols |
| --- | --- |
| QuakeC (`.qc`, `.qh`) | functions, builtins with their `#` numbers, prototypes, fields, globals, constants (initialised globals not declared `var`), `$frame` names, `#define` macros; a spawn function's `QUAKED` comment becomes its documentation |
| C (`.c`, `.h`, `.cpp`, `.cxx`, `.hh`, `.hpp`, `.hxx`, `.inl`) | macros, struct, union and enum tags, typedefs, members, enum constants, globals, `extern` declarations, prototypes, functions with multi-line signatures |
| Shaders (`.shader`, `.mtr`) | a name at file scope followed by `{` |
| Entity definitions | `QUAKED` comments and Doom 3 `entityDef` in `.def`; FGD `@…Class` names, with `@BaseClass` as a base class |
| ZDoom | DECORATE and ZScript classes (parent, replacement, editor number), SNDINFO sounds, MAPINFO maps and DoomEdNums, ACS scripts, functions and macros; `DECORATE`, `ZSCRIPT`, `SNDINFO`, `MAPINFO` and `ZMAPINFO` are read with or without an extension |
| Quake III | `.menu` menus and items, `.arena` maps, `.bot` names, `.cfg` aliases and cvars |
| Doom 3 | `.script` namespaces, objects, fields, methods (`void obj::method()`), script events, globals; `.gui` windows nested by parent |

Go to Definition ranks the matches of a name: a definition (function body,
shader, class, macro) first, then a builtin, a type, a field or global, an
entity class, a base class, and a prototype or declaration last, so a QuakeC
spawn function wins over its `.def` or `.fgd` entry.

The index's diagnostics are the checks the **Problems** tab runs on an open
document, the same ones `code check` runs, plus `TODO`, `FIXME` and `XXX` words
in comments as task markers. Each diagnostic records its `source`: `check`,
`task`, or `read` for a file that could not be indexed. The **Problems**
tab's **Project** scope lists the `check` findings of files that are not open,
and checks open tabs as they are now. Without a project the index reads only
the open file's own folder (`maxDepth` 0), not the folders below it.

The index also lists the files that build the project's code, as found:
`progs.src` (and `csprogs.src`, `menu.src`), `Makefile`, `CMakeLists.txt`,
`meson.build`, ACS scripts and `.q3asm` lists. The **Index** tab shows them under
**Build entry points**, filtered with the rest. Activating a QuakeC progs list
opens it and runs the `code.build` command (looked up by id, so Code > Build owns
the build), which builds the `progs.src` the open file is; any other entry point
opens. Entry points come from file names in the walk, so they need no read and no
cache.

Default bounds are 4,096 candidate files, 100,000 visited entries, 4 MiB per saved
file, 64 MiB of total source input, 20,000 symbols, and 10,000 diagnostics. Editor
snapshots use UTF-16 memory accounting and allow up to 8 MiB per document within
the total bound. Lines longer than 8,192 characters skip symbol matching. Reaching
a bound or skipping an unreadable/unsupported source produces an explicitly partial
index with warnings. A missing match in a partial index is not proof of absence.

`code index` shares the scanner, Unicode decoding, bounds and diagnostics. The CLI
reads saved files; GUI snapshots remain local to the running editor. For example:

```sh
slopstudio --cli code index ./mymod --find monster --max-files 4096 --json
```

`--max-files` accepts 1–20,000. JSON reports `complete`, `cancelled`, `filesSkipped`,
`entriesVisited`, `bytesRead`, and `fromBuffer` on source records; symbols add
`kindLabel`, `signature`, `documentation`, `container` and, for a QuakeC builtin,
`builtinNumber`; diagnostics add `source`; `buildEntryPoints` lists the build
files found (`buildTaskLines` holds the same as lines, and `launchProfileLines`
is kept empty for older readers). Exit 0 means a complete scan, 1 a failed root,
2 invalid arguments, and 4 an incomplete scan. Indexing never saves editor
buffers or changes build inputs; save before compiling or staging packages.

`code check <file|folder> [--max-files N]` runs the Problems checks on one file,
or on every code file the Files panel lists under a folder (plain text such as
`readme.txt` is left out unless named), and prints each finding
as `file:line:column: severity: message`. JSON reports `check.problems` (file,
relative path, line, column, severity, message), `problemCount`, `filesChecked`,
files `skipped` as not text, and `complete`. Exit 0 means no problems, 4 a
problem or an incomplete file list, 1 a path that cannot be read, and 2
invalid arguments:

```sh
slopstudio --cli code check ./mymod/progs --json
```

## Local Recovery

Code checks modified, supported documents every five seconds and writes changed
snapshots in a background queue. Each tab has one current checkpoint; newer
queued revisions replace older ones. The readout and tab tooltip show recovery
progress or failure. Failures also appear in Activity. Recovery is enabled by
default and independent of AI and network services.

**File → Recover Text Documents** controls automatic recovery and lists copies
with their timestamp, source path and validation state. Copies may contain
private text. The `code-recovery` folder lives in application local data, or
beside an explicitly selected settings file. Turning recovery off stops new
checkpoints and keeps existing copies. An asynchronous scan is bounded to 128
records or 64 MiB and reports when more records may exist. Invalid records
cannot be restored.

At start-up the studio lists the copies on a worker. When copies that no
running studio owns are found (a crash left them), a notice says "N unsaved
text documents can be recovered" with **Review**, after any crash notice, and
Activity records it.

**Recover** verifies versioned JSON, SHA-256, size and Unicode. When the
copy's source file still exists with the SHA-256 recorded in the copy, the
edits go back into that file's own tab (opened if needed) as one undoable
change: the tab is modified, the caret and selection come back, and Undo
returns to the file on disk. Otherwise (the file changed or is missing, or its
tab has unsaved edits) the copy opens as an unsaved draft with its format,
caret and selection, and its **Save As** starts in the source's folder.
Recovery never writes the source file. A recovered crash copy is adopted by
its document: later checkpoints replace it, and saving or discarding the
document removes it. A copy another running studio still writes is left as it
is. **Discard Copy** removes a checkpoint after confirmation; copies belonging
to a running studio cannot be discarded from this browser. Saving or
discarding an owned tab retires its checkpoint even when a write is still
finishing. Cancelling a window-close prompt preserves other unsaved tabs'
copies. The five-second check relabels tabs and the readout only when a
recovery status changed.

Copies use schema version 2: the payload is stored as UTF-8, with the source's
`encoding`, BOM and end-of-file marker recorded beside it, so an 8-bit document
holding a character it cannot store is still kept (8-bit text with Quake's low
glyphs or DOS control codes keeps a payload in the source's own ISO-8859-1 or
CP437 encoding, recorded as `payloadEncoding`). Version 1 copies,
whose payload is in the source's encoding, are still read.

Edits since the last completed checkpoint can still be lost. Recovery does not
preserve undo history, unsupported previews, package staging or edits in other
surfaces. Drafts join saved-file session history only after Save As.

## CLI

`code text-info` reports the same source metadata, including the SHA-256 required
for a later guarded save:

```sh
slopstudio --cli code text-info ./scripts/game.qc --json
slopstudio --cli code text-save ./scripts/game.qc --input ./edited.qc --dry-run --json
slopstudio --cli code text-save ./scripts/game.qc --input ./edited.qc --expected-sha256 <sha256-from-text-info> --write --json
slopstudio --cli code text-info ./progs/client.qc --encoding latin-1 --json
slopstudio --cli code text-info ./doom/patch.deh --encoding cp437 --json
```

The input file supplies edited text. It is read in the target's encoding
(`--input-encoding source`, the default), so a byte-edited copy of an 8-bit or
CP437 file is never re-read as different characters; `--input-encoding auto`
detects it instead, and `utf-8`, `latin-1` or `cp437` forces one. A UTF-16
target's input is recognised by its BOM. `--encoding auto|utf-8|latin-1|cp437`
chooses how the target itself is read, on `text-info`, `text-save` and
`text-save-as`; a DOS file is read as CP437 only when you name it. The
target supplies output encoding and existing line endings. A character the
encoding cannot store fails with its line and column in `save.error` and
returns 4. Save defaults to a preview;
`--write` requires a 64-digit hexadecimal `--expected-sha256`. `--dry-run`
takes precedence. A stale hash fails without writing, including when size and
modification time did not change. The CLI never prompts or silently creates a
missing target. GUI and CLI share `src/core/text_document.*`.

New documents, copies and recovery exports use the same destination checks:

```sh
slopstudio --cli code text-create ./scripts/new.qc --dry-run --json
slopstudio --cli code text-create ./scripts/new.qc --input ./template.qc --write --json
slopstudio --cli code text-save-as ./scripts/game.qc --output ./scripts/copy.qc --input ./edited.qc --dry-run --json
slopstudio --cli code recoveries --directory ./code-recovery --json
slopstudio --cli code text-recover ./code-recovery/<id>.vstextrecovery --output ./restored.qc --dry-run --json
slopstudio --cli code text-save-as ./progs/client.qc --output ./progs/client-utf8.qc --output-encoding utf-8 --dry-run --json
```

`text-create` creates an empty UTF-8 file unless `--input` supplies initial text
and format. `text-save-as` uses the source format with optional edited `--input`.
`text-recover` exports a verified checkpoint to explicit `--output` in its
recorded encoding. `--output-encoding utf-8|latin-1|cp437` on `text-save-as` and
`text-recover` writes the copy in another encoding, keeping its line endings
(for example an 8-bit or DOS file as UTF-8, or a UTF-8 file back as CP437). All default to preview and retain the
source. Their `textDocument` JSON contains `path`, `destinationExists`,
`destinationSha256`, `format`, `encoding` and `save`. A new destination
needs `--write`; replacing an existing destination also requires its
`--expected-sha256` from the preview or `text-info`. Stale hashes return 4.
`recoveries` reports `recoveries`, `directory`, `limited` and `error`; invalid
records or a limited scan return 4. Without `--directory` it uses the selected
settings profile's recovery folder.

`code editorconfig <file>` prints the `.editorconfig` properties that apply to
a file, which need not exist yet (its folder must), each with the file, line
and section that set it, what they mean, and the `.editorconfig` files read on
the way up, the root one marked. JSON reports `editorconfig.path`, `applies`,
`files` (`path`, `root`, `error`), `sources`, `properties` (`name`, `value`,
`file`, `line`, `section`), `resolved` (`indentStyle`, `indentSize`,
`tabWidth`, `endOfLine`, `charset`, `trimTrailingWhitespace`,
`insertFinalNewline`, null where unset) and `warnings`. Exit 0 means resolved,
whether or not anything applies; 1 a missing folder; 2 no file named, or a
folder:

```sh
slopstudio --cli code editorconfig ./progs/client.qc --json
```

An original remains untouched unless it is explicitly chosen as the destination
and its replacement is approved. These checks protect against ordinary concurrent
edits; they do not provide a filesystem transaction against hostile path swaps.

JSON uses the normal result envelope with a `textDocument` object. It contains
`path`, `encoding` (`UTF-8`, `UTF-16 LE`, `UTF-16 BE`, `ISO-8859-1` or `CP437`),
`encodingSource` (`detected`, or `forced` by `--encoding`), `highBytes` (the
bytes 0x80-0xFF of an 8-bit or CP437 file), `endOfFileMarker`, `byteOrderMark`,
`sha256`, `byteCount`, `editable`, `truncated`, `preferredLineEnding`,
`lineEndings` counts, `finalNewline`, and `error`. A QuakeC file with gold text
reports `"encoding": "ISO-8859-1"`, `"editable": true` and exits 0. Format
fields describe the source snapshot; `editable: false` means
decoding or size validation failed and preview metadata can be incomplete.
For a truncated read, `byteCount` is the bounded read size and `sha256` is empty.
An eligible save also reports `save.dryRun`, `succeeded`, `changed`, `conflict`,
`bytesWritten`, `outputSha256`, and `error`. Preview and unchanged saves write
zero bytes. Usage errors return 2, missing targets 3, and validation/conflict
failures 4.

`text-document-smoke` verifies exact round trips, Unicode, mixed separators,
the 8-bit mode (every byte value, gold text, the UTF-8 coincidence, refusal of
characters above U+00FF with their line and column), CP437 (bytes 0x01-0xFF
round trip, the 128 distinct high characters, box drawing, never detected,
refusal of characters outside the table, conversion to and from UTF-8), the
end-of-file marker, line-ending and encoding conversion, input/output bounds,
conflict hashes, and CLI behavior including `--encoding`, `--input-encoding`
and `--output-encoding` with `cp437`.
`text-document-ui-smoke` uses direct offscreen widget calls to verify tab
metadata, editing, undo/save, conflict cancellation/overwrite, 8-bit editing,
and read-only previews, plus shared-map reload and unsaved Levels protection,
and the CP437 round: **Reopen with Encoding** offering DOS (CP437), a
byte-exact save, the refusal with its line and column, the Save As offer, and
a new studio reopening the session's tab as CP437. It renders the
readout and conflict dialog at 100% and 200% scale, high contrast, RTL, and
expanded translations. No OS input injection is used; real keyboard and
screen-reader use still requires manual acceptance testing.

`code-document-ui-smoke` covers drafts, Save As, tab merging, cancellation,
undo, Reopen with Encoding, Convert Line Endings, Toggle Gold Text, the
start-up recovery notice and recovery into the source's tab through direct
widget/service calls. It also checks the tab set: `&` in tab names, the caret
and language readouts, Ctrl+W, Save All, Revert File, Close Saved, Close to the
Right with one question, Reopen Closed File at the caret, Change Language Mode
on a draft with Toggle Line Comment, the question before Run Pipeline (Cancel
and Save All and Build), the one-question quit with Review Each, and session
carets written after a tab change but not on caret moves, then restored by a
new studio. `package-copy-ui-smoke` checks that package scripts, `progs.src`
and a WAD's `DECORATE` lump open editable and that Save stages them into the
package. `text-recovery-smoke` checks format-preserving
restoration, schema 2 and schema 1 records, 8-bit and CP437 drafts (a CP437
payload for DOS control codes), corruption rejection, limits, CLI export
(CP437 in its recorded encoding, and a refused `--output-encoding cp437`),
queued revisions and retirement of writes already in flight.

`code-index-smoke` verifies traversal pruning, Unicode, live-buffer precedence,
deleted open sources, partial-result bounds, cancellation, worker replacement,
incremental refresh (an unchanged tree read again reads 0 bytes from disk and
gives the same symbols; a changed or touched file is read again, a deleted one
drops out, a file changed just now is not kept, a buffer still wins, and results
read with another query are not reused) and CLI exit/JSON contracts. Link
fixtures run when the host permits symlink creation. `code-index-ui-smoke`
checks deferred navigation, caret guards, inactive tab edits, cancellation,
explicit refresh, a second refresh reusing unchanged files, the build entry
point rows (a progs.src row opens it and runs `code.build`, a CMakeLists.txt row
opens it), filtering, project switching and offscreen scaled/RTL rendering
through the real shell.

`code-files-smoke` covers filename classification, metadata queries, subtree
pruning, traversal bounds, worker cancellation/replacement, and CLI reporting.
`code-files-ui-smoke` checks event-loop row batches, selection, cached size queries,
refresh and cancellation, project switching, Code saves, and offscreen layouts at
100% and 200% with high contrast, RTL and expanded labels.
