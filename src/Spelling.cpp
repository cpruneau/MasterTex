/**
 * @file Spelling.cpp
 * @brief Implementation of the spell-checking front end, and the stubs for systems without a
 *        checker.
 */

#include "Spelling.h"

#include "Preferences.h"

#include <QFile>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QTextStream>

namespace Spelling {

namespace {

/** @brief What the spell checker remembers during a run. */
struct State {
    bool loaded = false;
    QString language;
    QHash<QString, bool> cache;   ///< word -> correct
    QSet<QString> extra;          ///< additional dictionary
    QSet<QString> ignored;        ///< this session
};

/** @brief The state, loaded from the Preferences on first use. */
State &state()
{
    static State s;
    if (!s.loaded) {
        s.loaded = true;
        reload();
    }
    return s;
}

/**
 * @brief Finds the closest language the system offers.
 *
 * @param wanted Language of the Preferences, such as en_US.
 * @param available Languages of the system.
 * @return Language code, or an empty string for the checker's automatic choice.
 */
QString matchLanguage(const QString &wanted, const QStringList &available)
{
    if (available.isEmpty()) return wanted;
    QString w = wanted;
    w.replace('-', '_');
    if (available.contains(w)) return w;
    for (const QString &a : available)
        if (a.compare(w, Qt::CaseInsensitive) == 0) return a;
    const QString lang = w.section('_', 0, 0);
    // en_US -> en (macOS lists US English as "en")
    if (available.contains(lang)) return lang;
    for (const QString &a : available)
        if (a.section('_', 0, 0) == lang) return a;
    return QString();   // the checker's automatic language
}

/**
 * @brief Reads the additional dictionary: a word list or a Hunspell .dic file.
 *
 * @param[out] words Receives the words.
 */
void loadExtra(QSet<QString> *words)
{
    words->clear();
    const QString path = Prefs::text(Prefs::ExtraDict);
    if (path.isEmpty()) return;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return;
    QTextStream in(&f);
    bool first = true;
    while (!in.atEnd()) {
        QString w = in.readLine().trimmed();
        if (first) {
            first = false;
            bool number = false;
            w.toInt(&number);
            if (number) continue;   // Hunspell .dic: the first line is the word count
        }
        const int slash = w.indexOf('/');   // Hunspell affix flags
        if (slash > 0) w.truncate(slash);
        if (!w.isEmpty() && !w.startsWith('#')) words->insert(w);
    }
}

} // namespace

bool available() { return SpellBackend::available(); }

QStringList languages() { return SpellBackend::languages(); }

QString language() { return state().language; }

void reload()
{
    State &s = state();
    s.language = matchLanguage(Prefs::text(Prefs::Dictionary), SpellBackend::languages());
    s.cache.clear();
    loadExtra(&s.extra);
}

bool isCorrect(const QString &word)
{
    if (!available() || word.isEmpty()) return true;
    State &s = state();
    auto it = s.cache.constFind(word);
    if (it != s.cache.constEnd()) return *it;
    bool ok = s.ignored.contains(word) || s.extra.contains(word);
    if (!ok && word.at(0).isUpper()) {
        // A capitalised word at the start of a sentence is fine if the lower-case word is listed.
        const QString lower = word.at(0).toLower() + word.mid(1);
        ok = s.extra.contains(lower) || s.ignored.contains(lower);
    }
    if (!ok) ok = SpellBackend::check(word, s.language);
    if (s.cache.size() > 200000) s.cache.clear();
    s.cache.insert(word, ok);
    return ok;
}

QStringList suggestions(const QString &word)
{
    if (!available()) return {};
    return SpellBackend::guesses(word, state().language).mid(0, 12);
}

void ignore(const QString &word)
{
    State &s = state();
    s.ignored.insert(word);
    s.cache.insert(word, true);
}

bool addToDictionary(const QString &word, QString *where)
{
    State &s = state();
    const QString path = Prefs::text(Prefs::ExtraDict);
    if (!path.isEmpty()) {
        QFile f(path);
        const bool exists = f.exists();
        if (!f.open(QIODevice::Append | QIODevice::Text)) return false;
        QByteArray line = word.toUtf8();
        // Start on a new line if the file does not end with one.
        if (exists && f.size() > 0) {
            QFile r(path);
            if (r.open(QIODevice::ReadOnly) && r.seek(r.size() - 1) && r.read(1) != "\n") line.prepend('\n');
        }
        f.write(line + '\n');
        if (where) *where = path;
        s.extra.insert(word);
    } else {
        SpellBackend::learn(word);
        if (where) *where = QObject::tr("the macOS user dictionary");
    }
    s.cache.insert(word, true);
    return true;
}

} // namespace Spelling

#if !defined(Q_OS_MACOS) && !defined(MASTERTEX_TEST_SPELL)   // tests bring their own word list
namespace SpellBackend {
bool available() { return false; }
QStringList languages() { return {}; }
bool check(const QString &, const QString &) { return true; }
QStringList guesses(const QString &, const QString &) { return {}; }
void learn(const QString &) {}
} // namespace SpellBackend
#endif
