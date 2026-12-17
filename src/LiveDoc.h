#pragma once
// LiveDoc: one shared text file of a live session, as a Yrs (Yjs) document.
//
// Every copy of the file (each collaborator's MasterTex and the hub) has a
// LiveDoc. Local edits are recorded with replace() and produce an update to
// send; updates from others are merged with applyUpdate(), which reports the
// text changes to make in the editor. Concurrent edits merge the same way in
// every copy (a CRDT), also after working offline.
//
// Positions and lengths count UTF-16 code units, like QString and QTextDocument.
// Undo and redo only revert this copy's own edits, never a collaborator's.

#include <QByteArray>
#include <QList>
#include <QString>

struct YDoc;
struct Branch;
struct YUndoManager;
struct YTextEvent;

class LiveDoc {
public:
    // clientId 0: a random one. Each copy that edits needs its own.
    explicit LiveDoc(quint64 clientId = 0);
    ~LiveDoc();
    LiveDoc(const LiveDoc &) = delete;
    LiveDoc &operator=(const LiveDoc &) = delete;

    quint64 clientId() const { return m_clientId; }
    QString text() const;
    int length() const;

    // What this copy has seen, and what another copy with that state vector is missing.
    QByteArray stateVector() const;
    QByteArray diff(const QByteArray &remoteStateVector = QByteArray()) const;   // empty: everything

    // A change to the text, in the order to apply them (each position is
    // counted in the text as left by the changes before it).
    struct Change {
        int position = 0;
        int removed = 0;
        QString inserted;
    };

    // Local edit: replace [position, position + removed) with inserted. Returns the update to send.
    QByteArray replace(int position, int removed, const QString &inserted);
    // Makes the text equal to `text` with the smallest change. Returns the update (empty: no change).
    QByteArray setText(const QString &text);

    // Merges an update (or a diff) from another copy. *changes: what changed in the text.
    bool applyUpdate(const QByteArray &update, QList<Change> *changes = nullptr);

    // Undo / redo of this copy's own edits. *update: what to send to the others.
    bool undo(QList<Change> *changes, QByteArray *update);
    bool redo(QList<Change> *changes, QByteArray *update);
    bool canUndo() const;
    bool canRedo() const;
    void endUndoStep();   // the next edit starts a new undo step

private:
    static void observe(void *self, const YTextEvent *event);
    QByteArray changesSince(const QByteArray &stateVectorBefore) const;

    YDoc *m_doc = nullptr;
    Branch *m_text = nullptr;
    YUndoManager *m_undo = nullptr;
    quint64 m_clientId = 0;
    QList<Change> *m_collect = nullptr;   // where observe() writes changes
};
