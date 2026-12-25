/**
 * @file HubMain.cpp
 * @brief The mastertex-hub program: the always-on hub of a MasterTex live session.
 *
 * @verbatim
 *   mastertex-hub --project /srv/books/HEP [--port 7799] [--master main.tex]
 *                 [--data /var/lib/mastertex/HEP] [--no-write] [--listen 0.0.0.0]
 * @endverbatim
 *
 * It shares the project folder: collaborators join with Collaborate > Join Live Session in
 * MasterTex, using this machine's address. Merged text is written back into the project folder
 * (unless --no-write), so the server always has a plain, up-to-date copy you can commit to Git.
 *
 * Phase 1: no authentication or encryption. Run it on a trusted network, or behind a VPN / SSH
 * tunnel.
 */

#include "LiveHub.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDateTime>
#include <QTextStream>
#include <csignal>

/**
 * @brief Reads the options, starts the hub and runs until it is interrupted.
 *
 * @param argc Number of arguments.
 * @param argv Arguments.
 * @return 0 on a normal end, 1 if the hub could not start, 2 if --project is missing.
 */
int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName("mastertex-hub");
    QCoreApplication::setApplicationVersion("0.1");

    QCommandLineParser p;
    p.setApplicationDescription("Hub for MasterTex live collaboration.");
    p.addHelpOption();
    p.addVersionOption();
    QCommandLineOption project({"p", "project"}, "Project folder to share (required).", "folder");
    QCommandLineOption port("port", "TCP port (default 7799).", "port", QString::number(Live::kDefaultPort));
    QCommandLineOption master("master", "Master .tex file, relative to the project (found automatically).", "file");
    QCommandLineOption data("data", "Folder for the hub's state (default <project>/.mastertex-live/hub).", "folder");
    QCommandLineOption noWrite("no-write", "Don't write merged text back into the project folder.");
    QCommandLineOption listen("listen", "Address to listen on (default: all).", "address");
    p.addOptions({project, port, master, data, noWrite, listen});
    p.process(app);

    QTextStream out(stdout);
    if (!p.isSet(project)) {
        out << "mastertex-hub: --project is required (see --help)\n";
        return 2;
    }
    LiveHub::Options o;
    o.projectDir = p.value(project);
    o.port = quint16(p.value(port).toUInt());
    o.masterFile = p.value(master);
    o.dataDir = p.value(data);
    o.writeFiles = !p.isSet(noWrite);
    if (p.isSet(listen)) o.address = QHostAddress(p.value(listen));

    LiveHub hub;
    QObject::connect(&hub, &LiveHub::log, [&out](const QString &line) {
        out << QDateTime::currentDateTime().toString(Qt::ISODate) << "  " << line << "\n";
        out.flush();
    });
    QString error;
    if (!hub.start(o, &error)) {
        out << "mastertex-hub: " << error << "\n";
        return 1;
    }
    for (const QString &a : LiveHub::localAddresses())
        out << "  join with: " << a << ":" << hub.port() << "\n";
    out.flush();

    // Ctrl-C / kill: save the state before leaving.
    std::signal(SIGINT, [](int) { QCoreApplication::quit(); });
    std::signal(SIGTERM, [](int) { QCoreApplication::quit(); });
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &hub, [&hub]() { hub.saveNow(); });
    return app.exec();
}
