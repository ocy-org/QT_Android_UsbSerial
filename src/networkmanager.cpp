#include "networkmanager.h"
#include <QWebSocket>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkDatagram>

// 心跳判定参数：服务端每2秒广播一次，6秒收不到判定离线（容忍丢3包）
static const int HEARTBEAT_TIMEOUT_MS = 6000;

NetworkManager::NetworkManager(QObject *parent)
    : QObject(parent)
{
    m_ws = new QWebSocket(QStringLiteral("QtRovApp"), QWebSocketProtocol::Version13, this);
    connect(m_ws, &QWebSocket::connected, this, &NetworkManager::onWsConnected);
    connect(m_ws, &QWebSocket::disconnected, this, &NetworkManager::onWsDisconnected);
    connect(m_ws, &QWebSocket::textMessageReceived, this, &NetworkManager::onWsTextReceived);
    connect(m_ws, &QWebSocket::errorOccurred, this, &NetworkManager::onWsError);

    // ==================== UDP 广播监听（心跳 + 地址发现） ====================
    m_udp = new QUdpSocket(this);
    if (m_udp->bind(45454, QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint)) {
        connect(m_udp, &QUdpSocket::readyRead, this, &NetworkManager::onDiscoveryDatagram);
        setStatus(QStringLiteral("监听UDP心跳中(45454)，等待下位机广播..."));
    } else {
        setStatus(QStringLiteral("UDP监听不可用(45454被占用)，请手动输入地址"));
    }

    // ★ 心跳检查定时器：每1秒检查一次距上次广播是否超过6秒
    m_hbTimer = new QTimer(this);
    m_hbTimer->setInterval(1000);
    connect(m_hbTimer, &QTimer::timeout, this, &NetworkManager::checkHeartbeat);
    m_hbTimer->start();

#if HAVE_QTMQTT
    m_mqtt = new QMqttClient(this);
    connect(m_mqtt, &QMqttClient::stateChanged, this, [this](QMqttClient::ClientState s) {
        switch (s) {
        case QMqttClient::Connected:
            m_sub = m_mqtt->subscribe(QStringLiteral("sensors/data"), 0);
            setStatus(m_sub ? QStringLiteral("MQTT已连接，已订阅 sensors/data")
                            : QStringLiteral("MQTT已连接，订阅失败"));
            setConnected(true);
            break;
        case QMqttClient::Disconnected:
            m_sub = nullptr;
            setStatus(QStringLiteral("MQTT已断开"));
            setConnected(false);
            break;
        case QMqttClient::Connecting:
            setStatus(QStringLiteral("正在连接MQTT服务器..."));
            break;
        default: break;
        }
    });
    connect(m_mqtt, &QMqttClient::messageReceived, this,
            [this](const QByteArray &msg, const QMqttTopicName &) {
                emit dataReceived(QString::fromUtf8(msg));
            });
    connect(m_mqtt, &QMqttClient::errorChanged, this, [this](QMqttClient::ClientError err) {
        if (err != QMqttClient::NoError)
            setLastError(QStringLiteral("MQTT错误码: %1").arg(static_cast<int>(err)));
    });
#endif
}

void NetworkManager::onDiscoveryDatagram()
{
    while (m_udp->hasPendingDatagrams()) {
        QByteArray datagram;
        datagram.resize(m_udp->pendingDatagramSize());
        m_udp->readDatagram(datagram.data(), datagram.size());

        QJsonDocument doc = QJsonDocument::fromJson(datagram);
        if (!doc.isObject()) continue;

        QJsonObject obj = doc.object();
        if (obj["type"].toString() != "sensor_server") continue;

        QString url = obj["ws_url"].toString();
        if (url.isEmpty()) continue;

        // ★ 心跳：每次收到合法广播都刷新时间戳
        if (!m_everSeen || m_lastSeen.elapsed() > HEARTBEAT_TIMEOUT_MS) {
            // 之前是离线（或首次收到），恢复在线
            m_everSeen = true;
            m_lastSeen.restart();
            setServerOnline(true);
        } else {
            m_lastSeen.restart();
        }

        // ★ IP 变化才更新界面（discoveredUrl 变化才发信号）
        if (url != m_discoveredUrl) {
            m_discoveredUrl = url;
            setStatus(QStringLiteral("发现服务器心跳: ") + url);
            emit discoveredUrlChanged();
        }
    }
}

void NetworkManager::checkHeartbeat()
{
    if (m_everSeen && m_lastSeen.elapsed() > HEARTBEAT_TIMEOUT_MS)
        setServerOnline(false);   // 超时 → 离线（setServerOnline内部去重）
}

void NetworkManager::setServerOnline(bool on)
{
    if (m_serverOnline == on) return;   // 状态不变不发信号（去抖）
    m_serverOnline = on;
    setStatus(on ? QStringLiteral("下位机在线")
                 : QStringLiteral("下位机离线（心跳超时）"));
    emit serverOnlineChanged();
}

void NetworkManager::setStatus(const QString &s)
{
    if (m_status == s) return;
    m_status = s;
    emit statusChanged();
}

void NetworkManager::setLastError(const QString &e)
{
    if (m_lastError == e) return;
    m_lastError = e;
    emit lastErrorChanged();
}

void NetworkManager::setConnected(bool c)
{
    if (m_connected == c) return;
    m_connected = c;
    emit connectedChanged();
}

void NetworkManager::connectTo(const QString &protocol, const QString &address)
{
    setLastError(QString());
    const QString addr = address.trimmed();
    if (addr.isEmpty()) { setLastError(QStringLiteral("地址不能为空")); return; }

#if HAVE_QTMQTT
    if (protocol.compare(QStringLiteral("MQTT"), Qt::CaseInsensitive) == 0) {
        QString host = addr;
        host.remove("ws://").remove("wss://").remove("mqtt://");
        quint16 port = 1883;
        int colon = host.indexOf(':');
        if (colon > 0) {
            port = static_cast<quint16>(host.mid(colon + 1).toInt());
            host = host.left(colon);
        }
        m_mqtt->setHostname(host);
        m_mqtt->setPort(port);
        m_mqtt->connectToHost();
        return;
    }
#endif

    QString url = addr;
    if (!url.startsWith("ws://") && !url.startsWith("wss://"))
        url = "ws://" + url;
    if (m_ws->state() != QAbstractSocket::UnconnectedState)
        m_ws->abort();
    setStatus(QStringLiteral("正在连接 %1 ...").arg(url));
    m_ws->open(QUrl(url));
}

void NetworkManager::disconnectAll()
{
#if HAVE_QTMQTT
    if (m_sub) { m_sub->unsubscribe(); m_sub = nullptr; }
    if (m_mqtt && m_mqtt->state() != QMqttClient::Disconnected)
        m_mqtt->disconnectFromHost();
#endif
    if (m_ws->state() != QAbstractSocket::UnconnectedState)
        m_ws->close();
}

void NetworkManager::sendText(const QString &text)
{
    if (m_ws->state() == QAbstractSocket::ConnectedState)
        m_ws->sendTextMessage(text);
}

void NetworkManager::onWsConnected()
{
    setStatus(QStringLiteral("WebSocket已连接 ") + m_ws->requestUrl().toString());
    setConnected(true);
}

void NetworkManager::onWsDisconnected()
{
    setStatus(QStringLiteral("WebSocket已断开"));
    setConnected(false);
}

void NetworkManager::onWsTextReceived(const QString &msg) { emit dataReceived(msg); }

void NetworkManager::onWsError() { setLastError(m_ws->errorString()); }
