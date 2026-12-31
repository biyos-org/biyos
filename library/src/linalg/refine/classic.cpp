#include "linalg/refine/classic.hpp"

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/refine/refine.hpp"
#include "linalg/residual/backward.hpp"
#include "linalg/residual/inverse.hpp"
#include "linalg/residual/judge.hpp"
#include "linalg/residual/krylov.hpp"
#include "linalg/residual/operator.hpp"
#include "linalg/residual/residual.hpp"

#include <algorithm>
#include <span>

namespace biyos::linalg
{

void Classic::reserve(Index size, Index steps)
{
    judge_.reserve(size);
    krylov_.reserve(size, steps);
    previous_.assign(to_size(size), 0.0);
}

Refinement Classic::do_refine(const Operator &a,
                              const Inverse &inverse,
                              std::span<const Real> b,
                              std::span<Real> x,
                              const Settings &settings,
                              Residual &residual,
                              Timing timing)
{
    using Outcome = Refinement::Outcome;
    Refinement result{
        .steps = 0,
        .backward = residual.measure(a, b, x),
        .outcome = Outcome::Capped,
    };
    while (result.backward.worst() > settings.target)
    {
        if (result.steps == settings.cap)
        {
            return result;
        }
        std::ranges::copy(x, previous_.begin());
        residual.correct(inverse, x, timing);
        const Backward next = residual.measure(a, b, x);
        const Real now = result.backward.worst();
        if (!(next.worst() < now))
        {
            std::ranges::copy(previous_, x.begin());
            result.outcome = Outcome::Stalled;
            return result;
        }
        result.steps += 1;
        result.backward = next;
        if (next.worst() > settings.ratio * now)
        {
            result.outcome =
                next.worst() <= settings.target ? Outcome::Converged : Outcome::Stalled;
            return result;
        }
    }
    result.outcome = Outcome::Converged;
    return result;
}

Refinement Classic::do_settle(const Operator &a,
                              const Inverse &inverse,
                              std::span<const Real> b,
                              std::span<const Real> leeway,
                              std::span<Real> x,
                              const Settings &settings,
                              Residual &residual,
                              Timing timing)
{
    using Outcome = Refinement::Outcome;
    const Problem problem{a, inverse, b, x, residual, timing};
    const Backward first = residual.measure(a, b, x);
    judge_.aim(residual, b, leeway, settings.target);
    Held held{.verdict = judge_.verdict(first, residual.values()), .steps = 0};
    correct(problem, settings, held);
    extend(problem, settings, held);
    const Backward &backward = held.verdict.backward;
    const bool converged = backward.worst() <= settings.target;
    const Outcome taken = converged ? Outcome::Converged : Outcome::Stalled;
    return {
        .steps = held.steps,
        .backward = backward,
        .outcome = judge_.accepts(held.verdict) ? taken : Outcome::Refused,
    };
}

bool Classic::open(const Held &held, const Settings &settings) const noexcept
{
    return !judge_.accepts(held.verdict) && held.steps < settings.cap;
}

bool Classic::improved(const Problem &problem, Index steps, Held &held)
{
    Residual &residual = problem.residual;
    const Backward backward = residual.measure(problem.a, problem.b, problem.x);
    const Judge::Verdict next = judge_.verdict(backward, residual.values());
    if (!(next.norm < held.verdict.norm))
    {
        std::ranges::copy(previous_, problem.x.begin());
        residual.measure(problem.a, problem.b, problem.x);
        return false;
    }
    held = {.verdict = next, .steps = held.steps + steps};
    return true;
}

void Classic::correct(const Problem &problem, const Settings &settings, Held &held)
{
    Real bar = held.verdict.norm;
    while (open(held, settings) && held.verdict.norm <= bar)
    {
        bar = settings.ratio * held.verdict.norm;
        std::ranges::copy(problem.x, previous_.begin());
        problem.residual.correct(problem.inverse, problem.x, problem.timing);
        if (!improved(problem, 1, held))
        {
            return;
        }
    }
}

void Classic::extend(const Problem &problem, const Settings &settings, Held &held)
{
    Index steps = krylov_.width();
    while (open(held, settings) && steps == krylov_.width())
    {
        std::ranges::copy(problem.x, previous_.begin());
        steps = krylov_.run({problem.a, problem.inverse, problem.residual.values(), judge_.units()},
                            {.stop = judge_.stop(), .steps = settings.cap - held.steps},
                            problem.x,
                            problem.timing);
        if (!improved(problem, steps, held))
        {
            return;
        }
    }
}

}
