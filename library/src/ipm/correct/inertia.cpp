#include "ipm/correct/inertia.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/options/options.hpp"
#include "core/options/text.hpp"
#include "ipm/kkt/kkt.hpp"
#include "linalg/dense/inertia.hpp"
#include "linalg/factor/factor.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace biyos::ipm
{

Real Inertial::shift(Real mu) noexcept
{
    return kShift * std::pow(mu, kShiftPower);
}

Delta Inertial::first(Real, Real rows) noexcept
{
    if (memory_.trial)
    {
        memory_.accepted = memory_.trial->w;
        memory_.dependent = memory_.dependent || memory_.trial->c > 0.0;
    }
    memory_.trial.reset();
    clearing_ = false;
    held_ = memory_.dependent ? rows : 0.0;
    return {.w = 0.0, .c = held_};
}

std::optional<Delta> Inertial::retry(const linalg::Report &report,
                                     const linalg::Inertia &,
                                     Real mu) noexcept
{
    return raised(singular(report) || clearing_, mu);
}

std::optional<Delta> Inertial::stronger(Real mu) noexcept
{
    return raised(false, mu);
}

std::optional<Delta> Inertial::raised(bool suspect, Real mu) noexcept
{
    const bool shifted = memory_.trial && memory_.trial->c > 0.0;
    clearing_ = suspect && !memory_.trial && !definite_;
    const Real c = (shifted || suspect) && !clearing_ ? shift(mu) : 0.0;
    memory_.trial = Delta{.w = suspect && !shifted ? kept() : next(), .c = c};
    if (memory_.trial->w > kCeiling)
    {
        memory_.trial.reset();
        return std::nullopt;
    }
    return Delta{.w = memory_.trial->w, .c = (std::max)(memory_.trial->c, held_)};
}

Delta Inertial::retained(Delta) const noexcept
{
    return {};
}

void Inertial::remember() noexcept
{
    former_ = memory_;
}

void Inertial::recall() noexcept
{
    memory_ = former_;
}

void Inertial::do_prepare(const linalg::LinearSolver::Capabilities &capabilities, bool definite)
{
    if (!capabilities.inertia && !definite)
    {
        throw Error(ErrorKind::Unsupported,
                    subject(name_of(Option::IpmCorrect)),
                    "inertia needs a linear solver that counts its pivots exactly");
    }
    definite_ = definite;
}

Real Inertial::next() const noexcept
{
    return memory_.trial ? grown(memory_.trial->w) : start();
}

Real Inertial::kept() const noexcept
{
    return memory_.trial ? memory_.trial->w : start();
}

Real Inertial::start() const noexcept
{
    return memory_.accepted > 0.0 ? (std::max)(kFloor, kShrink * memory_.accepted) : kStart;
}

Real Inertial::grown(Real w) const noexcept
{
    return w * (memory_.accepted > 0.0 ? kGrowth : kFirstGrowth);
}

}
