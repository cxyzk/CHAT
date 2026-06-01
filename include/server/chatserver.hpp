#ifndef CHATSERVER_HPP
#define CHATSERVER_HPP
#include <muduo/net/TcpServer.h>
#include <muduo/net/EventLoop.h>
#include <muduo/base/Logging.h>
#include <iostream>
using namespace muduo;
using namespace muduo::net;
class ChatServer
{
public:
    ChatServer(EventLoop *loop,               // 事件循环
               const InetAddress &listenAddr, // ip+port
               const std::string &nameArg);        // 服务器名称

    void start();

private:
    // 专门处理用户读写事件
    void onMessage(const TcpConnectionPtr &conn,
                   Buffer *buffer,
                   Timestamp receiveTime);
    // 专门处理用户连接的创建和断开
    void onConnection(const TcpConnectionPtr &conn);

private:
    TcpServer server_;
    EventLoop *loop_;
};
#endif