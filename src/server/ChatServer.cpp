#include "chatserver.hpp"
#include "chatservice.hpp"
#include "json.hpp"
#include <thread>
using namespace std;
using json = nlohmann::json;
ChatServer::ChatServer(EventLoop *loop,               // 事件循环
                       const InetAddress &listenAddr, // ip+port
                       const string &nameArg)
    : server_(loop, listenAddr, nameArg),
      loop_(loop)
{
    server_.setConnectionCallback([this](const TcpConnectionPtr &c){onConnection(c);});
    server_.setMessageCallback([this](const TcpConnectionPtr &c,Buffer *b, Timestamp t){onMessage(c,b,t);});

    // 启动业务线程池: 数量取 CPU 核数, 数据库连接池 maxSize(1024) 足够大, 不会被打满
    unsigned nThreads = std::thread::hardware_concurrency();
    workPool_.start(nThreads > 0 ? nThreads : 4);
}

ChatServer::~ChatServer()
{
    // 停止线程池, 等待所有已提交的业务任务执行完毕
    workPool_.stop();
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
            // 数据的反序列化为对象 (轻量, 留在 IO 线程)
            json js = json::parse(msg);
            // 日志脱敏: 登录/注册报文含明文密码, 打日志前剔除 password 字段
            json logJs = js;
            logJs.erase("password");
            LOG_INFO << "recv data:" << logJs.dump() << " at " << receiveTime.toString();

            // 业务处理投递到线程池执行, 避免 DB/Redis 同步阻塞 IO 线程
            // lambda + init-capture: js 直接移动进闭包(零拷贝), 比 std::bind 更直观
            workPool_.run([this, conn, js = std::move(js), receiveTime]() {
                handleMessage(conn, js, receiveTime);
            });
        }
        catch (const std::exception &e)
        {
            LOG_ERROR << "json parse error: " << e.what();
        }
    }
}
void ChatServer::handleMessage(const TcpConnectionPtr &conn,
                               json js,
                               Timestamp receiveTime)
{
    // 防御性取值: msgid 缺失/类型错误时, 不能让异常逃出 worker 线程 (否则 std::terminate 直接崩进程)
    int msgid = 0;
    try
    {
        msgid = js["msgid"].get<int>();
    }
    catch (const std::exception &e)
    {
        LOG_ERROR << "invalid msgid: " << e.what();
        return;
    }

    // 获取消息对应的处理器
    MsgHandler msghandler = ChatService::instance().getHandler(msgid);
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
void ChatServer::onConnection(const TcpConnectionPtr &conn)
    {
        if (conn->connected())
        {
            LOG_INFO << conn->peerAddress().toIpPort() << " -> "
                     << conn->localAddress().toIpPort() << " is "
                     << "state: " << "on";
        }
        else
        {
            ChatService::instance().clientCloseException(conn);
            LOG_INFO << "offline";
            conn->shutdown();
            // loop_->quit();
        }
    }
void ChatServer::start()
{
    server_.start();
}