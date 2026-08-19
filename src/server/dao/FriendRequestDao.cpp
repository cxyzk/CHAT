#include "dao/friendrequestdao.hpp"
#include "connectionpool.hpp"
using namespace std;

bool FriendRequestDao::insert(int fromid, int toid, const string &message)
{
    auto conn = ConnectionPool::getConnectionPool().getConnection();
    if (!conn) return false;

    // 参数化语句: 留言 message 走 updateStmt 自动转义
    string sql = "insert into friend_request(fromid, toid, message) values(?, ?, ?)";
    return conn->updateStmt(sql, {to_string(fromid), to_string(toid), message});
}

vector<json> FriendRequestDao::queryPending(int userid)
{
    vector<json> result;
    auto conn = ConnectionPool::getConnectionPool().getConnection();
    if (!conn) return result;

    //这里内连接其实就是为了查询这个fromid的name
    string sql = "select fr.id, fr.fromid, u.name, fr.message, fr.createtime "
                 "from friend_request fr inner join user u on fr.fromid = u.id "
                 "where fr.toid=" + to_string(userid) +
                 " and fr.status='pending' order by fr.createtime desc";

    MYSQL_RES *res = conn->query(sql);
    if (!res) return result;

    MYSQL_ROW row;
    while ((row = mysql_fetch_row(res)) != nullptr)
    {
        json js;
        js["requestid"] = stoi(row[0]);
        js["fromid"] = stoi(row[1]);
        js["fromname"] = row[2] ? row[2] : "";
        js["message"] = row[3] ? row[3] : "";
        js["createtime"] = row[4] ? row[4] : "";
        result.push_back(std::move(js));
    }
    mysql_free_result(res);
    return result;
}

bool FriendRequestDao::updateStatus(int requestid, const string &status)
{
    auto conn = ConnectionPool::getConnectionPool().getConnection();
    if (!conn) return false;

    string sql = "update friend_request set status=? where id=?";
    return conn->updateStmt(sql, {status, to_string(requestid)});
}

int FriendRequestDao::queryPendingCount(int userid)
{
    auto conn = ConnectionPool::getConnectionPool().getConnection();
    if (!conn) return 0;

    string sql = "select count(*) from friend_request where toid=" + to_string(userid) + " and status='pending'";

    MYSQL_RES *res = conn->query(sql);
    if (!res) return 0;

    MYSQL_ROW row = mysql_fetch_row(res);
    int count = row ? stoi(row[0]) : 0;
    mysql_free_result(res);
    return count;
}
