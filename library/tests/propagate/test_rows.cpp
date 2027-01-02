#include "biyos/biyos.h"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "fixture.hpp"
#include "model/model.hpp"
#include "propagate/rows.hpp"

#include <gtest/gtest.h>

#include <array>
#include <span>
#include <vector>

namespace
{

using biyos::Index;
using biyos::kInfinity;
using biyos::Model;
using biyos::Offset;
using biyos::Variable;
using biyos::propagate::Rows;
using biyos::test::add_expression;
using biyos::test::add_function;
using biyos::test::add_row;
using biyos::test::continuous;

using Readers = std::vector<Index>;

Model columns()
{
    const Variable column = continuous(0.0, 1.0);
    Model model;
    model.add_variables(std::array{column, column, column, column});
    return model;
}

Offset product(Model &model, Offset left, Offset right)
{
    return model.add_node(BIYOS_OP_PROD, std::array{left, right}, std::array{1.0});
}

Readers readers_of(const Rows &rows, Index column)
{
    const std::span<const Index> readers = rows.of(column);
    return {readers.begin(), readers.end()};
}

}

TEST(RowsTest, Shared)
{
    Model model = columns();
    const Offset x = model.add_variable_node(0);
    const Offset y = model.add_variable_node(1);
    const Offset z = model.add_variable_node(2);
    const Offset shared = product(model, x, y);
    const Offset outer = product(model, shared, z);
    const std::array functions{add_expression(model, outer, {}),
                               add_expression(model, shared, {{.variable = 1, .coefficient = 2.0}}),
                               add_function(model, 0.0, {{.variable = 0, .coefficient = 1.0}}, {}),
                               add_expression(model, z, {{.variable = 0, .coefficient = 1.0}})};
    for (const Index function : functions)
    {
        add_row(model, function, 0.0, kInfinity);
    }
    const Rows rows(model);
    EXPECT_EQ(rows.all().size(), 4U);
    EXPECT_EQ(readers_of(rows, 0), (Readers{0, 1, 2, 3}));
    EXPECT_EQ(readers_of(rows, 1), (Readers{0, 1}));
    EXPECT_EQ(readers_of(rows, 2), (Readers{0, 3}));
    EXPECT_TRUE(rows.of(3).empty());
}

TEST(RowsTest, Repeated)
{
    Model model = columns();
    const Offset x = model.add_variable_node(0);
    const Offset z = model.add_variable_node(2);
    const Offset root = product(model, x, z);
    const Index first = add_function(
        model,
        0.0,
        {{.variable = 0, .coefficient = 1.0}},
        {{.row = 0, .column = 0, .coefficient = 1.0}, {.row = 1, .column = 0, .coefficient = 1.0}});
    model.attach_expressions(std::array{first}, std::array{root});
    const Index second = add_function(model, 0.0, {{.variable = 1, .coefficient = 1.0}}, {});
    add_row(model, first, 0.0, kInfinity);
    add_row(model, second, 0.0, kInfinity);
    const Rows rows(model);
    EXPECT_EQ(readers_of(rows, 0), (Readers{0}));
    EXPECT_EQ(readers_of(rows, 1), (Readers{0, 1}));
    EXPECT_EQ(readers_of(rows, 2), (Readers{0}));
    EXPECT_TRUE(rows.of(3).empty());
}

TEST(RowsTest, Roots)
{
    Model model = columns();
    const Offset x = model.add_variable_node(0);
    const Offset y = model.add_variable_node(1);
    const Offset z = model.add_variable_node(2);
    const Offset growth = model.add_node(BIYOS_OP_EXP, std::array{x}, {});
    const Offset decay = model.add_node(BIYOS_OP_EXP, std::array{y}, {});
    const std::array functions{add_expression(model, growth, {}),
                               add_function(model, 0.0, {{.variable = 3, .coefficient = 1.0}}, {}),
                               add_expression(model, product(model, decay, z), {})};
    for (const Index function : functions)
    {
        add_row(model, function, 0.0, kInfinity);
    }
    const Rows rows(model);
    EXPECT_EQ(readers_of(rows, 0), (Readers{0}));
    EXPECT_EQ(readers_of(rows, 1), (Readers{2}));
    EXPECT_EQ(readers_of(rows, 2), (Readers{2}));
    EXPECT_EQ(readers_of(rows, 3), (Readers{1}));
}

TEST(RowsTest, Unread)
{
    Model model = columns();
    const Offset x = model.add_variable_node(0);
    const Offset y = model.add_variable_node(1);
    add_expression(model, product(model, x, y), {});
    add_row(model, add_expression(model, y, {}), 0.0, kInfinity);
    const Rows rows(model);
    EXPECT_TRUE(rows.of(0).empty());
    EXPECT_EQ(readers_of(rows, 1), (Readers{0}));
}

TEST(RowsTest, Free)
{
    Model model = columns();
    const Index first = add_function(model, 0.0, {{.variable = 0, .coefficient = 1.0}}, {});
    const Index second = add_function(model, 0.0, {{.variable = 1, .coefficient = 1.0}}, {});
    add_row(model, first, -kInfinity, kInfinity);
    add_row(model, second, 0.0, kInfinity);
    const Rows rows(model);
    ASSERT_EQ(rows.all().size(), 1U);
    EXPECT_EQ(rows.all().front().constraint, 1);
    EXPECT_TRUE(rows.of(0).empty());
    EXPECT_EQ(readers_of(rows, 1), (Readers{0}));
}
