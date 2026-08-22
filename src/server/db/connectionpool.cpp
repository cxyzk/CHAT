#include "connectionpool.hpp"
#include "public.hpp"
#include "json.hpp"
#include <muduo/base/Logging.h>
#include <fstream>
#include <iostream>
#include <thread>
#include <chrono>
using namespace std;
ConnectionPool::ConnectionPool()
{
    // 加载配置文件
    if (!loadConfigFile())
    {
        return;
    }
    //创建初始数量的连接
    for (int i = 0; i < initSize_; i++)
    {
        MySQL* p = new MySQL();
        if (p->connect(ip_, port_, username_, password_, dbname_))
        {
            p->refreshAliveTime();
            connectionQue_.push(p);
            ++currentSize_;
        }
        else
        {
            delete p;
            LOG_ERROR << "init connection " << i << " failed";
        }
    }
    //启动一个新的线程，作为连接生产者
    producerThread_ = thread(bind(&ConnectionPool::produceConnectionTask, this));
    // 启动一个新的定时线程，扫描超过maxIdleTime时间的空闲连接，进行对于的连接回收
    scannerThread_ = thread(std::bind(&ConnectionPool::scannerConnectionTask, this));

}

ConnectionPool::~ConnectionPool()
{
    // 通知后台线程退出，避免程序结束时仍访问已销毁的 this
    stop_.store(true);
    cv.notify_all();
    scannerCv_.notify_all();

    if (producerThread_.joinable())
    {
        producerThread_.join();
    }
    if (scannerThread_.joinable())
    {
        scannerThread_.join();
    }

    // 清理队列中未被归还/删除的连接
    unique_lock<mutex> lock(queMutex_);
    while (!connectionQue_.empty())
    {
        MySQL* p = connectionQue_.front();
        connectionQue_.pop();
        delete p;
    }
    currentSize_.store(0);
}

//获取单例对象
ConnectionPool &ConnectionPool::getConnectionPool()
{
    static ConnectionPool cp;
	return cp;
}
//加载配置文件
bool ConnectionPool::loadConfigFile()
{
    // 尝试多个常见路径（项目根目录启动 / bin/目录启动）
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
    if (!ifs.is_open())
    {
        LOG_ERROR << "config.json 打开失败（已尝试 " CONFIG_FILE " 、 " CONFIG_FILE_ALT "）";
        return false;
    }
    json js;
    try
    {
        //结构化存储这个json的配置文件到这个js
        ifs >> js;
    }
    catch (const std::exception& e)
    {
        LOG_ERROR << "解析 config.json 失败: " << e.what();
        return false;
    }

    try
    {
        // 配置按 mysql 分组读取
        ip_ = js.at("mysql").at("ip").get<std::string>();
        // json 是 int，成员是 unsigned short，这里做个转换
        port_ = static_cast<unsigned short>(js.at("mysql").at("port").get<int>());
        username_ = js.at("mysql").at("username").get<string>();
        password_ = js.at("mysql").at("password").get<string>();
        dbname_ = js.at("mysql").at("dbname").get<string>();
        initSize_ = js.at("mysql").at("initSize").get<int>();
        maxSize_ = js.at("mysql").at("maxSize").get<int>();
        maxIdleTime_ = js.at("mysql").at("maxIdleTime").get<int>();
        ConnectTimeout_ = js.at("mysql").at("ConnectTimeout").get<int>();
    }
    catch (const std::exception& e)
    {
        LOG_ERROR << "config.json 字段缺失或类型错误: " << e.what();
        return false;
    }

    return true;
}

shared_ptr<MySQL>ConnectionPool::getConnection()
{
    
    unique_lock<mutex>lock(queMutex_);
    while(connectionQue_.empty() && !stop_.load())
    {
        //等待空闲连接
        if (cv_status::timeout == cv.wait_for(lock, chrono::milliseconds(ConnectTimeout_)))
        {
            if (connectionQue_.empty())
            {
                LOG_WARN << "连接超时!";
                return nullptr;
            }
        }
    }
    if (stop_.load())
    {
        return nullptr;
    }
    //当智能指针的引用计数为0时，析构函数会自动将连接重新放入线程池
    shared_ptr<MySQL>sp(connectionQue_.front(), [this](MySQL* pcon)
        {
            if (stop_.load())
            {
                // 池正在退出, 直接释放, 不回队列
                delete pcon;
                return;
            }
            unique_lock<mutex> lock(queMutex_);
            if (stop_.load())
            {
                lock.unlock();
                delete pcon;
                return;
            }
            pcon->refreshAliveTime();
            connectionQue_.push(pcon);
            cv.notify_one();
        }
    );
    connectionQue_.pop();
    cv.notify_one();  // 唤醒一个等待者 (生产者或消费者)
    return sp;
}

//负责生产新的连接
void ConnectionPool::produceConnectionTask()
{
    for (;;)
    {
        unique_lock<mutex> lock(queMutex_);
        // 等待: 队列为空 且 还能扩连接 时才唤醒
        cv.wait(lock, [this]() {
            return stop_.load()
                || (connectionQue_.empty() && currentSize_.load() < maxSize_);
        });
        lock.unlock();

        if (stop_.load()) break;

        // 此时一定满足: 队列空 && currentSize_ < maxSize_
        MySQL* conn = new MySQL();
        if (conn->connect(ip_, port_, username_, password_, dbname_))
        {
            lock.lock();
            connectionQue_.push(conn);
            ++currentSize_;
            lock.unlock();
            cv.notify_one();
            // 锁外打日志; 补连频繁出现说明并发需求接近队列水位
            LOG_INFO << "ConnectionPool 补充连接成功, 当前连接数 " << currentSize_.load();
        }
        else
        {
            delete conn;
            // DB 不可用时避免忙循环空转: 退避 500ms 再重试
            // (具体失败原因见 MySQL::connect 的 LOG_ERROR)
            LOG_WARN << "ConnectionPool 生产者建连失败, 500ms 后重试";
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
        }
    }
}

void ConnectionPool::scannerConnectionTask()
{
    for (;;)
    {
        if (stop_.load()) break;

        // 等待 maxIdleTime 或被 stop 通知唤醒
        {
            unique_lock<mutex> lock(queMutex_);
            scannerCv_.wait_for(lock, chrono::seconds(maxIdleTime_), [this]() {
                return stop_.load();
            });
        }
        if (stop_.load()) break;

        // 持锁扫描, 避免读到不一致的 aliveTime
        unique_lock<mutex> lock(queMutex_);
        while (!connectionQue_.empty() && currentSize_.load() > initSize_)
        {
            MySQL* p = connectionQue_.front();
            if (p->getAliveeTime() >= (maxIdleTime_ * CLOCKS_PER_SEC))
            {
                connectionQue_.pop();
                --currentSize_;
                lock.unlock();
                delete p;         // 释放连接 (可能耗时, 不持锁)
                lock.lock();
            }
            else
            {
                break; // 队头连接未超时, 后面的更新, 直接退出
            }
        }
    }
}