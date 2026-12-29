/**
 * @file ReviewPane.cpp
 * @brief Implementation of the review pane and its bubbles.
 */

#include "ReviewPane.h"

#include "CodeEditor.h"
#include "Preferences.h"
#include "Review.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTextBlock>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <climits>
#include <algorithm>
#include <functional>

namespace {

/** @brief The font of the bubbles, from the Preferences. */
QFont bubbleFont()
{
    QFont f;
    const QString family = Prefs::text(Prefs::ReviewFont);
    if (!family.isEmpty()) f.setFamily(family);
    f.setPointSize(qBound(8, Prefs::number(Prefs::ReviewFontSize), 24));
    return f;
}

/**
 * @brief Text prepared for a bubble: shortened, escaped, line breaks visible.
 *
 * @param s Text.
 * @param max Longest length shown.
 */
QString shown(QString s, int max = 280)
{
    if (s.size() > max) s = s.left(max) + "…";
    s = s.toHtmlEscaped();
    s.replace('\n', "⏎<br>");
    s.replace("  ", "&nbsp; ");
    return s;
}

} // namespace

/** @brief One bubble: a change, a comment, or a comment being written. */
class ReviewBubble : public QFrame {
public:
    std::function<void()> onFirst, onSecond, onClick;
    std::function<void(const QString &)> onPost;
    QColor color;
    bool current = false;
    int item = -1;

    /**
     * @brief Creates an empty bubble.
     *
     * @param parent Parent widget.
     */
    explicit ReviewBubble(QWidget *parent) : QFrame(parent)
    {
        auto *lay = new QVBoxLayout(this);
        lay->setContentsMargins(10, 7, 10, 7);
        lay->setSpacing(4);
        m_head = new QLabel;
        m_body = new QLabel;
        m_body->setWordWrap(true);
        m_body->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        m_body->setTextFormat(Qt::RichText);
        m_body->setTextInteractionFlags(Qt::NoTextInteraction);
        m_text = new QPlainTextEdit;
        m_text->setPlaceholderText(tr("Write a comment…"));
        m_text->setFixedHeight(70);
        m_text->hide();
        lay->addWidget(m_head);
        lay->addWidget(m_body);
        lay->addWidget(m_text);
        auto *row = new QHBoxLayout;
        row->setSpacing(6);
        m_first = new QPushButton;
        m_second = new QPushButton;
        for (QPushButton *b : {m_first, m_second}) {
            b->setAutoDefault(false);
            b->setCursor(Qt::PointingHandCursor);
        }
        row->addStretch();
        row->addWidget(m_second);
        row->addWidget(m_first);
        lay->addLayout(row);
        connect(m_first, &QPushButton::clicked, this, [this]() {
            if (m_text->isVisible()) { if (onPost) onPost(m_text->toPlainText()); }
            else if (onFirst) onFirst();
        });
        connect(m_second, &QPushButton::clicked, this, [this]() { if (onSecond) onSecond(); });
        setCursor(Qt::PointingHandCursor);
    }

    /** @brief The text box of a new comment. */
    QPlainTextEdit *textBox() const { return m_text; }

    /**
     * @brief Shows a change or comment.
     *
     * @param it Item to show.
     * @param isCurrent True if it is the item at the cursor.
     * @param line Line number to show, or 0 for none.
     */
    void showItem(const Review::Item &it, bool isCurrent, int line)
    {
        current = isCurrent;
        color = Review::color(it.author);
        setFonts();
        m_text->hide();
        QString when = QLocale().toString(it.time.date(), QLocale::ShortFormat) + " " + it.time.toString("HH:mm");
        if (line > 0) when += " · " + tr("line %1").arg(line);
        m_head->setText(QString("<span style='color:%1'><b>%2</b></span> &nbsp;<span style='color:gray'>%3</span>")
                            .arg(color.name(), it.author.toHtmlEscaped(), when));
        const QString c = color.name();
        QString body;
        if (!it.valid) {
            body = tr("<i>This marker no longer matches the text after it (was the file edited elsewhere?).</i>");
            m_first->setText(tr("Remove Marker"));
            m_second->hide();
        } else if (it.kind == Review::Item::Comment) {
            body = QString("<span style='color:%1'>%2</span><br><span style='color:gray'>%3 “%4”</span>")
                       .arg(c, shown(it.note, 1200), tr("on"), shown(it.to, 120));
            m_first->setText(tr("Remove"));
            m_second->hide();
        } else {
            if (it.from.isEmpty())
                body = QString("<span style='color:gray'>%1</span> <span style='color:%2'>%3</span>").arg(tr("Inserted:"), c, shown(it.to));
            else if (it.to.isEmpty())
                body = QString("<span style='color:gray'>%1</span> <span style='color:%2'><s>%3</s></span>").arg(tr("Deleted:"), c, shown(it.from));
            else
                body = QString("<span style='color:%1'><s>%2</s></span> <span style='color:gray'>→</span> <span style='color:%1'>%3</span>")
                           .arg(c, shown(it.from), shown(it.to));
            m_first->setText(tr("Accept"));
            m_second->setText(tr("Reject"));
            m_second->show();
        }
        m_first->show();
        m_body->setText(body);
        m_body->show();
        update();
    }

    /** @brief Shows an empty text box for a new comment. */
    void showDraft()
    {
        current = true;
        color = Review::color(Review::author());
        setFonts();
        m_head->setText(QString("<span style='color:%1'><b>%2</b></span> &nbsp;<span style='color:gray'>%3</span>")
                            .arg(color.name(), Review::author().toHtmlEscaped(), tr("new comment")));
        m_body->hide();
        m_text->show();
        m_first->setText(tr("Post"));
        m_second->setText(tr("Cancel"));
        m_first->show();
        m_second->show();
        update();
    }

    /**
     * @brief Height the content needs.
     *
     * @param width Width of the bubble.
     */
    int heightFor(int width)
    {
        m_body->setMaximumHeight(QWIDGETSIZE_MAX);
        m_body->setToolTip(QString());
        return layout()->totalHeightForWidth(width);
    }

    /**
     * @brief Cuts the text so that the buttons stay visible; the whole text is then in the tooltip.
     *
     * @param width Width of the bubble.
     * @param limit Largest height allowed.
     * @return Height of the bubble.
     */
    int fitHeight(int width, int limit)
    {
        const int h = heightFor(width);
        if (h <= limit || m_body->isHidden()) return qMin(h, limit);
        const QMargins m = layout()->contentsMargins();
        const int body = m_body->heightForWidth(width - m.left() - m.right());
        m_body->setMaximumHeight(qMax(m_body->fontMetrics().height(), body - (h - limit)));
        m_body->setToolTip(m_body->text());
        return limit;
    }

protected:
    /** @brief Draws the rounded frame in the author's color. */
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QColor fill = palette().color(QPalette::Base);
        if (current) {
            QColor tint = color;
            tint.setAlpha(28);
            p.setBrush(fill);
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 7, 7);
            fill = tint;
        }
        p.setBrush(fill);
        QColor border = color;
        border.setAlpha(current ? 255 : 150);
        p.setPen(QPen(border, current ? 2.0 : 1.0));
        p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 7, 7);
    }
    /**
     * @brief Reports a click.
     *
     * @param e Event.
     */
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton && onClick) onClick();
        QFrame::mousePressEvent(e);
    }

private:
    /** @brief Applies the review font to the content. */
    void setFonts()
    {
        const QFont f = bubbleFont();
        for (QWidget *w : {static_cast<QWidget *>(m_head), static_cast<QWidget *>(m_body),
                           static_cast<QWidget *>(m_text), static_cast<QWidget *>(m_first),
                           static_cast<QWidget *>(m_second)})
            w->setFont(f);
        QFont small = f;
        small.setPointSizeF(f.pointSizeF() * 0.9);
        m_head->setFont(small);
    }

    QLabel *m_head;
    QLabel *m_body;
    QPlainTextEdit *m_text;
    QPushButton *m_first;
    QPushButton *m_second;
};

// ---------------------------------------------------------------------------

ReviewPane::ReviewPane(QWidget *parent) : QWidget(parent)
{
    setMinimumWidth(180);
    setAutoFillBackground(true);
    QPalette pal = palette();
    pal.setColor(QPalette::Window, pal.color(QPalette::AlternateBase));
    setPalette(pal);
    m_empty = new QLabel(tr("No suggested changes or comments in this file.\n\n"
                            "Review > Track Changes makes your edits suggestions; select text and "
                            "choose Review > Add Comment to comment on it."),
                         this);
    m_empty->setWordWrap(true);
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setStyleSheet("color: gray;");
    m_scroll = new QScrollBar(Qt::Horizontal, this);
    m_scroll->hide();
    connect(m_scroll, &QScrollBar::valueChanged, this, &ReviewPane::scheduleLayout);
    m_layoutTimer.setSingleShot(true);
    m_layoutTimer.setInterval(0);
    connect(&m_layoutTimer, &QTimer::timeout, this, &ReviewPane::relayout);
    connect(Preferences::instance(), &Preferences::changed, this, &ReviewPane::scheduleLayout);
}

void ReviewPane::setEdge(Qt::Edge edge)
{
    m_edge = edge;
    m_shownSlot = -1;
    if (isRow()) {
        setMinimumSize(0, 130);
    } else {
        setMinimumSize(180, 0);
        m_scroll->hide();
    }
    updateGeometry();
    scheduleLayout();
}

bool ReviewPane::isReviewInProgress() const
{
    return m_draft || (m_editor && m_model && (m_model->tracking() || !m_model->items().isEmpty()));
}

void ReviewPane::setEditor(CodeEditor *editor)
{
    if (editor == m_editor) return;
    for (const auto &c : m_connections) disconnect(c);
    m_connections.clear();
    if (m_editor) m_editor->setReviewLinks({});
    if (m_draft) finishDraft();
    m_editor = editor;
    m_model = editor ? Review::Model::of(editor->document()) : nullptr;
    if (editor) {
        m_connections << connect(m_model, &Review::Model::changed, this, &ReviewPane::scheduleLayout)
                      << connect(m_model, &Review::Model::changed, this, &ReviewPane::reviewStateChanged)
                      << connect(m_model, &Review::Model::trackingChanged, this, &ReviewPane::reviewStateChanged)
                      << connect(editor->verticalScrollBar(), &QScrollBar::valueChanged, this, &ReviewPane::scheduleLayout)
                      << connect(editor, &QPlainTextEdit::cursorPositionChanged, this, &ReviewPane::scheduleLayout)
                      << connect(editor, &QPlainTextEdit::blockCountChanged, this, &ReviewPane::scheduleLayout)
                      << connect(editor, &QObject::destroyed, this, [this]() { setEditor(nullptr); });
    }
    m_shownSlot = -1;
    scheduleLayout();
    emit reviewStateChanged();
}

void ReviewPane::scheduleLayout()
{
    if (!m_layoutTimer.isActive()) m_layoutTimer.start();
}

void ReviewPane::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    scheduleLayout();
}

void ReviewPane::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    scheduleLayout();
}

void ReviewPane::hideEvent(QHideEvent *e)
{
    QWidget::hideEvent(e);
    if (m_editor) m_editor->setReviewLinks({});
}

void ReviewPane::wheelEvent(QWheelEvent *e)
{
    if (!isRow() || m_scroll->isHidden()) {
        QWidget::wheelEvent(e);
        return;
    }
    const QPoint pixels = e->pixelDelta(), angle = e->angleDelta();
    const QPoint d = pixels.isNull() ? angle / 2 : pixels;
    m_scroll->setValue(m_scroll->value() - (qAbs(d.x()) > qAbs(d.y()) ? d.x() : d.y()));
    e->accept();
}

int ReviewPane::currentIndex() const
{
    if (!m_editor || !m_model) return -1;
    const QTextCursor c = m_editor->textCursor();
    return m_model->indexAt(c.hasSelection() ? c.selectionStart() : c.position());
}

void ReviewPane::relayout()
{
    m_lines.clear();
    const int margin = 8;
    const int connector = 18;   // room on the right for the lines
    const int width = qMax(120, this->width() - margin - connector);
    if (!m_editor || !m_model || !isVisible()) {
        for (ReviewBubble *b : m_bubbles) b->hide();
        m_scroll->hide();
        m_empty->setVisible(isVisible());
        m_empty->setGeometry(rect().adjusted(16, 16, -16, -16));
        update();
        return;
    }
    if (isRow()) {
        relayoutRow();
        return;
    }
    const bool right = m_edge == Qt::RightEdge;
    const int left = right ? connector : margin;
    const auto &items = m_model->items();
    const int current = currentIndex();
    QWidget *view = m_editor->viewport();
    // Lines to the text only when the editor stands next to the pane.
    const bool beside = m_editor->isVisible() && m_editor->window() == window();

    struct Entry { int item; int position; int y; };   // item -1: the comment being written
    QList<Entry> entries;
    auto yOf = [&](int position) -> int {
        QTextCursor c(m_editor->document());
        c.setPosition(qBound(0, position, m_editor->document()->characterCount() - 1));
        if (!c.block().isVisible()) return INT_MIN;
        const QRect r = m_editor->cursorRect(c);
        return mapFromGlobal(view->mapToGlobal(QPoint(0, r.center().y()))).y();
    };
    for (int i = 0; i < items.size(); ++i) {
        const Review::Item &it = items[i];
        const int position = it.isDeletion() || !it.valid ? it.ls : it.rs;
        const int y = yOf(position);
        if (y == INT_MIN) continue;
        if (i != current && (y < -20 || y > height() + 20)) continue;
        entries << Entry{i, position, y};
    }
    if (m_draft && !m_draftRange.isNull()) {
        const int y = yOf(m_draftRange.selectionStart());
        if (y != INT_MIN) entries << Entry{-1, m_draftRange.selectionStart(), y};
    }
    std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) { return a.y < b.y; });

    // Bubbles beside their lines, pushed down so they don't overlap, then up if they run off the bottom.
    while (m_bubbles.size() < entries.size()) {
        auto *b = new ReviewBubble(this);
        m_bubbles << b;
    }
    QList<ReviewBubble *> used;
    QList<QRect> boxes;
    int pool = 0;
    for (const Entry &e : entries) {
        ReviewBubble *b;
        if (e.item < 0) {
            b = m_draft;
        } else {
            b = m_bubbles[pool++];
            fillBubble(b, e.item, e.item == current);
        }
        const int h = b->heightFor(width);
        boxes << QRect(left, e.y - 14, width, h);
        used << b;
    }
    for (int k = 1; k < boxes.size(); ++k)
        if (boxes[k].top() < boxes[k - 1].bottom() + 6) boxes[k].moveTop(boxes[k - 1].bottom() + 6);
    int limit = height() - 4;
    for (int k = int(boxes.size()) - 1; k >= 0; --k) {
        if (boxes[k].bottom() > limit) boxes[k].moveBottom(limit);
        limit = boxes[k].top() - 6;
    }
    for (int k = 0; k < boxes.size(); ++k)
        if (boxes[k].top() < 4 && (k == 0 || boxes[k].top() < boxes[k - 1].bottom() + 6))
            boxes[k].moveTop(k == 0 ? 4 : boxes[k - 1].bottom() + 6);

    QList<CodeEditor::ReviewLink> links;
    for (int k = 0; k < used.size(); ++k) {
        ReviewBubble *b = used[k];
        b->setGeometry(boxes[k]);
        b->show();
        b->raise();
        const Entry &e = entries[k];
        const bool isCurrent = e.item < 0 || e.item == current;
        if (beside && e.y >= 0 && e.y <= height()) {
            const qreal by = qBound<qreal>(boxes[k].top() + 10, e.y, boxes[k].bottom() - 10);
            m_lines << Line{QPointF(right ? boxes[k].left() : boxes[k].right() + 1, by),
                            QPointF(right ? 0 : this->width(), e.y), b->color, isCurrent};
            int position = e.position;
            if (right) {   // point at the end of the text, or of its first line on the screen
                QTextCursor c(m_editor->document());
                c.setPosition(position);
                c.movePosition(QTextCursor::EndOfLine);
                position = qMin(c.position(), e.item < 0 ? m_draftRange.selectionEnd() : qMax(position, items[e.item].re));
            }
            links << CodeEditor::ReviewLink{position, b->color, isCurrent, right};
        }
    }
    for (int k = pool; k < m_bubbles.size(); ++k) m_bubbles[k]->hide();
    m_empty->setVisible(entries.isEmpty() && items.isEmpty());
    m_empty->setGeometry(rect().adjusted(16, 16, -16, -16));
    m_editor->setReviewLinks(links);
    update();
}

void ReviewPane::relayoutRow()
{
    const int gap = 8;
    const int width = 270;
    const auto &items = m_model->items();
    const int current = currentIndex();
    // The comment being written stands where it will stay once posted.
    int draftSlot = -1;
    if (m_draft && !m_draftRange.isNull()) {
        draftSlot = 0;
        while (draftSlot < items.size() && items[draftSlot].rs <= m_draftRange.selectionStart()) ++draftSlot;
    }
    const int count = int(items.size()) + (draftSlot >= 0 ? 1 : 0);

    const int total = gap + count * (width + gap);
    const bool scrolls = total > this->width();
    const int bar = scrolls ? m_scroll->sizeHint().height() : 0;
    {
        QSignalBlocker block(m_scroll);
        m_scroll->setRange(0, qMax(0, total - this->width()));
        m_scroll->setPageStep(this->width());
        m_scroll->setSingleStep(40);
        // Bring the current bubble into view when another one becomes current.
        const int slot = draftSlot >= 0 ? draftSlot : current;
        if (slot >= 0 && slot != m_shownSlot) {
            const int x = gap + slot * (width + gap);
            if (x - gap < m_scroll->value()) m_scroll->setValue(x - gap);
            else if (x + width + gap > m_scroll->value() + this->width()) m_scroll->setValue(x + width + gap - this->width());
        }
        m_shownSlot = slot;
    }
    m_scroll->setGeometry(0, height() - bar, this->width(), bar);
    m_scroll->setVisible(scrolls);

    // Only the bubbles in view are filled, so that a long review stays fast.
    int pool = 0;
    for (int slot = 0; slot < count; ++slot) {
        const int x = gap + slot * (width + gap) - m_scroll->value();
        const bool draft = slot == draftSlot;
        if (!draft && (x + width < 0 || x > this->width())) continue;
        ReviewBubble *b = m_draft;
        if (!draft) {
            const int index = draftSlot >= 0 && slot > draftSlot ? slot - 1 : slot;
            if (pool == m_bubbles.size()) m_bubbles << new ReviewBubble(this);
            b = m_bubbles[pool++];
            fillBubble(b, index, index == current && !m_draft);
        }
        b->setGeometry(x, gap, width, b->fitHeight(width, height() - bar - 2 * gap));
        b->show();
    }
    for (int k = pool; k < m_bubbles.size(); ++k) m_bubbles[k]->hide();
    m_scroll->raise();
    m_empty->setVisible(count == 0);
    m_empty->setGeometry(rect().adjusted(16, 16, -16, -16));
    m_editor->setReviewLinks({});   // no lines to the text from here: bubbles give line numbers
    update();
}

void ReviewPane::fillBubble(ReviewBubble *b, int index, bool isCurrent)
{
    const Review::Item &it = m_model->items()[index];
    const int position = it.isDeletion() || !it.valid ? it.ls : it.rs;
    b->item = index;
    b->showItem(it, isCurrent, isRow() ? m_editor->document()->findBlock(position).blockNumber() + 1 : 0);
    const bool valid = it.valid;
    const bool change = it.kind == Review::Item::Change;
    b->onFirst = [this, index, change, valid]() {
        if (!m_model) return;
        if (change && valid) m_model->accept(index);
        else m_model->removeComment(index);
    };
    b->onSecond = [this, index]() { if (m_model) m_model->reject(index); };
    b->onClick = [this, index]() { go(index); };
}

void ReviewPane::paintEvent(QPaintEvent *e)
{
    QWidget::paintEvent(e);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    for (const Line &l : m_lines) {
        QColor c = l.color;
        c.setAlpha(l.current ? 230 : 120);
        p.setPen(QPen(c, l.current ? 1.6 : 1.0));
        // out of the bubble, then across to the line of the text
        const qreal side = l.to.x() < l.from.x() ? -1 : 1;
        const qreal bend = l.from.x() + side * 7;
        QPainterPath path(l.from);
        path.lineTo(bend, l.from.y());
        path.lineTo(bend + side * 6, l.to.y());
        path.lineTo(l.to);
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }
}

void ReviewPane::go(int index)
{
    if (!m_editor || !m_model || index < 0 || index >= m_model->items().size()) return;
    const Review::Item &it = m_model->items()[index];
    QTextCursor c = m_editor->textCursor();
    c.setPosition(it.isDeletion() || !it.valid ? it.ls : it.rs);
    m_editor->setTextCursor(c);
    m_editor->centerCursor();
    m_editor->setFocus();
}

void ReviewPane::gotoNext()
{
    if (!m_editor || !m_model) return;
    if (m_model->items().isEmpty()) { emit message(tr("No changes or comments in this file.")); return; }
    int i = m_model->next(m_editor->textCursor().position());
    if (i < 0) {
        i = 0;
        emit message(tr("Back to the first change."));
    }
    go(i);
}

void ReviewPane::gotoPrevious()
{
    if (!m_editor || !m_model) return;
    if (m_model->items().isEmpty()) { emit message(tr("No changes or comments in this file.")); return; }
    int i = m_model->previous(m_editor->textCursor().position());
    if (i < 0) {
        i = int(m_model->items().size()) - 1;
        emit message(tr("Back to the last change."));
    }
    go(i);
}

void ReviewPane::acceptCurrent()
{
    const int i = currentIndex();
    if (i < 0 || m_model->items()[i].kind != Review::Item::Change) {
        emit message(tr("Put the cursor on a change first (Review > Next Change)."));
        return;
    }
    m_model->accept(i);
}

void ReviewPane::rejectCurrent()
{
    const int i = currentIndex();
    if (i < 0 || m_model->items()[i].kind != Review::Item::Change) {
        emit message(tr("Put the cursor on a change first (Review > Next Change)."));
        return;
    }
    m_model->reject(i);
}

void ReviewPane::acceptAll()
{
    if (!m_model || m_model->count(Review::Item::Change) == 0) {
        emit message(tr("No changes to accept in this file."));
        return;
    }
    const int n = m_model->count(Review::Item::Change);
    m_model->acceptAll();
    emit message(tr("%n change(s) accepted. Edit > Undo takes them back.", nullptr, n));
}

void ReviewPane::rejectAll()
{
    if (!m_model || m_model->count(Review::Item::Change) == 0) {
        emit message(tr("No changes to reject in this file."));
        return;
    }
    const int n = m_model->count(Review::Item::Change);
    m_model->rejectAll();
    emit message(tr("%n change(s) rejected. Edit > Undo takes them back.", nullptr, n));
}

void ReviewPane::removeCurrentComment()
{
    const int i = currentIndex();
    if (i < 0 || m_model->items()[i].kind != Review::Item::Comment) {
        emit message(tr("Put the cursor on a comment first."));
        return;
    }
    m_model->removeComment(i);
}

void ReviewPane::startComment()
{
    if (!m_editor) return;
    const QTextCursor sel = m_editor->textCursor();
    if (!sel.hasSelection()) {
        emit message(tr("Select the text you want to comment on first."));
        return;
    }
    if (m_draft) finishDraft();
    if (!isVisible()) show();
    m_draftRange = sel;
    m_editor->setReviewDraft(m_draftRange);
    m_draft = new ReviewBubble(this);
    m_draft->showDraft();
    m_draft->onPost = [this](const QString &text) {
        if (!m_model || !m_editor) return;
        if (text.trimmed().isEmpty()) {
            m_draft->textBox()->setFocus();
            return;
        }
        QString why;
        const int a = m_draftRange.selectionStart(), b = m_draftRange.selectionEnd();
        finishDraft();
        if (!m_model->addComment(a, b, text.trimmed(), &why)) emit message(why);
    };
    m_draft->onSecond = [this]() { finishDraft(); };
    emit reviewStateChanged();
    scheduleLayout();
    relayout();
    m_draft->textBox()->setFocus();
}

void ReviewPane::finishDraft()
{
    if (m_editor) m_editor->setReviewDraft(QTextCursor());
    if (m_draft) {
        m_draft->hide();
        m_draft->deleteLater();
        m_draft = nullptr;
    }
    m_draftRange = QTextCursor();
    scheduleLayout();
    emit reviewStateChanged();
}
