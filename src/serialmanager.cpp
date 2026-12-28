#include "serialmanager.h"
#include <QJniObject>
#include <QJniEnvironment>
#include <QTimerEvent>
#include <QDebug>

SerialManager::SerialManager(QObject *parent) : QObject(parent)
{
    // 读取轮询定时器（阶段3）
    m_readTimerId = startTimer(50);
}

// ================= 属性getter =================
QStringList SerialManager::deviceList() const { return m_devices; }
bool SerialManager::mockMode() const         { return m_mock; }
bool SerialManager::connected() const        { return m_connected; }
QString SerialManager::selectedDevice() const{ return m_selected; }
QString SerialManager::status() const        { return m_status; }
QString SerialManager::lastError() const     { return m_lastError; }

void SerialManager::setMockMode(bool m)
{
    if (m == m_mock) return;
    m_mock = m;
    QJniObject::callStaticMethod<void>(
        "com/example/quserial/UsbSerialHelper",
        "setMockMode", "(Z)V", (jboolean)m);
    refreshDevices();               // 切换后立即刷新
    emit mockModeChanged();
}

void SerialManager::setSelectedDevice(const QString &d)
{
    if (d == m_selected) return;
    m_selected = d;
    emit selectedDeviceChanged();
}

void SerialManager::setLastError(const QString &e)
{
    if (e == m_lastError) return;
    m_lastError = e;
    emit lastErrorChanged();
}

// ================= 阶段1：枚举 =================
void SerialManager::refreshDevices()
{
    QJniEnvironment env;   // ← 已改（第1处）

    QJniObject arr = QJniObject::callStaticObjectMethod(
        "com/example/quserial/UsbSerialHelper",
        "getDevices", "()[Ljava/lang/String;");

    m_devices.clear();
    if (arr.isValid()) {
        jobjectArray ja = arr.object<jobjectArray>();
        const int n = env->GetArrayLength(ja);
        for (int i = 0; i < n; ++i) {
            jstring js = (jstring)env->GetObjectArrayElement(ja, i);
            const char *cs = env->GetStringUTFChars(js, nullptr);
            m_devices << QString::fromUtf8(cs);
            env->ReleaseStringUTFChars(js, cs);
            env->DeleteLocalRef(js);
        }
    }

    // ★ BUG修复：校验当前选中项是否还存在于新列表中
    //   之前只在 m_selected 为空时才赋值，导致切换Mock/真实模式后
    //   残留的旧选中不会被清理，"打开串口"按钮一直可点
    if (m_devices.contains(m_selected)) {
        // 选中项仍有效，保留不动
    } else if (!m_devices.isEmpty()) {
        m_selected = m_devices.first();   // 自动改选第一个设备
    } else {
        m_selected.clear();               // 列表为空，清空选中
    }
    emit selectedDeviceChanged();
    m_status = QString("共%1个设备").arg(m_devices.size());
    //m_status = QString("共%1个设备，Mock=%2")
    //               .arg(m_devices.size()).arg(m_mock ? "开" : "关");
    emit deviceListChanged();
    emit statusChanged();
}

// ================= 阶段2：打开（异常分级）=================
void SerialManager::openPort(const QString &vidPid, int baudRate)
{
    setLastError("");

    QJniObject::callStaticMethod<void>(
        "com/example/quserial/UsbSerialHelper",
        "requestPermission", "(Ljava/lang/String;)V",
        QJniObject::fromString(vidPid).object<jstring>());

    QJniObject r = QJniObject::callStaticObjectMethod(
        "com/example/quserial/UsbSerialHelper",
        "openPort", "(Ljava/lang/String;I)Ljava/lang/String;",
        QJniObject::fromString(vidPid).object<jstring>(),
        (jint)baudRate);

    const QString res = r.toString();
    const QStringList parts = res.split('|');
    const QString code   = parts.value(0);
    const QString detail = parts.value(1);

    if (code == "OK") {
        m_connected = true;
        m_status = QString("已打开 %1 @ %2").arg(vidPid).arg(baudRate);
        emit connectedChanged();
        emit statusChanged();
    } else {
        m_connected = false;
        emit connectedChanged();
        setLastError(QString("[%1] %2").arg(code, detail));
    }
}

void SerialManager::closePort()
{
    QJniObject::callStaticMethod<void>(
        "com/example/quserial/UsbSerialHelper", "close", "()V");
    m_connected = false;
    m_status = "串口已关闭";
    emit connectedChanged();
    emit statusChanged();
}

// ================= 阶段3：写 =================
bool SerialManager::write(const QString &text)
{
    if (text.isEmpty()) return false;
    return QJniObject::callStaticMethod<jboolean>(
        "com/example/quserial/UsbSerialHelper",
        "writeText", "(Ljava/lang/String;)Z",
        QJniObject::fromString(text).object<jstring>());
}

// ================= 阶段3：读（50ms轮询）=================
void SerialManager::timerEvent(QTimerEvent *ev)
{
    if (ev->timerId() != m_readTimerId || !m_connected) return;

    QJniEnvironment env;   // ← 已改（第2处）

    QJniObject r = QJniObject::callStaticObjectMethod(
        "com/example/quserial/UsbSerialHelper",
        "read", "(I)[B", (jint)100);

    if (r.isValid()) {
        jbyteArray ja = r.object<jbyteArray>();
        const int n = env->GetArrayLength(ja);
        if (n > 0) {
            jbyte *b = env->GetByteArrayElements(ja, nullptr);
            const QString text = QString::fromUtf8((char*)b, n);
            env->ReleaseByteArrayElements(ja, b, JNI_ABORT);
            emit dataReceived(text);
        }
    }
}
