#pragma once

/**
 * @file RestructureDialog.h
 * @brief Drag-and-drop editing of the document's structure.
 *
 * The tree is a draft — nothing changes on disk until OK. The right-hand side always shows the full
 * plan of what OK will do.
 */

#include "Restructure.h"

#include <QDialog>
#include <QSet>
#include <QVector>
#include <functional>

class QCheckBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

/** @brief The Restructure window: a draft tree on the left, the plan on the right. */
class RestructureDialog : public QDialog {
    Q_OBJECT
public:
    /**
     * @brief Creates the dialog.
     *
     * @param model The document, from Restructure::build().
     * @param layout Layout of the project.
     * @param parent Parent widget.
     */
    RestructureDialog(const Restructure::Model &model, Restructure::Layout layout, QWidget *parent = nullptr);

    /** @brief The plan for the tree as it is arranged now. */
    const Restructure::Plan &plan() const { return m_plan; }
    /** @brief The document the plan refers to; it is read again after a missing file is fixed. */
    const Restructure::Model &model() const { return m_model; }   // re-read after a missing file is fixed

    /**
     * @brief Applies a plan at once (creating or moving a missing file); true if done.
     *
     * @param a Applies a plan.
     */
    void setApplier(std::function<bool(const Restructure::Plan &)> a) { m_apply = std::move(a); }
    /** @brief True if the user wants Git commits before and after the change. */
    bool gitCommit() const;

private:
    /**
     * @brief Shows an arrangement in the tree, keeping what was expanded.
     *
     * @param tree Arrangement to show.
     */
    void rebuild(const Restructure::Tree &tree);
    /** @brief The arrangement shown in the tree. */
    Restructure::Tree currentTree() const;
    /** @brief Works out the plan for the current arrangement and shows it. */
    void updatePlan();

    /**
     * @brief Lets the user create or find a missing file, then reads the document again.
     *
     * @param nodeId Node of the missing file.
     */
    void fixMissing(int nodeId);

    /**
     * @brief Creates a sub-folder in every folder of the document that lacks it, after
     *        confirmation.
     *
     * @param sub Name of the sub-folder.
     */
    void addFolders(const QString &sub);

    /**
     * @brief Adds the children of a node to the tree, recursively.
     *
     * @param parentItem Item of the node.
     * @param nodeId Node id.
     * @param tree Arrangement to show.
     */
    void addItems(QTreeWidgetItem *parentItem, int nodeId, const Restructure::Tree &tree);

    Restructure::Model m_model;
    std::function<bool(const Restructure::Plan &)> m_apply;
    Restructure::Layout m_layout;
    QSet<int> m_split;                      ///< headings to put in their own file without moving
    Restructure::Plan m_plan;
    QVector<Restructure::Tree> m_history;   ///< for "Undo Last Drag"
    QTreeWidget *m_tree;
    QPlainTextEdit *m_planView;
    QLabel *m_status;
    QCheckBox *m_figures;
    QCheckBox *m_git;
    QPushButton *m_ok;
    QPushButton *m_undoDrag;
};
