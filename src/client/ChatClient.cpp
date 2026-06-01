#include "chatclient.hpp"
using namespace std;

ChatClient::ChatClient(EventLoop *loop,
                       const InetAddress &serverAddr,
                       const string &nameArg)
    : client_(loop, serverAddr, nameArg),
      loop_(loop)
{
    client_.setConnectionCallback(bind(&ChatClient::onConnection, this, _1));
    client_.setMessageCallback(bind(&ChatClient::onMessage, this, _1, _2, _3));
}

ChatClient::~ChatClient()
{
    if (conn_)
    {
        conn_->shutdown();
    }
}

void ChatClient::connect()
{
    client_.connect();
}

void ChatClient::onConnection(const TcpConnectionPtr &conn)
{
    if (conn->connected())
    {
        {
            lock_guard<mutex> lock(mutex_);
            conn_ = conn;
        }
        cout << "已连接到服务器！" << endl;

        // 自动重连后自动登录
        if (autoReconnect_ && cachedId_ != -1 && currentUserId_ == -1)
        {
            isAutoLoginAttempt_ = true;
            json js;
            js["msgid"] = LOGIN_MSG;
            js["id"] = cachedId_;
            js["password"] = cachedPassword_;
            sendRequest(js);
        }
    }
    else
    {
        cout << "服务器连接已断开！正在重连..." << endl;
        {
            lock_guard<mutex> lock(mutex_);
            conn_.reset();
        }
        currentUserId_ = -1;
        // 3秒后自动重连
        loop_->runAfter(3.0, [this]() { client_.connect(); });
    }
}

void ChatClient::onMessage(const TcpConnectionPtr &conn, Buffer *buf, Timestamp time)
{
    // 逐条解析 CRLF 分隔的 JSON 消息, 防止粘包
    const char *crlf;
    while ((crlf = buf->findCRLF()))
    {
        string msg(buf->peek(), crlf);
        buf->retrieveUntil(crlf + 2);

        json js;
        try
        {
            js = json::parse(msg);
        }
        catch (...)
        {
            cout << "\n[无法解析的消息]: " << msg << endl;
            continue;
        }

        int msgid = js["msgid"].get<int>();

        if (msgid == LOGIN_MSG_ACK || msgid == REG_MSG_ACK)
        {
            // 登录/注册响应，唤醒同步等待的线程
            lock_guard<mutex> lock(mutex_);
            responseErrno_ = js["errno"].get<int>();
            if (responseErrno_ == 0)
            {
                currentUserId_ = js["id"].get<int>();
                if (msgid == LOGIN_MSG_ACK && isAutoLoginAttempt_)
                {
                    isAutoLoginAttempt_ = false;
                    reconnected_ = true;
                }
                // 收集登录附加信息
                if (msgid == LOGIN_MSG_ACK)
                {
                    loginInfo_ = js.dump();
                }
            }
            else if (msgid == LOGIN_MSG_ACK && isAutoLoginAttempt_)
            {
                isAutoLoginAttempt_ = false;
            }
            responseSeq_ = requestSeq_;
            cv_.notify_one();
        }
        else if (msgid == ONE_CHAT_MSG)
        {
            cout << "\n[来自 " << js["fromid"].get<int>() << "]: " << js["msg"].get<string>() << endl;
            cout << "> " << flush;
        }
        else if (msgid == GROUP_CHAT_MSG)
        {
            cout << "\n[群 " << js["groupid"].get<int>()
                 << " 来自 " << js["id"].get<int>() << "]: "
                 << js["msg"].get<string>() << endl;
            cout << "> " << flush;
        }
        else if (msgid == QUERY_CHAT_HISTORY_ACK)
        {
            cout << "\n===== 聊天记录 =====" << endl;
            if (js.contains("history") && js["history"].is_array())
            {
                for (auto &item : js["history"])
                {
                    string sendtime = item.value("sendtime", "");
                    int fromid = item.value("fromid", 0);
                    string msg = item.value("msg", "");
                    if (item.contains("groupid"))
                        cout << "[" << sendtime << "] 用户" << fromid << ": " << msg << endl;
                    else
                        cout << "[" << sendtime << "] 用户" << fromid << ": " << msg << endl;
                }
                if (js["history"].empty()) cout << "(无记录)" << endl;
            }
            cout << "==================" << endl;
            cout << "> " << flush;
        }
        else if (msgid == FRIEND_REQUEST_ACK)
        {
            cout << "\n[好友申请] " << js.value("errmsg", "") << endl;
            cout << "> " << flush;
        }
        else if (msgid == QUERY_FRIEND_REQUEST_ACK)
        {
            cout << "\n===== 好友申请列表 =====" << endl;
            if (js.contains("requests") && js["requests"].is_array())
            {
                for (auto &item : js["requests"])
                {
                    cout << "  [申请#" << item["requestid"].get<int>()
                         << "] 来自 " << item["fromname"].get<string>()
                         << "(ID:" << item["fromid"].get<int>() << ")"
                         << " 留言: " << item.value("message", "")
                         << " 时间: " << item.value("createtime", "") << endl;
                }
                if (js["requests"].empty()) cout << "  (无待处理申请)" << endl;
            }
            cout << "========================" << endl;
            cout << "> " << flush;
        }
        else if (msgid == HANDLE_FRIEND_REQUEST_ACK)
        {
            cout << "\n[好友处理] " << js.value("errmsg", "") << endl;
            cout << "> " << flush;
        }
        else
        {
            cout << "\n[服务器消息]: " << js.dump() << endl;
        }
    }
}

void ChatClient::sendRequest(const json &data)
{
    TcpConnectionPtr conn;
    {
        lock_guard<mutex> lock(mutex_);
        conn = conn_;
        requestSeq_++;
    }
    if (conn)
    {
        string out = data.dump()+"\r\n";
        conn->send(out);
    }
    else
    {
        cout << "\n[未连接到服务器]" << endl;
    }
}

int ChatClient::waitResponse()
{
    uint64_t mySeq;
    {
        lock_guard<mutex> lock(mutex_);
        mySeq = requestSeq_;
    }

    unique_lock<mutex> lock(mutex_);
    if (cv_.wait_for(lock, chrono::seconds(5), [this, mySeq] { return responseSeq_ == mySeq; }))
    {
        return responseErrno_;
    }
    return -1;
}

bool ChatClient::consumeReconnected()
{
    lock_guard<mutex> lock(mutex_);
    bool ret = reconnected_;
    reconnected_ = false;
    return ret;
}

string ChatClient::consumeLoginInfo()
{
    lock_guard<mutex> lock(mutex_);
    string ret = std::move(loginInfo_);
    loginInfo_.clear();
    return ret;
}

int ChatClient::login(int id, const string &password)
{
    json js;
    js["msgid"] = LOGIN_MSG;
    js["id"] = id;
    js["password"] = password;
    sendRequest(js);
    int ret = waitResponse();
    if (ret == 0)
    {
        cachedId_ = id;
        cachedPassword_ = password;
        autoReconnect_ = true;
    }
    return ret;
}

int ChatClient::reg(const string &name, const string &password)
{
    json js;
    js["msgid"] = REG_MSG;
    js["name"] = name;
    js["password"] = password;
    sendRequest(js);
    return waitResponse();
}

void ChatClient::oneChat(int fromid, int toid, const string &message)
{
    json js;
    js["msgid"] = ONE_CHAT_MSG;
    js["fromid"] = fromid;
    js["toid"] = toid;
    js["msg"] = message;
    sendRequest(js);
}

void ChatClient::addFriend(int userid, int friendid, const string &message)
{
    json js;
    js["msgid"] = ADD_FRIEND_MSG;
    js["id"] = userid;
    js["friendid"] = friendid;
    if (!message.empty()) js["message"] = message;
    sendRequest(js);
}

void ChatClient::createGroup(int userid, const string &groupname, const string &groupdesc)
{
    json js;
    js["msgid"] = CREATE_GROUP_MSG;
    js["userid"] = userid;
    js["groupname"] = groupname;
    js["groupdesc"] = groupdesc;
    sendRequest(js);
}

void ChatClient::addGroup(int userid, int groupid)
{
    json js;
    js["msgid"] = ADD_GROUP_MSG;
    js["id"] = userid;
    js["groupid"] = groupid;
    sendRequest(js);
}

void ChatClient::groupChat(int userid, int groupid, const string &message)
{
    json js;
    js["msgid"] = GROUP_CHAT_MSG;
    js["id"] = userid;
    js["groupid"] = groupid;
    js["msg"] = message;
    sendRequest(js);
}

void ChatClient::loginout(int userid)
{
    json js;
    js["msgid"] = LOGINOUT_MSG;
    js["id"] = userid;
    sendRequest(js);
}

void ChatClient::ping()
{
    if (currentUserId_ == -1) return;
    json js;
    js["msgid"] = PING_MSG;
    js["id"] = currentUserId_;
    sendRequest(js);
}

void ChatClient::queryChatHistory(int userid, int peerid, int limit)
{
    json js;
    js["msgid"] = QUERY_CHAT_HISTORY_MSG;
    js["id"] = userid;
    js["peerid"] = peerid;
    js["limit"] = limit;
    sendRequest(js);
}

void ChatClient::queryGroupHistory(int userid, int groupid, int limit)
{
    json js;
    js["msgid"] = QUERY_CHAT_HISTORY_MSG;
    js["id"] = userid;
    js["groupid"] = groupid;
    js["limit"] = limit;
    sendRequest(js);
}

void ChatClient::queryFriendRequest(int userid)
{
    json js;
    js["msgid"] = QUERY_FRIEND_REQUEST_MSG;
    js["id"] = userid;
    sendRequest(js);
}

void ChatClient::handleFriendRequest(int requestid, int fromid, int toid, bool accept)
{
    json js;
    js["msgid"] = HANDLE_FRIEND_REQUEST_MSG;
    js["requestid"] = requestid;
    js["fromid"] = fromid;
    js["toid"] = toid;
    js["accept"] = accept;
    sendRequest(js);
}
