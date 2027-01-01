#pragma once

#include "common/protocol.h"

#include <QAbstractTableModel>
#include <QSortFilterProxyModel>
#include <QVector>

class DeviceTableModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    enum Column {
        OnlineColumn,
        DeviceIdColumn,
        TypeColumn,
        TemperatureColumn,
        HumidityColumn,
        Co2Column,
        BatteryColumn,
        LastSeenColumn,
        SeqColumn,
        ColumnCount,
    };

    explicit DeviceTableModel(QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;

    void upsert(const DeviceState &state);
    void setOnline(const QString &deviceId, bool online);
    void clear();
    DeviceState deviceAt(int row) const;
    DeviceState deviceById(const QString &deviceId) const;
    int rowForDevice(const QString &deviceId) const;
    int onlineCount() const;
    int totalCount() const;

private:
    QVector<DeviceState> m_devices;
};

class DeviceFilterProxyModel : public QSortFilterProxyModel
{
    Q_OBJECT

public:
    explicit DeviceFilterProxyModel(QObject *parent = nullptr);
    void setStatusFilter(int status);
    void setTypeFilter(const QString &type);

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;

private:
    int m_statusFilter = -1;
    QString m_typeFilter;
};

class CommunicationLogModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    enum Column {
        TimeColumn,
        DirectionColumn,
        DeviceColumn,
        TypeColumn,
        SeqColumn,
        StatusColumn,
        SummaryColumn,
        ColumnCount,
    };

    explicit CommunicationLogModel(QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;
    void prepend(const CommRecord &record);
    void clear();
    const QVector<CommRecord> &records() const { return m_records; }

private:
    QVector<CommRecord> m_records;
};

class CommunicationFilterProxyModel : public QSortFilterProxyModel
{
    Q_OBJECT

public:
    explicit CommunicationFilterProxyModel(QObject *parent = nullptr);
    void setDirectionFilter(const QString &direction);
    void setStatusFilter(const QString &status);

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;

private:
    QString m_direction;
    QString m_status;
};

class AlarmTableModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    enum Column {
        TimeColumn,
        DeviceColumn,
        SeverityColumn,
        CodeColumn,
        MessageColumn,
        ColumnCount,
    };

    explicit AlarmTableModel(QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;
    void prepend(const AlarmRecord &record);
    void acknowledgeAll();
    void clear();

private:
    QVector<AlarmRecord> m_records;
};
