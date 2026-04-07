#ifndef __CONTENT_FILTER_H__
#define __CONTENT_FILTER_H__

#include <string>
#include <vector>
#include <jsoncpp/json/json.h>
#include <curl/curl.h>

/**
 * 本地敏感词过滤器
 * 使用简单的字符串匹配检测敏感词
 */
class LocalSensitiveFilter {
private:
    std::vector<std::string> _sensitive_words = { // 本地敏感词库
        "垃圾", "傻逼", "滚", "臭", "废物", "缺德", "傻x",
        "sb", "tm", "nmd", "mmp", "jjyy"
    };
    
    /**
     * 检查文本是否包含敏感词
     * @param text 要检查的文本
     * @return 是否包含敏感词
     */
    bool containsSensitiveWord(const std::string& text) {
        for (const auto& word : _sensitive_words) { // 遍历所有敏感词
            if (text.find(word) != std::string::npos) { // 检查是否包含敏感词
                return true;
            }
        }
        return false;
    }
    
public:
    /**
     * 检查消息是否安全
     * @param message 要检查的消息
     * @return 是否安全
     */
    bool isSafe(const std::string& message) {
        return !containsSensitiveWord(message); // 不包含敏感词即为安全
    }
    
    /**
     * 过滤消息中的敏感词
     * @param message 要过滤的消息
     * @return 过滤后的消息
     */
    std::string filterMessage(const std::string& message) {
        std::string filtered = message; // 复制原始消息
        for (const auto& word : _sensitive_words) { // 遍历所有敏感词
            size_t pos = 0;
            while ((pos = filtered.find(word, pos)) != std::string::npos) { // 查找敏感词
                std::string replacement(word.length(), '*'); // 生成相同长度的星号
                filtered.replace(pos, word.length(), replacement); // 替换敏感词
                pos += replacement.length(); // 更新位置
            }
        }
        return filtered; // 返回过滤后的消息
    }
};

/**
 * 外部AI内容审核器
 * 调用第三方API进行内容审核
 */
class AIContentModerator {
private:
    std::string _api_key; // API密钥
    std::string _api_endpoint; // API端点

    /**
     * 调用远程AI审核API
     * @param text 要审核的文本
     * @return 审核结果
     */
    Json::Value callModerationAPI(const std::string& text);
    
public:
    /**
     * 构造函数
     * @param api_key API密钥
     * @param endpoint API端点
     */
    AIContentModerator(const std::string& api_key, const std::string& endpoint)
        : _api_key(api_key), _api_endpoint(endpoint) {}

    /**
     * 检查内容是否安全
     * @param message 要检查的消息
     * @return 是否安全
     */
    bool isContentSafe(const std::string& message) {
        Json::Value result = callModerationAPI(message); // 调用API
        return result["safe"].asBool(); // 返回安全状态
    }

    /**
     * 获取风险等级
     * @param message 要检查的消息
     * @return 风险等级 (0-100)
     */
    int getRiskLevel(const std::string& message) {
        Json::Value result = callModerationAPI(message); // 调用API
        return result.get("risk_level", 0).asInt(); // 返回风险等级
    }
};

/**
 * 调用远程AI审核API的实现
 * @param text 要审核的文本
 * @return 审核结果
 */
inline Json::Value AIContentModerator::callModerationAPI(const std::string& text) {
    Json::Value result; // 初始化结果
    // 这是伪代码，实际需要使用curl或其他HTTP库
    // 可以集成: 百度内容审核、腾讯云内容安全、阿里云绿网等
    // 返回格式:
    // {
    //   "safe": true/false,
    //   "risk_level": 0-100,
    //   "categories": ["暴力", "色情", "政治", ...],
    //   "confidence": 0.95
    // }
    result["safe"] = true; // 默认安全
    result["risk_level"] = 0; // 默认风险等级为0
    return result;
};

/**
 * 组合内容过滤器
 * 结合本地敏感词过滤和AI内容审核
 */
class CompositeContentFilter {
private:
    LocalSensitiveFilter _local_filter; // 本地敏感词过滤器
    AIContentModerator* _ai_filter; // AI内容审核器
    
public:
    /**
     * 构造函数
     * @param ai_filter AI内容审核器指针
     */
    CompositeContentFilter(AIContentModerator* ai_filter = nullptr)
        : _ai_filter(ai_filter) {}
    
    /**
     * 检查消息是否安全
     * @param message 要检查的消息
     * @return 是否安全
     */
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
    
    /**
     * 过滤消息中的敏感词
     * @param message 要过滤的消息
     * @return 过滤后的消息
     */
    std::string filter(const std::string& message) {
        return _local_filter.filterMessage(message); // 使用本地过滤器
    }
};

#endif
