#pragma once

#include <QString>
#include <QVector>

struct SelfTestResult
{
    QString id;
    QString name;
    bool passed = false;
    QString evidence;
};

class ProtocolSelfTest
{
public:
    static QVector<SelfTestResult> runAll();
};
