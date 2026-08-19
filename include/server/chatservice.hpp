#ifndef CHATSERVICE_HPP
#define CHATSERVICE_HPP
#include <muduo/net/TcpServer.h>
#include <muduo/net/EventLoop.h>
#include <muduo/base/Logging.h>
#include <iostream>
#include <functional>
#include <mutex>
#include <ctime>
#include "dao/userdao.hpp"
#include "dao/offlinemsgdao.hpp"
#include "dao/frienddao.hpp"
#include "dao/groupdao.hpp"
#include "dao/messagedao.hpp"
#include "dao/friendrequestdao.hpp"
#include "dao/unreadmsgdao.hpp"
#include "redis/redisclient.hpp"
using namespace muduo;
using namespace muduo::net;
#include "json.hpp"
using json = nlohmann::json;
// 消息处理器
using MsgHandler = std::function<void(const TcpConnectionPtr &conn, json &js, Timestamp time)>;
// 聊天服务器业务类
class ChatService
{
public:
    // 获取单例对象的接口函数
    static ChatService &instance();
    // 处理登录
    void login(const TcpConnectionPtr &conn, json &js, Timestamp time);
    // 处理注册
    void reg(const TcpConnectionPtr &conn, json &js, Timestamp time);
    // 获取消息对应的处理器
    MsgHandler getHandler(int msgid);
    // 处理用户的异常退出
    void clientCloseException(const TcpConnectionPtr &conn);
    // 一对一聊天处理
    void onChat(const TcpConnectionPtr &conn, json &js, Timestamp time);
    // 重置服务对象 业务重置方法
    void reset();
    // 添加好友
    void addFriend(const TcpConnectionPtr &conn, json &js, Timestamp time);
    // 创建群组业务
    void createGroup(const TcpConnectionPtr &conn, json &js, Timestamp time);
    // 加入群组业务
    void addGroup(const TcpConnectionPtr &conn, json &js, Timestamp time);
    // 群组聊天业务
    void groupChat(const TcpConnectionPtr &conn, json &js, Timestamp time);
    // 处理退出登录
    void loginout(const TcpConnectionPtr &conn, json &js, Timestamp time);

    // 设置服务器标识 (ip:port)
    void setServerId(const std::string &id) { redisClient_.setServerId(id); }

    // 心跳
    void ping(const TcpConnectionPtr &conn, json &js, Timestamp time);
    void checkHeartbeat();

    // 跨服聊天处理器 (由 Redis 订阅回调调用)
    void crossServerChat(json &js);
    void crossServerGroupChat(json &js);

    // 聊天历史查询
    void queryChatHistory(const TcpConnectionPtr &conn, json &js, Timestamp time);
    // 好友申请
    void friendRequest(const TcpConnectionPtr &conn, json &js, Timestamp time);
    void queryFriendRequest(const TcpConnectionPtr &conn, json &js, Timestamp time);
    void handleFriendRequest(const TcpConnectionPtr &conn, json &js, Timestamp time);

private:
    // 单例模式
    ChatService();
    // 存储消息id和对应的业务处理方法
    std::unordered_map<int, MsgHandler> msgHandlerMap_;
    // 数据操作类对象
    UserDao userDao_;
    OfflineMsgDao offlineMsgDao_;
    FriendDao friendDao_;
    GroupDao groupDao_;
    MessageDao messageDao_;
    FriendRequestDao friendRequestDao_;
    UnreadMsgDao unreadMsgDao_;
    // Redis 客户端 (跨服消息 + 在线状态)
    RedisClient redisClient_;
    // 记录用户的连接信息
    std::unordered_map<int, TcpConnectionPtr> userConnMap_;
    // 定义互斥锁 保证userConnMap_的线程安全
    std::mutex connMutex_;

    // 心跳
    std::mutex heartMutex_;
    std::unordered_map<int, time_t> userHeartBeat_;
    static constexpr int HEARTBEAT_TIMEOUT = 30;
};

#endif