#include "server/mainwindow.h"

#include "common/selftest.h"
#include "server/appcontroller.h"
#include "server/databaseworker.h"
#include "server/models.h"
#include "server/simulatorlauncher.h"

#include <QApplication>
#include <QBarCategoryAxis>
#include <QChart>
#include <QChartView>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QFont>
#include <QGridLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QLineSeries>
#include <QListWidget>
#include <QMetaObject>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScrollArea>
#include <QSortFilterProxyModel>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStandardItemModel>
#include <QStatusBar>
#include <QStyle>
#include <QTableView>
#include <QTableWidget>
#include <QTextEdit>
#include <QTextStream>
#include <QThread>
#include <QTimer>
#include <QValueAxis>
#include <QVBoxLayout>
#include <QVersionNumber>
#include <QtMath>

namespace {

QString csvField(QString value)
{
    value.replace(QLatin1Char('"'), QStringLiteral("\"\""));
    return QStringLiteral("\"%1\"").arg(value);
}

QString jsonCompact(const QJsonObject &object)
{
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

} // namespace

MainWindow::MainWindow(quint16 port,
                       const QString &dataDirectory,
                       const QString &simulatorLogDirectory,
                       QWidget *parent)
    : QMainWindow(parent)
    , m_requestedPort(port)
    , m_dataDirectory(QDir(dataDirectory).absolutePath())
    , m_controller(new AppController(this))
    , m_launcher(new SimulatorLauncher(simulatorLogDirectory, this))
    , m_deviceModel(new DeviceTableModel(this))
    , m_deviceProxy(new DeviceFilterProxyModel(this))
    , m_communicationModel(new CommunicationLogModel(this))
    , m_communicationProxy(new CommunicationFilterProxyModel(this))
    , m_alarmModel(new AlarmTableModel(this))
{
    qRegisterMetaType<ProtocolMessage>("ProtocolMessage");
    qRegisterMetaType<DeviceState>("DeviceState");
    qRegisterMetaType<TelemetrySample>("TelemetrySample");
    qRegisterMetaType<QList<TelemetrySample>>("QList<TelemetrySample>");
    qRegisterMetaType<CommRecord>("CommRecord");
    qRegisterMetaType<AlarmRecord>("AlarmRecord");
    qRegisterMetaType<CommandResolution>("CommandResolution");

    setWindowTitle(QStringLiteral("虚拟设备实验室｜设备通信模拟器与协议测试平台"));
    resize(1480, 920);
    setMinimumSize(1180, 760);

    auto *central = new QWidget(this);
    central->setObjectName(QStringLiteral("AppRoot"));
    auto *rootLayout = new QHBoxLayout(central);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);
    rootLayout->addWidget(buildSidebar());

    auto *workspace = new QWidget(central);
    workspace->setObjectName(QStringLiteral("Workspace"));
    auto *workspaceLayout = new QVBoxLayout(workspace);
    workspaceLayout->setContentsMargins(24, 18, 24, 22);
    workspaceLayout->setSpacing(16);
    workspaceLayout->addWidget(buildTopBar());
    m_pages = new QStackedWidget(workspace);
    m_pages->addWidget(buildOverviewPage());
    m_pages->addWidget(buildDevicePage());
    m_pages->addWidget(buildCommunicationPage());
    m_pages->addWidget(buildTestPage());
    workspaceLayout->addWidget(m_pages, 1);
    rootLayout->addWidget(workspace, 1);
    setCentralWidget(central);

    m_deviceProxy->setSourceModel(m_deviceModel);
    m_deviceProxy->setFilterKeyColumn(-1);
    m_communicationProxy->setSourceModel(m_communicationModel);
    m_communicationProxy->setFilterKeyColumn(-1);
    m_deviceTable->setModel(m_deviceProxy);
    m_logTable->setModel(m_communicationProxy);
    m_alarmTable->setModel(m_alarmModel);

    setupDatabase(m_dataDirectory);
    setupConnections();

    m_navigation->setCurrentRow(0);
    navigateTo(0);
    startServer();
    runSelfTests();
}

MainWindow::~MainWindow()
{
    m_launcher->stopAll();
    m_controller->stop();
    if (m_databaseWorker && m_databaseThread) {
        QMetaObject::invokeMethod(
            m_databaseWorker, &DatabaseWorker::shutdown, Qt::BlockingQueuedConnection);
        m_databaseThread->quit();
        m_databaseThread->wait(3000);
    }
}

QWidget *MainWindow::buildSidebar()
{
    auto *sidebar = new QWidget(this);
    sidebar->setObjectName(QStringLiteral("Sidebar"));
    sidebar->setFixedWidth(232);
    auto *layout = new QVBoxLayout(sidebar);
    layout->setContentsMargins(20, 26, 20, 22);
    layout->setSpacing(10);

    auto *eyebrow = new QLabel(QStringLiteral("QT 6 · PROTOCOL LAB"), sidebar);
    eyebrow->setObjectName(QStringLiteral("SidebarEyebrow"));
    layout->addWidget(eyebrow);

    auto *brand = new QLabel(QStringLiteral("虚拟设备实验室"), sidebar);
    brand->setObjectName(QStringLiteral("Brand"));
    layout->addWidget(brand);
    auto *description = new QLabel(
        QStringLiteral("设备模拟、通信观测与异常验证"), sidebar);
    description->setObjectName(QStringLiteral("SidebarDescription"));
    description->setWordWrap(true);
    layout->addWidget(description);
    layout->addSpacing(20);

    m_navigation = new QListWidget(sidebar);
    m_navigation->setObjectName(QStringLiteral("Navigation"));
    m_navigation->setFrameShape(QFrame::NoFrame);
    m_navigation->setFocusPolicy(Qt::NoFocus);
    m_navigation->setSpacing(4);
    const QStringList items = {
        QStringLiteral("设备总览"),
        QStringLiteral("设备详情与控制"),
        QStringLiteral("通信日志"),
        QStringLiteral("协议自检"),
    };
    for (const QString &item : items) {
        auto *row = new QListWidgetItem(item, m_navigation);
        row->setSizeHint(QSize(0, 46));
    }
    layout->addWidget(m_navigation);
    layout->addStretch();

    auto *protocolCard = new QFrame(sidebar);
    protocolCard->setObjectName(QStringLiteral("SidebarCard"));
    auto *cardLayout = new QVBoxLayout(protocolCard);
    cardLayout->setContentsMargins(14, 14, 14, 14);
    auto *protocolTitle = new QLabel(QStringLiteral("NDJSON / TCP"), protocolCard);
    protocolTitle->setObjectName(QStringLiteral("SidebarCardTitle"));
    cardLayout->addWidget(protocolTitle);
    auto *protocolBody = new QLabel(
        QStringLiteral("1.0 协议\n心跳 6 秒超时\n应答 3 秒超时"), protocolCard);
    protocolBody->setObjectName(QStringLiteral("SidebarCardBody"));
    cardLayout->addWidget(protocolBody);
    layout->addWidget(protocolCard);
    return sidebar;
}

QWidget *MainWindow::buildTopBar()
{
    auto *bar = new QWidget(this);
    bar->setObjectName(QStringLiteral("TopBar"));
    auto *layout = new QHBoxLayout(bar);
    layout->setContentsMargins(2, 0, 2, 0);
    layout->setSpacing(12);

    auto *titleArea = new QWidget(bar);
    auto *titleLayout = new QVBoxLayout(titleArea);
    titleLayout->setContentsMargins(0, 0, 0, 0);
    titleLayout->setSpacing(3);
    m_pageTitle = new QLabel(QStringLiteral("设备总览"), titleArea);
    m_pageTitle->setObjectName(QStringLiteral("PageTitle"));
    m_pageSubtitle = new QLabel(
        QStringLiteral("本地 TCP 虚拟设备、遥测状态与异常事件"), titleArea);
    m_pageSubtitle->setObjectName(QStringLiteral("PageSubtitle"));
    titleLayout->addWidget(m_pageTitle);
    titleLayout->addWidget(m_pageSubtitle);
    layout->addWidget(titleArea);
    layout->addStretch();

    m_statusMessage = new QLabel(QStringLiteral("正在初始化"), bar);
    m_statusMessage->setObjectName(QStringLiteral("StatusMessage"));
    layout->addWidget(m_statusMessage);

    m_serverBadge = new QLabel(QStringLiteral("● 未监听"), bar);
    m_serverBadge->setObjectName(QStringLiteral("ServerBadge"));
    layout->addWidget(m_serverBadge);

    auto *demoButton = new QPushButton(QStringLiteral("启动三台演示设备"), bar);
    demoButton->setObjectName(QStringLiteral("SecondaryButton"));
    connect(demoButton, &QPushButton::clicked, this, [this] {
        if (!m_controller->isListening()) {
            showToast(QStringLiteral("请先启动 TCP 服务"), true);
            return;
        }
        QString error;
        const int count = m_launcher->launchDemoSet(m_controller->listeningPort(), &error);
        showToast(count > 0
                      ? QStringLiteral("已启动 %1 台虚拟设备").arg(count)
                      : error,
                  count == 0);
    });
    layout->addWidget(demoButton);

    m_serverButton = new QPushButton(QStringLiteral("停止服务"), bar);
    m_serverButton->setObjectName(QStringLiteral("PrimaryButton"));
    connect(m_serverButton, &QPushButton::clicked, this, [this] {
        if (m_controller->isListening()) {
            m_controller->stop();
            onListeningChanged(false, 0, QStringLiteral("TCP 服务已停止"));
        } else {
            startServer();
        }
    });
    layout->addWidget(m_serverButton);
    return bar;
}

QFrame *MainWindow::createMetricCard(const QString &title,
                                     const QString &subtitle,
                                     QLabel **valueLabel,
                                     const QString &accent)
{
    auto *card = new QFrame(this);
    card->setObjectName(QStringLiteral("MetricCard"));
    card->setProperty("accent", accent);
    card->setMinimumHeight(112);
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(18, 15, 18, 14);
    layout->setSpacing(2);
    auto *caption = new QLabel(title, card);
    caption->setObjectName(QStringLiteral("MetricCaption"));
    auto *value = new QLabel(QStringLiteral("0"), card);
    value->setObjectName(QStringLiteral("MetricValue"));
    auto *note = new QLabel(subtitle, card);
    note->setObjectName(QStringLiteral("MetricNote"));
    layout->addWidget(caption);
    layout->addWidget(value);
    layout->addWidget(note);
    *valueLabel = value;
    return card;
}

QWidget *MainWindow::buildOverviewPage()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(14);

    auto *metrics = new QHBoxLayout;
    metrics->setSpacing(12);
    metrics->addWidget(createMetricCard(
        QStringLiteral("在线设备"), QStringLiteral("包含握手超时状态"), &m_metricOnline,
        QStringLiteral("green")));
    metrics->addWidget(createMetricCard(
        QStringLiteral("通信记录"), QStringLiteral("RX / TX / 系统事件"), &m_metricMessages,
        QStringLiteral("blue")));
    metrics->addWidget(createMetricCard(
        QStringLiteral("异常告警"), QStringLiteral("丢包、乱序与离线"), &m_metricAlarms,
        QStringLiteral("amber")));
    metrics->addWidget(createMetricCard(
        QStringLiteral("成功应答"), QStringLiteral("命令 ACK 完成数"), &m_metricCommands,
        QStringLiteral("violet")));
    layout->addLayout(metrics);

    auto *filterBar = new QFrame(page);
    filterBar->setObjectName(QStringLiteral("FilterBar"));
    auto *filterLayout = new QHBoxLayout(filterBar);
    filterLayout->setContentsMargins(14, 10, 14, 10);
    filterLayout->setSpacing(10);
    m_deviceSearch = new QLineEdit(filterBar);
    m_deviceSearch->setPlaceholderText(QStringLiteral("搜索设备标识或类型"));
    m_deviceSearch->setClearButtonEnabled(true);
    m_deviceStatusFilter = new QComboBox(filterBar);
    m_deviceStatusFilter->addItems({QStringLiteral("全部状态"), QStringLiteral("仅在线"), QStringLiteral("仅离线")});
    m_deviceTypeFilter = new QComboBox(filterBar);
    m_deviceTypeFilter->addItems({QStringLiteral("全部类型"), QStringLiteral("environment"), QStringLiteral("smartplug"), QStringLiteral("gateway"), QStringLiteral("lighting"), QStringLiteral("sensor")});
    filterLayout->addWidget(m_deviceSearch, 1);
    filterLayout->addWidget(m_deviceStatusFilter);
    filterLayout->addWidget(m_deviceTypeFilter);
    layout->addWidget(filterBar);

    m_deviceTable = new QTableView(page);
    m_deviceTable->setObjectName(QStringLiteral("DataTable"));
    m_deviceTable->setAlternatingRowColors(true);
    m_deviceTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_deviceTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_deviceTable->setSortingEnabled(true);
    m_deviceTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_deviceTable->setShowGrid(false);
    m_deviceTable->verticalHeader()->hide();
    m_deviceTable->verticalHeader()->setDefaultSectionSize(40);
    m_deviceTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_deviceTable->horizontalHeader()->setSectionResizeMode(DeviceTableModel::DeviceIdColumn,
                                                            QHeaderView::ResizeToContents);
    m_deviceTable->setMinimumHeight(250);
    layout->addWidget(m_deviceTable, 3);

    auto *alarmBox = new QGroupBox(QStringLiteral("异常与事件"), page);
    alarmBox->setObjectName(QStringLiteral("Panel"));
    auto *alarmLayout = new QVBoxLayout(alarmBox);
    alarmLayout->setContentsMargins(12, 18, 12, 12);
    m_alarmTable = new QTableView(alarmBox);
    m_alarmTable->setObjectName(QStringLiteral("DataTable"));
    m_alarmTable->setAlternatingRowColors(true);
    m_alarmTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_alarmTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_alarmTable->setShowGrid(false);
    m_alarmTable->verticalHeader()->hide();
    m_alarmTable->verticalHeader()->setDefaultSectionSize(34);
    m_alarmTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_alarmTable->horizontalHeader()->setSectionResizeMode(AlarmTableModel::MessageColumn,
                                                           QHeaderView::Stretch);
    m_alarmTable->setMinimumHeight(150);
    alarmLayout->addWidget(m_alarmTable);
    layout->addWidget(alarmBox, 2);
    return page;
}

QWidget *MainWindow::buildDevicePage()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(14);

    auto *header = new QFrame(page);
    header->setObjectName(QStringLiteral("DeviceHeader"));
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(20, 16, 20, 16);
    auto *identityLayout = new QVBoxLayout;
    identityLayout->setSpacing(3);
    m_detailName = new QLabel(QStringLiteral("请选择设备"), header);
    m_detailName->setObjectName(QStringLiteral("DetailName"));
    m_detailMeta = new QLabel(QStringLiteral("从设备总览双击一台设备进入控制面板"), header);
    m_detailMeta->setObjectName(QStringLiteral("DetailMeta"));
    identityLayout->addWidget(m_detailName);
    identityLayout->addWidget(m_detailMeta);
    headerLayout->addLayout(identityLayout);
    headerLayout->addStretch();
    m_detailSummary = new QLabel(QStringLiteral("等待设备选择"), header);
    m_detailSummary->setObjectName(QStringLiteral("DetailSummary"));
    headerLayout->addWidget(m_detailSummary);
    m_detailStatus = new QLabel(QStringLiteral("● 未选择"), header);
    m_detailStatus->setObjectName(QStringLiteral("DetailStatus"));
    headerLayout->addWidget(m_detailStatus);
    layout->addWidget(header);

    auto *sensorRow = new QHBoxLayout;
    sensorRow->setSpacing(10);
    auto addMetric = [this, sensorRow](const QString &title, QLabel **value) {
        QLabel *label = nullptr;
        sensorRow->addWidget(createMetricCard(title, QStringLiteral("实时遥测字段"), &label, QStringLiteral("blue")));
        *value = label;
    };
    addMetric(QStringLiteral("温度"), &m_detailTemperature);
    addMetric(QStringLiteral("湿度"), &m_detailHumidity);
    addMetric(QStringLiteral("CO₂"), &m_detailCo2);
    addMetric(QStringLiteral("电量"), &m_detailBattery);
    addMetric(QStringLiteral("功率"), &m_detailPower);
    addMetric(QStringLiteral("信号"), &m_detailRssi);
    layout->addLayout(sensorRow);

    auto *content = new QHBoxLayout;
    content->setSpacing(14);

    m_chart = new QChart;
    m_chart->setTitle(QStringLiteral("最近遥测趋势"));
    m_chart->setAnimationOptions(QChart::SeriesAnimations);
    m_chart->legend()->setVisible(true);
    m_chart->legend()->setAlignment(Qt::AlignBottom);
    m_chart->setMargins(QMargins(8, 8, 8, 8));
    m_chart->setBackgroundRoundness(0);
    m_chart->setBackgroundBrush(Qt::white);
    m_temperatureSeries = new QLineSeries(m_chart);
    m_temperatureSeries->setName(QStringLiteral("温度 °C"));
    m_temperatureSeries->setColor(QColor(QStringLiteral("#2563EB")));
    m_temperatureSeries->setPen(QPen(QColor(QStringLiteral("#2563EB")), 2.4));
    m_humiditySeries = new QLineSeries(m_chart);
    m_humiditySeries->setName(QStringLiteral("湿度 %"));
    m_humiditySeries->setColor(QColor(QStringLiteral("#0F766E")));
    m_humiditySeries->setPen(QPen(QColor(QStringLiteral("#0F766E")), 2.2));
    m_chart->addSeries(m_temperatureSeries);
    m_chart->addSeries(m_humiditySeries);
    m_timeAxis = new QValueAxis(m_chart);
    m_timeAxis->setRange(0, 90);
    m_timeAxis->setTickCount(7);
    m_timeAxis->setLabelFormat(QStringLiteral("%.0f"));
    m_timeAxis->setTitleText(QStringLiteral("最近样本序号"));
    m_valueAxis = new QValueAxis(m_chart);
    m_valueAxis->setRange(0, 100);
    m_valueAxis->setTitleText(QStringLiteral("数值"));
    m_valueAxis->setLabelFormat(QStringLiteral("%.0f"));
    m_chart->addAxis(m_timeAxis, Qt::AlignBottom);
    m_chart->addAxis(m_valueAxis, Qt::AlignLeft);
    m_temperatureSeries->attachAxis(m_timeAxis);
    m_temperatureSeries->attachAxis(m_valueAxis);
    m_humiditySeries->attachAxis(m_timeAxis);
    m_humiditySeries->attachAxis(m_valueAxis);
    auto *chartView = new QChartView(m_chart, page);
    chartView->setRenderHint(QPainter::Antialiasing);
    chartView->setObjectName(QStringLiteral("ChartView"));
    chartView->setMinimumHeight(330);
    content->addWidget(chartView, 3);

    auto *controls = new QWidget(page);
    controls->setObjectName(QStringLiteral("ControlColumn"));
    controls->setFixedWidth(350);
    auto *controlLayout = new QVBoxLayout(controls);
    controlLayout->setContentsMargins(0, 0, 0, 0);
    controlLayout->setSpacing(12);

    auto *commandBox = new QGroupBox(QStringLiteral("命令控制"), controls);
    commandBox->setObjectName(QStringLiteral("Panel"));
    auto *commandLayout = new QVBoxLayout(commandBox);
    commandLayout->setContentsMargins(16, 22, 16, 16);
    auto *form = new QFormLayout;
    form->setHorizontalSpacing(10);
    form->setVerticalSpacing(10);
    m_modeCombo = new QComboBox(commandBox);
    m_modeCombo->addItems({QStringLiteral("auto"), QStringLiteral("manual"), QStringLiteral("eco")});
    m_powerCheck = new QCheckBox(QStringLiteral("启用输出"), commandBox);
    m_powerCheck->setChecked(true);
    m_thresholdSpin = new QSpinBox(commandBox);
    m_thresholdSpin->setRange(300, 2000);
    m_thresholdSpin->setValue(800);
    m_thresholdSpin->setSuffix(QStringLiteral(" ppm"));
    form->addRow(QStringLiteral("运行模式"), m_modeCombo);
    form->addRow(QStringLiteral("输出开关"), m_powerCheck);
    form->addRow(QStringLiteral("CO₂ 阈值"), m_thresholdSpin);
    commandLayout->addLayout(form);
    auto *sendModeButton = new QPushButton(QStringLiteral("下发模式配置"), commandBox);
    sendModeButton->setObjectName(QStringLiteral("PrimaryButton"));
    connect(sendModeButton, &QPushButton::clicked, this, [this] {
        sendSelectedCommand(
            QStringLiteral("set_mode"),
            QJsonObject{{QStringLiteral("mode"), m_modeCombo->currentText()}});
    });
    commandLayout->addWidget(sendModeButton);
    auto *sendThresholdButton = new QPushButton(QStringLiteral("下发阈值"), commandBox);
    sendThresholdButton->setObjectName(QStringLiteral("SecondaryButton"));
    connect(sendThresholdButton, &QPushButton::clicked, this, [this] {
        sendSelectedCommand(
            QStringLiteral("set_threshold"),
            QJsonObject{{QStringLiteral("value"), m_thresholdSpin->value()}});
    });
    commandLayout->addWidget(sendThresholdButton);
    m_commandFeedback = new QLabel(QStringLiteral("尚未下发命令"), commandBox);
    m_commandFeedback->setObjectName(QStringLiteral("CommandFeedback"));
    m_commandFeedback->setWordWrap(true);
    commandLayout->addWidget(m_commandFeedback);
    controlLayout->addWidget(commandBox);

    auto *faultBox = new QGroupBox(QStringLiteral("故障注入"), controls);
    faultBox->setObjectName(QStringLiteral("Panel"));
    auto *faultLayout = new QVBoxLayout(faultBox);
    faultLayout->setContentsMargins(16, 22, 16, 16);
    auto *faultNote = new QLabel(
        QStringLiteral("向模拟器下发故障命令，并从序号、时序与离线事件结果验证处理链路。"),
        faultBox);
    faultNote->setObjectName(QStringLiteral("Caption"));
    faultNote->setWordWrap(true);
    faultLayout->addWidget(faultNote);
    auto *dropButton = new QPushButton(QStringLiteral("丢弃 3 条遥测"), faultBox);
    dropButton->setObjectName(QStringLiteral("DangerSoftButton"));
    connect(dropButton, &QPushButton::clicked, this, [this] {
        if (m_currentDeviceId.isEmpty()) {
            showToast(QStringLiteral("请先选择设备"), true);
            return;
        }
        m_controller->injectFault(
            m_currentDeviceId,
            QStringLiteral("drop_telemetry"),
            QJsonObject{{QStringLiteral("count"), 3}});
    });
    faultLayout->addWidget(dropButton);
    auto *delayButton = new QPushButton(QStringLiteral("延迟 2 条遥测 1800 ms"), faultBox);
    delayButton->setObjectName(QStringLiteral("SecondaryButton"));
    connect(delayButton, &QPushButton::clicked, this, [this] {
        if (m_currentDeviceId.isEmpty()) {
            showToast(QStringLiteral("请先选择设备"), true);
            return;
        }
        m_controller->injectFault(
            m_currentDeviceId,
            QStringLiteral("delay_telemetry"),
            QJsonObject{{QStringLiteral("count"), 2}, {QStringLiteral("delay_ms"), 1800}});
    });
    faultLayout->addWidget(delayButton);
    auto *disconnectButton = new QPushButton(QStringLiteral("模拟设备断线"), faultBox);
    disconnectButton->setObjectName(QStringLiteral("DangerButton"));
    connect(disconnectButton, &QPushButton::clicked, this, [this] {
        if (m_currentDeviceId.isEmpty()) {
            showToast(QStringLiteral("请先选择设备"), true);
            return;
        }
        m_controller->injectFault(
            m_currentDeviceId,
            QStringLiteral("disconnect"),
            QJsonObject{{QStringLiteral("delay_ms"), 350}});
    });
    faultLayout->addWidget(disconnectButton);
    controlLayout->addWidget(faultBox);
    controlLayout->addStretch();
    content->addWidget(controls);
    layout->addLayout(content, 1);
    return page;
}

QWidget *MainWindow::buildCommunicationPage()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    auto *filterBar = new QFrame(page);
    filterBar->setObjectName(QStringLiteral("FilterBar"));
    auto *filterLayout = new QHBoxLayout(filterBar);
    filterLayout->setContentsMargins(14, 10, 14, 10);
    m_logSearch = new QLineEdit(filterBar);
    m_logSearch->setPlaceholderText(QStringLiteral("搜索设备、消息类型、摘要或原始 JSON"));
    m_logSearch->setClearButtonEnabled(true);
    m_logDirectionFilter = new QComboBox(filterBar);
    m_logDirectionFilter->addItems({QStringLiteral("全部方向"), QStringLiteral("RX"), QStringLiteral("TX"), QStringLiteral("SYS")});
    m_logStatusFilter = new QComboBox(filterBar);
    m_logStatusFilter->addItems({QStringLiteral("全部状态"), QStringLiteral("ok"), QStringLiteral("sent"), QStringLiteral("invalid"), QStringLiteral("gap"), QStringLiteral("duplicate"), QStringLiteral("offline"), QStringLiteral("connected")});
    auto *exportButton = new QPushButton(QStringLiteral("导出 CSV"), filterBar);
    exportButton->setObjectName(QStringLiteral("SecondaryButton"));
    filterLayout->addWidget(m_logSearch, 1);
    filterLayout->addWidget(m_logDirectionFilter);
    filterLayout->addWidget(m_logStatusFilter);
    filterLayout->addWidget(exportButton);
    layout->addWidget(filterBar);

    m_logTable = new QTableView(page);
    m_logTable->setObjectName(QStringLiteral("DataTable"));
    m_logTable->setAlternatingRowColors(true);
    m_logTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_logTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_logTable->setSortingEnabled(true);
    m_logTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_logTable->setShowGrid(false);
    m_logTable->verticalHeader()->hide();
    m_logTable->verticalHeader()->setDefaultSectionSize(34);
    m_logTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    layout->addWidget(m_logTable, 4);

    auto *rawBox = new QGroupBox(QStringLiteral("原始报文"), page);
    rawBox->setObjectName(QStringLiteral("Panel"));
    auto *rawLayout = new QVBoxLayout(rawBox);
    rawLayout->setContentsMargins(14, 22, 14, 14);
    m_logRaw = new QTextEdit(rawBox);
    m_logRaw->setObjectName(QStringLiteral("RawPacket"));
    m_logRaw->setReadOnly(true);
    m_logRaw->setPlaceholderText(QStringLiteral("选择一条通信日志查看完整消息"));
    m_logRaw->setMaximumHeight(150);
    rawLayout->addWidget(m_logRaw);
    layout->addWidget(rawBox, 1);

    connect(exportButton, &QPushButton::clicked, this, &MainWindow::exportCommunicationCsv);
    return page;
}

QWidget *MainWindow::buildTestPage()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(14);

    auto *hero = new QFrame(page);
    hero->setObjectName(QStringLiteral("HeroPanel"));
    auto *heroLayout = new QHBoxLayout(hero);
    heroLayout->setContentsMargins(22, 18, 22, 18);
    auto *heroText = new QVBoxLayout;
    auto *title = new QLabel(QStringLiteral("协议边界与集成行为验证"), hero);
    title->setObjectName(QStringLiteral("HeroTitle"));
    auto *subtitle = new QLabel(
        QStringLiteral("自动检查协议字段、消息方向和异常输入；集成测试通过真实模拟器进程与 TCP 链路完成。"),
        hero);
    subtitle->setObjectName(QStringLiteral("HeroSubtitle"));
    subtitle->setWordWrap(true);
    heroText->addWidget(title);
    heroText->addWidget(subtitle);
    heroLayout->addLayout(heroText, 1);
    m_selfTestSummary = new QLabel(QStringLiteral("尚未运行"), hero);
    m_selfTestSummary->setObjectName(QStringLiteral("TestSummary"));
    heroLayout->addWidget(m_selfTestSummary);
    auto *runButton = new QPushButton(QStringLiteral("重新运行"), hero);
    runButton->setObjectName(QStringLiteral("PrimaryButton"));
    heroLayout->addWidget(runButton);
    layout->addWidget(hero);

    m_selfTestTable = new QTableWidget(page);
    m_selfTestTable->setObjectName(QStringLiteral("TestTable"));
    m_selfTestTable->setColumnCount(4);
    m_selfTestTable->setHorizontalHeaderLabels({
        QStringLiteral("编号"),
        QStringLiteral("验证目标"),
        QStringLiteral("结果"),
        QStringLiteral("证据 / 错误信息"),
    });
    m_selfTestTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_selfTestTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_selfTestTable->setShowGrid(false);
    m_selfTestTable->verticalHeader()->hide();
    m_selfTestTable->verticalHeader()->setDefaultSectionSize(42);
    m_selfTestTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_selfTestTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_selfTestTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    layout->addWidget(m_selfTestTable, 1);

    auto *footer = new QFrame(page);
    footer->setObjectName(QStringLiteral("IntegrationCard"));
    auto *footerLayout = new QHBoxLayout(footer);
    footerLayout->setContentsMargins(18, 13, 18, 13);
    m_integrationCounters = new QLabel(footer);
    m_integrationCounters->setText(
        QStringLiteral("集成观测：非法报文 0 · 序号缺口 0 · ACK 成功 0 · 离线告警 0"));
    m_integrationCounters->setWordWrap(true);
    footerLayout->addWidget(m_integrationCounters);
    layout->addWidget(footer);

    connect(runButton, &QPushButton::clicked, this, &MainWindow::runSelfTests);
    return page;
}

void MainWindow::setupDatabase(const QString &dataDirectory)
{
    QDir().mkpath(dataDirectory);
    const QString databasePath = QDir(dataDirectory).absoluteFilePath(QStringLiteral("device_lab.db"));
    m_databaseThread = new QThread(this);
    m_databaseWorker = new DatabaseWorker(databasePath);
    m_databaseWorker->moveToThread(m_databaseThread);
    connect(m_databaseThread, &QThread::started, m_databaseWorker, &DatabaseWorker::initialize);
    connect(m_databaseThread, &QThread::finished, m_databaseWorker, &QObject::deleteLater);
    m_databaseThread->start();
}

void MainWindow::setupConnections()
{
    connect(m_controller, &AppController::listeningChanged, this, &MainWindow::onListeningChanged);
    connect(m_controller, &AppController::deviceChanged, this, &MainWindow::onDeviceChanged);
    connect(m_controller, &AppController::telemetryReceived, this, &MainWindow::onTelemetryReceived);
    connect(m_controller, &AppController::communicationLogged, this, &MainWindow::onCommunicationLogged);
    connect(m_controller, &AppController::alarmRaised, this, &MainWindow::onAlarmRaised);
    connect(m_controller, &AppController::commandResolved, this, &MainWindow::onCommandResolved);

    connect(m_controller, &AppController::deviceChanged, m_databaseWorker, &DatabaseWorker::saveDeviceState);
    connect(m_controller, &AppController::telemetryReceived, m_databaseWorker, &DatabaseWorker::saveTelemetry);
    connect(m_controller, &AppController::communicationLogged, m_databaseWorker, &DatabaseWorker::saveCommunication);
    connect(m_controller, &AppController::alarmRaised, m_databaseWorker, &DatabaseWorker::saveAlarm);
    connect(m_controller, &AppController::commandSent, m_databaseWorker, &DatabaseWorker::saveCommand);
    connect(m_controller, &AppController::commandResolved, m_databaseWorker, &DatabaseWorker::resolveCommand);

    connect(m_databaseWorker, &DatabaseWorker::initialized, this, [this](bool ok, const QString &message) {
        if (ok) {
            showToast(QStringLiteral("SQLite 持久化已就绪"));
        } else {
            showToast(QStringLiteral("数据库初始化失败：%1").arg(message), true);
        }
    });
    connect(m_databaseWorker, &DatabaseWorker::writeFailed, this, [this](const QString &message) {
        showToast(QStringLiteral("数据库写入失败：%1").arg(message), true);
    });
    connect(m_databaseWorker, &DatabaseWorker::historyReady, this, &MainWindow::onHistoryReady);
    connect(m_databaseWorker, &DatabaseWorker::persistenceStatsReady,
            this, &MainWindow::onPersistenceStatsReady);

    connect(m_launcher, &SimulatorLauncher::processStarted, this, [this](const QString &id, qint64 pid) {
        showToast(QStringLiteral("已启动 %1（PID %2）").arg(id).arg(pid));
    });
    connect(m_launcher, &SimulatorLauncher::processFinished,
            this, [this](const QString &id, int code, const QString &error) {
                showToast(QStringLiteral("%1 已退出（%2）%3")
                              .arg(id)
                              .arg(code)
                              .arg(error.isEmpty() ? QString() : QStringLiteral("：") + error),
                          code != 0 && !error.contains(QStringLiteral("operation was canceled")));
                m_integrationCounters->setText(
                    QStringLiteral("集成观测：非法报文 %1 · 序号缺口 %2 · ACK 成功 %3 · 离线告警 %4")
                        .arg(m_controller->invalidMessageCount())
                        .arg(m_controller->sequenceGapCount())
                        .arg(m_controller->commandSuccessCount())
                        .arg(m_controller->offlineAlarmCount()));
            });

    connect(m_navigation, &QListWidget::currentRowChanged, this, &MainWindow::navigateTo);
    connect(m_deviceSearch, &QLineEdit::textChanged, this, [this](const QString &text) {
        m_deviceProxy->setFilterRegularExpression(QRegularExpression(
            QRegularExpression::escape(text),
            QRegularExpression::CaseInsensitiveOption));
    });
    connect(m_deviceStatusFilter,
            qOverload<int>(&QComboBox::currentIndexChanged),
            this,
            [this](int index) {
                m_deviceProxy->setStatusFilter(index == 0 ? -1 : (index == 1 ? 1 : 0));
            });
    connect(m_deviceTypeFilter, &QComboBox::currentTextChanged,
            m_deviceProxy, &DeviceFilterProxyModel::setTypeFilter);
    connect(m_deviceTable, &QTableView::doubleClicked, this, [this](const QModelIndex &index) {
        const QModelIndex source = m_deviceProxy->mapToSource(index);
        const QString id = m_deviceModel->data(
            m_deviceModel->index(source.row(), DeviceTableModel::DeviceIdColumn), Qt::UserRole).toString();
        selectDevice(id);
        navigateTo(1);
        m_navigation->setCurrentRow(1);
    });

    connect(m_logSearch, &QLineEdit::textChanged, this, [this](const QString &text) {
        m_communicationProxy->setFilterRegularExpression(QRegularExpression(
            QRegularExpression::escape(text),
            QRegularExpression::CaseInsensitiveOption));
    });
    connect(m_logDirectionFilter, &QComboBox::currentTextChanged,
            m_communicationProxy, &CommunicationFilterProxyModel::setDirectionFilter);
    connect(m_logStatusFilter, &QComboBox::currentTextChanged,
            m_communicationProxy, &CommunicationFilterProxyModel::setStatusFilter);
    connect(m_logTable, &QTableView::clicked, this, &MainWindow::showLogRaw);
}

void MainWindow::startServer()
{
    if (!m_controller->start(m_requestedPort)) {
        showToast(m_controller->lastError(), true);
    }
}

void MainWindow::onListeningChanged(bool listening, quint16 port, const QString &message)
{
    m_serverBadge->setText(
        listening ? QStringLiteral("● TCP :%1").arg(port) : QStringLiteral("● 未监听"));
    m_serverBadge->setProperty("online", listening);
    m_serverBadge->style()->unpolish(m_serverBadge);
    m_serverBadge->style()->polish(m_serverBadge);
    m_serverButton->setText(listening ? QStringLiteral("停止服务") : QStringLiteral("启动服务"));
    showToast(message, !listening && !message.contains(QStringLiteral("停止")));
}

void MainWindow::onDeviceChanged(const DeviceState &state)
{
    m_deviceModel->upsert(state);
    if (state.deviceId == m_currentDeviceId) {
        updateDetailState(state);
    }
    updateOverviewMetrics();
}

void MainWindow::onTelemetryReceived(const TelemetrySample &sample)
{
    if (sample.deviceId == m_currentDeviceId) {
        appendChartSample(sample);
    }
}

void MainWindow::onCommunicationLogged(const CommRecord &record)
{
    m_communicationModel->prepend(record);
    ++m_messageCounter;
    updateOverviewMetrics();
}

void MainWindow::onAlarmRaised(const AlarmRecord &record)
{
    m_alarmModel->prepend(record);
    ++m_alarmCounter;
    updateOverviewMetrics();
    m_integrationCounters->setText(
        QStringLiteral("集成观测：非法报文 %1 · 序号缺口 %2 · ACK 成功 %3 · 离线告警 %4")
            .arg(m_controller->invalidMessageCount())
            .arg(m_controller->sequenceGapCount())
            .arg(m_controller->commandSuccessCount())
            .arg(m_controller->offlineAlarmCount()));
    showToast(QStringLiteral("%1：%2").arg(record.code, record.message), record.severity == QStringLiteral("高"));
}

void MainWindow::onCommandResolved(const CommandResolution &resolution)
{
    if (resolution.success) {
        ++m_successfulCommands;
    } else {
        ++m_failedCommands;
    }
    if (resolution.deviceId == m_currentDeviceId) {
        m_commandFeedback->setText(
            QStringLiteral("%1 命令 %2\nseq=%3 · command_seq=%4\n%5")
                .arg(resolution.success ? QStringLiteral("✓ ACK 成功") : QStringLiteral("× 命令失败"))
                .arg(resolution.command)
                .arg(resolution.seq)
                .arg(resolution.seq)
                .arg(resolution.detail));
        m_commandFeedback->setProperty("state", resolution.success ? QStringLiteral("success") : QStringLiteral("error"));
        m_commandFeedback->style()->unpolish(m_commandFeedback);
        m_commandFeedback->style()->polish(m_commandFeedback);
    }
    updateOverviewMetrics();
}

void MainWindow::onHistoryReady(const QString &deviceId,
                                const QList<TelemetrySample> &samples)
{
    if (deviceId != m_currentDeviceId) {
        return;
    }
    m_temperatureSeries->clear();
    m_humiditySeries->clear();
    for (const TelemetrySample &sample : samples) {
        appendChartSample(sample);
    }
}

void MainWindow::onPersistenceStatsReady(const QVariantMap &stats)
{
    m_lastPersistenceStats = stats;
}

void MainWindow::updateOverviewMetrics()
{
    if (!m_metricOnline) {
        return;
    }
    m_metricOnline->setText(
        QStringLiteral("%1 / %2").arg(m_deviceModel->onlineCount()).arg(m_deviceModel->totalCount()));
    m_metricMessages->setText(QString::number(m_messageCounter));
    m_metricAlarms->setText(QString::number(m_alarmCounter));
    m_metricCommands->setText(QString::number(m_successfulCommands));
}

void MainWindow::selectDevice(const QString &deviceId)
{
    m_currentDeviceId = deviceId;
    const DeviceState state = m_deviceModel->deviceById(deviceId);
    updateDetailState(state);
    m_temperatureSeries->clear();
    m_humiditySeries->clear();
    m_commandFeedback->setText(QStringLiteral("可下发命令或注入故障"));
    m_commandFeedback->setProperty("state", QString());
    m_commandFeedback->style()->unpolish(m_commandFeedback);
    m_commandFeedback->style()->polish(m_commandFeedback);
    QMetaObject::invokeMethod(
        m_databaseWorker,
        [worker = m_databaseWorker, deviceId] { worker->loadHistory(deviceId, 80); },
        Qt::QueuedConnection);
}

void MainWindow::updateDetailState(const DeviceState &state)
{
    if (state.deviceId.isEmpty()) {
        m_detailName->setText(QStringLiteral("请选择设备"));
        m_detailMeta->setText(QStringLiteral("从设备总览双击一台设备进入控制面板"));
        m_detailStatus->setText(QStringLiteral("● 未选择"));
        m_detailSummary->setText(QStringLiteral("等待设备选择"));
        return;
    }
    m_detailName->setText(state.deviceId);
    m_detailMeta->setText(
        QStringLiteral("%1 · 固件 %2 · 模式 %3").arg(state.deviceType, state.firmware, state.mode));
    m_detailStatus->setText(state.online ? QStringLiteral("● 在线") : QStringLiteral("● 离线"));
    m_detailStatus->setProperty("online", state.online);
    m_detailStatus->style()->unpolish(m_detailStatus);
    m_detailStatus->style()->polish(m_detailStatus);
    m_detailSummary->setText(
        state.lastSeenMs > 0
            ? QStringLiteral("最后活跃 %1").arg(QDateTime::fromMSecsSinceEpoch(state.lastSeenMs).toString(QStringLiteral("HH:mm:ss")))
            : QStringLiteral("尚无遥测"));
    m_detailTemperature->setText(QStringLiteral("%1 °C").arg(state.temperature, 0, 'f', 1));
    m_detailHumidity->setText(QStringLiteral("%1 %").arg(state.humidity, 0, 'f', 1));
    m_detailCo2->setText(QStringLiteral("%1 ppm").arg(state.co2, 0, 'f', 0));
    m_detailBattery->setText(QStringLiteral("%1 %").arg(state.battery, 0, 'f', 0));
    m_detailPower->setText(QStringLiteral("%1 W").arg(state.powerWatts, 0, 'f', 1));
    m_detailRssi->setText(QStringLiteral("%1 dBm").arg(state.rssi));
}

void MainWindow::appendChartSample(const TelemetrySample &sample)
{
    const qreal x = static_cast<qreal>(m_temperatureSeries->count() + 1);
    m_temperatureSeries->append(x, sample.temperature);
    m_humiditySeries->append(x, sample.humidity);
    constexpr int maxPoints = 90;
    if (m_temperatureSeries->count() > maxPoints) {
        m_temperatureSeries->removePoints(0, m_temperatureSeries->count() - maxPoints);
        m_humiditySeries->removePoints(0, m_humiditySeries->count() - maxPoints);
    }
    m_timeAxis->setRange(0, 90);
    const double maxValue = qMax(80.0, qMax(sample.temperature, sample.humidity) + 10.0);
    m_valueAxis->setRange(0, qCeil(maxValue / 10.0) * 10.0);
}

void MainWindow::sendSelectedCommand(const QString &command, const QJsonObject &params)
{
    if (m_currentDeviceId.isEmpty()) {
        showToast(QStringLiteral("请先从设备总览选择一台设备"), true);
        return;
    }
    quint64 seq = 0;
    if (m_controller->sendCommand(m_currentDeviceId, command, params, &seq)) {
        m_commandFeedback->setText(
            QStringLiteral("已发送 %1 · seq=%2 · 等待 ACK")
                .arg(command)
                .arg(seq));
    } else {
        m_commandFeedback->setText(QStringLiteral("设备离线，命令未发送"));
    }
}

void MainWindow::showLogRaw(QModelIndex proxyIndex)
{
    if (!proxyIndex.isValid()) {
        return;
    }
    const QModelIndex source = m_communicationProxy->mapToSource(proxyIndex);
    if (!source.isValid() || source.row() >= m_communicationModel->records().size()) {
        return;
    }
    const CommRecord &record = m_communicationModel->records().at(source.row());
    m_logRaw->setPlainText(
        QStringLiteral("%1 %2 %3 %4 seq=%5 status=%6\n\n%7")
            .arg(QDateTime::fromMSecsSinceEpoch(record.timestampMs).toString(Qt::ISODateWithMs),
                 record.direction,
                 record.deviceId,
                 record.messageType)
            .arg(record.seq)
            .arg(record.status, record.raw.isEmpty() ? record.summary : record.raw));
}

void MainWindow::exportCommunicationCsv()
{
    const QString suggested = QDir(m_dataDirectory).absoluteFilePath(
        QStringLiteral("communication_%1.csv")
            .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"))));
    const QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("导出通信日志"), suggested, QStringLiteral("CSV 文件 (*.csv)"));
    if (path.isEmpty()) {
        return;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        showToast(QStringLiteral("无法创建导出文件"), true);
        return;
    }
    QTextStream stream(&file);
    stream.setEncoding(QStringConverter::Utf8);
    stream << QChar(0xFEFF);
    stream << "时间,方向,设备,消息类型,序号,状态,摘要,原始报文\n";
    const auto &records = m_communicationModel->records();
    for (auto iterator = records.crbegin(); iterator != records.crend(); ++iterator) {
        const CommRecord &record = *iterator;
        stream << csvField(QDateTime::fromMSecsSinceEpoch(record.timestampMs).toString(Qt::ISODateWithMs)) << ','
               << csvField(record.direction) << ','
               << csvField(record.deviceId) << ','
               << csvField(record.messageType) << ','
               << record.seq << ','
               << csvField(record.status) << ','
               << csvField(record.summary) << ','
               << csvField(record.raw) << '\n';
    }
    if (!file.commit()) {
        showToast(QStringLiteral("CSV 保存失败"), true);
        return;
    }
    showToast(QStringLiteral("已导出 %1 条通信记录").arg(records.size()));
}

void MainWindow::runSelfTests()
{
    const QVector<SelfTestResult> results = ProtocolSelfTest::runAll();
    m_selfTestsTotal = results.size();
    m_selfTestsPassed = 0;
    m_selfTestTable->setRowCount(results.size());
    for (int row = 0; row < results.size(); ++row) {
        const SelfTestResult &result = results.at(row);
        if (result.passed) {
            ++m_selfTestsPassed;
        }
        const QStringList values = {
            result.id,
            result.name,
            result.passed ? QStringLiteral("通过") : QStringLiteral("失败"),
            result.evidence,
        };
        for (int column = 0; column < values.size(); ++column) {
            auto *item = new QTableWidgetItem(values.at(column));
            if (column == 2) {
                item->setForeground(result.passed ? QColor(QStringLiteral("#15803D"))
                                                  : QColor(QStringLiteral("#B91C1C")));
                QFont font = item->font();
                font.setBold(true);
                item->setFont(font);
            }
            m_selfTestTable->setItem(row, column, item);
        }
    }
    m_selfTestSummary->setText(
        QStringLiteral("%1 / %2 通过").arg(m_selfTestsPassed).arg(m_selfTestsTotal));
    m_selfTestSummary->setProperty("passed", m_selfTestsPassed == m_selfTestsTotal);
    m_selfTestSummary->style()->unpolish(m_selfTestSummary);
    m_selfTestSummary->style()->polish(m_selfTestSummary);
}

void MainWindow::navigateTo(int page)
{
    if (!m_pages || page < 0 || page >= m_pages->count()) {
        return;
    }
    m_pages->setCurrentIndex(page);
    static const QStringList titles = {
        QStringLiteral("设备总览"),
        QStringLiteral("设备详情与控制"),
        QStringLiteral("通信日志"),
        QStringLiteral("协议自检"),
    };
    static const QStringList subtitles = {
        QStringLiteral("本地 TCP 虚拟设备、遥测状态与异常事件"),
        QStringLiteral("从控制命令到 ACK 的完整交互反馈"),
        QStringLiteral("逐条查看解析结果、异常状态和原始 NDJSON"),
        QStringLiteral("协议边界自检与真实进程集成观测"),
    };
    m_pageTitle->setText(titles.value(page));
    m_pageSubtitle->setText(subtitles.value(page));
    if (m_navigation->currentRow() != page) {
        m_navigation->setCurrentRow(page);
    }
}

void MainWindow::showToast(const QString &message, bool error)
{
    if (!m_statusMessage) {
        return;
    }
    m_statusMessage->setText(message);
    m_statusMessage->setProperty("error", error);
    m_statusMessage->style()->unpolish(m_statusMessage);
    m_statusMessage->style()->polish(m_statusMessage);
}

bool MainWindow::captureWindow(const QString &path)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    return grab().save(path, "PNG");
}

void MainWindow::runAutoDemo(const QString &outputDirectory)
{
    QDir().mkpath(outputDirectory);
    const QString evidenceDirectory = QDir(outputDirectory).absoluteFilePath(QStringLiteral("screenshots"));
    QDir().mkpath(evidenceDirectory);
    const int launched = m_launcher->launchDemoSet(
        m_controller->listeningPort(), nullptr);

    QTimer::singleShot(3200, this, [this, evidenceDirectory] {
        navigateTo(0);
        m_demoInitialOnline = m_deviceModel->onlineCount();
        captureWindow(QDir(evidenceDirectory).absoluteFilePath(QStringLiteral("01_dashboard.png")));
    });
    QTimer::singleShot(3600, this, [this] {
        selectDevice(QStringLiteral("env-01"));
        sendSelectedCommand(
            QStringLiteral("set_mode"),
            QJsonObject{{QStringLiteral("mode"), QStringLiteral("auto")}});
    });
    QTimer::singleShot(4600, this, [this, evidenceDirectory] {
        navigateTo(2);
        captureWindow(QDir(evidenceDirectory).absoluteFilePath(QStringLiteral("02_communication_log.png")));
    });
    QTimer::singleShot(5200, this, [this, evidenceDirectory] {
        runSelfTests();
        navigateTo(3);
        captureWindow(QDir(evidenceDirectory).absoluteFilePath(QStringLiteral("03_protocol_tests.png")));
    });
    QTimer::singleShot(5900, this, [this] {
        selectDevice(QStringLiteral("env-01"));
    });
    QTimer::singleShot(8200, this, [this, evidenceDirectory] {
        navigateTo(1);
        captureWindow(QDir(evidenceDirectory).absoluteFilePath(QStringLiteral("04_device_detail.png")));
    });
    QTimer::singleShot(8800, this, [this] {
        if (m_controller->isListening()) {
            m_controller->injectFault(
                QStringLiteral("gateway-03"),
                QStringLiteral("disconnect"),
                QJsonObject{{QStringLiteral("delay_ms"), 350}});
        }
    });
    QTimer::singleShot(10600, this, [this, evidenceDirectory] {
        navigateTo(0);
        captureWindow(QDir(evidenceDirectory).absoluteFilePath(QStringLiteral("05_offline_alarm.png")));
    });
    QTimer::singleShot(11200, m_databaseWorker, &DatabaseWorker::emitPersistenceStats);
    QTimer::singleShot(13400, this, [this, outputDirectory, launched] {
        runSelfTests();
        const bool testsPassed = m_selfTestsTotal > 0 && m_selfTestsPassed == m_selfTestsTotal;
        QJsonObject checks{
            {QStringLiteral("three_devices_online_at_start"), m_demoInitialOnline == 3},
            {QStringLiteral("malformed_json_rejected"), m_controller->invalidMessageCount() >= 1},
            {QStringLiteral("sequence_gap_detected"), m_controller->sequenceGapCount() >= 1},
            {QStringLiteral("command_ack_success"), m_controller->commandSuccessCount() >= 2},
            {QStringLiteral("device_offline_alarm"), m_controller->offlineAlarmCount() >= 1},
            {QStringLiteral("protocol_self_tests_pass"), testsPassed},
            {QStringLiteral("sqlite_persisted_telemetry"),
             m_lastPersistenceStats.value(QStringLiteral("telemetry")).toLongLong() >= 5},
        };
        bool allPassed = true;
        for (auto iterator = checks.begin(); iterator != checks.end(); ++iterator) {
            allPassed = allPassed && iterator.value().toBool();
        }
        QJsonObject evidence{
            {QStringLiteral("project"), QStringLiteral("设备通信模拟器与协议测试平台")},
            {QStringLiteral("generated_at"), QDateTime::currentDateTime().toString(Qt::ISODate)},
            {QStringLiteral("simulator_processes_launched"), launched},
            {QStringLiteral("initial_online_devices"), m_demoInitialOnline},
            {QStringLiteral("final_online_devices"), m_deviceModel->onlineCount()},
            {QStringLiteral("communication_records"), m_messageCounter},
            {QStringLiteral("invalid_messages"), m_controller->invalidMessageCount()},
            {QStringLiteral("sequence_gaps"), m_controller->sequenceGapCount()},
            {QStringLiteral("command_success"), m_controller->commandSuccessCount()},
            {QStringLiteral("command_failure"), m_controller->commandFailureCount()},
            {QStringLiteral("offline_alarms"), m_controller->offlineAlarmCount()},
            {QStringLiteral("self_tests_passed"), m_selfTestsPassed},
            {QStringLiteral("self_tests_total"), m_selfTestsTotal},
            {QStringLiteral("checks"), checks},
            {QStringLiteral("all_checks_passed"), allPassed},
            {QStringLiteral("persistence"), QJsonObject::fromVariantMap(m_lastPersistenceStats)},
        };
        QSaveFile file(QDir(outputDirectory).absoluteFilePath(QStringLiteral("auto_demo_evidence.json")));
        if (file.open(QIODevice::WriteOnly)) {
            file.write(QJsonDocument(evidence).toJson(QJsonDocument::Indented));
            file.commit();
        }
        qInfo().noquote() << QJsonDocument(evidence).toJson(QJsonDocument::Compact);
        m_launcher->stopAll();
        QTimer::singleShot(700, QCoreApplication::instance(), &QCoreApplication::quit);
    });
}
