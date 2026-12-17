#pragma once
#include <QHash>
#include <QSet>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>

class Project;

// LaTeX syntax highlighting. Colors and font styles come from the Syntax
// Highlighting tab of the Preferences (one set per color scheme).
// Display math, math environments, verbatim and picture environments may
// span lines; the block state remembers which one is open.
//
// It also draws the inline checks of Preferences > Editor > Inline checking
// (spelling, references, citations, packages, syntax) as underlines with a
// tooltip, and hides \alpha, \leq … behind their symbols when
// Preferences > Completion > Auto replace LaTeX commands is on (CodeEditor
// paints the symbols; the line with the cursor shows the source).
class LatexHighlighter : public QSyntaxHighlighter {
    Q_OBJECT
public:
    explicit LatexHighlighter(QTextDocument *doc);

    // Format properties set on characters, read by CodeEditor.
    enum Property {
        ConcealGlyph = QTextFormat::UserProperty + 1,   // QString shown instead of the command
        ConcealColor,                                   // QColor of that symbol
        SpellingError,                                  // bool: misspelled word
        CheckMessage,                                   // QString: inline check message
        ReviewMarker,                                   // bool: hidden review marker
        ReviewItem,                                     // int: index of the review item + 1
    };

    static LatexHighlighter *of(QTextDocument *doc);

    // Re-reads the colors from the preferences and highlights the document again.
    void reloadFormats();
    // Updates every highlighter of the application.
    static void reloadAll();
    // After a word was ignored or added to the dictionary: lines containing it.
    static void rehighlightWord(const QString &word);
    // After the project's labels or bibliography changed: lines with references.
    static void refreshProjectChecks(Project *project);

    // Re-highlights blocks without the change counting as an edit
    // (folds, the change list and the project ignore it).
    void rehighlightQuietly(const QList<QTextBlock> &blocks);
    void rehighlightAllQuietly();

    // The line that shows its source although symbols are on (the cursor's line).
    void setRevealedBlock(int blockNumber);
    bool concealing() const { return m_conceal; }

protected:
    void highlightBlock(const QString &text) override;

private:
    QTextCharFormat fmt(const char *role) const { return m_formats.value(role); }
    void normalSpan(const QString &text, int start, int end);
    void mathSpan(const QString &text, int start, int end);
    void pictureSpan(const QString &text, int start, int end);
    void markCharacters(const QString &text);
    // Spelling, references, citations and packages in plain text.
    void checkText(const QString &text, int start, int end);
    void conceal(int at, int length, const QString &glyph, const QColor &color);
    void mark(int start, int length, const QColor &color, const QString &message, bool spelling = false);
    void reviewFormats();               // suggested changes and comments (Review)
    void reviewChanged();               // re-highlights the lines whose review marks changed

    QHash<QString, QTextCharFormat> m_formats;
    bool m_charAnalysis = true;
    bool m_spelling = false;
    bool m_checkRefs = false;
    bool m_checkCites = false;
    bool m_checkPackages = false;
    bool m_conceal = false;
    int m_revealed = -1;
    QHash<int, QString> m_reviewBlocks;   // block number -> what review marks it has
    // Per highlightBlock call
    Project *m_project = nullptr;
    QString m_dir;
};
