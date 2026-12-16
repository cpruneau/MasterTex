#include "LatexHighlighter.h"

#include "Preferences.h"

#include <QPointer>
#include <QRegularExpression>
#include <QTextDocument>

namespace {

// Block states (previousBlockState() < 0 means "normal text").
enum : int {
    Normal = 0,
    DisplayBracket = 1,   // \[ … \]
    DisplayDollar = 2,    // $$ … $$
    MathEnvBase = 100,    // + index in mathEnvs()
    VerbatimBase = 200,   // + index in verbatimEnvs()
    PictureBase = 300,    // + index in pictureEnvs()
};

const QStringList &mathEnvs()
{
    static const QStringList l = {"equation", "equation*", "align", "align*", "alignat", "alignat*", "gather",
                                  "gather*", "multline", "multline*", "flalign", "flalign*", "eqnarray",
                                  "eqnarray*", "displaymath", "math", "dmath", "dmath*"};
    return l;
}
const QStringList &verbatimEnvs()
{
    static const QStringList l = {"verbatim", "verbatim*", "Verbatim", "lstlisting", "minted", "comment", "alltt"};
    return l;
}
const QStringList &pictureEnvs()
{
    static const QStringList l = {"picture", "tikzpicture", "pspicture", "pgfpicture", "axis"};
    return l;
}

QList<QPointer<LatexHighlighter>> &registry()
{
    static QList<QPointer<LatexHighlighter>> r;
    return r;
}

// True when text[i] is preceded by an odd number of backslashes (so it is escaped).
bool escaped(const QString &text, int i)
{
    int n = 0;
    while (i - 1 - n >= 0 && text[i - 1 - n] == '\\') ++n;
    return n % 2 == 1;
}

// Unescaped occurrence of `what` at or after `from`, or -1.
int findUnescaped(const QString &text, const QString &what, int from)
{
    for (int i = text.indexOf(what, from); i >= 0; i = text.indexOf(what, i + 1))
        if (!escaped(text, i)) return i;
    return -1;
}

int findComment(const QString &text, int from, int to)
{
    const int c = findUnescaped(text, "%", from);
    return (c >= 0 && c < to) ? c : -1;
}

} // namespace

LatexHighlighter::LatexHighlighter(QTextDocument *doc) : QSyntaxHighlighter(doc)
{
    registry().append(this);
    reloadFormats();
    connect(Preferences::instance(), &Preferences::changed, this, &LatexHighlighter::reloadFormats);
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
    rehighlight();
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
