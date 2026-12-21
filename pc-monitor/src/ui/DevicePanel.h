#pragma once

#include "device/DeviceStatus.h"

#include <QWidget>

class QLabel;

class DevicePanel final : public QWidget
{
    Q_OBJECT

public:
    /**
     * @brief 构造设备状态面板并创建各状态显示控件
     * @param parent Qt父控件
     */
    explicit DevicePanel(QWidget *parent = nullptr);

public slots:
    /**
     * @brief 使用最新设备状态刷新面板中的所有显示项
     * @param status 最新设备状态
     */
    void updateStatus(const DeviceStatus &status);

private:
    QLabel *onlineValue_;
    QLabel *deviceValue_;
    QLabel *firmwareValue_;
    QLabel *uptimeValue_;
    QLabel *temperatureValue_;
    QLabel *cpuValue_;
    QLabel *chipValue_;
    QLabel *heapValue_;
    QLabel *minimumHeapValue_;
    QLabel *psramValue_;
    QLabel *flashSizeValue_;
    QLabel *psramSizeValue_;
    QLabel *wifiValue_;
    QLabel *resetValue_;
    QLabel *watchdogValue_;
};

