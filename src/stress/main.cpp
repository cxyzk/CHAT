/*
 * ChatStress - 压测客户端 (纯 POSIX socket 实现)
 *
 * 用法: ./ChatStress [ip] [port] [连接数] [每连接消息数]
 * 示例: ./ChatStress 127.0.0.1 6000 100 50
 */

#include <json.hpp>
#include <public.hpp>

#include <iostream>
#include <vector>
#include <string>
#include <thread>
#include <mutex>
#include <atomic>
#include <chrono>
#include <algorithm>
#include <numeric>
#include <csignal>
#include <cmath>
#include <iomanip>

#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cstring>
#include <errno.h>
#include <poll.h>

using namespace std;
using json = nlohmann::json;
using Clock = chrono::steady_clock;
using Ms = chrono::milliseconds;

// ==================== 测试参数 ====================

struct TestConfig
{
    string ip = "127.0.0.1";
    int port = 6000;
    int conns = 100;
    int msgsPerConn = 50;
    int baseId = 10000;
    string password = "stress123";
    int loginThreads = 20;   // 登录阶段并发线程数; 设为 1 可测串行登录延迟(排除排队)
};

static atomic<bool> g_stop{false};
static void sigHandler(int) { g_stop = true; }

// ==================== 辅助函数 ====================

// 从 fd 读一行 (CRLF 结尾), 返回 false 表示超时或断开
static bool readLine(int fd, string &out, int timeoutMs = 5000)
{
    out.clear();
    struct pollfd pfd;
    pfd.fd = fd;
    pfd.events = POLLIN;

    char ch;
    while (true)
    {
        int ret = poll(&pfd, 1, timeoutMs);
        if (ret <= 0) return false;  // 超时或错误

        ssize_t n = recv(fd, &ch, 1, 0);
        if (n <= 0) return false;
        if (ch == '\n')
        {
            if (!out.empty() && out.back() == '\r')
                out.pop_back();
            return true;
        }
        out += ch;
    }
}

// 发送完整消息
static bool sendMsg(int fd, const string &msg)
{
    string data = msg + "\r\n";
    const char *ptr = data.c_str();
    size_t left = data.size();
    while (left > 0)
    {
        ssize_t n = send(fd, ptr, left, MSG_NOSIGNAL);
        if (n <= 0) return false;
        ptr += n;
        left -= n;
    }
    return true;
}

// 读一条 JSON 消息
static bool readJson(int fd, json &js, int timeoutMs = 5000)
{
    string line;
    if (!readLine(fd, line, timeoutMs)) return false;
    try { js = json::parse(line); }
    catch (...) { return false; }
    return true;
}

// ==================== 压测主类 ====================

class StressTest
{
public:
    StressTest(const TestConfig &cfg) : cfg_(cfg)
    {
        signal(SIGINT, sigHandler);
    }

    bool run()
    {
        printBanner();

        if (!phaseRegister()) return false;
        if (!phaseConnect())  return false;
        phaseLogin();
        phaseSend();
        phaseCleanup();
        printReport();
        return true;
    }

private:
    TestConfig cfg_;
    vector<int> userIds_;       // 注册返回的真实用户 ID
    vector<int> fds_;           // 每个连接的 socket fd

    // 统计
    atomic<int> connected_{0};
    atomic<int> loginOk_{0};
    atomic<int> loginFail_{0};
    atomic<int> totalSent_{0};
    atomic<int> totalRecv_{0};
    vector<double> loginLatencies_;
    mutex latMu_;

    Clock::time_point sendStart_;
    Clock::time_point sendEnd_;

    // ============ 阶段 1: 注册 ============

    bool phaseRegister()
    {
        cout << "[1/5] 注册 " << cfg_.conns << " 个测试用户..." << flush;

        int fd = createSocket();
        if (fd < 0) return false;

        if (!connectToServer(fd))
        {
            cout << " 连接服务器失败: " << strerror(errno) << endl;
            close(fd);
            return false;
        }

        int regOk = 0;
        userIds_.clear();

        for (int i = 0; i < cfg_.conns && !g_stop; i++)
        {
            json req;
            req["msgid"] = REG_MSG;
            req["name"] = "stress_" + to_string(cfg_.baseId + i);
            req["password"] = cfg_.password;

            if (!sendMsg(fd, req.dump()))
            {
                cout << " 发送失败: " << strerror(errno) << endl;
                break;
            }

            json resp;
            if (!readJson(fd, resp))
            {
                cout << " 读取响应超时或断开" << endl;
                break;
            }

            if (resp["msgid"].get<int>() == REG_MSG_ACK &&
                resp["errno"].get<int>() == 0)
            {
                regOk++;
                userIds_.push_back(resp["id"].get<int>());
            }
            // 单个用户注册失败不阻断整体: 继续注册其余用户
        }

        close(fd);

        cout << " 完成 (" << regOk << "/" << cfg_.conns << " 成功)";
        if (!userIds_.empty())
            cout << " ID: " << userIds_.front() << "~" << userIds_.back();
        cout << endl;

        if (userIds_.empty())
        {
            cout << "  所有注册均失败, 可能原因:" << endl;
            cout << "  1) 同名用户已存在但密码不同 → 删除旧压测数据:" << endl;
            cout << "     DELETE FROM user WHERE name LIKE 'stress_%';" << endl;
            cout << "  2) 服务器/数据库未启动" << endl;
            return false;
        }
        return true;
    }

    // ============ 阶段 2: 并发连接 ============

    bool phaseConnect()
    {
        int n = static_cast<int>(userIds_.size());
        cout << "[2/5] 建立 " << n << " 个并发连接..." << flush;

        fds_.resize(n, -1);
        connected_.store(0);

        // 逐个连接, 间隔 10ms (让 Nginx round-robin 轮转)
        for (int i = 0; i < n && !g_stop; i++)
        {
            int fd = createSocket();
            if (fd < 0) continue;

            if (!connectToServer(fd))
            {
                close(fd);
                continue;
            }

            fds_[i] = fd;
            connected_.fetch_add(1, memory_order_relaxed);

            // 间隔一小会儿, 让负载均衡轮转
            if (i < n - 1)
                this_thread::sleep_for(Ms(5));
        }

        int c = connected_.load();
        cout << " " << c << "/" << n << " 已连接" << endl;
        return c > 0;
    }

    // ============ 阶段 3: 登录 ============

    void phaseLogin()
    {
        int n = connected_.load();
        cout << "[3/5] 登录 " << n << " 个用户..." << flush;

        loginOk_.store(0);
        loginFail_.store(0);
        loginLatencies_.clear();

        // 多线程并发登录 (并发数可配置; loginThreads=1 测串行, 排除排队干扰)
        int nThreads = min(n, cfg_.loginThreads);
        int perThread = n / nThreads;
        int remainder = n % nThreads;

        vector<thread> threads;
        int start = 0;

        for (int t = 0; t < nThreads; t++)
        {
            int count = perThread + (t < remainder ? 1 : 0);
            int end = start + count;

            threads.emplace_back([this, start, end]() {
                for (int i = start; i < end && !g_stop; i++)
                {
                    if (fds_[i] < 0) continue;

                    int uid = userIds_[i];
                    json req;
                    req["msgid"] = LOGIN_MSG;
                    req["id"] = uid;
                    req["password"] = cfg_.password;

                    auto t0 = Clock::now();
                    if (!sendMsg(fds_[i], req.dump()))
                    {
                        loginFail_.fetch_add(1, memory_order_relaxed);
                        continue;
                    }

                    json resp;
                    if (!readJson(fds_[i], resp))
                    {
                        loginFail_.fetch_add(1, memory_order_relaxed);
                        continue;
                    }

                    auto t1 = Clock::now();
                    double ms = chrono::duration<double, milli>(t1 - t0).count();

                    if (resp["msgid"].get<int>() == LOGIN_MSG_ACK &&
                        resp["errno"].get<int>() == 0)
                    {
                        loginOk_.fetch_add(1, memory_order_relaxed);
                        lock_guard<mutex> lk(latMu_);
                        loginLatencies_.push_back(ms);
                    }
                    else
                    {
                        loginFail_.fetch_add(1, memory_order_relaxed);
                        // 环境提示 (多线程下只提示一次): errno=2 表示用户仍在线, 登录权被抢
                        if (resp["msgid"].get<int>() == LOGIN_MSG_ACK &&
                            resp.value("errno", -1) == 2)
                        {
                            static atomic<bool> warned{false};
                            bool expect = false;
                            if (warned.compare_exchange_strong(expect, true))
                            {
                                cout << "\n  [!] 用户仍处于在线状态, 登录被拒 (errno=2):" << endl;
                                cout << "      重启 ChatServer (启动时自动重置 state) 或执行:" << endl;
                                cout << "      UPDATE user SET state='offline' WHERE name LIKE 'stress_%';" << endl;
                            }
                        }
                    }
                }
            });
            start = end;
        }

        for (auto &t : threads) t.join();

        int ok = loginOk_.load();
        int fail = loginFail_.load();
        cout << " 成功 " << ok << ", 失败 " << fail << endl;
    }

    // ============ 阶段 4: 发消息 ============

    void phaseSend()
    {
        int n = static_cast<int>(fds_.size());
        int active = loginOk_.load();
        int total = active * cfg_.msgsPerConn;
        cout << "[4/5] 发送消息: " << active
             << " 连接 × " << cfg_.msgsPerConn
             << " 条 = " << total << " 条..." << flush;

        totalSent_.store(0);
        totalRecv_.store(0);
        sendStart_ = Clock::now();

        // 多线程: 每个线程先发完所有消息, 再读回送
        int nThreads = min(n, 20);
        int perThread = n / nThreads;
        int remainder = n % nThreads;

        vector<thread> threads;
        int start = 0;

        for (int t = 0; t < nThreads; t++)
        {
            int count = perThread + (t < remainder ? 1 : 0);
            int end = start + count;

            threads.emplace_back([this, start, end]() {
                // 先发完所有消息
                for (int m = 0; m < cfg_.msgsPerConn && !g_stop; m++)
                {
                    for (int i = start; i < end && !g_stop; i++)
                    {
                        if (fds_[i] < 0) continue;

                        json js;
                        js["msgid"] = ONE_CHAT_MSG;
                        js["fromid"] = userIds_[i];
                        js["toid"] = userIds_[i];
                        js["msg"] = "stress_" + to_string(m) + "_" + to_string(i);

                        if (sendMsg(fds_[i], js.dump()))
                            totalSent_.fetch_add(1, memory_order_relaxed);
                    }
                }

                // 再读回送消息 (发给自己, 服务器会回送)
                for (int i = start; i < end && !g_stop; i++)
                {
                    if (fds_[i] < 0) continue;
                    for (int m = 0; m < cfg_.msgsPerConn && !g_stop; m++)
                    {
                        json js;
                        if (readJson(fds_[i], js, 10000))
                        {
                            if (js["msgid"].get<int>() == ONE_CHAT_MSG)
                                totalRecv_.fetch_add(1, memory_order_relaxed);
                        }
                        else break;
                    }
                }
            });

            start = end;
        }

        for (auto &t : threads) t.join();
        sendEnd_ = Clock::now();

        int sent = totalSent_.load();
        int recv = totalRecv_.load();
        double sec = chrono::duration<double>(sendEnd_ - sendStart_).count();
        cout << " 发送 " << sent << " 条";
        if (sec > 0)
            cout << " (" << fixed << setprecision(0) << sent / sec << " msg/s)";
        cout << ", 收到回送 " << recv << " 条" << endl;
    }

    // ============ 阶段 5: 清理 ============

    void phaseCleanup()
    {
        cout << "[5/5] 注销并断开..." << flush;

        for (size_t i = 0; i < fds_.size(); i++)
        {
            if (fds_[i] < 0) continue;

            json js;
            js["msgid"] = LOGINOUT_MSG;
            js["id"] = userIds_[i];
            sendMsg(fds_[i], js.dump());
            close(fds_[i]);
            fds_[i] = -1;
        }

        cout << " 完成" << endl;
    }

    // ============ 辅助 ============

    int createSocket()
    {
        int fd = socket(AF_INET, SOCK_STREAM, 0);
        if (fd < 0)
        {
            cerr << "socket 创建失败: " << strerror(errno) << endl;
            return -1;
        }
        return fd;
    }

    bool connectToServer(int fd)
    {
        struct sockaddr_in addr;
        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_port = htons(static_cast<uint16_t>(cfg_.port));
        inet_pton(AF_INET, cfg_.ip.c_str(), &addr.sin_addr);

        return connect(fd, (struct sockaddr *)&addr, sizeof(addr)) == 0;
    }

    // ============ 报表 ============

    void printBanner()
    {
        cout << "\n╔══════════════════════════════════════╗"
             << "\n║       ChatServer 压力测试工具        ║"
             << "\n╚══════════════════════════════════════╝" << endl;
        cout << "  服务器:   " << cfg_.ip << ":" << cfg_.port << endl;
        cout << "  连接数:   " << cfg_.conns << endl;
        cout << "  每连接:   " << cfg_.msgsPerConn << " 条消息" << endl;
        cout << "  登录并发: " << cfg_.loginThreads << endl;
        cout << "────────────────────────────────────────" << endl;
    }

    void printReport()
    {
        sort(loginLatencies_.begin(), loginLatencies_.end());

        int total = static_cast<int>(userIds_.size());
        int ok = loginOk_.load();
        int fail = loginFail_.load();
        int sent = totalSent_.load();
        int recv = totalRecv_.load();
        double sendSec = chrono::duration<double>(sendEnd_ - sendStart_).count();

        cout << "\n╔══════════════════════════════════════╗"
             << "\n║            测 试 结 果               ║"
             << "\n╚══════════════════════════════════════╝" << endl;

        cout << "\n  ── 连接 ──" << endl;
        cout << "  目标:    " << total << endl;
        cout << "  成功:    " << connected_.load() << endl;
        cout << "  成功率:  " << pctStr(connected_.load(), total) << endl;

        cout << "\n  ── 登录 ──" << endl;
        cout << "  成功:    " << ok << endl;
        cout << "  失败:    " << fail << endl;
        cout << "  成功率:  " << pctStr(ok, total) << endl;

        if (!loginLatencies_.empty())
        {
            double sum = accumulate(loginLatencies_.begin(), loginLatencies_.end(), 0.0);
            cout << "\n  ── 登录延迟 ──" << endl;
            cout << "  平均:  " << fixed << setprecision(2)
                 << sum / loginLatencies_.size() << " ms" << endl;
            cout << "  最小:  " << loginLatencies_.front() << " ms" << endl;
            cout << "  最大:  " << loginLatencies_.back() << " ms" << endl;
            cout << "  P50:   " << pctl(50) << " ms" << endl;
            cout << "  P90:   " << pctl(90) << " ms" << endl;
            cout << "  P99:   " << pctl(99) << " ms" << endl;
        }

        cout << "\n  ── 消息吞吐 ──" << endl;
        cout << "  发送:      " << sent << endl;
        cout << "  回送:      " << recv << endl;
        cout << "  耗时:      " << fixed << setprecision(2) << sendSec << " s" << endl;
        if (sendSec > 0)
            cout << "  发送QPS:   " << fixed << setprecision(0) << sent / sendSec << endl;
        if (recv > 0 && sendSec > 0)
            cout << "  回送QPS:   " << fixed << setprecision(0) << recv / sendSec << endl;

        cout << "\n────────────────────────────────────────" << endl;
        cout << "  完成!";
        if (g_stop) cout << " (Ctrl+C 提前终止)";
        cout << endl << endl;
    }

    double pctl(int p)
    {
        if (loginLatencies_.empty()) return 0.0;
        size_t idx = static_cast<size_t>(ceil(p / 100.0 * loginLatencies_.size())) - 1;
        return loginLatencies_[min(idx, loginLatencies_.size() - 1)];
    }

    static string pctStr(int part, int total)
    {
        if (total == 0) return "0%";
        char buf[16];
        snprintf(buf, sizeof(buf), "%.1f%%", 100.0 * part / total);
        return buf;
    }
};

// ==================== main ====================

int main(int argc, char **argv)
{
    TestConfig cfg;
    if (argc >= 2) cfg.ip = argv[1];
    if (argc >= 3) cfg.port = atoi(argv[2]);
    if (argc >= 4) cfg.conns = atoi(argv[3]);
    if (argc >= 5) cfg.msgsPerConn = atoi(argv[4]);
    if (argc >= 6) cfg.loginThreads = atoi(argv[5]);

    if (cfg.loginThreads <= 0 || cfg.loginThreads > 100)
    {
        cerr << "登录并发数范围: 1 ~ 100 (设为 1 测串行登录延迟)" << endl;
        return 1;
    }

    if (cfg.conns <= 0 || cfg.conns > 10000)
    {
        cerr << "连接数范围: 1 ~ 10000" << endl;
        return 1;
    }
    if (cfg.msgsPerConn <= 0 || cfg.msgsPerConn > 10000)
    {
        cerr << "消息数范围: 1 ~ 10000" << endl;
        return 1;
    }

    StressTest test(cfg);
    test.run();
    return 0;
}
