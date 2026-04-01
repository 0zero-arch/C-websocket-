// 1. AI智能匹配
socket.emit('match_start', {
    optype: 'match_start',
    use_ai_matcher: true  // 启用AI匹配
});

// 2. 与AI对战
socket.emit('play_with_ai', {
    optype: 'play_with_ai',
    difficulty: 4  // 难度1-5
});

// 3. 获取推荐棋步
socket.emit('get_recommendations', {
    optype: 'get_recommendations',
    room_id: 123
});

// 4. 聊天(自动过滤)
socket.emit('chat', {
    optype: 'chat',
    message: '你太菜了',  // 会被过滤为 '你太**了'
    room_id: 123
});