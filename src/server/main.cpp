#include "server/mainwindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFont>
#include <QStyleFactory>
#include <QTimer>

int main(int argc, char *argv[])
{
    QApplication application(argc, argv);
    application.setApplicationName(QStringLiteral("VirtualDeviceProtocolLab"));
    application.setApplicationVersion(QStringLiteral("1.0.0"));
    application.setOrganizationName(QStringLiteral("Dongguan University of Technology"));
    application.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));

    QFont font(QStringLiteral("Microsoft YaHei UI"), 10);
    application.setFont(font);
    QFile styleFile(QStringLiteral(":/app.qss"));
    if (styleFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        application.setStyleSheet(QString::fromUtf8(styleFile.readAll()));
    }

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("设备通信模拟器与协议测试平台"));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption portOption(
        QStringLiteral("port"), QStringLiteral("TCP 监听端口"), QStringLiteral("port"), QStringLiteral("5050"));
    const QCommandLineOption dataOption(
        QStringLiteral("data-dir"),
        QStringLiteral("数据库与默认导出目录"),
        QStringLiteral("dir"),
        QDir(QCoreApplication::applicationDirPath()).absoluteFilePath(QStringLiteral("data")));
    const QCommandLineOption logOption(
        QStringLiteral("simulator-log-dir"),
        QStringLiteral("模拟器进程日志目录"),
        QStringLiteral("dir"));
    const QCommandLineOption autoDemoOption(
        QStringLiteral("auto-demo"),
        QStringLiteral("运行自动演示并保存真实截图与证据"),
        QStringLiteral("dir"));
    parser.addOptions({portOption, dataOption, logOption, autoDemoOption});
    parser.process(application);

    bool portOk = false;
    const uint portValue = parser.value(portOption).toUInt(&portOk);
    if (!portOk || portValue == 0 || portValue > 65535) {
        qCritical("port 必须为 1-65535");
        return 2;
    }

    const QString dataDirectory = QDir(parser.value(dataOption)).absolutePath();
    const QString logDirectory = parser.isSet(logOption)
        ? QDir(parser.value(logOption)).absolutePath()
        : QDir(dataDirectory).absoluteFilePath(QStringLiteral("simulator_logs"));
    MainWindow window(static_cast<quint16>(portValue), dataDirectory, logDirectory);
    window.show();

    if (parser.isSet(autoDemoOption)) {
        const QString demoDirectory = QDir(parser.value(autoDemoOption)).absolutePath();
        QTimer::singleShot(250, &window, [&window, demoDirectory] {
            window.runAutoDemo(demoDirectory);
        });
    }
    return application.exec();
}
