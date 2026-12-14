#ifndef GAME_STATE_H
#define GAME_STATE_H

enum class GameState {
    MENU,           // 主菜单
    LAN_LOBBY,      //联机大厅
    CHARACTER,      // 角色选择
    MAP,            // 地图
    BATTLE,         // 战斗
    REWARD,         // 奖励
    STORE,          // 商店
    INCIDENT,       // 事件
    GAME_OVER       // 游戏结束
};

#endif
