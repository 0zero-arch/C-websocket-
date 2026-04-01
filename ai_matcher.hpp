#ifndef __AI_MATCHER_H__
#define __AI_MATCHER_H__

#include <map>
#include <vector>
#include <jsoncpp/json/json.h>
#include "util.hpp"
#include "db.hpp"

// 玩家特征向量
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

// AI匹配评分器
class AIMatchScorer {

public:
    // 计算两个玩家的匹配度 (0-1, 1表示完全匹配)
    float calculateMatchScore(const PlayerFeature& p1, const PlayerFeature& p2) {
        float score = 0.0f;
        
        // 1. 胜率相近度 (权重: 30%)
        //
        float win_rate_diff = std::abs(p1.win_rate - p2.win_rate);
        float win_rate_score = (1.0f - std::min(win_rate_diff / 0.3f, 1.0f)) * 0.3f;
        
        // 2. 技能等级相近度 (权重: 40%)
        float skill_diff = std::abs(p1.skill_level - p2.skill_level);
        float skill_score = (1.0f - std::min(skill_diff / 5.0f, 1.0f)) * 0.4f;
        
        // 3. 风格互补度 (权重: 30%)
        // 进攻型vs防守型配对效果更好
        float aggr_compat = 1.0f - std::abs(p1.aggressive_level - p2.aggressive_level) / 200.0f;
        float compat_score = aggr_compat * 0.3f;
        
        score = win_rate_score + skill_score + compat_score;
        return score;
    }

public:
    // 从玩家信息生成特征向量
    PlayerFeature extractFeatures(const Json::Value& user_data, 
                                   const Json::Value& game_stats) {
        PlayerFeature feat;
        feat.uid = user_data["id"].asUInt64();
        feat.total_games = game_stats.get("total", 0).asInt();
        int wins = game_stats.get("wins", 0).asInt();
        feat.win_rate = feat.total_games > 0 ? 
                        (float)wins / feat.total_games : 0.5f;
        feat.recent_30_wins = game_stats.get("recent_30_wins", 0).asInt();
        
        // 计算技能等级 (基于胜率、最近表现和总游戏数)
        float recent_performance = (float)feat.recent_30_wins / 30.0f;
        float experience_factor = std::min((float)feat.total_games / 100.0f, 1.0f);
        feat.skill_level = (feat.win_rate * 0.5f + 
                          recent_performance * 0.3f + 
                          experience_factor * 0.2f) * 10.0f; // 0-10分
        
        // 估算玩家风格 (实际应该通过棋步分析)
        feat.aggressive_level = game_stats.get("aggressive_level", 50).asInt();
        feat.defensive_level = game_stats.get("defensive_level", 50).asInt();
        feat.avg_move_time = game_stats.get("avg_move_time", 5.0f).asFloat();
        
        return feat;
    }
    
    // 给定玩家，从队列中选择最优对手
    uint64_t findBestMatch(const PlayerFeature& target, 
                          const std::vector<PlayerFeature>& candidates) {
        if (candidates.empty()) return 0;
        
        float best_score = -1.0f;
        uint64_t best_uid = 0;
        
        for (const auto& cand : candidates) {
            float score = calculateMatchScore(target, cand);
            if (score > best_score) {
                best_score = score;
                best_uid = cand.uid;
            }
        }
        
        // 只有匹配度超过0.6才认为是有效匹配
        return best_score > 0.6f ? best_uid : 0;
    }
};

// AI智能匹配管理器
class AIMatchManager {
private:
    std::map<uint64_t, PlayerFeature> _player_features;
    AIMatchScorer _scorer;
    user_table* _ut;
    
public:
    AIMatchManager(user_table* ut) : _ut(ut) {}
    
    // 添加玩家特征
    void addPlayerFeature(const Json::Value& user_data, const Json::Value& stats) {
        PlayerFeature feat = _scorer.extractFeatures(user_data, stats);
        _player_features[feat.uid] = feat;
    }
    
    // AI匹配两个玩家
    std::pair<uint64_t, uint64_t> smartMatch(uint64_t uid1, uint64_t uid2) {
        auto it1 = _player_features.find(uid1);
        auto it2 = _player_features.find(uid2);
        
        if (it1 == _player_features.end() || it2 == _player_features.end()) {
            return {uid1, uid2}; // 降级使用原始配对
        }
        
        // 返回特征更优的玩家作为黑棋(先手)
        float skill1 = it1->second.skill_level;
        float skill2 = it2->second.skill_level;
        
        if (skill1 > skill2) {
            return {uid2, uid1}; // uid1黑棋(先手)
        }
        return {uid1, uid2};
    }
    
    // 获取匹配度 (用于UI显示)
    float getMatchScore(uint64_t uid1, uint64_t uid2) {
        auto it1 = _player_features.find(uid1);
        auto it2 = _player_features.find(uid2);
        
        if (it1 == _player_features.end() || it2 == _player_features.end()) {
            return 0.0f;
        }
        
        return _scorer.calculateMatchScore(it1->second, it2->second);
    }
};

#endif