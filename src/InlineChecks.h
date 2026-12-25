#pragma once

/**
 * @file InlineChecks.h
 * @brief Checks behind the inline marks of the editor that need more than one line of text.
 *
 * LatexHighlighter does the other checks. They are switched in Preferences > Editor > Inline
 * checking.
 *
 * - PackageCheck: is the package of \\usepackage{…} installed? Asks `kpsewhich name.sty` once per
 *   package, in the background.
 * - SyntaxCheck: per document, after each pause in typing: \\begin/\\end that don't match, unclosed
 *   or extra braces, \\[ without \\].
 */

#include <QHash>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTextCursor>
#include <QTimer>

class QProcess;
class QTextBlock;
class QTextDocument;

/** @brief Tells whether LaTeX packages are installed, by asking `kpsewhich` in the background. */
class PackageCheck : public QObject {
    Q_OBJECT
public:
    /** @brief What is known about a package. */
    enum Status { Unknown, Installed, Missing };
    /** @brief The application's package checker. */
    static PackageCheck *instance();

    /**
     * @brief Unknown starts a lookup; updated() follows when the answer is in.
     *
     * @param package Package name.
     * @param dir Folder of the document; a .sty file there counts as installed.
     * @return The status known now. Without kpsewhich every package counts as installed.
     */
    Status status(const QString &package, const QString &dir);

signals:
    /** @brief Lookups have finished; ask status() again. */
    void updated();

private:
    using QObject::QObject;
    /** @brief Starts the next lookup of the queue. */
    void next();
    QHash<QString, Status> m_status;   ///< "dir|package"
    QStringList m_queue;
    QProcess *m_proc = nullptr;
    QTimer m_notify;
    bool m_noKpsewhich = false;
};

/**
 * @brief Finds unbalanced environments, braces and displays in one document, after each pause in
 *        typing.
 */
class SyntaxCheck : public QObject {
    Q_OBJECT
public:
    /**
     * @brief The checker of a document, created on first use.
     *
     * @param doc Document.
     */
    static SyntaxCheck *of(QTextDocument *doc);

    /** @brief A syntax problem in the document. */
    struct Problem {
        QTextCursor at;    ///< start; moves with the text
        int length = 1;
        QString message;
    };
    /** @brief A problem within one line. */
    struct Mark { int start; int length; QString message; };

    /**
     * @brief Problems that start in a line; empty when the check is off.
     *
     * @param block Line.
     */
    QList<Mark> marksIn(const QTextBlock &block) const;

    /** @brief Checks the whole document now. */
    void recompute();

signals:
    /**
     * @brief Blocks whose marks changed; the highlighter re-highlights them.
     *
     * @param blockNumbers Zero-based line numbers.
     */
    void blocksChanged(const QSet<int> &blockNumbers);

private:
    /**
     * @brief Attaches a checker to a document and checks it.
     *
     * @param doc Document.
     */
    explicit SyntaxCheck(QTextDocument *doc);
    QTextDocument *m_doc;
    QList<Problem> m_problems;
    QTimer m_timer;
};
