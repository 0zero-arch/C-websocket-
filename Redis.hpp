// 使用redis优化内存数据库访问速度
#ifndef __M_REDIS_H__
#define __M_REDIS_H__

#include <sw/redis++/redis++.h>
#include <iostream>
#include <string>
#include <vector>
#include <unordered_map>
#include <chrono>
#include <mutex>
#include "logger.hpp"
#include <ctime>

class redis_client
{
private:
    std::unique_ptr<sw::redis::Redis> _redis; // Redis连接对象
    std::string _host;             // 主机地址
    int _port;                     // 端口
    std::string _password;         // 密码
    int _db;                       // 数据库编号
    std::mutex _mutex;             // 互斥锁
public:
    // 构造函数，支持多种连接方式
    redis_client(const std::string &host = "127.0.0.1",
                 int port = 6379,
                 const std::string &password = "",
                 int db = 0)
        : _host(host), _port(port), _password(password), _db(db)
    {
        connect();
    }
    ~redis_client()
    {
        disconnect();
    }
    // 连接redis服务器
    bool connect()
    {
        try
        {
            std::string uri;
            if (_password.empty())
            {
                uri = "tcp://" + _host + ":" + std::to_string(_port) + "/" + std::to_string(_db);
            }
            else
            {
                uri = "tcp://:" + _password + "@" + _host + ":" + std::to_string(_port) + "/" + std::to_string(_db);
            }
            _redis = std::make_unique<sw::redis::Redis>(uri);

            // 测试连接
            _redis->ping();
            DLOG("Redis连接成功: %s", uri.c_str());
            return true;
        }
        catch (const sw::redis::Error &e)
        {
            ELOG("Redis连接失败:%s", e.what());
            return false;
        }
    }
    void disconnect()
    {
        // 恢复 Redis 客户端实例到初始连接状态
        _redis.reset();
    }
    bool reconnect()
    {
        disconnect();
        return connect();
    }
    // 基础命令的封装...
    // 设置字符串键值对
    bool set(const std::string &key, const std::string &value)
    {
        try
        {
            std::unique_lock<std::mutex> lock(_mutex);
            _redis->set(key, value);
            return true;
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("set键值对失败! ");
            return false;
        }
    }
    // 设置带过期时间的键值对
    bool set_expired(const std::string &key, const std::string &value, long long seconds)
    {
        try
        {
            std::unique_lock<std::mutex> lock(_mutex);
            _redis->setex(key, std::chrono::seconds(seconds), value);
            return true;
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("set_expired %s 键值对失败:%s ", key.c_str(), e.what());
            return false;
        }
    }
    // 获取字符串值
    // optional是c++17新增的容器，可以有值也可以没有
    std::optional<std::string> get(const std::string &key)
    {
        try
        {
            std::unique_lock<std::mutex> lock(_mutex);
            return _redis->get(key);
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("get %s 失败: %s", key.c_str(), e.what());
            return std::nullopt;
        }
    }
    // 删除键
    long long del(const std::string &key)
    {
        try
        {
            {
                std::unique_lock<std::mutex> _lock(_mutex);
                return _redis->del(key);
            }
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("删除键失败! ");
            return 0;
        }
    }
    // 批量删除
    long long del(const std::vector<std::string> &keys)
    {
        try
        {
            std::unique_lock<std::mutex> lock(_mutex);
            return _redis->del(keys.begin(), keys.end());
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("批量删除失败! ");
            return 0;
        }
    }
    // 判断键是否存在
    bool exists(const std::string &key)
    {
        try
        {
            std::unique_lock<std::mutex> lock(_mutex);
            return _redis->exists(key) > 0;
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("%s不存在! ", key.c_str());
            return false;
        }
    }
    // 设置过期时间
    bool expire(const std::string &key, long long seconds)
    {
        try
        {
            std::unique_lock<std::mutex> lock(_mutex);
            return _redis->expire(key, std::chrono::seconds(seconds));
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("EXPIRE %s 失败! ", key.c_str());
            return false;
        }
    }
    // 查看剩余时间
    long long ttl(const std::string &key)
    {
        try
        {
            std::lock_guard<std::mutex> lock(_mutex);
            return _redis->ttl(key);
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("TTL %s 失败: %s", key.c_str(), e.what());
            return -2;
        }
    }

    // ==================== Hash操作 ====================

    // 设置Hash字段
    bool hset(const std::string &key, const std::string &field, const std::string &value)
    {
        try
        {
            std::lock_guard<std::mutex> lock(_mutex);
            _redis->hset(key, field, value);
            return true;
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("HSET %s %s 失败: %s", key.c_str(), field.c_str(), e.what());
            return false;
        }
    }

    // 批量设置Hash字段
    bool hmset(const std::string &key, const std::unordered_map<std::string, std::string> &map)
    {
        try
        {
            std::lock_guard<std::mutex> lock(_mutex);
            _redis->hmset(key, map.begin(), map.end());
            return true;
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("HMSET %s 失败: %s", key.c_str(), e.what());
            return false;
        }
    }

    // 获取Hash字段
    std::optional<std::string> hget(const std::string &key, const std::string &field)
    {
        try
        {
            std::lock_guard<std::mutex> lock(_mutex);
            return _redis->hget(key, field);
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("HGET %s %s 失败: %s", key.c_str(), field.c_str(), e.what());
            return std::nullopt;
        }
    }

    // 获取整个Hash
    std::unordered_map<std::string, std::string> hgetall(const std::string &key)
    {
        std::unordered_map<std::string, std::string> result;
        try
        {
            std::lock_guard<std::mutex> lock(_mutex);
            DLOG("第一次加锁! ");
            _redis->hgetall(key, std::inserter(result, result.begin()));
            DLOG("第一次解锁! ");
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("HGETALL %s 失败: %s", key.c_str(), e.what());
        }
        return result;
    }

    // 获取所有字段
    std::vector<std::string> hkeys(const std::string &key)
    {
        std::vector<std::string> result;
        try
        {
            std::lock_guard<std::mutex> lock(_mutex);
            _redis->hkeys(key, std::back_inserter(result));
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("HKEYS %s 失败: %s", key.c_str(), e.what());
        }
        return result;
    }

    // 删除Hash字段
    long long hdel(const std::string &key, const std::string &field)
    {
        try
        {
            std::lock_guard<std::mutex> lock(_mutex);
            return _redis->hdel(key, field);
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("HDEL %s %s 失败: %s", key.c_str(), field.c_str(), e.what());
            return 0;
        }
    }

    // Hash字段是否存在
    bool hexists(const std::string &key, const std::string &field)
    {
        try
        {
            std::lock_guard<std::mutex> lock(_mutex);
            return _redis->hexists(key, field);
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("HEXISTS %s %s 失败: %s", key.c_str(), field.c_str(), e.what());
            return false;
        }
    }

    // Hash字段自增
    long long hincrby(const std::string &key, const std::string &field, long long increment)
    {
        try
        {
            std::lock_guard<std::mutex> lock(_mutex);
            return _redis->hincrby(key, field, increment);
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("HINCRBY %s %s 失败: %s", key.c_str(), field.c_str(), e.what());
            return 0;
        }
    }

    // ==================== Set操作 ====================

    // 添加集合元素
    // key 是集合的名字（容器），member 是集合里的元素（内容）。
    long long sadd(const std::string &key, const std::string &member)
    {
        try
        {
            std::lock_guard<std::mutex> lock(_mutex);
            return _redis->sadd(key, member);
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("SADD %s %s 失败: %s", key.c_str(), member.c_str(), e.what());
            return 0;
        }
    }

    // 批量添加
    long long sadd(const std::string &key, const std::vector<std::string> &members)
    {
        try
        {
            std::lock_guard<std::mutex> lock(_mutex);
            return _redis->sadd(key, members.begin(), members.end());
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("批量SADD %s 失败: %s", key.c_str(), e.what());
            return 0;
        }
    }

    // 获取所有成员
    std::vector<std::string> smembers(const std::string &key)
    {
        std::vector<std::string> result;
        try
        {
            std::lock_guard<std::mutex> lock(_mutex);
            _redis->smembers(key, std::back_inserter(result));
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("SMEMBERS %s 失败: %s", key.c_str(), e.what());
        }
        return result;
    }

    // 判断是否是成员
    bool sismember(const std::string &key, const std::string &member)
    {
        try
        {
            std::lock_guard<std::mutex> lock(_mutex);
            return _redis->sismember(key, member);
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("SISMEMBER %s %s 失败: %s", key.c_str(), member.c_str(), e.what());
            return false;
        }
    }

    // 获取集合大小
    long long scard(const std::string &key)
    {
        try
        {
            std::lock_guard<std::mutex> lock(_mutex);
            return _redis->scard(key);
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("SCARD %s 失败: %s", key.c_str(), e.what());
            return 0;
        }
    }

    // 移除集合元素
    long long srem(const std::string &key, const std::string &member)
    {
        try
        {
            std::lock_guard<std::mutex> lock(_mutex);
            return _redis->srem(key, member);
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("SREM %s %s 失败: %s", key.c_str(), member.c_str(), e.what());
            return 0;
        }
    }

    // ==================== Sorted Set操作 ====================

    // 添加有序集合元素
    bool zadd(const std::string &key, const std::string &member, double score)
    {
        try
        {
            std::lock_guard<std::mutex> lock(_mutex);
            _redis->zadd(key, member, score);
            return true;
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("ZADD %s %s 失败: %s", key.c_str(), member.c_str(), e.what());
            return false;
        }
    }

    // // 获取分数范围内的成员（从低到高）
    // // 修正后的代码
    // std::vector<std::string> zrangebyscore(const std::string &key,
    //                                        double min, double max,
    //                                        bool include_min = true,
    //                                        bool include_max = true)
    // {
    //     std::vector<std::string> result;
    //     std::string min_str, max_str;

    //     try
    //     {
    //         std::lock_guard<std::mutex> lock(_mutex);

    //         min_str = std::to_string(min);
    //         max_str = std::to_string(max);

    //         // 注意：由于BoundedInterval的type同时控制两个边界
    //         // 我们需要根据include_min和include_max来决定使用哪个type
    //         sw::redis::BoundType type;
    //         if (include_min && include_max)
    //         {
    //             type = sw::redis::BoundType::CLOSED; // 都包含
    //         }
    //         else if (!include_min && !include_max)
    //         {
    //             type = sw::redis::BoundType::OPEN; // 都不包含
    //         }
    //         else
    //         {
    //             // 如果一个是包含一个是不包含，BoundedInterval无法直接支持
    //             // 需要特殊处理
    //             DLOG("BoundedInterval 不支持混合边界，将使用字符串方式");
    //             // 回退到字符串方式
    //             std::string min_str_cmd = include_min ? min_str : "(" + min_str;
    //             std::string max_str_cmd = include_max ? max_str : "(" + max_str;
    //             auto interval = std::make_pair(min_str_cmd, max_str_cmd);
    //             _redis->zrangebyscore(key, interval, std::back_inserter(result));
    //             return result;
    //         }

    //         auto interval = sw::redis::BoundedInterval<double>(min, max, type);
    //         _redis->zrangebyscore(key, interval, std::back_inserter(result));
    //     }
    //     catch (const sw::redis::Error &e)
    //     {
    //         DLOG("ZRANGEBYSCORE %s [%s,%s] 失败: %s",
    //                 key.c_str(), min_str.c_str(), max_str.c_str(), e.what());
    //     }
    //     return result;
    // }

    // 获取排名（从高到低）
    std::optional<long long> zrevrank(const std::string &key, const std::string &member)
    {
        try
        {
            std::lock_guard<std::mutex> lock(_mutex);
            return _redis->zrevrank(key, member);
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("ZREVRANK %s %s 失败: %s", key.c_str(), member.c_str(), e.what());
            return std::nullopt;
        }
    }

    // 获取分数
    std::optional<double> zscore(const std::string &key, const std::string &member)
    {
        try
        {
            std::lock_guard<std::mutex> lock(_mutex);
            return _redis->zscore(key, member);
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("ZSCORE %s %s 失败: %s", key.c_str(), member.c_str(), e.what());
            return std::nullopt;
        }
    }

    // 增加分数
    double zincrby(const std::string &key, const std::string &member, double increment)
    {
        try
        {
            std::lock_guard<std::mutex> lock(_mutex);
            return _redis->zincrby(key, increment, member);
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("ZINCRBY %s %s 失败: %s", key.c_str(), member.c_str(), e.what());
            return 0;
        }
    }

    // 移除成员
    long long zrem(const std::string &key, const std::string &member)
    {
        try
        {
            std::lock_guard<std::mutex> lock(_mutex);
            return _redis->zrem(key, member);
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("ZREM %s %s 失败: %s", key.c_str(), member.c_str(), e.what());
            return 0;
        }
    }

    // ==================== 五子棋项目专用接口 ====================

    /**
     * 用户相关接口
     */

    // 缓存用户信息
    bool cache_user_info(uint64_t uid, const std::unordered_map<std::string, std::string> &info)
    {
        std::string key = "user:info:" + std::to_string(uid);
        bool ret = hmset(key, info);
        if (ret)
        {
            expire(key, 3600); // 1小时过期
        }
        return ret;
    }

    // 获取用户信息
    std::unordered_map<std::string, std::string> get_user_info(uint64_t uid)
    {
        std::string key = "user:info:" + std::to_string(uid);
        //在这里卡住了
        DLOG("进入了get_user_info");
        return hgetall(key);
    }

    // 更新用户积分
    bool update_user_score(uint64_t uid, int score_change)
    {
        std::string key = "user:info:" + std::to_string(uid);
        std::string field = "score";

        auto score_str = hget(key, field);
        if (!score_str)
        {
            return false;
        }

        int new_score = std::stoi(*score_str) + score_change;
        return hset(key, field, std::to_string(new_score));
    }

    /**
     * 在线状态管理接口
     */

    // 用户进入大厅
    bool user_enter_hall(uint64_t uid)
    {
        std::string key = "online:hall";
        DLOG("用户进入大厅redis 记录成功!");
        return sadd(key, std::to_string(uid)) > 0;
    }

    // 用户离开大厅
    bool user_exit_hall(uint64_t uid)
    {
        std::string key = "online:hall";
        return srem(key, std::to_string(uid)) > 0;
    }

    // 用户是否在大厅
    bool user_in_hall(uint64_t uid)
    {
        std::string key = "online:hall";
        return sismember(key, std::to_string(uid));
    }

    // 获取大厅在线人数
    long long get_hall_user_count()
    {
        std::string key = "online:hall";
        return scard(key);
    }

    // 用户进入房间
    bool user_enter_room(uint64_t room_id, uint64_t uid)
    {
        std::string key = "online:room:" + std::to_string(room_id);
        return sadd(key, std::to_string(uid)) > 0;
    }

    // 用户离开房间
    bool user_exit_room(uint64_t room_id, uint64_t uid)
    {
        std::string key = "online:room:" + std::to_string(room_id);
        return srem(key, std::to_string(uid)) > 0;
    }

    // 获取房间内所有用户
    std::vector<uint64_t> get_room_users(uint64_t room_id)
    {
        std::string key = "online:room:" + std::to_string(room_id);
        auto members = smembers(key);
        std::vector<uint64_t> result;
        for (const auto &m : members)
        {
            result.push_back(std::stoull(m));
        }
        return result;
    }

    // 获取房间在线人数
    long long get_room_user_count(uint64_t room_id)
    {
        std::string key = "online:room:" + std::to_string(room_id);
        return scard(key);
    }

    /**
     * 房间管理接口
     */

    // 创建房间
    bool create_room(uint64_t room_id, uint64_t white_uid, uint64_t black_uid)
    {
        std::string key = "room:" + std::to_string(room_id) + ":info";
        std::unordered_map<std::string, std::string> info;
        info["white_id"] = std::to_string(white_uid);
        info["black_id"] = std::to_string(black_uid);
        info["status"] = "playing";
        info["create_time"] = std::to_string(time(nullptr));

        bool ret = hmset(key, info);
        if (ret)
        {
            expire(key, 7200); // 2小时自动销毁

            // 记录用户所在房间
            std::string user_room_key = "user:room:" + std::to_string(white_uid);
            set(user_room_key, std::to_string(room_id));
            expire(user_room_key, 7200);

            user_room_key = "user:room:" + std::to_string(black_uid);
            set(user_room_key, std::to_string(room_id));
            expire(user_room_key, 7200);
        }
        return ret;
    }

    // 获取房间信息
    std::unordered_map<std::string, std::string> get_room_info(uint64_t room_id)
    {
        std::string key = "room:" + std::to_string(room_id) + ":info";
        return hgetall(key);
    }

    // 获取用户所在房间ID
    std::optional<uint64_t> get_user_room(uint64_t uid)
    {
        std::string key = "user:room:" + std::to_string(uid);
        auto room_id_str = get(key);
        if (room_id_str)
        {
            return std::stoull(*room_id_str);
        }
        return std::nullopt;
    }

    // 销毁房间
    bool destroy_room(uint64_t room_id)
    {
        std::string info_key = "room:" + std::to_string(room_id) + ":info";
        std::string board_key = "room:" + std::to_string(room_id) + ":board";

        auto info = hgetall(info_key);
        if (info.find("white_id") != info.end())
        {
            std::string user_room_key = "user:room:" + info["white_id"];
            del(user_room_key);
        }
        if (info.find("black_id") != info.end())
        {
            std::string user_room_key = "user:room:" + info["black_id"];
            del(user_room_key);
        }

        del(info_key);
        del(board_key);
        return true;
    }

    /**
     * 棋盘操作接口
     */

    // 落子
    bool place_piece(uint64_t room_id, int row, int col, int player)
    {
        std::string board_key = "room:" + std::to_string(room_id) + ":board";
        std::string pos = std::to_string(row) + ":" + std::to_string(col);
        return hset(board_key, pos, std::to_string(player));
    }

    // 获取某个位置的棋子
    std::optional<int> get_piece(uint64_t room_id, int row, int col)
    {
        std::string board_key = "room:" + std::to_string(room_id) + ":board";
        std::string pos = std::to_string(row) + ":" + std::to_string(col);
        auto piece = hget(board_key, pos);
        if (piece)
        {
            return std::stoi(*piece);
        }
        return std::nullopt;
    }

    // 获取整个棋盘
    std::unordered_map<std::string, int> get_board(uint64_t room_id)
    {
        std::string board_key = "room:" + std::to_string(room_id) + ":board";
        auto str_board = hgetall(board_key);

        std::unordered_map<std::string, int> board;
        for (const auto &[pos, player] : str_board)
        {
            board[pos] = std::stoi(player);
        }
        return board;
    }

    // 清空棋盘
    bool clear_board(uint64_t room_id)
    {
        std::string board_key = "room:" + std::to_string(room_id) + ":board";
        return del(board_key) > 0;
    }

    /**
     * 匹配系统接口
     */

    // 加入匹配队列（按积分分段）
    bool join_match_queue(uint64_t uid, int score)
    {
        std::string queue_key;
        if (score < 2000)
        {
            queue_key = "match:queue:normal";
        }
        else if (score < 3000)
        {
            queue_key = "match:queue:high";
        }
        else
        {
            queue_key = "match:queue:super";
        }

        return zadd(queue_key, std::to_string(uid), score);
    }

    // 离开匹配队列
    bool leave_match_queue(uint64_t uid, int score)
    {
        std::string queue_key;
        if (score < 2000)
        {
            queue_key = "match:queue:normal";
        }
        else if (score < 3000)
        {
            queue_key = "match:queue:high";
        }
        else
        {
            queue_key = "match:queue:super";
        }

        return zrem(queue_key, std::to_string(uid)) > 0;
    }

    // // 查找匹配对手（积分相近）
    // std::optional<uint64_t> find_match(uint64_t uid, int score, int range = 100)
    // {
    //     std::string queue_key;
    //     if (score < 2000)
    //     {
    //         queue_key = "match:queue:normal";
    //     }
    //     else if (score < 3000)
    //     {
    //         queue_key = "match:queue:high";
    //     }
    //     else
    //     {
    //         queue_key = "match:queue:super";
    //     }

    //     double min_score = score - range;
    //     double max_score = score + range;

    //     auto candidates = zrangebyscore(queue_key, min_score, max_score);
    //     for (const auto &candidate : candidates)
    //     {
    //         if (candidate != std::to_string(uid))
    //         {
    //             return std::stoull(candidate);
    //         }
    //     }

    //     return std::nullopt;
    // }

    // 获取匹配队列长度
    long long get_match_queue_length(int score)
    {
        std::string queue_key;
        if (score < 2000)
        {
            queue_key = "match:queue:normal";
        }
        else if (score < 3000)
        {
            queue_key = "match:queue:high";
        }
        else
        {
            queue_key = "match:queue:super";
        }

        try
        {
            std::lock_guard<std::mutex> lock(_mutex);
            return _redis->zcard(queue_key);
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("ZCARD %s 失败: %s", queue_key.c_str(), e.what());
            return 0;
        }
    }

    /**
     * Session管理接口
     */

    // 创建Session
    bool create_session(uint64_t ssid, uint64_t uid, long long timeout = 3600)
    {
        std::string key = "session:" + std::to_string(ssid);
        std::string value = std::to_string(uid);
        DLOG("session存入redis成功! ");
        return set_expired(key, value, timeout);
    }

    // 获取Session
    std::optional<uint64_t> get_session(uint64_t ssid)
    {
        std::string key = "session:" + std::to_string(ssid);
        auto val = get(key);
        if (val)
        {
            return std::stoull(*val);
        }
        return std::nullopt;
    }

    // 刷新Session过期时间
    bool refresh_session(uint64_t ssid, long long timeout = 3600)
    {
        std::string key = "session:" + std::to_string(ssid);
        return expire(key, timeout);
    }

    // 删除Session
    bool remove_session(uint64_t ssid)
    {
        std::string key = "session:" + std::to_string(ssid);
        return del(key) > 0;
    }

    /**
     * 聊天消息接口
     */

    // 保存聊天消息
    bool save_chat_message(uint64_t room_id, uint64_t uid, const std::string &msg)
    {
        std::string key = "room:" + std::to_string(room_id) + ":chat";
        std::string value = std::to_string(uid) + ":" + msg;

        lpush(key, value); // 新消息放左边
        ltrim(key, 0, 99); // 只保留最近100条
        expire(key, 3600); // 1小时过期

        return true;
    }

    // 获取最近聊天记录
    std::vector<std::string> get_recent_chat(uint64_t room_id, int count = 20)
    {
        std::string key = "room:" + std::to_string(room_id) + ":chat";
        return lrange(key, 0, count - 1);
    }

    // lpush的辅助方法
    long long lpush(const std::string &key, const std::string &value)
    {
        try
        {
            std::lock_guard<std::mutex> lock(_mutex);
            return _redis->lpush(key, value);
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("LPUSH %s 失败: %s", key.c_str(), e.what());
            return 0;
        }
    }

    // ltrim的辅助方法
    bool ltrim(const std::string &key, long long start, long long stop)
    {
        try
        {
            std::lock_guard<std::mutex> lock(_mutex);
            _redis->ltrim(key, start, stop);
            return true;
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("LTRIM %s 失败: %s", key.c_str(), e.what());
            return false;
        }
    }

    // lrange的辅助方法
    std::vector<std::string> lrange(const std::string &key, long long start, long long stop)
    {
        std::vector<std::string> result;
        try
        {
            std::lock_guard<std::mutex> lock(_mutex);
            _redis->lrange(key, start, stop, std::back_inserter(result));
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("LRANGE %s 失败: %s", key.c_str(), e.what());
        }
        return result;
    }

    /**
     * 工具方法
     */

    // 获取Redis信息
    std::string info()
    {
        try
        {
            std::lock_guard<std::mutex> lock(_mutex);
            return _redis->info();
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("INFO 失败: %s", e.what());
            return "";
        }
    }

    // 清空当前数据库
    bool flushdb()
    {
        try
        {
            std::lock_guard<std::mutex> lock(_mutex);
            _redis->flushdb();
            return true;
        }
        catch (const sw::redis::Error &e)
        {
            DLOG("FLUSHDB 失败: %s", e.what());
            return false;
        }
    }
};

// ==================== 单例模式封装 ====================

class redis_manager
{
private:
    static std::unique_ptr<redis_client> _instance;
    static std::once_flag _flag;

    redis_manager() = default;

public:
    static redis_client *instance()
    {
        std::call_once(_flag, []()
                       {
            // 可以从配置文件读取配置
            std::string host = "127.0.0.1";
            int port = 6379;
            std::string password = "";
            int db = 0;
            
            _instance = std::make_unique<redis_client>(host, port, password, db); });
        return _instance.get();
    }

    static void init(const std::string &host, int port, const std::string &password = "", int db = 0)
    {
        std::call_once(_flag, [host, port, password, db]()
                       { _instance = std::make_unique<redis_client>(host, port, password, db); });
    }
};

// 静态成员初始化
std::unique_ptr<redis_client> redis_manager::_instance = nullptr;
std::once_flag redis_manager::_flag;

#endif