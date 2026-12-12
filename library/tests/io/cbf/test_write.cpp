#include "conic.hpp"
#include "draws.hpp"
#include "examples.hpp"
#include "outline.hpp"
#include "rewriting.hpp"
#include "sample.hpp"

#include "core/env/env.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/options/settings.hpp"
#include "io/files.hpp"
#include "model/compare/compare.hpp"
#include "model/model.hpp"

#include <gtest/gtest.h>

#include <span>
#include <string>
#include <string_view>
#include <vector>

using biyos::ConeKind;
using biyos::Constraint;
using biyos::difference;
using biyos::Env;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::Family;
using biyos::FileFormat;
using biyos::Index;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Real;
using biyos::Settings;
using biyos::Variable;
using biyos::VariableKind;
using biyos::test::blank;
using biyos::test::built;
using biyos::test::cbf_printed;
using biyos::test::cbf_reports;
using biyos::test::cbf_reread;
using biyos::test::free_variable;
using biyos::test::goal;
using biyos::test::kFree;
using biyos::test::lines_of;
using biyos::test::outline;
using biyos::test::Parts;
using biyos::test::read_cbf_sample;
using biyos::test::draws::generated;

namespace
{

constexpr unsigned kSeeds = 200;

constexpr std::string_view kBoundsCbfFile = R"(VER
3

OBJSENSE
MAX

VAR
7 5
F 1
L+ 1
L- 1
F 1
Q 3

INT
1
1

CON
8 6
L+ 1
L- 2
L+ 1
L- 2
L+ 1
L= 1

OBJACOORD
2
2 1
3 -1

OBJBCOORD
1.5

ACOORD
10
0 0 1
0 1 2
1 0 1
1 1 2
2 0 3
3 0 1
4 0 1
5 1 1
6 2 1
7 3 1

BCOORD
7
0 1.5
1 -1.5
3 -1
4 -5
5 -4
6 3
7 -2

)";

Parts bounded()
{
    Parts parts = blank();
    parts.variables = {
        Variable{.kind = VariableKind::Continuous, .lower = 1.0, .upper = 5.0},
        Variable{.kind = VariableKind::Integer, .lower = 0.0, .upper = 4.0},
        Variable{.kind = VariableKind::Continuous, .lower = -3.0, .upper = 0.0},
        Variable{.kind = VariableKind::Continuous, .lower = 2.0, .upper = 2.0},
    };
    parts.variables.insert(parts.variables.end(), 3, free_variable());
    parts.constants = {0.5, 1.5, 0.0, 0.0, 0.0, 0.0};
    parts.starts = {0, 2, 4, 5, 6, 7, 8};
    parts.terms = {{0, 1.0}, {1, 2.0}, {2, 1.0}, {3, -1.0}, {4, 1.0}, {5, 1.0}, {6, 1.0}, {0, 3.0}};
    parts.constraints = {
        Constraint{.function = 0, .lower = -1.0, .upper = 2.0},
        Constraint{.function = 5, .lower = -kFree, .upper = 0.0},
    };
    parts.objectives = {goal(1, ObjectiveSense::Maximize)};
    parts.cones.kinds = {ConeKind::SecondOrder};
    parts.cones.starts = {0, 3};
    parts.cones.functions = {2, 3, 4};
    parts.cones.parameter_starts = {0, 0};
    return parts;
}

Parts orthant()
{
    Parts parts = blank();
    parts.variables.assign(3, free_variable());
    parts.constants = {1.0, 0.0, 0.0};
    parts.starts = {0, 1, 2, 3};
    parts.terms = {{1, 1.0}, {0, 1.0}, {2, 1.0}};
    parts.cones.kinds = {ConeKind::Nonnegative, ConeKind::Power, ConeKind::Power, ConeKind::Power};
    parts.cones.starts = {0, 1, 3, 5, 7};
    parts.cones.functions = {2, 0, 1, 1, 0, 1, 2};
    parts.cones.parameter_starts = {0, 0, 2, 4, 6};
    parts.cones.parameters = {0.25, 0.75, 0.25, 0.75, 0.5, 0.5};
    return parts;
}

}

TEST(CbfTest, Samples)
{
    for (const std::string_view text : {biyos::test::kExponentialCbfFile,
                                        biyos::test::kPowerCbfFile,
                                        biyos::test::kSequenceCbfFile,
                                        biyos::test::kMixedCbfFile})
    {
        const Model model = read_cbf_sample(text);
        EXPECT_EQ(difference(model, cbf_reread(model)), "") << cbf_printed(model);
    }
}

TEST(CbfTest, Generated)
{
    int rewritten = 0;
    for (unsigned seed = 0; seed < kSeeds; ++seed)
    {
        const std::string text = generated(seed);
        const Model model = read_cbf_sample(text);
        const Model back = cbf_reread(model);
        EXPECT_EQ(outline(back), outline(model)) << text;
        EXPECT_EQ(difference(back, cbf_reread(back)), "") << text;
        rewritten += difference(model, back).empty() ? 0 : 1;
    }
    EXPECT_GT(rewritten, 0);
}

TEST(CbfTest, Bounds)
{
    const Model model = built(bounded());
    EXPECT_EQ(cbf_printed(model), kBoundsCbfFile);
    const Model back = cbf_reread(model);
    EXPECT_EQ(back.n_constraints(), 8);
    EXPECT_EQ(difference(back, cbf_reread(back)), "");
}

TEST(CbfTest, Orthant)
{
    const std::string text = cbf_printed(built(orthant()));
    EXPECT_NE(text.find("POWCONES\n2 4\n2\n0.25\n0.75\n2\n0.5\n0.5\n"), std::string::npos) << text;
    EXPECT_NE(text.find("CON\n7 4\n@0:POW 2\n@0:POW 2\n@1:POW 2\nL+ 1\n"), std::string::npos)
        << text;
    const Model back = cbf_reread(built(orthant()));
    EXPECT_EQ(back.n_cones(), 3);
    EXPECT_EQ(back.n_constraints(), 1);
}

TEST(CbfTest, Bare)
{
    Model model;
    model.add_variables(std::vector{free_variable()});
    EXPECT_EQ(cbf_printed(model),
              lines_of({"VER", "3", "", "OBJSENSE", "MIN", "", "VAR", "1 1", "F 1", ""}));
}

TEST(CbfTest, Reports)
{
    Parts parts = bounded();
    parts.variables[1].kind = VariableKind::Binary;
    parts.variables[1].upper = 1.0;
    parts.constraints.pop_back();
    Model model = built(parts);
    const Index index = 0;
    const std::string_view name = "x";
    model.set_names(Family::Variable, std::span(&index, 1), std::span(&name, 1));
    const std::vector<std::string> wanted{
        "file 't.cbf': CBF writes the binary variables as integers",
        "file 't.cbf': CBF leaves out the names",
        "file 't.cbf': CBF leaves out function 5, which no record uses",
    };
    EXPECT_EQ(cbf_reports(model), wanted);
}

TEST(CbfTest, MultiplierStarts)
{
    const std::string path = testing::TempDir() + "biyos_started.cbf";
    Model model = built(bounded());
    const Index constraint = 0;
    const Real multiplier = -1.5;
    model.set_multiplier_starts(Family::Constraint,
                                std::span(&constraint, 1),
                                std::span(&multiplier, 1));
    Env env;
    std::vector<std::string> heard;
    const auto record = [&heard](const Event &event) { heard.push_back(event.text); };
    env.events().add_hook(EventKind::Message, EventLevel::Warning, record);
    write_file(env.stream(), model, Settings(), path, FileFormat::Cbf);
    EXPECT_EQ(heard, std::vector{"file '" + path + "': CBF leaves out the multiplier starts"});
}

TEST(CbfTest, File)
{
    const std::string path = testing::TempDir() + "biyos_written.cbf";
    const Model model = read_cbf_sample(biyos::test::kMixedCbfFile);
    Env env;
    write_file(env.stream(), model, Settings(), path, FileFormat::Cbf);
    EXPECT_EQ(difference(model, read_file(env, path, FileFormat::Cbf)), "");
}
