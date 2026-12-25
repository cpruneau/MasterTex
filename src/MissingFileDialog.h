#pragma once

/**
 * @file MissingFileDialog.h
 * @brief For a red (file not found) entry of the Restructure tree.
 *
 * Either creates the file where the document expects it — with a first heading, draft text and/or
 * Lorem ipsum — or searches the project folder for a file of that name and moves it into place. The
 * result is a Restructure::Plan, so it is journaled and Undo Last Book-Wide Change reverses it.
 */

#include "Restructure.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QWidget;

/** @brief Dialog that creates a missing file or moves an existing one into its place. */
class MissingFileDialog : public QDialog {
public:
    /**
     * @brief Creates the dialog.
     *
     * @param model The document; it must outlive the dialog.
     * @param missing The missing file's node; it must outlive the dialog.
     * @param layout Layout of the project.
     * @param parent Parent widget.
     */
    MissingFileDialog(const Restructure::Model &model, const Restructure::Node &missing,
                      Restructure::Layout layout, QWidget *parent = nullptr);

    /** @brief The plan to apply, once the dialog is accepted. */
    const Restructure::Plan &plan() const { return m_plan; }
    /** @brief True if the plan moves an existing file instead of creating one. */
    bool movesFile() const { return !m_found.isEmpty(); }
    /** @brief Absolute path where the document expects the file. */
    QString expectedPath() const;

    /** @brief The text the new file gets (heading, \% !TEX root line, draft). */
    QString fileText() const;

    /**
     * @brief Checks a file the user picked and asks whether to move it into place.
     *
     * @param picked Path of the file.
     * @return True if the file will be moved.
     */
    bool offerFile(const QString &picked);

private:
    /** @brief Searches the project folder for the file and offers what it finds. */
    void search();
    /** @brief Lets the user pick the file. */
    void browse();

    /**
     * @brief Chooses the file to move, or none.
     *
     * @param path Path of the file; empty to create a new file instead.
     */
    void setFound(const QString &path);

    /**
     * @brief Makes the plan before closing; the dialog stays open if the plan has errors.
     *
     * @param r Result code of the dialog.
     */
    void done(int r) override;

    const Restructure::Model &m_model;
    const Restructure::Node &m_missing;
    Restructure::Layout m_layout;
    Restructure::Plan m_plan;
    QString m_found;

    QGroupBox *m_createBox;
    QComboBox *m_level;
    QLineEdit *m_title;
    QCheckBox *m_root;
    QPlainTextEdit *m_draft;
    QSpinBox *m_loremCount;
    QPushButton *m_search;
    QLabel *m_searchResult;
    QWidget *m_moveRow;
    QLabel *m_moveLabel;
    QPushButton *m_ok;
};
