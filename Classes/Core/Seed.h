#ifndef SHATTERED_SPIRE_CORE_SEED_H
#define SHATTERED_SPIRE_CORE_SEED_H

#include <chrono>
#include <cstdint>
#include <random>

/**
 * @brief 生成一局新游戏的种子。
 *
 * 约定：seed == 0 表示「由系统自动生成」，所以本函数保证返回值非 0。
 * 想复现某一局时不要调用它，直接把已知种子传给 GameManager::startNewRun。
 *
 * 为什么混三种来源：
 *   - std::random_device：常规熵源；
 *   - 高精度时钟：兜底 random_device 实现是确定性的情况（部分 MinGW 会这样）；
 *   - 自增计数器：保证同一进程内连续开局也不会拿到同一个种子。
 *
 * 只在开局调用，性能不重要；要求单线程调用（游戏主线程即可）。
 */
inline std::uint32_t generateSeed()
{
    static std::random_device device;
    static std::uint32_t counter = 0;

    const auto ticks = static_cast<std::uint64_t>(
        std::chrono::high_resolution_clock::now().time_since_epoch().count());

    std::uint32_t seed = static_cast<std::uint32_t>(device());
    seed ^= static_cast<std::uint32_t>(ticks);
    seed ^= static_cast<std::uint32_t>(ticks >> 32);
    seed ^= (++counter) * 2654435761u; // Knuth 乘法散列，打散连续的 counter

    return seed == 0 ? 1u : seed;
}

#endif // SHATTERED_SPIRE_CORE_SEED_H
