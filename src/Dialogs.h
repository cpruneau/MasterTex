#pragma once

/**
 * @file Dialogs.h
 * @brief Assorted dialogs: Preferences, document class and package pickers (from the TeX
 *        installation), Unicode character, Lorem ipsum.
 *
 * Each insert-style function returns the text to insert, or an empty string if the user cancelled.
 */

#include "Restructure.h"

#include <QDialog>
#include <QString>
#include <QStringList>

class QWidget;

/** @brief Small dialogs that insert text or set up a project. */
namespace Dialogs {
/**
 * @brief Lets the user choose a document class and its options.
 *
 * @param parent Parent widget.
 * @return The \\documentclass line, or an empty string if cancelled.
 */
QString documentClass(QWidget *parent);

/**
 * @brief Lets the user choose packages.
 *
 * @param parent Parent widget.
 * @return The \\usepackage lines, or an empty string if cancelled.
 */
QString usePackage(QWidget *parent);

/**
 * @brief Lets the user enter a Unicode code point.
 *
 * @param parent Parent widget.
 * @return The character, or an empty string if cancelled.
 */
QString unicodeCharacter(QWidget *parent);

/**
 * @brief Asks for a number of paragraphs of filler text.
 *
 * @param parent Parent widget.
 * @return The text, or an empty string if cancelled.
 */
QString loremIpsum(QWidget *parent);

/**
 * @brief Filler text, without asking.
 *
 * @param paragraphs Number of paragraphs.
 */
QString loremText(int paragraphs);   // the same text, without asking

/**
 * @brief Creates the folders and files of a new project in the chosen layout (File > New Project).
 *
 * @param parent Parent widget.
 * @return Path of the master .tex file, or an empty string if cancelled.
 */
QString newProject(QWidget *parent);

/**
 * @brief Lets the user choose the layout of a project (Options > Project Layout).
 *
 * @param parent Parent widget.
 * @param bookName Name of the project, for the title.
 * @param[in,out] layout Current layout; set to the choice.
 * @return True if the user chose.
 */
bool chooseLayout(QWidget *parent, const QString &bookName, Restructure::Layout *layout);

/**
 * @brief Names of installed .cls or .sty files (without extension), cached per session.
 *
 * @param extension "cls" or "sty".
 */
QStringList installedTexFiles(const QString &extension);
}
