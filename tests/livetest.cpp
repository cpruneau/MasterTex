/**
 * @file livetest.cpp
 * @brief Tests of live collaboration: syncing, simultaneous edits, own-edit undo, offline merging,
 *        hosting and hub restart.
 */

#include "LiveSession.h"
#include "LiveHub.h"
#include "LiveDoc.h"
#include "LiveProtocol.h"
#include "DocumentManager.h"
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTextCursor>
#include <QTextDocument>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>

static int fails = 0, checks = 0;
#define CHECK(c, msg) do { ++checks; if (!(c)) { ++fails; std::printf("FAIL: %s (line %d)\n", msg, __LINE__); } else std::printf("ok: %s\n", msg); } while (0)

/**
 * @brief Processes events until a condition holds.
 *
 * @param cond Condition.
 * @param ms Longest wait in milliseconds.
 * @return False if the time ran out.
 */
static bool waitFor(std::function<bool()> cond, int ms = 8000)
{
    QElapsedTimer t; t.start();
    while (!cond()) {
        if (t.elapsed() > ms) return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return true;
}
/**
 * @brief Processes events for a while.
 *
 * @param ms Duration in milliseconds.
 */
static void pump(int ms) { QElapsedTimer t; t.start(); while (t.elapsed() < ms) QCoreApplication::processEvents(QEventLoop::AllEvents, 20); }
/**
 * @brief Writes a file, creating its folder.
 *
 * @param p Path.
 * @param d Content.
 */
static void write(const QString &p, const QByteArray &d) { QDir().mkpath(QFileInfo(p).path()); QFile f(p); f.open(QIODevice::WriteOnly); f.write(d); }
/**
 * @brief Reads a file.
 *
 * @param p Path.
 */
static QByteArray read(const QString &p) { QFile f(p); f.open(QIODevice::ReadOnly); return f.readAll(); }

/** @brief A second peer that speaks the protocol directly. */
struct RawPeer : QObject {
    QTcpSocket sock;
    QByteArray buf;
    std::map<QString, std::shared_ptr<LiveDoc>> docs;
    QString master, project;
    QList<Live::FileEntry> files;
    QStringList peers;
    bool welcomed = false;
    /**
     * @brief Connects to a hub on this machine and introduces itself.
     *
     * @param port TCP port.
     * @param name Name shown to the others.
     */
    void connectTo(quint16 port, const QString &name) {
        connect(&sock, &QTcpSocket::readyRead, this, [this]() { buf += sock.readAll(); QList<QByteArray> fr; Live::takeFrames(&buf, &fr); for (auto &f : fr) handle(f); });
        sock.connectToHost("127.0.0.1", port);
        sock.waitForConnected(3000);
        sock.write(Live::frame(Live::Msg::Hello, Live::kProtocolVersion, name, quint64(4242)));
    }
    /**
     * @brief Handles one message.
     *
     * @param bytes The message.
     */
    void handle(const QByteArray &bytes) {
        QDataStream in(bytes); in.setVersion(QDataStream::Qt_6_0);
        quint8 t; in >> t;
        switch (Live::Msg(t)) {
        case Live::Msg::Welcome:
            in >> project >> master >> files;
            for (auto &e : files) if (Live::isTextFile(e.path)) {
                docs[e.path] = std::make_shared<LiveDoc>();
                sock.write(Live::frame(Live::Msg::Sync1, e.path, docs[e.path]->stateVector()));
            }
            welcomed = true; break;
        case Live::Msg::Sync1: { QString p; QByteArray sv; in >> p >> sv; if (docs.count(p)) sock.write(Live::frame(Live::Msg::Sync2, p, docs[p]->diff(sv))); break; }
        case Live::Msg::Sync2: case Live::Msg::Update: { QString p; QByteArray u; in >> p >> u; if (docs.count(p)) docs[p]->applyUpdate(u); break; }
        case Live::Msg::Peers: in >> peers; break;
        default: break;
        }
    }
    /**
     * @brief Makes a local edit and sends it.
     *
     * @param p File path.
     * @param pos Start of the range.
     * @param removed Characters to remove.
     * @param ins Text to insert.
     */
    void edit(const QString &p, int pos, int removed, const QString &ins) {
        sock.write(Live::frame(Live::Msg::Update, p, docs[p]->replace(pos, removed, ins)));
    }
    /**
     * @brief The text of a shared file.
     *
     * @param p File path.
     */
    QString text(const QString &p) { return docs.count(p) ? docs[p]->text() : QString(); }
};

/**
 * @brief Runs the checks.
 *
 * @param argc Number of arguments.
 * @param argv Arguments.
 * @return 0 if every check passed.
 */
int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    QTemporaryDir tmp;
    const QString proj = tmp.path() + "/Book";
    const QByteArray mainTex = "\\documentclass{book}\n\\begin{document}\nHello world.\n\\input{chap}\n\\end{document}\n";
    write(proj + "/main.tex", mainTex);
    write(proj + "/chap.tex", "Chapter text with é and 😀 here.\n");
    QByteArray png(70000, '\0'); for (int i = 0; i < png.size(); ++i) png[i] = char(i * 7);
    write(proj + "/figs/plot.png", png);
    write(proj + "/main.pdf", "pdf");

    LiveHub::Options ho; ho.projectDir = proj; ho.port = 17991;
    auto hub = std::make_unique<LiveHub>();
    QString err;
    CHECK(hub->start(ho, &err), "hub starts");
    CHECK(hub->masterFile() == "main.tex", "hub finds the master file");

    auto *s = LiveSession::instance();
    QString readyMaster;
    QObject::connect(s, &LiveSession::ready, [&](const QString &m) { readyMaster = m; });
    LiveSession::JoinOptions jo; jo.host = "127.0.0.1"; jo.port = 17991; jo.name = "Alice"; jo.folder = tmp.path() + "/alice";
    s->join(jo);
    CHECK(waitFor([&]() { return !readyMaster.isEmpty(); }), "session becomes ready");
    const QString root = tmp.path() + "/alice/Book";
    CHECK(QFileInfo(readyMaster) == QFileInfo(root + "/main.tex"), "ready reports the mirrored master");
    CHECK(read(root + "/main.tex") == mainTex, "main.tex mirrored");
    CHECK(read(root + "/figs/plot.png") == png, "figure downloaded intact");
    CHECK(read(root + "/chap.tex") == read(proj + "/chap.tex"), "UTF-8 / emoji file mirrored");
    CHECK(!QFile::exists(root + "/main.pdf"), "build product not shared");
    CHECK(s->state() == LiveSession::State::Online, "state is Online");

    RawPeer bob; bob.connectTo(17991, "Bob");
    CHECK(waitFor([&]() { return bob.welcomed && bob.text("main.tex") == QString::fromUtf8(mainTex); }), "second peer syncs");
    CHECK(waitFor([&]() { return s->peers().contains("Bob") && s->peers().contains("Alice"); }), "peer list reaches the session");

    QTextDocument *doc = DocumentManager::instance()->acquire(root + "/main.tex", &err);
    CHECK(doc && s->isLive(doc), "opened document is bound to the session");

    // Alice types.
    QTextCursor c(doc);
    c.setPosition(doc->toPlainText().indexOf("world"));
    c.insertText("big ");
    CHECK(waitFor([&]() { return bob.text("main.tex") == doc->toPlainText(); }), "local typing reaches the other peer");

    // Bob replaces and deletes.
    int at = bob.text("main.tex").indexOf("Hello");
    bob.edit("main.tex", at, 5, "Goodbye");
    CHECK(waitFor([&]() { return doc->toPlainText().contains("Goodbye big world"); }), "remote replacement shows in the editor");
    at = bob.text("main.tex").indexOf("big ");
    bob.edit("main.tex", at, 4, "");
    CHECK(waitFor([&]() { return doc->toPlainText().contains("Goodbye world."); }), "remote pure deletion shows in the editor");
    CHECK(hub->text("main.tex") == doc->toPlainText(), "hub agrees");

    // Concurrent edits at the same time.
    QTextCursor c2(doc); c2.setPosition(doc->toPlainText().indexOf("world")); c2.insertText("ALICE ");
    bob.edit("main.tex", bob.text("main.tex").indexOf("world"), 0, "BOB ");
    CHECK(waitFor([&]() { return bob.text("main.tex") == doc->toPlainText() && hub->text("main.tex") == doc->toPlainText()
                                 && doc->toPlainText().contains("ALICE") && doc->toPlainText().contains("BOB"); }),
          "concurrent edits converge everywhere");

    // Undo reverts only Alice's own edit.
    pump(700);   // close the undo step
    int caret = -1;
    CHECK(s->undo(doc, &caret), "live undo handled");
    CHECK(!doc->toPlainText().contains("ALICE") && doc->toPlainText().contains("BOB"), "undo removes own edit, keeps the other's");
    CHECK(waitFor([&]() { return bob.text("main.tex") == doc->toPlainText(); }), "undo propagates");
    CHECK(s->redo(doc, &caret) && doc->toPlainText().contains("ALICE"), "redo restores own edit");

    // Auto-write of the mirror.
    CHECK(waitFor([&]() { return QString::fromUtf8(read(root + "/main.tex")) == doc->toPlainText(); }, 5000), "mirror file written automatically");
    CHECK(!doc->isModified(), "document marked saved after auto-write");
    CHECK(read(proj + "/main.tex") == mainTex, "hub with writeFiles=false leaves the project files alone");

    // A file not open in the editor: Bob edits chap.tex, Alice's copy on disk follows.
    bob.edit("chap.tex", 0, 7, "Kapitel");
    CHECK(waitFor([&]() { return read(root + "/chap.tex").startsWith("Kapitel text"); }, 5000), "closed file updated on disk");

    // Hub goes down; Alice edits offline; hub comes back from its saved state.
    hub->saveNow();
    hub.reset();
    CHECK(waitFor([&]() { return s->state() == LiveSession::State::Reconnecting; }), "session notices the hub is gone");
    QTextCursor c3(doc); c3.movePosition(QTextCursor::End); c3.insertText("% offline line\n");
    pump(300);
    hub = std::make_unique<LiveHub>();
    CHECK(hub->start(ho, &err), "hub restarts from saved state");
    CHECK(hub->text("main.tex").contains("BOB") && hub->text("chap.tex").startsWith("Kapitel"), "hub kept the session's edits");
    CHECK(waitFor([&]() { return s->state() == LiveSession::State::Online; }, 10000), "session reconnects");
    CHECK(waitFor([&]() { return hub->text("main.tex") == doc->toPlainText() && doc->toPlainText().endsWith("% offline line\n"); }),
          "offline edit merged after reconnect");

    const QString sessionMain = doc->toPlainText();
    s->leave();
    CHECK(s->state() == LiveSession::State::Off && !s->isLive(doc), "leave unbinds");
    hub.reset();

    // Hosting from the app: the host edits its own project folder.
    {
        const QString hp = tmp.path() + "/Hosted";
        write(hp + "/main.tex", "\\documentclass{article}\n\\begin{document}\nHost text.\n\\end{document}\n");
        QTextDocument *hd = DocumentManager::instance()->acquire(hp + "/main.tex", &err);
        readyMaster.clear();
        LiveHub::Options o; o.projectDir = hp; o.port = 17993;
        CHECK(s->host(o, "Host", &err), "host starts a session");
        CHECK(waitFor([&]() { return !readyMaster.isEmpty() && s->isLive(hd); }), "host's open document joins the session");
        CHECK(QFileInfo(readyMaster) == QFileInfo(hp + "/main.tex") && s->isHosting(), "host works in its own project folder");
        RawPeer dan; dan.connectTo(17993, "Dan");
        CHECK(waitFor([&]() { return dan.text("main.tex") == hd->toPlainText(); }), "guest receives the host's project");
        dan.edit("main.tex", dan.text("main.tex").indexOf("Host"), 4, "Guest");
        CHECK(waitFor([&]() { return hd->toPlainText().contains("Guest text."); }), "guest edit reaches the host's editor");
        CHECK(waitFor([&]() { return read(hp + "/main.tex").contains("Guest text."); }, 5000), "and the host's project file");
        CHECK(!QFile::exists(hp + "/Hosted"), "no mirror subfolder for the host");
        s->leave();
        CHECK(!s->isActive() && !s->isHosting(), "leaving stops hosting");
    }

    // Someone edits a file outside the session while the hub is down (git pull…).
    write(proj + "/chap.tex", "Rewritten on disk.\n");
    // mastertex-hub command-line smoke test.
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(QCoreApplication::applicationDirPath() + "/mastertex-hub", {"--project", proj, "--port", "17992"});
    CHECK(waitFor([&]() { return p.readAll().size() >= 0 && p.state() == QProcess::Running; }) , "mastertex-hub runs");
    pump(500);
    RawPeer carol; carol.connectTo(17992, "Carol");
    CHECK(waitFor([&]() { return carol.welcomed && carol.text("main.tex") == sessionMain && carol.master == "main.tex"; }), "mastertex-hub resumes the session's saved state");
    CHECK(carol.text("chap.tex") == "Rewritten on disk.\n", "an outside edit on disk is taken in on restart");
    p.terminate(); p.waitForFinished(3000);
    const QString out = QString::fromUtf8(p.readAll());
    std::printf("--- hub log ---\n%s---\n", qPrintable(out));
    CHECK(out.contains("17992") && out.contains("Carol"), "hub log shows the address and who joined");

    std::printf("\n%d/%d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
