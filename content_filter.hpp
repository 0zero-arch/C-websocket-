#ifndef __CONTENT_FILTER_H__
#define __CONTENT_FILTER_H__

#include <string>
#include <vector>
#include <jsoncpp/json/json.h>
#include <curl/curl.h>

// 本地敏感词库
class LocalSensitiveFilter {
private:
    std::vector<std::string> _sensitive_words = {
        "垃圾", "傻逼", "滚", "臭", "废物", "缺德", "傻x",
        "sb", "tm", "nmd", "mmp", "jjyy"
    };
    
    // Aho-Corasick 自动机 (简化版)
    bool containsSensitiveWord(const std::string& text) {
        for (const auto& word : _sensitive_words) {
            if (text.find(word) != std::string::npos) {
                return true;
            }
        }
        return false;
    }
    
public:
    bool isSafe(const std::string& message) {
        return !containsSensitiveWord(message);
    }
    
    std::string filterMessage(const std::string& message) {
        std::string filtered = message;
        for (const auto& word : _sensitive_words) {
            size_t pos = 0;
            while ((pos = filtered.find(word, pos)) != std::string::npos) {
                std::string replacement(word.length(), '*');
                filtered.replace(pos, word.length(), replacement);
                pos += replacement.length();
            }
        }
        return filtered;
    }
};

// 外部AI内容审核 (调用第三方API)
class AIContentModerator {
private:
    std::string _api_key;
    std::string _api_endpoint;

    // 调用远程AI审核API (示例: 使用libcurl)
    Json::Value callModerationAPI(const std::string& text);
    
public:
    AIContentModerator(const std::string& api_key, const std::string& endpoint)
        : _api_key(api_key), _api_endpoint(endpoint) {}

    bool isContentSafe(const std::string& message) {
        Json::Value result = callModerationAPI(message);
        return result["safe"].asBool();
    }

    int getRiskLevel(const std::string& message) {
        Json::Value result = callModerationAPI(message);
        return result.get("risk_level", 0).asInt();
    }
};

// AIContentModerator::callModerationAPI 方法实现
inline Json::Value AIContentModerator::callModerationAPI(const std::string& text) {
    Json::Value result;
    // 这是伪代码，实际需要使用curl或其他HTTP库
    // 可以集成: 百度内容审核、腾讯云内容安全、阿里云绿网等
    // 返回格式:
    // {
    //   "safe": true/false,
    //   "risk_level": 0-100,
    //   "categories": ["暴力", "色情", "政治", ...],
    //   "confidence": 0.95
    // }
    result["safe"] = true;
    result["risk_level"] = 0;
    return result;
};

// 组合审核器
class CompositeContentFilter {
private:
    LocalSensitiveFilter _local_filter;
    AIContentModerator* _ai_filter;
    
public:
    CompositeContentFilter(AIContentModerator* ai_filter = nullptr)
        : _ai_filter(ai_filter) {}
    
    bool isSafe(const std::string& message) {
        // 第一道防线: 本地快速检查
        if (!_local_filter.isSafe(message)) {
            return false;
        }
        
        // 第二道防线: AI审核 (可选)
        if (_ai_filter != nullptr && _ai_filter->getRiskLevel(message) > 70) {
            return false;
        }
        
        return true;
    }
    
    std::string filter(const std::string& message) {
        return _local_filter.filterMessage(message);
    }
};

#endif