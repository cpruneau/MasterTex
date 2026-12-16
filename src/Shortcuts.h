#pragma once
// Keyboard shortcuts of every menu item, with user overrides.
//
// After a window builds its menus, registerMenuBar() gives each menu item an
// id ("File > Save As…"), remembers its built-in shortcuts and applies the
// user's overrides from QSettings ("shortcuts/overrides": id -> list of keys).
// The Shortcuts tab of the Preferences dialog edits these overrides.

#include <QKeySequence>
#include <QList>
#include <QMap>
#include <QStringList>

class QAction;
class QMenuBar;

namespace Shortcuts {

struct Entry {
    QString id;            // "File > Save As…"
    QStringList path;      // {"File", "Save As…"}
    QAction *action = nullptr;
    QList<QKeySequence> defaults;
};

// Tags the menu bar's items with ids and defaults, then applies overrides.
void registerMenuBar(QMenuBar *bar);
// All registered items of this menu bar, in menu order.
QList<Entry> collect(QMenuBar *bar);

// id -> keys; only items whose shortcuts differ from the built-in ones.
QMap<QString, QList<QKeySequence>> overrides();
void setOverrides(const QMap<QString, QList<QKeySequence>> &map);
// Applies the stored overrides to every window's menus.
void applyToAllWindows();

// Shortcut sets as files (INI: [shortcuts] id=keys;keys).
bool exportSet(const QString &file, const QMap<QString, QList<QKeySequence>> &keys);
QMap<QString, QList<QKeySequence>> importSet(const QString &file, bool *ok = nullptr);

} // namespace Shortcuts
