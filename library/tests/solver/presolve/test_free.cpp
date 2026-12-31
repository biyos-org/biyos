#include "biyos/biyos.h"
#include "core/env/env.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "model/expressions/callbacks.hpp"
#include "model/model.hpp"
#include "model/session/session.hpp"
#include "models.hpp"
#include "solver/bricks.hpp"
#include "solver/result.hpp"
#include "solver/solve.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace
{

using biyos::Claim;
using biyos::Complement;
using biyos::Constraint;
using biyos::Env;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::identical;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Offset;
using biyos::Option;
using biyos::Real;
using biyos::Request;
using biyos::Session;
using biyos::TerminationStatus;
using biyos::to_index;
using biyos::to_size;
using biyos::Tolerances;
using biyos::solver::Result;
using biyos::test::continuous;

using Reals = std::vector<Real>;
using Texts = std::vector<std::string>;
using Indices = std::vector<Index>;

constexpr Real kNear = 1e-6;
constexpr std::array<Real, 3> kCosts{1.0, 2.0, 3.0};

Index add_affine(Model &model, std::vector<biyos::LinearTerm> terms)
{
    const std::array<Offset, 2> starts{0, to_index(terms.size())};
    model.add_functions(std::array{1.0}, starts, std::move(terms));
    return model.n_functions() - 1;
}

Index add_product(Model &model, Index first, Index second)
{
    const Index function = add_affine(model, {});
    model.add_quadratic_terms(std::array{function},
                              std::array<Offset, 2>{0, 1},
                              {{.row = first, .column = second, .coefficient = 1.0}});
    return function;
}

Index add_unary(Model &model, int op, Index variable)
{
    const Index function = add_affine(model, {});
    const std::array x{model.add_variable_node(variable)};
    const std::array node{model.add_node(op, x, {})};
    model.attach_expressions(std::array{function}, node);
    return function;
}

void add_free(Model &model, std::span<const Index> functions)
{
    std::vector<Constraint> constraints;
    for (const Index function : functions)
    {
        constraints.push_back({.function = function, .lower = -kInfinity, .upper = kInfinity});
    }
    model.add_constraints(constraints);
}

Model linear()
{
    return biyos::test::simplex(kCosts);
}

Model affine(Model model)
{
    const Index pair =
        add_affine(model,
                   {{.variable = 0, .coefficient = 1.0}, {.variable = 1, .coefficient = 2.0}});
    const Index lone = add_affine(model, {{.variable = 1, .coefficient = -3.0}});
    add_free(model, std::array{pair, lone});
    return model;
}

Model convex()
{
    return biyos::test::bowl(ObjectiveSense::Minimize, 1.0);
}

Model crossed()
{
    return biyos::test::bowl(ObjectiveSense::Minimize, 1.0, 0.5);
}

Model nonconvex()
{
    return biyos::test::wave();
}

Model curved(Model model)
{
    add_free(model, std::array{add_unary(model, BIYOS_OP_EXP, 0)});
    return model;
}

Model coupled(Model model)
{
    add_free(model, std::array{add_product(model, 0, 1)});
    return model;
}

Model several(Model model)
{
    const Index lone = add_affine(model, {{.variable = 0, .coefficient = 1.0}});
    const Index cosine = add_unary(model, BIYOS_OP_COS, 1);
    const Index sine = add_unary(model, BIYOS_OP_SIN, 0);
    add_free(model, std::array{lone, cosine, sine});
    return model;
}

Model leading()
{
    Model model;
    model.add_variables(std::array{continuous(-2.0, 2.0), continuous(-2.0, 2.0)});
    model.add_functions(std::array{0.0, 0.0, 0.0},
                        std::array<Offset, 4>{0, 2, 4, 6},
                        {{.variable = 0, .coefficient = 1.0},
                         {.variable = 1, .coefficient = -0.5},
                         {.variable = 0, .coefficient = 1.0},
                         {.variable = 1, .coefficient = 1.0},
                         {.variable = 0, .coefficient = 1.0},
                         {.variable = 1, .coefficient = -1.0}});
    model.add_quadratic_terms(
        std::array<Index, 1>{0},
        std::array<Offset, 2>{0, 2},
        {{.row = 0, .column = 0, .coefficient = 1.0}, {.row = 1, .column = 1, .coefficient = 1.0}});
    biyos::test::add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model leading_plain()
{
    Model model = leading();
    model.add_constraints(std::array{Constraint{.function = 1, .lower = -kInfinity, .upper = 1.0}});
    return model;
}

Model leading_free()
{
    Model model = leading();
    model.add_constraints(
        std::array{Constraint{.function = 2, .lower = -kInfinity, .upper = kInfinity},
                   Constraint{.function = 1, .lower = -kInfinity, .upper = 1.0}});
    return model;
}

int cube(const Request &request, std::span<Real> out, void *)
{
    out[0] = request.x[0] * request.x[0] * request.x[0];
    return 0;
}

int cube_slope(const Request &request, std::span<Real> out, void *)
{
    out[0] = 3.0 * request.x[0] * request.x[0];
    return 0;
}

int cube_curvature(const Request &request, std::span<Real> out, void *)
{
    out[0] = 6.0 * request.x[0] * request.w[0];
    return 0;
}

Model called(Model model)
{
    const std::array covered{add_affine(model, {})};
    const std::array<Index, 1> variables{0};
    const Index callback = model.add_callback(covered, variables, nullptr);
    model.set_callback_function(callback, cube);
    model.set_callback_jacobian(callback, covered, variables, cube_slope);
    model.set_callback_hessian(callback, variables, variables, cube_curvature);
    add_free(model, covered);
    return model;
}

Model complemented()
{
    return biyos::test::paired({});
}

Model complement_free(Model model)
{
    add_free(model, std::array<Index, 2>{0, 1});
    return model;
}

Model below()
{
    Model model;
    model.add_variables(std::array{continuous(-1.0, 1.0)});
    model.add_functions(std::array{0.25},
                        std::array<Offset, 2>{0, 1},
                        {{.variable = 0, .coefficient = 1.0}});
    model.add_quadratic_terms(std::array<Index, 1>{0},
                              std::array<Offset, 2>{0, 1},
                              {{.row = 0, .column = 0, .coefficient = 2.0}});
    biyos::test::add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model logged(Model model)
{
    add_free(model, std::array{add_unary(model, BIYOS_OP_LOG, 0)});
    return model;
}

Texts fields_of(const Event &event)
{
    Texts fields;
    for (const biyos::Field &field : event.fields)
    {
        fields.push_back(field.name + "=" + field.value);
    }
    return fields;
}

void expect_identical(std::span<const Real> found, std::span<const Real> expected, const char *what)
{
    ASSERT_EQ(found.size(), expected.size()) << what;
    for (std::size_t i = 0; i < found.size(); ++i)
    {
        EXPECT_TRUE(identical(found[i], expected[i]))
            << what << " " << i << ": " << found[i] << " against " << expected[i];
    }
}

Indices leading_rows(const Model &)
{
    return {1};
}

Indices first_rows(const Model &model)
{
    Indices rows(to_size(model.n_constraints()));
    for (std::size_t i = 0; i < rows.size(); ++i)
    {
        rows[i] = to_index(i);
    }
    return rows;
}

struct Trace
{
    Result result;
    std::vector<Texts> iterations;
    Reals activities;
};

class FreeTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        biyos::solver::add_bricks(env.registry(), env.pool());
        env.events().add_hook(EventKind::Iteration, EventLevel::Info, keep_iteration());
    }

    biyos::Hook keep_iteration()
    {
        return [this](const Event &event) { iterations.push_back(fields_of(event)); };
    }

    Trace solve(const Model &model)
    {
        iterations.clear();
        Session session(env);
        session.change() = model;
        const Result result = biyos::solver::solve(session);
        Reals activities(to_size(model.n_functions()));
        session.evaluation().values(session.lookup(), result.point.x, activities);
        return {.result = result, .iterations = iterations, .activities = activities};
    }

    void expect_unchanged(const Model &plain, const Model &freed, std::span<const Index> rows)
    {
        const Trace base = solve(plain);
        const Trace found = solve(freed);
        EXPECT_EQ(found.iterations, base.iterations);
        EXPECT_EQ(found.result.termination, base.result.termination);
        EXPECT_EQ(found.result.claim, base.result.claim);
        EXPECT_TRUE(identical(found.result.objective, base.result.objective));
        expect_identical(found.result.point.x, base.result.point.x, "x");
        expect_identical(found.result.point.bounds, base.result.point.bounds, "bound");
        Reals kept;
        Reals dropped;
        std::vector<bool> used(found.result.point.rows.size(), false);
        for (const Index row : rows)
        {
            used[to_size(row)] = true;
            kept.push_back(found.result.point.rows[to_size(row)]);
        }
        for (std::size_t i = 0; i < used.size(); ++i)
        {
            if (!used[i])
            {
                dropped.push_back(found.result.point.rows[i]);
            }
        }
        expect_identical(kept, base.result.point.rows, "row");
        expect_identical(dropped, Reals(dropped.size(), 0.0), "free row");
    }

    void expect_unchanged(const Model &plain, const Model &freed)
    {
        expect_unchanged(plain, freed, first_rows(plain));
    }

    void expect_close(const Model &plain, const Model &freed)
    {
        const Trace base = solve(plain);
        const Trace found = solve(freed);
        const Tolerances tolerances{Lookup(env.options())};
        EXPECT_EQ(found.result.termination, base.result.termination);
        EXPECT_EQ(found.result.claim, base.result.claim);
        EXPECT_TRUE(tolerances.approx_equal(found.result.objective, base.result.objective));
        ASSERT_EQ(found.result.point.x.size(), base.result.point.x.size());
        for (std::size_t j = 0; j < base.result.point.x.size(); ++j)
        {
            EXPECT_TRUE(tolerances.approx_equal(found.result.point.x[j], base.result.point.x[j]))
                << j << ": " << found.result.point.x[j] << " against " << base.result.point.x[j];
        }
        EXPECT_TRUE(identical(found.result.point.rows.back(), 0.0));
    }

    Env env;
    std::vector<Texts> iterations;
};

}

TEST_F(FreeTest, Linear)
{
    expect_unchanged(linear(), affine(linear()));
}

TEST_F(FreeTest, Convex)
{
    expect_unchanged(convex(), affine(convex()));
}

TEST_F(FreeTest, Nonconvex)
{
    expect_unchanged(nonconvex(), affine(nonconvex()));
}

TEST_F(FreeTest, Curved)
{
    expect_unchanged(convex(), curved(convex()));
    expect_unchanged(nonconvex(), curved(nonconvex()));
}

TEST_F(FreeTest, Coupled)
{
    expect_unchanged(crossed(), coupled(crossed()));
}

TEST_F(FreeTest, Fill)
{
    expect_close(convex(), coupled(convex()));
    expect_close(nonconvex(), coupled(nonconvex()));
}

TEST_F(FreeTest, Several)
{
    expect_unchanged(nonconvex(), several(nonconvex()));
}

TEST_F(FreeTest, Leading)
{
    const Model freed = leading_free();
    expect_unchanged(leading_plain(), freed, leading_rows(freed));
}

TEST_F(FreeTest, Callback)
{
    env.options().set_int(Option::Stopping, BIYOS_STOP_KKT);
    expect_unchanged(convex(), called(convex()));
}

TEST_F(FreeTest, CallbackClaim)
{
    const Trace base = solve(convex());
    const Trace found = solve(called(convex()));
    EXPECT_EQ(base.result.claim, Claim::Global);
    EXPECT_EQ(found.result.termination, TerminationStatus::LocallySolved);
    EXPECT_EQ(found.result.claim, Claim::Local);
    expect_identical(found.result.point.x, base.result.point.x, "x");
}

TEST_F(FreeTest, Complement)
{
    const Trace found = solve(complement_free(complemented()));
    EXPECT_EQ(found.result.termination, TerminationStatus::LocallySolved);
    expect_unchanged(complemented(), complement_free(complemented()), {});
}

TEST_F(FreeTest, Activity)
{
    const Model freed = coupled(convex());
    const Trace found = solve(freed);
    const Reals &x = found.result.point.x;
    const std::size_t row = to_size(freed.n_functions()) - 1;
    EXPECT_NEAR(found.activities[row], 1.0 + x[0] * x[1], kNear);
}

TEST_F(FreeTest, Undefined)
{
    const Model freed = logged(below());
    expect_unchanged(below(), freed);
    EXPECT_TRUE(std::isnan(solve(freed).activities[1]));
}

TEST_F(FreeTest, LinearClass)
{
    const Trace base = solve(linear());
    const Trace found = solve(coupled(linear()));
    const Tolerances tolerances{Lookup(env.options())};
    EXPECT_EQ(base.result.claim, Claim::Global);
    EXPECT_EQ(found.result.termination, TerminationStatus::LocallySolved);
    EXPECT_EQ(found.result.claim, Claim::Local);
    EXPECT_TRUE(tolerances.approx_equal(found.result.objective, base.result.objective));
}

TEST_F(FreeTest, Off)
{
    env.options().set_bool(Option::PresolveFree, false);
    const Trace base = solve(nonconvex());
    const Trace found = solve(affine(nonconvex()));
    EXPECT_NE(found.iterations, base.iterations);
}
