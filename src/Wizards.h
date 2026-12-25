#pragma once

/**
 * @file Wizards.h
 * @brief Small dialogs that generate LaTeX.
 *
 * Each returns the snippet to insert (with "\%|" marking the cursor position), or an empty string
 * if the user cancelled.
 */

#include <QString>
#include <QStringList>

#include "Restructure.h"

class QWidget;

/** @brief Dialogs that write LaTeX for common elements. */
namespace Wizards {
/**
 * @brief Asks for an image, caption, label and width.
 *
 * @param parent Parent widget.
 * @param projectRoot Folder of the master file; the image path is written relative to it.
 * @param startDir Folder where Browse… starts; empty for the project folder.
 * @return The figure environment, or an empty string if cancelled.
 */
QString figure(QWidget *parent, const QString &projectRoot, const QString &startDir = QString());

/**
 * @brief Asks for the size and style of a table.
 *
 * @param parent Parent widget.
 * @return The table environment, or an empty string if cancelled.
 */
QString table(QWidget *parent);

/**
 * @brief Asks for the kind of list and the number of items.
 *
 * @param parent Parent widget.
 * @return The list, or an empty string if cancelled.
 */
QString list(QWidget *parent);

/**
 * @brief Asks for the delimiters and size of a matrix.
 *
 * @param parent Parent widget.
 * @return The matrix, or an empty string if cancelled.
 */
QString matrix(QWidget *parent);

/**
 * @brief Asks for the fields of a bibliography entry.
 *
 * @param parent Parent widget.
 * @return The BibTeX entry, or an empty string if cancelled.
 */
QString bibEntry(QWidget *parent);

/**
 * @brief Creates a new chapter file on disk.
 *
 * @param parent Parent widget.
 * @param projectRoot Folder of the master file.
 * @param[out] createdFile Path of the new file.
 * @param layout Layout of the project; it decides the folders proposed.
 * @return The \\include or \\input line to insert, or an empty string if cancelled.
 */
QString chapterFile(QWidget *parent, const QString &projectRoot, QString *createdFile,
                    Restructure::Layout layout = Restructure::Layout::Master);

/**
 * @brief Builds a label from a text, such as "fig:mass-spectrum".
 *
 * @param prefix Label prefix without the colon.
 * @param text Caption or title.
 * @return The label, or an empty string if the text has no usable character.
 */
QString makeLabel(const QString &prefix, const QString &text);
}
