#include "core/env/status.hpp"
#include "core/events/event.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/options.hpp"
#include "core/text/text.hpp"
#include "explorers.hpp"
#include "fixture.hpp"
#include "knapsack.hpp"
#include "tree/search.hpp"

#include <gtest/gtest.h>

#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{

using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::kInfinity;
using biyos::Option;
using biyos::text_of;
using biyos::test::bounded;
using biyos::test::estimated;
using biyos::test::exact;
using biyos::test::Greedy;
using biyos::test::infeasible;
using biyos::test::kFound;
using biyos::test::kHalfGap;
using biyos::test::kItems;
using biyos::test::Knapsack;
using biyos::test::knapsack_of;
using biyos::test::Step;
using biyos::test::unresolved;
using biyos::tree::Candidate;
using biyos::tree::Result;

constexpr unsigned kInstances = 20;

std::string field_of(const Event &event, std::string_view name)
{
    for (const auto &[key, value] : event.fields)
    {
        if (key == name)
        {
            return value;
        }
    }
    return {};
}

std::string line_of(const Event &event)
{
    std::string line = event.module;
    for (const auto &[key, value] : event.fields)
    {
        line += " " + key + "=" + value;
    }
    return line;
}

class VisitTest : public biyos::test::SearchFixture
{
  protected:
    void listen()
    {
        const auto record = [this](const Event &event) { events_.push_back(event); };
        env_.events().add_hook(EventKind::Node, EventLevel::Info, record);
    }

    std::vector<std::string> heard() const
    {
        std::vector<std::string> lines;
        for (const Event &event : events_)
        {
            lines.push_back(line_of(event));
        }
        return lines;
    }

    std::vector<std::string> lines(std::vector<Step> steps)
    {
        listen();
        scripted(std::move(steps));
        return heard();
    }

    std::vector<std::string> tree_of(const Knapsack &knapsack, std::string_view selector)
    {
        options_.set_string(Option::NodeSelect, selector);
        events_.clear();
        solved(knapsack);
        return heard();
    }

    Result solved(const Knapsack &knapsack)
    {
        allow(kHalfGap);
        Greedy greedy(knapsack, true);
        return searched(greedy, kItems);
    }

    std::vector<Event> events_;
};

}

TEST_F(VisitTest, Proofs)
{
    const std::vector<std::string> wanted{
        "tree id=0 depth=0 bound=5 proved=1 outcome=bounded split=2 open=2 global=5",
        "tree id=1 depth=1 bound=5 proved=1 outcome=bounded split=2 open=3 global=5 parent=0",
        "tree id=3 depth=2 bound=inf proved=1 outcome=infeasible split=0 open=2 global=5 parent=1",
        "tree id=4 depth=2 bound=9.5 proved=1 outcome=bounded split=0 open=1 global=5 parent=1",
        "tree id=2 depth=1 bound=10 proved=1 outcome=bounded split=0 open=0 global=9.5 parent=0 "
        "incumbent=10",
    };
    EXPECT_EQ(lines({{bounded(5.0), 2},
                     {bounded(3.0), 2},
                     {bounded(10.0, kFound), 0},
                     {infeasible(true), 0},
                     {bounded(9.5), 0}}),
              wanted);
}

TEST_F(VisitTest, Estimates)
{
    const Candidate far{.objective = 20.0, .converged = true};
    const std::vector<std::string> wanted{
        "tree id=0 depth=0 bound=4 proved=1 outcome=bounded split=2 open=2 global=4 incumbent=20",
        "tree id=1 depth=1 bound=8 proved=0 outcome=bounded split=0 open=1 global=4 parent=0 "
        "incumbent=20",
        "tree id=2 depth=1 bound=4 proved=1 outcome=unresolved split=2 open=2 global=4 parent=0 "
        "incumbent=20",
        "tree id=3 depth=2 bound=4 proved=0 outcome=infeasible split=0 open=1 global=4 parent=2 "
        "incumbent=20",
        "tree id=4 depth=2 bound=20 proved=1 outcome=bounded split=0 open=0 global=4 parent=2 "
        "incumbent=20",
    };
    EXPECT_EQ(lines({{bounded(4.0, far), 2},
                     {estimated(8.0), 0},
                     {unresolved(), 2},
                     {infeasible(false), 0},
                     {bounded(20.0), 0}}),
              wanted);
}

TEST_F(VisitTest, Inherited)
{
    const std::vector<std::string> wanted{
        "tree id=0 depth=0 bound=4 proved=1 outcome=bounded split=2 open=2 global=4",
        "tree id=1 depth=1 bound=4 proved=1 outcome=bounded split=0 open=1 global=4 parent=0",
        "tree id=2 depth=1 bound=8 proved=0 outcome=bounded split=2 open=2 global=4 parent=0",
        "tree id=3 depth=2 bound=8 proved=0 outcome=unresolved split=0 open=1 global=4 parent=2",
        "tree id=4 depth=2 bound=9 proved=1 outcome=bounded split=0 open=0 global=4 parent=2",
    };
    EXPECT_EQ(lines({{bounded(4.0), 2},
                     {estimated(3.0), 0},
                     {estimated(8.0), 2},
                     {unresolved(), 0},
                     {bounded(9.0), 0}}),
              wanted);
}

TEST_F(VisitTest, GlobalBound)
{
    const std::vector<std::string> wanted{
        "tree id=0 depth=0 bound=4 proved=0 outcome=bounded split=2 open=2 global=-inf",
        "tree id=1 depth=1 bound=5 proved=1 outcome=bounded split=0 open=1 global=-inf parent=0",
        "tree id=2 depth=1 bound=6 proved=1 outcome=bounded split=0 open=0 global=5 parent=0",
    };
    EXPECT_EQ(lines({{estimated(4.0), 2}, {bounded(5.0), 0}, {bounded(6.0), 0}}), wanted);
}

TEST_F(VisitTest, Exact)
{
    const std::vector<std::string> wanted{
        "tree id=0 depth=0 bound=4 proved=1 outcome=bounded split=2 open=2 global=6",
        "tree id=1 depth=1 bound=5 proved=1 outcome=bounded split=0 open=1 global=6 parent=0",
        "tree id=2 depth=1 bound=4 proved=0 outcome=infeasible split=0 open=0 global=6 parent=0",
    };
    EXPECT_EQ(lines({{exact(estimated(4.0), 6.0), 2},
                     {estimated(5.0), 0},
                     {exact(infeasible(false), kInfinity), 0}}),
              wanted);
}

TEST_F(VisitTest, Parents)
{
    listen();
    const Result result = solved(knapsack_of(3));
    ASSERT_EQ(events_.size(), biyos::to_size(result.tree.nodes));
    std::set<std::string> ids;
    for (const Event &event : events_)
    {
        const std::string parent = field_of(event, "parent");
        EXPECT_EQ(parent.empty(), ids.empty());
        EXPECT_TRUE(parent.empty() || ids.contains(parent));
        EXPECT_TRUE(ids.insert(field_of(event, "id")).second);
    }
    EXPECT_EQ(field_of(events_.back(), "global"), text_of(result.tree.proven));
}

TEST_F(VisitTest, Incumbent)
{
    listen();
    for (unsigned seed = 1; seed <= kInstances; ++seed)
    {
        const Knapsack knapsack = knapsack_of(seed);
        const std::vector<std::string> best = tree_of(knapsack, "best");
        ASSERT_FALSE(field_of(events_.front(), "incumbent").empty());
        EXPECT_EQ(tree_of(knapsack, "dive"), best);
    }
}

TEST_F(VisitTest, Unheard)
{
    const Knapsack knapsack = knapsack_of(5);
    const Result quiet = solved(knapsack);
    listen();
    const Result heard = solved(knapsack);
    EXPECT_EQ(quiet.tree.nodes, heard.tree.nodes);
    EXPECT_EQ(quiet.tree.bound, heard.tree.bound);
    EXPECT_EQ(quiet.source, heard.source);
}
