#ifndef __M_DB_H__
#define __M_DB_H__
#include "util.hpp" //包含工具类
#include <mutex>    //锁,应该是要处理并发问题，多线程
#include <cassert>  //c语言下的断言机制引入
#include "Redis.hpp"
#include "mysql_pool.hpp"
// 创建user_table类， 该类的作⽤是负责通过 MySQL 接⼝管理⽤⼾数据。
class user_table
{
private:
    MySQLPoolPtr _pool; // MySQL连接池

public:
    user_table(const std::string &host,
               const std::string &username,
               const std::string &password,
               const std::string &dbname,
               uint16_t port = 3306)
    {
        _pool = std::make_shared<MySQLPool>(host, username, password, dbname, port);
        assert(_pool);
    }
    ~user_table()
    {
        // 连接池会在析构时自动关闭
    }

    // 注册时新增用户
    bool insert(Json::Value &user)
    {
#define INSERT_USER "insert user values(null,'%s','%s',1000,0,0);"
        // sprintf(void *buf,char *format,...)
        if (user["password"].isNull() || user["username"].isNull())
        {
            fprintf(stdout, "[MySQL] 用户名或密码为空\n");
            return false;
        }
        // 得到完整sql语句，执行sql语句
        char sql[4096] = {0};
        sprintf(sql, INSERT_USER, user["username"].asCString(), user["password"].asCString());
        
        // 从连接池获取连接
        MYSQL *conn = _pool->getConnection();
        if (!conn) {
            fprintf(stdout, "[MySQL] 获取数据库连接失败\n");
            return false;
        }
        
        fprintf(stdout, "[MySQL] 执行SQL: %s\n", sql);
        bool ret = mysql_util::mysql_exec(conn, sql);
        if (ret == false)
        {
            fprintf(stdout, "[MySQL] insert user info failed!!\n");
        } else {
            fprintf(stdout, "[MySQL] insert user info success\n");
        }
        
        // 归还连接到连接池
        _pool->returnConnection(conn);
        return ret;
    }

    // 登录验证，并返回详细的用户信息
    bool login(Json::Value &user)
    {
        DLOG("模拟压测login start!");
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
        MYSQL *conn = _pool->getConnection();
        if (!conn) {
            DLOG("获取数据库连接失败");
            return false;
        }

        fprintf(stdout, "[MySQL] 执行SQL: %s\n", sql);
        bool ret = mysql_util::mysql_exec(conn, sql);
        if (ret == false)
        {
            fprintf(stdout, "[MySQL] user login failed!!\n");
            _pool->returnConnection(conn);
            return false;
        }
        // 返回结果集的指针
        res = mysql_store_result(conn);
        if (res == NULL)
        {
            fprintf(stdout, "[MySQL] have no login user info!!\n");
            _pool->returnConnection(conn);
            return false;
        }
        
        _pool->returnConnection(conn);
        fprintf(stdout, "[MySQL] login query executed successfully\n");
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
        MYSQL *conn = _pool->getConnection();
        if (!conn) {
            DLOG("获取数据库连接失败");
            return false;
        }
        
        fprintf(stdout, "[MySQL] 执行SQL: %s\n", sql);
        bool ret = mysql_util::mysql_exec(conn, sql);
        if (ret == false)
        {
            fprintf(stdout, "[MySQL] get user by name failed!!\n");
            _pool->returnConnection(conn);
            return false;
        }
        res = mysql_store_result(conn);
        if (res == NULL)
        {
            fprintf(stdout, "[MySQL] have no user info!!\n");
            _pool->returnConnection(conn);
            return false;
        }
        
        _pool->returnConnection(conn);
        fprintf(stdout, "[MySQL] select by name query executed successfully\n");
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
        MYSQL *conn = _pool->getConnection();
        if (!conn) {
            DLOG("获取数据库连接失败");
            return false;
        }
        
        fprintf(stdout, "[MySQL] 执行SQL: %s\n", sql);
        bool ret = mysql_util::mysql_exec(conn, sql);
        if (ret == false)
        {
            fprintf(stdout, "[MySQL] get user by id failed!!\n");
            _pool->returnConnection(conn);
            return false;
        }
        res = mysql_store_result(conn);
        if (res == NULL)
        {
            fprintf(stdout, "[MySQL] have no user info!!\n");
            _pool->returnConnection(conn);
            return false;
        }
        
        _pool->returnConnection(conn);
        fprintf(stdout, "[MySQL] select by id query executed successfully\n");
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
        
        MYSQL *conn = _pool->getConnection();
        if (!conn) {
            DLOG("获取数据库连接失败");
            return false;
        }
        
        fprintf(stdout, "[MySQL] 执行SQL: %s\n", sql);
        bool ret = mysql_util::mysql_exec(conn, sql);
        if (ret == false)
        {
            fprintf(stdout, "[MySQL] update win user info failed!!\n");
        } else {
            fprintf(stdout, "[MySQL] update win user info success\n");
        }
        
        _pool->returnConnection(conn);
        
        // 更新缓存
        redis_client redis;
        redis.update_user_score(id, 30);
        return ret;
    }

    // 失败时天梯分数减少30，战斗场次着呢宫颈癌1，其他不变
    bool lose(uint64_t id)
    {
#define USER_LOSE "update user set score=score-30,total_count=total_count+1 where id=%d;"
        char sql[4096] = {0};
        sprintf(sql, USER_LOSE, id);
        
        MYSQL *conn = _pool->getConnection();
        if (!conn) {
            DLOG("获取数据库连接失败");
            return false;
        }
        
        fprintf(stdout, "[MySQL] 执行SQL: %s\n", sql);
        bool ret = mysql_util::mysql_exec(conn, sql);
        if (ret == false)
        {
            fprintf(stdout, "[MySQL] update loss user info failed!!\n");
        } else {
            fprintf(stdout, "[MySQL] update loss user info success\n");
        }
        
        _pool->returnConnection(conn);
        return ret;
    }

    // 获取玩家统计数据
    bool get_player_stats(uint64_t uid, Json::Value &stats)
    {
#define GET_PLAYER_STATS "select total_games, wins, losses, win_rate, recent_30_wins, aggressive_level, defensive_level, avg_move_time from player_stats where uid = %llu;"
        char sql[4096] = {0};
        sprintf(sql, GET_PLAYER_STATS, uid);
        MYSQL_RES *res = NULL;
        MYSQL *conn = _pool->getConnection();
        if (!conn) {
            DLOG("获取数据库连接失败");
            return false;
        }
        
        fprintf(stdout, "[MySQL] 执行SQL: %s\n", sql);
        bool ret = mysql_util::mysql_exec(conn, sql);
        if (ret == false)
        {
            fprintf(stdout, "[MySQL] get player stats failed!!\n");
            _pool->returnConnection(conn);
            return false;
        }
        res = mysql_store_result(conn);
        if (res == NULL)
        {
            fprintf(stdout, "[MySQL] have no player stats info!!\n");
            _pool->returnConnection(conn);
            return false;
        }
        
        _pool->returnConnection(conn);
        fprintf(stdout, "[MySQL] get player stats query executed successfully\n");
        int row_num = mysql_num_rows(res);
        if (row_num != 1)
        {
            DLOG("the player stats information queried is not unique!!");
            return false;
        }
        MYSQL_ROW row = mysql_fetch_row(res);
        stats["total"] = std::stoi(row[0]);
        stats["wins"] = std::stoi(row[1]);
        stats["losses"] = std::stoi(row[2]);
        stats["win_rate"] = std::stof(row[3]);
        stats["recent_30_wins"] = std::stoi(row[4]);
        stats["aggressive_level"] = std::stoi(row[5]);
        stats["defensive_level"] = std::stoi(row[6]);
        stats["avg_move_time"] = std::stof(row[7]);
        mysql_free_result(res);
        return true;
    }

    // 更新玩家统计数据
    bool update_player_stats(uint64_t uid, const Json::Value &stats)
    {
#define UPDATE_PLAYER_STATS "update player_stats set total_games = %d, wins = %d, losses = %d, win_rate = %f, recent_30_wins = %d, aggressive_level = %d, defensive_level = %d, avg_move_time = %f, updated_at = CURRENT_TIMESTAMP where uid = %llu;"
#define INSERT_PLAYER_STATS "insert into player_stats (uid, total_games, wins, losses, win_rate, recent_30_wins, aggressive_level, defensive_level, avg_move_time) values (%llu, %d, %d, %d, %f, %d, %d, %d, %f);"
        // 先检查记录是否存在
        Json::Value existing_stats;
        if (get_player_stats(uid, existing_stats))
        {
            // 更新现有记录
            char sql[4096] = {0};
            sprintf(sql, UPDATE_PLAYER_STATS,
                stats.get("total", existing_stats.get("total", 0)).asInt(),
                stats.get("wins", existing_stats.get("wins", 0)).asInt(),
                stats.get("losses", existing_stats.get("losses", 0)).asInt(),
                stats.get("win_rate", existing_stats.get("win_rate", 0.5)).asFloat(),
                stats.get("recent_30_wins", existing_stats.get("recent_30_wins", 0)).asInt(),
                stats.get("aggressive_level", existing_stats.get("aggressive_level", 50)).asInt(),
                stats.get("defensive_level", existing_stats.get("defensive_level", 50)).asInt(),
                stats.get("avg_move_time", existing_stats.get("avg_move_time", 5.0)).asFloat(),
                uid);
            
            MYSQL *conn = _pool->getConnection();
            if (!conn) {
                DLOG("获取数据库连接失败");
                return false;
            }
            
            fprintf(stdout, "[MySQL] 执行SQL: %s\n", sql);
            bool ret = mysql_util::mysql_exec(conn, sql);
            if (ret == false)
            {
                fprintf(stdout, "[MySQL] update player stats failed!!\n");
            } else {
                fprintf(stdout, "[MySQL] update player stats success\n");
            }
            
            _pool->returnConnection(conn);
            return ret;
        }
        else
        {
            // 插入新记录
            char sql[4096] = {0};
            sprintf(sql, INSERT_PLAYER_STATS,
                uid,
                stats.get("total", 0).asInt(),
                stats.get("wins", 0).asInt(),
                stats.get("losses", 0).asInt(),
                stats.get("win_rate", 0.5).asFloat(),
                stats.get("recent_30_wins", 0).asInt(),
                stats.get("aggressive_level", 50).asInt(),
                stats.get("defensive_level", 50).asInt(),
                stats.get("avg_move_time", 5.0).asFloat());
            
            MYSQL *conn = _pool->getConnection();
            if (!conn) {
                DLOG("获取数据库连接失败");
                return false;
            }
            
            fprintf(stdout, "[MySQL] 执行SQL: %s\n", sql);
            bool ret = mysql_util::mysql_exec(conn, sql);
            if (ret == false)
            {
                fprintf(stdout, "[MySQL] insert player stats failed!!\n");
            } else {
                fprintf(stdout, "[MySQL] insert player stats success\n");
            }
            
            _pool->returnConnection(conn);
            return ret;
        }
    }

    // 记录游戏结果
    bool record_game_result(uint64_t room_id, uint64_t white_uid, uint64_t black_uid, uint64_t winner_uid, const std::string &moves_json, int game_duration)
    {
#define INSERT_GAME_RECORD "insert into game_records (room_id, white_uid, black_uid, winner_uid, moves_json, game_duration) values (%llu, %llu, %llu, %llu, '%s', %d);"
        char sql[4096] = {0};
        sprintf(sql, INSERT_GAME_RECORD, room_id, white_uid, black_uid, winner_uid, moves_json.c_str(), game_duration);
        
        MYSQL *conn = _pool->getConnection();
        if (!conn) {
            DLOG("获取数据库连接失败");
            return false;
        }
        
        fprintf(stdout, "[MySQL] 执行SQL: %s\n", sql);
        bool ret = mysql_util::mysql_exec(conn, sql);
        if (ret == false)
        {
            fprintf(stdout, "[MySQL] insert game record failed!!\n");
        } else {
            fprintf(stdout, "[MySQL] insert game record success\n");
        }
        
        _pool->returnConnection(conn);
        return ret;
    }

    // 存储玩家特征
    bool store_player_features(uint64_t uid, const std::string &feature_vector)
    {
#define UPDATE_PLAYER_FEATURES "update player_features set feature_vector = '%s', last_updated = CURRENT_TIMESTAMP where uid = %llu;"
#define INSERT_PLAYER_FEATURES "insert into player_features (uid, feature_vector) values (%llu, '%s');"
        // 先检查记录是否存在
        char check_sql[4096] = {0};
        sprintf(check_sql, "select * from player_features where uid = %llu;", uid);
        MYSQL_RES *res = NULL;
        bool exists = false;
        
        MYSQL *conn = _pool->getConnection();
        if (!conn) {
            DLOG("获取数据库连接失败");
            return false;
        }
        
        fprintf(stdout, "[MySQL] 执行SQL: %s\n", check_sql);
        bool ret = mysql_util::mysql_exec(conn, check_sql);
        if (ret)
        {
            res = mysql_store_result(conn);
            if (res && mysql_num_rows(res) > 0)
            {
                exists = true;
                fprintf(stdout, "[MySQL] 玩家特征记录已存在，将更新\n");
            } else {
                fprintf(stdout, "[MySQL] 玩家特征记录不存在，将插入\n");
            }
            if (res) mysql_free_result(res);
        }
        
        char sql[4096] = {0};
        if (exists)
        {
            sprintf(sql, UPDATE_PLAYER_FEATURES, feature_vector.c_str(), uid);
            fprintf(stdout, "[MySQL] 执行SQL: %s\n", sql);
        }
        else
        {
            sprintf(sql, INSERT_PLAYER_FEATURES, uid, feature_vector.c_str());
            fprintf(stdout, "[MySQL] 执行SQL: %s\n", sql);
        }
        
        ret = mysql_util::mysql_exec(conn, sql);
        if (ret == false)
        {
            fprintf(stdout, "[MySQL] store player features failed!!\n");
        } else {
            fprintf(stdout, "[MySQL] store player features success\n");
        }
        
        _pool->returnConnection(conn);
        return ret;
    }
};  

#endif
