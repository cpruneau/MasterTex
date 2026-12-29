/**
 * @file CodeEditor.cpp
 * @brief Implementation of the source editor, its gutter and its folding.
 */

#include "CodeEditor.h"
#include "Dialogs.h"
#include "DocumentManager.h"
#include "LatexCommands.h"
#include "LatexHighlighter.h"
#include "MathPreview.h"
#include "Preferences.h"
#include "Project.h"
#include "Review.h"
#ifdef MASTERTEX_HAS_LIVE
#include "LiveSession.h"
#endif
#include "Spelling.h"

#include <QAbstractItemView>
#include <QCompleter>
#include <QContextMenuEvent>
#include <QCursor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHelpEvent>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QScrollBar>
#include <QStandardItemModel>
#include <QToolTip>
#include <QUrl>
#include <QPainter>
#include <QRegularExpression>
#include <QSet>
#include <QPointer>
#include <QSettings>
#include <QTextBlock>
#include <QTextLayout>
#include <QTimer>
#include <algorithm>
#include <climits>

namespace {

const int kGutterMarks = 18;   // space on the left of line numbers for bookmarks/markers

/** @brief The gutter of an editor; the editor paints it and handles its clicks. */
class LineNumberArea : public QWidget {
public:
    /**
     * @brief Creates the gutter.
     *
     * @param e Editor it belongs to.
     */
    explicit LineNumberArea(CodeEditor *e) : QWidget(e), m_editor(e) {}
    /** @brief The width the editor asks for. */
    QSize sizeHint() const override { return {m_editor->lineNumberAreaWidth(), 0}; }

protected:
    /**
     * @brief Lets the editor paint the gutter.
     *
     * @param ev Event.
     */
    void paintEvent(QPaintEvent *ev) override { m_editor->paintLineNumbers(ev); }
    /**
     * @brief Passes the click to the editor.
     *
     * @param ev Event.
     */
    void mousePressEvent(QMouseEvent *ev) override { m_editor->gutterPressed(ev); }

private:
    CodeEditor *m_editor;
};

/** @brief Bookmark number attached to a line of text. */
struct BookmarkData : QTextBlockUserData {
    int number = 0;
};

/**
 * @brief The bookmark number of a line, or 0.
 *
 * @param b Line.
 */
int bookmarkOf(const QTextBlock &b)
{
    auto *d = dynamic_cast<BookmarkData *>(b.userData());
    return d ? d->number : 0;
}

/** @brief Recent edit positions per document; cursors move with the text. */
QHash<QTextDocument *, QList<QTextCursor>> &changeLog()
{
    static QHash<QTextDocument *, QList<QTextCursor>> log;
    return log;
}

/**
 * @brief Starts recording the edited positions of a document; at most 200 are kept.
 *
 * @param doc Document to follow.
 */
void trackChanges(QTextDocument *doc)
{
    if (doc->property("mtTracked").toBool()) return;
    doc->setProperty("mtTracked", true);
    QObject::connect(doc, &QTextDocument::contentsChange, doc, [doc](int pos, int, int added) {
        if (doc->property("mtQuiet").toBool()) return;   // re-highlighting, not an edit
        auto &log = changeLog()[doc];
        QTextCursor c(doc);
        c.setPosition(qBound(0, pos + added, doc->characterCount() - 1));
        if (!log.isEmpty() && log.last().block() == c.block()) {
            log.last() = c;
            return;
        }
        log.append(c);
        if (log.size() > 200) log.removeFirst();
    });
    QObject::connect(doc, &QObject::destroyed, [doc]() { changeLog().remove(doc); });
}

/**
 * @brief The text between two positions, with normal line breaks.
 *
 * @param doc Document.
 * @param a Start position.
 * @param b End position.
 */
QString rangeText(QTextDocument *doc, int a, int b)
{
    QTextCursor c(doc);
    c.setPosition(a);
    c.setPosition(b, QTextCursor::KeepAnchor);
    return c.selectedText().replace(QChar::ParagraphSeparator, '\n');
}


// ---------------------------------------------------------------------------
// Folding
//
// A fold region runs from a start line to an end line (block numbers). The
// start line stays visible; the lines after it, up to and including the end
// line, are hidden when the region is folded. Regions:
//   - \part, \chapter, \section … \subparagraph: up to the line before the
//     next heading of the same or a higher level (or \end{document}, or the
//     end of the file), without trailing blank lines;
//   - \begin{X} … \end{X}, any environment;
//   - \[ … \] spread over several lines.
// Inside verbatim-like environments nothing else is looked at.

/** @brief Environments whose content is not LaTeX, so it holds no folds. */
const QSet<QString> &verbatimEnvs()
{
    static const QSet<QString> s = {"verbatim", "verbatim*", "Verbatim", "Verbatim*", "BVerbatim",
                                    "lstlisting", "minted", "comment", "alltt", "filecontents",
                                    "filecontents*"};
    return s;
}

/**
 * @brief A line without its trailing comment.
 *
 * @param line One line of LaTeX.
 */
QString stripComment(const QString &line)
{
    for (int k = 0; k < line.size(); ++k) {
        if (line[k] != '%') continue;
        int bs = 0;
        for (int j = k - 1; j >= 0 && line[j] == '\\'; --j) ++bs;
        if (bs % 2 == 0) return line.left(k);
    }
    return line;
}

/** @brief The regions of a text that can be folded. */
struct FoldInfo {
    QHash<int, int> regions;   ///< start block -> end block (the largest region starting there)
    int documentStart = -1;    ///< line of \\begin{document}
};

/**
 * @brief Finds the sections, environments and multi-line displays that can be folded.
 *
 * @param lines Lines of the document.
 * @return The regions, by zero-based line.
 */
FoldInfo computeFolds(const QStringList &lines)
{
    static const QRegularExpression heading(
        R"(^\s*\\(part|chapter|section|subsection|subsubsection|paragraph|subparagraph)\*?\s*[\[{])");
    static const QStringList levels = {"part", "chapter", "section", "subsection", "subsubsection",
                                       "paragraph", "subparagraph"};
    static const QRegularExpression token(R"(\\(begin|end)\s*\{([^}]*)\}|(?<!\\)\\([\[\]]))");

    FoldInfo info;
    const int n = lines.size();
    auto add = [&](int s, int e) {
        if (e > s) info.regions[s] = qMax(info.regions.value(s, -1), e);
    };
    auto blank = [&](int i) { return lines[i].trimmed().isEmpty(); };
    struct Open { QString name; int line; };
    QVector<Open> envs;
    QVector<Open> heads;   // name = level as text
    auto closeHeads = [&](int level, int line) {
        while (!heads.isEmpty() && heads.last().name.toInt() >= level) {
            const Open h = heads.takeLast();
            int end = line - 1;
            while (end > h.line && blank(end)) --end;
            add(h.line, end);
        }
    };
    QString verb;
    int verbStart = 0;

    for (int i = 0; i < n; ++i) {
        const QString &raw = lines[i];
        if (!verb.isEmpty()) {
            if (raw.contains("\\end{" + verb + "}")) { add(verbStart, i); verb.clear(); }
            continue;
        }
        const QString s = stripComment(raw);
        auto hm = heading.match(s);
        if (hm.hasMatch()) {
            const int level = levels.indexOf(hm.captured(1));
            closeHeads(level, i);
            heads.push_back({QString::number(level), i});
        }
        auto it = token.globalMatch(s);
        while (it.hasNext()) {
            const auto m = it.next();
            QString name;
            bool begin;
            if (!m.captured(3).isEmpty()) {
                name = "\\[";
                begin = m.captured(3) == "[";
            } else {
                name = m.captured(2).trimmed();
                begin = m.captured(1) == "begin";
            }
            if (begin) {
                if (name == "document") info.documentStart = i;
                if (verbatimEnvs().contains(name)) {
                    if (!s.mid(m.capturedEnd()).contains("\\end{" + name + "}")) { verb = name; verbStart = i; }
                    break;   // the rest of the line is verbatim text
                }
                envs.push_back({name, i});
            } else {
                if (name == "document") closeHeads(-1, i);
                for (int k = envs.size() - 1; k >= 0; --k) {
                    if (envs[k].name != name) continue;
                    add(envs[k].line, i);
                    envs.resize(k);
                    break;
                }
            }
        }
    }
    closeHeads(-1, n);
    return info;
}

/** @brief Fold state of one document, shared by every editor that shows it. */
class FoldState : public QObject {
public:
    /**
     * @brief The fold state of a document, created on first use.
     *
     * @param doc Document.
     */
    static FoldState *of(QTextDocument *doc)
    {
        if (auto *o = doc->property("mtFoldState").value<QObject *>()) return static_cast<FoldState *>(o);
        return new FoldState(doc);
    }

    QTextDocument *doc;
    FoldInfo info;
    QList<QTextCursor> folded;           ///< at the start of each folded start line; moves with the text
    QList<QPointer<QWidget>> views;      ///< gutters and viewports to repaint
    QList<QPointer<CodeEditor>> editors;
    QTimer timer;

    /** @brief Finds the regions again now if an edit is waiting to be processed. */
    void ensureFresh()
    {
        if (timer.isActive()) { timer.stop(); recompute(); }
    }
    /**
     * @brief Tells whether the region starting on a line is folded.
     *
     * @param start Zero-based line.
     */
    bool isFolded(int start) const
    {
        for (const QTextCursor &c : folded) if (c.blockNumber() == start) return true;
        return false;
    }
    /**
     * @brief Folds or unfolds the region starting on a line.
     *
     * @param start Zero-based line.
     * @param on True to fold.
     */
    void setFolded(int start, bool on)
    {
        for (int k = folded.size() - 1; k >= 0; --k)
            if (folded[k].blockNumber() == start) folded.removeAt(k);
        if (on && info.regions.contains(start)) folded.append(QTextCursor(doc->findBlockByNumber(start)));
        apply();
    }
    /**
     * @brief Unfolds every folded region that hides this block.
     *
     * @param block Zero-based line.
     * @return True if a fold was opened.
     */
    bool unfoldContaining(int block)
    {
        bool any = false;
        for (int k = folded.size() - 1; k >= 0; --k) {
            const int s = folded[k].blockNumber();
            if (s < block && block <= info.regions.value(s, -1)) { folded.removeAt(k); any = true; }
        }
        if (any) apply();
        return any;
    }
    /** @brief Finds the regions again and updates what is hidden. */
    void recompute()
    {
        QStringList lines;
        lines.reserve(doc->blockCount());
        for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) lines << b.text();
        info = computeFolds(lines);
        apply(true);
    }
    /**
     * @brief Hides and shows lines to match the folded regions, and repaints the editors.
     *
     * @param keepCursorsVisible Open a fold that would now hide an editor's cursor, because its
     *        region grew after an edit.
     */
    void apply(bool keepCursorsVisible = false)
    {
        QList<int> cursors;
        if (keepCursorsVisible)
            for (const QPointer<CodeEditor> &e : editors) if (e) cursors << e->textCursor().blockNumber();
        // Drop folds whose region is gone, duplicates, and those hiding a cursor.
        QSet<int> starts;
        for (int k = folded.size() - 1; k >= 0; --k) {
            const int s = folded[k].blockNumber();
            bool hidesCursor = false;
            for (int cur : cursors) if (s < cur && cur <= info.regions.value(s, -1)) hidesCursor = true;
            if (!info.regions.contains(s) || starts.contains(s) || hidesCursor) folded.removeAt(k);
            else starts.insert(s);
        }
        QVector<bool> hide(doc->blockCount(), false);
        for (int s : starts)
            for (int k = s + 1; k <= info.regions.value(s) && k < hide.size(); ++k) hide[k] = true;
        int from = -1, to = -1;
        int i = 0;
        for (QTextBlock b = doc->begin(); b.isValid(); b = b.next(), ++i) {
            const bool visible = i >= hide.size() || !hide[i];
            if (b.isVisible() == visible) continue;
            b.setVisible(visible);
            b.setLineCount(visible ? 1 : 0);
            if (from < 0) from = b.position();
            to = b.position() + b.length();
        }
        if (from >= 0) doc->markContentsDirty(from, to - from);
        for (const QPointer<QWidget> &w : views) if (w) w->update();
    }

private:
    /**
     * @brief Attaches a fold state to a document and follows its edits.
     *
     * @param d Document.
     */
    explicit FoldState(QTextDocument *d) : QObject(d), doc(d)
    {
        doc->setProperty("mtFoldState", QVariant::fromValue<QObject *>(this));
        timer.setSingleShot(true);
        timer.setInterval(300);
        connect(&timer, &QTimer::timeout, this, [this]() { recompute(); });
        connect(doc, &QTextDocument::contentsChange, this, [this](int pos, int removed, int added) {
            if (doc->property("mtQuiet").toBool()) return;   // re-highlighting, not an edit
            onEdit(pos, removed, added);
            timer.start();
        });
        recompute();
    }

    /**
     * @brief Editing a folded line, or hidden text (Replace All, undo …), opens the fold.
     *
     * @param pos Position of the edit.
     * @param removed Characters removed.
     * @param added Characters added.
     */
    void onEdit(int pos, int removed, int added)
    {
        if (folded.isEmpty()) return;
        QTextBlock first = doc->findBlock(pos);
        const QTextBlock last = doc->findBlock(pos + added);
        if (!first.isValid()) return;
        if (pos == first.position() && first.previous().isValid()) {
            const QTextBlock prev = first.previous();
            if (removed > 0 || isFolded(prev.blockNumber())) first = prev;
        }
        // info.regions is from before this edit: allow for the lines it added.
        const int slack = qMax(0, last.blockNumber() - first.blockNumber());
        bool any = false;
        for (QTextBlock b = first; b.isValid(); b = b.next()) {
            const int n = b.blockNumber();
            for (int k = folded.size() - 1; k >= 0; --k) {
                const int s = folded[k].blockNumber();
                if (s == n || (!b.isVisible() && s < n && n <= info.regions.value(s, -1) + slack)) {
                    folded.removeAt(k);
                    any = true;
                }
            }
            if (b == last) break;
        }
        if (any) QTimer::singleShot(0, this, [this]() { apply(true); });
    }
};

} // namespace

CodeEditor::CodeEditor(QTextDocument *doc, QWidget *parent) : QPlainTextEdit(parent)
{
    setDocument(doc);
    trackChanges(doc);
    m_lineNumbers = new LineNumberArea(this);

    setLineWrapMode(QPlainTextEdit::WidgetWidth);

    connect(this, &QPlainTextEdit::blockCountChanged, this, &CodeEditor::updateLineNumberAreaWidth);
    connect(this, &QPlainTextEdit::updateRequest, this, &CodeEditor::updateLineNumberArea);
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, &CodeEditor::refreshExtraSelections);
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this]() {
        if (m_lineNumberEvery > 1) m_lineNumbers->update();   // the current line always shows its number
    });
    // The cursor sent into a folded region (Go to Line, Find, a bookmark, the
    // Structure pane, the PDF …) opens the fold.
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this]() {
        if (m_inKey) return;
        const QTextBlock b = textCursor().block();
        if (b.isVisible()) return;
        FoldState *fs = FoldState::of(document());
        fs->ensureFresh();
        if (fs->unfoldContaining(b.blockNumber())) ensureCursorVisible();
    });
    {
        FoldState *fs = FoldState::of(doc);
        fs->views << m_lineNumbers << viewport();
        fs->editors << this;
    }
    // Completion popup
    m_completionModel = new QStandardItemModel(this);
    m_completer = new QCompleter(m_completionModel, this);
    m_completer->setWidget(this);
    m_completer->setCompletionMode(QCompleter::PopupCompletion);
    m_completer->setCaseSensitivity(Qt::CaseInsensitive);
    m_completer->setCompletionRole(Qt::UserRole + 1);
    m_completer->setMaxVisibleItems(12);
    connect(m_completer, QOverload<const QModelIndex &>::of(&QCompleter::activated), this,
            [this](const QModelIndex &index) {
                insertCompletion(index.data(Qt::UserRole + 2).toString(), m_completionKind);
            });

    // With "Auto replace LaTeX commands", the cursor's line shows the source.
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this]() {
        if (auto *h = LatexHighlighter::of(document()); h && h->concealing())
            h->setRevealedBlock(textCursor().blockNumber());
    });
    // Review: the cursor never rests inside a hidden marker.
    Review::Model::of(doc)->addEditor(this);
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this]() {
        if (m_snapping) return;
        const int pos = textCursor().position();
        int ms = 0, rs = 0;
        auto *model = Review::Model::find(document());
        if (model && model->insideMarker(pos, &ms, &rs)) {
            QTextCursor c = textCursor();
            c.setPosition(pos >= m_lastCursorPos ? rs : ms, c.hasSelection() ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
            m_snapping = true;
            setTextCursor(c);
            m_snapping = false;
        }
        m_lastCursorPos = textCursor().position();
    });
    // Math previews finish in the background.
    connect(MathPreview::instance(), &MathPreview::ready, this, [this](const QString &key) {
        if (key != m_previewKey || !viewport()->underMouse()) return;
        if ((QCursor::pos() - m_previewGlobalPos).manhattanLength() > 40) return;
        showToolTip(viewport()->mapFromGlobal(m_previewGlobalPos), m_previewGlobalPos);
    });

    applyPreferences();
    connect(Preferences::instance(), &Preferences::changed, this, &CodeEditor::applyPreferences);
    refreshExtraSelections();
}

void CodeEditor::applyPreferences()
{
    setFont(Prefs::editorFont());

    // Colors of the chosen color scheme
    const QString pal = Prefs::effectivePalette();
    const QColor bg = Prefs::syntaxColor(pal, "background");
    const QColor fg = Prefs::syntaxColor(pal, "normal");
    QPalette p = palette();
    p.setColor(QPalette::Base, bg);
    p.setColor(QPalette::Text, fg);
    // gutter: the background shifted a little toward the text color
    auto mix = [](const QColor &a, const QColor &b, qreal t) {
        return QColor::fromRgbF(a.redF() * (1 - t) + b.redF() * t, a.greenF() * (1 - t) + b.greenF() * t,
                                a.blueF() * (1 - t) + b.blueF() * t);
    };
    p.setColor(QPalette::AlternateBase, mix(bg, fg, 0.05));
    p.setColor(QPalette::PlaceholderText, mix(bg, fg, 0.45));
    setPalette(p);

    const QString numbers = Prefs::text(Prefs::LineNumbers);
    m_lineNumberEvery = numbers == "none" ? 0 : numbers == "all" ? 1 : qMax(1, numbers.toInt());
    m_allowFold = Prefs::flag(Prefs::AllowFolding);
    m_foldGutter = Prefs::flag(Prefs::FoldingGutter);
    m_indentSpaces = Prefs::flag(Prefs::IndentSpaces);
    m_indentWidth = qBound(1, Prefs::number(Prefs::IndentWidth), 16);
    m_texQuotes = Prefs::flag(Prefs::TexQuotes);
    m_autoMath = Prefs::flag(Prefs::AutoMathDelims);
    m_autoComplete = Prefs::flag(Prefs::AutoComplete);
    m_tooltipHelp = Prefs::flag(Prefs::TooltipHelp);
    m_tooltipPreview = Prefs::flag(Prefs::TooltipPreview);
    if (!m_allowFold && !FoldState::of(document())->folded.isEmpty()) unfoldAll();

    updateTabStops();
    updateLineNumberAreaWidth();
    QResizeEvent re(size(), size());
    resizeEvent(&re);
    m_lineNumbers->update();
    viewport()->update();
}

void CodeEditor::updateTabStops()
{
    setTabStopDistance(fontMetrics().horizontalAdvance(' ') * m_indentWidth);
}

QString CodeEditor::filePath() const
{
    return DocumentManager::instance()->pathOf(document());
}

void CodeEditor::setEditorFontSize(int pt)
{
    QFont f = font();
    f.setPointSize(pt);
    setFont(f);
    updateTabStops();
    updateLineNumberAreaWidth();
}

// ---------------------------------------------------------------------------
// Gutter

int CodeEditor::lineNumberAreaWidth() const
{
    int digits = 1;
    int max = qMax(1, blockCount());
    while (max >= 10) { max /= 10; ++digits; }
    const int numbers = m_lineNumberEvery > 0 ? 8 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * qMax(3, digits) : 2;
    return kGutterMarks + numbers + foldColumnWidth();
}

int CodeEditor::foldColumnWidth() const
{
    if (!m_allowFold || !m_foldGutter) return 0;
    return qMax(12, fontMetrics().height() * 4 / 5);
}

void CodeEditor::updateLineNumberAreaWidth()
{
    setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);
}

void CodeEditor::updateLineNumberArea(const QRect &rect, int dy)
{
    if (dy)
        m_lineNumbers->scroll(0, dy);
    else
        m_lineNumbers->update(0, rect.y(), m_lineNumbers->width(), rect.height());
    if (rect.contains(viewport()->rect()))
        updateLineNumberAreaWidth();
}

void CodeEditor::resizeEvent(QResizeEvent *e)
{
    QPlainTextEdit::resizeEvent(e);
    QRect cr = contentsRect();
    m_lineNumbers->setGeometry(QRect(cr.left(), cr.top(), lineNumberAreaWidth(), cr.height()));
}

void CodeEditor::focusInEvent(QFocusEvent *e)
{
    // The document may be shared with an editor of another width;
    // re-apply this editor's width so line wrapping is right here.
    QResizeEvent re(size(), size());
    resizeEvent(&re);
    QPlainTextEdit::focusInEvent(e);
}

void CodeEditor::keyPressEvent(QKeyEvent *e)
{
    // Undo and redo are not tracked as suggestions.
    if (e->matches(QKeySequence::Undo)) { undoEdit(); return; }
    if (e->matches(QKeySequence::Redo)) { redoEdit(); return; }
    // Review markers can't be cut into by Backspace or Delete: they act on the text beside them.
    if (auto *model = Review::Model::find(document()); model && !model->items().isEmpty() && !textCursor().hasSelection()
        && (e->key() == Qt::Key_Backspace || e->key() == Qt::Key_Delete)) {
        const int pos = textCursor().position();
        for (const Review::Item &it : model->items()) {
            int to = -1;
            if (e->key() == Qt::Key_Backspace && pos == it.rs && it.ls > 0) to = it.ls;
            else if (e->key() == Qt::Key_Delete && pos == it.ms && it.rs < document()->characterCount() - 1) to = it.rs;
            if (to < 0) continue;
            QTextCursor c = textCursor();
            c.setPosition(to);
            m_snapping = true;
            setTextCursor(c);
            m_snapping = false;
            break;
        }
    }
    // While the completion list is open, these keys belong to it.
    if (m_completer->popup()->isVisible()) {
        if (e->key() == Qt::Key_Tab) {   // Tab accepts like Return
            const QModelIndex i = m_completer->popup()->currentIndex();
            if (i.isValid()) insertCompletion(i.data(Qt::UserRole + 2).toString(), m_completionKind);
            m_completer->popup()->hide();
            return;
        }
        switch (e->key()) {
        case Qt::Key_Enter:
        case Qt::Key_Return:
        case Qt::Key_Escape:
        case Qt::Key_Tab:
        case Qt::Key_Backtab:
            e->ignore();
            return;
        default:
            break;
        }
    }
#ifdef Q_OS_MACOS
    const Qt::KeyboardModifier completeKey = Qt::MetaModifier;      // the Control key on a Mac
#else
    const Qt::KeyboardModifier completeKey = Qt::ControlModifier;
#endif
    if (e->key() == Qt::Key_Space && (e->modifiers() & completeKey)) {
        complete(true);
        return;
    }
    const int oldPos = textCursor().position();
    m_inKey = true;
    {
        // With review markers, each key is one undo step together with the marker it updates.
        auto *model = Review::Model::find(document());
        QTextCursor block(document());
        const bool wrap = model && (model->tracking() || !model->items().isEmpty());
        if (wrap) block.beginEditBlock();
        handleKey(e);
        if (wrap) block.endEditBlock();
    }
    m_inKey = false;
    flushReview();
    skipHiddenLines(oldPos);

    // Follow the typing with the completion list.
    const QString t = e->text();
    const bool typed = !t.isEmpty() && (t.at(0).isLetterOrNumber() || QString("\\{,:-_*@").contains(t.at(0)));
    const bool edited = e->key() == Qt::Key_Backspace || e->key() == Qt::Key_Delete;
    if (m_completer->popup()->isVisible()) {
        if (typed || edited) complete(false);
        else if (e->key() != Qt::Key_Up && e->key() != Qt::Key_Down && e->key() != Qt::Key_Shift)
            m_completer->popup()->hide();
    } else if (m_autoComplete && typed && !(e->modifiers() & (Qt::ControlModifier | Qt::MetaModifier))) {
        complete(false);
    }
}

// Arrow keys, Page Up/Down … step over folded lines instead of opening them.
void CodeEditor::skipHiddenLines(int oldPos)
{
    QTextCursor c = textCursor();
    QTextBlock b = c.block();
    if (b.isVisible()) return;
    const bool forward = c.position() >= oldPos;
    QTextBlock t = b;
    if (forward) {
        while (t.isValid() && !t.isVisible()) t = t.next();
        if (!t.isValid()) { t = b; while (t.isValid() && !t.isVisible()) t = t.previous(); }
    } else {
        while (t.isValid() && !t.isVisible()) t = t.previous();
        if (!t.isValid()) { t = b; while (t.isValid() && !t.isVisible()) t = t.next(); }
    }
    if (!t.isValid()) return;
    // below the fold: start of that line; above it: end of the folded line
    const int pos = (t.blockNumber() > b.blockNumber()) ? t.position() : t.position() + t.length() - 1;
    c.setPosition(pos, c.hasSelection() ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
    m_inKey = true;
    setTextCursor(c);
    m_inKey = false;
}

void CodeEditor::handleKey(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Escape && !m_matches.isEmpty()) {
        clearHighlights();
        return;
    }
    if (insertSmartText(e)) return;
    // Keep indentation on Enter
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) {
        const QString line = textCursor().block().text();
        int k = 0;
        while (k < line.size() && (line[k] == ' ' || line[k] == '\t')) ++k;
        QPlainTextEdit::keyPressEvent(e);
        if (k > 0) insertPlainText(line.left(k));
        return;
    }
    QPlainTextEdit::keyPressEvent(e);
}

// Typing helpers from the Preferences. Returns true when the key was handled.
bool CodeEditor::insertSmartText(QKeyEvent *e)
{
    const Qt::KeyboardModifiers mods = e->modifiers() & ~(Qt::ShiftModifier | Qt::KeypadModifier);
    if (mods != Qt::NoModifier) return false;
    QTextCursor c = textCursor();
    const QString line = c.block().text();
    const int col = c.positionInBlock();
    const QChar prev = col > 0 ? line[col - 1] : QChar();
    const QChar next = col < line.size() ? line[col] : QChar();
    const bool afterBackslash = prev == '\\' && !(col > 1 && line[col - 2] == '\\');

    // Tab: spaces up to the next tab stop
    if (e->key() == Qt::Key_Tab && m_indentSpaces && !c.hasSelection()) {
        const int n = m_indentWidth - (col % m_indentWidth);
        c.insertText(QString(n, ' '));
        setTextCursor(c);
        return true;
    }
    const QString t = e->text();
    if (t.size() != 1) return false;

    // " -> `` at the start of a word, '' at its end
    if (m_texQuotes && t == "\"" && !afterBackslash) {
        const bool opening = prev.isNull() || prev.isSpace() || QString("([{~").contains(prev);
        c.insertText(opening ? "``" : "''");
        setTextCursor(c);
        return true;
    }
    if (!m_autoMath || c.hasSelection()) return false;
    if (t == "$" && !afterBackslash) {
        if (next == '$') {   // step over the closing $
            c.movePosition(QTextCursor::NextCharacter);
            setTextCursor(c);
            return true;
        }
        c.insertText("$$");
        c.movePosition(QTextCursor::PreviousCharacter);
        setTextCursor(c);
        return true;
    }
    if ((t == "(" || t == "[") && afterBackslash) {
        c.beginEditBlock();
        c.insertText(t);
        const int keep = c.position();
        c.insertText(t == "(" ? "\\)" : "\\]");
        c.setPosition(keep);
        c.endEditBlock();
        setTextCursor(c);
        return true;
    }
    return false;
}

void CodeEditor::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) {
        for (const auto &box : m_foldBoxes) {
            if (!box.first.contains(e->position())) continue;
            FoldState *fs = FoldState::of(document());
            fs->ensureFresh();
            fs->setFolded(box.second, false);
            return;
        }
    }
    QPlainTextEdit::mousePressEvent(e);   // moves the cursor to the click
    if (e->button() == Qt::LeftButton && (e->modifiers() & Qt::ControlModifier))
        emit syncToPdfRequested();
}

void CodeEditor::paintLineNumbers(QPaintEvent *event)
{
    QPainter painter(m_lineNumbers);
    painter.setRenderHint(QPainter::Antialiasing);
    const QPalette pal = palette();
    painter.fillRect(event->rect(), pal.color(QPalette::AlternateBase));

    QTextBlock block = firstVisibleBlock();
    int number = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());
    const int h = fontMetrics().height();
    QFont small = painter.font();
    small.setPixelSize(qMax(8, h - 6));
    small.setBold(true);
    const QFont normal = painter.font();
    FoldState *fs = FoldState::of(document());
    const int foldW = foldColumnWidth();
    const qreal fx = m_lineNumbers->width() - foldW / 2.0 - 1;
    const qreal ts = foldW * 0.30;   // triangle half size
    QColor openColor = pal.color(QPalette::PlaceholderText);
    openColor.setAlpha(150);
    const QColor closedColor = pal.color(QPalette::Highlight);

    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            const int line = number + 1;
            if (m_logMarkers.contains(line)) {
                painter.setPen(Qt::NoPen);
                painter.setBrush(QColor(m_logMarkers.value(line) == 0 ? "#d9443a" : "#e0a800"));
                painter.drawEllipse(QRectF(4, top + h / 2.0 - 5, 10, 10));
            }
            if (int bm = bookmarkOf(block)) {
                painter.setPen(Qt::NoPen);
                painter.setBrush(QColor("#2d6fd6"));
                QRectF r(1, top + 1, kGutterMarks - 3, h - 2);
                painter.drawRoundedRect(r, 3, 3);
                painter.setPen(Qt::white);
                painter.setFont(small);
                painter.drawText(r, Qt::AlignCenter, QString::number(bm));
                painter.setFont(normal);
            }
            const bool isCurrent = number == textCursor().blockNumber();
            if (m_lineNumberEvery > 0 && (m_lineNumberEvery == 1 || line % m_lineNumberEvery == 0 || isCurrent)) {
                painter.setPen(pal.color(QPalette::PlaceholderText));
                painter.drawText(kGutterMarks, top, m_lineNumbers->width() - kGutterMarks - foldW - 4, h, Qt::AlignRight,
                                 QString::number(line));
            }
            if (foldW > 0 && fs->info.regions.contains(number)) {
                const bool closed = fs->isFolded(number);
                const qreal cy = top + h / 2.0;
                QPolygonF tri;
                if (closed)   // pointing right: folded
                    tri << QPointF(fx - ts * 0.7, cy - ts) << QPointF(fx - ts * 0.7, cy + ts) << QPointF(fx + ts * 0.9, cy);
                else          // pointing down: can be folded
                    tri << QPointF(fx - ts, cy - ts * 0.6) << QPointF(fx + ts, cy - ts * 0.6) << QPointF(fx, cy + ts * 0.9);
                painter.setPen(Qt::NoPen);
                painter.setBrush(closed ? closedColor : openColor);
                painter.drawPolygon(tri);
            }
        }
        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
        ++number;
    }
    // Lines from the review pane cross the gutter.
    for (const ReviewLink &l : m_reviewLinks) {
        if (l.fromRight) continue;   // that line does not cross the gutter
        QTextCursor c(document());
        c.setPosition(qBound(0, l.position, document()->characterCount() - 1));
        if (!c.block().isVisible()) continue;
        const int y = cursorRect(c).center().y();
        QColor col = l.color;
        col.setAlpha(l.current ? 230 : 120);
        painter.setPen(QPen(col, l.current ? 1.6 : 1.0));
        painter.drawLine(QPointF(0, y + 0.5), QPointF(m_lineNumbers->width(), y + 0.5));
    }
}

void CodeEditor::gutterPressed(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton || foldColumnWidth() == 0) return;
    if (e->position().x() < m_lineNumbers->width() - foldColumnWidth() - 2) return;
    const qreal y = e->position().y();
    for (QTextBlock b = firstVisibleBlock(); b.isValid(); b = b.next()) {
        if (!b.isVisible()) continue;
        const QRectF r = blockBoundingGeometry(b).translated(contentOffset());
        if (r.top() > m_lineNumbers->height()) break;
        if (y < r.top() || y >= r.bottom()) continue;
        FoldState *fs = FoldState::of(document());
        fs->ensureFresh();
        const int n = b.blockNumber();
        if (!fs->info.regions.contains(n)) return;
        const bool fold = !fs->isFolded(n);
        if (fold) {
            // Keep the cursor out of the lines about to be hidden.
            const int cur = textCursor().blockNumber();
            if (cur > n && cur <= fs->info.regions.value(n)) {
                QTextCursor c(b);
                c.movePosition(QTextCursor::EndOfBlock);
                m_inKey = true;
                setTextCursor(c);
                m_inKey = false;
            }
        }
        fs->setFolded(n, fold);
        return;
    }
}

void CodeEditor::toggleFold()
{
    if (!m_allowFold) return;
    FoldState *fs = FoldState::of(document());
    fs->ensureFresh();
    const int cur = textCursor().blockNumber();
    int start = -1;
    if (fs->info.regions.contains(cur)) {
        start = cur;
    } else {   // the innermost region around the cursor
        int span = INT_MAX;
        for (auto it = fs->info.regions.cbegin(); it != fs->info.regions.cend(); ++it)
            if (it.key() < cur && cur <= it.value() && it.value() - it.key() < span) {
                start = it.key();
                span = it.value() - it.key();
            }
    }
    if (start < 0) return;
    const bool fold = !fs->isFolded(start);
    if (fold && cur != start) {
        QTextCursor c(document()->findBlockByNumber(start));
        c.movePosition(QTextCursor::EndOfBlock);
        m_inKey = true;
        setTextCursor(c);
        m_inKey = false;
    }
    fs->setFolded(start, fold);
    ensureCursorVisible();
}

void CodeEditor::foldAll()
{
    if (!m_allowFold) return;
    FoldState *fs = FoldState::of(document());
    fs->ensureFresh();
    fs->folded.clear();
    for (auto it = fs->info.regions.cbegin(); it != fs->info.regions.cend(); ++it)
        if (it.key() != fs->info.documentStart)
            fs->folded.append(QTextCursor(document()->findBlockByNumber(it.key())));
    // Move the cursor to the outermost folded line above it, if it is about to be hidden.
    const int cur = textCursor().blockNumber();
    int target = -1;
    for (auto it = fs->info.regions.cbegin(); it != fs->info.regions.cend(); ++it)
        if (it.key() != fs->info.documentStart && it.key() < cur && cur <= it.value() && (target < 0 || it.key() < target))
            target = it.key();
    if (target >= 0) {
        QTextCursor c(document()->findBlockByNumber(target));
        c.movePosition(QTextCursor::EndOfBlock);
        m_inKey = true;
        setTextCursor(c);
        m_inKey = false;
    }
    fs->apply();
    ensureCursorVisible();
}

void CodeEditor::unfoldAll()
{
    FoldState *fs = FoldState::of(document());
    fs->folded.clear();
    fs->apply();
    ensureCursorVisible();
}

// Draws a "⋯ N lines" box after each folded line; clicking it opens the fold.
void CodeEditor::paintEvent(QPaintEvent *e)
{
    QPlainTextEdit::paintEvent(e);
    paintConcealed();
    paintReview();
    m_foldBoxes.clear();
    FoldState *fs = FoldState::of(document());
    if (fs->folded.isEmpty()) return;
    QPainter p(viewport());
    p.setRenderHint(QPainter::Antialiasing);
    QFont f = font();
    f.setPointSizeF(f.pointSizeF() * 0.85);
    p.setFont(f);
    const QFontMetricsF fm(f);
    const QColor accent = palette().color(QPalette::Highlight);
    QColor fill = accent;
    fill.setAlpha(30);
    const QPointF offset = contentOffset();
    for (QTextBlock b = firstVisibleBlock(); b.isValid(); b = b.next()) {
        if (!b.isVisible()) continue;
        const QRectF r = blockBoundingGeometry(b).translated(offset);
        if (r.top() > viewport()->height()) break;
        const int n = b.blockNumber();
        if (!fs->isFolded(n)) continue;
        const int hidden = fs->info.regions.value(n) - n;
        QTextLayout *lay = b.layout();
        if (!lay || lay->lineCount() == 0) continue;
        const QTextLine last = lay->lineAt(lay->lineCount() - 1);
        const QString label = hidden == 1 ? tr("⋯ 1 line") : tr("⋯ %1 lines").arg(hidden);
        const qreal w = fm.horizontalAdvance(label) + 10;
        const qreal x = r.left() + last.x() + last.naturalTextWidth() + 8;
        const qreal y = r.top() + last.y() + 1;
        const QRectF box(x, y, w, last.height() - 2);
        p.setPen(QPen(accent, 1));
        p.setBrush(fill);
        p.drawRoundedRect(box, 4, 4);
        p.setPen(accent);
        p.drawText(box, Qt::AlignCenter, label);
        m_foldBoxes.append({box, n});
    }
}

void CodeEditor::refreshExtraSelections()
{
    QList<QTextEdit::ExtraSelection> all;
    QTextEdit::ExtraSelection line;
    QColor c = palette().color(QPalette::Highlight);
    c.setAlpha(28);
    line.format.setBackground(c);
    line.format.setProperty(QTextFormat::FullWidthSelection, true);
    line.cursor = textCursor();
    line.cursor.clearSelection();
    all << line << m_matches;
    if (m_reviewDraft.hasSelection()) {   // a comment being written
        QTextEdit::ExtraSelection draft;
        draft.format.setBackground(QColor(255, 214, 10, 110));
        draft.cursor = m_reviewDraft;
        all << draft;
    }
    setExtraSelections(all);
}

// ---------------------------------------------------------------------------
// Basic navigation and insertion

void CodeEditor::gotoLine(int line)
{
    QTextBlock b = document()->findBlockByNumber(qMax(0, line - 1));
    if (!b.isValid()) return;
    QTextCursor c(b);
    setTextCursor(c);
    centerCursor();
    setFocus();
}

int CodeEditor::currentLine() const
{
    return textCursor().blockNumber() + 1;
}

void CodeEditor::insertSnippet(const QString &snippet)
{
    QTextCursor c = textCursor();
    const QString selected = c.selectedText().replace(QChar::ParagraphSeparator, '\n');
    QString text = snippet;
    int cursorOffset = -1;
    int idx = text.indexOf("%|");
    if (idx >= 0) {
        text.remove(idx, 2);
        if (!selected.isEmpty()) {
            text.insert(idx, selected);
            idx += selected.size();
        }
        cursorOffset = idx;
        text.remove("%|");
    }
    c.beginEditBlock();
    const int start = c.selectionStart();
    c.insertText(text);
    c.endEditBlock();
    if (cursorOffset >= 0) {
        c.setPosition(start + cursorOffset);
        setTextCursor(c);
    }
    setFocus();
}

void CodeEditor::toggleComment()
{
    QTextCursor c = textCursor();
    QTextBlock first = document()->findBlock(c.selectionStart());
    QTextBlock last = document()->findBlock(c.selectionEnd());
    bool allCommented = true;
    for (QTextBlock b = first; b.isValid(); b = b.next()) {
        if (!b.text().trimmed().isEmpty() && !b.text().trimmed().startsWith('%')) allCommented = false;
        if (b == last) break;
    }
    c.beginEditBlock();
    for (QTextBlock b = first; b.isValid(); b = b.next()) {
        QTextCursor bc(b);
        if (allCommented) {
            const QString t = b.text();
            int k = t.indexOf('%');
            if (k >= 0) {
                bc.setPosition(b.position() + k);
                int len = (k + 1 < t.size() && t[k + 1] == ' ') ? 2 : 1;
                bc.setPosition(b.position() + k + len, QTextCursor::KeepAnchor);
                bc.removeSelectedText();
            }
        } else {
            bc.insertText("% ");
        }
        if (b == last) break;
    }
    c.endEditBlock();
}

// ---------------------------------------------------------------------------
// Line operations

// The lines touched by the cursor/selection, from start of first line to end
// of last line (without its newline).
QTextCursor CodeEditor::selectWholeLines() const
{
    QTextCursor c = textCursor();
    QTextBlock first = document()->findBlock(c.selectionStart());
    QTextBlock last = document()->findBlock(c.selectionEnd());
    // A selection ending at the very start of a line doesn't include that line.
    if (c.hasSelection() && c.selectionEnd() == last.position() && last != first) last = last.previous();
    QTextCursor r(document());
    r.setPosition(first.position());
    r.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
    return r;
}

void CodeEditor::deleteLines()
{
    QTextCursor r = selectWholeLines();
    int a = r.selectionStart(), b = r.selectionEnd();
    if (b < document()->characterCount() - 1) ++b;         // take the newline after
    else if (a > 0) --a;                                     // last line: take the newline before
    r.setPosition(a);
    r.setPosition(b, QTextCursor::KeepAnchor);
    r.removeSelectedText();
    setTextCursor(r);
}

void CodeEditor::cutLineOrSelection()
{
    if (textCursor().hasSelection()) { cut(); return; }
    QTextCursor r = selectWholeLines();
    int b = r.selectionEnd();
    if (b < document()->characterCount() - 1) ++b;
    r.setPosition(r.selectionStart());
    r.setPosition(b, QTextCursor::KeepAnchor);
    setTextCursor(r);
    cut();
}

void CodeEditor::gotoLineStart()
{
    QTextCursor c = textCursor();
    c.movePosition(QTextCursor::StartOfBlock);
    setTextCursor(c);
}

void CodeEditor::gotoLineEnd()
{
    QTextCursor c = textCursor();
    c.movePosition(QTextCursor::EndOfBlock);
    setTextCursor(c);
}

void CodeEditor::deleteToLineEnd()
{
    QTextCursor c = textCursor();
    c.clearSelection();
    if (c.atBlockEnd()) c.deleteChar();   // like Emacs ^K: at the end, join with the next line
    else {
        c.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        c.removeSelectedText();
    }
    setTextCursor(c);
}

void CodeEditor::deleteToLineStart()
{
    QTextCursor c = textCursor();
    c.clearSelection();
    c.movePosition(QTextCursor::StartOfBlock, QTextCursor::KeepAnchor);
    c.removeSelectedText();
    setTextCursor(c);
}

void CodeEditor::moveLines(int direction)
{
    QTextCursor sel = textCursor();
    QTextCursor r = selectWholeLines();
    const int start = r.selectionStart(), end = r.selectionEnd();
    QTextBlock first = document()->findBlock(start);
    QTextBlock last = document()->findBlock(end);
    QTextBlock neighbour = direction < 0 ? first.previous() : last.next();
    if (!neighbour.isValid()) return;

    const QString lines = rangeText(document(), start, end);
    const QString other = neighbour.text();
    const int anchorOff = sel.anchor() - start, posOff = sel.position() - start;

    const int nPos = neighbour.position();
    const int nEnd = neighbour.position() + neighbour.length() - 1;
    QTextCursor e(document());
    int newStart;
    e.beginEditBlock();
    if (direction < 0) {
        e.setPosition(nPos);
        e.setPosition(end, QTextCursor::KeepAnchor);
        e.insertText(lines + "\n" + other);
        newStart = nPos;
    } else {
        e.setPosition(start);
        e.setPosition(nEnd, QTextCursor::KeepAnchor);
        e.insertText(other + "\n" + lines);
        newStart = start + other.size() + 1;
    }
    e.endEditBlock();
    QTextCursor c(document());
    c.setPosition(newStart + anchorOff);
    c.setPosition(newStart + posOff, QTextCursor::KeepAnchor);
    setTextCursor(c);
}

void CodeEditor::duplicateLines()
{
    QTextCursor r = selectWholeLines();
    const int start = r.selectionStart(), end = r.selectionEnd();
    const QString lines = rangeText(document(), start, end);
    const int offset = textCursor().position() - start;
    QTextCursor e(document());
    e.setPosition(end);
    e.insertText("\n" + lines);
    QTextCursor c(document());
    c.setPosition(end + 1 + offset);
    setTextCursor(c);
}

bool CodeEditor::sortLines()
{
    QTextCursor r = selectWholeLines();
    const QString text = rangeText(document(), r.selectionStart(), r.selectionEnd());
    QStringList lines = text.split('\n');
    if (lines.size() < 2) return false;
    // Natural order: case-insensitive, and numbers compare by value (item2 < item10).
    static const QRegularExpression chunk(R"(\d+|\D+)");
    auto chunks = [](const QString &s) {
        QStringList out;
        auto it = chunk.globalMatch(s);
        while (it.hasNext()) out << it.next().captured();
        return out;
    };
    std::stable_sort(lines.begin(), lines.end(), [&](const QString &a, const QString &b) {
        const QStringList ca = chunks(a), cb = chunks(b);
        for (int i = 0; i < qMin(ca.size(), cb.size()); ++i) {
            const bool da = ca[i][0].isDigit(), db = cb[i][0].isDigit();
            int c;
            if (da && db) {
                const qulonglong x = ca[i].toULongLong(), y = cb[i].toULongLong();
                c = x != y ? (x < y ? -1 : 1) : ca[i].compare(cb[i]);
            } else {
                c = ca[i].compare(cb[i], Qt::CaseInsensitive);
            }
            if (c != 0) return c < 0;
        }
        return ca.size() < cb.size();
    });
    const int start = r.selectionStart();
    r.insertText(lines.join('\n'));
    QTextCursor c(document());
    c.setPosition(start);
    c.setPosition(r.position(), QTextCursor::KeepAnchor);
    setTextCursor(c);
    return true;
}

// ---------------------------------------------------------------------------
// Text operations

/**
 * @brief Puts a text in title case, leaving LaTeX commands alone.
 *
 * @param text Text.
 * @param smart Keep small words such as "of" and "the" in lower case.
 */
static QString titleCase(const QString &text, bool smart)
{
    static const QSet<QString> small = {"a", "an", "the", "and", "but", "or", "nor", "for", "so", "yet",
                                        "as", "at", "by", "in", "of", "off", "on", "per", "to", "up",
                                        "via", "vs", "from", "into", "onto", "over", "with"};
    static const QRegularExpression wordRe(R"((\\?)([A-Za-z\x{00C0}-\x{024F}][\w'\x{00C0}-\x{024F}]*))");
    QString out;
    int last = 0, index = 0;
    QVector<QRegularExpressionMatch> matches;
    auto it = wordRe.globalMatch(text);
    while (it.hasNext()) matches << it.next();
    for (const auto &m : matches) {
        out += text.mid(last, m.capturedStart() - last);
        QString w = m.captured(2);
        const bool isCommand = !m.captured(1).isEmpty();
        const bool firstOrLast = index == 0 || index == matches.size() - 1;
        if (isCommand) {
            // leave LaTeX commands alone
        } else if (!smart) {
            w = w.left(1).toUpper() + w.mid(1).toLower();
        } else {
            const bool hasInnerCaps = std::any_of(w.begin() + 1, w.end(), [](QChar ch) { return ch.isUpper(); });
            if (hasInnerCaps) {
                // acronyms and names like QCD, LaTeX, McLerran stay as written
            } else if (!firstOrLast && small.contains(w.toLower())) {
                w = w.toLower();
            } else {
                w = w.left(1).toUpper() + w.mid(1);
            }
        }
        out += m.captured(1) + w;
        last = m.capturedEnd();
        ++index;
    }
    out += text.mid(last);
    return out;
}

void CodeEditor::changeCase(CaseOp op)
{
    QTextCursor c = textCursor();
    if (!c.hasSelection()) c.select(QTextCursor::WordUnderCursor);
    if (!c.hasSelection()) return;
    const int a = c.selectionStart();
    const QString text = c.selectedText().replace(QChar::ParagraphSeparator, '\n');
    QString out;
    switch (op) {
    case CaseOp::Lower: out = text.toLower(); break;
    case CaseOp::Upper: out = text.toUpper(); break;
    case CaseOp::TitleStrict: out = titleCase(text, false); break;
    case CaseOp::TitleSmart: out = titleCase(text, true); break;
    }
    c.insertText(out);
    c.setPosition(a);
    c.setPosition(a + out.size(), QTextCursor::KeepAnchor);
    setTextCursor(c);
}

// ---------------------------------------------------------------------------
// Occurrences

QString CodeEditor::wordOrSelection(bool selectWord)
{
    QTextCursor c = textCursor();
    if (!c.hasSelection()) {
        c.select(QTextCursor::WordUnderCursor);
        if (selectWord) setTextCursor(c);
    }
    return c.selectedText().replace(QChar::ParagraphSeparator, '\n');
}

bool CodeEditor::selectOccurrence(bool backward)
{
    if (!textCursor().hasSelection()) {
        // First press: select the word under the cursor.
        return !wordOrSelection(true).isEmpty();
    }
    const QString term = textCursor().selectedText();
    QTextDocument::FindFlags flags = QTextDocument::FindCaseSensitively;
    if (backward) flags |= QTextDocument::FindBackward;
    if (find(term, flags)) return true;
    QTextCursor c = textCursor();
    c.movePosition(backward ? QTextCursor::End : QTextCursor::Start);
    setTextCursor(c);
    return find(term, flags);
}

int CodeEditor::highlightAll(const QRegularExpression &re)
{
    m_matches.clear();
    if (re.pattern().isEmpty() || !re.isValid()) { refreshExtraSelections(); return 0; }
    QTextCharFormat fmt;
    fmt.setBackground(QColor(255, 210, 0, 110));
    QTextCursor c(document());
    while (true) {
        c = document()->find(re, c);
        if (c.isNull()) break;
        if (c.selectionStart() == c.selectionEnd()) {   // empty match: avoid looping forever
            if (!c.movePosition(QTextCursor::NextCharacter)) break;
            continue;
        }
        QTextEdit::ExtraSelection s;
        s.cursor = c;
        s.format = fmt;
        m_matches << s;
        if (m_matches.size() > 20000) break;
    }
    refreshExtraSelections();
    return m_matches.size();
}

void CodeEditor::clearHighlights()
{
    m_matches.clear();
    refreshExtraSelections();
}

// ---------------------------------------------------------------------------
// Bookmarks

void CodeEditor::toggleBookmark(int n)
{
    QTextBlock current = textCursor().block();
    const bool had = bookmarkOf(current) == n;
    for (QTextBlock b = document()->begin(); b.isValid(); b = b.next())
        if (bookmarkOf(b) == n) b.setUserData(nullptr);
    if (!had) {
        auto *d = new BookmarkData;
        d->number = n;
        current.setUserData(d);
    }
    m_lineNumbers->update();
}

bool CodeEditor::gotoBookmark(int n)
{
    for (QTextBlock b = document()->begin(); b.isValid(); b = b.next())
        if (bookmarkOf(b) == n) {
            gotoLine(b.blockNumber() + 1);
            return true;
        }
    return false;
}

void CodeEditor::clearBookmarks()
{
    for (QTextBlock b = document()->begin(); b.isValid(); b = b.next())
        if (bookmarkOf(b)) b.setUserData(nullptr);
    m_lineNumbers->update();
}

// ---------------------------------------------------------------------------
// Changes and markers

bool CodeEditor::gotoChange(bool next)
{
    QList<int> lines;
    for (const QTextCursor &c : changeLog().value(document())) lines << c.blockNumber() + 1;
    std::sort(lines.begin(), lines.end());
    lines.erase(std::unique(lines.begin(), lines.end()), lines.end());
    const int cur = currentLine();
    if (next) {
        for (int l : lines) if (l > cur) { gotoLine(l); return true; }
    } else {
        for (auto it = lines.rbegin(); it != lines.rend(); ++it) if (*it < cur) { gotoLine(*it); return true; }
    }
    return false;
}

void CodeEditor::setLogMarkers(const QHash<int, int> &markers)
{
    m_logMarkers = markers;
    m_lineNumbers->update();
}

// ---------------------------------------------------------------------------
// Completion (Preferences > Completion)

namespace {

/**
 * @brief Tells whether a character is escaped by a backslash.
 *
 * @param text Text.
 * @param i Index of the character.
 */
bool isEscapedAt(const QString &text, int i)
{
    int n = 0;
    while (i - 1 - n >= 0 && text[i - 1 - n] == '\\') ++n;
    return n % 2 == 1;
}

/** @brief Environments that hold display math. */
const QSet<QString> &mathEnvironments()
{
    static const QSet<QString> s = {"equation", "equation*", "align", "align*", "alignat", "alignat*", "gather",
                                    "gather*", "multline", "multline*", "flalign", "flalign*", "eqnarray",
                                    "eqnarray*", "displaymath", "math", "dmath", "dmath*"};
    return s;
}

/**
 * @brief Creates an entry of the completion list.
 *
 * @param match Text the typed prefix is compared with.
 * @param insert Text or snippet to insert.
 * @param note Remark shown beside it; may be empty.
 */
QStandardItem *completionItem(const QString &match, const QString &insert, const QString &note)
{
    auto *it = new QStandardItem(note.isEmpty() ? match : match + "    " + note);
    it->setData(match, Qt::UserRole + 1);
    it->setData(insert, Qt::UserRole + 2);
    it->setEditable(false);
    return it;
}

/**
 * @brief A place as "file:line", without the folder.
 *
 * @param loc Place in the source.
 */
QString shortLocation(const SourceLoc &loc)
{
    return QString("%1:%2").arg(QFileInfo(loc.file).fileName()).arg(loc.line);
}

/**
 * @brief The trimmed text of a source line.
 *
 * @param loc Place in the source.
 */
QString sourceLine(const SourceLoc &loc)
{
    const QStringList lines = DocumentManager::instance()->textFor(loc.file).split('\n');
    return loc.line >= 1 && loc.line <= lines.size() ? lines[loc.line - 1].trimmed() : QString();
}

} // namespace

CodeEditor::CompletionKind CodeEditor::completionContext(QString *prefix, int *start) const
{
    const QTextCursor c = textCursor();
    if (c.hasSelection()) return CompletionKind::None;
    const QTextBlock b = c.block();
    const QString before = b.text().left(c.positionInBlock());
    if (stripComment(before).size() != before.size()) return CompletionKind::None;   // in a comment

    static const QRegularExpression keyed(R"(\\([A-Za-z]+)\*?(?:\[[^\]]*\]){0,2}\{([^{}]*)$)");
    QRegularExpressionMatch m = keyed.match(before);
    if (m.hasMatch() && !isEscapedAt(before, int(m.capturedStart()))) {
        const QString name = m.captured(1);
        const QString arg = m.captured(2);
        const int argStart = int(m.capturedStart(2));
        if (name == "begin" || name == "end") {
            *prefix = arg;
            *start = b.position() + (name == "begin" ? int(m.capturedStart()) : argStart);
            return name == "begin" ? CompletionKind::BeginEnv : CompletionKind::EndEnv;
        }
        const int comma = int(arg.lastIndexOf(','));
        const QString key = arg.mid(comma + 1);
        int lead = 0;
        while (lead < key.size() && key[lead] == ' ') ++lead;
        *prefix = key.mid(lead);
        *start = b.position() + argStart + comma + 1 + lead;
        if (LatexCommands::isReferenceCommand(name)) return CompletionKind::Label;
        if (LatexCommands::isCitationCommand(name)) return CompletionKind::Citation;
        if (name == "usepackage" || name == "RequirePackage") return CompletionKind::Package;
        return CompletionKind::None;
    }
    static const QRegularExpression cmd(R"(\\[A-Za-z@]*$)");
    m = cmd.match(before);
    if (m.hasMatch() && !isEscapedAt(before, int(m.capturedStart()))) {
        *prefix = m.captured();
        *start = b.position() + int(m.capturedStart());
        return CompletionKind::Command;
    }
    return CompletionKind::None;
}

void CodeEditor::complete(bool manual)
{
    QString prefix;
    int start = 0;
    const CompletionKind kind = completionContext(&prefix, &start);
    QAbstractItemView *popup = m_completer->popup();
    const bool tooShort = (kind == CompletionKind::Command && prefix.size() < 3)
                          || (kind == CompletionKind::Package && prefix.size() < 2);
    if (kind == CompletionKind::None || (!manual && tooShort)) {
        popup->hide();
        return;
    }
    // (Re)fill the list when the kind of completion changes or the list was closed.
    if (kind != m_completionKind || !popup->isVisible()) {
        m_completionModel->clear();
        Project *project = Project::forFile(filePath());
        QSet<QString> seen;
        auto add = [&](const QString &match, const QString &insert, const QString &note) {
            if (seen.contains(match)) return;
            seen.insert(match);
            m_completionModel->appendRow(completionItem(match, insert, note));
        };
        const QList<LatexCommands::UserCommand> user = LatexCommands::userCommands(project);
        switch (kind) {
        case CompletionKind::Command:
            for (const auto &u : user) {
                if (u.environment) continue;
                QString snippet = u.name;
                for (int i = 0; i < u.args; ++i) snippet += i == 0 ? "{%|}" : "{}";
                add(u.name, snippet, tr("(%1)").arg(QFileInfo(u.file).fileName()));
            }
            for (const auto &c : LatexCommands::commands(project)) add(c.name, c.snippet, c.help);
            for (auto it = LatexCommands::concealMap().cbegin(); it != LatexCommands::concealMap().cend(); ++it)
                add(it.key(), it.key(), it.value());
            break;
        case CompletionKind::BeginEnv:
            for (const auto &u : user)
                if (u.environment)
                    add(u.name, "\\begin{" + u.name + "}\n%|\n\\end{" + u.name + "}", tr("(%1)").arg(QFileInfo(u.file).fileName()));
            for (const auto &c : LatexCommands::environments(project)) add(c.name, c.snippet, c.help);
            break;
        case CompletionKind::EndEnv:
            for (const auto &u : user)
                if (u.environment) add(u.name, u.name, QString());
            for (const auto &c : LatexCommands::environments(project)) add(c.name, c.name, QString());
            break;
        case CompletionKind::Label:
            if (project)
                for (auto it = project->data().labels.cbegin(); it != project->data().labels.cend(); ++it)
                    add(it.key(), it.key(), shortLocation(it->first()));
            break;
        case CompletionKind::Citation:
            if (project)
                for (auto it = project->data().bibKeys.cbegin(); it != project->data().bibKeys.cend(); ++it)
                    add(it.key(), it.key(), shortLocation(*it));
            break;
        case CompletionKind::Package:
            for (const QString &p : Dialogs::installedTexFiles("sty")) add(p, p, QString());
            break;
        case CompletionKind::None:
            break;
        }
        m_completionModel->sort(0);
    }
    m_completionKind = kind;
    m_completionStart = start;
    const bool startsWith = kind == CompletionKind::Command || kind == CompletionKind::BeginEnv
                            || kind == CompletionKind::EndEnv || kind == CompletionKind::Package;
    m_completer->setFilterMode(startsWith ? Qt::MatchStartsWith : Qt::MatchContains);
    // LaTeX commands and environments are case-sensitive; keys are matched loosely.
    m_completer->setCaseSensitivity(kind == CompletionKind::Label || kind == CompletionKind::Citation
                                        ? Qt::CaseInsensitive : Qt::CaseSensitive);
    m_completer->setCompletionPrefix(prefix);
    const int count = m_completer->completionCount();
    bool complete = false;   // what was typed is already a whole command
    if (!manual && kind == CompletionKind::Command)
        for (int r = 0; r < m_completionModel->rowCount() && !complete; ++r)
            complete = m_completionModel->item(r)->data(Qt::UserRole + 1).toString() == prefix;
    if (count == 0 || complete
        || (!manual && count == 1 && m_completer->currentCompletion().compare(prefix, Qt::CaseInsensitive) == 0)) {
        popup->hide();
        return;
    }
    popup->setCurrentIndex(m_completer->completionModel()->index(0, 0));
    QRect r = cursorRect();
    r.translate(viewport()->geometry().topLeft());
    r.setWidth(qMin(620, popup->sizeHintForColumn(0) + popup->verticalScrollBar()->sizeHint().width() + 24));
    m_completer->complete(r);
}

void CodeEditor::insertCompletion(const QString &text, CompletionKind kind)
{
    m_completer->popup()->hide();
    if (text.isEmpty()) return;
    QTextCursor c = textCursor();
    const int end = c.position();
    const QString line = c.block().text();
    const int col = c.positionInBlock();
    const QChar next = col < line.size() ? line[col] : QChar();
    QString t = text;
    int stop = end;
    switch (kind) {
    case CompletionKind::Label:
    case CompletionKind::Citation:
    case CompletionKind::Package:
    case CompletionKind::EndEnv:
        if (next != '}' && next != ',') t += "}";
        break;
    case CompletionKind::BeginEnv:
        if (next == '}') stop = end + 1;   // "\begin{eq}" typed with its brace
        break;
    default:
        break;
    }
    // Multi-line snippets keep the indentation of the line.
    int k = 0;
    while (k < line.size() && (line[k] == ' ' || line[k] == '\t')) ++k;
    const QString indent = line.left(k);
    const QString inner = m_indentSpaces ? QString(m_indentWidth, ' ') : QString("\t");
    if (kind == CompletionKind::BeginEnv) {
        // indent the body of the environment
        QStringList lines = t.split('\n');
        for (int i = 1; i + 1 < lines.size(); ++i) lines[i] = inner + lines[i];
        t = lines.join('\n');
    }
    t.replace("\n", "\n" + indent);
    const int cursorAt = int(t.indexOf("%|"));
    t.remove("%|");

    c.beginEditBlock();
    c.setPosition(m_completionStart);
    c.setPosition(stop, QTextCursor::KeepAnchor);
    c.insertText(t);
    c.endEditBlock();
    if (cursorAt >= 0) c.setPosition(m_completionStart + cursorAt);
    setTextCursor(c);
}

// ---------------------------------------------------------------------------
// Tooltips

bool CodeEditor::viewportEvent(QEvent *e)
{
    if (e->type() == QEvent::ToolTip) {
        auto *he = static_cast<QHelpEvent *>(e);
        showToolTip(he->pos(), he->globalPos());
        return true;
    }
    return QPlainTextEdit::viewportEvent(e);
}

bool CodeEditor::mathAt(const QTextCursor &c, QString *math, QString *environment) const
{
    const QTextBlock b = c.block();
    const QString code = stripComment(b.text());
    const int col = c.positionInBlock();
    if (col >= code.size()) return false;

    // Inline: $…$ or \(…\) on this line
    QVector<int> dollars;
    for (int i = 0; i < code.size(); ++i) {
        if (code[i] != '$' || isEscapedAt(code, i)) continue;
        if (i + 1 < code.size() && code[i + 1] == '$') { ++i; continue; }
        dollars << i;
    }
    for (int k = 0; k + 1 < dollars.size(); k += 2)
        if (col > dollars[k] && col < dollars[k + 1]) {
            *math = code.mid(dollars[k] + 1, dollars[k + 1] - dollars[k] - 1);
            environment->clear();
            return true;
        }
    for (int open = int(code.indexOf("\\(")); open >= 0; open = int(code.indexOf("\\(", open + 2))) {
        if (isEscapedAt(code, open)) continue;
        const int close = int(code.indexOf("\\)", open + 2));
        if (close < 0) break;
        if (col > open + 1 && col < close) {
            *math = code.mid(open + 2, close - open - 2);
            environment->clear();
            return true;
        }
    }

    // Display: the nearest opener before the cursor that is not closed before it.
    static const QRegularExpression token(R"(\\\[|\\\]|\\(begin|end)\s*\{([^}]+)\})");
    QString opener;      // "\[" or an environment name
    QTextBlock ob;       // block and column just after the opener
    int ocol = -1;
    QTextBlock cur = b;
    for (int n = 0; n < 60 && cur.isValid() && ocol < 0; ++n, cur = cur.previous()) {
        QString t = stripComment(cur.text());
        if (cur == b) t = t.left(col);
        QList<QRegularExpressionMatch> found;
        for (auto it = token.globalMatch(t); it.hasNext();) {
            auto m = it.next();
            if (!isEscapedAt(t, int(m.capturedStart()))) found << m;
        }
        for (int k = int(found.size()) - 1; k >= 0; --k) {
            const auto &m = found[k];
            const QString name = m.captured(2).trimmed();
            if (m.captured() == "\\]") return false;
            if (m.captured(1) == "end" && mathEnvironments().contains(name)) return false;
            if (m.captured() == "\\[" || (m.captured(1) == "begin" && mathEnvironments().contains(name))) {
                opener = m.captured() == "\\[" ? QString("\\[") : name;
                ob = cur;
                ocol = int(m.capturedEnd());
                break;
            }
        }
        if (cur.text().contains("\\begin{document}")) break;
    }
    if (ocol < 0) return false;
    const QString closer = opener == "\\[" ? QString("\\]") : "\\end{" + opener + "}";
    QStringList parts;
    QTextBlock fb = ob;
    int from = ocol;
    for (int n = 0; n < 120 && fb.isValid(); ++n, fb = fb.next(), from = 0) {
        const QString t = stripComment(fb.text());
        const int close = int(t.indexOf(closer, from));
        if (close >= 0) {
            parts << t.mid(from, close - from);
            *math = parts.join('\n').trimmed();
            *environment = opener;
            return !math->isEmpty();
        }
        parts << t.mid(from);
    }
    return false;
}

void CodeEditor::showToolTip(const QPoint &pos, const QPoint &globalPos)
{
    const QTextCursor c = cursorForPosition(pos);
    const QRect cr = cursorRect(c);
    if (std::abs(cr.center().y() - pos.y()) > cr.height()) { QToolTip::hideText(); return; }
    const QTextBlock b = c.block();
    const QString line = b.text();
    int ci = c.positionInBlock();
    if (pos.x() < cr.x() && ci > 0) --ci;
    if (ci >= line.size()) { QToolTip::hideText(); return; }

    // 1. Inline check messages and marks on this character
    QStringList tips;
    if (QTextLayout *lay = b.layout()) {
        for (const QTextLayout::FormatRange &fr : lay->formats()) {
            if (ci < fr.start || ci >= fr.start + fr.length) continue;
            const QString msg = fr.format.property(LatexHighlighter::CheckMessage).toString();
            if (!msg.isEmpty() && !tips.contains(msg)) tips << msg;
            if (fr.format.property(LatexHighlighter::SpellingError).toBool()) {
                int s = 0, l = 0;
                if (misspelledAt(b.position() + ci, &s, &l)) {
                    QTextCursor w(document());
                    w.setPosition(s);
                    w.setPosition(s + l, QTextCursor::KeepAnchor);
                    const QStringList g = Spelling::suggestions(w.selectedText());
                    const QString t = g.isEmpty() ? tr("Not in the dictionary (right-click for options)")
                                                  : tr("Spelling — perhaps: %1").arg(g.mid(0, 5).join(", "));
                    if (!tips.contains(t)) tips << t;
                }
            }
            if (!fr.format.toolTip().isEmpty() && !tips.contains(fr.format.toolTip())) tips << fr.format.toolTip();
        }
    }
    if (!tips.isEmpty()) {
        QToolTip::showText(globalPos, tips.join('\n'), viewport());
        return;
    }
    const QString file = filePath();
    Project *project = Project::forFile(file);

    // 2. Previews of figures and math
    if (m_tooltipPreview) {
        static const QRegularExpression graphic(R"(\\includegraphics\*?(?:\[[^\]]*\])?\{([^}]*)\})");
        for (auto it = graphic.globalMatch(line); it.hasNext();) {
            const auto m = it.next();
            if (ci < m.capturedStart() || ci >= m.capturedEnd()) continue;
            const QString written = m.captured(1).trimmed();
            QString path = project ? project->resolveGraphic(written) : QString();
            if (path.isEmpty()) {
                for (const QString &ext : {"", ".pdf", ".png", ".jpg", ".jpeg"}) {
                    const QFileInfo fi(QFileInfo(file).absoluteDir(), written + ext);
                    if (fi.isFile()) { path = fi.absoluteFilePath(); break; }
                }
            }
            if (path.isEmpty()) {
                QToolTip::showText(globalPos, tr("Image not found: %1").arg(written), viewport());
                return;
            }
            QString error;
            const QString png = MathPreview::figureImage(path, 360, &error);
            if (png.isEmpty()) {
                QToolTip::showText(globalPos, QFileInfo(path).fileName() + "\n" + error, viewport());
                return;
            }
            const QImage img(png);
            const bool rendered = png != path;   // PDFs are rendered at twice the size
            const int w = qMin(360, rendered ? img.width() / 2 : img.width());
            QToolTip::showText(globalPos,
                               QString("<img src=\"%1\" width=\"%2\"><br><small>%3</small>")
                                   .arg(QUrl::fromLocalFile(png).toString()).arg(w).arg(QFileInfo(path).fileName().toHtmlEscaped()),
                               viewport());
            return;
        }
        QTextCursor at(b);
        at.setPosition(b.position() + ci);
        QString math, env;
        if (mathAt(at, &math, &env)) {
            QString key, error;
            const QString png = MathPreview::instance()->image(math, env, file, &key, &error);
            if (!png.isEmpty()) {
                const QImage img(png);
                QToolTip::showText(globalPos,
                                   QString("<img src=\"%1\" width=\"%2\">").arg(QUrl::fromLocalFile(png).toString())
                                       .arg(qMin(700, img.width() / 2)),
                                   viewport());
            } else if (!error.isEmpty()) {
                QToolTip::showText(globalPos, tr("No preview: %1").arg(error), viewport());
            } else {
                m_previewKey = key;
                m_previewGlobalPos = globalPos;
                QToolTip::showText(globalPos, tr("Rendering preview…"), viewport());
            }
            return;
        }
    }

    // 3. Help for commands, labels, citations
    if (m_tooltipHelp) {
        static const QRegularExpression keyed(R"(\\([A-Za-z]+)\*?(?:\[[^\]]*\]){0,2}\{([^}]*)\})");
        for (auto it = keyed.globalMatch(line); it.hasNext();) {
            const auto m = it.next();
            if (ci < m.capturedStart(2) || ci >= m.capturedEnd(2)) continue;
            const QString name = m.captured(1);
            // the key under the mouse
            const QString arg = m.captured(2);
            const int rel = ci - int(m.capturedStart(2));
            const int a = int(arg.lastIndexOf(',', rel - 1)) + 1;
            int z = int(arg.indexOf(',', rel));
            if (z < 0) z = int(arg.size());
            const QString key = arg.mid(a, z - a).trimmed();
            if (!project || key.isEmpty()) break;
            const ProjectData &d = project->data();
            if (LatexCommands::isReferenceCommand(name) || name == "label") {
                const auto locs = d.labels.value(key);
                if (locs.isEmpty()) break;
                QStringList t;
                for (const SourceLoc &l : locs) t << QString("%1 — %2").arg(shortLocation(l), sourceLine(l));
                QToolTip::showText(globalPos, tr("Label %1\n%2").arg(key, t.join('\n')), viewport());
                return;
            }
            if (LatexCommands::isCitationCommand(name) && d.bibKeys.contains(key)) {
                const SourceLoc loc = d.bibKeys.value(key);
                const QStringList lines = DocumentManager::instance()->textFor(loc.file).split('\n');
                QStringList entry;
                for (int i = loc.line - 1; i >= 0 && i < lines.size() && entry.size() < 12; ++i) {
                    entry << lines[i];
                    if (i > loc.line - 1 && lines[i].trimmed() == "}") break;
                }
                QStringList info;
                for (const char *field : {"author", "title", "journal", "year"}) {
                    const QRegularExpression f(QString(R"(^\s*%1\s*=\s*[{"]?(.*?)[}"]?\s*,?\s*$)").arg(field),
                                               QRegularExpression::CaseInsensitiveOption);
                    for (const QString &l : entry)
                        if (auto fm = f.match(l); fm.hasMatch()) { info << fm.captured(1).remove('{').remove('}'); break; }
                }
                QToolTip::showText(globalPos,
                                   QString("%1 (%2)\n%3").arg(key, shortLocation(loc),
                                                              info.isEmpty() ? entry.value(0) : info.join("\n")),
                                   viewport());
                return;
            }
            break;
        }
        static const QRegularExpression command(R"(\\[A-Za-z@]+)");
        for (auto it = command.globalMatch(line); it.hasNext();) {
            const auto m = it.next();
            if (ci < m.capturedStart() || ci >= m.capturedEnd()) continue;
            const QString name = m.captured();
            for (const auto &u : LatexCommands::userCommands(project))
                if (!u.environment && u.name == name) {
                    QToolTip::showText(globalPos, tr("%1 — defined in %2:%3\n%4")
                                                      .arg(name, QFileInfo(u.file).fileName()).arg(u.line).arg(u.definition),
                                       viewport());
                    return;
                }
            QString help = LatexCommands::help(name);
            if (help.isEmpty() && LatexCommands::concealMap().contains(name))
                help = tr("Symbol %1").arg(LatexCommands::concealMap().value(name));
            if (!help.isEmpty()) {
                QToolTip::showText(globalPos, name + " — " + help, viewport());
                return;
            }
            break;
        }
        static const QRegularExpression env(R"(\\(?:begin|end)\{([^}]*)\})");
        for (auto it = env.globalMatch(line); it.hasNext();) {
            const auto m = it.next();
            if (ci < m.capturedStart(1) || ci >= m.capturedEnd(1)) continue;
            const QString help = LatexCommands::help(m.captured(1));
            if (!help.isEmpty()) {
                QToolTip::showText(globalPos, m.captured(1) + " — " + help, viewport());
                return;
            }
        }
    }
    QToolTip::hideText();
}

// ---------------------------------------------------------------------------
// Spelling

bool CodeEditor::misspelledAt(int position, int *start, int *length) const
{
    const QTextBlock b = document()->findBlock(position);
    if (!b.isValid() || !b.layout()) return false;
    const int ci = position - b.position();
    QVector<bool> flagged(b.length(), false);
    for (const QTextLayout::FormatRange &fr : b.layout()->formats())
        if (fr.format.property(LatexHighlighter::SpellingError).toBool())
            for (int k = fr.start; k < fr.start + fr.length && k < flagged.size(); ++k) flagged[k] = true;
    if (ci < 0 || ci >= flagged.size() || !flagged[ci]) return false;
    int s = ci, e = ci;
    while (s > 0 && flagged[s - 1]) --s;
    while (e + 1 < flagged.size() && flagged[e + 1]) ++e;
    *start = b.position() + s;
    *length = e - s + 1;
    return true;
}

void CodeEditor::addSpellingActions(QMenu *menu, QAction *before, int start, int length)
{
    QTextCursor w(document());
    w.setPosition(start);
    w.setPosition(start + length, QTextCursor::KeepAnchor);
    const QString word = w.selectedText();
    QList<QAction *> actions;
    const QStringList guesses = Spelling::suggestions(word);
    for (const QString &g : guesses) {
        auto *a = new QAction(g, menu);
        QFont f = a->font();
        f.setBold(true);
        a->setFont(f);
        connect(a, &QAction::triggered, this, [this, start, length, word, g]() {
            QTextCursor c(document());
            c.setPosition(start);
            c.setPosition(start + length, QTextCursor::KeepAnchor);
            if (c.selectedText() != word) return;   // the text changed meanwhile
            c.insertText(g);
            setTextCursor(c);
        });
        actions << a;
    }
    if (guesses.isEmpty()) {
        auto *none = new QAction(tr("No suggestions for “%1”").arg(word), menu);
        none->setEnabled(false);
        actions << none;
    }
    auto *sep1 = new QAction(menu);
    sep1->setSeparator(true);
    actions << sep1;
    auto *ignore = new QAction(tr("Ignore “%1”").arg(word), menu);
    connect(ignore, &QAction::triggered, this, [word]() {
        Spelling::ignore(word);
        LatexHighlighter::rehighlightWord(word);
    });
    auto *learn = new QAction(tr("Add “%1” to Dictionary").arg(word), menu);
    connect(learn, &QAction::triggered, this, [this, word]() {
        QString where;
        if (!Spelling::addToDictionary(word, &where))
            QToolTip::showText(QCursor::pos(), tr("Could not add the word to %1").arg(where), this);
        LatexHighlighter::rehighlightWord(word);
    });
    actions << ignore << learn;
    if (before) {
        auto *sep2 = new QAction(menu);
        sep2->setSeparator(true);
        actions << sep2;
    }
    menu->insertActions(before, actions);
}

void CodeEditor::contextMenuEvent(QContextMenuEvent *e)
{
    QMenu *menu = createStandardContextMenu();
    // Undo and redo from here are not tracked as suggestions either.
    for (QAction *a : menu->actions()) {
        if (a->objectName() == QLatin1String("edit-undo")) {
            a->disconnect();
            connect(a, &QAction::triggered, this, &CodeEditor::undoEdit);
        } else if (a->objectName() == QLatin1String("edit-redo")) {
            a->disconnect();
            connect(a, &QAction::triggered, this, &CodeEditor::redoEdit);
        }
    }
    const QTextCursor c = cursorForPosition(e->pos());
    int s = 0, l = 0;
    if (misspelledAt(c.position(), &s, &l) || misspelledAt(c.position() - 1, &s, &l))
        addSpellingActions(menu, menu->actions().value(0), s, l);
    // Review
    QList<QAction *> review;
    if (auto *model = Review::Model::find(document())) {
        const int pos = textCursor().hasSelection() ? textCursor().selectionStart() : c.position();
        const int i = model->indexAt(pos);
        if (i >= 0) {
            const bool change = model->items()[i].kind == Review::Item::Change;
            if (change) {
                auto *acc = new QAction(tr("Accept Change"), menu);
                connect(acc, &QAction::triggered, this, [model, i]() { model->accept(i); });
                auto *rej = new QAction(tr("Reject Change"), menu);
                connect(rej, &QAction::triggered, this, [model, i]() { model->reject(i); });
                review << acc << rej;
            } else {
                auto *del = new QAction(tr("Remove Comment"), menu);
                connect(del, &QAction::triggered, this, [model, i]() { model->removeComment(i); });
                review << del;
            }
        }
    }
    if (textCursor().hasSelection()) {
        auto *add = new QAction(tr("Add Comment…"), menu);
        connect(add, &QAction::triggered, this, &CodeEditor::commentRequested);
        review << add;
    }
    if (!review.isEmpty()) {
        menu->addSeparator();
        menu->addActions(review);
    }
    menu->exec(e->globalPos());
    delete menu;
}

void CodeEditor::undoEdit()
{
#ifdef MASTERTEX_HAS_LIVE
    // In a live session, Undo reverts only your own edits (never a collaborator's).
    int caret = -1;
    if (LiveSession::instance()->undo(document(), &caret)) {
        if (caret >= 0) {
            QTextCursor c = textCursor();
            c.setPosition(qBound(0, caret, document()->characterCount() - 1));
            setTextCursor(c);
        }
        return;
    }
#endif
    Review::Model::withoutTracking(document(), [this]() { undo(); });
}

void CodeEditor::redoEdit()
{
#ifdef MASTERTEX_HAS_LIVE
    int caret = -1;
    if (LiveSession::instance()->redo(document(), &caret)) {
        if (caret >= 0) {
            QTextCursor c = textCursor();
            c.setPosition(qBound(0, caret, document()->characterCount() - 1));
            setTextCursor(c);
        }
        return;
    }
#endif
    Review::Model::withoutTracking(document(), [this]() { redo(); });
}

void CodeEditor::flushReview()
{
    if (auto *model = Review::Model::find(document())) model->flush();
}

void CodeEditor::insertFromMimeData(const QMimeData *source)
{
    QTextCursor block(document());
    block.beginEditBlock();
    QPlainTextEdit::insertFromMimeData(source);
    block.endEditBlock();
    flushReview();
}

void CodeEditor::inputMethodEvent(QInputMethodEvent *e)
{
    // Accented letters and other composed input: one undo step with its review marker.
    QTextCursor block(document());
    block.beginEditBlock();
    QPlainTextEdit::inputMethodEvent(e);
    block.endEditBlock();
    flushReview();
}

void CodeEditor::setReviewLinks(const QList<ReviewLink> &links)
{
    m_reviewLinks = links;
    viewport()->update();
    m_lineNumbers->update();
}

void CodeEditor::setReviewDraft(const QTextCursor &range)
{
    m_reviewDraft = range;
    refreshExtraSelections();
}

// Review: a small mark where text was deleted, and the lines from the review
// pane's bubbles to the places they describe.
void CodeEditor::paintReview()
{
    auto *model = Review::Model::find(document());
    if (!model || (model->items().isEmpty() && m_reviewLinks.isEmpty())) return;
    QPainter p(viewport());
    p.setRenderHint(QPainter::Antialiasing);
    const QRect area = viewport()->rect();
    for (const Review::Item &it : model->items()) {
        if (!it.valid || !it.isDeletion()) continue;
        QTextCursor c(document());
        c.setPosition(it.ls);
        if (!c.block().isVisible()) continue;
        const QRect r = cursorRect(c);
        if (!r.intersects(area)) continue;
        p.setPen(Qt::NoPen);
        p.setBrush(Review::color(it.author));
        const qreal x = r.left() + 0.5, y = r.top();
        p.drawPolygon(QPolygonF{QPointF(x - 4, y), QPointF(x + 4, y), QPointF(x, y + 6)});
        p.setPen(QPen(Review::color(it.author), 1.2));
        p.drawLine(QPointF(x, y + 6), QPointF(x, r.bottom()));
    }
    for (const ReviewLink &l : m_reviewLinks) {
        QTextCursor c(document());
        c.setPosition(qBound(0, l.position, document()->characterCount() - 1));
        if (!c.block().isVisible()) continue;
        const QRect r = cursorRect(c);
        const qreal y = r.center().y() + 0.5;
        if (y < 0 || y > area.height()) continue;
        QColor col = l.color;
        col.setAlpha(l.current ? 230 : 120);
        p.setPen(QPen(col, l.current ? 1.6 : 1.0));
        if (l.fromRight) {
            const qreal x = qMin<qreal>(area.width() - 6, r.left() + 3);
            p.drawLine(QPointF(x + 5, y), QPointF(area.width(), y));
            p.setPen(Qt::NoPen);
            p.setBrush(col);
            p.drawPolygon(QPolygonF{QPointF(x, y), QPointF(x + 6, y - 3.5), QPointF(x + 6, y + 3.5)});
            continue;
        }
        const qreal x = qMax<qreal>(6, r.left() - 2);
        p.drawLine(QPointF(0, y), QPointF(x - 5, y));
        p.setPen(Qt::NoPen);
        p.setBrush(col);
        p.drawPolygon(QPolygonF{QPointF(x, y), QPointF(x - 6, y - 3.5), QPointF(x - 6, y + 3.5)});
    }
}

bool CodeEditor::nextMisspelling()
{
    const int from = textCursor().selectionEnd();
    const QTextBlock first = document()->findBlock(from);
    for (int pass = 0; pass < 2; ++pass) {
        QTextBlock b = pass == 0 ? first : document()->begin();
        for (; b.isValid(); b = b.next()) {
            if (pass == 1 && b.blockNumber() > first.blockNumber()) break;
            if (!b.layout()) continue;
            int best = -1;
            for (const QTextLayout::FormatRange &fr : b.layout()->formats()) {
                if (!fr.format.property(LatexHighlighter::SpellingError).toBool()) continue;
                const int abs = b.position() + fr.start;
                if (pass == 0 && abs < from) continue;
                if (best < 0 || abs < best) best = abs;
            }
            int s = 0, l = 0;
            if (best < 0 || !misspelledAt(best, &s, &l)) continue;
            QTextCursor c(document());
            c.setPosition(s);
            c.setPosition(s + l, QTextCursor::KeepAnchor);
            setTextCursor(c);
            ensureCursorVisible();
            QMenu menu(this);
            addSpellingActions(&menu, nullptr, s, l);
            menu.addSeparator();
            menu.addAction(tr("Next Misspelling"), this, [this]() {
                QTimer::singleShot(0, this, [this]() { nextMisspelling(); });
            });
            menu.exec(viewport()->mapToGlobal(cursorRect().bottomLeft()));
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------
// Symbols shown for \alpha, \leq … (Preferences > Completion > Auto replace)

void CodeEditor::paintConcealed()
{
    auto *h = LatexHighlighter::of(document());
    if (!h || !h->concealing()) return;
    QPainter p(viewport());
    p.setRenderHint(QPainter::TextAntialiasing);
    p.setFont(font());
    const QFontMetricsF fm(font());
    const QPointF offset = contentOffset();
    for (QTextBlock b = firstVisibleBlock(); b.isValid(); b = b.next()) {
        if (!b.isVisible()) continue;
        const QRectF r = blockBoundingGeometry(b).translated(offset);
        if (r.top() > viewport()->height()) break;
        QTextLayout *lay = b.layout();
        if (!lay) continue;
        for (const QTextLayout::FormatRange &fr : lay->formats()) {
            const QString glyph = fr.format.property(LatexHighlighter::ConcealGlyph).toString();
            if (glyph.isEmpty()) continue;
            const QTextLine line = lay->lineForTextPosition(fr.start);
            if (!line.isValid()) continue;
            const qreal x = line.cursorToX(fr.start);
            const qreal w = qMax(line.cursorToX(fr.start + 1) - x, fm.horizontalAdvance(glyph));
            p.setPen(fr.format.property(LatexHighlighter::ConcealColor).value<QColor>());
            p.drawText(QRectF(r.left() + x, r.top() + line.y(), w + 2, line.height()), Qt::AlignLeft | Qt::AlignVCenter,
                       glyph);
        }
    }
}
