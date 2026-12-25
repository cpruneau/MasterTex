/**
 * @file Vcs.cpp
 * @brief Implementation of the version control commands.
 */

#include "Vcs.h"

#include "DocumentManager.h"
#include "Preferences.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSplitter>
#include <QStandardPaths>
#include <QSyntaxHighlighter>
#include <QTextDocument>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QXmlStreamReader>

namespace {

/**
 * @brief Writes the helper that git and ssh call for a user name, password or passphrase.
 *
 * @return Path of the script. It holds no secrets; it prints environment variables.
 */
QString askpassScript()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir().mkpath(dir);
    const QString path = dir + "/askpass.sh";
    const QByteArray script =
        "#!/bin/sh\n"
        "# MasterTex: answers git/ssh prompts with the credentials from Preferences > SVN/GIT\n"
        "case \"$1\" in\n"
        "  *[Uu]sername*) printf '%s\\n' \"$MASTERTEX_VCS_USER\" ;;\n"
        "  *[Pp]assphrase*|*[Pp]asskey*) printf '%s\\n' \"$MASTERTEX_VCS_PASSKEY\" ;;\n"
        "  *) printf '%s\\n' \"$MASTERTEX_VCS_PASSWORD\" ;;\n"
        "esac\n";
    QFile f(path);
    if (!f.exists() || f.size() != script.size()) {
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            f.write(script);
            f.close();
        }
        f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    }
    return path;
}

/**
 * @brief Tells from Git's output that there was nothing to commit.
 *
 * @param out Output of `git commit`.
 */
bool nothingToCommit(const QString &out)
{
    return out.contains("nothing to commit") || out.contains("no changes added to commit")
           || out.contains("nothing added to commit");
}

/** @brief Colors for diff output in the history dialog. */
class DiffHighlighter : public QSyntaxHighlighter {
public:
    using QSyntaxHighlighter::QSyntaxHighlighter;
protected:
    /**
     * @brief Colors one line of a diff.
     *
     * @param t Text of the line.
     */
    void highlightBlock(const QString &t) override
    {
        QTextCharFormat f;
        if (t.startsWith("+++") || t.startsWith("---") || t.startsWith("diff ") || t.startsWith("index ")) f.setFontWeight(QFont::Bold);
        else if (t.startsWith('+')) f.setForeground(QColor("#1a7f37")), f.setBackground(QColor(26, 127, 55, 30));
        else if (t.startsWith('-')) f.setForeground(QColor("#cf222e")), f.setBackground(QColor(207, 34, 46, 30));
        else if (t.startsWith("@@")) f.setForeground(QColor("#0969da"));
        else return;
        setFormat(0, int(t.size()), f);
    }
};

} // namespace

Vcs *Vcs::instance()
{
    static Vcs *v = new Vcs;
    return v;
}

Vcs::Vcs(QObject *parent) : QObject(parent)
{
    connect(DocumentManager::instance(), &DocumentManager::documentSaved, this, &Vcs::onSaved);
}

Vcs::Kind Vcs::kind()
{
    return Prefs::text(Prefs::VcsKind) == "svn" ? Kind::Svn : Kind::Git;
}

QString Vcs::kindName()
{
    return kind() == Kind::Svn ? QStringLiteral("SVN") : QStringLiteral("Git");
}

QString Vcs::program() const
{
    return Prefs::findProgram(kind() == Kind::Svn ? "svn" : "git");
}

QStringList Vcs::credentialArgs(QByteArray *stdinData) const
{
    QStringList a{"--non-interactive"};
    const QString user = Prefs::text(Prefs::VcsUser);
    if (!user.isEmpty()) a << "--username" << user;
    const QString pass = Secrets::read(Secrets::VcsPassword);
    if (!pass.isEmpty()) {
        a << "--password-from-stdin";   // keeps it off the command line
        *stdinData = pass.toUtf8() + '\n';
    }
    return a;
}

Vcs::Result Vcs::runSync(const QStringList &args, const QString &dir, int timeoutMs)
{
    const QString prog = program();
    if (prog.isEmpty()) return {false, tr("%1 was not found. Add its folder in Preferences > Build > Extra search path.").arg(kind() == Kind::Svn ? "svn" : "git")};
    QProcess p;
    p.setWorkingDirectory(dir);
    p.setProcessChannelMode(QProcess::MergedChannels);
    QProcessEnvironment env = Prefs::environment();
    env.insert("GIT_TERMINAL_PROMPT", "0");
    env.insert("LC_ALL", "C");
    p.setProcessEnvironment(env);
    QStringList a = args;
    if (kind() == Kind::Svn) a << "--non-interactive";
    p.start(prog, a);
    if (!p.waitForFinished(timeoutMs)) {
        p.kill();
        p.waitForFinished(1000);
        return {false, tr("%1 did not answer.").arg(QFileInfo(prog).fileName())};
    }
    return {p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0, QString::fromUtf8(p.readAll())};
}

void Vcs::run(const QStringList &args, const QString &dir, Callback done, bool network)
{
    const QString prog = program();
    if (prog.isEmpty()) {
        if (done) done({false, tr("%1 was not found. Add its folder in Preferences > Build > Extra search path.").arg(kind() == Kind::Svn ? "svn" : "git")});
        return;
    }
    auto *p = new QProcess(this);
    p->setWorkingDirectory(dir);
    p->setProcessChannelMode(QProcess::MergedChannels);
    QProcessEnvironment env = Prefs::environment();
    env.insert("LC_ALL", "C");
    QStringList a = args;
    QByteArray input;
    if (kind() == Kind::Git) {
        env.insert("GIT_TERMINAL_PROMPT", "0");
        if (network) {
            const QString user = Prefs::text(Prefs::VcsUser);
            const QString pass = Secrets::read(Secrets::VcsPassword);
            const QString key = Secrets::read(Secrets::VcsPasskey);
            if (!user.isEmpty() || !pass.isEmpty() || !key.isEmpty()) {
                const QString helper = askpassScript();
                env.insert("GIT_ASKPASS", helper);
                env.insert("SSH_ASKPASS", helper);
                env.insert("SSH_ASKPASS_REQUIRE", "force");
                env.insert("MASTERTEX_VCS_USER", user);
                env.insert("MASTERTEX_VCS_PASSWORD", pass);
                env.insert("MASTERTEX_VCS_PASSKEY", key);
            }
        }
    } else {
        a << (network ? credentialArgs(&input) : QStringList{"--non-interactive"});
    }
    p->setProcessEnvironment(env);
    auto *timeout = new QTimer(p);
    timeout->setSingleShot(true);
    connect(timeout, &QTimer::timeout, p, [p]() { p->kill(); });
    connect(p, &QProcess::finished, this, [p, done](int code, QProcess::ExitStatus st) {
        Result r{st == QProcess::NormalExit && code == 0, QString::fromUtf8(p->readAll())};
        p->deleteLater();
        if (done) done(r);
    });
    connect(p, &QProcess::errorOccurred, this, [p, done, prog](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart) return;
        p->deleteLater();
        if (done) done({false, tr("Could not start %1").arg(prog)});
    });
    timeout->start(network ? 180000 : 60000);
    p->start(prog, a);
    if (!input.isEmpty()) p->write(input);
    p->closeWriteChannel();
}

QString Vcs::workingCopy(const QString &path)
{
    const QFileInfo fi(path);
    const QString dir = fi.isDir() ? fi.absoluteFilePath() : fi.absolutePath();
    const QString key = kindName() + '|' + dir;
    auto it = m_roots.constFind(key);
    if (it != m_roots.constEnd()) return *it;
    QString root;
    if (QFileInfo(dir).isDir() && !program().isEmpty()) {
        const Result r = kind() == Kind::Git ? runSync({"rev-parse", "--show-toplevel"}, dir, 5000)
                                             : runSync({"info", "--show-item", "wc-root", "."}, dir, 5000);
        if (r.ok) root = QDir::cleanPath(r.output.trimmed());
    }
    m_roots.insert(key, root);
    return root;
}

void Vcs::onSaved(const QString &path)
{
    if (!Prefs::flag(Prefs::VcsRevisions) || m_reloading.contains(path)) return;
    const QString root = workingCopy(path);
    if (root.isEmpty()) return;
    const QString rel = QDir(root).relativeFilePath(path);
    commitFile(path, tr("MasterTex: saved %1").arg(rel), [this, rel](const Result &r) {
        if (r.ok) emit message(tr("%1: committed %2").arg(kindName(), rel), false);
        else emit message(tr("%1 could not commit %2:\n%3").arg(kindName(), rel, r.output.trimmed()), true);
    });
}

void Vcs::commitFile(const QString &file, const QString &message, Callback done)
{
    const QString root = workingCopy(file);
    if (root.isEmpty()) {
        if (done) done({false, tr("%1 is not in a %2 working copy.").arg(QFileInfo(file).fileName(), kindName())});
        return;
    }
    const QString rel = QDir(root).relativeFilePath(file);
    if (kind() == Kind::Git) {
        run({"add", "--", rel}, root, [this, root, rel, message, done](const Result &added) {
            if (!added.ok) { if (done) done(added); return; }
            QStringList args;
            if (runSync({"config", "--get", "user.email"}, root, 5000).output.trimmed().isEmpty()) {
                const QString name = Prefs::text(Prefs::VcsUser).isEmpty() ? QString("MasterTex") : Prefs::text(Prefs::VcsUser);
                args << "-c" << "user.name=" + name << "-c" << "user.email=" + name + "@localhost";
            }
            args << "commit" << "-m" << message << "--" << rel;
            run(args, root, [done](const Result &r) {
                if (!done) return;
                if (!r.ok && nothingToCommit(r.output)) done({true, tr("No changes.")});
                else done(r);
            });
        });
    } else {
        run({"add", "--force", "--parents", rel}, root, [this, root, rel, message, done](const Result &) {
            run({"commit", "-m", message, rel}, root, done, true);
        });
    }
}

void Vcs::commitAll(const QString &root, const QString &message, Callback done)
{
    if (kind() == Kind::Git) {
        run({"add", "-A"}, root, [this, root, message, done](const Result &added) {
            if (!added.ok) { if (done) done(added); return; }
            QStringList args;
            if (runSync({"config", "--get", "user.email"}, root, 5000).output.trimmed().isEmpty()) {
                const QString name = Prefs::text(Prefs::VcsUser).isEmpty() ? QString("MasterTex") : Prefs::text(Prefs::VcsUser);
                args << "-c" << "user.name=" + name << "-c" << "user.email=" + name + "@localhost";
            }
            args << "commit" << "-m" << message;
            run(args, root, [done](const Result &r) {
                if (!done) return;
                if (!r.ok && nothingToCommit(r.output)) done({true, tr("Nothing to commit: no changes.")});
                else done(r);
            });
        });
    } else {
        run({"add", "--force", "."}, root, [this, root, message, done](const Result &) {
            run({"commit", "-m", message}, root, done, true);
        });
    }
}

void Vcs::update(const QString &root, Callback done)
{
    const QStringList args = kind() == Kind::Git ? QStringList{"pull", "--ff-only"} : QStringList{"update"};
    run(args, root, [this, root, done](const Result &r) {
        if (r.ok) {
            // Show the new text in open files that have no unsaved changes.
            auto *docs = DocumentManager::instance();
            for (const QString &path : docs->openPaths()) {
                if (!path.startsWith(root + "/")) continue;
                QTextDocument *doc = docs->find(path);
                if (!doc || doc->isModified()) continue;
                QFile f(path);
                if (!f.open(QIODevice::ReadOnly)) continue;
                if (QString::fromUtf8(f.readAll()) == doc->toPlainText()) continue;
                m_reloading.insert(path);
                docs->reloadFromDisk(path);
                m_reloading.remove(path);
            }
        }
        if (done) done(r);
    }, true);
}

void Vcs::push(const QString &root, Callback done)
{
    if (kind() == Kind::Svn) {
        if (done) done({true, tr("With Subversion every commit already goes to the server.")});
        return;
    }
    QStringList remotes = runSync({"remote"}, root, 5000).output.split('\n', Qt::SkipEmptyParts);
    if (remotes.isEmpty()) {
        const QString server = Prefs::text(Prefs::VcsServer).trimmed();
        if (server.isEmpty()) {
            if (done) done({false, tr("This repository has no server yet. Set the server address in Preferences > SVN/GIT.")});
            return;
        }
        const Result added = runSync({"remote", "add", "origin", server}, root, 5000);
        if (!added.ok) { if (done) done(added); return; }
        remotes << "origin";
    }
    const QString remote = remotes.contains("origin") ? QString("origin") : remotes.first().trimmed();
    run({"push", "-u", remote, "HEAD"}, root, done, true);
}

bool Vcs::init(const QString &dir, QString *error)
{
    if (kind() == Kind::Svn) {
        *error = tr("A Subversion working copy is made by checking out from the server (svn checkout URL folder).");
        return false;
    }
    Result r = runSync({"init"}, dir);
    if (!r.ok) { *error = r.output; return false; }
    const QString server = Prefs::text(Prefs::VcsServer).trimmed();
    if (!server.isEmpty()) runSync({"remote", "add", "origin", server}, dir, 5000);
    m_roots.clear();
    return true;
}

QString Vcs::status(const QString &root)
{
    const Result r = kind() == Kind::Git ? runSync({"status", "--short", "--branch"}, root) : runSync({"status"}, root);
    return r.output.trimmed().isEmpty() ? tr("No local changes.") : r.output;
}

QList<Vcs::Revision> Vcs::history(const QString &file)
{
    QList<Revision> out;
    const QString dir = QFileInfo(file).absolutePath();
    const QString name = QFileInfo(file).fileName();
    if (kind() == Kind::Git) {
        const Result r = runSync({"log", "--follow", "-n", "300", "--date=format:%Y-%m-%d %H:%M",
                                  "--format=%h%x1f%ad%x1f%an%x1f%s", "--", name}, dir);
        if (!r.ok) return out;
        for (const QString &line : r.output.split('\n', Qt::SkipEmptyParts)) {
            const QStringList f = line.split(QChar(0x1f));
            if (f.size() >= 4) out << Revision{f[0], f[1], f[2], f.mid(3).join(' ')};
        }
    } else {
        const Result r = runSync({"log", "--xml", "-l", "300", name}, dir, 30000);
        if (!r.ok) return out;
        QXmlStreamReader xml(r.output);
        Revision rev;
        while (!xml.atEnd()) {
            xml.readNext();
            if (xml.isStartElement()) {
                if (xml.name() == QLatin1String("logentry")) rev = Revision{"r" + xml.attributes().value("revision").toString(), {}, {}, {}};
                else if (xml.name() == QLatin1String("author")) rev.author = xml.readElementText();
                else if (xml.name() == QLatin1String("date")) rev.date = xml.readElementText().left(16).replace('T', ' ');
                else if (xml.name() == QLatin1String("msg")) rev.message = xml.readElementText().simplified();
            } else if (xml.isEndElement() && xml.name() == QLatin1String("logentry")) {
                out << rev;
            }
        }
    }
    return out;
}

QString Vcs::changeOf(const QString &file, const QString &revision)
{
    const QString dir = QFileInfo(file).absolutePath();
    const QString name = QFileInfo(file).fileName();
    const Result r = kind() == Kind::Git ? runSync({"show", "--format=%H%n%an, %ad%n%n%B", revision, "--", name}, dir)
                                         : runSync({"diff", "-c", revision.mid(1), name}, dir, 30000);
    return r.output;
}

QString Vcs::diffToCurrent(const QString &file, const QString &revision)
{
    const QString dir = QFileInfo(file).absolutePath();
    const QString name = QFileInfo(file).fileName();
    const Result r = kind() == Kind::Git ? runSync({"diff", revision, "--", name}, dir)
                                         : runSync({"diff", "-r", revision.mid(1), name}, dir, 30000);
    return r.output.isEmpty() ? tr("The saved file is the same as in %1.").arg(revision) : r.output;
}

QString Vcs::fileAt(const QString &file, const QString &revision, bool *ok)
{
    const QString dir = QFileInfo(file).absolutePath();
    const QString name = QFileInfo(file).fileName();
    const Result r = kind() == Kind::Git ? runSync({"show", revision + ":./" + name}, dir)
                                         : runSync({"cat", "-r", revision.mid(1), name}, dir, 30000);
    *ok = r.ok;
    return r.output;
}

void Vcs::showHistory(QWidget *parent, const QString &file, std::function<void(const QString &)> restore)
{
    const QList<Revision> revs = history(file);
    if (revs.isEmpty()) {
        QMessageBox::information(parent, tr("File History"),
                                 tr("%1 has no %2 history.\n\nIs the file committed? (Tools > Version Control > Commit All…)")
                                     .arg(QFileInfo(file).fileName(), kindName()));
        return;
    }
    QDialog dlg(parent);
    dlg.setWindowTitle(tr("History of %1").arg(QFileInfo(file).fileName()));
    dlg.resize(900, 640);
    auto *lay = new QVBoxLayout(&dlg);
    auto *split = new QSplitter(Qt::Vertical);
    auto *list = new QTreeWidget;
    list->setHeaderLabels({tr("Revision"), tr("Date"), tr("Author"), tr("Message")});
    list->setRootIsDecorated(false);
    list->header()->setSectionResizeMode(3, QHeaderView::Stretch);
    for (const Revision &r : revs) new QTreeWidgetItem(list, {r.id, r.date, r.author, r.message});
    for (int c = 0; c < 3; ++c) list->resizeColumnToContents(c);
    auto *view = new QPlainTextEdit;
    view->setReadOnly(true);
    view->setLineWrapMode(QPlainTextEdit::NoWrap);
    view->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    new DiffHighlighter(view->document());
    split->addWidget(list);
    split->addWidget(view);
    split->setStretchFactor(1, 2);
    lay->addWidget(split, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    QPushButton *change = buttons->addButton(tr("Changes in This Revision"), QDialogButtonBox::ActionRole);
    QPushButton *compare = buttons->addButton(tr("Compare with Saved File"), QDialogButtonBox::ActionRole);
    QPushButton *restoreBtn = buttons->addButton(tr("Restore This Version…"), QDialogButtonBox::ActionRole);
    lay->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    auto current = [list]() { return list->currentItem() ? list->currentItem()->text(0) : QString(); };
    connect(list, &QTreeWidget::currentItemChanged, &dlg, [this, view, file, current]() {
        if (!current().isEmpty()) view->setPlainText(changeOf(file, current()));
    });
    connect(change, &QPushButton::clicked, &dlg, [this, view, file, current]() {
        if (!current().isEmpty()) view->setPlainText(changeOf(file, current()));
    });
    connect(compare, &QPushButton::clicked, &dlg, [this, view, file, current]() {
        if (!current().isEmpty()) view->setPlainText(diffToCurrent(file, current()));
    });
    connect(restoreBtn, &QPushButton::clicked, &dlg, [this, &dlg, file, current, restore]() {
        const QString rev = current();
        if (rev.isEmpty()) return;
        if (QMessageBox::question(&dlg, tr("Restore Version"),
                                  tr("Replace the text of %1 in the editor with revision %2?\n\n"
                                     "Nothing is saved yet, and Edit > Undo brings the current text back.")
                                      .arg(QFileInfo(file).fileName(), rev))
            != QMessageBox::Yes)
            return;
        bool ok = false;
        const QString text = fileAt(file, rev, &ok);
        if (!ok) {
            QMessageBox::warning(&dlg, tr("Restore Version"), text);
            return;
        }
        restore(text);
        dlg.accept();
    });
    list->setCurrentItem(list->topLevelItem(0));
    dlg.exec();
}
