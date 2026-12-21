#include "DevicePanel.h"

#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QVBoxLayout>

namespace {
    /**
     * @brief 将毫秒数格式化为“天 时:分:秒”文本
     * @param milliseconds 待格式化的持续时间，单位为毫秒
     * @return 格式化后的持续时间文本
     */
    QString durationText(qint64 milliseconds)
    {
        qint64 seconds = milliseconds / 1000;
        const qint64 days = seconds / 86400;
        seconds %= 86400;
        const qint64 hours = seconds / 3600;
        seconds %= 3600;
        const qint64 minutes = seconds / 60;
        seconds %= 60;
        return QStringLiteral("%1天 %2:%3:%4")
            .arg(days).arg(hours, 2, 10, QLatin1Char('0'))
            .arg(minutes, 2, 10, QLatin1Char('0')).arg(seconds, 2, 10, QLatin1Char('0'));
    }

    /**
     * @brief 创建一个初始内容为“--”且文本可选中的状态值标签
     * @param parent 标签所属的父窗口部件
     * @return 新创建的 QLabel 指针，其生命周期由 parent 管理
     */
    QLabel *valueLabel(QWidget *parent)
    {
        auto *label = new QLabel(QStringLiteral("--"), parent);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        return label;
    }
}

DevicePanel::DevicePanel(QWidget *parent)
    : QWidget(parent)
    , onlineValue_(valueLabel(this))
    , deviceValue_(valueLabel(this))
    , firmwareValue_(valueLabel(this))
    , uptimeValue_(valueLabel(this))
    , temperatureValue_(valueLabel(this))
    , cpuValue_(valueLabel(this))
    , chipValue_(valueLabel(this))
    , heapValue_(valueLabel(this))
    , minimumHeapValue_(valueLabel(this))
    , psramValue_(valueLabel(this))
    , flashSizeValue_(valueLabel(this))
    , psramSizeValue_(valueLabel(this))
    , wifiValue_(valueLabel(this))
    , resetValue_(valueLabel(this))
    , watchdogValue_(valueLabel(this))
{
    auto *deviceBox = new QGroupBox(tr("设备"), this);
    auto *deviceForm = new QFormLayout(deviceBox);
    deviceForm->addRow(tr("状态"), onlineValue_);
    deviceForm->addRow(tr("设备 ID"), deviceValue_);
    deviceForm->addRow(tr("固件版本"), firmwareValue_);
    deviceForm->addRow(tr("运行时间"), uptimeValue_);
    deviceForm->addRow(tr("复位原因"), resetValue_);
    deviceForm->addRow(tr("看门狗次数"), watchdogValue_);

    auto *systemBox = new QGroupBox(tr("系统状态"), this);
    auto *systemForm = new QFormLayout(systemBox);
    systemForm->addRow(tr("芯片温度"), temperatureValue_);
    systemForm->addRow(tr("CPU"), cpuValue_);
    systemForm->addRow(tr("芯片信息"), chipValue_);
    systemForm->addRow(tr("Flash 总容量"), flashSizeValue_);
    systemForm->addRow(tr("PSRAM 总容量"), psramSizeValue_);
    systemForm->addRow(tr("可用堆"), heapValue_);
    systemForm->addRow(tr("历史最小堆"), minimumHeapValue_);
    systemForm->addRow(tr("可用 PSRAM"), psramValue_);
    systemForm->addRow(tr("Wi-Fi"), wifiValue_);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(deviceBox);
    layout->addWidget(systemBox);
    layout->addStretch();
}

void DevicePanel::updateStatus(const DeviceStatus &status)
{
    onlineValue_->setText(status.online ? tr("在线") : tr("离线"));
    onlineValue_->setStyleSheet(status.online ? QStringLiteral("color:#14833b;font-weight:600")
                                               : QStringLiteral("color:#b42318;font-weight:600"));
    deviceValue_->setText(status.deviceId.isEmpty() ? QStringLiteral("--") : status.deviceId);
    firmwareValue_->setText(status.firmwareVersion.isEmpty() ? QStringLiteral("--") : status.firmwareVersion);
    uptimeValue_->setText(durationText(status.uptimeMs));
    temperatureValue_->setText(tr("%1 °C").arg(status.temperature, 0, 'f', 1));
    cpuValue_->setText(tr("核0 %1% / 核1 %2% @ %3 MHz")
                           .arg(status.cpu0Load, 0, 'f', 1).arg(status.cpu1Load, 0, 'f', 1)
                           .arg(status.cpuFrequencyMHz));
    chipValue_->setText(status.chipModel.isEmpty() ? QStringLiteral("--")
        : tr("%1 / %2 核 / 修订 %3.%4 / 特性 0x%5")
              .arg(status.chipModel).arg(status.chipCores)
              .arg(status.chipRevision / 100)
              .arg(status.chipRevision % 100, 2, 10, QLatin1Char('0'))
              .arg(QString::number(status.chipFeatures, 16).toUpper()));
    flashSizeValue_->setText(status.flashSize == 0 ? QStringLiteral("--")
        : tr("%1 MiB").arg(status.flashSize / 1048576.0, 0, 'f', 1));
    psramSizeValue_->setText(status.psramSize == 0 ? QStringLiteral("--")
        : tr("%1 MiB").arg(status.psramSize / 1048576.0, 0, 'f', 1));
    heapValue_->setText(tr("%1 KiB").arg(status.freeHeap / 1024.0, 0, 'f', 1));
    minimumHeapValue_->setText(tr("%1 KiB").arg(status.minimumFreeHeap / 1024.0, 0, 'f', 1));
    psramValue_->setText(tr("%1 KiB").arg(status.freePsram / 1024.0, 0, 'f', 1));
    wifiValue_->setText(status.wifiConnected ? tr("已连接，RSSI %1 dBm").arg(status.wifiRssi) : tr("未连接"));
    resetValue_->setText(status.resetReason.isEmpty() ? QStringLiteral("--") : status.resetReason);
    watchdogValue_->setText(QString::number(status.watchdogCount));
}

