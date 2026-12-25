#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/options.hpp"
#include "programs.hpp"
#include "random.hpp"
#include "relay.hpp"
#include "runner.hpp"
#include "simplex/ratio/ratio.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace
{

using biyos::Factory;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Option;
using biyos::Real;
using biyos::to_index;
using biyos::to_size;
using biyos::simplex::Limits;
using biyos::simplex::Ratio;
using biyos::simplex::Step;
using biyos::simplex::Window;
using biyos::test::at_least;
using biyos::test::Engine;
using biyos::test::expect_optimal;
using biyos::test::Program;
using biyos::test::Relay;
using biyos::test::Runner;
using biyos::test::unit;

constexpr Index kRows = 5;

struct Look
{
    bool fresh;
    std::vector<Real> d;
    std::vector<Real> lower;
    std::vector<Real> upper;
    Real slope;
    Real length;
    std::vector<Index> flips;
};

std::vector<Real> copy_of(std::span<const Real> values)
{
    return {values.begin(), values.end()};
}

class Spy final : public Relay
{
  public:
    Spy(const Lookup &lookup, std::vector<Look> &looks) : Relay(lookup), looks_(looks) {}

    void reset(Window window) override
    {
        fresh_ = true;
        Relay::reset(window);
    }

    Step choose(std::span<const Real> values,
                std::span<const Real> direction,
                const Limits &limits,
                Real slope) override
    {
        const Step step = Relay::choose(values, direction, limits, slope);
        looks_.push_back({.fresh = fresh_,
                          .d = copy_of(values),
                          .lower = copy_of(limits.lower),
                          .upper = copy_of(limits.upper),
                          .slope = slope,
                          .length = step.length,
                          .flips = {step.flips.begin(), step.flips.end()}});
        fresh_ = false;
        return step;
    }

  private:
    std::vector<Look> &looks_;
    bool fresh_ = true;
};

Program boxed(std::uint64_t seed, Index rows, std::size_t columns)
{
    Engine engine(seed);
    Program program;
    program.allowance = 0.0;
    std::vector<Real> most(to_size(rows), 0.0);
    for (std::size_t j = 0; j < columns; ++j)
    {
        const Real width = 0.5 + unit(engine);
        Program::Variable variable{.cost = unit(engine),
                                   .range = {.lower = 0.0, .upper = width},
                                   .column = {}};
        for (std::size_t i = 0; i < most.size(); ++i)
        {
            const Real value = 0.1 + unit(engine);
            variable.column.push_back({.row = to_index(i), .value = value});
            most[i] += value * width;
        }
        program.variables.push_back(variable);
    }
    for (const Real reach : most)
    {
        program.rows.push_back({.range = at_least((0.4 + 0.2 * unit(engine)) * reach)});
    }
    return program;
}

Program::Range range_at(const Program &program, std::size_t j)
{
    const std::size_t columns = program.variables.size();
    return j < columns ? program.variables[j].range : program.rows[j - columns].range;
}

Real held_objective(const Program &program, const Look &look)
{
    Real sum = program.constant;
    for (std::size_t j = 0; j < look.d.size(); ++j)
    {
        const Program::Range range = range_at(program, j);
        const Real value = look.upper[j] == kInfinity ? range.lower : range.upper;
        sum += std::isfinite(value) ? look.d[j] * value : 0.0;
    }
    return sum;
}

Real lost(const Program &program, const Look &look, const Look &next)
{
    Real sum = 0.0;
    for (const Index j : look.flips)
    {
        const Program::Range range = range_at(program, to_size(j));
        sum += std::abs(next.d[to_size(j)]) * (range.upper - range.lower);
    }
    return sum;
}

struct Tally
{
    int steps = 0;
    Real lost = 0.0;
};

void compare(const Program &program, const Look &look, const Look &next, Tally &tally)
{
    if (next.fresh)
    {
        return;
    }
    const Real drop = lost(program, look, next);
    const Real change = held_objective(program, next) - held_objective(program, look);
    EXPECT_NEAR(change, look.length * look.slope - drop, 1e-9);
    tally.lost = (std::max)(tally.lost, drop);
    ++tally.steps;
}

}

TEST(EngineTest, Identity)
{
    Tally tally;
    for (std::uint64_t seed = 0; seed < 20; ++seed)
    {
        std::vector<Look> looks;
        const auto spy = [&looks](const Lookup &lookup)
        { return std::make_unique<Spy>(lookup, looks); };
        Runner runner{Factory<Ratio>(spy)};
        runner.env().options().set_double(Option::ComplAbs, 0.0);
        const Program program = boxed(seed, kRows, 60);
        expect_optimal(program, runner.solve(program));
        for (std::size_t k = 0; k + 1 < looks.size(); ++k)
        {
            compare(program, looks[k], looks[k + 1], tally);
        }
    }
    EXPECT_GT(tally.steps, 20);
    EXPECT_GT(tally.lost, 1e-3);
}
