#pragma once

/**
 * @file LiveSession.h
 * @brief This MasterTex's side of a live collaboration session.
 *
 * Joining a hub mirrors the shared project into a local folder: text files are kept as LiveDocs
 * (Yrs) and written to disk, figures are copied. A file open in an editor is bound to its LiveDoc:
 * local edits go to the hub as they are typed, edits of others appear in the editor (the cursor
 * stays in place), and the file is saved automatically a moment later. Undo and redo in a live file
 * only revert your own edits.
 *
 * The Yrs state of every file is kept in \<folder>/.mastertex-live/client, so work done while
 * disconnected (or with MasterTex closed) merges with the others' when the session is joined again.
 * The connection is retried automatically when it drops.
 *
 * "Host Live Session" starts a LiveHub inside MasterTex for the open project and joins it; others
 * join this computer's address.
 */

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

/** @brief The client side of a live session; there is at most one per application. */
class LiveSession : public QObject {
    Q_OBJECT
public:
    /** @brief The application's session. */
    static LiveSession *instance();

    /** @brief State of the connection. */
    enum class State { Off, Connecting, Online, Reconnecting };
    /** @brief Settings of join(). */
    struct JoinOptions {
        QString host;
        quint16 port = Live::kDefaultPort;
        QString name;              ///< shown to the others
        QString folder;            ///< where the project is mirrored
        bool folderIsProject = false;   ///< false: a subfolder named after the project is used
    };

    /**
     * @brief Connects to a hub and mirrors its project; ready() follows.
     *
     * @param options Hub, name and folder.
     */
    void join(const JoinOptions &options);

    /**
     * @brief Starts a hub for a project folder in this MasterTex and joins it.
     *
     * @param hub Settings of the hub.
     * @param name Name shown to the others.
     * @param[out] error Reason of a failure.
     * @return False if the hub could not start.
     */
    bool host(const LiveHub::Options &hub, const QString &name, QString *error);
    /** @brief Saves, disconnects and stops the hub if this MasterTex hosts it. */
    void leave();

    /** @brief State of the connection. */
    State state() const { return m_state; }
    /** @brief True unless the session is off. */
    bool isActive() const { return m_state != State::Off; }
    /** @brief True if the hub runs in this MasterTex. */
    bool isHosting() const { return m_hub != nullptr; }
    /** @brief The hub running here, or nullptr. */
    LiveHub *hub() const { return m_hub.get(); }
    /** @brief Names of the collaborators connected. */
    QStringList peers() const { return m_peers; }
    /** @brief Folder where the project is mirrored. */
    QString folder() const { return m_root; }
    /** @brief Absolute path of the master file, once known. */
    QString masterFile() const;    // absolute, once known
    /** @brief Address of the hub as host:port. */
    QString address() const;       // host:port
    /** @brief Name of the shared project. */
    QString projectName() const { return m_projectName; }

    /**
     * @brief Is this document one of the session's files?
     *
     * @param doc Document.
     */
    bool isLive(const QTextDocument *doc) const;

    /**
     * @brief Undoes the user's own last edit in a live document.
     *
     * @param doc Document.
     * @param[out] caret Where the change happened; unchanged if there was none.
     * @return False if the document is not live, so normal undo applies.
     */
    bool undo(QTextDocument *doc, int *caret);

    /**
     * @brief Redoes the user's own last undone edit in a live document.
     *
     * @param doc Document.
     * @param[out] caret Where the change happened; unchanged if there was none.
     * @return False if the document is not live.
     */
    bool redo(QTextDocument *doc, int *caret);

    /** @brief Saves state and files now, for instance before quitting. */
    void flush();

signals:
    /** @brief The state of the connection changed. */
    void stateChanged();

    /**
     * @brief Somebody joined or left.
     *
     * @param names Names of those connected.
     */
    void peersChanged(const QStringList &names);

    /**
     * @brief The first complete sync after joining: the project can be opened.
     *
     * @param masterFile Absolute path of the master file.
     */
    void ready(const QString &masterFile);

    /**
     * @brief Something to tell the user.
     *
     * @param text Message.
     * @param error True if something failed.
     */
    void message(const QString &text, bool error);

private:
    /**
     * @brief Creates the session, switched off.
     *
     * @param parent Parent object.
     */
    explicit LiveSession(QObject *parent = nullptr);
    /** @brief A shared text file on this side. */
    struct File {
        std::shared_ptr<LiveDoc> doc;
        QString shadow;                    ///< text of the bound document as last seen
        QPointer<QTextDocument> bound;
        QMetaObject::Connection conn;
        bool synced = false;               ///< has caught up with the hub once
        bool hadCache = false;             ///< state loaded from the local cache
    };
    /** @brief Connects, or connects again, to the hub. */
    void connectSocket();

    /**
     * @brief Changes the state and emits stateChanged().
     *
     * @param s New state.
     */
    void setState(State s);
    /** @brief Reads what the hub sent and handles the complete messages. */
    void onData();

    /**
     * @brief Handles one message.
     *
     * @param frame The message.
     */
    void handle(const QByteArray &frame);

    /**
     * @brief Sends a message if connected.
     *
     * @param frame Message.
     */
    void send(const QByteArray &frame);

    /**
     * @brief Starts synchronising the files the hub announces.
     *
     * @param project Name of the project.
     * @param master Master file, relative to the project folder.
     * @param files The shared files.
     */
    void onWelcome(const QString &project, const QString &master, const QList<Live::FileEntry> &files);

    /**
     * @brief Connects an open document to its shared text.
     *
     * @param doc Document.
     * @param path Path relative to the project folder.
     */
    void bind(QTextDocument *doc, const QString &path);
    /** @brief Connects every open document that belongs to the session. */
    void bindOpenDocuments();

    /**
     * @brief Disconnects a document and gives it back its normal undo.
     *
     * @param[in,out] f Shared file.
     */
    void unbind(File &f);

    /**
     * @brief Turns an edit in the editor into an update for the hub.
     *
     * @param rel Path relative to the project folder.
     * @param pos Position of the edit.
     * @param removed Characters removed.
     * @param added Characters added.
     */
    void onLocalChange(const QString &rel, int pos, int removed, int added);

    /**
     * @brief Shows changes from the session in the editor and schedules a save.
     *
     * @param[in,out] f Shared file.
     * @param rel Path relative to the project folder.
     * @param changes Changes in the order to apply them.
     */
    void applyChanges(File &f, const QString &rel, const QList<LiveDoc::Change> &changes);

    /**
     * @brief Makes the hub's text the text of the file, on the first sync without a local state.
     *
     * @param[in,out] f Shared file.
     * @param rel Path relative to the project folder.
     */
    void adopt(File &f, const QString &rel);

    /**
     * @brief Schedules the saving of a file.
     *
     * @param rel Path relative to the project folder.
     */
    void scheduleWrite(const QString &rel);
    /** @brief Writes the changed files to disk. */
    void writeOut();
    /** @brief Saves the Yrs state of the changed files. */
    void writeCache();

    /**
     * @brief Absolute path of a shared file.
     *
     * @param rel Path relative to the project folder.
     */
    QString absolute(const QString &rel) const;

    /**
     * @brief Path relative to the project folder, or an empty string if the file is outside it.
     *
     * @param abs Absolute path.
     */
    QString relative(const QString &abs) const;

    /**
     * @brief File that holds the saved Yrs state of a shared file.
     *
     * @param rel Path relative to the project folder.
     */
    QString cachePath(const QString &rel) const;
    /** @brief Emits ready() once every file has been received. */
    void checkReady();

    /**
     * @brief Finds the shared file a document is bound to.
     *
     * @param doc Document; may be null.
     * @param[out] rel Path relative to the project folder; may be null.
     * @return False if it is not bound.
     */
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
    QHash<QString, File> m_files;        ///< relative path -> file
    QSet<QString> m_pending;             ///< initial syncs / downloads not yet answered
    bool m_readySent = false;
    bool m_leaving = false;
    QSet<QString> m_toWrite;             ///< files to write to disk / save
    QSet<QString> m_toCache;
    QTimer m_writeTimer;
    QTimer m_cacheTimer;
    QTimer m_retryTimer;
    quint64 m_clientId = 0;
};
