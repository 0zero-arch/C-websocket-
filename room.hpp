#ifndef __M_ROOM_H__
#define __M_ROOM_H__
#include "util.hpp"
#include "logger.hpp"
#include "online.hpp"
#include "db.hpp"
#include "Redis.hpp"

#define BOARD_ROW 15 // 棋盘行数
#define BOARD_COL 15 // 棋盘列数

#define CHESS_WHITE 1
#define CHESS_BLACK 2

typedef enum
{
    GAME_START,
    GAME_OVER
} room_statu;

class room
{
private:
    uint64_t _room_id;                    // 房间号
    room_statu _statu;                    // 房间状态
    int _player_count;                    // 玩家数量
    uint64_t _white_id;                   // 白棋用户id
    uint64_t _black_id;                   // 黑棋用户id
    user_table *_tb_user;                 // 访问数据库操作句柄
    online_manager *_online_user;         // 在线用户管理操作句柄
    std::vector<std::vector<int>> _board; // 二维数组来表示棋盘
private:
    bool five(int row, int col, int row_off, int col_off, int color)
    {
        int count = 1;
        int search_row = row + row_off;
        int search_col = col + col_off;
        while (search_row >= 0 && search_row < BOARD_ROW &&
               search_col >= 0 && search_col < BOARD_COL &&
               _board[search_row][search_col] == color)
        {
            count++;
            search_row += row_off;
            search_col += col_off;
        }
        // 反方向
        search_row = row - row_off;
        search_col = col - col_off;
        while (search_row >= 0 && search_row < BOARD_ROW &&
               search_col >= 0 && search_col < BOARD_COL &&
               _board[search_row][search_col] == color)
        {
            count++;
            search_row -= row_off;
            search_col -= col_off;
        }
        return (count >= 5);
    }
    bool check_win(int row, int col, int color)
    {
        // 参数分别代表当前下的子的行号，列号，以及当前落子的颜色(编号)
        // 从下棋位置的四个方向上检测是否出现了5个以及以上相同颜色的棋子
        if (five(row, col, 0, 1, color) ||  /*水平方向*/
            five(row, col, 1, 0, color) ||  /*垂直方向*/
            five(row, col, -1, 1, color) || /*正斜方向*/
            five(row, col, -1, -1, color))  /*反斜方向*/
        {
            return true;
        }
        // 赢了返回该用户id，没赢返回0交给上一层用户判断使用
        return false;
    }

public:
    room(uint64_t room_id, user_table *tb_user, online_manager *online_user) : _room_id(room_id), _statu(GAME_START), _player_count(0),
                                                                               _tb_user(tb_user), _online_user(online_user),
                                                                               _board(BOARD_ROW, std::vector<int>(BOARD_COL, 0))
    {
        DLOG("%lu 房间创建成功!!", _room_id);
    }
    ~room()
    {
        DLOG("%lu 房间销毁成功!!", _room_id);
    }

    uint64_t id() { return _room_id; }
    room_statu statu() { return _statu; }
    int player_count() { return _player_count; }
    void add_white_user(uint64_t uid)
    {
        _white_id = uid;
        _player_count++;
    }
    void add_black_user(uint64_t uid)
    {
        _black_id = uid;
        _player_count++;
    }
    uint64_t get_white_user() { return _white_id; }
    uint64_t get_black_user() { return _black_id; }
    
    // 获取棋盘状态，供AI引擎使用
    std::vector<std::vector<int>> getBoard() const {
        return _board;
    }

    // 处理下棋动作
    Json::Value handle_chess(Json::Value &req)
    {
        DLOG("房间：处理走棋请求，room_id=%llu, uid=%llu, row=%d, col=%d", 
              _room_id, req["uid"].asUInt64(), req["row"].asInt(), req["col"].asInt());
        
        // 检查游戏是否已经结束
        if (_statu == GAME_OVER)
        {
            DLOG("房间：游戏已结束，拒绝走棋请求");
            Json::Value json_resp = req;
            json_resp["result"] = false;
            json_resp["reason"] = "游戏已结束，无法继续走棋! ";
            return json_resp;
        }
        
        Json::Value json_resp = req; //
        // 判断房间中玩家是否在线
        int chess_row = req["row"].asInt();
        int chess_col = req["col"].asInt(); // 获取请求中的行列数据
        uint64_t cur_uid = req["uid"].asUInt64();
        
        // 检查白棋玩家是否在线
        if (_online_user->is_in_game_room(_white_id) == false)
        {
            DLOG("房间：白棋玩家不在线，white_id=%llu", _white_id);
            json_resp["result"] = true;
            json_resp["reason"] = "运气真好，对方掉线，不战而胜!";
            json_resp["winner"] = (Json::UInt64)_black_id;
            return json_resp;
        }
        
        // 检查黑棋玩家是否在线（如果不是AI）
        if (_black_id != 0 && _online_user->is_in_game_room(_black_id) == false)
        {
            DLOG("房间：黑棋玩家不在线，black_id=%llu", _black_id);
            json_resp["result"] = true;
            json_resp["reason"] = "运气真好！对方掉线，不战而胜！";
            json_resp["winner"] = (Json::UInt64)_white_id;
            return json_resp;
        }
        
        // 获取走棋位置，判断当前走棋是否合理(位置是否已经被占用)
        if (_board[chess_row][chess_col] != 0)
        {
            DLOG("房间：位置已被占用，row=%d, col=%d, value=%d", 
                  chess_row, chess_col, _board[chess_row][chess_col]);
            json_resp["result"] = false;
            json_resp["reason"] = "当前位置已经有了其他棋子! ";
            return json_resp;
        }
        
        // 确定棋子颜色
        int cur_color = cur_uid == _white_id ? CHESS_WHITE : CHESS_BLACK;
        DLOG("房间：设置棋子，row=%d, col=%d, color=%d, uid=%llu", 
              chess_row, chess_col, cur_color, cur_uid);
        
        _board[chess_row][chess_col] = cur_color;
        
        // 判断是否有玩家胜利，从当前位置开始判断是否存在五星连珠
        bool has_winner = check_win(chess_row, chess_col, cur_color);
        DLOG("房间：检查胜利结果，has_winner=%d", has_winner);
        int64_t winner_id = 0;
        if (has_winner)
        {
            //判断winner是否是ai，如果是ai则winner_id设置为-1
            winner_id = (cur_color == CHESS_WHITE) ? _white_id : _black_id;
            if(winner_id == 0) {
                winner_id = -1; // AI获胜
            }
            _statu = GAME_OVER; // 更新游戏状态为结束
            json_resp["reason"] = "五星连珠，站无敌! ";
            DLOG("房间：游戏结束，获胜者=%lld", winner_id);
        }
        
        json_resp["result"] = true;
        json_resp["winner"] = (Json::Int64)winner_id;
        DLOG("房间：走棋处理完成，result=true, winner=%lld", winner_id);
        return json_resp;
    }
    // 处理聊天动作
    Json::Value handle_chat(Json::Value &req)
    {
        Json::Value json_resp = req;
        // 检测消息中是否包含敏感词
        std::string msg = req["message"].asString();
        size_t pos = msg.find("垃圾");
        if (pos != std::string::npos)
        {
            json_resp["result"] = false;
            json_resp["reason"] = "消息中包含敏感词，不能发送! ";
            return json_resp;
        }
        json_resp["result"] = true;
        return json_resp;
    }
    // 处理玩家退出房间动作
    void handle_exit(uint64_t uid)
    {
        // 如果是下棋中退出，则对方胜利，否则下棋结束了退出，则是正常退出
        Json::Value json_resp;
        if (_statu == GAME_START)
        {
            int64_t winner_id = (Json::Int64)(uid == _white_id ? _black_id : _white_id);
            json_resp["optype"] = "put_chess";
            json_resp["result"] = true;
            json_resp["reason"] = "对方掉线，不战而胜! ";
            json_resp["room_id"] = (Json::UInt64)_room_id;
            json_resp["uid"] = (Json::UInt64)uid;
            json_resp["row"] = -1;
            json_resp["col"] = -1;
            json_resp["winner"] = (Json::Int64)winner_id;
            
            // 只有当获胜者不是AI时，才更新分数
            if (winner_id != 0) {
                uint64_t loser_id = winner_id == _white_id ? _black_id : _white_id;
                _tb_user->win(winner_id);
                // 只有当失败者不是AI时，才更新分数
                if (loser_id != 0) {
                    _tb_user->lose(loser_id);
                }
            }
            _statu = GAME_OVER;
            broadcast(json_resp);
        }
        _player_count--;
        return;
    }
    // 总的请求处理函数
    void handle_request(Json::Value &req)
    {
        // 检验房间号是否匹配
        Json::Value json_resp;
        uint64_t room_id = req["room_id"].asUInt64();
        if (room_id != _room_id)
        {
            json_resp["optype"] = req["optype"].asString();
            json_resp["result"] = "房间号不匹配";
            return broadcast(json_resp);
        }
        // 2.根据不同的请求类型调用不同的处理函数
        if (req["optype"].asString() == "put_chess")
        {
            json_resp = handle_chess(req);
            if (json_resp["winner"].asInt64() != 0)
            {
                int64_t winner_id = json_resp["winner"].asInt64();
                // 只有当获胜者不是AI时，才更新分数
                if (winner_id != 0 && winner_id != -1) {
                    uint64_t loser_id = winner_id == _white_id ? _black_id : _white_id;
                    _tb_user->win(static_cast<uint64_t>(winner_id));
                    // 只有当失败者不是AI时，才更新分数
                    if (loser_id != 0) {
                        _tb_user->lose(loser_id);
                    }
                    
                    // 更新玩家统计数据
                    // 为获胜者更新统计数据
                    Json::Value winner_stats;
                    if (_tb_user->get_player_stats(winner_id, winner_stats)) {
                        // 更新统计数据
                        int total_games = winner_stats.get("total", 0).asInt() + 1;
                        int wins = winner_stats.get("wins", 0).asInt() + 1;
                        int losses = winner_stats.get("losses", 0).asInt();
                        float win_rate = (float)wins / total_games;
                        int recent_30_wins = winner_stats.get("recent_30_wins", 0).asInt() + 1;
                        if (recent_30_wins > 30) recent_30_wins = 30;
                        
                        Json::Value updated_stats;
                        updated_stats["total"] = total_games;
                        updated_stats["wins"] = wins;
                        updated_stats["losses"] = losses;
                        updated_stats["win_rate"] = win_rate;
                        updated_stats["recent_30_wins"] = recent_30_wins;
                        updated_stats["aggressive_level"] = winner_stats.get("aggressive_level", 50).asInt();
                        updated_stats["defensive_level"] = winner_stats.get("defensive_level", 50).asInt();
                        updated_stats["avg_move_time"] = winner_stats.get("avg_move_time", 5.0f).asFloat();
                        
                        _tb_user->update_player_stats(winner_id, updated_stats);
                    }
                    
                    // 为失败者更新统计数据
                    if (loser_id != 0) {
                        Json::Value loser_stats;
                        if (_tb_user->get_player_stats(loser_id, loser_stats)) {
                            // 更新统计数据
                            int total_games = loser_stats.get("total", 0).asInt() + 1;
                            int wins = loser_stats.get("wins", 0).asInt();
                            int losses = loser_stats.get("losses", 0).asInt() + 1;
                            float win_rate = total_games > 0 ? (float)wins / total_games : 0.0f;
                            int recent_30_wins = loser_stats.get("recent_30_wins", 0).asInt();
                            if (recent_30_wins > 0) recent_30_wins--;
                            if (recent_30_wins < 0) recent_30_wins = 0;
                            
                            Json::Value updated_stats;
                            updated_stats["total"] = total_games;
                            updated_stats["wins"] = wins;
                            updated_stats["losses"] = losses;
                            updated_stats["win_rate"] = win_rate;
                            updated_stats["recent_30_wins"] = recent_30_wins;
                            updated_stats["aggressive_level"] = loser_stats.get("aggressive_level", 50).asInt();
                            updated_stats["defensive_level"] = loser_stats.get("defensive_level", 50).asInt();
                            updated_stats["avg_move_time"] = loser_stats.get("avg_move_time", 5.0f).asFloat();
                            
                            _tb_user->update_player_stats(loser_id, updated_stats);
                        }
                    }
                }
                _statu = GAME_OVER;
            }
        }
        else if (req["optype"].asString() == "chat")
        {
            json_resp = handle_chat(req);
            /* code */
        }
        else
        {
            json_resp["optype"] = req["optype"].asString();
            json_resp["result"] = false;
            json_resp["reason"] = "未知请求类型";
        }
        std::string body;
        json_util::serialize(json_resp, body);
        DLOG("房间-广播动作: %s", body.c_str());
        return broadcast(json_resp); // 广播到房间中的每一个用户
    }
    // 将指定信息广播给房间中的所有玩家？就两个？
    void broadcast(Json::Value &rsp)
    {
        std::string body;
        json_util::serialize(rsp, body);
        // 2.获取房间中所有用户的通信连接
        wsserver_t::connection_ptr wconn = _online_user->get_conn_from_room(_white_id);
        if (wconn.get() != nullptr)
        {
            // 3.发送响应信息
            wconn->send(body);
        }
        else
        {
            DLOG("房间-白棋玩家连接获取失败");
        }
        // 只有当黑棋玩家不是AI时，才发送消息
        if (_black_id != 0) {
            wsserver_t::connection_ptr bconn = _online_user->get_conn_from_room(_black_id);
            if (bconn.get() != nullptr)
            {
                // 3.发送响应信息
                bconn->send(body);
            }
            else
            {
                DLOG("房间-黑棋玩家连接获取失败");
            }
        }
        return;
    }
};

using room_ptr = std::shared_ptr<room>; // typedef

// 房间管理类
class room_manager
{
private:
    uint64_t _next_rid;                            // 下一个可用的房间ID
    std::mutex _mutex;                             // 互斥锁，保护线程数据安全
    user_table *_tb_user;                          // 用户数据库表管理句柄
    online_manager *_online_user;                  // 在线用户管理句柄
    std::unordered_map<uint64_t, room_ptr> _rooms; // 房间ID->房间对象
    std::unordered_map<uint64_t, uint64_t> _users; // 用户ID->房间ID

public:
    // 初始化房间ID计数器
    room_manager(user_table *ut, online_manager *om)
        : _next_rid(1), _tb_user(ut), _online_user(om)
    {
        DLOG("房间管理模块初始化完毕! ");
    }
    ~room_manager()
    {
        DLOG("房间管理模块即将销毁!");
    }
    // 为两个用户创建房间，并返回房间的智能指针管理对象
    room_ptr create_room(uint64_t uid1, uint64_t uid2)
    {
        // 1. 校验用户是否在游戏大厅中
        if (_online_user->is_in_game_hall(uid1) == false)
        {
            DLOG("用户: %lu 不在大厅中，创建房间失败!", uid1);
            return room_ptr();
        }
        // 如果uid2不为0，校验第二个用户是否在游戏大厅中
        if (uid2 != 0 && _online_user->is_in_game_hall(uid2) == false)
        {
            DLOG("用户: %lu 不在大厅中，创建房间失败!", uid2);
            return room_ptr();
        }
        // 2.创建房间，将用户信息添加到房间中
        std::unique_lock<std::mutex> lock(_mutex);
        room_ptr rp(new room(_next_rid, _tb_user, _online_user));
        rp->add_white_user(uid1);
        rp->add_black_user(uid2);

        //存入Redis
        redis_client redis;
        redis.create_room(_next_rid, uid1, uid2);
        redis.set("user:room:" + std::to_string(uid1), std::to_string(_next_rid));
        redis.expire("user:room:" + std::to_string(uid1), 7200);
        if (uid2 != 0) {
            redis.set("user:room:" + std::to_string(uid2), std::to_string(_next_rid));
            redis.expire("user:room:" + std::to_string(uid2), 7200);
        }

        // 3.将房间信息管理起来
        _rooms.insert(std::make_pair(_next_rid, rp));
        _users.insert(std::make_pair(uid1, _next_rid));
        if (uid2 != 0) {
            _users.insert(std::make_pair(uid2, _next_rid));
        }
        _next_rid++;
        // 4.返回房间信息
        return rp;
    }
    // 通过房间ID获取房间信息
    room_ptr get_room_by_rid(uint64_t rid)
    {
        std::unique_lock<std::mutex> lock(_mutex);
        auto it = _rooms.find(rid);
        if (it == _rooms.end())
        {
            return room_ptr();
        }
        return it->second;
    }
    // 通过用户ID获取房间信息
    room_ptr get_room_by_uid(uint64_t uid)
    {
        std::unique_lock<std::mutex> lock(_mutex);
        // 通过用户号获取房间ID
        auto uit = _users.find(uid);
        if (uit == _users.end())
        {
            return room_ptr();
        }
        uint64_t rid = uit->second;
        // 通过房间ID获取管理房间指针
        auto rit = _rooms.find(rid);
        if (rit == _rooms.end())
        {
            return room_ptr();
        }
        return rit->second; // 返回管理房间的指针
    }
    // 通过房间ID销毁房间
    void remove_room(uint64_t rid)
    {
        // 1.通过room ID获取房间信息
        room_ptr rp = get_room_by_rid(rid);
        if (rp.get() == nullptr)
        {
            return;
        }
        uint64_t uid1 = rp->get_white_user();
        uint64_t uid2 = rp->get_black_user();

        std::unique_lock<std::mutex> lock(_mutex);
        _users.erase(uid1);
        _users.erase(uid2);
        _rooms.erase(rid);
    }
    // 删除房间中指针用户，如果房间中没有用户则销毁房间，用户断开连接时被调用
    void remove_room_user(uint64_t uid)
    {
        room_ptr rp = get_room_by_uid(uid);
        if (rp.get() == nullptr)
        {
            return;
        }
        //_users.erase(uid);
        rp->handle_exit(uid);
        //_users.erase(uid);
        if (rp->player_count() == 0)
        {
            remove_room(rp->id());
        }
        return;
    }
};

#endif