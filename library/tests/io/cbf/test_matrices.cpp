#include "conic.hpp"
#include "examples.hpp"
#include "sample.hpp"

#include "core/numbers.hpp"
#include "core/triangle/triangle.hpp"
#include "model/compare/compare.hpp"
#include "model/model.hpp"

#include <gtest/gtest.h>

#include <string>
#include <string_view>

using biyos::ConeKind;
using biyos::Constraint;
using biyos::difference;
using biyos::ObjectiveSense;
using biyos::test::blank;
using biyos::test::built;
using biyos::test::cbf_fault;
using biyos::test::cbf_line;
using biyos::test::free_variable;
using biyos::test::goal;
using biyos::test::kSemidefiniteCbfFile;
using biyos::test::lines_of;
using biyos::test::Parts;
using biyos::test::read_cbf_sample;
using biyos::triangle::kScale;

namespace
{

Parts semidefinite()
{
    Parts parts = blank();
    parts.variables.assign(4, free_variable());
    parts.constants = {-3.0, 0.0, 0.0, 0.0, 0.0, -1.0, 0.0, 2.0};
    parts.starts = {0, 4, 7, 8, 9, 10, 11, 12, 12};
    parts.terms = {{0, -1.0},
                   {1, 1.0},
                   {2, 2.0},
                   {3, 1.0},
                   {0, 2.0},
                   {1, 1.0},
                   {2, 1.0},
                   {1, 1.0},
                   {2, kScale},
                   {3, 1.0},
                   {0, 1.0},
                   {0, 0.25 * kScale}};
    parts.constraints = {Constraint{.function = 0, .lower = 0.0, .upper = 0.0}};
    parts.objectives = {goal(1, ObjectiveSense::Minimize)};
    parts.cones.kinds = {ConeKind::Semidefinite, ConeKind::Semidefinite};
    parts.cones.starts = {0, 3, 6};
    parts.cones.functions = {2, 3, 4, 5, 6, 7};
    parts.cones.parameter_starts = {0, 0, 0};
    return parts;
}

std::string replaced(std::string text, std::string_view from, std::string_view to)
{
    text.replace(text.find(from), from.size(), to);
    return text;
}

std::string upper()
{
    std::string text(kSemidefiniteCbfFile);
    text = replaced(text, "\n0 1 0 0.5\n", "\n0 0 1 0.5\n");
    text = replaced(text, "\n0 0 1 0 1\n", "\n0 0 0 1 1\n");
    text = replaced(text, "\n0 0 1 0 0.25\n", "\n0 0 0 1 0.25\n");
    return text;
}

std::string matrix_file(std::string_view rest)
{
    return lines_of({"VER",
                     "3",
                     "OBJSENSE",
                     "MIN",
                     "PSDVAR",
                     "2",
                     "1",
                     "2",
                     "VAR",
                     "1 1",
                     "F 1",
                     "PSDCON",
                     "1",
                     "2",
                     "CON",
                     "1 1",
                     "L= 1"}) +
           std::string(rest);
}

}

TEST(CbfTest, Matrices)
{
    EXPECT_EQ(difference(read_cbf_sample(kSemidefiniteCbfFile), built(semidefinite())), "");
}

TEST(CbfTest, Upper)
{
    EXPECT_EQ(difference(read_cbf_sample(upper()), built(semidefinite())), "");
}

TEST(CbfTest, Orders)
{
    const auto model = read_cbf_sample(matrix_file(""));
    EXPECT_EQ(model.n_variables(), 5);
    EXPECT_EQ(model.n_cones(), 3);
    EXPECT_EQ(model.cone_functions(0, 1).size(), 1);
    EXPECT_EQ(model.cone_functions(1, 2).size(), 3);
    EXPECT_EQ(model.cone_functions(2, 3).size(), 3);
}

TEST(CbfTest, OrderZero)
{
    EXPECT_EQ(cbf_fault(lines_of({"VER", "3", "OBJSENSE", "MIN", "PSDVAR", "2", "1", "0"})),
              cbf_line(8, "a matrix has order 0"));
    EXPECT_EQ(cbf_fault(lines_of({"VER", "3", "OBJSENSE", "MIN", "PSDCON", "1", "0"})),
              cbf_line(7, "a matrix has order 0"));
}

TEST(CbfTest, MatrixRanges)
{
    EXPECT_EQ(cbf_fault(matrix_file("OBJFCOORD\n1\n2 0 0 1\n")),
              cbf_line(20, "matrix 2 is not below 2"));
    EXPECT_EQ(cbf_fault(matrix_file("OBJFCOORD\n1\n1 2 0 1\n")),
              cbf_line(20, "matrix row 2 is not below 2"));
    EXPECT_EQ(cbf_fault(matrix_file("FCOORD\n1\n0 0 0 1 1\n")),
              cbf_line(20, "matrix column 1 is not below 1"));
    EXPECT_EQ(cbf_fault(matrix_file("FCOORD\n1\n1 0 0 0 1\n")),
              cbf_line(20, "row 1 is not below 1"));
    EXPECT_EQ(cbf_fault(matrix_file("HCOORD\n1\n0 1 0 0 1\n")),
              cbf_line(20, "variable 1 is not below 1"));
    EXPECT_EQ(cbf_fault(matrix_file("DCOORD\n1\n1 0 0 1\n")),
              cbf_line(20, "matrix constraint 1 is not below 1"));
}

TEST(CbfTest, MatrixRepeats)
{
    EXPECT_EQ(cbf_fault(matrix_file("OBJFCOORD\n2\n1 1 0 1\n1 0 1 1\n")),
              cbf_line(21, "repeats the coefficient of matrix 1 cell (1, 0)"));
    EXPECT_EQ(cbf_fault(matrix_file("FCOORD\n2\n0 1 1 1 1\n0 1 1 1 2\n")),
              cbf_line(21, "repeats the coefficient of row 0 at matrix 1 cell (1, 1)"));
    EXPECT_EQ(cbf_fault(matrix_file("HCOORD\n2\n0 0 0 1 1\n0 0 1 0 1\n")),
              cbf_line(21,
                       "repeats the coefficient of variable 0 at matrix constraint 0 cell "
                       "(1, 0)"));
    EXPECT_EQ(cbf_fault(matrix_file("DCOORD\n2\n0 1 1 1\n0 1 1 1\n")),
              cbf_line(21, "repeats the coefficient of matrix constraint 0 cell (1, 1)"));
}

TEST(CbfTest, MatrixSpread)
{
    const std::string text = matrix_file("OBJFCOORD\n2\n0 0 0 1\n1 0 0 1\n"
                                         "FCOORD\n2\n0 1 0 0 1\n0 1 1 1 1\n"
                                         "HCOORD\n2\n0 0 0 0 1\n0 0 1 1 1\n");
    EXPECT_EQ(cbf_fault(text), "");
}

TEST(CbfTest, MatrixOverflow)
{
    EXPECT_EQ(cbf_fault(matrix_file("OBJFCOORD\n1\n1 1 0 1e308\n")),
              cbf_line(20, "'1e308' overflows once doubled"));
    EXPECT_EQ(cbf_fault(matrix_file("FCOORD\n1\n0 1 0 1 -1e308\n")),
              cbf_line(20, "'-1e308' overflows once doubled"));
    EXPECT_EQ(cbf_fault(matrix_file("HCOORD\n1\n0 0 1 0 1.5e308\n")),
              cbf_line(20, "'1.5e308' overflows once scaled"));
    EXPECT_EQ(cbf_fault(matrix_file("DCOORD\n1\n0 0 1 -1.5e308\n")),
              cbf_line(20, "'-1.5e308' overflows once scaled"));
    EXPECT_EQ(cbf_fault(matrix_file("OBJFCOORD\n1\n1 1 1 1e308\nHCOORD\n1\n0 0 1 1 1.5e308\n")),
              "");
}
