#pragma once

#include "common/protocol.h"

#include <QObject>
#include <QSqlDatabase>
#include <QVariantMap>

class DatabaseWorker : public QObject
{
    Q_OBJECT

public:
    explicit DatabaseWorker(const QString &databasePath, QObject *parent = nullptr);

public slots:
    void initialize();
    void shutdown();
    void saveTelemetry(const TelemetrySample &sample);
    void saveCommunication(const CommRecord &record);
    void saveAlarm(const AlarmRecord &record);
    void saveCommand(const QString &deviceId,
                     quint64 seq,
                     const QString &command,
                     const QString &paramsJson,
                     qint64 timestampMs);
    void resolveCommand(const CommandResolution &resolution);
    void saveDeviceState(const DeviceState &state);
    void loadHistory(const QString &deviceId, int limit);
    void emitPersistenceStats();

signals:
    void initialized(bool ok, const QString &message);
    void historyReady(const QString &deviceId, const QList<TelemetrySample> &samples);
    void persistenceStatsReady(const QVariantMap &stats);
    void writeFailed(const QString &message);

private:
    bool openDatabase(QString *error);
    bool execute(const QString &sql, const QVariantList &values = {});

    QString m_databasePath;
    QString m_connectionName;
    QSqlDatabase m_database;
};
