#include "building.hpp"
#include "loading.hpp"
#include "written.hpp"

#include "core/numbers.hpp"
#include "expr/graph/node.hpp"
#include "io/nl/logical.hpp"
#include "model/compare/compare.hpp"
#include "model/model.hpp"

#include <gtest/gtest.h>

#include <array>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

using biyos::Constraint;
using biyos::difference;
using biyos::Index;
using biyos::LinearTerm;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Offset;
using biyos::Operator;
using biyos::QuadraticTerm;
using biyos::Real;
using biyos::test::nl::add_goal;
using biyos::test::nl::bad;
using biyos::test::nl::compare_of;
using biyos::test::nl::continuous;
using biyos::test::nl::expect_kept;
using biyos::test::nl::fault_of;
using biyos::test::nl::kInfinity;
using biyos::test::nl::node;
using biyos::test::nl::printed;
using biyos::test::nl::read_sample;
using biyos::test::nl::reread;
using biyos::test::nl::tiny_fault;
using biyos::test::nl::tiny_with;

namespace
{

constexpr std::string_view kFirstLine = "g3 1 1 0\n 1 1 1 0 0 ";

constexpr std::string_view kOtherLines = R"(
 0 0
 0 0
 0 0 0
 0 0 0 1
 0 0 0 0 0
 1 1
 0 0
 0 0 0 0 0
)";

constexpr std::string_view kFrame = R"(C0
n0
O0 0
n0
r
3
b
3
)";

constexpr std::string_view kDisjunction = R"(L0
o20
o23
v0
n-1
o28
v0
n1
)";

constexpr std::string_view kNested = R"(L0
o21
o20
o23
v0
n-1
o28
v0
n1
o34
o24
v0
n2
)";

constexpr std::string_view kNumber = R"(L0
v0
)";

constexpr std::string_view kMixedNlFile = R"(g3 1 1 0
 2 2 1 0 0 1
 1 0
 0 0
 1 0 0
 0 0 0 1
 0 0 0 0 0
 4 2
 0 0
 0 0 0 0 0
C0
o5
v0
n2
C1
n0
O0 0
n0
L0
o28
v1
n0
r
1 4
2 1
b
3
3
k1
2
J0 2
0 0
1 1
J1 2
0 1
1 1
G0 2
0 1
1 1
)";

constexpr std::string_view kSquare = R"(C0
n0
O0 0
o5
v0
n2
r
3
b
3
)";

std::string logical_file(std::string_view count, std::string_view tail)
{
    return std::string(kFirstLine) + std::string(count) + std::string(kOtherLines) +
           std::string(tail);
}

std::vector<std::string> keys_of(const std::string &text)
{
    std::vector<std::string> keys;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line))
    {
        if (line.starts_with('C') || line.starts_with('L') || line.starts_with('O'))
        {
            keys.push_back(line);
        }
    }
    return keys;
}

std::string one_logical(std::string_view segment)
{
    return logical_file("1", std::string(kFrame) + std::string(segment));
}

Model logical_wanted(Offset (*build)(Model &, Offset))
{
    Model model;
    model.add_variables(std::vector{continuous(-kInfinity, kInfinity)});
    model.add_functions(std::vector{0.0, 0.0, 0.0}, std::vector<Offset>{0, 0, 0, 0}, {});
    const Offset root = build(model, model.add_variable_node(0));
    const Index function = 2;
    model.attach_expressions(std::span(&function, 1), std::span(&root, 1));
    const std::array constraints{
        Constraint{.function = 0, .lower = -kInfinity, .upper = kInfinity},
        Constraint{.function = 2, .lower = 1.0, .upper = 1.0},
    };
    model.add_constraints(constraints);
    add_goal(model, 1, ObjectiveSense::Minimize);
    return model;
}

Offset either_of(Model &model, Offset x)
{
    const Offset below = compare_of(model, Operator::LessEqual, x, -1.0);
    const Offset above = compare_of(model, Operator::GreaterEqual, x, 1.0);
    return node(model, Operator::Or, {below, above}, {});
}

Offset nested_of(Model &model, Offset x)
{
    const Offset either = either_of(model, x);
    const Offset two = compare_of(model, Operator::Equal, x, 2.0);
    const Offset other = node(model, Operator::Not, {two}, {});
    return node(model, Operator::And, {either, other}, {});
}

Offset nonzero_of(Model &model, Offset x)
{
    return compare_of(model, Operator::NotEqual, x, 0.0);
}

using Edit = void (*)(Model &);

struct Variant
{
    Offset (*body)(Model &);
    Edit edit;
};

Offset at_least_of(Model &model)
{
    return compare_of(model, Operator::GreaterEqual, model.add_variable_node(0), 1.0);
}

Offset product_of(Model &model)
{
    const Offset x0 = model.add_variable_node(0);
    const Offset x1 = model.add_variable_node(1);
    return node(model, Operator::Product, {x0, x1}, {1.0});
}

Offset sine_of(Model &model)
{
    return node(model, Operator::Sin, {model.add_variable_node(0)}, {});
}

void keep(Model &) {}

void add_linear(Model &model)
{
    const Index function = 0;
    const std::array<Offset, 2> starts{0, 1};
    model.add_linear_terms(std::span(&function, 1), starts, {{.variable = 1, .coefficient = 1.0}});
}

void add_quadratic(Model &model)
{
    const Index function = 0;
    const std::array<Offset, 2> starts{0, 1};
    const QuadraticTerm term{.row = 1, .column = 0, .coefficient = 1.0};
    model.add_quadratic_terms(std::span(&function, 1), starts, {term});
}

void shift(Model &model)
{
    const Index function = 0;
    const Real half = 0.5;
    model.set_constants(std::span(&function, 1), std::span(&half, 1));
}

void set_bounds(Model &model, Real lower, Real upper)
{
    const Index row = 0;
    const Constraint changed{.function = 0, .lower = lower, .upper = upper};
    model.set_constraints(std::span(&row, 1), std::span(&changed, 1));
}

void lower_zero(Model &model)
{
    set_bounds(model, 0.0, 1.0);
}

void upper_two(Model &model)
{
    set_bounds(model, 1.0, 2.0);
}

constexpr std::array kConditionRows{
    Variant{
        .body = product_of,
        .edit = keep,
    },
    Variant{
        .body = sine_of,
        .edit = keep,
    },
    Variant{
        .body = at_least_of,
        .edit = add_linear,
    },
    Variant{
        .body = at_least_of,
        .edit = add_quadratic,
    },
    Variant{
        .body = at_least_of,
        .edit = shift,
    },
    Variant{
        .body = at_least_of,
        .edit = lower_zero,
    },
    Variant{
        .body = at_least_of,
        .edit = upper_two,
    },
};

Model one_row(Variant variant)
{
    Model model;
    model.add_variables(std::vector(2, continuous(-kInfinity, kInfinity)));
    const std::array<Offset, 3> starts{0, 0, 1};
    model.add_functions(std::vector{0.0, 0.0}, starts, {{.variable = 0, .coefficient = 1.0}});
    const Offset root = variant.body(model);
    const Index function = 0;
    model.attach_expressions(std::span(&function, 1), std::span(&root, 1));
    const Constraint row{.function = 0, .lower = 1.0, .upper = 1.0};
    model.add_constraints(std::span(&row, 1));
    add_goal(model, 1, ObjectiveSense::Minimize);
    variant.edit(model);
    return model;
}

Model shared_logic()
{
    Model model;
    model.add_variables(std::vector{continuous(-kInfinity, kInfinity)});
    const std::array<Offset, 4> starts{0, 1, 2, 2};
    const std::vector<LinearTerm> terms{
        {.variable = 0, .coefficient = 1.0},
        {.variable = 0, .coefficient = 1.0},
    };
    model.add_functions(std::vector{0.0, 0.0, 0.0}, starts, terms);
    const Offset sine = sine_of(model);
    const Offset above = compare_of(model, Operator::GreaterEqual, sine, 0.5);
    const Offset below = compare_of(model, Operator::LessEqual, sine, -0.5);
    const Offset root = node(model, Operator::Or, {above, below}, {});
    const Index function = 2;
    model.attach_expressions(std::span(&function, 1), std::span(&root, 1));
    const std::array constraints{
        Constraint{.function = 0, .lower = 0.0, .upper = kInfinity},
        Constraint{.function = 2, .lower = 1.0, .upper = 1.0},
    };
    model.add_constraints(constraints);
    add_goal(model, 1, ObjectiveSense::Minimize);
    return model;
}

std::string line_at(const std::string &text, Index number)
{
    std::istringstream lines(text);
    std::string line;
    for (Index k = 0; k <= number; ++k)
    {
        std::getline(lines, line);
    }
    return line;
}

}

TEST(NlTest, Disjunction)
{
    const Model model = read_sample(one_logical(kDisjunction));
    EXPECT_EQ(difference(model, logical_wanted(either_of)), "");
}

TEST(NlTest, NestedLogic)
{
    const Model model = read_sample(one_logical(kNested));
    EXPECT_EQ(difference(model, logical_wanted(nested_of)), "");
}

TEST(NlTest, NumberLogic)
{
    const Model model = read_sample(one_logical(kNumber));
    EXPECT_EQ(difference(model, logical_wanted(nonzero_of)), "");
}

TEST(NlTest, NoLogic)
{
    const Model model = read_sample(logical_file("0", kSquare));
    EXPECT_EQ(difference(model, read_sample(tiny_with(kSquare))), "");
}

TEST(NlTest, LogicKept)
{
    const Model model = read_sample(kMixedNlFile);
    const std::string text = printed(model);
    EXPECT_EQ(text.substr(text.find('\n') + 1, 13), " 2 2 1 0 0 1\n");
    EXPECT_EQ(keys_of(text), (std::vector<std::string>{"C0", "C1", "O0 0", "L0"}));
    EXPECT_EQ(difference(reread(model), model), "");
}

TEST(NlTest, LogicRule)
{
    const Model base = one_row({.body = at_least_of, .edit = keep});
    EXPECT_TRUE(biyos::nl::logical(base, base.constraint(0)));
    for (const Variant variant : kConditionRows)
    {
        const Model model = one_row(variant);
        EXPECT_FALSE(biyos::nl::logical(model, model.constraint(0)));
    }
}

TEST(NlTest, LogicRow)
{
    const Model model = one_row({.body = at_least_of, .edit = keep});
    EXPECT_EQ(keys_of(printed(model)), (std::vector<std::string>{"O0 0", "L0"}));
}

TEST(NlTest, ConditionRows)
{
    for (const Variant variant : kConditionRows)
    {
        const Model model = one_row(variant);
        const std::string text = printed(model);
        EXPECT_EQ(keys_of(text), (std::vector<std::string>{"C0", "O0 0"})) << text;
        expect_kept(model, std::array{1.5, -0.5});
    }
}

TEST(NlTest, LogicShared)
{
    const std::string text = printed(shared_logic());
    EXPECT_EQ(line_at(text, 9), " 0 1 0 0 0");
    EXPECT_LT(text.find("V1 0 0\n"), text.find("C0\n"));
    EXPECT_EQ(keys_of(text), (std::vector<std::string>{"C0", "O0 0", "L0"}));
    EXPECT_EQ(difference(reread(shared_logic()), shared_logic()), "");
}

TEST(NlTest, LogicRange)
{
    EXPECT_EQ(tiny_fault(kNumber), bad(11, "logical constraint 0 is out of range"));
}

TEST(NlTest, LogicTwice)
{
    const std::string file = one_logical(std::string(kNumber) + std::string(kNumber));
    EXPECT_EQ(fault_of(file), bad(21, "logical constraint 0 is repeated"));
}

TEST(NlTest, LogicMissing)
{
    EXPECT_EQ(fault_of(logical_file("1", kFrame)),
              bad(18, "logical constraint 0 has no expression"));
}

TEST(NlTest, LogicRoom)
{
    const std::string file = logical_file("20000000", "");
    EXPECT_EQ(fault_of(file), bad(10, "the header counts more records than the file holds"));
}

TEST(NlTest, LogicFunctions)
{
    const std::string file = logical_file("2147483647", "");
    EXPECT_EQ(fault_of(file), bad(10, "the header counts more functions than a model holds"));
}
