#pragma once

#include <QObject>
#include <QStringList>

#if MONITOR_HAS_QSERIALPORT
#include <QSerialPort>
#elif defined(Q_OS_WIN)
#include <QTimer>
#include <qt_windows.h>
#endif

class SerialManager final : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief 构造串口管理器并初始化当前平台的串口后端
     * @param parent Qt父对象，用于对象生命周期管理
     */
    explicit SerialManager(QObject *parent = nullptr);

    /**
     * @brief 销毁串口管理器并释放串口后端资源
     */
    ~SerialManager() override;

    /**
     * @brief 以指定波特率打开串口
     * @param portName 串口名称，例如COM4
     * @param baudRate 通信波特率
     * @retval true 串口打开成功
     * @retval false 串口打开或配置失败
     */
    bool open(const QString &portName, qint32 baudRate);

    /**
     * @brief 关闭当前串口并发出断开信号
     */
    void close();

    /**
     * @brief 将数据写入当前已打开的串口
     * @param data 待发送的完整字节序列
     * @retval true 数据已完整写入串口后端
     * @retval false 串口未打开或数据未完整写入
     */
    bool send(const QByteArray &data);

    /**
     * @brief 查询串口当前是否处于打开状态
     * @retval true 串口已打开
     * @retval false 串口未打开
     */
    bool isOpen() const;

    /**
     * @brief 枚举操作系统当前可用的串口
     * @retval QStringList 可用串口名称列表
     */
    static QStringList availablePorts();

signals:
    /**
     * @brief 串口后端接收到新数据时发出
     * @param data 本次读取到的原始字节
     */
    void dataReceived(const QByteArray &data);

    /**
     * @brief 串口成功打开后发出
     */
    void connected();

    /**
     * @brief 串口关闭后发出
     */
    void disconnected();

    /**
     * @brief 串口打开、配置或读写发生错误时发出
     * @param message 可供界面显示的错误信息
     */
    void errorOccurred(const QString &message);

private:
    // 构建时选择 Qt SerialPort；未安装该模块的 Windows 环境使用系统串口 API。
#if MONITOR_HAS_QSERIALPORT
    QSerialPort serial_;
#elif defined(Q_OS_WIN)
    void closeHandle();
    void readAvailable();

    HANDLE handle_{INVALID_HANDLE_VALUE};
    QTimer poll_;
#endif
};
