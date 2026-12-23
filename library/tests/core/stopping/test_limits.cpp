#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/limit/deadline.hpp"
#include "core/stopping/limit/iterations.hpp"
#include "core/stopping/limit/nodes.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/clock.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/interrupt.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <optional>

namespace
{

using namespace std::chrono_literals;
using biyos::Deadline;
using biyos::Env;
using biyos::FakeClock;
using biyos::Interrupt;
using biyos::Lookup;
using biyos::Option;
using biyos::Options;
using biyos::TerminationStatus;
using biyos::stopping::Check;
using biyos::stopping::Iterations;
using biyos::stopping::Kind;
using biyos::stopping::NodeLimit;
using biyos::stopping::Record;
using biyos::stopping::Tree;
using biyos::stopping::Verdict;

class LimitTest : public testing::Test
{
  protected:
    Check iterations(int iteration) const
    {
        Record record;
        record.iteration = iteration;
        return Iterations(Lookup(options_)).check(record);
    }

    Check nodes(int count) const
    {
        Record record;
        record.tree = Tree{.incumbent = std::nullopt,
                           .bound = 0.0,
                           .proven = 0.0,
                           .nodes = count,
                           .open = 1,
                           .undecided = false};
        return NodeLimit(Lookup(options_)).check(record);
    }

    Check timed(const Deadline &deadline) const
    {
        Record record;
        record.deadline = &deadline;
        return biyos::stopping::Deadline().check(record);
    }

    Env env_;
    Options options_{env_};
    FakeClock clock_;
    Interrupt interrupt_;
};

}

TEST_F(LimitTest, Iterations)
{
    const Check below = iterations(2999);
    EXPECT_EQ(below.kind, Kind::Limit);
    EXPECT_EQ(below.verdict, Verdict::Failed);
    EXPECT_EQ(below.status, TerminationStatus::NotSolved);
    EXPECT_EQ(below.value, 2999.0);
    EXPECT_EQ(below.threshold, 3000.0);
    EXPECT_TRUE(std::isnan(below.scale));
    const Check reached = iterations(3000);
    EXPECT_EQ(reached.verdict, Verdict::Passed);
    EXPECT_EQ(reached.status, TerminationStatus::IterationLimit);
    EXPECT_EQ(iterations(3001).verdict, Verdict::Passed);
}

TEST_F(LimitTest, IterationOptions)
{
    options_.set_int(Option::IterationLimit, 0);
    EXPECT_EQ(iterations(0).verdict, Verdict::Passed);
    options_.set_int(Option::IterationLimit, 5);
    EXPECT_EQ(iterations(4).verdict, Verdict::Failed);
    EXPECT_EQ(iterations(5).status, TerminationStatus::IterationLimit);
}

TEST_F(LimitTest, NoIteration)
{
    const Check check = Iterations(Lookup(options_)).check(Record{});
    EXPECT_EQ(check.kind, Kind::Limit);
    EXPECT_EQ(check.verdict, Verdict::Skipped);
    EXPECT_EQ(check.status, TerminationStatus::NotSolved);
}

TEST_F(LimitTest, Nodes)
{
    const Check unlimited = nodes(1000000);
    EXPECT_EQ(unlimited.kind, Kind::Limit);
    EXPECT_EQ(unlimited.verdict, Verdict::Failed);
    EXPECT_EQ(unlimited.status, TerminationStatus::NotSolved);
    EXPECT_EQ(unlimited.threshold, 2147483647.0);
    options_.set_int(Option::NodeLimit, 0);
    EXPECT_EQ(nodes(0).status, TerminationStatus::NodeLimit);
    options_.set_int(Option::NodeLimit, 5);
    EXPECT_EQ(nodes(4).verdict, Verdict::Failed);
    const Check reached = nodes(5);
    EXPECT_EQ(reached.verdict, Verdict::Passed);
    EXPECT_EQ(reached.status, TerminationStatus::NodeLimit);
    EXPECT_EQ(reached.value, 5.0);
    EXPECT_EQ(reached.threshold, 5.0);
}

TEST_F(LimitTest, NoTree)
{
    const Check check = NodeLimit(Lookup(options_)).check(Record{});
    EXPECT_EQ(check.verdict, Verdict::Skipped);
    EXPECT_EQ(check.status, TerminationStatus::NotSolved);
}

TEST_F(LimitTest, NoDeadline)
{
    const Check check = biyos::stopping::Deadline().check(Record{});
    EXPECT_EQ(check.kind, Kind::Limit);
    EXPECT_EQ(check.verdict, Verdict::Skipped);
    EXPECT_EQ(check.status, TerminationStatus::NotSolved);
}

TEST_F(LimitTest, Running)
{
    const Deadline deadline(Lookup(options_), clock_, interrupt_);
    clock_.advance_wall(1h);
    clock_.advance_cpu(1h);
    const Check check = timed(deadline);
    EXPECT_EQ(check.kind, Kind::Limit);
    EXPECT_EQ(check.verdict, Verdict::Failed);
    EXPECT_EQ(check.status, TerminationStatus::NotSolved);
}

TEST_F(LimitTest, Wall)
{
    options_.set_double(Option::TimeLimit, 1.0);
    const Deadline deadline(Lookup(options_), clock_, interrupt_);
    clock_.advance_wall(999ms);
    EXPECT_EQ(timed(deadline).verdict, Verdict::Failed);
    clock_.advance_wall(1ms);
    const Check check = timed(deadline);
    EXPECT_EQ(check.verdict, Verdict::Passed);
    EXPECT_EQ(check.status, TerminationStatus::TimeLimit);
}

TEST_F(LimitTest, Cpu)
{
    options_.set_double(Option::CpuTimeLimit, 1.0);
    const Deadline deadline(Lookup(options_), clock_, interrupt_);
    clock_.advance_cpu(1s);
    const Check check = timed(deadline);
    EXPECT_EQ(check.verdict, Verdict::Passed);
    EXPECT_EQ(check.status, TerminationStatus::CpuTimeLimit);
}

TEST_F(LimitTest, Interrupted)
{
    const Deadline deadline(Lookup(options_), clock_, interrupt_);
    interrupt_.request();
    const Check check = timed(deadline);
    EXPECT_EQ(check.verdict, Verdict::Passed);
    EXPECT_EQ(check.status, TerminationStatus::UserStop);
}
