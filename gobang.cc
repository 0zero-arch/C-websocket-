// 这个文件主要用来一部分一部分地编译测试我们所写的代码
#include "server.hpp"
#define HOST "127.0.0.1"
#define PORT 3306
#define USER "root"
#define PASS "xialuoke4869"
#define DBNAME "gobang"
#include "matcher.hpp"
#include <sw/redis++/redis++.h> //
#include <cstdlib>
// 数据库封装的测试
// void db_test()
// {
//     user_table ut(HOST, USER, PASS, DBNAME);
//     Json::Value user;
//     // user["username"] = "xiaoming";
//     // user["password"] = "123456";
//     bool ret = ut.win(1);
// }

// void online_test()
// {
//     online_manager om;
//     wsserver_t::connection_ptr conn;
//     uint64_t uid = 2;
//     om.enter_game_hall(uid, conn);
//     if (om.is_in_game_hall(uid))
//     {
//         DLOG("IN GAME HALL");
//     }
//     else
//     {
//         DLOG("NOT IN GAME HALL");
//     }
//     om.exit_game_hall(uid);
//     if (om.is_in_game_hall(uid))
//     {
//         DLOG("IN GAME HALL");
//     }
//     else
//     {
//         DLOG("NOT IN GAME HALL");
//     }
// }

// void redis_test()
// {
//     // 1. 连接Redis
//     std::cout << "正在连接Redis..." << std::endl;
//     sw::redis::Redis redis("tcp://127.0.0.1:6379");

//     // 2. 测试PING
//     auto pong = redis.ping();
//     std::cout << "✅ Redis连接成功! PING回复: " << pong << std::endl;

//     // 3. 模拟五子棋房间操作
//     int room_id = 1;
//     std::string board_key = "room:" + std::to_string(room_id) + ":board";

//     // 在(7,7)位置落黑子（uid=1代表黑棋）
//     std::string pos = "7:7";
//     redis.hset(board_key, pos, "1");
//     std::cout << "✅ 在 (7,7) 落黑子成功" << std::endl;

//     // 读取该位置
//     auto chess = redis.hget(board_key, pos);
//     if (chess)
//     {
//         std::string color = (*chess == "1") ? "黑棋" : "白棋";
//         std::cout << "✅ (7,7) 位置是: " << color << std::endl;
//     }

//     // 4. 模拟轮流操作
//     std::string turn_key = "room:" + std::to_string(room_id) + ":turn";
//     redis.set(turn_key, "1"); // 当前轮到玩家1
//     auto current_turn = redis.get(turn_key);
//     if (current_turn)
//     {
//         std::cout << "✅ 当前轮到玩家: " << *current_turn << std::endl;
//     }
// }

int main(int argc,char* argv[])
{
    // online_test();
    int server_port = 8085;
    if(argc >1)
    {
        server_port = atoi(argv[1]);
    }
    std::cout << "启动服务器，监听端口: " << server_port << std::endl;
    gobang_server_with_ai _server(HOST,USER,PASS,DBNAME,PORT);
    _server.start(server_port);
    return 0;
}