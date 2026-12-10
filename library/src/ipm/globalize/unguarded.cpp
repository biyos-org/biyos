#include "ipm/globalize/unguarded.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/step/step.hpp"

#include <cmath>
#include <optional>

namespace biyos::ipm
{

namespace
{

bool finite(const Measures &measures) noexcept
{
    return std::isfinite(measures.objective);
}

}

void Unguarded::do_prepare(const Setup &) {}

std::optional<Accepted> Unguarded::do_accept(Trial &trial, Lengths lengths, Real)
{
    const Real least = Tolerances::step_floor(0.0, lengths.primal);
    Real alpha = lengths.primal;
    for (Index trials = 1;; ++trials)
    {
        if (finite(trial.at(alpha)))
        {
            return Accepted{.lengths = {.primal = alpha, .dual = lengths.dual},
                            .trials = trials,
                            .kind = Acceptance::None};
        }
        alpha *= kBacktrack;
        if (alpha <= 0.0 || alpha < least)
        {
            return std::nullopt;
        }
    }
}

void Unguarded::do_reset() noexcept {}

}
