#include "dao/friendrequestdao.hpp"
#include "connectionpool.hpp"
#include <cstring>
using namespace std;

bool FriendRequestDao::insert(int fromid, int toid, const string &message)
{
    auto conn = ConnectionPool::getConnectionPool()->getConnection();
    if (!conn) return false;

    MYSQL *mysql = conn->getConnection();
    char safeMsg[256] = {0};
    mysql_real_escape_string(mysql, safeMsg, message.c_str(), message.size());

    char sql[512] = {0};
    snprintf(sql, sizeof(sql),
        "insert into friend_request(fromid, toid, message) values(%d,%d,'%s')",
        fromid, toid, safeMsg);

    return conn->update(sql);
}

vector<json> FriendRequestDao::queryPending(int userid)
{
    vector<json> result;
    auto conn = ConnectionPool::getConnectionPool()->getConnection();
    if (!conn) return result;

    char sql[512] = {0};
    snprintf(sql, sizeof(sql),
        "select fr.id, fr.fromid, u.name, fr.message, fr.createtime "
        "from friend_request fr inner join user u on fr.fromid = u.id "
        "where fr.toid=%d and fr.status='pending' order by fr.createtime desc",
        userid);

    MYSQL_RES *res = conn->query(sql);
    if (!res) return result;

    MYSQL_ROW row;
    while ((row = mysql_fetch_row(res)) != nullptr)
    {
        json js;
        js["requestid"] = atoi(row[0]);
        js["fromid"] = atoi(row[1]);
        js["fromname"] = row[2] ? row[2] : "";
        js["message"] = row[3] ? row[3] : "";
        js["createtime"] = row[4] ? row[4] : "";
        result.push_back(js);
    }
    mysql_free_result(res);
    return result;
}

bool FriendRequestDao::updateStatus(int requestid, const string &status)
{
    auto conn = ConnectionPool::getConnectionPool()->getConnection();
    if (!conn) return false;

    MYSQL *mysql = conn->getConnection();
    char safeStatus[16] = {0};
    mysql_real_escape_string(mysql, safeStatus, status.c_str(), status.size());

    char sql[256] = {0};
    snprintf(sql, sizeof(sql),
        "update friend_request set status='%s' where id=%d",
        safeStatus, requestid);

    return conn->update(sql);
}

int FriendRequestDao::queryPendingCount(int userid)
{
    auto conn = ConnectionPool::getConnectionPool()->getConnection();
    if (!conn) return 0;

    char sql[256] = {0};
    snprintf(sql, sizeof(sql),
        "select count(*) from friend_request where toid=%d and status='pending'",
        userid);

    MYSQL_RES *res = conn->query(sql);
    if (!res) return 0;

    MYSQL_ROW row = mysql_fetch_row(res);
    int count = row ? atoi(row[0]) : 0;
    mysql_free_result(res);
    return count;
}
