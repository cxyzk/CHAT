# Chat — C++ 分布式即时通讯系统

基于 muduo 网络库 + MySQL + Redis + Nginx 的终端即时通讯系统。支持注册登录、一对一聊天、好友申请/同意/拒绝、群组聊天、离线消息、未读消息计数、聊天历史查询、心跳检测，以及 Nginx TCP 负载均衡 + Redis Pub/Sub 跨服消息投递。

---

## 架构

```
                           ┌──────────────┐
                     ┌────►│ ChatServer   │◄────┐
                     │     │  127.0.0.1:6001    │
                     │     └──────┬───────┘    │
┌──────────┐  6000  │     ┌──────┴───────┐    │   SQL    ┌─────────┐
│ ChatClient├──Nginx─┤────►│    MySQL     │◄───┼──────────┤  Redis  │
│ (muduo:: │ stream │     │ 连接池(单例)  │    │  Pub/Sub │ (消息   │
│ TcpClient)│       │     └──────┬───────┘    │   KV     │  总线)  │
└──────────┘        │     ┌──────┴───────┐    │          └─────────┘
                     ├────►│ ChatServer   │◄────┘
                     │     │  127.0.0.1:6002
                     │     └──────────────┘
                     │          ...
                     │     ┌──────────────┐
                     └────►│ ChatServer   │
                           │  127.0.0.1:6003
                           └──────────────┘
```

### 组件

| 组件 | 作用 |
|------|------|
| **muduo** | 网络库 (Reactor + epoll + 线程池) |
| **MySQL** | 持久化存储 (用户/好友/群组/消息/离线/未读) |
| **Redis** | 跨服消息总线 (Pub/Sub) + 在线状态 KV |
| **Nginx** | TCP 负载均衡 (stream 模块) |

### 跨服消息流程

```
Client A (Server 1) 发消息给 Client B (Server 2)

Server 1 onChat():
  1. 查本地 userConnMap_ → 没找到 B
  2. Redis GET user_server:{B.id} → 发现 B 在 Server 2
  3. Redis PUBLISH chat_msg → 所有服务器收到
  4. 各服务器查本地 userConnMap_ → Server 2 有 B → 投递
  5. 其他服务器无此用户 → 丢弃
```

离线兜底: Redis GET 不到 user_server key → 真离线 → 写 offline_message 表 + unread_message 表.

---

## 项目结构

```
CHAT/
├── CMakeLists.txt
├── config/
│   ├── config.json          # MySQL + Redis 配置
│   └── nginx.conf           # Nginx TCP 负载均衡配置
├── include/
│   ├── public.hpp           # 消息类型枚举 + 配置路径宏
│   ├── client/
│   │   └── chatclient.hpp   # 客户端 TcpClient 封装
│   └── server/
│       ├── chatserver.hpp   # 服务器 TcpServer 封装
│       ├── chatservice.hpp  # 业务层单例 (消息分发/路由)
│       ├── password.h       # Argon2id 密码加盐哈希 (libsodium)
│       ├── model/           # 数据模型
│       │   ├── user.hpp
│       │   ├── group.hpp
│       │   └── groupuser.hpp
│       ├── dao/             # 数据访问层
│       │   ├── userdao.hpp
│       │   ├── frienddao.hpp
│       │   ├── groupdao.hpp
│       │   ├── offlinemsgdao.hpp
│       │   ├── messagedao.hpp         # 消息永久存储
│       │   ├── friendrequestdao.hpp   # 好友申请
│       │   └── unreadmsgdao.hpp       # 未读消息计数
│       ├── db/              # MySQL 连接池
│       │   ├── db.h
│       │   └── connectionpool.hpp
│       └── redis/
│           └── redisclient.hpp  # Redis Pub/Sub + KV
├── src/
│   ├── CMakeLists.txt
│   ├── server/
│   │   ├── CMakeLists.txt
│   │   ├── main.cpp
│   │   ├── ChatServer.cpp
│   │   ├── ChatService.cpp
│   │   ├── dao/
│   │   │   ├── UserDao.cpp
│   │   │   ├── FriendDao.cpp
│   │   │   ├── GroupDao.cpp
│   │   │   ├── OfflineMsgDao.cpp
│   │   │   ├── MessageDao.cpp
│   │   │   ├── FriendRequestDao.cpp
│   │   │   └── UnreadMsgDao.cpp
│   │   ├── db/
│   │   │   ├── db.cpp
│   │   │   ├── connectionpool.cpp
│   │   │   └── init.sql
│   │   └── redis/
│   │       └── RedisClient.cpp
│   └── client/
│       ├── CMakeLists.txt
│       ├── main.cpp
│       └── ChatClient.cpp
├── thirdparty/
│   └── json.hpp             # nlohmann/json
├── scripts/
│   └── start.sh             # 一键启动/停止 (single / cluster)
├── bin/                     # 编译产物
└── build/                   # CMake 构建目录
```

---

## 功能

- **注册/登录** — 密码 Argon2id 加盐哈希 (libsodium, 抗 GPU 破解), 防重复登录检测
- **一对一聊天** — 在线实时推送, 离线存 MySQL, 消息永久保存
- **好友申请** — 发送申请 → 对方查看 → 同意/拒绝, 不直接添加
- **群组** — 创建 / 加入 / 群聊天
- **离线消息** — 登录后自动拉取
- **未读消息** — 离线时收到的消息记录未读数, 登录时提示
- **聊天历史** — 按用户/群组查询历史消息记录
- **心跳检测** — 每 30s 客户端静默 ping, 服务端 30s 超时踢下线
- **断线重连** — 客户端检测断线后 3s 自动重连 + 自动重新登录
- **跨服消息** — Redis Pub/Sub + Nginx 负载均衡
- **SQL 注入防护** — 字符串参数统一走 updateStmt/queryStmt 参数化（`?` 占位 + 动态转义 + 占位符数量校验），数字走 `to_string(int)`
- **业务线程池** — handler 在独立线程池执行, 同步 DB/Redis 不阻塞 IO 事件循环（实测吞吐提升明显）
- **服务端日志** — muduo `LOG_` 统一日志, 报文脱敏（登录/注册剔除密码字段）
- **连接池** — 自动扩缩容 + 空闲回收

---

## 快速开始

### 1. 依赖

| 依赖 | 版本 | 用途 |
|------|------|------|
| CMake | ≥ 3.5 | 构建 |
| g++ | ≥ 8 (C++11) | 编译 |
| MySQL | ≥ 5.7 | 持久化 |
| Redis | ≥ 5.0 | 跨服总线 |
| muduo | latest | 网络库 |
| hiredis | latest | Redis 客户端 |
| libsodium | ≥ 1.0.18 | Argon2id 密码加盐哈希 (`apt install libsodium-dev`), 已取代 OpenSSL SHA256 |
| nginx-full | ≥ 1.24 | 负载均衡 (可选) |

### 2. 安装 muduo

```bash
git clone https://github.com/chenshuo/muduo.git
cd muduo
./build.sh -j4
cd build
sudo make install
sudo ldconfig
```

### 3. 安装 hiredis

```bash
git clone https://github.com/redis/hiredis.git
cd hiredis
make -j4
sudo make install
sudo ldconfig
```

### 4. 初始化数据库

```bash
mysql -u root -p < src/server/db/init.sql
```

这会创建 `chatserver` 数据库和所有 8 张表: `user`, `friend`, `group_info`, `group_user`, `message`, `offline_message`, `friend_request`, `unread_message`.

### 5. 配置

编辑 `config/config.json`:

```json
{
    "mysql": {
        "ip": "127.0.0.1",
        "port": 3306,
        "username": "root",
        "password": "123456",
        "dbname": "chatserver",
        "initSize": 10,
        "maxSize": 1024,
        "maxIdleTime": 60,
        "ConnectTimeout": 100
    },
    "redis": {
        "ip": "127.0.0.1",
        "port": 6379,
        "password": ""
    }
}
```

### 6. 编译

```bash
mkdir build && cd build
cmake ..
make -j$(nproc)
```

编译产物在 `bin/ChatServer` 和 `bin/ChatClient`.

### 7. 一键启动（推荐）

先启动 Redis 与 MySQL，然后：

```bash
./scripts/start.sh single     # 单机单端口 (ChatServer@6000)
./scripts/start.sh cluster    # nginx 单机多实例 (6001/6002/6003 + nginx@6000)
./scripts/start.sh status     # 查看进程状态
./scripts/start.sh stop       # 停止所有
```

启动后客户端统一连入口 6000：

```bash
./bin/ChatClient 127.0.0.1 6000   # single 直连; cluster 经 nginx 负载均衡
```

### 8. 手动运行（等价方式）

单机模式:
```bash
redis-server
./bin/ChatServer 6000
./bin/ChatClient 127.0.0.1 6000
```

多机集群 + Nginx 负载均衡:
```bash
redis-server
./bin/ChatServer 6001
./bin/ChatServer 6002
./bin/ChatServer 6003
nginx -c $(pwd)/config/nginx.conf
./bin/ChatClient 127.0.0.1 6000   # 客户端连 Nginx, 不直连后端
```

Nginx 会将连接轮询分配到 6001/6002/6003. 关闭: `./scripts/start.sh stop` 或 `nginx -s stop`.

---

## 客户端操作

### 登录/注册

```
===== 欢迎使用聊天系统 =====

1. 登录
2. 注册
3. 退出
> 1
ID: 1
密码: mypass
登录成功！

--- 未读消息 ---
  会话3: 2条未读
您有 1 条待处理的好友申请 (菜单7查看)
```

### 主菜单

```
========== 主菜单 ==========
1. 一对一聊天
2. 发送好友申请
3. 创建群组
4. 加入群组
5. 群聊天
6. 查看聊天记录
7. 查看好友申请
8. 退出登录
>
```

### 好友申请流程

```
# 用户 A 发送申请
> 2
好友ID: 2
验证消息(可为空): 我是A
[好友申请] 好友申请已发送

# 用户 B 查看申请
> 7
===== 好友申请列表 =====
  [申请#1] 来自 A(ID:1) 留言: 我是A 时间: 2025-01-01 12:00:00
========================
处理申请? 输入申请ID (0跳过): 1
1.同意 2.拒绝 > 1
对方ID: 1
[好友处理] 已同意, 好友关系已建立
```

### 查看聊天记录

```
> 6
1.单聊记录 2.群聊记录 > 1
对方ID: 2
===== 聊天记录 =====
[2025-01-01 12:00:00] 用户1: 你好
[2025-01-01 12:01:00] 用户2: 你好呀
==================
```

---

## 消息协议

JSON 格式, `\r\n` 结尾.

| msgid | 含义 | 方向 |
|-------|------|------|
| 1 | 登录请求 | C→S |
| 2 | 登录响应 | S→C |
| 3 | 注销 | C→S |
| 4 | 注册请求 | C→S |
| 5 | 注册响应 | S→C |
| 6 | 一对一聊天 | C→S↔C |
| 7 | 发送好友申请 | C→S |
| 8 | 创建群组 | C→S |
| 9 | 加入群组 | C→S |
| 10 | 群聊天 | C→S↔C |
| 11/12 | 跨服转发 | S→S (内部) |
| 13 | 心跳请求 | C→S (静默, 无响应) |
| 14 | 心跳响应 | (保留) |
| 15 | 查询聊天历史 | C→S |
| 16 | 聊天历史响应 | S→C |
| 17 | 好友申请响应 | S→C |
| 18 | 查询好友申请列表 | C→S |
| 19 | 好友申请列表响应 | S→C |
| 20 | 处理好友申请 | C→S |
| 21 | 处理结果 | S→C |

示例 — 登录响应 (含未读消息和好友申请):

```json
{
    "msgid": 2,
    "errno": 0,
    "id": 1,
    "name": "test",
    "friends": [{"id":2,"name":"alice","state":"online"}],
    "offlinemsg": ["..."],
    "unreadmsgs": [{"sessionid":3,"count":2}],
    "friendrequests": 1
}
```

---

## 技术要点

- **单例模式**: ChatService (业务层), ConnectionPool (连接池), 返回引用消除裸指针所有权歧义
- **消息分发**: `unordered_map<int, MsgHandler>` 注册 + 运行时 dispatch, handler 用 lambda 注册
- **业务线程池**: `onMessage` 仅在 IO 线程解析协议并投递, 具体业务在线程池执行, 同步 DB/Redis 不阻塞事件循环
- **优雅退出**: 信号处理器只置 `sig_atomic_t` 标志 (async-signal-safe), loop 线程每 0.2s 轮询后执行 reset + quit
- **SQL 安全**: 动态 `escape()` 消除固定缓冲溢出; `updateStmt`/`queryStmt` 校验 `?` 数量与参数一致; 失败日志不打印完整 SQL 防敏感泄露
- **客户端同步**: `condition_variable + wait_for(5s)` 阻塞等服务器响应
- **请求序号匹配**: `requestSeq_`/`responseSeq_` 防止超时后晚到的响应污染下一次请求
- **Redis 双连接**: publish 用同步连接, subscribe 用独立线程阻塞
- **心跳**: 客户端每 30s 静默 ping + 续期 Redis TTL, 服务端 15s 扫描一次, 30s 超时踢下线
- **断线重连**: 客户端检测断线后 3s 延迟重连, 自动用缓存凭据重新登录
- **连接池扫描**: 后台线程 cv.wait_for 定时回收空闲连接, 析构时立即唤醒
- **消息永久存储**: 所有聊天消息写入 message 表, 支持按用户/群组查询历史
- **未读消息**: 离线时收到的消息记录到 unread_message 表, 登录时返回, 查看历史时清除
- **好友申请**: 写入 friend_request 表, 同意后双向写入 friend 表

---

## 数据库表

| 表 | 用途 |
|---|------|
| `user` | 用户信息 + 在线状态 |
| `friend` | 好友关系 (双向) |
| `group_info` | 群组信息 |
| `group_user` | 群成员关系 |
| `message` | 消息永久存储 (单聊/群聊) |
| `offline_message` | 离线消息 (上线后删除) |
| `friend_request` | 好友申请 (pending/accepted/rejected) |
| `unread_message` | 未读消息计数 |
