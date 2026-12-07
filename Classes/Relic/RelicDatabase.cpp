#include "Relic/RelicDatabase.h"

RelicDatabase& RelicDatabase::instance()
{
    static RelicDatabase database;
    return database;
}

const RelicDef* RelicDatabase::find(const RelicId& defId) const
{
    static const RelicDef journeyBadge = [] {
        RelicDef definition;
        definition.id = "journey_badge";
        definition.name = "启程徽章";
        definition.description = "战斗开始时，获得 2 点格挡。";
        definition.pool = "shared";
        definition.trigger = RelicTrigger::ON_BATTLE_START;
        definition.effects.push_back({ RelicEffectType::BLOCK, RelicTargetScope::SELF, 2,{} });
        return definition;
        }();

    return journeyBadge.id == defId ? &journeyBadge : nullptr;
}

const RelicDef* findRelicDef(const RelicId& id)
{
    return RelicDatabase::instance().find(id);
}
