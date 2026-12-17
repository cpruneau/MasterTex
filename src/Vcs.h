#pragma once
// Vcs: version control with Git or Subversion (Preferences > SVN/GIT).
//
//  - "Use SVN/Git revisions": every save of a file that is in a working copy
//    is committed, so each save becomes a revision you can go back to.
//  - Tools > Version Control: commit everything, update from / push to the
//    server, status, file history (compare and restore old versions), and
//    "Initialize Repository" for a project that has none yet.
//
// The user name, password and SSH passkey from the Preferences are handed to
// git/ssh through a small askpass helper (and to svn on its standard input);
// they are read from the Keychain each time and never written to disk.

#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <functional>

class QWidget;

class Vcs : public QObject {
    Q_OBJECT
public:
    static Vcs *instance();

    enum class Kind { Git, Svn };
    static Kind kind();
    static QString kindName();   // "Git" or "SVN"

    struct Result {
        bool ok = false;
        QString output;   // standard output and error together
    };
    using Callback = std::function<void(const Result &)>;

    // Root of the working copy holding this file or folder, or "" if none.
    QString workingCopy(const QString &path);

    // Network and commit operations run in the background.
    void commitFile(const QString &file, const QString &message, Callback done = {});
    void commitAll(const QString &root, const QString &message, Callback done = {});
    void update(const QString &root, Callback done = {});    // git pull / svn update
    void push(const QString &root, Callback done = {});      // git push (svn commits go to the server already)
    bool init(const QString &dir, QString *error);           // git init (+ origin from the Preferences)

    // Local queries, answered right away.
    QString status(const QString &root);
    struct Revision { QString id, date, author, message; };
    QList<Revision> history(const QString &file);
    QString changeOf(const QString &file, const QString &revision);      // what that revision changed
    QString diffToCurrent(const QString &file, const QString &revision); // from that revision to the file now
    QString fileAt(const QString &file, const QString &revision, bool *ok);

    // File history dialog. restore(text) replaces the document's text (undoable).
    void showHistory(QWidget *parent, const QString &file, std::function<void(const QString &)> restore);

signals:
    // Progress and results for the status bar; error = true also deserves a dialog.
    void message(const QString &text, bool error);

private:
    explicit Vcs(QObject *parent = nullptr);
    QString program() const;
    void run(const QStringList &args, const QString &dir, Callback done, bool network = false);
    Result runSync(const QStringList &args, const QString &dir, int timeoutMs = 15000);
    QStringList credentialArgs(QByteArray *stdinData) const;   // svn
    void onSaved(const QString &path);

    QHash<QString, QString> m_roots;   // dir -> working copy root ("" = none)
    QSet<QString> m_reloading;         // files reloaded after an update: not commits
};
