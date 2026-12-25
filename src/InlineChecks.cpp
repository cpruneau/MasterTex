/**
 * @file InlineChecks.cpp
 * @brief Implementation of the package and syntax checks.
 */

#include "InlineChecks.h"

#include "Preferences.h"

#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextDocument>

// ---------------------------------------------------------------------------
// PackageCheck

PackageCheck *PackageCheck::instance()
{
    static PackageCheck *p = [] {
        auto *pc = new PackageCheck;
        pc->m_notify.setSingleShot(true);
        pc->m_notify.setInterval(250);
        connect(&pc->m_notify, &QTimer::timeout, pc, &PackageCheck::updated);
        return pc;
    }();
    return p;
}

PackageCheck::Status PackageCheck::status(const QString &package, const QString &dir)
{
    if (m_noKpsewhich || package.isEmpty()) return Installed;
    const QString key = dir + '|' + package;
    auto it = m_status.constFind(key);
    if (it != m_status.constEnd()) return *it;
    // A package file next to the document is found by LaTeX too.
    if (QFileInfo::exists(dir + "/" + package + ".sty")) {
        m_status.insert(key, Installed);
        return Installed;
    }
    m_status.insert(key, Unknown);
    m_queue << key;
    if (!m_proc) next();
    return Unknown;
}

void PackageCheck::next()
{
    if (m_queue.isEmpty()) return;
    const QString kpse = Prefs::findProgram("kpsewhich");
    if (kpse.isEmpty()) {
        // Without TeX nothing can be checked; don't mark anything.
        m_noKpsewhich = true;
        for (const QString &k : m_queue) m_status.insert(k, Installed);
        m_queue.clear();
        m_notify.start();
        return;
    }
    const QString key = m_queue.takeFirst();
    const QString dir = key.section('|', 0, 0);
    const QString package = key.section('|', 1);
    m_proc = new QProcess(this);
    m_proc->setProcessEnvironment(Prefs::environment());
    if (QFileInfo(dir).isDir()) m_proc->setWorkingDirectory(dir);
    connect(m_proc, &QProcess::finished, this, [this, key](int code, QProcess::ExitStatus st) {
        const QString out = QString::fromLocal8Bit(m_proc->readAllStandardOutput()).trimmed();
        const bool found = st == QProcess::NormalExit && code == 0 && !out.isEmpty();
        m_status.insert(key, found ? Installed : Missing);
        m_proc->deleteLater();
        m_proc = nullptr;
        m_notify.start();
        next();
    });
    connect(m_proc, &QProcess::errorOccurred, this, [this, key](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart) return;
        m_status.insert(key, Installed);
        m_proc->deleteLater();
        m_proc = nullptr;
        next();
    });
    m_proc->start(kpse, {package + ".sty"});
}

// ---------------------------------------------------------------------------
// SyntaxCheck

namespace {

/** @brief Environments whose content is not checked. */
const QSet<QString> &verbatimEnvironments()
{
    static const QSet<QString> s = {"verbatim", "verbatim*", "Verbatim", "Verbatim*", "BVerbatim", "lstlisting",
                                    "minted", "comment", "alltt", "filecontents", "filecontents*"};
    return s;
}

/**
 * @brief Index of the first unescaped \% of a line, or -1.
 *
 * @param line One line of LaTeX.
 */
int commentStart(const QString &line)
{
    for (int k = 0; k < line.size(); ++k) {
        if (line[k] != '%') continue;
        int bs = 0;
        for (int j = k - 1; j >= 0 && line[j] == '\\'; --j) ++bs;
        if (bs % 2 == 0) return k;
    }
    return -1;
}

} // namespace

SyntaxCheck *SyntaxCheck::of(QTextDocument *doc)
{
    if (auto *o = doc->property("mtSyntaxCheck").value<QObject *>()) return static_cast<SyntaxCheck *>(o);
    return new SyntaxCheck(doc);
}

SyntaxCheck::SyntaxCheck(QTextDocument *doc) : QObject(doc), m_doc(doc)
{
    doc->setProperty("mtSyntaxCheck", QVariant::fromValue<QObject *>(this));
    m_timer.setSingleShot(true);
    m_timer.setInterval(700);
    connect(&m_timer, &QTimer::timeout, this, &SyntaxCheck::recompute);
    connect(doc, &QTextDocument::contentsChange, this, [this](int, int removed, int added) {
        Q_UNUSED(removed);
        Q_UNUSED(added);
        if (m_doc->property("mtQuiet").toBool()) return;   // only formats changed (re-highlighting)
        m_timer.start();
    });
    recompute();
}

QList<SyntaxCheck::Mark> SyntaxCheck::marksIn(const QTextBlock &block) const
{
    QList<Mark> out;
    if (!Prefs::flag(Prefs::CheckSyntax)) return out;
    const int from = block.position();
    const int to = from + block.length();
    for (const Problem &p : m_problems) {
        const int pos = p.at.position();
        if (pos >= from && pos < to) out << Mark{pos - from, qMin(p.length, to - 1 - pos), p.message};
    }
    return out;
}

void SyntaxCheck::recompute()
{
    QSet<int> touched;
    for (const Problem &p : m_problems) touched.insert(p.at.blockNumber());
    m_problems.clear();

    if (Prefs::flag(Prefs::CheckSyntax)) {
        static const QRegularExpression token(
            R"(\\(begin|end)\s*\{([^}]*)\}|\\verb\*?(\S)|\\(?:(?:re)?newcommand|providecommand|DeclareRobustCommand|[gex]?def|let|(?:re)?newenvironment|(?:New|Renew|Provide)Document(?:Command|Environment))(?![A-Za-z])|\\\\|\\\[|\\\]|\\.|[{}])");
        struct Open { QString name; int pos; int len; };
        QVector<Open> envs, braces, displays;
        QString verbatim;           // inside this verbatim environment
        bool defActive = false;     // inside a \newcommand … definition
        int defDepth = 0;
        bool afterDocument = false;
        // In a file with a preamble, environments are only checked in the body.
        const bool hasBody = m_doc->toPlainText().contains("\\begin{document}");
        bool inBody = !hasBody;
        auto report = [this](int pos, int len, const QString &msg) {
            if (m_problems.size() >= 60) return;
            QTextCursor c(m_doc);
            c.setPosition(pos);
            m_problems << Problem{c, qMax(1, len), msg};
        };

        for (QTextBlock b = m_doc->begin(); b.isValid() && !afterDocument; b = b.next()) {
            const QString text = b.text();
            const int base = b.position();
            if (!verbatim.isEmpty()) {
                const QString closer = "\\end{" + verbatim + "}";
                if (text.contains(closer)) verbatim.clear();
                continue;
            }
            const int c = commentStart(text);
            const QString code = c >= 0 ? text.left(c) : text;
            int pos = 0;
            while (pos < code.size()) {
                const QRegularExpressionMatch m = token.match(code, pos);
                if (!m.hasMatch()) break;
                pos = int(m.capturedEnd());
                const QString t = m.captured(0);
                const int at = base + int(m.capturedStart());
                if (!m.captured(3).isEmpty()) {   // \verb|…|
                    const int close = code.indexOf(m.captured(3), pos);
                    pos = close < 0 ? int(code.size()) : close + 1;
                    continue;
                }
                if (t == "{") { braces.push_back({"{", at, 1}); continue; }
                if (t == "}") {
                    if (braces.isEmpty()) report(at, 1, tr("Extra closing brace }"));
                    else braces.pop_back();
                    continue;
                }
                if (t.startsWith("\\") && t.size() > 2 && m.captured(1).isEmpty() && t != "\\\\") {
                    defActive = true;   // \newcommand, \def …
                    defDepth = int(braces.size());
                    continue;
                }
                const bool envToken = !m.captured(1).isEmpty();
                if (!envToken && t != "\\[" && t != "\\]") continue;
                if (defActive && braces.size() > defDepth) continue;   // inside a definition
                if (t == "\\[") {
                    if (inBody) displays.push_back({"\\[", at, 2});
                    continue;
                }
                if (t == "\\]") {
                    if (!inBody) continue;
                    if (displays.isEmpty()) report(at, 2, tr("\\] without \\["));
                    else displays.pop_back();
                    continue;
                }
                const QString name = m.captured(2).trimmed();
                const bool begin = m.captured(1) == "begin";
                if (begin && name == "document") inBody = true;
                if (!inBody) continue;
                if (begin) {
                    if (verbatimEnvironments().contains(name)) {
                        if (!code.mid(pos).contains("\\end{" + name + "}")) verbatim = name;
                        break;
                    }
                    envs.push_back({name, at, int(t.size())});
                    continue;
                }
                // \end{name}
                int k = int(envs.size()) - 1;
                while (k >= 0 && envs[k].name != name) --k;
                if (k < 0) {
                    report(at, int(t.size()), tr("\\end{%1} without \\begin{%1}").arg(name));
                } else {
                    for (int j = int(envs.size()) - 1; j > k; --j)
                        report(envs[j].pos, envs[j].len,
                               tr("\\begin{%1} is not closed before \\end{%2}").arg(envs[j].name, name));
                    envs.resize(k);
                }
                if (name == "document") afterDocument = true;
            }
            if (defActive && braces.size() <= defDepth) defActive = false;
        }
        for (const Open &o : envs) report(o.pos, o.len, tr("\\begin{%1} is never closed").arg(o.name));
        for (const Open &o : displays) report(o.pos, o.len, tr("\\[ is never closed with \\]"));
        for (const Open &o : braces) report(o.pos, 1, tr("This { is never closed"));
    }

    for (const Problem &p : m_problems) touched.insert(p.at.blockNumber());
    if (!touched.isEmpty()) emit blocksChanged(touched);
}
