#include "selftestsource.h"
#include <QRandomGenerator>
#include <QtMath>

SelfTestSource::SelfTestSource(QObject *parent) : QObject(parent)
{
    m_timer.setInterval(100);             // 与桌面版 m_simTimer->start(100) 一致
    connect(&m_timer, &QTimer::timeout, this, &SelfTestSource::stepSim);
    // initFish() 原样移植
    m_fishList.append({ 0.0f, 10.0f, 30.0f, 4.0f });   // 鱼1: 20~40m
    m_fishList.append({ 1.5f, 10.0f, 60.0f, 4.0f });   // 鱼2: 50~70m
}

void SelfTestSource::start() { m_timer.start(); if (!m_running){m_running=true; emit runningChanged();} }
void SelfTestSource::stop()  { m_timer.stop();  if (m_running){m_running=false; emit runningChanged();} }

void SelfTestSource::stepSim()
{
    QVariantList col;                                     // 100个距离单元
    for (int y = 0; y < 100; ++y)
        col << double(QRandomGenerator::global()->bounded(0.05));  // 环境噪声

    int seabedRow = int(m_seabedRange / kMaxRange * 100);
    col[seabedRow] = 0.8 + QRandomGenerator::global()->bounded(0.12); // 海底95m

    for (FishT &fish : m_fishList) {
        fish.sinePhase += 0.05f;                          // 与桌面版同式
        float distance = fish.sineBaseDist + fish.sineAmp * qSin(fish.sinePhase);
        int centerRow  = int(distance / kMaxRange * 100);
        int lengthRows = qMax(4, int(fish.length / kMaxRange * 100));
        float atten = 1.0f - (distance / kMaxRange) * 0.5f;
        for (int y = centerRow - lengthRows/2; y < centerRow + lengthRows/2; ++y)
            if (y >= 0 && y < 100)
                col[y] = qBound(0.0, col[y].toDouble() + 0.9 * atten, 1.0);
    }
    emit frameReady(col);
}
