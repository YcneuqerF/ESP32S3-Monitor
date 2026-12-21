#include "database/DatabaseManager.h"
#include "database/DeviceEventDao.h"
#include "database/DeviceLogDao.h"
#include "database/StatusSampleDao.h"
#include "device/DeviceSession.h"

#include <QCoreApplication>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>

#include <iostream>

namespace {
bool require(bool condition, const char *message)
{
    if (!condition) {
        std::cerr << message << '\n';
    }
    return condition;
}

bool countRows(QSqlDatabase &db, const QString &table, int expected)
{
    QSqlQuery query(db);
    return query.exec(QStringLiteral("SELECT COUNT(*) FROM ") + table)
           && query.next() && query.value(0).toInt() == expected;
}
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QTemporaryDir directory(QDir::current().filePath(QStringLiteral("database_test_XXXXXX")));
    if (!require(directory.isValid(), "temporary directory unavailable")) {
        return 1;
    }
    const QString databasePath = directory.filePath(QStringLiteral("monitor.sqlite"));

    DatabaseManager storage;
    if (!require(storage.open(databasePath), "database open or schema creation failed")) {
        std::cerr << storage.lastError().toStdString() << '\n';
        return 1;
    }
    StatusSampleDao statusDao(storage.connectionName());
    DeviceLogDao logDao(storage.connectionName());
    DeviceEventDao eventDao(storage.connectionName());
    DeviceSession session;
    QObject::connect(&session, &DeviceSession::statusFrameReceived, &statusDao,
                     [&statusDao](const DeviceStatus &status, const QByteArray &payload) {
                         statusDao.insert(status, payload);
                     });
    QObject::connect(&session, &DeviceSession::logReceived, &logDao,
                     [&logDao, &session](const QString &level, const QString &tag,
                                          const QString &message) {
                         logDao.insert(session.status().deviceId, level, tag, message);
                     });

    const QByteArray statusPayload = QJsonDocument(QJsonObject{
        {QStringLiteral("type"), QStringLiteral("status")},
        {QStringLiteral("device"), QStringLiteral("ESP32S3-test")},
        {QStringLiteral("uptime"), 1234},
        {QStringLiteral("temperature"), 42.5},
        {QStringLiteral("cpu"), QJsonObject{{QStringLiteral("core0"), 12.5}}},
        {QStringLiteral("memory"), QJsonObject{{QStringLiteral("heapFree"), 40960}}},
    }).toJson(QJsonDocument::Compact);
    session.onPacketReceived(statusPayload);
    session.onPacketReceived(QByteArrayLiteral(
        "{\"type\":\"log\",\"level\":\"WARN\",\"tag\":\"Sensor\",\"message\":\"retry\"}"));
    session.setOffline();
    if (!require(eventDao.insert(session.status().deviceId, QStringLiteral("transport"),
                                 QStringLiteral("disconnected")),
                 "event insert failed")) {
        return 1;
    }

    bool verified = false;
    {
        QSqlDatabase reader = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"),
                                                        QStringLiteral("database_test_reader"));
        reader.setDatabaseName(databasePath);
        if (!require(reader.open(), "reader open failed")) {
            return 1;
        }
        QSqlQuery query(reader);
        verified = countRows(reader, QStringLiteral("status_samples"), 1)
                   && countRows(reader, QStringLiteral("device_logs"), 1)
                   && countRows(reader, QStringLiteral("device_events"), 1)
                   && query.exec(QStringLiteral("SELECT device_id, uptime_ms, temperature, "
                                                "cpu0_load, heap_free, raw_json "
                                                "FROM status_samples"))
                   && query.next()
                   && query.value(0).toString() == QStringLiteral("ESP32S3-test")
                   && query.value(1).toLongLong() == 1234
                   && query.value(2).toDouble() == 42.5
                   && query.value(3).toDouble() == 12.5
                   && query.value(4).toInt() == 40960
                   && query.value(5).toString().toUtf8() == statusPayload;
        query.finish();
        if (verified) {
            verified = query.exec(QStringLiteral("SELECT device_id, level, tag, message "
                                                 "FROM device_logs"))
                       && query.next()
                       && query.value(0).toString() == QStringLiteral("ESP32S3-test")
                       && query.value(1).toString() == QStringLiteral("WARN")
                       && query.value(2).toString() == QStringLiteral("Sensor")
                       && query.value(3).toString() == QStringLiteral("retry");
        }
        query.finish();
        reader.close();
    }
    QSqlDatabase::removeDatabase(QStringLiteral("database_test_reader"));
    return require(verified, "persisted records do not match received frames") ? 0 : 1;
}
