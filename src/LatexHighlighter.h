#pragma once
#include <QHash>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>

// LaTeX syntax highlighting. Colors and font styles come from the Syntax
// Highlighting tab of the Preferences (one set per color scheme).
// Display math, math environments, verbatim and picture environments may
// span lines; the block state remembers which one is open.
class LatexHighlighter : public QSyntaxHighlighter {
    Q_OBJECT
public:
    explicit LatexHighlighter(QTextDocument *doc);

    // Re-reads the colors from the preferences and highlights the document again.
    void reloadFormats();
    // Updates every highlighter of the application.
    static void reloadAll();

protected:
    void highlightBlock(const QString &text) override;

private:
    QTextCharFormat fmt(const char *role) const { return m_formats.value(role); }
    void normalSpan(const QString &text, int start, int end);
    void mathSpan(const QString &text, int start, int end);
    void pictureSpan(const QString &text, int start, int end);
    void markCharacters(const QString &text);

    QHash<QString, QTextCharFormat> m_formats;
    bool m_charAnalysis = true;
};
