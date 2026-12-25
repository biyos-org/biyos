#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "programs.hpp"
#include "simplex/dual/ray.hpp"
#include "simplex/dual/stage.hpp"
#include "simplex/form/column.hpp"
#include "simplex/form/form.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <vector>

namespace
{

using biyos::Noisy;
using biyos::Real;
using biyos::to_index;
using biyos::simplex::dot_column;
using biyos::simplex::Form;
using biyos::simplex::dual::proves;
using biyos::simplex::dual::stage_of;
using biyos::test::at_least;
using biyos::test::at_most;
using biyos::test::certifies;
using biyos::test::form_of;
using biyos::test::kAllowance;
using biyos::test::kPositive;
using biyos::test::Program;

using Reals = std::vector<Real>;
using Noisies = std::vector<Noisy>;

const Reals kExact{0.0, 0.0};
const Reals kCrossing{1.0, -1.0};

Program crossed(Real least, Real most)
{
    return {.variables = {{.cost = 0.0, .range = kPositive, .column = {{0, 1.0}, {1, 1.0}}},
                          {.cost = 0.0, .range = kPositive, .column = {{0, 1.0}, {1, 2.0}}}},
            .rows = {{.range = at_least(least)}, {.range = at_most(most)}}};
}

Noisies weights_of(const Form &form, const Reals &slips)
{
    Noisies weights(form.bounds.lower.size());
    for (std::size_t j = 1; j < weights.size(); ++j)
    {
        weights[j] = dot_column(form.columns, to_index(j), kCrossing).audited();
        weights[j].noise += dot_column(form.columns, to_index(j), slips).magnitude;
    }
    return weights;
}

bool proven(const Program &program, const Reals &slips)
{
    const Form form = form_of(program);
    return proves(stage_of(form), weights_of(form, slips));
}

}

TEST(RayTest, Proof)
{
    EXPECT_TRUE(certifies(crossed(2.0, 1.0), kCrossing));
    EXPECT_TRUE(proven(crossed(2.0, 1.0), kExact));
    EXPECT_FALSE(proven(crossed(1.0, 2.0), kExact));
}

TEST(RayTest, Constants)
{
    Program program = crossed(2.0, 3.0);
    EXPECT_FALSE(proven(program, kExact));
    program.rows[1].constant = 1.5;
    program.variables[1].column = {};
    EXPECT_TRUE(proven(program, {0.0, 0.25}));
    EXPECT_FALSE(proven(program, {0.0, 0.5}));
}

TEST(RayTest, Allowed)
{
    EXPECT_FALSE(proven(crossed(1.0 + 2.9 * kAllowance, 1.0), kExact));
    EXPECT_TRUE(proven(crossed(1.0 + 3.1 * kAllowance, 1.0), kExact));
}

TEST(RayTest, Endless)
{
    Program program = crossed(2.0, 1.0);
    program.variables[1].column = {{0, 1.0}, {1, 1.0 - 1e-12}};
    EXPECT_FALSE(proven(program, kExact));
    EXPECT_FALSE(proven(program, {0.0, 1e-11}));
    program.variables[1].column = {{0, 1.0}, {1, 1.0}};
    EXPECT_TRUE(proven(program, kExact));
    EXPECT_FALSE(proven(program, {0.0, 1e-11}));
    program.variables[1].column = {};
    EXPECT_TRUE(proven(program, {1e-11, 1e-11}));
}

TEST(RayTest, Farther)
{
    Program program = crossed(2.0, 1.0);
    program.variables[1].column = {{0, 1.0}, {1, 1.0 + 1e-12}};
    program.variables[1].range.upper = 1e12;
    EXPECT_TRUE(proven(program, kExact));
    EXPECT_FALSE(proven(program, {0.0, 1e-11}));
    program.variables[1].range.upper = 1.0;
    EXPECT_TRUE(proven(program, {0.0, 1e-11}));
}
