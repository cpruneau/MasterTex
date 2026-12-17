#pragma once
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

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    // projectMaster may be empty (window without a project).
    explicit MainWindow(const QString &projectMaster = QString(), QWidget *parent = nullptr);
    ~MainWindow() override;

    void setProject(const QString &masterFile);
    Project *project() const { return m_project; }
    CodeEditor *openFile(const QString &path, int line = 0);

    static MainWindow *newWindow(const QString &projectMaster = QString());

protected:
    void closeEvent(QCloseEvent *e) override;

private:
    // setup
    void createMenus();          // MainWindowMenus.cpp
    void createFileMenu();
    void createEditMenu();
    void createLatexMenu();
    void createMathMenu();
    void createToolsMenu();
    void createOtherMenus();
    void createVcsMenu(QMenu *menu);       // Tools > Version Control
    void createReviewActions();            // Review menu and toolbar
    void createLiveMenu();                 // Collaborate menu (live sessions)
    void updateLiveState();                // status bar: who is in the live session
    void updateReviewState();              // Track Changes check mark and status for the current file
    void createToolBars();
    void createDocks();
    void updateTitle();
    void updateTabTitles();
    void updateRecentMenu();
    void updateIssues();

    // helpers
    CodeEditor *currentEditor() const;
    CodeEditor *editorAt(int index) const;
    QList<CodeEditor *> allEditors() const;          // tabbed and undocked
    void setActiveEditor(CodeEditor *e);

    // Undocked editors live in their own floating dock windows.
    void undockEditor(CodeEditor *e);
    void dockBack(CodeEditor *e);
    void dockAllBack();
    bool isUndocked(CodeEditor *e) const { return m_undocked.contains(e); }
    bool closeEditor(CodeEditor *e);
    QAction *act(const QString &text, const QKeySequence &key, std::function<void()> fn,
                 const QIcon &icon = QIcon());
    void insert(const QString &snippet);
    // Adds a submenu whose items insert snippets: {label, snippet}.
    QMenu *snippetMenu(QMenu *parent, const QString &title, const QList<QPair<QString, QString>> &items);
    bool closeTab(int index);
    bool maybeSave(const QList<QTextDocument *> &docs);
    bool saveDocument(QTextDocument *doc);
    bool saveDocumentAs(QTextDocument *doc);
    bool saveAll();
    void openLocationInNewWindow(const QString &file, int line);

    // commands
    void newFile();
    void openFileDialog();
    void openProjectDialog();
    void gotoLineDialog();
    void rememberPosition();
    void toggleBackForward();
    void insertRefToLabel(bool next);
    void insertFileCommand(const QString &command);
    void findRepetitions();
    void thesaurus();
    void openTerminal();
    void viewLog();
    void updateLogMarkers();
    void insertReference();
    void insertCitation();
    void runBuild(bool full);
    bool ensureProject();
    void runTool(const QString &program, const QStringList &args, const QString &label, bool latexRun);
    void runAuxTool(const QString &tool);   // "bibliography", "glossary", "index"
    void cleanBuild();
    void viewPdf();
    void viewPdfExternal();
    void restructure();
    void newProject();
    void chooseProjectLayout();
    void updateLayoutLabel();
    QString figureStartDir() const;
    bool applyPlan(const Restructure::Plan &plan);
    void renameInBrowser(const QString &path);
    void replaceInAllFiles();
    void rebaseLabels(bool currentFileOnly);
    void showChecks();
    void undoRestructure();
    void afterFilesChanged(const QHash<QString, QString> &pathMap, const QStringList &changedFiles);
    void syncToPdf(CodeEditor *e);
    QString pdfPath() const;
    void showPreferences();
    void applyPreferences();      // toolbar icons and other window-level settings
    void checkSanity();           // Preferences > General > Sanity check on startup
    void refreshPreview();        // reload the PDF pane after a build, per the update style
    void about();
    void zoom(int delta);
    void wizardChapter();

    // build output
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
    int m_issueFilter = 0;   // IssueFilter in MainWindow.cpp: which severities the Issues pane shows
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
    QTreeWidget *m_repetitions = nullptr;
    bool m_viewAfterBuild = false;
    QTimer *m_recompileTimer = nullptr;   // Preferences: auto-recompile on save
    bool m_latexRun = false;
    bool m_logMarkersOn = true;
    QString m_navFile;
    int m_navLine = 0;
    QString m_buildOutput;
    struct BuildIssue { int severity; QString message; QString file; int line; };
    QVector<BuildIssue> m_buildIssues;

    QHash<QString, QAction *> m_a;   // named actions shared by menus and toolbars
    QAction *m_runAct = nullptr;
    QAction *m_runAllAct = nullptr;
    QAction *m_stopAct = nullptr;
};
