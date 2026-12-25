/**
 * @file Preferences.cpp
 * @brief Implementation of the settings, their defaults and the Keychain access.
 */

#include "Preferences.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHash>
#include <QIcon>
#include <QLibraryInfo>
#include <QLocale>
#include <QPalette>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleHints>
#include <QTimer>
#include <QTranslator>

#ifdef Q_OS_MACOS
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#endif

namespace Prefs {

namespace {

#ifdef Q_OS_MACOS
const char *kDefaultPath = "/Library/TeX/texbin:/opt/homebrew/bin:/usr/local/bin";
#else
const char *kDefaultPath = "/usr/local/bin";
#endif
const char *kDefaultArgs = "-pdf -synctex=1 -interaction=nonstopmode -file-line-error";

/** @brief The built-in value of every setting. */
const QHash<QString, QVariant> &defaults()
{
    static const QHash<QString, QVariant> d = {
        {Style, "default"}, {ColorScheme, "default"}, {IconTheme, ""}, {ToolbarIcons, 0},
        {UiFont, ""}, {UiFontSize, 13}, {Language, ""}, {SanityCheck, true},
        {AutoUpdate, false}, {UpdateDays, 7}, {UpdateLast, QVariant()}, {UpdateLevel, "stable"},

        {BuildProgram, "latexmk"}, {BuildArgs, kDefaultArgs}, {BuildPath, kDefaultPath},

        {EditorFont, ""}, {EditorFontSize, 13}, {MonospaceOnly, true}, {Encoding, "UTF-8"},
        {LiveAnalysis, true}, {CharAnalysis, true},
        {IndentSpaces, false}, {IndentWidth, 4}, {TabsToSpaces, false}, {StripTrailing, false},
        {TexQuotes, false}, {LineNumbers, "all"}, {AllowFolding, true}, {FoldingGutter, true},
        {CheckSpelling, true}, {CheckGrammar, false}, {CheckCitations, true}, {CheckRefs, true},
        {CheckSyntax, true}, {CheckPackages, false},

        {SyntaxFont, ""}, {SyntaxFontSize, 0},

        {AutoComplete, true}, {AutoReplace, false}, {AutoMathDelims, false},
        {PreferredSet, "LaTeX (standard)"}, {TooltipHelp, true}, {TooltipPreview, true},

        {Dictionary, "en_US"}, {ExtraDict, ""}, {DefaultLang, "en_US"}, {ThesaurusDb, ""},
        {RepeatSentence, true}, {RepeatNearby, true}, {Undesirable, false},
        {UndesirableList, QStringList{"very", "really", "basically", "obviously", "clearly", "actually"}},
        {UseAi, false}, {AiUrl, "https://api.anthropic.com/v1"}, {AiModel, ""}, {IgnoredRules, QVariantMap()},

        {PreviewInternal, true}, {ExternalViewer, ""}, {PreviewScale, 100}, {PreviewAuto, true},
        {PreviewEvery, 5}, {PreviewStyle, "keepPosition"},
        {PdfScaleMode, "fitWidth"}, {PdfUnit, "cm"}, {Magnifier, 300}, {PdfBorder, false},
        {PdfShadow, true}, {LaserSize, 18}, {LaserColor, "#e5322d"}, {AutoHideBars, false},
        {AutoRecompile, false},

        {VcsKind, "git"}, {VcsServer, ""}, {VcsRevisions, false}, {VcsUser, ""},

        {ReviewMode, "applied"}, {ReviewAuthor, ""}, {ReviewFont, ""}, {ReviewFontSize, 12},
        {ReviewPalette, "Bright"}, {ReviewAutoShow, true},
    };
    return d;
}

/** @brief Default colors of a role in the three color schemes, and its font style. */
struct Defaults3 { const char *classic, *light, *dark; bool bold, italic; };

/** @brief The default style of every syntax role. */
const QHash<QString, Defaults3> &syntaxDefaults()
{
    static const QHash<QString, Defaults3> d = {
        {"normal",         {"#000000", "#1d1d1f", "#d4d4d4", false, false}},
        {"background",     {"#ffffff", "#ffffff", "#1e1e1e", false, false}},
        {"comment",        {"#808080", "#888888", "#7f7f7f", false, true}},
        {"keyword",        {"#00007f", "#1f4fbf", "#7aa2ff", false, false}},
        {"sectioning",     {"#00007f", "#8a1c7c", "#e08ad4", true,  false}},
        {"environment",    {"#007f00", "#7a4a00", "#e8b45a", false, false}},
        {"reference",      {"#7f007f", "#00756a", "#5fd3c4", false, false}},
        {"mathDelimiter",  {"#7f0000", "#1a7f1a", "#7fd67f", true,  false}},
        {"mathKeyword",    {"#7f0000", "#0b6e0b", "#a8e6a1", false, false}},
        {"mathText",       {"#007f7f", "#1a7f1a", "#7fd67f", false, false}},
        {"alignment",      {"#ff0000", "#c0392b", "#ff7b72", true,  false}},
        {"escape",         {"#7f7f00", "#6b4fbb", "#c3a6ff", false, false}},
        {"verbatim",       {"#7f007f", "#5a5a5a", "#b0b0b0", false, false}},
        {"picture",        {"#00007f", "#3d6b8f", "#8cc4e8", false, false}},
        {"pictureKeyword", {"#ff0000", "#1b4f72", "#b5dcf5", true,  false}},
    };
    return d;
}

QString s_nativeStyle;
QString s_nativeIconTheme;
bool s_captured = false;
bool s_paletteSet = false;   // we replaced the platform palette (Classic, or Light/Dark before Qt 6.8)

/** @brief Records the platform's style and icon theme, once, before they are changed. */
void captureNative()
{
    if (s_captured) return;
    s_captured = true;
    s_nativeStyle = QApplication::style()->name();
    s_nativeIconTheme = QIcon::themeName();
}

/** @brief Back to the platform style and palette, so the app keeps following macOS light/dark. */
void restoreNative()
{
    if (QApplication::style()->name() != s_nativeStyle)
        QApplication::setStyle(QStyleFactory::create(s_nativeStyle));
    if (s_paletteSet) {
        QApplication::setPalette(QPalette());   // no roles set: the platform palette applies
        s_paletteSet = false;
    }
}

/**
 * @brief Sets the application palette and records that it was changed.
 *
 * @param p New palette.
 */
void setPalette(const QPalette &p)
{
    QApplication::setPalette(p);
    s_paletteSet = true;
}

/** @brief A dark palette for Qt versions that cannot switch the color scheme. */
[[maybe_unused]] QPalette darkPalette()
{
    QPalette p;
    const QColor window("#2b2b2b"), base("#1e1e1e"), text("#e6e6e6"), mid("#3c3c3c");
    p.setColor(QPalette::Window, window);
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, base);
    p.setColor(QPalette::AlternateBase, QColor("#262626"));
    p.setColor(QPalette::ToolTipBase, window);
    p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::PlaceholderText, QColor("#8a8a8a"));
    p.setColor(QPalette::Button, mid);
    p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::BrightText, Qt::red);
    p.setColor(QPalette::Highlight, QColor("#3d7bd9"));
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::Link, QColor("#6ea8ff"));
    p.setColor(QPalette::Mid, QColor("#444444"));
    p.setColor(QPalette::Disabled, QPalette::Text, QColor("#777777"));
    p.setColor(QPalette::Disabled, QPalette::ButtonText, QColor("#777777"));
    p.setColor(QPalette::Disabled, QPalette::WindowText, QColor("#777777"));
    return p;
}

} // namespace

QVariant defaultValue(const QString &key) { return defaults().value(key); }

QVariant value(const QString &key)
{
    QSettings s;
    return s.contains(key) ? s.value(key) : defaultValue(key);
}

void setValue(const QString &key, const QVariant &v) { QSettings().setValue(key, v); }
void reset(const QString &key) { QSettings().remove(key); }

const QList<SyntaxRole> &syntaxRoles()
{
    static const QList<SyntaxRole> r = {
        {"normal", QT_TRANSLATE_NOOP("Prefs", "Normal text")},
        {"background", QT_TRANSLATE_NOOP("Prefs", "Background")},
        {"comment", QT_TRANSLATE_NOOP("Prefs", "Comment")},
        {"keyword", QT_TRANSLATE_NOOP("Prefs", "LaTeX/TeX keyword")},
        {"sectioning", QT_TRANSLATE_NOOP("Prefs", "Sectioning")},
        {"environment", QT_TRANSLATE_NOOP("Prefs", "Environment")},
        {"reference", QT_TRANSLATE_NOOP("Prefs", "Label, reference, citation")},
        {"mathDelimiter", QT_TRANSLATE_NOOP("Prefs", "Math delimiter")},
        {"mathKeyword", QT_TRANSLATE_NOOP("Prefs", "Math keyword")},
        {"mathText", QT_TRANSLATE_NOOP("Prefs", "Math text")},
        {"alignment", QT_TRANSLATE_NOOP("Prefs", "Alignment character (&, \\\\)")},
        {"escape", QT_TRANSLATE_NOOP("Prefs", "Escape sequence (\\%, \\$ …)")},
        {"verbatim", QT_TRANSLATE_NOOP("Prefs", "Verbatim block")},
        {"picture", QT_TRANSLATE_NOOP("Prefs", "Picture (picture, tikzpicture)")},
        {"pictureKeyword", QT_TRANSLATE_NOOP("Prefs", "Picture keyword")},
    };
    return r;
}

QStringList syntaxPalettes() { return {"classic", "light", "dark"}; }

QString effectivePalette()
{
    const QString scheme = text(ColorScheme);
    if (scheme == "classic" || scheme == "light" || scheme == "dark") return scheme;
    return QApplication::palette().color(QPalette::Base).lightness() < 128 ? "dark" : "light";
}

QString syntaxKey(const QString &palette, const QString &role, const QString &attr)
{
    return QString("syntax/%1/%2/%3").arg(palette, role, attr);
}

QColor defaultSyntaxColor(const QString &palette, const QString &role)
{
    const Defaults3 d = syntaxDefaults().value(role, {"#000000", "#000000", "#ffffff", false, false});
    return QColor(palette == "classic" ? d.classic : palette == "dark" ? d.dark : d.light);
}

QColor syntaxColor(const QString &palette, const QString &role)
{
    const QVariant v = QSettings().value(syntaxKey(palette, role, "color"));
    const QColor c(v.toString());
    return c.isValid() ? c : defaultSyntaxColor(palette, role);
}

bool defaultSyntaxBold(const QString &role) { return syntaxDefaults().value(role).bold; }
bool defaultSyntaxItalic(const QString &role) { return syntaxDefaults().value(role).italic; }

bool syntaxBold(const QString &palette, const QString &role)
{
    return QSettings().value(syntaxKey(palette, role, "bold"), defaultSyntaxBold(role)).toBool();
}

bool syntaxItalic(const QString &palette, const QString &role)
{
    return QSettings().value(syntaxKey(palette, role, "italic"), defaultSyntaxItalic(role)).toBool();
}

QFont editorFont()
{
    QFont f = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    const QString family = text(EditorFont);
    if (!family.isEmpty()) f.setFamily(family);
    f.setPointSize(qBound(6, number(EditorFontSize), 72));
    return f;
}

QFont syntaxFont()
{
    QFont f = editorFont();
    const QString family = text(SyntaxFont);
    if (!family.isEmpty()) f.setFamily(family);
    if (number(SyntaxFontSize) > 0) f.setPointSize(number(SyntaxFontSize));
    return f;
}

QString latexmkProgram() { return text(BuildProgram); }
QStringList latexmkArguments() { return QProcess::splitCommand(text(BuildArgs)); }
QString extraPath() { return text(BuildPath); }
QString defaultBuildArgs() { return kDefaultArgs; }
QString defaultBuildPath() { return kDefaultPath; }

QString findProgram(const QString &program)
{
    if (QFileInfo(program).isAbsolute()) return program;
    QString found = QStandardPaths::findExecutable(program, extraPath().split(':', Qt::SkipEmptyParts));
    if (found.isEmpty()) found = QStandardPaths::findExecutable(program);
    return found;
}

QProcessEnvironment environment()
{
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("PATH", extraPath() + ":" + env.value("PATH"));
    return env;
}

QStringList encodings() { return {"UTF-8", "UTF-16", "UTF-16LE", "UTF-16BE", "UTF-32", "ISO-8859-1"}; }

void applyToApplication()
{
    captureNative();
    const QString style = text(Style);

    // Style and color scheme of the windows.
    if (style == "classic") {
        QApplication::setStyle(QStyleFactory::create("Fusion"));
        setPalette(QApplication::style()->standardPalette());
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Light);
#endif
    } else {
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        restoreNative();
        QGuiApplication::styleHints()->setColorScheme(
            style == "light" ? Qt::ColorScheme::Light : style == "dark" ? Qt::ColorScheme::Dark
                                                                        : Qt::ColorScheme::Unknown);
#else
        if (style == "light" || style == "dark") {
            QApplication::setStyle(QStyleFactory::create("Fusion"));
            setPalette(style == "dark" ? darkPalette() : QApplication::style()->standardPalette());
        } else {
            restoreNative();
        }
#endif
    }

    // Font of menus, dialogs, panes.
    QFont f = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
    if (!text(UiFont).isEmpty()) f.setFamily(text(UiFont));
    f.setPointSize(qBound(9, number(UiFontSize), 16));
    QApplication::setFont(f);

    // Icon theme.
    const QString theme = text(IconTheme);
    QIcon::setThemeName(theme.isEmpty() ? s_nativeIconTheme : theme);
}

void installTranslators(QApplication &app)
{
    const QString lang = text(Language);
    if (lang.isEmpty()) return;
    QLocale::setDefault(QLocale(lang));
    auto *qt = new QTranslator(&app);
    if (qt->load("qtbase_" + lang, QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
        app.installTranslator(qt);
    auto *own = new QTranslator(&app);
    const QString dir = QApplication::applicationDirPath() + "/../Resources/translations";
    if (own->load("mastertex_" + lang, dir) || own->load("mastertex_" + lang, ":/translations"))
        app.installTranslator(own);
}

} // namespace Prefs

Preferences *Preferences::instance()
{
    static Preferences *p = [] {
        auto *prefs = new Preferences(qApp);
        prefs->m_lastPalette = Prefs::effectivePalette();
        qApp->installEventFilter(prefs);
        return prefs;
    }();
    return p;
}

bool Preferences::eventFilter(QObject *obj, QEvent *ev)
{
    if (obj == qApp && ev->type() == QEvent::ApplicationPaletteChange) {
        const QString now = Prefs::effectivePalette();
        if (now != m_lastPalette) {
            m_lastPalette = now;
            QTimer::singleShot(0, this, [this]() { emit changed(); });
        }
    }
    return QObject::eventFilter(obj, ev);
}

// ---------------------------------------------------------------------------
// Keychain

namespace Secrets {

#ifdef Q_OS_MACOS
namespace {
const char *kService = "org.mastertex.MasterTex";

/**
 * @brief A query dictionary for one generic-password item; the caller releases it.
 *
 * @param account Name of the secret.
 */
CFMutableDictionaryRef query(const QString &account)
{
    CFMutableDictionaryRef q = CFDictionaryCreateMutable(nullptr, 0, &kCFTypeDictionaryKeyCallBacks,
                                                         &kCFTypeDictionaryValueCallBacks);
    CFStringRef service = QString(kService).toCFString();
    CFStringRef acc = account.toCFString();
    CFDictionarySetValue(q, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(q, kSecAttrService, service);
    CFDictionarySetValue(q, kSecAttrAccount, acc);
    CFRelease(service);
    CFRelease(acc);
    return q;
}

/**
 * @brief The text of a Keychain error.
 *
 * @param st Status code.
 */
QString message(OSStatus st)
{
    CFStringRef s = SecCopyErrorMessageString(st, nullptr);
    if (!s) return QString("Keychain error %1").arg(st);
    const QString m = QString::fromCFString(s);
    CFRelease(s);
    return m;
}
} // namespace

bool available() { return true; }

bool has(const QString &account)
{
    CFMutableDictionaryRef q = query(account);
    CFDictionarySetValue(q, kSecReturnAttributes, kCFBooleanTrue);
    CFTypeRef result = nullptr;
    const OSStatus st = SecItemCopyMatching(q, &result);
    if (result) CFRelease(result);
    CFRelease(q);
    return st == errSecSuccess;
}

QString read(const QString &account)
{
    CFMutableDictionaryRef q = query(account);
    CFDictionarySetValue(q, kSecReturnData, kCFBooleanTrue);
    CFDictionarySetValue(q, kSecMatchLimit, kSecMatchLimitOne);
    CFTypeRef result = nullptr;
    const OSStatus st = SecItemCopyMatching(q, &result);
    CFRelease(q);
    if (st != errSecSuccess || !result) return QString();
    const QByteArray bytes = QByteArray::fromCFData(static_cast<CFDataRef>(result));
    CFRelease(result);
    return QString::fromUtf8(bytes);
}

bool write(const QString &account, const QString &secret, QString *error)
{
    if (secret.isEmpty()) return remove(account);
    CFDataRef data = secret.toUtf8().toCFData();
    CFMutableDictionaryRef q = query(account);
    OSStatus st;
    if (has(account)) {
        CFMutableDictionaryRef upd = CFDictionaryCreateMutable(nullptr, 0, &kCFTypeDictionaryKeyCallBacks,
                                                               &kCFTypeDictionaryValueCallBacks);
        CFDictionarySetValue(upd, kSecValueData, data);
        st = SecItemUpdate(q, upd);
        CFRelease(upd);
    } else {
        CFDictionarySetValue(q, kSecValueData, data);
        st = SecItemAdd(q, nullptr);
    }
    CFRelease(q);
    CFRelease(data);
    if (st != errSecSuccess && error) *error = message(st);
    return st == errSecSuccess;
}

bool remove(const QString &account)
{
    CFMutableDictionaryRef q = query(account);
    const OSStatus st = SecItemDelete(q);
    CFRelease(q);
    return st == errSecSuccess || st == errSecItemNotFound;
}

#else

bool available() { return false; }
bool has(const QString &) { return false; }
QString read(const QString &) { return QString(); }
bool write(const QString &, const QString &, QString *error)
{
    if (error) *error = QObject::tr("Passwords can only be stored in the macOS Keychain.");
    return false;
}
bool remove(const QString &) { return true; }

#endif

} // namespace Secrets
