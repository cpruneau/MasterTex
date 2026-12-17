#pragma once
// Checks behind the inline marks of Preferences > Editor > Inline checking
// that need more than one line of text (LatexHighlighter does the rest):
//
//  - PackageCheck: is the package of \usepackage{…} installed? Asks
//    `kpsewhich name.sty` once per package, in the background.
//  - SyntaxCheck: per document, after each pause in typing: \begin/\end that
//    don't match, unclosed or extra braces, \[ without \].

#include <QHash>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTextCursor>
#include <QTimer>

class QProcess;
class QTextBlock;
class QTextDocument;

class PackageCheck : public QObject {
    Q_OBJECT
public:
    enum Status { Unknown, Installed, Missing };
    static PackageCheck *instance();
    // Unknown starts a lookup; updated() follows when the answer is in.
    Status status(const QString &package, const QString &dir);

signals:
    void updated();

private:
    using QObject::QObject;
    void next();
    QHash<QString, Status> m_status;   // "dir|package"
    QStringList m_queue;
    QProcess *m_proc = nullptr;
    QTimer m_notify;
    bool m_noKpsewhich = false;
};

class SyntaxCheck : public QObject {
    Q_OBJECT
public:
    static SyntaxCheck *of(QTextDocument *doc);

    struct Problem {
        QTextCursor at;    // start; moves with the text
        int length = 1;
        QString message;
    };
    // Problems that start in this block: (position in block, length, message).
    struct Mark { int start; int length; QString message; };
    QList<Mark> marksIn(const QTextBlock &block) const;

    void recompute();

signals:
    // Blocks whose marks changed; the highlighter re-highlights them.
    void blocksChanged(const QSet<int> &blockNumbers);

private:
    explicit SyntaxCheck(QTextDocument *doc);
    QTextDocument *m_doc;
    QList<Problem> m_problems;
    QTimer m_timer;
};
