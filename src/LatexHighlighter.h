#pragma once

/**
 * @file LatexHighlighter.h
 * @brief LaTeX syntax highlighting and the inline marks drawn with it.
 */

#include <QHash>
#include <QSet>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>

class Project;

/**
 * @brief LaTeX syntax highlighting.
 *
 * Colors and font styles come from the Syntax Highlighting tab of the Preferences (one set per
 * color scheme). Display math, math environments, verbatim and picture environments may span lines;
 * the block state remembers which one is open.
 *
 * It also draws the inline checks of Preferences > Editor > Inline checking (spelling, references,
 * citations, packages, syntax) as underlines with a tooltip, and hides \\alpha, \\leq … behind
 * their symbols when Preferences > Completion > Auto replace LaTeX commands is on (CodeEditor
 * paints the symbols; the line with the cursor shows the source).
 */
class LatexHighlighter : public QSyntaxHighlighter {
    Q_OBJECT
public:
    /**
     * @brief Attaches a highlighter to a document.
     *
     * @param doc Document to highlight.
     */
    explicit LatexHighlighter(QTextDocument *doc);

    /** @brief Format properties set on characters, read by CodeEditor. */
    enum Property {
        ConcealGlyph = QTextFormat::UserProperty + 1,   ///< QString shown instead of the command
        ConcealColor,                                   ///< QColor of that symbol
        SpellingError,                                  ///< bool: misspelled word
        CheckMessage,                                   ///< QString: inline check message
        ReviewMarker,                                   ///< bool: hidden review marker
        ReviewItem,                                     ///< int: index of the review item + 1
    };

    /**
     * @brief The highlighter of a document, or nullptr.
     *
     * @param doc Document; may be null.
     */
    static LatexHighlighter *of(QTextDocument *doc);

    /** @brief Re-reads the colors from the preferences and highlights the document again. */
    void reloadFormats();
    /** @brief Updates every highlighter of the application. */
    static void reloadAll();

    /**
     * @brief Highlights the lines containing a word again, after it was ignored or added to the
     *        dictionary.
     *
     * @param word The word.
     */
    static void rehighlightWord(const QString &word);

    /**
     * @brief Updates the reference and citation marks after the project's labels or bibliography
     *        changed.
     *
     * @param project Project that changed.
     */
    static void refreshProjectChecks(Project *project);

    /**
     * @brief Re-highlights blocks without the change counting as an edit (folds, the change list
     *        and the project ignore it).
     *
     * @param blocks Blocks to highlight.
     */
    void rehighlightQuietly(const QList<QTextBlock> &blocks);
    /** @brief Highlights the whole document again without the change counting as an edit. */
    void rehighlightAllQuietly();

    /**
     * @brief Sets the line that shows its source although symbols are on (the cursor's line).
     *
     * @param blockNumber Zero-based line.
     */
    void setRevealedBlock(int blockNumber);
    /** @brief True if commands are shown as symbols. */
    bool concealing() const { return m_conceal; }

protected:
    /**
     * @brief Highlights one line; the block state carries open math, verbatim and picture
     *        environments to the next.
     *
     * @param text Text of the line.
     */
    void highlightBlock(const QString &text) override;

private:
    /**
     * @brief The format of a syntax role.
     *
     * @param role Role id, as in Prefs::syntaxRoles().
     */
    QTextCharFormat fmt(const char *role) const { return m_formats.value(role); }

    /**
     * @brief Highlights text outside math, verbatim and pictures.
     *
     * @param text Text of the line.
     * @param start First character.
     * @param end Character after the last.
     */
    void normalSpan(const QString &text, int start, int end);

    /**
     * @brief Highlights math: text, commands and alignment characters.
     *
     * @param text Text of the line.
     * @param start First character.
     * @param end Character after the last.
     */
    void mathSpan(const QString &text, int start, int end);

    /**
     * @brief Highlights the inside of a picture environment.
     *
     * @param text Text of the line.
     * @param start First character.
     * @param end Character after the last.
     */
    void pictureSpan(const QString &text, int start, int end);

    /**
     * @brief Marks invisible and look-alike characters that often break a LaTeX run or a search.
     *
     * @param text Text of the line.
     */
    void markCharacters(const QString &text);

    /**
     * @brief Marks spelling, references, citations and packages in plain text.
     *
     * @param text Text of the line.
     * @param start First character.
     * @param end Character after the last.
     */
    void checkText(const QString &text, int start, int end);

    /**
     * @brief Hides a command behind a symbol; CodeEditor paints the symbol.
     *
     * @param at Start of the command.
     * @param length Its length.
     * @param glyph Symbol to show.
     * @param color Color of the symbol.
     */
    void conceal(int at, int length, const QString &glyph, const QColor &color);

    /**
     * @brief Underlines text and attaches a message, shown as a tooltip.
     *
     * @param start First character.
     * @param length Number of characters.
     * @param color Color of the underline.
     * @param message Message.
     * @param spelling Mark it as a spelling error; the message is then not used.
     */
    void mark(int start, int length, const QColor &color, const QString &message, bool spelling = false);
    /** @brief Formats the suggested changes and comments of the current line. */
    void reviewFormats();               // suggested changes and comments (Review)
    /** @brief Highlights again the lines whose review marks changed. */
    void reviewChanged();               // re-highlights the lines whose review marks changed

    QHash<QString, QTextCharFormat> m_formats;
    bool m_charAnalysis = true;
    bool m_spelling = false;
    bool m_checkRefs = false;
    bool m_checkCites = false;
    bool m_checkPackages = false;
    bool m_conceal = false;
    int m_revealed = -1;
    QHash<int, QString> m_reviewBlocks;   ///< block number -> what review marks it has
    // Per highlightBlock call
    Project *m_project = nullptr;
    QString m_dir;
};
