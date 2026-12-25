#pragma once

/**
 * @file FindBar.h
 * @brief Find / replace panel under the editor tabs.
 *
 * Plain text, whole-word, case-sensitive or regular-expression search; replacement may use \\1, \\2
 * … when regular expressions are on.
 */

#include <QPointer>
#include <QRegularExpression>
#include <QWidget>

class CodeEditor;
class QCheckBox;
class QLineEdit;
class QLabel;

/** @brief The find and replace bar. */
class FindBar : public QWidget {
    Q_OBJECT
public:
    /**
     * @brief Creates the bar.
     *
     * @param parent Parent widget.
     */
    explicit FindBar(QWidget *parent = nullptr);

    /**
     * @brief Sets the editor to search in.
     *
     * @param editor Editor; may be null.
     */
    void setEditor(CodeEditor *editor);

    /**
     * @brief Opens the bar, pre-filled with the selection.
     *
     * @param withReplace Also show the replace field.
     */
    void showBar(bool withReplace);   // opens the bar, pre-filled with the selection
    /** @brief The text in the Find field. */
    QString term() const;

    /**
     * @brief Selects the next match, wrapping around the end.
     *
     * @param backward Search backwards.
     * @return False if there is none.
     */
    bool findNext(bool backward = false);
    /** @brief Counts the matches and reports the number. */
    int count();

    /**
     * @brief Highlights every match.
     *
     * @return Number of matches.
     */
    int selectAllMatches();

    /**
     * @brief Replaces the selected match and selects the next one.
     *
     * @param backward Search backwards.
     * @return False if no match follows.
     */
    bool replaceNext(bool backward = false);

    /**
     * @brief Replaces every match in the file as one undo step.
     *
     * @return Number of replacements.
     */
    int replaceAll();

signals:
    /**
     * @brief Text for the bar and the status bar.
     *
     * @param text Message; empty to clear.
     */
    void message(const QString &text);

protected:
    /**
     * @brief Closes the bar on Escape.
     *
     * @param e Event.
     */
    void keyPressEvent(QKeyEvent *e) override;

private:
    /**
     * @brief The expression that corresponds to the Find field and the options.
     *
     * @param anchored Match the whole of a text only.
     */
    QRegularExpression regex(bool anchored = false) const;

    /**
     * @brief Makes sure there is an editor and a valid text to find.
     *
     * @return False if not; the bar is shown or the error reported.
     */
    bool ensureTerm();

    QPointer<CodeEditor> m_editor;
    QLineEdit *m_find;
    QLineEdit *m_replace;
    QWidget *m_replaceRow;
    QCheckBox *m_case;
    QCheckBox *m_word;
    QCheckBox *m_regex;
    QLabel *m_info;
};
