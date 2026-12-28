#ifndef SELFTESTSOURCE_H
#define SELFTESTSOURCE_H
#include <QObject>
#include <QTimer>
#include <QVariantList>

struct FishT { float sinePhase; float sineAmp; float sineBaseDist; float length; };

class SelfTestSource : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
public:
    explicit SelfTestSource(QObject *parent = nullptr);
    bool running() const { return m_running; }
    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
signals:
    void frameReady(const QVariantList &column);
    void runningChanged();
private slots:
    void stepSim();                       // 与桌面版同名同算法
private:
    QTimer m_timer;
    QVector<FishT> m_fishList;
    bool m_running = false;
    static constexpr float kMaxRange = 100.0f;
    float m_seabedRange = 95.0f;
};
#endif
