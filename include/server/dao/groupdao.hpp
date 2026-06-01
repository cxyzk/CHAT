#ifndef GROUPDAO_HPP
#define GROUPDAO_HPP

#include "model/group.hpp"

class GroupDao
{
public:
    bool createGroup(Group &group, int creatorid);
    void addGroup(int userid, int groupid, const std::string &role);
    std::vector<Group> queryGroups(int userid);
    std::vector<int> queryGroupUsers(int userid, int groupid);
};

#endif
