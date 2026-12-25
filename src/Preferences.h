#pragma once

/**
 * @file Preferences.h
 * @brief Every user setting of MasterTex, stored in QSettings.
 *
 * The Preferences dialog (MasterTex > Preferences…) edits these values; the rest of the app reads
 * them through the accessors below and listens to Preferences::instance()->changed() to apply new
 * values while running.
 *
 * Secrets (AI API key, SVN/Git password and passkey) are never written to QSettings: they go to the
 * macOS Keychain (see Secrets below).
 */

#include <QColor>
#include <QFont>
#include <QObject>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>
#include <QVariant>

class QApplication;

/** @brief Keys, defaults and typed access to the settings. */
namespace Prefs {

// ---- keys ---------------------------------------------------------------
// General
inline constexpr const char *Style          = "general/style";          ///< default|classic|light|dark
inline constexpr const char *ColorScheme    = "general/colorScheme";    ///< default|classic|light|dark (editor)
inline constexpr const char *IconTheme      = "general/iconTheme";      ///< "" = system
inline constexpr const char *ToolbarIcons   = "general/toolbarIconSize"; ///< 0 = style default, else px
inline constexpr const char *UiFont         = "general/uiFont";         ///< "" = system
inline constexpr const char *UiFontSize     = "general/uiFontSize";     ///< 9..16, default 13
inline constexpr const char *Language       = "general/language";       ///< "" = English (default)
inline constexpr const char *SanityCheck    = "general/sanityCheckOnStartup";
inline constexpr const char *AutoUpdate     = "updates/automatic";
inline constexpr const char *UpdateDays     = "updates/frequencyDays";
inline constexpr const char *UpdateLast     = "updates/lastCheck";
inline constexpr const char *UpdateLevel    = "updates/level";          ///< stable|development

// Build (formerly Options > Settings)
inline constexpr const char *BuildProgram   = "build/program";
inline constexpr const char *BuildArgs      = "build/args";
inline constexpr const char *BuildPath      = "build/path";

// Editor
inline constexpr const char *EditorFont     = "editor/fontFamily";      ///< "" = system fixed font
inline constexpr const char *EditorFontSize = "editor/fontSize";
inline constexpr const char *MonospaceOnly  = "editor/monospaceOnly";
inline constexpr const char *Encoding       = "editor/encoding";        ///< UTF-8, ISO-8859-1, …
inline constexpr const char *LiveAnalysis   = "editor/liveLatexAnalysis";
inline constexpr const char *CharAnalysis   = "editor/characterAnalysis";
inline constexpr const char *IndentSpaces   = "editor/indentWithSpaces";
inline constexpr const char *IndentWidth    = "editor/indentWidth";
inline constexpr const char *TabsToSpaces   = "editor/tabsToSpacesOnSave";
inline constexpr const char *StripTrailing  = "editor/stripTrailingOnSave";
inline constexpr const char *TexQuotes      = "editor/replaceDoubleQuotes";
inline constexpr const char *LineNumbers    = "editor/lineNumbers";     ///< none|all|5|10
inline constexpr const char *AllowFolding   = "editor/allowFolding";
inline constexpr const char *FoldingGutter  = "editor/showFoldingGutter";
inline constexpr const char *CheckSpelling  = "editor/inline/spelling";
inline constexpr const char *CheckGrammar   = "editor/inline/grammar";
inline constexpr const char *CheckCitations = "editor/inline/citations";
inline constexpr const char *CheckRefs      = "editor/inline/references";
inline constexpr const char *CheckSyntax    = "editor/inline/syntax";
inline constexpr const char *CheckPackages  = "editor/inline/packages";

// Syntax highlighting (per palette: classic|light|dark, see syntaxKey())
inline constexpr const char *SyntaxFont     = "syntax/fontFamily";      ///< "" = editor font
inline constexpr const char *SyntaxFontSize = "syntax/fontSize";        ///< 0 = editor size

// Completion
inline constexpr const char *AutoComplete   = "completion/autoComplete";
inline constexpr const char *AutoReplace    = "completion/autoReplaceCommands";
inline constexpr const char *AutoMathDelims = "completion/autoInsertMathDelimiters";
inline constexpr const char *PreferredSet   = "completion/preferredSet";
inline constexpr const char *TooltipHelp    = "completion/tooltipHelp";
inline constexpr const char *TooltipPreview = "completion/tooltipPreview";

// Language checking
inline constexpr const char *Dictionary     = "language/dictionary";
inline constexpr const char *ExtraDict      = "language/additionalDictionary";
inline constexpr const char *DefaultLang    = "language/defaultLanguage";
inline constexpr const char *ThesaurusDb    = "language/thesaurus";
inline constexpr const char *RepeatSentence = "language/repetitionInSentence";
inline constexpr const char *RepeatNearby   = "language/repetitionNearbySentences";
inline constexpr const char *Undesirable    = "language/checkUndesirableWords";
inline constexpr const char *UndesirableList = "language/undesirableWords";
inline constexpr const char *UseAi          = "language/ai/enabled";
inline constexpr const char *AiUrl          = "language/ai/url";
inline constexpr const char *AiModel        = "language/ai/model";
inline constexpr const char *IgnoredRules   = "language/ignoredRules";  ///< map language -> rules

// PDF / previewers
inline constexpr const char *PreviewInternal = "pdf/useInternalViewer";
inline constexpr const char *ExternalViewer = "pdf/externalViewer";      ///< "" = system default app
inline constexpr const char *PreviewScale   = "pdf/previewScale";        ///< percent, used by previewers
inline constexpr const char *PreviewAuto    = "pdf/autoUpdatePreview";
inline constexpr const char *PreviewEvery   = "pdf/autoUpdateSeconds";
inline constexpr const char *PreviewStyle   = "pdf/updateStyle";         ///< keepPosition|firstPage|lastEdit
inline constexpr const char *PdfScaleMode   = "pdf/scaleMode";           ///< actual|fitWidth|fitPage|screen
inline constexpr const char *PdfUnit        = "pdf/unit";                ///< cm|in
inline constexpr const char *Magnifier      = "pdf/magnifierSize";
inline constexpr const char *PdfBorder      = "pdf/showBorder";
inline constexpr const char *PdfShadow      = "pdf/showShadow";
inline constexpr const char *LaserSize      = "pdf/laserSize";
inline constexpr const char *LaserColor     = "pdf/laserColor";
inline constexpr const char *AutoHideBars   = "pdf/autoHideToolbars";
inline constexpr const char *AutoRecompile  = "pdf/autoRecompile";

// Version control
inline constexpr const char *VcsKind        = "vcs/system";              ///< git|svn
inline constexpr const char *VcsServer      = "vcs/server";
inline constexpr const char *VcsRevisions   = "vcs/useRevisions";
inline constexpr const char *VcsUser        = "vcs/user";

// Review (suggested changes and comments)
inline constexpr const char *ReviewMode     = "review/defaultMode";      ///< applied|suggestions
inline constexpr const char *ReviewAuthor   = "review/author";           ///< "" = Git user.name / login
inline constexpr const char *ReviewFont     = "review/fontFamily";       ///< "" = system font
inline constexpr const char *ReviewFontSize = "review/fontSize";
inline constexpr const char *ReviewPalette  = "review/palette";          ///< Bright|Soft|Colour-blind safe
inline constexpr const char *ReviewAutoShow = "review/showPaneWhenNeeded";

// Shortcut overrides live under "shortcuts/<action id>".
inline constexpr const char *ShortcutGroup  = "shortcuts";

// ---- access -------------------------------------------------------------

/**
 * @brief The built-in value of a setting.
 *
 * @param key Setting key.
 */
QVariant defaultValue(const QString &key);

/**
 * @brief The stored value of a setting, or else its default.
 *
 * @param key Setting key.
 */
QVariant value(const QString &key);                 // stored value, else default

/**
 * @brief A setting as a boolean.
 *
 * @param key Setting key.
 */
inline bool flag(const QString &key) { return value(key).toBool(); }

/**
 * @brief A setting as an integer.
 *
 * @param key Setting key.
 */
inline int number(const QString &key) { return value(key).toInt(); }

/**
 * @brief A setting as text.
 *
 * @param key Setting key.
 */
inline QString text(const QString &key) { return value(key).toString(); }

/**
 * @brief Stores a setting.
 *
 * @param key Setting key.
 * @param v New value.
 */
void setValue(const QString &key, const QVariant &v);

/**
 * @brief Returns a setting to its default.
 *
 * @param key Setting key.
 */
void reset(const QString &key);

/** @brief A kind of text that has its own color and font style. */
struct SyntaxRole {
    const char *id;
    const char *label;   ///< translated in the dialog
};
/** @brief The syntax roles, in the order the dialog shows them. */
const QList<SyntaxRole> &syntaxRoles();
/** @brief Names of the color schemes: classic, light, dark. */
QStringList syntaxPalettes();                       // classic, light, dark
/** @brief The palette the editor uses now: classic/light/dark ("default" follows the app). */
QString effectivePalette();

/**
 * @brief Setting key of one attribute of a syntax role.
 *
 * @param palette Color scheme.
 * @param role Role id.
 * @param attr "color", "bold" or "italic".
 */
QString syntaxKey(const QString &palette, const QString &role, const QString &attr);  // attr: color|bold|italic

/**
 * @brief The color of a syntax role.
 *
 * @param palette Color scheme.
 * @param role Role id.
 */
QColor syntaxColor(const QString &palette, const QString &role);

/**
 * @brief True if a syntax role is bold.
 *
 * @param palette Color scheme.
 * @param role Role id.
 */
bool syntaxBold(const QString &palette, const QString &role);

/**
 * @brief True if a syntax role is italic.
 *
 * @param palette Color scheme.
 * @param role Role id.
 */
bool syntaxItalic(const QString &palette, const QString &role);

/**
 * @brief The built-in color of a syntax role.
 *
 * @param palette Color scheme.
 * @param role Role id.
 */
QColor defaultSyntaxColor(const QString &palette, const QString &role);

/**
 * @brief True if a syntax role is bold by default.
 *
 * @param role Role id.
 */
bool defaultSyntaxBold(const QString &role);

/**
 * @brief True if a syntax role is italic by default.
 *
 * @param role Role id.
 */
bool defaultSyntaxItalic(const QString &role);

/** @brief Editor font (family, size) from the Editor tab. */
QFont editorFont();
/** @brief Font used for highlighted text (Syntax Highlighting tab; falls back to the editor font). */
QFont syntaxFont();

// Build helpers (used to be static members of the Settings dialog).
/** @brief The build program. */
QString latexmkProgram();
/** @brief The arguments of the build program, split as a shell would. */
QStringList latexmkArguments();
/** @brief Extra folders to search for programs, separated by colons. */
QString extraPath();
/** @brief The built-in build arguments. */
QString defaultBuildArgs();
/** @brief The built-in extra search path. */
QString defaultBuildPath();

/**
 * @brief Finds a program, in the extra search path first.
 *
 * @param program Name, or an absolute path, which is returned as it is.
 * @return Absolute path, or an empty string.
 */
QString findProgram(const QString &program);     // looks in the extra search path first
/** @brief The system environment with the extra search path in front of PATH. */
QProcessEnvironment environment();               // PATH with the extra search path

/** @brief Text encodings offered for files. */
QStringList encodings();

/** @brief Applies style, color scheme, UI font, icon theme to the running application. */
void applyToApplication();

/**
 * @brief Loads the translator for the chosen language; call once before windows are created.
 *
 * @param app The application.
 */
void installTranslators(QApplication &app);

} // namespace Prefs

/** @brief Tells the application when settings change. */
class Preferences : public QObject {
    Q_OBJECT
public:
    /** @brief The application's instance. */
    static Preferences *instance();
    /** @brief Emits changed(), after the dialog stored new values. */
    void notifyChanged() { emit changed(); }
signals:
    /** @brief Settings changed; read them again. */
    void changed();
protected:
    /**
     * @brief With the "Default" color scheme the editor follows macOS light/dark while running.
     *
     * @param obj Watched object.
     * @param ev Event.
     */
    bool eventFilter(QObject *obj, QEvent *ev) override;
private:
    using QObject::QObject;
    QString m_lastPalette;
};

/**
 * @brief Passwords and keys, kept in the macOS Keychain (service "org.mastertex.MasterTex").
 *
 * On other systems nothing is stored and available() is false.
 */
namespace Secrets {
inline constexpr const char *AiApiKey    = "ai-api-key";
inline constexpr const char *VcsPassword = "vcs-password";
inline constexpr const char *VcsPasskey  = "vcs-passkey";

/** @brief True if secrets can be stored on this system. */
bool available();

/**
 * @brief Tells whether a secret is stored.
 *
 * @param account Name of the secret.
 */
bool has(const QString &account);

/**
 * @brief Reads a secret.
 *
 * @param account Name of the secret.
 * @return The secret, or an empty string.
 */
QString read(const QString &account);

/**
 * @brief Stores a secret; an empty one is removed.
 *
 * @param account Name of the secret.
 * @param secret The secret.
 * @param[out] error Reason of a failure; may be null.
 * @return False on failure.
 */
bool write(const QString &account, const QString &secret, QString *error = nullptr);  // empty -> remove

/**
 * @brief Deletes a secret.
 *
 * @param account Name of the secret.
 * @return True if it is gone, also when there was none.
 */
bool remove(const QString &account);
} // namespace Secrets
