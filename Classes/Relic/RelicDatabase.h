#ifndef RELIC_DATABASE_H
#define RELIC_DATABASE_H

#include <unordered_map>
#include <vector>

#include "Relic/RelicDef.h"
#include "Relic/RelicInstance.h"

class Rng;

class RelicDatabase
{
public:
    static RelicDatabase& instance();

    bool load(const std::string& indexPath);
    const RelicDef* find(const RelicId& defId) const;
    RelicInstance makeInstance(const RelicId& defId) const;
    RelicId starterForCharacter(const std::string& characterId) const;
    RelicId rollRelic(Rng& rng, const std::vector<RelicId>& excludedIds,
        RelicRarity rarity, const std::string& characterPool = "") const;

private:
    RelicDatabase() = default;
    RelicDatabase(const RelicDatabase&) = delete;
    RelicDatabase& operator=(const RelicDatabase&) = delete;

    std::unordered_map<RelicId, RelicDef> _defs;
    std::vector<RelicId> _order;
};

const RelicDef* findRelicDef(const RelicId& id);

#endif // RELIC_DATABASE_H
