#include "dao/userdao.hpp"
#include "connectionpool.hpp"
#include "password.h"
#include <cstring>
using namespace std;

bool UserDao::insert(User &user)
{
    user.setPassword(hashPassword(user.getPassword()));

    auto conn = ConnectionPool::getConnectionPool()->getConnection();
    if (!conn) return false;

    MYSQL *mysql = conn->getConnection();
    char name[128] = {0}, password[512] = {0}, state[16] = {0};
    mysql_real_escape_string(mysql, name, user.getName().c_str(), user.getName().size());
    mysql_real_escape_string(mysql, password, user.getPassword().c_str(), user.getPassword().size());
    mysql_real_escape_string(mysql, state, user.getState().c_str(), user.getState().size());

    char sql[1024] = {0};
    snprintf(sql, sizeof(sql),
        "insert into user(name, password, state) values('%s', '%s', '%s')",
        name, password, state);

    if (conn->update(sql))
    {
        user.setId(mysql_insert_id(mysql));
        return true;
    }
    return false;
}

std::optional<User> UserDao::query(int id)
{
    char sql[1024] = {0};
    snprintf(sql, sizeof(sql), "select id, name, password, state from user where id=%d", id);

    auto conn = ConnectionPool::getConnectionPool()->getConnection();
    if (!conn) return std::nullopt;

    MYSQL_RES *res = conn->query(sql);
    if (!res) return std::nullopt;

    MYSQL_ROW row = mysql_fetch_row(res);
    if (!row) { mysql_free_result(res); return std::nullopt; }

    User user;
    user.setId(atoi(row[0]));
    user.setName(row[1]);
    user.setPassword(row[2]);
    user.setState(row[3]);
    mysql_free_result(res);
    return user;
}

bool UserDao::updateState(const User &user)
{
    auto conn = ConnectionPool::getConnectionPool()->getConnection();
    if (!conn) return false;

    MYSQL *mysql = conn->getConnection();
    char state[16] = {0};
    mysql_real_escape_string(mysql, state, user.getState().c_str(), user.getState().size());

    char sql[256] = {0};
    snprintf(sql, sizeof(sql), "update user set state='%s' where id=%d", state, user.getId());

    return conn->update(sql);
}

bool UserDao::resetState()
{
    string sql = "update user set state='offline' where state='online'";

    auto conn = ConnectionPool::getConnectionPool()->getConnection();
    if (conn && conn->update(sql))
    {
        return true;
    }
    return false;
}
