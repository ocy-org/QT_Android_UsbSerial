#ifndef POINTCLOUDITEM_H
#define POINTCLOUDITEM_H

#include <QQuickItem>
#include <QSGGeometryNode>
#include <QSGVertexColorMaterial>
#include <QMutex>
#include <QTimer>
#include <QVector>

class PointCloudNode : public QSGGeometryNode
{
public:
    PointCloudNode() = default;
};

class PointCloudItem : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(bool testing READ testing NOTIFY testingChanged)
    Q_PROPERTY(float maxRange READ maxRange WRITE setMaxRange NOTIFY maxRangeChanged)
    Q_PROPERTY(float fanDeg READ fanDeg WRITE setFanDeg NOTIFY fanDegChanged)

public:
    explicit PointCloudItem(QQuickItem *parent = nullptr);

    bool testing() const { return m_testing; }
    float maxRange() const { return m_maxRange; }
    float fanDeg() const { return m_fanDeg; }

    void setMaxRange(float v);
    void setFanDeg(float v);

    Q_INVOKABLE void startSelfTest();
    Q_INVOKABLE void stopSelfTest();
    Q_INVOKABLE void clear();
    Q_INVOKABLE void addPolarFrame(const QVector<float> &beams);  // beams[k]=波束距离(米)

signals:
    void testingChanged();
    void maxRangeChanged();
    void fanDegChanged();
    void frameRendered(int beamCount);    // 渲染线程发回 UI 的波束数

protected:
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private slots:
    void onSimTick();                     // 自测定时器：生成一帧模拟波束

private:
    void buildSimFrame(QVector<float> &beams);   // 海底弧线 + 两个游动目标
    static void jet(float t, float &r, float &g, float &b); // 伪彩色

    QSGVertexColorMaterial m_material;    // 渲染线程侧材质（匹配 ColoredPoint2D）

    QMutex m_mutex;                       // UI线程 ↔ 渲染线程 数据交接
    QVector<float> m_pending;             // 待渲染波束距离（米）
    bool m_hasNew = false;

    bool m_testing = false;
    float m_maxRange = 100.0f;            // 量程（米）
    float m_fanDeg = 120.0f;              // 扇区总角度（±fanDeg/2）

    QTimer m_simTimer;                    // 自测模拟
    qreal m_simT = 0.0;                   // 模拟时钟（秒）
    QVector<float> m_selfBeams;           // 自测当前帧
    int m_beamCount = 512;                // ★ 每帧波束数（120 → 512）
};

#endif // POINTCLOUDITEM_H
