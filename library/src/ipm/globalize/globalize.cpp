#include "ipm/globalize/globalize.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/timer.hpp"
#include "ipm/step/step.hpp"
#include "ipm/utils/prepared.hpp"

#include <optional>
#include <string_view>

namespace biyos::ipm
{

std::string_view name_of(Acceptance acceptance) noexcept
{
    switch (acceptance)
    {
    case Acceptance::None:
        return "none";
    case Acceptance::Objective:
        return "objective";
    case Acceptance::Feasibility:
        return "feasibility";
    case Acceptance::Equal:
        return "equal";
    }
    return {};
}

Noisy phi_of(const Measures &measures, Real mu) noexcept
{
    return {.value = measures.objective + mu * measures.barrier, .noise = measures.noise.phi};
}

void Globalization::prepare(const Setup &setup)
{
    do_prepare(setup);
    prepared_ = true;
}

std::optional<Accepted> Globalization::accept(Trial &trial, Lengths lengths, Real mu, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "globalize");
    check_prepared(prepared_, "globalize", "accept");
    return do_accept(trial, lengths, mu);
}

bool Globalization::acceptable(const Measures &measures, Real mu) const
{
    check_prepared(prepared_, "globalize", "acceptable");
    return do_acceptable(measures, mu);
}

void Globalization::augment(const Measures &measures)
{
    check_prepared(prepared_, "globalize", "augment");
    do_augment(measures);
}

void Globalization::reset()
{
    check_prepared(prepared_, "globalize", "reset");
    do_reset();
}

bool Globalization::do_acceptable(const Measures &, Real) const noexcept
{
    return true;
}

void Globalization::do_augment(const Measures &) {}

}
