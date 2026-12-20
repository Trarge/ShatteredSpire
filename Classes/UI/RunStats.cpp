#include "UI/RunStats.h"

namespace
{
    int g_battles = 0;
    int g_kills   = 0;
}

namespace RunStats
{
    void reset()
    {
        g_battles = 0;
        g_kills   = 0;
    }

    void addBattle()
    {
        ++g_battles;
    }

    void addKill(int count)
    {
        if (count > 0)
        {
            g_kills += count;
        }
    }

    int battles()
    {
        return g_battles;
    }

    int kills()
    {
        return g_kills;
    }
}
