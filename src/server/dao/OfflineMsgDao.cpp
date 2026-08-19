#include "dao/offlinemsgdao.hpp"
#include "connectionpool.hpp"
using namespace std;

void OfflineMsgDao::insert(int userid, int fromid, const string &msg)
{
    string sql = "insert into offline_message(userid, fromid, message) values(?, ?, ?)";

    auto conn = ConnectionPool::getConnectionPool().getConnection();
    if (conn)
    {
        conn->updateStmt(sql, {to_string(userid), to_string(fromid), msg});
    }
}

void OfflineMsgDao::remove(int userid)
{
    string sql = "delete from offline_message where userid=" + to_string(userid);

    auto conn = ConnectionPool::getConnectionPool().getConnection();
    if (conn)
    {
        conn->update(sql);
    }
}

vector<string> OfflineMsgDao::query(int userid)
{
    string sql = "select message from offline_message where userid=" + to_string(userid);

    vector<string> vec;
    auto conn = ConnectionPool::getConnectionPool().getConnection();
    if (!conn) return vec;

    MYSQL_RES *res = conn->query(sql);
    if (!res) return vec;

    MYSQL_ROW row;
    while ((row = mysql_fetch_row(res)) != nullptr)
    {
        vec.emplace_back(row[0]);
    }
    mysql_free_result(res);
    return vec;
}
