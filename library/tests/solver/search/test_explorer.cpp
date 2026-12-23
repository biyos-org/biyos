#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "mixed.hpp"
#include "model/kinds.hpp"
#include "model/model.hpp"
#include "rig.hpp"
#include "solver/search/explorer.hpp"
#include "tree/domain.hpp"
#include "tree/search.hpp"
#include "tree/store.hpp"

#include <gtest/gtest.h>

#include <span>

namespace
{

using biyos::TerminationStatus;
using biyos::solver::search::Explorer;
using biyos::test::bowl;
using biyos::test::built;
using biyos::test::Rig;

class Interrupting final : public biyos::tree::Explorer
{
  public:
    Interrupting(Rig &rig, Explorer &explorer) : rig_(rig), explorer_(explorer) {}

    biyos::tree::Evaluation evaluate(const biyos::tree::Node &node,
                                     const biyos::tree::Box &box,
                                     biyos::Real incumbent) override
    {
        rig_.env.interrupt().request();
        return explorer_.evaluate(node, box, incumbent);
    }

    void accept(const biyos::tree::Node &node) override { explorer_.accept(node); }

    std::span<const biyos::tree::Branch> split(const biyos::tree::Node &node,
                                               const biyos::tree::Box &box,
                                               const biyos::tree::Bounds &bounds) override
    {
        return explorer_.split(node, box, bounds);
    }

  private:
    Rig &rig_;
    Explorer &explorer_;
};

biyos::tree::Result searched(Rig &rig, biyos::tree::Explorer &explorer)
{
    biyos::tree::Search search(rig.env.registry(), rig.lookup, rig.node.box());
    return search.run(explorer, rig.deadline, rig.timing);
}

Explorer explorer_of(Rig &rig)
{
    return {rig.node, rig.env.registry(), rig.lookup, rig.deadline, rig.timing};
}

}

TEST(ExplorerTest, Incumbent)
{
    Rig rig(built(bowl()));
    Explorer explorer = explorer_of(rig);
    const biyos::tree::Result result = searched(rig, explorer);
    ASSERT_TRUE(result.tree.incumbent);
    ASSERT_EQ(explorer.incumbent().size(), 2U);
    const biyos::Real whole = explorer.incumbent()[0];
    EXPECT_TRUE(biyos::holds(biyos::VariableKind::Integer, whole, rig.tolerances));
    const biyos::Real objective = rig.problem.objective(explorer.incumbent());
    EXPECT_TRUE(biyos::identical(objective, result.tree.incumbent->objective));
}

TEST(ExplorerTest, Interrupted)
{
    Rig rig(built(bowl()));
    Explorer explorer = explorer_of(rig);
    Interrupting interrupting(rig, explorer);
    const biyos::tree::Result result = searched(rig, interrupting);
    EXPECT_EQ(result.report.status, TerminationStatus::UserStop);
    EXPECT_EQ(result.tree.nodes, 1);
}

TEST(ExplorerTest, Late)
{
    Rig rig(built(bowl()), {.time = 0.0});
    Explorer explorer = explorer_of(rig);
    const biyos::tree::Result result = searched(rig, explorer);
    EXPECT_EQ(result.report.status, TerminationStatus::TimeLimit);
    EXPECT_EQ(result.tree.nodes, 0);
}
