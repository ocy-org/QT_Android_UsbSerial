#ifndef FFMPEGDECODER_H
#define FFMPEGDECODER_H

#include <QObject>
#include <QImage>
#include <QMutex>
#include <QString>
#include <atomic>
#include <mutex>

class QThread;

class FFmpegDecoder : public QObject
{
    Q_OBJECT
public:
    explicit FFmpegDecoder(QObject *parent = nullptr);
    ~FFmpegDecoder() override;

    // 原有功能：播放/停止（url 支持 rtsp:// 与 rtmp://）
    Q_INVOKABLE void start(const QString &url);
    Q_INVOKABLE void stop();

    // 拍照 / 录像
    Q_INVOKABLE void startRecord(const QString &path);
    Q_INVOKABLE void stopRecord();
    Q_INVOKABLE bool capturePhoto(const QString &path);
    Q_INVOKABLE bool recording() const { return m_recording; }

signals:
    void frameReady(const QImage &img);
    void statusChanged(const QString &status);
    void recordChanged(bool recording);
    void photoSaved(const QString &path);
    void recordError(const QString &msg);

private:
    void run(const QString &url);

    QThread *m_worker = nullptr;
    std::atomic<bool> m_running{false};
    std::atomic<bool> m_recording{false};

    QMutex m_ctlMtx;                 // 保护录制路径与最新帧
    QString m_pendingRecordPath;
    QImage m_lastFrame;

    std::once_flag m_netInitOnce;    // ★ 网络模块只初始化一次
    std::mutex m_runMtx;             // ★ 防止两个 run() 同时跑
};

#endif // FFMPEGDECODER_H
