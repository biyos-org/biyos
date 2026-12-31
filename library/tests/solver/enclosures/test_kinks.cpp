#include "biyos/biyos.h"
#include "bound.hpp"
#include "core/numbers.hpp"
#include "formula.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "relax/prover.hpp"
#include "solver/nlp/bound.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <vector>

namespace
{

using biyos::Model;
using biyos::Offset;
using biyos::Real;
using biyos::Variable;
using biyos::relax::Prover;
using biyos::solver::nlp::Estimate;
using biyos::solver::nlp::Region;
using biyos::test::affine;
using biyos::test::combined;
using biyos::test::constant;
using biyos::test::continuous;
using biyos::test::Formula;
using biyos::test::formula_model;
using biyos::test::Harness;
using biyos::test::Nodes;
using biyos::test::unary;

struct Kink
{
    const char *name;
    Formula formula;
    std::vector<Variable> box;
    std::vector<Real> x;
    Real optimum;
};

Offset hinge(Model &model, Nodes x)
{
    const Offset positive = combined(model, BIYOS_OP_MAX, {x[0], constant(model, 0.0)});
    const Offset folded = unary(model, BIYOS_OP_ABS, unary(model, BIYOS_OP_NEG, positive));
    return affine(model, 0.0, {folded, x[0]}, {1.0, 1.0});
}

Offset fold(Model &model, Nodes x)
{
    return unary(model, BIYOS_OP_NEG, unary(model, BIYOS_OP_ABS, x[0]));
}

Offset tie(Model &model, Nodes x)
{
    return unary(model, BIYOS_OP_NEG, combined(model, BIYOS_OP_MAX, {x[1], x[0]}));
}

Offset bent(Model &model, Nodes x)
{
    const Offset pwl =
        model.add_piecewise_linear(std::array{0.0, 1.0, 2.0}, std::array{1.0, 0.0, 5.0});
    const Offset capped = combined(model, BIYOS_OP_MIN, {x[0], constant(model, 1.0)});
    return affine(model, 0.0, {model.add_piecewise(pwl, capped), x[0]}, {1.0, -1.0});
}

Offset jump(Model &model, Nodes x)
{
    const Offset step = combined(model, BIYOS_OP_POW, {constant(model, 0.0), x[0]});
    const Offset least = combined(model, BIYOS_OP_MIN, {step, x[0]});
    return affine(model, 0.0, {least, x[0]}, {2.0, -1.0});
}

Estimate estimate_of(const Kink &kink)
{
    Harness harness(formula_model(kink.box, {kink.formula}), Region::Exact);
    return harness.estimate(kink.x, {});
}

TEST(KinkTest, Sides)
{
    const std::array kinks{
        Kink{
            .name = "hinge",
            .formula = hinge,
            .box = {continuous(-1.0, 1.0)},
            .x = {0.0},
            .optimum = -1.0,
        },
        Kink{
            .name = "fold",
            .formula = fold,
            .box = {continuous(-1.0, 0.0)},
            .x = {0.0},
            .optimum = -1.0,
        },
        Kink{
            .name = "tie",
            .formula = tie,
            .box = {continuous(1.0, 2.0), continuous(0.0, 1.0)},
            .x = {1.0, 1.0},
            .optimum = -2.0,
        },
        Kink{
            .name = "bent",
            .formula = bent,
            .box = {continuous(1.0, 2.0)},
            .x = {1.0},
            .optimum = -2.0,
        },
    };
    for (const Kink &kink : kinks)
    {
        SCOPED_TRACE(kink.name);
        const Estimate estimate = estimate_of(kink);
        EXPECT_TRUE(estimate.proved);
        EXPECT_TRUE(std::isfinite(estimate.value));
        EXPECT_LE(estimate.value, kink.optimum);
    }
}

TEST(KinkTest, Jump)
{
    Harness harness(formula_model({continuous(0.0, 1.0)}, {jump}), Region::Exact);
    Prover prover(harness.model, harness.env.registry(), harness.lookup, harness.timing);
    const std::array x{0.0};
    EXPECT_FALSE(harness.estimate(harness.proved(prover.objective()), x, {}).proved);
}

}
