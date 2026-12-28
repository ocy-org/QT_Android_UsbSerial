#include "videoitem.h"
#include <QPainter>

VideoItem::VideoItem(QQuickItem *parent) : QQuickPaintedItem(parent) {
    setRenderTarget(QQuickPaintedItem::FramebufferObject); // GPU 合成，流畅
}

void VideoItem::setFrame(const QImage &img) {
    if (img.isNull()) return;
    m_frame = img;
    update();          // 触发重绘
    emit frameChanged();
}

void VideoItem::paint(QPainter *p) {
    p->fillRect(boundingRect(), Qt::black);
    if (m_frame.isNull()) return;
    // 保持宽高比居中绘制
    QSizeF s = boundingRect().size();
    qreal ratio = qMin(s.width() / m_frame.width(), s.height() / m_frame.height());
    QSizeF dst(m_frame.width() * ratio, m_frame.height() * ratio);
    QPointF off((s.width() - dst.width()) / 2, (s.height() - dst.height()) / 2);
    p->drawImage(QRectF(off, dst), m_frame);
}
