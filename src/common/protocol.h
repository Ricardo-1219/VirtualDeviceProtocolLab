#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QMetaType>
#include <QString>
#include <QStringList>

struct ProtocolMessage
{
    QString version = QStringLiteral("1.0");
    QString deviceId;
    QString type;
    qint64 timestamp = 0;
    quint64 seq = 0;
    QJsonObject payload;

    QByteArray toJsonLine() const;
};

struct ProtocolParseResult
{
    bool ok = false;
    ProtocolMessage message;
    QString error;
};

class ProtocolCodec
{
public:
    static QStringList supportedTypes();
    static bool validateDeviceId(const QString &deviceId, QString *error = nullptr);
    static ProtocolParseResult parseLine(const QByteArray &line, int maxBytes = 65536);

    static ProtocolMessage hello(const QString &deviceId,
                                 const QJsonObject &payload = {},
                                 quint64 seq = 1);
    static ProtocolMessage heartbeat(const QString &deviceId, quint64 seq);
    static ProtocolMessage telemetry(const QString &deviceId,
                                     const QJsonObject &payload,
                                     quint64 seq);
    static ProtocolMessage event(const QString &deviceId,
                                 const QString &eventCode,
                                 const QString &description,
                                 quint64 seq);
    static ProtocolMessage command(const QString &deviceId,
                                   const QString &command,
                                   const QJsonObject &params,
                                   quint64 seq);
    static ProtocolMessage ack(const QString &deviceId,
                               quint64 commandSeq,
                               const QString &command,
                               bool success,
                               const QString &detail,
                               quint64 seq);
    static ProtocolMessage error(const QString &deviceId,
                                 const QString &code,
                                 const QString &detail,
                                 quint64 seq = 0);
};

struct DeviceState
{
    QString deviceId;
    QString deviceType;
    QString firmware = QStringLiteral("sim-1.0");
    bool online = false;
    QString mode = QStringLiteral("manual");
    double temperature = 0.0;
    double humidity = 0.0;
    double co2 = 0.0;
    double battery = 0.0;
    double powerWatts = 0.0;
    int rssi = 0;
    quint64 lastSeq = 0;
    qint64 lastSeenMs = 0;
    qint64 lastHeartbeatMs = 0;
    QString lastSummary;
};

struct TelemetrySample
{
    QString deviceId;
    qint64 timestampMs = 0;
    quint64 seq = 0;
    double temperature = 0.0;
    double humidity = 0.0;
    double co2 = 0.0;
    double battery = 0.0;
    double powerWatts = 0.0;
};

struct CommRecord
{
    qint64 timestampMs = 0;
    QString direction;
    QString deviceId;
    QString messageType;
    quint64 seq = 0;
    QString status;
    QString summary;
    QString raw;
};

struct AlarmRecord
{
    qint64 timestampMs = 0;
    QString deviceId;
    QString severity;
    QString code;
    QString message;
    bool acknowledged = false;
};

struct CommandResolution
{
    QString deviceId;
    quint64 seq = 0;
    QString command;
    bool success = false;
    QString detail;
    qint64 timestampMs = 0;
};

Q_DECLARE_METATYPE(ProtocolMessage)
Q_DECLARE_METATYPE(DeviceState)
Q_DECLARE_METATYPE(TelemetrySample)
Q_DECLARE_METATYPE(QList<TelemetrySample>)
Q_DECLARE_METATYPE(CommRecord)
Q_DECLARE_METATYPE(AlarmRecord)
Q_DECLARE_METATYPE(CommandResolution)
