#ifndef SHATTERED_SPIRE_SCENE_ROUTER_H
#define SHATTERED_SPIRE_SCENE_ROUTER_H

#include "cocos2d.h"
#include "Core/GameState.h"

/**
 * @brief 场景跳转的唯一入口。
 *
 * 为什么要它：
 *   如果 A 场景 #include B 场景、B 又 #include A，头文件会互相依赖，
 *   编译一改就崩。统一走 SceneRouter::goTo(GameState)，
 *   场景之间就互不认识，只认识 GameState 这个枚举。
 *
 * 用法：
 *   SceneRouter::goTo(GameState::BATTLE);
 */
class SceneRouter
{
public:
    // 切到某个界面：会同步更新 GameManager 里的状态，并带淡入淡出转场。
    static void goTo(GameState state);

private:
    // 按状态创建场景；新增界面时只改这里。
    static cocos2d::Scene* create(GameState state);
};

#endif // SHATTERED_SPIRE_SCENE_ROUTER_H
