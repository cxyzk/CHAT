#include "db.h"
#include <muduo/base/Logging.h>
#include <string>
#include <vector>
#include <algorithm>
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
bool MySQL::connect(const string &ip,
                    unsigned short port,
                    const string &username,
                    const string &password,
                    const string &dbname
                    )
{
    MYSQL *p = mysql_real_connect(_conn, ip.c_str(), username.c_str(),
                                  password.c_str(), dbname.c_str(), port, nullptr, 0);
    if (p != nullptr)
    {
        // C和C++代码默认的编码字符是ASCII，如果不设置，从MySQL上拉下来的中文显示？
        // 用 mysql_set_character_set 更新客户端 charset 结构, 保证 mysql_real_escape_string 转义与字符集一致
        if (mysql_set_character_set(_conn, "utf8mb4"))
        {
            LOG_ERROR << "set character set utf8mb4 failed: " << mysql_error(_conn);
        }
        LOG_INFO << "connect mysql success!";
    }
    else
    {
        LOG_ERROR << "connect mysql fail: " << mysql_error(_conn);
    }

    return p;
}

// 更新操作
bool MySQL::update(const string &sql)
{

    //mysql_query函数执行sql语句
    if (mysql_query(_conn, sql.c_str()))
    {
        // 不打印完整 SQL: 其中可能内嵌用户消息/密码哈希等敏感数据
        LOG_ERROR << __FILE__ << ":" << __LINE__ << " sql update failed: " << mysql_error(_conn);
        return false;
    }

    return true;
}

// 查询操作
MYSQL_RES *MySQL::query(const string &sql)
{
    if (mysql_query(_conn, sql.c_str()))
    {
        LOG_ERROR << __FILE__ << ":" << __LINE__ << " sql query failed: " << mysql_error(_conn);
        return nullptr;
    }
    
    return mysql_store_result(_conn);
}

// 获取连接
MYSQL* MySQL::getConnection()
{
    return _conn;
}

// 动态缓冲转义: mysql_real_escape_string 输出最多 2*n+1 字节, 按需分配, 杜绝固定 char[] 溢出
string MySQL::escape(const string &s)
{
    if (!_conn) return "";
    string out(2 * s.size() + 1, '\0');
    size_t len = mysql_real_escape_string(_conn, &out[0], s.data(), s.size());
    out.resize(len);
    return out;
}

// 用 ? 占位符替换参数: 自动转义 + 包单引号; 占位符数量与参数必须严格一致
bool MySQL::buildStmtSql(const string &sql, const vector<string> &params, string &out)
{
    size_t questionCount = std::count(sql.begin(), sql.end(), '?');
    if (questionCount != params.size())
    {
        LOG_ERROR << "buildStmtSql: placeholder count " << questionCount
                  << " != params count " << params.size() << ", sql: " << sql;
        return false;
    }

    string query;
    query.reserve(sql.size() + params.size() * 16);
    size_t pi = 0;
    for (size_t i = 0; i < sql.size(); i++)
    {
        if (sql[i] == '?')
        {
            query += '\'';
            query += escape(params[pi++]);
            query += '\'';
        }
        else
        {
            query += sql[i];
        }
    }
    out = std::move(query);
    return true;
}

// 防 SQL 注入更新: 用动态转义替换 ? 占位符
bool MySQL::updateStmt(const string &sql, const vector<string> &params)
{
    string query;
    if (!buildStmtSql(sql, params, query)) return false;
    return update(query);
}

// 防 SQL 注入查询: 用动态转义替换 ? 占位符
MYSQL_RES *MySQL::queryStmt(const string &sql, const vector<string> &params)
{
    string query;
    if (!buildStmtSql(sql, params, query)) return nullptr;
    return this->query(query);
}