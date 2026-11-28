#include "draws.hpp"

#include "core/numbers.hpp"

#include <cstdint>
#include <numeric>
#include <utility>
#include <vector>

namespace biyos::test
{

namespace
{

constexpr Index kEighths = 8;
constexpr Real kEighth = 0.125;
constexpr Index kPivots = 3;
constexpr Real kSmallest = 2.0;

Real signed_draw(Engine &engine, Real magnitude)
{
    return below(engine, 2) == 0 ? magnitude : -magnitude;
}

}

Index below(Engine &engine, Index n)
{
    return static_cast<Index>(engine() % static_cast<std::uint64_t>(n));
}

Real dyadic(Engine &engine)
{
    const Index eighths = 1 + below(engine, kEighths);
    return signed_draw(engine, kEighth * eighths);
}

Real pivot(Engine &engine)
{
    return signed_draw(engine, kSmallest + below(engine, kPivots));
}

std::vector<Index> shuffled(Engine &engine, Index n)
{
    std::vector<Index> items(to_size(n));
    std::iota(items.begin(), items.end(), Index{0});
    for (Index k = n - 1; k > 0; --k)
    {
        std::swap(items[to_size(k)], items[to_size(below(engine, k + 1))]);
    }
    return items;
}

}
