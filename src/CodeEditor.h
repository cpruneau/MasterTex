#pragma once
#include <QHash>
#include <QPlainTextEdit>
#include <QTextDocument>

class CodeEditor : public QPlainTextEdit {
    Q_OBJECT
public:
    explicit CodeEditor(QTextDocument *doc, QWidget *parent = nullptr);

    QString filePath() const;
    void gotoLine(int line);
    int currentLine() const;

    // Inserts a snippet. "%|" marks where the cursor goes; if text is
    // selected, the selection replaces the first "%|".
    void insertSnippet(const QString &snippet);
    void toggleComment();
    void setEditorFontSize(int pt);
    // Font, colors, gutter, indentation and typing helpers from the Preferences.
    void applyPreferences();

    // Line operations
    void deleteLines();
    void cutLineOrSelection();
    void gotoLineStart();
    void gotoLineEnd();
    void deleteToLineEnd();
    void deleteToLineStart();
    void moveLines(int direction);   // -1 up, +1 down
    void duplicateLines();
    bool sortLines();

    // Text operations
    enum class CaseOp { Lower, Upper, TitleStrict, TitleSmart };
    void changeCase(CaseOp op);

    // Occurrences
    QString wordOrSelection(bool selectWord = true);
    bool selectOccurrence(bool backward);
    int highlightAll(const QRegularExpression &re);
    void clearHighlights();

    // Bookmarks 1..9 (stored on the text block, so they move with the text)
    void toggleBookmark(int n);
    bool gotoBookmark(int n);
    void clearBookmarks();

    // Navigation through recent edits
    bool gotoChange(bool next);

    // Build markers in the gutter: line -> 0 error, 1 warning
    void setLogMarkers(const QHash<int, int> &markers);

    // Folding: sections (\part … \subparagraph), every \begin…\end
    // environment and multi-line \[ … \] can be folded from the fold column
    // in the gutter. Fold state belongs to the document, so all editors
    // showing the same file see the same folds.
    void toggleFold();     // the region starting on, or else enclosing, the cursor line
    void foldAll();        // every region except \begin{document}
    void unfoldAll();
    void gutterPressed(QMouseEvent *e);

    int lineNumberAreaWidth() const;
signals:
    // Cmd-click (Ctrl-click elsewhere): show this spot in the PDF.
    void syncToPdfRequested();

public:
    void paintLineNumbers(QPaintEvent *event);

protected:
    void resizeEvent(QResizeEvent *e) override;
    void focusInEvent(QFocusEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void paintEvent(QPaintEvent *e) override;

private:
    void updateLineNumberAreaWidth();
    void updateLineNumberArea(const QRect &rect, int dy);
    void refreshExtraSelections();
    QTextCursor selectWholeLines() const;
    void handleKey(QKeyEvent *e);
    void skipHiddenLines(int oldPos);
    int foldColumnWidth() const;

    bool insertSmartText(QKeyEvent *e);   // TeX quotes, math delimiters, spaces for Tab
    void updateTabStops();

    // From the Preferences (applyPreferences)
    int m_lineNumberEvery = 1;    // 0 none, 1 all, N every Nth line
    bool m_allowFold = true;
    bool m_foldGutter = true;
    bool m_indentSpaces = false;
    int m_indentWidth = 4;
    bool m_texQuotes = false;
    bool m_autoMath = false;

    bool m_inKey = false;                        // cursor moves by keys skip folds instead of opening them
    QVector<QPair<QRectF, int>> m_foldBoxes;     // "⋯" boxes after folded lines -> block number

    QWidget *m_lineNumbers;
    QList<QTextEdit::ExtraSelection> m_matches;
    QHash<int, int> m_logMarkers;
};
