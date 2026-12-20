#ifndef SHATTERED_SPIRE_UI_RUN_STATS_H
#define SHATTERED_SPIRE_UI_RUN_STATS_H

/**
 * @brief 本局战斗统计（只给结算界面用）。
 *
 * 只统计"击杀数 / 战斗场次"，不参与任何战斗规则。
 * 新开一局时由角色选择界面调用 reset()。
 * 说明：不写入存档，读档续玩后从 0 重新计数。
 */
namespace RunStats
{
    void reset();

    void addBattle();
    void addKill(int count = 1);

    int battles();
    int kills();
}

#endif // SHATTERED_SPIRE_UI_RUN_STATS_H
