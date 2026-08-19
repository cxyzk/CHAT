#ifndef CHATSERVER_HPP
#define CHATSERVER_HPP
#include <muduo/net/TcpServer.h>
#include <muduo/net/EventLoop.h>
#include <muduo/base/Logging.h>
#include <muduo/base/ThreadPool.h>
#include <iostream>
#include "json.hpp"
using namespace muduo;
using namespace muduo::net;
class ChatServer
{
public:
    ChatServer(EventLoop *loop,               // 事件循环
               const InetAddress &listenAddr, // ip+port
               const std::string &nameArg);        // 服务器名称
    ~ChatServer();

    void start();

private:
    // 专门处理用户读写事件
    void onMessage(const TcpConnectionPtr &conn,
                   Buffer *buffer,
                   Timestamp receiveTime);
    // 在线程池中执行业务处理
    void handleMessage(const TcpConnectionPtr &conn,
                       nlohmann::json js,
                       Timestamp receiveTime);
    // 专门处理用户连接的创建和断开
    void onConnection(const TcpConnectionPtr &conn);

private:
    TcpServer server_;
    EventLoop *loop_;
    // 业务线程池: 让 DB/Redis 等同步阻塞操作离开 IO 线程执行
    muduo::ThreadPool workPool_;
};
#endif