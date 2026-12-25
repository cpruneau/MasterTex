#pragma once

/**
 * @file Review.h
 * @brief Suggested changes and comments kept in the .tex file itself.
 *
 * File format. A suggestion is written where it happens as a LaTeX comment that ends its line,
 * followed by the proposed text:
 *
 * @verbatim
 *     Albert was %From: playing, To: thinking, A: Pruneau, Time: 2026-12-16 19:05
 *     thinking about physics.
 * @endverbatim
 *
 * TeX drops the comment and its line break, so the PDF shows the proposed text ("Albert was
 * thinking about physics."). MasterTex reads the marker and shows the change with Accept / Reject.
 * A comment on a piece of text:
 *
 * @verbatim
 *     %Comment: is this right?, On: about physics, A: Pruneau, Time: 2026-12-16 19:07
 *     about physics.
 * @endverbatim
 *
 * Details of the syntax:
 *
 * - Line breaks inside From/To/On/Comment are written as ⏎.
 * - Whitespace at the start of the new text stands just before the \% (TeX skips spaces at the
 *   start of a line, so they must not follow the break).
 * - A deletion right before a line break includes that line break (otherwise the marker would leave
 *   an empty line, i.e. a new paragraph).
 *
 * Model keeps the markers of one document parsed, turns edits into suggestions while "Track
 * Changes" is on, keeps markers valid when the text they describe is edited, and accepts / rejects
 * changes. Accept and reject are ordinary edits, so Undo and Redo work on them.
 */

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

/** @brief Reading, writing and maintaining the review markers of a document. */
namespace Review {

/**
 * @brief The name written into new changes and comments: Preferences > Review > Author, else Git's
 *        user.name, else the login name.
 */
QString author();

/**
 * @brief Color of an author, from the palette chosen in Preferences > Review.
 *
 * The first author seen gets the first color, the next one the second, and so on.
 *
 * @param author Name of the author.
 */
QColor color(const QString &author);
/** @brief Names of the color palettes for authors. */
QStringList paletteNames();

/**
 * @brief Colors of a palette.
 *
 * @param name Name from paletteNames(); an unknown name gives "Bright".
 */
QList<QColor> palette(const QString &name);
/** @brief Forgets which author has which color. */
void forgetColors();

/**
 * @brief One review marker: a suggested change or a comment. Positions count characters of the
 *        document.
 */
struct Item {
    /** @brief The two kinds of marker. */
    enum Kind { Change, Comment };
    Kind kind = Change;
    int ls = 0;   ///< start: whitespace of the new text that stands before the \%
    int ms = 0;   ///< the \% of the marker
    int rs = 0;   ///< after the marker's line break: start of the new / commented text
    int re = 0;   ///< end of that text
    QString from, to;   ///< change: old and new text (to includes the whitespace before the \%)
    QString note;       ///< comment: its text (the commented text is "to")
    QString author;
    QDateTime time;
    bool valid = true;  ///< the text after the marker is what the marker says
    /** @brief True if the change only removes text. */
    bool isDeletion() const { return kind == Change && to.isEmpty(); }
};

/**
 * @brief Every marker in the text, in order.
 *
 * @param text Text of a document.
 */
QList<Item> parse(const QString &text);

/**
 * @brief The text that stands for a change: whitespace, marker line, new text.
 *
 * @param from Old text.
 * @param to New text.
 * @param author Name of the author.
 * @param time Time of the change.
 */
QString changeText(const QString &from, const QString &to, const QString &author, const QDateTime &time);

/**
 * @brief The text that stands for a comment: whitespace, marker line, commented text.
 *
 * @param note The comment.
 * @param on Text it is about.
 * @param author Name of the author.
 * @param time Time of the comment.
 */
QString commentText(const QString &note, const QString &on, const QString &author, const QDateTime &time);

/** @brief The review markers of one document, kept up to date while it is edited. */
class Model : public QObject {
    Q_OBJECT
public:
    /**
     * @brief The model of a document, created on first use.
     *
     * @param doc Document.
     */
    static Model *of(QTextDocument *doc);       // creates it

    /**
     * @brief The model of a document, or nullptr if there is none yet.
     *
     * @param doc Document; may be null.
     */
    static Model *find(const QTextDocument *doc);

    /** @brief The document. */
    QTextDocument *document() const { return m_doc; }
    /** @brief Every marker, in the order of the text. */
    const QList<Item> &items() const { return m_items; }

    /**
     * @brief Number of changes or of comments.
     *
     * @param kind What to count.
     */
    int count(Item::Kind kind) const;

    /**
     * @brief The item at a position (its new / commented text, the marker or the whitespace before
     *        it), or -1.
     *
     * @param pos Document position.
     */
    int indexAt(int pos) const;

    /**
     * @brief Index of the first item starting after a position, or -1.
     *
     * @param pos Document position.
     */
    int next(int pos) const;       // first item starting after pos

    /**
     * @brief Index of the last item starting before a position and not containing it, or -1.
     *
     * @param pos Document position.
     */
    int previous(int pos) const;   // last item ending before pos

    /**
     * @brief True if pos is inside a marker (between the \% and the end of its line).
     *
     * @param pos Document position.
     * @param[out] markerStart Position of the marker; may be null.
     * @param[out] bodyStart Position after its line break; may be null.
     */
    bool insideMarker(int pos, int *markerStart = nullptr, int *bodyStart = nullptr) const;

    // Track Changes: edits become suggestions.
    /** @brief True if edits become suggestions (Track Changes). */
    bool tracking() const { return m_tracking; }

    /**
     * @brief Switches Track Changes for this document.
     *
     * @param on True to switch it on.
     */
    void setTracking(bool on);

    /**
     * @brief Keeps the new text of a change, or removes a comment, by deleting its marker.
     *
     * @param index Index of the item.
     */
    void accept(int index);

    /**
     * @brief Restores the old text of a change; for a comment or a broken marker, only the marker
     *        goes.
     *
     * @param index Index of the item.
     */
    void reject(int index);
    /** @brief Accepts every change as one undo step; comments stay. */
    void acceptAll();
    /** @brief Rejects every change as one undo step; comments stay. */
    void rejectAll();

    /**
     * @brief Attaches a comment to a piece of text.
     *
     * @param start Start position.
     * @param end End position.
     * @param note The comment.
     * @param[out] why Reason of a refusal; may be null.
     * @return False if that text cannot carry one (comment line, marker, empty).
     */
    bool addComment(int start, int end, const QString &note, QString *why = nullptr);

    /**
     * @brief Removes a comment.
     *
     * @param index Index of the item.
     */
    void removeComment(int index) { accept(index); }

    /**
     * @brief Registers an editor that shows the document, so that its cursor is kept in place.
     *
     * @param editor Editor.
     */
    void addEditor(QPlainTextEdit *editor);

    /** @brief Applies the pending marker fix now (the editor calls this after each key). */
    void flush() { applyFix(); }

    /**
     * @brief Runs a function (undo, redo …) without its edits being tracked.
     *
     * @param doc Document it edits.
     * @param fn Function to run.
     */
    static void withoutTracking(QTextDocument *doc, const std::function<void()> &fn);

signals:
    /** @brief Items were added, removed or moved. */
    void changed();                 // items were added, removed or moved

    /**
     * @brief Track Changes was switched.
     *
     * @param on New state.
     */
    void trackingChanged(bool on);

    /**
     * @brief Something to report in the status bar.
     *
     * @param text Message.
     */
    void message(const QString &text);

private:
    /**
     * @brief Attaches a model to a document; Track Changes starts as set in the Preferences.
     *
     * @param doc Document.
     */
    explicit Model(QTextDocument *doc);
    /** @brief Reads the document again from scratch. */
    void resync();
    /** @brief Parses the known text again and emits changed(). */
    void reparse();

    /**
     * @brief Works out what an edit means for the markers and schedules the correction.
     *
     * @param pos Position of the edit.
     * @param removed Characters removed.
     * @param added Characters added.
     */
    void onContentsChange(int pos, int removed, int added);
    /** @brief A correction of the document after an edit. */
    struct Fix {
        bool needed = false;
        int start = 0, end = 0;   ///< range of the document after the edit
        QString text;             ///< what replaces it
        int caret = -1;           ///< where the cursor goes (in the document), -1: leave it
    };

    /**
     * @brief Chooses between tracked() and maintained() for an edit.
     *
     * @param old Text before the edit.
     * @param items Items before the edit.
     * @param p Position of the edit.
     * @param removed Text removed.
     * @param added Text added.
     */
    Fix computeFix(const QString &old, const QList<Item> &items, int p, const QString &removed,
                   const QString &added) const;

    /**
     * @brief Track Changes: turns the edit, merged with the changes it touches, into one
     *        suggestion.
     *
     * @param old Text before the edit.
     * @param items Items before the edit.
     * @param p Position of the edit.
     * @param removed Text removed.
     * @param added Text added.
     */
    Fix tracked(const QString &old, const QList<Item> &items, int p, const QString &removed, const QString &added) const;

    /**
     * @brief Edits applied directly: makes the markers follow the text they describe.
     *
     * @param old Text before the edit.
     * @param items Items before the edit.
     * @param p Position of the edit.
     * @param removed Text removed.
     * @param added Text added.
     */
    Fix maintained(const QString &old, const QList<Item> &items, int p, const QString &removed,
                   const QString &added) const;
    /** @brief Makes the scheduled correction, unless the text has changed since. */
    void applyFix();

    /**
     * @brief Runs a function whose edits are the model's own.
     *
     * @param fn Function to run.
     */
    void editInternally(const std::function<void()> &fn);

    QTextDocument *m_doc;
    QString m_shadow;           ///< the text before the latest edit
    QList<Item> m_items;
    bool m_tracking = false;
    Fix m_pending;
    QString m_pendingExpect;    ///< the text the pending range must still hold
    bool m_fixScheduled = false;
    QList<QPointer<QPlainTextEdit>> m_editors;
};

} // namespace Review
