#pragma once
// LiveHub: holds one shared project and connects its collaborators.
//
// Every text file of the project is a LiveDoc; figures are kept as bytes.
// Clients connect over TCP (LiveProtocol), catch up with Sync1/Sync2, and the
// hub relays each edit to everyone else. The hub's state is saved in its data
// folder, so it survives restarts, and edits made while a client was away
// merge when it returns.
//
// It runs inside MasterTex (Collaborate > Host Live Session) or on a server as
// the `mastertex-hub` program, which also writes the files back to the
// project folder so the server always has a plain copy (for Git, backups).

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

class LiveHub : public QObject {
    Q_OBJECT
public:
    struct Options {
        QString projectDir;               // the shared files
        QString masterFile;               // relative path; found automatically if empty
        QString dataDir;                  // hub state; default <project>/.mastertex-live/hub
        QHostAddress address = QHostAddress::Any;
        quint16 port = Live::kDefaultPort;
        bool writeFiles = false;          // write merged text back into projectDir
    };

    explicit LiveHub(QObject *parent = nullptr);
    ~LiveHub() override;

    bool start(const Options &options, QString *error);
    void stop();
    bool isRunning() const;
    quint16 port() const;
    QString projectName() const;
    QString masterFile() const { return m_master; }
    QStringList peerNames() const;
    // Addresses others can use to reach this hub (for the "Host" dialog).
    static QStringList localAddresses();

    // For tests and the server log.
    QString text(const QString &path) const;
    void saveNow();

signals:
    void peersChanged(const QStringList &names);
    void log(const QString &line);

private:
    struct Client {
        QTcpSocket *socket = nullptr;
        QByteArray buffer;
        QString name;
        quint64 id = 0;
        bool greeted = false;
    };
    void scanProject();
    void onConnection();
    void onData(QTcpSocket *s);
    void handle(Client &c, const QByteArray &frame);
    void send(Client &c, const QByteArray &frame);
    void broadcast(const QByteArray &frame, const Client *except = nullptr);
    void broadcastPeers();
    void markDirty(const QString &path);
    void persist();
    QString statePath(const QString &path) const;
    QList<Live::FileEntry> files() const;

    Options m_opt;
    QTcpServer *m_server = nullptr;
    QHash<QTcpSocket *, Client> m_clients;
    QHash<QString, std::shared_ptr<LiveDoc>> m_docs;   // relative path -> document
    QHash<QString, QByteArray> m_blobs;                // relative path -> figure bytes
    QString m_master;
    QSet<QString> m_dirty;
    QHash<QString, QByteArray> m_diskSeen;              // path -> hash of the disk copy the hub last saw
    QTimer m_saveTimer;
};
