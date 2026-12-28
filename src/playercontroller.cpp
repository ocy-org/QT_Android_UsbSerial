#include "playercontroller.h"
#include <QStandardPaths>
#include <QDir>
#include <QDateTime>

PlayerController::PlayerController(QObject *parent)
    : QObject(parent)
{
    connect(&m_decoder, &FFmpegDecoder::statusChanged,
            this, &PlayerController::statusChanged);
    connect(&m_decoder, &FFmpegDecoder::frameReady,
            this, [this](const QImage &img){
                m_frame = img;
                emit frameChanged();
            });
    connect(&m_decoder, &FFmpegDecoder::photoSaved,
            this, &PlayerController::photoSaved);
    connect(&m_decoder, &FFmpegDecoder::recordChanged,
            this, &PlayerController::recordChanged);
    connect(&m_decoder, &FFmpegDecoder::recordError,
            this, [this](const QString &m){ emit statusChanged("录像错误: " + m); });
}

void PlayerController::playStream(const QString &url) { m_decoder.start(url); }
void PlayerController::stopStream()  { m_decoder.stop(); }

void PlayerController::startRecord(const QString &path) { m_decoder.startRecord(path); }
void PlayerController::stopRecord()  { m_decoder.stopRecord(); }

QString PlayerController::defaultMediaDir()
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (base.isEmpty())
        base = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    QDir d(base + "/media");
    if (!d.exists()) d.mkpath(".");
    return d.absolutePath();
}

bool PlayerController::capturePhoto()
{
    const QString path = defaultMediaDir()
        + QStringLiteral("/photo_%1.jpg")
              .arg(QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss"));
    return m_decoder.capturePhoto(path);
}
