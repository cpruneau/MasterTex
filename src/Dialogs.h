#pragma once
// Assorted dialogs: Preferences, document class and package pickers
// (from the TeX installation), Unicode character, Lorem ipsum.
// Each insert-style function returns the text to insert, or an empty string
// if the user cancelled.

#include "Restructure.h"

#include <QDialog>
#include <QString>
#include <QStringList>

class QWidget;

class PreferencesDialog : public QDialog {
    Q_OBJECT
public:
    explicit PreferencesDialog(QWidget *parent = nullptr);
};

namespace Dialogs {
QString documentClass(QWidget *parent);
QString usePackage(QWidget *parent);
QString unicodeCharacter(QWidget *parent);
QString loremIpsum(QWidget *parent);
QString loremText(int paragraphs);   // the same text, without asking

// File > New Project: creates the folders and files of a new book in the chosen
// layout; returns the master .tex file (empty if cancelled).
QString newProject(QWidget *parent);

// Options > Project Layout: returns true if the user chose (and *layout is set).
bool chooseLayout(QWidget *parent, const QString &bookName, Restructure::Layout *layout);

// Names of installed .cls or .sty files (without extension), cached per session.
QStringList installedTexFiles(const QString &extension);
}
