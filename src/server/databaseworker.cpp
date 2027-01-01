#include "server/databaseworker.h"

#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSqlError>
#include <QSqlQuery>
#include <QThread>

DatabaseWorker::DatabaseWorker(const QString &databasePath, QObject *parent)
    : QObject(parent)
    , m_databasePath(databasePath)
    , m_connectionName(QStringLiteral("device_lab_worker_%1")
                           .arg(reinterpret_cast<quintptr>(QThread::currentThreadId())))
{
}

void DatabaseWorker::initialize()
{
    QString error;
    const bool ok = openDatabase(&error);
    emit initialized(ok, error);
}

void DatabaseWorker::shutdown()
{
    if (m_database.isOpen()) {
        m_database.close();
    }
    m_database = QSqlDatabase();
    if (QSqlDatabase::contains(m_connectionName)) {
        QSqlDatabase::removeDatabase(m_connectionName);
    }
}

bool DatabaseWorker::openDatabase(QString *error)
{
    const QFileInfo fileInfo(m_databasePath);
    if (!QDir().mkpath(fileInfo.absolutePath())) {
        *error = QStringLiteral("无法创建数据库目录");
        return false;
    }
    m_database = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
    m_database.setDatabaseName(m_databasePath);
    if (!m_database.open()) {
        *error = m_database.lastError().text();
        return false;
    }

    const QStringList statements = {
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS devices ("
            "device_id TEXT PRIMARY KEY, device_type TEXT, firmware TEXT, online INTEGER, "
            "mode TEXT, temperature REAL, humidity REAL, co2 REAL, battery REAL, "
            "power_w REAL, rssi INTEGER, last_seq INTEGER, last_seen_ms INTEGER, "
            "last_heartbeat_ms INTEGER, last_summary TEXT)"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS telemetry ("
            "id INTEGER PRIMARY KEY AUTOINCREMENT, device_id TEXT NOT NULL, "
            "timestamp_ms INTEGER NOT NULL, seq INTEGER NOT NULL, temperature REAL, "
            "humidity REAL, co2 REAL, battery REAL, power_w REAL)"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS communications ("
            "id INTEGER PRIMARY KEY AUTOINCREMENT, timestamp_ms INTEGER, direction TEXT, "
            "device_id TEXT, msg_type TEXT, seq INTEGER, status TEXT, summary TEXT, raw TEXT)"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS alarms ("
            "id INTEGER PRIMARY KEY AUTOINCREMENT, timestamp_ms INTEGER, device_id TEXT, "
            "severity TEXT, code TEXT, message TEXT, acknowledged INTEGER DEFAULT 0)"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS commands ("
            "id INTEGER PRIMARY KEY AUTOINCREMENT, device_id TEXT, seq INTEGER, "
            "command TEXT, params_json TEXT, timestamp_ms INTEGER, status TEXT DEFAULT 'pending', "
            "detail TEXT, resolved_ms INTEGER, UNIQUE(device_id, seq))"),
        QStringLiteral(
            "CREATE INDEX IF NOT EXISTS idx_telemetry_device_time "
            "ON telemetry(device_id, timestamp_ms)"),
        QStringLiteral(
            "CREATE INDEX IF NOT EXISTS idx_comm_time ON communications(timestamp_ms)"),
        QStringLiteral(
            "CREATE INDEX IF NOT EXISTS idx_alarm_time ON alarms(timestamp_ms)"),
    };
    for (const QString &statement : statements) {
        if (!execute(statement)) {
            *error = m_database.lastError().text();
            return false;
        }
    }
    execute(QStringLiteral("PRAGMA journal_mode=WAL"));
    execute(QStringLiteral("PRAGMA synchronous=NORMAL"));
    execute(QStringLiteral("PRAGMA busy_timeout=3000"));
    return true;
}

bool DatabaseWorker::execute(const QString &sql, const QVariantList &values)
{
    QSqlQuery query(m_database);
    if (!query.prepare(sql)) {
        emit writeFailed(query.lastError().text());
        return false;
    }
    for (const QVariant &value : values) {
        query.addBindValue(value);
    }
    if (!query.exec()) {
        emit writeFailed(query.lastError().text());
        return false;
    }
    return true;
}

void DatabaseWorker::saveTelemetry(const TelemetrySample &sample)
{
    if (!m_database.isOpen()) {
        return;
    }
    execute(
        QStringLiteral(
            "INSERT INTO telemetry(device_id, timestamp_ms, seq, temperature, humidity, "
            "co2, battery, power_w) VALUES(?, ?, ?, ?, ?, ?, ?, ?)"),
        {
            sample.deviceId,
            sample.timestampMs,
            static_cast<qint64>(sample.seq),
            sample.temperature,
            sample.humidity,
            sample.co2,
            sample.battery,
            sample.powerWatts,
        });
}

void DatabaseWorker::saveCommunication(const CommRecord &record)
{
    if (!m_database.isOpen()) {
        return;
    }
    execute(
        QStringLiteral(
            "INSERT INTO communications(timestamp_ms, direction, device_id, msg_type, "
            "seq, status, summary, raw) VALUES(?, ?, ?, ?, ?, ?, ?, ?)"),
        {
            record.timestampMs,
            record.direction,
            record.deviceId,
            record.messageType,
            static_cast<qint64>(record.seq),
            record.status,
            record.summary,
            record.raw,
        });
}

void DatabaseWorker::saveAlarm(const AlarmRecord &record)
{
    if (!m_database.isOpen()) {
        return;
    }
    execute(
        QStringLiteral(
            "INSERT INTO alarms(timestamp_ms, device_id, severity, code, message, acknowledged) "
            "VALUES(?, ?, ?, ?, ?, ?)"),
        {
            record.timestampMs,
            record.deviceId,
            record.severity,
            record.code,
            record.message,
            record.acknowledged ? 1 : 0,
        });
}

void DatabaseWorker::saveCommand(const QString &deviceId,
                                 quint64 seq,
                                 const QString &command,
                                 const QString &paramsJson,
                                 qint64 timestampMs)
{
    if (!m_database.isOpen()) {
        return;
    }
    execute(
        QStringLiteral(
            "INSERT OR REPLACE INTO commands(device_id, seq, command, params_json, "
            "timestamp_ms, status, detail, resolved_ms) VALUES(?, ?, ?, ?, ?, 'pending', '', 0)"),
        {
            deviceId,
            static_cast<qint64>(seq),
            command,
            paramsJson,
            timestampMs,
        });
}

void DatabaseWorker::resolveCommand(const CommandResolution &resolution)
{
    if (!m_database.isOpen()) {
        return;
    }
    execute(
        QStringLiteral(
            "UPDATE commands SET status=?, detail=?, resolved_ms=? "
            "WHERE device_id=? AND seq=?"),
        {
            resolution.success ? QStringLiteral("success") : QStringLiteral("failed"),
            resolution.detail,
            resolution.timestampMs,
            resolution.deviceId,
            static_cast<qint64>(resolution.seq),
        });
}

void DatabaseWorker::saveDeviceState(const DeviceState &state)
{
    if (!m_database.isOpen()) {
        return;
    }
    execute(
        QStringLiteral(
            "INSERT INTO devices(device_id, device_type, firmware, online, mode, temperature, "
            "humidity, co2, battery, power_w, rssi, last_seq, last_seen_ms, last_heartbeat_ms, "
            "last_summary) VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?) "
            "ON CONFLICT(device_id) DO UPDATE SET device_type=excluded.device_type, "
            "firmware=excluded.firmware, online=excluded.online, mode=excluded.mode, "
            "temperature=excluded.temperature, humidity=excluded.humidity, co2=excluded.co2, "
            "battery=excluded.battery, power_w=excluded.power_w, rssi=excluded.rssi, "
            "last_seq=excluded.last_seq, last_seen_ms=excluded.last_seen_ms, "
            "last_heartbeat_ms=excluded.last_heartbeat_ms, last_summary=excluded.last_summary"),
        {
            state.deviceId,
            state.deviceType,
            state.firmware,
            state.online ? 1 : 0,
            state.mode,
            state.temperature,
            state.humidity,
            state.co2,
            state.battery,
            state.powerWatts,
            state.rssi,
            static_cast<qint64>(state.lastSeq),
            state.lastSeenMs,
            state.lastHeartbeatMs,
            state.lastSummary,
        });
}

void DatabaseWorker::loadHistory(const QString &deviceId, int limit)
{
    QList<TelemetrySample> samples;
    if (m_database.isOpen()) {
        QSqlQuery query(m_database);
        query.prepare(
            QStringLiteral(
                "SELECT device_id, timestamp_ms, seq, temperature, humidity, co2, battery, "
                "power_w FROM telemetry WHERE device_id=? ORDER BY timestamp_ms DESC LIMIT ?"));
        query.addBindValue(deviceId);
        query.addBindValue(qBound(1, limit, 1000));
        if (query.exec()) {
            while (query.next()) {
                TelemetrySample sample;
                sample.deviceId = query.value(0).toString();
                sample.timestampMs = query.value(1).toLongLong();
                sample.seq = static_cast<quint64>(query.value(2).toLongLong());
                sample.temperature = query.value(3).toDouble();
                sample.humidity = query.value(4).toDouble();
                sample.co2 = query.value(5).toDouble();
                sample.battery = query.value(6).toDouble();
                sample.powerWatts = query.value(7).toDouble();
                samples.prepend(sample);
            }
        } else {
            emit writeFailed(query.lastError().text());
        }
    }
    emit historyReady(deviceId, samples);
}

void DatabaseWorker::emitPersistenceStats()
{
    QVariantMap stats;
    if (!m_database.isOpen()) {
        emit persistenceStatsReady(stats);
        return;
    }
    const QStringList tables = {
        QStringLiteral("devices"),
        QStringLiteral("telemetry"),
        QStringLiteral("communications"),
        QStringLiteral("alarms"),
        QStringLiteral("commands"),
    };
    for (const QString &table : tables) {
        QSqlQuery query(m_database);
        if (query.exec(QStringLiteral("SELECT COUNT(*) FROM %1").arg(table)) && query.next()) {
            stats.insert(table, query.value(0).toLongLong());
        }
    }
    QSqlQuery successQuery(m_database);
    if (successQuery.exec(
            QStringLiteral("SELECT COUNT(*) FROM commands WHERE status='success'"))
        && successQuery.next()) {
        stats.insert(QStringLiteral("commands_success"), successQuery.value(0).toLongLong());
    }
    stats.insert(QStringLiteral("database_path"), m_databasePath);
    stats.insert(QStringLiteral("database_bytes"), QFileInfo(m_databasePath).size());
    emit persistenceStatsReady(stats);
}
