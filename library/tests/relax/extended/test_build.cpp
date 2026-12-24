#include "boxes.hpp"
#include "builders.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/limits.hpp"
#include "exact.hpp"
#include "fixture.hpp"
#include "forms.hpp"
#include "model/compare/fields.hpp"
#include "model/model.hpp"
#include "random.hpp"
#include "relax/extended/build.hpp"
#include "relax/extended/layout.hpp"
#include "samples.hpp"
#include "values.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <limits>
#include <span>
#include <utility>
#include <vector>

namespace
{

using biyos::bounded;
using biyos::Constraint;
using biyos::differ;
using biyos::Family;
using biyos::Index;
using biyos::kInfinity;
using biyos::LinearTerm;
using biyos::Model;
using biyos::Objective;
using biyos::ObjectiveSense;
using biyos::QuadraticTerm;
using biyos::Real;
using biyos::to_index;
using biyos::to_size;
using biyos::Tolerance;
using biyos::Variable;
using biyos::VariableKind;
using biyos::widest;
using biyos::relax::Block;
using biyos::relax::block_of;
using biyos::relax::kNoRow;
using biyos::relax::Layout;
using biyos::relax::layout_of;
using biyos::relax::Line;
using biyos::relax::model_of;
using biyos::relax::Product;
using biyos::relax::Slots;
using biyos::test::add_expression;
using biyos::test::add_function;
using biyos::test::add_objective;
using biyos::test::add_row;
using biyos::test::draw_box;
using biyos::test::draw_from;
using biyos::test::draw_model;
using biyos::test::Engine;
using biyos::test::Exact;
using biyos::test::kCross;
using biyos::test::kSquare;
using biyos::test::lifted;
using biyos::test::plane;
using biyos::test::Point;
using biyos::test::shifted;
using biyos::test::SolverFixture;
using biyos::test::square;
using biyos::test::Terms;
using biyos::test::terms_of;
using biyos::test::value_of;

constexpr unsigned kSeed = 711;
constexpr int kModels = 400;
constexpr int kPoints = 8;

constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr Tolerance kDefault{.absolute = kNan, .relative = kNan};

struct Relaxed
{
    Layout layout;
    Model model;
};

bool same(const Exact &a, const Exact &b)
{
    Exact gap = a;
    gap += Exact(-1.0) * b;
    return gap.sign() == 0;
}

std::vector<Real> draw_point(Index size, Engine &engine)
{
    std::vector<Real> x;
    for (Index j = 0; j < size; ++j)
    {
        x.push_back(draw_from(draw_box(engine), engine));
    }
    return x;
}

Real side_of(bool held, Real side, Real free)
{
    return held ? side : free;
}

class BuildTest : public SolverFixture
{
  protected:
    Relaxed relaxed(const Model &user)
    {
        Layout layout = layout_of(user, solver(), timing());
        Model model = model_of(user, layout);
        return {.layout = std::move(layout), .model = std::move(model)};
    }
};

void expect_same(const Model &user, const Relaxed &relaxed, const std::vector<Real> &x)
{
    const auto &[layout, model] = relaxed;
    const Point given(x.begin(), x.end());
    const Point point = lifted(layout.columns, x);
    for (std::size_t k = 0; k < layout.rows.size(); ++k)
    {
        const Index row = model.constraint(to_index(k)).function;
        const Index own = user.constraint(layout.rows[k].source).function;
        EXPECT_TRUE(same(value_of(model, row, point), value_of(user, own, given)));
    }
    for (Index k = 0; k < user.n_objectives(); ++k)
    {
        const Index row = model.objective(k).function;
        const Index own = user.objective(k).function;
        EXPECT_TRUE(same(value_of(model, row, point), value_of(user, own, given)));
    }
}

void expect_sides(const Model &user, const Relaxed &relaxed)
{
    const auto &[layout, model] = relaxed;
    for (std::size_t k = 0; k < layout.rows.size(); ++k)
    {
        const Line &line = layout.rows[k];
        const Constraint &row = model.constraint(to_index(k));
        const Constraint &own = user.constraint(line.source);
        EXPECT_EQ(row.lower, side_of(line.sides.lower, own.lower, -kInfinity));
        EXPECT_EQ(row.upper, side_of(line.sides.upper, own.upper, kInfinity));
        const Tolerance tolerance = model.tolerance_of(Family::Constraint, to_index(k));
        EXPECT_EQ(differ(tolerance, user.tolerance_of(Family::Constraint, line.source)), "");
    }
    for (Index i = 0; i < user.n_constraints(); ++i)
    {
        const auto [lower, upper] = layout.held[to_size(i)];
        EXPECT_EQ(lower != kNoRow, bounded(user.constraint(i).lower));
        EXPECT_EQ(upper != kNoRow, bounded(user.constraint(i).upper));
        EXPECT_TRUE(lower == kNoRow || layout.rows[to_size(lower)].sides.lower);
        EXPECT_TRUE(upper == kNoRow || layout.rows[to_size(upper)].sides.upper);
    }
}

void expect_columns(const Model &user, const Relaxed &relaxed)
{
    const Model &model = relaxed.model;
    EXPECT_EQ(model.n_variables(), relaxed.layout.columns.size());
    for (Index j = 0; j < model.n_variables(); ++j)
    {
        const bool own = j < user.n_variables();
        Variable expected = own ? user.variable(j) : widest(VariableKind::Continuous);
        expected.kind = VariableKind::Continuous;
        const Tolerance band = own ? user.tolerance_of(Family::Variable, j) : kDefault;
        EXPECT_EQ(differ(model.variable(j), expected), "");
        EXPECT_EQ(differ(model.tolerance_of(Family::Variable, j), band), "");
    }
}

void expect_slots(std::span<const LinearTerm> terms, const Product &product, const Slots &slots)
{
    ASSERT_EQ(terms.size(), to_size(slots.result) + 1);
    EXPECT_EQ(terms[to_size(slots.factors[0])].variable, product.row);
    EXPECT_EQ(terms[to_size(slots.factors[1])].variable, product.column);
    EXPECT_EQ(terms[to_size(slots.result)].variable, product.result);
}

}

TEST_F(BuildTest, SameFunctions)
{
    Engine engine(kSeed);
    for (int k = 0; k < kModels; ++k)
    {
        const Model user = draw_model(engine);
        const Relaxed result = relaxed(user);
        for (int draw = 0; draw < kPoints; ++draw)
        {
            expect_same(user, result, draw_point(user.n_variables(), engine));
        }
    }
}

TEST_F(BuildTest, SameRecords)
{
    Engine engine(kSeed);
    for (int k = 0; k < kModels; ++k)
    {
        const Model user = draw_model(engine);
        const Relaxed result = relaxed(user);
        expect_sides(user, result);
        expect_columns(user, result);
    }
}

TEST_F(BuildTest, FormRow)
{
    Model user = plane();
    add_row(user, add_expression(user, square(user, shifted(user, 0)), {}), -kInfinity, 3.0);
    const Model model = relaxed(user).model;
    EXPECT_EQ(model.constant(1), 1.0);
    EXPECT_EQ(terms_of(model.linear_terms(1, 2)), (Terms{{0, 1.0}, {2, -1.0}}));
    EXPECT_EQ(model.constraint(1).function, 1);
    EXPECT_EQ(model.constraint(1).lower, 0.0);
    EXPECT_EQ(model.constraint(1).upper, 0.0);
}

TEST_F(BuildTest, SquareRows)
{
    Model user = plane();
    add_row(user, add_function(user, {}, kSquare), 0.5, 0.5);
    const auto [layout, model] = relaxed(user);
    ASSERT_EQ(model.n_constraints(), 3);
    const Block block = block_of(layout.products.front());
    const QuadraticTerm kept = model.quadratic_terms(block.curve, block.curve + 1).front();
    EXPECT_EQ(kept.row, 0);
    EXPECT_EQ(kept.column, 0);
    EXPECT_EQ(kept.coefficient, 1.0);
    EXPECT_EQ(terms_of(model.linear_terms(block.curve, block.curve + 1)), (Terms{{2, -1.0}}));
    EXPECT_EQ(model.constraint(block.curve).lower, -kInfinity);
    EXPECT_EQ(model.constraint(block.curve).upper, 0.0);
    EXPECT_EQ(terms_of(model.linear_terms(block.secant, block.secant + 1)),
              (Terms{{0, 0.0}, {2, 1.0}}));
}

TEST_F(BuildTest, ProductRows)
{
    Model user = plane();
    add_row(user, add_function(user, {}, kCross), 0.5, 0.5);
    const Model model = relaxed(user).model;
    ASSERT_EQ(model.n_constraints(), 5);
    for (Index row = 1; row < 5; ++row)
    {
        EXPECT_EQ(model.constraint(row).function, row);
        EXPECT_FALSE(bounded(model.constraint(row).lower));
        EXPECT_FALSE(bounded(model.constraint(row).upper));
        EXPECT_EQ(terms_of(model.linear_terms(row, row + 1)),
                  (Terms{{0, 0.0}, {1, 0.0}, {2, 1.0}}));
    }
}

TEST_F(BuildTest, TermSlots)
{
    Model user = plane();
    add_row(user, add_function(user, {}, kSquare), 0.5, 0.5);
    add_row(user, add_function(user, {}, kCross), 0.5, 0.5);
    const Relaxed result = relaxed(user);
    ASSERT_EQ(result.layout.products.size(), 2);
    for (const Product &product : result.layout.products)
    {
        const Block block = block_of(product);
        for (Index row = product.first; row < block.end; ++row)
        {
            if (row != block.curve)
            {
                expect_slots(result.model.linear_terms(row, row + 1), product, block.slots);
            }
        }
    }
}

TEST_F(BuildTest, Objective)
{
    Model user = plane();
    const Index function = add_function(user, {}, kCross);
    const Objective own{.function = function,
                        .sense = ObjectiveSense::Maximize,
                        .priority = 3,
                        .weight = 0.25,
                        .absolute = 0.5,
                        .relative = 0.125};
    user.add_objectives(std::array{own});
    const Model model = relaxed(user).model;
    Objective expected = own;
    expected.function = 2;
    EXPECT_EQ(differ(model.objective(0), expected), "");
}

TEST_F(BuildTest, NoProduct)
{
    Model user = plane();
    add_row(user, add_function(user, {{.variable = 1, .coefficient = 2.0}}, {}), -1.0, 3.0);
    add_objective(user, 0, ObjectiveSense::Maximize);
    const Model model = relaxed(user).model;
    EXPECT_EQ(model.n_variables(), 2);
    EXPECT_EQ(model.n_constraints(), 1);
    EXPECT_EQ(model.n_objectives(), 1);
    EXPECT_EQ(relaxed(Model()).model.n_variables(), 0);
}
