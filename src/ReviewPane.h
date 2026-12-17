#pragma once
// ReviewPane: the pane left of the editor that shows suggested changes and
// comments as bubbles (View > Review Pane).
//
// Each bubble stands beside the line it belongs to, with a line drawn from the
// bubble to the place in the text (the editor draws the part over the text).
// A change shows the old and new text, its author and time, and Accept /
// Reject; a comment shows its text with Remove. The bubble of the change at the
// cursor is the current one: highlighted, and always shown. A new comment
// opens a bubble with a text box and Post / Cancel.

#include <QPointer>
#include <QTextCursor>
#include <QTimer>
#include <QWidget>

class CodeEditor;
class QLabel;
class ReviewBubble;
namespace Review { class Model; }

class ReviewPane : public QWidget {
    Q_OBJECT
public:
    explicit ReviewPane(QWidget *parent = nullptr);

    void setEditor(CodeEditor *editor);
    CodeEditor *editor() const { return m_editor; }

    // Review menu and toolbar
    void gotoNext();
    void gotoPrevious();
    void acceptCurrent();
    void rejectCurrent();
    void acceptAll();
    void rejectAll();
    void startComment();          // on the editor's selection
    void removeCurrentComment();

    QSize sizeHint() const override { return {300, 400}; }

signals:
    void message(const QString &text);

protected:
    void paintEvent(QPaintEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void showEvent(QShowEvent *e) override;
    void hideEvent(QHideEvent *e) override;

private:
    void scheduleLayout();
    void relayout();
    int currentIndex() const;     // the item at the editor's cursor, or -1
    void go(int index);
    void finishDraft();

    QPointer<CodeEditor> m_editor;
    QPointer<Review::Model> m_model;
    QList<QMetaObject::Connection> m_connections;
    QList<ReviewBubble *> m_bubbles;    // reused
    ReviewBubble *m_draft = nullptr;
    QTextCursor m_draftRange;
    QLabel *m_empty;
    QTimer m_layoutTimer;
    struct Line {
        QPointF from, to;
        QColor color;
        bool current;
    };
    QList<Line> m_lines;
};
