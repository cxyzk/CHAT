-- =========================================================
-- 创建数据库
-- =========================================================
CREATE DATABASE IF NOT EXISTS chatserver
DEFAULT CHARACTER SET utf8mb4;

USE chatserver;



-- =========================================================
-- 用户表
-- =========================================================
CREATE TABLE user(
    id INT PRIMARY KEY AUTO_INCREMENT,

    -- 用户名
    name VARCHAR(50) NOT NULL UNIQUE,

    -- bcrypt/argon2 哈希密码
    password VARCHAR(255) NOT NULL,

    -- 在线状态（真实生产建议 Redis 管理）
    state ENUM(
        'online',
        'offline'
    ) DEFAULT 'offline',

    -- 注册时间
    createtime DATETIME DEFAULT CURRENT_TIMESTAMP,

    INDEX idx_name(name)
);



-- =========================================================
-- 好友关系表
-- =========================================================
CREATE TABLE friend(
    userid INT NOT NULL,
    friendid INT NOT NULL,

    PRIMARY KEY(userid, friendid),

    CONSTRAINT fk_friend_user
        FOREIGN KEY(userid)
        REFERENCES user(id)
        ON DELETE CASCADE,

    CONSTRAINT fk_friend_friend
        FOREIGN KEY(friendid)
        REFERENCES user(id)
        ON DELETE CASCADE
);



-- =========================================================
-- 群组表
-- =========================================================
CREATE TABLE group_info(
    id INT PRIMARY KEY AUTO_INCREMENT,

    -- 群名称
    groupname VARCHAR(50) NOT NULL,

    -- 群简介
    groupdesc VARCHAR(200) DEFAULT '',

    -- 创建人
    creatorid INT NOT NULL,

    -- 创建时间
    createtime DATETIME DEFAULT CURRENT_TIMESTAMP,

    CONSTRAINT fk_group_creator
        FOREIGN KEY(creatorid)
        REFERENCES user(id)
        ON DELETE CASCADE,

    INDEX idx_groupname(groupname)
);



-- =========================================================
-- 群成员关系表
-- =========================================================
CREATE TABLE group_user(
    groupid INT NOT NULL,
    userid INT NOT NULL,

    -- 群成员角色
    grouprole ENUM(
        'creator',
        'admin',
        'normal'
    ) DEFAULT 'normal',

    -- 入群时间
    jointime DATETIME DEFAULT CURRENT_TIMESTAMP,

    PRIMARY KEY(groupid, userid),

    CONSTRAINT fk_groupuser_group
        FOREIGN KEY(groupid)
        REFERENCES group_info(id)
        ON DELETE CASCADE,

    CONSTRAINT fk_groupuser_user
        FOREIGN KEY(userid)
        REFERENCES user(id)
        ON DELETE CASCADE,

    INDEX idx_groupid(groupid),
    INDEX idx_userid(userid)
);



-- =========================================================
-- 聊天消息表（永久保存）
-- =========================================================
CREATE TABLE message(
    id BIGINT PRIMARY KEY AUTO_INCREMENT,

    -- 发送者
    fromid INT NOT NULL,

    -- 接收目标
    -- 单聊: userid
    -- 群聊: groupid
    toid INT NOT NULL,

    -- 消息类型
    msgtype ENUM(
        'single',
        'group'
    ) NOT NULL,

    -- 消息内容
    msg TEXT NOT NULL,

    -- 是否已读
    isread TINYINT(1) DEFAULT 0,

    -- 发送时间
    sendtime DATETIME DEFAULT CURRENT_TIMESTAMP,

    CONSTRAINT fk_message_from
        FOREIGN KEY(fromid)
        REFERENCES user(id)
        ON DELETE CASCADE,

    INDEX idx_toid(toid),
    INDEX idx_fromid(fromid),
    INDEX idx_sendtime(sendtime)
);



-- =========================================================
-- 离线消息表（临时表）
-- 用户上线后立即删除
-- =========================================================
CREATE TABLE offline_message(
    id BIGINT PRIMARY KEY AUTO_INCREMENT,

    -- 接收用户
    userid INT NOT NULL,

    -- 发送用户
    fromid INT NOT NULL,

    -- 消息类型
    msgtype ENUM(
        'single',
        'group'
    ) DEFAULT 'single',

    -- 消息内容
    message TEXT NOT NULL,

    -- 发送时间
    sendtime DATETIME DEFAULT CURRENT_TIMESTAMP,

    CONSTRAINT fk_offline_user
        FOREIGN KEY(userid)
        REFERENCES user(id)
        ON DELETE CASCADE,

    CONSTRAINT fk_offline_from
        FOREIGN KEY(fromid)
        REFERENCES user(id)
        ON DELETE CASCADE,

    INDEX idx_userid(userid)
);



-- =========================================================
-- 好友申请表
-- =========================================================
CREATE TABLE friend_request(
    id BIGINT PRIMARY KEY AUTO_INCREMENT,

    -- 申请发送者
    fromid INT NOT NULL,

    -- 申请接收者
    toid INT NOT NULL,

    -- 验证消息
    message VARCHAR(200) DEFAULT '',

    -- 状态
    status ENUM(
        'pending',
        'accepted',
        'rejected'
    ) DEFAULT 'pending',

    -- 申请时间
    createtime DATETIME DEFAULT CURRENT_TIMESTAMP,

    CONSTRAINT fk_request_from
        FOREIGN KEY(fromid)
        REFERENCES user(id)
        ON DELETE CASCADE,

    CONSTRAINT fk_request_to
        FOREIGN KEY(toid)
        REFERENCES user(id)
        ON DELETE CASCADE,

    INDEX idx_toid(toid)
);



-- =========================================================
-- 未读消息统计表
-- =========================================================
CREATE TABLE unread_message(
    userid INT NOT NULL,

    -- 会话ID
    -- 单聊: 对方userid
    -- 群聊: groupid
    sessionid INT NOT NULL,

    -- 会话类型
    sessiontype ENUM(
        'single',
        'group'
    ) NOT NULL,

    -- 未读数量
    unreadcount INT DEFAULT 0,

    PRIMARY KEY(
        userid,
        sessionid,
        sessiontype
    ),

    CONSTRAINT fk_unread_user
        FOREIGN KEY(userid)
        REFERENCES user(id)
        ON DELETE CASCADE
);