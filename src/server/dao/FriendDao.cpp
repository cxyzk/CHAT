#include "dao/frienddao.hpp"
#include "connectionpool.hpp"
using namespace std;

void FriendDao::insert(int userid, int friendid)
{
    string sql = "insert into friend(userid, friendid) values("
               + to_string(userid) + "," + to_string(friendid) + ")";

    auto conn = ConnectionPool::getConnectionPool().getConnection();
    if (conn)
    {
        conn->update(sql);
    }
}

vector<User> FriendDao::query(int userid)
{
    //查询所有的好友
    string sql = "select a.id, a.name, a.state from user a "
                 "inner join friend b on b.friendid = a.id "
                 "where b.userid=" + to_string(userid);

    vector<User> vec;
    auto conn = ConnectionPool::getConnectionPool().getConnection();
    if (!conn) return vec;

    MYSQL_RES *res = conn->query(sql);
    if (!res) return vec;

    MYSQL_ROW row;
    while ((row = mysql_fetch_row(res)) != nullptr)
    {
        User user;
        user.setId(stoi(row[0]));
        user.setName(row[1]);
        user.setState(row[2]);
        vec.push_back(std::move(user));
    }
    mysql_free_result(res);
    return vec;
}
