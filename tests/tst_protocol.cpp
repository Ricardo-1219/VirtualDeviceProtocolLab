#include <QtTest>

#include "common/protocol.h"
#include "common/selftest.h"

class ProtocolTests : public QObject
{
    Q_OBJECT

private slots:
    void selfTestSuite();
    void ackRoundTrip();
    void rejectsPayloadArray();
    void deviceIdBoundaries();
    void oversizedMessageRejected();
    void errorEnvelopeRoundTrip();
    void unknownTypeRejected();
};

void ProtocolTests::selfTestSuite()
{
    const auto results = ProtocolSelfTest::runAll();
    QCOMPARE(results.size(), 8);
    for (const auto &result : results) {
        QVERIFY2(result.passed, qPrintable(result.id + QStringLiteral(": ") + result.evidence));
    }
}

void ProtocolTests::ackRoundTrip()
{
    const auto message = ProtocolCodec::ack(
        QStringLiteral("sensor-01"),
        12,
        QStringLiteral("set_mode"),
        true,
        QStringLiteral("ok"),
        18);
    const auto parsed = ProtocolCodec::parseLine(message.toJsonLine());
    QVERIFY(parsed.ok);
    QCOMPARE(parsed.message.type, QStringLiteral("ack"));
    QCOMPARE(parsed.message.payload.value(QStringLiteral("command_seq")).toInteger(), 12);
}

void ProtocolTests::rejectsPayloadArray()
{
    const auto parsed = ProtocolCodec::parseLine(
        QByteArrayLiteral("{\"protocol_version\":\"1.0\",\"device_id\":\"sensor-01\","
                          "\"msg_type\":\"telemetry\",\"timestamp\":1700000000000,"
                          "\"seq\":2,\"payload\":[]}"));
    QVERIFY(!parsed.ok);
    QVERIFY(parsed.error.contains(QStringLiteral("payload")));
}

void ProtocolTests::deviceIdBoundaries()
{
    QString error;
    QVERIFY(ProtocolCodec::validateDeviceId(QStringLiteral("ab"), &error));
    QVERIFY(ProtocolCodec::validateDeviceId(
        QStringLiteral("sensor_01-ABCDEFGHIJKLMNOPQRSTUV"), &error));
    QVERIFY(!ProtocolCodec::validateDeviceId(QStringLiteral("a"), &error));
    QVERIFY(error.contains(QStringLiteral("2 至 32")));
    QVERIFY(!ProtocolCodec::validateDeviceId(QStringLiteral("含中文"), &error));
}

void ProtocolTests::oversizedMessageRejected()
{
    const auto parsed = ProtocolCodec::parseLine(QByteArray(65537, 'x'));
    QVERIFY(!parsed.ok);
    QVERIFY(parsed.error.contains(QStringLiteral("上限")));
}

void ProtocolTests::errorEnvelopeRoundTrip()
{
    const auto message = ProtocolCodec::error(
        QStringLiteral("server"),
        QStringLiteral("INVALID_MESSAGE"),
        QStringLiteral("字段缺失"));
    const auto parsed = ProtocolCodec::parseLine(message.toJsonLine());
    QVERIFY(parsed.ok);
    QCOMPARE(parsed.message.type, QStringLiteral("error"));
    QCOMPARE(parsed.message.payload.value(QStringLiteral("code")).toString(),
             QStringLiteral("INVALID_MESSAGE"));
}

void ProtocolTests::unknownTypeRejected()
{
    const auto parsed = ProtocolCodec::parseLine(
        QByteArrayLiteral("{\"protocol_version\":\"1.0\",\"device_id\":\"sensor-01\","
                          "\"msg_type\":\"firmware\",\"timestamp\":1700000000000,"
                          "\"seq\":1,\"payload\":{}}"));
    QVERIFY(!parsed.ok);
    QVERIFY(parsed.error.contains(QStringLiteral("未知 msg_type")));
}

QTEST_MAIN(ProtocolTests)
#include "tst_protocol.moc"
