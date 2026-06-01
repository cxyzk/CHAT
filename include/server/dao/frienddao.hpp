#ifndef FRIENDDAO_HPP
#define FRIENDDAO_HPP

#include "model/user.hpp"
#include <vector>

class FriendDao
{
public:
    void insert(int userid, int friendid);
    std::vector<User> query(int userid);
};

#endif
