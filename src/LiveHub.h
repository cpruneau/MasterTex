#pragma once

/**
 * @file LiveHub.h
 * @brief Holds one shared project and connects its collaborators.
 *
 * Every text file of the project is a LiveDoc; figures are kept as bytes. Clients connect over TCP
 * (LiveProtocol), catch up with Sync1/Sync2, and the hub relays each edit to everyone else. The
 * hub's state is saved in its data folder, so it survives restarts, and edits made while a client
 * was away merge when it returns.
 *
 * It runs inside MasterTex (Collaborate > Host Live Session) or on a server as the `mastertex-hub`
 * program, which also writes the files back to the project folder so the server always has a plain
 * copy (for Git, backups).
 */

#include "LiveProtocol.h"

#include <QHash>
#include <QHostAddress>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <memory>

class LiveDoc;
class QTcpServer;
class QTcpSocket;

/** @brief The server of a live session. */
class LiveHub : public QObject {
    Q_OBJECT
public:
    /** @brief Settings of start(). */
    struct Options {
        QString projectDir;               // the shared files
        QString masterFile;               // relative path; found automatically if empty
        QString dataDir;                  // hub state; default <project>/.mastertex-live/hub
        QHostAddress address = QHostAddress::Any;
        quint16 port = Live::kDefaultPort;
        bool writeFiles = false;          ///< write merged text back into projectDir
    };

    /**
     * @brief Creates a hub that is not running.
     *
     * @param parent Parent object.
     */
    explicit LiveHub(QObject *parent = nullptr);
    /** @brief Stops the hub, saving its state. */
    ~LiveHub() override;

    /**
     * @brief Loads the project and accepts connections.
     *
     * @param options Project, address and port.
     * @param[out] error Reason of a failure.
     * @return False on failure.
     */
    bool start(const Options &options, QString *error);
    /** @brief Saves the state and closes every connection. */
    void stop();
    /** @brief True if the hub accepts connections. */
    bool isRunning() const;
    /** @brief The TCP port in use, or 0. */
    quint16 port() const;
    /** @brief Name of the shared project, which is the name of its folder. */
    QString projectName() const;
    /** @brief Master file, relative to the project folder. */
    QString masterFile() const { return m_master; }
    /** @brief Names of the collaborators connected now. */
    QStringList peerNames() const;
    /** @brief Addresses others can use to reach this hub (for the "Host" dialog). */
    static QStringList localAddresses();

    /**
     * @brief The current text of a shared file, for tests and the server log.
     *
     * @param path Path relative to the project folder.
     */
    QString text(const QString &path) const;
    /** @brief Saves changes at once instead of after a pause. */
    void saveNow();

signals:
    /**
     * @brief Somebody joined or left.
     *
     * @param names Names of those connected.
     */
    void peersChanged(const QStringList &names);

    /**
     * @brief A line for the server log.
     *
     * @param line Text.
     */
    void log(const QString &line);

private:
    /** @brief A connected collaborator. */
    struct Client {
        QTcpSocket *socket = nullptr;
        QByteArray buffer;
        QString name;
        quint64 id = 0;
        bool greeted = false;
    };

    /**
     * @brief Loads the shared files.
     *
     * Saved states are loaded first; then changes made on disk while the hub was not running are
     * taken in.
     */
    void scanProject();
    /** @brief Accepts new connections. */
    void onConnection();

    /**
     * @brief Reads what a client sent and handles the complete messages.
     *
     * @param s Socket of the client.
     */
    void onData(QTcpSocket *s);

    /**
     * @brief Handles one message.
     *
     * @param c Client that sent it.
     * @param frame The message.
     */
    void handle(Client &c, const QByteArray &frame);

    /**
     * @brief Sends a message to one client.
     *
     * @param c Client.
     * @param frame Message.
     */
    void send(Client &c, const QByteArray &frame);

    /**
     * @brief Sends a message to every client that has introduced itself.
     *
     * @param frame Message.
     * @param except Client to leave out; may be null.
     */
    void broadcast(const QByteArray &frame, const Client *except = nullptr);
    /** @brief Tells everybody who is connected. */
    void broadcastPeers();

    /**
     * @brief Schedules the saving of a file.
     *
     * @param path Path relative to the project folder.
     */
    void markDirty(const QString &path);
    /** @brief Saves the state of the changed files, and their text if Options::writeFiles is set. */
    void persist();

    /**
     * @brief File that holds the saved state of a document.
     *
     * @param path Path relative to the project folder.
     */
    QString statePath(const QString &path) const;
    /** @brief The shared files, in alphabetical order. */
    QList<Live::FileEntry> files() const;

    Options m_opt;
    QTcpServer *m_server = nullptr;
    QHash<QTcpSocket *, Client> m_clients;
    QHash<QString, std::shared_ptr<LiveDoc>> m_docs;   ///< relative path -> document
    QHash<QString, QByteArray> m_blobs;                ///< relative path -> figure bytes
    QString m_master;
    QSet<QString> m_dirty;
    QHash<QString, QByteArray> m_diskSeen;              ///< path -> hash of the disk copy the hub last saw
    QTimer m_saveTimer;
};
