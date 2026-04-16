#ifndef __MYSQL_POOL_H__
#define __MYSQL_POOL_H__

// 包含工具类，提供mysql_util等功能
#include "util.hpp"
// 包含互斥锁，用于线程安全操作
#include <mutex>
// 包含队列，用于存储数据库连接
#include <queue>
// 包含向量，可能用于扩展功能
#include <vector>
// 包含智能指针，用于管理连接池生命周期
#include <memory>
// 包含原子变量，用于线程安全的计数器
#include <atomic>
// 包含日志系统，用于记录MySQL操作
#include "logger.hpp"

/**
 * MySQL连接池类
 * 用于管理数据库连接，提供连接的获取和归还功能
 * 支持动态创建连接，自动检测连接有效性
 */
class MySQLPool {
private:
    std::string _host;           // 数据库主机地址
    std::string _username;       // 数据库用户名
    std::string _password;       // 数据库密码
    std::string _dbname;         // 数据库名称
    uint16_t _port;              // 数据库端口号
    int _max_connections;        // 最大连接数
    int _min_connections;        // 最小连接数
    std::atomic<int> _current_connections; // 当前连接数（原子变量，线程安全）
    std::queue<MYSQL*> _connection_queue;   // 连接队列，存储可用连接
    std::mutex _queue_mutex;     // 队列互斥锁，保证线程安全
    std::condition_variable _cv; // 条件变量，用于连接的等待和通知
    bool _closed;                // 连接池是否关闭的标志

public:
    /**
     * 构造函数
     * @param host 数据库主机地址
     * @param username 数据库用户名
     * @param password 数据库密码
     * @param dbname 数据库名称
     * @param port 数据库端口号，默认3306
     * @param max_connections 最大连接数，默认20
     * @param min_connections 最小连接数，默认5
     */
    MySQLPool(const std::string &host, const std::string &username, 
              const std::string &password, const std::string &dbname, 
              uint16_t port = 3306, int max_connections = 20, int min_connections = 5) 
        : _host(host), _username(username), _password(password), _dbname(dbname), 
          _port(port), _max_connections(max_connections), _min_connections(min_connections),
          _current_connections(0), _closed(false) {
        // 初始化连接池，创建最小数量的连接
        fprintf(stdout, "[MySQL] 初始化MySQL连接池，最小连接数: %d, 最大连接数: %d\n", min_connections, max_connections);
        for (int i = 0; i < _min_connections; ++i) {
            MYSQL *conn = createConnection();
            if (conn) {
                _connection_queue.push(conn);
                _current_connections++;
                fprintf(stdout, "[MySQL] 创建连接 %d/%d\n", _current_connections.load(), _min_connections);
            }
        }
        fprintf(stdout, "[MySQL] MySQL连接池初始化完成，创建了 %d 个连接\n", _current_connections.load());
    }

    /**
     * 析构函数
     * 关闭连接池，释放所有连接
     */
    ~MySQLPool() {
        close();
    }

    /**
     * 创建新的数据库连接
     * @return 返回创建的MySQL连接指针，失败返回nullptr
     */
    MYSQL* createConnection() {
        fprintf(stdout, "[MySQL] 创建新的数据库连接: host=%s, port=%d, dbname=%s\n", _host.c_str(), _port, _dbname.c_str());
        // 使用工具类创建MySQL连接
        MYSQL *conn = mysql_util::mysql_create(_host, _username, _password, _dbname, _port);
        if (conn) {
            // 设置连接字符集为utf8mb4，支持emoji等特殊字符
            mysql_set_character_set(conn, "utf8mb4");
            fprintf(stdout, "[MySQL] 数据库连接创建成功\n");
        } else {
            fprintf(stdout, "[MySQL] 数据库连接创建失败\n");
        }
        return conn;
    }

    /**
     * 获取数据库连接
     * @return 返回可用的MySQL连接指针，失败返回nullptr
     */
    MYSQL* getConnection() {
        fprintf(stdout, "[MySQL] 尝试获取数据库连接，当前连接数: %d, 队列大小: %d\n", _current_connections.load(), (int)_connection_queue.size());
        // 加锁，保证线程安全
        std::unique_lock<std::mutex> lock(_queue_mutex);
        
        // 等待直到有可用连接或连接池关闭
        _cv.wait(lock, [this]() {
            return !_connection_queue.empty() || _closed || _current_connections.load() < _max_connections;
        });

        // 如果连接池已关闭，返回nullptr
        if (_closed) {
            fprintf(stdout, "[MySQL] 连接池已关闭，无法获取连接\n");
            return nullptr;
        }

        MYSQL *conn = nullptr;
        if (!_connection_queue.empty()) {
            // 从队列中获取连接
            conn = _connection_queue.front();
            _connection_queue.pop();
            fprintf(stdout, "[MySQL] 从队列中获取连接，剩余队列大小: %d\n", (int)_connection_queue.size());
            
            // 检查连接是否有效
            if (!isConnectionValid(conn)) {
                fprintf(stdout, "[MySQL] 连接无效，创建新连接\n");
                // 销毁无效连接
                mysql_util::mysql_destroy(conn);
                // 创建新连接
                conn = createConnection();
                if (!conn) {
                    // 如果新连接创建失败，减少当前连接数
                    _current_connections--;
                    fprintf(stdout, "[MySQL] 新连接创建失败，当前连接数: %d\n", _current_connections.load());
                }
            } else {
                fprintf(stdout, "[MySQL] 获取到有效连接\n");
            }
        } else if (_current_connections.load() < _max_connections) {
            // 如果队列为空且未达到最大连接数，创建新连接
            conn = createConnection();
            if (conn) {
                // 增加当前连接数
                _current_connections++;
                fprintf(stdout, "[MySQL] 创建新连接，当前连接数: %d/%d\n", _current_connections.load(), _max_connections);
            }
        }

        if (conn) {
            fprintf(stdout, "[MySQL] 成功获取数据库连接\n");
        } else {
            fprintf(stdout, "[MySQL] 获取数据库连接失败\n");
        }
        return conn;
    }

    /**
     * 归还数据库连接
     * @param conn 要归还的MySQL连接指针
     */
    void returnConnection(MYSQL *conn) {
        // 如果连接为空，直接返回
        if (!conn) {
            fprintf(stdout, "[MySQL] 归还空连接，忽略\n");
            return;
        }

        fprintf(stdout, "[MySQL] 归还数据库连接\n");
        // 加锁，保证线程安全
        std::unique_lock<std::mutex> lock(_queue_mutex);
        // 如果连接池已关闭，销毁连接
        if (_closed) {
            fprintf(stdout, "[MySQL] 连接池已关闭，销毁连接\n");
            mysql_util::mysql_destroy(conn);
            // 减少当前连接数
            _current_connections--;
            fprintf(stdout, "[MySQL] 连接已销毁，当前连接数: %d\n", _current_connections.load());
            return;
        }

        // 将连接归还到队列
        _connection_queue.push(conn);
        fprintf(stdout, "[MySQL] 连接已归还到队列，队列大小: %d\n", (int)_connection_queue.size());
        // 通知等待线程获取连接
        _cv.notify_one();
        fprintf(stdout, "[MySQL] 通知等待线程获取连接\n");
    }

    /**
     * 检查连接是否有效
     * @param conn 要检查的MySQL连接指针
     * @return 连接有效返回true，否则返回false
     */
    bool isConnectionValid(MYSQL *conn) {
        // 如果连接为空，无效
        if (!conn) {
            fprintf(stdout, "[MySQL] 连接为空，无效\n");
            return false;
        }
        // 发送ping命令检查连接
        int result = mysql_ping(conn);
        if (result == 0) {
            fprintf(stdout, "[MySQL] 连接有效\n");
            return true;
        } else {
            fprintf(stdout, "[MySQL] 连接无效，错误码: %d\n", result);
            return false;
        }
    }

    /**
     * 关闭连接池
     * 销毁所有连接，释放资源
     */
    void close() {
        fprintf(stdout, "[MySQL] 开始关闭MySQL连接池\n");
        // 加锁，保证线程安全
        std::unique_lock<std::mutex> lock(_queue_mutex);
        // 如果连接池已经关闭，直接返回
        if (_closed) {
            fprintf(stdout, "[MySQL] 连接池已经关闭，无需重复操作\n");
            return;
        }

        // 设置连接池为关闭状态
        _closed = true;
        // 通知所有等待线程连接池已关闭
        _cv.notify_all();
        fprintf(stdout, "[MySQL] 通知所有等待线程连接池已关闭\n");

        // 销毁所有连接
        int destroyed_count = 0;
        while (!_connection_queue.empty()) {
            MYSQL *conn = _connection_queue.front();
            _connection_queue.pop();
            mysql_util::mysql_destroy(conn);
            _current_connections--;
            destroyed_count++;
        }

        fprintf(stdout, "[MySQL] MySQL连接池已关闭，销毁了 %d 个连接\n", destroyed_count);
    }

    /**
     * 获取当前连接数
     * @return 当前连接数
     */
    int getCurrentConnectionCount() {
        return _current_connections.load();
    }
};

// 连接池智能指针类型，方便管理连接池生命周期
typedef std::shared_ptr<MySQLPool> MySQLPoolPtr;

#endif