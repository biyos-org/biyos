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
using biyos::presolve::Bounds;
using biyos::presolve::Entry;
using biyos::presolve::kNone;
using biyos::presolve::Matrix;
using biyos::presolve::Origins;
using biyos::presolve::Range;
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
    const Matrix matrix(sample());
    EXPECT_EQ(matrix.n_rows(), 3);
    EXPECT_EQ(matrix.n_columns(), 3);
    EXPECT_EQ(matrix.row(0).constant, 1.0);
    EXPECT_EQ(matrix.row(1).bounds.lower, -kInfinity);
    EXPECT_EQ(matrix.row(1).bounds.upper, 7.0);
    EXPECT_EQ(matrix.column(2).bounds.lower, -1.0);
    EXPECT_TRUE(matrix.row(2).kept);
    EXPECT_FALSE(matrix.column(1).booked);
    EXPECT_EQ(matrix.column(2).origins.lower.row, kNone);
    EXPECT_EQ(matrix.column(2).origins.upper.row, kNone);
    EXPECT_EQ(matrix.column(2).box.lower, -1.0);
    EXPECT_EQ(matrix.column(2).box.upper, kInfinity);
    EXPECT_EQ(matrix.column(2).edges.lower, -kInfinity);
    EXPECT_EQ(matrix.column(2).edges.upper, kInfinity);
    EXPECT_EQ(matrix.column(2).extent.lower, -kInfinity);
    EXPECT_EQ(matrix.column(2).extent.upper, kInfinity);
}

TEST(MatrixTest, LiveEntries)
{
    const Matrix matrix(sample());
    EXPECT_EQ(indices_of(matrix.row_entries(0)), (std::vector<Index>{0}));
    EXPECT_EQ(indices_of(matrix.row_entries(1)), (std::vector<Index>{0, 2}));
    EXPECT_EQ(matrix.row(0).live, 1);
    EXPECT_EQ(matrix.row(1).live, 2);
    EXPECT_EQ(matrix.row(2).live, 1);
}

TEST(MatrixTest, Transposed)
{
    const Matrix matrix(sample());
    EXPECT_EQ(indices_of(matrix.column_entries(0)), (std::vector<Index>{0, 1}));
    EXPECT_EQ(indices_of(matrix.column_entries(1)), (std::vector<Index>{2}));
    EXPECT_EQ(indices_of(matrix.column_entries(2)), (std::vector<Index>{1}));
    EXPECT_EQ(matrix.column_entries(2)[0].coefficient, 5.0);
}

TEST(MatrixTest, Book)
{
    Matrix matrix(sample());
    matrix.book(0);
    EXPECT_TRUE(matrix.column(0).booked);
    EXPECT_EQ(matrix.row(0).live, 0);
    EXPECT_EQ(matrix.row(1).live, 1);
    EXPECT_EQ(matrix.row(2).live, 1);
}

TEST(MatrixTest, Remove)
{
    Matrix matrix(sample());
    matrix.remove(1);
    EXPECT_FALSE(matrix.row(1).kept);
    EXPECT_TRUE(matrix.row(0).kept);
}

TEST(MatrixTest, Counts)
{
    Matrix matrix(sample());
    EXPECT_EQ(matrix.n_removed(), 0);
    EXPECT_EQ(matrix.n_booked(), 0);
    matrix.book(0);
    matrix.book(2);
    matrix.remove(1);
    EXPECT_EQ(matrix.n_removed(), 1);
    EXPECT_EQ(matrix.n_booked(), 2);
}

TEST(MatrixTest, Restore)
{
    const Model model = sample();
    Matrix matrix(model);
    matrix.book(0);
    matrix.book(1);
    matrix.remove(1);
    matrix.restore(model);
    EXPECT_FALSE(matrix.column(0).booked);
    EXPECT_FALSE(matrix.column(1).booked);
    EXPECT_TRUE(matrix.row(1).kept);
    EXPECT_EQ(matrix.row(0).live, 1);
    EXPECT_EQ(matrix.row(1).live, 2);
    EXPECT_EQ(matrix.row(2).live, 1);
    EXPECT_EQ(matrix.n_removed(), 0);
    EXPECT_EQ(matrix.n_booked(), 0);
    EXPECT_EQ(matrix.row(1).bounds.upper, 7.0);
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
    const Matrix matrix(model);
    EXPECT_EQ(matrix.row(2).bounds.band.absolute, 1e-3);
    EXPECT_EQ(matrix.row(2).bounds.band.relative, 1e-4);
    EXPECT_EQ(matrix.column(1).bounds.band.absolute, 1e-5);
    EXPECT_EQ(matrix.column(1).bounds.band.relative, 1e-6);
    EXPECT_TRUE(std::isnan(matrix.row(0).bounds.band.absolute));
}

TEST(MatrixTest, Limits)
{
    const Matrix matrix(sample());
    const biyos::presolve::Row &row = matrix.row(0);
    EXPECT_EQ(row.box.lower, row.bounds.lower);
    EXPECT_EQ(row.box.upper, row.bounds.upper);
    EXPECT_EQ(row.edges.lower, -kInfinity);
    EXPECT_EQ(row.edges.upper, kInfinity);
    EXPECT_EQ(row.origins.lower.row, kNone);
    EXPECT_EQ(row.origins.upper.row, kNone);
}

TEST(MatrixTest, Affine)
{
    Model model = sample();
    model.add_quadratic_terms(std::array<Index, 1>{1},
                              std::array<biyos::Offset, 2>{0, 1},
                              {{.row = 0, .column = 0, .coefficient = 1.0}});
    const Matrix matrix(model);
    EXPECT_TRUE(matrix.row(0).affine);
    EXPECT_FALSE(matrix.row(1).affine);
}

TEST(MatrixTest, Tighten)
{
    Matrix matrix(sample());
    const Bounds bounds{.lower = 0.0, .upper = 3.0, .band = {.absolute = 1e-7, .relative = 0.0}};
    const Origins origins{.lower = {.row = 1, .reach = 2e-7}, .upper = {.row = 0, .reach = 4e-7}};
    const Range edges{.lower = -1.0, .upper = 4.0};
    matrix.tighten_column(2, bounds, origins, edges);
    const biyos::presolve::Column &tightened = matrix.column(2);
    EXPECT_EQ(tightened.bounds.lower, 0.0);
    EXPECT_EQ(tightened.bounds.upper, 3.0);
    EXPECT_EQ(tightened.bounds.band.absolute, 1e-7);
    EXPECT_EQ(tightened.origins.lower.row, 1);
    EXPECT_EQ(tightened.origins.upper.reach, 4e-7);
    EXPECT_TRUE(std::isnan(tightened.own.absolute));
    EXPECT_EQ(tightened.edges.lower, edges.lower);
    EXPECT_EQ(tightened.edges.upper, edges.upper);
    EXPECT_EQ(matrix.n_tightened(), 1);
    EXPECT_EQ(matrix.n_pinned(), 0);
}

TEST(MatrixTest, Narrow)
{
    Matrix matrix(sample());
    const biyos::presolve::Column before = matrix.column(2);
    const Range edges{.lower = -kInfinity, .upper = 3.5};
    matrix.narrow_column(2, {.absolute = 1e-9, .relative = 0.0}, edges);
    const biyos::presolve::Column &narrowed = matrix.column(2);
    EXPECT_EQ(narrowed.bounds.band.absolute, 1e-9);
    EXPECT_EQ(narrowed.bounds.band.relative, 0.0);
    EXPECT_EQ(narrowed.bounds.lower, before.bounds.lower);
    EXPECT_EQ(narrowed.bounds.upper, before.bounds.upper);
    EXPECT_EQ(narrowed.origins.lower.row, before.origins.lower.row);
    EXPECT_EQ(narrowed.origins.upper.row, before.origins.upper.row);
    EXPECT_EQ(narrowed.edges.upper, edges.upper);
    EXPECT_EQ(matrix.n_tightened(), 0);
    EXPECT_EQ(matrix.n_pinned(), 0);
}

TEST(MatrixTest, Confine)
{
    Matrix matrix(sample());
    const Range extent{.lower = -2.0, .upper = 5.0};
    matrix.confine(2, extent);
    const biyos::presolve::Column &confined = matrix.column(2);
    EXPECT_EQ(confined.extent.lower, extent.lower);
    EXPECT_EQ(confined.extent.upper, extent.upper);
    EXPECT_EQ(confined.edges.lower, -kInfinity);
    EXPECT_EQ(confined.edges.upper, kInfinity);
    EXPECT_EQ(matrix.n_tightened(), 0);
}

TEST(MatrixTest, Pin)
{
    Matrix matrix(sample());
    const Bounds bounds{.lower = 2.0, .upper = 2.0, .band = {.absolute = 1e-7, .relative = 0.0}};
    const biyos::presolve::Column &given = matrix.column(2);
    matrix.tighten_column(2, bounds, given.origins, given.edges);
    EXPECT_EQ(matrix.n_tightened(), 0);
    EXPECT_EQ(matrix.n_pinned(), 1);
    EXPECT_FALSE(matrix.column(2).booked);
}

TEST(MatrixTest, TightenRow)
{
    Matrix matrix(sample());
    const Bounds bounds{.lower = 1.0, .upper = 3.0, .band = {.absolute = 1e-7, .relative = 0.0}};
    const Origins origins{.lower = {.row = 2, .reach = 2e-7},
                          .upper = {.row = kNone, .reach = 0.0}};
    const Range edges{.lower = 0.5, .upper = kInfinity};
    matrix.tighten_row(0, bounds, origins, edges);
    const biyos::presolve::Row &tightened = matrix.row(0);
    EXPECT_EQ(tightened.bounds.lower, 1.0);
    EXPECT_EQ(tightened.bounds.upper, 3.0);
    EXPECT_EQ(tightened.bounds.band.absolute, 1e-7);
    EXPECT_EQ(tightened.origins.lower.row, 2);
    EXPECT_EQ(tightened.origins.lower.reach, 2e-7);
    EXPECT_EQ(tightened.origins.upper.row, kNone);
    EXPECT_TRUE(std::isnan(tightened.own.absolute));
    EXPECT_EQ(tightened.box.lower, 0.0);
    EXPECT_EQ(tightened.edges.lower, edges.lower);
    EXPECT_EQ(matrix.n_tightened(), 1);
    EXPECT_EQ(matrix.n_pinned(), 0);
}

TEST(MatrixTest, PinRow)
{
    Matrix matrix(sample());
    const Bounds bounds{.lower = 2.0, .upper = 2.0, .band = {.absolute = 1e-7, .relative = 0.0}};
    const biyos::presolve::Row &given = matrix.row(1);
    matrix.tighten_row(1, bounds, given.origins, given.edges);
    EXPECT_EQ(matrix.n_tightened(), 0);
    EXPECT_EQ(matrix.n_pinned(), 1);
    EXPECT_TRUE(matrix.row(1).kept);
}

TEST(MatrixTest, RestoreRow)
{
    const Model model = sample();
    Matrix matrix(model);
    const Bounds bounds{.lower = 1.0, .upper = 1.0, .band = {.absolute = 1e-7, .relative = 0.0}};
    const Origins origins{.lower = {.row = 2, .reach = 2e-7}, .upper = {.row = 2, .reach = 2e-7}};
    matrix.tighten_row(0, bounds, origins, {.lower = 0.5, .upper = 1.5});
    matrix.restore(model);
    EXPECT_EQ(matrix.row(0).bounds.lower, 0.0);
    EXPECT_EQ(matrix.row(0).bounds.upper, 4.0);
    EXPECT_EQ(matrix.row(0).edges.lower, -kInfinity);
    EXPECT_EQ(matrix.row(0).origins.lower.row, kNone);
    EXPECT_EQ(matrix.n_pinned(), 0);
}

TEST(MatrixTest, NarrowRow)
{
    Matrix matrix(sample());
    const biyos::presolve::Row before = matrix.row(0);
    const Range edges{.lower = -kInfinity, .upper = 4.5};
    matrix.narrow_row(0, {.absolute = 1e-9, .relative = 0.0}, edges);
    const biyos::presolve::Row &narrowed = matrix.row(0);
    EXPECT_EQ(narrowed.bounds.band.absolute, 1e-9);
    EXPECT_EQ(narrowed.bounds.band.relative, 0.0);
    EXPECT_EQ(narrowed.bounds.lower, before.bounds.lower);
    EXPECT_EQ(narrowed.bounds.upper, before.bounds.upper);
    EXPECT_EQ(narrowed.origins.lower.row, kNone);
    EXPECT_EQ(narrowed.edges.upper, edges.upper);
    EXPECT_EQ(matrix.n_tightened(), 0);
    EXPECT_EQ(matrix.n_pinned(), 0);
}
