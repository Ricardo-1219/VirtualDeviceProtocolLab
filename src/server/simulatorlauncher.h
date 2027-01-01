#pragma once

#include <QHash>
#include <QObject>
#include <QProcess>

struct LaunchProfile
{
    QString deviceId;
    QString deviceType = QStringLiteral("sensor");
    int telemetryIntervalMs = 1000;
    int heartbeatIntervalMs = 2500;
    int latencyMs = 0;
    int dropEvery = 0;
    int disconnectAfterSeconds = 0;
    bool invalidOnce = false;
    int seed = 1;
};

class SimulatorLauncher : public QObject
{
    Q_OBJECT

public:
    explicit SimulatorLauncher(const QString &logDirectory, QObject *parent = nullptr);
    ~SimulatorLauncher() override;

    bool launch(const LaunchProfile &profile, quint16 port, QString *error = nullptr);
    int launchDemoSet(quint16 port, QString *error = nullptr);
    void stopAll();
    void stop(const QString &deviceId);
    int runningCount() const;
    QStringList deviceIds() const;
    QString executablePath() const;

signals:
    void processStarted(const QString &deviceId, qint64 processId);
    void processFinished(const QString &deviceId, int exitCode, const QString &error);

private:
    QProcess *createProcess(const QString &deviceId);

    QString m_logDirectory;
    QHash<QString, QProcess *> m_processes;
};
