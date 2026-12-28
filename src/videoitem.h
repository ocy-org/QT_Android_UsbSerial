#ifndef VIDEOITEM_H
#define VIDEOITEM_H

#include <QQuickPaintedItem>
#include <QImage>

class VideoItem : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(QImage frame READ frame WRITE setFrame NOTIFY frameChanged)
public:
    explicit VideoItem(QQuickItem *parent = nullptr);
    void paint(QPainter *p) override;

    QImage frame() const { return m_frame; }
    void setFrame(const QImage &img);

signals:
    void frameChanged();

private:
    QImage m_frame;
};

#endif
