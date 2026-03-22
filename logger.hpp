#ifndef __M_LOGGER_H__
#define __M_LOGGER_H__

//该文件用来实现日志功能,作为辅助工具
#include <stdio.h>
#include <time.h> //这个头文件包含了处理日期和时间的函数原型，如获取当前时间、格式化时间等

//日志级别定义
#define INF 0  //信息级别  
#define DBG 1  //调试级别
#define LOG_ERR 2  //错误级别
#define DEFAULT_LOG_LEVEL INF //默认日志级别为INF
//核心日志宏
//输出带时间、文件名和行号的日志信息，格式为：[时间 文件名:行号] 日志内容
#define LOG(level,format,...) do{\
            if(DEFAULT_LOG_LEVEL > level) break;\
            time_t t = time(NULL);\
            struct tm* lt = localtime(&t);\
            char buf[32] = {0};\
            strftime(buf,31,"%H:%M:%S",lt);\
            fprintf(stdout,"[%s %s:%d] " format "\n",buf,__FILE__,__LINE__,##__VA_ARGS__);\
}while(0)
#define IOG(format,...) LOG(INF,format,##__VA_ARGS__)
#define DLOG(format,...) LOG(DBG,format,##__VA_ARGS__)
#define ELOG(format,...) LOG(LOG_ERR,format,##__VA_ARGS__) //这个##__VA_ARGS__是一个预处理器宏，用于处理可变参数的情况。当调用LOG宏时，如果没有提供可变参数，##__VA_ARGS__会被替换为空，从而避免了编译错误。这种用法允许我们在调用LOG宏时既可以提供可变参数，也可以不提供可变参数。

//使用示例
// ILOG("用户登录");        // 信息：正常流程记录
// DLOG("缓存命中率: %d%%", 85); // 调试：开发调试用  
// ELOG("文件打开失败");    // 错误：异常情况记录

#endif