/**
 * @file Shortcuts.cpp
 * @brief Implementation of the shortcut handling.
 */

#include "Shortcuts.h"

#include <QAction>
#include <QApplication>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QSet>
#include <QSettings>

namespace Shortcuts {

namespace {

const char *kKey = "shortcuts/overrides";

/**
 * @brief The text of a menu item without its shortcut and mnemonic marks.
 *
 * @param text Text of the action.
 */
QString clean(QString text)
{
    // "&Save As…\tCtrl+S" -> "Save As…"; "&&" is a literal ampersand.
    text = text.section('\t', 0, 0);
    text.replace("&&", "\x01");
    text.remove('&');
    text.replace("\x01", "&");
    return text.trimmed();
}

/**
 * @brief Collects the items of a menu and its submenus.
 *
 * @param menu Menu to read; skipped if its "mtNoShortcuts" property is set.
 * @param path Titles of the menus above it.
 * @param[in,out] out Receives the items.
 * @param[in,out] seen Ids used so far, to keep them unique.
 * @param tag Also store the id and the built-in shortcuts on each action.
 */
void walk(QMenu *menu, QStringList path, QList<Entry> &out, QSet<QString> &seen, bool tag)
{
    if (menu->property("mtNoShortcuts").toBool()) return;
    for (QAction *a : menu->actions()) {
        if (a->isSeparator()) continue;
        if (QMenu *sub = a->menu()) {
            walk(sub, path + QStringList{clean(sub->title())}, out, seen, tag);
            continue;
        }
        const QString label = clean(a->text());
        if (label.isEmpty()) continue;
        Entry e;
        e.path = path + QStringList{label};
        if (tag || a->property("mtShortcutId").toString().isEmpty()) {
            QString id = e.path.join(" > ");
            for (int n = 2; seen.contains(id); ++n) id = e.path.join(" > ") + QString(" (%1)").arg(n);
            a->setProperty("mtShortcutId", id);
            a->setProperty("mtDefaultShortcuts", QVariant::fromValue(a->shortcuts()));
        }
        e.id = a->property("mtShortcutId").toString();
        seen.insert(e.id);
        e.action = a;
        e.defaults = a->property("mtDefaultShortcuts").value<QList<QKeySequence>>();
        out << e;
    }
}

/**
 * @brief Converts shortcuts from their stored form.
 *
 * @param list Texts in Qt's portable format.
 */
QList<QKeySequence> fromStrings(const QStringList &list)
{
    QList<QKeySequence> keys;
    for (const QString &s : list) {
        const QKeySequence k = QKeySequence::fromString(s, QKeySequence::PortableText);
        if (!k.isEmpty()) keys << k;
    }
    return keys;
}

/**
 * @brief Converts shortcuts to their stored form.
 *
 * @param keys Shortcuts.
 */
QStringList toStrings(const QList<QKeySequence> &keys)
{
    QStringList list;
    for (const QKeySequence &k : keys)
        if (!k.isEmpty()) list << k.toString(QKeySequence::PortableText);
    return list;
}

/**
 * @brief Gives every item of a menu bar the user's shortcut, or else its built-in one.
 *
 * @param bar Menu bar.
 * @param map Item id -> shortcuts.
 */
void apply(QMenuBar *bar, const QMap<QString, QList<QKeySequence>> &map)
{
    for (const Entry &e : collect(bar)) {
        const QList<QKeySequence> keys = map.contains(e.id) ? map.value(e.id) : e.defaults;
        if (e.action->shortcuts() != keys) e.action->setShortcuts(keys);
    }
}

} // namespace

QList<Entry> collect(QMenuBar *bar)
{
    QList<Entry> out;
    QSet<QString> seen;
    if (!bar) return out;
    for (QAction *a : bar->actions())
        if (QMenu *m = a->menu()) walk(m, {clean(m->title())}, out, seen, false);
    return out;
}

void registerMenuBar(QMenuBar *bar)
{
    if (!bar) return;
    QList<Entry> out;
    QSet<QString> seen;
    for (QAction *a : bar->actions())
        if (QMenu *m = a->menu()) walk(m, {clean(m->title())}, out, seen, true);
    apply(bar, overrides());
}

QMap<QString, QList<QKeySequence>> overrides()
{
    QMap<QString, QList<QKeySequence>> map;
    const QVariantMap stored = QSettings().value(kKey).toMap();
    for (auto it = stored.begin(); it != stored.end(); ++it) map.insert(it.key(), fromStrings(it.value().toStringList()));
    return map;
}

void setOverrides(const QMap<QString, QList<QKeySequence>> &map)
{
    QVariantMap stored;
    for (auto it = map.begin(); it != map.end(); ++it) stored.insert(it.key(), toStrings(it.value()));
    QSettings s;
    if (stored.isEmpty()) s.remove(kKey);
    else s.setValue(kKey, stored);
}

void applyToAllWindows()
{
    const auto map = overrides();
    for (QWidget *w : QApplication::topLevelWidgets())
        if (auto *mw = qobject_cast<QMainWindow *>(w)) apply(mw->menuBar(), map);
}

bool exportSet(const QString &file, const QMap<QString, QList<QKeySequence>> &keys)
{
    QSettings ini(file, QSettings::IniFormat);
    ini.clear();
    ini.beginGroup("MasterTexShortcuts");
    // Ids contain '>' and spaces; store them as an ordered list of pairs.
    QStringList lines;
    for (auto it = keys.begin(); it != keys.end(); ++it)
        lines << it.key() + "\t" + toStrings(it.value()).join("\t");
    ini.setValue("items", lines);
    ini.endGroup();
    ini.sync();
    return ini.status() == QSettings::NoError;
}

QMap<QString, QList<QKeySequence>> importSet(const QString &file, bool *ok)
{
    QMap<QString, QList<QKeySequence>> map;
    QSettings ini(file, QSettings::IniFormat);
    const QStringList lines = ini.value("MasterTexShortcuts/items").toStringList();
    for (const QString &line : lines) {
        QStringList parts = line.split('\t');
        const QString id = parts.takeFirst();
        if (!id.isEmpty()) map.insert(id, fromStrings(parts));
    }
    if (ok) *ok = ini.status() == QSettings::NoError && ini.contains("MasterTexShortcuts/items");
    return map;
}

} // namespace Shortcuts
