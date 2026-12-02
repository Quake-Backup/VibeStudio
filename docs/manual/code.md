# Code, scripts and shaders

The **Code** page edits the text files in your project, such as QuakeC,
configs, shader scripts and entity definitions, with highlighting, search,
navigation and careful saves. The **Materials** page reads Quake III shader
scripts and checks the textures they use.

> [!NOTE]
> **Status: Partial.** The editor, project search and built-in navigation work
> and have automated tests, but have not been proven in real projects. Live
> diagnostics and semantic completion need a language server you install
> yourself. The Shaders page reads and checks scripts but cannot edit them
> graphically yet.

## Open files

Choose **Code** on the rail, or press <kbd>Ctrl</kbd>+<kbd>7</kbd>
(<kbd>Cmd</kbd> on macOS). The page header holds **New File**, **Refresh
Tree**, **Save**, **Build**, **Find in Project** and **Index Code**, while the
left sidebar folds down to its **Files** and **Outline** icon tabs and the
**Output** drawer along the foot stays collapsed until diagnostics, search
results or quick info need it. With a project open:

- The **Files** tab lists the project's source and text files. The list fills
  in the background; **Refresh Tree** scans again after you add files outside
  SlopStudio. Files you save or create here appear and update without a
  rescan. Right-click a file or folder (or press the **Menu** key) for
  **Open With**, **New File Here…**, **New Folder…**, **Rename…**, **Move to
  Recycle Bin**, **Find in Folder…**, **Reveal in File Manager**, **Copy Path**
  and **Copy Relative Path**. A renamed file stays open in its tab; Move to
  Recycle Bin asks first and never deletes a file outright.
- The **Outline** tab lists the functions, shaders or entity classes in the
  open file; select one to jump to it. In a file of more than about half a
  megabyte the outline and the built-in diagnostics stand down, as folding
  does, and say so; a language server's diagnostics still show.
- **Go to File** (<kbd>Ctrl</kbd>+<kbd>P</kbd>) opens any project file from
  anywhere in the studio. Your open tabs come first. Type a line after the
  name, such as `client.qc:120` or `client.qc:120:8`, to open the file there,
  or paste a full path to open a file from outside the project. On the Code
  page, shaders and entity definitions open here as text;
  <kbd>Shift</kbd>+<kbd>Enter</kbd> opens any choice as text, a map included.
- **File** > **Open File…** opens any text file, in the project or not.
  **File** > **Open Recent** > **Code Files** reopens a file here.
- Starting SlopStudio with `--open progs/client.qc:120` (or `:120:8`) opens
  the file on the Code page at that line, as a compiler prints it. When
  SlopStudio is already running, the file opens there instead; see
  [Open files from other tools](#open-files-from-other-tools).
- **New Text File** (<kbd>Ctrl</kbd>+<kbd>N</kbd> on this page) starts an
  untitled tab.

Each file opens in its own tab, and a dot marks unsaved changes.
<kbd>Ctrl</kbd>+<kbd>Page Down</kbd> and <kbd>Ctrl</kbd>+<kbd>Page Up</kbd>
move between tabs, and <kbd>Ctrl</kbd>+<kbd>W</kbd> or
<kbd>Ctrl</kbd>+<kbd>F4</kbd> closes one. Right-click a tab for **Close
Others**, **Close to the Right**, **Close Saved**, **Close All**, **Revert
File** and **Copy Path**; closing several files with unsaved changes asks once,
listing them. **Reopen Closed File** (<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>T</kbd>)
brings back the last files you closed, about twenty of them, at the caret and
scroll position they had. **Revert File** discards a tab's unsaved changes and
shows the file as last saved.

The bar above the editor shows the file's folders; click a folder to open
another file from it. At its right end, **Ln** and **Col** give the caret's
line and column (a tab counts to the next tab stop) and how much is selected;
click them to go to a line. Beside them is the file's language: click it, or
use **View** > **Change Language Mode…**, to read the file as another
language, which sets its highlighting, comments and checks. This is how an
untitled document becomes QuakeC before it is saved. The choice is kept for
the file in the session.

When SlopStudio starts again it reopens the files that were open, each at its
caret, selection and scroll position, with the one that was in front in front.

### Split the editor

**View** > **Editor Groups** > **Split Editor Right**
(<kbd>Ctrl</kbd>+<kbd>\\</kbd>) shows the current file in a second editor
group beside the first, at the same place. Both views are the same document:
an edit, **Undo** and the unsaved mark show in both, and saving either saves
it. Each group has its own tabs, caret, scroll and find bar, and a file can be
open in one group or both. Right-click a tab for **Split Right** and **Move to
Other Group**.

The group you last clicked or typed in is the active one, marked by a line over
its tabs: the readouts, **Problems**, the outline, find, Save, Go to Definition
and every other command act on its file, and a file you open goes into it.

| Action | Keys |
| --- | --- |
| Split Editor Right | <kbd>Ctrl</kbd>+<kbd>\\</kbd> |
| Focus Other Group | <kbd>F6</kbd> |
| Move to Other Group | <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>Right</kbd> or <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>Left</kbd> |
| Next or previous tab in the group | <kbd>Ctrl</kbd>+<kbd>Page Down</kbd>, <kbd>Ctrl</kbd>+<kbd>Page Up</kbd> |

Closing a tab closes that view; only a file's last view asks about unsaved
changes. A group left with no tabs closes, and **Join Groups** brings the
second group's tabs into the first without closing anything. Zoom, word wrap,
whitespace marks and sticky headers are the same in both groups, and folding
belongs to the file, so a fold shows in both views; with word wrap on, a file
shown in both groups of different widths wraps to the wider one. In a
right-to-left layout the second group opens on the left. The session keeps
both groups, their tabs and the active group.

### Open files from other tools

`slopstudio --open <file>` opens a file from a terminal, a compiler's error
list or another editor. Give a place as compilers print one, such as
`progs/client.qc:120`, `client.qc:120:8` or `client.qc(120,8)`, and the file
opens on the Code page at that line and column. Repeat `--open` for several
files; a relative path is read from the folder the command runs in.

When SlopStudio is already running with the same settings, the files open in
that window, which comes to the front, and the new command ends at once. If a
question is waiting there, they open once you have answered it. A studio that
is busy and does not answer within about three seconds is left alone: a new
window opens the files instead and says why in its status bar. `--new-window`
always starts a separate studio. Studios of other users, and studios started
with another `--settings-file`, never receive each other's files. Windows may
only flash the studio's taskbar button instead of bringing it to the front.

Set up another tool to run the SlopStudio program with arguments like these:

| Tool | Arguments |
| --- | --- |
| A terminal, after a compiler names a place | `--open progs/client.qc:120` |
| Visual Studio Code task | `--open "${file}:${lineNumber}"` |
| Notepad++ **Run** | `--open "$(FULL_CURRENT_PATH):$(CURRENT_LINE)"` |

### Scripts inside a package

Activate a script, config, shader, source file or a WAD's script lump (such as
`DECORATE`, `ZSCRIPT`, `MAPINFO` or `SNDINFO`) on the **Packages** page and it
opens here. An entry of a folder opened as a package is the file itself. An
entry of a PK3, PAK, ZIP or WAD opens as a copy whose **Save** stages your text
back into the open package, as **Materials** does: the tab is marked saved, and
the package file is written when you save the package. Right-click the tab for
**Reveal in Packages**. **Save File As…** offers the entry's own path under the
project. A path the package holds more than once opens read-only, since Save
could not tell which one to replace.

## Supported files

| Language | Files | Highlighting |
| --- | --- | --- |
| QuakeC | `.qc`, `.qh`, `progs.src`, `csprogs.src`, `menu.src` | Yes |
| Console config | `.cfg`, `.rc`, `.scr`, `.skin`, `KEYCONF` | Yes |
| idTech3 shader | `.shader` | Yes |
| Quake III menu script | `.menu` | Yes |
| Quake III arena and bot info | `.arena`, `.bot` | Yes |
| Map source | `.map`, `.ent` | Yes |
| Entity definitions (QuakeED, Doom 3, forge game data) | `.def`, `.fgd` | Yes |
| idTech4 material, GUI and script | `.mtr`, `.gui`, `.script` | Yes |
| idTech4 declarations | `.sndshd`, `.prt`, `.af`, `.fx`, `.pda`, `.lang`, `.guide` | Yes |
| ACS | `.acs` | Yes |
| DECORATE | `.dec`, `DECORATE` | Yes |
| ZScript | `.zs`, `.zsc`, `ZSCRIPT` | Yes |
| MAPINFO, SNDINFO and ANIMDEFS | `MAPINFO`, `ZMAPINFO`, `EMAPINFO`, `UMAPINFO`, `SNDINFO`, `ANIMDEFS` | Yes |
| DeHackEd and BEX patches | `.deh`, `.bex`, `DEHACKED` | Yes |
| Other ZDoom text lumps | `GLDEFS`, `MENUDEF`, `SBARINFO`, `TEXTURES`, `LANGUAGE`, … | Comments, strings and numbers |
| C and C++ | `.c`, `.cpp`, `.h`, `.hpp`, … | Yes |
| Python, Lua and Meson | `.py`, `.lua`, `meson.build` | Yes |
| INI settings | `.ini`, `.conf` | Yes |
| JSON | `.json`, `.slopworkspace`, `.sloppackage` | Yes |
| Plain text and others | `.txt`, `.md`, `.xml`, `.yaml`, … | No |

A Doom lump is recognised by its name with or without a suffix, so
`DECORATE`, `zmapinfo.txt` and `SNDINFO.lmp` all open in their language.
Comments, strings and code are read in one pass along each line: `//` inside a
string, or `;` between console commands, is never taken for a comment.
**Toggle Line Comment** uses each language's own comment, such as `//` in
Quake III menus and `#` in DeHackEd patches.

A file larger than 256 KiB is highlighted a slice at a time, the lines in view
first, so it opens at once and you can keep reading and typing while the rest
is coloured. The activity ring beside the status bar's **Activity** button
turns until it is done. A theme change colours the open tab straight away and
each other tab when you next show it.

Files open in UTF-8 (with or without a byte-order mark), UTF-16 with a
byte-order mark, or as **8-bit (ISO-8859-1)** text. A file that is not valid
UTF-8, such as a QuakeC script with gold text in its `centerprint` strings or a
cp1252 comment, opens editable in the 8-bit mode and saves back byte for byte;
the readout names the encoding. An 8-bit file cannot hold a character above
U+00FF (such as €): **Save** says which line and column, and **Save File As…**
offers UTF-8 instead. **File** > **Reopen with Encoding…** reads the file again
as UTF-8, as 8-bit text (for 8-bit bytes that happen to read as UTF-8), or as
**DOS (CP437)**: the MS-DOS character set of Doom-era DEHACKED patches, readmes
and configs, whose box drawing, accented letters and signs then show as they
did in DOS. Every byte sequence is valid CP437, so it is never detected; you
choose it, and the tab keeps it when you save, reopen the session or recover
unsaved text. A DOS file holds only the 256 characters of its table, and
**Save** names the line and column of any other, as for 8-bit files.
**Edit** > **Convert Line Endings…** makes the next save use LF or CRLF (one
undoable change), and **Edit** > **Toggle Gold Text** switches the selection
between Quake's white and gold text in an 8-bit file. In an 8-bit file, gold
characters (bytes 0x80-0xFF) show in gold on a gold tint, readable in every
theme, and control characters that fonts draw as nothing, such as 0x85, show as
a small box holding their code; hover over one to read what it is, for example
"Gold 'A' (0xC1)". UTF-32, files with NUL
bytes and files over 4 MiB open read-only, with an explanation. Maps opened with **Go to File** or by dropping
them on the window go to **Levels**; the **Files** tab opens them here as text.
Entity definitions (`.def`, `.fgd`, `.ent`) opened from elsewhere become what
**Levels** checks maps with only when it has no definition path of its own;
otherwise they open here as text, and a notice offers **Use as Entity
Definitions**. A `.ent` file in a `maps` folder is a map's own entity lump and
always opens as text.

## Edit text

The editor indents new lines to match, one step deeper after an opening brace.
<kbd>Tab</kbd> types one step of the file's own indentation (a tab, or as many
spaces as the file indents by), and with several lines selected indents them
all; <kbd>Shift</kbd>+<kbd>Tab</kbd> outdents. In leading spaces,
<kbd>Backspace</kbd> takes a whole step away. <kbd>Home</kbd> goes to the first
character of the line's text, and pressed again to the very start.
<kbd>Shift</kbd>+<kbd>Enter</kbd> starts a new line as <kbd>Enter</kbd> does, so
no invisible line separator ever reaches the saved file; a pasted one becomes a
line break too. Because Tab indents, <kbd>Ctrl</kbd>+<kbd>Tab</kbd> and
<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Tab</kbd> move the keyboard focus out of
the editor.

When the file's folder, or one above it, has an `.editorconfig`, its settings
come first: `indent_style` and `indent_size` set what Tab types, and
`tab_width` how wide a tab is (4 otherwise). Hover over the readout at the
bottom of the editor to see which `.editorconfig` applies and what it sets.
Saving follows it too (see [Save your work](#save-your-work)).

Brackets and quotes close themselves: type `(` and you get `()` with the caret
inside, type `)` and the caret steps over it, and <kbd>Backspace</kbd> right
after `(` deletes both. <kbd>Enter</kbd> between `{` and `}` puts the brace on
its own line with an indented line between. Typing a bracket or quote with text
selected wraps the selection. Nothing closes itself inside a comment, and an
apostrophe after a word stays an apostrophe. **Edit** > **Text** >
**Auto-Close Brackets and Quotes** turns this off and on. Bracket highlighting
and **Go to Bracket** pass over brackets inside strings and comments.

| Action | Keys |
| --- | --- |
| Toggle line comment | <kbd>Ctrl</kbd>+<kbd>/</kbd> |
| Toggle block comment | <kbd>Shift</kbd>+<kbd>Alt</kbd>+<kbd>A</kbd> |
| Duplicate lines | <kbd>Ctrl</kbd>+<kbd>D</kbd> |
| Delete lines | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>K</kbd> |
| Insert a line below or above | <kbd>Ctrl</kbd>+<kbd>Enter</kbd>, <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Enter</kbd> |
| Join lines | <kbd>Ctrl</kbd>+<kbd>J</kbd> |
| Move lines up or down | <kbd>Alt</kbd>+<kbd>Up</kbd>, <kbd>Alt</kbd>+<kbd>Down</kbd> |
| Expand or shrink the selection | <kbd>Shift</kbd>+<kbd>Alt</kbd>+<kbd>Right</kbd>, <kbd>Shift</kbd>+<kbd>Alt</kbd>+<kbd>Left</kbd> |
| Go to the matching bracket | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>\\</kbd> |
| Add a caret above or below | <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>Up</kbd>, <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>Down</kbd> |
| Select a column, up or down | <kbd>Shift</kbd>+<kbd>Alt</kbd>+<kbd>Up</kbd>, <kbd>Shift</kbd>+<kbd>Alt</kbd>+<kbd>Down</kbd>, or <kbd>Alt</kbd>+drag |
| Put a caret on every occurrence | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>L</kbd> |
| Fold or unfold a block | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>[</kbd>, <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>]</kbd> |
| Word wrap | <kbd>Alt</kbd>+<kbd>Z</kbd> |
| Go to line | <kbd>Ctrl</kbd>+<kbd>L</kbd> |
| Go to symbol | <kbd>Ctrl</kbd>+<kbd>T</kbd> |
| Zoom the editor | <kbd>Ctrl</kbd>+<kbd>=</kbd>, <kbd>Ctrl</kbd>+<kbd>-</kbd>, or <kbd>Ctrl</kbd>+wheel |

**Edit** > **Lines** also has **Sort Lines** (the selected lines, ignoring case
first) and **Trim Trailing Whitespace** (the selected lines, or the whole file);
**Edit** > **Text** has **Upper Case** and **Lower Case** (the selection, or the
word at the caret); **Edit** > **Selection** has **Select to Bracket**. Each
edit is one undo step, and a read-only copy says why it cannot be changed.
Expand Selection widens in steps: the word, the inside of the quotes or
brackets around it, those quotes or brackets too, the line, the block, then the
file.

With several carets (added with the keys above, a column dragged with
<kbd>Alt</kbd> held, or one on every use of a name), typing, <kbd>Backspace</kbd>,
<kbd>Delete</kbd>, <kbd>Tab</kbd>, <kbd>Enter</kbd> and the arrow keys act at
each caret. As with one caret, a run of typing undoes in one step, and so does a
run of <kbd>Backspace</kbd> or <kbd>Delete</kbd>; moving the carets starts a new
step. Pasting as many lines as there are carets gives one line to each. <kbd>Esc</kbd>, a click or any other key
goes back to one caret.

Besides `{ }` blocks, comments over several lines (QuakeED entity descriptions
among them) fold, and so do `#if` … `#endif` blocks in C, C++ and QuakeC.
You can also fold a block by clicking its marker in the line-number margin, or
use **View** > **Fold All** and **Unfold All**. **View** > **Sticky Headers**
keeps the first lines of the blocks you are scrolling through pinned above the
text. **View** > **Word Wrap** wraps long lines at the edge of the editor, and
**View** > **Show Whitespace** marks spaces, tabs and line ends; SlopStudio
remembers both, and auto-close, between sessions. Code always reads left to
right, also when the studio's language is written right to left.

## Find and replace

- <kbd>Ctrl</kbd>+<kbd>F</kbd> opens the find bar. <kbd>Enter</kbd> or
  <kbd>F3</kbd> finds the next match, <kbd>Shift</kbd>+<kbd>Enter</kbd> or
  <kbd>Shift</kbd>+<kbd>F3</kbd> the previous one, and <kbd>Esc</kbd> closes
  the bar. Every match in view is shaded, and the bar counts them ("3 of 12").
  A search that finds nothing, as while a word is half typed, leaves the caret
  and the view where they were.
- The buttons beside the field narrow the search, and SlopStudio remembers
  them: **Match case** (Aa), **Whole word** (ab: `self` no longer matches inside
  `self_health`), and **Regular expression** (.\*), matched within each line,
  such as `item_\w+` or `^\s*void\(\)`.
- **In selection** (≡) keeps the search, and Replace All, inside the selected
  text. Select several lines before <kbd>Ctrl</kbd>+<kbd>F</kbd> or
  <kbd>Ctrl</kbd>+<kbd>H</kbd> and it turns on by itself; the range is tinted
  while the bar is open, and closing the bar turns it off.
- <kbd>Ctrl</kbd>+<kbd>H</kbd> adds **Replace with**. **Replace**
  (<kbd>Enter</kbd>) replaces the current match and moves on; **Replace All**
  (<kbd>Ctrl</kbd>+<kbd>Enter</kbd>) replaces every match as one undo step. With
  **Regular expression** on, the replacement can use `$1` or `\1` for a
  captured group, `$0` for the whole match, `$$` for a dollar sign, and `\n` or
  `\t` for a line break or a tab: find `seta (\w+)` and replace with `set \1`.
  A pattern that does not compile says what is wrong in place of the count.

To search the whole project:

1. Choose **Find in Project** (<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>F</kbd>).
   **Find** starts with the selection, or the name at the caret.
2. Type in **Find** and, if you like, set **Match case**, **Whole words**,
   **Regular expression** (with `$1` and `\1` in the replacement, as in the
   find bar), and **Include** or **Exclude** file patterns such as
   `*.qc;*.qh`.
3. Choose **Search**. Results appear in **Search Results**; activate one to open
   its file at that line.
4. To replace, tick **Replace with**, type the replacement (leave it empty to
   delete the matches) and choose **Search** again to review every change
   before and after, then choose **Apply Preview…**.

Applying checks that no file has changed since the preview. Open files receive
ordinary unsaved, undoable edits; other files are saved directly in their
original encoding and line endings. Searches include unsaved text in open tabs.

## Navigate code

| Action | Keys |
| --- | --- |
| Go to Definition | <kbd>F12</kbd>, or <kbd>Ctrl</kbd>+click |
| Show All Definitions | <kbd>Ctrl</kbd>+<kbd>F12</kbd> |
| Go to Project Symbol | <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>T</kbd> |
| Go back or forward | <kbd>Alt</kbd>+<kbd>Left</kbd>, <kbd>Alt</kbd>+<kbd>Right</kbd> |
| Find All References | <kbd>Shift</kbd>+<kbd>F12</kbd> |
| Complete Name | <kbd>Ctrl</kbd>+<kbd>Space</kbd> |
| Quick Info, Parameter Hints | <kbd>Ctrl</kbd>+<kbd>I</kbd>, <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Space</kbd> |
| Rename Symbol | <kbd>F2</kbd> |
| Next or previous problem | <kbd>F8</kbd>, <kbd>Shift</kbd>+<kbd>F8</kbd> |

Without a language server, these come from a project index of declarations.
**Index Code** on the page header builds it, and the **Index** tab shows its
results and keeps your place in them. The index is kept while you type: the
open files' current text stands in for their saved copies, so completion and
**Go to Definition** know a name the moment you have typed it. It is read again
from disk only after a save, a change outside the studio, **Refresh Tree** or
**Refresh Index**, or a switch of project, and only a scan you ask for is listed
in the Activity Center. A refresh reads only what changed: a saved file whose
size and modification time are the same as at the last scan is not read again,
a new or changed file is, and a deleted one drops out. The Index status says how
many files were unchanged. With no project open, a file's own folder is indexed,
not the folders below it; open a project to index all of it.

The **Index** tab also lists the project's **Build entry points**: `progs.src`
files, `Makefile`, `CMakeLists.txt`, `meson.build`, ACS scripts and `.q3asm`
lists. Activate a `progs.src` row to open it and build it with **Build**
(<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>B</kbd>); any other row opens the file.

**Go to Definition** opens the best definition straight away (a function body
before its prototype, a class before a comment naming it), and the status bar
says how many others there are; **Show All Definitions** lists them all. In Doom
3 scripts a qualified name (`map_test::open_door`, `monster_imp::attack`) is
looked up in its own namespace or object. **Go to Project Symbol** finds a name
in any project file. **Quick Info** and pointer
hints show a name's declaration and the comment above it (with a QuakeC
builtin's number); **Parameter Hints** show the call's declaration with the
argument at the caret marked. **Find All References** searches the name as a
whole word in the files of the open file's language (matching any case in
configs, shaders and entity files). Each row under **Search Results** says
whether the use is **code**, a **comment** or a **string**, and the definition
comes first, marked **definition**. **Rename Symbol** prepares the same search
as a replace preview, which you review before **Apply**. It renames the uses in
code only: uses in comments and strings stay as they are, and the status says
how many were left. Turn on **Include comments and strings** under **Search
Results** to rename those too; the preview is prepared again.
Completion offers the language's keywords, the project's names, and the open
file's own names outside its comments (and, in QuakeC, strings).

**Go to Definition** on a path follows it to the asset. Put the caret inside
the string of a `precache_sound`, `precache_model`, `setmodel`, `sound`, a
Quake III menu's image or model, an `exec` in a config, a DECORATE or SNDINFO
name, or on a stage's image in a shader (`map textures/base_wall/foo.tga`), and
<kbd>F12</kbd> or <kbd>Ctrl</kbd>+click opens it on its page: a sound on
**Audio**, a model on **Models**, an image on **Textures**, a shader on
**Materials**, a map on **Levels** and a script here. SlopStudio looks in the
project and the open package and, when neither has it, the game's own packages
(once **Package and Release** has indexed the installation); a list appears
when more than one place has it, and the status bar says when none does. A file in the game's own
packages opens by opening that package on **Packages**, so it is always listed
rather than opened straight away.

Right-click in the editor for **Go to Definition**, **Find All References** and,
in QuakeC, C and entity-definition files, **Find Maps Using Class**, which lists
under **Search Results** the project maps that place the class named at the
caret. In a `.shader` or `.mtr` file, **Preview in Materials** opens the script
on the **Materials** page with the material at the caret selected (it offers to
save your edits first, since Materials reads the saved file). In a `.map` file,
**Open in Levels** opens the saved map there. **Reveal in Files** selects the
open file in the **Files** tab. **Go To Line** (<kbd>Ctrl</kbd>+<kbd>L</kbd>)
takes a line, or a line and column such as `120:8`.

The index reads declarations, never comments, strings or function bodies:
QuakeC functions, builtins (with their numbers), prototypes, fields, globals,
constants and `$frame` names; C macros, types, struct members, enum values,
globals, prototypes and functions; shader names; entity classes from `.def`
and `.fgd` files (an FGD `@BaseClass` is listed as a base class); DECORATE and
ZScript actors, SNDINFO sounds, MAPINFO maps and editor numbers; Quake III
menus; config aliases and cvars; ACS scripts; Doom 3 script objects and GUI
windows. A QuakeC spawn function carries its `QUAKED` comment as its
description rather than appearing twice, and **Go to Definition** goes straight
to a function body before a prototype or an entity class.

The **Problems** tab lists what SlopStudio's checks find in the open file:
unterminated strings, unbalanced braces, unknown shader directives and
malformed key/value pairs. Braces and quotes inside comments, strings and (in
C, QuakeC, ACS and ZScript) character literals, vectors and `#` lines are not
counted. The last build's findings for the open file are listed too, each
with the stage that reported it, and so are a connected language server's.
Problems are underlined from the column where they start; hover over one to
read it. <kbd>F8</kbd> and the problem count above the editor go to the next
one, at its column. **This File** and **Project** at the top of the tab choose
the scope: **Project** adds the problems of every indexed file, with open
files checked as they are now rather than as saved. Right-click a problem to
**Copy** it or **Ask Assistant About This Problem**, which sends the lines
around it. `code check` runs the same checks from the command line.

## Save your work

**Save** (<kbd>Ctrl</kbd>+<kbd>S</kbd>) keeps the file's encoding, byte-order
mark, line endings and final newline, and **Save File As…**
(<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>S</kbd>) writes a copy. **Save All
Files** (<kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>S</kbd> on this page) saves every
open file with unsaved changes, such as the files a project replace edited,
without leaving the tab you are on; an untitled document asks where to go.

- When an `.editorconfig` applies, **Save** and **Save File As…** also do what
  it asks, as one step that **Undo** takes back: `trim_trailing_whitespace`
  removes spaces and tabs at the ends of lines, and `insert_final_newline`
  adds a final line break or removes it. An untitled document's first
  **Save File As…**, and the first save of an empty file such as one **New
  File Here…** made, also take its `end_of_line` (LF, CRLF or CR) and `charset`
  (UTF-8, UTF-8 with a byte-order mark, 8-bit or UTF-16). Files that already
  have content keep their own line endings and encoding.
- If the file changed on disk since you opened it, SlopStudio asks before
  writing; **Cancel** is the default and keeps both versions.
- When another program changes an open file, a tab without unsaved edits
  reloads by itself. For a tab with unsaved edits a notice above the page asks
  first, without moving you to it or stopping your work: **Reload** discards
  your edits, **Keep Mine** keeps them. When several such files change at
  once, such as after a branch switch, the one notice names them all.
- A deleted file can be written again from its tab with **Recreate**. A
  read-only preview that is deleted is not counted as unsaved, so closing it
  or quitting does not ask.
- Quitting with unsaved files asks once, listing them: **Save All**,
  **Discard All**, **Cancel**, or **Review Each…** to answer file by file.
- If the file is a map with unsaved edits in **Levels**, save or discard those
  edits first.
- Unsaved work is checkpointed every few seconds. After a crash, a notice says
  how many unsaved text documents can be recovered; **Review** (or **File** >
  **Recover Text Documents…**) lists the copies. **Recover** puts the edits back
  into the file's own tab, unsaved, when the file is unchanged since, so one
  Undo returns to the file on disk; otherwise it opens a draft whose
  **Save File As…** starts beside the original.

Builds, launches and releases read the files on disk. Before **Run Pipeline**,
**Build and Launch**, **Run Profile**, **Re-run Last Compile**, a Levels
compile, **Prepare Build Workspace** or **Package and Release** starts, any open
file with unsaved changes under the project, the build input's folder or the
map's folder is listed: **Save All and Build** saves them first, **Build Saved
Files** goes ahead with what is on disk, and **Cancel** starts nothing.

Saving also brings the other pages that read the file up to date, without a
**Load** or **Reload** by hand: an entity definition file (`.def`, `.fgd`,
`.ent`, or a `.qc` with `QUAKED` comments) that Levels reads is loaded again;
a `.shader` or `.mtr` refreshes the Levels camera's materials and its material
filters, and Materials reads the script again (where it has unsaved edits of
its own, its **Save** then asks before replacing your version); and the
**Script Outline** reads the script again when it shows it.

## Build QuakeC game code

**Build** on the toolbar (<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>B</kbd>) compiles
the `progs.src` beside the open file, or in the nearest folder above it inside
the project, with a QuakeC compiler you install (FTEQCC or GMQCC). The build
runs in the background and the Code page stays in front; the status bar says
when it finishes and how many problems it found. Press <kbd>F4</kbd> to step
through them: each opens its file here at the line and column the compiler
named. The build is the Build page's **QuakeC progs** pipeline, so its log,
command manifest and **Problems** list are there too. See
[Build QuakeC game code](build-and-launch.md#build-quakec-game-code) for
installing the compiler and where the progs file goes.

## Connect a language server (optional)

A language server, such as `clangd` for C and C++, adds live diagnostics,
symbol information, parameter hints, smarter completion, formatting and
renaming. SlopStudio does not include or install one.

1. Open the **Language Server** tab below the editor.
2. Choose the server program by its full path, then enter the language
   identifier and the file extensions it handles.
3. Add any arguments, one per line, under **Arguments and log**. The same
   section takes **Initialization options** and **Settings** as JSON objects,
   for servers configured that way (clangd's `fallbackFlags`, such as
   `{"fallbackFlags": ["-Icode/game", "-DQAGAME"]}`, help a Quake III game
   folder that has no compile database).
4. Choose **Connect**. **Disconnect** stops the server. The command palette has
   **Connect Language Server**, **Disconnect Language Server** and **Restart
   Language Server** too; they act on the server for the open file's language.

Each project remembers its own servers, one **Profile** for each language,
such as clangd for the C game code and a QuakeC server for the progs. Choose
**Add Profile** and pick **C and C++ (clangd)**, **QuakeC** or **Another
Language**, then set it up as above; **Profile** switches between them and
**Remove Profile** forgets one (disconnect it first). Each profile connects on
its own, so several can run at once, and each file is served by the profile
whose extensions match it. A project with no profiles of its own shows the
**Studio default**, the setup you last connected; connecting, adding or
removing a profile, or turning on automatic connection, makes the set the
project's own. Profiles are kept in your settings on this computer, not in the
project, because program paths and the trust you give a program belong to you
and this machine.

The server runs with your account's permissions and sees the matching files in
your project, including unsaved text, so choose one you trust. It never starts
by itself unless you ask it to:

- Tick **Connect automatically for this project** to start this profile's
  server when the project opens one of its files, such as a restored tab or a
  file you open. Ticking it records the program's path and its SHA-256, shown
  beside the box.
- Before each automatic start the program is read again. If it has changed
  (an update, say), moved or gone, nothing is started: the tab, the status bar
  and the Activity Center say why. Choose **Connect** to approve the program
  as it is now, or clear the box.
- An automatic start is listed in the Activity Center as **Connect Language
  Server Automatically**. **Disconnect** keeps it from reconnecting until the
  project is opened again.

A new project stops the old project's servers. If a server exits unexpectedly it is restarted
automatically, at most three times in three minutes, each restart listed in the
Activity Center; after that the tab says so and waits for you. Work the server
reports, such as indexing a large tree, shows in the tab with its progress and
turns the status bar's activity ring. An open file the server cannot be given
(a read-only preview, or one past the size limits) is named in the tab and
left out, while the others stay shared; commands on it use the project index.
The log under **Arguments and log** grows at its end and keeps your place.
When the server finds no definition or no references (common without a
compile database), the project index answers instead and the status bar says
so. When connected, these commands use it:

| Command | Keys |
| --- | --- |
| Quick Info | <kbd>Ctrl</kbd>+<kbd>I</kbd> |
| Parameter Hints | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Space</kbd> |
| Format Document, Format Selection | <kbd>Alt</kbd>+<kbd>Shift</kbd>+<kbd>F</kbd>, <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>F</kbd> |
| Rename Symbol | <kbd>F2</kbd> |
| Code Actions | <kbd>Ctrl</kbd>+<kbd>.</kbd> |

Rename and code actions show every proposed change in **Search Results** before
you apply them. For the AI-based alternative, right-click in the editor and
choose **Ask Assistant About Selection** (see [AI assistant](ai.md)).

## Inspect shader scripts

Shader scripts and Doom 3 materials have their own page: **Materials** on the
rail (<kbd>Ctrl</kbd>+<kbd>8</kbd>) previews them live and edits them as text
or as nodes; see [Materials and shaders](materials.md). Its **Script Outline**
tab keeps the older tree view of one shader script: choose **Open Script**, or
type a path and choose **Inspect**.

The outline lists every shader with its stages, blend modes and the textures
it references. Textures missing from the open package are marked, so open the
game's or project's package first. The filter searches shader names, stages
and textures.

- Activate a texture row to show the texture, or a shader or stage row to open
  the script in **Code** at that line.
- Right-click a row for **Show Texture**, **Open in Code Editor**, and
  **Copy Shader Name** or **Copy Texture Path**.

The outline is read-only; edit scripts on the **Materials** tab or as plain
text in **Code**. `shader set-stage` on the command line changes one stage
setting and writes the result to a new file; the `material` commands cover
much more (see [Materials and shaders](materials.md)).

## Command-line equivalents

```sh
slopstudio --cli code index ./mymod --find monster --json
slopstudio --cli code check ./mymod/progs
slopstudio --cli asset find ./mymod --find player --whole-word --include "*.qc;*.qh" --json
slopstudio --cli shader inspect ./scripts/common.shader --package ./baseq3 --json
```

<details>
<summary>All code and shader commands</summary>

| Task | Command |
| --- | --- |
| Index symbols and diagnostics | `code index` |
| Run the Problems checks on a file or folder | `code check` |
| Show the `.editorconfig` settings that apply to a file | `code editorconfig` |
| List project source files | `code files` |
| Check a file's encoding and hash | `code text-info` |
| Create, save or copy a file safely | `code text-create`, `code text-save`, `code text-save-as` |
| List or restore recovery copies | `code recoveries`, `code text-recover` |
| Use a language server without the GUI | `code language-server` |
| Search or replace across the project | `asset find`, `asset replace` (add `--regex` for a regular expression, with `$1` or `\1` in `--replace`) |
| Read a shader script and check its textures | `shader inspect` |
| Change one shader stage setting | `shader set-stage` |
| Build QuakeC progs from a `progs.src` | `build run quakec-progs --input ./src/progs.src --watch` |
| List entity classes, check a map's entities | `entity definitions`, `entity validate` |

</details>

The `code text-…` commands and `asset replace` only preview until you add
`--write`. See [Command line](cli.md) for details.

## Learn more

- [Code editor reference](../CODE_EDITOR.md): encodings, saving, recovery and limits.
- [Local language services](../LANGUAGE_SERVICES.md): setting up servers and what each feature does.
- [Project search](../PROJECT_SEARCH.md): scope, limits and partial writes.
