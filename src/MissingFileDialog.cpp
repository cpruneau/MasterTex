/**
 * @file MissingFileDialog.cpp
 * @brief Implementation of the Missing File dialog.
 */

#include "MissingFileDialog.h"

#include "Dialogs.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

using namespace Restructure;

namespace {
const QStringList kHeadings = {"part", "chapter", "section", "subsection", "subsubsection"};
}

MissingFileDialog::MissingFileDialog(const Model &model, const Node &missing, Layout layout, QWidget *parent)
    : QDialog(parent), m_model(model), m_missing(missing), m_layout(layout)
{
    const QDir root(model.root);
    const QString expected = root.relativeFilePath(missing.target);
    const QString name = QFileInfo(missing.target).fileName();
    setWindowTitle(tr("Missing File — %1").arg(name));
    resize(620, 560);

    auto *lay = new QVBoxLayout(this);
    auto *intro = new QLabel(tr("<b>%1</b> is not there.<br>%2, line %3 has <tt>%4</tt>%5")
        .arg(expected.toHtmlEscaped(), root.relativeFilePath(missing.file).toHtmlEscaped())
        .arg(missing.line + 1)
        .arg(QString("{%1}").arg(missing.written).toHtmlEscaped())
        .arg(missing.commented ? tr(" (commented out).") : QString(".")));
    intro->setWordWrap(true);
    intro->setTextInteractionFlags(Qt::TextSelectableByMouse);
    lay->addWidget(intro);

    // Create it ---------------------------------------------------------------
    m_createBox = new QGroupBox(tr("Create it at %1").arg(expected));
    auto *form = new QFormLayout(m_createBox);
    auto *headRow = new QHBoxLayout;
    m_level = new QComboBox;
    m_level->addItem(tr("No heading"));
    for (const QString &h : kHeadings) m_level->addItem("\\" + h);
    m_level->setCurrentIndex(guessLevel(model, missing) + 1);
    m_title = new QLineEdit(guessTitle(missing));
    headRow->addWidget(m_level);
    headRow->addWidget(m_title, 1);
    form->addRow(tr("Begins with:"), headRow);
    connect(m_level, &QComboBox::currentIndexChanged, this, [this](int i) { m_title->setEnabled(i > 0); });

    m_root = new QCheckBox(tr("Add a %!TEX root line (so compiling from this file builds the book)"));
    m_root->setChecked(true);
    form->addRow(QString(), m_root);

    m_draft = new QPlainTextEdit;
    m_draft->setPlaceholderText(tr("Draft text (optional) — notes, an outline, a first paragraph …"));
    m_draft->setTabChangesFocus(true);
    QFont mono("Menlo");
    mono.setStyleHint(QFont::Monospace);
    m_draft->setFont(mono);
    m_draft->setMinimumHeight(140);
    form->addRow(tr("Draft text:"), m_draft);

    auto *loremRow = new QHBoxLayout;
    auto *lorem = new QPushButton(tr("Insert Lorem Ipsum"));
    m_loremCount = new QSpinBox;
    m_loremCount->setRange(1, 20);
    m_loremCount->setValue(2);
    m_loremCount->setSuffix(tr(" paragraph(s)"));
    loremRow->addWidget(lorem);
    loremRow->addWidget(m_loremCount);
    loremRow->addStretch(1);
    form->addRow(QString(), loremRow);
    connect(lorem, &QPushButton::clicked, this, [this]() {
        QString t = Dialogs::loremText(m_loremCount->value());
        const QString before = m_draft->toPlainText().left(m_draft->textCursor().position());
        if (!before.isEmpty() && !before.endsWith("\n\n")) t.prepend(before.endsWith('\n') ? "\n" : "\n\n");
        m_draft->insertPlainText(t + "\n");
        m_draft->setFocus();
    });
    lay->addWidget(m_createBox, 1);

    // Or find it -------------------------------------------------------------------
    auto *findBox = new QGroupBox(tr("Or find it"));
    auto *findLay = new QVBoxLayout(findBox);
    auto *searchRow = new QHBoxLayout;
    m_search = new QPushButton(tr("Search the Book for %1").arg(name));
    m_searchResult = new QLabel;
    m_searchResult->setWordWrap(true);
    auto *browse = new QPushButton(tr("Browse…"));
    browse->setToolTip(tr("Look for the file yourself, anywhere on this Mac, and move it to where the book expects it."));
    searchRow->addWidget(m_search);
    searchRow->addWidget(browse);
    searchRow->addWidget(m_searchResult, 1);
    findLay->addLayout(searchRow);
    m_moveRow = new QWidget;
    auto *moveLay = new QHBoxLayout(m_moveRow);
    moveLay->setContentsMargins(0, 0, 0, 0);
    m_moveLabel = new QLabel;
    m_moveLabel->setWordWrap(true);
    auto *instead = new QPushButton(tr("Create a New File Instead"));
    moveLay->addWidget(m_moveLabel, 1);
    moveLay->addWidget(instead);
    m_moveRow->hide();
    findLay->addWidget(m_moveRow);
    lay->addWidget(findBox);
    connect(m_search, &QPushButton::clicked, this, &MissingFileDialog::search);
    connect(browse, &QPushButton::clicked, this, &MissingFileDialog::browse);
    connect(instead, &QPushButton::clicked, this, [this]() { setFound(QString()); });

    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    m_ok = bb->button(QDialogButtonBox::Ok);
    m_ok->setText(tr("Create File"));
    lay->addWidget(bb);
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);

    m_draft->setFocus();
}

QString MissingFileDialog::expectedPath() const { return m_missing.target; }

QString MissingFileDialog::fileText() const
{
    QStringList out;
    if (m_root->isChecked()) {
        const QString rel = QDir(QFileInfo(m_missing.target).absolutePath()).relativeFilePath(m_model.master);
        out << "% !TEX root = " + rel;
    }
    if (m_level->currentIndex() > 0) {
        if (!out.isEmpty()) out << QString();
        out << QString("\\%1{%2}").arg(kHeadings[m_level->currentIndex() - 1], m_title->text().trimmed());
    }
    const QString draft = m_draft->toPlainText().trimmed();
    if (!draft.isEmpty()) {
        if (!out.isEmpty()) out << QString();
        out << draft;
    }
    return out.join('\n') + '\n';
}

void MissingFileDialog::search()
{
    const QDir root(m_model.root);
    const QString name = QFileInfo(m_missing.target).fileName();
    const QStringList found = findMissing(m_model, m_missing);
    if (found.isEmpty()) {
        m_searchResult->setText(tr("<span style='color:#c0392b'>No file named %1 in the book's folder, apart from files the book already uses.</span>").arg(name.toHtmlEscaped()));
        return;
    }
    m_searchResult->setText(tr("Found %n file(s).", nullptr, int(found.size())));

    QDialog pick(this);
    pick.setWindowTitle(tr("Move Into Place?"));
    pick.resize(600, 320);
    auto *lay = new QVBoxLayout(&pick);
    auto *msg = new QLabel(found.size() == 1
        ? tr("Found <b>%1</b>.<br>Move it to <b>%2</b>, where the book expects it?")
              .arg(root.relativeFilePath(found.first()).toHtmlEscaped(), root.relativeFilePath(m_missing.target).toHtmlEscaped())
        : tr("Found %1 files with this name. Choose the one to move to <b>%2</b>, where the book expects it:")
              .arg(found.size()).arg(root.relativeFilePath(m_missing.target).toHtmlEscaped()));
    msg->setWordWrap(true);
    lay->addWidget(msg);
    auto *list = new QListWidget;
    for (const QString &f : found) {
        const QFileInfo fi(f);
        auto *it = new QListWidgetItem(QString("%1    —  %2, %3")
            .arg(root.relativeFilePath(f), QLocale().toString(fi.lastModified(), QLocale::ShortFormat),
                 QLocale().formattedDataSize(fi.size())));
        it->setData(Qt::UserRole, f);
        if (fi.fileName() != name) it->setToolTip(tr("Same name in a different case: it will be renamed %1.").arg(name));
        list->addItem(it);
    }
    list->setCurrentRow(0);
    lay->addWidget(list, 1);
    auto *bb = new QDialogButtonBox;
    bb->addButton(tr("Move It There"), QDialogButtonBox::AcceptRole)->setDefault(true);
    bb->addButton(QDialogButtonBox::Cancel);
    lay->addWidget(bb);
    connect(bb, &QDialogButtonBox::accepted, &pick, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &pick, &QDialog::reject);
    connect(list, &QListWidget::itemDoubleClicked, &pick, &QDialog::accept);
    if (pick.exec() != QDialog::Accepted || !list->currentItem()) return;
    setFound(list->currentItem()->data(Qt::UserRole).toString());
}

void MissingFileDialog::browse()
{
    // Start in the deepest existing folder on the way to the expected place.
    QString start = QFileInfo(m_missing.target).absolutePath();
    while (!QFileInfo(start).isDir() && start.size() > m_model.root.size()) start = QFileInfo(start).absolutePath();
    if (!QFileInfo(start).isDir()) start = m_model.root;
    const QString name = QFileInfo(m_missing.target).fileName();
    const QString picked = QFileDialog::getOpenFileName(this, tr("Where Is %1?").arg(name), start,
                                                        tr("TeX files (*.tex);;All files (*)"));
    if (!picked.isEmpty()) offerFile(picked);
}

bool MissingFileDialog::offerFile(const QString &picked)
{
    const QDir root(m_model.root);
    const QString name = QFileInfo(m_missing.target).fileName();
    const QString path = QDir::cleanPath(QFileInfo(picked).absoluteFilePath());
    if (path == QDir::cleanPath(m_missing.target)) return false;
    if (usedByBook(m_model, path)) {
        QMessageBox::warning(this, tr("Browse"),
            tr("%1 is already part of the book (it is the master file or included elsewhere), so it can't be moved here.")
                .arg(root.relativeFilePath(path)));
        return false;
    }
    const bool inside = path.startsWith(m_model.root + "/");
    QString text = tr("Move <b>%1</b> to <b>%2</b>, where the book expects it?")
        .arg((inside ? root.relativeFilePath(path) : QDir::toNativeSeparators(path)).toHtmlEscaped(),
             root.relativeFilePath(m_missing.target).toHtmlEscaped());
    if (QFileInfo(path).fileName() != name)
        text += tr("<br>It will be renamed %1.").arg(name.toHtmlEscaped());
    if (!inside)
        text += tr("<br><br>The file is outside the book's folder: it is moved into the book "
                   "(Undo Last Book-Wide Change puts it back).");
    QMessageBox box(QMessageBox::Question, tr("Move Into Place?"), text, QMessageBox::Cancel, this);
    QPushButton *move = box.addButton(tr("Move It There"), QMessageBox::AcceptRole);
    box.setDefaultButton(move);
    box.exec();
    if (box.clickedButton() != move) return false;
    m_searchResult->clear();
    setFound(path);
    return true;
}

void MissingFileDialog::setFound(const QString &path)
{
    m_found = path;
    const QDir root(m_model.root);
    m_createBox->setEnabled(path.isEmpty());
    m_moveRow->setVisible(!path.isEmpty());
    m_ok->setText(path.isEmpty() ? tr("Create File") : tr("Move File"));
    if (!path.isEmpty())
        m_moveLabel->setText(tr("✔ OK moves <b>%1</b> → <b>%2</b>.")
            .arg((path.startsWith(m_model.root + "/") ? root.relativeFilePath(path) : QDir::toNativeSeparators(path)).toHtmlEscaped(), root.relativeFilePath(m_missing.target).toHtmlEscaped()));
}

void MissingFileDialog::done(int r)
{
    if (r == QDialog::Accepted) {
        m_plan = m_found.isEmpty() ? createMissing(m_model, m_missing, fileText(), m_layout)
                                   : moveIntoPlace(m_model, m_missing, m_found);
        if (!m_plan.errors.isEmpty()) {
            QMessageBox::warning(this, windowTitle(), m_plan.errors.join('\n'));
            return;
        }
    }
    QDialog::done(r);
}
