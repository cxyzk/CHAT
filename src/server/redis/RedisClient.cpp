#include "redis/redisclient.hpp"
#include <muduo/base/Logging.h>
#include <poll.h>
using namespace std;

RedisClient::RedisClient()
    : pubContext_(nullptr)
{
}

RedisClient::~RedisClient()
{
    stop_ = true;
    if (subThread_.joinable())
    {
        subThread_.join();
    }
    if (pubContext_)
    {
        redisFree(pubContext_);
        pubContext_ = nullptr;
    }
}

bool RedisClient::connect(const string &ip, int port, const string &password)
{
    redisIp_ = ip;
    redisPort_ = port;
    redisPassword_ = password;

    pubContext_ = redisConnect(ip.c_str(), port);
    if (!pubContext_ || pubContext_->err)
    {
        LOG_ERROR << "Redis connect error: " << (pubContext_ ? pubContext_->errstr : "null");
        if (pubContext_)
        {
            redisFree(pubContext_);
            pubContext_ = nullptr;
        }
        return false;
    }

    if (!password.empty())
    {
        redisReply *reply = (redisReply *)redisCommand(pubContext_, "AUTH %s", password.c_str());
        if (!reply || reply->type == REDIS_REPLY_ERROR)
        {
            LOG_ERROR << "Redis AUTH error";
            freeReplyObject(reply);
            return false;
        }
        freeReplyObject(reply);
    }

    LOG_INFO << "Redis connected: " << ip << ":" << port;
    return true;
}

bool RedisClient::publish(const string &channel, const string &message)
{
    lock_guard<mutex> lock(pubMutex_);
    if (!pubContext_ || pubContext_->err)
    {
        LOG_ERROR << "Redis publish: no connection";
        return false;
    }

    redisReply *reply = (redisReply *)redisCommand(pubContext_, "PUBLISH %s %s",
                                                   channel.c_str(), message.c_str());
    if (!reply)
    {
        LOG_ERROR << "Redis PUBLISH failed";
        return false;
    }
    freeReplyObject(reply);
    return true;
}

bool RedisClient::subscribe(const string &channel)
{
    subscribeChannel_ = channel;
    subThread_ = thread(&RedisClient::subscriberThread, this);
    return true;
}

void RedisClient::subscriberThread()
{
    // 子线程创建独立连接, 阻塞在 subscribe
    redisContext *ctx = redisConnect(redisIp_.c_str(), redisPort_);
    if (!ctx || ctx->err)
    {
        LOG_ERROR << "Redis subscriber connect error: " << (ctx ? ctx->errstr : "null");
        if (ctx)
            redisFree(ctx);
        return;
    }

    if (!redisPassword_.empty())
    {
        redisReply *reply = (redisReply *)redisCommand(ctx, "AUTH %s", redisPassword_.c_str());
        if (reply)
            freeReplyObject(reply);
    }

    redisReply *subReply = (redisReply *)redisCommand(ctx, "SUBSCRIBE %s", subscribeChannel_.c_str());
    if (!subReply || subReply->type == REDIS_REPLY_ERROR)
    {
        LOG_ERROR << "Redis SUBSCRIBE failed";
        freeReplyObject(subReply);
        redisFree(ctx);
        return;
    }
    freeReplyObject(subReply);

    LOG_INFO << "Redis subscriber started: " << subscribeChannel_;

    // 用 poll 做超时轮询, 实现 100ms 内响应退出 
    //这里后面可以采用epoll来写 
    while (!stop_)
    {
        struct pollfd pfd;
        pfd.fd = ctx->fd;
        pfd.events = POLLIN;

        int ret = poll(&pfd, 1, 100);
        if (ret > 0 && (pfd.revents & POLLIN))
        {
            redisReply *reply = nullptr;
            if (redisGetReply(ctx, (void **)&reply) == REDIS_OK)
            {
                if (reply && reply->type == REDIS_REPLY_ARRAY && reply->elements >= 3)
                {
                    if (reply->element[0]->str &&
                        strcmp(reply->element[0]->str, "message") == 0)
                    {
                        string channel = reply->element[1]->str;
                        string message = reply->element[2]->str;
                        if (subCallback_)
                        {
                            subCallback_(channel, message);
                        }
                    }
                }
                freeReplyObject(reply);
            }
            else
            {
                break;
            }
        }
        else if (ret < 0)
        {
            break;
        }
        // timeout (ret == 0) → 继续循环, 检查 stop_
    }

    redisFree(ctx);
    LOG_INFO << "Redis subscriber stopped";
}

bool RedisClient::set(const string &key, const string &value, int ttlSeconds)
{
    lock_guard<mutex> lock(pubMutex_);
    if (!pubContext_)
        return false;

    redisReply *reply = nullptr;
    if (ttlSeconds > 0)
    {
        reply = (redisReply *)redisCommand(pubContext_, "SET %s %s EX %d",
                                           key.c_str(), value.c_str(), ttlSeconds);
    }
    else
    {
        reply = (redisReply *)redisCommand(pubContext_, "SET %s %s",
                                           key.c_str(), value.c_str());
    }

    bool ok = reply && reply->type != REDIS_REPLY_ERROR;
    freeReplyObject(reply);
    return ok;
}

string RedisClient::get(const string &key)
{
    lock_guard<mutex> lock(pubMutex_);
    if (!pubContext_)
        return "";

    redisReply *reply = (redisReply *)redisCommand(pubContext_, "GET %s", key.c_str());
    string val;
    if (reply && reply->type == REDIS_REPLY_STRING)
    {
        val = reply->str;
    }
    freeReplyObject(reply);
    return val;
}

bool RedisClient::del(const string &key)
{
    lock_guard<mutex> lock(pubMutex_);
    if (!pubContext_)
        return false;

    redisReply *reply = (redisReply *)redisCommand(pubContext_, "DEL %s", key.c_str());
    bool ok = reply && reply->type != REDIS_REPLY_ERROR;
    freeReplyObject(reply);
    return ok;
}

bool RedisClient::exists(const string &key)
{
    lock_guard<mutex> lock(pubMutex_);
    if (!pubContext_)
        return false;

    redisReply *reply = (redisReply *)redisCommand(pubContext_, "EXISTS %s", key.c_str());
    bool ok = (reply && reply->type == REDIS_REPLY_INTEGER && reply->integer > 0);
    freeReplyObject(reply);
    return ok;
}
