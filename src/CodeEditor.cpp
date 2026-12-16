#include "CodeEditor.h"
#include "DocumentManager.h"
#include "Preferences.h"

#include <QFontDatabase>
#include <QMouseEvent>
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

class LineNumberArea : public QWidget {
public:
    explicit LineNumberArea(CodeEditor *e) : QWidget(e), m_editor(e) {}
    QSize sizeHint() const override { return {m_editor->lineNumberAreaWidth(), 0}; }

protected:
    void paintEvent(QPaintEvent *ev) override { m_editor->paintLineNumbers(ev); }
    void mousePressEvent(QMouseEvent *ev) override { m_editor->gutterPressed(ev); }

private:
    CodeEditor *m_editor;
};

struct BookmarkData : QTextBlockUserData {
    int number = 0;
};

int bookmarkOf(const QTextBlock &b)
{
    auto *d = dynamic_cast<BookmarkData *>(b.userData());
    return d ? d->number : 0;
}

// Recent edit positions per document; cursors move with the text.
QHash<QTextDocument *, QList<QTextCursor>> &changeLog()
{
    static QHash<QTextDocument *, QList<QTextCursor>> log;
    return log;
}

void trackChanges(QTextDocument *doc)
{
    if (doc->property("mtTracked").toBool()) return;
    doc->setProperty("mtTracked", true);
    QObject::connect(doc, &QTextDocument::contentsChange, doc, [doc](int pos, int, int added) {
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

const QSet<QString> &verbatimEnvs()
{
    static const QSet<QString> s = {"verbatim", "verbatim*", "Verbatim", "Verbatim*", "BVerbatim",
                                    "lstlisting", "minted", "comment", "alltt", "filecontents",
                                    "filecontents*"};
    return s;
}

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

struct FoldInfo {
    QHash<int, int> regions;   // start block -> end block (the largest region starting there)
    int documentStart = -1;    // line of \begin{document}
};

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

// Fold state of one document, shared by every editor that shows it.
class FoldState : public QObject {
public:
    static FoldState *of(QTextDocument *doc)
    {
        if (auto *o = doc->property("mtFoldState").value<QObject *>()) return static_cast<FoldState *>(o);
        return new FoldState(doc);
    }

    QTextDocument *doc;
    FoldInfo info;
    QList<QTextCursor> folded;           // at the start of each folded start line; moves with the text
    QList<QPointer<QWidget>> views;      // gutters and viewports to repaint
    QList<QPointer<CodeEditor>> editors;
    QTimer timer;

    void ensureFresh()
    {
        if (timer.isActive()) { timer.stop(); recompute(); }
    }
    bool isFolded(int start) const
    {
        for (const QTextCursor &c : folded) if (c.blockNumber() == start) return true;
        return false;
    }
    void setFolded(int start, bool on)
    {
        for (int k = folded.size() - 1; k >= 0; --k)
            if (folded[k].blockNumber() == start) folded.removeAt(k);
        if (on && info.regions.contains(start)) folded.append(QTextCursor(doc->findBlockByNumber(start)));
        apply();
    }
    // Unfolds every folded region that hides this block.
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
    void recompute()
    {
        QStringList lines;
        lines.reserve(doc->blockCount());
        for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) lines << b.text();
        info = computeFolds(lines);
        apply(true);
    }
    // keepCursorsVisible: after an edit, a fold that would now hide an
    // editor's cursor (a region grew because a heading or \end was edited
    // away) is opened instead.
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
    explicit FoldState(QTextDocument *d) : QObject(d), doc(d)
    {
        doc->setProperty("mtFoldState", QVariant::fromValue<QObject *>(this));
        timer.setSingleShot(true);
        timer.setInterval(300);
        connect(&timer, &QTimer::timeout, this, [this]() { recompute(); });
        connect(doc, &QTextDocument::contentsChange, this, [this](int pos, int removed, int added) {
            onEdit(pos, removed, added);
            timer.start();
        });
        recompute();
    }

    // Editing a folded line, or hidden text (Replace All, undo …), opens the fold.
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
    const int oldPos = textCursor().position();
    m_inKey = true;
    handleKey(e);
    m_inKey = false;
    skipHiddenLines(oldPos);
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
