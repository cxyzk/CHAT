#include "chatservice.hpp"
#include "public.hpp"
#include "password.h"
#include <muduo/base/Logging.h>
#include <vector>
#include <fstream>
#include <ctime>
#include <unordered_set>
using namespace std;

// 追加 CRLF 分隔符后发送, 与客户端 findCRLF() 协议匹配
static inline void sendMsg(const TcpConnectionPtr &conn, const string &msg)
{
    conn->send(msg + "\r\n");
}

// 获取单例对象的接口函数 (返回引用, 消除裸指针所有权歧义)
ChatService &ChatService::instance()
{
    static ChatService service;
    return service;
}

ChatService::ChatService()
{
    // 注册消息id和对应的业务处理方法
    // 用 lambda 代替 std::bind: 参数类型清晰, 可读性与类型安全更好
    msgHandlerMap_[LOGIN_MSG] = [this](const TcpConnectionPtr &conn, json &js, Timestamp time) { login(conn, js, time); };
    msgHandlerMap_[REG_MSG] = [this](const TcpConnectionPtr &conn, json &js, Timestamp time) { reg(conn, js, time); };
    msgHandlerMap_[ONE_CHAT_MSG] = [this](const TcpConnectionPtr &conn, json &js, Timestamp time) { onChat(conn, js, time); };
    msgHandlerMap_[ADD_FRIEND_MSG] = [this](const TcpConnectionPtr &conn, json &js, Timestamp time) { addFriend(conn, js, time); };
    msgHandlerMap_[CREATE_GROUP_MSG] = [this](const TcpConnectionPtr &conn, json &js, Timestamp time) { createGroup(conn, js, time); };
    msgHandlerMap_[ADD_GROUP_MSG] = [this](const TcpConnectionPtr &conn, json &js, Timestamp time) { addGroup(conn, js, time); };
    msgHandlerMap_[GROUP_CHAT_MSG] = [this](const TcpConnectionPtr &conn, json &js, Timestamp time) { groupChat(conn, js, time); };
    msgHandlerMap_[LOGINOUT_MSG] = [this](const TcpConnectionPtr &conn, json &js, Timestamp time) { loginout(conn, js, time); };
    msgHandlerMap_[PING_MSG] = [this](const TcpConnectionPtr &conn, json &js, Timestamp time) { ping(conn, js, time); };
    msgHandlerMap_[QUERY_CHAT_HISTORY_MSG] = [this](const TcpConnectionPtr &conn, json &js, Timestamp time) { queryChatHistory(conn, js, time); };
    msgHandlerMap_[FRIEND_REQUEST_MSG] = [this](const TcpConnectionPtr &conn, json &js, Timestamp time) { friendRequest(conn, js, time); };
    msgHandlerMap_[QUERY_FRIEND_REQUEST_MSG] = [this](const TcpConnectionPtr &conn, json &js, Timestamp time) { queryFriendRequest(conn, js, time); };
    msgHandlerMap_[HANDLE_FRIEND_REQUEST_MSG] = [this](const TcpConnectionPtr &conn, json &js, Timestamp time) { handleFriendRequest(conn, js, time); };

    // 初始化 Redis 连接
    {
        string paths[] = {
            CONFIG_FILE,
            CONFIG_FILE_ALT,
        };
        ifstream ifs;
        for (auto &p : paths)
        {
            ifs.open(p);
            if (ifs.is_open()) break;
        }
        json configJs;
        if (ifs.is_open())
        {
            try { ifs >> configJs; }
            catch (const std::exception& e)
            {
                LOG_WARN << "config.json 解析失败, Redis 配置使用默认值: " << e.what();
            }
        }

        // 配置按 redis 分组读取
        string redisIp = configJs["redis"].value("ip", "127.0.0.1");
        int redisPort = configJs["redis"].value("port", 6379);
        string redisPwd = configJs["redis"].value("password", "");

        if (redisClient_.connect(redisIp, redisPort, redisPwd))
        {
            redisClient_.setSubCallback([this](const string &channel, const string &message) {
                // Redis 订阅回调 (子线程)
                json js;
                try { js = json::parse(message); }
                catch (const std::exception& e)
                {
                    LOG_WARN << "Redis 订阅消息解析失败: " << e.what();
                    return;
                }
                string type = js["type"].get<string>();
                if (type == "chat")
                {
                    crossServerChat(js["original"]);
                }
                else if (type == "group_chat")
                {
                    // 传整包: 内部需要 original(用户消息) 和 src(来源服务器防自收)
                    crossServerGroupChat(js);
                }
            });
            redisClient_.subscribe("chat_msg");
            LOG_INFO << "Redis client initialized";
        }
    }
}

MsgHandler ChatService::getHandler(int msgid)
{
    auto it = msgHandlerMap_.find(msgid);
    if (it == msgHandlerMap_.end())
    {
        LOG_ERROR << "msgid " << msgid << " is not exist";
        return nullptr;
    }
    return it->second;
}

// 处理登录
void ChatService::login(const TcpConnectionPtr &conn, json &js, Timestamp time)
{
    int id = js["id"].get<int>();
    string password = js["password"];

    auto userOpt = userDao_.query(id);

    if (userOpt && verifyPassword(password, userOpt->getPassword()))
    {
        if (userOpt->getState() == "online")
        {
            // 用户已经在线，不能重复登录
            json response;
            response["msgid"] = LOGIN_MSG_ACK;
            response["errno"] = 2;
            response["errmsg"] = "该用户已经登录 请重新输入账号";
            sendMsg(conn, response.dump());
        }
        else
        {
            // 原子抢登录权 (state offline→online, DB 行锁防双登录); 抢不到说明已被他人登录
            if (!userDao_.tryLoginOnline(id))
            {
                json response;
                response["msgid"] = LOGIN_MSG_ACK;
                response["errno"] = 2;
                response["errmsg"] = "该用户已经登录 请重新输入账号";
                sendMsg(conn, response.dump());
                return;
            }

            // 登录成功，记录用户的连接信息
            {
                lock_guard<mutex> lock(connMutex_);
                userConnMap_[id] = conn;
            }

            // 同步在线状态到 Redis (TTL 90s, 心跳每30s续期)
            string key = "user_state:" + to_string(id);
            redisClient_.set(key, "online", 90);
            key = "user_server:" + to_string(id);
            redisClient_.set(key, redisClient_.getServerId(), 90);

            json response;
            response["msgid"] = LOGIN_MSG_ACK;
            response["errno"] = 0;
            response["id"] = userOpt->getId();
            response["name"] = userOpt->getName();

            // 查询离线消息
            vector<string> offlineMsgVec = offlineMsgDao_.query(id);
            if (!offlineMsgVec.empty())
            {
                response["offlinemsg"] = offlineMsgVec;
                offlineMsgDao_.remove(id);
            }

            // 查询好友信息
            vector<User> vec = friendDao_.query(id);
            if (!vec.empty())
            {
                vector<string> vec2;
                for (auto &user : vec)
                {
                    json js;
                    js["id"] = user.getId();
                    js["name"] = user.getName();
                    js["state"] = user.getState();
                    vec2.push_back(js.dump());
                }
                response["friends"] = vec2;
            }

            // 查询未读消息 (表可能不存在, 保护一下)
            try {
                auto unreadList = unreadMsgDao_.queryAll(id);
                if (!unreadList.empty())
                {
                    json unreadArr = json::array();
                    for (auto &[sid, cnt] : unreadList)
                    {
                        json item;
                        item["sessionid"] = sid;
                        item["count"] = cnt;
                        unreadArr.push_back(item);
                    }
                    response["unreadmsgs"] = unreadArr;
                }
            }
            catch (const std::exception& e)
            {
                LOG_WARN << "查询未读消息失败(已忽略): " << e.what();
            }

            // 查询待处理的好友申请数量
            try {
                int frCount = friendRequestDao_.queryPendingCount(id);
                if (frCount > 0)
                    response["friendrequests"] = frCount;
            }
            catch (const std::exception& e)
            {
                LOG_WARN << "查询好友申请数失败(已忽略): " << e.what();
            }

            string resp = response.dump();
            sendMsg(conn, resp);
        }
    }
    else
    {
        // 登录失败
        json response;
        response["msgid"] = LOGIN_MSG_ACK;
        response["errno"] = 1;
        if (userOpt) {
            response["id"] = userOpt->getId();
            response["name"] = userOpt->getName();
        }
        sendMsg(conn, response.dump());
    }
}

// 处理注册
void ChatService::reg(const TcpConnectionPtr &conn, json &js, Timestamp time)
{
    string name = js["name"];
    string password = js["password"];

    User user;
    user.setName(name);
    user.setPassword(password);

    // insert内部会做密码加密+数据库插入
    bool state = userDao_.insert(user);
    if (state)
    {
        // 注册成功
        json response;
        response["msgid"] = REG_MSG_ACK;
        response["errno"] = 0;
        response["id"] = user.getId();
        sendMsg(conn, response.dump());
    }
    else
    {
        // 注册失败
        json response;
        response["msgid"] = REG_MSG_ACK;
        response["errno"] = 1;
        sendMsg(conn, response.dump());
    }
}

// 异常退出处理
void ChatService::clientCloseException(const TcpConnectionPtr &conn)
{
    int closeUserId = -1;
    {
        lock_guard<mutex> lock(connMutex_);
        for (auto it = userConnMap_.begin(); it != userConnMap_.end(); ++it)
        {
            if (it->second == conn)
            {
                closeUserId = it->first;
                // 删除连接信息
                userConnMap_.erase(it);
                break;
            }
        }
    }
    // 锁外清理状态
    if (closeUserId != -1)
    {
        auto userOpt = userDao_.query(closeUserId);
        if (userOpt)
        {
            userOpt->setState("offline");
            userDao_.updateState(*userOpt);
        }
        redisClient_.del("user_state:" + to_string(closeUserId));
        redisClient_.del("user_server:" + to_string(closeUserId));
        {
            lock_guard<mutex> hlock(heartMutex_);
            userHeartBeat_.erase(closeUserId);
        }
    }
}

// 处理心跳
void ChatService::ping(const TcpConnectionPtr &conn, json &js, Timestamp time)
{
    int id = js["id"].get<int>();
    {
        lock_guard<mutex> lock(heartMutex_);
        userHeartBeat_[id] = ::time(nullptr);
    }
    // 续期 Redis 在线状态 key (防止 TTL 过期导致跨服消息丢失)
    redisClient_.set("user_state:" + to_string(id), "online", 90);
    redisClient_.set("user_server:" + to_string(id), redisClient_.getServerId(), 90);
}

// 扫描心跳超时连接
void ChatService::checkHeartbeat()
{
    time_t now = ::time(nullptr);
    vector<pair<int, TcpConnectionPtr>> staleConns;
    {
        lock_guard<mutex> lock(connMutex_);
        lock_guard<mutex> hlock(heartMutex_);
        for (auto &[id, conn] : userConnMap_)
        {
            auto hb = userHeartBeat_.find(id);
            if (hb != userHeartBeat_.end() && (now - hb->second) > HEARTBEAT_TIMEOUT)
            {
                staleConns.emplace_back(id, conn);
            }
        }
    }
    // 锁外执行清理, 避免 forceClose 触发 clientCloseException 死锁
    for (auto &[id, conn] : staleConns)
    {
        LOG_INFO << "Heartbeat timeout, force close user " << id;
        redisClient_.del("user_state:" + to_string(id));
        redisClient_.del("user_server:" + to_string(id));
        conn->forceClose();
        {
            lock_guard<mutex> hlock(heartMutex_);
            userHeartBeat_.erase(id);
        }
        auto userOpt = userDao_.query(id);
        if (userOpt) {
            userOpt->setState("offline");
            userDao_.updateState(*userOpt);
        }
        {
            lock_guard<mutex> lock(connMutex_);
            userConnMap_.erase(id);
        }
    }
}

// 一对一聊天
void ChatService::onChat(const TcpConnectionPtr &conn, json &js, Timestamp time)
{
    int fromid = js["fromid"].get<int>();
    int toid = js["toid"].get<int>();
    string msg = js["msg"].get<string>();

    // 永久存储消息
    messageDao_.insert(fromid, toid, "single", msg);

    bool delivered = false;
    {
        lock_guard<mutex> lock(connMutex_);
        auto it = userConnMap_.find(toid);
        if (it != userConnMap_.end())
        {
            it->second->send(js.dump() + "\r\n");
            delivered = true;
        }
    }
    if (delivered) return;

    // 本地查不到, 查 Redis 看是否在其他服务器在线
    string key = "user_server:" + to_string(toid);
    string server = redisClient_.get(key);
    if (!server.empty())
    {
        json redisMsg;
        redisMsg["type"] = "chat";
        redisMsg["original"] = js;
        redisClient_.publish("chat_msg", redisMsg.dump());
        return;
    }
    // 真离线, 存离线消息 + 记录未读
    offlineMsgDao_.insert(toid, fromid, js.dump());
    unreadMsgDao_.insertOrUpdate(toid, fromid, "single");
}

// 重置用户的状态
void ChatService::reset()
{
    userDao_.resetState();
}

// 发送好友申请
void ChatService::addFriend(const TcpConnectionPtr &conn, json &js, Timestamp time)
{
    int userid = js["id"].get<int>();
    int friendid = js["friendid"].get<int>();

    json response;
    response["msgid"] = FRIEND_REQUEST_ACK;

    // 检查目标用户是否存在
    auto userOpt = userDao_.query(friendid);
    if (!userOpt)
    {
        response["errno"] = 1;
        response["errmsg"] = "用户不存在";
        sendMsg(conn, response.dump());
        return;
    }

    // 检查是否已经是好友
    auto friends = friendDao_.query(userid);
    for (auto &f : friends)
    {
        if (f.getId() == friendid)
        {
            response["errno"] = 2;
            response["errmsg"] = "已经是好友";
            sendMsg(conn, response.dump());
            return;
        }
    }

    // 写入好友申请表
    string message = js.value("message", "");
    if (friendRequestDao_.insert(userid, friendid, message))
    {
        response["errno"] = 0;
        response["errmsg"] = "好友申请已发送";
    }
    else
    {
        response["errno"] = 3;
        response["errmsg"] = "发送失败(可能已发送过申请)";
    }
    sendMsg(conn, response.dump());
}

// 创建群组业务
void ChatService::createGroup(const TcpConnectionPtr &conn, json &js, Timestamp time)
{
    int userid = js["userid"].get<int>();
    string name = js["groupname"];
    string desc = js["groupdesc"];

    Group group(-1, name, desc);
    // 创建群组时同时记录创建者id
    if (groupDao_.createGroup(group, userid))
    {
        // 创建者自动成为群成员，角色为creator
        groupDao_.addGroup(userid, group.getId(), "creator");
    }
}

// 加入群组
void ChatService::addGroup(const TcpConnectionPtr &conn, json &js, Timestamp time)
{
    int userid = js["id"].get<int>();
    int groupid = js["groupid"].get<int>();
    groupDao_.addGroup(userid, groupid, "normal");
}

// 群组聊天业务
void ChatService::groupChat(const TcpConnectionPtr &conn, json &js, Timestamp time)
{
    int userid = js["id"].get<int>();
    int groupid = js["groupid"].get<int>();
    string msg = js["msg"].get<string>();

    // 永久存储消息
    messageDao_.insert(userid, groupid, "group", msg);

    // 查询指定组的其他成员id
    vector<int> useridVec = groupDao_.queryGroupUsers(userid, groupid);

    // ① 本地在线成员: 一次持锁同时收集连接与 id 集合, 锁外发送
    unordered_set<int> localIds;
    vector<TcpConnectionPtr> localConns;
    {
        lock_guard<mutex> lock(connMutex_);
        for (auto id : useridVec)
        {
            auto it = userConnMap_.find(id);
            if (it != userConnMap_.end())
            {
                localIds.insert(id);
                localConns.push_back(it->second);
            }
        }
    }
    string dump = js.dump();
    for (auto &c : localConns)
    {
        c->send(dump + "\r\n");
    }

    // ②③ 非本地成员: 离线成员直接写离线库; 跨服在线成员只置标志
    // publish 是广播, 一次即可覆盖所有跨服服务器, 不能按成员逐个发
    bool needForward = false;
    for (auto id : useridVec)
    {
        if (localIds.count(id)) continue;
        string server = redisClient_.get("user_server:" + to_string(id));
        if (!server.empty())
        {
            needForward = true;
        }
        else
        {
            offlineMsgDao_.insert(id, userid, dump);
            unreadMsgDao_.insertOrUpdate(id, groupid, "group");
        }
    }
    if (needForward)
    {
        json redisMsg;
        redisMsg["type"] = "group_chat";
        redisMsg["original"] = js;
        // 标注来源服务器, 接收端据此跳过自己发出的广播, 防止本地成员收到重复消息
        redisMsg["src"] = redisClient_.getServerId();
        redisClient_.publish("chat_msg", redisMsg.dump());
    }
}

// 处理退出登录
void ChatService::loginout(const TcpConnectionPtr &conn, json &js, Timestamp time)
{
    int userid = js["id"].get<int>();

    {
        lock_guard<mutex> lock(connMutex_);
        auto it = userConnMap_.find(userid);
        if (it != userConnMap_.end())
        {
            userConnMap_.erase(it);
        }
    }

    // 更新用户状态为离线
    User user;
    user.setId(userid);
    user.setState("offline");
    userDao_.updateState(user);

    // 清除 Redis 在线状态
    redisClient_.del("user_state:" + to_string(userid));
    redisClient_.del("user_server:" + to_string(userid));
}

// 跨服一对一聊天 (Redis 订阅回调调用)
void ChatService::crossServerChat(json &js)
{
    int toid = js["toid"].get<int>();
    lock_guard<mutex> lock(connMutex_);
    auto it = userConnMap_.find(toid);
    if (it != userConnMap_.end())
    {
        it->second->send(js.dump() + "\r\n");
    }
}

// 跨服群聊天 (Redis 订阅回调调用)
void ChatService::crossServerGroupChat(json &js)
{
    // 跳过自己服务器发出的广播, 否则本地在线成员会收到重复消息
    // (发送方的 groupChat 已直接投递过本地成员, 自收重发即成重复)
    if (js.value("src", "") == redisClient_.getServerId())
    {
        return;
    }

    // 恢复原始用户消息 (去掉 type/src 等服务器内部字段)
    json &original = js["original"];
    int groupid = original["groupid"].get<int>();
    int userid = original["id"].get<int>();
    vector<int> useridVec = groupDao_.queryGroupUsers(userid, groupid);

    // 本机在线成员: 锁内收集, 锁外发送
    vector<TcpConnectionPtr> localConns;
    {
        lock_guard<mutex> lock(connMutex_);
        for (auto id : useridVec)
        {
            auto it = userConnMap_.find(id);
            if (it != userConnMap_.end())
            {
                localConns.push_back(it->second);
            }
        }
    }
    string dump = original.dump();
    for (auto &c : localConns)
    {
        c->send(dump + "\r\n");
    }
}

// 查询聊天历史
void ChatService::queryChatHistory(const TcpConnectionPtr &conn, json &js, Timestamp time)
{
    int userid = js["id"].get<int>();

    json response;
    response["msgid"] = QUERY_CHAT_HISTORY_ACK;

    if (js.contains("peerid"))
    {
        // 单聊历史
        int peerid = js["peerid"].get<int>();
        int limit = js.value("limit", 50);
        if (limit < 1) limit = 1;        // 防御: 防负数/超大值导致全量历史回传
        if (limit > 200) limit = 200;
        response["history"] = messageDao_.queryHistory(userid, peerid, limit);
        response["peerid"] = peerid;
        // 清除对该会话的未读
        unreadMsgDao_.clear(userid, peerid, "single");
    }
    else if (js.contains("groupid"))
    {
        // 群聊历史
        int groupid = js["groupid"].get<int>();
        int limit = js.value("limit", 50);
        if (limit < 1) limit = 1;        // 防御: 防负数/超大值导致全量历史回传
        if (limit > 200) limit = 200;
        response["history"] = messageDao_.queryGroupHistory(groupid, limit);
        response["groupid"] = groupid;
        // 清除对该群的未读
        unreadMsgDao_.clear(userid, groupid, "group");
    }
    else
    {
        response["errno"] = 1;
        response["errmsg"] = "缺少 peerid 或 groupid";
    }

    sendMsg(conn, response.dump());
}

// 发送好友申请 (addFriend 已改为 friendRequest 逻辑, 此函数保留兼容)
void ChatService::friendRequest(const TcpConnectionPtr &conn, json &js, Timestamp time)
{
    // 复用 addFriend 的逻辑
    addFriend(conn, js, time);
}

// 查询好友申请列表
void ChatService::queryFriendRequest(const TcpConnectionPtr &conn, json &js, Timestamp time)
{
    int userid = js["id"].get<int>();

    json response;
    response["msgid"] = QUERY_FRIEND_REQUEST_ACK;
    response["errno"] = 0;
    response["requests"] = friendRequestDao_.queryPending(userid);

    sendMsg(conn, response.dump());
}

// 处理好友申请 (同意/拒绝)
void ChatService::handleFriendRequest(const TcpConnectionPtr &conn, json &js, Timestamp time)
{
    int requestid = js["requestid"].get<int>();
    bool accept = js["accept"].get<bool>();

    json response;
    response["msgid"] = HANDLE_FRIEND_REQUEST_ACK;

    if (accept)
    {
        // 查询申请信息以获取双方 id
        // 直接更新状态, 然后添加双向好友关系
        if (friendRequestDao_.updateStatus(requestid, "accepted"))
        {
            // 通过 requestid 查 fromid/toid — 需要从请求中获取
            // 但 DAO 层没有 queryById, 直接用客户端传来的 fromid
            int fromid = js["fromid"].get<int>();
            int toid = js["toid"].get<int>();
            friendDao_.insert(fromid, toid);
            friendDao_.insert(toid, fromid);
            response["errno"] = 0;
            response["errmsg"] = "已同意, 好友关系已建立";
            response["friendid"] = fromid;
        }
        else
        {
            response["errno"] = 1;
            response["errmsg"] = "操作失败";
        }
    }
    else
    {
        friendRequestDao_.updateStatus(requestid, "rejected");
        response["errno"] = 0;
        response["errmsg"] = "已拒绝";
    }

    sendMsg(conn, response.dump());
}
