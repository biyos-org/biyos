#include "builders.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "fixture.hpp"
#include "forms.hpp"
#include "model/model.hpp"
#include "relax/extended/layout.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <numeric>
#include <tuple>
#include <vector>

namespace
{

using biyos::Index;
using biyos::kInfinity;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Offset;
using biyos::Real;
using biyos::to_size;
using biyos::relax::Block;
using biyos::relax::block_of;
using biyos::relax::is_square;
using biyos::relax::kNoRow;
using biyos::relax::Layout;
using biyos::relax::layout_of;
using biyos::relax::Line;
using biyos::relax::Product;
using biyos::relax::rows_of;
using biyos::test::add_expression;
using biyos::test::add_function;
using biyos::test::add_objective;
using biyos::test::add_row;
using biyos::test::kCross;
using biyos::test::kSquare;
using biyos::test::leaf;
using biyos::test::plane;
using biyos::test::product;
using biyos::test::Quadratic;
using biyos::test::shifted;
using biyos::test::SolverFixture;
using biyos::test::square;
using biyos::test::sum;
using biyos::test::Terms;
using biyos::test::terms_of;

using Use = std::tuple<Index, Index, bool, bool>;

const Quadratic kBowl{{.row = 0, .column = 0, .coefficient = 1.0},
                      {.row = 1, .column = 1, .coefficient = 2.0}};

Use use_of(const Product &product)
{
    return {product.row, product.column, product.sides.lower, product.sides.upper};
}

std::vector<Use> uses_of(const Layout &layout)
{
    std::vector<Use> uses;
    for (const Product &product : layout.products)
    {
        uses.push_back(use_of(product));
    }
    return uses;
}

std::vector<Index> rows_in(const Block &block)
{
    std::vector<Index> rows{block.curve,
                            block.secant,
                            block.below[0],
                            block.below[1],
                            block.above[0],
                            block.above[1]};
    std::erase(rows, kNoRow);
    std::ranges::sort(rows);
    return rows;
}

void expect_block(const Product &product)
{
    const auto &[lower, upper] = product.sides;
    const Block block = block_of(product);
    std::vector<Index> rows(to_size(rows_of(product)));
    std::iota(rows.begin(), rows.end(), product.first);
    EXPECT_EQ(rows_in(block), rows);
    EXPECT_EQ(block.end, product.first + rows_of(product));
    EXPECT_EQ(block.curve != kNoRow, is_square(product) && lower);
    EXPECT_EQ(block.secant != kNoRow, is_square(product) && upper);
    EXPECT_EQ(block.below[0] != kNoRow, !is_square(product) && lower);
    EXPECT_EQ(block.below[1] != kNoRow, !is_square(product) && lower);
    EXPECT_EQ(block.above[0] != kNoRow, !is_square(product) && upper);
    EXPECT_EQ(block.above[1] != kNoRow, !is_square(product) && upper);
}

class LayoutTest : public SolverFixture
{
  protected:
    Layout layout(const Model &model) { return layout_of(model, solver(), timing()); }
};

}

TEST_F(LayoutTest, SharedColumn)
{
    Model model = plane();
    add_row(model, add_function(model, {{.variable = 1, .coefficient = 3.0}}, kCross), 0.0, 1.0);
    add_row(model, add_function(model, {}, kCross), -kInfinity, 1.0);
    const Offset root = product(model, {leaf(model, 0), leaf(model, 1)}, 2.0);
    add_row(model, add_expression(model, root, {}), -kInfinity, 1.0);
    const Layout found = layout(model);
    EXPECT_EQ(found.columns.size(), 3);
    EXPECT_EQ(uses_of(found), (std::vector<Use>{{0, 1, true, true}}));
    ASSERT_EQ(found.rows.size(), 3);
    EXPECT_EQ(terms_of(found.rows[0].form), (Terms{{1, 3.0}, {2, 1.0}}));
    EXPECT_EQ(terms_of(found.rows[1].form), (Terms{{2, 1.0}}));
    EXPECT_EQ(terms_of(found.rows[2].form), (Terms{{2, 2.0}}));
}

TEST_F(LayoutTest, ConvexKept)
{
    Model model = plane();
    const Index function = add_function(model, {{.variable = 0, .coefficient = 1.0}}, kBowl);
    add_row(model, function, -kInfinity, 1.0);
    add_objective(model, function, ObjectiveSense::Minimize);
    const Layout found = layout(model);
    EXPECT_EQ(found.columns.size(), 2);
    EXPECT_TRUE(found.products.empty());
    for (const Line &line : {found.rows.at(0), found.objectives.at(0)})
    {
        EXPECT_EQ(line.kept.size(), 2);
        EXPECT_EQ(terms_of(line.form), (Terms{{0, 1.0}}));
    }
}

TEST_F(LayoutTest, ConvexLifted)
{
    Model model = plane();
    const Index function = add_function(model, {}, kBowl);
    add_row(model, function, 1.0, kInfinity);
    add_objective(model, function, ObjectiveSense::Maximize);
    const Layout found = layout(model);
    EXPECT_EQ(uses_of(found), (std::vector<Use>{{0, 0, false, true}, {1, 1, false, true}}));
    for (const Line &line : {found.rows.at(0), found.objectives.at(0)})
    {
        EXPECT_TRUE(line.kept.empty());
        EXPECT_EQ(terms_of(line.form), (Terms{{2, 1.0}, {3, 2.0}}));
    }
}

TEST_F(LayoutTest, MixedParts)
{
    Model model = plane();
    model.add_variables(std::array{biyos::test::continuous(0.0, 1.0)});
    const Quadratic mixed{{.row = 0, .column = 0, .coefficient = 1.0},
                          {.row = 1, .column = 1, .coefficient = -1.0},
                          {.row = 1, .column = 2, .coefficient = 3.0}};
    add_row(model, add_function(model, {}, mixed), -kInfinity, 1.0);
    const Layout found = layout(model);
    ASSERT_EQ(found.rows.at(0).kept.size(), 1);
    EXPECT_EQ(found.rows[0].kept[0].column, 0);
    EXPECT_EQ(uses_of(found), (std::vector<Use>{{1, 1, false, true}, {1, 2, true, false}}));
    EXPECT_EQ(terms_of(found.rows[0].form), (Terms{{3, -1.0}, {4, 3.0}}));
}

TEST_F(LayoutTest, RangeInTwo)
{
    Model model = plane();
    add_row(model, add_function(model, {}, kSquare), 0.25, 1.0);
    add_row(model, add_function(model, {}, kCross), 0.0, 1.0);
    const Layout found = layout(model);
    ASSERT_EQ(found.rows.size(), 3);
    EXPECT_TRUE(found.rows[0].sides.lower);
    EXPECT_FALSE(found.rows[0].sides.upper);
    EXPECT_TRUE(found.rows[0].kept.empty());
    EXPECT_FALSE(found.rows[1].sides.lower);
    EXPECT_TRUE(found.rows[1].sides.upper);
    EXPECT_EQ(found.rows[1].kept.size(), 1);
    EXPECT_EQ(found.held[0].lower, 0);
    EXPECT_EQ(found.held[0].upper, 1);
    EXPECT_EQ(found.held[1].lower, 2);
    EXPECT_EQ(found.held[1].upper, 2);
    EXPECT_EQ(uses_of(found), (std::vector<Use>{{0, 0, false, true}, {0, 1, true, true}}));
}

TEST_F(LayoutTest, EqualityWhole)
{
    Model model = plane();
    add_row(model, add_function(model, {}, kSquare), 0.5, 0.5);
    add_row(model, add_function(model, {}, kCross), 0.5, 0.5);
    const Layout found = layout(model);
    ASSERT_EQ(found.rows.size(), 2);
    EXPECT_TRUE(found.rows[0].kept.empty());
    EXPECT_EQ(found.held[0].lower, 0);
    EXPECT_EQ(found.held[0].upper, 0);
    EXPECT_EQ(uses_of(found), (std::vector<Use>{{0, 0, true, true}, {0, 1, true, true}}));
}

TEST_F(LayoutTest, NeededSide)
{
    const auto use = [this](Real coefficient, Real lower, Real upper)
    {
        Model model = plane();
        const Quadratic cross{{.row = 0, .column = 1, .coefficient = coefficient}};
        add_row(model, add_function(model, {}, cross), lower, upper);
        return use_of(layout(model).products.at(0));
    };
    EXPECT_EQ(use(1.0, -kInfinity, 0.5), (Use{0, 1, true, false}));
    EXPECT_EQ(use(-1.0, -kInfinity, 0.5), (Use{0, 1, false, true}));
    EXPECT_EQ(use(1.0, 0.5, kInfinity), (Use{0, 1, false, true}));
    EXPECT_EQ(use(-1.0, 0.5, kInfinity), (Use{0, 1, true, false}));
}

TEST_F(LayoutTest, ObjectiveSide)
{
    Model model = plane();
    add_objective(model, add_function(model, {}, kCross), ObjectiveSense::Minimize);
    EXPECT_EQ(uses_of(layout(model)), (std::vector<Use>{{0, 1, true, false}}));
    add_objective(model, 0, ObjectiveSense::Maximize);
    EXPECT_EQ(uses_of(layout(model)), (std::vector<Use>{{0, 1, true, true}}));
}

TEST_F(LayoutTest, OppositeSigns)
{
    Model model = plane();
    add_row(model, add_function(model, {}, kCross), -kInfinity, 0.5);
    add_row(model, 0, -kInfinity, 0.75);
    EXPECT_EQ(uses_of(layout(model)), (std::vector<Use>{{0, 1, true, false}}));
    const Quadratic against{{.row = 0, .column = 1, .coefficient = -2.0}};
    add_objective(model, add_function(model, {}, against), ObjectiveSense::Minimize);
    EXPECT_EQ(uses_of(layout(model)), (std::vector<Use>{{0, 1, true, true}}));
}

TEST_F(LayoutTest, FormUse)
{
    Model model = plane();
    const Offset inner = sum(model, 1.0, {{square(model, shifted(model, 0)), 2.0}});
    const std::array roots{product(model, {inner}, 4.0), product(model, {inner}, 3.0)};
    for (const Offset root : roots)
    {
        add_row(model, add_expression(model, root, {}), -kInfinity, 1.0);
    }
    const Layout found = layout(model);
    EXPECT_EQ(found.columns.size(), 5);
    EXPECT_EQ(terms_of(found.rows.at(0).form), (Terms{{4, 4.0}}));
    EXPECT_EQ(uses_of(found), (std::vector<Use>{{2, 2, true, true}}));
    EXPECT_TRUE(is_square(found.products[0]));
    EXPECT_EQ(found.products[0].first, 4);
}

TEST_F(LayoutTest, EnvelopeRows)
{
    Model model = plane();
    add_row(model, add_function(model, {}, kSquare), 0.5, 0.5);
    add_row(model, add_function(model, {}, kCross), -kInfinity, 0.5);
    const Offset root = product(model, {shifted(model, 0), leaf(model, 1)});
    add_row(model, add_expression(model, root, {}), 0.0, 0.0);
    const Layout found = layout(model);
    ASSERT_EQ(found.products.size(), 3);
    Index row = 4;
    for (const Product &held : found.products)
    {
        EXPECT_EQ(held.first, row);
        row += rows_of(held);
    }
    EXPECT_EQ(row, 4 + 2 + 2 + 4);
}

TEST_F(LayoutTest, BlockRows)
{
    for (const Index column : {0, 1})
    {
        for (const bool lower : {false, true})
        {
            for (const bool upper : {false, true})
            {
                expect_block({.row = 0,
                              .column = column,
                              .result = 2,
                              .sides = {.lower = lower, .upper = upper},
                              .first = 4});
            }
        }
    }
}

TEST_F(LayoutTest, FreeRow)
{
    Model model = plane();
    add_row(model, add_function(model, {}, kCross), -kInfinity, kInfinity);
    const Layout found = layout(model);
    EXPECT_TRUE(found.rows.empty());
    EXPECT_TRUE(found.products.empty());
    EXPECT_EQ(found.held.at(0).lower, kNoRow);
    EXPECT_EQ(found.held.at(0).upper, kNoRow);
}

TEST_F(LayoutTest, ConstantRow)
{
    Model model = plane();
    model.add_functions(std::array{3.0}, std::array<Offset, 2>{0, 0}, {});
    add_row(model, 0, -kInfinity, 1.0);
    const Layout found = layout(model);
    ASSERT_EQ(found.rows.size(), 1);
    EXPECT_EQ(found.rows[0].form.constant, 3.0);
    EXPECT_TRUE(found.rows[0].form.terms.empty());
}

TEST_F(LayoutTest, EmptyModel)
{
    const Layout found = layout(Model());
    EXPECT_EQ(found.columns.size(), 0);
    EXPECT_TRUE(found.rows.empty());
    EXPECT_TRUE(found.objectives.empty());
}
