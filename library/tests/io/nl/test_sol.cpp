#include "building.hpp"
#include "loading.hpp"
#include "written.hpp"

#include "core/env/error.hpp"
#include "core/env/status.hpp"
#include "core/env/version.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/options/text.hpp"
#include "core/text/text.hpp"
#include "expr/forms/terms.hpp"
#include "expr/graph/node.hpp"
#include "io/nl/sol/codes.hpp"
#include "io/nl/sol/sol.hpp"
#include "model/model.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <limits>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

using biyos::Claim;
using biyos::Complement;
using biyos::Constraint;
using biyos::dotted;
using biyos::Error;
using biyos::ErrorKind;
using biyos::identical;
using biyos::Index;
using biyos::LinearTerm;
using biyos::Model;
using biyos::Objective;
using biyos::ObjectiveSense;
using biyos::Offset;
using biyos::Operator;
using biyos::Real;
using biyos::TerminationStatus;
using biyos::text_of;
using biyos::to_size;
using biyos::Variable;
using biyos::version;
using biyos::nl::code_of;
using biyos::nl::Sol;
using biyos::nl::Solution;
using biyos::test::nl::add_goal;
using biyos::test::nl::compare_of;
using biyos::test::nl::continuous;
using biyos::test::nl::first_line;
using biyos::test::nl::kInfinity;
using biyos::test::nl::printed;
using biyos::test::nl::read_sample;
using biyos::test::nl::refusal;
using biyos::test::nl::reread;
using biyos::test::nl::square_of;

namespace
{

struct Coded
{
    TerminationStatus termination;
    int code;
};

constexpr std::array kCodes{
    Coded{.termination = TerminationStatus::Optimal, .code = 0},
    Coded{.termination = TerminationStatus::LocallySolved, .code = 1},
    Coded{.termination = TerminationStatus::AlmostLocallySolved, .code = 100},
    Coded{.termination = TerminationStatus::Infeasible, .code = 200},
    Coded{.termination = TerminationStatus::LocallyInfeasible, .code = 201},
    Coded{.termination = TerminationStatus::Unbounded, .code = 300},
    Coded{.termination = TerminationStatus::IterationLimit, .code = 400},
    Coded{.termination = TerminationStatus::TimeLimit, .code = 401},
    Coded{.termination = TerminationStatus::CpuTimeLimit, .code = 402},
    Coded{.termination = TerminationStatus::EvaluationLimit, .code = 403},
    Coded{.termination = TerminationStatus::UserStop, .code = 404},
    Coded{.termination = TerminationStatus::NodeLimit, .code = 405},
    Coded{.termination = TerminationStatus::SlowProgress, .code = 500},
    Coded{.termination = TerminationStatus::NumericalTrouble, .code = 501},
    Coded{.termination = TerminationStatus::NotSolved, .code = 502},
};

constexpr std::string_view kOptions = "\n\nOptions\n3\n1\n1\n0\n";

constexpr std::string_view kAmplNlFile = R"(g3 1 1 0
 3 2 1 0 0
 1 1
 0 0
 2 1 1
 0 0 0 1
 0 0 0 0 0
 4 2
 0 0
 0 0 0 0 0
C0
o2
v0
v1
C1
n0
O0 0
o5
v0
n2
r
2 0
1 1
b
3
3
3
k2
1
3
J0 2
0 0
1 0
J1 2
1 1
2 1
G0 2
0 0
2 1
)";

constexpr std::string_view kDefinedNlFile = R"(g3 1 1 0
 2 1 1 0 0
 1 0
 0 0
 2 0 0
 0 0 0 1
 0 0 0 0 0
 2 2
 0 0
 0 0 0 1 0
V2 1 1
0 1
o5
v1
n2
C0
v2
O0 0
n0
r
1 4
b
3
3
k1
1
J0 2
0 0
1 0
G0 2
0 1
1 1
)";

constexpr std::string_view kConditionNlFile = R"(g3 1 1 0
 2 2 1 0 1 0
 1 0
 0 0
 1 0 0
 0 0 0 1
 0 0 0 0 0
 1 1
 0 0
 0 0 0 0 0
C0
o28
v0
n0
C1
n0
O0 0
n0
r
4 1
1 4
b
0 0 3
0 0 3
k1
1
J1 2
0 1
1 1
G0 1
1 1
)";

constexpr std::string_view kSolved = "optimal; claim global; objective 1.5";
constexpr std::array kPoint{0.5, 2.0};
constexpr std::array kRows{3.0, -0.25};

std::string line_of(std::string_view message)
{
    return "biyos " + dotted(version()) + ": " + std::string(message);
}

std::string head_of(std::string_view message)
{
    return line_of(message) + std::string(kOptions);
}

std::string sol_of(const Model &model, const Solution &solution)
{
    std::ostringstream output;
    Sol(model, solution).print(output);
    return output.str();
}

Error error_of(const Model &model, const Solution &solution)
{
    try
    {
        static_cast<void>(Sol(model, solution));
    }
    catch (const Error &error)
    {
        return error;
    }
    return Error(ErrorKind::Internal, "", "no error");
}

Solution solution_of(std::span<const Real> x, std::span<const Real> rows)
{
    return {.termination = TerminationStatus::Optimal,
            .claim = Claim::Global,
            .objective = 1.5,
            .x = x,
            .rows = rows};
}

template <typename Record> std::size_t match(std::span<const Record> records, const Record &found)
{
    std::size_t k = 0;
    while (k < records.size() &&
           !(identical(records[k].lower, found.lower) && identical(records[k].upper, found.upper)))
    {
        ++k;
    }
    return k;
}

template <typename Record>
std::string matched(std::span<const Record> records,
                    std::span<const Record> back,
                    std::span<const Real> values)
{
    std::string text;
    for (const Record &found : back)
    {
        text += text_of(values[match(records, found)]) + "\n";
    }
    return text;
}

Model mixed(ObjectiveSense sense)
{
    Model model;
    model.add_variables(std::vector{continuous(0.0, kInfinity), continuous(-kInfinity, kInfinity)});
    model.add_functions(std::vector{0.0, 0.0, 0.0},
                        std::vector<Offset>{0, 2, 2, 3},
                        {
                            LinearTerm{.variable = 0, .coefficient = 1.0},
                            LinearTerm{.variable = 1, .coefficient = 1.0},
                            LinearTerm{.variable = 0, .coefficient = 1.0},
                        });
    const std::array functions{Index{1}, Index{2}};
    const std::array roots{square_of(model, model.add_variable_node(1)),
                           square_of(model, model.add_variable_node(1))};
    model.attach_expressions(functions, roots);
    model.add_constraints(std::vector{
        Constraint{.function = 0, .lower = 1.0, .upper = kInfinity},
        Constraint{.function = 1, .lower = -kInfinity, .upper = 4.0},
    });
    add_goal(model, 2, sense);
    return model;
}

Model logical()
{
    Model model;
    model.add_variables(std::vector{continuous(-kInfinity, kInfinity)});
    model.add_functions(std::vector{0.0, 0.0},
                        std::vector<Offset>{0, 0, 1},
                        {LinearTerm{.variable = 0, .coefficient = 1.0}});
    const Offset root = compare_of(model, Operator::GreaterEqual, model.add_variable_node(0), 1.0);
    const Index function = 0;
    model.attach_expressions(std::span(&function, 1), std::span(&root, 1));
    model.add_constraints(std::vector{
        Constraint{.function = 0, .lower = 1.0, .upper = 1.0},
        Constraint{.function = 1, .lower = 0.0, .upper = kInfinity},
    });
    return model;
}

Model ranged()
{
    Model model;
    model.add_variables(std::vector{continuous(-kInfinity, kInfinity), continuous(0.0, 1.0)});
    model.add_functions(std::vector{0.0},
                        std::vector<Offset>{0, 1},
                        {LinearTerm{.variable = 1, .coefficient = 1.0}});
    const Offset root = compare_of(model, Operator::GreaterEqual, model.add_variable_node(0), 1.0);
    const Index function = 0;
    model.attach_expressions(std::span(&function, 1), std::span(&root, 1));
    model.add_constraints(std::vector{Constraint{.function = 0, .lower = 0.0, .upper = 2.0}});
    return model;
}

std::string ampl_sol(std::string_view first)
{
    const std::array x{1.0, 2.0, 3.0};
    const std::array rows{10.0, 20.0};
    return sol_of(read_sample(first_line(first, kAmplNlFile)), solution_of(x, rows));
}

}

TEST(SolTest, Codes)
{
    for (const Coded &coded : kCodes)
    {
        EXPECT_EQ(code_of(coded.termination), coded.code) << name_of(coded.termination);
    }
}

TEST(SolTest, Layout)
{
    const std::string wanted = head_of(kSolved) + "2\n2\n2\n2\n-0.25\n3\n2\n0.5\nobjno 0 0\n";
    EXPECT_EQ(sol_of(mixed(ObjectiveSense::Minimize), solution_of(kPoint, kRows)), wanted);
}

TEST(SolTest, WriterOrder)
{
    const Model model = mixed(ObjectiveSense::Minimize);
    const Model back = reread(model);
    const std::string duals = matched(model.constraints(0, model.n_constraints()),
                                      back.constraints(0, back.n_constraints()),
                                      std::span<const Real>(kRows));
    const std::string primals = matched(model.variables(0, model.n_variables()),
                                        back.variables(0, back.n_variables()),
                                        std::span<const Real>(kPoint));
    const std::string wanted = head_of(kSolved) + "2\n2\n2\n2\n" + duals + primals + "objno 0 0\n";
    EXPECT_EQ(sol_of(model, solution_of(kPoint, kRows)), wanted);
}

TEST(SolTest, Maximize)
{
    Solution solution = solution_of(kPoint, kRows);
    solution.termination = TerminationStatus::LocallySolved;
    solution.claim = Claim::Local;
    const std::string wanted = head_of("locally solved; claim local; objective 1.5") +
                               "2\n2\n2\n2\n0.25\n-3\n2\n0.5\nobjno 0 1\n";
    EXPECT_EQ(sol_of(mixed(ObjectiveSense::Maximize), solution), wanted);
}

TEST(SolTest, AmplOrder)
{
    const Model model = read_sample(kAmplNlFile);
    const std::array x{1.0, 2.0, 3.0};
    const std::array rows{10.0, 20.0};
    const std::string wanted = head_of(kSolved) + "2\n2\n3\n3\n10\n20\n1\n2\n3\nobjno 0 0\n";
    EXPECT_EQ(sol_of(model, solution_of(x, rows)), wanted);
    const Model defined = read_sample(kDefinedNlFile);
    const std::array point{1.0, 2.0};
    const std::array row{10.0};
    EXPECT_EQ(sol_of(defined, solution_of(point, row)),
              head_of(kSolved) + "1\n1\n2\n2\n10\n1\n2\nobjno 0 0\n");
}

TEST(SolTest, Edited)
{
    Model model = read_sample(kDefinedNlFile);
    model.add_variables(std::vector{continuous(0.0, 1.0)});
    const std::array x{1.0, 2.0, 3.0};
    const std::array rows{10.0};
    const std::string wanted = head_of(kSolved) + "1\n1\n3\n3\n10\n2\n1\n3\nobjno 0 0\n";
    EXPECT_EQ(sol_of(model, solution_of(x, rows)), wanted);
}

TEST(SolTest, Options)
{
    const std::string counts = "2\n2\n3\n3\n";
    const std::string values = "10\n20\n1\n2\n3\nobjno 0 0\n";
    const std::string head = line_of(kSolved) + "\n\n";
    EXPECT_EQ(ampl_sol("g3 0 1 0"), head + "Options\n3\n0\n1\n0\n" + counts + values);
    EXPECT_EQ(ampl_sol("g3 1 3 0 0.25"),
              head + "Options\n5\n1\n3\n0\n" + counts + "0.25\n" + values);
    EXPECT_EQ(ampl_sol("g"), head + values);
}

TEST(SolTest, NonFinite)
{
    const std::array x{kInfinity, std::numeric_limits<Real>::quiet_NaN()};
    const std::array rows{-kInfinity, 1.0};
    Solution solution = solution_of(x, rows);
    solution.objective = -kInfinity;
    const std::string wanted = head_of("optimal; claim global; objective -Infinity") +
                               "2\n2\n2\n2\n1\n-Infinity\nNaN\nInfinity\nobjno 0 0\n";
    EXPECT_EQ(sol_of(mixed(ObjectiveSense::Minimize), solution), wanted);
}

TEST(SolTest, Logical)
{
    const std::array x{2.0};
    const std::array rows{7.0, 5.0};
    const std::string wanted = head_of("optimal; claim global") + "1\n1\n1\n1\n5\n2\nobjno 0 0\n";
    EXPECT_EQ(sol_of(logical(), solution_of(x, rows)), wanted);
}

TEST(SolTest, LogicalFile)
{
    const Model model = logical();
    const Model back = reread(model);
    const std::array x{2.0};
    const std::array rows{7.0, 5.0};
    const std::array back_rows{5.0, 7.0};
    EXPECT_NE(printed(model).find("\nL0\n"), std::string::npos);
    EXPECT_EQ(sol_of(back, solution_of(x, back_rows)), sol_of(model, solution_of(x, rows)));
}

TEST(SolTest, Condition)
{
    const std::array x{1.0, 0.5};
    const std::array rows{4.0};
    const std::string wanted =
        head_of("optimal; claim global") + "1\n1\n2\n2\n4\n1\n0.5\nobjno 0 0\n";
    EXPECT_EQ(sol_of(ranged(), solution_of(x, rows)), wanted);
}

TEST(SolTest, ConditionFile)
{
    const std::array x{1.0, 2.0};
    const std::array rows{10.0, 20.0};
    const std::string wanted = head_of(kSolved) + "2\n2\n2\n2\n10\n20\n1\n2\nobjno 0 0\n";
    EXPECT_EQ(sol_of(read_sample(kConditionNlFile), solution_of(x, rows)), wanted);
}

TEST(SolTest, Complement)
{
    Model model = mixed(ObjectiveSense::Minimize);
    model.add_complements(
        std::vector{Complement{.function = 0, .lower = 0.0, .upper = kInfinity, .multiplier = 1}});
    const Error error = error_of(model, solution_of(kPoint, kRows));
    EXPECT_EQ(error.kind(), ErrorKind::Unsupported);
    EXPECT_EQ(error.message(), "an AMPL solution file cannot hold complementarity constraints");
}

TEST(SolTest, Refusal)
{
    Model model = mixed(ObjectiveSense::Minimize);
    Objective objective = model.objective(0);
    objective.weight = 2.0;
    const Index index = 0;
    model.set_objectives(std::span(&index, 1), std::span(&objective, 1));
    EXPECT_NE(refusal(model), "");
    EXPECT_EQ(error_of(model, solution_of(kPoint, kRows)).what(), refusal(model));
}

TEST(SolTest, Fit)
{
    const std::array x{1.0};
    const Model model = mixed(ObjectiveSense::Minimize);
    EXPECT_EQ(error_of(model, solution_of(x, kRows)).kind(), ErrorKind::InvalidArgument);
    EXPECT_EQ(error_of(model, solution_of(kPoint, x)).kind(), ErrorKind::InvalidArgument);
}
