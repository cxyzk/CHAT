#include "dao/unreadmsgdao.hpp"
#include "connectionpool.hpp"
using namespace std;

bool UnreadMsgDao::insertOrUpdate(int userid, int sessionid, const string &sessiontype)
{
    auto conn = ConnectionPool::getConnectionPool().getConnection();
    if (!conn) return false;

    // sessiontype 目前由调用方硬编码("single"/"group"), 仍按外部输入处理: 参数化语句自动转义
    string sql = "insert into unread_message(userid, sessionid, sessiontype, unreadcount) "
                 "values(?, ?, ?, 1) "
                 "on duplicate key update unreadcount = unreadcount + 1";
    return conn->updateStmt(sql, {to_string(userid), to_string(sessionid), sessiontype});
}

int UnreadMsgDao::queryCount(int userid, int sessionid, const string &sessiontype)
{
    auto conn = ConnectionPool::getConnectionPool().getConnection();
    if (!conn) return 0;

    string sql = "select unreadcount from unread_message "
                 "where userid=? and sessionid=? and sessiontype=?";
    MYSQL_RES *res = conn->queryStmt(sql, {to_string(userid), to_string(sessionid), sessiontype});
    if (!res) return 0;

    MYSQL_ROW row = mysql_fetch_row(res);
    int count = row ? stoi(row[0]) : 0;
    mysql_free_result(res);
    return count;
}

vector<pair<int, int>> UnreadMsgDao::queryAll(int userid)
{
    vector<pair<int, int>> result;
    auto conn = ConnectionPool::getConnectionPool().getConnection();
    if (!conn) return result;

    string sql = "select sessionid, unreadcount from unread_message where userid=" + to_string(userid);

    MYSQL_RES *res = conn->query(sql);
    if (!res) return result;

    MYSQL_ROW row;
    while ((row = mysql_fetch_row(res)) != nullptr)
    {
        result.emplace_back(stoi(row[0]), stoi(row[1]));
    }
    mysql_free_result(res);
    return result;
}

bool UnreadMsgDao::clear(int userid, int sessionid, const string &sessiontype)
{
    auto conn = ConnectionPool::getConnectionPool().getConnection();
    if (!conn) return false;

    string sql = "delete from unread_message "
                 "where userid=? and sessionid=? and sessiontype=?";
    return conn->updateStmt(sql, {to_string(userid), to_string(sessionid), sessiontype});
}
