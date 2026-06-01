#include "chatservice.hpp"
#include "chatserver.hpp"
#include "json.hpp"
#include <signal.h>
using namespace std;
using json = nlohmann::json;
//将loop设置为全局变量 以便在信号处理函数中使用
EventLoop loop;
void resetHander(int)
{
    std::cout << "正在关闭服务器..." << std::endl;
    //通过关闭服务器，强制让所有的用户状态设置为下线
    ChatService::instance()->reset();
    loop.quit();

}
int main(int argc, char **argv)
{
    signal(SIGINT, resetHander);

    int port = 6000;
    if (argc >= 2) port = atoi(argv[1]);

    // 设置服务器标识 (用于 Redis user_server 映射)
    string serverId = "127.0.0.1:" + to_string(port);
    ChatService::instance()->setServerId(serverId);

    InetAddress listenAddr("127.0.0.1", static_cast<uint16_t>(port));
    ChatServer server(&loop, listenAddr, "ChatServer");
    server.start();

    // 每15秒检查一次心跳超时
    loop.runEvery(15.0, []() {
        ChatService::instance()->checkHeartbeat();
    });

    loop.loop(); // epoll_wait 以阻塞的方式等待新用户连接和用户读写事件的发生
    return 0;
}