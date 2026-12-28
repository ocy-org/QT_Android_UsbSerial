#include "waterfallitem.h"
#include <QPainter>
#include <QDebug>
#include <QtMath>

static inline double clamp01(double v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }

WaterfallItem::WaterfallItem(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    memset(m_cells, 0, sizeof(m_cells));
    initJet();
    setAntialiasing(false);
}

void WaterfallItem::initJet()
{
    // 与桌面SonarVisualizer观感对齐：暗蓝底 → 青 → 亮青白
    struct Stop { double t; int r, g, b; };
    const Stop stops[] = {
        { 0.00,   0,   0,  50 },   // 暗藏青（噪声底）
        { 0.30,   0,   0, 128 },   // 深蓝
        { 0.55,   0, 200, 255 },   // 青（鱼体）
        { 0.80, 100, 255, 255 },   // 浅青
        { 1.00, 255, 255, 255 },   // 白（最强回波）
    };
    const int n = 5;
    for (int i = 0; i < 256; ++i) {
        double t = i / 255.0;
        int s = 0;
        while (s < n - 2 && t > stops[s + 1].t) ++s;
        double f = (t - stops[s].t) / (stops[s + 1].t - stops[s].t);
        int r = int(stops[s].r + f * (stops[s + 1].r - stops[s].r));
        int g = int(stops[s].g + f * (stops[s + 1].g - stops[s].g));
        int b = int(stops[s].b + f * (stops[s + 1].b - stops[s].b));
        m_jet[i] = qRgb(r, g, b);
    }
}

void WaterfallItem::addFrame(const QVariantList &column)
{
    // 历史数据整体左移一列
    for (int x = 0; x < kCols - 1; ++x)
        memcpy(m_cells[x], m_cells[x + 1], sizeof(m_cells[0]));

    // 最右列写入新帧：row 0 = 0m（顶部），row kRows-1 = 100m
    for (int y = 0; y < kRows && y < column.size(); ++y)
        m_cells[kCols - 1][y] = clamp01(column.at(y).toDouble());

    if (!m_hasData) { m_hasData = true; emit hasDataChanged(); }
    ++m_frameCount;
    m_frameBase = m_frameCount - kCols;
    if (m_frameBase < 0) m_frameBase = 0;
    update();
}

void WaterfallItem::clear()
{
    memset(m_cells, 0, sizeof(m_cells));
    m_hasData = false;
    m_frameCount = 0;
    m_frameBase = 0;
    emit hasDataChanged();
    update();
}

void WaterfallItem::paint(QPainter *painter)
{
    const int w = int(width()), h = int(height());
    if (w <= 0 || h <= 0) return;

    // 坐标区留白：左70(Y刻度+轴名)、上40(X轴名)、下24、右12
    const int L = 70, T = 40, R = 12, B = 24;
    const int PW = w - L - R;
    const int PH = h - T - B;
    if (PW <= 0 || PH <= 0) return;

    // ── 瀑布数据（一个数据单元一块色块，无插值，与桌面QCPColorMap一致） ──
    painter->setRenderHint(QPainter::Antialiasing, false);
    const double cw = double(PW) / kCols;
    const double ch = double(PH) / kRows;
    for (int x = 0; x < kCols; ++x) {
        const int px0 = L + int(x * cw);
        const int pw  = qMax(1, int((x + 1) * cw) + L - px0);
        for (int y = 0; y < kRows; ++y) {
            const int py0 = T + int(y * ch);
            const int ph  = qMax(1, int((y + 1) * ch) + T - py0);
            const int idx = int(clamp01(m_cells[x][y]) * 255.0 + 0.5);
            painter->fillRect(px0, py0, pw, ph, QColor::fromRgb(m_jet[idx]));
        }
    }

    // ── 坐标系 ──
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(QPen(Qt::black, 1.5));
    painter->setFont(QFont("Microsoft YaHei", 10));
    painter->drawRect(L, T, PW, PH);                       // 轴框

    // Y轴刻度：0m顶部 → 100m底部，每20m一格
    for (int m = 0; m <= 100; m += 20) {
        int py = T + int(PH * m / 100.0);
        painter->drawLine(L - 6, py, L, py);
        painter->drawText(QRect(0, py - 10, L - 10, 20),
                          Qt::AlignRight | Qt::AlignVCenter, QString::number(m));
    }
    // Y轴名称（左侧竖排）
    painter->save();
    painter->translate(18, T + PH / 2);
    painter->rotate(-90);
    painter->drawText(QRect(-150, -14, 300, 28), Qt::AlignCenter, "距离 (米)");
    painter->restore();

    // X轴刻度：帧号（最新帧号在右端），共6个刻度
    const int ticks = 5;
    for (int i = 0; i <= ticks; ++i) {
        int px = L + int(PW * i / double(ticks));
        painter->drawLine(px, T + PH, px, T + PH + 6);
        int frameNo = m_frameBase + int(kCols * i / double(ticks));
        painter->drawText(QRect(px - 30, T + PH + 6, 60, 16),
                          Qt::AlignCenter, QString::number(frameNo));
    }
    // X轴名称（顶部）
    painter->drawText(QRect(L, 4, PW, 20), Qt::AlignCenter, "时间 (帧)");
}
