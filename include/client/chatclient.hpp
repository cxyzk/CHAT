#ifndef CHATCLIENT_HPP
#define CHATCLIENT_HPP

#include <muduo/net/TcpClient.h>
#include <muduo/net/EventLoop.h>
#include <muduo/net/InetAddress.h>
#include <iostream>
#include <string>
#include <functional>
#include <mutex>
#include <condition_variable>
#include <json.hpp>
#include "public.hpp"

using namespace muduo;
using namespace muduo::net;
using json = nlohmann::json;

class ChatClient
{
public:
    ChatClient(EventLoop *loop, const InetAddress &serverAddr, const std::string &nameArg);
    ~ChatClient();

    void connect();

    // 阻塞式登录/注册（会等待服务器响应）
    int login(int id, const std::string &password);
    int reg(const std::string &name, const std::string &password);

    // 非阻塞发送
    void oneChat(int fromid, int toid, const std::string &message);
    void createGroup(int userid, const std::string &groupname, const std::string &groupdesc);
    void addGroup(int userid, int groupid);
    void groupChat(int userid, int groupid, const std::string &message);
    void loginout(int userid);
    void ping();

    // 查询聊天历史
    void queryChatHistory(int userid, int peerid, int limit = 50);
    void queryGroupHistory(int userid, int groupid, int limit = 50);
    // 好友申请
    void addFriend(int userid, int friendid, const std::string &message = "");
    void queryFriendRequest(int userid);
    void handleFriendRequest(int requestid, int fromid, int toid, bool accept);

    int getCurrentUserId() const { return currentUserId_; }
    void setAutoReconnect(bool enable) { autoReconnect_ = enable; }
    bool consumeReconnected();

    // 登录后获取额外信息 (由 onMessage 填充)
    std::string consumeLoginInfo();

private:
    void onConnection(const TcpConnectionPtr &conn);
    void onMessage(const TcpConnectionPtr &conn, Buffer *buf, Timestamp time);
    void sendRequest(const json &data);

    // 阻塞等待服务器响应（带超时）
    int waitResponse();

    int currentUserId_ = -1;
    TcpClient client_;
    EventLoop *loop_;
    TcpConnectionPtr conn_;

    // 同步等待用的锁和条件变量
    std::mutex mutex_;
    std::condition_variable cv_;
    int responseErrno_ = -1;

    // 请求序号, 防止超时后晚到的响应污染下一次请求
    uint64_t requestSeq_{0};
    uint64_t responseSeq_{0};

    // 自动重连
    bool autoReconnect_{false};
    bool reconnected_{false};
    bool isAutoLoginAttempt_{false};
    int cachedId_{-1};
    std::string cachedPassword_;

    // 登录后附加信息 (未读/好友申请等)
    std::string loginInfo_;
};

#endif
