#include "server/simulatorlauncher.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>

SimulatorLauncher::SimulatorLauncher(const QString &logDirectory, QObject *parent)
    : QObject(parent)
    , m_logDirectory(logDirectory)
{
    QDir().mkpath(m_logDirectory);
}

SimulatorLauncher::~SimulatorLauncher()
{
    stopAll();
}

QString SimulatorLauncher::executablePath() const
{
#ifdef Q_OS_WIN
    const QString fileName = QStringLiteral("device_simulator.exe");
#else
    const QString fileName = QStringLiteral("device_simulator");
#endif
    return QDir(QCoreApplication::applicationDirPath()).absoluteFilePath(fileName);
}

QProcess *SimulatorLauncher::createProcess(const QString &deviceId)
{
    auto *process = new QProcess(this);
    process->setProcessChannelMode(QProcess::MergedChannels);
    const QString logPath = QDir(m_logDirectory).absoluteFilePath(deviceId + QStringLiteral(".log"));
    process->setStandardOutputFile(logPath, QIODevice::Truncate);
    process->setStandardErrorFile(logPath, QIODevice::Append);
    connect(process,
            qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
            this,
            [this, process, deviceId](int exitCode, QProcess::ExitStatus status) {
                const QString error = status == QProcess::CrashExit
                    ? QStringLiteral("模拟器进程异常退出")
                    : (exitCode == 0 ? QString() : process->errorString());
                m_processes.remove(deviceId);
                emit processFinished(deviceId, exitCode, error);
                process->deleteLater();
            });
    connect(process, &QProcess::errorOccurred, this, [this, deviceId, process](QProcess::ProcessError) {
        if (process->state() == QProcess::NotRunning) {
            emit processFinished(deviceId, -1, process->errorString());
        }
    });
    return process;
}

bool SimulatorLauncher::launch(const LaunchProfile &profile, quint16 port, QString *error)
{
    if (m_processes.contains(profile.deviceId)) {
        if (error) {
            *error = QStringLiteral("设备 %1 已由当前应用启动").arg(profile.deviceId);
        }
        return false;
    }
    const QString executable = executablePath();
    if (!QFileInfo::exists(executable)) {
        if (error) {
            *error = QStringLiteral("未找到模拟器可执行文件：%1").arg(executable);
        }
        return false;
    }

    QStringList arguments{
        QStringLiteral("--host"), QStringLiteral("127.0.0.1"),
        QStringLiteral("--port"), QString::number(port),
        QStringLiteral("--id"), profile.deviceId,
        QStringLiteral("--type"), profile.deviceType,
        QStringLiteral("--interval"), QString::number(profile.telemetryIntervalMs),
        QStringLiteral("--heartbeat"), QString::number(profile.heartbeatIntervalMs),
        QStringLiteral("--latency-ms"), QString::number(profile.latencyMs),
        QStringLiteral("--drop-every"), QString::number(profile.dropEvery),
        QStringLiteral("--disconnect-after"), QString::number(profile.disconnectAfterSeconds),
        QStringLiteral("--seed"), QString::number(profile.seed),
        QStringLiteral("--verbose"),
    };
    if (profile.invalidOnce) {
        arguments.append(QStringLiteral("--invalid-once"));
    }
    QProcess *process = createProcess(profile.deviceId);
    m_processes.insert(profile.deviceId, process);
    process->start(executable, arguments);
    if (!process->waitForStarted(2500)) {
        m_processes.remove(profile.deviceId);
        if (error) {
            *error = process->errorString();
        }
        process->deleteLater();
        return false;
    }
    emit processStarted(profile.deviceId, process->processId());
    return true;
}

int SimulatorLauncher::launchDemoSet(quint16 port, QString *error)
{
    const QList<LaunchProfile> profiles = {
        LaunchProfile{QStringLiteral("env-01"), QStringLiteral("environment"), 1000, 2500, 0, 0, 0, false, 1},
        LaunchProfile{QStringLiteral("plug-02"), QStringLiteral("smartplug"), 900, 2200, 0, 3, 0, false, 2},
        LaunchProfile{QStringLiteral("gateway-03"), QStringLiteral("gateway"), 1200, 2500, 0, 0, 0, true, 3},
    };
    int started = 0;
    QStringList failures;
    for (const LaunchProfile &profile : profiles) {
        QString launchError;
        if (launch(profile, port, &launchError)) {
            ++started;
        } else {
            failures.append(profile.deviceId + QStringLiteral(": ") + launchError);
        }
    }
    if (!failures.isEmpty() && error) {
        *error = failures.join(QStringLiteral("；"));
    }
    return started;
}

void SimulatorLauncher::stopAll()
{
    const QList<QProcess *> processes = m_processes.values();
    m_processes.clear();
    for (QProcess *process : processes) {
        if (process->state() != QProcess::NotRunning) {
            process->terminate();
            if (!process->waitForFinished(800)) {
                process->kill();
                process->waitForFinished(500);
            }
        }
    }
}

void SimulatorLauncher::stop(const QString &deviceId)
{
    QProcess *process = m_processes.take(deviceId);
    if (!process) {
        return;
    }
    if (process->state() != QProcess::NotRunning) {
        process->terminate();
        if (!process->waitForFinished(800)) {
            process->kill();
            process->waitForFinished(500);
        }
    }
}

int SimulatorLauncher::runningCount() const
{
    int count = 0;
    for (QProcess *process : m_processes) {
        if (process->state() == QProcess::Running) {
            ++count;
        }
    }
    return count;
}

QStringList SimulatorLauncher::deviceIds() const
{
    return m_processes.keys();
}
