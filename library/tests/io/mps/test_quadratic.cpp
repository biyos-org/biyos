#include "reading.hpp"
#include "samples.hpp"
#include "writing.hpp"

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "expr/forms/terms.hpp"
#include "io/mps/mps.hpp"
#include "model/compare/compare.hpp"
#include "model/model.hpp"

#include <gtest/gtest.h>

#include <initializer_list>
#include <span>
#include <string>
#include <string_view>
#include <vector>

using biyos::Constraint;
using biyos::difference;
using biyos::identical;
using biyos::Index;
using biyos::kTiniest;
using biyos::LinearTerm;
using biyos::Model;
using biyos::MpsForm;
using biyos::ObjectiveSense;
using biyos::Offset;
using biyos::QuadraticTerm;
using biyos::Real;
using biyos::test::add_columns;
using biyos::test::add_goal;
using biyos::test::add_named;
using biyos::test::add_rows;
using biyos::test::bad;
using biyos::test::continuous;
using biyos::test::fault_of;
using biyos::test::kInfinity;
using biyos::test::kMatrixMpsFile;
using biyos::test::kTriangleMpsFile;
using biyos::test::printed;
using biyos::test::read_sample;
using biyos::test::text;

namespace
{

constexpr std::string_view kSpacedFixedFile = R"(NAME          spaced
ROWS
 L  cap
 N  cost
COLUMNS
    x 1       cap       1.0
    y 2       cap       1.0
RHS
    rhs       cap       4.0
QUADOBJ
    x 1       x 1       3.0
    x 1       y 2       -1.0
ENDATA
)";

constexpr std::string_view kWrittenFile = R"(NAME small
ROWS
 N  cost
COLUMNS
    x  cost  1
    y
RHS
BOUNDS
 UP BND  y  2
QUADOBJ
    x  x  8
    x  y  0.1
    y  y  -0.2
ENDATA
)";

void add_pairs(Model &model, Index function, std::vector<QuadraticTerm> terms)
{
    const std::vector<Offset> starts{0, static_cast<Offset>(terms.size())};
    model.add_quadratic_terms(std::span(&function, 1), starts, std::move(terms));
}

Model blend()
{
    Model model;
    model.set_name("blend");
    add_columns(model, {continuous(0.0, kInfinity), continuous(0.0, 12.5)}, {"oil", "wax"});
    add_rows(model,
             {0.0, 6.5, 0.0},
             {0, 2, 4, 6},
             {
                 LinearTerm{.variable = 0, .coefficient = 3.0},
                 LinearTerm{.variable = 1, .coefficient = 5.0},
                 LinearTerm{.variable = 0, .coefficient = 0.25},
                 LinearTerm{.variable = 1, .coefficient = -0.75},
                 LinearTerm{.variable = 0, .coefficient = 1.0},
                 LinearTerm{.variable = 1, .coefficient = 4.0},
             });
    add_pairs(model,
              1,
              {
                  QuadraticTerm{.row = 0, .column = 0, .coefficient = 0.25},
                  QuadraticTerm{.row = 0, .column = 1, .coefficient = -0.125},
                  QuadraticTerm{.row = 1, .column = 1, .coefficient = 1.5},
              });
    add_named(model,
              {
                  Constraint{.function = 0, .lower = -kInfinity, .upper = 45.0},
                  Constraint{.function = 2, .lower = 7.0, .upper = kInfinity},
              },
              {"stock", "sales"});
    add_goal(model, 1, ObjectiveSense::Minimize, "loss");
    return model;
}

std::string quadratic(std::string_view section, std::initializer_list<std::string_view> lines)
{
    return text({"NAME t", "ROWS", " N f", "COLUMNS", " x f 1", " y f 1", "RHS", section}) +
           text(lines) + text({"ENDATA"});
}

std::vector<QuadraticTerm> pairs_of(const Model &model)
{
    const std::span<const QuadraticTerm> terms = model.quadratic_terms(0, model.n_functions());
    return {terms.begin(), terms.end()};
}

}

TEST(MpsTest, Triangle)
{
    EXPECT_EQ(difference(read_sample(kTriangleMpsFile), blend()), "");
    EXPECT_EQ(difference(read_sample(kTriangleMpsFile, MpsForm::Fixed), blend()), "");
}

TEST(MpsTest, Matrix)
{
    EXPECT_EQ(difference(read_sample(kMatrixMpsFile), blend()), "");
    EXPECT_EQ(difference(read_sample(kMatrixMpsFile, MpsForm::Fixed), blend()), "");
}

TEST(MpsTest, SpacedPairs)
{
    const Model model = read_sample(kSpacedFixedFile, MpsForm::Fixed);
    EXPECT_TRUE(model.quadratic_terms(0, 1).empty());
    const std::span<const QuadraticTerm> terms = model.quadratic_terms(1, 2);
    ASSERT_EQ(terms.size(), 2U);
    EXPECT_TRUE(identical(terms[0].coefficient, 1.5));
    EXPECT_TRUE(identical(terms[1].coefficient, -1.0));
}

TEST(MpsTest, PairOrder)
{
    const Model sorted = read_sample(quadratic("QUADOBJ", {" x x 1", " x y 2", " y y 3"}));
    const Model mixed = read_sample(quadratic("QUADOBJ", {" y y 3", " x y 2 $ late", " x x 1"}));
    EXPECT_EQ(pairs_of(sorted).size(), 3U);
    EXPECT_EQ(difference(sorted, mixed), "");
}

TEST(MpsTest, NoPairs)
{
    for (const std::string_view section : {"QUADOBJ", "QMATRIX"})
    {
        EXPECT_TRUE(pairs_of(read_sample(quadratic(section, {}))).empty());
    }
}

TEST(MpsTest, PairFields)
{
    for (const std::string_view section : {"QUADOBJ", "QMATRIX"})
    {
        const std::string shape = "a quadratic line holds two columns and a value";
        EXPECT_EQ(fault_of(quadratic(section, {" x x"})), bad(9, shape));
        EXPECT_EQ(fault_of(quadratic(section, {" x x 1 y 2"})), bad(9, shape));
        EXPECT_EQ(fault_of(quadratic(section, {" x x 1", " z x 1"})),
                  bad(10, "unknown column 'z'"));
        EXPECT_EQ(fault_of(quadratic(section, {" x f 1"})), bad(9, "unknown column 'f'"));
        EXPECT_EQ(fault_of(quadratic(section, {" x x one"})), bad(9, "'one' is not a number"));
    }
}

TEST(MpsTest, RepeatedPair)
{
    EXPECT_EQ(fault_of(quadratic("QUADOBJ", {" x y 1", " x x 1", " x y 1", " y y 1"})),
              bad(11, "pair ('x', 'y') is repeated"));
    EXPECT_EQ(fault_of(quadratic("QMATRIX", {" x y 1", " y x 1", " y y 1", " y x 1"})),
              bad(12, "pair ('y', 'x') is repeated"));
}

TEST(MpsTest, UpperPair)
{
    EXPECT_EQ(fault_of(quadratic("QUADOBJ", {" x x 1", " y x 1"})),
              bad(10, "pair ('y', 'x') lies above the diagonal"));
}

TEST(MpsTest, UnequalPairs)
{
    EXPECT_EQ(fault_of(quadratic("QMATRIX", {" x x 1", " x y 1", " y x 2"})),
              bad(10, "pair ('x', 'y') differs from its mirror on line 11"));
    EXPECT_EQ(fault_of(quadratic("QMATRIX", {" x y 0", " y x -0"})),
              bad(9, "pair ('x', 'y') differs from its mirror on line 10"));
    EXPECT_EQ(fault_of(quadratic("QMATRIX", {" x y 1", " y y 1"})),
              bad(9, "pair ('x', 'y') has no mirror"));
    EXPECT_EQ(fault_of(quadratic("QMATRIX", {" y y 1", " y x 0"})),
              bad(10, "pair ('y', 'x') has no mirror"));
}

TEST(MpsTest, TinyPairs)
{
    const std::vector<QuadraticTerm> terms =
        pairs_of(read_sample(quadratic("QUADOBJ", {" x x 1e-323", " x y 5e-324"})));
    ASSERT_EQ(terms.size(), 2U);
    EXPECT_TRUE(identical(terms[0].coefficient, kTiniest));
    EXPECT_TRUE(identical(terms[1].coefficient, kTiniest));
    EXPECT_EQ(fault_of(quadratic("QUADOBJ", {" x x 5e-324"})),
              bad(9, "half of '5e-324' is not a double"));
}

TEST(MpsTest, NoGoal)
{
    const std::string file =
        text({"NAME t", "ROWS", " L c", "COLUMNS", " x c 1", "RHS", "QUADOBJ", " x x 1", "ENDATA"});
    EXPECT_EQ(fault_of(file), bad(7, "section QUADOBJ needs an objective row"));
}

TEST(MpsTest, PairSections)
{
    EXPECT_EQ(fault_of(quadratic("QUADOBJ", {" x x 1", "QMATRIX", " x x 1"})),
              bad(10, "section QMATRIX repeats the quadratic objective"));
    EXPECT_EQ(fault_of(quadratic("QMATRIX", {" x x 1", "QUADOBJ", " x x 1"})),
              bad(10, "section QUADOBJ is out of order"));
    EXPECT_EQ(fault_of(quadratic("QUADOBJ", {" x x 1", "BOUNDS", " UP b x 1"})),
              bad(10, "section BOUNDS is out of order"));
    EXPECT_EQ(fault_of(quadratic("SOS", {" S1 s", " x 1", "QUADOBJ", " x x 1"})),
              bad(11, "section QUADOBJ is out of order"));
}

TEST(MpsTest, WrittenPairs)
{
    Model model;
    model.set_name("small");
    add_columns(model, {continuous(0.0, kInfinity), continuous(0.0, 2.0)}, {"x", "y"});
    add_rows(model, {0.0}, {0, 1}, {LinearTerm{.variable = 0, .coefficient = 1.0}});
    add_pairs(model,
              0,
              {
                  QuadraticTerm{.row = 0, .column = 0, .coefficient = 4.0},
                  QuadraticTerm{.row = 1, .column = 0, .coefficient = 0.1},
                  QuadraticTerm{.row = 1, .column = 1, .coefficient = -0.1},
              });
    add_goal(model, 0, ObjectiveSense::Minimize, "cost");
    EXPECT_EQ(printed(model), kWrittenFile);
    EXPECT_EQ(difference(read_sample(kWrittenFile), model), "");
}

TEST(MpsTest, KeptPairs)
{
    for (const std::string_view value : {"0", "-0", "5e-324", "1.7976931348623157e+308"})
    {
        const std::string line = " x y " + std::string(value);
        const Model read = read_sample(quadratic("QUADOBJ", {" x x 1", line}));
        EXPECT_EQ(pairs_of(read).size(), 2U);
        EXPECT_EQ(difference(read, read_sample(printed(read))), "") << value;
    }
}
