#ifndef GROUPUSER_HPP
#define GROUPUSER_HPP
#include "user.hpp"
// 群组用户，多了一个role角色信息，从User类直接继承，复用User的其它信息
class GroupUser:public User
{
    public:
    void setRole(std::string role) { this->role = std::move(role); }
    std::string getRole() { return this->role; }

private:
    std::string role;


};

#endif