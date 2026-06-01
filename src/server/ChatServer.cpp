#include "chatserver.hpp"
#include "chatservice.hpp"
#include "json.hpp"
using namespace std;
using json = nlohmann::json;
ChatServer::ChatServer(EventLoop *loop,               // 事件循环
                       const InetAddress &listenAddr, // ip+port
                       const string &nameArg)
    : server_(loop, listenAddr, nameArg),
      loop_(loop)
{
    server_.setConnectionCallback(std::bind(&ChatServer::onConnection, this, std::placeholders::_1));
    server_.setMessageCallback(std::bind(&ChatServer::onMessage, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
}
void ChatServer::onMessage(const TcpConnectionPtr &conn,
                           Buffer *buffer,
                           Timestamp receiveTime)
{
    const char *crlf;
    while ((crlf = buffer->findCRLF()) != nullptr)
    {
        string msg(buffer->peek(), crlf - buffer->peek());
        buffer->retrieveUntil(crlf + 2);
        try
        {
            // 数据的反序列化为对象
            json js = json::parse(msg);
            //服务器收到的消息
            cout << "recv data:" << msg << " at " << receiveTime.toString() << endl;

            // 获取消息对应的处理器
            MsgHandler msghandler = ChatService::instance()->getHandler(js["msgid"].get<int>());
            if (msghandler)
            {
                //回调消息绑定好的事件处理器，来执行相应的业务处理
                msghandler(conn, js, receiveTime);
            }
            else
            {
                LOG_ERROR << " can not find handler!";
            }
        }
        catch (const std::exception &e)
        {
            LOG_ERROR << "json parse error: " << e.what();
        }
    }
}
void ChatServer::onConnection(const TcpConnectionPtr &conn)
    {
        if (conn->connected())
        {
            cout << conn->peerAddress().toIpPort() << " -> "
                 << conn->localAddress().toIpPort() << " is "
                 << "state: " << "on" << endl;
        }
        else
        {
            ChatService::instance()->clientCloseException(conn);
            cout << "offline" << endl;
            conn->shutdown();
            // loop_->quit();
        }
    }
void ChatServer::start()
{
    server_.start();
}