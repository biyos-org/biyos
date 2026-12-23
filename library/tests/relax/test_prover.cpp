#include "relax/prover.hpp"

#include "core/env/env.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "environment.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "model/model.hpp"

#include <gtest/gtest.h>

#include <array>
#include <memory>

namespace
{

using biyos::Constraint;
using biyos::Curvature;
using biyos::Deadline;
using biyos::Env;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Offset;
using biyos::Real;
using biyos::Variable;
using biyos::VariableKind;
using biyos::relax::Prover;
using biyos::relax::Sides;

constexpr Index kLine = 0;
constexpr Index kBowl = 1;
constexpr Index kDome = 2;
constexpr Index kSaddle = 3;
constexpr std::array<Real, 4> kFirst{0.0, 1.0, -1.0, 1.0};
constexpr std::array<Real, 4> kSecond{0.0, 1.0, -1.0, -1.0};

void add_squares(Model &model, Index function)
{
    const Real first = kFirst[biyos::to_size(function)];
    const Real second = kSecond[biyos::to_size(function)];
    model.add_quadratic_terms(std::array{function},
                              std::array<Offset, 2>{0, 2},
                              {{.row = 0, .column = 0, .coefficient = first},
                               {.row = 1, .column = 1, .coefficient = second}});
}

Model shapes()
{
    const Variable free{.kind = VariableKind::Continuous, .lower = -kInfinity, .upper = kInfinity};
    Model model;
    model.add_variables(std::array{free, free});
    model.add_functions(std::array{0.0, 0.0, 0.0, 0.0},
                        std::array<Offset, 5>{0, 1, 1, 1, 1},
                        {{.variable = 0, .coefficient = 1.0}});
    for (const Index function : {kBowl, kDome, kSaddle})
    {
        add_squares(model, function);
    }
    for (const Index function : {kLine, kBowl, kDome, kSaddle})
    {
        model.add_constraints(
            std::array{Constraint{.function = function, .lower = -1.0, .upper = 1.0}});
    }
    return model;
}

void add_objective(Model &model, Index function, ObjectiveSense sense)
{
    biyos::Objective objective = biyos::default_objective(function, 0);
    objective.sense = sense;
    model.add_objectives(std::array{objective});
}

class ProverTest : public testing::Test
{
  protected:
    void SetUp() override { env_->events().add_hook(EventKind::Span, EventLevel::Info, tally()); }

    biyos::Hook tally()
    {
        return [this](const Event &event) { count(event); };
    }

    void count(const Event &event)
    {
        if (event.text != "factor")
        {
            return;
        }
        ++spans_;
        if (halting_)
        {
            env_->interrupt().request();
        }
    }

    Prover prover(const Model &model, const Deadline *deadline = nullptr)
    {
        return Prover(model, env_->registry(), lookup_, {env_->stream(), tree_}, deadline);
    }

    int factors() const { return spans_ / 2; }

    std::unique_ptr<Env> env_ = biyos::test::linalg_env();
    Lookup lookup_{env_->options()};
    biyos::TimingTree tree_;
    int spans_ = 0;
    bool halting_ = false;
};

TEST_F(ProverTest, Curvature)
{
    const Model model = shapes();
    Prover prover = this->prover(model);
    EXPECT_EQ(prover.curvature(kLine), Curvature::Affine);
    EXPECT_EQ(prover.curvature(kBowl), Curvature::Convex);
    EXPECT_EQ(prover.curvature(kDome), Curvature::Concave);
    EXPECT_EQ(prover.curvature(kSaddle), Curvature::Unknown);
}

TEST_F(ProverTest, Lazy)
{
    const Model model = shapes();
    Prover prover = this->prover(model);
    EXPECT_EQ(factors(), 0);
    prover.curvature(kLine);
    EXPECT_EQ(factors(), 0);
    prover.curvature(kBowl);
    EXPECT_EQ(factors(), 1);
    prover.sides(kBowl);
    EXPECT_EQ(factors(), 1);
    prover.sides(kDome);
    EXPECT_EQ(factors(), 2);
}

TEST_F(ProverTest, Sides)
{
    const Model model = shapes();
    Prover prover = this->prover(model);
    const std::array<Sides, 4> expected{{{.lower = true, .upper = true},
                                         {.lower = false, .upper = true},
                                         {.lower = true, .upper = false},
                                         {.lower = false, .upper = false}}};
    for (const Index row : {kLine, kBowl, kDome, kSaddle})
    {
        const Sides sides = prover.sides(row);
        EXPECT_EQ(sides.lower, expected[biyos::to_size(row)].lower) << row;
        EXPECT_EQ(sides.upper, expected[biyos::to_size(row)].upper) << row;
    }
}

TEST_F(ProverTest, Objective)
{
    EXPECT_TRUE(prover(shapes()).objective());
    for (const ObjectiveSense sense : {ObjectiveSense::Minimize, ObjectiveSense::Maximize})
    {
        Model model = shapes();
        add_objective(model, kBowl, sense);
        EXPECT_EQ(prover(model).objective(), sense == ObjectiveSense::Minimize);
        add_objective(model, kLine, sense);
        EXPECT_FALSE(prover(model).objective());
    }
}

TEST_F(ProverTest, Late)
{
    const Model model = shapes();
    const Deadline deadline(lookup_, env_->clock(), env_->interrupt());
    Prover prover = this->prover(model, &deadline);
    EXPECT_EQ(prover.curvature(kBowl), Curvature::Convex);
    env_->interrupt().request();
    EXPECT_EQ(prover.curvature(kBowl), Curvature::Convex);
    EXPECT_EQ(prover.curvature(kDome), Curvature::Unknown);
    EXPECT_EQ(prover.curvature(kLine), Curvature::Affine);
    EXPECT_EQ(factors(), 1);
}

TEST_F(ProverTest, Interrupted)
{
    halting_ = true;
    const Model model = shapes();
    const Deadline deadline(lookup_, env_->clock(), env_->interrupt());
    Prover prover = this->prover(model, &deadline);
    EXPECT_EQ(prover.curvature(kBowl), Curvature::Unknown);
    EXPECT_EQ(factors(), 1);
}

}
