#include <QApplication>
#include <QQmlApplicationEngine>
#include <QJniObject>
#include <QUrl>
#include <QDebug>
#include "networkmanager.h"
#include "serialmanager.h"
#include "sonarlink.h"
#include "waterfallitem.h"
#include "selftestsource.h"
#include "pointclouditem.h"
#include "playercontroller.h"
#include "videoitem.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    qmlRegisterType<SerialManager>("QtUsbSerial", 1, 0, "SerialManager");
    qmlRegisterType<NetworkManager>("QtUsbSerial", 1, 0, "NetworkManager");
    qmlRegisterType<SonarLink>("QtUsbSerial", 1, 0, "SonarLink");
    qmlRegisterType<WaterfallItem>("QtUsbSerial", 1, 0, "WaterfallItem");
    qmlRegisterType<SelfTestSource>("QtUsbSerial", 1, 0, "SelfTestSource");
    qmlRegisterType<PointCloudItem>("QtUsbSerial", 1, 0, "PointCloudItem");
    qmlRegisterType<PlayerController>("PlayerController", 1, 0, "PlayerController");
    qmlRegisterType<VideoItem>("QtUsbSerial", 1, 0, "VideoItem");

    QJniObject ctx = QJniObject::callStaticObjectMethod(
        "org/qtproject/qt/android/QtNative", "getContext",
        "()Landroid/content/Context;");
    if (ctx.isValid()) {
        QJniObject::callStaticMethod<void>(
            "com/example/quserial/UsbSerialHelper", "init",
            "(Landroid/content/Context;)V", ctx.object());
    }

    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::warnings,
                     [](const QList<QQmlError> &warnings) {
                         for (const QQmlError &e : warnings)
                             qWarning("QML_DIAG: %s", e.toString().toUtf8().constData());
                     });

    const QUrl url(QStringLiteral("qrc:/qt/qml/QtUsbSerial/Main.qml"));
    engine.load(url);
    if (engine.rootObjects().isEmpty())
        qWarning("QML_DIAG: Main.qml 加载失败");
    else
        qInfo("QML_DIAG: Main.qml 加载成功");
    return app.exec();
}
