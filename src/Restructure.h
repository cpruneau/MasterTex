#pragma once

/**
 * @file Restructure.h
 * @brief Reorganising a multi-file document from its structure tree.
 *
 * - build() reads the document into a tree of parts, chapters and sections. An \\input or \\include
 *   line becomes a "unit" node; headings written inside a file are "heading" nodes, which get a
 *   file of their own when they move. Commented-out inclusions are kept, so disabled chapters can
 *   move too.
 * - makePlan() compares a rearranged tree with the original and works out every change: include
 *   lines to move, files and folders to relocate, headings to promote or demote, paths to rewrite,
 *   figures to carry.
 * - apply() carries the plan out, journaling every step so that it can roll back on failure.
 * - undo() restores the document exactly from the journal.
 */

#include <QHash>
#include <QSet>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

/** @brief Reorganising a document from its structure tree, with journaled, undoable changes. */
namespace Restructure {

/**
 * @brief How a document keeps its files.
 *
 * - Classic: Figures/ and Papers/ in the base folder; chapter files in Chapters/.
 * - Master: every folder of the tree (part, chapter) holds its main.tex plus Figures/ and
 *   Ancillary/ (papers, notes …); sections are files in it.
 * - FreeStyle: the author arranges files; MasterTex never moves files or folders.
 */
enum class Layout { Classic, Master, FreeStyle };

/**
 * @brief The layout of a project: the stored one, or else the detected one.
 *
 * @param root Folder of the master file.
 * @param[out] stored Set to true if the layout was read from `.mastertex/project.json`; may be
 *        null.
 * @return The layout.
 */
Layout loadLayout(const QString &root, bool *stored = nullptr);   // stored, else detected

/**
 * @brief Guesses the layout from the folders on disk.
 *
 * Master if some folder below the root has a main.tex that starts a chapter or part, Classic if
 * there is a Figures/ folder in the root, FreeStyle otherwise.
 *
 * @param root Folder of the master file.
 * @return The detected layout.
 */
Layout detectLayout(const QString &root);

/**
 * @brief Stores the layout in `.mastertex/project.json`.
 *
 * @param root Folder of the master file.
 * @param layout Layout to store.
 * @return False if the file could not be written.
 */
bool saveLayout(const QString &root, Layout layout);

/**
 * @brief The name of a layout: "Classic", "Master" or "FreeStyle".
 *
 * @param l Layout.
 */
QString layoutName(Layout l);

/** @brief What a node of the structure tree stands for. */
enum class Kind {
    Master,     ///< the master .tex file (root)
    Heading,    ///< \\part, \\chapter … written inside a file (moves by getting its own file)
    Unit,       ///< an \\input/\\include of a file that starts with its own heading (movable)
    Container,  ///< an included file holding several top headings, or none of its own (movable)
    Plain,      ///< an included file without headings (preamble, macros …)
    Missing     ///< an include whose file does not exist
};

/** @brief One node of the structure tree. */
struct Node {
    int id = -1;
    Kind kind = Kind::Plain;
    double level = 99;      ///< 0 part, 1 chapter, 2 section … 5 paragraph; master -1
    QString title;
    bool commented = false; ///< the include line (or an enclosing one) is commented out

    QString file;           ///< file holding the heading / include line (absolute)
    int line = -1;          ///< 0-based line of the heading / include line in `file`

    // includes
    QString target;         ///< included file (absolute)
    QString written;        ///< the path as written in the source
    bool lockedLine = false; ///< include is not alone at the start of its line

    int parent = -1;
    QVector<int> children;
};

/** @brief A document read into a structure tree. */
struct Model {
    QString root;           ///< folder of the master file
    QString master;
    QVector<Node> nodes;    ///< nodes[0] is the master
    QStringList texFiles;   ///< every .tex file under root (for path rewriting)
};

/** @brief An arrangement of the nodes: node id -> ordered child ids. */
using Tree = QHash<int, QVector<int>>;   // node id -> ordered child ids

/**
 * @brief Reads a document from disk into a structure tree.
 *
 * @param masterFile Path of the master .tex file.
 * @return The model; its first node is the master file.
 */
Model build(const QString &masterFile);

/**
 * @brief The arrangement of the nodes as they are in the files.
 *
 * @param m Model from build().
 */
Tree originalTree(const Model &m);

/**
 * @brief Tells whether the user may drag a node.
 *
 * Headings down to \\subsubsection can move (they get a file of their own); included files can move
 * if the file exists and its include command is alone on its line.
 *
 * @param n Node.
 */
bool isMovable(const Node &n);

/**
 * @brief Name of a heading level, such as "Chapter".
 *
 * @param level Heading level: 0 part, 1 chapter, 2 section and so on.
 * @return The name, or "Item" for a level outside the range.
 */
QString kindName(double level);

/** @brief A file or folder to move or rename. */
struct Relocation {
    QString from;            ///< absolute path (file or folder), original coordinates
    QString toDir;           ///< destination folder, original coordinates
    QString newName;         ///< name inside toDir (may contain one "/" for wrapping)
    bool isDir = false;
};

/** @brief Every change of one operation, worked out before anything on disk is touched. */
struct Plan {
    QStringList createDirs;  ///< folders to create (absolute), e.g. Figures/ and Ancillary/ of a new chapter
    QString title;           ///< what this change is, for the journal and Undo ("Restructure", "Rebase labels" …)
    QStringList steps;       ///< human-readable, in order
    QStringList errors;      ///< any error blocks applying
    QStringList warnings;
    QHash<QString, QString> newContents;   ///< original path -> new full text
    QVector<Relocation> relocations;
    /** @brief True if applying the plan would change nothing. */
    bool isEmpty() const { return newContents.isEmpty() && relocations.isEmpty() && createDirs.isEmpty(); }
};

/**
 * @brief Compares a rearranged tree with the original and works out every change.
 *
 * @param m Model from build().
 * @param tree The arrangement wanted.
 * @param moveExclusiveFigures Also move figures used only by the parts that move.
 * @param layout Layout that decides where files go.
 * @param split Headings written inside a file that should get their own file even if they don't
 *        move.
 * @return The plan. If its errors are not empty, it cannot be applied.
 */
Plan makePlan(const Model &m, const Tree &tree, bool moveExclusiveFigures,
              Layout layout = Layout::Master, const QSet<int> &split = {});

/** @brief Outcome of apply() or undo(). */
struct Result {
    bool ok = false;
    QString error;
    QString journalDir;
    QHash<QString, QString> pathMap;   ///< old absolute path -> new absolute path (moved items)
    QStringList changedFiles;          ///< final paths of files whose text changed
};

/**
 * @brief Carries out a plan, journaling every step.
 *
 * The original files are copied to a journal folder under `.mastertex/restructure` first. If a step
 * fails, everything done so far is rolled back.
 *
 * @param m Model the plan was made from; only its root and master are needed.
 * @param plan Plan to carry out.
 * @param gitCommit Commit the state before and after the change with Git.
 * @return What was changed, or the error.
 */
Result apply(const Model &m, const Plan &plan, bool gitCommit);

/**
 * @brief The most recent restructure that has not been undone (empty if none).
 *
 * @param root Folder of the master file.
 * @return Path of the journal folder.
 */
QString lastJournal(const QString &root);

/**
 * @brief A one-line description of a journal: title, date and size of the change.
 *
 * @param journalDir Journal folder from lastJournal().
 */
QString describeJournal(const QString &journalDir);

/**
 * @brief Reverses a journaled change and restores every file exactly.
 *
 * The result is committed if the project folder is a Git working copy.
 *
 * @param journalDir Journal folder from lastJournal().
 * @return What was restored, or the error.
 */
Result undo(const QString &journalDir);

/**
 * @brief Files touched by a change that have been edited since; undo() would lose those edits.
 *
 * @param journalDir Journal folder from lastJournal().
 * @return Paths relative to the project folder.
 */
QStringList editedSince(const QString &journalDir);

/**
 * @brief Tells whether a folder is the root of a Git working copy.
 *
 * @param root Folder to test.
 */
bool isGitRepo(const QString &root);

/**
 * @brief Searches the project folder for a missing file.
 *
 * Files with the exact name come first, then the same name in another case. In each group, files in
 * a folder of the expected name come first, then the nearest ones. Files the document already uses
 * are never offered.
 *
 * @param m Model from build().
 * @param missing Node of kind Kind::Missing.
 * @return Absolute paths of the candidates.
 */
QStringList findMissing(const Model &m, const Node &missing);

/**
 * @brief True for the master and every file the document includes (those are in their place).
 *
 * @param m Model from build().
 * @param path File to test.
 */
bool usedByBook(const Model &m, const QString &path);

/**
 * @brief Plans the creation of a missing file where the document expects it.
 *
 * In the Master layout, a new folder also gets Figures/ and Ancillary/.
 *
 * @param m Model from build().
 * @param missing Node of kind Kind::Missing.
 * @param text Text of the new file.
 * @param layout Layout of the project.
 * @return A plan for apply().
 */
Plan createMissing(const Model &m, const Node &missing, const QString &text, Layout layout);

/**
 * @brief Plans the move of a found file to the place the document expects.
 *
 * Any other \\input or \\include of the file is pointed to its new place.
 *
 * @param m Model from build().
 * @param missing Node of kind Kind::Missing.
 * @param found The file to move.
 * @return A plan for apply().
 */
Plan moveIntoPlace(const Model &m, const Node &missing, const QString &found);

/**
 * @brief Plans the renaming of a file or folder of the project.
 *
 * Renaming a file or folder of the document (Files browser › Rename…): every \\input, \\include,
 * \\subfile, \\includegraphics, \\includepdf, \\addbibresource, \\bibliography … that points at it
 * (or into it) is updated too.
 *
 * @param m Model from build().
 * @param path File or folder to rename.
 * @param newName New name, without a path.
 * @return A plan for apply(); its errors say why a name is refused.
 */
Plan renamePlan(const Model &m, const QString &path, const QString &newName);

/**
 * @brief Plans the creation of a sub-folder in every folder of the document that lacks it.
 *
 * Folders of the document's tree (the master's folder and every folder holding a part, chapter or
 * section file) that have no `sub` folder (Figures, Ancillary …) yet: a plan that creates them.
 *
 * @param m Model from build().
 * @param sub Name of the sub-folder.
 * @return A plan for apply().
 */
Plan addFoldersPlan(const Model &m, const QString &sub);

/**
 * @brief Guesses the level of a missing file's first heading from its neighbours.
 *
 * @param m Model from build().
 * @param missing Node of kind Kind::Missing.
 * @return The level: 0 part to 4 subsubsection.
 */
int guessLevel(const Model &m, const Node &missing);

/**
 * @brief Guesses a title for a missing file from its file or folder name.
 *
 * @param missing Node of kind Kind::Missing.
 * @return The title, with words separated by spaces.
 */
QString guessTitle(const Node &missing);

} // namespace Restructure
