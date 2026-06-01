#ifndef CONNECTIONPOOL_H
#define CONNECTIONPOOL_H
#include<string>
#include<queue>
#include"db.h"
#include<mutex>
#include<memory>
#include "json.hpp"
#include<functional>
#include  <thread>
#include <atomic>
#include <condition_variable>
using json = nlohmann::json;

class ConnectionPool
{
public:
	//获取连接池 单例模式
	static ConnectionPool* getConnectionPool();
	~ConnectionPool();
	//生产新的连接
	void produceConnectionTask();
	//给外部提供一个接口,接入连接池的空闲连接
	std::shared_ptr<MySQL>getConnection();
	//回收超过最大空闲时间的空闲连接
	void scannerConnectionTask();

private:
	ConnectionPool();
	bool loadConfigFile();
	std::string ip_;//ip地址
	unsigned short port_;//端口号
	std::string username_;//mysql的用户名
	std::string password_;//mysql的用户密码
	std::string dbname_;  //连接的数据库
	int initSize_; //连接池的初始连接量
	int maxSize_;  //连接池的最大连接量
	int maxIdleTime_;//连接池的最大空闲时间
	int ConnectTimeout_; //连接超时时间
	std::queue<MySQL*>connectionQue_; //存储mysql连接的对列 存储的是空闲的连接
	std::atomic<int>currentSize_{0};//当前的线程池的总数量 包括这个空闲的和非空闲的 默认设置了10个 随着线程的增加自动增多
	std::mutex queMutex_;  //维护队列线程安全的互斥锁
	std::condition_variable cv;//设置条件变量,用于连接生产线程和消费线程的通信
	std::condition_variable scannerCv_;// 扫描线程专用, 关闭时立即唤醒

	// 用于优雅退出后台线程，避免程序结束时访问已析构对象
	std::atomic<bool> stop_{false};
	std::thread producerThread_;
	std::thread scannerThread_;
};
#endif