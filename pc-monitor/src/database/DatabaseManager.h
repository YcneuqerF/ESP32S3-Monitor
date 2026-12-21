#pragma once

#include <QObject>
#include <QSqlDatabase>
#include <QString>

class DatabaseManager final : public QObject
{
    Q_OBJECT
public:
    /**
     * @brief 创建独立的 SQLite 连接管理器。
     * @param parent Qt 父对象。
     */
    explicit DatabaseManager(QObject *parent = nullptr);
    /** @brief 关闭并移除当前 SQLite 连接。 */
    ~DatabaseManager() override;

    /**
     * @brief 打开数据库文件并创建所需表和索引。
     * @param filePath 数据库文件路径。
     * @retval true 打开及建表成功。
     * @retval false 失败，原因可由 lastError() 获取。
     */
    bool open(const QString &filePath);
    /** @retval true 数据库已经打开；false 尚未打开。 */
    bool isOpen() const;
    /** @retval 已打开的数据库文件绝对路径；未打开时为空。 */
    QString filePath() const;
    /** @retval 最近一次数据库错误；成功打开时为空。 */
    QString lastError() const;
    /**
     * @brief 返回当前连接名，供各 DAO 按需获取连接。
     * @retval 此管理器独有的 Qt SQL 连接名。
     */
    QString connectionName() const;

signals:
    /**
     * @brief 打开或建表失败时发出。
     * @param message 错误描述。
     */
    void errorOccurred(const QString &message);

private:
    /**
     * @brief 创建表和索引；失败时记录错误。
     * @param db 已打开的 SQLite 连接。
     * @retval true 初始化成功；false 初始化失败。
     */
    bool initializeSchema(QSqlDatabase &db);
    /** @brief 关闭并从 Qt 连接池中移除连接。 */
    void close();
    /**
     * @brief 保存并发出错误，返回 false 供调用方直接转交。
     * @param message 错误描述。
     * @retval false 表示操作失败。
     */
    bool fail(const QString &message);

    QString connectionName_;
    QString filePath_;
    QString lastError_;
};
