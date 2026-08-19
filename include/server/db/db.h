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
    bool connect(const std::string &ip,
                unsigned short port,
                const std::string &username,
                const std::string &password,
                const std::string &dbname);
    // 更新操作
    bool update(const std::string &sql);
    // 预处理更新语句（防 SQL 注入，? 占位符 + bind values）
    bool updateStmt(const std::string &sql, const std::vector<std::string> &params);
    // 预处理查询语句（防 SQL 注入，? 占位符 + bind values）
    MYSQL_RES *queryStmt(const std::string &sql, const std::vector<std::string> &params);
    // 查询操作
    MYSQL_RES *query(const std::string &sql);
    // 获取连接
    MYSQL* getConnection();
    // 动态缓冲转义: 返回转义后的字符串, 杜绝固定 char[] 缓冲被 2n+1 膨胀撑爆
    std::string escape(const std::string &s);
    //刷新连接的起始存活时间
    void refreshAliveTime(){ alivetime_ = clock(); }
    //返回存活时间
    clock_t getAliveeTime()const { return clock() - alivetime_; }
private:
    // 用 ? 占位符替换参数(自动转义+包单引号), 拼出完整 SQL; 占位符数量不匹配时返回 false
    bool buildStmtSql(const std::string &sql, const std::vector<std::string> &params, std::string &out);
    MYSQL *_conn;
    clock_t alivetime_;//进入空闲状态后的起始存活时间
};

#endif