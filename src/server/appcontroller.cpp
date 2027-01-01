#include "server/appcontroller.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QTcpSocket>
#include <QtMath>

AppController::AppController(QObject *parent)
    : QObject(parent)
{
    m_heartbeatTimer.setInterval(750);
    m_commandTimer.setInterval(350);
    connect(&m_server, &QTcpServer::newConnection, this, &AppController::onNewConnection);
    connect(&m_heartbeatTimer, &QTimer::timeout, this, &AppController::sweepHeartbeats);
    connect(&m_commandTimer, &QTimer::timeout, this, &AppController::sweepCommands);
}

bool AppController::start(quint16 port)
{
    stop();
    const bool ok = m_server.listen(QHostAddress::LocalHost, port);
    if (ok) {
        m_heartbeatTimer.start();
        m_commandTimer.start();
        emit listeningChanged(true, m_server.serverPort(), QStringLiteral("等待虚拟设备连接"));
    } else {
        emit listeningChanged(false, 0, m_server.errorString());
    }
    return ok;
}

void AppController::stop()
{
    m_heartbeatTimer.stop();
    m_commandTimer.stop();
    const auto sockets = m_sessions.keys();
    for (QTcpSocket *socket : sockets) {
        socket->disconnectFromHost();
    }
    m_sessions.clear();
    m_pendingCommands.clear();
    if (m_server.isListening()) {
        m_server.close();
    }
}

bool AppController::isListening() const
{
    return m_server.isListening();
}

quint16 AppController::listeningPort() const
{
    return m_server.serverPort();
}

QString AppController::lastError() const
{
    return m_server.errorString();
}

void AppController::onNewConnection()
{
    while (QTcpSocket *socket = m_server.nextPendingConnection()) {
        m_sessions.insert(socket, Session{});
        connect(socket, &QTcpSocket::readyRead, this, &AppController::onReadyRead);
        connect(socket, &QTcpSocket::disconnected, this, &AppController::onDisconnected);
        logRecord(CommRecord{
            QDateTime::currentMSecsSinceEpoch(),
            QStringLiteral("SYS"),
            QStringLiteral("—"),
            QStringLiteral("socket"),
            0,
            QStringLiteral("connected"),
            QStringLiteral("客户端套接字已连接：%1:%2")
                .arg(socket->peerAddress().toString())
                .arg(socket->peerPort()),
            {},
        });
    }
}

void AppController::onReadyRead()
{
    auto *socket = qobject_cast<QTcpSocket *>(sender());
    if (!socket || !m_sessions.contains(socket)) {
        return;
    }
    Session &session = m_sessions[socket];
    session.buffer += socket->readAll();
    if (session.buffer.size() > 262144) {
        handleInvalidFrame(socket, {}, QStringLiteral("接收缓冲区超过 256 KiB"));
        socket->abort();
        return;
    }
    while (true) {
        const qsizetype newline = session.buffer.indexOf('\n');
        if (newline < 0) {
            break;
        }
        const QByteArray line = session.buffer.left(newline).trimmed();
        session.buffer.remove(0, newline + 1);
        handleFrame(socket, line);
        if (!m_sessions.contains(socket)) {
            break;
        }
    }
}

void AppController::onDisconnected()
{
    auto *socket = qobject_cast<QTcpSocket *>(sender());
    if (!socket || !m_sessions.contains(socket)) {
        return;
    }
    const Session session = m_sessions.take(socket);
    if (!session.deviceId.isEmpty()) {
        if (DeviceState *state = stateFor(session.deviceId)) {
            const bool wasOnline = state->online;
            state->online = false;
            state->lastSummary = QStringLiteral("连接已断开");
            emit deviceChanged(*state);
            if (wasOnline) {
                raiseAlarm(session.deviceId,
                           QStringLiteral("高"),
                           QStringLiteral("DEVICE_OFFLINE"),
                           QStringLiteral("设备连接断开，进入离线状态"));
            }
        }
        logRecord(CommRecord{
            QDateTime::currentMSecsSinceEpoch(),
            QStringLiteral("SYS"),
            session.deviceId,
            QStringLiteral("socket"),
            0,
            QStringLiteral("offline"),
            QStringLiteral("设备连接已断开"),
            {},
        });
    }
    socket->deleteLater();
}

void AppController::handleFrame(QTcpSocket *socket, const QByteArray &line)
{
    const auto parsed = ProtocolCodec::parseLine(line);
    if (!parsed.ok) {
        handleInvalidFrame(socket, line, parsed.error);
        return;
    }
    if (!m_sessions.contains(socket)) {
        return;
    }
    Session &session = m_sessions[socket];
    const ProtocolMessage &message = parsed.message;
    const QString raw = QString::fromUtf8(line);

    if (session.deviceId.isEmpty() && message.type != QStringLiteral("hello")) {
        handleInvalidFrame(socket, line, QStringLiteral("连接后的第一条消息必须是 hello"));
        return;
    }
    if (!session.deviceId.isEmpty() && message.deviceId != session.deviceId) {
        handleInvalidFrame(socket, line, QStringLiteral("同一连接中的 device_id 发生变化"));
        return;
    }

    const quint64 previousSeq = session.lastSeqByType.value(message.type, 0);
    if (previousSeq > 0) {
        if (message.seq <= previousSeq) {
            logRecord(CommRecord{
                message.timestamp,
                QStringLiteral("RX"),
                message.deviceId,
                message.type,
                message.seq,
                QStringLiteral("duplicate"),
                QStringLiteral("序号未递增：当前 %1，已处理 %2").arg(message.seq).arg(previousSeq),
                raw,
            });
            raiseAlarm(message.deviceId,
                       QStringLiteral("中"),
                       QStringLiteral("DUPLICATE_OR_OUT_OF_ORDER"),
                       QStringLiteral("检测到重复或乱序消息，当前序号 %1，已处理序号 %2")
                           .arg(message.seq)
                           .arg(previousSeq));
            return;
        }
        if (message.type == QStringLiteral("telemetry") && message.seq > previousSeq + 1) {
            const quint64 missing = message.seq - previousSeq - 1;
            ++m_sequenceGapCount;
            logRecord(CommRecord{
                message.timestamp,
                QStringLiteral("SYS"),
                message.deviceId,
                message.type,
                message.seq,
                QStringLiteral("gap"),
                QStringLiteral("遥测序号跳变，推断丢失 %1 条").arg(missing),
                raw,
            });
            raiseAlarm(message.deviceId,
                       QStringLiteral("中"),
                       QStringLiteral("SEQUENCE_GAP"),
                       QStringLiteral("遥测序号从 %1 跳至 %2，推断丢失 %3 条")
                           .arg(previousSeq)
                           .arg(message.seq)
                           .arg(missing));
        }
    }
    session.lastSeqByType.insert(message.type, message.seq);

    logRecord(CommRecord{
        message.timestamp,
        QStringLiteral("RX"),
        message.deviceId,
        message.type,
        message.seq,
        QStringLiteral("ok"),
        QStringLiteral("已通过字段校验"),
        raw,
    });

    if (message.type == QStringLiteral("hello")) {
        handleHello(socket, session, message);
    } else if (message.type == QStringLiteral("heartbeat")) {
        handleHeartbeat(socket, session, message);
    } else if (message.type == QStringLiteral("telemetry")) {
        handleTelemetry(socket, session, message);
    } else if (message.type == QStringLiteral("event")) {
        handleEvent(socket, session, message);
    } else if (message.type == QStringLiteral("ack")) {
        handleAck(socket, session, message);
    } else {
        handleInvalidFrame(socket, line, QStringLiteral("该消息类型不能由设备端发送"));
    }
}

void AppController::handleHello(QTcpSocket *socket,
                                Session &session,
                                const ProtocolMessage &message)
{
    if (!session.deviceId.isEmpty()) {
        handleInvalidFrame(socket, message.toJsonLine(), QStringLiteral("重复的 hello 消息"));
        return;
    }
    if (QTcpSocket *existing = socketForDevice(message.deviceId)) {
        if (existing != socket) {
            handleInvalidFrame(socket,
                               message.toJsonLine(),
                               QStringLiteral("device_id 已被其他连接占用"));
            socket->disconnectFromHost();
            return;
        }
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    session.deviceId = message.deviceId;
    session.connectedAtMs = now;
    session.lastMessageMs = now;
    session.lastHeartbeatMs = now;

    DeviceState state;
    const auto existing = m_states.constFind(message.deviceId);
    if (existing != m_states.cend()) {
        state = existing.value();
    }
    state.deviceId = message.deviceId;
    state.deviceType = message.payload.value(QStringLiteral("device_type")).toString(QStringLiteral("sensor"));
    state.firmware = message.payload.value(QStringLiteral("firmware")).toString(QStringLiteral("sim-1.0"));
    state.online = true;
    state.lastSeq = message.seq;
    state.lastSeenMs = message.timestamp;
    state.lastHeartbeatMs = now;
    state.lastSummary = QStringLiteral("握手完成");
    m_states.insert(state.deviceId, state);
    emit deviceChanged(state);

    ProtocolMessage accepted = ProtocolCodec::hello(
        message.deviceId,
        QJsonObject{
            {QStringLiteral("server"), QStringLiteral("DeviceLab")},
            {QStringLiteral("accepted"), true},
            {QStringLiteral("heartbeat_timeout_ms"), m_heartbeatTimeoutMs},
        },
        1);
    accepted.timestamp = now;
    sendProtocolMessage(socket, accepted);
}

void AppController::handleHeartbeat(QTcpSocket *socket,
                                    Session &session,
                                    const ProtocolMessage &message)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    session.lastMessageMs = now;
    session.lastHeartbeatMs = now;
    const bool recovered = session.timeoutAlarmed;
    session.timeoutAlarmed = false;
    if (DeviceState *state = stateFor(message.deviceId)) {
        state->online = true;
        state->lastSeq = qMax(state->lastSeq, message.seq);
        state->lastSeenMs = message.timestamp;
        state->lastHeartbeatMs = now;
        state->rssi = message.payload.value(QStringLiteral("rssi")).toInt(state->rssi);
        state->lastSummary = recovered ? QStringLiteral("心跳恢复") : QStringLiteral("心跳正常");
        emit deviceChanged(*state);
        if (recovered) {
            const auto response = ProtocolCodec::ack(
                message.deviceId,
                message.seq,
                QStringLiteral("heartbeat"),
                true,
                QStringLiteral("session recovered"),
                2);
            sendProtocolMessage(socket, response);
        }
    }
}

void AppController::handleTelemetry(QTcpSocket *socket,
                                    Session &session,
                                    const ProtocolMessage &message)
{
    Q_UNUSED(socket)
    session.lastMessageMs = QDateTime::currentMSecsSinceEpoch();
    DeviceState *state = stateFor(message.deviceId);
    if (!state) {
        return;
    }
    const QJsonObject payload = message.payload;
    TelemetrySample sample;
    sample.deviceId = message.deviceId;
    sample.timestampMs = message.timestamp;
    sample.seq = message.seq;
    sample.temperature = payload.value(QStringLiteral("temperature")).toDouble();
    sample.humidity = payload.value(QStringLiteral("humidity")).toDouble();
    sample.co2 = payload.value(QStringLiteral("co2")).toDouble();
    sample.battery = payload.value(QStringLiteral("battery")).toDouble();
    sample.powerWatts = payload.value(QStringLiteral("power_w")).toDouble();
    if (!payload.contains(QStringLiteral("temperature"))
        || !payload.contains(QStringLiteral("humidity"))) {
        handleInvalidFrame(socket, message.toJsonLine(), QStringLiteral("遥测缺少温度或湿度字段"));
        return;
    }

    state->temperature = sample.temperature;
    state->humidity = sample.humidity;
    state->co2 = sample.co2;
    state->battery = sample.battery;
    state->powerWatts = sample.powerWatts;
    state->lastSeq = qMax(state->lastSeq, message.seq);
    state->lastSeenMs = message.timestamp;
    state->lastSummary = QStringLiteral("遥测 #%1 已入库").arg(message.seq);
    emit deviceChanged(*state);
    emit telemetryReceived(sample);
}

void AppController::handleEvent(QTcpSocket *socket,
                                Session &session,
                                const ProtocolMessage &message)
{
    Q_UNUSED(socket)
    session.lastMessageMs = QDateTime::currentMSecsSinceEpoch();
    const QString code = message.payload.value(QStringLiteral("code")).toString(QStringLiteral("DEVICE_EVENT"));
    const QString description = message.payload.value(QStringLiteral("description"))
                                    .toString(QStringLiteral("设备事件"));
    raiseAlarm(message.deviceId, QStringLiteral("中"), code, description);
}

void AppController::handleAck(QTcpSocket *socket,
                              Session &session,
                              const ProtocolMessage &message)
{
    Q_UNUSED(socket)
    session.lastMessageMs = QDateTime::currentMSecsSinceEpoch();
    const quint64 commandSeq = static_cast<quint64>(
        message.payload.value(QStringLiteral("command_seq")).toInteger());
    const QString key = pendingKey(message.deviceId, commandSeq);
    const auto pending = m_pendingCommands.take(key);
    const bool success = message.payload.value(QStringLiteral("success")).toBool(false);
    const QString detail = message.payload.value(QStringLiteral("command"))
                               .toString(pending.command)
        + QStringLiteral("：")
        + message.payload.value(QStringLiteral("detail")).toString();
    if (success) {
        ++m_commandSuccessCount;
    } else {
        ++m_commandFailureCount;
    }
    const CommandResolution resolution{
        message.deviceId,
        commandSeq,
        message.payload.value(QStringLiteral("command")).toString(pending.command),
        success,
        detail,
        QDateTime::currentMSecsSinceEpoch(),
    };
    emit commandResolved(resolution);
    if (pending.seq == 0) {
        raiseAlarm(message.deviceId,
                   QStringLiteral("中"),
                   QStringLiteral("UNMATCHED_ACK"),
                   QStringLiteral("收到未关联待处理任务的 ACK，command_seq=%1").arg(commandSeq));
    }
}

void AppController::handleInvalidFrame(QTcpSocket *socket,
                                       const QByteArray &line,
                                       const QString &error)
{
    ++m_invalidMessageCount;
    const QString deviceId = m_sessions.value(socket).deviceId;
    logRecord(CommRecord{
        QDateTime::currentMSecsSinceEpoch(),
        QStringLiteral("RX"),
        deviceId.isEmpty() ? QStringLiteral("unknown") : deviceId,
        QStringLiteral("invalid"),
        0,
        QStringLiteral("invalid"),
        error,
        QString::fromUtf8(line.trimmed()),
    });
    const auto response = ProtocolCodec::error(
        deviceId.isEmpty() ? QStringLiteral("server") : deviceId,
        QStringLiteral("INVALID_MESSAGE"),
        error);
    sendProtocolMessage(socket, response);
}

void AppController::sendProtocolMessage(QTcpSocket *socket, const ProtocolMessage &message)
{
    if (!socket || socket->state() != QAbstractSocket::ConnectedState) {
        return;
    }
    const QByteArray raw = message.toJsonLine();
    socket->write(raw);
    socket->flush();
    QString summary;
    if (message.type == QStringLiteral("command")) {
        summary = QStringLiteral("下发命令 %1")
                      .arg(message.payload.value(QStringLiteral("command")).toString());
    } else if (message.type == QStringLiteral("hello")) {
        summary = QStringLiteral("握手已接受");
    } else if (message.type == QStringLiteral("error")) {
        summary = message.payload.value(QStringLiteral("detail")).toString();
    } else if (message.type == QStringLiteral("ack")) {
        summary = message.payload.value(QStringLiteral("detail")).toString();
    } else {
        summary = QStringLiteral("服务器响应");
    }
    logRecord(CommRecord{
        QDateTime::currentMSecsSinceEpoch(),
        QStringLiteral("TX"),
        message.deviceId,
        message.type,
        message.seq,
        QStringLiteral("sent"),
        summary,
        QString::fromUtf8(raw).trimmed(),
    });
}

void AppController::logRecord(const CommRecord &record)
{
    emit communicationLogged(record);
}

void AppController::raiseAlarm(const QString &deviceId,
                               const QString &severity,
                               const QString &code,
                               const QString &message)
{
    const AlarmRecord record{
        QDateTime::currentMSecsSinceEpoch(),
        deviceId,
        severity,
        code,
        message,
        false,
    };
    if (code == QStringLiteral("DEVICE_OFFLINE")) {
        ++m_offlineAlarmCount;
    }
    emit alarmRaised(record);
}

DeviceState *AppController::stateFor(const QString &deviceId)
{
    auto iterator = m_states.find(deviceId);
    return iterator == m_states.end() ? nullptr : &iterator.value();
}

QTcpSocket *AppController::socketForDevice(const QString &deviceId) const
{
    for (auto iterator = m_sessions.cbegin(); iterator != m_sessions.cend(); ++iterator) {
        if (iterator.value().deviceId == deviceId) {
            return iterator.key();
        }
    }
    return nullptr;
}

QString AppController::pendingKey(const QString &deviceId, quint64 seq) const
{
    return deviceId + QLatin1Char(':') + QString::number(seq);
}

bool AppController::sendCommand(const QString &deviceId,
                                const QString &command,
                                const QJsonObject &params,
                                quint64 *outSeq)
{
    QTcpSocket *socket = socketForDevice(deviceId);
    if (!socket || socket->state() != QAbstractSocket::ConnectedState) {
        raiseAlarm(deviceId,
                   QStringLiteral("中"),
                   QStringLiteral("COMMAND_TARGET_OFFLINE"),
                   QStringLiteral("目标设备离线，命令 %1 未下发").arg(command));
        if (outSeq) {
            *outSeq = 0;
        }
        return false;
    }
    const quint64 seq = ++m_nextCommandSeq;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const ProtocolMessage message = [&] {
        auto generated = ProtocolCodec::command(deviceId, command, params, seq);
        generated.timestamp = now;
        return generated;
    }();
    m_pendingCommands.insert(pendingKey(deviceId, seq), PendingCommand{deviceId, seq, command, now});
    const QByteArray paramsJson = QJsonDocument(params).toJson(QJsonDocument::Compact);
    emit commandSent(deviceId, seq, command, QString::fromUtf8(paramsJson), now);
    sendProtocolMessage(socket, message);
    if (outSeq) {
        *outSeq = seq;
    }
    return true;
}

bool AppController::injectFault(const QString &deviceId,
                                const QString &mode,
                                const QJsonObject &params,
                                quint64 *outSeq)
{
    QJsonObject faultParams = params;
    faultParams.insert(QStringLiteral("mode"), mode);
    return sendCommand(deviceId,
                       QStringLiteral("inject_fault"),
                       faultParams,
                       outSeq);
}

QList<DeviceState> AppController::deviceStates() const
{
    return m_states.values();
}

void AppController::sweepHeartbeats()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (auto iterator = m_sessions.begin(); iterator != m_sessions.end(); ++iterator) {
        Session &session = iterator.value();
        if (session.deviceId.isEmpty() || session.timeoutAlarmed) {
            continue;
        }
        if (now - session.lastHeartbeatMs <= m_heartbeatTimeoutMs) {
            continue;
        }
        session.timeoutAlarmed = true;
        if (DeviceState *state = stateFor(session.deviceId)) {
            state->online = false;
            state->lastSummary = QStringLiteral("心跳超时");
            emit deviceChanged(*state);
        }
        raiseAlarm(session.deviceId,
                   QStringLiteral("高"),
                   QStringLiteral("HEARTBEAT_TIMEOUT"),
                   QStringLiteral("超过 %1 ms 未收到心跳").arg(m_heartbeatTimeoutMs));
    }
}

void AppController::sweepCommands()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    QStringList expired;
    for (auto iterator = m_pendingCommands.cbegin(); iterator != m_pendingCommands.cend(); ++iterator) {
        if (now - iterator.value().sentAtMs > m_commandTimeoutMs) {
            expired.append(iterator.key());
        }
    }
    for (const QString &key : expired) {
        const PendingCommand pending = m_pendingCommands.take(key);
        ++m_commandFailureCount;
        const CommandResolution resolution{
            pending.deviceId,
            pending.seq,
            pending.command,
            false,
            QStringLiteral("等待 ACK 超过 %1 ms").arg(m_commandTimeoutMs),
            now,
        };
        emit commandResolved(resolution);
        raiseAlarm(pending.deviceId,
                   QStringLiteral("高"),
                   QStringLiteral("COMMAND_TIMEOUT"),
                   QStringLiteral("命令 %1 的 ACK 超时").arg(pending.command));
    }
}
