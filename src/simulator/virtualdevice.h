#pragma once

#include "common/protocol.h"

#include <QHash>
#include <QObject>
#include <QTimer>
#include <QTcpSocket>

struct SimulatorOptions
{
    QString host = QStringLiteral("127.0.0.1");
    quint16 port = 5050;
    QString deviceId = QStringLiteral("sensor-01");
    QString deviceType = QStringLiteral("sensor");
    int telemetryIntervalMs = 1000;
    int heartbeatIntervalMs = 3000;
    int latencyMs = 0;
    int dropEvery = 0;
    int disconnectAfterSeconds = 0;
    int seed = 1;
    bool invalidOnce = false;
    bool verbose = false;
};

class VirtualDevice : public QObject
{
    Q_OBJECT

public:
    explicit VirtualDevice(const SimulatorOptions &options, QObject *parent = nullptr);
    void start();

private slots:
    void onConnected();
    void onReadyRead();
    void onDisconnected();
    void sendTelemetry();
    void sendHeartbeat();

private:
    quint64 nextSeq(const QString &messageType);
    QJsonObject makeTelemetryPayload() const;
    void processCommand(const ProtocolMessage &message);
    void sendMessage(const ProtocolMessage &message, int delayMs = 0);
    void sendAck(const ProtocolMessage &command, bool success, const QString &detail);
    void writeLog(const QString &line) const;

    SimulatorOptions m_options;
    QTcpSocket m_socket;
    QByteArray m_buffer;
    QTimer m_telemetryTimer;
    QTimer m_heartbeatTimer;
    QHash<QString, quint64> m_sequences;
    quint64 m_telemetryCount = 0;
    int m_injectedDropsRemaining = 0;
    int m_injectedDelaysRemaining = 0;
    int m_injectedDelayMs = 0;
    quint64 m_uptimeSeconds = 0;
    bool m_helloAccepted = false;
};
