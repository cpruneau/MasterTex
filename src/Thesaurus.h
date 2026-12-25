#pragma once

/**
 * @file Thesaurus.h
 * @brief Tools > Thesaurus with the database from Preferences > Language Checking > Thesaurus
 *        database — an OpenOffice / LibreOffice thesaurus (th_en_US_v2.dat, MyThes format).
 *
 * Without one, the macOS Dictionary app is used instead.
 */

#include <QList>
#include <QString>
#include <QStringList>

class QWidget;

/** @brief Looking up synonyms in a MyThes database. */
namespace Thesaurus {

/** @brief One meaning of a word, with its synonyms. */
struct Meaning {
    QString partOfSpeech;   ///< "(noun)"
    QStringList synonyms;
};

/** @brief True if a database is set and can be read. */
bool available();

/**
 * @brief The meanings of a word.
 *
 * @param word The word; case is ignored.
 * @return An empty list if it is not in the database.
 */
QList<Meaning> lookup(const QString &word);

/**
 * @brief Shows the meanings and synonyms of the word; returns the synonym the user picked, or an
 *        empty string.
 *
 * @param parent Parent widget.
 * @param word The word to look up first.
 */
QString choose(QWidget *parent, const QString &word);

} // namespace Thesaurus
