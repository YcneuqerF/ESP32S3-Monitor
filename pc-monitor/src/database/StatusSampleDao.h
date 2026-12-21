#pragma once

#include "device/DeviceStatus.h"

#include <QByteArray>
#include <QObject>
#include <QString>

class StatusSampleDao final : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief 通过指定 Qt SQL 连接保存状态采样。
     * @param connectionName DatabaseManager 提供的连接名。
     * @param parent Qt 父对象。
     */
    explicit StatusSampleDao(const QString &connectionName, QObject *parent = nullptr);

    /**
     * @brief 保存一次设备上报的状态及原始 JSON。
     * @param status 已解析的设备状态。
     * @param rawPayload 不含长度头的 JSON 负载。
     * @retval true 写入成功；false 写入失败。
     */
    bool insert(const DeviceStatus &status, const QByteArray &rawPayload);

    /** @retval 最近一次写入错误；尚无错误时为空。 */
    QString lastError() const;

signals:
    /** @brief 写入失败时发出。
     * @param message 错误描述。
     */
    void errorOccurred(const QString &message);

private:
    /** @brief 保存并发出错误。
     * @param message 错误描述。
     * @retval false 表示写入失败。
     */
    bool fail(const QString &message);

    QString connectionName_;
    QString lastError_;
};
