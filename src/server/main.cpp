#include "chatservice.hpp"
#include "chatserver.hpp"
#include "json.hpp"
#include <muduo/base/Logging.h>
#include <csignal>
#include<string>
using namespace std;
using json = nlohmann::json;

// 信号处理函数必须 async-signal-safe，这里只置一个标志位，
// 真正的收尾工作(reset + quit)放到 loop 线程里轮询执行
static volatile sig_atomic_t g_stopRequested = 0;

void resetHander(int)
{
    g_stopRequested = 1;
}

int main(int argc, char **argv)
{
    std::signal(SIGINT, resetHander);
    std::signal(SIGTERM, resetHander);

    int port = 6000;
    if (argc >= 2) port = stoi(argv[1]);

    // 设置服务器标识 (用于 Redis user_server 映射)
    string serverId = "127.0.0.1:" + to_string(port);
    ChatService::instance().setServerId(serverId);

    // 局部 EventLoop：生命周期由 main 掌控，取代原来的全局变量
    EventLoop loop;
    InetAddress listenAddr("127.0.0.1", static_cast<uint16_t>(port));
    ChatServer server(&loop, listenAddr, "ChatServer");
    server.start();

    // 每15秒检查一次心跳超时
    loop.runEvery(15.0, []() {
        ChatService::instance().checkHeartbeat();
    });

    // 每0.2秒轮询退出标志：收到退出信号后，在 loop 线程内完成收尾再退出，
    // 避免在信号处理函数中执行 DB/Redis 等非 async-signal-safe 操作
    loop.runEvery(0.2, [&loop]() {
        if (g_stopRequested)
        {
            LOG_INFO << "正在关闭服务器...";
            //通过关闭服务器，强制让所有的用户状态设置为下线
            ChatService::instance().reset();
            loop.quit();
        }
    });

    loop.loop(); // epoll_wait 以阻塞的方式等待新用户连接和用户读写事件的发生
    return 0;
}
