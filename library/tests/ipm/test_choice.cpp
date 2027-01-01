#include "core/env/env.hpp"
#include "core/events/event.hpp"
#include "core/events/events.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/text/text.hpp"
#include "core/timing/timer.hpp"
#include "environment.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/bricks.hpp"
#include "ipm/choice.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/problem.hpp"
#include "linalg/order/order.hpp"
#include "linalg/sparse/pattern.hpp"
#include "pair.hpp"
#include "quadratic.hpp"
#include "sparse.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <numeric>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::Field;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Offset;
using biyos::Option;
using biyos::Real;
using biyos::text_of;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_size;
using biyos::ipm::Blocks;
using biyos::ipm::Choice;
using biyos::ipm::choice_of;
using biyos::ipm::Form;
using biyos::ipm::Problem;
using biyos::ipm::Roles;
using biyos::ipm::roles_of;
using biyos::linalg::Ordering;
using biyos::linalg::Pattern;
using biyos::test::Bound;
using biyos::test::Column;
using biyos::test::Function;
using biyos::test::identity;
using biyos::test::linalg_env;
using biyos::test::Pair;
using biyos::test::Quadratic;
using biyos::test::Row;
using biyos::test::Sparse;
using biyos::test::Structure;

using Signs = std::vector<std::int8_t>;

constexpr Index kTall = 200;
constexpr Index kWidth = 100;
constexpr Index kStride = 50;

Column unit_column(Index row)
{
    return {.cost = 1.0,
            .bound = {.lower = 0.0, .upper = kInfinity},
            .rows = {row},
            .values = {1.0}};
}

Column wide_column(Index first, Index width = kWidth)
{
    std::vector<Index> rows(to_size(width));
    std::iota(rows.begin(), rows.end(), first);
    return {.cost = 0.0,
            .bound = {.lower = 0.0, .upper = 4.0},
            .rows = std::move(rows),
            .values = std::vector<Real>(to_size(width), 0.5)};
}

std::vector<Column> unit_columns()
{
    std::vector<Column> columns;
    for (Index i = 0; i < kTall; ++i)
    {
        columns.push_back(unit_column(i));
    }
    return columns;
}

std::vector<Bound> equal_rows(Index height = kTall)
{
    return std::vector<Bound>(to_size(height), Bound{.lower = 1.0, .upper = 1.0});
}

std::unique_ptr<Problem> alone(Index width)
{
    return std::make_unique<Sparse>(std::vector<Column>{wide_column(0, width)}, equal_rows(width));
}

std::unique_ptr<Problem> overlapped()
{
    std::vector<Column> columns = unit_columns();
    for (Index first = 0; first + kWidth <= kTall; first += kStride)
    {
        columns.push_back(wide_column(first));
    }
    return std::make_unique<Sparse>(columns, equal_rows());
}

std::unique_ptr<Problem> unbounded()
{
    std::vector<Column> columns = unit_columns();
    columns.front().bound = {.lower = -kInfinity, .upper = kInfinity};
    return std::make_unique<Sparse>(columns, equal_rows());
}

std::unique_ptr<Problem> unconstrained()
{
    std::vector<Bound> rows = equal_rows();
    rows.front() = {.lower = -kInfinity, .upper = kInfinity};
    return std::make_unique<Sparse>(unit_columns(), rows);
}

std::unique_ptr<Problem> ranged()
{
    const std::vector<Bound> rows(to_size(kTall), Bound{.lower = 1.0, .upper = 2.0});
    return std::make_unique<Sparse>(unit_columns(), rows);
}

std::unique_ptr<Problem> squared(const std::vector<Real> &quadratic, Structure structure)
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = 4.0}, {.lower = -1.0, .upper = 3.0}};
    const std::vector<Row> rows{{.function = {.linear = {1.0, 1.0}, .quadratic = {}},
                                 .bound = {.lower = 1.0, .upper = 1.0}}};
    const Function objective{.linear = {1.0, -2.0}, .quadratic = quadratic};
    return std::make_unique<Quadratic>(objective, variables, rows, structure);
}

std::string value_of(const std::vector<Field> &fields, std::string_view name)
{
    for (const Field &field : fields)
    {
        if (field.name == name)
        {
            return field.value;
        }
    }
    return {};
}

class Hinted final : public Ordering
{
  public:
    explicit Hinted(std::vector<Signs> &seen) : seen_(seen) {}

    Capabilities capabilities() const noexcept override
    {
        return {.adjacent = false, .locked = false};
    }
    void prepare(Index, Offset) override {}

  private:
    void fill(const Pattern &, const Hints &hints, std::span<Index> order) override
    {
        seen_.emplace_back(hints.signs.begin(), hints.signs.end());
        std::iota(order.begin(), order.end(), Index{0});
        const auto negative = [&hints](Index i) { return hints.signs[to_size(i)] < 0; };
        std::ranges::stable_partition(order, negative);
    }

    std::vector<Signs> &seen_;
};

Signs signs_of(Index positive, Index negative)
{
    Signs signs(to_size(positive), 1);
    signs.resize(to_size(positive + negative), -1);
    return signs;
}

struct Hinting
{
    std::vector<Signs> *seen;

    std::unique_ptr<Ordering> operator()(const Lookup &) const
    {
        return std::make_unique<Hinted>(*seen);
    }
};

class ChoiceTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        biyos::ipm::add_bricks(env->registry());
        env->options().set_string(Option::IpmKkt, "auto");
        const auto hook = [this](const Event &event) { record(event); };
        env->events().add_hook(EventKind::Message, EventLevel::Debug, hook);
    }

    std::string chosen(std::unique_ptr<Problem> problem)
    {
        const Form form = Form::build(*problem, lookup, timing);
        const Roles roles = roles_of(env->registry(), lookup, form, timing);
        const std::string name = roles.kkt->definite() ? "normal" : "augmented";
        EXPECT_EQ(choices, std::vector<std::string>{name});
        return name;
    }

    void ask_hinted()
    {
        env->registry().add_user<Ordering>("hinted", Hinting{&seen});
        env->options().set_string(Option::LinalgOrder, "hinted");
    }

    void record(const Event &event)
    {
        if (event.module == "ipm" && !value_of(event.fields, "kkt").empty())
        {
            choices.push_back(value_of(event.fields, "kkt"));
            fields = event.fields;
        }
    }

    std::string value(std::string_view name) const { return value_of(fields, name); }

    std::unique_ptr<Env> env = linalg_env();
    Lookup lookup{env->options()};
    TimingTree tree;
    Timing timing{env->stream(), tree};
    std::vector<std::string> choices;
    std::vector<Field> fields;
    std::vector<Signs> seen;
};

}

TEST_F(ChoiceTest, Nonlinear)
{
    EXPECT_EQ(chosen(squared({2.0, 1.0, 1.0, 3.0}, Structure::Dense)), "augmented");
    EXPECT_EQ(value("rule"), "nonlinear");
    EXPECT_TRUE(value("normal").empty());
    EXPECT_TRUE(value("augmented").empty());
}

TEST_F(ChoiceTest, Coupled)
{
    const std::unique_ptr<Problem> problem = identity(kTall);
    const Form form = Form::build(*problem, lookup, timing);
    Blocks blocks(form);
    blocks.add(std::make_unique<Pair>(std::vector<Index>{0, 1}, std::vector<Real>{1.0, 1.0}));
    const Choice choice = choice_of(env->registry(), lookup, form, blocks, timing);
    EXPECT_EQ(choice.kkt, "augmented");
    EXPECT_EQ(choice.rule, "coupled");
}

TEST_F(ChoiceTest, Convex)
{
    EXPECT_EQ(chosen(squared({2.0, 0.0, 0.0, 3.0}, Structure::Diagonal)), "augmented");
    EXPECT_EQ(value("rule"), "nonlinear");
}

TEST_F(ChoiceTest, Unbounded)
{
    EXPECT_EQ(chosen(unbounded()), "normal");
    EXPECT_EQ(value("rule"), "work");
}

TEST_F(ChoiceTest, Unconstrained)
{
    EXPECT_EQ(chosen(unconstrained()), "normal");
    EXPECT_EQ(value("rule"), "work");
}

TEST_F(ChoiceTest, Sparse)
{
    EXPECT_EQ(chosen(identity(kTall)), "normal");
    EXPECT_EQ(value("rule"), "work");
    EXPECT_EQ(value("normal"), text_of(50.0 * kTall));
    EXPECT_EQ(value("augmented"), text_of(51.0 * kTall));
}

TEST_F(ChoiceTest, Ranged)
{
    EXPECT_EQ(chosen(ranged()), "normal");
    EXPECT_EQ(value("normal"), text_of(82.0 * kTall));
    EXPECT_EQ(value("augmented"), text_of(107.0 * kTall));
}

TEST_F(ChoiceTest, Filled)
{
    EXPECT_EQ(chosen(overlapped()), "augmented");
    EXPECT_EQ(value("rule"), "work");
}

TEST_F(ChoiceTest, Tied)
{
    EXPECT_EQ(chosen(alone(0)), "normal");
    EXPECT_EQ(value("normal"), "16");
    EXPECT_EQ(value("augmented"), "16");
}

TEST_F(ChoiceTest, Hinted)
{
    ask_hinted();
    EXPECT_EQ(chosen(identity(kTall)), "normal");
    EXPECT_EQ(seen, (std::vector<Signs>{signs_of(kTall, kTall), signs_of(kTall, 0)}));
}

TEST_F(ChoiceTest, Dear)
{
    ask_hinted();
    EXPECT_EQ(chosen(alone(40)), "augmented");
    EXPECT_EQ(value("normal"), "2296");
    EXPECT_EQ(value("augmented"), "2116");
    EXPECT_EQ(seen, std::vector<Signs>{signs_of(1, 40)});
}

TEST_F(ChoiceTest, Dense)
{
    ask_hinted();
    EXPECT_EQ(chosen(alone(18)), "augmented");
    EXPECT_EQ(value("normal"), "4988.5");
    EXPECT_EQ(value("augmented"), "876");
    EXPECT_EQ(seen, std::vector<Signs>{signs_of(1, 18)});
}

TEST_F(ChoiceTest, Given)
{
    env->options().set_string(Option::IpmKkt, "normal");
    const std::unique_ptr<Problem> problem = identity(kTall);
    const Form form = Form::build(*problem, lookup, timing);
    EXPECT_TRUE(roles_of(env->registry(), lookup, form, timing).kkt->definite());
    EXPECT_TRUE(choices.empty());
}
