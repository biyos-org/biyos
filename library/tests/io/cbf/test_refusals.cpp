#include "conic.hpp"
#include "rewriting.hpp"
#include "sample.hpp"

#include "core/numbers.hpp"
#include "model/model.hpp"

#include <gtest/gtest.h>

#include <vector>

using biyos::ConeKind;
using biyos::Constraint;
using biyos::default_objective;
using biyos::Index;
using biyos::Model;
using biyos::VariableKind;
using biyos::test::built;
using biyos::test::cbf_refusal;
using biyos::test::Parts;
using biyos::test::sample;

namespace
{

Parts writable()
{
    const Parts full = sample();
    Parts parts = full;
    parts.quadratic = {.functions = {}, .starts = {0}, .terms = {}};
    parts.expressions = {};
    parts.objectives = {full.objectives[0]};
    parts.objectives[0].weight = 1.0;
    parts.objective_names = {};
    parts.indicators = {};
    parts.special_ordered_sets = {.kinds = {}, .starts = {0}, .members = {}};
    parts.complements = {};
    parts.indicator_names = {};
    parts.special_ordered_set_names = {};
    parts.complement_names = {};
    return parts;
}

Parts shifted(biyos::Real constant, biyos::Real lower)
{
    Parts parts = writable();
    parts.constants[1] = constant;
    parts.constraints = {Constraint{.function = 1, .lower = lower, .upper = biyos::test::kFree}};
    parts.constraint_names = {};
    return parts;
}

}

TEST(CbfTest, Writable)
{
    EXPECT_EQ(cbf_refusal(built(writable())), "");
}

TEST(CbfTest, SecondObjective)
{
    Parts parts = writable();
    parts.objectives.push_back(default_objective(0, 1));
    EXPECT_EQ(cbf_refusal(built(parts)),
              "unsupported: objective 1: CBF cannot hold a second objective");
}

TEST(CbfTest, Weight)
{
    Parts parts = writable();
    parts.objectives[0].weight = 2.0;
    EXPECT_EQ(cbf_refusal(built(parts)),
              "unsupported: objective 0: CBF cannot hold a weight other than 1, here 2");
}

TEST(CbfTest, Quadratic)
{
    Parts parts = writable();
    parts.quadratic = sample().quadratic;
    EXPECT_EQ(cbf_refusal(built(parts)),
              "unsupported: function 2: CBF cannot hold quadratic terms");
}

TEST(CbfTest, Expression)
{
    Parts parts = writable();
    parts.expressions = sample().expressions;
    EXPECT_EQ(cbf_refusal(built(parts)), "unsupported: function 2: CBF cannot hold an expression");
}

TEST(CbfTest, Callback)
{
    Model model = built(writable());
    model.add_callback(std::vector<Index>{1}, nullptr);
    EXPECT_EQ(cbf_refusal(model), "unsupported: callback 0: CBF cannot hold callbacks");
}

TEST(CbfTest, Records)
{
    const Parts full = sample();
    Parts indicators = writable();
    indicators.indicators = full.indicators;
    EXPECT_EQ(cbf_refusal(built(indicators)),
              "unsupported: indicator 0: CBF cannot hold indicators");
    Parts sets = writable();
    sets.special_ordered_sets = full.special_ordered_sets;
    EXPECT_EQ(cbf_refusal(built(sets)), "unsupported: set 0: CBF cannot hold special ordered sets");
    Parts complements = writable();
    complements.complements = full.complements;
    EXPECT_EQ(cbf_refusal(built(complements)),
              "unsupported: complement 0: CBF cannot hold complements");
}

TEST(CbfTest, Kinds)
{
    Parts parts = writable();
    parts.variables[2] = {.kind = VariableKind::SemiContinuous, .lower = 1.0, .upper = 2.0};
    EXPECT_EQ(cbf_refusal(built(parts)),
              "unsupported: variable 2: CBF cannot hold a semi-continuous variable");
    parts.variables[2].kind = VariableKind::SemiInteger;
    EXPECT_EQ(cbf_refusal(built(parts)),
              "unsupported: variable 2: CBF cannot hold a semi-integer variable");
}

TEST(CbfTest, Matrix)
{
    Parts parts = writable();
    parts.cones.kinds.push_back(ConeKind::Semidefinite);
    parts.cones.starts.push_back(8);
    parts.cones.functions.insert(parts.cones.functions.end(), {0, 1, 2});
    parts.cones.parameter_starts.push_back(2);
    EXPECT_EQ(cbf_refusal(built(parts)),
              "unsupported: cone 2: CBF cannot hold a semidefinite cone");
}

TEST(CbfTest, Shifts)
{
    EXPECT_EQ(cbf_refusal(built(shifted(1.0, -3.0))), "");
    EXPECT_EQ(cbf_refusal(built(shifted(1e308, -1e308))),
              "unsupported: constraint 0: CBF cannot hold a bound that overflows the constant");
    EXPECT_EQ(cbf_refusal(built(shifted(1.0, 1e-20))),
              "unsupported: constraint 0: CBF cannot hold a bound the constant cannot take "
              "exactly");
}
