/**
 * @file DocumentManager.cpp
 * @brief Implementation of the shared documents, atomic saving and autosave.
 */

#include "DocumentManager.h"

#include "Preferences.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPlainTextDocumentLayout>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStringDecoder>
#include <QStringEncoder>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>

DocumentManager *DocumentManager::instance()
{
    static DocumentManager *mgr = new DocumentManager();
    return mgr;
}

DocumentManager::DocumentManager(QObject *parent) : QObject(parent)
{
    m_autosaveTimer.setInterval(60 * 1000);
    connect(&m_autosaveTimer, &QTimer::timeout, this, &DocumentManager::autosaveAll);
    m_autosaveTimer.start();
}

QString DocumentManager::normalize(const QString &path)
{
    QFileInfo fi(path);
    QString canon = fi.canonicalFilePath();
    return canon.isEmpty() ? QDir::cleanPath(fi.absoluteFilePath()) : canon;
}

bool DocumentManager::readFile(const QString &path, QString *text, QString *error, QString *encoding)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = f.errorString();
        return false;
    }
    const QByteArray bytes = f.readAll();
    // A byte-order mark decides; otherwise UTF-8 when the bytes are valid UTF-8,
    // else the default encoding from the Preferences (Latin-1 if that is UTF-8).
    if (auto bom = QStringConverter::encodingForData(bytes)) {
        QStringDecoder dec(*bom);
        *text = dec(bytes);
        if (encoding) *encoding = QStringConverter::nameForEncoding(*bom);
        return true;
    }
    auto toUtf16 = QStringDecoder(QStringDecoder::Utf8);
    QString decoded = toUtf16(bytes);
    QString used = "UTF-8";
    if (toUtf16.hasError()) {
        used = Prefs::text(Prefs::Encoding);
        auto enc = QStringConverter::encodingForName(used.toLatin1().constData());
        if (!enc || *enc == QStringConverter::Utf8) {
            enc = QStringConverter::Latin1;
            used = "ISO-8859-1";
        }
        QStringDecoder dec(*enc);
        decoded = dec(bytes);
    }
    *text = decoded;
    if (encoding) *encoding = used;
    return true;
}

bool DocumentManager::writeFile(const QString &path, const QString &text, QString *error, const QString &encoding)
{
    QSaveFile f(path);   // writes to a temp file, then atomically renames
    if (!f.open(QIODevice::WriteOnly)) {
        if (error) *error = f.errorString();
        return false;
    }
    auto enc = QStringConverter::encodingForName(encoding.toLatin1().constData());
    QStringEncoder encoder(enc ? *enc : QStringConverter::Utf8);
    const QByteArray bytes = encoder(text);
    if (encoder.hasError()) {
        if (error) *error = tr("Some characters cannot be written in %1. Choose UTF-8 (Preferences > Editor) "
                               "or remove those characters.").arg(encoding);
        f.cancelWriting();
        return false;
    }
    f.write(bytes);
    if (!f.commit()) {
        if (error) *error = f.errorString();
        return false;
    }
    return true;
}

QString DocumentManager::encodingOf(const QTextDocument *doc)
{
    const QString e = doc->property("mtEncoding").toString();
    return e.isEmpty() ? Prefs::text(Prefs::Encoding) : e;
}

void DocumentManager::cleanWhitespace(QTextDocument *doc)
{
    const bool strip = Prefs::flag(Prefs::StripTrailing);
    const bool tabs = Prefs::flag(Prefs::TabsToSpaces);
    if (!strip && !tabs) return;
    const int width = qBound(1, Prefs::number(Prefs::IndentWidth), 16);
    QTextCursor c(doc);
    bool started = false;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        const QString line = b.text();
        QString out = line;
        if (tabs && out.contains('\t')) {
            QString expanded;
            for (const QChar ch : out) {
                if (ch == '\t') expanded += QString(width - expanded.size() % width, ' ');
                else expanded += ch;
            }
            out = expanded;
        }
        if (strip) {
            int n = int(out.size());
            while (n > 0 && out[n - 1].isSpace()) --n;
            out.truncate(n);
        }
        if (out == line) continue;
        if (!started) { c.beginEditBlock(); started = true; }
        // Replace only what changed, so cursors elsewhere on the line stay put.
        int head = 0;
        while (head < out.size() && head < line.size() && out[head] == line[head]) ++head;
        c.setPosition(b.position() + head);
        c.setPosition(b.position() + int(line.size()), QTextCursor::KeepAnchor);
        c.insertText(out.mid(head));
    }
    if (started) c.endEditBlock();
}

QTextDocument *DocumentManager::acquire(const QString &path, QString *error)
{
    const QString key = normalize(path);
    auto it = m_entries.find(key);
    if (it != m_entries.end()) {
        it->refs++;
        return it->doc;
    }
    QString text, encoding;
    if (!readFile(key, &text, error, &encoding))
        return nullptr;

    auto *doc = new QTextDocument(this);
    doc->setDocumentLayout(new QPlainTextDocumentLayout(doc));
    doc->setPlainText(text);
    doc->setProperty("mtEncoding", encoding);
    doc->setModified(false);
    doc->clearUndoRedoStacks();

    Entry e;
    e.doc = doc;
    e.refs = 1;
    m_entries.insert(key, e);
    m_paths.insert(doc, key);

    connect(doc, &QTextDocument::contentsChanged, this, [this, doc]() {
        emit documentTextChanged(m_paths.value(doc));
    });
    emit documentOpened(doc, key);
    return doc;
}

void DocumentManager::release(QTextDocument *doc)
{
    const QString key = m_paths.value(doc);
    auto it = m_entries.find(key);
    if (it == m_entries.end())
        return;
    if (--it->refs > 0)
        return;
    if (!doc->isModified())
        discardAutosave(key);
    m_entries.erase(it);
    m_paths.remove(doc);
    doc->deleteLater();
}

QTextDocument *DocumentManager::find(const QString &path) const
{
    return m_entries.value(normalize(path)).doc;
}

QString DocumentManager::pathOf(const QTextDocument *doc) const
{
    return m_paths.value(doc);
}

int DocumentManager::refCount(const QTextDocument *doc) const
{
    return m_entries.value(m_paths.value(doc)).refs;
}

bool DocumentManager::save(QTextDocument *doc, QString *error)
{
    const QString path = m_paths.value(doc);
    if (path.isEmpty())
        return false;
    cleanWhitespace(doc);
    if (!writeFile(path, doc->toPlainText(), error, encodingOf(doc)))
        return false;
    doc->setModified(false);
    discardAutosave(path);
    emit documentSaved(path);
    return true;
}

bool DocumentManager::saveAs(QTextDocument *doc, const QString &newPath, QString *error)
{
    const QString oldKey = m_paths.value(doc);
    cleanWhitespace(doc);
    if (!writeFile(newPath, doc->toPlainText(), error, encodingOf(doc)))
        return false;
    const QString newKey = normalize(newPath);
    Entry e = m_entries.take(oldKey);
    discardAutosave(oldKey);
    m_entries.insert(newKey, e);
    m_paths.insert(doc, newKey);
    doc->setModified(false);
    emit documentRenamed(oldKey, newKey);
    emit documentSaved(newKey);
    return true;
}

QString DocumentManager::textFor(const QString &path, bool *exists) const
{
    if (QTextDocument *doc = find(path)) {
        if (exists) *exists = true;
        return doc->toPlainText();
    }
    QString text;
    bool ok = readFile(path, &text, nullptr);
    if (exists) *exists = ok;
    return ok ? text : QString();
}

QList<QTextDocument *> DocumentManager::modifiedDocuments() const
{
    QList<QTextDocument *> out;
    for (const Entry &e : m_entries)
        if (e.doc->isModified())
            out << e.doc;
    return out;
}

QStringList DocumentManager::openPaths() const
{
    return m_entries.keys();
}

void DocumentManager::relocate(const QString &oldPath, const QString &newPath)
{
    const QStringList keys = m_entries.keys();
    for (const QString &k : keys) {
        if (k != oldPath && !k.startsWith(oldPath + "/")) continue;
        const QString nk = newPath + k.mid(oldPath.size());
        Entry e = m_entries.take(k);
        discardAutosave(k);
        m_entries.insert(nk, e);
        m_paths.insert(e.doc, nk);
        emit documentRenamed(k, nk);
    }
}

bool DocumentManager::reloadFromDisk(const QString &path)
{
    QTextDocument *doc = find(path);
    if (!doc) return false;
    QString text, encoding;
    if (!readFile(m_paths.value(doc), &text, nullptr, &encoding)) return false;
    doc->setPlainText(text);
    doc->setProperty("mtEncoding", encoding);
    doc->setModified(false);
    discardAutosave(m_paths.value(doc));
    emit documentSaved(m_paths.value(doc));
    return true;
}

QString DocumentManager::autosavePath(const QString &path) const
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/autosave";
    QDir().mkpath(dir);
    QByteArray hash = QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Sha1).toHex().left(16);
    return dir + "/" + QFileInfo(path).fileName() + "." + QString::fromLatin1(hash) + ".autosave";
}

void DocumentManager::autosaveAll()
{
    for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it) {
        if (it->doc->isModified())
            writeFile(autosavePath(it.key()), it->doc->toPlainText(), nullptr);
    }
}

bool DocumentManager::hasNewerAutosave(const QString &path) const
{
    QFileInfo backup(autosavePath(normalize(path)));
    QFileInfo original(path);
    return backup.exists() && (!original.exists() || backup.lastModified() > original.lastModified());
}

bool DocumentManager::recoverAutosave(QTextDocument *doc)
{
    QString text;
    if (!readFile(autosavePath(m_paths.value(doc)), &text, nullptr))
        return false;
    doc->setPlainText(text);
    doc->setModified(true);
    return true;
}

void DocumentManager::discardAutosave(const QString &path)
{
    QFile::remove(autosavePath(path));
}
