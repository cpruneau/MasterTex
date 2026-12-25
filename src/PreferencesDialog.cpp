/**
 * @file PreferencesDialog.cpp
 * @brief Implementation of the Preferences window.
 */

#include "PreferencesDialog.h"

#include "Preferences.h"
#include "Review.h"
#include "Spelling.h"

#include <QApplication>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLibraryInfo>
#include <QLineEdit>
#include <QLocale>
#include <QMainWindow>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSet>
#include <QSettings>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableWidget>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

const char *kPendingNote = QT_TRANSLATE_NOOP("PreferencesDialog",
    "Not active yet — these settings are saved now and used once the feature is added to MasterTex.");

/**
 * @brief Creates an explanatory note in gray.
 *
 * @param text Text.
 */
QLabel *grayNote(const QString &text)
{
    auto *l = new QLabel(text);
    l->setWordWrap(true);
    l->setStyleSheet("color: gray;");
    return l;
}

/**
 * @brief A small icon filled with a color.
 *
 * @param c Color.
 */
QIcon swatch(const QColor &c)
{
    QPixmap pm(28, 14);
    pm.fill(c);
    return QIcon(pm);
}

/**
 * @brief One of a command's shortcuts as text, or an empty string.
 *
 * @param keys Shortcuts.
 * @param index Which one.
 */
QString keysText(const QList<QKeySequence> &keys, int index)
{
    return index < keys.size() ? keys[index].toString(QKeySequence::NativeText) : QString();
}

} // namespace

PreferencesDialog::PreferencesDialog(QWidget *parent) : QDialog(parent)
{
    setWindowTitle(tr("Preferences"));
    auto *outer = new QVBoxLayout(this);
    m_tabs = new QTabWidget;
    m_tabs->setUsesScrollButtons(true);
    outer->addWidget(m_tabs);

    buildGeneral();
    buildShortcuts();
    buildEditor();
    buildSyntax();
    buildCompletion();
    buildLanguage();
    buildPdf();
    buildVcs();
    buildReview();
    buildBuild();

    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Apply
                                    | QDialogButtonBox::RestoreDefaults);
    bb->button(QDialogButtonBox::RestoreDefaults)->setToolTip(tr("Restore the defaults of the tab shown"));
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(bb->button(QDialogButtonBox::Apply), &QPushButton::clicked, this, &PreferencesDialog::apply);
    connect(bb->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, this,
            &PreferencesDialog::restoreDefaults);
    outer->addWidget(bb);

    loadAll();
    m_tabs->setCurrentIndex(qBound(0, QSettings().value("preferences/lastTab", 0).toInt(), m_tabs->count() - 1));
    resize(820, 660);
}

// ---------------------------------------------------------------------------
// Building blocks

void PreferencesDialog::addTab(QWidget *page, const QString &title)
{
    m_tabs->addTab(page, title);
}

QVBoxLayout *PreferencesDialog::newPage(const QString &title)
{
    auto *content = new QWidget;
    auto *lay = new QVBoxLayout(content);
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(content);
    m_buildingTab = m_tabs->count();
    addTab(scroll, title);
    return lay;
}

QGroupBox *PreferencesDialog::group(QVBoxLayout *page, const QString &title, QFormLayout **form, bool pending)
{
    auto *box = new QGroupBox(title);
    auto *v = new QVBoxLayout(box);
    if (pending) {
        auto *n = grayNote(tr(kPendingNote));
        QFont f = n->font();
        f.setItalic(true);
        n->setFont(f);
        v->addWidget(n);
    }
    auto *f = new QFormLayout;
    f->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    v->addLayout(f);
    page->addWidget(box);
    *form = f;
    return box;
}

void PreferencesDialog::bind(const char *key, std::function<void(const QVariant &)> set,
                             std::function<QVariant()> get)
{
    m_bindings.push_back({QString::fromLatin1(key), m_buildingTab, std::move(set), std::move(get)});
}

QCheckBox *PreferencesDialog::check(const char *key, const QString &label)
{
    auto *c = new QCheckBox(label);
    bind(key, [c](const QVariant &v) { c->setChecked(v.toBool()); }, [c]() { return QVariant(c->isChecked()); });
    return c;
}

QComboBox *PreferencesDialog::combo(const char *key, const QList<QPair<QString, QString>> &items, bool editable)
{
    auto *c = new QComboBox;
    c->setEditable(editable);
    for (const auto &it : items) c->addItem(it.second, it.first);
    bind(key,
         [c](const QVariant &v) {
             const int i = c->findData(v.toString());
             if (i >= 0) c->setCurrentIndex(i);
             else if (c->isEditable()) c->setEditText(v.toString());
             else c->setCurrentIndex(0);
         },
         [c]() {
             if (c->isEditable() && c->findText(c->currentText()) < 0) return QVariant(c->currentText().trimmed());
             return c->currentData();
         });
    return c;
}

QSpinBox *PreferencesDialog::spin(const char *key, int min, int max, const QString &suffix)
{
    auto *s = new QSpinBox;
    s->setRange(min, max);
    s->setSuffix(suffix);
    bind(key, [s](const QVariant &v) { s->setValue(v.toInt()); }, [s]() { return QVariant(s->value()); });
    return s;
}

QLineEdit *PreferencesDialog::line(const char *key, const QString &placeholder)
{
    auto *e = new QLineEdit;
    e->setPlaceholderText(placeholder);
    bind(key, [e](const QVariant &v) { e->setText(v.toString()); }, [e]() { return QVariant(e->text().trimmed()); });
    return e;
}

QWidget *PreferencesDialog::fileField(const char *key, const QString &caption, const QString &filter, bool directory)
{
    auto *w = new QWidget;
    auto *h = new QHBoxLayout(w);
    h->setContentsMargins(0, 0, 0, 0);
    QLineEdit *e = line(key);
    auto *b = new QPushButton(tr("Choose…"));
    h->addWidget(e, 1);
    h->addWidget(b);
    connect(b, &QPushButton::clicked, this, [this, e, caption, filter, directory]() {
        const QString start = e->text().isEmpty() ? QDir::homePath() : e->text();
        const QString f = directory ? QFileDialog::getExistingDirectory(this, caption, start)
                                    : QFileDialog::getOpenFileName(this, caption, start, filter);
        if (!f.isEmpty()) e->setText(f);
    });
    return w;
}

QWidget *PreferencesDialog::colorButton(const char *key)
{
    auto *b = new QPushButton;
    b->setProperty("color", QColor(Qt::red));
    auto show = [b](const QColor &c) {
        b->setProperty("color", c);
        b->setIcon(swatch(c));
        b->setText(c.name());
    };
    connect(b, &QPushButton::clicked, this, [this, b, show]() {
        const QColor c = QColorDialog::getColor(b->property("color").value<QColor>(), this);
        if (c.isValid()) show(c);
    });
    bind(key, [show](const QVariant &v) { show(QColor(v.toString()).isValid() ? QColor(v.toString()) : v.value<QColor>()); },
         [b]() { return QVariant(b->property("color").value<QColor>().name()); });
    return b;
}

QComboBox *PreferencesDialog::fontCombo(const char *key, const QString &defaultLabel, QCheckBox *monospaceOnly)
{
    auto *c = new QComboBox;
    auto fill = [c, defaultLabel, monospaceOnly]() {
        const QString current = c->currentData().toString();
        c->clear();
        c->addItem(defaultLabel, QString());
        for (const QString &fam : QFontDatabase::families()) {
            if (QFontDatabase::isPrivateFamily(fam)) continue;
            if (monospaceOnly && monospaceOnly->isChecked() && !QFontDatabase::isFixedPitch(fam)) continue;
            c->addItem(fam, fam);
        }
        const int i = c->findData(current);
        c->setCurrentIndex(i >= 0 ? i : 0);
    };
    fill();
    if (monospaceOnly) connect(monospaceOnly, &QCheckBox::toggled, c, fill);
    bind(key,
         [c](const QVariant &v) {
             int i = c->findData(v.toString());
             if (i < 0 && !v.toString().isEmpty()) {   // a family hidden by the filter or not installed
                 c->addItem(v.toString(), v.toString());
                 i = c->count() - 1;
             }
             c->setCurrentIndex(qMax(0, i));
         },
         [c]() { return c->currentData(); });
    return c;
}

QWidget *PreferencesDialog::secretField(const QString &account)
{
    auto *w = new QWidget;
    auto *h = new QHBoxLayout(w);
    h->setContentsMargins(0, 0, 0, 0);
    auto *e = new QLineEdit;
    e->setEchoMode(QLineEdit::Password);
    auto *remove = new QPushButton(tr("Remove"));
    h->addWidget(e, 1);
    h->addWidget(remove);
    if (!Secrets::available()) {
        e->setEnabled(false);
        remove->setEnabled(false);
        e->setPlaceholderText(tr("Only stored on macOS (Keychain)"));
    } else if (Secrets::has(account)) {
        e->setPlaceholderText(tr("Stored in the Keychain — type to replace"));
    } else {
        e->setPlaceholderText(tr("Not set (kept in the Keychain)"));
        remove->setEnabled(false);
    }
    m_secrets.insert(account, {e, false});
    connect(remove, &QPushButton::clicked, this, [this, account, e, remove]() {
        m_secrets[account].remove = true;
        e->clear();
        e->setPlaceholderText(tr("Will be removed from the Keychain"));
        remove->setEnabled(false);
    });
    connect(e, &QLineEdit::textEdited, this, [this, account]() { m_secrets[account].remove = false; });
    return w;
}

// ---------------------------------------------------------------------------
// General

void PreferencesDialog::buildGeneral()
{
    QVBoxLayout *page = newPage(tr("General"));
    QFormLayout *f;

    group(page, tr("Appearance"), &f);
    const QList<QPair<QString, QString>> schemes = {
        {"default", tr("Default (follow macOS)")}, {"classic", tr("Classic")}, {"light", tr("Light")}, {"dark", tr("Dark")}};
    f->addRow(tr("Style:"), combo(Prefs::Style, schemes));
    f->addRow(tr("Color scheme (editor):"), combo(Prefs::ColorScheme, schemes));

    QList<QPair<QString, QString>> themes = {{"", tr("System default")}};
    QSet<QString> seen;
    for (const QString &dir : QIcon::themeSearchPaths()) {
        for (const QString &t : QDir(dir).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            if (seen.contains(t) || !QFileInfo::exists(dir + "/" + t + "/index.theme")) continue;
            seen.insert(t);
            themes << qMakePair(t, t);
        }
    }
    auto *iconRow = new QWidget;
    auto *ih = new QHBoxLayout(iconRow);
    ih->setContentsMargins(0, 0, 0, 0);
    ih->addWidget(combo(Prefs::IconTheme, themes), 1);
    ih->addWidget(new QLabel(tr("Toolbar icons:")));
    auto *iconSize = new QComboBox;
    for (auto [px, label] : QList<QPair<int, QString>>{{0, tr("Style default")}, {16, tr("Small")}, {24, tr("Medium")}, {32, tr("Large")}})
        iconSize->addItem(label, px);
    bind(Prefs::ToolbarIcons, [iconSize](const QVariant &v) { iconSize->setCurrentIndex(qMax(0, iconSize->findData(v.toInt()))); },
         [iconSize]() { return iconSize->currentData(); });
    ih->addWidget(iconSize);
    f->addRow(tr("Icons:"), iconRow);

    f->addRow(tr("Font (menus, dialogs, panes):"), fontCombo(Prefs::UiFont, tr("System font"), nullptr));
    f->addRow(tr("Font size:"), spin(Prefs::UiFontSize, 9, 16, tr(" pt")));

    // Languages: English, the user's macOS languages, and those Qt has translations for.
    QStringList codes;
    for (QString l : QLocale::system().uiLanguages()) {
        l.replace('-', '_');
        const QString lang = QLocale(l).name();
        if (!lang.startsWith("en") && !codes.contains(lang) && lang != "C") codes << lang;
    }
    QDir tr_dir(QLibraryInfo::path(QLibraryInfo::TranslationsPath));
    for (const QString &qm : tr_dir.entryList({"qtbase_*.qm"})) {
        const QString lang = qm.mid(7).chopped(3);
        if (!codes.contains(lang) && !lang.startsWith("en")) codes << lang;
    }
    QList<QPair<QString, QString>> langs = {{"", tr("Default (English)")}};
    for (const QString &c : codes) {
        const QLocale loc(c);
        langs << qMakePair(c, QString("%1 — %2").arg(loc.nativeLanguageName(), QLocale::languageToString(loc.language())));
    }
    f->addRow(tr("Language:"), combo(Prefs::Language, langs));
    f->addRow(QString(), grayNote(tr("A new language takes effect after restarting MasterTex. Standard buttons and "
                                     "dialogs follow it; MasterTex's own text is in English for now.")));

    group(page, tr("Startup"), &f);
    f->addRow(check(Prefs::SanityCheck, tr("Sanity check on startup (TeX programs can be found)")));

    QGroupBox *upd = group(page, tr("Updates"), &f, true);
    Q_UNUSED(upd);
    f->addRow(check(Prefs::AutoUpdate, tr("Check for updates automatically")));
    f->addRow(tr("Check every:"), spin(Prefs::UpdateDays, 1, 365, tr(" days")));
    auto *lastRow = new QWidget;
    auto *lh = new QHBoxLayout(lastRow);
    lh->setContentsMargins(0, 0, 0, 0);
    auto *last = new QLabel;
    auto showLast = [last]() {
        const QDateTime t = Prefs::value(Prefs::UpdateLast).toDateTime();
        last->setText(t.isValid() ? QLocale().toString(t, QLocale::ShortFormat) : tr("Never"));
    };
    showLast();
    auto *now = new QPushButton(tr("Check Now"));
    connect(now, &QPushButton::clicked, this, [this, showLast]() {
        Prefs::setValue(Prefs::UpdateLast, QDateTime::currentDateTime());
        showLast();
        QMessageBox::information(this, tr("Check for Updates"),
                                 tr("No update channel is set up for MasterTex yet.\nYou have version %1.")
                                     .arg(QApplication::applicationVersion()));
    });
    lh->addWidget(last, 1);
    lh->addWidget(now);
    f->addRow(tr("Last check:"), lastRow);
    f->addRow(tr("Update level:"),
              combo(Prefs::UpdateLevel, {{"stable", tr("Stable releases")}, {"development", tr("Development versions")}}));
    page->addStretch();
}

// ---------------------------------------------------------------------------
// Build (what used to be Options > Settings)

void PreferencesDialog::buildBuild()
{
    QVBoxLayout *page = newPage(tr("Build"));
    QFormLayout *f;
    group(page, tr("Compiler"), &f);
    f->addRow(tr("Build program:"), line(Prefs::BuildProgram, "latexmk"));
    f->addRow(tr("Arguments:"), line(Prefs::BuildArgs));
    f->addRow(tr("Extra search path:"), line(Prefs::BuildPath));
    f->addRow(QString(), grayNote(tr("Apps started from the Dock don't see your shell's PATH, so TeX's folder is "
                                     "added here (MacTeX: /Library/TeX/texbin). Separate folders with ':'.")));
    page->addStretch();
}

// ---------------------------------------------------------------------------
// Shortcuts

void PreferencesDialog::buildShortcuts()
{
    auto *page = new QWidget;
    auto *v = new QVBoxLayout(page);
    m_buildingTab = m_tabs->count();
    addTab(page, tr("Shortcuts"));

    auto *top = new QHBoxLayout;
    m_shortcutFilter = new QLineEdit;
    m_shortcutFilter->setPlaceholderText(tr("Search commands or keys"));
    m_shortcutFilter->setClearButtonEnabled(true);
    m_shortcutView = new QComboBox;
    m_shortcutView->addItems({tr("All commands"), tr("With a shortcut"), tr("Changed from default"), tr("Conflicts")});
    top->addWidget(m_shortcutFilter, 1);
    top->addWidget(new QLabel(tr("Show:")));
    top->addWidget(m_shortcutView);
    v->addLayout(top);

    m_shortcutTree = new QTreeWidget;
    m_shortcutTree->setColumnCount(4);
    m_shortcutTree->setHeaderLabels({tr("Command"), tr("Default"), tr("Shortcut"), tr("Alternative")});
    m_shortcutTree->setUniformRowHeights(true);
    m_shortcutTree->setAlternatingRowColors(true);
    m_shortcutTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int c = 1; c < 4; ++c) m_shortcutTree->header()->setSectionResizeMode(c, QHeaderView::ResizeToContents);
    v->addWidget(m_shortcutTree, 1);

    // Editor for the selected command
    auto *edit = new QHBoxLayout;
    auto *primary = new QKeySequenceEdit;
    auto *alt = new QKeySequenceEdit;
    auto *clear = new QPushButton(tr("Clear"));
    auto *resetOne = new QPushButton(tr("Default"));
    edit->addWidget(new QLabel(tr("Shortcut:")));
    edit->addWidget(primary, 1);
    edit->addWidget(new QLabel(tr("Alternative:")));
    edit->addWidget(alt, 1);
    edit->addWidget(clear);
    edit->addWidget(resetOne);
    v->addLayout(edit);

    auto *bottom = new QHBoxLayout;
    auto *resetAll = new QPushButton(tr("Reset All to Defaults"));
    auto *imp = new QPushButton(tr("Import Set…"));
    auto *exp = new QPushButton(tr("Export Set…"));
    bottom->addWidget(resetAll);
    bottom->addStretch();
    bottom->addWidget(imp);
    bottom->addWidget(exp);
    v->addLayout(bottom);

    if (auto *mw = qobject_cast<QMainWindow *>(parentWidget())) m_entries = Shortcuts::collect(mw->menuBar());
    if (m_entries.isEmpty())
        v->insertWidget(0, grayNote(tr("Open Preferences from a MasterTex window to edit its menu shortcuts.")));
    m_shortcuts = Shortcuts::overrides();

    auto selectedEntry = [this]() -> int {
        QTreeWidgetItem *it = m_shortcutTree->currentItem();
        return it && it->data(0, Qt::UserRole).isValid() ? it->data(0, Qt::UserRole).toInt() : -1;
    };
    auto setKeys = [this](int i, QList<QKeySequence> keys) {
        keys.removeAll(QKeySequence());
        const Shortcuts::Entry &e = m_entries[i];
        if (keys == e.defaults) m_shortcuts.remove(e.id);
        else m_shortcuts.insert(e.id, keys);
        m_shortcutsTouched = true;
        for (QTreeWidgetItemIterator it(m_shortcutTree); *it; ++it) {
            if ((*it)->data(0, Qt::UserRole).toInt() != i || !(*it)->data(0, Qt::UserRole).isValid()) continue;
            const QList<QKeySequence> now = shortcutsOf(e);
            (*it)->setText(2, keysText(now, 0));
            (*it)->setText(3, keysText(now, 1));
            QFont fnt = (*it)->font(0);
            fnt.setBold(m_shortcuts.contains(e.id));
            for (int c = 0; c < 4; ++c) (*it)->setFont(c, fnt);
        }
        markShortcutConflicts();
    };
    auto fromEdits = [primary, alt]() { return QList<QKeySequence>{primary->keySequence(), alt->keySequence()}; };
    auto editsEnabled = [primary, alt, clear, resetOne](bool on) {
        for (QWidget *w : QList<QWidget *>{primary, alt, clear, resetOne}) w->setEnabled(on);
    };
    editsEnabled(false);

    connect(m_shortcutTree, &QTreeWidget::currentItemChanged, this, [=]() {
        const int i = selectedEntry();
        editsEnabled(i >= 0);
        const QSignalBlocker b1(primary), b2(alt);
        const QList<QKeySequence> keys = i >= 0 ? shortcutsOf(m_entries[i]) : QList<QKeySequence>();
        primary->setKeySequence(keys.value(0));
        alt->setKeySequence(keys.value(1));
    });
    for (QKeySequenceEdit *ed : {primary, alt})
        connect(ed, &QKeySequenceEdit::keySequenceChanged, this, [=]() {
            if (const int i = selectedEntry(); i >= 0) setKeys(i, fromEdits());
        });
    connect(clear, &QPushButton::clicked, this, [=]() {
        const int i = selectedEntry();
        if (i < 0) return;
        const QSignalBlocker b1(primary), b2(alt);
        primary->clear();
        alt->clear();
        setKeys(i, {});
    });
    connect(resetOne, &QPushButton::clicked, this, [=]() {
        const int i = selectedEntry();
        if (i < 0) return;
        const QSignalBlocker b1(primary), b2(alt);
        primary->setKeySequence(m_entries[i].defaults.value(0));
        alt->setKeySequence(m_entries[i].defaults.value(1));
        setKeys(i, m_entries[i].defaults);
    });
    connect(resetAll, &QPushButton::clicked, this, [this]() {
        m_shortcuts.clear();
        m_shortcutsTouched = true;
        fillShortcuts();
    });
    connect(exp, &QPushButton::clicked, this, [this]() {
        const QString file = QFileDialog::getSaveFileName(this, tr("Export Shortcut Set"),
                                                          QDir::homePath() + "/MasterTex-shortcuts.ini",
                                                          tr("Shortcut sets (*.ini)"));
        if (file.isEmpty()) return;
        // Export the complete current set, so it can be shared as it is.
        QMap<QString, QList<QKeySequence>> all;
        for (const auto &e : m_entries) all.insert(e.id, shortcutsOf(e));
        if (!Shortcuts::exportSet(file, all))
            QMessageBox::warning(this, tr("Export Shortcut Set"), tr("Could not write %1.").arg(file));
    });
    connect(imp, &QPushButton::clicked, this, [this]() {
        const QString file = QFileDialog::getOpenFileName(this, tr("Import Shortcut Set"), QDir::homePath(),
                                                          tr("Shortcut sets (*.ini)"));
        if (file.isEmpty()) return;
        bool ok = false;
        const auto set = Shortcuts::importSet(file, &ok);
        if (!ok) {
            QMessageBox::warning(this, tr("Import Shortcut Set"), tr("%1 is not a MasterTex shortcut set.").arg(file));
            return;
        }
        int used = 0;
        for (const auto &e : m_entries) {
            if (!set.contains(e.id)) continue;
            ++used;
            if (set.value(e.id) == e.defaults) m_shortcuts.remove(e.id);
            else m_shortcuts.insert(e.id, set.value(e.id));
        }
        m_shortcutsTouched = true;
        fillShortcuts();
        QMessageBox::information(this, tr("Import Shortcut Set"),
                                 tr("Imported shortcuts for %1 of %2 commands in the set.").arg(used).arg(set.size()));
    });
    connect(m_shortcutFilter, &QLineEdit::textChanged, this, &PreferencesDialog::fillShortcuts);
    connect(m_shortcutView, &QComboBox::currentIndexChanged, this, &PreferencesDialog::fillShortcuts);
}

QList<QKeySequence> PreferencesDialog::shortcutsOf(const Shortcuts::Entry &e) const
{
    return m_shortcuts.contains(e.id) ? m_shortcuts.value(e.id) : e.defaults;
}

void PreferencesDialog::fillShortcuts()
{
    m_shortcutTree->clear();
    const QString filter = m_shortcutFilter->text().trimmed();
    const int view = m_shortcutView->currentIndex();

    // Keys used by more than one command.
    QHash<QKeySequence, int> uses;
    for (const auto &e : m_entries)
        for (const QKeySequence &k : shortcutsOf(e)) uses[k]++;

    QHash<QString, QTreeWidgetItem *> menus;
    for (int i = 0; i < m_entries.size(); ++i) {
        const Shortcuts::Entry &e = m_entries[i];
        const QList<QKeySequence> keys = shortcutsOf(e);
        const bool changed = m_shortcuts.contains(e.id);
        bool conflict = false;
        for (const QKeySequence &k : keys) conflict |= uses.value(k) > 1;
        if (view == 1 && keys.isEmpty()) continue;
        if (view == 2 && !changed) continue;
        if (view == 3 && !conflict) continue;
        const QString name = e.path.mid(1).join(" › ");
        if (!filter.isEmpty() && !name.contains(filter, Qt::CaseInsensitive)
            && !keysText(keys, 0).contains(filter, Qt::CaseInsensitive)
            && !keysText(keys, 1).contains(filter, Qt::CaseInsensitive))
            continue;
        QTreeWidgetItem *&menu = menus[e.path.first()];
        if (!menu) {
            menu = new QTreeWidgetItem(m_shortcutTree, {e.path.first()});
            QFont fnt = menu->font(0);
            fnt.setBold(true);
            menu->setFont(0, fnt);
            menu->setFirstColumnSpanned(true);
        }
        QStringList defaults;
        for (const QKeySequence &k : e.defaults) defaults << k.toString(QKeySequence::NativeText);
        auto *item = new QTreeWidgetItem(menu, {name, defaults.join(", "), keysText(keys, 0), keysText(keys, 1)});
        item->setData(0, Qt::UserRole, i);
        if (changed) {
            QFont fnt = item->font(0);
            fnt.setBold(true);
            for (int c = 0; c < 4; ++c) item->setFont(c, fnt);
        }
    }
    m_shortcutTree->expandAll();
    markShortcutConflicts();
}

void PreferencesDialog::markShortcutConflicts()
{
    QHash<QKeySequence, QStringList> uses;
    for (const auto &e : m_entries)
        for (const QKeySequence &k : shortcutsOf(e)) uses[k] << e.path.mid(1).join(" › ");
    for (QTreeWidgetItemIterator it(m_shortcutTree); *it; ++it) {
        if (!(*it)->data(0, Qt::UserRole).isValid()) continue;
        const Shortcuts::Entry &e = m_entries[(*it)->data(0, Qt::UserRole).toInt()];
        const QList<QKeySequence> keys = shortcutsOf(e);
        for (int c = 2; c < 4; ++c) {
            const QKeySequence k = keys.value(c - 2);
            const QStringList who = k.isEmpty() ? QStringList() : uses.value(k);
            const bool clash = who.size() > 1;
            (*it)->setForeground(c, clash ? QBrush(QColor("#d9443a")) : QBrush());
            (*it)->setToolTip(c, clash ? tr("Also used by: %1").arg(who.join(", ")) : QString());
        }
    }
}

// ---------------------------------------------------------------------------
// Editor

void PreferencesDialog::buildEditor()
{
    QVBoxLayout *page = newPage(tr("Editor"));
    QFormLayout *f;

    group(page, tr("Font"), &f);
    QCheckBox *mono = check(Prefs::MonospaceOnly, tr("Monospace fonts only"));
    QComboBox *family = fontCombo(Prefs::EditorFont, tr("System fixed-width font"), mono);
    auto *fontRow = new QWidget;
    auto *fh = new QHBoxLayout(fontRow);
    fh->setContentsMargins(0, 0, 0, 0);
    fh->addWidget(family, 1);
    fh->addWidget(mono);
    f->addRow(tr("Font family:"), fontRow);
    f->addRow(tr("Font size:"), spin(Prefs::EditorFontSize, 8, 32, tr(" pt")));

    group(page, tr("Files and analysis"), &f);
    QList<QPair<QString, QString>> enc;
    for (const QString &e : Prefs::encodings()) enc << qMakePair(e, e == "ISO-8859-1" ? QString("ISO-8859-1 (Latin-1)") : e);
    f->addRow(tr("Default encoding:"), combo(Prefs::Encoding, enc));
    f->addRow(QString(), grayNote(tr("Files that are valid UTF-8 always open as UTF-8. Others open in the default "
                                     "encoding and are saved back in the encoding they were opened with.")));
    f->addRow(check(Prefs::LiveAnalysis, tr("LaTeX analysis live (update structure and issues while typing)")));
    f->addRow(check(Prefs::CharAnalysis, tr("Analysis of characters (mark invisible and look-alike characters)")));

    group(page, tr("Indentation and whitespace"), &f);
    auto *indentRow = new QWidget;
    auto *ir = new QHBoxLayout(indentRow);
    ir->setContentsMargins(0, 0, 0, 0);
    ir->addWidget(check(Prefs::IndentSpaces, tr("Replace indentation tabs by spaces")));
    ir->addSpacing(12);
    ir->addWidget(new QLabel(tr("Indent width:")));
    ir->addWidget(spin(Prefs::IndentWidth, 1, 16));
    ir->addStretch();
    f->addRow(indentRow);
    f->addRow(check(Prefs::TabsToSpaces, tr("Replace tabs in text by spaces on save")));
    f->addRow(check(Prefs::StripTrailing, tr("Remove trailing blanks and whitespace on save")));
    f->addRow(check(Prefs::TexQuotes, tr("Replace double quotes \" by TeX quotes `` and ''")));

    group(page, tr("Display"), &f);
    f->addRow(tr("Show line numbers:"),
              combo(Prefs::LineNumbers, {{"none", tr("None")}, {"all", tr("All")}, {"5", tr("Every 5th line")},
                                         {"10", tr("Every 10th line")}}));
    f->addRow(check(Prefs::AllowFolding, tr("Allow folding")));
    f->addRow(check(Prefs::FoldingGutter, tr("Show folding gutter")));

    group(page, tr("Inline checking"), &f);
    auto *grid = new QWidget;
    auto *g = new QHBoxLayout(grid);
    g->setContentsMargins(0, 0, 0, 0);
    QCheckBox *spelling = check(Prefs::CheckSpelling, tr("Spelling"));
    if (!Spelling::available()) spelling->setToolTip(tr("Needs the macOS spell checker"));
    g->addWidget(spelling);
    QCheckBox *grammar = check(Prefs::CheckGrammar, tr("Grammar"));
    grammar->setToolTip(tr(kPendingNote));
    g->addWidget(grammar);
    g->addWidget(check(Prefs::CheckCitations, tr("Citations")));
    g->addWidget(check(Prefs::CheckRefs, tr("References")));
    g->addWidget(check(Prefs::CheckSyntax, tr("Syntax")));
    g->addWidget(check(Prefs::CheckPackages, tr("Packages")));
    g->addStretch();
    f->addRow(grid);
    f->addRow(QString(), grayNote(tr("Problems are underlined in the editor; point at one to read it. Spelling uses "
                                     "the dictionary in Language Checking; right-click a word for suggestions. "
                                     "Syntax: \\begin/\\end that don't match, unclosed or extra braces. Packages: "
                                     "\\usepackage names that kpsewhich cannot find. Grammar checking is not active yet.")));
    page->addStretch();
}

// ---------------------------------------------------------------------------
// Syntax highlighting

void PreferencesDialog::buildSyntax()
{
    QVBoxLayout *page = newPage(tr("Syntax Highlighting"));
    QFormLayout *f;
    group(page, tr("Font"), &f);
    f->addRow(tr("Font:"), fontCombo(Prefs::SyntaxFont, tr("Same as editor"), nullptr));
    QSpinBox *size = spin(Prefs::SyntaxFontSize, 0, 32, tr(" pt"));
    size->setSpecialValueText(tr("Same as editor"));
    f->addRow(tr("Font size:"), size);

    auto *box = new QGroupBox(tr("Colors and font style"));
    auto *v = new QVBoxLayout(box);
    auto *top = new QHBoxLayout;
    m_syntaxPalette = new QComboBox;
    m_syntaxPalette->addItem(tr("Classic"), "classic");
    m_syntaxPalette->addItem(tr("Light"), "light");
    m_syntaxPalette->addItem(tr("Dark"), "dark");
    auto *resetPal = new QPushButton(tr("Reset These Colors"));
    top->addWidget(new QLabel(tr("Colors for the color scheme:")));
    top->addWidget(m_syntaxPalette);
    top->addStretch();
    top->addWidget(resetPal);
    v->addLayout(top);
    v->addWidget(grayNote(tr("The color scheme is chosen in General. \"Default\" uses the Light or Dark colors "
                             "to match macOS.")));

    m_syntaxTable = new QTableWidget(Prefs::syntaxRoles().size(), 5);
    m_syntaxTable->setHorizontalHeaderLabels({tr("Element"), tr("Color"), tr("Bold"), tr("Italic"), tr("Sample")});
    m_syntaxTable->verticalHeader()->hide();
    m_syntaxTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_syntaxTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    m_syntaxTable->setSelectionMode(QAbstractItemView::NoSelection);
    m_syntaxTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_syntaxTable->setMinimumHeight(m_syntaxTable->verticalHeader()->defaultSectionSize() * 16);
    for (int r = 0; r < Prefs::syntaxRoles().size(); ++r) {
        const QString role = Prefs::syntaxRoles()[r].id;
        m_syntaxTable->setItem(r, 0, new QTableWidgetItem(QCoreApplication::translate("Prefs", Prefs::syntaxRoles()[r].label)));
        auto *btn = new QPushButton;
        connect(btn, &QPushButton::clicked, this, [this, role]() {
            const QString pal = m_syntaxPalette->currentData().toString();
            const QColor c = QColorDialog::getColor(m_syntax[pal][role].color, this);
            if (!c.isValid()) return;
            m_syntax[pal][role].color = c;
            m_syntaxTouched = true;
            showSyntaxPalette();
        });
        m_syntaxTable->setCellWidget(r, 1, btn);
        for (int c : {2, 3}) {
            auto *it = new QTableWidgetItem;
            it->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled);
            m_syntaxTable->setItem(r, c, it);
        }
        m_syntaxTable->setItem(r, 4, new QTableWidgetItem);
    }
    connect(m_syntaxTable, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *it) {
        if (it->column() != 2 && it->column() != 3) return;
        const QString pal = m_syntaxPalette->currentData().toString();
        const QString role = Prefs::syntaxRoles()[it->row()].id;
        const bool on = it->checkState() == Qt::Checked;
        bool &flag = it->column() == 2 ? m_syntax[pal][role].bold : m_syntax[pal][role].italic;
        if (flag == on) return;
        flag = on;
        m_syntaxTouched = true;
        showSyntaxPalette();
    });
    connect(m_syntaxPalette, &QComboBox::currentIndexChanged, this, &PreferencesDialog::showSyntaxPalette);
    connect(resetPal, &QPushButton::clicked, this, [this]() {
        const QString pal = m_syntaxPalette->currentData().toString();
        for (const auto &r : Prefs::syntaxRoles())
            m_syntax[pal][r.id] = {Prefs::defaultSyntaxColor(pal, r.id), Prefs::defaultSyntaxBold(r.id),
                                   Prefs::defaultSyntaxItalic(r.id)};
        m_syntaxTouched = true;
        showSyntaxPalette();
    });
    v->addWidget(m_syntaxTable, 1);
    page->addWidget(box, 1);
}

void PreferencesDialog::loadSyntax()
{
    m_syntax.clear();
    for (const QString &pal : Prefs::syntaxPalettes())
        for (const auto &r : Prefs::syntaxRoles())
            m_syntax[pal][r.id] = {Prefs::syntaxColor(pal, r.id), Prefs::syntaxBold(pal, r.id), Prefs::syntaxItalic(pal, r.id)};
    m_syntaxTouched = false;
    const int i = m_syntaxPalette->findData(Prefs::effectivePalette());
    const QSignalBlocker b(m_syntaxPalette);
    m_syntaxPalette->setCurrentIndex(qMax(0, i));
    showSyntaxPalette();
}

void PreferencesDialog::showSyntaxPalette()
{
    const QString pal = m_syntaxPalette->currentData().toString();
    const QColor bg = m_syntax[pal]["background"].color;
    const QSignalBlocker block(m_syntaxTable);
    QFont mono = Prefs::syntaxFont();
    for (int r = 0; r < Prefs::syntaxRoles().size(); ++r) {
        const QString role = Prefs::syntaxRoles()[r].id;
        const SyntaxStyle st = m_syntax[pal][role];
        auto *btn = static_cast<QPushButton *>(m_syntaxTable->cellWidget(r, 1));
        btn->setIcon(swatch(st.color));
        btn->setText(st.color.name());
        m_syntaxTable->item(r, 2)->setCheckState(st.bold ? Qt::Checked : Qt::Unchecked);
        m_syntaxTable->item(r, 3)->setCheckState(st.italic ? Qt::Checked : Qt::Unchecked);
        QTableWidgetItem *sample = m_syntaxTable->item(r, 4);
        static const QHash<QString, QString> samples = {
            {"normal", "Plain text of the document"}, {"background", "Background"},
            {"comment", "% a comment"}, {"keyword", "\\textbf \\usepackage"}, {"sectioning", "\\section{Results}"},
            {"environment", "\\begin{itemize}"}, {"reference", "\\ref{fig:setup}"}, {"mathDelimiter", "$ \\[ \\]"},
            {"mathKeyword", "\\alpha \\frac"}, {"mathText", "x^2 + y^2"}, {"alignment", "a & b \\\\"},
            {"escape", "\\% \\$ \\&"}, {"verbatim", "\\verb|raw text|"}, {"picture", "(0,0) -- (1,1)"},
            {"pictureKeyword", "\\draw \\node"}};
        sample->setText(samples.value(role));
        QFont fnt = mono;
        fnt.setBold(st.bold);
        fnt.setItalic(st.italic);
        sample->setFont(fnt);
        sample->setForeground(role == "background" ? m_syntax[pal]["normal"].color : st.color);
        sample->setBackground(bg);
    }
}

void PreferencesDialog::saveSyntax()
{
    if (!m_syntaxTouched) return;
    QSettings s;
    for (auto pit = m_syntax.begin(); pit != m_syntax.end(); ++pit) {
        for (auto rit = pit->begin(); rit != pit->end(); ++rit) {
            const QString pal = pit.key(), role = rit.key();
            auto store = [&](const char *attr, const QVariant &v, const QVariant &def) {
                const QString k = Prefs::syntaxKey(pal, role, attr);
                if (v == def) s.remove(k);
                else s.setValue(k, v);
            };
            store("color", rit->color.name(), Prefs::defaultSyntaxColor(pal, role).name());
            store("bold", rit->bold, Prefs::defaultSyntaxBold(role));
            store("italic", rit->italic, Prefs::defaultSyntaxItalic(role));
        }
    }
    m_syntaxTouched = false;
}

// ---------------------------------------------------------------------------
// Completion

void PreferencesDialog::buildCompletion()
{
    QVBoxLayout *page = newPage(tr("Completion"));
    QFormLayout *f;
    group(page, tr("While typing"), &f);
    f->addRow(check(Prefs::AutoMathDelims, tr("Auto insert closing math delimiters ($…$, \\(…\\), \\[…\\])")));

    group(page, tr("Command completion"), &f);
    f->addRow(check(Prefs::AutoComplete, tr("Auto complete commands and environments")));
#ifdef Q_OS_MACOS
    f->addRow(QString(), grayNote(tr("The list opens as you type \\ and two letters, \\begin{, \\ref{, \\cite{ or "
                                     "\\usepackage{. Control-Space opens it at any time.")));
#else
    f->addRow(QString(), grayNote(tr("The list opens as you type \\ and two letters, \\begin{, \\ref{, \\cite{ or "
                                     "\\usepackage{. Ctrl+Space opens it at any time.")));
#endif
    f->addRow(check(Prefs::AutoReplace, tr("Auto replace LaTeX commands (e.g. \\alpha → α in the editor view)")));
    f->addRow(tr("Preferred set:"),
              combo(Prefs::PreferredSet, {{"LaTeX (standard)", tr("LaTeX (standard)")},
                                          {"LaTeX + AMS", tr("LaTeX + AMS math")},
                                          {"LaTeX + AMS + TikZ", tr("LaTeX + AMS + TikZ")},
                                          {"Beamer", tr("Beamer presentations")}}, true));
    f->addRow(check(Prefs::TooltipHelp, tr("Tooltip help for commands")));
    f->addRow(check(Prefs::TooltipPreview, tr("Tooltip preview of math and images")));
    f->addRow(QString(), grayNote(tr("Symbols replace \\alpha, \\leq … only on screen; the line with the cursor "
                                     "shows the commands. Math previews are typeset with the project's preamble.")));
    page->addStretch();
}

// ---------------------------------------------------------------------------
// Language checking

void PreferencesDialog::buildLanguage()
{
    QVBoxLayout *page = newPage(tr("Language Checking"));
    QFormLayout *f;

    // The languages of the macOS spell checker; elsewhere common languages.
    QStringList dicts = Spelling::languages();
    if (dicts.isEmpty())
        for (const char *c : {"en_US", "en_GB", "fr_FR", "de_DE", "es_ES", "it_IT", "pt_BR", "nl_NL"}) dicts << c;
    if (!dicts.contains(Prefs::text(Prefs::Dictionary))) dicts.prepend(Prefs::text(Prefs::Dictionary));
    dicts.removeDuplicates();
    QList<QPair<QString, QString>> dictItems, langItems;
    for (const QString &d : dicts) {
        const QLocale loc(d);
        const QString label = loc.language() == QLocale::C ? d : QString("%1 (%2)").arg(QLocale::languageToString(loc.language()), d);
        dictItems << qMakePair(d, label);
        langItems << qMakePair(d, label);
    }

    group(page, tr("Dictionaries and thesaurus"), &f);
    f->addRow(tr("Default dictionary:"), combo(Prefs::Dictionary, dictItems, true));
    f->addRow(tr("Additional dictionary:"),
              fileField(Prefs::ExtraDict, tr("Additional Dictionary"), tr("Word lists (*.dic *.txt);;All files (*)")));
    f->addRow(QString(), grayNote(tr("A word list, one word per line, always accepted. “Add to Dictionary” writes "
                                     "here when it is set (keep it with your book), otherwise to the macOS user dictionary.")));
    f->addRow(tr("Default language:"), combo(Prefs::DefaultLang, langItems, true));
    f->addRow(QString(), grayNote(tr("Language for grammar checking (not active yet).")));
    f->addRow(tr("Thesaurus database:"),
              fileField(Prefs::ThesaurusDb, tr("Thesaurus Database"), tr("Thesaurus (*.dat *.idx *.txt);;All files (*)")));
    f->addRow(QString(), grayNote(tr("Without a thesaurus database, Tools > Thesaurus uses the macOS Dictionary app.")));

    group(page, tr("Style (Tools > Find Repetitions)"), &f);
    f->addRow(check(Prefs::RepeatSentence, tr("Check for repetition within one sentence")));
    f->addRow(check(Prefs::RepeatNearby, tr("Check for repetition in nearby sentences")));
    f->addRow(check(Prefs::Undesirable, tr("Check for undesirable words")));
    auto *words = new QPlainTextEdit;
    words->setPlaceholderText(tr("One word or phrase per line"));
    words->setFixedHeight(90);
    bind(Prefs::UndesirableList, [words](const QVariant &v) { words->setPlainText(v.toStringList().join('\n')); },
         [words]() {
             QStringList l;
             for (const QString &w : words->toPlainText().split('\n'))
                 if (!w.trimmed().isEmpty()) l << w.trimmed();
             return QVariant(l);
         });
    f->addRow(tr("Undesirable words:"), words);

    group(page, tr("AI assistant"), &f, true);
    f->addRow(check(Prefs::UseAi, tr("Use an AI API for language checking")));
    f->addRow(tr("API key:"), secretField(Secrets::AiApiKey));
    f->addRow(tr("API URL:"), line(Prefs::AiUrl, "https://…"));
    f->addRow(tr("Preferred model:"), combo(Prefs::AiModel, {{"", tr("Provider default")}}, true));

    auto *rulesBox = new QGroupBox(tr("Ignored rules for specific languages"));
    auto *rv = new QVBoxLayout(rulesBox);
    auto *pn = grayNote(tr(kPendingNote));
    QFont it = pn->font();
    it.setItalic(true);
    pn->setFont(it);
    rv->addWidget(pn);
    m_rulesTable = new QTableWidget(0, 2);
    m_rulesTable->setHorizontalHeaderLabels({tr("Language"), tr("Rules to ignore (comma separated)")});
    m_rulesTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_rulesTable->verticalHeader()->hide();
    m_rulesTable->setFixedHeight(130);
    rv->addWidget(m_rulesTable);
    auto *rb = new QHBoxLayout;
    auto *add = new QPushButton(tr("Add"));
    auto *del = new QPushButton(tr("Remove"));
    rb->addWidget(add);
    rb->addWidget(del);
    rb->addStretch();
    rv->addLayout(rb);
    connect(add, &QPushButton::clicked, this, [this]() {
        const int r = m_rulesTable->rowCount();
        m_rulesTable->insertRow(r);
        m_rulesTable->setItem(r, 0, new QTableWidgetItem("en_US"));
        m_rulesTable->setItem(r, 1, new QTableWidgetItem);
        m_rulesTable->editItem(m_rulesTable->item(r, 0));
    });
    connect(del, &QPushButton::clicked, this, [this]() {
        if (m_rulesTable->currentRow() >= 0) m_rulesTable->removeRow(m_rulesTable->currentRow());
    });
    bind(Prefs::IgnoredRules,
         [this](const QVariant &v) {
             const QVariantMap m = v.toMap();
             m_rulesTable->setRowCount(0);
             for (auto i = m.begin(); i != m.end(); ++i) {
                 const int r = m_rulesTable->rowCount();
                 m_rulesTable->insertRow(r);
                 m_rulesTable->setItem(r, 0, new QTableWidgetItem(i.key()));
                 m_rulesTable->setItem(r, 1, new QTableWidgetItem(i.value().toString()));
             }
         },
         [this]() {
             QVariantMap m;
             for (int r = 0; r < m_rulesTable->rowCount(); ++r) {
                 const QString lang = m_rulesTable->item(r, 0) ? m_rulesTable->item(r, 0)->text().trimmed() : QString();
                 const QString rules = m_rulesTable->item(r, 1) ? m_rulesTable->item(r, 1)->text().trimmed() : QString();
                 if (!lang.isEmpty()) m.insert(lang, rules);
             }
             return QVariant(m);
         });
    page->addWidget(rulesBox);
    page->addStretch();
}

// ---------------------------------------------------------------------------
// PDF

void PreferencesDialog::buildPdf()
{
    QVBoxLayout *page = newPage(tr("Internal PDF Viewer"));
    QFormLayout *f;

    group(page, tr("Previewer"), &f);
    f->addRow(tr("Show the PDF in:"),
              combo(Prefs::PreviewInternal, {{"true", tr("Internal viewer (PDF pane)")},
                                             {"false", tr("External viewer")}}));
#ifdef Q_OS_MACOS
    f->addRow(tr("External viewer:"), fileField(Prefs::ExternalViewer, tr("External PDF Viewer"),
                                                tr("Applications (*.app)"), false));
    f->addRow(QString(), grayNote(tr("Empty: the app macOS uses for PDFs (Preview, Skim …).")));
#else
    f->addRow(tr("External viewer:"), fileField(Prefs::ExternalViewer, tr("External PDF Viewer"), QString()));
#endif
    f->addRow(tr("Scaling of output:"), spin(Prefs::PreviewScale, 25, 400, tr(" %")));
    f->addRow(check(Prefs::PreviewAuto, tr("Auto-update the preview after each build")));
    f->addRow(tr("Watch the PDF for changes every:"), spin(Prefs::PreviewEvery, 0, 600, tr(" s")));
    f->addRow(QString(), grayNote(tr("0 turns watching off. Watching picks up PDFs built outside MasterTex.")));
    f->addRow(tr("Style of updates:"),
              combo(Prefs::PreviewStyle, {{"keepPosition", tr("Keep the page shown")},
                                          {"firstPage", tr("Go to the first page")},
                                          {"lastEdit", tr("Go to the place being edited")}}));
    f->addRow(check(Prefs::AutoRecompile, tr("Auto-recompile when a file is saved")));

    group(page, tr("Page display"), &f);
    f->addRow(tr("Scale:"), combo(Prefs::PdfScaleMode, {{"actual", tr("Actual size")},
                                                        {"fitWidth", tr("Fit width of the pane")},
                                                        {"fitPage", tr("Fit page in the pane")},
                                                        {"screen", tr("Screen resolution (1 pixel per point)")}}));
    f->addRow(tr("Page size unit:"), combo(Prefs::PdfUnit, {{"cm", tr("Centimeters")}, {"in", tr("Inches")}}));
    f->addRow(check(Prefs::PdfBorder, tr("Show a border around pages")));
    f->addRow(check(Prefs::PdfShadow, tr("Show a shadow under pages")));

    group(page, tr("Tools"), &f);
    f->addRow(tr("Magnifier size:"), spin(Prefs::Magnifier, 100, 800, tr(" px")));
    f->addRow(QString(), grayNote(tr("Press and hold on a page to magnify it.")));
    auto *laser = new QWidget;
    auto *lh = new QHBoxLayout(laser);
    lh->setContentsMargins(0, 0, 0, 0);
    lh->addWidget(spin(Prefs::LaserSize, 4, 80, tr(" px")));
    lh->addWidget(colorButton(Prefs::LaserColor));
    lh->addStretch();
    f->addRow(tr("Presentation laser pointer:"), laser);
    f->addRow(QString(), grayNote(tr("Switch the laser pointer on and off with the ● button of the PDF pane.")));
    f->addRow(check(Prefs::AutoHideBars, tr("Auto-hide toolbars")));
    f->addRow(QString(), grayNote(tr("The PDF pane's toolbar appears when the mouse is near its top edge.")));
    page->addStretch();
}

// ---------------------------------------------------------------------------
// Version control

void PreferencesDialog::buildVcs()
{
    QVBoxLayout *page = newPage(tr("SVN/GIT"));
    QFormLayout *f;
    group(page, tr("Version control"), &f);
    f->addRow(tr("System:"), combo(Prefs::VcsKind, {{"git", "Git"}, {"svn", "Subversion (SVN)"}}));
    f->addRow(tr("Server address:"), line(Prefs::VcsServer, tr("https://… or git@host:repo.git")));
    f->addRow(check(Prefs::VcsRevisions, tr("Use SVN/Git revisions (commit on save, browse history)")));
    f->addRow(tr("User name:"), line(Prefs::VcsUser));
    f->addRow(tr("Password:"), secretField(Secrets::VcsPassword));
    f->addRow(tr("Passkey:"), secretField(Secrets::VcsPasskey));
    f->addRow(QString(), grayNote(tr("Passwords and keys are kept in the macOS Keychain, not in the preferences file.")));
    f->addRow(QString(), grayNote(tr("With revisions on, each save of a file in a Git or SVN working copy is committed. "
                                     "Tools > Version Control has Commit All, Update, Push, Status and File History. "
                                     "The server address is used as the Git remote “origin” when the repository has none; "
                                     "the password and passkey answer the prompts of git and ssh (HTTPS password, SSH key passphrase).")));
    page->addStretch();
}

// ---------------------------------------------------------------------------
// Review (suggested changes and comments)

void PreferencesDialog::buildReview()
{
    QVBoxLayout *page = newPage(tr("Review"));
    QFormLayout *f;
    group(page, tr("Editing"), &f);
    f->addRow(tr("When a file is opened:"),
              combo(Prefs::ReviewMode, {{"applied", tr("Edits are applied (normal editing)")},
                                        {"suggestions", tr("Edits are suggestions (Track Changes on)")}}));
    f->addRow(QString(), grayNote(tr("Review > Track Changes switches the current file between the two.")));
    f->addRow(tr("Author:"), line(Prefs::ReviewAuthor, tr("Your Git user name or login name")));
    f->addRow(QString(), grayNote(tr("The name written with your changes and comments. Leave it empty to use "
                                     "Git's user.name (or your login name).")));
    f->addRow(check(Prefs::ReviewAutoShow, tr("Show the review pane when a file with suggestions or comments is shown")));

    group(page, tr("Bubbles in the review pane"), &f);
    f->addRow(tr("Font:"), fontCombo(Prefs::ReviewFont, tr("System font"), nullptr));
    f->addRow(tr("Size:"), spin(Prefs::ReviewFontSize, 8, 24, tr(" pt")));
    QList<QPair<QString, QString>> palettes;
    for (const QString &p : Review::paletteNames()) palettes << qMakePair(p, tr(p.toUtf8().constData()));
    QComboBox *pal = combo(Prefs::ReviewPalette, palettes);
    auto *swatches = new QLabel;
    auto show = [pal, swatches]() {
        QString html;
        for (const QColor &c : Review::palette(pal->currentData().toString()))
            html += QString("<span style='color:%1; font-size:16pt'>●</span> ").arg(c.name());
        swatches->setText(html);
    };
    connect(pal, &QComboBox::currentIndexChanged, this, show);
    show();
    auto *row = new QWidget;
    auto *rl = new QHBoxLayout(row);
    rl->setContentsMargins(0, 0, 0, 0);
    rl->addWidget(pal);
    rl->addWidget(swatches, 1);
    f->addRow(tr("Author colors:"), row);
    auto *forget = new QPushButton(tr("Forget Who Had Which Color"));
    connect(forget, &QPushButton::clicked, this, []() { Review::forgetColors(); });
    f->addRow(QString(), forget);
    f->addRow(QString(), grayNote(tr("The first author seen gets the first color, the next one the second, and so on. "
                                     "Text and bubbles of each author are shown in their color.")));
    page->addStretch();
}

// ---------------------------------------------------------------------------

void PreferencesDialog::loadAll()
{
    for (const Binding &b : m_bindings) b.set(Prefs::value(b.key));
    loadSyntax();
    fillShortcuts();
}

void PreferencesDialog::restoreDefaults()
{
    const int tab = m_tabs->currentIndex();
    for (const Binding &b : m_bindings)
        if (b.tab == tab) b.set(Prefs::defaultValue(b.key));
    const QString title = m_tabs->tabText(tab);
    if (title == tr("Shortcuts")) {
        m_shortcuts.clear();
        m_shortcutsTouched = true;
        fillShortcuts();
    } else if (title == tr("Syntax Highlighting")) {
        for (const QString &pal : Prefs::syntaxPalettes())
            for (const auto &r : Prefs::syntaxRoles())
                m_syntax[pal][r.id] = {Prefs::defaultSyntaxColor(pal, r.id), Prefs::defaultSyntaxBold(r.id),
                                       Prefs::defaultSyntaxItalic(r.id)};
        m_syntaxTouched = true;
        m_syntaxPalette->setCurrentIndex(qMax(0, m_syntaxPalette->findData(Prefs::effectivePalette())));
        showSyntaxPalette();
    }
}

void PreferencesDialog::apply()
{
    for (const Binding &b : m_bindings) {
        QVariant v = b.get();
        if (b.key == QLatin1String(Prefs::PreviewInternal)) v = (v.toString() == "true");
        if (v == Prefs::defaultValue(b.key)) Prefs::reset(b.key);   // keep the file small; defaults may improve
        else Prefs::setValue(b.key, v);
    }
    saveSyntax();
    if (m_shortcutsTouched) {
        Shortcuts::setOverrides(m_shortcuts);
        Shortcuts::applyToAllWindows();
        m_shortcutsTouched = false;
    }
    QStringList failed;
    for (auto it = m_secrets.begin(); it != m_secrets.end(); ++it) {
        QString err;
        if (it->remove) {
            Secrets::remove(it.key());
            it->remove = false;
            it->edit->setPlaceholderText(tr("Not set (kept in the Keychain)"));
        } else if (!it->edit->text().isEmpty()) {
            if (Secrets::write(it.key(), it->edit->text(), &err)) {
                it->edit->clear();
                it->edit->setPlaceholderText(tr("Stored in the Keychain — type to replace"));
            } else {
                failed << err;
            }
        }
    }
    if (!failed.isEmpty())
        QMessageBox::warning(this, tr("Keychain"), tr("Could not store a password in the Keychain:\n%1").arg(failed.join('\n')));

    QSettings().setValue("preferences/lastTab", m_tabs->currentIndex());
    Prefs::applyToApplication();
    Preferences::instance()->notifyChanged();
}

void PreferencesDialog::accept()
{
    apply();
    QDialog::accept();
}
