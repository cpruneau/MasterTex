/**
 * @file MainWindowMenus.cpp
 * @brief Menus of the main window: File, Edit, LaTeX, Math, Wizards, Bibliography, Macros, Tools,
 *        View, Options, Help (and Preferences in the macOS app menu).
 */

#include "MainWindow.h"

#include "CodeEditor.h"
#include "Dialogs.h"
#include "PreferencesDialog.h"
#include "Shortcuts.h"
#include "FindBar.h"
#include "BookToolsUi.h"
#include "Project.h"
#include "Preferences.h"
#include "SymbolPanel.h"
#include "Review.h"
#include "ReviewPane.h"
#include "Spelling.h"
#include "Vcs.h"
#include "Wizards.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QDockWidget>
#include <QFileInfo>
#include <QInputDialog>
#include <QLabel>
#include <QSettings>
#include <QSignalBlocker>
#include <QSplitter>
#include <QMenu>
#include <QMenuBar>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QPushButton>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPointer>
#include <QTextCursor>
#include <QProcess>
#include <QRegularExpression>
#include <QStatusBar>
#include <QStyle>
#include <QTabWidget>
#include <QTimer>
#include <QUrl>
#include <algorithm>

namespace {

/** @brief Build icons drawn in colour, so they stay visible on light and dark toolbars. */
enum class BuildIcon { Run, RunAll, Stop, Pdf };
/**
 * @brief Draws one of the build icons.
 *
 * @param kind Icon to draw.
 */
QIcon buildIcon(BuildIcon kind)
{
    QPixmap pm(64, 64);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    const QColor green("#2fa84f"), red("#d9443a");
    auto triangle = [&](qreal x0, qreal w) {
        QPolygonF t;
        t << QPointF(x0, 10) << QPointF(x0 + w, 32) << QPointF(x0, 54);
        p.drawPolygon(t);
    };
    switch (kind) {
    case BuildIcon::Run: p.setBrush(green); triangle(16, 38); break;
    case BuildIcon::RunAll: p.setBrush(green); triangle(6, 28); triangle(30, 28); break;
    case BuildIcon::Stop: p.setBrush(red); p.drawRoundedRect(QRectF(14, 14, 36, 36), 5, 5); break;
    case BuildIcon::Pdf: {
        p.setBrush(red);
        p.drawRoundedRect(QRectF(8, 4, 48, 56), 6, 6);
        p.setPen(Qt::white);
        QFont f = p.font();
        f.setBold(true);
        f.setPixelSize(17);
        p.setFont(f);
        p.drawText(QRectF(8, 4, 48, 56), Qt::AlignCenter, "PDF");
        break;
    }
    }
    return QIcon(pm);
}

using Snippets = QList<QPair<QString, QString>>;

} // namespace

QMenu *MainWindow::snippetMenu(QMenu *parent, const QString &title, const Snippets &items)
{
    QMenu *m = parent->addMenu(title);
    for (const auto &it : items) {
        if (it.first.isEmpty()) { m->addSeparator(); continue; }
        const QString snippet = it.second;
        m->addAction(act(it.first, QKeySequence(), [this, snippet]() { insert(snippet); }));
    }
    return m;
}

void MainWindow::createMenus()
{
    createReviewActions();
    createFileMenu();
    createEditMenu();
    createLatexMenu();
    createToolsMenu();
    createMathMenu();
    createOtherMenus();
    // Gives every menu item an id for the Shortcuts tab and applies the user's shortcuts.
    Shortcuts::registerMenuBar(menuBar());
}

// ---------------------------------------------------------------------------
// File

void MainWindow::createFileMenu()
{
    QStyle *st = style();
    QMenu *file = menuBar()->addMenu(tr("&File"));
    m_a["new"] = act(tr("&New File…"), QKeySequence::New, [this]() { newFile(); }, st->standardIcon(QStyle::SP_FileIcon));
    m_a["new"]->setToolTip(tr("New file"));
    m_a["open"] = act(tr("&Open File…"), QKeySequence::Open, [this]() { openFileDialog(); }, st->standardIcon(QStyle::SP_DialogOpenButton));
    m_a["open"]->setToolTip(tr("Open a file"));
    m_a["openProject"] = act(tr("Open &Project…"), QKeySequence("Ctrl+Shift+O"), [this]() { openProjectDialog(); }, st->standardIcon(QStyle::SP_DirOpenIcon));
    m_a["openProject"]->setToolTip(tr("Open a project — choose the master .tex file (Shift+Cmd+O)"));
    file->addAction(act(tr("New Project…"), QKeySequence("Ctrl+Alt+N"), [this]() { newProject(); }));
    file->addAction(m_a["new"]);
    file->addAction(m_a["open"]);
    file->addAction(m_a["openProject"]);
    m_recentMenu = file->addMenu(tr("Recent Projects"));
    m_recentMenu->setProperty("mtNoShortcuts", true);   // filled at run time
    updateRecentMenu();
    file->addSeparator();
    file->addAction(act(tr("New &Window"), QKeySequence("Ctrl+Shift+N"), [this]() {
        newWindow(m_project ? m_project->masterFile() : QString());
    }));
    file->addAction(act(tr("Move Tab to New Window"), QKeySequence(), [this]() {
        CodeEditor *e = currentEditor();
        if (!e) return;
        const QString path = e->filePath();
        const int line = e->currentLine();
        MainWindow *w = newWindow(m_project ? m_project->masterFile() : QString());
        w->openFile(path, line);
        closeEditor(e);
    }));
    file->addSeparator();
    m_a["save"] = act(tr("&Save"), QKeySequence::Save, [this]() {
        if (CodeEditor *e = currentEditor()) saveDocument(e->document());
    }, st->standardIcon(QStyle::SP_DialogSaveButton));
    m_a["saveAs"] = act(tr("Save &As…"), QKeySequence("Ctrl+Shift+S"), [this]() {
        if (CodeEditor *e = currentEditor()) saveDocumentAs(e->document());
    }, st->standardIcon(QStyle::SP_DriveFDIcon));
    m_a["saveAll"] = act(tr("Save A&ll"), QKeySequence("Ctrl+Alt+S"), [this]() { saveAll(); });
    file->addAction(m_a["save"]);
    file->addAction(m_a["saveAs"]);
    file->addAction(m_a["saveAll"]);
    file->addSeparator();
    m_a["close"] = act(tr("&Close File"), QKeySequence::Close, [this]() { closeEditor(currentEditor()); },
                       st->standardIcon(QStyle::SP_DialogCloseButton));
    file->addAction(m_a["close"]);
    file->addAction(act(tr("Close Window"), QKeySequence("Ctrl+Shift+W"), [this]() { close(); }));
    file->addSeparator();
    QAction *quit = act(tr("&Quit"), QKeySequence::Quit, []() {
        qApp->closeAllWindows();
        const auto tops = QApplication::topLevelWidgets();
        if (std::none_of(tops.begin(), tops.end(),
                         [](QWidget *w) { return qobject_cast<MainWindow *>(w) && w->isVisible(); }))
            qApp->quit();
    });
    quit->setMenuRole(QAction::QuitRole);
    file->addAction(quit);
}

// ---------------------------------------------------------------------------
// Edit

void MainWindow::createEditMenu()
{
    auto ed = [this](std::function<void(CodeEditor *)> f) {
        return [this, f]() { if (CodeEditor *e = currentEditor()) f(e); };
    };
    auto withFind = [this](std::function<void(FindBar *)> f) {
        return [this, f]() {
            if (!currentEditor()) return;
            m_findBar->setEditor(currentEditor());
            f(m_findBar);
        };
    };

    QMenu *edit = menuBar()->addMenu(tr("&Edit"));
    edit->addAction(act(tr("&Undo"), QKeySequence::Undo, ed([](CodeEditor *e) { e->undoEdit(); })));
    edit->addAction(act(tr("&Redo"), QKeySequence::Redo, ed([](CodeEditor *e) { e->redoEdit(); })));
    edit->addSeparator();
    edit->addAction(act(tr("Cu&t"), QKeySequence::Cut, ed([](CodeEditor *e) { e->cut(); })));
    edit->addAction(act(tr("&Copy"), QKeySequence::Copy, ed([](CodeEditor *e) { e->copy(); })));
    edit->addAction(act(tr("&Paste"), QKeySequence::Paste, ed([](CodeEditor *e) { e->paste(); })));
    edit->addSeparator();

    // Selection
    QMenu *sel = edit->addMenu(tr("Selection"));
    sel->addAction(act(tr("Select All"), QKeySequence::SelectAll, ed([](CodeEditor *e) { e->selectAll(); })));
    sel->addAction(act(tr("Select All Occurrences"), QKeySequence("Ctrl+Shift+L"), ed([this](CodeEditor *e) {
        const QString w = e->wordOrSelection(true);
        if (w.isEmpty()) return;
        const int n = e->highlightAll(QRegularExpression(QRegularExpression::escape(w)));
        statusBar()->showMessage(tr("%n occurrence(s) of \"%1\" highlighted — Esc clears", nullptr, n).arg(w), 5000);
    })));
    sel->addAction(act(tr("Select Previous Occurrence"), QKeySequence("Ctrl+Shift+D"), ed([](CodeEditor *e) { e->selectOccurrence(true); })));
    sel->addAction(act(tr("Select Next Occurrence"), QKeySequence("Ctrl+D"), ed([](CodeEditor *e) { e->selectOccurrence(false); })));

    // Line operations (Control-key bindings as in Emacs / macOS text fields)
    QMenu *lines = edit->addMenu(tr("Line Operations"));
    lines->addAction(act(tr("Delete Line"), QKeySequence("Ctrl+Shift+K"), ed([](CodeEditor *e) { e->deleteLines(); })));
    lines->addAction(act(tr("Cut Line or Selection"), QKeySequence("Ctrl+Alt+X"), ed([](CodeEditor *e) { e->cutLineOrSelection(); })));
    lines->addSeparator();
    lines->addAction(act(tr("Go to Beginning of Line"), QKeySequence("Meta+A"), ed([](CodeEditor *e) { e->gotoLineStart(); })));
    lines->addAction(act(tr("Go to End of Line"), QKeySequence("Meta+E"), ed([](CodeEditor *e) { e->gotoLineEnd(); })));
    lines->addAction(act(tr("Delete to End of Line"), QKeySequence("Meta+K"), ed([](CodeEditor *e) { e->deleteToLineEnd(); })));
    lines->addAction(act(tr("Delete to Beginning of Line"), QKeySequence("Meta+U"), ed([](CodeEditor *e) { e->deleteToLineStart(); })));
    lines->addSeparator();
    lines->addAction(act(tr("Move Line Up"), QKeySequence("Alt+Up"), ed([](CodeEditor *e) { e->moveLines(-1); })));
    lines->addAction(act(tr("Move Line Down"), QKeySequence("Alt+Down"), ed([](CodeEditor *e) { e->moveLines(+1); })));
    lines->addAction(act(tr("Duplicate Line"), QKeySequence("Shift+Alt+Down"), ed([](CodeEditor *e) { e->duplicateLines(); })));
    lines->addAction(act(tr("Sort Lines"), QKeySequence(), ed([this](CodeEditor *e) {
        if (!e->sortLines()) statusBar()->showMessage(tr("Select two or more lines to sort."), 4000);
    })));

    // Text operations
    QMenu *textOps = edit->addMenu(tr("Text Operations"));
    textOps->addAction(act(tr("To Lowercase"), QKeySequence(), ed([](CodeEditor *e) { e->changeCase(CodeEditor::CaseOp::Lower); })));
    textOps->addAction(act(tr("To Uppercase"), QKeySequence(), ed([](CodeEditor *e) { e->changeCase(CodeEditor::CaseOp::Upper); })));
    textOps->addAction(act(tr("To Titlecase (Strict)"), QKeySequence(), ed([](CodeEditor *e) { e->changeCase(CodeEditor::CaseOp::TitleStrict); })));
    QAction *smart = act(tr("To Titlecase (Smart)"), QKeySequence(), ed([](CodeEditor *e) { e->changeCase(CodeEditor::CaseOp::TitleSmart); }));
    smart->setToolTip(tr("Keeps short words (of, the, and…) lowercase and leaves acronyms and LaTeX commands alone"));
    textOps->addAction(smart);
    edit->addSeparator();

    // Search
    QMenu *search = edit->addMenu(tr("Search"));
    search->addAction(act(tr("Find…"), QKeySequence::Find, withFind([](FindBar *f) { f->showBar(false); })));
    search->addAction(act(tr("Find Next"), QKeySequence::FindNext, withFind([](FindBar *f) { f->findNext(false); })));
    search->addAction(act(tr("Find Previous"), QKeySequence::FindPrevious, withFind([](FindBar *f) { f->findNext(true); })));
    search->addAction(act(tr("Continue Find"), QKeySequence("Ctrl+Alt+G"), withFind([](FindBar *f) {
        f->show();
        f->findNext(false);
    })));
    search->addAction(act(tr("Count"), QKeySequence(), withFind([](FindBar *f) { f->show(); f->count(); })));
    search->addAction(act(tr("Select All Matches"), QKeySequence(), withFind([](FindBar *f) { f->show(); f->selectAllMatches(); })));

    // Replace
    QMenu *replace = edit->addMenu(tr("Replace"));
    replace->addAction(act(tr("Replace…"), QKeySequence("Ctrl+Alt+F"), withFind([](FindBar *f) { f->showBar(true); })));
    replace->addAction(act(tr("Replace Next"), QKeySequence(), withFind([](FindBar *f) { f->showBar(true); f->replaceNext(false); })));
    replace->addAction(act(tr("Replace Previous"), QKeySequence(), withFind([](FindBar *f) { f->showBar(true); f->replaceNext(true); })));
    replace->addAction(act(tr("Replace All"), QKeySequence(), withFind([](FindBar *f) { f->showBar(true); f->replaceAll(); })));
    replace->addSeparator();
    replace->addAction(act(tr("Replace in All Files…"), QKeySequence("Ctrl+Shift+F"), [this]() { replaceInAllFiles(); }));
    edit->addAction(act(tr("Replace in All Files…"), QKeySequence(), [this]() { replaceInAllFiles(); }));
    QMenu *rebase = edit->addMenu(tr("Rebase Labels"));
    rebase->addAction(act(tr("Rebase (Current File)…"), QKeySequence(), [this]() { rebaseLabels(true); }));
    rebase->addAction(act(tr("Rebase All Files…"), QKeySequence(), [this]() { rebaseLabels(false); }));

    // Go to
    QMenu *go = edit->addMenu(tr("Go To"));
    go->addAction(act(tr("Line…"), QKeySequence("Ctrl+L"), [this]() { gotoLineDialog(); }));
    go->addAction(act(tr("Previous Change"), QKeySequence("Meta+Alt+Up"), ed([this](CodeEditor *e) {
        if (!e->gotoChange(false)) statusBar()->showMessage(tr("No earlier change in this file."), 3000);
    })));
    go->addAction(act(tr("Next Change"), QKeySequence("Meta+Alt+Down"), ed([this](CodeEditor *e) {
        if (!e->gotoChange(true)) statusBar()->showMessage(tr("No later change in this file."), 3000);
    })));
    go->addAction(act(tr("Go Back / Go Forward (Toggle)"), QKeySequence("Meta+-"), [this]() { toggleBackForward(); }));

    // Bookmarks
    QMenu *gotoBm = edit->addMenu(tr("Go to Bookmark"));
    QMenu *toggleBm = edit->addMenu(tr("Toggle Bookmark"));
    for (int n = 1; n <= 9; ++n) {
        gotoBm->addAction(act(tr("Bookmark %1").arg(n), QKeySequence(QString("Ctrl+%1").arg(n)), ed([this, n](CodeEditor *e) {
            rememberPosition();
            if (!e->gotoBookmark(n)) statusBar()->showMessage(tr("Bookmark %1 is not set in this file.").arg(n), 3000);
        })));
        toggleBm->addAction(act(tr("Bookmark %1").arg(n), QKeySequence(QString("Ctrl+Alt+%1").arg(n)),
                                ed([n](CodeEditor *e) { e->toggleBookmark(n); })));
    }
    toggleBm->addSeparator();
    toggleBm->addAction(act(tr("Clear All Bookmarks"), QKeySequence(), ed([](CodeEditor *e) { e->clearBookmarks(); })));
    edit->addSeparator();
    edit->addAction(act(tr("Toggle Comment"), QKeySequence("Ctrl+/"), ed([](CodeEditor *e) { e->toggleComment(); })));
    QMenu *folding = edit->addMenu(tr("Folding"));
    folding->addAction(act(tr("Toggle Fold"), QKeySequence("Ctrl+Alt+Left"), ed([](CodeEditor *e) { e->toggleFold(); })));
    folding->addAction(act(tr("Fold All"), QKeySequence("Ctrl+Alt+Shift+Left"), ed([](CodeEditor *e) { e->foldAll(); })));
    folding->addAction(act(tr("Unfold All"), QKeySequence("Ctrl+Alt+Shift+Right"), ed([](CodeEditor *e) { e->unfoldAll(); })));
    edit->addAction(act(tr("Insert Unicode Character…"), QKeySequence(), [this]() { insert(Dialogs::unicodeCharacter(this)); }));
    // macOS adds AutoFill, Start Dictation… and Emoji & Symbols to this menu itself.
}

// ---------------------------------------------------------------------------
// Tools

void MainWindow::createToolsMenu()
{
    QMenu *tools = menuBar()->addMenu(tr("&Tools"));
    tools->addAction(act(tr("Build && View"), QKeySequence("Ctrl+Shift+B"), [this]() {
        m_viewAfterBuild = true;
        runBuild(false);
    }));
    m_runAct = act(tr("&Compile"), QKeySequence("Ctrl+R"), [this]() { runBuild(false); }, buildIcon(BuildIcon::Run));
    m_runAllAct = act(tr("Compile &All (full rebuild)"), QKeySequence("Ctrl+Shift+R"), [this]() { runBuild(true); }, buildIcon(BuildIcon::RunAll));
    m_stopAct = act(tr("&Stop Compile"), QKeySequence("Ctrl+."), [this]() { m_build->kill(); }, buildIcon(BuildIcon::Stop));
    m_stopAct->setEnabled(false);
    m_a["viewPdf"] = act(tr("&View"), QKeySequence("Ctrl+Shift+V"), [this]() { viewPdf(); }, buildIcon(BuildIcon::Pdf));
    m_a["viewPdf"]->setToolTip(tr("View PDF"));
    tools->addAction(m_runAct);
    tools->addAction(m_runAllAct);
    tools->addAction(m_stopAct);
    tools->addAction(m_a["viewPdf"]);
    tools->addAction(act(tr("Show Cursor Position in PDF"), QKeySequence("Ctrl+Alt+P"), [this]() {
        syncToPdf(currentEditor());
    }));
    tools->addAction(act(tr("View PDF in External Viewer"), QKeySequence(), [this]() { viewPdfExternal(); }));
    tools->addSeparator();
    tools->addAction(act(tr("&Bibliography"), QKeySequence(), [this]() { runAuxTool("bibliography"); }));
    tools->addAction(act(tr("&Glossary"), QKeySequence(), [this]() { runAuxTool("glossary"); }));
    tools->addAction(act(tr("&Index"), QKeySequence(), [this]() { runAuxTool("index"); }));

    QMenu *commands = tools->addMenu(tr("Commands"));
    auto single = [this](const QString &engine) {
        return [this, engine]() {
            if (!ensureProject()) return;
            runTool(engine, {"-synctex=1", "-interaction=nonstopmode", "-file-line-error",
                             QFileInfo(m_project->masterFile()).fileName()},
                    tr("Running %1…").arg(engine), true);
        };
    };
    commands->addAction(act(tr("latexmk (Compile)"), QKeySequence(), [this]() { runBuild(false); }));
    commands->addAction(act(tr("pdfLaTeX (one run)"), QKeySequence(), single("pdflatex")));
    commands->addAction(act(tr("XeLaTeX (one run)"), QKeySequence(), single("xelatex")));
    commands->addAction(act(tr("LuaLaTeX (one run)"), QKeySequence(), single("lualatex")));
    commands->addSeparator();
    commands->addAction(act(tr("BibTeX"), QKeySequence(), [this]() {
        if (ensureProject()) runTool("bibtex", {m_project->name()}, tr("Running bibtex…"), false);
    }));
    commands->addAction(act(tr("Biber"), QKeySequence(), [this]() {
        if (ensureProject()) runTool("biber", {m_project->name()}, tr("Running biber…"), false);
    }));
    commands->addAction(act(tr("makeindex"), QKeySequence(), [this]() { runAuxTool("index"); }));
    commands->addAction(act(tr("makeglossaries"), QKeySequence(), [this]() { runAuxTool("glossary"); }));

    QMenu *user = tools->addMenu(tr("User"));
    user->addAction(tr("User commands — coming in a later milestone"))->setEnabled(false);

    tools->addSeparator();
    tools->addAction(act(tr("Restructure Document…"), QKeySequence("Ctrl+Alt+T"), [this]() { restructure(); }));
    tools->addAction(act(tr("Undo Last Book-Wide Change…"), QKeySequence(), [this]() { undoRestructure(); }));
    tools->addSeparator();
    QMenu *checks = tools->addMenu(tr("Checks"));
    checks->addAction(act(tr("Check Eqs"), QKeySequence(), [this]() { showChecks(); m_checks->runCheck(BookTools::CheckKind::Equations); }));
    checks->addAction(act(tr("Check Tabs"), QKeySequence(), [this]() { showChecks(); m_checks->runCheck(BookTools::CheckKind::Tables); }));
    checks->addAction(act(tr("Check Figs"), QKeySequence(), [this]() { showChecks(); m_checks->runCheck(BookTools::CheckKind::Figures); }));
    checks->addSeparator();
    checks->addAction(act(tr("Check / Fix Figure Files…"), QKeySequence(), [this]() { showChecks(); m_checks->runFigureFiles(); }));
    createVcsMenu(tools->addMenu(tr("Version Control")));
    tools->addSeparator();
    tools->addAction(act(tr("Clean Auxiliary Files"), QKeySequence(), [this]() { cleanBuild(); }));
    tools->addAction(act(tr("Open External Terminal"), QKeySequence(), [this]() { openTerminal(); }));
    tools->addSeparator();
    tools->addAction(act(tr("View Log"), QKeySequence(), [this]() { viewLog(); }));
    tools->addAction(act(tr("Clear Log"), QKeySequence(), [this]() {
        m_log->clear();
        m_buildOutput.clear();
        m_buildIssues.clear();
        updateIssues();
        updateLogMarkers();
    }));
    QAction *markers = act(tr("View Log Markers"), QKeySequence(), []() {});
    markers->setCheckable(true);
    markers->setChecked(m_logMarkersOn);
    markers->setToolTip(tr("Show build errors and warnings as dots beside the line numbers"));
    connect(markers, &QAction::toggled, this, [this](bool on) {
        m_logMarkersOn = on;
        updateLogMarkers();
    });
    tools->addAction(markers);
    tools->addSeparator();
    tools->addAction(act(tr("Generate Random Text (Lorem Ipsum)…"), QKeySequence(), [this]() { insert(Dialogs::loremIpsum(this)); }));
    QAction *spell = act(tr("Check Spelling"), QKeySequence("Ctrl+;"), [this]() {
        CodeEditor *e = currentEditor();
        if (!e) return;
        if (!Prefs::flag(Prefs::CheckSpelling))
            statusBar()->showMessage(tr("Spelling marks are off: Preferences > Editor > Inline checking > Spelling."), 6000);
        else if (!e->nextMisspelling())
            statusBar()->showMessage(tr("No spelling mistakes found."), 4000);
    });
    spell->setEnabled(Spelling::available());
    if (!Spelling::available()) spell->setText(tr("Check Spelling (needs the macOS spell checker)"));
    tools->addAction(spell);
    tools->addAction(act(tr("Thesaurus"), QKeySequence(), [this]() { thesaurus(); }));
    tools->addAction(act(tr("Find Repetitions"), QKeySequence(), [this]() { findRepetitions(); }));
}

// ---------------------------------------------------------------------------
// LaTeX

void MainWindow::createLatexMenu()
{
    QMenu *latex = menuBar()->addMenu(tr("&LaTeX"));
    latex->addAction(act(tr("\\documentclass…"), QKeySequence(), [this]() { insert(Dialogs::documentClass(this)); }));
    latex->addAction(act(tr("\\usepackage…"), QKeySequence(), [this]() { insert(Dialogs::usePackage(this)); }));
    latex->addAction(act(tr("AMS Packages"), QKeySequence(), [this]() {
        insert("\\usepackage{amsmath}\n\\usepackage{amssymb}\n\\usepackage{amsthm}\n%|");
    }));
    latex->addSeparator();
    latex->addAction(act(tr("\\begin{document} … \\end{document}"), QKeySequence(), [this]() {
        insert("\\begin{document}\n\n%|\n\n\\end{document}\n");
    }));
    latex->addAction(act("\\title{}", QKeySequence(), [this]() { insert("\\title{%|}\n"); }));
    latex->addAction(act("\\author{}", QKeySequence(), [this]() { insert("\\author{%|}\n"); }));
    latex->addAction(act("\\date{}", QKeySequence(), [this]() { insert("\\date{%|\\today}\n"); }));
    latex->addAction(act("\\maketitle", QKeySequence(), [this]() { insert("\\maketitle\n%|"); }));
    latex->addAction(act("\\tableofcontents", QKeySequence(), [this]() { insert("\\tableofcontents\n%|"); }));
    latex->addSeparator();

    // Sectioning (asks for a title and adds a matching \label)
    QMenu *sect = latex->addMenu(tr("Sectioning"));
    const QList<QPair<QString, QString>> sections = {
        {"\\part", "part"}, {"\\chapter", "ch"}, {"\\section", "sec"},
        {"\\subsection", "sec"}, {"\\subsubsection", "sec"}, {"\\paragraph", ""}, {"\\subparagraph", ""}};
    for (const auto &s : sections) {
        QAction *a = act(s.first, QKeySequence(), [this, s]() {
            const QString title = QInputDialog::getText(this, tr("Insert %1").arg(s.first), tr("Title:"));
            if (title.isEmpty()) return;
            QString snippet = QString("%1{%2}\n").arg(s.first, title);
            if (!s.second.isEmpty()) snippet += QString("\\label{%1}\n").arg(Wizards::makeLabel(s.second, title));
            insert(snippet + "%|");
        });
        sect->addAction(a);
        if (s.first == "\\section") m_a["section"] = a;
    }

    auto env = [](const QString &name, const QString &arg = QString(), const QString &body = "  %|\n") {
        return QString("\\begin{%1}%2\n%3\\end{%1}\n").arg(name, arg, body);
    };
    snippetMenu(latex, tr("Environments"), {
        {"center", env("center")}, {"flushleft", env("flushleft")}, {"flushright", env("flushright")},
        {"quote", env("quote")}, {"quotation", env("quotation")}, {"verse", env("verse")},
        {"abstract", env("abstract")}, {"minipage", env("minipage", "{0.45\\linewidth}")},
        {"verbatim", env("verbatim")}, {"figure", env("figure", "[htbp]", "  \\centering\n  %|\n  \\caption{}\n  \\label{fig:}\n")},
        {"table", env("table", "[htbp]", "  \\centering\n  %|\n  \\caption{}\n  \\label{tab:}\n")}});

    QMenu *lists = latex->addMenu(tr("List Environments"));
    m_a["env-itemize"] = act("itemize", QKeySequence(), [this, env]() { insert(env("itemize", QString(), "  \\item %|\n")); });
    m_a["env-enumerate"] = act("enumerate", QKeySequence(), [this, env]() { insert(env("enumerate", QString(), "  \\item %|\n")); });
    lists->addAction(m_a["env-itemize"]);
    lists->addAction(m_a["env-enumerate"]);
    lists->addAction(act("description", QKeySequence(), [this, env]() { insert(env("description", QString(), "  \\item[%|] \n")); }));
    lists->addAction(act("\\item", QKeySequence("Ctrl+Shift+I"), [this]() { insert("\\item %|"); }));

    snippetMenu(latex, tr("Boxes"), {
        {"\\mbox{}", "\\mbox{%|}"}, {"\\fbox{}", "\\fbox{%|}"}, {"\\framebox[width][pos]{}", "\\framebox[%|\\width][c]{}"},
        {"\\makebox[width][pos]{}", "\\makebox[%|\\width][c]{}"}, {"\\parbox{width}{}", "\\parbox{0.5\\linewidth}{%|}"},
        {"\\raisebox{lift}{}", "\\raisebox{%|1ex}{}"}, {"minipage", env("minipage", "{0.45\\linewidth}")}});

    QMenu *font = latex->addMenu(tr("Font"));
    QMenu *styles = font->addMenu(tr("Styles"));
    m_a["bold"] = act(tr("Bold  \\textbf"), QKeySequence::Bold, [this]() { insert("\\textbf{%|}"); });
    m_a["italic"] = act(tr("Italic  \\textit"), QKeySequence::Italic, [this]() { insert("\\textit{%|}"); });
    m_a["emph"] = act(tr("Emphasis  \\emph"), QKeySequence("Ctrl+E"), [this]() { insert("\\emph{%|}"); });
    styles->addAction(m_a["bold"]);
    styles->addAction(m_a["italic"]);
    styles->addAction(m_a["emph"]);
    for (const auto &p : Snippets{{tr("Slanted  \\textsl"), "\\textsl{%|}"}, {tr("Small Caps  \\textsc"), "\\textsc{%|}"},
                                  {tr("Typewriter  \\texttt"), "\\texttt{%|}"}, {tr("Sans Serif  \\textsf"), "\\textsf{%|}"},
                                  {tr("Roman  \\textrm"), "\\textrm{%|}"}, {tr("Upright  \\textup"), "\\textup{%|}"},
                                  {tr("Medium  \\textmd"), "\\textmd{%|}"}, {tr("Underline  \\underline"), "\\underline{%|}"}}) {
        const QString snip = p.second;
        styles->addAction(act(p.first, QKeySequence(), [this, snip]() { insert(snip); }));
    }
    QList<QPair<QString, QString>> sizes;
    for (const char *s : {"tiny", "scriptsize", "footnotesize", "small", "normalsize", "large", "Large", "LARGE", "huge", "Huge"})
        sizes << qMakePair(QString("\\%1").arg(s), QString("{\\%1 %|}").arg(s));
    snippetMenu(font, tr("Sizes"), sizes);

    QMenu *tab = latex->addMenu(tr("Tabular Environment"));
    tab->addAction(act(tr("Table Wizard…"), QKeySequence(), [this]() { insert(Wizards::table(this)); }));
    tab->addSeparator();
    for (const auto &p : Snippets{{"tabular", env("tabular", "{%|lcr}", "  a & b & c \\\\\n")},
                                  {"\\hline", "\\hline\n%|"}, {"\\cline{i-j}", "\\cline{%|}"},
                                  {"\\toprule / \\midrule / \\bottomrule", "\\toprule\n%|\n\\midrule\n\n\\bottomrule\n"},
                                  {"\\multicolumn{n}{align}{text}", "\\multicolumn{%|2}{c}{}"},
                                  {"\\multirow{n}{width}{text}", "\\multirow{%|2}{*}{}"},
                                  {tr("New Row  \\\\"), " \\\\\n%|"}}) {
        const QString snip = p.second;
        tab->addAction(act(p.first, QKeySequence(), [this, snip]() { insert(snip); }));
    }

    snippetMenu(latex, tr("Horizontal Spacing"), {
        {"\\,  thin", "\\,"}, {"\\:  medium", "\\:"}, {"\\;  thick", "\\;"}, {"\\enspace", "\\enspace "},
        {"\\quad", "\\quad "}, {"\\qquad", "\\qquad "}, {"\\hspace{}", "\\hspace{%|}"}, {"\\hfill", "\\hfill "},
        {"~  non-breaking space", "~"}});
    snippetMenu(latex, tr("Vertical Spacing"), {
        {"\\smallskip", "\\smallskip\n%|"}, {"\\medskip", "\\medskip\n%|"}, {"\\bigskip", "\\bigskip\n%|"},
        {"\\vspace{}", "\\vspace{%|}\n"}, {"\\vfill", "\\vfill\n%|"}, {"\\newline", "\\newline\n%|"},
        {"\\newpage", "\\newpage\n%|"}, {"\\clearpage", "\\clearpage\n%|"}});
    snippetMenu(latex, tr("International Accents"), {
        {"é  \\'{e}", "\\'{%|}"}, {"è  \\`{e}", "\\`{%|}"}, {"ê  \\^{e}", "\\^{%|}"}, {"ë  \\\"{e}", "\\\"{%|}"},
        {"ñ  \\~{n}", "\\~{%|}"}, {"ā  \\={a}", "\\={%|}"}, {"ż  \\.{z}", "\\.{%|}"}, {"ă  \\u{a}", "\\u{%|}"},
        {"š  \\v{s}", "\\v{%|}"}, {"ő  \\H{o}", "\\H{%|}"}, {"ç  \\c{c}", "\\c{%|}"}, {"ą  \\k{a}", "\\k{%|}"},
        {"å  \\r{a}", "\\r{%|}"}, {"", ""}, {"å  \\aa", "\\aa{}"}, {"Å  \\AA", "\\AA{}"}, {"ø  \\o", "\\o{}"},
        {"Ø  \\O", "\\O{}"}, {"ß  \\ss", "\\ss{}"}, {"æ  \\ae", "\\ae{}"}, {"œ  \\oe", "\\oe{}"}, {"ł  \\l", "\\l{}"},
        {"¿  ?`", "?`"}, {"¡  !`", "!`"}});

    QMenu *files = latex->addMenu(tr("Input / Include Files"));
    files->addAction(act(tr("\\input{file}…"), QKeySequence(), [this]() { insertFileCommand("\\input"); }));
    files->addAction(act(tr("\\include{file}…"), QKeySequence(), [this]() { insertFileCommand("\\include"); }));
    files->addAction(act(tr("\\includeonly{}"), QKeySequence(), [this]() { insert("\\includeonly{%|}\n"); }));
    files->addAction(act(tr("New Chapter File…"), QKeySequence(), [this]() { wizardChapter(); }));

    QMenu *xref = latex->addMenu(tr("Cross References"));
    m_a["label"] = act(tr("\\label{}"), QKeySequence(), [this]() { insert("\\label{%|}"); });
    m_a["ref"] = act(tr("\\ref{} (choose label)…"), QKeySequence("Ctrl+Alt+R"), [this]() { insertReference(); });
    m_a["cite"] = act(tr("\\cite{} (choose entry)…"), QKeySequence("Ctrl+Alt+C"), [this]() { insertCitation(); });
    xref->addAction(m_a["label"]);
    xref->addAction(m_a["ref"]);
    xref->addAction(act(tr("\\eqref{}"), QKeySequence(), [this]() { insert("\\eqref{%|}"); }));
    xref->addAction(act(tr("\\pageref{}"), QKeySequence(), [this]() { insert("\\pageref{%|}"); }));
    xref->addAction(m_a["cite"]);
    xref->addAction(act(tr("\\footnote{}"), QKeySequence(), [this]() { insert("\\footnote{%|}"); }));
    xref->addAction(act(tr("\\url{}"), QKeySequence(), [this]() { insert("\\url{%|}"); }));
    xref->addAction(act(tr("\\href{url}{text}"), QKeySequence(), [this]() { insert("\\href{%|}{}"); }));

    snippetMenu(latex, tr("Bibliography"), {
        {"\\bibliographystyle{}", "\\bibliographystyle{%|plain}\n"}, {"\\bibliography{}", "\\bibliography{%|}\n"},
        {"", ""}, {"\\usepackage{biblatex}", "\\usepackage[%|backend=biber]{biblatex}\n"},
        {"\\addbibresource{}", "\\addbibresource{%|.bib}\n"}, {"\\printbibliography", "\\printbibliography\n%|"}});
    latex->addSeparator();
    latex->addAction(act(tr("Insert \\ref to Next Label"), QKeySequence("Ctrl+Alt+]"), [this]() { insertRefToLabel(true); }));
    latex->addAction(act(tr("Insert \\ref to Previous Label"), QKeySequence("Ctrl+Alt+["), [this]() { insertRefToLabel(false); }));
    latex->addSeparator();
    latex->addAction(act(tr("Add / Remove Comment"), QKeySequence(), [this]() {
        if (CodeEditor *e = currentEditor()) e->toggleComment();
    }));
}

// ---------------------------------------------------------------------------
// Math

void MainWindow::createMathMenu()
{
    QMenu *math = menuBar()->addMenu(tr("&Math"));
    m_a["inlineMath"] = act(tr("Inline Math  $…$"), QKeySequence("Ctrl+Alt+M"), [this]() { insert("$%|$"); });
    math->addAction(m_a["inlineMath"]);
    math->addAction(act(tr("Display Math  \\[…\\]"), QKeySequence("Ctrl+Alt+Shift+M"), [this]() { insert("\\[\n  %|\n\\]\n"); }));
    math->addAction(act(tr("Subscript  _{}"), QKeySequence(), [this]() { insert("_{%|}"); }));
    math->addAction(act(tr("Superscript  ^{}"), QKeySequence(), [this]() { insert("^{%|}"); }));
    math->addAction(act(tr("Fraction  \\frac{}{}"), QKeySequence(), [this]() { insert("\\frac{%|}{}"); }));
    math->addAction(act(tr("Fraction  \\dfrac{}{}"), QKeySequence(), [this]() { insert("\\dfrac{%|}{}"); }));
    math->addAction(act(tr("Square Root  \\sqrt{}"), QKeySequence(), [this]() { insert("\\sqrt{%|}"); }));
    snippetMenu(math, tr("\\left … \\right"), {
        {"\\left( \\right)", "\\left( %| \\right)"}, {"\\left[ \\right]", "\\left[ %| \\right]"},
        {"\\left\\{ \\right\\}", "\\left\\{ %| \\right\\}"}, {"\\left| \\right|", "\\left| %| \\right|"},
        {"\\left\\langle \\right\\rangle", "\\left\\langle %| \\right\\rangle"},
        {"\\left. \\right|", "\\left. %| \\right|"}, {"\\left\\| \\right\\|", "\\left\\| %| \\right\\|"}});
    math->addAction(act(tr("\\begin{array} … \\end{array}"), QKeySequence(), [this]() {
        insert("\\begin{array}{%|cc}\n   &  \\\\\n   & \n\\end{array}");
    }));
    math->addSeparator();

    QMenu *eqs = math->addMenu(tr("Math Equations"));
    m_a["equation"] = act(tr("equation"), QKeySequence("Ctrl+Alt+E"), [this]() {
        insert("\\begin{equation}\n  %|\n  \\label{eq:}\n\\end{equation}\n");
    });
    eqs->addAction(m_a["equation"]);
    for (const auto &p : Snippets{
             {"equation*", "\\begin{equation*}\n  %|\n\\end{equation*}\n"},
             {"align", "\\begin{align}\n  %| &= \\\\\n    &= \n\\end{align}\n"},
             {"align*", "\\begin{align*}\n  %| &= \\\\\n    &= \n\\end{align*}\n"},
             {"gather", "\\begin{gather}\n  %| \\\\\n  \n\\end{gather}\n"},
             {"multline", "\\begin{multline}\n  %| \\\\\n  \n\\end{multline}\n"},
             {"split (inside equation)", "\\begin{split}\n  %| &= \\\\\n    &= \n\\end{split}"},
             {"cases", "\\begin{cases}\n  %| & \\text{if } \\\\\n   & \\text{otherwise}\n\\end{cases}"},
             {"subequations", "\\begin{subequations}\n  %|\n\\end{subequations}\n"}}) {
        const QString snip = p.second;
        eqs->addAction(act(p.first, QKeySequence(), [this, snip]() { insert(snip); }));
    }

    QList<QPair<QString, QString>> funcs;
    for (const char *f : {"sin", "cos", "tan", "cot", "sec", "csc", "arcsin", "arccos", "arctan", "sinh", "cosh",
                          "tanh", "coth", "exp", "log", "ln", "lg", "lim", "liminf", "limsup", "max", "min",
                          "sup", "inf", "det", "dim", "ker", "arg", "deg", "gcd", "Pr", "hom"})
        funcs << qMakePair(QString("\\%1").arg(f), QString("\\%1").arg(f) +
                           (QString(f).startsWith("lim") || QString(f) == "max" || QString(f) == "min" ||
                            QString(f) == "sup" || QString(f) == "inf" ? "_{%|}" : " %|"));
    snippetMenu(math, tr("Math Functions"), funcs);

    snippetMenu(math, tr("Math Definitions"), {
        {"\\newtheorem{theorem}{Theorem}", "\\newtheorem{theorem}{Theorem}[chapter]\n%|"},
        {"\\DeclareMathOperator{}{}", "\\DeclareMathOperator{\\%|}{}\n"},
        {"\\newcommand{}{}", "\\newcommand{\\%|}{}\n"},
        {"", ""},
        {"theorem", "\\begin{theorem}\n  %|\n\\end{theorem}\n"},
        {"lemma", "\\begin{lemma}\n  %|\n\\end{lemma}\n"},
        {"definition", "\\begin{definition}\n  %|\n\\end{definition}\n"},
        {"proof", "\\begin{proof}\n  %|\n\\end{proof}\n"}});

    snippetMenu(math, tr("Math Font Styles"), {
        {"\\mathrm{}  roman", "\\mathrm{%|}"}, {"\\mathbf{}  bold", "\\mathbf{%|}"},
        {"\\boldsymbol{}  bold symbol", "\\boldsymbol{%|}"}, {"\\mathit{}  italic", "\\mathit{%|}"},
        {"\\mathsf{}  sans serif", "\\mathsf{%|}"}, {"\\mathtt{}  typewriter", "\\mathtt{%|}"},
        {"\\mathcal{}  calligraphic", "\\mathcal{%|}"}, {"\\mathbb{}  blackboard", "\\mathbb{%|}"},
        {"\\mathfrak{}  fraktur", "\\mathfrak{%|}"}, {"\\text{}  text", "\\text{%|}"}});

    snippetMenu(math, tr("Math Stacking Symbols"), {
        {"\\overset{above}{}", "\\overset{%|}{}"}, {"\\underset{below}{}", "\\underset{%|}{}"},
        {"\\stackrel{above}{}", "\\stackrel{%|}{}"}, {"\\overline{}", "\\overline{%|}"},
        {"\\underline{}", "\\underline{%|}"}, {"\\overbrace{}^{}", "\\overbrace{%|}^{}"},
        {"\\underbrace{}_{}", "\\underbrace{%|}_{}"}, {"\\overrightarrow{}", "\\overrightarrow{%|}"},
        {"\\overleftarrow{}", "\\overleftarrow{%|}"}, {"\\binom{n}{k}", "\\binom{%|}{}"},
        {"\\substack{}", "\\substack{%| \\\\ }"}});

    snippetMenu(math, tr("Math Accents"), {
        {"\\hat{}  â", "\\hat{%|}"}, {"\\widehat{}", "\\widehat{%|}"}, {"\\check{}  ǎ", "\\check{%|}"},
        {"\\tilde{}  ã", "\\tilde{%|}"}, {"\\widetilde{}", "\\widetilde{%|}"}, {"\\acute{}  á", "\\acute{%|}"},
        {"\\grave{}  à", "\\grave{%|}"}, {"\\dot{}  ȧ", "\\dot{%|}"}, {"\\ddot{}  ä", "\\ddot{%|}"},
        {"\\breve{}  ă", "\\breve{%|}"}, {"\\bar{}  ā", "\\bar{%|}"}, {"\\vec{}  a⃗", "\\vec{%|}"}});

    snippetMenu(math, tr("Math Spaces"), {
        {"\\,  thin", "\\,"}, {"\\:  medium", "\\:"}, {"\\;  thick", "\\;"}, {"\\!  negative thin", "\\!"},
        {"\\quad", "\\quad "}, {"\\qquad", "\\qquad "}});
    math->addSeparator();

    for (const SymbolPanel::Group &g : SymbolPanel::groups()) {
        QMenu *m = math->addMenu(tr("Symbols: %1").arg(tr(g.name)));
        for (const SymbolPanel::Symbol &s : g.symbols) {
            const QString latex = QString::fromUtf8(s.latex);
            QString shown = latex;
            shown.remove("%|");
            m->addAction(act(QString("%1    %2").arg(QString::fromUtf8(s.glyph), shown), QKeySequence(),
                             [this, latex]() { insert(latex); }));
        }
    }
    math->addAction(act(tr("Matrix…"), QKeySequence(), [this]() { insert(Wizards::matrix(this)); }));
    math->addAction(act(tr("Show Symbol Panes"), QKeySequence("Ctrl+Alt+Y"), [this]() {
        if (auto *d = findChild<QDockWidget *>("SymbolsDock")) { d->show(); d->raise(); }
    }));
}

// ---------------------------------------------------------------------------
// Wizards, Bibliography, Macros, View, Options, Help

void MainWindow::createOtherMenus()
{
    QMenu *wiz = menuBar()->addMenu(tr("&Wizards"));
    m_a["wizFigure"] = act(tr("&Figure…"), QKeySequence(), [this]() {
        insert(Wizards::figure(this, m_project ? m_project->rootDir() : QDir::homePath(), figureStartDir()));
    });
    m_a["wizTable"] = act(tr("&Table…"), QKeySequence(), [this]() { insert(Wizards::table(this)); });
    wiz->addAction(m_a["wizFigure"]);
    wiz->addAction(m_a["wizTable"]);
    wiz->addAction(act(tr("&List…"), QKeySequence(), [this]() { insert(Wizards::list(this)); }));
    wiz->addAction(act(tr("&Matrix…"), QKeySequence(), [this]() { insert(Wizards::matrix(this)); }));
    wiz->addSeparator();
    wiz->addAction(act(tr("New &Chapter File…"), QKeySequence(), [this]() { wizardChapter(); }));
    wiz->addAction(act(tr("New &Bibliography Entry…"), QKeySequence(), [this]() { insert(Wizards::bibEntry(this)); }));

    QMenu *bib = menuBar()->addMenu(tr("&Bibliography"));
    bib->addAction(m_a["cite"]);
    bib->addAction(act(tr("&Open Bibliography File"), QKeySequence(), [this]() {
        if (!m_project || m_project->data().bibFiles.isEmpty()) {
            statusBar()->showMessage(tr("This project has no bibliography file."), 5000);
            return;
        }
        const QStringList bibs = m_project->data().bibFiles;
        QString pick = bibs.first();
        if (bibs.size() > 1) {
            bool ok = false;
            pick = QInputDialog::getItem(this, tr("Bibliography"), tr("File:"), bibs, 0, false, &ok);
            if (!ok) return;
        }
        openFile(pick);
    }));
    bib->addAction(act(tr("&New Entry…"), QKeySequence(), [this]() { insert(Wizards::bibEntry(this)); }));
    bib->addSeparator();
    bib->addAction(act(tr("Run BibTeX / Biber"), QKeySequence(), [this]() { runAuxTool("bibliography"); }));

    QMenu *macros = menuBar()->addMenu(tr("Ma&cros"));
    macros->addAction(tr("User macros — coming in a later milestone"))->setEnabled(false);

    // Review: suggested changes and comments
    QMenu *review = menuBar()->addMenu(tr("&Review"));
    review->addAction(m_a["reviewTrack"]);
    review->addSeparator();
    review->addAction(m_a["reviewPrev"]);
    review->addAction(m_a["reviewNext"]);
    review->addSeparator();
    review->addAction(m_a["reviewAccept"]);
    review->addAction(m_a["reviewReject"]);
    review->addAction(m_a["reviewAcceptAll"]);
    review->addAction(m_a["reviewRejectAll"]);
    review->addSeparator();
    review->addAction(m_a["reviewComment"]);
    review->addAction(m_a["reviewRemoveComment"]);

    createLiveMenu();

    m_viewMenu = menuBar()->addMenu(tr("&View"));
    for (QDockWidget *d : findChildren<QDockWidget *>()) m_viewMenu->addAction(d->toggleViewAction());
    if (m_pdfDock)
        m_viewMenu->addMenu(createEdgeMenu(tr("PDF Pane Position"), [this]() {
            switch (dockWidgetArea(m_pdfDock)) {
            case Qt::TopDockWidgetArea: return Qt::TopEdge;
            case Qt::BottomDockWidgetArea: return Qt::BottomEdge;
            case Qt::LeftDockWidgetArea: return Qt::LeftEdge;
            default: return Qt::RightEdge;
            }
        }, [this](Qt::Edge edge) { setPdfEdge(edge); }));
    m_viewMenu->addSeparator();
    m_viewMenu->addAction(m_a["reviewPane"]);
    m_viewMenu->addMenu(createEdgeMenu(tr("Review Pane Position"), [this]() { return m_review->edge(); },
                                       [this](Qt::Edge edge) { setReviewEdge(edge); }));
    m_viewMenu->addSeparator();
    m_viewMenu->addAction(act(tr("Undock Editor"), QKeySequence("Ctrl+Shift+U"), [this]() {
        CodeEditor *e = currentEditor();
        if (!e) return;
        if (isUndocked(e)) statusBar()->showMessage(tr("This editor is already undocked."), 3000);
        else undockEditor(e);
    }));
    m_viewMenu->addAction(act(tr("Dock Editor Back"), QKeySequence("Ctrl+Shift+J"), [this]() {
        if (CodeEditor *e = currentEditor()) dockBack(e);
    }));
    m_viewMenu->addAction(act(tr("Dock All Editors Back"), QKeySequence(), [this]() { dockAllBack(); }));
    m_viewMenu->addSeparator();
    m_viewMenu->addAction(act(tr("Zoom &In"), QKeySequence::ZoomIn, [this]() { zoom(+1); }));
    m_viewMenu->addAction(act(tr("Zoom &Out"), QKeySequence::ZoomOut, [this]() { zoom(-1); }));
    m_viewMenu->addSeparator();
    m_viewMenu->addAction(act(tr("&Full Screen"), QKeySequence::FullScreen, [this]() {
        isFullScreen() ? showNormal() : showFullScreen();
    }));

    QMenu *options = menuBar()->addMenu(tr("&Options"));
    options->addAction(act(tr("Project Layout…"), QKeySequence(), [this]() { chooseProjectLayout(); }));
    // On macOS, Qt moves this item to the MasterTex application menu.
    QAction *prefs = act(tr("Preferences…"), QKeySequence::Preferences, [this]() { showPreferences(); });
    prefs->setMenuRole(QAction::PreferencesRole);
    options->addAction(prefs);

    QMenu *help = menuBar()->addMenu(tr("&Help"));
    QAction *aboutAct = act(tr("&About MasterTex"), QKeySequence(), [this]() { about(); });
    aboutAct->setMenuRole(QAction::AboutRole);
    help->addAction(aboutAct);
    help->addAction(act(tr("Third-Party Licenses"), QKeySequence(), [this]() { showLicenses(); }));
    help->addAction(act(tr("LaTeX Wikibook"), QKeySequence(), []() {
        QDesktopServices::openUrl(QUrl("https://en.wikibooks.org/wiki/LaTeX"));
    }));
    help->addAction(act(tr("Search CTAN Packages"), QKeySequence(), []() {
        QDesktopServices::openUrl(QUrl("https://ctan.org/search"));
    }));
}

// ---------------------------------------------------------------------------
// Tools > Version Control (Preferences > SVN/GIT)

void MainWindow::createVcsMenu(QMenu *menu)
{
    // The working copy of the project, or of the current file without a project.
    auto rootFor = [this]() -> QString {
        QString where = m_project ? m_project->rootDir() : QString();
        if (where.isEmpty())
            if (CodeEditor *e = currentEditor()) where = QFileInfo(e->filePath()).absolutePath();
        if (where.isEmpty()) {
            statusBar()->showMessage(tr("Open a project or a file first."), 4000);
            return QString();
        }
        const QString root = Vcs::instance()->workingCopy(where);
        if (root.isEmpty())
            QMessageBox::information(this, tr("Version Control"),
                                     tr("%1 is not in a %2 working copy.\n\nUse Tools > Version Control > "
                                        "Initialize Repository, or choose Git or SVN in Preferences > SVN/GIT.")
                                         .arg(QDir::toNativeSeparators(where), Vcs::kindName()));
        return root;
    };
    auto report = [this](const QString &what) {
        return [this, what](const Vcs::Result &r) {
            const QString out = r.output.trimmed();
            if (r.ok) {
                statusBar()->showMessage(what + (out.isEmpty() ? QString() : ": " + out.section('\n', -1)), 6000);
            } else {
                QMessageBox::warning(this, tr("Version Control"), what + tr(" failed:\n\n") + out);
            }
        };
    };

    menu->addAction(act(tr("Commit All…"), QKeySequence(), [this, rootFor, report]() {
        const QString root = rootFor();
        if (root.isEmpty() || !saveAll()) return;
        bool ok = false;
        const QString msg = QInputDialog::getMultiLineText(this, tr("Commit All"),
                                                           tr("Describe the changes (commit message):"), QString(), &ok);
        if (!ok) return;
        statusBar()->showMessage(tr("Committing…"));
        Vcs::instance()->commitAll(root, msg.trimmed().isEmpty() ? tr("Changes from MasterTex") : msg.trimmed(),
                                   report(tr("Commit")));
    }));
    menu->addAction(act(tr("Update from Server"), QKeySequence(), [this, rootFor, report]() {
        const QString root = rootFor();
        if (root.isEmpty()) return;
        statusBar()->showMessage(tr("Updating from the server…"));
        Vcs::instance()->update(root, report(tr("Update")));
    }));
    menu->addAction(act(tr("Push to Server"), QKeySequence(), [this, rootFor, report]() {
        const QString root = rootFor();
        if (root.isEmpty()) return;
        statusBar()->showMessage(tr("Pushing to the server…"));
        Vcs::instance()->push(root, report(tr("Push")));
    }));
    menu->addSeparator();
    menu->addAction(act(tr("Show Status"), QKeySequence(), [this, rootFor]() {
        const QString root = rootFor();
        if (root.isEmpty()) return;
        QMessageBox box(QMessageBox::NoIcon, tr("%1 Status").arg(Vcs::kindName()),
                        QDir::toNativeSeparators(root), QMessageBox::Ok, this);
        box.setDetailedText(Vcs::instance()->status(root));
        box.setInformativeText(tr("Click “Show Details…” for the list of changed files."));
        box.exec();
    }));
    menu->addAction(act(tr("File History…"), QKeySequence(), [this]() {
        CodeEditor *e = currentEditor();
        if (!e) return;
        const QString file = e->filePath();
        if (Vcs::instance()->workingCopy(file).isEmpty()) {
            statusBar()->showMessage(tr("%1 is not in a %2 working copy.").arg(QFileInfo(file).fileName(), Vcs::kindName()), 5000);
            return;
        }
        QPointer<CodeEditor> editor = e;
        Vcs::instance()->showHistory(this, file, [editor](const QString &text) {
            if (!editor) return;
            QTextCursor c(editor->document());
            c.select(QTextCursor::Document);
            c.insertText(text);   // one undo step
        });
    }));
    menu->addSeparator();
    menu->addAction(act(tr("Initialize Repository…"), QKeySequence(), [this]() {
        const QString dir = m_project ? m_project->rootDir() : QString();
        if (dir.isEmpty()) {
            statusBar()->showMessage(tr("Open a project first."), 4000);
            return;
        }
        if (!Vcs::instance()->workingCopy(dir).isEmpty()) {
            QMessageBox::information(this, tr("Initialize Repository"), tr("This project is already under version control."));
            return;
        }
        if (QMessageBox::question(this, tr("Initialize Repository"),
                                  tr("Create a %1 repository in\n%2?").arg(Vcs::kindName(), QDir::toNativeSeparators(dir)))
            != QMessageBox::Yes)
            return;
        QString error;
        if (Vcs::instance()->init(dir, &error))
            statusBar()->showMessage(tr("Repository created. Use Commit All… to record the current files."), 6000);
        else
            QMessageBox::warning(this, tr("Initialize Repository"), error);
    }));
}

// ---------------------------------------------------------------------------
// Review menu, Review toolbar and View > Review Pane

void MainWindow::createReviewActions()
{
    auto *track = act(tr("Track Changes"), QKeySequence("Ctrl+Shift+E"), []() {});
    track->setCheckable(true);
    track->setToolTip(tr("Edits to this file become suggestions that can be accepted or rejected"));
    connect(track, &QAction::triggered, this, [this](bool on) {
        CodeEditor *e = currentEditor();
        if (!e) {
            updateReviewState();
            return;
        }
        Review::Model::of(e->document())->setTracking(on);
        statusBar()->showMessage(on ? tr("Track Changes is on for %1: edits are suggestions.").arg(QFileInfo(e->filePath()).fileName())
                                    : tr("Track Changes is off for %1: edits are applied.").arg(QFileInfo(e->filePath()).fileName()),
                                 5000);
        if (on && !m_review->isVisible()) m_a["reviewPane"]->setChecked(true);
    });
    m_a["reviewTrack"] = track;
    m_a["reviewPrev"] = act(tr("Previous Change"), QKeySequence("Ctrl+Alt+Shift+Up"), [this]() { m_review->gotoPrevious(); });
    m_a["reviewNext"] = act(tr("Next Change"), QKeySequence("Ctrl+Alt+Shift+Down"), [this]() { m_review->gotoNext(); });
    m_a["reviewAccept"] = act(tr("Accept Change"), QKeySequence("Ctrl+Alt+Shift+A"), [this]() { m_review->acceptCurrent(); });
    m_a["reviewReject"] = act(tr("Reject Change"), QKeySequence("Ctrl+Alt+Shift+X"), [this]() { m_review->rejectCurrent(); });
    m_a["reviewAcceptAll"] = act(tr("Accept All Changes"), QKeySequence(), [this]() { m_review->acceptAll(); });
    m_a["reviewRejectAll"] = act(tr("Reject All Changes"), QKeySequence(), [this]() { m_review->rejectAll(); });
    m_a["reviewComment"] = act(tr("Add Comment…"), QKeySequence("Ctrl+Alt+Shift+C"), [this]() {
        if (!m_review->isVisible()) m_a["reviewPane"]->setChecked(true);
        m_review->startComment();
    });
    m_a["reviewRemoveComment"] = act(tr("Remove Comment"), QKeySequence(), [this]() { m_review->removeCurrentComment(); });
    auto *pane = act(tr("Review Pane"), QKeySequence("Ctrl+Alt+Shift+R"), []() {});
    pane->setCheckable(true);
    pane->setToolTip(tr("Show the review pane while the current file has suggested changes or comments, or tracks changes"));
    pane->setChecked(QSettings().value("review/paneVisible", false).toBool());
    connect(pane, &QAction::toggled, this, [this](bool on) {
        QSettings().setValue("review/paneVisible", on);
        updateReviewPane();
    });
    connect(pane, &QAction::triggered, this, [this](bool on) {
        if (on && !m_review->isReviewInProgress())
            statusBar()->showMessage(tr("No review in this file: the review pane opens when there is a change or "
                                        "comment, or when Track Changes is on."), 6000);
    });
    m_a["reviewPane"] = pane;
}

void MainWindow::updateReviewPane()
{
    const QAction *pane = m_a.value("reviewPane");
    m_review->setVisible(pane && pane->isChecked() && m_review->isReviewInProgress());
}

// ---------------------------------------------------------------------------
// View > PDF Pane Position and Review Pane Position

QMenu *MainWindow::createEdgeMenu(const QString &title, std::function<Qt::Edge()> current,
                                  std::function<void(Qt::Edge)> choose)
{
    auto *menu = new QMenu(title, this);
    auto *group = new QActionGroup(menu);
    const QList<QPair<QString, Qt::Edge>> edges = {{tr("Top"), Qt::TopEdge}, {tr("Right"), Qt::RightEdge},
                                                   {tr("Bottom"), Qt::BottomEdge}, {tr("Left"), Qt::LeftEdge}};
    for (const auto &e : edges) {
        const Qt::Edge edge = e.second;
        QAction *a = act(e.first, QKeySequence(), [choose, edge]() { choose(edge); });
        a->setCheckable(true);
        a->setData(int(edge));
        group->addAction(a);
        menu->addAction(a);
    }
    // The PDF pane can also be dragged, so look where it is each time.
    connect(menu, &QMenu::aboutToShow, this, [menu, current]() {
        const int now = int(current());
        for (QAction *a : menu->actions()) a->setChecked(a->data().toInt() == now);
    });
    return menu;
}

void MainWindow::setReviewEdge(Qt::Edge edge)
{
    const bool row = edge == Qt::TopEdge || edge == Qt::BottomEdge;
    const bool first = edge == Qt::TopEdge || edge == Qt::LeftEdge;
    m_review->setEdge(edge);
    m_centerSplit->setOrientation(row ? Qt::Vertical : Qt::Horizontal);
    m_centerSplit->insertWidget(first ? 0 : 1, m_review);
    m_centerSplit->setStretchFactor(m_centerSplit->indexOf(m_review), 0);
    m_centerSplit->setStretchFactor(m_centerSplit->indexOf(m_tabs), 1);
    const int pane = row ? 190 : 300;
    const int length = row ? m_centerSplit->height() : m_centerSplit->width();
    const int rest = qMax(length - pane, 2 * pane);
    m_centerSplit->setSizes(first ? QList<int>{pane, rest} : QList<int>{rest, pane});
    QSettings().setValue("review/paneEdge", int(edge));
}

void MainWindow::setPdfEdge(Qt::Edge edge)
{
    if (!m_pdfDock) return;
    const bool shown = !m_pdfDock->isHidden();
    // Qt shares the space out again when a pane moves; the other panes get their sizes back below.
    QHash<QDockWidget *, QSize> others;
    for (QDockWidget *d : findChildren<QDockWidget *>(QString(), Qt::FindDirectChildrenOnly))
        if (d != m_pdfDock && !d->isFloating() && !d->visibleRegion().isEmpty()) others.insert(d, d->size());
    if (m_pdfDock->isFloating()) m_pdfDock->setFloating(false);
    removeDockWidget(m_pdfDock);   // hides it
    // Above or below, the pane is as wide as the editor: the side panes keep their full height.
    setCorner(Qt::TopLeftCorner, edge == Qt::TopEdge ? Qt::LeftDockWidgetArea : Qt::TopDockWidgetArea);
    setCorner(Qt::TopRightCorner, edge == Qt::TopEdge ? Qt::RightDockWidgetArea : Qt::TopDockWidgetArea);
    setCorner(Qt::BottomLeftCorner, edge == Qt::BottomEdge ? Qt::LeftDockWidgetArea : Qt::BottomDockWidgetArea);
    setCorner(Qt::BottomRightCorner, edge == Qt::BottomEdge ? Qt::RightDockWidgetArea : Qt::BottomDockWidgetArea);
    switch (edge) {
    case Qt::TopEdge:
        addDockWidget(Qt::TopDockWidgetArea, m_pdfDock, Qt::Vertical);
        break;
    case Qt::LeftEdge:   // between the Files and Structure panes and the editor
        addDockWidget(Qt::LeftDockWidgetArea, m_pdfDock, Qt::Horizontal);
        break;
    case Qt::BottomEdge:   // between the editor and the Messages and Checks panes
        addDockWidget(Qt::BottomDockWidgetArea, m_pdfDock, Qt::Vertical);
        if (!m_messagesDock->isFloating() && dockWidgetArea(m_messagesDock) == Qt::BottomDockWidgetArea) {
            const QList<QDockWidget *> tabs = tabifiedDockWidgets(m_messagesDock);
            splitDockWidget(m_pdfDock, m_messagesDock, Qt::Vertical);
            for (QDockWidget *d : tabs) tabifyDockWidget(m_messagesDock, d);
            m_messagesDock->raise();
        }
        break;
    default:
        addDockWidget(Qt::RightDockWidgetArea, m_pdfDock);
        break;
    }
    m_pdfDock->setVisible(shown);
    m_pdfHalve = !shown;   // a hidden pane gets its size when it is shown
    // Once the new layout is in place
    QTimer::singleShot(0, this, [this, others, shown]() {
        QList<QDockWidget *> side, below;
        QList<int> widths, heights;
        for (auto it = others.cbegin(); it != others.cend(); ++it) {
            const Qt::DockWidgetArea area = dockWidgetArea(it.key());
            const bool column = area == Qt::LeftDockWidgetArea || area == Qt::RightDockWidgetArea;
            (column ? side : below) << it.key();
            (column ? widths : heights) << (column ? it.value().width() : it.value().height());
        }
        resizeDocks(side, widths, Qt::Horizontal);
        resizeDocks(below, heights, Qt::Vertical);
        if (shown) halvePdfPane();
        QSettings().setValue("window/state", saveState());   // new windows follow
    });
}

void MainWindow::halvePdfPane()
{
    m_pdfHalve = false;
    QTimer::singleShot(0, this, [this]() {
        if (m_pdfDock->isHidden() || m_pdfDock->isFloating()) return;
        const Qt::DockWidgetArea area = dockWidgetArea(m_pdfDock);
        const bool row = area == Qt::TopDockWidgetArea || area == Qt::BottomDockWidgetArea;
        const QSize both = m_pdfDock->size() + centralWidget()->size();
        resizeDocks({m_pdfDock}, {(row ? both.height() : both.width()) / 2}, row ? Qt::Vertical : Qt::Horizontal);
    });
}

void MainWindow::updateReviewState()
{
    disconnect(m_trackConn);
    CodeEditor *e = currentEditor();
    auto *model = e ? Review::Model::of(e->document()) : nullptr;
    const bool on = model && model->tracking();
    if (QAction *a = m_a.value("reviewTrack")) {
        a->setEnabled(e != nullptr);
        QSignalBlocker block(a);
        a->setChecked(on);
    }
    if (m_trackLabel) m_trackLabel->setText(on ? tr("Tracking changes") : QString());
    updateReviewPane();
    if (!model) return;
    m_trackConn = connect(model, &Review::Model::trackingChanged, this, &MainWindow::updateReviewState);
    // The first time a file with suggestions or comments is shown, show the pane too.
    QTextDocument *doc = e->document();
    if (Prefs::flag(Prefs::ReviewAutoShow) && !model->items().isEmpty() && !doc->property("mtReviewShown").toBool()
        && !m_review->isVisible() && m_a.value("reviewPane")) {
        doc->setProperty("mtReviewShown", true);
        m_a["reviewPane"]->setChecked(true);
    }
}

// ---------------------------------------------------------------------------
// Collaborate menu: live sessions (phase 1: trusted networks, no login)

#ifdef MASTERTEX_HAS_LIVE
#include "LiveSession.h"
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QSpinBox>
#include <QStandardPaths>

void MainWindow::createLiveMenu()
{
    QMenu *menu = menuBar()->addMenu(tr("&Collaborate"));
    auto *session = LiveSession::instance();

    menu->addAction(act(tr("Host Live Session…"), QKeySequence(), [this, session]() {
        if (!ensureProject()) return;
        if (session->isActive()) {
            QMessageBox::information(this, tr("Host Live Session"), tr("A live session is already running. Leave it first."));
            return;
        }
        QDialog dlg(this);
        dlg.setWindowTitle(tr("Host Live Session"));
        auto *form = new QFormLayout(&dlg);
        auto *name = new QLineEdit(Review::author());
        auto *port = new QSpinBox;
        port->setRange(1024, 65535);
        port->setValue(Live::kDefaultPort);
        form->addRow(tr("Project:"), new QLabel(QDir::toNativeSeparators(m_project->rootDir())));
        form->addRow(tr("Your name:"), name);
        form->addRow(tr("Port:"), port);
        auto *note = new QLabel(tr("Others join this computer with Collaborate › Join Live Session. "
                                   "Live sessions don't have passwords yet: use this only on a network you trust "
                                   "(or through a VPN)."));
        note->setWordWrap(true);
        note->setStyleSheet("color: gray;");
        form->addRow(note);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        buttons->button(QDialogButtonBox::Ok)->setText(tr("Start"));
        form->addRow(buttons);
        connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        if (dlg.exec() != QDialog::Accepted || !saveAll()) return;
        LiveHub::Options o;
        o.projectDir = m_project->rootDir();
        o.masterFile = QDir(m_project->rootDir()).relativeFilePath(m_project->masterFile());
        o.port = quint16(port->value());
        QString error;
        if (!session->host(o, name->text().trimmed().isEmpty() ? Review::author() : name->text().trimmed(), &error)) {
            QMessageBox::warning(this, tr("Host Live Session"), error);
            return;
        }
        QStringList where;
        for (const QString &a : LiveHub::localAddresses()) where << QString("%1:%2").arg(a).arg(session->hub()->port());
        QMessageBox::information(this, tr("Live Session Started"),
                                 tr("%1 is shared. Others can join at:\n\n%2")
                                     .arg(session->hub()->projectName(), where.isEmpty() ? tr("(no network found)") : where.join("\n")));
    }));

    menu->addAction(act(tr("Join Live Session…"), QKeySequence(), [this, session]() {
        if (session->isActive()) {
            QMessageBox::information(this, tr("Join Live Session"), tr("A live session is already running. Leave it first."));
            return;
        }
        QSettings settings;
        QDialog dlg(this);
        dlg.setWindowTitle(tr("Join Live Session"));
        auto *form = new QFormLayout(&dlg);
        auto *address = new QLineEdit(settings.value("live/lastAddress").toString());
        address->setPlaceholderText(tr("host:port, e.g. 192.168.1.20:7799"));
        auto *name = new QLineEdit(Review::author());
        const QString defaultFolder = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/MasterTex Live";
        auto *folder = new QLineEdit(settings.value("live/folder", defaultFolder).toString());
        auto *browse = new QPushButton(tr("Choose…"));
        auto *row = new QWidget;
        auto *rl = new QHBoxLayout(row);
        rl->setContentsMargins(0, 0, 0, 0);
        rl->addWidget(folder, 1);
        rl->addWidget(browse);
        connect(browse, &QPushButton::clicked, &dlg, [&dlg, folder]() {
            const QString d = QFileDialog::getExistingDirectory(&dlg, tr("Folder for Live Projects"), folder->text());
            if (!d.isEmpty()) folder->setText(d);
        });
        form->addRow(tr("Hub address:"), address);
        form->addRow(tr("Your name:"), name);
        form->addRow(tr("Keep the project in:"), row);
        auto *note = new QLabel(tr("The project is copied into a folder named after it, and kept up to date while "
                                   "you are connected. Work done offline is merged when you join again."));
        note->setWordWrap(true);
        note->setStyleSheet("color: gray;");
        form->addRow(note);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        buttons->button(QDialogButtonBox::Ok)->setText(tr("Join"));
        form->addRow(buttons);
        connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        if (dlg.exec() != QDialog::Accepted) return;
        QString host = address->text().trimmed();
        quint16 port = Live::kDefaultPort;
        const int colon = int(host.lastIndexOf(':'));
        if (colon > 0 && !host.contains(']') ) {
            port = quint16(host.mid(colon + 1).toUInt());
            host = host.left(colon);
        }
        if (host.isEmpty() || port == 0) {
            QMessageBox::warning(this, tr("Join Live Session"), tr("Enter the hub's address, e.g. 192.168.1.20:7799."));
            return;
        }
        settings.setValue("live/lastAddress", address->text().trimmed());
        settings.setValue("live/folder", folder->text());
        LiveSession::JoinOptions o;
        o.host = host;
        o.port = port;
        o.name = name->text().trimmed().isEmpty() ? Review::author() : name->text().trimmed();
        o.folder = folder->text();
        // Open the project once it has arrived.
        auto conn = std::make_shared<QMetaObject::Connection>();
        *conn = connect(session, &LiveSession::ready, this, [this, conn](const QString &master) {
            disconnect(*conn);
            if (master.isEmpty()) {
                statusBar()->showMessage(tr("Joined, but the hub has no master file."), 6000);
                return;
            }
            if (!m_project) setProject(master);
            else MainWindow::newWindow(master);
        });
        statusBar()->showMessage(tr("Joining %1…").arg(address->text().trimmed()));
        session->join(o);
    }));
    menu->addSeparator();
    menu->addAction(act(tr("Session Info…"), QKeySequence(), [this, session]() {
        if (!session->isActive()) {
            QMessageBox::information(this, tr("Live Session"), tr("No live session. Use Collaborate › Host or Join."));
            return;
        }
        const QStringList peers = session->peers();
        QString state;
        switch (session->state()) {
        case LiveSession::State::Online: state = tr("connected"); break;
        case LiveSession::State::Connecting: state = tr("connecting…"); break;
        case LiveSession::State::Reconnecting: state = tr("disconnected, retrying… (your edits are kept and merge when it reconnects)"); break;
        default: state = tr("off"); break;
        }
        QString text = tr("Project: %1\nFolder: %2\nHub: %3 (%4)\n\nIn the session: %5")
                           .arg(session->projectName(), QDir::toNativeSeparators(session->folder()),
                                session->isHosting() ? tr("this computer, port %1").arg(session->hub()->port()) : session->address(),
                                state, peers.isEmpty() ? tr("nobody") : peers.join(", "));
        if (session->isHosting()) {
            QStringList where;
            for (const QString &a : LiveHub::localAddresses()) where << QString("%1:%2").arg(a).arg(session->hub()->port());
            text += tr("\n\nOthers can join at: %1").arg(where.join(", "));
        }
        QMessageBox::information(this, tr("Live Session"), text);
    }));
    menu->addAction(act(tr("Leave Session"), QKeySequence(), [this, session]() {
        if (!session->isActive()) return;
        if (session->isHosting()
            && QMessageBox::question(this, tr("Leave Session"),
                                     tr("You are hosting this session: leaving ends it for everyone. Continue?"))
                   != QMessageBox::Yes)
            return;
        session->leave();
        statusBar()->showMessage(tr("Left the live session. The files stay in %1.").arg(QDir::toNativeSeparators(session->folder())), 6000);
    }));

    connect(session, &LiveSession::stateChanged, this, &MainWindow::updateLiveState);
    connect(session, &LiveSession::peersChanged, this, &MainWindow::updateLiveState);
    connect(session, &LiveSession::message, this, [this](const QString &text, bool error) {
        if (!isActiveWindow()) return;
        if (error) QMessageBox::warning(this, tr("Live Session"), text);
        else statusBar()->showMessage(text, 5000);
    });
    updateLiveState();
}

void MainWindow::updateLiveState()
{
    auto *s = LiveSession::instance();
    if (!m_liveLabel) return;
    switch (s->state()) {
    case LiveSession::State::Off:
        m_liveLabel->clear();
        break;
    case LiveSession::State::Connecting:
        m_liveLabel->setStyleSheet("color: #b7791f;");
        m_liveLabel->setText(tr("Live: connecting…"));
        break;
    case LiveSession::State::Reconnecting:
        m_liveLabel->setStyleSheet("color: #b7791f;");
        m_liveLabel->setText(tr("Live: offline, retrying…"));
        break;
    case LiveSession::State::Online: {
        m_liveLabel->setStyleSheet("color: #2f855a; font-weight: bold;");
        const QStringList others = s->peers();
        m_liveLabel->setText(tr("● Live (%n)", nullptr, int(others.size())));
        m_liveLabel->setToolTip(others.join("\n"));
        break;
    }
    }
}
#else
void MainWindow::createLiveMenu() {}
void MainWindow::updateLiveState() {}
#endif
