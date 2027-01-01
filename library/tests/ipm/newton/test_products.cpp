#include "ipm/newton/products.hpp"

#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "draws.hpp"
#include "ipm/form/form.hpp"
#include "ipm/newton/constraints.hpp"
#include "ipm/newton/entries.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"
#include "quadratic.hpp"
#include "sparse.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <map>
#include <span>
#include <utility>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Error;
using biyos::identical;
using biyos::Index;
using biyos::Lookup;
using biyos::Offset;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_offset;
using biyos::to_size;
using biyos::ipm::Form;
using biyos::ipm::newton::Constraints;
using biyos::ipm::newton::Entries;
using biyos::ipm::newton::Products;
using biyos::ipm::newton::products_of;
using biyos::linalg::Columns;
using biyos::linalg::Pattern;
using biyos::test::below;
using biyos::test::Bound;
using biyos::test::Column;
using biyos::test::Engine;
using biyos::test::pivot;
using biyos::test::shuffled;
using biyos::test::signed_draw;
using biyos::test::Sparse;

using Indices = std::vector<Index>;
using Reals = std::vector<Real>;
using Sums = std::map<std::pair<Index, Index>, Real>;

constexpr Index kRows = 12;
constexpr Index kColumns = 20;
constexpr int kTrials = 30;
constexpr Real kOffset = 0.5;

const Columns kSmall(3, {0, 2, 3, 5}, {0, 2, 1, 0, 1});

struct Sample
{
    std::vector<Column> columns;
    Indices sparse;
    Reals pivots;
};

Column drawn_column(Engine &engine)
{
    Indices rows = shuffled(engine, kRows);
    rows.resize(to_size(below(engine, kRows / 2)));
    std::ranges::sort(rows);
    Reals values;
    for (std::size_t k = 0; k < rows.size(); ++k)
    {
        values.push_back(signed_draw(engine, 3.0));
    }
    return {.cost = 1.0,
            .bound = {.lower = 0.0, .upper = 1.0},
            .rows = std::move(rows),
            .values = std::move(values)};
}

Sample drawn(Engine &engine)
{
    Sample sample;
    for (Index j = 0; j < kColumns; ++j)
    {
        sample.columns.push_back(drawn_column(engine));
        sample.pivots.push_back(pivot(engine));
        if (below(engine, 4) != 0)
        {
            sample.sparse.push_back(j);
        }
    }
    return sample;
}

Sums sums_of(const Sample &sample)
{
    Sums sums;
    for (Index i = 0; i < kRows; ++i)
    {
        sums[{i, i}] = 0.0;
    }
    for (const Index j : sample.sparse)
    {
        const Column &column = sample.columns[to_size(j)];
        for (std::size_t q = 0; q < column.rows.size(); ++q)
        {
            for (std::size_t p = q; p < column.rows.size(); ++p)
            {
                const Real product = column.values[p] * column.values[q];
                sums[{column.rows[q], column.rows[p]}] += product / sample.pivots[to_size(j)];
            }
        }
    }
    return sums;
}

Reals entries_of(const Sample &sample)
{
    Reals entries;
    for (const Column &column : sample.columns)
    {
        entries.insert(entries.end(), column.values.begin(), column.values.end());
    }
    return entries;
}

void expect_sums(const Pattern &pattern, const Reals &values, const Sums &sums)
{
    ASSERT_EQ(pattern.entries(), to_offset(sums.size()));
    auto expected = sums.begin();
    std::size_t at = 0;
    for (Index i = 0; i < pattern.size(); ++i)
    {
        for (const Index row : pattern.column(i))
        {
            EXPECT_EQ(expected->first, std::pair(i, row));
            EXPECT_TRUE(identical(values[at], kOffset + expected->second));
            ++expected;
            ++at;
        }
    }
}

class ProductTest : public testing::Test
{
  protected:
    void expect_products(const Sample &sample)
    {
        Sparse problem(sample.columns, std::vector<Bound>(to_size(kRows)));
        Constraints constraints;
        constraints.prepare(Form::build(problem, Lookup(env.options()), timing));
        constraints.load(entries_of(sample));
        products.prepare(constraints.jacobian(), sample.sparse);
        const Pattern pattern = products.pattern(constraints.jacobian(), {}, 0);
        EXPECT_EQ(products.entries(), pattern.entries());
        const Sums sums = sums_of(sample);
        for (int pass = 0; pass < 2; ++pass)
        {
            Reals values(to_size(pattern.entries()), kOffset);
            products.add(pattern, constraints, sample.pivots, values);
            expect_sums(pattern, values, sums);
        }
    }

    Env env;
    TimingTree tree;
    Timing timing{env.stream(), tree};
    Products products;
};

}

TEST_F(ProductTest, Draws)
{
    Engine engine(7);
    for (int trial = 0; trial < kTrials; ++trial)
    {
        SCOPED_TRACE(trial);
        expect_products(drawn(engine));
    }
}

TEST_F(ProductTest, Bordered)
{
    const Entries border{{.row = 3, .column = 0},
                         {.row = 4, .column = 0},
                         {.row = 3, .column = 3},
                         {.row = 4, .column = 4}};
    products.prepare(kSmall, Indices{1, 2});
    EXPECT_EQ(products.entries(), Offset{4});
    const Pattern pattern = products.pattern(kSmall, border, 2);
    EXPECT_TRUE(std::ranges::equal(pattern.starts(), std::vector<Offset>{0, 4, 5, 6, 7, 8}));
    EXPECT_TRUE(std::ranges::equal(pattern.rows(), Indices{0, 1, 3, 4, 1, 2, 3, 4}));
}

TEST_F(ProductTest, Count)
{
    EXPECT_EQ(products_of(kSmall, Indices{}), 0.0);
    EXPECT_EQ(products_of(kSmall, Indices{1}), 1.0);
    EXPECT_EQ(products_of(kSmall, Indices{0, 1, 2}), 7.0);
}

TEST_F(ProductTest, Order)
{
    for (const Indices &rows : {Indices{1, 0}, Indices{1, 1}})
    {
        const Columns columns(3, {0, 2}, rows);
        EXPECT_THROW(products.prepare(columns, Indices{0}), Error);
        products.prepare(columns, Indices{});
        EXPECT_EQ(products.entries(), Offset{3});
    }
}
