#pragma once

/**
 * @file Vcs.h
 * @brief Version control with Git or Subversion (Preferences > SVN/GIT).
 *
 * - "Use SVN/Git revisions": every save of a file that is in a working copy is committed, so each
 *   save becomes a revision you can go back to.
 * - Tools > Version Control: commit everything, update from / push to the server, status, file
 *   history (compare and restore old versions), and "Initialize Repository" for a project that has
 *   none yet.
 *
 * The user name, password and SSH passkey from the Preferences are handed to git/ssh through a
 * small askpass helper (and to svn on its standard input); they are read from the Keychain each
 * time and never written to disk.
 */

#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <functional>

class QWidget;

/** @brief Runs Git or Subversion for the application. */
class Vcs : public QObject {
    Q_OBJECT
public:
    /** @brief The application's instance. */
    static Vcs *instance();

    /** @brief The supported systems. */
    enum class Kind { Git, Svn };
    /** @brief The system chosen in the Preferences. */
    static Kind kind();
    /** @brief Its name: "Git" or "SVN". */
    static QString kindName();   // "Git" or "SVN"

    /** @brief Outcome of a command. */
    struct Result {
        bool ok = false;
        QString output;   ///< standard output and error together
    };
    /** @brief Called when a background command has finished. */
    using Callback = std::function<void(const Result &)>;

    /**
     * @brief Root of the working copy holding this file or folder, or "" if none.
     *
     * @param path File or folder.
     */
    QString workingCopy(const QString &path);

    // Network and commit operations run in the background.

    /**
     * @brief Commits one file in the background.
     *
     * @param file File to commit.
     * @param message Commit message.
     * @param done Called with the result; may be empty.
     */
    void commitFile(const QString &file, const QString &message, Callback done = {});

    /**
     * @brief Commits every change of a working copy in the background.
     *
     * @param root Root of the working copy.
     * @param message Commit message.
     * @param done Called with the result; may be empty.
     */
    void commitAll(const QString &root, const QString &message, Callback done = {});

    /**
     * @brief Fetches changes from the server (`git pull` or `svn update`) and reloads open files
     *        without unsaved changes.
     *
     * @param root Root of the working copy.
     * @param done Called with the result; may be empty.
     */
    void update(const QString &root, Callback done = {});    // git pull / svn update

    /**
     * @brief Sends commits to the server with `git push`; Subversion commits are there already.
     *
     * @param root Root of the working copy.
     * @param done Called with the result; may be empty.
     */
    void push(const QString &root, Callback done = {});      // git push (svn commits go to the server already)

    /**
     * @brief Creates a Git repository, with the server of the Preferences as origin.
     *
     * @param dir Folder.
     * @param[out] error Reason of a failure.
     * @return False on failure, and always for Subversion.
     */
    bool init(const QString &dir, QString *error);           // git init (+ origin from the Preferences)

    // Local queries, answered right away.

    /**
     * @brief The local changes of a working copy, as text.
     *
     * @param root Root of the working copy.
     */
    QString status(const QString &root);
    /** @brief One entry of a file's history. */
    struct Revision { QString id, date, author, message; };

    /**
     * @brief The revisions of a file, latest first.
     *
     * @param file Path of the file.
     */
    QList<Revision> history(const QString &file);

    /**
     * @brief What a revision changed in a file.
     *
     * @param file Path of the file.
     * @param revision Revision id.
     */
    QString changeOf(const QString &file, const QString &revision);      // what that revision changed

    /**
     * @brief The differences from a revision to the saved file.
     *
     * @param file Path of the file.
     * @param revision Revision id.
     */
    QString diffToCurrent(const QString &file, const QString &revision); // from that revision to the file now

    /**
     * @brief The text of a file at a revision.
     *
     * @param file Path of the file.
     * @param revision Revision id.
     * @param[out] ok False on failure.
     */
    QString fileAt(const QString &file, const QString &revision, bool *ok);

    /**
     * @brief Shows the history of a file, with comparison and restoring.
     *
     * @param parent Parent widget.
     * @param file Path of the file.
     * @param restore Called with the old text to restore; it should replace the document's text as
     *        an undoable edit.
     */
    void showHistory(QWidget *parent, const QString &file, std::function<void(const QString &)> restore);

signals:
    /**
     * @brief Progress and results for the status bar; error = true also deserves a dialog.
     *
     * @param text Message.
     * @param error True if something failed.
     */
    void message(const QString &text, bool error);

private:
    /**
     * @brief Starts watching for saved files.
     *
     * @param parent Parent object.
     */
    explicit Vcs(QObject *parent = nullptr);
    /** @brief Path of the git or svn program, or an empty string. */
    QString program() const;

    /**
     * @brief Runs a command in the background.
     *
     * @param args Arguments.
     * @param dir Working folder.
     * @param done Called with the result; may be empty.
     * @param network Provide the credentials of the Preferences.
     */
    void run(const QStringList &args, const QString &dir, Callback done, bool network = false);

    /**
     * @brief Runs a command and waits for it.
     *
     * @param args Arguments.
     * @param dir Working folder.
     * @param timeoutMs Longest wait in milliseconds.
     */
    Result runSync(const QStringList &args, const QString &dir, int timeoutMs = 15000);

    /**
     * @brief Subversion arguments for the user name and password.
     *
     * @param[out] stdinData Password to write to the program's standard input, so that it stays off
     *        the command line.
     */
    QStringList credentialArgs(QByteArray *stdinData) const;   // svn

    /**
     * @brief Commits a saved file if "Use SVN/Git revisions" is on.
     *
     * @param path Path of the file.
     */
    void onSaved(const QString &path);

    QHash<QString, QString> m_roots;   ///< dir -> working copy root ("" = none)
    QSet<QString> m_reloading;         ///< files reloaded after an update: not commits
};
