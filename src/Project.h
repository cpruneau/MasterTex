#pragma once

/**
 * @file Project.h
 * @brief The linked model of a multi-file LaTeX document.
 *
 * Starting from the master file it follows \\input/\\include/\\subfile/\\import, and collects
 * sectioning, floats (figures/tables with captions, labels and graphics), labels and references,
 * citations and bibliography keys. The model is rebuilt from the live editor buffers, so it
 * reflects unsaved edits, and every window that shows the project shares the same instance.
 */

#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVector>

/** @brief A place in a source file. */
struct SourceLoc {
    QString file;   ///< absolute path
    int line = 0;   ///< 1-based
};

/** @brief The kind of heading or float an outline entry stands for. */
enum class EntryKind { Part, Chapter, Section, Subsection, Subsubsection, Paragraph, Figure, Table };

/** @brief One entry of the document outline: a heading, a figure or a table. */
struct OutlineEntry {
    EntryKind kind;
    int level = 0;           ///< 0 = part ... 5 = paragraph, 10 = float
    QString title;           ///< heading title or float caption
    QString label;           ///< first \\label attached to it
    SourceLoc loc;
    QStringList graphics;    ///< as written in \\includegraphics
};

/** @brief One file of the inclusion tree, with the files it includes. */
struct IncludeNode {
    QString path;            ///< absolute path (may not exist)
    QString written;         ///< as written in the source
    SourceLoc from;          ///< where it was included
    bool exists = true;
    QVector<IncludeNode> children;
};

/** @brief How serious an Issue is. */
enum class Severity { Error, Warning, Info };

/** @brief A problem found while parsing the project, with its place in the source. */
struct Issue {
    Severity severity;
    QString message;
    SourceLoc loc;
};

/** @brief One use of an image in the document. */
struct GraphicUse {
    QString written;
    QString resolved;        ///< empty if not found
    SourceLoc loc;
};

/** @brief Everything Project::parse() learns about a document. */
struct ProjectData {
    QVector<OutlineEntry> outline;
    IncludeNode includes;
    QStringList files;                              ///< all parsed .tex files, in order
    QHash<QString, QVector<SourceLoc>> labels;      ///< key -> definitions (>1 = duplicate)
    QHash<QString, QVector<SourceLoc>> refs;        ///< key -> uses
    QHash<QString, QVector<SourceLoc>> cites;       ///< key -> uses
    QHash<QString, SourceLoc> bibKeys;              ///< key -> entry in .bib / \\bibitem
    QStringList bibFiles;                           ///< absolute paths
    QVector<GraphicUse> graphics;
    QStringList graphicsPath;                       ///< from \\graphicspath, relative to root
    QVector<Issue> issues;
};

/**
 * @brief The live model of one open project, identified by its master file.
 *
 * Instances are shared and reference-counted: use acquire() and release() rather than constructing
 * one. The model is rebuilt about a second after edits (or on save, depending on the Preferences)
 * and changed() is emitted.
 */
class Project : public QObject {
    Q_OBJECT
public:
    /**
     * @brief Shared per master file: windows acquire/release the same instance.
     *
     * The project is created and parsed on first use.
     *
     * @param masterFile Path of the master .tex file.
     * @return The shared project; balance each call with release().
     */
    static Project *acquire(const QString &masterFile);

    /**
     * @brief Gives back a project obtained from acquire(); the last release deletes it.
     *
     * @param p The project; may be null.
     */
    static void release(Project *p);

    /**
     * @brief The open project that contains this file (normalized path), or nullptr.
     *
     * @param path Path of a source or bibliography file.
     * @return The project that contains the file, or nullptr.
     */
    static Project *forFile(const QString &path);

    /** @brief Absolute path of the master file. */
    QString masterFile() const { return m_master; }
    /** @brief Absolute path of the folder that holds the master file. */
    QString rootDir() const;
    /** @brief Name of the project: the master file name without its extension. */
    QString name() const;
    /** @brief The current model of the document. */
    const ProjectData &data() const { return m_data; }

    /**
     * @brief Tells whether a file belongs to the project.
     *
     * @param path Normalized path of a .tex or .bib file.
     * @return True if the last parse reached the file.
     */
    bool containsFile(const QString &path) const;

    /**
     * @brief Finds the image file behind an \\includegraphics argument.
     *
     * The project folder and the \\graphicspath folders are searched, with the usual image
     * extensions.
     *
     * @param written The path as written in the source.
     * @return Absolute path of the image, or an empty string if it is not found.
     */
    QString resolveGraphic(const QString &written) const;

    /**
     * @brief Stand-alone parse, used for the command line --dump option and tests.
     *
     * @param masterFile Path of the master .tex file.
     * @return The parsed model, including the issues found.
     */
    static ProjectData parse(const QString &masterFile);

public slots:
    /** @brief Parses the document again now and emits changed(). */
    void reparse();
    /** @brief Requests a reparse after a short pause (1.2 s); each call restarts the pause. */
    void scheduleReparse();

signals:
    /** @brief Emitted after every reparse. */
    void changed();

private:
    /**
     * @brief Creates the project and connects it to edits and saves of its files.
     *
     * @param masterFile Normalized path of the master file.
     */
    explicit Project(const QString &masterFile);
    QString m_master;
    ProjectData m_data;
    QSet<QString> m_fileSet;
    QTimer m_reparseTimer;
    int m_refs = 0;
};
