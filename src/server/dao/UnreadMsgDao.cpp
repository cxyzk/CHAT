#include "dao/unreadmsgdao.hpp"
#include "connectionpool.hpp"
using namespace std;

bool UnreadMsgDao::insertOrUpdate(int userid, int sessionid, const string &sessiontype)
{
    auto conn = ConnectionPool::getConnectionPool()->getConnection();
    if (!conn) return false;

    char sql[512] = {0};
    snprintf(sql, sizeof(sql),
        "insert into unread_message(userid, sessionid, sessiontype, unreadcount) "
        "values(%d,%d,'%s',1) "
        "on duplicate key update unreadcount = unreadcount + 1",
        userid, sessionid, sessiontype.c_str());

    return conn->update(sql);
}

int UnreadMsgDao::queryCount(int userid, int sessionid, const string &sessiontype)
{
    auto conn = ConnectionPool::getConnectionPool()->getConnection();
    if (!conn) return 0;

    char sql[256] = {0};
    snprintf(sql, sizeof(sql),
        "select unreadcount from unread_message "
        "where userid=%d and sessionid=%d and sessiontype='%s'",
        userid, sessionid, sessiontype.c_str());

    MYSQL_RES *res = conn->query(sql);
    if (!res) return 0;

    MYSQL_ROW row = mysql_fetch_row(res);
    int count = row ? atoi(row[0]) : 0;
    mysql_free_result(res);
    return count;
}

vector<pair<int, int>> UnreadMsgDao::queryAll(int userid)
{
    vector<pair<int, int>> result;
    auto conn = ConnectionPool::getConnectionPool()->getConnection();
    if (!conn) return result;

    char sql[256] = {0};
    snprintf(sql, sizeof(sql),
        "select sessionid, unreadcount from unread_message where userid=%d",
        userid);

    MYSQL_RES *res = conn->query(sql);
    if (!res) return result;

    MYSQL_ROW row;
    while ((row = mysql_fetch_row(res)) != nullptr)
    {
        result.emplace_back(atoi(row[0]), atoi(row[1]));
    }
    mysql_free_result(res);
    return result;
}

bool UnreadMsgDao::clear(int userid, int sessionid, const string &sessiontype)
{
    auto conn = ConnectionPool::getConnectionPool()->getConnection();
    if (!conn) return false;

    char sql[256] = {0};
    snprintf(sql, sizeof(sql),
        "delete from unread_message "
        "where userid=%d and sessionid=%d and sessiontype='%s'",
        userid, sessionid, sessiontype.c_str());

    return conn->update(sql);
}
