#include "server/models.h"

#include <QBrush>
#include <QColor>
#include <QDateTime>
#include <QFont>

namespace {

QString relativeTime(qint64 timestampMs)
{
    if (timestampMs <= 0) {
        return QStringLiteral("—");
    }
    const qint64 seconds = QDateTime::fromMSecsSinceEpoch(timestampMs).secsTo(QDateTime::currentDateTime());
    if (seconds < 2) {
        return QStringLiteral("刚刚");
    }
    if (seconds < 60) {
        return QStringLiteral("%1 秒前").arg(seconds);
    }
    if (seconds < 3600) {
        return QStringLiteral("%1 分钟前").arg(seconds / 60);
    }
    return QDateTime::fromMSecsSinceEpoch(timestampMs).toString(QStringLiteral("HH:mm:ss"));
}

QString clockTime(qint64 timestampMs)
{
    return QDateTime::fromMSecsSinceEpoch(timestampMs).toString(QStringLiteral("HH:mm:ss.zzz"));
}

} // namespace

DeviceTableModel::DeviceTableModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

int DeviceTableModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_devices.size();
}

int DeviceTableModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QVariant DeviceTableModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_devices.size()) {
        return {};
    }
    const DeviceState &state = m_devices.at(index.row());
    if (role == Qt::UserRole) {
        return state.deviceId;
    }
    if (role == Qt::ForegroundRole) {
        if (index.column() == OnlineColumn) {
            return QBrush(state.online ? QColor(QStringLiteral("#15803D"))
                                       : QColor(QStringLiteral("#B91C1C")));
        }
        if (index.column() == BatteryColumn && state.battery < 35.0) {
            return QBrush(QColor(QStringLiteral("#B45309")));
        }
    }
    if (role == Qt::FontRole && index.column() == DeviceIdColumn) {
        QFont font;
        font.setBold(true);
        return font;
    }
    if (role == Qt::TextAlignmentRole) {
        if (index.column() == DeviceIdColumn || index.column() == TypeColumn
            || index.column() == LastSeenColumn) {
            return int(Qt::AlignLeft | Qt::AlignVCenter);
        }
        return int(Qt::AlignCenter);
    }
    if (role != Qt::DisplayRole) {
        return {};
    }
    switch (index.column()) {
    case OnlineColumn:
        return state.online ? QStringLiteral("● 在线") : QStringLiteral("● 离线");
    case DeviceIdColumn:
        return state.deviceId;
    case TypeColumn:
        return state.deviceType;
    case TemperatureColumn:
        return QStringLiteral("%1 °C").arg(state.temperature, 0, 'f', 1);
    case HumidityColumn:
        return QStringLiteral("%1 %").arg(state.humidity, 0, 'f', 0);
    case Co2Column:
        return QStringLiteral("%1 ppm").arg(state.co2, 0, 'f', 0);
    case BatteryColumn:
        return QStringLiteral("%1 %").arg(state.battery, 0, 'f', 0);
    case LastSeenColumn:
        return relativeTime(state.lastSeenMs);
    case SeqColumn:
        return QString::number(state.lastSeq);
    default:
        return {};
    }
}

QVariant DeviceTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
        return QAbstractTableModel::headerData(section, orientation, role);
    }
    static const QStringList headers = {
        QStringLiteral("状态"),
        QStringLiteral("设备标识"),
        QStringLiteral("类型"),
        QStringLiteral("温度"),
        QStringLiteral("湿度"),
        QStringLiteral("CO₂"),
        QStringLiteral("电量"),
        QStringLiteral("最后活跃"),
        QStringLiteral("序号"),
    };
    return headers.value(section);
}

Qt::ItemFlags DeviceTableModel::flags(const QModelIndex &index) const
{
    return index.isValid()
        ? QAbstractTableModel::flags(index)
        : Qt::ItemFlags(Qt::NoItemFlags);
}

void DeviceTableModel::upsert(const DeviceState &state)
{
    const int row = rowForDevice(state.deviceId);
    if (row >= 0) {
        m_devices[row] = state;
        emit dataChanged(index(row, 0), index(row, ColumnCount - 1));
        return;
    }
    beginInsertRows({}, m_devices.size(), m_devices.size());
    m_devices.append(state);
    endInsertRows();
}

void DeviceTableModel::setOnline(const QString &deviceId, bool online)
{
    const int row = rowForDevice(deviceId);
    if (row < 0) {
        return;
    }
    m_devices[row].online = online;
    emit dataChanged(index(row, OnlineColumn), index(row, LastSeenColumn));
}

void DeviceTableModel::clear()
{
    beginResetModel();
    m_devices.clear();
    endResetModel();
}

DeviceState DeviceTableModel::deviceAt(int row) const
{
    return row >= 0 && row < m_devices.size() ? m_devices.at(row) : DeviceState{};
}

DeviceState DeviceTableModel::deviceById(const QString &deviceId) const
{
    const int row = rowForDevice(deviceId);
    return row >= 0 ? m_devices.at(row) : DeviceState{};
}

int DeviceTableModel::rowForDevice(const QString &deviceId) const
{
    for (int row = 0; row < m_devices.size(); ++row) {
        if (m_devices.at(row).deviceId == deviceId) {
            return row;
        }
    }
    return -1;
}

int DeviceTableModel::onlineCount() const
{
    return static_cast<int>(
        std::count_if(m_devices.cbegin(), m_devices.cend(), [](const DeviceState &state) {
            return state.online;
        }));
}

int DeviceTableModel::totalCount() const
{
    return m_devices.size();
}

DeviceFilterProxyModel::DeviceFilterProxyModel(QObject *parent)
    : QSortFilterProxyModel(parent)
{
    setDynamicSortFilter(true);
    setSortCaseSensitivity(Qt::CaseInsensitive);
}

void DeviceFilterProxyModel::setStatusFilter(int status)
{
    beginFilterChange();
    m_statusFilter = status;
    endFilterChange();
}

void DeviceFilterProxyModel::setTypeFilter(const QString &type)
{
    beginFilterChange();
    m_typeFilter = type == QStringLiteral("全部类型") ? QString() : type;
    endFilterChange();
}

bool DeviceFilterProxyModel::filterAcceptsRow(int sourceRow,
                                               const QModelIndex &sourceParent) const
{
    const QModelIndex idIndex = sourceModel()->index(sourceRow, DeviceTableModel::DeviceIdColumn, sourceParent);
    const QModelIndex statusIndex = sourceModel()->index(sourceRow, DeviceTableModel::OnlineColumn, sourceParent);
    const QModelIndex typeIndex = sourceModel()->index(sourceRow, DeviceTableModel::TypeColumn, sourceParent);
    const QString id = idIndex.data(Qt::UserRole).toString();
    const bool online = statusIndex.data().toString().contains(QStringLiteral("在线"));
    const QString type = typeIndex.data().toString();
    const QString expression = filterRegularExpression().pattern();
    const bool textMatch = expression.isEmpty()
        || id.contains(filterRegularExpression())
        || type.contains(filterRegularExpression());
    const bool statusMatch = m_statusFilter < 0
        || (m_statusFilter == 1 && online)
        || (m_statusFilter == 0 && !online);
    return textMatch && statusMatch && (m_typeFilter.isEmpty() || type == m_typeFilter);
}

CommunicationLogModel::CommunicationLogModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

int CommunicationLogModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_records.size();
}

int CommunicationLogModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QVariant CommunicationLogModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_records.size()) {
        return {};
    }
    const CommRecord &record = m_records.at(index.row());
    if (role == Qt::ForegroundRole) {
        if (index.column() == DirectionColumn) {
            return QBrush(record.direction == QStringLiteral("RX")
                              ? QColor(QStringLiteral("#0F766E"))
                              : QColor(QStringLiteral("#1D4ED8")));
        }
        if (index.column() == StatusColumn && record.status == QStringLiteral("invalid")) {
            return QBrush(QColor(QStringLiteral("#B91C1C")));
        }
    }
    if (role == Qt::FontRole && index.column() == DirectionColumn) {
        QFont font;
        font.setBold(true);
        return font;
    }
    if (role == Qt::TextAlignmentRole) {
        return int(Qt::AlignLeft | Qt::AlignVCenter);
    }
    if (role == Qt::ToolTipRole) {
        return record.raw;
    }
    if (role != Qt::DisplayRole) {
        return {};
    }
    switch (index.column()) {
    case TimeColumn:
        return clockTime(record.timestampMs);
    case DirectionColumn:
        return record.direction;
    case DeviceColumn:
        return record.deviceId;
    case TypeColumn:
        return record.messageType;
    case SeqColumn:
        return record.seq == 0 ? QStringLiteral("—") : QString::number(record.seq);
    case StatusColumn:
        return record.status;
    case SummaryColumn:
        return record.summary;
    default:
        return {};
    }
}

QVariant CommunicationLogModel::headerData(int section,
                                            Qt::Orientation orientation,
                                            int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
        return QAbstractTableModel::headerData(section, orientation, role);
    }
    static const QStringList headers = {
        QStringLiteral("时间"),
        QStringLiteral("方向"),
        QStringLiteral("设备"),
        QStringLiteral("消息类型"),
        QStringLiteral("序号"),
        QStringLiteral("状态"),
        QStringLiteral("解析摘要"),
    };
    return headers.value(section);
}

void CommunicationLogModel::prepend(const CommRecord &record)
{
    beginInsertRows({}, 0, 0);
    m_records.prepend(record);
    endInsertRows();
    constexpr int maxRows = 1500;
    if (m_records.size() > maxRows) {
        beginRemoveRows({}, maxRows, m_records.size() - 1);
        m_records.resize(maxRows);
        endRemoveRows();
    }
}

void CommunicationLogModel::clear()
{
    beginResetModel();
    m_records.clear();
    endResetModel();
}

CommunicationFilterProxyModel::CommunicationFilterProxyModel(QObject *parent)
    : QSortFilterProxyModel(parent)
{
    setDynamicSortFilter(true);
}

void CommunicationFilterProxyModel::setDirectionFilter(const QString &direction)
{
    beginFilterChange();
    m_direction = direction == QStringLiteral("全部方向") ? QString() : direction;
    endFilterChange();
}

void CommunicationFilterProxyModel::setStatusFilter(const QString &status)
{
    beginFilterChange();
    m_status = status == QStringLiteral("全部状态") ? QString() : status;
    endFilterChange();
}

bool CommunicationFilterProxyModel::filterAcceptsRow(int sourceRow,
                                                      const QModelIndex &sourceParent) const
{
    auto *model = qobject_cast<CommunicationLogModel *>(sourceModel());
    if (!model || sourceRow < 0 || sourceRow >= model->records().size()) {
        return false;
    }
    const CommRecord &record = model->records().at(sourceRow);
    const QString text = filterRegularExpression().pattern();
    const bool textMatch = text.isEmpty()
        || record.deviceId.contains(filterRegularExpression())
        || record.messageType.contains(filterRegularExpression())
        || record.summary.contains(filterRegularExpression())
        || record.raw.contains(filterRegularExpression());
    return textMatch && (m_direction.isEmpty() || record.direction == m_direction)
        && (m_status.isEmpty() || record.status == m_status);
}

AlarmTableModel::AlarmTableModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

int AlarmTableModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_records.size();
}

int AlarmTableModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QVariant AlarmTableModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_records.size()) {
        return {};
    }
    const AlarmRecord &record = m_records.at(index.row());
    if (role == Qt::ForegroundRole && index.column() == SeverityColumn) {
        const QColor color = record.severity == QStringLiteral("高")
            ? QColor(QStringLiteral("#B91C1C"))
            : QColor(QStringLiteral("#B45309"));
        return QBrush(color);
    }
    if (role != Qt::DisplayRole) {
        return {};
    }
    switch (index.column()) {
    case TimeColumn:
        return clockTime(record.timestampMs);
    case DeviceColumn:
        return record.deviceId;
    case SeverityColumn:
        return record.severity;
    case CodeColumn:
        return record.code;
    case MessageColumn:
        return record.message;
    default:
        return {};
    }
}

QVariant AlarmTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
        return QAbstractTableModel::headerData(section, orientation, role);
    }
    static const QStringList headers = {
        QStringLiteral("时间"),
        QStringLiteral("设备"),
        QStringLiteral("等级"),
        QStringLiteral("事件码"),
        QStringLiteral("说明"),
    };
    return headers.value(section);
}

void AlarmTableModel::prepend(const AlarmRecord &record)
{
    beginInsertRows({}, 0, 0);
    m_records.prepend(record);
    endInsertRows();
}

void AlarmTableModel::acknowledgeAll()
{
    for (AlarmRecord &record : m_records) {
        record.acknowledged = true;
    }
    if (!m_records.isEmpty()) {
        emit dataChanged(index(0, 0), index(m_records.size() - 1, ColumnCount - 1));
    }
}

void AlarmTableModel::clear()
{
    beginResetModel();
    m_records.clear();
    endResetModel();
}
