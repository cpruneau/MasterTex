#pragma once
// RestructureDialog: drag-and-drop editing of the book's structure.
// The tree is a draft — nothing changes on disk until OK. The right-hand side
// always shows the full plan of what OK will do.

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

class RestructureDialog : public QDialog {
    Q_OBJECT
public:
    RestructureDialog(const Restructure::Model &model, Restructure::Layout layout, QWidget *parent = nullptr);

    const Restructure::Plan &plan() const { return m_plan; }
    const Restructure::Model &model() const { return m_model; }   // re-read after a missing file is fixed
    // Applies a plan at once (creating or moving a missing file); true if done.
    void setApplier(std::function<bool(const Restructure::Plan &)> a) { m_apply = std::move(a); }
    bool gitCommit() const;

private:
    void rebuild(const Restructure::Tree &tree);
    Restructure::Tree currentTree() const;
    void updatePlan();
    void fixMissing(int nodeId);
    void addFolders(const QString &sub);
    void addItems(QTreeWidgetItem *parentItem, int nodeId, const Restructure::Tree &tree);

    Restructure::Model m_model;
    std::function<bool(const Restructure::Plan &)> m_apply;
    Restructure::Layout m_layout;
    QSet<int> m_split;                      // headings to put in their own file without moving
    Restructure::Plan m_plan;
    QVector<Restructure::Tree> m_history;   // for "Undo Last Drag"
    QTreeWidget *m_tree;
    QPlainTextEdit *m_planView;
    QLabel *m_status;
    QCheckBox *m_figures;
    QCheckBox *m_git;
    QPushButton *m_ok;
    QPushButton *m_undoDrag;
};
