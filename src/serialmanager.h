#pragma once

#include <QObject>
#include <QStringList>
#include <QTimer>

class SerialManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QStringList deviceList READ deviceList NOTIFY deviceListChanged)
    Q_PROPERTY(bool mockMode READ mockMode WRITE setMockMode NOTIFY mockModeChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)
    Q_PROPERTY(QString selectedDevice READ selectedDevice WRITE setSelectedDevice NOTIFY selectedDeviceChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString lastError READ lastError WRITE setLastError NOTIFY lastErrorChanged)

public:
    explicit SerialManager(QObject *parent = nullptr);

    QStringList deviceList() const;
    bool mockMode() const;
    bool connected() const;
    QString selectedDevice() const;
    QString status() const;
    QString lastError() const;

    void setMockMode(bool m);
    void setSelectedDevice(const QString &d);
    void setLastError(const QString &e);

    Q_INVOKABLE void refreshDevices();                        // 阶段1
    Q_INVOKABLE void openPort(const QString &vidPid, int baudRate);  // 阶段2
    Q_INVOKABLE void closePort();                             // 阶段3
    Q_INVOKABLE bool write(const QString &text);              // 阶段3

signals:
    void deviceListChanged();
    void mockModeChanged();
    void connectedChanged();
    void selectedDeviceChanged();
    void statusChanged();
    void lastErrorChanged();
    void dataReceived(const QString &text);   // → QML追加显示

protected:
    void timerEvent(QTimerEvent *ev) override;  // 读取轮询

private:
    QStringList m_devices;
    bool m_mock = false;
    bool m_connected = false;
    QString m_selected;
    QString m_status = "阶段1：点[刷新设备]获取串口列表";
    QString m_lastError;
    int m_readTimerId = 0;
};
