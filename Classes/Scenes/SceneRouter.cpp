#include "Scenes/SceneRouter.h"
#include "Scenes/LanLobbyScene.h"
#include "Core/GameManager.h"
#include "Scenes/MainMenuScene.h"
#include "Scenes/CharacterSelectScene.h"
#include "Scenes/MapScene.h"
#include "Scenes/BattleScene.h"
#include "Scenes/RewardScene.h"
#include "Scenes/Gameover.h"

USING_NS_CC;

Scene* SceneRouter::create(GameState state)
{
    switch (state)
    {
    case GameState::CHARACTER:
        return CharacterSelectScene::createScene();

    case GameState::LAN_LOBBY:
        return LanLobbyScene::createScene();

    case GameState::MAP:
        return MapScene::createScene();

    case GameState::BATTLE:
        return BattleScene::createScene();

    case GameState::REWARD:
        return RewardScene::createScene();

    case GameState::GAME_OVER:
        return GameoverScene::createScene();

    // TODO(UI): 选角 / 地图 / 结算 / 联机大厅做好后，在这里各加一行
    case GameState::MENU:
    default:
        return MainMenuScene::createScene();
    }
}

void SceneRouter::goTo(GameState state)
{
    GameManager::getInstance().setState(state);

    Scene* scene = create(state);
    if (scene == nullptr)
    {
        return;
    }

    auto director = Director::getInstance();
    if (director->getRunningScene() == nullptr)
    {
        director->runWithScene(scene);            // 第一次启动
    }
    else
    {
        director->replaceScene(TransitionFade::create(0.2f, scene));
    }
}
