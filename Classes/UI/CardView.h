#ifndef SHATTERED_SPIRE_UI_CARD_VIEW_H
#define SHATTERED_SPIRE_UI_CARD_VIEW_H

#include "cocos2d.h"
#include <functional>

#include "Card/CardDef.h"
#include "Card/CardInstance.h"

/**
 * @brief 一张手牌的显示节点（纯显示 + 点击回调，不含任何规则）。
 *
 * 为什么单独一个类：
 *   手牌要重叠、要选中抬起、要置灰、要换皮肤。如果全写在 BattleScene 里，
 *   战斗场景会迅速膨胀到上千行。拆出来后，改卡面样式只需要动这个文件。
 *
 * 交互约定：
 *   * 只负责「被点了」时回调 onCard，选不选中、能不能打由 BattleScene 决定；
 *   * 位置由 BattleScene 用 setHomePosition 指定，选中时自己往上抬 18px。
 */
class CardView : public cocos2d::Node
{
public:
    enum
    {
        kWidth  = 120,
        kHeight = 170,
    };

    static CardView* create(const CardInstance& inst,
                            const CardDef& def,
                            const std::function<void()>& onCard);

    void setHomePosition(const cocos2d::Vec2& pos, bool animate = false);
    void setSelected(bool selected);
    bool isSelected() const { return _selected; }

    // 预览态：牌被拖到战斗区域上方，放大、摆正、不再参与扇形排布
    void setPreview(bool preview);
    bool isPreview() const { return _preview; }

    // 能量不足时的反馈：整张牌泛红 + 左右抖动
    void playInsufficientFeedback();

    // 这张牌对应的实例 uid（用来判断是不是同一张牌）
    std::uint32_t uid() const { return _inst.uid; }

    // 入场延迟：抽牌时让牌一张一张飞进来
    void setEnterDelay(float delay) { _enterDelay = delay; }

    // 伤害换算（力量/虚弱）：卡面上的伤害数字要用实际值，不能写死 JSON 里的基础值。
    // 由 BattleScene 传入，内部直接调 Character::outgoingDamage，避免重复实现公式。
    void setDamageResolver(const std::function<int(int)>& resolver);

    // 鼠标悬停：牌会再往上抬一点并轻微放大
    void setHovered(bool hovered);
    bool isHovered() const { return _hovered; }

    // 精确命中判定：考虑旋转、缩放和锚点。
    // 不能直接用 getBoundingBox()——那是旋转后的轴对齐包围盒，比牌本身大。
    bool hitTest(const cocos2d::Vec2& worldPoint) const;

    // 能量不足 / 非我方回合时置灰
    void setPlayable(bool playable);

    // 开关这张牌的点击监听。
    // 用途：卡牌被放进「牌组查看」这类会被隐藏的浮层时，隐藏后必须关掉监听，
    // 否则 cocos 仍然会把点击吞掉（触摸分发不检查节点是否可见）。
    void setTouchEnabled(bool enabled);

private:
    bool init(const CardInstance& inst,
              const CardDef& def,
              const std::function<void()>& onCard);

    void redraw();
    void refreshText();
    void rebuildDescription();   // 把描述拆成"文字 + 数字"，数字单独染色
    void buildKeywords();        // 卡牌关键字小标签（消耗 / 虚无 / 不可打出）
    void applyTransform();   // 按「选中 / 悬停」状态计算位置和缩放

    CardInstance _inst;
    CardDef      _def;
    std::function<void()> _onCard;
    std::function<int(int)> _damageResolver;

    cocos2d::Vec2 _home;
    bool _selected = false;
    bool _hovered = false;
    bool _preview = false;
    bool _playable = true;
    float _enterDelay = 0.0f;

    cocos2d::DrawNode* _bg     = nullptr;
    cocos2d::LayerColor* _glow = nullptr;   // 选中时在牌后面呼吸的金色光晕
    cocos2d::LayerColor* _flash = nullptr;  // 能量不足时一闪而过的红光
    cocos2d::Label*    _cost   = nullptr;
    cocos2d::Label*    _name   = nullptr;
    cocos2d::Node*     _descLayer = nullptr;   // 描述区：一行行排布的文字/数字
    cocos2d::Label*    _type   = nullptr;

    cocos2d::Node*      _keywordLayer = nullptr;   // 关键字小标签
    bool                _hasKeywordTags = false;    // 有关键字标签时描述区要下移
    cocos2d::LayerColor* _unplayableShade = nullptr;  // 不可打出的暗色遮罩

    cocos2d::EventListenerTouchOneByOne* _listener = nullptr;
};

#endif // SHATTERED_SPIRE_UI_CARD_VIEW_H
