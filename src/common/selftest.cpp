#include "common/selftest.h"

#include "common/protocol.h"

#include <QJsonDocument>
#include <QJsonObject>

namespace {

SelfTestResult makeResult(const QString &id,
                          const QString &name,
                          bool condition,
                          const QString &evidence)
{
    return SelfTestResult{id, name, condition, evidence};
}

} // namespace

QVector<SelfTestResult> ProtocolSelfTest::runAll()
{
    QVector<SelfTestResult> results;

    const auto valid = ProtocolCodec::parseLine(
        QByteArrayLiteral("{\"protocol_version\":\"1.0\",\"device_id\":\"lab-01\","
                          "\"msg_type\":\"heartbeat\",\"timestamp\":1700000000000,"
                          "\"seq\":7,\"payload\":{}}"));
    results.append(makeResult(QStringLiteral("ST01"),
                              QStringLiteral("合法心跳消息解析"),
                              valid.ok && valid.message.deviceId == QStringLiteral("lab-01")
                                  && valid.message.seq == 7,
                              QStringLiteral("解析成功，device_id=lab-01，seq=7")));

    const auto invalidJson = ProtocolCodec::parseLine(QByteArrayLiteral("{broken-json"));
    results.append(makeResult(QStringLiteral("ST02"),
                              QStringLiteral("非法JSON被拒绝"),
                              !invalidJson.ok && invalidJson.error.contains(QStringLiteral("JSON")),
                              invalidJson.error));

    const auto missingField = ProtocolCodec::parseLine(
        QByteArrayLiteral("{\"protocol_version\":\"1.0\",\"device_id\":\"lab-01\","
                          "\"msg_type\":\"telemetry\",\"seq\":8,\"payload\":{}}"));
    results.append(makeResult(QStringLiteral("ST03"),
                              QStringLiteral("缺失时间戳被拒绝"),
                              !missingField.ok
                                  && missingField.error.contains(QStringLiteral("timestamp")),
                              missingField.error));

    const auto invalidDevice = ProtocolCodec::parseLine(
        QByteArrayLiteral("{\"protocol_version\":\"1.0\",\"device_id\":\"x\","
                          "\"msg_type\":\"heartbeat\",\"timestamp\":1700000000000,"
                          "\"seq\":9,\"payload\":{}}"));
    results.append(makeResult(QStringLiteral("ST04"),
                              QStringLiteral("非法设备标识被拒绝"),
                              !invalidDevice.ok
                                  && invalidDevice.error.contains(QStringLiteral("device_id")),
                              invalidDevice.error));

    const auto command = ProtocolCodec::command(
        QStringLiteral("lab-01"),
        QStringLiteral("set_mode"),
        QJsonObject{{QStringLiteral("mode"), QStringLiteral("auto")}},
        42);
    const auto commandRoundTrip = ProtocolCodec::parseLine(command.toJsonLine());
    results.append(makeResult(
        QStringLiteral("ST05"),
        QStringLiteral("控制命令编码与回读"),
        commandRoundTrip.ok && commandRoundTrip.message.seq == 42
            && commandRoundTrip.message.payload.value(QStringLiteral("command")).toString()
                == QStringLiteral("set_mode"),
        QStringLiteral("command=set_mode，seq=42，编码后可重新解析")));

    const auto ack = ProtocolCodec::ack(
        QStringLiteral("lab-01"),
        42,
        QStringLiteral("set_mode"),
        true,
        QStringLiteral("mode=auto"),
        43);
    const auto ackRoundTrip = ProtocolCodec::parseLine(ack.toJsonLine());
    results.append(makeResult(
        QStringLiteral("ST06"),
        QStringLiteral("命令应答关联序号"),
        ackRoundTrip.ok
            && ackRoundTrip.message.payload.value(QStringLiteral("command_seq")).toInteger() == 42
            && ackRoundTrip.message.payload.value(QStringLiteral("success")).toBool(),
        QStringLiteral("ACK 中 command_seq=42 且 success=true")));

    const QByteArray oversized(70000, 'x');
    const auto tooLarge = ProtocolCodec::parseLine(oversized);
    results.append(makeResult(QStringLiteral("ST07"),
                              QStringLiteral("超长消息被限制"),
                              !tooLarge.ok
                                  && tooLarge.error.contains(QStringLiteral("上限")),
                              tooLarge.error));

    const auto unknownType = ProtocolCodec::parseLine(
        QByteArrayLiteral("{\"protocol_version\":\"1.0\",\"device_id\":\"lab-01\","
                          "\"msg_type\":\"unknown\",\"timestamp\":1700000000000,"
                          "\"seq\":10,\"payload\":{}}"));
    results.append(makeResult(QStringLiteral("ST08"),
                              QStringLiteral("未知消息类型被拒绝"),
                              !unknownType.ok
                                  && unknownType.error.contains(QStringLiteral("msg_type")),
                              unknownType.error));

    return results;
}
