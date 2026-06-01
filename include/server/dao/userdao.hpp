#ifndef USERDAO_HPP
#define USERDAO_HPP

#include "model/user.hpp"
#include <optional>

class UserDao
{
public:
    bool insert(User &user);
    std::optional<User> query(int id);
    bool updateState(const User &user);
    bool resetState();
};

#endif
