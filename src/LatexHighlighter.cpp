/**
 * @file LatexHighlighter.cpp
 * @brief Implementation of the syntax highlighter and the inline checks.
 */

#include "LatexHighlighter.h"

#include "DocumentManager.h"
#include "InlineChecks.h"
#include "LatexCommands.h"
#include "Preferences.h"
#include "Project.h"
#include "Review.h"
#include "Spelling.h"

#include <QFileInfo>
#include <QPointer>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextDocument>
#include <algorithm>
#include <functional>

namespace {

// Block states (previousBlockState() < 0 means "normal text").
enum : int {
    Normal = 0,
    DisplayBracket = 1,   ///< \\[ … \\]
    DisplayDollar = 2,    ///< \$\$ … \$\$
    MathEnvBase = 100,    ///< + index in mathEnvs()
    VerbatimBase = 200,   ///< + index in verbatimEnvs()
    PictureBase = 300,    ///< + index in pictureEnvs()
};

/** @brief Environments that hold display math. */
const QStringList &mathEnvs()
{
    static const QStringList l = {"equation", "equation*", "align", "align*", "alignat", "alignat*", "gather",
                                  "gather*", "multline", "multline*", "flalign", "flalign*", "eqnarray",
                                  "eqnarray*", "displaymath", "math", "dmath", "dmath*"};
    return l;
}
/** @brief Environments whose content is not LaTeX. */
const QStringList &verbatimEnvs()
{
    static const QStringList l = {"verbatim", "verbatim*", "Verbatim", "lstlisting", "minted", "comment", "alltt"};
    return l;
}
/** @brief Environments that hold drawing commands. */
const QStringList &pictureEnvs()
{
    static const QStringList l = {"picture", "tikzpicture", "pspicture", "pgfpicture", "axis"};
    return l;
}

/** @brief Every highlighter of the application. */
QList<QPointer<LatexHighlighter>> &registry()
{
    static QList<QPointer<LatexHighlighter>> r;
    return r;
}

/**
 * @brief True when text[i] is preceded by an odd number of backslashes (so it is escaped).
 *
 * @param text Text.
 * @param i Index of the character.
 */
bool escaped(const QString &text, int i)
{
    int n = 0;
    while (i - 1 - n >= 0 && text[i - 1 - n] == '\\') ++n;
    return n % 2 == 1;
}

/**
 * @brief Unescaped occurrence of `what` at or after `from`, or -1.
 *
 * @param text Text to search.
 * @param what Text to find.
 * @param from Index to start from.
 */
int findUnescaped(const QString &text, const QString &what, int from)
{
    for (int i = text.indexOf(what, from); i >= 0; i = text.indexOf(what, i + 1))
        if (!escaped(text, i)) return i;
    return -1;
}

/**
 * @brief Index of the first comment sign in a range, or -1.
 *
 * @param text Text to search.
 * @param from Index to start from.
 * @param to Index to stop before.
 */
int findComment(const QString &text, int from, int to)
{
    const int c = findUnescaped(text, "%", from);
    return (c >= 0 && c < to) ? c : -1;
}

} // namespace

LatexHighlighter::LatexHighlighter(QTextDocument *doc) : QSyntaxHighlighter(doc)
{
    registry().append(this);
    // Syntax marks come from a whole-document pass after each pause in typing.
    connect(SyntaxCheck::of(doc), &SyntaxCheck::blocksChanged, this, [this](const QSet<int> &numbers) {
        QList<QTextBlock> blocks;
        for (int n : numbers) blocks << document()->findBlockByNumber(n);
        rehighlightQuietly(blocks);
    });
    // Package lookups finish in the background.
    connect(PackageCheck::instance(), &PackageCheck::updated, this, [this]() {
        if (!m_checkPackages) return;
        QList<QTextBlock> blocks;
        for (QTextBlock b = document()->begin(); b.isValid(); b = b.next())
            if (b.text().contains("usepackage") || b.text().contains("RequirePackage")) blocks << b;
        rehighlightQuietly(blocks);
    });
    // Suggested changes and comments (Review)
    connect(Review::Model::of(doc), &Review::Model::changed, this, &LatexHighlighter::reviewChanged);
    reloadFormats();
    connect(Preferences::instance(), &Preferences::changed, this, &LatexHighlighter::reloadFormats);
}

// Which lines carry review marks, and how, relative to the line: re-highlight
// only the lines where that changed.
void LatexHighlighter::reviewChanged()
{
    auto *model = Review::Model::find(document());
    if (!model) return;
    QHash<int, QString> now;
    const auto &items = model->items();
    for (int i = 0; i < items.size(); ++i) {
        const Review::Item &it = items[i];
        QTextBlock b = document()->findBlock(it.ls);
        const QTextBlock last = document()->findBlock(qMax(it.ls, it.re - 1));
        for (; b.isValid(); b = b.next()) {
            const int p = b.position();
            now[b.blockNumber()] += QString("%1:%2:%3:%4:%5:%6:%7;").arg(i).arg(it.ls - p).arg(it.ms - p).arg(it.rs - p)
                                        .arg(it.re - p).arg(it.valid).arg(it.author);
            if (b == last) break;
        }
    }
    QList<QTextBlock> blocks;
    for (auto it = now.cbegin(); it != now.cend(); ++it)
        if (m_reviewBlocks.value(it.key()) != *it) blocks << document()->findBlockByNumber(it.key());
    for (auto it = m_reviewBlocks.cbegin(); it != m_reviewBlocks.cend(); ++it)
        if (!now.contains(it.key())) blocks << document()->findBlockByNumber(it.key());
    m_reviewBlocks = now;
    rehighlightQuietly(blocks);
}

LatexHighlighter *LatexHighlighter::of(QTextDocument *doc)
{
    return doc ? doc->findChild<LatexHighlighter *>(QString(), Qt::FindDirectChildrenOnly) : nullptr;
}

void LatexHighlighter::rehighlightQuietly(const QList<QTextBlock> &blocks)
{
    QTextDocument *d = document();
    if (!d || blocks.isEmpty()) return;
    const bool was = d->property("mtQuiet").toBool();
    d->setProperty("mtQuiet", true);
    for (const QTextBlock &b : blocks)
        if (b.isValid()) rehighlightBlock(b);
    d->setProperty("mtQuiet", was);
}

void LatexHighlighter::rehighlightAllQuietly()
{
    QTextDocument *d = document();
    if (!d) return;
    const bool was = d->property("mtQuiet").toBool();
    d->setProperty("mtQuiet", true);
    rehighlight();
    d->setProperty("mtQuiet", was);
}

void LatexHighlighter::rehighlightWord(const QString &word)
{
    auto &r = registry();
    r.removeAll(nullptr);
    for (const auto &h : r) {
        QList<QTextBlock> blocks;
        for (QTextBlock b = h->document()->begin(); b.isValid(); b = b.next())
            if (b.text().contains(word)) blocks << b;
        h->rehighlightQuietly(blocks);
    }
}

void LatexHighlighter::refreshProjectChecks(Project *project)
{
    if (!project) return;
    // Only re-highlight when the set of labels or bibliography keys changed.
    static QHash<Project *, size_t> signatures;
    const ProjectData &d = project->data();
    QStringList parts;
    for (auto it = d.labels.cbegin(); it != d.labels.cend(); ++it) parts << (it.key() + (it->size() > 1 ? "*" : ""));
    parts << "|";
    for (auto it = d.bibKeys.cbegin(); it != d.bibKeys.cend(); ++it) parts << it.key();
    parts << (d.bibFiles.isEmpty() ? "nobib" : "bib");
    std::sort(parts.begin(), parts.end());
    const size_t sig = qHash(parts.join(','));
    auto found = signatures.find(project);
    if (found != signatures.end() && *found == sig) return;
    if (found == signatures.end())
        QObject::connect(project, &QObject::destroyed, [project]() { signatures.remove(project); });
    signatures.insert(project, sig);

    auto &r = registry();
    r.removeAll(nullptr);
    auto *docs = DocumentManager::instance();
    static const QRegularExpression refLike(R"(\\[A-Za-z]*(?:ref|cite|Cite|label))");
    for (const auto &h : r) {
        const QString path = docs->pathOf(h->document());
        if (!project->containsFile(path) && path != project->masterFile()) continue;
        QList<QTextBlock> blocks;
        for (QTextBlock b = h->document()->begin(); b.isValid(); b = b.next())
            if (b.text().contains(refLike)) blocks << b;
        h->rehighlightQuietly(blocks);
    }
}

void LatexHighlighter::setRevealedBlock(int blockNumber)
{
    if (blockNumber == m_revealed) return;
    const int old = m_revealed;
    m_revealed = blockNumber;
    if (!m_conceal) return;
    rehighlightQuietly({document()->findBlockByNumber(old), document()->findBlockByNumber(blockNumber)});
}

void LatexHighlighter::reloadAll()
{
    auto &r = registry();
    r.removeAll(nullptr);
    for (const auto &h : r) h->reloadFormats();
}

void LatexHighlighter::reloadFormats()
{
    const QString pal = Prefs::effectivePalette();
    const bool customFont = !Prefs::text(Prefs::SyntaxFont).isEmpty() || Prefs::number(Prefs::SyntaxFontSize) > 0;
    const QFont font = Prefs::syntaxFont();
    m_formats.clear();
    for (const auto &r : Prefs::syntaxRoles()) {
        QTextCharFormat f;
        if (customFont) f.setFont(font, QTextCharFormat::FontPropertiesSpecifiedOnly);
        if (QString(r.id) != "background") f.setForeground(Prefs::syntaxColor(pal, r.id));
        f.setFontWeight(Prefs::syntaxBold(pal, r.id) ? QFont::Bold : QFont::Normal);
        f.setFontItalic(Prefs::syntaxItalic(pal, r.id));
        m_formats.insert(r.id, f);
    }
    m_charAnalysis = Prefs::flag(Prefs::CharAnalysis);
    Spelling::reload();
    m_spelling = Prefs::flag(Prefs::CheckSpelling) && Spelling::available();
    m_checkRefs = Prefs::flag(Prefs::CheckRefs);
    m_checkCites = Prefs::flag(Prefs::CheckCitations);
    m_checkPackages = Prefs::flag(Prefs::CheckPackages);
    m_conceal = Prefs::flag(Prefs::AutoReplace);
    SyntaxCheck::of(document())->recompute();
    rehighlightAllQuietly();
}

// Text outside math, verbatim and pictures.
void LatexHighlighter::normalSpan(const QString &text, int start, int end)
{
    if (end <= start) return;
    const QString part = text.mid(start, end - start);
    struct Rule { QRegularExpression re; const char *role; int group; };
    static const QList<Rule> rules = {
        {QRegularExpression(R"(\\[A-Za-z@]+\*?)"), "keyword", 0},
        {QRegularExpression(R"(\\[%$&#_{}~^ ,;:!])"), "escape", 0},
        {QRegularExpression(R"(\\(?:part|chapter|section|subsection|subsubsection|paragraph|subparagraph)\*?(?:\[[^\]]*\])?\{[^}]*\})"),
         "sectioning", 0},
        {QRegularExpression(R"(\\(?:begin|end)\{([^}]*)\})"), "environment", 1},
        {QRegularExpression(
             R"(\\(?:label|ref|eqref|pageref|autoref|cref|Cref|nameref|cite\w*|parencite|textcite|autocite|footcite|nocite)(?:\[[^\]]*\]){0,2}\{([^}]*)\})"),
         "reference", 1},
        {QRegularExpression(R"(\\\\(?:\[[^\]]*\])?|&)"), "alignment", 0},
    };
    for (const Rule &r : rules) {
        auto it = r.re.globalMatch(part);
        while (it.hasNext()) {
            const auto m = it.next();
            if (r.role == QLatin1String("alignment") && m.captured() == "&" && escaped(part, int(m.capturedStart())))
                continue;
            setFormat(start + int(m.capturedStart(r.group)), int(m.capturedLength(r.group)), fmt(r.role));
        }
    }
    checkText(text, start, end);
    if (m_conceal && currentBlock().blockNumber() != m_revealed) {
        static const QRegularExpression cmd(R"(\\[A-Za-z]+)");
        const QColor color = fmt("keyword").foreground().color();
        for (auto it = cmd.globalMatch(part); it.hasNext();) {
            const auto m = it.next();
            const QString glyph = LatexCommands::concealMap().value(m.captured());
            if (!glyph.isEmpty() && !escaped(part, int(m.capturedStart())))
                conceal(start + int(m.capturedStart()), int(m.capturedLength()), glyph, color);
        }
    }
}

// Inside math: text, commands, alignment characters; comments are handled by the caller.
void LatexHighlighter::mathSpan(const QString &text, int start, int end)
{
    if (end <= start) return;
    setFormat(start, end - start, fmt("mathText"));
    static const QRegularExpression cmd(R"(\\[A-Za-z@]+\*?|\\[^A-Za-z\s\\])");
    static const QRegularExpression align(R"(\\\\(?:\[[^\]]*\])?|(?<!\\)&)");
    const QString part = text.mid(start, end - start);
    for (auto it = cmd.globalMatch(part); it.hasNext();) {
        const auto m = it.next();
        setFormat(start + int(m.capturedStart()), int(m.capturedLength()), fmt("mathKeyword"));
    }
    for (auto it = align.globalMatch(part); it.hasNext();) {
        const auto m = it.next();
        setFormat(start + int(m.capturedStart()), int(m.capturedLength()), fmt("alignment"));
    }
    if (m_conceal && currentBlock().blockNumber() != m_revealed) {
        const QColor color = fmt("mathKeyword").foreground().color();
        for (auto it = cmd.globalMatch(part); it.hasNext();) {
            const auto m = it.next();
            const QString glyph = LatexCommands::concealMap().value(m.captured());
            if (!glyph.isEmpty()) conceal(start + int(m.capturedStart()), int(m.capturedLength()), glyph, color);
        }
    }
}

void LatexHighlighter::pictureSpan(const QString &text, int start, int end)
{
    if (end <= start) return;
    setFormat(start, end - start, fmt("picture"));
    static const QRegularExpression cmd(R"(\\[A-Za-z@]+\*?)");
    const QString part = text.mid(start, end - start);
    for (auto it = cmd.globalMatch(part); it.hasNext();) {
        const auto m = it.next();
        setFormat(start + int(m.capturedStart()), int(m.capturedLength()), fmt("pictureKeyword"));
    }
}

void LatexHighlighter::highlightBlock(const QString &text)
{
    int state = qMax(0, previousBlockState());
    int pos = 0;
    {
        const QString path = DocumentManager::instance()->pathOf(document());
        m_project = (m_checkRefs || m_checkCites) && !path.isEmpty() ? Project::forFile(path) : nullptr;
        m_dir = QFileInfo(path).absolutePath();
    }
    const int len = int(text.size());
    static const QRegularExpression beginEnv(R"(\\begin\{([^}]+)\})");
    static const QRegularExpression verb(R"(\\verb\*?(.))");

    // "\begin{name}" or "\end{name}": keyword + environment name
    auto envCommand = [this](int at, int length, int nameStart, int nameLength) {
        setFormat(at, length, fmt("keyword"));
        setFormat(nameStart, nameLength, fmt("environment"));
    };

    while (pos < len) {
        if (state == DisplayBracket || state == DisplayDollar) {
            const QString closer = state == DisplayBracket ? "\\]" : "$$";
            int close = findUnescaped(text, closer, pos);
            const int comment = findComment(text, pos, close < 0 ? len : close);
            if (comment >= 0) close = -1;   // a comment hides the closer on this line
            const int stop = comment >= 0 ? comment : (close < 0 ? len : close);
            mathSpan(text, pos, stop);
            if (comment >= 0) {
                setFormat(comment, len - comment, fmt("comment"));
                pos = len;
                break;
            }
            if (close < 0) { pos = len; break; }
            setFormat(close, 2, fmt("mathDelimiter"));
            pos = close + 2;
            state = Normal;
            continue;
        }
        if (state >= MathEnvBase && state < PictureBase + 100) {
            const bool math = state < VerbatimBase;
            const bool verbatim = state >= VerbatimBase && state < PictureBase;
            const QString name = math ? mathEnvs().value(state - MathEnvBase)
                                      : verbatim ? verbatimEnvs().value(state - VerbatimBase)
                                                 : pictureEnvs().value(state - PictureBase);
            const QString closer = "\\end{" + name + "}";
            int close = text.indexOf(closer, pos);
            int comment = verbatim ? -1 : findComment(text, pos, close < 0 ? len : close);
            if (comment >= 0) close = -1;
            const int stop = comment >= 0 ? comment : (close < 0 ? len : close);
            if (math) mathSpan(text, pos, stop);
            else if (verbatim) setFormat(pos, stop - pos, fmt("verbatim"));
            else pictureSpan(text, pos, stop);
            if (comment >= 0) {
                setFormat(comment, len - comment, fmt("comment"));
                pos = len;
                break;
            }
            if (close < 0) { pos = len; break; }
            envCommand(close, int(closer.size()), close + 5, int(name.size()));
            pos = close + int(closer.size());
            state = Normal;
            continue;
        }

        // Normal text: find the next thing that changes the state.
        int next = len;
        enum { None, Comment, Bracket, Dollar2, Dollar, Paren, Begin, Verb } kind = None;
        auto consider = [&](int at, decltype(kind) k) {
            if (at >= 0 && at < next) { next = at; kind = k; }
        };
        consider(findUnescaped(text, "%", pos), Comment);
        consider(findUnescaped(text, "\\[", pos), Bracket);
        const int dollar = findUnescaped(text, "$", pos);
        if (dollar >= 0) consider(dollar, text.mid(dollar, 2) == "$$" ? Dollar2 : Dollar);
        consider(findUnescaped(text, "\\(", pos), Paren);
        QRegularExpressionMatch bm = beginEnv.match(text, pos);
        while (bm.hasMatch() && !mathEnvs().contains(bm.captured(1)) && !verbatimEnvs().contains(bm.captured(1))
               && !pictureEnvs().contains(bm.captured(1)))
            bm = beginEnv.match(text, bm.capturedEnd());
        if (bm.hasMatch() && !escaped(text, int(bm.capturedStart()))) consider(int(bm.capturedStart()), Begin);
        QRegularExpressionMatch vm = verb.match(text, pos);
        if (vm.hasMatch()) consider(int(vm.capturedStart()), Verb);

        // A "\[" that is really "\\[2pt]" (line break with spacing) is escaped; findUnescaped skips it.
        normalSpan(text, pos, next);
        if (kind == None) break;

        switch (kind) {
        case Comment:
            setFormat(next, len - next, fmt("comment"));
            pos = len;
            break;
        case Bracket:
            setFormat(next, 2, fmt("mathDelimiter"));
            pos = next + 2;
            state = DisplayBracket;
            break;
        case Dollar2:
            setFormat(next, 2, fmt("mathDelimiter"));
            pos = next + 2;
            state = DisplayDollar;
            break;
        case Dollar:
        case Paren: {
            // inline math stays on one line
            const int open = kind == Dollar ? 1 : 2;
            const int close = findUnescaped(text, kind == Dollar ? "$" : "\\)", next + open);
            if (close < 0) {   // unmatched: show the delimiter and carry on
                setFormat(next, open, fmt("mathDelimiter"));
                pos = next + open;
                break;
            }
            const int cl = kind == Dollar ? 1 : 2;
            setFormat(next, open, fmt("mathDelimiter"));
            mathSpan(text, next + open, close);
            setFormat(close, cl, fmt("mathDelimiter"));
            pos = close + cl;
            break;
        }
        case Begin: {
            const QString name = bm.captured(1);
            envCommand(next, int(bm.capturedLength()), int(bm.capturedStart(1)), int(bm.capturedLength(1)));
            pos = int(bm.capturedEnd());
            if (int i = int(mathEnvs().indexOf(name)); i >= 0) state = MathEnvBase + i;
            else if (int j = int(verbatimEnvs().indexOf(name)); j >= 0) state = VerbatimBase + j;
            else state = PictureBase + int(pictureEnvs().indexOf(name));
            break;
        }
        case Verb: {
            const QChar delim = vm.captured(1).at(0);
            const int close = text.indexOf(delim, int(vm.capturedEnd()));
            setFormat(next, int(vm.capturedLength()) - 1, fmt("keyword"));
            const int stop = close < 0 ? len : close + 1;
            setFormat(int(vm.capturedEnd()) - 1, stop - int(vm.capturedEnd()) + 1, fmt("verbatim"));
            pos = stop;
            break;
        }
        case None:
            break;
        }
    }
    setCurrentBlockState(state);
    if (m_charAnalysis) markCharacters(text);
    for (const SyntaxCheck::Mark &m : SyntaxCheck::of(document())->marksIn(currentBlock()))
        mark(m.start, m.length, QColor("#d9443a"), m.message);
    reviewFormats();
}

// Review: the marker is hidden (CodeEditor paints the bubble's connector), the
// new text is shown in the author's color, commented text on a tinted background.
void LatexHighlighter::reviewFormats()
{
    auto *model = Review::Model::find(document());
    if (!model || model->items().isEmpty()) return;
    const QTextBlock block = currentBlock();
    const int from = block.position();
    const int to = from + block.length() - 1;   // without the line break
    const auto &items = model->items();
    for (int i = 0; i < items.size(); ++i) {
        const Review::Item &it = items[i];
        if (it.re < from || it.ls > to) continue;
        const QColor color = Review::color(it.author);
        auto apply = [&](int a, int b, const std::function<void(QTextCharFormat &)> &change) {
            a = qMax(a, from);
            b = qMin(b, to);
            for (int k = a; k < b; ++k) {
                QTextCharFormat f = format(k - from);
                change(f);
                f.setProperty(ReviewItem, i + 1);
                setFormat(k - from, 1, f);
            }
        };
        // the marker line
        if (it.ms >= from && it.ms <= to) {
            if (it.valid) {
                apply(it.ms, to, [](QTextCharFormat &f) {
                    f.setForeground(Qt::transparent);
                    f.setFontPointSize(1);
                    f.setFontLetterSpacingType(QFont::PercentageSpacing);
                    f.setFontLetterSpacing(1);
                    f.setProperty(ReviewMarker, true);
                });
            } else {
                const QString msg = tr("This review marker no longer matches the text after it. "
                                       "Use the review pane to remove it.");
                apply(it.ms, to, [msg](QTextCharFormat &f) {
                    f.setUnderlineStyle(QTextCharFormat::WaveUnderline);
                    f.setUnderlineColor(QColor("#d9443a"));
                    f.setProperty(CheckMessage, msg);
                });
            }
        }
        if (!it.valid) continue;
        QColor tint = color;
        tint.setAlpha(it.kind == Review::Item::Comment ? 45 : 28);
        auto text = [&](QTextCharFormat &f) {
            if (it.kind == Review::Item::Change) {
                f.setForeground(color);
                f.setUnderlineStyle(QTextCharFormat::SingleUnderline);
                f.setUnderlineColor(color);
            } else {
                f.setUnderlineStyle(QTextCharFormat::DotLine);
                f.setUnderlineColor(color);
            }
            f.setBackground(tint);
        };
        apply(it.ls, it.ms, text);   // whitespace of the new text, before the marker
        apply(it.rs, it.re, text);
    }
}

// Underline with a message (the editor shows it as a tooltip).
void LatexHighlighter::mark(int start, int length, const QColor &color, const QString &message, bool spelling)
{
    for (int i = start; i < start + length; ++i) {
        QTextCharFormat f = format(i);
        f.setUnderlineStyle(spelling ? QTextCharFormat::SpellCheckUnderline : QTextCharFormat::WaveUnderline);
        f.setUnderlineColor(color);
        if (spelling) f.setProperty(SpellingError, true);
        else f.setProperty(CheckMessage, message);
        setFormat(i, 1, f);
    }
}

// The command stays in the text; CodeEditor paints the symbol over its first
// character and the rest is made (almost) zero-width and invisible.
void LatexHighlighter::conceal(int at, int length, const QString &glyph, const QColor &color)
{
    QTextCharFormat first = format(at);
    first.setForeground(Qt::transparent);
    first.setProperty(ConcealGlyph, glyph);
    first.setProperty(ConcealColor, color);
    setFormat(at, 1, first);
    if (length <= 1) return;
    QTextCharFormat rest = format(at + 1);
    rest.setForeground(Qt::transparent);
    rest.setFontPointSize(1);
    rest.setFontLetterSpacingType(QFont::PercentageSpacing);
    rest.setFontLetterSpacing(1);
    setFormat(at + 1, length - 1, rest);
}

// Plain text between commands: spelling, \ref/\cite keys, \usepackage names.
void LatexHighlighter::checkText(const QString &text, int start, int end)
{
    const bool keys = (m_checkRefs || m_checkCites) && m_project;
    if (!m_spelling && !keys && !m_checkPackages) return;
    const QString part = text.mid(start, end - start);
    if (part.isEmpty()) return;

    // Arguments of commands, commands themselves and escapes are not words.
    QVector<bool> skip(part.size(), false);
    static const QRegularExpression command(R"(\\([A-Za-z@]+)\*?|\\.)");
    for (auto it = command.globalMatch(part); it.hasNext();) {
        const auto m = it.next();
        int p = int(m.capturedEnd());
        for (int k = int(m.capturedStart()); k < p; ++k) skip[k] = true;
        if (m.captured(1).isEmpty() || !LatexCommands::hasNonTextArguments(m.captured(1))) continue;
        // skip the following {…}, […] and <…> groups
        while (true) {
            int q = p;
            while (q < part.size() && part[q] == ' ') ++q;
            if (q >= part.size()) break;
            const QChar open = part[q];
            const QChar close = open == '{' ? '}' : open == '[' ? ']' : open == '<' ? '>' : QChar();
            if (close.isNull()) break;
            int depth = 0, k = q;
            for (; k < part.size(); ++k) {
                if (part[k] == open) ++depth;
                else if (part[k] == close && --depth == 0) break;
            }
            for (int j = q; j <= qMin(k, int(part.size()) - 1); ++j) skip[j] = true;
            p = k + 1;
        }
    }

    if (keys || m_checkPackages) {
        static const QRegularExpression keyed(R"(\\([A-Za-z]+)\*?((?:\[[^\]]*\]){0,2})\{([^}]*)\})");
        const ProjectData *d = m_project ? &m_project->data() : nullptr;
        const bool haveBib = d && (!d->bibFiles.isEmpty() || !d->bibKeys.isEmpty());
        for (auto it = keyed.globalMatch(part); it.hasNext();) {
            const auto m = it.next();
            const QString name = m.captured(1);
            const bool ref = m_checkRefs && d && LatexCommands::isReferenceCommand(name);
            const bool label = m_checkRefs && d && name == "label";
            const bool cite = m_checkCites && haveBib && LatexCommands::isCitationCommand(name);
            const bool package = m_checkPackages && (name == "usepackage" || name == "RequirePackage");
            if (!ref && !label && !cite && !package) continue;
            const QString arg = m.captured(3);
            int offset = int(m.capturedStart(3));
            for (const QString &rawKey : arg.split(',')) {
                const QString key = rawKey.trimmed();
                const int at = start + offset + int(rawKey.indexOf(key));
                offset += int(rawKey.size()) + 1;
                if (key.isEmpty() || key.contains('#') || key.contains('\\')) continue;
                if (ref && !d->labels.contains(key))
                    mark(at, int(key.size()), QColor("#e08a00"), tr("Undefined reference: %1").arg(key));
                else if (label && d->labels.value(key).size() > 1)
                    mark(at, int(key.size()), QColor("#d9443a"), tr("Duplicate label: %1").arg(key));
                else if (cite && key != "*" && !d->bibKeys.contains(key))
                    mark(at, int(key.size()), QColor("#e08a00"), tr("Citation not in the bibliography: %1").arg(key));
                else if (package && PackageCheck::instance()->status(key, m_dir) == PackageCheck::Missing)
                    mark(at, int(key.size()), QColor("#d9443a"),
                         tr("Package not installed: %1 (kpsewhich cannot find %1.sty)").arg(key));
            }
        }
    }

    if (!m_spelling) return;
    static const QRegularExpression word(R"([\p{L}\p{M}]+(?:['\x{2019}][\p{L}\p{M}]+)*)");
    for (auto it = word.globalMatch(part); it.hasNext();) {
        const auto m = it.next();
        const int s = int(m.capturedStart()), e = int(m.capturedEnd());
        const QString w = m.captured();
        if (w.size() < 2) continue;
        bool masked = false;
        for (int k = s; k < e && !masked; ++k) masked = skip[k];
        if (masked) continue;
        const QChar before = s > 0 ? part[s - 1] : QChar();
        const QChar after = e < part.size() ? part[e] : QChar();
        auto glued = [](QChar c) { return c.isDigit() || c == '_' || c == '@' || c == '\\'; };
        if (glued(before) || glued(after)) continue;
        // Acronyms and names with inner capitals (QCD, pT, McLerran) are not checked.
        bool inner = false;
        for (int k = 1; k < w.size() && !inner; ++k) inner = w[k].isUpper();
        if (inner) continue;
        if (!Spelling::isCorrect(w)) mark(start + s, int(w.size()), QColor("#d9443a"), QString(), true);
    }
}

// Invisible and look-alike characters that often break a LaTeX run or a search.
void LatexHighlighter::markCharacters(const QString &text)
{
    for (int i = 0; i < text.size(); ++i) {
        const char16_t c = text[i].unicode();
        const bool odd = c == 0x00A0 || c == 0x00AD || (c >= 0x2000 && c <= 0x200F) || c == 0x2028 || c == 0x2029
                         || c == 0x202F || c == 0x205F || c == 0x2060 || c == 0xFEFF || c == 0x3000
                         || (c < 0x20 && c != '\t');
        if (!odd) continue;
        QTextCharFormat f = format(i);
        f.setUnderlineStyle(QTextCharFormat::WaveUnderline);
        f.setUnderlineColor(QColor("#d9443a"));
        f.setBackground(QColor(217, 68, 58, 50));
        f.setToolTip(QString("U+%1").arg(int(c), 4, 16, QChar('0')).toUpper());
        setFormat(i, 1, f);
    }
}
