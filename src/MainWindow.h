#pragma once

/**
 * @file MainWindow.h
 * @brief The main window: tabs, panes, menus, building, and the commands that work on the whole
 *        project.
 */

#include <QHash>
#include <QMainWindow>
#include <QPointer>
#include <QVector>
#include "Restructure.h"
#include <functional>

class CodeEditor;
class FindBar;
class PdfViewer;
class ChecksPanel;
class ReplaceAllDialog;
namespace Restructure { struct Plan; }
class Project;
class StructurePanel;
class ReviewPane;
class QSplitter;
class SymbolPanel;
class QAction;
class QToolButton;
class QDockWidget;
class QFileSystemModel;
class QLabel;
class QMenu;
class QPlainTextEdit;
class QProcess;
class QTabWidget;
class QTextDocument;
class QTreeView;
class QTreeWidget;
class QTimer;

/**
 * @brief A MasterTex window. Several can be open, also on the same project; they share its
 *        documents.
 */
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    /**
     * @brief Creates a window.
     *
     * @param projectMaster Master file of the project to open; may be empty (window without a
     *        project).
     * @param parent Parent widget.
     */
    explicit MainWindow(const QString &projectMaster = QString(), QWidget *parent = nullptr);
    /** @brief Releases the documents and the project. */
    ~MainWindow() override;

    /**
     * @brief Opens a project in this window, in place of the current one.
     *
     * @param masterFile Path of the master .tex file.
     */
    void setProject(const QString &masterFile);
    /** @brief The project of this window, or nullptr. */
    Project *project() const { return m_project; }

    /**
     * @brief Shows a file, in its existing editor if this window has one.
     *
     * @param path File to open.
     * @param line 1-based line to go to; 0 to leave the cursor where it is.
     * @return The editor, or nullptr if the file could not be opened.
     */
    CodeEditor *openFile(const QString &path, int line = 0);

    /**
     * @brief Opens another window; the first one of a run also checks the TeX programs.
     *
     * @param projectMaster Master file of the project to open; may be empty.
     */
    static MainWindow *newWindow(const QString &projectMaster = QString());

protected:
    /**
     * @brief Offers to save the documents no other window shows, then closes.
     *
     * @param e Event.
     */
    void closeEvent(QCloseEvent *e) override;

private:
    // setup
    /** @brief Builds the whole menu bar and registers its shortcuts. */
    void createMenus();          // MainWindowMenus.cpp
    /** @brief Builds the File menu. */
    void createFileMenu();
    /** @brief Builds the Edit menu. */
    void createEditMenu();
    /** @brief Builds the LaTeX menu. */
    void createLatexMenu();
    /** @brief Builds the Math menu. */
    void createMathMenu();
    /** @brief Builds the Tools menu. */
    void createToolsMenu();
    /** @brief Builds the remaining menus, from Wizards to Help. */
    void createOtherMenus();

    /**
     * @brief Fills the Tools > Version Control menu.
     *
     * @param menu Menu to fill.
     */
    void createVcsMenu(QMenu *menu);       // Tools > Version Control
    /** @brief Creates the actions shared by the Review menu and toolbar. */
    void createReviewActions();            // Review menu and toolbar

    /**
     * @brief Builds the Collaborate menu; does nothing when MasterTex is built without live
     *        collaboration.
     */
    void createLiveMenu();                 // Collaborate menu (live sessions)
    /** @brief Shows in the status bar who is in the live session. */
    void updateLiveState();                // status bar: who is in the live session
    /**
     * @brief Shows the review pane if View > Review Pane is on and the current file is under
     *        review; hides it otherwise.
     */
    void updateReviewPane();

    /**
     * @brief Puts the review pane on a side of the editor and remembers it.
     *
     * @param edge Side of the editor.
     */
    void setReviewEdge(Qt::Edge edge);

    /**
     * @brief Docks the PDF pane on a side of the editor.
     *
     * @param edge Side of the editor.
     */
    void setPdfEdge(Qt::Edge edge);
    /** @brief Shares the space between the editor and the docked PDF pane equally. */
    void halvePdfPane();

    /**
     * @brief Builds a View submenu with the four sides of the editor.
     *
     * @param title Title of the submenu.
     * @param current Tells which side is in use; asked each time the menu opens.
     * @param choose Called with the side the user chooses.
     */
    QMenu *createEdgeMenu(const QString &title, std::function<Qt::Edge()> current,
                          std::function<void(Qt::Edge)> choose);
    /** @brief Shows whether changes are tracked in the current file. */
    void updateReviewState();              // Track Changes check mark and status for the current file
    /** @brief Builds the toolbars from the menu actions. */
    void createToolBars();
    /** @brief Builds the panes around the editors. */
    void createDocks();
    /** @brief Shows the project and the current file in the window title. */
    void updateTitle();
    /** @brief Updates the names on the tabs and undocked editors; a dot marks unsaved changes. */
    void updateTabTitles();
    /** @brief Fills the menu of recent projects. */
    void updateRecentMenu();
    /** @brief Fills the Issues pane with the problems of the project and of the last build. */
    void updateIssues();

    // helpers
    /** @brief The editor commands act on, tabbed or undocked, or nullptr. */
    CodeEditor *currentEditor() const;

    /**
     * @brief The editor in a tab.
     *
     * @param index Tab index.
     */
    CodeEditor *editorAt(int index) const;
    /** @brief Every editor of this window, tabbed and undocked. */
    QList<CodeEditor *> allEditors() const;          // tabbed and undocked

    /**
     * @brief Makes an editor the current one and connects the find bar, review pane and status bar
     *        to it.
     *
     * @param e Editor; may be null.
     */
    void setActiveEditor(CodeEditor *e);

    /**
     * @brief Moves an editor from its tab to a floating window.
     *
     * @param e Editor.
     */
    void undockEditor(CodeEditor *e);

    /**
     * @brief Moves an undocked editor back to the tabs.
     *
     * @param e Editor.
     */
    void dockBack(CodeEditor *e);
    /** @brief Moves every undocked editor back to the tabs. */
    void dockAllBack();

    /**
     * @brief Tells whether an editor is in a floating window.
     *
     * @param e Editor.
     */
    bool isUndocked(CodeEditor *e) const { return m_undocked.contains(e); }

    /**
     * @brief Closes an editor, offering to save if no other editor shows the document.
     *
     * @param e Editor.
     * @return False if the user cancelled.
     */
    bool closeEditor(CodeEditor *e);

    /**
     * @brief Creates an action of this window.
     *
     * @param text Menu text.
     * @param key Built-in shortcut; may be empty.
     * @param fn What the action does.
     * @param icon Icon; may be null.
     */
    QAction *act(const QString &text, const QKeySequence &key, std::function<void()> fn,
                 const QIcon &icon = QIcon());

    /**
     * @brief Inserts a snippet in the current editor.
     *
     * @param snippet Snippet; "\%|" marks where the cursor goes.
     */
    void insert(const QString &snippet);

    /**
     * @brief Adds a submenu whose items insert snippets.
     *
     * @param parent Menu to extend.
     * @param title Title of the submenu.
     * @param items Pairs of label and snippet; an empty label gives a separator.
     */
    QMenu *snippetMenu(QMenu *parent, const QString &title, const QList<QPair<QString, QString>> &items);

    /**
     * @brief Closes the editor in a tab.
     *
     * @param index Tab index.
     * @return False if the user cancelled.
     */
    bool closeTab(int index);

    /**
     * @brief Asks whether to save modified documents.
     *
     * @param docs Documents to consider.
     * @return False if the user cancelled or saving failed.
     */
    bool maybeSave(const QList<QTextDocument *> &docs);

    /**
     * @brief Saves a document and reports a failure.
     *
     * @param doc Document.
     * @return False on failure.
     */
    bool saveDocument(QTextDocument *doc);

    /**
     * @brief Asks for a new path and saves a document there.
     *
     * @param doc Document.
     * @return False on failure or if the user cancelled.
     */
    bool saveDocumentAs(QTextDocument *doc);

    /**
     * @brief Saves every modified document of the application.
     *
     * @return False as soon as one fails.
     */
    bool saveAll();

    /**
     * @brief Opens a place in the source in a new window with the same project.
     *
     * @param file File to open.
     * @param line 1-based line number.
     */
    void openLocationInNewWindow(const QString &file, int line);

    // commands
    /** @brief Asks for a path, creates the file and opens it. */
    void newFile();
    /** @brief Asks for files and opens them. */
    void openFileDialog();
    /** @brief Asks for a master file and opens its project. */
    void openProjectDialog();
    /** @brief Asks for a line number and goes there. */
    void gotoLineDialog();
    /** @brief Records the current file and line for toggleBackForward(). */
    void rememberPosition();
    /** @brief Switches between the current and the previous position. */
    void toggleBackForward();

    /**
     * @brief Inserts a reference to the nearest label in the file.
     *
     * @param next True for the label after the cursor, false for the one before.
     */
    void insertRefToLabel(bool next);

    /**
     * @brief Asks for a .tex file and inserts a command with its path, relative to the project.
     *
     * @param command Command, such as \\input.
     */
    void insertFileCommand(const QString &command);
    /** @brief Lists repeated and undesirable words of the current file, as set in the Preferences. */
    void findRepetitions();
    /** @brief Looks up the word at the cursor in the thesaurus. */
    void thesaurus();
    /** @brief Opens a terminal in the project folder. */
    void openTerminal();
    /** @brief Opens the LaTeX log file. */
    void viewLog();
    /** @brief Shows the build issues in the gutters of the editors. */
    void updateLogMarkers();
    /** @brief Lets the user choose a label and inserts a reference to it. */
    void insertReference();
    /** @brief Lets the user choose a bibliography key and inserts a citation. */
    void insertCitation();

    /**
     * @brief Compiles the project with the build program of the Preferences.
     *
     * @param full Rebuild everything instead of what changed.
     */
    void runBuild(bool full);

    /**
     * @brief Makes sure a project is open; if not, finds the master file from the current file.
     *
     * @return False if there is no project; the user has been told.
     */
    bool ensureProject();

    /**
     * @brief Saves all files and runs a program in the project folder, with its output in the log
     *        pane.
     *
     * @param program Program name or path.
     * @param args Arguments.
     * @param label Text shown while it runs.
     * @param latexRun True if the output is a LaTeX log to look for errors in.
     */
    void runTool(const QString &program, const QStringList &args, const QString &label, bool latexRun);

    /**
     * @brief Runs one auxiliary program of the build.
     *
     * @param tool "bibliography", "glossary" or "index".
     */
    void runAuxTool(const QString &tool);   // "bibliography", "glossary", "index"
    /** @brief Deletes the auxiliary files of the build. */
    void cleanBuild();
    /** @brief Shows the PDF in the internal or external viewer, as set in the Preferences. */
    void viewPdf();
    /** @brief Shows the PDF in another application. */
    void viewPdfExternal();
    /** @brief Opens the Restructure window and applies the chosen changes. */
    void restructure();
    /** @brief Creates a new project and opens it. */
    void newProject();
    /** @brief Lets the user change the layout of the project. */
    void chooseProjectLayout();
    /** @brief Shows the layout of the project in the status bar. */
    void updateLayoutLabel();
    /** @brief Folder where the figure wizard starts looking, according to the layout. */
    QString figureStartDir() const;

    /**
     * @brief Saves all files, applies a plan and updates the open documents.
     *
     * @param plan Plan to carry out.
     * @return True if it was applied.
     */
    bool applyPlan(const Restructure::Plan &plan);

    /**
     * @brief Asks for a new name for a file or folder and renames it.
     *
     * Inside the project, every reference to it is updated.
     *
     * @param path File or folder.
     */
    void renameInBrowser(const QString &path);
    /** @brief Opens the Replace in All Files window. */
    void replaceInAllFiles();

    /**
     * @brief Opens the Rebase Labels dialog and applies the result.
     *
     * @param currentFileOnly Rebase only the labels of the current file.
     */
    void rebaseLabels(bool currentFileOnly);
    /** @brief Shows the Checks pane. */
    void showChecks();
    /** @brief Undoes the last document-wide change, after confirmation. */
    void undoRestructure();

    /**
     * @brief Updates open documents and the project after files changed on disk.
     *
     * @param pathMap Old path -> new path of what moved.
     * @param changedFiles Files whose text changed.
     */
    void afterFilesChanged(const QHash<QString, QString> &pathMap, const QStringList &changedFiles);

    /**
     * @brief Shows the place of the cursor in the PDF.
     *
     * @param e Editor.
     */
    void syncToPdf(CodeEditor *e);
    /** @brief Path of the project's PDF; the file may not exist. */
    QString pdfPath() const;
    /** @brief Opens the Preferences. */
    void showPreferences();
    /** @brief Applies toolbar icon size and other window-level settings. */
    void applyPreferences();      // toolbar icons and other window-level settings
    /** @brief Warns if TeX programs are missing. */
    void checkSanity();           // Preferences > General > Sanity check on startup
    /** @brief Reloads the PDF pane after a build, in the update style of the Preferences. */
    void refreshPreview();        // reload the PDF pane after a build, per the update style
    /** @brief Shows the About box. */
    void about();
    /** @brief Shows the notices and licences of the libraries MasterTex uses. */
    void showLicenses();

    /**
     * @brief Changes the font size of all editors of this window.
     *
     * @param delta Points to add; negative to reduce.
     */
    void zoom(int delta);
    /** @brief Runs the chapter wizard, inserts the inclusion and opens the new file. */
    void wizardChapter();

    // build output
    /** @brief Collects errors, warnings and bad boxes from the build output. */
    void parseBuildLog();

    ReviewPane *m_review = nullptr;
    QSplitter *m_centerSplit = nullptr;
    QLabel *m_trackLabel = nullptr;
    QLabel *m_liveLabel = nullptr;
    QMetaObject::Connection m_trackConn;
    QPointer<Project> m_project;
    QTabWidget *m_tabs = nullptr;
    StructurePanel *m_structure = nullptr;
    SymbolPanel *m_symbols = nullptr;
    QTreeView *m_fileView = nullptr;
    QFileSystemModel *m_fsModel = nullptr;
    QTreeWidget *m_issues = nullptr;
    int m_issueFilter = 0;   ///< IssueFilter in MainWindow.cpp: which severities the Issues pane shows
    QPlainTextEdit *m_log = nullptr;
    QDockWidget *m_messagesDock = nullptr;
    QTabWidget *m_messageTabs = nullptr;
    QProcess *m_build = nullptr;
    QLabel *m_status = nullptr;
    QMenu *m_recentMenu = nullptr;
    QMenu *m_viewMenu = nullptr;
    QMetaObject::Connection m_cursorConn;
    QPointer<CodeEditor> m_activeEditor;
    QHash<CodeEditor *, QDockWidget *> m_undocked;
    int m_dockCounter = 0;
    FindBar *m_findBar = nullptr;
    PdfViewer *m_pdf = nullptr;
    Restructure::Layout m_layout = Restructure::Layout::Master;
    QToolButton *m_layoutButton = nullptr;
    ChecksPanel *m_checks = nullptr;
    QDockWidget *m_checksDock = nullptr;
    QPointer<ReplaceAllDialog> m_replaceAll;
    QDockWidget *m_pdfDock = nullptr;
    bool m_pdfHalve = false;   ///< halvePdfPane() when the PDF pane is next shown
    QTreeWidget *m_repetitions = nullptr;
    bool m_viewAfterBuild = false;
    QTimer *m_recompileTimer = nullptr;   ///< Preferences: auto-recompile on save
    bool m_latexRun = false;
    bool m_logMarkersOn = true;
    QString m_navFile;
    int m_navLine = 0;
    QString m_buildOutput;
    /** @brief A problem reported by the last build. */
    struct BuildIssue { int severity; QString message; QString file; int line; };
    QVector<BuildIssue> m_buildIssues;

    QHash<QString, QAction *> m_a;   ///< named actions shared by menus and toolbars
    QAction *m_runAct = nullptr;
    QAction *m_runAllAct = nullptr;
    QAction *m_stopAct = nullptr;
};
