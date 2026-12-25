#pragma once

/**
 * @file DocumentManager.h
 * @brief One shared QTextDocument per file on disk.
 *
 * Every editor in every window that shows the same file uses the same document, so edits, undo and
 * modified-state stay in sync everywhere. Saves are atomic (QSaveFile) and modified documents are
 * autosaved to a private backup folder so work survives a crash.
 */

#include <QObject>
#include <QHash>
#include <QString>
#include <QTimer>

class QTextDocument;

/** @brief Owns every open document and all reading and writing of source files. */
class DocumentManager : public QObject {
    Q_OBJECT
public:
    /** @brief The application's document manager. */
    static DocumentManager *instance();

    /**
     * @brief Canonical absolute form of a path, used as the key of a document.
     *
     * @param path Any path.
     * @return Canonical path, or the clean absolute path if the file does not exist.
     */
    static QString normalize(const QString &path);

    /**
     * @brief Returns the shared document for a file, loading it if needed.
     *
     * Each successful call must be balanced by release().
     *
     * @param path File to open.
     * @param[out] error Reason of a failure; may be null.
     * @return The shared document, or nullptr if the file cannot be read.
     */
    QTextDocument *acquire(const QString &path, QString *error = nullptr);

    /**
     * @brief Gives back a document obtained from acquire(); the last release closes it.
     *
     * @param doc The document.
     */
    void release(QTextDocument *doc);

    /**
     * @brief The document of an open file.
     *
     * @param path Path of the file.
     * @return The document, or nullptr if the file is not open.
     */
    QTextDocument *find(const QString &path) const;

    /**
     * @brief The normalized path of an open document.
     *
     * @param doc The document.
     * @return Its path, or an empty string if it is not managed here.
     */
    QString pathOf(const QTextDocument *doc) const;

    /**
     * @brief How many editors hold a document.
     *
     * @param doc The document.
     */
    int refCount(const QTextDocument *doc) const;

    /**
     * @brief Saves a document to its file, in the encoding it was read with.
     *
     * The whitespace clean-up chosen in the Preferences is applied first.
     *
     * @param doc The document.
     * @param[out] error Reason of a failure; may be null.
     * @return False on failure.
     */
    bool save(QTextDocument *doc, QString *error = nullptr);

    /**
     * @brief Saves a document under a new path, which becomes its path.
     *
     * @param doc The document.
     * @param newPath New file.
     * @param[out] error Reason of a failure; may be null.
     * @return False on failure.
     */
    bool saveAs(QTextDocument *doc, const QString &newPath, QString *error = nullptr);

    /**
     * @brief Current text of a file: the live buffer if open, otherwise the disk content.
     *
     * @param path Path of the file.
     * @param[out] exists Set to whether the file is open or readable; may be null.
     * @return The text, or an empty string.
     */
    QString textFor(const QString &path, bool *exists = nullptr) const;

    /** @brief Open documents with unsaved changes. */
    QList<QTextDocument *> modifiedDocuments() const;
    /** @brief Normalized paths of all open files. */
    QStringList openPaths() const;

    // After files were moved or rewritten on disk (restructuring):
    /**
     * @brief Updates the paths of open documents after a file or folder was moved on disk.
     *
     * @param oldPath Previous path of the file or folder.
     * @param newPath New path.
     */
    void relocate(const QString &oldPath, const QString &newPath);   // file or folder

    /**
     * @brief Replaces the text of an open document with the file on disk.
     *
     * @param path Path of the file.
     * @return False if the file is not open or cannot be read.
     */
    bool reloadFromDisk(const QString &path);

    // Crash recovery

    /**
     * @brief Tells whether there is a backup newer than the file.
     *
     * @param path Path of the file.
     */
    bool hasNewerAutosave(const QString &path) const;

    /**
     * @brief Replaces the text of a document with its backup and marks it modified.
     *
     * @param doc The document.
     * @return False if there is no readable backup.
     */
    bool recoverAutosave(QTextDocument *doc);

    /**
     * @brief Deletes the backup of a file.
     *
     * @param path Normalized path of the file.
     */
    void discardAutosave(const QString &path);

signals:
    /**
     * @brief A file was loaded into a new document (live sessions attach to it).
     *
     * @param doc The new document.
     * @param path Its normalized path.
     */
    void documentOpened(QTextDocument *doc, const QString &path);

    /**
     * @brief The text of an open document changed.
     *
     * @param path Normalized path of the document.
     */
    void documentTextChanged(const QString &path);

    /**
     * @brief A document was saved, or reloaded from disk.
     *
     * @param path Normalized path of the document.
     */
    void documentSaved(const QString &path);

    /**
     * @brief An open document got another path.
     *
     * @param oldPath Previous path.
     * @param newPath New path.
     */
    void documentRenamed(const QString &oldPath, const QString &newPath);

private:
    /**
     * @brief Starts the autosave timer, which runs every minute.
     *
     * @param parent Parent object.
     */
    explicit DocumentManager(QObject *parent = nullptr);

    /**
     * @brief Path of the backup of a file, in the application's private data folder.
     *
     * @param path Normalized path of the file.
     */
    QString autosavePath(const QString &path) const;
    /** @brief Writes a backup of every modified document. */
    void autosaveAll();

    /**
     * @brief Reads a text file and detects its encoding.
     *
     * A byte-order mark decides; otherwise the text is read as UTF-8 when it is valid UTF-8, else
     * in the default encoding of the Preferences.
     *
     * @param path File to read.
     * @param[out] text Text of the file.
     * @param[out] error Reason of a failure; may be null.
     * @param[out] encoding The encoding the file was decoded with; may be null.
     * @return False on failure.
     */
    static bool readFile(const QString &path, QString *text, QString *error, QString *encoding = nullptr);

    /**
     * @brief Writes a text file atomically.
     *
     * @param path File to write.
     * @param text Text to write.
     * @param[out] error Reason of a failure; may be null.
     * @param encoding Name of the encoding.
     * @return False on failure, also when the encoding cannot hold some characters.
     */
    static bool writeFile(const QString &path, const QString &text, QString *error,
                          const QString &encoding = QStringLiteral("UTF-8"));

    /**
     * @brief "Remove trailing whitespace" / "tabs to spaces" on save, applied to the document
     *        itself.
     *
     * @param doc Document to clean.
     */
    static void cleanWhitespace(QTextDocument *doc);

    /**
     * @brief The encoding a document is saved in.
     *
     * @param doc The document.
     * @return The encoding it was read with, or the default of the Preferences.
     */
    static QString encodingOf(const QTextDocument *doc);

    /** @brief An open document and the number of its users. */
    struct Entry {
        QTextDocument *doc = nullptr;
        int refs = 0;
    };
    QHash<QString, Entry> m_entries;   ///< normalized path -> entry
    QHash<const QTextDocument *, QString> m_paths;
    QTimer m_autosaveTimer;
};
