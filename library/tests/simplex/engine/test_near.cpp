#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "core/options/options.hpp"
#include "programs.hpp"
#include "runner.hpp"
#include "simplex/basis/repair.hpp"
#include "simplex/engine.hpp"
#include "simplex/form/form.hpp"
#include "simplex/outcome.hpp"

#include <gtest/gtest.h>

#include <optional>
#include <vector>

namespace
{

using biyos::Option;
using biyos::Real;
using biyos::basis::Status;
using biyos::simplex::Ending;
using biyos::simplex::fitted;
using biyos::simplex::Form;
using biyos::test::at_least;
using biyos::test::at_most;
using biyos::test::exactly;
using biyos::test::form_of;
using biyos::test::kUnbounded;
using biyos::test::Program;
using biyos::test::Runner;

using Start = std::vector<std::optional<Status>>;

constexpr Status kBasic = Status::Basic;
constexpr Status kLower = Status::Lower;
constexpr std::nullopt_t kNone = std::nullopt;

struct Case
{
    Program program;
    Start start;
    Real threshold;
};

const Case kRemote{
    .program = {.variables = {{.cost = 0.0,
                               .range = kUnbounded,
                               .column = {{0, 1.3722923515430605},
                                          {1, -3.7529467448123492},
                                          {2, -1.9493273009485186}}},
                              {.cost = 0.0,
                               .range = kUnbounded,
                               .column = {{0, 1.3120127081650752},
                                          {1, -3.5880938914954243},
                                          {2, -1.8637006748701856}}}},
                .rows = {{.range = at_least(0.0)},
                         {.range = exactly(-1.9253522359822344)},
                         {.range = exactly(-1.0)}}},
    .start = {kBasic, kBasic, kLower, kBasic, kLower},
    .threshold = 1e-2,
};

const Case kHuge{
    .program = {.variables = {{.cost = -4.0,
                               .range = kUnbounded,
                               .column = {{1, -1.0475592296496945}, {2, 1.5517430562201913}}},
                              {.cost = 3.0, .range = at_least(2.0), .column = {}},
                              {.cost = 3.0,
                               .range = kUnbounded,
                               .column = {{0, -1.4118617458398681},
                                          {1, -0.04599381922198207},
                                          {3, 1.4118617458411522}}},
                              {.cost = 4.0,
                               .range = kUnbounded,
                               .column = {{0, -1.4118617458398681},
                                          {1, -0.045993819221940235},
                                          {3, 1.4118617458398681}}}},
                .rows = {{.range = at_most(-3.2355852375196044)},
                         {.range = exactly(-2.2340999169652513)},
                         {.range = {.lower = 5.1034861124403825, .upper = 9.103486112440383},
                          .constant = -1.0},
                         {.range = exactly(4.235585237520889)}},
                .allowance = 0.0},
    .start = {kBasic, kNone, kBasic, kBasic, kNone, kNone, kBasic, kBasic},
    .threshold = 0.1,
};

Ending ending_of(const Case &made, Real slack)
{
    Runner runner;
    runner.env().options().set_double(Option::ComplAbs, slack);
    runner.env().options().set_double(Option::ComplRel, slack);
    const Form form = form_of(made.program);
    const auto basis = fitted(form.bounds, form.m(), {.statuses = made.start});
    return runner.solve(form, basis, {.threshold = made.threshold}).ending;
}

}

TEST(NearTest, Ray)
{
    EXPECT_NE(ending_of(kRemote, 1e-6), Ending::Infeasible);
    EXPECT_NE(ending_of(kHuge, 1e-6), Ending::Infeasible);
}
