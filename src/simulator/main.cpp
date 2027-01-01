#include "common/protocol.h"
#include "simulator/virtualdevice.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QTextStream>

namespace {

int integerArgument(const QCommandLineParser &parser, const QCommandLineOption &option)
{
    bool ok = false;
    const int value = parser.value(option).toInt(&ok);
    return ok ? value : 0;
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication application(argc, argv);
    application.setApplicationName(QStringLiteral("VirtualDevice"));
    application.setApplicationVersion(QStringLiteral("1.0.0"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("设备通信模拟器与协议测试平台独立虚拟设备"));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption hostOption(QStringLiteral("host"), QStringLiteral("服务器地址"), QStringLiteral("host"), QStringLiteral("127.0.0.1"));
    const QCommandLineOption portOption(QStringLiteral("port"), QStringLiteral("服务器端口"), QStringLiteral("port"), QStringLiteral("5050"));
    const QCommandLineOption idOption(QStringLiteral("id"), QStringLiteral("设备ID"), QStringLiteral("id"), QStringLiteral("sensor-01"));
    const QCommandLineOption typeOption(QStringLiteral("type"), QStringLiteral("设备类型"), QStringLiteral("type"), QStringLiteral("sensor"));
    const QCommandLineOption intervalOption(QStringLiteral("interval"), QStringLiteral("遥测周期毫秒"), QStringLiteral("ms"), QStringLiteral("1000"));
    const QCommandLineOption heartbeatOption(QStringLiteral("heartbeat"), QStringLiteral("心跳周期毫秒"), QStringLiteral("ms"), QStringLiteral("3000"));
    const QCommandLineOption latencyOption(QStringLiteral("latency-ms"), QStringLiteral("遥测延迟毫秒"), QStringLiteral("ms"), QStringLiteral("0"));
    const QCommandLineOption dropOption(QStringLiteral("drop-every"), QStringLiteral("每N条遥测丢包"), QStringLiteral("n"), QStringLiteral("0"));
    const QCommandLineOption disconnectOption(QStringLiteral("disconnect-after"), QStringLiteral("N秒后断开"), QStringLiteral("seconds"), QStringLiteral("0"));
    const QCommandLineOption seedOption(QStringLiteral("seed"), QStringLiteral("确定性数据种子"), QStringLiteral("seed"), QStringLiteral("1"));
    const QCommandLineOption invalidOption(QStringLiteral("invalid-once"), QStringLiteral("连接后发送一条非法JSON"));
    const QCommandLineOption verboseOption(QStringLiteral("verbose"), QStringLiteral("输出完整收发报文"));
    parser.addOptions({
        hostOption, portOption, idOption, typeOption, intervalOption, heartbeatOption,
        latencyOption, dropOption, disconnectOption, seedOption, invalidOption, verboseOption,
    });
    parser.process(application);

    SimulatorOptions options;
    options.host = parser.value(hostOption);
    options.port = static_cast<quint16>(parser.value(portOption).toUInt());
    options.deviceId = parser.value(idOption);
    options.deviceType = parser.value(typeOption);
    options.telemetryIntervalMs = qMax(200, integerArgument(parser, intervalOption));
    options.heartbeatIntervalMs = qMax(500, integerArgument(parser, heartbeatOption));
    options.latencyMs = qMax(0, integerArgument(parser, latencyOption));
    options.dropEvery = qMax(0, integerArgument(parser, dropOption));
    options.disconnectAfterSeconds = qMax(0, integerArgument(parser, disconnectOption));
    options.seed = integerArgument(parser, seedOption);
    options.invalidOnce = parser.isSet(invalidOption);
    options.verbose = parser.isSet(verboseOption);

    QString idError;
    if (!ProtocolCodec::validateDeviceId(options.deviceId, &idError) || options.port == 0) {
        QTextStream(stderr) << QStringLiteral("参数错误：") << (idError.isEmpty() ? QStringLiteral("port 必须为 1-65535") : idError) << Qt::endl;
        return 2;
    }

    VirtualDevice device(options);
    device.start();
    return application.exec();
}
