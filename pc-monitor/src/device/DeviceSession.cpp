#include "DeviceSession.h"

#include <QJsonDocument>
#include <QJsonObject>

DeviceSession::DeviceSession(QObject *parent)
    : QObject(parent)
{
}

const DeviceStatus &DeviceSession::status() const
{
    return status_;
}

void DeviceSession::setOffline()
{
    if (status_.online) {
        status_.online = false;
        emit onlineChanged(false);
        emit statusUpdated(status_);
    }
}

void DeviceSession::onPacketReceived(const QByteArray &payload)
{
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(payload, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) {
        emit invalidPacket(tr("JSON 解析失败：%1").arg(error.errorString()));
        return;
    }

    const QJsonObject root = document.object();
    if (root.value(QStringLiteral("type")).toString() == QStringLiteral("log")) {
        emit logReceived(root.value(QStringLiteral("level")).toString(),
                         root.value(QStringLiteral("tag")).toString(),
                         root.value(QStringLiteral("message")).toString());
        return;
    }
    // if the frame type is not "status", return.
    if (root.value(QStringLiteral("type")).toString() != QStringLiteral("status")) {
        return;
    }

    const bool wasOnline = status_.online;
    status_.online = true;
    status_.deviceId = root.value(QStringLiteral("device")).toString();
    status_.firmwareVersion = root.value(QStringLiteral("firmware")).toString();
    status_.uptimeMs = root.value(QStringLiteral("uptime")).toVariant().toLongLong();
    status_.temperature = root.value(QStringLiteral("temperature")).toDouble();
    status_.resetReason = root.value(QStringLiteral("resetReason")).toString();
    status_.watchdogCount = root.value(QStringLiteral("watchdogCount")).toInteger();

    const QJsonObject cpu = root.value(QStringLiteral("cpu")).toObject();
    status_.cpu0Load = cpu.value(QStringLiteral("core0")).toDouble();
    status_.cpu1Load = cpu.value(QStringLiteral("core1")).toDouble();
    status_.cpuFrequencyMHz = cpu.value(QStringLiteral("freq")).toInt();
    const QJsonObject chip = cpu.value(QStringLiteral("chip")).toObject();
    status_.chipModel = chip.value(QStringLiteral("model")).toString();
    status_.chipCores = chip.value(QStringLiteral("cores")).toInt();
    status_.chipRevision = chip.value(QStringLiteral("revision")).toInt();
    status_.chipFeatures = chip.value(QStringLiteral("features")).toInteger();

    const QJsonObject memory = root.value(QStringLiteral("memory")).toObject();
    status_.freeHeap = memory.value(QStringLiteral("heapFree")).toInteger();
    status_.minimumFreeHeap = memory.value(QStringLiteral("heapMinimum")).toInteger();
    status_.freePsram = memory.value(QStringLiteral("psramFree")).toInteger();
    status_.flashSize = memory.value(QStringLiteral("flashSize")).toVariant().toULongLong();
    status_.psramSize = memory.value(QStringLiteral("psramSize")).toVariant().toULongLong();

    const QJsonObject wifi = root.value(QStringLiteral("wifi")).toObject();
    status_.wifiConnected = wifi.value(QStringLiteral("connected")).toBool();
    status_.wifiRssi = wifi.value(QStringLiteral("rssi")).toInt();

    if (!wasOnline) {
        emit onlineChanged(true);
    }
    emit statusFrameReceived(status_, payload);
    emit statusUpdated(status_);
}

