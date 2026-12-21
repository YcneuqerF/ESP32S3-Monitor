#include "DatabaseManager.h"

#include <QDir>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>

DatabaseManager::DatabaseManager(QObject *parent)
    : QObject(parent)
    , connectionName_(QStringLiteral("monitor_%1").arg(
          QUuid::createUuid().toString(QUuid::WithoutBraces)))
{
}

DatabaseManager::~DatabaseManager()
{
    close();
}

bool DatabaseManager::open(const QString &filePath)
{
    if (filePath.isEmpty()) {
        return fail(tr("数据库路径为空"));
    }
    const QString absolutePath = QFileInfo(filePath).absoluteFilePath();
    if (isOpen()) {
        return absolutePath == filePath_ || fail(tr("数据库已打开：%1").arg(filePath_));
    }
    if (!QDir().mkpath(QFileInfo(absolutePath).absolutePath())) {
        return fail(tr("无法创建数据库目录：%1").arg(absolutePath));
    }

    bool ready = false;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName_);
        db.setDatabaseName(absolutePath);
        if (!db.open()) {
            fail(tr("打开数据库失败：%1").arg(db.lastError().text()));
        } else if (initializeSchema(db)) {
            filePath_ = absolutePath;
            lastError_.clear();
            ready = true;
        }
    }
    if (!ready) {
        close();
    }
    return ready;
}

bool DatabaseManager::isOpen() const
{
    return QSqlDatabase::contains(connectionName_)
           && QSqlDatabase::database(connectionName_, false).isOpen();
}

QString DatabaseManager::filePath() const
{
    return filePath_;
}

QString DatabaseManager::lastError() const
{
    return lastError_;
}

QString DatabaseManager::connectionName() const
{
    return connectionName_;
}

bool DatabaseManager::initializeSchema(QSqlDatabase &db)
{
    const QStringList statements = {
        QStringLiteral("CREATE TABLE IF NOT EXISTS status_samples ("
                       "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                       "received_at_utc TEXT NOT NULL, device_id TEXT NOT NULL,"
                       "firmware_version TEXT, uptime_ms INTEGER, temperature REAL,"
                       "cpu0_load REAL, cpu1_load REAL, cpu_frequency_mhz INTEGER,"
                       "chip_model TEXT, chip_cores INTEGER, chip_revision INTEGER,"
                       "chip_features INTEGER, heap_free INTEGER, heap_minimum INTEGER,"
                       "psram_free INTEGER, flash_size INTEGER, psram_size INTEGER,"
                       "wifi_connected INTEGER, wifi_rssi INTEGER, reset_reason TEXT,"
                       "watchdog_count INTEGER, raw_json TEXT NOT NULL)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_status_device_time "
                       "ON status_samples(device_id, received_at_utc)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS device_logs ("
                       "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                       "received_at_utc TEXT NOT NULL, device_id TEXT,"
                       "level TEXT NOT NULL, tag TEXT NOT NULL, message TEXT NOT NULL)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_logs_device_time "
                       "ON device_logs(device_id, received_at_utc)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS device_events ("
                       "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                       "occurred_at_utc TEXT NOT NULL, device_id TEXT,"
                       "event_type TEXT NOT NULL, detail TEXT NOT NULL)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_events_device_time "
                       "ON device_events(device_id, occurred_at_utc)"),
    };
    for (const QString &statement : statements) {
        QSqlQuery query(db);
        if (!query.exec(statement)) {
            return fail(tr("初始化数据库失败：%1").arg(query.lastError().text()));
        }
    }
    return true;
}

void DatabaseManager::close()
{
    if (QSqlDatabase::contains(connectionName_)) {
        {
            QSqlDatabase db = QSqlDatabase::database(connectionName_, false);
            db.close();
        }
        QSqlDatabase::removeDatabase(connectionName_);
    }
    filePath_.clear();
}

bool DatabaseManager::fail(const QString &message)
{
    lastError_ = message;
    emit errorOccurred(message);
    return false;
}
