#include "db.h"
#include <muduo/base/Logging.h>
#include <string>
#include <vector>
#include <cstring>
using namespace std;

// 初始化数据库连接
MySQL::MySQL()
{
    _conn = mysql_init(nullptr);
}

// 释放数据库连接资源
MySQL::~MySQL()
{
    if (_conn != nullptr)
        mysql_close(_conn);
}

// 连接数据库
bool MySQL::connect(string ip,
                    unsigned short port,
                    string username,
                    string password,
                    string dbname
                    )
{
    MYSQL *p = mysql_real_connect(_conn, ip.c_str(), username.c_str(),
                                  password.c_str(), dbname.c_str(), port, nullptr, 0);
    if (p != nullptr)
    {
        // C和C++代码默认的编码字符是ASCII，如果不设置，从MySQL上拉下来的中文显示？
        mysql_query(_conn, "set names utf8mb4");
        LOG_INFO << "connect mysql success!";
    }
    else
    {
        LOG_INFO << "connect mysql fail!";
    }

    return p;
}

// 更新操作
bool MySQL::update(string sql)
{

    //mysql_query函数执行sql语句
    if (mysql_query(_conn, sql.c_str()))
    {
        LOG_INFO << __FILE__ << ":" << __LINE__ << ":"
                 << sql << "更新失败!";
        return false;
    }

    return true;
}

// 查询操作
MYSQL_RES *MySQL::query(string sql)
{
    if (mysql_query(_conn, sql.c_str()))
    {
        LOG_INFO << __FILE__ << ":" << __LINE__ << ":"
                 << sql << "查询失败!";
        return nullptr;
    }
    
    return mysql_store_result(_conn);
}

// 获取连接
MYSQL* MySQL::getConnection()
{
    return _conn;
}

// 防 SQL 注入更新: 用 mysql_real_escape_string 替换 ? 占位符
bool MySQL::updateStmt(const string &sql, const vector<string> &params)
{
    string query;
    size_t pi = 0;
    for (size_t i = 0; i < sql.size(); i++)
    {
        if (sql[i] == '?' && pi < params.size())
        {
            char buf[1024];
            // 每个参数最大 512 字节, 转义后最多 1024
            const string &p = params[pi++];
            mysql_real_escape_string(_conn, buf, p.data(), p.size());
            query += '\'';
            query += buf;
            query += '\'';
        }
        else
        {
            query += sql[i];
        }
    }
    return update(query);
}