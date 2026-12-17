#pragma once
// MathPreview: renders a piece of math to a PNG for the editor's tooltip
// (Preferences > Completion > Tooltip preview of math and images).
//
// The math is typeset with the project's own preamble (so its macros work) in a
// small standalone document, in the background; if that fails, a minimal
// preamble with amsmath and the project's one-line \newcommand definitions is
// tried. Results are cached for the session.

#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>

class QProcess;

class MathPreview : public QObject {
    Q_OBJECT
public:
    static MathPreview *instance();

    // math: the formula as written; environment: "" for inline math, "\[" for
    // display math, otherwise the environment name (align, equation …).
    // texFile: the file it comes from (finds the project and its preamble).
    // Returns the PNG path when it is ready. Otherwise starts rendering, sets
    // *key and returns "" (ready() follows); *error is set when it failed.
    QString image(const QString &math, const QString &environment, const QString &texFile,
                  QString *key, QString *error);

    // A PDF or bitmap figure as a PNG no wider than maxWidth (for \includegraphics tooltips).
    static QString figureImage(const QString &path, int maxWidth, QString *error);

signals:
    void ready(const QString &key);

private:
    using QObject::QObject;
    struct Job {
        QString key;
        QString body;           // document body
        QString preamble;
        QString fallbackPreamble;
        QString texinputs;
        bool fallback = false;
    };
    void start(const Job &job);
    void finished(bool ok);
    QString workDir() const;

    QHash<QString, QString> m_done;     // key -> png
    QHash<QString, QString> m_failed;   // key -> message
    QSet<QString> m_running;
    Job m_current;
    Job m_queued;                        // only the newest request waits
    bool m_hasQueued = false;
    QProcess *m_proc = nullptr;
};
