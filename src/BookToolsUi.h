#pragma once

/**
 * @file BookToolsUi.h
 * @brief Windows for the document-wide tools: Replace in All Files, Rebase Labels, and the Checks
 *        pane.
 *
 * Changes are handed to an "applier" (MainWindow) that saves open files, applies the plan through
 * the journal and refreshes everything.
 */

#include "BookTools.h"

#include <QDialog>
#include <QWidget>
#include <functional>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

/** @brief Applies a plan and returns true if it was carried out. */
using PlanApplier = std::function<bool(const Restructure::Plan &)>;

/** @brief Dialog for Replace in All Files: search, choose the matches, replace. */
class ReplaceAllDialog : public QDialog {
    Q_OBJECT
public:
    /**
     * @brief Creates the dialog.
     *
     * @param master Path of the master file.
     * @param apply Applies the replacements.
     * @param parent Parent widget.
     */
    ReplaceAllDialog(const QString &master, PlanApplier apply, QWidget *parent = nullptr);

    /**
     * @brief Puts a text in the Find field and selects it; an empty text leaves the field as it is.
     *
     * @param t Text to look for.
     */
    void setFindText(const QString &t);

signals:
    /**
     * @brief The user activated a match.
     *
     * @param file File of the match.
     * @param line 1-based line number.
     */
    void openLocation(const QString &file, int line);

private:
    /** @brief Searches the files and lists the matches. */
    void runSearch();
    /** @brief Replaces the matches that are checked. */
    void replaceChecked();
    /** @brief The expression that corresponds to the Find field and the options. */
    QRegularExpression regex() const;

    QString m_master;
    PlanApplier m_apply;
    QLineEdit *m_find, *m_replace;
    QCheckBox *m_case, *m_word, *m_regex, *m_all;
    QTreeWidget *m_results;
    QLabel *m_status;
    QPushButton *m_replaceBtn;
    QVector<BookTools::Match> m_matches;
};

/** @brief Dialog for Rebase Labels, with a preview of every new label. */
class RebaseDialog : public QDialog {
    Q_OBJECT
public:
    /**
     * @brief Creates the dialog and computes a first preview.
     *
     * @param master Path of the master file.
     * @param onlyFile File whose labels are rebased; empty for all files.
     * @param parent Parent widget.
     */
    RebaseDialog(const QString &master, const QString &onlyFile, QWidget *parent = nullptr);
    /** @brief The changes chosen, once the dialog is accepted. */
    const BookTools::RebaseResult &result() const { return m_result; }

signals:
    /**
     * @brief The user activated a label.
     *
     * @param file File of the label.
     * @param line 1-based line number.
     */
    void openLocation(const QString &file, int line);

private:
    /** @brief Works out the changes for the current options and shows them. */
    void recompute();
    QString m_master, m_onlyFile;
    QCheckBox *m_part, *m_prefix, *m_all, *m_onlyReview;
    QComboBox *m_depth;
    QTreeWidget *m_table;
    QLabel *m_summary;
    QPushButton *m_ok;
    BookTools::RebaseResult m_result;
};

/** @brief Pane that runs the checks and lists their findings. */
class ChecksPanel : public QWidget {
    Q_OBJECT
public:
    /**
     * @brief Creates an empty pane.
     *
     * @param parent Parent widget.
     */
    explicit ChecksPanel(QWidget *parent = nullptr);

    /**
     * @brief Sets the document to check.
     *
     * @param master Path of the master file.
     */
    void setMaster(const QString &master) { m_master = master; }

    /**
     * @brief Sets the function that carries out fixes.
     *
     * @param a Applies a plan.
     */
    void setApplier(PlanApplier a) { m_apply = std::move(a); }

    /**
     * @brief Sets the layout that decides where files belong.
     *
     * @param l Layout of the project.
     */
    void setLayout(Restructure::Layout l) { m_layout = l; }

    /**
     * @brief Checks equations, tables or figures and lists the findings.
     *
     * @param kind What to check.
     */
    void runCheck(BookTools::CheckKind kind);
    /** @brief Checks the image and ancillary files and offers to fix them. */
    void runFigureFiles();

    /**
     * @brief Lists the labels to look at after a rebase.
     *
     * @param changes Changes made; only clashes and former duplicates are listed.
     * @param skipped Labels left alone, with the reason.
     */
    void showRebaseReview(const QVector<BookTools::LabelChange> &changes, const QStringList &skipped);

signals:
    /**
     * @brief The user activated a finding.
     *
     * @param file File of the finding.
     * @param line 1-based line number.
     */
    void openLocation(const QString &file, int line);

private:
    /** @brief Fixes the figure files that are checked, after confirmation. */
    void fixChecked();
    QString m_master;
    PlanApplier m_apply;
    QTreeWidget *m_tree;
    QLabel *m_title;
    QCheckBox *m_commented;
    QPushButton *m_fix;
    QVector<BookTools::FigureIssue> m_figIssues;
    Restructure::Layout m_layout = Restructure::Layout::Master;
};
