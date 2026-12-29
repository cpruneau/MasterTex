/**
 * @file PdfViewer.cpp
 * @brief Implementation of the PDF pane and of the SyncTeX searches.
 */

#include "PdfViewer.h"
#include "DocumentManager.h"
#include "Preferences.h"

#include <QApplication>
#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QPdfDocument>
#include <QProcess>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>
#include <cmath>

namespace {
const int kMargin = 12;    // around the pages, pixels
const int kSpacing = 12;   // between pages, pixels
}

// ---------------------------------------------------------------------------
// Canvas: lays out all pages vertically, paints only the visible ones.

/** @brief The scrolled area that draws the pages, the magnifier and the laser pointer. */
class PdfCanvas : public QWidget {
public:
    /**
     * @brief Creates the canvas.
     *
     * @param viewer Viewer it belongs to.
     */
    explicit PdfCanvas(PdfViewer *viewer) : QWidget(viewer), m_viewer(viewer)
    {
        setMouseTracking(false);
        setCursor(Qt::ArrowCursor);
    }

    QVector<QRectF> pageRects;   ///< pixel rectangles in canvas coordinates
    QHash<int, QImage> cache;    ///< page -> rendered image at the current zoom
    int highlightPage = -1;
    QRectF highlightRect;        ///< in PDF points
    QTimer highlightTimer;

    // Magnifier: while the mouse button is held on a page
    bool magnifying = false;
    QPointF magPos;
    int magPage = -1;
    qreal magFactor = 2.0;
    QImage magImage;             ///< the page at magFactor times the zoom
    // Laser pointer
    bool laser = false;
    QPointF laserPos;
    bool laserVisible = false;

    /**
     * @brief Switches the laser pointer.
     *
     * @param on True to switch it on.
     */
    void setLaser(bool on)
    {
        laser = on;
        laserVisible = false;
        setCursor(on ? Qt::BlankCursor : Qt::ArrowCursor);
        updateTracking();
        update();
    }
    /** @brief Follows the mouse without a pressed button only when something needs it. */
    void updateTracking() { setMouseTracking(laser || autoHide); }
    bool autoHide = false;

    /**
     * @brief Places the pages one below the other.
     *
     * @param doc PDF.
     * @param zoom Pixels per PDF point.
     * @param viewportWidth Width available.
     */
    void layoutPages(QPdfDocument *doc, qreal zoom, int viewportWidth)
    {
        pageRects.clear();
        qreal maxW = 0;
        for (int i = 0; i < doc->pageCount(); ++i) maxW = qMax(maxW, doc->pagePointSize(i).width() * zoom);
        const int width = qMax<int>(viewportWidth, int(std::ceil(maxW)) + 2 * kMargin);
        qreal y = kMargin;
        for (int i = 0; i < doc->pageCount(); ++i) {
            const QSizeF s = doc->pagePointSize(i) * zoom;
            pageRects << QRectF((width - s.width()) / 2.0, y, s.width(), s.height());
            y += s.height() + kSpacing;
        }
        resize(width, int(y) + kMargin);
        cache.clear();
        update();
    }

    /**
     * @brief Zero-based page at a position, or -1.
     *
     * @param p Position on the canvas.
     */
    int pageAt(const QPointF &p) const
    {
        for (int i = 0; i < pageRects.size(); ++i)
            if (pageRects[i].contains(p)) return i;
        return -1;
    }

protected:
    /**
     * @brief Draws the visible pages, rendering those not in the cache.
     *
     * @param ev Event.
     */
    void paintEvent(QPaintEvent *ev) override
    {
        QPainter p(this);
        p.fillRect(ev->rect(), palette().color(QPalette::Mid));
        QPdfDocument *doc = m_viewer->m_doc;
        if (doc->status() != QPdfDocument::Status::Ready) return;
        const qreal dpr = devicePixelRatioF();
        for (int i = 0; i < pageRects.size(); ++i) {
            const QRectF r = pageRects[i];
            if (!r.intersects(ev->rect())) continue;
            if (!cache.contains(i)) {
                QImage img = doc->render(i, (r.size() * dpr).toSize());
                img.setDevicePixelRatio(dpr);
                cache.insert(i, img);
                trimCache(i);
            }
            if (m_viewer->m_shadow)
                for (int k = 1; k <= 4; ++k)
                    p.fillRect(r.translated(k, k), QColor(0, 0, 0, 28 - k * 5));
            p.fillRect(r, Qt::white);
            p.drawImage(r.topLeft(), cache.value(i));
            if (m_viewer->m_border) {
                p.setPen(QPen(QColor(0, 0, 0, 120), 1));
                p.setBrush(Qt::NoBrush);
                p.drawRect(r.adjusted(-0.5, -0.5, 0.5, 0.5));
            }
            if (i == highlightPage && !highlightRect.isNull()) {
                const qreal z = m_viewer->m_zoom;
                QRectF h(r.left() + highlightRect.left() * z, r.top() + highlightRect.top() * z,
                         highlightRect.width() * z, highlightRect.height() * z);
                p.fillRect(h.adjusted(-3, -3, 3, 3), QColor(255, 200, 0, 90));
                p.setPen(QPen(QColor(230, 120, 0), 1.5));
                p.drawRect(h.adjusted(-3, -3, 3, 3));
            }
        }
        if (magnifying) paintMagnifier(p);
        if (laser && laserVisible) paintLaser(p);
    }

    /** @brief The area of the magnifier. */
    QRectF magnifierRect() const
    {
        const qreal s = qBound(100, Prefs::number(Prefs::Magnifier), 800);
        return QRectF(magPos.x() - s / 2, magPos.y() - s / 2, s, s);
    }

    /**
     * @brief Draws the magnifier.
     *
     * @param p Painter.
     */
    void paintMagnifier(QPainter &p)
    {
        if (magPage < 0 || magPage >= pageRects.size()) return;
        const QRectF r = pageRects[magPage];
        if (magImage.isNull()) {
            // Render the page once per press, bigger by magFactor (capped for very large pages).
            const qreal dpr = devicePixelRatioF();
            QSizeF size = r.size() * dpr * 2.0;
            const qreal maxPixels = 40e6;
            const qreal f = qMin<qreal>(1.0, std::sqrt(maxPixels / (size.width() * size.height())));
            magFactor = 2.0 * f;
            magImage = m_viewer->m_doc->render(magPage, (r.size() * dpr * magFactor).toSize());
        }
        if (magImage.isNull()) return;
        const QRectF target = magnifierRect();
        const qreal scale = magImage.width() / r.width();   // image pixels per canvas pixel
        const QPointF centre = (magPos - r.topLeft()) * scale;
        // The magnifier shows a piece of the page magFactor times smaller than itself.
        const QSizeF srcSize = target.size() / magFactor * scale;
        const QRectF source(centre - QPointF(srcSize.width() / 2, srcSize.height() / 2), srcSize);
        QPainterPath clip;
        clip.addEllipse(target);
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.setClipPath(clip);
        p.fillRect(target, palette().color(QPalette::Mid));
        // white paper under the (transparent) rendering, as for the pages themselves
        const QRectF paper((r.topLeft() - magPos) * magFactor + magPos, r.size() * magFactor);
        p.fillRect(paper & target, Qt::white);
        p.drawImage(target, magImage, source);
        p.restore();
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor(0, 0, 0, 140), 2));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(target);
    }

    /** @brief The area of the laser pointer, glow included. */
    QRectF laserRect() const
    {
        const qreal s = qBound(4, Prefs::number(Prefs::LaserSize), 80);
        return QRectF(laserPos.x() - s, laserPos.y() - s, 2 * s, 2 * s);   // with the glow
    }

    /**
     * @brief Draws the laser pointer.
     *
     * @param p Painter.
     */
    void paintLaser(QPainter &p)
    {
        const qreal s = qBound(4, Prefs::number(Prefs::LaserSize), 80);
        QColor c(Prefs::text(Prefs::LaserColor));
        if (!c.isValid()) c = QColor("#e5322d");
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        QRadialGradient glow(laserPos, s);
        QColor outer = c;
        outer.setAlpha(0);
        QColor mid = c;
        mid.setAlpha(150);
        glow.setColorAt(0.0, c);
        glow.setColorAt(0.35, c);
        glow.setColorAt(0.55, mid);
        glow.setColorAt(1.0, outer);
        p.setBrush(glow);
        p.drawEllipse(laserPos, s, s);
        p.setBrush(c.lighter(140));
        p.drawEllipse(laserPos, s * 0.18, s * 0.18);
        p.restore();
    }

    /**
     * @brief Cmd-click jumps to the source; press and hold opens the magnifier.
     *
     * @param e Event.
     */
    void mousePressEvent(QMouseEvent *e) override
    {
        // Cmd-click on macOS (Ctrl elsewhere) jumps to the source.
        if (e->button() == Qt::LeftButton && (e->modifiers() & Qt::ControlModifier)) {
            jump(e->position());
            return;
        }
        // Press and hold: magnifier
        if (e->button() == Qt::LeftButton && !laser && e->modifiers() == Qt::NoModifier) {
            const int page = pageAt(e->position());
            if (page >= 0) {
                if (page != magPage) magImage = QImage();
                magPage = page;
                magPos = e->position();
                magnifying = true;
                setCursor(Qt::CrossCursor);
                update(magnifierRect().adjusted(-4, -4, 4, 4).toAlignedRect());
                return;
            }
        }
        QWidget::mousePressEvent(e);
    }

    /**
     * @brief Moves the magnifier or the laser pointer.
     *
     * @param e Event.
     */
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (autoHide) m_viewer->mouseNearTop(mapTo(m_viewer, e->position().toPoint()).y());
        if (magnifying) {
            const QRect old = magnifierRect().adjusted(-4, -4, 4, 4).toAlignedRect();
            const int page = pageAt(e->position());
            if (page >= 0 && page != magPage) {
                magPage = page;
                magImage = QImage();
            }
            magPos = e->position();
            update(old | magnifierRect().adjusted(-4, -4, 4, 4).toAlignedRect());
            return;
        }
        if (laser) {
            const QRect old = laserRect().adjusted(-2, -2, 2, 2).toAlignedRect();
            laserPos = e->position();
            laserVisible = true;
            update(old | laserRect().adjusted(-2, -2, 2, 2).toAlignedRect());
            return;
        }
        QWidget::mouseMoveEvent(e);
    }

    /**
     * @brief Closes the magnifier.
     *
     * @param e Event.
     */
    void mouseReleaseEvent(QMouseEvent *e) override
    {
        if (magnifying && e->button() == Qt::LeftButton) {
            magnifying = false;
            magImage = QImage();   // free the big rendering
            magPage = -1;
            setCursor(laser ? Qt::BlankCursor : Qt::ArrowCursor);
            update();
            return;
        }
        QWidget::mouseReleaseEvent(e);
    }

    /**
     * @brief Hides the laser pointer.
     *
     * @param e Event.
     */
    void leaveEvent(QEvent *e) override
    {
        if (laserVisible) {
            laserVisible = false;
            update(laserRect().adjusted(-2, -2, 2, 2).toAlignedRect());
        }
        QWidget::leaveEvent(e);
    }

    /**
     * @brief Jumps to the source.
     *
     * @param e Event.
     */
    void mouseDoubleClickEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton) jump(e->position());
    }

private:
    /**
     * @brief Asks the viewer for the source of a position.
     *
     * @param pos Position on the canvas.
     */
    void jump(const QPointF &pos)
    {
        const int page = pageAt(pos);
        if (page < 0) return;
        const QPointF pt = (pos - pageRects[page].topLeft()) / m_viewer->m_zoom;
        m_viewer->inverseSearch(page, pt);
    }

    /**
     * @brief Drops rendered pages far from the current one when more than 24 are kept.
     *
     * @param around Zero-based page to keep.
     */
    void trimCache(int around)
    {
        if (cache.size() <= 24) return;
        QList<int> keys = cache.keys();
        std::sort(keys.begin(), keys.end(), [around](int a, int b) { return std::abs(a - around) > std::abs(b - around); });
        for (int k = 0; k < keys.size() && cache.size() > 16; ++k) cache.remove(keys[k]);
    }

    PdfViewer *m_viewer;
};

// ---------------------------------------------------------------------------

PdfViewer::PdfViewer(QWidget *parent) : QWidget(parent)
{
    m_doc = new QPdfDocument(this);

    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);

    m_bar = new QWidget(this);
    auto *bar = new QHBoxLayout(m_bar);
    bar->setContentsMargins(6, 3, 6, 3);
    auto button = [this, bar](const QString &text, const QString &tip, std::function<void()> fn) {
        auto *b = new QToolButton;
        b->setText(text);
        b->setToolTip(tip);
        b->setAutoRaise(true);
        connect(b, &QToolButton::clicked, this, [fn]() { fn(); });
        bar->addWidget(b);
        return b;
    };
    m_pageBox = new QSpinBox;
    m_pageBox->setRange(1, 1);
    m_pageBox->setKeyboardTracking(false);
    m_pageCount = new QLabel("/ 0");
    m_zoomLabel = new QLabel;
    m_zoomLabel->setMinimumWidth(48);
    bar->addWidget(new QLabel(tr("Page")));
    bar->addWidget(m_pageBox);
    bar->addWidget(m_pageCount);
    bar->addSpacing(12);
    button("−", tr("Zoom out"), [this]() { setZoom(m_zoom / 1.2, false); });
    bar->addWidget(m_zoomLabel);
    button("+", tr("Zoom in"), [this]() { setZoom(m_zoom * 1.2, false); });
    button(tr("Fit Width"), tr("Fit the page width to the pane"), [this]() { setZoom(m_zoom, true); });
    button(tr("Fit Page"), tr("Fit the whole page in the pane"), [this]() {
        m_fitPage = true;
        m_fitWidth = false;
        const int page = currentPage();
        relayout();
        scrollToPage(page);
    });
    m_sizeLabel = new QLabel;
    m_sizeLabel->setStyleSheet("color: gray;");
    m_sizeLabel->setToolTip(tr("Size of the page shown"));
    bar->addSpacing(8);
    bar->addWidget(m_sizeLabel);
    bar->addStretch();
    m_laserButton = button("●", tr("Laser pointer (for presenting): the mouse becomes a bright dot"), [this]() {
        setLaser(m_laserButton->isChecked());
    });
    m_laserButton->setCheckable(true);
    button("↻", tr("Reload the PDF"), [this]() { reload(); });
    auto *hint = new QLabel(tr("Cmd-click or double-click → source · hold to magnify"));
    hint->setStyleSheet("color: gray;");
    hint->setMinimumWidth(1);   // cut off in a narrow pane rather than keeping the pane wide
    hint->setToolTip(hint->text());
    bar->addWidget(hint);
    lay->addWidget(m_bar);
    m_hideBar.setSingleShot(true);
    m_hideBar.setInterval(1200);
    connect(&m_hideBar, &QTimer::timeout, this, [this]() {
        if (m_autoHide && !m_bar->underMouse() && !m_bar->isAncestorOf(QApplication::focusWidget())) m_bar->hide();
        else if (m_autoHide) m_hideBar.start();
    });

    m_scroll = new QScrollArea;
    m_scroll->setWidgetResizable(false);
    m_scroll->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
    m_canvas = new PdfCanvas(this);
    m_canvas->setObjectName("pdfCanvas");
    m_scroll->setWidget(m_canvas);
    m_scroll->viewport()->installEventFilter(this);
    lay->addWidget(m_scroll, 1);

    m_canvas->highlightTimer.setSingleShot(true);
    m_canvas->highlightTimer.setInterval(3000);
    connect(&m_canvas->highlightTimer, &QTimer::timeout, this, [this]() {
        m_canvas->highlightPage = -1;
        m_canvas->update();
    });
    connect(m_pageBox, &QSpinBox::valueChanged, this, [this](int v) {
        if (v - 1 != currentPage()) scrollToPage(v - 1);
    });
    connect(m_scroll->verticalScrollBar(), &QScrollBar::valueChanged, this, &PdfViewer::updatePageLabel);
    connect(m_doc, &QPdfDocument::statusChanged, this, [this](QPdfDocument::Status s) {
        if (s == QPdfDocument::Status::Ready) relayout();
    });
    connect(&m_watch, &QTimer::timeout, this, [this]() {
        if (m_path.isEmpty() || !Prefs::flag(Prefs::PreviewAuto)) return;
        const QFileInfo fi(m_path);
        // reload once the file has changed and has not been touched for a second (build finished)
        if (fi.exists() && fi.size() > 0 && fi.lastModified() != m_loadedMtime
            && fi.lastModified().msecsTo(QDateTime::currentDateTime()) > 1000)
            load(m_path);
    });
    applyPreferences();
    connect(Preferences::instance(), &Preferences::changed, this, &PdfViewer::applyPreferences);
}

void PdfViewer::applyPreferences()
{
    // Auto-hiding toolbar: it floats over the top of the pages instead of taking room.
    const bool autoHide = Prefs::flag(Prefs::AutoHideBars);
    if (autoHide != m_autoHide) {
        m_autoHide = autoHide;
        auto *lay = static_cast<QVBoxLayout *>(layout());
        if (autoHide) {
            lay->removeWidget(m_bar);
            m_bar->setAutoFillBackground(true);
            m_bar->hide();
            placeBar();
        } else {
            m_bar->setAutoFillBackground(false);
            lay->insertWidget(0, m_bar);
            m_bar->show();
        }
        m_canvas->autoHide = autoHide;
        m_canvas->updateTracking();
        m_scroll->viewport()->setMouseTracking(autoHide);
    }
    m_canvas->update();
    m_border = Prefs::flag(Prefs::PdfBorder);
    m_shadow = Prefs::flag(Prefs::PdfShadow);
    const int every = Prefs::number(Prefs::PreviewEvery);
    if (every > 0) m_watch.start(every * 1000);
    else m_watch.stop();

    const QString mode = Prefs::text(Prefs::PdfScaleMode);
    const qreal scale = qBound(25, Prefs::number(Prefs::PreviewScale), 400) / 100.0;
    m_fitWidth = mode == "fitWidth";
    m_fitPage = mode == "fitPage";
    if (mode == "actual") m_zoom = logicalDpiX() / 72.0 * scale;   // 1 cm on paper = 1 cm on screen
    else if (mode == "screen") m_zoom = scale;                      // one pixel per point
    const int page = currentPage();
    relayout();
    scrollToPage(page);
    m_canvas->update();
}

PdfViewer::~PdfViewer() = default;

void PdfViewer::setLaser(bool on)
{
    m_canvas->setLaser(on);
    if (m_laserButton->isChecked() != on) m_laserButton->setChecked(on);
}

void PdfViewer::placeBar()
{
    if (!m_autoHide) return;
    m_bar->setGeometry(0, 0, width(), m_bar->sizeHint().height());
    m_bar->raise();
}

void PdfViewer::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    placeBar();
}

void PdfViewer::mouseNearTop(int y)
{
    if (!m_autoHide) return;
    if (y < 28) {
        if (!m_bar->isVisible()) {
            placeBar();
            m_bar->show();
        }
        m_hideBar.stop();
    } else if (m_bar->isVisible() && !m_hideBar.isActive()) {
        m_hideBar.start();
    }
}

bool PdfViewer::isLoaded() const
{
    return m_doc->status() == QPdfDocument::Status::Ready;
}

bool PdfViewer::load(const QString &pdfPath)
{
    QFile f(pdfPath);
    if (!f.open(QIODevice::ReadOnly)) {
        emit message(tr("Cannot open %1").arg(pdfPath));
        return false;
    }
    QByteArray bytes = f.readAll();
    if (bytes.isEmpty()) return false;

    // Remember where we were reading.
    const bool samePdf = (pdfPath == m_path) && isLoaded();
    const int page = samePdf ? currentPage() : 0;
    qreal offsetInPage = 0;
    if (samePdf && page >= 0 && page < m_canvas->pageRects.size())
        offsetInPage = (m_scroll->verticalScrollBar()->value() - m_canvas->pageRects[page].top()) / m_zoom;
    const int hScroll = m_scroll->horizontalScrollBar()->value();

    // Work from a private copy so a rebuild in progress can't disturb the view.
    m_doc->close();
    delete m_buffer;
    m_bytes = bytes;
    m_buffer = new QBuffer(&m_bytes, this);
    m_buffer->open(QIODevice::ReadOnly);
    m_doc->load(m_buffer);
    m_path = pdfPath;
    m_loadedMtime = QFileInfo(pdfPath).lastModified();
    if (!isLoaded()) {
        emit message(tr("Could not read %1").arg(QFileInfo(pdfPath).fileName()));
        return false;
    }
    relayout();
    if (samePdf) {
        scrollToPage(qMin(page, m_doc->pageCount() - 1), offsetInPage);
        m_scroll->horizontalScrollBar()->setValue(hScroll);
    } else {
        scrollToPage(0);
    }
    return true;
}

void PdfViewer::reload()
{
    if (!m_path.isEmpty()) load(m_path);
}

bool PdfViewer::eventFilter(QObject *obj, QEvent *ev)
{
    if (obj == m_scroll->viewport() && ev->type() == QEvent::MouseMove && m_autoHide)
        mouseNearTop(m_scroll->viewport()->mapTo(this, static_cast<QMouseEvent *>(ev)->position().toPoint()).y());
    if (obj == m_scroll->viewport() && ev->type() == QEvent::Resize && (m_fitWidth || m_fitPage) && isLoaded()) {
        const int page = currentPage();
        relayout();
        scrollToPage(page);
    }
    return QWidget::eventFilter(obj, ev);
}

void PdfViewer::relayout()
{
    if (!isLoaded()) return;
    if (m_fitWidth) {
        qreal maxW = 1;
        for (int i = 0; i < m_doc->pageCount(); ++i) maxW = qMax(maxW, m_doc->pagePointSize(i).width());
        m_zoom = qMax<qreal>(0.1, (m_scroll->viewport()->width() - 2 * kMargin) / maxW);
    } else if (m_fitPage) {
        qreal maxW = 1, maxH = 1;
        for (int i = 0; i < m_doc->pageCount(); ++i) {
            maxW = qMax(maxW, m_doc->pagePointSize(i).width());
            maxH = qMax(maxH, m_doc->pagePointSize(i).height());
        }
        m_zoom = qMax<qreal>(0.1, qMin((m_scroll->viewport()->width() - 2 * kMargin) / maxW,
                                       (m_scroll->viewport()->height() - 2 * kMargin) / maxH));
    }
    m_canvas->layoutPages(m_doc, m_zoom, m_scroll->viewport()->width());
    m_pageBox->setRange(1, qMax(1, m_doc->pageCount()));
    m_pageCount->setText(QString("/ %1").arg(m_doc->pageCount()));
    m_zoomLabel->setText(QString("%1%").arg(qRound(m_zoom * 100)));
    updatePageLabel();
}

void PdfViewer::setZoom(qreal pixelsPerPoint, bool fitWidth)
{
    const int page = currentPage();
    m_fitWidth = fitWidth;
    m_fitPage = false;
    m_zoom = qBound<qreal>(0.15, pixelsPerPoint, 8.0);
    relayout();
    scrollToPage(page);
}

int PdfViewer::currentPage() const
{
    const int y = m_scroll->verticalScrollBar()->value() + m_scroll->viewport()->height() / 3;
    for (int i = 0; i < m_canvas->pageRects.size(); ++i)
        if (m_canvas->pageRects[i].bottom() + kSpacing >= y) return i;
    return qMax(0, int(m_canvas->pageRects.size()) - 1);
}

void PdfViewer::scrollToPage(int page, qreal yPoints)
{
    if (page < 0 || page >= m_canvas->pageRects.size()) return;
    const QRectF r = m_canvas->pageRects[page];
    m_scroll->verticalScrollBar()->setValue(int(r.top() + yPoints * m_zoom) - (yPoints > 0 ? 0 : kMargin));
    updatePageLabel();
}

void PdfViewer::updatePageLabel()
{
    QSignalBlocker block(m_pageBox);
    m_pageBox->setValue(currentPage() + 1);
    if (!isLoaded()) { m_sizeLabel->clear(); return; }
    const QSizeF pt = m_doc->pagePointSize(currentPage());
    const bool inches = Prefs::text(Prefs::PdfUnit) == "in";
    const qreal f = inches ? 1.0 / 72.0 : 2.54 / 72.0;
    m_sizeLabel->setText(QString("%1 × %2 %3").arg(pt.width() * f, 0, 'f', 1).arg(pt.height() * f, 0, 'f', 1)
                             .arg(inches ? "in" : "cm"));
}

// ---------------------------------------------------------------------------
// SyncTeX

/**
 * @brief Reads the first record of synctex output.
 *
 * @param out Output with "Key:value" lines.
 * @return Key -> value.
 */
static QHash<QString, QString> parseSynctex(const QString &out)
{
    // Takes the first record of "Key:value" lines.
    QHash<QString, QString> rec;
    for (const QString &line : out.split('\n')) {
        const int c = line.indexOf(':');
        if (c <= 0) continue;
        const QString key = line.left(c).trimmed();
        if (!rec.contains(key)) rec.insert(key, line.mid(c + 1).trimmed());
    }
    return rec;
}

/**
 * @brief Runs the synctex program.
 *
 * @param args Arguments.
 * @param[out] error Reason of a failure.
 * @return Its output.
 */
static QString runSynctex(const QStringList &args, QString *error)
{
    const QString synctex = Prefs::findProgram("synctex");
    if (synctex.isEmpty()) {
        *error = QObject::tr("The synctex program was not found (it comes with MacTeX). Check MasterTex > Preferences > Build.");
        return {};
    }
    QProcess p;
    p.setProcessEnvironment(Prefs::environment());
    p.start(synctex, args);
    if (!p.waitForFinished(8000)) {
        *error = QObject::tr("synctex did not answer.");
        return {};
    }
    return QString::fromLocal8Bit(p.readAllStandardOutput());
}

void PdfViewer::inverseSearch(int page, const QPointF &pt)
{
    QString error;
    const QString out = runSynctex({"edit", "-o", QString("%1:%2:%3:%4").arg(page + 1)
                                                     .arg(pt.x(), 0, 'f', 2).arg(pt.y(), 0, 'f', 2).arg(m_path)},
                                   &error);
    if (!error.isEmpty()) { emit message(error); return; }
    const auto rec = parseSynctex(out);
    QString input = rec.value("Input");
    const int line = rec.value("Line").toInt();
    if (input.isEmpty() || line <= 0) {
        emit message(tr("No source position here. Was the PDF compiled with -synctex=1 (the default in MasterTex)?"));
        return;
    }
    if (QFileInfo(input).isRelative()) input = QFileInfo(m_path).absoluteDir().absoluteFilePath(input);
    input = DocumentManager::normalize(QDir::cleanPath(input));
    emit sourceRequested(input, line);
}

bool PdfViewer::forwardSearch(const QString &texFile, int line, int column)
{
    if (!isLoaded()) return false;
    QString error;
    const QString out = runSynctex({"view", "-i", QString("%1:%2:%3").arg(line).arg(qMax(0, column)).arg(texFile),
                                    "-o", m_path, "-d", QFileInfo(m_path).absolutePath()},
                                   &error);
    if (!error.isEmpty()) { emit message(error); return false; }
    const auto rec = parseSynctex(out);
    const int page = rec.value("Page").toInt() - 1;
    if (page < 0 || page >= m_doc->pageCount()) {
        emit message(tr("This line has no position in the PDF (recompile if you just changed it)."));
        return false;
    }
    const qreal h = rec.value("h").toDouble(), v = rec.value("v").toDouble();
    const qreal W = rec.value("W").toDouble(), H = rec.value("H").toDouble();
    QRectF box;
    if (W > 0 && H > 0) {
        box = QRectF(h, v - H, W, H);
    } else {
        const qreal y = rec.value("y").toDouble();
        box = QRectF(0, y - 10, m_doc->pagePointSize(page).width(), 13);
    }
    m_canvas->highlightPage = page;
    m_canvas->highlightRect = box;
    m_canvas->highlightTimer.start();
    // Put the spot about a third of the way down the pane.
    const QRectF r = m_canvas->pageRects[page];
    m_scroll->verticalScrollBar()->setValue(int(r.top() + box.top() * m_zoom - m_scroll->viewport()->height() / 3));
    m_scroll->ensureVisible(int(r.left() + box.center().x() * m_zoom), int(r.top() + box.center().y() * m_zoom), 40, 40);
    m_canvas->update();
    updatePageLabel();
    return true;
}
