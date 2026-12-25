#pragma once

/**
 * @file Shortcuts.h
 * @brief Keyboard shortcuts of every menu item, with user overrides.
 *
 * After a window builds its menus, registerMenuBar() gives each menu item an id ("File > Save
 * As…"), remembers its built-in shortcuts and applies the user's overrides from QSettings
 * ("shortcuts/overrides": id -> list of keys). The Shortcuts tab of the Preferences dialog edits
 * these overrides.
 */

#include <QKeySequence>
#include <QList>
#include <QMap>
#include <QStringList>

class QAction;
class QMenuBar;

/** @brief Collecting, changing and exchanging the shortcuts of the menus. */
namespace Shortcuts {

/** @brief A menu item and its built-in shortcuts. */
struct Entry {
    QString id;            ///< "File > Save As…"
    QStringList path;      ///< {"File", "Save As…"}
    QAction *action = nullptr;
    QList<QKeySequence> defaults;
};

/**
 * @brief Tags the menu bar's items with ids and defaults, then applies overrides.
 *
 * @param bar Menu bar of a window; may be null.
 */
void registerMenuBar(QMenuBar *bar);

/**
 * @brief All registered items of this menu bar, in menu order.
 *
 * @param bar Menu bar of a window; may be null.
 */
QList<Entry> collect(QMenuBar *bar);

/** @brief The user's shortcuts, by item id; only items that differ from the built-in ones. */
QMap<QString, QList<QKeySequence>> overrides();

/**
 * @brief Stores the user's shortcuts; an empty map returns to the built-in ones.
 *
 * @param map Item id -> shortcuts.
 */
void setOverrides(const QMap<QString, QList<QKeySequence>> &map);
/** @brief Applies the stored overrides to every window's menus. */
void applyToAllWindows();

/**
 * @brief Writes a set of shortcuts to a file in INI format.
 *
 * @param file File to write.
 * @param keys Item id -> shortcuts.
 * @return False on failure.
 */
bool exportSet(const QString &file, const QMap<QString, QList<QKeySequence>> &keys);

/**
 * @brief Reads a set of shortcuts written by exportSet().
 *
 * @param file File to read.
 * @param[out] ok False if the file is not a shortcut set; may be null.
 * @return Item id -> shortcuts.
 */
QMap<QString, QList<QKeySequence>> importSet(const QString &file, bool *ok = nullptr);

} // namespace Shortcuts
