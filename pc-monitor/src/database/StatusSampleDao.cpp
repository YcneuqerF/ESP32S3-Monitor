#include "StatusSampleDao.h"

#include <QDateTime>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>

StatusSampleDao::StatusSampleDao(const QString &connectionName, QObject *parent)
    : QObject(parent), connectionName_(connectionName)
{
}

bool StatusSampleDao::insert(const DeviceStatus &status, const QByteArray &rawPayload)
{
    if (!QSqlDatabase::contains(connectionName_)) {
        return fail(tr("数据库连接不存在，状态未保存"));
    }
    QSqlDatabase db = QSqlDatabase::database(connectionName_, false);
    if (!db.isOpen()) {
        return fail(tr("数据库尚未打开，状态未保存"));
    }
    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral(
            "INSERT INTO status_samples (received_at_utc, device_id, firmware_version,"
            "uptime_ms, temperature, cpu0_load, cpu1_load, cpu_frequency_mhz,"
            "chip_model, chip_cores, chip_revision, chip_features, heap_free,"
            "heap_minimum, psram_free, flash_size, psram_size, wifi_connected,"
            "wifi_rssi, reset_reason, watchdog_count, raw_json)"
            " VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)"))) {
        return fail(tr("准备状态写入失败：%1").arg(query.lastError().text()));
    }
    query.addBindValue(QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
    query.addBindValue(status.deviceId);
    query.addBindValue(status.firmwareVersion);
    query.addBindValue(status.uptimeMs);
    query.addBindValue(status.temperature);
    query.addBindValue(status.cpu0Load);
    query.addBindValue(status.cpu1Load);
    query.addBindValue(status.cpuFrequencyMHz);
    query.addBindValue(status.chipModel);
    query.addBindValue(status.chipCores);
    query.addBindValue(status.chipRevision);
    query.addBindValue(static_cast<qint64>(status.chipFeatures));
    query.addBindValue(static_cast<qint64>(status.freeHeap));
    query.addBindValue(static_cast<qint64>(status.minimumFreeHeap));
    query.addBindValue(static_cast<qint64>(status.freePsram));
    query.addBindValue(static_cast<qint64>(status.flashSize));
    query.addBindValue(static_cast<qint64>(status.psramSize));
    query.addBindValue(status.wifiConnected ? 1 : 0);
    query.addBindValue(status.wifiRssi);
    query.addBindValue(status.resetReason);
    query.addBindValue(static_cast<qint64>(status.watchdogCount));
    query.addBindValue(QString::fromUtf8(rawPayload));
    if (!query.exec()) {
        return fail(tr("保存状态失败：%1").arg(query.lastError().text()));
    }
    return true;
}

QString StatusSampleDao::lastError() const
{
    return lastError_;
}

bool StatusSampleDao::fail(const QString &message)
{
    lastError_ = message;
    emit errorOccurred(message);
    return false;
}
