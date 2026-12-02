#ifndef SHATTERED_SPIRE_CORE_RNG_H
#define SHATTERED_SPIRE_CORE_RNG_H

#include <algorithm>
#include <cstdint>
#include <random>
#include <utility>
#include <vector>

/**
 * @brief 一局游戏共用的确定性随机源。
 *
 * 同一个种子必须产生完全相同的序列，否则「复现某局的 bug / 分享种子」
 * 都做不到。洗牌、奖励、敌人意图都从这里取，不要用 rand()。
 *
 * 开局种子由 Seed.h 的 generateSeed() 生成；战斗如果不想影响主序列，
 * 可以用 run.seed 派生一个独立的 Rng，例如 Rng battleRng(run.seed ^ floor)。
 *
 * 用法：
 *   Rng rng(run.seed);
 *   int damage = rng.range(5, 8);
 *   rng.shuffle(deck);
 */
class Rng
{
public:
    explicit Rng(std::uint32_t seed = 0)
        : _seed(seed), _engine(seed)
    {
    }

    void reseed(std::uint32_t seed)
    {
        _seed = seed;
        _engine.seed(seed);
    }

    std::uint32_t seed() const { return _seed; }

    // 闭区间 [lo, hi]；传反了会自动交换。
    int range(int lo, int hi)
    {
        if (hi < lo)
        {
            std::swap(lo, hi);
        }
        std::uniform_int_distribution<int> dist(lo, hi);
        return dist(_engine);
    }

    // p <= 0 恒 false，p >= 1 恒 true。
    bool chance(double p)
    {
        if (p <= 0.0)
        {
            return false;
        }
        if (p >= 1.0)
        {
            return true;
        }
        std::bernoulli_distribution dist(p);
        return dist(_engine);
    }

    // 需要自己拼种子或做哈希时用。
    std::uint32_t nextUInt()
    {
        std::uniform_int_distribution<std::uint32_t> dist;
        return dist(_engine);
    }

    // std::shuffle 保证同一引擎状态下的结果可复现。
    template <typename T>
    void shuffle(std::vector<T>& items)
    {
        std::shuffle(items.begin(), items.end(), _engine);
    }

private:
    std::uint32_t _seed = 0;
    std::mt19937  _engine;
};

#endif // SHATTERED_SPIRE_CORE_RNG_H
