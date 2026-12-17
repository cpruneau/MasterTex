#pragma once
// LiveSession: this MasterTex's side of a live collaboration session.
//
// Joining a hub mirrors the shared project into a local folder: text files are
// kept as LiveDocs (Yrs) and written to disk, figures are copied. A file open
// in an editor is bound to its LiveDoc: local edits go to the hub as they are
// typed, edits of others appear in the editor (the cursor stays in place), and
// the file is saved automatically a moment later. Undo and redo in a live file
// only revert your own edits.
//
// The Yrs state of every file is kept in <folder>/.mastertex-live/client, so
// work done while disconnected (or with MasterTex closed) merges with the
// others' when the session is joined again. The connection is retried
// automatically when it drops.
//
// "Host Live Session" starts a LiveHub inside MasterTex for the open project
// and joins it; others join this computer's address.

#include "LiveDoc.h"
#include "LiveHub.h"

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <memory>

class QTcpSocket;
class QTextDocument;

class LiveSession : public QObject {
    Q_OBJECT
public:
    static LiveSession *instance();

    enum class State { Off, Connecting, Online, Reconnecting };
    struct JoinOptions {
        QString host;
        quint16 port = Live::kDefaultPort;
        QString name;              // shown to the others
        QString folder;            // where the project is mirrored
        bool folderIsProject = false;   // false: a subfolder named after the project is used
    };

    void join(const JoinOptions &options);
    // Starts a hub for a project folder in this MasterTex and joins it.
    bool host(const LiveHub::Options &hub, const QString &name, QString *error);
    void leave();

    State state() const { return m_state; }
    bool isActive() const { return m_state != State::Off; }
    bool isHosting() const { return m_hub != nullptr; }
    LiveHub *hub() const { return m_hub.get(); }
    QStringList peers() const { return m_peers; }
    QString folder() const { return m_root; }
    QString masterFile() const;    // absolute, once known
    QString address() const;       // host:port
    QString projectName() const { return m_projectName; }

    // Is this document one of the session's files?
    bool isLive(const QTextDocument *doc) const;
    // Undo / redo of the user's own edits in a live document. False: not live (use normal undo).
    // *caret: where the change happened.
    bool undo(QTextDocument *doc, int *caret);
    bool redo(QTextDocument *doc, int *caret);

    // Saves state and files now (on quit).
    void flush();

signals:
    void stateChanged();
    void peersChanged(const QStringList &names);
    // The first complete sync after joining: the project can be opened.
    void ready(const QString &masterFile);
    void message(const QString &text, bool error);

private:
    explicit LiveSession(QObject *parent = nullptr);
    struct File {
        std::shared_ptr<LiveDoc> doc;
        QString shadow;                    // text of the bound document as last seen
        QPointer<QTextDocument> bound;
        QMetaObject::Connection conn;
        bool synced = false;               // has caught up with the hub once
        bool hadCache = false;             // state loaded from the local cache
    };
    void connectSocket();
    void setState(State s);
    void onData();
    void handle(const QByteArray &frame);
    void send(const QByteArray &frame);
    void onWelcome(const QString &project, const QString &master, const QList<Live::FileEntry> &files);
    void bind(QTextDocument *doc, const QString &path);
    void bindOpenDocuments();
    void unbind(File &f);
    void onLocalChange(const QString &rel, int pos, int removed, int added);
    void applyChanges(File &f, const QString &rel, const QList<LiveDoc::Change> &changes);
    void adopt(File &f, const QString &rel);
    void scheduleWrite(const QString &rel);
    void writeOut();
    void writeCache();
    QString absolute(const QString &rel) const;
    QString relative(const QString &abs) const;
    QString cachePath(const QString &rel) const;
    void checkReady();
    bool live(const QTextDocument *doc, QString *rel) const;

    JoinOptions m_opt;
    std::unique_ptr<LiveHub> m_hub;
    QTcpSocket *m_socket = nullptr;
    QByteArray m_buffer;
    State m_state = State::Off;
    QString m_root;
    QString m_projectName;
    QString m_master;
    QStringList m_peers;
    QHash<QString, File> m_files;        // relative path -> file
    QSet<QString> m_pending;             // initial syncs / downloads not yet answered
    bool m_readySent = false;
    bool m_leaving = false;
    QSet<QString> m_toWrite;             // files to write to disk / save
    QSet<QString> m_toCache;
    QTimer m_writeTimer;
    QTimer m_cacheTimer;
    QTimer m_retryTimer;
    quint64 m_clientId = 0;
};
