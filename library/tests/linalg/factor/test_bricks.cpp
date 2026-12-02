#include "environment.hpp"
#include "solvers.hpp"

#include <gtest/gtest.h>

namespace
{

using biyos::test::linalg_env;
using biyos::test::solver_name;
using biyos::test::solvers_in;
using biyos::test::SolverTest;

}

INSTANTIATE_TEST_SUITE_P(Bricks,
                         SolverTest,
                         testing::ValuesIn(solvers_in(linalg_env)),
                         solver_name);
