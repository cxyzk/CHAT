#ifndef PUBLIC_HPP
#define PUBLIC_HPP
/*
server和client都要用到的公共文件
*/

// 配置文件路径
#define CONFIG_FILE "config/config.json"
#define CONFIG_FILE_ALT "../config/config.json"
enum
{
    LOGIN_MSG = 1,   // 登陆消息
    LOGIN_MSG_ACK,   // 登录响应消息
    LOGINOUT_MSG, // 注销消息
    REG_MSG,         // 注册消息
    REG_MSG_ACK,     // 注册响应消息

    ONE_CHAT_MSG,    // 一对一聊天消息
    ADD_FRIEND_MSG, // 添加好友消息

    CREATE_GROUP_MSG, // 创建群组
    ADD_GROUP_MSG, // 加入群组
    GROUP_CHAT_MSG, // 群聊天

    REDIS_CHAT_MSG,      // 跨服一对一聊天转发
    REDIS_GROUP_MSG,     // 跨服群聊天转发

    PING_MSG,            // 心跳请求
    PONG_MSG,            // 心跳响应

    QUERY_CHAT_HISTORY_MSG,      // 查询聊天历史 (C->S)
    QUERY_CHAT_HISTORY_ACK,      // 聊天历史响应 (S->C)

    FRIEND_REQUEST_MSG,          // 发送好友申请 (C->S)
    FRIEND_REQUEST_ACK,          // 好友申请响应 (S->C)
    QUERY_FRIEND_REQUEST_MSG,    // 查询好友申请列表 (C->S)
    QUERY_FRIEND_REQUEST_ACK,    // 好友申请列表响应 (S->C)
    HANDLE_FRIEND_REQUEST_MSG,   // 处理好友申请: 同意/拒绝 (C->S)
    HANDLE_FRIEND_REQUEST_ACK,   // 处理结果 (S->C)
};
#endif