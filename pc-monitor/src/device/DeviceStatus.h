#pragma once

#include <QMetaType>
#include <QString>
#include <QtTypes>

struct DeviceStatus
{
    QString deviceId;
    QString firmwareVersion;
    bool online{false};
    qint64 uptimeMs{0};
    double temperature{0.0};
    double cpu0Load{0.0};
    double cpu1Load{0.0};
    int cpuFrequencyMHz{0};
    QString chipModel;
    int chipCores{0};
    int chipRevision{0};
    quint32 chipFeatures{0};
    quint32 freeHeap{0};
    quint32 minimumFreeHeap{0};
    quint32 freePsram{0};
    quint64 flashSize{0};
    quint64 psramSize{0};
    bool wifiConnected{false};
    int wifiRssi{0};
    QString resetReason;
    quint32 watchdogCount{0};
};

Q_DECLARE_METATYPE(DeviceStatus)

