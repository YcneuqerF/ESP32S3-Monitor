#pragma once

#include "device/DeviceStatus.h"

#include <QObject>

class AlarmManager final : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief 构造告警管理器
     * @param parent Qt父对象，用于对象生命周期管理
     */
    explicit AlarmManager(QObject *parent = nullptr);

public slots:
    /**
     * @brief 根据设备在线状态、温度和剩余内存评估当前告警
     * @param status 最新设备状态
     */
    void evaluate(const DeviceStatus &status);

signals:
    /**
     * @brief 告警内容或告警级别发生变化时发出
     * @param message 告警文本；为空表示当前无告警
     * @param critical 是否为严重告警
     */
    void alarmChanged(const QString &message, bool critical);
};

