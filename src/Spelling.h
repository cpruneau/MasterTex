#pragma once
// Spelling: the spell checker behind the editor's inline spelling marks,
// Tools > Check Spelling and the editor's context menu.
//
// On macOS it uses the system spell checker (NSSpellChecker), with the
// language from Preferences > Language Checking > Default dictionary.
// Words in the additional dictionary (a word list, one word per line; Hunspell
// .dic files work too) are always accepted. Elsewhere available() is false and
// nothing is marked.

#include <QString>
#include <QStringList>

namespace Spelling {

bool available();
// Languages the system spell checker offers (en, en_GB, fr …).
QStringList languages();
// The language actually used, after matching the preference to languages().
QString language();

bool isCorrect(const QString &word);
QStringList suggestions(const QString &word);

// Accepts the word for the rest of the session.
void ignore(const QString &word);
// Adds the word to the additional dictionary file when one is set (so it
// travels with the book), otherwise to the macOS user dictionary.
// *where says which. Returns false if it could not be stored.
bool addToDictionary(const QString &word, QString *where = nullptr);

// Re-reads the preferences and the additional dictionary, forgets cached answers.
void reload();

} // namespace Spelling

// Implemented per platform (Spelling_mac.mm, or the stubs in Spelling.cpp).
namespace SpellBackend {
bool available();
QStringList languages();
bool check(const QString &word, const QString &language);   // true = correct
QStringList guesses(const QString &word, const QString &language);
void learn(const QString &word);
} // namespace SpellBackend
