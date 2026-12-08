// CharacterSelect.h —— 角色选择的逻辑层（不含任何 UI）
//
// 一次选择 = playerCount 个槽位（槽位顺序 = 回合顺序），每个槽位选一个角色 id。
// 联机时只有「本地玩家」这一槽由客户端操作，其它槽位由服务器下发（setSelection 同样可用）。
//
// 用法（UI 侧）：
//   auto& sel = GameManager::getInstance().characterSelect();
//   sel.setLocalSelection("silent");            // 点选
//   isComplete();                               // 全选完才亮「开始」
//   GameManager::getInstance().confirmCharacterSelection(seed);
#ifndef CHARACTER_SELECT_H
#define CHARACTER_SELECT_H

#include <string>
#include <vector>

class Rng;

class CharacterSelect
{
public:
    // 初始化一次选择：playerCount 个槽位，localIndex = 本地玩家槽位
    // allowDuplicates 默认 true —— 多人选同一个角色是允许的
    void reset(int playerCount, int localIndex = 0, bool allowDuplicates = true);

    int  playerCount() const { return static_cast<int>(_selections.size()); }
    int  localIndex() const { return _localIndex; }
    bool allowDuplicates() const { return _allowDuplicates; }

    // 选择：slot 从 0 开始；返回 false = 角色不存在/未解锁/（禁止重复时）已被别人选走
    bool setSelection(int slot, const std::string& characterId);
    bool setLocalSelection(const std::string& characterId) { return setSelection(_localIndex, characterId); }
    void clearSelection(int slot);

    // 空字符串 = 该槽位还没选
    const std::string& selectionOf(int slot) const;

    int  chosenCount() const;
    bool isComplete() const { return chosenCount() == playerCount() && playerCount() > 0; }

    // 给还没选的人随机补（房主/单人快速开始用）
    void randomFill(Rng& rng);

    // 生成开局用的角色 id 列表（顺序 = 回合顺序）；未选完时返回空表
    std::vector<std::string> buildCharacterIds() const;

private:
    std::vector<std::string> _selections;
    int  _localIndex = 0;
    bool _allowDuplicates = true;
};

#endif
