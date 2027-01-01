#pragma once

#include "common/protocol.h"

#include <QMainWindow>
#include <QVariantMap>

class AlarmTableModel;
class AppController;
class CommunicationFilterProxyModel;
class CommunicationLogModel;
class DatabaseWorker;
class DeviceFilterProxyModel;
class DeviceTableModel;
class QFrame;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QStandardItemModel;
class QTableView;
class QTableWidget;
class QTextEdit;
class QThread;
class QModelIndex;
class QLineSeries;
class QValueAxis;
class QChart;
class SimulatorLauncher;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(quint16 port,
                        const QString &dataDirectory,
                        const QString &simulatorLogDirectory,
                        QWidget *parent = nullptr);
    ~MainWindow() override;

    AppController *controller() const { return m_controller; }
    DeviceTableModel *deviceModel() const { return m_deviceModel; }
    SimulatorLauncher *launcher() const { return m_launcher; }
    const QVariantMap &lastPersistenceStats() const { return m_lastPersistenceStats; }

    bool captureWindow(const QString &path);
    void runAutoDemo(const QString &outputDirectory);
    void selectDevice(const QString &deviceId);

private slots:
    void onDeviceChanged(const DeviceState &state);
    void onTelemetryReceived(const TelemetrySample &sample);
    void onCommunicationLogged(const CommRecord &record);
    void onAlarmRaised(const AlarmRecord &record);
    void onCommandResolved(const CommandResolution &resolution);
    void onListeningChanged(bool listening, quint16 port, const QString &message);
    void onHistoryReady(const QString &deviceId, const QList<TelemetrySample> &samples);
    void onPersistenceStatsReady(const QVariantMap &stats);
    void runSelfTests();

private:
    QWidget *buildSidebar();
    QWidget *buildTopBar();
    QWidget *buildOverviewPage();
    QWidget *buildDevicePage();
    QWidget *buildCommunicationPage();
    QWidget *buildTestPage();
    QFrame *createMetricCard(const QString &title,
                             const QString &subtitle,
                             QLabel **valueLabel,
                             const QString &accent);
    void setupConnections();
    void setupDatabase(const QString &dataDirectory);
    void startServer();
    void updateOverviewMetrics();
    void updateDetailState(const DeviceState &state);
    void appendChartSample(const TelemetrySample &sample);
    void refreshSelectedDeviceFromTable();
    void sendSelectedCommand(const QString &command, const QJsonObject &params);
    void showLogRaw(QModelIndex proxyIndex);
    void exportCommunicationCsv();
    void navigateTo(int page);
    void showToast(const QString &message, bool error = false);

    quint16 m_requestedPort = 5050;
    QString m_dataDirectory;
    AppController *m_controller = nullptr;
    SimulatorLauncher *m_launcher = nullptr;
    DatabaseWorker *m_databaseWorker = nullptr;
    QThread *m_databaseThread = nullptr;
    DeviceTableModel *m_deviceModel = nullptr;
    DeviceFilterProxyModel *m_deviceProxy = nullptr;
    CommunicationLogModel *m_communicationModel = nullptr;
    CommunicationFilterProxyModel *m_communicationProxy = nullptr;
    AlarmTableModel *m_alarmModel = nullptr;

    QListWidget *m_navigation = nullptr;
    QStackedWidget *m_pages = nullptr;
    QLabel *m_pageTitle = nullptr;
    QLabel *m_pageSubtitle = nullptr;
    QLabel *m_serverBadge = nullptr;
    QPushButton *m_serverButton = nullptr;
    QLabel *m_statusMessage = nullptr;
    QLabel *m_metricOnline = nullptr;
    QLabel *m_metricMessages = nullptr;
    QLabel *m_metricAlarms = nullptr;
    QLabel *m_metricCommands = nullptr;
    QLineEdit *m_deviceSearch = nullptr;
    QComboBox *m_deviceStatusFilter = nullptr;
    QComboBox *m_deviceTypeFilter = nullptr;
    QTableView *m_deviceTable = nullptr;
    QTableView *m_alarmTable = nullptr;

    QLabel *m_detailName = nullptr;
    QLabel *m_detailMeta = nullptr;
    QLabel *m_detailStatus = nullptr;
    QLabel *m_detailSummary = nullptr;
    QLabel *m_detailTemperature = nullptr;
    QLabel *m_detailHumidity = nullptr;
    QLabel *m_detailCo2 = nullptr;
    QLabel *m_detailBattery = nullptr;
    QLabel *m_detailPower = nullptr;
    QLabel *m_detailRssi = nullptr;
    QLabel *m_commandFeedback = nullptr;
    QComboBox *m_modeCombo = nullptr;
    QCheckBox *m_powerCheck = nullptr;
    QSpinBox *m_thresholdSpin = nullptr;
    QChart *m_chart = nullptr;
    QLineSeries *m_temperatureSeries = nullptr;
    QLineSeries *m_humiditySeries = nullptr;
    QValueAxis *m_timeAxis = nullptr;
    QValueAxis *m_valueAxis = nullptr;
    QString m_currentDeviceId;

    QLineEdit *m_logSearch = nullptr;
    QComboBox *m_logDirectionFilter = nullptr;
    QComboBox *m_logStatusFilter = nullptr;
    QTableView *m_logTable = nullptr;
    QTextEdit *m_logRaw = nullptr;
    QTableWidget *m_selfTestTable = nullptr;
    QLabel *m_selfTestSummary = nullptr;
    QLabel *m_integrationCounters = nullptr;

    qint64 m_messageCounter = 0;
    int m_alarmCounter = 0;
    int m_successfulCommands = 0;
    int m_failedCommands = 0;
    int m_selfTestsPassed = 0;
    int m_selfTestsTotal = 0;
    int m_demoInitialOnline = 0;
    QVariantMap m_lastPersistenceStats;
};
