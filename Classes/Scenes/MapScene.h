#ifndef SHATTERED_SPIRE_MAP_SCENE_H
#define SHATTERED_SPIRE_MAP_SCENE_H

#include "cocos2d.h"
#include <string>
#include <vector>

class TopBar;
class RelicBar;
class Tooltip;
struct MapNodeOutcome;

/**
 * @brief 冒险地图界面。
 *
 * 只负责"画地图 + 把点击转成命令"：
 *   * 节点位置由 MapNode.row / col 决定（第 0 行在最下面）
 *   * 可点击节点来自 DungeonMap::availableNextNodeIds()
 *   * 点击后调 RunState::enterMapNode()，按返回的 nextState 跳转
 *
 * 地图生成、路线规则、奖励结算全部在 Map 模块里，这里不复制任何规则。
 */
class MapScene : public cocos2d::Layer
{
public:
    static cocos2d::Scene* createScene();

    virtual bool init() override;
    virtual void update(float dt) override;

    CREATE_FUNC(MapScene);

private:
    void buildBackground();
    void buildTopBar();
    void refreshTopBarValues();
    void refreshMap();
    void enterNode(int nodeId);
    void applyMapOutcome(const MapNodeOutcome& outcome);
    void showToast(const std::string& text);
    void saveCheckpoint();
    void syncCamp();
    void showCamp(int page = -1, std::uint32_t preview = 0);
    void chooseCamp(std::uint32_t cardUid);

    cocos2d::Node* _camp = nullptr;
    int _campNode = -1;
    bool _waitingAtCamp = false;

    // 宝箱：弹出获得的遗物（图片 + 名称 + 效果）
    void showRelicPopup(const std::vector<std::string>& relicIds);
    void openNextRelicPopup();
    void closeRelicPopup();

    cocos2d::Vec2 nodePosition(int row, int col) const;

    TopBar* _topBar = nullptr;
    RelicBar* _relicBar = nullptr;
    Tooltip* _tooltip = nullptr;
    cocos2d::Node* _relicPopup = nullptr;
    std::vector<std::string> _relicPopupQueue;
    cocos2d::Node* _mapLayer = nullptr;
    cocos2d::Label* _toast = nullptr;
    cocos2d::Label* _hint = nullptr;
};

#endif // SHATTERED_SPIRE_MAP_SCENE_H
