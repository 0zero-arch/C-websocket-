#ifndef __M_SS_H__
#define __M_SS_H__
#include "util.hpp"
#include <unordered_map>
#include <websocketpp/server.hpp>
#include <websocketpp/config/asio_no_tls.hpp> //
#include "Redis.hpp"

typedef enum {UNLOGIN,LOGIN} ss_statu;  
class session
{
private:
    uint64_t _ssid; //标识符
    uint64_t _uid;  //session对应的用户ID
    ss_statu _statu;  //用户状态：未登录，已登录
    wsserver_t::timer_ptr _tp;  //session关联的定时器 websocketpp 库提供

public:
    session(uint64_t ssid) : _ssid(ssid){ DLOG("SESSION %p 被创建!!",this);}
    ~session() { DLOG("SESSION %p 被释放!!",this);}    
    uint64_t ssid() { return _ssid; }
    void set_statu(ss_statu statu) { _statu = statu; }
    void set_user(uint64_t uid) { _uid = uid; }
    uint64_t get_user() { return _uid; }
    bool is_login() { return (_statu == LOGIN); }
    void set_timer(const wsserver_t::timer_ptr &tp) { _tp = tp; }
    wsserver_t::timer_ptr& get_timer() { return _tp; }
};

#define SESSION_TIMEOUT 30000
#define SESSION_FOREVER -1
using session_ptr = std::shared_ptr<session>;
class session_manager
{
private:
    uint64_t _next_ssid;
    std::mutex _mutex; //多线程加锁保护
    std::unordered_map<uint64_t,session_ptr> _session; //会话管理
    wsserver_t *_server;  //
public:
    session_manager(wsserver_t *srv): _next_ssid(1), _server(srv)
    {
        DLOG("session管理器初始化完毕! ");
    }
    ~session_manager()
    {
        DLOG("session管理器即将销毁! ");
    }
    //创建会话
    session_ptr create_session(uint64_t uid,ss_statu statu)
    {
        std::unique_lock<std::mutex> lock(_mutex);
        session_ptr ssp(new session(_next_ssid));
        ssp->set_statu(statu);
        ssp->set_user(uid);
        _session.insert(std::make_pair(_next_ssid,ssp));
        //存入Redis
        redis_client redis;
        redis.create_session(_next_ssid,uid,SESSION_TIMEOUT);
        _next_ssid++;   //这个是为什么需要加锁的原因，防止被多个线程同时读取和修改
        return ssp;
    }
    void append_session(const session_ptr &ssp)
    {
        std::unique_lock<std::mutex> lock(_mutex);
        //将这个会话管理起来即可
        _session.insert(std::make_pair(ssp->ssid(),ssp));
    }
    //通过会话id得到会话指针
    session_ptr get_session_by_ssid(uint64_t ssid)
    {
        std::unique_lock<std::mutex> lock(_mutex);
        //1. 先查内存，  redis价值体现在集群部署时候
        auto it = _session.find(ssid);
        if(it == _session.end())
        {
            return session_ptr();
        }
        return it->second;
        //2. 内存没有，则查redis
        redis_client redis;
        auto uid_opt = redis.get_session(ssid);
        if(!uid_opt)
        {
            return session_ptr();
        }
        //3. 重建内存缓存
        session_ptr ssp(new session(ssid));
        ssp->set_user(*uid_opt);
        ssp->set_statu(LOGIN);
        
        _session.insert(std::make_pair(ssid,ssp));
        return ssp;
    }
    //remove session
    void remove_session(uint64_t ssid)
    {
        std::unique_lock<std::mutex> lock(_mutex);
        _session.erase(ssid);  //指针指针的引用计数--...
    }
    void set_session_expire_time(uint64_t ssid,int ms)
    {
        //依赖与websocketpp的定时器来完成session生命周期的管理
        //登录之后，创建session,session需要在指定时间无通信后删除
        //但是当进入游戏大厅，或者游戏房间，这个session就应该永久存在
        //等到退出游戏大厅，或者游戏房间，这个session应该被重新设置为淋湿，在长时间无通信后被删除
        session_ptr ssp = get_session_by_ssid(ssid);
        if(ssp.get() == nullptr)
            return;
        wsserver_t::timer_ptr tp = ssp->get_timer();
        if(tp.get() == nullptr && ms == SESSION_FOREVER)
        {
            return;
        }
        else if(tp.get() == nullptr && ms == SESSION_FOREVER)
        {
            //在session永久存在的情况下，设置指定时间后删除的定时任务
            wsserver_t::timer_ptr tmp_tp = _server->set_timer(ms,
                std::bind(&session_manager::remove_session,this,ssid));
            ssp->set_timer(tmp_tp);   
        }
        else if(tp.get() != nullptr && ms == SESSION_FOREVER)
        {
            //在session设置了定时删除的情况下，将session设置为永久存在
            tp->cancel();   //定时器的取消，会导致定时任务立即被执行
            ssp->set_timer(wsserver_t::timer_ptr());  //??
            _server->set_timer(0,std::bind(&session_manager::append_session,this,ssp));
        }
        else if(tp.get() != nullptr && ms != SESSION_FOREVER)
        {
            //在session设置了定时删除的情况下，将session重置删除时间
            tp->cancel(); //...
            ssp->set_timer(wsserver_t::timer_ptr());
            _server->set_timer(0,std::bind(&session_manager::append_session,this,ssp));

            wsserver_t::timer_ptr tmp_tp = _server->set_timer(ms,
                std::bind(&session_manager::remove_session,this,ssp->ssid()));
            ssp->set_timer(tmp_tp);
        }
    }
};

#endif