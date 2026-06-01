#include "dao/messagedao.hpp"
#include "connectionpool.hpp"
#include <cstring>
using namespace std;

bool MessageDao::insert(int fromid, int toid, const string &msgtype, const string &msg)
{
    auto conn = ConnectionPool::getConnectionPool()->getConnection();
    if (!conn) return false;

    MYSQL *mysql = conn->getConnection();
    char safeMsgtype[16] = {0}, safeMsg[4096] = {0};
    mysql_real_escape_string(mysql, safeMsgtype, msgtype.c_str(), msgtype.size());
    mysql_real_escape_string(mysql, safeMsg, msg.c_str(), msg.size());

    char sql[4608] = {0};
    snprintf(sql, sizeof(sql),
        "insert into message(fromid, toid, msgtype, msg) values(%d,%d,'%s','%s')",
        fromid, toid, safeMsgtype, safeMsg);

    return conn->update(sql);
}

vector<json> MessageDao::queryHistory(int userid, int peerid, int limit)
{
    vector<json> result;
    auto conn = ConnectionPool::getConnectionPool()->getConnection();
    if (!conn) return result;

    char sql[512] = {0};
    snprintf(sql, sizeof(sql),
        "select fromid, toid, msg, sendtime from message "
        "where msgtype='single' and "
        "((fromid=%d and toid=%d) or (fromid=%d and toid=%d)) "
        "order by sendtime desc limit %d",
        userid, peerid, peerid, userid, limit);

    MYSQL_RES *res = conn->query(sql);
    if (!res) return result;

    vector<json> rows;
    MYSQL_ROW row;
    while ((row = mysql_fetch_row(res)) != nullptr)
    {
        json js;
        js["fromid"] = atoi(row[0]);
        js["toid"] = atoi(row[1]);
        js["msg"] = row[2] ? row[2] : "";
        js["sendtime"] = row[3] ? row[3] : "";
        rows.push_back(js);
    }
    mysql_free_result(res);

    // 反转为时间正序
    result.assign(rows.rbegin(), rows.rend());
    return result;
}

vector<json> MessageDao::queryGroupHistory(int groupid, int limit)
{
    vector<json> result;
    auto conn = ConnectionPool::getConnectionPool()->getConnection();
    if (!conn) return result;

    char sql[512] = {0};
    snprintf(sql, sizeof(sql),
        "select fromid, toid, msg, sendtime from message "
        "where msgtype='group' and toid=%d "
        "order by sendtime desc limit %d",
        groupid, limit);

    MYSQL_RES *res = conn->query(sql);
    if (!res) return result;

    vector<json> rows;
    MYSQL_ROW row;
    while ((row = mysql_fetch_row(res)) != nullptr)
    {
        json js;
        js["fromid"] = atoi(row[0]);
        js["groupid"] = atoi(row[1]);
        js["msg"] = row[2] ? row[2] : "";
        js["sendtime"] = row[3] ? row[3] : "";
        rows.push_back(js);
    }
    mysql_free_result(res);

    result.assign(rows.rbegin(), rows.rend());
    return result;
}
