#include "core/numbers.hpp"
#include "programs.hpp"
#include "setting.hpp"
#include "simplex/dual/stage.hpp"
#include "simplex/form/form.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace
{

using biyos::Real;
using biyos::simplex::Form;
using biyos::simplex::dual::Box;
using biyos::simplex::dual::box_of;
using biyos::simplex::dual::Stage;
using biyos::simplex::dual::stage_of;
using biyos::test::at_least;
using biyos::test::at_most;
using biyos::test::exactly;
using biyos::test::form_of;
using biyos::test::kAllowance;
using biyos::test::kUnbounded;
using biyos::test::Program;
using biyos::test::Setting;

using Reals = std::vector<Real>;

const Program kKinds{
    .variables = {{.cost = 1.0, .range = at_least(3.0), .column = {}},
                  {.cost = 1.0, .range = at_most(-2.0), .column = {}},
                  {.cost = 1.0, .range = kUnbounded, .column = {}}},
    .rows = {{.range = {.lower = -5.0, .upper = 7.0}, .constant = 4.0},
             {.range = exactly(6.0), .constant = -1.0}},
    .constant = 8.0,
};

}

TEST(StageTest, Box)
{
    const Form form = form_of(kKinds);
    const Setting setting;
    const Box box = box_of(form, setting.tolerances);
    const Stage stage = stage_of(box);
    EXPECT_EQ(stage.phase, 1);
    EXPECT_EQ(stage.objective, 0.0);
    EXPECT_EQ(stage.bounds.lower, Reals({0.0, -1.0, -1.0, 0.0, 0.0}));
    EXPECT_EQ(stage.bounds.upper, Reals({1.0, 0.0, 1.0, 0.0, 0.0}));
    EXPECT_EQ(stage.bounds.allowances.lower, Reals({0.0, kAllowance, kAllowance, 0.0, 0.0}));
    EXPECT_EQ(stage.bounds.allowances.upper, Reals({kAllowance, 0.0, kAllowance, 0.0, 0.0}));
    EXPECT_EQ(Reals(stage.constants.begin(), stage.constants.end()), Reals(2, 0.0));
}

TEST(StageTest, Form)
{
    const Form form = form_of(kKinds);
    const Stage stage = stage_of(form);
    EXPECT_EQ(stage.phase, 2);
    EXPECT_EQ(stage.objective, 8.0);
    EXPECT_EQ(&stage.bounds, &form.bounds);
    EXPECT_EQ(stage.constants.data(), form.constants.data());
}
