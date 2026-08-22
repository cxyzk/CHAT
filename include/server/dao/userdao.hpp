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
    // 原子抢登录权: 仅当 state 仍为 offline 时置为 online (防双登录竞态)
    bool tryLoginOnline(int id);
    bool resetState();
};

#endif
