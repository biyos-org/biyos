#include "tally.hpp"

#include "core/env/error.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/clock.hpp"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <span>

namespace biyos::test
{

namespace
{

std::unique_ptr<Tally> make_scan(const Lookup &lookup)
{
    return std::make_unique<Scan>(lookup.get_int(kTallyFloor));
}

std::unique_ptr<Tally> make_sorted(const Lookup &)
{
    return std::make_unique<Sorted>();
}

}

Scan::Scan(int floor) noexcept : floor_(floor) {}

void Scan::prepare(std::size_t) {}

std::size_t Scan::count(std::span<const int> values)
{
    const auto above = [this](int value) { return value > floor_; };
    return static_cast<std::size_t>(std::ranges::count_if(values, above));
}

void Sorted::prepare(std::size_t most)
{
    work_.resize(most);
}

std::size_t Sorted::count(std::span<const int> values)
{
    if (values.size() > work_.size())
    {
        throw Error(ErrorKind::Internal, "sorted tally", "was not prepared for the input");
    }
    const auto copied = std::span(work_).first(values.size());
    std::ranges::copy(values, copied.begin());
    std::ranges::sort(copied);
    const auto first = std::ranges::upper_bound(copied, 0);
    return static_cast<std::size_t>(copied.end() - first);
}

void add_tallies(Registry &registry)
{
    registry.add<Tally>("scan", kScanOptions, make_scan);
    registry.add<Tally>("sorted", {}, make_sorted);
}

std::unique_ptr<Env> tally_env()
{
    auto env = std::make_unique<Env>(std::make_unique<SystemClock>(), kTallySpecs);
    add_tallies(env->registry());
    return env;
}

}
