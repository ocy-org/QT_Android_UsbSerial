#ifndef NETWORKMANAGER_H
#define NETWORKMANAGER_H

#include <QObject>
#include <QString>
#include <QUdpSocket>
#include <QTimer>
#include <QElapsedTimer>

#if __has_include(<QtMqtt/QMqttClient>)
#include <QtMqtt/QMqttClient>
#define HAVE_QTMQTT 1
#else
#define HAVE_QTMQTT 0
#endif

class QWebSocket;

// 网络通信后端：WebSocket / MQTT 连接 + UDP 广播心跳检测下位机在线状态
class NetworkManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString lastError READ lastError WRITE setLastError NOTIFY lastErrorChanged)
    Q_PROPERTY(QString discoveredUrl READ discoveredUrl NOTIFY discoveredUrlChanged)
    Q_PROPERTY(bool serverOnline READ serverOnline NOTIFY serverOnlineChanged)   // ★ 心跳在线状态

public:
    explicit NetworkManager(QObject *parent = nullptr);

    bool connected() const { return m_connected; }
    QString status() const { return m_status; }
    QString lastError() const { return m_lastError; }
    QString discoveredUrl() const { return m_discoveredUrl; }
    bool serverOnline() const { return m_serverOnline; }

    Q_INVOKABLE void connectTo(const QString &protocol, const QString &address);
    Q_INVOKABLE void disconnectAll();
    Q_INVOKABLE void sendText(const QString &text);

signals:
    void connectedChanged();
    void statusChanged();
    void lastErrorChanged();
    void dataReceived(const QString &message);
    void discoveredUrlChanged();       // IP/地址变化时才触发
    void serverOnlineChanged();        // 在线 ↔ 离线切换时触发

private slots:
    void onWsConnected();
    void onWsDisconnected();
    void onWsTextReceived(const QString &msg);
    void onWsError();
    void onDiscoveryDatagram();
    void checkHeartbeat();             // ★ 定时检查心跳是否超时

private:
    void setStatus(const QString &s);
    void setLastError(const QString &e);
    void setConnected(bool c);
    void setServerOnline(bool on);

    QWebSocket *m_ws = nullptr;
    QUdpSocket *m_udp = nullptr;
    QTimer *m_hbTimer = nullptr;          // ★ 心跳检查定时器
    QElapsedTimer m_lastSeen;             // ★ 距上次收到广播的时间
    bool m_everSeen = false;              // ★ 是否收到过广播
    QString m_discoveredUrl;
    bool m_serverOnline = false;

#if HAVE_QTMQTT
    QMqttClient *m_mqtt = nullptr;
    QMqttSubscription *m_sub = nullptr;
#endif

    bool m_connected = false;
    QString m_status;
    QString m_lastError;
};

#endif
