#pragma once

/**
 * @file PdfViewer.h
 * @brief The built-in PDF pane.
 *
 * Renders pages lazily (only what is on screen), keeps the scroll position when the PDF is rebuilt,
 * and talks to the `synctex` tool so that
 *
 * - Cmd-click (or double-click) in the PDF opens the matching source line, and
 * - "Show in PDF" from the editor scrolls here and highlights the spot.
 *
 * Tools (Preferences > Internal PDF Viewer > Tools): press and hold on a page for the magnifier;
 * the ● button turns the mouse into a laser pointer; the toolbar can hide itself until the mouse
 * comes near the top of the pane.
 */

#include <QDateTime>
#include <QHash>
#include <QImage>
#include <QPointer>
#include <QTimer>
#include <QWidget>

class QPdfDocument;
class QScrollArea;
class QLabel;
class QSpinBox;
class QBuffer;
class QToolButton;

class PdfCanvas;

/** @brief The PDF pane with its toolbar. */
class PdfViewer : public QWidget {
    Q_OBJECT
public:
    /**
     * @brief Creates an empty viewer.
     *
     * @param parent Parent widget.
     */
    explicit PdfViewer(QWidget *parent = nullptr);
    /** @brief Destroys the viewer. */
    ~PdfViewer() override;

    /**
     * @brief Loads (or reloads) a PDF; keeps the reading position when it is the same file.
     *
     * @param pdfPath PDF to show.
     * @return False if it cannot be read.
     */
    bool load(const QString &pdfPath);
    /** @brief Loads the current PDF again. */
    void reload();
    /** @brief Path of the PDF shown. */
    QString pdfPath() const { return m_path; }
    /** @brief True if a PDF is ready to show. */
    bool isLoaded() const;

    /**
     * @brief Source -> PDF: scrolls to and highlights the place for that line.
     *
     * @param texFile Source file.
     * @param line 1-based line number.
     * @param column Column.
     * @return False if the place is not found; message() says why.
     */
    bool forwardSearch(const QString &texFile, int line, int column);
    /** @brief Scrolls to the first page. */
    void showFirstPage() { scrollToPage(0); }

    /**
     * @brief Applies scale mode, page border and shadow, file watching and toolbar hiding from the
     *        Preferences.
     */
    void applyPreferences();

signals:
    /**
     * @brief The user asked for the source of a place in the PDF.
     *
     * @param file Source file.
     * @param line 1-based line number.
     */
    void sourceRequested(const QString &file, int line);

    /**
     * @brief Something to report in the status bar.
     *
     * @param text Message.
     */
    void message(const QString &text);

protected:
    /**
     * @brief Watches the page area for mouse moves and size changes.
     *
     * @param obj Watched object.
     * @param ev Event.
     */
    bool eventFilter(QObject *obj, QEvent *ev) override;

    /**
     * @brief Keeps the floating toolbar in place.
     *
     * @param e Event.
     */
    void resizeEvent(QResizeEvent *e) override;

private:
    friend class PdfCanvas;

    /**
     * @brief Finds the source of a place in the PDF and emits sourceRequested().
     *
     * @param page Zero-based page.
     * @param pointInPage Position in PDF points from the top left of the page.
     */
    void inverseSearch(int page, const QPointF &pointInPage);   // page is 0-based, point in PDF points
    /** @brief Computes the zoom for the scale mode and lays out the pages. */
    void relayout();

    /**
     * @brief Changes the zoom, keeping the current page.
     *
     * @param pixelsPerPoint Pixels per PDF point.
     * @param fitWidth Fit the page width instead.
     */
    void setZoom(qreal pixelsPerPoint, bool fitWidth);

    /**
     * @brief Scrolls to a place.
     *
     * @param page Zero-based page.
     * @param yPoints Distance from the top of the page in PDF points.
     */
    void scrollToPage(int page, qreal yPoints = 0);
    /** @brief Zero-based number of the page being read. */
    int currentPage() const;
    /** @brief Shows the page number and size in the toolbar. */
    void updatePageLabel();

    /**
     * @brief Switches the laser pointer.
     *
     * @param on True to switch it on.
     */
    void setLaser(bool on);

    /**
     * @brief Shows or hides the auto-hiding toolbar.
     *
     * @param y Height of the mouse in the pane.
     */
    void mouseNearTop(int y);     // auto-hiding toolbar
    /** @brief Places the floating toolbar at the top of the pane. */
    void placeBar();

    QPdfDocument *m_doc;
    QBuffer *m_buffer = nullptr;
    QByteArray m_bytes;
    QString m_path;
    QScrollArea *m_scroll;
    PdfCanvas *m_canvas;
    QWidget *m_bar = nullptr;
    QToolButton *m_laserButton = nullptr;
    QTimer m_hideBar;
    bool m_autoHide = false;
    QSpinBox *m_pageBox;
    QLabel *m_pageCount;
    QLabel *m_zoomLabel;
    QLabel *m_sizeLabel;
    QTimer m_watch;            ///< reloads the PDF when it changes on disk
    QDateTime m_loadedMtime;
    bool m_fitWidth = true;
    bool m_fitPage = false;
    bool m_border = false;
    bool m_shadow = true;
    qreal m_zoom = 1.0;   ///< pixels per PDF point
};
