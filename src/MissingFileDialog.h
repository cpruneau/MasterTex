#pragma once
// MissingFileDialog: for a red (file not found) entry of the Restructure tree.
// Either creates the file where the book expects it — with a first heading,
// draft text and/or Lorem ipsum — or searches the book folder for a file of
// that name and moves it into place. The result is a Restructure::Plan, so it
// is journaled and Undo Last Book-Wide Change reverses it.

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

class MissingFileDialog : public QDialog {
public:
    MissingFileDialog(const Restructure::Model &model, const Restructure::Node &missing,
                      Restructure::Layout layout, QWidget *parent = nullptr);

    const Restructure::Plan &plan() const { return m_plan; }
    bool movesFile() const { return !m_found.isEmpty(); }
    QString expectedPath() const;

    // The text the new file gets (heading, % !TEX root line, draft).
    QString fileText() const;

    // Browse… after the file is picked: checks it and asks to move it into place.
    bool offerFile(const QString &picked);

private:
    void search();
    void browse();
    void setFound(const QString &path);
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
