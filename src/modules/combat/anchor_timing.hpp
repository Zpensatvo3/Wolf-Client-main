#pragma once
#include "anchor_config.hpp"
#include <random>

namespace anchor_engine
{
    template<class Rng>
    int random_delay(int base, int variance, Rng& random)
    {
        base = std::clamp(base, 0, 500);
        variance = std::clamp(variance, 0, 150);
        const int low = std::max(0, base - variance), high = std::min(500, base + variance);
        return std::uniform_int_distribution<int>(low, high)(random);
    }
}
