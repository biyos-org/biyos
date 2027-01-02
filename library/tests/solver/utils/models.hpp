#pragma once

#include "core/numbers.hpp"
#include "model/model.hpp"

#include <span>

namespace biyos::test
{

constexpr Real kEdge = 5.0;
constexpr Real kDistant = 1e10;
constexpr Real kSteep = 1e4;
constexpr Real kUnderflow = 800.0;

struct Pairing
{
    Real slope = 1.0;
    Real lower = 0.0;
    Real centre = 2.0;
};

Variable continuous(Real lower, Real upper) noexcept;
void add_objective(Model &model, Index function, ObjectiveSense sense);
Model quadratic(ObjectiveSense sense);
Model exponential();
Model upper_bound();
Model infeasible();
Model parallel(Real miss);
Model half_plane(Real upper);
Model costly();
Model spread(Index count);
Model dense(Index count);
Model tied(Real upper);
Model joined(Real upper);
Model simplex(std::span<const Real> costs);
Model far_row(Real upper);
Model double_well();
Model heavy_row(Index fixed);
Model overflowing(Index *evaluations = nullptr);
Model punctured(int *status);
Model weibull();
Model underflowing();
Model receding();
Model paired(const Pairing &pairing);
Model steep(Index objective);
Model bowl(ObjectiveSense sense, Real diagonal);
Model bowl(ObjectiveSense sense, Real diagonal, Real cross);
Model ring(Real centre, Real lower, Real upper);
Model wave();
Model ramp(Real lower);
Model logarithm(Real upper);
Model shallow();
Model incline();
Model curved();
Model tilted();
Model conic();
Model short_row(const Variable &first, Real miss);
Model doubled(Model model);
Model scaled_row(Real target);
Model floored(Real cost);

}
