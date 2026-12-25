/**
 * @file Dialogs.cpp
 * @brief Implementation of the assorted dialogs.
 */

#include "Dialogs.h"
#include "Preferences.h"

#include <QApplication>
#include <QFile>
#include <QHBoxLayout>
#include <QButtonGroup>
#include <QFileDialog>
#include <QGroupBox>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QStandardPaths>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QFormLayout>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QProcess>
#include <QSet>
#include <QSpinBox>
#include <QVBoxLayout>
#include <algorithm>

// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// Installed classes and packages

QStringList Dialogs::installedTexFiles(const QString &extension)
{
    static QHash<QString, QStringList> cache;
    if (cache.contains(extension)) return cache.value(extension);

    QApplication::setOverrideCursor(Qt::WaitCursor);
    QStringList roots;
    const QString kpse = Prefs::findProgram("kpsewhich");
    if (!kpse.isEmpty()) {
        for (const char *var : {"TEXMFDIST", "TEXMFLOCAL", "TEXMFHOME"}) {
            QProcess p;
            p.setProcessEnvironment(Prefs::environment());
            p.start(kpse, {QString("-var-value=%1").arg(var)});
            if (!p.waitForFinished(5000)) continue;
            const QString root = QString::fromLocal8Bit(p.readAllStandardOutput()).trimmed();
            if (!root.isEmpty() && QDir(root + "/tex/latex").exists()) roots << root + "/tex/latex";
        }
    }
    QSet<QString> names;
    for (const QString &root : roots) {
        QDirIterator it(root, {"*." + extension}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            names.insert(it.fileInfo().completeBaseName());
        }
    }
    QApplication::restoreOverrideCursor();

    QStringList list(names.begin(), names.end());
    if (list.isEmpty()) {
        // No TeX installation found: offer the common ones.
        list = extension == "cls"
            ? QStringList{"article", "book", "report", "letter", "memoir", "scrbook", "scrartcl", "scrreprt",
                          "amsart", "amsbook", "beamer", "revtex4-2", "elsarticle", "standalone"}
            : QStringList{"amsmath", "amssymb", "amsthm", "graphicx", "hyperref", "cleveref", "booktabs",
                          "siunitx", "physics", "tikz", "xcolor", "geometry", "biblatex", "natbib",
                          "caption", "subcaption", "float", "multirow", "longtable", "fontenc", "inputenc",
                          "microtype", "enumitem", "makeidx", "glossaries", "slashed", "feynmp-auto"};
    }
    std::sort(list.begin(), list.end(), [](const QString &a, const QString &b) {
        return a.compare(b, Qt::CaseInsensitive) < 0;
    });
    cache.insert(extension, list);
    return list;
}

namespace {

/** @brief A filterable list dialog with an extra options area. */
struct PickerDialog : QDialog {
    QLineEdit *filter;
    QListWidget *list;
    QFormLayout *options;
    QLabel *count;

    /**
     * @brief Creates the dialog.
     *
     * @param parent Parent widget.
     * @param title Window title.
     * @param items Entries of the list.
     * @param multi Allow several entries to be chosen.
     */
    PickerDialog(QWidget *parent, const QString &title, const QStringList &items, bool multi) : QDialog(parent)
    {
        setWindowTitle(title);
        auto *lay = new QVBoxLayout(this);
        filter = new QLineEdit;
        filter->setPlaceholderText(tr("Type to filter…"));
        filter->setClearButtonEnabled(true);
        list = new QListWidget;
        list->addItems(items);
        list->setSelectionMode(multi ? QAbstractItemView::ExtendedSelection : QAbstractItemView::SingleSelection);
        count = new QLabel;
        options = new QFormLayout;
        auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        lay->addWidget(filter);
        lay->addWidget(list, 1);
        lay->addWidget(count);
        lay->addLayout(options);
        lay->addWidget(bb);
        connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
        connect(list, &QListWidget::itemDoubleClicked, this, &QDialog::accept);
        connect(filter, &QLineEdit::textChanged, this, [this](const QString &t) {
            int shown = 0;
            for (int i = 0; i < list->count(); ++i) {
                const bool hide = !list->item(i)->text().contains(t, Qt::CaseInsensitive);
                list->item(i)->setHidden(hide);
                if (!hide) ++shown;
            }
            count->setText(tr("%1 of %2 shown").arg(shown).arg(list->count()));
        });
        connect(filter, &QLineEdit::returnPressed, this, [this]() {
            for (int i = 0; i < list->count(); ++i)
                if (!list->item(i)->isHidden()) { list->setCurrentRow(i); break; }
        });
        count->setText(tr("%1 available").arg(items.size()));
        resize(460, 560);
    }

    /**
     * @brief Selects an entry and scrolls to it.
     *
     * @param name Entry.
     */
    void select(const QString &name)
    {
        auto found = list->findItems(name, Qt::MatchExactly);
        if (!found.isEmpty()) {
            list->setCurrentItem(found.first());
            list->scrollToItem(found.first(), QAbstractItemView::PositionAtCenter);
        }
    }

    /** @brief The chosen entries. */
    QStringList chosen() const
    {
        QStringList out;
        for (QListWidgetItem *it : list->selectedItems()) out << it->text();
        return out;
    }
};

} // namespace

QString Dialogs::documentClass(QWidget *parent)
{
    PickerDialog dlg(parent, QObject::tr("\\documentclass — installed classes"), installedTexFiles("cls"), false);
    auto *size = new QComboBox;
    size->addItems({"(default)", "10pt", "11pt", "12pt"});
    auto *paper = new QComboBox;
    paper->addItems({"(default)", "letterpaper", "a4paper", "b5paper"});
    auto *twoside = new QCheckBox("twoside");
    auto *openany = new QCheckBox("openany");
    auto *draft = new QCheckBox("draft");
    auto *flags = new QHBoxLayout;
    flags->addWidget(twoside);
    flags->addWidget(openany);
    flags->addWidget(draft);
    flags->addStretch();
    dlg.options->addRow(QObject::tr("Font size:"), size);
    dlg.options->addRow(QObject::tr("Paper:"), paper);
    dlg.options->addRow(QObject::tr("Options:"), flags);
    dlg.select("book");
    if (dlg.exec() != QDialog::Accepted || dlg.chosen().isEmpty()) return {};

    QStringList opts;
    if (size->currentIndex() > 0) opts << size->currentText();
    if (paper->currentIndex() > 0) opts << paper->currentText();
    for (QCheckBox *c : {twoside, openany, draft})
        if (c->isChecked()) opts << c->text();
    return QString("\\documentclass%1{%2}\n%|")
        .arg(opts.isEmpty() ? QString() : "[" + opts.join(",") + "]", dlg.chosen().first());
}

QString Dialogs::usePackage(QWidget *parent)
{
    PickerDialog dlg(parent, QObject::tr("\\usepackage — installed packages"), installedTexFiles("sty"), true);
    auto *opts = new QLineEdit;
    opts->setPlaceholderText(QObject::tr("optional, e.g. margin=1in"));
    dlg.options->addRow(QObject::tr("Package options:"), opts);
    auto *hint = new QLabel(QObject::tr("Cmd-click to choose several packages."));
    hint->setStyleSheet("color: gray;");
    dlg.options->addRow(QString(), hint);
    if (dlg.exec() != QDialog::Accepted || dlg.chosen().isEmpty()) return {};
    const QString o = opts->text().trimmed().isEmpty() ? QString() : "[" + opts->text().trimmed() + "]";
    QString out;
    for (const QString &p : dlg.chosen()) out += QString("\\usepackage%1{%2}\n").arg(o, p);
    return out + "%|";
}

QString Dialogs::unicodeCharacter(QWidget *parent)
{
    QDialog dlg(parent);
    dlg.setWindowTitle(QObject::tr("Insert Unicode Character"));
    auto *lay = new QFormLayout(&dlg);
    auto *code = new QLineEdit;
    code->setPlaceholderText(QObject::tr("Code point, e.g. 03B1 or U+212B"));
    auto *preview = new QLabel;
    QFont f = preview->font();
    f.setPointSize(f.pointSize() * 3);
    preview->setFont(f);
    preview->setMinimumHeight(60);
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    lay->addRow(QObject::tr("Code point:"), code);
    lay->addRow(QObject::tr("Preview:"), preview);
    lay->addRow(bb);
    QObject::connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    auto parse = [code]() -> QString {
        QString t = code->text().trimmed();
        if (t.startsWith("U+", Qt::CaseInsensitive) || t.startsWith("0x", Qt::CaseInsensitive)) t = t.mid(2);
        bool ok = false;
        const uint cp = t.toUInt(&ok, 16);
        if (!ok || cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return {};
        const char32_t c = cp;
        return QString::fromUcs4(&c, 1);
    };
    QObject::connect(code, &QLineEdit::textChanged, &dlg, [preview, parse]() { preview->setText(parse()); });
    if (dlg.exec() != QDialog::Accepted) return {};
    return parse();
}

QString Dialogs::loremText(int count)
{
    static const QStringList paragraphs = {
        "Lorem ipsum dolor sit amet, consectetur adipiscing elit, sed do eiusmod tempor incididunt ut labore et "
        "dolore magna aliqua. Ut enim ad minim veniam, quis nostrud exercitation ullamco laboris nisi ut aliquip "
        "ex ea commodo consequat. Duis aute irure dolor in reprehenderit in voluptate velit esse cillum dolore eu "
        "fugiat nulla pariatur. Excepteur sint occaecat cupidatat non proident, sunt in culpa qui officia deserunt "
        "mollit anim id est laborum.",
        "Curabitur pretium tincidunt lacus. Nulla gravida orci a odio. Nullam varius, turpis et commodo pharetra, "
        "est eros bibendum elit, nec luctus magna felis sollicitudin mauris. Integer in mauris eu nibh euismod "
        "gravida. Duis ac tellus et risus vulputate vehicula. Donec lobortis risus a elit. Etiam tempor.",
        "Ut ullamcorper, ligula eu tempor congue, eros est euismod turpis, id tincidunt sapien risus a quam. "
        "Maecenas fermentum consequat mi. Donec fermentum. Pellentesque malesuada nulla a mi. Duis sapien sem, "
        "aliquet nec, commodo eget, consequat quis, neque. Aliquam faucibus, elit ut dictum aliquet, felis nisl "
        "adipiscing sapien, sed malesuada diam lacus eget erat.",
        "Cras mollis scelerisque nunc. Nullam arcu. Aliquam consequat. Curabitur augue lorem, dapibus quis, "
        "laoreet et, pretium ac, nisi. Aenean magna nisl, mollis quis, molestie eu, feugiat in, orci. In hac "
        "habitasse platea dictumst. Fusce convallis, mauris imperdiet gravida bibendum, nisl turpis suscipit "
        "mauris, sed placerat ipsum urna sed risus.",
        "Phasellus viverra nulla ut metus varius laoreet. Quisque rutrum. Aenean imperdiet. Etiam ultricies nisi "
        "vel augue. Curabitur ullamcorper ultricies nisi. Nam eget dui. Etiam rhoncus. Maecenas tempus, tellus "
        "eget condimentum rhoncus, sem quam semper libero, sit amet adipiscing sem neque sed ipsum.",
    };
    QStringList out;
    for (int i = 0; i < count; ++i) out << paragraphs[i % paragraphs.size()];
    return out.join("\n\n");
}

QString Dialogs::loremIpsum(QWidget *parent)
{
    QDialog dlg(parent);
    dlg.setWindowTitle(QObject::tr("Generate Random Text"));
    auto *lay = new QFormLayout(&dlg);
    auto *n = new QSpinBox;
    n->setRange(1, 50);
    n->setValue(3);
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    lay->addRow(QObject::tr("Paragraphs:"), n);
    lay->addRow(bb);
    QObject::connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return {};
    return loremText(n->value()) + "\n%|";
}

// ---------------------------------------------------------------------------
// Layouts and new projects

using Restructure::Layout;

namespace {

/** @brief Radio buttons for the layouts, with the box that holds them. */
struct LayoutChoice {
    QButtonGroup *group;
    QGroupBox *box;
};

/**
 * @brief Creates the radio buttons for choosing a layout.
 *
 * @param parent Parent widget.
 * @param current Layout selected at first.
 */
LayoutChoice layoutChoice(QWidget *parent, Layout current)
{
    auto *box = new QGroupBox(QObject::tr("How should the book keep its files?"), parent);
    auto *lay = new QVBoxLayout(box);
    auto *group = new QButtonGroup(box);
    struct Opt { Layout l; QString title, text; };
    const QList<Opt> opts = {
        {Layout::Classic, QObject::tr("Classic — recommended for small projects"),
         QObject::tr("All figures in Figures/ and all papers and other material in Papers/, in the base folder; "
                     "chapter files in Chapters/.")},
        {Layout::Master, QObject::tr("Master — recommended for large projects"),
         QObject::tr("Every part and chapter is a folder with its main.tex, a Figures/ folder and an Ancillary/ folder "
                     "(reference papers, notes …). Restructuring moves each folder with everything in it.")},
        {Layout::FreeStyle, QObject::tr("FreeStyle"),
         QObject::tr("You arrange the files yourself. MasterTex never moves files or folders, so restructuring and "
                     "figure fixes only edit text.")},
    };
    for (const Opt &o : opts) {
        auto *r = new QRadioButton(o.title);
        QFont f = r->font();
        f.setBold(true);
        r->setFont(f);
        auto *d = new QLabel(o.text);
        d->setWordWrap(true);
        d->setContentsMargins(24, 0, 0, 6);
        d->setStyleSheet("color: gray;");
        group->addButton(r, int(o.l));
        lay->addWidget(r);
        lay->addWidget(d);
        if (o.l == current) r->setChecked(true);
    }
    return {group, box};
}

/**
 * @brief Writes a new UTF-8 file, creating its folder.
 *
 * @param path File to write.
 * @param text Text to write.
 * @return False on failure.
 */
bool writeNew(const QString &path, const QString &text)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(text.toUtf8());
    return true;
}

} // namespace

bool Dialogs::chooseLayout(QWidget *parent, const QString &bookName, Layout *layout)
{
    QDialog dlg(parent);
    dlg.setWindowTitle(QObject::tr("Project Layout — %1").arg(bookName));
    auto *lay = new QVBoxLayout(&dlg);
    const LayoutChoice c = layoutChoice(&dlg, *layout);
    lay->addWidget(c.box);
    auto *note = new QLabel(QObject::tr("Changing the layout does not move anything by itself; it tells Restructure, "
                                        "the chapter wizard and Check › Figure & Ancillary Files where things belong."));
    note->setWordWrap(true);
    lay->addWidget(note);
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    QObject::connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    lay->addWidget(bb);
    dlg.resize(560, 420);
    if (dlg.exec() != QDialog::Accepted) return false;
    *layout = Layout(c.group->checkedId());
    return true;
}

QString Dialogs::newProject(QWidget *parent)
{
    QDialog dlg(parent);
    dlg.setWindowTitle(QObject::tr("New Project"));
    auto *lay = new QVBoxLayout(&dlg);
    auto *form = new QFormLayout;
    lay->addLayout(form);

    auto *where = new QLineEdit(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
    auto *browse = new QPushButton(QObject::tr("Choose…"));
    auto *whereRow = new QHBoxLayout;
    whereRow->addWidget(where, 1);
    whereRow->addWidget(browse);
    auto *folder = new QLineEdit;
    folder->setPlaceholderText(QObject::tr("e.g. MyBook (a new folder)"));
    auto *title = new QLineEdit;
    auto *author = new QLineEdit;
    auto *cls = new QComboBox;
    cls->setEditable(true);
    cls->addItems({"book", "report", "memoir", "scrbook", "article"});
    auto *chapters = new QSpinBox;
    chapters->setRange(1, 40);
    chapters->setValue(3);
    form->addRow(QObject::tr("Create in:"), whereRow);
    form->addRow(QObject::tr("Folder name:"), folder);
    form->addRow(QObject::tr("Title:"), title);
    form->addRow(QObject::tr("Author:"), author);
    form->addRow(QObject::tr("Document class:"), cls);
    form->addRow(QObject::tr("Chapters to start with:"), chapters);
    const LayoutChoice c = layoutChoice(&dlg, Layout::Master);
    lay->addWidget(c.box);
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    bb->button(QDialogButtonBox::Ok)->setText(QObject::tr("Create"));
    QObject::connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    lay->addWidget(bb);
    QObject::connect(browse, &QPushButton::clicked, &dlg, [&]() {
        const QString d = QFileDialog::getExistingDirectory(&dlg, QObject::tr("Create the book in"), where->text());
        if (!d.isEmpty()) where->setText(d);
    });
    dlg.resize(620, 640);

    while (true) {
        if (dlg.exec() != QDialog::Accepted) return {};
        const QString name = folder->text().trimmed();
        const QString root = QDir::cleanPath(where->text().trimmed() + "/" + name);
        if (name.isEmpty() || name.contains('/')) {
            QMessageBox::warning(parent, QObject::tr("New Project"), QObject::tr("Please give a folder name."));
            continue;
        }
        if (QFileInfo::exists(root)) {
            QMessageBox::warning(parent, QObject::tr("New Project"), QObject::tr("%1 already exists — choose another name.").arg(root));
            continue;
        }
        const Layout layout = Layout(c.group->checkedId());
        const QString klass = cls->currentText().trimmed().isEmpty() ? QString("book") : cls->currentText().trimmed();
        const bool bookLike = klass != "article";
        const QString masterName = bookLike ? "book.tex" : "main.tex";
        const QString chapterCmd = bookLike ? "chapter" : "section";

        QStringList inputs;
        for (int i = 1; i <= chapters->value(); ++i) {
            const QString n = QString("Chapter%1").arg(i);
            QString path, input;
            if (layout == Layout::Master) {
                path = root + "/Chapters/" + n + "/main.tex";
                input = "Chapters/" + n + "/main";
                QDir().mkpath(root + "/Chapters/" + n + "/Figures");
                QDir().mkpath(root + "/Chapters/" + n + "/Ancillary");
            } else {
                path = root + "/Chapters/" + n + ".tex";
                input = "Chapters/" + n;
            }
            writeNew(path, QString("\\%1{Chapter %2}\\label{ch:%3}\n\n%% Write chapter %2 here.\n").arg(chapterCmd).arg(i).arg(n));
            inputs << QString("\\input{%1}").arg(input);
        }
        if (layout == Layout::Classic) {
            QDir().mkpath(root + "/Figures");
            QDir().mkpath(root + "/Papers");
        }
        QString tex;
        tex += QString("\\documentclass[11pt]{%1}\n").arg(klass);
        tex += "\\usepackage[utf8]{inputenc}\n\\usepackage[T1]{fontenc}\n\\usepackage{graphicx}\n"
               "\\usepackage{amsmath,amssymb}\n\\usepackage{hyperref}\n";
        if (layout == Layout::Classic) tex += "\\graphicspath{{Figures/}}\n";
        tex += QString("\n\\title{%1}\n\\author{%2}\n\\date{\\today}\n\n\\begin{document}\n")
                   .arg(title->text().isEmpty() ? name : title->text(), author->text());
        if (bookLike && klass != "report") tex += "\\frontmatter\n";
        tex += "\\maketitle\n\\tableofcontents\n";
        if (bookLike && klass != "report") tex += "\\mainmatter\n";
        tex += "\n" + inputs.join("\n") + "\n\n";
        if (bookLike && klass != "report") tex += "\\backmatter\n";
        tex += "\\end{document}\n";
        const QString master = root + "/" + masterName;
        if (!writeNew(master, tex)) {
            QMessageBox::warning(parent, QObject::tr("New Project"), QObject::tr("Could not create %1").arg(master));
            return {};
        }
        Restructure::saveLayout(root, layout);
        return master;
    }
}
