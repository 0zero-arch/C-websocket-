#ifndef __M_SRV_H__
#define __M_SRV_H__
#include "db.hpp"
#include "matcher.hpp"
#include "online.hpp"
#include "room.hpp"
#include "session.hpp"
#include "util.hpp"
#include "Redis.hpp"         //添加redis封装类
#include <thread>            // 多线程支持
#include <chrono>            // 时间支持
#define WWWROOT "./wwwroot/" // 客户端访问根目录
#include "ai_matcher.hpp"
#include "ai_opponent.hpp"
#include "content_filter.hpp"
class gobang_server
{
protected:
    std::string _web_root;                // 静态资源跟目录
    wsserver_t _wssrv;                    // websocket服务器核心对象
    user_table _ut;                       // 数据库管理句柄
    online_manager _om;                   // 在线用户管理句柄
    room_manager _rm;                     // 房间管理句柄、
    matcher _mm;                          // 匹配管理
    session_manager _sm;                  // 会话管理
    std::unique_ptr<redis_client> _redis; // redis客户端
private:
    //
    void file_handler(wsserver_t::connection_ptr &conn)
    {
        // 静态资源请求处理
        // 1.获取请求uri资源路径，了解客户端请求的页面文件名称
        websocketpp::http::parser::request req = conn->get_request();
        std::string uri = req.get_uri();
        // 2组合出文件实际路径
        std::string realpath = _web_root + uri; //./wwwroot/a/
        // 3.如果请求的是一个目录，增加一个后缀
        if (realpath.back() == '/')
            realpath += "login.html"; // 登录页面
        // 4读取文件内容
        Json::Value resp_json;
        std::string body;
        bool ret = file_util::read(realpath, body);
        // 1.文件不存在，读取文件内容失败，返回404
        if (ret == false)
        {
            body += "<html>";
            body += "<head>";
            body += "<meta charset='UTL-8'/>";
            body += "</head>";
            body += "<body>";
            body += "<h1>Not Found </h1>"; // 一级标题
            body += "</body>";
            conn->set_status(websocketpp::http::status_code::not_found);
            conn->set_body(body);
            return;
        }
        // 5.设置响应正文
        conn->set_body(body);
        conn->set_status(websocketpp::http::status_code::ok);
    }
    // HTTP 响应封装函数，用于向客户端发送 JSON 格式的 HTTP 响应。
    void http_resp(wsserver_t::connection_ptr &conn, bool result,
                   websocketpp::http::status_code::value code, const std::string &reason)
    {
        Json::Value resp_json;
        resp_json["result"] = result;
        resp_json["reason"] = reason;
        std::string resp_body;
        json_util::serialize(resp_json, resp_body);
        conn->set_status(code);
        conn->set_body(resp_body);
        conn->append_header("Content-Type", "application/json");
        return;
    }
    // 用户注册功能请求的处理
    void reg(wsserver_t::connection_ptr &conn)
    {
        websocketpp::http::parser::request req = conn->get_request(); // 获取full http请求对象
        // 1.获取到请求正文
        std::string req_body = conn->get_request_body();
        // 2.对正文进行json反序列化，得到用户名和密码
        Json::Value login_info;
        bool ret = json_util::unserialize(req_body, login_info);
        if (ret == false)
        {
            DLOG("反序列化注册信息失败");
            //
            return http_resp(conn, false, websocketpp::http::status_code::bad_request, "请求的正文格式错误");
        }
        // 3.进行数据库的用户新增操作
        if (login_info["username"].isNull() || login_info["password"].isNull())
        {
            DLOG("用户名密码不完整");
            return http_resp(conn, false, websocketpp::http::status_code::bad_request, "请输入用户名/密码");
        }
        ret = _ut.insert(login_info);
        if (ret == false)
        {
            DLOG("向数据库插入数据失败");
            return http_resp(conn, false, websocketpp::http::status_code::bad_request, "用户名以及被使用!");
        }
        return http_resp(conn, true, websocketpp::http::status_code::ok, "注册用户成功");
    }
    // 用户登录功能请求的处理
    void login(wsserver_t::connection_ptr &conn)
    {
        //
        DLOG("模拟压测login start!");
        // 1.获取请求正文，并进行json反序列化，得到用户名和密码
        std::string req_body = conn->get_request_body();
        Json::Value login_info;
        bool ret = json_util::unserialize(req_body, login_info);
        if (ret == false)
        {
            DLOG("反序列化登录信息失败");   //压力测试卡在这一行
            return http_resp(conn, false, websocketpp::http::status_code::bad_request, "请求的正文格式错误");
        }
        // 2.校验正文完整性，进行数据库的用户信息验证
        if (login_info["username"].isNull() || login_info["password"].isNull())
        {
            DLOG("用户名密码不完整");
            return http_resp(conn, false, websocketpp::http::status_code::bad_request, "请输入用户名密码");
        }
        ret = _ut.login(login_info);
        if (ret == false)
        {
            DLOG("用户名或者密码错误");
            return http_resp(conn, false, websocketpp::http::status_code::bad_request, "用户名密码错误");
        }
        // 3.数据库验证成功，給客户端创建session
        uint64_t uid = login_info["id"].asUInt64();
        session_ptr ssp = _sm.create_session(uid, LOGIN);
        if (ssp.get() == nullptr)
        {
            DLOG("创建会话失败");
            return http_resp(conn, false, websocketpp::http::status_code::internal_server_error, "创建会话失败");
        }
        // 设置定时时间
        _sm.set_session_expire_time(ssp->ssid(), SESSION_TIMEOUT);
        // 4.设置响应头部：Set-Cookie,将session通过cookie返回
        std::string cookie_ssid = "SSID=" + std::to_string(ssp->ssid());
        conn->append_header("Set-Cookie", cookie_ssid);
        return http_resp(conn, true, websocketpp::http::status_code::ok, "登录成功");
    }
    //
    bool get_cookie_val(const std::string &cookie_str, const std::string &key, std::string &val)
    {
        // 在cookie中根据key找到对应的val
        std::string sep = "; ";
        std::vector<std::string> cookie_arr;
        string_util::split(cookie_str, sep, cookie_arr);
        for (auto str : cookie_arr)
        {
            std::vector<std::string> tmp_arr;
            string_util::split(str, "=", tmp_arr);
            if (tmp_arr.size() != 2)
            {
                continue;
            }
            if (tmp_arr[0] == key)
            {
                val = tmp_arr[1]; // 传出型参数
                return true;
            }
        }
        return false;
    }
    // 用户信息获取功能请求的处理
    void info(wsserver_t::connection_ptr &conn)
    {
        Json::Value err_resp; //
        // 1.获取请求信息中的Cookie，
        std::string cookie_str = conn->get_request_header("Cookie");
        if (cookie_str.empty())
        {
            return http_resp(conn, true, websocketpp::http::status_code::bad_request, "找不到cookie信息，请重新登录");
        }
        // 从cookie中取出ssid
        std::string ssid_str;
        bool ret = get_cookie_val(cookie_str, "SSID", ssid_str);
        if (ret == false)
        {
            return http_resp(conn, true, websocketpp::http::status_code::bad_request, "找不到ssid信息，请重新登录");
        }
        // 在seesion会话管理中查找对应的会话信息/指针
        session_ptr ssp = _sm.get_session_by_ssid(std::stol(ssid_str));
        if (ssp.get() == nullptr)
        {
            return http_resp(conn, true, websocketpp::http::status_code::bad_request, "登录过期，请重新登录");
        }
        // 从数据库中取出用户信息，进行序列化发送給客户端
        uint64_t uid = ssp->get_user();
        Json::Value user_info;
        ret = _ut.select_by_id(uid, user_info);
        if (ret == false)
        {
            return http_resp(conn, true, websocketpp::http::status_code::bad_request, "找不到信息");
        }
        std::string body;
        json_util::serialize(user_info, body);
        conn->set_body(body);
        conn->append_header("Content-Type", "application/json");
        conn->set_status(websocketpp::http::status_code::ok);
        // 刷新session过期时间
        _sm.set_session_expire_time(ssp->ssid(), SESSION_TIMEOUT);
    }
    // HTTP请求的路由处理器，根据不同的请求方法（POST/GET）和URI路径，
    // 将请求分发给不同的处理函数
    void http_callback(websocketpp::connection_hdl hdl)
    {
        wsserver_t::connection_ptr conn = _wssrv.get_con_from_hdl(hdl); // 系统给我们传参，我们根据这个参数获取连接对象
        // 获取请求信息
        websocketpp::http::parser::request req = conn->get_request();
        std::string method = req.get_method();
        std::string uri = req.get_uri();
        if (method == "POST" && uri == "/reg")
        {
            return reg(conn); // 注册
        }
        else if (method == "POST" && uri == "/login")
        {
            return login(conn);
        }
        else if (method == "GET" && uri == "/info")
        {
            return info(conn); // 获取用户信息
        }
        else
        {
            return file_handler(conn);
        }
    }
    // 立即发送响应数据
    protected:
    void ws_resp(wsserver_t::connection_ptr conn, Json::Value &resp)
    {
        std::string body;
        json_util::serialize(resp, body);
        conn->send(body);
    }
    session_ptr get_session_by_cookie(wsserver_t::connection_ptr conn)
    {
        Json::Value err_resp;
        // 1.获取请求信息中的cookie，从cookie中获取ssid
        std::string cookie_str = conn->get_request_header("Cookie");
        if (cookie_str.empty())
        {
            err_resp["optype"] = "hall_ready";
            err_resp["reason"] = "没有找到cookie信息，需要重新登录";
            err_resp["result"] = false;
            ws_resp(conn, err_resp);
            return session_ptr(); // 返回一个空对象
        }
        // 1.5 从cookie中取出ssid
        std::string ssid_str;
        bool ret = get_cookie_val(cookie_str, "SSID", ssid_str);
        if (ret == false)
        {
            err_resp["optype"] = "hall_ready";
            err_resp["reason"] = "没有找到SSID信息，需要重新登录";
            err_resp["result"] = false;
            ws_resp(conn, err_resp);
            return session_ptr();
        }
        // 2.在session管理中查找对应的会话信息
        session_ptr ssp = _sm.get_session_by_ssid(std::stol(ssid_str));
        if (ssp.get() == nullptr)
        {
            err_resp["optype"] = "hall_ready";
            err_resp["reason"] = "没有找到session信息，需要重新登录";
            err_resp["result"] = false;
            ws_resp(conn, err_resp);
            return session_ptr();
        }
        return ssp;
    }
    private:
    void wsopen_game_hall(wsserver_t::connection_ptr conn)
    {
        Json::Value resp_json;
        // 1.登录验证
        session_ptr ssp = get_session_by_cookie(conn);
        if (ssp.get() == nullptr)
        {
            return;
        }
        // 2.判断当前客户端是否重复登录
        if (_om.is_in_game_hall(ssp->get_user()) || _om.is_in_game_room(ssp->get_user()))
        {
            resp_json["optype"] = "hall_ready";
            resp_json["reason"] = "玩家重复登录";
            resp_json["result"] = false;
            return ws_resp(conn, resp_json);
        }
        // 3.将当前客户端以及链接假如到游戏大厅中
        _om.enter_game_hall(ssp->get_user(), conn);
        // 4.給客户端响应游戏大厅链接建立成功
        resp_json["optype"] = "hall_ready";
        resp_json["result"] = true;
        ws_resp(conn, resp_json);
        _sm.set_session_expire_time(ssp->ssid(), SESSION_FOREVER);
    }
    void wsopen_game_room(wsserver_t::connection_ptr conn)
    {
        Json::Value resp_json;
        // 1.获取当前客户端的session
        session_ptr ssp = get_session_by_cookie(conn);
        if (ssp.get() == nullptr)
        {
            return;
        }
        // 2.当前用户是否已经在在线用户管理的房间或者游戏大厅中??
        if (_om.is_in_game_hall(ssp->get_user()) || _om.is_in_game_room(ssp->get_user()))
        {
            resp_json["optype"] = "room_ready";
            resp_json["reason"] = "玩家重复登录! "; //?
            resp_json["result"] = false;
            return ws_resp(conn, resp_json);
        }
        // 3.判读当前用户是否已经创建好了房间
        room_ptr rp = _rm.get_room_by_uid(ssp->get_user());
        if (rp.get() == nullptr)
        {
            resp_json["optype"] = "room_ready";
            resp_json["reason"] = "没有找到玩家的房间信息";
            resp_json["reason"] = false;
            return ws_resp(conn, resp_json);
        }
        // 4.将当前用户添加到在线用户管理的游戏房间中
        _om.enter_game_room(ssp->get_user(), conn);
        // 5.将session重新设置为永久存在
        _sm.set_session_expire_time(ssp->ssid(), SESSION_FOREVER);
        // 6.回复房间准备完毕
        resp_json["optype"] = "room_ready";
        resp_json["result"] = true;
        resp_json["room_id"] = (Json::UInt64)rp->id();
        resp_json["uid"] = (Json::UInt64)ssp->get_user();
        resp_json["white_id"] = (Json::UInt64)rp->get_white_user();
        resp_json["black_id"] = (Json::UInt64)rp->get_black_user();
        return ws_resp(conn, resp_json);
    }
    void wsopen_callback(websocketpp::connection_hdl hdl)
    {
        // websocket长连接建立成功之后的处理函数
        wsserver_t::connection_ptr conn = _wssrv.get_con_from_hdl(hdl);
        websocketpp::http::parser::request req = conn->get_request();
        std::string uri = req.get_uri();
        if (uri == "/hall")
        {
            return wsopen_game_hall(conn);
        }
        else if (uri == "/room")
        {
            return wsopen_game_room(conn);
        }
    }
    void wsclose_game_hall(wsserver_t::connection_ptr conn)
    {
        // 游戏大厅长连接断开的处理
        session_ptr ssp = get_session_by_cookie(conn);
        if (ssp.get() == nullptr)
        {
            return;
        }
        _om.exit_game_hall(ssp->get_user());
        _sm.set_session_expire_time(ssp->ssid(), SESSION_TIMEOUT);
    }
    void wsclose_game_room(wsserver_t::connection_ptr conn)
    {
        session_ptr ssp = get_session_by_cookie(conn);
        if (ssp.get() == nullptr)
        {
            return;
        }
        // 1.将玩家从在线用户管理中移除
        _om.exit_game_room(ssp->get_user());
        // 2.将session恢复时间管理周期，设置定时销毁
        _sm.set_session_expire_time(ssp->ssid(), SESSION_TIMEOUT);
        // 3.将玩家从游戏房间中移除，房间中的所有用户退出就会销毁房间
        _rm.remove_room_user(ssp->get_user());
    }
    void wsclose_callback(websocketpp::connection_hdl hdl)
    {
        DLOG("websocket链接断开，进入回调函数");    
        // websocket链接断开前的处理
        wsserver_t::connection_ptr conn = _wssrv.get_con_from_hdl(hdl);
        websocketpp::http::parser::request req = conn->get_request();
        std::string uri = req.get_uri();
        if (uri == "/hall")
        {
            return wsclose_game_hall(conn);
        }
        else if (uri == "/room")
        {
            return wsclose_game_room(conn);
        }
    }
    //
    protected:
    virtual void wsmsg_game_hall(wsserver_t::connection_ptr conn, wsserver_t::message_ptr msg)
    {
        Json::Value resp_json; //
        std::string resp_body; // 相应正文
        // 1.身份验证，当前客户端是哪个玩家
        session_ptr ssp = get_session_by_cookie(conn);
        if (ssp.get() == nullptr)
        {
            return;
        }
        // 2.获取请求信息
        std::string req_body = msg->get_payload();
        Json::Value req_json;
        bool ret = json_util::unserialize(req_body, req_json);
        if (ret == false)
        {
            resp_json["result"] = false;
            resp_json["reason"] = "请求信息解析失败";
            return ws_resp(conn, resp_json);
        }
        // 3.对于请求进行处理
        if (!req_json["optype"].isNull() && req_json["optype"].asString() == "match_start")
        {
            _mm.add(ssp->get_user());
            resp_json["optype"] = "match_start";
            resp_json["result"] = true;
            return ws_resp(conn, resp_json);
        }
        else if (!req_json["optype"].isNull() && req_json["optype"].asString() == "match_stop")
        {
            _mm.del(ssp->get_user());
            resp_json["optype"] = "match_stop";
            resp_json["result"] = true;
            return ws_resp(conn, resp_json);
        }
        resp_json["optype"] = "unknow";
        resp_json["reason"] = "请求类型未知";
        resp_json["result"] = false;
        return ws_resp(conn, resp_json);
    }
    protected:
    virtual void wsmsg_game_room(wsserver_t::connection_ptr conn, wsserver_t::message_ptr msg)
    {
        Json::Value resp_json;
        // 1.获取客户端session,识别客户端身份
        session_ptr ssp = get_session_by_cookie(conn);
        if (ssp.get() == nullptr)
        {
            DLOG("房间-没有找到会话信息");
            return;
        }
        // 2.获取客户端房间信息
        room_ptr rp = _rm.get_room_by_uid(ssp->get_user());
        if (rp.get() == nullptr)
        {
            resp_json["optype"] = "unknow";
            resp_json["reason"] = "没有找到玩家的房间信息";
            resp_json["result"] = false;
            DLOG("房间-没有找到玩家房间信息");
            return ws_resp(conn, resp_json);
        }
        // 3.对消息进行反序列化
        Json::Value req_json;
        std::string req_body = msg->get_payload();
        bool ret = json_util::unserialize(req_body, req_json);
        if (ret == false)
        {
            resp_json["optype"] = "unknow";
            resp_json["reason"] = "请求解析失败";
            resp_json["result"] = false;
            DLOG("房间-反序列化请求失败");
            return ws_resp(conn, resp_json);
        }
        DLOG("房间：收到房间请求，开始处理...");
        // 4.通过房间模块进行消息请求的处理
        if (req_json["optype"].asString() == "heartbeat") {
            // 处理心跳请求
            Json::Value resp_json;
            resp_json["optype"] = "heartbeat";
            resp_json["result"] = true;
            ws_resp(conn, resp_json);
            return;
        }
        return rp->handle_request(req_json);
    }
    //
    virtual void wsmsg_callback(websocketpp::connection_hdl hdl, wsserver_t::message_ptr msg)
    {
        // websocket长链接通信处理
        wsserver_t::connection_ptr conn = _wssrv.get_con_from_hdl(hdl);
        websocketpp::http::parser::request req = conn->get_request();
        std::string uri = req.get_uri();
        if (uri == "/hall")
        {
            return wsmsg_game_hall(conn, msg);
        }
        else if (uri == "/room")
        {
            return wsmsg_game_room(conn, msg);
        }
    }

public:
    gobang_server(const std::string &host,
                  const std::string &user,
                  const std::string &pass,
                  const std::string &dbname,
                  uint16_t port = 3306,
                  const std::string &wwwroot = WWWROOT
                  ) :  _web_root(wwwroot), _ut(host, user, pass, dbname, port),
                                    _rm(&_ut, &_om), _sm(&_wssrv), _mm(&_rm, &_ut, &_om)
    {
        _wssrv.set_access_channels(websocketpp::log::alevel::none);
        _wssrv.init_asio();
        _wssrv.set_reuse_addr(true);
        _wssrv.set_http_handler(
            std::bind(&gobang_server::http_callback,
                      this,
                      std::placeholders::_1));
        _wssrv.set_open_handler(
            std::bind(&gobang_server::wsopen_callback,
                      this,
                      std::placeholders::_1));
        _wssrv.set_close_handler(
            std::bind(&gobang_server::wsclose_callback,
                      this,
                      std::placeholders::_1));
        _wssrv.set_message_handler(
            std::bind(&gobang_server::wsmsg_callback,
                      this,
                      std::placeholders::_1,
                      std::placeholders::_2));
        DLOG("Redis客户端初始化成功");
    }
    // 启动服务器
    void start(int port)
    {
        _wssrv.listen(port);
        _wssrv.start_accept();
        _wssrv.run();
    }
};

class gobang_server_with_ai : public gobang_server {
private:
    AIMatchManager _ai_matcher;
    CompositeContentFilter _content_filter;
    std::map<uint64_t, GobangAI> _ai_opponents; // room_id -> AI引擎
    
public:
    gobang_server_with_ai(const std::string &host,
                          const std::string &user,
                          const std::string &pass,
                          const std::string &dbname,
                          uint16_t port = 3306,
                          const std::string &wwwroot = WWWROOT)
        : gobang_server(host, user, pass, dbname, port, wwwroot), 
          _ai_matcher(&_ut),
          _content_filter(nullptr) // 可以传入AI审核器
    {}
    
    // 重写匹配处理函数
    void wsmsg_game_hall(wsserver_t::connection_ptr conn, wsserver_t::message_ptr msg) override {
        // 处理大厅请求
        DLOG("大厅：收到大厅请求，开始处理...");
        Json::Value resp_json;
        session_ptr ssp = get_session_by_cookie(conn);
        if (ssp.get() == nullptr) return;
        
        std::string req_body = msg->get_payload();
        Json::Value req_json;
        if (!json_util::unserialize(req_body, req_json)) {
            resp_json["result"] = false;
            resp_json["reason"] = "请求解析失败";
            return ws_resp(conn, resp_json);
        }
        
        if (req_json["optype"].asString() == "match_start") {
            // 从数据库获取玩家统计数据
            Json::Value user_data, game_stats;
            _ut.select_by_id(ssp->get_user(), user_data);
            
            // 获取游戏统计数据
            if (!_ut.get_player_stats(ssp->get_user(), game_stats)) {
                // 如果没有统计数据，创建默认数据
                game_stats["total"] = 0;
                game_stats["wins"] = 0;
                game_stats["losses"] = 0;
                game_stats["win_rate"] = 0.5f;
                game_stats["recent_30_wins"] = 0;
                game_stats["aggressive_level"] = 50;
                game_stats["defensive_level"] = 50;
                game_stats["avg_move_time"] = 5.0f;
                _ut.update_player_stats(ssp->get_user(), game_stats);
            }
            
            // 使用AI匹配系统
            _ai_matcher.addPlayerFeature(user_data, game_stats);
            
            _mm.add(ssp->get_user());
            resp_json["optype"] = "match_start";
            resp_json["result"] = true;
            return ws_resp(conn, resp_json);
        }
        else if (req_json["optype"].asString() == "play_with_ai") {
            DLOG("后端建立与AI对战房间");
            // 新功能: 与AI对战
            int difficulty = req_json.get("difficulty", 3).asInt();
            // 确保难度在有效范围内
            difficulty = std::max(1, std::min(5, difficulty));
            
            room_ptr rp = _rm.create_room(ssp->get_user(), 0); // 0表示AI
            
            if (rp.get() != nullptr) {
                _ai_opponents[rp->id()] = GobangAI(difficulty);
                DLOG("创建一个房间和ai对象的映射");
                resp_json["optype"] = "play_with_ai";
                resp_json["result"] = true;
                resp_json["room_id"] = (Json::UInt64)rp->id();
                resp_json["difficulty"] = difficulty;
            } else {
                resp_json["optype"] = "play_with_ai";
                resp_json["result"] = false;
                resp_json["reason"] = "创建房间失败";
            }
            return ws_resp(conn, resp_json);
        }
        else if (req_json["optype"].asString() == "match_stop") {
            _mm.del(ssp->get_user());
            resp_json["optype"] = "match_stop";
            resp_json["result"] = true;
            return ws_resp(conn, resp_json);
        }
        else {
            resp_json["optype"] = "unknow";
            resp_json["reason"] = "请求类型未知";
            resp_json["result"] = false;
            return ws_resp(conn, resp_json);
        }
    }
    
    // 重写聊天处理函数
    Json::Value handle_chat_with_filter(Json::Value &req) {
        Json::Value json_resp = req;
        std::string msg = req["message"].asString();
        
        // 使用内容过滤器
        if (!_content_filter.isSafe(msg)) {
            json_resp["result"] = false;
            json_resp["reason"] = "消息包含不适当内容";
            return json_resp;
        }
        
        // 过滤消息
        std::string filtered_msg = _content_filter.filter(msg);
        json_resp["message"] = filtered_msg;
        json_resp["result"] = true;
        
        return json_resp;
    }
    
    // AI出招处理
    void handleAIMove(uint64_t room_id) {
        auto total_start = std::chrono::high_resolution_clock::now();
        DLOG("AI走棋：开始处理，room_id=%llu", room_id);
        
        auto it = _ai_opponents.find(room_id);
        if (it == _ai_opponents.end()) {
            DLOG("AI走棋：未找到AI对手，room_id=%llu", room_id);
            return;
        }
        
        room_ptr rp = _rm.get_room_by_rid(room_id);
        if (rp.get() == nullptr) {
            DLOG("AI走棋：未找到房间，room_id=%llu", room_id);
            return;
        }
        
        // 获取当前棋盘
        auto board_start = std::chrono::high_resolution_clock::now();
        DLOG("AI走棋：获取当前棋盘状态");
        auto board = rp->getBoard();
        auto board_end = std::chrono::high_resolution_clock::now();
        auto board_duration = std::chrono::duration_cast<std::chrono::milliseconds>(board_end - board_start).count();
        DLOG("AI走棋：获取棋盘耗时: %ld 毫秒", board_duration);
        
        it->second.setBoard(board);
        
        // AI计算最优着法
        auto ai_calc_start = std::chrono::high_resolution_clock::now();
        DLOG("AI走棋：开始计算最优着法");
        auto [ai_row, ai_col] = it->second.getMove();
        auto ai_calc_end = std::chrono::high_resolution_clock::now();
        auto ai_calc_duration = std::chrono::duration_cast<std::chrono::milliseconds>(ai_calc_end - ai_calc_start).count();
        DLOG("AI走棋：AI计算耗时: %ld 毫秒", ai_calc_duration);
        DLOG("AI走棋：计算完成，AI选择位置(row,col)=(%d,%d)", ai_row, ai_col);
        
        // 构造AI着法请求
        auto handle_start = std::chrono::high_resolution_clock::now();
        Json::Value ai_move;
        ai_move["optype"] = "put_chess";
        ai_move["room_id"] = (Json::UInt64)room_id;
        ai_move["uid"] = 0; // AI玩家ID
        ai_move["row"] = ai_row;
        ai_move["col"] = ai_col;
        DLOG("AI走棋：构造走棋请求，room_id=%llu, uid=0, row=%d, col=%d", 
              room_id, ai_row, ai_col);
        
        // 直接调用房间处理
        DLOG("AI走棋：调用房间处理走棋请求");
        rp->handle_request(ai_move);
        auto handle_end = std::chrono::high_resolution_clock::now();
        auto handle_duration = std::chrono::duration_cast<std::chrono::milliseconds>(handle_end - handle_start).count();
        
        auto total_end = std::chrono::high_resolution_clock::now();
        auto total_duration = std::chrono::duration_cast<std::chrono::milliseconds>(total_end - total_start).count();
        
        DLOG("AI走棋：房间处理耗时: %ld 毫秒", handle_duration);
        DLOG("AI走棋：处理完成，总耗时: %ld 毫秒", total_duration);
    }
    
    // 重写房间消息处理函数，添加AI对战支持
    void wsmsg_game_room(wsserver_t::connection_ptr conn, wsserver_t::message_ptr msg) {
        //
        DLOG("=== 进入子类 wsmsg_game_room（AI版本）===");  // 这行最重要，可以帮助我们确认是否调用了子类的函数
        Json::Value resp_json;
        // 1.获取客户端session,识别客户端身份
        session_ptr ssp = get_session_by_cookie(conn);
        if (ssp.get() == nullptr)
        {
            DLOG("房间-没有找到会话信息");
            return;
        }
        // 2.获取客户端房间信息
        room_ptr rp = _rm.get_room_by_uid(ssp->get_user());
        if (rp.get() == nullptr)
        {
            resp_json["optype"] = "unknow";
            resp_json["reason"] = "没有找到玩家的房间信息";
            resp_json["result"] = false;
            DLOG("房间-没有找到玩家房间信息");
            return ws_resp(conn, resp_json);
        }
        // 3.对消息进行反序列化
        Json::Value req_json;
        std::string req_body = msg->get_payload();
        bool ret = json_util::unserialize(req_body, req_json);
        if (ret == false)
        {
            resp_json["optype"] = "unknow";
            resp_json["reason"] = "请求解析失败";
            resp_json["result"] = false;
            DLOG("房间-反序列化请求失败");
            return ws_resp(conn, resp_json);
        }
        DLOG("房间：收到房间请求，optype=%s, room_id=%llu, uid=%llu", 
              req_json["optype"].asString().c_str(), 
              req_json["room_id"].asUInt64(), 
              req_json["uid"].asUInt64());
        
        // 4.通过房间模块进行消息请求的处理
        if (req_json["optype"].asString() == "heartbeat") {
            // 处理心跳请求
            Json::Value resp_json;
            resp_json["optype"] = "heartbeat";
            resp_json["result"] = true;
            ws_resp(conn, resp_json);
            return;
        }
        rp->handle_request(req_json);
        
        DLOG("ai核心接口数据");
        //WebSocket连接在创建AI房间后3秒就断了，
        //但后端还在继续处理走棋请求，这些请求无法送达前端。
        // 5.如果是走棋请求且该房间是AI对战房间，触发AI走棋
        if (req_json["optype"].asString() == "put_chess") {
            uint64_t room_id = rp->id();
            uint64_t uid = req_json["uid"].asUInt64();
            int row = req_json["row"].asInt();
            int col = req_json["col"].asInt();
            DLOG("房间：收到走棋请求，room_id=%llu, uid=%llu, row=%d, col=%d", 
                  room_id, uid, row, col);
            
            auto it = _ai_opponents.find(room_id);
            if (it != _ai_opponents.end()) {
                DLOG("房间：检测到AI对战房间，准备触发AI走棋");
                // 检查游戏是否结束
                // 获取房间状态，如果游戏未结束，触发AI走棋
                // 使用异步延迟，让玩家的走棋消息先广播出去
                std::thread([this, room_id]() {
                    // 延迟500ms，确保玩家走棋消息先广播
                    std::this_thread::sleep_for(std::chrono::milliseconds(500));
                    DLOG("线程：开始处理AI走棋，room_id=%llu", room_id);
                    this->handleAIMove(room_id);
                }).detach();
            } else {
                DLOG("房间：不是AI对战房间，跳过AI走棋");
            }
        }
    }


    
};

#endif