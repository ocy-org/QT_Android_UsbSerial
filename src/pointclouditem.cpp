#include "pointclouditem.h"
#include <QtMath>
#include <QRandomGenerator>
#include <QDebug>

PointCloudItem::PointCloudItem(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);       // ★ 没有它 updatePaintNode 永远不会被调用
    setFlag(ItemClipsChildrenToShape, true); // 绘制裁剪在自身矩形内
    connect(&m_simTimer, &QTimer::timeout, this, &PointCloudItem::onSimTick);
}

// ───────────────────── 属性 setter ─────────────────────
void PointCloudItem::setMaxRange(float v)
{
    if (qFuzzyCompare(m_maxRange, v)) return;
    m_maxRange = v;
    emit maxRangeChanged();
    update();
}

void PointCloudItem::setFanDeg(float v)
{
    if (qFuzzyCompare(m_fanDeg, v)) return;
    m_fanDeg = v;
    emit fanDegChanged();
    update();
}

// ───────────────────── 数据入口 ─────────────────────
void PointCloudItem::addPolarFrame(const QVector<float> &beams)
{
    if (beams.isEmpty()) return;
    if (m_testing) return;                // 自测优先，不与真实数据混画
    {
        QMutexLocker lock(&m_mutex);
        m_pending = beams;
        m_hasNew = true;
    }
    update();                             // ★ 必须调用，否则渲染线程不跑
}

void PointCloudItem::clear()
{
    {
        QMutexLocker lock(&m_mutex);
        m_pending.clear();
        m_hasNew = false;
    }
    update();
}

// ───────────────────── 自测控制 ─────────────────────
void PointCloudItem::startSelfTest()
{
    if (m_testing) return;
    m_testing = true;
    m_simT = 0.0;
    m_simTimer.start(100);                // 10 Hz
    emit testingChanged();
}

void PointCloudItem::stopSelfTest()
{
    if (!m_testing) return;
    m_testing = false;
    m_simTimer.stop();
    emit testingChanged();
    clear();
}

// 生成一帧模拟波束：海底弧线(~95m) + 两个游动目标(40m/60m) + 少量噪声
void PointCloudItem::buildSimFrame(QVector<float> &beams)
{
    m_simT += m_simTimer.interval() / 1000.0;
    const int N = m_beamCount;
    beams.resize(N);

    const float x1 = 0.35f + 0.06f * qSin(float(m_simT) * 0.4f);         // 目标1角位
    const float x2 = 0.62f + 0.05f * qSin(float(m_simT) * 0.25f + 2.0f); // 目标2角位

    for (int i = 0; i < N; ++i) {
        const float u = float(i) / (N - 1);                 // 0..1 波束角归一
        float d = 93.0f + 2.5f * qSin(u * 9.0f + float(m_simT) * 0.3f); // 海底

        if (qAbs(u - x1) < 0.03f)                           // 目标1：40m 附近
            d = qMin(d, 40.0f + 3.0f * qSin(u * 60.0f));
        if (qAbs(u - x2) < 0.035f)                          // 目标2：60m 附近
            d = qMin(d, 60.0f + 3.0f * qCos(u * 55.0f));

        // 少量随机噪声点（悬浮杂物）
        const float noise = float(QRandomGenerator::global()->bounded(1000)) / 1000.0f;
        if (noise > 0.985f)
            d = qMin(d, 10.0f + noise * 80.0f);

        beams[i] = d;
    }
}

void PointCloudItem::onSimTick()
{
    if (!m_testing) return;
    buildSimFrame(m_selfBeams);
    {
        QMutexLocker lock(&m_mutex);
        m_pending = m_selfBeams;
        m_hasNew = true;
    }
    update();
}

// ───────────────────── 伪彩色（jet 色带）─────────────────────
void PointCloudItem::jet(float t, float &r, float &g, float &b)
{
    t = qBound(0.0f, t, 1.0f);
    r = qBound(0.0f, 1.5f - qAbs(4.0f * t - 3.0f), 1.0f);
    g = qBound(0.0f, 1.5f - qAbs(4.0f * t - 2.0f), 1.0f);
    b = qBound(0.0f, 1.5f - qAbs(4.0f * t - 1.0f), 1.0f);
}

// ───────────────────── GPU 渲染 ─────────────────────
QSGNode *PointCloudItem::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *)
{
    PointCloudNode *node = static_cast<PointCloudNode *>(oldNode);
    if (!node) {
        node = new PointCloudNode;
        // 内置 ColoredPoint2D 布局：x,y(float) + r,g,b,a(ubyte)
        // 与 QSGVertexColorMaterial 逐字节精确匹配，零驱动兼容性问题
        node->setGeometry(new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(), 0));
        node->geometry()->setDrawingMode(QSGGeometry::DrawTriangles);
        node->setMaterial(&m_material);     // ★ 没有材质 = 永远不渲染
        node->setFlag(QSGNode::OwnsGeometry, true);
    }

    QMutexLocker lock(&m_mutex);
    if (!m_hasNew || m_pending.isEmpty())
        return node;                        // ★ 即使无数据也要返回 node
    m_hasNew = false;

    const int N = m_pending.size();
    const float w = width();
    const float h = height();
    if (w <= 1.0f || h <= 1.0f)
        return node;

    // 坐标系：底边中心为声纳原点，量程映射到可用高度
    const float ox = w * 0.5f;
    const float oy = h - 8.0f;
    const float scale = (h - 32.0f) / m_maxRange;         // 米 → 像素
    const float halfRad = qDegreesToRadians(m_fanDeg * 0.5f);
    // ★ 点径随面板宽度自适应：约等于波束角间隔的 60%
    const float s = qMax(1.5f, (w * 0.5f / float(N)) * 0.6f);

    // ① 先算出每个波束的屏幕坐标
    struct BeamPt { float px, py, dist; };
    QVector<BeamPt> bp(N);
    for (int i = 0; i < N; ++i) {
        bp[i].dist = qBound(0.0f, m_pending[i], m_maxRange);
        const float th = (-0.5f + float(i) / (N - 1)) * halfRad * 2.0f;
        bp[i].px = ox + bp[i].dist * qSin(th) * scale;
        bp[i].py = oy - bp[i].dist * qCos(th) * scale;
    }

    // ② 顶点预算：每波束 1 个方点(6) + 相邻波束 1 段连接带(12)
    const int total = (N + 2 * (N - 1)) * 6;
    QSGGeometry *geo = node->geometry();
    geo->allocate(total);
    QSGGeometry::ColoredPoint2D *v =
        static_cast<QSGGeometry::ColoredPoint2D *>(geo->vertexData());
    int vi = 0;

    // 沿方向把两点展开成四边形（两个三角形）
    auto putQuad = [&](float x0, float y0, float x1, float y1,
                       float half, quint8 r, quint8 g, quint8 b) {
        float dx = x1 - x0, dy = y1 - y0;
        const float len = qSqrt(dx * dx + dy * dy);
        if (len < 0.001f) { dx = 1.0f; dy = 0.0f; }
        else { dx /= len; dy /= len; }
        const float nx = -dy * half, ny = dx * half;
        const QSGGeometry::ColoredPoint2D q[4] = {
            { x0 + nx, y0 + ny, r, g, b, 255 }, { x1 + nx, y1 + ny, r, g, b, 255 },
            { x1 - nx, y1 - ny, r, g, b, 255 }, { x0 - nx, y0 - ny, r, g, b, 255 },
        };
        const int idx[6] = { 0, 1, 2, 0, 2, 3 };
        for (int k = 0; k < 6; ++k)
            v[vi++] = q[idx[k]];
    };

    // ③ 逐波束：自身方点 + 相邻连接带
    for (int i = 0; i < N; ++i) {
        const float atten = 1.0f - 0.5f * (bp[i].dist / m_maxRange);
        float rf, gf, bf;
        jet(atten, rf, gf, bf);
        const quint8 r = quint8(rf * 255.0f);
        const quint8 g = quint8(gf * 255.0f);
        const quint8 b = quint8(bf * 255.0f);

        // 每个波束自身的小方点
        putQuad(bp[i].px - s, bp[i].py - s, bp[i].px + s, bp[i].py + s, s, r, g, b);

        // ★ 相邻波束回波距离接近时补连接带（虚线弧 → 连续弧带）
        if (i > 0 && bp[i - 1].dist < m_maxRange && bp[i].dist < m_maxRange) {
            const float gap = qAbs(bp[i].dist - bp[i - 1].dist);
            if (gap < 6.0f)                     // 深度差<6m 才连接，避免横跨空洞
                putQuad(bp[i - 1].px, bp[i - 1].py, bp[i].px, bp[i].py,
                        s * 0.8f, r, g, b);
        }
    }

    lock.unlock();
    node->markDirty(QSGNode::DirtyGeometry);
    emit frameRendered(N);
    return node;
}

void PointCloudItem::geometryChange(const QRectF &newG, const QRectF &oldG)
{
    QQuickItem::geometryChange(newG, oldG);
    if (newG != oldG)
        update();
}
