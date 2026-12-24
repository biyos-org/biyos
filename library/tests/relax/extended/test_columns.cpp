#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "expr/forms/terms.hpp"
#include "relax/extended/columns.hpp"

#include <gtest/gtest.h>

#include <utility>
#include <variant>
#include <vector>

using biyos::Error;
using biyos::Index;
using biyos::LinearTerm;
using biyos::Real;
using biyos::relax::Columns;
using biyos::relax::Form;
using biyos::relax::kUnit;
using biyos::relax::Pair;

namespace
{

using Terms = std::vector<std::pair<Index, Real>>;

LinearTerm term(Index variable, Real coefficient)
{
    return {.variable = variable, .coefficient = coefficient};
}

Terms terms_of(const Form &form)
{
    Terms terms;
    for (const LinearTerm &held : form.terms)
    {
        terms.emplace_back(held.variable, held.coefficient);
    }
    return terms;
}

const Form &form_of(const Columns &columns, Index column)
{
    return std::get<Form>(columns.definitions()[biyos::to_size(column - columns.users())]);
}

}

TEST(ColumnTest, Empty)
{
    const Columns columns(0);
    EXPECT_EQ(columns.size(), 0);
    EXPECT_TRUE(columns.definitions().empty());
}

TEST(ColumnTest, SharedPair)
{
    Columns columns(3);
    const Index product = columns.product(2, 1);
    EXPECT_EQ(product, 3);
    EXPECT_EQ(columns.product(1, 2), product);
    EXPECT_EQ(columns.product(1, 1), 4);
    EXPECT_EQ(columns.product(product, 0), 5);
    EXPECT_EQ(columns.size(), 6);
    const Pair pair = std::get<Pair>(columns.definitions().front());
    EXPECT_EQ(pair.row, 1);
    EXPECT_EQ(pair.column, 2);
}

TEST(ColumnTest, UnitFactor)
{
    Columns columns(3);
    EXPECT_EQ(columns.product(kUnit, 2), 2);
    EXPECT_EQ(columns.product(2, kUnit), 2);
    EXPECT_EQ(columns.product(kUnit, kUnit), kUnit);
    EXPECT_EQ(columns.size(), 3);
}

TEST(ColumnTest, ExactScale)
{
    Columns columns(1);
    const LinearTerm scaled = columns.scaled(term(0, 0.1), -4.0);
    EXPECT_EQ(scaled.variable, 0);
    EXPECT_EQ(scaled.coefficient, -0.4);
    EXPECT_EQ(columns.size(), 1);
}

TEST(ColumnTest, RoundedScale)
{
    Columns columns(1);
    const LinearTerm scaled = columns.scaled(term(0, 0.1), 0.3);
    EXPECT_EQ(scaled.variable, 1);
    EXPECT_EQ(scaled.coefficient, 0.3);
    EXPECT_EQ(terms_of(form_of(columns, 1)), (Terms{{0, 0.1}}));
    EXPECT_EQ(form_of(columns, 1).constant, 0.0);
}

TEST(ColumnTest, RoundedConstant)
{
    Columns columns(1);
    const LinearTerm scaled = columns.scaled(term(kUnit, 0.1), 0.3);
    EXPECT_EQ(scaled.variable, 1);
    EXPECT_EQ(scaled.coefficient, 0.3);
    EXPECT_EQ(form_of(columns, 1).constant, 0.1);
    EXPECT_TRUE(form_of(columns, 1).terms.empty());
}

TEST(ColumnTest, NamedForm)
{
    Columns columns(2);
    const LinearTerm constant = columns.named({.constant = 3.0, .terms = {}});
    EXPECT_EQ(constant.variable, kUnit);
    EXPECT_EQ(constant.coefficient, 3.0);
    const LinearTerm single = columns.named({.constant = 0.0, .terms = {term(1, 2.0)}});
    EXPECT_EQ(single.variable, 1);
    EXPECT_EQ(single.coefficient, 2.0);
    EXPECT_EQ(columns.size(), 2);
    const LinearTerm shifted = columns.named({.constant = 1.0, .terms = {term(1, 2.0)}});
    EXPECT_EQ(shifted.variable, 2);
    EXPECT_EQ(shifted.coefficient, 1.0);
}

TEST(ColumnTest, ExactGather)
{
    Columns columns(3);
    const Form form = columns.gathered(
        {term(2, 1.0), term(kUnit, 4.0), term(0, 0.5), term(2, 3.0), term(1, 1.0), term(1, -1.0)});
    EXPECT_EQ(form.constant, 4.0);
    EXPECT_EQ(terms_of(form), (Terms{{0, 0.5}, {2, 4.0}}));
    EXPECT_EQ(columns.size(), 3);
}

TEST(ColumnTest, RoundedGather)
{
    Columns columns(2);
    const Form form =
        columns.gathered({term(0, 0.1), term(0, 0.2), term(kUnit, 0.1), term(kUnit, 0.2)});
    EXPECT_EQ(form.constant, 0.1);
    EXPECT_EQ(terms_of(form), (Terms{{0, 0.1}, {2, 1.0}, {3, 1.0}}));
    EXPECT_EQ(form_of(columns, 2).constant, 0.2);
    EXPECT_EQ(terms_of(form_of(columns, 3)), (Terms{{0, 0.2}}));
}

TEST(ColumnTest, NoIndexLeft)
{
    Columns columns(static_cast<Index>(biyos::kLargestIndex));
    EXPECT_THROW(columns.product(0, 1), Error);
    EXPECT_EQ(columns.product(kUnit, 1), 1);
}
