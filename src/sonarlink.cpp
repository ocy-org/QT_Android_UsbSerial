#include "sonarlink.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QDebug>

SonarLink::SonarLink(QObject *parent)
    : QObject(parent)
{
    m_tcp = new QTcpSocket(this);
    connect(m_tcp, &QTcpSocket::connected,    this, &SonarLink::onConnected);
    connect(m_tcp, &QTcpSocket::disconnected, this, &SonarLink::onDisconnected);
    connect(m_tcp, &QTcpSocket::readyRead,    this, &SonarLink::onReadyRead);
    connect(m_tcp, SIGNAL(errorOccurred(QAbstractSocket::SocketError)),
            this, SLOT(onError(QAbstractSocket::SocketError)));
}

void SonarLink::useServer(const QString &ip, int port)
{
    if (ip.isEmpty()) return;
    if (m_tcp->state() == QAbstractSocket::ConnectedState) return;  // 已连上不重复连

    m_serverAddr = ip + ":" + QString::number(port);
    emit logReceived("正在连接声纳数据通道 " + m_serverAddr + " …");
    m_tcp->abort();
    m_tcp->connectToHost(ip, quint16(port));
}

void SonarLink::disconnectNow()
{
    m_tcp->abort();
}

void SonarLink::onConnected()
{
    if (!m_online) { m_online = true; emit onlineChanged(); }
    emit logReceived("声纳数据通道已连接，等待推帧…");
}

void SonarLink::onDisconnected()
{
    if (m_online) { m_online = false; emit onlineChanged(); }
    m_rxBuffer.clear();
    emit logReceived("声纳数据通道断开");
}

void SonarLink::onError(QAbstractSocket::SocketError err)
{
    Q_UNUSED(err)
    if (m_online) { m_online = false; emit onlineChanged(); }
    emit logReceived("声纳通道TCP错误: " + m_tcp->errorString());
}

void SonarLink::onReadyRead()
{
    m_rxBuffer.append(m_tcp->readAll());

    // 调试日志（链路打通后可删）
    qDebug() << "[SONAR RX]" << m_rxBuffer.size() << "B"
             << QString::fromUtf8(m_rxBuffer.left(120));

    // 按'\n'拆帧，每帧一个JSON行
    while (true) {
        const int idx = m_rxBuffer.indexOf('\n');
        if (idx < 0) break;

        const QByteArray line = m_rxBuffer.left(idx);
        m_rxBuffer.remove(0, idx + 1);
        if (line.trimmed().isEmpty()) continue;

        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(line, &err);
        if (err.error != QJsonParseError::NoError) {
            qDebug() << "[SONAR RX] JSON错误:" << err.errorString();
            continue;
        }

        const QJsonObject obj = doc.object();
        if (obj.value("type").toString() == "frame") {
            QVariantList beams;
            const QJsonValue bv = obj.value("beams");
            if (bv.isArray()) {
                const QJsonArray arr = bv.toArray();
                for (const QJsonValue &v : arr)
                    beams.append(v.toDouble());
            }
            // 模拟端字段是"frame"，兼容"frameNo"
            const int frameNo = obj.contains("frameNo")
                                ? obj.value("frameNo").toInt()
                                : obj.value("frame").toInt();
            emit frameReceived(frameNo, beams, QVariantList());
        }
    }
}
