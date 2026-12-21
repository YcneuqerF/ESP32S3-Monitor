#include "DeviceEventDao.h"

#include <QDateTime>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>

DeviceEventDao::DeviceEventDao(const QString &connectionName, QObject *parent)
    : QObject(parent), connectionName_(connectionName)
{
}

bool DeviceEventDao::insert(const QString &deviceId, const QString &eventType,
                            const QString &detail)
{
    if (!QSqlDatabase::contains(connectionName_)) {
        return fail(tr("数据库连接不存在，事件未保存"));
    }
    QSqlDatabase db = QSqlDatabase::database(connectionName_, false);
    if (!db.isOpen()) {
        return fail(tr("数据库尚未打开，事件未保存"));
    }
    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral("INSERT INTO device_events "
                                      "(occurred_at_utc, device_id, event_type, detail) "
                                      "VALUES (?,?,?,?)"))) {
        return fail(tr("准备事件写入失败：%1").arg(query.lastError().text()));
    }
    query.addBindValue(QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
    query.addBindValue(deviceId);
    query.addBindValue(eventType);
    query.addBindValue(detail);
    if (!query.exec()) {
        return fail(tr("保存事件失败：%1").arg(query.lastError().text()));
    }
    return true;
}

QString DeviceEventDao::lastError() const
{
    return lastError_;
}

bool DeviceEventDao::fail(const QString &message)
{
    lastError_ = message;
    emit errorOccurred(message);
    return false;
}
