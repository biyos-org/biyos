#pragma once

#include "core/numbers.hpp"
#include "core/numeric/thresholds.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"

#include <array>
#include <cstddef>
#include <limits>

namespace biyos
{

struct Band
{
    Real absolute = std::numeric_limits<Real>::quiet_NaN();
    Real relative = std::numeric_limits<Real>::quiet_NaN();
};

class Tolerances
{
  public:
    explicit Tolerances(const Lookup &lookup);

    bool is_zero(Real x) const noexcept;
    bool approx_equal(Real a, Real b) const noexcept;
    bool at_most(Real a, Real b) const noexcept;
    bool compares_equal(Real a, Real b) const noexcept;
    bool compares_at_most(Real a, Real b) const noexcept;
    bool satisfies_lower(Real x, Real lower) const noexcept;
    bool satisfies_upper(Real x, Real upper) const noexcept;
    bool is_integral(Real x) const noexcept;
    Band stationarity() const noexcept;
    Band complementarity() const noexcept;

    template <Option Key> Real threshold() const noexcept
    {
        constexpr std::size_t kSlot = slot_of(Key);
        static_assert(kSlot < kThresholds.size(), "the option is not a registered threshold");
        return thresholds_[kSlot];
    }

  private:
    bool within(Real gap, Real scaled_gap) const noexcept;

    Real feasabs_;
    Real feasrel_;
    Real cmpabs_;
    Real cmprel_;
    Real inttol_;
    Real zerotol_;
    Band stationarity_;
    Band complementarity_;
    std::array<Real, kThresholds.size()> thresholds_;
};

}
