#include "DeviceLogDao.h"

#include <QDateTime>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>

DeviceLogDao::DeviceLogDao(const QString &connectionName, QObject *parent)
    : QObject(parent), connectionName_(connectionName)
{
}

bool DeviceLogDao::insert(const QString &deviceId, const QString &level,
                          const QString &tag, const QString &message)
{
    if (!QSqlDatabase::contains(connectionName_)) {
        return fail(tr("数据库连接不存在，日志未保存"));
    }
    QSqlDatabase db = QSqlDatabase::database(connectionName_, false);
    if (!db.isOpen()) {
        return fail(tr("数据库尚未打开，日志未保存"));
    }
    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral("INSERT INTO device_logs "
                                      "(received_at_utc, device_id, level, tag, message) "
                                      "VALUES (?,?,?,?,?)"))) {
        return fail(tr("准备日志写入失败：%1").arg(query.lastError().text()));
    }
    query.addBindValue(QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
    query.addBindValue(deviceId);
    query.addBindValue(level);
    query.addBindValue(tag);
    query.addBindValue(message);
    if (!query.exec()) {
        return fail(tr("保存日志失败：%1").arg(query.lastError().text()));
    }
    return true;
}

QString DeviceLogDao::lastError() const
{
    return lastError_;
}

bool DeviceLogDao::fail(const QString &message)
{
    lastError_ = message;
    emit errorOccurred(message);
    return false;
}
