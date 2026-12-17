#include "../src/modules/combat/anchor_config.hpp"
#include "../src/modules/combat/anchor_timing.hpp"
#include <cassert>
#include <iostream>
#include <set>

int main()
{
    using namespace anchor_engine;
    std::mt19937_64 random{42};
    assert(random_delay(30, 0, random) == 30);
    std::set<int> observed;
    for (int i = 0; i < 1000; ++i)
    {
        const int delay = random_delay(40, 10, random);
        assert(delay >= 30 && delay <= 50);
        observed.insert(delay);
    }
    assert(observed.size() > 10);

    for (int base : {-1000, 0, 1, 150, 499, 500, 1000})
        for (int variance : {-999, 0, 14, 150, 999})
            for (int i = 0; i < 100; ++i)
            {
                const int result = random_delay(base, variance, random);
                assert(result >= 0 && result <= 500);
                assert(result >= std::max(0, std::clamp(base, 0, 500) - std::clamp(variance, 0, 150)));
                assert(result <= std::min(500, std::clamp(base, 0, 500) + std::clamp(variance, 0, 150)));
            }
    assert(schema().size() == 8);
    std::cout << "Anchor timing: Safe Anchor schema and bounded random variation passed\n";
}
