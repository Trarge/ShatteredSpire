#include "UI/StatusBar.h"

#include <cmath>
#include <string>
#include <unordered_map>
#include <unordered_set>

#include "UI/Theme.h"

USING_NS_CC;

namespace
{
    const float kItemWidth  = 40.0f;
    const float kItemHeight = 22.0f;
    const float kItemGap    = 44.0f;
}

StatusBar* StatusBar::create()
{
    StatusBar* bar = new (std::nothrow) StatusBar();
    if (bar != nullptr && bar->init())
    {
        bar->autorelease();
        return bar;
    }
    CC_SAFE_DELETE(bar);
    return nullptr;
}

bool StatusBar::init()
{
    if (!Node::init())
    {
        return false;
    }

    setContentSize(Size(0.0f, kItemHeight));

    // 悬停：鼠标在本条范围内移动时，判断停在哪个色块上
    auto mouse = EventListenerMouse::create();
    mouse->onMouseMove = [this](EventMouse* event) {
        if (!isVisible() || !_onHover)
        {
            return;
        }

        const Vec2 p(event->getCursorX(), event->getCursorY());
        const int index = itemIndexAt(p);
        if (index == _hoverIndex)
        {
            return;
        }
        _hoverIndex = index;

        if (index < 0 || index >= static_cast<int>(_visible.size()))
        {
            _onHover("", "", p);
            return;
        }

        const StatusEntry& entry = _visible[static_cast<std::size_t>(index)];

        const std::string title = entry.title.empty()
            ? StringUtils::format("%s %d", entry.name.c_str(), entry.stacks)
            : StringUtils::format("%s %d", entry.title.c_str(), entry.stacks);
        const std::string body = entry.desc.empty() ? describe(entry.name) : entry.desc;

        _onHover(title, body, p);
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(mouse, this);

    return true;
}

std::string StatusBar::describe(const std::string& name)
{
    if (name == "力") return "力量按正负值增减攻击伤害，最低为 0";
    if (name == "敏") return "敏捷：每层使获得的格挡 +1";
    if (name == "易") return "易伤：受到的攻击伤害 +50%，每回合结束减少 1 层";
    if (name == "弱") return "虚弱：造成的攻击伤害 -25%，每回合结束减少 1 层";
    if (name == "毒") return "中毒：回合开始时受到等同层数的伤害（无视格挡），随后减少 1 层";
    return "";
}

int StatusBar::itemIndexAt(const Vec2& worldPoint) const
{
    if (_visible.empty())
    {
        return -1;
    }

    const Vec2 local = convertToNodeSpace(worldPoint);
    const float totalWidth = kItemGap * static_cast<float>(static_cast<int>(_visible.size()) - 1);

    for (std::size_t i = 0; i < _visible.size(); ++i)
    {
        const float cx = -totalWidth * 0.5f + kItemGap * static_cast<float>(i);
        if (std::fabs(local.x - cx) <= kItemWidth * 0.5f &&
            std::fabs(local.y) <= kItemHeight * 0.5f + 4.0f)
        {
            return static_cast<int>(i);
        }
    }
    return -1;
}

StatusEntry StatusBar::makePowerEntry(const std::string& powerId, int stacks)
{
    struct PowerInfo
    {
        const char* label;   // 状态条上的单字
        const char* title;   // 完整名称
        const char* desc;    // 说明（{0} 会替换成层数）
        Color3B color;
    };

    static const std::unordered_map<std::string, PowerInfo> kPowers = {
        { "combust",        { "燃", "自燃",     "每回合结束时失去 1 点生命，对所有敌人造成 {0} 点伤害。", Color3B(190, 96, 60) } },
        { "dark_embrace",   { "拥", "黑暗之拥", "每当一张牌被消耗，抽 {0} 张牌。",                    Color3B(110, 90, 160) } },
        { "evolve",         { "进", "进化",     "每当抽到状态牌，抽 {0} 张牌。",                      Color3B(96, 150, 120) } },
        { "feel_no_pain",   { "痛", "无痛",     "每当一张牌被消耗，获得 {0} 点格挡。",                Color3B(110, 140, 170) } },
        { "fire_breathing", { "焰", "火焰吐息", "每当抽到状态牌，对所有敌人造成 {0} 点伤害。",        Color3B(200, 110, 50) } },
        { "metallicize",    { "金", "金属化",   "回合结束时获得 {0} 点格挡。",                        Color3B(150, 150, 160) } },
        { "rage",           { "怒", "暴怒",     "本回合每当打出攻击牌，获得 {0} 点格挡。",            Color3B(200, 90, 70) } },
        { "rupture",        { "裂", "破裂",     "每当失去生命，获得 {0} 点力量。",                    Color3B(170, 70, 70) } },
        { "barricade",      { "壁", "壁垒",     "格挡不再在回合结束时消失。",                        Color3B(140, 120, 90) } },
        { "berserk",        { "狂", "狂暴",     "每回合开始获得 2 点能量和 1 层易伤。",              Color3B(190, 140, 60) } },
        { "brutality",      { "残", "残忍",     "每回合开始失去 1 点生命并抽 {0} 张牌。",            Color3B(150, 60, 60) } },
        { "corruption",     { "腐", "腐化",     "技能牌费用变为 0，打出后消耗。",                    Color3B(110, 130, 80) } },
        { "demon_form",     { "魔", "恶魔形态", "每回合开始获得 {0} 点力量。",                        Color3B(170, 60, 120) } },
        { "juggernaut",     { "主", "主宰",     "每当获得格挡，对随机敌人造成 {0} 点伤害。",          Color3B(160, 120, 70) } },
        { "double_tap",     { "双", "双发",     "本回合下一张攻击牌额外打出一次。",                   Color3B(200, 90, 70) } },
        { "thorns",         { "刺", "荆棘",     "本回合受到攻击时，对攻击者造成 {0} 点伤害。",        Color3B(150, 130, 90) } },
        // ---- 静默猎手能力 ----
        { "accuracy",       { "准", "精准",     "每张小刀额外造成 {0} 点伤害。",                     Color3B(96, 150, 120) } },
        { "after_image",    { "像", "余像",     "每打出一张牌，获得 {0} 点格挡。",                    Color3B(110, 140, 170) } },
        { "a_thousand_cuts",{ "刃", "千刀万剐", "每打出一张牌，对所有敌人造成 {0} 点伤害。",           Color3B(200, 110, 50) } },
        { "caltrops",       { "蒺", "铁蒺藜",   "每当你受到攻击，对攻击者造成 {0} 点伤害。",           Color3B(150, 130, 90) } },
        { "envenom",        { "淬", "淬毒",     "攻击牌造成未被格挡的伤害时，施加 {0} 层中毒。",       Color3B(110, 172, 72) } },
        { "noxious_fumes",  { "雾", "致命毒雾", "回合开始时，对所有敌人施加 {0} 层中毒。",             Color3B(110, 172, 72) } },
        { "infinite_blades",{ "刃", "无尽刀刃", "回合开始时，将 {0} 张小刀加入手牌。",                Color3B(96, 150, 120) } },
        { "tools_of_the_trade", { "具", "谋生工具", "回合开始时，抽 {0} 张牌并随机弃 1 张牌。",       Color3B(140, 120, 90) } },
        { "well_laid_plans",{ "谋", "深谋远虑", "回合结束时，随机保留最多 {0} 张手牌。",              Color3B(96, 150, 120) } },
        { "wraith_form",    { "灵", "幽灵形态", "每回合结束时失去 {0} 点敏捷。",                     Color3B(150, 92, 190) } },
        { "intangible",     { "无", "无形",     "受到的伤害降为 1 点，剩余 {0} 回合。",               Color3B(150, 92, 190) } },
        { "blur",           { "影", "残影",     "下回合开始时保留格挡，剩余 {0} 回合。",              Color3B(96, 150, 120) } },
        { "burst",          { "爆", "爆发",     "本回合接下来打出的 {0} 张技能牌会额外打出一次。",     Color3B(200, 90, 70) } },
        { "double_damage_turn", { "幻", "幻影杀手", "本回合你的攻击造成双倍伤害。",                   Color3B(170, 60, 120) } },
    };

    StatusEntry entry;
    entry.stacks = stacks;

    // 内部计数（用于规则判断，不是给玩家看的能力）：不在状态栏显示
    static const std::unordered_set<std::string> kHidden = {
        "attacks_played_this_turn",
        "discarded_this_turn",
        "next_turn_block",
        "next_turn_energy",
        "next_turn_draw",
        "next_turn_double_damage",
    };
    if (kHidden.count(powerId) > 0)
    {
        entry.stacks = 0;
        return entry;
    }

    const auto found = kPowers.find(powerId);
    if (found == kPowers.end())
    {
        // 没登记的能力：用 id 前两个字符兜底
        entry.name  = powerId.empty() ? "?" : powerId.substr(0, 1);
        entry.color = Color3B(120, 120, 130);
        entry.title = powerId;
        entry.desc  = "能力牌效果（暂无说明）";
        return entry;
    }

    const PowerInfo& info = found->second;
    entry.name  = info.label;
    entry.title = info.title;
    entry.color = info.color;

    // 说明里的 {0} 替换成层数
    std::string desc = info.desc;
    const std::string token = "{0}";
    const std::size_t pos = desc.find(token);
    if (pos != std::string::npos)
    {
        desc.replace(pos, token.size(), std::to_string(stacks));
    }
    entry.desc = desc;

    return entry;
}

void StatusBar::setStatuses(const std::vector<StatusEntry>& entries)
{
    removeAllChildren();
    _items.clear();
    _visible.clear();
    _hoverIndex = -1;

    // 负力量和负敏捷也需要显示
    for (const auto& entry : entries)
    {
        if (entry.stacks != 0)
        {
            _visible.push_back(entry);
        }
    }

    const int count = static_cast<int>(_visible.size());
    const float totalWidth = kItemGap * static_cast<float>(count - 1);

    for (int i = 0; i < count; ++i)
    {
        const StatusEntry& entry = _visible[static_cast<std::size_t>(i)];

        auto item = Node::create();
        item->setPosition(Vec2(-totalWidth * 0.5f + kItemGap * i, 0.0f));

        auto bg = DrawNode::create();
        const bool reduced = entry.stacks < 0;
        bg->drawSolidRect(Vec2(-kItemWidth * 0.5f, -kItemHeight * 0.5f),
                          Vec2(kItemWidth * 0.5f, kItemHeight * 0.5f),
                          Color4F(reduced ? Color3B(138, 64, 160) : entry.color, 0.85f));
        bg->drawRect(Vec2(-kItemWidth * 0.5f, -kItemHeight * 0.5f),
                     Vec2(kItemWidth * 0.5f, kItemHeight * 0.5f),
                     Color4F(Color3B(230, 226, 216)));
        item->addChild(bg, 0);

        auto label = Theme::battleLabel(
            StringUtils::format("%s%d", entry.name.c_str(), entry.stacks), 14);
        if (label->getContentSize().width > kItemWidth - 4.f)
            label->setScale((kItemWidth - 4.f) / label->getContentSize().width);
        label->setColor(Color3B(255, 255, 255));
        label->setPosition(Vec2(0.0f, 0.0f));
        item->addChild(label, 1);

        addChild(item, i);
        _items.push_back(item);
    }
}
