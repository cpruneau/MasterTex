#pragma once
// MasterTex > Preferences… : one tab per area of the app.
// Values are stored through Prefs (QSettings) and secrets through Secrets
// (macOS Keychain). OK and Apply store them and emit Preferences::changed().

#include "Shortcuts.h"

#include <QDialog>
#include <QHash>
#include <QMap>
#include <QVariant>
#include <functional>

class QCheckBox;
class QComboBox;
class QFormLayout;
class QGroupBox;
class QLineEdit;
class QSpinBox;
class QTabWidget;
class QTableWidget;
class QTreeWidget;
class QTreeWidgetItem;
class QVBoxLayout;
class QWidget;

class PreferencesDialog : public QDialog {
    Q_OBJECT
public:
    explicit PreferencesDialog(QWidget *parent = nullptr);
    void accept() override;

private:
    // One control bound to one setting.
    struct Binding {
        QString key;
        int tab;
        std::function<void(const QVariant &)> set;
        std::function<QVariant()> get;
    };

    void addTab(QWidget *page, const QString &title);
    QVBoxLayout *newPage(const QString &title);
    QGroupBox *group(QVBoxLayout *page, const QString &title, QFormLayout **form, bool pending = false);

    QCheckBox *check(const char *key, const QString &label);
    QComboBox *combo(const char *key, const QList<QPair<QString, QString>> &items, bool editable = false);
    QSpinBox *spin(const char *key, int min, int max, const QString &suffix = QString());
    QLineEdit *line(const char *key, const QString &placeholder = QString());
    QWidget *fileField(const char *key, const QString &caption, const QString &filter, bool directory = false);
    QWidget *colorButton(const char *key);
    QComboBox *fontCombo(const char *key, const QString &defaultLabel, QCheckBox *monospaceOnly);
    QWidget *secretField(const QString &account);
    void bind(const char *key, std::function<void(const QVariant &)> set, std::function<QVariant()> get);

    void buildGeneral();
    void buildBuild();
    void buildShortcuts();
    void buildEditor();
    void buildSyntax();
    void buildCompletion();
    void buildLanguage();
    void buildPdf();
    void buildVcs();
    void buildReview();

    void loadAll();
    void restoreDefaults();     // current tab only
    void apply();

    // Shortcuts tab
    void fillShortcuts();
    void markShortcutConflicts();
    QList<QKeySequence> shortcutsOf(const Shortcuts::Entry &e) const;

    // Syntax tab
    struct SyntaxStyle { QColor color; bool bold = false; bool italic = false; };
    void loadSyntax();
    void showSyntaxPalette();
    void saveSyntax();

    QTabWidget *m_tabs;
    QList<Binding> m_bindings;
    int m_buildingTab = 0;

    // secrets: account -> {edit, remove requested}
    struct Secret { QLineEdit *edit; bool remove = false; };
    QHash<QString, Secret> m_secrets;

    // Shortcuts
    QList<Shortcuts::Entry> m_entries;
    QMap<QString, QList<QKeySequence>> m_shortcuts;   // working copy of the overrides
    QTreeWidget *m_shortcutTree = nullptr;
    QLineEdit *m_shortcutFilter = nullptr;
    QComboBox *m_shortcutView = nullptr;
    bool m_shortcutsTouched = false;

    // Syntax
    QHash<QString, QHash<QString, SyntaxStyle>> m_syntax;   // palette -> role -> style
    QComboBox *m_syntaxPalette = nullptr;
    QTableWidget *m_syntaxTable = nullptr;
    bool m_syntaxTouched = false;

    // Ignored language-checking rules
    QTableWidget *m_rulesTable = nullptr;
};
