#include "connectionpool.hpp"
#include "public.hpp"
#include "json.hpp"
#include <fstream>
#include <iostream>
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
            cerr << "init connection " << i << " failed" << endl;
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
ConnectionPool* ConnectionPool::getConnectionPool()
{
    static ConnectionPool cp;
	return &cp;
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
        std::cout << "config.json 打开失败（已尝试 " CONFIG_FILE " 、 " CONFIG_FILE_ALT "）" << std::endl;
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
        std::cout << "解析 config.json 失败: " << e.what() << std::endl;
        return false;
    }

    try
    {
        ip_ = js.at("ip").get<std::string>();
        // json 是 int，成员是 unsigned short，这里做个转换
        port_ = static_cast<unsigned short>(js.at("port").get<int>());
        username_ = js.at("username").get<string>();
        password_ = js.at("password").get<string>();
        dbname_ = js.at("dbname").get<string>();
        initSize_ = js.at("initSize").get<int>();
        maxSize_ = js.at("maxSize").get<int>();
        maxIdleTime_ = js.at("maxIdleTime").get<int>();
        ConnectTimeout_ = js.at("ConnectTimeout").get<int>();
    }
    catch (const std::exception& e)
    {
       cout << "config.json 字段缺失或类型错误: " << e.what() << std::endl;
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
                cout << "连接超时!" << endl;
                return nullptr;
            }
        }
    }
    if (stop_.load())
    {
        return nullptr;
    }
    //当智能指针的引用计数为0时，析构函数会自动将连接重新放入线程池
    shared_ptr<MySQL>sp(connectionQue_.front(), [&](MySQL* pcon)
        {
            unique_lock<mutex> lock(queMutex_);
            if (stop_.load())
            {
                // 池正在退出，直接释放连接资源
                lock.unlock();
                delete pcon;
                return;
            }
            pcon->refreshAliveTime(); // 刷新一下开始空闲的起始时间
            connectionQue_.push(pcon);
            cv.notify_one();
        }
    );
    connectionQue_.pop();
    cv.notify_all();
    return sp;
}

//负责生产新的连接
void ConnectionPool::produceConnectionTask()
{
    for (;;)
    {
        if (stop_.load())
        {
            break;
        }
        while (!stop_.load() && !connectionQue_.empty())
        {
           unique_lock<mutex>lock(queMutex_);
           cv.wait(lock);//队列不为空，生产者线程进入等待状态
        }
        if (stop_.load())
        {
            break;
        }
        if (currentSize_.load() < maxSize_)
        {
            MySQL* conn = new MySQL();
            if (conn->connect(ip_, port_, username_, password_, dbname_))
            {
                connectionQue_.push(conn);
                ++currentSize_;
            } 
            else
            {
                delete conn; // 连接失败，释放资源
            }
        }
        //通知消费者线程，可以连接了
        cv.notify_all();
    }
}

void ConnectionPool::scannerConnectionTask()
{
    for (;;)
    {
        if (stop_.load())
        {
            break;
        }
        {
            // 带条件的等待: 30s 超时或 stop_ 通知
            unique_lock<mutex> lock(queMutex_);
            scannerCv_.wait_for(lock, chrono::seconds(maxIdleTime_), [this]() {
                return stop_.load();
            });
        }
        if (stop_.load())
        {
            break;
        }

        // 扫描整个队列，释放多余的连接
        unique_lock<mutex> lock(queMutex_);
        while (currentSize_.load() > initSize_)
        {
            MySQL* p = connectionQue_.front();
            if (p->getAliveeTime() >= (maxIdleTime_ * 1000))
            {
                connectionQue_.pop();
                --currentSize_;
                delete p; // 调用~MySQL()释放连接
            }
            else
            {
                break; // 队头的连接没有超过_maxIdleTime，其它连接肯定没有
            }
        }
    }
}