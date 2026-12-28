#ifndef WATERFALLITEM_H
#define WATERFALLITEM_H

#include <QQuickPaintedItem>
#include <QVector>

class WaterfallItem : public QQuickPaintedItem
{
    Q_OBJECT
    Q_PROPERTY(bool hasData READ hasData NOTIFY hasDataChanged)
public:
    explicit WaterfallItem(QQuickItem *parent = nullptr);
    void paint(QPainter *painter) override;

    bool hasData() const { return m_hasData; }

    Q_INVOKABLE void addFrame(const QVariantList &column); // 一列=100个距离值
    Q_INVOKABLE void clear();

signals:
    void hasDataChanged();

private:
    static const int kRows = 100;
    static const int kCols = 100;

    double m_cells[kCols][kRows];
    QRgb   m_jet[256];
    bool   m_hasData = false;
    int    m_frameCount = 0;   // 调试用
    int m_frameBase = 0;   // X轴帧号起点

    void initJet();
};
#endif
