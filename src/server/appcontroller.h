#pragma once

#include "common/protocol.h"

#include <QHash>
#include <QObject>
#include <QTcpServer>
#include <QTimer>

class QTcpSocket;

class AppController : public QObject
{
    Q_OBJECT

public:
    explicit AppController(QObject *parent = nullptr);

    bool start(quint16 port);
    void stop();
    bool isListening() const;
    quint16 listeningPort() const;
    QString lastError() const;

    bool sendCommand(const QString &deviceId,
                     const QString &command,
                     const QJsonObject &params,
                     quint64 *outSeq = nullptr);
    bool injectFault(const QString &deviceId,
                     const QString &mode,
                     const QJsonObject &params,
                     quint64 *outSeq = nullptr);
    QList<DeviceState> deviceStates() const;
    int invalidMessageCount() const { return m_invalidMessageCount; }
    int sequenceGapCount() const { return m_sequenceGapCount; }
    int commandSuccessCount() const { return m_commandSuccessCount; }
    int commandFailureCount() const { return m_commandFailureCount; }
    int offlineAlarmCount() const { return m_offlineAlarmCount; }

signals:
    void listeningChanged(bool listening, quint16 port, const QString &message);
    void deviceChanged(const DeviceState &state);
    void telemetryReceived(const TelemetrySample &sample);
    void communicationLogged(const CommRecord &record);
    void alarmRaised(const AlarmRecord &record);
    void commandSent(const QString &deviceId,
                     quint64 seq,
                     const QString &command,
                     const QString &paramsJson,
                     qint64 timestampMs);
    void commandResolved(const CommandResolution &resolution);

private slots:
    void onNewConnection();
    void onReadyRead();
    void onDisconnected();
    void sweepHeartbeats();
    void sweepCommands();

private:
    struct Session
    {
        QString deviceId;
        QByteArray buffer;
        QHash<QString, quint64> lastSeqByType;
        qint64 connectedAtMs = 0;
        qint64 lastMessageMs = 0;
        qint64 lastHeartbeatMs = 0;
        bool timeoutAlarmed = false;
    };

    struct PendingCommand
    {
        QString deviceId;
        quint64 seq = 0;
        QString command;
        qint64 sentAtMs = 0;
    };

    void handleFrame(QTcpSocket *socket, const QByteArray &line);
    void handleHello(QTcpSocket *socket, Session &session, const ProtocolMessage &message);
    void handleHeartbeat(QTcpSocket *socket, Session &session, const ProtocolMessage &message);
    void handleTelemetry(QTcpSocket *socket, Session &session, const ProtocolMessage &message);
    void handleEvent(QTcpSocket *socket, Session &session, const ProtocolMessage &message);
    void handleAck(QTcpSocket *socket, Session &session, const ProtocolMessage &message);
    void handleInvalidFrame(QTcpSocket *socket, const QByteArray &line, const QString &error);
    void sendProtocolMessage(QTcpSocket *socket, const ProtocolMessage &message);
    void logRecord(const CommRecord &record);
    void raiseAlarm(const QString &deviceId,
                    const QString &severity,
                    const QString &code,
                    const QString &message);
    DeviceState *stateFor(const QString &deviceId);
    QTcpSocket *socketForDevice(const QString &deviceId) const;
    QString pendingKey(const QString &deviceId, quint64 seq) const;

    QTcpServer m_server;
    QTimer m_heartbeatTimer;
    QTimer m_commandTimer;
    QHash<QTcpSocket *, Session> m_sessions;
    QHash<QString, DeviceState> m_states;
    QHash<QString, PendingCommand> m_pendingCommands;
    quint64 m_nextCommandSeq = 10000;
    qint64 m_heartbeatTimeoutMs = 6000;
    qint64 m_commandTimeoutMs = 3000;
    int m_invalidMessageCount = 0;
    int m_sequenceGapCount = 0;
    int m_commandSuccessCount = 0;
    int m_commandFailureCount = 0;
    int m_offlineAlarmCount = 0;
};
