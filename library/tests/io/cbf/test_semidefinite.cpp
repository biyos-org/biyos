#include "conic.hpp"
#include "draws.hpp"
#include "examples.hpp"
#include "outline.hpp"
#include "rewriting.hpp"
#include "sample.hpp"

#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/text/text.hpp"
#include "core/triangle/triangle.hpp"
#include "model/compare/compare.hpp"
#include "model/model.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <initializer_list>
#include <string>
#include <vector>

using biyos::ConeKind;
using biyos::difference;
using biyos::Env;
using biyos::Index;
using biyos::kTiniest;
using biyos::LinearTerm;
using biyos::Lookup;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Offset;
using biyos::Real;
using biyos::text_of;
using biyos::Tolerances;
using biyos::Variable;
using biyos::VariableKind;
using biyos::test::blank;
using biyos::test::built;
using biyos::test::cbf_printed;
using biyos::test::cbf_reread;
using biyos::test::free_variable;
using biyos::test::goal;
using biyos::test::kSemidefiniteCbfFile;
using biyos::test::nonnegative;
using biyos::test::outline;
using biyos::test::Parts;
using biyos::test::read_cbf_sample;
using biyos::test::draws::Generator;
using biyos::test::draws::semidefinite;
using biyos::triangle::kScale;

namespace
{

constexpr unsigned kSeeds = 200;

Parts variables(Index n, const Variable &variable)
{
    Parts parts = blank();
    parts.variables.assign(static_cast<std::size_t>(n), variable);
    parts.starts = {0};
    return parts;
}

Index add_function(Parts &parts, Real constant, std::initializer_list<LinearTerm> terms)
{
    parts.constants.push_back(constant);
    parts.terms.insert(parts.terms.end(), terms);
    parts.starts.push_back(static_cast<Offset>(parts.terms.size()));
    return static_cast<Index>(parts.constants.size()) - 1;
}

void add_cone(Parts &parts, const std::vector<Index> &functions)
{
    parts.cones.kinds.push_back(ConeKind::Semidefinite);
    parts.cones.functions.insert(parts.cones.functions.end(), functions.begin(), functions.end());
    parts.cones.starts.push_back(static_cast<Offset>(parts.cones.functions.size()));
    parts.cones.parameter_starts.push_back(0);
}

void add_matrix(Parts &parts, Index first)
{
    add_cone(parts,
             {add_function(parts, 0.0, {{first, 1.0}}),
              add_function(parts, 0.0, {{first + 1, kScale}}),
              add_function(parts, 0.0, {{first + 2, 1.0}})});
}

void add_goal(Parts &parts, std::initializer_list<LinearTerm> terms)
{
    parts.objectives = {goal(add_function(parts, 0.0, terms), ObjectiveSense::Minimize)};
}

bool holds(const std::string &text, const std::string &part)
{
    return text.find(part) != std::string::npos;
}

bool near(const Tolerances &tolerances, const Model &a, Index f, const Model &b, Index g)
{
    const auto left = a.linear_terms(f, f + 1);
    const auto right = b.linear_terms(g, g + 1);
    if (left.size() != right.size() || !tolerances.approx_equal(a.constant(f), b.constant(g)))
    {
        return false;
    }
    for (std::size_t k = 0; k < left.size(); ++k)
    {
        if (left[k].variable != right[k].variable ||
            !tolerances.approx_equal(left[k].coefficient, right[k].coefficient))
        {
            return false;
        }
    }
    return true;
}

bool near_cones(const Model &a, const Model &b)
{
    Env env;
    const Tolerances tolerances{Lookup(env.options())};
    if (a.n_cones() != b.n_cones())
    {
        return false;
    }
    for (Index cone = 0; cone < a.n_cones(); ++cone)
    {
        const auto left = a.cone_functions(cone, cone + 1);
        const auto right = b.cone_functions(cone, cone + 1);
        for (std::size_t k = 0; k < left.size(); ++k)
        {
            if (k >= right.size() || !near(tolerances, a, left[k], b, right[k]))
            {
                return false;
            }
        }
    }
    return true;
}

Real coefficient(Generator &random)
{
    const Real value = random.number();
    return random.below(3) == 0 ? value * kScale : value;
}

Parts constrained(unsigned seed)
{
    Generator random(seed);
    const Index n = random.below(4) + 1;
    Parts parts = variables(n, nonnegative());
    add_goal(parts, {});
    const int cones = random.below(2) + 1;
    for (int k = 0; k < cones; ++k)
    {
        const Index order = random.below(3) + 1;
        std::vector<Index> functions;
        for (Index cell = 0; cell < order * (order + 1) / 2; ++cell)
        {
            const Real constant = random.below(3) == 0 ? coefficient(random) : 0.0;
            const Index function = add_function(parts, constant, {});
            for (Index j = 0; j < n; ++j)
            {
                if (random.below(2) == 0)
                {
                    parts.terms.push_back(
                        LinearTerm{.variable = j, .coefficient = coefficient(random)});
                    ++parts.starts.back();
                }
            }
            functions.push_back(function);
        }
        add_cone(parts, functions);
    }
    return parts;
}

}

TEST(CbfTest, MatrixPrint)
{
    EXPECT_EQ(cbf_printed(read_cbf_sample(kSemidefiniteCbfFile)), kSemidefiniteCbfFile);
}

TEST(CbfTest, MatrixSamples)
{
    const Model model = read_cbf_sample(kSemidefiniteCbfFile);
    EXPECT_EQ(difference(model, cbf_reread(model)), "");
}

TEST(CbfTest, MatrixGenerated)
{
    int scaled = 0;
    for (unsigned seed = 0; seed < kSeeds; ++seed)
    {
        const std::string text = semidefinite(seed);
        const Model model = read_cbf_sample(text);
        const Model back = cbf_reread(model);
        EXPECT_EQ(outline(back), outline(model)) << text;
        EXPECT_EQ(difference(back, cbf_reread(back)), "") << text;
        scaled += holds(text, "PSDVAR") && holds(text, "HCOORD") ? 1 : 0;
    }
    EXPECT_GT(scaled, 0);
}

TEST(CbfTest, MatrixConstraints)
{
    int moved = 0;
    for (unsigned seed = 0; seed < kSeeds; ++seed)
    {
        const Model model = built(constrained(seed));
        const std::string text = cbf_printed(model);
        EXPECT_FALSE(holds(text, "PSDVAR")) << text;
        const Model back = cbf_reread(model);
        EXPECT_TRUE(near_cones(model, back)) << text;
        EXPECT_EQ(difference(back, cbf_reread(back)), "") << text;
        moved += outline(back) == outline(model) ? 0 : 1;
    }
    EXPECT_GT(moved, 0);
}

TEST(CbfTest, MatrixConstraint)
{
    Parts parts = variables(2, free_variable());
    add_cone(parts,
             {add_function(parts, 1.0, {{0, 1.0}}),
              add_function(parts, 0.0, {{1, 3.0}}),
              add_function(parts, -2.0, {{0, 1.0}, {1, -1.0}})});
    const std::string text = cbf_printed(built(parts));
    EXPECT_TRUE(holds(text, "PSDCON\n1\n2\n\n")) << text;
    EXPECT_TRUE(holds(text,
                      "HCOORD\n4\n0 0 0 0 1\n0 1 1 0 " + text_of(3.0 / kScale) +
                          "\n0 0 1 1 1\n0 1 1 1 -1\n\n"))
        << text;
    EXPECT_TRUE(holds(text, "DCOORD\n2\n0 0 0 1\n0 1 1 -2\n\n")) << text;
}

TEST(CbfTest, Trailing)
{
    Parts parts = variables(4, free_variable());
    add_goal(parts, {});
    add_matrix(parts, 1);
    const std::string text = cbf_printed(built(parts));
    EXPECT_TRUE(holds(text, "PSDVAR\n1\n2\n\nVAR\n1 1\nF 1\n\n")) << text;
    EXPECT_FALSE(holds(text, "PSDCON")) << text;
    EXPECT_EQ(difference(built(parts), cbf_reread(built(parts))), "");
}

TEST(CbfTest, Leading)
{
    Parts parts = variables(4, free_variable());
    add_goal(parts, {});
    add_matrix(parts, 0);
    const std::string text = cbf_printed(built(parts));
    EXPECT_FALSE(holds(text, "PSDVAR")) << text;
    EXPECT_TRUE(holds(text, "PSDCON\n1\n2\n")) << text;
    EXPECT_EQ(difference(built(parts), cbf_reread(built(parts))), "");
}

TEST(CbfTest, Swapped)
{
    Parts parts = variables(7, free_variable());
    add_goal(parts, {});
    add_matrix(parts, 4);
    add_matrix(parts, 1);
    const Model model = built(parts);
    const std::string text = cbf_printed(model);
    EXPECT_TRUE(holds(text, "PSDVAR\n2\n2\n2\n\nVAR\n1 1\nF 1\n\n")) << text;
    EXPECT_EQ(outline(cbf_reread(model)), outline(model));
}

TEST(CbfTest, Gap)
{
    Parts parts = variables(7, free_variable());
    add_goal(parts, {});
    add_matrix(parts, 0);
    add_matrix(parts, 4);
    const Model model = built(parts);
    const std::string text = cbf_printed(model);
    EXPECT_TRUE(holds(text, "PSDVAR\n1\n2\n\nVAR\n4 1\nF 4\n\n")) << text;
    EXPECT_TRUE(holds(text, "PSDCON\n1\n2\n")) << text;
    EXPECT_EQ(outline(cbf_reread(model)), outline(model));
}

TEST(CbfTest, Unclaimed)
{
    for (int k = 0; k < 7; ++k)
    {
        Parts parts = variables(3, free_variable());
        add_goal(parts, {});
        add_matrix(parts, 0);
        switch (k)
        {
        case 0:
            parts.variables[1] = nonnegative();
            break;
        case 1:
            parts.variables[2].kind = VariableKind::Integer;
            break;
        case 2:
            parts.terms[1].coefficient = 1.0;
            break;
        case 3:
            parts.terms[2].coefficient = kScale;
            break;
        case 4:
            parts.constants[1] = 1.0;
            break;
        case 5:
            add_cone(parts, {add_function(parts, 0.0, {{2, 1.0}})});
            break;
        case 6:
            parts.variables[2].upper = 0.0;
            break;
        }
        const Model model = built(parts);
        const std::string text = cbf_printed(model);
        EXPECT_FALSE(holds(text, "PSDVAR")) << k << "\n" << text;
        EXPECT_EQ(difference(model, cbf_reread(model)), "") << k;
    }
}

TEST(CbfTest, Owned)
{
    Parts parts = variables(3, free_variable());
    add_matrix(parts, 0);
    parts.cones.kinds.push_back(ConeKind::SecondOrder);
    parts.cones.functions.insert(parts.cones.functions.end(),
                                 {add_function(parts, 0.0, {{0, 1.0}}),
                                  add_function(parts, 0.0, {{1, 1.0}}),
                                  add_function(parts, 0.0, {{2, 1.0}})});
    parts.cones.starts.push_back(static_cast<Offset>(parts.cones.functions.size()));
    parts.cones.parameter_starts.push_back(0);
    const std::string text = cbf_printed(built(parts));
    EXPECT_TRUE(holds(text, "VAR\n3 1\nQ 3\n")) << text;
    EXPECT_FALSE(holds(text, "PSDVAR")) << text;
}

TEST(CbfTest, Shared)
{
    Parts parts = variables(3, free_variable());
    parts.cones.kinds.push_back(ConeKind::SecondOrder);
    parts.cones.functions.insert(
        parts.cones.functions.end(),
        {add_function(parts, 1.0, {{0, 2.0}}), add_function(parts, 0.0, {{2, 3.0}})});
    parts.cones.starts.push_back(static_cast<Offset>(parts.cones.functions.size()));
    parts.cones.parameter_starts.push_back(0);
    add_goal(parts, {});
    add_matrix(parts, 0);
    const Model model = built(parts);
    const std::string text = cbf_printed(model);
    EXPECT_TRUE(holds(text, "PSDVAR\n1\n2\n")) << text;
    EXPECT_EQ(difference(model, cbf_reread(model)), "");
}

TEST(CbfTest, Cells)
{
    Parts parts = variables(3, free_variable());
    const Index row = add_function(parts, 0.5, {{0, 3.0}, {1, 3.0}, {2, -1.0}});
    parts.constraints = {biyos::Constraint{.function = row, .lower = 0.0, .upper = 0.0}};
    add_goal(parts, {{1, 5.0}});
    add_matrix(parts, 0);
    const Model model = built(parts);
    const std::string text = cbf_printed(model);
    EXPECT_TRUE(holds(text, "OBJFCOORD\n1\n0 1 0 2.5\n\n")) << text;
    EXPECT_TRUE(holds(text, "FCOORD\n3\n0 0 0 0 3\n0 0 1 0 1.5\n0 0 1 1 -1\n\n")) << text;
    EXPECT_FALSE(holds(text, "ACOORD")) << text;
    EXPECT_EQ(difference(model, cbf_reread(model)), "");
}

TEST(CbfTest, Subnormal)
{
    for (const Real coefficient : {kTiniest, 3.0 * kTiniest, -3.0 * kTiniest})
    {
        Parts parts = variables(3, free_variable());
        add_goal(parts, {{1, coefficient}});
        add_matrix(parts, 0);
        const Model model = built(parts);
        const std::string text = cbf_printed(model);
        EXPECT_FALSE(holds(text, "PSDVAR")) << text;
        EXPECT_EQ(difference(model, cbf_reread(model)), "") << text;
    }
}

TEST(CbfTest, Halvable)
{
    for (const LinearTerm term : {LinearTerm{.variable = 1, .coefficient = 2.0 * kTiniest},
                                  LinearTerm{.variable = 0, .coefficient = 3.0 * kTiniest},
                                  LinearTerm{.variable = 2, .coefficient = kTiniest}})
    {
        Parts parts = variables(3, free_variable());
        add_goal(parts, {term});
        add_matrix(parts, 0);
        const Model model = built(parts);
        const std::string text = cbf_printed(model);
        EXPECT_TRUE(holds(text, "PSDVAR")) << text;
        EXPECT_EQ(difference(model, cbf_reread(model)), "") << text;
    }
}
