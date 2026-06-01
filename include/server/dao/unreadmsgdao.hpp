#ifndef UNREADMSGDAO_HPP
#define UNREADMSGDAO_HPP

#include <string>
#include <vector>
#include <utility>

class UnreadMsgDao
{
public:
    // 插入或累加未读计数
    bool insertOrUpdate(int userid, int sessionid, const std::string &sessiontype);
    // 查询某个会话的未读数
    int queryCount(int userid, int sessionid, const std::string &sessiontype);
    // 查询用户所有未读 (返回 sessionid, count 列表)
    std::vector<std::pair<int, int>> queryAll(int userid);
    // 清除某个会话的未读
    bool clear(int userid, int sessionid, const std::string &sessiontype);
};

#endif
