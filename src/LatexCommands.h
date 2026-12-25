#pragma once

/**
 * @file LatexCommands.h
 * @brief What the editor knows about LaTeX commands and environments.
 *
 * - The built-in command and environment lists used by completion (Preferences > Completion >
 *   Preferred set picks which groups are offered).
 * - One-line help texts for the command tooltips.
 * - Commands defined in the project itself (\\newcommand, \\DeclareMathOperator, \\def,
 *   \\newenvironment …), found in the project's files.
 * - The symbols shown in place of \\alpha, \\leq … when "Auto replace LaTeX commands" is on.
 */

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

class Project;

/** @brief Built-in and project-defined LaTeX commands, their snippets and help. */
namespace LatexCommands {

/** @brief A built-in command or environment. */
struct Command {
    QString name;      ///< "\\section"
    QString snippet;   ///< inserted text; "\%|" marks the cursor
    QString help;      ///< one line; may be empty
};

/** @brief A command or environment defined in the project. */
struct UserCommand {
    QString name;      ///< "\\pT" or the environment name
    QString definition;
    QString file;
    int line = 0;
    int args = 0;
    bool environment = false;
};

/**
 * @brief Built-in commands and environments of the preferred set (Preferences > Completion), plus
 *        the groups the project's preamble asks for (amsmath, tikz, beamer).
 *
 * @param project The open project; may be null.
 */
QList<Command> commands(Project *project = nullptr);

/**
 * @brief Built-in environments of the preferred set; the snippet is the whole environment.
 *
 * @param project The open project; may be null.
 */
QList<Command> environments(Project *project = nullptr);   // name = "equation", snippet = whole environment

/**
 * @brief Help for a command ("\\frac") or environment ("align"), or empty.
 *
 * @param name Command with its backslash, or environment name.
 */
QString help(const QString &name);

/**
 * @brief Commands and environments defined in the project's files (cached; refreshed when the
 *        project changes).
 *
 * @param project The open project; may be null.
 */
QList<UserCommand> userCommands(Project *project);

/** @brief "\\alpha" -> "α" for commands that take no argument (from the Symbols panes). */
const QHash<QString, QString> &concealMap();

/**
 * @brief Tells whether a command's brace argument is a key, a file or a setting rather than text,
 *        so that spelling skips it.
 *
 * @param commandName Name without the backslash.
 */
bool hasNonTextArguments(const QString &commandName);   // name without the backslash

/**
 * @brief Tells whether a command refers to a label (ref, eqref, cref …).
 *
 * @param commandName Name without the backslash.
 */
bool isReferenceCommand(const QString &commandName);    // ref, eqref, cref …

/**
 * @brief Tells whether a command cites a bibliography key (cite, citep, parencite …).
 *
 * @param commandName Name without the backslash.
 */
bool isCitationCommand(const QString &commandName);     // cite, citep, parencite …

} // namespace LatexCommands
