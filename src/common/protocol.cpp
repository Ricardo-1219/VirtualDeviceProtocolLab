#include "common/protocol.h"

#include <QJsonDocument>
#include <QJsonParseError>
#include <QRegularExpression>

QByteArray ProtocolMessage::toJsonLine() const
{
    QJsonObject root;
    root.insert(QStringLiteral("protocol_version"), version);
    root.insert(QStringLiteral("device_id"), deviceId);
    root.insert(QStringLiteral("msg_type"), type);
    root.insert(QStringLiteral("timestamp"), timestamp > 0 ? timestamp : QDateTime::currentMSecsSinceEpoch());
    root.insert(QStringLiteral("seq"), static_cast<qint64>(seq));
    root.insert(QStringLiteral("payload"), payload);
    return QJsonDocument(root).toJson(QJsonDocument::Compact) + '\n';
}

QStringList ProtocolCodec::supportedTypes()
{
    return {
        QStringLiteral("hello"),
        QStringLiteral("heartbeat"),
        QStringLiteral("telemetry"),
        QStringLiteral("event"),
        QStringLiteral("command"),
        QStringLiteral("ack"),
        QStringLiteral("error"),
    };
}

bool ProtocolCodec::validateDeviceId(const QString &deviceId, QString *error)
{
    static const QRegularExpression pattern(QStringLiteral("^[A-Za-z0-9_-]{2,32}$"));
    const bool valid = pattern.match(deviceId).hasMatch();
    if (!valid && error) {
        *error = QStringLiteral("device_id 必须为 2 至 32 位字母、数字、下划线或连字符");
    }
    return valid;
}

ProtocolParseResult ProtocolCodec::parseLine(const QByteArray &line, int maxBytes)
{
    ProtocolParseResult result;
    if (line.size() > maxBytes) {
        result.error = QStringLiteral("消息长度超过上限");
        return result;
    }
    const QByteArray trimmed = line.trimmed();
    if (trimmed.isEmpty()) {
        result.error = QStringLiteral("消息为空");
        return result;
    }

    QJsonParseError jsonError;
    const QJsonDocument document = QJsonDocument::fromJson(trimmed, &jsonError);
    if (jsonError.error != QJsonParseError::NoError || !document.isObject()) {
        result.error = QStringLiteral("JSON 解析失败：%1").arg(jsonError.errorString());
        return result;
    }

    const QJsonObject root = document.object();
    const QStringList required = {
        QStringLiteral("protocol_version"),
        QStringLiteral("device_id"),
        QStringLiteral("msg_type"),
        QStringLiteral("timestamp"),
        QStringLiteral("seq"),
    };
    for (const QString &field : required) {
        if (!root.contains(field)) {
            result.error = QStringLiteral("缺少必填字段：%1").arg(field);
            return result;
        }
    }

    result.message.version = root.value(QStringLiteral("protocol_version")).toString();
    result.message.deviceId = root.value(QStringLiteral("device_id")).toString();
    result.message.type = root.value(QStringLiteral("msg_type")).toString();
    result.message.timestamp = root.value(QStringLiteral("timestamp")).toVariant().toLongLong();
    result.message.seq = static_cast<quint64>(root.value(QStringLiteral("seq")).toVariant().toLongLong());
    result.message.payload = root.value(QStringLiteral("payload")).toObject();

    if (result.message.version != QStringLiteral("1.0")) {
        result.error = QStringLiteral("不支持的 protocol_version");
        return result;
    }
    if (!validateDeviceId(result.message.deviceId, &result.error)) {
        return result;
    }
    if (!supportedTypes().contains(result.message.type)) {
        result.error = QStringLiteral("未知 msg_type：%1").arg(result.message.type);
        return result;
    }
    if (result.message.timestamp <= 0) {
        result.error = QStringLiteral("timestamp 必须为正整数");
        return result;
    }
    if (!root.value(QStringLiteral("payload")).isObject()) {
        result.error = QStringLiteral("payload 必须为 JSON 对象");
        return result;
    }

    result.ok = true;
    return result;
}

ProtocolMessage ProtocolCodec::hello(const QString &deviceId, const QJsonObject &payload, quint64 seq)
{
    ProtocolMessage message;
    message.deviceId = deviceId;
    message.type = QStringLiteral("hello");
    message.timestamp = QDateTime::currentMSecsSinceEpoch();
    message.seq = seq;
    message.payload = payload;
    return message;
}

ProtocolMessage ProtocolCodec::heartbeat(const QString &deviceId, quint64 seq)
{
    ProtocolMessage message;
    message.deviceId = deviceId;
    message.type = QStringLiteral("heartbeat");
    message.timestamp = QDateTime::currentMSecsSinceEpoch();
    message.seq = seq;
    message.payload = QJsonObject{{QStringLiteral("uptime_s"), 1}};
    return message;
}

ProtocolMessage ProtocolCodec::telemetry(const QString &deviceId,
                                         const QJsonObject &payload,
                                         quint64 seq)
{
    ProtocolMessage message;
    message.deviceId = deviceId;
    message.type = QStringLiteral("telemetry");
    message.timestamp = QDateTime::currentMSecsSinceEpoch();
    message.seq = seq;
    message.payload = payload;
    return message;
}

ProtocolMessage ProtocolCodec::event(const QString &deviceId,
                                     const QString &eventCode,
                                     const QString &description,
                                     quint64 seq)
{
    ProtocolMessage message;
    message.deviceId = deviceId;
    message.type = QStringLiteral("event");
    message.timestamp = QDateTime::currentMSecsSinceEpoch();
    message.seq = seq;
    message.payload = QJsonObject{
        {QStringLiteral("code"), eventCode},
        {QStringLiteral("description"), description},
    };
    return message;
}

ProtocolMessage ProtocolCodec::command(const QString &deviceId,
                                       const QString &command,
                                       const QJsonObject &params,
                                       quint64 seq)
{
    ProtocolMessage message;
    message.deviceId = deviceId;
    message.type = QStringLiteral("command");
    message.timestamp = QDateTime::currentMSecsSinceEpoch();
    message.seq = seq;
    message.payload = QJsonObject{
        {QStringLiteral("command"), command},
        {QStringLiteral("params"), params},
    };
    return message;
}

ProtocolMessage ProtocolCodec::ack(const QString &deviceId,
                                   quint64 commandSeq,
                                   const QString &command,
                                   bool success,
                                   const QString &detail,
                                   quint64 seq)
{
    ProtocolMessage message;
    message.deviceId = deviceId;
    message.type = QStringLiteral("ack");
    message.timestamp = QDateTime::currentMSecsSinceEpoch();
    message.seq = seq;
    message.payload = QJsonObject{
        {QStringLiteral("command_seq"), static_cast<qint64>(commandSeq)},
        {QStringLiteral("command"), command},
        {QStringLiteral("success"), success},
        {QStringLiteral("detail"), detail},
    };
    return message;
}

ProtocolMessage ProtocolCodec::error(const QString &deviceId,
                                     const QString &code,
                                     const QString &detail,
                                     quint64 seq)
{
    ProtocolMessage message;
    message.deviceId = deviceId.isEmpty() ? QStringLiteral("server") : deviceId;
    message.type = QStringLiteral("error");
    message.timestamp = QDateTime::currentMSecsSinceEpoch();
    message.seq = seq;
    message.payload = QJsonObject{
        {QStringLiteral("code"), code},
        {QStringLiteral("detail"), detail},
    };
    return message;
}
