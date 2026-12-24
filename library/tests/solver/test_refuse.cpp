#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/env/status.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/text/text.hpp"
#include "model/expressions/callbacks.hpp"
#include "model/model.hpp"
#include "model/session/session.hpp"
#include "models.hpp"
#include "refusal.hpp"
#include "solver/bricks.hpp"
#include "solver/nlp/refuse.hpp"
#include "solver/result.hpp"
#include "solver/solve.hpp"

#include <gtest/gtest.h>

#include <array>
#include <limits>
#include <span>
#include <string>
#include <vector>

namespace
{

using biyos::Complement;
using biyos::Env;
using biyos::ErrorKind;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::Index;
using biyos::kInfinity;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Offset;
using biyos::Real;
using biyos::Request;
using biyos::Session;
using biyos::VariableKind;
using biyos::solver::Result;
using biyos::solver::nlp::check_model;
using biyos::solver::nlp::check_start;
using biyos::test::failure;
using biyos::test::quadratic;

int square(const Request &request, std::span<Real> out, void *)
{
    out[0] = request.x[0] * request.x[0];
    return 0;
}

int slope(const Request &request, std::span<Real> out, void *)
{
    out[0] = 2.0 * request.x[0];
    return 0;
}

Model base()
{
    return quadratic(ObjectiveSense::Minimize);
}

Index add_function(Model &model)
{
    model.add_functions(std::array{0.0}, std::array<Offset, 2>{0, 0}, {});
    return model.n_functions() - 1;
}

void add_piecewise(Model &model, Index function)
{
    const Offset pwl = model.add_piecewise_linear(std::array{0.0, 1.0}, std::array{0.0, 2.0});
    const std::array node{model.add_piecewise(pwl, model.add_variable_node(0))};
    model.attach_expressions(std::array{function}, node);
}

Model with_kind(VariableKind kind)
{
    Model model = base();
    model.set_variables(std::array<Index, 1>{1},
                        std::array{biyos::Variable{.kind = kind, .lower = 0.0, .upper = 1.0}});
    return model;
}

Model with_complement()
{
    Model model = base();
    const Index function = add_function(model);
    const Index multiplier = add_function(model);
    model.add_complements(std::array{Complement{.function = function,
                                                .lower = 0.0,
                                                .upper = kInfinity,
                                                .multiplier = multiplier}});
    return model;
}

Model with_callback()
{
    Model model = base();
    const std::array covered{add_function(model)};
    const Index callback = model.add_callback(covered, nullptr);
    model.set_callback_function(callback, square);
    model.add_constraints(
        std::array{biyos::Constraint{.function = covered[0], .lower = -kInfinity, .upper = 4.0}});
    return model;
}

class Solver
{
  public:
    Solver() : session_(env_)
    {
        biyos::solver::add_bricks(env_.registry(), env_.pool());
        env_.events().add_hook(EventKind::Iteration, EventLevel::Info, count());
    }

    Result solve(const Model &model, const std::vector<Real> &start)
    {
        session_.change() = model;
        return biyos::solver::solve(session_, start);
    }

    int iterations() const noexcept { return iterations_; }

  private:
    biyos::Hook count()
    {
        return [this](const Event &) { ++iterations_; };
    }

    Env env_;
    Session session_;
    int iterations_ = 0;
};

const std::vector<Real> kStart(4, 0.0);

std::string unsupported(const Model &model)
{
    return failure([&model] { check_model(model); }, ErrorKind::Unsupported);
}

std::string refused(const Model &model, const std::vector<Real> &start)
{
    return failure([&] { check_start(model, start); }, ErrorKind::InvalidArgument);
}

void expect_part(const std::string &message, const std::string &object, const std::string &part)
{
    EXPECT_NE(message.find(object), std::string::npos) << message;
    EXPECT_NE(message.find("the interior point cannot solve " + part), std::string::npos)
        << message;
}

TEST(RefuseTest, Accepted)
{
    EXPECT_NO_THROW(check_model(base()));
    EXPECT_NO_THROW(check_model(biyos::test::exponential()));
}

TEST(RefuseTest, Objectives)
{
    Model model = base();
    biyos::test::add_objective(model, 1, ObjectiveSense::Minimize);
    expect_part(unsupported(model), "objective 1", "more than one objective");
}

TEST(RefuseTest, Binary)
{
    EXPECT_NO_THROW(check_model(with_kind(VariableKind::Binary)));
}

TEST(RefuseTest, Integer)
{
    EXPECT_NO_THROW(check_model(with_kind(VariableKind::Integer)));
}

TEST(RefuseTest, SemiContinuous)
{
    expect_part(unsupported(with_kind(VariableKind::SemiContinuous)),
                "variable 1",
                "a semi-continuous variable");
}

TEST(RefuseTest, SemiInteger)
{
    expect_part(unsupported(with_kind(VariableKind::SemiInteger)),
                "variable 1",
                "a semi-integer variable");
}

TEST(RefuseTest, Cone)
{
    Model model = base();
    const std::array kind{biyos::ConeKind::Nonnegative};
    const std::array function{add_function(model)};
    const std::array<Offset, 2> none{0, 0};
    model.add_cones(kind, std::array<Offset, 2>{0, 1}, function, none, {});
    expect_part(unsupported(model), "cone 0", "cones");
}

TEST(RefuseTest, Complement)
{
    EXPECT_NO_THROW(check_model(with_complement()));
}

TEST(RefuseTest, ComplementDiscrete)
{
    for (const Index column : {0, 1})
    {
        const std::array chosen{column};
        const std::string name = "variable " + biyos::text_of(column);
        Model model = with_complement();
        model.set_variables(chosen, std::array{with_kind(VariableKind::Binary).variable(1)});
        expect_part(unsupported(model), name, "a binary variable beside complements");
        model.set_variables(chosen, std::array{with_kind(VariableKind::Integer).variable(1)});
        expect_part(unsupported(model), name, "an integer variable beside complements");
    }
}

TEST(RefuseTest, ComplementPiecewise)
{
    const Complement record = with_complement().complement(0);
    for (const Index function : {record.function, record.multiplier})
    {
        Model model = with_complement();
        add_piecewise(model, function);
        expect_part(unsupported(model),
                    "function " + biyos::text_of(function),
                    "a piecewise linear function");
    }
}

TEST(RefuseTest, SpecialOrderedSet)
{
    Model model = base();
    const std::array kinds{biyos::SpecialOrderedSetKind::One};
    const std::array members{biyos::Member{.variable = 0, .weight = 1.0},
                             biyos::Member{.variable = 1, .weight = 2.0}};
    model.add_special_ordered_sets(kinds, std::array<Offset, 2>{0, 2}, members);
    expect_part(unsupported(model), "set 0", "special ordered sets");
}

TEST(RefuseTest, Indicator)
{
    Model model = with_kind(VariableKind::Binary);
    model.add_indicators(std::array{biyos::Indicator{.variable = 1,
                                                     .value = 1,
                                                     .function = add_function(model),
                                                     .lower = 0.0,
                                                     .upper = 1.0}});
    expect_part(unsupported(model), "indicator 0", "indicators");
}

TEST(RefuseTest, Piecewise)
{
    Model model = base();
    add_piecewise(model, 2);
    expect_part(unsupported(model), "function 2", "a piecewise linear function");
}

TEST(RefuseTest, UnusedPiecewise)
{
    Model model = base();
    add_piecewise(model, add_function(model));
    EXPECT_NO_THROW(check_model(model));
}

TEST(RefuseTest, CallbackHessian)
{
    Model model = base();
    const std::array covered{add_function(model)};
    const Index callback = model.add_callback(covered, nullptr);
    model.set_callback_function(callback, square);
    const std::string message = unsupported(model);
    EXPECT_NE(message.find("callback 0"), std::string::npos) << message;
    EXPECT_NE(message.find("has no Hessian and no Jacobian"), std::string::npos) << message;
}

TEST(RefuseTest, CallbackSolves)
{
    Model model = with_callback();
    const Index callback = model.n_callbacks() - 1;
    const Index function = model.n_functions() - 1;
    model.set_callback_jacobian(callback, std::array{function}, std::array<Index, 1>{0}, slope);
    Solver solver;
    const Result result = solver.solve(model, kStart);
    EXPECT_EQ(result.claim, biyos::Claim::Local);
    EXPECT_NEAR(result.point.x[0], 1.5, 1e-5);
}

TEST(RefuseTest, CallbackRefused)
{
    Solver solver;
    const Model model = with_callback();
    const std::string message =
        failure([&] { solver.solve(model, kStart); }, ErrorKind::Unsupported);
    EXPECT_NE(message.find("has no Hessian and no Jacobian"), std::string::npos) << message;
    EXPECT_EQ(solver.iterations(), 0);
}

TEST(RefuseTest, StartSize)
{
    const std::string message = refused(base(), {0.0, 0.0, 0.0});
    EXPECT_NE(message.find("start: 3 values for 4 variables"), std::string::npos) << message;
}

TEST(RefuseTest, StartNaN)
{
    const Real nan = std::numeric_limits<Real>::quiet_NaN();
    const std::string message = refused(base(), {0.0, 0.0, nan, 0.0});
    EXPECT_NE(message.find("variable 2: start is NaN"), std::string::npos) << message;
}

TEST(RefuseTest, StartInfinite)
{
    const std::string message = refused(base(), {-kInfinity, 0.0, 0.0, 0.0});
    EXPECT_NE(message.find("variable 0: start is minus infinity"), std::string::npos) << message;
}

TEST(RefuseTest, SolveNaN)
{
    Solver solver;
    const Model model = base();
    const std::vector<Real> start{std::numeric_limits<Real>::quiet_NaN(), 0.0, 0.0, 0.0};
    const std::string message =
        failure([&] { solver.solve(model, start); }, ErrorKind::InvalidArgument);
    EXPECT_NE(message.find("variable 0: start is NaN"), std::string::npos) << message;
    EXPECT_EQ(solver.iterations(), 0);
}

TEST(RefuseTest, FiniteStart)
{
    EXPECT_NO_THROW(check_start(base(), std::vector<Real>{1.0, 2.0, 1.0, -1.0}));
}

}
