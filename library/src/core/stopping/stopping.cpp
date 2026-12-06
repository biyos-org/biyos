#include "core/stopping/stopping.hpp"

#include "core/bricks/registry.hpp"
#include "core/env/error.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <span>
#include <string>
#include <string_view>

namespace biyos::stopping
{

namespace
{

constexpr Real kMissing = std::numeric_limits<Real>::quiet_NaN();

constexpr std::array<std::string_view, 5> kNonconvex{kFeasibility,
                                                     kStationarity,
                                                     kComplementarity,
                                                     "iterations",
                                                     "deadline"};

std::span<const std::string_view> preset_of(Stopping stopping) noexcept
{
    switch (stopping)
    {
    case Stopping::Auto:
    case Stopping::Nonconvex:
        return kNonconvex;
    }
    return kNonconvex;
}

bool converged(std::span<const Check> checks) noexcept
{
    bool any = false;
    for (const Check &check : checks)
    {
        if (check.kind == Kind::Convergence)
        {
            if (check.verdict != Verdict::Held)
            {
                return false;
            }
            any = true;
        }
    }
    return any;
}

bool reached(const Check &check) noexcept
{
    return check.kind == Kind::Limit && check.verdict == Verdict::Held;
}

const Check *limit_of(std::span<const Check> checks) noexcept
{
    const auto held = std::ranges::find_if(checks, reached);
    return held == checks.end() ? nullptr : &*held;
}

void conclude(Report &report) noexcept
{
    if (converged(report.checks))
    {
        report.status = TerminationStatus::LocallySolved;
        report.claim = Claim::Local;
        return;
    }
    const Check *limit = limit_of(report.checks);
    report.status = limit == nullptr ? TerminationStatus::NotSolved : limit->status;
    report.claim = Claim::None;
}

Real magnitude(std::span<const Real> values) noexcept
{
    Real total = 0.0;
    for (const Real value : values)
    {
        total += std::abs(value);
    }
    return total;
}

}

Check unchecked(Kind kind) noexcept
{
    return {.name = {},
            .kind = kind,
            .verdict = Verdict::Unchecked,
            .status = TerminationStatus::NotSolved,
            .value = kMissing,
            .scale = kMissing,
            .absolute = kMissing,
            .relative = kMissing,
            .threshold = kMissing};
}

Real threshold_of(Real scale, Band band) noexcept
{
    const Real relative = band.relative > 0.0 ? band.relative * scale : 0.0;
    return (std::min)(relative, band.absolute);
}

bool exact(Band band) noexcept
{
    return threshold_of(1.0, band) <= 0.0;
}

Check scaled(Real value, Real scale, Band band) noexcept
{
    const Real threshold = threshold_of(scale, band);
    const bool held = value >= 0.0 && value <= threshold;
    return {.name = {},
            .kind = Kind::Convergence,
            .verdict = held ? Verdict::Held : Verdict::Failed,
            .status = TerminationStatus::NotSolved,
            .value = value,
            .scale = scale,
            .absolute = band.absolute,
            .relative = band.relative,
            .threshold = threshold};
}

Check scaled_by(Real value, Real floor, Multipliers multipliers, Band band) noexcept
{
    const std::size_t count = multipliers.rows.size() + multipliers.bounds.size();
    const Real total = magnitude(multipliers.rows) + magnitude(multipliers.bounds);
    const Real mean = count == 0 ? 0.0 : total / static_cast<Real>(count);
    if (!all_finite(multipliers.rows) || !all_finite(multipliers.bounds))
    {
        Check check = scaled(value, mean / kMultiplierCap, band);
        check.verdict = Verdict::Failed;
        return check;
    }
    return scaled(value,
                  (std::max)(floor, (std::max)(kMultiplierCap, mean) / kMultiplierCap),
                  band);
}

const Check &check_of(const Report &report, std::string_view name)
{
    const auto found = std::ranges::find(report.checks, name, &Check::name);
    if (found == report.checks.end())
    {
        throw Error(ErrorKind::Internal, "stopping", "no " + std::string(name) + " test");
    }
    return *found;
}

Report merged(Report recheck, const Report &engine)
{
    for (Check &check : recheck.checks)
    {
        if (check.kind == Kind::Limit)
        {
            check = check_of(engine, check.name);
        }
    }
    conclude(recheck);
    if (recheck.claim == Claim::None && engine.status == TerminationStatus::NumericalTrouble)
    {
        recheck.status = TerminationStatus::NumericalTrouble;
    }
    return recheck;
}

Policy::Policy(const Registry &registry, const Lookup &lookup)
    : names_(preset_of(lookup.get_enum<Stopping>(Option::Stopping)))
{
    tests_.reserve(names_.size());
    for (const std::string_view name : names_)
    {
        tests_.push_back(registry.make<StoppingTest>(name, lookup));
    }
    report_.checks.resize(names_.size(), unchecked(Kind::Convergence));
}

const Report &Policy::decide(const Record &record, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "core", "stopping");
    for (std::size_t i = 0; i < tests_.size(); ++i)
    {
        report_.checks[i] = tests_[i]->check(record);
        report_.checks[i].name = names_[i];
    }
    conclude(report_);
    return report_;
}

}
