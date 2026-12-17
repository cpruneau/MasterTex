#pragma once
// Thesaurus: Tools > Thesaurus with the database from
// Preferences > Language Checking > Thesaurus database — an OpenOffice /
// LibreOffice thesaurus (th_en_US_v2.dat, MyThes format). Without one, the
// macOS Dictionary app is used instead.

#include <QList>
#include <QString>
#include <QStringList>

class QWidget;

namespace Thesaurus {

struct Meaning {
    QString partOfSpeech;   // "(noun)"
    QStringList synonyms;
};

// A database is set and can be read.
bool available();
QList<Meaning> lookup(const QString &word);

// Shows the meanings and synonyms of the word; returns the synonym the user
// picked, or an empty string.
QString choose(QWidget *parent, const QString &word);

} // namespace Thesaurus
