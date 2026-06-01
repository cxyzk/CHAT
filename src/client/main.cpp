#include <iostream>
#include <thread>
#include <string>
#include <muduo/net/EventLoop.h>
#include <muduo/net/InetAddress.h>
#include <muduo/base/Logging.h>
#include "chatclient.hpp"

using namespace std;
using namespace muduo;
using namespace muduo::net;

// 丢弃 muduo 内部日志, 不干扰客户端 UI
void discardLog(const char*, int) {}

// 主菜单循环（在UI线程运行）
void chatLoop(ChatClient &client, int userid)
{
    while (true)
    {
        if (client.consumeReconnected())
        {
            userid = client.getCurrentUserId();
            cout << "\n已重新连接！" << endl;
        }

        cout << "\n========== 主菜单 ==========" << endl;
        cout << "1. 一对一聊天" << endl;
        cout << "2. 发送好友申请" << endl;
        cout << "3. 创建群组" << endl;
        cout << "4. 加入群组" << endl;
        cout << "5. 群聊天" << endl;
        cout << "6. 查看聊天记录" << endl;
        cout << "7. 查看好友申请" << endl;
        cout << "8. 退出登录" << endl;
        cout << "> " << flush;

        string input;
        if (!getline(cin, input)) break;
        if (input.empty()) continue;

        int choice = atoi(input.c_str());

        switch (choice)
        {
        case 1:
        {
            cout << "对方ID: " << flush;
            string toidStr;
            if (!getline(cin, toidStr)) break;
            int toid = atoi(toidStr.c_str());

            cout << "消息: " << flush;
            string msg;
            if (!getline(cin, msg)) break;

            client.oneChat(userid, toid, msg);
            break;
        }
        case 2:
        {
            cout << "好友ID: " << flush;
            string fidStr;
            if (!getline(cin, fidStr)) break;
            int friendid = atoi(fidStr.c_str());

            cout << "验证消息(可为空): " << flush;
            string message;
            if (!getline(cin, message)) break;

            client.addFriend(userid, friendid, message);
            break;
        }
        case 3:
        {
            cout << "群名: " << flush;
            string name;
            if (!getline(cin, name)) break;

            cout << "描述: " << flush;
            string desc;
            if (!getline(cin, desc)) break;

            client.createGroup(userid, name, desc);
            cout << "创建群组请求已发送！" << endl;
            break;
        }
        case 4:
        {
            cout << "群ID: " << flush;
            string gidStr;
            if (!getline(cin, gidStr)) break;
            int groupid = atoi(gidStr.c_str());

            client.addGroup(userid, groupid);
            cout << "加入群组请求已发送！" << endl;
            break;
        }
        case 5:
        {
            cout << "群ID: " << flush;
            string gidStr;
            if (!getline(cin, gidStr)) break;
            int groupid = atoi(gidStr.c_str());

            cout << "消息: " << flush;
            string msg;
            if (!getline(cin, msg)) break;

            client.groupChat(userid, groupid, msg);
            break;
        }
        case 6:
        {
            cout << "1.单聊记录 2.群聊记录 > " << flush;
            string typeStr;
            if (!getline(cin, typeStr)) break;
            int type = atoi(typeStr.c_str());
            if (type == 1)
            {
                cout << "对方ID: " << flush;
                string peerStr;
                if (!getline(cin, peerStr)) break;
                client.queryChatHistory(userid, atoi(peerStr.c_str()));
            }
            else if (type == 2)
            {
                cout << "群ID: " << flush;
                string gidStr;
                if (!getline(cin, gidStr)) break;
                client.queryGroupHistory(userid, atoi(gidStr.c_str()));
            }
            break;
        }
        case 7:
        {
            client.queryFriendRequest(userid);
            this_thread::sleep_for(chrono::milliseconds(500));

            cout << "处理申请? 输入申请ID (0跳过): " << flush;
            string ridStr;
            if (!getline(cin, ridStr)) break;
            int rid = atoi(ridStr.c_str());
            if (rid > 0)
            {
                cout << "1.同意 2.拒绝 > " << flush;
                string actStr;
                if (!getline(cin, actStr)) break;
                bool accept = (atoi(actStr.c_str()) == 1);
                cout << "对方ID: " << flush;
                string fromStr;
                if (!getline(cin, fromStr)) break;
                int fromid = atoi(fromStr.c_str());
                client.handleFriendRequest(rid, fromid, userid, accept);
            }
            break;
        }
        case 8:
            client.loginout(userid);
            cout << "已退出登录！" << endl;
            return;
        default:
            cout << "无效选项，请重新输入。" << endl;
            break;
        }
    }
}

int main(int argc, char **argv)
{
    // 屏蔽 muduo 内部连接日志 (POLLHUP/Connector retry 等)
    Logger::setLogLevel(Logger::FATAL);
    Logger::setOutput(discardLog);

    string ip = "127.0.0.1";
    int port = 6000;

    if (argc >= 2) ip = argv[1];
    if (argc >= 3) port = atoi(argv[2]);

    EventLoop loop;
    InetAddress serverAddr(ip, static_cast<uint16_t>(port));

    ChatClient client(&loop, serverAddr, "ChatClient");
    client.connect();

    // 心跳定时器放在事件循环线程设置（main线程就是事件循环线程）
    loop.runEvery(30.0, [&client]() {
        client.ping();
    });

    // UI交互放在子线程，muduo事件循环跑主线程（必须）
    thread uiThread([&client, &loop]() {
        // 等待连接建立
        this_thread::sleep_for(chrono::milliseconds(500));

        cout << "\n===== 欢迎使用聊天系统 =====" << endl;

        while (true)
        {
            if (client.consumeReconnected())
            {
                cout << "已重新连接！" << endl;
                chatLoop(client, client.getCurrentUserId());
                continue;
            }

            cout << "\n1. 登录" << endl;
            cout << "2. 注册" << endl;
            cout << "3. 退出" << endl;
            cout << "> " << flush;

            string input;
            if (!getline(cin, input)) break;  // EOF / Ctrl+D
            int choice = atoi(input.c_str());

            if (choice == 3) break;

            if (choice == 1)
            {
                cout << "ID: " << flush;
                string idStr;
                if (!getline(cin, idStr)) break;
                int id = atoi(idStr.c_str());

                cout << "密码: " << flush;
                string password;
                if (!getline(cin, password)) break;

                int err = client.login(id, password);
                if (err == 0)
                {
                    cout << "登录成功！" << endl;
                    // 显示登录附加信息 (未读消息/好友申请)
                    string info = client.consumeLoginInfo();
                    if (!info.empty())
                    {
                        json loginJs = json::parse(info, nullptr, false);
                        if (!loginJs.is_discarded())
                        {
                            if (loginJs.contains("unreadmsgs"))
                            {
                                cout << "\n--- 未读消息 ---" << endl;
                                for (auto &item : loginJs["unreadmsgs"])
                                {
                                    cout << "  会话" << item["sessionid"].get<int>()
                                         << ": " << item["count"].get<int>() << "条未读" << endl;
                                }
                            }
                            if (loginJs.contains("friendrequests"))
                            {
                                cout << "\n您有 " << loginJs["friendrequests"].get<int>()
                                     << " 条待处理的好友申请 (菜单7查看)" << endl;
                            }
                        }
                    }
                    chatLoop(client, id);
                }
                else if (err == 2)
                {
                    cout << "该用户已在线！" << endl;
                }
                else
                {
                    cout << "登录失败（ID或密码错误）！" << endl;
                }
            }
            else if (choice == 2)
            {
                cout << "用户名: " << flush;
                string name;
                if (!getline(cin, name)) break;

                cout << "密码: " << flush;
                string password;
                if (!getline(cin, password)) break;

                int err = client.reg(name, password);
                if (err == 0)
                {
                    cout << "注册成功！您的ID: " << client.getCurrentUserId() << endl;
                }
                else
                {
                    cout << "注册失败（用户名可能已存在）！" << endl;
                }
            }
            else
            {
                cout << "无效选项。" << endl;
            }
        }

        loop.quit();
    });

    // 主线程运行muduo事件循环
    loop.loop();

    if (uiThread.joinable()) uiThread.join();
    cout << "已退出。再见！" << endl;
    return 0;
}
