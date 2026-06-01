#include "dao/groupdao.hpp"
#include "connectionpool.hpp"
#include <cstring>
using namespace std;

bool GroupDao::createGroup(Group &group, int creatorid)
{
    string sql = "insert into group_info(groupname, groupdesc, creatorid) values(?, ?, ?)";

    auto conn = ConnectionPool::getConnectionPool()->getConnection();
    if (conn && conn->updateStmt(sql, {group.getName(), group.getDesc(), to_string(creatorid)}))
    {
        group.setId(mysql_insert_id(conn->getConnection()));
        return true;
    }
    return false;
}

void GroupDao::addGroup(int userid, int groupid, const string &role)
{
    auto conn = ConnectionPool::getConnectionPool()->getConnection();
    if (!conn) return;

    MYSQL *mysql = conn->getConnection();
    char safeRole[64] = {0};
    mysql_real_escape_string(mysql, safeRole, role.c_str(), role.size());

    char sql[256] = {0};
    snprintf(sql, sizeof(sql),
        "insert into group_user(groupid, userid, grouprole) values(%d,%d,'%s')",
        groupid, userid, safeRole);

    conn->update(sql);
}

vector<Group> GroupDao::queryGroups(int userid)
{
    string sql = "select a.id, a.groupname, a.groupdesc from group_info a "
                 "inner join group_user b on a.id = b.groupid "
                 "where b.userid=" + to_string(userid);

    vector<Group> groupVec;
    auto conn = ConnectionPool::getConnectionPool()->getConnection();
    if (!conn) return groupVec;

    MYSQL_RES *res = conn->query(sql);
    if (res)
    {
        MYSQL_ROW row;
        while ((row = mysql_fetch_row(res)) != nullptr)
        {
            Group group;
            group.setId(atoi(row[0]));
            group.setName(row[1]);
            group.setDesc(row[2]);
            groupVec.push_back(group);
        }
        mysql_free_result(res);
    }

    for (Group &group : groupVec)
    {
        string memberSql = "select a.id, a.name, a.state, b.grouprole from user a "
                           "inner join group_user b on b.userid = a.id "
                           "where b.groupid=" + to_string(group.getId());

        MYSQL_RES *memberRes = conn->query(memberSql);
        if (memberRes)
        {
            MYSQL_ROW row;
            while ((row = mysql_fetch_row(memberRes)) != nullptr)
            {
                GroupUser user;
                user.setId(atoi(row[0]));
                user.setName(row[1]);
                user.setState(row[2]);
                user.setRole(row[3]);
                group.getUsers().push_back(user);
            }
            mysql_free_result(memberRes);
        }
    }
    return groupVec;
}

vector<int> GroupDao::queryGroupUsers(int userid, int groupid)
{
    string sql = "select userid from group_user where groupid="
               + to_string(groupid) + " and userid!=" + to_string(userid);

    vector<int> idVec;
    auto conn = ConnectionPool::getConnectionPool()->getConnection();
    if (!conn) return idVec;

    MYSQL_RES *res = conn->query(sql);
    if (!res) return idVec;

    MYSQL_ROW row;
    while ((row = mysql_fetch_row(res)) != nullptr)
    {
        idVec.push_back(atoi(row[0]));
    }
    mysql_free_result(res);
    return idVec;
}
