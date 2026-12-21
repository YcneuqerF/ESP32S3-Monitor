#pragma once

#include <QObject>
#include <QString>

class DeviceEventDao final : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief 通过指定 Qt SQL 连接保存连接和告警事件。
     * @param connectionName DatabaseManager 提供的连接名。
     * @param parent Qt 父对象。
     */
    explicit DeviceEventDao(const QString &connectionName, QObject *parent = nullptr);

    /**
     * @brief 保存一次连接、告警或恢复事件。
     * @param deviceId 已知设备 ID；未知时为空。
     * @param eventType 事件类型。
     * @param detail 事件详情。
     * @retval true 写入成功；false 写入失败。
     */
    bool insert(const QString &deviceId, const QString &eventType,
                const QString &detail);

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
