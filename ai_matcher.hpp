#ifndef __AI_MATCHER_H__
#define __AI_MATCHER_H__

#include <map>
#include <vector>
#include <jsoncpp/json/json.h>
#include "util.hpp"
#include "db.hpp"

/**
 * 玩家特征向量
 * 存储玩家的各种游戏相关特征
 */
struct PlayerFeature {
    uint64_t uid;             // 玩家ID
    float win_rate;           // 胜率
    float avg_move_time;      // 平均思考时间
    int aggressive_level;     // 进攻等级 0-100
    int defensive_level;      // 防守等级 0-100
    int total_games;          // 总游戏数
    int recent_30_wins;       // 最近30局胜利数
    float skill_level;        // 综合技能等级
};

/**
 * AI匹配评分器
 * 负责计算玩家之间的匹配度和提取玩家特征
 */
class AIMatchScorer {

public:
    /**
     * 计算两个玩家的匹配度
     * @param p1 玩家1的特征
     * @param p2 玩家2的特征
     * @return 匹配度分数 (0-1, 1表示完全匹配)
     */
    float calculateMatchScore(const PlayerFeature& p1, const PlayerFeature& p2) {
        float score = 0.0f; // 初始化匹配分数
        
        // 1. 胜率相近度 (权重: 30%)
        float win_rate_diff = std::abs(p1.win_rate - p2.win_rate); // 胜率差异
        float win_rate_score = (1.0f - std::min(win_rate_diff / 0.3f, 1.0f)) * 0.3f; // 胜率相近度得分
        
        // 2. 技能等级相近度 (权重: 40%)
        float skill_diff = std::abs(p1.skill_level - p2.skill_level); // 技能等级差异
        float skill_score = (1.0f - std::min(skill_diff / 5.0f, 1.0f)) * 0.4f; // 技能等级相近度得分
        
        // 3. 风格互补度 (权重: 30%)
        // 进攻型vs防守型配对效果更好
        float aggr_compat = 1.0f - std::abs(p1.aggressive_level - p2.aggressive_level) / 200.0f; // 进攻风格互补度
        float compat_score = aggr_compat * 0.3f; // 风格互补度得分
        
        score = win_rate_score + skill_score + compat_score; // 总得分
        return score;
    }

public:
    /**
     * 从玩家信息生成特征向量
     * @param user_data 用户基本信息
     * @param game_stats 游戏统计数据
     * @return 玩家特征向量
     */
    PlayerFeature extractFeatures(const Json::Value& user_data, 
                                   const Json::Value& game_stats) {
        PlayerFeature feat; // 初始化特征向量
        feat.uid = user_data["id"].asUInt64(); // 设置玩家ID
        feat.total_games = game_stats.get("total", 0).asInt(); // 设置总游戏数
        int wins = game_stats.get("wins", 0).asInt(); // 获取获胜次数
        feat.win_rate = feat.total_games > 0 ? 
                        (float)wins / feat.total_games : 0.5f; // 计算胜率，默认为0.5
        feat.recent_30_wins = game_stats.get("recent_30_wins", 0).asInt(); // 设置最近30局胜利数
        
        // 计算技能等级 (基于胜率、最近表现和总游戏数)
        float recent_performance = (float)feat.recent_30_wins / 30.0f; // 最近30局表现
        float experience_factor = std::min((float)feat.total_games / 100.0f, 1.0f); // 经验因子
        feat.skill_level = (feat.win_rate * 0.5f + 
                          recent_performance * 0.3f + 
                          experience_factor * 0.2f) * 10.0f; // 综合技能等级 (0-10分)
        
        // 估算玩家风格 (实际应该通过棋步分析)
        feat.aggressive_level = game_stats.get("aggressive_level", 50).asInt(); // 进攻等级，默认为50
        feat.defensive_level = game_stats.get("defensive_level", 50).asInt(); // 防守等级，默认为50
        feat.avg_move_time = game_stats.get("avg_move_time", 5.0f).asFloat(); // 平均思考时间，默认为5.0秒
        
        return feat; // 返回特征向量
    }
    
    /**
     * 给定玩家，从队列中选择最优对手
     * @param target 目标玩家特征
     * @param candidates 候选玩家特征列表
     * @return 最优对手的UID
     */
    uint64_t findBestMatch(const PlayerFeature& target, 
                          const std::vector<PlayerFeature>& candidates) {
        if (candidates.empty()) return 0; // 没有候选玩家，返回0
        
        float best_score = -1.0f; // 初始化最佳分数
        uint64_t best_uid = 0; // 初始化最佳对手UID
        
        // 遍历所有候选玩家
        for (const auto& cand : candidates) {
            float score = calculateMatchScore(target, cand); // 计算匹配度
            if (score > best_score) { // 找到更好的匹配
                best_score = score;
                best_uid = cand.uid;
            }
        }
        
        // 只有匹配度超过0.6才认为是有效匹配
        return best_score > 0.6f ? best_uid : 0;
    }
};

/**
 * AI智能匹配管理器
 * 管理玩家特征和匹配过程
 */
class AIMatchManager {
private:
    std::map<uint64_t, PlayerFeature> _player_features; // 玩家特征映射
    AIMatchScorer _scorer; // 匹配评分器
    user_table* _ut; // 用户表指针
    
public:
    /**
     * 构造函数
     * @param ut 用户表指针
     */
    AIMatchManager(user_table* ut) : _ut(ut) {}
    
    /**
     * 添加玩家特征
     * @param user_data 用户基本信息
     * @param stats 游戏统计数据
     */
    void addPlayerFeature(const Json::Value& user_data, const Json::Value& stats) {
        PlayerFeature feat = _scorer.extractFeatures(user_data, stats); // 提取特征
        _player_features[feat.uid] = feat; // 存储特征
    }
    
    /**
     * AI匹配两个玩家
     * @param uid1 玩家1的UID
     * @param uid2 玩家2的UID
     * @return 配对结果，第一个元素是白棋玩家UID，第二个是黑棋玩家UID
     */
    std::pair<uint64_t, uint64_t> smartMatch(uint64_t uid1, uint64_t uid2) {
        auto it1 = _player_features.find(uid1); // 查找玩家1的特征
        auto it2 = _player_features.find(uid2); // 查找玩家2的特征
        
        if (it1 == _player_features.end() || it2 == _player_features.end()) {
            return {uid1, uid2}; // 降级使用原始配对
        }
        
        // 返回特征更优的玩家作为黑棋(后手)
        float skill1 = it1->second.skill_level; // 玩家1的技能等级
        float skill2 = it2->second.skill_level; // 玩家2的技能等级
        
        if (skill1 > skill2) {
            return {uid2, uid1}; // 技能等级高的玩家(uid1)作为黑棋(后手)
        }
        return {uid1, uid2}; // 技能等级高的玩家(uid2)作为黑棋(后手)
    }
    
    /**
     * 获取匹配度 (用于UI显示)
     * @param uid1 玩家1的UID
     * @param uid2 玩家2的UID
     * @return 匹配度分数
     */
    float getMatchScore(uint64_t uid1, uint64_t uid2) {
        auto it1 = _player_features.find(uid1); // 查找玩家1的特征
        auto it2 = _player_features.find(uid2); // 查找玩家2的特征
        
        if (it1 == _player_features.end() || it2 == _player_features.end()) {
            return 0.0f; // 没有找到特征，返回0
        }
        
        return _scorer.calculateMatchScore(it1->second, it2->second); // 计算匹配度
    }
};

#endif
