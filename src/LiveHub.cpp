/**
 * @file LiveHub.cpp
 * @brief Implementation of the live session server.
 */

#include "LiveHub.h"

#include "LiveDoc.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QNetworkInterface>
#include <QSaveFile>
#include <QTcpServer>
#include <QTcpSocket>
#include <algorithm>

namespace {

/**
 * @brief Reads a UTF-8 file with normal line breaks.
 *
 * @param path File to read.
 * @return The text, empty on failure.
 */
QString readText(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return QString();
    QString t = QString::fromUtf8(f.readAll());
    t.replace("\r\n", "\n");
    return t;
}

/**
 * @brief Writes a file atomically, creating its folder.
 *
 * @param path File to write.
 * @param bytes Content.
 * @return False on failure.
 */
bool writeFile(const QString &path, const QByteArray &bytes)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(bytes);
    return f.commit();
}

/**
 * @brief A file in the folder that holds the master document: \\documentclass … \\begin{document}.
 *
 * @param dir Project folder.
 * @param texFiles Paths relative to it.
 * @return The master file; main.tex is preferred. Empty if there is none.
 */
QString findMaster(const QString &dir, const QStringList &texFiles)
{
    QString best;
    for (const QString &rel : texFiles) {
        if (!rel.endsWith(".tex") || rel.contains('/')) continue;
        const QString t = readText(dir + "/" + rel);
        if (t.contains("\\documentclass") && t.contains("\\begin{document}")) {
            if (best.isEmpty() || rel == "main.tex") best = rel;
        }
    }
    return best;
}

} // namespace

LiveHub::LiveHub(QObject *parent) : QObject(parent)
{
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(1500);
    connect(&m_saveTimer, &QTimer::timeout, this, &LiveHub::persist);
}

LiveHub::~LiveHub()
{
    stop();
}

bool LiveHub::isRunning() const { return m_server && m_server->isListening(); }
quint16 LiveHub::port() const { return m_server ? m_server->serverPort() : 0; }
QString LiveHub::projectName() const { return QFileInfo(m_opt.projectDir).fileName(); }

QStringList LiveHub::peerNames() const
{
    QStringList out;
    for (const Client &c : m_clients)
        if (c.greeted) out << c.name;
    return out;
}

QStringList LiveHub::localAddresses()
{
    QStringList out;
    for (const QHostAddress &a : QNetworkInterface::allAddresses())
        if (a.protocol() == QAbstractSocket::IPv4Protocol && !a.isLoopback()) out << a.toString();
    return out;
}

QString LiveHub::text(const QString &path) const
{
    const auto it = m_docs.constFind(path);
    return it == m_docs.constEnd() ? QString() : (*it)->text();
}

QString LiveHub::statePath(const QString &path) const
{
    // One file per document: a readable name plus a hash against clashes.
    const QByteArray h = QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Sha1).toHex().left(10);
    QString safe = path;
    safe.replace('/', "__");
    return m_opt.dataDir + "/state/" + safe + "." + QString::fromLatin1(h) + ".ydoc";
}

bool LiveHub::start(const Options &options, QString *error)
{
    stop();
    m_opt = options;
    m_opt.projectDir = QDir(options.projectDir).absolutePath();
    if (!QFileInfo(m_opt.projectDir).isDir()) {
        *error = tr("The project folder %1 does not exist.").arg(m_opt.projectDir);
        return false;
    }
    if (m_opt.dataDir.isEmpty()) m_opt.dataDir = m_opt.projectDir + "/.mastertex-live/hub";
    QDir().mkpath(m_opt.dataDir + "/state");
    // Keep the session's own files out of Git.
    const QString ignore = QFileInfo(m_opt.dataDir).absolutePath() + "/.gitignore";
    if (QFileInfo(ignore).absolutePath().endsWith(".mastertex-live") && !QFileInfo::exists(ignore)) writeFile(ignore, "*\n");
    scanProject();
    m_server = new QTcpServer(this);
    if (!m_server->listen(m_opt.address, m_opt.port)) {
        *error = tr("Cannot listen on port %1: %2").arg(m_opt.port).arg(m_server->errorString());
        delete m_server;
        m_server = nullptr;
        return false;
    }
    connect(m_server, &QTcpServer::newConnection, this, &LiveHub::onConnection);
    emit log(tr("Sharing %1 (%2 text files, %3 other files) on port %4; master file %5")
                 .arg(m_opt.projectDir).arg(m_docs.size()).arg(m_blobs.size()).arg(port()).arg(m_master));
    return true;
}

void LiveHub::stop()
{
    if (!m_server) return;
    persist();
    for (Client &c : m_clients) {
        c.socket->disconnect(this);
        c.socket->disconnectFromHost();
        c.socket->deleteLater();
    }
    m_clients.clear();
    m_server->close();
    m_server->deleteLater();
    m_server = nullptr;
    m_docs.clear();
    m_blobs.clear();
}

// Loads the saved state of every document, then takes in what changed on disk
// while the hub was not running (a Git pull, an edit on the server …).
/**
 * @brief Fingerprint of a text, to notice changes made on disk.
 *
 * @param text Text.
 */
static QByteArray hashOf(const QString &text)
{
    return QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha1).toHex();
}

void LiveHub::scanProject()
{
    m_docs.clear();
    m_blobs.clear();
    const QDir root(m_opt.projectDir);
    QStringList texts, others;
    QDirIterator it(m_opt.projectDir, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString abs = it.next();
        const QString rel = root.relativeFilePath(abs);
        const QStringList parts = rel.split('/');
        bool hidden = false;
        for (const QString &p : parts.mid(0, parts.size() - 1))
            hidden = hidden || p.startsWith('.') || p == "build" || p == "build-release" || p == "dist";
        if (hidden || !Live::isSharedFile(rel)) continue;
        (Live::isTextFile(rel) ? texts : others) << rel;
    }
    m_master = m_opt.masterFile.isEmpty() ? findMaster(m_opt.projectDir, texts) : m_opt.masterFile;
    for (const QString &rel : texts) {
        auto doc = std::make_shared<LiveDoc>();
        QFile state(statePath(rel));
        const bool hasState = state.open(QIODevice::ReadOnly);
        if (hasState) doc->applyUpdate(state.readAll());
        // The disk copy only counts as an edit when it changed outside the session
        // since the hub last saw it (an editor without the session, git pull…).
        // Otherwise the hub's saved state is newer and is kept.
        const QString onDisk = readText(root.absoluteFilePath(rel));
        const QByteArray diskHash = hashOf(onDisk);
        QFile base(statePath(rel) + ".disk");
        const QByteArray seen = base.open(QIODevice::ReadOnly) ? base.readAll().trimmed() : QByteArray();
        if (!hasState || seen != diskHash) {
            if (doc->text() != onDisk) doc->setText(onDisk);   // as an edit of the hub: merges with everyone's
            m_dirty.insert(rel);
        }
        m_diskSeen.insert(rel, diskHash);
        m_docs.insert(rel, doc);
    }
    for (const QString &rel : others) {
        if (Live::isBuildProduct(rel, m_master)) continue;
        QFile f(root.absoluteFilePath(rel));
        if (f.size() > 64 * 1024 * 1024) continue;   // too large to copy around
        if (f.open(QIODevice::ReadOnly)) m_blobs.insert(rel, f.readAll());
    }
    persist();
}

QList<Live::FileEntry> LiveHub::files() const
{
    QList<Live::FileEntry> out;
    for (auto it = m_docs.cbegin(); it != m_docs.cend(); ++it) out << Live::FileEntry{it.key(), true, it.value()->length()};
    for (auto it = m_blobs.cbegin(); it != m_blobs.cend(); ++it) out << Live::FileEntry{it.key(), false, it.value().size()};
    std::sort(out.begin(), out.end(), [](const Live::FileEntry &a, const Live::FileEntry &b) { return a.path < b.path; });
    return out;
}

void LiveHub::onConnection()
{
    while (QTcpSocket *s = m_server->nextPendingConnection()) {
        Client c;
        c.socket = s;
        s->setSocketOption(QAbstractSocket::LowDelayOption, 1);
        s->setSocketOption(QAbstractSocket::KeepAliveOption, 1);
        m_clients.insert(s, c);
        connect(s, &QTcpSocket::readyRead, this, [this, s]() { onData(s); });
        connect(s, &QTcpSocket::disconnected, this, [this, s]() {
            const Client c = m_clients.take(s);
            s->deleteLater();
            if (c.greeted) {
                emit log(tr("%1 left").arg(c.name));
                broadcastPeers();
            }
        });
    }
}

void LiveHub::onData(QTcpSocket *s)
{
    auto it = m_clients.find(s);
    if (it == m_clients.end()) return;
    it->buffer += s->readAll();
    QList<QByteArray> frames;
    if (!Live::takeFrames(&it->buffer, &frames)) {
        s->abort();
        return;
    }
    for (const QByteArray &f : frames) {
        auto again = m_clients.find(s);   // handling may have removed it
        if (again == m_clients.end()) return;
        handle(*again, f);
    }
}

void LiveHub::send(Client &c, const QByteArray &frame)
{
    c.socket->write(frame);
}

void LiveHub::broadcast(const QByteArray &frame, const Client *except)
{
    for (Client &c : m_clients)
        if (c.greeted && &c != except) c.socket->write(frame);
}

void LiveHub::broadcastPeers()
{
    const QStringList names = peerNames();
    broadcast(Live::frame(Live::Msg::Peers, names));
    emit peersChanged(names);
}

void LiveHub::handle(Client &c, const QByteArray &bytes)
{
    QDataStream in(bytes);
    in.setVersion(QDataStream::Qt_6_0);
    quint8 type = 0;
    in >> type;
    const auto msg = Live::Msg(type);
    if (!c.greeted && msg != Live::Msg::Hello) return;
    switch (msg) {
    case Live::Msg::Hello: {
        quint32 version = 0;
        in >> version >> c.name >> c.id;
        if (version != Live::kProtocolVersion) {
            send(c, Live::frame(Live::Msg::Error, tr("This hub speaks a different MasterTex version (protocol %1, yours %2).")
                                                     .arg(Live::kProtocolVersion).arg(version)));
            c.socket->disconnectFromHost();
            return;
        }
        c.greeted = true;
        send(c, Live::frame(Live::Msg::Welcome, projectName(), m_master, files()));
        emit log(tr("%1 joined").arg(c.name));
        broadcastPeers();
        break;
    }
    case Live::Msg::Sync1: {   // the client tells what it has: send what it lacks, and ask for its news
        QString path;
        QByteArray sv;
        in >> path >> sv;
        auto doc = m_docs.value(path);
        if (!doc) return;
        send(c, Live::frame(Live::Msg::Sync2, path, doc->diff(sv)));
        send(c, Live::frame(Live::Msg::Sync1, path, doc->stateVector()));
        break;
    }
    case Live::Msg::Sync2:
    case Live::Msg::Update: {
        QString path;
        QByteArray update;
        in >> path >> update;
        auto doc = m_docs.value(path);
        if (!doc || update.isEmpty()) return;
        // A deletion doesn't move the state vector, so "new" means: new
        // insertions, or a change to the text.
        const QByteArray before = doc->stateVector();
        QList<LiveDoc::Change> changes;
        doc->applyUpdate(update, &changes);
        if (changes.isEmpty() && doc->stateVector() == before) return;   // nothing new
        broadcast(Live::frame(Live::Msg::Update, path, update), &c);
        markDirty(path);
        break;
    }
    case Live::Msg::GetFile: {
        QString path;
        in >> path;
        if (m_blobs.contains(path)) send(c, Live::frame(Live::Msg::File, path, m_blobs.value(path)));
        break;
    }
    default:
        break;
    }
}

void LiveHub::markDirty(const QString &path)
{
    m_dirty.insert(path);
    if (!m_saveTimer.isActive()) m_saveTimer.start();
}

void LiveHub::persist()
{
    for (const QString &path : std::as_const(m_dirty)) {
        auto doc = m_docs.value(path);
        if (!doc) continue;
        writeFile(statePath(path), doc->diff());
        if (m_opt.writeFiles) {
            writeFile(m_opt.projectDir + "/" + path, doc->text().toUtf8());
            m_diskSeen.insert(path, hashOf(doc->text()));
        }
        writeFile(statePath(path) + ".disk", m_diskSeen.value(path));
    }
    m_dirty.clear();
}

void LiveHub::saveNow()
{
    m_saveTimer.stop();
    persist();
}
