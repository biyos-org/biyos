#pragma once

#include "biyos/biyos.h"
#include "core/bricks/brick.hpp"
#include "core/bricks/registry.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"

#include <array>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace biyos::stopping
{

inline constexpr Real kMultiplierCap = 100.0;
inline constexpr std::string_view kFeasibility = "feasibility";
inline constexpr std::string_view kStationarity = "stationarity";
inline constexpr std::string_view kComplementarity = "complementarity";
inline constexpr std::string_view kGap = "gap";
inline constexpr std::string_view kStrong = "strong";
inline constexpr std::string_view kCertificate = "certificate";
inline constexpr std::string_view kIterations = "iterations";
inline constexpr std::string_view kDeadline = "deadline";
inline constexpr std::string_view kOptimalityGap = "optgap";
inline constexpr std::string_view kNodes = "nodes";

struct Entry
{
    Real value;
    Real lower;
    Real upper;
    Band own;
};

struct Duals
{
    Real a = 0.0;
    Real b = 0.0;
};

struct Corners
{
    std::optional<Duals> lower;
    std::optional<Duals> upper;
    std::optional<Real> vanishing = {};
};

struct Multipliers
{
    std::span<const Real> rows;
    std::span<const Real> bounds;
};

struct Scales
{
    std::optional<Real> gradient;
    std::optional<Multipliers> multipliers;
    std::optional<Real> objective;
    std::optional<Real> restoration;
};

struct Ray
{
    Real residual;
    Real support;
    Real extent;
    Real magnitude;
};

struct Pull
{
    Real distance = 0.0;
    Real allowance = 0.0;
};

enum class Misses
{
    Counted,
    Excused
};

struct Products
{
    Real largest = 0.0;
    Real total = 0.0;
};

struct Gaps
{
    Products inside;
    Products missed;
};

struct Incumbent
{
    Real objective;
    Claim claim;
};

struct Tree
{
    std::optional<Incumbent> incumbent;
    Real bound;
    Real proven;
    Index nodes;
    Index open;
    bool undecided;
    bool refuted = false;
};

struct Record
{
    std::optional<std::span<const Entry>> bounds;
    std::optional<std::span<const Entry>> rows;
    std::span<const Entry> complements = {};
    std::optional<std::span<const Corners>> corners = std::nullopt;
    std::optional<Real> stationarity;
    std::optional<Real> complementarity;
    std::optional<Real> charge;
    std::optional<Real> gap;
    Products missed = {};
    Index pairs = 0;
    std::optional<Ray> ray;
    Scales scales;
    std::optional<Index> iteration;
    std::optional<Tree> tree = std::nullopt;
    const biyos::Deadline *deadline = nullptr;
};

enum class Kind
{
    Convergence = BIYOS_TESTKND_CONV,
    Limit = BIYOS_TESTKND_LIM,
    Detection = BIYOS_TESTKND_DET,
};

enum class Verdict
{
    Passed = BIYOS_VRD_PASS,
    Failed = BIYOS_VRD_FAIL,
    Skipped = BIYOS_VRD_SKIP,
};

struct Slot
{
    std::string_view name;
    std::string_view brick;
};

struct Check
{
    std::string_view name;
    Kind kind;
    Verdict verdict;
    TerminationStatus status;
    Real value;
    Real scale;
    Real absolute;
    Real relative;
    Real threshold;
};

struct Measures
{
    Check feasibility;
    Check stationarity;
    Check complementarity;
    Real barrier;
};

using Errors = std::array<Real, 3>;

struct Report
{
    TerminationStatus status = TerminationStatus::NotSolved;
    Claim claim = Claim::None;
    std::vector<Check> checks;
    bool saddle = false;
};

using Conclusion = void (*)(Report &report, const Record &record) noexcept;

struct Preset
{
    std::span<const Slot> slots;
    Conclusion conclusion;
};

class StoppingTest : public Brick
{
  public:
    static constexpr std::string_view kRole = "stopping";

    virtual Check check(const Record &record) const = 0;
};

Real threshold_of(Real scale, Band band) noexcept;
bool exact(Band band) noexcept;
Check unchecked(Kind kind) noexcept;
Check counted(Index count, Index limit, TerminationStatus status) noexcept;
Check scaled(Real value, Real scale, Band band) noexcept;
Check scaled_by(Real value, Real floor, Multipliers multipliers, Band band) noexcept;
bool binds(const Entry &entry, Real multiplier) noexcept;
void supported(std::span<const Entry> entries,
               std::span<const Real> multipliers,
               std::span<Real> out) noexcept;
Real product_of(const Entry &entry, Real multiplier) noexcept;
bool missed(const Entry &entry, Real multiplier) noexcept;
void add(Gaps &gaps, const Entry &entry, Real multiplier) noexcept;
Pull pull_of(const Entry &entry, Real multiplier, const Tolerances &tolerances) noexcept;
Real support_of(const Entry &entry, Real multiplier, const Tolerances &tolerances) noexcept;
Real loose_of(const Entry &entry, Real multiplier, const Tolerances &tolerances) noexcept;
Real share_of(const Entry &entry, const Tolerances &tolerances) noexcept;
Real share_of(const Record &record, const Tolerances &tolerances) noexcept;
Check feasibility_of(const Record &record, const Tolerances &tolerances) noexcept;
Check stationarity_at(std::optional<Real> value,
                      const Scales &scales,
                      const Tolerances &tolerances) noexcept;
Check stationarity_of(const Record &record, const Tolerances &tolerances) noexcept;
Record stationarity_record(Real residual, Real gradient, std::span<const Real> rows) noexcept;
Check complementarity_of(const Record &record, const Tolerances &tolerances) noexcept;
Real gap_threshold(const Record &record, const Tolerances &tolerances) noexcept;
Check gap_of(const Record &record, const Tolerances &tolerances) noexcept;
bool closes(Real objective, Real bound, Real sense, const Tolerances &tolerances) noexcept;
void prove(Report &report,
           Real objective,
           Real bound,
           Real sense,
           const Tolerances &tolerances) noexcept;
bool refutes(Real support, const Tolerances &tolerances) noexcept;
void refute(Report &report) noexcept;
void refute(Report &report, Real support, const Tolerances &tolerances) noexcept;
Check gap_stationarity_at(std::optional<Real> value,
                          const Scales &scales,
                          const Tolerances &tolerances) noexcept;
Check gap_stationarity_of(const Record &record, const Tolerances &tolerances) noexcept;
Check restoration_stationarity_of(const Record &record, const Tolerances &tolerances) noexcept;
Check gap_complementarity_of(const Record &record, const Tolerances &tolerances) noexcept;
Check certificate_of(const Record &record, const Tolerances &tolerances) noexcept;
Measures measures(const Record &record, const Tolerances &tolerances, Stopping preset) noexcept;
Errors errors_of(const Measures &measures) noexcept;
Real error_of(const Measures &measures) noexcept;
const Check &check_of(const Report &report, std::string_view name);
const Check *limit_of(const Report &report) noexcept;
const Check *detection_of(const Report &report) noexcept;
const Check *failure_of(const Report &report) noexcept;
bool converged(const Report &report) noexcept;
void adopt_limits(Report &report, const Report &last);
Report merged(Report recheck, const Report &engine);
std::span<const Fill> fills_of(Stopping preset) noexcept;
std::span<const Slot> slots_of(Stopping preset) noexcept;
std::span<const Slot> restoration_slots_of(Stopping preset) noexcept;
std::span<const Slot> final_slots_of(Stopping preset) noexcept;

class Policy
{
  public:
    Policy(const Registry &registry, const Lookup &lookup, Stopping preset);
    Policy(const Registry &registry, const Lookup &lookup, std::span<const Slot> slots);
    Policy(const Registry &registry, const Lookup &lookup, Preset preset);

    const Report &decide(const Record &record, Timing timing);
    const Report &recheck(const Record &record);
    void recheck(const Record &record, Report &report) const;
    bool holds(const Record &record) const;

  private:
    Check checked(std::size_t slot, const Record &record) const;

    std::span<const Slot> slots_;
    Conclusion conclusion_;
    std::vector<std::unique_ptr<StoppingTest>> tests_;
    Report report_;
};

}
