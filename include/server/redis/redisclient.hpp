#ifndef REDISCLIENT_HPP
#define REDISCLIENT_HPP

#include <string>
#include <functional>
#include <thread>
#include <atomic>
#include <mutex>
#include <hiredis/hiredis.h>

class RedisClient
{
public:
    using SubCallback = std::function<void(const std::string &channel, const std::string &message)>;

    RedisClient();
    ~RedisClient();

    // 连接 Redis, 创建发布用连接
    bool connect(const std::string &ip, int port, const std::string &password = "");

    // 发布消息到频道
    bool publish(const std::string &channel, const std::string &message);

    // 订阅频道 (启动后台线程)
    bool subscribe(const std::string &channel);

    // KV 操作
    bool set(const std::string &key, const std::string &value, int ttlSeconds = 0);
    std::string get(const std::string &key);
    bool del(const std::string &key);
    bool exists(const std::string &key);

    // 设置订阅回调
    void setSubCallback(SubCallback cb) { subCallback_ = std::move(cb); }

    // 设置本机服务器标识 (用于 user_server 映射)
    void setServerId(const std::string &id) { serverId_ = id; }
    std::string getServerId() const { return serverId_; }

private:
    void subscriberThread();

    // 发布用连接 (主线程使用, mutex 保护)
    redisContext *pubContext_;
    std::mutex pubMutex_;

    // 订阅相关 (仅子线程访问)
    std::string redisIp_;
    int redisPort_;
    std::string redisPassword_;
    std::string subscribeChannel_;
    SubCallback subCallback_;
    std::thread subThread_;
    std::atomic<bool> stop_{false};

    // 本机标识 (ip:port)
    std::string serverId_;
};

#endif
