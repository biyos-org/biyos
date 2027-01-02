#include "linalg/climb/check.hpp"

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/numeric/solve/substitution.hpp"
#include "linalg/numeric/tally.hpp"
#include "linalg/vector/norm.hpp"

#include <limits>
#include <optional>

namespace biyos::linalg
{

void Check::prepare(Index size, int seed)
{
    drift_.prepare(size, seed);
    zeros_.reserve(to_size(size));
}

Verdict Check::of(const Attempt &attempt)
{
    const numeric::Tally tally = attempt.shelves.tally();
    if (tally.claim == Report::Claim::None)
    {
        return {.drift = std::nullopt, .solves = 0};
    }
    if (tally.counts.weak == 0)
    {
        return {.drift = 0.0, .solves = 0};
    }
    const Timer timer(attempt.timing.stream, attempt.timing.tree, "linalg", "check");
    attempt.substitution.fit(1, attempt.timing.stream);
    if (tally.counts.zero == 0)
    {
        return {.drift = measured(attempt), .solves = 1};
    }
    const Real drift = singular(attempt) ? 0.0 : std::numeric_limits<Real>::infinity();
    return {.drift = drift, .solves = 2};
}

void Check::remember() noexcept
{
    drift_.remember();
}

void Check::recall() noexcept
{
    drift_.recall();
}

Real Check::measured(const Attempt &attempt)
{
    const numeric::Input &input = attempt.job.input;
    const Tile<Real> trial = drift_.pose(attempt.matrix, input.scale);
    attempt.substitution.run(Part::All, trial, attempt.timing);
    drift_.observe(input.scale);
    return drift_.norm();
}

bool Check::singular(const Attempt &attempt)
{
    const numeric::Input &input = attempt.job.input;
    zeros_.clear();
    numeric::add_zeros(zeros_, attempt.shelves.store());
    clear(drift_.pose(attempt.matrix, input.scale), attempt);
    clear(drift_.repose(attempt.matrix, input.scale), attempt);
    const Real largest = infinity_norm(input.references);
    return drift_.strain(attempt.matrix, input.scale, largest) <= input.settings.small;
}

void Check::clear(Tile<Real> trial, const Attempt &attempt)
{
    attempt.substitution.run(Part::Lower, trial, attempt.timing);
    attempt.substitution.run(Part::Diagonal, trial, attempt.timing);
    for (const Index zero : zeros_)
    {
        trial.at(zero, 0) = 0.0;
    }
    attempt.substitution.run(Part::Upper, trial, attempt.timing);
    drift_.observe(attempt.job.input.scale);
}

}
