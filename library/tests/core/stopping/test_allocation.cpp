#include "allocations.hpp"
#include "core/env/env.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/clock.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/interrupt.hpp"
#include "core/timing/timer.hpp"
#include "solver/bricks.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <limits>
#include <vector>

namespace
{

using biyos::Deadline;
using biyos::Env;
using biyos::FakeClock;
using biyos::Interrupt;
using biyos::Lookup;
using biyos::Real;
using biyos::Stopping;
using biyos::Timing;
using biyos::TimingTree;
using biyos::stopping::Entry;
using biyos::stopping::Multipliers;
using biyos::stopping::Policy;
using biyos::stopping::Record;
using biyos::test::allocations;

constexpr Real kInfinity = std::numeric_limits<Real>::infinity();

}

TEST(AllocationTest, Stopping)
{
    Env env;
    biyos::solver::add_bricks(env.registry(), env.pool());
    const Lookup lookup(env.options());
    const FakeClock clock;
    const Interrupt interrupt;
    const Deadline deadline(lookup, clock, interrupt);
    const std::vector<Entry> entries{{.value = 0.5, .lower = 0.0, .upper = 1.0, .own = {}},
                                     {.value = -2.0, .lower = 0.0, .upper = kInfinity, .own = {}}};
    Record record;
    record.bounds = entries;
    record.rows = entries;
    record.stationarity = 1.0;
    record.complementarity = 1.0;
    record.scales = {.gradient = 1.0,
                     .multipliers = Multipliers{},
                     .objective = 1.0,
                     .restoration = std::nullopt};
    record.iteration = 1;
    record.deadline = &deadline;
    Policy policy(env.registry(), lookup, Stopping::Kkt);
    TimingTree tree;
    const Timing timing{env.stream(), tree};
    policy.decide(record, timing);
    const std::size_t first = allocations();
    policy.decide(record, timing);
    policy.decide(record, timing);
    EXPECT_EQ(allocations(), first);
}
