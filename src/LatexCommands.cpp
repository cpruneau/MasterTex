/**
 * @file LatexCommands.cpp
 * @brief The built-in command tables and the search for commands defined in the project.
 */

#include "LatexCommands.h"

#include "DocumentManager.h"
#include "Preferences.h"
#include "Project.h"
#include "SymbolPanel.h"

#include <QDir>
#include <QFileInfo>
#include <QPointer>
#include <QRegularExpression>
#include <QSet>

namespace LatexCommands {

namespace {

/** @brief Groups of commands, combined as a bit mask. */
enum Set { Std = 1, Ams = 2, Tikz = 4, Beamer = 8 };

/** @brief One row of the built-in tables. */
struct Raw {
    const char *name;
    const char *snippet;   ///< nullptr: same as name
    const char *help;
    int set;
};

/** @brief The table of built-in commands. */
const QList<Raw> &rawCommands()
{
    static const QList<Raw> l = {
        // Document structure
        {"\\documentclass", "\\documentclass{%|}", "Selects the document class: \\documentclass[options]{class}", Std},
        {"\\usepackage", "\\usepackage{%|}", "Loads a package: \\usepackage[options]{package}", Std},
        {"\\input", "\\input{%|}", "Reads another .tex file in place", Std},
        {"\\include", "\\include{%|}", "Includes a chapter file on a new page (works with \\includeonly)", Std},
        {"\\includeonly", "\\includeonly{%|}", "Limits \\include to the listed files", Std},
        {"\\part", "\\part{%|}", "Part heading", Std},
        {"\\chapter", "\\chapter{%|}", "Chapter heading (book, report)", Std},
        {"\\section", "\\section{%|}", "Section heading", Std},
        {"\\subsection", "\\subsection{%|}", "Subsection heading", Std},
        {"\\subsubsection", "\\subsubsection{%|}", "Subsubsection heading", Std},
        {"\\paragraph", "\\paragraph{%|}", "Run-in paragraph heading", Std},
        {"\\subparagraph", "\\subparagraph{%|}", "Run-in subparagraph heading", Std},
        {"\\appendix", nullptr, "Starts the appendices: later chapters/sections are lettered", Std},
        {"\\frontmatter", nullptr, "Roman page numbers, unnumbered chapters (book)", Std},
        {"\\mainmatter", nullptr, "Arabic page numbers from 1, numbered chapters (book)", Std},
        {"\\backmatter", nullptr, "Unnumbered chapters for the end of a book", Std},
        {"\\tableofcontents", nullptr, "Prints the table of contents", Std},
        {"\\listoffigures", nullptr, "Prints the list of figures", Std},
        {"\\listoftables", nullptr, "Prints the list of tables", Std},
        {"\\maketitle", nullptr, "Prints the title from \\title, \\author, \\date", Std},
        {"\\title", "\\title{%|}", "Document title (used by \\maketitle)", Std},
        {"\\author", "\\author{%|}", "Author(s); separate several with \\and", Std},
        {"\\date", "\\date{%|}", "Date for \\maketitle; \\date{} prints none", Std},
        {"\\today", nullptr, "Today's date", Std},
        {"\\footnote", "\\footnote{%|}", "Footnote", Std},
        {"\\marginpar", "\\marginpar{%|}", "Note in the margin", Std},
        {"\\caption", "\\caption{%|}", "Caption of a figure or table: \\caption[short]{long}", Std},
        // Cross references and citations
        {"\\label", "\\label{%|}", "Defines a key that \\ref, \\eqref and \\pageref can point to", Std},
        {"\\ref", "\\ref{%|}", "Number of the labelled item", Std},
        {"\\pageref", "\\pageref{%|}", "Page of the labelled item", Std},
        {"\\eqref", "\\eqref{%|}", "Equation number in parentheses (amsmath)", Ams},
        {"\\autoref", "\\autoref{%|}", "Reference with its type name, e.g. \"Figure 3\" (hyperref)", Std},
        {"\\cref", "\\cref{%|}", "Reference with its type name (cleveref)", Std},
        {"\\Cref", "\\Cref{%|}", "Capitalised reference with its type name (cleveref)", Std},
        {"\\nameref", "\\nameref{%|}", "Title of the labelled section (hyperref)", Std},
        {"\\cite", "\\cite{%|}", "Citation: \\cite[page]{key1,key2}", Std},
        {"\\citep", "\\citep{%|}", "Parenthetical citation (natbib)", Std},
        {"\\citet", "\\citet{%|}", "Textual citation: Author (year) (natbib)", Std},
        {"\\parencite", "\\parencite{%|}", "Parenthetical citation (biblatex)", Std},
        {"\\textcite", "\\textcite{%|}", "Textual citation (biblatex)", Std},
        {"\\nocite", "\\nocite{%|}", "Adds entries to the bibliography without citing them", Std},
        {"\\bibliography", "\\bibliography{%|}", "BibTeX database files (without .bib)", Std},
        {"\\bibliographystyle", "\\bibliographystyle{%|}", "BibTeX style", Std},
        {"\\addbibresource", "\\addbibresource{%|}", "Bibliography file for biblatex (with .bib)", Std},
        {"\\printbibliography", nullptr, "Prints the bibliography (biblatex)", Std},
        {"\\url", "\\url{%|}", "URL in typewriter font, breakable (url / hyperref)", Std},
        {"\\href", "\\href{%|}{}", "Link: \\href{URL}{text} (hyperref)", Std},
        // Fonts
        {"\\emph", "\\emph{%|}", "Emphasis (italic in upright text)", Std},
        {"\\textbf", "\\textbf{%|}", "Bold text", Std},
        {"\\textit", "\\textit{%|}", "Italic text", Std},
        {"\\textsl", "\\textsl{%|}", "Slanted text", Std},
        {"\\textsc", "\\textsc{%|}", "Small capitals", Std},
        {"\\texttt", "\\texttt{%|}", "Typewriter text", Std},
        {"\\textsf", "\\textsf{%|}", "Sans-serif text", Std},
        {"\\textrm", "\\textrm{%|}", "Roman text", Std},
        {"\\textup", "\\textup{%|}", "Upright text", Std},
        {"\\underline", "\\underline{%|}", "Underlined text", Std},
        {"\\tiny", nullptr, "Font size: tiny", Std}, {"\\scriptsize", nullptr, "Font size: scriptsize", Std},
        {"\\footnotesize", nullptr, "Font size: footnotesize", Std}, {"\\small", nullptr, "Font size: small", Std},
        {"\\normalsize", nullptr, "Font size: normal", Std}, {"\\large", nullptr, "Font size: large", Std},
        {"\\Large", nullptr, "Font size: Large", Std}, {"\\LARGE", nullptr, "Font size: LARGE", Std},
        {"\\huge", nullptr, "Font size: huge", Std}, {"\\Huge", nullptr, "Font size: Huge", Std},
        // Layout
        {"\\newpage", nullptr, "Ends the page", Std},
        {"\\clearpage", nullptr, "Ends the page and prints pending floats", Std},
        {"\\cleardoublepage", nullptr, "Like \\clearpage, then continues on an odd page", Std},
        {"\\noindent", nullptr, "No indentation for this paragraph", Std},
        {"\\par", nullptr, "Ends the paragraph", Std},
        {"\\hspace", "\\hspace{%|}", "Horizontal space, e.g. \\hspace{1cm}", Std},
        {"\\vspace", "\\vspace{%|}", "Vertical space, e.g. \\vspace{2ex}", Std},
        {"\\hfill", nullptr, "Stretchable horizontal space", Std},
        {"\\vfill", nullptr, "Stretchable vertical space", Std},
        {"\\centering", nullptr, "Centres the rest of the group or environment", Std},
        {"\\includegraphics", "\\includegraphics[width=\\linewidth]{%|}", "Inserts an image: \\includegraphics[options]{file} (graphicx)", Std},
        {"\\graphicspath", "\\graphicspath{{%|}}", "Folders searched for images: \\graphicspath{{figs/}{img/}}", Std},
        {"\\item", "\\item %|", "Item of a list", Std},
        {"\\newcommand", "\\newcommand{\\%|}{}", "Defines a command: \\newcommand{\\name}[args]{definition}", Std},
        {"\\renewcommand", "\\renewcommand{\\%|}{}", "Redefines an existing command", Std},
        {"\\newenvironment", "\\newenvironment{%|}{}{}", "Defines an environment: \\newenvironment{name}{begin}{end}", Std},
        {"\\setlength", "\\setlength{%|}{}", "Sets a length: \\setlength{\\parindent}{0pt}", Std},
        {"\\textwidth", nullptr, "Width of the text block", Std},
        {"\\linewidth", nullptr, "Width of the current line", Std},
        {"\\hline", nullptr, "Horizontal rule in a tabular", Std},
        {"\\multicolumn", "\\multicolumn{%|}{c}{}", "Spans columns: \\multicolumn{n}{align}{text}", Std},
        {"\\toprule", nullptr, "Top rule (booktabs)", Std},
        {"\\midrule", nullptr, "Middle rule (booktabs)", Std},
        {"\\bottomrule", nullptr, "Bottom rule (booktabs)", Std},
        {"\\ldots", nullptr, "Ellipsis …", Std},
        {"\\dots", nullptr, "Ellipsis that adapts to its context (amsmath)", Std},
        // Math
        {"\\frac", "\\frac{%|}{}", "Fraction: \\frac{numerator}{denominator}", Std},
        {"\\sqrt", "\\sqrt{%|}", "Square root; \\sqrt[n]{x} for the n-th root", Std},
        {"\\sum", "\\sum_{%|}^{}", "Sum ∑", Std},
        {"\\prod", "\\prod_{%|}^{}", "Product ∏", Std},
        {"\\int", "\\int_{%|}^{}", "Integral ∫", Std},
        {"\\oint", nullptr, "Contour integral ∮", Std},
        {"\\lim", "\\lim_{%|}", "Limit", Std},
        {"\\left", "\\left( %| \\right)", "Delimiter sized to its content; pairs with \\right", Std},
        {"\\right", nullptr, "Closes \\left", Std},
        {"\\mathrm", "\\mathrm{%|}", "Upright letters in math", Std},
        {"\\mathbf", "\\mathbf{%|}", "Bold letters in math", Std},
        {"\\mathit", "\\mathit{%|}", "Italic letters in math", Std},
        {"\\mathcal", "\\mathcal{%|}", "Calligraphic capitals", Std},
        {"\\mathbb", "\\mathbb{%|}", "Blackboard bold (amssymb)", Ams},
        {"\\mathfrak", "\\mathfrak{%|}", "Fraktur letters (amssymb)", Ams},
        {"\\boldsymbol", "\\boldsymbol{%|}", "Bold symbol, also Greek (amsmath)", Ams},
        {"\\text", "\\text{%|}", "Text inside math (amsmath)", Ams},
        {"\\operatorname", "\\operatorname{%|}", "Upright operator name with operator spacing (amsmath)", Ams},
        {"\\dfrac", "\\dfrac{%|}{}", "Display-style fraction (amsmath)", Ams},
        {"\\tfrac", "\\tfrac{%|}{}", "Text-style fraction (amsmath)", Ams},
        {"\\binom", "\\binom{%|}{}", "Binomial coefficient (amsmath)", Ams},
        {"\\overline", "\\overline{%|}", "Line over an expression", Std},
        {"\\underbrace", "\\underbrace{%|}_{}", "Brace under an expression with a note", Std},
        {"\\overbrace", "\\overbrace{%|}^{}", "Brace over an expression with a note", Std},
        {"\\hat", "\\hat{%|}", "Hat accent", Std}, {"\\bar", "\\bar{%|}", "Bar accent", Std},
        {"\\vec", "\\vec{%|}", "Vector arrow accent", Std}, {"\\dot", "\\dot{%|}", "Dot accent (time derivative)", Std},
        {"\\ddot", "\\ddot{%|}", "Double-dot accent", Std}, {"\\tilde", "\\tilde{%|}", "Tilde accent", Std},
        {"\\widehat", "\\widehat{%|}", "Wide hat", Std}, {"\\widetilde", "\\widetilde{%|}", "Wide tilde", Std},
        {"\\partial", nullptr, "Partial derivative ∂", Std}, {"\\nabla", nullptr, "Nabla ∇", Std},
        {"\\infty", nullptr, "Infinity ∞", Std}, {"\\hbar", nullptr, "Reduced Planck constant ℏ", Std},
        {"\\cdot", nullptr, "Centred dot ·", Std}, {"\\times", nullptr, "Times ×", Std},
        {"\\pm", nullptr, "Plus-minus ±", Std}, {"\\leq", nullptr, "Less or equal ≤", Std},
        {"\\geq", nullptr, "Greater or equal ≥", Std}, {"\\neq", nullptr, "Not equal ≠", Std},
        {"\\approx", nullptr, "Approximately ≈", Std}, {"\\sim", nullptr, "Similar ∼", Std},
        {"\\equiv", nullptr, "Equivalent ≡", Std}, {"\\propto", nullptr, "Proportional ∝", Std},
        {"\\to", nullptr, "Arrow →", Std}, {"\\rightarrow", nullptr, "Arrow →", Std},
        {"\\Rightarrow", nullptr, "Implies ⇒", Std}, {"\\langle", nullptr, "Left angle bracket ⟨", Std},
        {"\\rangle", nullptr, "Right angle bracket ⟩", Std}, {"\\quad", nullptr, "Space of 1 em", Std},
        {"\\qquad", nullptr, "Space of 2 em", Std}, {"\\displaystyle", nullptr, "Display-size math inside text", Std},
        {"\\tag", "\\tag{%|}", "Own equation number (amsmath)", Ams},
        {"\\notag", nullptr, "No number for this line (amsmath)", Ams},
        {"\\nonumber", nullptr, "No number for this line", Std},
        {"\\intertext", "\\intertext{%|}", "Text between aligned lines (amsmath)", Ams},
        {"\\DeclareMathOperator", "\\DeclareMathOperator{\\%|}{}", "Defines an operator name (amsmath)", Ams},
        {"\\numberwithin", "\\numberwithin{equation}{%|}", "Numbers equations within sections/chapters (amsmath)", Ams},
        // TikZ
        {"\\draw", "\\draw %|;", "Draws a path (TikZ)", Tikz},
        {"\\fill", "\\fill %|;", "Fills a path (TikZ)", Tikz},
        {"\\filldraw", "\\filldraw %|;", "Fills and draws a path (TikZ)", Tikz},
        {"\\node", "\\node[%|] at () {};", "Places a node (TikZ)", Tikz},
        {"\\coordinate", "\\coordinate (%|) at ();", "Names a coordinate (TikZ)", Tikz},
        {"\\path", "\\path %|;", "Path without drawing (TikZ)", Tikz},
        {"\\foreach", "\\foreach \\x in {%|} {}", "Loop (TikZ / pgffor)", Tikz},
        {"\\usetikzlibrary", "\\usetikzlibrary{%|}", "Loads TikZ libraries", Tikz},
        {"\\tikzset", "\\tikzset{%|}", "Sets TikZ styles", Tikz},
        {"\\addplot", "\\addplot %|;", "Adds a plot to an axis (pgfplots)", Tikz},
        // Beamer
        {"\\frametitle", "\\frametitle{%|}", "Title of the frame (beamer)", Beamer},
        {"\\framesubtitle", "\\framesubtitle{%|}", "Subtitle of the frame (beamer)", Beamer},
        {"\\pause", nullptr, "Shows the rest on the next overlay (beamer)", Beamer},
        {"\\only", "\\only<%|>{}", "Content only on given overlays (beamer)", Beamer},
        {"\\onslide", "\\onslide<%|>{}", "Content on given overlays (beamer)", Beamer},
        {"\\uncover", "\\uncover<%|>{}", "Uncovers content on given overlays (beamer)", Beamer},
        {"\\alert", "\\alert{%|}", "Highlighted text (beamer)", Beamer},
        {"\\usetheme", "\\usetheme{%|}", "Presentation theme (beamer)", Beamer},
        {"\\titlepage", nullptr, "Title page frame content (beamer)", Beamer},
    };
    return l;
}

/** @brief The table of built-in environments; the snippet is their content. */
const QList<Raw> &rawEnvironments()
{
    static const QList<Raw> l = {
        {"document", "%|", "The document body", Std},
        {"abstract", "%|", "Abstract", Std},
        {"figure", "\\centering\n\\includegraphics[width=\\linewidth]{%|}\n\\caption{}\n\\label{fig:}", "Floating figure", Std},
        {"figure*", "\\centering\n%|\n\\caption{}\n\\label{fig:}", "Figure across both columns", Std},
        {"table", "\\centering\n\\caption{}\n\\label{tab:}\n%|", "Floating table", Std},
        {"tabular", "%|", "Table body: \\begin{tabular}{lcr}", Std},
        {"itemize", "\\item %|", "Bulleted list", Std},
        {"enumerate", "\\item %|", "Numbered list", Std},
        {"description", "\\item[%|] ", "Description list", Std},
        {"center", "%|", "Centred lines", Std},
        {"flushleft", "%|", "Left-aligned lines", Std},
        {"flushright", "%|", "Right-aligned lines", Std},
        {"quote", "%|", "Short quotation", Std},
        {"quotation", "%|", "Long quotation", Std},
        {"verbatim", "%|", "Text printed as typed", Std},
        {"minipage", "%|", "Box with paragraphs: \\begin{minipage}{width}", Std},
        {"equation", "%|", "Numbered equation", Std},
        {"equation*", "%|", "Unnumbered equation (amsmath)", Ams},
        {"displaymath", "%|", "Unnumbered display", Std},
        {"eqnarray", "%|", "Old aligned equations — prefer align", Std},
        {"thebibliography", "\\bibitem{%|}", "Hand-made bibliography", Std},
        {"align", "%|", "Aligned equations, each numbered (amsmath)", Ams},
        {"align*", "%|", "Aligned equations, unnumbered (amsmath)", Ams},
        {"gather", "%|", "Centred equations, each numbered (amsmath)", Ams},
        {"gather*", "%|", "Centred equations, unnumbered (amsmath)", Ams},
        {"multline", "%|", "One long equation over several lines (amsmath)", Ams},
        {"split", "%|", "Aligned lines inside one equation number (amsmath)", Ams},
        {"cases", "%|", "Cases with a left brace (amsmath)", Ams},
        {"pmatrix", "%|", "Matrix in parentheses (amsmath)", Ams},
        {"bmatrix", "%|", "Matrix in brackets (amsmath)", Ams},
        {"vmatrix", "%|", "Determinant (amsmath)", Ams},
        {"matrix", "%|", "Matrix without delimiters (amsmath)", Ams},
        {"subequations", "%|", "Numbers the equations inside as 1a, 1b … (amsmath)", Ams},
        {"theorem", "%|", "Theorem (defined with \\newtheorem)", Ams},
        {"lemma", "%|", "Lemma (defined with \\newtheorem)", Ams},
        {"proof", "%|", "Proof (amsthm)", Ams},
        {"tikzpicture", "%|", "TikZ drawing", Tikz},
        {"axis", "%|", "Plot axes (pgfplots)", Tikz},
        {"scope", "%|", "Group of TikZ options", Tikz},
        {"frame", "\\frametitle{%|}\n", "Slide (beamer)", Beamer},
        {"block", "%|", "Block with a title: \\begin{block}{title} (beamer)", Beamer},
        {"columns", "\\column{0.5\\textwidth}\n%|", "Columns (beamer)", Beamer},
        {"column", "%|", "One column: \\begin{column}{width} (beamer)", Beamer},
    };
    return l;
}

/** @brief The groups chosen in Preferences > Completion. */
int preferredMask()
{
    const QString s = Prefs::text(Prefs::PreferredSet);
    if (s.contains("Beamer")) return Std | Ams | Beamer;
    if (s.contains("TikZ")) return Std | Ams | Tikz;
    if (s.contains("AMS")) return Std | Ams;
    return Std;
}

/**
 * @brief Groups the project uses: \\usepackage{amsmath}, {tikz}, \\documentclass{beamer} ….
 *
 * @param project The open project; may be null.
 * @return Bit mask of Set values.
 */
int projectMask(Project *project)
{
    if (!project) return 0;
    const QString text = DocumentManager::instance()->textFor(project->masterFile());
    const int body = int(text.indexOf("\\begin{document}"));
    const QString preamble = body > 0 ? text.left(body) : text;
    int mask = 0;
    static const QRegularExpression ams(R"(\\(?:usepackage|RequirePackage)\s*(?:\[[^\]]*\])?\s*\{[^}]*\b(?:amsmath|mathtools|amssymb|physics)\b)");
    static const QRegularExpression tikz(R"(\\(?:usepackage|RequirePackage)\s*(?:\[[^\]]*\])?\s*\{[^}]*\b(?:tikz|pgfplots)\b)");
    static const QRegularExpression beamer(R"(\\documentclass\s*(?:\[[^\]]*\])?\s*\{beamer\})");
    if (preamble.contains(ams)) mask |= Ams;
    if (preamble.contains(tikz)) mask |= Tikz;
    if (preamble.contains(beamer)) mask |= Beamer | Ams;
    return mask;
}

/**
 * @brief Turns the rows of the chosen groups into commands.
 *
 * @param raw Table.
 * @param env True if the rows are environments.
 * @param mask Groups wanted.
 */
QList<Command> build(const QList<Raw> &raw, bool env, int mask)
{
    QList<Command> out;
    for (const Raw &r : raw) {
        if (!(r.set & mask)) continue;
        const QString name = QString::fromUtf8(r.name);
        QString snippet = r.snippet ? QString::fromUtf8(r.snippet) : name;
        if (env) snippet = "\\begin{" + name + "}\n" + snippet + "\n\\end{" + name + "}";
        out << Command{name, snippet, QString::fromUtf8(r.help)};
    }
    return out;
}

/** @brief Commands of the current groups; rebuilt when the groups change. */
struct Cache {
    int mask = -1;
    QList<Command> commands, environments;
    QHash<QString, QString> help;
};

/**
 * @brief The commands for a set of groups.
 *
 * @param mask Groups wanted.
 */
Cache &cache(int mask)
{
    static Cache c;
    if (c.mask != mask) {
        c.mask = mask;
        c.commands = build(rawCommands(), false, mask);
        c.environments = build(rawEnvironments(), true, mask);
        c.help.clear();
        for (const Raw &r : rawCommands()) c.help.insert(QString::fromUtf8(r.name), QString::fromUtf8(r.help));
        for (const Raw &r : rawEnvironments()) c.help.insert(QString::fromUtf8(r.name), QString::fromUtf8(r.help));
    }
    return c;
}

/** @brief Commands defined in one project; `dirty` when the project has changed since. */
struct UserCache {
    QPointer<Project> project;
    bool dirty = true;
    QList<UserCommand> list;
};

/** @brief The commands defined in each open project. */
QHash<Project *, UserCache> &userCaches()
{
    static QHash<Project *, UserCache> h;
    return h;
}

/**
 * @brief Finds the commands and environments a file defines.
 *
 * @param file Path of the file, stored with each definition.
 * @param text Text of the file.
 * @param[in,out] out Receives the definitions.
 * @param[in,out] seen Names found already; they are skipped.
 */
void scanDefinitions(const QString &file, const QString &text, QList<UserCommand> *out, QSet<QString> *seen)
{
    static const QRegularExpression cmd(
        R"(\\(?:(?:re)?newcommand|providecommand|DeclareRobustCommand)\*?\s*\{?\s*(\\[A-Za-z@]+)\s*\}?\s*(?:\[(\d)\])?)");
    static const QRegularExpression op(R"(\\DeclareMathOperator\*?\s*\{?\s*(\\[A-Za-z@]+)\s*\}?)");
    static const QRegularExpression def(R"(\\(?:g|e|x)?def\s*(\\[A-Za-z@]+)((?:#\d)*))");
    static const QRegularExpression xparse(R"(\\(?:New|Renew|Provide)DocumentCommand\s*\{?\s*(\\[A-Za-z@]+)\s*\}?\s*\{([^}]*)\})");
    static const QRegularExpression env(R"(\\(?:re)?newenvironment\*?\s*\{([^}]+)\}\s*(?:\[(\d)\])?)");
    static const QRegularExpression thm(R"(\\newtheorem\*?\s*\{([^}]+)\})");

    const QStringList lines = text.split('\n');
    for (int i = 0; i < lines.size(); ++i) {
        const QString &line = lines[i];
        if (!line.contains('\\')) continue;
        QString code = line;
        for (int k = 0; k < code.size(); ++k)   // drop the comment
            if (code[k] == '%' && (k == 0 || code[k - 1] != '\\')) { code.truncate(k); break; }
        auto add = [&](const QString &name, int args, bool environment) {
            const QString key = (environment ? "env:" : "") + name;
            if (seen->contains(key)) return;
            seen->insert(key);
            out->append({name, line.trimmed(), file, i + 1, args, environment});
        };
        for (auto it = cmd.globalMatch(code); it.hasNext();) { auto m = it.next(); add(m.captured(1), m.captured(2).toInt(), false); }
        for (auto it = op.globalMatch(code); it.hasNext();) add(it.next().captured(1), 0, false);
        for (auto it = def.globalMatch(code); it.hasNext();) { auto m = it.next(); add(m.captured(1), int(m.captured(2).size() / 2), false); }
        for (auto it = xparse.globalMatch(code); it.hasNext();) {
            auto m = it.next();
            add(m.captured(1), int(m.captured(2).count('m')), false);
        }
        for (auto it = env.globalMatch(code); it.hasNext();) { auto m = it.next(); add(m.captured(1), m.captured(2).toInt(), true); }
        for (auto it = thm.globalMatch(code); it.hasNext();) add(it.next().captured(1), 0, true);
    }
}

} // namespace

QList<Command> commands(Project *project) { return cache(preferredMask() | projectMask(project)).commands; }
QList<Command> environments(Project *project) { return cache(preferredMask() | projectMask(project)).environments; }

QString help(const QString &name)
{
    return cache(Std | Ams | Tikz | Beamer).help.value(name);   // help for everything known
}

QList<UserCommand> userCommands(Project *project)
{
    if (!project) return {};
    auto &caches = userCaches();
    auto it = caches.find(project);
    if (it == caches.end() || !it->project) {
        UserCache c;
        c.project = project;
        it = caches.insert(project, c);
        QObject::connect(project, &Project::changed, project, [project]() {
            auto i = userCaches().find(project);
            if (i != userCaches().end()) i->dirty = true;
        });
        QObject::connect(project, &QObject::destroyed, [project]() { userCaches().remove(project); });
    }
    if (it->dirty) {
        QList<UserCommand> list;
        QSet<QString> seen;
        auto *docs = DocumentManager::instance();
        for (const QString &f : project->data().files) scanDefinitions(f, docs->textFor(f), &list, &seen);
        // Packages of the book's own (book.sty, macros.sty …) next to the master file
        const QDir root(project->rootDir());
        for (const QString &sty : root.entryList({"*.sty", "*.cls"}, QDir::Files)) {
            const QString path = DocumentManager::normalize(root.absoluteFilePath(sty));
            scanDefinitions(path, docs->textFor(path), &list, &seen);
        }
        it->list = list;
        it->dirty = false;
    }
    return it->list;
}

const QHash<QString, QString> &concealMap()
{
    static const QHash<QString, QString> m = []() {
        QHash<QString, QString> h;
        static const QRegularExpression plain(R"(^\\[A-Za-z]+$)");
        for (const SymbolPanel::Group &g : SymbolPanel::groups())
            for (const SymbolPanel::Symbol &s : g.symbols) {
                const QString latex = QString::fromUtf8(s.latex);
                const QString glyph = QString::fromUtf8(s.glyph);
                if (plain.match(latex).hasMatch() && glyph.size() <= 2) h.insert(latex, glyph);
            }
        const QList<QPair<const char *, const char *>> extra = {
            {"\\ldots", "…"}, {"\\cdots", "⋯"}, {"\\vdots", "⋮"}, {"\\ddots", "⋱"}, {"\\dots", "…"},
            {"\\rightarrow", "→"}, {"\\le", "≤"}, {"\\ge", "≥"}, {"\\ne", "≠"}, {"\\lesssim", "≲"},
            {"\\gtrsim", "≳"}, {"\\varepsilon", "ε"}, {"\\varphi", "φ"}, {"\\aleph", "ℵ"},
            {"\\Re", "ℜ"}, {"\\Im", "ℑ"}, {"\\wedge", "∧"}, {"\\vee", "∨"}, {"\\neg", "¬"},
            {"\\setminus", "∖"}, {"\\star", "⋆"}, {"\\dagger", "†"}, {"\\prime", "′"}};
        for (const auto &e : extra) h.insert(QString::fromUtf8(e.first), QString::fromUtf8(e.second));
        return h;
    }();
    return m;
}

bool hasNonTextArguments(const QString &n)
{
    static const QSet<QString> s = {
        "label", "ref", "eqref", "pageref", "autoref", "cref", "Cref", "crefrange", "nameref", "vref",
        "begin", "end", "usepackage", "RequirePackage", "documentclass", "input", "include", "includeonly",
        "subfile", "import", "subimport", "includegraphics", "includepdf", "bibliography", "bibliographystyle",
        "addbibresource", "url", "href", "graphicspath", "newcommand", "renewcommand", "providecommand",
        "DeclareMathOperator", "newenvironment", "renewenvironment", "setlength", "addtolength", "setcounter",
        "addtocounter", "stepcounter", "value", "hspace", "vspace", "color", "textcolor", "colorbox",
        "pagestyle", "thispagestyle", "pagenumbering", "hypersetup", "lstset", "tikzset", "pgfplotsset",
        "usetikzlibrary", "newtheorem", "definecolor", "sisetup", "SI", "si", "unit", "qty", "num",
        "lstinputlisting", "inputminted", "mintinline", "verb", "bibitem", "numberwithin", "counterwithin",
        "geometry", "newgeometry", "setmainfont", "setsansfont", "setmonofont", "fontsize", "selectfont",
        "multicolumn", "multirow", "cline", "cmidrule", "rule", "raisebox", "makebox", "framebox",
        "parbox", "resizebox", "scalebox", "rotatebox", "newlength", "newcounter", "theoremstyle",
        "usetheme", "usecolortheme", "usefonttheme", "only", "onslide", "uncover", "visible", "invisible",
        "addplot", "node", "draw", "fill", "coordinate", "path", "foreach", "glsadd", "gls", "Gls", "glspl",
        "newacronym", "newglossaryentry", "index", "hyperref", "hyperlink", "hypertarget", "phantomsection",
        "nocite", "crefname", "Crefname", "captionsetup", "setcitestyle", "mathrm", "mathbf", "mathcal",
        "mathbb", "mathit", "mathsf", "mathtt", "operatorname", "ensuremath"};
    return s.contains(n) || isCitationCommand(n);
}

bool isReferenceCommand(const QString &n)
{
    static const QSet<QString> s = {"ref", "eqref", "pageref", "autoref", "cref", "Cref", "nameref", "vref",
                                    "Vref", "cpageref", "Cpageref", "labelcref", "namecref", "crefrange", "subref"};
    return s.contains(n);
}

bool isCitationCommand(const QString &n)
{
    if (n.startsWith("cite") || n.startsWith("Cite")) return true;
    static const QSet<QString> s = {"parencite", "Parencite", "textcite", "Textcite", "autocite", "Autocite",
                                    "footcite", "footcitetext", "smartcite", "supercite", "fullcite",
                                    "nocite", "citep", "citet", "citealp", "citealt", "citeauthor", "citeyear"};
    return s.contains(n);
}

} // namespace LatexCommands
