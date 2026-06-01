#ifndef FRIENDREQUESTDAO_HPP
#define FRIENDREQUESTDAO_HPP

#include <string>
#include <vector>
#include "json.hpp"

class FriendRequestDao
{
public:
    // 发送好友申请
    bool insert(int fromid, int toid, const std::string &message);
    // 查询某用户待处理的好友申请
    std::vector<nlohmann::json> queryPending(int userid);
    // 更新申请状态 (accepted/rejected)
    bool updateStatus(int requestid, const std::string &status);
    // 查询某用户的待处理申请数量
    int queryPendingCount(int userid);
};

#endif
