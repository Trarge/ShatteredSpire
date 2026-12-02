#ifndef GAME_MANAGER_H
#define GAME_MANAGER_H

#include "GameState.h"

class GameManager {
private:
    GameState currentState;

    // 初始化进入菜单
    GameManager() : currentState(GameState::MENU){}

public:
    // 直接获取游戏状态
    static GameManager& getInstance(){
        static GameManager instance;
        return instance;
    }

    void setState(GameState state){
        currentState = state;
    }

    GameState getState() const{
        return currentState;
    }
};

#endif