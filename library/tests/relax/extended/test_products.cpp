#include "biyos/biyos.h"
#include "builders.hpp"
#include "core/numbers.hpp"
#include "expr/forms/terms.hpp"
#include "forms.hpp"
#include "model/model.hpp"
#include "relax/extended/columns.hpp"
#include "relax/extended/products.hpp"
#include "units.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <utility>
#include <variant>
#include <vector>

using biyos::Index;
using biyos::Model;
using biyos::Offset;
using biyos::Real;
using biyos::relax::Columns;
using biyos::relax::Form;
using biyos::relax::Pair;
using biyos::relax::Products;
using biyos::test::add_expression;
using biyos::test::add_function;
using biyos::test::form_of;
using biyos::test::kUnitPowers;
using biyos::test::leaf;
using biyos::test::plane;
using biyos::test::product;
using biyos::test::shifted;
using biyos::test::square;
using biyos::test::sum;
using biyos::test::Terms;
using biyos::test::terms_of;
using biyos::test::unit_powers;

namespace
{

using Factors = std::pair<Index, Index>;

struct Lifted
{
    Columns columns;
    std::vector<Form> forms;
};

Lifted lift(const Model &model)
{
    Lifted result{.columns = Columns(model.n_variables()), .forms = {}};
    std::vector<Index> functions;
    for (Index k = 0; k < model.n_functions(); ++k)
    {
        functions.push_back(k);
    }
    Products products(model, functions, result.columns);
    for (const Index k : functions)
    {
        result.forms.push_back(result.columns.gathered(products.terms_of(k)));
    }
    return result;
}

Factors factors_of(const Columns &columns, Index column)
{
    const Pair pair = std::get<Pair>(columns.definition(column));
    return {pair.row, pair.column};
}

Offset constant(Model &model, Real value)
{
    return model.add_node(BIYOS_OP_CONST, {}, std::array{value});
}

Offset negated(Model &model, Offset node)
{
    return model.add_node(BIYOS_OP_NEG, std::array{node}, {});
}

}

TEST(LiftTest, NoExpression)
{
    Model model = plane();
    add_function(model, {{.variable = 1, .coefficient = 3.0}}, {});
    add_function(model, {}, {});
    const auto [columns, forms] = lift(model);
    EXPECT_EQ(columns.size(), 2);
    EXPECT_EQ(terms_of(forms[0]), (Terms{{1, 3.0}}));
    EXPECT_TRUE(forms[1].terms.empty());
}

TEST(LiftTest, OneColumn)
{
    Model model = plane();
    add_expression(model, product(model, {shifted(model, 0), shifted(model, 1)}, 2.0), {});
    add_expression(model, product(model, {shifted(model, 1), shifted(model, 0)}, -3.0), {});
    const auto [columns, forms] = lift(model);
    EXPECT_EQ(columns.size(), 5);
    EXPECT_EQ(factors_of(columns, 4), (Factors{2, 3}));
    EXPECT_EQ(terms_of(forms[0]), (Terms{{4, 2.0}}));
    EXPECT_EQ(terms_of(forms[1]), (Terms{{4, -3.0}}));
}

TEST(LiftTest, AffineFactor)
{
    Model model = plane();
    add_expression(model, product(model, {shifted(model, 0), leaf(model, 1)}), {});
    add_expression(model, square(model, shifted(model, 0)), {});
    const auto [columns, forms] = lift(model);
    EXPECT_EQ(columns.size(), 5);
    EXPECT_EQ(form_of(columns, 2).constant, 1.0);
    EXPECT_EQ(terms_of(form_of(columns, 2)), (Terms{{0, 1.0}}));
    EXPECT_EQ(factors_of(columns, 3), (Factors{1, 2}));
    EXPECT_EQ(factors_of(columns, 4), (Factors{2, 2}));
    EXPECT_EQ(terms_of(forms[0]), (Terms{{3, 1.0}}));
    EXPECT_EQ(terms_of(forms[1]), (Terms{{4, 1.0}}));
}

TEST(LiftTest, OuterSum)
{
    Model model = plane();
    const Offset power = negated(model, square(model, shifted(model, 1)));
    const Offset root = sum(model, 4.0, {{power, 2.0}, {leaf(model, 0), 0.5}, {power, 3.0}});
    add_expression(model, root, {});
    const auto [columns, forms] = lift(model);
    EXPECT_EQ(columns.size(), 4);
    EXPECT_EQ(factors_of(columns, 3), (Factors{2, 2}));
    EXPECT_EQ(forms[0].constant, 4.0);
    EXPECT_EQ(terms_of(forms[0]), (Terms{{0, 0.5}, {3, -5.0}}));
}

TEST(LiftTest, InnerSum)
{
    Model model = plane();
    const Offset inner = sum(model, 1.0, {{square(model, shifted(model, 0)), 2.0}});
    const std::array roots{negated(model, inner), product(model, {inner}, 4.0)};
    for (const Offset root : roots)
    {
        add_expression(model, root, {});
    }
    const auto [columns, forms] = lift(model);
    EXPECT_EQ(columns.size(), 5);
    EXPECT_EQ(form_of(columns, 4).constant, 1.0);
    EXPECT_EQ(terms_of(form_of(columns, 4)), (Terms{{3, 2.0}}));
    EXPECT_EQ(terms_of(forms[0]), (Terms{{4, -1.0}}));
    EXPECT_EQ(terms_of(forms[1]), (Terms{{4, 4.0}}));
}

TEST(LiftTest, ConstantFactor)
{
    Model model = plane();
    const Offset scaled = product(model, {constant(model, 3.0), leaf(model, 0)}, 2.0);
    add_expression(model, product(model, {scaled, constant(model, -0.5), shifted(model, 1)}), {});
    add_expression(model, product(model, {constant(model, 3.0)}, 2.0), {});
    add_expression(model, constant(model, 7.0), {});
    const auto [columns, forms] = lift(model);
    EXPECT_EQ(columns.size(), 4);
    EXPECT_EQ(factors_of(columns, 3), (Factors{0, 2}));
    EXPECT_EQ(terms_of(forms[0]), (Terms{{3, -3.0}}));
    EXPECT_EQ(forms[1].constant, 6.0);
    EXPECT_EQ(forms[2].constant, 7.0);
    EXPECT_TRUE(forms[2].terms.empty());
}

TEST(LiftTest, ScaledSquare)
{
    Model model = plane();
    add_expression(model, square(model, product(model, {shifted(model, 1)}, -3.0)), {});
    const auto [columns, forms] = lift(model);
    EXPECT_EQ(factors_of(columns, 3), (Factors{2, 2}));
    EXPECT_EQ(terms_of(forms[0]), (Terms{{3, 9.0}}));
}

TEST(LiftTest, UnitPower)
{
    for (std::size_t kind = 0; kind < kUnitPowers; ++kind)
    {
        Model model = plane();
        const Offset scaled = unit_powers(model, product(model, {leaf(model, 0)}, -3.0))[kind];
        const Offset factor = unit_powers(model, shifted(model, 1))[kind];
        add_expression(model, scaled, {});
        add_expression(model, product(model, {scaled, factor}), {});
        add_expression(model, square(model, factor), {});
        const auto [columns, forms] = lift(model);
        EXPECT_EQ(columns.size(), 5);
        EXPECT_EQ(terms_of(forms[0]), (Terms{{0, -3.0}}));
        EXPECT_EQ(factors_of(columns, 3), (Factors{0, 2}));
        EXPECT_EQ(terms_of(forms[1]), (Terms{{3, -3.0}}));
        EXPECT_EQ(factors_of(columns, 4), (Factors{2, 2}));
        EXPECT_EQ(terms_of(forms[2]), (Terms{{4, 1.0}}));
    }
}

TEST(LiftTest, RoundedScale)
{
    Model model = plane();
    const Offset scaled = product(model, {leaf(model, 0)}, 0.1);
    add_expression(model, product(model, {scaled, shifted(model, 1)}, 0.3), {});
    const auto [columns, forms] = lift(model);
    EXPECT_EQ(columns.size(), 5);
    EXPECT_EQ(factors_of(columns, 3), (Factors{0, 2}));
    EXPECT_EQ(terms_of(form_of(columns, 4)), (Terms{{3, 0.3}}));
    EXPECT_EQ(terms_of(forms[0]), (Terms{{4, 0.1}}));
}

TEST(LiftTest, UnusedFunction)
{
    Model model = plane();
    add_expression(model, model.add_node(BIYOS_OP_SIN, std::array{leaf(model, 0)}, {}), {});
    add_expression(model, square(model, shifted(model, 0)), {});
    Columns columns(2);
    Products products(model, std::array<Index, 1>{1}, columns);
    EXPECT_EQ(terms_of(columns.gathered(products.terms_of(1))), (Terms{{3, 1.0}}));
    EXPECT_EQ(columns.size(), 4);
}
