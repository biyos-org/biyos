#include "cones/kinds.hpp"
#include "core/basis/status.hpp"
#include "core/bricks/registry.hpp"
#include "core/env/env.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/text/name.hpp"
#include "core/timing/timer.hpp"
#include "lines.hpp"
#include "model/model.hpp"
#include "presolve/duals.hpp"
#include "presolve/engine.hpp"
#include "presolve/matrix.hpp"
#include "presolve/reduce/reduce.hpp"
#include "presolve/reduction.hpp"
#include "presolve/statuses.hpp"
#include "sides.hpp"
#include "solver/bricks.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace
{

using biyos::ConeKind;
using biyos::Env;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::Family;
using biyos::identical;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Model;
using biyos::Offset;
using biyos::Option;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::basis::Status;
using biyos::presolve::Box;
using biyos::presolve::Engine;
using biyos::presolve::Matrix;
using biyos::presolve::Multipliers;
using biyos::presolve::Pass;
using biyos::presolve::Presolver;
using biyos::presolve::Queue;
using biyos::presolve::Reduction;
using biyos::presolve::Stage;
using biyos::presolve::Statuses;
using biyos::presolve::Step;
using biyos::presolve::Vertex;
using biyos::test::column;
using biyos::test::Line;
using biyos::test::model_of;
using biyos::test::Sides;
using biyos::test::sides_of;

Model fixed_row(Real right)
{
    const std::array columns{column(1.0, 1.0), column(2.0, 2.0)};
    const std::array lines{
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 1.0}, {.variable = 1, .coefficient = 1.0}},
             .lower = right,
             .upper = right}};
    return model_of(columns, lines);
}

Model crossed_rows()
{
    const std::array columns{column(1.0, 1.0), column(2.0, 2.0)};
    const std::array lines{
        Line{.constant = 0.0,
             .terms = {{.variable = 1, .coefficient = 1.0}},
             .lower = 2.0,
             .upper = 2.0},
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 1.0}},
             .lower = 1.0,
             .upper = 1.0},
    };
    return model_of(columns, lines);
}

Model chained_rows()
{
    const std::array columns{column(-10.0, 10.0), column(0.0, 20.0)};
    const std::array lines{
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 2.0}},
             .lower = 6.0,
             .upper = 6.0},
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 1.0}, {.variable = 1, .coefficient = 1.0}},
             .lower = -kInfinity,
             .upper = 10.0},
    };
    return model_of(columns, lines);
}

Model parallel_rows()
{
    const std::array columns{column(0.0, 10.0), column(0.0, 10.0)};
    const std::array lines{
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 1.0}, {.variable = 1, .coefficient = 1.0}},
             .lower = 1.0,
             .upper = 8.0},
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 2.0}, {.variable = 1, .coefficient = 2.0}},
             .lower = 4.0,
             .upper = 30.0},
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 1.0}, {.variable = 1, .coefficient = -1.0}},
             .lower = -kInfinity,
             .upper = 3.0},
    };
    return model_of(columns, lines);
}

Model hidden_rows()
{
    const std::array columns{column(0.0, 10.0), column(0.0, 10.0), column(-10.0, 10.0)};
    const std::array lines{
        Line{.constant = 0.0,
             .terms = {{.variable = 2, .coefficient = 2.0}},
             .lower = 6.0,
             .upper = 6.0},
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 1.0},
                       {.variable = 1, .coefficient = 1.0},
                       {.variable = 2, .coefficient = 1.0}},
             .lower = -kInfinity,
             .upper = 8.0},
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 2.0}, {.variable = 1, .coefficient = 2.0}},
             .lower = -kInfinity,
             .upper = 8.0},
    };
    return model_of(columns, lines);
}

Model free_rows()
{
    const std::array columns{column(0.0, 10.0), column(0.0, 10.0)};
    const std::array lines{
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 1.0}, {.variable = 1, .coefficient = 1.0}},
             .lower = 1.0,
             .upper = 8.0},
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 1.0}, {.variable = 1, .coefficient = -1.0}},
             .lower = -kInfinity,
             .upper = kInfinity},
    };
    return model_of(columns, lines);
}

Model coned()
{
    const std::array columns{column(0.0, 5.0), column(1.0, 1.0), column(1.0, 1.0)};
    const std::array lines{
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 1.0}, {.variable = 1, .coefficient = 1.0}},
             .lower = 0.0,
             .upper = 4.0}};
    Model model = model_of(columns, lines);
    model.add_functions(std::array{0.0},
                        std::array<Offset, 2>{0, 1},
                        {{.variable = 2, .coefficient = 1.0}});
    const std::array kinds{ConeKind::SecondOrder};
    const std::array<Offset, 2> starts{0, 2};
    const std::array<Index, 2> functions{0, 1};
    const std::array<Offset, 2> parameter_starts{0, 0};
    model.add_cones(kinds, starts, functions, parameter_starts, {});
    return model;
}

class Recorder : public Presolver
{
  public:
    explicit Recorder(std::vector<Index> &log) : log_(log) {}

  private:
    void do_reduce(const Queue &queue, Reduction &reduction, Queue &) override
    {
        for (const Index j : queue.columns)
        {
            reduction.steps.push_back({.column = j});
        }
    }

    void do_undo(const Matrix &,
                 const Step &step,
                 const Box &,
                 const Multipliers &) const noexcept override
    {
        log_.push_back(step.column);
    }

    void do_undo_basis(const Matrix &,
                       const Step &step,
                       const Box &,
                       const Vertex &) const noexcept override
    {
        log_.push_back(step.column);
    }

    void do_forward(const Matrix &, const Step &step, const Multipliers &) const noexcept override
    {
        log_.push_back(step.column);
    }

    void do_forward_basis(const Matrix &,
                          const Step &step,
                          const Statuses &) const noexcept override
    {
        log_.push_back(step.column);
    }

    std::vector<Index> &log_;
};

struct RecorderFactory
{
    std::vector<Index> &log;

    std::unique_ptr<Presolver> operator()(const Lookup &) const
    {
        return std::make_unique<Recorder>(log);
    }
};

const std::array kRecorded{
    Stage{.brick = "recorder", .option = Option::PresolveFixed, .pass = Pass::Closure},
};

const std::array kReversed{
    Stage{.brick = "empty", .option = Option::PresolveEmpty, .pass = Pass::Closure},
    Stage{.brick = "fixed", .option = Option::PresolveFixed, .pass = Pass::Closure},
};

const std::array kBothPasses{
    Stage{.brick = "fixed", .option = Option::PresolveFixed, .pass = Pass::Closure},
    Stage{.brick = "empty", .option = Option::PresolveEmpty, .pass = Pass::Closure},
    Stage{.brick = "empty", .option = Option::PresolveEmpty, .pass = Pass::Final},
};

const std::array kTwoFinals{
    Stage{.brick = "fixed", .option = Option::PresolveFixed, .pass = Pass::Closure},
    Stage{.brick = "empty", .option = Option::PresolveEmpty, .pass = Pass::Final},
    Stage{.brick = "empty", .option = Option::PresolveEmpty, .pass = Pass::Final},
};

const std::array kFinal{
    Stage{.brick = "empty", .option = Option::PresolveEmpty, .pass = Pass::Final},
    Stage{.brick = "fixed", .option = Option::PresolveFixed, .pass = Pass::Closure},
};

std::int64_t batches(const TimingTree &tree, std::string_view name)
{
    std::int64_t total = 0;
    for (const TimingTree::Node &node : tree.nodes())
    {
        if (node.name == name)
        {
            total += node.count;
        }
    }
    return total;
}

struct Message
{
    EventLevel level;
    std::string text;
    std::vector<std::string> fields;
};

class EngineTest : public testing::Test
{
  protected:
    EngineTest()
    {
        biyos::solver::add_bricks(env_.registry(), env_.pool());
        env_.events().add_hook(EventKind::Message, EventLevel::Debug, keep());
    }

    biyos::Hook keep()
    {
        return [this](const Event &event) { messages.push_back(message_of(event)); };
    }

    static Message message_of(const Event &event)
    {
        Message message{.level = event.level,
                        .text = event.module + ": " + event.text,
                        .fields = {}};
        for (const biyos::Field &field : event.fields)
        {
            message.fields.push_back(field.name + "=" + field.value);
        }
        return message;
    }

    Engine made() { return Engine(env_.registry(), Lookup(env_.options())); }

    Engine made(std::span<const Stage> stages)
    {
        return Engine(env_.registry(), Lookup(env_.options()), stages);
    }

    void switch_off(Option option) { env_.options().set_bool(option, false); }

    Reduction reduced(Engine &engine, const Model &model)
    {
        return engine.reduce(model, Timing{env_.stream(), tree_});
    }

    Env env_;
    TimingTree tree_;
    std::vector<Index> log_;
    std::vector<Message> messages;
};

}

TEST_F(EngineTest, EmptiedByFixing)
{
    Engine engine = made();
    const Reduction reduction = reduced(engine, fixed_row(3.0));
    EXPECT_FALSE(reduction.conflict.has_value());
    EXPECT_TRUE(reduction.matrix.column(0).booked);
    EXPECT_TRUE(reduction.matrix.column(1).booked);
    EXPECT_FALSE(reduction.matrix.row(0).kept);
    ASSERT_EQ(reduction.steps.size(), 3U);
    EXPECT_EQ(reduction.steps[0].slot, 1U);
    EXPECT_EQ(reduction.steps[1].slot, 1U);
    EXPECT_EQ(reduction.steps[2].slot, 2U);
    EXPECT_EQ(reduction.steps[2].row, 0);
}

TEST_F(EngineTest, Cones)
{
    Engine engine = made();
    const Reduction reduction = reduced(engine, coned());
    EXPECT_FALSE(reduction.conflict.has_value());
    EXPECT_TRUE(reduction.steps.empty());
    EXPECT_TRUE(reduction.matrix.column_entries(2).empty());
    EXPECT_FALSE(reduction.matrix.column(1).booked);
    EXPECT_FALSE(reduction.matrix.column(2).booked);
    EXPECT_TRUE(reduction.matrix.row(0).kept);
}

TEST_F(EngineTest, Timed)
{
    Engine engine = made();
    reduced(engine, fixed_row(3.0));
    EXPECT_GT(batches(tree_, "fixed"), 0);
    EXPECT_GT(batches(tree_, "empty"), 0);
}

TEST_F(EngineTest, OneBatchEach)
{
    Engine engine = made();
    reduced(engine, fixed_row(3.0));
    EXPECT_EQ(batches(tree_, "fixed"), 1);
    EXPECT_EQ(batches(tree_, "empty"), 1);
}

TEST_F(EngineTest, Conflict)
{
    Engine engine = made();
    const Reduction reduction = reduced(engine, fixed_row(4.0));
    ASSERT_TRUE(reduction.conflict.has_value());
    EXPECT_EQ(reduction.conflict->family, Family::Constraint);
    EXPECT_EQ(reduction.conflict->index, 0);
    EXPECT_TRUE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(messages.empty());
}

TEST_F(EngineTest, EmptyOff)
{
    switch_off(Option::PresolveEmpty);
    Engine engine = made();
    const Reduction reduction = reduced(engine, fixed_row(4.0));
    EXPECT_FALSE(reduction.conflict.has_value());
    EXPECT_TRUE(reduction.matrix.row(0).kept);
    EXPECT_EQ(reduction.steps.size(), 2U);
    EXPECT_EQ(batches(tree_, "empty"), 0);
}

TEST_F(EngineTest, FixedOff)
{
    switch_off(Option::PresolveFixed);
    Engine engine = made();
    const Reduction reduction = reduced(engine, fixed_row(3.0));
    EXPECT_TRUE(reduction.steps.empty());
    EXPECT_FALSE(reduction.matrix.column(0).booked);
    EXPECT_EQ(batches(tree_, "fixed"), 0);
}

TEST_F(EngineTest, PresolveOff)
{
    switch_off(Option::Presolve);
    Engine engine = made();
    const Reduction reduction = reduced(engine, fixed_row(4.0));
    EXPECT_TRUE(reduction.steps.empty());
    EXPECT_FALSE(reduction.conflict.has_value());
    EXPECT_TRUE(tree_.nodes().empty());
}

TEST_F(EngineTest, FinalPass)
{
    Engine engine = made(kFinal);
    const Reduction reduction = reduced(engine, fixed_row(3.0));
    EXPECT_FALSE(reduction.matrix.row(0).kept);
    ASSERT_EQ(reduction.steps.size(), 3U);
    EXPECT_EQ(reduction.steps[0].slot, 1U);
    EXPECT_EQ(reduction.steps[1].slot, 1U);
    EXPECT_EQ(reduction.steps[2].slot, 0U);
}

TEST_F(EngineTest, FinalConflict)
{
    Engine engine = made(kFinal);
    const Reduction reduction = reduced(engine, fixed_row(4.0));
    ASSERT_TRUE(reduction.conflict.has_value());
    EXPECT_EQ(reduction.conflict->index, 0);
}

TEST_F(EngineTest, Requeued)
{
    Engine engine = made(kReversed);
    const Reduction reduction = reduced(engine, crossed_rows());
    EXPECT_FALSE(reduction.conflict.has_value());
    ASSERT_EQ(reduction.steps.size(), 4U);
    EXPECT_EQ(reduction.steps[2].slot, 0U);
    EXPECT_EQ(reduction.steps[2].row, 0);
    EXPECT_EQ(reduction.steps[3].slot, 0U);
    EXPECT_EQ(reduction.steps[3].row, 1);
}

TEST_F(EngineTest, ClosureStops)
{
    Engine engine = made(kBothPasses);
    const Reduction reduction = reduced(engine, fixed_row(4.0));
    ASSERT_TRUE(reduction.conflict.has_value());
    EXPECT_EQ(batches(tree_, "fixed"), 1);
    EXPECT_EQ(batches(tree_, "empty"), 1);
}

TEST_F(EngineTest, FinalStops)
{
    Engine engine = made(kTwoFinals);
    const Reduction reduction = reduced(engine, fixed_row(4.0));
    ASSERT_TRUE(reduction.conflict.has_value());
    EXPECT_EQ(batches(tree_, "empty"), 1);
}

TEST_F(EngineTest, StepOrder)
{
    env_.registry().add<Presolver>("recorder", {}, RecorderFactory{log_});
    Engine engine = made(kRecorded);
    const Reduction reduction = reduced(engine, fixed_row(3.0));
    std::array<Real, 1> lambda{0.0};
    std::array<Real, 2> z{0.0, 0.0};
    engine.undo(reduction,
                sides_of(reduction.matrix).box(),
                Multipliers{.rows = lambda, .bounds = z});
    engine.forward(reduction, Multipliers{.rows = lambda, .bounds = z});
    EXPECT_EQ(log_, (std::vector<Index>{1, 0, 0, 1}));
}

TEST_F(EngineTest, BasisOrder)
{
    env_.registry().add<Presolver>("recorder", {}, RecorderFactory{log_});
    Engine engine = made(kRecorded);
    const Reduction reduction = reduced(engine, fixed_row(3.0));
    std::array<Real, 1> lambda{0.0};
    std::array<Real, 2> z{0.0, 0.0};
    std::array rows{Status::Basic};
    std::array columns{Status::Lower, Status::Lower};
    const Statuses statuses{.rows = rows, .columns = columns};
    engine.undo(reduction,
                sides_of(reduction.matrix).box(),
                Vertex{.multipliers = {.rows = lambda, .bounds = z}, .statuses = statuses});
    engine.forward(reduction, statuses);
    EXPECT_EQ(log_, (std::vector<Index>{1, 0, 0, 1}));
}

TEST_F(EngineTest, Postsolve)
{
    Engine engine = made();
    const Reduction reduction = reduced(engine, fixed_row(3.0));
    std::array<Real, 1> lambda{2.0};
    std::array<Real, 2> z{0.5, -0.5};
    engine.undo(reduction,
                sides_of(reduction.matrix).box(),
                Multipliers{.rows = lambda, .bounds = z});
    EXPECT_TRUE(identical(lambda[0], 0.0));
    EXPECT_TRUE(identical(z[0], 2.5));
    EXPECT_TRUE(identical(z[1], 1.5));
    lambda[0] = -1.0;
    engine.forward(reduction, Multipliers{.rows = lambda, .bounds = z});
    EXPECT_TRUE(identical(lambda[0], 0.0));
    EXPECT_TRUE(identical(z[0], 1.5));
    EXPECT_TRUE(identical(z[1], 0.5));
}

TEST_F(EngineTest, PostsolveOff)
{
    switch_off(Option::Presolve);
    Engine engine = made();
    const Reduction reduction = reduced(engine, fixed_row(3.0));
    std::array<Real, 1> lambda{2.0};
    std::array<Real, 2> z{0.5, -0.5};
    engine.forward(reduction, Multipliers{.rows = lambda, .bounds = z});
    engine.undo(reduction,
                sides_of(reduction.matrix).box(),
                Multipliers{.rows = lambda, .bounds = z});
    EXPECT_TRUE(identical(lambda[0], 2.0));
    EXPECT_TRUE(identical(z[0], 0.5));
    EXPECT_TRUE(identical(z[1], -0.5));
}

TEST_F(EngineTest, Summary)
{
    Engine engine = made();
    reduced(engine, fixed_row(3.0));
    ASSERT_EQ(messages.size(), 1U);
    EXPECT_EQ(messages[0].level, EventLevel::Info);
    EXPECT_EQ(messages[0].text,
              "presolve: free: removed 0, tightened 0, pinned 0, booked 0, batches 2; "
              "fixed: removed 0, tightened 0, pinned 0, booked 2, batches 1; "
              "empty: removed 1, tightened 0, pinned 0, booked 0, batches 1; "
              "singleton: removed 0, tightened 0, pinned 0, booked 0, batches 1; "
              "duplicate: removed 0, tightened 0, pinned 0, booked 0, batches 1");
    EXPECT_EQ(messages[0].fields,
              (std::vector<std::string>{
                  "free.removed=0",        "free.tightened=0",      "free.pinned=0",
                  "free.booked=0",         "free.batches=2",        "fixed.removed=0",
                  "fixed.tightened=0",     "fixed.pinned=0",        "fixed.booked=2",
                  "fixed.batches=1",       "empty.removed=1",       "empty.tightened=0",
                  "empty.pinned=0",        "empty.booked=0",        "empty.batches=1",
                  "singleton.removed=0",   "singleton.tightened=0", "singleton.pinned=0",
                  "singleton.booked=0",    "singleton.batches=1",   "duplicate.removed=0",
                  "duplicate.tightened=0", "duplicate.pinned=0",    "duplicate.booked=0",
                  "duplicate.batches=1"}));
}

TEST_F(EngineTest, SummaryPasses)
{
    Engine engine = made(kBothPasses);
    reduced(engine, fixed_row(3.0));
    ASSERT_EQ(messages.size(), 1U);
    EXPECT_EQ(messages[0].text,
              "presolve: fixed: removed 0, tightened 0, pinned 0, booked 2, batches 1; "
              "empty: removed 1, tightened 0, pinned 0, booked 0, batches 1; "
              "empty: removed 0, tightened 0, pinned 0, booked 0, batches 1");
}

TEST_F(EngineTest, SummaryRepeated)
{
    Engine engine = made();
    reduced(engine, fixed_row(3.0));
    reduced(engine, fixed_row(3.0));
    ASSERT_EQ(messages.size(), 2U);
    EXPECT_EQ(messages[1].fields, messages[0].fields);
}

TEST_F(EngineTest, SilentOff)
{
    switch_off(Option::Presolve);
    Engine engine = made();
    reduced(engine, fixed_row(3.0));
    EXPECT_TRUE(messages.empty());
}

TEST_F(EngineTest, Singletons)
{
    Engine engine = made();
    const Reduction reduction = reduced(engine, chained_rows());
    EXPECT_FALSE(reduction.conflict.has_value());
    EXPECT_FALSE(reduction.matrix.row(0).kept);
    EXPECT_FALSE(reduction.matrix.row(1).kept);
    EXPECT_TRUE(reduction.matrix.column(0).booked);
    EXPECT_TRUE(identical(reduction.matrix.column(0).bounds.lower, 3.0));
    EXPECT_TRUE(identical(reduction.matrix.column(1).bounds.upper, 7.0));
    EXPECT_EQ(reduction.matrix.column(1).origins.upper.row, 1);
    ASSERT_EQ(reduction.steps.size(), 3U);
    EXPECT_EQ(reduction.steps[0].slot, 3U);
    EXPECT_EQ(reduction.steps[1].slot, 1U);
    EXPECT_EQ(reduction.steps[2].slot, 3U);
    EXPECT_EQ(reduction.steps[2].row, 1);
}

TEST_F(EngineTest, Chain)
{
    Engine engine = made();
    const Reduction reduction = reduced(engine, chained_rows());
    Sides node = sides_of(reduction.matrix);
    std::array<Real, 2> lambda{0.0, 0.0};
    std::array<Real, 2> z{0.0, -2.0};
    engine.undo(reduction, node.box(), Multipliers{.rows = lambda, .bounds = z});
    EXPECT_TRUE(identical(lambda[1], -2.0));
    EXPECT_TRUE(identical(z[1], 0.0));
    node.upper[1] = 5.0;
    lambda = {0.0, 0.0};
    z = {0.0, -2.0};
    engine.undo(reduction, node.box(), Multipliers{.rows = lambda, .bounds = z});
    EXPECT_TRUE(identical(lambda[1], 0.0));
    EXPECT_TRUE(identical(z[1], -2.0));
}

TEST_F(EngineTest, SingletonOff)
{
    switch_off(Option::PresolveSingle);
    Engine engine = made();
    const Reduction reduction = reduced(engine, chained_rows());
    EXPECT_TRUE(reduction.steps.empty());
    EXPECT_TRUE(reduction.matrix.row(0).kept);
    EXPECT_EQ(batches(tree_, "singleton"), 0);
}

TEST_F(EngineTest, Duplicates)
{
    Engine engine = made();
    const Reduction reduction = reduced(engine, parallel_rows());
    EXPECT_FALSE(reduction.conflict.has_value());
    EXPECT_FALSE(reduction.matrix.row(0).kept);
    EXPECT_TRUE(reduction.matrix.row(1).kept);
    EXPECT_TRUE(reduction.matrix.row(2).kept);
    EXPECT_TRUE(identical(reduction.matrix.row(1).bounds.lower, 4.0));
    EXPECT_TRUE(identical(reduction.matrix.row(1).bounds.upper, 16.0));
    EXPECT_EQ(reduction.matrix.row(1).origins.upper.row, 0);
    ASSERT_EQ(reduction.steps.size(), 1U);
    EXPECT_EQ(reduction.steps[0].slot, 4U);
    EXPECT_EQ(reduction.steps[0].row, 0);
    EXPECT_EQ(reduction.steps[0].into, 1);
}

TEST_F(EngineTest, DuplicatesLast)
{
    Engine engine = made();
    const Reduction reduction = reduced(engine, hidden_rows());
    EXPECT_FALSE(reduction.conflict.has_value());
    EXPECT_TRUE(reduction.matrix.column(2).booked);
    EXPECT_FALSE(reduction.matrix.row(1).kept);
    EXPECT_TRUE(reduction.matrix.row(2).kept);
    ASSERT_FALSE(reduction.steps.empty());
    EXPECT_EQ(reduction.steps.back().slot, 4U);
    EXPECT_EQ(reduction.steps.back().row, 1);
    EXPECT_EQ(reduction.steps.back().into, 2);
    EXPECT_EQ(batches(tree_, "duplicate"), 1);
}

TEST_F(EngineTest, DuplicateOff)
{
    switch_off(Option::PresolveDuplicate);
    Engine engine = made();
    const Reduction reduction = reduced(engine, parallel_rows());
    EXPECT_TRUE(reduction.steps.empty());
    EXPECT_TRUE(reduction.matrix.row(1).kept);
    EXPECT_EQ(batches(tree_, "duplicate"), 0);
}

TEST_F(EngineTest, FreeRows)
{
    Engine engine = made();
    const Reduction reduction = reduced(engine, free_rows());
    EXPECT_FALSE(reduction.conflict.has_value());
    EXPECT_TRUE(reduction.matrix.row(0).kept);
    EXPECT_FALSE(reduction.matrix.row(1).kept);
    ASSERT_EQ(reduction.steps.size(), 1U);
    EXPECT_EQ(reduction.steps[0].slot, 0U);
    EXPECT_EQ(reduction.steps[0].row, 1);
    EXPECT_EQ(batches(tree_, "free"), 1);
}

TEST_F(EngineTest, FreeOff)
{
    switch_off(Option::PresolveFree);
    Engine engine = made();
    const Reduction reduction = reduced(engine, free_rows());
    EXPECT_TRUE(reduction.steps.empty());
    EXPECT_TRUE(reduction.matrix.row(1).kept);
    EXPECT_EQ(batches(tree_, "free"), 0);
}
