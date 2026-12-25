#pragma once

/**
 * @file MathPreview.h
 * @brief Renders a piece of math to a PNG for the editor's tooltip (Preferences > Completion >
 *        Tooltip preview of math and images).
 *
 * The math is typeset with the project's own preamble (so its macros work) in a small standalone
 * document, in the background; if that fails, a minimal preamble with amsmath and the project's
 * one-line \\newcommand definitions is tried. Results are cached for the session.
 */

#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>

class QProcess;

/** @brief Renders formulas in the background, one at a time, and caches the images. */
class MathPreview : public QObject {
    Q_OBJECT
public:
    /** @brief The application's preview renderer. */
    static MathPreview *instance();

    /**
     * @brief The image of a formula, rendered in the background if it is not cached.
     *
     * When the image is not ready, rendering starts and ready() follows.
     *
     * @param math The formula as written.
     * @param environment "" for inline math, "\\[" for display math, otherwise the environment name
     *        (align, equation …).
     * @param texFile The file it comes from; it leads to the project and its preamble.
     * @param[out] key Identifies the request in ready().
     * @param[out] error Set when the formula could not be rendered.
     * @return Path of the PNG, or an empty string if it is not ready or failed.
     */
    QString image(const QString &math, const QString &environment, const QString &texFile,
                  QString *key, QString *error);

    /**
     * @brief An image of a figure file, for \\includegraphics tooltips.
     *
     * The first page of a PDF is rendered to a cached PNG; a bitmap is returned as it is.
     *
     * @param path Path of the figure.
     * @param maxWidth Width of the tooltip in pixels; a PDF is rendered at up to twice this width,
     *        for sharp screens.
     * @param[out] error Reason of a failure.
     * @return Path of an image Qt can show, or an empty string.
     */
    static QString figureImage(const QString &path, int maxWidth, QString *error);

signals:
    /**
     * @brief A request has finished, successfully or not; call image() again.
     *
     * @param key The key image() gave.
     */
    void ready(const QString &key);

private:
    using QObject::QObject;
    /** @brief One formula to render. */
    struct Job {
        QString key;
        QString body;           ///< document body
        QString preamble;
        QString fallbackPreamble;
        QString texinputs;
        bool fallback = false;
    };

    /**
     * @brief Writes the document of a job and starts LaTeX on it.
     *
     * @param job Job to run.
     */
    void start(const Job &job);

    /**
     * @brief Converts the result, tries the fallback preamble if LaTeX failed, then starts the next
     *        job.
     *
     * @param ok True if LaTeX succeeded.
     */
    void finished(bool ok);
    /** @brief Folder for the temporary files, in the application's cache. */
    QString workDir() const;

    QHash<QString, QString> m_done;     ///< key -> png
    QHash<QString, QString> m_failed;   ///< key -> message
    QSet<QString> m_running;
    Job m_current;
    Job m_queued;                        ///< only the newest request waits
    bool m_hasQueued = false;
    QProcess *m_proc = nullptr;
};
