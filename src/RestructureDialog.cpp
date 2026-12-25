/**
 * @file RestructureDialog.cpp
 * @brief Implementation of the Restructure window.
 */

#include "RestructureDialog.h"

#include "MissingFileDialog.h"

#include <QCheckBox>
#include <QDir>
#include <QDropEvent>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSet>
#include <QSplitter>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <functional>

using namespace Restructure;

namespace {

enum { IdRole = Qt::UserRole + 1 };

/** @brief A tree that tells us after every drop. */
class DraftTree : public QTreeWidget {
public:
    std::function<void()> beforeDrop;
    std::function<void()> afterDrop;

protected:
    /**
     * @brief Calls beforeDrop, performs the drop, then calls afterDrop.
     *
     * @param e Drop event.
     */
    void dropEvent(QDropEvent *e) override
    {
        if (beforeDrop) beforeDrop();
        QTreeWidget::dropEvent(e);
        if (afterDrop) afterDrop();
    }
};

} // namespace

RestructureDialog::RestructureDialog(const Model &model, Layout layout, QWidget *parent)
    : QDialog(parent), m_model(model), m_layout(layout)
{
    setWindowTitle(tr("Restructure — %1").arg(QFileInfo(model.master).fileName()));
    resize(1280, 820);

    auto *lay = new QVBoxLayout(this);
    const QString where = layout == Layout::Master
        ? tr("Master layout: chapters keep their folders (with Figures/ and Ancillary/); a section taken out of a file "
             "becomes a .tex file in its chapter's folder, a new chapter gets a folder of its own.")
        : layout == Layout::Classic
        ? tr("Classic layout: files stay where they are; a new chapter file goes into Chapters/.")
        : tr("FreeStyle layout: MasterTex moves no files or folders; a section taken out of a file goes beside it.");
    auto *intro = new QLabel(tr(
        "Drag parts, chapters and sections to reorder them, move them elsewhere, or promote/demote them. A heading "
        "written inside a file (✂ when marked) is given a file of its own when it moves; right-click it for "
        "<b>Put in Its Own File</b> without moving it. Nothing changes on disk until <b>Apply Changes</b>; every "
        "step is listed on the right first, and <b>Tools › Undo Last Book-Wide Change</b> restores the book "
        "exactly. Greyed items are commented out.<br><i>%1</i>").arg(where));
    intro->setWordWrap(true);
    lay->addWidget(intro);

    auto *split = new QSplitter;
    lay->addWidget(split, 1);

    auto *left = new QWidget;
    auto *leftLay = new QVBoxLayout(left);
    leftLay->setContentsMargins(0, 0, 0, 0);
    auto *filter = new QLineEdit;
    filter->setPlaceholderText(tr("Find a part, chapter or section…"));
    filter->setClearButtonEnabled(true);
    leftLay->addWidget(filter);
    auto *tree = new DraftTree;
    m_tree = tree;
    m_tree->setHeaderHidden(true);
    m_tree->setDragDropMode(QAbstractItemView::InternalMove);
    m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tree->setDefaultDropAction(Qt::MoveAction);
    m_tree->setDropIndicatorShown(true);
    m_tree->setAnimated(true);
    leftLay->addWidget(m_tree, 1);
    split->addWidget(left);

    auto *right = new QWidget;
    auto *rightLay = new QVBoxLayout(right);
    rightLay->setContentsMargins(0, 0, 0, 0);
    rightLay->addWidget(new QLabel(tr("<b>What Apply Changes will do</b>")));
    m_planView = new QPlainTextEdit;
    m_planView->setReadOnly(true);
    m_planView->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    rightLay->addWidget(m_planView, 1);
    m_figures = new QCheckBox(tr("Move figures that only the moved text uses, along with it"));
    m_figures->setEnabled(layout == Layout::Master);
    m_figures->setChecked(true);
    rightLay->addWidget(m_figures);
    m_git = new QCheckBox(tr("Git: commit before and after"));
    m_git->setEnabled(isGitRepo(model.root));
    m_git->setChecked(isGitRepo(model.root));
    if (!isGitRepo(model.root)) m_git->setToolTip(tr("This book is not a Git repository; the restructure journal still allows Undo."));
    rightLay->addWidget(m_git);
    split->addWidget(right);
    split->setSizes({640, 640});

    auto *buttons = new QHBoxLayout;
    m_status = new QLabel;
    m_undoDrag = new QPushButton(tr("Undo Last Drag"));
    auto *reset = new QPushButton(tr("Reset"));
    auto *cancel = new QPushButton(tr("Cancel"));
    m_ok = new QPushButton(tr("Apply Changes"));
    m_ok->setDefault(true);
    auto *addFigures = new QPushButton(tr("Add Figures Folders"));
    auto *addAncillary = new QPushButton(tr("Add Ancillary Folders"));
    addFigures->setToolTip(tr("Create a Figures/ folder in every folder of the book (base, parts, chapters, sections) that has none."));
    addAncillary->setToolTip(tr("Create an Ancillary/ folder in every folder of the book (base, parts, chapters, sections) that has none."));
    buttons->addWidget(addFigures);
    buttons->addWidget(addAncillary);
    buttons->addWidget(m_status, 1);
    buttons->addWidget(m_undoDrag);
    buttons->addWidget(reset);
    buttons->addWidget(cancel);
    buttons->addWidget(m_ok);
    lay->addLayout(buttons);

    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_ok, &QPushButton::clicked, this, &QDialog::accept);
    connect(reset, &QPushButton::clicked, this, [this]() {
        m_history.clear();
        m_split.clear();
        rebuild(originalTree(m_model));
        updatePlan();
    });
    connect(m_undoDrag, &QPushButton::clicked, this, [this]() {
        if (m_history.isEmpty()) return;
        rebuild(m_history.takeLast());
        updatePlan();
    });
    connect(addFigures, &QPushButton::clicked, this, [this]() { addFolders("Figures"); });
    connect(addAncillary, &QPushButton::clicked, this, [this]() { addFolders("Ancillary"); });
    connect(m_figures, &QCheckBox::toggled, this, &RestructureDialog::updatePlan);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_tree, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        QTreeWidgetItem *it = m_tree->itemAt(pos);
        if (!it) return;
        const int id = it->data(0, IdRole).toInt();
        if (id > 0 && m_model.nodes[id].kind == Kind::Missing) {
            QMenu menu;
            QAction *a = menu.addAction(tr("Create or Find Missing File…"));
            if (menu.exec(m_tree->viewport()->mapToGlobal(pos)) == a) fixMissing(id);
            return;
        }
        if (id <= 0 || m_model.nodes[id].kind != Kind::Heading) return;
        QMenu menu;
        QAction *a = menu.addAction(tr("Put in Its Own File"));
        a->setCheckable(true);
        a->setChecked(m_split.contains(id));
        if (menu.exec(m_tree->viewport()->mapToGlobal(pos)) != a) return;
        if (m_split.contains(id)) m_split.remove(id); else m_split.insert(id);
        rebuild(currentTree());
        updatePlan();
    });
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *it) {
        const int id = it->data(0, IdRole).toInt();
        if (id > 0 && m_model.nodes[id].kind == Kind::Missing) fixMissing(id);
    });
    tree->beforeDrop = [this]() { m_history << currentTree(); };
    tree->afterDrop = [this]() { updatePlan(); };
    connect(filter, &QLineEdit::textChanged, this, [this](const QString &t) {
        std::function<bool(QTreeWidgetItem *)> visit = [&](QTreeWidgetItem *it) -> bool {
            bool any = t.isEmpty() || it->text(0).contains(t, Qt::CaseInsensitive);
            for (int i = 0; i < it->childCount(); ++i) any = visit(it->child(i)) || any;
            it->setHidden(!any);
            if (!t.isEmpty() && any) it->setExpanded(true);
            return any;
        };
        for (int i = 0; i < m_tree->topLevelItemCount(); ++i) visit(m_tree->topLevelItem(i));
    });

    rebuild(originalTree(model));
    updatePlan();
}

bool RestructureDialog::gitCommit() const { return m_git->isChecked(); }

void RestructureDialog::addItems(QTreeWidgetItem *parentItem, int nodeId, const Tree &tree)
{
    for (int c : tree.value(nodeId)) {
        const Node &n = m_model.nodes[c];
        QString label;
        switch (n.kind) {
        case Kind::Heading: label = QString("%1%2 · %3").arg(m_split.contains(c) ? "✂ " : "", kindName(n.level), n.title); break;
        case Kind::Unit: label = QString("%1 · %2").arg(kindName(n.level), n.title); break;
        case Kind::Container: label = QString("📄 %1").arg(n.title); break;
        case Kind::Plain: label = QString("%1  (no headings)").arg(n.title); break;
        case Kind::Missing: label = QString("%1  (file not found)").arg(n.title); break;
        default: label = n.title;
        }
        auto *it = new QTreeWidgetItem(parentItem, QStringList{label});
        it->setData(0, IdRole, c);
        Qt::ItemFlags f = Qt::ItemIsEnabled | Qt::ItemIsSelectable;
        if (isMovable(n)) f |= Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled;
        it->setFlags(f);
        QString tip = QDir(m_model.root).relativeFilePath(n.kind == Kind::Heading ? n.file : n.target);
        if (n.kind != Kind::Heading) tip += QString("\nincluded from %1, line %2").arg(QDir(m_model.root).relativeFilePath(n.file)).arg(n.line + 1);
        else tip += QString(", line %1").arg(n.line + 1);
        if (n.commented) tip += tr("\n(commented out — not compiled)");
        it->setToolTip(0, tip);
        if (n.commented) it->setForeground(0, palette().color(QPalette::PlaceholderText));
        if (n.kind == Kind::Missing) {
            it->setForeground(0, QColor("#c0392b"));
            it->setToolTip(0, it->toolTip(0) + tr("\nDouble-click (or right-click) to create it or find it."));
        }
        if (n.level <= 0.5 || n.kind == Kind::Container) {
            QFont fnt = it->font(0);
            fnt.setBold(true);
            it->setFont(0, fnt);
        }
        addItems(it, c, tree);
    }
}

void RestructureDialog::rebuild(const Tree &tree)
{
    // Keep what was expanded.
    QSet<int> expanded;
    bool first = m_tree->topLevelItemCount() == 0;
    std::function<void(QTreeWidgetItem *)> save = [&](QTreeWidgetItem *it) {
        if (it->isExpanded()) expanded.insert(it->data(0, IdRole).toInt());
        for (int i = 0; i < it->childCount(); ++i) save(it->child(i));
    };
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) save(m_tree->topLevelItem(i));

    m_tree->clear();
    auto *root = new QTreeWidgetItem(m_tree, QStringList{QString("📘 %1").arg(m_model.nodes[0].title)});
    root->setData(0, IdRole, 0);
    root->setFlags(Qt::ItemIsEnabled | Qt::ItemIsDropEnabled);
    addItems(root, 0, tree);

    std::function<void(QTreeWidgetItem *)> restore = [&](QTreeWidgetItem *it) {
        const int id = it->data(0, IdRole).toInt();
        const Node &n = m_model.nodes[id];
        it->setExpanded(first ? (id == 0 || n.level < 1 || n.kind == Kind::Container) : expanded.contains(id));
        for (int i = 0; i < it->childCount(); ++i) restore(it->child(i));
    };
    restore(root);
}

Tree RestructureDialog::currentTree() const
{
    Tree t;
    std::function<void(QTreeWidgetItem *)> walk = [&](QTreeWidgetItem *it) {
        QVector<int> kids;
        for (int i = 0; i < it->childCount(); ++i) {
            kids << it->child(i)->data(0, IdRole).toInt();
            walk(it->child(i));
        }
        if (!kids.isEmpty()) t.insert(it->data(0, IdRole).toInt(), kids);
    };
    if (m_tree->topLevelItemCount() > 0) walk(m_tree->topLevelItem(0));
    return t;
}

void RestructureDialog::updatePlan()
{
    m_plan = makePlan(m_model, currentTree(), m_figures->isChecked(), m_layout, m_split);
    QStringList lines;
    for (const QString &e : m_plan.errors) lines << "✖ " + e;
    if (!m_plan.errors.isEmpty()) lines << QString();
    for (const QString &s : m_plan.steps) lines << (s.startsWith("    ") ? s : "• " + s);
    if (!m_plan.warnings.isEmpty()) lines << QString();
    for (const QString &w : m_plan.warnings) lines << "⚠ " + w;
    m_planView->setPlainText(lines.join('\n'));
    const bool can = m_plan.errors.isEmpty() && !m_plan.isEmpty();
    m_ok->setEnabled(can);
    m_undoDrag->setEnabled(!m_history.isEmpty());
    m_status->setText(!m_plan.errors.isEmpty() ? tr("Fix the problems marked ✖ (or Undo Last Drag) to continue.")
                      : m_plan.isEmpty() ? tr("No changes yet.")
                      : tr("%n file(s) will be edited, %1 item(s) moved.", nullptr, int(m_plan.newContents.size()))
                            .arg(m_plan.relocations.size()));
}

void RestructureDialog::fixMissing(int nodeId)
{
    if (!m_apply) return;
    if (!m_plan.isEmpty() || !m_split.isEmpty() || !m_history.isEmpty()) {
        const auto b = QMessageBox::question(this, tr("Missing File"),
            tr("Creating or moving the file changes the book now, so the tree is read again and your "
               "unapplied changes here are discarded.\n\nApply your changes first, or discard them and continue?"),
            QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Cancel);
        if (b != QMessageBox::Discard) return;
    }
    const Node node = m_model.nodes[nodeId];   // a copy: the model is rebuilt below
    MissingFileDialog dlg(m_model, node, m_layout, this);
    if (dlg.exec() != QDialog::Accepted) return;
    const bool moved = dlg.movesFile();
    if (!m_apply(dlg.plan())) return;

    m_model = build(m_model.master);
    m_history.clear();
    m_split.clear();
    rebuild(originalTree(m_model));
    updatePlan();

    // Show the file where it now is.
    std::function<QTreeWidgetItem *(QTreeWidgetItem *)> find = [&](QTreeWidgetItem *it) -> QTreeWidgetItem * {
        const Node &n = m_model.nodes[it->data(0, IdRole).toInt()];
        if (n.kind != Kind::Heading && n.target == node.target && n.file == node.file && n.line == node.line) return it;
        for (int i = 0; i < it->childCount(); ++i)
            if (QTreeWidgetItem *r = find(it->child(i))) return r;
        return nullptr;
    };
    if (m_tree->topLevelItemCount())
        if (QTreeWidgetItem *it = find(m_tree->topLevelItem(0))) {
            for (QTreeWidgetItem *p = it->parent(); p; p = p->parent()) p->setExpanded(true);
            m_tree->setCurrentItem(it);
            m_tree->scrollToItem(it);
        }
    m_status->setText(tr("%1 %2. Tools › Undo Last Book-Wide Change reverses it.")
        .arg(moved ? tr("Moved into place:") : tr("Created"), QDir(m_model.root).relativeFilePath(node.target)));
}

void RestructureDialog::addFolders(const QString &sub)
{
    if (!m_apply) return;
    const Plan p = addFoldersPlan(m_model, sub);
    if (p.createDirs.isEmpty()) {
        m_status->setText(tr("Every folder of the book has a %1/ folder already.").arg(sub));
        return;
    }
    QStringList lines = p.steps;
    if (lines.size() > 25) { const int more = int(lines.size()) - 24; lines = lines.mid(0, 24); lines << tr("… and %1 more").arg(more); }
    if (QMessageBox::question(this, tr("Add %1 Folders").arg(sub),
            tr("Create %n %1/ folder(s)?", nullptr, int(p.createDirs.size())).arg(sub) + "\n\n" + lines.join('\n')
                + tr("\n\nThis happens now (your drags here are kept). Tools › Undo Last Book-Wide Change removes them again."))
        != QMessageBox::Yes)
        return;
    if (!m_apply(p)) return;
    m_status->setText(tr("Created %n %1/ folder(s).", nullptr, int(p.createDirs.size())).arg(sub));
}
