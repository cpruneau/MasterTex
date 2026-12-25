/**
 * @file MathPreview.cpp
 * @brief Implementation of the math and figure previews.
 */

#include "MathPreview.h"

#include "DocumentManager.h"
#include "LatexCommands.h"
#include "Preferences.h"
#include "Project.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>
#ifdef MASTERTEX_HAS_PDF
#include <QPdfDocument>
#endif

namespace {

/** @brief The LaTeX engine the build arguments ask for: pdflatex, xelatex or lualatex. */
QString engine()
{
    const QString args = Prefs::latexmkArguments().join(' ');
    if (args.contains("xelatex") || args.contains("-pdfxe") || args.contains("-xelatex")) return "xelatex";
    if (args.contains("lualatex") || args.contains("-pdflua") || args.contains("-lualatex")) return "lualatex";
    return "pdflatex";
}

/**
 * @brief Renders page 1 of a PDF to a PNG; scale is pixels per point.
 *
 * @param pdf PDF to read.
 * @param png Image to write.
 * @param scale Pixels per point.
 * @param maxWidth Largest width in pixels; 0 for no limit.
 * @param[out] error Reason of a failure; may be null.
 * @return False on failure. Without the Qt PDF module, only macOS can convert, with its own image
 *         tool.
 */
bool pdfToPng(const QString &pdf, const QString &png, qreal scale, int maxWidth, QString *error)
{
#ifdef MASTERTEX_HAS_PDF
    QPdfDocument doc;
    if (doc.load(pdf) != QPdfDocument::Error::None || doc.pageCount() < 1) {
        if (error) *error = QObject::tr("Cannot read %1").arg(QFileInfo(pdf).fileName());
        return false;
    }
    QSizeF size = doc.pagePointSize(0) * scale;
    if (maxWidth > 0 && size.width() > maxWidth) size *= maxWidth / size.width();
    QImage img = doc.render(0, size.toSize());
    if (img.isNull() || !img.save(png, "PNG")) {
        if (error) *error = QObject::tr("Cannot render %1").arg(QFileInfo(pdf).fileName());
        return false;
    }
    return true;
#else
    Q_UNUSED(scale);
    Q_UNUSED(maxWidth);
#ifdef Q_OS_MACOS
    // Without Qt PDF: the macOS image tool converts the first page.
    QProcess p;
    p.start("/usr/bin/sips", {"-s", "format", "png", pdf, "--out", png});
    if (p.waitForFinished(10000) && QFileInfo::exists(png)) return true;
#endif
    if (error) *error = QObject::tr("PDF previews need the Qt PDF module.");
    return false;
#endif
}

/**
 * @brief The unnumbered form of a math environment.
 *
 * @param env Environment name.
 */
QString starred(const QString &env)
{
    static const QSet<QString> numbered = {"equation", "align", "gather", "multline", "flalign", "alignat", "eqnarray"};
    return numbered.contains(env) ? env + "*" : env;
}

} // namespace

MathPreview *MathPreview::instance()
{
    static MathPreview *p = new MathPreview;
    return p;
}

QString MathPreview::workDir() const
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/mathpreview";
    QDir().mkpath(dir);
    return dir;
}

QString MathPreview::image(const QString &math, const QString &environment, const QString &texFile, QString *key,
                           QString *error)
{
    Project *project = Project::forFile(texFile);
    const QString master = project ? project->masterFile() : texFile;
    auto *docs = DocumentManager::instance();

    // The project's preamble, with a standalone class instead of its own.
    QString preamble;
    const QString masterText = docs->textFor(master);
    const int body = int(masterText.indexOf("\\begin{document}"));
    if (body > 0) {
        preamble = masterText.left(body);
        static const QRegularExpression cls(R"(\\documentclass\s*(\[[^\]]*\])?\s*\{[^}]*\})");
        static const QRegularExpression only(R"(\\includeonly\s*\{[^}]*\})");
        preamble.replace(cls, QString()).replace(only, QString());
    }
    // Fallback: amsmath and the one-line definitions of the project's commands.
    QString fallback = "\\usepackage{amsmath,amssymb}\n";
    for (const LatexCommands::UserCommand &u : LatexCommands::userCommands(project))
        if (!u.environment && u.definition.startsWith('\\') && !u.definition.contains("\\makeatletter")) {
            int depth = 0;   // keep only definitions that are complete on their line
            for (QChar c : u.definition) depth += c == '{' ? 1 : c == '}' ? -1 : 0;
            if (depth == 0) fallback += u.definition + "\n";
        }

    QString bodyText;
    if (environment.isEmpty()) bodyText = "$" + math + "$";
    else if (environment == "\\[") bodyText = "\\[" + math + "\\]";
    else bodyText = "\\begin{" + starred(environment) + "}" + math + "\\end{" + starred(environment) + "}";

    const QString k = QString::fromLatin1(
        QCryptographicHash::hash((preamble + "\n%%\n" + bodyText).toUtf8(), QCryptographicHash::Sha1).toHex().left(16));
    *key = k;
    if (m_done.contains(k)) return m_done.value(k);
    if (m_failed.contains(k)) {
        *error = m_failed.value(k);
        return QString();
    }
    if (m_running.contains(k)) return QString();

    Job job;
    job.key = k;
    job.body = bodyText;
    job.preamble = preamble.isEmpty() ? fallback : preamble;
    job.fallbackPreamble = preamble.isEmpty() ? QString() : fallback;
    job.texinputs = QFileInfo(master).absolutePath() + ":" + QFileInfo(texFile).absolutePath() + ":";
    m_running.insert(k);
    if (m_proc) {
        if (m_hasQueued) m_running.remove(m_queued.key);
        m_queued = job;
        m_hasQueued = true;
    } else {
        start(job);
    }
    return QString();
}

void MathPreview::start(const Job &job)
{
    m_current = job;
    const QString program = Prefs::findProgram(engine());
    if (program.isEmpty()) {
        m_failed.insert(job.key, tr("%1 was not found (Preferences > Build > Extra search path).").arg(engine()));
        m_running.remove(job.key);
        emit ready(job.key);
        return;
    }
    const QString dir = workDir();
    QFile tex(dir + "/" + job.key + ".tex");
    if (!tex.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        m_failed.insert(job.key, tr("Cannot write the preview file in %1").arg(dir));
        m_running.remove(job.key);
        emit ready(job.key);
        return;
    }
    const QString doc = "\\documentclass[border=3pt,varwidth=17cm]{standalone}\n"
                        + (job.fallback ? job.fallbackPreamble : job.preamble)
                        + "\n\\begin{document}\n" + job.body + "\n\\end{document}\n";
    tex.write(doc.toUtf8());
    tex.close();

    m_proc = new QProcess(this);
    QProcessEnvironment env = Prefs::environment();
    env.insert("TEXINPUTS", job.texinputs + env.value("TEXINPUTS"));
    m_proc->setProcessEnvironment(env);
    m_proc->setWorkingDirectory(dir);
    auto *timeout = new QTimer(m_proc);
    timeout->setSingleShot(true);
    connect(timeout, &QTimer::timeout, m_proc, [this]() { m_proc->kill(); });
    connect(m_proc, &QProcess::finished, this, [this](int code, QProcess::ExitStatus st) {
        finished(st == QProcess::NormalExit && code == 0);
    });
    connect(m_proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) finished(false);
    });
    timeout->start(20000);
    m_proc->start(program, {"-interaction=nonstopmode", "-halt-on-error", "-no-shell-escape", job.key + ".tex"});
}

void MathPreview::finished(bool ok)
{
    if (!m_proc) return;
    m_proc->deleteLater();
    m_proc = nullptr;
    const QString dir = workDir();
    const Job job = m_current;
    const QString pdf = dir + "/" + job.key + ".pdf";
    const QString png = dir + "/" + job.key + ".png";
    QString error;
    if (ok && pdfToPng(pdf, png, 2.6, 0, &error)) {
        m_done.insert(job.key, png);
    } else if (!job.fallback && !job.fallbackPreamble.isEmpty()) {
        Job retry = job;   // the full preamble did not work in a standalone file
        retry.fallback = true;
        start(retry);
        return;
    } else {
        if (error.isEmpty()) {
            QFile log(dir + "/" + job.key + ".log");
            QStringList lines;
            if (log.open(QIODevice::ReadOnly))
                for (const QString &l : QString::fromUtf8(log.readAll()).split('\n'))
                    if (l.startsWith('!') && lines.size() < 3) lines << l;
            error = lines.isEmpty() ? tr("LaTeX could not typeset this formula.") : lines.join('\n');
        }
        m_failed.insert(job.key, error);
    }
    for (const char *ext : {".aux", ".log", ".tex", ".pdf"}) QFile::remove(dir + "/" + job.key + ext);
    m_running.remove(job.key);
    emit ready(job.key);
    if (m_hasQueued) {
        m_hasQueued = false;
        start(m_queued);
    }
}

QString MathPreview::figureImage(const QString &path, int maxWidth, QString *error)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == "pdf") {
        const QString dir = instance()->workDir();
        const QFileInfo fi(path);
        const QString key = QString::fromLatin1(QCryptographicHash::hash(
            (path + fi.lastModified().toString(Qt::ISODate)).toUtf8(), QCryptographicHash::Sha1).toHex().left(16));
        const QString png = dir + "/fig-" + key + ".png";
        if (QFileInfo::exists(png) || pdfToPng(path, png, 2.0, maxWidth * 2, error)) return png;
        return QString();
    }
    if (QImageReader(path).canRead()) return path;
    if (error) *error = QObject::tr("No preview for .%1 files").arg(suffix);
    return QString();
}
