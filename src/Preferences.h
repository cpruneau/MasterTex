#pragma once
// Preferences: every user setting of MasterTex, stored in QSettings.
//
// The Preferences dialog (MasterTex > Preferences…) edits these values; the
// rest of the app reads them through the accessors below and listens to
// Preferences::instance()->changed() to apply new values while running.
//
// Secrets (AI API key, SVN/Git password and passkey) are never written to
// QSettings: they go to the macOS Keychain (see Secrets below).

#include <QColor>
#include <QFont>
#include <QObject>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>
#include <QVariant>

class QApplication;

namespace Prefs {

// ---- keys ---------------------------------------------------------------
// General
inline constexpr const char *Style          = "general/style";          // default|classic|light|dark
inline constexpr const char *ColorScheme    = "general/colorScheme";    // default|classic|light|dark (editor)
inline constexpr const char *IconTheme      = "general/iconTheme";      // "" = system
inline constexpr const char *ToolbarIcons   = "general/toolbarIconSize"; // 0 = style default, else px
inline constexpr const char *UiFont         = "general/uiFont";         // "" = system
inline constexpr const char *UiFontSize     = "general/uiFontSize";     // 9..16, default 13
inline constexpr const char *Language       = "general/language";       // "" = English (default)
inline constexpr const char *SanityCheck    = "general/sanityCheckOnStartup";
inline constexpr const char *AutoUpdate     = "updates/automatic";
inline constexpr const char *UpdateDays     = "updates/frequencyDays";
inline constexpr const char *UpdateLast     = "updates/lastCheck";
inline constexpr const char *UpdateLevel    = "updates/level";          // stable|development

// Build (formerly Options > Settings)
inline constexpr const char *BuildProgram   = "build/program";
inline constexpr const char *BuildArgs      = "build/args";
inline constexpr const char *BuildPath      = "build/path";

// Editor
inline constexpr const char *EditorFont     = "editor/fontFamily";      // "" = system fixed font
inline constexpr const char *EditorFontSize = "editor/fontSize";
inline constexpr const char *MonospaceOnly  = "editor/monospaceOnly";
inline constexpr const char *Encoding       = "editor/encoding";        // UTF-8, ISO-8859-1, …
inline constexpr const char *LiveAnalysis   = "editor/liveLatexAnalysis";
inline constexpr const char *CharAnalysis   = "editor/characterAnalysis";
inline constexpr const char *IndentSpaces   = "editor/indentWithSpaces";
inline constexpr const char *IndentWidth    = "editor/indentWidth";
inline constexpr const char *TabsToSpaces   = "editor/tabsToSpacesOnSave";
inline constexpr const char *StripTrailing  = "editor/stripTrailingOnSave";
inline constexpr const char *TexQuotes      = "editor/replaceDoubleQuotes";
inline constexpr const char *LineNumbers    = "editor/lineNumbers";     // none|all|5|10
inline constexpr const char *AllowFolding   = "editor/allowFolding";
inline constexpr const char *FoldingGutter  = "editor/showFoldingGutter";
inline constexpr const char *CheckSpelling  = "editor/inline/spelling";
inline constexpr const char *CheckGrammar   = "editor/inline/grammar";
inline constexpr const char *CheckCitations = "editor/inline/citations";
inline constexpr const char *CheckRefs      = "editor/inline/references";
inline constexpr const char *CheckSyntax    = "editor/inline/syntax";
inline constexpr const char *CheckPackages  = "editor/inline/packages";

// Syntax highlighting (per palette: classic|light|dark, see syntaxKey())
inline constexpr const char *SyntaxFont     = "syntax/fontFamily";      // "" = editor font
inline constexpr const char *SyntaxFontSize = "syntax/fontSize";        // 0 = editor size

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
inline constexpr const char *IgnoredRules   = "language/ignoredRules";  // map language -> rules

// PDF / previewers
inline constexpr const char *PreviewInternal = "pdf/useInternalViewer";
inline constexpr const char *ExternalViewer = "pdf/externalViewer";      // "" = system default app
inline constexpr const char *PreviewScale   = "pdf/previewScale";        // percent, used by previewers
inline constexpr const char *PreviewAuto    = "pdf/autoUpdatePreview";
inline constexpr const char *PreviewEvery   = "pdf/autoUpdateSeconds";
inline constexpr const char *PreviewStyle   = "pdf/updateStyle";         // keepPosition|firstPage|lastEdit
inline constexpr const char *PdfScaleMode   = "pdf/scaleMode";           // actual|fitWidth|fitPage|screen
inline constexpr const char *PdfUnit        = "pdf/unit";                // cm|in
inline constexpr const char *Magnifier      = "pdf/magnifierSize";
inline constexpr const char *PdfBorder      = "pdf/showBorder";
inline constexpr const char *PdfShadow      = "pdf/showShadow";
inline constexpr const char *LaserSize      = "pdf/laserSize";
inline constexpr const char *LaserColor     = "pdf/laserColor";
inline constexpr const char *AutoHideBars   = "pdf/autoHideToolbars";
inline constexpr const char *AutoRecompile  = "pdf/autoRecompile";

// Version control
inline constexpr const char *VcsKind        = "vcs/system";              // git|svn
inline constexpr const char *VcsServer      = "vcs/server";
inline constexpr const char *VcsRevisions   = "vcs/useRevisions";
inline constexpr const char *VcsUser        = "vcs/user";

// Review (suggested changes and comments)
inline constexpr const char *ReviewMode     = "review/defaultMode";      // applied|suggestions
inline constexpr const char *ReviewAuthor   = "review/author";           // "" = Git user.name / login
inline constexpr const char *ReviewFont     = "review/fontFamily";       // "" = system font
inline constexpr const char *ReviewFontSize = "review/fontSize";
inline constexpr const char *ReviewPalette  = "review/palette";          // Bright|Soft|Colour-blind safe
inline constexpr const char *ReviewAutoShow = "review/showPaneWhenNeeded";

// Shortcut overrides live under "shortcuts/<action id>".
inline constexpr const char *ShortcutGroup  = "shortcuts";

// ---- access -------------------------------------------------------------
QVariant defaultValue(const QString &key);
QVariant value(const QString &key);                 // stored value, else default
inline bool flag(const QString &key) { return value(key).toBool(); }
inline int number(const QString &key) { return value(key).toInt(); }
inline QString text(const QString &key) { return value(key).toString(); }
void setValue(const QString &key, const QVariant &v);
void reset(const QString &key);

// Syntax roles, in the order the dialog shows them.
struct SyntaxRole {
    const char *id;
    const char *label;   // translated in the dialog
};
const QList<SyntaxRole> &syntaxRoles();
QStringList syntaxPalettes();                       // classic, light, dark
// The palette the editor uses now: classic/light/dark ("default" follows the app).
QString effectivePalette();
QString syntaxKey(const QString &palette, const QString &role, const QString &attr);  // attr: color|bold|italic
QColor syntaxColor(const QString &palette, const QString &role);
bool syntaxBold(const QString &palette, const QString &role);
bool syntaxItalic(const QString &palette, const QString &role);
QColor defaultSyntaxColor(const QString &palette, const QString &role);
bool defaultSyntaxBold(const QString &role);
bool defaultSyntaxItalic(const QString &role);

// Editor font (family, size) from the Editor tab.
QFont editorFont();
// Font used for highlighted text (Syntax Highlighting tab; falls back to the editor font).
QFont syntaxFont();

// Build helpers (used to be static members of the Settings dialog).
QString latexmkProgram();
QStringList latexmkArguments();
QString extraPath();
QString defaultBuildArgs();
QString defaultBuildPath();
QString findProgram(const QString &program);     // looks in the extra search path first
QProcessEnvironment environment();               // PATH with the extra search path

// Text encodings offered for files.
QStringList encodings();

// Applies style, color scheme, UI font, icon theme to the running application.
void applyToApplication();
// Loads the translator for the chosen language; call once before windows are created.
void installTranslators(QApplication &app);

} // namespace Prefs

// Emits changed() after the dialog applies new values.
class Preferences : public QObject {
    Q_OBJECT
public:
    static Preferences *instance();
    void notifyChanged() { emit changed(); }
signals:
    void changed();
protected:
    // With the "Default" color scheme the editor follows macOS light/dark while running.
    bool eventFilter(QObject *obj, QEvent *ev) override;
private:
    using QObject::QObject;
    QString m_lastPalette;
};

// Passwords and keys, kept in the macOS Keychain (service "org.mastertex.MasterTex").
// On other systems nothing is stored and available() is false.
namespace Secrets {
inline constexpr const char *AiApiKey    = "ai-api-key";
inline constexpr const char *VcsPassword = "vcs-password";
inline constexpr const char *VcsPasskey  = "vcs-passkey";

bool available();
bool has(const QString &account);
QString read(const QString &account);
bool write(const QString &account, const QString &secret, QString *error = nullptr);  // empty -> remove
bool remove(const QString &account);
} // namespace Secrets
