#pragma once

/**
 * @file BookTools.h
 * @brief Document-wide editing and checking.
 *
 * - bookFiles():   the .tex files of a document (everything reached from the master, commented-out
 *   chapters included), optionally all .tex in the folder.
 * - Replace in All Files: search + plan.
 * - Rebase labels:  eq:Part:Chapter:Section:…:Name built from heading titles, with every reference
 *   updated and clashes numbered and reported.
 * - Checks:        equations / tables / figures without labels, references to labels that don't
 *   exist, duplicates, labels placed before captions.
 * - Figure files:  missing or misplaced image files, with fixes.
 *
 * Every change is returned as a Restructure::Plan, so it is applied through the same journal and
 * can be undone exactly.
 */

#include "Restructure.h"

#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QVector>

/** @brief Document-wide search, label rebasing, checks and figure management. */
namespace BookTools {

/**
 * @brief Lists the .tex files of a document in reading order.
 *
 * Files reached through commented-out inclusions are listed too.
 *
 * @param master Path of the master file.
 * @param includeAllTexInFolder Also list every other .tex file in the project folder.
 * @return Absolute paths.
 */
QStringList bookFiles(const QString &master, bool includeAllTexInFolder);

// ---- Replace in All Files
/** @brief One match of a search in all files. */
struct Match {
    QString file;
    int line = 0;            ///< 1-based
    int start = 0, length = 0;   ///< offset in the whole file text
    QString lineText;
    QString replacement;     ///< what this match will become
};

/**
 * @brief Searches files for a regular expression and works out each replacement.
 *
 * @param files Files to search.
 * @param re Expression to find; empty matches are skipped.
 * @param replacement Replacement text.
 * @param useCaptures Expand \\1, \\2 … in the replacement.
 * @return The matches, file by file.
 */
QVector<Match> search(const QStringList &files, const QRegularExpression &re, const QString &replacement, bool useCaptures);

/**
 * @brief Plans the replacement of the chosen matches.
 *
 * @param chosen Matches from search().
 * @param title Title of the change, shown by Undo.
 * @return A plan for Restructure::apply().
 */
Restructure::Plan replacePlan(const QVector<Match> &chosen, const QString &title);

// ---- Rebase labels
/** @brief Options of rebase(). */
struct RebaseOptions {
    bool includePart = false;
    bool normalizePrefixes = true;
    QString onlyFile;        ///< empty: every label in the document; else only labels defined in this file
    int deepestLevel = 3;    ///< deepest heading level in the path: 1 chapter, 2 section, 3 subsection, 4 subsubsection
};
/** @brief One label renamed by rebase(). */
struct LabelChange {
    QString oldKey, newKey;
    QString file;
    int line = 0;            ///< 1-based
    int refs = 0;            ///< references updated
    bool clash = false;      ///< numbered because another label got the same name
    bool duplicateOld = false;   ///< the old label was defined more than once
};
/** @brief Result of rebase(): the changes, what was left alone, and the plan. */
struct RebaseResult {
    QVector<LabelChange> changes;
    QStringList skipped;     ///< labels left alone, with the reason
    Restructure::Plan plan;
};

/**
 * @brief Rebuilds labels from the headings they sit under and updates every reference.
 *
 * @param master Path of the master file.
 * @param files Files whose labels are rebased, unless RebaseOptions::onlyFile is set. References
 *        are updated in these files and in every file of the document.
 * @param opt Options.
 * @return The changes and a plan for Restructure::apply().
 */
RebaseResult rebase(const QString &master, const QStringList &files, const RebaseOptions &opt);

/**
 * @brief Short name for a heading, used as one part of a label.
 *
 * It is the acronym in parentheses if there is one, else the first significant word: "Quantum
 * Chromodynamics (QCD)" gives "QCD".
 *
 * @param title Heading title.
 * @return The short name; empty if the title has no usable word.
 */
QString titleToTag(const QString &title);

// ---- Checks
/** @brief A problem reported by check(). */
struct Finding {
    QString category;        ///< e.g. "Equation without a label"
    QString message;
    QString file;
    int line = 0;
    int severity = 1;        ///< 0 error, 1 warning, 2 info
};
/** @brief What check() looks at. */
enum class CheckKind { Equations, Tables, Figures };

/**
 * @brief Checks equations, tables or figures and the references to them.
 *
 * Reports missing labels and captions, labels placed before the caption, duplicate and unused
 * labels, and references to labels that do not exist.
 *
 * @param master Path of the master file.
 * @param files Not used at present; the files are found from the master.
 * @param kind What to check.
 * @param includeCommented Also check commented-out chapters.
 * @return The problems found.
 */
QVector<Finding> check(const QString &master, const QStringList &files, CheckKind kind, bool includeCommented = false);

// ---- Figure files
/** @brief A problem with an image or ancillary file. */
struct FigureIssue {
    QString kind;            ///< "missing", "misplaced", "shared", "unused", "ancillary"
    QString message;
    QString file;            ///< .tex file using it (or the image for "unused")
    int line = 0;
    QString image;           ///< resolved image / the ancillary file
    QString target;          ///< where Fix puts it (misplaced, ancillary)
    bool fixable = false;
};

/**
 * @brief Finds missing, misplaced, shared and unused image files, and misplaced papers and notes.
 *
 * @param master Path of the master file.
 * @param files Not used at present; the files are found from the master.
 * @param includeCommented Also check commented-out chapters.
 * @param layout Layout that decides where files belong.
 * @return The problems found.
 */
QVector<FigureIssue> checkFigureFiles(const QString &master, const QStringList &files, bool includeCommented = false,
                                      Restructure::Layout layout = Restructure::Layout::Master);

/**
 * @brief Plans the moves that put misplaced files where they belong, and updates their references.
 *
 * @param master Path of the master file.
 * @param files Not used at present; the files are found from the master.
 * @param toFix Issues from checkFigureFiles(); those that are not fixable are skipped.
 * @return A plan for Restructure::apply().
 */
Restructure::Plan fixFigureFiles(const QString &master, const QStringList &files, const QVector<FigureIssue> &toFix);

} // namespace BookTools
