#include "serialmanager.h"
#include <QJniObject>
#include <QJniEnvironment>
#include <QTimerEvent>
#include <QDebug>

SerialManager::SerialManager(QObject *parent)
    : QObject(parent)
{
    // 读取轮询定时器（阶段3，50ms一次）
    m_readTimerId = startTimer(50);
}

// ================= 属性 getter =================
QStringList SerialManager::deviceList() const { return m_devices; }
bool SerialManager::mockMode() const { return m_mock; }
bool SerialManager::connected() const { return m_connected; }
QString SerialManager::selectedDevice() const { return m_selected; }
QString SerialManager::status() const { return m_status; }
QString SerialManager::lastError() const { return m_lastError; }

// ================= 属性 setter =================
void SerialManager::setMockMode(bool m)
{
    if (m == m_mock) return;
    m_mock = m;

    QJniObject::callStaticMethod<void>(
        "com/example/quserial/UsbSerialHelper",
        "setMockMode", "(Z)V", (jboolean)m);

    refreshDevices();               // 切换后立即刷新设备列表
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

// ================= 阶段1：设备枚举 =================
void SerialManager::refreshDevices()
{
    QJniEnvironment env;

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
            m_devices << QString::fromUtf8(cs);   // 这里是设备名字符串，UTF-8安全
            env->ReleaseStringUTFChars(js, cs);
            env->DeleteLocalRef(js);
        }
    }

    // 校验当前选中项是否还存在于新列表中
    if (m_devices.contains(m_selected)) {
        // 选中项仍有效，保留不动
    } else if (!m_devices.isEmpty()) {
        m_selected = m_devices.first();
    } else {
        m_selected.clear();
    }
    emit selectedDeviceChanged();

    m_status = QString("共%1个设备").arg(m_devices.size());
    emit deviceListChanged();
    emit statusChanged();
}

// ================= 阶段2：打开串口（异常分级）=================
void SerialManager::openPort(const QString &vidPid, int baudRate)
{
    setLastError("");

    // 先申请权限（异步，若未授权系统会弹窗；已授权则无感）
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
    const QString code = parts.value(0);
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
        m_status = "打开失败: " + code;
        emit statusChanged();
    }
}

void SerialManager::closePort()
{
    QJniObject::callStaticMethod<void>(
        "com/example/quserial/UsbSerialHelper",
        "close", "()V");

    m_connected = false;
    m_status = "串口已关闭";
    emit connectedChanged();
    emit statusChanged();
}

// ================= 阶段3：写（HEX文本 → Java writeText 还原二进制）=================
bool SerialManager::write(const QString &hexText)
{
    if (hexText.isEmpty()) return false;

    // HEX文本直接透传，Java侧 writeText 内部：
    //   去掉所有非hex字符 → 两两一组还原为原始字节 → port.write()
    // 绝不在C++/Java之间传二进制字符串，避免UTF-8编码破坏数据
    return QJniObject::callStaticMethod<jboolean>(
        "com/example/quserial/UsbSerialHelper",
        "writeText", "(Ljava/lang/String;)Z",
        QJniObject::fromString(hexText).object<jstring>());
}

// ================= 阶段3：读（50ms轮询）=================
// ★ 核心修复：Java返回的已经是"A5 5A 11 02 ..."HEX文本（ISO-8859-1字节），
//   这里必须用 fromLatin1 转字符串。之前的 fromUtf8 会把内容当UTF-8解码——
//   虽然现在是纯ASCII不会出错，但这是双保险，防止有人把Java改回返回原始字节。
void SerialManager::timerEvent(QTimerEvent *ev)
{
    if (ev->timerId() != m_readTimerId || !m_connected) return;

    QJniEnvironment env;

    QJniObject r = QJniObject::callStaticObjectMethod(
        "com/example/quserial/UsbSerialHelper",
        "read", "(I)[B", (jint)100);

    if (r.isValid()) {
        jbyteArray ja = r.object<jbyteArray>();
        const int n = env->GetArrayLength(ja);
        if (n > 0) {
            jbyte *b = env->GetByteArrayElements(ja, nullptr);

            // HEX文本："A5 5A ..." —— fromLatin1 逐字节保留，绝不损坏
            const QString hex = QString::fromLatin1((const char *)b, n);
            env->ReleaseByteArrayElements(ja, b, JNI_ABORT);

            if (m_mock) {
                // 模拟模式：忽略真实串口数据（如需可在此注入测试帧）
                return;
            }

            emit dataReceived(hex);
        }
    }
}
