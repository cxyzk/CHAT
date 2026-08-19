#include "dao/userdao.hpp"
#include "connectionpool.hpp"
#include "password.h"
using namespace std;

bool UserDao::insert(User &user)
{
    user.setPassword(hashPassword(user.getPassword()));

    auto conn = ConnectionPool::getConnectionPool().getConnection();
    if (!conn) return false;

    MYSQL *mysql = conn->getConnection();   // 用于 mysql_insert_id
    // 参数化语句: 字符串参数走 updateStmt 自动转义, 防注入且无缓冲溢出
    string sql = "insert into user(name, password, state) values(?, ?, ?)";

    if (conn->updateStmt(sql, {user.getName(), user.getPassword(), user.getState()}))
    {
        user.setId(mysql_insert_id(mysql));
        return true;
    }
    return false;
}

std::optional<User> UserDao::query(int id)
{
    string sql = "select id, name, password, state from user where id=" + to_string(id);

    auto conn = ConnectionPool::getConnectionPool().getConnection();
    if (!conn) return std::nullopt;

    MYSQL_RES *res = conn->query(sql);
    if (!res) return std::nullopt;

    MYSQL_ROW row = mysql_fetch_row(res);
    if (!row) { mysql_free_result(res); return std::nullopt; }

    User user;
    user.setId(stoi(row[0]));
    user.setName(row[1]);
    user.setPassword(row[2]);
    user.setState(row[3]);
    mysql_free_result(res);
    return user;
}

bool UserDao::updateState(const User &user)
{
    auto conn = ConnectionPool::getConnectionPool().getConnection();
    if (!conn) return false;

    string sql = "update user set state=? where id=?";
    return conn->updateStmt(sql, {user.getState(), to_string(user.getId())});
}

bool UserDao::resetState()
{
    string sql = "update user set state='offline' where state='online'";

    auto conn = ConnectionPool::getConnectionPool().getConnection();
    if (conn && conn->update(sql))
    {
        return true;
    }
    return false;
}
