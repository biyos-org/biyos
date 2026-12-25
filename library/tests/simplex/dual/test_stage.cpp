#include "core/numbers.hpp"
#include "programs.hpp"
#include "simplex/dual/stage.hpp"
#include "simplex/form/form.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace
{

using biyos::Real;
using biyos::simplex::Form;
using biyos::simplex::dual::Stage;
using biyos::simplex::dual::stage_of;
using biyos::test::at_least;
using biyos::test::at_most;
using biyos::test::exactly;
using biyos::test::form_of;
using biyos::test::kUnbounded;
using biyos::test::Program;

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

TEST(StageTest, Form)
{
    const Form form = form_of(kKinds);
    const Stage stage = stage_of(form);
    EXPECT_EQ(stage.objective, 8.0);
    EXPECT_EQ(&stage.bounds, &form.bounds);
    EXPECT_EQ(stage.constants.data(), form.constants.data());
}
