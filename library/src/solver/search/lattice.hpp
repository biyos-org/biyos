#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "model/model.hpp"

#include <optional>

namespace biyos::solver::search
{

struct Lattice
{
    Real constant;
    Real step;

    Real raised(Real bound) const;
};

std::optional<Lattice> lattice_of(const Model &model,
                                  std::optional<Index> objective,
                                  Real sense,
                                  Timing timing);

}
