#pragma once

/**
 * @file StructurePanel.h
 * @brief The document structure browser.
 *
 * - Outline:    parts/chapters/sections across all files, with figures and tables (caption, label,
 *   images) nested under their section.
 * - Files:      the \\input/\\include tree, plus bibliography files.
 * - References: every label with its definition and all uses, every citation key with its uses,
 *   every image with its uses.
 *
 * Every item knows its file and line; activating it opens the place.
 */

#include <QWidget>

class Project;
class QTabWidget;
class QTreeWidget;
class QTreeWidgetItem;
class QLineEdit;

/** @brief Pane with the Outline, Files and References trees of the project. */
class StructurePanel : public QWidget {
    Q_OBJECT
public:
    /**
     * @brief Creates an empty pane.
     *
     * @param parent Parent widget.
     */
    explicit StructurePanel(QWidget *parent = nullptr);
    /** @brief Frees the saved state of the trees. */
    ~StructurePanel() override;

    /**
     * @brief Shows a project and follows its changes.
     *
     * @param p Project to show; null for none.
     */
    void setProject(Project *p);
    /** @brief Rebuilds the three trees, keeping what is expanded and the filter. */
    void refresh();

signals:
    /**
     * @brief The user activated an item.
     *
     * @param file File to open.
     * @param line 1-based line number.
     */
    void openLocation(const QString &file, int line);

    /**
     * @brief The user chose Open in New Window.
     *
     * @param file File to open.
     * @param line 1-based line number.
     */
    void openLocationInNewWindow(const QString &file, int line);
    /** @brief The user pressed Restructure…. */
    void restructureRequested();

    /**
     * @brief The user chose Rename for a file of the document (section file, figure, .bib …).
     *
     * @param path File to rename.
     */
    void renameRequested(const QString &path);   // a file of the book (section file, figure, .bib …)

private:
    /** @brief Creates one of the trees, with its activation and context menu. */
    QTreeWidget *makeTree();
    /** @brief Fills the Outline tree. */
    void buildOutline();
    /** @brief Fills the Files tree. */
    void buildFiles();
    /** @brief Fills the References tree. */
    void buildReferences();

    /**
     * @brief Hides the items that do not match, unless a descendant does.
     *
     * @param text Text to look for; empty shows everything.
     */
    void applyFilter(const QString &text);

    /**
     * @brief Shows the context menu of an item.
     *
     * @param tree Tree that was clicked.
     * @param pos Position in the tree's viewport.
     */
    void showContextMenu(QTreeWidget *tree, const QPoint &pos);

    struct TreeState;
    TreeState *m_outlineState;
    TreeState *m_filesState;
    TreeState *m_refsState;
    Project *m_project = nullptr;
    QTabWidget *m_tabs;
    QLineEdit *m_filter;
    QTreeWidget *m_outline;
    QTreeWidget *m_files;
    QTreeWidget *m_refs;
};
