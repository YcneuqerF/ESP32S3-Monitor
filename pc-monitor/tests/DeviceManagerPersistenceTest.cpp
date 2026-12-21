#include "device/DeviceManager.h"
#include "device/DeviceSession.h"

#include <QCoreApplication>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlDatabase>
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
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QTemporaryDir directory(QDir::current().filePath(QStringLiteral("device_manager_test_XXXXXX")));
    if (!require(directory.isValid(), "temporary directory unavailable")) {
        return 1;
    }
    const QString databasePath = directory.filePath(QStringLiteral("monitor.sqlite"));
    DeviceManager manager(nullptr, databasePath);
    if (!require(manager.databaseError().isEmpty() && manager.databasePath() == databasePath,
                 "DeviceManager did not initialize persistence")) {
        std::cerr << manager.databaseError().toStdString() << '\n';
        return 1;
    }

    const QByteArray statusPayload = QJsonDocument(QJsonObject{
        {QStringLiteral("type"), QStringLiteral("status")},
        {QStringLiteral("device"), QStringLiteral("ESP32S3-test")},
        {QStringLiteral("temperature"), 85.0},
    }).toJson(QJsonDocument::Compact);
    manager.device()->onPacketReceived(statusPayload);
    manager.device()->onPacketReceived(QByteArrayLiteral(
        "{\"type\":\"log\",\"level\":\"INFO\",\"tag\":\"Boot\",\"message\":\"ready\"}"));
    manager.device()->setOffline();

    bool verified = false;
    {
        QSqlDatabase reader = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"),
                                                        QStringLiteral("device_manager_test_reader"));
        reader.setDatabaseName(databasePath);
        if (!require(reader.open(), "reader open failed")) {
            return 1;
        }
        QSqlQuery query(reader);
        verified = query.exec(QStringLiteral("SELECT device_id, raw_json FROM status_samples"))
                   && query.next()
                   && query.value(0).toString() == QStringLiteral("ESP32S3-test")
                   && query.value(1).toString().toUtf8() == statusPayload
                   && !query.next();
        query.finish();
        if (verified) {
            verified = query.exec(QStringLiteral("SELECT device_id, level, message "
                                                 "FROM device_logs"))
                       && query.next()
                       && query.value(0).toString() == QStringLiteral("ESP32S3-test")
                       && query.value(1).toString() == QStringLiteral("INFO")
                       && query.value(2).toString() == QStringLiteral("ready")
                       && !query.next();
        }
        query.finish();
        if (verified) {
            verified = query.exec(QStringLiteral("SELECT COUNT(*) FROM device_events "
                                                 "WHERE device_id='ESP32S3-test' "
                                                 "AND event_type='alarm'"))
                       && query.next() && query.value(0).toInt() == 2;
        }
        query.finish();
        reader.close();
    }
    QSqlDatabase::removeDatabase(QStringLiteral("device_manager_test_reader"));
    return require(verified, "DeviceManager did not persist session data and alarms") ? 0 : 1;
}
