#include "dao/messagedao.hpp"
#include "connectionpool.hpp"
using namespace std;

bool MessageDao::insert(int fromid, int toid, const string &msgtype, const string &msg)
{
    auto conn = ConnectionPool::getConnectionPool().getConnection();
    if (!conn) return false;

    // 参数化语句: 聊天消息 msg 等字符串参数走 updateStmt 自动转义
    string sql = "insert into message(fromid, toid, msgtype, msg) values(?, ?, ?, ?)";
    return conn->updateStmt(sql, {to_string(fromid), to_string(toid), msgtype, msg});
}

vector<json> MessageDao::queryHistory(int userid, int peerid, int limit)
{
    vector<json> result;
    auto conn = ConnectionPool::getConnectionPool().getConnection();
    if (!conn) return result;

    string sql = "select fromid, toid, msg, sendtime from message "
                 "where msgtype='single' and "
                 "((fromid=" + to_string(userid) + " and toid=" + to_string(peerid) + ") "
                 "or (fromid=" + to_string(peerid) + " and toid=" + to_string(userid) + ")) "
                 "order by sendtime desc limit " + to_string(limit);

    MYSQL_RES *res = conn->query(sql);
    if (!res) return result;

    vector<json> rows;
    MYSQL_ROW row;
    while ((row = mysql_fetch_row(res)) != nullptr)
    {
        json js;
        js["fromid"] = stoi(row[0]);
        js["toid"] = stoi(row[1]);
        js["msg"] = row[2] ? row[2] : "";
        js["sendtime"] = row[3] ? row[3] : "";
        rows.push_back(std::move(js));
    }
    mysql_free_result(res);

    // 反转为时间正序
    result.assign(rows.rbegin(), rows.rend());
    return result;
}

vector<json> MessageDao::queryGroupHistory(int groupid, int limit)
{
    vector<json> result;
    auto conn = ConnectionPool::getConnectionPool().getConnection();
    if (!conn) return result;

    string sql = "select fromid, toid, msg, sendtime from message "
                 "where msgtype='group' and toid=" + to_string(groupid) +
                 " order by sendtime desc limit " + to_string(limit);

    MYSQL_RES *res = conn->query(sql);
    if (!res) return result;

    vector<json> rows;
    MYSQL_ROW row;
    while ((row = mysql_fetch_row(res)) != nullptr)
    {
        json js;
        js["fromid"] = stoi(row[0]);
        js["groupid"] = stoi(row[1]);
        js["msg"] = row[2] ? row[2] : "";
        js["sendtime"] = row[3] ? row[3] : "";
        rows.push_back(std::move(js));
    }
    mysql_free_result(res);

    result.assign(rows.rbegin(), rows.rend());
    return result;
}
