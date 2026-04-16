#ifndef __M_UTIL_H__
#define __M_UTIL_H__

// 首先包含标准库头文件
#include <iostream>
#include <sstream>
#include <fstream>  //这个头文件包含了文件输入输出流的类定义，如std::ifstream、std::ofstream和std::fstream等，用于处理文件的读写操作
#include <string>
#include <memory>
#include <vector>
#include <cstdint> //这个头文件包含了固定宽度整数类型的定义，如int8_t、uint16_t、int32_t等，用于确保整数类型具有特定的位数和符号属性
#include <ios>      // 解决std::basic_ios相关的编译错误
#include <locale>   // 解决std::locale相关的编译错误

// 然后包含自定义头文件
#include "logger.hpp"

// 最后包含第三方库头文件
#include <jsoncpp/json/json.h>
#include <mysql/mysql.h>

#include <websocketpp/server.hpp>
#include <websocketpp/config/asio_no_tls.hpp>

typedef websocketpp::server<websocketpp::config::asio> wsserver_t;

//MYSQL API封装
class mysql_util
{
public:
    //此接口实现连接MySQL服务器并返回MYSQL句柄，失败返回nullptr
    static MYSQL *mysql_create(const std::string &host,
        const std::string &username,
        const std::string &password,
        const std::string &dbname,
        uint16_t port = 3306)
        {
            //MYSQL操作句柄初始化
            MYSQL *mysql = mysql_init(NULL);
            if(mysql == nullptr)
            {
                //
                ELOG("mysql init failed"); 
                return NULL;
            }
            //连接MySQL服务器
            if(mysql_real_connect(mysql,
                host.c_str(),
                username.c_str(),
                password.c_str(),
            dbname.c_str(), port ,NULL,0) == nullptr)
            {
                ELOG("connect mysql server failed : %s",mysql_error(mysql));
                mysql_close(mysql); //关闭MYSQL句柄，释放资源
                return NULL;
            }
            //设置客户端字符集
            if(mysql_set_character_set(mysql,"utf8") != 0)
            {
                ELOG("set client character failed : %s",mysql_error(mysql));
                mysql_close(mysql);
                return NULL;
            }
            return mysql;
        }
    //此接口具体实现mysql语句，参数需要传入所需要执行的sql语句
    static bool mysql_exec(MYSQL* mysql,const std::string &sql)
    {
        int ret = mysql_query(mysql,sql.c_str());
        if(ret != 0)
        {
            ELOG("%s\n",sql.c_str());
            ELOG("mysql query failed : %s\n",mysql_error(mysql));
            return false;
        }
        return true;
    }
    //如果mysql操做是查询的化需要单独处理
    //这里由用户在主程序中自己调用...
    
    //销毁句柄，释放资源
    static void mysql_destroy(MYSQL *mysql)
    {
        if(mysql != NULL)
        {
            mysql_close(mysql);
        }
        return;
    }
};

//Json-cpp 的API进行封装
class json_util
{
public:
    //序列化
    static bool serialize(const Json::Value &root,std::string &str)
    {
        Json::StreamWriterBuilder swb; //工厂类对象
        std::unique_ptr<Json::StreamWriter> sw(swb.newStreamWriter());
        std::stringstream ss;
        int ret = sw->write(root,&ss);
        if(ret != 0)
        {
            //输出失败信息
            ELOG("json serialize failed!!");
            return false;
        }
        str = ss.str();  //作为输出型参数传出
        return true; 
    }
    //反序列化操作
    static bool unserialize(const std::string &str,Json::Value &root)
    {
        Json::CharReaderBuilder crb; //工厂类对象，工厂模式
        std::unique_ptr<Json::CharReader> cr(crb.newCharReader());
        std::string err; //错误信息获取
        bool ret = cr->parse(str.c_str(),str.c_str() + str.size(),&root,&err);
        if(ret == false)
        {
            ELOG("json unserialize failed: %s",err.c_str());
            return false;
        }
        return true;
    }
};

//string split的封装
class string_util
{
public:
    static int split(const std::string &src,const std::string &sep,std::vector<std::string> &res)
    {
        size_t pos,idx = 0;
        while(idx < src.size())
        {
            pos = src.find(sep,idx); //从idx以及之后寻找sep
            if(pos == std::string::npos)
            {
                res.push_back(src.substr(idx)); //从idx到最后
                break;
            }
            //这个主要用来处理一开始的时候就碰到分割符，或者说碰到连续分隔符的情况吧
            if(pos == idx)
            {
                idx += sep.size();
                continue;
            }
            res.push_back(src.substr(idx,pos - idx));
            idx = pos + sep.size();
        }
        return res.size();
    }
};

//File read的封装
class file_util{
public:
    //读取文件到字符串
    static bool read(const std::string &filename,std::string &body)
    {
        std::ifstream ifs(filename,std::ios::binary);
        if(ifs.is_open() == false)
        {
            ELOG("%s file open failed!!",filename.c_str());
            return false;
        }
        size_t fsize = 0;
        ifs.seekg(0,std::ios::end); //将文件指针移动到文件末尾
        fsize = ifs.tellg(); //获取当前file Pointer的位置
        ifs.seekg(0,std::ios::beg); //再把文件指针移动回文件开头，准备读取
        body.resize(fsize); 
        //这里不是使用body.c_str的原因是这个接口返回的是一个const char*的类型，不允许修改空间。
        ifs.read(&body[0],fsize);
        if(ifs.good() == false)
        {
            //
            ELOG("read %s file content failed!",filename.c_str());
            ifs.close();
            return false;
        }
        ifs.close();
        return true;
    }
};

#endif