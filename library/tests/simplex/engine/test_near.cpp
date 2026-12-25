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
using biyos::test::kPositive;
using biyos::test::kUnbounded;
using biyos::test::Program;
using biyos::test::Runner;

using Start = std::vector<std::optional<Status>>;

constexpr Status kBasic = Status::Basic;
constexpr Status kLower = Status::Lower;
constexpr Status kUpper = Status::Upper;
constexpr std::nullopt_t kNone = std::nullopt;

struct Case
{
    Program program;
    Start start;
    Real threshold;
};

Program edge(const std::vector<biyos::test::Column> &columns, Real first, Real second)
{
    return {.variables = {{.cost = 0.0, .range = kUnbounded, .column = columns[0]},
                          {.cost = 0.0, .range = kPositive, .column = columns[1]},
                          {.cost = -1.0, .range = kPositive, .column = columns[2]}},
            .rows = {{.range = exactly(first)}, {.range = exactly(second)}}};
}

const Program kDrifting = edge({{{0, 2.676711044674184}, {1, 2.232981806967936}},
                                {{0, 2.9756190973814567}, {1, 2.4823386604019144}},
                                {{0, -2.586628433663411}, {1, -2.1578325554596507}}},
                               2.291343182893515,
                               1.9114979374040069);

const Program kCreeping = edge({{{0, 1.5460450168436655}, {1, 0.781723808615946}},
                                {{0, 2.464417636625505}, {1, 1.246078813963818}},
                                {{0, -0.9371653254483514}, {1, -0.4738571254593475}}},
                               1.6646087601062836,
                               0.8416729691754727);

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

const Case kEmpty{
    .program = {.variables = {{.cost = 2.0,
                               .range = at_least(-1.0),
                               .column = {{0, -1.254058203448833}, {1, -0.37621746103464987}}},
                              {.cost = 2.0,
                               .range = at_most(3.0),
                               .column = {{0, 9.915173449060533e-12}, {1, 2.9745520347181597e-12}}},
                              {.cost = -1.0, .range = {.lower = 0.0, .upper = 3.0}, .column = {}},
                              {.cost = 4.0,
                               .range = at_most(3.0),
                               .column = {{0, -0.7020052809428092}, {1, -0.21060158428284276}}}},
                .rows = {{.range = exactly(-3.851957639349849), .constant = -3.0},
                         {.range = exactly(-0.2555972918049547)}}},
    .start = {kUpper, kLower, kUpper, kLower, kUpper, kUpper},
    .threshold = 0.5,
};

const Case kTwin{
    .program = {.variables = {{.cost = -4.0,
                               .range = kUnbounded,
                               .column = {{0, 0.2591776594044374},
                                          {1, 0.8639255313481247},
                                          {2, 0.8639255313481247}}},
                              {.cost = 0.0,
                               .range = {.lower = -1.0, .upper = 1.0},
                               .column = {{0, 0.25917765941198045},
                                          {1, 0.8639255313732682},
                                          {2, 0.8639255313732682},
                                          {3, -1.1869356269005724e-11}}},
                              {.cost = 0.0, .range = at_most(2.0), .column = {}},
                              {.cost = -2.0, .range = exactly(1.0), .column = {}},
                              {.cost = 3.0,
                               .range = at_least(2.0),
                               .column = {{0, -0.31118815726419713},
                                          {1, -1.0372938575473238},
                                          {2, -1.0372938575473238}}}},
                .rows = {{.range = at_least(-2.8815539739252887)},
                         {.range = exactly(-2.938513246417629)},
                         {.range = {.lower = -3.938513246417629, .upper = 0.0614867535823711}},
                         {.range = kUnbounded}}},
    .start = {kNone, kNone, kNone, kNone, kNone, kBasic, kBasic, kNone, kUpper},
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

const Case kFlat{
    .program = {.variables = {{.cost = 2.0,
                               .range = kUnbounded,
                               .column = {{0, -0.5236380783909493},
                                          {1, -0.15709142351728494},
                                          {2, 1.1848320155481944}}},
                              {.cost = 2.0,
                               .range = {.lower = 3.0, .upper = 6.0},
                               .column = {{0, -1.7726028497784903},
                                          {1, -0.5317808549335475},
                                          {2, 1.1024444398884123}}},
                              {.cost = 2.0,
                               .range = at_least(-3.0),
                               .column = {{0, -1.772602849778484},
                                          {1, -0.5317808549335457},
                                          {2, 1.1024444398884055}}},
                              {.cost = 2.0,
                               .range = exactly(0.0),
                               .column = {{0, 0.32979372636134885},
                                          {1, 0.09893811790840465},
                                          {2, -0.18256605936616488}}}},
                .rows = {{.range = exactly(1.5709142351728294)},
                         {.range = {.lower = -2.528725729448151, .upper = 2.471274270551849}},
                         {.range = kUnbounded}}},
    .start = Start(7, kNone),
    .threshold = 0.5,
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

TEST(NearTest, Direction)
{
    for (Program program : {kDrifting, kCreeping})
    {
        EXPECT_NE(Runner().solve(program).ending, Ending::DualInfeasible);
        program.allowance = 0.0;
        EXPECT_NE(Runner().solve(program).ending, Ending::DualInfeasible);
    }
}

TEST(NearTest, Ray)
{
    EXPECT_NE(ending_of(kRemote, 1e-6), Ending::Infeasible);
    EXPECT_NE(ending_of(kHuge, 1e-6), Ending::Infeasible);
}

TEST(NearTest, Start)
{
    EXPECT_NE(ending_of(kEmpty, 0.0), Ending::DualInfeasible);
    EXPECT_NE(ending_of(kTwin, 0.0), Ending::DualInfeasible);
    EXPECT_NE(ending_of(kFlat, 1e-6), Ending::DualInfeasible);
}
