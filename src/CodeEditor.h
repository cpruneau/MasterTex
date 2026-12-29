#pragma once

/**
 * @file CodeEditor.h
 * @brief The LaTeX source editor: line numbers, folding, completion, checks, bookmarks and review
 *        marks.
 */

#include <QHash>
#include <QPlainTextEdit>
#include <QColor>
#include <QPoint>
#include <QTextCursor>
#include <QTextDocument>

class QCompleter;
class QStandardItemModel;
class QMenu;

/**
 * @brief Editor widget for one source file.
 *
 * Several editors may show the same document; its text, undo history and folds are shared.
 */
class CodeEditor : public QPlainTextEdit {
    Q_OBJECT
public:
    /**
     * @brief Creates an editor for a document.
     *
     * @param doc Document from DocumentManager::acquire().
     * @param parent Parent widget.
     */
    explicit CodeEditor(QTextDocument *doc, QWidget *parent = nullptr);

    /** @brief Normalized path of the file being edited. */
    QString filePath() const;

    /**
     * @brief Moves the cursor to a line and centres it.
     *
     * @param line 1-based line number.
     */
    void gotoLine(int line);
    /** @brief 1-based number of the cursor's line. */
    int currentLine() const;

    /**
     * @brief Inserts a snippet.
     *
     * "\%|" marks where the cursor goes; if text is selected, the selection replaces the first
     * "\%|".
     *
     * @param snippet Text to insert.
     */
    void insertSnippet(const QString &snippet);
    /** @brief Comments the selected lines out, or uncomments them if all are commented. */
    void toggleComment();

    /**
     * @brief Changes the font size of this editor.
     *
     * @param pt Size in points.
     */
    void setEditorFontSize(int pt);
    /** @brief Applies the font, colors, gutter, indentation and typing helpers from the Preferences. */
    void applyPreferences();

    // Line operations
    /** @brief Deletes the lines touched by the selection. */
    void deleteLines();
    /** @brief Cuts the selection, or the whole line if nothing is selected. */
    void cutLineOrSelection();
    /** @brief Moves the cursor to the start of the line. */
    void gotoLineStart();
    /** @brief Moves the cursor to the end of the line. */
    void gotoLineEnd();
    /** @brief Deletes to the end of the line; at the end, joins the next line. */
    void deleteToLineEnd();
    /** @brief Deletes to the start of the line. */
    void deleteToLineStart();

    /**
     * @brief Moves the selected lines up or down by one line.
     *
     * @param direction -1 for up, +1 for down.
     */
    void moveLines(int direction);   // -1 up, +1 down
    /** @brief Copies the selected lines below themselves. */
    void duplicateLines();

    /**
     * @brief Sorts the selected lines in natural order: case is ignored and numbers compare by
     *        value.
     *
     * @return False if fewer than two lines are selected.
     */
    bool sortLines();

    // Text operations
    /** @brief The ways to change the case of a text. */
    enum class CaseOp { Lower, Upper, TitleStrict, TitleSmart };

    /**
     * @brief Changes the case of the selection, or of the word at the cursor.
     *
     * @param op What to do.
     */
    void changeCase(CaseOp op);

    // Occurrences

    /**
     * @brief The selected text, or else the word at the cursor.
     *
     * @param selectWord Also select that word.
     */
    QString wordOrSelection(bool selectWord = true);

    /**
     * @brief Selects the next occurrence of the selected text, wrapping around the end.
     *
     * Without a selection, the word at the cursor is selected first.
     *
     * @param backward Search backwards.
     * @return False if there is none.
     */
    bool selectOccurrence(bool backward);

    /**
     * @brief Highlights every match of an expression.
     *
     * @param re Expression to look for.
     * @return Number of matches.
     */
    int highlightAll(const QRegularExpression &re);
    /** @brief Removes the highlights of highlightAll(). */
    void clearHighlights();

    /**
     * @brief Sets a bookmark on the current line, or removes it if it is there.
     *
     * Bookmarks are stored on the text block, so they move with the text.
     *
     * @param n Bookmark number, 1 to 9.
     */
    void toggleBookmark(int n);

    /**
     * @brief Moves the cursor to a bookmark.
     *
     * @param n Bookmark number.
     * @return False if the bookmark is not set.
     */
    bool gotoBookmark(int n);
    /** @brief Removes every bookmark of the document. */
    void clearBookmarks();

    /**
     * @brief Moves to the nearest recently edited line above or below the cursor.
     *
     * @param next True for below, false for above.
     * @return False if there is none.
     */
    bool gotoChange(bool next);

    /**
     * @brief Shows build errors and warnings in the gutter.
     *
     * @param markers 1-based line -> 0 error, 1 warning.
     */
    void setLogMarkers(const QHash<int, int> &markers);

    /**
     * @brief Opens or updates the completion list for commands, environments, labels, citation keys
     *        and packages.
     *
     * @param manual Open the list even for a short prefix, because the user asked for it.
     */
    void complete(bool manual = true);

    /**
     * @brief Selects the next misspelled word after the cursor and offers suggestions (Tools >
     *        Check Spelling).
     *
     * @return False if there is none.
     */
    bool nextMisspelling();

    /** @brief A line drawn from a bubble of the review pane to its place in the text. */
    struct ReviewLink {
        int position;
        QColor color;
        bool current;
        bool fromRight = false;   ///< the pane is right of the editor, not left
    };

    /**
     * @brief Sets the lines to draw from the review pane.
     *
     * @param links Lines to draw.
     */
    void setReviewLinks(const QList<ReviewLink> &links);

    /**
     * @brief Highlights the text a new comment is being written on.
     *
     * @param range Text to highlight; an empty cursor removes the highlight.
     */
    void setReviewDraft(const QTextCursor &range);

    /**
     * @brief Undoes the last edit without tracking it as a suggestion.
     *
     * In a live session, only the user's own edits are undone.
     */
    void undoEdit();
    /** @brief Redoes the last undone edit without tracking it as a suggestion. */
    void redoEdit();

    // Folding: sections (\part … \subparagraph), every \begin…\end
    // environment and multi-line \[ … \] can be folded from the fold column
    // in the gutter. Fold state belongs to the document, so all editors
    // showing the same file see the same folds.

    /**
     * @brief Folds or unfolds the region that starts on the cursor's line, or else the innermost
     *        one around it.
     */
    void toggleFold();     // the region starting on, or else enclosing, the cursor line
    /** @brief Folds every region except \\begin{document}. */
    void foldAll();        // every region except \begin{document}
    /** @brief Unfolds everything. */
    void unfoldAll();

    /**
     * @brief Folds or unfolds the region clicked in the gutter.
     *
     * @param e Mouse event of the gutter.
     */
    void gutterPressed(QMouseEvent *e);

    /** @brief Width of the gutter in pixels. */
    int lineNumberAreaWidth() const;
signals:
    /** @brief The user Cmd-clicked (Ctrl-clicked elsewhere): show this spot in the PDF. */
    void syncToPdfRequested();
    /** @brief The user chose Add Comment… in the context menu, for the selected text. */
    void commentRequested();

public:
    /**
     * @brief Paints the gutter: numbers, bookmarks, build markers and fold arrows.
     *
     * @param event Paint event of the gutter.
     */
    void paintLineNumbers(QPaintEvent *event);

protected:
    /**
     * @brief Keeps the gutter as high as the editor.
     *
     * @param e Event.
     */
    void resizeEvent(QResizeEvent *e) override;

    /**
     * @brief Wraps the lines for this editor's width again, as another editor of the document may
     *        have another width.
     *
     * @param e Event.
     */
    void focusInEvent(QFocusEvent *e) override;

    /**
     * @brief Handles undo, review markers, completion and folded lines around the normal typing.
     *
     * @param e Event.
     */
    void keyPressEvent(QKeyEvent *e) override;

    /**
     * @brief Opens a fold whose box is clicked, and handles Cmd-click.
     *
     * @param e Event.
     */
    void mousePressEvent(QMouseEvent *e) override;

    /**
     * @brief Paints the text, then symbols, review marks and the boxes of folded lines.
     *
     * @param e Event.
     */
    void paintEvent(QPaintEvent *e) override;

    /**
     * @brief Shows the editor's own tooltips.
     *
     * @param e Event.
     */
    bool viewportEvent(QEvent *e) override;          // tooltips

    /**
     * @brief Pastes as one undo step, together with its review marker.
     *
     * @param source Data to paste.
     */
    void insertFromMimeData(const QMimeData *source) override;

    /**
     * @brief Inserts composed input, such as accented letters, as one undo step.
     *
     * @param e Event.
     */
    void inputMethodEvent(QInputMethodEvent *e) override;

    /**
     * @brief Shows the context menu, with spelling suggestions and Add Comment….
     *
     * @param e Event.
     */
    void contextMenuEvent(QContextMenuEvent *e) override;

private:
    /** @brief Makes room for the gutter. */
    void updateLineNumberAreaWidth();

    /**
     * @brief Scrolls or repaints the gutter with the text.
     *
     * @param rect Area of the text that needs painting.
     * @param dy Pixels scrolled; 0 if the text did not scroll.
     */
    void updateLineNumberArea(const QRect &rect, int dy);
    /** @brief Shows the current line, the matches and the text of a comment being written. */
    void refreshExtraSelections();
    /** @brief A cursor that selects the lines touched by the selection, without the last line break. */
    QTextCursor selectWholeLines() const;

    /**
     * @brief Handles Escape, the typing helpers and indentation, then types the key.
     *
     * @param e Key event.
     */
    void handleKey(QKeyEvent *e);

    /**
     * @brief Moves the cursor out of folded lines after an arrow or page key.
     *
     * @param oldPos Position before the key, which tells the direction.
     */
    void skipHiddenLines(int oldPos);
    /** @brief Width of the fold column in pixels; 0 when it is off. */
    int foldColumnWidth() const;

    /**
     * @brief Typing helpers: TeX quotes, math delimiters, spaces for Tab.
     *
     * @param e Key event.
     * @return True if the key was handled.
     */
    bool insertSmartText(QKeyEvent *e);   // TeX quotes, math delimiters, spaces for Tab
    /** @brief Sets the tab width from the font and the Preferences. */
    void updateTabStops();

    // Completion
    /** @brief What the completion list offers. */
    enum class CompletionKind { None, Command, BeginEnv, EndEnv, Label, Citation, Package };

    /**
     * @brief Finds out what can be completed at the cursor.
     *
     * @param[out] prefix Text typed so far.
     * @param[out] start Document position where the completion will replace text.
     * @return CompletionKind::None if nothing can be completed.
     */
    CompletionKind completionContext(QString *prefix, int *start) const;

    /**
     * @brief Inserts the chosen completion in place of the typed prefix.
     *
     * @param text Text or snippet to insert.
     * @param kind Kind of completion.
     */
    void insertCompletion(const QString &text, CompletionKind kind);

    /**
     * @brief Shows inline check messages, command help, label or citation information, and
     *        previews.
     *
     * @param viewportPos Position in the viewport.
     * @param globalPos Position on the screen.
     */
    void showToolTip(const QPoint &viewportPos, const QPoint &globalPos);

    /**
     * @brief Finds the formula around a position.
     *
     * @param c Position.
     * @param[out] math The formula as written.
     * @param[out] environment "" for inline math, "\\[" for display math, else the environment
     *        name.
     * @return False if there is no math there.
     */
    bool mathAt(const QTextCursor &c, QString *math, QString *environment) const;

    /**
     * @brief Finds the misspelled word at a position.
     *
     * @param position Document position.
     * @param[out] start Document position of the word.
     * @param[out] length Its length.
     * @return False if there is none.
     */
    bool misspelledAt(int position, int *start, int *length) const;

    /**
     * @brief Adds suggestions, Ignore and Add to Dictionary to a menu.
     *
     * @param menu Menu to extend.
     * @param before Action to insert them before.
     * @param start Document position of the word.
     * @param length Length of the word.
     */
    void addSpellingActions(QMenu *menu, QAction *before, int start, int length);
    /** @brief Paints the symbols shown in place of commands. */
    void paintConcealed();
    /** @brief Paints deletion marks and the lines to the review pane. */
    void paintReview();                     // deletion marks and lines to the review pane
    /** @brief Applies a pending correction of the review markers now. */
    void flushReview();

    QList<ReviewLink> m_reviewLinks;
    QTextCursor m_reviewDraft;
    int m_lastCursorPos = 0;
    bool m_snapping = false;

    QCompleter *m_completer = nullptr;
    QStandardItemModel *m_completionModel = nullptr;
    CompletionKind m_completionKind = CompletionKind::None;
    int m_completionStart = 0;          ///< position in the document where the replaced text starts
    QString m_previewKey;               ///< math preview being rendered for the tooltip
    QPoint m_previewGlobalPos;

    // From the Preferences (applyPreferences)
    int m_lineNumberEvery = 1;    ///< 0 none, 1 all, N every Nth line
    bool m_allowFold = true;
    bool m_foldGutter = true;
    bool m_indentSpaces = false;
    int m_indentWidth = 4;
    bool m_texQuotes = false;
    bool m_autoMath = false;
    bool m_autoComplete = true;
    bool m_tooltipHelp = true;
    bool m_tooltipPreview = true;

    bool m_inKey = false;                        ///< cursor moves by keys skip folds instead of opening them
    QVector<QPair<QRectF, int>> m_foldBoxes;     ///< "⋯" boxes after folded lines -> block number

    QWidget *m_lineNumbers;
    QList<QTextEdit::ExtraSelection> m_matches;
    QHash<int, int> m_logMarkers;
};
