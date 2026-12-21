#include "DeviceManager.h"

#include "DeviceSession.h"
#include "alarm/AlarmManager.h"
#include "communication/SerialManager.h"
#include "database/DatabaseManager.h"
#include "database/DeviceEventDao.h"
#include "database/DeviceLogDao.h"
#include "database/StatusSampleDao.h"
#include "protocol/ProtocolParser.h"

#include <QDateTime>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

DeviceManager::DeviceManager(QObject *parent, const QString &databaseFilePath)
    : QObject(parent)
    , serial_(new SerialManager(this))
    , parser_(new ProtocolParser(this))
    , session_(new DeviceSession(this))
    , alarmManager_(new AlarmManager(this))
    , database_(new DatabaseManager(this))
{
    offlineTimer_.setSingleShot(true);
    offlineTimer_.setInterval(3500);
    connect(serial_, &SerialManager::dataReceived, parser_, &ProtocolParser::appendData);
    connect(parser_, &ProtocolParser::packetReceived, session_, &DeviceSession::onPacketReceived);
    // 连接成功本身并不会立刻发送时间；收到设备的第一帧数据时，才调用 syncTime()
    connect(parser_, &ProtocolParser::packetReceived, this, [this] {
        resetHeartbeat();
        if (timeSyncPending_) {
            syncTime();
        }
    });
    connect(&offlineTimer_, &QTimer::timeout, session_, &DeviceSession::setOffline);
    connect(session_, &DeviceSession::statusUpdated,
            alarmManager_, &AlarmManager::evaluate);
    connect(session_, &DeviceSession::statusFrameReceived, this,
            [this](const DeviceStatus &status, const QByteArray &payload) {
                currentDeviceId_ = status.deviceId;
                if (statusDao_ != nullptr) {
                    statusDao_->insert(status, payload);
                }
            });
    connect(session_, &DeviceSession::logReceived, this,
            [this](const QString &level, const QString &tag, const QString &message) {
                if (logDao_ != nullptr) {
                    logDao_->insert(currentDeviceId_, level, tag, message);
                }
            });
    connect(alarmManager_, &AlarmManager::alarmChanged, this,
            [this](const QString &message, bool critical) {
                if (message != lastAlarmMessage_ || critical != lastAlarmCritical_) {
                    lastAlarmMessage_ = message;
                    lastAlarmCritical_ = critical;
                    if (eventDao_ != nullptr) {
                        eventDao_->insert(currentDeviceId_,
                                          message.isEmpty() ? QStringLiteral("alarm_cleared")
                                                            : QStringLiteral("alarm"),
                                          message.isEmpty() ? tr("告警解除") : message);
                    }
                }
                emit alarmChanged(message, critical);
            });
    connect(serial_, &SerialManager::connected, this, [this] {
        timeSyncPending_ = true;
        currentDeviceId_.clear();
        if (eventDao_ != nullptr) {
            eventDao_->insert(currentDeviceId_, QStringLiteral("transport"),
                              tr("连接串口 %1，波特率 %2").arg(portName_).arg(baudRate_));
        }
        emit transportConnected(true);
    });
    connect(serial_, &SerialManager::disconnected, this, [this] {
        offlineTimer_.stop();
        parser_->clear();
        session_->setOffline();
        if (eventDao_ != nullptr) {
            eventDao_->insert(currentDeviceId_, QStringLiteral("transport"),
                              tr("断开串口 %1").arg(portName_));
        }
        emit transportConnected(false);
    });
    connect(serial_, &SerialManager::errorOccurred, this, &DeviceManager::errorOccurred);
    connect(session_, &DeviceSession::invalidPacket, this, &DeviceManager::errorOccurred);

    connect(database_, &DatabaseManager::errorOccurred, this, [this](const QString &message) {
        databaseError_ = message;
        emit errorOccurred(message);
    });
    const QString databasePath = databaseFilePath.isEmpty()
        ? QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation))
              .filePath(QStringLiteral("monitor.sqlite"))
        : databaseFilePath;
    if (database_->open(databasePath)) {
        const QString connectionName = database_->connectionName();
        statusDao_ = new StatusSampleDao(connectionName, this);
        logDao_ = new DeviceLogDao(connectionName, this);
        eventDao_ = new DeviceEventDao(connectionName, this);
        const auto forwardDatabaseError = [this](const QString &message) {
            databaseError_ = message;
            emit errorOccurred(message);
        };
        connect(statusDao_, &StatusSampleDao::errorOccurred, this, forwardDatabaseError);
        connect(logDao_, &DeviceLogDao::errorOccurred, this, forwardDatabaseError);
        connect(eventDao_, &DeviceEventDao::errorOccurred, this, forwardDatabaseError);
    }
}

DeviceSession *DeviceManager::device() const
{
    return session_;
}

QString DeviceManager::databasePath() const
{
    return database_->filePath();
}

QString DeviceManager::databaseError() const
{
    return databaseError_;
}

bool DeviceManager::connectPort(const QString &portName, qint32 baudRate)
{
    if (serial_->isOpen()) {
        serial_->close();
    }
    portName_ = portName;
    baudRate_ = baudRate;
    return serial_->open(portName, baudRate);
}

void DeviceManager::disconnectPort()
{
    serial_->close();
}

bool DeviceManager::isConnected() const
{
    return serial_->isOpen();
}

void DeviceManager::requestStatus()
{
    const QJsonObject command{{QStringLiteral("cmd"), QStringLiteral("get_status")}};
    const QByteArray packet = ProtocolParser::frame(QJsonDocument(command).toJson(QJsonDocument::Compact));
    if (!serial_->send(packet)) {
        emit errorOccurred(tr("状态请求发送失败：串口未连接或写入未完成"));
    }
}

void DeviceManager::syncTime()
{
    // currentSecsSinceEpoch 获取 Qt 所在电脑当前的 Unix 时间戳，即从 1970-01-01 00:00:00 UTC 起经过的秒数
    const QByteArray payload = QByteArrayLiteral("{\"cmd\":\"set_time\",\"epoch\":")
                               + QByteArray::number(QDateTime::currentSecsSinceEpoch()) + '}';
    const QByteArray packet = ProtocolParser::frame(payload);
    // 将时间数据发到串口
    if (serial_->send(packet)) {
        timeSyncPending_ = false;
    } else {
        emit errorOccurred(tr("设备校时发送失败"));
    }
}

void DeviceManager::resetHeartbeat()
{
    offlineTimer_.start();
}

