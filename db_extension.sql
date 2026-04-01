-- 玩家统计表
CREATE TABLE player_stats (
    uid BIGINT PRIMARY KEY,
    total_games INT DEFAULT 0,
    wins INT DEFAULT 0,
    losses INT DEFAULT 0,
    win_rate FLOAT DEFAULT 0.5,
    recent_30_wins INT DEFAULT 0,
    aggressive_level INT DEFAULT 50,  -- AI计算的进攻风格
    defensive_level INT DEFAULT 50,   -- AI计算的防守风格
    avg_move_time FLOAT DEFAULT 5.0,  -- 平均思考时间
    updated_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (uid) REFERENCES user(id)
);

-- 游戏记录表 (用于AI学习)
CREATE TABLE game_records (
    record_id BIGINT AUTO_INCREMENT PRIMARY KEY,
    room_id BIGINT,
    white_uid BIGINT,
    black_uid BIGINT,
    winner_uid BIGINT,
    moves_json TEXT,  -- JSON格式的所有棋步
    game_duration INT,  -- 游戏时长(秒)
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (white_uid) REFERENCES user(id),
    FOREIGN KEY (black_uid) REFERENCES user(id)
);

-- 玩家特征表 (存储AI提取的特征)
CREATE TABLE player_features (
    uid BIGINT PRIMARY KEY,
    feature_vector TEXT,  -- 存储特征向量(JSON格式)
    last_updated TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (uid) REFERENCES user(id)
);