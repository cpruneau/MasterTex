# MasterTex

A LaTeX editor for large multi-file projects (Qt 6 / C++).

## User manual

The user manual is in [`docs/`](docs/index.html): plain HTML pages, no build step. Open
`docs/index.html` in a browser, or publish it with GitHub Pages
(Settings › Pages › Deploy from a branch › `main`, folder `/docs`).

## Build on macOS

You need Qt 6 (6.4 or newer), CMake, and the Xcode command-line tools (`xcode-select --install`).
For live collaboration you also need Rust, which builds the bundled Yrs CRDT library
(`third_party/yrs`) the first time; without it MasterTex builds without the Collaborate menu:

```sh
curl --proto '=https' --tlsv1.2 -sSf https://sh.rustup.rs | sh   # then open a new terminal
```

```sh
cd ~/Developer/MasterTex

# If Qt came from Homebrew (brew install qt):
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$(brew --prefix qt)"

# If Qt came from the Qt online installer, point at its macos folder instead, e.g.:
# cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=~/Qt/6.8.0/macos

cmake --build build -j8
open build/MasterTex.app
```

To open your book straight away:

```sh
open build/MasterTex.app --args /path/to/your/main.tex
```

To check how MasterTex reads a project without opening the GUI:

```sh
build/MasterTex.app/Contents/MacOS/MasterTex --dump /path/to/your/main.tex
```

## Standalone app (Qt bundled)

To get a `MasterTex.app` that runs on any Mac, including one without Qt installed:

```sh
cd ~/Developer/MasterTex
./deploy.sh            # dist/MasterTex.app and dist/MasterTex-<version>.dmg
./deploy.sh --no-dmg   # app only
QT_DIR=~/Qt/6.12.0/macos ./deploy.sh   # if Qt is not found automatically
```

It builds a Release version in `build-release/` and runs `cmake --install`, which uses Qt's
deployment support (macdeployqt) to copy the Qt frameworks and plugins into the app.
Then it re-signs the app ad hoc and checks that nothing still links to your Qt install.
The app is not notarized, so on another Mac you need to right-click it and choose Open
the first time you start it.

## Project layouts

Chosen in File › New Project… (and changeable in Options › Project Layout…, or by clicking
"Layout: …" in the status bar). Stored in `.mastertex/project.json` inside the book.

- **Classic** (small projects): all figures in `Figures/`, all papers and other material in `Papers/`,
  in the base folder; chapter files in `Chapters/`.
- **Master** (large projects): every part and chapter is a folder with its `main.tex`, a `Figures/`
  folder and an `Ancillary/` folder (reference papers, notes …); sections are .tex files in it.
- **FreeStyle**: you arrange the files; MasterTex never moves files or folders.

Existing books without a stored layout get one detected (folders with a chapter `main.tex` → Master,
a base `Figures/` → Classic, otherwise FreeStyle).

## What milestone 1 does

- **Projects**: File > Open Project… and choose the master `.tex`. MasterTex follows
  `\input`, `\include`, `\subfile`, `\import`/`\subimport`, reading live editor buffers,
  so the model includes unsaved edits.
- **Structure browser** (left), with three tabs:
  - *Outline*: parts, chapters and sections across all files, with figures and tables
    (caption, label, image files) nested under their section. Missing images are red.
  - *Files*: the include tree plus the bibliography files.
  - *References*: every label with its definition and all uses, undefined references,
    citations with their uses and `.bib` entries, entries never cited, and images with their uses.
  - A filter box searches all three tabs. Right-click any item to open it in a new window.
- **File browser** (left, top): the project folder. Double-click to open; images open in the default app.
- **Multiple windows**: File > New Window, File > Move Tab to New Window, or right-click
  "Open in New Window". All windows on the same file share one document: edits, undo and
  the unsaved marker stay in sync everywhere.
- **Undocking**: double-click a tab (or right-click > Undock, or View > Undock Editor, Shift+Cmd+U)
  to give that file its own window. Close that window, or use View > Dock Editor Back (Shift+Cmd+J),
  to return it to the tabs. Drag an undocked editor onto an edge of the main window to place it side
  by side with the tabs. Menus, shortcuts and the find bar act on whichever editor you are typing in.
- **PDF pane with SyncTeX**: View (Shift+Cmd+V) shows the PDF inside MasterTex, on the side of the editor
  chosen in View > PDF Pane Position.
  Cmd-click or double-click in the PDF jumps to that line of the source; Cmd-click in the editor
  (or Tools > Show Cursor Position in PDF, Cmd+Opt+P) scrolls the PDF there and highlights it.
  The pane reloads after each compile and keeps your page. Requires the Qt PDF module
  (Qt Maintenance Tool: Additional Libraries > Qt PDF); without it, View opens the system viewer.
- **Restructure** (Structure pane › Restructure…, or Tools › Restructure Document…, Cmd+Opt+T):
  drag chapters and section files in a draft of the book's tree — reorder them, move them to another
  part or chapter, promote or demote them. Commented-out chapters are shown (greyed) and can move too.
  The right-hand side lists every step Apply Changes will take: include lines moved between files,
  chapter folders moved with all their contents (figures, papers, notes), section files given their
  own chapter folder when promoted, headings shifted (\section → \chapter …), every path rewritten in
  every file (commented lines too), figures used only by the moved text moved with it. Labels,
  \ref and \cite need no change. Items keep their compiled/commented-out state.
  Every restructure is journaled in `.mastertex/restructure/` inside the book: if anything fails it
  rolls back, and Tools › Undo Last Restructure restores the book exactly. In a Git repository it also
  commits before and after. Headings written inside a file move too: their text (down to the next
  heading of the same level) gets a file of its own, placed according to the layout (Master: a .tex
  file in the chapter folder, or a new folder with Figures/ and Ancillary/ when it becomes a chapter;
  Classic: Chapters/; FreeStyle: beside the old file). Right-click › Put in Its Own File splits without
  moving.
  A missing file (red) can be fixed from the tree: double-click it (or right-click › Create or Find
  Missing File…). Either create it where the book expects it (first heading guessed from its
  neighbours, optional `% !TEX root` line, draft text, Lorem ipsum; Figures/ and Ancillary/ for a new
  chapter folder in the Master layout), or Search the Book for a file of that name — files the book
  already uses are never offered — or Browse… for it anywhere on the Mac, and move it into place (other \input lines pointing at it follow).
  Both are journaled like any book-wide change.
  **Add Figures Folders** / **Add Ancillary Folders** create `Figures/` or `Ancillary/` in every folder of
  the book (base folder, parts, chapters, section folders) that has none yet.
- **Rename…** (right-click in the Files browser): renames a file or folder of the book and updates every
  `\input`, `\include`, `\subfile`, `\includegraphics`, `\includepdf`, `\bibliography`, `\addbibresource` …
  that points at it or into it. Journaled, so Undo Last Book-Wide Change puts it back.
  The same **Rename File “…”…** is in the Structure pane's right-click menu (Outline, Files and
  References tabs): it renames the file holding a section, an included file, a .bib file or an image.
- **Replace in All Files** (Edit, Shift+Cmd+F): search the whole book (optionally every .tex in the
  folder), see every match with a checkbox, replace the checked ones in one undoable step.
- **Rebase Labels** (Edit › Rebase Labels): rebuild labels as `type:Chapter:Section:Subsection:Name`, each level
  a short name from its heading title (acronym in parentheses if any, else its first significant word; a section
  never repeats its chapter's name; same-named siblings get initials, e.g. ChargeBF / ChargeC). Optionally start
  with the Part and choose the depth (Section / Subsection / Subsubsection). One prefix per kind
  (eq, sec, ch, part, fig, tab, prob, thm …). Current file or the whole book; every reference in every
  .tex file of the folder follows. Clashes get -2, -3 …; labels defined twice point each reference to
  the nearest definition. A review list goes to the Checks pane.
- **Checks pane** (Tools › Checks): Check Eqs / Tabs / Figs (no label, label before caption, missing
  caption, references to missing labels or to commented-out chapters, duplicates, unused labels) and
  Figure & Ancillary Files (missing images — with the right file found by name and path; images in the
  wrong place for the layout; shared and unused images; papers and notes outside Ancillary/ (Master) or
  Papers/ (Classic)), with Fix Checked.
- All book-wide changes (restructure, rebase, replace in all files, figure fixes) are journaled:
  Tools › Undo Last Book-Wide Change restores them exactly.
- **Issues** (bottom): missing files and images, duplicate labels, undefined references,
  citations missing from the bibliography, unused labels, and errors from the last build.
  Double-click to jump to the place.
- **Build**: Tools > Run (Cmd+R) runs `latexmk`; Run All (Cmd+Shift+R) forces a full rebuild;
  View PDF opens the result. MasterTex adds `/Library/TeX/texbin` to the search path, because
  apps started from the Dock don't see your shell's PATH (MasterTex > Preferences > Build to change it).
- **Menus**: File, Edit, LaTeX, Tools, Math (symbol submenus, matrix), Wizards (figure, table,
  list, matrix, new chapter file, bibliography entry), Bibliography, Macros (placeholder),
  View, Options, Help.
- **Toolbars**: file and build operations, plus LaTeX constructs.
- **Edit**: selection and occurrence commands, line operations (delete, move, duplicate, sort,
  Control-A/E/K/U), text case (lower, upper, title case strict/smart), find & replace bar
  (case, whole word, regex with \1 references), go to line / previous & next change / back-forward
  toggle, bookmarks 1–9 (Cmd+1…9 to go, Cmd+Opt+1…9 to toggle), Unicode characters. macOS adds
  AutoFill, Start Dictation and Emoji & Symbols to the Edit menu itself.
- **Tools**: Build & View, Compile, Stop, View, Bibliography (bibtex or biber, chosen automatically),
  Glossary, Index, single engine runs, Clean, external Terminal, log view and gutter markers,
  Lorem ipsum, Check Spelling, Thesaurus (thesaurus database or macOS Dictionary), Find Repetitions,
  Version Control (commit, update, push, status, file history). User commands are a placeholder for now.
- **Completion and tooltips**: commands (built-in and the book's own \newcommand definitions),
  environments, labels, citation keys and packages as you type (Control-Space any time); tooltips with
  command help, label and citation details, and previews of math (typeset with the book's preamble)
  and figures; optional symbols in place of \alpha, \leq ….
- **Reviewing** (Review menu, View > Review Pane): Track Changes turns edits into suggestions with
  author and time; comments on selected text; a review pane beside the editor (View > Review Pane Position) shows them as bubbles
  joined to the text, with Accept / Reject (undoable), next / previous, accept / reject all. They are
  stored in the .tex file as LaTeX comments (`%From: …, To: …, A: …, Time: …` before the new text),
  so they travel with Git/SVN and the PDF shows the proposed text. See docs/review.html.
- **Checking as you type**: spelling (macOS spell checker), undefined references, duplicate labels,
  missing citations, unmatched \begin/\end and braces, packages that are not installed.
- **LaTeX / Math**: \documentclass and \usepackage pickers listing what is installed in your TeX
  distribution, preamble commands, sectioning, environments, boxes, fonts, tabular, spacing, accents,
  include files, cross references, \ref to next/previous label; math environments, functions,
  definitions, font styles, stacking symbols, accents and spaces.
- **Preferences** (MasterTex menu, Cmd+,): General, Shortcuts, Editor, Syntax Highlighting, Completion,
  Language Checking, Internal PDF Viewer, SVN/GIT and Build tabs. Passwords and API keys go to the
  macOS Keychain. Settings for features still to come (updates, grammar, AI assistant) are stored and
  marked "Not active yet".
- **Symbol panes**: Math > Show Symbol Panes (Greek, operators, relations, arrows, physics).
- **Safety**: saves are atomic (a crash mid-save can't corrupt a file); unsaved buffers are
  autosaved every minute and offered for recovery the next time the file is opened.
  MasterTex does not reopen the previous session on startup.

## Source layout

| File | Role |
|---|---|
| `src/DocumentManager.*` | One shared document per file, atomic save, autosave/recovery |
| `src/Project.*` | Parser and linked project model (outline, includes, labels, refs, cites, images, issues) |
| `src/StructurePanel.*` | Outline / Files / References browser |
| `src/Restructure.*`, `src/RestructureDialog.*`, `src/MissingFileDialog.*` | Restructure engine, its window, missing-file fixes |
| `src/MainWindow.*` | Windows, menus, toolbars, docks, build |
| `src/CodeEditor.*`, `src/LatexHighlighter.*` | Editor with line numbers and LaTeX highlighting |
| `src/Wizards.*`, `src/SymbolPanel.*`, `src/SettingsDialog.*` | Wizards, symbol panes, settings |
| `src/Review.*`, `src/ReviewPane.*` | Suggested changes and comments, the review pane |
| `src/LiveDoc.*`, `src/LiveProtocol.h`, `src/LiveHub.*` | Live collaboration: CRDT document (Yrs), wire protocol, hub |
| `src/LiveSession.*`, `src/HubMain.cpp` | The session in the app; the `mastertex-hub` server program |
| `third_party/yrs/` | Vendored Yrs C bindings (yffi, MIT), built with cargo |
| `design/collaboration-plan.md` | Plan for collaboration phases 1–4 |

## Third-party software

MasterTex uses Qt 6 under the GNU LGPL version 3 and Yrs under the MIT License, with other libraries
under the MIT License. Notices and licences are in `licenses/`, in Help > Third-Party Licenses, and in
the app and .dmg made by `deploy.sh`. After updating `third_party/yrs`, update
`licenses/Rust-libraries.txt` too. MasterTex's own license has not been chosen yet.

## Next milestones (proposed)

1. Restructuring with dependencies: move a section or chapter (with its figures) to another
   file or folder; MasterTex rewrites `\input` lines and image paths and previews the change.
2. Built-in PDF viewer with SyncTeX (click in PDF → source, and back).
3. Find/replace across the project, label and citation renaming everywhere.
4. Macros, more wizards, bibliography manager.
