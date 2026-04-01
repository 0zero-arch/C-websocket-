#ifndef __AI_OPPONENT_H__
#define __AI_OPPONENT_H__

#include <random>
#include <queue>
#include "util.hpp"

// 五子棋AI引擎
class GobangAI {
private:
    std::vector<std::vector<int>> _board;
    int _difficulty; // 1-5, 难度级别
    
    // 评估棋盘位置的价值
    int evaluatePosition(int row, int col, int color) {
        int score = 0;
        int directions[4][2] = {{0,1}, {1,0}, {1,1}, {1,-1}};
        
        for (auto& dir : directions) {
            int count = 1;
            bool blocked1 = false; // 正向是否被阻挡
            bool blocked2 = false; // 反向是否被阻挡
            
            // 正向计数
            for (int i = 1; i < 5; i++) {
                int nr = row + dir[0] * i;
                int nc = col + dir[1] * i;
                if (nr >= 0 && nr < 15 && nc >= 0 && nc < 15) {
                    if (_board[nr][nc] == color) {
                        count++;
                    } else if (_board[nr][nc] == 0) {
                        break;
                    } else {
                        blocked1 = true;
                        break;
                    }
                } else {
                    blocked1 = true;
                    break;
                }
            }
            
            // 反向计数
            for (int i = 1; i < 5; i++) {
                int nr = row - dir[0] * i;
                int nc = col - dir[1] * i;
                if (nr >= 0 && nr < 15 && nc >= 0 && nc < 15) {
                    if (_board[nr][nc] == color) {
                        count++;
                    } else if (_board[nr][nc] == 0) {
                        break;
                    } else {
                        blocked2 = true;
                        break;
                    }
                } else {
                    blocked2 = true;
                    break;
                }
            }
            
            // 根据连珠数和阻挡情况计算分数
            if (count >= 5) {
                score += 100000;       // 赢了
            } else if (count == 4) {
                if (!blocked1 || !blocked2) {
                    score += 10000;    // 即将赢（有一端未被阻挡）
                } else {
                    score += 1000;     // 被完全阻挡的四子
                }
            } else if (count == 3) {
                if (!blocked1 && !blocked2) {
                    score += 1000;     // 活三
                } else if (!blocked1 || !blocked2) {
                    score += 500;      // 冲三
                } else {
                    score += 100;      // 被完全阻挡的三子
                }
            } else if (count == 2) {
                if (!blocked1 && !blocked2) {
                    score += 100;      // 活二
                } else if (!blocked1 || !blocked2) {
                    score += 50;       // 冲二
                } else {
                    score += 10;       // 被完全阻挡的二子
                }
            }
        }
        
        // 中心位置 bonus
        int center_dist = std::abs(row - 7) + std::abs(col - 7);
        score += (14 - center_dist) * 2;
        
        return score;
    }
    
    // 极小极大搜索 (简化版)
    int minimax(int depth, bool isAI, int alpha = -1000000, int beta = 1000000) {
        if (depth == 0) {
            return evaluateBoard();
        }
        
        if (isAI) {
            // AI层: 最大化分数
            int maxEval = -1000000;
            for (int i = 0; i < 15; i++) {
                for (int j = 0; j < 15; j++) {
                    if (_board[i][j] == 0) {
                        _board[i][j] = 2; // AI (黑棋)
                        int eval = minimax(depth - 1, false, alpha, beta);
                        _board[i][j] = 0;
                        
                        maxEval = std::max(maxEval, eval);
                        alpha = std::max(alpha, eval);
                        if (beta <= alpha) break;
                    }
                }
            }
            return maxEval;
        } else {
            // 玩家层: 最小化分数
            int minEval = 1000000;
            for (int i = 0; i < 15; i++) {
                for (int j = 0; j < 15; j++) {
                    if (_board[i][j] == 0) {
                        _board[i][j] = 1; // 玩家 (白棋)
                        int eval = minimax(depth - 1, true, alpha, beta);
                        _board[i][j] = 0;
                        
                        minEval = std::min(minEval, eval);
                        beta = std::min(beta, eval);
                        if (beta <= alpha) break;
                    }
                }
            }
            return minEval;
        }
    }
    
    // 评估整个棋盘
    int evaluateBoard() {
        int aiScore = 0, playerScore = 0;
        
        for (int i = 0; i < 15; i++) {
            for (int j = 0; j < 15; j++) {
                if (_board[i][j] == 2) { // AI (黑棋)
                    aiScore += evaluatePosition(i, j, 2);
                } else if (_board[i][j] == 1) { // 玩家 (白棋)
                    playerScore += evaluatePosition(i, j, 1);
                }
            }
        }
        
        return aiScore - playerScore;
    }
    
public:
    GobangAI(int difficulty = 3) : _difficulty(difficulty) {
        _board.assign(15, std::vector<int>(15, 0));
    }
    
    // 设置棋盘
    void setBoard(const std::vector<std::vector<int>>& board) {
        _board = board;
    }
    
    // AI出招
    std::pair<int, int> getMove() {
        std::pair<int, int> bestMove = {7, 7};
        int bestScore = -1000000;
        
        int searchDepth = _difficulty; // 搜索深度: 1-5
        
        // 遍历所有空位
        for (int i = 0; i < 15; i++) {
            for (int j = 0; j < 15; j++) {
                if (_board[i][j] == 0) {
                    _board[i][j] = 2; // 假设AI下黑棋
                    
                    int score = minimax(searchDepth - 1, false);
                    
                    _board[i][j] = 0;
                    
                    if (score > bestScore) {
                        bestScore = score;
                        bestMove = {i, j};
                    }
                }
            }
        }
        
        return bestMove;
    }
    
    // 获取推荐棋步 (用于教学)
    Json::Value getRecommendations(int top_n = 3) {
        Json::Value recommendations(Json::arrayValue);
        
        std::vector<std::pair<int, std::pair<int, int>>> moves;
        
        for (int i = 0; i < 15; i++) {
            for (int j = 0; j < 15; j++) {
                if (_board[i][j] == 0) {
                    _board[i][j] = 1;
                    int score = evaluateBoard();
                    _board[i][j] = 0;
                    moves.push_back({score, {i, j}});
                }
            }
        }
        
        // 排序得到Top-N推荐
        std::sort(moves.rbegin(), moves.rend());
        
        for (int i = 0; i < std::min(top_n, (int)moves.size()); i++) {
            Json::Value rec;
            rec["row"] = moves[i].second.first;
            rec["col"] = moves[i].second.second;
            rec["score"] = moves[i].first;
            rec["reason"] = "推荐棋步"; // 可以改进为更详细的原因
            recommendations.append(rec);
        }
        
        return recommendations;
    }
};

#endif