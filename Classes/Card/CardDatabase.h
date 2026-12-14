// 实现能够由cardInstance查找到cardDef里面的牌，以及实现卡的特殊效果
#ifndef CARDDATABASE_H
#define CARDDATABASE_H

#include <string>
#include <unordered_map>
#include <vector>
#include "Card/CardDef.h"
#include "Card/CardInstance.h"

class CardDatabase{
public:
    static CardDatabase& instance();

    // 入口：读 index.json，按其中 files 数组依次加载（一个文件 = 一个卡池）
    // 例：load("data/cards/index.json")
    bool load(const std::string& indexPath);

    // 追加一个卡池文件（不清空已有数据）。defaultPool 在卡牌没写 "pool" 时生效。
    bool loadMore(const std::string& path, const std::string& defaultPool);

    bool isLoaded() const { return _loaded; }

    const CardDef* find(const CardId& defId) const;     // 查到card的指针
    CardInstance makeInstance(const CardId& defId, bool upgraded = false);

    // 读档后让新卡从已用的最大编号之后开始分配。
    void syncNextUidAbove(std::uint32_t maxUsedUid);

    // 某个卡池的全部 id（奖励抽卡从这里取；不存在则返回空表）
    const std::vector<CardId>& idsOfPool(const std::string& pool) const;

    const std::vector<std::string>& allIds() const { return _order; };
    size_t size() const { return _defs.size(); };

private:
    // 解析单个 json（顶层是卡牌数组），把卡塞进 _defs/_order/_byPool
    bool loadFile(const std::string& path, const std::string& defaultPool);

    std::unordered_map<std::string, CardDef> _defs;     // 有序的carddef堆
    std::unordered_map<std::string, std::vector<CardId>> _byPool;  // 卡池索引
    std::vector<std::string> _order;
    uint32_t _nextUid = 0;
    bool _loaded = false;
};

#endif
