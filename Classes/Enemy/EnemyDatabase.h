#ifndef ENEMY_DATABASE_H
#define ENEMY_DATABASE_H

#include <string>
#include <unordered_map>
#include <vector>
#include "Enemy/Enemy.h"
#include "Enemy/EnemyDef.h"

/**
 * @brief 敌人模板表：从 data/enemies/index.json 加载。
 *
 * 用法：
 *   EnemyDatabase::instance().load("data/enemies/index.json");
 *   Enemy e = EnemyDatabase::instance().spawn("cultist");   // 按模板生成实例
 *   const EnemyAction* a = EnemyDatabase::instance().actionAt(e.defId, e.actionIndex);  // 当前意图
 */
class EnemyDatabase {
public:
    static EnemyDatabase& instance();

    bool load(const std::string& indexPath);
    bool isLoaded() const { return _loaded; }

    const EnemyDef* find(const std::string& defId) const;

    // 按模板生成一个满血敌人实例；找不到返回空实例（hp=0）
    Enemy spawn(const std::string& defId) const;

    // 取某个敌人「当前这一步」的行动（循环下标），def 不存在返回 nullptr
    const EnemyAction* actionAt(const std::string& defId, int actionIndex) const;

    const std::vector<std::string>& allIds() const { return _order; }
    size_t size() const { return _defs.size(); }

    // 按等级取策划好的遭遇组合（每个组合是一组 enemy id；空表示没有配置）
    const std::vector<std::vector<std::string>>& encounters(EnemyRole role) const;

private:
    bool loadFile(const std::string& path);
    bool loadEncounterFile(const std::string& path);

    std::unordered_map<std::string, EnemyDef> _defs;
    std::vector<std::string> _order;
    std::vector<std::vector<std::string>> _encountersNormal;
    std::vector<std::vector<std::string>> _encountersElite;
    std::vector<std::vector<std::string>> _encountersBoss;
    bool _loaded = false;
};

#endif // ENEMY_DATABASE_H
