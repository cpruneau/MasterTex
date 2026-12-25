#pragma once

/**
 * @file SymbolPanel.h
 * @brief Clickable symbol panes (Greek, operators, relations, arrows, physics).
 *
 * Clicking a symbol emits its LaTeX code for insertion.
 */

#include <QVector>
#include <QWidget>

/** @brief Pane with tabs of clickable math symbols. */
class SymbolPanel : public QWidget {
    Q_OBJECT
public:
    /**
     * @brief Creates the pane.
     *
     * @param parent Parent widget.
     */
    explicit SymbolPanel(QWidget *parent = nullptr);

    /** @brief A symbol and the LaTeX code it inserts. */
    struct Symbol { const char *glyph; const char *latex; };
    /** @brief A tab of symbols. */
    struct Group { const char *name; QVector<Symbol> symbols; };
    /** @brief All symbols, by tab; also used to show symbols in place of commands in the editor. */
    static const QVector<Group> &groups();

signals:
    /**
     * @brief The user clicked a symbol.
     *
     * @param latex Snippet to insert.
     */
    void insertRequested(const QString &latex);
};
