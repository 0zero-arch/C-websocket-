#ifndef __M_DB_H__
#define __M_DB_H__
#include "util.hpp" //包含工具类
#include <mutex>    //锁,应该是要处理并发问题，多线程
#include <cassert>  //c语言下的断言机制引入
#include "Redis.hpp"
// 创建user_table类， 该类的作⽤是负责通过 MySQL 接⼝管理⽤⼾数据。
class user_table
{
private:
    MYSQL *_mysql;     // mysql操作句柄
    std::mutex _mutex; // 互斥锁保护数据库的访问操作

public:
    user_table(const std::string &host,
               const std::string &username,
               const std::string &password,
               const std::string &dbname,
               uint16_t port = 3306)
    {
        _mysql = mysql_util::mysql_create(host, username, password, dbname, port);
        assert(_mysql);
    }
    ~user_table()
    {
        mysql_util::mysql_destroy(_mysql);
        _mysql = NULL; // 防止野指针
    }

    // 注册时新增用户
    bool insert(Json::Value &user)
    {
#define INSERT_USER "insert user values(null,'%s','%s',1000,0,0);"
        // sprintf(void *buf,char *format,...)
        if (user["password"].isNull() || user["username"].isNull())
        {
            DLOG("INPUT PASSWORD OR USERNAME"); // 调试级别信息
            return false;
        }
        // 得到完整sql语句，执行sql语句
        char sql[4096] = {0};
        sprintf(sql, INSERT_USER, user["username"].asCString(), user["password"].asCString());
        bool ret = mysql_util::mysql_exec(_mysql, sql);
        if (ret == false)
        {
            DLOG("insert user info failed!!\n");
            return false;
        }
        return true;
    }

    // 登录验证，并返回详细的用户信息
    bool login(Json::Value &user)
    {
        // 这里使用redis能避免访问数据库，提升登录时的响应速度
        redis_client redis;
        DLOG("使用redis进行登录开始! ");
        auto cached =  redis.get_user_info(user["id"].asUInt64());
        if (!cached.empty())
        {
            // redis缓存命中
            DLOG("使用redis登录成功! ");
            user["score"] = std::stoi(cached["score"]);
            user["total_count"] = std::stoi(cached["total_count"]);
            user["win_count"] = std::stoi(cached["win_count"]);
            return true;
        }
        DLOG("初次登录时redis还没有缓存数数据! ");
        //...
        if (user["password"].isNull() || user["username"].isNull())
        {
            DLOG("INPUT PASSWORD OR USERNAME");
            return false;
        }
#define LOGIN_USER "select id,score,total_count,win_count from user where username='%s' and password='%s';"
        char sql[4096] = {0};
        sprintf(sql, LOGIN_USER, user["username"].asCString(), user["password"].asCString());
        // 用户自己处理查询语句
        MYSQL_RES *res = NULL;
        {
            // 互斥锁的包赚类
            // 创建一个unique_lock对象lock ,会自动对_mutex进行加锁
            // 当lock对象销毁时，会自动解锁
            std::unique_lock<std::mutex> lock(_mutex);

            // 执行sql语句
            bool ret = mysql_util::mysql_exec(_mysql, sql);
            if (ret == false)
            {
                DLOG("user login failed!!\n");
                return false;
            }
            // 返回结果集的指针
            res = mysql_store_result(_mysql);
            if (res == NULL)
            {
                DLOG("have no login user info!!");
                return false;
            }
        }
        int row_num = mysql_num_rows(res); // 行数
        if (row_num != 1)
        {
            // 输出调试信息
            DLOG("the user information queried is not unique!!");
            return false;
        }
        // 获取的是一行数据，char*的指针->二级指针
        MYSQL_ROW row = mysql_fetch_row(res);
        // stol:string to long
        // Json::UInt64: Json 提供的转换为64位长整型
        user["id"] = (Json::UInt64)std::stol(row[0]);
        user["score"] = (Json::UInt64)std::stol(row[1]);
        user["total_count"] = std::stoi(row[2]);
        user["win_count"] = std::stoi(row[3]);
        // 更新缓存redis
        std::unordered_map<std::string, std::string> cache_info;
        cache_info["score"] = user["score"].asString();
        cache_info["total_count"] = user["total_count"].asString();
        cache_info["win_count"] = user["win_count"].asString();
        cache_info["username"] = user["username"].asString();  //这个应该就是为什么没显示名称的原因...
        redis.cache_user_info(user["id"].asUInt64(), cache_info);

        mysql_free_result(res); // 释放结果集
        return true;
    }
    // 通过用户名获取用户信息
    bool select_by_name(const std::string &name, Json::Value &user)
    {
#define USER_BY_NAME "select id,score,total_count,win_count from user where username = '%s';"
        char sql[4096] = {0};
        sprintf(sql, USER_BY_NAME, name.c_str());
        MYSQL_RES *res = NULL; // 结果集的指针
        {
            std::unique_lock<std::mutex> lock(_mutex);
            bool ret = mysql_util::mysql_exec(_mysql, sql);
            if (ret == false)
            {
                DLOG("get user by name failed!!\n");
                return false;
            }
            res = mysql_store_result(_mysql);
            if (res == NULL)
            {
                DLOG("have no user info!!");
                return false;
            }
        }
        // 通过指向结果集的指针，得到一行的数据
        int row_num = mysql_num_rows(res);
        if (row_num != 1)
        {
            DLOG("the user information queries is not unique!!");
            return false;
        }
        MYSQL_ROW row = mysql_fetch_row(res); // 一行的数据
        user["id"] = (Json::UInt64)std::stol(row[0]);
        user["username"] = name;
        user["score"] = (Json::UInt64)std::stol(row[1]);
        user["total_count"] = std::stoi(row[2]);
        user["win_count"] = std::stoi(row[3]);
        mysql_free_result(res); // 释放结果集指针指向的内存空间
        return true;
    }
    // 通过id获取用户信息
    bool select_by_id(uint64_t id, Json::Value &user)
    {
#define USER_BY_ID "select username,score,total_count,win_count from user where id=%d;"
        // 使用redis缓存优化查询效率
        {
            std::unique_lock<std::mutex> lock(_mutex);
            redis_client redis;
            auto mp = redis.get_user_info(id);
            if (!mp.empty())
            {
                user["id"] = (Json::UInt64)id;
                user["username"] = mp["username"];
                user["score"] = (Json::UInt64)std::stol(mp["score"]);
                user["total_count"] = mp["total_count"];
                user["win_count"] = mp["win_count"];
                DLOG("redis通过id获取用户信息成功! ");
                return true;
            }
        }

        //...
        char sql[4096] = {0};
        sprintf(sql, USER_BY_ID, id);
        MYSQL_RES *res = NULL; // 结果集的指针
        {
            std::unique_lock<std::mutex> lock(_mutex);
            bool ret = mysql_util::mysql_exec(_mysql, sql);
            if (ret == false)
            {
                DLOG("get user by id failed!!\n");
                return false;
            }
            res = mysql_store_result(_mysql);
            if (res == NULL)
            {
                DLOG("have no user info!!");
                return false;
            }
        }
        // 通过指向结果集的指针，得到一行的数据
        int row_num = mysql_num_rows(res);
        if (row_num != 1)
        {
            DLOG("the user information queries is not unique!!");
            return false;
        }
        MYSQL_ROW row = mysql_fetch_row(res); // 一行的数据
        user["id"] = (Json::UInt64)id;
        user["username"] = row[0];
        user["score"] = (Json::UInt64)std::stol(row[1]);
        user["total_count"] = std::stoi(row[2]);
        user["win_count"] = std::stoi(row[3]);
        // 添加到redis缓存中
        std::unordered_map<std::string, std::string> cache_info;
        cache_info["score"] = user["score"].asString();
        cache_info["total_count"] = user["total_count"].asString();
        cache_info["win_count"] = user["win_count"].asString();
        redis_client redis;
        redis.cache_user_info(user["id"].asUInt64(), cache_info);

        mysql_free_result(res); // 释放结果集指针指向的内存空间
        return true;
    }

    // 胜利时天梯分数加30分，战斗场次着呢宫颈癌1，胜利场次增加1
    bool win(uint64_t id)
    {
#define USER_WIN "update user set score=score+30,total_count=total_count+1,win_count=win_count+1 where id=%d;"
        char sql[4096] = {0};
        sprintf(sql, USER_WIN, id);
        bool ret = mysql_util::mysql_exec(_mysql, sql);
        if (ret == false)
        {
            DLOG("update win user info failed!!\n");
            return false;
        }
        // 更新缓存
        redis_client redis;
        redis.update_user_score(id, 30);
        return true;
    }

    // 失败时天梯分数减少30，战斗场次着呢宫颈癌1，其他不变
    bool lose(uint64_t id)
    {
#define USER_LOSE "update user set score=score-30,total_count=total_count+1 where id=%d;"
        char sql[4096] = {0};
        sprintf(sql, USER_LOSE, id);
        bool ret = mysql_util::mysql_exec(_mysql, sql);
        if (ret == false)
        {
            DLOG("update loss user info failed!!\n");
            return false;
        }
        return true;
    }
};

#endif
