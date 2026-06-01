#ifndef DB_H
#define DB_H

#include <mysql/mysql.h>
#include <string>
#include <ctime>
#include <vector>

// 数据库操作类
class MySQL
{
public:
    // 初始化数据库连接
    MySQL();
    // 释放数据库连接资源
    ~MySQL();
    // 连接数据库
    bool connect(std::string ip,
                unsigned short port,
                std::string username,
                std::string password,
                std::string dbname);
    // 更新操作
    bool update(std::string sql);
    // 预处理更新语句（防 SQL 注入，? 占位符 + bind values）
    bool updateStmt(const std::string &sql, const std::vector<std::string> &params);
    // 查询操作
    MYSQL_RES *query(std::string sql);
    // 获取连接
    MYSQL* getConnection();
    //刷新连接的起始存活时间
    void refreshAliveTime(){ alivetime_ = clock(); }
    //返回存活时间
    clock_t getAliveeTime()const { return clock() - alivetime_; }
private:
    MYSQL *_conn;
    clock_t alivetime_;//进入空闲状态后的起始存活时间
};

#endif