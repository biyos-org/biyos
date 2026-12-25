#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/problem.hpp"
#include "model/model.hpp"
#include "solver/nlp/build/problem.hpp"

#include <cstddef>
#include <optional>

namespace biyos::solver
{

struct Miss
{
    std::size_t row;
    Real weight;
    Real support;
};

struct Standing
{
    bool met = true;
    std::optional<Miss> miss;
};

bool single(const ipm::Bounds &box) noexcept;
Standing standing_of(const nlp::Problem &problem,
                     const ipm::Bounds &box,
                     const Model &model,
                     const Tolerances &tolerances,
                     Timing timing);

}
