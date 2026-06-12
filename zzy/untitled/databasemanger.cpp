#include "databasemanger.h"

DataBaseManger::DataBaseManger()
{
    if (initDatabase()) {
        qDebug() << "[DataBaseManger] 数据库初始化成功";
    } else {
        qDebug() << "[DataBaseManger] 数据库初始化失败";
    }
}

DataBaseManger::~DataBaseManger() {
    if (db.isOpen()) {
        db.close();
        qDebug() << "[DataBaseManger] 数据库连接已关闭";
    }
}
// 初始化数据库
bool DataBaseManger::initDatabase() {
    db = QSqlDatabase::addDatabase("QSQLITE");

    // 2. 设置数据库文件路径
    QDir currentDir = QDir::current();
    QString dbPath = currentDir.absoluteFilePath(DB_NAME);
    db.setDatabaseName(dbPath);
    qDebug() << "[DataBaseManger] 数据库文件路径：" << dbPath;

    // 3. 打开数据库
    if (!db.open()) {
        qDebug() << "[DataBaseManger] 数据库打开失败：" << db.lastError().text();
        return false;
    }

    // 4. 创建数据表
    if (!createDateRecordTable() || !createUserTable()) {
        db.close();
        return false;
    }

    return true;
}

// 创建date_record表：id(主键自增)、content(数据内容)、create_time(保存时间)
bool DataBaseManger::createDateRecordTable() {
    QSqlQuery query;
    QString createSql = R"(
        CREATE TABLE IF NOT EXISTS date_record (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            content TEXT NOT NULL,
            create_time DATETIME NOT NULL
        )
    )";

    if (!query.exec(createSql)) {
        qDebug() << "[DataBaseManger] 创建数据表失败：" << query.lastError().text();
        return false;
    }
    return true;
}

// 创建人脸用户表
bool DataBaseManger::createUserTable() {
    QSqlQuery query(db);
    QString createSql = R"(
        CREATE TABLE IF NOT EXISTS user (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            name VARCHAR(20) NOT NULL
        )
    )";

    if (!query.exec(createSql)) {
        qDebug() << "[DataBaseManger] 创建用户表失败：" << query.lastError().text();
        return false;
    }
    qDebug() << "[DataBaseManger] 用户表创建成功/已存在";
    return true;
}

// 保存数据到数据库
bool DataBaseManger::saveData(const QString &content) {
    // 校验数据非空
    if (content.trimmed().isEmpty()) {
        qDebug() << "[DataBaseManger] 保存的数据为空，跳过";
        return false;
    }
    // 校验数据库连接
    if (!db.isOpen()) {
        qDebug() << "[DataBaseManger] 数据库未打开，尝试重新连接...";
        if (db.isValid()) {
            db.close();
        }
        QDir currentDir = QDir::current();
        QString dbPath = currentDir.absoluteFilePath(DB_NAME);
        db.setDatabaseName(dbPath);
        if (!db.open()) {
            qDebug() << "[DataBaseManger] 数据库重连失败：" << db.lastError().text();
            return false;
        }
        qDebug() << "[DataBaseManger] 数据库重连成功！";
    }
    QSqlQuery query(db);
    // 插入数据
    QString insertSql = R"(
        INSERT INTO date_record (content, create_time)
        VALUES (:content, :time)
    )";
    query.prepare(insertSql);
    query.bindValue(":content", content.trimmed());
    query.bindValue(":time", QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"));

    if (!query.exec()) {
        qDebug() << "[DataBaseManger] 保存数据失败：" << query.lastError().text();
        return false;
    }
    return true;
}

// 读取所有历史记录
QList<DateRecord> DataBaseManger::getAllRecords() {
    QList<DateRecord> records;

    // 校验数据库连接
    if (!db.isOpen()) {
        qDebug() << "[DataBaseManger] 数据库未打开，读取数据失败";
        return records;
    }

    QSqlQuery query;
    // 查询所有记录
    QString selectSql = "SELECT id, content, create_time FROM date_record ORDER BY create_time DESC";
    if (!query.exec(selectSql)) {
        qDebug() << "[DataBaseManger] 读取历史记录失败：" << query.lastError().text();
        return records;
    }

    // 遍历查询结果，封装为DateRecord结构体
    while (query.next()) {
        DateRecord record;
        record.id = query.value(0).toInt();                // 第0列：id
        record.content = query.value(1).toString();        // 第1列：content
        // 第2列：create_time
        record.createTime = QDateTime::fromString(query.value(2).toString(), "yyyy-MM-dd HH:mm:ss");
        records.append(record);
    }

    qDebug() << "[DataBaseManger] 读取历史记录完成，共" << records.size() << "条";
    return records;
}

// 插入用户（人脸录入）
int DataBaseManger::insertUser(const QString &name) {
    // 1. 校验参数和连接
    QString cleanName = name.trimmed();
    if (cleanName.isEmpty()) {
        qDebug() << "[DataBaseManger] 用户名不能为空";
        return -1;
    }
    if (!db.isOpen()) {
        qDebug() << "[DataBaseManger] 数据库未打开，插入用户失败";
        return -1;
    }

    // 2. 执行插入
    QSqlQuery query(db);
    query.prepare("INSERT INTO user (name) VALUES (:name)");
    query.bindValue(":name", cleanName);
    if (!query.exec()) {
        qDebug() << "[DataBaseManger] 插入用户失败：" << query.lastError().text();
        return -1;
    }

    // 3. 获取最新插入的ID
    int newId = query.lastInsertId().toInt();
    qDebug() << "[DataBaseManger] 插入用户成功，ID：" << newId << " 姓名：" << cleanName;
    return newId;
}

// 查询用户（人脸识别）
QString DataBaseManger::selectUser(int id) {
    // 1. 校验参数和连接
    if (id <= 0) {
        qDebug() << "[DataBaseManger] 用户ID无效（必须>0）";
        return "";
    }
    if (!db.isOpen()) {
        qDebug() << "[DataBaseManger] 数据库未打开，查询用户失败";
        return "";
    }

    // 2. 执行查询
    QSqlQuery query(db);
    query.prepare("SELECT name FROM user WHERE id = :id");
    query.bindValue(":id", id);
    if (!query.exec()) {
        qDebug() << "[DataBaseManger] 查询用户失败：" << query.lastError().text();
        return "";
    }

    // 3. 获取结果
    if (query.next()) {
        QString name = query.value(0).toString();
        qDebug() << "[DataBaseManger] 查询用户成功，ID：" << id << " 姓名：" << name;
        return name;
    } else {
        qDebug() << "[DataBaseManger] 未找到ID为" << id << "的用户";
        return "";
    }
}
