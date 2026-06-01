#ifndef OFFLINEMSGDAO_HPP
#define OFFLINEMSGDAO_HPP

#include <string>
#include <vector>

class OfflineMsgDao
{
public:
    void insert(int userid, int fromid, const std::string &msg);
    void remove(int userid);
    std::vector<std::string> query(int userid);
};

#endif
