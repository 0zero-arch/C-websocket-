#ifndef __M_LOGGER_H__
#define __M_LOGGER_H__

//该文件用来实现日志功能,作为辅助工具
#include <stdio.h>
#include <time.h> //这个头文件包含了处理日期和时间的函数原型，如获取当前时间、格式化时间等
#include <mutex>   // 用于日志文件的线程安全

// 日志文件指针
static FILE* mysql_log_file = NULL;
static std::mutex mysql_log_mutex;

// 初始化MySQL日志文件
static void init_mysql_log() {
    if (mysql_log_file == NULL) {
        std::lock_guard<std::mutex> lock(mysql_log_mutex);
        if (mysql_log_file == NULL) {
            mysql_log_file = fopen("mysql.log", "a");
            if (mysql_log_file == NULL) {
                fprintf(stderr, "无法打开mysql.log文件\n");
            }
        }
    }
}

// 关闭MySQL日志文件
static void close_mysql_log() {
    if (mysql_log_file != NULL) {
        std::lock_guard<std::mutex> lock(mysql_log_mutex);
        if (mysql_log_file != NULL) {
            fclose(mysql_log_file);
            mysql_log_file = NULL;
        }
    }
}

//日志级别定义
#define INF 0  //信息级别  
#define DBG 1  //调试级别
#define LOG_ERR 2  //错误级别
#define DEFAULT_LOG_LEVEL INF //默认日志级别为INF

//核心日志宏
//输出带时间、文件名和行号的日志信息，格式为：[时间 文件名:行号] 日志内容
#define LOG(level,format,...) \
    do{ \
        if(DEFAULT_LOG_LEVEL > level) break; \
        time_t t = time(NULL); \
        struct tm* lt = localtime(&t); \
        char buf[32] = {0}; \
        strftime(buf,31,"%H:%M:%S",lt); \
        fprintf(stdout,"[%s %s:%d] " format "\n",buf,__FILE__,__LINE__,##__VA_ARGS__); \
    }while(0)

// MySQL专用日志宏，同时输出到标准输出和mysql.log文件
#define MYSQL_LOG(format,...) \
    do{ \
        time_t t = time(NULL); \
        struct tm* lt = localtime(&t); \
        char buf[32] = {0}; \
        strftime(buf,31,"%Y-%m-%d %H:%M:%S",lt); \
        // 输出到标准输出 \
        fprintf(stdout,"[%s %s:%d] [MySQL] " format "\n",buf,__FILE__,__LINE__,##__VA_ARGS__); \
        // 输出到mysql.log文件 \
        init_mysql_log(); \
        if (mysql_log_file != NULL) { \
            std::lock_guard<std::mutex> lock(mysql_log_mutex); \
            if (mysql_log_file != NULL) { \
                fprintf(mysql_log_file,"[%s %s:%d] [MySQL] " format "\n",buf,__FILE__,__LINE__,##__VA_ARGS__); \
                fflush(mysql_log_file); \
            } \
        } \
    }while(0)

#define IOG(format,...) LOG(INF,format,##__VA_ARGS__)
#define DLOG(format,...) LOG(DBG,format,##__VA_ARGS__)
#define ELOG(format,...) LOG(LOG_ERR,format,##__VA_ARGS__)

//使用示例
// ILOG("用户登录");        // 信息：正常流程记录
// DLOG("缓存命中率: %d%%", 85); // 调试：开发调试用  
// ELOG("文件打开失败");    // 错误：异常情况记录
// MYSQL_LOG("执行SQL: %s", sql); // MySQL专用日志

#endif