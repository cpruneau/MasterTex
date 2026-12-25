#pragma once

/**
 * @file Spelling.h
 * @brief The spell checker behind the editor's inline spelling marks, Tools > Check Spelling and
 *        the editor's context menu.
 *
 * On macOS it uses the system spell checker (NSSpellChecker), with the language from Preferences >
 * Language Checking > Default dictionary. Words in the additional dictionary (a word list, one word
 * per line; Hunspell .dic files work too) are always accepted. Elsewhere available() is false and
 * nothing is marked.
 */

#include <QString>
#include <QStringList>

/** @brief Spell checking with the user's dictionaries. */
namespace Spelling {

/** @brief True if this system has a spell checker MasterTex can use. */
bool available();
/** @brief Languages the system spell checker offers (en, en_GB, fr …). */
QStringList languages();
/** @brief The language actually used, after matching the preference to languages(). */
QString language();

/**
 * @brief Tells whether a word is spelled correctly or has been accepted.
 *
 * @param word Word to check.
 * @return True also when no spell checker is available.
 */
bool isCorrect(const QString &word);

/**
 * @brief Corrections for a misspelled word, at most 12.
 *
 * @param word The word.
 */
QStringList suggestions(const QString &word);

/**
 * @brief Accepts the word for the rest of the session.
 *
 * @param word The word.
 */
void ignore(const QString &word);

/**
 * @brief Adds a word to the dictionary for good.
 *
 * It goes to the additional dictionary file when one is set (so it travels with the document),
 * otherwise to the macOS user dictionary.
 *
 * @param word The word.
 * @param[out] where Says which dictionary was used; may be null.
 * @return False if it could not be stored.
 */
bool addToDictionary(const QString &word, QString *where = nullptr);

/** @brief Re-reads the preferences and the additional dictionary, forgets cached answers. */
void reload();

} // namespace Spelling

/** @brief The platform's spell checker; see Spelling_mac.mm, or the stubs in Spelling.cpp. */
namespace SpellBackend {
/** @brief True if the platform has a spell checker. */
bool available();
/** @brief Languages the platform's checker offers. */
QStringList languages();

/**
 * @brief Checks one word.
 *
 * @param word The word.
 * @param language Language code; empty for the checker's automatic choice.
 * @return True if it is correct.
 */
bool check(const QString &word, const QString &language);   // true = correct

/**
 * @brief Corrections for a word.
 *
 * @param word The word.
 * @param language Language code; empty for the checker's automatic choice.
 */
QStringList guesses(const QString &word, const QString &language);

/**
 * @brief Adds a word to the user's system dictionary.
 *
 * @param word The word.
 */
void learn(const QString &word);
} // namespace SpellBackend
