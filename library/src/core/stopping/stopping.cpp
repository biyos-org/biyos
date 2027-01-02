#include "core/stopping/stopping.hpp"

#include "core/bricks/registry.hpp"
#include "core/env/error.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/larger.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace biyos::stopping
{

namespace
{

constexpr Real kMissing = std::numeric_limits<Real>::quiet_NaN();

constexpr Real kGapTolerance = 1e-8;

constexpr std::array kKktSlots{
    Slot{.name = kFeasibility, .brick = kFeasibility},
    Slot{.name = kStationarity, .brick = kStationarity},
    Slot{.name = kComplementarity, .brick = kComplementarity},
    Slot{.name = kCertificate, .brick = kCertificate},
    Slot{.name = kIterations, .brick = kIterations},
    Slot{.name = kDeadline, .brick = kDeadline},
};

constexpr std::array kGapSlots{
    Slot{.name = kFeasibility, .brick = kFeasibility},
    Slot{.name = kStationarity, .brick = "gap_stationarity"},
    Slot{.name = kComplementarity, .brick = "gap_complementarity"},
    Slot{.name = kGap, .brick = kGap},
    Slot{.name = kCertificate, .brick = kCertificate},
    Slot{.name = kIterations, .brick = kIterations},
    Slot{.name = kDeadline, .brick = kDeadline},
};

constexpr auto with_restoration(std::array<Slot, kKktSlots.size()> slots) noexcept
{
    for (Slot &slot : slots)
    {
        if (slot.name == kStationarity)
        {
            slot.brick = "restoration_stationarity";
        }
    }
    return slots;
}

constexpr std::array kRestorationSlots = with_restoration(kKktSlots);

template <std::size_t N>
constexpr std::array<Slot, N + 1> with_strong(const std::array<Slot, N> &slots,
                                              std::string_view brick) noexcept
{
    std::array<Slot, N + 1> joined{};
    std::size_t at = 0;
    for (const Slot &slot : slots)
    {
        joined[at++] = slot;
        if (slot.name == kComplementarity)
        {
            joined[at++] = Slot{.name = kStrong, .brick = brick};
        }
    }
    return joined;
}

constexpr std::array kKktFinal = with_strong(kKktSlots, kStrong);
constexpr std::array kGapFinal = with_strong(kGapSlots, "gap_strong");

struct Tables
{
    std::span<const Slot> outer;
    std::span<const Slot> restoration;
    std::span<const Slot> final;
};

Tables tables_of(Stopping preset) noexcept
{
    switch (preset)
    {
    case Stopping::Auto:
    case Stopping::Kkt:
        return {.outer = kKktSlots, .restoration = kRestorationSlots, .final = kKktFinal};
    case Stopping::Gap:
        return {.outer = kGapSlots, .restoration = kGapSlots, .final = kGapFinal};
    }
    return {.outer = kKktSlots, .restoration = kRestorationSlots, .final = kKktFinal};
}

const std::array kGapFills{
    Fill{.option = Option::FeasAbs, .value = 0.0},
    Fill{.option = Option::FeasRel, .value = kGapTolerance},
    Fill{.option = Option::StatAbs, .value = kInfinity},
    Fill{.option = Option::StatRel, .value = kGapTolerance},
    Fill{.option = Option::ComplAbs, .value = kInfinity},
    Fill{.option = Option::ComplRel, .value = kGapTolerance},
};

Real ratio_of(const Check &check) noexcept
{
    return check.verdict == Verdict::Skipped ? 0.0 : check.value / check.scale;
}

bool converging(const Check &check) noexcept
{
    return check.kind == Kind::Convergence;
}

bool unmet(const Check &check) noexcept
{
    return converging(check) && check.verdict != Verdict::Passed;
}

bool reached(const Check &check) noexcept
{
    return check.kind == Kind::Limit && check.verdict == Verdict::Passed;
}

bool detected(const Check &check) noexcept
{
    return check.kind == Kind::Detection && check.verdict == Verdict::Passed;
}

bool limiting(const Check &check) noexcept
{
    return check.kind == Kind::Limit;
}

bool stops(const Check &check) noexcept
{
    return limiting(check) || check.kind == Kind::Detection;
}

void adopt(Report &report, const Report &from, bool (*taken)(const Check &) noexcept)
{
    for (Check &check : report.checks)
    {
        if (taken(check))
        {
            check = check_of(from, check.name);
        }
    }
}

void conclude(Report &report) noexcept
{
    if (converged(report) && !report.saddle)
    {
        report.status = TerminationStatus::LocallySolved;
        report.claim = Claim::Local;
        return;
    }
    if (const Check *detection = detection_of(report))
    {
        report.status = detection->status;
        report.claim = Claim::Local;
        return;
    }
    const Check *limit = limit_of(report);
    report.status = limit == nullptr ? TerminationStatus::NotSolved : limit->status;
    report.claim = Claim::None;
}

void concluded(Report &report, const Record &) noexcept
{
    conclude(report);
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

constexpr Entry kEmpty{.value = 0.0, .lower = 0.0, .upper = 0.0, .own = {}};

struct Pick
{
    const Entry *entry = nullptr;
    bool failed = false;
    Real violation = 0.0;
};

Real excess(Real from, Real to) noexcept
{
    return from > to ? from - to : 0.0;
}

Real violation_of(const Entry &entry) noexcept
{
    if (!limited(entry.lower, entry.upper))
    {
        return 0.0;
    }
    if (!std::isfinite(entry.value))
    {
        return kMissing;
    }
    return (std::max)(excess(entry.lower, entry.value), excess(entry.value, entry.upper));
}

Real bound_of(const Entry &entry) noexcept
{
    const bool upper = excess(entry.value, entry.upper) > excess(entry.lower, entry.value);
    return upper ? entry.upper : entry.lower;
}

Real severity(Real violation) noexcept
{
    return std::isnan(violation) ? kInfinity : violation;
}

Pick judged(const Entry &entry, const Tolerances &tolerances) noexcept
{
    const bool held = tolerances.satisfies(entry.value, entry.lower, entry.upper, entry.own);
    return {.entry = &entry, .failed = !held, .violation = violation_of(entry)};
}

std::array<std::span<const Entry>, 3> limits_of(const Record &record) noexcept
{
    return {*record.bounds, *record.rows, record.complements};
}

Pick worst_of(const Record &record, const Tolerances &tolerances) noexcept
{
    Pick worst;
    for (const std::span<const Entry> entries : limits_of(record))
    {
        for (const Entry &entry : entries)
        {
            const Pick candidate = judged(entry, tolerances);
            const bool first = worst.entry == nullptr;
            const bool fails = candidate.failed && !worst.failed;
            const bool larger = candidate.failed == worst.failed &&
                                severity(candidate.violation) > severity(worst.violation);
            if (first || fails || larger)
            {
                worst = candidate;
            }
        }
    }
    return worst;
}

Check reported(const Pick &pick, const Tolerances &tolerances) noexcept
{
    const Entry &entry = pick.entry == nullptr ? kEmpty : *pick.entry;
    const Real bound = bound_of(entry);
    const Band band = tolerances.feasibility(entry.own);
    return {.name = {},
            .kind = Kind::Convergence,
            .verdict = pick.failed ? Verdict::Failed : Verdict::Passed,
            .status = TerminationStatus::NotSolved,
            .value = pick.violation,
            .scale = Tolerances::scale_of(bound),
            .absolute = band.absolute,
            .relative = band.relative,
            .threshold = tolerances.allowance(bound, entry.own)};
}

Real per_pair(const Record &record, const Tolerances &tolerances) noexcept
{
    const Check gap = gap_of(record, tolerances);
    if (gap.verdict == Verdict::Skipped)
    {
        return kInfinity;
    }
    return gap.threshold / static_cast<Real>((std::max)(Index{1}, record.pairs));
}

Real barrier_of(Real kkt_threshold,
                const Record &record,
                const Tolerances &tolerances,
                Stopping preset) noexcept
{
    switch (preset)
    {
    case Stopping::Auto:
    case Stopping::Kkt:
        return kkt_threshold;
    case Stopping::Gap:
        return (std::min)(gap_complementarity_of(record, tolerances).threshold,
                          per_pair(record, tolerances));
    }
    return kkt_threshold;
}

Real inside(Real distance) noexcept
{
    return distance < 0.0 ? 0.0 : distance;
}

Real distance_of(const Entry &entry, Real multiplier) noexcept
{
    return multiplier > 0.0 ? entry.value - entry.lower : entry.upper - entry.value;
}

std::optional<Real> charged(const Record &record, const Tolerances &tolerances) noexcept
{
    if (!record.complementarity)
    {
        return std::nullopt;
    }
    const Real held =
        record.charge ? larger(*record.complementarity, *record.charge) : *record.complementarity;
    const bool absorbed = record.missed.total <= gap_threshold(record, tolerances);
    return absorbed ? held : larger(held, record.missed.largest);
}

Check complementarity_at(std::optional<Real> value,
                         const Record &record,
                         const Tolerances &tolerances) noexcept
{
    const std::optional<Multipliers> &multipliers = record.scales.multipliers;
    if (!value || !multipliers)
    {
        return unchecked(Kind::Convergence);
    }
    const Multipliers bounds{.rows = {}, .bounds = multipliers->bounds};
    return scaled_by(*value, 1.0, bounds, tolerances.complementarity());
}

Check judged(Real value, Real scale, Real threshold, Band band) noexcept
{
    const bool held = value >= 0.0 && value <= threshold;
    return {.name = {},
            .kind = Kind::Convergence,
            .verdict = held ? Verdict::Passed : Verdict::Failed,
            .status = TerminationStatus::NotSolved,
            .value = value,
            .scale = scale,
            .absolute = band.absolute,
            .relative = band.relative,
            .threshold = threshold};
}

Real ray_ratio_of(const Ray &ray) noexcept
{
    if (ray.magnitude > 0.0)
    {
        return ray.residual / ray.magnitude;
    }
    return ray.residual <= 0.0 ? 0.0 : kInfinity;
}

}

Check unchecked(Kind kind) noexcept
{
    return {.name = {},
            .kind = kind,
            .verdict = Verdict::Skipped,
            .status = TerminationStatus::NotSolved,
            .value = kMissing,
            .scale = kMissing,
            .absolute = kMissing,
            .relative = kMissing,
            .threshold = kMissing};
}

Check counted(Index count, Index limit, TerminationStatus status) noexcept
{
    Check check = unchecked(Kind::Limit);
    const bool reached = count >= limit;
    check.verdict = reached ? Verdict::Passed : Verdict::Failed;
    check.status = reached ? status : TerminationStatus::NotSolved;
    check.value = static_cast<Real>(count);
    check.threshold = static_cast<Real>(limit);
    return check;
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
    return judged(value, scale, threshold_of(scale, band), band);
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

bool binds(const Entry &entry, Real multiplier) noexcept
{
    return (multiplier > 0.0 && bounded(entry.lower)) || (multiplier < 0.0 && bounded(entry.upper));
}

void supported(std::span<const Entry> entries,
               std::span<const Real> multipliers,
               std::span<Real> out) noexcept
{
    for (std::size_t i = 0; i < out.size(); ++i)
    {
        out[i] = binds(entries[i], multipliers[i]) ? multipliers[i] : 0.0;
    }
}

Real product_of(const Entry &entry, Real multiplier) noexcept
{
    if (!binds(entry, multiplier))
    {
        return std::abs(multiplier);
    }
    return std::abs(multiplier * distance_of(entry, multiplier));
}

bool missed(const Entry &entry, Real multiplier) noexcept
{
    return binds(entry, multiplier) &&
           (pinned(entry.lower, entry.upper) || distance_of(entry, multiplier) < 0.0);
}

void add(Gaps &gaps, const Entry &entry, Real multiplier) noexcept
{
    const Real product = product_of(entry, multiplier);
    Products &part = missed(entry, multiplier) ? gaps.missed : gaps.inside;
    part.total += product;
    if (!pinned(entry.lower, entry.upper))
    {
        part.largest = larger(part.largest, product);
    }
}

Pull pull_of(const Entry &entry, Real multiplier, const Tolerances &tolerances) noexcept
{
    if (!binds(entry, multiplier))
    {
        return {};
    }
    const Real side = multiplier > 0.0 ? entry.lower : entry.upper;
    const Real allowance = tolerances.allowance(side, entry.own);
    return {.distance = multiplier * (side - entry.value),
            .allowance = std::abs(multiplier) * allowance};
}

Real share_of(const Entry &entry, const Tolerances &tolerances) noexcept
{
    const Real miss = violation_of(entry);
    return miss <= 0.0 ? 0.0 : miss / tolerances.allowance(bound_of(entry), entry.own);
}

Real share_of(const Record &record, const Tolerances &tolerances) noexcept
{
    Real worst = 0.0;
    for (const std::span<const Entry> entries : limits_of(record))
    {
        for (const Entry &entry : entries)
        {
            worst = larger(worst, share_of(entry, tolerances));
        }
    }
    return worst;
}

Real support_of(const Entry &entry, Real multiplier, const Tolerances &tolerances) noexcept
{
    const Pull pull = pull_of(entry, multiplier, tolerances);
    return pull.distance - pull.allowance;
}

Real loose_of(const Entry &entry, Real multiplier, const Tolerances &tolerances) noexcept
{
    const Real size = std::abs(multiplier);
    if (!binds(entry, multiplier))
    {
        return size;
    }
    const Pull pull = pull_of(entry, multiplier, tolerances);
    const Real inside = -pull.distance;
    return inside > 0.0 ? size * (std::min)(1.0, inside / pull.allowance) : 0.0;
}

Check feasibility_of(const Record &record, const Tolerances &tolerances) noexcept
{
    if (!record.bounds || !record.rows)
    {
        return unchecked(Kind::Convergence);
    }
    return reported(worst_of(record, tolerances), tolerances);
}

Check stationarity_at(std::optional<Real> value,
                      const Scales &scales,
                      const Tolerances &tolerances) noexcept
{
    if (!value || !scales.gradient || !scales.multipliers)
    {
        return unchecked(Kind::Convergence);
    }
    const Real gradient = (std::max)(1.0, *scales.gradient);
    Check check = scaled_by(*value, gradient, *scales.multipliers, tolerances.stationarity());
    if (scales.objective && !std::isfinite(*scales.objective))
    {
        check.verdict = Verdict::Failed;
    }
    return check;
}

Check stationarity_of(const Record &record, const Tolerances &tolerances) noexcept
{
    return stationarity_at(record.stationarity, record.scales, tolerances);
}

Record stationarity_record(Real residual, Real gradient, std::span<const Real> rows) noexcept
{
    Record record;
    record.stationarity = residual;
    record.scales.gradient = gradient;
    record.scales.multipliers = Multipliers{.rows = rows, .bounds = {}};
    return record;
}

Check complementarity_of(const Record &record, const Tolerances &tolerances) noexcept
{
    return complementarity_at(charged(record, tolerances), record, tolerances);
}

Real gap_threshold(const Record &record, const Tolerances &tolerances) noexcept
{
    const Real objective = record.scales.objective.value_or(0.0);
    return threshold_of((std::max)(1.0, std::abs(objective)), tolerances.gap());
}

Check gap_of(const Record &record, const Tolerances &tolerances) noexcept
{
    if (!record.gap || !record.scales.objective)
    {
        return unchecked(Kind::Convergence);
    }
    const Real objective = *record.scales.objective;
    const Real gap = *record.gap + record.missed.total;
    Check check = scaled(gap, (std::max)(1.0, std::abs(objective)), tolerances.gap());
    if (!std::isfinite(objective) || !std::isfinite(gap))
    {
        check.verdict = Verdict::Failed;
    }
    return check;
}

bool closes(Real objective, Real bound, Real sense, const Tolerances &tolerances) noexcept
{
    if (!std::isfinite(bound))
    {
        return false;
    }
    Record record;
    record.gap = inside(sense * (objective - bound));
    record.scales.objective = objective;
    return gap_of(record, tolerances).verdict == Verdict::Passed;
}

void prove(Report &report,
           Real objective,
           Real bound,
           Real sense,
           const Tolerances &tolerances) noexcept
{
    if (converged(report) && closes(objective, bound, sense, tolerances))
    {
        report.status = TerminationStatus::Optimal;
        report.claim = Claim::Global;
    }
}

void refute(Report &report) noexcept
{
    if (!converged(report) && detection_of(report) != nullptr)
    {
        report.claim = Claim::Global;
    }
}

namespace
{

Check certificate_at(Real support, const Tolerances &tolerances) noexcept
{
    Record record;
    record.ray = Ray{.residual = 0.0, .support = support, .extent = 0.0, .magnitude = 1.0};
    return certificate_of(record, tolerances);
}

}

bool refutes(Real support, const Tolerances &tolerances) noexcept
{
    return certificate_at(support, tolerances).verdict == Verdict::Passed;
}

void refute(Report &report, Real support, const Tolerances &tolerances) noexcept
{
    Check certificate = certificate_at(support, tolerances);
    const auto slot = std::ranges::find(report.checks, kCertificate, &Check::name);
    if (slot == report.checks.end() || certificate.verdict != Verdict::Passed)
    {
        return;
    }
    certificate.name = slot->name;
    *slot = certificate;
    conclude(report);
    refute(report);
}

Check gap_stationarity_at(std::optional<Real> value,
                          const Scales &scales,
                          const Tolerances &tolerances) noexcept
{
    if (!value || !scales.gradient)
    {
        return unchecked(Kind::Convergence);
    }
    const Real gradient = (std::max)(1.0, *scales.gradient);
    return scaled(*value, gradient, tolerances.stationarity());
}

Check gap_stationarity_of(const Record &record, const Tolerances &tolerances) noexcept
{
    return gap_stationarity_at(record.stationarity, record.scales, tolerances);
}

Check restoration_stationarity_of(const Record &record, const Tolerances &tolerances) noexcept
{
    const Scales &scales = record.scales;
    if (!record.stationarity || !scales.restoration || !scales.gradient)
    {
        return unchecked(Kind::Convergence);
    }
    const Band band = tolerances.stationarity();
    const Real floor = Tolerances::stationarity_floor(*scales.gradient);
    const Real threshold = (std::max)(threshold_of(*scales.restoration, band), floor);
    return judged(*record.stationarity, *scales.restoration, threshold, band);
}

Check gap_complementarity_of(const Record &record, const Tolerances &tolerances) noexcept
{
    const std::optional<Real> value = charged(record, tolerances);
    if (!value)
    {
        return unchecked(Kind::Convergence);
    }
    return scaled(*value, 1.0, tolerances.complementarity());
}

Check certificate_of(const Record &record, const Tolerances &tolerances) noexcept
{
    if (!record.ray)
    {
        return unchecked(Kind::Detection);
    }
    const Ray &ray = *record.ray;
    const Real distance = ray.residual * (std::max)(1.0, ray.extent) / ray.support;
    const Real ray_ratio = ray_ratio_of(ray);
    const bool positive = ray.support > 0.0 && std::isfinite(ray.support);
    const Real ratio = positive ? (std::max)(distance, ray_ratio) : kInfinity;
    Check check = scaled(ratio, 1.0, tolerances.stationarity());
    check.kind = Kind::Detection;
    check.status = TerminationStatus::Infeasible;
    return check;
}

Measures measures(const Record &record, const Tolerances &tolerances, Stopping preset) noexcept
{
    const Check complementarity = complementarity_at(record.complementarity, record, tolerances);
    return {.feasibility = feasibility_of(record, tolerances),
            .stationarity = stationarity_of(record, tolerances),
            .complementarity = complementarity,
            .barrier = barrier_of(complementarity.threshold, record, tolerances, preset)};
}

Errors errors_of(const Measures &measures) noexcept
{
    return {ratio_of(measures.feasibility),
            ratio_of(measures.stationarity),
            ratio_of(measures.complementarity)};
}

Real error_of(const Measures &measures) noexcept
{
    Real largest = 0.0;
    for (const Real error : errors_of(measures))
    {
        if (std::isnan(error) || error > largest)
        {
            largest = error;
        }
    }
    return largest;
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

const Check *limit_of(const Report &report) noexcept
{
    const auto held = std::ranges::find_if(report.checks, reached);
    return held == report.checks.end() ? nullptr : &*held;
}

const Check *detection_of(const Report &report) noexcept
{
    const auto held = std::ranges::find_if(report.checks, detected);
    return held == report.checks.end() ? nullptr : &*held;
}

const Check *failure_of(const Report &report) noexcept
{
    const auto failed = std::ranges::find_if(report.checks, unmet);
    return failed == report.checks.end() ? nullptr : &*failed;
}

bool converged(const Report &report) noexcept
{
    return failure_of(report) == nullptr && std::ranges::any_of(report.checks, converging);
}

void adopt_limits(Report &report, const Report &last)
{
    adopt(report, last, limiting);
    if (report.saddle)
    {
        conclude(report);
    }
}

Report merged(Report recheck, const Report &engine)
{
    adopt(recheck, engine, stops);
    recheck.saddle = engine.saddle;
    conclude(recheck);
    if (recheck.status == engine.status)
    {
        recheck.claim = engine.claim;
    }
    if (recheck.claim != Claim::None)
    {
        return recheck;
    }
    if (engine.status == TerminationStatus::NumericalTrouble)
    {
        recheck.status = engine.status;
    }
    if (engine.status == TerminationStatus::LocallyInfeasible &&
        check_of(recheck, kFeasibility).verdict == Verdict::Failed)
    {
        recheck.status = engine.status;
        recheck.claim = engine.claim;
    }
    return recheck;
}

std::span<const Fill> fills_of(Stopping preset) noexcept
{
    switch (preset)
    {
    case Stopping::Auto:
    case Stopping::Kkt:
        return {};
    case Stopping::Gap:
        return kGapFills;
    }
    return {};
}

std::span<const Slot> slots_of(Stopping preset) noexcept
{
    return tables_of(preset).outer;
}

std::span<const Slot> restoration_slots_of(Stopping preset) noexcept
{
    return tables_of(preset).restoration;
}

std::span<const Slot> final_slots_of(Stopping preset) noexcept
{
    return tables_of(preset).final;
}

Policy::Policy(const Registry &registry, const Lookup &lookup, Stopping preset)
    : Policy(registry, lookup, slots_of(preset))
{
}

Policy::Policy(const Registry &registry, const Lookup &lookup, std::span<const Slot> slots)
    : Policy(registry, lookup, Preset{.slots = slots, .conclusion = concluded})
{
}

Policy::Policy(const Registry &registry, const Lookup &lookup, Preset preset)
    : slots_(preset.slots), conclusion_(preset.conclusion)
{
    tests_.reserve(slots_.size());
    for (const Slot &slot : slots_)
    {
        tests_.push_back(registry.make<StoppingTest>(slot.brick, lookup));
    }
    report_.checks.resize(slots_.size(), unchecked(Kind::Convergence));
}

const Report &Policy::decide(const Record &record, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "core", "stopping");
    for (std::size_t slot = 0; slot < tests_.size(); ++slot)
    {
        report_.checks[slot] = checked(slot, record);
    }
    conclusion_(report_, record);
    return report_;
}

const Report &Policy::recheck(const Record &record)
{
    recheck(record, report_);
    return report_;
}

void Policy::recheck(const Record &record, Report &report) const
{
    for (std::size_t slot = 0; slot < tests_.size(); ++slot)
    {
        if (converging(report.checks[slot]))
        {
            report.checks[slot] = checked(slot, record);
        }
    }
    conclusion_(report, record);
}

bool Policy::holds(const Record &record) const
{
    return std::ranges::all_of(tests_,
                               [&record](const std::unique_ptr<StoppingTest> &test)
                               { return !unmet(test->check(record)); });
}

Check Policy::checked(std::size_t slot, const Record &record) const
{
    Check check = tests_[slot]->check(record);
    check.name = slots_[slot].name;
    return check;
}

}
