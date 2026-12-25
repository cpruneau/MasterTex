#pragma once

/**
 * @file LiveDoc.h
 * @brief One shared text file of a live session, as a Yrs (Yjs) document.
 *
 * Every copy of the file (each collaborator's MasterTex and the hub) has a LiveDoc. Local edits are
 * recorded with replace() and produce an update to send; updates from others are merged with
 * applyUpdate(), which reports the text changes to make in the editor. Concurrent edits merge the
 * same way in every copy (a CRDT), also after working offline.
 *
 * Positions and lengths count UTF-16 code units, like QString and QTextDocument. Undo and redo only
 * revert this copy's own edits, never a collaborator's.
 */

#include <QByteArray>
#include <QList>
#include <QString>

struct YDoc;
struct Branch;
struct YUndoManager;
struct YTextEvent;

/** @brief One copy of a shared text file. */
class LiveDoc {
public:
    /**
     * @brief Creates an empty text.
     *
     * @param clientId Identifies this copy; 0 for a random id. Each copy that edits needs its own.
     */
    explicit LiveDoc(quint64 clientId = 0);
    /** @brief Frees the Yrs document. */
    ~LiveDoc();
    /** @brief Not copyable. */
    LiveDoc(const LiveDoc &) = delete;
    /** @brief Not copyable. */
    LiveDoc &operator=(const LiveDoc &) = delete;

    /** @brief The id of this copy. */
    quint64 clientId() const { return m_clientId; }
    /** @brief The current text. */
    QString text() const;
    /** @brief Length of the text in UTF-16 units. */
    int length() const;

    /** @brief What this copy has seen, in the form diff() of another copy needs. */
    QByteArray stateVector() const;

    /**
     * @brief An update with everything another copy is missing.
     *
     * @param remoteStateVector State vector of the other copy; empty for the whole document.
     */
    QByteArray diff(const QByteArray &remoteStateVector = QByteArray()) const;   // empty: everything

    /**
     * @brief A change to the text, in the order to apply them (each position is counted in the text
     *        as left by the changes before it).
     */
    struct Change {
        int position = 0;
        int removed = 0;
        QString inserted;
    };

    /**
     * @brief Replaces a range by a local edit.
     *
     * @param position Start of the range.
     * @param removed Number of characters to remove.
     * @param inserted Text to insert.
     * @return The update to send to the others; empty if nothing changed.
     */
    QByteArray replace(int position, int removed, const QString &inserted);

    /**
     * @brief Makes the text equal to `text` with the smallest change.
     *
     * Returns the update (empty: no change).
     *
     * @param text New text.
     */
    QByteArray setText(const QString &text);

    /**
     * @brief Merges an update (or a diff) from another copy. *changes: what changed in the text.
     *
     * @param update Update from another copy.
     * @param[out] changes What changed in the text; may be null.
     * @return False if the update is not valid.
     */
    bool applyUpdate(const QByteArray &update, QList<Change> *changes = nullptr);

    /**
     * @brief Undoes this copy's last edit.
     *
     * @param[out] changes What changed in the text; may be null.
     * @param[out] update What to send to the others; may be null.
     * @return False if there is nothing to undo.
     */
    bool undo(QList<Change> *changes, QByteArray *update);

    /**
     * @brief Redoes this copy's last undone edit.
     *
     * @param[out] changes What changed in the text; may be null.
     * @param[out] update What to send to the others; may be null.
     * @return False if there is nothing to redo.
     */
    bool redo(QList<Change> *changes, QByteArray *update);
    /** @brief True if there is an edit to undo. */
    bool canUndo() const;
    /** @brief True if there is an edit to redo. */
    bool canRedo() const;
    /** @brief Makes the next edit start a new undo step. */
    void endUndoStep();   // the next edit starts a new undo step

private:
    /**
     * @brief Called by Yrs when the text changes; collects changes that are not local edits.
     *
     * @param[in,out] self The LiveDoc.
     * @param event The change.
     */
    static void observe(void *self, const YTextEvent *event);

    /**
     * @brief An update with what changed since a state.
     *
     * @param stateVectorBefore State vector taken before the change.
     */
    QByteArray changesSince(const QByteArray &stateVectorBefore) const;

    YDoc *m_doc = nullptr;
    Branch *m_text = nullptr;
    YUndoManager *m_undo = nullptr;
    quint64 m_clientId = 0;
    QList<Change> *m_collect = nullptr;   ///< where observe() writes changes
};
