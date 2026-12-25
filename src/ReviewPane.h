#pragma once

/**
 * @file ReviewPane.h
 * @brief The pane left of the editor that shows suggested changes and comments as bubbles (View >
 *        Review Pane).
 *
 * Each bubble stands beside the line it belongs to, with a line drawn from the bubble to the place
 * in the text (the editor draws the part over the text). A change shows the old and new text, its
 * author and time, and Accept / Reject; a comment shows its text with Remove. The bubble of the
 * change at the cursor is the current one: highlighted, and always shown. A new comment opens a
 * bubble with a text box and Post / Cancel.
 */

#include <QPointer>
#include <QTextCursor>
#include <QTimer>
#include <QWidget>

class CodeEditor;
class QLabel;
class ReviewBubble;
namespace Review { class Model; }

/** @brief The pane with the bubbles of the current file. */
class ReviewPane : public QWidget {
    Q_OBJECT
public:
    /**
     * @brief Creates an empty pane.
     *
     * @param parent Parent widget.
     */
    explicit ReviewPane(QWidget *parent = nullptr);

    /**
     * @brief Shows the review of an editor's document.
     *
     * @param editor Editor; may be null.
     */
    void setEditor(CodeEditor *editor);
    /** @brief The editor shown, or nullptr. */
    CodeEditor *editor() const { return m_editor; }

    // Review menu and toolbar
    /** @brief Goes to the next item, starting again after the last. */
    void gotoNext();
    /** @brief Goes to the previous item, starting again before the first. */
    void gotoPrevious();
    /** @brief Accepts the change at the cursor. */
    void acceptCurrent();
    /** @brief Rejects the change at the cursor. */
    void rejectCurrent();
    /** @brief Accepts every change of the file. */
    void acceptAll();
    /** @brief Rejects every change of the file. */
    void rejectAll();
    /** @brief Opens a bubble for a new comment on the editor's selection. */
    void startComment();          // on the editor's selection
    /** @brief Removes the comment at the cursor. */
    void removeCurrentComment();

    /** @brief The size proposed for the pane. */
    QSize sizeHint() const override { return {300, 400}; }

signals:
    /**
     * @brief Something to report in the status bar.
     *
     * @param text Message.
     */
    void message(const QString &text);

protected:
    /**
     * @brief Draws the lines from the bubbles to the text.
     *
     * @param e Event.
     */
    void paintEvent(QPaintEvent *e) override;

    /**
     * @brief Lays the bubbles out again.
     *
     * @param e Event.
     */
    void resizeEvent(QResizeEvent *e) override;

    /**
     * @brief Lays the bubbles out again.
     *
     * @param e Event.
     */
    void showEvent(QShowEvent *e) override;

    /**
     * @brief Removes the lines from the editor.
     *
     * @param e Event.
     */
    void hideEvent(QHideEvent *e) override;

private:
    /** @brief Requests a new layout shortly. */
    void scheduleLayout();
    /** @brief Places the bubbles beside their lines without overlaps. */
    void relayout();
    /** @brief Index of the item at the editor's cursor, or -1. */
    int currentIndex() const;     // the item at the editor's cursor, or -1

    /**
     * @brief Moves the editor's cursor to an item.
     *
     * @param index Index of the item.
     */
    void go(int index);
    /** @brief Closes the bubble of a new comment. */
    void finishDraft();

    QPointer<CodeEditor> m_editor;
    QPointer<Review::Model> m_model;
    QList<QMetaObject::Connection> m_connections;
    QList<ReviewBubble *> m_bubbles;    ///< reused
    ReviewBubble *m_draft = nullptr;
    QTextCursor m_draftRange;
    QLabel *m_empty;
    QTimer m_layoutTimer;
    /** @brief A line from a bubble to the edge of the pane. */
    struct Line {
        QPointF from, to;
        QColor color;
        bool current;
    };
    QList<Line> m_lines;
};
