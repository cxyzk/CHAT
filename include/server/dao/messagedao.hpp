#ifndef MESSAGEDAO_HPP
#define MESSAGEDAO_HPP

#include <string>
#include <vector>
#include "json.hpp"

class MessageDao
{
public:
    // 存储一条聊天消息
    bool insert(int fromid, int toid, const std::string &msgtype, const std::string &msg);
    // 查询单聊历史 (userid 和 peerid 之间的消息)
    std::vector<nlohmann::json> queryHistory(int userid, int peerid, int limit = 50);
    // 查询群聊历史
    std::vector<nlohmann::json> queryGroupHistory(int groupid, int limit = 50);
};

#endif
