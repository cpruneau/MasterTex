/**
 * @file Thesaurus.cpp
 * @brief Implementation of the thesaurus.
 */

#include "Thesaurus.h"

#include "Preferences.h"

#include <QApplication>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStringDecoder>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace Thesaurus {

namespace {

/** @brief Index of the .dat file: lower-case word -> offset of its entry line. */
struct Index {
    QString path;
    QDateTime modified;
    QStringConverter::Encoding encoding = QStringConverter::Utf8;
    QHash<QString, qint64> offsets;
};

/** @brief The index of the current database, rebuilt when the file changes. */
Index &index()
{
    static Index idx;
    const QString path = Prefs::text(Prefs::ThesaurusDb);
    const QFileInfo fi(path);
    if (idx.path == path && idx.modified == fi.lastModified()) return idx;
    idx = Index();
    idx.path = path;
    idx.modified = fi.lastModified();
    QFile f(path);
    if (path.isEmpty() || !f.open(QIODevice::ReadOnly)) return idx;

    QApplication::setOverrideCursor(Qt::WaitCursor);
    QByteArray enc = f.readLine().trimmed();
    if (enc == "ISO8859-1") enc = "ISO-8859-1";
    idx.encoding = QStringConverter::encodingForName(enc.constData()).value_or(QStringConverter::Utf8);
    // Each entry: "word|n" followed by n lines "(pos)|syn|syn…".
    while (!f.atEnd()) {
        const qint64 at = f.pos();
        const QByteArray line = f.readLine();
        if (line.isEmpty() || line.startsWith('(') || line.startsWith('-')) continue;
        const int bar = int(line.lastIndexOf('|'));
        if (bar <= 0) continue;
        bool ok = false;
        const int n = line.mid(bar + 1).trimmed().toInt(&ok);
        if (!ok) continue;
        QStringDecoder dec(idx.encoding);
        const QString word = QString(dec(line.left(bar))).toLower();
        idx.offsets.insert(word, at);
        for (int k = 0; k < n && !f.atEnd(); ++k) f.readLine();   // its meanings
    }
    QApplication::restoreOverrideCursor();
    return idx;
}

} // namespace

bool available()
{
    const QString path = Prefs::text(Prefs::ThesaurusDb);
    return !path.isEmpty() && QFileInfo(path).isReadable();
}

QList<Meaning> lookup(const QString &word)
{
    QList<Meaning> out;
    Index &idx = index();
    const auto it = idx.offsets.constFind(word.toLower());
    if (it == idx.offsets.constEnd()) return out;
    QFile f(idx.path);
    if (!f.open(QIODevice::ReadOnly) || !f.seek(*it)) return out;
    auto decode = [&](const QByteArray &b) {
        QStringDecoder dec(idx.encoding);
        return QString(dec(b)).trimmed();
    };
    const QString head = decode(f.readLine());
    const int n = head.section('|', -1).toInt();
    for (int k = 0; k < n && !f.atEnd(); ++k) {
        const QStringList parts = decode(f.readLine()).split('|');
        if (parts.isEmpty()) continue;
        Meaning m;
        m.partOfSpeech = parts.first();
        for (int i = 1; i < parts.size(); ++i)
            if (!parts[i].trimmed().isEmpty()) m.synonyms << parts[i].trimmed();
        out << m;
    }
    return out;
}

QString choose(QWidget *parent, const QString &word)
{
    QDialog dlg(parent);
    dlg.setWindowTitle(QObject::tr("Thesaurus"));
    dlg.resize(460, 420);
    auto *lay = new QVBoxLayout(&dlg);
    auto *row = new QHBoxLayout;
    auto *edit = new QLineEdit(word);
    auto *look = new QPushButton(QObject::tr("Look Up"));
    row->addWidget(new QLabel(QObject::tr("Word:")));
    row->addWidget(edit, 1);
    row->addWidget(look);
    lay->addLayout(row);
    auto *tree = new QTreeWidget;
    tree->setHeaderHidden(true);
    lay->addWidget(tree, 1);
    auto *note = new QLabel;
    note->setStyleSheet("color: gray;");
    lay->addWidget(note);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    QPushButton *replace = buttons->addButton(QObject::tr("Replace"), QDialogButtonBox::AcceptRole);
    lay->addWidget(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    auto fill = [tree, note, replace](const QString &w) {
        tree->clear();
        const QList<Meaning> meanings = lookup(w.trimmed());
        for (const Meaning &m : meanings) {
            auto *top = new QTreeWidgetItem(tree, {m.partOfSpeech});
            top->setFlags(Qt::ItemIsEnabled);
            for (const QString &s : m.synonyms) new QTreeWidgetItem(top, {s});
        }
        tree->expandAll();
        note->setText(meanings.isEmpty() ? QObject::tr("“%1” is not in the thesaurus.").arg(w.trimmed())
                                         : QObject::tr("Double-click a word to use it."));
        replace->setEnabled(false);
    };
    QObject::connect(look, &QPushButton::clicked, &dlg, [edit, fill]() { fill(edit->text()); });
    QObject::connect(edit, &QLineEdit::returnPressed, &dlg, [edit, fill]() { fill(edit->text()); });
    QObject::connect(tree, &QTreeWidget::currentItemChanged, &dlg, [replace](QTreeWidgetItem *it) {
        replace->setEnabled(it && it->parent());
    });
    QObject::connect(tree, &QTreeWidget::itemDoubleClicked, &dlg, [&dlg](QTreeWidgetItem *it) {
        if (it && it->parent()) dlg.accept();
    });
    fill(word);
    if (dlg.exec() != QDialog::Accepted) return QString();
    QTreeWidgetItem *it = tree->currentItem();
    if (!it || !it->parent()) return QString();
    // "word (generic term)" entries: keep the word only
    QString s = it->text(0);
    const int paren = int(s.indexOf(" ("));
    if (paren > 0) s.truncate(paren);
    return s;
}

} // namespace Thesaurus
