#pragma once

/**
 * @file PreferencesDialog.h
 * @brief MasterTex > Preferences… : one tab per area of the app.
 *
 * Values are stored through Prefs (QSettings) and secrets through Secrets (macOS Keychain). OK and
 * Apply store them and emit Preferences::changed().
 */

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

/** @brief The Preferences window. */
class PreferencesDialog : public QDialog {
    Q_OBJECT
public:
    /**
     * @brief Creates the dialog and loads the current settings.
     *
     * @param parent Parent widget.
     */
    explicit PreferencesDialog(QWidget *parent = nullptr);
    /** @brief Stores the settings and closes. */
    void accept() override;

private:
    /** @brief One control bound to one setting. */
    struct Binding {
        QString key;
        int tab;
        std::function<void(const QVariant &)> set;
        std::function<QVariant()> get;
    };

    /**
     * @brief Adds a tab.
     *
     * @param page Content of the tab.
     * @param title Title.
     */
    void addTab(QWidget *page, const QString &title);

    /**
     * @brief Adds a scrolling tab.
     *
     * @param title Title.
     * @return Layout to fill.
     */
    QVBoxLayout *newPage(const QString &title);

    /**
     * @brief Adds a titled group with a form.
     *
     * @param page Layout of the tab.
     * @param title Title.
     * @param[out] form The form to fill.
     * @param pending Add a note that these settings have no effect yet.
     */
    QGroupBox *group(QVBoxLayout *page, const QString &title, QFormLayout **form, bool pending = false);

    /**
     * @brief Creates a check box bound to a setting.
     *
     * @param key Setting key.
     * @param label Text.
     */
    QCheckBox *check(const char *key, const QString &label);

    /**
     * @brief Creates a drop-down list bound to a setting.
     *
     * @param key Setting key.
     * @param items Pairs of stored value and text.
     * @param editable Let the user type another value.
     */
    QComboBox *combo(const char *key, const QList<QPair<QString, QString>> &items, bool editable = false);

    /**
     * @brief Creates a number field bound to a setting.
     *
     * @param key Setting key.
     * @param min Smallest value.
     * @param max Largest value.
     * @param suffix Unit shown after the number.
     */
    QSpinBox *spin(const char *key, int min, int max, const QString &suffix = QString());

    /**
     * @brief Creates a text field bound to a setting.
     *
     * @param key Setting key.
     * @param placeholder Text shown when it is empty.
     */
    QLineEdit *line(const char *key, const QString &placeholder = QString());

    /**
     * @brief Creates a path field with a Choose… button, bound to a setting.
     *
     * @param key Setting key.
     * @param caption Title of the file dialog.
     * @param filter File filter.
     * @param directory Choose a folder instead of a file.
     */
    QWidget *fileField(const char *key, const QString &caption, const QString &filter, bool directory = false);

    /**
     * @brief Creates a color button bound to a setting.
     *
     * @param key Setting key.
     */
    QWidget *colorButton(const char *key);

    /**
     * @brief Creates a list of font families bound to a setting.
     *
     * @param key Setting key.
     * @param defaultLabel Text of the entry for the default font.
     * @param monospaceOnly Check box that limits the list to fixed-width fonts; may be null.
     */
    QComboBox *fontCombo(const char *key, const QString &defaultLabel, QCheckBox *monospaceOnly);

    /**
     * @brief Creates a password field for a secret; the stored secret is never shown.
     *
     * @param account Name of the secret.
     */
    QWidget *secretField(const QString &account);

    /**
     * @brief Connects a control to a setting on the current tab.
     *
     * @param key Setting key.
     * @param set Shows a value in the control.
     * @param get Reads the value from the control.
     */
    void bind(const char *key, std::function<void(const QVariant &)> set, std::function<QVariant()> get);

    /** @brief Builds the General tab. */
    void buildGeneral();
    /** @brief Builds the Build tab. */
    void buildBuild();
    /** @brief Builds the Shortcuts tab. */
    void buildShortcuts();
    /** @brief Builds the Editor tab. */
    void buildEditor();
    /** @brief Builds the Syntax Highlighting tab. */
    void buildSyntax();
    /** @brief Builds the Completion tab. */
    void buildCompletion();
    /** @brief Builds the Language Checking tab. */
    void buildLanguage();
    /** @brief Builds the Internal PDF Viewer tab. */
    void buildPdf();
    /** @brief Builds the SVN/GIT tab. */
    void buildVcs();
    /** @brief Builds the Review tab. */
    void buildReview();

    /** @brief Shows the stored settings. */
    void loadAll();
    /** @brief Shows the default settings on the current tab only. */
    void restoreDefaults();     // current tab only
    /** @brief Stores the settings and emits Preferences::changed(). */
    void apply();

    // Shortcuts tab
    /** @brief Lists the commands that match the filter, with their shortcuts. */
    void fillShortcuts();
    /** @brief Marks shortcuts used by more than one command. */
    void markShortcutConflicts();

    /**
     * @brief The shortcuts of a command as edited in the dialog.
     *
     * @param e Command.
     */
    QList<QKeySequence> shortcutsOf(const Shortcuts::Entry &e) const;

    // Syntax tab
    /** @brief Color and font style of a syntax role. */
    struct SyntaxStyle { QColor color; bool bold = false; bool italic = false; };
    /** @brief Reads the styles of all color schemes. */
    void loadSyntax();
    /** @brief Shows the styles of the chosen color scheme. */
    void showSyntaxPalette();
    /** @brief Stores the styles that differ from the defaults. */
    void saveSyntax();

    QTabWidget *m_tabs;
    QList<Binding> m_bindings;
    int m_buildingTab = 0;

    // secrets: account -> {edit, remove requested}
    /** @brief State of a password field. */
    struct Secret { QLineEdit *edit; bool remove = false; };
    QHash<QString, Secret> m_secrets;

    // Shortcuts
    QList<Shortcuts::Entry> m_entries;
    QMap<QString, QList<QKeySequence>> m_shortcuts;   ///< working copy of the overrides
    QTreeWidget *m_shortcutTree = nullptr;
    QLineEdit *m_shortcutFilter = nullptr;
    QComboBox *m_shortcutView = nullptr;
    bool m_shortcutsTouched = false;

    // Syntax
    QHash<QString, QHash<QString, SyntaxStyle>> m_syntax;   ///< palette -> role -> style
    QComboBox *m_syntaxPalette = nullptr;
    QTableWidget *m_syntaxTable = nullptr;
    bool m_syntaxTouched = false;

    // Ignored language-checking rules
    QTableWidget *m_rulesTable = nullptr;
};
