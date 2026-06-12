#ifndef DATABASEMANGER_H
#define DATABASEMANGER_H

#include <QObject>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QDateTime>
#include <QDebug>
#include <QList>
#include <QDir>

struct DateRecord {
    int id;                 // 主键
    QString content;        // ShowDate界面接收的数据
    QDateTime createTime;   // 数据保存时间

    // 构造函数
    DateRecord(const QString &data = "", const QDateTime &time = QDateTime::currentDateTime())
        : id(-1), content(data), createTime(time) {}
};
class DataBaseManger
{
public:
    static DataBaseManger& getInstance() {
        static DataBaseManger instance;
        return instance;
    }

    // 禁止拷贝和赋值（单例核心）
    DataBaseManger(const DataBaseManger&) = delete;
    DataBaseManger& operator=(const DataBaseManger&) = delete;
    // 保存数据到数据库
    bool saveData(const QString &content);
    // 读取数据库中所有历史记录
    QList<DateRecord> getAllRecords();
    // 人脸用户表操作
    int insertUser(const QString &name);
    QString selectUser(int id);

    bool isDbOpen() const { return db.isOpen(); }
    QSqlError getLastError() const { return db.lastError(); }
private:
    // 只能通过getInstance获取实例
    DataBaseManger();
    ~DataBaseManger();
    // 初始化数据库
    bool initDatabase();
    // 创建数据记录表
    bool createDateRecordTable();
    // 创建人脸用户表
    bool createUserTable();
    // 成员变量
    QSqlDatabase db;               // 数据库连接对象
    const QString DB_NAME = "SharmHome.db"; // 数据库文件名
};

#endif // DATABASEMANGER_H
