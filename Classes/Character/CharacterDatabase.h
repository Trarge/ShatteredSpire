// CharacterDatabase.h —— 角色定义表（从 data/characters/*.json 读取）
//
// 每个角色只描述"开局的静态数据"：名字、最大生命、初始能量、是否解锁。
// 初始牌组仍然由 data/starting_decks.json 决定（Deck::makeStartingDeck）。
//
// 用法：
//   CharacterDatabase::instance().load("data/characters/index.json");
//   const CharacterDef* d = CharacterDatabase::instance().find("silent");
#ifndef CHARACTER_DATABASE_H
#define CHARACTER_DATABASE_H

#include <string>
#include <vector>

struct CharacterDef
{
    std::string id;            // "ironclad" / "silent"（与卡池、初始牌组、Character.id 一致）
    std::string name;          // 显示名
    std::string description;   // 一句话介绍（UI 可选）
    int  maxHp  = 80;          // 开局最大生命
    int  energy = 3;           // 初始每回合能量
    bool unlocked = true;      // 是否可选（false 时角色选择界面应置灰）
};

class CharacterDatabase
{
public:
    static CharacterDatabase& instance();

    // 读索引文件；索引里列出的每个文件是 CharacterDef 数组
    bool load(const std::string& indexPath);
    bool isLoaded() const { return _loaded; }

    const CharacterDef* find(const std::string& id) const;
    const std::vector<std::string>& allIds() const { return _order; }
    std::size_t size() const { return _defs.size(); }

private:
    bool loadFile(const std::string& path);

    std::vector<CharacterDef> _defs;
    std::vector<std::string> _order;
    bool _loaded = false;
};

#endif
