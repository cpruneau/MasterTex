#pragma once
// Review: suggested changes and comments kept in the .tex file itself.
//
// File format. A suggestion is written where it happens as a LaTeX comment
// that ends its line, followed by the proposed text:
//
//     Albert was %From: playing, To: thinking, A: Pruneau, Time: 2026-12-16 19:05
//     thinking about physics.
//
// TeX drops the comment and its line break, so the PDF shows the proposed
// text ("Albert was thinking about physics."). MasterTex reads the marker and
// shows the change with Accept / Reject. A comment on a piece of text:
//
//     %Comment: is this right?, On: about physics, A: Pruneau, Time: 2026-12-16 19:07
//     about physics.
//
// Details of the syntax:
//  - Line breaks inside From/To/On/Comment are written as ⏎.
//  - Whitespace at the start of the new text stands just before the % (TeX
//    skips spaces at the start of a line, so they must not follow the break).
//  - A deletion right before a line break includes that line break (otherwise
//    the marker would leave an empty line, i.e. a new paragraph).
//
// Model keeps the markers of one document parsed, turns edits into
// suggestions while "Track Changes" is on, keeps markers valid when the text
// they describe is edited, and accepts / rejects changes. Accept and reject
// are ordinary edits, so Undo and Redo work on them.

#include <QColor>
#include <QDateTime>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <functional>

class QPlainTextEdit;
class QTextDocument;

namespace Review {

// The name written into new changes and comments: Preferences > Review >
// Author, else Git's user.name, else the login name.
QString author();
// Color of an author, from the palette chosen in Preferences > Review. The
// first author seen gets the first color, the next one the second, and so on.
QColor color(const QString &author);
QStringList paletteNames();
QList<QColor> palette(const QString &name);
void forgetColors();

struct Item {
    enum Kind { Change, Comment };
    Kind kind = Change;
    int ls = 0;   // start: whitespace of the new text that stands before the %
    int ms = 0;   // the % of the marker
    int rs = 0;   // after the marker's line break: start of the new / commented text
    int re = 0;   // end of that text
    QString from, to;   // change: old and new text (to includes the whitespace before the %)
    QString note;       // comment: its text (the commented text is "to")
    QString author;
    QDateTime time;
    bool valid = true;  // the text after the marker is what the marker says
    bool isDeletion() const { return kind == Change && to.isEmpty(); }
};

// Every marker in the text, in order.
QList<Item> parse(const QString &text);
// The text that stands for a change: whitespace, marker line, new text.
QString changeText(const QString &from, const QString &to, const QString &author, const QDateTime &time);
QString commentText(const QString &note, const QString &on, const QString &author, const QDateTime &time);

class Model : public QObject {
    Q_OBJECT
public:
    static Model *of(QTextDocument *doc);       // creates it
    static Model *find(const QTextDocument *doc);

    QTextDocument *document() const { return m_doc; }
    const QList<Item> &items() const { return m_items; }
    int count(Item::Kind kind) const;

    // The item at a position (its new / commented text, the marker or the whitespace before it), or -1.
    int indexAt(int pos) const;
    int next(int pos) const;       // first item starting after pos
    int previous(int pos) const;   // last item ending before pos
    // True if pos is inside a marker (between the % and the end of its line).
    bool insideMarker(int pos, int *markerStart = nullptr, int *bodyStart = nullptr) const;

    // Track Changes: edits become suggestions.
    bool tracking() const { return m_tracking; }
    void setTracking(bool on);

    void accept(int index);
    void reject(int index);
    void acceptAll();
    void rejectAll();
    // A comment on [start, end); false if that text can't carry one (comment line, marker, empty).
    bool addComment(int start, int end, const QString &note, QString *why = nullptr);
    void removeComment(int index) { accept(index); }

    // Editors showing this document (their cursors are kept in place).
    void addEditor(QPlainTextEdit *editor);

    // Applies the pending marker fix now (the editor calls this after each key).
    void flush() { applyFix(); }

    // Runs fn (undo, redo …) without its edits being tracked.
    static void withoutTracking(QTextDocument *doc, const std::function<void()> &fn);

signals:
    void changed();                 // items were added, removed or moved
    void trackingChanged(bool on);
    void message(const QString &text);

private:
    explicit Model(QTextDocument *doc);
    void resync();
    void reparse();
    void onContentsChange(int pos, int removed, int added);
    struct Fix {
        bool needed = false;
        int start = 0, end = 0;   // range of the document after the edit
        QString text;             // what replaces it
        int caret = -1;           // where the cursor goes (in the document), -1: leave it
    };
    Fix computeFix(const QString &old, const QList<Item> &items, int p, const QString &removed,
                   const QString &added) const;
    Fix tracked(const QString &old, const QList<Item> &items, int p, const QString &removed, const QString &added) const;
    Fix maintained(const QString &old, const QList<Item> &items, int p, const QString &removed,
                   const QString &added) const;
    void applyFix();
    void editInternally(const std::function<void()> &fn);

    QTextDocument *m_doc;
    QString m_shadow;           // the text before the latest edit
    QList<Item> m_items;
    bool m_tracking = false;
    Fix m_pending;
    QString m_pendingExpect;    // the text the pending range must still hold
    bool m_fixScheduled = false;
    QList<QPointer<QPlainTextEdit>> m_editors;
};

} // namespace Review
