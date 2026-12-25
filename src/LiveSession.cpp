/**
 * @file LiveSession.cpp
 * @brief Implementation of the live session client.
 */

#include "LiveSession.h"

#include "DocumentManager.h"
#include "Review.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QTcpSocket>
#include <QTextCursor>
#include <QTextDocument>

namespace {

/**
 * @brief The text of a document with normal line breaks.
 *
 * @param doc Document.
 */
QString rawText(const QTextDocument *doc)
{
    QString t = doc->toRawText();
    t.replace(QChar::ParagraphSeparator, '\n');
    return t;
}

/**
 * @brief Reads a UTF-8 file with normal line breaks.
 *
 * @param path File to read.
 * @param[out] exists Set to whether it could be read; may be null.
 */
QString readText(const QString &path, bool *exists = nullptr)
{
    QFile f(path);
    const bool ok = f.open(QIODevice::ReadOnly);
    if (exists) *exists = ok;
    if (!ok) return QString();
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
 * @brief Applies changes from the session to an editor's document: not tracked as review
 *        suggestions, not sent back, not on the document's undo stack.
 *
 * @param doc Document.
 * @param changes Changes in the order to apply them.
 */
void applyToDocument(QTextDocument *doc, const QList<LiveDoc::Change> &changes)
{
    doc->setProperty("mtLiveRemote", true);
    Review::Model::withoutTracking(doc, [&]() {
        QTextCursor c(doc);
        c.beginEditBlock();
        for (const LiveDoc::Change &ch : changes) {
            const int end = doc->characterCount() - 1;
            c.setPosition(qBound(0, ch.position, end));
            c.setPosition(qBound(0, ch.position + ch.removed, end), QTextCursor::KeepAnchor);
            if (ch.inserted.isEmpty()) c.removeSelectedText();
            else c.insertText(ch.inserted);
        }
        c.endEditBlock();
    });
    doc->setProperty("mtLiveRemote", false);
}

} // namespace

LiveSession *LiveSession::instance()
{
    static LiveSession *s = new LiveSession;
    return s;
}

LiveSession::LiveSession(QObject *parent) : QObject(parent)
{
    m_writeTimer.setSingleShot(true);
    m_writeTimer.setInterval(1500);
    connect(&m_writeTimer, &QTimer::timeout, this, &LiveSession::writeOut);
    m_cacheTimer.setSingleShot(true);
    m_cacheTimer.setInterval(2000);
    connect(&m_cacheTimer, &QTimer::timeout, this, &LiveSession::writeCache);
    m_retryTimer.setSingleShot(true);
    m_retryTimer.setInterval(3000);
    connect(&m_retryTimer, &QTimer::timeout, this, &LiveSession::connectSocket);
    connect(DocumentManager::instance(), &DocumentManager::documentOpened, this,
            [this](QTextDocument *doc, const QString &path) {
                const QString rel = relative(path);
                if (!rel.isEmpty() && m_files.contains(rel) && m_files[rel].synced) bind(doc, rel);
            });
}

QString LiveSession::absolute(const QString &rel) const { return m_root + "/" + rel; }

QString LiveSession::relative(const QString &abs) const
{
    if (m_root.isEmpty()) return QString();
    const QString clean = QDir::cleanPath(abs);
    if (!clean.startsWith(m_root + "/")) return QString();
    return clean.mid(m_root.size() + 1);
}

QString LiveSession::cachePath(const QString &rel) const
{
    const QByteArray h = QCryptographicHash::hash(rel.toUtf8(), QCryptographicHash::Sha1).toHex().left(10);
    QString safe = rel;
    safe.replace('/', "__");
    return m_root + "/.mastertex-live/client/" + safe + "." + QString::fromLatin1(h) + ".ydoc";
}

QString LiveSession::masterFile() const { return m_master.isEmpty() ? QString() : absolute(m_master); }

QString LiveSession::address() const { return QString("%1:%2").arg(m_opt.host).arg(m_opt.port); }

void LiveSession::setState(State s)
{
    if (s == m_state) return;
    m_state = s;
    emit stateChanged();
}

bool LiveSession::host(const LiveHub::Options &hubOptions, const QString &name, QString *error)
{
    leave();
    m_hub = std::make_unique<LiveHub>();
    if (!m_hub->start(hubOptions, error)) {
        m_hub.reset();
        return false;
    }
    JoinOptions o;
    o.host = "127.0.0.1";
    o.port = m_hub->port();
    o.name = name;
    o.folder = QDir(hubOptions.projectDir).absolutePath();
    o.folderIsProject = true;
    join(o);
    return true;
}

void LiveSession::join(const JoinOptions &options)
{
    if (m_socket) leave();
    m_opt = options;
    m_leaving = false;
    m_readySent = false;
    m_clientId = QRandomGenerator::global()->generate64();
    m_root = options.folderIsProject ? QDir::cleanPath(QDir(options.folder).absolutePath()) : QString();
    setState(State::Connecting);
    connectSocket();
}

void LiveSession::connectSocket()
{
    if (m_leaving) return;
    if (m_socket) {
        m_socket->disconnect(this);
        m_socket->deleteLater();
    }
    m_buffer.clear();
    m_socket = new QTcpSocket(this);
    m_socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
    connect(m_socket, &QTcpSocket::connected, this, [this]() {
        send(Live::frame(Live::Msg::Hello, Live::kProtocolVersion, m_opt.name, m_clientId));
    });
    connect(m_socket, &QTcpSocket::readyRead, this, &LiveSession::onData);
    connect(m_socket, &QTcpSocket::disconnected, this, [this]() {
        if (m_leaving) return;
        setState(State::Reconnecting);
        m_peers.clear();
        emit peersChanged(m_peers);
        m_retryTimer.start();
    });
    connect(m_socket, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        if (m_leaving) return;
        if (m_state == State::Connecting && !m_readySent && m_files.isEmpty()) {
            emit message(tr("Could not reach the hub at %1: %2").arg(address(), m_socket->errorString()), true);
        }
        if (m_socket->state() == QAbstractSocket::UnconnectedState) {
            if (m_state != State::Connecting || m_readySent) setState(State::Reconnecting);
            m_retryTimer.start();
        }
    });
    m_socket->connectToHost(m_opt.host, m_opt.port);
}

void LiveSession::leave()
{
    m_leaving = true;
    m_retryTimer.stop();
    flush();
    for (File &f : m_files) unbind(f);
    m_files.clear();
    if (m_socket) {
        m_socket->disconnect(this);
        m_socket->disconnectFromHost();
        m_socket->deleteLater();
        m_socket = nullptr;
    }
    if (m_hub) {
        m_hub->stop();
        m_hub.reset();
    }
    m_peers.clear();
    m_pending.clear();
    m_master.clear();
    m_projectName.clear();
    setState(State::Off);
    emit peersChanged(m_peers);
}

void LiveSession::send(const QByteArray &frame)
{
    if (m_socket && m_socket->state() == QAbstractSocket::ConnectedState) m_socket->write(frame);
}

void LiveSession::onData()
{
    m_buffer += m_socket->readAll();
    QList<QByteArray> frames;
    if (!Live::takeFrames(&m_buffer, &frames)) {
        m_socket->abort();
        return;
    }
    for (const QByteArray &f : frames) handle(f);
}

void LiveSession::handle(const QByteArray &bytes)
{
    QDataStream in(bytes);
    in.setVersion(QDataStream::Qt_6_0);
    quint8 type = 0;
    in >> type;
    switch (Live::Msg(type)) {
    case Live::Msg::Welcome: {
        QString project, master;
        QList<Live::FileEntry> files;
        in >> project >> master >> files;
        onWelcome(project, master, files);
        break;
    }
    case Live::Msg::Sync1: {   // the hub asks for our news
        QString path;
        QByteArray sv;
        in >> path >> sv;
        auto it = m_files.find(path);
        if (it != m_files.end()) send(Live::frame(Live::Msg::Sync2, path, it->doc->diff(sv)));
        break;
    }
    case Live::Msg::Sync2:
    case Live::Msg::Update: {
        QString path;
        QByteArray update;
        in >> path >> update;
        auto it = m_files.find(path);
        if (it == m_files.end()) break;
        File &f = *it;
        QList<LiveDoc::Change> changes;
        f.doc->applyUpdate(update, &changes);
        if (!f.synced && Live::Msg(type) == Live::Msg::Sync2) {
            f.synced = true;
            if (!f.hadCache) adopt(f, path);   // first time: the hub's text replaces the local file
            else applyChanges(f, path, changes);
            if (!f.bound)
                if (QTextDocument *open = DocumentManager::instance()->find(absolute(path))) bind(open, path);
            m_pending.remove(path);
            checkReady();
        } else {
            applyChanges(f, path, changes);
        }
        m_toCache.insert(path);
        if (!m_cacheTimer.isActive()) m_cacheTimer.start();
        break;
    }
    case Live::Msg::File: {
        QString path;
        QByteArray bytes;
        in >> path >> bytes;
        if (!path.contains("..")) writeFile(absolute(path), bytes);
        m_pending.remove(path);
        checkReady();
        break;
    }
    case Live::Msg::Peers: {
        in >> m_peers;
        emit peersChanged(m_peers);
        break;
    }
    case Live::Msg::Error: {
        QString text;
        in >> text;
        emit message(text, true);
        break;
    }
    default:
        break;
    }
}

void LiveSession::onWelcome(const QString &project, const QString &master, const QList<Live::FileEntry> &files)
{
    m_projectName = project;
    m_master = master;
    if (m_root.isEmpty()) {
        QString name = project.isEmpty() ? QStringLiteral("Live project") : project;
        name.replace('/', '_');
        m_root = QDir::cleanPath(QDir(m_opt.folder).absoluteFilePath(name));
    }
    QDir().mkpath(m_root + "/.mastertex-live/client");
    if (!QFileInfo::exists(m_root + "/.mastertex-live/.gitignore")) writeFile(m_root + "/.mastertex-live/.gitignore", "*\n");
    setState(State::Online);
    for (const Live::FileEntry &e : files) {
        if (e.path.contains("..") || e.path.startsWith('/')) continue;
        if (!e.text) {
            const QFileInfo fi(absolute(e.path));
            if (!fi.exists() || fi.size() != e.size) {
                m_pending.insert(e.path);
                send(Live::frame(Live::Msg::GetFile, e.path));
            }
            continue;
        }
        if (!m_files.contains(e.path)) {   // first time in this run
            File f;
            f.doc = std::make_shared<LiveDoc>();
            QFile cache(cachePath(e.path));
            if (cache.open(QIODevice::ReadOnly)) {
                f.doc->applyUpdate(cache.readAll());
                f.hadCache = true;
                // Edits made to the file outside the session since then become our edits.
                bool exists = false;
                const QString disk = readText(absolute(e.path), &exists);
                QTextDocument *open = DocumentManager::instance()->find(absolute(e.path));
                const QString local = open ? rawText(open) : disk;
                if ((open || exists) && local != f.doc->text()) f.doc->setText(local);
            }
            m_files.insert(e.path, std::move(f));
        }
        if (!m_files[e.path].synced) m_pending.insert(e.path);
        send(Live::frame(Live::Msg::Sync1, e.path, m_files[e.path].doc->stateVector()));
    }
    checkReady();
}

void LiveSession::checkReady()
{
    if (m_readySent || !m_pending.isEmpty() || m_state != State::Online) return;
    m_readySent = true;
    bindOpenDocuments();
    emit ready(masterFile());
}

void LiveSession::bindOpenDocuments()
{
    auto *docs = DocumentManager::instance();
    for (const QString &path : docs->openPaths()) {
        const QString rel = relative(path);
        if (rel.isEmpty() || !m_files.contains(rel) || m_files[rel].bound) continue;
        if (QTextDocument *doc = docs->find(path)) bind(doc, rel);
    }
}

// The hub's text becomes the file's text (first sync without a local state).
void LiveSession::adopt(File &f, const QString &rel)
{
    const QString text = f.doc->text();
    if (QTextDocument *open = DocumentManager::instance()->find(absolute(rel))) {
        if (rawText(open) != text) {
            const QString old = rawText(open);
            applyToDocument(open, {LiveDoc::Change{0, int(old.size()), text}});
        }
        f.shadow = text;
    } else {
        bool exists = false;
        if (readText(absolute(rel), &exists) != text || !exists) writeFile(absolute(rel), text.toUtf8());
    }
}

void LiveSession::bind(QTextDocument *doc, const QString &rel)
{
    File &f = m_files[rel];
    if (f.bound == doc) return;
    unbind(f);
    f.bound = doc;
    const QString text = f.doc->text();
    if (rawText(doc) != text) {   // the editor had an older copy of the file
        const QString old = rawText(doc);
        applyToDocument(doc, {LiveDoc::Change{0, int(old.size()), text}});
    }
    f.shadow = text;
    // In a live file, Undo goes through the session (only your own edits).
    doc->setUndoRedoEnabled(false);
    doc->setProperty("mtLive", true);
    f.conn = connect(doc, &QTextDocument::contentsChange, this, [this, rel](int pos, int removed, int added) {
        onLocalChange(rel, pos, removed, added);
    });
    connect(doc, &QObject::destroyed, this, [this, rel]() {
        auto it = m_files.find(rel);
        if (it != m_files.end()) it->bound = nullptr;
    });
}

void LiveSession::unbind(File &f)
{
    if (!f.bound) return;
    disconnect(f.conn);
    f.bound->setProperty("mtLive", false);
    f.bound->setUndoRedoEnabled(true);
    f.bound = nullptr;
}

void LiveSession::onLocalChange(const QString &rel, int pos, int removed, int added)
{
    auto it = m_files.find(rel);
    if (it == m_files.end() || !it->bound) return;
    File &f = *it;
    QTextDocument *doc = f.bound;
    if (doc->property("mtLiveRemote").toBool() || doc->property("mtQuiet").toBool()) return;
    const QString now = rawText(doc);
    QByteArray update;
    const QString removedText = f.shadow.mid(pos, removed);
    const QString addedText = now.mid(pos, added);
    if (pos >= 0 && pos + removed <= f.shadow.size()) {
        QString expect = f.shadow;
        expect.replace(pos, removed, addedText);
        if (expect == now) {
            if (removedText != addedText) update = f.doc->replace(pos, removed, addedText);
        } else {
            update = f.doc->setText(now);   // the report did not add up: compare the texts
        }
    } else {
        update = f.doc->setText(now);
    }
    f.shadow = now;
    if (update.isEmpty()) return;
    if (m_state == State::Online && f.synced) send(Live::frame(Live::Msg::Update, rel, update));
    scheduleWrite(rel);
    m_toCache.insert(rel);
    if (!m_cacheTimer.isActive()) m_cacheTimer.start();
}

void LiveSession::applyChanges(File &f, const QString &rel, const QList<LiveDoc::Change> &changes)
{
    if (changes.isEmpty()) return;
    if (f.bound) {
        applyToDocument(f.bound, changes);
        f.shadow = rawText(f.bound);
        if (f.shadow != f.doc->text()) {   // should not happen: make the editor match
            const QString old = f.shadow;
            applyToDocument(f.bound, {LiveDoc::Change{0, int(old.size()), f.doc->text()}});
            f.shadow = f.doc->text();
        }
    }
    scheduleWrite(rel);
}

void LiveSession::scheduleWrite(const QString &rel)
{
    m_toWrite.insert(rel);
    if (!m_writeTimer.isActive()) m_writeTimer.start();
}

// Session files are saved automatically: the hub is where the shared text lives.
void LiveSession::writeOut()
{
    for (const QString &rel : std::as_const(m_toWrite)) {
        auto it = m_files.find(rel);
        if (it == m_files.end()) continue;
        const QString text = it->doc->text();
        writeFile(absolute(rel), text.toUtf8());
        if (it->bound && rawText(it->bound) == text) it->bound->setModified(false);
    }
    m_toWrite.clear();
}

void LiveSession::writeCache()
{
    for (const QString &rel : std::as_const(m_toCache)) {
        auto it = m_files.find(rel);
        if (it != m_files.end()) writeFile(cachePath(rel), it->doc->diff());
    }
    m_toCache.clear();
}

void LiveSession::flush()
{
    m_writeTimer.stop();
    m_cacheTimer.stop();
    writeOut();
    writeCache();
    if (m_hub) m_hub->saveNow();
}

bool LiveSession::live(const QTextDocument *doc, QString *rel) const
{
    if (!doc) return false;
    for (auto it = m_files.cbegin(); it != m_files.cend(); ++it)
        if (it->bound == doc) {
            if (rel) *rel = it.key();
            return true;
        }
    return false;
}

bool LiveSession::isLive(const QTextDocument *doc) const { return live(doc, nullptr); }

bool LiveSession::undo(QTextDocument *doc, int *caret)
{
    QString rel;
    if (!live(doc, &rel)) return false;
    File &f = m_files[rel];
    QList<LiveDoc::Change> changes;
    QByteArray update;
    if (f.doc->undo(&changes, &update)) {
        applyChanges(f, rel, changes);
        if (m_state == State::Online && f.synced && !update.isEmpty()) send(Live::frame(Live::Msg::Update, rel, update));
        m_toCache.insert(rel);
        if (!m_cacheTimer.isActive()) m_cacheTimer.start();
    }
    if (caret && !changes.isEmpty()) *caret = changes.last().position + int(changes.last().inserted.size());
    return true;
}

bool LiveSession::redo(QTextDocument *doc, int *caret)
{
    QString rel;
    if (!live(doc, &rel)) return false;
    File &f = m_files[rel];
    QList<LiveDoc::Change> changes;
    QByteArray update;
    if (f.doc->redo(&changes, &update)) {
        applyChanges(f, rel, changes);
        if (m_state == State::Online && f.synced && !update.isEmpty()) send(Live::frame(Live::Msg::Update, rel, update));
        m_toCache.insert(rel);
        if (!m_cacheTimer.isActive()) m_cacheTimer.start();
    }
    if (caret && !changes.isEmpty()) *caret = changes.last().position + int(changes.last().inserted.size());
    return true;
}
