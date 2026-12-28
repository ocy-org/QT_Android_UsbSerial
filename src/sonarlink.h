#ifndef SONARLINK_H
#define SONARLINK_H

#include <QObject>
#include <QTcpSocket>
#include <QByteArray>

// 声纳数据通道：不做UDP发现！
// IP来自NetworkManager共用的心跳广播（discoveredUrl），
// 由QML在发现IP后调用useServer()，对服务端9001端口发起TCP连接，
// 按行接收JSON帧 {"type":"frame","frame":n,"beams":[...]}
class SonarLink : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool online READ online NOTIFY onlineChanged)
    Q_PROPERTY(QString serverAddr READ serverAddr NOTIFY onlineChanged)

public:
    explicit SonarLink(QObject *parent = nullptr);

    bool online() const { return m_online; }
    QString serverAddr() const { return m_serverAddr; }

    Q_INVOKABLE void useServer(const QString &ip, int port);  // 发现IP后由QML调用
    Q_INVOKABLE void disconnectNow();

signals:
    void onlineChanged();
    void frameReceived(int frameNo, const QVariantList &beams, const QVariantList &points);
    void logReceived(const QString &msg);

private slots:
    void onConnected();
    void onDisconnected();
    void onReadyRead();
    void onError(QAbstractSocket::SocketError err);

private:
    QTcpSocket *m_tcp = nullptr;
    QByteArray  m_rxBuffer;
    bool        m_online = false;
    QString     m_serverAddr;
};

#endif
