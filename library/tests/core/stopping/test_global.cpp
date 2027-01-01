#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/global.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/clock.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/interrupt.hpp"
#include "core/timing/timer.hpp"
#include "solver/bricks.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

namespace
{

using namespace std::chrono_literals;
using biyos::Claim;
using biyos::Deadline;
using biyos::Env;
using biyos::FakeClock;
using biyos::Index;
using biyos::Interrupt;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Option;
using biyos::Options;
using biyos::Real;
using biyos::TerminationStatus;
using biyos::Timing;
using biyos::TimingTree;
using biyos::stopping::global_preset;
using biyos::stopping::Incumbent;
using biyos::stopping::Policy;
using biyos::stopping::Record;
using biyos::stopping::Report;
using biyos::stopping::Tree;

constexpr std::array<std::string_view, 3> kNames{"optgap", "nodes", "deadline"};

struct Search
{
    std::optional<Claim> found;
    Real bound;
    Real proven;
    Index open;
    bool undecided = false;
    bool refuted = false;
};

constexpr Search kApart{.found = Claim::Local, .bound = 0.0, .proven = 0.0, .open = 0};
constexpr Search kMet{.found = Claim::Local, .bound = 10.0, .proven = 10.0, .open = 0};
constexpr Search kRefuted{.found = std::nullopt,
                          .bound = kInfinity,
                          .proven = kInfinity,
                          .open = 0,
                          .refuted = true};

Report restrained(Report report, Claim most)
{
    biyos::stopping::restrain(report, most);
    return report;
}

class GlobalTest : public testing::Test
{
  protected:
    GlobalTest() { biyos::solver::add_bricks(env_.registry(), env_.pool()); }

    Record record_of(const Search &search, Index nodes = 1) const
    {
        Record record;
        record.tree = Tree{.incumbent = std::nullopt,
                           .bound = search.bound,
                           .proven = search.proven,
                           .nodes = nodes,
                           .open = search.open,
                           .undecided = search.undecided,
                           .refuted = search.refuted};
        if (search.found)
        {
            record.tree->incumbent = Incumbent{.objective = 10.0, .claim = *search.found};
        }
        record.deadline = &deadline_;
        return record;
    }

    Report decided(const Search &search, Index nodes = 1)
    {
        return decide(record_of(search, nodes));
    }

    Report decide(const Record &record)
    {
        const Lookup lookup(options_);
        Policy policy(env_.registry(), lookup, global_preset());
        TimingTree tree;
        return policy.decide(record, Timing{env_.stream(), tree});
    }

    void expect(const Report &report, TerminationStatus status, Claim claim) const
    {
        EXPECT_EQ(report.status, status);
        EXPECT_EQ(report.claim, claim);
    }

    Env env_;
    Options options_{env_};
    FakeClock clock_;
    Interrupt interrupt_;
    Deadline deadline_{Lookup(options_), clock_, interrupt_};
};

}

TEST_F(GlobalTest, Names)
{
    const Report report = decided({.found = Claim::Local, .bound = 0.0, .proven = 0.0, .open = 1});
    ASSERT_EQ(report.checks.size(), kNames.size());
    for (std::size_t i = 0; i < kNames.size(); ++i)
    {
        EXPECT_EQ(report.checks[i].name, kNames[i]);
    }
}

TEST_F(GlobalTest, Proved)
{
    expect(decided({.found = Claim::Local, .bound = 10.0, .proven = 10.0, .open = 3}),
           TerminationStatus::Optimal,
           Claim::Global);
    expect(decided({.found = Claim::None, .bound = 10.0, .proven = 10.0, .open = 0}),
           TerminationStatus::Optimal,
           Claim::Global);
}

TEST_F(GlobalTest, Unproved)
{
    expect(decided({.found = Claim::Local, .bound = 10.0, .proven = 5.0, .open = 3}),
           TerminationStatus::LocallySolved,
           Claim::Local);
    expect(decided({.found = Claim::None, .bound = 10.0, .proven = 5.0, .open = 3}),
           TerminationStatus::NotSolved,
           Claim::None);
}

TEST_F(GlobalTest, Open)
{
    expect(decided({.found = Claim::Local, .bound = 0.0, .proven = 0.0, .open = 3}),
           TerminationStatus::NotSolved,
           Claim::None);
    expect(decided({.found = std::nullopt, .bound = kInfinity, .proven = kInfinity, .open = 1}),
           TerminationStatus::NotSolved,
           Claim::None);
}

TEST_F(GlobalTest, NodeLimit)
{
    options_.set_int(Option::NodeLimit, 5);
    expect(decided({.found = Claim::Local, .bound = 0.0, .proven = 0.0, .open = 3}, 5),
           TerminationStatus::NodeLimit,
           Claim::Local);
    expect(decided({.found = std::nullopt, .bound = 0.0, .proven = 0.0, .open = 3}, 5),
           TerminationStatus::NodeLimit,
           Claim::None);
    expect(decided({.found = std::nullopt, .bound = 0.0, .proven = 0.0, .open = 0}, 5),
           TerminationStatus::NodeLimit,
           Claim::None);
}

TEST_F(GlobalTest, LastNode)
{
    options_.set_int(Option::NodeLimit, 5);
    expect(decided({.found = Claim::Local, .bound = 10.0, .proven = 10.0, .open = 3}, 5),
           TerminationStatus::Optimal,
           Claim::Global);
    expect(decided(kRefuted, 5), TerminationStatus::Infeasible, Claim::Global);
}

TEST_F(GlobalTest, Deadline)
{
    options_.set_double(Option::TimeLimit, 1.0);
    const Deadline deadline(Lookup(options_), clock_, interrupt_);
    clock_.advance_wall(1s);
    Record record;
    record.tree = Tree{.incumbent = Incumbent{.objective = 10.0, .claim = Claim::None},
                       .bound = 0.0,
                       .proven = 0.0,
                       .nodes = 1,
                       .open = 3,
                       .undecided = false};
    record.deadline = &deadline;
    expect(decide(record), TerminationStatus::TimeLimit, Claim::None);
}

TEST_F(GlobalTest, Exhausted)
{
    expect(decided(kApart), TerminationStatus::LocallySolved, Claim::Local);
    expect(decided(kRefuted), TerminationStatus::Infeasible, Claim::Global);
    expect(decided({.found = std::nullopt, .bound = kInfinity, .proven = 0.0, .open = 0}),
           TerminationStatus::LocallyInfeasible,
           Claim::Local);
}

TEST_F(GlobalTest, Refuted)
{
    const Search open{.found = std::nullopt,
                      .bound = kInfinity,
                      .proven = kInfinity,
                      .open = 1,
                      .refuted = true};
    expect(decided(open), TerminationStatus::NotSolved, Claim::None);
    const Search found{.found = Claim::Local,
                       .bound = 0.0,
                       .proven = 0.0,
                       .open = 0,
                       .refuted = true};
    expect(decided(found), TerminationStatus::LocallySolved, Claim::Local);
}

TEST_F(GlobalTest, NoExactPoint)
{
    expect(decided({.found = std::nullopt, .bound = kInfinity, .proven = kInfinity, .open = 0}),
           TerminationStatus::LocallyInfeasible,
           Claim::Local);
}

TEST_F(GlobalTest, Undecided)
{
    const Search search{.found = std::nullopt,
                        .bound = 0.0,
                        .proven = 0.0,
                        .open = 0,
                        .undecided = true};
    expect(decided(search), TerminationStatus::NotSolved, Claim::None);
}

TEST_F(GlobalTest, NoTree)
{
    Record record;
    record.deadline = &deadline_;
    expect(decide(record), TerminationStatus::NotSolved, Claim::None);
}

TEST_F(GlobalTest, GapRechecked)
{
    const Lookup lookup(options_);
    Policy policy(env_.registry(), lookup, global_preset());
    TimingTree tree;
    expect(policy.decide(record_of(kApart), Timing{env_.stream(), tree}),
           TerminationStatus::LocallySolved,
           Claim::Local);
    interrupt_.request();
    expect(policy.recheck(record_of(kApart)), TerminationStatus::LocallySolved, Claim::Local);
    expect(policy.recheck(record_of(kMet)), TerminationStatus::Optimal, Claim::Global);
}

TEST_F(GlobalTest, Rechecked)
{
    const Lookup lookup(options_);
    Policy policy(env_.registry(), lookup, global_preset());
    TimingTree tree;
    Report report = policy.decide(record_of(kApart), Timing{env_.stream(), tree});
    interrupt_.request();
    policy.recheck(record_of(kMet), report);
    expect(report, TerminationStatus::Optimal, Claim::Global);
    expect(policy.recheck(record_of(kApart)), TerminationStatus::LocallySolved, Claim::Local);
}

TEST_F(GlobalTest, LimitKept)
{
    const Lookup lookup(options_);
    Policy policy(env_.registry(), lookup, global_preset());
    TimingTree tree;
    interrupt_.request();
    expect(policy.decide(record_of(kApart), Timing{env_.stream(), tree}),
           TerminationStatus::UserStop,
           Claim::Local);
    Record record = record_of(kApart);
    record.deadline = nullptr;
    expect(policy.recheck(record), TerminationStatus::UserStop, Claim::Local);
    record.tree = record_of(kMet).tree;
    expect(policy.recheck(record), TerminationStatus::Optimal, Claim::Global);
}

TEST_F(GlobalTest, Restrained)
{
    const Report global = decided(kMet);
    expect(restrained(global, Claim::Global), TerminationStatus::Optimal, Claim::Global);
    expect(restrained(global, Claim::Local), TerminationStatus::LocallySolved, Claim::Local);
    expect(restrained(global, Claim::None), TerminationStatus::NotSolved, Claim::None);
    const Report local = decided(kApart);
    expect(restrained(local, Claim::Global), TerminationStatus::LocallySolved, Claim::Local);
    expect(restrained(local, Claim::None), TerminationStatus::NotSolved, Claim::None);
    options_.set_int(Option::NodeLimit, 5);
    const Report limited =
        decided({.found = Claim::Local, .bound = 0.0, .proven = 0.0, .open = 3}, 5);
    expect(restrained(limited, Claim::None), TerminationStatus::NodeLimit, Claim::None);
}
