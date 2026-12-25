#include "allocations.hpp"
#include "core/basis/status.hpp"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "corner.hpp"
#include "lines.hpp"
#include "model/model.hpp"
#include "presolve/engine.hpp"
#include "presolve/reduction.hpp"
#include "registered.hpp"
#include "sides.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <memory>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Lookup;
using biyos::Model;
using biyos::Timing;
using biyos::TimingTree;
using biyos::basis::Status;
using biyos::presolve::Engine;
using biyos::presolve::Reduction;
using biyos::test::allocations;
using biyos::test::column;
using biyos::test::Corner;
using biyos::test::Line;
using biyos::test::presolve_env;
using biyos::test::row;
using biyos::test::Sides;
using biyos::test::sides_of;
using biyos::test::slack_corner;
using biyos::test::term;

Model every_brick()
{
    const std::array columns{column(1.0, 1.0), column(-9.0, 9.0), column(-9.0, 9.0)};
    const std::array<Line, 4> lines{row({term(0, 1.0)}, 0.0, 2.0),
                                    row({term(1, 2.0)}, 2.0, 8.0),
                                    row({term(1, 2.0), term(2, 2.0)}, 0.0, 20.0),
                                    row({term(1, 1.0), term(2, 1.0)}, 2.0, 30.0)};
    return model_of(columns, lines);
}

}

TEST(AllocationTest, PresolveBasis)
{
    const std::unique_ptr<Env> env = presolve_env();
    TimingTree tree;
    const Timing timing{env->stream(), tree};
    Engine engine(env->registry(), Lookup(env->options()));
    const Reduction reduction = engine.reduce(every_brick(), timing);
    ASSERT_EQ(reduction.steps.size(), 4U);
    const Sides sides = sides_of(reduction.matrix);
    Corner corner = slack_corner(reduction.matrix);
    corner.columns[2] = Status::Basic;
    corner.rows[2] = Status::Lower;
    const std::size_t first = allocations();
    engine.undo(reduction, sides.box(), corner.vertex());
    const std::size_t undone = allocations();
    const std::vector<Status> rows = corner.rows;
    const std::size_t copied = allocations();
    engine.forward(reduction, corner.statuses());
    EXPECT_EQ(undone, first);
    EXPECT_EQ(allocations(), copied);
    EXPECT_EQ(rows, (std::vector{Status::Basic, Status::Lower, Status::Basic, Status::Lower}));
    EXPECT_EQ(corner.rows[2], Status::Lower);
}
