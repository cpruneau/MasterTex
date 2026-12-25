#pragma once

/**
 * @file LiveProtocol.h
 * @brief The messages between MasterTex and a live-session hub.
 *
 * Over TCP, each message is a frame: a 32-bit big-endian length followed by a QDataStream (Qt 6.0
 * format) holding the message type and its fields:
 *
 * @verbatim
 *   Hello    client -> hub   version, name, client id
 *   Welcome  hub -> client   project name, master file, files (path, text?, size)
 *   Sync1    both ways       path, state vector   ("send me what I am missing")
 *   Sync2    both ways       path, update         (the reply)
 *   Update   both ways       path, update         (an edit; the hub relays it)
 *   GetFile  client -> hub   path                 (a figure or other non-text file)
 *   File     hub -> client   path, bytes
 *   Peers    hub -> client   names of who is connected
 *   Error    hub -> client   message
 * @endverbatim
 *
 * Phase 1 has no authentication or encryption: use it on a trusted network.
 */

#include <QByteArray>
#include <QDataStream>
#include <QIODevice>
#include <QList>
#include <QString>
#include <QStringList>
#include <QtEndian>

/** @brief Message format of live sessions, and which files are shared. */
namespace Live {

inline constexpr quint32 kProtocolVersion = 1;
inline constexpr quint16 kDefaultPort = 7799;
inline constexpr quint32 kMaxFrame = 512u * 1024u * 1024u;

/** @brief Message types; the file description lists their fields. */
enum class Msg : quint8 { Hello = 1, Welcome, Sync1, Sync2, Update, GetFile, File, Peers, Error };

/** @brief A file of the shared project, as announced by the hub. */
struct FileEntry {
    QString path;      ///< relative to the project folder, with /
    bool text = true;  ///< shared as a live document; otherwise copied as bytes
    qint64 size = 0;
};

/**
 * @brief Writes a file entry to a stream.
 *
 * @param[in,out] s Stream.
 * @param f Entry.
 */
inline QDataStream &operator<<(QDataStream &s, const FileEntry &f) { return s << f.path << f.text << f.size; }

/**
 * @brief Reads a file entry from a stream.
 *
 * @param[in,out] s Stream.
 * @param[out] f Entry.
 */
inline QDataStream &operator>>(QDataStream &s, FileEntry &f) { return s >> f.path >> f.text >> f.size; }

/**
 * @brief Builds a frame: the length, the message type, then the fields.
 *
 * @param type Message type.
 * @param fields Fields of the message, in order.
 * @return The bytes to send.
 */
template <typename... Fields>
QByteArray frame(Msg type, const Fields &...fields)
{
    QByteArray body;
    QDataStream out(&body, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    out << quint8(type);
    (out << ... << fields);
    QByteArray f(4, Qt::Uninitialized);
    qToBigEndian(quint32(body.size()), reinterpret_cast<uchar *>(f.data()));
    return f + body;
}

/**
 * @brief Takes the complete frames off the front of a receive buffer.
 *
 * Returns false if the stream is corrupt (a frame too large).
 *
 * @param[in,out] buffer Bytes received so far; complete frames are removed.
 * @param[in,out] frames Receives the content of each complete frame.
 * @return False if the stream is corrupt.
 */
inline bool takeFrames(QByteArray *buffer, QList<QByteArray> *frames)
{
    while (buffer->size() >= 4) {
        const quint32 len = qFromBigEndian<quint32>(reinterpret_cast<const uchar *>(buffer->constData()));
        if (len > kMaxFrame) return false;
        if (buffer->size() < qsizetype(4 + len)) break;
        frames->append(buffer->mid(4, len));
        buffer->remove(0, 4 + len);
    }
    return true;
}

/**
 * @brief Tells whether a file is shared as a live document rather than copied.
 *
 * @param path Path or file name.
 */
inline bool isTextFile(const QString &path)
{
    static const QStringList ext = {"tex", "bib", "sty", "cls", "bst", "bbx", "cbx", "lbx", "txt", "md", "ltx",
                                    "dtx", "ins", "cfg", "def", "clo", "fd", "tikz", "pgf", "csv", "dat"};
    const QString name = path.section('/', -1);
    if (name == "latexmkrc" || name == ".latexmkrc") return true;
    return ext.contains(name.section('.', -1).toLower());
}

/**
 * @brief Tells whether a file is shared at all: text files and figures.
 *
 * @param path Path or file name.
 */
inline bool isSharedFile(const QString &path)
{
    if (isTextFile(path)) return true;
    static const QStringList figures = {"pdf", "png", "jpg", "jpeg", "eps", "svg", "gif", "tif", "tiff", "bmp"};
    return figures.contains(path.section('.', -1).toLower());
}

/**
 * @brief Tells whether a file is the PDF built from the master file, which is never shared.
 *
 * @param path Path of the file.
 * @param masterFile Path of the master file.
 */
inline bool isBuildProduct(const QString &path, const QString &masterFile)
{
    const QString base = masterFile.section('/', -1).section('.', 0, -2);
    const QString name = path.section('/', -1);
    return !base.isEmpty() && name == base + ".pdf";
}

} // namespace Live
