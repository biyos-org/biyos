#include "core/events/event.hpp"
#include "core/timing/timer.hpp"
#include "programs.hpp"
#include "runner.hpp"
#include "simplex/outcome.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace
{

using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::Field;
using biyos::TimingTree;
using biyos::simplex::Outcome;
using biyos::test::expect_optimal;
using biyos::test::kPriced;
using biyos::test::residual_of;
using biyos::test::Runner;

std::vector<std::string> names_of(const Event &event)
{
    std::vector<std::string> names;
    std::ranges::transform(event.fields, std::back_inserter(names), &Field::name);
    return names;
}

}

TEST(EngineTest, Progress)
{
    std::vector<Event> events;
    Runner runner;
    const auto store = [&events](const Event &event) { events.push_back(event); };
    runner.env().events().add_hook(EventKind::Iteration, EventLevel::Info, store);
    const Outcome outcome = runner.solve(kPriced);
    expect_optimal(kPriced, outcome);
    const std::vector<std::string>
        names{"iter", "phase", "obj", "primal", "dual", "flips", "shifts", "nnz"};
    ASSERT_GE(events.size(), 3U);
    for (const Event &event : events)
    {
        EXPECT_EQ(event.module, "simplex");
        EXPECT_EQ(names_of(event), names);
    }
    const std::vector<Field> &last = events.back().fields;
    EXPECT_EQ(events[1].fields[1].value, "1");
    EXPECT_EQ(last[0].value, std::to_string(outcome.record.iterations));
    EXPECT_EQ(last[1].value, "2");
    EXPECT_NEAR(std::stod(last[2].value), residual_of(kPriced, outcome.point).objective, 1e-5);
    EXPECT_EQ(std::stod(last[3].value), 0.0);
}

TEST(EngineTest, Phases)
{
    Runner runner;
    expect_optimal(kPriced, runner.solve(kPriced));
    std::map<std::string_view, std::int64_t> counts;
    for (const TimingTree::Node &node : runner.tree().nodes())
    {
        counts[node.name] += node.count;
    }
    EXPECT_EQ(counts["phase1"], 1);
    EXPECT_EQ(counts["phase2"], 2);
}
