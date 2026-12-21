#pragma once

#include <QObject>
#include <QString>
#include <QTimer>

class AlarmManager;
class DatabaseManager;
class DeviceEventDao;
class DeviceLogDao;
class DeviceSession;
class ProtocolParser;
class SerialManager;
class StatusSampleDao;

class DeviceManager final : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief 构建设备管理器并连接串口、协议解析器、设备会话和持久化模块。
     * @param parent Qt父对象，用于对象生命周期管理
     * @param databaseFilePath 数据库路径；为空时使用应用本地数据目录。
     */
    explicit DeviceManager(QObject *parent = nullptr,
                           const QString &databaseFilePath = QString());

    /**
     * @brief 获取当前设备会话对象
     * @retval DeviceSession* 由DeviceManager持有的设备会话指针
     */
    DeviceSession *device() const;

    /** @retval 数据库文件路径；初始化失败时为空。 */
    QString databasePath() const;

    /** @retval 最近一次数据库错误；没有错误时为空。 */
    QString databaseError() const;

    /**
     * @brief 连接指定串口
     * @param portName 串口名称，例如COM4
     * @param baudRate 通信波特率
     * @retval true 串口连接成功
     * @retval false 串口打开或配置失败
     */
    bool connectPort(const QString &portName, qint32 baudRate);

    /**
     * @brief 断开当前串口连接
     */
    void disconnectPort();

    /**
     * @brief 查询传输层是否已经连接
     * @retval true 串口已打开
     * @retval false 串口未打开
     */
    bool isConnected() const;

    /**
     * @brief 向设备发送get_status状态请求帧
     */
    void requestStatus();

signals:
    /**
     * @brief 串口传输层连接状态改变时发出
     * @param connected 当前是否已连接
     */
    void transportConnected(bool connected);

    /**
     * @brief 通信或协议处理发生错误时发出
     * @param message 可供界面显示的错误信息
     */
    void errorOccurred(const QString &message);

    /**
     * @brief 设备告警评估结果发生变化或重新评估时发出。
     * @param message 告警内容；为空表示正常。
     * @param critical 是否为严重告警。
     */
    void alarmChanged(const QString &message, bool critical);

private:
    /**
     * @brief 收到有效协议包后重新启动设备离线计时器
     */
    void resetHeartbeat();
    void syncTime();

    SerialManager *serial_;
    ProtocolParser *parser_;
    DeviceSession *session_;
    AlarmManager *alarmManager_;
    DatabaseManager *database_;
    StatusSampleDao *statusDao_{nullptr};
    DeviceLogDao *logDao_{nullptr};
    DeviceEventDao *eventDao_{nullptr};
    QTimer offlineTimer_;
    QString portName_;
    qint32 baudRate_{0};
    QString currentDeviceId_;
    QString lastAlarmMessage_;
    bool lastAlarmCritical_{false};
    QString databaseError_;
    bool timeSyncPending_{true};
};

