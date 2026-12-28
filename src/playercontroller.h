#ifndef PLAYERCONTROLLER_H
#define PLAYERCONTROLLER_H

#include <QObject>
#include <QImage>
#include "ffmpegdecoder.h"

class PlayerController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QImage currentFrame READ currentFrame NOTIFY frameChanged)
public:
    explicit PlayerController(QObject *parent = nullptr);

    // 原有
    Q_INVOKABLE void playStream(const QString &url);
    Q_INVOKABLE void stopStream();
    QImage currentFrame() const { return m_frame; }

    // 新增
    Q_INVOKABLE void startRecord(const QString &path);
    Q_INVOKABLE void stopRecord();
    Q_INVOKABLE bool capturePhoto();
    Q_INVOKABLE static QString defaultMediaDir();

signals:
    void statusChanged(const QString &status);
    void frameChanged();
    void photoSaved(const QString &path);
    void recordChanged(bool recording);

private:
    FFmpegDecoder m_decoder;
    QImage m_frame;
};

#endif // PLAYERCONTROLLER_H
