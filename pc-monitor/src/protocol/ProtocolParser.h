#pragma once

#include <QByteArray>
#include <QObject>

class ProtocolParser final : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief 构造流式协议解析器
     * @param parent Qt父对象，用于对象生命周期管理
     */
    explicit ProtocolParser(QObject *parent = nullptr);

    /**
     * @brief 将新收到的串口字节追加到缓存并解析完整协议帧
     * @param data 本次收到的原始串口数据
     */
    void appendData(const QByteArray &data);

    /**
     * @brief 清空尚未完成解析的缓存数据
     */
    void clear();

    /**
     * @brief 为负载添加两字节大端长度头
     * @param payload 待封装的协议负载
     * @retval QByteArray 完整协议帧；负载超过65535字节时返回空数组
     */
    static QByteArray frame(const QByteArray &payload);

signals:
    /**
     * @brief 成功解析出一个完整协议帧时发出
     * @param payload 不含两字节长度头的负载数据
     */
    void packetReceived(const QByteArray &payload);

private:
    QByteArray buffer_;
};

