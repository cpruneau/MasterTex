/**
 * @file Review.cpp
 * @brief Implementation of the review markers and of Track Changes.
 */

#include "Review.h"

#include "Preferences.h"

#include <QPlainTextEdit>
#include <QProcess>
#include <QSettings>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QVariantMap>
#include <algorithm>

namespace Review {

namespace {

const QChar kNewline(0x23CE);   // ⏎ stands for a line break inside a marker
const char *kTimeFormat = "yyyy-MM-dd HH:mm";

/**
 * @brief Writes line breaks as ⏎, as they are stored in a marker.
 *
 * @param s Text.
 */
QString encode(QString s) { return s.replace('\n', kNewline); }
/**
 * @brief Turns ⏎ back into line breaks.
 *
 * @param s Text from a marker.
 */
QString decode(QString s) { return s.replace(kNewline, '\n'); }
/**
 * @brief True for a space, tab or line break.
 *
 * @param c Character.
 */
bool isSpace(QChar c) { return c == ' ' || c == '\t' || c == '\n'; }
/**
 * @brief True for a character that belongs to a word or command name.
 *
 * @param c Character.
 */
bool isWord(QChar c) { return c.isLetterOrNumber() || c == '@' || c.category() == QChar::Mark_NonSpacing; }

/**
 * @brief The white space at the start of a text.
 *
 * @param s Text.
 */
QString leadingSpace(const QString &s)
{
    int k = 0;
    while (k < s.size() && isSpace(s[k])) ++k;
    return s.left(k);
}

/**
 * @brief Number of backslashes right before position i.
 *
 * @param t Text.
 * @param i Position.
 */
int backslashesBefore(const QString &t, int i)
{
    int n = 0;
    while (i - 1 - n >= 0 && t[i - 1 - n] == '\\') ++n;
    return n;
}

/**
 * @brief Index of the first unescaped \% of a line, or -1.
 *
 * @param line One line of LaTeX.
 */
int firstCommentChar(const QString &line)
{
    for (int k = 0; k < line.size(); ++k)
        if (line[k] == '%' && backslashesBefore(line, k) % 2 == 0) return k;
    return -1;
}

/**
 * @brief Reads the time of a marker, with or without seconds.
 *
 * @param s Text.
 * @return An invalid time if it cannot be read.
 */
QDateTime parseTime(const QString &s)
{
    QDateTime t = QDateTime::fromString(s.trimmed(), kTimeFormat);
    if (!t.isValid()) t = QDateTime::fromString(s.trimmed(), "yyyy-MM-dd HH:mm:ss");
    return t;
}

/**
 * @brief A name that can stand in a marker; "Anonymous" if it is empty.
 *
 * @param a Name.
 */
QString cleanAuthor(QString a)
{
    a.remove('\n').remove('\r').remove(kNewline);
    return a.trimmed().isEmpty() ? QStringLiteral("Anonymous") : a.trimmed();
}

/**
 * @brief The text of a document with normal line breaks.
 *
 * @param doc Document.
 */
QString documentText(const QTextDocument *doc)
{
    QString t = doc->toRawText();
    t.replace(QChar::ParagraphSeparator, '\n');
    return t;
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

} // namespace

// ---------------------------------------------------------------------------
// Authors and colors

QString author()
{
    const QString chosen = Prefs::text(Prefs::ReviewAuthor).trimmed();
    if (!chosen.isEmpty()) return cleanAuthor(chosen);
    static const QString fallback = [] {
        const QString git = Prefs::findProgram("git");
        if (!git.isEmpty()) {
            QProcess p;
            p.setProcessEnvironment(Prefs::environment());
            p.start(git, {"config", "--global", "user.name"});
            if (p.waitForFinished(3000)) {
                const QString name = QString::fromUtf8(p.readAllStandardOutput()).trimmed();
                if (!name.isEmpty()) return name;
            }
        }
        return qEnvironmentVariable("USER");
    }();
    return cleanAuthor(fallback);
}

QStringList paletteNames()
{
    return {"Bright", "Soft", "Colour-blind safe"};
}

QList<QColor> palette(const QString &name)
{
    QStringList hex;
    if (name == "Soft")
        hex = {"#c0504d", "#4f81bd", "#9bbb59", "#8064a2", "#f79646", "#4bacc6", "#b65f9c", "#7f6a4f"};
    else if (name == "Colour-blind safe")
        hex = {"#0072b2", "#d55e00", "#009e73", "#cc79a7", "#e69f00", "#56b4e9", "#7f7f7f"};
    else
        hex = {"#d62728", "#1f77b4", "#2ca02c", "#9467bd", "#ff7f0e", "#17becf", "#e377c2", "#8c564b"};
    QList<QColor> out;
    for (const QString &h : hex) out << QColor(h);
    return out;
}

QColor color(const QString &who)
{
    QSettings s;
    QVariantMap map = s.value("review/authorColors").toMap();
    int index = map.value(who, -1).toInt();
    if (index < 0) {
        index = int(map.size());
        map.insert(who, index);
        s.setValue("review/authorColors", map);
    }
    const QList<QColor> pal = palette(Prefs::text(Prefs::ReviewPalette));
    return pal.value(index % pal.size());
}

void forgetColors()
{
    QSettings().remove("review/authorColors");
}

// ---------------------------------------------------------------------------
// Format

QString changeText(const QString &from, const QString &to, const QString &who, const QDateTime &time)
{
    const QString lead = leadingSpace(to);
    return lead + "%From: " + encode(from) + ", To: " + encode(to) + ", A: " + cleanAuthor(who)
           + ", Time: " + time.toString(kTimeFormat) + "\n" + to.mid(lead.size());
}

QString commentText(const QString &note, const QString &on, const QString &who, const QDateTime &time)
{
    const QString lead = leadingSpace(on);
    QString n = note;
    n.replace("\r", "");
    return lead + "%Comment: " + encode(n) + ", On: " + encode(on) + ", A: " + cleanAuthor(who)
           + ", Time: " + time.toString(kTimeFormat) + "\n" + on.mid(lead.size());
}

QList<Item> parse(const QString &text)
{
    QList<Item> out;
    int lineStart = 0;
    while (lineStart <= text.size()) {
        int lineEnd = int(text.indexOf('\n', lineStart));
        const bool hasBreak = lineEnd >= 0;
        if (!hasBreak) lineEnd = int(text.size());
        // Cheap test first: most lines have no marker.
        const int quick = int(text.indexOf('%', lineStart));
        if (quick >= 0 && quick < lineEnd) {
            const QString line = text.mid(lineStart, lineEnd - lineStart);
            const int k = firstCommentChar(line);
            const bool change = k >= 0 && line.mid(k).startsWith("%From: ");
            const bool comment = k >= 0 && line.mid(k).startsWith("%Comment: ");
            if (change || comment) {
                QString s = line.mid(k + (change ? 7 : 10));
                const int tpos = int(s.lastIndexOf(", Time: "));
                const QDateTime time = tpos >= 0 ? parseTime(s.mid(tpos + 8)) : QDateTime();
                const int apos = tpos >= 0 ? int(s.left(tpos).lastIndexOf(", A: ")) : -1;
                if (time.isValid() && apos >= 0) {
                    Item it;
                    it.kind = change ? Item::Change : Item::Comment;
                    it.author = s.mid(apos + 5, tpos - apos - 5);
                    it.time = time;
                    s = s.left(apos);
                    it.ms = lineStart + k;
                    it.rs = hasBreak ? lineEnd + 1 : lineEnd;
                    const QString sep = change ? QStringLiteral(", To: ") : QStringLiteral(", On: ");
                    // The separator may also occur in the texts: take the split that matches the document.
                    QList<int> splits;
                    for (int c = int(s.indexOf(sep)); c >= 0; c = int(s.indexOf(sep, c + 1))) splits << c;
                    bool found = false;
                    for (int c : splits) {
                        const QString first = decode(s.left(c));
                        const QString second = decode(s.mid(c + sep.size()));
                        const QString lead = leadingSpace(second);
                        const QString body = second.mid(lead.size());
                        const bool ok = it.ms >= lead.size() && text.mid(it.ms - lead.size(), lead.size()) == lead
                                        && text.mid(it.rs, body.size()) == body
                                        && (hasBreak || body.isEmpty()) && (change || !second.trimmed().isEmpty());
                        if (!ok && !(c == splits.first())) continue;
                        if (change) it.from = first; else it.note = first;
                        it.to = second;
                        it.valid = ok;
                        it.ls = ok ? it.ms - int(lead.size()) : it.ms;
                        it.re = ok ? it.rs + int(body.size()) : it.rs;
                        found = ok;
                        if (ok) break;
                    }
                    if (!splits.isEmpty()) {
                        if (!found) {   // keep the first reading, marked invalid
                            const int c = splits.first();
                            if (change) it.from = decode(s.left(c)); else it.note = decode(s.left(c));
                            it.to = decode(s.mid(c + sep.size()));
                            it.valid = false;
                            it.ls = it.ms;
                            it.re = it.rs;
                        }
                        out << it;
                    }
                }
            }
        }
        if (!hasBreak) break;
        lineStart = lineEnd + 1;
    }
    return out;
}

// ---------------------------------------------------------------------------
// Model

Model *Model::find(const QTextDocument *doc)
{
    if (!doc) return nullptr;
    return static_cast<Model *>(doc->property("mtReview").value<QObject *>());
}

Model *Model::of(QTextDocument *doc)
{
    if (Model *m = find(doc)) return m;
    return new Model(doc);
}

Model::Model(QTextDocument *doc) : QObject(doc), m_doc(doc)
{
    doc->setProperty("mtReview", QVariant::fromValue<QObject *>(this));
    m_tracking = Prefs::text(Prefs::ReviewMode) == "suggestions";
    resync();
    connect(doc, &QTextDocument::contentsChange, this, &Model::onContentsChange);
}

void Model::addEditor(QPlainTextEdit *editor)
{
    m_editors.removeAll(nullptr);
    if (!m_editors.contains(editor)) m_editors << editor;
}

int Model::count(Item::Kind kind) const
{
    return int(std::count_if(m_items.begin(), m_items.end(), [kind](const Item &i) { return i.kind == kind; }));
}

void Model::setTracking(bool on)
{
    if (on == m_tracking) return;
    m_tracking = on;
    emit trackingChanged(on);
}

void Model::resync()
{
    m_shadow = documentText(m_doc);
    reparse();
}

void Model::reparse()
{
    const bool hadItems = !m_items.isEmpty();
    m_items = parse(m_shadow);
    if (hadItems || !m_items.isEmpty()) emit changed();
}

int Model::indexAt(int pos) const
{
    for (int i = 0; i < m_items.size(); ++i)
        if (pos >= m_items[i].ls && pos <= m_items[i].re) return i;
    return -1;
}

int Model::next(int pos) const
{
    for (int i = 0; i < m_items.size(); ++i)
        if (m_items[i].ls > pos) return i;
    return -1;
}

int Model::previous(int pos) const
{
    for (int i = int(m_items.size()) - 1; i >= 0; --i)
        if (m_items[i].ls < pos && !(pos >= m_items[i].ls && pos <= m_items[i].re)) return i;
    return -1;
}

bool Model::insideMarker(int pos, int *markerStart, int *bodyStart) const
{
    for (const Item &it : m_items)
        if (pos > it.ms && pos < it.rs) {
            if (markerStart) *markerStart = it.ms;
            if (bodyStart) *bodyStart = it.rs;
            return true;
        }
    return false;
}

void Model::withoutTracking(QTextDocument *doc, const std::function<void()> &fn)
{
    const bool was = doc->property("mtReviewReplay").toBool();
    doc->setProperty("mtReviewReplay", true);
    fn();
    doc->setProperty("mtReviewReplay", was);
}

void Model::editInternally(const std::function<void()> &fn)
{
    const bool was = m_doc->property("mtReviewInternal").toBool();
    m_doc->setProperty("mtReviewInternal", true);
    fn();
    m_doc->setProperty("mtReviewInternal", was);
}

void Model::onContentsChange(int pos, int removed, int added)
{
    if (m_doc->property("mtQuiet").toBool()) return;   // re-highlighting only
    const int docLength = m_doc->characterCount() - 1;
    if (pos < 0 || pos + removed > m_shadow.size() || pos + added > docLength) {
        resync();
        return;
    }
    const QString removedText = m_shadow.mid(pos, removed);
    const QString addedText = rangeText(m_doc, pos, pos + added);
    QString next = m_shadow;
    next.replace(pos, removed, addedText);
    if (next.size() != docLength) {   // the report did not add up: start again from the text
        resync();
        return;
    }
    if (removedText == addedText) return;   // formats only
    const QString old = m_shadow;
    const QList<Item> oldItems = m_items;
    m_shadow = next;
    // Text that brings markers back (redo, undo of an accept, pasting reviewed text) is
    // taken as it is. (An undo that takes a change away lands on the original text,
    // which the tracking below leaves alone anyway.)
    const bool markerText = addedText.contains("%From: ") || addedText.contains("%Comment: ");
    const bool internal = m_doc->property("mtReviewInternal").toBool() || m_doc->property("mtReviewReplay").toBool()
                          || markerText;
    if (internal || m_fixScheduled) {   // our own edits, undo/redo, or one edit too many before the fix
        reparse();
        return;
    }
    // Loading a whole new text (reload from disk)
    if (pos == 0 && removed >= old.size() && added >= docLength) {
        reparse();
        return;
    }
    const Fix fix = computeFix(old, oldItems, pos, removedText, addedText);
    reparse();
    if (!fix.needed) return;
    if (rangeText(m_doc, fix.start, fix.end) == fix.text) return;
    m_pending = fix;
    m_pendingExpect = m_shadow.mid(fix.start, fix.end - fix.start);
    m_fixScheduled = true;
    // The document can't be changed while it reports a change: right after.
    QTimer::singleShot(0, this, &Model::applyFix);
}

void Model::applyFix()
{
    if (!m_fixScheduled) return;
    m_fixScheduled = false;
    const Fix f = m_pending;
    if (f.end > m_doc->characterCount() - 1 || rangeText(m_doc, f.start, f.end) != m_pendingExpect) {
        resync();   // the text moved on
        return;
    }
    QList<QPlainTextEdit *> moved;
    m_editors.removeAll(nullptr);
    for (const auto &e : m_editors) {
        const int cp = e->textCursor().position();
        if (cp >= f.start && cp <= f.end) moved << e;
    }
    editInternally([&]() {
        QTextCursor c(m_doc);
        c.setPosition(f.start);
        c.setPosition(f.end, QTextCursor::KeepAnchor);
        c.joinPreviousEditBlock();   // one undo step with the edit itself
        c.insertText(f.text);
        c.endEditBlock();
    });
    if (f.caret >= 0)
        for (QPlainTextEdit *e : moved) {
            QTextCursor tc = e->textCursor();
            tc.setPosition(qBound(0, f.caret, m_doc->characterCount() - 1));
            e->setTextCursor(tc);
        }
}

Model::Fix Model::computeFix(const QString &old, const QList<Item> &items, int p, const QString &removed,
                             const QString &added) const
{
    if (!m_tracking) return maintained(old, items, p, removed, added);
    // Edits inside a LaTeX comment line or verbatim text are not tracked:
    // a marker there would break it.
    const int lineStart = int(old.lastIndexOf('\n', p - 1)) + 1;
    if (firstCommentChar(old.mid(lineStart, p - lineStart)) >= 0) return maintained(old, items, p, removed, added);
    const QTextBlock b = m_doc->findBlock(p).previous();
    if (b.isValid() && b.userState() >= 200 && b.userState() < 300) return maintained(old, items, p, removed, added);
    // Edits inside commented text keep the comment and are not tracked.
    const int e = p + int(removed.size());
    for (const Item &it : items)
        if (it.kind == Item::Comment && it.valid && p >= it.rs && e <= it.re && !(removed.isEmpty() && p == it.re))
            return maintained(old, items, p, removed, added);
    return tracked(old, items, p, removed, added);
}

// Track Changes: the edit, merged with the changes it touches, becomes one suggestion.
Model::Fix Model::tracked(const QString &old, const QList<Item> &items, int p, const QString &removed,
                          const QString &added) const
{
    const int e = p + int(removed.size());
    int u0 = p, u1 = e;
    // Whole words …
    while (u0 > 0 && isWord(old[u0 - 1])) --u0;
    while (u1 < old.size() && isWord(old[u1])) ++u1;
    // … and never between a backslash and its command name.
    if (backslashesBefore(old, u0) % 2 == 1) --u0;
    // The changes this edit touches are merged into it; comments it overlaps are dropped.
    QList<int> affected;
    for (bool grew = true; grew;) {
        grew = false;
        for (int i = 0; i < items.size(); ++i) {
            if (affected.contains(i)) continue;
            const Item &it = items[i];
            const bool touches = it.kind == Item::Change ? (u0 <= it.re && u1 >= it.ls) : (u0 < it.re && u1 > it.ls);
            if (!touches) continue;
            affected << i;
            u0 = qMin(u0, it.ls);
            u1 = qMax(u1, it.re);
            grew = true;
        }
    }
    std::sort(affected.begin(), affected.end(), [&](int a, int b) { return items[a].ls < items[b].ls; });

    // The original text of [u0, u1), and the proposed text before the edit (without markers).
    QString original, proposedBefore;
    QList<QPair<int, int>> markers;
    int cur = u0;
    for (int i : affected) {
        const Item &it = items[i];
        original += old.mid(cur, it.ls - cur);
        proposedBefore += old.mid(cur, it.ms - cur);
        if (it.kind == Item::Change && it.valid) original += it.from;
        else original += old.mid(it.ls, it.ms - it.ls) + old.mid(it.rs, it.re - it.rs);
        proposedBefore += old.mid(it.rs, it.re - it.rs);
        markers << qMakePair(it.ms, it.rs);
        cur = it.re;
    }
    original += old.mid(cur, u1 - cur);
    proposedBefore += old.mid(cur, u1 - cur);
    auto logical = [&](int x) {
        int l = x - u0;
        for (const auto &m : markers) {
            if (x >= m.second) l -= m.second - m.first;
            else if (x > m.first) l -= x - m.first;
        }
        return l;
    };
    const int lp = logical(p), le = logical(e);
    const QString proposed = proposedBefore.left(lp) + added + proposedBefore.mid(le);
    const int caretLogical = lp + int(added.size());

    Fix fix;
    fix.needed = true;
    fix.start = u0;
    if (original == proposed) {   // back to the original: plain text
        fix.end = u1 + int(added.size()) - int(removed.size());
        fix.text = proposed;
        fix.caret = u0 + caretLogical;
        return fix;
    }
    // The smallest change, in whole words.
    const int os = int(original.size()), ps = int(proposed.size());
    int pre = 0;
    while (pre < os && pre < ps && original[pre] == proposed[pre]) ++pre;
    int suf = 0;
    while (suf < os - pre && suf < ps - pre && original[os - 1 - suf] == proposed[ps - 1 - suf]) ++suf;
    while (pre > 0 && isWord(original[pre - 1])
           && ((pre < os && isWord(original[pre])) || (pre < ps && isWord(proposed[pre]))))
        --pre;
    if (backslashesBefore(original, pre) % 2 == 1) --pre;
    while (suf > 0 && isWord(original[os - suf])
           && ((os - suf - 1 >= pre && isWord(original[os - suf - 1])) || (ps - suf - 1 >= pre && isWord(proposed[ps - suf - 1]))))
        --suf;
    QString from = original.mid(pre, os - suf - pre);
    QString to = proposed.mid(pre, ps - suf - pre);
    // A deletion right before a line break takes the line break (no empty line after the marker).
    int extra = 0;
    while (to.mid(leadingSpace(to).size()).isEmpty()) {
        const QChar next = suf > 0 ? proposed[ps - suf] : (u1 + extra < old.size() ? old[u1 + extra] : QChar());
        if (next != '\n') break;
        from += '\n';
        to += '\n';
        if (suf > 0) --suf;
        else ++extra;
    }
    const QString change = changeText(from, to, author(), QDateTime::currentDateTime());
    fix.text = proposed.left(pre) + change + (suf > 0 ? proposed.right(suf) : QString());
    fix.end = u1 + extra + int(added.size()) - int(removed.size());
    // Where the cursor goes
    const int lead = int(leadingSpace(to).size());
    const int markerLength = int(change.size() - to.size());
    if (caretLogical <= pre) {
        fix.caret = u0 + caretLogical;
    } else if (caretLogical <= pre + to.size() - extra) {
        const int off = caretLogical - pre;
        fix.caret = u0 + pre + (off <= lead ? off : markerLength + off);
    } else {
        fix.caret = u0 + int(fix.text.size()) - (ps - caretLogical);
    }
    return fix;
}

// Edits applied directly: markers follow the text they describe.
Model::Fix Model::maintained(const QString &old, const QList<Item> &items, int p, const QString &removed,
                             const QString &added) const
{
    const int e = p + int(removed.size());
    QList<int> hit;
    for (int i = 0; i < items.size(); ++i) {
        const Item &it = items[i];
        const bool covered = !removed.isEmpty() && p <= it.ls && e >= it.re;
        if (covered) continue;   // removed with its text
        const bool overlaps = removed.isEmpty() ? (p > it.ls && p < it.re) || (p == it.rs && it.rs < it.re)
                                                : (p < it.re && e > it.ls);
        if (overlaps) hit << i;
    }
    if (hit.isEmpty()) return {};

    if (hit.size() == 1) {
        const Item &it = items[hit.first()];
        const bool inSpace = it.ls < it.ms && p >= it.ls && e <= it.ms && !(removed.isEmpty() && p == it.ls);
        const bool inBody = it.valid && p >= it.rs && e <= it.re && !(removed.isEmpty() && p == it.re);
        if (inSpace || inBody) {
            const int off = inSpace ? p - it.ls : (it.ms - it.ls) + (p - it.rs);
            QString text = it.to;
            text.replace(off, removed.size(), added);
            QString from = it.from;
            int extra = 0;
            Fix fix;
            fix.needed = true;
            fix.start = it.ls;
            QString replacement;
            if (it.kind == Item::Change) {
                if (text == from) {
                    replacement = text;
                } else {
                    while (text.mid(leadingSpace(text).size()).isEmpty() && it.re + extra < old.size()
                           && old[it.re + extra] == '\n') {
                        from += '\n';
                        text += '\n';
                        ++extra;
                    }
                    replacement = changeText(from, text, it.author, it.time);
                }
            } else {
                replacement = text.trimmed().isEmpty() ? text : commentText(it.note, text, it.author, it.time);
            }
            fix.text = replacement;
            fix.end = it.re + extra + int(added.size()) - int(removed.size());
            const int lc = off + int(added.size());
            const int lead = int(leadingSpace(text).size());
            const bool plain = replacement == text;
            const int markerLength = int(replacement.size() - text.size());
            fix.caret = it.ls + (plain || lc <= lead ? lc : markerLength + lc);
            return fix;
        }
    }
    // The edit crosses a marker: the items it touches become plain text.
    int u0 = p, u1 = e;
    QList<QPair<int, int>> markers;
    for (int i : hit) {
        u0 = qMin(u0, items[i].ms);
        u1 = qMax(u1, items[i].rs);
        markers << qMakePair(items[i].ms, items[i].rs);
    }
    auto keep = [&](int a, int b) {
        QString s;
        for (int x = a; x < b; ++x) {
            bool inMarker = false;
            for (const auto &m : markers) inMarker = inMarker || (x >= m.first && x < m.second);
            if (!inMarker) s += old[x];
        }
        return s;
    };
    const QString before = keep(u0, p);
    Fix fix;
    fix.needed = true;
    fix.start = u0;
    fix.end = u1 + int(added.size()) - int(removed.size());
    fix.text = before + added + keep(e, u1);
    fix.caret = u0 + int(before.size() + added.size());
    return fix;
}

void Model::accept(int index)
{
    if (index < 0 || index >= m_items.size()) return;
    const Item it = m_items[index];
    editInternally([&]() {
        QTextCursor c(m_doc);
        c.beginEditBlock();
        c.setPosition(it.ms);
        c.setPosition(it.rs, QTextCursor::KeepAnchor);   // the marker and its line break
        c.removeSelectedText();
        c.endEditBlock();
    });
}

void Model::reject(int index)
{
    if (index < 0 || index >= m_items.size()) return;
    const Item it = m_items[index];
    if (it.kind != Item::Change || !it.valid) {
        accept(index);   // comments and broken markers: the marker goes
        return;
    }
    editInternally([&]() {
        QTextCursor c(m_doc);
        c.beginEditBlock();
        c.setPosition(it.ls);
        c.setPosition(it.re, QTextCursor::KeepAnchor);
        c.insertText(it.from);
        c.endEditBlock();
    });
}

void Model::acceptAll()
{
    const QList<Item> items = m_items;
    if (items.isEmpty()) return;
    editInternally([&]() {
        QTextCursor c(m_doc);
        c.beginEditBlock();
        for (int i = int(items.size()) - 1; i >= 0; --i) {
            if (items[i].kind != Item::Change) continue;
            c.setPosition(items[i].ms);
            c.setPosition(items[i].rs, QTextCursor::KeepAnchor);
            c.removeSelectedText();
        }
        c.endEditBlock();
    });
}

void Model::rejectAll()
{
    const QList<Item> items = m_items;
    if (items.isEmpty()) return;
    editInternally([&]() {
        QTextCursor c(m_doc);
        c.beginEditBlock();
        for (int i = int(items.size()) - 1; i >= 0; --i) {
            const Item &it = items[i];
            if (it.kind != Item::Change) continue;
            if (it.valid) {
                c.setPosition(it.ls);
                c.setPosition(it.re, QTextCursor::KeepAnchor);
                c.insertText(it.from);
            } else {
                c.setPosition(it.ms);
                c.setPosition(it.rs, QTextCursor::KeepAnchor);
                c.removeSelectedText();
            }
        }
        c.endEditBlock();
    });
}

bool Model::addComment(int start, int end, const QString &note, QString *why)
{
    const QString &t = m_shadow;
    if (start > end) std::swap(start, end);
    while (start < end && isSpace(t[start])) ++start;
    while (end > start && isSpace(t[end - 1])) --end;
    // not between a backslash and its command name
    if (backslashesBefore(t, start) % 2 == 1) --start;
    auto fail = [why](const QString &w) {
        if (why) *why = w;
        return false;
    };
    if (end <= start) return fail(tr("Select the text to comment on."));
    for (const Item &it : m_items)
        if (start < it.re && end > it.ls)
            return fail(tr("The selection overlaps a suggested change or another comment. Accept or reject it first."));
    const int lineStart = int(t.lastIndexOf('\n', start - 1)) + 1;
    if (firstCommentChar(t.mid(lineStart, start - lineStart)) >= 0)
        return fail(tr("A comment can't go inside a LaTeX comment."));
    const QTextBlock b = m_doc->findBlock(start).previous();
    if (b.isValid() && b.userState() >= 200 && b.userState() < 300)
        return fail(tr("A comment can't go inside verbatim text."));
    const QString on = t.mid(start, end - start);
    editInternally([&]() {
        QTextCursor c(m_doc);
        c.beginEditBlock();
        c.setPosition(start);
        c.setPosition(end, QTextCursor::KeepAnchor);
        c.insertText(commentText(note, on, author(), QDateTime::currentDateTime()));
        c.endEditBlock();
    });
    return true;
}

} // namespace Review
