#include "AlarmManager.h"

AlarmManager::AlarmManager(QObject *parent)
    : QObject(parent)
{
}

void AlarmManager::evaluate(const DeviceStatus &status)
{
    if (!status.online) {
        emit alarmChanged(tr("设备离线"), true);
    } else if (status.temperature >= 80.0) {
        emit alarmChanged(tr("芯片温度过高：%1 °C").arg(status.temperature, 0, 'f', 1), true);
    } else if (status.freeHeap > 0 && status.freeHeap < 32 * 1024) {
        emit alarmChanged(tr("可用堆内存偏低：%1 KiB").arg(status.freeHeap / 1024.0, 0, 'f', 1), false);
    } else {
        emit alarmChanged(QString(), false);
    }
}

