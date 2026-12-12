#include "core/numbers.hpp"
#include "model/compare/compare.hpp"
#include "model/model.hpp"
#include "refusal.hpp"

#include <gtest/gtest.h>

#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

namespace
{

using biyos::Constraint;
using biyos::difference;
using biyos::Family;
using biyos::Index;
using biyos::Model;
using biyos::Offset;
using biyos::Real;
using biyos::Variable;
using biyos::VariableKind;
using biyos::test::refusal;

using Indices = std::vector<Index>;
using Values = std::vector<Real>;

constexpr Real kInfinity = std::numeric_limits<Real>::infinity();
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
constexpr Real kTiny = std::numeric_limits<Real>::denorm_min();

Model sample(Index n)
{
    Model model;
    const Variable free{.kind = VariableKind::Continuous, .lower = -kInfinity, .upper = kInfinity};
    model.add_variables(std::vector<Variable>(static_cast<std::size_t>(n), free));
    model.add_functions(Values(1, 0.0), std::vector<Offset>{0, 0}, {});
    const Constraint row{.function = 0, .lower = 0.0, .upper = 1.0};
    model.add_constraints(std::vector<Constraint>(static_cast<std::size_t>(n), row));
    return model;
}

std::uint64_t bits(Real value)
{
    return std::bit_cast<std::uint64_t>(value);
}

}

TEST(StartTest, Absent)
{
    const Model model = sample(2);
    EXPECT_TRUE(std::isnan(model.start_of(Family::Variable, 1)));
    EXPECT_TRUE(std::isnan(model.multiplier_start_of(Family::Constraint, 0)));
    EXPECT_TRUE(std::isnan(model.multiplier_start_of(Family::Variable, 1)));
}

TEST(StartTest, Set)
{
    Model model = sample(4);
    model.set_starts(Family::Variable, Indices{2, 0, 2}, Values{1.0, 2.0, 3.0});
    model.set_multiplier_starts(Family::Constraint, Indices{1}, Values{-4.0});
    model.set_starts(Family::Variable, Indices{0, 1}, Values{});
    EXPECT_EQ(model.start_of(Family::Variable, 0), 2.0);
    EXPECT_TRUE(std::isnan(model.start_of(Family::Variable, 1)));
    EXPECT_EQ(model.start_of(Family::Variable, 2), 3.0);
    EXPECT_TRUE(std::isnan(model.start_of(Family::Variable, 3)));
    EXPECT_EQ(model.multiplier_start_of(Family::Constraint, 1), -4.0);
    EXPECT_TRUE(std::isnan(model.multiplier_start_of(Family::Constraint, 0)));
}

TEST(StartTest, VariableMultipliers)
{
    Model model = sample(4);
    model.set_starts(Family::Variable, Indices{1}, Values{7.0});
    model.set_multiplier_starts(Family::Variable, Indices{3, 1, 3}, Values{1.0, -2.0, 3.0});
    EXPECT_EQ(model.multiplier_start_of(Family::Variable, 1), -2.0);
    EXPECT_EQ(model.multiplier_start_of(Family::Variable, 3), 3.0);
    EXPECT_TRUE(std::isnan(model.multiplier_start_of(Family::Variable, 0)));
    EXPECT_EQ(model.start_of(Family::Variable, 1), 7.0);
    EXPECT_TRUE(std::isnan(model.start_of(Family::Variable, 3)));
    EXPECT_TRUE(std::isnan(model.multiplier_start_of(Family::Constraint, 1)));
    model.delete_multiplier_starts(Family::Variable, Indices{3});
    EXPECT_TRUE(std::isnan(model.multiplier_start_of(Family::Variable, 3)));
    EXPECT_EQ(model.multiplier_start_of(Family::Variable, 1), -2.0);
    EXPECT_EQ(model.start_of(Family::Variable, 1), 7.0);
}

TEST(StartTest, Delete)
{
    Model model = sample(4);
    model.set_starts(Family::Variable, Indices{0, 1, 3}, Values{1.0, 2.0, 3.0});
    model.delete_starts(Family::Variable, Indices{1, 2});
    EXPECT_EQ(model.start_of(Family::Variable, 0), 1.0);
    EXPECT_TRUE(std::isnan(model.start_of(Family::Variable, 1)));
    EXPECT_EQ(model.start_of(Family::Variable, 3), 3.0);
}

TEST(StartTest, DeleteRecords)
{
    Model model = sample(5);
    model.set_starts(Family::Variable, Indices{0, 2, 3}, Values{1.0, 2.0, 3.0});
    model.set_multiplier_starts(Family::Constraint, Indices{1, 4}, Values{4.0, 5.0});
    model.set_multiplier_starts(Family::Variable, Indices{1, 3}, Values{-6.0, 7.0});
    model.delete_variables(Indices{1, 2});
    model.delete_constraints(Indices{1});
    EXPECT_EQ(model.start_of(Family::Variable, 0), 1.0);
    EXPECT_EQ(model.start_of(Family::Variable, 1), 3.0);
    EXPECT_TRUE(std::isnan(model.start_of(Family::Variable, 2)));
    EXPECT_TRUE(std::isnan(model.multiplier_start_of(Family::Constraint, 0)));
    EXPECT_EQ(model.multiplier_start_of(Family::Constraint, 3), 5.0);
    EXPECT_TRUE(std::isnan(model.multiplier_start_of(Family::Variable, 0)));
    EXPECT_EQ(model.multiplier_start_of(Family::Variable, 1), 7.0);
    model.add_variables(std::vector<Variable>(2, model.variable(0)));
    EXPECT_TRUE(std::isnan(model.start_of(Family::Variable, 3)));
    EXPECT_TRUE(std::isnan(model.multiplier_start_of(Family::Variable, 3)));
}

TEST(StartTest, Copy)
{
    Model model = sample(3);
    model.set_starts(Family::Variable, Indices{1}, Values{-0.0});
    model.set_multiplier_starts(Family::Constraint, Indices{2}, Values{kTiny});
    model.set_multiplier_starts(Family::Variable, Indices{0, 2}, Values{-0.0, -kTiny});
    const Model copy = model;
    EXPECT_EQ(bits(copy.start_of(Family::Variable, 1)), bits(-0.0));
    EXPECT_EQ(bits(copy.multiplier_start_of(Family::Constraint, 2)), bits(kTiny));
    EXPECT_EQ(bits(copy.multiplier_start_of(Family::Variable, 0)), bits(-0.0));
    EXPECT_EQ(bits(copy.multiplier_start_of(Family::Variable, 2)), bits(-kTiny));
    EXPECT_EQ(difference(model, copy), "");
}

TEST(StartTest, Compare)
{
    Model model = sample(3);
    Model other = model;
    other.set_starts(Family::Variable, Indices{1}, Values{0.0});
    EXPECT_EQ(difference(model, other), "variable 1: start nan against 0");
    model.set_starts(Family::Variable, Indices{1}, Values{-0.0});
    EXPECT_EQ(difference(model, other), "variable 1: start -0 against 0");
    model.set_starts(Family::Variable, Indices{1}, Values{0.0});
    other.set_multiplier_starts(Family::Constraint, Indices{0}, Values{2.0});
    EXPECT_EQ(difference(model, other), "constraint 0: multiplier start nan against 2");
    model.set_multiplier_starts(Family::Constraint, Indices{0}, Values{2.0});
    other.set_multiplier_starts(Family::Variable, Indices{2}, Values{0.0});
    EXPECT_EQ(difference(model, other), "variable 2: multiplier start nan against 0");
    model.set_multiplier_starts(Family::Variable, Indices{2}, Values{-0.0});
    EXPECT_EQ(difference(model, other), "variable 2: multiplier start -0 against 0");
    model.set_multiplier_starts(Family::Variable, Indices{2}, Values{0.0});
    EXPECT_EQ(difference(model, other), "");
}

TEST(StartTest, Refused)
{
    Model model = sample(2);
    model.set_starts(Family::Variable, Indices{0}, Values{1.0});
    EXPECT_EQ(refusal([&] { model.set_starts(Family::Variable, Indices{1, 2}, Values{2.0, 3.0}); }),
              "invalid argument: variable 2: unknown");
    EXPECT_EQ(
        refusal([&] { model.set_starts(Family::Variable, Indices{1, 0}, Values{2.0, kNan}); }),
        "invalid argument: variable 0: start is NaN");
    const Indices first{0};
    const Values infinite{kInfinity};
    EXPECT_EQ(refusal([&] { model.set_multiplier_starts(Family::Constraint, first, infinite); }),
              "invalid argument: constraint 0: multiplier start is infinity");
    EXPECT_EQ(
        refusal([&] { model.set_multiplier_starts(Family::Variable, first, Values{-kInfinity}); }),
        "invalid argument: variable 0: multiplier start is minus infinity");
    EXPECT_EQ(
        refusal([&] { model.set_multiplier_starts(Family::Variable, Indices{2}, Values{1.0}); }),
        "invalid argument: variable 2: unknown");
    EXPECT_EQ(refusal([&] { model.delete_multiplier_starts(Family::Variable, Indices{3}); }),
              "invalid argument: variable 3: unknown");
    EXPECT_TRUE(std::isnan(model.multiplier_start_of(Family::Variable, 0)));
    EXPECT_EQ(refusal([&] { model.delete_starts(Family::Variable, Indices{0, 5}); }),
              "invalid argument: variable 5: unknown");
    EXPECT_EQ(model.start_of(Family::Variable, 0), 1.0);
    EXPECT_TRUE(std::isnan(model.start_of(Family::Variable, 1)));
}

TEST(StartTest, Families)
{
    Model model = sample(2);
    const Indices first{0};
    const Values one{1.0};
    EXPECT_EQ(refusal([&] { model.set_starts(Family::Constraint, first, one); }),
              "invalid argument: family 'constraint': holds no start");
    EXPECT_EQ(refusal([&] { model.set_multiplier_starts(Family::Objective, Indices{}, one); }),
              "invalid argument: family 'objective': holds no multiplier start");
    model.set_starts(Family::Variable, first, one);
    model.set_multiplier_starts(Family::Constraint, first, Values{2.0});
    EXPECT_TRUE(std::isnan(model.multiplier_start_of(Family::Variable, 0)));
    EXPECT_TRUE(std::isnan(model.start_of(Family::Constraint, 0)));
}
