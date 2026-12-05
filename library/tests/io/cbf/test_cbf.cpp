#include "conic.hpp"
#include "examples.hpp"
#include "sample.hpp"

#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "model/compare/compare.hpp"
#include "model/model.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

using biyos::ConeKind;
using biyos::Constraint;
using biyos::difference;
using biyos::EventLevel;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Variable;
using biyos::VariableKind;
using biyos::test::blank;
using biyos::test::built;
using biyos::test::free_variable;
using biyos::test::goal;
using biyos::test::heard_in;
using biyos::test::kExponentialCbfFile;
using biyos::test::kFree;
using biyos::test::kMixedCbfFile;
using biyos::test::kPowerCbfFile;
using biyos::test::kSequenceCbfFile;
using biyos::test::lines_of;
using biyos::test::nonnegative;
using biyos::test::Parts;
using biyos::test::read_cbf_sample;

namespace
{

Parts exponential()
{
    Parts parts = blank();
    parts.variables.assign(4, free_variable());
    parts.constants = {0.0, 5.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0};
    parts.starts = {0, 3, 3, 4, 5, 6, 6, 7, 9};
    parts.terms = {{0, 1.0},
                   {1, 2.0},
                   {2, -1.0},
                   {0, 1.0},
                   {1, 1.0},
                   {2, 1.0},
                   {3, 1.0},
                   {0, 1.0},
                   {3, -1.0}};
    parts.constraints = {Constraint{.function = 0, .lower = 0.0, .upper = 0.0}};
    parts.objectives = {goal(7, ObjectiveSense::Minimize)};
    parts.cones.kinds = {ConeKind::SecondOrder, ConeKind::Exponential};
    parts.cones.starts = {0, 3, 6};
    parts.cones.functions = {1, 2, 3, 4, 5, 6};
    parts.cones.parameter_starts = {0, 0, 0};
    return parts;
}

Parts power()
{
    Parts parts = blank();
    parts.variables.assign(3, free_variable());
    parts.constants = {1.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0};
    parts.starts = {0, 0, 1, 3, 3, 4, 6, 7, 8, 9, 10};
    parts.terms = {{0, 1.0},
                   {0, 1.0},
                   {1, 1.0},
                   {1, 1.0},
                   {0, 1.0},
                   {1, 1.0},
                   {2, 1.0},
                   {0, 1.0},
                   {1, 1.0},
                   {2, 1.0}};
    parts.objectives = {goal(6, ObjectiveSense::Maximize)};
    parts.cones.kinds = {ConeKind::Power, ConeKind::Power, ConeKind::Power};
    parts.cones.starts = {0, 3, 6, 9};
    parts.cones.functions = {7, 8, 9, 0, 1, 2, 3, 4, 5};
    parts.cones.parameter_starts = {0, 2, 4, 6};
    parts.cones.parameters = {1.0, 1.0, 8.0, 1.0, 8.0, 1.0};
    return parts;
}

Parts sequence()
{
    Parts parts = blank();
    parts.variables.assign(2, nonnegative());
    parts.constants = {-250.0, 4.0, 0.0};
    parts.starts = {0, 2, 4, 6};
    parts.terms = {{0, 50.0}, {1, 31.0}, {0, 3.0}, {1, -2.0}, {0, 1.0}, {1, 0.64}};
    parts.constraints = {
        Constraint{.function = 0, .lower = -kFree, .upper = 0.0},
        Constraint{.function = 1, .lower = 0.0, .upper = kFree},
    };
    parts.objectives = {goal(2, ObjectiveSense::Maximize)};
    return parts;
}

Parts mixed()
{
    Parts parts = blank();
    parts.variables = {
        Variable{.kind = VariableKind::Integer, .lower = 0.0, .upper = 0.0},
        free_variable(),
        free_variable(),
        free_variable(),
        nonnegative(),
        nonnegative(VariableKind::Integer),
    };
    parts.constants = {0.0, 0.0, 0.0, 2.0, 0.0, 0.0, -1.5, 0.0, 0.0, 0.0};
    parts.starts = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
    parts.terms = {{1, 1.0},
                   {4, 1.0},
                   {5, -1.0},
                   {0, 1.0},
                   {4, 1.0},
                   {5, 1.0},
                   {4, 2.5},
                   {1, 1.0},
                   {2, 1.0},
                   {3, 1.0}};
    parts.constraints = {Constraint{.function = 0, .lower = -kFree, .upper = kFree}};
    parts.objectives = {goal(6, ObjectiveSense::Minimize)};
    parts.cones.kinds = {ConeKind::Rotated, ConeKind::DualExponential, ConeKind::DualPower};
    parts.cones.starts = {0, 3, 6, 8};
    parts.cones.functions = {7, 8, 9, 1, 2, 3, 4, 5};
    parts.cones.parameter_starts = {0, 0, 0, 2};
    parts.cones.parameters = {0.25, 0.75};
    return parts;
}

std::string with_returns(std::string_view text)
{
    std::string changed;
    for (const char c : text)
    {
        changed += c == '\n' ? std::string(" \t\r\n") : std::string(1, c);
    }
    return changed;
}

}

TEST(CbfTest, Exponential)
{
    EXPECT_EQ(difference(read_cbf_sample(kExponentialCbfFile), built(exponential())), "");
}

TEST(CbfTest, Power)
{
    EXPECT_EQ(difference(read_cbf_sample(kPowerCbfFile), built(power())), "");
}

TEST(CbfTest, Sequence)
{
    EXPECT_EQ(difference(read_cbf_sample(kSequenceCbfFile), built(sequence())), "");
}

TEST(CbfTest, Mixed)
{
    EXPECT_EQ(difference(read_cbf_sample(kMixedCbfFile), built(mixed())), "");
}

TEST(CbfTest, Change)
{
    const std::vector<std::string> heard = heard_in(kSequenceCbfFile, EventLevel::Info);
    EXPECT_EQ(
        heard,
        std::vector<std::string>{"file 't.cbf' line 34: the instances from CHANGE on are skipped"});
}

TEST(CbfTest, Returns)
{
    const Model model = read_cbf_sample(with_returns(kExponentialCbfFile));
    EXPECT_EQ(difference(model, built(exponential())), "");
}

TEST(CbfTest, Smallest)
{
    Parts parts = blank();
    parts.constants = {0.0};
    parts.starts = {0, 0};
    parts.objectives = {goal(0, ObjectiveSense::Minimize)};
    const Model model = read_cbf_sample(lines_of({"VER", "1", "OBJSENSE", "MIN"}));
    EXPECT_EQ(difference(model, built(parts)), "");
}

TEST(CbfTest, Silent)
{
    EXPECT_TRUE(heard_in(kMixedCbfFile, EventLevel::Info).empty());
}

TEST(CbfTest, Plus)
{
    const Model model =
        read_cbf_sample(lines_of({"VER", "+3", "OBJSENSE", "MIN", "VAR", "+3 1", "F +3"}));
    EXPECT_EQ(model.n_variables(), 3);
}
