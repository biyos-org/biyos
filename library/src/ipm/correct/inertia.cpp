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
    if (trial_)
    {
        accepted_ = trial_->w;
        dependent_ = dependent_ || trial_->c > 0.0;
    }
    trial_.reset();
    clearing_ = false;
    held_ = dependent_ ? rows : 0.0;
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
    const bool shifted = trial_ && trial_->c > 0.0;
    clearing_ = suspect && !trial_ && !definite_;
    const Real c = (shifted || suspect) && !clearing_ ? shift(mu) : 0.0;
    trial_ = Delta{.w = suspect && !shifted ? kept() : next(), .c = c};
    if (trial_->w > kCeiling)
    {
        trial_.reset();
        return std::nullopt;
    }
    return Delta{.w = trial_->w, .c = (std::max)(trial_->c, held_)};
}

Delta Inertial::retained(Delta) const noexcept
{
    return {};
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
    return trial_ ? grown(trial_->w) : start();
}

Real Inertial::kept() const noexcept
{
    return trial_ ? trial_->w : start();
}

Real Inertial::start() const noexcept
{
    return accepted_ > 0.0 ? (std::max)(kFloor, kShrink * accepted_) : kStart;
}

Real Inertial::grown(Real w) const noexcept
{
    return w * (accepted_ > 0.0 ? kGrowth : kFirstGrowth);
}

}
