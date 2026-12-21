#pragma once

#include "DeviceStatus.h"

#include <QByteArray>
#include <QObject>

class DeviceSession final : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief 构建设备会话并初始化设备状态
     * @param parent Qt父对象，用于对象生命周期管理
     */
    explicit DeviceSession(QObject *parent = nullptr);

    /**
     * @brief 获取最近一次解析得到的设备状态
     * @retval const DeviceStatus& 当前设备状态的只读引用
     */
    const DeviceStatus &status() const;

    /**
     * @brief 将设备标记为离线并通知状态变化
     */
    void setOffline();

public slots:
    /**
     * @brief 解析状态JSON负载并更新设备会话
     * @param payload 不含两字节长度头的UTF-8 JSON负载
     */
    void onPacketReceived(const QByteArray &payload);

signals:
    /**
     * @brief 设备状态成功更新时发出
     * @param status 最新设备状态
     */
    void statusUpdated(const DeviceStatus &status);

    /**
     * @brief 收到并成功解析设备状态帧时发出，保留原始 JSON 以供归档。
     * @param status 已解析的设备状态。
     * @param payload 不含长度头的原始 JSON。
     */
    void statusFrameReceived(const DeviceStatus &status, const QByteArray &payload);

    /**
     * @brief 设备在线状态发生变化时发出
     * @param online 当前是否在线
     */
    void onlineChanged(bool online);

    /**
     * @brief 收到无效JSON或不符合协议的数据包时发出
     * @param reason 数据包无效的原因
     */
    void invalidPacket(const QString &reason);

    /** @brief 收到设备主动发送的日志帧。 */
    void logReceived(const QString &level, const QString &tag, const QString &message);

private:
    DeviceStatus status_;
};

