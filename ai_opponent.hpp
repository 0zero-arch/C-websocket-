#ifndef __AI_OPPONENT_H__
#define __AI_OPPONENT_H__

#include <random>
#include <queue>
#include <set>
#include <chrono>
#include "util.hpp"

/**
 * 五子棋AI引擎类
 * 负责计算AI的最优着法
 */
class GobangAI {
private:
    std::vector<std::vector<int>> _board; // 棋盘状态，0表示空，1表示白棋，2表示黑棋
    int _difficulty; // 1-5, 难度级别，影响搜索深度
    
    /**
     * 评估棋盘位置的价值
     * @param row 行坐标
     * @param col 列坐标
     * @param color 棋子颜色（1为白棋，2为黑棋）
     * @return 位置的评估分数
     */
    int evaluatePosition(int row, int col, int color) {
        int score = 0; // 初始化分数
        // 四个搜索方向：水平、垂直、两个对角线
        int directions[4][2] = {{0,1}, {1,0}, {1,1}, {1,-1}};
        
        // 遍历每个方向
        for (auto& dir : directions) {
            int count = 1; // 连续同色棋子数（包括当前位置）
            bool blocked1 = false; // 正向是否被阻挡
            bool blocked2 = false; // 反向是否被阻挡
            
            // 正向计数
            for (int i = 1; i < 5; i++) { // 最多搜索4步（加上当前位置共5步）
                int nr = row + dir[0] * i; // 新行坐标
                int nc = col + dir[1] * i; // 新列坐标
                if (nr >= 0 && nr < 15 && nc >= 0 && nc < 15) { // 检查边界
                    if (_board[nr][nc] == color) {
                        count++; // 找到同色棋子，计数加1
                    } else if (_board[nr][nc] == 0) {
                        break; // 遇到空位，停止搜索
                    } else {
                        blocked1 = true; // 遇到对方棋子，标记为阻挡
                        break;
                    }
                } else {
                    blocked1 = true; // 超出边界，标记为阻挡
                    break;
                }
            }
            
            // 反向计数
            for (int i = 1; i < 5; i++) { // 最多搜索4步（加上当前位置共5步）
                int nr = row - dir[0] * i; // 新行坐标
                int nc = col - dir[1] * i; // 新列坐标
                if (nr >= 0 && nr < 15 && nc >= 0 && nc < 15) { // 检查边界
                    if (_board[nr][nc] == color) {
                        count++; // 找到同色棋子，计数加1
                    } else if (_board[nr][nc] == 0) {
                        break; // 遇到空位，停止搜索
                    } else {
                        blocked2 = true; // 遇到对方棋子，标记为阻挡
                        break;
                    }
                } else {
                    blocked2 = true; // 超出边界，标记为阻挡
                    break;
                }
            }
            
            // 根据连珠数和阻挡情况计算分数
            if (count >= 5) {
                score += 100000;       // 五连珠，获胜
            } else if (count == 4) {
                if (!blocked1 || !blocked2) {
                    score += 10000;    // 即将赢（有一端未被阻挡）
                } else {
                    score += 1000;     // 被完全阻挡的四子
                }
            } else if (count == 3) {
                if (!blocked1 && !blocked2) {
                    score += 1000;     // 活三（两端都未被阻挡）
                } else if (!blocked1 || !blocked2) {
                    score += 500;      // 冲三（只有一端未被阻挡）
                } else {
                    score += 100;      // 被完全阻挡的三子
                }
            } else if (count == 2) {
                if (!blocked1 && !blocked2) {
                    score += 100;      // 活二（两端都未被阻挡）
                } else if (!blocked1 || !blocked2) {
                    score += 50;       // 冲二（只有一端未被阻挡）
                } else {
                    score += 10;       // 被完全阻挡的二子
                }
            }
        }
        
        // 中心位置 bonus，越靠近中心分数越高
        int center_dist = std::abs(row - 7) + std::abs(col - 7); // 到中心的曼哈顿距离
        score += (14 - center_dist) * 2; // 距离中心越近，分数越高
        
        return score;
    }
    
    /**
     * 极小极大搜索算法（带alpha-beta剪枝）
     * @param depth 搜索深度
     * @param isAI 是否是AI层
     * @param alpha alpha值，用于剪枝
     * @param beta beta值，用于剪枝
     * @return 评估分数
     */
    int minimax(int depth, bool isAI, int alpha = -1000000, int beta = 1000000) {
        if (depth == 0) {
            return evaluateBoard(); // 达到搜索深度，返回当前棋盘评估分数
        }
        
        if (isAI) {
            // AI层: 最大化分数
            int maxEval = -1000000; // 初始化最大分数
            for (int i = 0; i < 15; i++) {
                for (int j = 0; j < 15; j++) {
                    if (_board[i][j] == 0) { // 检查空位
                        _board[i][j] = 2; // AI下黑棋
                        int eval = minimax(depth - 1, false, alpha, beta); // 递归搜索
                        _board[i][j] = 0; // 回溯，恢复棋盘
                        
                        maxEval = std::max(maxEval, eval); // 更新最大分数
                        alpha = std::max(alpha, eval); // 更新alpha值
                        if (beta <= alpha) break; // alpha-beta剪枝
                    }
                }
            }
            return maxEval;
        } else {
            // 玩家层: 最小化分数
            int minEval = 1000000; // 初始化最小分数
            for (int i = 0; i < 15; i++) {
                for (int j = 0; j < 15; j++) {
                    if (_board[i][j] == 0) { // 检查空位
                        _board[i][j] = 1; // 玩家下白棋
                        int eval = minimax(depth - 1, true, alpha, beta); // 递归搜索
                        _board[i][j] = 0; // 回溯，恢复棋盘
                        
                        minEval = std::min(minEval, eval); // 更新最小分数
                        beta = std::min(beta, eval); // 更新beta值
                        if (beta <= alpha) break; // alpha-beta剪枝
                    }
                }
            }
            return minEval;
        }
    }
    
    /**
     * 评估整个棋盘
     * @return AI分数减去玩家分数的差值
     */
    int evaluateBoard() {
        int aiScore = 0, playerScore = 0; // 初始化AI和玩家的分数
        
        // 遍历整个棋盘
        for (int i = 0; i < 15; i++) {
            for (int j = 0; j < 15; j++) {
                if (_board[i][j] == 2) { // AI (黑棋)
                    aiScore += evaluatePosition(i, j, 2); // 计算AI分数
                } else if (_board[i][j] == 1) { // 玩家 (白棋)
                    playerScore += evaluatePosition(i, j, 1); // 计算玩家分数
                }
            }
        }
        
        return aiScore - playerScore; // 返回AI相对于玩家的优势
    }
    
public:
    /**
     * 构造函数
     * @param difficulty 难度级别 (1-5)
     */
    GobangAI(int difficulty = 3) : _difficulty(difficulty) {
        _board.assign(15, std::vector<int>(15, 0)); // 初始化15x15的空棋盘
    }
    
    /**
     * 设置棋盘状态
     * @param board 棋盘状态
     */
    void setBoard(const std::vector<std::vector<int>>& board) {
        _board = board; // 复制棋盘状态
    }
    
    /**
     * AI出招
     * @return 最优着法的坐标 (row, col)
     */
    std::pair<int, int> getMove() {
        auto start_time = std::chrono::high_resolution_clock::now();
        std::pair<int, int> bestMove = {7, 7}; // 默认下在中心
        int bestScore = -1000000; // 初始化为最小分数
        
        int searchDepth = _difficulty; // 搜索深度等于难度级别
        
        // 收集所有已有棋子周围2格范围内的空位
        std::set<std::pair<int, int>> candidateMoves;
        
        // 遍历棋盘，找到所有已有棋子
        for (int i = 0; i < 15; i++) {
            for (int j = 0; j < 15; j++) {
                if (_board[i][j] != 0) { // 找到已有棋子
                    // 遍历周围2格范围内的所有位置
                    for (int di = -2; di <= 2; di++) {
                        for (int dj = -2; dj <= 2; dj++) {
                            int ni = i + di;
                            int nj = j + dj;
                            // 检查边界和是否为空位
                            if (ni >= 0 && ni < 15 && nj >= 0 && nj < 15 && _board[ni][nj] == 0) {
                                candidateMoves.insert({ni, nj});
                            }
                        }
                    }
                }
            }
        }
        
        // 如果没有候选位置（棋盘为空），默认下在中心
        if (candidateMoves.empty()) {
            auto end_time = std::chrono::high_resolution_clock::now();
            auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end_time - start_time).count();
            fprintf(stdout, "[AI] minimax算法执行耗时: %ld 毫秒, 搜索深度: %d, 候选位置: 0\n", duration, searchDepth);
            return bestMove;
        }
        
        // 遍历候选空位
        for (const auto& move : candidateMoves) {
            int i = move.first;
            int j = move.second;
            
            _board[i][j] = 2; // 假设AI下黑棋
            
            int score = minimax(searchDepth - 1, false); // 搜索
            
            _board[i][j] = 0; // 回溯，恢复棋盘
            
            if (score > bestScore) { // 找到更好的着法
                bestScore = score;
                bestMove = {i, j};
            }
        }
        
        auto end_time = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end_time - start_time).count();
        fprintf(stdout, "[AI] minimax算法执行耗时: %ld 毫秒, 搜索深度: %d, 候选位置: %d\n", duration, searchDepth, (int)candidateMoves.size());
        
        return bestMove; // 返回最优着法
    }
    
    /**
     * 获取推荐棋步 (用于教学)
     * @param top_n 返回前N个推荐
     * @return 推荐棋步的JSON数组
     */
    Json::Value getRecommendations(int top_n = 3) {
        Json::Value recommendations(Json::arrayValue); // 推荐结果数组
        
        std::vector<std::pair<int, std::pair<int, int>>> moves; // 存储分数和坐标
        
        // 遍历所有空位
        for (int i = 0; i < 15; i++) {
            for (int j = 0; j < 15; j++) {
                if (_board[i][j] == 0) { // 检查空位
                    _board[i][j] = 1; // 假设玩家下白棋
                    int score = evaluateBoard(); // 评估分数
                    _board[i][j] = 0; // 恢复棋盘
                    moves.push_back({score, {i, j}}); // 存储分数和坐标
                }
            }
        }
        
        // 按分数降序排序
        std::sort(moves.rbegin(), moves.rend());
        
        // 取前N个推荐
        for (int i = 0; i < std::min(top_n, (int)moves.size()); i++) {
            Json::Value rec; // 单个推荐
            rec["row"] = moves[i].second.first; // 行坐标
            rec["col"] = moves[i].second.second; // 列坐标
            rec["score"] = moves[i].first; // 评估分数
            rec["reason"] = "推荐棋步"; // 推荐理由（可以改进为更详细的原因）
            recommendations.append(rec); // 添加到推荐数组
        }
        
        return recommendations; // 返回推荐结果
    }
};

#endif
