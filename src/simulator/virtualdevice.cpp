#include "simulator/virtualdevice.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>
#include <QtMath>

VirtualDevice::VirtualDevice(const SimulatorOptions &options, QObject *parent)
    : QObject(parent)
    , m_options(options)
{
    m_telemetryTimer.setInterval(qMax(200, options.telemetryIntervalMs));
    m_heartbeatTimer.setInterval(qMax(500, options.heartbeatIntervalMs));

    connect(&m_socket, &QTcpSocket::connected, this, &VirtualDevice::onConnected);
    connect(&m_socket, &QTcpSocket::readyRead, this, &VirtualDevice::onReadyRead);
    connect(&m_socket, &QTcpSocket::disconnected, this, &VirtualDevice::onDisconnected);
    connect(&m_telemetryTimer, &QTimer::timeout, this, &VirtualDevice::sendTelemetry);
    connect(&m_heartbeatTimer, &QTimer::timeout, this, &VirtualDevice::sendHeartbeat);
}

void VirtualDevice::start()
{
    writeLog(QStringLiteral("connecting to %1:%2 as %3")
                 .arg(m_options.host)
                 .arg(m_options.port)
                 .arg(m_options.deviceId));
    m_socket.connectToHost(m_options.host, m_options.port);
}

void VirtualDevice::onConnected()
{
    const QJsonObject helloPayload{
        {QStringLiteral("device_type"), m_options.deviceType},
        {QStringLiteral("firmware"), QStringLiteral("sim-1.0")},
        {QStringLiteral("capabilities"),
         QJsonObject{
             {QStringLiteral("telemetry"), true},
             {QStringLiteral("heartbeat"), true},
             {QStringLiteral("fault_injection"), true},
         }},
        {QStringLiteral("interval_ms"), m_telemetryTimer.interval()},
    };
    sendMessage(ProtocolCodec::hello(
        m_options.deviceId, helloPayload, nextSeq(QStringLiteral("hello"))));

    if (m_options.invalidOnce) {
        QTimer::singleShot(600, this, [this] {
            m_socket.write("{this-is-not-valid-json\n");
            m_socket.flush();
            writeLog(QStringLiteral("injected one malformed JSON line"));
        });
    }

    if (m_options.dropEvery > 0) {
        writeLog(QStringLiteral("packet-loss profile enabled: drop every %1 telemetry samples")
                     .arg(m_options.dropEvery));
    }
    if (m_options.latencyMs > 0) {
        writeLog(QStringLiteral("latency profile enabled: %1 ms").arg(m_options.latencyMs));
    }
    if (m_options.disconnectAfterSeconds > 0) {
        QTimer::singleShot(m_options.disconnectAfterSeconds * 1000, this, [this] {
            writeLog(QStringLiteral("disconnect-after profile triggered"));
            m_socket.abort();
        });
    }
}

void VirtualDevice::onReadyRead()
{
    m_buffer += m_socket.readAll();
    while (true) {
        const qsizetype newline = m_buffer.indexOf('\n');
        if (newline < 0) {
            break;
        }
        const QByteArray line = m_buffer.left(newline);
        m_buffer.remove(0, newline + 1);
        const auto parsed = ProtocolCodec::parseLine(line);
        if (!parsed.ok) {
            writeLog(QStringLiteral("server message rejected: %1").arg(parsed.error));
            continue;
        }
        if (parsed.message.type == QStringLiteral("hello") && parsed.message.seq == 1) {
            m_helloAccepted = true;
            m_uptimeSeconds = 0;
            m_telemetryTimer.start();
            m_heartbeatTimer.start();
            writeLog(QStringLiteral("hello accepted; telemetry started"));
            continue;
        }
        if (!m_helloAccepted) {
            writeLog(QStringLiteral("ignored message before server hello acknowledgement"));
            continue;
        }
        if (parsed.message.type == QStringLiteral("command")) {
            processCommand(parsed.message);
        } else if (parsed.message.type == QStringLiteral("error")) {
            writeLog(QStringLiteral("server error: %1")
                         .arg(parsed.message.payload.value(QStringLiteral("detail")).toString()));
        }
    }
}

void VirtualDevice::onDisconnected()
{
    writeLog(QStringLiteral("connection closed"));
    QTimer::singleShot(50, QCoreApplication::instance(), &QCoreApplication::quit);
}

void VirtualDevice::sendTelemetry()
{
    ++m_telemetryCount;
    const quint64 seq = nextSeq(QStringLiteral("telemetry"));
    const bool periodicDrop = m_options.dropEvery > 0
        && static_cast<int>(m_telemetryCount) % m_options.dropEvery == 0;
    const bool injectedDrop = m_injectedDropsRemaining > 0;
    if (injectedDrop) {
        --m_injectedDropsRemaining;
    }
    if (periodicDrop || injectedDrop) {
        writeLog(QStringLiteral("telemetry seq=%1 deliberately dropped").arg(seq));
        return;
    }

    int delay = m_options.latencyMs;
    if (m_injectedDelaysRemaining > 0) {
        --m_injectedDelaysRemaining;
        delay = qMax(delay, m_injectedDelayMs);
    }
    sendMessage(ProtocolCodec::telemetry(m_options.deviceId, makeTelemetryPayload(), seq), delay);
}

void VirtualDevice::sendHeartbeat()
{
    ++m_uptimeSeconds;
    auto message = ProtocolCodec::heartbeat(
        m_options.deviceId, nextSeq(QStringLiteral("heartbeat")));
    message.payload.insert(QStringLiteral("uptime_s"), static_cast<qint64>(m_uptimeSeconds));
    message.payload.insert(QStringLiteral("rssi"), -48 - static_cast<int>(m_telemetryCount % 12));
    sendMessage(message);
}

quint64 VirtualDevice::nextSeq(const QString &messageType)
{
    return ++m_sequences[messageType];
}

QJsonObject VirtualDevice::makeTelemetryPayload() const
{
    const double phase = (static_cast<double>(m_telemetryCount) + m_options.seed * 3.7) / 7.0;
    const double temperature = 22.0 + qSin(phase) * 1.8 + (m_options.seed % 3) * 0.4;
    const double humidity = 52.0 + qCos(phase * 0.7) * 6.0;
    const double co2 = 610.0 + qSin(phase * 1.3) * 75.0;
    const double battery = qMax(28.0, 94.0 - m_telemetryCount * 0.04);
    const double power = qMax(0.8, 7.5 + qSin(phase * 1.8) * 2.6);
    const int rssi = -46 - static_cast<int>(m_telemetryCount % 15);

    return QJsonObject{
        {QStringLiteral("temperature"), qRound(temperature * 100.0) / 100.0},
        {QStringLiteral("humidity"), qRound(humidity * 100.0) / 100.0},
        {QStringLiteral("co2"), qRound(co2)},
        {QStringLiteral("battery"), qRound(battery * 100.0) / 100.0},
        {QStringLiteral("power_w"), qRound(power * 100.0) / 100.0},
        {QStringLiteral("rssi"), rssi},
        {QStringLiteral("mode"), QStringLiteral("auto")},
    };
}

void VirtualDevice::processCommand(const ProtocolMessage &message)
{
    const QString command = message.payload.value(QStringLiteral("command")).toString();
    const QJsonObject params = message.payload.value(QStringLiteral("params")).toObject();
    writeLog(QStringLiteral("command seq=%1 command=%2").arg(message.seq).arg(command));

    if (command == QStringLiteral("inject_fault")) {
        const QString mode = params.value(QStringLiteral("mode")).toString();
        if (mode == QStringLiteral("drop_telemetry")) {
            m_injectedDropsRemaining = qMax(1, params.value(QStringLiteral("count")).toInt(3));
            sendAck(message,
                    true,
                    QStringLiteral("drop_telemetry scheduled for %1 samples")
                        .arg(m_injectedDropsRemaining));
        } else if (mode == QStringLiteral("delay_telemetry")) {
            m_injectedDelaysRemaining = qMax(1, params.value(QStringLiteral("count")).toInt(2));
            m_injectedDelayMs = qMax(200, params.value(QStringLiteral("delay_ms")).toInt(1800));
            sendAck(message,
                    true,
                    QStringLiteral("delay_telemetry scheduled for %1 samples")
                        .arg(m_injectedDelaysRemaining));
        } else if (mode == QStringLiteral("disconnect")) {
            sendAck(message, true, QStringLiteral("disconnect scheduled"));
            const int delay = qMax(50, params.value(QStringLiteral("delay_ms")).toInt(350));
            QTimer::singleShot(delay, this, [this] { m_socket.abort(); });
        } else {
            sendAck(message, false, QStringLiteral("unsupported fault mode"));
        }
        return;
    }

    if (command == QStringLiteral("set_mode")) {
        const QString mode = params.value(QStringLiteral("mode")).toString(QStringLiteral("manual"));
        sendAck(message, true, QStringLiteral("mode=%1").arg(mode));
    } else if (command == QStringLiteral("set_power")) {
        const bool enabled = params.value(QStringLiteral("enabled")).toBool(true);
        sendAck(message,
                true,
                QStringLiteral("power=%1").arg(enabled ? QStringLiteral("on")
                                                        : QStringLiteral("off")));
    } else if (command == QStringLiteral("set_threshold")) {
        const double threshold = params.value(QStringLiteral("value")).toDouble();
        sendAck(message,
                true,
                QStringLiteral("threshold=%1").arg(threshold, 0, 'f', 1));
    } else {
        sendAck(message, false, QStringLiteral("unknown command"));
    }
}

void VirtualDevice::sendMessage(const ProtocolMessage &message, int delayMs)
{
    const QByteArray payload = message.toJsonLine();
    auto write = [this, payload, type = message.type, seq = message.seq] {
        if (m_socket.state() != QAbstractSocket::ConnectedState) {
            return;
        }
        m_socket.write(payload);
        m_socket.flush();
        if (m_options.verbose) {
            writeLog(QStringLiteral("TX %1 seq=%2 %3")
                         .arg(type)
                         .arg(seq)
                         .arg(QString::fromUtf8(payload).trimmed()));
        }
    };
    if (delayMs > 0) {
        QTimer::singleShot(delayMs, this, write);
    } else {
        write();
    }
}

void VirtualDevice::sendAck(const ProtocolMessage &command,
                            bool success,
                            const QString &detail)
{
    const QString commandName = command.payload.value(QStringLiteral("command")).toString();
    sendMessage(ProtocolCodec::ack(
        m_options.deviceId,
        command.seq,
        commandName,
        success,
        detail,
        nextSeq(QStringLiteral("ack"))));
}

void VirtualDevice::writeLog(const QString &line) const
{
    QTextStream(stdout) << QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz"))
                        << QStringLiteral(" [%1] ").arg(m_options.deviceId) << line << Qt::endl;
}
