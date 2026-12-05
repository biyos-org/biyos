#include "front.hpp"

#include "core/bricks/registry.hpp"
#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/pivot/pivot.hpp"
#include "linalg/pivot/threshold.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/forest.hpp"
#include "linalg/symbolic/statistics.hpp"
#include "utils/draws.hpp"
#include "utils/timing.hpp"

#include <cstdint>
#include <memory>
#include <ostream>
#include <random>

namespace biyos::bench
{

namespace
{

constexpr double kLeast = 0.2;

linalg::Block random_front(Index size)
{
    std::mt19937_64 engine{kSeed};
    linalg::Block front(size, size);
    for (Index j = 0; j < size; ++j)
    {
        for (Index i = j; i < size; ++i)
        {
            const Real value = static_cast<Real>(engine() % (2 * kSteps + 1)) * kStep - 1.0;
            front.at(i, j) = value;
            front.at(j, i) = value;
        }
    }
    return front;
}

struct Timed
{
    linalg::Elimination elimination;
    std::int64_t repeats;
    double seconds;
};

Offset flops_of(Index size, Index summed)
{
    return linalg::symbolic::flops_of(
        {.start = 0, .stop = summed, .front = size, .parent = linalg::symbolic::kRoot});
}

void print(const Timed &timed, Index size, Index summed, std::ostream &out)
{
    const linalg::Counts &counts = timed.elimination.counts;
    out << "factor " << timed.seconds / static_cast<double>(timed.repeats) << '\n';
    out << "size " << size << '\n';
    out << "summed " << summed << '\n';
    out << "flops " << flops_of(size, summed) << '\n';
    out << "positive " << counts.positive << '\n';
    out << "negative " << counts.negative << '\n';
    out << "zero " << counts.zero << '\n';
    out << "delayed " << summed - timed.elimination.count << '\n';
    out << "repeats " << timed.repeats << '\n';
}

}

void time_front(Env &env, Index size, Index summed, std::ostream &out)
{
    if (summed > size)
    {
        throw Error(ErrorKind::InvalidArgument, "front", "has more summed columns than rows");
    }
    const Lookup lookup(env.options());
    const std::unique_ptr<linalg::Kernel> kernel = env.registry().select<linalg::Kernel>(lookup);
    const linalg::Pivoting::Settings settings = linalg::settings_of(Tolerances(lookup));
    linalg::Threshold pivoting;
    pivoting.prepare(size);
    const linalg::Block original = random_front(size);
    linalg::Block front = original;
    TimingTree tree;
    Timed timed{};
    while (seconds_of(tree) < kLeast)
    {
        front = original;
        const Timer timer(env.stream(), tree, "bench", "front");
        timed.elimination =
            pivoting.eliminate(*kernel, {linalg::tile_of(front), summed}, {}, settings);
        ++timed.repeats;
    }
    timed.seconds = seconds_of(tree);
    print(timed, size, summed, out);
}

}
