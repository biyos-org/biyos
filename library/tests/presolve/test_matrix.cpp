#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "lines.hpp"
#include "model/model.hpp"
#include "presolve/matrix.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <span>
#include <vector>

namespace
{

using biyos::Family;
using biyos::Index;
using biyos::kInfinity;
using biyos::Model;
using biyos::Real;
using biyos::presolve::Entry;
using biyos::presolve::Matrix;
using biyos::test::column;
using biyos::test::Line;
using biyos::test::model_of;

Model sample()
{
    const std::array columns{column(0.0, 1.0), column(2.0, 2.0), column(-1.0, kInfinity)};
    const std::array lines{
        Line{.constant = 1.0,
             .terms = {{.variable = 0, .coefficient = 3.0}, {.variable = 2, .coefficient = -0.0}},
             .lower = 0.0,
             .upper = 4.0},
        Line{.constant = 0.0,
             .terms = {{.variable = 0, .coefficient = 2.0},
                       {.variable = 1, .coefficient = 0.0},
                       {.variable = 2, .coefficient = 5.0}},
             .lower = -kInfinity,
             .upper = 7.0},
        Line{.constant = 2.0,
             .terms = {{.variable = 1, .coefficient = -1.0}},
             .lower = 1.0,
             .upper = 1.0},
    };
    return model_of(columns, lines);
}

std::vector<Index> indices_of(std::span<const Entry> entries)
{
    std::vector<Index> indices;
    for (const Entry &entry : entries)
    {
        indices.push_back(entry.index);
    }
    return indices;
}

}

TEST(MatrixTest, Shape)
{
    const Matrix rows(sample());
    EXPECT_EQ(rows.n_rows(), 3);
    EXPECT_EQ(rows.n_columns(), 3);
    EXPECT_EQ(rows.row(0).constant, 1.0);
    EXPECT_EQ(rows.row(1).bounds.lower, -kInfinity);
    EXPECT_EQ(rows.row(1).bounds.upper, 7.0);
    EXPECT_EQ(rows.column(2).bounds.lower, -1.0);
    EXPECT_TRUE(rows.row(2).kept);
    EXPECT_FALSE(rows.column(1).booked);
}

TEST(MatrixTest, LiveEntries)
{
    const Matrix rows(sample());
    EXPECT_EQ(indices_of(rows.row_entries(0)), (std::vector<Index>{0}));
    EXPECT_EQ(indices_of(rows.row_entries(1)), (std::vector<Index>{0, 2}));
    EXPECT_EQ(rows.row(0).live, 1);
    EXPECT_EQ(rows.row(1).live, 2);
    EXPECT_EQ(rows.row(2).live, 1);
}

TEST(MatrixTest, Transposed)
{
    const Matrix rows(sample());
    EXPECT_EQ(indices_of(rows.column_entries(0)), (std::vector<Index>{0, 1}));
    EXPECT_EQ(indices_of(rows.column_entries(1)), (std::vector<Index>{2}));
    EXPECT_EQ(indices_of(rows.column_entries(2)), (std::vector<Index>{1}));
    EXPECT_EQ(rows.column_entries(2)[0].coefficient, 5.0);
}

TEST(MatrixTest, Book)
{
    Matrix rows(sample());
    rows.book(0);
    EXPECT_TRUE(rows.column(0).booked);
    EXPECT_EQ(rows.row(0).live, 0);
    EXPECT_EQ(rows.row(1).live, 1);
    EXPECT_EQ(rows.row(2).live, 1);
}

TEST(MatrixTest, Remove)
{
    Matrix rows(sample());
    rows.remove(1);
    EXPECT_FALSE(rows.row(1).kept);
    EXPECT_TRUE(rows.row(0).kept);
}

TEST(MatrixTest, Bands)
{
    Model model = sample();
    model.set_tolerances(Family::Constraint,
                         std::array<Index, 1>{2},
                         std::array<Real, 1>{1e-3},
                         std::array<Real, 1>{1e-4});
    model.set_tolerances(Family::Variable,
                         std::array<Index, 1>{1},
                         std::array<Real, 1>{1e-5},
                         std::array<Real, 1>{1e-6});
    const Matrix rows(model);
    EXPECT_EQ(rows.row(2).bounds.band.absolute, 1e-3);
    EXPECT_EQ(rows.row(2).bounds.band.relative, 1e-4);
    EXPECT_EQ(rows.column(1).bounds.band.absolute, 1e-5);
    EXPECT_EQ(rows.column(1).bounds.band.relative, 1e-6);
    EXPECT_TRUE(std::isnan(rows.row(0).bounds.band.absolute));
}

TEST(MatrixTest, Affine)
{
    Model model = sample();
    model.add_quadratic_terms(std::array<Index, 1>{1},
                              std::array<biyos::Offset, 2>{0, 1},
                              {{.row = 0, .column = 0, .coefficient = 1.0}});
    const Matrix rows(model);
    EXPECT_TRUE(rows.row(0).affine);
    EXPECT_FALSE(rows.row(1).affine);
}
