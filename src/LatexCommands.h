#pragma once
// LatexCommands: what the editor knows about LaTeX commands and environments.
//
//  - The built-in command and environment lists used by completion
//    (Preferences > Completion > Preferred set picks which groups are offered).
//  - One-line help texts for the command tooltips.
//  - Commands defined in the project itself (\newcommand, \DeclareMathOperator,
//    \def, \newenvironment …), found in the project's files.
//  - The symbols shown in place of \alpha, \leq … when
//    "Auto replace LaTeX commands" is on.

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

class Project;

namespace LatexCommands {

struct Command {
    QString name;      // "\section"
    QString snippet;   // inserted text; "%|" marks the cursor
    QString help;      // one line; may be empty
};

struct UserCommand {
    QString name;      // "\pT" or the environment name
    QString definition;
    QString file;
    int line = 0;
    int args = 0;
    bool environment = false;
};

// Built-in commands and environments of the preferred set (Preferences > Completion),
// plus the groups the project's preamble asks for (amsmath, tikz, beamer).
QList<Command> commands(Project *project = nullptr);
QList<Command> environments(Project *project = nullptr);   // name = "equation", snippet = whole environment
// Help for a command ("\frac") or environment ("align"), or empty.
QString help(const QString &name);

// Commands and environments defined in the project's files (cached; refreshed when the project changes).
QList<UserCommand> userCommands(Project *project);

// "\alpha" -> "α" for commands that take no argument (from the Symbols panes).
const QHash<QString, QString> &concealMap();

// Commands whose brace argument is a key, a file or a setting rather than text:
// spelling skips those arguments.
bool hasNonTextArguments(const QString &commandName);   // name without the backslash
bool isReferenceCommand(const QString &commandName);    // ref, eqref, cref …
bool isCitationCommand(const QString &commandName);     // cite, citep, parencite …

} // namespace LatexCommands
