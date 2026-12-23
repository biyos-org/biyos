#pragma once

#include "core/numbers.hpp"
#include "core/numeric/thresholds.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"

#include <array>
#include <cstddef>
#include <limits>
#include <span>

namespace biyos
{

struct Band
{
    Real absolute = std::numeric_limits<Real>::quiet_NaN();
    Real relative = std::numeric_limits<Real>::quiet_NaN();
};

inline constexpr Band kExactBand{.absolute = 0.0, .relative = 0.0};

struct Noisy
{
    Real value = 0.0;
    Real noise = 0.0;
};

class Tolerances
{
  public:
    struct Range
    {
        Real lower;
        Real upper;
    };

    explicit Tolerances(const Lookup &lookup);

    bool is_zero(Real x) const noexcept;
    bool approx_equal(Real a, Real b) const noexcept;
    bool at_most(Real a, Real b) const noexcept;
    bool compares_equal(Real a, Real b) const noexcept;
    bool compares_at_most(Real a, Real b) const noexcept;
    bool satisfies_lower(Real x, Real lower) const noexcept;
    bool satisfies_upper(Real x, Real upper) const noexcept;
    bool satisfies_lower(Real x, Real lower, Band own) const noexcept;
    bool satisfies_upper(Real x, Real upper, Band own) const noexcept;
    bool satisfies(Real x, Real lower, Real upper, Band own) const noexcept;
    Band feasibility(Band own) const noexcept;
    Real allowance(Real bound, Band own) const noexcept;
    static Real allowance_of(Real bound, Band band) noexcept;
    Range accepted(Real lower, Real upper, Band own) const noexcept;
    Range assured(Real lower, Real upper, Band own) const noexcept;
    Real weight(Real bound, Band own) const noexcept;
    static Real violation_unit(std::span<const Real> weights) noexcept;
    static Real violation_scale(std::span<const Real> weights) noexcept;
    static Real scale_of(Real bound) noexcept;
    static Real barrier_floor(Real threshold) noexcept;
    static Real step_floor(Real shortest, Real longest) noexcept;
    static Real unmoved(std::span<const Real> point, std::span<const Real> step) noexcept;
    static Real gap_floor(Real mu) noexcept;
    static Real stationarity_floor(Real gradient) noexcept;
    static Real bound_move(Real bound) noexcept;
    static Real pivot_floor(Real small, Real largest) noexcept;
    Real noise(Real magnitude) const noexcept;
    static Real roundoff(Real magnitude) noexcept;
    static Real compounded(Offset roundings) noexcept;
    static Real rounding(Real magnitude, Real factors, Offset terms) noexcept;
    static bool exceeds(Noisy a, Noisy b) noexcept;
    static bool same_ratio(Real ratio, Real reference) noexcept;
    static bool agree(Real a, Real b) noexcept;
    static bool refinable(Real growth) noexcept;
    static Real half_digits(Real magnitude) noexcept;
    bool is_integral(Real x) const noexcept;
    Band stationarity() const noexcept;
    Band complementarity() const noexcept;
    Band gap() const noexcept;

    template <Option Key> Real threshold() const noexcept
    {
        constexpr std::size_t kSlot = slot_of(Key);
        static_assert(kSlot < kThresholds.size(), "the option is not a registered threshold");
        return thresholds_[kSlot];
    }

  private:
    static bool within(Real gap, Real scaled_gap, Band band) noexcept;

    Real feasabs_;
    Real feasrel_;
    Real cmpabs_;
    Real cmprel_;
    Real inttol_;
    Real zerotol_;
    Band stationarity_;
    Band complementarity_;
    Band gap_;
    std::array<Real, kThresholds.size()> thresholds_;
};

}
