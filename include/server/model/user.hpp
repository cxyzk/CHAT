#ifndef USER_HPP
#define USER_HPP
#include <string>

class User
{

public:
    User(int id = -1, std::string name = "", std::string password = "", std::string state = "offline")
        : id(id), name(name), password(password), state(state)
    {
    }

public:
    void setId(int id) { this->id = id; }
    // setter 按值传参 + move: 右值零拷贝, 左值一次拷贝; 避免 const& 在右值场景多拷一次
    void setName(std::string name) { this->name = std::move(name); }
    void setPassword(std::string password) { this->password = std::move(password); }
    void setState(std::string state) { this->state = std::move(state); }


    int getId() const { return id; }
    std::string getName() const { return name; }

    std::string getPassword() const { return password; }

    std::string getState() const { return state; }

protected:
    int id;          // 用户ID
    std::string name;     // 用户名
    std::string password; // 密码
    std::string state;    // 用户状态 online offline
};

#endif